// PatternScreen.cc — UIMD helper lib (record mode).
// Draws blurred image + 4 dark panels + "Draw your pattern" to fb0, freezes SF,
// hyjackalls TouchServer to own socket. Buffers one stroke (T_DOWN→T_UP),
// strips first x:y, checks all points land in same box (else drop).
// Box1/2/outside → drop. Box3 → classify via GestureEngine.so, write label
// to <path>, exit. Box4 → exit. Auth modes not built yet.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>
#include <signal.h>
#include <errno.h>
#include <dlfcn.h>
#include <vector>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <linux/fb.h>
#include <cmath>
#include <string>
#include <atomic>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/select.h>

#define NANOSVG_IMPLEMENTATION
#include "nanosvg/nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvg/nanosvgrast.h"

#define FB_DEVICE     "/dev/graphics/fb0"
#define SRC_PATH      "/sdcard/image.raw"
#define STRIDE        1088
#define SCREEN_H      2460
#define FB_SIZE       ((size_t)STRIDE * SCREEN_H * 4)
#define BLUR_RADIUS   45
#define BLUR_PASSES   4
#define RECT_ALPHA    102  // 0-255 black overlay opacity, 102 = 40%
#define FONT_PATH     "/system/fonts/Roboto-Regular.ttf"
#define FONT_PX       72
#define TEST_SENTENCE "Draw your pattern"
#define TEXT_WRONG    "wrong pattern"
#define TEXT_LOCKED   "Device locked no way to escape"
#define TEXT_AGAIN    "draw it again please"
#define TEXT_FINAL    "saved,draw final confirmation please"
#define TEXT_NOTSAME  "pattern is not same start again"
#define FONT_SO       "/data/admin/lib64/FontEngine.so"
#define GESTURE_SO    "/data/admin/lib64/GestureEngine.so"
#define PATTERN_SOCK_PATH "/data/admin/UIMD/PatternScreen"
#define TOUCHSERVER_PATH  "/data/admin/TouchServer/command"
#define CASHMEM_SOCK_PATH "/data/admin/SMD/command"
#define GESTURE_BLOCK_NAME "GestureArray"
#define BOX_RADIUS    50
#define BLK_X0        374
#define BLK_Y0        220
#define BLK_X1        714
#define BLK_Y1        570
#define TOP_X0        94
#define TOP_Y0        659
#define TOP_X1        976
#define TOP_Y1        843
#define MID_X0        40
#define MID_Y0        1230
#define MID_X1        1048
#define MID_Y1        1933
#define SMALL_X0      291
#define SMALL_Y0      2108
#define SMALL_X1      797
#define SMALL_Y1      2284

// typedef:font_draw_text_fn — signature of FontEngine's exported function.
typedef int (*font_draw_text_fn)(
    const char*, int, const char*, int, int, int,
    uint8_t*, int, int, int, int, int, int);

// function:box_blur_h — single horizontal box-blur pass with running sum. calls: none.
static void box_blur_h(const uint8_t* src, uint8_t* dst, int w, int h, int radius) {
    int diam = radius * 2 + 1;
    for (int y = 0; y < h; y++) {
        const uint8_t* row = src + (size_t)y * w * 4;
        uint8_t* out = dst + (size_t)y * w * 4;
        int sr = 0, sg = 0, sb = 0, sa = 0;
        for (int i = -radius; i <= radius; i++) {
            int x = i < 0 ? 0 : (i >= w ? w - 1 : i);
            sr += row[x*4+0]; sg += row[x*4+1]; sb += row[x*4+2]; sa += row[x*4+3];
        }
        for (int x = 0; x < w; x++) {
            out[x*4+0] = (uint8_t)(sr / diam);
            out[x*4+1] = (uint8_t)(sg / diam);
            out[x*4+2] = (uint8_t)(sb / diam);
            out[x*4+3] = (uint8_t)(sa / diam);
            int ox = x - radius; if (ox < 0) ox = 0;
            int ix = x + radius + 1; if (ix >= w) ix = w - 1;
            sr += row[ix*4+0] - row[ox*4+0];
            sg += row[ix*4+1] - row[ox*4+1];
            sb += row[ix*4+2] - row[ox*4+2];
            sa += row[ix*4+3] - row[ox*4+3];
        }
    }
}

// function:box_blur_v — single vertical box-blur pass with running sum. calls: none.
static void box_blur_v(const uint8_t* src, uint8_t* dst, int w, int h, int radius) {
    int diam = radius * 2 + 1;
    for (int x = 0; x < w; x++) {
        int sr = 0, sg = 0, sb = 0, sa = 0;
        for (int i = -radius; i <= radius; i++) {
            int y = i < 0 ? 0 : (i >= h ? h - 1 : i);
            const uint8_t* p = src + ((size_t)y * w + x) * 4;
            sr += p[0]; sg += p[1]; sb += p[2]; sa += p[3];
        }
        for (int y = 0; y < h; y++) {
            uint8_t* o = dst + ((size_t)y * w + x) * 4;
            o[0] = (uint8_t)(sr / diam);
            o[1] = (uint8_t)(sg / diam);
            o[2] = (uint8_t)(sb / diam);
            o[3] = (uint8_t)(sa / diam);
            int oy = y - radius; if (oy < 0) oy = 0;
            int iy = y + radius + 1; if (iy >= h) iy = h - 1;
            const uint8_t* po = src + ((size_t)oy * w + x) * 4;
            const uint8_t* pi = src + ((size_t)iy * w + x) * 4;
            sr += pi[0] - po[0];
            sg += pi[1] - po[1];
            sb += pi[2] - po[2];
            sa += pi[3] - po[3];
        }
    }
}

// function:glass_blur — runs BLUR_PASSES of H+V box blur to approximate gaussian. calls: box_blur_h, box_blur_v.
static void glass_blur(uint8_t* buf, int w, int h, int radius) {
    std::vector<uint8_t> tmp((size_t)w * h * 4);
    for (int pass = 0; pass < BLUR_PASSES; pass++) {
        box_blur_h(buf, tmp.data(), w, h, radius);
        box_blur_v(tmp.data(), buf, w, h, radius);
    }
}

// typedef:ion_user_handle_t — kernel ion opaque handle, same width as int.
typedef int ion_user_handle_t;

// struct:IonAllocationData — matches uapi/mtk_ion/ion.h, used with ION_IOC_ALLOC.
struct IonAllocationData { size_t len; size_t align; unsigned int heap_id_mask; unsigned int flags; ion_user_handle_t handle; };
// struct:IonFdData — handle<->fd pair, used with ION_IOC_MAP and ION_IOC_SYNC.
struct IonFdData { ion_user_handle_t handle; int fd; };

#define ION_DEVICE_PATH     "/dev/ion"
#define ION_IOC_ALLOC_      _IOWR('I', 0, struct IonAllocationData)
#define ION_IOC_MAP_        _IOWR('I', 2, struct IonFdData)
#define ION_IOC_SYNC_       _IOWR('I', 7, struct IonFdData)
#define ION_HEAP_MM_MASK_   (1u << 10)

// statics:g_ionFd/g_ionBufFd/g_ionMap/g_ionMapSize — live ion buffer used while frozen; its fd is fed to /proc/frameblocker_srcfd.
static int      g_ionFd      = -1;
static int      g_ionBufFd   = -1;
static void*    g_ionMap     = nullptr;
static size_t   g_ionMapSize = 0;

// function:ionAllocFrame — opens /dev/ion, allocs size from heap 10 (multimedia), gets an fd, mmaps. returns buffer fd or -1. calls: open, ioctl, mmap.
static int ionAllocFrame(size_t size) {
    int devfd = open(ION_DEVICE_PATH, O_RDWR);
    if (devfd < 0) return -1;

    struct IonAllocationData alloc = {};
    alloc.len = size;
    alloc.heap_id_mask = ION_HEAP_MM_MASK_;
    if (ioctl(devfd, ION_IOC_ALLOC_, &alloc) != 0) { close(devfd); return -1; }

    struct IonFdData fdData = {};
    fdData.handle = alloc.handle;
    if (ioctl(devfd, ION_IOC_MAP_, &fdData) != 0) { close(devfd); return -1; }

    void* p = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fdData.fd, 0);
    if (p == MAP_FAILED) { close(fdData.fd); close(devfd); return -1; }

    g_ionFd = devfd;
    g_ionMap = p;
    g_ionMapSize = size;
    return fdData.fd;
}

// function:writeProcInt — writes one integer as ASCII line to a /proc path. calls: open, write, close.
static void writeProcInt(const char* path, int value) {
    char buf[16];
    int n = snprintf(buf, sizeof(buf), "%d\n", value);
    int fd = open(path, O_WRONLY);
    if (fd >= 0) { write(fd, buf, n); close(fd); }
}

// function:freeze_sf — loads FrameBlocker.ko via ModHelper if missing, allocs ion buffer, feeds fd to /proc/frameblocker_srcfd, writes "1" to /proc/frameblocker. calls: access, system, usleep, ionAllocFrame, writeProcInt.
static void freeze_sf(size_t frameSize) {
    if (access("/proc/frameblocker", F_OK) != 0) {
        system("/data/admin/daemons/ModHelper load /data/admin/modules/FrameBlocker.ko");
        usleep(200000);
        system("echo \"RESTART Launcher\" | nc -U /data/admin/almighty/su");
        _exit(0);
    }
    g_ionBufFd = ionAllocFrame(frameSize);
    if (g_ionBufFd < 0) return;
    writeProcInt("/proc/frameblocker_srcfd", g_ionBufFd);
    usleep(50000);
    writeProcInt("/proc/frameblocker", 1);
    usleep(100000);
}

// function:unfreeze_sf — writes "0" to /proc/frameblocker, clears module's fd hold via -1 to srcfd, unmaps and closes the ion buffer. calls: writeProcInt, munmap, close.
static void unfreeze_sf() {
    writeProcInt("/proc/frameblocker", 0);
    writeProcInt("/proc/frameblocker_srcfd", -1);
    if (g_ionMap) { munmap(g_ionMap, g_ionMapSize); g_ionMap = nullptr; g_ionMapSize = 0; }
    if (g_ionBufFd >= 0) { close(g_ionBufFd); g_ionBufFd = -1; }
    if (g_ionFd >= 0) { close(g_ionFd); g_ionFd = -1; }
}

// function:read_image_raw — reads SRC_PATH fully into a malloc'd buffer. returns buf and sets out_size. calls: fopen, fseek, ftell, fread, fclose.
static uint8_t* read_image_raw(size_t* out_size) {
    FILE* f = fopen(SRC_PATH, "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return nullptr; }
    uint8_t* buf = (uint8_t*)malloc((size_t)sz);
    if (!buf) { fclose(f); return nullptr; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf); fclose(f); return nullptr;
    }
    fclose(f);
    *out_size = (size_t)sz;
    return buf;
}

// function:fit_to_stride — clears dst to black, guesses src width from byte size, then scales nearest-neighbor into STRIDE x SCREEN_H (aspect preserved, centered, letterboxed). calls: memset, memcpy.
static void fit_to_stride(const uint8_t* src, size_t srcSize, uint8_t* dst) {
    memset(dst, 0, (size_t)STRIDE * SCREEN_H * 4);
    if (!src || srcSize < 4) return;

    static const int kCandidates[] = {
        1080, 1088, 720, 1440, 540, 1920, 2560, 3840, 2160,
        800, 1024, 1200, 1280, 480, 640, 1600, 3200
    };
    int srcW = 0;
    int srcH = 0;

    for (size_t i = 0; i < sizeof(kCandidates) / sizeof(kCandidates[0]); i++) {
        int w = kCandidates[i];
        size_t rowBytes = (size_t)w * 4;
        if (srcSize % rowBytes != 0) continue;
        size_t h = srcSize / rowBytes;
        if (h < 100 || h > 4000) continue;
        srcW = w;
        srcH = (int)h;
        break;
    }

    if (srcW == 0) {
        for (int w = 100; w <= 2000; w++) {
            size_t rowBytes = (size_t)w * 4;
            if (srcSize % rowBytes != 0) continue;
            size_t h = srcSize / rowBytes;
            if (h < 100 || h > 4000) continue;
            srcW = w;
            srcH = (int)h;
            break;
        }
    }

    if (srcW == 0) {
        srcW = 1080;
        srcH = (int)(srcSize / ((size_t)1080 * 4));
        if (srcH < 1) return;
    }

    fprintf(stderr, "[PatternScreen] fit_to_stride: src=%dx%d -> %dx%d\n",
            srcW, srcH, STRIDE, SCREEN_H);

    float scaleW = (float)STRIDE   / (float)srcW;
    float scaleH = (float)SCREEN_H / (float)srcH;
    float scale  = (scaleW < scaleH) ? scaleW : scaleH;

    int outW = (int)(srcW * scale);
    int outH = (int)(srcH * scale);
    if (outW < 1) outW = 1;
    if (outH < 1) outH = 1;
    if (outW > STRIDE)   outW = STRIDE;
    if (outH > SCREEN_H) outH = SCREEN_H;

    int offX = (STRIDE   - outW) / 2;
    int offY = (SCREEN_H - outH) / 2;

    for (int y = 0; y < outH; y++) {
        int sy = (int)((long long)y * srcH / outH);
        if (sy >= srcH) sy = srcH - 1;
        const uint8_t* srow = src + (size_t)sy * srcW * 4;
        uint8_t*       drow = dst + ((size_t)(offY + y) * STRIDE + offX) * 4;
        for (int x = 0; x < outW; x++) {
            int sx = (int)((long long)x * srcW / outW);
            if (sx >= srcW) sx = srcW - 1;
            memcpy(drow + (size_t)x * 4, srow + (size_t)sx * 4, 4);
        }
    }
}

// function:display_to_fb0 — writes frame into the active buffer: our ion hole if one is allocated, else legacy fb0 mmap+copy+pan. calls: memcpy, open, ioctl, mmap, munmap, close.
static bool display_to_fb0(const uint8_t* pixels, size_t size) {
    if (g_ionMap && g_ionMapSize > 0) {
        memcpy(g_ionMap, pixels, size > g_ionMapSize ? g_ionMapSize : size);
        system("service call SurfaceFlinger 1008 i32 1");
        return true;
    }

    int fb = open(FB_DEVICE, O_RDWR);
    if (fb < 0) return false;
    struct fb_var_screeninfo vinfo;
    ioctl(fb, FBIOGET_VSCREENINFO, &vinfo);
    uint8_t* fbPtr = (uint8_t*)mmap(NULL, FB_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fb, 0);
    if (fbPtr == MAP_FAILED) { close(fb); return false; }
    memcpy(fbPtr, pixels, size > FB_SIZE ? FB_SIZE : size);
    ioctl(fb, FBIOPAN_DISPLAY, &vinfo);
    munmap(fbPtr, FB_SIZE);
    close(fb);
    system("service call SurfaceFlinger 1008 i32 1");
    return true;
}

// function:overlay_black_rounded — paints semi-transparent black rounded rect at RECT_ALPHA, corners r (r=0 sharp). calls: sqrt.
static void overlay_black_rounded(uint8_t* dst, int w, int h,
                                  int x0, int y0, int x1, int y1, int r) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    if (r > (x1 - x0) / 2) r = (x1 - x0) / 2;
    if (r > (y1 - y0) / 2) r = (y1 - y0) / 2;

    for (int y = y0; y < y1; y++) {
        int left  = x0;
        int right = x1;
        if (r > 0 && y < y0 + r) {
            int dy = (y0 + r) - y;
            int dx = r - (int)sqrt((double)(r * r - dy * dy));
            left  = x0 + dx;
            right = x1 - dx;
        } else if (r > 0 && y >= y1 - r) {
            int dy = y - (y1 - r - 1);
            int dx = r - (int)sqrt((double)(r * r - dy * dy));
            left  = x0 + dx;
            right = x1 - dx;
        }
        uint8_t* row = dst + (size_t)y * w * 4;
        for (int x = left; x < right; x++) {
            uint8_t* px = row + (size_t)x * 4;
            px[0] = (uint8_t)((px[0] * (255 - RECT_ALPHA)) / 255);
            px[1] = (uint8_t)((px[1] * (255 - RECT_ALPHA)) / 255);
            px[2] = (uint8_t)((px[2] * (255 - RECT_ALPHA)) / 255);
        }
    }
}

// globals for record + auth modes
static std::string g_outPath;      // record: output path
static std::string g_mode;         // "record" / "auth_slight" / "auth_force"
static std::string g_path1;        // auth: expected-label file path
static std::string g_path2;        // auth: notify socket (may be missing)
static std::string g_expected;     // auth: trimmed content of g_path1
static std::vector<uint8_t> g_baseFrame; // frame = image+blur+boxes (no text), for re-render
static std::atomic<bool> g_shouldExit{false};

// auth_force persistent socket — stays open whole session
static int  g_forceSock      = -1;
static bool g_forceSockAlive = false;

// record 3-draw confirmation state
static int         g_recStage = 0;   // 0=await 1st, 1=await 2nd, 2=await final
static std::string g_recLabel;       // accepted label from stage 0

// typedef:gesture_classify_ptr_fn — GestureEngine's in-memory classifier.
typedef const char* (*gesture_classify_ptr_fn)(const uint8_t*, size_t);

// function:sendLine — one-shot connect + write + close to a unix socket path. calls: socket, connect, send, close.
static void sendLine(const char* path, const std::string& line) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return;
    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) == 0) {
        std::string msg = line + "\n";
        send(fd, msg.c_str(), msg.size(), 0);
    }
    close(fd);
}

// function:forceConnect — open persistent unix socket to path, save fd. calls: socket, connect.
static bool forceConnect(const char* path) {
    if (g_forceSock >= 0) { close(g_forceSock); g_forceSock = -1; }
    g_forceSockAlive = false;
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return false;
    struct sockaddr_un a{};
    a.sun_family = AF_UNIX;
    strncpy(a.sun_path, path, sizeof(a.sun_path) - 1);
    if (connect(fd, (struct sockaddr*)&a, sizeof(a)) != 0) { close(fd); return false; }
    g_forceSock = fd;
    g_forceSockAlive = true;
    return true;
}

// function:forceSend — write one line to the persistent force socket. on failure marks socket dead + closes it, never reconnects. calls: send, close.
static void forceSend(const std::string& line) {
    if (!g_forceSockAlive || g_forceSock < 0) return;
    std::string msg = line + "\n";
    ssize_t n = send(g_forceSock, msg.c_str(), msg.size(), MSG_NOSIGNAL);
    if (n <= 0) {
        fprintf(stderr, "[PatternScreen] force socket died, dropping\n");
        close(g_forceSock);
        g_forceSock = -1;
        g_forceSockAlive = false;
    }
}

// function:cashmemGetFd — connect to CASHMEM, send "give <name>", return fd from SCM_RIGHTS. calls: socket, connect, send, recvmsg.
static int cashmemGetFd(const char* name) {
    int sock = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock < 0) return -1;
    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, CASHMEM_SOCK_PATH, sizeof(addr.sun_path) - 1);
    if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) { close(sock); return -1; }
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
    if (n <= 0) return -1;
    struct cmsghdr* cmsg = CMSG_FIRSTHDR(&msg);
    if (!cmsg || cmsg->cmsg_level != SOL_SOCKET || cmsg->cmsg_type != SCM_RIGHTS) return -1;
    int fd = -1;
    memcpy(&fd, CMSG_DATA(cmsg), sizeof(int));
    return fd;
}

// function:pointRegion — returns 1..4 for BLK/TOP/MID/SMALL, 5 if outside all boxes. calls: nothing.
static int pointRegion(int x, int y) {
    if (x >= BLK_X0  && x <= BLK_X1  && y >= BLK_Y0  && y <= BLK_Y1)  return 1;
    if (x >= TOP_X0  && x <= TOP_X1  && y >= TOP_Y0  && y <= TOP_Y1)  return 2;
    if (x >= MID_X0  && x <= MID_X1  && y >= MID_Y0  && y <= MID_Y1)  return 3;
    if (x >= SMALL_X0 && x <= SMALL_X1 && y >= SMALL_Y0 && y <= SMALL_Y1) return 4;
    return 5;
}

// function:consistentRegion — returns single region number if ALL points share it, 0 if mixed. calls: pointRegion.
static int consistentRegion(const std::vector<std::pair<int,int>>& pts) {
    if (pts.empty()) return 0;
    int r = pointRegion(pts[0].first, pts[0].second);
    for (auto& p : pts) {
        if (pointRegion(p.first, p.second) != r) return 0;
    }
    return r;
}

// function:handleBox1Touch — box1 = silently drop. calls: nothing.
static void handleBox1Touch(const std::vector<std::pair<int,int>>& pts) {
    (void)pts;
}

// function:handleBox2Touch — box2 = silently drop. calls: nothing.
static void handleBox2Touch(const std::vector<std::pair<int,int>>& pts) {
    (void)pts;
}

// function:drawOverlayText — dlopen FontEngine, draw one text line centered in TOP box onto the given RGBA buffer. calls: dlopen, dlsym, font_draw_text.
static void drawOverlayText(uint8_t* buf, const char* text) {
    void* fh = dlopen(FONT_SO, RTLD_NOW | RTLD_GLOBAL);
    if (!fh) { fprintf(stderr, "[PatternScreen] dlopen FontEngine failed\n"); return; }
    font_draw_text_fn draw = (font_draw_text_fn)dlsym(fh, "font_draw_text");
    if (!draw) { fprintf(stderr, "[PatternScreen] font_draw_text missing\n"); dlclose(fh); return; }
    int cx = (TOP_X0 + TOP_X1) / 2;
    int cy = (TOP_Y0 + TOP_Y1) / 2;
    int rc = draw(FONT_PATH, FONT_PX, text, cx, cy, 1, buf, STRIDE, SCREEN_H, 255, 255, 255, 255);
    fprintf(stderr, "[PatternScreen] font_draw_text '%s' rc=%d\n", text, rc);
    dlclose(fh);
}

// function:redrawBox2 — re-blit base frame (image+blur+boxes) with one overlay text line in TOP box, push to fb0. calls: drawOverlayText, display_to_fb0.
static void redrawBox2(const char* text) {
    std::vector<uint8_t> out = g_baseFrame;
    drawOverlayText(out.data(), text);
    display_to_fb0(out.data(), out.size());
}

// function:classifyStroke — write pts into GestureArray, dlopen GestureEngine, return label string. empty on fail. calls: dlopen, dlsym, gesture_classify_ptr.
static std::string classifyStroke(uint8_t* gestureBase, size_t gestureSize, const std::vector<std::pair<int,int>>& pts) {
    if (!gestureBase || gestureSize < 8) return "";
    uint32_t count = (uint32_t)pts.size();
    if (8 + (size_t)count * 8 > gestureSize) return "";
    memcpy(gestureBase, &count, 4);
    uint32_t pad = 0;
    memcpy(gestureBase + 4, &pad, 4);
    uint8_t* cur = gestureBase + 8;
    for (auto& p : pts) {
        int32_t x = p.first, y = p.second;
        memcpy(cur, &x, 4); cur += 4;
        memcpy(cur, &y, 4); cur += 4;
    }
    void* fh = dlopen(GESTURE_SO, RTLD_NOW | RTLD_GLOBAL);
    if (!fh) { fprintf(stderr, "[PatternScreen] dlopen GestureEngine failed\n"); return ""; }
    gesture_classify_ptr_fn clf = (gesture_classify_ptr_fn)dlsym(fh, "gesture_classify_ptr");
    if (!clf) { fprintf(stderr, "[PatternScreen] gesture_classify_ptr missing\n"); dlclose(fh); return ""; }
    const char* label = clf(gestureBase, gestureSize);
    std::string out = (label && label[0]) ? std::string(label) : std::string();
    dlclose(fh);
    return out;
}

// function:handleBox3Touch — classify stroke, branch on mode. record: write label + exit. slight: notify+exit on match, redraw wrong on mismatch. force: persistent socket, mismatch keeps waiting, match exits. calls: classifyStroke, drawOverlayText, display_to_fb0, sendLine, forceSend.
static void handleBox3Touch(uint8_t* gestureBase, size_t gestureSize, const std::vector<std::pair<int,int>>& pts) {
    std::string label = classifyStroke(gestureBase, gestureSize, pts);
    if (label.empty()) return;
    fprintf(stderr, "[PatternScreen] label='%s' mode='%s'\n", label.c_str(), g_mode.c_str());

    if (g_mode == "record") {
        if (g_recStage == 0) {
            g_recLabel = label;
            g_recStage = 1;
            fprintf(stderr, "[PatternScreen] record: stage0 saved '%s', asking again\n", label.c_str());
            redrawBox2(TEXT_AGAIN);
            return;
        }
        if (g_recStage == 1) {
            if (label == g_recLabel) {
                g_recStage = 2;
                fprintf(stderr, "[PatternScreen] record: stage1 match, asking final\n");
                redrawBox2(TEXT_FINAL);
            } else {
                g_recStage = 0;
                g_recLabel.clear();
                fprintf(stderr, "[PatternScreen] record: stage1 mismatch, restart\n");
                redrawBox2(TEXT_NOTSAME);
            }
            return;
        }
        if (g_recStage == 2) {
            if (label == g_recLabel) {
                FILE* f = fopen(g_outPath.c_str(), "w");
                if (f) {
                    fprintf(f, "%s\n", label.c_str());
                    fclose(f);
                    chmod(g_outPath.c_str(), 0666);
                    fprintf(stderr, "[PatternScreen] record: final match, wrote to %s\n", g_outPath.c_str());
                } else {
                    fprintf(stderr, "[PatternScreen] fopen %s failed\n", g_outPath.c_str());
                }
                if (!g_path2.empty()) {
                    sendLine(g_path2.c_str(), "PATTERN_REC_SS");
                    fprintf(stderr, "[PatternScreen] sent PATTERN_REC_SS\n");
                }
                g_shouldExit.store(true);
            } else {
                g_recStage = 0;
                g_recLabel.clear();
                fprintf(stderr, "[PatternScreen] record: final mismatch, restart\n");
                redrawBox2(TEXT_NOTSAME);
            }
            return;
        }
    }

    if (g_mode == "auth_slight") {
        if (label == g_expected) {
            fprintf(stderr, "[PatternScreen] pattern OK\n");
            if (access(g_path2.c_str(), F_OK) == 0) {
                sendLine(g_path2.c_str(), "PATTERN_MATCH");
                fprintf(stderr, "[PatternScreen] sent PATTERN_MATCH to %s\n", g_path2.c_str());
            }
            g_shouldExit.store(true);
        } else {
            fprintf(stderr, "[PatternScreen] pattern WRONG (expected '%s')\n", g_expected.c_str());
            std::vector<uint8_t> out = g_baseFrame;
            drawOverlayText(out.data(), TEXT_WRONG);
            display_to_fb0(out.data(), out.size());
        }
        return;
    }

    if (g_mode == "auth_force") {
        if (label == g_expected) {
            fprintf(stderr, "[PatternScreen] pattern OK (force), exiting\n");
            forceSend("PATTERN_MATCH");
            g_shouldExit.store(true);
        } else {
            fprintf(stderr, "[PatternScreen] pattern WRONG (force), staying\n");
            forceSend("PATTERN_MISMATCH");
            std::vector<uint8_t> out = g_baseFrame;
            drawOverlayText(out.data(), TEXT_WRONG);
            display_to_fb0(out.data(), out.size());
        }
        return;
    }
}

// function:handleBox4Touch — box4 = exit in record/slight (record notifies REC_FF), force redraws locked text. calls: sendLine, drawOverlayText, display_to_fb0.
static void handleBox4Touch(const std::vector<std::pair<int,int>>& pts) {
    (void)pts;
    if (g_mode == "auth_force") {
        fprintf(stderr, "[PatternScreen] box4 in force mode — locked text, not exiting\n");
        std::vector<uint8_t> out = g_baseFrame;
        drawOverlayText(out.data(), TEXT_LOCKED);
        display_to_fb0(out.data(), out.size());
        return;
    }
    if (g_mode == "record" && !g_path2.empty()) {
        sendLine(g_path2.c_str(), "PATTERN_REC_FF");
        fprintf(stderr, "[PatternScreen] sent PATTERN_REC_FF\n");
    }
    if (g_mode == "auth_slight" && !g_path2.empty()) {
        sendLine(g_path2.c_str(), "AUTH_FAILED");
        fprintf(stderr, "[PatternScreen] sent AUTH_FAILED\n");
    }
    g_shouldExit.store(true);
}

// function:handleOutsideTouch — outside all boxes = silently drop. calls: nothing.
static void handleOutsideTouch(const std::vector<std::pair<int,int>>& pts) {
    (void)pts;
}

// g_cancelSvg — SVG content loaded from /data/admin/Icons/Cancel.xml at lib_main start. empty if missing. 🎨
static std::string g_cancelSvg;

// function:read_file_to_string — reads whole file into out string, true on success. calls: fopen, fseek, ftell, fread, fclose.
static bool read_file_to_string(const char* path, std::string* out) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return false; }
    out->resize((size_t)sz);
    size_t got = fread(&(*out)[0], 1, (size_t)sz, f);
    fclose(f);
    if (got != (size_t)sz) { out->clear(); return false; }
    return true;
}

// function:load_icons — reads Cancel SVG file from /data/admin/Icons/ into global. missing stays empty. calls: read_file_to_string.
static void load_icons() {
    read_file_to_string("/data/admin/Icons/Cancel.xml", &g_cancelSvg);
}

// function:draw_svg_icon_centered_in_box — rasterizes svgSrc via NanoSVG+rast, tints all
// non-transparent pixels white, blits centered inside (x0,y0)-(x1,y1) with size 140.
// empty svgSrc = no draw. calls: nsvgParse, nsvgCreateRasterizer, nsvgRasterize, nsvgDeleteRasterizer, nsvgDelete.
static void draw_svg_icon_centered_in_box(uint8_t* buf, int w, int h,
                                          int x0, int y0, int x1, int y1,
                                          const char* svgSrc) {
    if (!svgSrc || !*svgSrc) return;
    char svgCopy[8192];
    strncpy(svgCopy, svgSrc, sizeof(svgCopy) - 1);
    svgCopy[sizeof(svgCopy) - 1] = '\0';

    NSVGimage* image = nsvgParse(svgCopy, "px", 96.0f);
    if (!image) return;

    const int size = 140;
    std::vector<uint8_t> tmp((size_t)size * size * 4, 0);

    NSVGrasterizer* rast = nsvgCreateRasterizer();
    if (!rast) { nsvgDelete(image); return; }

    float scale = (float)size / (image->width > 0 ? image->width : 24.0f);
    nsvgRasterize(rast, image, 0, 0, scale, tmp.data(), size, size, size * 4);
    nsvgDeleteRasterizer(rast);
    nsvgDelete(image);

    for (int i = 0; i < size * size; i++) {
        if (tmp[i * 4 + 3] > 0) {
            tmp[i * 4 + 0] = 255;
            tmp[i * 4 + 1] = 255;
            tmp[i * 4 + 2] = 255;
        }
    }

    int cx = (x0 + x1) / 2;
    int cy = (y0 + y1) / 2;
    int startX = cx - size / 2;
    int startY = cy - size / 2;
    for (int y = 0; y < size; y++) {
        int dstY = startY + y;
        if (dstY < 0 || dstY >= h) continue;
        for (int x = 0; x < size; x++) {
            int dstX = startX + x;
            if (dstX < 0 || dstX >= w) continue;
            uint8_t a = tmp[(y * size + x) * 4 + 3];
            if (a == 0) continue;
            uint8_t* px = buf + ((size_t)dstY * w + dstX) * 4;
            px[0] = 255; px[1] = 255; px[2] = 255; px[3] = 255;
        }
    }
}

// function:bossOnLine — parses one socket line. buffers x:y between T_DOWN/T_UP, strips first, on T_UP checks consistency and dispatches. calls: pointRegion, consistentRegion, handlers.
static void bossOnLine(uint8_t* gestureBase, size_t gestureSize,
                       const std::string& line,
                       std::vector<std::pair<int,int>>& buf,
                       bool& collecting, bool& skipNext) {
    if (line.rfind("x:", 0) == 0) {
        size_t comma = line.find(',');
        if (comma != std::string::npos && line.compare(comma, 3, ",y:") == 0) {
            if (collecting) {
                int x = atoi(line.substr(2, comma - 2).c_str());
                int y = atoi(line.substr(comma + 3).c_str());
                if (skipNext) skipNext = false;
                else buf.push_back({x, y});
            }
        }
        return;
    }
    if (line == "T_DOWN") {
        collecting = true;
        skipNext = true;
        buf.clear();
        return;
    }
    if (line == "T_UP") {
        collecting = false;
        if (buf.empty()) return;
        int region = consistentRegion(buf);
        switch (region) {
            case 1: handleBox1Touch(buf); break;
            case 2: handleBox2Touch(buf); break;
            case 3: handleBox3Touch(gestureBase, gestureSize, buf); break;
            case 4: handleBox4Touch(buf); break;
            case 5: handleOutsideTouch(buf); break;
            default: break; // mixed — drop
        }
        buf.clear();
    }
}

// function:lib_main — record mode: draw frame, hyjackall to own socket, collect strokes, dispatch by region, exit on box4 or box3. calls all helpers above.
extern "C" int lib_main(int argc, char** argv) {
    // very first task — disable hw overlays so SF uses GPU composition
    system("service call SurfaceFlinger 1008 i32 1");

    // load Cancel SVG from /data/admin/Icons/Cancel.xml 🎨
    load_icons();

    fprintf(stderr, "[PatternScreen] lib_main entered (prev g_shouldExit=%d argc=%d)\n",
            (int)g_shouldExit.load(), argc);
    for (int i = 0; i < argc; i++)
        fprintf(stderr, "[PatternScreen]   argv[%d]='%s'\n", i, argv[i] ? argv[i] : "(null)");
    g_shouldExit.store(false);
    g_outPath.clear();
    g_mode.clear();
    g_path1.clear();
    g_path2.clear();
    g_expected.clear();
    g_baseFrame.clear();
    g_recStage = 0;
    g_recLabel.clear();

    if (argc >= 2 && strcmp(argv[1], "auth") == 0) {
        if (argc >= 5 && strcmp(argv[2], "slight") == 0) {
            g_mode  = "auth_slight";
            g_path1 = argv[3];
            g_path2 = argv[4];
            FILE* pf = fopen(g_path1.c_str(), "r");
            if (!pf) {
                fprintf(stderr, "[PatternScreen] expected file %s missing, exiting\n", g_path1.c_str());
                return 0;
            }
            char ebuf[512];
            size_t en = fread(ebuf, 1, sizeof(ebuf) - 1, pf);
            fclose(pf);
            ebuf[en] = '\0';
            g_expected = ebuf;
            while (!g_expected.empty() && (g_expected.back() == '\n' || g_expected.back() == '\r'))
                g_expected.pop_back();
            fprintf(stderr, "[PatternScreen] auth slight, expected='%s' notify=%s\n",
                    g_expected.c_str(), g_path2.c_str());
        } else if (argc >= 5 && strcmp(argv[2], "force") == 0) {
            g_mode  = "auth_force";
            g_path1 = argv[3];
            g_path2 = argv[4];
            if (access(g_path1.c_str(), F_OK) != 0) {
                fprintf(stderr, "[PatternScreen] force: path1 %s missing, exiting\n", g_path1.c_str());
                return 0;
            }
            if (access(g_path2.c_str(), F_OK) != 0) {
                fprintf(stderr, "[PatternScreen] force: path2 %s missing, exiting\n", g_path2.c_str());
                return 0;
            }
            FILE* pf = fopen(g_path1.c_str(), "r");
            if (!pf) {
                fprintf(stderr, "[PatternScreen] force: fopen path1 failed, exiting\n");
                return 0;
            }
            char ebuf[512];
            size_t en = fread(ebuf, 1, sizeof(ebuf) - 1, pf);
            fclose(pf);
            ebuf[en] = '\0';
            g_expected = ebuf;
            while (!g_expected.empty() && (g_expected.back() == '\n' || g_expected.back() == '\r'))
                g_expected.pop_back();
            if (!forceConnect(g_path2.c_str())) {
                fprintf(stderr, "[PatternScreen] force: connect to %s failed, continuing without socket\n", g_path2.c_str());
            } else {
                fprintf(stderr, "[PatternScreen] auth force, expected='%s' sock=%s connected\n",
                        g_expected.c_str(), g_path2.c_str());
            }
        } else {
            fprintf(stderr, "[PatternScreen] auth subcmd not built yet, exiting\n");
            return 0;
        }
    } else if (argc >= 4 && strcmp(argv[1], "record") == 0) {
        g_mode    = "record";
        g_outPath = argv[2];   // path1 — file we write the gesture label to
        g_path2   = argv[3];   // path2 — notify socket (REC_SS / REC_FF)

        // path2 must exist as a socket file
        if (access(g_path2.c_str(), F_OK) != 0) {
            fprintf(stderr, "[PatternScreen] record: path2 %s missing, dying\n", g_path2.c_str());
            return -1;
        }

        // path1's parent folder must exist
        size_t slash = g_outPath.find_last_of('/');
        if (slash != std::string::npos && slash > 0) {
            std::string parent = g_outPath.substr(0, slash);
            if (access(parent.c_str(), F_OK) != 0) {
                fprintf(stderr, "[PatternScreen] record: parent folder %s missing, dying\n", parent.c_str());
                return -1;
            }
        }
        fprintf(stderr, "[PatternScreen] record path1=%s path2=%s\n",
                g_outPath.c_str(), g_path2.c_str());
    } else {
        fprintf(stderr, "[PatternScreen] usage: record <path1> <path2> | auth slight <p1> <p2> | auth force <p1> <p2>\n");
        return -1;
    }

    std::vector<uint8_t> frame(FB_SIZE, 0); // black by default

    size_t rawSize = 0;
    uint8_t* raw = read_image_raw(&rawSize);
    if (raw) {
        fit_to_stride(raw, rawSize, frame.data());
        free(raw);
        fprintf(stderr, "[PatternScreen] loaded %zu bytes from %s\n", rawSize, SRC_PATH);
    } else {
        fprintf(stderr, "[PatternScreen] %s not found, using black\n", SRC_PATH);
    }

    // blur the WHOLE frame (frosted glass everywhere)
    glass_blur(frame.data(), STRIDE, SCREEN_H, BLUR_RADIUS);

    // black semi-transparent panels on top of all four boxes
    overlay_black_rounded(frame.data(), STRIDE, SCREEN_H,
                          BLK_X0, BLK_Y0, BLK_X1, BLK_Y1, 0);
    overlay_black_rounded(frame.data(), STRIDE, SCREEN_H,
                          TOP_X0, TOP_Y0, TOP_X1, TOP_Y1, BOX_RADIUS);
    overlay_black_rounded(frame.data(), STRIDE, SCREEN_H,
                          MID_X0, MID_Y0, MID_X1, MID_Y1, BOX_RADIUS);
    overlay_black_rounded(frame.data(), STRIDE, SCREEN_H,
                          SMALL_X0, SMALL_Y0, SMALL_X1, SMALL_Y1, BOX_RADIUS);

    // draw Cancel/exit icon inside SMALL box (bottom) — same icon as GlassSnap 🎨
    draw_svg_icon_centered_in_box(frame.data(), STRIDE, SCREEN_H,
                                  SMALL_X0, SMALL_Y0, SMALL_X1, SMALL_Y1,
                                  g_cancelSvg.c_str());

    // save base frame (blur + panels, no text) so we can re-render on wrong pattern
    g_baseFrame = frame;

    // draw the initial text centered in the TOP box
    drawOverlayText(frame.data(), TEST_SENTENCE);

    freeze_sf(frame.size());
    bool ok = display_to_fb0(frame.data(), frame.size());

    // prepare GestureArray write buffer from CASHMEM
    uint8_t* gestureBase = nullptr;
    size_t   gestureSize = 0;
    int gfd = cashmemGetFd(GESTURE_BLOCK_NAME);
    if (gfd >= 0) {
        struct stat gst{};
        if (fstat(gfd, &gst) == 0) {
            size_t total = (size_t)gst.st_size;
            void* gp = mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_SHARED, gfd, 0);
            if (gp != MAP_FAILED) {
                gestureBase = (uint8_t*)gp;
                gestureSize = total;
            }
        }
        close(gfd);
    }
    if (!gestureBase) fprintf(stderr, "[PatternScreen] GestureArray mmap failed\n");

    // create own socket for TouchServer to hyjackall into
    mkdir("/data/admin/UIMD", 0777);
    unlink(PATTERN_SOCK_PATH);
    int srv = socket(AF_UNIX, SOCK_STREAM, 0);
    if (srv < 0) {
        if (gestureBase) munmap(gestureBase, gestureSize);
        unfreeze_sf();
        return 1;
    }
    struct sockaddr_un saddr{};
    saddr.sun_family = AF_UNIX;
    strncpy(saddr.sun_path, PATTERN_SOCK_PATH, sizeof(saddr.sun_path) - 1);
    if (bind(srv, (struct sockaddr*)&saddr, sizeof(saddr)) < 0) {
        close(srv);
        if (gestureBase) munmap(gestureBase, gestureSize);
        unfreeze_sf();
        return 1;
    }
    chmod(PATTERN_SOCK_PATH, 0666);
    listen(srv, 8);

    // tell TouchServer to route everything to us
    sendLine(TOUCHSERVER_PATH, std::string("hyjackall 1 ") + PATTERN_SOCK_PATH);

    std::vector<int> clients;
    std::vector<std::string> buffers;
    std::vector<std::pair<int,int>> buf;
    bool collecting = false;
    bool skipNext = false;

    while (!g_shouldExit.load()) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(srv, &rfds);
        int maxFd = srv;
        for (int c : clients) { FD_SET(c, &rfds); if (c > maxFd) maxFd = c; }
        struct timeval tv{};
        tv.tv_sec = 0;
        tv.tv_usec = 200000;
        int ready = select(maxFd + 1, &rfds, nullptr, nullptr, &tv);
        if (ready < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (ready == 0) continue;

        if (FD_ISSET(srv, &rfds)) {
            int nc = accept(srv, nullptr, nullptr);
            if (nc >= 0) {
                clients.push_back(nc);
                buffers.push_back("");
            }
        }
        for (size_t i = 0; i < clients.size(); ) {
            int c = clients[i];
            if (!FD_ISSET(c, &rfds)) { i++; continue; }
            char tmp[512];
            ssize_t n = read(c, tmp, sizeof(tmp));
            if (n <= 0) {
                close(c);
                clients.erase(clients.begin() + i);
                buffers.erase(buffers.begin() + i);
                continue;
            }
            buffers[i].append(tmp, n);
            size_t pos;
            while ((pos = buffers[i].find('\n')) != std::string::npos) {
                std::string ln = buffers[i].substr(0, pos);
                buffers[i].erase(0, pos + 1);
                if (!ln.empty() && ln.back() == '\r') ln.pop_back();
                if (!ln.empty()) bossOnLine(gestureBase, gestureSize, ln, buf, collecting, skipNext);
                if (g_shouldExit.load()) break;
            }
            i++;
        }
    }

    // cleanup
    sendLine(TOUCHSERVER_PATH, "hyjackall 0");
    unfreeze_sf();
    for (int c : clients) close(c);
    close(srv);
    unlink(PATTERN_SOCK_PATH);
    if (gestureBase) munmap(gestureBase, gestureSize);
    if (g_forceSock >= 0) { close(g_forceSock); g_forceSock = -1; }

    // very last task — re-enable hw overlays so system goes back to normal
    system("service call SurfaceFlinger 1008 i32 0");

    return ok ? 0 : 1;
}