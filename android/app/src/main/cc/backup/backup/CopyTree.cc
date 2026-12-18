// CopyTree.cc: copies every path to /data/admin/tmp/<name>/<path> (full path mirrored).
// Example: /data/data/pkg goes to /data/admin/tmp/<name>/data/data/pkg.
// Symlinks are copied as links, never followed.

#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "CopyTree.h"

// Rel: removes leading slashes from a path; calls find_first_not_of
static std::string Rel(const std::string& p) {
    size_t i = p.find_first_not_of('/');
    return i == std::string::npos ? "" : p.substr(i);
}

// MakeDirs: creates a folder and all parents like mkdir -p; calls mkdir
static bool MakeDirs(const std::string& path) {
    for (size_t i = 1; i <= path.size(); i++) {
        if (i == path.size() || path[i] == '/') {
            std::string part = path.substr(0, i);
            if (mkdir(part.c_str(), 0775) != 0 && errno != EEXIST) {
                printf("cannot make folder: %s\n", part.c_str());
                return false;
            }
        }
    }
    return true;
}

// CopyFile: copies one regular file and keeps its permissions; calls open, read, write, fchmod, close
static bool CopyFile(const std::string& src, const std::string& dst, mode_t mode) {
    int in = open(src.c_str(), O_RDONLY);
    if (in < 0) {
        printf("cannot read: %s\n", src.c_str());
        return false;
    }
    int out = open(dst.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0664);
    if (out < 0) {
        printf("cannot write: %s\n", dst.c_str());
        close(in);
        return false;
    }
    char buf[65536];
    ssize_t n;
    bool ok = true;
    while ((n = read(in, buf, sizeof(buf))) > 0) {
        if (write(out, buf, n) != n) {
            ok = false;
            break;
        }
    }
    if (n < 0) ok = false;
    fchmod(out, mode & 07777);
    close(in);
    close(out);
    if (!ok) printf("copy failed: %s\n", src.c_str());
    return ok;
}

// CopyNode: copies a file, a symlink or a whole folder; calls lstat, readlink, symlink, MakeDirs, CopyFile, opendir, readdir, CopyNode
static bool CopyNode(const std::string& src, const std::string& dst) {
    struct stat st;
    if (lstat(src.c_str(), &st) != 0) {
        printf("cannot read: %s\n", src.c_str());
        return false;
    }
    if (S_ISLNK(st.st_mode)) {
        char link[4096];
        ssize_t n = readlink(src.c_str(), link, sizeof(link) - 1);
        if (n < 0) {
            printf("cannot read link: %s\n", src.c_str());
            return false;
        }
        link[n] = 0;
        unlink(dst.c_str());
        if (symlink(link, dst.c_str()) != 0) {
            printf("cannot make link: %s\n", dst.c_str());
            return false;
        }
        return true;
    }
    if (S_ISDIR(st.st_mode)) {
        if (!MakeDirs(dst)) return false;
        DIR* d = opendir(src.c_str());
        if (!d) {
            printf("cannot open folder: %s\n", src.c_str());
            return false;
        }
        bool ok = true;
        struct dirent* e;
        while (ok && (e = readdir(d)) != nullptr) {
            std::string n = e->d_name;
            if (n == "." || n == "..") continue;
            ok = CopyNode(src + "/" + n, dst + "/" + n);
        }
        closedir(d);
        return ok;
    }
    if (S_ISREG(st.st_mode)) return CopyFile(src, dst, st.st_mode);
    printf("skipped: %s\n", src.c_str());
    return true;
}

// CopyTop: makes the parent folders of dst then copies src; calls MakeDirs, CopyNode
static bool CopyTop(const std::string& src, const std::string& dst) {
    size_t slash = dst.find_last_of('/');
    if (slash != std::string::npos && !MakeDirs(dst.substr(0, slash))) return false;
    return CopyNode(src, dst);
}

// CopyTree: copies every path to its mirrored folder under tmp/<name>; calls Rel, CopyTop
bool CopyTree(const std::string& name, const std::vector<std::string>& paths) {
    std::string base = "/data/admin/tmp/" + name;
    for (const std::string& p : paths) {
        if (!CopyTop(p, base + "/" + Rel(p))) return false;
    }
    printf("copy done: %s\n", base.c_str());
    return true;
}