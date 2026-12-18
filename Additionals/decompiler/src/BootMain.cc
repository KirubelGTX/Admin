// BootMain.cc
// Entry point for "boot" binary. Routes argv to unpack or pack.
// Usage: boot unpack <img>   |   boot pack <folder>
// Calls runUnpack() in BootUnpack.cc, runPack() in BootPack.cc.
// No deps besides <iostream>.

#include <iostream>
#include <string>

// runUnpack: declared here; defined in BootUnpack.cc.
int runUnpack(const std::string& imgPath);

// runPack: declared here; defined in BootPack.cc.
int runPack(const std::string& folder);

// printUsage: shows help text.
static void printUsage() {
    std::cerr <<
        "usage:\n"
        "  boot unpack <img>     split boot.img, dump kernel/ramdisk/dtb\n"
        "  boot pack   <folder>  rebuild boot.img from unpacked folder\n";
}

// main: parses argv, dispatches; returns 0 on success.
int main(int argc, char** argv) {
    if (argc != 3) { printUsage(); return 1; }
    std::string cmd = argv[1];
    std::string arg = argv[2];
    if (cmd == "unpack") return runUnpack(arg);
    if (cmd == "pack")   return runPack(arg);
    printUsage();
    return 1;
}