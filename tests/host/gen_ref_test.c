/* SPDX-License-Identifier: GPL-3.0-only */
/* The oracle works, is deterministic, and agrees with a number the owner's golden file shows (gate 50 percent is 48
 * ticks in cat00_orion_def.txt). It does not re-prove the prototype: the owner's goldens do that. */
#include <stdio.h>
#include <string.h>
#include "ref_con.h"

static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void)
{
    static ref_ev_t a[4000], b[4000];
    ref_cfg_t c;
    int na, nb, i;
    memset(&c, 0, sizeof c);
    c.n_stars = 7;                                   /* catalog 0 (Orion) has 7 stars in the owner's golden */
    c.rate[2] = ref_rate_to_delta(1677722);          /* 0.1 turn per beat (Q24) about z */
    c.rate[0] = c.rate[1] = ref_rate_to_delta(167772);
    c.dens_thr = ref_dens_thr(100);
    c.spread = 3;
    c.base_vel = 100;
    c.poly = 4;
    c.gate_ticks = ref_gate_ticks(50);
    c.base_oct = 4;
    ref_build_snap(0x0FFFu, 0, c.snap);              /* chromatic: no snapping */
    CK(c.dens_thr == 65535u);
    CK(c.gate_ticks == 48);
    na = ref_run(&c, 0, 0, 3000, a, 4000);
    nb = ref_run(&c, 0, 0, 3000, b, 4000);
    CK(na >= 12 && na == nb);
    for (i = 0; i < na && i < nb; i++) {
        CK(a[i].tick == b[i].tick && a[i].star == b[i].star && a[i].pitch == b[i].pitch && a[i].vel == b[i].vel);
        CK(a[i].star < 7 && a[i].pitch >= 48 && a[i].pitch <= 48 + 35 && a[i].vel >= 1 && a[i].vel <= 127);
        CK(a[i].tick < 3000);
    }
    {                                                /* the first tick and the seed are parameters: a later window with the same seed differs only by phase */
        static ref_ev_t w[4000];
        int nw = ref_run(&c, 0, 0, 1500, w, 4000);
        CK(nw <= na && nw > 0);
        for (i = 0; i < nw; i++)
            CK(w[i].tick == a[i].tick && w[i].star == a[i].star);
    }
    printf("%s (%d events)\n", fails ? "oracle FAILED" : "ok oracle", na);
    return fails != 0;
}
