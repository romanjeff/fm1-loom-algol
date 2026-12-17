/* SPDX-License-Identifier: GPL-3.0-only */
/* Derives CON_SPIN_MAX_SYNTH and CON_SPIN_MAX_KIT (constellation.h) from the real engine and a cost model.
 *   con_spin_model            print the sweep and the two ceilings
 *   con_spin_model --check    also exit 1 when constellation.h's constants differ from the model's
 * Every cost input is the LOOM-8 author's figure or an estimate, unmeasured on a device [MEASURED-LATER]. Host only. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "constellation.h"
#include "con_tables.h"

#include "con_spin_inputs.h"

#define SYNTH_TRACKS 8
#define KIT_TRACKS 3                   /* NDL: the drumline has three units */

static double events_per_tick(unsigned spin, long ticks)
{
    double worst = 0.0;
    int32_t rate[3];
    int cat;

    con_spin_rates(spin, rate);
    for (cat = 0; cat < CON_NUM_CATALOGS; cat++) {
        con_cfg_t c;
        con_state_t s;
        con_event_t ev[CON_MAX_STARS];
        long k, n = 0;
        double e;

        memset(&c, 0, sizeof c);
        c.stars = &con_stars[con_cat_start[cat]];
        c.n_stars = (uint8_t)(con_cat_start[cat + 1] - con_cat_start[cat]);
        c.rate[0] = rate[0];
        c.rate[1] = rate[1];
        c.rate[2] = rate[2];
        c.dens_thr = 65535u;
        c.spread = 3;
        c.base_vel = 100;
        c.poly = CON_MAX_STARS;
        c.gate_ticks = 48;
        c.base_oct = 4;
        con_reset(&s, &c, 0);
        for (k = 0; k < ticks; k++)
            n += con_tick(&s, &c, (uint32_t)k, ev);
        e = (double)n / (double)ticks;
        if (e > worst)
            worst = e;
    }
    return worst;
}

int main(int argc, char **argv)
{
    double block_s = BLOCK_FRAMES / SAMPLE_RATE;
    double tpb = block_s / (60.0 / (BPM_WORST * 96.0));                 /* ticks a block */
    double block_cycles = block_s * CORE_MHZ * 1e6;
    double note_pct = 100.0 * NOTE_CYCLES / block_cycles;
    double tick_pct = 100.0 * TICK_CYCLES * TICK_COLD / block_cycles;
    int first_s = -1, first_k = -1, ceil_s, ceil_k;
    unsigned s;

    printf("inputs: " CON_SPIN_INPUTS_LINE "\n", CON_SPIN_INPUTS_ARGS);
    printf("model: block %.3f ms, %.3f ticks a block at %.0f BPM, note-on %.4f %% of a block, tick %.4f %%, budget %.1f %%\n",
           block_s * 1000.0, tpb, BPM_WORST, note_pct, tick_pct, BUDGET_PCT);
    printf("%5s %9s %9s %9s %12s %12s\n", "spin", "events/t", "synth %", "kit %", "max axis", "x2pi");
    for (s = 0; s < 256; s++) {
        double e = events_per_tick(s, s < 96 ? 2400 : 6000);
        double share_s = SYNTH_TRACKS * tpb * (e * note_pct + tick_pct);
        double share_k = KIT_TRACKS * tpb * (e * note_pct * HIT_FACTOR + tick_pct);
        int32_t r[3];
        uint32_t mx;

        con_spin_rates(s, r);
        mx = (uint32_t)r[0] > (uint32_t)r[2] ? (uint32_t)r[0] : (uint32_t)r[2];
        if (first_s < 0 && share_s > BUDGET_PCT)
            first_s = (int)s;
        if (first_k < 0 && (share_k > BUDGET_PCT || mx > CON_DELTA_2PI))
            first_k = (int)s;
        if (s % 8 == 0 || s == 255 || (int)s == first_s || (int)s == first_k)
            printf("%5u %9.4f %9.2f %9.2f %12u %12.2f\n", s, e, share_s, share_k, (unsigned)mx,
                   (double)mx / (double)CON_DELTA_2PI);
    }
    ceil_s = first_s < 0 ? 255 : first_s > 0 ? first_s - 1 : 0;
    ceil_k = first_k < 0 ? 255 : first_k > 0 ? first_k - 1 : 0;
    printf("CON_SPIN_MAX_SYNTH %d\nCON_SPIN_MAX_KIT %d\n", ceil_s, ceil_k);
    if (argc > 1 && !strcmp(argv[1], "--check") && ((unsigned)ceil_s != CON_SPIN_MAX_SYNTH || (unsigned)ceil_k != CON_SPIN_MAX_KIT)) {
        printf("constellation.h has CON_SPIN_MAX_SYNTH %u and CON_SPIN_MAX_KIT %u: edit it to the numbers above\n",
               CON_SPIN_MAX_SYNTH, CON_SPIN_MAX_KIT);
        return 1;
    }
    return 0;
}
