// RuleMatcher.cc: walks the sorted rules and gives the first one that fits the app.
// Every key a rule has must match (AND). Text matching ignores upper/lower case, prefix rules match the start.
// The app is never system server, never ephemeral and never started by run-as.

#include "RuleMatcher.h"

#include <strings.h>

// SameText: says if a and b are equal ignoring case, or when isPrefix is true if text starts with rule; calls strcasecmp and strncasecmp
static bool SameText(const std::string& text, const std::string& rule, bool isPrefix) {
    if (isPrefix) return strncasecmp(text.c_str(), rule.c_str(), rule.size()) == 0;
    return strcasecmp(text.c_str(), rule.c_str()) == 0;
}

// FindRule: gives the first sorted rule that fits app; calls SameText
bool FindRule(const std::vector<SeappRule>& sortedRules, const AppFacts& app, SeappRule& winner) {
    for (const SeappRule& rule : sortedRules) {
        if (rule.isSystemServer) continue;
        if (rule.hasEphemeral && rule.isEphemeral) continue;
        if (rule.hasUser && !SameText(app.userName, rule.user, rule.userIsPrefix)) continue;
        if (rule.hasSeinfo && !SameText(app.seinfo, rule.seinfo, false)) continue;
        if (rule.hasName && !SameText(app.packageName, rule.name, rule.nameIsPrefix)) continue;
        if (rule.hasPriv && rule.isPriv != app.isPriv) continue;
        if (rule.minSdk > app.targetSdk) continue;
        if (rule.fromRunAs) continue;
        winner = rule;
        return true;
    }
    return false;
}