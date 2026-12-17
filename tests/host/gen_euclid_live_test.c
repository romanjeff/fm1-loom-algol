/* SPDX-License-Identifier: GPL-3.0-only */
/* G7 (Generators 2a, Task 3): Euclid plays live as a layer over the track's own steps. One Euclid cell is one track step at
 * the pattern's SCALE (12 x ts_halves ticks), locked to song position: cell c = first + (n / tps) % (end - first) over the
 * playing pattern's loop window. OVERLAY: the steps play and Euclid plays on top; a step note and a pulse of the same pitch
 * on the same cell sound once, at the louder velocity. REPLACE: only Euclid plays (when a generator is enabled). A record
 * with every generator off (the default) is silent and leaves the steps alone in either mode. Turning the player off
 * removes the pulses and leaves the steps. The expected cells come from euclid_combine_tiled (the oracle).
 *   sh tests/host/gen_euclid_live_test.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
#include "seq.c"
#include "gen_harness.h"
#include "euclid.h"

#define LOOP16 (16u * TG_L16)

static int is_gen_tag(uint32_t tag) { return tag >= TAG_GEN && tag < TAG_GEN + 0x100u; }
static int gen_ons(int trk, int note)        /* generator note-ons of a synth track (note < 0: any) */
{
    int i, n = 0;
    for (i = 0; i < tg_nev; i++)
        n += tg_ev[i].kind == E_ON && tg_ev[i].trk == trk && is_gen_tag(tg_ev[i].tag) && (note < 0 || tg_ev[i].a == note);
    return n;
}
static int step_ons(int trk)                 /* note-ons a step played (TAG_STEP) */
{
    int i, n = 0;
    for (i = 0; i < tg_nev; i++)
        n += tg_ev[i].kind == E_ON && tg_ev[i].trk == trk && (tg_ev[i].tag & TAG_STEP) != 0;
    return n;
}
static int ons_of(int trk, int note)         /* every note-on of that pitch, step or generator */
{
    int i, n = 0;
    for (i = 0; i < tg_nev; i++)
        n += tg_ev[i].kind == E_ON && tg_ev[i].trk == trk && tg_ev[i].a == note;
    return n;
}
static int cell_of(uint32_t t, int halves)   /* the step whose start is nearest to sample t (a tick sounds 0..256 late) */
{
    uint32_t L = TG_L16 * (uint32_t)halves / 2u;
    return (int)((t + L / 2u) / L);
}

static void eu_defaults(gen_t *g, int kit) { gen_defaults(g, GK_EUCLID, kit); }
static void eu_store(int trk, const gen_t *g) { TG_CHECK(gen_store(&tg_P, trk, g) == 0); }
static void eu_gen(gen_t *g, int i, int steps, int pulses, int rot, int note, int vel)
{
    g->eu.g[i].en = 1;
    g->eu.g[i].steps = (uint8_t)steps;
    g->eu.g[i].pulses = (uint8_t)pulses;
    g->eu.g[i].rot = (int8_t)rot;
    g->eu.g[i].note = (uint8_t)note;
    g->eu.g[i].vel = (uint8_t)vel;
}
static void set_note(int trk, int step, int n, int vel)
{
    step_t *st = &tg_P.pat[trk][0].st[step];
    if (tg_par[trk][TP_ENGINE] == EG_DRUMLINE)
        kit_add(st, n);
    else
        st->note[0] = (uint8_t)n;
    st->vel = (uint8_t)vel;
}

/* one generator of 4 pulses in 16 (rotated, so the cells are not just the beats), REPLACE: over one loop, 4 note-ons at the
 * cells euclid_combine_tiled names, its note and velocity, and a timed off each (NOTE length 50 %: half a cell) */
static void t_eu_plays_live(void)
{
    gen_t g;
    eu64_t out[GEN_NEU];
    int i, k = 0, want = 0, c;
    tg_cur = "eu_plays_live";
    tg_reset();
    eu_defaults(&g, 0);
    g.eu.replace = 1;
    eu_gen(&g, 0, 16, 4, 1, 62, 90);
    eu_store(0, &g);
    euclid_combine_tiled(g.eu.g, g.eu.logic, 0, 16, out);
    for (c = 0; c < 16; c++)
        want += eu_bit(out[0], c);
    TG_CHECK(want == 4);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks(LOOP16 - TG_L16 / 2u);
    TG_CHECK(gen_ons(0, -1) == 4);
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == 0) {
            c = cell_of(tg_ev[i].t, 2);
            TG_CHECK(c < 16 && eu_bit(out[0], c));
            TG_CHECK(tg_ev[i].a == 62 && tg_ev[i].b == 90 && tg_ev[i].tag == (TAG_GEN | 0u));
            k++;
        }
    TG_CHECK(k == 4);
    TG_CHECK(tg_count(E_OFF, 0) == 4);
    printf("ok %s\n", tg_cur);
}

/* the default record (every generator off): no generator note in either mode, and the steps play in both */
static void t_eu_default_silent(void)
{
    gen_t g;
    int repl;
    tg_cur = "eu_default_silent";
    for (repl = 0; repl < 2; repl++) {
        tg_reset();
        eu_defaults(&g, 0);
        g.eu.replace = (uint8_t)repl;
        eu_store(0, &g);
        set_note(0, 0, 60, 100);
        set_note(0, 4, 64, 100);
        tg_par[0][TP_PLAYER] = PL_EUCLID;
        tg_start();
        tg_run_blocks(LOOP16 - TG_L16 / 2u);
        TG_CHECK(gen_ons(0, -1) == 0);
        TG_CHECK(step_ons(0) == 2);
        tg_stop();
    }
    /* an unwritten record (all zero bytes: the defaults) too */
    tg_reset();
    set_note(0, 0, 60, 100);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks(LOOP16 - TG_L16 / 2u);
    TG_CHECK(gen_ons(0, -1) == 0 && step_ons(0) == 1);
    printf("ok %s\n", tg_cur);
}

static void overlay_setup(int replace)
{
    gen_t g;
    tg_reset();
    eu_defaults(&g, 0);
    g.eu.replace = (uint8_t)replace;
    eu_gen(&g, 0, 16, 4, 0, 72, 100);
    eu_store(0, &g);
    set_note(0, 2, 60, 100);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks(LOOP16 - TG_L16 / 2u);
}
/* OVERLAY: the step note on cell 2 and the four pulses */
static void t_eu_overlay_steps(void)
{
    tg_cur = "eu_overlay_steps";
    overlay_setup(0);
    TG_CHECK(step_ons(0) == 1 && ons_of(0, 60) == 1);
    TG_CHECK(gen_ons(0, 72) == 4);
    printf("ok %s\n", tg_cur);
}
/* REPLACE: the same steps are silent, the pulses play */
static void t_eu_replace_silences_steps(void)
{
    tg_cur = "eu_replace_silences_steps";
    overlay_setup(1);
    TG_CHECK(step_ons(0) == 0 && ons_of(0, 60) == 0);
    TG_CHECK(gen_ons(0, 72) == 4);
    TG_CHECK(tg_count(E_STEP, 0) >= 15);          /* the playhead goes on */
    printf("ok %s\n", tg_cur);
}

/* OVERLAY, a step C4 and a pulse C4 on cell 0: one C4, at the louder velocity (the step's 60 or 110, the pulse's 100) */
static void same_pitch(int step_vel, int want_vel)
{
    gen_t g;
    int i, n = 0;
    tg_reset();
    eu_defaults(&g, 0);
    eu_gen(&g, 0, 16, 1, 0, 60, 100);              /* one pulse in 16: cell 0 */
    eu_store(0, &g);
    set_note(0, 0, 60, step_vel);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks(LOOP16 - TG_L16 / 2u);
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == 0 && tg_ev[i].a == 60) {
            TG_CHECK(cell_of(tg_ev[i].t, 2) == 0);
            TG_CHECK(tg_ev[i].b == want_vel);
            n++;
        }
    TG_CHECK(n == 1);
    TG_CHECK(tg_count(E_ON, 0) == 1);
}
static void t_eu_same_pitch(void)
{
    gen_t g;
    int i, n = 0;
    tg_cur = "eu_same_pitch";
    same_pitch(60, 100);
    same_pitch(110, 110);
    /* two generators of the same pitch on one cell (no step): once, at the louder */
    tg_reset();
    eu_defaults(&g, 0);
    eu_gen(&g, 0, 16, 1, 0, 64, 70);
    eu_gen(&g, 2, 16, 1, 0, 64, 120);
    eu_store(0, &g);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks(LOOP16 - TG_L16 / 2u);
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == 0) {
            TG_CHECK(tg_ev[i].a == 64 && tg_ev[i].b == 120);
            n++;
        }
    TG_CHECK(n == 1);
    printf("ok %s\n", tg_cur);
}

/* a kit: two generators on sound 3, their cells overlapping (2 in 16 inside 4 in 16): one hit per cell, at the louder */
static void t_eu_kit_merge(void)
{
    gen_t g;
    eu64_t out[GEN_NEU];
    int i, c, want = 0, n = 0;
    tg_cur = "eu_kit_merge";
    tg_reset();
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;
    eu_defaults(&g, 1);
    g.eu.replace = 1;
    eu_gen(&g, 0, 16, 4, 0, 3, 80);
    eu_gen(&g, 1, 16, 2, 0, 3, 110);
    eu_store(0, &g);
    euclid_combine_tiled(g.eu.g, g.eu.logic, 0, 16, out);
    for (c = 0; c < 16; c++)
        want += eu_bit(out[0], c) | eu_bit(out[1], c);
    TG_CHECK(want == 4);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks(LOOP16 - TG_L16 / 2u);
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_DRUM && tg_ev[i].trk == 0) {
            TG_CHECK(tg_ev[i].a == 2);                 /* sound 3 is sound index 2 */
            c = cell_of(tg_ev[i].t, 2);
            TG_CHECK(eu_bit(out[0], c) || eu_bit(out[1], c));
            TG_CHECK(tg_ev[i].b == (eu_bit(out[1], c) ? 110 : 80));
            n++;
        }
    TG_CHECK(n == want);
    /* OVERLAY on a kit: a step's sound 3 (vel 60) and a pulse of sound 3 (vel 100) on cell 0: one hit, at 100 */
    tg_reset();
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;
    eu_defaults(&g, 1);
    eu_gen(&g, 0, 16, 1, 0, 3, 100);
    eu_store(0, &g);
    set_note(0, 0, 3, 60);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks(LOOP16 - TG_L16 / 2u);
    TG_CHECK(tg_count(E_DRUM, 0) == 1);
    TG_CHECK(tg_nth(E_DRUM, 0, 0)->a == 2 && tg_nth(E_DRUM, 0, 0)->b == 100);
    printf("ok %s\n", tg_cur);
}

/* SCALE 2 (two sixteenths a step): the cells advance every 48 ticks; every cell of a full generator sounds once */
static void t_eu_scale(void)
{
    gen_t g;
    int i, n = 0;
    uint32_t prev = 0;
    tg_cur = "eu_scale";
    tg_reset();
    tg_P.pat[0][0].scale = TS_2;
    eu_defaults(&g, 0);
    g.eu.replace = 1;
    eu_gen(&g, 0, 4, 1, 0, 60, 100);               /* cells 0, 4, 8, 12 */
    eu_store(0, &g);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks(32u * TG_L16 - TG_L16 / 2u);     /* one loop of 16 steps at SCALE 2 */
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == 0) {
            TG_CHECK(cell_of(tg_ev[i].t, 4) == 4 * n);
            if (n)
                TG_CHECK(tg_ev[i].t - prev + 300u >= 8u * TG_L16 && tg_ev[i].t - prev <= 8u * TG_L16 + 300u);
            prev = tg_ev[i].t;
            n++;
        }
    TG_CHECK(n == 4);
    /* every cell: 16 notes, 48 ticks (two sixteenths) apart */
    tg_reset();
    tg_P.pat[0][0].scale = TS_2;
    eu_defaults(&g, 0);
    g.eu.replace = 1;
    eu_gen(&g, 0, 16, 16, 0, 60, 100);
    eu_store(0, &g);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks(32u * TG_L16 - TG_L16 / 2u);
    TG_CHECK(gen_ons(0, -1) == 16);
    printf("ok %s\n", tg_cur);
}

/* the loop window (LOOP START 4, END 12): step 1 of the generators is the loop's first step, the restart is at its end */
static void t_eu_loop_window(void)
{
    gen_t g;
    int i, n = 0;
    tg_cur = "eu_loop_window";
    tg_reset();
    tg_P.pat[0][0].lstart = 4;
    tg_P.pat[0][0].lend = 12;
    eu_defaults(&g, 0);
    g.eu.replace = 1;
    eu_gen(&g, 0, 3, 1, 0, 60, 100);               /* window cells 4, 7, 10, then 4 again (the loop end restarts it) */
    eu_store(0, &g);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks(16u * TG_L16 - TG_L16 / 2u);     /* two loops of 8 */
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == 0) {
            static const int at[6] = {0, 3, 6, 8, 11, 14};   /* sixteenths from the start: loop cells 4, 7, 10 twice */
            TG_CHECK(n < 6 && cell_of(tg_ev[i].t, 2) == at[n]);
            n++;
        }
    TG_CHECK(n == 6);
    printf("ok %s\n", tg_cur);
}

/* OFF mid-loop: no further pulse, the steps go on */
static void t_eu_off_removes(void)
{
    gen_t g;
    int i, steps_after = 0, gen_after = 0;
    uint32_t cut = 8u * TG_L16 + TG_L16 / 4u;      /* (mid-note: cell 8's pulse sounds from 8 to 8.5) */
    tg_cur = "eu_off_removes";
    tg_reset();
    eu_defaults(&g, 0);
    eu_gen(&g, 0, 16, 16, 0, 72, 100);             /* every cell */
    eu_store(0, &g);
    for (i = 0; i < 16; i += 2)
        set_note(0, i, 60, 100);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks(cut);
    TG_CHECK(gen_ons(0, 72) == 9);
    tg_par[0][TP_PLAYER] = PL_OFF;
    tg_run_blocks(2u * LOOP16 - cut);
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == 0 && tg_ev[i].t > cut) {
            steps_after += (tg_ev[i].tag & TAG_STEP) != 0;
            gen_after += is_gen_tag(tg_ev[i].tag);
        }
    TG_CHECK(gen_after == 0);
    TG_CHECK(steps_after >= 11);
    {                                              /* every pulse that started ended (the one cut mid-note too) */
        int ons = 0, offs = 0;
        for (i = 0; i < tg_nev; i++)
            if (tg_ev[i].trk == 0 && is_gen_tag(tg_ev[i].tag)) {
                ons += tg_ev[i].kind == E_ON;
                offs += tg_ev[i].kind == E_OFF;
            }
        TG_CHECK(ons == 9 && offs == ons);
    }
    printf("ok %s\n", tg_cur);
}

/* entering Euclid mid-cell: no off-grid call at once (no fire_now); the first pulse is on the next cell */
static void t_eu_enter_on_grid(void)
{
    gen_t g;
    tg_ev_t *e;
    uint32_t cut = 2u * TG_L16 + TG_L16 / 2u;
    tg_cur = "eu_enter_on_grid";
    tg_reset();
    eu_defaults(&g, 0);
    g.eu.replace = 1;
    eu_gen(&g, 0, 16, 16, 0, 72, 100);
    eu_store(0, &g);
    tg_start();
    tg_run_blocks(cut);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_run_blocks(4u * TG_L16);
    e = tg_nth(E_ON, 0, 0);
    TG_CHECK(e && e->t > cut && cell_of(e->t, 2) == 3);
    TG_CHECK(e->t + 300u >= 3u * TG_L16);
    printf("ok %s\n", tg_cur);
}

/* mute: the pulses are ghosts (the pump hears them), nothing sounds */
static void t_eu_mute_ghosts(void)
{
    gen_t g;
    tg_cur = "eu_mute_ghosts";
    tg_reset();
    eu_defaults(&g, 0);
    g.eu.replace = 1;
    eu_gen(&g, 0, 16, 4, 0, 72, 100);
    eu_store(0, &g);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_S.mute = 1;
    tg_start();
    tg_run_blocks(LOOP16 - TG_L16 / 2u);
    TG_CHECK(tg_count(E_ON, 0) == 0);
    TG_CHECK(tg_count(E_GHOST, 0) == 4);
    printf("ok %s\n", tg_cur);
}

/* ---- Fix round 1: the same-pitch rule decides on what SOUNDS on the song cell, and Euclid's phase is the track's clock ---- */
static int ons_in(int trk, int note, uint32_t from, uint32_t to, int *vel)   /* note-ons of that pitch in [from, to) */
{
    int i, n = 0;
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == trk && tg_ev[i].a == note && tg_ev[i].t >= from && tg_ev[i].t < to) {
            if (vel)
                *vel = tg_ev[i].b;
            n++;
        }
    return n;
}
static void pulse_at(int trk, int cell, int note, int vel)   /* OVERLAY, one generator: a single pulse on `cell` of 16 */
{
    gen_t g;
    eu64_t out[GEN_NEU];
    eu_defaults(&g, 0);
    eu_gen(&g, 0, 16, 1, cell, note, vel);         /* (rotated right by `cell`: euclid_combine_tiled confirms) */
    eu_store(trk, &g);
    euclid_combine_tiled(g.eu.g, g.eu.logic, 0, 16, out);
    TG_CHECK(eu_bit(out[0], cell) && out[0].lo == 1u << cell && !out[0].hi);
}
static void play_cells(int cells)
{
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks((uint32_t)cells * TG_L16 - TG_L16 / 2u);
}
/* a step holding the pulse's pitch that does not sound (an A:B condition that fails on pass 1; a velocity component of 0):
 * the pulse sounds, once */
static void t_eu_outcome_silent_step(void)
{
    int v = 0;
    tg_cur = "eu_outcome_silent_step";
    tg_reset();
    pulse_at(0, 0, 60, 100);
    set_note(0, 0, 60, 60);
    tg_P.pat[0][0].st[0].cond = COND_AB + 1;       /* 2:2: not on the first pass */
    play_cells(2);
    TG_CHECK(ons_in(0, 60, 0, 2u * TG_L16, &v) == 1 && v == 100);
    tg_reset();
    pulse_at(0, 0, 60, 100);
    set_note(0, 0, 60, 60);
    tg_P.pat[0][0].st[0].comp = SC_VELOCITY;       /* SC_VEL[8] = 0: a silent step */
    tg_P.pat[0][0].st[0].cval = 8;
    play_cells(2);
    TG_CHECK(ons_in(0, 60, 0, 2u * TG_L16, &v) == 1 && v == 100);
    printf("ok %s\n", tg_cur);
}
/* a jump moves the playhead off the song cell: step 1 jumps to step 9, so song cell 1 plays step 9. The pulse is on song
 * cell 1. Step 2 (not played) holds its pitch: it still sounds, once. Step 9 (played on song cell 1) holds it at 50: once,
 * at the pulse's louder 100 (the merge is keyed on the song cell, not on the step) */
static void t_eu_outcome_jump(void)
{
    int v = 0;
    tg_cur = "eu_outcome_jump";
    tg_reset();
    pulse_at(0, 1, 60, 100);
    set_note(0, 0, 48, 100);
    tg_P.pat[0][0].st[0].comp = SC_JUMP;
    tg_P.pat[0][0].st[0].cval = 2;                 /* to step 9 */
    set_note(0, 1, 60, 60);
    play_cells(3);
    TG_CHECK(tg_count(E_STEP, 0) >= 3 && tg_nth(E_STEP, 0, 1)->a == 8);   /* (song cell 1 plays step 9) */
    TG_CHECK(ons_in(0, 60, 0, 3u * TG_L16, &v) == 1 && v == 100);
    tg_reset();
    pulse_at(0, 1, 60, 100);
    set_note(0, 0, 48, 100);
    tg_P.pat[0][0].st[0].comp = SC_JUMP;
    tg_P.pat[0][0].st[0].cval = 2;
    set_note(0, 8, 60, 50);
    play_cells(3);
    TG_CHECK(ons_in(0, 60, 0, 3u * TG_L16, &v) == 1 && v == 100);
    TG_CHECK(cell_of(tg_nth(E_ON, 0, 1)->t, 2) == 1);
    printf("ok %s\n", tg_cur);
}
/* a transposed step (TONALITY octave up) holding the pulse's pitch sounds another pitch: the pulse's pitch sounds once (from
 * Euclid, at its velocity), the step's once */
static void t_eu_outcome_transposed(void)
{
    int v = 0;
    tg_cur = "eu_outcome_transposed";
    tg_reset();
    pulse_at(0, 0, 60, 100);
    set_note(0, 0, 60, 70);
    tg_P.pat[0][0].st[0].comp = SC_TONALITY;
    tg_P.pat[0][0].st[0].cval = 2;                 /* octave up: the step sounds 72 */
    play_cells(2);
    TG_CHECK(ons_in(0, 60, 0, 2u * TG_L16, &v) == 1 && v == 100);
    TG_CHECK(ons_in(0, 72, 0, 2u * TG_L16, &v) == 1 && v == 70);
    printf("ok %s\n", tg_cur);
}
/* a step nudged late (8 ticks) past the grid: Euclid sounded the pitch first on the cell; the step gives way (it loses only
 * its louder velocity): once, at the pulse's; another pitch of the same step still sounds */
static void t_eu_outcome_late(void)
{
    int v = 0;
    tg_cur = "eu_outcome_late";
    tg_reset();
    pulse_at(0, 2, 60, 100);
    set_note(0, 2, 60, 120);
    tg_P.pat[0][0].st[2].note[1] = 67;
    tg_P.pat[0][0].st[2].nudge = 8;
    play_cells(4);
    TG_CHECK(ons_in(0, 60, 0, 4u * TG_L16, &v) == 1 && v == 100);
    TG_CHECK(ons_in(0, 67, 0, 4u * TG_L16, &v) == 1 && v == 120);
    TG_CHECK(tg_nth(E_ON, 0, 1)->a == 67 && tg_nth(E_ON, 0, 1)->t > tg_nth(E_ON, 0, 0)->t);   /* (the step came later) */
    printf("ok %s\n", tg_cur);
}
/* a pattern cue at the wrap: the track restarts from step 1 (restart: origin_h8), and Euclid's cells with it. Pattern 1 is a
 * 12-step loop cued at the 16-step wrap; a 12-step generator's single pulse is on the loop's first cell: at 16, 28, 40 */
static void t_eu_cue_restart(void)
{
    int i, n = 0;
    static const uint32_t at[5] = {0, 12, 16, 28, 40};
    tg_cur = "eu_cue_restart";
    tg_reset();
    {
        gen_t g;
        eu_defaults(&g, 0);
        g.eu.replace = 1;
        eu_gen(&g, 0, 12, 1, 0, 60, 100);
        eu_store(0, &g);
    }
    tg_P.pat[0][1].len = 12;
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks(2u * TG_L16);
    seq_cue_pattern(&tg_S, 0, 1);
    tg_run_blocks(42u * TG_L16 - 2u * TG_L16);
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == 0) {
            TG_CHECK(n < 5 && cell_of(tg_ev[i].t, 2) == (int)at[n]);
            n++;
        }
    TG_CHECK(n == 5);
    printf("ok %s\n", tg_cur);
}
/* a start from a page (seq_start_at): the step it starts on is Euclid's current cell */
static void t_eu_start_at(void)
{
    tg_ev_t *e;
    tg_cur = "eu_start_at";
    tg_reset();
    pulse_at(0, 5, 60, 100);
    set_note(0, 5, 64, 100);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_now = 0;
    seq_start_at(&tg_S, 0, 5);
    tg_step_once(0);
    tg_run_blocks(TG_L16 / 2u);
    TG_CHECK(tg_nth(E_STEP, 0, 0) && tg_nth(E_STEP, 0, 0)->a == 5);
    TG_CHECK(ons_in(0, 64, 0, TG_L16 / 2u, 0) == 1);   /* the step 6 */
    e = tg_nth(E_ON, 0, 1);
    TG_CHECK(ons_in(0, 60, 0, TG_L16 / 2u, 0) == 1 && e);   /* and the pulse of cell 6, at once */
    printf("ok %s\n", tg_cur);
}

/* ---- Task 4 (G7 bake): a bake freezes what is heard ---- */
/* the bake as ui.c bake_run calls it, on the record the live layer plays (gen_load) */
static int bk_fin(void *ctx, int cell, const step_t *st, int note)   /* as ui.c bake_fin */
{
    (void)cell;
    return seq_step_pitch(&tg_S, *(const int *)ctx, st, note);
}
static void bake_into(int trk, int pt, euclid_stats_t *st)
{
    gen_t gd;
    int f, e, kit = tg_par[trk][TP_ENGINE] == EG_DRUMLINE;
    gen_load(&tg_P, trk, GK_EUCLID, kit, &gd);
    pat_loop(&tg_P.pat[trk][pt], &f, &e);
    euclid_bake_opt_t op = {bk_fin, &trk, 0};
    euclid_bake(tg_P.pat[trk][pt].st, f, e, &gd.eu, kit, kit ? 0 : &op, st);
}
typedef struct { int cell, pitch, vel, off; } bk_on_t;   /* off: samples after the cell's nominal start (not compared by bk_cmp) */
static int bk_dtmax;                           /* the largest |live - baked| time of a note-on seen, samples */
static int bk_offmax;                          /* the largest note-on offset from its cell's nominal start (the groove moved it) */
static int bk_cmp(const void *a, const void *b)
{
    const bk_on_t *x = a, *y = b;
    return x->cell != y->cell ? x->cell - y->cell : x->pitch != y->pitch ? x->pitch - y->pitch : x->vel - y->vel;
}
/* the note-ons (a kit: the hits) of track trk in cells [k0, k0 + loop) of the run, as (loop cell, pitch, velocity), sorted */
static int bk_ons(int trk, int k0, int f, int e, bk_on_t *out)
{
    int i, n = 0, k;
    for (i = 0; i < tg_nev; i++) {
        if (tg_ev[i].trk != trk || (tg_ev[i].kind != E_ON && tg_ev[i].kind != E_DRUM))
            continue;
        k = cell_of(tg_ev[i].t, 2);
        if (k < k0 || k >= k0 + (e - f))
            continue;
        TG_CHECK(n < 256);
        out[n].cell = f + k % (e - f);
        out[n].pitch = tg_ev[i].a;
        out[n].vel = tg_ev[i].b;
        out[n].off = (int)(((int64_t)tg_ev[i].t * 2 - (int64_t)k * 11025) / 2);
        if (out[n].off > bk_offmax)
            bk_offmax = out[n].off;
        n++;
    }
    qsort(out, (size_t)n, sizeof out[0], bk_cmp);
    return n;
}
/* live for two loops and a half (loop 2 is the reference: every generator has wrapped), then, mid-loop 3 and playing, the
 * bake and the player OFF; loop 4 (the baked steps alone) must be the same note-on stream: cell, pitch, velocity */
static void bake_parity(int trk)
{
    static bk_on_t live[256], baked[256];
    euclid_stats_t st;
    int f, e, nl, nb, i, w;
    pat_loop(&tg_P.pat[trk][0], &f, &e);
    w = e - f;
    tg_par[trk][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks((uint32_t)(2 * w + w / 2) * TG_L16 + TG_L16 / 3u);
    nl = bk_ons(trk, w, f, e, live);
    TG_CHECK(nl > 0);
    bake_into(trk, 0, &st);
    tg_par[trk][TP_PLAYER] = PL_OFF;
    tg_run_blocks((uint32_t)(2 * w) * TG_L16);
    nb = bk_ons(trk, 3 * w, f, e, baked);
    if (getenv("BK_DUMP"))
        for (i = 0; i < nl || i < nb; i++)
            printf("  %d: live %d/%d/%d baked %d/%d/%d\n", i, i < nl ? live[i].cell : -1, i < nl ? live[i].pitch : -1,
                   i < nl ? live[i].vel : -1, i < nb ? baked[i].cell : -1, i < nb ? baked[i].pitch : -1, i < nb ? baked[i].vel : -1);
    if (nb != nl)
        printf("  %s: live %d note-ons, baked %d\n", tg_cur, nl, nb);
    for (i = 0; i < nl && i < nb; i++)
        if (bk_cmp(&live[i], &baked[i]))
            printf("  %s: #%d live cell %d pitch %d vel %d, baked cell %d pitch %d vel %d\n", tg_cur, i, live[i].cell,
                   live[i].pitch, live[i].vel, baked[i].cell, baked[i].pitch, baked[i].vel);
    TG_CHECK(nb == nl);
    for (i = 0; i < nl; i++) {
        int dt = live[i].off - baked[i].off;
        TG_CHECK(!bk_cmp(&live[i], &baked[i]));
        dt = dt < 0 ? -dt : dt;
        if (dt > bk_dtmax)
            bk_dtmax = dt;
        TG_CHECK(dt <= 300);                       /* the same instant, the groove's offset included: a pulse sounds on its */
    }                                              /* tick, up to one 256-frame block from the step's sample-exact time */
}
/* the fixture: three generators (a 5-step one tiles 1-5, 1-5, 1-5, 1; two share a pitch and merge), steps under a pulse of
 * their pitch (quieter and louder), a step alone, a step beside a pulse of another pitch. Excluded on purpose (inherent: a
 * step has one velocity, one condition and SN notes; live pulses pass neither the brain nor the step tricks): different
 * velocities of different pitches on one cell, conditions, more than SN notes on a cell, transforms */
static void bake_fixture(int replace, int kit)
{
    gen_t g;
    tg_reset();
    if (kit)
        tg_par[0][TP_ENGINE] = EG_DRUMLINE;
    eu_defaults(&g, kit);
    g.eu.replace = (uint8_t)replace;
    eu_gen(&g, 0, 16, 4, 0, kit ? 1 : 60, 100);    /* cells 0 4 8 12 */
    eu_gen(&g, 1, 5, 1, 1, kit ? 3 : 67, 100);     /* one pulse in 5, rotated: tiled */
    eu_gen(&g, 2, 8, 1, 0, kit ? 1 : 60, 100);     /* cells 0 8: generator 1's pitch, merged */
    eu_store(0, &g);
    set_note(0, 4, kit ? 1 : 60, 70);              /* a quieter step under a pulse of its pitch: the pulse's 100 */
    set_note(0, 12, kit ? 1 : 60, 120);            /* a louder one: its 120 */
    set_note(0, 2, kit ? 2 : 64, 90);              /* a step alone */
    set_note(0, 6, kit ? 2 : 64, 100);             /* beside a pulse of another pitch, at the same velocity */
}
static void t_bake_equals_live(void)
{
    static const char *NAME[4] = {"bake_equals_live synth overlay", "bake_equals_live synth replace",
                                  "bake_equals_live kit overlay", "bake_equals_live kit replace"};
    int replace, kit, i;
    for (kit = 0; kit < 2; kit++)
        for (replace = 0; replace < 2; replace++) {
            tg_cur = NAME[kit * 2 + replace];
            bake_fixture(replace, kit);
            bake_parity(0);
        }
    for (replace = 0; replace < 2; replace++) {    /* a loop window (LOOP 3..13: 11 cells; the 5-step generator tiles) */
        step_t out0, out14;
        tg_cur = replace ? "bake_equals_live loop window replace" : "bake_equals_live loop window overlay";
        bake_fixture(replace, 0);
        tg_P.pat[0][0].lstart = 2;
        tg_P.pat[0][0].lend = 13;
        tg_P.pat[0][0].st[2].vel = 100;            /* (step 3 is now beside a pulse of another pitch: one velocity) */
        set_note(0, 0, 48, 50);                    /* outside the window: never heard, never written */
        set_note(0, 14, 72, 50);
        out0 = tg_P.pat[0][0].st[0];
        out14 = tg_P.pat[0][0].st[14];
        bake_parity(0);
        TG_CHECK(!memcmp(&out0, &tg_P.pat[0][0].st[0], sizeof out0) && !memcmp(&out14, &tg_P.pat[0][0].st[14], sizeof out14));
    }
    /* a brain-routed track (fix round 1): the BRAIN track holds F (the chord three degrees up), track 1 follows it
     * (diatonic, as a FOLLOW source would move it). Its own steps move with the brain, live pulses do not: a pulse-only step sits out the brain (TONALITY
     * "ignore progression"), and the same-pitch rule is decided on what a step sounds (step 55 sounds 60 under the pulse 60:
     * once, at the louder). Cells mixing other pitches of the user with pulses are left out (one trick per step) */
    tg_cur = "bake_equals_live brain";
    bake_fixture(0, 0);
    memset(&tg_P.pat[0][0].st[4], 0, sizeof(step_t));
    memset(&tg_P.pat[0][0].st[6], 0, sizeof(step_t));
    memset(&tg_P.pat[0][0].st[12], 0, sizeof(step_t));
    tg_P.pat[0][0].st[4].vel = tg_P.pat[0][0].st[6].vel = tg_P.pat[0][0].st[12].vel = 100;
    set_note(0, 9, 62, 100);                       /* a step alone: it moves */
    set_note(0, 0, 55, 70);                        /* sounds 60 with the chord: the pulse's pitch */
    tg_par[0][TP_BRAIN] = 1;
    for (i = 0; i < 16; i += 4) {                  /* the BRAIN track: F on every beat, the chord three degrees up stays */
        tg_P.pat[AUX_BRAIN][0].st[i].note[0] = 65;
        tg_P.pat[AUX_BRAIN][0].st[i].vel = 100;
    }
    bake_parity(0);
    TG_CHECK(tg_P.pat[0][0].st[8].comp == SC_TONALITY && tg_P.pat[0][0].st[8].cval == 0 && tg_P.pat[0][0].st[0].comp == 0 &&
             tg_P.pat[0][0].st[0].note[0] == 55 && tg_P.pat[0][0].st[0].note[1] == 0);
    TG_CHECK(seq_step_pitch(&tg_S, 0, &tg_P.pat[0][0].st[0], 55) == 60);   /* (the fixture does what it says) */
    for (i = 0; i < 2; i++) {                      /* a groove (fix round 1, minor a): swing moves the times, accent the */
        tg_cur = i ? "bake_equals_live groove accent" : "bake_equals_live groove swing";   /* velocities (fixed tables) */
        bake_fixture(0, 0);
        bk_offmax = 0;
        tg_S.groove_type = (uint8_t)(i ? GR_ACCENT : GR_SWING);
        tg_P.pat[0][0].groove = 60;
        bake_parity(0);
        TG_CHECK(i || bk_offmax > 500);            /* (swing did move the off-beat notes) */
    }
    printf("  (largest live - baked note-on time: %d samples)\n", bk_dtmax);
    TG_CHECK(bk_dtmax == 0);                       /* (as measured: the ticks lie on the steps' groove exactly) */
    tg_cur = "bake_equals_live";
    printf("ok %s\n", tg_cur);
}

/* ---- Final fix: Euclid is exempt from the generator note budget (GEN_NOTE_MAX notes a block, every track) ---- */
/* two kit tracks, four generators each, all on cell 0 (8 hits in one block, over GEN_NOTE_MAX 6): every hit sounds, no
 * budget drop, and the bake of track 1 still equals what is heard with track 2 sounding beside it */
static void eu_kit4(int trk)
{
    gen_t g;
    int i;
    tg_par[trk][TP_ENGINE] = EG_DRUMLINE;
    eu_defaults(&g, 1);
    g.eu.replace = 1;
    for (i = 0; i < GEN_NEU; i++)
        eu_gen(&g, i, 16, 1, 0, i + 1, 100);       /* sounds 1..4, cell 0 */
    eu_store(trk, &g);
    tg_par[trk][TP_PLAYER] = PL_EUCLID;
}
static void t_eu_budget_exempt(void)
{
    int i, n0 = 0, n1 = 0;
    tg_cur = "eu_budget_exempt";
    TG_CHECK(2 * GEN_NEU > GEN_NOTE_MAX);
    tg_reset();
    eu_kit4(0);
    eu_kit4(1);
    tg_start();
    tg_run_blocks(LOOP16 - TG_L16 / 2u);
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_DRUM && cell_of(tg_ev[i].t, 2) == 0) {
            n0 += tg_ev[i].trk == 0;
            n1 += tg_ev[i].trk == 1;
        }
    TG_CHECK(n0 == GEN_NEU && n1 == GEN_NEU);
    TG_CHECK(tg_S.gen_n_drop == 0 && tg_S.gen_disp[0] == 0 && tg_S.gen_disp[1] == 0);
    tg_reset();                                    /* parity above the budget: track 1 baked while track 2 sounds beside it */
    eu_kit4(0);
    eu_kit4(1);
    bake_parity(0);
    /* a Stars track keeps the cap: the seventh generator note of a block is refused, a Euclid track's is not */
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_par[1][TP_PLAYER] = PL_EUCLID;
    tg_S.gen_n = 0;
    for (i = 0; i < GEN_NOTE_MAX; i++)
        TG_CHECK(gen_admit(&tg_S, 0, TAG_GEN | (uint32_t)i, OFF_NOTE, 0) == 1);
    TG_CHECK(gen_admit(&tg_S, 0, TAG_GEN | 7u, OFF_NOTE, 0) == 0 && tg_S.gen_n_drop == 1);
    for (i = 0; i < GEN_NEU; i++)
        TG_CHECK(gen_admit(&tg_S, 1, TAG_GEN | (uint32_t)i, OFF_NOTE, 0) == 1);
    TG_CHECK(tg_S.gen_n_drop == 1);
    printf("ok %s\n", tg_cur);
}

static const struct { const char *name; void (*fn)(void); } EU_TESTS[] = {
    {"eu_plays_live", t_eu_plays_live},
    {"eu_default_silent", t_eu_default_silent},
    {"eu_overlay_steps", t_eu_overlay_steps},
    {"eu_replace_silences_steps", t_eu_replace_silences_steps},
    {"eu_same_pitch", t_eu_same_pitch},
    {"eu_kit_merge", t_eu_kit_merge},
    {"eu_scale", t_eu_scale},
    {"eu_loop_window", t_eu_loop_window},
    {"eu_off_removes", t_eu_off_removes},
    {"eu_enter_on_grid", t_eu_enter_on_grid},
    {"eu_mute_ghosts", t_eu_mute_ghosts},
    {"eu_outcome_silent_step", t_eu_outcome_silent_step},
    {"eu_outcome_jump", t_eu_outcome_jump},
    {"eu_outcome_transposed", t_eu_outcome_transposed},
    {"eu_outcome_late", t_eu_outcome_late},
    {"eu_cue_restart", t_eu_cue_restart},
    {"eu_start_at", t_eu_start_at},
    {"bake_equals_live", t_bake_equals_live},
    {"eu_budget_exempt", t_eu_budget_exempt},
};

int main(int argc, char **argv)               /* a name runs that test alone; without one every test runs (the first failure exits) */
{
    unsigned i;
    for (i = 0; i < sizeof EU_TESTS / sizeof EU_TESTS[0]; i++)
        if (argc < 2 || !strcmp(argv[1], EU_TESTS[i].name))
            EU_TESTS[i].fn();
    printf("gen_euclid_live: all ok\n");
    return 0;
}
