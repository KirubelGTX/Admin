// ManifestReader.cc: reads targetSdk out of a binary AndroidManifest.xml (the bytes from ZipReader).
// Walks the chunks, finds the uses-sdk tag, takes targetSdkVersion.
// No targetSdkVersion = minSdkVersion, no minSdkVersion = 1 (Android docs).

#include "ManifestReader.h"

#include <cstdint>
#include <string>

#include "ByteReader.h"

// ReadPoolString: gives string number index from the string pool chunk at pool (utf8 or utf16); calls ReadU16 and ReadU32
static bool ReadPoolString(const std::vector<unsigned char>& d, size_t pool, uint32_t index, std::string& out) {
    uint32_t stringCount = ReadU32(d, pool + 8);
    if (index >= stringCount) return false;
    bool isUtf8 = (ReadU32(d, pool + 16) & 0x100) != 0;
    size_t at = pool + ReadU32(d, pool + 20) + ReadU32(d, pool + ReadU16(d, pool + 2) + index * 4);
    if (at + 4 > d.size()) return false;
    out.clear();
    if (isUtf8) {
        size_t charLen = d[at] & 0x80 ? 2 : 1;
        at += charLen;
        size_t len = d[at] & 0x80 ? ((d[at] & 0x7f) << 8) | d[at + 1] : d[at];
        at += d[at] & 0x80 ? 2 : 1;
        if (at + len > d.size()) return false;
        out.assign(reinterpret_cast<const char*>(&d[at]), len);
    } else {
        size_t len = ReadU16(d, at);
        at += 2;
        if (len & 0x8000) { len = ((len & 0x7fff) << 16) | ReadU16(d, at); at += 2; }
        if (at + len * 2 > d.size()) return false;
        for (size_t i = 0; i < len; i++) out += static_cast<char>(ReadU16(d, at + i * 2));
    }
    return true;
}

// ReadTargetSdk: gives the app's targetSdk from the binary manifest bytes; calls ReadU16, ReadU32 and ReadPoolString
bool ReadTargetSdk(const std::vector<unsigned char>& manifest, long& targetSdk) {
    const std::vector<unsigned char>& d = manifest;
    if (d.size() < 16 || ReadU16(d, 0) != 0x0003) return false;
    size_t pool = 0;
    size_t pos = ReadU16(d, 2);
    while (pos + 8 <= d.size()) {
        uint32_t type = ReadU16(d, pos);
        uint32_t size = ReadU32(d, pos + 4);
        if (size < 8 || pos + size > d.size()) return false;
        if (type == 0x0001) pool = pos;
        if (type == 0x0102 && pool != 0) {
            size_t ext = pos + 16;
            std::string tag;
            if (ReadPoolString(d, pool, ReadU32(d, ext + 4), tag) && tag == "uses-sdk") {
                size_t attr = ext + ReadU16(d, ext + 8);
                uint32_t attrSize = ReadU16(d, ext + 10);
                uint32_t attrCount = ReadU16(d, ext + 12);
                long minSdk = 1;
                bool hasTarget = false;
                for (uint32_t i = 0; i < attrCount; i++, attr += attrSize) {
                    std::string name;
                    if (attr + 20 > d.size() || !ReadPoolString(d, pool, ReadU32(d, attr + 4), name)) return false;
                    if (d[attr + 15] != 0x10) continue;
                    if (name == "minSdkVersion") minSdk = ReadU32(d, attr + 16);
                    else if (name == "targetSdkVersion") { targetSdk = ReadU32(d, attr + 16); hasTarget = true; }
                }
                if (!hasTarget) targetSdk = minSdk;
                return true;
            }
        }
        pos += size;
    }
    return false;
}