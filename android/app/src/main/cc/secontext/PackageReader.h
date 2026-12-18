// PackageReader.h: declares PackageInfo and ReadPackageInfo.
#pragma once

#include <string>

struct PackageInfo {
    long uid;
    bool isPriv;
    std::string certKey;
};

bool ReadPackageInfo(const std::string& packageName, PackageInfo& out);