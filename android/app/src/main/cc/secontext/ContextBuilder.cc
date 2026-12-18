// ContextBuilder.cc: builds the full u:r:DOMAIN:s0:c... text.
// The levelFrom word (all, user, app, none) decides which c-numbers come from the uid.

#include "ContextBuilder.h"

// BuildContext: builds the full u:r:domain:s0:c... text from domain, levelFrom and uid; calls to_string
std::string BuildContext(const std::string& domain, const std::string& levelFrom, long uid) {
    long appId = (uid % 100000) - 10000;
    long userId = uid / 100000;
    std::string app = "c" + std::to_string(appId & 0xff) + ",c" + std::to_string(256 + ((appId >> 8) & 0xff));
    std::string user = "c" + std::to_string(512 + (userId & 0xff)) + ",c" + std::to_string(768 + ((userId >> 8) & 0xff));
    std::string level = "s0";
    if (levelFrom == "app") level += ":" + app;
    else if (levelFrom == "user") level += ":" + user;
    else if (levelFrom == "all") level += ":" + app + "," + user;
    return "u:r:" + domain + ":" + level;
}