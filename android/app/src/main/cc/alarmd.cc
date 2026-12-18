// alarmd.cc — per-alarm scheduling daemon. Reads /data/admin/alarm/auto, spawns
// one worker thread per active alarm, plus one unified sleeper thread (no
// timerfd) that sleeps until the nearest queued fire. Workers pick random ALARM
// times inside each alarm's window (S_TIME to E_TIME-60s), avoid same-second
// collisions, and push to a shared queue. Sleeper wakes owning worker on fire.
// Broadcasts "ALARM <name>" (one-shot) or "HAZARD <name>" (last minute, music
// loop on Kotlin) to all clients with a 100ms gap. Socket accepts REFRESH + LIST.
// Midnight rewrites all CHECK="false" and reloads. 🕒

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <cstdint>
#include <ctime>
#include <cctype>
#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <chrono>
#include <queue>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
// timerfd removed — replaced by sleeper threads (timerfd caused phone bugs)
#include <poll.h>
#include <signal.h>

#define SOCK_DIR          "/data/admin/alarm"
#define SOCK_PATH         "/data/admin/alarm/command"
#define AUTO_PATH         "/data/admin/alarm/auto"
#define MAX_ALARMS        64
#define BROADCAST_GAP_MS  100
#define HAZARD_LEAD_MS    60000
#define SCHED_BUFFER_MS   10000

// struct:AlarmConf — one parsed auto-file line.
struct AlarmConf {
    std::string name;
    int sh, sm, ss, sms;
    int eh, em, es, ems;
    bool days[7];
    bool checked;
};

// struct:QueueItem — one pending fire time in the shared queue.
struct QueueItem {
    int64_t epochMs;
    int alarmIdx;
    bool isHazard;
    bool operator<(const QueueItem& o) const { return epochMs > o.epochMs; }
};

// g_clients — all currently connected client fds. 🔌
static std::vector<int> g_clients;
static std::mutex g_clientsMutex;

// g_confs — parsed alarm lines from auto file. 🔒
static std::vector<AlarmConf> g_confs;

// g_queue / g_secondCount — pending fire times, min-heap by epochMs. 🔒
static std::priority_queue<QueueItem> g_queue;
static std::mutex g_queueMutex;
static std::map<int64_t, int> g_secondCount;

// g_running — scheduler + workers keep looping while true. 🏃
static std::atomic<bool> g_running{false};

// g_scheduler removed — replaced by g_sleeper (unified sleeper thread). 🧵

// g_workers — one worker thread per active alarm. 🧵
static std::vector<std::thread> g_workers;

// per-worker CVs and state. 📬
static std::mutex g_workerMutex[MAX_ALARMS];
static std::condition_variable g_workerCv[MAX_ALARMS];
static bool g_workerFired[MAX_ALARMS];
static bool g_workerExit[MAX_ALARMS];
static QueueItem g_workerItem[MAX_ALARMS];

// g_sleeper* — unified sleeper thread that replaces timerfd-based scheduler. 🛌
static std::thread              g_sleeper;
static std::mutex               g_sleeperMutex;
static std::condition_variable  g_sleeperCv;
static std::atomic<bool>        g_sleeperShouldRun{false};

// g_midnight* — independent midnight sleeper thread. 🕛
static std::thread              g_midnight;
static std::mutex               g_midnightMutex;
static std::condition_variable  g_midnightCv;
static std::atomic<bool>        g_midnightShouldRun{false};

// g_bcastMutex / g_lastBcastMs — 100ms broadcast gap enforcement. ⏱️
static std::mutex g_bcastMutex;
static int64_t g_lastBcastMs = 0;

// g_todayDate — today's local date string ("YYYY-MM-DD"), filled at startup + refreshed at midnight. 📅
static std::string g_todayDate;

// function:wallClockMs — current wall-clock epoch in milliseconds. calls: clock_gettime.
static int64_t wallClockMs() {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

// function:refreshTodayDate — fills g_todayDate with today's local date "YYYY-MM-DD". calls: time, localtime_r, strftime.
static void refreshTodayDate() {
    time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    char buf[16];
    strftime(buf, sizeof(buf), "%Y-%m-%d", &tm_now);
    g_todayDate = buf;
}

// function:broadcastToAll — sends a line to every connected client, drops dead fds. calls: send, close.
static void broadcastToAll(const std::string& msg) {
    std::lock_guard<std::mutex> lock(g_clientsMutex);
    std::string line = msg + "\n";
    for (size_t i = 0; i < g_clients.size(); ) {
        ssize_t n = send(g_clients[i], line.c_str(), line.size(), MSG_NOSIGNAL);
        if (n <= 0) {
            close(g_clients[i]);
            g_clients.erase(g_clients.begin() + i);
        } else {
            i++;
        }
    }
}

// function:broadcastWithGap — enforces min 100ms between broadcasts, then sends. calls: broadcastToAll, usleep, wallClockMs.
static void broadcastWithGap(const std::string& msg) {
    std::lock_guard<std::mutex> lock(g_bcastMutex);
    int64_t now = wallClockMs();
    int64_t elapsed = now - g_lastBcastMs;
    if (elapsed < BROADCAST_GAP_MS) {
        int64_t sleepUs = (BROADCAST_GAP_MS - elapsed) * 1000;
        if (sleepUs > 0) usleep((useconds_t)sleepUs);
    }
    broadcastToAll(msg);
    g_lastBcastMs = wallClockMs();
}

// function:todToEpochMs — converts h24:mm:ss.ms to today's epoch ms. calls: localtime_r, mktime.
static int64_t todToEpochMs(int h24, int mm, int ss, int ms) {
    time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    struct tm tgt = tm_now;
    tgt.tm_hour = h24;
    tgt.tm_min = mm;
    tgt.tm_sec = ss;
    tgt.tm_isdst = -1;
    time_t t = mktime(&tgt);
    return (int64_t)t * 1000 + ms;
}

// function:nextMidnightMs — epoch ms of next 00:00:00.000. calls: time, localtime_r, mktime.
static int64_t nextMidnightMs() {
    time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    struct tm tm_mid = tm_now;
    tm_mid.tm_hour = 0;
    tm_mid.tm_min = 0;
    tm_mid.tm_sec = 0;
    tm_mid.tm_isdst = -1;
    time_t t = mktime(&tm_mid);
    if (t <= now + 1) t += 86400;
    return (int64_t)t * 1000;
}

// function:queueContainsSecond — true if queue has any item in same second. calls: nothing.
static bool queueContainsSecond(int64_t epochMs) {
    std::lock_guard<std::mutex> lock(g_queueMutex);
    return g_secondCount.count(epochMs / 1000) > 0;
}

// function:pushQueue — adds one item to queue and wakes the sleeper to recompute its next target. calls: g_sleeperCv.notify_one.
static void pushQueue(int64_t whenMs, int alarmIdx, bool isHazard) {
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        QueueItem item{whenMs, alarmIdx, isHazard};
        g_queue.push(item);
        g_secondCount[whenMs / 1000]++;
    }
    g_sleeperCv.notify_one();
}

// function:parseTime12 — "HH:MM:SS:MMM:AM|PM" → h24 + h/m/s/ms. calls: sscanf, toupper.
static bool parseTime12(const std::string& s, int& h24, int& mm, int& ss, int& ms) {
    char ampm[8] = {0};
    int hh = 0, mi = 0, se = 0, msi = 0;
    if (sscanf(s.c_str(), "%d:%d:%d:%d:%7s", &hh, &mi, &se, &msi, ampm) != 5) return false;
    if (hh < 1 || hh > 12) return false;
    if (mi < 0 || mi > 59) return false;
    if (se < 0 || se > 59) return false;
    if (msi < 0 || msi > 999) return false;
    bool pm = (toupper(ampm[0]) == 'P');
    h24 = pm ? (hh == 12 ? 12 : hh + 12) : (hh == 12 ? 0 : hh);
    mm = mi; ss = se; ms = msi;
    return true;
}

// function:parseDays — "MON,THU,SAT" → days[7], true only if every token is valid and at least one present. calls: toupper.
static bool parseDays(const std::string& s, bool days[7]) {
    for (int i = 0; i < 7; i++) days[i] = false;
    static const char* names[] = {"SUN","MON","TUE","WED","THU","FRI","SAT"};
    std::stringstream ss(s);
    std::string tok;
    bool anyOk = false;
    while (std::getline(ss, tok, ',')) {
        size_t a = tok.find_first_not_of(" \t");
        size_t b = tok.find_last_not_of(" \t");
        if (a == std::string::npos) return false;
        tok = tok.substr(a, b - a + 1);
        for (auto& ch : tok) ch = (char)toupper((unsigned char)ch);
        bool matched = false;
        for (int i = 0; i < 7; i++) {
            if (tok == names[i]) { days[i] = true; matched = true; anyOk = true; break; }
        }
        if (!matched) return false;
    }
    return anyOk;
}

// function:extractQuoted — finds KEY="VALUE" in a line, returns VALUE. calls: find.
static bool extractQuoted(const std::string& line, const std::string& key, std::string& out) {
    std::string needle = key + "=\"";
    size_t p = line.find(needle);
    if (p == std::string::npos) return false;
    size_t start = p + needle.size();
    size_t end = line.find('"', start);
    if (end == std::string::npos) return false;
    out = line.substr(start, end - start);
    return true;
}

// function:parseAutoLine — one auto-file line → AlarmConf. calls: extractQuoted, parseTime12, parseDays.
static bool parseAutoLine(const std::string& line, AlarmConf& out) {
    std::string sTime, eTime, dateStr, checkStr, name;
    if (!extractQuoted(line, "S_TIME", sTime)) return false;
    if (!extractQuoted(line, "E_TIME", eTime)) return false;
    if (!extractQuoted(line, "DATE", dateStr)) return false;
    if (!extractQuoted(line, "CHECK", checkStr)) return false;
    if (!extractQuoted(line, "NAME", name)) return false;
    if (name.empty()) return false;
    if (!parseTime12(sTime, out.sh, out.sm, out.ss, out.sms)) return false;
    if (!parseTime12(eTime, out.eh, out.em, out.es, out.ems)) return false;
    if (!parseDays(dateStr, out.days)) return false;
    if (checkStr != "true" && checkStr != "false") return false;
    out.checked = (checkStr == "true");
    out.name = name;
    return true;
}

// function:parseAutoFile — reads file, parses every valid line into g_confs. calls: fopen, fgets, parseAutoLine.
static void parseAutoFile(const char* path) {
    g_confs.clear();
    FILE* f = fopen(path, "r");
    if (!f) return;
    char line[2048];
    while (fgets(line, sizeof(line), f)) {
        size_t n = strlen(line);
        while (n > 0 && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = '\0';
        if (n == 0) continue;
        AlarmConf c{};
        if (parseAutoLine(line, c)) g_confs.push_back(c);
    }
    fclose(f);
}

// function:alarmStillActiveToday — re-reads auto file, returns true only if NAME has today's weekday in DATE. calls: fopen, fgets, extractQuoted, parseDays, localtime_r.
static bool alarmStillActiveToday(const std::string& name) {
    time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    int today = tm_now.tm_wday;
    FILE* f = fopen(AUTO_PATH, "r");
    if (!f) return false;
    char line[2048];
    bool active = false;
    while (fgets(line, sizeof(line), f)) {
        size_t n = strlen(line);
        while (n > 0 && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = '\0';
        if (n == 0) continue;
        std::string s(line, n);
        std::string nameOut, dateOut;
        if (!extractQuoted(s, "NAME", nameOut)) continue;
        if (nameOut != name) continue;
        if (!extractQuoted(s, "DATE", dateOut)) { active = false; break; }
        bool days[7];
        if (!parseDays(dateOut, days)) { active = false; break; }
        active = days[today];
        break;
    }
    fclose(f);
    return active;
}

// function:removeQueuedForIdx — physically removes every pending queue item for alarm idx, updates g_secondCount. calls: g_queueMutex.
static void removeQueuedForIdx(int idx) {
    std::lock_guard<std::mutex> qlock(g_queueMutex);
    std::priority_queue<QueueItem> kept;
    while (!g_queue.empty()) {
        QueueItem it = g_queue.top();
        g_queue.pop();
        if (it.alarmIdx == idx) {
            auto scit = g_secondCount.find(it.epochMs / 1000);
            if (scit != g_secondCount.end()) { if (--scit->second <= 0) g_secondCount.erase(scit); }
        } else {
            kept.push(it);
        }
    }
    std::swap(g_queue, kept);
}

// function:safeBroadcastAlarm — final gate before firing. if alarm no longer active today, erase queue items + return false. else broadcast + return true. calls: alarmStillActiveToday, removeQueuedForIdx, broadcastWithGap.
static bool safeBroadcastAlarm(const std::string& name, int idx, const std::string& msg) {
    if (!alarmStillActiveToday(name)) {
        removeQueuedForIdx(idx);
        return false;
    }
    broadcastWithGap(msg);
    return true;
}

// function:rewriteAutoAllUnchecked — flips every CHECK="true" to CHECK="false". calls: fopen, fread, fopen write.
static void rewriteAutoAllUnchecked() {
    FILE* f = fopen(AUTO_PATH, "r");
    if (!f) return;
    std::string all;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) all.append(buf, n);
    fclose(f);
    std::string out;
    out.reserve(all.size());
    size_t i = 0;
    while (i < all.size()) {
        size_t p = all.find("CHECK=\"", i);
        if (p == std::string::npos) { out.append(all, i, std::string::npos); break; }
        out.append(all, i, p - i);
        size_t valStart = p + 7;
        size_t valEnd = all.find('"', valStart);
        if (valEnd == std::string::npos) { out.append(all, p, std::string::npos); break; }
        std::string val = all.substr(valStart, valEnd - valStart);
        std::string lowered = val;
        for (auto& ch : lowered) ch = (char)tolower((unsigned char)ch);
        out += "CHECK=\"";
        out += (lowered == "true") ? "false" : val;
        out += "\"";
        i = valEnd + 1;
    }
    f = fopen(AUTO_PATH, "w");
    if (!f) return;
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
}

// function:todayDDMMYY — returns today's local date as dd/mm/yy text. calls: time, localtime_r, snprintf.
static std::string todayDDMMYY() {
    time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    char buf[16];
    snprintf(buf, sizeof(buf), "%02d/%02d/%02d", tm_now.tm_mday, tm_now.tm_mon + 1, (tm_now.tm_year + 1900) % 100);
    return std::string(buf);
}

// function:checkLastDate — ensures first line of auto file is lastdate=<today>. if missing or different, rewrites first line + unchecks all alarms. if auto file missing, creates it with just the lastdate line. calls: todayDDMMYY, fopen, fread, fopen write, rewriteAutoAllUnchecked.
static void checkLastDate() {
    std::string today = todayDDMMYY();
    std::string todayLine = "lastdate=" + today;

    FILE* f = fopen(AUTO_PATH, "r");
    if (!f) {
        f = fopen(AUTO_PATH, "w");
        if (!f) return;
        std::string line = todayLine + "\n";
        fwrite(line.data(), 1, line.size(), f);
        fclose(f);
        return;
    }

    std::string all;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) all.append(buf, n);
    fclose(f);

    size_t nl = all.find('\n');
    std::string firstLine = (nl == std::string::npos) ? all : all.substr(0, nl);
    std::string content = (nl == std::string::npos) ? std::string() : all.substr(nl + 1);
    if (firstLine.rfind("lastdate=", 0) != 0) {
        content = all;
    }
    if (firstLine == todayLine) return;
    std::string out = todayLine + "\n" + content;
    f = fopen(AUTO_PATH, "w");
    if (!f) return;
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
    rewriteAutoAllUnchecked();
}

// function:make_socket_dir — creates /data/admin/alarm if missing, chmod 0777.
// calls: mkdir, chmod.
static void make_socket_dir() {
    mkdir("/data/admin", 0777);
    mkdir(SOCK_DIR, 0777);
    chmod(SOCK_DIR, 0777);
}

// function:create_listen_socket — creates, binds, listens on SOCK_PATH.
// calls: socket, unlink, bind, chmod, listen.
static int create_listen_socket() {
    unlink(SOCK_PATH);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);
    if (bind(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) { close(fd); return -1; }
    chmod(SOCK_PATH, 0777);
    if (listen(fd, 16) < 0) { close(fd); return -1; }
    return fd;
}

// forward decls — shutdownAll/reloadAll defined later, midnightLoop runs as its own thread. 🕛
static void shutdownAll();
static void reloadAll();

// function:midnightLoop — sleeper thread that wakes at next 00:00:00.000, shutdowns + reloads alarms, then re-arms next midnight. calls: nextMidnightMs, wallClockMs, shutdownAll, rewriteAutoAllUnchecked, reloadAll.
static void midnightLoop() {
    while (g_midnightShouldRun.load()) {
        int64_t targetMs = nextMidnightMs();
        std::unique_lock<std::mutex> lock(g_midnightMutex);
        g_midnightCv.wait_until(lock,
            std::chrono::system_clock::time_point(std::chrono::milliseconds(targetMs)),
            []{ return !g_midnightShouldRun.load(); });
        if (!g_midnightShouldRun.load()) return;
        if (wallClockMs() < targetMs) continue;
        lock.unlock();
        refreshTodayDate();
        shutdownAll();
        rewriteAutoAllUnchecked();
        reloadAll();
    }
}

// function:workerLoop — one alarm's scheduling. pushes random ALARM candidates + one HAZARD at E_TIME, broadcasts on fire. calls: wallClockMs, todToEpochMs, queueContainsSecond, pushQueue, broadcastWithGap.
static void workerLoop(int idx) {
    if (idx < 0 || idx >= (int)g_confs.size()) return;
    AlarmConf c = g_confs[idx];
    int64_t sMs = todToEpochMs(c.sh, c.sm, c.ss, c.sms);
    int64_t eMs = todToEpochMs(c.eh, c.em, c.es, c.ems);
    if (sMs >= eMs) return;
    int64_t nowMs = wallClockMs();
    if (nowMs >= eMs + HAZARD_LEAD_MS) { safeBroadcastAlarm(c.name, idx, "ALARM " + c.name); return; }
    if (nowMs >= eMs) { safeBroadcastAlarm(c.name, idx, "HAZARD " + c.name); return; }
    pushQueue(eMs, idx, true);
    if (nowMs < eMs - HAZARD_LEAD_MS) {
        while (g_running && !g_workerExit[idx]) {
            nowMs = wallClockMs();
            int64_t cut = eMs - HAZARD_LEAD_MS - SCHED_BUFFER_MS;
            if (nowMs >= cut) break;
            int64_t lo = std::max<int64_t>(nowMs + 1000, sMs);
            int64_t hi = cut;
            if (lo >= hi) break;
            int64_t pickMs = 0;
            bool picked = false;
            for (int attempt = 0; attempt < 100; attempt++) {
                int64_t range = hi - lo;
                int64_t cand = lo + (int64_t)(rand()) % (range + 1);
                cand = (cand / 1000) * 1000;
                if (cand < lo) cand += 1000;
                if (cand >= hi) continue;
                if (!queueContainsSecond(cand)) { pickMs = cand; picked = true; break; }
            }
            if (!picked) break;
            pushQueue(pickMs, idx, false);
            std::unique_lock<std::mutex> lock(g_workerMutex[idx]);
            g_workerCv[idx].wait(lock, [idx]{ return g_workerFired[idx] || !g_running || g_workerExit[idx]; });
            if (!g_running || g_workerExit[idx]) return;
            g_workerFired[idx] = false;
            lock.unlock();
            if (!safeBroadcastAlarm(c.name, idx, "ALARM " + c.name)) return;
        }
    }
    {
        std::unique_lock<std::mutex> lock(g_workerMutex[idx]);
        g_workerCv[idx].wait(lock, [idx]{ return g_workerFired[idx] || !g_running || g_workerExit[idx]; });
        if (!g_running || g_workerExit[idx]) return;
        g_workerFired[idx] = false;
    }
    safeBroadcastAlarm(c.name, idx, "HAZARD " + c.name);
}

// function:sleeperLoop — unified sleeper thread replacing timerfd scheduler. sleeps until nearest queued fire, wakes owning worker, re-computes on new earlier item. calls: wallClockMs, g_workerCv[idx].notify_one.
static void sleeperLoop() {
    std::unique_lock<std::mutex> lock(g_sleeperMutex);
    while (g_sleeperShouldRun.load()) {
        int64_t nextFire = INT64_MAX;
        {
            std::lock_guard<std::mutex> qlock(g_queueMutex);
            if (!g_queue.empty()) nextFire = g_queue.top().epochMs;
        }
        if (nextFire == INT64_MAX) {
            g_sleeperCv.wait(lock, []{
                if (!g_sleeperShouldRun.load()) return true;
                std::lock_guard<std::mutex> q(g_queueMutex);
                return !g_queue.empty();
            });
            continue;
        }
        int64_t nowMs = wallClockMs();
        if (nextFire > nowMs) {
            g_sleeperCv.wait_for(lock, std::chrono::milliseconds(nextFire - nowMs), [nextFire]{
                if (!g_sleeperShouldRun.load()) return true;
                std::lock_guard<std::mutex> q(g_queueMutex);
                if (g_queue.empty()) return true;
                return g_queue.top().epochMs < nextFire;
            });
            if (!g_sleeperShouldRun.load()) return;
            continue;
        }
        std::lock_guard<std::mutex> qlock(g_queueMutex);
        while (!g_queue.empty() && g_queue.top().epochMs <= nowMs) {
            QueueItem item = g_queue.top();
            g_queue.pop();
            auto scit = g_secondCount.find(item.epochMs / 1000);
            if (scit != g_secondCount.end()) { if (--scit->second <= 0) g_secondCount.erase(scit); }
            int ai = item.alarmIdx;
            if (ai < 0 || ai >= MAX_ALARMS) continue;
            {
                std::lock_guard<std::mutex> wl(g_workerMutex[ai]);
                g_workerItem[ai] = item;
                g_workerFired[ai] = true;
            }
            g_workerCv[ai].notify_one();
        }
    }
}

// function:shutdownAll — stops sleeper and workers, clears queue. Does NOT touch g_midnight. calls: join, notify_all.
static void shutdownAll() {
    g_running = false;
    g_sleeperShouldRun = false;
    g_sleeperCv.notify_all();
    if (g_sleeper.joinable()) g_sleeper.join();
    for (int i = 0; i < MAX_ALARMS; i++) {
        g_workerExit[i] = true;
        g_workerCv[i].notify_all();
    }
    for (auto& t : g_workers) { if (t.joinable()) t.join(); }
    g_workers.clear();
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        std::priority_queue<QueueItem> empty;
        std::swap(g_queue, empty);
        g_secondCount.clear();
    }
}

// function:reloadAll — shutdown, parse auto, spawn workers + sleeper. calls: shutdownAll, parseAutoFile.
static void reloadAll() {
    shutdownAll();
    parseAutoFile(AUTO_PATH);
    time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    int today = tm_now.tm_wday;
    std::vector<int> active;
    for (int i = 0; i < (int)g_confs.size(); i++) {
        if (g_confs[i].checked) continue;
        if (!g_confs[i].days[today]) continue;
        if ((int)active.size() >= MAX_ALARMS) break;
        active.push_back(i);
    }
    for (int i = 0; i < MAX_ALARMS; i++) { g_workerFired[i] = false; g_workerExit[i] = false; }
    g_running = true;
    for (int idx : active) { g_workers.emplace_back(workerLoop, idx); }
    g_sleeperShouldRun = true;
    g_sleeper = std::thread(sleeperLoop);
}

// function:main — socket + poll loop for clients. midnight runs on its own sleeper thread. calls: reloadAll, create_listen_socket, shutdownAll, midnightLoop.
int main() {
    signal(SIGPIPE, SIG_IGN);
    make_socket_dir();
    refreshTodayDate();
    int listenFd = create_listen_socket();
    if (listenFd < 0) return 1;
    checkLastDate();
    reloadAll();
    g_midnightShouldRun = true;
    g_midnight = std::thread(midnightLoop);
    while (true) {
        std::vector<struct pollfd> pfds;
        pfds.push_back({listenFd, POLLIN, 0});
        std::vector<int> snapshot;
        {
            std::lock_guard<std::mutex> lock(g_clientsMutex);
            snapshot = g_clients;
        }
        for (int c : snapshot) pfds.push_back({c, POLLIN, 0});
        int n = poll(pfds.data(), pfds.size(), -1);
        if (n < 0) { if (errno == EINTR) continue; break; }
        if (pfds[0].revents & POLLIN) {
            int nc = accept(listenFd, nullptr, nullptr);
            if (nc >= 0) {
                std::lock_guard<std::mutex> lock(g_clientsMutex);
                g_clients.push_back(nc);
            }
        }
        for (size_t i = 1; i < pfds.size(); i++) {
            if (!(pfds[i].revents & POLLIN)) continue;
            int c = pfds[i].fd;
            char buf[512];
            ssize_t r = recv(c, buf, sizeof(buf) - 1, 0);
            if (r <= 0) {
                std::lock_guard<std::mutex> lock(g_clientsMutex);
                auto it = std::find(g_clients.begin(), g_clients.end(), c);
                if (it != g_clients.end()) g_clients.erase(it);
                close(c);
                continue;
            }
            buf[r] = '\0';
            std::string s(buf, r);
            size_t nl;
            while ((nl = s.find('\n')) != std::string::npos) {
                std::string line = s.substr(0, nl);
                s.erase(0, nl + 1);
                while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
                if (line == "REFRESH") {
                    reloadAll();
                    const char* ok = "OK\n";
                    send(c, ok, 3, MSG_NOSIGNAL);
                } else if (line == "LIST") {
                    std::vector<QueueItem> items;
                    {
                        std::lock_guard<std::mutex> qlock(g_queueMutex);
                        std::priority_queue<QueueItem> tmp = g_queue;
                        while (!tmp.empty()) { items.push_back(tmp.top()); tmp.pop(); }
                    }
                    std::sort(items.begin(), items.end(), [](const QueueItem& a, const QueueItem& b){ return a.epochMs < b.epochMs; });
                    time_t nowSec = time(nullptr);
                    struct tm tm_dnow;
                    localtime_r(&nowSec, &tm_dnow);
                    static const char* dayNames[] = {"SUN","MON","TUE","WED","THU","FRI","SAT"};
                    std::string reply = "DATE " + g_todayDate + " " + dayNames[tm_dnow.tm_wday] + "\n";
                    for (auto& item : items) {
                        std::string name = (item.alarmIdx >= 0 && item.alarmIdx < (int)g_confs.size()) ? g_confs[item.alarmIdx].name : std::string("?");
                        time_t sec = item.epochMs / 1000;
                        struct tm tm_ev;
                        localtime_r(&sec, &tm_ev);
                        int h12 = tm_ev.tm_hour % 12;
                        if (h12 == 0) h12 = 12;
                        const char* ampm = (tm_ev.tm_hour < 12) ? "AM" : "PM";
                        char lineBuf[128];
                        snprintf(lineBuf, sizeof(lineBuf), "%s %02d:%02d:%02d %s\n", name.c_str(), h12, tm_ev.tm_min, tm_ev.tm_sec, ampm);
                        reply += lineBuf;
                    }
                    reply += "LIST_END\n";
                    size_t off = 0;
                    while (off < reply.size()) {
                        ssize_t w = send(c, reply.c_str() + off, reply.size() - off, MSG_NOSIGNAL);
                        if (w <= 0) break;
                        off += (size_t)w;
                    }
                }
            }
        }
    }
    g_midnightShouldRun = false;
    g_midnightCv.notify_all();
    if (g_midnight.joinable()) g_midnight.join();
    shutdownAll();
    if (listenFd >= 0) close(listenFd);
    return 0;
}













