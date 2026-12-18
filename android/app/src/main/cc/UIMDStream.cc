// UIMDStream.cc — UIMD helper lib for continuous raw video streaming.
// On load: if a VD session is already alive, rejects and exits. Else
// creates a native 1080x2460 VD session itself (via UIMD's exported
// uimd_start_session). Loops: grab latest native frame → scale down to
// the requested w/h (full frame, proportional, never cropped) → write
// raw RGBA into vd_stream → knock LocalBlaster. Returns 42 to keep
// loaded. Stops on VD session end, sends vd:cs. PC renders directly.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>
#include <time.h>
#include <atomic>
#include <string>
#include <vector>
#include <thread>
#include <chrono>
#include <mutex>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <dlfcn.h>

#define CASHMEM_SOCK_PATH   "/data/admin/SMD/command"
#define DAEMON_CMD_SOCKET   "/data/admin/LocalBlaster/command"
#define DAEMON_MSG_SOCKET   "/data/admin/LocalBlaster/message"
#define VD_OUT_BLOCK        "vd_stream"
#define STREAM_HEADER_SIZE  8


#define NATIVE_W            1080
#define NATIVE_H            2460
#define NATIVE_CAPTURE_FPS  60   // internal capture pacing only, not the PC-facing encode fps

// set once in lib_main from the run-time args ("run Stream.so <width> <fps> <bitrate>")
static int g_dstW    = 0;
static int g_dstH    = 0;
static int g_encFps  = 0;
static int g_bitrate = 0;

// exported by UIMD.cc 🔗 — weak so the .so links standalone; resolved at runtime
// via RTLD_GLOBAL when UIMD dlopens this lib.
extern "C" __attribute__((weak)) int uimd_is_session_active();
extern "C" __attribute__((weak)) int uimd_copy_latest_frame(uint8_t* dst, int cap, int* out_w, int* out_h, uint64_t* out_counter);
extern "C" __attribute__((weak)) int uimd_start_session(int w, int h, int fps);
extern "C" __attribute__((weak)) void uimd_lib_done();
extern "C" __attribute__((weak)) uint64_t uimd_get_latest_counter();
extern "C" __attribute__((weak)) void uimd_stop_session();

static std::atomic<uint32_t> g_frameId{1};
static std::atomic<bool>    g_running{true};
static void*                 g_encoder = nullptr;
static void*                 g_encoderHandle = nullptr;

// typedef:kvz_cb_t — callback signature for kvz_enc_feed, matches encoder_output_cb.
typedef void (*kvz_cb_t)(const uint8_t*, size_t, int, uint64_t, void*);
// g_kvzCreate / g_kvzFeed / g_kvzDestroy — function pointers resolved from Encoder.so at stream_loop start.
static void* (*g_kvzCreate)(int, int, int, int) = nullptr;
static int   (*g_kvzFeed)(void*, const uint8_t*, uint64_t, kvz_cb_t, void*) = nullptr;
static void  (*g_kvzDestroy)(void*) = nullptr;

// persistent mmap of vd_stream — mapped ONCE at stream start, reused per frame 🗺️
static uint8_t* g_vdOutPtr  = nullptr;
static size_t   g_vdOutSize = 0;

// persistent LocalBlaster command socket — connect once, reuse per frame 📡
static int          g_cmdSock = -1;
static std::mutex   g_cmdSockMutex;

// function:cashmem_get_fd — sends "give <name>" to CASHMEM, receives fd via SCM_RIGHTS. retries forever. calls: socket, connect, send, recvmsg.
static int cashmem_get_fd(const char* name) {
    while (true) {
        int sock = socket(AF_UNIX, SOCK_STREAM, 0);
        if (sock < 0) { sleep(3); continue; }
        struct sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, CASHMEM_SOCK_PATH, sizeof(addr.sun_path) - 1);
        if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            close(sock); sleep(3); continue;
        }
        std::string cmd = std::string("give ") + name + "\n";
        send(sock, cmd.c_str(), cmd.size(), 0);
        char textbuf[256];
        struct iovec io{};
        io.iov_base = textbuf;
        io.iov_len = sizeof(textbuf) - 1;
        char cbuf[CMSG_SPACE(sizeof(int))];
        memset(cbuf, 0, sizeof(cbuf));
        struct msghdr msg{};
        msg.msg_iov = &io;
        msg.msg_iovlen = 1;
        msg.msg_control = cbuf;
        msg.msg_controllen = sizeof(cbuf);
        ssize_t n = recvmsg(sock, &msg, 0);
        close(sock);
        if (n <= 0) { sleep(3); continue; }
        struct cmsghdr* cmsg = CMSG_FIRSTHDR(&msg);
        if (!cmsg || cmsg->cmsg_level != SOL_SOCKET || cmsg->cmsg_type != SCM_RIGHTS) {
            sleep(3); continue;
        }
        int fd = -1;
        memcpy(&fd, CMSG_DATA(cmsg), sizeof(int));
        return fd;
    }
}

// function:send_line — connects to a unix socket path, sends one line. bounded to
// 10 attempts (1s apart). returns true on success, false on failure.
// calls: socket, connect, send, close, usleep.
static bool send_line(const char* path, const std::string& line) {
    std::string msg = line + "\n";
    for (int attempt = 0; attempt < 10; attempt++) {
        int sock = socket(AF_UNIX, SOCK_STREAM, 0);
        if (sock < 0) { usleep(1000000); continue; }
        struct sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);
        if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            close(sock); usleep(1000000); continue;
        }
        ssize_t n = send(sock, msg.c_str(), msg.size(), 0);
        close(sock);
        if (n > 0) return true;
        usleep(1000000);
    }
    fprintf(stderr, "[uimdstream] send_line FAILED after 10 attempts: %s -> %s\n", path, line.c_str());
    return false;
}

// function:map_vd_out — connects to CASHMEM ONCE, mmaps vd_stream, stores the persistent pointer. calls: cashmem_get_fd, fstat, mmap.
static bool map_vd_out() {
    int fd = cashmem_get_fd(VD_OUT_BLOCK);
    if (fd < 0) return false;
    struct stat st{};
    if (fstat(fd, &st) != 0) { close(fd); return false; }
    size_t total = (size_t)st.st_size;
    void* p = mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED) return false;
    g_vdOutPtr  = (uint8_t*)p;
    g_vdOutSize = total;
    return true;
}

// function:write_vd_frame — writes one variable-length frame into the vd_stream
// byte-offset ring. entry = [frameLen][frameId][pts][fmt][flags][w][h][rgba].
// fmt=0 (raw RGBA), flags=0 (unused in raw). calls: nothing (memcpy into mapped memory).
static bool write_vd_frame(uint32_t id, uint32_t w, uint32_t h, const uint8_t* data, size_t dataLen) {
    if (!g_vdOutPtr || g_vdOutSize == 0) return false;
    uint8_t* base = g_vdOutPtr;
    size_t ringSize = g_vdOutSize - STREAM_HEADER_SIZE;
    uint8_t* ring = base + STREAM_HEADER_SIZE;
    uint64_t pts = (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    uint8_t fmt = 0;
    uint8_t flags = 0;
    uint32_t fId = id;
    uint32_t w32 = w;
    uint32_t h32 = h;
    uint32_t frameLen = 22 + (uint32_t)dataLen;
    if ((size_t)frameLen + 4 > ringSize) return false;
    uint32_t pos = 0;
    memcpy(&pos, base, sizeof(uint32_t));
    if ((size_t)pos + 4 + frameLen > ringSize) {
        if ((size_t)pos + 4 <= ringSize) {
            uint32_t sentinel = 0xFFFFFFFFu;
            memcpy(ring + pos, &sentinel, sizeof(uint32_t));
        }
        pos = 0;
    }
    memcpy(ring + pos, &frameLen, 4); pos += 4;
    memcpy(ring + pos, &fId, 4);      pos += 4;
    memcpy(ring + pos, &pts, 8);      pos += 8;
    memcpy(ring + pos, &fmt, 1);      pos += 1;
    memcpy(ring + pos, &flags, 1);    pos += 1;
    memcpy(ring + pos, &w32, 4);      pos += 4;
    memcpy(ring + pos, &h32, 4);      pos += 4;
    memcpy(ring + pos, data, dataLen); pos += dataLen;
    if (pos >= ringSize) pos = 0;
    std::atomic_thread_fence(std::memory_order_release);
    memcpy(base, &pos, 4);
    // bump vd frame counter (header bytes 4-7)
    uint32_t cnt = 0;
    memcpy(&cnt, base + 4, sizeof(uint32_t));
    cnt += 1;
    memcpy(base + 4, &cnt, sizeof(uint32_t));
    return true;
}

// function:write_vd_frame_encoded — same header as write_vd_frame, payload is compressed NAL bytes. calls: nothing.
static bool write_vd_frame_encoded(uint32_t id, uint32_t w, uint32_t h, uint64_t pts,
                                    uint8_t fmt, uint8_t flags,
                                    const uint8_t* nal, size_t nalLen) {
    if (!g_vdOutPtr || g_vdOutSize == 0) return false;
    uint8_t* base = g_vdOutPtr;
    size_t ringSize = g_vdOutSize - STREAM_HEADER_SIZE;
    uint8_t* ring = base + STREAM_HEADER_SIZE;
    uint32_t frameLen = 22 + (uint32_t)nalLen;
    if ((size_t)frameLen + 4 > ringSize) return false;
    uint32_t pos = 0;
    memcpy(&pos, base, sizeof(uint32_t));
    if ((size_t)pos + 4 + frameLen > ringSize) {
        if ((size_t)pos + 4 <= ringSize) {
            uint32_t sentinel = 0xFFFFFFFFu;
            memcpy(ring + pos, &sentinel, sizeof(uint32_t));
        }
        pos = 0;
    }
    memcpy(ring + pos, &frameLen, 4); pos += 4;
    memcpy(ring + pos, &id, 4);       pos += 4;
    memcpy(ring + pos, &pts, 8);      pos += 8;
    memcpy(ring + pos, &fmt, 1);      pos += 1;
    memcpy(ring + pos, &flags, 1);    pos += 1;
    memcpy(ring + pos, &w, 4);        pos += 4;
    memcpy(ring + pos, &h, 4);        pos += 4;
    memcpy(ring + pos, nal, nalLen);  pos += nalLen;
    if (pos >= ringSize) pos = 0;
    std::atomic_thread_fence(std::memory_order_release);
    memcpy(base, &pos, 4);
    // bump vd frame counter (header bytes 4-7)
    uint32_t cnt = 0;
    memcpy(&cnt, base + 4, sizeof(uint32_t));
    cnt += 1;
    memcpy(base + 4, &cnt, sizeof(uint32_t));
    return true;
}

// forward decl — defined below
static bool cmd_socket_send(const std::string& line);

// function:encoder_output_cb — encoder callback. user = id passed by value via
// (void*)(uintptr_t)id. writes NAL into vd_stream, then sends STREAM_SEND vd
// knock so LocalBlaster reads it immediately. calls: write_vd_frame_encoded, cmd_socket_send.
static void encoder_output_cb(const uint8_t* nal, size_t len, int isKey, uint64_t pts, void* user) {
    uint32_t id = (uint32_t)(uintptr_t)user;
    bool wrote = write_vd_frame_encoded(id, (uint32_t)g_dstW, (uint32_t)g_dstH, pts, 1, (uint8_t)(isKey ? 1 : 0), nal, len);
    if (wrote) {
        cmd_socket_send("STREAM_SEND vd");
        if ((id % 60) == 0) fprintf(stderr, "[uimdstream] frame %u %dx%d (encoded)\n", id, g_dstW, g_dstH);
    } else {
        fprintf(stderr, "[uimdstream] write_vd_frame_encoded FAILED id=%u\n", id);
    }
}

// function:cmd_socket_connect — connects to LocalBlaster command socket once, stores the fd. calls: socket, connect.
static bool cmd_socket_connect() {
    if (g_cmdSock >= 0) return true;
    int sock = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock < 0) return false;
    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, DAEMON_CMD_SOCKET, sizeof(addr.sun_path) - 1);
    if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(sock);
        return false;
    }
    std::lock_guard<std::mutex> l(g_cmdSockMutex);
    g_cmdSock = sock;
    return true;
}

// function:cmd_socket_send — sends one line on the persistent cmd socket,
// auto-reconnecting if the fd is dead, looping until all bytes sent. returns
// true on success. calls: socket, connect, send, close.
static bool cmd_socket_send(const std::string& line) {
    std::string msg = line + "\n";
    std::lock_guard<std::mutex> l(g_cmdSockMutex);
    if (g_cmdSock < 0) {
        // try inline reconnect 🩹
        int sock = socket(AF_UNIX, SOCK_STREAM, 0);
        if (sock < 0) return false;
        struct sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, DAEMON_CMD_SOCKET, sizeof(addr.sun_path) - 1);
        if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            close(sock);
            return false;
        }
        g_cmdSock = sock;
        fprintf(stderr, "[uimdstream] cmd_socket_send: reconnected\n");
    }
    size_t total = 0;
    while (total < msg.size()) {
        ssize_t n = send(g_cmdSock, msg.c_str() + total, msg.size() - total, MSG_NOSIGNAL);
        if (n <= 0) {
            close(g_cmdSock);
            g_cmdSock = -1;
            return false;
        }
        total += (size_t)n;
    }
    return true;
}

// function:reply_drain_loop — background thread. continuously recv()s on the
// cmd socket so LocalBlaster's replies never back up and block the worker.
// exits when g_running goes false. calls: recv, setsockopt.
static void reply_drain_loop() {
    char buf[256];
    int lastFd = -1;
    while (g_running.load()) {
        int fd;
        {
            std::lock_guard<std::mutex> l(g_cmdSockMutex);
            fd = g_cmdSock;
        }
        if (fd < 0) { usleep(100000); lastFd = -1; continue; }
        if (fd != lastFd) {
            struct timeval tv = {0, 100000};
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
            lastFd = fd;
        }
        ssize_t n = recv(fd, buf, sizeof(buf), 0);
        (void)n;
    }
}

// function:downscale_nearest — nearest-neighbor resize of a tight RGBA buffer
// from srcW x srcH down to dstW x dstH. Samples the WHOLE source frame
// proportionally (never crops) so the full screen stays visible, just
// smaller. calls: nothing.
static void downscale_nearest(const uint8_t* src, int srcW, int srcH,
                               uint8_t* dst, int dstW, int dstH) {
    for (int y = 0; y < dstH; y++) {
        int sy = y * srcH / dstH;
        const uint8_t* srow = src + (size_t)sy * srcW * 4;
        uint8_t* drow = dst + (size_t)y * dstW * 4;
        for (int x = 0; x < dstW; x++) {
            int sx = x * srcW / dstW;
            memcpy(drow + (size_t)x * 4, srow + (size_t)sx * 4, 4);
        }
    }
}

// function:stream_loop — background thread. grabs latest native UIMD frame,
// scales it down (full-frame, proportional) to g_dstW x g_dstH, writes raw
// frame, knocks daemon. stops on session end. calls: uimd_copy_latest_frame,
// downscale_nearest, write_vd_frame, send_line.
static void stream_loop() {
    size_t src_cap = (size_t)NATIVE_W * NATIVE_H * 4u;
    std::vector<uint8_t> src(src_cap);
    std::vector<uint8_t> dstBuf((size_t)g_dstW * g_dstH * 4u);

    // resolve Encoder.so functions — no MediaCodec, no fallback, fail cleanly if missing 🔧
    g_encoderHandle = dlopen("/data/admin/lib64/Encoder.so", RTLD_NOW);
    if (!g_encoderHandle) {
        fprintf(stderr, "[uimdstream] dlopen Encoder.so failed: %s\n", dlerror());
        g_running.store(false);
        if (uimd_stop_session) uimd_stop_session();
        if (uimd_lib_done) uimd_lib_done();
        return;
    }
    g_kvzCreate  = (void* (*)(int, int, int, int))dlsym(g_encoderHandle, "kvz_enc_create");
    g_kvzFeed    = (int   (*)(void*, const uint8_t*, uint64_t, kvz_cb_t, void*))dlsym(g_encoderHandle, "kvz_enc_feed");
    g_kvzDestroy = (void  (*)(void*))dlsym(g_encoderHandle, "kvz_enc_destroy");
    if (!g_kvzCreate || !g_kvzFeed || !g_kvzDestroy) {
        fprintf(stderr, "[uimdstream] Encoder.so missing kvz_enc_* symbols\n");
        dlclose(g_encoderHandle);
        g_encoderHandle = nullptr;
        g_running.store(false);
        if (uimd_stop_session) uimd_stop_session();
        if (uimd_lib_done) uimd_lib_done();
        return;
    }

    // connect CASHMEM once, map vd_stream once, hold it forever 🗺️
    if (!map_vd_out()) {
        fprintf(stderr, "[uimdstream] failed to map vd_stream, aborting\n");
        g_running.store(false);
        if (uimd_stop_session) uimd_stop_session();
        if (uimd_lib_done) uimd_lib_done();
        return;
    }
    // connect LocalBlaster command socket once, hold it forever 📡
    if (!cmd_socket_connect()) {
        fprintf(stderr, "[uimdstream] failed to connect daemon command socket, aborting\n");
        g_running.store(false);
        if (uimd_stop_session) uimd_stop_session();
        if (uimd_lib_done) uimd_lib_done();
        return;
    }
    // drain replies so socket buffer never fills
    std::thread(reply_drain_loop).detach();

    // create Kvazaar encoder inside Encoder.so — NULL means stream fails, no raw fallback 🔧
    g_encoder = g_kvzCreate(g_dstW, g_dstH, g_encFps, g_bitrate);
    if (!g_encoder) {
        fprintf(stderr, "[uimdstream] kvz_enc_create failed %dx%d@%dfps bitrate=%d\n",
                g_dstW, g_dstH, g_encFps, g_bitrate);
        if (g_encoderHandle) { dlclose(g_encoderHandle); g_encoderHandle = nullptr; }
        g_running.store(false);
        if (uimd_stop_session) uimd_stop_session();
        if (uimd_lib_done) uimd_lib_done();
        return;
    }
    fprintf(stderr, "[uimdstream] Encoder.so ready %dx%d@%dfps bitrate=%d (kvazaar)\n",
            g_dstW, g_dstH, g_encFps, g_bitrate);

    // announce streaming start once
    {
        char sig[128];
        snprintf(sig, sizeof(sig), "vd:cn|AA:LA|[%dx%d]:[%d]", g_dstW, g_dstH, g_encFps);
        send_line(DAEMON_MSG_SOCKET, sig);
    }

    uint64_t lastCounter = 0;
    const long long targetMs = 1000 / g_encFps;
    auto lastSend = std::chrono::steady_clock::now() - std::chrono::seconds(1);

    while (g_running.load()) {
        if (!uimd_is_session_active()) {
            fprintf(stderr, "[uimdstream] VD session ended, stopping\n");
            send_line(DAEMON_MSG_SOCKET, "vd:cs|AA:LA|");
            break;
        }

        // cheap counter check — skip the expensive 10MB copy if no new frame yet
        uint64_t curCounter = uimd_get_latest_counter ? uimd_get_latest_counter() : 0;
        if (curCounter == lastCounter) {
            usleep(5000);
            continue;
        }

        int sw = 0, sh = 0;
        uint64_t counter = 0;
        int ok = uimd_copy_latest_frame(src.data(), (int)src_cap, &sw, &sh, &counter);
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastSend).count();

        if (ok && counter != lastCounter && elapsed >= targetMs) {
            uint32_t id = g_frameId.fetch_add(1);
            downscale_nearest(src.data(), sw, sh, dstBuf.data(), g_dstW, g_dstH);
            uint64_t ptsUs = (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(
                now.time_since_epoch()).count();
            {
                // id passed by value through void* — survives async callback
                int fed = g_kvzFeed(g_encoder, dstBuf.data(), ptsUs, encoder_output_cb, (void*)(uintptr_t)id);
                if (!fed) {
                    fprintf(stderr, "[uimdstream] kvz_enc_feed failed id=%u\n", id);
                }
                // note: STREAM_SEND vd knock is sent inside encoder_output_cb after write
            }
            lastCounter = counter;
            lastSend = now;
        }
        usleep(5000);
    }

    g_running.store(false);
    if (g_encoder && g_kvzDestroy) {
        g_kvzDestroy(g_encoder);
        g_encoder = nullptr;
    }
    if (g_encoderHandle) { dlclose(g_encoderHandle); g_encoderHandle = nullptr; }
    {
        std::lock_guard<std::mutex> l(g_cmdSockMutex);
        if (g_cmdSock >= 0) { close(g_cmdSock); g_cmdSock = -1; }
    }
    fprintf(stderr, "[uimdstream] stopped\n");

    // tell UIMD our background thread is truly done now, so it can clear
    // the run-tracker and auto-load whatever's next in the queue 🔓
    if (uimd_lib_done) uimd_lib_done();
}

// function:lib_main — rejects if a VD session is already alive. else parses
// "<width> <fps>" from argv, creates the native 1080x2460 VD session itself,
// then spawns the stream thread. returns 42 to keep loaded. calls:
// uimd_is_session_active, uimd_start_session, std::thread.
extern "C" int lib_main(int argc, char** argv) {
    if (uimd_is_session_active()) {
        fprintf(stderr, "[uimdstream] virtual display alive\n");
        return -1;
    }

    // reset static state — this lib is NOT dlclosed between runs, so
    // g_running/g_frameId survive from previous stream_loop exit 🔁
    g_running.store(true);
    g_frameId.store(1);

    if (argc != 4) {
        fprintf(stderr, "[uimdstream] usage: run Stream.so <width> <fps> <bitrate>\n");
        return -1;
    }
    int w = atoi(argv[1]);
    int fps = atoi(argv[2]);
    int br = atoi(argv[3]);
    if (w < 16 || w > 4320 || fps < 1 || fps > 240) {
        fprintf(stderr, "[uimdstream] range: width 16-4320, fps 1-240\n");
        return -1;
    }
    if (br < 100000 || br > 200000000) {
        fprintf(stderr, "[uimdstream] range: bitrate 100000-200000000\n");
        return -1;
    }
    // preserve native aspect exactly AND both dims multiples of 8.
    // gcd(NATIVE_W, NATIVE_H) reduces to unitW:unitH (18:41).
    // smallest k making unitW*k and unitH*k both mult-8 is the granularity.
    // pick largest multiple of k where unitW*multiple <= requested width.
    {
        int a = NATIVE_W, b = NATIVE_H;
        while (b) { int t = b; b = a % b; a = t; }
        int unitW = NATIVE_W / a;
        int unitH = NATIVE_H / a;
        int k = 1;
        while ((unitW * k) % 8 != 0 || (unitH * k) % 8 != 0) k++;
        int multiple = (w / unitW) / k * k;
        if (multiple < k) multiple = k;
        g_dstW = unitW * multiple;
        g_dstH = unitH * multiple;
    }
    g_encFps  = fps;
    g_bitrate = br;
    fprintf(stderr, "[uimdstream] requested %d wide @%dfps -> using %dx%d (aspect-locked, mult of 8)\n",
            w, fps, g_dstW, g_dstH);

    if (!uimd_start_session) {
        fprintf(stderr, "[uimdstream] uimd_start_session symbol missing\n");
        return -1;
    }
    if (!uimd_start_session(NATIVE_W, NATIVE_H, NATIVE_CAPTURE_FPS)) {
        fprintf(stderr, "[uimdstream] failed to start native VD session\n");
        return -1;
    }

    std::thread(stream_loop).detach();
    return 42;
}