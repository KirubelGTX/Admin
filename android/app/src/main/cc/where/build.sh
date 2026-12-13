#!/bin/bash
# build.sh — compiles where.cc into cc/where/build/where using the Android NDK aarch64 clang++
mkdir -p build
/home/Arch/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android30-clang++ -static -o build/where where.cc
echo "✅ built: build/where"