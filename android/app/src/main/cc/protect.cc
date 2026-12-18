// protect.cc — one-shot Android daemon. Takes a pid as argv[1], makes sure
// /data/admin/protection exists, then (later steps) creates a per-pid
// folder with fake oom_score_adj/oom_adj/oom_score files and bind-mounts
// them over /proc/<pid>/oom_* so the kernel never OOM-kills that process.
// Built static with an aarch64 cross compiler for Android.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <errno.h>
#include <dirent.h>
#include <sys/mount.h>
#include <sys/inotify.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <fcntl.h>
#include <pthread.h>
#include <poll.h>

// function:makeDir — mkdir one path, silent ok if it already exists.
static int makeDir(const char* path) {
    if (mkdir(path, 0777) == 0) return 0;
    if (errno == EEXIST) return 0;
    return -1;
}

// function:wipeDir — delete every file inside a folder, keeps the folder itself.
static void wipeDir(const char* path) {
    DIR* d = opendir(path);
    if (!d) return;
    struct dirent* e;
    while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", path, e->d_name);
        remove(full);
    }
    closedir(d);
}

// function:writeFile — create/overwrite a file with a text string, chmod 0666.
static void writeFile(const char* path, const char* text) {
    FILE* f = fopen(path, "w");
    if (!f) return;
    fputs(text, f);
    fclose(f);
    chmod(path, 0666);
}

// function:readFileText — read whole file into buf, returns bytes read or -1.
static ssize_t readFileText(const char* path, char* buf, size_t cap) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    ssize_t n = read(fd, buf, cap - 1);
    close(fd);
    if (n < 0) return -1;
    buf[n] = 0;
    return n;
}

// function:contentMatches — true if file's trimmed text equals expected value.
static bool contentMatches(const char* path, const char* expected) {
    char buf[64];
    ssize_t n = readFileText(path, buf, sizeof(buf));
    if (n < 0) return false;
    while (n > 0 && (buf[n-1] == '\n' || buf[n-1] == '\r')) buf[--n] = 0;
    return strcmp(buf, expected) == 0;
}

#define MAX_PIDS 64
#define SOCK_PATH "/data/admin/protection/command"
struct ProtectedEntry {
    int pid;
    int wakeWriteFd; // refresh writes here to signal the watcher thread to exit
};
static ProtectedEntry g_entries[MAX_PIDS];
static int g_pidCount = 0;
static pthread_mutex_t g_pidMutex = PTHREAD_MUTEX_INITIALIZER;

// struct:WatcherArgs — per-pid paths + wake-read-end handed to the watcher thread.
struct WatcherArgs {
    char scoreAdj[300];
    char adj[300];
    char score[300];
    int wakeReadFd;
};

// forward:watchLoop — defined below, called by watcherThread.
static void watchLoop(const char* pScoreAdj, const char* pAdj, const char* pScore, int wakeReadFd);

// function:watcherThread — pthread entry; closes wakeReadFd + frees args on exit.
static void* watcherThread(void* arg) {
    WatcherArgs* a = (WatcherArgs*)arg;
    watchLoop(a->scoreAdj, a->adj, a->score, a->wakeReadFd);
    close(a->wakeReadFd);
    free(a);
    return NULL;
}

// function:watchLoop — poll on inotify + wake pipe; restores on tamper, exits on wake.
static void watchLoop(const char* pScoreAdj, const char* pAdj, const char* pScore, int wakeReadFd) {
    int ifd = inotify_init1(0);
    if (ifd < 0) return;
    int wdA = inotify_add_watch(ifd, pScoreAdj, IN_MODIFY | IN_CLOSE_WRITE | IN_ATTRIB);
    int wdB = inotify_add_watch(ifd, pAdj,      IN_MODIFY | IN_CLOSE_WRITE | IN_ATTRIB);
    int wdC = inotify_add_watch(ifd, pScore,    IN_MODIFY | IN_CLOSE_WRITE | IN_ATTRIB);

    char evbuf[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
    while (1) {
        struct pollfd pfds[2];
        pfds[0].fd = ifd;        pfds[0].events = POLLIN; pfds[0].revents = 0;
        pfds[1].fd = wakeReadFd; pfds[1].events = POLLIN; pfds[1].revents = 0;
        int pr = poll(pfds, 2, -1);
        if (pr < 0) { if (errno == EINTR) continue; break; }
        if (pfds[1].revents & (POLLIN | POLLHUP)) break; // wake → exit
        if (!(pfds[0].revents & POLLIN)) continue;

        ssize_t len = read(ifd, evbuf, sizeof(evbuf));
        if (len <= 0) continue;
        for (ssize_t i = 0; i < len; ) {
            struct inotify_event* ev = (struct inotify_event*)(evbuf + i);
            if (ev->mask & (IN_MODIFY | IN_CLOSE_WRITE | IN_ATTRIB)) {
                if (ev->wd == wdA && !contentMatches(pScoreAdj, "-1000")) writeFile(pScoreAdj, "-1000");
                else if (ev->wd == wdB && !contentMatches(pAdj, "-17"))    writeFile(pAdj,      "-17");
                else if (ev->wd == wdC && !contentMatches(pScore, "0"))    writeFile(pScore,    "0");
            }
            i += sizeof(struct inotify_event) + ev->len;
        }
    }
    close(ifd);
}

// function:setupProtection — folder + 3 files + 3 mounts + watcher thread + add to list. 0 ok, -1 fail.
static int setupProtection(int pid) {
    char pidDir[256];
    snprintf(pidDir, sizeof(pidDir), "/data/admin/protection/%d", pid);
    if (access(pidDir, F_OK) == 0) wipeDir(pidDir);
    else if (makeDir(pidDir) != 0) return -1;

    char sA[300], a[300], s[300];
    snprintf(sA, sizeof(sA), "%s/oom_score_adj", pidDir);
    snprintf(a,  sizeof(a),  "%s/oom_adj",       pidDir);
    snprintf(s,  sizeof(s),  "%s/oom_score",     pidDir);
    writeFile(sA, "-1000");
    writeFile(a,  "-17");
    writeFile(s,  "0");

    char pA[256], pa[256], ps[256];
    snprintf(pA, sizeof(pA), "/proc/%d/oom_score_adj", pid);
    snprintf(pa, sizeof(pa), "/proc/%d/oom_adj",       pid);
    snprintf(ps, sizeof(ps), "/proc/%d/oom_score",     pid);

    if (mount(sA, pA, NULL, MS_BIND, NULL) != 0) return -1;
    if (mount(a,  pa, NULL, MS_BIND, NULL) != 0) return -1;
    if (mount(s,  ps, NULL, MS_BIND, NULL) != 0) return -1;

    int wakePipe[2];
    if (pipe(wakePipe) != 0) return -1;

    WatcherArgs* wa = (WatcherArgs*)malloc(sizeof(WatcherArgs));
    snprintf(wa->scoreAdj, sizeof(wa->scoreAdj), "%s", sA);
    snprintf(wa->adj,      sizeof(wa->adj),      "%s", a);
    snprintf(wa->score,    sizeof(wa->score),    "%s", s);
    wa->wakeReadFd = wakePipe[0];

    pthread_t wt;
    pthread_create(&wt, NULL, watcherThread, wa);
    pthread_detach(wt);

    pthread_mutex_lock(&g_pidMutex);
    if (g_pidCount < MAX_PIDS) {
        g_entries[g_pidCount].pid = pid;
        g_entries[g_pidCount].wakeWriteFd = wakePipe[1];
        g_pidCount++;
    } else {
        close(wakePipe[0]);
        close(wakePipe[1]);
    }
    pthread_mutex_unlock(&g_pidMutex);
    return 0;
}

// function:isProtected — true if pid is already in the protected list.
static bool isProtected(int pid) {
    bool found = false;
    pthread_mutex_lock(&g_pidMutex);
    for (int i = 0; i < g_pidCount; i++) if (g_entries[i].pid == pid) { found = true; break; }
    pthread_mutex_unlock(&g_pidMutex);
    return found;
}

// function:umountPid — best-effort umount of the 3 proc oom mounts for a pid.
static void umountPid(int pid) {
    char pA[256], pa[256], ps[256];
    snprintf(pA, sizeof(pA), "/proc/%d/oom_score_adj", pid);
    snprintf(pa, sizeof(pa), "/proc/%d/oom_adj",       pid);
    snprintf(ps, sizeof(ps), "/proc/%d/oom_score",     pid);
    umount2(pA, MNT_DETACH);
    umount2(pa, MNT_DETACH);
    umount2(ps, MNT_DETACH);
}

// function:removePidFromList — drop pid from g_entries, wake its watcher thread.
static void removePidFromList(int pid) {
    pthread_mutex_lock(&g_pidMutex);
    for (int i = 0; i < g_pidCount; i++) {
        if (g_entries[i].pid == pid) {
            char b = 1;
            write(g_entries[i].wakeWriteFd, &b, 1); // wake watcher
            close(g_entries[i].wakeWriteFd);
            for (int j = i; j < g_pidCount - 1; j++) g_entries[j] = g_entries[j + 1];
            g_pidCount--;
            break;
        }
    }
    pthread_mutex_unlock(&g_pidMutex);
}

// function:handleRefresh — for each pid, if /proc/<pid> gone: umount, delete folder, drop from list.
static void handleRefresh(int fd) {
    int snapshot[MAX_PIDS];
    int snapCount = 0;
    pthread_mutex_lock(&g_pidMutex);
    snapCount = g_pidCount;
    for (int i = 0; i < g_pidCount; i++) snapshot[i] = g_entries[i].pid;
    pthread_mutex_unlock(&g_pidMutex);

    for (int i = 0; i < snapCount; i++) {
        int pid = snapshot[i];
        char procDir[64];
        snprintf(procDir, sizeof(procDir), "/proc/%d", pid);
        if (access(procDir, F_OK) == 0) continue;

        umountPid(pid);

        char pidDir[256];
        snprintf(pidDir, sizeof(pidDir), "/data/admin/protection/%d", pid);
        wipeDir(pidDir);
        rmdir(pidDir);

        removePidFromList(pid);
    }
    write(fd, "ok\n", 3);
}

// function:handleCommand — dispatch "list" or "protect <pid>", reply on fd.
static void handleCommand(int fd, const char* line) {
    if (strcmp(line, "list") == 0) {
        pthread_mutex_lock(&g_pidMutex);
        for (int i = 0; i < g_pidCount; i++) {
            char out[32];
            int n = snprintf(out, sizeof(out), "%d\n", g_entries[i].pid);
            write(fd, out, n);
        }
        pthread_mutex_unlock(&g_pidMutex);
        return;
    }
    if (strcmp(line, "refresh") == 0) {
        handleRefresh(fd);
        return;
    }
    if (strncmp(line, "protect ", 8) == 0) {
        int pid = atoi(line + 8);
        if (pid <= 0) { write(fd, "err bad pid\n", 12); return; }
        if (isProtected(pid)) {
            char out[96];
            int n = snprintf(out, sizeof(out), "pid %d is already under protection\n", pid);
            write(fd, out, n);
            return;
        }
        if (setupProtection(pid) != 0) {
            write(fd, "err protect failed\n", 19);
            return;
        }
        char out[96];
        int n = snprintf(out, sizeof(out), "pid %d is under protection\n", pid);
        write(fd, out, n);
        return;
    }
    write(fd, "err unknown command\n", 20);
}

// function:clientThread — pthread entry, reads newline-terminated lines, dispatches each.
static void* clientThread(void* arg) {
    int fd = (int)(intptr_t)arg;
    char buf[512];
    int pos = 0;
    while (1) {
        char c;
        int n = read(fd, &c, 1);
        if (n <= 0) break;
        if (c == '\n' || pos >= (int)sizeof(buf) - 1) {
            buf[pos] = 0;
            if (pos > 0) handleCommand(fd, buf);
            pos = 0;
        } else {
            buf[pos++] = c;
        }
    }
    close(fd);
    return NULL;
}

// function:startServer — create /data/admin/protection socket, accept clients forever, one thread each.
static int startServer() {
    mkdir("/data", 0777);
    mkdir("/data/admin", 0777);
    mkdir("/data/admin/protection", 0777);
    mkdir("/data/admin", 0777);
    mkdir("/data/admin/protection", 0777);
    unlink(SOCK_PATH);

    int srv = socket(AF_UNIX, SOCK_STREAM, 0);
    if (srv < 0) return -1;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);

    if (bind(srv, (struct sockaddr*)&addr, sizeof(addr)) < 0) { close(srv); return -1; }
    chmod(SOCK_PATH, 0777);
    if (listen(srv, 8) < 0) { close(srv); return -1; }

    while (1) {
        int fd = accept(srv, NULL, NULL);
        if (fd < 0) continue;
        pthread_t t;
        pthread_create(&t, NULL, clientThread, (void*)(intptr_t)fd);
        pthread_detach(t);
    }
    return 0;
}

// function:main — start the socket server, run forever.
int main(int argc, char** argv) {
    (void)argc; (void)argv;
    return startServer() == 0 ? 0 : 1;
}