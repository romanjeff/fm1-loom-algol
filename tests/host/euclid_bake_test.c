/* SPDX-License-Identifier: GPL-3.0-only */
/* euclid_bake (G7: the bake freezes what is heard): the properties the Calc III oracle does not cover (idempotence, mixed
 * steps and the 4-note limit, the same-pitch rule against a step, a condition kept, kit sound numbers, REPLACE, every
 * generator off in either mode, nothing to bake, NOR inside the loop window, the pattern header and the cells outside the
 * window untouched). The live parity is gen_euclid_live_test.c t_bake_equals_live. */
#include <stdio.h>
#include <string.h>
#include "euclid.h"

#define W 16                                          /* the loop window of the properties below: the generators there have 16 steps or fewer, as before (G7 tiles them) */
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static void init(step_t *st)
{
    int i;
    memset(st, 0, NSTEP * sizeof *st);
    for (i = 0; i < NSTEP; i++)
        st[i].vel = 100;
}
static int cnt(const step_t *st, int kit)
{
    int i, n = 0;
    for (i = 0; i < NSTEP; i++)
        n += kit ? (st[i].note[0] | st[i].note[1]) != 0 : st[i].note[0] != 0;
    return n;
}
static gen_eg_t eg(int en, int pulses, int steps, int rot, int note, int vel)
{
    gen_eg_t g;
    g.en = (uint8_t)en;
    g.pulses = (uint8_t)pulses;
    g.steps = (uint8_t)steps;
    g.rot = (int8_t)rot;
    g.note = (uint8_t)note;
    g.vel = (uint8_t)vel;
    return g;
}
static void fresh(gen_eu_t *c) { memset(c, 0, sizeof *c); }
static int first_hit(const step_t *st, int note, int want)   /* the first cell (of W) that holds note (want 1) or none (0) */
{
    int i;
    for (i = 0; i < W; i++)
        if ((st[i].note[0] == note) == want)
            return i;
    return -1;
}

static int t_basic(void)
{
    static step_t st[NSTEP + 1], snap[NSTEP];
    gen_eu_t c;
    euclid_stats_t ss;
    int k, m;
    fresh(&c);
    c.g[0] = eg(1, 5, 16, 0, 60, 100);
    init(st);
    st[NSTEP].note[0] = 99;                         /* a cell after the 64: never touched */
    euclid_bake(st, 0, W, &c, 0, 0, &ss);
    CHECK(st[NSTEP].note[0] == 99);
    CHECK(cnt(st, 0) == 5 && ss.added == 5 && ss.removed == 0 && ss.dropped == 0 && ss.merged == 0 && ss.pulses == 5);
    m = first_hit(st, 60, 0);                       /* a cell without a pulse, with a component and no notes: byte-identical */
    CHECK(m >= 0);
    st[m].comp = 2;
    memcpy(snap, st, sizeof snap);
    euclid_bake(st, 0, W, &c, 0, 0, &ss);
    CHECK(!memcmp(snap, st, sizeof snap));          /* a second bake changes nothing (each pulse is the step's note now) */
    CHECK(ss.removed == 0 && ss.added == 0 && ss.pulses == 5);
    /* a hit step the user decorated keeps its fields and its length; the louder of its velocity and the pulse's */
    k = first_hit(st, 60, 1);
    st[k].comp = 3;
    st[k].cond = 50;
    st[k].nudge = -4;
    st[k].vel = 33;
    st[k].len = 9;
    c.g[0].vel = 90;
    euclid_bake(st, 0, W, &c, 0, 0, 0);
    CHECK(st[k].comp == 3 && st[k].cond == 50 && st[k].nudge == -4 && st[k].vel == 90 && st[k].len == 9 && st[k].note[0] == 60 &&
          st[k].note[1] == 0);
    st[k].vel = 120;
    euclid_bake(st, 0, W, &c, 0, 0, 0);
    CHECK(st[k].vel == 120 && st[k].note[1] == 0);
    /* G7 has no ownership: a step note of the generator's pitch where it does not pulse is heard, so it stays; the
     * generator's new note joins the old ones, which stay too (they are the steps now) */
    st[m].note[0] = 60;
    st[m].vel = 80;
    c.g[0].note = 64;
    euclid_bake(st, 0, W, &c, 0, 0, &ss);
    CHECK(st[m].note[0] == 60 && st[m].note[1] == 0 && st[m].vel == 80);
    CHECK(st[k].note[0] == 60 && st[k].note[1] == 64 && ss.added == 5 && ss.removed == 0);
    return 0;
}

static int t_off_and_replace(void)
{
    static step_t st[NSTEP], snap[NSTEP];
    gen_eu_t c;
    euclid_stats_t ss;
    int rp;
    for (rp = 0; rp < 2; rp++) {                     /* every generator off, either mode: the steps play live, nothing changes */
        init(st);
        fresh(&c);
        c.replace = (uint8_t)rp;
        c.g[0] = eg(0, 4, 16, 0, 50, 100);
        st[3].note[0] = 70;
        st[5].note[0] = 50;
        memcpy(snap, st, sizeof snap);
        euclid_bake(st, 0, W, &c, 0, 0, &ss);
        CHECK(!memcmp(snap, st, sizeof snap) && ss.pulses == 0 && ss.removed == 0 && ss.added == 0);
    }
    init(st);                                        /* REPLACE: Euclid alone in the window, the user's notes and decorations go */
    fresh(&c);
    st[3].note[0] = 70;
    st[3].vel = 50;
    st[3].comp = 2;
    st[7].comp = 4;                                  /* a note-less step without a pulse: silent either way, untouched */
    st[20].note[0] = 71;                             /* outside the window: untouched */
    c.replace = 1;
    c.g[0] = eg(1, 4, 16, 0, 50, 100);
    euclid_bake(st, 0, W, &c, 0, 0, &ss);
    CHECK(cnt(st, 0) == 5 && ss.removed == 1 && ss.added == 4);
    CHECK(st[3].comp == 0 && st[3].note[0] == 0 && st[3].vel == 100);
    CHECK(st[7].comp == 4 && st[20].note[0] == 71);
    init(st);                                        /* REPLACE with a generator on and no pulse: silence is what is heard */
    st[3].note[0] = 70;
    c.g[0] = eg(1, 0, 16, 0, 50, 100);
    euclid_bake(st, 0, W, &c, 0, 0, &ss);
    CHECK(cnt(st, 0) == 0 && ss.removed == 1 && ss.pulses == 0);
    return 0;
}

static int t_mixed(void)
{
    static step_t st[NSTEP];
    gen_eu_t c;
    euclid_stats_t ss;
    init(st);
    fresh(&c);
    c.g[0] = eg(1, 16, 16, 0, 61, 110);
    c.g[1] = eg(1, 16, 16, 0, 62, 100);
    st[0].note[0] = 70;
    st[0].note[1] = 71;
    st[0].note[2] = 72;
    st[0].vel = 90;
    st[0].len = 5;
    euclid_bake(st, 0, W, &c, 0, 0, &ss);              /* three user notes leave room for one; other pitches: the step's velocity */
    CHECK(st[0].note[0] == 70 && st[0].note[1] == 71 && st[0].note[2] == 72 && st[0].note[3] == 61);
    CHECK(st[0].vel == 90 && st[0].len == 5);
    CHECK(ss.dropped == 1 && ss.merged == 0 && ss.added == 31 && ss.pulses == 32);
    CHECK(st[1].note[0] == 61 && st[1].note[1] == 62 && st[1].vel == 110);
    init(st);                                        /* the same note from two generators is one note, the louder velocity */
    fresh(&c);
    c.g[0] = eg(1, 16, 16, 0, 61, 80);
    c.g[1] = eg(1, 16, 16, 0, 61, 110);
    euclid_bake(st, 0, W, &c, 0, 0, &ss);
    CHECK(ss.merged == 16 && ss.added == 16 && ss.pulses == 16);
    CHECK(st[0].note[0] == 61 && st[0].note[1] == 0 && st[0].vel == 110);
    init(st);                                        /* a step's pitch and a pulse of it: once, at the louder; a fourth note is */
    fresh(&c);                                       /* no reason to drop a merged pulse */
    c.g[0] = eg(1, 16, 16, 0, 61, 110);
    st[0].note[0] = 70;
    st[0].note[1] = 61;
    st[0].note[2] = 72;
    st[0].note[3] = 73;
    st[0].vel = 50;
    st[1].note[0] = 61;
    st[1].vel = 127;
    euclid_bake(st, 0, W, &c, 0, 0, &ss);
    CHECK(st[0].note[0] == 70 && st[0].note[1] == 61 && st[0].note[2] == 72 && st[0].note[3] == 73 && st[0].vel == 110);
    CHECK(st[1].note[0] == 61 && st[1].note[1] == 0 && st[1].vel == 127);
    CHECK(ss.dropped == 0 && ss.added == 14);
    return 0;
}

/* a pulse merged into a conditioned step keeps the step's condition (one per step; owner-confirmed) */
static int t_condition_kept(void)
{
    static step_t st[NSTEP];
    gen_eu_t c;
    init(st);
    fresh(&c);
    c.g[0] = eg(1, 16, 16, 0, 61, 100);
    st[2].note[0] = 70;
    st[2].cond = 5;
    st[2].comp = 3;
    st[2].cval = 1;
    euclid_bake(st, 0, W, &c, 0, 0, 0);
    CHECK(st[2].note[0] == 70 && st[2].note[1] == 61 && st[2].cond == 5 && st[2].comp == 3 && st[2].cval == 1);
    CHECK(st[3].cond == 0 && st[3].note[0] == 61);
    return 0;
}

static int t_window_and_header(void)
{
    static tpat_t p;
    gen_eu_t c;
    int lf, le;
    pattern_init(&p);                                /* NOR fills the loop window only (G7: the generators sound nowhere else) */
    p.len = 16;
    p.lstart = 2;
    p.lend = 9;
    p.groove = 7;
    p.nlen = 33;
    p.st[0].note[0] = 40;                            /* outside the window: never heard, untouched */
    p.st[12].note[0] = 41;
    fresh(&c);
    c.logic = EL_NOR;
    c.g[0] = eg(1, 4, 16, 0, 60, 100);
    pat_loop(&p, &lf, &le);
    CHECK(lf == 2 && le == 9);
    euclid_bake(p.st, lf, le, &c, 0, 0, 0);
    CHECK(p.len == 16 && p.lstart == 2 && p.lend == 9 && p.groove == 7 && p.nlen == 33 && p.scale == TS_1);
    CHECK(cnt(p.st, 0) == 7);                        /* the window 2..8 less the hits at its steps 1 and 5 (cells 2 and 6), and the two outside */
    CHECK(p.st[0].note[0] == 40 && p.st[1].note[0] == 0 && p.st[2].note[0] == 0 && p.st[3].note[0] == 60 &&
          p.st[6].note[0] == 0 && p.st[8].note[0] == 60 && p.st[9].note[0] == 0 && p.st[12].note[0] == 41 && p.st[63].note[0] == 0);
    c.logic = EL_OR;                                 /* REPLACE leaves the outside alone too */
    c.replace = 1;
    euclid_bake(p.st, lf, le, &c, 0, 0, 0);
    CHECK(p.st[0].note[0] == 40 && p.st[12].note[0] == 41 && p.st[3].note[0] == 0 && p.st[2].note[0] == 60);
    return 0;
}

static int t_kit(void)
{
    static step_t st[NSTEP];
    gen_eu_t c;
    int n, s;
    init(st);                                        /* two sounds on one step: both bits, the louder velocity */
    fresh(&c);
    c.g[0] = eg(1, 4, 16, 0, 1, 120);
    c.g[1] = eg(1, 16, 16, 0, 3, 70);
    euclid_bake(st, 0, W, &c, 1, 0, 0);
    CHECK(st[0].note[0] == 0x05 && st[0].note[1] == 0 && st[0].note[2] == 0 && st[0].note[3] == 0 && st[0].vel == 120);
    CHECK(st[1].note[0] == 0x04 && st[1].vel == 70);
    init(st);                                        /* overlay keeps the user's other sound and its velocity */
    st[0].note[0] = 0x02;
    st[0].vel = 99;
    c.g[1].en = 0;
    euclid_bake(st, 0, W, &c, 1, 0, 0);
    CHECK(st[0].note[0] == 0x03 && st[0].vel == 99);
    st[0].vel = 60;                                  /* the user's kick and a pulse of it: one kick, at the louder */
    euclid_bake(st, 0, W, &c, 1, 0, 0);
    CHECK(st[0].note[0] == 0x03 && st[0].vel == 120);
    c.g[0].en = 0;                                   /* generators off: nothing changes (no ownership: the kick is the step's now) */
    euclid_bake(st, 0, W, &c, 1, 0, 0);
    CHECK(st[0].note[0] == 0x03 && st[0].vel == 120);
    init(st);                                        /* replace wipes the user's sounds */
    fresh(&c);
    c.replace = 1;
    c.g[0] = eg(1, 4, 16, 0, 1, 100);
    st[0].note[0] = 0x02;
    st[0].vel = 99;
    st[1].note[0] = 0x02;
    euclid_bake(st, 0, W, &c, 1, 0, 0);
    CHECK(st[0].note[0] == 0x01 && st[0].vel == 100 && st[1].note[0] == 0);
    for (n = 1; n <= NDRUM; n++) {                   /* sound n is bit n-1 of the cell, sounds 9 to 11 in note[1] */
        init(st);
        fresh(&c);
        c.g[0] = eg(1, 16, 16, 0, n, 100);
        euclid_bake(st, 0, W, &c, 1, 0, 0);
        for (s = 0; s < 16; s++) {
            CHECK(kit_mask(&st[s]) == (1u << (n - 1)) && kit_has(&st[s], n));
            CHECK(st[s].note[2] == 0 && st[s].note[3] == 0);
        }
        CHECK(kit_mask(&st[16]) == 0);
    }
    return 0;
}

static int t_clamp_on_read(void)
{
    static step_t st[NSTEP];
    gen_eu_t c;
    euclid_stats_t ss;
    int s;
    init(st);                                        /* a synth note 0 plays nothing */
    fresh(&c);
    c.g[0] = eg(1, 16, 16, 0, 0, 100);
    euclid_bake(st, 0, W, &c, 0, 0, &ss);
    CHECK(cnt(st, 0) == 0 && ss.pulses == 0);
    init(st);                                        /* a kit value above 11 plays sound 11, 0 plays sound 1 */
    fresh(&c);
    c.g[0] = eg(1, 16, 16, 0, 12, 100);
    euclid_bake(st, 0, W, &c, 1, 0, 0);
    for (s = 0; s < 16; s++)
        CHECK(st[s].note[0] == 0 && st[s].note[1] == 0x04);
    init(st);
    fresh(&c);
    c.g[0] = eg(1, 16, 16, 0, 0, 100);
    euclid_bake(st, 0, W, &c, 1, 0, 0);
    for (s = 0; s < 16; s++)
        CHECK(st[s].note[0] == 0x01 && st[s].note[1] == 0);
    return 0;
}

static int t_masks(void)
{
    gen_eu_t c;
    eu64_t a[GEN_NEU], b[GEN_NEU];
    int i;
    fresh(&c);
    c.logic = EL_XOR;
    c.g[0] = eg(1, 3, 8, 0, 60, 100);
    c.g[1] = eg(1, 5, 12, 1, 62, 100);
    c.g[2] = eg(0, 7, 9, 0, 64, 100);
    euclid_masks(&c, 0, 64, a);
    euclid_combine_tiled(c.g, c.logic, 0, 64, b);
    for (i = 0; i < GEN_NEU; i++)
        CHECK(a[i].lo == b[i].lo && a[i].hi == b[i].hi);
    CHECK(euclid_any_enabled(&c) == 1);
    c.g[0].en = c.g[1].en = 0;
    CHECK(euclid_any_enabled(&c) == 0);
    return 0;
}

/* G7: the bake writes the tiled cycle over the loop window: a short generator repeats, restarts at the window's first cell
 * and stops at its end; nothing is written outside it */
static int t_tiled_window(void)
{
    static step_t st[NSTEP];
    gen_eu_t c;
    euclid_stats_t ss;
    eu64_t r = euclid_rhythm(2, 5, 0);
    int i;
    fresh(&c);
    c.g[0] = eg(1, 2, 5, 0, 60, 100);
    init(st);
    euclid_bake(st, 0, 16, &c, 0, 0, &ss);              /* 5 on 16: 1-5, 1-5, 1-5, 1 */
    for (i = 0; i < NSTEP; i++)
        CHECK((st[i].note[0] == 60) == (i < 16 && eu_bit(r, i % 5)));
    CHECK(ss.added == 7);                            /* 2 + 2 + 2 + the first step's hit */
    init(st);
    euclid_bake(st, 4, 12, &c, 0, 0, &ss);              /* a loop 5..12: step 1 is cell 4 */
    for (i = 0; i < NSTEP; i++)
        CHECK((st[i].note[0] == 60) == (i >= 4 && i < 12 && eu_bit(r, (i - 4) % 5)));
    return 0;
}

/* G7 fix round: a step of pulses alone sits out the brain (TONALITY "ignore progression"), as live pulses do; a kit's, an
 * emptied one and a step with the user's notes do not take it */
static int t_brain(void)
{
    static step_t st[NSTEP];
    gen_eu_t c;
    init(st);
    fresh(&c);
    c.g[0] = eg(1, 4, 16, 0, 60, 100);              /* cells 0 4 8 12 */
    st[4].note[0] = 64;                              /* the user's: its own tricks (none) */
    st[4].comp2 = SC_HOLD;
    euclid_bake(st, 0, W, &c, 0, 0, 0);
    CHECK(st[0].comp == SC_TONALITY && st[0].cval == 0 && st[0].comp2 == 0 && st[0].note[0] == 60);
    CHECK(st[4].comp == 0 && st[4].comp2 == SC_HOLD && st[4].note[1] == 60);
    CHECK(st[1].comp == 0);
    init(st);                                        /* a kit: no brain, no trick */
    c.g[0].note = 1;
    euclid_bake(st, 0, W, &c, 1, 0, 0);
    CHECK(kit_mask(&st[0]) == 1u && st[0].comp == 0);
    init(st);                                        /* REPLACE: an emptied step has no notes, no trick */
    c.g[0].note = 60;
    c.replace = 1;
    st[1].note[0] = 70;
    euclid_bake(st, 0, W, &c, 0, 0, 0);
    CHECK(st[1].note[0] == 0 && st[1].comp == 0 && st[0].comp == SC_TONALITY);
    return 0;
}

/* the same-pitch rule on what the step's note sounds (opt->fin, here: two semitones up, as a brain would move it) */
static int up2(void *ctx, int cell, const step_t *st, int note)
{
    (void)ctx;
    (void)cell;
    (void)st;
    return note + 2;
}
static int t_fin_and_dry(void)
{
    static step_t st[NSTEP], snap[NSTEP];
    gen_eu_t c;
    euclid_bake_opt_t op = {up2, 0, 0};
    euclid_stats_t ss;
    init(st);
    fresh(&c);
    c.g[0] = eg(1, 16, 16, 0, 60, 110);
    st[0].note[0] = 58;                              /* sounds 60: the pulse's pitch, once, at the louder */
    st[0].vel = 70;
    st[1].note[0] = 60;                              /* sounds 62: the pulse's 60 is another pitch, it joins */
    st[1].vel = 70;
    euclid_bake(st, 0, W, &c, 0, &op, &ss);
    CHECK(st[0].note[0] == 58 && st[0].note[1] == 0 && st[0].vel == 110);
    CHECK(st[1].note[0] == 60 && st[1].note[1] == 60 && st[1].vel == 70);
    init(st);                                        /* dry: the stats, nothing written */
    st[3].note[0] = 40;
    memcpy(snap, st, sizeof snap);
    op.fin = 0;
    op.dry = 1;
    euclid_bake(st, 0, W, &c, 0, &op, &ss);
    CHECK(!memcmp(snap, st, sizeof snap) && ss.pulses == 16 && ss.added == 16);
    c.g[0].en = 0;
    euclid_bake(st, 0, W, &c, 0, &op, &ss);
    CHECK(ss.pulses == 0 && ss.removed == 0);
    return 0;
}

int main(void)
{
    if (t_basic() || t_off_and_replace() || t_mixed() || t_condition_kept() || t_window_and_header() || t_kit() ||
        t_clamp_on_read() || t_masks() || t_tiled_window() || t_brain() || t_fin_and_dry())
        return 1;
    printf("euclid_bake: all ok\n");
    return 0;
}
