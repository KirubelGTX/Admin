// Compress.cc
// Implements compression detect + compress + decompress for boot.img.
// Legacy lz4 = 4-byte magic + repeated (size, block). Frame lz4 = LZ4F.
// Uses <zlib.h>, <lz4.h>, <lz4frame.h>, <lzma.h>, <bzlib.h>.

#include "Compress.h"
#include <cstring>
#include <zlib.h>
#include <lz4.h>
#include <lz4hc.h>
#include <lz4frame.h>
#include <lzma.h>
#include <bzlib.h>

// detectFmt: looks at first bytes; returns NONE if not compressed.
Fmt detectFmt(const std::vector<uint8_t>& in) {
    if (in.size() < 4) return Fmt::NONE;
    const uint8_t* p = in.data();
    if (p[0] == 0x1f && p[1] == 0x8b) return Fmt::GZIP;
    if (in.size() >= 4 && p[0]==0x02 && p[1]==0x21 && p[2]==0x4c && p[3]==0x18) return Fmt::LZ4_LEGACY;
    if (in.size() >= 4 && p[0]==0x04 && p[1]==0x22 && p[2]==0x4d && p[3]==0x18) return Fmt::LZ4;
    if (in.size() >= 6 && p[0]==0xfd && p[1]==0x37 && p[2]==0x7a && p[3]==0x58 && p[4]==0x5a && p[5]==0x00) return Fmt::XZ;
    if (in.size() >= 3 && p[0]==0x42 && p[1]==0x5a && p[2]==0x68) return Fmt::BZIP2;
    if (in.size() >= 3 && p[0]==0x5d && p[1]==0x00 && p[2]==0x00) return Fmt::LZMA;
    return Fmt::NONE;
}

// fmtName: printable name for logging, never null.
const char* fmtName(Fmt f) {
    switch (f) {
        case Fmt::NONE:       return "raw";
        case Fmt::GZIP:       return "gzip";
        case Fmt::LZ4:        return "lz4";
        case Fmt::LZ4_LEGACY: return "lz4_legacy";
        case Fmt::XZ:         return "xz";
        case Fmt::LZMA:       return "lzma";
        case Fmt::BZIP2:      return "bzip2";
    }
    return "raw";
}

// fmtExt: file extension without dot (".gz" -> "gz"), or "" for NONE.
const char* fmtExt(Fmt f) {
    switch (f) {
        case Fmt::GZIP:       return "gz";
        case Fmt::LZ4:        return "lz4";
        case Fmt::LZ4_LEGACY: return "lz4";
        case Fmt::XZ:         return "xz";
        case Fmt::LZMA:       return "lzma";
        case Fmt::BZIP2:      return "bz2";
        default:              return "";
    }
}

// ---- lz4 legacy helpers ----

// lz4LegacyDecompress: walks (magic, [size, block]*) chunks; calls LZ4_decompress_safe.
static bool lz4LegacyDecompress(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    size_t pos = 4; // skip magic
    std::vector<uint8_t> tmp(8 * 1024 * 1024);
    while (pos + 4 <= in.size()) {
        uint32_t bs;
        std::memcpy(&bs, in.data() + pos, 4);
        pos += 4;
        if (bs == 0 || pos + bs > in.size()) break;
        int n = LZ4_decompress_safe((const char*)in.data() + pos, (char*)tmp.data(), (int)bs, (int)tmp.size());
        if (n < 0) return false;
        out.insert(out.end(), tmp.begin(), tmp.begin() + n);
        pos += bs;
    }
    return true;
}

// lz4LegacyCompress: writes magic + (size, block) pairs at 8MB chunks; calls LZ4_compress_HC.
static bool lz4LegacyCompress(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    const uint32_t MAGIC = 0x184c2102;
    const size_t   CHUNK = 8 * 1024 * 1024;
    const uint8_t* p = in.data();
    size_t left = in.size();
    out.clear();
    auto push32 = [&](uint32_t v){ out.insert(out.end(), (uint8_t*)&v, (uint8_t*)&v + 4); };
    push32(MAGIC);
    std::vector<char> tmp(LZ4_compressBound((int)CHUNK));
    while (left > 0) {
        int n = (int)(left < CHUNK ? left : CHUNK);
        int c = LZ4_compress_HC((const char*)p, tmp.data(), n, (int)tmp.size(), 9);
        if (c <= 0) return false;
        push32((uint32_t)c);
        out.insert(out.end(), (uint8_t*)tmp.data(), (uint8_t*)tmp.data() + c);
        p += n; left -= n;
    }
    return true;
}

// ---- lzma .lzma (alone) helpers ----

// lzmaAloneDecompress: uses lzma_alone_decoder to expand a .lzma stream.
static bool lzmaAloneDecompress(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    lzma_stream s = LZMA_STREAM_INIT;
    if (lzma_alone_decoder(&s, UINT64_MAX) != LZMA_OK) return false;
    s.next_in = in.data(); s.avail_in = in.size();
    uint8_t buf[65536];
    lzma_ret r;
    do {
        s.next_out = buf; s.avail_out = sizeof(buf);
        r = lzma_code(&s, LZMA_FINISH);
        out.insert(out.end(), buf, buf + (sizeof(buf) - s.avail_out));
    } while (r == LZMA_OK);
    lzma_end(&s);
    return r == LZMA_STREAM_END;
}

// lzmaAloneCompress: uses lzma_alone_encoder to build a .lzma stream.
static bool lzmaAloneCompress(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    lzma_options_lzma opt;
    if (lzma_lzma_preset(&opt, 6)) return false;
    lzma_stream s = LZMA_STREAM_INIT;
    if (lzma_alone_encoder(&s, &opt) != LZMA_OK) return false;
    s.next_in = in.data(); s.avail_in = in.size();
    uint8_t buf[65536];
    lzma_ret r;
    do {
        s.next_out = buf; s.avail_out = sizeof(buf);
        r = lzma_code(&s, LZMA_FINISH);
        out.insert(out.end(), buf, buf + (sizeof(buf) - s.avail_out));
    } while (r == LZMA_OK);
    lzma_end(&s);
    return r == LZMA_STREAM_END;
}

// ---- gzip helpers ----

// gzipDecompress: uses zlib inflateInit2 with 15+16 for gzip wrapper.
static bool gzipDecompress(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    z_stream z{};
    if (inflateInit2(&z, 15 + 16) != Z_OK) return false;
    z.next_in = (Bytef*)in.data(); z.avail_in = in.size();
    uint8_t buf[65536];
    int r;
    do {
        z.next_out = buf; z.avail_out = sizeof(buf);
        r = inflate(&z, Z_NO_FLUSH);
        if (r != Z_OK && r != Z_STREAM_END) { inflateEnd(&z); return false; }
        out.insert(out.end(), buf, buf + (sizeof(buf) - z.avail_out));
    } while (r != Z_STREAM_END);
    inflateEnd(&z);
    return true;
}

// gzipCompress: uses zlib deflateInit2 with 15+16 for gzip wrapper.
static bool gzipCompress(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    z_stream z{};
    if (deflateInit2(&z, Z_BEST_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) != Z_OK) return false;
    z.next_in = (Bytef*)in.data(); z.avail_in = in.size();
    uint8_t buf[65536];
    int r;
    do {
        z.next_out = buf; z.avail_out = sizeof(buf);
        r = deflate(&z, Z_FINISH);
        out.insert(out.end(), buf, buf + (sizeof(buf) - z.avail_out));
    } while (r == Z_OK);
    deflateEnd(&z);
    return r == Z_STREAM_END;
}

// ---- lz4 frame helpers ----

// lz4FrameDecompress: uses LZ4F streaming decoder.
static bool lz4FrameDecompress(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    LZ4F_dctx* ctx = nullptr;
    if (LZ4F_createDecompressionContext(&ctx, LZ4F_VERSION) != 0) return false;
    size_t pos = 0;
    uint8_t buf[65536];
    while (pos < in.size()) {
        size_t dstSize = sizeof(buf);
        size_t srcSize = in.size() - pos;
        size_t r = LZ4F_decompress(ctx, buf, &dstSize, in.data() + pos, &srcSize, nullptr);
        if (LZ4F_isError(r)) { LZ4F_freeDecompressionContext(ctx); return false; }
        out.insert(out.end(), buf, buf + dstSize);
        pos += srcSize;
        if (r == 0) break;
    }
    LZ4F_freeDecompressionContext(ctx);
    return true;
}

// lz4FrameCompress: uses LZ4F streaming encoder at level 9.
static bool lz4FrameCompress(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    LZ4F_preferences_t prefs{};
    prefs.compressionLevel = 9;
    prefs.frameInfo.blockSizeID = LZ4F_max4MB;
    prefs.frameInfo.contentChecksumFlag = LZ4F_contentChecksumEnabled;
    size_t bound = LZ4F_compressFrameBound(in.size(), &prefs);
    out.resize(bound);
    size_t n = LZ4F_compressFrame(out.data(), bound, in.data(), in.size(), &prefs);
    if (LZ4F_isError(n)) return false;
    out.resize(n);
    return true;
}

// ---- xz helpers ----

// xzDecompress: uses lzma_stream_decoder for .xz container.
static bool xzDecompress(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    lzma_stream s = LZMA_STREAM_INIT;
    if (lzma_stream_decoder(&s, UINT64_MAX, 0) != LZMA_OK) return false;
    s.next_in = in.data(); s.avail_in = in.size();
    uint8_t buf[65536];
    lzma_ret r;
    do {
        s.next_out = buf; s.avail_out = sizeof(buf);
        r = lzma_code(&s, LZMA_FINISH);
        out.insert(out.end(), buf, buf + (sizeof(buf) - s.avail_out));
    } while (r == LZMA_OK);
    lzma_end(&s);
    return r == LZMA_STREAM_END;
}

// xzCompress: uses lzma_easy_encoder preset 6 with CRC32 check.
static bool xzCompress(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    lzma_stream s = LZMA_STREAM_INIT;
    if (lzma_easy_encoder(&s, 6, LZMA_CHECK_CRC32) != LZMA_OK) return false;
    s.next_in = in.data(); s.avail_in = in.size();
    uint8_t buf[65536];
    lzma_ret r;
    do {
        s.next_out = buf; s.avail_out = sizeof(buf);
        r = lzma_code(&s, LZMA_FINISH);
        out.insert(out.end(), buf, buf + (sizeof(buf) - s.avail_out));
    } while (r == LZMA_OK);
    lzma_end(&s);
    return r == LZMA_STREAM_END;
}

// ---- bzip2 helpers ----

// bzip2Decompress: uses BZ2_bzBuffToBuffDecompress with grow loop.
static bool bzip2Decompress(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    unsigned int outLen = (unsigned int)(in.size() * 4 + 1024);
    for (int tries = 0; tries < 6; ++tries) {
        out.resize(outLen);
        unsigned int dst = outLen;
        int r = BZ2_bzBuffToBuffDecompress((char*)out.data(), &dst,
                                           (char*)in.data(), (unsigned)in.size(), 0, 0);
        if (r == BZ_OK) { out.resize(dst); return true; }
        if (r != BZ_OUTBUFF_FULL) return false;
        outLen *= 4;
    }
    return false;
}

// bzip2Compress: uses BZ2_bzBuffToBuffCompress with grow loop.
static bool bzip2Compress(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    unsigned int outLen = (unsigned int)(in.size() + in.size() / 100 + 600);
    for (int tries = 0; tries < 6; ++tries) {
        out.resize(outLen);
        unsigned int dst = outLen;
        int r = BZ2_bzBuffToBuffCompress((char*)out.data(), &dst,
                                         (char*)in.data(), (unsigned)in.size(),
                                         9, 0, 30);
        if (r == BZ_OK) { out.resize(dst); return true; }
        if (r != BZ_OUTBUFF_FULL) return false;
        outLen *= 2;
    }
    return false;
}

// decompress: expands in to out using f; false on failure.
bool decompress(Fmt f, const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    out.clear();
    switch (f) {
        case Fmt::GZIP:       return gzipDecompress(in, out);
        case Fmt::LZ4_LEGACY: return lz4LegacyDecompress(in, out);
        case Fmt::LZ4:        return lz4FrameDecompress(in, out);
        case Fmt::XZ:         return xzDecompress(in, out);
        case Fmt::LZMA:       return lzmaAloneDecompress(in, out);
        case Fmt::BZIP2:      return bzip2Decompress(in, out);
        case Fmt::NONE:       out = in; return true;
    }
    return false;
}

// compress: writes compressed form of in into out using f; false on failure.
bool compress(Fmt f, const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    out.clear();
    switch (f) {
        case Fmt::GZIP:       return gzipCompress(in, out);
        case Fmt::LZ4_LEGACY: return lz4LegacyCompress(in, out);
        case Fmt::LZ4:        return lz4FrameCompress(in, out);
        case Fmt::XZ:         return xzCompress(in, out);
        case Fmt::LZMA:       return lzmaAloneCompress(in, out);
        case Fmt::BZIP2:      return bzip2Compress(in, out);
        case Fmt::NONE:       out = in; return true;
    }
    return false;
}