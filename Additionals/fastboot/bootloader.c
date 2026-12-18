#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <termios.h>
#include <time.h>

int main() {
    const char *port = "/dev/ttyACM0";

    printf("Watching for preloader forever... Ctrl+C to stop.\n");

    while (1) {
        int fd = -1;
        while (fd < 0) {
            fd = open(port, O_RDWR | O_NOCTTY);
            usleep(5000);
        }

        struct termios tty;
        memset(&tty, 0, sizeof(tty));
        tcgetattr(fd, &tty);
        cfsetispeed(&tty, B115200);
        cfsetospeed(&tty, B115200);
        tty.c_cflag |= (CLOCAL | CREAD);
        tty.c_cflag &= ~PARENB;
        tty.c_cflag &= ~CSTOPB;
        tty.c_cflag &= ~CSIZE;
        tty.c_cflag |= CS8;
        tty.c_lflag = 0;
        tty.c_iflag = 0;
        tty.c_oflag = 0;
        tty.c_cc[VMIN] = 0;
        tty.c_cc[VTIME] = 1;
        tcsetattr(fd, TCSANOW, &tty);

        char buf[64];
        char total[512] = {0};
        int total_len = 0;
        time_t start = time(NULL);
        int got_ready = 0;

        while (time(NULL) - start < 3) {
            int n = read(fd, buf, sizeof(buf));
            if (n > 0 && total_len + n < (int)sizeof(total)) {
                memcpy(total + total_len, buf, n);
                total_len += n;
                if (strstr(total, "READY")) {
                    got_ready = 1;
                    break;
                }
            }
        }

        if (got_ready) {
            write(fd, "FASTBOOT", 8);
            usleep(200000);
            int n = read(fd, buf, sizeof(buf) - 1);
            if (n > 0) {
                buf[n] = 0;
                if (strstr(buf, "TOOBTSAF"))
                    printf("SUCCESS: phone sent to fastboot! Reply: %s\n", buf);
                else
                    printf("Sent FASTBOOT, unexpected reply: %s\n", buf);
            } else {
                printf("Sent FASTBOOT, no reply.\n");
            }
        } else {
            printf("Saw device but no READY, skipping.\n");
        }

        close(fd);

        // wait for the device to fully disappear before watching again
        while (access(port, F_OK) == 0) usleep(50000);

        printf("Listening again...\n");
    }

    return 0;
}
