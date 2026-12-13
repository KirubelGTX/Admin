// main.cc: entry point of the backup daemon.
// Takes: name, then any number of paths to back up.
// Runs CheckPaths, ScanInfo, CopyTree, Manifest, ZipStore in order.
// Stops at the first step that fails.

#include <cstdio>
#include <string>
#include <vector>
#include "CheckPaths.h"
#include "ScanInfo.h"
#include "CopyTree.h"
#include "Manifest.h"
#include "ZipStore.h"

// main: reads args and runs the 5 steps in order; calls CheckPaths, ScanInfo, CopyTree, Manifest, ZipStore
int main(int argc, char** argv) {
    if (argc < 3) {
        printf("usage: backup <name> <path1> [path2 ...]\n");
        return 1;
    }
    std::string name = argv[1];
    std::vector<std::string> paths(argv + 2, argv + argc);

    if (!CheckPaths(paths)) return 1;
    if (!ScanInfo(paths)) return 1;
    if (!CopyTree(name, paths)) return 1;
    if (!Manifest(name, paths)) return 1;
    if (!ZipStore(name)) return 1;
    return 0;
}