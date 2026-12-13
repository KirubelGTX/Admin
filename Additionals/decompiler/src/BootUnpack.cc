// BootUnpack.cc
// Implements "boot unpack <img>" — splits boot.img and dumps pieces.
// Writes: <img>.kernel, <img>.dtb, <img>.ramdisk.raw,
//         <img>.ramdisk.cpio, <img>.header.txt, <img>.ramdisk/
// Uses BootImage, Cpio, Compress, HeaderTxt. No own header.

#include "BootImage.h"
#include "Cpio.h"
#include "Compress.h"
#include "HeaderTxt.h"
#include "NameUtil.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

namespace fs = std::filesystem;

// loadFile: slurps whole file into vector; false if missing.
static bool loadFile(const std::string& p, std::vector<uint8_t>& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), {});
    return true;
}

// saveFile: writes vector to path; false on io error.
static bool saveFile(const std::string& p, const std::vector<uint8_t>& v) {
    std::ofstream f(p, std::ios::binary);
    if (!f) return false;
    f.write((const char*)v.data(), v.size());
    return (bool)f;
}

// slice: copies [off, off+len) of src into dst; false if out of range.
static bool slice(const std::vector<uint8_t>& src, size_t off, size_t len, std::vector<uint8_t>& dst) {
    if (off + len > src.size()) return false;
    dst.assign(src.begin() + off, src.begin() + off + len);
    return true;
}

// stripExt: removes last extension from a path; "a/b.img" -> "a/b".
static std::string stripExt(const std::string& p) {
    fs::path q(p);
    return (q.parent_path() / q.stem()).string();
}

// runUnpack: entry point for "boot unpack <img>"; returns 0 on success.
int runUnpack(const std::string& imgPath) {
    std::vector<uint8_t> img;
    if (!loadFile(imgPath, img)) {
        std::cerr << "cannot open " << imgPath << "\n";
        return 1;
    }

    BootHeader h;
    if (!parseBootHeader(img, h)) {
        std::cerr << "not a boot.img\n";
        return 1;
    }

    std::cout << "header_version=" << h.headerVersion
              << " page_size=" << h.pageSize
              << " kernel=" << h.kernelSize
              << " ramdisk=" << h.ramdiskSize
              << " dtb=" << h.dtbSize << "\n";

    std::string base = nextFreeName(stripExt(imgPath));
    std::error_code dec;
    fs::create_directories(base, dec);
    uint32_t page = h.pageSize ? h.pageSize : 4096;

    size_t hdrBytes = (h.headerVersion >= 3) ? 4096 : alignUp((uint32_t)h.raw.size(), page);
    saveFile(base + "/header.bin", std::vector<uint8_t>(img.begin(), img.begin() + hdrBytes));

    size_t off = (h.headerVersion >= 3) ? 4096 : alignUp((uint32_t)h.raw.size(), page);

    std::vector<uint8_t> kernel, ramdisk, second, recvDtbo, dtb;
    if (!slice(img, off, h.kernelSize, kernel)) { std::cerr << "kernel slice oob\n"; return 1; }
    off += alignUp(h.kernelSize, page);
    if (!slice(img, off, h.ramdiskSize, ramdisk)) { std::cerr << "ramdisk slice oob\n"; return 1; }
    off += alignUp(h.ramdiskSize, page);
    if (h.secondSize) {
        if (!slice(img, off, h.secondSize, second)) { std::cerr << "second slice oob\n"; return 1; }
        off += alignUp(h.secondSize, page);
    }
    if (h.recoveryDtboSize) {
        if (!slice(img, off, h.recoveryDtboSize, recvDtbo)) { std::cerr << "dtbo slice oob\n"; return 1; }
        off += alignUp(h.recoveryDtboSize, page);
    }
    if (h.dtbSize) {
        if (!slice(img, off, h.dtbSize, dtb)) { std::cerr << "dtb slice oob\n"; return 1; }
    }

    saveFile(base + "/kernel", kernel);
    std::cout << "wrote " << base << "/kernel (" << kernel.size() << ")\n";

    if (!dtb.empty()) {
        saveFile(base + "/dtb", dtb);
        std::cout << "wrote " << base << "/dtb (" << dtb.size() << ")\n";
    }

    saveFile(base + "/ramdisk.raw", ramdisk);
    std::cout << "wrote " << base << "/ramdisk.raw (" << ramdisk.size() << ")\n";

    Fmt fmt = detectFmt(ramdisk);
    std::cout << "ramdisk fmt=" << fmtName(fmt) << "\n";

    std::vector<uint8_t> cpioBytes;
    if (fmt == Fmt::NONE) {
        cpioBytes = ramdisk;
    } else {
        if (!decompress(fmt, ramdisk, cpioBytes)) {
            std::cerr << "ramdisk decompress failed\n";
            return 1;
        }
    }
    saveFile(base + "/ramdisk.cpio", cpioBytes);
    std::cout << "wrote " << base << "/ramdisk.cpio (" << cpioBytes.size() << ")\n";

    Cpio c;
    if (!parseCpio(cpioBytes, c)) {
        std::cerr << "cpio parse failed\n";
        return 1;
    }
    std::string ramdir = base + "/ramdisk";
    if (!extractCpioWithManifest(c, ramdir, base + "/cpio.manifest")) {
        std::cerr << "cpio extract failed\n";
        return 1;
    }
    std::cout << "extracted " << c.entries.size() << " entries to " << ramdir << "\n";

    HeaderTxt ht;
    ht.headerVersion = h.headerVersion;
    ht.pageSize = h.pageSize;
    ht.name = h.name;
    ht.cmdline = h.cmdline;

    char buf[64];
    uint32_t v = h.osVersion >> 11;
    std::snprintf(buf, sizeof(buf), "%u.%u.%u",
                  (v >> 14) & 0x7f, (v >> 7) & 0x7f, v & 0x7f);
    ht.osVersion = buf;

    uint32_t p = h.osVersion & 0x7ff;
    std::snprintf(buf, sizeof(buf), "%u-%02u", (p >> 4) + 2000, p & 0xf);
    ht.osPatchLevel = buf;
    ht.ramdiskFmt = fmtName(fmt);

    writeHeaderTxt(base + "/header.txt", ht);
    std::cout << "wrote " << base << "/header.txt\n";

    return 0;
}