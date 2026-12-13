// ByteReader.cc: reads little-endian numbers (16-bit and 32-bit) out of a byte list.
// Shared by ZipReader and ManifestReader.

#include "ByteReader.h"

// ReadU16: reads a little-endian 16-bit number at pos; calls nothing
uint32_t ReadU16(const std::vector<unsigned char>& d, size_t pos) {
    return d[pos] | (d[pos + 1] << 8);
}

// ReadU32: reads a little-endian 32-bit number at pos; calls nothing
uint32_t ReadU32(const std::vector<unsigned char>& d, size_t pos) {
    return d[pos] | (d[pos + 1] << 8) | (d[pos + 2] << 16) | ((uint32_t)d[pos + 3] << 24);
}