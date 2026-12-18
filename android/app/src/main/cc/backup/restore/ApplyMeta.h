// ApplyMeta.h: declares CutContext and ApplyMeta.
// Used by main.cc.
#pragma once
#include <string>
#include <vector>
#include "ManifestRead.h"
bool CutContext(const std::string& context, std::string& cut);
bool ApplyMeta(const std::vector<ManifestLine>& lines, const std::string& appName, const std::string& cut);