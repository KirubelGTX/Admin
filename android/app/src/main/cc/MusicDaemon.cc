// MusicDaemon.cc
// New flow:
// 1. create /data/admin/MusicD/command and listen on it
// 2. connect to TouchServer command socket
// 3. send block 1 music 0 0 1088 2460 to TouchServer, wait 100ms
// 4. send hyjack 1 power /data/admin/MusicD/command to TouchServer
// 5. save brightness, black out screen
// 6. wait for "power\n" on own command socket
// 7. send block 0 music, wait 100ms, clean exit + restore brightness

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>

#define MUSICD_SOCKET_DIR  "/data/admin/MusicD"
#define MUSICD_SOCKET_PATH "/data/admin/MusicD/command"
#define TOUCHSERVER_PATH   "/data/admin/TouchServer/command"
#define BRIGHTNESS_PATH    "/sys/class/leds/lcd-backlight/brightness"

// make_socket_dir — creates /data/admin/MusicD if missing, chmods 0777. calls: mkdir, chmod.
static void make_socket_dir() {
    mkdir("/data/admin", 0777);
    mkdir(MUSICD_SOCKET_DIR, 0777);
}

// create_listen_socket — creates, binds, listens on unix socket at MUSICD_SOCKET_PATH. calls: socket, unlink, bind, listen, chmod.
static int create_listen_socket() {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) { perror("[MusicDaemon] socket"); return -1; }
    unlink(MUSICD_SOCKET_PATH);
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, MUSICD_SOCKET_PATH, sizeof(addr.sun_path) - 1);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) { perror("[MusicDaemon] bind"); close(fd); return -1; }
    chmod(MUSICD_SOCKET_PATH, 0666);
    listen(fd, 4);
    return fd;
}

// connect_to_touchserver — connects to TouchServer's command socket as a client. calls: socket, connect.
static int connect_to_touchserver() {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) { perror("[MusicDaemon] ts socket"); return -1; }
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, TOUCHSERVER_PATH, sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("[MusicDaemon] connect to TouchServer");
        close(fd);
        return -1;
    }
    return fd;
}

// read_brightness — reads current brightness value from sysfs. calls: fopen, fscanf.
static int read_brightness() {
    FILE* f = fopen(BRIGHTNESS_PATH, "r");
    if (!f) { perror("[MusicDaemon] read brightness"); return 100; }
    int value = 0;
    fscanf(f, "%d", &value);
    fclose(f);
    return value;
}

// write_brightness — writes a brightness value to sysfs. calls: fopen, fprintf.
static void write_brightness(int value) {
    FILE* f = fopen(BRIGHTNESS_PATH, "w");
    if (!f) { perror("[MusicDaemon] write brightness"); return; }
    fprintf(f, "%d", value);
    fclose(f);
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    // step 1: create own command socket
    make_socket_dir();
    int listen_fd = create_listen_socket();
    if (listen_fd < 0) return 1;
    printf("[MusicDaemon] listening on %s\n", MUSICD_SOCKET_PATH);

    // step 2: connect to TouchServer
    int ts_fd = connect_to_touchserver();
    if (ts_fd < 0) { close(listen_fd); return 1; }
    printf("[MusicDaemon] connected to TouchServer\n");

    // step 3: send block entire screen to TouchServer, wait 100ms
    const char *block_cmd = "block 1 music 0 0 1088 2460\n";
    write(ts_fd, block_cmd, strlen(block_cmd));
    printf("[MusicDaemon] block sent to TouchServer\n");
    usleep(100000);

    // step 4: send hyjack command to TouchServer
    const char *hyjack_cmd = "hyjack 1 power /data/admin/MusicD/command\n";
    write(ts_fd, hyjack_cmd, strlen(hyjack_cmd));
    printf("[MusicDaemon] hyjack sent to TouchServer\n");

    // step 5: save brightness then black out screen
    int saved_brightness = read_brightness();
    printf("[MusicDaemon] saved brightness = %d\n", saved_brightness);
    write_brightness(0);
    printf("[MusicDaemon] screen blacked out\n");

    // step 6: wait for TouchServer to connect back on our command socket
    int client_fd = accept(listen_fd, NULL, NULL);
    if (client_fd < 0) { perror("[MusicDaemon] accept"); write_brightness(saved_brightness); close(ts_fd); close(listen_fd); return 1; }
    printf("[MusicDaemon] TouchServer connected, waiting for power signal\n");

    // step 7: read from own command socket until "power" arrives
    char buf[64];
    int pos = 0;
    bool done = false;
    while (!done) {
        char c;
        int n = read(client_fd, &c, 1);
        if (n <= 0) break;
        if (c == '\n' || pos >= (int)sizeof(buf) - 1) {
            buf[pos] = 0;
            if (strcmp(buf, "power") == 0) {
                printf("[MusicDaemon] power received, exiting\n");
                done = true;
            }
            pos = 0;
        } else {
            buf[pos++] = c;
        }
    }

    // step 8: send block release to TouchServer, wait 100ms
    const char *unblock_cmd = "block 0 music\n";
    write(ts_fd, unblock_cmd, strlen(unblock_cmd));
    printf("[MusicDaemon] block released\n");
    usleep(100000);

    // step 9: restore brightness + clean exit
    write_brightness(saved_brightness);
    printf("[MusicDaemon] brightness restored to %d\n", saved_brightness);
    close(client_fd);
    close(ts_fd);
    close(listen_fd);
    unlink(MUSICD_SOCKET_PATH);
    printf("[MusicDaemon] done, dying now\n");
    return 0;
}
