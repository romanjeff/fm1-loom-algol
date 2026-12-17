/* SPDX-License-Identifier: GPL-3.0-only */
/* Song machine Task 4 (spec S4, section 3 "Bake"; the plan's risk): the per-scene bake recorder (seq.c seq_bake_arm). The next
 * loop of a machine scene's track is recorded from its player's notes into a free pattern, which the track then plays with the
 * scene's player off (the baked byte), from the bar line that ends the recording.
 *   t_rec_equals_play   Stars (four voices at most) on track 4 of a machine scene, its notes off the grid (QUANT 0): the notes
 *                       of the recorded loop as they sounded, then the baked pattern's two next passes with the player off.
 *                       Sparse (no step with two onsets or velocities): the same notes (pitch, velocity, onset and length
 *                       within a tick: a live note sounds when its tick is served, up to a block late). Dense: what a step
 *                       can hold (one onset, the first; the loudest velocity; the longest length; four pitches), exactly
 *                       (bake_model). On the first pass step 1's notes sound on the downbeat (a pattern's first step after
 *                       a switch fires at once, its nudge not applied: LOOM-8's restart)
 *   t_rec_kit           a stub kit engine: three sounds on one step (one at the step's velocity, a ghost, an accent) and a
 *                       three-hit roll of one sound: the sounds' bits, their own velocities as LANE_VEL0 lanes, SC_MULTIPLY
 *                       with three ratchets (value 2)
 *   t_rec_roll          review I2: a roll and a kick on one step: the roll is its sound's own hit setting (multiply), the
 *                       kick plays once a pass; without HIT lanes the extra hits are dropped (counted), no step multiply
 *   t_rec_nudge_edges   onsets at ticks 12, 13 and 23 of a sixteenth: nudge 12 on that step, -11 and -1 on the next
 *   t_rec_fifth         five notes in one step: four kept, the fifth dropped and counted
 *   t_bake_interrupted  a scene cued mid-record, or the transport stopped: BK_LOST, the baked byte and the track's pattern
 *                       untouched (no pattern taken)
 *   t_arm_refused       stopped, a compose scene, track 5, a track with no generator, a second bake: refused
 *   t_bake_song_end     up U6-U7 fix (U6 review M-1, deviation B): a song with its loop off whose last bar line ends a
 *                       bake's cycle: the song stops there (up U6, d1de146) and the bake has landed first (BK_DONE, the
 *                       baked byte, the track on its pattern), not BK_LOST: the stop comes after the line's own work
 * The stub engines sit in the TURING row (GEN_ENG_QUAL empty, as gen_plumb_test). */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
#define GEN_ENG_QUAL                  /* the engine table is writable: the tests plug their stub engines into it */
#define TG_QUANT 0                    /* Stars' notes at their crossing ticks: off the grid, so the bake writes nudges */
#include "seq.c"
#include "gen_harness.h"

#if !MOD_SONG
int main(void)
{
    printf("gen_bake_rec: skipped (no song module in this build)\n");
    return 0;
}
#else

#define SC0 0                         /* machine scene 1 */
static int64_t six;                   /* a sixteenth, Q8 samples */
static int tick_of(uint32_t t) { return (int)(((int64_t)t * 256 * GEN_TICKS + six / 2) / six); }   /* (whole ticks) */
/* a live note's onset: the generator tick being served (its sound is up to a block later: the sample time would put a note on
 * tick 12 into the next step's window), kept in the log's c field + 1; a step's note: 0 (its sample time is exact) */
static void br_on(void *x, int trk, int note, int vel, int glide, uint32_t tag)
{
    (void)x;
    (void)glide;
    tg_log(E_ON, trk, note, vel, trk < NTRK && (tg_S.gen_mask >> trk & 1u) ? (int)(tg_S.gt[trk].s * GEN_TICKS + tg_S.gt[trk].k) + 1 : 0, tag);
}
static seq_sink_t br_sink;
static void br_blocks(uint32_t n)         /* tg_run_blocks through br_sink */
{
    if (!br_sink.note_on) {
        br_sink = tg_sink;
        br_sink.note_on = br_on;
    }
    while (n) {
        uint32_t b = n < 256u ? n : 256u, k;
        seq_advance(&tg_S, 0, &br_sink);
        n -= b;
        while (b) {
            k = seq_until_event(&tg_S, b);
            tg_now += k;
            tg_adv++;
            seq_advance(&tg_S, k, &br_sink);
            b -= k;
        }
    }
}

/* a machine scene SC0 with only track trk's player on (pl) */
static void mach_fixture(int trk, int pl)
{
    int t;
    tg_reset();
    six = tg_six_q8(120);
    tg_P.mach.ver = MACH_VER;                 /* (the block written by hand: seq.c reads it, mach.c is not linked here) */
    tg_P.mach.sc[SC0].used = 1;
    tg_P.scene[SC0].used = 1;
    for (t = 0; t < MACH_NTRK; t++) {
        tg_P.mach.sc[SC0].trk[t].pl = (uint8_t)(t == trk ? pl : PL_OFF);
        tg_P.mach.sc[SC0].trk[t].entropy = 0;
        tg_P.mach.sc[SC0].trk[t].speed = MACH_SPEED_DEF;
    }
}
/* the bake's target as the UI leaves it (ui.c act_bake_scene): cleared, the cycle long, scale 1 */
static void target(int trk, int pat, int steps)
{
    pattern_init(&tg_P.pat[trk][pat]);
    tg_P.pat[trk][pat].len = (uint8_t)steps;
    tg_P.pat[trk][pat].scale = TS_1;
}
static void run_until(int state, int max_sixteenths)
{
    int i;
    for (i = 0; i < max_sixteenths * 4 && seq_bake_state(&tg_S) != state; i++)
        br_blocks(TG_L16 / 4u);
}

/* ---- the notes as they sounded on a track: onset tick, pitch, velocity, length in ticks ---- */
typedef struct { int on, note, vel, len; } nt_t;
static void nt_sort(nt_t *a, int n)       /* by onset, then pitch */
{
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && (a[j - 1].on > a[j].on || (a[j - 1].on == a[j].on && a[j - 1].note > a[j].note)); j--) {
            nt_t x = a[j];
            a[j] = a[j - 1];
            a[j - 1] = x;
        }
}
static int notes_of(int trk, int from, int to, nt_t *out, int cap)   /* the notes with onset in [from, to) ticks, sorted */
{
    int i, j, n = 0;
    for (i = 0; i < tg_nev; i++) {
        const tg_ev_t *e = &tg_ev[i];
        int on;
        if (e->kind != E_ON || e->trk != trk)
            continue;
        on = e->c ? e->c - 1 : tick_of(e->t);
        if (on < from || on >= to)
            continue;
        TG_CHECK(n < cap);
        out[n].on = on - from;
        out[n].note = e->a;
        out[n].vel = e->b;
        out[n].len = -1;
        for (j = i + 1; j < tg_nev; j++)
            if (tg_ev[j].kind == E_OFF && tg_ev[j].trk == trk && tg_ev[j].tag == e->tag) {
                out[n].len = tick_of(tg_ev[j].t) - on;
                break;
            }
        n++;
    }
    nt_sort(out, n);
    return n;
}
static void notes_print(const char *what, const nt_t *a, int n)
{
    printf("  %s (%d):", what, n);
    for (int i = 0; i < n; i++)
        printf(" [%d %d v%d l%d]", a[i].on, a[i].note, a[i].vel, a[i].len);
    printf("\n");
}

/* ---- t_rec_equals_play ---- */
/* What a pattern holds of the notes recorded (seq.h seq_bake_arm), a step's window being window ticks 24j .. 24j + 23: one
 * onset a step (its first note's), one velocity (the loudest of the notes kept), one length (the longest), a pitch once,
 * four pitches at most. A note still sounding at the bar line that lands the bake was ended there (players_follow_par): its
 * length is the gate the recorder saw. Returns the notes, sorted; *merged: the steps whose notes differed in onset or velocity */
static int bake_model(const nt_t *rec, int n, nt_t *out, int land, int gate, int *merged, int *dropped)
{
    int i = 0, m = 0;
    *merged = *dropped = 0;
    while (i < n) {
        int j = rec[i].on / GEN_TICKS, e = i, k, np = 0, vel = 0, len = 0, diff = 0;
        uint8_t pit[SN];
        while (e < n && rec[e].on / GEN_TICKS == j)
            e++;
        for (k = i; k < e; k++) {             /* (in onset order) */
            int p, l = rec[k].on + rec[k].len >= land - 1 ? gate : rec[k].len;
            diff |= rec[k].on != rec[i].on || rec[k].vel != rec[i].vel;
            for (p = 0; p < np && pit[p] != rec[k].note; p++)
                ;
            if (p == SN) {
                (*dropped)++;                 /* (a fifth pitch: dropped) */
                continue;
            }
            if (p == np)
                pit[np++] = (uint8_t)rec[k].note;
            vel = rec[k].vel > vel ? rec[k].vel : vel;
            len = l > len ? l : len;
        }
        for (k = 0; k < np; k++) {
            out[m].on = rec[i].on;
            out[m].note = pit[k];
            out[m].vel = vel;
            out[m].len = len;
            m++;
        }
        *merged += diff;
        i = e;
    }
    nt_sort(out, m);
    return m;
}
static int nt_diff(const nt_t *a, const nt_t *b, int n)   /* the notes that differ: onset or length by more than a tick
                                                           * (a live note sounds when its tick is served, up to a block
                                                           * late; a step at its sample), pitch, velocity */
{
    int bad = 0;
    for (int i = 0; i < n; i++)
        bad += tg_abs64(a[i].on - b[i].on) > 1 || a[i].note != b[i].note || a[i].vel != b[i].vel || tg_abs64(a[i].len - b[i].len) > 1;
    return bad;
}
/* Stars at density dens on track 4 of a machine scene, baked; the recorded loop against the baked pattern's next two passes.
 * Returns the steps the pattern merged (several onsets or velocities in one step) */
static int bake_stars(int dens)
{
    enum { TRK = 3, PAT = 1, STEPS = 16, W = STEPS * GEN_TICKS, GATE = 24 };
    static nt_t rec[256], p1[256], p2[256], ex[256], ex1[256];
    tg_sp_t sp = TG_SP0;
    int nr, n1, n2, ne, i, nudged = 0, w0, bad, merged, dropped;
    mach_fixture(TRK, PL_STARS);
    sp.gate = 25;                             /* GATE ticks: a whole number of quarter steps (the step's length unit) */
    sp.poly = 4;
    sp.density = (uint8_t)dens;
    tg_stars(TRK, &sp);
    target(TRK, PAT, STEPS);
    tg_start();
    br_blocks(TG_L16 * 20u);              /* (into the second bar) */
    TG_CHECK(seq_bake_arm(&tg_S, TRK, PAT, STEPS) == 1);
    TG_CHECK(seq_bake_state(&tg_S) == BK_ARMED);
    run_until(BK_REC, 40);
    TG_CHECK(seq_bake_state(&tg_S) == BK_REC);
    TG_CHECK(tg_S.bk_s0 % 16u == 0u);         /* the cycle starts on a bar line of the scene */
    TG_CHECK(tg_S.P->mach.sc[SC0].trk[TRK].baked == 0);
    run_until(BK_DONE, 40);
    TG_CHECK(seq_bake_state(&tg_S) == BK_DONE);
    TG_CHECK(tg_S.P->mach.sc[SC0].trk[TRK].baked == PAT + 1);   /* the player off for this scene, from the bar line */
    TG_CHECK(tg_S.ppat[TRK] == PAT);
    TG_CHECK(tg_S.gen_mask == 0);
    seq_bake_clear(&tg_S);
    TG_CHECK(seq_bake_state(&tg_S) == BK_IDLE);
    br_blocks(TG_L16 * (2u * STEPS + 4u));
    w0 = (int)tg_S.bk_s0 * GEN_TICKS - GEN_TICKS / 2 + 1;   /* the window: tick 13 of the sixteenth before the cycle on */
    nr = notes_of(TRK, w0, w0 + W, rec, 256);
    n1 = notes_of(TRK, w0 + W, w0 + 2 * W, p1, 256);
    n2 = notes_of(TRK, w0 + 2 * W, w0 + 3 * W, p2, 256);
    ne = bake_model(rec, nr, ex, W + GEN_TICKS / 2 - 1, GATE, &merged, &dropped);
    for (i = 0; i < nr; i++)
        nudged += (rec[i].on + GEN_TICKS / 2 - 1) % GEN_TICKS != 0;
    memcpy(ex1, ex, sizeof ex);               /* pass 1: step 1's notes on the downbeat (window tick 11): a pattern's first step
                                               * after the switch fires at once, its nudge not applied (LOOM-8's restart) */
    for (i = 0; i < ne; i++)
        if (ex1[i].on < GEN_TICKS)
            ex1[i].on = GEN_TICKS / 2 - 1;
    nt_sort(ex1, ne);
    bad = n1 != ne || n2 != ne || nt_diff(p1, ex1, ne) || nt_diff(p2, ex, ne);
    if (bad || nr < 4 || !nudged) {
        notes_print("recorded", rec, nr);
        notes_print("expected", ex, ne);
        notes_print("pass 1", p1, n1);
        notes_print("pass 2", p2, n2);
    }
    TG_CHECK(nr >= 4);                        /* (a loop with notes in it, some of them off the grid) */
    TG_CHECK(nudged > 0);
    TG_CHECK(!bad);
    TG_CHECK(tg_S.bk_drop == dropped);       /* (a fifth pitch in a step: counted, as the model drops it) */
    printf("  rec_equals_play density %d: %d notes, %d off the grid, %d steps merged, %d dropped\n", dens, nr, nudged, merged,
           tg_S.bk_drop);
    return merged;
}
static void t_rec_equals_play(void)
{
    tg_cur = "rec_equals_play";
    TG_CHECK(bake_stars(6) == 0);             /* sparse: no two onsets or velocities in a step: the very same notes */
    TG_CHECK(bake_stars(60) > 0);             /* dense: the steps' merges as the model says (seq.h: one onset, the loudest) */
}
/* ---- stub engines (TURING row), called on every tick (each call asks for the next: fire_now) ---- */
typedef struct { uint8_t six, k, snd, vel; } hit_at_t;   /* a hit (a note on a synth) at the bar's sixteenth six, tick k */
static const hit_at_t *stub_list;
static int stub_n;
static void st_compile(seq_t *s, int t) { (void)s; (void)t; }
static void st_init(seq_t *s, int t) { (void)s; (void)t; }
static void st_call(seq_t *s, int t, const seq_sink_t *o)
{
    const gtrk_t *g = &s->gt[t];
    int i;
    s->gen[t].fire_now = 1;                   /* (the next tick calls again) */
    for (i = 0; i < stub_n; i++)
        if (stub_list[i].six == g->s % 16u && stub_list[i].k == g->k) {
            if (is_drum(s, t))
                gen_play_hit(s, t, stub_list[i].snd, stub_list[i].vel, 4, o);
            else
                gen_play_note(s, t, TAG_GEN | (uint32_t)i, stub_list[i].snd, stub_list[i].vel, 6, o);
        }
}
static void stub_plug(const hit_at_t *l, int n)
{
    gen_eng_t e = {st_compile, st_init, st_call, 0, 0};
    GEN_ENG[PL_TURING - PL_STARS] = e;
    stub_list = l;
    stub_n = n;
}
static void stub_fixture(int trk, int kit)
{
    gen_t g;
    mach_fixture(trk, PL_TURING);
    if (kit)
        tg_par[trk][TP_ENGINE] = EG_DRUMLINE;
    gen_defaults(&g, GK_TURING, kit);
    TG_CHECK(gen_store(&tg_P, trk, &g) == 0);
}
static void bake_through(int trk, int pat, int steps)
{
    target(trk, pat, steps);
    tg_start();
    br_blocks(TG_L16 * 4u);
    TG_CHECK(seq_bake_arm(&tg_S, trk, pat, steps) == 1);
    run_until(BK_DONE, 3 * steps + 32);
    TG_CHECK(seq_bake_state(&tg_S) == BK_DONE);
}

static void t_rec_kit(void)
{
    enum { TRK = 0, PAT = 2 };
    static const hit_at_t L[] = {
        {3, 0, 0, 100}, {3, 0, 1, 30}, {3, 0, 2, 127},     /* step 4: kick at the step's velocity, a ghost, an accent */
        {7, 0, 4, 90}, {7, 4, 4, 90}, {7, 8, 4, 90},       /* step 8: a three-hit roll of sound 5 */
        {12, 0, 0, 100},                                   /* step 13: one plain hit */
    };
    const tpat_t *tp = &tg_P.pat[TRK][PAT];
    int k, l1, l2, l0;
    tg_cur = "rec_kit";
    stub_fixture(TRK, 1);
    stub_plug(L, (int)(sizeof L / sizeof L[0]));
    for (k = 0; k < NDRUM; k++)               /* the UI's lanes for the sounds' own velocities (ui.c act_bake_scene) */
        TG_CHECK(lane_alloc(tg_P.lane, TRK, PAT, (int)(LANE_VEL0 + (unsigned)k)) >= 0);
    bake_through(TRK, PAT, 16);
    TG_CHECK(kit_mask(&tp->st[3]) == 7u);
    TG_CHECK(tp->st[3].vel == 100);
    TG_CHECK(tp->st[3].nudge == 0);
    l0 = lane_find(tg_P.lane, TRK, PAT, (int)LANE_VEL0);
    l1 = lane_find(tg_P.lane, TRK, PAT, (int)LANE_VEL0 + 1);
    l2 = lane_find(tg_P.lane, TRK, PAT, (int)LANE_VEL0 + 2);
    TG_CHECK(l0 >= 0 && l1 >= 0 && l2 >= 0);
    TG_CHECK(tg_P.lane[l0].val[3] == LOCK_NONE);   /* (the step's own velocity: no lane value) */
    TG_CHECK(tg_P.lane[l1].val[3] == 30);
    TG_CHECK(tg_P.lane[l2].val[3] == 127);
    TG_CHECK(kit_mask(&tp->st[7]) == 1u << 4);
    TG_CHECK(tp->st[7].comp == SC_MULTIPLY);
    TG_CHECK(tp->st[7].cval == 2);            /* three ratchets */
    TG_CHECK(kit_mask(&tp->st[12]) == 1u && tp->st[12].comp == SC_NONE);
    TG_CHECK(step_empty(&tp->st[0]) && step_empty(&tp->st[5]));
    TG_CHECK(tg_S.bk_full == 0);
    printf("  rec_kit: bits, velocity lanes, SC_MULTIPLY x3\n");
}

/* ---- t_rec_roll (review I2): a roll is its sound's own hit setting, so the step's other sounds hit once ---- */
static int drums_of(int trk, int snd, uint32_t from, uint32_t to)   /* the hits of a sound logged in [from, to) samples */
{
    int i, n = 0;
    for (i = 0; i < tg_nev; i++)
        n += tg_ev[i].kind == E_DRUM && tg_ev[i].trk == trk && tg_ev[i].a == snd && tg_ev[i].t >= from && tg_ev[i].t < to;
    return n;
}
static void roll_prep(int trk, int pat, int hits)   /* the UI's arm (ui.c act_bake_scene): the lanes, and with hits the
                                                     * HIT lanes and the entries {multiply 1..8} */
{
    int k;
    for (k = 0; k < NDRUM; k++)
        TG_CHECK(lane_alloc(tg_P.lane, trk, pat, (int)(LANE_VEL0 + (unsigned)k)) >= 0);
    for (k = 0; hits && k < NDRUM; k++)
        TG_CHECK(lane_alloc(tg_P.lane, trk, pat, (int)(LANE_HIT0 + (unsigned)k)) >= 0);
    for (k = 1; hits && k <= 8; k++) {
        hit_t h = {0, SC_MULTIPLY, (uint8_t)k, 0, 0};
        tg_P.hit[10 + k] = h;
    }
}
static void t_rec_roll(void)
{
    enum { TRK = 0, PAT = 3 };
    static const hit_at_t L[] = {
        {3, 0, 0, 100}, {3, 0, 4, 90}, {3, 4, 4, 90}, {3, 8, 4, 90},   /* step 4: a kick and a three-hit roll of sound 5 */
        {9, 0, 4, 90}, {9, 6, 4, 90}, {9, 6, 1, 90},                    /* step 10: a roll of sound 5, then sound 2 joins */
    };
    const tpat_t *tp = &tg_P.pat[TRK][PAT];
    int hl, l4;
    uint32_t t0;
    tg_cur = "rec_roll";
    /* with the lanes and the entries: the roll's own setting, the kick plain */
    stub_fixture(TRK, 1);
    stub_plug(L, (int)(sizeof L / sizeof L[0]));
    roll_prep(TRK, PAT, 1);
    bake_through(TRK, PAT, 16);
    hl = lane_find(tg_P.lane, TRK, PAT, (int)LANE_HIT0 + 4);
    TG_CHECK(hl >= 0);
    TG_CHECK(kit_mask(&tp->st[3]) == (1u | 1u << 4) && tp->st[3].comp == SC_NONE);
    l4 = tg_P.lane[hl].val[3];
    TG_CHECK(l4 < NHIT && tg_P.hit[l4].comp == SC_MULTIPLY && tg_P.hit[l4].cval == 2);
    TG_CHECK(lane_find(tg_P.lane, TRK, PAT, (int)LANE_HIT0) < 0 || tg_P.lane[lane_find(tg_P.lane, TRK, PAT, (int)LANE_HIT0)].val[3] == LOCK_NONE);
    TG_CHECK(kit_mask(&tp->st[9]) == (1u << 1 | 1u << 4) && tp->st[9].comp == SC_NONE);
    TG_CHECK(tg_P.hit[tg_P.lane[hl].val[9]].cval == 1);   /* (two hits) */
    TG_CHECK(tg_S.bk_drop == 0);
    seq_bake_clear(&tg_S);
    br_blocks(TG_L16 * 4u);                    /* (into the second pass: the pattern alone plays, its player off) */
    t0 = tg_now;
    br_blocks(TG_L16 * 16u);
    TG_CHECK(drums_of(TRK, 0, t0, tg_now) == 1);   /* the kick once a pass */
    TG_CHECK(drums_of(TRK, 4, t0, tg_now) == 5);   /* the rolls: three and two */
    TG_CHECK(drums_of(TRK, 1, t0, tg_now) == 1);
    /* no HIT lanes: a lone sound's roll is the step's multiply; with another sound on the step its extra hits drop */
    stub_fixture(TRK, 1);
    stub_plug(L, (int)(sizeof L / sizeof L[0]));
    roll_prep(TRK, PAT, 0);
    bake_through(TRK, PAT, 16);
    TG_CHECK(kit_mask(&tp->st[3]) == (1u | 1u << 4) && tp->st[3].comp == SC_NONE);
    TG_CHECK(kit_mask(&tp->st[9]) == (1u << 1 | 1u << 4) && tp->st[9].comp == SC_NONE);   /* (its multiply undone: sound 2 joined) */
    TG_CHECK(tg_S.bk_drop == 3);               /* step 4: 2 extra hits; step 10: 1 */
    seq_bake_clear(&tg_S);
    br_blocks(TG_L16 * 4u);
    t0 = tg_now;
    br_blocks(TG_L16 * 16u);
    TG_CHECK(drums_of(TRK, 0, t0, tg_now) == 1);
    TG_CHECK(drums_of(TRK, 4, t0, tg_now) == 2);
    printf("  rec_roll: the roll its own setting, the kick once; no lanes: the extra hits dropped\n");
}

static void t_rec_nudge_edges(void)
{
    enum { TRK = 2, PAT = 3 };
    static const hit_at_t L[] = {{2, 12, 60, 100}, {5, 13, 62, 100}, {9, 23, 64, 100}, {14, 0, 65, 100}};
    const tpat_t *tp = &tg_P.pat[TRK][PAT];
    tg_cur = "rec_nudge_edges";
    stub_fixture(TRK, 0);
    stub_plug(L, 4);
    bake_through(TRK, PAT, 16);
    TG_CHECK(tp->st[2].note[0] == 60 && tp->st[2].nudge == 12);
    TG_CHECK(tp->st[6].note[0] == 62 && tp->st[6].nudge == -11);
    TG_CHECK(tp->st[10].note[0] == 64 && tp->st[10].nudge == -1);
    TG_CHECK(tp->st[14].note[0] == 65 && tp->st[14].nudge == 0);
    TG_CHECK(step_empty(&tp->st[5]) && step_empty(&tp->st[9]));
    TG_CHECK(tp->st[2].len == 1 && tp->st[2].vel == 100);   /* 6 ticks: one quarter step */
    printf("  rec_nudge_edges: 12, -11, -1, 0\n");
}

static void t_rec_fifth(void)
{
    enum { TRK = 1, PAT = 4 };
    static const hit_at_t L[] = {{6, 0, 60, 80}, {6, 0, 64, 90}, {6, 2, 67, 70}, {6, 3, 71, 60}, {6, 4, 74, 100}};
    const tpat_t *tp = &tg_P.pat[TRK][PAT];
    tg_cur = "rec_fifth";
    stub_fixture(TRK, 0);
    stub_plug(L, 5);
    bake_through(TRK, PAT, 16);
    TG_CHECK(tp->st[6].note[0] == 60 && tp->st[6].note[1] == 64 && tp->st[6].note[2] == 67 && tp->st[6].note[3] == 71);
    TG_CHECK(tp->st[6].vel == 90);            /* the loudest of the four kept */
    TG_CHECK(tg_S.bk_drop == 1);
    printf("  rec_fifth: four kept, one dropped\n");
}

static void t_bake_interrupted(void)
{
    enum { TRK = 3, PAT = 5, STEPS = 64 };
    tg_sp_t sp = TG_SP0;
    int pass;
    tg_cur = "bake_interrupted";
    for (pass = 0; pass < 2; pass++) {
        mach_fixture(TRK, PL_STARS);
        tg_P.mach.sc[1] = tg_P.mach.sc[SC0];  /* scene 2: a machine scene too, the same players */
        tg_P.scene[1].used = 1;
        tg_stars(TRK, &sp);
        target(TRK, PAT, STEPS);
        tg_start();
        br_blocks(TG_L16 * 4u);
        TG_CHECK(seq_bake_arm(&tg_S, TRK, PAT, STEPS) == 1);
        run_until(BK_REC, 80);
        TG_CHECK(seq_bake_state(&tg_S) == BK_REC);
        br_blocks(TG_L16 * 8u);           /* half a bar in */
        if (pass == 0) {
            seq_cue_scene(&tg_S, 1, 0);       /* scene 2 at the next bar line: mid-record */
            br_blocks(TG_L16 * 10u);
            TG_CHECK(tg_S.scene == 1);
        } else
            tg_stop();
        TG_CHECK(seq_bake_state(&tg_S) == BK_LOST);
        TG_CHECK(tg_S.P->mach.sc[SC0].trk[TRK].baked == 0);
        TG_CHECK(tg_S.P->scene[SC0].pat[TRK] == 0);
        TG_CHECK(pass == 1 || tg_S.ppat[TRK] != PAT);
        br_blocks(TG_L16 * 70u);          /* nothing lands later */
        TG_CHECK(seq_bake_state(&tg_S) == BK_LOST);
        TG_CHECK(tg_S.P->mach.sc[SC0].trk[TRK].baked == 0);
        seq_bake_clear(&tg_S);
    }
    printf("  bake_interrupted: a cue and a stop, lost, nothing taken\n");
}

static void t_arm_refused(void)
{
    enum { TRK = 3, PAT = 6 };
    tg_sp_t sp = TG_SP0;
    tg_cur = "arm_refused";
    mach_fixture(TRK, PL_STARS);
    tg_stars(TRK, &sp);
    TG_CHECK(seq_bake_arm(&tg_S, TRK, PAT, 16) == 0);   /* stopped */
    tg_start();
    br_blocks(TG_L16 * 2u);
    TG_CHECK(seq_bake_arm(&tg_S, 4, PAT, 16) == 0);     /* track 5: no machine track */
    TG_CHECK(seq_bake_arm(&tg_S, 1, PAT, 16) == 0);     /* track 2: its player off */
    TG_CHECK(seq_bake_arm(&tg_S, TRK, PAT, 16) == 1);
    TG_CHECK(seq_bake_arm(&tg_S, TRK, PAT + 1, 16) == 0);   /* one at a time */
    seq_bake_clear(&tg_S);
    tg_P.mach.sc[SC0].used = 0;                         /* a compose scene */
    TG_CHECK(seq_bake_arm(&tg_S, TRK, PAT, 16) == 0);
    printf("  arm_refused\n");
}

/* up U6-U7 fix (U6 review M-1): deviation B pinned. The song is scene 1 for 2 bars, its loop off; the bake is armed in bar
 * 1, so it records bar 2 and its cycle ends on the song's last bar line (sixteenth 32). There the sequencer lands the bake,
 * then stops the song (six_tick's end, after the line's work). With the stop at upstream's place (before the landing),
 * do_stop gives the recording up: BK_LOST */
static void t_bake_song_end(void)
{
    enum { TRK = 3, PAT = 2, STEPS = 16 };
    tg_sp_t sp = TG_SP0;
    tg_cur = "bake_song_end";
    mach_fixture(TRK, PL_STARS);
    tg_stars(TRK, &sp);
    target(TRK, PAT, STEPS);
    tg_P.song.len = 1;
    tg_P.song.loop = 0;
    tg_P.song.slot[0].scene = SC0;
    tg_P.song.slot[0].rep = 2;
    tg_S.song_on = 1;
    tg_start();
    br_blocks(TG_L16 * 4u);               /* (bar 1, its fifth sixteenth) */
    TG_CHECK(tg_S.playing && song_plays(&tg_S));
    TG_CHECK(seq_bake_arm(&tg_S, TRK, PAT, STEPS) == 1);
    run_until(BK_REC, 20);
    TG_CHECK(seq_bake_state(&tg_S) == BK_REC);
    TG_CHECK(tg_S.bk_s0 == 16u);              /* (bar 2: the cycle ends on the song's last line, sixteenth 32) */
    br_blocks(TG_L16 * 20u);              /* past the song's end */
    TG_CHECK(!tg_S.playing);                  /* the song stopped at its end */
    TG_CHECK(seq_bake_state(&tg_S) == BK_DONE);   /* landed, not lost */
    TG_CHECK(tg_S.P->mach.sc[SC0].trk[TRK].baked == PAT + 1);
    TG_CHECK(tg_S.ppat[TRK] == PAT);
    seq_bake_clear(&tg_S);
    tg_S.song_on = 0;
    printf("  bake_song_end: the song stopped at its last line, the bake that ended there landed\n");
}

int main(int argc, char **argv)          /* (a test's name as the argument: that one alone) */
{
    static const struct { const char *name; void (*fn)(void); } T[] = {
        {"arm_refused", t_arm_refused}, {"rec_nudge_edges", t_rec_nudge_edges}, {"rec_fifth", t_rec_fifth},
        {"rec_kit", t_rec_kit}, {"rec_roll", t_rec_roll}, {"rec_equals_play", t_rec_equals_play}, {"bake_interrupted", t_bake_interrupted},
        {"bake_song_end", t_bake_song_end}};
    for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++)
        if (argc < 2 || !strcmp(argv[1], T[i].name))
            T[i].fn();
    printf("gen_bake_rec: all passed\n");
    return 0;
}
#endif
