// FileManager.cc — standalone daemon (Android). Creates one unix command
// socket at /data/admin/FileManager/command. Waits for a client to send a
// raw path string, lists that directory via opendir/readdir + lstat (no
// shell), tags each entry with its type, and replies with the formatted
// [item1,item2,...] listing on the same connection. Each client stays connected
// and can send many paths; connection closes only when the client disconnects. 🧠
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <errno.h>

static const char* SOCKET_DIR = "/data/admin/FileManager";
static const char* COMMAND_PATH = "/data/admin/FileManager/command";

// function:make_socket_dir — creates /data/admin/FileManager if missing,
// chmods 0777 so any process can reach it. calls: mkdir, chmod.
static void make_socket_dir() {
    mkdir("/data/admin", 0777);
    mkdir(SOCKET_DIR, 0777);
    chmod(SOCKET_DIR, 0777);
}

// function:create_listen_socket — creates, binds, and listens on a unix
// domain socket at the given path. Removes any stale socket file left over
// from a previous run first. calls: socket, unlink, bind, listen, chmod.
static int create_listen_socket(const char* path) {
    unlink(path); // clear stale socket file from a previous run, ignore errors

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);

    if (bind(fd, (struct sockaddr*)&addr, sizeof(addr)) != 0) { close(fd); return -1; }
    if (listen(fd, 5) != 0) { close(fd); return -1; }
    chmod(path, 0777); // open access so any process can reach the socket file
    return fd;
}

// function:type_suffix — runs lstat on a full path and returns the matching
// type suffix: .sym_file / .sym_folder / .folder / .file. A symlink is
// resolved once (stat, not lstat) to tell folder vs file on the far end.
// calls: lstat, stat.
static const char* type_suffix(const std::string& fullPath) {
    struct stat lst{};
    if (lstat(fullPath.c_str(), &lst) != 0) return "file"; // fallback, shouldn't happen

    if (S_ISLNK(lst.st_mode)) {
        struct stat st{};
        if (stat(fullPath.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
            return "sym_folder";
        }
        return "sym_file";
    }
    if (S_ISDIR(lst.st_mode)) return "folder";
    return "file";
}

// function:list_path — opens the given directory, walks every entry (skips
// "." and ".."), tags each with type_suffix, and builds the final
// "[item1.type,item2.type,...]" string. calls: opendir, readdir, closedir, type_suffix.
static std::string list_path(const std::string& path) {
    DIR* dir = opendir(path.c_str());
    if (dir == nullptr) {
        return "[]"; // path missing or not a directory — empty list, no crash
    }

    std::vector<std::string> items;
    struct dirent* entry;
    while ((entry = readdir(dir)) != nullptr) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        std::string fullPath = path;
        if (!fullPath.empty() && fullPath.back() != '/') fullPath += "/";
        fullPath += entry->d_name;
        items.push_back(std::string(entry->d_name) + "." + type_suffix(fullPath));
    }
    closedir(dir);

    std::string result = "[";
    for (size_t i = 0; i < items.size(); i++) {
        if (i > 0) result += ",";
        result += items[i];
    }
    result += "]";
    return result;
}

// function:send_all — writes a string reply to a client fd, no header, no
// framing. calls: write.
static void send_all(int fd, const std::string& text) {
    size_t total = 0;
    while (total < text.size()) {
        ssize_t w = write(fd, text.c_str() + total, text.size() - total);
        if (w <= 0) return;
        total += (size_t)w;
    }
}

// function:main — creates the socket dir + listen socket, then loops
// forever: accept one client, read the raw path it sends, list that path,
// send the formatted listing back, close the connection, wait for the next
// client. One request at a time, no threading. calls: make_socket_dir,
// create_listen_socket, accept, read, list_path, send_all.
int main() {
    make_socket_dir();
    int listenFd = create_listen_socket(COMMAND_PATH);
    if (listenFd < 0) return 1;

    while (true) {
        int clientFd = accept(listenFd, nullptr, nullptr);
        if (clientFd < 0) continue;

        // per-client loop: serve many requests on THIS connection, close only when client goes
        while (true) {
            char buf[4096];
            ssize_t n = read(clientFd, buf, sizeof(buf) - 1);
            if (n <= 0) break;

            buf[n] = '\0';
            std::string path(buf);
            while (!path.empty() && (path.back() == '\n' || path.back() == '\r')) path.pop_back();

            std::string listing = list_path(path);
            send_all(clientFd, listing);
        }
        close(clientFd);
    }
    return 0;
}