#!/bin/sh
# build.sh — builds cliphook.so from cliphook.c for aarch64 Android 13 (API 33).
# Uses NDK 27.0.12077973 by default. Change NDK_VER if you prefer 26.x or 28.x.
# Output: ./cliphook.so

set -e

NDK_VER="27.0.12077973"
NDK="/home/Arch/Android/Sdk/ndk/${NDK_VER}"
TOOLCHAIN="${NDK}/toolchains/llvm/prebuilt/linux-x86_64/bin"
CC="${TOOLCHAIN}/aarch64-linux-android33-clang"

if [ ! -x "$CC" ]; then
    echo "compiler not found: $CC" >&2
    echo "check NDK_VER or install NDK 27.0.12077973" >&2
    exit 1
fi

"$CC" \
    -shared \
    -fPIC \
    -O2 \
    -Wall \
    -o cliphook.so \
    cliphook.c \
    -llog \
    -landroid

echo "built: $(pwd)/cliphook.so"