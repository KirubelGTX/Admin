#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <linux/fb.h>
#include <pthread.h>
#include <chrono>
#include <string>
#include <vector>
#include <binder/IBinder.h>
#include <binder/ProcessState.h>
#include <binder/Status.h>
#include <utils/StrongPointer.h>
#include <utils/RefBase.h>
#include <utils/Errors.h>
#include <utils/String8.h>
#include <gui/BufferQueue.h>
#include <gui/IGraphicBufferProducer.h>
#include <gui/IGraphicBufferConsumer.h>
#include <gui/CpuConsumer.h>
#include <gui/DisplayCaptureArgs.h>
#include <gui/ScreenCaptureResults.h>
#include <gui/IScreenCaptureListener.h>
#include <ui/GraphicBuffer.h>
#include <ui/PixelFormat.h>
#include <ui/Rect.h>
#include <ui/LayerStack.h>
#include <condition_variable>

namespace android {
struct DisplayId { uint64_t value; };
class SurfaceControl : public RefBase {};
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

class SurfaceComposerClient : public RefBase {
public:
    static sp<IBinder> createDisplay(const String8& displayName, bool isSecure)
        asm("_ZN7android21SurfaceComposerClient13createDisplayERKNS_7String8Eb");
    static void destroyDisplay(const sp<IBinder>&)
        asm("_ZN7android21SurfaceComposerClient14destroyDisplayERKNS_2spINS_7IBinderEEE");
    static std::vector<DisplayId> getPhysicalDisplayIds()
        asm("_ZN7android21SurfaceComposerClient21getPhysicalDisplayIdsEv");

    class Transaction {
    public:
        Transaction() asm("_ZN7android21SurfaceComposerClient11TransactionC1Ev");
        void setDisplaySurface(const sp<IBinder>&, const sp<IGraphicBufferProducer>&)
            asm("_ZN7android21SurfaceComposerClient11Transaction17setDisplaySurfaceERKNS_2spINS_7IBinderEEERKNS2_INS_22IGraphicBufferProducerEEE");
        void setDisplayLayerStack(const sp<IBinder>&, uint32_t)
            asm("_ZN7android21SurfaceComposerClient11Transaction20setDisplayLayerStackERKNS_2spINS_7IBinderEEENS_2ui10LayerStackE");
        void setDisplayProjection(const sp<IBinder>&, uint32_t, const Rect&, const Rect&)
            asm("_ZN7android21SurfaceComposerClient11Transaction20setDisplayProjectionERKNS_2spINS_7IBinderEEENS_2ui8RotationERKNS_4RectESB_");
        int apply(bool, bool)
            asm("_ZN7android21SurfaceComposerClient11Transaction5applyEbb");
    private:
        char _pad[4096];
    };
};
}


#define FB_DEVICE       "/dev/graphics/fb0"
#define SOCKET_PATH     "/data/admin/UIMD/command"
#define SNAP_DIR        "/sdcard/admin/UIMD"
#define SOCKET_DIR      "/data/admin/UIMD"
#define LIB_DIR         "/data/admin/lib64"

#define WIDTH           1080
#define HEIGHT          2460
#define STRIDE          1088
#define FB_SIZE         (STRIDE * HEIGHT * 4)

int server_fd = -1;
void shutdown_capture();



void cleanup(int sig) {
    shutdown_capture();
    if (server_fd >= 0) close(server_fd);
    unlink(SOCKET_PATH);

    exit(0);
}

void make_dirs() {
    mkdir("/data/admin", 0777);
    chmod("/data/admin", 0777);
    mkdir(SOCKET_DIR, 0777);
    chmod(SOCKET_DIR, 0777);
    mkdir(SNAP_DIR,   0755);
    mkdir(LIB_DIR,    0755);
}

// auto-incrementing snap name
void get_snap_path(char *out, size_t len) {
    int counter = 1;
    while (1) {
        snprintf(out, len, "%s/snap_%03d.raw", SNAP_DIR, counter);
        if (access(out, F_OK) != 0) break;  // file doesn't exist yet — use this name
        counter++;
    }
}

#include <dlfcn.h>
#include <thread>
#include <mutex>
#include <atomic>

// ===== CASHMEM + LocalBlaster plumbing =====
static std::atomic<int> g_daemonCmdSock{-1};
static std::mutex       g_daemonCmdMutex;

// function:cashmem_request_fd — connects to CASHMEM, sends "give <name>", receives the block's fd via SCM_RIGHTS. retries forever. calls: socket, connect, send, recvmsg.
__attribute__((unused))
static int cashmem_request_fd(const char* name) {
    while (true) {
        int sock = socket(AF_UNIX, SOCK_STREAM, 0);
        if (sock < 0) { sleep(3); continue; }

        struct sockaddr_un addr;
        memset(&addr, 0, sizeof(addr));
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, "/data/admin/SMD/command", sizeof(addr.sun_path) - 1);

        if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            close(sock);
            sleep(3);
            continue;
        }

        std::string cmd = std::string("give ") + name + "\n";
        send(sock, cmd.c_str(), cmd.size(), 0);

        char textbuf[256];
        struct iovec io;
        io.iov_base = textbuf;
        io.iov_len  = sizeof(textbuf) - 1;

        char cbuf[CMSG_SPACE(sizeof(int))];
        memset(cbuf, 0, sizeof(cbuf));

        struct msghdr msg;
        memset(&msg, 0, sizeof(msg));
        msg.msg_iov        = &io;
        msg.msg_iovlen     = 1;
        msg.msg_control    = cbuf;
        msg.msg_controllen = sizeof(cbuf);

        ssize_t n = recvmsg(sock, &msg, 0);
        close(sock);
        if (n <= 0) { sleep(3); continue; }

        struct cmsghdr* cmsg = CMSG_FIRSTHDR(&msg);
        if (!cmsg || cmsg->cmsg_level != SOL_SOCKET || cmsg->cmsg_type != SCM_RIGHTS) {
            sleep(3);
            continue;
        }
        int fd = -1;
        memcpy(&fd, CMSG_DATA(cmsg), sizeof(int));
        return fd;
    }
}

// function:daemon_cmd_loop — keeps a persistent command-socket connection to LocalBlaster alive, retrying every 3s on any failure. calls: socket, connect, recv.
static void daemon_cmd_loop() {
    while (true) {
        int sock = socket(AF_UNIX, SOCK_STREAM, 0);
        if (sock < 0) { sleep(3); continue; }

        struct sockaddr_un addr;
        memset(&addr, 0, sizeof(addr));
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, "/data/admin/LocalBlaster/command", sizeof(addr.sun_path) - 1);

        while (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            close(sock);
            sleep(3);
            sock = socket(AF_UNIX, SOCK_STREAM, 0);
            if (sock < 0) { sock = -1; break; }
        }
        if (sock < 0) { sleep(3); continue; }

        {
            std::lock_guard<std::mutex> l(g_daemonCmdMutex);
            g_daemonCmdSock.store(sock);
        }

        char drain[64];
        while (recv(sock, drain, sizeof(drain), 0) > 0) {}

        {
            std::lock_guard<std::mutex> l(g_daemonCmdMutex);
            g_daemonCmdSock.store(-1);
        }
        close(sock);
        sleep(3);
    }
}

// function:daemon_send_cmd — sends one line to LocalBlaster over the persistent command socket, retrying if the socket is not up yet. calls: send.
__attribute__((unused))
static bool daemon_send_cmd(const std::string& line) {
    std::string msg = line + "\n";
    while (true) {
        {
            std::lock_guard<std::mutex> l(g_daemonCmdMutex);
            int s = g_daemonCmdSock.load();
            if (s >= 0) {
                ssize_t n = send(s, msg.c_str(), msg.size(), MSG_NOSIGNAL);
                if (n > 0) return true;
            }
        }
        sleep(3);
    }
}

/*
 * ============================================================================
 *  HOW UIMD CAPTURES FRAMES FROM A VIRTUAL DISPLAY
 * ============================================================================
 *
 *  A "virtual display" is a SurfaceFlinger-level output that behaves like an
 *  extra screen, but whose content is written into a buffer queue we own
 *  instead of being scanned out to a real panel. We use it as a live screen
 *  capture pipeline: SF composes the real screen, mirrors it into the virtual
 *  display, and delivers each composited frame to us as a raw pixel buffer.
 *
 *  The whole flow, step by step:
 *
 *  1) CREATE A BUFFER QUEUE
 *     BufferQueue::createBufferQueue(&producer, &consumer);
 *     BufferQueue is Android's standard buffer handoff primitive. The
 *     "producer" end is what we hand to SurfaceFlinger; the "consumer" end
 *     stays with us and receives frames.
 *
 *  2) WRAP THE CONSUMER IN A CpuConsumer
 *     g_cpu = CpuConsumer::create(consumer, 3, String8("UIMDCap"));
 *     A CpuConsumer lets us "lock" a queued gralloc buffer for direct CPU
 *     read/write. The 3 is the max simultaneously-locked buffer count.
 *
 *  3) CONFIGURE THE BUFFER SIZE / FORMAT
 *     g_cpu->setDefaultBufferSize(w, h);
 *     g_cpu->setDefaultBufferFormat(PIXEL_FORMAT_RGBA_8888);
 *     Tells the queue what buffer geometry SF should allocate per frame.
 *
 *  4) CREATE THE VIRTUAL DISPLAY
 *     g_dpy = SurfaceComposerClient::createVirtualDisplay("UIMDCap", false);
 *     Returns an IBinder "display token" identifying the display in SF.
 *
 *  5) ATTACH THE PRODUCER + MIRROR THE PHYSICAL DISPLAY (single Transaction)
 *     Transaction t;
 *     t.setDisplaySurface(g_dpy, producer);   // where SF writes composed frames
 *     t.setDisplayProjection(g_dpy, rotation, srcRect, dstRect);
 *         // srcRect: region of the physical layer stack to sample
 *         //          (e.g. {0,0,1080,2460} = full screen)
 *         // dstRect: where it lands in our output buffer
 *         //          (scaling happens here: e.g. {0,0,360,820} downscales)
 *     t.setDisplayLayerStack(g_dpy, layerStack);  // give the VD its own stack
 *     mirrorRoot = getDefault()->mirrorDisplay(ids[0]);
 *     t.setLayerStack(mirrorRoot, layerStack);
 *         // mirrorDisplay() returns a SurfaceControl that mirrors the real
 *         // display. Putting it on the same layer stack as the virtual display
 *         // is what makes the VD "see" what the physical screen is showing.
 *     t.apply();
 *     Everything above is atomic: either all or none of it takes effect.
 *
 *  6) RECEIVE FRAMES IN A LOOP
 *     CpuConsumer::LockedBuffer buf;
 *     status_t err = g_cpu->lockNextBuffer(&buf);
 *     lockNextBuffer() blocks until SF pushes a frame into the queue.
 *     On success, buf contains:
 *       - buf.data   : CPU-mapped pixel pointer
 *       - buf.width  : visible width in pixels
 *       - buf.height : visible height in pixels
 *       - buf.stride : row pitch in PIXELS (>= width; padding due to alignment)
 *       - buf.format : pixel format (RGBA_8888 -> 4 bytes per pixel)
 *
 *     To read a frame:
 *       for each row y in [0, buf.height):
 *           row_ptr   = buf.data + (size_t)y * buf.stride * 4;  // 4 = bytes/pixel
 *           row_bytes = buf.width * 4;
 *           // row_ptr[0 .. row_bytes-1] are the pixel bytes for this row
 *
 *     Note: stride > width is common (e.g. width=1080, stride=1088 on this
 *     device). The extra pixels are alignment padding and must NOT be treated
 *     as visible image data. That's why we always skip stride - width pixels
 *     between rows when copying out.
 *
 *     Then release the buffer back to the queue:
 *         g_cpu->unlockBuffer(buf);
 *
 *  7) PACING
 *     SurfaceFlinger pushes frames whenever the screen content changes, not
 *     at a fixed rate. To cap at N fps, sleep between lockNextBuffer() calls
 *     using clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, ...) so drift
 *     doesn't accumulate.
 *
 *  8) TEARDOWN
 *     SurfaceComposerClient::destroyVirtualDisplay(g_dpy);
 *     Drop references to mirrorRoot, cpu, consumer, producer.
 *     SF releases the display and its buffers; nothing lingers.
 *
 *  COST / NOTES
 *  - While a virtual display is alive and mirroring, SurfaceFlinger composes
 *    two targets every frame (the real panel + the virtual display), so the
 *    GPU does roughly double the work. This is the same reason `screenrecord`
 *    makes the device feel laggy. Create the virtual display only while you
 *    need it, then destroy it.
 *  - The CpuConsumer runs entirely on the CPU side: after SF writes the frame
 *    into the gralloc buffer, we read it byte-by-byte from user space. This is
 *    fine for moderate resolutions / framerates but is a real cost at 1080p+.
 *  - Every SurfaceComposerClient call is a binder round-trip to SF, so
 *    ProcessState::self()->startThreadPool() must be running before any of
 *    this (we start it in main()).
 *  - The Transaction object is ~4KB of state; we placement-new it into an
 *    aligned buffer to avoid heap churn.
 * ============================================================================
 */

// ===== persistent capture state =====
static android::sp<android::IGraphicBufferProducer> g_producer;
static android::sp<android::IGraphicBufferConsumer> g_consumer;
static android::sp<android::CpuConsumer>             g_cpu;
static android::sp<android::IBinder>                 g_dpy;

static pthread_mutex_t g_frame_mutex = PTHREAD_MUTEX_INITIALIZER;
static uint8_t*  g_latest_frame = nullptr;
static uint32_t  g_frame_w = 0;
static uint32_t  g_frame_h = 0;
static uint64_t  g_frame_counter = 0;

static volatile int g_running = 1;
static pthread_t    g_capture_thread;
static int          g_target_w = 0;
static int          g_target_h = 0;
static int          g_target_fps = 0;
static volatile int g_session_active = 0;

// function:init_capture — initializes virtual display capture for 540p downscale. calls: createBufferQueue, CpuConsumer, setDefaultBufferSize, setDefaultBufferFormat, createDisplay, setDisplaySurface, setDisplayProjection, setDisplayLayerStack, apply.
static bool init_capture() {
    using namespace android;

    BufferQueue::createBufferQueue(&g_producer, &g_consumer);
    if (g_producer == nullptr || g_consumer == nullptr) {
        return false;
    }

    g_cpu = sp<CpuConsumer>::make(g_consumer, 3);
    if (g_cpu == nullptr) {
        return false;
    }
    g_cpu->setDefaultBufferSize(540, 1230);
    g_cpu->setDefaultBufferFormat(PIXEL_FORMAT_RGBA_8888);

    g_dpy = SurfaceComposerClient::createDisplay(String8("UIMDCap"), false);
    if (g_dpy == nullptr) {
        return false;
    }

    alignas(64) static char txn_buf[4096];
    SurfaceComposerClient::Transaction *t =
        new (txn_buf) SurfaceComposerClient::Transaction();

    t->setDisplaySurface(g_dpy, g_producer);

    Rect src_rect{0, 0, 1080, 2460};   // capture full physical screen
    Rect dst_rect{0, 0, 540, 1230};    // downscale to 540p output
    t->setDisplayProjection(g_dpy, 0, src_rect, dst_rect);
    t->setDisplayLayerStack(g_dpy, 0);

    t->apply(true, false);
    return true;
}

static void* capture_thread_fn(void*) {
    using namespace android;

    const long target_ns = 1000000000L / g_target_fps;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    int idx = 0;

    while (g_running) {
        CpuConsumer::LockedBuffer buf;
        status_t err = g_cpu->lockNextBuffer(&buf);
        if (err != 0) {
            usleep(1000);
            continue;
        }

        idx++;
        // store tight RGBA copy for cmd_snap to grab 📸
        {
            size_t tightRow = (size_t)buf.width * 4;
            size_t sz = tightRow * buf.height;
            pthread_mutex_lock(&g_frame_mutex);
            if (g_latest_frame == nullptr || g_frame_w != buf.width || g_frame_h != buf.height) {
                free(g_latest_frame);
                g_latest_frame = (uint8_t*)malloc(sz);
            }
            if (g_latest_frame) {
                uint8_t* dst = g_latest_frame;
                uint8_t* src = (uint8_t*)buf.data;
                for (uint32_t y = 0; y < buf.height; y++) {
                    memcpy(dst, src, tightRow);
                    dst += tightRow;
                    src += (size_t)buf.stride * 4;
                }
                g_frame_w = buf.width;
                g_frame_h = buf.height;
                g_frame_counter++;
            }
            pthread_mutex_unlock(&g_frame_mutex);
        }
        g_cpu->unlockBuffer(buf);

        next.tv_nsec += target_ns;
        if (next.tv_nsec >= 1000000000L) {
            next.tv_sec++;
            next.tv_nsec -= 1000000000L;
        }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, nullptr);
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        if (now.tv_sec > next.tv_sec ||
            (now.tv_sec == next.tv_sec && now.tv_nsec > next.tv_nsec)) {
            next = now;
        }
    }
    return nullptr;
}

// function:stop_session — stops active capture session and frees buffer queue. calls: destroyDisplay, pthread_join, clear, free.
static void stop_session() {
    using namespace android;
    if (!g_running && g_dpy == nullptr) return;
    g_running = 0;
    if (g_dpy != nullptr) {
        SurfaceComposerClient::destroyDisplay(g_dpy);
        g_dpy.clear();
    }
    // wait for capture thread to exit — destroyDisplay closes the
    // buffer queue so lockNextBuffer returns with an error and the capture
    // loop's g_running check exits cleanly
    if (g_session_active) {
        pthread_join(g_capture_thread, nullptr);
    }
    if (g_cpu != nullptr) g_cpu.clear();
    g_consumer.clear();
    g_producer.clear();
    g_session_active = 0;
    g_running = 1;
    // reset frame cache so next session starts clean
    pthread_mutex_lock(&g_frame_mutex);
    if (g_latest_frame) { free(g_latest_frame); g_latest_frame = nullptr; }
    g_frame_w = 0;
    g_frame_h = 0;
    g_frame_counter = 0;
    pthread_mutex_unlock(&g_frame_mutex);
}

// function:start_session — starts virtual display capture session at requested resolution and fps. calls: stop_session, createBufferQueue, CpuConsumer, setDefaultBufferSize, setDefaultBufferFormat, createDisplay, setDisplaySurface, setDisplayProjection, setDisplayLayerStack, apply, pthread_create.
static bool start_session(int w, int h, int fps) {
    using namespace android;
    // defensive: kill any stale session first
    if (g_session_active) stop_session();
    g_target_w = w;
    g_target_h = h;
    g_target_fps = fps;

    BufferQueue::createBufferQueue(&g_producer, &g_consumer);
    if (g_producer == nullptr || g_consumer == nullptr) return false;

    g_cpu = sp<CpuConsumer>::make(g_consumer, 3);
    if (g_cpu == nullptr) return false;
    g_cpu->setDefaultBufferSize(w, h);
    g_cpu->setDefaultBufferFormat(PIXEL_FORMAT_RGBA_8888);

    g_dpy = SurfaceComposerClient::createDisplay(String8("UIMDCap"), false);
    if (g_dpy == nullptr) return false;

    alignas(64) static char txn_buf[4096];
    SurfaceComposerClient::Transaction *t =
        new (txn_buf) SurfaceComposerClient::Transaction();

    t->setDisplaySurface(g_dpy, g_producer);
    Rect src_rect{0, 0, 1080, 2460};
    Rect dst_rect{0, 0, w, h};
    t->setDisplayProjection(g_dpy, 0, src_rect, dst_rect);
    t->setDisplayLayerStack(g_dpy, 0);
    t->apply(true, false);

    g_running = 1;
    g_session_active = 1;
    pthread_create(&g_capture_thread, NULL, capture_thread_fn, NULL);
    return true;
}

void shutdown_capture() { stop_session(); }









void cmd_stop(int client_fd) {
    stop_session();
    const char *m = "stopped\n";
    write(client_fd, m, strlen(m));
}









// function:make_listen_socket_retry — builds UIMD's listen socket, retrying forever on any failure. calls: socket, unlink, bind, chmod, listen.
int make_listen_socket_retry() {
    while (true) {
        int fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd < 0) { sleep(3); continue; }

        unlink(SOCKET_PATH);

        struct sockaddr_un addr;
        memset(&addr, 0, sizeof(addr));
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

        if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
            close(fd);
            sleep(3);
            continue;
        }

        chmod(SOCKET_PATH, 0777);

        if (listen(fd, 5) < 0) {
            close(fd);
            sleep(3);
            continue;
        }
        return fd;
    }
}

// ===== single-lib run tracker + FIFO queue =====
// g_loadedLibName empty = nothing currently loaded via "run". Non-empty =
// that lib currently owns the slot. Everything below is guarded by g_runMutex.
struct QueuedRun {
    int client_fd;
    std::vector<std::string> tokens;
};
static std::mutex             g_runMutex;
static std::string            g_loadedLibName;
static std::vector<QueuedRun> g_runQueue;

static void perform_run(int client_fd, const std::vector<std::string>& tokens);

// function:process_run_queue — if nothing is loaded and the queue isn't empty, pops the front request and runs it. call with g_runMutex NOT held. calls: perform_run.
static void process_run_queue() {
    int nextFd = -1;
    std::vector<std::string> nextTokens;
    {
        std::lock_guard<std::mutex> l(g_runMutex);
        if (g_loadedLibName.empty() && !g_runQueue.empty()) {
            nextFd = g_runQueue.front().client_fd;
            nextTokens = g_runQueue.front().tokens;
            g_runQueue.erase(g_runQueue.begin());
        }
    }
    if (nextFd != -1) perform_run(nextFd, nextTokens);
}

// function:perform_run — actual dlopen/dlsym/lib_main/dlclose + reply for the
// "run" command. Marks g_loadedLibName before calling. If the lib finishes
// synchronously (rc != 42), clears the tracker and drains the queue right
// away. If rc == 42 (background thread), the tracker stays set until the lib
// itself calls uimd_lib_done(). calls: dlopen, dlsym, dlclose, process_run_queue.
static void perform_run(int client_fd, const std::vector<std::string>& tokens) {
    const std::string libname = tokens[0];
    std::string libpath = std::string(LIB_DIR) + "/" + libname;

    { std::lock_guard<std::mutex> l(g_runMutex); g_loadedLibName = libname; }

    void *h = dlopen(libpath.c_str(), RTLD_NOW | RTLD_GLOBAL);
    if (!h) {
        char err[400];
        snprintf(err, sizeof(err), "[UIMD] ERROR: dlopen failed: %s\n", dlerror());
        write(client_fd, err, strlen(err));
        { std::lock_guard<std::mutex> l(g_runMutex); g_loadedLibName.clear(); }
        process_run_queue();
        return;
    }
    typedef int (*lib_main_fn)(int, char**);
    lib_main_fn entry = (lib_main_fn)dlsym(h, "lib_main");
    if (!entry) {
        char err[400];
        snprintf(err, sizeof(err), "[UIMD] ERROR: lib_main symbol missing: %s\n", dlerror());
        write(client_fd, err, strlen(err));
        dlclose(h);
        { std::lock_guard<std::mutex> l(g_runMutex); g_loadedLibName.clear(); }
        process_run_queue();
        return;
    }

    std::vector<char*> argv_ptrs;
    for (auto& t : tokens) argv_ptrs.push_back(const_cast<char*>(t.c_str()));
    int rc = entry((int)argv_ptrs.size(), argv_ptrs.data());

    char reply[400];
    snprintf(reply, sizeof(reply), "[UIMD] ran %s (rc=%d)\n", libname.c_str(), rc);
    write(client_fd, reply, strlen(reply));
    printf("%s", reply);

    if (rc != 42) {
        // finished synchronously — unload now, clear tracker, auto-run next queued
        dlclose(h);
        { std::lock_guard<std::mutex> l(g_runMutex); g_loadedLibName.clear(); }
        process_run_queue();
    }
    // rc == 42 → lib stays loaded, tracker stays set, until the lib calls uimd_lib_done()
}

// function:cmd_run — like cmd_load but does NOT freeze SurfaceFlinger. If
// another lib is already loaded (tracked in g_loadedLibName), queues this
// request instead of running it right away. Queued requests auto-run, in
// order, once the currently loaded lib finishes. calls: perform_run.
void cmd_run(int client_fd, const char *args) {
    std::vector<std::string> tokens;
    std::string s(args);
    size_t pos = 0;
    while (pos < s.size()) {
        while (pos < s.size() && s[pos] == ' ') pos++;
        if (pos >= s.size()) break;
        size_t end = s.find(' ', pos);
        if (end == std::string::npos) end = s.size();
        tokens.push_back(s.substr(pos, end - pos));
        pos = end;
    }
    if (tokens.empty()) {
        const char *err = "[UIMD] usage: run <libname> [args...]\n";
        write(client_fd, err, strlen(err));
        return;
    }
    const std::string libname = tokens[0];
    if (libname.find('/') != std::string::npos || libname.find("..") != std::string::npos) {
        const char *err = "[UIMD] ERROR: libname must be a plain file name\n";
        write(client_fd, err, strlen(err));
        return;
    }
    std::string libpath = std::string(LIB_DIR) + "/" + libname;
    if (access(libpath.c_str(), F_OK) != 0) {
        const char *err = "[UIMD] ERROR: lib not found in lib folder\n";
        write(client_fd, err, strlen(err));
        return;
    }

    bool queued = false;
    size_t queuePos = 0;
    std::string currentlyLoaded;
    {
        std::lock_guard<std::mutex> l(g_runMutex);
        if (!g_loadedLibName.empty()) {
            currentlyLoaded = g_loadedLibName;
            g_runQueue.push_back({client_fd, tokens});
            queuePos = g_runQueue.size();
            queued = true;
        }
    }

    if (queued) {
        char msg[300];
        snprintf(msg, sizeof(msg),
                 "[UIMD] %s busy running, queued %s at position %zu\n",
                 currentlyLoaded.c_str(), libname.c_str(), queuePos);
        write(client_fd, msg, strlen(msg));
        printf("%s", msg);
        return;
    }

    perform_run(client_fd, tokens);
}

void handle_client(int client_fd, char* buf) {
    if (strcmp(buf, "stop") == 0) {
        cmd_stop(client_fd);
    } else if (strncmp(buf, "run ", 4) == 0) {
        cmd_run(client_fd, buf + 4);
    } else {
        const char *err = "[UIMD] ERROR: unknown command\n";
        write(client_fd, err, strlen(err));
    }
}

// ===== multi-client tracking — clients stay connected until they disconnect =====
struct UimdClient {
    int fd;
};
static std::vector<UimdClient> g_clients;

// function:uimd_is_session_active — returns 1 if a virtual-display capture session is running. calls: nothing.
extern "C" __attribute__((visibility("default"))) int uimd_is_session_active() {
    return g_session_active ? 1 : 0;
}

// function:uimd_get_latest_counter — cheap check, returns current frame counter
// without copying pixels. callers use it to skip the expensive copy when idle.
// calls: pthread_mutex_lock, pthread_mutex_unlock.
extern "C" __attribute__((visibility("default"))) uint64_t uimd_get_latest_counter() {
    pthread_mutex_lock(&g_frame_mutex);
    uint64_t c = g_frame_counter;
    pthread_mutex_unlock(&g_frame_mutex);
    return c;
}

// function:uimd_stop_session — exported wrapper so external libs (like
// UIMDStream on error) can force-stop the current VD session so the run
// slot is released. calls: stop_session.
extern "C" __attribute__((visibility("default"))) void uimd_stop_session() {
    stop_session();
}

// function:uimd_copy_latest_frame — copies tight RGBA latest frame into dst. returns 1 on success. calls: memcpy.
extern "C" __attribute__((visibility("default"))) int uimd_copy_latest_frame(uint8_t* dst, int cap, int* out_w, int* out_h, uint64_t* out_counter) {
    pthread_mutex_lock(&g_frame_mutex);
    if (!g_latest_frame || g_frame_w == 0 || g_frame_h == 0) {
        pthread_mutex_unlock(&g_frame_mutex);
        return 0;
    }
    size_t sz = (size_t)g_frame_w * g_frame_h * 4;
    if ((int)sz > cap) {
        pthread_mutex_unlock(&g_frame_mutex);
        return 0;
    }
    memcpy(dst, g_latest_frame, sz);
    if (out_w) *out_w = (int)g_frame_w;
    if (out_h) *out_h = (int)g_frame_h;
    if (out_counter) *out_counter = g_frame_counter;
    pthread_mutex_unlock(&g_frame_mutex);
    return 1;
}

// function:uimd_start_session — exported wrapper so other libs (like UIMDStream) can start the native VD capture session directly, without duplicating any BufferQueue/Transaction plumbing. returns 1 on success, 0 on failure. calls: start_session.
extern "C" __attribute__((visibility("default"))) int uimd_start_session(int w, int h, int fps) {
    return start_session(w, h, fps) ? 1 : 0;
}

// function:uimd_lib_done — exported. Background libs (rc==42 from lib_main,
// like Stream.so) call this right before their background thread actually
// stops, so UIMD can clear the run-tracker and auto-load the next queued
// "run" request. calls: process_run_queue.
extern "C" __attribute__((visibility("default"))) void uimd_lib_done() {
    { std::lock_guard<std::mutex> l(g_runMutex); g_loadedLibName.clear(); }
    // force VD session cleanup so next run starts fresh
    if (g_session_active) stop_session();
    process_run_queue();
}

// ===== warm SF capture pipeline — one-time setup, then fast per-shot grabs =====
namespace {

class WarmListener : public android::gui::BnScreenCaptureListener {
public:
    std::mutex mMutex;
    std::condition_variable mCondVar;
    std::atomic<bool> done{false};
    android::gui::ScreenCaptureResults results;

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

// warm state — cached display id, and a flag saying warmup succeeded
static android::DisplayId g_warmDisplayId = {0};
static std::atomic<bool>  g_warmReady{false};

// function:warm_capture_once — one native binder capture with 80ms timeout.
// fills outPixels/outW/outH. returns false on timeout or any failure.
// calls: getPhysicalDisplayIds, captureDisplay, wait_for, fence wait, buffer lock.
static bool warm_capture_once(std::vector<uint8_t>& outPixels,
                              uint32_t& outW, uint32_t& outH,
                              bool printResult) {
    using namespace android;

    if (g_warmDisplayId.value == 0) {
        auto ids = SurfaceComposerClient::getPhysicalDisplayIds();
        if (ids.empty()) {
            if (printResult) fprintf(stderr, "FF\n");
            return false;
        }
        g_warmDisplayId = ids[0];
    }

    sp<WarmListener> listener = sp<WarmListener>::make();

    status_t err = ScreenshotClient::captureDisplay(g_warmDisplayId, listener);
    if (err != 0) {
        if (printResult) fprintf(stderr, "FF\n");
        return false;
    }

    {
        std::unique_lock<std::mutex> lock(listener->mMutex);
        listener->mCondVar.wait_for(lock, std::chrono::milliseconds(80),
                                    [&]{ return listener->done.load(); });
    }
    if (!listener->done.load()) {
        if (printResult) fprintf(stderr, "FF\n");
        return false;
    }

    auto& results = listener->results;
    sp<GraphicBuffer> buffer = results.buffer;
    if (buffer == nullptr) {
        if (printResult) fprintf(stderr, "FF\n");
        return false;
    }

    if (results.fenceResult.ok()) {
        results.fenceResult.value()->waitForever("UIMD-warm");
    }

    void* pixels = nullptr;
    status_t lockErr = buffer->lock(GraphicBuffer::USAGE_SW_READ_OFTEN, &pixels);
    if (lockErr != 0 || pixels == nullptr) {
        if (printResult) fprintf(stderr, "FF\n");
        return false;
    }

    uint32_t w = buffer->getWidth();
    uint32_t h = buffer->getHeight();
    uint32_t stride = buffer->getStride();

    size_t tightRow = (size_t)w * 4;
    outPixels.resize(tightRow * h);
    uint8_t* src = (uint8_t*)pixels;
    uint8_t* dst = outPixels.data();
    for (uint32_t y = 0; y < h; y++) {
        memcpy(dst, src, tightRow);
        dst += tightRow;
        src += (size_t)stride * 4;
    }
    buffer->unlock();
    outW = w;
    outH = h;
    if (printResult) fprintf(stderr, "SS\n");
    return true;
}

// function:uimd_warm_up — one throwaway capture to establish binder connection
// and SF screenshot thread. sets g_warmReady on success. called once at startup.
// calls: warm_capture_once.
static bool uimd_warm_up() {
    std::vector<uint8_t> pixels;
    uint32_t w = 0, h = 0;
    if (!warm_capture_once(pixels, w, h, true)) {
        return false;
    }
    g_warmReady.store(true);
    return true;
}

// function:uimd_has_warm_pipeline — libs call this to check warm-up succeeded.
extern "C" __attribute__((visibility("default"))) int uimd_has_warm_pipeline() {
    return g_warmReady.load() ? 1 : 0;
}

// function:uimd_grab_frame — fast capture using warm pipeline. libs call this
// instead of doing their own binder setup. returns 1 on success, 0 on failure.
// calls: warm_capture_once.
extern "C" __attribute__((visibility("default")))
int uimd_grab_frame(uint8_t* dst, int cap, int* outW, int* outH) {
    if (!g_warmReady.load()) return 0;
    std::vector<uint8_t> pixels;
    uint32_t w = 0, h = 0;
    if (!warm_capture_once(pixels, w, h, false)) return 0;
    if ((int)pixels.size() > cap) return 0;
    memcpy(dst, pixels.data(), pixels.size());
    if (outW) *outW = (int)w;
    if (outH) *outH = (int)h;
    return 1;
}

int main() {
    android::ProcessState::self()->startThreadPool();
    signal(SIGINT,  cleanup);
    signal(SIGTERM, cleanup);
    std::thread(daemon_cmd_loop).detach();

    // warm up the SF capture pipeline once. if this fails, exit.
    if (!uimd_warm_up()) {
        return 1;
    }

    // create directories
    make_dirs();

    server_fd = make_listen_socket_retry();

    while (1) {
        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(server_fd, &readfds);
        int maxFd = server_fd;
        for (auto& c : g_clients) {
            FD_SET(c.fd, &readfds);
            if (c.fd > maxFd) maxFd = c.fd;
        }

        int ready = select(maxFd + 1, &readfds, nullptr, nullptr, nullptr);
        if (ready < 0) {
            if (errno == EINTR) continue;
            close(server_fd);
            server_fd = make_listen_socket_retry();
            continue;
        }

        if (FD_ISSET(server_fd, &readfds)) {
            int newFd = accept(server_fd, NULL, NULL);
            if (newFd >= 0) {
                g_clients.push_back({newFd});
            }
        }

        for (size_t i = 0; i < g_clients.size(); ) {
            int fd = g_clients[i].fd;
            if (!FD_ISSET(fd, &readfds)) { i++; continue; }

            char buf[512];
            memset(buf, 0, sizeof(buf));
            ssize_t n = read(fd, buf, sizeof(buf) - 1);
            if (n <= 0) {
                close(fd);
                g_clients.erase(g_clients.begin() + i);
                continue;
            }
            buf[n] = '\0';
            buf[strcspn(buf, "\r\n")] = 0;
            if (buf[0] != '\0') {
                handle_client(fd, buf);
            }
            i++;
        }
    }

    return 0;
}
