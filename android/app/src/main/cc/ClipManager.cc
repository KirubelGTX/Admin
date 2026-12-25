// ClipManager.cc — standalone clipboard bridge (no JNI, no Java).
// Phone→PC: reads lines from /data/admin/clipboard/syssoc, sends each via LocalBlaster.
// PC→Phone: listens FRAME_ARRIVED on LocalBlaster, grabs frame, writes it to syssoc.
// Echo guard: remembers last text sent from PC, skips it when it comes back.
// All sockets retry every 3s on connect/disconnect. Started from constructor.
#include <string>
#include <cstring>
#include <cstdint>
#include <thread>
#include <mutex>
#include <atomic>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <android/log.h>

#define TAG "ClipManager"
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

#define DAEMON_CMD_SOCKET "/data/admin/LocalBlaster/command"
#define CASHMEM_SOCKET    "/data/admin/SMD/command"
#define CLIP_IN_BLOCK     "clip_stream_in"
#define STREAM_HEADER_SIZE 8

// persistent command socket — shared by listener loop + send knock 📡
static std::atomic<int> g_cmdSock{-1};
static std::mutex       g_cmdMutex;

// persistent syssoc socket — bridges to cliphook.c in system_server
static std::atomic<int> g_syssocSock{-1};
static std::mutex       g_syssocWriteMutex;

// echo guard — last text received from PC (skip when it loops back via syssoc)
static std::string g_lastPcText;
static std::mutex  g_lastPcMutex;

// running frame id counter for outgoing clipboard frames
static std::atomic<uint32_t> g_clipFrameId{0};

// persistent mmaps — mapped once after CASHMEM connect, cleared on disconnect 🗺️
static uint8_t* g_clipOutPtr  = nullptr;
static size_t   g_clipOutSize = 0;
static uint8_t* g_clipInPtr   = nullptr;
static size_t   g_clipInSize  = 0;
static std::mutex g_mapMutex;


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
// requests clip_stream + clip_stream_in fds, mmaps both, stays on socket forever.
// on disconnect unmaps both and retries every 3s. calls: cashmem_request_fd,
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

        uint8_t* clipOutPtr = nullptr; size_t clipOutSize = 0;
        uint8_t* clipInPtr  = nullptr; size_t clipInSize  = 0;

        // retry until we get valid mapped fd for clip_stream 🔁
        while (true) {
            int clipOutFd = cashmem_request_fd(sock, "clip_stream");
            if (clipOutFd >= 0 && cashmem_mmap_block(clipOutFd, &clipOutPtr, &clipOutSize)) {
                if (clipOutSize >= STREAM_HEADER_SIZE) {
                    LOGD("cashmem_loop: clip_stream mapped successfully ✅");
                    break;
                }
                munmap(clipOutPtr, clipOutSize);
                clipOutPtr = nullptr;
            }
            LOGE("cashmem_loop: clip_stream fd/mmap failed, retrying in 3s 💀");
            sleep(3);
        }

        // retry until we get valid mapped fd for clip_stream_in 🔁
        while (true) {
            int clipInFd = cashmem_request_fd(sock, CLIP_IN_BLOCK);
            if (clipInFd >= 0 && cashmem_mmap_block(clipInFd, &clipInPtr, &clipInSize)) {
                if (clipInSize >= STREAM_HEADER_SIZE) {
                    LOGD("cashmem_loop: clip_stream_in mapped successfully ✅");
                    break;
                }
                munmap(clipInPtr, clipInSize);
                clipInPtr = nullptr;
            }
            LOGE("cashmem_loop: clip_stream_in fd/mmap failed, retrying in 3s 💀");
            sleep(3);
        }

        {
            std::lock_guard<std::mutex> lock(g_mapMutex);
            g_clipOutPtr  = clipOutPtr;  g_clipOutSize  = clipOutSize;
            g_clipInPtr   = clipInPtr;   g_clipInSize   = clipInSize;
        }
        LOGD("cashmem_loop: clip_stream + clip_stream_in mapped ✅");

        // stay on socket — recv returns 0 when CASHMEM dies 💀
        char drain[64];
        while (recv(sock, drain, sizeof(drain), 0) > 0) {}

        LOGD("cashmem_loop: CASHMEM died, unmapping and retrying 💀");
        {
            std::lock_guard<std::mutex> lock(g_mapMutex);
            if (g_clipOutPtr) { munmap(g_clipOutPtr, g_clipOutSize); g_clipOutPtr = nullptr; }
            if (g_clipInPtr)  { munmap(g_clipInPtr,  g_clipInSize);  g_clipInPtr  = nullptr; }
        }
        close(sock);
        sleep(3);
    }
}

// function:grab_clip_frame — mmaps clip_stream_in, walks the ring looking for
// a frame whose first 4 bytes match expectedId, returns the raw text after
// stripping the id prefix. returns empty string if not found. calls: cashmem_get_fd.
static std::string grab_clip_frame(uint32_t expectedId) {
    std::lock_guard<std::mutex> lock(g_mapMutex);
    if (!g_clipInPtr || g_clipInSize == 0) {
        LOGE("grab_clip_frame: clip_stream_in not mapped yet");
        return "";
    }

    uint8_t* base     = g_clipInPtr;
    size_t   ringSize = g_clipInSize - STREAM_HEADER_SIZE;
    uint8_t* ring     = base + STREAM_HEADER_SIZE;

    uint32_t writePos = 0;
    memcpy(&writePos, base, sizeof(uint32_t));

    std::string result;
    uint32_t pos = 0;
    while (pos != writePos) {
        if (pos + 4 > ringSize) { pos = 0; if (pos == writePos) break; }
        uint32_t frameLen = 0;
        memcpy(&frameLen, ring + pos, sizeof(uint32_t));
        if (frameLen == 0 || frameLen > ringSize) break;
        pos += 4;
        if (pos + frameLen > ringSize) pos = 0;
        if (frameLen >= 4) {
            uint32_t thisId = 0;
            memcpy(&thisId, ring + pos, sizeof(uint32_t));
            if (thisId == expectedId) {
                result.assign((const char*)(ring + pos + 4), frameLen - 4);
            }
        }
        pos += frameLen;
        if (pos >= ringSize) pos = 0;
    }
    return result;
}

// function:clip_listener_loop — connects to LocalBlaster command socket,
// stays alive forever reading FRAME_ARRIVED: clip <id> lines, grabs frame
// from CASHMEM and forwards to Kotlin. also stores socket in g_cmdSock so
// send_clip_frame can reuse the same connection. retries every 3s on disconnect.
// calls: cashmem_get_fd, grab_clip_frame, notifyKotlin.
static void clip_listener_loop() {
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

        LOGD("clip_listener_loop: connected to LocalBlaster command socket ✅");
        {
            std::lock_guard<std::mutex> lock(g_cmdMutex);
            g_cmdSock.store(sock);
        }

        std::string buffer;
        char buf[512];
        while (true) {
            ssize_t n = recv(sock, buf, sizeof(buf), 0);
            if (n <= 0) break; // disconnected 💀
            buffer.append(buf, n);

            size_t nl;
            while ((nl = buffer.find('\n')) != std::string::npos) {
                std::string line = buffer.substr(0, nl);
                buffer.erase(0, nl + 1);

                const std::string prefix = "FRAME_ARRIVED: clip ";
                if (line.find(prefix) != std::string::npos) {
                    std::string afterPrefix = line.substr(line.find(prefix) + prefix.size());
                    std::string idStr;
                    for (char c : afterPrefix) if (c >= '0' && c <= '9') idStr += c;
                    if (idStr.empty()) continue;

                    uint32_t frameId = (uint32_t)strtoul(idStr.c_str(), nullptr, 10);
                    LOGD("clip_listener_loop: clip detected id=%s", idStr.c_str());

                    std::string text = grab_clip_frame(frameId);
                    if (text.empty()) {
                        LOGE("clip_listener_loop: frame %u not found in ring", frameId);
                        continue;
                    }
                    {
                        std::lock_guard<std::mutex> lk(g_lastPcMutex);
                        g_lastPcText = text;
                    }
                    {
                        std::lock_guard<std::mutex> lk(g_syssocWriteMutex);
                        int ss = g_syssocSock.load();
                        if (ss >= 0) {
                            uint32_t len = (uint32_t)text.size();
                            std::string packet((const char*)&len, sizeof(len));
                            packet += text;
                            size_t done = 0;
                            while (done < packet.size()) {
                                ssize_t w = send(ss, packet.data() + done, packet.size() - done, MSG_NOSIGNAL);
                                if (w <= 0) { LOGE("clip_listener_loop: syssoc write failed"); break; }
                                done += (size_t)w;
                            }
                        } else {
                            LOGE("clip_listener_loop: syssoc not connected, dropping");
                        }
                    }
                }
            }
        }

        // disconnected — clear socket, retry
        LOGD("clip_listener_loop: disconnected, retrying in 3s");
        {
            std::lock_guard<std::mutex> lock(g_cmdMutex);
            g_cmdSock.store(-1);
        }
        close(sock);
        sleep(3);
    }
}

// function:send_clip_frame — writes [4-byte frameLen][4-byte frameId][raw bytes]
// into clip_stream ring via CASHMEM, then knocks LocalBlaster via persistent
// cmd socket (same one clip_listener_loop holds). waits 3s if socket not ready.
// calls: cashmem_get_fd.
static bool send_clip_frame(const std::string& text) {
    uint32_t frameId = ++g_clipFrameId;

    {
        std::lock_guard<std::mutex> lock(g_mapMutex);
        if (!g_clipOutPtr || g_clipOutSize == 0) {
            LOGE("send_clip_frame: clip_stream not mapped yet, dropping");
            return false;
        }

        uint8_t* base     = g_clipOutPtr;
        size_t   ringSize = g_clipOutSize - STREAM_HEADER_SIZE;
        uint8_t* ring     = base + STREAM_HEADER_SIZE;

        uint32_t frameLen = (uint32_t)(4 + text.size());

        if ((size_t)frameLen + 4 > ringSize) {
            LOGE("send_clip_frame: payload too big for clip_stream block");
            return false;
        }

        uint32_t pos = 0;
        memcpy(&pos, base, sizeof(uint32_t));

        if (pos + 4 > ringSize) pos = 0;
        memcpy(ring + pos, &frameLen, sizeof(uint32_t));
        pos += 4;

        if (pos + frameLen > ringSize) pos = 0;
        memcpy(ring + pos, &frameId, sizeof(uint32_t));
        memcpy(ring + pos + 4, text.data(), text.size());
        pos += frameLen;
        if (pos >= ringSize) pos = 0;

        memcpy(base, &pos, sizeof(uint32_t));
    }

    // knock via persistent cmd socket 📡 — never block caller, listener reconnects in bg
    const char* cmd = "STREAM_SEND clip\n";
    bool knocked = false;
    {
        std::lock_guard<std::mutex> lock(g_cmdMutex);
        int sock = g_cmdSock.load();
        if (sock >= 0) {
            ssize_t n = send(sock, cmd, strlen(cmd), 0);
            if (n > 0) knocked = true;
        }
    }

    if (!knocked) {
        LOGE("send_clip_frame: cmd socket not ready, dropping knock for frame %u", frameId);
        return false;
    }

    LOGD("send_clip_frame: sent frame id=%u size=%zu", frameId, text.size());
    return true;
}

// function:syssoc_loop — connects to cliphook.c syssoc socket, reads lines,
// skips echo of PC text, otherwise forwards via send_clip_frame. retries 3s.
// calls: send_clip_frame.
static void syssoc_loop() {
    while (true) {
        int sock = socket(AF_UNIX, SOCK_STREAM, 0);
        if (sock < 0) { sleep(3); continue; }

        struct sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, "/data/admin/clipboard/syssoc", sizeof(addr.sun_path) - 1);

        while (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            close(sock);
            sleep(3);
            sock = socket(AF_UNIX, SOCK_STREAM, 0);
            if (sock < 0) { sock = -1; break; }
        }
        if (sock < 0) { sleep(3); continue; }

        LOGD("syssoc_loop: connected ✅");
        g_syssocSock.store(sock);

        std::string buffer;
        char buf[1024];
        while (true) {
            ssize_t n = recv(sock, buf, sizeof(buf), 0);
            if (n <= 0) break;
            buffer.append(buf, n);
            size_t nl;
            while ((nl = buffer.find('\n')) != std::string::npos) {
                std::string line = buffer.substr(0, nl);
                buffer.erase(0, nl + 1);
                if (line.empty()) continue;
                bool skip = false;
                {
                    std::lock_guard<std::mutex> lk(g_lastPcMutex);
                    if (line == g_lastPcText) { skip = true; g_lastPcText.clear(); }
                }
                if (skip) { LOGD("syssoc_loop: echo skipped"); continue; }
                send_clip_frame(line);
            }
        }

        LOGD("syssoc_loop: disconnected, retrying 3s");
        g_syssocSock.store(-1);
        close(sock);
        sleep(3);
    }
}

// function:main — starts all three threads then sleeps forever. calls: std::thread.
int main() {
    std::thread(clip_listener_loop).detach();
    std::thread(cashmem_loop).detach();
    std::thread(syssoc_loop).detach();
    LOGD("main: all threads started ✅");
    while (true) sleep(3600);
    return 0;
}