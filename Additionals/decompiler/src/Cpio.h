// Cpio.h
// Reads and writes Linux "newc" cpio archives (magic 070701).
// Ramdisk in boot.img is a cpio archive, possibly compressed.
// Handles dirs, files, symlinks. Skips device nodes for now.
// Implementation in Cpio.cc.

#pragma once
#include <cstdint>
#include <string>
#include <vector>

// CpioEntry: one file/dir/symlink inside the archive.
struct CpioEntry {
    std::string          name;      // normalized, no leading slash
    uint32_t             mode = 0;  // type + permissions
    uint32_t             uid  = 0;
    uint32_t             gid  = 0;
    uint32_t             rdevmajor = 0;
    uint32_t             rdevminor = 0;
    std::vector<uint8_t> data;      // file bytes, or symlink target
};

// Cpio: list of entries in archive order.
struct Cpio {
    std::vector<CpioEntry> entries;
};

// parseCpio: parse 070701 bytes into Cpio; returns false on bad magic.
bool parseCpio(const std::vector<uint8_t>& in, Cpio& out);

// serializeCpio: build 070701 bytes from Cpio, ends with TRAILER!!!.
std::vector<uint8_t> serializeCpio(const Cpio& c);

// extractCpio: writes every entry under dir; creates dirs, files, symlinks.
bool extractCpio(const Cpio& c, const std::string& dir);

// buildCpioFromDir: reads dir tree into Cpio; preserves perms; sorted.
bool buildCpioFromDir(const std::string& dir, Cpio& out);

// extractCpioWithManifest: extracts with ~N on conflicts; writes manifest sidecar.
bool extractCpioWithManifest(const Cpio& c, const std::string& dir, const std::string& manifestPath);

// buildCpioFromManifest: rebuilds cpio from folder + manifest, keeps duplicates.
bool buildCpioFromManifest(const std::string& dir, const std::string& manifestPath, Cpio& out);