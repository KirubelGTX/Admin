// GlassSnap.cc — UIMD helper lib. Run via `run GlassSnap.so`.
// Capture → pad 1088 → 3-pass box blur (whole frame) → white frosted
// overlay on center rect + tiny exit box → draw icons → freeze SF/HWC
// → write fb0 → open GlassOpt socket → hyjackall TouchServer
// → wait for touch outside rect → unfreeze + release + exit.
// 80ms native capture timeout, no fallback (UIMD is warm).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>
#include <signal.h>
#include <errno.h>
#include <chrono>
#include <string>
#include <vector>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <linux/fb.h>
#include <cmath>
#include <string>
#include <vector>
#include <atomic>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/select.h>
#include <thread>
#include <utility>

#define NANOSVG_IMPLEMENTATION
#include "nanosvg/nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvg/nanosvgrast.h"

#include <binder/IBinder.h>
#include <binder/ProcessState.h>
#include <binder/Status.h>
#include <utils/StrongPointer.h>
#include <utils/RefBase.h>
#include <utils/Errors.h>
#include <ui/GraphicBuffer.h>
#include <ui/PixelFormat.h>
#include <ui/Rect.h>
#include <gui/DisplayCaptureArgs.h>
#include <gui/ScreenCaptureResults.h>
#include <gui/IScreenCaptureListener.h>

#define NATIVE_TIMEOUT_MS   80
#define FB_DEVICE           "/dev/graphics/fb0"
#define SRC_W               1080
#define SRC_H               2460
#define STRIDE              1088
#define FB_SIZE             ((size_t)STRIDE * SRC_H * 4)
#define BLUR_RADIUS         45
#define BLUR_PASSES         4

#define RECT_W_PCT          80   // centered black box width, % of stride width
#define RECT_H_PCT          34   // centered black box height, % of screen height
#define RECT_ALPHA          102  // 0-255 black overlay opacity, 102 = 40%
#define RECT_CORNER_RADIUS  60   // rounded corner radius in pixels

#define TINY_W              300  // tiny exit box width
#define TINY_H              120  // tiny exit box height
#define TINY_Y_GAP          250  // gap between main rect bottom and tiny box top

#define ICON_SIZE           140  // icon bounding box, pixels
#define ICON_GAP            60   // gap between the 2 columns / 2 rows

#define GLASSOPT_SOCK_PATH  "/data/admin/UIMD/GlassOpt"

namespace android {

struct DisplayId { uint64_t value; };

class SurfaceComposerClient : public RefBase {
public:
    static std::vector<DisplayId> getPhysicalDisplayIds()
        asm("_ZN7android21SurfaceComposerClient21getPhysicalDisplayIdsEv");
};

class ScreenshotClient {
public:
    static status_t captureDisplay(
            DisplayId id,
            const sp<gui::IScreenCaptureListener>& listener)
        asm("_ZN7android16ScreenshotClient14captureDisplayENS_9DisplayIdERKNS_2spINS_3gui22IScreenCaptureListenerEEE");
};

namespace gui {

const ::android::String16 IScreenCaptureListener::descriptor("android.gui.IScreenCaptureListener");

const ::android::String16& IScreenCaptureListener::getInterfaceDescriptor() const {
    return descriptor;
}

::android::sp<IScreenCaptureListener> IScreenCaptureListener::asInterface(
        const ::android::sp<::android::IBinder>& obj) {
    if (obj == nullptr) return nullptr;
    return static_cast<IScreenCaptureListener*>(
            obj->queryLocalInterface(descriptor).get());
}

status_t BnScreenCaptureListener::onTransact(uint32_t code, const Parcel& data,
                                             Parcel* reply, uint32_t flags) {
    switch (code) {
        case ON_SCREEN_CAPTURE_COMPLETED: {
            CHECK_INTERFACE(IScreenCaptureListener, data, reply);
            int32_t isPresent = data.readInt32();
            if (isPresent == 0) return NO_ERROR;
            ScreenCaptureResults captureResults;
            status_t err = captureResults.readFromParcel(&data);
            if (err != NO_ERROR) {
                if (reply) reply->writeInt32(err);
                return err;
            }
            return onScreenCaptureCompleted(captureResults);
        }
        default:
            return BBinder::onTransact(code, data, reply, flags);
    }
}

} // namespace gui

// Rect::writeToParcel / readFromParcel are inline in snapd_override/ui/Rect.h

} // namespace android

namespace {
class SnapListener : public android::gui::BnScreenCaptureListener {
public:
    std::mutex mMutex;
    std::condition_variable mCondVar;
    std::atomic<bool> done{false};
    android::gui::ScreenCaptureResults results;

    // function:onScreenCaptureCompleted — binder callback, stores results and wakes waiter. calls: mCondVar.notify_one.
    android::status_t onScreenCaptureCompleted(
            const android::gui::ScreenCaptureResults& r) override {
        std::lock_guard<std::mutex> lock(mMutex);
        results = r;
        done.store(true);
        mCondVar.notify_one();
        return android::NO_ERROR;
    }
};
} // anon namespace

// GlassClient — one connected client: fd + partial line buffer + last touch pos.
struct GlassClient {
    int fd;
    std::string buffer;
    bool collecting;
    bool skip_next;
    std::vector<std::pair<int,int>> points;
    std::chrono::steady_clock::time_point touch_start_time;
};

// GlassOpt state — click signal, shutdown flag, rect bounds, connected clients.
static std::atomic<bool> g_click_detected{false};
static std::mutex g_click_mutex;
static std::condition_variable g_click_cv;
static std::atomic<bool> g_socket_should_stop{false};
static int g_rect_x0 = 0, g_rect_y0 = 0, g_rect_x1 = 0, g_rect_y1 = 0;
static int g_tiny_x0 = 0, g_tiny_y0 = 0, g_tiny_x1 = 0, g_tiny_y1 = 0;
static int g_icon_x0 = 0, g_icon_y0 = 0, g_icon_x1 = 0, g_icon_y1 = 0;
static int g_iconTR_x0 = 0, g_iconTR_y0 = 0, g_iconTR_x1 = 0, g_iconTR_y1 = 0;
static int g_iconBL_x0 = 0, g_iconBL_y0 = 0, g_iconBL_x1 = 0, g_iconBL_y1 = 0;
static int g_iconBR_x0 = 0, g_iconBR_y0 = 0, g_iconBR_x1 = 0, g_iconBR_y1 = 0;
static std::vector<GlassClient> g_glassopt_clients;
static std::vector<uint8_t> g_savedFrame;
static uint32_t g_savedW = 0;
static uint32_t g_savedH = 0;
static std::atomic<bool> g_iconTR_clicked{false};
static std::atomic<bool> g_iconBL_clicked{false};
static std::atomic<uint32_t> g_vdFrameId{1};
static std::atomic<bool> g_save_clicked{false};
static std::atomic<bool> g_blast_clicked{false};
static std::atomic<bool> g_awaiting_choice{false};
static std::atomic<bool> g_animation_running{false};

// tall-button (post-merge) touch bounds for animation stage 2
static int g_tallL_x0 = 0, g_tallL_y0 = 0, g_tallL_x1 = 0, g_tallL_y1 = 0;
static int g_tallR_x0 = 0, g_tallR_y0 = 0, g_tallR_x1 = 0, g_tallR_y1 = 0;

// base frame cache: blur + panel + tiny box + cancel icon, no 4 boxes/icons
static std::vector<uint8_t> g_baseFrame;

// pure blur cache: blur only, no panels/icons — used as picker background
static std::vector<uint8_t> g_pureBlurFrame;

// picker state — active flag, last tap position, picked values, and box bounds
static std::atomic<bool> g_pickerActive{false};
static std::atomic<int>  g_pickerTapX{-1};
static std::atomic<int>  g_pickerTapY{-1};
static int g_pickedW = 0;
static int g_pickedH = 0;
static int g_pickedFps = 0;
static int g_pickedBitrateMbps = 0;

// picker box bounds — filled by picker_compute_bounds
static int g_resBox_x0 = 0, g_resBox_y0 = 0, g_resBox_x1 = 0, g_resBox_y1 = 0;
static int g_fpsBox_x0 = 0, g_fpsBox_y0 = 0, g_fpsBox_x1 = 0, g_fpsBox_y1 = 0;
static int g_rightBox_x0 = 0, g_rightBox_y0 = 0, g_rightBox_x1 = 0, g_rightBox_y1 = 0;
static int g_leftTiny_x0 = 0, g_leftTiny_y0 = 0, g_leftTiny_x1 = 0, g_leftTiny_y1 = 0;
static int g_rightTiny_x0 = 0, g_rightTiny_y0 = 0, g_rightTiny_x1 = 0, g_rightTiny_y1 = 0;

// picker options — resolutions (w,h pairs) and fps values, top→down
static const int kPickerRes[7][2] = {
    {1080, 2460}, {720, 1640}, {540, 1230}, {480, 1093},
    {360, 820}, {240, 546}, {144, 328}
};
static const int kPickerFps[7] = {60, 50, 45, 40, 30, 24, 15};
static const int kPickerBitrateMbps[7] = {2, 4, 6, 8, 16, 32, 64};

// symbols used by picker animation, defined later in this file
static std::string g_screenshotSvg;
static std::string g_videoSvg;
static std::string g_cancelSvg;
static std::string g_unblockSvg;
static std::string g_saveLocallySvg;
static std::string g_send2PcSvg;
static std::atomic<bool> g_sfTickerActive{false};
static void sfTickerThread();
static void draw_svg_icon(uint8_t* buf, int w, int h, int cx, int cy, const char* svgSrc);
static void draw_svg_icon_fade(uint8_t* buf, int w, int h, int cx, int cy, const char* svgSrc, float fade);
static void draw_placeholder_rect_fade(uint8_t* buf, int w, int h, int cx, int cy, float fade);

// function:glassopt_log — appends one line to /sdcard/glassopt.log for debugging. calls: fopen, fprintf, fclose.
// DISABLED — was fopen/fclose on every touch line, which stalled the touch handler during taps.
static void glassopt_log(const std::string& s) {
    (void)s;
}

// function:glassopt_send_hold_current — connects to /data/admin/mainsocket, sends "HOLD CURRENT\n", closes. calls: socket, connect, write, close.
static void glassopt_send_hold_current() {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, "/data/admin/mainsocket", sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(fd);
        return;
    }
    const char* msg = "HOLD CURRENT\n";
    write(fd, msg, strlen(msg));
    close(fd);
}

// function:glassopt_process_line — collects x/y between T_DOWN and T_UP, on T_UP fires if all points were outside rect. calls: g_click_cv.notify_all.
static void glassopt_process_line(GlassClient& client, const std::string& line) {
    glassopt_log("RX: " + line);
    if (line.rfind("x:", 0) == 0) {
        size_t comma = line.find(',');
        if (comma != std::string::npos && line.compare(comma, 3, ",y:") == 0) {
            if (client.collecting) {
                int x = atoi(line.substr(2, comma - 2).c_str());
                int y = atoi(line.substr(comma + 3).c_str());
                if (client.skip_next) {
                    client.skip_next = false;
                } else {
                    client.points.push_back({x, y});
                }
            }
        }
    } else if (line == "T_DOWN") {
        client.collecting = true;
        client.skip_next = true;
        client.points.clear();
        client.touch_start_time = std::chrono::steady_clock::now();
    } else if (line == "T_UP") {
        client.collecting = false;
        glassopt_log("T_UP points=" + std::to_string(client.points.size()));
        if (client.points.empty()) { glassopt_log("VERDICT=EMPTY"); client.points.clear(); return; }

        // during animation: ignore all touches
        if (g_animation_running.load() && !g_awaiting_choice.load()) {
            glassopt_log("VERDICT=ANIMATING (ignored)");
            client.points.clear();
            return;
        }

        // picker mode: store average tap position, fire click, return early
        if (g_pickerActive.load()) {
            long sx = 0, sy = 0;
            for (auto& p : client.points) { sx += p.first; sy += p.second; }
            int ax = (int)(sx / (long)client.points.size());
            int ay = (int)(sy / (long)client.points.size());
            g_pickerTapX.store(ax);
            g_pickerTapY.store(ay);
            bool expected = false;
            if (g_click_detected.compare_exchange_strong(expected, true)) g_click_cv.notify_all();
            client.points.clear();
            return;
        }

        // post-animation: tall buttons + tiny cancel
        if (g_awaiting_choice.load()) {
            bool allInTiny = true, allInLeftTall = true, allInRightTall = true;
            for (auto& p : client.points) {
                bool inTiny = (p.first >= g_tiny_x0 && p.first <= g_tiny_x1 &&
                               p.second >= g_tiny_y0 && p.second <= g_tiny_y1);
                bool inLeftTall = (p.first >= g_tallL_x0 && p.first <= g_tallL_x1 &&
                                   p.second >= g_tallL_y0 && p.second <= g_tallL_y1);
                bool inRightTall = (p.first >= g_tallR_x0 && p.first <= g_tallR_x1 &&
                                    p.second >= g_tallR_y0 && p.second <= g_tallR_y1);
                if (!inTiny) allInTiny = false;
                if (!inLeftTall) allInLeftTall = false;
                if (!inRightTall) allInRightTall = false;
            }
            if (allInLeftTall) {
                glassopt_log("FIRED: TALL_L (save)");
                g_save_clicked.store(true);
                bool expected = false;
                if (g_click_detected.compare_exchange_strong(expected, true)) g_click_cv.notify_all();
            } else if (allInRightTall) {
                glassopt_log("FIRED: TALL_R (blast)");
                g_blast_clicked.store(true);
                bool expected = false;
                if (g_click_detected.compare_exchange_strong(expected, true)) g_click_cv.notify_all();
            } else if (allInTiny) {
                glassopt_log("FIRED: TINY (exit)");
                bool expected = false;
                if (g_click_detected.compare_exchange_strong(expected, true)) g_click_cv.notify_all();
            }
            client.points.clear();
            return;
        }

        // pre-animation: 4 icons + tiny cancel
        bool allInTiny = true, allInScreenshot = true, allInVideo = true, allInUnblock = true, allInBR = true;
        for (auto& p : client.points) {
            bool inTiny = (p.first >= g_tiny_x0 && p.first <= g_tiny_x1 &&
                           p.second >= g_tiny_y0 && p.second <= g_tiny_y1);
            bool inScreenshot = (p.first >= g_icon_x0 && p.first <= g_icon_x1 &&
                                 p.second >= g_icon_y0 && p.second <= g_icon_y1);
            bool inVideo = (p.first >= g_iconTR_x0 && p.first <= g_iconTR_x1 &&
                            p.second >= g_iconTR_y0 && p.second <= g_iconTR_y1);
            bool inUnblock = (p.first >= g_iconBL_x0 && p.first <= g_iconBL_x1 &&
                              p.second >= g_iconBL_y0 && p.second <= g_iconBL_y1);
            bool inBR = (p.first >= g_iconBR_x0 && p.first <= g_iconBR_x1 &&
                         p.second >= g_iconBR_y0 && p.second <= g_iconBR_y1);
            if (!inTiny) allInTiny = false;
            if (!inScreenshot) allInScreenshot = false;
            if (!inVideo) allInVideo = false;
            if (!inUnblock) allInUnblock = false;
            if (!inBR) allInBR = false;
        }

        if (allInScreenshot) {
            glassopt_log("FIRED: SCREENSHOT (start animation)");
            g_animation_running.store(true);
            bool expected = false;
            if (g_click_detected.compare_exchange_strong(expected, true)) g_click_cv.notify_all();
        } else if (allInVideo) {
            glassopt_log("FIRED: ICON_TR");
            g_iconTR_clicked.store(true);
            bool expected = false;
            if (g_click_detected.compare_exchange_strong(expected, true)) g_click_cv.notify_all();
        } else if (allInUnblock) {
            glassopt_log("FIRED: ICON_BL");
            g_iconBL_clicked.store(true);
            bool expected = false;
            if (g_click_detected.compare_exchange_strong(expected, true)) g_click_cv.notify_all();
        } else if (allInBR) {
            glassopt_log("FIRED: ICON_BR (HOLD CURRENT)");
            glassopt_send_hold_current();
            bool expected = false;
            if (g_click_detected.compare_exchange_strong(expected, true)) g_click_cv.notify_all();
        } else if (allInTiny) {
            glassopt_log("FIRED: TINY");
            bool expected = false;
            if (g_click_detected.compare_exchange_strong(expected, true)) g_click_cv.notify_all();
        }
        client.points.clear();
    }
}

// function:glassopt_socket_loop — creates /data/admin/UIMD/GlassOpt, accepts multi-clients via select, reads touch lines, fires click. exits cleanly when g_socket_should_stop. calls: socket, unlink, bind, chmod, listen, select, accept, read, close.
static void glassopt_socket_loop() {
    mkdir("/data/admin/UIMD", 0777);
    unlink(GLASSOPT_SOCK_PATH);

    int srv = socket(AF_UNIX, SOCK_STREAM, 0);
    if (srv < 0) return;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, GLASSOPT_SOCK_PATH, sizeof(addr.sun_path) - 1);

    if (bind(srv, (struct sockaddr*)&addr, sizeof(addr)) < 0) { close(srv); return; }
    chmod(GLASSOPT_SOCK_PATH, 0777);
    if (listen(srv, 8) < 0) { close(srv); return; }

    while (!g_socket_should_stop.load()) {
        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(srv, &readfds);
        int maxFd = srv;
        for (auto& c : g_glassopt_clients) {
            FD_SET(c.fd, &readfds);
            if (c.fd > maxFd) maxFd = c.fd;
        }

        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 200000;
        int ready = select(maxFd + 1, &readfds, nullptr, nullptr, &tv);
        if (ready < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (ready == 0) continue;

        if (FD_ISSET(srv, &readfds)) {
            int client = accept(srv, nullptr, nullptr);
            if (client >= 0) {
                GlassClient c;
                c.fd = client;
                c.collecting = false;
                c.skip_next = false;
                g_glassopt_clients.push_back(std::move(c));
            }
        }

        for (size_t i = 0; i < g_glassopt_clients.size(); ) {
            int fd = g_glassopt_clients[i].fd;
            if (!FD_ISSET(fd, &readfds)) { i++; continue; }
            char tmp[256];
            ssize_t n = read(fd, tmp, sizeof(tmp));
            if (n <= 0) {
                close(fd);
                g_glassopt_clients.erase(g_glassopt_clients.begin() + i);
                continue;
            }
            g_glassopt_clients[i].buffer.append(tmp, n);
            size_t pos;
            while ((pos = g_glassopt_clients[i].buffer.find('\n')) != std::string::npos) {
                std::string line = g_glassopt_clients[i].buffer.substr(0, pos);
                g_glassopt_clients[i].buffer.erase(0, pos + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (!line.empty()) glassopt_process_line(g_glassopt_clients[i], line);
            }
            i++;
        }
    }

    for (auto& c : g_glassopt_clients) close(c.fd);
    g_glassopt_clients.clear();
    close(srv);
    unlink(GLASSOPT_SOCK_PATH);
}

// function:glassopt_send_touchserver — connects directly to TouchServer command socket, writes one line, closes. calls: socket, connect, write, close.
static void glassopt_send_touchserver(const std::string& line) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, "/data/admin/TouchServer/command", sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(fd);
        return;
    }
    std::string msg = line + "\n";
    write(fd, msg.c_str(), msg.size());
    close(fd);
}

// function:save_local_screenshot — writes g_savedFrame to /sdcard/admin/screenshot/<timestamp>.raw. calls: system, open, write, close.
static void save_local_screenshot() {
    system("mkdir -p /sdcard/admin/screenshot");
    auto now = std::chrono::system_clock::now().time_since_epoch();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
    std::string path = "/sdcard/admin/screenshot/" + std::to_string(ms) + ".raw";
    int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        write(fd, g_savedFrame.data(), g_savedFrame.size());
        close(fd);
        glassopt_log("Saved local screenshot: " + path);
    } else {
        glassopt_log("Failed to save local screenshot: " + path);
    }
}

// function:glassopt_send_frame_to_pc — writes raw captured frame (tight RGBA, no pad, no downscale) into vd_stream slot via CASHMEM, knocks LocalBlaster with STREAM_SEND vd, sends vd:sn signal. calls: socket, connect, send, recvmsg, mmap, fstat, munmap, close.
static void glassopt_send_frame_to_pc() {
    glassopt_log("SEND_FRAME_TO_PC CALLED");
    if (g_savedFrame.empty() || g_savedW == 0 || g_savedH == 0) return;

    uint32_t frameId = g_vdFrameId.fetch_add(1);
    size_t pixelBytes = (size_t)g_savedW * g_savedH * 4;
    size_t frameLen = 22 + pixelBytes;
    std::vector<uint8_t> frame(frameLen);
    uint64_t pts = (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    uint8_t fmt = 0;
    uint8_t flags = 0;
    uint32_t w32 = g_savedW;
    uint32_t h32 = g_savedH;
    memcpy(frame.data() + 0, &frameId, 4);
    memcpy(frame.data() + 4, &pts, 8);
    memcpy(frame.data() + 12, &fmt, 1);
    memcpy(frame.data() + 13, &flags, 1);
    memcpy(frame.data() + 14, &w32, 4);
    memcpy(frame.data() + 18, &h32, 4);
    memcpy(frame.data() + 22, g_savedFrame.data(), pixelBytes);

    int cashSock = socket(AF_UNIX, SOCK_STREAM, 0);
    if (cashSock < 0) return;
    struct sockaddr_un caddr;
    memset(&caddr, 0, sizeof(caddr));
    caddr.sun_family = AF_UNIX;
    strncpy(caddr.sun_path, "/data/admin/SMD/command", sizeof(caddr.sun_path) - 1);
    if (connect(cashSock, (struct sockaddr*)&caddr, sizeof(caddr)) < 0) {
        close(cashSock); return;
    }
    const char* cmd = "give vd_stream\n";
    send(cashSock, cmd, strlen(cmd), 0);

    char textbuf[256];
    struct iovec io;
    io.iov_base = textbuf;
    io.iov_len = sizeof(textbuf) - 1;
    char cbuf[CMSG_SPACE(sizeof(int))];
    memset(cbuf, 0, sizeof(cbuf));
    struct msghdr msg{};
    msg.msg_iov = &io;
    msg.msg_iovlen = 1;
    msg.msg_control = cbuf;
    msg.msg_controllen = sizeof(cbuf);
    ssize_t n = recvmsg(cashSock, &msg, 0);
    close(cashSock);
    if (n <= 0) return;

    struct cmsghdr* cmsg = CMSG_FIRSTHDR(&msg);
    if (!cmsg || cmsg->cmsg_level != SOL_SOCKET || cmsg->cmsg_type != SCM_RIGHTS) return;
    int vdFd = -1;
    memcpy(&vdFd, CMSG_DATA(cmsg), sizeof(int));

    struct stat st{};
    if (fstat(vdFd, &st) != 0) { close(vdFd); return; }
    size_t total = (size_t)st.st_size;
    void* p = mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_SHARED, vdFd, 0);
    close(vdFd);
    if (p == MAP_FAILED) return;

    uint8_t* base = (uint8_t*)p;
    size_t ringSize = total - 8;
    uint8_t* ring = base + 8;
    uint32_t fl32 = (uint32_t)frameLen;
    if ((size_t)fl32 + 4 > ringSize) {
        glassopt_log("vd frame too big: " + std::to_string(fl32 + 4) + " > " + std::to_string(ringSize));
        munmap(p, total);
        return;
    }
    uint32_t pos = 0;
    memcpy(&pos, base, sizeof(uint32_t));
    if ((size_t)pos + 4 + fl32 > ringSize) pos = 0;
    memcpy(ring + pos, &fl32, 4); pos += 4;
    memcpy(ring + pos, frame.data(), fl32); pos += fl32;
    if (pos >= ringSize) pos = 0;
    std::atomic_thread_fence(std::memory_order_release);
    memcpy(base, &pos, 4);
    // bump vd frame counter (header bytes 4-7)
    uint32_t cnt = 0;
    memcpy(&cnt, base + 4, sizeof(uint32_t));
    cnt += 1;
    memcpy(base + 4, &cnt, sizeof(uint32_t));
    munmap(p, total);

    int cmdSock = socket(AF_UNIX, SOCK_STREAM, 0);
    if (cmdSock >= 0) {
        struct sockaddr_un cmdAddr;
        memset(&cmdAddr, 0, sizeof(cmdAddr));
        cmdAddr.sun_family = AF_UNIX;
        strncpy(cmdAddr.sun_path, "/data/admin/LocalBlaster/command", sizeof(cmdAddr.sun_path) - 1);
        if (connect(cmdSock, (struct sockaddr*)&cmdAddr, sizeof(cmdAddr)) == 0) {
            const char* knock = "STREAM_SEND vd\n";
            send(cmdSock, knock, strlen(knock), 0);
        }
        close(cmdSock);
    }

    int msgSock = socket(AF_UNIX, SOCK_STREAM, 0);
    if (msgSock >= 0) {
        struct sockaddr_un msgAddr;
        memset(&msgAddr, 0, sizeof(msgAddr));
        msgAddr.sun_family = AF_UNIX;
        strncpy(msgAddr.sun_path, "/data/admin/LocalBlaster/message", sizeof(msgAddr.sun_path) - 1);
        if (connect(msgSock, (struct sockaddr*)&msgAddr, sizeof(msgAddr)) == 0) {
            char sig[128];
            snprintf(sig, sizeof(sig), "vd:sn|AA:LA|[%u]:[%ux%u]\n", frameId, w32, h32);
            send(msgSock, sig, strlen(sig), 0);
        }
        close(msgSock);
    }
}

// function:glassopt_ask_focused_app — connects to /data/admin/mainsocket, sends
// "FAPP\n", reads reply line, returns it trimmed. returns "" on failure.
// calls: socket, connect, send, recv, close.
static std::string glassopt_ask_focused_app() {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return "";
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, "/data/admin/mainsocket", sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(fd);
        return "";
    }
    const char* cmd = "FAPP\n";
    send(fd, cmd, strlen(cmd), 0);
    char buf[512];
    memset(buf, 0, sizeof(buf));
    ssize_t n = recv(fd, buf, sizeof(buf) - 1, 0);
    close(fd);
    if (n <= 0) return "";
    std::string reply(buf, n);
    while (!reply.empty() && (reply.back() == '\n' || reply.back() == '\r')) reply.pop_back();
    return reply;
}

// function:glassopt_unblock_uid — removes iptables OUTPUT DROP rule for the
// given uid if present. refuses uid 1000. calls: popen, pclose, system.
static void glassopt_unblock_uid(int uid) {
    if (uid <= 0 || uid == 1000) return;
    char check[256];
    snprintf(check, sizeof(check), "iptables -C OUTPUT -m owner --uid-owner %d -j DROP 2>/dev/null", uid);
    FILE* fp = popen(check, "r");
    if (!fp) return;
    int rc = pclose(fp);
    if (rc != 0) return; // rule not present, nothing to delete
    char del[256];
    snprintf(del, sizeof(del), "iptables -D OUTPUT -m owner --uid-owner %d -j DROP", uid);
    system(del);
}

// function:picker_compute_bounds — computes the 5 picker box bounds for a
// 1088-wide screen. left big (res list), middle big (fps list), right big
// (empty), bottom left tiny (selection display), bottom right tiny (dn
// button). calls: nothing.
static void picker_compute_bounds(int h) {
    int padX = 59;
    int topY = 380;
    int bigW_left = 365;
    int bigW_mid = 237;
    int bigW_right = 237;
    int gapX = 65;
    int bigH = 1400;
    int gapY = 100;
    int smallH = 230;
    int origBigW_left = 630;
    int origBigW_right = 308;
    int origGapX = 30;

    g_resBox_x0 = padX;
    g_resBox_y0 = topY;
    g_resBox_x1 = padX + bigW_left;
    g_resBox_y1 = topY + bigH;

    g_fpsBox_x0 = g_resBox_x1 + gapX;
    g_fpsBox_y0 = topY;
    g_fpsBox_x1 = g_fpsBox_x0 + bigW_mid;
    g_fpsBox_y1 = topY + bigH;

    g_rightBox_x0 = g_fpsBox_x1 + gapX;
    g_rightBox_y0 = topY;
    g_rightBox_x1 = g_rightBox_x0 + bigW_right;
    g_rightBox_y1 = topY + bigH;

    g_leftTiny_x0 = padX;
    g_leftTiny_y0 = g_resBox_y1 + gapY;
    g_leftTiny_x1 = g_leftTiny_x0 + origBigW_left;
    g_leftTiny_y1 = g_leftTiny_y0 + smallH;
    if (g_leftTiny_y1 > h) g_leftTiny_y1 = h;

    g_rightTiny_x0 = g_leftTiny_x1 + origGapX;
    g_rightTiny_y0 = g_fpsBox_y1 + gapY;
    g_rightTiny_x1 = g_rightTiny_x0 + origBigW_right;
    g_rightTiny_y1 = g_rightTiny_y0 + smallH;
    if (g_rightTiny_y1 > h) g_rightTiny_y1 = h;
}

// function:picker_draw_text — dlopen FontEngine.so, draw white text px=24
// centered at (cx,cy) on the RGBA buffer. silent on failure.
// calls: dlopen, dlsym, font_draw_text, dlclose.
static void picker_draw_text(uint8_t* buf, int w, int h, int cx, int cy, const char* text) {
    void* fh = dlopen("/data/admin/lib64/FontEngine.so", RTLD_NOW | RTLD_GLOBAL);
    if (!fh) return;
    typedef int (*font_fn_t)(const char*, int, const char*, int, int, int,
                             uint8_t*, int, int, int, int, int, int);
    font_fn_t draw = (font_fn_t)dlsym(fh, "font_draw_text");
    if (draw) {
        draw("/system/fonts/Roboto-Regular.ttf", 24, text, cx, cy, 1,
             buf, w, h, 255, 255, 255, 255);
    }
    dlclose(fh);
}

// function:picker_panel — draws a semi-transparent black rounded rect at
// RECT_ALPHA over the region, corners RECT_CORNER_RADIUS. calls: sqrt.
static void picker_panel(uint8_t* buf, int w, int h, int x0, int y0, int x1, int y1) {
    int r = RECT_CORNER_RADIUS;
    if (r > (x1 - x0) / 2) r = (x1 - x0) / 2;
    if (r > (y1 - y0) / 2) r = (y1 - y0) / 2;
    for (int y = y0; y < y1; y++) {
        int left = x0, right = x1;
        if (r > 0 && y < y0 + r) {
            int dy = (y0 + r) - y;
            int dx = r - (int)sqrt((double)(r * r - dy * dy));
            left = x0 + dx; right = x1 - dx;
        } else if (r > 0 && y >= y1 - r) {
            int dy = y - (y1 - r - 1);
            int dx = r - (int)sqrt((double)(r * r - dy * dy));
            left = x0 + dx; right = x1 - dx;
        }
        uint8_t* row = buf + (size_t)y * w * 4;
        for (int x = left; x < right; x++) {
            uint8_t* px = row + (size_t)x * 4;
            px[0] = (uint8_t)((px[0] * (255 - RECT_ALPHA)) / 255);
            px[1] = (uint8_t)((px[1] * (255 - RECT_ALPHA)) / 255);
            px[2] = (uint8_t)((px[2] * (255 - RECT_ALPHA)) / 255);
        }
    }
}

// function:picker_center_text_in_box — computes center of a box and draws
// the given text there via picker_draw_text. calls: picker_draw_text.
static void picker_center_text_in_box(uint8_t* buf, int w, int h,
                                       int x0, int y0, int x1, int y1,
                                       const char* text) {
    int cx = (x0 + x1) / 2;
    int cy = (y0 + y1) / 2;
    picker_draw_text(buf, w, h, cx, cy, text);
}

// function:picker_row_text_y — returns the y center for row i of 7 in a box.
// calls: nothing.
static int picker_row_text_y(int y0, int y1, int i) {
    int rowH = (y1 - y0) / 7;
    return y0 + rowH * i + rowH / 2;
}

// function:draw_picker_frame — rebuilds the picker frame from the pure blur
// cache, draws 4 semi-transparent panels, then fills their text.
// calls: picker_panel, picker_center_text_in_box, picker_row_text_y,
// picker_draw_text.
static void draw_picker_frame(int w, int h, void* ionMap, size_t ionMapSize) {
    if (g_pureBlurFrame.empty()) return;
    std::vector<uint8_t> frame = g_pureBlurFrame;

    picker_panel(frame.data(), w, h, g_resBox_x0, g_resBox_y0, g_resBox_x1, g_resBox_y1);
    picker_panel(frame.data(), w, h, g_fpsBox_x0, g_fpsBox_y0, g_fpsBox_x1, g_fpsBox_y1);
    picker_panel(frame.data(), w, h, g_rightBox_x0, g_rightBox_y0, g_rightBox_x1, g_rightBox_y1);
    picker_panel(frame.data(), w, h, g_leftTiny_x0, g_leftTiny_y0, g_leftTiny_x1, g_leftTiny_y1);
    picker_panel(frame.data(), w, h, g_rightTiny_x0, g_rightTiny_y0, g_rightTiny_x1, g_rightTiny_y1);

    for (int i = 0; i < 7; i++) {
        char line[32];
        snprintf(line, sizeof(line), "%dx%d", kPickerRes[i][0], kPickerRes[i][1]);
        int cy = picker_row_text_y(g_resBox_y0, g_resBox_y1, i);
        int cx = (g_resBox_x0 + g_resBox_x1) / 2;
        picker_draw_text(frame.data(), w, h, cx, cy, line);
    }

    for (int i = 0; i < 7; i++) {
        char line[16];
        snprintf(line, sizeof(line), "%d", kPickerFps[i]);
        int cy = picker_row_text_y(g_fpsBox_y0, g_fpsBox_y1, i);
        int cx = (g_fpsBox_x0 + g_fpsBox_x1) / 2;
        picker_draw_text(frame.data(), w, h, cx, cy, line);
    }

    for (int i = 0; i < 7; i++) {
        char line[16];
        snprintf(line, sizeof(line), "%d", kPickerBitrateMbps[i]);
        int cy = picker_row_text_y(g_rightBox_y0, g_rightBox_y1, i);
        int cx = (g_rightBox_x0 + g_rightBox_x1) / 2;
        picker_draw_text(frame.data(), w, h, cx, cy, line);
    }

    if (g_pickedW > 0) {
        char line[64];
        if (g_pickedFps > 0 && g_pickedBitrateMbps > 0) {
            snprintf(line, sizeof(line), "%dx%d@%d,%dmbps", g_pickedW, g_pickedH, g_pickedFps, g_pickedBitrateMbps);
        } else if (g_pickedFps > 0) {
            snprintf(line, sizeof(line), "%dx%d@%d", g_pickedW, g_pickedH, g_pickedFps);
        } else {
            snprintf(line, sizeof(line), "%dx%d", g_pickedW, g_pickedH);
        }
        picker_center_text_in_box(frame.data(), w, h,
                                  g_leftTiny_x0, g_leftTiny_y0, g_leftTiny_x1, g_leftTiny_y1, line);
    }

    if (g_pickedW > 0 && g_pickedFps > 0 && g_pickedBitrateMbps > 0) {
        picker_center_text_in_box(frame.data(), w, h,
                                  g_rightTiny_x0, g_rightTiny_y0, g_rightTiny_x1, g_rightTiny_y1, "dn");
    }

    if (ionMap && ionMapSize > 0) {
        size_t sz = frame.size() > ionMapSize ? ionMapSize : frame.size();
        memcpy(ionMap, frame.data(), sz);
    }
    system("service call SurfaceFlinger 1008 i32 1");
}

// function:picker_hit — checks if (x,y) is inside a box. 1=res, 2=fps,
// 3=left tiny, 4=right tiny, 0=outside. calls: nothing.
static int picker_hit(int x, int y) {
    if (x >= g_resBox_x0 && x <= g_resBox_x1 && y >= g_resBox_y0 && y <= g_resBox_y1) return 1;
    if (x >= g_fpsBox_x0 && x <= g_fpsBox_x1 && y >= g_fpsBox_y0 && y <= g_fpsBox_y1) return 2;
    if (x >= g_leftTiny_x0 && x <= g_leftTiny_x1 && y >= g_leftTiny_y0 && y <= g_leftTiny_y1) return 3;
    if (x >= g_rightTiny_x0 && x <= g_rightTiny_x1 && y >= g_rightTiny_y0 && y <= g_rightTiny_y1) return 4;
    if (x >= g_rightBox_x0 && x <= g_rightBox_x1 && y >= g_rightBox_y0 && y <= g_rightBox_y1) return 5;
    return 0;
}

// function:picker_handle_tap — routes one tap. returns:
// 0 = ignore (no change), 1 = state changed → redraw, 2 = fire stream → exit,
// 3 = exit picker without firing. calls: picker_hit.
static int picker_handle_tap(int x, int y) {
    int box = picker_hit(x, y);
    if (box == 1) {
        int rowH = (g_resBox_y1 - g_resBox_y0) / 7;
        int idx = (y - g_resBox_y0) / rowH;
        if (idx >= 0 && idx < 7) {
            g_pickedW = kPickerRes[idx][0];
            g_pickedH = kPickerRes[idx][1];
            return 1;
        }
        return 0;
    }
    if (box == 2) {
        if (g_pickedW == 0) return 0;
        int rowH = (g_fpsBox_y1 - g_fpsBox_y0) / 7;
        int idx = (y - g_fpsBox_y0) / rowH;
        if (idx >= 0 && idx < 7) {
            g_pickedFps = kPickerFps[idx];
            return 1;
        }
        return 0;
    }
    if (box == 4) {
        if (g_pickedW > 0 && g_pickedFps > 0 && g_pickedBitrateMbps > 0) return 2;
        return 0;
    }
    if (box == 3) return 0;
    if (box == 5) {
        int rowH = (g_rightBox_y1 - g_rightBox_y0) / 7;
        int idx = (y - g_rightBox_y0) / rowH;
        if (idx >= 0 && idx < 7) {
            g_pickedBitrateMbps = kPickerBitrateMbps[idx];
            return 1;
        }
        return 0;
    }
    return 3;
}

// function:picker_send_stream — opens UIMD command socket and sends
// "run Stream.so <w> <fps>\n". calls: socket, connect, write, close.
static void picker_send_stream(int w, int fps, int bitrateMbps) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, "/data/admin/UIMD/command", sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(fd);
        return;
    }
    int bitrateBps = bitrateMbps * 1000000;
    char cmd[80];
    snprintf(cmd, sizeof(cmd), "run Stream.so %d %d %d\n", w, fps, bitrateBps);
    write(fd, cmd, strlen(cmd));
    close(fd);
}

// forward declaration of SF ticker thread defined later in this file
static void sfTickerThread();

// function:picker_draw_text_a — cached FontEngine handle, draws white text
// px=24 with given alpha (0..1) centered at (cx,cy). calls: dlopen (once),
// dlsym, font_draw_text.
static void picker_draw_text_a(uint8_t* buf, int w, int h, int cx, int cy, const char* text, float alpha) {
    if (alpha <= 0.01f) return;
    int a = (int)(alpha * 255.0f);
    if (a > 255) a = 255;
    static void* s_font = nullptr;
    static void (*s_draw)(const char*, int, const char*, int, int, int,
                          uint8_t*, int, int, int, int, int, int) = nullptr;
    if (!s_font) {
        s_font = dlopen("/data/admin/lib64/FontEngine.so", RTLD_NOW | RTLD_GLOBAL);
        if (!s_font) return;
    }
    if (!s_draw) {
        s_draw = (void (*)(const char*, int, const char*, int, int, int,
                           uint8_t*, int, int, int, int, int, int))
                 dlsym(s_font, "font_draw_text");
        if (!s_draw) return;
    }
    s_draw("/system/fonts/Roboto-Regular.ttf", 24, text, cx, cy, 1,
           buf, w, h, 255, 255, 255, a);
}

// function:picker_panel_a_tb — like picker_panel_a but with separate top/bottom
// corner radii. calls: sqrt.
static void picker_panel_a_tb(uint8_t* buf, int w, int h, int x0, int y0, int x1, int y1, int r_top, int r_bot, int alpha) {
    if (alpha <= 0) return;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    if (x1 <= x0 || y1 <= y0) return;
    if (r_top > (x1 - x0) / 2) r_top = (x1 - x0) / 2;
    if (r_top > (y1 - y0) / 2) r_top = (y1 - y0) / 2;
    if (r_bot > (x1 - x0) / 2) r_bot = (x1 - x0) / 2;
    if (r_bot > (y1 - y0) / 2) r_bot = (y1 - y0) / 2;
    for (int y = y0; y < y1; y++) {
        int left = x0, right = x1;
        int dy_top = y - y0;
        int dy_bot = y1 - 1 - y;
        if (r_top > 0 && dy_top < r_top) {
            int rem = r_top - dy_top;
            int dx = r_top - (int)sqrt((double)(r_top * r_top - rem * rem));
            if (x0 + dx > left) left = x0 + dx;
            if (x1 - dx < right) right = x1 - dx;
        }
        if (r_bot > 0 && dy_bot < r_bot) {
            int rem = r_bot - dy_bot;
            int dx = r_bot - (int)sqrt((double)(r_bot * r_bot - rem * rem));
            if (x0 + dx > left) left = x0 + dx;
            if (x1 - dx < right) right = x1 - dx;
        }
        if (right <= left) continue;
        uint8_t* row = buf + (size_t)y * w * 4;
        for (int x = left; x < right; x++) {
            uint8_t* px = row + (size_t)x * 4;
            px[0] = (uint8_t)((px[0] * (255 - alpha)) / 255);
            px[1] = (uint8_t)((px[1] * (255 - alpha)) / 255);
            px[2] = (uint8_t)((px[2] * (255 - alpha)) / 255);
        }
    }
}

// function:picker_panel_a — semi-transparent black rounded rect with custom
// alpha (0..255) and corner radius. calls: sqrt.
static void picker_panel_a(uint8_t* buf, int w, int h, int x0, int y0, int x1, int y1, int alpha, int radius) {
    if (alpha <= 0) return;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    if (x1 <= x0 || y1 <= y0) return;
    int r = radius;
    if (r > (x1 - x0) / 2) r = (x1 - x0) / 2;
    if (r > (y1 - y0) / 2) r = (y1 - y0) / 2;
    for (int y = y0; y < y1; y++) {
        int left = x0, right = x1;
        if (r > 0 && y < y0 + r) {
            int dy = (y0 + r) - y;
            int dx = r - (int)sqrt((double)(r * r - dy * dy));
            left = x0 + dx; right = x1 - dx;
        } else if (r > 0 && y >= y1 - r) {
            int dy = y - (y1 - r - 1);
            int dx = r - (int)sqrt((double)(r * r - dy * dy));
            left = x0 + dx; right = x1 - dx;
        }
        uint8_t* row = buf + (size_t)y * w * 4;
        for (int x = left; x < right; x++) {
            uint8_t* px = row + (size_t)x * 4;
            px[0] = (uint8_t)((px[0] * (255 - alpha)) / 255);
            px[1] = (uint8_t)((px[1] * (255 - alpha)) / 255);
            px[2] = (uint8_t)((px[2] * (255 - alpha)) / 255);
        }
    }
}

// function:render_picker_anim_frame — draws one picker-in animation frame at
// normalized time t (0..1), then forces SF push. calls: picker_panel_a,
// picker_draw_text_a, draw_svg_icon_fade, draw_placeholder_rect_fade.
static void render_picker_anim_frame(float t, int w, int h, void* ionMap, size_t ionMapSize) {
    if (g_pureBlurFrame.empty()) return;
    std::vector<uint8_t> frame = g_pureBlurFrame;

    // panel alpha: 102 -> 0 over phase 3 (0.25..0.40)
    float panelAlpha = 102.0f;
    if (t >= 0.40f) panelAlpha = 0.0f;
    else if (t > 0.25f) panelAlpha = 102.0f * (1.0f - (t - 0.25f) / 0.15f);

    // icon alpha: 1 -> 0 over phase 1 (0.00..0.10)
    float iconAlpha = 1.0f;
    if (t >= 0.10f) iconAlpha = 0.0f;
    else iconAlpha = 1.0f - t / 0.10f;

    // column alpha: 64 -> 102 over phase 3
    int colAlpha = 64;
    if (t >= 0.25f) {
        float p = (t - 0.25f) / 0.15f;
        if (p > 1.0f) p = 1.0f;
        colAlpha = 64 + (int)(p * (102 - 64));
    }
    if (t >= 0.40f) colAlpha = 102;

    // column corner radius: 24 -> 60 over phase 3
    int colRadius = 24;
    if (t >= 0.25f && t < 0.40f) {
        float p = (t - 0.25f) / 0.15f;
        colRadius = 24 + (int)(p * (60 - 24));
    } else if (t >= 0.40f) {
        colRadius = 60;
    }

    // 4 initial boxes
    int Lt_y0 = 845, Lt_y1 = 1196;
    int Lb_y0 = 1263, Lb_y1 = 1614;
    int Lx0 = 144, Lx1 = 509;
    int Rt_y0 = 845, Rt_y1 = 1196;
    int Rb_y0 = 1263, Rb_y1 = 1614;
    int Rx0 = 579, Rx1 = 944;

    // merged column positions
    int Lcol_x0 = 144, Lcol_y0 = 845, Lcol_x1 = 509, Lcol_y1 = 1614;
    int Mcol_x0 = 0, Mcol_y0 = 0, Mcol_x1 = 0, Mcol_y1 = 0;
    int Rcol_x0 = 579, Rcol_y0 = 845, Rcol_x1 = 944, Rcol_y1 = 1614;
    bool drawFour = true;
    bool merging = false;
    int innerR = 24;

    if (t >= 0.10f && t < 0.25f) {
        // phase 2: top grows down, bottom grows up, meet at midpoint (no overlap)
        float m = (t - 0.10f) / 0.15f;
        int mid = (1196 + 1263) / 2;
        Lt_y1 = 1196 + (int)(m * (mid - 1196));
        Lb_y0 = 1263 - (int)(m * (1263 - mid));
        Rt_y1 = Lt_y1;
        Rb_y0 = Lb_y0;
        innerR = 24 - (int)(m * 24);
        if (innerR < 0) innerR = 0;
        merging = true;
    } else if (t >= 0.25f) {
        drawFour = false;
        if (t < 0.40f) {
            // phase 3: columns expand while panel fades out
            float p = (t - 0.25f) / 0.15f;
            Lcol_x0 = 144 + (int)(p * (59 - 144));
            Lcol_y0 = 845 + (int)(p * (812 - 845));
            Lcol_x1 = 509 + (int)(p * (424 - 509));
            Lcol_y1 = 1614 + (int)(p * (1648 - 1614));
            Rcol_x0 = 579 + (int)(p * (791 - 579));
            Rcol_y0 = 845 + (int)(p * (812 - 845));
            Rcol_x1 = 944 + (int)(p * (1028 - 944));
            Rcol_y1 = 1614 + (int)(p * (1648 - 1614));
        } else if (t < 0.55f) {
            // phase 4: M appears as 1px vertical point at x=608, grows tall
            float p = (t - 0.40f) / 0.15f;
            Lcol_x0 = 59; Lcol_x1 = 424; Lcol_y0 = 812; Lcol_y1 = 1648;
            Rcol_x0 = 791; Rcol_x1 = 1028; Rcol_y0 = 812; Rcol_y1 = 1648;
            int mCenter = 608;
            int mHalfH = (int)(p * 418);
            Mcol_x0 = mCenter;
            Mcol_x1 = mCenter + 1;
            Mcol_y0 = 1230 - mHalfH;
            Mcol_y1 = 1230 + mHalfH;
        } else if (t < 0.65f) {
            // phase 5: M widens 1 -> 237w (489..726)
            float p = (t - 0.55f) / 0.10f;
            Lcol_x0 = 59; Lcol_x1 = 424; Lcol_y0 = 812; Lcol_y1 = 1648;
            Rcol_x0 = 791; Rcol_x1 = 1028; Rcol_y0 = 812; Rcol_y1 = 1648;
            Mcol_x0 = 608 - (int)(p * 119);
            Mcol_x1 = 608 + (int)(p * 118);
            Mcol_y0 = 812;
            Mcol_y1 = 1648;
        } else {
            // phase 6: all 3 grow taller 812..1648 -> 380..1780
            float p = (t - 0.65f) / 0.20f;
            if (p > 1.0f) p = 1.0f;
            Lcol_x0 = 59; Lcol_x1 = 424;
            Mcol_x0 = 489; Mcol_x1 = 726;
            Rcol_x0 = 791; Rcol_x1 = 1028;
            Lcol_y0 = 812 + (int)(p * (380 - 812));
            Lcol_y1 = 1648 + (int)(p * (1780 - 1648));
            Mcol_y0 = Lcol_y0;
            Mcol_y1 = Lcol_y1;
            Rcol_y0 = Lcol_y0;
            Rcol_y1 = Lcol_y1;
        }
    }

    // draw panel (background big box), fading out
    picker_panel_a(frame.data(), w, h, 109, 812, 979, 1648, (int)panelAlpha, RECT_CORNER_RADIUS);

    // draw columns
    if (merging) {
        picker_panel_a_tb(frame.data(), w, h, Lx0, Lt_y0, Lx1, Lt_y1, 24, innerR, 64);
        picker_panel_a_tb(frame.data(), w, h, Lx0, Lb_y0, Lx1, Lb_y1, innerR, 24, 64);
        picker_panel_a_tb(frame.data(), w, h, Rx0, Rt_y0, Rx1, Rt_y1, 24, innerR, 64);
        picker_panel_a_tb(frame.data(), w, h, Rx0, Rb_y0, Rx1, Rb_y1, innerR, 24, 64);
    } else if (drawFour) {
        picker_panel_a(frame.data(), w, h, Lx0, Lt_y0, Lx1, Lt_y1, 64, 24);
        picker_panel_a(frame.data(), w, h, Lx0, Lb_y0, Lx1, Lb_y1, 64, 24);
        picker_panel_a(frame.data(), w, h, Rx0, Rt_y0, Rx1, Rt_y1, 64, 24);
        picker_panel_a(frame.data(), w, h, Rx0, Rb_y0, Rx1, Rb_y1, 64, 24);
    } else {
        picker_panel_a(frame.data(), w, h, Lcol_x0, Lcol_y0, Lcol_x1, Lcol_y1, colAlpha, colRadius);
        picker_panel_a(frame.data(), w, h, Rcol_x0, Rcol_y0, Rcol_x1, Rcol_y1, colAlpha, colRadius);
        if (Mcol_x1 > Mcol_x0 && Mcol_y1 > Mcol_y0) {
            picker_panel_a(frame.data(), w, h, Mcol_x0, Mcol_y0, Mcol_x1, Mcol_y1, colAlpha, colRadius);
        }
    }
    // 4 icons fading out
    if (iconAlpha > 0.01f) {
        int cxL = (Lx0 + Lx1) / 2;
        int cxR = (Rx0 + Rx1) / 2;
        int cyT = (845 + 1196) / 2;
        int cyB = (1263 + 1614) / 2;
        draw_svg_icon_fade(frame.data(), w, h, cxL, cyT, g_screenshotSvg.c_str(), iconAlpha);
        draw_svg_icon_fade(frame.data(), w, h, cxR, cyT, g_videoSvg.c_str(), iconAlpha);
        draw_svg_icon_fade(frame.data(), w, h, cxL, cyB, g_unblockSvg.c_str(), iconAlpha);
        draw_placeholder_rect_fade(frame.data(), w, h, cxR, cyB, iconAlpha);
    }

    // tiny box: fade icon, grow, split — synced with big columns (0.25 onwards)
    if (t < 0.25f) {
        picker_panel_a(frame.data(), w, h, 394, 1898, 694, 2018, 102, RECT_CORNER_RADIUS);
        draw_svg_icon(frame.data(), w, h, 544, 1958, g_cancelSvg.c_str());
    } else if (t < 0.31f) {
        float p = (t - 0.25f) / 0.06f;
        picker_panel_a(frame.data(), w, h, 394, 1898, 694, 2018, 102, RECT_CORNER_RADIUS);
        draw_svg_icon_fade(frame.data(), w, h, 544, 1958, g_cancelSvg.c_str(), 1.0f - p);
    } else if (t < 0.40f) {
        float p = (t - 0.31f) / 0.09f;
        int gx0 = 394 + (int)(p * (60 - 394));
        int gy0 = 1898 + (int)(p * (1880 - 1898));
        int gx1 = 694 + (int)(p * (1028 - 694));
        int gy1 = 2018 + (int)(p * (2110 - 2018));
        picker_panel_a(frame.data(), w, h, gx0, gy0, gx1, gy1, 102, RECT_CORNER_RADIUS);
    } else if (t < 0.55f) {
        float p = (t - 0.40f) / 0.15f;
        picker_panel_a(frame.data(), w, h, 60, 1880, 1028, 2110, 102, RECT_CORNER_RADIUS);
        int gapX0 = 544 + (int)(p * (690 - 544));
        int gapX1 = 544 + (int)(p * (720 - 544));
        if (gapX1 > gapX0) {
            for (int y = 1880; y < 2110; y++) {
                memcpy(frame.data() + ((size_t)y * w + gapX0) * 4,
                       g_pureBlurFrame.data() + ((size_t)y * w + gapX0) * 4,
                       (size_t)(gapX1 - gapX0) * 4);
            }
        }
    } else {
        picker_panel_a(frame.data(), w, h, 60, 1880, 690, 2110, 102, RECT_CORNER_RADIUS);
        picker_panel_a(frame.data(), w, h, 720, 1880, 1028, 2110, 102, RECT_CORNER_RADIUS);
    }

    // text fade-in over 0.85..1.00
    float textAlpha = 0.0f;
    if (t >= 0.85f) {
        float p = (t - 0.85f) / 0.15f;
        if (p > 1.0f) p = 1.0f;
        textAlpha = p;
    }
    if (textAlpha > 0.01f) {
        int resRowH = (g_resBox_y1 - g_resBox_y0) / 7;
        int resCx = (g_resBox_x0 + g_resBox_x1) / 2;
        for (int i = 0; i < 7; i++) {
            char line[32];
            snprintf(line, sizeof(line), "%dx%d", kPickerRes[i][0], kPickerRes[i][1]);
            int cy = g_resBox_y0 + resRowH * i + resRowH / 2;
            picker_draw_text_a(frame.data(), w, h, resCx, cy, line, textAlpha);
        }
        int fpsRowH = (g_fpsBox_y1 - g_fpsBox_y0) / 7;
        int fpsCx = (g_fpsBox_x0 + g_fpsBox_x1) / 2;
        for (int i = 0; i < 7; i++) {
            char line[16];
            snprintf(line, sizeof(line), "%d", kPickerFps[i]);
            int cy = g_fpsBox_y0 + fpsRowH * i + fpsRowH / 2;
            picker_draw_text_a(frame.data(), w, h, fpsCx, cy, line, textAlpha);
        }
        int brRowH = (g_rightBox_y1 - g_rightBox_y0) / 7;
        int brCx = (g_rightBox_x0 + g_rightBox_x1) / 2;
        for (int i = 0; i < 7; i++) {
            char line[16];
            snprintf(line, sizeof(line), "%d", kPickerBitrateMbps[i]);
            int cy = g_rightBox_y0 + brRowH * i + brRowH / 2;
            picker_draw_text_a(frame.data(), w, h, brCx, cy, line, textAlpha);
        }
    }

    // push to ion only — ticker thread handles the SF push at 60Hz 🔥
    if (ionMap && ionMapSize > 0) {
        size_t sz = frame.size() > ionMapSize ? ionMapSize : frame.size();
        memcpy(ionMap, frame.data(), sz);
    }
}

// function:run_picker_animation — 2s time-based animation loop, ticker on
// throughout. calls: render_picker_anim_frame, sfTickerThread.
static void run_picker_animation(int w, int h, void* ionMap, size_t ionMapSize) {
    g_sfTickerActive.store(true);
    std::thread sfTicker(sfTickerThread);
    auto start = std::chrono::steady_clock::now();
    const auto totalMs = std::chrono::milliseconds(2000);
    while (true) {
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - start);
        if (elapsed >= totalMs) break;
        float t = (float)elapsed.count() / 2000.0f;
        render_picker_anim_frame(t, w, h, ionMap, ionMapSize);
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    render_picker_anim_frame(1.0f, w, h, ionMap, ionMapSize);
    g_sfTickerActive.store(false);
    sfTicker.join();
    system("service call SurfaceFlinger 1008 i32 1");
}

// function:glassopt_send_uimd_run — connects to UIMD's command socket and
// sends one line "run Stream.so 240 30", then closes. bytes are buffered
// by UIMD until GlassSnap returns and its main loop resumes. calls: socket, connect, write, close.
static void glassopt_send_uimd_run() {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, "/data/admin/UIMD/command", sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(fd);
        return;
    }
    const char* cmd = "run Stream.so 240 30\n";
    write(fd, cmd, strlen(cmd));
    close(fd);
}

// function:try_native_capture — one native SF capture attempt with 80ms timeout. fills outPixels/outW/outH and outInnerMs (binder round-trip time). calls: getPhysicalDisplayIds, captureDisplay, wait_for, buffer lock.
static bool try_native_capture(std::vector<uint8_t>& outPixels,
                               uint32_t& outW, uint32_t& outH,
                               long& outInnerMs) {
    using namespace android;

    static android::DisplayId cachedDisplayId = {0};
    if (cachedDisplayId.value == 0) {
        auto ids = SurfaceComposerClient::getPhysicalDisplayIds();
        if (ids.empty()) return false;
        cachedDisplayId = ids[0];
    }

    sp<SnapListener> listener = sp<SnapListener>::make();

    auto t0 = std::chrono::steady_clock::now();
    status_t err = ScreenshotClient::captureDisplay(cachedDisplayId, listener);
    if (err != 0) return false;

    {
        std::unique_lock<std::mutex> lock(listener->mMutex);
        listener->mCondVar.wait_for(lock, std::chrono::milliseconds(NATIVE_TIMEOUT_MS),
                                    [&]{ return listener->done.load(); });
    }
    if (!listener->done.load()) return false;

    auto t1 = std::chrono::steady_clock::now();
    outInnerMs = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();

    auto& results = listener->results;
    sp<GraphicBuffer> buffer = results.buffer;
    if (buffer == nullptr) return false;

    if (results.fenceResult.ok()) {
        results.fenceResult.value()->waitForever("GlassSnap");
    }

    void* pixels = nullptr;
    status_t lockErr = buffer->lock(GraphicBuffer::USAGE_SW_READ_OFTEN, &pixels);
    if (lockErr != 0 || pixels == nullptr) return false;

    uint32_t w = buffer->getWidth();
    uint32_t h = buffer->getHeight();
    uint32_t stride = buffer->getStride();

    // pad directly to STRIDE width so source is already 1088-pitch, matching panel
    size_t srcRow = (size_t)w * 4;
    size_t dstRow = (size_t)STRIDE * 4;
    outPixels.assign(dstRow * h, 0);
    uint8_t* src = (uint8_t*)pixels;
    uint8_t* dst = outPixels.data();
    for (uint32_t y = 0; y < h; y++) {
        memcpy(dst, src, srcRow);
        dst += dstRow;
        src += (size_t)stride * 4;
    }
    buffer->unlock();
    outW = (uint32_t)STRIDE;
    outH = h;
    return true;
}

// function:pad_to_stride — copy tight source rows into a 1088-wide buffer, padding right edge with zeros. calls: memcpy.
static void pad_to_stride(const std::vector<uint8_t>& src, uint32_t srcW, uint32_t srcH,
                          std::vector<uint8_t>& dst) {
    dst.assign((size_t)STRIDE * srcH * 4, 0);
    size_t srcRow = (size_t)srcW * 4;
    size_t dstRow = (size_t)STRIDE * 4;
    for (uint32_t y = 0; y < srcH; y++) {
        memcpy(dst.data() + (size_t)y * dstRow, src.data() + (size_t)y * srcRow, srcRow);
    }
}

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


// function:overlay_tiny_box_white — paints semi-transparent white rounded rect over tiny exit box at RECT_ALPHA, corners RECT_CORNER_RADIUS. calls: sqrt.
static void overlay_tiny_box_white(uint8_t* buf, int w, int h) {
    int rectH  = (h * RECT_H_PCT) / 100;
    int rectY0 = (h - rectH) / 2;
    int rectY1 = rectY0 + rectH;

    int bx0 = (w - TINY_W) / 2;
    int by0 = rectY1 + TINY_Y_GAP;
    int bx1 = bx0 + TINY_W;
    int by1 = by0 + TINY_H;
    if (by1 > h) by1 = h;

    int r = RECT_CORNER_RADIUS;
    if (r > TINY_W / 2) r = TINY_W / 2;
    if (r > TINY_H / 2) r = TINY_H / 2;

    for (int y = by0; y < by1; y++) {
        int left  = bx0;
        int right = bx1;
        if (y < by0 + r) {
            int dy = (by0 + r) - y;
            int dx = r - (int)sqrt((double)(r * r - dy * dy));
            left  = bx0 + dx;
            right = bx1 - dx;
        } else if (y >= by1 - r) {
            int dy = y - (by1 - r - 1);
            int dx = r - (int)sqrt((double)(r * r - dy * dy));
            left  = bx0 + dx;
            right = bx1 - dx;
        }
        if (left < 0) left = 0;
        if (right > w) right = w;
        uint8_t* row = buf + (size_t)y * w * 4;
        for (int x = left; x < right; x++) {
            uint8_t* px = row + (size_t)x * 4;
            px[0] = (uint8_t)((px[0] * (255 - RECT_ALPHA)) / 255);
            px[1] = (uint8_t)((px[1] * (255 - RECT_ALPHA)) / 255);
            px[2] = (uint8_t)((px[2] * (255 - RECT_ALPHA)) / 255);
        }
    }
}

// function:overlay_center_rect — paints semi-transparent white rounded rect over centered area at RECT_ALPHA, corners RECT_CORNER_RADIUS. calls: sqrt.
static void overlay_center_rect(uint8_t* buf, int w, int h) {
    int rectW = (w * RECT_W_PCT) / 100;
    int rectH = (h * RECT_H_PCT) / 100;
    int x0 = (w - rectW) / 2;
    int y0 = (h - rectH) / 2;
    int x1 = x0 + rectW;
    int y1 = y0 + rectH;
    int r  = RECT_CORNER_RADIUS;
    if (r > rectW / 2) r = rectW / 2;
    if (r > rectH / 2) r = rectH / 2;

    for (int y = y0; y < y1; y++) {
        int left  = x0;
        int right = x1;
        if (y < y0 + r) {
            int dy = (y0 + r) - y;
            int dx = r - (int)sqrt((double)(r * r - dy * dy));
            left  = x0 + dx;
            right = x1 - dx;
        } else if (y >= y1 - r) {
            int dy = y - (y1 - r - 1);
            int dx = r - (int)sqrt((double)(r * r - dy * dy));
            left  = x0 + dx;
            right = x1 - dx;
        }
        uint8_t* row = buf + (size_t)y * w * 4;
        for (int x = left; x < right; x++) {
            uint8_t* px = row + (size_t)x * 4;
            px[0] = (uint8_t)((px[0] * (255 - RECT_ALPHA)) / 255);
            px[1] = (uint8_t)((px[1] * (255 - RECT_ALPHA)) / 255);
            px[2] = (uint8_t)((px[2] * (255 - RECT_ALPHA)) / 255);
        }
    }
}









// g_screenshotSvg / g_videoSvg / g_cancelSvg / g_unblockSvg — SVG content loaded from
// /data/admin/Icons/*.xml at lib_main start. empty string if file missing. 🎨
// (declared earlier for picker animation)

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

// function:load_icons — reads all 4 SVG files from /data/admin/Icons/ into globals. missing files stay empty. calls: read_file_to_string.
static void load_icons() {
    read_file_to_string("/data/admin/Icons/Screenshot.xml",  &g_screenshotSvg);
    read_file_to_string("/data/admin/Icons/Video.xml",       &g_videoSvg);
    read_file_to_string("/data/admin/Icons/Cancel.xml",      &g_cancelSvg);
    read_file_to_string("/data/admin/Icons/Unblock.xml",     &g_unblockSvg);
    read_file_to_string("/data/admin/Icons/SaveLocally.xml", &g_saveLocallySvg);
    read_file_to_string("/data/admin/Icons/Send2Pc.xml",     &g_send2PcSvg);
}

// function:draw_svg_icon — rasterizes svgSrc via NanoSVG+rast, tints all
// non-transparent pixels white, blits centered at (cx,cy) with bounding box ICON_SIZE.
// calls: nsvgParseFromData, nsvgCreateRasterizer, nsvgRasterize, nsvgDeleteRasterizer, nsvgDelete.
static void draw_svg_icon(uint8_t* buf, int w, int h, int cx, int cy, const char* svgSrc) {
    char svgCopy[8192];
    strncpy(svgCopy, svgSrc, sizeof(svgCopy) - 1);
    svgCopy[sizeof(svgCopy) - 1] = '\0';

    NSVGimage* image = nsvgParse(svgCopy, "px", 96.0f);
    if (!image) return;

    int size = ICON_SIZE;
    std::vector<uint8_t> tmp((size_t)size * size * 4, 0);

    NSVGrasterizer* rast = nsvgCreateRasterizer();
    if (!rast) { nsvgDelete(image); return; }

    float scale = (float)size / (image->width > 0 ? image->width : 24.0f);
    nsvgRasterize(rast, image, 0, 0, scale, tmp.data(), size, size, size * 4);
    nsvgDeleteRasterizer(rast);
    nsvgDelete(image);

    // tint: force all non-transparent pixels to white, preserve alpha
    for (int i = 0; i < size * size; i++) {
        if (tmp[i * 4 + 3] > 0) {
            tmp[i * 4 + 0] = 255;
            tmp[i * 4 + 1] = 255;
            tmp[i * 4 + 2] = 255;
        }
    }

    // blit centered at (cx, cy) onto main buffer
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

// function:draw_placeholder_rect — tiny white filled rectangle centered at (cx,cy). calls: none.
static void draw_placeholder_rect(uint8_t* buf, int w, int h, int cx, int cy) {
    int halfW = ICON_SIZE / 4;
    int halfH = ICON_SIZE / 6;
    for (int y = cy - halfH; y <= cy + halfH; y++) {
        if (y < 0 || y >= h) continue;
        for (int x = cx - halfW; x <= cx + halfW; x++) {
            if (x < 0 || x >= w) continue;
            uint8_t* px = buf + ((size_t)y * w + x) * 4;
            px[0] = 255; px[1] = 255; px[2] = 255; px[3] = 255;
        }
    }
}

// function:darken_rounded_rect — multiplies RGB inside a rounded rect by factor (1.0 = no change, 0.0 = black); alpha untouched. calls: sqrt for corners.
static void darken_rounded_rect(uint8_t* buf, int w, int h, int x0, int y0, int x1, int y1, int r, float factor) {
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
        uint8_t* row = buf + (size_t)y * w * 4;
        for (int x = left; x < right; x++) {
            uint8_t* px = row + (size_t)x * 4;
            px[0] = (uint8_t)(px[0] * factor);
            px[1] = (uint8_t)(px[1] * factor);
            px[2] = (uint8_t)(px[2] * factor);
        }
    }
}

// function:darken_rounded_rect_tb — like darken_rounded_rect but with different top/bottom corner radii. calls: sqrt.
static void darken_rounded_rect_tb(uint8_t* buf, int w, int h, int x0, int y0, int x1, int y1, int r_top, int r_bot, float factor) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    if (r_top > (x1 - x0) / 2) r_top = (x1 - x0) / 2;
    if (r_top > (y1 - y0) / 2) r_top = (y1 - y0) / 2;
    if (r_bot > (x1 - x0) / 2) r_bot = (x1 - x0) / 2;
    if (r_bot > (y1 - y0) / 2) r_bot = (y1 - y0) / 2;

    for (int y = y0; y < y1; y++) {
        int left = x0;
        int right = x1;
        int dy_top = y - y0;
        int dy_bot = y1 - 1 - y;
        if (r_top > 0 && dy_top < r_top) {
            int rem = r_top - dy_top;
            int dx = r_top - (int)sqrt((double)(r_top * r_top - rem * rem));
            if (x0 + dx > left) left = x0 + dx;
            if (x1 - dx < right) right = x1 - dx;
        }
        if (r_bot > 0 && dy_bot < r_bot) {
            int rem = r_bot - dy_bot;
            int dx = r_bot - (int)sqrt((double)(r_bot * r_bot - rem * rem));
            if (x0 + dx > left) left = x0 + dx;
            if (x1 - dx < right) right = x1 - dx;
        }
        if (right <= left) continue;
        uint8_t* row = buf + (size_t)y * w * 4;
        for (int x = left; x < right; x++) {
            uint8_t* px = row + (size_t)x * 4;
            px[0] = (uint8_t)(px[0] * factor);
            px[1] = (uint8_t)(px[1] * factor);
            px[2] = (uint8_t)(px[2] * factor);
        }
    }
}

// function:draw_svg_icon_fade — like draw_svg_icon but blends toward current pixels by fade (0=invisible, 1=solid white). calls: nsvgParse, nsvgCreateRasterizer, nsvgRasterize, nsvgDeleteRasterizer, nsvgDelete.
static void draw_svg_icon_fade(uint8_t* buf, int w, int h, int cx, int cy, const char* svgSrc, float fade) {
    if (!svgSrc || !*svgSrc || fade <= 0.001f) return;
    if (fade > 1.0f) fade = 1.0f;
    char svgCopy[8192];
    strncpy(svgCopy, svgSrc, sizeof(svgCopy) - 1);
    svgCopy[sizeof(svgCopy) - 1] = '\0';

    NSVGimage* image = nsvgParse(svgCopy, "px", 96.0f);
    if (!image) return;

    int size = ICON_SIZE;
    std::vector<uint8_t> tmp((size_t)size * size * 4, 0);

    NSVGrasterizer* rast = nsvgCreateRasterizer();
    if (!rast) { nsvgDelete(image); return; }

    float scale = (float)size / (image->width > 0 ? image->width : 24.0f);
    nsvgRasterize(rast, image, 0, 0, scale, tmp.data(), size, size, size * 4);
    nsvgDeleteRasterizer(rast);
    nsvgDelete(image);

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
            float amt = fade * ((float)a / 255.0f);
            uint8_t* px = buf + ((size_t)dstY * w + dstX) * 4;
            px[0] = (uint8_t)(px[0] * (1.0f - amt) + 255.0f * amt);
            px[1] = (uint8_t)(px[1] * (1.0f - amt) + 255.0f * amt);
            px[2] = (uint8_t)(px[2] * (1.0f - amt) + 255.0f * amt);
            px[3] = 255;
        }
    }
}

// function:draw_placeholder_rect_fade — like draw_placeholder_rect but blends toward white by fade. calls: none.
static void draw_placeholder_rect_fade(uint8_t* buf, int w, int h, int cx, int cy, float fade) {
    if (fade <= 0.001f) return;
    if (fade > 1.0f) fade = 1.0f;
    int halfW = ICON_SIZE / 4;
    int halfH = ICON_SIZE / 6;
    for (int y = cy - halfH; y <= cy + halfH; y++) {
        if (y < 0 || y >= h) continue;
        for (int x = cx - halfW; x <= cx + halfW; x++) {
            if (x < 0 || x >= w) continue;
            uint8_t* px = buf + ((size_t)y * w + x) * 4;
            px[0] = (uint8_t)(px[0] * (1.0f - fade) + 255.0f * fade);
            px[1] = (uint8_t)(px[1] * (1.0f - fade) + 255.0f * fade);
            px[2] = (uint8_t)(px[2] * (1.0f - fade) + 255.0f * fade);
            px[3] = 255;
        }
    }
}

// function:draw_icons_2x2_at — animated variant: fade shrinks icon blend, mergeT stretches top/bottom boxes toward each other. calls: darken_rounded_rect_tb, draw_svg_icon_fade, draw_placeholder_rect_fade.
static void draw_icons_2x2_at(uint8_t* buf, int w, int h, float fade, float mergeT) {
    if (mergeT < 0.0f) mergeT = 0.0f;
    if (mergeT > 1.0f) mergeT = 1.0f;

    int rectW = (w * RECT_W_PCT) / 100;
    int rectH = (h * RECT_H_PCT) / 100;
    int x0 = (w - rectW) / 2;
    int y0 = (h - rectH) / 2;

    int cxL = x0 + rectW / 4;
    int cxR = x0 + (rectW * 3) / 4;
    int cyT = y0 + rectH / 4;
    int cyB = y0 + (rectH * 3) / 4;

    int boxW = (rectW * 42) / 100;
    int boxH = (rectH * 42) / 100;
    int boxR = 24;

    int topY0 = cyT - boxH / 2;
    int topY1 = cyT + boxH / 2;
    int botY0 = cyB - boxH / 2;
    int botY1 = cyB + boxH / 2;

    int gapHalf = (botY0 - topY1) / 2;
    int ext = (int)(gapHalf * mergeT);
    int innerR = (int)(boxR * (1.0f - mergeT));
    if (innerR < 0) innerR = 0;

    darken_rounded_rect_tb(buf, w, h, cxL - boxW/2, topY0, cxL + boxW/2, topY1 + ext, boxR, innerR, 0.75f);
    darken_rounded_rect_tb(buf, w, h, cxR - boxW/2, topY0, cxR + boxW/2, topY1 + ext, boxR, innerR, 0.75f);
    darken_rounded_rect_tb(buf, w, h, cxL - boxW/2, botY0 - ext, cxL + boxW/2, botY1, innerR, boxR, 0.75f);
    darken_rounded_rect_tb(buf, w, h, cxR - boxW/2, botY0 - ext, cxR + boxW/2, botY1, innerR, boxR, 0.75f);

    draw_svg_icon_fade         (buf, w, h, cxL, cyT, g_screenshotSvg.c_str(), fade);
    draw_svg_icon_fade         (buf, w, h, cxR, cyT, g_videoSvg.c_str(),      fade);
    draw_svg_icon_fade         (buf, w, h, cxL, cyB, g_unblockSvg.c_str(),    fade);
    draw_placeholder_rect_fade (buf, w, h, cxR, cyB, fade);
}

// ============================================================
// SF PUSH TICKER THREAD
// ============================================================
// WHY THIS EXISTS:
//   While the animation draws frames into the ion buffer, SurfaceFlinger
//   may skip composing because it thinks nothing on screen changed
//   (static app, no damage rect). Result: panel keeps scanning our stale
//   ion frame, animation appears frozen or stutters heavily on static apps.
//
// WHAT IT DOES:
//   Fires "service call SurfaceFlinger 1008 i32 1" at 60Hz (every 16.67ms)
//   from a background thread. Each call forces SF to re-compose, which
//   makes the panel re-scan whatever content is in our ion buffer right now.
//   The main animation loop stays CPU-free (no fork/exec per frame).
//
// LIFECYCLE (used around every animation):
//   1. g_sfTickerActive.store(true)     -- arm flag
//   2. spawn sfTickerThread             -- thread starts firing 60Hz
//   3. run_animation(...)               -- main thread draws ion frames
//   4. g_sfTickerActive.store(false)    -- disarm flag, thread exits loop
//   5. sfTicker.join()                  -- wait for thread to fully stop
//   6. system("service call ...")       -- one final push so last frame lands
//
// REUSE:
//   Any future animation can use the same 6-step pattern. Copy the block
//   from lib_main around any run_*() call.
// ============================================================

// g_sfTickerActive — true while sfTickerThread is running. (defined earlier for picker animation)

// function:sfTickerThread — background thread body. fires "service call SurfaceFlinger 1008 i32 1" every 16.67ms (60Hz) while g_sfTickerActive is true. calls: system, usleep.
static void sfTickerThread() {
    while (g_sfTickerActive.load()) {
        system("service call SurfaceFlinger 1008 i32 1");
        usleep(16667);
    }
}

// function:run_animation — plays the 1s fade-out + merge animation on the ion buffer. blocks until done. calls: memcpy, draw_icons_2x2_at, usleep.
static void run_animation(int w, int h, void* ionMap, size_t ionMapSize) {
    if (g_baseFrame.empty()) return;
    std::vector<uint8_t> frame = g_baseFrame;
    const int total_steps = 30;
    for (int step = 0; step <= total_steps; step++) {
        float t = (float)step / (float)total_steps;
        float fade;
        float mergeT;
        if (t <= 0.5f) {
            fade = 1.0f - (t * 2.0f);
            mergeT = 0.0f;
        } else {
            fade = 0.0f;
            mergeT = (t - 0.5f) * 2.0f;
        }

        memcpy(frame.data(), g_baseFrame.data(), g_baseFrame.size());
        draw_icons_2x2_at(frame.data(), w, h, fade, mergeT);

        if (ionMap && ionMapSize > 0) {
            size_t sz = frame.size() > ionMapSize ? ionMapSize : frame.size();
            memcpy(ionMap, frame.data(), sz);
        }
        usleep(16667);
    }
}

// function:run_fadein_icons — 250ms fade-in of SaveLocally + Send2Pc icons on the two tall buttons (drawn over merged state). calls: memcpy, draw_icons_2x2_at, draw_svg_icon_fade, usleep.
static void run_fadein_icons(int w, int h, void* ionMap, size_t ionMapSize) {
    if (g_baseFrame.empty()) return;
    std::vector<uint8_t> frame = g_baseFrame;
    const int total_steps = 15;

    int rectW = (w * RECT_W_PCT) / 100;
    int rectH = (h * RECT_H_PCT) / 100;
    int x0 = (w - rectW) / 2;
    int y0 = (h - rectH) / 2;
    int cxL = x0 + rectW / 4;
    int cxR = x0 + (rectW * 3) / 4;
    int cyT = y0 + rectH / 4;
    int cyB = y0 + (rectH * 3) / 4;
    int iconCy = (cyT + cyB) / 2;

    for (int step = 0; step <= total_steps; step++) {
        float fade = (float)step / (float)total_steps;
        memcpy(frame.data(), g_baseFrame.data(), g_baseFrame.size());
        draw_icons_2x2_at(frame.data(), w, h, 0.0f, 1.0f);
        draw_svg_icon_fade(frame.data(), w, h, cxL, iconCy, g_saveLocallySvg.c_str(), fade);
        draw_svg_icon_fade(frame.data(), w, h, cxR, iconCy, g_send2PcSvg.c_str(),     fade);
        if (ionMap && ionMapSize > 0) {
            size_t sz = frame.size() > ionMapSize ? ionMapSize : frame.size();
            memcpy(ionMap, frame.data(), sz);
        }
        usleep(16667);
    }
}

// function:draw_icons_2x2 — darkens 4 inner button boxes on the panel, then draws the icon on top of each.
// calls: darken_rounded_rect, draw_svg_icon, draw_placeholder_rect.
static void draw_icons_2x2(uint8_t* buf, int w, int h) {
    int rectW = (w * RECT_W_PCT) / 100;
    int rectH = (h * RECT_H_PCT) / 100;
    int x0 = (w - rectW) / 2;
    int y0 = (h - rectH) / 2;

    int cxL = x0 + rectW / 4;         // left column center
    int cxR = x0 + (rectW * 3) / 4;   // right column center
    int cyT = y0 + rectH / 4;         // top row center
    int cyB = y0 + (rectH * 3) / 4;   // bottom row center

    // darker inner button boxes behind each icon 🎨
    int boxW = (rectW * 42) / 100;
    int boxH = (rectH * 42) / 100;
    int boxR = 24;
    darken_rounded_rect(buf, w, h, cxL - boxW/2, cyT - boxH/2, cxL + boxW/2, cyT + boxH/2, boxR, 0.75f);
    darken_rounded_rect(buf, w, h, cxR - boxW/2, cyT - boxH/2, cxR + boxW/2, cyT + boxH/2, boxR, 0.75f);
    darken_rounded_rect(buf, w, h, cxL - boxW/2, cyB - boxH/2, cxL + boxW/2, cyB + boxH/2, boxR, 0.75f);
    darken_rounded_rect(buf, w, h, cxR - boxW/2, cyB - boxH/2, cxR + boxW/2, cyB + boxH/2, boxR, 0.75f);

    draw_svg_icon       (buf, w, h, cxL, cyT, g_screenshotSvg.c_str());  // top-left: screenshot SVG
    draw_svg_icon       (buf, w, h, cxR, cyT, g_videoSvg.c_str());       // top-right: video SVG
    draw_svg_icon       (buf, w, h, cxL, cyB, g_unblockSvg.c_str());     // bottom-left: unblock-internet SVG
    draw_placeholder_rect(buf, w, h, cxR, cyB);                          // bottom-right: placeholder
}

// function:draw_cancel_icon_in_tiny_box — draws kCancelSvg centered in the tiny
// exit box below the main rect. calls: draw_svg_icon.
static void draw_cancel_icon_in_tiny_box(uint8_t* buf, int w, int h) {
    int rectH = (h * RECT_H_PCT) / 100;
    int rectY0 = (h - rectH) / 2;
    int rectY1 = rectY0 + rectH;

    int bx0 = (w - TINY_W) / 2;
    int by0 = rectY1 + TINY_Y_GAP;
    int bx1 = bx0 + TINY_W;
    int by1 = by0 + TINY_H;
    if (by1 > h) by1 = h;

    int cx = (bx0 + bx1) / 2;
    int cy = (by0 + by1) / 2;
    draw_svg_icon(buf, w, h, cx, cy, g_cancelSvg.c_str());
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

// statics:g_ionFd/g_ionBufFd/g_ionMap/g_ionMapSize — live ion buffer used while frozen; buffer fd is fed to /proc/frameblocker_srcfd.
static int      g_ionFd      = -1;
static int      g_ionBufFd   = -1;
static void*    g_ionMap     = nullptr;
static size_t   g_ionMapSize = 0;

// function:ionAllocFrame — opens /dev/ion, allocs size from heap 10 (multimedia), gets an fd, mmaps, copies pixels in, syncs. returns buffer fd or -1. calls: open, ioctl, mmap, memcpy.
static int ionAllocFrame(const uint8_t* pixels, size_t size) {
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

    memcpy(p, pixels, size);

    struct IonFdData syncData = {};
    syncData.handle = alloc.handle;
    syncData.fd = fdData.fd;
    ioctl(devfd, ION_IOC_SYNC_, &syncData);

    g_ionFd = devfd;
    g_ionMap = p;
    g_ionMapSize = size;
    return fdData.fd;
}

// function:writeProcInt — writes one integer as ASCII line to a /proc file path. calls: open, write, close.
static void writeProcInt(const char* path, int value) {
    char buf[16];
    int n = snprintf(buf, sizeof(buf), "%d\n", value);
    int fd = open(path, O_WRONLY);
    if (fd >= 0) { write(fd, buf, n); close(fd); }
}

// function:freeze_sf — loads FrameBlocker.ko via ModHelper if missing, allocs ion buffer, copies frame in, feeds fd to /proc/frameblocker_srcfd, writes "1" to /proc/frameblocker. calls: access, system, usleep, ionAllocFrame, writeProcInt.
static void freeze_sf(const uint8_t* pixels, size_t size) {
    if (access("/proc/frameblocker", F_OK) != 0) {
        system("/data/admin/daemons/ModHelper load /data/admin/modules/FrameBlocker.ko");
        usleep(200000);
        system("echo \"RESTART Launcher\" | nc -U /data/admin/almighty/su");
        _exit(0);
    }
    g_ionBufFd = ionAllocFrame(pixels, size);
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

// static:g_fbPtr / g_fbFd — persistent fb0 mapping, opened once at first use, kept alive so the 90Hz refresh loop doesn't churn mmap/munmap every frame.
static uint8_t* g_fbPtr = nullptr;
static int g_fbFd = -1;

// function:display_to_fb0 — memcpy into the persistent fb0 mapping and pan. opens+mmaps once on first call, reuses after. calls: open, ioctl, mmap, memcpy.
static bool __attribute__((unused)) display_to_fb0(const uint8_t* pixels, size_t size) {
    if (g_fbPtr == nullptr) {
        g_fbFd = open(FB_DEVICE, O_RDWR);
        if (g_fbFd < 0) return false;
        g_fbPtr = (uint8_t*)mmap(NULL, FB_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, g_fbFd, 0);
        if (g_fbPtr == MAP_FAILED) { g_fbPtr = nullptr; close(g_fbFd); g_fbFd = -1; return false; }
    }

    struct fb_var_screeninfo vinfo;
    ioctl(g_fbFd, FBIOGET_VSCREENINFO, &vinfo);

    memcpy(g_fbPtr, pixels, size > FB_SIZE ? FB_SIZE : size);
    ioctl(g_fbFd, FBIOPAN_DISPLAY, &vinfo);
    return true;
}

// function:paste_rounded — copies src pixels into dst only inside a rounded rectangle. corners via circle equation. calls: sqrt, memcpy.
static void paste_rounded(uint8_t* dst, const uint8_t* src, int w, int h,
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

        if (y < y0 + r) {
            int dy = (y0 + r) - y;
            int dx = r - (int)sqrt((double)(r * r - dy * dy));
            left  = x0 + dx;
            right = x1 - dx;
        } else if (y >= y1 - r) {
            int dy = y - (y1 - r - 1);
            int dx = r - (int)sqrt((double)(r * r - dy * dy));
            left  = x0 + dx;
            right = x1 - dx;
        }

        if (right > left) {
            memcpy(dst + ((size_t)y * w + left) * 4,
                   src + ((size_t)y * w + left) * 4,
                   (size_t)(right - left) * 4);
        }
    }
}

// function:paint_black_rounded — zeroes RGBA inside a rectangle (solid black). r=0 = sharp corners. calls: sqrt, memset.
static void paint_black_rounded(uint8_t* dst, int w, int h,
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

        if (right > left) {
            memset(dst + ((size_t)y * w + left) * 4, 0, (size_t)(right - left) * 4);
        }
    }
}

// function:lib_main — UIMD entry point. capture → pad → blur → freeze SF + HWC off
// → fb0 write → sleep 5s → unfreeze SF + HWC on → exit. no disk save.
// tries native first (80ms timeout), falls back to `screencap` binary.
// calls: try_native_capture, fallback_capture, pad_to_stride, glass_blur,
// freeze_sf, display_to_fb0, unfreeze_sf.
extern "C" int lib_main(int argc, char** argv) {
    (void)argc; (void)argv;

    // disable hw overlays before anything so SurfaceFlinger uses GPU composition
    system("service call SurfaceFlinger 1008 i32 1");

    // load SVG icons from /data/admin/Icons/*.xml 🎨
    load_icons();

    std::vector<uint8_t> pixels;
    uint32_t w = 0, h = 0;
    long innerMs = -1;

    if (!try_native_capture(pixels, w, h, innerMs)) {
        fprintf(stderr, "[GlassSnap] native capture failed, exiting\n");
        return 1;
    }

    fprintf(stderr, "[GlassSnap] native inner=%ldms size=%ux%u\n",
            innerMs, w, h);

    // save untouched tight frame for potential vd:sn send on icon tap
    g_savedFrame = pixels;
    g_savedW = w;
    g_savedH = h;

    // capture already produced STRIDE-pitched buffer — no separate pad step
    std::vector<uint8_t> padded = pixels;
    pixels.clear();

    // 3-pass box blur over the WHOLE frame (frosted glass everywhere)
    glass_blur(padded.data(), STRIDE, h, BLUR_RADIUS);

    // cache pure blurred frame for picker background (before any panels)
    g_pureBlurFrame = padded;

    // white frosted panels on top: center rect + tiny exit box
    overlay_center_rect(padded.data(), STRIDE, h);
    overlay_tiny_box_white(padded.data(), STRIDE, h);

    // draw cancel icon in the tiny exit box BEFORE caching base (cancel box stays put across animation)
    draw_cancel_icon_in_tiny_box(padded.data(), STRIDE, h);

    // cache base frame: blur + panel + tiny box + cancel icon, no 4 boxes/icons
    g_baseFrame = padded;

    // draw 4 white icons in a 2x2 grid inside the rect (initial frame)
    draw_icons_2x2(padded.data(), STRIDE, h);

    freeze_sf(padded.data(), padded.size());

    // force surfaceflinger to push one frame now that our ion fd is swapped in
    system("service call SurfaceFlinger 1008 i32 1");

    bool ok = true;

    // compute click rect bounds (matches restore_outside_rect/draw_icons_2x2)
    int rectW = (STRIDE * RECT_W_PCT) / 100;
    int rectH = (h * RECT_H_PCT) / 100;
    g_rect_x0 = (STRIDE - rectW) / 2;
    g_rect_y0 = (h - rectH) / 2;
    g_rect_x1 = g_rect_x0 + rectW;
    g_rect_y1 = g_rect_y0 + rectH;

    // compute tiny exit box bounds (matches restore_tiny_box_from_blur)
    g_tiny_x0 = (STRIDE - TINY_W) / 2;
    g_tiny_y0 = g_rect_y1 + TINY_Y_GAP;
    g_tiny_x1 = g_tiny_x0 + TINY_W;
    g_tiny_y1 = g_tiny_y0 + TINY_H;
    if (g_tiny_y1 > h) g_tiny_y1 = h;

    // compute top-left + top-right icon bounds (matches draw_icons_2x2 + draw_svg_icon)
    {
        int half = ICON_SIZE / 2;
        int cxL = g_rect_x0 + rectW / 4;
        int cxR = g_rect_x0 + (rectW * 3) / 4;
        int cyT = g_rect_y0 + rectH / 4;
        g_icon_x0 = cxL - half;
        g_icon_y0 = cyT - half;
        g_icon_x1 = cxL + half;
        g_icon_y1 = cyT + half;
        g_iconTR_x0 = cxR - half;
        g_iconTR_y0 = cyT - half;
        g_iconTR_x1 = cxR + half;
        g_iconTR_y1 = cyT + half;
        int cyB = g_rect_y0 + (rectH * 3) / 4;
        g_iconBL_x0 = cxL - half;
        g_iconBL_y0 = cyB - half;
        g_iconBL_x1 = cxL + half;
        g_iconBL_y1 = cyB + half;
        g_iconBR_x0 = cxR - half;
        g_iconBR_y0 = cyB - half;
        g_iconBR_x1 = cxR + half;
        g_iconBR_y1 = cyB + half;

        // tall-button (post-merge) bounds — matches draw_icons_2x2_at at mergeT=1
        int boxW = (rectW * 42) / 100;
        int boxH = (rectH * 42) / 100;
        g_tallL_x0 = cxL - boxW / 2;
        g_tallL_y0 = cyT - boxH / 2;
        g_tallL_x1 = cxL + boxW / 2;
        g_tallL_y1 = cyB + boxH / 2;
        g_tallR_x0 = cxR - boxW / 2;
        g_tallR_y0 = cyT - boxH / 2;
        g_tallR_x1 = cxR + boxW / 2;
        g_tallR_y1 = cyB + boxH / 2;
    }

    // start GlassOpt socket thread
    remove("/sdcard/glassopt.log");
    g_socket_should_stop.store(false);
    g_click_detected.store(false);
    g_save_clicked.store(false);
    g_blast_clicked.store(false);
    g_awaiting_choice.store(false);
    g_animation_running.store(false);
    g_iconTR_clicked.store(false);
    g_iconBL_clicked.store(false);
    std::thread socketThread(glassopt_socket_loop);

    // wait up to 1s for the GlassOpt socket to appear, then tell TouchServer to route touch to us
    for (int i = 0; i < 50; i++) {
        if (access(GLASSOPT_SOCK_PATH, F_OK) == 0) break;
        usleep(20000);
    }
    glassopt_send_touchserver("hyjackall 1 " GLASSOPT_SOCK_PATH);

    // wait stage 1: for animation trigger, video/unblock/tiny click, or 25s timeout
    {
        std::unique_lock<std::mutex> lock(g_click_mutex);
        g_click_cv.wait_for(lock, std::chrono::seconds(25),
                            []{ return g_click_detected.load(); });
    }
    if (!g_click_detected.load()) {
        glassopt_log("25s no click — starting exit path");
        fprintf(stderr, "[GlassSnap] 25s no click — exiting\n");
    }

    // if screenshot tapped: run fade+merge animation, then wait stage 2 for save/blast/tiny choice
    if (g_animation_running.load()) {
        glassopt_log("running fade + merge animation");
        // ticker: forces SF to re-compose at 60Hz during animation (see comment block above)
        g_sfTickerActive.store(true);
        std::thread sfTicker(sfTickerThread);
        run_animation(STRIDE, h, g_ionMap, g_ionMapSize);
        run_fadein_icons(STRIDE, h, g_ionMap, g_ionMapSize);
        g_sfTickerActive.store(false);
        sfTicker.join();
        system("service call SurfaceFlinger 1008 i32 1");
        g_awaiting_choice.store(true);
        g_click_detected.store(false);
        {
            std::unique_lock<std::mutex> lock(g_click_mutex);
            g_click_cv.wait_for(lock, std::chrono::seconds(25),
                                []{ return g_click_detected.load(); });
        }
        if (g_save_clicked.load()) {
            glassopt_log("save clicked");
            save_local_screenshot();
        } else if (g_blast_clicked.load()) {
            glassopt_log("blast clicked");
            glassopt_send_frame_to_pc();
        } else {
            glassopt_log("no choice made — exiting");
        }
    } else if (g_iconTR_clicked.load()) {
        // picker mode — animate 4 boxes in, then wait for taps
        g_pickedW = 0;
        g_pickedH = 0;
        g_pickedFps = 0;
        g_pickedBitrateMbps = 0;
        g_pickerTapX.store(-1);
        g_pickerTapY.store(-1);
        picker_compute_bounds(h);
        run_picker_animation(STRIDE, h, g_ionMap, g_ionMapSize);
        draw_picker_frame(STRIDE, h, g_ionMap, g_ionMapSize);
        g_pickerActive.store(true);
        while (true) {
            g_click_detected.store(false);
            {
                std::unique_lock<std::mutex> lock(g_click_mutex);
                g_click_cv.wait_for(lock, std::chrono::seconds(60),
                                    []{ return g_click_detected.load(); });
            }
            if (!g_click_detected.load()) break;
            int tx = g_pickerTapX.load();
            int ty = g_pickerTapY.load();
            if (tx < 0 || ty < 0) continue;
            int action = picker_handle_tap(tx, ty);
            if (action == 1) {
                draw_picker_frame(STRIDE, h, g_ionMap, g_ionMapSize);
            } else if (action == 2) {
                picker_send_stream(g_pickedW, g_pickedFps, g_pickedBitrateMbps);
                break;
            } else if (action == 3) {
                break;
            }
        }
        g_pickerActive.store(false);
    } else if (g_iconBL_clicked.load()) {
        std::string info = glassopt_ask_focused_app();
        glassopt_log("BL: FAPP reply = " + info);
        if (!info.empty() && info != "noapp") {
            size_t lastColon = info.rfind(':');
            if (lastColon != std::string::npos) {
                int uid = atoi(info.substr(lastColon + 1).c_str());
                glassopt_log("BL: unblocking uid " + std::to_string(uid));
                glassopt_unblock_uid(uid);
            }
        }
    }

    // stopping: unfreeze SF + release hyjackall
    unfreeze_sf();
    glassopt_send_touchserver("hyjackall 0");

    // stop socket thread cleanly
    g_socket_should_stop.store(true);
    socketThread.join();

    // re-enable hw overlays on exit so system goes back to normal composition
    system("service call SurfaceFlinger 1008 i32 0");

    return ok ? 0 : 1;
}