/* SPDX-License-Identifier: GPL-3.0-only */
/* The fugue's form for the listening renders (fugue plan Task 10; tools/render_fugue.sh builds it with the pure core,
 * app/seq/fugue.c and song.c's sg_rng, as tests/host/fugue_test.sh does): for the parameters a render's scene gives the
 * fugue (fugue_glue.c fug_read: the voices' seeds, BUSY and entropy, the leader's THEME, the scene's Strictness and
 * ENTRY, the key and scale; four voices, the leader track 1), each fugue bar's place in the form (fg_form: the section,
 * its slot, the cycle's index, the toss that ends it, its S16 redraw) and roles (fg_bar), and every cycle's toss
 * (fg_toss) and redraw (fg_s16) up to the last bar: where the tosses fall. Fugue bar b is the render's bar b + 1 (the
 * scene played from its start). A table for the index page and the checks, never the checks' evidence of what played.
 *   fugue_form SEED1 SEED2 SEED3 SEED4 THEME SCALE STRICT DEV ENT1..ENT4 BUSY1..BUSY4 KEY BARS
 * prints "order O theme L", one "bar B sect S slot N sbar M k K dc D roles R1 R2 R3 R4" a bar, one "cycle K toss T s16 R"
 * a cycle */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fugue.h"

static fg_score_t SC;
static fg_bar_t B;

int main(int argc, char **argv)
{
    fg_par_t p;
    int bars, kmax = 0;
    if (argc != 19) {
        fprintf(stderr, "fugue_form SEED1..4 THEME SCALE STRICT DEV ENT1..4 BUSY1..4 KEY BARS\n");
        return 2;
    }
    memset(&p, 0, sizeof p);
    for (int v = 0; v < 4; v++) {
        p.seed[v] = (uint16_t)atoi(argv[1 + v]);
        p.ent[v] = (uint8_t)atoi(argv[9 + v]);
        p.busy[v] = (uint8_t)atoi(argv[13 + v]);
    }
    p.L = (uint8_t)atoi(argv[5]);
    p.scale = (uint8_t)atoi(argv[6]);
    p.strict = (uint8_t)atoi(argv[7]);
    p.dev = (uint8_t)atoi(argv[8]);
    p.key = (uint8_t)(atoi(argv[17]) % 12);
    bars = atoi(argv[18]);
    p.nvoice = 4;
    p.vmask = 15;
    p.lead = 0;
    fg_score_init(&SC, &p);
    printf("order %d theme %d\n", SC.order, fg_theme_bars(&p));
    for (int b = 0; b < bars; b++) {
        fg_pos_t ps;
        fg_form(&SC, &p, b, &ps);
        fg_bar(&SC, &p, b, &B);
        if (ps.sect == FG_SE_CYCLE && ps.k > kmax)
            kmax = ps.k;
        printf("bar %d sect %d slot %d sbar %d k %d dc %d roles %d %d %d %d\n", b, ps.sect, ps.slot, ps.sbar, ps.k, ps.dc,
               B.role[0], B.role[1], B.role[2], B.role[3]);
    }
    for (int k = 0; k <= kmax + 1; k++) {
        fg_rd_t d;
        printf("cycle %d toss %d s16 %d\n", k, fg_toss(&p, k), fg_s16(&p, k, &d));
    }
    return 0;
}
