// Loader.cc — one-shot APK resource extractor. Fired by AdminApplication
// walks ZIP central dir, inflates every kTable entry to /data/admin, and
// extracts every "notificationsound*" entry to /data/admin/Sounds. Per
// entry: XXH64 src vs dst — match skip, mismatch unlink+copy. At exit:
// if old almighty socket alive → RESTART ALL + START to /data/admin/su;
// else fork almighty (which sends START). Log flushed to /data/admin/loader.log.

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#include <cctype>
#include <string>
#include <vector>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <zlib.h>
#include <thread>
#include <mutex>
#include <queue>
#include <condition_variable>
#define XXH_INLINE_ALL
#include "xxhash.h"
#undef XXH_INLINE_ALL


#define SOUNDS_DIR  "/data/admin/Sounds"
#define LOADER_LOG  "/data/admin/loader.log"

// g_log — whole-run log buffer, written ONLY by loggerLoop, flushed to LOADER_LOG at exit. 📝
static std::string g_log;

// logger state — workers enqueue lines, one logger thread drains into g_log. 🔒
static std::mutex g_logMutex;
static std::condition_variable g_logCv;
static std::queue<std::string> g_logQueue;
static bool g_logDone = false;
static std::thread g_loggerThread;

// struct:Entry — one APK entry to extract. uid/gid = -1 means leave as-is.
struct Entry {
    const char* src;
    const char* dst;
    int mode;
    int uid;
    int gid;
};

// static table of every file the app needs at runtime.
static const Entry kTable[] = {
    { "res/raw/localblaster",    "/data/admin/daemons/LocalBlaster",       0755, 0, 0 },
    { "res/raw/musicdaemon",     "/data/admin/daemons/MusicDaemon",        0755, 0, 0 },
    { "res/raw/filemanager",     "/data/admin/daemons/FileManager",        0755, 0, 0 },
    { "res/raw/cashmem",         "/data/admin/daemons/CASHMEM",            0755, 0, 0 },
    { "res/raw/touchserver",     "/data/admin/daemons/TouchServer",        0755, 0, 0 },
    { "res/raw/uimd",            "/data/admin/daemons/UIMD",               0755, 0, 0 },
    { "res/raw/launcher",        "/data/admin/daemons/Launcher",           0755, 0, 0 },
    { "res/raw/protect",         "/data/admin/daemons/protect",            0755, 0, 0 },
    { "res/raw/alarmd",          "/data/admin/daemons/alarmd",             0755, 0, 0 },
    { "res/raw/almighty",        "/data/admin/daemons/almighty",           0755, 0, 0 },
    { "res/raw/modhelper",       "/data/admin/daemons/ModHelper",          0755, 0, 0 },
    { "res/raw/fbr",             "/data/admin/daemons/FBR.dex",            0444, 0, 0 },
    { "res/raw/focus",           "/data/admin/daemons/Focus",              0777, 0, 0 },
    { "res/raw/focusocket",      "/data/admin/lib64/FocusSocket.so",       0777, 0, 0 },
    { "res/raw/connector",       "/data/admin/modules/Connector.ko",       0644, 0, 0 },
    { "res/raw/usbc",            "/data/admin/lib64/usbc.so",              0755, 0, 0 },
    { "res/raw/daemons.list",    "/data/admin/daemons/Daemons.list",       0644, 0, 0 },
    { "res/raw/uimdstream",      "/data/admin/lib64/Stream.so",            0777, 0, 0 },
    { "res/raw/encoder",         "/data/admin/lib64/Encoder.so",           0777, 0, 0 },
    { "res/raw/glasssnap",       "/data/admin/lib64/GlassOpt.so",          0777, 0, 0 },
    { "res/raw/gestureengine",   "/data/admin/lib64/GestureEngine.so",     0777, 0, 0 },
    { "res/raw/fontengine",      "/data/admin/lib64/FontEngine.so",        0777, 0, 0 },
    { "res/raw/patternscreener", "/data/admin/lib64/PatternScreen.so",     0777, 0, 0 },
    { "res/raw/clipmanager",     "/data/admin/daemons/clipboard",          0777, 0, 0 },
    { "res/raw/idm",             "/data/admin/modules/idm.ko",             0644, 0, 0 },
    { "res/raw/frameblocker",    "/data/admin/modules/FrameBlocker.ko",    0644, 0, 0 },
    { "res/raw/sshook.so",       "/data/admin/lib64/sshook.so",            0777, 0, 0 },
    { "res/raw/ssobserver.so",   "/data/admin/lib64/ssobserver.so",        0777, 0, 0 },
    { "res/raw/ppm_toggle.sh",   "/data/admin/scripts/ppm_toggle.sh",      0755, 0, 0 },
    { "res/raw/governor_tool.sh","/data/admin/scripts/governor_tool.sh",   0755, 0, 0 },
    { "res/raw/vcore_opp.sh",    "/data/admin/scripts/vcore_opp.sh",       0755, 0, 0 },
    { "res/raw/gpu_control.sh",  "/data/admin/scripts/gpu_control.sh",     0755, 0, 0 },
    { "res/raw/iconscreenshot.xml","/data/admin/Icons/Screenshot.xml",     0644, 0, 0 },
    { "res/raw/iconvideo.xml",    "/data/admin/Icons/Video.xml",           0644, 0, 0 },
    { "res/raw/iconcancel.xml",   "/data/admin/Icons/Cancel.xml",          0644, 0, 0 },
    { "res/raw/iconunblock.xml",  "/data/admin/Icons/Unblock.xml",         0644, 0, 0 },
    { "res/raw/iconsavelocally.xml","/data/admin/Icons/SaveLocally.xml",   0644, 0, 0 },
    { "res/raw/iconsend2pc.xml",  "/data/admin/Icons/Send2Pc.xml",         0644, 0, 0 },
    { "res/raw/netcon",           "/data/admin/daemons/netcon",           0755, 0, 0 },
    { "res/raw/tailscaled",       "/data/admin/daemons/tailscaled",       0755, 0, 0 },
    { "res/raw/tailscale",        "/data/admin/daemons/tailscale",        0755, 0, 0 },
    { "res/raw/netcon_setup.sh",  "/data/admin/NetCon/setup.sh",          0755, 0, 0 },
    { "res/raw/autokillhelper.so", "/data/admin/lib64/AutoKillHelper.so",  0777, 0, 0 },
    { "res/raw/libalarmsocket.so",        "/data/admin/lib64/libalarmsocket.so",        0755, 0, 0 },
    { "res/raw/libauthenticator.so",      "/data/admin/lib64/libauthenticator.so",      0755, 0, 0 },
    { "res/raw/libavalancheengine.so",    "/data/admin/lib64/libavalancheengine.so",    0755, 0, 0 },
    { "res/raw/libdaemonsocketmanager.so","/data/admin/lib64/libdaemonsocketmanager.so",0755, 0, 0 },
    { "res/raw/libfilemanager.so",        "/data/admin/lib64/libfilemanager.so",        0755, 0, 0 },
    { "res/raw/libfocustracker.so",       "/data/admin/lib64/libfocustracker.so",       0755, 0, 0 },
    { "res/raw/libiconmanager.so",        "/data/admin/lib64/libiconmanager.so",        0755, 0, 0 },
    { "res/raw/libnotificationmanager.so","/data/admin/lib64/libnotificationmanager.so",0755, 0, 0 },
    { "res/raw/libremindersocket.so",     "/data/admin/lib64/libremindersocket.so",     0755, 0, 0 },
    { "res/raw/libsoundengine.so",        "/data/admin/lib64/libsoundengine.so",        0755, 0, 0 },
    { "res/raw/libshell.so",              "/data/admin/lib64/libshell.so",              0755, 0, 0 },
    { "res/raw/libsocketmanager.so",      "/data/admin/lib64/libsocketmanager.so",      0755, 0, 0 },
    { "res/raw/libtouchsocket.so",        "/data/admin/lib64/libtouchsocket.so",        0755, 0, 0 },
    { "res/raw/secontext",                "/data/admin/bin/SeContext",                  0777, 0, 0 },
    { "res/raw/backup",                   "/data/admin/bin/backup",                     0777, 0, 0 },
    { "res/raw/restore",                  "/data/admin/bin/restore",                    0777, 0, 0 },
};

// function:rd32 — little-endian 32-bit read. calls: nothing.
static uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// function:rd16 — little-endian 16-bit read. calls: nothing.
static uint16_t rd16(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

// function:mkdirP — create every parent dir on a path. calls: mkdir, strlen.
static void mkdirP(const char* path) {
    char tmp[512];
    size_t len;
    char* p;
    strncpy(tmp, path, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = '\0';
    len = strlen(tmp);
    if (len == 0) return;
    if (tmp[len - 1] == '/') tmp[len - 1] = '\0';
    for (p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0777);
            *p = '/';
        }
    }
    mkdir(tmp, 0777);
}

// function:readWholeFile — read path into malloc'd buffer, return ptr + size. null on fail. calls: fopen, fseek, ftell, fread, fclose.
static uint8_t* readWholeFile(const char* path, size_t* outSize) {
    FILE* f = fopen(path, "rb");
    long sz;
    uint8_t* buf;
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return nullptr; }
    buf = (uint8_t*)malloc((size_t)sz);
    if (!buf) { fclose(f); return nullptr; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return nullptr; }
    fclose(f);
    *outSize = (size_t)sz;
    return buf;
}

// function:findApkEntry — walk ZIP central directory in apk[], find first entry whose name matches, fill method/compSize/uncompSize and set data to start of payload. true on hit. calls: rd32, rd16.
static bool findApkEntry(const uint8_t* apk, size_t apkSize, const std::string& name,
                         uint16_t& method, uint32_t& compSize, uint32_t& uncompSize,
                         const uint8_t*& data) {
    size_t eocd = 0;
    size_t i;
    uint32_t cdOff;
    uint16_t count;
    size_t p;
    int n;
    if (apkSize < 22) return false;
    for (i = apkSize - 22; ; i--) {
        if (rd32(apk + i) == 0x06054b50UL) { eocd = i; break; }
        if (i == 0) return false;
    }
    count = rd16(apk + eocd + 10);
    cdOff = rd32(apk + eocd + 16);
    p = cdOff;
    for (n = 0; n < count; n++) {
        uint16_t nameLen, extraLen, cmtLen;
        uint32_t localOff;
        std::string entryName;
        if (p + 46 > apkSize) return false;
        if (rd32(apk + p) != 0x02014b50UL) return false;
        method     = rd16(apk + p + 10);
        compSize   = rd32(apk + p + 20);
        uncompSize = rd32(apk + p + 24);
        nameLen    = rd16(apk + p + 28);
        extraLen   = rd16(apk + p + 30);
        cmtLen     = rd16(apk + p + 32);
        localOff   = rd32(apk + p + 42);
        entryName.assign((const char*)(apk + p + 46), nameLen);
        if (entryName == name) {
            uint16_t lhNameLen, lhExtraLen;
            if (localOff + 30 > apkSize) return false;
            lhNameLen  = rd16(apk + localOff + 26);
            lhExtraLen = rd16(apk + localOff + 28);
            data = apk + localOff + 30 + lhNameLen + lhExtraLen;
            return true;
        }
        p += 46 + nameLen + extraLen + cmtLen;
    }
    return false;
}

// function:inflateRaw — raw-deflate decompress in→out. true on success. calls: inflateInit2, inflate, inflateEnd.
static bool inflateRaw(const uint8_t* in, size_t inSize, uint8_t* out, size_t outSize) {
    z_stream zs;
    int rc;
    memset(&zs, 0, sizeof(zs));
    zs.next_in = (Bytef*)in;
    zs.avail_in = (uInt)inSize;
    zs.next_out = out;
    zs.avail_out = (uInt)outSize;
    if (inflateInit2(&zs, -15) != Z_OK) return false;
    rc = inflate(&zs, Z_FINISH);
    inflateEnd(&zs);
    return rc == Z_STREAM_END;
}

// ===== ARSC resolver — R8/shrinkResources renames res/raw/* paths =====
// function:arscRd16 — little-endian 16-bit read. calls: nothing.
static uint16_t arscRd16(const uint8_t* p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
// function:arscRd32 — little-endian 32-bit read. calls: nothing.
static uint32_t arscRd32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

// function:arscGetString — read one string from a ResStringPool chunk by index. calls: arscRd16, arscRd32.
static std::string arscGetString(const uint8_t* pool, size_t poolSize, uint32_t idx) {
    if (!pool || poolSize < 28) return "";
    uint32_t stringCount  = arscRd32(pool + 8);
    uint32_t flags        = arscRd32(pool + 16);
    uint32_t stringsStart = arscRd32(pool + 20);
    if (idx >= stringCount) return "";
    if (28 + (size_t)stringCount * 4 > poolSize) return "";
    uint32_t strOff = arscRd32(pool + 28 + idx * 4);
    size_t p = (size_t)stringsStart + strOff;
    if (p >= poolSize) return "";
    if (flags & (1u << 8)) {
        p++;
        if (p >= poolSize) return "";
        uint32_t u8len = pool[p++];
        if (u8len & 0x80) { if (p >= poolSize) return ""; u8len = ((u8len & 0x7F) << 8) | pool[p++]; }
        if (p + u8len > poolSize) return "";
        return std::string((const char*)(pool + p), u8len);
    } else {
        if (p + 2 > poolSize) return "";
        uint32_t u16len = arscRd16(pool + p); p += 2;
        if (u16len & 0x8000) { if (p + 2 > poolSize) return ""; u16len = ((u16len & 0x7FFF) << 16) | arscRd16(pool + p); p += 2; }
        if (p + (size_t)u16len * 2 > poolSize) return "";
        std::string out;
        out.reserve(u16len);
        for (uint32_t i = 0; i < u16len; i++) {
            uint16_t c = arscRd16(pool + p + i * 2);
            out.push_back(c < 0x80 ? (char)c : '?');
        }
        return out;
    }
}

// function:arscLookupEntryPath — walk resources.arsc, find type+entry, return real path. calls: arscRd16, arscRd32, arscGetString.
static std::string arscLookupEntryPath(const uint8_t* arsc, size_t arscSize,
                                       const std::string& typeName, const std::string& entryName) {
    if (!arsc || arscSize < 12) return "";
    if (arscRd16(arsc) != 0x0002) return "";
    uint16_t headerSize = arscRd16(arsc + 2);
    uint32_t tableSize  = arscRd32(arsc + 4);
    if (tableSize > arscSize) return "";
    size_t off = headerSize;
    if (off + 8 > arscSize) return "";
    if (arscRd16(arsc + off) != 0x0001) return "";
    uint32_t strPoolSize = arscRd32(arsc + off + 4);
    if (off + strPoolSize > arscSize) return "";
    const uint8_t* globalPool = arsc + off;
    size_t globalPoolSize = strPoolSize;
    off += strPoolSize;
    while (off + 8 <= arscSize) {
        uint16_t pkgType    = arscRd16(arsc + off);
        uint16_t pkgHdrSize = arscRd16(arsc + off + 2);
        uint32_t pkgSize    = arscRd32(arsc + off + 4);
        if (pkgSize == 0 || off + pkgSize > arscSize) break;
        if (pkgType != 0x0200 || pkgHdrSize < 284) { off += pkgSize; continue; }
        uint32_t typeStringsOff = arscRd32(arsc + off + 268);
        uint32_t keyStringsOff  = arscRd32(arsc + off + 276);
        if (typeStringsOff >= pkgSize || keyStringsOff >= pkgSize) { off += pkgSize; continue; }
        const uint8_t* typePool = arsc + off + typeStringsOff;
        uint32_t typeCount = arscRd32(typePool + 8);
        int foundTypeId = -1;
        for (uint32_t i = 0; i < typeCount; i++)
            if (arscGetString(typePool, pkgSize - typeStringsOff, i) == typeName) { foundTypeId = (int)i; break; }
        if (foundTypeId < 0) { off += pkgSize; continue; }
        const uint8_t* keyPool = arsc + off + keyStringsOff;
        uint32_t keyCount = arscRd32(keyPool + 8);
        int foundKeyIdx = -1;
        for (uint32_t i = 0; i < keyCount; i++)
            if (arscGetString(keyPool, pkgSize - keyStringsOff, i) == entryName) { foundKeyIdx = (int)i; break; }
        if (foundKeyIdx < 0) { off += pkgSize; continue; }
        size_t p = pkgHdrSize;
        while (p + 8 <= pkgSize) {
            uint16_t chType    = arscRd16(arsc + off + p);
            uint16_t chHdrSize = arscRd16(arsc + off + p + 2);
            uint32_t chSize    = arscRd32(arsc + off + p + 4);
            if (chSize == 0 || p + chSize > pkgSize) break;
            if (chType == 0x0201) {
                uint8_t  typeId       = *(arsc + off + p + 8);
                uint8_t  typeFlags    = *(arsc + off + p + 9);
                uint32_t entryCount   = arscRd32(arsc + off + p + 12);
                uint32_t entriesStart = arscRd32(arsc + off + p + 16);
                if (typeId == (uint8_t)(foundTypeId + 1)) {
                    const uint8_t* offs = arsc + off + p + chHdrSize;
                    bool sparse = (typeFlags & 0x01) != 0;
                    for (uint32_t e = 0; e < entryCount; e++) {
                        if ((size_t)(chHdrSize + e * 4 + 4) > chSize) break;
                        uint32_t entryOff;
                        if (sparse) {
                            uint16_t sidx = arscRd16(offs + e * 4);
                            uint16_t soff = arscRd16(offs + e * 4 + 2);
                            if (sidx != (uint16_t)foundKeyIdx) continue;
                            entryOff = (uint32_t)soff * 4;
                        } else {
                            entryOff = arscRd32(offs + e * 4);
                            if (entryOff == 0xFFFFFFFFu) continue;
                        }
                        size_t ep = (size_t)entriesStart + entryOff;
                        if (ep + 8 > chSize) continue;
                        const uint8_t* entry = arsc + off + p + ep;
                        uint16_t entrySize = arscRd16(entry);
                        uint32_t key = arscRd32(entry + 4);
                        if ((int)key != foundKeyIdx) continue;
                        size_t vp = ep + entrySize;
                        if (vp + 8 > chSize) continue;
                        const uint8_t* val = arsc + off + p + vp;
                        if (*(val + 3) != 0x03) continue;
                        return arscGetString(globalPool, globalPoolSize, arscRd32(val + 4));
                    }
                }
            }
            p += chSize;
        }
        off += pkgSize;
    }
    return "";
}

// function:resolveResName — "res/<type>/<entry>" -> real path via ARSC; falls back to src. calls: findApkEntry, inflateRaw, arscLookupEntryPath.
static std::string resolveResName(const uint8_t* apk, size_t apkSize, const char* src) {
    std::string s = src;
    if (s.rfind("res/", 0) != 0) return s;
    size_t slash1 = s.find('/', 4);
    if (slash1 == std::string::npos) return s;
    std::string typePart  = s.substr(4, slash1 - 4);
    std::string entryName = s.substr(slash1 + 1);
    size_t dash = typePart.find('-');
    if (dash != std::string::npos) typePart = typePart.substr(0, dash);
    std::string lowerEntry = entryName;
    for (auto& c : lowerEntry) c = (char)tolower((unsigned char)c);
    uint16_t method = 0;
    uint32_t compSize = 0, uncompSize = 0;
    const uint8_t* data = nullptr;
    if (!findApkEntry(apk, apkSize, "resources.arsc", method, compSize, uncompSize, data)) return s;
    std::vector<uint8_t> inflated;
    const uint8_t* arscPtr = data;
    size_t arscSize = compSize;
    if (method == 8) {
        inflated.resize(uncompSize);
        if (!inflateRaw(data, compSize, inflated.data(), uncompSize)) return s;
        arscPtr = inflated.data();
        arscSize = uncompSize;
    } else if (method != 0) return s;
    std::string r = arscLookupEntryPath(arscPtr, arscSize, typePart, entryName);
    if (r.empty() && lowerEntry != entryName)
        r = arscLookupEntryPath(arscPtr, arscSize, typePart, lowerEntry);
    if (r.empty()) {
        size_t dot = lowerEntry.find_last_of('.');
        if (dot != std::string::npos)
            r = arscLookupEntryPath(arscPtr, arscSize, typePart, lowerEntry.substr(0, dot));
    }
    return r.empty() ? s : r;
}

// function:writeFileWithMeta — create dst file with mode/uid/gid, write bytes. mkdirP dst parent first. true on success. calls: mkdirP, fopen, fwrite, fchmod, fchown, fclose.
static bool writeFileWithMeta(const char* dst, const uint8_t* bytes, size_t len, int mode, int uid, int gid) {
    FILE* f;
    char parent[512];
    const char* slash;
    strncpy(parent, dst, sizeof(parent) - 1);
    parent[sizeof(parent) - 1] = '\0';
    slash = strrchr(parent, '/');
    if (slash && slash != parent) {
        size_t n = (size_t)(slash - parent);
        parent[n] = '\0';
        mkdirP(parent);
    }
    f = fopen(dst, "wb");
    if (!f) return false;
    if (len && fwrite(bytes, 1, len, f) != len) { fclose(f); return false; }
    fflush(f);
    int fd = fileno(f);
    fchmod(fd, mode);
    if (uid >= 0 || gid >= 0) fchown(fd, uid, gid);
    fclose(f);
    return true;
}

// function:logLine — enqueues one line for the logger thread, never writes g_log directly. calls: g_logCv.notify_one.
static void logLine(const std::string& line) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    g_logQueue.push(line);
    g_logCv.notify_one();
}

// function:loggerLoop — single background thread, drains g_logQueue into g_log until g_logDone is set. calls: g_logCv.wait.
static void loggerLoop() {
    while (true) {
        std::string line;
        {
            std::unique_lock<std::mutex> lock(g_logMutex);
            g_logCv.wait(lock, []{ return !g_logQueue.empty() || g_logDone; });
            if (g_logQueue.empty() && g_logDone) return;
            line = std::move(g_logQueue.front());
            g_logQueue.pop();
        }
        g_log += line;
        g_log += '\n';
    }
}

// function:hashFile — streams file in 64KB chunks, returns XXH64 digest or 0 on error. calls: open, read, close, XXH64_*.
static XXH64_hash_t hashFile(const char* path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    XXH64_state_t* st = XXH64_createState();
    if (!st) { close(fd); return 0; }
    XXH64_reset(st, 0);
    uint8_t chunk[65536];
    ssize_t n;
    bool ok = true;
    while ((n = read(fd, chunk, sizeof(chunk))) > 0) {
        XXH64_update(st, chunk, (size_t)n);
    }
    if (n < 0) ok = false;
    close(fd);
    XXH64_hash_t h = ok ? XXH64_digest(st) : 0;
    XXH64_freeState(st);
    return h;
}

// function:writeFileHashed — XXH64 src vs dst, skip on match, unlink+copy on mismatch. calls: logLine, hashFile, unlink, writeFileWithMeta.
static bool writeFileHashed(const char* dst, const uint8_t* bytes, size_t len, int mode, int uid, int gid) {
    XXH64_hash_t srcHash = XXH64(bytes, len, 0);
    struct stat st{};
    if (stat(dst, &st) == 0 && S_ISREG(st.st_mode)) {
        XXH64_hash_t dstHash = hashFile(dst);
        if (dstHash != 0 && dstHash == srcHash) {
            logLine(std::string("SKIP    ") + dst);
            return true;
        }
        logLine(std::string("ERASE   ") + dst + " (hash mismatch)");
        unlink(dst);
    } else {
        logLine(std::string("WRITE   ") + dst + " (new)");
    }
    bool ok = writeFileWithMeta(dst, bytes, len, mode, uid, gid);
    if (!ok) logLine(std::string("FAIL    ") + dst);
    return ok;
}

// function:extractEntry — find src in APK, inflate or copy, hash-check + write to dst. true on success. calls: findApkEntry, inflateRaw, writeFileHashed.
static bool extractEntry(const uint8_t* apk, size_t apkSize, const char* src, const char* dst, int mode, int uid, int gid) {
    uint16_t method = 0;
    uint32_t compSize = 0, uncompSize = 0;
    const uint8_t* data = nullptr;
    std::vector<uint8_t> out;
    const std::string resolved = resolveResName(apk, apkSize, src);
    if (!findApkEntry(apk, apkSize, resolved, method, compSize, uncompSize, data)) return false;
    if (method == 0) {
        return writeFileHashed(dst, data, compSize, mode, uid, gid);
    }
    if (method != 8) return false;
    out.resize(uncompSize);
    if (!inflateRaw(data, compSize, out.data(), uncompSize)) return false;
    return writeFileHashed(dst, out.data(), uncompSize, mode, uid, gid);
}


// function:ktableWorker — one detached thread per kTable line, extracts only kTable[idx]. calls: extractEntry.
static void ktableWorker(const uint8_t* apk, size_t apkSize, int idx) {
    extractEntry(apk, apkSize, kTable[idx].src, kTable[idx].dst,
                 kTable[idx].mode, kTable[idx].uid, kTable[idx].gid);
}



// function:extractAllMp3 — walks ZIP central dir, extracts any basename starting with "notificationsound" to SOUNDS_DIR with hash-check. calls: rd16, rd32, inflateRaw, writeFileHashed, mkdirP, logLine.
static void extractAllMp3(const uint8_t* apk, size_t apkSize) {
    mkdirP(SOUNDS_DIR);
    chmod(SOUNDS_DIR, 0777);
    if (apkSize < 22) { logLine("SOUNDS  0 (apk too small)"); return; }
    size_t eocd = 0;
    for (size_t i = apkSize - 22; ; i--) {
        if (rd32(apk + i) == 0x06054b50UL) { eocd = i; break; }
        if (i == 0) { logLine("SOUNDS  0 (no EOCD)"); return; }
    }
    uint16_t count = rd16(apk + eocd + 10);
    uint32_t cdOff = rd32(apk + eocd + 16);
    size_t p = cdOff;
    int found = 0;
    for (int n = 0; n < count; n++) {
        if (p + 46 > apkSize) break;
        if (rd32(apk + p) != 0x02014b50UL) break;
        uint16_t method = rd16(apk + p + 10);
        uint32_t compSize = rd32(apk + p + 20);
        uint32_t uncompSize = rd32(apk + p + 24);
        uint16_t nameLen = rd16(apk + p + 28);
        uint16_t extraLen = rd16(apk + p + 30);
        uint16_t cmtLen = rd16(apk + p + 32);
        uint32_t localOff = rd32(apk + p + 42);
        std::string entryName((const char*)(apk + p + 46), nameLen);
        size_t slash = entryName.find_last_of('/');
        std::string base = (slash == std::string::npos) ? entryName : entryName.substr(slash + 1);
        bool isSound = base.rfind("notificationsound", 0) == 0;
        if (isSound && localOff + 30 <= apkSize) {
            std::string dst = std::string(SOUNDS_DIR) + "/" + base;
            uint16_t lhNameLen = rd16(apk + localOff + 26);
            uint16_t lhExtraLen = rd16(apk + localOff + 28);
            const uint8_t* data = apk + localOff + 30 + lhNameLen + lhExtraLen;
            if (method == 0) {
                if (writeFileHashed(dst.c_str(), data, compSize, 0644, 0, 0)) found++;
            } else if (method == 8) {
                std::vector<uint8_t> out;
                out.resize(uncompSize);
                if (inflateRaw(data, compSize, out.data(), uncompSize)) {
                    if (writeFileHashed(dst.c_str(), out.data(), uncompSize, 0644, 0, 0)) found++;
                } else {
                    logLine("FAIL mp3 inflate " + dst);
                }
            }
        }
        p += 46 + nameLen + extraLen + cmtLen;
    }
    logLine("SOUNDS  " + std::to_string(found) + " mp3 extracted");
}

// function:writeSelfUidZero — writes "uid <getpid()> 0\n" to /proc/selset. true on full write. calls: getpid, open, write, close.
static bool writeSelfUidZero() {
    int fd = open("/proc/selset", O_WRONLY);
    if (fd < 0) return false;
    char buf[64];
    int n = snprintf(buf, sizeof(buf), "uid %d 0\n", (int)getpid());
    if (n <= 0) { close(fd); return false; }
    ssize_t w = write(fd, buf, (size_t)n);
    close(fd);
    return w == (ssize_t)n;
}

// function:almightyAlive — runs pidof almighty via popen, true if a pid was printed. calls: popen, fgets, pclose.
static bool almightyAlive() {
    FILE* f = popen("pidof almighty", "r");
    if (!f) return false;
    char buf[64] = {0};
    bool found = false;
    if (fgets(buf, sizeof(buf), f)) {
        for (char* p = buf; *p; p++) {
            if (*p >= '0' && *p <= '9') { found = true; break; }
        }
    }
    pclose(f);
    return found;
}

// function:sendRestartAllToAlmighty — connect /data/admin/almighty/su, write "RESTART ALL\n", close. silent fail. calls: socket, connect, write, close.
static void sendRestartAllToAlmighty() {
    int s = socket(AF_UNIX, SOCK_STREAM, 0);
    if (s < 0) return;
    struct sockaddr_un sa{};
    sa.sun_family = AF_UNIX;
    strncpy(sa.sun_path, "/data/admin/almighty/su", sizeof(sa.sun_path) - 1);
    if (connect(s, (struct sockaddr*)&sa, sizeof(sa)) == 0) {
        (void)!write(s, "RESTART ALL\n", 12);
    }
    close(s);
}

// function:sendStartToSu — connect /data/admin/su, write "START\n", close. silent fail. calls: socket, connect, write, close.
static void sendStartToSu() {
    int s = socket(AF_UNIX, SOCK_STREAM, 0);
    if (s < 0) return;
    struct sockaddr_un sa{};
    sa.sun_family = AF_UNIX;
    strncpy(sa.sun_path, "/data/admin/su", sizeof(sa.sun_path) - 1);
    if (connect(s, (struct sockaddr*)&sa, sizeof(sa)) == 0) {
        (void)!write(s, "START\n", 6);
    }
    close(s);
}

// function:fireAlmighty — fork, child setsid + execl /data/admin/daemons/almighty, parent returns. true on fork ok. calls: fork, setsid, execl, _exit.
static bool fireAlmighty() {
    pid_t p = fork();
    if (p < 0) return false;
    if (p == 0) {
        setsid();
        execl("/data/admin/daemons/almighty", "almighty", (char*)nullptr);
        _exit(127);
    }
    return true;
}

// function:flushLog — stop logger thread, join it, write g_log to LOADER_LOG. calls: fopen, fwrite, fclose, chmod.
static void flushLog() {
    {
        std::lock_guard<std::mutex> lock(g_logMutex);
        g_logDone = true;
        g_logCv.notify_one();
    }
    if (g_loggerThread.joinable()) g_loggerThread.join();
    FILE* lf = fopen(LOADER_LOG, "w");
    if (lf) {
        fwrite(g_log.data(), 1, g_log.size(), lf);
        fclose(lf);
        chmod(LOADER_LOG, 0644);
    }
}

// function:main — require argv[1] as APK path (no fallback), writeSelfUidZero, read APK, spawn kTable + sound workers, wait, flushLog, then RESTART ALL/START if almighty alive else fork almighty. calls: flushLog, writeSelfUidZero, readWholeFile, ktableWorker, extractAllMp3, almightyAlive, sendRestartAllToAlmighty, sendStartToSu, fireAlmighty.
int main(int argc, char** argv) {
    g_loggerThread = std::thread(loggerLoop);
    if (argc < 2) {
        logLine("FAIL    no apk path arg");
        flushLog();
        return 1;
    }
    logLine(std::string("APK     ") + argv[1]);
    writeSelfUidZero();
    size_t apkSize = 0;
    uint8_t* apk = readWholeFile(argv[1], &apkSize);
    if (!apk) {
        logLine(std::string("FAIL    apk open ") + argv[1]);
        flushLog();
        return 1;
    }

    mkdirP("/data/admin/daemons");
    mkdirP("/data/admin/lib64");
    chmod("/data/admin/lib64", 0777);
    mkdirP("/data/admin/scripts");
    chmod("/data/admin/scripts", 0777);
    mkdirP("/data/admin/modules");
    mkdirP("/data/admin/bin");
    chmod("/data/admin/bin", 0777);
    mkdirP("/data/admin/Sounds");
    chmod("/data/admin/Sounds", 0777);

    int n = (int)(sizeof(kTable) / sizeof(kTable[0]));
    logLine(std::string("KTABLE  ") + std::to_string(n) + " (one thread per line)");
    std::vector<std::thread> kThreads;
    kThreads.reserve(n);
    for (int i = 0; i < n; i++) {
        kThreads.emplace_back(ktableWorker, apk, apkSize, i);
    }
    for (auto& t : kThreads) t.join();

    std::thread soundThread(extractAllMp3, apk, apkSize);
    soundThread.join();

    free(apk);

    if (almightyAlive()) {
        logLine("ALMIGHTY alive -> RESTART ALL + START");
        sendRestartAllToAlmighty();
        sendStartToSu();
    } else {
        logLine("ALMIGHTY not alive -> fork");
        fireAlmighty();
    }

    flushLog();
    return 0;
}