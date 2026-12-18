// ReminderSocket.cc — JNI helper that creates one unix socket, waits for
// PatternScreen's result line, calls ReminderSocketBridge.onPatternResult()
// back into Kotlin, then deletes the socket file and exits the thread.
// One-shot per call — kotlin calls nativeStartListener(path) once per reminder.

#include <jni.h>
#include <string>
#include <cstring>
#include <thread>
#include <chrono>
#include <unistd.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <android/log.h>

#define TAG "ReminderSocket"
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

static JavaVM* g_jvm = nullptr;
static jclass  g_bridgeClass = nullptr;

// function:attachEnv — attaches current thread to the JVM so it can call Kotlin.
// calls: JavaVM->AttachCurrentThread.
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

// function:notifyKotlin — calls ReminderSocketBridge.onPatternResult(sockPath, message).
// calls: JNI CallStaticVoidMethod.
static void notifyKotlin(const std::string& sockPath, const std::string& message) {
    bool didAttach = false;
    JNIEnv* env = attachEnv(&didAttach);
    if (!env || !g_bridgeClass) return;
    jmethodID mid = env->GetStaticMethodID(
        g_bridgeClass, "onPatternResult", "(Ljava/lang/String;Ljava/lang/String;)V");
    if (mid) {
        jstring jpath = env->NewStringUTF(sockPath.c_str());
        jstring jmsg  = env->NewStringUTF(message.c_str());
        env->CallStaticVoidMethod(g_bridgeClass, mid, jpath, jmsg);
        env->DeleteLocalRef(jpath);
        env->DeleteLocalRef(jmsg);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (didAttach) g_jvm->DetachCurrentThread();
}

// function:listenerThread — creates the unix socket, blocks on accept, reads
// lines until PATTERN_REC_SS or PATTERN_REC_FF arrives, calls notifyKotlin,
// then unlinks the socket and exits. calls: socket, bind, listen, accept,
// read, notifyKotlin, unlink, close.
#define LISTENER_TIMEOUT_MS (60 * 1000)

static void listenerThread(std::string sockPath) {
    auto deadline = std::chrono::steady_clock::now() +
                    std::chrono::milliseconds(LISTENER_TIMEOUT_MS);
    unlink(sockPath.c_str());

    int srv = socket(AF_UNIX, SOCK_STREAM, 0);
    if (srv < 0) {
        LOGE("socket() failed for %s", sockPath.c_str());
        notifyKotlin(sockPath, "SOCKET_ERROR");
        return;
    }

    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, sockPath.c_str(), sizeof(addr.sun_path) - 1);

    if (bind(srv, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        LOGE("bind() failed for %s", sockPath.c_str());
        close(srv);
        notifyKotlin(sockPath, "SOCKET_ERROR");
        return;
    }
    chmod(sockPath.c_str(), 0666);

    if (listen(srv, 4) < 0) {
        LOGE("listen() failed for %s", sockPath.c_str());
        close(srv);
        unlink(sockPath.c_str());
        notifyKotlin(sockPath, "SOCKET_ERROR");
        return;
    }

    LOGD("listening on %s", sockPath.c_str());

    int client = -1;
    {
        auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (remaining <= 0) {
            LOGE("accept() timed out for %s", sockPath.c_str());
            close(srv);
            unlink(sockPath.c_str());
            notifyKotlin(sockPath, "SOCKET_ERROR");
            return;
        }
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(srv, &rfds);
        struct timeval tv;
        tv.tv_sec = (long)(remaining / 1000);
        tv.tv_usec = (long)((remaining % 1000) * 1000);
        int sr = select(srv + 1, &rfds, nullptr, nullptr, &tv);
        if (sr <= 0) {
            LOGE("accept() timed out or errored for %s", sockPath.c_str());
            close(srv);
            unlink(sockPath.c_str());
            notifyKotlin(sockPath, "SOCKET_ERROR");
            return;
        }
        client = accept(srv, nullptr, nullptr);
    }
    if (client < 0) {
        LOGE("accept() failed for %s", sockPath.c_str());
        close(srv);
        unlink(sockPath.c_str());
        notifyKotlin(sockPath, "SOCKET_ERROR");
        return;
    }

    LOGD("client connected on %s", sockPath.c_str());

    // read lines until we see a known result, or client disconnects
    std::string buffer;
    std::string result;
    char buf[512];
    while (true) {
        auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (remaining <= 0) {
            LOGE("read() timed out for %s", sockPath.c_str());
            break;
        }
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(client, &rfds);
        struct timeval tv;
        tv.tv_sec = (long)(remaining / 1000);
        tv.tv_usec = (long)((remaining % 1000) * 1000);
        int sr = select(client + 1, &rfds, nullptr, nullptr, &tv);
        if (sr <= 0) {
            LOGE("read() timed out or errored for %s", sockPath.c_str());
            break;
        }
        ssize_t n = read(client, buf, sizeof(buf));
        if (n <= 0) break;
        buffer.append(buf, (size_t)n);
        size_t pos;
        while ((pos = buffer.find('\n')) != std::string::npos) {
            std::string line = buffer.substr(0, pos);
            buffer.erase(0, pos + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            LOGD("line: %s", line.c_str());
            if (line == "PATTERN_REC_SS" || line == "PATTERN_REC_FF" || line == "PATTERN_MATCH" || line == "AUTH_FAILED") {
                result = line;
                break;
            }
        }
        if (!result.empty()) break;
    }
    close(client);
    close(srv);
    unlink(sockPath.c_str());

    if (result.empty()) {
        notifyKotlin(sockPath, "SOCKET_ERROR");
    } else {
        notifyKotlin(sockPath, result);
    }
}

extern "C" {

// function:Java_device_admin_ReminderSocketBridge_nativeStartListener — JNI entry.
// spawns the listener thread and returns immediately. calls: std::thread.
JNIEXPORT void JNICALL
Java_device_admin_ReminderSocketBridge_nativeStartListener(JNIEnv* env, jobject /*thiz*/, jstring jsockPath) {
    const char* path = env->GetStringUTFChars(jsockPath, nullptr);
    std::string sockPath(path);
    env->ReleaseStringUTFChars(jsockPath, path);
    std::thread(listenerThread, sockPath).detach();
}

// function:JNI_OnLoad — caches JavaVM + ReminderSocketBridge class. calls: nothing.
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    g_jvm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK) {
        jclass local = env->FindClass("device/admin/ReminderSocketBridge");
        if (local) {
            g_bridgeClass = (jclass)env->NewGlobalRef(local);
            env->DeleteLocalRef(local);
            LOGD("JNI_OnLoad: cached ReminderSocketBridge");
        } else {
            LOGE("JNI_OnLoad: ReminderSocketBridge class not found");
            env->ExceptionClear();
        }
    }
    return JNI_VERSION_1_6;
}

} // extern "C"