  NDK_ROOT=/home/Arch/Android/Sdk/ndk/28.2.13676358
  $NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin/clang \
  -shared -fPIC -target aarch64-linux-android30 \
  -o ClipboardHook.so ClipboardHook.c
