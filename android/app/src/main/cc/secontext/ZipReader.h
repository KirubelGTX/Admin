// ZipReader.h: declares ReadZipEntry.
#pragma once

#include <string>
#include <vector>

bool ReadZipEntry(const std::string& zipPath, const std::string& entryName, std::vector<unsigned char>& out);