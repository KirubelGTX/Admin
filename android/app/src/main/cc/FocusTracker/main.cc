// main.cc
// Runs 3 threads: FBR owner, command socket manager, and a watcher that verifies FBR's focus
// FBR thread launches/restarts /data/admin/FBR.dex daemon and forwards its pkg to socket manager
// Socket manager owns /data/admin/Focus/command, dedupes pkg names, forwards to all clients
// Watcher compares dumpsys focus vs last sent pkg, restarts FBR if it stays stale
// SIGCHLD reaper cleans zombies and flags FBR thread to restart the daemon

#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <unistd.h>
#include <pthread.h>
#include <signal.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <mutex>

#define FOCUS_DIR "/data/admin/Focus/"
#define FBR_NAME "FBR1"
#define ERROR_LOG "/data/admin/Focus/error.log"

static std::mutex g_mutex;
static std::string last_sent_to_clients;
static bool fbr_restart_flag = false;
static std::string pending_pkg;
static bool has_pending_pkg = false;
static volatile pid_t fbr_pid = -1;

static int command_fd = -1;
static std::vector<int> command_clients;

// logError: appends a line to error.log, calls fopen+fprintf
static void logError(const std::string &msg) {
    FILE *f = fopen(ERROR_LOG, "a");
    if (!f) return;
    fprintf(f, "%s\n", msg.c_str());
    fclose(f);
}

// killByName: force kills a process by name with killall -9, calls fork+execl+waitpid
static void killByName(const std::string &name) {
    pid_t p = fork();
    if (p == 0) {
        execl("/system/bin/killall", "killall", "-9", name.c_str(), (char*)nullptr);
        _exit(1);
    }
    if (p > 0) waitpid(p, nullptr, 0);
}

// launchDaemon: forks and execs app_process running FBR, calls fork+setenv+execl
static pid_t launchDaemon() {
    pid_t pid = fork();
    if (pid == 0) {
        setenv("CLASSPATH", "/data/admin/daemons/FBR.dex", 1);
        execl("/system/bin/app_process", "app_process", "/data/admin",
              "FocusBroadcastReceiver", FBR_NAME, (char*)nullptr);
        _exit(1);
    }
    return pid;
}

// connectDaemon: tries connecting to FBR socket 3 times 1s apart, calls socket+connect+sleep
static int connectDaemon() {
    std::string path = FOCUS_DIR FBR_NAME;
    for (int i = 0; i < 3; i++) {
        int fd = socket(AF_UNIX, SOCK_STREAM, 0);
        struct sockaddr_un addr = {0};
        addr.sun_family = AF_UNIX;
        snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path.c_str());
        if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) == 0) return fd;
        close(fd);
        sleep(1);
    }
    return -1;
}

// sigchldHandler: reaps dead children and flags FBR thread to restart, calls waitpid
static void sigchldHandler(int) {
    int saved = errno;
    while (waitpid(-1, nullptr, WNOHANG) > 0) {}
    fbr_restart_flag = true;
    errno = saved;
}

// fbrThread: owns FBR lifecycle, launches/reconnects/restarts on flag or disconnect, calls killByName+launchDaemon+connectDaemon
static void* fbrThread(void*) {
    while (true) {
        killByName(FBR_NAME);
        unlink(std::string(FOCUS_DIR FBR_NAME).c_str());
        fbr_pid = launchDaemon();
        int fd = connectDaemon();

        if (fd < 0) {
            logError("FBR connect failed after 3 trials, retrying in 30s");
            sleep(30);
            continue;
        }

        fbr_restart_flag = false;
        char buf[512];
        std::string leftover;
        bool need_restart = false;

        while (!need_restart) {
            if (fbr_restart_flag) {
                need_restart = true;
                break;
            }
            ssize_t n = read(fd, buf, sizeof(buf));
            if (n <= 0) {
                need_restart = true;
                break;
            }
            leftover.append(buf, n);
            size_t pos;
            while ((pos = leftover.find('\n')) != std::string::npos) {
                std::string pkg = leftover.substr(0, pos);
                leftover.erase(0, pos + 1);
                if (pkg.empty()) continue;
                std::lock_guard<std::mutex> lock(g_mutex);
                pending_pkg = pkg;
                has_pending_pkg = true;
            }
        }

        close(fd);
        if (!need_restart) sleep(1);
    }
    return nullptr;
}

// forwardToClients: writes pkg line to every client, drops dead ones, calls write+close
static void forwardToClients(const std::string &pkg) {
    std::string line = pkg + "\n";
    for (size_t i = 0; i < command_clients.size();) {
        ssize_t w = write(command_clients[i], line.c_str(), line.size());
        if (w <= 0) {
            close(command_clients[i]);
            command_clients.erase(command_clients.begin() + i);
        } else {
            i++;
        }
    }
}

// socketThread: owns command socket, accepts clients, forwards deduped pkgs, calls accept+forwardToClients
static void* socketThread(void*) {
    std::string path = FOCUS_DIR "command";
    unlink(path.c_str());
    command_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un addr = {0};
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path.c_str());
    bind(command_fd, (struct sockaddr*)&addr, sizeof(addr));
    chmod(path.c_str(), 0777);
    listen(command_fd, 128);

    while (true) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(command_fd, &rfds);
        struct timeval tv = {0, 200000};
        int r = select(command_fd + 1, &rfds, nullptr, nullptr, &tv);

        if (r > 0 && FD_ISSET(command_fd, &rfds)) {
            int cfd = accept(command_fd, nullptr, nullptr);
            if (cfd >= 0) {
                std::lock_guard<std::mutex> lock(g_mutex);
                command_clients.push_back(cfd);
            }
        }

        std::lock_guard<std::mutex> lock(g_mutex);
        if (has_pending_pkg) {
            std::string pkg = pending_pkg;
            has_pending_pkg = false;
            if (pkg != last_sent_to_clients) {
                forwardToClients(pkg);
                last_sent_to_clients = pkg;
            }
        }
    }
    return nullptr;
}

// getDumpsysFocus: runs dumpsys and returns current focused pkg, calls popen+pclose
static std::string getDumpsysFocus() {
    FILE *p = popen("dumpsys window | grep mCurrentFocus | sed 's/.*u0 //; s/\\/.*//'", "r");
    if (!p) return "";
    char buf[256] = {0};
    std::string out;
    while (fgets(buf, sizeof(buf), p)) out += buf;
    pclose(p);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
    return out;
}

// watcherThread: every 30s verifies real focus matches last sent, restarts FBR if stale 5s later, calls getDumpsysFocus+killByName
static void* watcherThread(void*) {
    while (true) {
        sleep(30);
        std::string current = getDumpsysFocus();
        std::string last;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            last = last_sent_to_clients;
        }
        if (current.empty() || current == last) continue;

        sleep(5);
        std::string current2 = getDumpsysFocus();
        if (current2 == last) continue;

        logError("watcher: focus mismatch, restarting FBR1");
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            last_sent_to_clients.clear();
        }
        killByName(FBR_NAME);
    }
    return nullptr;
}

// main: installs SIGCHLD handler and starts the three worker threads, calls pthread_create
int main() {
    struct sigaction sa = {0};
    sa.sa_handler = sigchldHandler;
    sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    sigaction(SIGCHLD, &sa, nullptr);

    pthread_t t1, t2, t3;
    pthread_create(&t1, nullptr, fbrThread, nullptr);
    pthread_create(&t2, nullptr, socketThread, nullptr);
    pthread_create(&t3, nullptr, watcherThread, nullptr);

    pthread_join(t1, nullptr);
    pthread_join(t2, nullptr);
    pthread_join(t3, nullptr);
    return 0;
}