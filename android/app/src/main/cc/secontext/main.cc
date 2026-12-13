// main.cc: secontext entry point, reads two args (packageName and apkPath) and prints the full SELinux context.
// Runs on the phone as root.

#include <iostream>
#include <string>
#include <vector>

#include "ContextBuilder.h"
#include "ManifestReader.h"
#include "PackageReader.h"
#include "RuleLoader.h"
#include "RuleMatcher.h"
#include "RuleSorter.h"
#include "SeinfoFinder.h"
#include "UidName.h"
#include "ZipReader.h"

// main: reads packageName and apkPath and prints the app's full SELinux context; calls ReadPackageInfo, ReadZipEntry, ReadTargetSdk, UidToUserName, FindSeinfo, LoadRules, SortRules, FindRule and BuildContext
int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: secontext <packageName> <apkPath>" << std::endl;
        return 1;
    }
    std::string packageName = argv[1];
    PackageInfo info;
    if (!ReadPackageInfo(packageName, info)) {
        std::cerr << "package not found: " << packageName << std::endl;
        return 2;
    }
    std::vector<unsigned char> manifest;
    long targetSdk;
    if (!ReadZipEntry(argv[2], "AndroidManifest.xml", manifest) || !ReadTargetSdk(manifest, targetSdk)) {
        std::cerr << "APK unreadable: " << argv[2] << std::endl;
        return 3;
    }
    AppFacts app{UidToUserName(info.uid), FindSeinfo(info.certKey), info.isPriv, targetSdk, packageName};
    std::vector<SeappRule> rules = LoadRules();
    SortRules(rules);
    SeappRule winner;
    if (!FindRule(rules, app, winner)) {
        std::cerr << "no rule matched" << std::endl;
        return 4;
    }
    std::cout << BuildContext(winner.domain, winner.levelFrom, info.uid) << std::endl;
    return 0;
}