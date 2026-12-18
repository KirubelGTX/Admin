// Launcher.cc — one-shot supervisor for UIMD. launches UIMD with stdout
// and stderr redirected into a boot log, polls the log for "SS" (success)
// or "FF" (fail). on SS, exits leaving UIMD running independently. on FF
// or 10s timeout, kills UIMD and retries. loops forever until SS. pure C++.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/stat.h>

#define UIMD_BIN     "/data/admin/daemons/UIMD"
#define UIMD_LOG     "/data/admin/uimd_boot.log"

// function:read_log_has — returns 1 if the log file contains the given token, 0 otherwise.
// calls: fopen, fread, strstr, fclose.
static int read_log_has(const char* token) {
    FILE* f = fopen(UIMD_LOG, "r");
    if (!f) return 0;
    char buf[4096];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    return strstr(buf, token) != NULL;
}

// function:launch_uimd — force-kills any running UIMD with SIGKILL, removes
// its stale socket and log, then spawns a fresh UIMD with stdout+stderr
// redirected to UIMD_LOG. calls: system.
static void launch_uimd() {
    system("pkill -9 -f /data/admin/daemons/UIMD 2>/dev/null");
    usleep(500 * 1000);
    system("rm -f /data/admin/UIMD/command");
    system("rm -f " UIMD_LOG);
    system(UIMD_BIN " > " UIMD_LOG " 2>&1 &");
}

// function:main — loops forever: launch UIMD, poll log every 500ms up to 10s
// for SS\n or FF\n. SS → exit(0), leaving UIMD running. FF or timeout →
// pkill UIMD and retry. calls: launch_uimd, read_log_has.
int main() {
    signal(SIGPIPE, SIG_IGN);
    while (1) {
        launch_uimd();
        int verdict = 0; // 0=timeout, 1=SS, 2=FF
        for (int i = 0; i < 20; i++) {
            usleep(500 * 1000);
            if (read_log_has("SS\n")) { verdict = 1; break; }
            if (read_log_has("FF\n")) { verdict = 2; break; }
        }
        if (verdict == 1) {
            return 0;
        }
        system("pkill -9 -f /data/admin/daemons/UIMD 2>/dev/null");
        usleep(500 * 1000);
    }
}