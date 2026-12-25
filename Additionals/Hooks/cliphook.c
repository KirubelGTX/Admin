// cliphook.c — AdminHook payload for clipboard sync on Android 13.
// Hooks ClipboardService$ClipboardImpl.setPrimaryClip via ArtMethod overwrite.
// Broadcasts copied text to all clients on UNIX socket /data/admin/clipboard/syssoc.
// Receives [4-byte size][text] from socket clients and injects them as copies on the phone.
// Supports multiple clients at once; logs errors to error.log.
// Reuses the mprotect + entry_point overwrite pattern from ah.c.
#include <fcntl.h>
#include <unistd.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <errno.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <jni.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/un.h>

#define ENTRY_POINT_OFFSET 0x18
#define LOG_DIR "/data/admin/clipboard"
#define ERR_FILE LOG_DIR "/error.log"
#define SYSSOC_PATH LOG_DIR "/syssoc"
#define MAX_CLIENTS 16

typedef jint (*JNI_GetCreatedJavaVMs_t)(JavaVM**, jsize, jsize*);

// Saved state for calling original via un-hook + JNI + re-hook.
static void         **g_entry_slot = NULL;
static unsigned long  g_orig_entry = 0;
static unsigned long  g_hook_entry = 0;
static jmethodID      g_orig_mid   = NULL;
static __thread int   g_in_hook    = 0;

// Global class refs for safe cross-thread method resolution.
static jclass g_clipDataClass       = NULL;
static jclass g_clipItemClass       = NULL;

// Cached system ClassLoader global ref (set as context loader on worker thread).
static jobject g_system_loader = NULL;

// Cached ClipboardImpl global ref (set on first hook fire) for FIFO-injected copies.
static jobject g_clipboard_impl_ref = NULL;

// Cached ClipData.newPlainText jmethodID (for FIFO-injected copies).
static jmethodID g_newPlainText_mid = NULL;

// Outer ClipboardService ref + setPrimaryClipInternalLocked mid (bypasses permission, FIFO path).
static jobject g_outer_service_ref = NULL;
static jmethodID g_spcil_mid = NULL;


// Queue for ClipData objects to be processed by the worker thread.
static jobject g_queue[64];
static int g_queue_head = 0;
static int g_queue_tail = 0;
static pthread_mutex_t g_queue_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_queue_cond = PTHREAD_COND_INITIALIZER;

// function:ensure_log_dir — mkdir -p /data/admin/clipboard. calls: mkdir.
static void ensure_log_dir(void) {
    mkdir("/data/admin", 0777);
    mkdir(LOG_DIR, 0777);
}

// function:log_error — append a formatted error line to error.log. calls: open, write, close.
static void log_error(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    int n, fd;
    ensure_log_dir();
    fd = open(ERR_FILE, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) return;
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) write(fd, buf, n);
    close(fd);
}

// globals:client_fds — connected client socket fds + count, guarded by client_mutex.
static int g_client_fds[MAX_CLIENTS];
static int g_client_count = 0;
static pthread_mutex_t g_client_mutex = PTHREAD_MUTEX_INITIALIZER;

// function:broadcast_to_clients — send text+\n to every connected client, drop dead ones. calls: pthread_mutex_lock, write, shutdown.
static void broadcast_to_clients(const char *text) {
    char line[1100];
    int n, i;
    if (!text) return;
    n = snprintf(line, sizeof(line), "%s\n", text);
    if (n <= 0) return;
    pthread_mutex_lock(&g_client_mutex);
    for (i = 0; i < g_client_count; i++) {
        if (write(g_client_fds[i], line, n) != n) {
            shutdown(g_client_fds[i], SHUT_RDWR);
        }
    }
    pthread_mutex_unlock(&g_client_mutex);
}

// function:make_writable — if page containing addr is writable, return 0. else mprotect preserving exec bit. calls: fopen, fgets, mprotect.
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

// function:try_install — find method by name+sig, save orig entry, overwrite with hook_fn. calls: GetMethodID, make_writable, __atomic_store_n.
static int try_install(JNIEnv *env, jclass cls, const char *name, const char *sig,
                       void *hook_fn, const char *label, void **orig_out) {
    jmethodID mid = (*env)->GetMethodID(env, cls, name, sig);
    void **slot;
    if (!mid) {
        (*env)->ExceptionClear(env);
        log_error("[cliphook] %s: GetMethodID(%s,%s) FAILED\n", label, name, sig);
        return -1;
    }
    slot = (void**)((char*)mid + ENTRY_POINT_OFFSET);
    if (orig_out) *orig_out = *slot;
    g_entry_slot = slot;
    g_orig_entry = (unsigned long)*slot;
    g_hook_entry = (unsigned long)hook_fn;
    g_orig_mid   = mid;
    if (make_writable(slot) != 0) {
        log_error("[cliphook] %s: make_writable FAILED\n", label);
        return -2;
    }
    __atomic_store_n((unsigned long*)slot, (unsigned long)hook_fn, __ATOMIC_RELEASE);
    return 0;
}

// function:worker_thread — dequeues ClipData objects and processes them safely. calls: pthread_mutex_lock, pthread_cond_wait, GetEnv, CallIntMethod, CallObjectMethod, GetStringUTFChars, ReleaseStringUTFChars, log_text, DeleteGlobalRef.
static void *worker_thread(void *arg) {
    JNIEnv *env = NULL;
    extern JavaVM *g_vm;
    JavaVMAttachArgs args;
    args.version = JNI_VERSION_1_6;
    args.name = "ClipWorker";
    args.group = NULL;

    if ((*g_vm)->AttachCurrentThread(g_vm, &env, &args) != JNI_OK) {
        log_error("[worker] AttachCurrentThread failed\n");
        return NULL;
    }

    // Set context class loader so ClipData methods are visible on this thread.
    if (g_system_loader) {
        jclass threadCls = (*env)->FindClass(env, "java/lang/Thread");
        if (threadCls) {
            jmethodID curThreadMid = (*env)->GetStaticMethodID(env, threadCls, "currentThread", "()Ljava/lang/Thread;");
            jmethodID setLoaderMid = (*env)->GetMethodID(env, threadCls, "setContextClassLoader", "(Ljava/lang/ClassLoader;)V");
            if (curThreadMid && setLoaderMid) {
                jobject curThread = (*env)->CallStaticObjectMethod(env, threadCls, curThreadMid);
                if (curThread) {
                    (*env)->CallVoidMethod(env, curThread, setLoaderMid, g_system_loader);
                    (*env)->DeleteLocalRef(env, curThread);
                }
            }
            (*env)->DeleteLocalRef(env, threadCls);
        }
    }
    log_error("[worker] attached & context loader set\n");

    while (1) {
        pthread_mutex_lock(&g_queue_mutex);
        if (g_queue_head == g_queue_tail) {
            pthread_mutex_unlock(&g_queue_mutex);
            usleep(100000);
            continue;
        }
        jobject clip = g_queue[g_queue_head];
        g_queue_head = (g_queue_head + 1) % 64;
        pthread_mutex_unlock(&g_queue_mutex);

        log_error("[worker] dequeued clip=%p\n", clip);
        if (!clip) continue;
        {
            jclass rtCls = (*env)->GetObjectClass(env, clip);
            jclass classCls = (*env)->FindClass(env, "java/lang/Class");
            if (rtCls && classCls) {
                jmethodID getName = (*env)->GetMethodID(env, classCls, "getName", "()Ljava/lang/String;");
                if (getName) {
                    jstring ns = (jstring)(*env)->CallObjectMethod(env, rtCls, getName);
                    if (ns && !(*env)->ExceptionCheck(env)) {
                        const char *nc = (*env)->GetStringUTFChars(env, ns, NULL);
                        log_error("[worker] clip class=%s\n", nc ? nc : "(null)");
                        if (nc) (*env)->ReleaseStringUTFChars(env, ns, nc);
                        (*env)->DeleteLocalRef(env, ns);
                    } else {
                        (*env)->ExceptionClear(env);
                        log_error("[worker] clip class=?(exception)\n");
                    }
                }
                (*env)->DeleteLocalRef(env, classCls);
            }
            if (rtCls) (*env)->DeleteLocalRef(env, rtCls);
        }

        // Resolve method IDs from global class refs (safe across class loaders).
        jmethodID getItemCount = (*env)->GetMethodID(env, g_clipDataClass, "getItemCount", "()I");
        jmethodID getItemAt    = (*env)->GetMethodID(env, g_clipDataClass, "getItemAt", "(I)Landroid/content/ClipData$Item;");
        jmethodID getText      = (*env)->GetMethodID(env, g_clipItemClass, "getText", "()Ljava/lang/CharSequence;");

        // Resolve toString on the actual runtime class of the CharSequence (safe).
        jclass charSeqCls = (*env)->FindClass(env, "java/lang/CharSequence");
        jmethodID toStringMid = (*env)->GetMethodID(env, charSeqCls, "toString", "()Ljava/lang/String;");
        if (charSeqCls) (*env)->DeleteLocalRef(env, charSeqCls);

        log_error("[w] mids=%p,%p,%p,%p\n", getItemCount, getItemAt, getText, toStringMid);
        if (!getItemCount || !getItemAt || !getText || !toStringMid) {
            log_error("[worker] method ID lookup failed\n");
            (*env)->ExceptionClear(env);
            (*env)->DeleteGlobalRef(env, clip);
            continue;
        }

        (*env)->ExceptionClear(env);
        jint count = (*env)->CallIntMethod(env, clip, getItemCount);
        if ((*env)->ExceptionCheck(env)) {
            jthrowable e = (*env)->ExceptionOccurred(env);
            (*env)->ExceptionClear(env);
            if (e) {
                jclass ec = (*env)->GetObjectClass(env, e);
                jmethodID gm = (*env)->GetMethodID(env, ec, "getMessage", "()Ljava/lang/String;");
                jstring es = gm ? (jstring)(*env)->CallObjectMethod(env, e, gm) : NULL;
                const char *ms = es ? (*env)->GetStringUTFChars(env, es, NULL) : NULL;
                log_error("[worker] getItemCount threw: %s\n", ms ? ms : "(no msg)");
            }
            (*env)->DeleteGlobalRef(env, clip);
            continue;
        }
        log_error("[worker] count=%d\n", (int)count);
        if (!(*env)->ExceptionCheck(env)) {
            for (jint i = 0; i < count; i++) {
                jobject item = (*env)->CallObjectMethod(env, clip, getItemAt, i);
                if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); continue; }
                if (!item) continue;

                jobject cs = (*env)->CallObjectMethod(env, item, getText);
                if ((*env)->ExceptionCheck(env)) { log_error("[worker] getText threw\n"); (*env)->ExceptionClear(env); }
                if (!(*env)->ExceptionCheck(env) && cs) {
                    jstring str = (jstring)(*env)->CallObjectMethod(env, cs, toStringMid);
                    if (!(*env)->ExceptionCheck(env) && str) {
                        const char *text = (*env)->GetStringUTFChars(env, str, NULL);
                        log_error("[worker] text=%p\n", text);
                        if (text) {
                            broadcast_to_clients(text);
                            (*env)->ReleaseStringUTFChars(env, str, text);
                        }
                    } else {
                        (*env)->ExceptionClear(env);
                    }
                    if (str) (*env)->DeleteLocalRef(env, str);
                    (*env)->DeleteLocalRef(env, cs);
                } else {
                    (*env)->ExceptionClear(env);
                }
                (*env)->DeleteLocalRef(env, item);
            }
        } else {
            (*env)->ExceptionClear(env);
        }
        (*env)->DeleteGlobalRef(env, clip);
    }
    (*g_vm)->DetachCurrentThread(g_vm);
    return NULL;
}

// function:hook_setPrimaryClip — calls original via un-hook+JNI, then queues clip for worker. calls: GetEnv, CallVoidMethod, NewGlobalRef, pthread_mutex_lock, pthread_cond_signal.
static void hook_setPrimaryClip(void *am, void *this_obj, void *clip, void *pkg, int userId) {
    JNIEnv *env = NULL;
    jobject globalClip = NULL;
    (void)am;

    extern JavaVM *g_vm;
    if (g_in_hook) return;
    log_error("[hook] fired\n");
    if (!g_vm) return;
    if ((*g_vm)->GetEnv(g_vm, (void**)&env, JNI_VERSION_1_6) != JNI_OK) return;

    // Cache ClipboardImpl global ref (first fire) so FIFO thread can call original.
    if (!g_clipboard_impl_ref && this_obj) {
        void *cslot = this_obj;
        g_clipboard_impl_ref = (*env)->NewGlobalRef(env, (jobject)&cslot);
    }
    // Cache outer ClipboardService ref + setPrimaryClipInternalLocked mid (once).
    if (g_clipboard_impl_ref && !g_outer_service_ref) {
        jclass implCls = (*env)->GetObjectClass(env, g_clipboard_impl_ref);
        if (!implCls) {
            log_error("[hook] implCls null\n");
        } else {
            jfieldID outerFid = (*env)->GetFieldID(env, implCls, "this$0", "Lcom/android/server/clipboard/ClipboardService;");
            if (!outerFid) {
                (*env)->ExceptionClear(env);
                log_error("[hook] this$0 fid FAILED\n");
            } else {
                jobject outer = (*env)->GetObjectField(env, g_clipboard_impl_ref, outerFid);
                if (!outer) {
                    log_error("[hook] outer null\n");
                } else {
                    g_outer_service_ref = (*env)->NewGlobalRef(env, outer);
                    jclass outerCls = (*env)->GetObjectClass(env, outer);
                    if (outerCls) {
                        g_spcil_mid = (*env)->GetMethodID(env, outerCls, "setPrimaryClipInternalLocked",
                                                           "(Landroid/content/ClipData;ILjava/lang/String;)V");
                        if (!g_spcil_mid) { (*env)->ExceptionClear(env); log_error("[hook] spcil mid FAILED\n"); }
                        else log_error("[hook] spcil mid OK\n");
                        (*env)->DeleteLocalRef(env, outerCls);
                    }
                    (*env)->DeleteLocalRef(env, outer);
                }
            }
            (*env)->DeleteLocalRef(env, implCls);
        }
    }

    // Call original via un-hook + JNI + re-hook (JNI sets internal ART state).
    if (g_entry_slot && g_orig_entry && g_hook_entry && g_orig_mid) {
        jobject this_slot = this_obj;
        jobject clip_slot = clip;
        jobject pkg_slot  = pkg;
        g_in_hook = 1;
        __atomic_store_n((unsigned long*)g_entry_slot, g_orig_entry, __ATOMIC_RELEASE);
        (*env)->CallVoidMethod(env, (jobject)&this_slot, g_orig_mid,
                               (jobject)&clip_slot, (jobject)&pkg_slot, userId);
        if ((*env)->ExceptionCheck(env)) {
            log_error("[hook] orig threw\n");
            (*env)->ExceptionClear(env);
        }
        __atomic_store_n((unsigned long*)g_entry_slot, g_hook_entry, __ATOMIC_RELEASE);
        g_in_hook = 0;
    }
    log_error("[hook] after orig\n");

    if (!clip) return;

    // Wrap raw mirror ptr in an indirect-ref slot so JNI decodes it correctly.
    {
        void *slot = clip;
        globalClip = (*env)->NewGlobalRef(env, (jobject)&slot);
    }
    if (!globalClip) return;
    pthread_mutex_lock(&g_queue_mutex);
    {
        int next = (g_queue_tail + 1) % 64;
        if (next != g_queue_head) {
            g_queue[g_queue_tail] = globalClip;
            g_queue_tail = next;
            pthread_cond_signal(&g_queue_cond);
        } else {
            (*env)->DeleteGlobalRef(env, globalClip);
        }
    }
    pthread_mutex_unlock(&g_queue_mutex);
}
// function:DropClient — remove fd from client list under lock, then close it. calls: pthread_mutex_lock, close.
static void DropClient(int fd) {
    int i;
    pthread_mutex_lock(&g_client_mutex);
    for (i = 0; i < g_client_count; i++) {
        if (g_client_fds[i] == fd) {
            g_client_fds[i] = g_client_fds[--g_client_count];
            break;
        }
    }
    close(fd);
    pthread_mutex_unlock(&g_client_mutex);
}

// function:ReadAll — reads exactly len bytes from fd, 0 if the socket dies; calls: read.
static int ReadAll(int fd, void *dst, size_t len) {
    char *p = (char*)dst;
    while (len > 0) {
        ssize_t n = read(fd, p, len);
        if (n <= 0) return 0;
        p += n;
        len -= (size_t)n;
    }
    return 1;
}

// function:client_reader_thread — reads [size][text] packets and injects each as one copy; calls: ReadAll, NewStringUTF, DropClient.
static void *client_reader_thread(void *arg) {
    int fd = (int)(long)arg;
    JNIEnv *env = NULL;
    JavaVMAttachArgs args;
    extern JavaVM *g_vm;
    args.version = JNI_VERSION_1_6;
    args.name = "ClipClient";
    args.group = NULL;
    if ((*g_vm)->AttachCurrentThread(g_vm, &env, &args) != JNI_OK) {
        log_error("[client] attach failed\n");
        DropClient(fd);
        return NULL;
    }
    while (1) {
        uint32_t len = 0;
        char *line;
        if (!ReadAll(fd, &len, sizeof(len))) break;
        if (len == 0 || len > 256 * 1024) { log_error("[client] bad size %u\n", len); break; }
        line = (char*)malloc((size_t)len + 1);
        if (!line) break;
        if (!ReadAll(fd, line, len)) { free(line); break; }
        line[len] = '\0';
        {
        jstring text = (*env)->NewStringUTF(env, line);
        jobject clip = NULL;
        if (text && g_clipDataClass && g_newPlainText_mid) {
            clip = (*env)->CallStaticObjectMethod(env, g_clipDataClass, g_newPlainText_mid, NULL, text);
            if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); clip = NULL; }
        }
        if (clip && g_spcil_mid && g_outer_service_ref) {
            jstring pkgStr = (*env)->NewStringUTF(env, "android");
            (*env)->CallVoidMethod(env, g_outer_service_ref, g_spcil_mid, clip, (jint)1000, pkgStr);
            if (pkgStr) (*env)->DeleteLocalRef(env, pkgStr);
            if ((*env)->ExceptionCheck(env)) {
                jthrowable e = (*env)->ExceptionOccurred(env);
                (*env)->ExceptionClear(env);
                if (e) {
                    jclass ec = (*env)->GetObjectClass(env, e);
                    jmethodID gm = (*env)->GetMethodID(env, ec, "getMessage", "()Ljava/lang/String;");
                    jstring ms = gm ? (jstring)(*env)->CallObjectMethod(env, e, gm) : NULL;
                    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
                    const char *mc = ms ? (*env)->GetStringUTFChars(env, ms, NULL) : NULL;
                    log_error("[client] spcil threw: %s\n", mc ? mc : "(no msg)");
                    if (mc) (*env)->ReleaseStringUTFChars(env, ms, mc);
                    if (ms) (*env)->DeleteLocalRef(env, ms);
                    if (ec) (*env)->DeleteLocalRef(env, ec);
                    (*env)->DeleteLocalRef(env, e);
                }
            } else {
                log_error("[client] injected: %.400s\n", line);
            }
        } else {
            log_error("[client] not ready (copy something first)\n");
        }
        if (text) (*env)->DeleteLocalRef(env, text);
        if (clip) (*env)->DeleteLocalRef(env, clip);
        }
        free(line);
    }
    DropClient(fd);
    (*g_vm)->DetachCurrentThread(g_vm);
    return NULL;
}

// function:socket_server_thread — creates UNIX socket at SYSSOC_PATH, accepts clients, spawns reader per client. calls: unlink, socket, bind, listen, accept, pthread_create, close, pthread_mutex_lock.
static void *socket_server_thread(void *arg) {
    int sfd;
    struct sockaddr_un addr;
    (void)arg;
    unlink(SYSSOC_PATH);
    sfd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sfd < 0) { log_error("[sock] socket() failed: %s\n", strerror(errno)); return NULL; }
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SYSSOC_PATH, sizeof(addr.sun_path) - 1);
    if (bind(sfd, (struct sockaddr*)&addr, sizeof(addr)) != 0) {
        log_error("[sock] bind() failed: %s\n", strerror(errno));
        close(sfd);
        return NULL;
    }
    if (listen(sfd, MAX_CLIENTS) != 0) {
        log_error("[sock] listen() failed: %s\n", strerror(errno));
        close(sfd);
        return NULL;
    }
    log_error("[sock] listening on %s\n", SYSSOC_PATH);
    while (1) {
        int cfd = accept(sfd, NULL, NULL);
        if (cfd < 0) { usleep(100000); continue; }
        pthread_mutex_lock(&g_client_mutex);
        if (g_client_count >= MAX_CLIENTS) {
            pthread_mutex_unlock(&g_client_mutex);
            log_error("[sock] max clients reached, rejecting\n");
            close(cfd);
            continue;
        }
        g_client_fds[g_client_count++] = cfd;
        pthread_mutex_unlock(&g_client_mutex);
        pthread_t tid;
        if (pthread_create(&tid, NULL, client_reader_thread, (void*)(long)cfd) != 0) {
            log_error("[sock] pthread_create client failed\n");
            DropClient(cfd);
        } else {
            pthread_detach(tid);
        }
    }
    return NULL;
}

// Global JavaVM pointer, set during on_load.
JavaVM *g_vm = NULL;

// function:on_load — constructor: gets JNIEnv, loads ClipboardImpl via system context loader, installs hook. calls: dlsym, JNI_GetCreatedJavaVMs, GetEnv, FindClass, try_install.
__attribute__((constructor))
static void on_load(void) {
    JNI_GetCreatedJavaVMs_t get_vms;
    jsize n = 0;
    JNIEnv *env = NULL;
    jclass cls;

    ensure_log_dir();

    get_vms = (JNI_GetCreatedJavaVMs_t)dlsym(RTLD_DEFAULT, "JNI_GetCreatedJavaVMs");
    if (!get_vms) { log_error("[cliphook] dlsym JNI_GetCreatedJavaVMs failed\n"); return; }
    if (get_vms(&g_vm, 1, &n) != 0 || n == 0 || !g_vm) {
        log_error("[cliphook] no JavaVM\n");
        return;
    }
    // 使用 GetEnv 安全地获取 JNIEnv，如果当前线程已附加则直接返回，避免非法的 Detach。
    if ((*g_vm)->GetEnv(g_vm, (void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        log_error("[cliphook] GetEnv failed in on_load\n");
        return;
    }

    // Use ActivityThread's system context class loader to load services.jar classes.
    {
        jclass atCls = (*env)->FindClass(env, "android/app/ActivityThread");
        jmethodID curAT, getSysCtx;
        jobject at, sysCtx, loader;
        jclass ctxCls, loaderCls;
        jmethodID getLoader, loadClass;
        jstring className;
        if (!atCls) { (*env)->ExceptionClear(env); log_error("[cliphook] ActivityThread not found\n"); return; }
        curAT = (*env)->GetStaticMethodID(env, atCls, "currentActivityThread", "()Landroid/app/ActivityThread;");
        if (!curAT) { (*env)->ExceptionClear(env); log_error("[cliphook] currentActivityThread not found\n"); (*env)->DeleteLocalRef(env, atCls); return; }
        at = (*env)->CallStaticObjectMethod(env, atCls, curAT);
        getSysCtx = (*env)->GetMethodID(env, atCls, "getSystemContext", "()Landroid/app/ContextImpl;");
        if (!getSysCtx) { (*env)->ExceptionClear(env); log_error("[cliphook] getSystemContext not found\n"); (*env)->DeleteLocalRef(env, atCls); return; }
        sysCtx = (*env)->CallObjectMethod(env, at, getSysCtx);
        ctxCls = (*env)->GetObjectClass(env, sysCtx);
        getLoader = (*env)->GetMethodID(env, ctxCls, "getClassLoader", "()Ljava/lang/ClassLoader;");
        if (!getLoader) { (*env)->ExceptionClear(env); log_error("[cliphook] getClassLoader not found\n"); (*env)->DeleteLocalRef(env, atCls); (*env)->DeleteLocalRef(env, ctxCls); return; }
        loader = (*env)->CallObjectMethod(env, sysCtx, getLoader);
        if (loader) {
            g_system_loader = (*env)->NewGlobalRef(env, loader);
        }
        loaderCls = (*env)->GetObjectClass(env, loader);
        loadClass = (*env)->GetMethodID(env, loaderCls, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
        if (!loadClass) { (*env)->ExceptionClear(env); log_error("[cliphook] loadClass not found\n"); (*env)->DeleteLocalRef(env, atCls); (*env)->DeleteLocalRef(env, ctxCls); (*env)->DeleteLocalRef(env, loaderCls); return; }
        className = (*env)->NewStringUTF(env, "com.android.server.clipboard.ClipboardService$ClipboardImpl");
        cls = (jclass)(*env)->CallObjectMethod(env, loader, loadClass, className);
        if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); cls = NULL; }
        (*env)->DeleteLocalRef(env, className);
        (*env)->DeleteLocalRef(env, loaderCls);
        (*env)->DeleteLocalRef(env, loader);
        (*env)->DeleteLocalRef(env, ctxCls);
        (*env)->DeleteLocalRef(env, sysCtx);
        (*env)->DeleteLocalRef(env, at);
        (*env)->DeleteLocalRef(env, atCls);
    }
    if (!cls) {
        log_error("[cliphook] ClipboardImpl class not found after classloader\n");
        return;
    }

    // Cache global jclass refs for ClipData and ClipData$Item.
    {
        jclass localClipData = (*env)->FindClass(env, "android/content/ClipData");
        jclass localClipItem = (*env)->FindClass(env, "android/content/ClipData$Item");
        if (localClipData && localClipItem) {
            g_clipDataClass = (jclass)(*env)->NewGlobalRef(env, localClipData);
            g_clipItemClass = (jclass)(*env)->NewGlobalRef(env, localClipItem);
        }
        if (localClipData) (*env)->DeleteLocalRef(env, localClipData);
        if (localClipItem) (*env)->DeleteLocalRef(env, localClipItem);
        if (!g_clipDataClass || !g_clipItemClass) {
            (*env)->ExceptionClear(env);
            log_error("[cliphook] failed to cache ClipData global jclass\n");
            return;
        }
    }

    // Cache ClipData.newPlainText static method ID for FIFO path.
    g_newPlainText_mid = (*env)->GetStaticMethodID(env, g_clipDataClass, "newPlainText",
                                                    "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Landroid/content/ClipData;");
    if (!g_newPlainText_mid) {
        (*env)->ExceptionClear(env);
        log_error("[cliphook] newPlainText mid lookup FAILED\n");
    }


    // Start the UNIX socket server thread.
    pthread_t sock_tid;
    if (pthread_create(&sock_tid, NULL, socket_server_thread, NULL) != 0) {
        log_error("[cliphook] socket pthread_create failed\n");
    }

    // Start the worker thread before installing the hook.
    pthread_t worker;
    if (pthread_create(&worker, NULL, worker_thread, NULL) != 0) {
        log_error("[cliphook] pthread_create failed\n");
        return;
    }

    if (try_install(env, cls, "setPrimaryClip",
                    "(Landroid/content/ClipData;Ljava/lang/String;I)V",
                    (void*)hook_setPrimaryClip, "setPrimaryClip",
                    NULL) == 0) {
        log_error("[cliphook] setPrimaryClip hook installed OK\n");
    } else {
        log_error("[cliphook] setPrimaryClip hook FAILED\n");
    }

    (*env)->DeleteLocalRef(env, cls);
}