SDK=$(grep '^sdk.dir=' /home/Arch/project/Admin/android/local.properties 2>/dev/null | cut -d= -f2-)
CLANG=$(find "${SDK:-${ANDROID_HOME:-$HOME/Android/Sdk}}/ndk" -name 'aarch64-linux-android29-clang' 2>/dev/null | sort -V | tail -1)
"$CLANG" -shared -fPIC -O2 -Wall /home/Arch/project/test/ConPass.c -o /home/Arch/project/test/ConPass.so -ldl && ls -lh /home/Arch/project/test/ConPass.so
