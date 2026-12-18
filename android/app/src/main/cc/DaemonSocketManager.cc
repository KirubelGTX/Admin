// DaemonSocketManager.cc — native JNI module owning the REAL unix domain socket
// connections to LocalBlaster (command + message). Kotlin's DaemonSocket.kt
// is now just a thin bridge that calls into this file for every socket op.
// Checks socket readiness via opendir/readdir (no shell), connects via raw
// POSIX AF_UNIX sockets, sends framed data, and runs background receive
// threads that call back into Kotlin when the daemon sends something. 🧠
#include <jni.h>
#include <string>
#include <cstring>
#include <thread>
#include <mutex>
#include <atomic>
#include <dirent.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <arpa/inet.h>
#include <android/log.h>

#define TAG "DaemonSocketManager"
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

static const char* SOCKET_DIR = "/data/admin/LocalBlaster";
static const char* MESSAGE_PATH = "/data/admin/LocalBlaster/message";
static const char* COMMAND_PATH = "/data/admin/LocalBlaster/command";

// fd:g_messageFd / g_commandFd — the two live socket file descriptors, -1 when not connected 🔌
static std::atomic<int> g_messageFd{-1};
static std::atomic<int> g_commandFd{-1};
static std::mutex g_connectMutex;

// jvm:g_jvm — cached JavaVM so background threads can attach and call back into Kotlin 🧠
static JavaVM* g_jvm = nullptr;

// class:g_daemonSocketClass — cached global reference to DaemonSocket class, resolved once in
// JNI_OnLoad instead of every notifyKotlin call, since FindClass fails from background threads 🎯
static jclass g_daemonSocketClass = nullptr;

// function:dirHasEntries — opens SOCKET_DIR and checks whether it contains
// BOTH "command" and "message" entries. calls: opendir, readdir, closedir.
static bool dirHasEntries() {
    DIR* dir = opendir(SOCKET_DIR);
    if (dir == nullptr) return false;
    bool hasCommand = false;
    bool hasMessage = false;
    struct dirent* entry;
    while ((entry = readdir(dir)) != nullptr) {
        if (strcmp(entry->d_name, "command") == 0) hasCommand = true;
        if (strcmp(entry->d_name, "message") == 0) hasMessage = true;
    }
    closedir(dir);
    return hasCommand && hasMessage;
}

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

// function:notifyKotlin — calls DaemonSocket.onDataReceived(text, isCommand) back
// in Kotlin with a received payload. calls: JNIEnv->CallStaticVoidMethod.
static void notifyKotlin(const std::string& text, bool isCommand) {
    bool didAttach = false;
    JNIEnv* env = attachEnv(&didAttach);
    if (env == nullptr) { LOGE("notifyKotlin: no JNIEnv"); return; }

    if (g_daemonSocketClass == nullptr) {
        LOGE("notifyKotlin: cached DaemonSocket class is null, skipping callback");
        if (didAttach) g_jvm->DetachCurrentThread();
        return;
    }
    jmethodID mid = env->GetStaticMethodID(g_daemonSocketClass, "onDataReceived", "(Ljava/lang/String;Z)V");
    if (env->ExceptionCheck()) {
        LOGE("notifyKotlin: exception during GetStaticMethodID:");
        env->ExceptionDescribe();
        env->ExceptionClear();
        if (didAttach) g_jvm->DetachCurrentThread();
        return;
    }
    if (mid != nullptr) {
        jstring jtext = env->NewStringUTF(text.c_str());
        env->CallStaticVoidMethod(g_daemonSocketClass, mid, jtext, (jboolean)isCommand);
        if (env->ExceptionCheck()) {
            LOGE("notifyKotlin: exception during CallStaticVoidMethod:");
            env->ExceptionDescribe();
            env->ExceptionClear();
        }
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

// function:writeRaw — writes the payload bytes straight through to the given
// fd, no length header, no changes. used for the command socket, which
// speaks plain text with the daemon. calls: write.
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

// function:receiveLoopRaw — background thread for BOTH command and message sockets.
// buffers bytes across reads and splits on '\n' so each line reaches Kotlin as its
// own message (no glued frames when TCP coalesces). strips trailing '\r'.
// calls: read, notifyKotlin.
static void receiveLoopRaw(int fd, bool isCommand) {
    const char* label = isCommand ? "command" : "message";
    char buf[4096];
    std::string buffer;
    while (true) {
        ssize_t n = read(fd, buf, sizeof(buf));
        if (n <= 0) {
            LOGD("%s receive loop (raw): connection closed (n=%zd)", label, n);
            break;
        }
        buffer.append(buf, (size_t)n);
        size_t pos;
        while ((pos = buffer.find('\n')) != std::string::npos) {
            std::string line = buffer.substr(0, pos);
            buffer.erase(0, pos + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            LOGD("%s received line (%zu bytes)", label, line.size());
            notifyKotlin(line, isCommand);
        }
    }
    if (isCommand) {
        int expected = fd;
        if (g_commandFd.compare_exchange_strong(expected, -1)) {
            close(fd);
        }
    } else {
        int expected = fd;
        if (g_messageFd.compare_exchange_strong(expected, -1)) {
            close(fd);
        }
    }
}

// function:logToActivity — pushes one line to Kotlin's DaemonSocket.onDataReceived so it
// appears live on the Activity page via EngineBrain.postLogUpdate → LogStore.push.
// calls: notifyKotlin.
static void logToActivity(const std::string& text) {
    notifyKotlin(text, false);
}

// function:closeBoth — closes both socket fds if still open, resets them to -1.
// safe to call when already closed. calls: close.
static void closeBoth() {
    int mfd = g_messageFd.exchange(-1);
    if (mfd >= 0) close(mfd);
    int cfd = g_commandFd.exchange(-1);
    if (cfd >= 0) close(cfd);
}

// function:supervisorLoop — persistent background thread. keeps both LocalBlaster sockets
// connected forever: watchdog when both live, otherwise wait for both files (3s retry),
// then connect (3s retry), spawn receive threads, return to watchdog. every retry is
// logged to the Activity page. calls: dirHasEntries, connectOne, closeBoth, logToActivity,
// receiveLoopRaw, sleep.
static void supervisorLoop() {
    while (true) {
        if (g_messageFd >= 0 && g_commandFd >= 0) {
            sleep(1);
            continue;
        }

        closeBoth();

        while (!dirHasEntries()) {
            logToActivity("⏳ DaemonSocketManager: sockets missing — retrying in 3s");
            sleep(3);
        }

        bool bothUp = false;
        while (!bothUp) {
            {
                std::lock_guard<std::mutex> lock(g_connectMutex);
                if (g_messageFd < 0) {
                    int mfd = connectOne(MESSAGE_PATH);
                    if (mfd >= 0) {
                        g_messageFd.store(mfd);
                        std::thread(receiveLoopRaw, mfd, false).detach();
                    }
                }
                if (g_commandFd < 0) {
                    int cfd = connectOne(COMMAND_PATH);
                    if (cfd >= 0) {
                        g_commandFd.store(cfd);
                        std::thread(receiveLoopRaw, cfd, true).detach();
                    }
                }
                bothUp = (g_messageFd >= 0 && g_commandFd >= 0);
            }
            if (!bothUp) {
                logToActivity("❌ DaemonSocketManager: connect failed — retrying in 3s");
                if (!dirHasEntries()) break;
                sleep(3);
            }
        }
        if (bothUp) {
            logToActivity("✅ DaemonSocketManager: connected to LocalBlaster");
        }
    }
}

extern "C" {

// function:JNI_OnLoad — caches the JavaVM pointer so background threads can
// attach later. calls: nothing.
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    g_jvm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK) {
        jclass localCls = env->FindClass("device/admin/DaemonSocket");
        if (localCls != nullptr) {
            g_daemonSocketClass = (jclass)env->NewGlobalRef(localCls);
            env->DeleteLocalRef(localCls);
            LOGD("JNI_OnLoad: cached DaemonSocket class successfully");
        } else {
            LOGE("JNI_OnLoad: failed to find DaemonSocket class");
        }
    }
    static std::atomic<bool> supervisorStarted{false};
    if (!supervisorStarted.exchange(true)) {
        std::thread(supervisorLoop).detach();
    }
    return JNI_VERSION_1_6;
}

// function:Java_device_admin_DaemonSocket_nativeWaitForSockets — checker.
// sleeps 500ms then checks dirHasEntries, retries up to 5 total attempts.
// calls: dirHasEntries, usleep.
JNIEXPORT jboolean JNICALL
Java_device_admin_DaemonSocket_nativeWaitForSockets(JNIEnv* env, jobject /*thiz*/) {
    for (int attempt = 1; attempt <= 5; attempt++) {
        usleep(500 * 1000); // 500ms
        if (dirHasEntries()) {
            LOGD("waitForSockets: both sockets ready (attempt %d)", attempt);
            return JNI_TRUE;
        }
    }
    LOGE("waitForSockets: sockets never appeared after 5 attempts");
    return JNI_FALSE;
}

// function:Java_device_admin_DaemonSocket_nativeConnectAll — connects both
// message and command sockets, starts a receive thread for each if connected
// successfully. returns true only if BOTH connect. calls: connectOne, receiveLoop.
JNIEXPORT jboolean JNICALL
Java_device_admin_DaemonSocket_nativeConnectAll(JNIEnv* env, jobject /*thiz*/) {
    std::lock_guard<std::mutex> lock(g_connectMutex);

    if (g_messageFd < 0) {
        int fd = connectOne(MESSAGE_PATH);
        if (fd >= 0) {
            g_messageFd = fd;
            std::thread(receiveLoopRaw, fd, false).detach();
            LOGD("connected to %s", MESSAGE_PATH);
        }
    }
    if (g_commandFd < 0) {
        int fd = connectOne(COMMAND_PATH);
        if (fd >= 0) {
            g_commandFd = fd;
            std::thread(receiveLoopRaw, fd, true).detach();
            LOGD("connected to %s", COMMAND_PATH);
        }
    }
    return (g_messageFd >= 0 && g_commandFd >= 0) ? JNI_TRUE : JNI_FALSE;
}

// function:Java_device_admin_DaemonSocket_nativeIsConnected — reports whether
// both fds are currently live. calls: nothing.
JNIEXPORT jboolean JNICALL
Java_device_admin_DaemonSocket_nativeIsConnected(JNIEnv* env, jobject /*thiz*/) {
    return (g_messageFd >= 0 && g_commandFd >= 0) ? JNI_TRUE : JNI_FALSE;
}

// function:Java_device_admin_DaemonSocket_nativeSendMessage — writes framed
// bytes to the message fd. if fd is dead, tries one reconnect + retry.
// calls: writeFramed, connectOne.
JNIEXPORT jboolean JNICALL
Java_device_admin_DaemonSocket_nativeSendMessage(JNIEnv* env, jobject /*thiz*/, jbyteArray data) {
    jsize len = env->GetArrayLength(data);
    jbyte* bytes = env->GetByteArrayElements(data, nullptr);

    int fd = -1;
    bool justConnected = false;
    {
        std::lock_guard<std::mutex> lock(g_connectMutex);
        fd = g_messageFd.load();
        if (fd < 0) {
            fd = connectOne(MESSAGE_PATH);
            if (fd >= 0) {
                g_messageFd.store(fd);
                justConnected = true;
            }
        }
    }
    if (justConnected) {
        std::thread(receiveLoopRaw, fd, false).detach();
    }

    bool ok = (fd >= 0) ? writeRaw(fd, (const char*)bytes, (size_t)len) : false;

    if (!ok) {
        if (fd >= 0) {
            int expected = fd;
            if (g_messageFd.compare_exchange_strong(expected, -1)) {
                close(fd);
            }
        }
        int newFd = -1;
        bool openedHere = false;
        {
            std::lock_guard<std::mutex> lock(g_connectMutex);
            newFd = g_messageFd.load();
            if (newFd < 0) {
                newFd = connectOne(MESSAGE_PATH);
                if (newFd >= 0) {
                    g_messageFd.store(newFd);
                    openedHere = true;
                }
            }
        }
        if (openedHere) {
            std::thread(receiveLoopRaw, newFd, false).detach();
        }
        if (newFd >= 0) {
            ok = writeRaw(newFd, (const char*)bytes, (size_t)len);
        }
    }

    env->ReleaseByteArrayElements(data, bytes, JNI_ABORT);
    return ok ? JNI_TRUE : JNI_FALSE;
}

// function:Java_device_admin_DaemonSocket_nativeSendCommand — same as
// nativeSendMessage but for the command fd. calls: writeFramed, connectOne.
JNIEXPORT jboolean JNICALL
Java_device_admin_DaemonSocket_nativeSendCommand(JNIEnv* env, jobject /*thiz*/, jbyteArray data) {
    jsize len = env->GetArrayLength(data);
    jbyte* bytes = env->GetByteArrayElements(data, nullptr);

    // append newline so LocalBlaster's per-line parser sees a complete command 📡
    std::string framed((const char*)bytes, (size_t)len);
    framed += "\n";

    int fd = -1;
    bool justConnected = false;
    {
        std::lock_guard<std::mutex> lock(g_connectMutex);
        fd = g_commandFd.load();
        if (fd < 0) {
            fd = connectOne(COMMAND_PATH);
            if (fd >= 0) {
                g_commandFd.store(fd);
                justConnected = true;
            }
        }
    }
    if (justConnected) {
        std::thread(receiveLoopRaw, fd, true).detach();
    }

    bool ok = (fd >= 0) ? writeRaw(fd, framed.c_str(), framed.size()) : false;

    if (!ok) {
        if (fd >= 0) {
            int expected = fd;
            if (g_commandFd.compare_exchange_strong(expected, -1)) {
                close(fd);
            }
        }
        int newFd = -1;
        bool openedHere = false;
        {
            std::lock_guard<std::mutex> lock(g_connectMutex);
            newFd = g_commandFd.load();
            if (newFd < 0) {
                newFd = connectOne(COMMAND_PATH);
                if (newFd >= 0) {
                    g_commandFd.store(newFd);
                    openedHere = true;
                }
            }
        }
        if (openedHere) {
            std::thread(receiveLoopRaw, newFd, true).detach();
        }
        if (newFd >= 0) {
            ok = writeRaw(newFd, framed.c_str(), framed.size());
        }
    }

    env->ReleaseByteArrayElements(data, bytes, JNI_ABORT);
    return ok ? JNI_TRUE : JNI_FALSE;
}

} // extern "C"