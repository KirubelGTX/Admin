#!/bin/bash
# build.sh — builds static libpcap with the NDK, then compiles every LocalBlaster .cc into build/LocalBlaster.
# Needs env NDK_DIR (gradle passes it) and cmake in PATH. xxhash.h comes from the cc root folder (one level up).
# Output: build/LocalBlaster
set -e
cd "$(dirname "$0")"
HERE="$(pwd)"
CC_ROOT="$(cd .. && pwd)"
PCAP_SRC="$CC_ROOT/libpcap"
PCAP_BUILD="$HERE/build/libpcap"
OUT="$HERE/build/LocalBlaster"

# gradle passes NDK_DIR; run by hand it falls back to the SDK NDK gradle uses
if [ -z "$NDK_DIR" ]; then
    NDK_DIR="${ANDROID_HOME:-$HOME/Android/Sdk}/ndk/26.1.10909125"
fi
if [ ! -d "$NDK_DIR" ]; then
    echo "NDK not found: $NDK_DIR" >&2
    exit 1
fi

TOOLCHAIN="$NDK_DIR/toolchains/llvm/prebuilt/linux-x86_64"
CXX="$TOOLCHAIN/bin/aarch64-linux-android29-clang++"
if [ ! -x "$CXX" ]; then
    echo "NDK clang++ not found: $CXX" >&2
    exit 1
fi

# libpcap: static only, no dbus, linux (AF_PACKET) capture, same options CMake used before
mkdir -p "$PCAP_BUILD"
cmake -S "$PCAP_SRC" -B "$PCAP_BUILD" \
    -DCMAKE_TOOLCHAIN_FILE="$NDK_DIR/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a \
    -DANDROID_PLATFORM=android-29 \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_SHARED_LIBS=OFF \
    -DDISABLE_DBUS=ON \
    -DPCAP_TYPE=linux
cmake --build "$PCAP_BUILD" --target pcap_static -j"$(nproc)"

LIBPCAP_A="$(find "$PCAP_BUILD" -name 'libpcap*.a' | head -n1)"
if [ -z "$LIBPCAP_A" ]; then
    echo "libpcap static lib not produced" >&2
    exit 1
fi

# daemon: every .cc in this folder, -O3, static libgcc/libstdc++, dl
"$CXX" -O3 \
    -I"$HERE" -I"$CC_ROOT" -I"$PCAP_SRC" -I"$PCAP_BUILD" \
    "$HERE"/*.cc \
    -o "$OUT" \
    "$LIBPCAP_A" -ldl \
    -static-libgcc -static-libstdc++

echo "built $OUT"
