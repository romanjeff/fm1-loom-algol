/* SPDX-License-Identifier: GPL-3.0-only */
/* Song machine Task 2 (spec risk 6): the conductor (AUX_BRAIN) FOLLOWs a live player's notes, and the harmony pre-pass.
 *   - a generator track as the FOLLOW source sets the chord from the notes it starts in a tick, as a step's notes do (seq.c
 *     gen_tick_track: gen_fol_add at gen_emit_note and at the muted ghosts), muted included;
 *   - steps a running generator supersedes no longer set the chord (they make no notes);
 *   - a player with a harmony hook (gen_eng_t.harmony) sets the chord itself, once per song position n, before any track's
 *     tick n is served (gens_harmony: gen_ticks, gens_boundary's owed ticks, and tick 0 of each sixteenth before its steps),
 *     whatever the rotating service order;
 *   - the hook runs for the FOLLOW source only.
 * The stub engines sit in the TURING row (GEN_ENG_QUAL empty, as gen_plumb_test). */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
#define GEN_ENG_QUAL                  /* the engine table is writable: the tests plug their stub engines into it */
static void fl_trace(uint32_t harm_next, int t, uint32_t n);
#define GEN_TRACE(s, t, g) fl_trace((s)->harm_next, (t), (g)->s * GEN_TICKS + (g)->k)   /* (after the pre-pass: seq.c gen_ticks) */
#include "seq.c"
#include "gen_harness.h"

#define NN 8192                       /* song positions the tests watch (a little over 21 bars) */
static uint8_t fl_served[NN];         /* fl_served[n]: some track's tick n was served */
static uint32_t fl_hn[NN];            /* the hook's song positions, in call order */
static int fl_nh, fl_bad_t, fl_hook_t = -1, fl_late;
static void fl_trace(uint32_t harm_next, int t, uint32_t n)
{
    (void)t;
    if (n < NN)
        fl_served[n] = 1;
    fl_late += fl_hook_t >= 0 && harm_next <= n;   /* a tick served before the pre-pass ran for its position */
}

/* ---- live notes as the FOLLOW source ---- */

/* a sink that checks the listener (track index 2, harmony) at its own note-on: the chord in force contains the notes of the
 * latest Stars tick that sounded (track index 1), and the listener's note is its step's note through that chord */
static uint8_t fs_nt[SN];
static int fs_n, fs_seen, fs_checked, fs_bad, fs_moved;
static uint32_t fs_tick = 0xFFFFFFFFu, fs_chord0;
static void fs_on(void *x, int trk, int note, int vel, int glide, uint32_t tag)
{
    tg_on(x, trk, note, vel, glide, tag);
    if (trk == 1) {
        uint32_t n = tg_S.gt[1].s * GEN_TICKS + tg_S.gt[1].k;      /* (the tick being served) */
        if (n != fs_tick)
            fs_tick = n, fs_n = 0;
        if (fs_n < SN)
            fs_nt[fs_n++] = (uint8_t)note;
        fs_seen = 1;
    } else if (trk == 2 && fs_seen) {
        uint32_t w = tg_S.brain_chord;
        int i, k, in;
        for (i = 0; i < fs_n; i++) {
            for (k = 0, in = 0; k < SN; k++)
                in |= (int)(w >> (8 * k) & 0xFFu) == fs_nt[i];
            fs_bad += !in;
        }
        fs_bad += note != seq_brain_note(&tg_S, 2, 60);
        fs_moved += w != fs_chord0;
        fs_checked++;
    }
}
static seq_sink_t fs_sink;

static void follow_fixture(int muted)
{
    int i;
    tg_reset();
    tg_par[1][TP_PLAYER] = PL_STARS;              /* track 2 (index 1): Stars, a synth */
    tg_stars(1, &TG_SP0);
    tg_par[AUX_BRAIN][TP_E1] = 2;                 /* the conductor FOLLOWs track 2 */
    tg_par[2][TP_BRAIN] = BM_HARMONY;             /* track 3 (index 2): steps, harmony */
    for (i = 0; i < 16; i++) {
        tg_P.pat[2][0].st[i].note[0] = 60;
        tg_P.pat[2][0].st[i].vel = 100;
    }
    if (muted)
        tg_S.mute = 1u << 1;
    fs_n = fs_seen = fs_checked = fs_bad = fs_moved = 0;
    fs_tick = 0xFFFFFFFFu;
    fs_sink = tg_sink;
    fs_sink.note_on = fs_on;
}
static void run_fs(uint32_t n)                    /* tg_run_blocks through fs_sink */
{
    while (n) {
        uint32_t b = n < 256u ? n : 256u;
        seq_advance(&tg_S, 0, &fs_sink);
        while (b) {
            uint32_t k = seq_until_event(&tg_S, b);
            tg_now += k;
            seq_advance(&tg_S, k, &fs_sink);
            b -= k;
            n -= k;
        }
    }
}

static void t_follow_stars(void)
{
    tg_cur = "follow_stars";
    follow_fixture(0);
    tg_start();
    fs_chord0 = tg_S.brain_chord;                 /* the conductor's own triad (degree 0) */
    run_fs(64u * TG_L16);
    TG_CHECK(fs_seen && fs_checked >= 32);
    TG_CHECK(fs_bad == 0);                        /* the chord holds the latest Stars notes; track 3 sounds through it */
    TG_CHECK(fs_moved > 0);                       /* and it moved off the conductor's own */
    printf("ok %s\n", tg_cur);
}

/* the chord after every advance: muted, the Stars track's ghosts drive it exactly as its notes do */
static uint32_t mu_w[2][4096];
static int mu_n[2];
static void mu_record(int r)
{
    int k;
    tg_start();
    for (k = 0; k < 4096 && k < 64 * 8; k++) {
        tg_run(TG_L16 / 8u);
        mu_w[r][k] = tg_S.brain_chord;
    }
    mu_n[r] = k;
}
static void t_follow_muted_gen(void)
{
    int k, moved = 0;
    tg_cur = "follow_muted_gen";
    follow_fixture(0);
    mu_record(0);
    follow_fixture(1);
    mu_record(1);
    TG_CHECK(tg_count(E_ON, 1) == 0 && tg_count(E_GHOST, 1) > 0);   /* (muted: nothing of track 2 sounds) */
    TG_CHECK(mu_n[0] == mu_n[1]);
    for (k = 0; k < mu_n[0]; k++) {
        TG_CHECK(mu_w[0][k] == mu_w[1][k]);
        moved += k && mu_w[1][k] != mu_w[1][k - 1];
    }
    TG_CHECK(moved >= 4);                         /* the chord still moves */
    printf("ok %s\n", tg_cur);
}

/* steps a running generator supersedes make no notes and set no chord: only the generator's notes do */
static void t_follow_steps_superseded(void)
{
    int k, i, bad = 0;
    tg_cur = "follow_steps_superseded";
    for (i = 0; i < 2; i++) {
        follow_fixture(i);
        for (k = 0; k < 16; k++) {                /* track 2's own steps: 30, below anything Stars plays here */
            tg_P.pat[1][0].st[k].note[0] = 30;
            tg_P.pat[1][0].st[k].vel = 100;
        }
        tg_start();
        for (k = 0; k < 64 * 4; k++) {
            uint32_t w;
            int b;
            tg_run(TG_L16 / 4u);
            w = tg_S.brain_chord;
            for (b = 0; b < SN; b++)
                bad += (int)(w >> (8 * b) & 0xFFu) == 30;
        }
    }
    TG_CHECK(bad == 0);
    printf("ok %s\n", tg_cur);
}

/* the chord trajectory (after every eighth of a sixteenth, 64 sixteenths) of track 2 (index 1) as the FOLLOW source with
 * player pl and record g (pl OFF: its steps alone), muted or not */
static uint32_t tr_w[4][512];
static void traj(int r, int pl, const gen_t *g, int muted, int steps)
{
    int k;
    tg_reset();
    tg_par[AUX_BRAIN][TP_E1] = 2;
    tg_par[1][TP_PLAYER] = (uint8_t)pl;
    if (g)
        TG_CHECK(gen_store(&tg_P, 1, g) == 0);
    if (steps) {                                  /* a step chord on 1 and another on 9: C E G, F A C */
        tg_P.pat[1][0].st[0].note[0] = 60, tg_P.pat[1][0].st[0].note[1] = 64, tg_P.pat[1][0].st[0].note[2] = 67;
        tg_P.pat[1][0].st[8].note[0] = 65, tg_P.pat[1][0].st[8].note[1] = 69, tg_P.pat[1][0].st[8].note[2] = 72;
        tg_P.pat[1][0].st[0].vel = tg_P.pat[1][0].st[8].vel = 100;
    }
    if (muted)
        tg_S.mute = 1u << 1;
    tg_start();
    for (k = 0; k < 512; k++) {
        tg_run(TG_L16 / 8u);
        tr_w[r][k] = tg_S.brain_chord;
    }
}
static int traj_moves(int r)
{
    int k, m = 0;
    for (k = 1; k < 512; k++)
        m += tr_w[r][k] != tr_w[r][k - 1];
    return m;
}
static void eu_rec(gen_t *g, int replace)        /* one Euclid generator: 5 pulses in 16 on D 74 (no step note) */
{
    gen_defaults(g, GK_EUCLID, 0);
    g->eu.replace = (uint8_t)replace;
    g->eu.g[0].en = 1;
    g->eu.g[0].steps = 16;
    g->eu.g[0].pulses = 5;
    g->eu.g[0].rot = 1;
    g->eu.g[0].note = 74;
    g->eu.g[0].vel = 100;
}
/* a EUCLID OVERLAY source: its steps play and lead, its pulses do not (review I1); REPLACE leads with its pulses */
static void t_follow_eu_overlay(void)
{
    gen_t g;
    tg_cur = "follow_eu_overlay";
    traj(0, PL_OFF, 0, 0, 1);                     /* the steps alone */
    eu_rec(&g, 0);
    traj(1, PL_EUCLID, &g, 0, 1);                 /* the same steps under an OVERLAY */
    TG_CHECK(tg_count(E_ON, 1) > 0);
    TG_CHECK(traj_moves(0) >= 4 && memcmp(tr_w[0], tr_w[1], sizeof tr_w[0]) == 0);
    eu_rec(&g, 1);
    traj(2, PL_EUCLID, &g, 0, 1);                 /* REPLACE: the pulses lead (D's triad), the steps don't */
    TG_CHECK(memcmp(tr_w[0], tr_w[2], sizeof tr_w[0]) != 0);
    traj(3, PL_EUCLID, &g, 1, 1);                 /* and muted exactly as sounding */
    TG_CHECK(tg_count(E_ON, 1) == 0 && memcmp(tr_w[2], tr_w[3], sizeof tr_w[0]) == 0);
    printf("ok %s\n", tg_cur);
}
/* a muted Nebula with a pulsing drone leads exactly as a sounding one: the particles and the drone's strikes (review M2) */
static void t_follow_muted_neb(void)
{
    gen_t g;
    tg_cur = "follow_muted_neb";
    gen_defaults(&g, GK_NEBULA, 0);
    g.ne.drone = 80;
    g.ne.chord = 1;
    g.ne.pulse = 3;                               /* re-struck every beat */
    traj(0, PL_NEBULA, &g, 0, 0);
    TG_CHECK(tg_count(E_ON, 1) > 0);
    traj(1, PL_NEBULA, &g, 1, 0);
    TG_CHECK(tg_count(E_ON, 1) == 0);
    TG_CHECK(traj_moves(0) >= 4 && memcmp(tr_w[0], tr_w[1], sizeof tr_w[0]) == 0);
    printf("ok %s\n", tg_cur);
}

/* ---- the harmony pre-pass, with stub engines in the TURING row ---- */

/* the chord of bar b: a root and a word that differ every bar */
static int bar_root(uint32_t b) { return 48 + (int)(b * 5u % 12u); }
static uint32_t bar_word(uint32_t b)
{
    uint32_t r = (uint32_t)bar_root(b);
    return r | (r + 4u) << 8 | (r + 7u) << 16;
}
static int ho_calls, ho_bad, ho_listen;
static void h_compile(seq_t *s, int t) { (void)s; (void)t; }
static void h_init(seq_t *s, int t) { (void)s; (void)t; }
static void h_call(seq_t *s, int t, const seq_sink_t *o)   /* the listener (track index 0) reads the chord at each bar */
{
    uint32_t n = s->gt[t].s * GEN_TICKS + s->gt[t].k;
    (void)o;
    if (t == 0 && n % 384u == 0u) {
        ho_listen++;
        ho_bad += s->brain_chord != bar_word(n / 384u);
    }
}
static void h_harmony(seq_t *s, int t, uint32_t n)
{
    if (fl_nh < NN)
        fl_hn[fl_nh] = n;
    fl_nh++;
    ho_calls++;
    fl_bad_t += t != fl_hook_t;
    if (n % 384u == 0u)
        brain_set_prog(s, bar_root(n / 384u), bar_word(n / 384u), -1);
}
static void h_plug(void)
{
    gen_eng_t e;
    e.compile = h_compile;
    e.init = h_init;
    e.call = h_call;
    e.release = 0;
    e.harmony = h_harmony;
    GEN_ENG[PL_TURING - PL_STARS] = e;
    ho_calls = ho_bad = ho_listen = 0;
    fl_nh = fl_bad_t = fl_late = 0;
    memset(fl_served, 0, sizeof fl_served);
}
static void set_turing(int trk)
{
    gen_t g;
    gen_defaults(&g, GK_TURING, 0);
    g.tu.div_idx = 0;                             /* every sixteenth */
    TG_CHECK(gen_store(&tg_P, trk, &g) == 0);
    tg_par[trk][TP_PLAYER] = PL_TURING;
}

/* the source on track 5 (index 4) sets chord X at tick 0 of each bar; the listener on track 1 (index 0), served before or after
 * it, sees X on every bar whatever the rotation; a step listener on track 3 (index 2) sees it too on the bar's first step */
static int hs_bad, hs_n;
static void hs_on(void *x, int trk, int note, int vel, int glide, uint32_t tag)
{
    tg_on(x, trk, note, vel, glide, tag);
    if (trk == 2 && tg_S.bar16 == 0) {            /* (bar16: the sixteenth that just began) */
        hs_n++;
        hs_bad += tg_S.brain_chord != bar_word((tg_S.step_tick - 1u) / 16u);
    }
}
static void t_harmony_order(void)
{
    int r, t;
    seq_sink_t sk;
    tg_cur = "harmony_order";
    for (r = 0; r < 8; r++) {
        tg_reset();
        h_plug();
        fl_hook_t = 4;
        for (t = 0; t < NTRK; t++)
            if (t != 2)
                set_turing(t);
        tg_par[2][TP_BRAIN] = BM_HARMONY;         /* a step listener */
        tg_P.pat[2][0].st[0].note[0] = 60;
        tg_P.pat[2][0].st[0].vel = 100;
        tg_par[AUX_BRAIN][TP_E1] = 5;
        tg_start();
        tg_S.gen_rot = (uint16_t)r;               /* forced: the stubs refuse nothing, so it stays */
        hs_bad = hs_n = 0;
        sk = tg_sink;
        sk.note_on = hs_on;
        {
            uint32_t n = 6u * 16u * TG_L16 + TG_L16;
            while (n) {
                uint32_t b = n < 256u ? n : 256u, k;
                seq_advance(&tg_S, 0, &sk);
                n -= b;
                while (b) {
                    k = seq_until_event(&tg_S, b);
                    tg_now += k;
                    seq_advance(&tg_S, k, &sk);
                    b -= k;
                }
            }
        }
        TG_CHECK(tg_S.gen_rot == (uint16_t)r);
        TG_CHECK(ho_listen >= 6 && ho_bad == 0);  /* the generator listener: X on every bar */
        TG_CHECK(hs_n >= 6 && hs_bad == 0);       /* the step listener: X on the bar's first step */
        TG_CHECK(fl_bad_t == 0 && fl_late == 0);
    }
    printf("ok %s\n", tg_cur);
}

/* exactly once per song position, in turn (none skipped, none twice), covering every position a track served: internal clock,
 * then the external clock with a jump to twelve times the tempo (ticks owed at the boundaries, some dropped) */
static int check_once(void)
{
    int i, gaps = 0;
    static uint8_t hooked[NN];
    memset(hooked, 0, sizeof hooked);
    TG_CHECK(fl_nh > 0 && fl_nh < NN && fl_hn[0] == 0u);
    for (i = 0; i < fl_nh; i++) {
        TG_CHECK(fl_hn[i] < NN);
        if (i)
            TG_CHECK(fl_hn[i] == fl_hn[i - 1] + 1u);   /* every position once, in turn */
        hooked[fl_hn[i]] = 1;
    }
    for (i = 0; i < NN; i++) {
        TG_CHECK(!fl_served[i] || hooked[i]);           /* every served position was run */
        gaps += hooked[i] && !fl_served[i];
    }
    return gaps;                                        /* positions run that no track served (dropped ticks) */
}
static void ext_pulse(uint32_t gap)
{
    tg_run_blocks(gap);
    seq_ext_clock(&tg_S);
    tg_step_once(0);
}
static void t_harmony_once(void)
{
    int i, t;
    tg_cur = "harmony_once internal";
    tg_reset();
    h_plug();
    fl_hook_t = 4;
    for (t = 0; t < NTRK; t++)
        set_turing(t);
    tg_par[AUX_BRAIN][TP_E1] = 5;
    tg_start();
    tg_run_blocks(40u * TG_L16);
    TG_CHECK(fl_nh >= 39 * 24);
    TG_CHECK(check_once() == 0 && fl_late == 0);  /* the internal clock: every position served, each after its pre-pass */
    printf("ok %s\n", tg_cur);

    tg_cur = "harmony_once external";
    tg_reset();
    h_plug();
    fl_hook_t = 4;
    for (t = 0; t < NTRK; t++)
        set_turing(t);
    tg_par[AUX_BRAIN][TP_E1] = 5;
    tg_S.clock = SEQ_CLK_RECEIVE;
    seq_ext_clock(&tg_S);
    tg_start();
    for (i = 1; i <= 6 * 20; i++)                 /* 120 BPM: a pulse every 918.75 samples */
        ext_pulse((i & 3) ? 919u : 918u);
    for (i = 1; i <= 6 * 24; i++)                 /* 1440 BPM: ticks owed and dropped at the boundaries */
        ext_pulse((i % 9) < 5 ? 77u : 76u);
    for (i = 1; i <= 6 * 8; i++)                  /* uneven: some pulses early, some late */
        ext_pulse((i % 3) ? 600u : 1500u);
    TG_CHECK(fl_nh > 20 * 24);
    TG_CHECK(check_once() > 0);                   /* (the fixture did drop ticks: their positions are run too) */
    TG_CHECK(fl_late == 0);
    printf("ok %s\n", tg_cur);
}

/* a hook on a track that is not the FOLLOW source is never called: no FOLLOW, FOLLOW on a Stars track, FOLLOW on a track
 * with no player */
static void t_harmony_not_source(void)
{
    static const int SRC[3] = {0, 1, 6};          /* E1: off, track 1 (Stars), track 6 (OFF) */
    int i;
    tg_cur = "harmony_not_source";
    for (i = 0; i < 3; i++) {
        tg_reset();
        h_plug();
        set_turing(3);
        set_turing(4);
        tg_par[0][TP_PLAYER] = PL_STARS;
        tg_stars(0, &TG_SP0);
        tg_par[AUX_BRAIN][TP_E1] = (uint8_t)SRC[i];
        tg_start();
        tg_run_blocks(20u * TG_L16);
        TG_CHECK(ho_calls == 0);
    }
    printf("ok %s\n", tg_cur);
}

/* the song players' rows reach the pre-pass too (song machine Task 9; Task 2's carried ruling): a hook in the BASS, CHORDS or
 * GROOVE row of the FOLLOW source's player is called, once per position, while the song machine is live; held back
 * (SONG_LIVE 0) a stored 10..12 reads as OFF (plp_eff), so no hook runs */
static void t_harmony_song_rows(void)
{
    static const int PL[3] = {PL_BASS, PL_CHORDS, PL_GROOVE};
    tg_cur = "harmony_song_rows";
    for (int i = 0; i < 3; i++) {
        gen_eng_t keep = GEN_ENG[PL[i] - PL_STARS];
        tg_reset();
        h_plug();                                 /* (the stub engine, hook and all, into the song player's row) */
        GEN_ENG[PL[i] - PL_STARS] = GEN_ENG[PL_TURING - PL_STARS];
        fl_hook_t = 4;
        if (PL[i] == PL_GROOVE)
            tg_par[4][TP_ENGINE] = EG_DRUMLINE;   /* (groove: a kit's player) */
        tg_par[4][TP_PLAYER] = (uint8_t)PL[i];
        tg_par[AUX_BRAIN][TP_E1] = 5;
        tg_start();
        tg_run_blocks(20u * TG_L16);
#if SONG_LIVE
        TG_CHECK(ho_calls >= 19 * 24 && fl_bad_t == 0 && check_once() == 0);
#else
        TG_CHECK(ho_calls == 0);
#endif
        GEN_ENG[PL[i] - PL_STARS] = keep;
    }
    printf("ok %s (song live %d)\n", tg_cur, SONG_LIVE);
}

/* a hooked player's own notes set no chord: the stub source also plays 30 at every call (review M5) */
static void hn_call(seq_t *s, int t, const seq_sink_t *o)
{
    if (t == 4)
        (void)gen_play_note(s, t, TAG_GEN, 30, 100, 6, o);
}
static void t_harmony_notes_ignored(void)
{
    int k, b, bad = 0;
    tg_cur = "harmony_notes_ignored";
    tg_reset();
    h_plug();
    GEN_ENG[PL_TURING - PL_STARS].call = hn_call;
    fl_hook_t = 4;
    set_turing(4);
    tg_par[AUX_BRAIN][TP_E1] = 5;
    tg_start();
    for (k = 0; k < 64 * 4; k++) {
        tg_run(TG_L16 / 4u);
        for (b = 0; b < SN; b++)
            bad += (int)(tg_S.brain_chord >> (8 * b) & 0xFFu) == 30;
    }
    TG_CHECK(tg_count(E_ON, 4) >= 32 && ho_calls > 0 && bad == 0);
    printf("ok %s\n", tg_cur);
}

/* brain_set_prog: the degree from the root (nearest way), the word as given */
static void t_set_prog(void)
{
    tg_cur = "set_prog";
    tg_reset();
    tg_S.brain_key = 0;
    tg_S.brain_scale = BS_MAJOR;
    brain_set_prog(&tg_S, 55, 55u | 59u << 8 | 62u << 16, -1);   /* G: 4 degrees up is 3 down */
    TG_CHECK((int8_t)tg_S.brain_deg == -3 && tg_S.brain_chord == (55u | 59u << 8 | 62u << 16));
    brain_set_prog(&tg_S, 53, 53u | 57u << 8 | 60u << 16, -1);   /* F: 3 up */
    TG_CHECK((int8_t)tg_S.brain_deg == 3 && tg_S.brain_chord == (53u | 57u << 8 | 60u << 16));
    printf("ok %s\n", tg_cur);
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*fn)(void); } T[] = {
        {"follow_stars", t_follow_stars}, {"follow_muted_gen", t_follow_muted_gen},
        {"follow_steps_superseded", t_follow_steps_superseded}, {"set_prog", t_set_prog},
        {"follow_eu_overlay", t_follow_eu_overlay}, {"follow_muted_neb", t_follow_muted_neb},
        {"harmony_notes_ignored", t_harmony_notes_ignored},
        {"harmony_order", t_harmony_order}, {"harmony_once", t_harmony_once}, {"harmony_not_source", t_harmony_not_source},
        {"harmony_song_rows", t_harmony_song_rows},
    };
    unsigned i;
    for (i = 0; i < sizeof T / sizeof T[0]; i++)
        if (argc < 2 || !strcmp(argv[1], T[i].name))   /* (one test by name: build/host/gen_follow_test NAME) */
            T[i].fn();
    printf("gen_follow: all ok\n");
    return 0;
}
