// Compress.h
// Detect and (de)compress boot.img sections: gzip, lz4, lz4 legacy,
// xz, lzma, bzip2. Ramdisk and kernel are often compressed.
// Uses zlib, liblz4, liblzma, libbz2.
// Implementation in Compress.cc.

#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Fmt: known compression formats, NONE = raw.
enum class Fmt { NONE, GZIP, LZ4, LZ4_LEGACY, XZ, LZMA, BZIP2 };

// detectFmt: looks at first bytes; returns NONE if not compressed.
Fmt detectFmt(const std::vector<uint8_t>& in);

// fmtName: printable name for logging, never null.
const char* fmtName(Fmt f);

// fmtExt: file extension without dot (".gz" -> "gz"), or "" for NONE.
const char* fmtExt(Fmt f);

// decompress: expands in to out using f; false on failure.
bool decompress(Fmt f, const std::vector<uint8_t>& in, std::vector<uint8_t>& out);

// compress: writes compressed form of in into out using f; false on failure.
bool compress(Fmt f, const std::vector<uint8_t>& in, std::vector<uint8_t>& out);