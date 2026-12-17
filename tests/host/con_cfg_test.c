/* SPDX-License-Identifier: GPL-3.0-only */
/* con_params_default and con_cfg_build against independent references (libm, the engine's helpers), every byte value of
 * every field (the clamps), the kit view, the spin ceilings, a short run, and the defaults Part 1's gen_defaults writes.
 * Host only. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pattern.h"
#include "constellation.h"
#include "con_tables.h"

static int fails;
#define CHECK(c) do { if (!(c) && fails++ < 30) printf("FAIL line %d: %s\n", __LINE__, #c); } while (0)

static unsigned clampu(unsigned v, unsigned lo, unsigned hi) { return v < lo ? lo : v > hi ? hi : v; }

static void t_defaults(void)
{
    con_params_t p;
    con_cfg_t c;
    int32_t r[3];
    int i;

    con_params_default(&p);
    CHECK(p.catalog == 0 && p.spin == CON_SPIN_DEFAULT && p.tilt == 64 && p.density == 100 && p.spread == 3);
    CHECK(p.vel == 100 && p.entropy == 0 && p.gate == 50 && p.poly == 3 && p.oct == 4 && p.scale_mask == 0 && p.root == 0);
    CHECK(p.kit == 0);
    con_cfg_build(&c, &p);
    con_spin_rates(CON_SPIN_DEFAULT, r);
    CHECK(c.stars == &con_stars[0] && c.n_stars == 16);                  /* Orion: 16 stars of its stick figure */
    CHECK(c.rate[0] == r[0] && c.rate[1] == r[1] && c.rate[2] == r[2]);
    CHECK(c.tilt[0] == 0 && c.tilt[1] == 0 && c.tilt[2] == 0);
    CHECK(c.dens_thr == 65535u && c.entropy_q15 == 0 && c.spread == 3 && c.base_vel == 100 && c.poly == 3);
    CHECK(c.gate_ticks == 48 && c.base_oct == 4);
    for (i = 0; i < 12; i++)
        CHECK(c.snap[i] == 0);
}

static void t_fields(void)
{
    con_params_t p;
    con_cfg_t c;
    unsigned v;
    int k;

    for (v = 0; v <= 255; v++) {
        unsigned e = v > 100 ? 100 : v;
        con_params_default(&p);

        p.entropy = (uint8_t)v;                                 /* entropy: round(e / 100 * 32768), no ties exist */
        con_cfg_build(&c, &p);
        CHECK(c.entropy_q15 == (unsigned)llround((double)e / 100.0 * 32768.0));
        con_params_default(&p);

        p.density = (uint8_t)v;                                 /* density: floor(pct * 65535 / 100), 100 and more: off */
        con_cfg_build(&c, &p);
        CHECK(c.dens_thr == (e >= 100 ? 65535u : (unsigned)((unsigned long)e * 65535ul / 100ul)));
        con_params_default(&p);

        p.tilt = (uint8_t)v;                                    /* tilt: 7 bits, 64 = none */
        con_cfg_build(&c, &p);
        CHECK(c.tilt[2] == (uint32_t)((int64_t)((int)(v & 127u) - 64) * 33554432LL) && c.tilt[0] == 0 && c.tilt[1] == 0);
        con_params_default(&p);

        p.vel = (uint8_t)v;
        p.poly = (uint8_t)v;
        p.spread = (uint8_t)v;
        p.oct = (int8_t)((int)v - 128);
        con_cfg_build(&c, &p);
        CHECK(c.base_vel == clampu(v, 1, 127) && c.poly == clampu(v, 1, CON_MAX_STARS) && c.spread == clampu(v, 1, 8));
        CHECK(c.base_oct == ((int)v - 128 < -1 ? -1 : (int)v - 128 > 9 ? 9 : (int)v - 128));
        con_params_default(&p);

        p.gate = (uint8_t)v;                                    /* synth gate 1..100, 100 = hold (0 ticks) */
        con_cfg_build(&c, &p);
        CHECK(c.gate_ticks == con_gate_ticks((int)clampu(v, 1, 100)));
        CHECK((clampu(v, 1, 100) == 100) == (c.gate_ticks == 0));
        p.kit = 1;                                              /* kit gate 4..99: never a hold */
        con_cfg_build(&c, &p);
        CHECK(c.gate_ticks == con_gate_ticks((int)clampu(v, 4, 99)) && c.gate_ticks != 0);
        con_params_default(&p);

        p.catalog = (uint8_t)v;                                 /* an unknown catalog reads as the first */
        con_cfg_build(&c, &p);
        k = v < CON_NUM_CATALOGS ? (int)v : 0;
        CHECK(c.stars == &con_stars[con_cat_start[k]] && c.n_stars == con_cat_start[k + 1] - con_cat_start[k]);
        CHECK(c.n_stars >= 3 && c.n_stars <= CON_MAX_STARS);
    }
}

static void t_scale_and_kit(void)
{
    con_params_t p;
    con_cfg_t c;
    int8_t ref[12];
    unsigned root;
    int i;

    con_params_default(&p);
    p.scale_mask = 0x0AB5u;
    for (root = 0; root <= 255; root++) {
        p.root = (uint8_t)root;
        con_cfg_build(&c, &p);
        con_build_snap(0x0AB5u, (int)clampu(root, 0, 11), ref);
        CHECK(memcmp(c.snap, ref, 12) == 0);
    }
    p.kit = 1;                                                  /* a kit: spread 8, octave 0, no snap whatever the record says */
    p.spread = 1;
    p.oct = 9;
    p.root = 7;
    con_cfg_build(&c, &p);
    CHECK(c.spread == 8 && c.base_oct == 0);
    for (i = 0; i < 12; i++)
        CHECK(c.snap[i] == 0);
}

static void t_spin_ceiling(void)
{
    con_params_t p;
    con_cfg_t c;
    int32_t r[3];
    unsigned s, idx2pi = 0;

    con_params_default(&p);
    p.spin = 255;
    con_cfg_build(&c, &p);                                      /* synth */
    con_spin_rates(CON_SPIN_MAX_SYNTH, r);
    CHECK(c.rate[0] == r[0] && c.rate[1] == r[1] && c.rate[2] == r[2]);
    p.kit = 1;
    con_cfg_build(&c, &p);                                      /* kit */
    con_spin_rates(CON_SPIN_MAX_KIT, r);
    CHECK(c.rate[0] == r[0] && c.rate[1] == r[1] && c.rate[2] == r[2]);
    for (s = 0; s <= 255; s++) {                                /* the last index whose every axis is within 2 pi rad/beat */
        con_spin_rates(s, r);
        if ((uint32_t)r[0] <= CON_DELTA_2PI && (uint32_t)r[1] <= CON_DELTA_2PI && (uint32_t)r[2] <= CON_DELTA_2PI)
            idx2pi = s;
    }
    CHECK(CON_SPIN_MAX_KIT <= idx2pi);                           /* the kit's ceiling never allows more than 2 pi per axis */
    CHECK(CON_SPIN_MAX_KIT <= CON_SPIN_MAX_SYNTH && CON_SPIN_MAX_SYNTH <= 255u);
    p.spin = 3;                                                 /* below the ceiling: untouched */
    p.kit = 0;
    con_cfg_build(&c, &p);
    con_spin_rates(3, r);
    CHECK(c.rate[2] == r[2]);
}

static void t_run(void)
{
    con_params_t p;
    con_cfg_t c;
    con_state_t s;
    con_event_t ev[CON_MAX_STARS];
    long k, n = 0, nsynth;
    int j, bad = 0;

    con_params_default(&p);
    con_cfg_build(&c, &p);
    con_reset(&s, &c, 0);
    for (k = 0; k < 20000; k++) {
        int m = con_tick(&s, &c, (uint32_t)k, ev);
        for (j = 0; j < m; j++)
            bad += ev[j].pitch < 48 || ev[j].pitch > 83 || ev[j].vel < 1 || ev[j].vel > 127;   /* oct 4, spread 3: 48..83 */
        n += m;
    }
    CHECK(n > 50 && n < 600 && bad == 0);                       /* golden rate_default_orion: 152 events in 20000 ticks at poly 4 */
    nsynth = n;
    p.kit = 1;
    con_cfg_build(&c, &p);
    con_reset(&s, &c, 0);
    n = 0;
    bad = 0;
    for (k = 0; k < 20000; k++) {
        int m = con_tick(&s, &c, (uint32_t)k, ev);
        for (j = 0; j < m; j++)
            bad += ev[j].pitch > 95;                            /* the kit's pitch level */
        n += m;
    }
    CHECK(n > 50 && bad == 0);
    printf("con_cfg: default run %ld events (synth), %ld events (kit) in 20000 ticks\n", nsynth, n);
}

static void t_part1_defaults(void)
{
    gen_t g;
    con_params_t p;

    gen_defaults(&g, GK_STARS, 0);
    con_params_default(&p);
    CHECK(g.kind == GK_STARS);
    CHECK(g.st.catalog == p.catalog && g.st.spin == p.spin && g.st.tilt == p.tilt && g.st.density == p.density);
    CHECK(g.st.spread == p.spread && g.st.vel == p.vel && g.st.entropy == p.entropy && g.st.poly == p.poly);
    CHECK(gen_gate_use(&g.st, 0) == p.gate && gen_oct(&g.st) == p.oct && gen_root(&g.st) == p.root);
    CHECK(GEN_SPIN_DEF == (int)CON_SPIN_DEFAULT && GEN_TILT_DEF == 64);
}

int main(void)
{
    t_defaults();
    t_fields();
    t_scale_and_kit();
    t_spin_ceiling();
    t_run();
    t_part1_defaults();
    printf("con_cfg: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
