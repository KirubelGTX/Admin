// Shell.cc — JNI lib backing device.admin.Shell (a drop-in for libsu).
// nativeSendCmd and nativeSendCmdRaw: queued one-shot commands, 1s timeout.
// nativeStream: own socket, no timeout, calls back one output line at a time.
// All go to /data/admin/almighty/su over POSIX AF_UNIX. Silent on fail. 🐚
#include <jni.h>
#include <string>
#include <cstring>
#include <atomic>
#include <thread>
#include <mutex>
#include <deque>
#include <future>
#include <memory>
#include <chrono>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/time.h>
#include <android/log.h>

#define TAG "Shell"
#define ALMIGHTY_SOCK "/data/admin/almighty/su"
#define CMD_END_MARKER "\n<<CMD_END>>\n"
#define CONNECT_CAP_MS 10000

// g_sockFd — the one persistent almighty connection, -1 when down. 🔌
static std::atomic<int> g_sockFd{-1};
// g_running — worker keeps looping while true. 🏃
static std::atomic<bool> g_running{true};

// ShellReq — one queued command + promise + raw flag (true = no "CMD " prefix). 📦
struct ShellReq {
    std::string cmd;
    std::shared_ptr<std::promise<std::string>> promise;
    bool raw = false;
};

// g_queue / g_queueMutex / g_queueCv — FIFO of pending requests + wake signal. 📬
static std::deque<ShellReq> g_queue;
static std::mutex           g_queueMutex;
static std::condition_variable g_queueCv;

// function:connectUnix — open AF_UNIX socket, connect to path, return fd or -1. calls: socket, connect, close.
static int connectUnix(const char* path) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) != 0) { close(fd); return -1; }
    return fd;
}

// function:ensureConnected — retry connect every 3s until CONNECT_CAP_MS, return true when fd live. calls: connectUnix.
static bool ensureConnected() {
    if (g_sockFd.load() >= 0) return true;
    auto start = std::chrono::steady_clock::now();
    while (g_running.load()) {
        int fd = connectUnix(ALMIGHTY_SOCK);
        if (fd >= 0) { g_sockFd.store(fd); return true; }
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        if (ms >= CONNECT_CAP_MS) return false;
        std::this_thread::sleep_for(std::chrono::seconds(3));
    }
    return false;
}

// function:stripMarker — cut raw at CMD_END_MARKER, keep only command output. calls: nothing.
static std::string stripMarker(const std::string& raw) {
    size_t pos = raw.find(CMD_END_MARKER);
    return pos == std::string::npos ? raw : raw.substr(0, pos);
}

// function:runOne — send one command on live fd. raw=false prefixes "CMD " and
// waits for CMD_END_MARKER; raw=true sends line as-is and waits for first '\n'.
// 1s socket timeout applies in both modes. calls: setsockopt, send, recv, stripMarker.
static std::string runOne(const std::string& cmd, bool raw) {
    int fd = g_sockFd.load();
    if (fd < 0) return "";
    struct timeval tv; tv.tv_sec = 1; tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    std::string line = raw ? (cmd + "\n") : ("CMD " + cmd + "\n");
    if (send(fd, line.c_str(), line.size(), MSG_NOSIGNAL) <= 0) {
        close(fd); g_sockFd.store(-1); return "";
    }
    std::string acc;
    char buf[4096];
    while (true) {
        ssize_t n = recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) break;
        acc.append(buf, (size_t)n);
        if (raw) {
            if (acc.find('\n') != std::string::npos) break;
        } else {
            if (acc.find(CMD_END_MARKER) != std::string::npos) break;
        }
    }
    if (acc.empty()) { close(fd); g_sockFd.store(-1); return ""; }
    if (raw) {
        size_t p = acc.find('\n');
        if (p != std::string::npos) acc = acc.substr(0, p);
        return acc;
    }
    return stripMarker(acc);
}

// function:worker_loop — the ONE thread that owns the socket, pops FIFO requests and runs each. calls: ensureConnected, runOne.
static void worker_loop() {
    while (g_running.load()) {
        ShellReq req;
        {
            std::unique_lock<std::mutex> lock(g_queueMutex);
            g_queueCv.wait(lock, []{ return !g_queue.empty() || !g_running.load(); });
            if (!g_running.load() && g_queue.empty()) return;
            req = std::move(g_queue.front());
            g_queue.pop_front();
        }
        if (!ensureConnected()) { req.promise->set_value(""); continue; }
        req.promise->set_value(runOne(req.cmd, req.raw));
    }
}

// function:sendCmdToAlmighty — enqueue a request with raw flag, block on its promise,
// return worker reply. calls: worker_loop (via condvar).
static std::string sendCmdToAlmighty(const char* cmd, bool raw) {
    auto promise = std::make_shared<std::promise<std::string>>();
    auto future = promise->get_future();
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        ShellReq r;
        r.cmd = std::string(cmd ? cmd : "");
        r.promise = promise;
        r.raw = raw;
        g_queue.push_back(std::move(r));
    }
    g_queueCv.notify_one();
    return future.get();
}

// function:streamLine — hands one text line to the Kotlin callback and frees the refs. calls: NewStringUTF, CallObjectMethod, DeleteLocalRef.
static void streamLine(JNIEnv* env, jobject cb, jmethodID inv, const std::string& text) {
    jstring js = env->NewStringUTF(text.c_str());
    jobject r = env->CallObjectMethod(cb, inv, js);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (r) env->DeleteLocalRef(r);
    env->DeleteLocalRef(js);
}

// function:Java_device_admin_Shell_nativeStream — JNI entry. own socket, no timeout, one callback per output line until the end marker. calls: connectUnix, send, recv, streamLine.
extern "C" JNIEXPORT void JNICALL
Java_device_admin_Shell_nativeStream(JNIEnv* env, jobject /*thiz*/, jstring jcmd, jobject cb) {
    const char* ccmd = env->GetStringUTFChars(jcmd, nullptr);
    std::string req = "CMD " + std::string(ccmd ? ccmd : "") + "\n";
    if (ccmd) env->ReleaseStringUTFChars(jcmd, ccmd);
    int fd = connectUnix(ALMIGHTY_SOCK);
    if (fd < 0) return;
    jclass fc = env->FindClass("kotlin/jvm/functions/Function1");
    jmethodID inv = env->GetMethodID(fc, "invoke", "(Ljava/lang/Object;)Ljava/lang/Object;");
    send(fd, req.c_str(), req.size(), MSG_NOSIGNAL);
    std::string acc;
    int pendingEmpty = 0;
    bool done = false;
    char buf[4096];
    while (!done) {
        ssize_t n = recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) break;
        acc.append(buf, (size_t)n);
        size_t p;
        while ((p = acc.find('\n')) != std::string::npos) {
            std::string one = acc.substr(0, p);
            acc.erase(0, p + 1);
            if (one == "<<CMD_END>>") { done = true; break; }
            if (one.empty()) { pendingEmpty++; continue; }
            for (; pendingEmpty > 0; pendingEmpty--) streamLine(env, cb, inv, "");
            streamLine(env, cb, inv, one);
        }
    }
    if (!done && !acc.empty()) streamLine(env, cb, inv, acc);
    close(fd);
}

// function:JNI_OnLoad — spawns the worker thread once when libShell.so loads. calls: std::thread.
extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    std::thread(worker_loop).detach();
    return JNI_VERSION_1_6;
}

// function:Java_device_admin_Shell_nativeSendCmd — JNI entry. queues cmd with
// CMD prefix, returns worker stdout. calls: sendCmdToAlmighty.
extern "C" JNIEXPORT jstring JNICALL
Java_device_admin_Shell_nativeSendCmd(JNIEnv* env, jobject /*thiz*/, jstring jcmd) {
    const char* ccmd = env->GetStringUTFChars(jcmd, nullptr);
    std::string out = sendCmdToAlmighty(ccmd, false);
    if (ccmd) env->ReleaseStringUTFChars(jcmd, ccmd);
    return env->NewStringUTF(out.c_str());
}

// function:Java_device_admin_Shell_nativeSendCmdRaw — JNI entry. queues raw line
// (no CMD prefix), returns first reply line. calls: sendCmdToAlmighty.
extern "C" JNIEXPORT jstring JNICALL
Java_device_admin_Shell_nativeSendCmdRaw(JNIEnv* env, jobject /*thiz*/, jstring jline) {
    const char* cline = env->GetStringUTFChars(jline, nullptr);
    std::string out = sendCmdToAlmighty(cline, true);
    if (cline) env->ReleaseStringUTFChars(jline, cline);
    return env->NewStringUTF(out.c_str());
}