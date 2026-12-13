// RuleLoader.cc: reads the phone's seapp_contexts files (plat, system_ext, product, vendor, odm) into one rule list.
// Missing files are skipped. Platform files come first, so equal rules keep platform before vendor.

#include "RuleLoader.h"

#include <fstream>
#include <string>

static const char* kRuleFiles[] = {
    "/system/etc/selinux/plat_seapp_contexts",
    "/system_ext/etc/selinux/system_ext_seapp_contexts",
    "/product/etc/selinux/product_seapp_contexts",
    "/vendor/etc/selinux/vendor_seapp_contexts",
    "/odm/etc/selinux/odm_seapp_contexts",
};

// LoadRules: gives every usable rule from all seapp_contexts files in file order; calls ReadSeappRule
std::vector<SeappRule> LoadRules() {
    std::vector<SeappRule> rules;
    for (const char* path : kRuleFiles) {
        std::ifstream file(path);
        if (!file) continue;
        std::string line;
        while (std::getline(file, line)) {
            SeappRule rule;
            if (ReadSeappRule(line, rule)) rules.push_back(rule);
        }
    }
    return rules;
}