#include "policy.h"
#include <string.h>
static int power_demand(int w) {
    if (w < 0 || w > 2000) return 100;
    if (w >= 260) return 100;
    if (w >= 220) return 80;
    if (w >= 180) return 60;
    return 30;
}
static int temp_demand(int t) {
    if (t >= 50) return 100;
    if (t >= 45) return 80;
    if (t >= 40) return 60;
    if (t >= 35) return 45;
    return 30;
}
const char *thermal_mode_name(thermal_mode m) {
    switch (m) {
    case MODE_ABSENT: return "absent";
    case MODE_FALLBACK: return "fallback";
    case MODE_TELEMETRY: return "telemetry";
    default: return "failsafe";
    }
}
int thermal_update(thermal_policy *s, uint64_t now, int presence, int watts, int temp, int fresh) {
    if (!s->initialized || now < s->last_now) {
        memset(s, 0, sizeof(*s));
        s->initialized = 1;
        s->demand = 100;
    }
    s->last_now = now;
    if (presence == 0) {
        s->seen_sample = s->consecutive = s->lower_active = 0;
        s->demand = 0;
        s->mode = MODE_ABSENT;
        return 0;
    }
    if (s->mode == MODE_ABSENT && s->demand == 0) {
        s->demand = 100;
        s->lower_active = 0;
    }
    if (presence != 1) {
        s->seen_sample = s->consecutive = s->lower_active = 0;
        s->mode = MODE_FAILSAFE;
        return s->demand = 100;
    }
    if (s->seen_sample && now - s->last_sample >= 10) {
        s->seen_sample = s->consecutive = 0;
    }
    if (fresh) {
        if (temp < 0 || temp > 125) {
            s->seen_sample = s->consecutive = 0;
        } else {
            s->temp = temp;
            s->last_sample = now;
            s->seen_sample = 1;
            if (s->consecutive < 3) ++s->consecutive;
        }
    }
    int target = power_demand(watts);
    s->mode = (watts < 0 || watts > 2000) ? MODE_FAILSAFE : MODE_FALLBACK;
    if (s->seen_sample) {
        int td = temp_demand(s->temp);
        /* Valid hot samples raise demand immediately, even before qualification. */
        if (td > target) target = td;
        if (s->consecutive >= 3 && s->mode != MODE_FAILSAFE) s->mode = MODE_TELEMETRY;
    }
    if (target >= s->demand) {
        s->demand = target;
        s->lower_active = 0;
    } else {
        if (!s->lower_active) {
            s->lower_active = 1;
            s->lower_since = now;
        }
        if (now - s->lower_since >= 60) {
            s->demand = target;
            s->lower_active = 0;
        }
    }
    return s->demand;
}
