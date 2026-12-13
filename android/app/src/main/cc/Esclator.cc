// Esclator.cc — one-shot root esclator, fired by EngineBrain.init after
// AdminApplication already wrote permissive system_app. Makes su permissive,
// swaps itself to su, forces own uid to 0, enforces system_app back, forks
// loader (inherits uid 0 + su), waits, then forks almighty (or starts it
// via su socket if already alive). Static, aarch64, POSIX only.

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cstdarg>
#include <cerrno>
#include <unistd.h>
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/types.h>
#include <sys/wait.h>

#define SELSET_PATH   "/proc/selset"
#define LOADER_PATH   "/data/admin/daemons/loader"
#define ALMIGHTY_PATH "/data/admin/daemons/almighty"

static int g_kmsg_fd  = -1;
static int g_logdw_fd = -1;

// function:openLogs — open /dev/kmsg and connect /dev/socket/logdw. retry-safe, keeps existing fds. calls: open, socket, connect, close.
static void openLogs() {
    if (g_kmsg_fd < 0) {
        g_kmsg_fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
    }
    if (g_logdw_fd < 0) {
        int fd = socket(AF_UNIX, SOCK_DGRAM, 0);
        if (fd >= 0) {
            struct sockaddr_un a;
            memset(&a, 0, sizeof(a));
            a.sun_family = AF_UNIX;
            strncpy(a.sun_path, "/dev/socket/logdw", sizeof(a.sun_path) - 1);
            if (connect(fd, (struct sockaddr*)&a, sizeof(a)) == 0) {
                g_logdw_fd = fd;
            } else {
                close(fd);
            }
        }
    }
}

// function:logf — write one line to dmesg + logcat (logd v1 wire format). silent on fail. calls: vsnprintf, write, send.
static void logf(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if (n > (int)sizeof(buf) - 1) n = (int)sizeof(buf) - 1;
    if (g_kmsg_fd >= 0) write(g_kmsg_fd, buf, n);
    if (g_logdw_fd >= 0) {
        uint8_t pkt[600];
        pkt[0] = (4 << 3) | 1;
        int off = 1;
        const char* tag = "esclator";
        size_t tl = strlen(tag);
        memcpy(pkt + off, tag, tl); off += (int)tl;
        pkt[off++] = '\0';
        memcpy(pkt + off, buf, n); off += n;
        pkt[off++] = '\0';
        send(g_logdw_fd, pkt, off, MSG_NOSIGNAL);
    }
}

// function:writeProcCmd — open /proc/selset, write cmd + newline in one write, close, log result. calls: open, write, close, logf.
static void writeProcCmd(const char* cmd) {
    int fd = open(SELSET_PATH, O_WRONLY);
    char line[256];
    int len;
    if (fd < 0) { logf("writeProcCmd FAIL open errno=%d cmd='%s'", errno, cmd); return; }
    len = snprintf(line, sizeof(line), "%s\n", cmd);
    ssize_t w = write(fd, line, len);
    close(fd);
    logf("writeProcCmd '%s' -> %zd/%d", cmd, w, len);
}

// function:findPidByComm — check own ppid cmdline first, then walk /proc checking cmdline only (never comm). logs if nothing found. calls: getppid, snprintf, open, read, close, opendir, readdir, closedir, logf.
static int findPidByComm(const char* needle) {
    char path[64];
    char buf[512];
    int fd;
    ssize_t n;
    size_t nl = strlen(needle);
    int ppid = (int)getppid();
    if (ppid > 1) {
        snprintf(path, sizeof(path), "/proc/%d/cmdline", ppid);
        fd = open(path, O_RDONLY);
        if (fd >= 0) {
            n = read(fd, buf, sizeof(buf) - 1);
            close(fd);
            if (n > 0) {
                for (ssize_t i = 0; i + (ssize_t)nl <= n; i++) {
                    if (memcmp(buf + i, needle, nl) == 0) return ppid;
                }
            }
        }
    }
    DIR* d = opendir("/proc");
    if (!d) { logf("findPidByComm '%s' opendir failed", needle); return -1; }
    struct dirent* e;
    int found = -1;
    while ((e = readdir(d)) != nullptr) {
        int pid = atoi(e->d_name);
        if (pid <= 0 || pid == ppid) continue;
        snprintf(path, sizeof(path), "/proc/%d/cmdline", pid);
        fd = open(path, O_RDONLY);
        if (fd < 0) continue;
        n = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (n <= 0) continue;
        for (ssize_t i = 0; i + (ssize_t)nl <= n; i++) {
            if (memcmp(buf + i, needle, nl) == 0) { found = pid; break; }
        }
        if (found > 0) break;
    }
    closedir(d);
    if (found < 0) logf("findPidByComm '%s' NOT FOUND (ppid=%d)", needle, ppid);
    return found;
}

// function:readPidUid — read /proc/<pid>/status, find "Uid:" line, return first number. -1 on fail. calls: snprintf, fopen, fgets, sscanf, fclose.
static int readPidUid(int pid) {
    char path[64];
    char line[256];
    FILE* f;
    snprintf(path, sizeof(path), "/proc/%d/status", pid);
    f = fopen(path, "r");
    if (!f) return -1;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "Uid:", 4) == 0) {
            int uid = -1;
            sscanf(line + 4, "%d", &uid);
            fclose(f);
            return uid;
        }
    }
    fclose(f);
    return -1;
}

// function:readPidContext — read /proc/<pid>/attr/current, return trimmed string. empty on fail. calls: snprintf, fopen, fgets, fclose.
static bool readPidContext(int pid, char* out, size_t outLen) {
    char path[64];
    FILE* f;
    size_t n;
    snprintf(path, sizeof(path), "/proc/%d/attr/current", pid);
    f = fopen(path, "r");
    if (!f) return false;
    if (!fgets(out, outLen, f)) { fclose(f); return false; }
    fclose(f);
    n = strlen(out);
    while (n > 0 && (out[n-1] == '\n' || out[n-1] == '\r' || out[n-1] == ' ')) out[--n] = '\0';
    return true;
}

// function:writeStartToSu — connect /data/admin/su, write "START\n", close. silent on fail. calls: socket, connect, send, close.
static void writeStartToSu() {
    int fd;
    struct sockaddr_un addr;
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, "/data/admin/su", sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) == 0) {
        send(fd, "START\n", 6, 0);
    }
    close(fd);
}

// function:sendRestartAllToAlmighty — connect /data/admin/almighty/su, write
// "RESTART ALL\n", close without waiting for reply. silent on fail.
// calls: socket, connect, send, close.
static void sendRestartAllToAlmighty() {
    int fd;
    struct sockaddr_un addr;
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, "/data/admin/almighty/su", sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) == 0) {
        send(fd, "RESTART ALL\n", 12, 0);
    }
    close(fd);
}

// function:main — escalate self + app, run loader, wait, decide almighty path, exit. calls: writeProcCmd, findPidByComm, readPidUid, readPidContext, writeStartToSu, fork, execl, waitpid, setsid, kill.
int main() {
    int myPid, devPid;
    char buf[128];
    pid_t lpid, apid;
    int status;

    openLogs();
    logf("esclator start");

    writeProcCmd("permissive u:r:su:s0");

    myPid = (int)getpid();
    devPid = (int)getppid();
    logf("myPid=%d devPid=%d", myPid, devPid);
    if (devPid > 1) {
        snprintf(buf, sizeof(buf), "proc %d u:r:su:s0", devPid);
        writeProcCmd(buf);
    } else {
        logf("WARN ppid invalid (%d), skipping parent swap", devPid);
    }
    snprintf(buf, sizeof(buf), "proc %d u:r:su:s0", myPid);
    writeProcCmd(buf);
    snprintf(buf, sizeof(buf), "uid %d 0", myPid);
    writeProcCmd(buf);

    openLogs();
    logf("post-uid0 kmsg=%d logdw=%d", g_kmsg_fd, g_logdw_fd);

    writeProcCmd("enforce u:r:system_app:s0");

    lpid = fork();
    if (lpid == 0) {
        execl(LOADER_PATH, "loader", (char*)nullptr);
        _exit(127);
    }
    logf("loader fork pid=%d", (int)lpid);
    status = 0;
    waitpid(lpid, &status, 0);
    logf("loader exited status=%d", status);

    apid = findPidByComm("almighty");
    logf("almighty check pid=%d", apid);
    if (apid > 0) {
        int aUid = readPidUid(apid);
        char aCtx[128] = {0};
        bool ctxOk = readPidContext(apid, aCtx, sizeof(aCtx));
        logf("almighty uid=%d ctx='%s' ctxOk=%d", aUid, aCtx, ctxOk ? 1 : 0);
        if (aUid == 0 && ctxOk && strcmp(aCtx, "u:r:su:s0") == 0) {
            logf("almighty OK, sending RESTART ALL then START");
            sendRestartAllToAlmighty();
            writeStartToSu();
            return 0;
        }
        logf("almighty wrong uid/domain, killing and reforking");
        kill(apid, SIGKILL);
        usleep(200 * 1000);
    }

    apid = fork();
    if (apid == 0) {
        setsid();
        execl(ALMIGHTY_PATH, "almighty", (char*)nullptr);
        _exit(127);
    }
    logf("almighty fork pid=%d", (int)apid);
    return 0;
}