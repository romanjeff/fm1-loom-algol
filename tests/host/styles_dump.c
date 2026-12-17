/* SPDX-License-Identifier: GPL-3.0-only */
/* The style tables as the firmware reads them (app/seq/song.c's accessors over {gen}/styles.h), for
 * tests/host/styles_test.py:
 *   styles_dump cells              each style's families' bars, a lane a line: "S F B L cells rolls" (cells as - g x o,
 *                                  rolls: the count on a rolling step, else -)
 *   styles_dump fam S BPM N        the families style S picks over seeds 0..N-1 at BPM (bpm x speed), "f count" a line
 *   styles_dump sizes              sizeof style_t, the counts each style has
 *   styles_dump pool S N           (Task 16p) style S's pools as each family reads them, "pool F P i i ..." (P: SP_*; the
 *                                  members' PRESETS indices), then the picks of seeds 0..N-1, "pick SEED F P i" (the member's
 *                                  index), and the family the seed's triple gives at the style's tempo, "auto SEED F"
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mach.h"
#include "style.h"

int main(int argc, char **argv)
{
    if (argc >= 2 && !strcmp(argv[1], "cells")) {
        for (int s = 0; s < NSTYLE; s++)
            for (int f = 0; f < STYLE[s].nfam; f++)
                for (int b = 0; b < STY_NBAR; b++)
                    for (int l = 0; l < NSL; l++) {
                        char c[17], r[17];
                        for (int i = 0; i < 16; i++) {
                            int n = style_ratchet(&STYLE[s], f, b, l, i);
                            c[i] = "-gxo"[style_cell(&STYLE[s], f, b, l, i)];
                            r[i] = n ? (char)('0' + n) : '-';
                        }
                        c[16] = r[16] = 0;
                        printf("%d %d %d %d %s %s\n", s, f, b, l, c, r);
                    }
        /* out of range: rest, no roll */
        printf("oob %d %d %d %d\n", style_cell(&STYLE[0], STY_NFAM, 0, 0, 0), style_cell(&STYLE[0], 0, 3, 0, 0),
               style_cell(&STYLE[0], 0, 0, NSL, 0), style_cell(&STYLE[0], 0, 0, 0, 16) + style_ratchet(&STYLE[0], 0, 0, 0, -1));
        return 0;
    }
    if (argc >= 5 && !strcmp(argv[1], "fam")) {
        int s = atoi(argv[2]), bpm = atoi(argv[3]), n = atoi(argv[4]), cnt[STY_NFAM + 1] = {0};
        for (int k = 0; k < n; k++) {
            int f = style_family(&STYLE[s], 0, (uint16_t)k, bpm);
            cnt[f >= 0 && f < STY_NFAM ? f : STY_NFAM]++;
        }
        for (int f = 0; f <= STY_NFAM; f++)
            if (cnt[f])
                printf("%d %d\n", f < STY_NFAM ? f : -1, cnt[f]);
        for (int p = 1; p <= STY_NFAM; p++)           /* a pin: that family, whatever the tempo (out of range: auto) */
            printf("pin %d %d\n", p, style_family(&STYLE[s], p, 7, bpm));
        return 0;
    }
    if (argc >= 2 && !strcmp(argv[1], "sizes")) {
        printf("style_t %u\n", (unsigned)sizeof(style_t));
        for (int s = 0; s < NSTYLE; s++)
            printf("style %d nfam %d nbass %d nprog %d kit %d nores %d\n", s, STYLE[s].nfam, STYLE[s].nbass, STYLE[s].nprog,
                   STYLE[s].kit, STYLE[s].kit_nores);
        printf("swing 50 %d 66 %d 75 %d 80 %d\n", style_swing_amount(50), style_swing_amount(66), style_swing_amount(75),
               style_swing_amount(80));
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "pool")) {
        int s = atoi(argv[2]), n = atoi(argv[3]);
        const style_t *st = &STYLE[s];
        for (int f = 0; f < st->nfam; f++)
            for (int p = 0; p < NSP; p++) {
                const sty_pool_t *q = style_pool(st, f, p);
                printf("pool %d %d", f, p);
                for (int k = 0; k < style_pool_n(q); k++)
                    printf(" %d", q->snd[k]);
                printf("\n");
            }
        for (int k = 0; k < n; k++) {
            for (int f = 0; f < st->nfam; f++)
                for (int p = 0; p < NSP; p++)
                    printf("pick %d %d %d %d\n", k, f, p, style_pool_pick(style_pool(st, f, p), p, (uint16_t)k));
            printf("auto %d %d\n", k, style_family(st, 0, (uint16_t)k, st->bpm_def));
        }
        printf("oob %d %d\n", style_pool(st, 0, NSP) == 0, style_pool_n(0));   /* (out of range: none) */
        return 0;
    }
    fprintf(stderr, "styles_dump cells | fam S BPM N | sizes | pool S N\n");
    return 2;
}
