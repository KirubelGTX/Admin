// PackageReader.cc: gets uid, priv yes/no and signing cert of one package from /data/system/packages.xml.
// Runs the phone's abx2xml and reads its text live (no temp file).
// uid = userId or sharedUserId. Priv = value 8 in privateFlags.
// Only the first cert is taken; keys show once, so index -> key is remembered.

#include "PackageReader.h"

#include <cstdio>
#include <cstdlib>
#include <map>

// GetAttr: finds ` key="value"` inside one xml line and gives the value; calls find
static bool GetAttr(const std::string& line, const std::string& key, std::string& value) {
    std::string pattern = " " + key + "=\"";
    size_t start = line.find(pattern);
    if (start == std::string::npos) return false;
    start += pattern.size();
    size_t end = line.find('"', start);
    if (end == std::string::npos) return false;
    value = line.substr(start, end - start);
    return true;
}

// ReadPackageInfo: gives uid, priv flag and cert key of packageName from packages.xml; calls popen, getline, GetAttr and strtol
bool ReadPackageInfo(const std::string& packageName, PackageInfo& out) {
    FILE* pipe = popen("abx2xml /data/system/packages.xml -", "r");
    if (!pipe) return false;
    std::map<std::string, std::string> certs;
    bool found = false;
    bool inTarget = false;
    bool gotCert = false;
    char* buffer = nullptr;
    size_t capacity = 0;
    while (getline(&buffer, &capacity, pipe) != -1) {
        std::string line(buffer);
        std::string value;
        if (line.find("<package name=\"") != std::string::npos) {
            inTarget = GetAttr(line, "name", value) && value == packageName;
            if (!inTarget) continue;
            std::string flags;
            if (GetAttr(line, "userId", value) || GetAttr(line, "sharedUserId", value)) out.uid = strtol(value.c_str(), nullptr, 10);
            else break;
            out.isPriv = GetAttr(line, "privateFlags", flags) && (strtol(flags.c_str(), nullptr, 10) & 8) != 0;
            out.certKey.clear();
            found = true;
        } else if (line.find("<cert index=\"") != std::string::npos) {
            std::string index;
            std::string key;
            if (!GetAttr(line, "index", index)) continue;
            if (GetAttr(line, "key", key)) certs[index] = key;
            else key = certs[index];
            if (inTarget && !gotCert) {
                out.certKey = key;
                gotCert = true;
            }
        } else if (inTarget && line.find("</package>") != std::string::npos) {
            break;
        }
    }
    free(buffer);
    pclose(pipe);
    return found;
}