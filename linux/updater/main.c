#define _POSIX_C_SOURCE 200809L
#include "store.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t stopping;
static void stopped(int sig)
{
    (void)sig;
    stopping = 1;
}
static int read_bytes(int fd, unsigned char *data, size_t n, int timeout)
{
    struct pollfd p;
    ssize_t received;
    int rc;
    p.fd = fd;
    p.events = POLLIN;
    p.revents = 0;
    while (n && !stopping)
    {
        rc = poll(&p, 1, timeout);
        if (rc < 0 && errno == EINTR)
            continue;
        if (rc <= 0 || !(p.revents & POLLIN))
            return -1;
        received = read(fd, data, n);
        if (received < 0 && errno == EINTR)
            continue;
        if (received <= 0)
            return -1;
        data += received;
        n -= (size_t)received;
    }
    return n ? -1 : 0;
}
static int receive_frame(int fd, unsigned char *frame)
{
    unsigned int matched = 0;
    unsigned char ch;
    size_t length;
    while (!stopping)
    {
        if (read_bytes(fd, &ch, 1, 200) != 0)
            return -1;
        if (ch == (unsigned char)"NUA1"[matched])
            ++matched;
        else
            matched = ch == 'N' ? 1u : 0u;
        if (matched == 4)
            break;
    }
    memcpy(frame, "NUA1", 4);
    if (read_bytes(fd, frame + 4, NU_HEADER - 4, 2000) != 0)
        return -1;
    length = (size_t)frame[6] + ((size_t)frame[7] << 8);
    if (length > NU_CHUNK || read_bytes(fd, frame + NU_HEADER, length, 2000) != 0)
        return -1;
    return nu_decode(frame, NU_HEADER + length);
}
static int reply(int fd, unsigned char op, unsigned char status, uint32_t sequence, uint32_t offset,
                 const char *message)
{
    unsigned char frame[NU_HEADER + NU_CHUNK];
    size_t n = nu_encode(frame, (unsigned char)(op | 0x80u), status, sequence, offset,
                         (const unsigned char *)message, strlen(message));
    const unsigned char *p = frame;
    ssize_t sent;
    while (n && !stopping)
    {
        sent = write(fd, p, n);
        if (sent < 0 && errno == EINTR)
            continue;
        if (sent <= 0)
            return -1;
        p += sent;
        n -= (size_t)sent;
    }
    return n ? -1 : 0;
}
static int port_open(const char *path, struct termios *saved)
{
    int fd = open(path, O_RDWR | O_NOCTTY | O_CLOEXEC);
    struct termios t;
    if (fd < 0)
        return -1;
    if (ioctl(fd, TIOCEXCL) != 0 || tcgetattr(fd, saved) != 0)
    {
        close(fd);
        return -1;
    }
    t = *saved;
    t.c_iflag = 0;
    t.c_oflag = 0;
    t.c_lflag = 0;
    t.c_cflag = CS8 | CREAD | CLOCAL;
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    if (cfsetispeed(&t, B115200) != 0 || cfsetospeed(&t, B115200) != 0 ||
        tcsetattr(fd, TCSANOW, &t) != 0)
    {
        close(fd);
        return -1;
    }
    tcflush(fd, TCIOFLUSH);
    return fd;
}
int main(int argc, char **argv)
{
    const char *device = "/dev/ttyS4", *root = "/mnt/mtdblock3/rgb-host", *seed = NULL;
    char lock_path[NU_PATH], current[65], previous[65], message[320];
    unsigned char frame[NU_HEADER + NU_CHUNK];
    NU_STORE store;
    struct termios saved;
    struct timespec activity, now;
    uint32_t sequence, offset;
    unsigned int op, length;
    int index, fd, lock_fd, status;
    for (index = 1; index < argc; ++index)
    {
        if (!strcmp(argv[index], "--help"))
        {
            puts("nu_uart_updated [--device /dev/ttyS4] [--root DIR] [--seed ARM_ELF]\n115200 8N1; "
                 "foreground service. Updates m032_rgb_usb only.");
            return 0;
        }
        if (index + 1 >= argc)
        {
            fprintf(stderr, "Missing option value.\n");
            return 2;
        }
        if (!strcmp(argv[index], "--device"))
            device = argv[++index];
        else if (!strcmp(argv[index], "--root"))
            root = argv[++index];
        else if (!strcmp(argv[index], "--seed"))
            seed = argv[++index];
        else
        {
            fprintf(stderr, "Unknown option.\n");
            return 2;
        }
    }
    if (nu_store_init(&store, root) != 0)
    {
        perror("update store");
        return 1;
    }
    if (snprintf(lock_path, sizeof(lock_path), "%s/.updater.lock", root) >= (int)sizeof(lock_path))
        return 1;
    lock_fd = open(lock_path, O_RDWR | O_CREAT | O_NOFOLLOW, 0600);
    if (lock_fd < 0 || flock(lock_fd, LOCK_EX | LOCK_NB) != 0)
    {
        perror("updater already running or lock failed");
        return 1;
    }
    if (nu_store_recover(&store) != 0)
    {
        fprintf(
            stderr,
            "Transfer journal identity invalid; existing files preserved for manual recovery.\n");
        close(lock_fd);
        return 1;
    }
    if (seed && nu_store_seed(&store, seed) != 0)
    {
        fprintf(stderr, "Factory seed/state verification failed; existing state preserved.\n");
        close(lock_fd);
        return 1;
    }
    fd = port_open(device, &saved);
    if (fd < 0)
    {
        perror("UART open/configure");
        nu_store_abort(&store);
        close(lock_fd);
        return 1;
    }
    signal(SIGINT, stopped);
    signal(SIGTERM, stopped);
    clock_gettime(CLOCK_MONOTONIC, &activity);
    fprintf(stderr, "nu_uart_updated protocol1: %s 115200 8N1, store=%s\n", device, root);
    while (!stopping)
    {
        if (receive_frame(fd, frame) != 0)
        {
            clock_gettime(CLOCK_MONOTONIC, &now);
            if (store.fd >= 0 && now.tv_sec - activity.tv_sec >= 15)
                nu_store_abort(&store);
            continue;
        }
        clock_gettime(CLOCK_MONOTONIC, &activity);
        op = frame[4];
        length = (unsigned int)frame[6] + ((unsigned int)frame[7] << 8);
        sequence = nu_get32(frame + 8);
        offset = nu_get32(frame + 12);
        status = NU_BAD_REQUEST;
        strcpy(message, "Invalid request");
        if (frame[5] != 0 || op >= 0x80)
            continue;
        if (op == NU_HELLO && length == 0)
        {
            if (nu_store_state(&store, current, previous) == 0)
            {
                snprintf(message, sizeof(message),
                         "NUAPP1;machine=%u;class=%u;active=%s;previous=%s;max=%u",
                         (unsigned int)store.host_elf[18] + ((unsigned int)store.host_elf[19] << 8),
                         store.host_elf[4], current, previous, NU_MAX_FILE);
                status = NU_OK;
            }
            else
            {
                strcpy(message, "Stored state invalid; manual recovery required");
                status = NU_STATE_ERROR;
            }
        }
        else if (op == NU_BEGIN && length == 36)
        {
            status = nu_store_begin(&store, nu_get32(frame + NU_HEADER), frame + NU_HEADER + 4);
            strcpy(message,
                   status == NU_OK ? "Receiving" : "BEGIN rejected; check size/free space/storage");
        }
        else if (op == NU_DATA)
        {
            status = nu_store_data(&store, offset, frame + NU_HEADER, length);
            strcpy(message, status == NU_OK ? "Chunk accepted" : "Chunk rejected");
        }
        else if (op == NU_COMMIT && length == 0 && offset == store.size)
        {
            status = nu_store_commit(&store);
            if (status == NU_OK)
                snprintf(message, sizeof(message),
                         "Installed SHA256=%s; next launch uses this version", store.wanted);
            else
                strcpy(message, "Commit not confirmed; query active SHA before retry");
        }
        else if (op == NU_ABORT && length == 0)
        {
            nu_store_abort(&store);
            status = NU_OK;
            strcpy(message, "Uncommitted transfer discarded");
        }
        else if (op == NU_ROLLBACK && length == 0)
        {
            status = nu_store_rollback(&store);
            strcpy(message, status == NU_OK ? "Previous version selected; effective on next launch"
                                            : "Rollback rejected");
        }
        if (reply(fd, (unsigned char)op, (unsigned char)status, sequence, store.received,
                  message) != 0)
            break;
    }
    nu_store_abort(&store);
    tcsetattr(fd, TCSANOW, &saved);
    ioctl(fd, TIOCNXCL);
    close(fd);
    close(lock_fd);
    return 0;
}
