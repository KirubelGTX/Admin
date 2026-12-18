// ZipStore.cc: builds /data/admin/backup/<name>.zip from /data/admin/tmp/<name>.
// Store only (no compression). Folders and symlinks are kept as they are.
// No zip64: max 65535 entries and 4 GB. Entry names are the mirrored full paths.

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include "ZipStore.h"

struct Entry {
    std::string name;
    uint32_t crc = 0;
    uint32_t size = 0;
    uint32_t offset = 0;
    uint32_t attr = 0;
    uint16_t dosTime = 0;
    uint16_t dosDate = 0;
};

struct Zip {
    int fd = -1;
    uint64_t pos = 0;
    std::vector<Entry> list;
};

static uint32_t crcTable[256];

// CrcUpdate: adds n bytes to a running crc32; uses crcTable
static uint32_t CrcUpdate(uint32_t crc, const unsigned char* p, size_t n) {
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            crcTable[i] = c;
        }
        ready = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < n; i++) crc = crcTable[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

// Put16: appends a 16 bit little endian number to s
static void Put16(std::string& s, uint16_t v) {
    s.push_back((char)(v & 0xFF));
    s.push_back((char)((v >> 8) & 0xFF));
}

// Put32: appends a 32 bit little endian number to s; calls Put16
static void Put32(std::string& s, uint32_t v) {
    Put16(s, (uint16_t)(v & 0xFFFF));
    Put16(s, (uint16_t)(v >> 16));
}

// DosStamp: converts a unix time to zip date and time; calls localtime_r
static void DosStamp(time_t t, uint16_t& dosTime, uint16_t& dosDate) {
    struct tm tmv;
    localtime_r(&t, &tmv);
    int year = tmv.tm_year + 1900;
    if (year < 1980) year = 1980;
    dosDate = (uint16_t)(((year - 1980) << 9) | ((tmv.tm_mon + 1) << 5) | tmv.tm_mday);
    dosTime = (uint16_t)((tmv.tm_hour << 11) | (tmv.tm_min << 5) | (tmv.tm_sec / 2));
}

// WriteZip: writes n bytes to the zip and moves pos, fails over 4 GB; calls write
static bool WriteZip(Zip& z, const void* data, size_t n) {
    if (z.pos + n > 0xFFFFFFFFull) {
        printf("zip too big: over 4 GB\n");
        return false;
    }
    const char* p = (const char*)data;
    size_t left = n;
    while (left > 0) {
        ssize_t w = write(z.fd, p, left);
        if (w <= 0) {
            printf("zip write failed\n");
            return false;
        }
        p += w;
        left -= w;
    }
    z.pos += n;
    return true;
}

// WriteHeader: writes the local header of an entry and notes its offset; calls Put16, Put32, WriteZip
static bool WriteHeader(Zip& z, Entry& e) {
    if (z.list.size() >= 65535) {
        printf("zip too big: over 65535 entries\n");
        return false;
    }
    e.offset = (uint32_t)z.pos;
    std::string h;
    Put32(h, 0x04034b50);
    Put16(h, 10);
    Put16(h, 0);
    Put16(h, 0);
    Put16(h, e.dosTime);
    Put16(h, e.dosDate);
    Put32(h, e.crc);
    Put32(h, e.size);
    Put32(h, e.size);
    Put16(h, (uint16_t)e.name.size());
    Put16(h, 0);
    h += e.name;
    return WriteZip(z, h.data(), h.size());
}

// AddSmall: adds a folder (empty data) or a symlink (data = link target); calls DosStamp, CrcUpdate, WriteHeader, WriteZip
static bool AddSmall(Zip& z, const std::string& name, const struct stat& st, const std::string& data) {
    Entry e;
    e.name = name;
    e.size = (uint32_t)data.size();
    e.crc = CrcUpdate(0, (const unsigned char*)data.data(), data.size());
    e.attr = ((uint32_t)st.st_mode << 16) | (S_ISDIR(st.st_mode) ? 0x10 : 0);
    DosStamp(st.st_mtime, e.dosTime, e.dosDate);
    if (!WriteHeader(z, e)) return false;
    if (!WriteZip(z, data.data(), data.size())) return false;
    z.list.push_back(e);
    return true;
}

// AddFile: adds one regular file, pass 1 for crc then pass 2 for copy; calls open, read, CrcUpdate, WriteHeader, WriteZip
static bool AddFile(Zip& z, const std::string& name, const std::string& path, const struct stat& st) {
    int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) {
        printf("cannot read: %s\n", path.c_str());
        return false;
    }
    Entry e;
    e.name = name;
    e.attr = (uint32_t)st.st_mode << 16;
    DosStamp(st.st_mtime, e.dosTime, e.dosDate);
    unsigned char buf[65536];
    uint64_t total = 0;
    uint32_t crc = 0;
    ssize_t n;
    while ((n = read(fd, buf, sizeof(buf))) > 0) {
        crc = CrcUpdate(crc, buf, n);
        total += n;
    }
    if (n < 0 || total > 0xFFFFFFFFull) {
        printf("cannot zip: %s\n", path.c_str());
        close(fd);
        return false;
    }
    e.crc = crc;
    e.size = (uint32_t)total;
    if (!WriteHeader(z, e)) {
        close(fd);
        return false;
    }
    lseek(fd, 0, SEEK_SET);
    uint64_t left = total;
    while (left > 0) {
        n = read(fd, buf, left < sizeof(buf) ? (size_t)left : sizeof(buf));
        if (n <= 0 || !WriteZip(z, buf, n)) {
            printf("file changed or write failed: %s\n", path.c_str());
            close(fd);
            return false;
        }
        left -= n;
    }
    close(fd);
    z.list.push_back(e);
    return true;
}

// Walk: adds everything under root/rel to the zip, folder first then contents; calls lstat, readlink, AddSmall, AddFile, opendir, readdir, Walk
static bool Walk(Zip& z, const std::string& root, const std::string& rel) {
    std::string full = rel.empty() ? root : root + "/" + rel;
    struct stat st;
    if (lstat(full.c_str(), &st) != 0) {
        printf("cannot read: %s\n", full.c_str());
        return false;
    }
    if (S_ISDIR(st.st_mode)) {
        if (!rel.empty() && !AddSmall(z, rel + "/", st, "")) return false;
        DIR* d = opendir(full.c_str());
        if (!d) {
            printf("cannot open folder: %s\n", full.c_str());
            return false;
        }
        bool ok = true;
        struct dirent* ent;
        while (ok && (ent = readdir(d)) != nullptr) {
            std::string n = ent->d_name;
            if (n == "." || n == "..") continue;
            ok = Walk(z, root, rel.empty() ? n : rel + "/" + n);
        }
        closedir(d);
        return ok;
    }
    if (S_ISLNK(st.st_mode)) {
        char link[4096];
        ssize_t n = readlink(full.c_str(), link, sizeof(link));
        if (n < 0) {
            printf("cannot read link: %s\n", full.c_str());
            return false;
        }
        return AddSmall(z, rel, st, std::string(link, n));
    }
    if (S_ISREG(st.st_mode)) return AddFile(z, rel, full, st);
    return true;
}

// WriteCentral: writes the central directory and the end record; calls Put16, Put32, WriteZip
static bool WriteCentral(Zip& z) {
    uint32_t start = (uint32_t)z.pos;
    for (const Entry& e : z.list) {
        std::string h;
        Put32(h, 0x02014b50);
        Put16(h, 0x0314);
        Put16(h, 10);
        Put16(h, 0);
        Put16(h, 0);
        Put16(h, e.dosTime);
        Put16(h, e.dosDate);
        Put32(h, e.crc);
        Put32(h, e.size);
        Put32(h, e.size);
        Put16(h, (uint16_t)e.name.size());
        Put16(h, 0);
        Put16(h, 0);
        Put16(h, 0);
        Put16(h, 0);
        Put32(h, e.attr);
        Put32(h, e.offset);
        h += e.name;
        if (!WriteZip(z, h.data(), h.size())) return false;
    }
    uint32_t size = (uint32_t)z.pos - start;
    std::string t;
    Put32(t, 0x06054b50);
    Put16(t, 0);
    Put16(t, 0);
    Put16(t, (uint16_t)z.list.size());
    Put16(t, (uint16_t)z.list.size());
    Put32(t, size);
    Put32(t, start);
    Put16(t, 0);
    return WriteZip(z, t.data(), t.size());
}

// ZipStore: zips /data/admin/tmp/<name> into /data/admin/backup/<name>.zip, no compression; calls mkdir, open, Walk, WriteCentral
bool ZipStore(const std::string& name) {
    std::string root = "/data/admin/tmp/" + name;
    std::string out = "/data/admin/backup/" + name + ".zip";
    if (mkdir("/data/admin/backup", 0775) != 0 && errno != EEXIST) {
        printf("cannot make folder: /data/admin/backup\n");
        return false;
    }
    Zip z;
    z.fd = open(out.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0664);
    if (z.fd < 0) {
        printf("cannot write: %s\n", out.c_str());
        return false;
    }
    bool ok = Walk(z, root, "") && WriteCentral(z);
    close(z.fd);
    if (!ok) {
        unlink(out.c_str());
        printf("zip failed\n");
        return false;
    }
    printf("zip done: %s (%zu entries)\n", out.c_str(), z.list.size());
    return true;
}