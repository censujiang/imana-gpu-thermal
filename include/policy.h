#ifndef IMANA_POLICY_H
#define IMANA_POLICY_H
#include <stdint.h>
typedef enum { MODE_ABSENT, MODE_FALLBACK, MODE_TELEMETRY, MODE_FAILSAFE } thermal_mode;
typedef struct {
    uint64_t last_now, last_sample, lower_since;
    int initialized, seen_sample, consecutive, temp, demand, lower_active;
    thermal_mode mode;
} thermal_policy;
/* now must be local monotonic seconds; fresh only for a new, validated sample.
 * Presence: -1 unknown, 0 absent, 1 present. Invalid power or temp: -1.
 * This is a demand, not a physical fan command. */
int thermal_update(thermal_policy *s, uint64_t now, int presence, int watts, int temp, int fresh);
const char *thermal_mode_name(thermal_mode mode);
#endif
