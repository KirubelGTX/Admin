// RuleSorter.cc: sorts seapp_contexts rules in Android's precedence order (first match wins later).
// Order: isSystemServer true, isEphemeralApp set, user, seinfo, name, isPrivApp set, higher minTargetSdkVersion, fromRunAs true.
// user and name: set before unset, fixed before prefix, longer prefix before shorter. Equal rules keep file order.

#include "RuleSorter.h"

#include <algorithm>

// ComesFirst: says if rule a must come before rule b in Android's precedence order; calls nothing
static bool ComesFirst(const SeappRule& a, const SeappRule& b) {
    if (a.isSystemServer != b.isSystemServer) return a.isSystemServer;
    if (a.hasEphemeral != b.hasEphemeral) return a.hasEphemeral;
    if (a.hasUser != b.hasUser) return a.hasUser;
    if (a.hasUser) {
        if (a.userIsPrefix != b.userIsPrefix) return !a.userIsPrefix;
        if (a.userIsPrefix && a.user.size() != b.user.size()) return a.user.size() > b.user.size();
    }
    if (a.hasSeinfo != b.hasSeinfo) return a.hasSeinfo;
    if (a.hasName != b.hasName) return a.hasName;
    if (a.hasName) {
        if (a.nameIsPrefix != b.nameIsPrefix) return !a.nameIsPrefix;
        if (a.nameIsPrefix && a.name.size() != b.name.size()) return a.name.size() > b.name.size();
    }
    if (a.hasPriv != b.hasPriv) return a.hasPriv;
    if (a.minSdk != b.minSdk) return a.minSdk > b.minSdk;
    if (a.fromRunAs != b.fromRunAs) return a.fromRunAs;
    return false;
}

// SortRules: sorts the rule list in Android's precedence order; calls stable_sort and ComesFirst
void SortRules(std::vector<SeappRule>& rules) {
    std::stable_sort(rules.begin(), rules.end(), ComesFirst);
}