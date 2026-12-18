// alarmSocket.cc — JNI helper that owns the persistent connection to alarmd's
// command socket (/data/admin/alarm/command). On load, spawns a thread that
// polls for the socket every 3s; when found, connects and stays connected,
// reading lines and calling AlarmSocketBridge.onAlarmMessage(line) in Kotlin.
// On disconnect it goes back to polling every 3s. Kotlin sends commands via
// nativeSend(), which writes to the current socket fd.
#include <jni.h>
#include <string>
#include <cstring>
#include <thread>
#include <atomic>
#include <mutex>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <android/log.h>

#define TAG "AlarmSocket"
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

#define SOCK_PATH "/data/admin/alarm/command"

static JavaVM* g_jvm = nullptr;
static jclass  g_bridgeClass = nullptr;
static std::atomic<int> g_sockFd{-1};
static std::mutex g_sendMutex;

// function:attachEnv — attaches current thread to JVM. calls: AttachCurrentThread.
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

// function:notifyKotlin — calls AlarmSocketBridge.onAlarmMessage(line).
// calls: JNI CallStaticVoidMethod.
static void notifyKotlin(const std::string& line) {
    bool didAttach = false;
    JNIEnv* env = attachEnv(&didAttach);
    if (!env || !g_bridgeClass) return;
    jmethodID mid = env->GetStaticMethodID(
        g_bridgeClass, "onAlarmMessage", "(Ljava/lang/String;)V");
    if (mid) {
        jstring jmsg = env->NewStringUTF(line.c_str());
        env->CallStaticVoidMethod(g_bridgeClass, mid, jmsg);
        env->DeleteLocalRef(jmsg);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (didAttach) g_jvm->DetachCurrentThread();
}

// function:notifyConnected — calls AlarmSocketBridge.onAlarmConnected().
// calls: JNI CallStaticVoidMethod.
static void notifyConnected() {
    bool didAttach = false;
    JNIEnv* env = attachEnv(&didAttach);
    if (!env || !g_bridgeClass) return;
    jmethodID mid = env->GetStaticMethodID(
        g_bridgeClass, "onAlarmConnected", "()V");
    if (mid) env->CallStaticVoidMethod(g_bridgeClass, mid);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (didAttach) g_jvm->DetachCurrentThread();
}

// function:notifyDisconnected — calls AlarmSocketBridge.onAlarmDisconnected().
// calls: JNI CallStaticVoidMethod.
static void notifyDisconnected() {
    bool didAttach = false;
    JNIEnv* env = attachEnv(&didAttach);
    if (!env || !g_bridgeClass) return;
    jmethodID mid = env->GetStaticMethodID(
        g_bridgeClass, "onAlarmDisconnected", "()V");
    if (mid) env->CallStaticVoidMethod(g_bridgeClass, mid);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (didAttach) g_jvm->DetachCurrentThread();
}

// function:tryConnect — one connect attempt to alarmd's command socket.
// returns fd or -1. calls: socket, connect, close.
static int tryConnect() {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

// function:listenerLoop — polls for socket, connects, reads lines, reconnects.
// calls: tryConnect, recv, notifyKotlin.
static void listenerLoop() {
    while (true) {
        int fd = tryConnect();
        if (fd < 0) {
            std::this_thread::sleep_for(std::chrono::seconds(3));
            continue;
        }
        {
            std::lock_guard<std::mutex> l(g_sendMutex);
            g_sockFd.store(fd);
        }
        LOGD("connected to alarmd");
        notifyConnected();

        std::string buffer;
        char buf[512];
        while (true) {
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
        LOGD("alarmd disconnected, retrying in 3s");
        {
            std::lock_guard<std::mutex> l(g_sendMutex);
            g_sockFd.store(-1);
        }
        notifyDisconnected();
        close(fd);
        std::this_thread::sleep_for(std::chrono::seconds(3));
    }
}

extern "C" {

// function:Java_device_admin_AlarmSocketBridge_nativeStart — JNI entry. starts
// the persistent listener thread once. calls: std::thread.
JNIEXPORT void JNICALL
Java_device_admin_AlarmSocketBridge_nativeStart(JNIEnv* env, jobject /*thiz*/) {
    std::thread(listenerLoop).detach();
}

// function:Java_device_admin_AlarmSocketBridge_nativeSend — JNI entry. writes
// one line to the current alarmd socket. returns true on success.
// calls: send.
JNIEXPORT jboolean JNICALL
Java_device_admin_AlarmSocketBridge_nativeSend(JNIEnv* env, jobject /*thiz*/, jstring jmsg) {
    const char* cmsg = env->GetStringUTFChars(jmsg, nullptr);
    std::string msg(cmsg);
    env->ReleaseStringUTFChars(jmsg, cmsg);

    std::lock_guard<std::mutex> l(g_sendMutex);
    int fd = g_sockFd.load();
    if (fd < 0) return JNI_FALSE;
    std::string line = msg + "\n";
    ssize_t n = send(fd, line.c_str(), line.size(), MSG_NOSIGNAL);
    return n > 0 ? JNI_TRUE : JNI_FALSE;
}

// function:JNI_OnLoad — caches JavaVM + AlarmSocketBridge class.
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    g_jvm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK) {
        jclass local = env->FindClass("device/admin/AlarmSocketBridge");
        if (local) {
            g_bridgeClass = (jclass)env->NewGlobalRef(local);
            env->DeleteLocalRef(local);
            LOGD("JNI_OnLoad: cached AlarmSocketBridge");
        } else {
            LOGE("JNI_OnLoad: AlarmSocketBridge class not found");
            env->ExceptionClear();
        }
    }
    return JNI_VERSION_1_6;
}

} // extern "C"