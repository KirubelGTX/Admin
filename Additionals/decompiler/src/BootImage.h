// BootImage.h
// AOSP boot.img header parser and writer for versions 0-4.
// Stores raw header bytes so unknown fields are preserved on repack.
// Handles name, cmdline, sizes, page_size, os_version, sha1 id.
// Implementation in BootImage.cc.

#pragma once
#include <cstdint>
#include <string>
#include <vector>

// BootHeader: parsed boot.img header + raw bytes for safe repack.
struct BootHeader {
    uint32_t headerVersion = 0;
    uint32_t pageSize      = 2048;
    uint32_t kernelSize    = 0;
    uint32_t ramdiskSize   = 0;
    uint32_t secondSize    = 0;
    uint32_t dtbSize       = 0;
    uint32_t recoveryDtboSize = 0;
    uint32_t osVersion     = 0;
    uint32_t headerSize    = 0;
    std::string name;
    std::string cmdline;
    std::vector<uint8_t> raw;    // original header bytes
};

// alignUp: rounds n up to multiple of page.
uint32_t alignUp(uint32_t n, uint32_t page);

// parseBootHeader: reads magic + version, fills struct; false on bad magic.
bool parseBootHeader(const std::vector<uint8_t>& img, BootHeader& h);

// writeBootHeader: patches sizes into raw + pads to page; false on empty raw.
bool writeBootHeader(const BootHeader& h, std::vector<uint8_t>& out);

// computeBootId: sha1 over kernel+ramdisk+second(+dtbo+dtb for v1/v2).
std::vector<uint8_t> computeBootId(const BootHeader& h,
                                   const std::vector<uint8_t>& kernel,
                                   const std::vector<uint8_t>& ramdisk,
                                   const std::vector<uint8_t>& second);