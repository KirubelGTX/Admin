// bootart.c — AdminHook test payload for hooking boot.art methods.
// Hooks Character.isDigit / isLetter / isWhitespace (java.lang, boot.art).
// Same mechanism as test/ah.c: find ArtMethod, save entry_point at +0x18,
// mprotect page, overwrite with native function returning true (1).
// Proves boot.art methods are hookable via our mprotect path on A16 arm64.
// Logs to /data/local/tmp/bootart.txt (append mode).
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
    int fd = open("/data/local/tmp/bootart.txt", O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) return;
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) write(fd, buf, n);
    close(fd);
}

__attribute__((visibility("hidden")))
int hook_isDigit(void *am, int c) { (void)am; (void)c; return 1; }

__attribute__((visibility("hidden")))
int hook_isLetter(void *am, int c) { (void)am; (void)c; return 1; }

__attribute__((visibility("hidden")))
int hook_isWhitespace(void *am, int c) { (void)am; (void)c; return 1; }

// function:make_writable — mprotect page preserving exec bit if present. calls: fopen, fgets, mprotect.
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

// function:try_install_static — find static method, save orig entry, overwrite with hook. calls: GetStaticMethodID, make_writable, __atomic_store_n.
static int try_install_static(JNIEnv *env, jclass cls, const char *name, const char *sig, void *hook_fn, const char *label) {
    jmethodID mid = (*env)->GetStaticMethodID(env, cls, name, sig);
    void **slot;
    unsigned long orig;
    if (!mid) {
        (*env)->ExceptionClear(env);
        logline("[bootart] %s: GetStaticMethodID FAILED\n", label);
        return -1;
    }
    slot = (void**)((char*)mid + ENTRY_POINT_OFFSET);
    orig = (unsigned long)*slot;
    if (make_writable(slot) != 0) {
        logline("[bootart] %s: make_writable FAILED\n", label);
        return -2;
    }
    __atomic_store_n((unsigned long*)slot, (unsigned long)hook_fn, __ATOMIC_RELEASE);
    logline("[bootart] %s: ok slot=%p orig=0x%lx new=%p flags=0x%x\n",
            label, (void*)slot, orig, hook_fn, *(unsigned int*)((char*)mid + 0x04));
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

__attribute__((constructor))
static void on_load(void) {
    JNI_GetCreatedJavaVMs_t get_vms;
    JavaVM *vm = NULL;
    jsize n = 0;
    JNIEnv *env = NULL;
    jclass charCls;
    int ok = 0, fail = 0;

    logline("[bootart] start pid=%d\n", (int)getpid());

    get_vms = (JNI_GetCreatedJavaVMs_t)dlsym(RTLD_DEFAULT, "JNI_GetCreatedJavaVMs");
    if (!get_vms) { logline("[bootart] dlsym failed\n"); return; }
    if (get_vms(&vm, 1, &n) != 0 || n == 0 || !vm) { logline("[bootart] no vm\n"); return; }
    if ((*vm)->AttachCurrentThread(vm, &env, NULL) != 0 || !env) { logline("[bootart] attach failed\n"); return; }

    charCls = (*env)->FindClass(env, "java/lang/Character");
    if (!charCls) { logline("[bootart] Character not found\n"); (*env)->ExceptionClear(env); return; }
    logline("[bootart] Character=%p\n", (void*)charCls);

    if (try_install_static(env, charCls, "isDigit", "(C)Z", (void*)hook_isDigit, "isDigit")==0) ok++; else fail++;
    if (try_install_static(env, charCls, "isLetter", "(C)Z", (void*)hook_isLetter, "isLetter")==0) ok++; else fail++;
    if (try_install_static(env, charCls, "isWhitespace", "(C)Z", (void*)hook_isWhitespace, "isWhitespace")==0) ok++; else fail++;

    logline("[bootart] ===== done ok=%d fail=%d =====\n", ok, fail);
}