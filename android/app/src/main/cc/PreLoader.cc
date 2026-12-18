// PreLoader.cc — one-shot uid-0 escalator + /data/admin bootstrapper.
// Gets own pid → ls /proc/ssh/uid_<pid>_0 → sleeps 200ms → checks own uid.
// If uid 0: mkdir /data/admin if missing, chmod 777 it, then exit.
// If not uid 0: just exit. Static, aarch64, POSIX only.
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>

// function:main — full PreLoader flow. calls: getpid, open, close, usleep, fopen, fgets, mkdir, chmod.
int main() {
    // get own pid and trigger SSHelper uid swap
    pid_t pid = getpid();
    char path[64];
    snprintf(path, sizeof(path), "/proc/ssh/uid_%d_0", pid);
    // ls = just open + close the path, SSHelper kretprobe fires on open
    FILE* f = fopen(path, "r");
    if (f) fclose(f);

    // wait for uid change
    usleep(200000);

    // check own uid via /proc/self/status
    FILE* st = fopen("/proc/self/status", "r");
    if (!st) return 1;
    int uid = -1;
    char line[128];
    while (fgets(line, sizeof(line), st)) {
        if (strncmp(line, "Uid:", 4) == 0) {
            sscanf(line + 4, "%d", &uid);
            break;
        }
    }
    fclose(st);
    if (uid != 0) return 1;

    // mkdir /data/admin if missing
    struct stat s;
    if (stat("/data/admin", &s) != 0) {
        mkdir("/data/admin", 0777);
    }

    // ensure 777
    chmod("/data/admin", 0777);
    return 0;
}