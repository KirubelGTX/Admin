// TouchSocket.cc — persistent unix-socket client to TouchServer's command socket.
// ONE named io thread (TouchSockIO) does everything: connect (retry every 3s), then
// poll() on the socket to discard replies and spot peer death — no sleep/usleep loops.
// nativeSend writes one line non-blocking; on failure it closes the socket, wakes the
// io thread (eventfd) and the io thread reconnects + logs the state change to Activity.
// One mutex owns the socket fd. JNI_OnLoad starts the thread (returns JNI_ERR visibly if
// it cannot); JNI_OnUnload stops + joins it. Called from TouchEventBridge.kt / ProtocolManager.kt.
#include <jni.h>
#include <string>
#include <cstring>
#include <cstdint>
#include <atomic>
#include <mutex>
#include <pthread.h>
#include <poll.h>
#include <unistd.h>
#include <errno.h>
#include <sys/eventfd.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#define TOUCHSERVER_PATH "/data/admin/TouchServer/command"
#define RECONNECT_MS 3000
#define DRAIN_MAX_READS 64

// g_sock / g_sockGen — the one socket fd (-1 = none) + a counter bumped on every fd change; both guarded by g_sockMutex 🔒
static int g_sock = -1;
static uint64_t g_sockGen = 0;
static std::mutex g_sockMutex;

// g_wakeFd — eventfd the io thread polls on, written to by nativeSend (socket died) and JNI_OnUnload (stop) 🔔
static int g_wakeFd = -1;
static std::atomic<bool> g_running{false};

// g_thread / g_started — the io thread handle (joined in JNI_OnUnload) and a start-once guard 🧵
static pthread_t g_thread;
static std::atomic<bool> g_started{false};

// g_jvm / g_bridgeClass / g_onTouchLog — cached at JNI_OnLoad so the io thread can log to Activity 🧠
static JavaVM*   g_jvm = nullptr;
static jclass    g_bridgeClass = nullptr;
static jmethodID g_onTouchLog = nullptr;

// t_env — JNIEnv of the io thread (attached once for the thread's whole life); null on every other thread
static thread_local JNIEnv* t_env = nullptr;

// g_loggedConnected — last connection state we reported, prevents Activity spam 🔒
static bool g_loggedConnected = false;

// function:logToActivity — calls TouchEventBridge.onTouchLog(text) from the io thread; silent if not attached/cached. calls: JNI NewStringUTF, CallStaticVoidMethod.
static void logToActivity(const std::string& text) {
    JNIEnv* env = t_env;
    if (!env || !g_bridgeClass || !g_onTouchLog) return;
    jstring jtext = env->NewStringUTF(text.c_str());
    if (!jtext) { if (env->ExceptionCheck()) env->ExceptionClear(); return; }
    env->CallStaticVoidMethod(g_bridgeClass, g_onTouchLog, jtext);
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(jtext);
}

// function:logStateChange — logs to Activity ONLY on real connected<->disconnected transitions, never per retry. io thread only. calls: logToActivity.
static void logStateChange(bool connected) {
    if (g_loggedConnected == connected) return;
    g_loggedConnected = connected;
    if (connected) logToActivity("✅ connected");
    else           logToActivity("❌ disconnected, will retry");
}

// function:wakeIoThread — pokes the eventfd so the io thread leaves poll() now. calls: write.
static void wakeIoThread() {
    uint64_t one = 1;
    ssize_t r = write(g_wakeFd, &one, sizeof(one));
    (void)r;
}

// function:drainWakeFd — empties the eventfd counter so the next poll() blocks again. calls: read.
static void drainWakeFd() {
    uint64_t v;
    ssize_t r = read(g_wakeFd, &v, sizeof(v));
    (void)r;
}

// function:waitInterruptible — sleeps up to ms inside poll() on the wake fd only; returns early on wake/stop. calls: poll, drainWakeFd.
static void waitInterruptible(int ms) {
    struct pollfd p = { g_wakeFd, POLLIN, 0 };
    int r;
    do { r = poll(&p, 1, ms); } while (r < 0 && errno == EINTR);
    if (r > 0 && (p.revents & POLLIN)) drainWakeFd();
}

// function:closeSockLocked — closes the socket and marks it dead; CALLER MUST HOLD g_sockMutex. calls: close.
static void closeSockLocked() {
    if (g_sock >= 0) close(g_sock);
    g_sock = -1;
    g_sockGen++;
}

// function:tryConnect — one non-blocking connect attempt to TouchServer; stores the fd on success. calls: socket, connect, close.
static bool tryConnect() {
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, TOUCHSERVER_PATH, sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(fd);
        return false;
    }
    std::lock_guard<std::mutex> lock(g_sockMutex);
    g_sock = fd;
    g_sockGen++;
    return true;
}

// function:drainReplies — discards pending reply bytes (bounded per wake); closes + marks dead on peer shutdown or real error. calls: recv, closeSockLocked.
static void drainReplies(int fd, uint64_t gen) {
    std::lock_guard<std::mutex> lock(g_sockMutex);
    if (g_sock != fd || g_sockGen != gen) return;   // nativeSend already killed/replaced it
    char buf[512];
    for (int i = 0; i < DRAIN_MAX_READS; i++) {
        ssize_t n = recv(fd, buf, sizeof(buf), MSG_DONTWAIT);
        if (n > 0) continue;
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
        closeSockLocked();                           // n == 0 (peer closed) or real error
        return;
    }
}

// function:ioThreadMain — the only worker: connect when no socket (retry every 3s), else poll socket + wake fd, drain replies, log state changes. calls: tryConnect, waitInterruptible, poll, drainReplies, logStateChange.
static void* ioThreadMain(void*) {
    prctl(PR_SET_NAME, "TouchSockIO");
    JavaVMAttachArgs args;
    args.version = JNI_VERSION_1_6;
    args.name = const_cast<char*>("TouchSockIO");
    args.group = nullptr;
    if (g_jvm && g_jvm->AttachCurrentThread(&t_env, &args) != JNI_OK) t_env = nullptr;

    while (g_running.load()) {
        int fd;
        uint64_t gen;
        {
            std::lock_guard<std::mutex> lock(g_sockMutex);
            fd = g_sock;
            gen = g_sockGen;
        }

        if (fd < 0) {                                // not connected: try now, else wait 3s
            bool ok = tryConnect();
            logStateChange(ok);
            if (!ok) waitInterruptible(RECONNECT_MS);
            continue;
        }

        struct pollfd p[2] = { { g_wakeFd, POLLIN, 0 }, { fd, POLLIN, 0 } };
        int r = poll(p, 2, -1);
        if (r < 0) {
            if (errno == EINTR) continue;
            waitInterruptible(RECONNECT_MS);         // unexpected poll error: back off, never spin
            continue;
        }
        if (p[0].revents & POLLIN) drainWakeFd();
        if (p[1].revents) drainReplies(fd, gen);

        bool connected;
        { std::lock_guard<std::mutex> lock(g_sockMutex); connected = (g_sock >= 0); }
        logStateChange(connected);                   // outside the mutex; also reports nativeSend kills
    }

    if (g_jvm && t_env) g_jvm->DetachCurrentThread();
    t_env = nullptr;
    return nullptr;
}

extern "C" {

// function:JNI_OnLoad — caches JavaVM + TouchEventBridge class/method FIRST, then creates the eventfd and starts the io thread; JNI_ERR (visible UnsatisfiedLinkError) if that fails. calls: FindClass, NewGlobalRef, GetStaticMethodID, eventfd, pthread_create.
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    g_jvm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK && env) {
        jclass local = env->FindClass("device/admin/TouchEventBridge");
        if (local) {
            g_bridgeClass = (jclass)env->NewGlobalRef(local);
            env->DeleteLocalRef(local);
            g_onTouchLog = env->GetStaticMethodID(g_bridgeClass, "onTouchLog", "(Ljava/lang/String;)V");
            if (!g_onTouchLog && env->ExceptionCheck()) env->ExceptionClear();
        } else {
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
    }

    if (g_started.exchange(true)) return JNI_VERSION_1_6;   // already running, never start twice

    g_wakeFd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (g_wakeFd < 0) { g_started.store(false); return JNI_ERR; }

    g_running.store(true);
    if (pthread_create(&g_thread, nullptr, ioThreadMain, nullptr) != 0) {
        g_running.store(false);
        close(g_wakeFd);
        g_wakeFd = -1;
        g_started.store(false);
        return JNI_ERR;
    }
    return JNI_VERSION_1_6;
}

// function:JNI_OnUnload — stops the io thread cleanly so no lib code outlives unmapping, then frees fds + class ref. calls: wakeIoThread, pthread_join, closeSockLocked, DeleteGlobalRef.
JNIEXPORT void JNICALL JNI_OnUnload(JavaVM* vm, void* reserved) {
    if (!g_started.load()) return;
    g_running.store(false);
    wakeIoThread();
    pthread_join(g_thread, nullptr);
    {
        std::lock_guard<std::mutex> lock(g_sockMutex);
        if (g_sock >= 0) shutdown(g_sock, SHUT_RDWR);
        closeSockLocked();
    }
    if (g_wakeFd >= 0) { close(g_wakeFd); g_wakeFd = -1; }
    JNIEnv* env = nullptr;
    if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK && env && g_bridgeClass) {
        env->DeleteGlobalRef(g_bridgeClass);
    }
    g_bridgeClass = nullptr;
    g_onTouchLog = nullptr;
    g_started.store(false);
}

// function:Java_device_admin_TouchEventBridge_nativeSend — sends one command line NON-BLOCKING; EAGAIN drops this command but keeps the connection; partial send or real error kills the connection and wakes the io thread to reconnect. returns true on full send. calls: send, closeSockLocked, wakeIoThread.
JNIEXPORT jboolean JNICALL
Java_device_admin_TouchEventBridge_nativeSend(JNIEnv* env, jobject /*thiz*/, jstring jcmd) {
    if (!jcmd) return JNI_FALSE;
    const char* cstr = env->GetStringUTFChars(jcmd, nullptr);
    if (!cstr) return JNI_FALSE;
    std::string line(cstr);
    line += '\n';
    env->ReleaseStringUTFChars(jcmd, cstr);

    bool ok = false;
    bool died = false;
    {
        std::lock_guard<std::mutex> lock(g_sockMutex);
        int fd = g_sock;
        if (fd < 0) return JNI_FALSE;
        ssize_t n;
        do {
            n = send(fd, line.c_str(), line.size(), MSG_NOSIGNAL | MSG_DONTWAIT);
        } while (n < 0 && errno == EINTR);
        if (n == (ssize_t)line.size()) {
            ok = true;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            ok = false;                              // buffer full — drop this command, keep connection
        } else {
            closeSockLocked();                       // partial send or real error — unknown state, kill it
            died = true;
        }
    }
    if (died) wakeIoThread();                        // io thread logs the state change + reconnects
    return ok ? JNI_TRUE : JNI_FALSE;
}

} // extern "C"