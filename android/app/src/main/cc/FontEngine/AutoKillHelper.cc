// AutoKillHelper.cc — replaces autokilld daemon. One ticker thread manages
// N per-package countdown counters (start/pause/resume/cancel via JNI).
// At 5s-elapsed checks the pkg is still running, at 0 re-checks hold.list
// and SIGKILLs every matching pid, then calls back onKilled() in Kotlin.

#include <jni.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <csignal>
#include <unistd.h>
#include <dirent.h>
#include <fcntl.h>
#include <thread>
#include <mutex>
#include <map>
#include <string>
#include <vector>

// g_jvm — saved JavaVM so the ticker thread can attach and call back into Kotlin.
static JavaVM* g_jvm = nullptr;

// Counter — one package's countdown state, guarded by g_mutex.
struct Counter {
    int secondsLeft;
    int totalSeconds;
    bool paused;
};

// g_mutex — guards g_counters against JNI calls + ticker thread racing.
static std::mutex g_mutex;
// g_counters — pkg -> Counter, the live countdown table.
static std::map<std::string, Counter> g_counters;
// g_tickerStarted — true once the ticker thread has been launched.
static bool g_tickerStarted = false;

// function:findMatchingPids — scans /proc, returns pids whose cmdline starts with pkg. calls: opendir, readdir, open, read, close, closedir.
static std::vector<int> findMatchingPids(const char* pkg) {
    std::vector<int> pids;
    DIR* d = opendir("/proc");
    if (!d) return pids;
    struct dirent* ent;
    size_t pkgLen = strlen(pkg);
    while ((ent = readdir(d)) != nullptr) {
        if (ent->d_name[0] < '0' || ent->d_name[0] > '9') continue;
        char path[64];
        snprintf(path, sizeof(path), "/proc/%s/cmdline", ent->d_name);
        int fd = open(path, O_RDONLY);
        if (fd < 0) continue;
        char buf[256];
        ssize_t n = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (n <= 0) continue;
        buf[n] = '\0';
        if (strncmp(buf, pkg, pkgLen) == 0) {
            int pid = atoi(ent->d_name);
            if (pid > 0) pids.push_back(pid);
        }
    }
    closedir(d);
    return pids;
}

// function:writeHoldList — writes lines to hold.list.tmp then renames over hold.list. calls: fopen, fputs, fclose, rename, chmod.
static void writeHoldList(const std::vector<std::string>& lines) {
    const char* tmp = "/data/admin/autokill/hold.list.tmp";
    FILE* f = fopen(tmp, "w");
    if (!f) return;
    for (const std::string& l : lines) {
        fputs(l.c_str(), f);
        fputc('\n', f);
    }
    fclose(f);
    rename(tmp, "/data/admin/autokill/hold.list");
    chmod("/data/admin/autokill/hold.list", 0777);
}

// function:checkHoldList — reads hold.list, prunes dead lines of pkg, returns true if a held pid is alive. calls: fopen, fgets, fclose, findMatchingPids, writeHoldList.
static bool checkHoldList(const char* pkg) {
    FILE* f = fopen("/data/admin/autokill/hold.list", "r");
    if (!f) return false;
    std::vector<std::string> lines;
    char buf[512];
    while (fgets(buf, sizeof(buf), f)) {
        size_t n = strlen(buf);
        while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
        lines.push_back(std::string(buf));
    }
    fclose(f);
    size_t pkgLen = strlen(pkg);
    std::vector<int> alive = findMatchingPids(pkg);
    if (alive.empty()) return false;
    std::vector<std::string> kept;
    std::vector<int> keptPids;
    bool anyAlive = false;
    for (const std::string& l : lines) {
        if (strncmp(l.c_str(), pkg, pkgLen) != 0) { kept.push_back(l); continue; }
        const char* sp = strchr(l.c_str(), ' ');
        int pid = sp ? atoi(sp + 1) : 0;
        bool isAlive = false;
        for (int a : alive) if (a == pid) isAlive = true;
        bool isSeen = false;
        for (int k : keptPids) if (k == pid) isSeen = true;
        if (isAlive && !isSeen) { kept.push_back(l); keptPids.push_back(pid); anyAlive = true; }
    }
    if (kept.size() != lines.size()) writeHoldList(kept);
    return anyAlive;
}

// function:callOnKilled — attaches ticker thread to JVM, calls AutoKillHelperBridge.onKilled(pkg). calls: AttachCurrentThread, FindClass, CallStaticVoidMethod.
static void callOnKilled(const std::string& pkg) {
    JNIEnv* env = nullptr;
    if (g_jvm->AttachCurrentThread(&env, nullptr) != 0) return;
    jclass cls = env->FindClass("device/admin/AutoKillHelperBridge");
    if (cls) {
        jmethodID m = env->GetStaticMethodID(cls, "onKilled", "(Ljava/lang/String;)V");
        if (m) {
            jstring jpkg = env->NewStringUTF(pkg.c_str());
            env->CallStaticVoidMethod(cls, m, jpkg);
            env->DeleteLocalRef(jpkg);
        }
        env->DeleteLocalRef(cls);
    }
}

// function:tickerLoop — forever: sleep 1s, decrement every unpaused counter, fire 5s-check and 0s-kill. calls: findMatchingPids, checkHoldList, kill, callOnKilled.
static void tickerLoop() {
    while (true) {
        sleep(1);
        std::vector<std::string> toKill;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            for (auto it = g_counters.begin(); it != g_counters.end();) {
                Counter& c = it->second;
                if (c.paused) { ++it; continue; }
                c.secondsLeft--;

                if (c.secondsLeft == c.totalSeconds - 5) {
                    if (findMatchingPids(it->first.c_str()).empty()) {
                        it = g_counters.erase(it);
                        continue;
                    }
                }

                if (c.secondsLeft <= 0) {
                    toKill.push_back(it->first);
                    it = g_counters.erase(it);
                    continue;
                }
                ++it;
            }
        }
        for (const std::string& pkg : toKill) {
            if (checkHoldList(pkg.c_str())) continue;
            std::vector<int> pids = findMatchingPids(pkg.c_str());
            if (pids.empty()) continue;
            for (int pid : pids) kill(pid, SIGKILL);
            callOnKilled(pkg);
        }
    }
}

// function:ensureTicker — launches tickerLoop once, detached. calls: std::thread.
static void ensureTicker() {
    if (g_tickerStarted) return;
    g_tickerStarted = true;
    std::thread(tickerLoop).detach();
}

extern "C" {

// function:JNI_OnLoad — saves the JavaVM pointer for later AttachCurrentThread calls. calls: nothing.
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    g_jvm = vm;
    return JNI_VERSION_1_6;
}

// function:nativeStart — adds/replaces a counter for pkg at `seconds`, skips if hold.list covers it. calls: checkHoldList, ensureTicker.
JNIEXPORT void JNICALL Java_device_admin_AutoKillHelperBridge_nativeStart(JNIEnv* env, jobject, jstring jpkg, jint seconds) {
    const char* pkg = env->GetStringUTFChars(jpkg, nullptr);
    if (!checkHoldList(pkg)) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_counters[std::string(pkg)] = Counter{ (int)seconds, (int)seconds, false };
    }
    env->ReleaseStringUTFChars(jpkg, pkg);
    ensureTicker();
}

// function:nativePause — flips paused=true for pkg's counter if it exists. calls: nothing.
JNIEXPORT void JNICALL Java_device_admin_AutoKillHelperBridge_nativePause(JNIEnv* env, jobject, jstring jpkg) {
    const char* pkg = env->GetStringUTFChars(jpkg, nullptr);
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_counters.find(pkg);
    if (it != g_counters.end()) it->second.paused = true;
    env->ReleaseStringUTFChars(jpkg, pkg);
}

// function:nativeResume — flips paused=false for pkg's counter if it exists. calls: nothing.
JNIEXPORT void JNICALL Java_device_admin_AutoKillHelperBridge_nativeResume(JNIEnv* env, jobject, jstring jpkg) {
    const char* pkg = env->GetStringUTFChars(jpkg, nullptr);
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_counters.find(pkg);
    if (it != g_counters.end()) it->second.paused = false;
    env->ReleaseStringUTFChars(jpkg, pkg);
}

// function:nativeCancel — removes pkg's counter entirely, no kill fired. calls: nothing.
JNIEXPORT void JNICALL Java_device_admin_AutoKillHelperBridge_nativeCancel(JNIEnv* env, jobject, jstring jpkg) {
    const char* pkg = env->GetStringUTFChars(jpkg, nullptr);
    std::lock_guard<std::mutex> lock(g_mutex);
    g_counters.erase(std::string(pkg));
    env->ReleaseStringUTFChars(jpkg, pkg);
}

} // extern "C"
