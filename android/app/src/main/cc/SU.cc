// SU.cc — JNI lib owning the /data/admin/su unix socket. AdminApplication
// starts it first, then fires Esclator. Esclator connects once and writes
// either "START" or "HOLD". On a match we forward the line to Kotlin via
// SUS.onSUResult() and shut the socket down. Any other line gets a
// "who are you" reply and that client is dropped, listener keeps waiting.
// One-shot for esclator, but tolerant of garbage clients. 🧠
#include <jni.h>
#include <cstring>
#include <string>
#include <thread>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <android/log.h>

#define TAG "SU"
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

static const char* SOCK_DIR  = "/data/admin";
static const char* SOCK_PATH = "/data/admin/su";

static JavaVM* g_jvm = nullptr;
static jclass  g_class = nullptr;

// function:attachEnv — attach current thread to JVM. calls: JavaVM->AttachCurrentThread.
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

// function:notifyKotlin — call SUS.onSUResult(result) with the received line. calls: JNI CallStaticVoidMethod.
static void notifyKotlin(const std::string& result) {
    bool didAttach = false;
    JNIEnv* env = attachEnv(&didAttach);
    if (!env || !g_class) return;
    jmethodID mid = env->GetStaticMethodID(g_class, "onSUResult", "(Ljava/lang/String;)V");
    if (mid) {
        jstring jmsg = env->NewStringUTF(result.c_str());
        env->CallStaticVoidMethod(g_class, mid, jmsg);
        env->DeleteLocalRef(jmsg);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (didAttach) g_jvm->DetachCurrentThread();
}

// function:createListenSocket — mkdir /data/admin, unlink stale, bind, chmod 777, listen. returns fd or -1. calls: mkdir, chmod, unlink, socket, bind, listen.
static int createListenSocket() {
    mkdir(SOCK_DIR, 0777);
    chmod(SOCK_DIR, 0777);
    unlink(SOCK_PATH);

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);

    if (bind(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) { close(fd); return -1; }
    chmod(SOCK_PATH, 0777);
    if (listen(fd, 8) < 0) { close(fd); return -1; }
    return fd;
}

// function:sendLine — write msg + "\n" to fd, best-effort. calls: send.
static void sendLine(int fd, const std::string& msg) {
    std::string line = msg + "\n";
    send(fd, line.c_str(), line.size(), MSG_NOSIGNAL);
}

// function:listenerThread — accept loop: read one line per client. START/HOLD → notify Kotlin, close srv, unlink, exit. else → reply "who are you", drop client, keep listening. calls: createListenSocket, notifyKotlin, sendLine, accept, read.
static void listenerThread() {
    int srv = createListenSocket();
    if (srv < 0) { LOGE("createListenSocket failed"); return; }

    while (true) {
        int client = accept(srv, nullptr, nullptr);
        if (client < 0) continue;

        char buf[128];
        ssize_t n = read(client, buf, sizeof(buf) - 1);
        if (n <= 0) { close(client); continue; }
        buf[n] = '\0';

        std::string line(buf);
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();

        if (line == "START" || line == "HOLD") {
            close(client);
            notifyKotlin(line);
            close(srv);
            unlink(SOCK_PATH);
            LOGD("SU: %s, socket closed and unlinked", line.c_str());
            return;
        }

        sendLine(client, "who are you");
        close(client);
    }
}

extern "C" {

// function:Java_device_admin_SUS_nativeStart — JNI entry. spawns listener thread, returns. calls: std::thread.
JNIEXPORT void JNICALL
Java_device_admin_SUS_nativeStart(JNIEnv* /*env*/, jobject /*thiz*/) {
    std::thread(listenerThread).detach();
}

// function:JNI_OnLoad — cache JavaVM + SUS class for callbacks. calls: FindClass, NewGlobalRef.
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* /*reserved*/) {
    g_jvm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK) {
        jclass local = env->FindClass("device/admin/SUS");
        if (local) {
            g_class = (jclass)env->NewGlobalRef(local);
            env->DeleteLocalRef(local);
            LOGD("JNI_OnLoad: cached SUS");
        } else {
            LOGE("JNI_OnLoad: SUS class not found");
            env->ExceptionClear();
        }
    }
    return JNI_VERSION_1_6;
}

} // extern "C"