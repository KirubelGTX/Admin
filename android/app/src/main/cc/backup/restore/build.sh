#!/bin/bash
# build.sh — compiles main.cc, NameMap.cc, ManifestRead.cc, ZipRead.cc, ApplyMeta.cc into cc/backup/restore/build/restore using the Android NDK aarch64 clang++
mkdir -p build
/home/Arch/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android30-clang++ -static -o build/restore main.cc NameMap.cc ManifestRead.cc ZipRead.cc ApplyMeta.cc
[ $? -eq 0 ] && echo "✅ built: build/restore"