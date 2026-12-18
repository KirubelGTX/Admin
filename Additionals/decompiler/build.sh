#!/usr/bin/env bash
# build.sh
# Builds "boot" binary via CMake into ./build
# Needs: cmake, gcc, zlib, lz4, xz, bzip2, pkgconf
# Usage: ./build.sh

set -e
cd "$(dirname "$0")"
mkdir -p build
cd build
cmake ..
make -j"$(nproc)"
echo "done: $(pwd)/boot"
