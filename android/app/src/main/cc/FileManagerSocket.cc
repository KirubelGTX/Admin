// FileManagerSocket.cc — native JNI module owning the raw unix domain socket
// connection to FileManager.cc (command only, no message socket). Kotlin's
// FileManagerBridge.kt calls into this file to send a path request and
// receive the listing back. One request at a time, no request IDs. 🧠
#include <jni.h>
#include <string>
#include <cstring>
#include <thread>
#include <atomic>
#include <mutex>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <android/log.h>

#define TAG "FileManagerSocket"
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

static const char* COMMAND_PATH = "/data/admin/FileManager/command";

// fd:g_fileManagerFd — the live socket file descriptor, -1 when not connected 🔌
static std::atomic<int> g_fileManagerFd{-1};
static std::mutex g_connectMutex;

// jvm:g_jvm — cached JavaVM so background thread can attach and call back into Kotlin 🧠
static JavaVM* g_jvm = nullptr;

// class:g_bridgeClass — cached global reference to FileManagerBridge class, resolved once in
// JNI_OnLoad instead of every notifyKotlin call, since FindClass fails from background threads 🎯
static jclass g_bridgeClass = nullptr;

// function:attachEnv — attaches the current native thread to the JVM so it can
// call Kotlin static methods. calls: JavaVM->AttachCurrentThread.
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

// function:notifyKotlin — calls FileManagerBridge.onListingReceived(text) back
// in Kotlin with the received listing. calls: JNIEnv->CallStaticVoidMethod.
static void notifyKotlin(const std::string& text) {
    bool didAttach = false;
    JNIEnv* env = attachEnv(&didAttach);
    if (env == nullptr) { LOGE("notifyKotlin: no JNIEnv"); return; }

    if (g_bridgeClass == nullptr) {
        LOGE("notifyKotlin: cached FileManagerBridge class is null, skipping callback");
        if (didAttach) g_jvm->DetachCurrentThread();
        return;
    }
    jmethodID mid = env->GetStaticMethodID(g_bridgeClass, "onListingReceived", "(Ljava/lang/String;)V");
    if (env->ExceptionCheck()) {
        LOGE("notifyKotlin: exception during GetStaticMethodID:");
        env->ExceptionDescribe();
        env->ExceptionClear();
        if (didAttach) g_jvm->DetachCurrentThread();
        return;
    }
    if (mid != nullptr) {
        jstring jtext = env->NewStringUTF(text.c_str());
        env->CallStaticVoidMethod(g_bridgeClass, mid, jtext);
        if (env->ExceptionCheck()) {
            LOGE("notifyKotlin: exception during CallStaticVoidMethod:");
            env->ExceptionDescribe();
            env->ExceptionClear();
        }
        env->DeleteLocalRef(jtext);
    }
    if (didAttach) g_jvm->DetachCurrentThread();
}

// function:logToActivity — calls FileManagerBridge.onFileManagerLog(text) so retry/
// reconnect/disconnect lines land on the Activity page. calls: attachEnv, JNI CallStaticVoidMethod.
static void logToActivity(const std::string& text) {
    bool didAttach = false;
    JNIEnv* env = attachEnv(&didAttach);
    if (env == nullptr) return;
    if (g_bridgeClass == nullptr) {
        if (didAttach) g_jvm->DetachCurrentThread();
        return;
    }
    jmethodID mid = env->GetStaticMethodID(g_bridgeClass, "onFileManagerLog", "(Ljava/lang/String;)V");
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        if (didAttach) g_jvm->DetachCurrentThread();
        return;
    }
    if (mid != nullptr) {
        jstring jtext = env->NewStringUTF(text.c_str());
        env->CallStaticVoidMethod(g_bridgeClass, mid, jtext);
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(jtext);
    }
    if (didAttach) g_jvm->DetachCurrentThread();
}

// function:connectOne — opens a raw AF_UNIX socket and connects to the given
// filesystem path. returns the fd, or -1 on failure. calls: socket, connect.
static int connectOne(const char* path) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) { LOGE("connectOne: socket() failed for %s", path); return -1; }

    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);

    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) != 0) {
        LOGE("connectOne: connect() failed for %s", path);
        close(fd);
        return -1;
    }
    return fd;
}

// function:writeRaw — writes the payload bytes straight through to the fd,
// no length header, no changes. calls: write.
static bool writeRaw(int fd, const char* data, size_t len) {
    if (fd < 0) return false;
    size_t total = 0;
    while (total < len) {
        ssize_t w = write(fd, data + total, len - total);
        if (w <= 0) return false;
        total += (size_t)w;
    }
    return true;
}

// function:receiveLoop — background thread. does ONE read() per loop of
// whatever bytes are available right now, and hands them straight to Kotlin.
// calls: read, notifyKotlin.
static void receiveLoop(int fd) {
    char buf[65536];
    while (true) {
        ssize_t n = read(fd, buf, sizeof(buf));
        if (n <= 0) {
            LOGD("receive loop: connection closed (n=%zd)", n);
            break;
        }
        std::string data(buf, (size_t)n);
        LOGD("received %zd raw bytes", n);
        notifyKotlin(data);
    }
    int expected = fd;
    if (g_fileManagerFd.compare_exchange_strong(expected, -1)) {
        close(fd);
    }
    logToActivity("❌ disconnected from FileManager daemon, supervisor will reconnect");
}

// function:supervisorLoop — persistent background thread. keeps FileManager connection
// alive forever: watchdog when fd live, retries connect every 3s when fd dead. every
// retry logged to Activity page. calls: connectOne, receiveLoop, logToActivity, sleep.
static void supervisorLoop() {
    while (true) {
        if (g_fileManagerFd.load() >= 0) {
            sleep(1);
            continue;
        }

        int fd = -1;
        {
            std::lock_guard<std::mutex> lock(g_connectMutex);
            if (g_fileManagerFd.load() >= 0) continue;
            fd = connectOne(COMMAND_PATH);
            if (fd >= 0) g_fileManagerFd.store(fd);
        }

        if (fd >= 0) {
            std::thread(receiveLoop, fd).detach();
            logToActivity("✅ connected");
        } else {
            logToActivity("❌ connect failed, retrying in 3s");
            sleep(3);
        }
    }
}

extern "C" {

// function:JNI_OnLoad — caches the JavaVM pointer and FileManagerBridge class
// so background thread can attach and call back later. calls: nothing.
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    g_jvm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK) {
        jclass localCls = env->FindClass("device/admin/FileManagerBridge");
        if (localCls != nullptr) {
            g_bridgeClass = (jclass)env->NewGlobalRef(localCls);
            env->DeleteLocalRef(localCls);
            LOGD("JNI_OnLoad: cached FileManagerBridge class successfully");
        } else {
            LOGE("JNI_OnLoad: failed to find FileManagerBridge class");
        }
    }
    static std::atomic<bool> supervisorStarted{false};
    if (!supervisorStarted.exchange(true)) {
        std::thread(supervisorLoop).detach();
    }
    return JNI_VERSION_1_6;
}

// function:Java_device_admin_FileManagerBridge_nativeConnect — connects to
// FileManager's command socket, starts a receive thread if connected.
// returns true if connected (or already connected). calls: connectOne, receiveLoop.
JNIEXPORT jboolean JNICALL
Java_device_admin_FileManagerBridge_nativeConnect(JNIEnv* env, jobject /*thiz*/) {
    return (g_fileManagerFd.load() >= 0) ? JNI_TRUE : JNI_FALSE;
}

// function:Java_device_admin_FileManagerBridge_nativeSendRequest — writes the
// path request on the live fd. reconnect is handled by supervisorLoop in background.
// calls: writeRaw.
JNIEXPORT jboolean JNICALL
Java_device_admin_FileManagerBridge_nativeSendRequest(JNIEnv* env, jobject /*thiz*/, jbyteArray data) {
    jsize len = env->GetArrayLength(data);
    jbyte* bytes = env->GetByteArrayElements(data, nullptr);

    int fd = g_fileManagerFd.load();
    bool ok = (fd >= 0) ? writeRaw(fd, (const char*)bytes, (size_t)len) : false;

    if (!ok) {
        logToActivity("❌ send failed (supervisor will reconnect)");
    }

    env->ReleaseByteArrayElements(data, bytes, JNI_ABORT);
    return ok ? JNI_TRUE : JNI_FALSE;
}

} // extern "C"