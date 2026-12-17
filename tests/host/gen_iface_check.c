/* SPDX-License-Identifier: GPL-3.0-only */
/* What Part 3 needs from Parts 1 and 2, compiled once so that a mismatch of a name or a type shows up before any
 * seq.c edit. Part 3 itself adds nothing to this file. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pattern.h"
#include "constellation.h"
#include "con_tables.h"

typedef char chk_gen_b[GEN_B == 19 ? 1 : -1];
typedef char chk_rec[sizeof(((patterns_t *)0)->gen.rec[0]) == GEN_B ? 1 : -1];
typedef char chk_nrec[sizeof(((patterns_t *)0)->gen.rec) == NTRK * GEN_B ? 1 : -1];
typedef char chk_kind[GK_STARS == 2 ? 1 : -1];
typedef char chk_age[sizeof(((con_state_t *)0)->age) == CON_MAX_STARS ? 1 : -1];

static patterns_t P;

int main(void)
{
    gen_t g;
    con_params_t pr;
    con_cfg_t c;
    int ok = 1, i;
    memset(&P, 0, sizeof P);
    gen_defaults(&g, GK_STARS, 0);
    ok &= gen_store(&P, 0, &g) == 0;
    memset(&g, 0, sizeof g);
    ok &= gen_load(&P, 0, GK_STARS, 0, &g) == 1;
    ok &= g.st.prob == 100 && g.st.density == 100 && gen_gate_use(&g.st, 0) == 50;   /* defaults: every event, no density gate */
    con_params_default(&pr);
    con_cfg_build(&c, &pr);
    ok &= c.n_stars > 0 && c.n_stars <= CON_MAX_STARS && c.stars == &con_stars[con_cat_start[pr.catalog]];
    ok &= c.poly >= 1 && c.poly <= CON_MAX_STARS && c.dens_thr == 65535u && c.gate_ticks == con_gate_ticks(50);
    pr.kit = 1;
    pr.gate = 100;                                                     /* a kit asked to hold: still a timed gate */
    con_cfg_build(&c, &pr);
    ok &= c.spread == 8 && c.base_oct == 0 && c.gate_ticks >= 4;      /* kit: height level 0..95, never a hold */
    for (i = 0; i < 12; i++)
        ok &= c.snap[i] == 0;
    gen_defaults(&g, GK_STARS, 1);
    ok &= gen_kit_mask(&g.st) != 0 && (gen_kit_map(&g.st) == KMAP_HEIGHT || gen_kit_map(&g.st) == KMAP_STAR);
    printf("%s\n", ok ? "iface ok" : "iface MISMATCH");
    return ok ? 0 : 1;
}
