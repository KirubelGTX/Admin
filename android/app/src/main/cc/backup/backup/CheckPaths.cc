// CheckPaths.cc: checks the given paths exist on the device.
// Takes any number of paths, all must exist..
// Prints which path is missing.

#include <cstdio>
#include <sys/stat.h>
#include "CheckPaths.h"

// Exists: checks one path exists without following links; calls lstat
static bool Exists(const std::string& path) {
    struct stat st;
    return lstat(path.c_str(), &st) == 0;
}

// CheckPaths: checks every path exists, stops at the first missing one and prints it; calls Exists
bool CheckPaths(const std::vector<std::string>& paths) {
    for (const std::string& p : paths) {
        if (!Exists(p)) {
            printf("missing: %s\n", p.c_str());
            return false;
        }
    }
    return true;
}