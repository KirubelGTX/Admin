// SeappRule.cc: reads one seapp_contexts line into a SeappRule with every key.
// Keys: isSystemServer, isEphemeralApp, user, seinfo, name, isPrivApp, minTargetSdkVersion, fromRunAs, domain, levelFrom.
// type and level are accepted and ignored. A trailing * on user or name is cut off and remembered as a prefix flag.
// Comments, empty lines, lines without a domain and lines with any other key are skipped.

#include "SeappRule.h"

#include <cstdlib>
#include <sstream>

// CutPrefixStar: removes a trailing * from text and says if there was one; calls pop_back
static bool CutPrefixStar(std::string& text) {
    if (text.empty() || text.back() != '*') return false;
    text.pop_back();
    return true;
}

// ReadSeappRule: fills rule from one line, false when the line is not a usable rule; calls istringstream, strtol and CutPrefixStar
bool ReadSeappRule(const std::string& line, SeappRule& rule) {
    rule = SeappRule();
    std::istringstream words(line);
    std::string word;
    while (words >> word) {
        if (word[0] == '#') break;
        size_t eq = word.find('=');
        if (eq == std::string::npos) return false;
        std::string key = word.substr(0, eq);
        std::string value = word.substr(eq + 1);
        if (key == "isSystemServer") rule.isSystemServer = (value == "true");
        else if (key == "isEphemeralApp") { rule.hasEphemeral = true; rule.isEphemeral = (value == "true"); }
        else if (key == "user") { rule.hasUser = true; rule.userIsPrefix = CutPrefixStar(value); rule.user = value; }
        else if (key == "seinfo") { rule.hasSeinfo = true; rule.seinfo = value; }
        else if (key == "name") { rule.hasName = true; rule.nameIsPrefix = CutPrefixStar(value); rule.name = value; }
        else if (key == "isPrivApp") { rule.hasPriv = true; rule.isPriv = (value == "true"); }
        else if (key == "minTargetSdkVersion") rule.minSdk = strtol(value.c_str(), nullptr, 10);
        else if (key == "fromRunAs") rule.fromRunAs = (value == "true");
        else if (key == "domain") rule.domain = value;
        else if (key == "levelFrom") rule.levelFrom = value;
        else if (key != "type" && key != "level") return false;
    }
    return !rule.domain.empty();
}