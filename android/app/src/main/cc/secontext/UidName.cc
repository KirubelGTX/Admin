// UidName.cc: turns an app uid into the user name seapp_contexts rules use.
// 10000-19999 (per user) = _app; lower uids (system, radio, bluetooth...) ask the phone with getpwuid.
// Other uid ranges give an empty name.

#include "UidName.h"

#include <pwd.h>

// UidToUserName: gives _app, or the system user name of the uid, or empty; calls getpwuid
std::string UidToUserName(long uid) {
    long appId = uid % 100000;
    if (appId >= 10000 && appId <= 19999) return "_app";
    if (appId >= 10000) return "";
    struct passwd* entry = getpwuid(appId);
    return entry ? entry->pw_name : "";
}