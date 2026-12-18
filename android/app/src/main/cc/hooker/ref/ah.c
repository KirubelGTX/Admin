// ah.c — inject payload for AdminHook. Comprehensive reference template.
// Attaches to JavaVM, finds JavaTarget (and $Inner / $Nested), hooks every
// test method by overwriting ArtMethod.entry_point_from_quick_compiled_code_
// at offset 0x18 (verified exec-r-xp on A16 arm64, ArtMethod is 32 bytes).
// Each hook is a plain C function matching ART's calling ABI (x0=ArtMethod,
// x1=this or arg0, ...). Return types: int->w0, long->x0, bool->w0 0/1,
// String->x0 (raw mirror::String*, NOT an IRI), void->ignored.
// Leaves factorial() unhooked as a control to prove targeted hooks only.
// mprotect uses /proc/self/maps to preserve exec bit if page had it.
// Logs to /data/local/tmp/ah4.txt (append mode).
// calls: dlsym, JNI_GetCreatedJavaVMs, AttachCurrentThread, FindClass,
// getAllStackTraces, loadClass, GetMethodID, fopen, fgets, mprotect,
// __atomic_store_n.
#include <fcntl.h>
#include <unistd.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <sys/mman.h>
#include <jni.h>

#define ENTRY_POINT_OFFSET 0x18

typedef jint (*JNI_GetCreatedJavaVMs_t)(JavaVM**, jsize, jsize*);

static void logline(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    int n;
    int fd = open("/data/local/tmp/ah4.txt", O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) return;
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) write(fd, buf, n);
    close(fd);
}

// ===== hook functions (ART ABI: x0=ArtMethod, x1=this/arg0, w2/x2=arg1, ...) =====

__attribute__((visibility("hidden")))
int hook_getInstanceInt(void *am, void *this_obj) { (void)am; (void)this_obj; return 9999; }

__attribute__((visibility("hidden")))
int hook_getStaticInt(void *am) { (void)am; return 7777; }

__attribute__((visibility("hidden")))
long hook_getLong(void *am, void *this_obj) { (void)am; (void)this_obj; return 8888L; }

__attribute__((visibility("hidden")))
int hook_getBool(void *am, void *this_obj) { (void)am; (void)this_obj; return 1; }

// getString(String replacement) — return the replacement arg (x2 = raw String*)
__attribute__((visibility("hidden")))
void *hook_getString(void *am, void *this_obj, void *replacement) {
    (void)am; (void)this_obj;
    return replacement;
}

// add(int a, int b) — return 99999 ignoring args
__attribute__((visibility("hidden")))
int hook_add(void *am, void *this_obj, int a, int b) {
    (void)am; (void)this_obj; (void)a; (void)b;
    return 99999;
}

__attribute__((visibility("hidden")))
int hook_withLocalVar(void *am, void *this_obj) { (void)am; (void)this_obj; return 5555; }

// sideEffect() void — do nothing (skip body)
__attribute__((visibility("hidden")))
void hook_sideEffect(void *am, void *this_obj) { (void)am; (void)this_obj; }

__attribute__((visibility("hidden")))
int hook_getSynced(void *am, void *this_obj) { (void)am; (void)this_obj; return 666; }

__attribute__((visibility("hidden")))
int hook_overloaded_noarg(void *am, void *this_obj) { (void)am; (void)this_obj; return 101; }

__attribute__((visibility("hidden")))
int hook_overloaded_arg(void *am, void *this_obj, int x) {
    (void)am; (void)this_obj; (void)x;
    return 202;
}

__attribute__((visibility("hidden")))
int hook_getInner(void *am, void *this_obj) { (void)am; (void)this_obj; return 123; }

__attribute__((visibility("hidden")))
int hook_getNested(void *am) { (void)am; return 456; }

// ===== 7 new tests: boot.art / critical native / JIT density =====

__attribute__((visibility("hidden")))
int hook_hot1(void *am, void *this_obj) { (void)am; (void)this_obj; return 5555; }

__attribute__((visibility("hidden")))
int hook_hot2(void *am, void *this_obj) { (void)am; (void)this_obj; return 4444; }

// function:is_critical_or_fast_native — reads access_flags at ArtMethod+0x04. calls: nothing.
static int is_critical_or_fast_native(void *artmethod) {
    unsigned int flags = *(unsigned int*)((char*)artmethod + 0x04);
    if (flags & 0x00200000) return 1;
    if (flags & 0x00080000) return 1;
    return 0;
}

// ===== helpers =====

// function:make_writable — if page containing addr is writable, return 0. else mprotect it preserving exec bit. calls: fopen, fgets, mprotect.
static int make_writable(void *addr) {
    unsigned long page_start = (unsigned long)addr & ~0xFFFUL;
    FILE *f = fopen("/proc/self/maps", "r");
    int rc = -1;
    if (!f) return -1;
    {
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            unsigned long s = 0, e = 0;
            char perms[8] = {0};
            if (sscanf(line, "%lx-%lx %7s", &s, &e, perms) == 3) {
                if (page_start >= s && page_start < e) {
                    if (perms[1] == 'w') { rc = 0; break; }
                    {
                        int prot = PROT_READ | PROT_WRITE;
                        if (perms[2] == 'x') prot |= PROT_EXEC;
                        if (mprotect((void*)page_start, 0x1000, prot) == 0) rc = 0;
                    }
                    break;
                }
            }
        }
    }
    fclose(f);
    return rc;
}

// function:try_install — find method by name+sig, save original, overwrite entry_point with hook_fn. calls: GetMethodID, make_writable, __atomic_store_n.
static int try_install(JNIEnv *env, jclass cls, const char *name, const char *sig, void *hook_fn, const char *label) {
    jmethodID mid = (*env)->GetMethodID(env, cls, name, sig);
    void **slot;
    unsigned long orig;
    if (!mid) {
        (*env)->ExceptionClear(env);
        logline("[ah7] %s: GetMethodID(%s,%s) FAILED\n", label, name, sig);
        return -1;
    }
    slot = (void**)((char*)mid + ENTRY_POINT_OFFSET);
    orig = (unsigned long)*slot;
    if (make_writable(slot) != 0) {
        logline("[ah7] %s: make_writable FAILED\n", label);
        return -2;
    }
    __atomic_store_n((unsigned long*)slot, (unsigned long)hook_fn, __ATOMIC_RELEASE);
    logline("[ah7] %s: ok  slot=%p orig=0x%lx new=%p flags=0x%x\n", label, (void*)slot, orig, hook_fn,
            *(unsigned int*)((char*)mid + 0x04));
    return 0;
}

// function:try_install_static — same as try_install but for static methods, uses GetStaticMethodID. calls: GetStaticMethodID, make_writable, __atomic_store_n.
static int try_install_static(JNIEnv *env, jclass cls, const char *name, const char *sig, void *hook_fn, const char *label) {
    jmethodID mid = (*env)->GetStaticMethodID(env, cls, name, sig);
    void **slot;
    unsigned long orig;
    if (!mid) {
        (*env)->ExceptionClear(env);
        logline("[ah7] %s: GetStaticMethodID(%s,%s) FAILED\n", label, name, sig);
        return -1;
    }
    slot = (void**)((char*)mid + ENTRY_POINT_OFFSET);
    orig = (unsigned long)*slot;
    if (make_writable(slot) != 0) {
        logline("[ah7] %s: make_writable FAILED\n", label);
        return -2;
    }
    __atomic_store_n((unsigned long*)slot, (unsigned long)hook_fn, __ATOMIC_RELEASE);
    logline("[ah7] %s: ok  slot=%p orig=0x%lx new=%p flags=0x%x\n", label, (void*)slot, orig, hook_fn,
            *(unsigned int*)((char*)mid + 0x04));
    return 0;
}

// function:try_loader — loader.loadClass(name). calls: GetObjectClass, GetMethodID, CallObjectMethod.
static jclass try_loader(JNIEnv *env, jobject loader, const char *name) {
    jclass ldrCls = (*env)->GetObjectClass(env, loader);
    jmethodID loadClass;
    jstring jname;
    jobject result;
    if (!ldrCls) return NULL;
    loadClass = (*env)->GetMethodID(env, ldrCls, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    if (!loadClass) { (*env)->ExceptionClear(env); (*env)->DeleteLocalRef(env, ldrCls); return NULL; }
    jname = (*env)->NewStringUTF(env, name);
    result = (*env)->CallObjectMethod(env, loader, loadClass, jname);
    (*env)->DeleteLocalRef(env, jname);
    (*env)->DeleteLocalRef(env, ldrCls);
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); return NULL; }
    return (jclass)result;
}

// function:find_class_any_loader — direct FindClass, then thread classloader fallback. calls: FindClass, getAllStackTraces, try_loader.
static jclass find_class_any_loader(JNIEnv *env, const char *name) {
    jclass cls = (*env)->FindClass(env, name);
    jclass threadCls;
    jmethodID getAll, getCtx;
    jobject map, set;
    jobjectArray threads;
    jsize count;
    jclass mapCls, setCls;
    jmethodID keySet, toArray;
    if (cls) return cls;
    (*env)->ExceptionClear(env);

    threadCls = (*env)->FindClass(env, "java/lang/Thread");
    if (!threadCls) return NULL;
    getAll = (*env)->GetStaticMethodID(env, threadCls, "getAllStackTraces", "()Ljava/util/Map;");
    getCtx = (*env)->GetMethodID(env, threadCls, "getContextClassLoader", "()Ljava/lang/ClassLoader;");
    if (!getAll || !getCtx) return NULL;
    map = (*env)->CallStaticObjectMethod(env, threadCls, getAll);
    if (!map) return NULL;
    mapCls = (*env)->GetObjectClass(env, map);
    keySet = (*env)->GetMethodID(env, mapCls, "keySet", "()Ljava/util/Set;");
    set = (*env)->CallObjectMethod(env, map, keySet);
    if (!set) return NULL;
    setCls = (*env)->GetObjectClass(env, set);
    toArray = (*env)->GetMethodID(env, setCls, "toArray", "()[Ljava/lang/Object;");
    threads = (jobjectArray)(*env)->CallObjectMethod(env, set, toArray);
    if (!threads) return NULL;
    count = (*env)->GetArrayLength(env, threads);
    for (jsize i = 0; i < count && !cls; i++) {
        jobject t = (*env)->GetObjectArrayElement(env, threads, i);
        jobject loader;
        if (!t) continue;
        loader = (*env)->CallObjectMethod(env, t, getCtx);
        if (loader) {
            cls = try_loader(env, loader, name);
            (*env)->DeleteLocalRef(env, loader);
        }
        (*env)->DeleteLocalRef(env, t);
    }
    return cls;
}

__attribute__((constructor))
static void on_load(void) {
    JNI_GetCreatedJavaVMs_t get_vms;
    JavaVM *vm = NULL;
    jsize n = 0;
    JNIEnv *env = NULL;
    jclass top, inner, nested;
    int ok = 0, fail = 0;

    logline("[ah7] ===== start pid=%d =====\n", (int)getpid());

    get_vms = (JNI_GetCreatedJavaVMs_t)dlsym(RTLD_DEFAULT, "JNI_GetCreatedJavaVMs");
    if (!get_vms) { logline("[ah7] dlsym failed\n"); return; }
    if (get_vms(&vm, 1, &n) != 0 || n == 0 || !vm) { logline("[ah7] no vm\n"); return; }
    if ((*vm)->AttachCurrentThread(vm, &env, NULL) != 0 || !env) { logline("[ah7] attach failed\n"); return; }

    top    = find_class_any_loader(env, "JavaTarget");
    inner  = find_class_any_loader(env, "JavaTarget$Inner");
    nested = find_class_any_loader(env, "JavaTarget$Nested");
    logline("[ah7] classes: top=%p inner=%p nested=%p\n", (void*)top, (void*)inner, (void*)nested);

    if (top) {
        if (try_install(env, top, "getInstanceInt", "()I", (void*)hook_getInstanceInt, "getInstanceInt")==0) ok++; else fail++;
        if (try_install_static(env, top, "getStaticInt", "()I", (void*)hook_getStaticInt, "getStaticInt")==0) ok++; else fail++;
        if (try_install(env, top, "getLong", "()J", (void*)hook_getLong, "getLong")==0) ok++; else fail++;
        if (try_install(env, top, "getBool", "()Z", (void*)hook_getBool, "getBool")==0) ok++; else fail++;
        if (try_install(env, top, "getString", "(Ljava/lang/String;)Ljava/lang/String;", (void*)hook_getString, "getString")==0) ok++; else fail++;
        if (try_install(env, top, "add", "(II)I", (void*)hook_add, "add")==0) ok++; else fail++;
        if (try_install(env, top, "withLocalVar", "()I", (void*)hook_withLocalVar, "withLocalVar")==0) ok++; else fail++;
        if (try_install(env, top, "sideEffect", "()V", (void*)hook_sideEffect, "sideEffect")==0) ok++; else fail++;
        if (try_install(env, top, "getSynced", "()I", (void*)hook_getSynced, "getSynced")==0) ok++; else fail++;
        if (try_install(env, top, "overloaded", "()I", (void*)hook_overloaded_noarg, "overloaded()")==0) ok++; else fail++;
        if (try_install(env, top, "overloaded", "(I)I", (void*)hook_overloaded_arg, "overloaded(I)")==0) ok++; else fail++;
        // factorial() left UNHOOKED as control
    }
    if (inner) {
        if (try_install(env, inner, "getInner", "()I", (void*)hook_getInner, "Inner.getInner")==0) ok++; else fail++;
    }
    if (nested) {
        if (try_install_static(env, nested, "getNested", "()I", (void*)hook_getNested, "Nested.getNested")==0) ok++; else fail++;
    }

    // ===== 7 new tests =====
    {
        jclass strCls  = (*env)->FindClass(env, "java/lang/String");
        jclass mathCls = (*env)->FindClass(env, "java/lang/Math");
        jclass sysCls  = (*env)->FindClass(env, "java/lang/System");
        if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
        logline("[ah7] boot: String=%p Math=%p System=%p\n", (void*)strCls, (void*)mathCls, (void*)sysCls);

        // mprotect probes only (hooking these would crash JVM internals)
        if (strCls) {
            jmethodID m1 = (*env)->GetMethodID(env, strCls, "length", "()I");
            if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
            if (m1) {
                unsigned int fl = *(unsigned int*)((char*)m1 + 0x04);
                void *pg = (void*)(((unsigned long)((char*)m1 + 0x18)) & ~0xFFFUL);
                int rc = mprotect(pg, 0x1000, PROT_READ | PROT_WRITE);
                logline("[ah7] String.length flags=0x%x mprotect=%s\n", fl, rc == 0 ? "OK" : "FAIL");
            }
            jmethodID m2 = (*env)->GetMethodID(env, strCls, "hashCode", "()I");
            if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
            if (m2) {
                unsigned int fl = *(unsigned int*)((char*)m2 + 0x04);
                void *pg = (void*)(((unsigned long)((char*)m2 + 0x18)) & ~0xFFFUL);
                int rc = mprotect(pg, 0x1000, PROT_READ | PROT_WRITE);
                logline("[ah7] String.hashCode flags=0x%x mprotect=%s\n", fl, rc == 0 ? "OK" : "FAIL");
            }
        }
        if (mathCls) {
            jmethodID m = (*env)->GetStaticMethodID(env, mathCls, "abs", "(I)I");
            if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
            if (m) {
                unsigned int fl = *(unsigned int*)((char*)m + 0x04);
                logline("[ah7] Math.abs flags=0x%x critical=%d fast=%d\n", fl,
                        (fl & 0x00200000) ? 1 : 0, (fl & 0x00080000) ? 1 : 0);
            }
        }
        if (sysCls) {
            jmethodID m = (*env)->GetStaticMethodID(env, sysCls, "arraycopy", "(Ljava/lang/Object;ILjava/lang/Object;II)V");
            if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
            if (m) {
                unsigned int fl = *(unsigned int*)((char*)m + 0x04);
                logline("[ah7] System.arraycopy flags=0x%x critical=%d fast=%d\n", fl,
                        (fl & 0x00200000) ? 1 : 0, (fl & 0x00080000) ? 1 : 0);
            }
        }
        // real hooks on hot methods (user class, safe)
        if (top) {
            if (try_install(env, top, "hot1", "()I", (void*)hook_hot1, "hot1")==0) ok++; else fail++;
            if (try_install(env, top, "hot2", "()I", (void*)hook_hot2, "hot2")==0) ok++; else fail++;
        }
    }

    logline("[ah7] ===== done ok=%d fail=%d =====\n", ok, fail);
}