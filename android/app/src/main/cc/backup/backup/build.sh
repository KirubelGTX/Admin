#!/bin/bash
# build.sh — compiles main.cc, CheckPaths.cc, ScanInfo.cc, CopyTree.cc, Manifest.cc, ZipStore.cc into cc/backup/backup/build/backup using the Android NDK aarch64 clang++
mkdir -p build
/home/Arch/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android30-clang++ -static -o build/backup main.cc CheckPaths.cc ScanInfo.cc CopyTree.cc Manifest.cc ZipStore.cc
[ $? -eq 0 ] && echo "✅ built: build/backup"