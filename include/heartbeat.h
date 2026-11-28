#ifndef IMANA_HEARTBEAT_H
#define IMANA_HEARTBEAT_H
#include <stddef.h>
#include <stdint.h>
#define IMGT_MAX 256
#define IMGT_UUID_LEN 40
#define IMGT_SESSION_LEN 32
typedef struct {
    char uuid[IMGT_UUID_LEN+1], session[IMGT_SESSION_LEN+1];
    uint64_t sequence, unix_seconds;
    unsigned temperature, milliwatts, utilization, graphics_mhz, pstate;
} imgt_sample;
typedef struct {
    imgt_sample last;
    uint64_t last_seen;
    unsigned advances;
    int baseline;
} imgt_tracker;
int imgt_uuid_valid(const char *p, size_t n);
int imgt_parse(const char *p, size_t n, imgt_sample *out);
/* Return 1 for a qualified live sample, 0 for unavailable.
 * now is local monotonic seconds, never sender wall time.
 * A NULL sample invalidates the current reading without returning cached heat. */
int imgt_observe(imgt_tracker *t, const imgt_sample *s, const char *expected_uuid,
                 uint64_t now, unsigned *temp);
#endif
