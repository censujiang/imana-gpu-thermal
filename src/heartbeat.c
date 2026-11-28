#include "heartbeat.h"
#include <string.h>
static int hex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
int imgt_uuid_valid(const char *p, size_t n) {
    if (n != IMGT_UUID_LEN || memcmp(p, "GPU-", 4)) return 0;
    for (size_t i = 4; i < n; ++i) {
        if (i == 12 || i == 17 || i == 22 || i == 27) {
            if (p[i] != '-') return 0;
        } else if (!hex(p[i])) return 0;
    }
    return 1;
}
static int uint_token(const char *p, size_t n, uint64_t max, uint64_t *out) {
    uint64_t x = 0;
    if (!n || n > 20) return 0;
    for (size_t i = 0; i < n; ++i) {
        if (p[i] < '0' || p[i] > '9') return 0;
        unsigned d = (unsigned)(p[i] - '0');
        if (d > max || x > (max - d) / 10) return 0;
        x = x * 10 + d;
    }
    *out = x;
    return 1;
}
int imgt_parse(const char *p, size_t n, imgt_sample *out) {
    const char *tok[10];
    size_t len[10], start = 0;
    unsigned count = 0;
    imgt_sample v = {0};
    if (!p || !out || n < 2 || n > IMGT_MAX || p[n-1] != '\n') return 0;
    for (size_t i = 0; i < n; ++i) {
        char c = p[i];
        if (c == ' ' || i == n-1) {
            if (i == start || count >= 10) return 0;
            tok[count] = p + start;
            len[count++] = i - start;
            start = i + 1;
        } else if ((unsigned char)c < 33 || (unsigned char)c > 126) return 0;
    }
    if (count != 10 || len[0] != 5 || memcmp(tok[0], "IMGT1", 5) ||
        !imgt_uuid_valid(tok[1], len[1]) || len[2] != IMGT_SESSION_LEN) return 0;
    for (size_t i = 0; i < len[2]; ++i)
        if (!((tok[2][i] >= '0' && tok[2][i] <= '9') ||
              (tok[2][i] >= 'a' && tok[2][i] <= 'f'))) return 0;
    memcpy(v.uuid, tok[1], len[1]);
    memcpy(v.session, tok[2], len[2]);
    if (!uint_token(tok[3], len[3], UINT64_MAX, &v.sequence) || !v.sequence ||
        !uint_token(tok[4], len[4], UINT64_MAX, &v.unix_seconds) || !v.unix_seconds) return 0;
    uint64_t nums[5];
    const unsigned limits[5] = {125, 1000000, 100, 10000, 15};
    for (unsigned i = 0; i < 5; ++i)
        if (!uint_token(tok[i+5], len[i+5], limits[i], &nums[i])) return 0;
    v.temperature = (unsigned)nums[0];
    v.milliwatts = (unsigned)nums[1];
    v.utilization = (unsigned)nums[2];
    v.graphics_mhz = (unsigned)nums[3];
    v.pstate = (unsigned)nums[4];
    *out = v;
    return 1;
}
static void baseline(imgt_tracker *t, const imgt_sample *s, uint64_t now) {
    t->last = *s;
    t->last_seen = now;
    t->advances = 0;
    t->baseline = 1;
}
int imgt_observe(imgt_tracker *t, const imgt_sample *s, const char *expected_uuid,
                 uint64_t now, unsigned *temp) {
    if (!s || !expected_uuid || strcmp(s->uuid, expected_uuid)) {
        t->advances = 0;
        return 0;
    }
    if (!t->baseline || now < t->last_seen || now - t->last_seen >= 10 ||
        strcmp(s->session, t->last.session)) {
        baseline(t, s, now);
        return 0;
    }
    if (s->sequence < t->last.sequence ||
        s->unix_seconds < t->last.unix_seconds) {
        t->advances = 0;
        return 0;
    }
    if (s->sequence == t->last.sequence) {
        /* A repeated sequence may only carry identical values. */
        if (s->unix_seconds != t->last.unix_seconds ||
            s->temperature != t->last.temperature || s->milliwatts != t->last.milliwatts ||
            s->utilization != t->last.utilization || s->graphics_mhz != t->last.graphics_mhz ||
            s->pstate != t->last.pstate) {
            t->advances = 0;
            return 0;
        }
    } else {
        t->last = *s;
        t->last_seen = now;
        if (t->advances < 3) ++t->advances;
    }
    if (t->advances < 3) return 0;
    *temp = t->last.temperature;
    return 1;
}
