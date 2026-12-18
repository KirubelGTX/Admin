#!/bin/bash
# build.sh — rebuild every AdminHook reference artifact in one command.
# Produces: ah.so, classes.dex (from JavaTarget), bootart.so, bootart.dex.
# Pushes all 4 to /data/local/tmp/ on phone.
# Run from any directory; script cds to its own folder first.
set -e
cd "$(dirname "$0")"

NDK_CLANG=/home/Arch/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android28-clang
D8=/home/Arch/Android/Sdk/build-tools/34.0.0/d8

echo "=== ah.so (15/15 template) ==="
$NDK_CLANG -O0 -g -Wall -shared -fPIC -pthread -o ah.so ah.c

echo "=== JavaTarget.dex ==="
if [ ! -f JavaTarget.dex ]; then
    javac --release 8 -d . JavaTarget.java
    $D8 --min-api 28 JavaTarget.class 'JavaTarget$Inner.class' 'JavaTarget$Nested.class' || echo "WARN: d8 failed, no JavaTarget.dex"
    if [ -f classes.dex ]; then mv classes.dex JavaTarget.dex; fi
fi

echo "=== bootart.so (boot.art hook) ==="
$NDK_CLANG -O0 -g -Wall -shared -fPIC -o bootart.so bootart.c

echo "=== bootart.dex (BootArtTarget) ==="
rm -f BootArtTarget*.class bootart.dex
javac --release 8 -d . BootArtTarget.java
$D8 --min-api 28 BootArtTarget.class
if [ -f classes.dex ]; then mv classes.dex bootart.dex; fi

echo "=== push to phone ==="
adb push ah.so /data/local/tmp/ah.so
adb push JavaTarget.dex /data/local/tmp/classes.dex
adb push bootart.so /data/local/tmp/bootart.so
adb push bootart.dex /data/local/tmp/bootart.dex

echo ""
echo "=== Done. All reference files on phone. ==="