/* SPDX-License-Identifier: GPL-3.0-only */
/* Constellation lock fixture: one configuration in integers, run through con_tick and digested. Shared by the
 * generator (built against the prototype) and the test (built against app/seq) so both sides run the same loop.
 * Host only. */
#ifndef CON_LOCK_H
#define CON_LOCK_H
#include <stdint.h>
#include <string.h>
#include "constellation.h"
#include "con_tables.h"

#define LOCK_FIRST 40

typedef struct {
    char name[64];
    int catalog;                    /* -1: the custom stars below */
    int nstars;
    con_star_t custom[CON_MAX_STARS];
    int32_t rate[3];
    uint32_t tilt[3];
    unsigned dens_thr, entropy_q15, spread, vel, poly, gate_ticks;
    int oct;
    int snap[12];
    long t0, ticks;
} lock_cfg_t;

typedef struct {
    long nev;
    uint32_t digest;
    int nfirst;
    struct { long tick; unsigned star, pitch, vel; } first[LOCK_FIRST];
} lock_res_t;

static uint32_t lock_mix(uint32_t h, uint32_t w)    /* FNV-1a over the four bytes of w */
{
    int b;
    for (b = 0; b < 4; b++) {
        h ^= (w >> (8 * b)) & 0xFFu;
        h *= 16777619u;
    }
    return h;
}

static void lock_run(const lock_cfg_t *L, lock_res_t *R)
{
    con_cfg_t cfg;
    con_state_t s;
    con_event_t out[CON_MAX_STARS];
    uint32_t h = 2166136261u;
    long k;
    int i, j, n;

    memset(&cfg, 0, sizeof cfg);
    cfg.stars = L->catalog >= 0 ? &con_stars[con_cat_start[L->catalog]] : L->custom;
    cfg.n_stars = (uint8_t)L->nstars;
    for (i = 0; i < 3; i++) {
        cfg.rate[i] = L->rate[i];
        cfg.tilt[i] = L->tilt[i];
    }
    cfg.dens_thr = (uint16_t)L->dens_thr;
    cfg.entropy_q15 = (uint16_t)L->entropy_q15;
    cfg.spread = (uint8_t)L->spread;
    cfg.base_vel = (uint8_t)L->vel;
    cfg.poly = (uint8_t)L->poly;
    cfg.gate_ticks = (uint8_t)L->gate_ticks;
    cfg.base_oct = (int8_t)L->oct;
    for (i = 0; i < 12; i++)
        cfg.snap[i] = (int8_t)L->snap[i];
    con_reset(&s, &cfg, 0);
    R->nev = 0;
    R->nfirst = 0;
    for (k = 0; k < L->ticks; k++) {
        n = con_tick(&s, &cfg, (uint32_t)(L->t0 + k), out);
        for (j = 0; j < n; j++) {
            h = lock_mix(h, (uint32_t)(L->t0 + k));
            h = lock_mix(h, (uint32_t)out[j].star | (uint32_t)out[j].pitch << 8 | (uint32_t)out[j].vel << 16);
            if (R->nfirst < LOCK_FIRST) {
                R->first[R->nfirst].tick = L->t0 + k;
                R->first[R->nfirst].star = out[j].star;
                R->first[R->nfirst].pitch = out[j].pitch;
                R->first[R->nfirst].vel = out[j].vel;
                R->nfirst++;
            }
            R->nev++;
        }
    }
    R->digest = h;
}

#endif
