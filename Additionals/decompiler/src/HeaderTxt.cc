// HeaderTxt.cc
// Implements HeaderTxt write/read as flat key=value text.
// Format is line-based, one key per line, unknown keys ignored on read.
// Uses <fstream> and <sstream> for IO and parsing.

#include "HeaderTxt.h"
#include <fstream>
#include <sstream>

// writeHeaderTxt: dumps struct to path as key=value lines; calls ofstream.
bool writeHeaderTxt(const std::string& path, const HeaderTxt& h) {
    std::ofstream f(path);
    if (!f) return false;
    f << "header_version=" << h.headerVersion << "\n";
    f << "pagesize="       << h.pageSize      << "\n";
    f << "name="           << h.name          << "\n";
    f << "cmdline="        << h.cmdline       << "\n";
    f << "os_version="     << h.osVersion     << "\n";
    f << "os_patch_level=" << h.osPatchLevel  << "\n";
    f << "ramdisk_fmt="    << h.ramdiskFmt    << "\n";
    return true;
}

// readHeaderTxt: loads struct from path; returns false if file missing; calls ifstream.
bool readHeaderTxt(const std::string& path, HeaderTxt& h) {
    std::ifstream f(path);
    if (!f) return false;
    std::string line;
    while (std::getline(f, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);
        if      (k == "header_version") h.headerVersion = std::stoul(v);
        else if (k == "pagesize")       h.pageSize      = std::stoul(v);
        else if (k == "name")           h.name          = v;
        else if (k == "cmdline")        h.cmdline       = v;
        else if (k == "os_version")     h.osVersion     = v;
        else if (k == "os_patch_level") h.osPatchLevel  = v;
        else if (k == "ramdisk_fmt")    h.ramdiskFmt    = v;
    }
    return true;
}