// BootImage.cc
// Implements BootHeader parse/write and sha1-based id computation.
// v0-v2: classic layout with page_size. v3/v4: fixed 4096, no second.
// Uses only <cstring>. sha1 implemented inline (no openssl dep).

#include "BootImage.h"
#include <cstring>

static const uint8_t BOOT_MAGIC[8] = {'A','N','D','R','O','I','D','!'};

namespace {
constexpr size_t OFF_KERNEL_SIZE   = 8;
constexpr size_t OFF_RAMDISK_SIZE  = 16;
constexpr size_t OFF_SECOND_SIZE   = 24;
constexpr size_t OFF_PAGE_SIZE     = 36;
constexpr size_t OFF_HEADER_VER    = 40;
constexpr size_t OFF_OS_VERSION    = 44;
constexpr size_t OFF_NAME          = 48;
constexpr size_t OFF_CMDLINE       = 64;
constexpr size_t OFF_ID            = 576;
constexpr size_t OFF_EXTRA_CMDLINE = 608;
constexpr size_t OFF_RECV_DTBO_SZ  = 1632;
constexpr size_t OFF_HEADER_SIZE   = 1644;
constexpr size_t OFF_DTB_SIZE      = 1648;
constexpr size_t HDR_V0_SIZE       = 1632;
constexpr size_t HDR_V1_SIZE       = 1648;
constexpr size_t HDR_V2_SIZE       = 1660;
constexpr size_t V3_OFF_OSVER      = 16;
constexpr size_t V3_OFF_HDRSZ      = 20;
constexpr size_t V3_OFF_CMDLINE    = 44;
constexpr size_t V3_HDR_SIZE       = 1580;
constexpr size_t V4_HDR_SIZE       = 1584;
}

// rd32: little-endian read of uint32 from buffer.
static uint32_t rd32(const uint8_t* p) {
    uint32_t v; std::memcpy(&v, p, 4); return v;
}

// wr32: little-endian write of uint32 into buffer.
static void wr32(uint8_t* p, uint32_t v) {
    std::memcpy(p, &v, 4);
}

// alignUp: rounds n up to multiple of page.
uint32_t alignUp(uint32_t n, uint32_t page) {
    if (page == 0) return n;
    return ((n + page - 1) / page) * page;
}

// parseBootHeader: reads magic + version, fills struct; false on bad magic.
bool parseBootHeader(const std::vector<uint8_t>& img, BootHeader& h) {
    if (img.size() < 44) return false;
    if (std::memcmp(img.data(), BOOT_MAGIC, 8) != 0) return false;

    uint32_t hv = rd32(img.data() + OFF_HEADER_VER);

    if (hv >= 3 && hv <= 4) {
        h.headerVersion = hv;
        h.pageSize = 4096;
        h.kernelSize = rd32(img.data() + OFF_KERNEL_SIZE);
        h.ramdiskSize = rd32(img.data() + OFF_RAMDISK_SIZE);
        h.osVersion = rd32(img.data() + V3_OFF_OSVER);
        h.headerSize = rd32(img.data() + V3_OFF_HDRSZ);
        if (img.size() >= V3_OFF_CMDLINE + 1536) {
            const char* c = (const char*)img.data() + V3_OFF_CMDLINE;
            size_t n = 0;
            while (n < 1536 && c[n]) ++n;
            h.cmdline.assign(c, n);
        }
        size_t bytes = (hv == 4) ? V4_HDR_SIZE : V3_HDR_SIZE;
        if (img.size() < bytes) return false;
        h.raw.assign(img.begin(), img.begin() + bytes);
        return true;
    }

    uint32_t ps = rd32(img.data() + OFF_PAGE_SIZE);
    if (ps < 512 || ps > 65536 || (ps & (ps - 1)) != 0) return false;

    h.headerVersion = hv;
    h.pageSize = ps;
    h.kernelSize = rd32(img.data() + OFF_KERNEL_SIZE);
    h.ramdiskSize = rd32(img.data() + OFF_RAMDISK_SIZE);
    h.secondSize = rd32(img.data() + OFF_SECOND_SIZE);
    h.osVersion = rd32(img.data() + OFF_OS_VERSION);

    char name[17] = {0};
    std::memcpy(name, img.data() + OFF_NAME, 16);
    h.name = name;

    char cmd[513] = {0};
    std::memcpy(cmd, img.data() + OFF_CMDLINE, 512);
    char extra[1025] = {0};
    std::memcpy(extra, img.data() + OFF_EXTRA_CMDLINE, 1024);
    h.cmdline = std::string(cmd) + std::string(extra);

    if (hv >= 1) {
        h.recoveryDtboSize = rd32(img.data() + OFF_RECV_DTBO_SZ);
        h.headerSize = rd32(img.data() + OFF_HEADER_SIZE);
    }
    if (hv >= 2) {
        h.dtbSize = rd32(img.data() + OFF_DTB_SIZE);
    }

    size_t bytes = (hv == 0) ? HDR_V0_SIZE : (hv == 1) ? HDR_V1_SIZE : HDR_V2_SIZE;
    if (img.size() < bytes) return false;
    h.raw.assign(img.begin(), img.begin() + bytes);
    return true;
}

// writeBootHeader: patches sizes into raw + pads to page; false on empty raw.
bool writeBootHeader(const BootHeader& h, std::vector<uint8_t>& out) {
    if (h.raw.empty()) return false;
    out = h.raw;
    wr32(out.data() + OFF_KERNEL_SIZE, h.kernelSize);
    wr32(out.data() + OFF_RAMDISK_SIZE, h.ramdiskSize);

    if (h.headerVersion < 3) {
        wr32(out.data() + OFF_SECOND_SIZE, h.secondSize);
        wr32(out.data() + OFF_PAGE_SIZE, h.pageSize);
        if (h.headerVersion >= 1) {
            wr32(out.data() + OFF_RECV_DTBO_SZ, h.recoveryDtboSize);
            wr32(out.data() + OFF_HEADER_SIZE, h.headerSize);
        }
        if (h.headerVersion >= 2) {
            wr32(out.data() + OFF_DTB_SIZE, h.dtbSize);
        }
    } else {
        wr32(out.data() + V3_OFF_HDRSZ, h.headerSize);
    }

    uint32_t space = (h.headerVersion < 3) ? h.pageSize : 4096;
    out.resize(alignUp((uint32_t)h.raw.size(), space), 0);
    return true;
}

// ---- sha1 (minimal, public-domain style) ----

// rol: rotate-left 32-bit.
static inline uint32_t rol(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }

struct Sha1 {
    uint32_t h[5] = {0x67452301u,0xEFCDAB89u,0x98BADCFEu,0x10325476u,0xC3D2E1F0u};
    uint64_t total = 0;
    uint8_t buf[64];
    size_t buflen = 0;

    // block: processes one 64-byte chunk through the sha1 rounds.
    void block(const uint8_t* p) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i)
            w[i] = (uint32_t)p[i*4]<<24 | (uint32_t)p[i*4+1]<<16
                 | (uint32_t)p[i*4+2]<<8 | (uint32_t)p[i*4+3];
        for (int i = 16; i < 80; ++i)
            w[i] = rol(w[i-3]^w[i-8]^w[i-14]^w[i-16], 1);
        uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4];
        for (int i = 0; i < 80; ++i) {
            uint32_t f,k;
            if (i<20)      { f=(b&c)|((~b)&d);      k=0x5A827999u; }
            else if (i<40) { f=b^c^d;               k=0x6ED9EBA1u; }
            else if (i<60) { f=(b&c)|(b&d)|(c&d);   k=0x8F1BBCDCu; }
            else           { f=b^c^d;               k=0xCA62C1D6u; }
            uint32_t t = rol(a,5)+f+e+k+w[i];
            e=d; d=c; c=rol(b,30); b=a; a=t;
        }
        h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e;
    }

    // update: appends bytes to running hash.
    void update(const uint8_t* p, size_t n) {
        total += n;
        while (n) {
            size_t take = 64 - buflen;
            if (take > n) take = n;
            std::memcpy(buf + buflen, p, take);
            buflen += take; p += take; n -= take;
            if (buflen == 64) { block(buf); buflen = 0; }
        }
    }

    // final: pads and writes 20-byte digest into out.
    void final(uint8_t out[20]) {
        uint64_t bits = total * 8;
        uint8_t pad = 0x80;
        update(&pad, 1);
        uint8_t z = 0;
        while (buflen != 56) update(&z, 1);
        uint8_t lenb[8];
        for (int i = 0; i < 8; ++i) lenb[i] = (uint8_t)(bits >> (56 - i*8));
        update(lenb, 8);
        for (int i = 0; i < 5; ++i) {
            out[i*4]   = (uint8_t)(h[i] >> 24);
            out[i*4+1] = (uint8_t)(h[i] >> 16);
            out[i*4+2] = (uint8_t)(h[i] >> 8);
            out[i*4+3] = (uint8_t)(h[i]);
        }
    }
};

// computeBootId: sha1 over kernel+ramdisk+second(+dtbo+dtb for v1/v2).
std::vector<uint8_t> computeBootId(const BootHeader& h,
                                   const std::vector<uint8_t>& kernel,
                                   const std::vector<uint8_t>& ramdisk,
                                   const std::vector<uint8_t>& second) {
    Sha1 s;
    auto feed = [&](const std::vector<uint8_t>& v) {
        uint32_t sz = (uint32_t)v.size();
        s.update(v.data(), v.size());
        uint8_t lb[4] = { (uint8_t)sz,(uint8_t)(sz>>8),(uint8_t)(sz>>16),(uint8_t)(sz>>24) };
        s.update(lb, 4);
    };
    feed(kernel);
    feed(ramdisk);
    feed(second);
    std::vector<uint8_t> id(20);
    s.final(id.data());
    return id;
}