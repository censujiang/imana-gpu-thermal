#include "policy.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    thermal_policy s = {0};
    assert(thermal_update(&s, 0, 0, -1, -1, 0) == 0);
    assert(thermal_update(&s, 1, 1, 160, -1, 0) == 100);
    assert(thermal_update(&s, 61, 1, 160, -1, 0) == 30);
    assert(thermal_update(&s, 62, 1, 179, -1, 0) == 30);
    assert(thermal_update(&s, 63, 1, 180, -1, 0) == 60);
    assert(thermal_update(&s, 64, 1, 220, -1, 0) == 80);
    assert(thermal_update(&s, 65, 1, 260, -1, 0) == 100);
    assert(thermal_update(&s, 66, 1, 160, 36, 1) == 100);
    thermal_update(&s, 68, 1, 160, 36, 1);
    thermal_update(&s, 70, 1, 160, 36, 1);
    assert(s.mode == MODE_TELEMETRY);
    assert(thermal_update(&s, 80, 1, 160, -1, 0) == 100);
    assert(s.mode == MODE_FALLBACK);
    assert(thermal_update(&s, 126, 1, 160, -1, 0) == 30);
    assert(thermal_update(&s, 127, 1, 160, 50, 1) == 100);
    assert(thermal_update(&s, 128, 1, -1, 30, 1) == 100);
    assert(s.mode == MODE_FAILSAFE);
    assert(thermal_update(&s, 129, -1, 160, 30, 1) == 100);
    assert(thermal_update(&s, 130, 0, 160, -1, 0) == 0);
    assert(thermal_update(&s, 131, 1, 160, 30, 1) == 100);
    assert(thermal_update(&s, 1, 1, 160, -1, 0) == 100);
    puts("policy tests passed");
    return 0;
}
