// FocusTrackerSocket.cc — JNI client for /data/admin/Focus/command.
// Connects to the external FocusTracker daemon's socket, retries every
// 3s on connect failure or disconnect, reads newline-framed pkg names,
// and calls FocusTracker.onFocusReceived(pkg) in Kotlin per line.
// Loaded via System.loadLibrary("FocusTracker") from FocusTracker.kt.

#include <jni.h>
#include <cstring>
#include <string>
#include <atomic>
#include <thread>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <android/log.h>

#define TAG "FocusTrackerSocket"
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

static const char* SOCK_PATH = "/data/admin/Focus/command";

// g_running — loop keeps going while true, cleared by nativeStop. 🏃
static std::atomic<bool> g_running{false};

// g_sockFd — current live client fd, -1 when down. 🔌
static std::atomic<int> g_sockFd{-1};

// g_jvm / g_ftClass — cached at JNI_OnLoad so worker can call Kotlin. 🧠
static JavaVM* g_jvm   = nullptr;
static jclass  g_ftClass = nullptr;

// function:attachEnv — attach current thread to JVM, true if we attached. calls: AttachCurrentThread.
static JNIEnv* attachEnv(bool* didAttach) {
    JNIEnv* env = nullptr;
    if (g_jvm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_EDETACHED) {
        g_jvm->AttachCurrentThread(&env, nullptr);
        *didAttach = true;
    } else {
        *didAttach = false;
    }
    return env;
}

// function:notifyKotlin — calls FocusTracker.onFocusReceived(pkg) on the cached class. calls: AttachCurrentThread, CallStaticVoidMethod.
static void notifyKotlin(const std::string& pkg) {
    if (!g_jvm || !g_ftClass) return;
    bool didAttach = false;
    JNIEnv* env = attachEnv(&didAttach);
    if (!env) return;
    jmethodID mid = env->GetStaticMethodID(g_ftClass, "onFocusReceived", "(Ljava/lang/String;)V");
    if (mid) {
        jstring jpkg = env->NewStringUTF(pkg.c_str());
        env->CallStaticVoidMethod(g_ftClass, mid, jpkg);
        env->DeleteLocalRef(jpkg);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (didAttach) g_jvm->DetachCurrentThread();
}

// function:tryConnect — one connect attempt to SOCK_PATH. returns fd or -1. calls: socket, connect, close.
static int tryConnect() {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

// function:readerLoop — connect, read newline-framed lines, forward to Kotlin, retry every 3s on any failure. calls: tryConnect, recv, notifyKotlin, close.
static void readerLoop() {
    while (g_running.load()) {
        int fd = tryConnect();
        if (fd < 0) {
            std::this_thread::sleep_for(std::chrono::seconds(3));
            continue;
        }
        g_sockFd.store(fd);
        LOGD("connected to %s", SOCK_PATH);

        std::string buffer;
        char buf[512];
        while (g_running.load()) {
            ssize_t n = recv(fd, buf, sizeof(buf), 0);
            if (n <= 0) break;
            buffer.append(buf, (size_t)n);
            size_t pos;
            while ((pos = buffer.find('\n')) != std::string::npos) {
                std::string line = buffer.substr(0, pos);
                buffer.erase(0, pos + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (!line.empty()) notifyKotlin(line);
            }
        }

        LOGD("disconnected from %s, retrying in 3s", SOCK_PATH);
        g_sockFd.store(-1);
        close(fd);
        if (g_running.load()) std::this_thread::sleep_for(std::chrono::seconds(3));
    }
}

extern "C" {

// function:JNI_OnLoad — caches JavaVM + FocusTracker class, returns JNI version. calls: FindClass, NewGlobalRef.
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    g_jvm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK) {
        jclass local = env->FindClass("device/admin/FocusTracker");
        if (local) {
            g_ftClass = (jclass)env->NewGlobalRef(local);
            env->DeleteLocalRef(local);
            LOGD("JNI_OnLoad: cached FocusTracker class");
        } else {
            LOGE("JNI_OnLoad: FocusTracker class not found");
            env->ExceptionClear();
        }
    }
    return JNI_VERSION_1_6;
}

// function:Java_device_admin_FocusTracker_nativeStart — spawns readerLoop thread once. calls: std::thread.
JNIEXPORT void JNICALL
Java_device_admin_FocusTracker_nativeStart(JNIEnv*, jclass) {
    if (g_running.exchange(true)) return; // already running
    std::thread(readerLoop).detach();
}

} // extern "C"