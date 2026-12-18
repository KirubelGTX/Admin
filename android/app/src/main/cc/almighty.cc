// almighty.cc — root daemon, fired by loader (or already alive from prior boot).
// Inherits uid 0 + u:r:su:s0 (permissive). Creates /data/admin/almighty/su
// (0777), listens for CMD/START/STOP/RESTART lines, thread per client.
// Reads /data/admin/daemons/Daemons.list, one watcher thread per boot daemon
// that fork+execv's and waits. RESTART ALL re-parses the list first so live
// updates are picked up. After forking boot daemons, sends START to
// /data/admin/su so AdminApplication can boot Flutter. Emergency drop-file
// thread watches /data/admin/almighty.emergency for fire-and-forget lines.

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cstdarg>
#include <cerrno>
#include <map>
#include <mutex>
#include <set>
#include <signal.h>
#include <string>
#include <vector>
#include <thread>
#include <chrono>
#include <fstream>
#include <sstream>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>

#include <sys/inotify.h>
#include <poll.h>

#define ALMIGHTY_DIR   "/data/admin/almighty"
#define ALMIGHTY_SOCK  "/data/admin/almighty/su"
#define DAEMONS_LIST   "/data/admin/daemons/Daemons.list"
// CMD_END_MARKER — sent after every CMD reply so the client knows the reply is done, no timer needed.
static const char* CMD_END_MARKER = "\n<<CMD_END>>\n";

// g_kmsg_fd / g_logdw_fd — dmesg + logcat wire fds, opened lazily. 📝
static int g_kmsg_fd  = -1;
static int g_logdw_fd = -1;

// function:openLogs — open /dev/kmsg and connect /dev/socket/logdw. calls: open, socket, connect, close.
static void openLogs() {
    if (g_kmsg_fd < 0) g_kmsg_fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
    if (g_logdw_fd < 0) {
        int fd = socket(AF_UNIX, SOCK_DGRAM, 0);
        if (fd >= 0) {
            struct sockaddr_un a;
            memset(&a, 0, sizeof(a));
            a.sun_family = AF_UNIX;
            strncpy(a.sun_path, "/dev/socket/logdw", sizeof(a.sun_path) - 1);
            if (connect(fd, (struct sockaddr*)&a, sizeof(a)) == 0) g_logdw_fd = fd;
            else close(fd);
        }
    }
}

// function:almightyLog — write one line to dmesg + logcat tag "almighty". calls: vsnprintf, write, send.
static void almightyLog(const char* fmt, ...) {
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
        const char* tag = "almighty";
        size_t tl = strlen(tag);
        memcpy(pkt + off, tag, tl); off += (int)tl;
        pkt[off++] = '\0';
        memcpy(pkt + off, buf, n); off += n;
        pkt[off++] = '\0';
        send(g_logdw_fd, pkt, off, MSG_NOSIGNAL);
    }
}

// struct:Daemon — one entry from Daemons.list.
struct Daemon {
    std::string name;
    std::string path;
    bool critical;
    int uid;
    std::string domain;
    int cleanup;
    std::string launchType;
    std::string cmd;
    bool boot;
};

// struct:SpawnedEntry — tracks one live daemon we spawned this session.
// pid == -2 = spawning in progress, -1 = dead, > 0 = alive child.
// user_stopped = true after manual STOP, blocks watchdog respawn.
// last_respawn_ms = last watchdog respawn attempt time, rate-limits respawns.
struct SpawnedEntry {
    pid_t pid = -1;
    Daemon conf;
    bool user_stopped = false;
    long long last_respawn_ms = 0;
};

// g_daemonList — parsed Daemons.list, kept global so START/STOP/RESTART can look up names.
static std::vector<Daemon> g_daemonList;

// g_spawned — name -> SpawnedEntry, protected by g_spawnedMutex.
static std::map<std::string, SpawnedEntry> g_spawned;
static std::mutex g_spawnedMutex;

// forward decls — defined further down.
static pid_t forkDaemon(Daemon d);
static bool is_alive(pid_t pid);
static const Daemon* find_in_list(const std::string& name);
static void do_start(int fd, const std::string& name);
static void do_stop(int fd, const std::string& name);
static void do_restart(int fd, const std::string& name);
static void do_restart_all(int fd);

// g_restartAllMutex — serializes concurrent RESTART ALL calls.
static std::mutex g_restartAllMutex;







// function:parseDaemons — read /data/admin/daemons/Daemons.list, one daemon per line,
// space-separated key="value" pairs in any order, # = comment. empty list on missing file.
// calls: ifstream, getline, almightyLog.
static std::vector<Daemon> parseDaemons() {
    std::vector<Daemon> out;
    std::ifstream in(DAEMONS_LIST);
    if (!in.is_open()) return out;

    std::string line;
    while (std::getline(in, line)) {
        size_t s = line.find_first_not_of(" \t\r\n");
        if (s == std::string::npos) continue;
        if (line[s] == '#') continue;
        line = line.substr(s);

        std::string name, path, critical, uid, domain, cleanup, launch_type, cmd, boot;
        size_t i = 0;
        bool bad = false;
        while (i < line.size()) {
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) i++;
            if (i >= line.size()) break;
            size_t k0 = i;
            while (i < line.size() && line[i] != '=') i++;
            if (i >= line.size()) { bad = true; break; }
            std::string key = line.substr(k0, i - k0);
            while (!key.empty() && (key.back() == ' ' || key.back() == '\t')) key.pop_back();
            i++;
            if (i >= line.size() || line[i] != '"') { bad = true; break; }
            i++;
            size_t v0 = i;
            while (i < line.size() && line[i] != '"') i++;
            if (i >= line.size()) { bad = true; break; }
            std::string val = line.substr(v0, i - v0);
            i++;
            if      (key == "name")        name        = val;
            else if (key == "path")        path        = val;
            else if (key == "critical")    critical    = val;
            else if (key == "uid")         uid         = val;
            else if (key == "domain")      domain      = val;
            else if (key == "cleanup")     cleanup     = val;
            else if (key == "launch_type") launch_type = val;
            else if (key == "cmd")         cmd         = val;
            else if (key == "boot")        boot        = val;
        }
        if (bad || name.empty() || path.empty()) {
            almightyLog("almighty: bad line skipped: %s", line.c_str());
            continue;
        }
        Daemon d;
        d.name       = name;
        d.path       = path;
        d.critical   = (critical == "1");
        d.uid        = atoi(uid.c_str());
        d.domain     = domain.empty() ? "u:r:su:s0" : domain;
        d.cleanup    = atoi(cleanup.c_str());
        d.launchType = launch_type.empty() ? "normal" : launch_type;
        d.cmd        = cmd;
        d.boot       = (boot != "0");
        out.push_back(d);
    }
    return out;
}

// function:get_zygote_pids — set of zygote/zygote32/zygote64 pids via pidof.
// calls: popen, fread, pclose, atoi.
static std::set<int> get_zygote_pids() {
    std::set<int> out;
    FILE* p = popen("pidof zygote zygote32 zygote64 2>/dev/null", "r");
    if (!p) return out;
    char buf[512];
    size_t n = fread(buf, 1, sizeof(buf) - 1, p);
    pclose(p);
    buf[n] = '\0';
    const char* s = buf;
    while (*s) {
        while (*s == ' ' || *s == '\n' || *s == '\t') s++;
        if (!*s) break;
        int pid = atoi(s);
        while (*s && *s != ' ' && *s != '\n' && *s != '\t') s++;
        if (pid > 0) out.insert(pid);
    }
    return out;
}

// function:list_matching_pids — runs ps -A -o PID,PPID,NAME | awk '$3=="name"',
// parses pid+ppid rows. calls: popen, fread, pclose, sscanf.
static std::vector<std::pair<int,int>> list_matching_pids(const std::string& name) {
    std::vector<std::pair<int,int>> out;
    std::string cmd = "ps -A -o PID,PPID,NAME | awk '$3==\"" + name + "\"' 2>/dev/null";
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) return out;
    char buf[4096];
    size_t n = fread(buf, 1, sizeof(buf) - 1, p);
    pclose(p);
    buf[n] = '\0';
    const char* s = buf;
    while (*s) {
        int pid = 0, ppid = 0;
        if (sscanf(s, "%d %d", &pid, &ppid) == 2 && pid > 0) out.push_back({pid, ppid});
        while (*s && *s != '\n') s++;
        if (*s == '\n') s++;
    }
    return out;
}

// function:pidCount — count pids of name whose ppid is NOT a zygote.
// calls: get_zygote_pids, list_matching_pids.
static int pidCount(const std::string& name) {
    auto zyg  = get_zygote_pids();
    auto list = list_matching_pids(name);
    int count = 0;
    for (auto& kv : list) if (zyg.count(kv.second) == 0) count++;
    return count;
}

// function:runKillall — SIGKILL every pid of name whose ppid is NOT a zygote.
// calls: get_zygote_pids, list_matching_pids, kill, almightyLog.
static void runKillall(const std::string& name) {
    auto zyg  = get_zygote_pids();
    auto list = list_matching_pids(name);
    for (auto& kv : list) {
        if (zyg.count(kv.second) == 0) {
            kill(kv.first, SIGKILL);
            almightyLog("almighty: cleanup killed pid=%d name=%s", kv.first, name.c_str());
        }
    }
}

// function:forkDaemon — run cleanup if needed, fork, child swaps selset+uid and
// redirects stdout/stderr to log, then execv/execl. returns child pid on success,
// -1 on fork failure. caller should waitpid the child to reap.
// calls: pidCount, runKillall, fork, open, write, dup2, close, setsid, execv, execl, almightyLog, _exit.
static pid_t forkDaemon(Daemon d) {
    almightyLog("almighty: forkDaemon start name=%s path=%s uid=%d domain=%s type=%s cleanup=%d",
         d.name.c_str(), d.path.c_str(), d.uid, d.domain.c_str(), d.launchType.c_str(), d.cleanup);
    if (d.cleanup > 0) {
        int running = pidCount(d.name);
        almightyLog("almighty: %s already_running=%d cleanup=%d", d.name.c_str(), running, d.cleanup);
        if (running >= d.cleanup) {
            runKillall(d.name);
            usleep(100 * 1000);
        }
    }
    pid_t pid = fork();
    if (pid < 0) {
        almightyLog("almighty: fork FAILED name=%s errno=%d", d.name.c_str(), errno);
        return -1;
    }
    if (pid == 0) {
        int fd = open("/proc/selset", O_WRONLY);
        if (fd >= 0) {
            char buf[512];
            int n;
            n = snprintf(buf, sizeof(buf), "proc %d %s\n", (int)getpid(), d.domain.c_str());
            ssize_t w1 = write(fd, buf, n);
            n = snprintf(buf, sizeof(buf), "uid %d %d\n", (int)getpid(), d.uid);
            ssize_t w2 = write(fd, buf, n);
            close(fd);
            almightyLog("almighty child: %s selset proc_w=%zd uid_w=%zd", d.name.c_str(), w1, w2);
        } else {
            almightyLog("almighty child: %s open /proc/selset FAILED errno=%d", d.name.c_str(), errno);
        }
        setsid();
        std::string logPath = "/data/admin/logs/" + d.name + ".log";
        int lfd = open(logPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (lfd >= 0) {
            dup2(lfd, 1);
            dup2(lfd, 2);
            if (lfd > 2) close(lfd);
        } else {
            almightyLog("almighty child: %s open log FAILED path=%s errno=%d", d.name.c_str(), logPath.c_str(), errno);
        }
        if (d.launchType == "normal") {
            char* const argv[] = { const_cast<char*>(d.path.c_str()), nullptr };
            execv(d.path.c_str(), argv);
            almightyLog("almighty child: %s execv FAILED path=%s errno=%d", d.name.c_str(), d.path.c_str(), errno);
        } else {
            execl("/system/bin/sh", "sh", "-c", d.cmd.c_str(), (char*)nullptr);
            almightyLog("almighty child: %s execl FAILED cmd=%s errno=%d", d.name.c_str(), d.cmd.c_str(), errno);
        }
        _exit(127);
    }
    almightyLog("almighty: forked %s pid=%d", d.name.c_str(), (int)pid);
    return pid;
}

// function:is_alive — true if /proc/<pid>/stat exists and state is neither
// 'Z' (zombie) nor 'X' (dead). calls: fopen, fread, fclose, strrchr.
static bool is_alive(pid_t pid) {
    if (pid <= 0) return false;
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/stat", (int)pid);
    FILE* f = fopen(path, "r");
    if (!f) return false;
    char buf[512];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    char* last = strrchr(buf, ')');
    if (!last || last[1] == 0 || last[2] == 0) return false;
    char state = last[2];
    return state != 'Z' && state != 'X';
}

// function:find_in_list — return pointer to Daemon with matching name, or nullptr. calls: nothing.
static const Daemon* find_in_list(const std::string& name) {
    for (auto& d : g_daemonList) if (d.name == name) return &d;
    return nullptr;
}

// function:do_start — reply E01 (not in list), E02 (already started), E03 (fork failed),
// or E00 started <pid>. reserves -2 slot before spawning to block double-starts.
// calls: find_in_list, is_alive, std::thread, forkDaemon, send, waitpid.
static void do_start(int fd, const std::string& name) {
    const Daemon* d = find_in_list(name);
    if (!d) { const char* m = "E01 not in the list\n"; send(fd, m, strlen(m), MSG_NOSIGNAL); return; }
    {
        std::lock_guard<std::mutex> l(g_spawnedMutex);
        auto it = g_spawned.find(name);
        if (it != g_spawned.end()) {
            if (it->second.pid == -2) { const char* m = "E02 already started\n"; send(fd, m, strlen(m), MSG_NOSIGNAL); return; }
            if (it->second.pid > 0 && is_alive(it->second.pid)) { const char* m = "E02 already started\n"; send(fd, m, strlen(m), MSG_NOSIGNAL); return; }
        }
        SpawnedEntry e; e.pid = -2; e.conf = *d; g_spawned[name] = e;
    }
    Daemon copy = *d;
    std::thread([fd, copy]() {
        pid_t pid = forkDaemon(copy);
        if (pid <= 0) {
            { std::lock_guard<std::mutex> l(g_spawnedMutex); auto it = g_spawned.find(copy.name); if (it != g_spawned.end() && it->second.pid == -2) it->second.pid = -1; }
            const char* m = "E03 fork failed\n"; send(fd, m, strlen(m), MSG_NOSIGNAL); return;
        }
        { std::lock_guard<std::mutex> l(g_spawnedMutex); auto it = g_spawned.find(copy.name); if (it != g_spawned.end()) it->second.pid = pid; }
        char reply[64];
        int n = snprintf(reply, sizeof(reply), "E00 started %d\n", (int)pid);
        send(fd, reply, n, MSG_NOSIGNAL);
        int status = 0;
        waitpid(pid, &status, 0);
        { std::lock_guard<std::mutex> l(g_spawnedMutex); auto it = g_spawned.find(copy.name); if (it != g_spawned.end() && it->second.pid == pid) it->second.pid = -1; }
        almightyLog("almighty: %s pid=%d exited status=%d", copy.name.c_str(), (int)pid, status);
    }).detach();
}

// function:do_stop — reply E01 (not in list), E02 (spawning, can't stop),
// E04 (not started), or E00 stopped <pid>. sends SIGKILL, polls /proc until dead.
// watcher thread reaps + clears map. calls: find_in_list, is_alive, kill, usleep, send.
static void do_stop(int fd, const std::string& name) {
    const Daemon* d = find_in_list(name);
    if (!d) { const char* m = "E01 not in the list\n"; send(fd, m, strlen(m), MSG_NOSIGNAL); return; }
    pid_t pid = -1;
    {
        std::lock_guard<std::mutex> l(g_spawnedMutex);
        auto it = g_spawned.find(name);
        if (it == g_spawned.end()) { const char* m = "E04 not started\n"; send(fd, m, strlen(m), MSG_NOSIGNAL); return; }
        if (it->second.pid == -2) { const char* m = "E02 already started\n"; send(fd, m, strlen(m), MSG_NOSIGNAL); return; }
        if (it->second.pid <= 0 || !is_alive(it->second.pid)) { const char* m = "E04 not started\n"; send(fd, m, strlen(m), MSG_NOSIGNAL); return; }
        pid = it->second.pid;
        it->second.user_stopped = true;
        it->second.pid = -1;
    }
    kill(pid, SIGKILL);
    for (int i = 0; i < 100; i++) {
        if (!is_alive(pid)) break;
        usleep(1000);
    }
    char reply[64];
    int n = snprintf(reply, sizeof(reply), "E00 stopped %d\n", (int)pid);
    send(fd, reply, n, MSG_NOSIGNAL);
}

// function:do_restart — "ALL" → do_restart_all. else reply E01/E02/E03/E00 started.
// kills old if alive, then spawns fresh. calls: do_restart_all, find_in_list,
// is_alive, kill, usleep, std::thread, forkDaemon, send, waitpid.
static void do_restart(int fd, const std::string& name) {
    if (name == "ALL") { do_restart_all(fd); return; }
    const Daemon* d = find_in_list(name);
    if (!d) { const char* m = "E01 not in the list\n"; send(fd, m, strlen(m), MSG_NOSIGNAL); return; }
    pid_t oldpid = -1;
    {
        std::lock_guard<std::mutex> l(g_spawnedMutex);
        auto it = g_spawned.find(name);
        if (it != g_spawned.end()) {
            if (it->second.pid == -2) { const char* m = "E02 already started\n"; send(fd, m, strlen(m), MSG_NOSIGNAL); return; }
            if (it->second.pid > 0 && is_alive(it->second.pid)) oldpid = it->second.pid;
        }
        SpawnedEntry e; e.pid = -2; e.conf = *d; g_spawned[name] = e;
    }
    if (oldpid > 0) {
        kill(oldpid, SIGKILL);
        for (int i = 0; i < 100; i++) {
            if (!is_alive(oldpid)) break;
            usleep(1000);
        }
    }
    Daemon copy = *d;
    std::thread([fd, copy]() {
        pid_t pid = forkDaemon(copy);
        if (pid <= 0) {
            { std::lock_guard<std::mutex> l(g_spawnedMutex); auto it = g_spawned.find(copy.name); if (it != g_spawned.end() && it->second.pid == -2) it->second.pid = -1; }
            const char* m = "E03 fork failed\n"; send(fd, m, strlen(m), MSG_NOSIGNAL); return;
        }
        { std::lock_guard<std::mutex> l(g_spawnedMutex); auto it = g_spawned.find(copy.name); if (it != g_spawned.end()) it->second.pid = pid; }
        char reply[64];
        int n = snprintf(reply, sizeof(reply), "E00 started %d\n", (int)pid);
        send(fd, reply, n, MSG_NOSIGNAL);
        int status = 0;
        waitpid(pid, &status, 0);
        { std::lock_guard<std::mutex> l(g_spawnedMutex); auto it = g_spawned.find(copy.name); if (it != g_spawned.end() && it->second.pid == pid) it->second.pid = -1; }
        almightyLog("almighty: %s pid=%d exited status=%d", copy.name.c_str(), (int)pid, status);
    }).detach();
}

// function:do_restart_all — SIGKILL every tracked daemon (boot=0 too), wait /proc dead,
// then spawn every boot=1 daemon in g_daemonList with its own watcher thread.
// reply "E00 restarted <listSize> killed <killed> started <bootCount>".
// calls: kill, is_alive, usleep, std::thread, forkDaemon, send, almightyLog.
static void do_restart_all(int fd) {
    std::lock_guard<std::mutex> serial(g_restartAllMutex);
    g_daemonList = parseDaemons();
    std::vector<pid_t> toKill;
    {
        std::lock_guard<std::mutex> l(g_spawnedMutex);
        for (auto& kv : g_spawned) {
            if (kv.second.pid > 0 && is_alive(kv.second.pid)) toKill.push_back(kv.second.pid);
            kv.second.pid = -1;
        }
    }
    int killed = 0;
    for (pid_t p : toKill) {
        if (kill(p, SIGKILL) == 0) killed++;
    }
    for (pid_t p : toKill) {
        for (int i = 0; i < 100; i++) {
            if (!is_alive(p)) break;
            usleep(1000);
        }
    }
    int started = 0;
    for (size_t i = 0; i < g_daemonList.size(); i++) {
        Daemon copy = g_daemonList[i];
        if (!copy.boot) continue;
        {
            std::lock_guard<std::mutex> l(g_spawnedMutex);
            SpawnedEntry e; e.pid = -2; e.conf = copy; g_spawned[copy.name] = e;
        }
        started++;
        std::thread([copy]() {
            pid_t pid = forkDaemon(copy);
            {
                std::lock_guard<std::mutex> l(g_spawnedMutex);
                auto it = g_spawned.find(copy.name);
                if (it != g_spawned.end()) it->second.pid = (pid > 0) ? pid : -1;
            }
            if (pid > 0) {
                int status = 0;
                waitpid(pid, &status, 0);
                {
                    std::lock_guard<std::mutex> l(g_spawnedMutex);
                    auto it = g_spawned.find(copy.name);
                    if (it != g_spawned.end() && it->second.pid == pid) it->second.pid = -1;
                }
                almightyLog("almighty: %s pid=%d exited status=%d", copy.name.c_str(), (int)pid, status);
            }
        }).detach();
    }
    char reply[128];
    int n = snprintf(reply, sizeof(reply), "E00 restarted %d killed %d started %d\n",
                     (int)g_daemonList.size(), killed, started);
    send(fd, reply, n, MSG_NOSIGNAL);
    almightyLog("almighty: RESTART ALL list=%d killed=%d started=%d",
                (int)g_daemonList.size(), killed, started);
}

// function:respawn_watchdog_thread — every 2s scans g_spawned, respawns any critical
// daemon that died on its own (not user-stopped) with a 5s rate-limit between attempts.
// each respawn spawns inline watcher thread so future deaths are caught again.
// calls: forkDaemon, waitpid, std::thread.
static void respawn_watchdog_thread() {
    while (true) {
        std::this_thread::sleep_for(std::chrono::seconds(2));
        long long nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        std::vector<Daemon> toRespawn;
        {
            std::lock_guard<std::mutex> l(g_spawnedMutex);
            for (auto& kv : g_spawned) {
                SpawnedEntry& e = kv.second;
                if (!e.conf.critical) continue;
                if (e.user_stopped) continue;
                if (e.pid != -1) continue;
                if (nowMs - e.last_respawn_ms < 5000) continue;
                e.last_respawn_ms = nowMs;
                e.pid = -2;
                toRespawn.push_back(e.conf);
            }
        }
        for (auto& d : toRespawn) {
            almightyLog("almighty: watchdog respawning critical %s", d.name.c_str());
            std::thread([d]() {
                pid_t pid = forkDaemon(d);
                {
                    std::lock_guard<std::mutex> l(g_spawnedMutex);
                    auto it = g_spawned.find(d.name);
                    if (it != g_spawned.end() && it->second.pid == -2) it->second.pid = (pid > 0) ? pid : -1;
                }
                if (pid > 0) {
                    int status = 0;
                    waitpid(pid, &status, 0);
                    {
                        std::lock_guard<std::mutex> l(g_spawnedMutex);
                        auto it = g_spawned.find(d.name);
                        if (it != g_spawned.end() && it->second.pid == pid) it->second.pid = -1;
                    }
                    almightyLog("almighty: %s pid=%d exited status=%d", d.name.c_str(), (int)pid, status);
                }
            }).detach();
        }
    }
}

// function:relabelViaSelSet — writes "file <path> <ctx>\n" to /proc/selset, best-effort silent. calls: open, snprintf, write, close.
static void relabelViaSelSet(const char* path, const char* ctx) {
    int fd = open("/proc/selset", O_WRONLY);
    if (fd < 0) return;
    char buf[512];
    int n = snprintf(buf, sizeof(buf), "file %s %s\n", path, ctx);
    if (n > 0 && n < (int)sizeof(buf)) write(fd, buf, n);
    close(fd);
}

// function:createListenSocket — mkdir /data/admin/almighty, unlink stale, bind, chmod 777, listen, relabel folder+socket via selset. returns fd or -1. calls: mkdir, chmod, unlink, socket, bind, listen, relabelViaSelSet.
static int createListenSocket() {
    int fd;
    struct sockaddr_un addr;
    mkdir("/data/admin", 0777);
    mkdir(ALMIGHTY_DIR, 0777);
    chmod(ALMIGHTY_DIR, 0777);
    unlink(ALMIGHTY_SOCK);
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, ALMIGHTY_SOCK, sizeof(addr.sun_path) - 1);
    if (bind(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) { close(fd); return -1; }
    chmod(ALMIGHTY_SOCK, 0777);
    if (listen(fd, 16) < 0) { close(fd); return -1; }
    relabelViaSelSet(ALMIGHTY_DIR,  "u:object_r:system_app_data_file:s0");
    relabelViaSelSet(ALMIGHTY_SOCK, "u:object_r:system_app_data_file:s0");
    return fd;
}

// function:runCmd — popen cmd, drain stdout. fd<0 = fire-and-forget (emergency), discards output; fd>=0 streams back + CMD_END_MARKER. calls: popen, read, fileno, send, pclose.
static void runCmd(int fd, const std::string& cmd) {
    FILE* p;
    char buf[4096];
    size_t n;
    p = popen(cmd.c_str(), "r");
    if (!p) {
        if (fd >= 0) {
            const char* err = "cmd failed to start\n";
            send(fd, err, strlen(err), MSG_NOSIGNAL);
            send(fd, CMD_END_MARKER, strlen(CMD_END_MARKER), MSG_NOSIGNAL);
        }
        return;
    }
    while ((n = fread(buf, 1, sizeof(buf), p)) > 0) {
        if (fd < 0) continue;
        size_t sent = 0;
        while (sent < n) {
            ssize_t w = send(fd, buf + sent, n - sent, MSG_NOSIGNAL);
            if (w <= 0) break;
            sent += (size_t)w;
        }
    }
    pclose(p);
    if (fd >= 0) send(fd, CMD_END_MARKER, strlen(CMD_END_MARKER), MSG_NOSIGNAL);
}

// function:clientThread — read lines from one client, on "CMD <x>" run it and reply to that client only. calls: read, runCmd, send, close.
static void clientThread(int fd) {
    std::string buf;
    char tmp[1024];
    while (true) {
        ssize_t n = read(fd, tmp, sizeof(tmp));
        if (n <= 0) break;
        buf.append(tmp, (size_t)n);
        size_t pos;
        while ((pos = buf.find('\n')) != std::string::npos) {
            std::string line = buf.substr(0, pos);
            buf.erase(0, pos + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            if (line.rfind("CMD ", 0) == 0) {
                runCmd(fd, line.substr(4));
            } else if (line.rfind("START ", 0) == 0) {
                do_start(fd, line.substr(6));
            } else if (line.rfind("STOP ", 0) == 0) {
                do_stop(fd, line.substr(5));
            } else if (line.rfind("RESTART ", 0) == 0) {
                do_restart(fd, line.substr(8));
            }
        }
    }
    close(fd);
}

// function:listenerThread — accept loop, spawn detached clientThread per client. calls: accept, std::thread.
static void listenerThread(int srv) {
    while (true) {
        int cli = accept(srv, nullptr, nullptr);
        if (cli < 0) continue;
        std::thread(clientThread, cli).detach();
    }
}

// function:sendStartToSu — connect to /data/admin/su, write "START\n", close. silent on fail. calls: socket, connect, send, close.
static void sendStartToSu() {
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

#define EMERGENCY_PATH  "/data/admin/almighty.emergency"
#define EMERGENCY_LABEL "u:object_r:system_app_data_file:s0"

// function:setupEmergencyFile — create or truncate EMERGENCY_PATH to 0 bytes, chmod 0777, relabel. calls: open, close, chmod, relabelViaSelSet.
static void setupEmergencyFile() {
    int fd = open(EMERGENCY_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (fd >= 0) close(fd);
    chmod(EMERGENCY_PATH, 0777);
    relabelViaSelSet(EMERGENCY_PATH, EMERGENCY_LABEL);
    almightyLog("almighty: emergency file ready 0777");
}

// function:emergencyThread — inotify on EMERGENCY_PATH. IN_CLOSE_WRITE+size>0 → read whole file, run each line via runCmd(-1), truncate to 0, relabel. IN_DELETE_SELF/IN_MOVE_SELF → recreate+relabel+rearm. calls: inotify_init1, inotify_add_watch, poll, read, stat, open, read, close, runCmd, setupEmergencyFile.
static void emergencyThread() {
    for (;;) {
        int ifd = inotify_init1(IN_CLOEXEC);
        if (ifd < 0) { usleep(500 * 1000); continue; }
        int wd = inotify_add_watch(ifd, EMERGENCY_PATH, IN_CLOSE_WRITE | IN_DELETE_SELF | IN_MOVE_SELF);
        if (wd < 0) { close(ifd); usleep(500 * 1000); continue; }
        bool rearm = false;
        while (!rearm) {
            struct pollfd pfd;
            pfd.fd = ifd;
            pfd.events = POLLIN;
            pfd.revents = 0;
            int pr = poll(&pfd, 1, -1);
            if (pr < 0) { if (errno == EINTR) continue; break; }
            if (!(pfd.revents & POLLIN)) continue;
            char evbuf[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
            ssize_t len = read(ifd, evbuf, sizeof(evbuf));
            if (len <= 0) continue;
            ssize_t i = 0;
            while (i < len) {
                struct inotify_event* ev = (struct inotify_event*)(evbuf + i);
                if (ev->mask & (IN_DELETE_SELF | IN_MOVE_SELF)) {
                    rearm = true;
                    break;
                }
                if (ev->mask & IN_CLOSE_WRITE) {
                    struct stat st;
                    if (stat(EMERGENCY_PATH, &st) != 0 || st.st_size <= 0) {
                        i += sizeof(struct inotify_event) + ev->len;
                        continue;
                    }
                    int rfd = open(EMERGENCY_PATH, O_RDONLY);
                    std::string cmds;
                    if (rfd >= 0) {
                        char rbuf[4096];
                        ssize_t rn;
                        while ((rn = read(rfd, rbuf, sizeof(rbuf))) > 0) cmds.append(rbuf, (size_t)rn);
                        close(rfd);
                    }
                    int tfd = open(EMERGENCY_PATH, O_WRONLY | O_TRUNC);
                    if (tfd >= 0) close(tfd);
                    relabelViaSelSet(EMERGENCY_PATH, EMERGENCY_LABEL);
                    size_t p = 0;
                    while (p < cmds.size()) {
                        size_t nl = cmds.find('\n', p);
                        if (nl == std::string::npos) nl = cmds.size();
                        std::string line = cmds.substr(p, nl - p);
                        p = nl + 1;
                        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
                        size_t lead = 0;
                        while (lead < line.size() && (line[lead] == ' ' || line[lead] == '\t')) lead++;
                        if (lead > 0) line = line.substr(lead);
                        if (line.empty()) continue;
                        almightyLog("almighty: emergency cmd=%s", line.c_str());
                        runCmd(-1, line);
                    }
                }
                i += sizeof(struct inotify_event) + ev->len;
            }
        }
        close(ifd);
        setupEmergencyFile();
        usleep(200 * 1000);
    }
}

// function:main — open logs, listen socket, listener thread, fork all daemons with
// one watcher thread each, send START to su, pause forever. calls: openLogs,
// almightyLog, createListenSocket, listenerThread, parseDaemons, forkDaemon, sendStartToSu.
int main() {
    almightyLog("almighty: main start uid=%d pid=%d", (int)getuid(), (int)getpid());
    mkdir("/data/admin", 0777);
    mkdir("/data/admin/logs", 0777);

    setupEmergencyFile();
    std::thread(emergencyThread).detach();

    int srv = createListenSocket();
    if (srv < 0) { almightyLog("almighty: createListenSocket FAILED"); return 1; }
    almightyLog("almighty: listening on %s", ALMIGHTY_SOCK);

    std::thread(listenerThread, srv).detach();

    g_daemonList = parseDaemons();
    almightyLog("almighty: parsed %zu daemons from %s", g_daemonList.size(), DAEMONS_LIST);
    for (size_t i = 0; i < g_daemonList.size(); i++) {
        Daemon copy = g_daemonList[i];
        if (!copy.boot) {
            almightyLog("almighty: %s boot=0, skipping auto-start", copy.name.c_str());
            continue;
        }
        {
            std::lock_guard<std::mutex> l(g_spawnedMutex);
            SpawnedEntry e; e.pid = -2; e.conf = copy; g_spawned[copy.name] = e;
        }
        std::thread([copy]() {
            pid_t pid = forkDaemon(copy);
            {
                std::lock_guard<std::mutex> l(g_spawnedMutex);
                auto it = g_spawned.find(copy.name);
                if (it != g_spawned.end()) it->second.pid = (pid > 0) ? pid : -1;
            }
            if (pid > 0) {
                int status = 0;
                waitpid(pid, &status, 0);
                {
                    std::lock_guard<std::mutex> l(g_spawnedMutex);
                    auto it = g_spawned.find(copy.name);
                    if (it != g_spawned.end() && it->second.pid == pid) it->second.pid = -1;
                }
                almightyLog("almighty: %s pid=%d exited status=%d", copy.name.c_str(), (int)pid, status);
            }
        }).detach();
    }

    sendStartToSu();
    almightyLog("almighty: START sent to /data/admin/su");

    // watchdog: respawn critical daemons that die on their own 🛡️
    std::thread(respawn_watchdog_thread).detach();

    for (;;) pause();
    return 0;
}