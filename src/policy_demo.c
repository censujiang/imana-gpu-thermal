#include "policy.h"
#include <stdio.h>
#include <inttypes.h>
int main(void) {
    thermal_policy s = {0};
    uint64_t now;
    int present, watts, temp, fresh;
    char line[256], extra;
    while (fgets(line, sizeof line, stdin)) {
        if (sscanf(line, "%" SCNu64 " %d %d %d %d %c", &now, &present, &watts, &temp, &fresh, &extra) != 5 || (fresh != 0 && fresh != 1)) {
            fputs("invalid input\n", stderr);
            return 1;
        }
        int demand = thermal_update(&s, now, present, watts, temp, fresh);
        printf("%" PRIu64 " %s %d\n", now, thermal_mode_name(s.mode), demand);
        fflush(stdout);
    }
    return ferror(stdin) ? 1 : 0;
}
