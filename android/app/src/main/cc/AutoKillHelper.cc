// AutoKillHelper.cc — one ticker thread manages N per-package countdown
// counters (start/pause/resume/cancel via JNI). At 0, asks Kotlin to kill
// the pkg (am force-stop + killall -9), then calls back onKilled() in Kotlin.

#include <jni.h>
#include <unistd.h>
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

// function:callKillPkg — attaches to JVM, calls Kotlin's killPkg(pkg) (runs "am force-stop" then "killall -9"). calls: AttachCurrentThread, FindClass, CallStaticVoidMethod.
static void callKillPkg(const std::string& pkg) {
    JNIEnv* env = nullptr;
    if (!g_jvm || g_jvm->AttachCurrentThread(&env, nullptr) != 0) return;
    jclass cls = env->FindClass("device/admin/AutoKillHelperBridge");
    if (cls) {
        jmethodID m = env->GetStaticMethodID(cls, "killPkg", "(Ljava/lang/String;)V");
        if (m) {
            jstring jpkg = env->NewStringUTF(pkg.c_str());
            env->CallStaticVoidMethod(cls, m, jpkg);
            env->DeleteLocalRef(jpkg);
        }
        env->DeleteLocalRef(cls);
    }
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

// function:tickerLoop — forever: sleep 1s, decrement every unpaused counter, at 0 kills pkg + notifies. calls: callKillPkg, callOnKilled.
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

                if (c.secondsLeft <= 0) {
                    toKill.push_back(it->first);
                    it = g_counters.erase(it);
                    continue;
                }
                ++it;
            }
        }
        for (const std::string& pkg : toKill) {
            callKillPkg(pkg);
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

// function:nativeStart — adds/replaces a counter for pkg at `seconds`, unconditionally. calls: ensureTicker.
JNIEXPORT void JNICALL Java_device_admin_AutoKillHelperBridge_nativeStart(JNIEnv* env, jobject, jstring jpkg, jint seconds) {
    const char* pkg = env->GetStringUTFChars(jpkg, nullptr);
    {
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

// function:nativeGetRemaining — returns pkg's secondsLeft, or -1 if no live counter. calls: nothing.
JNIEXPORT jint JNICALL Java_device_admin_AutoKillHelperBridge_nativeGetRemaining(JNIEnv* env, jobject, jstring jpkg) {
    const char* pkg = env->GetStringUTFChars(jpkg, nullptr);
    jint result = -1;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_counters.find(pkg);
        if (it != g_counters.end()) result = it->second.secondsLeft;
    }
    env->ReleaseStringUTFChars(jpkg, pkg);
    return result;
}

} // extern "C"