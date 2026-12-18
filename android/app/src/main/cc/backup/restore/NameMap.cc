// NameMap.cc: turns an app uid number (10228) into a name (u0_a228).
// Fills the * in manifest owner and group fields with that name.
// Turns names back into numbers with getpwnam and getgrnam.

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <grp.h>
#include <pwd.h>
#include "NameMap.h"

// AllDigits: checks a string is only digits; calls isdigit
static bool AllDigits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (!isdigit((unsigned char)c)) return false;
    }
    return true;
}

// Fill: replaces the first * in a field with the app name; calls find
static std::string Fill(const std::string& field, const std::string& appName) {
    size_t p = field.find('*');
    if (p == std::string::npos) return field;
    return field.substr(0, p) + appName + field.substr(p + 1);
}

// AppName: turns uid text like 10228 into u0_a228; calls AllDigits, strtoul
bool AppName(const std::string& uidText, std::string& name) {
    if (!AllDigits(uidText)) {
        printf("uid must be a number: %s\n", uidText.c_str());
        return false;
    }
    unsigned long uid = strtoul(uidText.c_str(), nullptr, 10);
    unsigned long user = uid / 100000;
    unsigned long app = uid % 100000;
    if (app < 10000 || app > 19999) {
        printf("not an app uid: %s\n", uidText.c_str());
        return false;
    }
    name = "u" + std::to_string(user) + "_a" + std::to_string(app - 10000);
    return true;
}

// ToUid: turns an owner field into a uid number; calls Fill, AllDigits, getpwnam
bool ToUid(const std::string& field, const std::string& appName, uid_t& out) {
    std::string name = Fill(field, appName);
    if (AllDigits(name)) {
        out = (uid_t)strtoul(name.c_str(), nullptr, 10);
        return true;
    }
    struct passwd* p = getpwnam(name.c_str());
    if (!p) {
        printf("unknown owner: %s\n", name.c_str());
        return false;
    }
    out = p->pw_uid;
    return true;
}

// ToGid: turns a group field into a gid number; calls Fill, AllDigits, getgrnam
bool ToGid(const std::string& field, const std::string& appName, gid_t& out) {
    std::string name = Fill(field, appName);
    if (AllDigits(name)) {
        out = (gid_t)strtoul(name.c_str(), nullptr, 10);
        return true;
    }
    struct group* g = getgrnam(name.c_str());
    if (!g) {
        printf("unknown group: %s\n", name.c_str());
        return false;
    }
    out = g->gr_gid;
    return true;
}