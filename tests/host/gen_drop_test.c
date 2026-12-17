/* SPDX-License-Identifier: GPL-3.0-only */
/* The refusal display (app/seq/gen_drop.c): the header tag for two seconds, the message after two quiet seconds and at most
 * every three, a count that falls clears the tag, the clock may wrap. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "gen_drop.h"

static int bad;
#define CHECK(c) do { if (!(c)) { if (bad++ < 20) printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main(void)
{
    gdu_t u;
    uint16_t c[GDU_N];
    CHECK(GDU_N == 8 && GDU_TAG_MS == 2000u && GDU_QUIET_MS == 2000u && GDU_MSG_GAP_MS == 3000u);
    gdu_init(&u);
    memset(c, 0, sizeof c);
    CHECK(gdu_poll(&u, c, 500) == -1 && gdu_tag(&u, 0, 500) == 0);           /* nothing refused: no tag, no message */
    c[2] = 1;
    CHECK(gdu_poll(&u, c, 1000) == 2);                                       /* the first refusal: the message, with the track */
    CHECK(gdu_tag(&u, 2, 1000) == 1 && gdu_tag(&u, 2, 2999) == 1 && gdu_tag(&u, 2, 3000) == 0);   /* the tag lasts two seconds */
    CHECK(gdu_tag(&u, 1, 1000) == 0 && gdu_tag(&u, -1, 1000) == 0 && gdu_tag(&u, 8, 1000) == 0);
    c[2] = 3;
    CHECK(gdu_poll(&u, c, 1500) == -1);                                      /* more of the same, 500 ms later: no new message */
    CHECK(gdu_tag(&u, 2, 3499) == 3 && gdu_tag(&u, 2, 3500) == 0);           /* the tag shows the count and restarts its two seconds */
    c[5] = 1;
    CHECK(gdu_poll(&u, c, 4000) == 5);                                       /* quiet for 2500 ms, 3000 ms after the last message */
    c[5] = 2;
    CHECK(gdu_poll(&u, c, 5000) == -1);                                      /* 1000 ms after a refusal: not quiet */
    c[0] = 1;
    CHECK(gdu_poll(&u, c, 7500) == 0);                                       /* quiet 2500 ms, 3500 ms after the last message */
    c[3] = 1;
    CHECK(gdu_poll(&u, c, 10000) == -1);                                     /* quiet 2500 ms, but only 2500 ms after the last message */
    c[3] = 2;
    CHECK(gdu_poll(&u, c, 12500) == 3);                                      /* quiet 2500 ms, 5000 ms after the last message */
    c[3] = 0;                                                                /* play-from-top: the sequencer cleared the count */
    CHECK(gdu_poll(&u, c, 12600) == -1 && gdu_tag(&u, 3, 12600) == 0);       /* a fall is not a refusal and clears the tag */
    c[3] = 1;
    CHECK(gdu_poll(&u, c, 20000) == 3 && gdu_tag(&u, 3, 20000) == 1);        /* a new run's first refusal is shown again */

    gdu_init(&u);                                                            /* two tracks in one poll: the lowest is announced */
    memset(c, 0, sizeof c);
    c[1] = 1;
    c[4] = 1;
    CHECK(gdu_poll(&u, c, 100) == 1 && gdu_tag(&u, 1, 100) == 1 && gdu_tag(&u, 4, 100) == 1);
    c[6] = 1;
    CHECK(gdu_poll(&u, c, 200) == -1 && gdu_tag(&u, 6, 200) == 1);          /* another track soon after: the tag only */

    gdu_init(&u);                                                            /* the clock wraps */
    memset(c, 0, sizeof c);
    c[0] = 1;
    CHECK(gdu_poll(&u, c, 0xFFFFFFF0u) == 0);
    c[0] = 2;
    CHECK(gdu_poll(&u, c, 0x10u) == -1 && gdu_tag(&u, 0, 0x10u) == 2);       /* 32 ms later across the wrap */
    CHECK(gdu_tag(&u, 0, 0x10u + 1999u) == 2 && gdu_tag(&u, 0, 0x10u + 2000u) == 0);
    c[0] = 3;
    CHECK(gdu_poll(&u, c, 0x10u + 5000u) == 0);                              /* and the quiet and the gap are measured across it too */

    gdu_init(&u);                                                            /* a saturated count (65535) stays a count, not an event */
    memset(c, 0, sizeof c);
    c[7] = 65535u;
    CHECK(gdu_poll(&u, c, 1000) == 7 && gdu_tag(&u, 7, 1000) == 65535u);
    CHECK(gdu_poll(&u, c, 9000) == -1 && gdu_tag(&u, 7, 9000) == 0);

    gdu_init(&u);                                                            /* the quiet rule on its own: the gap is met, the quiet is not */
    memset(c, 0, sizeof c);
    c[0] = 1;
    CHECK(gdu_poll(&u, c, 1000) == 0);
    c[1] = 1;
    CHECK(gdu_poll(&u, c, 3000) == -1);                                      /* 2000 ms after the message: the gap blocks */
    c[2] = 1;
    CHECK(gdu_poll(&u, c, 4500) == -1);                                      /* 3500 ms after the message, but 1500 ms after a refusal */

    gdu_init(&u);                                                            /* a fall to a nonzero count (play-from-top, then two refusals */
    memset(c, 0, sizeof c);                                                  /* before the next poll) still clears the tag */
    c[4] = 5;
    CHECK(gdu_poll(&u, c, 1000) == 4);
    c[4] = 2;
    CHECK(gdu_poll(&u, c, 1100) == -1 && gdu_tag(&u, 4, 1100) == 0);

    if (bad)
        printf("gen_drop: %d failures\n", bad);
    else
        printf("gen_drop: all ok\n");
    return bad != 0;
}
