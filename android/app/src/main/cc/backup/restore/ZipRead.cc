// ZipRead.cc: reads a store-only zip made by backup.
// Puts every entry back in its original place (a/b -> /a/b).
// Folders and symlinks come back as they are, manifest.txt is only read.

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include "ZipRead.h"

struct Entry {
    std::string name;
    uint32_t size = 0;
    uint32_t offset = 0;
    uint32_t attr = 0;
};

// Get16: reads a 16 bit little endian number
static uint16_t Get16(const unsigned char* p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

// Get32: reads a 32 bit little endian number
static uint32_t Get32(const unsigned char* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// ReadAt: reads exactly n bytes at an offset; calls pread
static bool ReadAt(int fd, void* buf, size_t n, uint64_t off) {
    unsigned char* p = (unsigned char*)buf;
    while (n > 0) {
        ssize_t r = pread(fd, p, n, off);
        if (r <= 0) return false;
        p += r;
        off += r;
        n -= r;
    }
    return true;
}

// ListEntries: reads the central directory into a list; calls lseek, ReadAt, Get16, Get32
static bool ListEntries(int fd, std::vector<Entry>& out) {
    off_t end = lseek(fd, 0, SEEK_END);
    unsigned char t[22];
    if (end < 22 || !ReadAt(fd, t, 22, end - 22) || Get32(t) != 0x06054b50) {
        printf("not a backup zip\n");
        return false;
    }
    uint16_t count = Get16(t + 10);
    uint32_t cdSize = Get32(t + 12);
    uint32_t cdOff = Get32(t + 16);
    std::string cd(cdSize, 0);
    if (cdSize > 0 && !ReadAt(fd, &cd[0], cdSize, cdOff)) {
        printf("cannot read zip directory\n");
        return false;
    }
    const unsigned char* p = (const unsigned char*)cd.data();
    size_t pos = 0;
    for (uint16_t i = 0; i < count; i++) {
        if (pos + 46 > cdSize || Get32(p + pos) != 0x02014b50) {
            printf("bad zip directory\n");
            return false;
        }
        if (Get16(p + pos + 10) != 0) {
            printf("zip is not store-only\n");
            return false;
        }
        uint16_t nameLen = Get16(p + pos + 28);
        uint16_t extraLen = Get16(p + pos + 30);
        uint16_t commentLen = Get16(p + pos + 32);
        if (pos + 46 + nameLen > cdSize) {
            printf("bad zip directory\n");
            return false;
        }
        Entry e;
        e.size = Get32(p + pos + 24);
        e.attr = Get32(p + pos + 38);
        e.offset = Get32(p + pos + 42);
        e.name = std::string((const char*)p + pos + 46, nameLen);
        out.push_back(e);
        pos += 46 + nameLen + extraLen + commentLen;
    }
    return true;
}

// DataOffset: finds where the data of an entry starts; calls ReadAt, Get32, Get16
static bool DataOffset(int fd, const Entry& e, uint64_t& off) {
    unsigned char h[30];
    if (!ReadAt(fd, h, 30, e.offset) || Get32(h) != 0x04034b50) {
        printf("bad zip entry: %s\n", e.name.c_str());
        return false;
    }
    off = (uint64_t)e.offset + 30 + Get16(h + 26) + Get16(h + 28);
    return true;
}

// DestPath: turns entry a/b into /a/b, empty for manifest.txt; calls pop_back
static std::string DestPath(const std::string& name) {
    std::string rest = name;
    while (!rest.empty() && rest.back() == '/') rest.pop_back();
    if (rest.empty() || rest == "manifest.txt") return "";
    return "/" + rest;
}

// MakeDirs: creates a folder and all parents like mkdir -p; calls mkdir
static bool MakeDirs(const std::string& path) {
    for (size_t i = 1; i <= path.size(); i++) {
        if (i == path.size() || path[i] == '/') {
            std::string part = path.substr(0, i);
            if (mkdir(part.c_str(), 0755) != 0 && errno != EEXIST) {
                printf("cannot make folder: %s\n", part.c_str());
                return false;
            }
        }
    }
    return true;
}

// Extract: puts one entry in place (folder, symlink or file); calls DestPath, MakeDirs, DataOffset, ReadAt, symlink, open, write
static bool Extract(int fd, const Entry& e) {
    std::string dst = DestPath(e.name);
    if (dst.empty()) return true;
    uint32_t mode = e.attr >> 16;
    if (!e.name.empty() && e.name.back() == '/') return MakeDirs(dst);
    size_t slash = dst.find_last_of('/');
    if (slash > 0 && !MakeDirs(dst.substr(0, slash))) return false;
    uint64_t off;
    if (!DataOffset(fd, e, off)) return false;
    if (S_ISLNK(mode)) {
        std::string target(e.size, 0);
        if (e.size > 0 && !ReadAt(fd, &target[0], e.size, off)) {
            printf("cannot read link: %s\n", e.name.c_str());
            return false;
        }
        unlink(dst.c_str());
        if (symlink(target.c_str(), dst.c_str()) != 0) {
            printf("cannot make link: %s\n", dst.c_str());
            return false;
        }
        return true;
    }
    unlink(dst.c_str());
    int out = open(dst.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (out < 0) {
        printf("cannot write: %s\n", dst.c_str());
        return false;
    }
    char buf[65536];
    uint64_t left = e.size;
    bool ok = true;
    while (left > 0) {
        size_t n = left < sizeof(buf) ? (size_t)left : sizeof(buf);
        if (!ReadAt(fd, buf, n, off) || write(out, buf, n) != (ssize_t)n) {
            ok = false;
            break;
        }
        off += n;
        left -= n;
    }
    close(out);
    if (!ok) printf("restore failed: %s\n", dst.c_str());
    return ok;
}

// ZipManifestText: reads manifest.txt from the zip root into text; calls open, ListEntries, DataOffset, ReadAt
bool ZipManifestText(const std::string& zipPath, std::string& text) {
    int fd = open(zipPath.c_str(), O_RDONLY);
    if (fd < 0) {
        printf("cannot read: %s\n", zipPath.c_str());
        return false;
    }
    std::vector<Entry> list;
    bool ok = ListEntries(fd, list);
    bool found = false;
    for (size_t i = 0; ok && i < list.size(); i++) {
        if (list[i].name != "manifest.txt") continue;
        found = true;
        uint64_t off;
        text.assign(list[i].size, 0);
        ok = DataOffset(fd, list[i], off) && (list[i].size == 0 || ReadAt(fd, &text[0], list[i].size, off));
    }
    close(fd);
    if (ok && !found) {
        printf("manifest.txt not in zip\n");
        return false;
    }
    return ok;
}

// ZipExtract: puts every entry of the zip in its original place; calls open, ListEntries, Extract
bool ZipExtract(const std::string& zipPath) {
    int fd = open(zipPath.c_str(), O_RDONLY);
    if (fd < 0) {
        printf("cannot read: %s\n", zipPath.c_str());
        return false;
    }
    std::vector<Entry> list;
    bool ok = ListEntries(fd, list);
    for (size_t i = 0; ok && i < list.size(); i++) ok = Extract(fd, list[i]);
    close(fd);
    if (ok) printf("restore done: %zu entries\n", list.size());
    return ok;
}