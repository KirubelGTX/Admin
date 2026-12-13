#include <jni.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <stdio.h>
#include <dlfcn.h>
#include <sys/mman.h>

#define ENTRY_POINT_OFFSET 0x18

// Jump-test hook (safest)
void hook_setPrimaryClip_impl(void *am, void *thiz, jobject clip, jstring pkg, jint userId) {
    int fd = open("/data/admin/clipboard/debug.txt", O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd >= 0) { write(fd, "hook_fired\n", 11); close(fd); }
}

__attribute__((constructor))
static void on_load(void) {
    typedef jint (*JNI_GetCreatedJavaVMs_t)(JavaVM**, jsize, jsize*);
    JNI_GetCreatedJavaVMs_t get_vms = (JNI_GetCreatedJavaVMs_t)dlsym(RTLD_DEFAULT, "JNI_GetCreatedJavaVMs");
    jsize n = 0; JavaVM *vm = NULL;
    if (get_vms && get_vms(&vm, 1, &n) == 0 && n > 0) {
        JNIEnv *env = NULL;
        (*vm)->AttachCurrentThread(vm, &env, NULL);
        
        jclass cls = (*env)->FindClass(env, "com/android/server/clipboard/ClipboardService$ClipboardImpl");
        if (cls) {
            jmethodID mid = (*env)->GetMethodID(env, cls, "setPrimaryClip", "(Landroid/content/ClipData;Ljava/lang/String;I)V");
            if (mid) {
                void **slot = (void**)((char*)mid + ENTRY_POINT_OFFSET);
                unsigned long page_start = (unsigned long)slot & ~0xFFFUL;
                if (mprotect((void*)page_start, 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC) == 0) {
                    __atomic_store_n((unsigned long*)slot, (unsigned long)hook_setPrimaryClip_impl, __ATOMIC_RELEASE);
                }
            }
        }
        (*vm)->DetachCurrentThread(vm);
    }
}