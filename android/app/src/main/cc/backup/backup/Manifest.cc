// Manifest.cc: writes /data/admin/tmp/<name>/manifest.txt, 1 line per entry.
// Line is: path perms owner:group context, read from the ORIGINAL files.
// App names become * (u0_a228_cache -> *_cache), context keeps 3 fields then *.
// Symlinks are never followed.

#include <cctype>
#include <cstdio>
#include <dirent.h>
#include <grp.h>
#include <pwd.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include "Manifest.h"

// Rel: removes leading slashes from a path; calls find_first_not_of
static std::string Rel(const std::string& p) {
    size_t i = p.find_first_not_of('/');
    return i == std::string::npos ? "" : p.substr(i);
}

// Mask: turns u0_a228 into * and u0_a228_cache into *_cache, other names stay; calls isdigit
static std::string Mask(const std::string& name) {
    if (name.empty() || name[0] != 'u') return name;
    size_t i = 1;
    while (i < name.size() && isdigit((unsigned char)name[i])) i++;
    if (i == 1 || name.compare(i, 2, "_a") != 0) return name;
    i += 2;
    size_t j = i;
    while (j < name.size() && isdigit((unsigned char)name[j])) j++;
    if (j == i) return name;
    return "*" + name.substr(j);
}

// OwnerName: uid to masked name, the number if unknown; calls getpwuid, Mask
static std::string OwnerName(uid_t uid) {
    struct passwd* p = getpwuid(uid);
    return p ? Mask(p->pw_name) : std::to_string(uid);
}

// GroupName: gid to masked name, the number if unknown; calls getgrgid, Mask
static std::string GroupName(gid_t gid) {
    struct group* g = getgrgid(gid);
    return g ? Mask(g->gr_name) : std::to_string(gid);
}

// Context: reads the selinux label, keeps first 3 fields plus *, "-" if none; calls lgetxattr
static std::string Context(const std::string& path) {
    char buf[256];
    ssize_t n = lgetxattr(path.c_str(), "security.selinux", buf, sizeof(buf) - 1);
    if (n <= 0) return "-";
    buf[n] = 0;
    std::string s = buf;
    size_t p = 0;
    for (int k = 0; k < 3; k++) {
        p = s.find(':', p);
        if (p == std::string::npos) return s;
        p++;
    }
    return s.substr(0, p) + "*";
}

// Walk: writes one line for path then goes inside folders; calls lstat, OwnerName, GroupName, Context, fprintf, opendir, readdir, Walk
static bool Walk(FILE* f, const std::string& path, const std::string& entry) {
    struct stat st;
    if (lstat(path.c_str(), &st) != 0) {
        printf("cannot read: %s\n", path.c_str());
        return false;
    }
    fprintf(f, "%s %04o %s:%s %s\n", entry.c_str(), (unsigned)(st.st_mode & 07777),
            OwnerName(st.st_uid).c_str(), GroupName(st.st_gid).c_str(), Context(path).c_str());
    if (!S_ISDIR(st.st_mode)) return true;
    DIR* d = opendir(path.c_str());
    if (!d) {
        printf("cannot open folder: %s\n", path.c_str());
        return false;
    }
    bool ok = true;
    struct dirent* e;
    while (ok && (e = readdir(d)) != nullptr) {
        std::string n = e->d_name;
        if (n == "." || n == "..") continue;
        ok = Walk(f, path + "/" + n, entry + "/" + n);
    }
    closedir(d);
    return ok;
}

// Manifest: writes manifest.txt for every path in the list; calls Rel, Walk
bool Manifest(const std::string& name, const std::vector<std::string>& paths) {
    std::string out = "/data/admin/tmp/" + name + "/manifest.txt";
    FILE* f = fopen(out.c_str(), "w");
    if (!f) {
        printf("cannot write: %s\n", out.c_str());
        return false;
    }
    bool ok = true;
    for (const std::string& p : paths) {
        if (ok) ok = Walk(f, p, Rel(p));
    }
    fclose(f);
    if (ok) printf("manifest done: %s\n", out.c_str());
    return ok;
}