// ManifestReader.h: declares ReadTargetSdk.
#pragma once

#include <vector>

bool ReadTargetSdk(const std::vector<unsigned char>& manifest, long& targetSdk);