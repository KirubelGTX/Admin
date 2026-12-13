// NameUtil.h
// Picks a non-conflicting output file name.
// Used by BootPack when writing the repacked boot image.
// If "myphoneboot.img" exists -> "myphoneboot-1.img" -> "-2.img" ...
// Only needs <string>. Implementation in NameUtil.cc.

#pragma once
#include <string>

// nextFreeName: returns path if free, else inserts -N before ext until free.
std::string nextFreeName(const std::string& path);