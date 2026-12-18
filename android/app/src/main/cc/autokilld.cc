// autokilld.cc — one-shot auto-kill timer daemon. argv[1] = package name,
// argv[2] = seconds to wait. Checks if the package has any running process
// right now; if none, exits immediately (no auto-respawn kill). If found,
// sleeps the given seconds, re-scans for matching pids, SIGKILLs every one
// found, then exits itself. Before the 5s cooldown it checks
// /data/admin/autokill/hold.list and exits if a held pid is alive.
// Static, aarch64, POSIX only.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <csignal>
#include <unistd.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <vector>
#include <string>

// function:findMatchingPids — scans /proc, reads each numeric dir's cmdline, collects pids whose cmdline starts with pkg. calls: opendir, readdir, open, read, close, closedir.
static std::vector<int> findMatchingPids(const char* pkg) {
    std::vector<int> pids;
    DIR* d = opendir("/proc");
    if (!d) return pids;
    struct dirent* ent;
    size_t pkgLen = strlen(pkg);
    while ((ent = readdir(d)) != nullptr) {
        if (ent->d_name[0] < '0' || ent->d_name[0] > '9') continue;
        char path[64];
        snprintf(path, sizeof(path), "/proc/%s/cmdline", ent->d_name);
        int fd = open(path, O_RDONLY);
        if (fd < 0) continue;
        char buf[256];
        ssize_t n = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (n <= 0) continue;
        buf[n] = '\0';
        if (strncmp(buf, pkg, pkgLen) == 0) {
            int pid = atoi(ent->d_name);
            if (pid > 0) pids.push_back(pid);
        }
    }
    closedir(d);
    return pids;
}

// function:readCmdlineArgs — reads /proc/<pid>/cmdline into a list of NUL-separated args. calls: open, read, close.
static std::vector<std::string> readCmdlineArgs(int pid) {
    std::vector<std::string> args;
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/cmdline", pid);
    int fd = open(path, O_RDONLY);
    if (fd < 0) return args;
    char buf[512];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return args;
    buf[n] = '\0';
    size_t start = 0;
    for (ssize_t i = 0; i < n; i++) {
        if (buf[i] == '\0') {
            args.push_back(std::string(buf + start));
            start = (size_t)i + 1;
        }
    }
    return args;
}

// function:readComm — reads /proc/<pid>/comm, trims trailing newline. calls: open, read, close.
static std::string readComm(int pid) {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/comm", pid);
    int fd = open(path, O_RDONLY);
    if (fd < 0) return "";
    char buf[32];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return "";
    buf[n] = '\0';
    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') buf[len - 1] = '\0';
    return std::string(buf);
}

// function:findDuplicateAutokilld — true if another autokilld runs for the same pkg. calls: opendir, readdir, readComm, readCmdlineArgs, closedir.
static bool findDuplicateAutokilld(int selfPid, const char* myArg1) {
    DIR* d = opendir("/proc");
    if (!d) return false;
    struct dirent* ent;
    bool found = false;
    while ((ent = readdir(d)) != nullptr) {
        if (ent->d_name[0] < '0' || ent->d_name[0] > '9') continue;
        int pid = atoi(ent->d_name);
        if (pid <= 0 || pid == selfPid) continue;
        if (readComm(pid) != "autokilld") continue;
        std::vector<std::string> args = readCmdlineArgs(pid);
        if (args.size() < 2) continue;
        if (args[1] == myArg1) { found = true; break; }
    }
    closedir(d);
    return found;
}

// function:getPidofPids — runs "pidof pkg" and returns its pids. calls: snprintf, popen, fgets, strtol, pclose.
static std::vector<int> getPidofPids(const char* pkg) {
    std::vector<int> pids;
    char cmd[300];
    snprintf(cmd, sizeof(cmd), "pidof %s", pkg);
    FILE* p = popen(cmd, "r");
    if (!p) return pids;
    char buf[512];
    if (fgets(buf, sizeof(buf), p)) {
        char* s = buf;
        char* e;
        while (true) {
            long v = strtol(s, &e, 10);
            if (e == s) break;
            if (v > 0) pids.push_back((int)v);
            s = e;
        }
    }
    pclose(p);
    return pids;
}

// function:writeHoldList — writes lines to hold.list.tmp then renames it over hold.list. calls: fopen, fputs, fputc, fclose, rename, chmod.
static void writeHoldList(const std::vector<std::string>& lines) {
    const char* tmp = "/data/admin/autokill/hold.list.tmp";
    FILE* f = fopen(tmp, "w");
    if (!f) return;
    for (const std::string& l : lines) {
        fputs(l.c_str(), f);
        fputc('\n', f);
    }
    fclose(f);
    rename(tmp, "/data/admin/autokill/hold.list");
    chmod("/data/admin/autokill/hold.list", 0777);
}

// function:checkHoldList — reads hold.list, prunes dead/duplicate lines of pkg using pidof, returns true if a held pid is alive. calls: fopen, fgets, fclose, strncmp, strchr, atoi, getPidofPids, writeHoldList.
static bool checkHoldList(const char* pkg) {
    FILE* f = fopen("/data/admin/autokill/hold.list", "r");
    if (!f) return false;
    std::vector<std::string> lines;
    char buf[512];
    while (fgets(buf, sizeof(buf), f)) {
        size_t n = strlen(buf);
        while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
        lines.push_back(std::string(buf));
    }
    fclose(f);
    size_t pkgLen = strlen(pkg);
    bool hasPkgLine = false;
    for (const std::string& l : lines) {
        if (strncmp(l.c_str(), pkg, pkgLen) == 0) hasPkgLine = true;
    }
    if (!hasPkgLine) return false;
    std::vector<int> alive = getPidofPids(pkg);
    if (alive.empty()) return false;
    std::vector<std::string> kept;
    std::vector<int> keptPids;
    bool anyAlive = false;
    for (const std::string& l : lines) {
        if (strncmp(l.c_str(), pkg, pkgLen) != 0) {
            kept.push_back(l);
            continue;
        }
        const char* sp = strchr(l.c_str(), ' ');
        int pid = sp ? atoi(sp + 1) : 0;
        bool isAlive = false;
        for (int a : alive) {
            if (a == pid) isAlive = true;
        }
        bool isSeen = false;
        for (int k : keptPids) {
            if (k == pid) isSeen = true;
        }
        if (isAlive && !isSeen) {
            kept.push_back(l);
            keptPids.push_back(pid);
            anyAlive = true;
        }
    }
    if (kept.size() != lines.size()) writeHoldList(kept);
    return anyAlive;
}

// function:main — checks hold.list, sleeps 5s, skips duplicates, waits the rest, SIGKILLs the pkg pids. calls: checkHoldList, findDuplicateAutokilld, findMatchingPids, sleep, kill.
int main(int argc, char** argv) {
    if (argc < 3) return 1;
    const char* pkg = argv[1];
    int seconds = atoi(argv[2]);

    if (seconds <= 5) {
        return 0;
    }

    if (checkHoldList(pkg)) {
        return 0;
    }

    sleep(5);

    pid_t myPid = getpid();
    if (findDuplicateAutokilld(myPid, pkg)) {
        return 0;
    }

    std::vector<int> initialPids = findMatchingPids(pkg);
    if (initialPids.empty()) {
        return 0;
    }
    int remaining = seconds - 5;

    sleep((unsigned int)remaining);

    std::vector<int> pids = findMatchingPids(pkg);
    if (pids.empty()) {
        return 0;
    }
    for (int pid : pids) {
        kill(pid, SIGKILL);
    }
    return 0;
}