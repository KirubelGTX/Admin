// main.cc: entry point of the restore daemon.
// Takes: zipPath, selinux context, app uid number.
// Runs ZipManifestText, ManifestRead, ZipExtract, ApplyMeta in order.
// Stops at the first step that fails.

#include <cstdio>
#include <string>
#include <vector>
#include "ApplyMeta.h"
#include "ManifestRead.h"
#include "NameMap.h"
#include "ZipRead.h"

// main: reads args and runs the restore steps in order; calls AppName, CutContext, ZipManifestText, ManifestRead, ZipExtract, ApplyMeta
int main(int argc, char** argv) {
    if (argc != 4) {
        printf("usage: restore <zipPath> <context> <uid>\n");
        return 1;
    }
    std::string zipPath = argv[1];
    std::string context = argv[2];
    std::string uidText = argv[3];

    std::string appName, cut, text;
    std::vector<ManifestLine> lines;
    if (!AppName(uidText, appName)) return 1;
    if (!CutContext(context, cut)) return 1;
    if (!ZipManifestText(zipPath, text)) return 1;
    if (!ManifestRead(text, lines)) return 1;
    if (!ZipExtract(zipPath)) return 1;
    if (!ApplyMeta(lines, appName, cut)) return 1;
    return 0;
}