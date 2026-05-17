#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <math.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <errno.h>
#endif

#define DEFAULT_PORT "COM8"
#define DEFAULT_BAUD 115200
#define LINE_BUF_SIZE 512
#define GRAPH_WIDTH 40

static void usage(const char *progname)
{
    fprintf(stderr,
            "Usage: %s [PORT] [BAUD]\n"
            "Example: %s COM8 115200\n",
            progname, progname);
}

static void draw_bar(float value, float scale, char *out, size_t out_size)
{
    int half = GRAPH_WIDTH / 2;
    int bar_len = (int)roundf((value / scale) * half);
    if (bar_len > half) {
        bar_len = half;
    }
    if (bar_len < -half) {
        bar_len = -half;
    }

    int pos = half;
    if (bar_len >= 0) {
        int right = bar_len;
        int left = 0;
        int i = 0;
        for (; i < pos; ++i) {
            out[i] = ' ';
        }
        out[i++] = '|';
        for (int j = 0; j < right && i < (int)out_size - 1; ++j) {
            out[i++] = '+';
        }
        while (i < (int)out_size - 1) {
            out[i++] = ' ';
        }
        out[i] = '\0';
    } else {
        int left = -bar_len;
        int i = 0;
        for (; i < pos - left; ++i) {
            out[i] = ' ';
        }
        for (int j = 0; j < left && i < (int)out_size - 1; ++j) {
            out[i++] = '-';
        }
        out[i++] = '|';
        while (i < (int)out_size - 1) {
            out[i++] = ' ';
        }
        out[i] = '\0';
    }
}

#ifdef _WIN32
static HANDLE open_serial(const char *port_name, int baud)
{
    char device_name[32];
    if (strncmp(port_name, "COM", 3) == 0 && atoi(port_name + 3) > 9) {
        snprintf(device_name, sizeof(device_name), "\\\\.\\%s", port_name);
    } else {
        snprintf(device_name, sizeof(device_name), "%s", port_name);
    }

    HANDLE h = CreateFileA(device_name,
                           GENERIC_READ | GENERIC_WRITE,
                           0,
                           NULL,
                           OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL,
                           NULL);
    if (h == INVALID_HANDLE_VALUE) {
        fprintf(stderr, "Failed to open %s: %lu\n", device_name, GetLastError());
        return INVALID_HANDLE_VALUE;
    }

    DCB dcb = {0};
    dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(h, &dcb)) {
        fprintf(stderr, "GetCommState failed: %lu\n", GetLastError());
        CloseHandle(h);
        return INVALID_HANDLE_VALUE;
    }

    dcb.BaudRate = baud;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fDtrControl = DTR_CONTROL_DISABLE;
    dcb.fRtsControl = RTS_CONTROL_DISABLE;

    if (!SetCommState(h, &dcb)) {
        fprintf(stderr, "SetCommState failed: %lu\n", GetLastError());
        CloseHandle(h);
        return INVALID_HANDLE_VALUE;
    }

    COMMTIMEOUTS timeouts = {0};
    timeouts.ReadIntervalTimeout = 50;
    timeouts.ReadTotalTimeoutMultiplier = 10;
    timeouts.ReadTotalTimeoutConstant = 1000;
    timeouts.WriteTotalTimeoutMultiplier = 10;
    timeouts.WriteTotalTimeoutConstant = 1000;
    SetCommTimeouts(h, &timeouts);

    return h;

}

static int read_serial(HANDLE h, char *buf, int bufsize)
{
    DWORD bytes_read = 0;
    if (!ReadFile(h, buf, bufsize, &bytes_read, NULL)) {
        return -1;
    }
    return (int)bytes_read;
}

#else
static int open_serial(const char *port_name, int baud)
{
    int fd = open(port_name, O_RDWR | O_NOCTTY | O_SYNC);
    if (fd < 0) {
        perror("open");
        return -1;
    }

    struct termios tty;
    if (tcgetattr(fd, &tty) != 0) {
        perror("tcgetattr");
        close(fd);
        return -1;
    }

    cfsetospeed(&tty, baud);
    cfsetispeed(&tty, baud);

    tty.c_cflag = (tty.c_cflag & ~CSIZE) | CS8;
    tty.c_iflag &= ~IGNBRK;
    tty.c_lflag = 0;
    tty.c_oflag = 0;
    tty.c_cc[VMIN] = 1;
    tty.c_cc[VTIME] = 1;
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    tty.c_cflag |= (CLOCAL | CREAD);
    tty.c_cflag &= ~(PARENB | PARODD);
    tty.c_cflag &= ~CSTOPB;
    tty.c_cflag &= ~CRTSCTS;

    if (tcsetattr(fd, TCSANOW, &tty) != 0) {
        perror("tcsetattr");
        close(fd);
        return -1;
    }

    return fd;
}

static int read_serial(int fd, char *buf, int bufsize)
{
    int n = (int)read(fd, buf, bufsize);
    if (n < 0) {
        perror("read");
    }
    return n;
}
#endif

int main(int argc, char **argv)
{
    const char *port = DEFAULT_PORT;
    int baud = DEFAULT_BAUD;

    if (argc >= 2) {
        port = argv[1];
    }
    if (argc >= 3) {
        baud = atoi(argv[2]);
        if (baud <= 0) {
            fprintf(stderr, "Invalid baud rate: %s\n", argv[2]);
            return 1;
        }
    }

#ifdef _WIN32
    HANDLE handle = open_serial(port, baud);
    if (handle == INVALID_HANDLE_VALUE) {
        return 1;
    }
#else
    int handle = open_serial(port, baud);
    if (handle < 0) {
        return 1;
    }
#endif

    char line[LINE_BUF_SIZE];
    size_t idx = 0;

    while (true) {
        char c;
        int n = read_serial(handle, &c, 1);
        if (n <= 0) {
            continue;
        }

        if (c == '\r') {
            continue;
        }

        if (c == '\n' || idx >= sizeof(line) - 1) {
            line[idx] = '\0';
            idx = 0;
            if (line[0] == '\0') {
                continue;
            }

            float ax, ay, az, gx, gy, gz;
            int matched = sscanf(line,
                                 "accel: %f, %f, %f; gyro: %f, %f, %f",
                                 &ax, &ay, &az, &gx, &gy, &gz);
            if (matched == 6) {
                char ax_bar[GRAPH_WIDTH + 1];
                char ay_bar[GRAPH_WIDTH + 1];
                char az_bar[GRAPH_WIDTH + 1];
                char gx_bar[GRAPH_WIDTH + 1];
                char gy_bar[GRAPH_WIDTH + 1];
                char gz_bar[GRAPH_WIDTH + 1];

                draw_bar(ax, 4.0f, ax_bar, sizeof(ax_bar));
                draw_bar(ay, 4.0f, ay_bar, sizeof(ay_bar));
                draw_bar(az, 4.0f, az_bar, sizeof(az_bar));
                draw_bar(gx, 500.0f, gx_bar, sizeof(gx_bar));
                draw_bar(gy, 500.0f, gy_bar, sizeof(gy_bar));
                draw_bar(gz, 500.0f, gz_bar, sizeof(gz_bar));

                printf("\033[2J\033[H");  // Clear screen, move cursor to top
                printf("%s\n", ax_bar);
                printf("%s\n", ay_bar);
                printf("%s\n", az_bar);
                printf("%s\n", gx_bar);
                printf("%s\n", gy_bar);
                printf("%s\n", gz_bar);
            }
            continue;
        }

        line[idx++] = c;
    }

    return 0;
}
