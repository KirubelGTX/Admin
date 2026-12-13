// where.cc — stpgps probe, replays mnld's full captured packet burst (packets.bin) then dumps raw reply.
// opens /dev/stpgps, runs ioctl 0xb/0xa/0x9, then for each length-prefixed packet in
// /data/local/tmp/packets.bin: writes it, reads whatever comes back, prints byte count.
// after replay, falls back to streaming any extra bytes until ctrl+c or 20 silent seconds.
// usage: kill mnld → push packets.bin next to where → ./where > /data/dump.bin → ctrl+c
// then: hexdump -C /data/dump.bin | head -50
// static aarch64, zero deps, pure POSIX only.

#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <signal.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <stdint.h>
#include <errno.h>

static volatile int g_run = 1;

static const char* kVersion = "v9";

// sig_stop — catches SIGINT/SIGTERM, sets g_run=0 to exit loop; calls nothing
static void sig_stop(int) { g_run = 0; }

// ReplayPackets — reads length-prefixed packets from packetsPath, writes each to fd, reads+reports the reply; calls open/read/write/fprintf/close
static void ReplayPackets(int fd, const char* packetsPath) {
    int pf = open(packetsPath, O_RDONLY);
    if (pf < 0) { perror("open packets.bin"); return; }

    uint32_t len;
    unsigned char buf[2048];
    int n = 0;

    while (read(pf, &len, sizeof(len)) == (ssize_t)sizeof(len)) {
        if (len > sizeof(buf)) {
            fprintf(stderr, "packet %d too big (%u), stopping\n", n, len);
            break;
        }
        ssize_t got = 0;
        while (got < (ssize_t)len) {
            ssize_t r = read(pf, buf + got, len - got);
            if (r <= 0) {
                fprintf(stderr, "packets.bin truncated at packet %d\n", n);
                close(pf);
                return;
            }
            got += r;
        }
        ssize_t wn = -1;
        for (int wtries = 0; wtries < 50; wtries++) {
            wn = write(fd, buf, len);
            if (wn >= 0 || errno != EAGAIN) break;
            usleep(30000);
        }
        if (wn < 0) {
            fprintf(stderr, "packet %d: write failed (errno %d), skipped\n", n, errno);
            n++;
            continue;
        }

        unsigned char reply[2048];
        ssize_t r = -1;
        for (int rtries = 0; rtries < 50; rtries++) {
            r = read(fd, reply, sizeof(reply));
            if (r >= 0 || errno != EAGAIN) break;
            usleep(30000);
        }
        if (r < 0) {
            fprintf(stderr, "packet %d: sent %u, no reply\n", n, len);
        } else {
            fprintf(stderr, "packet %d: sent %u, got %zd back\n", n, len, r);
            write(1, reply, r);
        }
        n++;
    }
    close(pf);
}

// main — opens /dev/stpgps, runs ioctl 0xb/0xa/0x9, replays every packet in packets.bin reading each reply, then polls+streams leftover raw bytes; calls fprintf/signal/open/ioctl/ReplayPackets/poll/read/write/close
int main() {
    fprintf(stderr, "where %s\n", kVersion);

    signal(SIGINT,  sig_stop);
    signal(SIGTERM, sig_stop);

    int fd = open("/dev/stpgps", O_RDWR | O_NONBLOCK);
    if (fd < 0) { perror("open /dev/stpgps"); return 1; }

    ioctl(fd, 0xb, 0);
    ioctl(fd, 0xa, 0);
    ioctl(fd, 0x9, 0);

    ReplayPackets(fd, "/data/local/tmp/packets.bin");

    char buf[256];
    ssize_t n;
    struct pollfd pfd = { fd, POLLIN, 0 };
    int idle = 0;
    while (g_run && idle < 20) {
        if (poll(&pfd, 1, 1000) <= 0) { idle++; continue; }
        idle = 0;
        n = read(fd, buf, sizeof(buf));
        if (n <= 0) break;
        write(1, buf, n);
    }

    close(fd);
    return 0;
}