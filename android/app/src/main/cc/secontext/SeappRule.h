// SeappRule.h: declares SeappRule (one seapp_contexts rule) and ReadSeappRule.
#pragma once

#include <string>

struct SeappRule {
    bool isSystemServer = false;
    bool hasEphemeral = false;
    bool isEphemeral = false;
    bool hasUser = false;
    bool userIsPrefix = false;
    std::string user;
    bool hasSeinfo = false;
    std::string seinfo;
    bool hasName = false;
    bool nameIsPrefix = false;
    std::string name;
    bool hasPriv = false;
    bool isPriv = false;
    long minSdk = 0;
    bool fromRunAs = false;
    std::string domain;
    std::string levelFrom;
};

bool ReadSeappRule(const std::string& line, SeappRule& rule);