// SeinfoFinder.cc: turns an app's signing cert into its seinfo tag (platform, media, bluetooth...).
// Reads the phone's mac_permissions files (plat, system_ext, product, vendor, odm); missing ones are skipped.
// The first signer whose signature equals the cert gives its seinfo value; no match = default.
// Package-level overrides and <default> entries inside the files are not supported.

#include "SeinfoFinder.h"

#include <fstream>
#include <iterator>

static const char* kMacFiles[] = {
    "/system/etc/selinux/plat_mac_permissions.xml",
    "/system_ext/etc/selinux/system_ext_mac_permissions.xml",
    "/product/etc/selinux/product_mac_permissions.xml",
    "/vendor/etc/selinux/vendor_mac_permissions.xml",
    "/odm/etc/selinux/odm_mac_permissions.xml",
};

// FindInText: looks through one mac_permissions text for the signer equal to certKey and gives its seinfo; calls find and compare
static bool FindInText(const std::string& text, const std::string& certKey, std::string& tag) {
    const std::string signerStart = "<signer signature=\"";
    const std::string seinfoStart = "<seinfo value=\"";
    size_t pos = 0;
    while ((pos = text.find(signerStart, pos)) != std::string::npos) {
        pos += signerStart.size();
        size_t end = text.find('"', pos);
        if (end == std::string::npos) return false;
        if (text.compare(pos, end - pos, certKey) != 0) continue;
        size_t close = text.find("</signer>", end);
        size_t seinfo = text.find(seinfoStart, end);
        if (seinfo == std::string::npos || (close != std::string::npos && seinfo > close)) continue;
        seinfo += seinfoStart.size();
        size_t seinfoEnd = text.find('"', seinfo);
        if (seinfoEnd == std::string::npos) return false;
        tag = text.substr(seinfo, seinfoEnd - seinfo);
        return true;
    }
    return false;
}

// FindSeinfo: gives the seinfo tag for certKey from all mac_permissions files, or default; calls FindInText
std::string FindSeinfo(const std::string& certKey) {
    if (certKey.empty()) return "default";
    for (const char* path : kMacFiles) {
        std::ifstream file(path, std::ios::binary);
        if (!file) continue;
        std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        std::string tag;
        if (FindInText(text, certKey, tag)) return tag;
    }
    return "default";
}