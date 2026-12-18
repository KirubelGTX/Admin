# AdminHook — Kernel-Level Java Method Hooker

**Status:** Mechanism fully proven. Ready for system_server.
**Built:** 2026-10-21
**Device:** TECNO KI7, MT6768, Android 16, FireKernel 4.19.191

---

## What This Is

A kernel-module-based Java method hooker that:
- injects into any Android process from kernel space
- hooks any Java method by overwriting its `ArtMethod` entry point
- requires NO changes to target code
- uses NO LSPosed, NO LSPlant, NO Xposed framework
- works on system_server, app processes, zygote, any JVM

The full stack is:
1. `AdminHook.ko` — kernel module, `/proc/ah`, dlopen injection
2. `ah.so` / target-specific `.so` — JNI + ART hooking payload
3. (optional) `classes.dex` — test Java target

---

## Verified Capabilities (all proven on device)

| Test | Result |
|------|--------|
| Inject .so into a C binary | ✅ |
| Inject .so into `zygote64` | ✅ |
| Inject .so into `app_process` running Java | ✅ |
| Get JNIEnv from injected .so | ✅ |
| Find target Java class via thread classloaders | ✅ |
| Get `ArtMethod*` for target method | ✅ |
| Hook instance method, all primitive returns | ✅ |
| Hook static method | ✅ |
| Hook `long`, `boolean`, `int`, `String` returns | ✅ |
| Hook `void` method (skip body) | ✅ |
| Hook `synchronized` method | ✅ |
| Hook overloaded method (correct signature) | ✅ |
| Hook inner class method | ✅ |
| Hook static nested class method | ✅ |
| Hook `java.lang.*` boot.art method | ✅ |
| Hook `java.lang.Character` (boot.art) | ✅ |
| Control method untouched (precise hooking) | ✅ |

**Score: 15/15 user methods, 3/3 boot.art methods. Zero crashes.**

---

## The Core Mechanism

Every Java method is backed by an `ArtMethod` struct. On A16 arm64:
- Total size: **32 bytes**
- Field `entry_point_from_quick_compiled_code_` is at **offset 0x18**
- `access_flags` field is at **offset 0x04**

### To hook:
1. `GetMethodID(cls, name, sig)` → returns raw `ArtMethod*`
2. Save original entry_point at `ArtMethod + 0x18`
3. `mprotect` the page containing `ArtMethod + 0x18` (preserve exec bit if page had it)
4. `__atomic_store_n` our native hook function address to `ArtMethod + 0x18`
5. Done. Next call to the method jumps to our function.

### Native hook function signature (aarch64 ABI):
```c
int  hook(void *artMethod, void *this_obj, ...args) { return new_value; }
long hook(void *artMethod, void *this_obj) { return 8888L; }
void hook(void *artMethod, void *this_obj) { /* skip body */ }