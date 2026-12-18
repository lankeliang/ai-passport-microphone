#ifndef AI_PASSPORT_SERIAL_PORT_H
#define AI_PASSPORT_SERIAL_PORT_H

#include <limits.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define SERIAL_MAX_CANDIDATES 32u

typedef struct {
    char paths[SERIAL_MAX_CANDIDATES][PATH_MAX];
    size_t count;
} serial_candidates_t;

typedef struct {
    int fd;
} serial_port_t;

/* Enumerate /dev/cu.usbmodem* then /dev/cu.usbserial* in sorted order. */
void serial_discover(serial_candidates_t *candidates);

/*
 * Open and configure raw 115200 8N1 without modem control. The descriptor is
 * kept non-blocking so all waits go through poll() and remain interruptible.
 * Returns 0 on success, -1 with errno set on failure.
 */
int serial_open(const char *path, serial_port_t *port);
void serial_close(serial_port_t *port);

/* Discard bytes already received by the kernel; returns 0 or -1/errno. */
int serial_flush_input(serial_port_t *port);

/*
 * Wait up to timeout_ms for input and return a read() result. 0 means timeout
 * (or an interrupted wait), -1 means the port is gone or errored.
 */
ssize_t serial_read_some(serial_port_t *port, void *buffer, size_t capacity,
                         int timeout_ms, const volatile sig_atomic_t *stop);

/* Write all bytes before timeout_ms. Returns 0, or -1 with errno set. */
int serial_write_all(serial_port_t *port, const void *buffer, size_t length,
                     int timeout_ms, const volatile sig_atomic_t *stop);

#endif
