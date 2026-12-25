// NotificationManager.cc — JNI shared library for sending notifications to PC.
// writes notification text into clip_stream via CASHMEM, app icon + optional
// big picture PNG bytes into video_stream via CASHMEM, then blasts cm:NT signal
// via LocalBlaster 0x9999. persistent sockets — connects once at JNI_OnLoad
// and stays alive forever, reconnecting every 3s on disconnect. 🔥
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

#define TAG "NotificationManager"
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

#define CASHMEM_SOCKET     "/data/admin/SMD/command"
#define DAEMON_CMD_SOCKET  "/data/admin/LocalBlaster/command"
#define DAEMON_MSG_SOCKET  "/data/admin/LocalBlaster/message"
#define CLIP_STREAM_BLOCK  "notification_out"
#define VIDEO_STREAM_BLOCK "video_stream"
#define STREAM_HEADER_SIZE 8

// persistent command socket — used for STREAM_SEND knocks 📡
static std::atomic<int> g_cmdSock{-1};
static std::mutex       g_cmdMutex;

// persistent message socket — used for cm:NT blast 📡
static std::atomic<int> g_msgSock{-1};
static std::mutex       g_msgMutex;

// jvm reference for postLog 📦
static JavaVM* g_jvm = nullptr;

// running frame id counters
static std::atomic<uint32_t> g_clipFrameId{1000000000};
static std::atomic<uint32_t> g_videoFrameId{1000000000};

// video_stream cross-process write lock — shared with IconManager.cc 🚦
static std::atomic<int> g_lockFd{-1};

// persistent mmaps — mapped once after CASHMEM connect, cleared on disconnect 🗺️
static uint8_t* g_clipPtr   = nullptr;
static size_t   g_clipSize  = 0;
static uint8_t* g_videoPtr  = nullptr;
static size_t   g_videoSize = 0;
static std::mutex g_mapMutex;

// g_lastStrippedText — last notification text with all non-letters stripped, for dup filtering 🔁
static std::string g_lastStrippedText;
static std::mutex  g_lastStrippedMutex;
// g_lastStrippedLoaded — false until we've either seeded from disk or sent the first notif 📦
static bool        g_lastStrippedLoaded = false;

// function:stripNonLetters — returns lowercase-only copy of input, drops digits/spaces/punct/emoji. calls: none.
static std::string stripNonLetters(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (unsigned char c : in) {
        if (c >= 'A' && c <= 'Z') out.push_back((char)(c - 'A' + 'a'));
        else if (c >= 'a' && c <= 'z') out.push_back((char)c);
    }
    return out;
}

// function:loadLastNotifTextFromDisk — scans /data/admin/NotificationHistory/, sorts
// folders newest-first, picks the SECOND newest (the current notif was already saved
// by NotifTracker before this ran, so newest = current, second = last actually sent).
// returns "" if <2 folders exist. calls: opendir, readdir, std::sort, ifstream.
static std::string loadLastNotifTextFromDisk() {
    const char* dirPath = "/data/admin/NotificationHistory";
    DIR* d = opendir(dirPath);
    if (!d) return "";
    std::vector<std::string> folders;
    struct dirent* e;
    while ((e = readdir(d)) != nullptr) {
        std::string name(e->d_name);
        if (name == "." || name == "..") continue;
        folders.push_back(name);
    }
    closedir(d);
    if (folders.size() < 2) return "";
    std::sort(folders.begin(), folders.end(), std::greater<std::string>());
    const std::string& prev = folders[1];

    std::string infoPath = std::string(dirPath) + "/" + prev + "/info.txt";
    std::ifstream in(infoPath);
    if (!in.is_open()) return "";

    std::string title, body, line;
    while (std::getline(in, line)) {
        if (line.rfind("title: ", 0) == 0)      title = line.substr(7);
        else if (line.rfind("body: ", 0) == 0)  body  = line.substr(6);
    }
    in.close();

    if (title.empty() && body.empty()) return "";
    if (title.empty()) return body;
    return title + ": " + body;
}

// function:postLog — calls NotifManagerBridge.onNotifLog(text) from any thread. 📦
static void postLog(const std::string& text) {
    JNIEnv* env = nullptr;
    bool didAttach = false;
    if (!g_jvm) return;
    if (g_jvm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_EDETACHED) {
        g_jvm->AttachCurrentThread(&env, nullptr);
        didAttach = true;
    }
    if (!env) return;
    jclass cls = env->FindClass("device/admin/NotifManagerBridge");
    if (cls) {
        jmethodID mid = env->GetStaticMethodID(cls, "onNotifLog", "(Ljava/lang/String;)V");
        if (mid) {
            jstring jtext = env->NewStringUTF(text.c_str());
            env->CallStaticVoidMethod(cls, mid, jtext);
            env->DeleteLocalRef(jtext);
        }
        env->DeleteLocalRef(cls);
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
// requests clip_stream + video_stream fds, mmaps both, stays on socket forever.
// on disconnect unmaps both blocks and retries every 3s. calls: cashmem_request_fd,
// cashmem_mmap_block.
static void cashmem_loop() {
    while (true) {
        int sock = socket(AF_UNIX, SOCK_STREAM, 0);
        if (sock < 0) { sleep(3); continue; }

        struct sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, CASHMEM_SOCKET, sizeof(addr.sun_path) - 1);

        while (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            close(sock);
            sleep(3);
            sock = socket(AF_UNIX, SOCK_STREAM, 0);
            if (sock < 0) { sock = -1; break; }
        }
        if (sock < 0) { sleep(3); continue; }

        LOGD("cashmem_loop: connected to CASHMEM ✅");

        // try to map BOTH blocks ONCE — any failure closes sock and retries from outer loop
        uint8_t* clipPtr  = nullptr; size_t clipSize  = 0;
        uint8_t* videoPtr = nullptr; size_t videoSize = 0;
        bool clipOk = false, videoOk = false;

        int clipFd = cashmem_request_fd(sock, CLIP_STREAM_BLOCK);
        if (clipFd >= 0 && cashmem_mmap_block(clipFd, &clipPtr, &clipSize)) {
            if (clipSize >= STREAM_HEADER_SIZE) {
                clipOk = true;
                postLog("✅ cashmem_loop: clip_stream mapped successfully");
            } else {
                munmap(clipPtr, clipSize);
                clipPtr = nullptr;
            }
        }

        int vidFd = cashmem_request_fd(sock, VIDEO_STREAM_BLOCK);
        if (vidFd >= 0 && cashmem_mmap_block(vidFd, &videoPtr, &videoSize)) {
            if (videoSize >= STREAM_HEADER_SIZE) {
                videoOk = true;
                postLog("✅ cashmem_loop: video_stream mapped successfully");
            } else {
                munmap(videoPtr, videoSize);
                videoPtr = nullptr;
            }
        }

        if (!clipOk || !videoOk) {
            if (clipPtr)  munmap(clipPtr,  clipSize);
            if (videoPtr) munmap(videoPtr, videoSize);
            postLog("❌ cashmem_loop: clip_stream or video_stream map failed, retrying in 3s 💀");
            LOGE("cashmem_loop: block map failed, retrying in 3s 💀");
            close(sock);
            sleep(3);
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(g_mapMutex);
            g_clipPtr   = clipPtr;  g_clipSize  = clipSize;
            g_videoPtr  = videoPtr; g_videoSize = videoSize;
        }
        LOGD("cashmem_loop: clip_stream + video_stream mapped ✅");

        // stay on socket — recv returns 0 when CASHMEM dies 💀
        char drain[64];
        while (recv(sock, drain, sizeof(drain), 0) > 0) {}

        LOGD("cashmem_loop: CASHMEM died, unmapping and retrying 💀");
        {
            std::lock_guard<std::mutex> lock(g_mapMutex);
            if (g_clipPtr)  { munmap(g_clipPtr,  g_clipSize);  g_clipPtr  = nullptr; g_clipSize  = 0; }
            if (g_videoPtr) { munmap(g_videoPtr, g_videoSize); g_videoPtr = nullptr; g_videoSize = 0; }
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

// function:msg_socket_loop — background thread. connects to LocalBlaster
// message socket once and stays alive forever. on disconnect retries every 3s.
// calls: socket, connect.
static void msg_socket_loop() {
    while (true) {
        int sock = socket(AF_UNIX, SOCK_STREAM, 0);
        if (sock < 0) { sleep(3); continue; }

        struct sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, DAEMON_MSG_SOCKET, sizeof(addr.sun_path) - 1);

        while (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            close(sock);
            sleep(3);
            sock = socket(AF_UNIX, SOCK_STREAM, 0);
            if (sock < 0) { sock = -1; break; }
        }
        if (sock < 0) { sleep(3); continue; }

        LOGD("msg_socket_loop: connected to LocalBlaster message socket ✅");
        {
            std::lock_guard<std::mutex> lock(g_msgMutex);
            g_msgSock.store(sock);
        }

        // message socket is write-only from our side — daemon won't send back
        // anything so we detect disconnect by trying a zero-byte send periodically 🔍
        while (true) {
            sleep(5); // sleep OUTSIDE the lock so blast_signal() can send freely 🔓
            int cur = g_msgSock.load();
            if (cur < 0) break; // already cleared by a failed blast_signal send 💀
            ssize_t n = send(cur, "", 0, MSG_NOSIGNAL);
            if (n < 0) {
                LOGD("msg_socket_loop: probe failed, socket dead, reconnecting 💀");
                std::lock_guard<std::mutex> lock(g_msgMutex);
                g_msgSock.store(-1);
                close(cur);
                break;
            }
        }
        sleep(3);
    }
}

// function:write_ring_frame — writes [4-byte frameLen][4-byte frameId][raw bytes]
// directly into already-mapped ring buffer. no CASHMEM connect per call — uses
// persistent g_clipPtr / g_videoPtr mapped by cashmem_loop. returns frameId or 0.
// calls: nothing (pure memcpy into mapped memory).
static uint32_t write_ring_frame(const char* blockName, const uint8_t* data, size_t dataLen, std::atomic<uint32_t>& counter) {
    uint32_t frameId = ++counter;

    std::lock_guard<std::mutex> lock(g_mapMutex);

    // pick the right persistent map 🗺️
    uint8_t* base  = nullptr;
    size_t   total = 0;
    bool     needsLock = false;
    if (strcmp(blockName, CLIP_STREAM_BLOCK) == 0) {
        base = g_clipPtr; total = g_clipSize;
    } else if (strcmp(blockName, VIDEO_STREAM_BLOCK) == 0) {
        base = g_videoPtr; total = g_videoSize;
        needsLock = true;
    }

    if (!base || total == 0) {
        LOGE("write_ring_frame: %s not mapped yet, dropping frame", blockName);
        return 0;
    }

    int lfd = -1;
    if (needsLock) {
        lfd = get_video_lock_fd();
        if (lfd >= 0) flock(lfd, LOCK_EX);
    }

    size_t   ringSize = total - STREAM_HEADER_SIZE;
    uint8_t* ring     = base + STREAM_HEADER_SIZE;
    uint32_t frameLen = (uint32_t)(4 + dataLen);

    if ((size_t)frameLen + 4 > ringSize) {
        LOGE("write_ring_frame: payload too big for %s", blockName);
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
    memcpy(ring + pos + 4, data, dataLen);
    pos += frameLen;
    if (pos >= ringSize) pos = 0;

    memcpy(base, &pos, sizeof(uint32_t));

    if (lfd >= 0) flock(lfd, LOCK_UN);
    return frameId;
}

// function:knock_daemon — ONE-shot send of STREAM_SEND <type> over persistent cmd socket.
// returns true on send success. cmd_socket_loop reconnects in background.
// calls: nothing (uses g_cmdSock).
static bool knock_daemon(const char* streamType) {
    std::string cmd = std::string("STREAM_SEND ") + streamType + "\n";
    std::lock_guard<std::mutex> lock(g_cmdMutex);
    int sock = g_cmdSock.load();
    if (sock < 0) return false;
    ssize_t n = send(sock, cmd.c_str(), cmd.size(), 0);
    return n > 0;
}

// function:blast_signal — ONE-shot send of cm:NT signal over persistent msg socket.
// returns true on send success. msg_socket_loop reconnects in background.
// calls: nothing (uses g_msgSock).
static bool blast_signal(const std::string& signal) {
    std::string msg = signal + "\n";
    std::lock_guard<std::mutex> lock(g_msgMutex);
    int sock = g_msgSock.load();
    if (sock < 0) return false;
    ssize_t n = send(sock, msg.c_str(), msg.size(), 0);
    return n > 0;
}

// function:sendCashmemClean — fresh one-shot connect to CASHMEM, sends "clean <name>",
// reads reply, returns true if reply contains "OK cleaned". calls: socket, connect, send, recv, close.
static bool sendCashmemClean(const char* name) {
    int sock = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock < 0) return false;
    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, CASHMEM_SOCKET, sizeof(addr.sun_path) - 1);
    if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(sock);
        return false;
    }
    std::string cmd = std::string("clean ") + name + "\n";
    send(sock, cmd.c_str(), cmd.size(), 0);
    char reply[128] = {};
    ssize_t n = recv(sock, reply, sizeof(reply) - 1, 0);
    close(sock);
    if (n <= 0) return false;
    reply[n] = '\0';
    return std::string(reply).find("OK cleaned") != std::string::npos;
}

extern "C" {

// function:Java_device_admin_NotifManagerBridge_sendNotification — JNI entry point.
// writes text into clip_stream, icon PNG into video_stream, optional image PNG into
// video_stream, then blasts cm:NT signal via persistent msg socket.
// calls: write_ring_frame, knock_daemon, blast_signal.
JNIEXPORT void JNICALL
Java_device_admin_NotifManagerBridge_sendNotification(
        JNIEnv* env,
        jobject,
        jstring jtext,
        jstring jappName,
        jstring jpkg,
        jbyteArray jiconPng,
        jbyteArray jimagePng) {

    // grab text
    const char* textChars = env->GetStringUTFChars(jtext, nullptr);
    std::string text(textChars);
    env->ReleaseStringUTFChars(jtext, textChars);

    // dedup gate — strip all non-letters, compare to last sent (or disk seed on first call) 🔁
    std::string stripped = stripNonLetters(text);
    if (stripped.empty()) {
        LOGD("sendNotification: stripped empty, dropping");
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_lastStrippedMutex);
        if (!g_lastStrippedLoaded) {
            g_lastStrippedLoaded = true;
            std::string diskSeed = stripNonLetters(loadLastNotifTextFromDisk());
            if (!diskSeed.empty()) {
                g_lastStrippedText = diskSeed;
                LOGD("sendNotification: seeded last text from disk (len=%zu)", diskSeed.size());
            } else {
                LOGD("sendNotification: no disk seed, first notif will always send");
            }
        }
        if (stripped == g_lastStrippedText) {
            LOGD("sendNotification: dup text (letters identical), dropping");
            return;
        }
        g_lastStrippedText = stripped;
    }

    // grab appName
    const char* appChars = env->GetStringUTFChars(jappName, nullptr);
    std::string appName(appChars);
    env->ReleaseStringUTFChars(jappName, appChars);

    // grab pkg
    const char* pkgChars = env->GetStringUTFChars(jpkg, nullptr);
    std::string pkg(pkgChars);
    env->ReleaseStringUTFChars(jpkg, pkgChars);

    // grab icon PNG bytes
    jsize iconLen   = env->GetArrayLength(jiconPng);
    jbyte* iconBytes = env->GetByteArrayElements(jiconPng, nullptr);

    // grab image PNG bytes (nullable)
    jsize imageLen   = jimagePng ? env->GetArrayLength(jimagePng) : 0;
    jbyte* imageBytes = jimagePng ? env->GetByteArrayElements(jimagePng, nullptr) : nullptr;

    // write text into clip_stream 📝
    uint32_t contentId = write_ring_frame(
        CLIP_STREAM_BLOCK,
        (const uint8_t*)text.data(), text.size(),
        g_clipFrameId
    );
    if (contentId != 0 && !knock_daemon("notification")) {
        postLog("⚠️ sendNotification: clip knock failed, PC may timeout on text");
    }

    // write icon PNG into video_stream 🖼️
    uint32_t iconId = write_ring_frame(
        VIDEO_STREAM_BLOCK,
        (const uint8_t*)iconBytes, (size_t)iconLen,
        g_videoFrameId
    );
    if (iconId != 0 && !knock_daemon("video")) {
        postLog("⚠️ sendNotification: icon knock failed, PC may timeout on icon");
    }

    // write big picture PNG into video_stream if exists 🖼️
    uint32_t imageId = 0;
    if (imageBytes != nullptr && imageLen > 0) {
        imageId = write_ring_frame(
            VIDEO_STREAM_BLOCK,
            (const uint8_t*)imageBytes, (size_t)imageLen,
            g_videoFrameId
        );
        if (imageId != 0 && !knock_daemon("video")) {
            postLog("⚠️ sendNotification: image knock failed, PC may timeout on image");
        }
    }

    // release JNI arrays
    env->ReleaseByteArrayElements(jiconPng, iconBytes, JNI_ABORT);
    if (imageBytes) env->ReleaseByteArrayElements(jimagePng, imageBytes, JNI_ABORT);

    // build cm:NT signal 📡
    // with image:    cm:NT|AA:LA|[iconId]:[contentId]:[imageId]:[appName]:[pkg]
    // without image: cm:NT|AA:LA|[iconId]:[contentId]:NOIMG:[appName]:[pkg]
    if (contentId == 0 || iconId == 0) {
        LOGE("sendNotification: failed to write frames, aborting signal");
        return;
    }

    std::string imageTag = (imageId != 0) ? std::to_string(imageId) : "NOIMG";

    std::string signal = "cm:NT|AA:LA|" +
        std::to_string(iconId) + ":" +
        std::to_string(contentId) + ":" +
        imageTag + ":" +
        appName + ":" +
        pkg;

    if (blast_signal(signal)) {
        LOGD("sendNotification: blasted signal: %s", signal.c_str());
    } else {
        postLog("❌ sendNotification: signal blast failed, notification LOST (msg socket down)");
    }
}

// function:Java_device_admin_NotifManagerBridge_resetState — JNI entry point.
// clears lastStrippedText, re-seeds it from the second-newest disk archive (last
// actually sent, since newest is current), then zeroes notification_in + notification_out
// blocks via CASHMEM. returns a one-line summary string. calls: loadLastNotifTextFromDisk,
// stripNonLetters, sendCashmemClean.
JNIEXPORT jstring JNICALL
Java_device_admin_NotifManagerBridge_resetState(JNIEnv* env, jobject /*thiz*/) {
    bool seeded = false;
    {
        std::lock_guard<std::mutex> lock(g_lastStrippedMutex);
        g_lastStrippedText.clear();
        std::string seed = stripNonLetters(loadLastNotifTextFromDisk());
        if (!seed.empty()) {
            g_lastStrippedText = seed;
            seeded = true;
        }
        g_lastStrippedLoaded = true;
    }
    bool inOk  = sendCashmemClean("notification_in");
    bool outOk = sendCashmemClean("notification_out");
    std::string summary = std::string("notif reset — lastStripped=") +
        (seeded ? "seeded" : "empty") +
        ", notification_in=" + (inOk ? "OK" : "FAIL") +
        ", notification_out=" + (outOk ? "OK" : "FAIL");
    LOGD("%s", summary.c_str());
    return env->NewStringUTF(summary.c_str());
}

// function:JNI_OnLoad — starts persistent cmd + msg + cashmem threads at lib load.
// calls: std::thread.
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    g_jvm = vm; // cache JVM for postLog 📦
    uint32_t idStart = 1000000000u + (uint32_t)(time(nullptr) % 500000000); // fresh ids each restart, below icon ids 🔁
    g_clipFrameId.store(idStart);
    g_videoFrameId.store(idStart);
    std::thread(cmd_socket_loop).detach();
    std::thread(msg_socket_loop).detach();
    std::thread(cashmem_loop).detach();
    LOGD("JNI_OnLoad: persistent socket threads started ✅");
    return JNI_VERSION_1_6;
}

} // extern "C"