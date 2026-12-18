#!/bin/bash
# build.sh
# Compiles fake stubs, then FocusBroadcastReceiver.java against them, then dex's ONLY our classes to FBR.dex
# Output: FBR.dex in same folder as this script

ANDROID_JAR="/home/Arch/Android/Sdk/platforms/android-34/android.jar"
D8="/home/Arch/Android/Sdk/build-tools/34.0.0/d8"

mkdir -p build

javac --release 11 -classpath "$ANDROID_JAR" -d ./stubOut $(find stubs -name "*.java")
javac --release 11 -classpath "$ANDROID_JAR:./stubOut" -d ./out FocusBroadcastReceiver.java

"$D8" --lib "$ANDROID_JAR" --classpath ./stubOut --output ./build ./out/FocusBroadcastReceiver.class ./out/FocusBroadcastReceiver\$FocusListener.class

mv build/classes.dex build/FBR.dex

/home/Arch/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android29-clang++ -shared -fPIC -o ./build/FocusSocket.so Socket.cc -llog -static-libstdc++

/home/Arch/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android29-clang++ -o ./build/Focus main.cc -static-libstdc++

echo "done -> FBR.dex"