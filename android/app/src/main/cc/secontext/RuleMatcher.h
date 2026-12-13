// RuleMatcher.h: declares AppFacts (what we know about one app) and FindRule.
#pragma once

#include <string>
#include <vector>

#include "SeappRule.h"

struct AppFacts {
    std::string userName;
    std::string seinfo;
    bool isPriv;
    long targetSdk;
    std::string packageName;
};

bool FindRule(const std::vector<SeappRule>& sortedRules, const AppFacts& app, SeappRule& winner);