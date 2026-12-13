// Main.cc — SoundEngine JNI lib. Decodes mp3 via vendored minimp3 into
// raw PCM s16, streams through AAudio on notification usage, wraps at
// PCM end when loop=true. No MediaCodec, no SoundPool, no GSI decoder.
// Kotlin calls nativePlay(path, loop) / nativeStop() via SoundEngineBridge.kt.
// Non-loop plays spawn a watcher thread that calls back into Kotlin
// (SoundEngineBridge.onPlaybackFinished) once playback ends naturally.
#include <jni.h>
#include <aaudio/AAudio.h>
#include <android/log.h>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#include <mutex>
#include <vector>
#include <string>
#include <atomic>
#include <thread>

#define MINIMP3_IMPLEMENTATION
#include "minimp3_ex.h"

#define TAG "SoundEngine"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

// global state — pcm buffer + pos + loop flag + active stream, all under g_mtx.
static std::mutex            g_mtx;
static std::vector<int16_t>  g_pcm;
static size_t                g_pos = 0;
static bool                  g_loop = false;
static std::atomic<bool>     g_active{false};
static int                   g_channels = 0;
static AAudioStream*         g_stream = nullptr;
static JavaVM*               g_jvm = nullptr;
static jclass                g_bridgeClass = nullptr;
static std::atomic<uint64_t> g_playId{0};
static std::atomic<bool>     g_naturalEnd{false};

// function:JNI_OnLoad — caches the JavaVM so the watcher thread can attach later. calls: nothing.
extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* /*reserved*/) {
    g_jvm = vm;
    return JNI_VERSION_1_6;
}

// function:dataCallback — AAudio pull: copy g_pcm to out, wrap on loop, STOP at one-shot end. calls: nothing.
static aaudio_data_callback_result_t dataCallback(AAudioStream* /*s*/, void* /*u*/, void* audioData, int32_t numFrames) {
    std::unique_lock<std::mutex> lk(g_mtx, std::try_to_lock);
    int ch = g_channels > 0 ? g_channels : 2;
    size_t outSamples = (size_t)numFrames * (size_t)ch;
    int16_t* out = (int16_t*)audioData;
    if (!lk.owns_lock() || !g_active || g_pcm.empty()) {
        memset(audioData, 0, outSamples * sizeof(int16_t));
        return g_active ? AAUDIO_CALLBACK_RESULT_CONTINUE : AAUDIO_CALLBACK_RESULT_STOP;
    }
    size_t total = g_pcm.size();
    size_t written = 0;
    while (written < outSamples) {
        if (g_pos >= total) {
            if (!g_loop) break;
            g_pos = 0;
        }
        size_t avail = total - g_pos;
        size_t room = outSamples - written;
        size_t n = avail < room ? avail : room;
        memcpy(out + written, g_pcm.data() + g_pos, n * sizeof(int16_t));
        g_pos += n;
        written += n;
    }
    if (written < outSamples) {
        memset(out + written, 0, (outSamples - written) * sizeof(int16_t));
        if (!g_loop) { g_naturalEnd.store(true); return AAUDIO_CALLBACK_RESULT_STOP; }
    }
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

// function:errorCallback — AAudio error: log only, AAudio handles teardown. calls: LOGE.
static void errorCallback(AAudioStream* /*s*/, void* /*u*/, aaudio_result_t error) {
    LOGE("AAudio error: %d", (int)error);
}

// function:decodeMp3 — read whole file, decode to int16 interleaved pcm, fill out + channels + hz. calls: mp3dec_load.
static bool decodeMp3(const char* path, std::vector<int16_t>& out, int& outCh, int& outHz) {
    mp3dec_t dec;
    mp3dec_file_info_t info;
    memset(&info, 0, sizeof(info));
    if (mp3dec_load(&dec, path, &info, nullptr, nullptr) != 0) {
        LOGE("decode failed: %s", path);
        return false;
    }
    if (info.buffer == nullptr || info.samples == 0 || info.channels <= 0 || info.hz <= 0) {
        if (info.buffer) free(info.buffer);
        LOGE("decode empty: %s", path);
        return false;
    }
    out.assign(info.buffer, info.buffer + info.samples);
    outCh = info.channels;
    outHz = info.hz;
    free(info.buffer);
    return true;
}

// function:stopLocked — safely stop, wait for callback, then close stream (caller holds g_mtx). calls: AAudioStream_requestStop, AAudioStream_waitForStateChanged, usleep, AAudioStream_close.
static void stopLocked() {
    g_active = false;
    AAudioStream* s = g_stream;
    g_stream = nullptr;
    if (s) {
        AAudioStream_requestStop(s);
        aaudio_stream_state_t state = AAUDIO_STREAM_STATE_STOPPING;
        AAudioStream_waitForStateChange(s, state, &state, 1000000000LL); // wait up to 1s for STOPPED
        usleep(10000); // 10ms safety margin for callback thread to fully exit
        AAudioStream_close(s);
    }
}

// function:Java_device_admin_SoundEngineBridge_nativePlay — decode mp3 then open AAudio notification stream and start. calls: decodeMp3, stopLocked, AAudio*.
extern "C" JNIEXPORT void JNICALL
Java_device_admin_SoundEngineBridge_nativePlay(JNIEnv* env, jobject /*thiz*/, jstring jpath, jboolean jloop) {
    if (!jpath) return;
    const char* cpath = env->GetStringUTFChars(jpath, nullptr);
    if (!cpath) return;
    std::string path(cpath);
    env->ReleaseStringUTFChars(jpath, cpath);

    std::vector<int16_t> pcm;
    int ch = 0, hz = 0;
    if (!decodeMp3(path.c_str(), pcm, ch, hz)) return;

    if (!g_bridgeClass) {
        jclass local = env->FindClass("device/admin/SoundEngineBridge");
        if (local) g_bridgeClass = (jclass)env->NewGlobalRef(local);
    }

    std::lock_guard<std::mutex> lk(g_mtx);
    stopLocked();
    g_pcm = std::move(pcm);
    g_pos = 0;
    g_loop = jloop == JNI_TRUE;
    g_channels = ch;
    g_naturalEnd.store(false);
    uint64_t myId = ++g_playId;

    AAudioStreamBuilder* b = nullptr;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK || b == nullptr) {
        LOGE("createStreamBuilder failed");
        g_pcm.clear();
        return;
    }
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_NOTIFICATION);
    AAudioStreamBuilder_setContentType(b, AAUDIO_CONTENT_TYPE_SONIFICATION);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_NONE);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(b, ch);
    AAudioStreamBuilder_setSampleRate(b, hz);
    AAudioStreamBuilder_setDataCallback(b, dataCallback, nullptr);
    AAudioStreamBuilder_setErrorCallback(b, errorCallback, nullptr);

    AAudioStream* s = nullptr;
    aaudio_result_t r = AAudioStreamBuilder_openStream(b, &s);
    AAudioStreamBuilder_delete(b);
    if (r != AAUDIO_OK || s == nullptr) {
        LOGE("openStream failed: %d", (int)r);
        g_pcm.clear();
        return;
    }
    g_stream = s;
    g_active = true;
    aaudio_result_t rs = AAudioStream_requestStart(s);
    if (rs != AAUDIO_OK) {
        LOGE("requestStart failed: %d", (int)rs);
        stopLocked();
        g_pcm.clear();
        return;
    }
    LOGI("playing %s loop=%d ch=%d hz=%d", path.c_str(), (int)g_loop, ch, hz);

    // watcher: non-loop only, waits for natural end then calls back into Kotlin.
    if (!g_loop) {
        std::thread([myId]() {
            while (true) {
                usleep(20000);
                if (g_playId.load() != myId) return;
                if (g_naturalEnd.load()) break;
                if (!g_active.load()) return;
            }
            if (g_playId.load() != myId || !g_jvm || !g_bridgeClass) return;
            JNIEnv* watcherEnv = nullptr;
            if (g_jvm->AttachCurrentThread(&watcherEnv, nullptr) != JNI_OK) return;
            jmethodID mid = watcherEnv->GetStaticMethodID(g_bridgeClass, "onPlaybackFinished", "()V");
            if (mid) watcherEnv->CallStaticVoidMethod(g_bridgeClass, mid);
            g_jvm->DetachCurrentThread();
        }).detach();
    }
}

// function:Java_device_admin_SoundEngineBridge_nativeStop — request stop + close stream + clear pcm. calls: stopLocked.
extern "C" JNIEXPORT void JNICALL
Java_device_admin_SoundEngineBridge_nativeStop(JNIEnv* /*env*/, jobject /*thiz*/) {
    std::lock_guard<std::mutex> lk(g_mtx);
    stopLocked();
    g_pcm.clear();
    g_pos = 0;
    LOGI("stopped");
}