// IconManager.cc — JNI shared library for sending app icon PNG frames to PC.
// writes [4-byte frameId][raw PNG bytes] into video_stream via CASHMEM then
// knocks LocalBlaster with STREAM_SEND video via persistent command socket.
// called from IconManagerBridge.kt whenever FocusTracker detects a focus change.
// returns the frameId used so FocusTracker can embed it in the cm:AC protocol. 🖼️
#include <jni.h>
#include <string>
#include <cstring>
#include <atomic>
#include <thread>
#include <mutex>
#include <fcntl.h>
#include <unistd.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <android/log.h>
#include <dirent.h>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <vector>
#include <ctime>

#define TAG "IconManager"
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

#define CASHMEM_SOCKET    "/data/admin/SMD/command"
#define DAEMON_CMD_SOCKET "/data/admin/LocalBlaster/command"
#define ICON_STREAM_BLOCK "video_stream"
#define STREAM_HEADER_SIZE 8

// persistent command socket — used for STREAM_SEND video knocks 📡
static std::atomic<int> g_cmdSock{-1};
static std::mutex       g_cmdMutex;

// running frame id counter for outgoing icon frames, bumps by 1 every send
static std::atomic<uint32_t> g_iconFrameId{0};

// video_stream cross-process write lock — shared with NotificationManager.cc 🚦
static std::atomic<int> g_lockFd{-1};

// persistent mmap — mapped once after CASHMEM connect, cleared on disconnect 🗺️
static uint8_t* g_videoPtr  = nullptr;
static size_t   g_videoSize = 0;
static std::mutex g_mapMutex;

// jvm reference for postLog 📦
static JavaVM* g_jvm = nullptr;

// g_bridgeClass — cached global ref to IconManagerBridge, resolved in JNI_OnLoad. 🎯
static jclass g_bridgeClass = nullptr;

// function:postLog — calls IconManagerBridge.onIconLog(text) via cached class ref.
// safe from any thread because class was resolved in JNI_OnLoad. 📦
static void postLog(const std::string& text) {
    if (!g_jvm || !g_bridgeClass) return;
    JNIEnv* env = nullptr;
    bool didAttach = false;
    if (g_jvm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_EDETACHED) {
        g_jvm->AttachCurrentThread(&env, nullptr);
        didAttach = true;
    }
    if (!env) return;
    jmethodID mid = env->GetStaticMethodID(g_bridgeClass, "onIconLog", "(Ljava/lang/String;)V");
    if (mid) {
        jstring jtext = env->NewStringUTF(text.c_str());
        env->CallStaticVoidMethod(g_bridgeClass, mid, jtext);
        env->DeleteLocalRef(jtext);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (didAttach) g_jvm->DetachCurrentThread();
}

// function:get_video_lock_fd — lazily opens the shared video_stream write lock
// file (/data/admin/video_stream.lock) and returns its persistent fd, or -1 on
// failure. ensures /data/admin exists. calls: mkdir, open.
static int get_video_lock_fd() {
    int fd = g_lockFd.load();
    if (fd >= 0) return fd;
    mkdir("/data/admin", 0777);
    fd = open("/data/admin/video_stream.lock", O_CREAT | O_RDWR, 0666);
    if (fd < 0) return -1;
    int expected = -1;
    if (!g_lockFd.compare_exchange_strong(expected, fd)) {
        close(fd);
        return expected;
    }
    return fd;
}

// function:cashmem_request_fd — sends "give <name>" on already-connected CASHMEM
// socket and receives the fd via SCM_RIGHTS. returns fd or -1 on failure.
// calls: send, recvmsg.
static int cashmem_request_fd(int cashSock, const char* name) {
    std::string cmd = std::string("give ") + name + "\n";
    send(cashSock, cmd.c_str(), cmd.size(), 0);

    char textbuf[256];
    struct iovec io;
    io.iov_base = textbuf;
    io.iov_len  = sizeof(textbuf) - 1;

    char cbuf[CMSG_SPACE(sizeof(int))];
    memset(cbuf, 0, sizeof(cbuf));

    struct msghdr msg{};
    msg.msg_iov        = &io;
    msg.msg_iovlen     = 1;
    msg.msg_control    = cbuf;
    msg.msg_controllen = sizeof(cbuf);

    ssize_t n = recvmsg(cashSock, &msg, 0);
    if (n <= 0) return -1;

    struct cmsghdr* cmsg = CMSG_FIRSTHDR(&msg);
    if (!cmsg || cmsg->cmsg_level != SOL_SOCKET || cmsg->cmsg_type != SCM_RIGHTS)
        return -1;

    int fd = -1;
    memcpy(&fd, CMSG_DATA(cmsg), sizeof(int));
    return fd;
}

// function:cashmem_mmap_block — mmaps a block by fd, fills ptr+size. calls: fstat, mmap.
static bool cashmem_mmap_block(int fd, uint8_t** outPtr, size_t* outSize) {
    struct stat st{};
    if (fstat(fd, &st) != 0) { close(fd); return false; }
    void* p = mmap(nullptr, (size_t)st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED) return false;
    *outPtr  = (uint8_t*)p;
    *outSize = (size_t)st.st_size;
    return true;
}

// function:cashmem_loop — background thread. connects to CASHMEM command socket,
// requests video_stream fd, mmaps it, stays on socket forever.
// on disconnect unmaps block and retries every 3s. calls: cashmem_request_fd,
// cashmem_mmap_block.
static void cashmem_loop() {
    postLog("🔵 cashmem_loop: thread started");
    while (true) {
        int sock = socket(AF_UNIX, SOCK_STREAM, 0);
        if (sock < 0) { sleep(3); continue; }

        struct sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, CASHMEM_SOCKET, sizeof(addr.sun_path) - 1);

        while (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            int e = errno;
            char ebuf[128];
            snprintf(ebuf, sizeof(ebuf), "❌ cashmem_loop: connect failed errno=%d (%s) path=%s", e, strerror(e), CASHMEM_SOCKET);
            postLog(ebuf);
            close(sock);
            sleep(3);
            sock = socket(AF_UNIX, SOCK_STREAM, 0);
            if (sock < 0) {
                int e2 = errno;
                char e2buf[128];
                snprintf(e2buf, sizeof(e2buf), "❌ cashmem_loop: socket() recreate failed errno=%d (%s)", e2, strerror(e2));
                postLog(e2buf);
                sock = -1; break;
            }
        }
        if (sock < 0) { sleep(3); continue; }

        LOGD("cashmem_loop: connected to CASHMEM ✅");
        postLog("✅ cashmem_loop: connected to CASHMEM, requesting video_stream");

        // try to map video_stream ONCE — any failure closes sock and retries from outer loop
        uint8_t* videoPtr = nullptr; size_t videoSize = 0;
        bool mapped = false;
        int vidFd = cashmem_request_fd(sock, ICON_STREAM_BLOCK);
        if (vidFd >= 0 && cashmem_mmap_block(vidFd, &videoPtr, &videoSize)) {
            if (videoSize >= STREAM_HEADER_SIZE) {
                mapped = true;
                postLog("✅ cashmem_loop: video_stream mapped successfully");
            } else {
                munmap(videoPtr, videoSize);
                videoPtr = nullptr;
            }
        }
        if (!mapped) {
            postLog("❌ cashmem_loop: video_stream fd/mmap failed, retrying in 3s 💀");
            LOGE("cashmem_loop: video_stream fd/mmap failed, retrying in 3s 💀");
            close(sock);
            sleep(3);
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(g_mapMutex);
            g_videoPtr  = videoPtr;
            g_videoSize = videoSize;
        }
        LOGD("cashmem_loop: video_stream mapped ✅");

        // stay on socket — recv returns 0 when CASHMEM dies 💀
        char drain[64];
        while (recv(sock, drain, sizeof(drain), 0) > 0) {}

        LOGD("cashmem_loop: CASHMEM died, unmapping and retrying 💀");
        {
            std::lock_guard<std::mutex> lock(g_mapMutex);
            if (g_videoPtr) { munmap(g_videoPtr, g_videoSize); g_videoPtr = nullptr; }
            g_videoSize = 0;
        }
        close(sock);
        sleep(3);
    }
}
// function:cmd_socket_loop — background thread. connects to LocalBlaster
// command socket once and stays alive forever. on disconnect retries every 3s.
// calls: socket, connect.
static void cmd_socket_loop() {
    while (true) {
        int sock = socket(AF_UNIX, SOCK_STREAM, 0);
        if (sock < 0) { sleep(3); continue; }

        struct sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, DAEMON_CMD_SOCKET, sizeof(addr.sun_path) - 1);

        while (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            postLog("❌ cmd_socket_loop: connect to LocalBlaster failed, retrying in 3s");
            close(sock);
            sleep(3);
            sock = socket(AF_UNIX, SOCK_STREAM, 0);
            if (sock < 0) { sock = -1; break; }
        }
        if (sock < 0) { sleep(3); continue; }

        LOGD("cmd_socket_loop: connected to LocalBlaster command socket ✅");
        {
            std::lock_guard<std::mutex> lock(g_cmdMutex);
            g_cmdSock.store(sock);
        }

        // sit here forever — detect disconnect via recv returning 0
        char drain[64];
        while (recv(sock, drain, sizeof(drain), 0) > 0) {}

        LOGD("cmd_socket_loop: disconnected, retrying in 3s");
        {
            std::lock_guard<std::mutex> lock(g_cmdMutex);
            g_cmdSock.store(-1);
        }
        close(sock);
        sleep(3);
    }
}

// function:knock_daemon — sends STREAM_SEND video over persistent cmd socket.
// ONE shot, no blocking. returns true on send success, false otherwise.
// cmd_socket_loop reconnects in background. calls: nothing (uses g_cmdSock).
static bool knock_daemon() {
    const char* cmd = "STREAM_SEND video\n";
    std::lock_guard<std::mutex> lock(g_cmdMutex);
    int sock = g_cmdSock.load();
    if (sock < 0) return false;
    ssize_t n = send(sock, cmd, strlen(cmd), 0);
    return n > 0;
}

// function:send_icon_frame — writes [4-byte frameLen][4-byte frameId][raw PNG bytes]
// into video_stream ring via CASHMEM, then knocks LocalBlaster via persistent socket.
// returns the frameId used, or 0 on failure. calls: cashmem_get_fd, knock_daemon.
static uint32_t send_icon_frame(const uint8_t* pngData, size_t pngLen) {
    uint32_t frameId = ++g_iconFrameId;

    {
        std::lock_guard<std::mutex> lock(g_mapMutex);
        if (!g_videoPtr || g_videoSize == 0) {
            postLog("❌ send_icon_frame: video_stream not mapped yet, dropping frame");
            return 0;
        }

        int lfd = get_video_lock_fd();
        if (lfd >= 0) flock(lfd, LOCK_EX);

        uint8_t* base     = g_videoPtr;
        size_t   total    = g_videoSize;
        size_t   ringSize = total - STREAM_HEADER_SIZE;
        uint8_t* ring     = base + STREAM_HEADER_SIZE;

        uint32_t frameLen = (uint32_t)(4 + pngLen);

        if ((size_t)frameLen + 4 > ringSize) {
            LOGE("send_icon_frame: icon too big for video_stream block");
            if (lfd >= 0) flock(lfd, LOCK_UN);
            return 0;
        }

        uint32_t pos = 0;
        memcpy(&pos, base, sizeof(uint32_t));

        if (pos + 4 > ringSize) pos = 0;
        memcpy(ring + pos, &frameLen, sizeof(uint32_t));
        pos += 4;

        if (pos + frameLen > ringSize) pos = 0;
        memcpy(ring + pos, &frameId, sizeof(uint32_t));
        memcpy(ring + pos + 4, pngData, pngLen);
        pos += frameLen;
        if (pos >= ringSize) pos = 0;

        memcpy(base, &pos, sizeof(uint32_t));

        if (lfd >= 0) flock(lfd, LOCK_UN);
    }

    if (!knock_daemon()) {
        postLog("❌ send_icon_frame: knock failed, PC won't fetch this frame");
        return 0;
    }

    LOGD("send_icon_frame: sent frame id=%u size=%zu", frameId, pngLen);
    return frameId;
}

extern "C" {

// function:Java_device_admin_IconManagerBridge_sendIcon — JNI entry point.
// receives raw PNG bytes from Kotlin, forwards to send_icon_frame, returns
// the frameId used so FocusTracker can embed it in cm:AC protocol. calls: send_icon_frame.
JNIEXPORT jint JNICALL
Java_device_admin_IconManagerBridge_sendIcon(JNIEnv* env, jobject /*thiz*/, jbyteArray jpng) {
    jsize len    = env->GetArrayLength(jpng);
    jbyte* bytes = env->GetByteArrayElements(jpng, nullptr);
    uint32_t frameId = send_icon_frame((const uint8_t*)bytes, (size_t)len);
    env->ReleaseByteArrayElements(jpng, bytes, JNI_ABORT);
    return (jint)frameId;
}

// function:JNI_OnLoad — caches JVM + IconManagerBridge class, starts persistent
// cmd + cashmem threads at lib load. calls: FindClass, NewGlobalRef, std::thread.
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    g_jvm = vm;
    g_iconFrameId.store((uint32_t)time(nullptr)); // ids never restart from 1 again 🔁
    JNIEnv* env = nullptr;
    if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK) {
        jclass local = env->FindClass("device/admin/IconManagerBridge");
        if (local) {
            g_bridgeClass = (jclass)env->NewGlobalRef(local);
            env->DeleteLocalRef(local);
            LOGD("JNI_OnLoad: cached IconManagerBridge ✅");
        } else {
            LOGE("JNI_OnLoad: IconManagerBridge class not found");
            env->ExceptionClear();
        }
    }
    std::thread(cmd_socket_loop).detach();
    std::thread(cashmem_loop).detach();
    LOGD("JNI_OnLoad: persistent cmd + cashmem threads started ✅");
    return JNI_VERSION_1_6;
}

} // extern "C"