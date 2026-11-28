#include "heartbeat.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define UUID "GPU-01234567-89ab-cdef-0123-456789abcdef"
#define SESSION "0123456789abcdef0123456789abcdef"
#define GOOD "IMGT1 " UUID " " SESSION " 1 1795885373 34 57387 0 474 0\n"
int main(void) {
    imgt_sample s;
    imgt_tracker t = {0};
    unsigned temp = 999;
    assert(imgt_parse(GOOD, sizeof GOOD-1, &s));
    assert(s.temperature == 34 && s.sequence == 1 && s.milliwatts == 57387);
    assert(!imgt_parse(GOOD, sizeof GOOD-2, &s));
    const char *bad[] = {
        "IMGT1 " UUID " " SESSION " 0 1 34 1 0 474 0\n",
        "IMGT1 " UUID " " SESSION " 18446744073709551616 1 34 1 0 474 0\n",
        "IMGT1 " UUID " " SESSION " 1 1 126 1 0 474 0\n",
        "IMGT1 " UUID " " SESSION " 1 1 34 1 101 474 0\n",
        "IMGT1 " UUID " " SESSION " 1 1 34 1 0 474 0\nx\n",
        "IMGT1 " UUID " " SESSION " 1 1 34 1 0 474 0 \n",
    };
    for (unsigned i=0; i<sizeof bad/sizeof bad[0]; ++i)
        assert(!imgt_parse(bad[i], strlen(bad[i]), &s));
    assert(imgt_parse(GOOD, sizeof GOOD-1, &s));
    assert(!imgt_observe(&t, &s, UUID, 0, &temp));
    assert(!imgt_observe(&t, &s, UUID, 1, &temp));
    ++s.sequence; ++s.unix_seconds;
    assert(!imgt_observe(&t, &s, UUID, 2, &temp));
    ++s.sequence; ++s.unix_seconds;
    assert(!imgt_observe(&t, &s, UUID, 4, &temp));
    ++s.sequence; ++s.unix_seconds; s.temperature=56;
    assert(imgt_observe(&t, &s, UUID, 6, &temp) && temp==56);
    assert(imgt_observe(&t, &s, UUID, 15, &temp));
    assert(!imgt_observe(&t, &s, UUID, 16, &temp)); /* exact timeout */
    ++s.sequence; ++s.unix_seconds;
    assert(!imgt_observe(&t, &s, UUID, 17, &temp));
    assert(!imgt_observe(&t, NULL, UUID, 18, &temp));
    assert(!imgt_observe(&t, &s, "GPU-wrong", 19, &temp));
    s.session[0]='f';
    assert(!imgt_observe(&t, &s, UUID, 20, &temp));
    --s.sequence;
    assert(!imgt_observe(&t, &s, UUID, 21, &temp));
    puts("heartbeat tests passed");
    return 0;
}
