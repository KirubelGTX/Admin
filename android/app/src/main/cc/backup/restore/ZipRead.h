// ZipRead.h: declares ZipManifestText and ZipExtract.
// Used by main.cc.
#pragma once
#include <string>
bool ZipManifestText(const std::string& zipPath, std::string& text);
bool ZipExtract(const std::string& zipPath);