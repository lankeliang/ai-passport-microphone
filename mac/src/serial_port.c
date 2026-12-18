#include "serial_port.h"

#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <poll.h>
#include <stdint.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static uint64_t serial_now_ms(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return 0;
    }
    return (uint64_t)now.tv_sec * 1000u + (uint64_t)now.tv_nsec / 1000000u;
}

static void serial_append_glob(serial_candidates_t *candidates, const char *pattern) {
    glob_t matches;
    memset(&matches, 0, sizeof(matches));
    int result = glob(pattern, 0, NULL, &matches);
    if (result == 0) {
        for (size_t i = 0; i < matches.gl_pathc && candidates->count < SERIAL_MAX_CANDIDATES; ++i) {
            const char *path = matches.gl_pathv[i];
            if (strlen(path) >= PATH_MAX) {
                continue;
            }
            int duplicate = 0;
            for (size_t j = 0; j < candidates->count; ++j) {
                if (strcmp(candidates->paths[j], path) == 0) {
                    duplicate = 1;
                    break;
                }
            }
            if (!duplicate) {
                memcpy(candidates->paths[candidates->count], path, strlen(path) + 1);
                ++candidates->count;
            }
        }
    }
    globfree(&matches);
}

void serial_discover(serial_candidates_t *candidates) {
    if (candidates == NULL) {
        return;
    }
    memset(candidates, 0, sizeof(*candidates));
    serial_append_glob(candidates, "/dev/cu.usbmodem*");
    serial_append_glob(candidates, "/dev/cu.usbserial*");
}

int serial_open(const char *path, serial_port_t *port) {
    if (port == NULL) {
        errno = EINVAL;
        return -1;
    }
    port->fd = -1;
    if (path == NULL || path[0] == '\0') {
        errno = EINVAL;
        return -1;
    }

    int fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        return -1;
    }

    struct termios options;
    if (tcgetattr(fd, &options) != 0) {
        int saved_errno = errno;
        close(fd);
        errno = saved_errno;
        return -1;
    }

    cfmakeraw(&options);
    options.c_cflag &= ~(tcflag_t)(CSIZE | PARENB | CSTOPB);
    options.c_cflag |= (tcflag_t)(CS8 | CREAD | CLOCAL);
    options.c_iflag &= ~(tcflag_t)(IXON | IXOFF | IXANY | INPCK | ISTRIP);
    options.c_cc[VMIN] = 0;
    options.c_cc[VTIME] = 0;
    if (cfsetispeed(&options, B115200) != 0 ||
        cfsetospeed(&options, B115200) != 0 ||
        tcsetattr(fd, TCSANOW, &options) != 0) {
        int saved_errno = errno;
        close(fd);
        errno = saved_errno;
        return -1;
    }
    if (tcflush(fd, TCIOFLUSH) != 0) {
        int saved_errno = errno;
        close(fd);
        errno = saved_errno;
        return -1;
    }

    port->fd = fd;
    return 0;
}

void serial_close(serial_port_t *port) {
    if (port == NULL) {
        return;
    }
    if (port->fd >= 0) {
        close(port->fd);
    }
    port->fd = -1;
}

int serial_flush_input(serial_port_t *port) {
    if (port == NULL || port->fd < 0) {
        errno = EINVAL;
        return -1;
    }
    return tcflush(port->fd, TCIFLUSH);
}

ssize_t serial_read_some(serial_port_t *port, void *buffer, size_t capacity,
                         int timeout_ms, const volatile sig_atomic_t *stop) {
    if (port == NULL || port->fd < 0 || buffer == NULL || capacity == 0) {
        errno = EINVAL;
        return -1;
    }
    if (stop != NULL && *stop) {
        return 0;
    }

    struct pollfd descriptor;
    memset(&descriptor, 0, sizeof(descriptor));
    descriptor.fd = port->fd;
    descriptor.events = POLLIN;

    int ready = poll(&descriptor, 1, timeout_ms);
    if (ready < 0) {
        if (errno == EINTR) {
            return 0;
        }
        return -1;
    }
    if (ready == 0) {
        return 0;
    }

    if ((descriptor.revents & POLLIN) != 0) {
        ssize_t count = read(port->fd, buffer, capacity);
        if (count > 0) {
            return count;
        }
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            return 0;
        }
        if (count == 0) {
            errno = EPIPE;
        }
        return -1;
    }

    if ((descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
        errno = EPIPE;
        return -1;
    }
    return 0;
}

int serial_write_all(serial_port_t *port, const void *buffer, size_t length,
                     int timeout_ms, const volatile sig_atomic_t *stop) {
    if (port == NULL || port->fd < 0 || (buffer == NULL && length != 0)) {
        errno = EINVAL;
        return -1;
    }
    if (length == 0) {
        return 0;
    }

    const uint8_t *bytes = (const uint8_t *)buffer;
    size_t written = 0;
    uint64_t deadline = serial_now_ms() + (uint64_t)timeout_ms;
    while (written < length) {
        if (stop != NULL && *stop) {
            errno = EINTR;
            return -1;
        }

        struct pollfd descriptor;
        memset(&descriptor, 0, sizeof(descriptor));
        descriptor.fd = port->fd;
        descriptor.events = POLLOUT;

        uint64_t now = serial_now_ms();
        int remaining = now < deadline ? (int)(deadline - now) : 0;
        int ready = poll(&descriptor, 1, remaining);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (ready == 0) {
            errno = ETIMEDOUT;
            return -1;
        }
        if ((descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
            errno = EPIPE;
            return -1;
        }
        if ((descriptor.revents & POLLOUT) == 0) {
            continue;
        }

        ssize_t count = write(port->fd, bytes + written, length - written);
        if (count > 0) {
            written += (size_t)count;
            continue;
        }
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            continue;
        }
        if (count == 0) {
            errno = EPIPE;
        }
        return -1;
    }
    return 0;
}
