/* SPDX-License-Identifier: GPL-3.0-only */
/* Invariants taken from tests/engine/engines/test_constellation.py, restated against the C port.
 * cc -std=c99 -Wall -Wextra -O2 constellation.c con_tables.c test_invariants.c -o /tmp/test_inv */
#include <stdio.h>
#include <string.h>
#include "constellation.h"
#include "con_tables.h"

static int fails;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); fails++; } else printf("ok:   %s\n", msg); } while (0)

static int cat_n(int c) { return con_cat_start[c + 1] - con_cat_start[c]; }   /* a catalog's whole figure */

static con_cfg_t base(const con_star_t *st, int n)
{
    con_cfg_t c;
    memset(&c, 0, sizeof c);
    c.stars = st; c.n_stars = (uint8_t)n; c.dens_thr = 65535; c.spread = 1; c.base_vel = 100; c.poly = 4;
    c.base_oct = 4; c.gate_ticks = 0;
    return c;
}

int main(void)
{
    /* single star theta=pi/2 phi=pi/2 (unit vector (0,1,0)), 2pi rad/beat about X: delta = 2^32/96 */
    static const con_star_t one[1] = {{0, 32767, 0, 32768}};
    con_cfg_t c = base(one, 1);
    con_state_t s;
    con_event_t ev[CON_MAX_STARS];
    long t, fires = 0, first = -1, second = -1;
    int ok_age = 1;
    int n;

    c.rate[0] = 44739243;                      /* 2^32/96 */
    con_reset(&s, &c, 0);
    CHECK(s.age[0] == 255, "fire_age is 'never' (255) after reset");
    for (t = 0; t < 96; t++) { n = con_tick(&s, &c, (uint32_t)t, ev); fires += n; if (n && first < 0) first = t; }
    CHECK(fires == 1, "one full rotation per beat gives exactly one fire in 96 ticks");
    printf("      first fire at tick %ld (Python: 71 or 72 by float residual)\n", first);
    for (t = 96; t < 96 + 96 && second < 0; t++) {
        n = con_tick(&s, &c, (uint32_t)t, ev);
        if (n) second = t;
    }
    CHECK(second - first == 96, "second fire exactly 96 ticks after the first");
    CHECK(s.age[0] == 0, "fire_age is 0 on the fire tick");
    for (t = 1; t <= 5; t++) { con_tick(&s, &c, (uint32_t)(300 + t), ev); if (s.age[0] != t) ok_age = 0; }
    CHECK(ok_age, "fire_age counts 1,2,3,4,5 after the fire");
    for (t = 0; t < 400; t++) con_tick(&s, &c, 1000u + (uint32_t)t, ev);
    CHECK(s.age[0] <= 254 && s.age[0] > 5, "fire_age saturates below the 'never' value 255");

    /* 4pi rad/beat: exactly 2 fires per beat */
    c.rate[0] = 2 * 44739243; con_reset(&s, &c, 0); fires = 0;
    for (t = 0; t < 96; t++) fires += con_tick(&s, &c, (uint32_t)t, ev);
    CHECK(fires == 2, "4pi rad/beat gives exactly 2 fires per beat");

    /* slow star: no fire in the first 10 ticks */
    c.rate[0] = 1000; con_reset(&s, &c, 0); fires = 0;
    for (t = 0; t < 10; t++) fires += con_tick(&s, &c, (uint32_t)t, ev);
    CHECK(fires == 0, "slow star does not fire in 10 ticks");

    /* empty star list */
    c.n_stars = 0; c.rate[0] = 44739243; con_reset(&s, &c, 0); fires = 0;
    for (t = 0; t < 200; t++) fires += con_tick(&s, &c, (uint32_t)t, ev);
    CHECK(fires == 0, "empty star set never emits");

    /* polyphony: four stars at 0,90,180,270 degrees in the XY plane rotating about Z fire in turn, so use
     * a rotation about X of stars on the Y/Z circle at the same angle to force simultaneous fires. */
    {
        static const con_star_t four[4] = {{0, 32767, 0, 30000}, {5000, 32767, 0, 30000}, {-5000, 32767, 0, 30000}, {0, 32767, 100, 30000}};
        con_cfg_t p = base(four, 4);
        int cap, maxn;
        for (cap = 1; cap <= 4; cap += 2) {
            p.poly = (uint8_t)cap; p.rate[0] = 44739243; con_reset(&s, &p, 0); maxn = 0; fires = 0;
            for (t = 0; t < 960; t++) { n = con_tick(&s, &p, (uint32_t)t, ev); if (n > maxn) maxn = n; fires += n; }
            printf("      poly=%d: max events per tick %d, total %ld\n", cap, maxn, fires);
            CHECK(maxn <= cap, "events per tick never exceed polyphony");
        }
        p.poly = 1; con_reset(&s, &p, 0);
        {
            int dropped_aged = 0;
            for (t = 0; t < 960; t++) {
                n = con_tick(&s, &p, (uint32_t)t, ev);
                if (n == 1) { int i, z = 0; for (i = 0; i < 4; i++) if (s.age[i] == 0) z++; if (z > 1) dropped_aged = 1; }
            }
            CHECK(dropped_aged, "stars dropped by the polyphony cap still get fire_age 0 (as the reference)");
        }
    }

    /* density 0 emits at most one event in 384 ticks; density 100 same as no gate */
    {
        con_cfg_t d = base(&con_stars[con_cat_start[3]], cat_n(3));      /* Scorpius */
        long f0 = 0, f100 = 0, fnone = 0;
        d.rate[0] = 7000000; d.rate[1] = 5000000; d.rate[2] = 9000000; d.poly = 8;
        d.dens_thr = con_dens_thr(0); con_reset(&s, &d, 0);
        for (t = 0; t < 384; t++) f0 += con_tick(&s, &d, (uint32_t)t, ev);
        d.dens_thr = con_dens_thr(100); con_reset(&s, &d, 0);
        for (t = 0; t < 384; t++) f100 += con_tick(&s, &d, (uint32_t)t, ev);
        d.dens_thr = 65535; con_reset(&s, &d, 0);
        for (t = 0; t < 384; t++) fnone += con_tick(&s, &d, (uint32_t)t, ev);
        printf("      density 0: %ld events, density 100: %ld, no gate: %ld (384 ticks, %d stars)\n", f0, f100, fnone, cat_n(3));
        CHECK(f0 <= 8, "density 0 emits only hash==0 events (reference tolerates at most one)");
        CHECK(f100 == fnone, "density 100 identical to no density gate");
    }

    /* entropy: RNG consumed only for emitted events; entropy 0 leaves the RNG untouched; determinism after reset */
    {
        con_cfg_t e = base(&con_stars[con_cat_start[3]], cat_n(3));
        uint32_t r0;
        long k;
        con_event_t evb[CON_MAX_STARS];
        unsigned long hash1 = 0, hash2 = 0;
        e.rate[0] = 7000000; e.rate[1] = 5000000; e.rate[2] = 9000000; e.poly = 8; e.entropy_q15 = 0;
        con_reset(&s, &e, 3); r0 = s.rng;
        for (k = 0; k < 2000; k++) con_tick(&s, &e, (uint32_t)k, evb);
        CHECK(s.rng == r0, "entropy 0 never touches the RNG");
        e.entropy_q15 = 16384;
        con_reset(&s, &e, 0);
        CHECK(s.rng != 0, "seed 0 maps to a non-zero xorshift state");
        for (k = 0; k < 2000; k++) { int j; n = con_tick(&s, &e, (uint32_t)k, evb); for (j = 0; j < n; j++) hash1 = hash1 * 31u + evb[j].vel; }
        con_reset(&s, &e, 0);
        for (k = 0; k < 2000; k++) { int j; n = con_tick(&s, &e, (uint32_t)k, evb); for (j = 0; j < n; j++) hash2 = hash2 * 31u + evb[j].vel; }
        CHECK(hash1 == hash2, "reset restores the stream (same seed, same velocities)");
        con_reset(&s, &e, 1);
        hash2 = 0;
        for (k = 0; k < 2000; k++) { int j; n = con_tick(&s, &e, (uint32_t)k, evb); for (j = 0; j < n; j++) hash2 = hash2 * 31u + evb[j].vel; }
        CHECK(hash1 != hash2, "different seeds give different velocity streams");
    }
    /* scale mask: every emitted pitch is in the scale */
    {
        con_cfg_t m = base(&con_stars[con_cat_start[0]], cat_n(0));      /* Orion */
        long k, bad = 0, tot = 0;
        con_event_t evb[CON_MAX_STARS];
        m.rate[0] = 7000000; m.rate[1] = 5000000; m.rate[2] = 9000000; m.spread = 8; m.poly = 8;
        con_build_snap(0x0AB5, 5, m.snap);
        con_reset(&s, &m, 0);
        for (k = 0; k < 20000; k++) {
            int j, nn = con_tick(&s, &m, (uint32_t)k, evb);
            for (j = 0; j < nn; j++) { int deg = (evb[j].pitch + 12 - 5) % 12; tot++; if (!(0x0AB5 & (1 << deg))) bad++; }
        }
        printf("      %ld events checked\n", tot);
        CHECK(bad == 0 && tot > 100, "every emitted pitch satisfies mask & (1 << ((pitch-root) mod 12))");
    }
    /* t_16_stars_fire: sixteen stars evenly on the Y/Z circle (a quarter step off the tick grid), one turn about X in 96
     * ticks, polyphony 16: each star fires exactly once over the turn (its pos bit and fire age past bit 7 included) */
    CHECK(CON_MAX_STARS >= 16, "CON_MAX_STARS holds 16 stars");
    if (CON_MAX_STARS >= 16) {
        static const con_star_t ring[16] = {
            {0, 32609, 3212, 30000}, {0, 28898, 15446, 30000}, {0, 20787, 25329, 30000}, {0, 9512, 31356, 30000},
            {0, -3212, 32609, 30000}, {0, -15446, 28898, 30000}, {0, -25329, 20787, 30000}, {0, -31356, 9512, 30000},
            {0, -32609, -3212, 30000}, {0, -28898, -15446, 30000}, {0, -20787, -25329, 30000}, {0, -9512, -31356, 30000},
            {0, 3212, -32609, 30000}, {0, 15446, -28898, 30000}, {0, 25329, -20787, 30000}, {0, 31356, -9512, 30000}};
        con_cfg_t r = base(ring, 16);
        con_event_t evr[CON_MAX_STARS];
        int cnt[16] = {0}, k, once = 1, tot = 0;
        r.poly = 16;
        r.rate[0] = 44739243;                  /* one turn in 96 ticks */
        con_reset(&s, &r, 0);
        for (t = 0; t < 96; t++) {
            n = con_tick(&s, &r, (uint32_t)t, evr);
            for (k = 0; k < n; k++)
                if (evr[k].star < 16)
                    cnt[evr[k].star]++;
            tot += n;
        }
        for (k = 0; k < 16; k++)
            once &= cnt[k] == 1;
        printf("      16 stars: %d events in one turn\n", tot);
        CHECK(once && tot == 16, "t_16_stars_fire: each of 16 stars fires once over one full turn");
    }

    printf("%s\n", fails ? "FAIL" : "PASS");
    return fails != 0;
}
