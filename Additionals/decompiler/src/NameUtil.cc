// NameUtil.cc
// Implements nextFreeName used to avoid overwriting existing boot images.
// Appends -1, -2, ... to the stem until a free name is found.
// Uses <filesystem> exists() for the check.

#include "NameUtil.h"
#include <filesystem>

// nextFreeName: returns path if free, else -N before ext until free; calls fs::exists.
std::string nextFreeName(const std::string& path) {
    namespace fs = std::filesystem;
    if (!fs::exists(path)) return path;

    fs::path p(path);
    std::string dir  = p.parent_path().string();
    std::string stem = p.stem().string();
    std::string ext  = p.extension().string();

    for (int i = 1; ; ++i) {
        std::string candidate = stem + "-" + std::to_string(i) + ext;
        fs::path cp = dir.empty() ? fs::path(candidate) : fs::path(dir) / candidate;
        if (!fs::exists(cp)) return cp.string();
    }
}