// usbc.c — Android userspace implementation of usbc.h.
// Loads Connector.ko via finit_module, releases g1's UDC so our gadget
// binds, opens /proc/connector_in + /proc/connector_out, frames every
// message as [1 type][4 BE length][payload]. Thread-safe per direction.
// usbc_deinit writes __detach__ (kernel wakes blocked readers), closes
// fds, then delete_module.
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sched.h>
#include <pthread.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

#include "usbc.h"

#define MODULE_PATH_A  "/data/admin/modules/Connector.ko"
#define MODULE_PATH_B  "/data/local/tmp/Connector.ko"
#define PROC_IN        "/proc/connector_in"
#define PROC_OUT       "/proc/connector_out"
#define UDC_PATH       "/config/usb_gadget/g1/UDC"
#define HEADER_SIZE    5
#define MAX_MSG_LEN    (64 * 1024 * 1024)
#define MAX_WRITE_CHUNK 16384

static int g_out_fd = -1;
static int g_in_fd = -1;
static pthread_mutex_t g_send_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_recv_lock = PTHREAD_MUTEX_INITIALIZER;
static volatile int g_shutting_down = 0;

// async send ring buffer — usbc_send memcpys here and returns instantly,
// a background send_thread drains it into /proc/connector_out so callers
// never block on kernel kfifo pressure. 4MB matches the PC side pool size.
#define ASYNC_SEND_RING_SIZE (4 * 1024 * 1024)
static uint8_t* g_ring_data = NULL;
static size_t   g_ring_size = 0;
static size_t   g_ring_start = 0;
static size_t   g_ring_end = 0;
static pthread_mutex_t g_ring_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_ring_cv = PTHREAD_COND_INITIALIZER;
static pthread_t g_send_thread;
static volatile int g_send_thread_running = 0;

// forward declaration — defined after write_all below
static void* usbc_send_thread_func(void* arg);
// function:release_udc — unbinds g1 so our gadget can grab the UDC. silent on fail.
static void release_udc(void) {
    int fd = open(UDC_PATH, O_WRONLY);
    if (fd < 0) return;
    write(fd, "\n", 1);
    close(fd);
}

// function:rebind_udc — rebinds g1 to musb-hdrc so ADB/MTP come back. silent on fail.
static void rebind_udc(void) {
    int fd = open(UDC_PATH, O_WRONLY);
    if (fd < 0) return;
    write(fd, "musb-hdrc\n", 10);
    close(fd);
}

// function:usbc_log_error — sends an error string to LocalBlaster's command socket. silent on fail.
static void usbc_log_error(const char *msg) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, "/data/admin/LocalBlaster/command", sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
        char buf[512];
        snprintf(buf, sizeof(buf), "USBC ERROR: %s\n", msg);
        send(fd, buf, strlen(buf), MSG_NOSIGNAL);
    }
    close(fd);
}

// function:load_module — fork+exec ModHelper load Connector.ko, wait for exit code. 0 = ok, -EIO on fail.
static int load_module(void) {
    pid_t p = fork();
    if (p < 0) { usbc_log_error("ModHelper fork failed"); return -EIO; }
    if (p == 0) {
        execl("/data/admin/daemons/ModHelper", "ConHelper", "load", (char*)NULL);
        _exit(127);
    }
    int status = 0;
    waitpid(p, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        char buf[128];
        snprintf(buf, sizeof(buf), "ModHelper load exited %d", status);
        usbc_log_error(buf);
        return -EIO;
    }
    return 0;
}

// function:wait_for_proc — poll up to 2s for /proc/connector_in + connector_out to appear.
static int wait_for_proc(void) {
    for (int i = 0; i < 40; i++) {
        if (access(PROC_IN, F_OK) == 0 && access(PROC_OUT, F_OK) == 0) return 0;
        usleep(50000);
    }
    return -ETIMEDOUT;
}

// function:usbc_init — load module if needed, release UDC, open fds. 0 = success.
int usbc_init(void) {
    if (g_out_fd >= 0) return 0;   // already inited

    if (access(PROC_IN, F_OK) != 0 || access(PROC_OUT, F_OK) != 0) {
        int r = load_module();
        if (r < 0) return r;
        system("setprop sys.usb.config none");
        system("setprop sys.usb.state none");
        usleep(200000);
        release_udc();
        r = wait_for_proc();
        if (r < 0) {
            usbc_log_error("wait_for_proc timed out");
            return r;
        }
    }

    g_shutting_down = 0;
    g_out_fd = open(PROC_OUT, O_WRONLY);
    if (g_out_fd < 0) {
        usbc_log_error("failed to open /proc/connector_out");
        return -errno;
    }
    g_in_fd = open(PROC_IN, O_RDONLY);
    if (g_in_fd < 0) {
        usbc_log_error("failed to open /proc/connector_in");
        close(g_out_fd); g_out_fd = -1; return -errno;
    }

    // allocate the async send ring and start the background drain thread 📤
    g_ring_data = (uint8_t*)malloc(ASYNC_SEND_RING_SIZE);
    if (!g_ring_data) {
        usbc_log_error("malloc async send ring failed");
        close(g_in_fd);  g_in_fd  = -1;
        close(g_out_fd); g_out_fd = -1;
        return -ENOMEM;
    }
    g_ring_size = ASYNC_SEND_RING_SIZE;
    g_ring_start = 0;
    g_ring_end = 0;
    g_send_thread_running = 1;
    if (pthread_create(&g_send_thread, NULL, usbc_send_thread_func, NULL) != 0) {
        usbc_log_error("pthread_create send_thread failed");
        free(g_ring_data); g_ring_data = NULL; g_ring_size = 0;
        g_send_thread_running = 0;
        close(g_in_fd);  g_in_fd  = -1;
        close(g_out_fd); g_out_fd = -1;
        return -EIO;
    }
    return 0;
}

// function:write_all — busy-loop write until all bytes queued or shutdown. calls: write, sched_yield.
static int write_all(int fd, const uint8_t *data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        if (g_shutting_down) return -ESHUTDOWN;
        size_t chunk = (len - sent < MAX_WRITE_CHUNK) ? (len - sent) : MAX_WRITE_CHUNK;
        ssize_t n = write(fd, data + sent, chunk);
        if (n < 0) return -errno;
        if (n == 0) { sched_yield(); continue; }
        sent += (size_t)n;
    }
    return 0;
}

// function:usbc_send_thread_func — background worker. pulls bytes out of the
// async ring into a local 16KB chunk, does the real write_all into
// /proc/connector_out, loops. wakes whenever usbc_send adds data or on
// shutdown. drains any remaining ring bytes before exiting.
// calls: pthread_cond_wait, memcpy, pthread_cond_broadcast, write_all.
static void* usbc_send_thread_func(void* arg) {
    (void)arg;
    uint8_t local[MAX_WRITE_CHUNK];
    while (1) {
        pthread_mutex_lock(&g_ring_lock);
        while (g_ring_start == g_ring_end && g_send_thread_running) {
            pthread_cond_wait(&g_ring_cv, &g_ring_lock);
        }
        if (!g_send_thread_running && g_ring_start == g_ring_end) {
            pthread_mutex_unlock(&g_ring_lock);
            return NULL;
        }
        // copy up to MAX_WRITE_CHUNK bytes out of the ring, wrapping if needed
        size_t avail = (g_ring_end + g_ring_size - g_ring_start) % g_ring_size;
        size_t take  = avail < MAX_WRITE_CHUNK ? avail : MAX_WRITE_CHUNK;
        size_t tail  = g_ring_size - g_ring_start;
        if (take <= tail) {
            memcpy(local, g_ring_data + g_ring_start, take);
        } else {
            memcpy(local, g_ring_data + g_ring_start, tail);
            memcpy(local + tail, g_ring_data, take - tail);
        }
        g_ring_start = (g_ring_start + take) % g_ring_size;
        pthread_cond_broadcast(&g_ring_cv); // wake any usbc_send waiting for space
        pthread_mutex_unlock(&g_ring_lock);

        pthread_mutex_lock(&g_send_lock);
        if (g_out_fd >= 0) {
            write_all(g_out_fd, local, take);
        }
        pthread_mutex_unlock(&g_send_lock);
    }
    return NULL;
}

// function:usbc_send — frame and send one message. returns payload bytes on success.
int usbc_send(uint8_t type, const void *buf, size_t len) {
    if (g_out_fd < 0) return -EBADF;
    if (len > MAX_MSG_LEN) return -EMSGSIZE;
    if (!g_ring_data) return -ESHUTDOWN;
    size_t framed = HEADER_SIZE + len;
    if (framed > g_ring_size) return -EMSGSIZE; // single message bigger than whole ring

    uint8_t hdr[HEADER_SIZE];
    hdr[0] = type;
    hdr[1] = (uint8_t)((len >> 24) & 0xFF);
    hdr[2] = (uint8_t)((len >> 16) & 0xFF);
    hdr[3] = (uint8_t)((len >>  8) & 0xFF);
    hdr[4] = (uint8_t)( len        & 0xFF);

    pthread_mutex_lock(&g_ring_lock);
    while (1) {
        if (g_shutting_down) { pthread_mutex_unlock(&g_ring_lock); return -ESHUTDOWN; }
        size_t used  = (g_ring_end + g_ring_size - g_ring_start) % g_ring_size;
        size_t free_ = g_ring_size - used - 1; // keep one slot empty so start==end means empty
        if (free_ >= framed) break;
        pthread_cond_wait(&g_ring_cv, &g_ring_lock);
    }

    // write header (may wrap)
    size_t tail = g_ring_size - g_ring_end;
    if (HEADER_SIZE <= tail) {
        memcpy(g_ring_data + g_ring_end, hdr, HEADER_SIZE);
    } else {
        memcpy(g_ring_data + g_ring_end, hdr, tail);
        memcpy(g_ring_data, hdr + tail, HEADER_SIZE - tail);
    }
    g_ring_end = (g_ring_end + HEADER_SIZE) % g_ring_size;

    // write payload (may wrap)
    tail = g_ring_size - g_ring_end;
    if (len <= tail) {
        memcpy(g_ring_data + g_ring_end, buf, len);
    } else {
        memcpy(g_ring_data + g_ring_end, buf, tail);
        memcpy(g_ring_data, (const uint8_t*)buf + tail, len - tail);
    }
    g_ring_end = (g_ring_end + len) % g_ring_size;

    pthread_cond_broadcast(&g_ring_cv);
    pthread_mutex_unlock(&g_ring_lock);
    return (int)len;
}

// function:read_all — blocking-loop read until len bytes received. 0 on EOF. calls: read.
static int read_all(int fd, uint8_t *data, size_t len) {
    size_t got = 0;
    while (got < len) {
        ssize_t n = read(fd, data + got, len - got);
        if (n < 0) return -errno;
        if (n == 0) return (got == 0) ? 0 : -EIO;
        got += (size_t)n;
    }
    return 0;
}

// function:usbc_recv — read one framed message. returns payload bytes or <0. 0 = EOF.
int usbc_recv(uint8_t *type, void *buf, size_t maxlen) {
    if (g_in_fd < 0) return -EBADF;
    if (maxlen > MAX_MSG_LEN) maxlen = MAX_MSG_LEN;

    pthread_mutex_lock(&g_recv_lock);

    uint8_t header[HEADER_SIZE];
    int r = read_all(g_in_fd, header, HEADER_SIZE);
    if (r != 0) { pthread_mutex_unlock(&g_recv_lock); return r; }

    uint8_t t = header[0];
    uint32_t mlen = ((uint32_t)header[1] << 24) | ((uint32_t)header[2] << 16) |
                    ((uint32_t)header[3] <<  8) | (uint32_t)header[4];
    if (mlen > MAX_MSG_LEN) { pthread_mutex_unlock(&g_recv_lock); return -EMSGSIZE; }

    size_t to_read = (mlen < maxlen) ? mlen : maxlen;
    r = read_all(g_in_fd, (uint8_t*)buf, to_read);
    if (r != 0) { pthread_mutex_unlock(&g_recv_lock); return r; }

    size_t discard = mlen - to_read;
    while (discard > 0) {
        uint8_t tmp[1024];
        size_t chunk = (discard < sizeof(tmp)) ? discard : sizeof(tmp);
        ssize_t n = read(g_in_fd, tmp, chunk);
        if (n < 0) { pthread_mutex_unlock(&g_recv_lock); return -errno; }
        if (n == 0) { pthread_mutex_unlock(&g_recv_lock); return 0; }
        discard -= (size_t)n;
    }

    if (type) *type = t;
    pthread_mutex_unlock(&g_recv_lock);
    return (int)mlen;
}

// function:usbc_deinit — stop send thread, unload via ConHelper, close fds, rebind UDC. returns 0 on success, -EIO on unload fail. calls: pthread_join, fork, execl, waitpid, rebind_udc.
int usbc_deinit(void) {
    if (g_out_fd < 0 && g_in_fd < 0) return 0;
    g_shutting_down = 1;

    // wake send thread and wait for it to drain remaining ring bytes and exit 🔔
    if (g_send_thread_running) {
        g_send_thread_running = 0;
        pthread_mutex_lock(&g_ring_lock);
        pthread_cond_broadcast(&g_ring_cv);
        pthread_mutex_unlock(&g_ring_lock);
        pthread_join(g_send_thread, NULL);
    }

    /* let kernel drain FIFO + in-flight USB requests to wire before detach */
    usleep(500000);

    if (g_out_fd >= 0) {
        pthread_mutex_lock(&g_send_lock);
        const char magic[] = "__detach__";
        size_t sent = 0;
        while (sent < sizeof(magic) - 1) {
            ssize_t n = write(g_out_fd, magic + sent, sizeof(magic) - 1 - sent);
            if (n < 0) break;
            if (n == 0) { sched_yield(); continue; }
            sent += (size_t)n;
        }
        pthread_mutex_unlock(&g_send_lock);
    }

    usleep(100000);   // let blocked readers notice disable

    if (g_in_fd >= 0)  { close(g_in_fd);  g_in_fd  = -1; }
    if (g_out_fd >= 0) { close(g_out_fd); g_out_fd = -1; }

    // free async send ring
    if (g_ring_data) { free(g_ring_data); g_ring_data = NULL; }
    g_ring_size = 0; g_ring_start = 0; g_ring_end = 0;

    // fork ModHelper unload Connector, wait for exit code 🧨
    int unloadRc = 0;
    pid_t cp = fork();
    if (cp < 0) {
        usbc_log_error("ModHelper fork failed (unload)");
        unloadRc = -EIO;
    } else if (cp == 0) {
        execl("/data/admin/daemons/ModHelper", "ConHelper", "unload", (char*)NULL);
        _exit(127);
    } else {
        int status = 0;
        waitpid(cp, &status, 0);
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            char buf[128];
            snprintf(buf, sizeof(buf), "ModHelper unload exited %d", status);
            usbc_log_error(buf);
            unloadRc = -EIO;
        }
    }

    rebind_udc();
    return unloadRc;
}