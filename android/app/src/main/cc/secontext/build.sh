#!/bin/bash
# build.sh: builds secontext for the phone (arm64, Android level 24) into the build folder.
# Input: all .cc files next to this file. Output: build/secontext (C++ part packed inside).
# Change NdkPath below if your NDK lives somewhere else.
# Stops right away if the compile fails.

set -e
NdkPath="/home/Arch/Android/Sdk/ndk/28.2.13676358"
cd "$(dirname "$0")"
mkdir -p build
"$NdkPath/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android24-clang++" -std=c++17 -static-libstdc++ -o build/secontext *.cc -lz
echo "built: build/secontext"