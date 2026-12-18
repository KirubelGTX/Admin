// ScanInfo.cc: counts files, folders and total size of the given paths.
// Prints the info for each path and the total.
// Symlinks count as files and are never followed.

#include <cstdio>
#include <dirent.h>
#include <sys/stat.h>
#include "ScanInfo.h"

struct Totals {
    long long files = 0;
    long long folders = 0;
    long long bytes = 0;
};

// Walk: adds files, folders and bytes under path into t; calls lstat, opendir, readdir, Walk
static void Walk(const std::string& path, Totals& t) {
    struct stat st;
    if (lstat(path.c_str(), &st) != 0) return;
    if (S_ISREG(st.st_mode) || S_ISLNK(st.st_mode)) {
        t.files++;
        t.bytes += st.st_size;
        return;
    }
    if (!S_ISDIR(st.st_mode)) return;
    t.folders++;
    DIR* d = opendir(path.c_str());
    if (!d) return;
    struct dirent* e;
    while ((e = readdir(d)) != nullptr) {
        std::string n = e->d_name;
        if (n == "." || n == "..") continue;
        Walk(path + "/" + n, t);
    }
    closedir(d);
}

// Print: prints one info line; calls printf
static void Print(const char* label, const std::string& path, const Totals& t) {
    printf("%s %s: %lld files, %lld folders, %lld bytes\n", label, path.c_str(), t.files, t.folders, t.bytes);
}

// ScanInfo: scans every path and prints one info line each plus total; calls Walk, Print
bool ScanInfo(const std::vector<std::string>& paths) {
    Totals all;
    for (const std::string& p : paths) {
        Totals t;
        Walk(p, t);
        Print("path", p, t);
        all.files += t.files;
        all.folders += t.folders;
        all.bytes += t.bytes;
    }
    Print("total", "", all);
    return true;
}