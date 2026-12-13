#!/bin/sh
# bsh.sh — builds sshook.so from SSHook.c for aarch64 Android 13 (API 33).
# Uses NDK 28.2.13676358. Output: ./sshook.so
# Links -ldl only (JNI comes from runtime, not a lib).

set -e

NDK="/home/Arch/Android/Sdk/ndk/28.2.13676358"
TOOLCHAIN="${NDK}/toolchains/llvm/prebuilt/linux-x86_64/bin"
CC="${TOOLCHAIN}/aarch64-linux-android33-clang"

if [ ! -x "$CC" ]; then
    echo "compiler not found: $CC" >&2
    exit 1
fi

"$CC" \
  -shared -fPIC -O2 -Wall \
  -o sshook.so SSHook.c \
  -ldl

echo "built: $(pwd)/sshook.so"