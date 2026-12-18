// SocketManager.cc — JNI shared library owning the unix domain socket at
// /data/admin/mainsocket. Accepts any number of clients, sendbacks every
// incoming payload to ALL connected clients, and calls Kotlin's
// SocketManager.onDataReceived(text) via JNI so EngineBrain can show it
// on the activity page. Called from SocketManager.kt. 🧠
// function:Java_device_admin_SocketManager_nativeStart — JNI entry. creates
// socket dir + socket, runs select() loop forever on a background thread.
// calls: make_socket_dir, create_listen_socket, select, accept, recv, sendback, notifyKotlin.
// function:Java_device_admin_SocketManager_nativeSend — JNI entry. blasts
// a string to every connected client right now. calls: send_to_all.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <vector>
#include <string>
#include <mutex>
#include <pthread.h>
#include <jni.h>
#include <android/log.h>

#define TAG "SocketManager"
#define SOCKET_DIR  "/data/admin"
#define SOCKET_PATH "/data/admin/mainsocket"

// g_clients — all currently connected client fds 🔌
static std::vector<int> g_clients;
static std::mutex g_clientsMutex;

// g_jvm — cached JavaVM so background thread can call back into Kotlin 🧠
static JavaVM* g_jvm = nullptr;

// g_socketManagerClass — cached global ref to SocketManager Kotlin class 🎯
static jclass g_socketManagerClass = nullptr;

// g_bluetoothManagerClass — cached global ref to BluetoothManager Kotlin class 🔵
static jclass g_bluetoothManagerClass = nullptr;

// function:make_socket_dir — creates /data/admin if missing, chmods 0777.
// calls: mkdir, chmod.
static int make_socket_dir() {
    if (mkdir(SOCKET_DIR, 0700) == -1 && errno != EEXIST) {
        __android_log_print(ANDROID_LOG_ERROR, TAG, "mkdir %s failed: %s", SOCKET_DIR, strerror(errno));
        return -1;
    }
    chmod(SOCKET_DIR, 0777);
    return 0;
}

// function:create_listen_socket — creates, binds, listens on unix socket at
// SOCKET_PATH. removes stale file first. chmods 0777 so any process can reach it.
// calls: socket, unlink, bind, listen, chmod.
static int create_listen_socket() {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        __android_log_print(ANDROID_LOG_ERROR, TAG, "socket() failed: %s", strerror(errno));
        return -1;
    }
    unlink(SOCKET_PATH);
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);
    if (bind(fd, (struct sockaddr*)&addr, sizeof(addr)) == -1) {
        __android_log_print(ANDROID_LOG_ERROR, TAG, "bind() failed: %s", strerror(errno));
        close(fd);
        return -1;
    }
    chmod(SOCKET_PATH, 0777);
    if (listen(fd, 16) == -1) {
        __android_log_print(ANDROID_LOG_ERROR, TAG, "listen() failed: %s", strerror(errno));
        close(fd);
        return -1;
    }
    return fd;
}

// function:send_to_all — blasts a raw buffer to every connected client.
// calls: send.
static void send_to_all(const char* data, size_t len) {
    std::lock_guard<std::mutex> lock(g_clientsMutex);
    for (int fd : g_clients) {
        send(fd, data, len, MSG_NOSIGNAL);
    }
}

// function:notifyKotlin — attaches background thread to JVM, calls
// SocketManager.onDataReceived(text) in Kotlin.
// calls: JavaVM->AttachCurrentThread, JNIEnv->CallStaticVoidMethod.
static void notifyKotlin(const std::string& text) {
    if (!g_jvm || !g_socketManagerClass) return;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (g_jvm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        g_jvm->AttachCurrentThread(&env, nullptr);
        attached = true;
    }
    if (!env) return;
    jmethodID mid = env->GetStaticMethodID(g_socketManagerClass, "onDataReceived", "(Ljava/lang/String;)V");
    if (mid) {
        jstring jtext = env->NewStringUTF(text.c_str());
        env->CallStaticVoidMethod(g_socketManagerClass, mid, jtext);
        env->DeleteLocalRef(jtext);
    }
    if (attached) g_jvm->DetachCurrentThread();
}

// function:notifyBluetoothManager — attaches current thread to JVM, calls
// BluetoothManager.onBleFound() Kotlin static, no args, no reply. 🔵
// calls: JavaVM->AttachCurrentThread, JNIEnv->CallStaticVoidMethod.
static void notifyBluetoothManager() {
    if (!g_jvm || !g_bluetoothManagerClass) return;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (g_jvm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        g_jvm->AttachCurrentThread(&env, nullptr);
        attached = true;
    }
    if (!env) return;
    jmethodID mid = env->GetStaticMethodID(g_bluetoothManagerClass, "onBleFound", "()V");
    if (mid) env->CallStaticVoidMethod(g_bluetoothManagerClass, mid);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (attached) g_jvm->DetachCurrentThread();
}

// function:notifyHoldCurrent — calls SocketManager.onHoldCurrent() Kotlin static. calls: AttachCurrentThread, CallStaticVoidMethod.
static void notifyHoldCurrent() {
    if (!g_jvm || !g_socketManagerClass) return;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (g_jvm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        g_jvm->AttachCurrentThread(&env, nullptr);
        attached = true;
    }
    if (!env) return;
    jmethodID mid = env->GetStaticMethodID(g_socketManagerClass, "onHoldCurrent", "()V");
    if (mid) env->CallStaticVoidMethod(g_socketManagerClass, mid);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (attached) g_jvm->DetachCurrentThread();
}

// function:queryFocusedApp — Kotlin getFocusedAppInfo via JNI, returns string. calls: AttachCurrentThread, CallStaticObjectMethod.
static std::string queryFocusedApp() {
    if (!g_jvm || !g_socketManagerClass) return "noapp";
    JNIEnv* env = nullptr;
    bool attached = false;
    if (g_jvm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        g_jvm->AttachCurrentThread(&env, nullptr);
        attached = true;
    }
    if (!env) return "noapp";
    std::string result = "noapp";
    jmethodID mid = env->GetStaticMethodID(g_socketManagerClass, "getFocusedAppInfo", "()Ljava/lang/String;");
    if (mid) {
        jstring jstr = (jstring)env->CallStaticObjectMethod(g_socketManagerClass, mid);
        if (jstr && !env->ExceptionCheck()) {
            const char* chars = env->GetStringUTFChars(jstr, nullptr);
            if (chars) { result = chars; env->ReleaseStringUTFChars(jstr, chars); }
            env->DeleteLocalRef(jstr);
        } else if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
    }
    if (attached) g_jvm->DetachCurrentThread();
    return result;
}

// function:runLoop — the main select() loop. watches listen fd + all client
// fds. on new client → add to g_clients. on data → sendback to all + notifyKotlin.
// on disconnect → remove from g_clients. runs forever on background thread.
// calls: select, accept, recv, send_to_all, notifyKotlin.
static void runLoop(int listenFd) {
    while (true) {
        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(listenFd, &readfds);
        int maxFd = listenFd;
        {
            std::lock_guard<std::mutex> lock(g_clientsMutex);
            for (int fd : g_clients) {
                FD_SET(fd, &readfds);
                if (fd > maxFd) maxFd = fd;
            }
        }
        int ready = select(maxFd + 1, &readfds, nullptr, nullptr, nullptr);
        if (ready == -1) {
            if (errno == EINTR) continue;
            __android_log_print(ANDROID_LOG_ERROR, TAG, "select() failed: %s", strerror(errno));
            break;
        }
        // new client connecting
        if (FD_ISSET(listenFd, &readfds)) {
            int newFd = accept(listenFd, nullptr, nullptr);
            if (newFd != -1) {
                std::lock_guard<std::mutex> lock(g_clientsMutex);
                g_clients.push_back(newFd);
            }
        }
        // walk clients — read data or drop dead ones
        std::vector<int> clientsCopy;
        {
            std::lock_guard<std::mutex> lock(g_clientsMutex);
            clientsCopy = g_clients;
        }

        std::vector<int> toRemove;
        for (int fd : clientsCopy) {
            if (!FD_ISSET(fd, &readfds)) continue;
            char buf[4096];
            ssize_t n = recv(fd, buf, sizeof(buf) - 1, 0);
            if (n <= 0) {
                close(fd);
                toRemove.push_back(fd);
                continue;
            }
            buf[n] = '\0';
            std::string text(buf, n);
            // sendback to all clients 🔄
            std::string trimmed = text;
            while (!trimmed.empty() && (trimmed.back() == '\n' || trimmed.back() == '\r')) trimmed.pop_back();
            if (trimmed == "TEST") {
                std::string reply = "test successful\n";
                send(fd, reply.c_str(), reply.size(), MSG_NOSIGNAL);
                __android_log_print(ANDROID_LOG_DEBUG, TAG, "TEST received — replied test successful");
            } else if (trimmed == "BLE_SIGNAL_FOUND") {
                std::string reply = "ble signal acknowledged\n";
                send(fd, reply.c_str(), reply.size(), MSG_NOSIGNAL);
                __android_log_print(ANDROID_LOG_DEBUG, TAG, "BLE_SIGNAL_FOUND received — notifying Kotlin");
            } else if (trimmed == "BLE_FOUND") {
                __android_log_print(ANDROID_LOG_DEBUG, TAG, "BLE_FOUND received — notifying BluetoothManager 🔵");
                notifyBluetoothManager();
            } else if (trimmed == "HOLD CURRENT") {
                std::string reply = "ok\n";
                send(fd, reply.c_str(), reply.size(), MSG_NOSIGNAL);
                notifyHoldCurrent();
            } else if (trimmed == "FAPP") {
                std::string info = queryFocusedApp() + "\n";
                send(fd, info.c_str(), info.size(), MSG_NOSIGNAL);
                __android_log_print(ANDROID_LOG_DEBUG, TAG, "FAPP received — replied %s", info.c_str());
            } else {
                std::string reply = "unknown command\n";
                send(fd, reply.c_str(), reply.size(), MSG_NOSIGNAL);
                __android_log_print(ANDROID_LOG_DEBUG, TAG, "unknown command received: %s", trimmed.c_str());
            }
            // notify Kotlin so activity page sees it 📡
            notifyKotlin(trimmed);
        }

        if (!toRemove.empty()) {
            std::lock_guard<std::mutex> lock(g_clientsMutex);
            for (int fd : toRemove) {
                g_clients.erase(std::remove(g_clients.begin(), g_clients.end(), fd), g_clients.end());
            }
        }
    }
}

// function:JNI_OnLoad — caches JavaVM + SocketManager class ref on lib load.
// calls: nothing.
extern "C" jint JNI_OnLoad(JavaVM* vm, void*) {
    g_jvm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) return JNI_ERR;
    jclass local = env->FindClass("device/admin/SocketManager");
    if (local) g_socketManagerClass = (jclass)env->NewGlobalRef(local);

    // cache BluetoothManager so BLE_FOUND can call it from runLoop thread 🔵
    jclass btLocal = env->FindClass("device/admin/BluetoothManager");
    if (btLocal) {
        g_bluetoothManagerClass = (jclass)env->NewGlobalRef(btLocal);
        __android_log_print(ANDROID_LOG_DEBUG, TAG, "JNI_OnLoad: cached BluetoothManager ✅");
    } else {
        __android_log_print(ANDROID_LOG_ERROR, TAG, "JNI_OnLoad: BluetoothManager not found 💀");
        env->ExceptionClear();
    }

    return JNI_VERSION_1_6;
}

// function:Java_device_admin_SocketManager_nativeStart — JNI entry called from
// SocketManager.kt. creates dir + socket then spins runLoop on a detached thread.
// calls: make_socket_dir, create_listen_socket, runLoop.
extern "C" JNIEXPORT void JNICALL
Java_device_admin_SocketManager_nativeStart(JNIEnv*, jobject) {
    if (make_socket_dir() != 0) return;
    int listenFd = create_listen_socket();
    if (listenFd == -1) return;
    pthread_t t;
    int* arg = new int(listenFd);
    pthread_create(&t, nullptr, [](void* a) -> void* { runLoop(*(int*)a); delete (int*)a; return nullptr; }, arg);
    pthread_detach(t);
}

// function:Java_device_admin_SocketManager_nativeSend — JNI entry called from
// SocketManager.kt. blasts text to all connected clients right now.
// calls: send_to_all.
extern "C" JNIEXPORT void JNICALL
Java_device_admin_SocketManager_nativeSend(JNIEnv* env, jobject, jstring jtext) {
    const char* text = env->GetStringUTFChars(jtext, nullptr);
    if (text) {
        send_to_all(text, strlen(text));
        env->ReleaseStringUTFChars(jtext, text);
    }
}
