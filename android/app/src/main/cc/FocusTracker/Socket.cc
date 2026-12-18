// Socket.cc
// Loaded into FocusBroadcastReceiver process as FocusSocket.so
// On load: renames process to arg1 (from /proc/self/cmdline), opens UNIX
// socket /data/admin/Focus/arg1, accepts unlimited clients in background thread
// JNI export sendPkg(pkg): broadcasts package name to all connected clients
// Dead/disconnected clients are dropped automatically on write failure

#include <jni.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/prctl.h>
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <vector>
#include <string>
#include <mutex>
#include <cstdio>
#include <cstring>
#include <cstdlib>

static std::vector<int> clients;
static std::mutex clients_mutex;
static int server_fd = -1;

// getArg1: reads /proc/self/cmdline, returns last null-separated piece (the launch arg)
static std::string getArg1() {
    FILE *f = fopen("/proc/self/cmdline", "r");
    if (!f) return "";
    char buf[256] = {0};
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    std::string full(buf, n);
    std::string last;
    size_t start = 0;
    while (start < full.size()) {
        size_t end = full.find('\0', start);
        if (end == std::string::npos) end = full.size();
        if (end > start) last = full.substr(start, end - start);
        start = end + 1;
    }
    return last;
}

// eraseCmdlineMemory: reads arg_start/arg_end addresses from /proc/self/stat, erases that memory, writes new name in
static void eraseCmdlineMemory(const std::string &name) {
    FILE *f = fopen("/proc/self/stat", "r");
    if (!f) return;
    char buf[1024] = {0};
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    std::string stat(buf, n);

    size_t lastParen = stat.rfind(')');
    if (lastParen == std::string::npos) return;
    std::string rest = stat.substr(lastParen + 1);

    std::vector<std::string> tokens;
    size_t pos = 0;
    while (pos < rest.size()) {
        while (pos < rest.size() && rest[pos] == ' ') pos++;
        size_t end = rest.find(' ', pos);
        if (end == std::string::npos) end = rest.size();
        if (end > pos) tokens.push_back(rest.substr(pos, end - pos));
        pos = end + 1;
    }

    if (tokens.size() < 47) return;
    unsigned long arg_start = strtoul(tokens[45].c_str(), nullptr, 10);
    unsigned long arg_end = strtoul(tokens[46].c_str(), nullptr, 10);
    if (arg_start == 0 || arg_end <= arg_start) return;

    char *mem_start = (char*)arg_start;
    size_t total = arg_end - arg_start;
    memset(mem_start, 0, total);
    strncpy(mem_start, name.c_str(), total - 1);
}

// acceptLoop: runs forever, accepts new clients, adds them to client list, calls accept+push_back
static void* acceptLoop(void*) {
    while (true) {
        int client_fd = accept(server_fd, nullptr, nullptr);
        if (client_fd < 0) continue;
        std::lock_guard<std::mutex> lock(clients_mutex);
        clients.push_back(client_fd);
    }
    return nullptr;
}

// JNI_OnLoad: renames process to arg1, creates UNIX socket, starts accept thread, calls prctl+bind+listen+pthread_create
extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    std::string arg1 = getArg1();
    if (!arg1.empty()) {
        eraseCmdlineMemory(arg1);
        prctl(PR_SET_NAME, arg1.c_str(), 0, 0, 0);
    }

    std::string path = "/data/admin/Focus/" + arg1;
    unlink(path.c_str());

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un addr = {0};
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path.c_str());

    bind(server_fd, (struct sockaddr*)&addr, sizeof(addr));
    listen(server_fd, 128);

    pthread_t tid;
    pthread_create(&tid, nullptr, acceptLoop, nullptr);

    return JNI_VERSION_1_6;
}

// Java_FocusBroadcastReceiver_sendPkg: JNI export, writes pkg name to every client, drops dead ones, calls GetStringUTFChars+write
extern "C" JNIEXPORT void JNICALL
Java_FocusBroadcastReceiver_sendPkg(JNIEnv* env, jclass clazz, jstring pkg) {
    const char* str = env->GetStringUTFChars(pkg, nullptr);
    std::string line = std::string(str) + "\n";
    env->ReleaseStringUTFChars(pkg, str);

    std::lock_guard<std::mutex> lock(clients_mutex);
    for (size_t i = 0; i < clients.size();) {
        ssize_t w = write(clients[i], line.c_str(), line.size());
        if (w <= 0) {
            close(clients[i]);
            clients.erase(clients.begin() + i);
        } else {
            i++;
        }
    }
}