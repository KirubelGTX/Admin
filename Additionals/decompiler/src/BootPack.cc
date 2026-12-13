// BootPack.cc
// Implements "boot pack <folder>" — rebuilds boot.img from unpacked files.
// Reads <folder>.header.txt, .kernel, .dtb, .ramdisk/ ; ignores .ramdisk.raw.
// Rebuilds cpio, recompresses in original fmt, writes new boot.img.
// Uses BootImage, Cpio, Compress, HeaderTxt, NameUtil. No own header.

#include "BootImage.h"
#include "Cpio.h"
#include "Compress.h"
#include "HeaderTxt.h"
#include "NameUtil.h"
#include <cstring>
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

// appendPad: appends v then zero pads out to alignUp(out.size, page).
static void appendPad(std::vector<uint8_t>& out, const std::vector<uint8_t>& v, uint32_t page) {
    out.insert(out.end(), v.begin(), v.end());
    while (out.size() % page != 0) out.push_back(0);
}

// parseOsVersion: "13.0.0" -> packed uint32 (a<<14|b<<7|c)<<11.
static uint32_t parseOsVersion(const std::string& s) {
    unsigned a=0,b=0,c=0;
    std::sscanf(s.c_str(), "%u.%u.%u", &a, &b, &c);
    return (((a & 0x7f) << 14) | ((b & 0x7f) << 7) | (c & 0x7f)) << 11;
}

// parseOsPatch: "2023-08" -> packed uint32 (y-2000)<<4 | m.
static uint32_t parseOsPatch(const std::string& s) {
    unsigned y=0,m=0;
    std::sscanf(s.c_str(), "%u-%u", &y, &m);
    return ((y - 2000) << 4) | (m & 0xf);
}

// runPack: entry point for "boot pack <folder>"; returns 0 on success.
int runPack(const std::string& folder) {
    fs::path base(folder);

    HeaderTxt ht;
    if (!readHeaderTxt(base.string() + "/header.txt", ht)) {
        std::cerr << "cannot read " << base.string() << "/header.txt\n";
        return 1;
    }

    std::vector<uint8_t> kernel;
    if (!loadFile(base.string() + "/kernel", kernel)) {
        std::cerr << "cannot read " << base.string() << "/kernel\n";
        return 1;
    }

    std::vector<uint8_t> dtb;
    loadFile(base.string() + "/dtb", dtb); // optional

    // Rebuild cpio from folder (ignore .ramdisk.raw)
    Cpio c;
    if (!buildCpioFromManifest(base.string() + "/ramdisk", base.string() + "/cpio.manifest", c)) {
        std::cerr << "cannot read manifest or folder\n";
        return 1;
    }
    std::vector<uint8_t> cpioBytes = serializeCpio(c);
    std::cout << "cpio rebuilt: " << c.entries.size()
              << " entries, " << cpioBytes.size() << " bytes\n";

    // Compress in original fmt
    Fmt ramFmt = Fmt::NONE;
    if      (ht.ramdiskFmt == "gzip")       ramFmt = Fmt::GZIP;
    else if (ht.ramdiskFmt == "lz4")        ramFmt = Fmt::LZ4;
    else if (ht.ramdiskFmt == "lz4_legacy") ramFmt = Fmt::LZ4_LEGACY;
    else if (ht.ramdiskFmt == "xz")         ramFmt = Fmt::XZ;
    else if (ht.ramdiskFmt == "lzma")       ramFmt = Fmt::LZMA;
    else if (ht.ramdiskFmt == "bzip2")      ramFmt = Fmt::BZIP2;

    std::vector<uint8_t> ramdisk;
    if (ramFmt == Fmt::NONE) {
        ramdisk = cpioBytes;
    } else {
        if (!compress(ramFmt, cpioBytes, ramdisk)) {
            std::cerr << "ramdisk compress failed (" << ht.ramdiskFmt << ")\n";
            return 1;
        }
    }
    std::cout << "ramdisk packed: " << ramdisk.size()
              << " bytes (" << ht.ramdiskFmt << ")\n";

    // Build header
    BootHeader h;
    h.headerVersion = ht.headerVersion;
    h.pageSize = ht.pageSize ? ht.pageSize : 4096;
    h.kernelSize = (uint32_t)kernel.size();
    h.ramdiskSize = (uint32_t)ramdisk.size();
    h.dtbSize = (uint32_t)dtb.size();
    h.recoveryDtboSize = 0;
    h.secondSize = 0;
    h.name = ht.name;
    h.cmdline = ht.cmdline;
    h.osVersion = parseOsVersion(ht.osVersion) | parseOsPatch(ht.osPatchLevel);

    // Load original raw header from unpack (preserves addr fields verbatim).
    std::vector<uint8_t> rawHdr;
    if (!loadFile(base.string() + "/header.bin", rawHdr)) {
        std::cerr << "cannot read " << base.string() << "/header.bin\n";
        return 1;
    }
    h.raw = rawHdr;
    if (h.headerVersion < 3) {
        std::memcpy(h.raw.data() + 44, &h.osVersion, 4);
        std::memset(h.raw.data() + 48, 0, 16);
        if (!h.name.empty()) {
            size_t n = h.name.size() < 16 ? h.name.size() : 16;
            std::memcpy(h.raw.data() + 48, h.name.data(), n);
        }
        std::memset(h.raw.data() + 64, 0, 512);
        size_t n1 = h.cmdline.size() < 512 ? h.cmdline.size() : 512;
        std::memcpy(h.raw.data() + 64, h.cmdline.data(), n1);
        std::memset(h.raw.data() + 608, 0, 1024);
        if (h.cmdline.size() > 512) {
            size_t n2 = h.cmdline.size() - 512;
            if (n2 > 1024) n2 = 1024;
            std::memcpy(h.raw.data() + 608, h.cmdline.data() + 512, n2);
        }
    }

    // Compose new image: header + kernel + ramdisk + second + dtbo + dtb
    std::vector<uint8_t> hdrBytes;
    if (!writeBootHeader(h, hdrBytes)) {
        std::cerr << "header write failed\n";
        return 1;
    }

    std::vector<uint8_t> out;
    out.insert(out.end(), hdrBytes.begin(), hdrBytes.end());
    appendPad(out, kernel, h.pageSize);
    appendPad(out, ramdisk, h.pageSize);
    if (!dtb.empty()) appendPad(out, dtb, h.pageSize);

    // Patch sizes into out header region (raw sits at start of out)
    std::memcpy(out.data() + 8,  &h.kernelSize, 4);
    std::memcpy(out.data() + 16, &h.ramdiskSize, 4);
    if (h.headerVersion >= 2)
        std::memcpy(out.data() + 1648, &h.dtbSize, 4);

    // Write id (sha1) if header has one
    if (h.headerVersion < 3) {
        auto id = computeBootId(h, kernel, ramdisk, {});
        std::memcpy(out.data() + 576, id.data(), id.size());
    }

    // Pick output name: <folder>.img if free, else -1, -2, ...
    std::string outName = nextFreeName(folder + ".img");
    if (!saveFile(outName, out)) {
        std::cerr << "cannot write " << outName << "\n";
        return 1;
    }
    std::cout << "wrote " << outName << " (" << out.size() << " bytes)\n";
    return 0;
}