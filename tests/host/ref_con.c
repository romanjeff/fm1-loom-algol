/* SPDX-License-Identifier: GPL-3.0-only */
/* Compiled with -Dcon_*=ref_con_* and -Itests/host/ref (gen_ref_build.sh): this file sees only the prototype. */
#include <string.h>
#include "ref_con.h"
#include "constellation.h"
#include "con_tables.h"

int ref_run(const ref_cfg_t *c, uint32_t seed, uint32_t first, uint32_t n, ref_ev_t *out, int cap)
{
    con_cfg_t cfg;
    con_state_t st;
    con_event_t ev[CON_MAX_STARS];
    uint32_t k;
    int nev = 0, i, m;
    memset(&cfg, 0, sizeof cfg);
    if (c->cat >= CON_NUM_CATALOGS || con_cat_start[c->cat + 1] - con_cat_start[c->cat] != c->n_stars)
        return -1;                                   /* catalogs 21..26 have no Calc III counterpart */
    cfg.stars = &con_stars[con_cat_start[c->cat]];
    for (i = 0; i < 3; i++) {
        cfg.rate[i] = c->rate[i];
        cfg.tilt[i] = c->tilt[i];
    }
    cfg.dens_thr = c->dens_thr;
    cfg.entropy_q15 = c->entropy_q15;
    cfg.n_stars = c->n_stars;
    cfg.spread = c->spread;
    cfg.base_vel = c->base_vel;
    cfg.poly = c->poly;
    cfg.gate_ticks = c->gate_ticks;
    cfg.base_oct = c->base_oct;
    memcpy(cfg.snap, c->snap, sizeof cfg.snap);
    con_reset(&st, &cfg, seed);
    for (k = 0; k < n; k++) {
        m = con_tick(&st, &cfg, first + k, ev);
        for (i = 0; i < m && nev < cap; i++) {
            out[nev].tick = first + k;
            out[nev].star = ev[i].star;
            out[nev].pitch = ev[i].pitch;
            out[nev].vel = ev[i].vel;
            nev++;
        }
    }
    return nev;
}

int32_t ref_rate_to_delta(int32_t q24) { return con_rate_to_delta(q24); }
void ref_build_snap(uint16_t scale_mask, int root, int8_t snap[12]) { con_build_snap(scale_mask, root, snap); }
uint16_t ref_dens_thr(int pct) { return con_dens_thr(pct); }
uint8_t ref_gate_ticks(int pct) { return con_gate_ticks(pct); }
