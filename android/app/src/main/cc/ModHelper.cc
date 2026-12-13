// ModHelper.cc — one-shot helper that whitelists its own pid via /proc/selset
// then loads or unloads any kernel module by path/name via raw syscalls.
// argv: "load <path>" or "unload <name>". No shell, no fork — pid stays same
// between the selset write and the finit_module/delete_module call.
// selset write failure = exit 1. EEXIST on load = 0, ENOENT on unload = 0.
// Everything else non-zero = exit 1. Plain POSIX + syscalls only.
// always writes "sys clear" to /proc/selset right before exiting.
// called from usbc.c or almighty after the module file is staged.
// calls: getpid, open, write, close, open, finit_module, delete_module.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <unistd.h>
#include <fcntl.h>
#include <sys/syscall.h>

#define SELSET_PATH  "/proc/selset"

// function:writeSelfToSelset — writes "sys <pid>" to /proc/selset, no retry. calls: getpid, open, write, close.
static int writeSelfToSelset() {
    int fd = open(SELSET_PATH, O_WRONLY);
    if (fd < 0) return -1;
    char buf[64];
    int n = snprintf(buf, sizeof(buf), "sys %d\n", (int)getpid());
    ssize_t w = write(fd, buf, n);
    close(fd);
    if (w != n) return -1;
    return 0;
}

// function:doLoad — opens the given path, finit_module it, EEXIST counts as success. calls: open, syscall(finit_module), close.
static int doLoad(const char* path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    long rc = syscall(SYS_finit_module, fd, "", 0);
    int e = errno;
    close(fd);
    if (rc == 0) return 0;
    if (e == EEXIST) return 0;
    return -1;
}

// function:doUnload — delete_module the given name, ENOENT counts as success. calls: syscall(delete_module).
static int doUnload(const char* name) {
    long rc = syscall(SYS_delete_module, name, O_NONBLOCK);
    if (rc == 0) return 0;
    if (errno == ENOENT) return 0;
    return -1;
}

// function:clearSysAndExit — writes "sys clear" to /proc/selset then exits with the given code. calls: open, write, close, exit.
static void clearSysAndExit(int code) {
    int fd = open(SELSET_PATH, O_WRONLY);
    if (fd >= 0) {
        const char* cmd = "sys clear\n";
        write(fd, cmd, strlen(cmd));
        close(fd);
    }
    exit(code);
}

// function:main — parses argv[1] + argv[2], whitelists self, then load <path> or unload <name>. always clears sys list before exiting. calls: writeSelfToSelset, doLoad, doUnload, clearSysAndExit.
int main(int argc, char** argv) {
    if (argc < 3) clearSysAndExit(1);
    if (writeSelfToSelset() != 0) clearSysAndExit(1);
    if (strcmp(argv[1], "load") == 0)   clearSysAndExit(doLoad(argv[2])   == 0 ? 0 : 1);
    if (strcmp(argv[1], "unload") == 0) clearSysAndExit(doUnload(argv[2]) == 0 ? 0 : 1);
    clearSysAndExit(1);
}