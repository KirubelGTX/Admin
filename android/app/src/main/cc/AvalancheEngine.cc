// AvalancheEngine.cc — XXH3 64-bit file integrity engine for admin Android side.
// Computes XXH3 64-bit hash of file bytes for transfer verification via JNI.
// Called from AvalancheEngine.kt. No Flutter, pure C++ + JNI only. 🧠

#include <jni.h>
#include <string>
#include <sstream>
#include <iomanip>
#define XXH_STATIC_LINKING_ONLY
#define XXH_IMPLEMENTATION
#include "xxhash.h"

// function:Java_device_admin_AvalancheEngine_xxh3Hex — JNI entry point called from AvalancheEngine.kt.
// computes XXH3 64-bit hash of given byte array, returns lowercase 16-char hex string.
extern "C" JNIEXPORT jstring JNICALL
Java_device_admin_AvalancheEngine_xxh3Hex(JNIEnv* env, jobject, jbyteArray data) {
    jsize len = env->GetArrayLength(data);
    jbyte* buf = env->GetByteArrayElements(data, nullptr);
    XXH64_hash_t result = XXH3_64bits(buf, (size_t)len);
    env->ReleaseByteArrayElements(data, buf, JNI_ABORT);
    std::ostringstream oss;
    oss << std::hex << std::setw(16) << std::setfill('0') << result;
    std::string hex = oss.str();
    return env->NewStringUTF(hex.c_str());
}