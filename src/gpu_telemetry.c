#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE
#include <dlfcn.h>
#include <libssh2.h>
#include <libssh2_sftp.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define TARGET "/tmp/imana-gpu-thermal.v1"
typedef void *gpu_handle;
typedef struct { unsigned gpu, memory; } gpu_util;
typedef struct {
    void *library;
    int (*init)(void);
    int (*shutdown)(void);
    int (*handle)(unsigned, gpu_handle *);
    int (*uuid)(gpu_handle, char *, unsigned);
    int (*temperature)(gpu_handle, unsigned, unsigned *);
    int (*power)(gpu_handle, unsigned *);
    int (*utilization)(gpu_handle, gpu_util *);
    int (*clock)(gpu_handle, unsigned, unsigned *);
    int (*pstate)(gpu_handle, unsigned *);
} nvml_api;
typedef struct {
    const char *host, *user, *pin, *key, *pubkey, *password_file;
    unsigned gpu, interval, count;
    int ram_confirmed;
} options;
typedef struct {
    int fd, initialized;
    LIBSSH2_SESSION *session;
    LIBSSH2_SFTP *sftp;
} transport;
static volatile sig_atomic_t stopping;
static void stop_handler(int sig) { (void)sig; stopping = 1; }

static int number(const char *s, unsigned limit, unsigned *out) {
    char *end;
    if (!s[0] || s[0] == '-') return -1;
    errno = 0;
    unsigned long n = strtoul(s, &end, 10);
    if (errno || *end || n > limit) return -1;
    *out = (unsigned)n;
    return 0;
}
static int hexchar(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static int parse_pin(const char *s, unsigned char out[32]) {
    if (!s || strlen(s) != 64) return -1;
    for (unsigned i = 0; i < 32; ++i) {
        int a = hexchar(s[i*2]), b = hexchar(s[i*2+1]);
        if (a < 0 || b < 0) return -1;
        out[i] = (unsigned char)((a << 4) | b);
    }
    return 0;
}
static void usage(void) {
    puts("gpu-telemetry [--gpu INDEX] [--interval SECONDS] [--count N]\n"
         "  [--host HOST --user USER --hostkey-sha256 HEX64 --ram-confirmed\n"
         "   (--password-file FILE | --key PRIVATE_KEY [--pubkey PUBLIC_KEY])]\n"
         "Local stdout by default. No fan control; upload is experimental.");
}
static int parse(int argc, char **argv, options *o) {
    o->interval = 2;
    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (!strcmp(arg, "--help")) return 1;
        if (!strcmp(arg, "--ram-confirmed")) { o->ram_confirmed = 1; continue; }
        if (++i >= argc) return -1;
        const char *v = argv[i];
        if (!strcmp(arg, "--gpu")) { if (number(v, 1024, &o->gpu)) return -1; }
        else if (!strcmp(arg, "--count")) { if (number(v, UINT32_MAX, &o->count)) return -1; }
        else if (!strcmp(arg, "--interval")) { if (number(v, 3600, &o->interval) || !o->interval) return -1; }
        else if (!strcmp(arg, "--host")) o->host = v;
        else if (!strcmp(arg, "--user")) o->user = v;
        else if (!strcmp(arg, "--hostkey-sha256")) o->pin = v;
        else if (!strcmp(arg, "--key")) o->key = v;
        else if (!strcmp(arg, "--pubkey")) o->pubkey = v;
        else if (!strcmp(arg, "--password-file")) o->password_file = v;
        else return -1;
    }
    if (o->host) {
        unsigned char hash[32];
        if (!*o->host || !o->user || !*o->user || !o->ram_confirmed ||
            parse_pin(o->pin, hash) || (!!o->key == !!o->password_file) ||
            (o->pubkey && !o->key)) return -1;
    } else if (o->user || o->pin || o->key || o->pubkey || o->password_file || o->ram_confirmed) return -1;
    return 0;
}
static int load_nvml(nvml_api *a) {
    a->library = dlopen("libnvidia-ml.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!a->library) { fprintf(stderr, "NVML: %s\n", dlerror()); return -1; }
#define LOAD(member, name) do { \
    a->member = (__typeof__(a->member))dlsym(a->library, name); \
    if (!a->member) { fprintf(stderr, "NVML missing %s\n", name); return -1; } \
} while (0)
    LOAD(init, "nvmlInit_v2");
    LOAD(shutdown, "nvmlShutdown");
    LOAD(handle, "nvmlDeviceGetHandleByIndex_v2");
    LOAD(uuid, "nvmlDeviceGetUUID");
    LOAD(temperature, "nvmlDeviceGetTemperature");
    LOAD(power, "nvmlDeviceGetPowerUsage");
    LOAD(utilization, "nvmlDeviceGetUtilizationRates");
    LOAD(clock, "nvmlDeviceGetClockInfo");
    LOAD(pstate, "nvmlDeviceGetPerformanceState");
#undef LOAD
    return 0;
}
static int random_session(char out[33]) {
    unsigned char b[16];
    size_t off = 0;
    while (off < sizeof b) {
        ssize_t n = getrandom(b + off, sizeof b - off, 0);
        if (n < 0 && errno == EINTR && !stopping) continue;
        if (n <= 0) return -1;
        off += (size_t)n;
    }
    const char *hex = "0123456789abcdef";
    for (unsigned i = 0; i < sizeof b; ++i) {
        out[2*i] = hex[b[i] >> 4];
        out[2*i+1] = hex[b[i] & 15];
    }
    out[32] = 0;
    return 0;
}
static int connect_host(const char *host) {
    struct addrinfo hints = {0}, *list = NULL;
    hints.ai_socktype = SOCK_STREAM;
    int rc = getaddrinfo(host, "22", &hints, &list);
    if (rc) { fprintf(stderr, "DNS: %s\n", gai_strerror(rc)); return -1; }
    int fd = -1;
    for (struct addrinfo *p = list; p && !stopping; p = p->ai_next) {
        fd = socket(p->ai_family, p->ai_socktype | SOCK_CLOEXEC, p->ai_protocol);
        if (fd < 0) continue;
        int flags = fcntl(fd, F_GETFL);
        if (flags >= 0 && !fcntl(fd, F_SETFL, flags | O_NONBLOCK)) {
            rc = connect(fd, p->ai_addr, p->ai_addrlen);
            if (rc < 0 && errno == EINPROGRESS) {
                struct pollfd pollfd = { .fd = fd, .events = POLLOUT };
                int err = 0;
                socklen_t len = sizeof err;
                rc = poll(&pollfd, 1, 5000);
                rc = rc > 0 && !getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) && err == 0 ? 0 : -1;
            }
            if (!rc && !fcntl(fd, F_SETFL, flags)) break;
        }
        close(fd);
        fd = -1;
    }
    freeaddrinfo(list);
    return fd;
}
static void erase(char *s, size_t n) {
    volatile char *p = s;
    while (n--) *p++ = 0;
}
/* systemd LoadCredential can grant a named user ACL, whose mask appears as
 * group-read in st_mode. Accept that only for the service's own credential.
 * Arbitrary password files retain the original strict 0600/0400 rule. */
static int managed_credential(const char *path) {
    const char *dir = getenv("CREDENTIALS_DIRECTORY");
    const char prefix[] = "/run/credentials/";
    if (!dir || strncmp(dir, prefix, sizeof prefix - 1)) return 0;
    const char *unit = dir + sizeof prefix - 1;
    if (!*unit || strchr(unit, '/') || !strcmp(unit, ".") || !strcmp(unit, "..")) return 0;
    size_t n = strlen(dir);
    return !strncmp(path, dir, n) && !strcmp(path + n, "/bmc-password");
}
static int password_mode_ok(const char *path, const struct stat *st) {
    if (!S_ISREG(st->st_mode) || (st->st_uid != geteuid() && st->st_uid != 0) ||
        st->st_size <= 0 || st->st_size > 512) return 0;
    if (!(st->st_mode & 077)) return 1;
    /* Root-owned, read-only credential with ACL mask read. */
    return managed_credential(path) && st->st_uid == 0 &&
           (st->st_mode & 0777) == 0440;
}
static int password_read(const char *path, char out[513]) {
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) {
        fprintf(stderr, "Credential open failed: %s\n", strerror(errno));
        return -1;
    }
    struct stat st;
    if (fstat(fd, &st)) {
        fprintf(stderr, "Credential stat failed: %s\n", strerror(errno));
        close(fd);
        return -1;
    }
    if (!password_mode_ok(path, &st)) {
        fprintf(stderr, "Credential metadata rejected: mode=%04o owner=%lu service_uid=%lu managed=%d\n",
                (unsigned)(st.st_mode & 07777), (unsigned long)st.st_uid,
                (unsigned long)geteuid(), managed_credential(path));
        close(fd);
        return -1;
    }
    size_t off = 0;
    while (off < (size_t)st.st_size) {
        ssize_t n = read(fd, out + off, (size_t)st.st_size - off);
        if (n < 0 && errno == EINTR && !stopping) continue;
        if (n <= 0) { close(fd); return -1; }
        off += (size_t)n;
    }
    close(fd);
    while (off && (out[off-1] == '\r' || out[off-1] == '\n')) --off;
    if (!off || memchr(out, 0, off)) return -1;
    out[off] = 0;
    return 0;
}
static void disconnect_transport(transport *t) {
    if (t->sftp) libssh2_sftp_shutdown(t->sftp);
    if (t->session) {
        libssh2_session_disconnect(t->session, "telemetry stopped");
        libssh2_session_free(t->session);
    }
    if (t->fd >= 0) close(t->fd);
    if (t->initialized) libssh2_exit();
}
static int open_transport(transport *t, const options *o) {
    unsigned char expected[32];
    if (parse_pin(o->pin, expected) || libssh2_init(0)) return -1;
    t->initialized = 1;
    t->fd = connect_host(o->host);
    if (t->fd < 0) { fputs("SSH connection failed\n", stderr); return -1; }
    t->session = libssh2_session_init();
    if (!t->session) return -1;
    libssh2_session_set_blocking(t->session, 1);
    libssh2_session_set_timeout(t->session, 5000);
    if (libssh2_session_handshake(t->session, t->fd)) {
        fputs("SSH handshake failed (check legacy-server compatibility)\n", stderr);
        return -1;
    }
    const char *actual = libssh2_hostkey_hash(t->session, LIBSSH2_HOSTKEY_HASH_SHA256);
    if (!actual || memcmp(actual, expected, 32)) {
        fputs("SSH host key mismatch; refusing authentication\n", stderr);
        return -1;
    }
    int rc;
    if (o->key) {
        rc = libssh2_userauth_publickey_fromfile(t->session, o->user, o->pubkey, o->key, NULL);
    } else {
        char password[513] = {0};
        if (password_read(o->password_file, password)) {
            erase(password, sizeof password);
            fputs("Unreadable or insecure password file\n", stderr);
            return -1;
        }
        rc = libssh2_userauth_password(t->session, o->user, password);
        erase(password, sizeof password);
    }
    if (rc) { fputs("SSH authentication failed\n", stderr); return -1; }
    t->sftp = libssh2_sftp_init(t->session);
    if (!t->sftp) { fputs("SFTP initialization failed\n", stderr); return -1; }
    return 0;
}
static void upload_error(transport *t, const char *stage, int rc) {
    char *msg = NULL;
    int len = 0;
    int err = libssh2_session_last_error(t->session, &msg, &len, 0);
    fprintf(stderr, "SFTP %s failed: rc=%d ssh=%d status=%lu%s%.*s\n",
            stage, rc, err, libssh2_sftp_last_error(t->sftp),
            msg && len > 0 ? " message=" : "", msg && len > 0 ? len : 0, msg ? msg : "");
}
static int atomic_rename(transport *t, const char *tmp) {
    /* SFTP v3 standard RENAME cannot request replacement. OpenSSH's
     * posix-rename extension provides atomic replacement instead.
     * Resolve at runtime so older libssh2 builds remain usable. */
    typedef int (*posix_rename_fn)(LIBSSH2_SFTP *, const char *, size_t,
                                   const char *, size_t);
    posix_rename_fn rename_posix = (posix_rename_fn)dlsym(RTLD_DEFAULT, "libssh2_sftp_posix_rename_ex");
    if (rename_posix) {
        int rc = rename_posix(t->sftp, tmp, strlen(tmp), TARGET, strlen(TARGET));
        if (!rc) return 0;
        if (rc != LIBSSH2_ERROR_SFTP_PROTOCOL ||
            libssh2_sftp_last_error(t->sftp) != LIBSSH2_FX_OP_UNSUPPORTED) {
            upload_error(t, "POSIX rename", rc);
            return -1;
        }
    }
    /* Legacy servers may implement overwrite via their standard rename.
     * Never delete the destination, and never truncate it in place. */
    int rc = libssh2_sftp_rename(t->sftp, tmp, TARGET);
    if (rc) upload_error(t, "standard rename (POSIX extension unavailable)", rc);
    return rc;
}
static int upload(transport *t, const char *session_id, const char *line, size_t len) {
    char tmp[128];
    int count = snprintf(tmp, sizeof tmp, TARGET ".%s.tmp", session_id);
    if (count < 0 || (size_t)count >= sizeof tmp) return -1;
    LIBSSH2_SFTP_HANDLE *h = libssh2_sftp_open(t->sftp, tmp,
        LIBSSH2_FXF_WRITE | LIBSSH2_FXF_CREAT | LIBSSH2_FXF_EXCL, 0600);
    if (!h) { upload_error(t, "open temporary file", -1); return -1; }
    int ok = 1;
    size_t off = 0;
    while (off < len) {
        ssize_t n = libssh2_sftp_write(h, line + off, len - off);
        if (n <= 0) { upload_error(t, "write", (int)n); ok = 0; break; }
        off += (size_t)n;
    }
    int rc = libssh2_sftp_close(h);
    if (rc) { upload_error(t, "close", rc); ok = 0; }
    if (ok && !atomic_rename(t, tmp)) return 0;
    libssh2_sftp_unlink(t->sftp, tmp);
    return -1;
}
static int uuid_valid(const char *s) {
    if (strncmp(s, "GPU-", 4) || !s[4]) return 0;
    for (; *s; ++s)
        if (!((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') ||
              (*s >= '0' && *s <= '9') || *s == '-')) return 0;
    return 1;
}
int main(int argc, char **argv) {
    options o = {0};
    int rc = parse(argc, argv, &o);
    if (rc) { usage(); return rc > 0 ? 0 : 2; }
    signal(SIGINT, stop_handler);
    signal(SIGTERM, stop_handler);
    signal(SIGPIPE, SIG_IGN);
    nvml_api a = {0};
    transport t = { .fd = -1 };
    int result = 1, initialized = 0;
    gpu_handle device = NULL;
    char uuid[96] = {0}, session_id[33];
    if (load_nvml(&a)) goto done;
    if (a.init()) { fputs("NVML initialization failed\n", stderr); goto done; }
    initialized = 1;
    if (a.handle(o.gpu, &device) || a.uuid(device, uuid, sizeof uuid) ||
        !memchr(uuid, 0, sizeof uuid) || !uuid_valid(uuid) || random_session(session_id)) {
        fputs("GPU selection / UUID / session initialization failed\n", stderr);
        goto done;
    }
    if (o.host && open_transport(&t, &o)) goto done;
    for (uint64_t seq = 1; !stopping && (!o.count || seq <= o.count); ++seq) {
        unsigned temp, power, clock, pstate;
        gpu_util util = {0};
        if (a.temperature(device, 0, &temp) || a.power(device, &power) ||
            a.utilization(device, &util) || a.clock(device, 0, &clock) || a.pstate(device, &pstate) ||
            temp > 125 || power > 1000000 || util.gpu > 100 || clock > 10000 || pstate > 15) {
            fputs("NVML sample invalid; no new heartbeat sent\n", stderr);
            goto done;
        }
        time_t wall = time(NULL);
        char line[256];
        int n = snprintf(line, sizeof line, "IMGT1 %s %s %" PRIu64 " %lld %u %u %u %u %u\n",
            uuid, session_id, seq, (long long)wall, temp, power, util.gpu, clock, pstate);
        if (wall < 0 || n <= 0 || (size_t)n >= sizeof line) goto done;
        if (o.host && upload(&t, session_id, line, (size_t)n)) {
            fputs("SFTP upload/rename failed; no non-atomic fallback\n", stderr);
            goto done;
        }
        if (fputs(line, stdout) == EOF || fflush(stdout)) goto done;
        if (o.count && seq == o.count) break;
        struct timespec delay = { .tv_sec = o.interval, .tv_nsec = 0 };
        while (!stopping && nanosleep(&delay, &delay) && errno == EINTR) {}
    }
    result = 0;
done:
    disconnect_transport(&t);
    if (initialized) a.shutdown();
    if (a.library) dlclose(a.library);
    return result;
}
