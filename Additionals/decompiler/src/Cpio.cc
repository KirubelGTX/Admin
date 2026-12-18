// Cpio.cc
// Implements newc cpio parse, serialize, extract, and build-from-dir.
// Uses only <filesystem>, <fstream>, <cstring>, <algorithm>.
// Preserves file mode bits. Skips device/fifo nodes.

#include "Cpio.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>

namespace fs = std::filesystem;

// hex8: reads 8 ASCII hex chars into uint32.
static uint32_t hex8(const uint8_t* p) {
    uint32_t v = 0;
    for (int i = 0; i < 8; ++i) {
        uint8_t c = p[i];
        v = (v << 4) | (c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
    }
    return v;
}

// putHex8: writes uint32 as 8 ASCII hex chars into buffer.
static void putHex8(uint8_t* p, uint32_t v) {
    static const char* hx = "0123456789abcdef";
    for (int i = 7; i >= 0; --i) { p[i] = hx[v & 0xf]; v >>= 4; }
}

// align4: rounds size up to multiple of 4.
static size_t align4(size_t n) { return (n + 3) & ~size_t(3); }

// parseCpio: parse 070701 bytes into Cpio; returns false on bad magic.
bool parseCpio(const std::vector<uint8_t>& in, Cpio& out) {
    out.entries.clear();
    size_t pos = 0;
    while (pos + 110 <= in.size()) {
        const uint8_t* h = in.data() + pos;
        if (std::memcmp(h, "070701", 6) != 0) break;
        uint32_t mode     = hex8(h + 14);
        uint32_t uid      = hex8(h + 22);
        uint32_t gid      = hex8(h + 30);
        uint32_t filesize = hex8(h + 54);
        uint32_t rdevmaj  = hex8(h + 78);
        uint32_t rdevmin  = hex8(h + 86);
        uint32_t namesize = hex8(h + 94);
        pos += 110;
        if (pos + namesize > in.size()) break;
        std::string name((const char*)in.data() + pos, namesize - 1);
        while (!name.empty() && name[0] == '/') name.erase(name.begin());
        pos = align4(pos + namesize);
        if (name == "TRAILER!!!") break;
        if (name == "." || name == "..") { pos = align4(pos + filesize); continue; }
        CpioEntry e;
        e.name = name;
        e.mode = mode; e.uid = uid; e.gid = gid;
        e.rdevmajor = rdevmaj; e.rdevminor = rdevmin;
        if (pos + filesize > in.size()) break;
        e.data.assign(in.begin() + pos, in.begin() + pos + filesize);
        pos = align4(pos + filesize);
        out.entries.push_back(std::move(e));
    }
    return true;
}

// serializeCpio: build 070701 bytes from Cpio, ends with TRAILER!!!.
std::vector<uint8_t> serializeCpio(const Cpio& c) {
    std::vector<uint8_t> out;
    auto push = [&](const void* p, size_t n) {
        const uint8_t* b = (const uint8_t*)p;
        out.insert(out.end(), b, b + n);
    };
    auto pad4 = [&]() { while (out.size() & 3) out.push_back(0); };

    auto emitHdr = [&](uint32_t ino, uint32_t mode, uint32_t uid, uint32_t gid,
                       uint32_t filesize, uint32_t rdevmaj, uint32_t rdevmin,
                       uint32_t namesize) {
        uint8_t h[110];
        std::memcpy(h, "070701", 6);
        putHex8(h + 6,  ino);
        putHex8(h + 14, mode);
        putHex8(h + 22, uid);
        putHex8(h + 30, gid);
        putHex8(h + 38, 1);
        putHex8(h + 46, 0);
        putHex8(h + 54, filesize);
        putHex8(h + 62, 0);
        putHex8(h + 70, 0);
        putHex8(h + 78, rdevmaj);
        putHex8(h + 86, rdevmin);
        putHex8(h + 94, namesize);
        putHex8(h + 102, 0);
        push(h, 110);
    };

    uint32_t ino = 300000;
    for (auto& e : c.entries) {
        emitHdr(ino++, e.mode, e.uid, e.gid,
                (uint32_t)e.data.size(), e.rdevmajor, e.rdevminor,
                (uint32_t)e.name.size() + 1);
        push(e.name.data(), e.name.size());
        out.push_back(0);
        pad4();
        push(e.data.data(), e.data.size());
        pad4();
    }
    emitHdr(ino, 0755, 0, 0, 0, 0, 0, 11);
    push("TRAILER!!!", 10);
    out.push_back(0);
    pad4();
    return out;
}

// extractCpio: writes every entry under dir; creates dirs, files, symlinks.
bool extractCpio(const Cpio& c, const std::string& dir) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    for (auto& e : c.entries) {
        fs::path p = fs::path(dir) / e.name;
        uint32_t type = e.mode & 0170000;
        if (type == 0040000) {
            fs::create_directories(p, ec);
        } else if (type == 0120000) {
            fs::create_directories(p.parent_path(), ec);
            fs::remove(p, ec);
            std::string tgt(e.data.begin(), e.data.end());
            fs::create_symlink(tgt, p, ec);
        } else {
            fs::create_directories(p.parent_path(), ec);
            fs::remove(p, ec);
            std::ofstream f(p, std::ios::binary);
            if (!f) { std::cerr << "extract failed at: [" << e.name << "] mode=0" << std::oct << e.mode << std::dec << " errno=" << errno << " (" << std::strerror(errno) << ")\n"; return false; }
            f.write((const char*)e.data.data(), e.data.size());
        }
        if (e.mode & 0777) fs::permissions(p, (fs::perms)(e.mode & 0777), ec);
    }
    return true;
}

// buildCpioFromDir: reads dir tree into Cpio; preserves perms; sorted.
bool buildCpioFromDir(const std::string& dir, Cpio& out) {
    out.entries.clear();
    fs::path base(dir);
    if (!fs::exists(base)) return false;

    std::vector<fs::path> items;
    std::error_code ec;
    for (auto& de : fs::recursive_directory_iterator(base, ec))
        items.push_back(de.path());
    std::sort(items.begin(), items.end());

    for (auto& p : items) {
        std::string rel = fs::relative(p, base, ec).generic_string();
        if (rel.empty() || rel == ".") continue;
        CpioEntry e;
        e.name = rel;
        auto st = fs::symlink_status(p, ec);
        uint32_t perms = (uint32_t)st.permissions() & 0777;
        if (fs::is_directory(st)) {
            e.mode = 0040000 | perms;
        } else if (fs::is_symlink(st)) {
            e.mode = 0120000 | (perms ? perms : 0777);
            auto tgt = fs::read_symlink(p, ec).generic_string();
            e.data.assign(tgt.begin(), tgt.end());
        } else if (fs::is_regular_file(st)) {
            e.mode = 0100000 | (perms ? perms : 0644);
            std::ifstream f(p, std::ios::binary);
            e.data.assign(std::istreambuf_iterator<char>(f), {});
        } else {
            continue;
        }
        out.entries.push_back(std::move(e));
    }
    return true;
}

// splitPipe: splits line by '|' into parts; used by manifest reader.
static std::vector<std::string> splitPipe(const std::string& line) {
    std::vector<std::string> parts;
    size_t start = 0;
    for (size_t i = 0; i <= line.size(); ++i) {
        if (i == line.size() || line[i] == '|') {
            parts.push_back(line.substr(start, i - start));
            start = i + 1;
        }
    }
    return parts;
}

// extractCpioWithManifest: extracts with ~N on conflicts; writes manifest sidecar.
bool extractCpioWithManifest(const Cpio& c, const std::string& dir, const std::string& manifestPath) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::ofstream mf(manifestPath);
    if (!mf) return false;
    mf << "# path-in-cpio|mode-octal|uid|gid|rdevmaj|rdevmin|folder-file\n";
    fs::path base(dir);
    for (auto& e : c.entries) {
        fs::path want = base / e.name;
        fs::path actual = want;
        std::string rel = e.name;
        uint32_t type = e.mode & 0170000;
        if (type != 0040000) {
            int n = 0;
            while (fs::exists(actual) || fs::is_symlink(actual)) {
                ++n;
                std::string sfx = "~" + std::to_string(n);
                actual = want.parent_path() / (want.filename().string() + sfx);
                rel = e.name + sfx;
            }
        }
        fs::create_directories(actual.parent_path(), ec);
        if (type == 0040000) {
            fs::create_directories(actual, ec);
        } else if (type == 0120000) {
            std::string tgt(e.data.begin(), e.data.end());
            fs::create_symlink(tgt, actual, ec);
        } else {
            std::ofstream f(actual, std::ios::binary);
            if (!f) { std::cerr << "extract fail " << e.name << "\n"; return false; }
            f.write((const char*)e.data.data(), e.data.size());
        }
        if (e.mode & 0777) fs::permissions(actual, (fs::perms)(e.mode & 0777), ec);
        mf << e.name << "|" << std::oct << e.mode << std::dec << "|"
           << e.uid << "|" << e.gid << "|"
           << e.rdevmajor << "|" << e.rdevminor << "|"
           << rel << "\n";
    }
    return true;
}

// buildCpioFromManifest: rebuilds cpio from folder + manifest, keeps duplicates.
bool buildCpioFromManifest(const std::string& dir, const std::string& manifestPath, Cpio& out) {
    out.entries.clear();
    std::ifstream mf(manifestPath);
    if (!mf) return false;
    std::string line;
    std::set<std::string> seen;
    std::error_code ec;
    fs::path base(dir);
    while (std::getline(mf, line)) {
        if (line.empty() || line[0] == '#') continue;
        auto parts = splitPipe(line);
        if (parts.size() != 7) continue;
        CpioEntry e;
        e.name = parts[0];
        e.mode = (uint32_t)std::stoul(parts[1], nullptr, 8);
        e.uid  = (uint32_t)std::stoul(parts[2]);
        e.gid  = (uint32_t)std::stoul(parts[3]);
        e.rdevmajor = (uint32_t)std::stoul(parts[4]);
        e.rdevminor = (uint32_t)std::stoul(parts[5]);
        std::string rel = parts[6];
        seen.insert(rel);
        fs::path fp = base / rel;
        auto st = fs::symlink_status(fp, ec);
        if (!fs::exists(st) && !fs::is_symlink(st)) {
            std::cerr << "warn: manifest path missing, dropping: " << e.name << "\n";
            continue;
        }
        uint32_t perms = (uint32_t)st.permissions() & 0777;
        if (fs::is_symlink(st)) {
            auto tgt = fs::read_symlink(fp, ec).generic_string();
            e.mode = 0120000 | (perms ? perms : 0777);
            e.data.assign(tgt.begin(), tgt.end());
        } else if (fs::is_directory(st)) {
            e.mode = 0040000 | (perms ? perms : 0755);
        } else if (fs::is_regular_file(st)) {
            e.mode = 0100000 | (perms ? perms : 0644);
            std::ifstream f(fp, std::ios::binary);
            e.data.assign(std::istreambuf_iterator<char>(f), {});
        } else {
            std::cerr << "warn: unsupported folder type, dropping: " << e.name << "\n";
            continue;
        }
        out.entries.push_back(std::move(e));
    }
    if (fs::exists(base, ec)) {
        for (auto& de : fs::recursive_directory_iterator(base, ec)) {
            auto p = de.path();
            std::string rel = p.lexically_relative(base).generic_string();
            if (rel.empty() || seen.count(rel)) continue;
            auto st = fs::symlink_status(p, ec);
            if (fs::is_directory(st)) continue;
            CpioEntry e;
            e.name = rel;
            uint32_t perms = (uint32_t)st.permissions() & 0777;
            if (fs::is_symlink(st)) {
                e.mode = 0120000 | (perms ? perms : 0777);
                auto tgt = fs::read_symlink(p, ec).generic_string();
                e.data.assign(tgt.begin(), tgt.end());
            } else if (fs::is_regular_file(st)) {
                e.mode = 0100000 | (perms ? perms : 0644);
                std::ifstream f(p, std::ios::binary);
                e.data.assign(std::istreambuf_iterator<char>(f), {});
            } else {
                continue;
            }
            out.entries.push_back(std::move(e));
        }
    }
    return true;
}