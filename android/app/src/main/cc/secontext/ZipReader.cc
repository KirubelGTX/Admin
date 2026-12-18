// ZipReader.cc: pulls one file out of a zip (like base.apk) and unpacks it.
// Finds the file in the zip's central directory, then stored or deflate (zlib) unpacks it.
// Zip64 (files over 4GB) is not supported.

#include "ZipReader.h"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>

#include <zlib.h>

#include "ByteReader.h"

// ReadZipEntry: gives the unpacked bytes of entryName inside the zip at zipPath; calls ReadU16, ReadU32, inflateInit2, inflate
bool ReadZipEntry(const std::string& zipPath, const std::string& entryName, std::vector<unsigned char>& out) {
    std::ifstream file(zipPath, std::ios::binary);
    if (!file) return false;
    std::vector<unsigned char> d((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (d.size() < 22) return false;
    size_t eocd = d.size() - 22;
    while (ReadU32(d, eocd) != 0x06054b50) {
        if (eocd == 0) return false;
        eocd--;
    }
    uint32_t count = ReadU16(d, eocd + 10);
    size_t pos = ReadU32(d, eocd + 16);
    for (uint32_t i = 0; i < count; i++) {
        if (pos + 46 > d.size() || ReadU32(d, pos) != 0x02014b50) return false;
        uint32_t method = ReadU16(d, pos + 10);
        uint32_t packedSize = ReadU32(d, pos + 20);
        uint32_t fullSize = ReadU32(d, pos + 24);
        uint32_t nameLen = ReadU16(d, pos + 28);
        uint32_t extraLen = ReadU16(d, pos + 30);
        uint32_t commentLen = ReadU16(d, pos + 32);
        uint32_t localPos = ReadU32(d, pos + 42);
        std::string name(reinterpret_cast<const char*>(&d[pos + 46]), nameLen);
        pos += 46 + nameLen + extraLen + commentLen;
        if (name != entryName) continue;
        if (localPos + 30 > d.size() || ReadU32(d, localPos) != 0x04034b50) return false;
        size_t dataPos = localPos + 30 + ReadU16(d, localPos + 26) + ReadU16(d, localPos + 28);
        if (dataPos + packedSize > d.size()) return false;
        out.assign(fullSize, 0);
        if (method == 0) {
            if (packedSize != fullSize) return false;
            memcpy(out.data(), &d[dataPos], fullSize);
            return true;
        }
        if (method != 8) return false;
        z_stream zs;
        memset(&zs, 0, sizeof(zs));
        if (inflateInit2(&zs, -15) != Z_OK) return false;
        zs.next_in = &d[dataPos];
        zs.avail_in = packedSize;
        zs.next_out = out.data();
        zs.avail_out = fullSize;
        int result = inflate(&zs, Z_FINISH);
        inflateEnd(&zs);
        return result == Z_STREAM_END;
    }
    return false;
}