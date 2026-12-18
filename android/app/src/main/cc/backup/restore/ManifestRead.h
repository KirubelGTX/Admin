// ManifestRead.h: declares ManifestLine and ManifestRead.
// Used by main.cc and ApplyMeta.h.
#pragma once
#include <string>
#include <vector>

struct ManifestLine {
    std::string entry;
    unsigned mode = 0;
    std::string owner;
    std::string group;
    std::string ctx;
};

bool ManifestRead(const std::string& text, std::vector<ManifestLine>& out);