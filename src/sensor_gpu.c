/* Experimental, read-only iMana chip interface. No fan commands. */
#define _POSIX_C_SOURCE 200809L
#include "heartbeat.h"
#include "file_metadata.h"
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>
#define EXPORT __attribute__((visibility("default")))
#define INVALID 0x8000
#ifndef HEARTBEAT_PATH
#define HEARTBEAT_PATH "/tmp/imana-gpu-thermal.v1"
#endif
#ifndef UUID_PATH
#define UUID_PATH "/data/imana-gpu-thermal/gpu.uuid"
#endif
static imgt_tracker tracker;
static char expected_uuid[IMGT_UUID_LEN+1];
static volatile int locked;

/* Never block a concurrent vendor callback. */
static int enter(void) { return __sync_lock_test_and_set(&locked, 1) == 0; }
static void leave(void) { __sync_lock_release(&locked); }
static int bounded_read(const char *path, char *buf, size_t max, size_t *n, int type) {
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return 0;
    unsigned mode, uid;
    if (imgt_file_metadata(fd, &mode, &uid) || !S_ISREG(mode) ||
        (type == 1 && (mode & 077)) ||
        (type == 2 && (uid != 0 || (mode & 022)))) {
        close(fd);
        return 0;
    }
    size_t off = 0;
    while (off < max) {
        ssize_t got = read(fd, buf + off, max - off);
        if (got < 0 && errno == EINTR) continue;
        if (got < 0) { close(fd); return 0; }
        if (!got) break;
        off += (size_t)got;
    }
    close(fd);
    if (off == max) return 0;
    *n = off;
    return 1;
}
static int uptime_seconds(uint64_t *out) {
    char buf[128];
    size_t n, i = 0;
    uint64_t val = 0;
    if (!bounded_read("/proc/uptime", buf, sizeof buf, &n, 0)) return 0;
    while (i < n && buf[i] >= '0' && buf[i] <= '9') {
        unsigned d = (unsigned)(buf[i++] - '0');
        if (val > (UINT64_MAX - d) / 10) return 0;
        val = val * 10 + d;
    }
    if (!i || i >= n || buf[i] != '.') return 0;
    *out = val;
    return 1;
}
static int load_uuid(void) {
    char buf[IMGT_UUID_LEN+3];
    size_t n;
    if (!bounded_read(UUID_PATH, buf, sizeof buf, &n, 2)) return 0;
    if (n && buf[n-1] == '\n') --n;
    if (!imgt_uuid_valid(buf, n)) return 0;
    memcpy(expected_uuid, buf, n);
    expected_uuid[n] = 0;
    return 1;
}
EXPORT int chip_sm_init(void *chip) {
    (void)chip;
    if (!enter()) return -1;
    memset(&tracker, 0, sizeof tracker);
    expected_uuid[0] = 0;
    (void)load_uuid();
    leave();
    return 0;
}
EXPORT int chip_sm_test(void *chip) {
    (void)chip;
    /* Driver self-test only; a live sample is checked in read(). */
    return 0;
}
EXPORT int chip_sm_read(void *chip, int function, int offset) {
    if (!chip || function != 0 || offset != 0 || !enter()) return INVALID;
    char line[IMGT_MAX+1];
    size_t n;
    uint64_t now;
    unsigned temp;
    imgt_sample s;
    int result = INVALID;
    if (!expected_uuid[0] || !uptime_seconds(&now)) {
        memset(&tracker, 0, sizeof tracker);
    } else {
        int ok = bounded_read(HEARTBEAT_PATH, line, sizeof line, &n, 1) &&
                 imgt_parse(line, n, &s);
        if (imgt_observe(&tracker, ok ? &s : NULL, expected_uuid, now, &temp))
            result = (int)temp;
    }
    leave();
    return result;
}
EXPORT int chip_sm_get_event(void *chip, int a, int b, int c) {
    (void)chip; (void)a; (void)b; (void)c;
    return -1;
}
EXPORT int chip_sm_get_status(void *chip, int a) {
    (void)chip; (void)a;
    return 0;
}
EXPORT int chip_sm_set_status(void *chip, unsigned char a) {
    (void)chip; (void)a;
    return 0;
}
