// SSHook.c — AdminHook payload: force-allow screenshots from all apps.
// Hooks WindowState.isSecureLocked()Z in system_server, always returns false.
// Effect: FLAG_SECURE ignored for all windows, screenshot/recording captures real content.
// No app restart needed — checked per-capture by system_server.
// Same ArtMethod +0x18 overwrite as install.c.
// calls: JNI_GetCreatedJavaVMs, AttachCurrentThread, find_class_any_loader,
//        GetStaticMethodID, make_writable, __atomic_store_n, logline.

#include <fcntl.h>
#include <unistd.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <jni.h>

#define ENTRY_POINT_OFFSET 0x18

#define TARGET_CLASS  "com/android/server/wm/WindowState"
#define TARGET_METHOD "isSecureLocked"
#define TARGET_SIG    "()Z"

#define LOG_FILE "/data/admin/ss/error.log"
#define LOG_DIR  "/data/admin/ss"

typedef jint (*JNI_GetCreatedJavaVMs_t)(JavaVM**, jsize, jsize*);

static JavaVM *g_vm = NULL;

// function:logline — appends a line to the log file. calls: open, vsnprintf, write, close.
static void logline(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    int n;
    int fd;
    mkdir("/data/admin", 0777);
    mkdir(LOG_DIR, 0777);
    fd = open(LOG_FILE, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) return;
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) write(fd, buf, n);
    close(fd);
}

// function:make_writable — makes the page containing addr writable, preserving exec bit. calls: fopen, fgets, sscanf, mprotect, fclose.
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
                        if (mprotect((void *)page_start, 0x1000, prot) == 0) rc = 0;
                    }
                    break;
                }
            }
        }
    }
    fclose(f);
    return rc;
}

// function:try_loader — tries loader.loadClass(name), returns jclass or NULL. calls: GetObjectClass, GetMethodID, NewStringUTF, CallObjectMethod.
static jclass try_loader(JNIEnv *env, jobject loader, const char *name) {
    jclass ldr_cls = (*env)->GetObjectClass(env, loader);
    if (!ldr_cls) return NULL;
    {
        jmethodID load_class = (*env)->GetMethodID(env, ldr_cls, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
        jstring jname;
        jobject result;
        if (!load_class) { (*env)->ExceptionClear(env); (*env)->DeleteLocalRef(env, ldr_cls); return NULL; }
        jname = (*env)->NewStringUTF(env, name);
        result = (*env)->CallObjectMethod(env, loader, load_class, jname);
        (*env)->DeleteLocalRef(env, jname);
        (*env)->DeleteLocalRef(env, ldr_cls);
        if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); return NULL; }
        return (jclass)result;
    }
}

// function:find_class_any_loader — FindClass then thread-classloader fallback. calls: FindClass, GetAllStackTraces, try_loader.
static jclass find_class_any_loader(JNIEnv *env, const char *name) {
    jclass cls = (*env)->FindClass(env, name);
    jclass thread_cls;
    jmethodID get_all, get_ctx;
    jobject map, set;
    jobjectArray threads;
    jsize count;
    jclass map_cls, set_cls;
    jmethodID key_set, to_array;

    if (cls) return cls;
    (*env)->ExceptionClear(env);

    thread_cls = (*env)->FindClass(env, "java/lang/Thread");
    if (!thread_cls) { (*env)->ExceptionClear(env); return NULL; }
    get_all = (*env)->GetStaticMethodID(env, thread_cls, "getAllStackTraces", "()Ljava/util/Map;");
    get_ctx = (*env)->GetMethodID(env, thread_cls, "getContextClassLoader", "()Ljava/lang/ClassLoader;");
    if (!get_all || !get_ctx) { (*env)->ExceptionClear(env); return NULL; }
    map = (*env)->CallStaticObjectMethod(env, thread_cls, get_all);
    if (!map) return NULL;
    map_cls = (*env)->GetObjectClass(env, map);
    key_set = (*env)->GetMethodID(env, map_cls, "keySet", "()Ljava/util/Set;");
    set = (*env)->CallObjectMethod(env, map, key_set);
    if (!set) return NULL;
    set_cls = (*env)->GetObjectClass(env, set);
    to_array = (*env)->GetMethodID(env, set_cls, "toArray", "()[Ljava/lang/Object;");
    threads = (jobjectArray)(*env)->CallObjectMethod(env, set, to_array);
    if (!threads) return NULL;
    count = (*env)->GetArrayLength(env, threads);
    for (jsize i = 0; i < count && !cls; i++) {
        jobject t = (*env)->GetObjectArrayElement(env, threads, i);
        if (!t) continue;
        {
            jobject loader = (*env)->CallObjectMethod(env, t, get_ctx);
            if (loader) {
                cls = try_loader(env, loader, name);
                (*env)->DeleteLocalRef(env, loader);
            }
        }
        (*env)->DeleteLocalRef(env, t);
    }
    return cls;
}

// function:hook_isSecureLocked — always returns false, forcing FLAG_SECURE off for all windows. calls: none.
__attribute__((visibility("hidden")))
int hook_isSecureLocked(void *art_method, void *this_obj) {
    (void)art_method;
    (void)this_obj;
    return 0;
}

// function:on_load — constructor: attaches JVM, finds WindowState, patches isSecureLocked entry_point. calls: JNI_GetCreatedJavaVMs, AttachCurrentThread, find_class_any_loader, GetMethodID, make_writable, __atomic_store_n.
__attribute__((constructor))
static void on_load(void) {
    JNI_GetCreatedJavaVMs_t get_vms;
    jsize n = 0;
    JNIEnv *env = NULL;
    jclass cls;
    jmethodID mid;
    void **slot;
    unsigned long orig;

    logline("[sshook] ===== start pid=%d =====\n", (int)getpid());

    get_vms = (JNI_GetCreatedJavaVMs_t)dlsym(RTLD_DEFAULT, "JNI_GetCreatedJavaVMs");
    if (!get_vms) { logline("[sshook] dlsym FAILED\n"); return; }
    if (get_vms(&g_vm, 1, &n) != 0 || n == 0 || !g_vm) { logline("[sshook] no vm\n"); return; }
    if ((*g_vm)->AttachCurrentThread(g_vm, &env, NULL) != 0 || !env) { logline("[sshook] attach FAILED\n"); return; }

    cls = find_class_any_loader(env, TARGET_CLASS);
    if (!cls) { logline("[sshook] class not found\n"); return; }
    logline("[sshook] class found\n");

    mid = (*env)->GetMethodID(env, cls, TARGET_METHOD, TARGET_SIG);
    if (!mid) { (*env)->ExceptionClear(env); logline("[sshook] GetMethodID FAILED\n"); return; }
    logline("[sshook] method=%p\n", (void *)mid);

    slot = (void **)((char *)mid + ENTRY_POINT_OFFSET);
    orig = (unsigned long)*slot;
    logline("[sshook] slot=%p orig=0x%lx\n", (void *)slot, orig);

    if (make_writable(slot) != 0) { logline("[sshook] make_writable FAILED\n"); return; }
    __atomic_store_n((unsigned long *)slot, (unsigned long)hook_isSecureLocked, __ATOMIC_RELEASE);

    logline("[sshook] HOOKED new=0x%lx\n", (unsigned long)hook_isSecureLocked);
    logline("[sshook] ===== done =====\n");
}