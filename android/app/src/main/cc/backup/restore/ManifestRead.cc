// ManifestRead.cc: parses manifest.txt text into lines.
// Line shape is: path perms owner:group context.
// Reads from the right so paths with spaces still work.

#include <cstdio>
#include <cstdlib>
#include "ManifestRead.h"

// ManifestRead: splits the text into ManifestLine items; calls rfind, strtoul
bool ManifestRead(const std::string& text, std::vector<ManifestLine>& out) {
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        if (line.empty()) continue;
        size_t p3 = line.rfind(' ');
        size_t p2 = (p3 == std::string::npos || p3 == 0) ? std::string::npos : line.rfind(' ', p3 - 1);
        size_t p1 = (p2 == std::string::npos || p2 == 0) ? std::string::npos : line.rfind(' ', p2 - 1);
        if (p1 == std::string::npos) {
            printf("bad manifest line: %s\n", line.c_str());
            return false;
        }
        std::string og = line.substr(p2 + 1, p3 - p2 - 1);
        size_t colon = og.find(':');
        if (colon == std::string::npos) {
            printf("bad manifest line: %s\n", line.c_str());
            return false;
        }
        ManifestLine m;
        m.entry = line.substr(0, p1);
        m.mode = (unsigned)strtoul(line.substr(p1 + 1, p2 - p1 - 1).c_str(), nullptr, 8);
        m.owner = og.substr(0, colon);
        m.group = og.substr(colon + 1);
        m.ctx = line.substr(p3 + 1);
        out.push_back(m);
    }
    return true;
}