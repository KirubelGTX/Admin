// PreLauncher.cc — JNI .so loaded by AdminApplication to fork+exec PreLoader
// and block until it exits via waitpid. Java side calls nativeLaunch(path)
// which blocks until PreLoader dies, then returns.
// aarch64, POSIX only.
#include <jni.h>
#include <unistd.h>
#include <sys/wait.h>

// function:Java_device_admin_AdminApplication_nativeLaunch — forks, child execv's
// PreLoader at given path, parent waitpid's blocking, then returns.
// calls: fork, execv, waitpid.
extern "C" JNIEXPORT void JNICALL
Java_device_admin_AdminApplication_nativeLaunch(JNIEnv* env, jobject /* this */, jstring preloaderPath) {
    const char* path = env->GetStringUTFChars(preloaderPath, nullptr);

    pid_t child = fork();
    if (child == 0) {
        // child: exec PreLoader
        char* args[] = { const_cast<char*>(path), nullptr };
        execv(path, args);
        _exit(1);
    }

    if (child > 0) {
        // parent: block until PreLoader dies
        int status;
        waitpid(child, &status, 0);
    }

    env->ReleaseStringUTFChars(preloaderPath, path);
}