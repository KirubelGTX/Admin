// HeaderTxt.h
// Stores human-readable boot.img header info in a flat key=value text file.
// Written on unpack as <img>.header.txt, read back on pack.
// Only needs <string>. Implementation in HeaderTxt.cc.

#pragma once
#include <string>

// HeaderTxt: simple struct holding boot header fields as text.
struct HeaderTxt {
    unsigned    headerVersion = 0;
    unsigned    pageSize      = 4096;
    std::string name;
    std::string cmdline;
    std::string osVersion;
    std::string osPatchLevel;
    std::string ramdiskFmt;
};

// writeHeaderTxt: dumps struct to path as key=value lines; calls ofstream.
bool writeHeaderTxt(const std::string& path, const HeaderTxt& h);

// readHeaderTxt: loads struct from path; returns false if file missing; calls ifstream.
bool readHeaderTxt(const std::string& path, HeaderTxt& h);