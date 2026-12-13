// main.cc — GestureEngine helper lib entry (one-shot).
// Grabs the "GestureArray" CASHMEM block, mmaps it, reads
// [uint32 count][uint32 pad][int32 x0 y0][int32 x1 y1]..., classifies
// the whole stroke, writes label to /sdcard/admin/GestureEngine/result.txt
// and stderr. Returns 0 so UIMD unloads + moves on. 🖐️
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>
#include <string>
#include <vector>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/mman.h>
#include <sys/stat.h>

#include "Classifier.h"

#define CASHMEM_SOCK_PATH "/data/admin/SMD/command"
#define BLOCK_NAME        "GestureArray"
#define OUT_DIR           "/sdcard/admin/GestureEngine"
#define OUT_PATH          "/sdcard/admin/GestureEngine/result.txt"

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
        io.iov_len  = sizeof(textbuf) - 1;
        char cbuf[CMSG_SPACE(sizeof(int))];
        memset(cbuf, 0, sizeof(cbuf));
        struct msghdr msg{};
        msg.msg_iov        = &io;
        msg.msg_iovlen     = 1;
        msg.msg_control    = cbuf;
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

// function:gesture_classify_ptr — parses a mapped GestureArray buffer (count + int32 x,y pairs), runs full classifier, returns label as a static const char*. no file IO, no mmap, no fd. calls: gClassifyFull.
extern "C" const char* gesture_classify_ptr(const uint8_t* base, size_t total) {
    static char out[256];
    out[0] = '\0';
    if (!base || total < 8) return out;
    uint32_t count = 0;
    memcpy(&count, base, 4);
    if (count == 0) return out;
    if (total < 8 + (size_t)count * 8) return out;
    std::vector<GPoint> pts;
    pts.reserve(count);
    const uint8_t* cur = base + 8;
    for (uint32_t i = 0; i < count; i++) {
        int32_t x = 0, y = 0;
        memcpy(&x, cur, 4); cur += 4;
        memcpy(&y, cur, 4); cur += 4;
        pts.push_back({ (int)x, (int)y });
    }
    std::string label = gClassifyFull(pts);
    snprintf(out, sizeof(out), "%s", label.c_str());
    return out;
}

// function:lib_main — map GestureArray, read points, classify, write result, return 0. calls: cashmem_get_fd, gClassifyFull.
extern "C" int lib_main(int argc, char** argv) {
    (void)argc; (void)argv;

    int fd = cashmem_get_fd(BLOCK_NAME);
    if (fd < 0) {
        fprintf(stderr, "[GestureEngine] failed to get block fd\n");
        return -1;
    }

    struct stat st{};
    if (fstat(fd, &st) != 0) { close(fd); return -1; }
    size_t total = (size_t)st.st_size;

    void* p = mmap(nullptr, total, PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED) {
        fprintf(stderr, "[GestureEngine] mmap failed\n");
        return -1;
    }
    const uint8_t* base = (const uint8_t*)p;

    if (total < 8) {
        fprintf(stderr, "[GestureEngine] block too small\n");
        munmap(p, total);
        return -1;
    }

    uint32_t count = 0;
    memcpy(&count, base, 4);
    if (count == 0) {
        fprintf(stderr, "[GestureEngine] empty gesture\n");
        munmap(p, total);
        return -1;
    }

    size_t need = 8 + (size_t)count * 8;
    if (need > total) {
        fprintf(stderr, "[GestureEngine] block too small for %u points\n", count);
        munmap(p, total);
        return -1;
    }

    std::vector<GPoint> pts;
    pts.reserve(count);
    const uint8_t* cur = base + 8;
    for (uint32_t i = 0; i < count; i++) {
        int32_t x = 0, y = 0;
        memcpy(&x, cur, 4); cur += 4;
        memcpy(&y, cur, 4); cur += 4;
        pts.push_back({ (int)x, (int)y });
    }
    munmap(p, total);

    std::vector<GSegment> segs = gExtractSegments(pts);
    std::string label = gClassifySegments(segs);

    mkdir(OUT_DIR, 0777);
    FILE* out = fopen(OUT_PATH, "w");
    if (out) {
        fprintf(out, "%s\n", label.c_str());
        for (const auto& s : segs) {
            fprintf(out, "  %s (%d,%d)->(%d,%d) len=%.0f\n",
                    gDirName(s.dir), s.start.x, s.start.y,
                    s.end.x, s.end.y, s.length);
        }
        fclose(out);
        chmod(OUT_PATH, 0666);
    }

    fprintf(stderr, "[GestureEngine] points=%u label=%s\n",
            (unsigned)pts.size(), label.c_str());
    for (const auto& s : segs) {
        fprintf(stderr, "  %s (%d,%d)->(%d,%d) len=%.0f\n",
                gDirName(s.dir), s.start.x, s.start.y,
                s.end.x, s.end.y, s.length);
    }
    return 0;
}