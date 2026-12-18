#!/bin/bash
set -e
cd "$(dirname "$0")"

echo "=== 1. Compile Java ==="
javac --release 8 -d . BootArtTarget.java

echo "=== 2. DEX conversion ==="
~/Android/Sdk/build-tools/34.0.0/d8 --min-api 28 BootArtTarget.class

echo "=== 3. Compile bootart.so ==="
make

echo "=== 4. Push to phone ==="
adb push bootart.so /data/local/tmp/bootart.so
adb push classes.dex /data/local/tmp/bootart.dex

echo ""
echo "=== Ready. Run on phone: ==="
echo "adb shell"
echo "killall app_process"
echo "CLASSPATH=/data/local/tmp/bootart.dex app_process /data/local/tmp BootArtTarget > /data/local/tmp/bootart.log 2>&1 &"
echo "sleep 3"
echo "rm -f /data/local/tmp/bootart.txt"
echo 'pid=$(pidof app_process)'
echo 'echo "hook /data/local/tmp/bootart.so $pid" > /proc/ah'
echo "sleep 3"
echo "tail -10 /data/local/tmp/bootart.log"
echo "cat /data/local/tmp/bootart.txt"