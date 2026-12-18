/*
 * TouchServer.cc — transparent input proxy for touch + 3 hardware keys
 * Grabs /dev/input/event4 (touch) and /dev/input/event2 (vol+/vol-/power)
 * Forwards ALL events unmodified to uinput virtual devices
 * Logs touch/vol+/vol-/power events to Unix socket /data/admin/TouchServer/command
 * Clients connect to read the log stream
 * Detects back-hold gesture: swipe from left/right edge to middle, hold 2s
 * hyjackall mode: route ALL input to one external socket, block android forwarding
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>
#include <signal.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <thread>
#include <chrono>
#include <atomic>
#include <linux/input.h>
#include <linux/uinput.h>
#include <string>
#include <vector>
#include <map>

#define TOUCH_DEVICE    "/dev/input/event4"
#define KEYS_DEVICE     "/dev/input/event2"
#define UINPUT_DEV      "/dev/uinput"
#define SOCKET_DIR      "/data/admin/TouchServer"
#define SOCKET_PATH     "/data/admin/TouchServer/command"

// global fds
int touch_fd    = -1;
int keys_fd     = -1;
int uinput_touch= -1;
int uinput_keys = -1;
int server_fd   = -1;

// connected log clients — linked list, each node owned by its command_reader_thread
struct ClientNode {
    int fd;
    struct ClientNode *next;
};
static ClientNode *g_clientsHead = NULL;
static int g_clientCount = 0;
pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;
#define MAX_CLIENTS 64

// hyjack — one active rule: a socket fd waiting to hear a hyjacked key, counting down
struct HyjackRule {
    int fd;
    int remaining;
};
std::map<std::string, std::vector<HyjackRule>> hyjack_rules;
pthread_mutex_t hyjack_mutex = PTHREAD_MUTEX_INITIALIZER;

// block — one active screen zone block: name + rectangle coords
struct BlockZone {
    std::string name;
    int x1, y1, x2, y2;
};
std::vector<BlockZone> block_zones;
pthread_mutex_t block_mutex = PTHREAD_MUTEX_INITIALIZER;

// hyjackall — one external socket that receives EVERY input event, blocking android forwarding
static int g_hyjackall_fd = -1;
static bool g_hyjackall_active = false;
pthread_mutex_t hyjackall_mutex = PTHREAD_MUTEX_INITIALIZER;

// mode — 0=normal, 1=hyjack active, 2=hyjackall active
static std::atomic<int> g_mode{0};

// g_screenLocked — true while SCREEN_LOCKED is active, blocks new hyjacks + backhold gesture. 🔒
static std::atomic<bool> g_screenLocked{false};

// back-hold gesture — edge start (0-80 / 1000-1088), cross x=540, hold 500ms
static int  g_gesture_slot   = -1;
static bool g_started_edge   = false; // finger started in an edge zone
static bool g_reached_middle = false; // x=540 crossed, 500ms timer running
static bool g_hold_fired     = false; // backholdfired fired, waiting for real finger up
static int  g_edge_side_x    = 40;    // which edge x to snap back to: 40=left, 1040=right
static bool g_ghost_mode     = false; // true after fire, blocks ALL forwarding to android until finger lifts + touches down again
static bool g_input_ready    = false; // true once both input devices are grabbed, gates command replies before that
static struct timespec g_middle_time;
static std::atomic<uint32_t> g_gesture_session{0};

// g_volup_down — live held state of vol+ key. 🔘
static std::atomic<bool> g_volup_down{false};

// g_volcombo_session — bumped on any vol+ press/release, cancels stale 4s timers. 🕒
static std::atomic<uint32_t> g_volcombo_session{0};

// g_emul_finger_down — true while a fake TD is active on uinput_touch, guards against double TD. 🎯
static bool g_emul_finger_down = false;

// broadcast — send log line to all connected clients, never closes fds (owner thread closes)
void broadcast(const char *msg) {
    pthread_mutex_lock(&clients_mutex);
    for (ClientNode *n = g_clientsHead; n; n = n->next) {
        write(n->fd, msg, strlen(msg));
    }
    pthread_mutex_unlock(&clients_mutex);
}

// connectToPath — opens a client connection to a unix socket path, used for hyjack targets. calls: socket, connect.
int connectToPath(const char *path) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

// sendHyjackReply — writes a plain text reply back to the client that sent the hyjack command. calls: write.
void sendHyjackReply(int fd, const char *msg) {
    write(fd, msg, strlen(msg));
}

// sendHyjackAll — writes one line to the hyjackall socket; on write failure turns hyjackall off. calls: write, close.
void sendHyjackAll(const std::string &msg) {
    pthread_mutex_lock(&hyjackall_mutex);
    if (!g_hyjackall_active || g_hyjackall_fd < 0) {
        pthread_mutex_unlock(&hyjackall_mutex);
        return;
    }
    std::string line = msg + "\n";
    ssize_t n = write(g_hyjackall_fd, line.c_str(), line.size());
    if (n <= 0) {
        close(g_hyjackall_fd);
        g_hyjackall_fd = -1;
        g_hyjackall_active = false;
        g_mode.store(0);
    }
    pthread_mutex_unlock(&hyjackall_mutex);
}

// parseHyjack — splits "hyjack COUNT key1,key2,... path" into count, key list, and path. returns false on bad format.
bool parseHyjack(const char *line, int &count, std::vector<std::string> &keys, std::string &path) {
    char cmd[16], keylist[128], sockpath[256];
    if (sscanf(line, "%15s %d %127s %255s", cmd, &count, keylist, sockpath) != 4) return false;
    if (strcmp(cmd, "hyjack") != 0) return false;
    if (count <= 0) return false;
    path = sockpath;
    keys.clear();
    char *tok = strtok(keylist, ",");
    while (tok) {
        std::string k = tok;
        if (k == "vol+" || k == "vol-" || k == "power") keys.push_back(k);
        tok = strtok(NULL, ",");
    }
    return !keys.empty();
}

// handleHyjackCommand — parses a hyjack line from a client, connects to the target path,
// registers a rule per named key, and replies ok/error on the original client fd. calls:
// parseHyjack, connectToPath.
void handleHyjackCommand(int clientFd, const char *line) {
    if (g_hyjackall_active) {
        sendHyjackReply(clientFd, "hyjack:error\n");
        return;
    }
    if (g_screenLocked.load()) {
        sendHyjackReply(clientFd, "hyjack:error\n");
        return;
    }
    int count;
    std::vector<std::string> keys;
    std::string path;
    if (!parseHyjack(line, count, keys, path)) {
        sendHyjackReply(clientFd, "hyjack:error\n");
        return;
    }
    int targetFd = connectToPath(path.c_str());
    if (targetFd < 0) {
        sendHyjackReply(clientFd, "hyjack:error\n");
        return;
    }
    pthread_mutex_lock(&hyjack_mutex);
    for (size_t i = 0; i < keys.size(); i++) {
        HyjackRule rule;
        rule.fd = targetFd;
        rule.remaining = count;
        hyjack_rules[keys[i]].push_back(rule);
    }
    pthread_mutex_unlock(&hyjack_mutex);
    g_mode.store(1);
    sendHyjackReply(clientFd, "hyjack:ok\n");
}

// parseHyjackAll — splits "hyjackall 0/1 [path]" into switch + optional path. returns false on bad format.
bool parseHyjackAll(const char *line, int &sw, std::string &path) {
    char cmd[16], sockpath[256];
    int n = sscanf(line, "%15s %d %255s", cmd, &sw, sockpath);
    if (n < 2) return false;
    if (strcmp(cmd, "hyjackall") != 0) return false;
    if (sw != 0 && sw != 1) return false;
    if (sw == 1 && n != 3) return false;
    if (sw == 1) path = sockpath;
    return true;
}

// g_hyjackall_watchdog_token — bumped to cancel any in-flight GlassOpt watchdog. 🕒
static std::atomic<int> g_hyjackall_watchdog_token{0};

// function:hyjackall_do_release — closes the hyjackall fd and resets all gesture
// state so touches go back to android. safe to call from any thread.
// calls: close, g_mode.store.
static void hyjackall_do_release() {
    pthread_mutex_lock(&hyjackall_mutex);
    if (g_hyjackall_fd >= 0) {
        close(g_hyjackall_fd);
        g_hyjackall_fd = -1;
    }
    g_hyjackall_active = false;
    pthread_mutex_unlock(&hyjackall_mutex);
    g_mode.store(0);
    g_gesture_slot   = -1;
    g_started_edge   = false;
    g_reached_middle = false;
    g_hold_fired     = false;
    g_ghost_mode     = false;
}

// function:hyjackall_arm_glassopt_watchdog — starts a 30s timer that forces
// release if hyjackall 0 never arrives. a later hyjackall 0 bumps the token
// and cancels this silently. calls: hyjackall_do_release, broadcast.
static void hyjackall_arm_glassopt_watchdog() {
    int myToken = ++g_hyjackall_watchdog_token;
    std::thread([myToken]() {
        std::this_thread::sleep_for(std::chrono::seconds(30));
        if (g_hyjackall_watchdog_token.load() != myToken) return; // cancelled by hyjackall 0
        if (!g_hyjackall_active) return;
        broadcast("watchdog: GlassOpt 30s expired — force releasing\n");
        hyjackall_do_release();
    }).detach();
}

// handleHyjackAllCommand — parses hyjackall line, connects/disconnects external socket, replies ok/error. rejects if hyjack rules or another hyjackall are active. calls: parseHyjackAll, connectToPath, sendHyjackReply.
void handleHyjackAllCommand(int clientFd, const char *line) {
    int sw;
    std::string path;
    if (!parseHyjackAll(line, sw, path)) {
        sendHyjackReply(clientFd, "hyjackall:error\n");
        return;
    }
    if (sw == 1 && g_screenLocked.load()) {
        sendHyjackReply(clientFd, "hyjackall:error\n");
        return;
    }
    if (sw == 1) {
        pthread_mutex_lock(&hyjackall_mutex);
        if (g_hyjackall_active) {
            pthread_mutex_unlock(&hyjackall_mutex);
            sendHyjackReply(clientFd, "hyjackall:error\n");
            return;
        }
        pthread_mutex_unlock(&hyjackall_mutex);
        pthread_mutex_lock(&hyjack_mutex);
        bool anyHyjack = false;
        for (auto &kv : hyjack_rules) {
            if (!kv.second.empty()) { anyHyjack = true; break; }
        }
        pthread_mutex_unlock(&hyjack_mutex);
        if (anyHyjack) {
            sendHyjackReply(clientFd, "hyjackall:error\n");
            return;
        }
        int targetFd = connectToPath(path.c_str());
        if (targetFd < 0) {
            sendHyjackReply(clientFd, "hyjackall:error\n");
            return;
        }
        pthread_mutex_lock(&hyjackall_mutex);
        g_hyjackall_fd = targetFd;
        g_hyjackall_active = true;
        pthread_mutex_unlock(&hyjackall_mutex);
        g_mode.store(2);
        // GlassOpt gets a 30s safety watchdog — auto-release if hyjackall 0 never comes 🕒
        if (path == "/data/admin/UIMD/GlassOpt") {
            hyjackall_arm_glassopt_watchdog();
        }
        sendHyjackReply(clientFd, "hyjackall:ok\n");
    } else {
        ++g_hyjackall_watchdog_token; // cancel any running GlassOpt watchdog 🛑
        hyjackall_do_release();
        sendHyjackReply(clientFd, "hyjackall:ok\n");
    }
}

// handleScreenLockCommand — SCREEN_LOCKED sets g_screenLocked unless hyjacks active, SCREEN_UNLOCKED clears it, both reply ok\n. calls: sendHyjackReply.
void handleScreenLockCommand(int clientFd, const char *line) {
    std::string cmd(line);
    while (!cmd.empty() && (cmd.back() == '\r' || cmd.back() == ' ')) cmd.pop_back();

    if (cmd == "SCREEN_LOCKED") {
        if (g_hyjackall_active) {
            sendHyjackReply(clientFd, "screen:error\n");
            return;
        }
        pthread_mutex_lock(&hyjack_mutex);
        bool anyHyjack = false;
        for (auto &kv : hyjack_rules) {
            if (!kv.second.empty()) { anyHyjack = true; break; }
        }
        pthread_mutex_unlock(&hyjack_mutex);
        if (anyHyjack) {
            sendHyjackReply(clientFd, "screen:error\n");
            return;
        }
        g_screenLocked.store(true);
        g_gesture_slot   = -1;
        g_started_edge   = false;
        g_reached_middle = false;
        g_hold_fired     = false;
        sendHyjackReply(clientFd, "ok\n");
        return;
    }

    if (cmd == "SCREEN_UNLOCKED") {
        g_screenLocked.store(false);
        sendHyjackReply(clientFd, "ok\n");
        return;
    }

    sendHyjackReply(clientFd, "screen:error\n");
}

// parseBlock — splits "block switch name [x1 y1 x2 y2]" into parts. returns false on bad format.
bool parseBlock(const char *line, int &sw, std::string &name, int &x1, int &y1, int &x2, int &y2) {
    char cmd[16], nm[64];
    int n = sscanf(line, "%15s %d %63s %d %d %d %d", cmd, &sw, nm, &x1, &y1, &x2, &y2);
    if (n < 3) return false;
    if (strcmp(cmd, "block") != 0) return false;
    name = nm;
    if (sw == 1 && n != 7) return false;
    return true;
}

// handleBlockCommand — parses a block line, adds or removes a BlockZone, replies ok/error. calls: parseBlock.
void handleBlockCommand(int clientFd, const char *line) {
    int sw, x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    std::string name;
    if (!parseBlock(line, sw, name, x1, y1, x2, y2)) {
        write(clientFd, "block:error\n", 12);
        return;
    }
    pthread_mutex_lock(&block_mutex);
    if (sw == 1) {
        BlockZone zone;
        zone.name = name;
        zone.x1 = x1 < x2 ? x1 : x2;
        zone.y1 = y1 < y2 ? y1 : y2;
        zone.x2 = x1 > x2 ? x1 : x2;
        zone.y2 = y1 > y2 ? y1 : y2;
        block_zones.push_back(zone);
    } else {
        for (size_t i = 0; i < block_zones.size(); ) {
            if (block_zones[i].name == name) block_zones.erase(block_zones.begin() + i);
            else i++;
        }
    }
    pthread_mutex_unlock(&block_mutex);
    write(clientFd, "block:ok\n", 9);
}

// emul_write_event — builds one input_event and writes it to the given uinput fd. calls: write.
static void emul_write_event(int fd, uint16_t type, uint16_t code, int32_t value) {
    struct input_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type  = type;
    ev.code  = code;
    ev.value = value;
    write(fd, &ev, sizeof(ev));
}

// emul_syn — writes one SYN_REPORT to the given uinput fd. calls: write.
static void emul_syn(int fd) {
    struct input_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type  = EV_SYN;
    ev.code  = SYN_REPORT;
    ev.value = 0;
    write(fd, &ev, sizeof(ev));
}

// handleEmulCommand — parses "emul <VP|VD|TD x,y|TU>", writes fake events to uinput, no reply. calls: emul_write_event, emul_syn.
void handleEmulCommand(int clientFd, const char *line) {
    (void)clientFd;

    // skip "emul " prefix and grab next token
    const char *p = line + 4;
    while (*p == ' ') p++;

    // VP — volume up click (down + syn + up + syn) 🔊
    if (strncmp(p, "VP", 2) == 0) {
        emul_write_event(uinput_keys, EV_KEY, KEY_VOLUMEUP, 1);
        emul_syn(uinput_keys);
        emul_write_event(uinput_keys, EV_KEY, KEY_VOLUMEUP, 0);
        emul_syn(uinput_keys);
        return;
    }

    // VD — volume down click (down + syn + up + syn) 🔉
    if (strncmp(p, "VD", 2) == 0) {
        emul_write_event(uinput_keys, EV_KEY, KEY_VOLUMEDOWN, 1);
        emul_syn(uinput_keys);
        emul_write_event(uinput_keys, EV_KEY, KEY_VOLUMEDOWN, 0);
        emul_syn(uinput_keys);
        return;
    }

    // TU — touch up (tracking_id -1 + btn_touch 0 + pressure 0 + syn) ☝️
    if (strncmp(p, "TU", 2) == 0) {
        if (!g_emul_finger_down) return;
        emul_write_event(uinput_touch, EV_ABS, ABS_MT_SLOT, 0);
        emul_write_event(uinput_touch, EV_ABS, ABS_MT_TRACKING_ID, -1);
        emul_write_event(uinput_touch, EV_KEY, BTN_TOUCH, 0);
        emul_write_event(uinput_touch, EV_ABS, ABS_PRESSURE, 0);
        emul_syn(uinput_touch);
        g_emul_finger_down = false;
        return;
    }

    // TD — touch down at x,y (parse "TD x,y") ☝️
    if (strncmp(p, "TD", 2) == 0) {
        if (g_emul_finger_down) return;
        const char *coords = p + 2;
        while (*coords == ' ') coords++;
        int x = -1, y = -1;
        if (sscanf(coords, "%d,%d", &x, &y) != 2) return;
        if (x < 0 || x > 1088 || y < 0 || y > 2460) return;
        emul_write_event(uinput_touch, EV_ABS, ABS_MT_SLOT, 0);
        emul_write_event(uinput_touch, EV_ABS, ABS_MT_TRACKING_ID, 100);
        emul_write_event(uinput_touch, EV_ABS, ABS_MT_POSITION_X, x);
        emul_write_event(uinput_touch, EV_ABS, ABS_MT_POSITION_Y, y);
        emul_write_event(uinput_touch, EV_ABS, ABS_MT_TOUCH_MAJOR, 5);
        emul_write_event(uinput_touch, EV_ABS, ABS_X, x);
        emul_write_event(uinput_touch, EV_ABS, ABS_Y, y);
        emul_write_event(uinput_touch, EV_ABS, ABS_PRESSURE, 50);
        emul_write_event(uinput_touch, EV_KEY, BTN_TOUCH, 1);
        emul_syn(uinput_touch);
        g_emul_finger_down = true;
        return;
    }

    // bare x,y — hover move (or drag while finger is down), no BTN_TOUCH touched 🖱️
    int hx = -1, hy = -1;
    if (sscanf(p, "%d,%d", &hx, &hy) == 2) {
        if (hx < 0 || hx > 1088 || hy < 0 || hy > 2460) return;
        emul_write_event(uinput_touch, EV_ABS, ABS_MT_SLOT, 0);
        emul_write_event(uinput_touch, EV_ABS, ABS_MT_POSITION_X, hx);
        emul_write_event(uinput_touch, EV_ABS, ABS_MT_POSITION_Y, hy);
        emul_write_event(uinput_touch, EV_ABS, ABS_X, hx);
        emul_write_event(uinput_touch, EV_ABS, ABS_Y, hy);
        emul_syn(uinput_touch);
        return;
    }

    // anything else — silent drop
}

// isTouchBlocked — checks if point (x,y) falls inside any active block zone. calls: nothing.
bool isTouchBlocked(int x, int y) {
    pthread_mutex_lock(&block_mutex);
    for (size_t i = 0; i < block_zones.size(); i++) {
        if (x >= block_zones[i].x1 && x <= block_zones[i].x2 &&
            y >= block_zones[i].y1 && y <= block_zones[i].y2) {
            pthread_mutex_unlock(&block_mutex);
            return true;
        }
    }
    pthread_mutex_unlock(&block_mutex);
    return false;
}

// command_reader_thread — per-client thread, chunked read, registers its own ClientNode, removes it on disconnect. calls: read, handleHyjackCommand, handleBlockCommand, handleEmulCommand, handleHyjackAllCommand.
void *command_reader_thread(void *arg) {
    int fd = (int)(intptr_t)arg;
    ClientNode *myNode = (ClientNode *)malloc(sizeof(ClientNode));
    myNode->fd = fd;
    myNode->next = NULL;
    pthread_mutex_lock(&clients_mutex);
    myNode->next = g_clientsHead;
    g_clientsHead = myNode;
    g_clientCount++;
    pthread_mutex_unlock(&clients_mutex);

    char rbuf[4096];
    char linebuf[512];
    int linePos = 0;
    while (1) {
        int n = read(fd, rbuf, sizeof(rbuf));
        if (n <= 0) break;
        for (int i = 0; i < n; i++) {
            char c = rbuf[i];
            if (c == '\n' || linePos >= (int)sizeof(linebuf) - 1) {
                linebuf[linePos] = 0;
                if (linePos > 0) {
                    if (!g_input_ready) {
                        write(fd, "not initialized\n", 17);
                    } else if (strncmp(linebuf, "hyjackall", 9) == 0) {
                        handleHyjackAllCommand(fd, linebuf);
                    } else if (strncmp(linebuf, "SCREEN_", 7) == 0) {
                        handleScreenLockCommand(fd, linebuf);
                    } else if (strncmp(linebuf, "block", 5) == 0) {
                        handleBlockCommand(fd, linebuf);
                    } else if (strncmp(linebuf, "emul", 4) == 0) {
                        handleEmulCommand(fd, linebuf);
                    } else {
                        handleHyjackCommand(fd, linebuf);
                    }
                }
                linePos = 0;
            } else {
                linebuf[linePos++] = c;
            }
        }
    }
    pthread_mutex_lock(&clients_mutex);
    ClientNode **pp = &g_clientsHead;
    while (*pp) {
        if (*pp == myNode) { *pp = myNode->next; g_clientCount--; break; }
        pp = &(*pp)->next;
    }
    pthread_mutex_unlock(&clients_mutex);
    free(myNode);
    close(fd);
    return NULL;
}

// cleanup — release grabs, destroy uinput, close socket
void cleanup(int sig) {
    if (touch_fd >= 0)  { ioctl(touch_fd, EVIOCGRAB, 0); close(touch_fd); }
    if (keys_fd >= 0)   { ioctl(keys_fd,  EVIOCGRAB, 0); close(keys_fd);  }
    if (uinput_touch >= 0) { ioctl(uinput_touch, UI_DEV_DESTROY); close(uinput_touch); }
    if (uinput_keys  >= 0) { ioctl(uinput_keys,  UI_DEV_DESTROY); close(uinput_keys);  }
    if (server_fd >= 0) close(server_fd);
    unlink(SOCKET_PATH);
    exit(0);
}

// setup_touch_uinput — creates virtual mtk-tpd clone
void setup_touch_uinput(int fd) {
    ioctl(fd, UI_SET_EVBIT,  EV_KEY);
    ioctl(fd, UI_SET_EVBIT,  EV_ABS);
    ioctl(fd, UI_SET_EVBIT,  EV_SYN);
    ioctl(fd, UI_SET_PROPBIT, INPUT_PROP_DIRECT);
    ioctl(fd, UI_SET_KEYBIT, BTN_TOUCH);
    ioctl(fd, UI_SET_KEYBIT, BTN_TOOL_FINGER);

    struct uinput_abs_setup abs;
    memset(&abs, 0, sizeof(abs)); abs.code = ABS_X;              abs.absinfo.maximum = 1088; ioctl(fd, UI_ABS_SETUP, &abs);
    memset(&abs, 0, sizeof(abs)); abs.code = ABS_Y;              abs.absinfo.maximum = 2460; ioctl(fd, UI_ABS_SETUP, &abs);
    memset(&abs, 0, sizeof(abs)); abs.code = ABS_PRESSURE;       abs.absinfo.maximum = 255;  ioctl(fd, UI_ABS_SETUP, &abs);
    memset(&abs, 0, sizeof(abs)); abs.code = ABS_MT_SLOT;        abs.absinfo.maximum = 9;    ioctl(fd, UI_ABS_SETUP, &abs);
    memset(&abs, 0, sizeof(abs)); abs.code = ABS_MT_TOUCH_MAJOR; abs.absinfo.maximum = 100;  ioctl(fd, UI_ABS_SETUP, &abs);
    memset(&abs, 0, sizeof(abs)); abs.code = ABS_MT_TOUCH_MINOR; abs.absinfo.maximum = 100;  ioctl(fd, UI_ABS_SETUP, &abs);
    memset(&abs, 0, sizeof(abs)); abs.code = ABS_MT_POSITION_X;  abs.absinfo.maximum = 1088; ioctl(fd, UI_ABS_SETUP, &abs);
    memset(&abs, 0, sizeof(abs)); abs.code = ABS_MT_POSITION_Y;  abs.absinfo.maximum = 2460; ioctl(fd, UI_ABS_SETUP, &abs);
    memset(&abs, 0, sizeof(abs)); abs.code = ABS_MT_TRACKING_ID; abs.absinfo.maximum = 65535;ioctl(fd, UI_ABS_SETUP, &abs);

    struct uinput_setup dev;
    memset(&dev, 0, sizeof(dev));
    strncpy(dev.name, "mtk-tpd", UINPUT_MAX_NAME_SIZE);
    dev.id.bustype = BUS_I2C;
    ioctl(fd, UI_DEV_SETUP, &dev);
    ioctl(fd, UI_DEV_CREATE);
    sleep(1);
}

// setup_keys_uinput — creates virtual key device clone
void setup_keys_uinput(int fd) {
    ioctl(fd, UI_SET_EVBIT, EV_KEY);
    ioctl(fd, UI_SET_EVBIT, EV_SYN);
    ioctl(fd, UI_SET_KEYBIT, KEY_VOLUMEUP);
    ioctl(fd, UI_SET_KEYBIT, KEY_VOLUMEDOWN);
    ioctl(fd, UI_SET_KEYBIT, KEY_POWER);

    struct uinput_setup dev;
    memset(&dev, 0, sizeof(dev));
    strncpy(dev.name, "tran-keys-proxy", UINPUT_MAX_NAME_SIZE);
    dev.id.bustype = BUS_I2C;
    ioctl(fd, UI_DEV_SETUP, &dev);
    ioctl(fd, UI_DEV_CREATE);
    sleep(1);
}

// touch_thread — reads touch events, runs back-hold gesture detection, forwards unless blocked, logs BTN_TOUCH
void *touch_thread(void *arg) {
    struct input_event ev;
    int finger_down = 0;

    // per-slot tracking: current X and Y for up to 10 slots
    int slot_x[10] = {0};
    int slot_y[10] = {0};
    int cur_slot   = 0;

    while (read(touch_fd, &ev, sizeof(ev)) > 0) {
        // track current slot
        if (ev.type == EV_ABS && ev.code == ABS_MT_SLOT) {
            cur_slot = ev.value;
            if (cur_slot < 0 || cur_slot > 9) cur_slot = 0;
        }

        // track X and Y per slot
        if (ev.type == EV_ABS && ev.code == ABS_MT_POSITION_X) slot_x[cur_slot] = ev.value;
        if (ev.type == EV_ABS && ev.code == ABS_MT_POSITION_Y) slot_y[cur_slot] = ev.value;

        // hyjackall active — route everything to external socket, nothing to android
        if (g_hyjackall_active) {
            if (ev.type == EV_KEY && ev.code == BTN_TOUCH) {
                sendHyjackAll("x:" + std::to_string(slot_x[cur_slot]) + ",y:" + std::to_string(slot_y[cur_slot]));
                if (ev.value == 1) sendHyjackAll("T_DOWN");
                else sendHyjackAll("T_UP");
            } else if (ev.type == EV_ABS && (ev.code == ABS_MT_POSITION_X || ev.code == ABS_MT_POSITION_Y)) {
                sendHyjackAll("x:" + std::to_string(slot_x[cur_slot]) + ",y:" + std::to_string(slot_y[cur_slot]));
            }
            continue;
        }

        // finger DOWN — arm gesture state, bump session to invalidate any old timer
        if (ev.type == EV_KEY && ev.code == BTN_TOUCH && ev.value == 1) {
            g_gesture_session.fetch_add(1);
            g_gesture_slot   = cur_slot;
            g_started_edge   = false;
            g_reached_middle = false;
            g_hold_fired     = false;
        }

        // finger UP — reset gesture state fully
        if (ev.type == EV_KEY && ev.code == BTN_TOUCH && ev.value == 0) {
            g_gesture_slot   = -1;
            g_started_edge   = false;
            g_reached_middle = false;
            g_hold_fired     = false;
        }

        // on every X update — run gesture logic (skipped entirely if any hyjack active)
        if (g_mode.load() == 0 && !g_screenLocked.load() && ev.type == EV_ABS && ev.code == ABS_MT_POSITION_X && cur_slot == g_gesture_slot) {
            int mx = ev.value;
            // first X after finger down — confirm edge start (0-80 left, 1000-1088 right)
            if (!g_started_edge && !g_reached_middle && !g_hold_fired) {
                if (mx <= 80 || mx >= 1000) {
                    g_started_edge = true;
                    g_edge_side_x = (mx <= 80) ? 40 : 1040;
                } else {
                    g_gesture_slot = -1; // not from edge, kill gesture
                }
            }
            // armed — first cross of x=540 (either direction) starts 500ms timer
            if (g_started_edge && !g_reached_middle && !g_hold_fired) {
                bool crossed = (g_edge_side_x < 540) ? (mx >= 540) : (mx <= 540);
                if (crossed) {
                    g_reached_middle = true;
                    g_hold_fired = true;
                    broadcast("middle reached\n");
                    printf("middle reached\n");
                    fflush(stdout);

                    // after 2s, if same finger still down: fake back/up, ghost mode, backholdfired, launch GlassOpt
                    uint32_t mySession = g_gesture_session.load();
                    int edgeX = g_edge_side_x;
                    std::thread([mySession, edgeX]() {
                        std::this_thread::sleep_for(std::chrono::milliseconds(500));
                        if (g_gesture_session.load() != mySession) return;
                        if (g_gesture_slot < 0) return;

                        // fake back teleport to edge so android never thinks finger reached middle
                        struct input_event fake_x, fake_syn;
                        memset(&fake_x, 0, sizeof(fake_x));
                        fake_x.type  = EV_ABS;
                        fake_x.code  = ABS_MT_POSITION_X;
                        fake_x.value = edgeX;
                        write(uinput_touch, &fake_x, sizeof(fake_x));

                        memset(&fake_syn, 0, sizeof(fake_syn));
                        fake_syn.type = EV_SYN;
                        fake_syn.code = SYN_REPORT;
                        write(uinput_touch, &fake_syn, sizeof(fake_syn));

                        // force-tell android the finger lifted, no matter what the real finger is doing
                        struct input_event fake_up, fake_up_syn;
                        memset(&fake_up, 0, sizeof(fake_up));
                        fake_up.type  = EV_KEY;
                        fake_up.code  = BTN_TOUCH;
                        fake_up.value = 0;
                        write(uinput_touch, &fake_up, sizeof(fake_up));

                        memset(&fake_up_syn, 0, sizeof(fake_up_syn));
                        fake_up_syn.type = EV_SYN;
                        fake_up_syn.code = SYN_REPORT;
                        write(uinput_touch, &fake_up_syn, sizeof(fake_up_syn));

                        // enter ghost mode — nothing real forwards to android until finger lifts + touches down fresh
                        g_ghost_mode = true;

                        // wait 500ms after fake up, then fire backholdfired + launch GlassOpt
                        std::this_thread::sleep_for(std::chrono::milliseconds(500));
                        broadcast("backholdfired\n");
                        printf("backholdfired\n");
                        fflush(stdout);
                        system("echo \"run GlassOpt.so\" | nc -U /data/admin/UIMD/command");
                    }).detach();
                }
            }
        }

        // check if current slot's position is inside any block zone
        bool blocked = isTouchBlocked(slot_x[cur_slot], slot_y[cur_slot]);

        // real finger touching down fresh — this is what turns ghost mode back off
        if (ev.type == EV_KEY && ev.code == BTN_TOUCH && ev.value == 1 && g_ghost_mode) {
            g_ghost_mode = false;
        }

        // forward only if not blocked AND not in ghost mode
        if (!blocked && !g_ghost_mode) {
            write(uinput_touch, &ev, sizeof(ev));
        }

        // log touch down/up regardless of block or ghost mode
        if (ev.type == EV_KEY && ev.code == BTN_TOUCH) {
            finger_down = ev.value;
            broadcast(ev.value ? "touch:down\n" : "touch:up\n");
        }
    }
    return NULL;
}

// checkHyjack — if keyName has active rules, sends keyName to each rule's fd, decrements,
// removes/closes finished rules, and returns true (meaning: do NOT forward to android).
// calls: write, close.
bool checkHyjack(const char *keyName) {
    pthread_mutex_lock(&hyjack_mutex);
    auto it = hyjack_rules.find(keyName);
    if (it == hyjack_rules.end() || it->second.empty()) {
        pthread_mutex_unlock(&hyjack_mutex);
        return false;
    }
    std::string msg = std::string(keyName) + "\n";
    std::vector<HyjackRule> &rules = it->second;
    size_t i = 0;
    while (i < rules.size()) {
        ssize_t n = write(rules[i].fd, msg.c_str(), msg.size());
        if (n <= 0) {
            close(rules[i].fd);
            rules.erase(rules.begin() + i);
            continue;
        }
        rules[i].remaining--;
        if (rules[i].remaining <= 0) {
            close(rules[i].fd);
            rules.erase(rules.begin() + i);
        } else {
            i++;
        }
    }
    bool anyLeft = false;
    for (auto &kv : hyjack_rules) {
        if (!kv.second.empty()) { anyLeft = true; break; }
    }
    if (!anyLeft) g_mode.store(0);
    pthread_mutex_unlock(&hyjack_mutex);
    return true;
}

// function:volcombo_fire_sequence — runs the safety kill chain: permissive system_app → ModHelper unload FrameBlocker → killall device.admin. calls: system, usleep.
static void volcombo_fire_sequence() {
    system("echo \"permissive u:r:system_app:s0\" > /proc/selset");
    usleep(100 * 1000);
    system("/data/admin/daemons/ModHelper unload FrameBlocker");
    usleep(100 * 1000);
    system("killall -9 device.admin");
}

// function:volcombo_check — tracks vol+ held state. on vol+ down spawns a 4s timer; if vol+ still held when it fires, runs the kill chain. vol- is ignored. calls: g_volup_down, g_volcombo_session, volcombo_fire_sequence.
static void volcombo_check(int32_t value) {
    if (value != 0 && value != 1) return; // ignore autorepeat
    bool isDown = (value == 1);
    g_volup_down.store(isDown);
    uint32_t mySession = g_volcombo_session.fetch_add(1) + 1;
    if (!isDown) return;
    std::thread([mySession]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(4000));
        if (g_volcombo_session.load() != mySession) return;
        if (!g_volup_down.load()) return;
        volcombo_fire_sequence();
    }).detach();
}

// keys_thread — reads key events, forwards unless hyjacked, logs vol+/vol-/power
void *keys_thread(void *arg) {
    struct input_event ev;

    while (read(keys_fd, &ev, sizeof(ev)) > 0) {
        bool blocked = false;

        // safety combo — vol+ held 4s kills the app, runs anywhere including SCREEN_LOCKED 🛑
        if (ev.type == EV_KEY && ev.code == KEY_VOLUMEUP) {
            volcombo_check(ev.value);
        }

        // hyjackall active — route keys to external socket, nothing to android
        if (g_hyjackall_active) {
            if (ev.type == EV_KEY && ev.value == 1) {
                if (ev.code == KEY_VOLUMEUP)        sendHyjackAll("vol+");
                else if (ev.code == KEY_VOLUMEDOWN) sendHyjackAll("vol-");
                else if (ev.code == KEY_POWER)      sendHyjackAll("power");
            }
            continue;
        }

        // log key events + check hyjack on DOWN
        if (ev.type == EV_KEY && ev.value == 1) {
            if (ev.code == KEY_VOLUMEUP)        { broadcast("vol+\n");  blocked = checkHyjack("vol+");  }
            else if (ev.code == KEY_VOLUMEDOWN) { broadcast("vol-\n");  blocked = checkHyjack("vol-");  }
            else if (ev.code == KEY_POWER)      { broadcast("power\n"); blocked = checkHyjack("power"); }
        }

        // forward unless this exact key press was hyjacked
        if (!blocked) {
            write(uinput_keys, &ev, sizeof(ev));
        }
    }
    return NULL;
}

// socket_thread — accepts log clients, spawns command_reader_thread which registers itself. calls: accept, pthread_create.
void *socket_thread(void *arg) {
    while (1) {
        int client = accept(server_fd, NULL, NULL);
        if (client < 0) continue;
        pthread_mutex_lock(&clients_mutex);
        bool tooMany = (g_clientCount >= MAX_CLIENTS);
        pthread_mutex_unlock(&clients_mutex);
        if (tooMany) {
            write(client, "error:full\n", 11);
            close(client);
            continue;
        }
        pthread_t t_reader;
        pthread_create(&t_reader, NULL, command_reader_thread, (void*)(intptr_t)client);
        pthread_detach(t_reader);
    }
    return NULL;
}

int main() {
    signal(SIGINT,  cleanup);
    signal(SIGTERM, cleanup);
    signal(SIGPIPE, SIG_IGN);

    // create socket dir
    mkdir(SOCKET_DIR, 0755);
    unlink(SOCKET_PATH);

    // open real devices
    touch_fd = open(TOUCH_DEVICE, O_RDONLY);
    if (touch_fd < 0) { perror("[-] touch open"); return 1; }

    keys_fd = open(KEYS_DEVICE, O_RDONLY);
    if (keys_fd < 0) { perror("[-] keys open"); return 1; }

    // open uinput
    uinput_touch = open(UINPUT_DEV, O_WRONLY | O_NONBLOCK);
    if (uinput_touch < 0) { perror("[-] uinput touch"); return 1; }

    uinput_keys = open(UINPUT_DEV, O_WRONLY | O_NONBLOCK);
    if (uinput_keys < 0) { perror("[-] uinput keys"); return 1; }

    // setup virtual devices
    setup_touch_uinput(uinput_touch);
    setup_keys_uinput(uinput_keys);

    // grab real devices exclusively
    ioctl(touch_fd, EVIOCGRAB, 1);
    ioctl(keys_fd,  EVIOCGRAB, 1);
    g_input_ready = true;

    // setup log socket
    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);
    bind(server_fd, (struct sockaddr *)&addr, sizeof(addr));
    chmod(SOCKET_PATH, 0666);
    listen(server_fd, MAX_CLIENTS);

    // launch threads
    pthread_t t_touch, t_keys, t_socket;
    pthread_create(&t_touch,  NULL, touch_thread,  NULL);
    pthread_create(&t_keys,   NULL, keys_thread,   NULL);
    pthread_create(&t_socket, NULL, socket_thread, NULL);

    // wait forever
    pthread_join(t_touch, NULL);
    pthread_join(t_keys,  NULL);
    pthread_join(t_socket, NULL);

    cleanup(0);
    return 0;
}