/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 sequencer tests: a recording sink logs every event with its sample time; each test builds a
 * pattern, runs the sequencer the way the engine does (seq_until_event / seq_advance) and checks the
 * log. Prints "ok name" per test; exits 1 on the first failure. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
#include "gen_edit.h"

enum { E_ON, E_OFF, E_DRUM, E_LOCK, E_BEND, E_PUNCH, E_MIDI, E_STEP, E_SCENE, E_METRO, E_PAN, E_DOFF, E_GHOST };
typedef struct {
    int kind;
    uint32_t t;
    int trk, a, b, c;
    uint32_t tag;
} ev_t;
#define NEV 20000
static ev_t ev[NEV];
static int nev;
static uint32_t now;
static patterns_t P;
static uint8_t par[NALLTRK][NTP];
static seq_t S;
static const char *cur = "";

static void log_ev(int kind, int trk, int a, int b, int c, uint32_t tag)
{
    if (nev < NEV) {
        ev_t *e = &ev[nev++];
        e->kind = kind;
        e->t = now;
        e->trk = trk;
        e->a = a;
        e->b = b;
        e->c = c;
        e->tag = tag;
    }
}
static void s_on(void *x, int trk, int note, int vel, int glide, uint32_t tag) { (void)x; log_ev(E_ON, trk, note, vel, glide, tag); }
static void s_off(void *x, int trk, uint32_t tag) { (void)x; log_ev(E_OFF, trk, 0, 0, 0, tag); }
static void s_drum(void *x, int trk, int sound, int vel, int pitch, int sh, int lg)
{
    (void)x;
    log_ev(E_DRUM, trk, sound, vel, pitch, (uint32_t)(sh | lg << 1));
}
static void s_lock(void *x, int trk, int param, int val) { (void)x; log_ev(E_LOCK, trk, param, val, 0, 0); }
static void s_bend(void *x, int trk, int cents) { (void)x; log_ev(E_BEND, trk, cents, 0, 0, 0); }
static void s_punch(void *x, uint32_t d, uint32_t m) { (void)x; log_ev(E_PUNCH, -1, (int)d, (int)m, 0, 0); }
static void s_midi(void *x, uint8_t st, uint8_t d1, uint8_t d2) { (void)x; log_ev(E_MIDI, -1, st, d1, d2, 0); }
static void s_step(void *x, int trk, int step) { (void)x; log_ev(E_STEP, trk, step, 0, 0, 0); }
static void s_scene(void *x, int sc) { (void)x; log_ev(E_SCENE, -1, sc, 0, 0, 0); }
static void s_metro(void *x, int acc) { (void)x; log_ev(E_METRO, -1, acc, 0, 0, 0); }
static void s_pan(void *x, int trk, int pan) { (void)x; log_ev(E_PAN, trk, pan, 0, 0, 0); }
static void s_drum_off(void *x, int trk, int sound) { (void)x; log_ev(E_DOFF, trk, sound, 0, 0, 0); }
static void s_ghost(void *x, int trk, int sound, int vel) { (void)x; log_ev(E_GHOST, trk, sound, vel, 0, 0); }
static const seq_sink_t sink = {s_on, s_off, s_drum, s_lock, s_bend, s_punch, s_midi, s_step,
                                s_scene, s_metro, s_pan, s_drum_off, s_ghost, 0, 0, 0};

static void fail(const char *what)
{
    int i;
    printf("FAIL %s: %s\n", cur, what);
    for (i = 0; i < nev && i < 400; i++)
        if (ev[i].kind != E_STEP)
        printf("  %6u kind %d trk %d a %d b %d c %d tag %x\n", ev[i].t, ev[i].kind, ev[i].trk, ev[i].a, ev[i].b, ev[i].c,
               ev[i].tag);
    exit(1);
}
#define CHECK(c) do { if (!(c)) fail(#c); } while (0)

static void reset(void)
{
    int t;
    patterns_init(&P);
    memset(par, 0, sizeof par);
    for (t = 0; t < NTRK; t++)
        par[t][TP_ENGINE] = EG_KNIT;
    seq_init(&S, &P, par);
    S.clock = SEQ_CLK_INTERNAL;
    nev = 0;
    now = 0;
}

#define E_TICK 93                     /* (sm B5 fix 4: the sequencer's sixteenth ticks, logged for the property test) */
static int f4_ticks;
static uint32_t f4_last_st, f4_last_cin;
static void f4_tick_check(void)
{
    if (f4_ticks && S.count_in && S.countin_six != f4_last_cin) {   /* (a count-in's tick: the reference before the downbeat) */
        f4_last_cin = S.countin_six;
        if (S.countin_six)
            log_ev(E_TICK, -1, (int)S.countin_six, 1, 0, 0);
    }
    if (f4_ticks && S.step_tick != f4_last_st) {
        f4_last_st = S.step_tick;
        if (S.step_tick)
            log_ev(E_TICK, -1, (int)S.step_tick, 0, 0, 0);
    }
}
static void f4_adv0(void)
{
    seq_advance(&S, 0, &sink);
    f4_tick_check();
}
static void run(uint32_t n)
{
    while (n) {
        uint32_t k = seq_until_event(&S, n);
        now += k;
        seq_advance(&S, k, &sink);
        f4_tick_check();
        n -= k;
    }
}
static void run_to(uint32_t t) { run(t > now ? t - now : 0); }
static void run_blocks(uint32_t n)    /* as engine_render: a block (256) at a time, each split at its events */
{
    while (n) {
        uint32_t b = n < 256u ? n : 256u;
        run(b);
        n -= b;
    }
}
static void start(void)
{
    now = 0;
    seq_start(&S, 1);
    seq_advance(&S, 0, &sink);
}
static void stop(void)
{
    seq_stop(&S);
    seq_advance(&S, 0, &sink);
}
#define L16 5512u                     /* a sixteenth at 120 BPM: 5512.5 samples */
static int near(uint32_t t, uint32_t want, uint32_t tol) { return t + tol >= want && t <= want + tol; }
static step_t *st(int trk, int step) { return &P.pat[trk][0].st[step]; }
static void note(int trk, int step, int n, int vel)   /* (a kit track's: sound n added to the step's) */
{
    if (trk < NTRK && par[trk][TP_ENGINE] == EG_DRUMLINE)
        kit_add(st(trk, step), n);
    else
        st(trk, step)->note[0] = (uint8_t)n;
    st(trk, step)->vel = (uint8_t)vel;
}
static int count(int kind, int trk)
{
    int i, n = 0;
    for (i = 0; i < nev; i++)
        n += ev[i].kind == kind && (trk < 0 || ev[i].trk == trk);
    return n;
}
static ev_t *nth(int kind, int trk, int k)
{
    int i;
    for (i = 0; i < nev; i++)
        if (ev[i].kind == kind && (trk < 0 || ev[i].trk == trk) && k-- == 0)
            return &ev[i];
    return 0;
}
static ev_t *on_n(int k) { return nth(E_ON, 0, k); }
static int midi_n(int status)         /* the MIDI messages with this status byte (0x90 | ch, 0x80 | ch) */
{
    int i, n = 0;
    for (i = 0; i < nev; i++)
        n += ev[i].kind == E_MIDI && ev[i].a == status;
    return n;
}
static ev_t *off_of(const ev_t *on)   /* the off of this note on (the first off with its tag after it) */
{
    int i;
    for (i = (int)(on - ev) + 1; i < nev; i++)
        if (ev[i].kind == E_OFF && ev[i].trk == on->trk && ev[i].tag == on->tag)
            return &ev[i];
    return 0;
}
static int in_major(int n) { return (0x0AB5 >> (n % 12)) & 1; }

/* ------------------------------------------------------------- the tests --- */
static void t_timing(void)
{
    cur = "timing";
    reset();
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    start();
    run(3 * L16);
    CHECK(on_n(0) && on_n(0)->t == 0 && on_n(0)->a == 60);
    CHECK(on_n(1) && near(on_n(1)->t, L16, 1) && on_n(1)->a == 62);
    CHECK(nth(E_STEP, 0, 0)->t == 0 && nth(E_STEP, 0, 1)->a == 1);
    /* the next pass: step 1 again at 16 sixteenths, exact to the sample (Q8 carries) */
    run(14 * L16 + 40);
    CHECK(on_n(2) && near(on_n(2)->t, 16 * 5512 + 8, 1));
    printf("ok %s\n", cur);
}

static void t_scale(void)
{
    cur = "scale";
    reset();
    P.pat[0][0].scale = TS_2;
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    start();
    run(3 * L16);
    CHECK(on_n(1) && near(on_n(1)->t, 2 * L16 + 1, 1));
    reset();
    P.pat[0][0].scale = TS_HALF;
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    start();
    run(L16);
    CHECK(on_n(1) && near(on_n(1)->t, L16 / 2, 1));
    printf("ok %s\n", cur);
}

/* grooves: the project's type, the pattern's signed amount */
static void t_groove(void)
{
    int i, ons;
    cur = "groove";
    reset();
    S.groove_type = GR_SWING;
    P.pat[0][0].groove = 99;          /* the upbeats half a sixteenth late */
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    note(0, 2, 64, 100);
    start();
    run(3 * L16);
    CHECK(near(on_n(1)->t, L16 + L16 / 2, 2));
    CHECK(near(on_n(2)->t, 2 * L16 + 1, 1));
    /* +50: a quarter sixteenth, the old swing 75 % */
    reset();
    S.groove_type = GR_SWING;
    P.pat[0][0].groove = 50;
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    start();
    run(3 * L16);
    CHECK(near(on_n(1)->t, L16 + L16 / 4, 24) && on_n(1)->b == 100);   /* swing leaves the velocity */
    /* -50: the same, early */
    reset();
    S.groove_type = GR_SWING;
    P.pat[0][0].groove = -50;
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    start();
    run(3 * L16);
    CHECK(near(on_n(1)->t, L16 - L16 / 4, 24));
    /* stretch at the full amount: beat 2 two ticks early, beat 4 four ticks late, both 10 louder; -99 mirrors
     * the timing, the velocity stays */
    reset();
    S.groove_type = GR_STRETCH;
    P.pat[0][0].groove = 99;
    note(0, 4, 60, 100);
    note(0, 8, 62, 100);
    note(0, 12, 64, 100);
    start();
    run(13 * L16);
    CHECK(near(on_n(0)->t, 4 * L16 + 2 - 2 * (L16 / 24), 3) && on_n(0)->b == 110);
    CHECK(near(on_n(1)->t, 8 * L16 + 4, 3) && on_n(1)->b == 100);
    CHECK(near(on_n(2)->t, 12 * L16 + 6 + 4 * (L16 / 24), 3) && on_n(2)->b == 110);
    reset();
    S.groove_type = GR_STRETCH;
    P.pat[0][0].groove = -99;
    note(0, 4, 60, 100);
    note(0, 12, 64, 100);
    start();
    run(13 * L16);
    CHECK(near(on_n(0)->t, 4 * L16 + 2 + 2 * (L16 / 24), 3) && on_n(0)->b == 110);
    CHECK(near(on_n(1)->t, 12 * L16 + 6 - 4 * (L16 / 24), 3) && on_n(1)->b == 110);
    /* weave, not random: the "and" of 1 and 3 eight ticks late and 6 louder, of 2 and 4 four ticks early and 6
     * softer, the rest on the grid; -99 swaps early and late, the velocity stays; two runs agree */
    for (i = 0; i < 2; i++) {
        int k, amt = i ? -99 : 99;
        static const int ST[6] = {0, 2, 4, 6, 10, 14}, TK[6] = {0, 8, 0, -4, 8, -4}, VE[6] = {100, 106, 100, 94, 106, 94};
        int pass;
        for (pass = 0; pass < 2; pass++) {
            reset();
            S.groove_type = GR_WEAVE;
            P.pat[0][0].groove = (int8_t)amt;
            for (k = 0; k < 6; k++)
                note(0, ST[k], 60 + k, 100);
            start();
            run(16 * L16);
            CHECK(count(E_ON, 0) == 6);
            for (k = 0; k < 6; k++) {
                int tk = amt > 0 ? TK[k] : -TK[k];
                CHECK(near(on_n(k)->t, (uint32_t)((int32_t)(ST[k] * L16) + ST[k] / 2 + tk * (int32_t)L16 / 24), 3));
                CHECK(on_n(k)->b == VE[k]);
            }
        }
    }
    /* accent: the velocity table scaled by the amount */
    reset();
    S.groove_type = GR_ACCENT;
    P.pat[0][0].groove = 50;
    note(0, 0, 60, 100);
    note(0, 1, 60, 100);
    start();
    run(2 * L16);
    CHECK(on_n(0)->b == 110 && on_n(1)->b == 97);
    /* a random type rolls per hit within its range: drunk at 99 lands within +-6 ticks and +-20 velocity */
    reset();
    S.groove_type = GR_DRUNK;
    P.pat[0][0].groove = 99;
    P.pat[0][0].len = 1;
    note(0, 0, 60, 100);
    start();
    run(40 * L16);
    ons = count(E_ON, 0);
    CHECK(ons >= 39 && ons <= 41);
    for (i = 1; i < ons; i++) {
        uint32_t want = (uint32_t)i * L16 + (uint32_t)i / 2u;
        CHECK(near(on_n(i)->t, want, 6 * (L16 / 24) + 3));
        CHECK(on_n(i)->b >= 80 && on_n(i)->b <= 120);
    }
    /* no amount: straight, whatever the type */
    reset();
    S.groove_type = GR_DRUNK;
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    start();
    run(2 * L16);
    CHECK(near(on_n(1)->t, L16, 1) && on_n(1)->b == 100);
    /* a nudge: +12 ticks = half a step late */
    reset();
    note(0, 1, 60, 100);
    st(0, 1)->nudge = 12;
    start();
    run(2 * L16);
    CHECK(near(on_n(0)->t, L16 + L16 / 2, 2));
    printf("ok %s\n", cur);
}

static void t_length(void)
{
    cur = "length";
    reset();
    note(0, 0, 60, 100);
    note(0, 4, 62, 100);
    st(0, 4)->len = 2;
    note(0, 8, 64, 100);
    st(0, 8)->len = 8;
    start();
    run(12 * L16);
    CHECK(nth(E_OFF, 0, 0) && near(nth(E_OFF, 0, 0)->t, L16 / 2, 1));              /* the pattern's: 50 % of a step */
    CHECK(near(nth(E_OFF, 0, 1)->t, 4 * L16 + L16 / 2, 2));                        /* half a step */
    CHECK(near(nth(E_OFF, 0, 2)->t, 10 * L16 + 5, 2) && nth(E_OFF, 0, 2)->tag == on_n(2)->tag);   /* two steps */
    /* the pattern's note length as a percentage: 100 = a whole step, 25 = a quarter */
    P.pat[0][0].nlen = 100;
    stop();
    nev = 0;
    start();
    run(2 * L16);
    CHECK(near(nth(E_OFF, 0, 0)->t, L16, 1));
    P.pat[0][0].nlen = 25;
    stop();
    nev = 0;
    start();
    run(2 * L16);
    CHECK(near(nth(E_OFF, 0, 0)->t, L16 / 4, 1));
    printf("ok %s\n", cur);
}

static void t_long_page(void)          /* a note held past its page: step 16 to 20 of a 32-step pattern */
{
    ev_t *on;
    cur = "long_page";
    reset();
    P.pat[0][0].len = 32;
    note(0, 15, 60, 100);
    st(0, 15)->len = 20;              /* five steps */
    start();
    run(24 * L16);
    on = on_n(0);
    CHECK(on && near(on->t, 15 * L16 + 7, 4));
    CHECK(off_of(on) && near(off_of(on)->t, 20 * L16 + 10, 6));
    /* longer than sixteen steps (whole steps past them), and round from the pattern's end to its start */
    CHECK(step_len_q(step_len_code(20 * 4)) == 80 && step_len_code(64 * 4) == LEN_MAX && step_len_q(LEN_MAX) == 256);
    stop();
    reset();
    P.pat[0][0].len = 32;
    note(0, 0, 60, 100);
    st(0, 0)->len = (uint8_t)step_len_code(20 * 4);
    note(0, 28, 62, 100);
    st(0, 28)->len = (uint8_t)step_len_code(8 * 4);
    start();
    run(40 * L16);
    on = on_n(0);
    CHECK(on && on->a == 60 && off_of(on) && near(off_of(on)->t, 20 * L16 + 10, 8));
    on = on_n(1);
    CHECK(on && on->a == 62 && off_of(on) && near(off_of(on)->t, 36 * L16 + 18, 10));
    printf("ok %s\n", cur);
}

static void t_chord(void)
{
    cur = "chord";
    reset();
    st(0, 0)->note[0] = 60;
    st(0, 0)->note[1] = 64;
    st(0, 0)->note[2] = 67;
    st(0, 0)->note[3] = 71;
    st(0, 0)->vel = 90;
    start();
    run(2 * L16);
    CHECK(count(E_ON, 0) == 4 && count(E_OFF, 0) == 4);
    CHECK(on_n(3)->a == 71 && on_n(3)->b == 90 && on_n(0)->tag != on_n(3)->tag);
    printf("ok %s\n", cur);
}

static void t_pulse(void)
{
    cur = "pulse";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_PULSE;
    st(0, 0)->cval = 1;               /* two repeats: the step plays three times, over steps 2 and 3 */
    note(0, 1, 62, 100);              /* (covered: it gives way) */
    note(0, 3, 64, 100);
    start();
    run(4 * L16 + 10);
    CHECK(count(E_ON, 0) == 4);
    CHECK(on_n(1)->a == 60 && near(on_n(1)->t, L16, 1));
    CHECK(on_n(2)->a == 60 && near(on_n(2)->t, 2 * L16 + 1, 1));
    CHECK(on_n(3)->a == 64 && near(on_n(3)->t, 3 * L16 + 1, 2));   /* in time: step 4 where it was */
    printf("ok %s\n", cur);
}

static void t_pulse_kit(void)          /* a kit's pulse: only the trick's sounds repeat, the others play on */
{
    int kicks = 0, hats = 0, k2 = 0, i;
    cur = "pulse_kit";
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    note(0, 0, 1, 100);               /* the kick on step 1, pulsed over steps 2-3 */
    st(0, 0)->comp = SC_PULSE;
    st(0, 0)->cval = 1;
    for (i = 0; i < 4; i++)
        note(0, i, 3, 80);            /* hats on every step (on step 1 too: they repeat with the kick) */
    note(0, 2, 1, 100);               /* a kick on step 3 too: covered, the pulse's stands for it */
    note(0, 4, 1, 100);               /* and on 5: after the pulse, where it was */
    start();
    run(5 * L16 + 10);
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_DRUM && ev[i].trk == 0) {
            kicks += ev[i].a == 0;
            hats += ev[i].a == 2;
            k2 += ev[i].a == 0 && near(ev[i].t, L16, 2);
        }
    CHECK(kicks == 4 && hats == 4 && k2 == 1);   /* kicks on 1, 2, 3, 5 (3's own not twice); a hat a step */
    printf("ok %s\n", cur);
}

static void t_hold(void)
{
    cur = "hold";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_HOLD;
    st(0, 0)->cval = 1;               /* sounds three steps */
    note(0, 1, 62, 100);              /* (covered) */
    note(0, 3, 64, 100);
    start();
    run(4 * L16 + 10);
    CHECK(count(E_ON, 0) == 2);
    CHECK(near(nth(E_OFF, 0, 0)->t, 3 * L16 + 1, 2));
    CHECK(on_n(1)->a == 64 && near(on_n(1)->t, 3 * L16 + 1, 2));   /* in time */
    printf("ok %s\n", cur);
}

static void t_multiply(void)
{
    cur = "multiply";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_MULTIPLY;
    st(0, 0)->cval = 3;               /* four hits */
    note(0, 1, 62, 100);
    start();
    run(2 * L16);
    CHECK(count(E_ON, 0) == 5 && count(E_OFF, 0) >= 4);
    CHECK(near(on_n(1)->t, L16 / 4, 2) && near(on_n(2)->t, L16 / 2, 2) && near(on_n(3)->t, 3 * L16 / 4, 2));
    CHECK(on_n(0)->tag != on_n(1)->tag && on_n(4)->a == 62);
    printf("ok %s\n", cur);
}

/* flam: a grace hit on the step, a little over half its velocity, then the step's own 4/32 of a step later */
static void t_flam(void)
{
    cur = "flam";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_FLAM;
    st(0, 0)->cval = 3;               /* 4/32 of a step */
    note(0, 1, 62, 100);
    start();
    run(2 * L16);
    CHECK(count(E_ON, 0) == 3);
    CHECK(near(on_n(0)->t, 0, 2) && on_n(0)->b == 55 && on_n(0)->a == 60);
    CHECK(near(on_n(1)->t, L16 / 8, 2) && on_n(1)->b == 100 && on_n(1)->a == 60);
    CHECK(on_n(2)->a == 62 && near(on_n(2)->t, L16, 2));
    printf("ok %s\n", cur);
}

static void t_velocity(void)
{
    cur = "velocity";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_VELOCITY;
    st(0, 0)->cval = 5;               /* 100 */
    note(0, 1, 60, 50);
    st(0, 1)->comp = SC_VELOCITY;
    st(0, 1)->cval = 0;               /* 4 */
    note(0, 2, 60, 50);
    st(0, 2)->comp = SC_VELOCITY;
    st(0, 2)->cval = 8;               /* 0: silent */
    start();
    run(4 * L16);
    CHECK(count(E_ON, 0) == 2 && on_n(0)->b == 100 && on_n(1)->b == 4);
    printf("ok %s\n", cur);
}

static void t_ramp(void)
{
    cur = "ramp";
    reset();
    P.pat[0][0].len = 1;
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_RAMP_UP;
    st(0, 0)->cval = 3;               /* five iterations over an octave: degrees 0 1 2 4 5, then back */
    start();
    run(7 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 62 && on_n(2)->a == 64 && on_n(3)->a == 67 && on_n(4)->a == 69 &&
          on_n(5)->a == 60 && on_n(6)->a == 62);
    reset();
    P.pat[0][0].len = 1;
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_RAMP_UP;
    st(0, 0)->cval = 0;               /* two iterations: the tonic and the middle of the octave */
    start();
    run(3 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 65 && on_n(2)->a == 60);
    reset();
    P.pat[0][0].len = 1;
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_RAMP_DOWN;
    st(0, 0)->cval = 5;               /* two iterations over three octaves: 0 and -10 degrees */
    start();
    run(3 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 43 && on_n(2)->a == 60);
    printf("ok %s\n", cur);
}

static void t_random(void)
{
    int i, spread = 0;
    cur = "random";
    reset();
    P.pat[0][0].len = 1;
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_RANDOM;
    st(0, 0)->cval = 2;               /* one of four positions within the octave */
    start();
    run(60 * L16);
    CHECK(count(E_ON, 0) == 60);
    for (i = 0; i < 60; i++) {
        CHECK(in_major(on_n(i)->a) && on_n(i)->a >= 60 && on_n(i)->a <= 72);
        spread |= on_n(i)->a != 60;
    }
    CHECK(spread);
    printf("ok %s\n", cur);
}

static void t_portamento(void)
{
    cur = "portamento";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_PORTAMENTO;
    st(0, 0)->cval = 4;               /* 50 % of a 125 ms step */
    start();
    run(L16);
    CHECK(on_n(0)->c >= 61 && on_n(0)->c <= 63);
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_PORTAMENTO;
    st(0, 0)->cval = 8;               /* off */
    start();
    run(L16);
    CHECK(on_n(0)->c == 0);
    printf("ok %s\n", cur);
}

static void t_bend(void)
{
    int i, max = 0, min = 0, last = 1;
    cur = "bend";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_BEND;
    st(0, 0)->cval = 1;               /* up-down */
    start();
    run_blocks(2 * L16);              /* (a bend moves once a stretch: the synth glides it across the chunks) */
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_BEND) {
            if (ev[i].a > max)
                max = ev[i].a;
            last = ev[i].a;
        }
    CHECK(max >= 190 && last == 0 && count(E_BEND, 0) > 20);
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_BEND;
    st(0, 0)->cval = 0;               /* down-up */
    start();
    run(2 * L16);
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_BEND && ev[i].a < min)
            min = ev[i].a;
    CHECK(min <= -190);
    printf("ok %s\n", cur);
}

/* a pattern's saved loop: it starts at the loop's first step and wraps at its end, the rest of the pattern kept */
static void t_loop(void)
{
    int i;
    cur = "loop";
    reset();
    P.pat[0][0].len = 64;
    for (i = 0; i < 64; i++)
        note(0, i, 30 + i, 100);
    P.pat[0][0].lstart = 48;                         /* bar 4 */
    P.pat[0][0].lend = 0;
    start();
    run(20 * L16);
    CHECK(on_n(0)->a == 30 + 48 && on_n(1)->a == 30 + 49);
    CHECK(on_n(15)->a == 30 + 63 && on_n(16)->a == 30 + 48);
    P.pat[0][0].lstart = 8;                          /* steps 9 to 12 */
    P.pat[0][0].lend = 12;
    stop();
    nev = 0;
    start();
    run(10 * L16);
    CHECK(on_n(0)->a == 30 + 8 && on_n(3)->a == 30 + 11 && on_n(4)->a == 30 + 8 && on_n(9)->a == 30 + 9);
    /* a bar jump queued while playing: at the next bar line (every 16 steps) it jumps and sets the loop */
    reset();
    P.pat[0][0].len = 64;
    for (i = 0; i < 64; i++)
        note(0, i, 30 + i, 100);
    start();
    run(2 * L16);
    seq_bar_go(&S, 0, 48, 48, 0);
    run(16 * L16);
    CHECK(on_n(14)->a == 30 + 14 && on_n(15)->a == 30 + 15 && on_n(16)->a == 30 + 48);
    CHECK(P.pat[0][0].lstart == 48 && S.crop_dirty);
    /* one bar key: jump to that bar at the bar line and play on through the pattern, the loop cleared */
    reset();
    P.pat[0][0].len = 64;
    for (i = 0; i < 64; i++)
        note(0, i, 30 + i, 100);
    P.pat[0][0].lstart = 16;
    P.pat[0][0].lend = 32;
    start();
    run(2 * L16);
    seq_bar_go(&S, 0, 48, 0, 0);
    run(36 * L16);
    CHECK(on_n(14)->a == 30 + 30 && on_n(15)->a == 30 + 31 && on_n(16)->a == 30 + 48 && on_n(31)->a == 30 + 63);
    CHECK(on_n(32)->a == 30 && on_n(33)->a == 30 + 1);
    CHECK(P.pat[0][0].lstart == 0 && P.pat[0][0].lend == 0);
    printf("ok %s\n", cur);
}

static void t_jump(void)
{
    int i;
    cur = "jump";
    reset();
    for (i = 0; i < 16; i++)
        note(0, i, 60 + i, 100);
    st(0, 1)->comp = SC_JUMP;
    st(0, 1)->cval = 0;               /* to step 1 */
    start();
    run(4 * L16);
    CHECK(on_n(2)->a == 60 && on_n(3)->a == 61);
    st(0, 1)->cval = 3;               /* to step 13 */
    stop();
    nev = 0;
    start();
    run(4 * L16);
    CHECK(on_n(2)->a == 72 && on_n(3)->a == 73);
    st(0, 1)->cval = 5;               /* one back */
    stop();
    nev = 0;
    start();
    run(4 * L16);
    CHECK(on_n(2)->a == 60 && on_n(3)->a == 61);
    st(0, 1)->cval = 7;               /* stay */
    stop();
    nev = 0;
    start();
    run(4 * L16);
    CHECK(on_n(1)->a == 61 && on_n(2)->a == 61 && on_n(3)->a == 61);
    st(0, 1)->cval = 4;               /* one forward: skips step 3 */
    stop();
    nev = 0;
    start();
    run(4 * L16);
    CHECK(on_n(2)->a == 63 && on_n(3)->a == 64);
    /* a four-bar pattern: the beats past step 16 (values 10..21: to 17 .. 61) */
    reset();
    P.pat[0][0].len = 64;
    for (i = 0; i < 64; i++)
        note(0, i, 30 + i, 100);
    st(0, 1)->comp = SC_JUMP;
    st(0, 1)->cval = 10;              /* to step 17 */
    start();
    run(4 * L16);
    CHECK(on_n(2)->a == 30 + 16 && on_n(3)->a == 30 + 17);
    st(0, 1)->cval = 21;              /* to step 61 */
    stop();
    nev = 0;
    start();
    run(4 * L16);
    CHECK(on_n(2)->a == 30 + 60 && on_n(3)->a == 30 + 61);
    st(0, 1)->cval = 13;              /* to step 29 */
    stop();
    nev = 0;
    start();
    run(4 * L16);
    CHECK(on_n(2)->a == 30 + 28);
    printf("ok %s\n", cur);
}

/* a step's chance and its pass tricks decide whether the step happens, its jump included; a jump back (or stay)
 * starts a new pass, so the pass tricks keep counting inside a jump loop */
static void t_jump_chance(void)
{
    int i, visits = 0, jumps = 0, prev = -1;
    static const int want_ab[] = {60, 61, 60, 62, 63, 60, 61, 60, 62, 63};
    static const int want_sk[] = {60, 60, 61, 62, 63, 60, 60, 61, 62, 63};
    cur = "jump chance";
    reset();
    P.pat[0][0].len = 4;              /* empty steps (a jump works on one): the log keeps only the steps */
    st(0, 1)->comp = SC_JUMP;
    st(0, 1)->cval = 5;               /* one back */
    st(0, 1)->cond = 25;
    S.t[0].rng = 0x12345678u;         /* a fixed seed */
    start();
    run(1600 * L16);
    CHECK(nev < NEV);
    for (i = 0; i < nev; i++) {
        if (ev[i].kind != E_STEP || ev[i].trk != 0)
            continue;
        if (prev == 1) {
            visits++;
            jumps += ev[i].a == 0;
        }
        prev = ev[i].a;
    }
    CHECK(visits > 300 && jumps * 100 > visits * 18 && jumps * 100 < visits * 32);
    /* a condition inside the loop: step 2 plays (and jumps back) on the first of every two passes */
    stop();
    reset();
    P.pat[0][0].len = 4;
    for (i = 0; i < 4; i++)
        note(0, i, 60 + i, 100);
    st(0, 1)->comp = SC_JUMP;
    st(0, 1)->cval = 5;
    st(0, 1)->cond = COND_AB + 0;     /* 1:2 */
    start();
    run(16 * L16);   /* a step that does not happen still takes its time */
    CHECK(count(E_ON, 0) >= 10);
    for (i = 0; i < 10; i++)
        CHECK(on_n(i)->a == want_ab[i]);
    /* skip trigger inside a stay loop: step 1 stays twice in every three passes, then the pattern goes on */
    stop();
    reset();
    P.pat[0][0].len = 4;
    for (i = 0; i < 4; i++)
        note(0, i, 60 + i, 100);
    st(0, 0)->comp = SC_JUMP;
    st(0, 0)->cval = 7;               /* stay */
    st(0, 0)->comp2 = SC_SKIP;
    st(0, 0)->cval2 = SK_VAL(2, 1);   /* a cycle of three, skipping its last pass */
    start();
    run(16 * L16);   /* a step that does not happen still takes its time */
    CHECK(count(E_ON, 0) >= 10);
    for (i = 0; i < 10; i++)
        CHECK(on_n(i)->a == want_sk[i]);
    printf("ok %s\n", cur);
}

static void t_skip(void)
{
    int k;
    cur = "skip";
    reset();
    P.pat[0][0].len = 1;
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_SKIP;
    st(0, 0)->cval = SK_VAL(1, 0);    /* a cycle of two, playing on its last pass: every second pass */
    start();
    run(6 * L16);
    CHECK(count(E_ON, 0) == 3 && near(on_n(0)->t, L16, 1) && near(on_n(1)->t, 3 * L16 + 1, 2));
    st(0, 0)->cval = SK_VAL(2, 0);    /* every third */
    stop();
    nev = 0;
    start();
    run(9 * L16);
    CHECK(count(E_ON, 0) == 3 && near(on_n(0)->t, 2 * L16 + 1, 2));
    st(0, 0)->cval = SK_VAL(3, 1);    /* a cycle of four, skipping its last pass */
    stop();
    nev = 0;
    start();
    run(8 * L16 - L16 / 2);           /* (mid-step: a step due at the window's end may fire a few samples early) */
    CHECK(count(E_ON, 0) == 6 && on_n(0)->t == 0 && near(on_n(3)->t, 4 * L16 + 2, 2));
    st(0, 0)->cval = SK_VAL(3, 2);    /* only the first of four */
    stop();
    nev = 0;
    start();
    run(8 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 2 && on_n(0)->t == 0 && near(on_n(1)->t, 4 * L16 + 2, 2));
    st(0, 0)->cval = SK_VAL(9, 0);    /* a random cycle length: some passes play */
    stop();
    nev = 0;
    start();
    run(60 * L16);
    CHECK(count(E_ON, 0) > 5 && count(E_ON, 0) < 55);
    /* skip the parameter lock: the lock is applied on the cycle's last pass only; the note plays every pass */
    reset();
    P.pat[0][0].len = 1;
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_SKIP_LOCK;
    st(0, 0)->cval = SK_VAL(1, 0);
    k = lane_alloc(P.lane, 0, 0, TP_CUT);
    P.lane[k].val[0] = 40;
    start();
    run(4 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 4 && count(E_LOCK, 0) == 1 && near(nth(E_LOCK, 0, 0)->t, L16, 1));
    /* skip the step component: the velocity component in comp2 runs on the cycle's last pass only */
    reset();
    P.pat[0][0].len = 1;
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_SKIP_COMP;
    st(0, 0)->cval = SK_VAL(1, 0);
    st(0, 0)->comp2 = SC_VELOCITY;
    st(0, 0)->cval2 = 0;              /* 4 */
    start();
    run(4 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 4 && on_n(0)->b == 100 && on_n(1)->b == 4 && on_n(2)->b == 100 && on_n(3)->b == 4);
    /* the skip in comp2 gates the component in comp the same way */
    st(0, 0)->comp = SC_MULTIPLY;
    st(0, 0)->cval = 1;               /* two hits */
    st(0, 0)->comp2 = SC_SKIP_COMP;
    st(0, 0)->cval2 = SK_VAL(1, 0);
    stop();
    nev = 0;
    start();
    run(4 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 6);
    printf("ok %s\n", cur);
}

/* two components on one step, and the tonality component's ten options */
static void t_components(void)
{
    int i, lo = 0, hi = 0;
    cur = "components";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_MULTIPLY;
    st(0, 0)->cval = 1;               /* two hits */
    st(0, 0)->comp2 = SC_VELOCITY;
    st(0, 0)->cval2 = 7;              /* 127 */
    start();
    run(L16);
    CHECK(count(E_ON, 0) == 2 && on_n(0)->b == 127 && on_n(1)->b == 127 && near(on_n(1)->t, L16 / 2, 2));
    CHECK(SC_DEFAULT[SC_PULSE] == 3 && SC_DEFAULT[SC_PORTAMENTO] == 3 && SK_N(SC_DEFAULT[SC_SKIP]) == 1 &&
          SK_MODE(SC_DEFAULT[SC_SKIP]) == 0);
    /* tonality: the fixed intervals in C major */
    reset();
    for (i = 0; i < 7; i++) {
        note(0, i, 60, 100);
        st(0, i)->comp = SC_TONALITY;
        st(0, i)->cval = (uint8_t)i;
    }
    start();
    run(7 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 60);                       /* ignore / transpose only: no brain shift */
    CHECK(on_n(2)->a == 72 && on_n(3)->a == 67 && on_n(4)->a == 64);   /* octave, fifth, third (major) */
    CHECK(on_n(5)->a == 61 && on_n(6)->a == 59);                       /* chromatic up, down */
    /* the third by the scale: minor from D, a minor key's third from its tonic */
    reset();
    note(0, 0, 62, 100);
    st(0, 0)->comp = SC_TONALITY;
    st(0, 0)->cval = 4;
    start();
    run(L16);
    CHECK(on_n(0)->a == 65);
    reset();
    S.brain_key = 9;
    S.brain_scale = BS_MINOR;
    par[AUX_BRAIN][TP_E2] = 9;
    par[AUX_BRAIN][TP_E3] = BS_MINOR;
    note(0, 0, 57, 100);
    st(0, 0)->comp = SC_TONALITY;
    st(0, 0)->cval = 4;
    start();
    run(L16);
    CHECK(on_n(0)->a == 60);
    /* quantize: 100 % snaps C# to C (ties go down), 33 % some of the time */
    reset();
    P.pat[0][0].len = 1;
    note(0, 0, 61, 100);
    st(0, 0)->comp = SC_TONALITY;
    st(0, 0)->cval = 9;
    start();
    run(10 * L16);
    for (i = 0; i < 10; i++)
        CHECK(on_n(i)->a == 60);
    st(0, 0)->cval = 7;
    stop();
    nev = 0;
    start();
    run(100 * L16);
    for (i = 0; i < 100; i++) {
        lo += on_n(i)->a == 60;
        hi += on_n(i)->a == 61;
    }
    CHECK(lo > 10 && lo < 60 && lo + hi == 100);
    /* with the brain: ignore sits the step out, transpose only moves it chromatically */
    reset();
    par[0][TP_BRAIN] = 1;
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_TONALITY;
    st(0, 0)->cval = 0;
    note(0, 1, 62, 100);
    st(0, 1)->comp = SC_TONALITY;
    st(0, 1)->cval = 1;
    note(0, 2, 62, 100);
    start();
    seq_brain_key(&S, 64, 1);         /* +2 degrees */
    run(3 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 66 && on_n(2)->a == 65);
    printf("ok %s\n", cur);
}

static void t_cond(void)
{
    cur = "cond";
    reset();
    P.pat[0][0].len = 1;
    note(0, 0, 60, 100);
    st(0, 0)->cond = 0;
    start();
    run(100 * L16);
    CHECK(count(E_ON, 0) == 100);
    st(0, 0)->cond = 1;
    stop();
    nev = 0;
    start();
    run(200 * L16);
    CHECK(count(E_ON, 0) <= 12);
    st(0, 0)->cond = 99;
    stop();
    nev = 0;
    start();
    run(200 * L16);
    CHECK(count(E_ON, 0) >= 188);
    st(0, 0)->cond = 50;
    stop();
    nev = 0;
    start();
    run(400 * L16);
    CHECK(count(E_ON, 0) > 150 && count(E_ON, 0) < 250);
    st(0, 0)->cond = COND_AB + 0;     /* 1:2 */
    stop();
    nev = 0;
    start();
    run(6 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 3 && on_n(1)->t > 2 * L16 - 2);
    st(0, 0)->cond = COND_AB + 1;     /* 2:2 */
    stop();
    nev = 0;
    start();
    run(6 * L16);
    CHECK(count(E_ON, 0) == 3 && near(on_n(0)->t, L16, 1));
    printf("ok %s\n", cur);
}

static void t_locks(void)
{
    int k, i, prev, seen = 0;
    cur = "locks";
    reset();
    note(0, 0, 60, 100);
    note(0, 2, 62, 100);
    k = lane_alloc(P.lane, 0, 0, TP_CUT);
    CHECK(k >= 0 && lane_find(P.lane, 0, 0, TP_CUT) == k && lane_count(P.lane) == 1);
    P.lane[k].val[0] = 10;
    P.lane[k].val[2] = 50;
    CHECK(step_has_lock(P.lane, 0, 0, 2) && !step_has_lock(P.lane, 0, 0, 1));
    start();
    run(4 * L16);
    CHECK(count(E_LOCK, 0) == 2);
    CHECK(nth(E_LOCK, 0, 0)->t == 0 && nth(E_LOCK, 0, 0)->a == TP_CUT && nth(E_LOCK, 0, 0)->b == 10);
    CHECK(nth(E_LOCK, 0, 0) < on_n(0));                                 /* the lock before the note */
    CHECK(near(nth(E_LOCK, 0, 1)->t, 2 * L16 + 1, 1) && nth(E_LOCK, 0, 1)->b == 50);
    /* the pattern wraps: 50 holds to the end (nothing restores the knob), then step 1's 10 again */
    run(14 * L16);
    CHECK(count(E_LOCK, 0) == 3 && nth(E_LOCK, 0, 2)->b == 10 && near(nth(E_LOCK, 0, 2)->t, 16 * L16 + 8, 1));
    stop();
    CHECK(nth(E_LOCK, 0, 3) && nth(E_LOCK, 0, 3)->b == LOCK_NONE);     /* stop: the knob again */
    /* a step that plays without a lock gets the knob back; the empty steps before it kept the lock */
    note(0, 5, 64, 100);
    nev = 0;
    start();
    run(6 * L16);
    CHECK(count(E_LOCK, 0) == 3 && nth(E_LOCK, 0, 1)->b == 50 && nth(E_LOCK, 0, 2)->b == LOCK_NONE &&
          near(nth(E_LOCK, 0, 2)->t, 5 * L16 + 1, 1));
    stop();
    memset(&P.pat[0][0].st[5], 0, sizeof P.pat[0][0].st[5]);
    /* shape: the value walks from 10 to 50 across the two steps */
    P.pat[0][0].shape = 100;
    nev = 0;
    start();
    run(2 * L16);
    prev = 10;
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_LOCK) {
            CHECK(ev[i].b >= prev && ev[i].b <= 50);
            prev = ev[i].b;
            seen++;
        }
    CHECK(seen > 10 && prev == 50);
    /* t_ring_ramp (Task 18d fix 1): a shaped lock lane on the character type, crush (3) to tilt (5) and back: the walk
     * never sends 4 (the cut ring, synth.h CT_GONE4), and still lands on each end */
    stop();
    lane_clear(P.lane, k);
    k = lane_alloc(P.lane, 0, 0, TP_CTYPE);
    CHECK(k >= 0);
    P.lane[k].val[0] = CT_CRUSH;
    P.lane[k].val[2] = CT_TILT;
    nev = 0;
    start();
    run(16 * L16);
    {
        int four = 0, got3 = 0, got5 = 0, mid = 0;
        for (i = 0; i < nev; i++)
            if (ev[i].kind == E_LOCK && ev[i].a == TP_CTYPE) {
                four += ev[i].b == CT_GONE4;
                got3 += ev[i].b == CT_CRUSH;
                got5 += ev[i].b == CT_TILT;
                mid++;
            }
        printf("    ring ramp: %d type locks, %d of them 4\n", mid, four);
        CHECK(four == 0 && got3 > 0 && got5 > 0);
    }
    stop();
    printf("ok %s\n", cur);
}

static void t_scene(void)
{
    cur = "scene";
    reset();
    note(0, 0, 60, 100);
    P.pat[0][1].st[0].note[0] = 72;
    P.pat[0][1].st[0].vel = 100;
    P.scene[1].used = 1;
    P.scene[1].pat[0] = 1;
    start();
    run(L16);
    seq_cue_scene(&S, 1, 0);
    run(20 * L16);
    CHECK(count(E_SCENE, -1) == 1 && nth(E_SCENE, -1, 0)->a == 1 && near(nth(E_SCENE, -1, 0)->t, 16 * L16 + 8, 1));
    CHECK(on_n(1)->a == 72 && near(on_n(1)->t, 16 * L16 + 8, 1) && S.scene == 1 && S.ppat[0] == 1);
    /* at once */
    seq_set_scene(&S, 0);
    run(L16);
    CHECK(S.scene == 0 && S.ppat[0] == 0);
    printf("ok %s\n", cur);
}

static void t_song(void)
{
    cur = "song";
    reset();
    note(0, 0, 60, 100);
    P.scene[1].used = 1;
    P.scene[1].pat[0] = 1;
    P.pat[0][1].st[0].note[0] = 72;
    P.pat[0][1].st[0].vel = 100;
    P.song.len = 2;
    P.song.loop = 1;
    P.song.slot[0].scene = 0;
    P.song.slot[0].rep = 2;
    P.song.slot[1].scene = 1;
    P.song.slot[1].rep = 1;
    S.song_on = 1;
    start();
    run(49 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 60 && on_n(2)->a == 72 && on_n(3)->a == 60);
    CHECK(near(on_n(2)->t, 32 * L16 + 16, 1));
    printf("ok %s\n", cur);
}

/* a song slot counts bars of 16 sixteenths, whatever track 1's length: a 64-step pattern on track 1 plays two
 * bars of it under repeats 2, then the next slot (its pattern from the top); a track whose pattern stays goes on */
static void t_song_bars(void)
{
    cur = "song-bars";
    reset();
    P.pat[0][0].len = 64;
    note(0, 0, 60, 100);
    note(0, 32, 61, 100);             /* bar 3 of track 1's pattern: never reached */
    P.pat[1][0].len = 64;
    note(1, 0, 40, 100);
    note(1, 16, 41, 100);
    note(1, 32, 42, 100);
    P.scene[1].used = 1;
    P.scene[1].pat[0] = 1;
    P.pat[0][1].st[0].note[0] = 72;
    P.pat[0][1].st[0].vel = 100;
    P.song.len = 2;
    P.song.loop = 1;
    P.song.slot[0].scene = 0;
    P.song.slot[0].rep = 2;
    P.song.slot[1].scene = 1;
    P.song.slot[1].rep = 1;
    S.song_on = 1;
    start();
    run(49 * L16);
    CHECK(count(E_ON, 0) == 3 && on_n(0)->a == 60 && on_n(1)->a == 72 && on_n(2)->a == 60);
    CHECK(near(on_n(1)->t, 32 * L16 + 16, 1) && near(on_n(2)->t, 48 * L16 + 24, 1));
    CHECK(count(E_ON, 1) == 3 && nth(E_ON, 1, 2)->a == 42 && near(nth(E_ON, 1, 2)->t, 32 * L16 + 16, 1));
    /* (track 2, the same pattern in both scenes, runs on through the slots: its bar 3 in slot 2) */
    printf("ok %s\n", cur);
}

/* a song with its loop off ends at its last bar line: the next bar's downbeat doesn't sound, and the clock out
 * stops there (a bar's 96 ticks, no 97th at the line, then the stop). (up U6: upstream d1de146's t_song_end) */
static void t_song_end(void)
{
    int i, clocks = 0;
    cur = "song-end";
    reset();
    S.clock = SEQ_CLK_SEND;
    note(0, 0, 60, 100);
    note(0, 8, 62, 100);
    P.song.len = 1;
    P.song.loop = 0;
    P.song.slot[0].scene = 0;
    P.song.slot[0].rep = 1;
    S.song_on = 1;
    start();
    run_blocks(3 * 16 * L16);         /* (as engine_render: the clock goes at a stretch's end) */
    CHECK(!S.playing && count(E_ON, 0) == 2 && on_n(0)->a == 60 && on_n(1)->a == 62);
    for (i = 0; i < nev; i++)
        clocks += ev[i].kind == E_MIDI && ev[i].a == 0xF8;
    CHECK(clocks == 96 && midi_n(0xFC) == 1);
    /* (the stop after the start and the 96, at the bar line) */
    CHECK(nth(E_MIDI, -1, 97)->a == 0xFC && near(nth(E_MIDI, -1, 97)->t, 16 * L16 + 8, 1));
    printf("ok %s\n", cur);
}

static void t_brain(void)
{
    cur = "brain";
    CHECK(brain_shift(60, 0, BS_MAJOR, 2, 1) == 64 && brain_shift(62, 0, BS_MAJOR, 2, 1) == 65 &&
          brain_shift(64, 0, BS_MAJOR, 2, 1) == 67);
    CHECK(brain_shift(60, 0, BS_MAJOR, 2, 2) == 64 && brain_shift(62, 0, BS_MAJOR, 2, 2) == 66);
    CHECK(brain_shift(60, 0, BS_MAJOR, -1, 1) == 59 && brain_shift(60, 0, BS_MAJOR, 7, 1) == 72);
    CHECK(brain_shift(61, 0, BS_MAJOR, 1, 1) == 62);          /* C# snaps to C first */
    CHECK(brain_shift(60, 0, BS_MAJOR, 2, 0) == 60);
    CHECK(scale_step(60, 0, BS_CHROMATIC, 3) == 63 && scale_step(60, 9, BS_MINOR, 1) == 62);
    /* the brain in the sequence: the BRAIN track's key sets the degree, routed tracks follow */
    reset();
    note(0, 0, 60, 100);
    note(1, 0, 60, 100);
    par[0][TP_BRAIN] = 1;
    start();
    seq_brain_key(&S, 64, 1);         /* E over C major: +2 degrees */
    run(17 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 64);
    CHECK(nth(E_ON, 1, 1)->a == 60);  /* not routed */
    /* a brain step: a chord whose lowest note is A3 (57), two degrees under C: the C goes to A */
    P.pat[AUX_BRAIN][0].st[0].note[0] = 60;
    P.pat[AUX_BRAIN][0].st[0].note[1] = 57;
    P.pat[AUX_BRAIN][0].st[0].note[2] = 64;
    P.pat[AUX_BRAIN][0].st[0].vel = 100;
    stop();
    nev = 0;
    start();
    run(L16);
    CHECK(on_n(0)->a == 57);
    /* a chord on the brain's keys: the lowest key held is the root */
    P.pat[AUX_BRAIN][0].st[0].note[0] = P.pat[AUX_BRAIN][0].st[0].note[1] = P.pat[AUX_BRAIN][0].st[0].note[2] = 0;
    stop();
    nev = 0;
    seq_brain_key(&S, 64, 0);         /* the E from above goes */
    seq_brain_key(&S, 71, 1);         /* B, then G under it: a G chord, +4 degrees */
    seq_brain_key(&S, 67, 1);
    start();
    run(L16);
    CHECK(on_n(0)->a == 67);
    seq_brain_key(&S, 71, 0);
    seq_brain_key(&S, 67, 0);
    run(10);
    /* the link track plays the brain's keys as pressed, in parallel */
    par[AUX_BRAIN][TP_E4] = 2;        /* track 2 */
    par[1][TP_BRAIN] = 0;
    nev = 0;
    seq_brain_key(&S, 62, 1);
    run(10);
    CHECK(count(E_ON, 1) == 1 && nth(E_ON, 1, 0)->a == 62 && S.brain_link == 2);
    seq_brain_key(&S, 62, 0);
    run(10);
    CHECK(count(E_OFF, 1) == 1);
    par[AUX_BRAIN][TP_E4] = 0;
    stop();
    nev = 0;
    start();
    /* a scene carries the brain's state */
    P.scene[1].used = 1;
    P.scene[1].brain_deg = (uint8_t)(int8_t)4;
    P.scene[1].brain_key = 0;
    P.scene[1].brain_scale = BS_MAJOR;
    P.pat[AUX_BRAIN][0].st[0].note[0] = 0;
    seq_set_scene(&S, 1);
    run(17 * L16);
    CHECK(on_n(1)->a == 67);
    printf("ok %s\n", cur);
}

static void t_follow(void)             /* the conductor's FOLLOW track: its lowest note sets the chord */
{
    cur = "follow";
    reset();
    par[AUX_BRAIN][TP_E1] = 3;        /* T3's notes */
    st(2, 0)->note[0] = 67;           /* G under B, D: G is +4 degrees, the nearer way -3 */
    st(2, 0)->note[1] = 71;
    st(2, 0)->note[2] = 74;
    st(2, 0)->vel = 100;
    note(2, 4, 41, 100);              /* F2, a bass note: +3 whatever its octave */
    note(0, 0, 60, 100);              /* T1 follows: the same step hears the chord (T3 fires first) */
    note(0, 4, 60, 100);
    note(1, 0, 60, 100);              /* T2 does not */
    par[0][TP_BRAIN] = 1;
    par[2][TP_BRAIN] = 1;             /* (routed, but the chords' track follows nothing) */
    start();
    run(5 * L16 + 10);
    CHECK(on_n(0)->a == 55 && on_n(1)->a == 65);   /* C down to G (-3), then up to F (+3) */
    CHECK(nth(E_ON, 1, 0)->a == 60);
    CHECK(nth(E_ON, 2, 0)->a == 67 && nth(E_ON, 2, 3)->a == 41);   /* T3 plays as written */
    /* the conductor's own steps give way to the FOLLOW track */
    stop();
    nev = 0;
    P.pat[AUX_BRAIN][0].st[0].note[0] = 62;
    P.pat[AUX_BRAIN][0].st[0].vel = 100;
    st(2, 0)->note[0] = 60;           /* C: degree 0 */
    st(2, 0)->note[1] = st(2, 0)->note[2] = 0;
    start();
    run(L16);
    CHECK(on_n(0)->a == 60);
    /* its keys too: the lowest held */
    stop();
    nev = 0;
    memset(st(2, 0), 0, sizeof(step_t));
    memset(st(2, 4), 0, sizeof(step_t));
    seq_key(&S, 2, 69, 1, 100);       /* A: -2 */
    run(10);
    start();
    run(L16);
    CHECK(on_n(0)->a == 57);
    seq_key(&S, 2, 69, 0, 0);
    par[AUX_BRAIN][TP_E1] = 0;
    P.pat[AUX_BRAIN][0].st[0].note[0] = 0;
    printf("ok %s\n", cur);
}

static void t_harmony(void)            /* harmony: the conductor's chord sets the followers' pitches */
{
    cur = "harmony";
    /* the conductor's step holds a C major triad; "harmony" takes each note to the nearest tone */
    reset();
    P.pat[AUX_BRAIN][0].st[0].note[0] = 60;
    P.pat[AUX_BRAIN][0].st[0].note[1] = 64;
    P.pat[AUX_BRAIN][0].st[0].note[2] = 67;
    P.pat[AUX_BRAIN][0].st[0].vel = 100;
    par[0][TP_BRAIN] = BM_HARMONY;
    note(0, 0, 61, 100);              /* C#: up to C */
    note(0, 1, 62, 100);              /* D: a tie between C and E, down */
    note(0, 2, 66, 100);              /* F#: up to G */
    note(0, 3, 72, 100);              /* C5: already a tone, its register kept */
    start();
    run(4 * L16 + 40);
    CHECK(on_n(0) && on_n(0)->a == 60);
    CHECK(on_n(1) && on_n(1)->a == 60);
    CHECK(on_n(2) && on_n(2)->a == 67);
    CHECK(on_n(3) && on_n(3)->a == 72);
    stop();
    /* "chord deg": the note's place in the scale picks a chord tone (C E G, cycled) */
    reset();
    P.pat[AUX_BRAIN][0].st[0].note[0] = 60;
    P.pat[AUX_BRAIN][0].st[0].note[1] = 64;
    P.pat[AUX_BRAIN][0].st[0].note[2] = 67;
    P.pat[AUX_BRAIN][0].st[0].vel = 100;
    par[0][TP_BRAIN] = BM_DEGREE;
    note(0, 0, 60, 100);              /* C: the root */
    note(0, 1, 62, 100);              /* D: the third */
    note(0, 2, 64, 100);              /* E: the fifth */
    note(0, 3, 65, 100);              /* F: back to the root */
    note(0, 4, 67, 100);              /* G: the third */
    note(0, 5, 69, 100);              /* A: the fifth */
    note(0, 6, 71, 100);              /* B: the root, an octave up */
    start();
    run(7 * L16 + 40);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67 && on_n(3)->a == 60);
    CHECK(on_n(4)->a == 64 && on_n(5)->a == 67 && on_n(6)->a == 72);
    stop();
    /* a lone conductor note is its diatonic triad (G: G B D) */
    reset();
    P.pat[AUX_BRAIN][0].st[0].note[0] = 67;
    P.pat[AUX_BRAIN][0].st[0].vel = 100;
    par[0][TP_BRAIN] = BM_HARMONY;
    note(0, 0, 62, 100);              /* D: the triad's fifth an octave down */
    start();
    run(L16 + 40);
    CHECK(on_n(0)->a == 62);
    stop();
    /* the FOLLOW track's step: all of its notes are the chord */
    reset();
    par[AUX_BRAIN][TP_E1] = 3;        /* T3 */
    st(2, 0)->note[0] = 60;           /* C E G, not just the C */
    st(2, 0)->note[1] = 64;
    st(2, 0)->note[2] = 67;
    st(2, 0)->vel = 100;
    par[0][TP_BRAIN] = BM_HARMONY;
    note(0, 0, 61, 100);              /* C#: to C, not to the scale's D */
    start();
    run(L16 + 40);
    CHECK(on_n(0)->a == 60);
    stop();
    /* the FOLLOW track's held keys are the chord too */
    reset();
    par[AUX_BRAIN][TP_E1] = 3;
    par[0][TP_BRAIN] = BM_HARMONY;
    note(0, 0, 61, 100);
    seq_key(&S, 2, 60, 1, 100);
    seq_key(&S, 2, 64, 1, 100);
    seq_key(&S, 2, 67, 1, 100);
    run(10);
    start();
    run(L16 + 40);
    CHECK(on_n(0)->a == 60);
    seq_key(&S, 2, 60, 0, 0);
    seq_key(&S, 2, 64, 0, 0);
    seq_key(&S, 2, 67, 0, 0);
    stop();
    /* no chord at all: mode 3 falls back to diatonic (a degree of 0 leaves the note) */
    reset();
    par[0][TP_BRAIN] = BM_HARMONY;
    start();
    S.brain_chord = 0;                /* (an empty chord: as before harmony) */
    seq_key(&S, 0, 62, 1, 100);       /* D: C E G would take it down to C */
    seq_keys_live(&S, 0, &sink);
    CHECK(on_n(0) && on_n(0)->a == 62);
    seq_key(&S, 0, 62, 0, 0);
    seq_keys_live(&S, 0, &sink);
    stop();
    printf("ok %s\n", cur);
}

static void t_arp(void)
{
    cur = "arp";
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 6;                /* 1/16 */
    par[0][TP_P2] = 0;                /* up */
    par[0][TP_P3] = 1;
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    run(4 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 4 && on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67 && on_n(3)->a == 60);
    CHECK(near(on_n(1)->t, L16 + 1, 2) && near(on_n(2)->t, 2 * L16 + 1, 2));
    CHECK(nth(E_OFF, 0, 0) && near(nth(E_OFF, 0, 0)->t, L16 / 4 + 1, 2));   /* length short: a quarter period */
    seq_key(&S, 0, 60, 0, 0);
    seq_key(&S, 0, 64, 0, 0);
    seq_key(&S, 0, 67, 0, 0);
    run(2 * L16);
    CHECK(count(E_ON, 0) == 4 && count(E_OFF, 0) == 4);
    /* down, two octaves, 1/8 */
    nev = 0;
    par[0][TP_P1] = 3;
    par[0][TP_P2] = 1;
    par[0][TP_P3] = 2;
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    run(8 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 4 && on_n(0)->a == 76 && on_n(1)->a == 72 && on_n(2)->a == 64 && on_n(3)->a == 60);
    CHECK(near(on_n(1)->t - on_n(0)->t, 2 * L16 + 1, 2));
    /* hold: the keys may go */
    par[0][TP_P4] = 1;
    seq_key(&S, 0, 60, 0, 0);
    seq_key(&S, 0, 64, 0, 0);
    run(4 * L16);
    CHECK(count(E_ON, 0) == 6);
    /* up-down 1: the ends once */
    nev = 0;
    par[0][TP_P4] = 0;
    par[0][TP_P2] = 2;
    par[0][TP_P3] = 1;
    par[0][TP_P1] = 6;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    run(6 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67 && on_n(3)->a == 64 && on_n(4)->a == 60 &&
          on_n(5)->a == 64);
    /* up-down 2: the ends repeated */
    nev = 0;
    par[0][TP_P2] = 3;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    run(8 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67 && on_n(3)->a == 67 && on_n(4)->a == 64 &&
          on_n(5)->a == 60 && on_n(6)->a == 60 && on_n(7)->a == 64);
    /* 1/64: four notes a sixteenth, the key's velocity */
    nev = 0;
    par[0][TP_P1] = 10;
    par[0][TP_P2] = 0;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 77);
    run(L16 + 10);
    CHECK(count(E_ON, 0) == 5 && near(on_n(1)->t - on_n(0)->t, L16 / 4, 2) && on_n(0)->b == 77);
    /* 1/4T: three notes a quarter */
    nev = 0;
    par[0][TP_P1] = 2;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    run(8 * L16 + 10);
    CHECK(count(E_ON, 0) == 4 && near(on_n(1)->t - on_n(0)->t, 8 * L16 / 3, 3));
    /* the dotted speeds (format 23): 1/8D a note every three sixteenths, 1/16D every one and a half */
    nev = 0;
    par[0][TP_P1] = 1;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    run(9 * L16 + 10);
    CHECK(count(E_ON, 0) == 4 && near(on_n(1)->t - on_n(0)->t, 3 * L16, 2) && near(on_n(3)->t - on_n(0)->t, 9 * L16, 6));
    nev = 0;
    par[0][TP_P1] = 4;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    run(6 * L16 + 10);
    CHECK(count(E_ON, 0) == 5 && near(on_n(1)->t - on_n(0)->t, 3 * L16 / 2, 2) && near(on_n(4)->t - on_n(0)->t, 6 * L16, 6));
    /* a stored speed past the end plays the last (1/64) */
    nev = 0;
    par[0][TP_P1] = 40;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    run(L16 + 10);
    CHECK(count(E_ON, 0) == 5 && near(on_n(1)->t - on_n(0)->t, L16 / 4, 2));
    /* the styles over an up arp of 60 64 67 71: A 1 2 1 3 1 4, B 1 3 2 4 3 1, C 1 1 2 2, D 1 3 2 4, E 2 1 4 3 */
    nev = 0;
    par[0][TP_P1] = 6;
    par[0][TP_AP2] = 1;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    seq_key(&S, 0, 71, 1, 100);
    run(6 * L16 + 10);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 60 && on_n(3)->a == 67 && on_n(4)->a == 60 &&
          on_n(5)->a == 71);
    nev = 0;
    par[0][TP_AP2] = 2;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    seq_key(&S, 0, 71, 1, 100);
    run(6 * L16 + 10);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 67 && on_n(2)->a == 64 && on_n(3)->a == 71 && on_n(4)->a == 67 &&
          on_n(5)->a == 60);
    nev = 0;
    par[0][TP_AP2] = 3;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    run(4 * L16 + 10);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 60 && on_n(2)->a == 64 && on_n(3)->a == 64);
    nev = 0;
    par[0][TP_AP2] = 4;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    seq_key(&S, 0, 71, 1, 100);
    run(4 * L16 + 10);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 67 && on_n(2)->a == 64 && on_n(3)->a == 71);
    nev = 0;
    par[0][TP_AP2] = 5;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    seq_key(&S, 0, 67, 1, 100);
    seq_key(&S, 0, 71, 1, 100);
    run(4 * L16 + 10);
    CHECK(on_n(0)->a == 64 && on_n(1)->a == 60 && on_n(2)->a == 71 && on_n(3)->a == 67);
    /* page 2: length long = 90 % of the period, glide high = 120 ms, stereo wide = +-60 alternating */
    nev = 0;
    par[0][TP_AP2] = 0;
    par[0][TP_AP1] = 2;
    par[0][TP_AP3] = 2;
    par[0][TP_AP4] = 2;
    seq_key_all_off(&S, 0);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    run(2 * L16 + 10);
    CHECK(count(E_ON, 0) == 3 && on_n(0)->c == 120 && off_of(on_n(0)) && near(off_of(on_n(0))->t - on_n(0)->t, L16 / 10 * 9, 3));
    CHECK(count(E_PAN, 0) >= 2 && nth(E_PAN, 0, 0)->a == 60 && nth(E_PAN, 0, 1)->a == -60);
    par[0][TP_AP1] = 0;
    nev = 0;
    run(2 * L16);
    CHECK(off_of(on_n(0)) && near(off_of(on_n(0))->t - on_n(0)->t, L16 / 4, 3));
    par[0][TP_AP1] = par[0][TP_AP3] = par[0][TP_AP4] = 0;
    /* while playing, the first note waits for the grid */
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 6;
    par[0][TP_P3] = 1;
    start();
    run(L16 / 2);
    seq_key(&S, 0, 60, 1, 100);
    run(2 * L16);
    CHECK(on_n(0) && near(on_n(0)->t, L16, 2));
    printf("ok %s\n", cur);
}

static void t_maestro(void)
{
    static const uint8_t chord[3] = {60, 64, 67};
    cur = "maestro";
    reset();
    par[0][TP_PLAYER] = PL_STRUM;
    seq_key(&S, 0, 62, 1, 90);            /* a fresh strum: its triad (C E G) on the key, in the scale: D minor */
    run(10);
    CHECK(count(E_ON, 0) == 3 && on_n(1)->a == 65 && on_n(2)->a == 69);
    seq_key(&S, 0, 62, 0, 0);
    run(10);
    nev = 0;
    /* keys held together: the chord (as held: the first key's strum stops), then one key plays it from there */
    seq_key(&S, 0, 57, 1, 90);
    seq_key(&S, 0, 60, 1, 90);
    seq_key(&S, 0, 64, 1, 90);
    run(10);
    CHECK(S.player[0].nchord == 3 && S.player[0].chord[0] == 57 && S.player[0].chord[2] == 64);
    seq_key(&S, 0, 57, 0, 0);
    seq_key(&S, 0, 60, 0, 0);
    seq_key(&S, 0, 64, 0, 0);
    run(10);
    nev = 0;
    seq_key(&S, 0, 62, 1, 90);            /* a minor triad from D */
    run(10);
    CHECK(count(E_ON, 0) == 3 && on_n(0)->a == 62 && on_n(1)->a == 65 && on_n(2)->a == 69);
    seq_key(&S, 0, 62, 0, 0);
    run(10);
    nev = 0;
    seq_maestro_record(&S, 0, chord, 3);
    seq_key(&S, 0, 62, 1, 90);
    run(10);
    CHECK(count(E_ON, 0) == 3 && on_n(0)->a == 62 && on_n(1)->a == 65 && on_n(2)->a == 69 && on_n(0)->b == 90);
    seq_key(&S, 0, 62, 0, 0);
    run(10);
    CHECK(count(E_OFF, 0) == 3);
    {                                             /* the harmonic field of C major from C E G: F major, B diminished;
                                                   * a key outside the scale, the chord in parallel (C#: C# F G#) */
        static const struct { int key, n1, n2; } HF[3] = {{65, 69, 72}, {71, 74, 77}, {61, 65, 68}};
        for (int k = 0; k < 3; k++) {
            nev = 0;
            seq_key(&S, 0, HF[k].key, 1, 90);
            run(10);
            CHECK(count(E_ON, 0) == 3 && on_n(0)->a == HF[k].key && on_n(1)->a == HF[k].n1 && on_n(2)->a == HF[k].n2);
            seq_key(&S, 0, HF[k].key, 0, 0);
            run(10);
        }
        nev = 0;                                  /* a learned C7 (C E G Bb): G gives G7 (G B D F), the Bb's flat kept */
        {
            static const uint8_t C7[4] = {60, 64, 67, 70};
            seq_maestro_record(&S, 0, C7, 4);
        }
        seq_key(&S, 0, 67, 1, 90);
        run(10);
        CHECK(count(E_ON, 0) == 4 && on_n(1)->a == 71 && on_n(2)->a == 74 && on_n(3)->a == 77);
        seq_key(&S, 0, 67, 0, 0);
        run(10);
        seq_maestro_record(&S, 0, chord, 3);
    }
    /* roll 63: a note per sequencer step of the track (a sixteenth at scale 1), 21 = a third of that */
    nev = 0;
    par[0][TP_P1] = 63;
    seq_key(&S, 0, 60, 1, 90);
    run(3 * L16);
    CHECK(count(E_ON, 0) == 3 && near(on_n(1)->t - on_n(0)->t, L16, 2) && near(on_n(2)->t - on_n(1)->t, L16, 2));
    seq_key(&S, 0, 60, 0, 0);
    nev = 0;
    par[0][TP_P1] = 21;
    P.pat[0][0].scale = TS_2;
    seq_key(&S, 0, 60, 1, 90);
    run(3 * L16);
    CHECK(count(E_ON, 0) == 3 && near(on_n(1)->t - on_n(0)->t, 2 * L16 / 3, 3));
    P.pat[0][0].scale = TS_1;
    seq_key(&S, 0, 60, 0, 0);
    /* down, and up-down alternating per strum */
    nev = 0;
    par[0][TP_P2] = 1;
    seq_key(&S, 0, 60, 1, 90);
    run(3 * L16);
    CHECK(on_n(0)->a == 67 && on_n(1)->a == 64 && on_n(2)->a == 60);
    seq_key(&S, 0, 60, 0, 0);
    nev = 0;
    par[0][TP_P2] = 2;
    seq_key(&S, 0, 60, 1, 90);
    run(3 * L16);
    seq_key(&S, 0, 60, 0, 0);
    seq_key(&S, 0, 60, 1, 90);
    run(3 * L16);
    CHECK(on_n(0)->a == 60 && on_n(2)->a == 67 && on_n(3)->a == 67 && on_n(5)->a == 60);
    seq_key(&S, 0, 60, 0, 0);
    /* eight notes in the buffer */
    nev = 0;
    par[0][TP_P1] = 0;
    par[0][TP_P2] = 0;
    {
        static const uint8_t eight[8] = {48, 52, 55, 59, 60, 64, 67, 71};
        seq_maestro_record(&S, 0, eight, 8);
    }
    seq_key(&S, 0, 48, 1, 90);
    run(10);
    CHECK(count(E_ON, 0) == 8 && on_n(7)->a == 71);
    seq_key(&S, 0, 48, 0, 0);
    run(10);
    seq_maestro_record(&S, 0, chord, 3);
    nev = 0;
    par[0][TP_P1] = 63;
    seq_key(&S, 0, 60, 1, 90);
    run(3 * L16);
    /* hold: the chord stays after the key */
    par[0][TP_P4] = 1;
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    CHECK(count(E_OFF, 0) == 0);
    seq_key(&S, 0, 65, 1, 90);
    run(10);
    CHECK(count(E_OFF, 0) == 3);
    printf("ok %s\n", cur);
}

static void t_player_switch(void)     /* the player changed while its notes sound: they go */
{
    cur = "player_switch";
    reset();
    par[0][TP_PLAYER] = PL_STRUM;
    seq_key(&S, 0, 60, 1, 90);
    run(10);
    CHECK(count(E_ON, 0) == 3 && count(E_OFF, 0) == 0);
    par[0][TP_PLAYER] = PL_OFF;
    run(10);
    CHECK(count(E_OFF, 0) == 3);
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    /* direct keys, then an arp: the key's note goes */
    nev = 0;
    seq_key(&S, 0, 62, 1, 90);
    run(10);
    CHECK(count(E_ON, 0) == 1);
    par[0][TP_PLAYER] = PL_ARP;
    run(10);
    CHECK(count(E_OFF, 0) == 1);
    seq_key(&S, 0, 62, 0, 0);
    run(10);
    /* a latched arp, latch turned off with no key down: it stops */
    nev = 0;
    par[0][TP_P1] = 6;
    par[0][TP_P4] = 1;
    seq_key(&S, 0, 64, 1, 90);
    seq_key(&S, 0, 64, 0, 0);
    run(3 * L16);
    CHECK(count(E_ON, 0) >= 2);
    par[0][TP_P4] = 0;
    run(10);
    nev = 0;
    run(3 * L16);
    CHECK(count(E_ON, 0) == 0);
    printf("ok %s\n", cur);
}

static int step_ons(int trk)          /* notes a step played (TAG_STEP, bit 16): not a key's, not a generator's */
{
    int i, n = 0;
    for (i = 0; i < nev; i++)
        n += ev[i].kind == E_ON && ev[i].trk == trk && (ev[i].tag & (1u << 16)) != 0;
    return n;
}

static void t_player_direct(void)     /* OFF, EUCLID and STARS: the keys play as they are, and changes among them keep a held key */
{
    cur = "player_direct";
    reset();
    par[0][TP_PLAYER] = PL_EUCLID;
    run(10);
    seq_key(&S, 0, 60, 1, 90);
    run(10);
    CHECK(count(E_ON, 0) == 1 && count(E_OFF, 0) == 0);
    par[0][TP_PLAYER] = PL_STARS;
    run(10);
    par[0][TP_PLAYER] = PL_OFF;
    run(10);
    par[0][TP_PLAYER] = PL_EUCLID;
    run(10);
    CHECK(count(E_ON, 0) == 1 && count(E_OFF, 0) == 0);     /* the key sounded through three changes */
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    CHECK(count(E_OFF, 0) == 1);                            /* and its release still reaches the engine */
    /* a player that takes the keys over lets the direct key go, as OFF to ARP does */
    nev = 0;
    seq_key(&S, 0, 62, 1, 90);
    run(10);
    par[0][TP_PLAYER] = PL_STARS;
    run(10);
    CHECK(count(E_OFF, 0) == 0);
    par[0][TP_PLAYER] = PL_HOLD;
    run(10);
    CHECK(count(E_OFF, 0) == 1);
    seq_key(&S, 0, 62, 0, 0);
    run(10);
    /* the other way: HOLD to STARS keeps what hold sounded? no: hold lets go of its notes, as any change from a player */
    nev = 0;
    par[0][TP_PLAYER] = PL_HOLD;
    run(10);
    seq_key(&S, 0, 64, 1, 90);
    run(10);
    CHECK(count(E_ON, 0) == 1);
    par[0][TP_PLAYER] = PL_STARS;
    run(10);
    CHECK(count(E_OFF, 0) == 1);
    printf("ok %s\n", cur);
}

static void t_player_all_off(void)    /* ALL NOTES OFF reaches the held keys under every direct player (no stuck notes) */
{
    int p;
    cur = "player_all_off";
    for (p = PL_EUCLID; p <= PL_STARS; p++) {
        reset();
        par[0][TP_PLAYER] = (uint8_t)p;
        run(10);
        seq_key(&S, 0, 60, 1, 90);
        seq_key(&S, 0, 64, 1, 90);
        run(10);
        CHECK(count(E_ON, 0) == 2 && count(E_OFF, 0) == 0);
        seq_key_all_off(&S, 0);
        run(10);
        CHECK(count(E_OFF, 0) == 2);
    }
    /* a kit track's keys do not go through the player at all: unchanged by STARS */
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    par[0][TP_PLAYER] = PL_STARS;
    run(10);
    seq_key(&S, 0, 1, 1, 100);
    run(10);
    CHECK(count(E_DRUM, 0) == 1);
    seq_key(&S, 0, 1, 0, 0);
    run(10);
    CHECK(count(E_DOFF, 0) == 1);
    printf("ok %s\n", cur);
}

static int eu_live;                   /* ghosts_for: a Euclid record with one generator on (G7), REPLACE */
static void eu_replace_on(int trk)    /* track trk's Euclid record: generator 1 on (4 in 16, note 72), REPLACE */
{
    gen_t g;
    gen_defaults(&g, GK_EUCLID, 0);
    g.eu.replace = 1;
    g.eu.g[0].en = 1;
    g.eu.g[0].note = 72;
    CHECK(gen_store(&P, trk, &g) == 0);
}
static int ghosts_for(int player, int with_steps)    /* the pump's ghosts of a muted track 1 with two steps */
{
    int n;
    reset();
    if (eu_live)
        eu_replace_on(0);
    if (with_steps) {
        note(0, 0, 60, 100);
        note(0, 4, 64, 100);
    }
    par[0][TP_PLAYER] = (uint8_t)player;
    S.mute = 1;
    start();
    run(6 * L16);
    n = count(E_GHOST, 0);
    S.mute = 0;
    return n;
}

static void t_stars_supersedes(void)  /* STARS and a REPLACE EUCLID supersede the steps; OFF and an OVERLAY (or empty) EUCLID play
                                       * them; steps keep advancing */
{
    int d1, d0;
    cur = "stars_supersedes";
    reset();
    note(0, 0, 60, 100);
    note(0, 4, 64, 100);
    par[0][TP_PLAYER] = PL_STARS;
    start();
    run(6 * L16);
    CHECK(step_ons(0) == 0);                          /* the steps do not sound ... */
    CHECK(count(E_STEP, 0) >= 5);                     /* ... and still advance (locks and conditions with them) */
    stop();
    par[0][TP_PLAYER] = PL_EUCLID;                    /* G7: the default record (every generator off) leaves the steps */
    nev = 0;
    start();
    run(6 * L16);
    CHECK(step_ons(0) == 2);
    stop();
    eu_replace_on(0);                                 /* G7 REPLACE with a generator on: only Euclid plays */
    nev = 0;
    start();
    run(6 * L16);
    CHECK(step_ons(0) == 0);
    CHECK(count(E_STEP, 0) >= 5);
    stop();
    CHECK(gen_store(&P, 0, &(gen_t){.kind = GK_NONE}) == 0);   /* (back to an unwritten record: the defaults, every generator off) */
    par[0][TP_PLAYER] = PL_OFF;
    nev = 0;
    start();
    run(6 * L16);
    CHECK(step_ons(0) == 2);
    stop();
    /* a muted track's steps feed the pump only when they would play: not under STARS (compared with no steps at all,
     * so a generator's own ghosts, if the timer sends any, cancel out) */
    CHECK(ghosts_for(PL_OFF, 1) == 2);
    CHECK(ghosts_for(PL_STARS, 1) == ghosts_for(PL_STARS, 0));
    CHECK(ghosts_for(PL_EUCLID, 1) == 2);             /* the default record: the steps feed it */
    eu_live = 1;                                      /* REPLACE with a generator on: the generator's ghosts only */
    CHECK(ghosts_for(PL_EUCLID, 1) == ghosts_for(PL_EUCLID, 0));
    CHECK(ghosts_for(PL_EUCLID, 0) > 0);
    eu_live = 0;
    /* a kit: the same gate (compared with no steps) */
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    note(0, 0, 1, 100);
    note(0, 4, 2, 100);
    par[0][TP_PLAYER] = PL_STARS;
    start();
    run(6 * L16);
    d1 = count(E_DRUM, 0);
    stop();
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    par[0][TP_PLAYER] = PL_STARS;
    start();
    run(6 * L16);
    d0 = count(E_DRUM, 0);
    CHECK(d1 == d0);
    printf("ok %s\n", cur);
}

static const char *g_name(unsigned i) { (void)i; return "c"; }
static void g_spin(unsigned i, char *o) { (void)i; o[0] = 's'; o[1] = 0; }
static int g_tilt(unsigned v) { return (int)v; }
static void g_note(int n, char *o) { (void)n; o[0] = 'n'; o[1] = 0; }
static const char *g_snd(int s) { (void)s; return "s"; }
static const ge_env_t GEV = {g_name, g_spin, g_tilt, g_note, g_snd, 128, {200, 120}};

static int gen_tag(const ev_t *e) { return (e->tag & 0xF00u) == 0x500u && !(e->tag & (1u << 16)); }   /* TAG_GEN */
static int gen_ons(int trk)
{
    int i, n = 0;
    for (i = 0; i < nev; i++)
        n += ev[i].kind == E_ON && ev[i].trk == trk && gen_tag(&ev[i]);
    return n;
}
static int gen_offs(int trk)
{
    int i, n = 0;
    for (i = 0; i < nev; i++)
        n += ev[i].kind == E_OFF && ev[i].trk == trk && gen_tag(&ev[i]);
    return n;
}

/* STARS left (or a panic): every generator note goes off, hold ones too. NOTE: this harness drives seq_advance into one
 * live sink, so it cannot see the look-ahead; it is NOT the panic proof under the look-ahead (that is gen_la_panic_test, a
 * queued-sink emulation). A panic here is seq_key_panic (C_PANIC); seq_key_all_off (a track switch, USB lost) leaves the
 * generator's notes sounding (owner decision N16). */
static void t_gen_release(void)
{
    static const int TO[4] = {PL_OFF, PL_EUCLID, PL_ARP, -1};   /* -1: stay STARS, panic */
    cur = "gen_release";
    for (int hold = 0; hold < 2; hold++)
        for (int c = 0; c < 4; c++) {
            uint8_t rec[GE_REC], gs = 0;
            int on;
            reset();
            ge_default(rec, GE_KIND_STARS, 0, &GEV);
            if (hold)                                           /* gate 100: hold (an off at NEVER, ended only by release) */
                ge_edit(rec, GE_KIND_STARS, 0, 2, 0, &gs, 50, &GEV);   /* the knob itself: gate 50 + 50 clamps at the synth's 100 */
            memcpy(P.gen.rec[0], rec, GE_REC);
            P.gen.ver = GEN_VER;                                /* (an unversioned block reads as the defaults) */
            par[0][TP_PLAYER] = PL_STARS;
            start();
            run(64 * L16);                                      /* four bars: stars cross the zero line */
            on = gen_ons(0);
            CHECK(on > 0);
            if (TO[c] >= 0)
                par[0][TP_PLAYER] = (uint8_t)TO[c];
            else
                seq_key_panic(&S, 0);
            run(10);
            CHECK(gen_offs(0) == on);                           /* one off for every on, none left hanging */
            stop();
        }
    /* N16: a plain all-off (selecting another track) does not end a generator's notes: a hold pad keeps sounding */
    {
        uint8_t rec[GE_REC], gs = 0;
        int on, off0;
        reset();
        ge_default(rec, GE_KIND_STARS, 0, &GEV);
        ge_edit(rec, GE_KIND_STARS, 0, 2, 0, &gs, 50, &GEV);
        memcpy(P.gen.rec[0], rec, GE_REC);
        P.gen.ver = GEN_VER;
        par[0][TP_PLAYER] = PL_STARS;
        start();
        run(64 * L16);
        on = gen_ons(0);
        CHECK(on > 0);
        off0 = gen_offs(0);                                     /* (voices the generator itself retired on the way) */
        seq_key_all_off(&S, 0);
        run(10);
        CHECK(gen_offs(0) == off0);                             /* nothing released: the pad sounds on */
        seq_key_panic(&S, 0);
        run(10);
        CHECK(gen_offs(0) == on);                               /* the panic ends it */
        stop();
    }
    printf("ok %s\n", cur);
}

static int drums_of(int player, int with_steps)   /* a kit's drum hits for a pulse-trick pattern, with or without its steps */
{
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    par[0][TP_PLAYER] = (uint8_t)player;
    if (with_steps) {
        note(0, 0, 1, 100);                       /* the kick on step 1, pulsed over the next step (as t_pulse_kit) */
        st(0, 0)->comp = SC_PULSE;
        st(0, 0)->cval = 1;
        note(0, 1, 3, 80);
    }
    start();
    run(5 * L16 + 10);
    return count(E_DRUM, 0);
}

static void t_stars_emitters(void)    /* spec U2: no other step emitter sounds under STARS (a pulse trick's repeats) */
{
    cur = "stars_emitters";
    CHECK(drums_of(PL_OFF, 1) > drums_of(PL_OFF, 0));            /* control: the pattern sounds under OFF */
    CHECK(drums_of(PL_STARS, 1) == drums_of(PL_STARS, 0));       /* and not under STARS (compared with no steps at all) */
    printf("ok %s\n", cur);
}

static void t_stars_flam(void)        /* v0.8: a flam step (SC_FLAM) sets its grace hit only when the step plays, so STARS supersedes it too */
{
    cur = "stars_flam";
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_FLAM;
    st(0, 0)->cval = 3;
    par[0][TP_PLAYER] = PL_OFF;
    start();
    run(2 * L16);
    CHECK(step_ons(0) == 2);                          /* control: the grace and the step's own hit under OFF */
    stop();
    reset();
    note(0, 0, 60, 100);
    st(0, 0)->comp = SC_FLAM;
    st(0, 0)->cval = 3;
    par[0][TP_PLAYER] = PL_STARS;
    start();
    run(2 * L16);
    CHECK(step_ons(0) == 0);                          /* no grace note, no hit: the step is superseded */
    printf("ok %s\n", cur);
}

static void t_step_players(void)      /* the arp and the strum play the steps' notes too */
{
    ev_t *a, *b, *c;
    cur = "step_players";
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 6;                /* 1/16 */
    par[0][TP_P3] = 1;
    st(0, 0)->note[0] = 60;
    st(0, 0)->note[1] = 64;
    st(0, 0)->note[2] = 67;
    st(0, 0)->vel = 100;
    st(0, 0)->len = 16;               /* four steps */
    start();
    run(8 * L16);
    CHECK(count(E_ON, 0) == 4 && on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67 && on_n(3)->a == 60);
    CHECK(near(on_n(0)->t, 0, 2) && near(on_n(3)->t, 3 * L16 + 2, 4));
    CHECK(count(E_OFF, 0) == 4);
    stop();
    /* a key held joins the step's notes */
    nev = 0;
    start();
    seq_key(&S, 0, 72, 1, 100);
    run(4 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 4 && on_n(3)->a == 72);
    seq_key(&S, 0, 72, 0, 0);
    stop();
    /* strum: a step's chord rolled, all ending together; one note: the strum's chord from it */
    reset();
    par[0][TP_PLAYER] = PL_STRUM;
    par[0][TP_P1] = 21;               /* a third of a step between the notes */
    st(0, 0)->note[0] = 67;
    st(0, 0)->note[1] = 60;
    st(0, 0)->note[2] = 64;
    st(0, 0)->vel = 100;
    st(0, 0)->len = 8;                /* two steps */
    st(0, 4)->note[0] = 62;
    st(0, 4)->vel = 100;
    start();
    run(3 * L16);
    CHECK(count(E_ON, 0) == 3);
    a = on_n(0), b = on_n(1), c = on_n(2);
    CHECK(a->a == 60 && b->a == 64 && c->a == 67);
    CHECK(near(b->t - a->t, L16 / 3u, 4) && near(c->t - b->t, L16 / 3u, 4));
    CHECK(off_of(a) && off_of(c) && near(off_of(a)->t, 2 * L16 + 2, 6) && near(off_of(c)->t, 2 * L16 + 2, 6));
    nev = 0;
    run(3 * L16);                                 /* (step 5's D: the chord on it, in the scale: D minor) */
    CHECK(count(E_ON, 0) == 3 && on_n(0)->a == 62 && on_n(1)->a == 65 && on_n(2)->a == 69);
    printf("ok %s\n", cur);
}

static void t_random_player(void)     /* the random player: the grid's active slots, the pool, the phrase knobs */
{
    cur = "random-player";
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P1] = 127;                          /* every step sounds */
    par[0][TP_P2] = par[0][TP_P3] = 0;            /* the phrase locked */
    par[0][TP_P4] = 0;              /* the step's own octave */
    par[0][TP_AP2] = 8;
    P.pat[0][0].len = 8;
    lane_pool_set(P.lane, 0, 0, 1u << 0);         /* C only */
    start();
    run(7 * L16 + 100);
    CHECK(count(E_ON, 0) == 8);                   /* no slot set: every step of the grid plays */
    for (int i = 0; i < count(E_ON, 0); i++)
        CHECK(on_n(i)->a == 60);
    stop();
    /* active slots: only the steps set play (a step's note only marks it on) */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P4] = 0;
    par[0][TP_P1] = 127;
    par[0][TP_AP2] = 8;
    P.pat[0][0].len = 8;
    lane_pool_set(P.lane, 0, 0, 1u << 0);
    st(0, 1)->note[0] = 60;
    st(0, 1)->vel = 100;
    st(0, 4)->note[0] = 60;
    st(0, 4)->vel = 100;
    start();
    run(7 * L16 + 100);
    CHECK(count(E_ON, 0) == 2);
    stop();
    /* the phrase is the same in the next cycle: pitch and rhythm locked */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P4] = 0;
    par[0][TP_P1] = 127;
    par[0][TP_AP2] = 8;
    P.pat[0][0].len = 8;
    lane_pool_set(P.lane, 0, 0, 0x0FFFu);
    start();
    run(15 * L16 + 100);
    CHECK(count(E_ON, 0) == 16);
    for (int i = 0; i < 8; i++) {
        CHECK(on_n(i)->a == on_n(i + 8)->a);
        CHECK(on_n(i)->b == on_n(i + 8)->b);
    }
    stop();
    /* pitch 100 %: the next cycle's pitches move on */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P4] = 0;
    par[0][TP_P1] = 127;
    par[0][TP_P2] = 127;
    par[0][TP_AP2] = 8;
    P.pat[0][0].len = 8;
    lane_pool_set(P.lane, 0, 0, 0x0FFFu);
    start();
    run(15 * L16 + 100);
    {
        int moved = 0;
        CHECK(count(E_ON, 0) == 16);
        for (int i = 0; i < 8; i++)
            moved |= on_n(i)->a != on_n(i + 8)->a;
        CHECK(moved);
    }
    stop();
    /* note % 0: silence; octave range +1: two registers only */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P4] = 0;
    par[0][TP_P1] = 0;
    start();
    run(7 * L16 + 100);
    CHECK(count(E_ON, 0) == 0);
    stop();
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P1] = 127;
    par[0][TP_P4] = 0;                            /* 0/+1: two registers */
    par[0][TP_RUP] = 1;
    lane_pool_set(P.lane, 0, 0, 1u << 0);
    start();
    run(15 * L16 + 100);
    CHECK(count(E_ON, 0) == 16);
    for (int i = 0; i < count(E_ON, 0); i++)
        CHECK(on_n(i)->a == 60 || on_n(i)->a == 72);
    stop();
    /* octave range, by the two knobs (down, up): 0/0 keeps the step's own; -1/+1 is three registers, both outer ones
     * heard; -1/0 only below; 0/+3 up to three above */
    for (int r = 0; r < 4; r++) {
        static const uint8_t DN[4] = {0, 1, 1, 0}, UP[4] = {0, 1, 0, 3};
        static const int LO[4] = {60, 48, 48, 60}, HI[4] = {60, 72, 60, 96};
        int seen_lo = 0, seen_hi = 0;
        reset();
        par[0][TP_PLAYER] = PL_RAND;
        par[0][TP_P1] = 127;
        par[0][TP_P4] = DN[r];
        par[0][TP_RUP] = UP[r];
        par[0][TP_AP2] = 16;                      /* a 16-step phrase: each step draws its own octave */
        lane_pool_set(P.lane, 0, 0, 1u << 0);
        start();
        run(15 * L16 + 100);
        CHECK(count(E_ON, 0) == 16);
        for (int i = 0; i < count(E_ON, 0); i++) {
            CHECK(on_n(i)->a >= LO[r] && on_n(i)->a <= HI[r] && on_n(i)->a % 12 == 0);
            seen_lo |= on_n(i)->a == LO[r];
            seen_hi |= on_n(i)->a == HI[r];
        }
        CHECK(seen_lo || r == 3);                 /* (0/+3: four registers, 16 draws: not every one need sound) */
        CHECK(seen_hi || r == 3);
        stop();
    }
    /* velocity and gate: scaled when their knobs ask, within their bands */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P4] = 0;
    par[0][TP_P1] = 127;
    par[0][TP_AP2] = 16;
    par[0][TP_AP3] = 127;
    par[0][TP_AP4] = 127;
    lane_pool_set(P.lane, 0, 0, 1u << 0);
    start();
    run(15 * L16 + 100);
    {
        int varied = 0;
        CHECK(count(E_ON, 0) == 16);
        for (int i = 0; i < count(E_ON, 0); i++) {
            CHECK(on_n(i)->b >= 50 && on_n(i)->b <= 127);
            varied |= on_n(i)->b != 100;
        }
        CHECK(varied);
    }
    stop();
    /* a pulse over a random step repeats that note (it does not draw another) */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P4] = 0;
    par[0][TP_P1] = 127;
    lane_pool_set(P.lane, 0, 0, 0x0FFFu);
    st(0, 0)->comp = SC_PULSE;
    st(0, 0)->cval = 0;                           /* one repeat */
    start();
    run(L16 + 100);
    CHECK(count(E_ON, 0) == 2 && on_n(0)->a == on_n(1)->a);
    stop();
    /* the conductor still moves the generated pitches */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P4] = 0;
    par[0][TP_P1] = 127;
    par[0][TP_BRAIN] = BM_DIATONIC;
    S.brain_key = 0;
    S.brain_scale = BS_MAJOR;
    S.brain_deg = 1;
    lane_pool_set(P.lane, 0, 0, 1u << 0);
    start();
    run(L16 / 2);
    CHECK(count(E_ON, 0) == 1 && on_n(0)->a == 62);   /* C, one scale degree along: D */
    stop();
    /* a step's own tonality option applies to its generated note, as to a written one: "ignore the progression"
     * (0) sits it out of the conductor, "transpose only" (1) moves it chromatically */
    for (int tv = 0; tv < 2; tv++) {
        reset();
        par[0][TP_PLAYER] = PL_RAND;
        par[0][TP_P4] = 0;
        par[0][TP_P1] = 127;
        par[0][TP_BRAIN] = BM_DIATONIC;
        S.brain_key = 0;
        S.brain_scale = BS_MAJOR;
        S.brain_deg = 1;
        lane_pool_set(P.lane, 0, 0, 1u << 0);
        note(0, 0, 60, 100);
        st(0, 0)->comp = SC_TONALITY;
        st(0, 0)->cval = (uint8_t)tv;
        start();
        run(L16 / 2);
        CHECK(count(E_ON, 0) == 1 && on_n(0)->a == (tv ? 62 : 60));   /* (C: ignored; +1 degree as 2 semitones) */
        stop();
    }
    printf("ok %s\n", cur);
}

/* sm B5: a lock on a player's knob (the arp's speed, pattern, length, stereo; the strum's roll and pattern; random's note
 * chance) plays on its step only, then the knob's value again; format 23's speed indices (dotted ones, the 1/64 end) */
static int ons_in(int trk, uint32_t a, uint32_t b)   /* note ons of trk in [a, b) */
{
    int i, n = 0;
    for (i = 0; i < nev; i++)
        n += ev[i].kind == E_ON && ev[i].trk == trk && ev[i].t >= a && ev[i].t < b;
    return n;
}
static ev_t *on_in(int trk, uint32_t a, int k)       /* the k-th note on of trk at or after a */
{
    int i;
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_ON && ev[i].trk == trk && ev[i].t >= a && k-- == 0)
            return &ev[i];
    return 0;
}
static void chord_step(int trk, int step, int len)
{
    st(trk, step)->note[0] = 60;
    st(trk, step)->note[1] = 64;
    st(trk, step)->note[2] = 67;
    st(trk, step)->vel = 100;
    st(trk, step)->len = (uint8_t)len;
}
static int plock(int trk, int step, int param, int v)
{
    int k = lane_find(P.lane, trk, 0, param);
    if (k < 0)
        k = lane_alloc(P.lane, trk, 0, param);
    CHECK(k >= 0);
    P.lane[k].val[step] = (uint8_t)v;
    return k;
}
#define W0(k) ((uint32_t)(k) * L16 > 8u ? (uint32_t)(k) * L16 - 8u : 0u)   /* step k's window from just before its start */
static void t_player_locks(void)
{
    int i;
    ev_t *a, *b, *c;
    cur = "player-locks";
    /* the arp's SPEED: 1/16 on the knob, 1/32 locked on step 2 of four (each step its chord, a step long): 1, 2, 1, 1 notes;
     * the pattern wraps, and step 2 again plays two, the others one */
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 6;
    par[0][TP_P3] = 1;
    P.pat[0][0].len = 4;
    for (i = 0; i < 4; i++)
        chord_step(0, i, 4);
    plock(0, 1, TP_P1, 8);
    start();
    run(8 * L16 + L16 / 2);
    for (i = 0; i < 8; i++)
        CHECK(ons_in(0, W0(i), W0(i + 1)) == (i % 4 == 1 ? 2 : 1));
    CHECK(near(on_in(0, W0(1), 1)->t - on_in(0, W0(1), 0)->t, L16 / 2u, 4));
    stop();
    /* stop gives the knob back: keys played after a stop on the locked step arp at 1/16 */
    nev = 0;
    memset(&P.pat[0][0].st[2], 0, sizeof P.pat[0][0].st[2]);
    P.pat[0][0].len = 16;
    memset(&P.pat[0][0].st[3], 0, sizeof P.pat[0][0].st[3]);
    start();
    run(3 * L16);                                     /* (step 2's lock holds over the empty steps after it) */
    stop();
    nev = 0;
    now = 0;
    seq_key(&S, 0, 60, 1, 100);
    run(3 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 3 && near(on_n(1)->t - on_n(0)->t, L16, 3));
    seq_key(&S, 0, 60, 0, 0);
    run(L16);
    /* a lane cleared while its lock holds (the empty steps after it): the knob's speed again (seq.c lane_forget) */
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 6;
    par[0][TP_P3] = 1;
    chord_step(0, 0, 32);                             /* (eight steps long) */
    {
        int k = plock(0, 0, TP_P1, 8);
        start();
        run(2 * L16 - 16);
        CHECK(ons_in(0, W0(1), W0(2)) == 2);          /* 1/32: the lock */
        lane_clear(P.lane, k);
        run(L16 / 2);                                 /* (forgotten at the next chunk: locks_tick) */
        nev = 0;
        run(3 * L16);
        CHECK(count(E_ON, 0) == 3);                   /* 1/16: the knob */
        stop();
    }
    /* the arp's HOLD locked on (step 1, an empty step): a key let go there stays latched, the arp plays on */
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 6;
    par[0][TP_P3] = 1;
    par[0][TP_P4] = 0;
    plock(0, 0, TP_P4, 1);
    start();
    run(L16 / 4);
    seq_key(&S, 0, 60, 1, 100);
    run(L16);
    seq_key(&S, 0, 60, 0, 0);
    nev = 0;
    run(3 * L16);
    CHECK(count(E_ON, 0) == 3);
    stop();
    /* format 23's speeds through a lock (seq.c ARP_NUM / ARP_DEN): 1/8D = 3 sixteenths, 1/16D = 1.5, 1/64 = a quarter; a lock
     * past the last (a format 22 file's 12, kept as stored) plays as 1/64, as the knob would */
    {
        static const struct { int v; uint32_t gap_q2; int n; } SP[] = {{1, 12, 2}, {4, 6, 3}, {10, 1, 16}, {200, 1, 16}};
        for (i = 0; i < 4; i++) {
            reset();
            par[0][TP_PLAYER] = PL_ARP;
            par[0][TP_P1] = 6;
            par[0][TP_P3] = 1;
            chord_step(0, 0, 16);                     /* (four steps long) */
            plock(0, 0, TP_P1, SP[i].v);
            start();
            run(4 * L16 - 16);
            CHECK(count(E_ON, 0) == SP[i].n);
            CHECK(near(on_n(1)->t - on_n(0)->t, L16 * SP[i].gap_q2 / 4u, 4));
            stop();
        }
    }
    /* the arp's LENGTH (long on step 2), PATTERN (down on step 3: its third note the cycle's first) and STEREO (wide on step
     * 4), each on its step only (the arp's cycle runs on across the steps: 60 64 67 60 64 up) */
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = 6;
    par[0][TP_P3] = 1;
    P.pat[0][0].len = 5;
    for (i = 0; i < 5; i++)
        chord_step(0, i, 4);
    plock(0, 1, TP_AP1, 2);
    plock(0, 2, TP_P2, 1);
    plock(0, 3, TP_AP4, 2);
    start();
    run(5 * L16 + L16 / 2);
    CHECK(on_in(0, W0(1), 0)->a == 64 && on_in(0, W0(2), 0)->a == 60 && on_in(0, W0(3), 0)->a == 60 &&
          on_in(0, W0(4), 0)->a == 64);                 /* (up, its third note 67: down's first, 60) */
    a = on_in(0, W0(0), 0), b = on_in(0, W0(1), 0), c = on_in(0, W0(4), 0);
    CHECK(off_of(a) && off_of(b) && off_of(c));
    CHECK(near(off_of(a)->t - a->t, L16 / 4u, 3) && near(off_of(c)->t - c->t, L16 / 4u, 3));   /* short, the knob's */
    CHECK(near(off_of(b)->t - b->t, L16 / 10u * 9u, 3));                                       /* long, the lock's */
    {
        int wide = 0, other = 0;
        for (i = 0; i < nev; i++)
            if (ev[i].kind == E_PAN && ev[i].trk == 0 && ev[i].a != 0) {
                if (ev[i].t >= W0(3) && ev[i].t < W0(4))
                    wide += ev[i].a == 60 || ev[i].a == -60;
                else
                    other++;
            }
        CHECK(wide == 1 && other == 0);
    }
    stop();
    /* the strum's ROLL: at once on the knob (0), a third of a step between the notes on step 2, at once again on step 3;
     * its PATTERN: down on step 3 */
    reset();
    par[0][TP_PLAYER] = PL_STRUM;
    par[0][TP_P1] = 0;
    P.pat[0][0].len = 4;
    for (i = 0; i < 4; i++)
        chord_step(0, i, 4);
    plock(0, 1, TP_P1, 21);
    plock(0, 2, TP_P2, 1);
    start();
    run(4 * L16 - 16);
    CHECK(ons_in(0, W0(0), W0(1)) == 3 && ons_in(0, W0(1), W0(2)) == 3 && ons_in(0, W0(2), W0(3)) == 3);
    a = on_in(0, W0(0), 0), b = on_in(0, W0(0), 2);
    CHECK(b->t == a->t && a->a == 60 && b->a == 67);
    a = on_in(0, W0(1), 0), b = on_in(0, W0(1), 1), c = on_in(0, W0(1), 2);
    CHECK(near(b->t - a->t, L16 / 3u, 4) && near(c->t - b->t, L16 / 3u, 4));
    a = on_in(0, W0(2), 0), b = on_in(0, W0(2), 2);
    CHECK(b->t == a->t && a->a == 67 && b->a == 60);   /* (down, at once: the roll's lock gone) */
    a = on_in(0, W0(3), 0), b = on_in(0, W0(3), 2);
    CHECK(b->t == a->t && a->a == 60 && b->a == 67);
    stop();
    /* random's NOTE %: every step sounds on the knob (127), step 3 locked to 0 rests */
    reset();
    par[0][TP_PLAYER] = PL_RAND;
    par[0][TP_P1] = 127;
    par[0][TP_AP2] = 8;
    P.pat[0][0].len = 8;
    lane_pool_set(P.lane, 0, 0, 1u << 0);
    for (i = 0; i < 8; i++)
        note(0, i, 60, 100);
    plock(0, 2, TP_P1, 0);
    start();
    run(8 * L16 - 16);
    for (i = 0; i < 8; i++)
        CHECK(ons_in(0, W0(i), W0(i + 1)) == (i == 2 ? 0 : 1));
    stop();
    /* its OCT UP (TP_RUP, past TP_AP4): the step's own octave on the knob (0), up to three up on the locked steps 5-8 */
    lane_clear(P.lane, lane_find(P.lane, 0, 0, TP_P1));
    for (i = 4; i < 8; i++)
        plock(0, i, TP_RUP, 3);
    nev = 0;
    start();
    run(8 * L16 - 16);
    {
        int up = 0;
        CHECK(count(E_ON, 0) == 8);
        for (i = 0; i < 8; i++) {
            ev_t *e = on_in(0, W0(i), 0);
            if (i < 4)
                CHECK(e->a == 60);
            else {
                CHECK(e->a >= 60 && e->a <= 96 && e->a % 12 == 0);
                up += e->a > 60;
            }
        }
        CHECK(up > 0);
    }
    stop();
    printf("ok %s\n", cur);
}

/* sm B5 fix 1. (M5) every converted reader: a lock of value X on every step plays as the knob at X would, and X is
 * heard (the knob's X differs from the default's); (I1) a pattern switch keeps the new pattern's lock, whichever lane
 * slot is lower; (I2) a lane slot reused with the same generation after a new project (patterns_init): its lock is
 * forgotten for its own track and knob; (M2) random's TIME % lock pushes its own step, not the next; (M3) an arp SPEED
 * lock faster than a slow knob is heard on its step */
static ev_t f1_a[NEV], f1_b[NEV];
static int f1_na, f1_nb;
enum { F1_ARP, F1_STRUM, F1_MAESTRO, F1_RAND };
static void f1_setup(int pl)
{
    int i;
    reset();
    if (pl == F1_RAND) {
        static const uint8_t K[9] = {64, 0, 0, 0, 0, 8, 0, 0, 0};   /* P1..AP4, RUP */
        par[0][TP_PLAYER] = PL_RAND;
        for (i = 0; i < 8; i++)
            par[0][TP_P1 + i] = K[i];
        par[0][TP_RUP] = K[8];
        lane_pool_set(P.lane, 0, 0, 1u << 0 | 1u << 4 | 1u << 7);   /* C E G */
        for (i = 0; i < 16; i++)
            note(0, i, 60, 100);
        return;
    }
    par[0][TP_PLAYER] = pl == F1_ARP ? PL_ARP : PL_STRUM;
    if (pl == F1_ARP) {
        par[0][TP_P1] = 6;            /* 1/16 */
        par[0][TP_P3] = 1;
    }
    if (pl == F1_MAESTRO)
        return;                       /* (the keys play it: no steps) */
    for (i = 0; i < 16; i++)
        chord_step(0, i, 4);
}
static int f1_run(int pl, int p, int knob, int lock, ev_t *out)
{
    int i, n = 0;
    f1_setup(pl);
    if (knob >= 0)
        par[0][p] = (uint8_t)knob;
    if (lock >= 0)
        for (i = 0; i < 16; i++)
            plock(0, i, p, lock);
    start();
    if (pl == F1_MAESTRO) {
        run(L16 / 4);
        seq_key(&S, 0, 62, 1, 100);   /* a key held: the strum's chord on it, rolled */
        run(2 * L16);
        seq_key(&S, 0, 62, 0, 0);
        run(L16);
        seq_key(&S, 0, 65, 1, 100);
        run(2 * L16);
        seq_key(&S, 0, 65, 0, 0);
    } else
        run(16 * L16 - 16);
    stop();
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_ON || ev[i].kind == E_OFF || ev[i].kind == E_PAN)
            out[n++] = ev[i];
    return n;
}
static int f1_same(const ev_t *a, int na, const ev_t *b, int nb)
{
    if (na != nb)
        return 0;
    for (int i = 0; i < na; i++)
        if (a[i].kind != b[i].kind || a[i].t != b[i].t || a[i].trk != b[i].trk || a[i].a != b[i].a || a[i].b != b[i].b ||
            a[i].c != b[i].c || a[i].tag != b[i].tag)
            return 0;
    return 1;
}
/* (test only) SEQ_F1=NAME runs that part of t_player_locks_f1 alone: the RED logs */
static int f1_skip(const char *n) { const char *e = getenv("SEQ_F1"); return e && strcmp(e, n) != 0; }
static void t_player_locks_f1(void)
{
    static const struct { int pl, p, x; const char *name; } R[] = {
        {F1_ARP, TP_P1, 8, "arp speed"},       {F1_ARP, TP_P2, 1, "arp pattern"},  {F1_ARP, TP_P3, 2, "arp range"},
        {F1_ARP, TP_AP1, 2, "arp length"},     {F1_ARP, TP_AP2, 2, "arp style"},   {F1_ARP, TP_AP3, 2, "arp glide"},
        {F1_ARP, TP_AP4, 2, "arp stereo"},     {F1_STRUM, TP_P1, 21, "strum roll"}, {F1_STRUM, TP_P2, 1, "strum pattern"},
        {F1_MAESTRO, TP_P1, 21, "strum roll, a key held"},                     {F1_MAESTRO, TP_P2, 1, "strum pattern, a key held"},
        {F1_RAND, TP_P1, 127, "random note %"}, {F1_RAND, TP_P2, 127, "random pitch %"}, {F1_RAND, TP_P3, 127, "random rhythm %"},
        {F1_RAND, TP_P4, 2, "random oct down"}, {F1_RAND, TP_AP1, 127, "random time %"}, {F1_RAND, TP_AP2, 5, "random length"},
        {F1_RAND, TP_AP3, 127, "random vel %"}, {F1_RAND, TP_AP4, 127, "random gate %"}, {F1_RAND, TP_RUP, 2, "random oct up"}};
    int i, k;
    cur = "player-locks-f1";
    for (k = 0; k < (int)(sizeof R / sizeof R[0]) && !f1_skip("oracle"); k++) {
        cur = R[k].name;
        f1_na = f1_run(R[k].pl, R[k].p, R[k].x, -1, f1_a);       /* the knob at X */
        f1_nb = f1_run(R[k].pl, R[k].p, -1, -1, f1_b);           /* the default */
        CHECK(!f1_same(f1_a, f1_na, f1_b, f1_nb));               /* (X is heard) */
        f1_nb = f1_run(R[k].pl, R[k].p, -1, R[k].x, f1_b);       /* X locked on every step */
        CHECK(f1_same(f1_a, f1_na, f1_b, f1_nb));
    }
    cur = "player-locks-f1";
    if (!f1_skip("hold")) {
        /* (M5) a HOLD lock let go at an unlocked step that plays: the latch goes (players_follow_par), the arp stops when that
         * step's notes end */
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 6;
        par[0][TP_P3] = 1;
        plock(0, 0, TP_P4, 1);
        note(0, 4, 72, 100);
        st(0, 4)->len = 4;
        start();
        run(L16 / 4);
        seq_key(&S, 0, 60, 1, 100);
        run(L16);
        seq_key(&S, 0, 60, 0, 0);
        run(3 * L16);
        CHECK(ons_in(0, 2 * L16, 4 * L16 - 8) == 2);                  /* latched: plays on */
        run(4 * L16);
        CHECK(ons_in(0, 6 * L16, 8 * L16) == 0);                      /* step 5 played unlocked: no latch, nothing held */
        stop();
    }
    if (!f1_skip("hold")) {
        /* (M5) the strum's HOLD locked on (step 1, an empty step): a key let go there keeps its chord sounding */
        reset();
        par[0][TP_PLAYER] = PL_STRUM;
        par[0][TP_P1] = 0;
        plock(0, 0, TP_P4, 1);
        start();
        run(L16 / 4);
        seq_key(&S, 0, 60, 1, 100);
        run(L16 / 2);
        nev = 0;
        seq_key(&S, 0, 60, 0, 0);
        run(L16);
        CHECK(count(E_OFF, 0) == 0);                                  /* held */
        stop();
    }
    if (!f1_skip("len")) {
        /* (M5) random's LENGTH locked on one step plays as the knob turned for that step: 3 on step 3 (the cycle ends there,
         * rand_end) and, another run, on step 6 (the cycle already past it: it restarts at once, rand_begin) */
        static const int at[2] = {2, 5};
        for (int r = 0; r < 2; r++) {
            f1_setup(F1_RAND);
            start();
            run(W0(at[r]));
            par[0][TP_AP2] = 3;
            run(L16);
            par[0][TP_AP2] = 8;
            run(16 * L16 - 16 - W0(at[r] + 1));
            stop();
            f1_na = 0;
            for (i = 0; i < nev; i++)
                if (ev[i].kind == E_ON || ev[i].kind == E_OFF)
                    f1_a[f1_na++] = ev[i];
            f1_setup(F1_RAND);
            plock(0, at[r], TP_AP2, 3);
            start();
            run(16 * L16 - 16);
            stop();
            f1_nb = 0;
            for (i = 0; i < nev; i++)
                if (ev[i].kind == E_ON || ev[i].kind == E_OFF)
                    f1_b[f1_nb++] = ev[i];
            CHECK(f1_same(f1_a, f1_na, f1_b, f1_nb));
            f1_nb = f1_run(F1_RAND, TP_AP2, -1, -1, f1_b);           /* (and it is heard) */
            CHECK(!f1_same(f1_a, f1_na, f1_b, f1_nb));
        }
    }
    if (!f1_skip("switch")) {
        /* (I1) a pattern switch: pattern 2's lanes in the lower slots, pattern 1's above them, both locking the arp's SPEED
         * (held on pattern 1's last step at the switch): pattern 2's 1/32 plays from the switch on */
        int s2, s1;
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 6;
        par[0][TP_P3] = 1;
        for (i = 0; i < 16; i++) {
            chord_step(0, i, 4);
            P.pat[0][1].st[i] = P.pat[0][0].st[i];
        }
        s2 = lane_alloc(P.lane, 0, 1, TP_P1);
        s1 = lane_alloc(P.lane, 0, 0, TP_P1);
        CHECK(s2 < s1);
        P.lane[s1].val[15] = 3;       /* 1/8, on pattern 1's last step */
        for (i = 0; i < 16; i++)
            P.lane[s2].val[i] = 8;    /* 1/32 on every step of pattern 2 */
        start();
        run(2 * L16);
        S.pcue[0] = 1;
        run(14 * L16 + L16 / 2);      /* (pattern 2 from the bar line: step 17) */
        nev = 0;
        run(15 * L16);
        CHECK(S.ppat[0] == 1);
        CHECK(count(E_ON, 0) >= 29);  /* 1/32: two a step (the knob's 1/16: 15) */
        stop();
    }
    if (!f1_skip("switchcut")) {
        /* (I1) the same for an engine's lock (TP_CUT): the last value sent at and after the switch is pattern 2's 50 */
        int c2, c1, last = -2;
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        for (i = 0; i < 16; i++) {
            chord_step(0, i, 4);
            P.pat[0][1].st[i] = P.pat[0][0].st[i];
        }
        c2 = lane_alloc(P.lane, 0, 1, TP_CUT);
        c1 = lane_alloc(P.lane, 0, 0, TP_CUT);
        CHECK(c2 < c1);
        P.lane[c1].val[15] = 10;
        for (i = 0; i < 16; i++)
            P.lane[c2].val[i] = 50;   /* (every step of pattern 2: the lock holds, nothing sends it again) */
        start();
        run(2 * L16);
        S.pcue[0] = 1;
        run(16 * L16);
        for (i = 0; i < nev; i++)
            if (ev[i].kind == E_LOCK && ev[i].a == TP_CUT)
                last = ev[i].b;
        CHECK(S.ppat[0] == 1 && last == 50);
        stop();
    }
    if (!f1_skip("stale")) {
        /* (I2) a new project (patterns_init, the sequencer as it was): slot 0's next lane has the generation of the old one
         * (both 1) but another knob; locked, cleared while it holds, the transport stopped: the arp's knob again */
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 6;
        par[0][TP_P3] = 1;
        int k0;
        note(0, 0, 60, 100);
        k0 = lane_alloc(P.lane, 0, 0, TP_CUT);
        P.lane[k0].val[0] = 20;
        start();
        run(2 * L16);
        stop();
        patterns_init(&P);            /* (a New Project: the lanes' generations start again) */
        chord_step(0, 0, 32);
        k0 = lane_alloc(P.lane, 0, 0, TP_P1);
        CHECK(k0 == 0);
        P.lane[k0].val[0] = 8;
        nev = 0;
        start();
        run(2 * L16 - 16);
        CHECK(ons_in(0, W0(1), W0(2)) == 2);          /* 1/32: the lock */
        lane_clear(P.lane, k0);
        run(L16 / 2);
        nev = 0;
        run(3 * L16);
        CHECK(count(E_ON, 0) == 3);                   /* the knob's 1/16 */
        stop();
        nev = 0;
        now = 0;
        seq_key(&S, 0, 60, 1, 100);                   /* and after the stop */
        run(3 * L16 - L16 / 2);
        CHECK(count(E_ON, 0) == 3 && near(on_n(1)->t - on_n(0)->t, L16, 3));
        seq_key(&S, 0, 60, 0, 0);
        run(L16);
    }
    if (!f1_skip("time")) {
        /* (M2) random's TIME %: 127 locked on steps 1 and 5 (a pass of 8) pushes those steps late, not the steps after them
         * (step 1 on the wrap: the first pass's has no step before it to decide) */
        uint32_t base[16], t5;
        f1_setup(F1_RAND);
        par[0][TP_P1] = 127;
        P.pat[0][0].len = 8;
        start();
        run(16 * L16 - 16);
        for (i = 0; i < 16; i++)
            base[i] = on_in(0, W0(i), 0)->t;
        stop();
        f1_setup(F1_RAND);
        par[0][TP_P1] = 127;
        P.pat[0][0].len = 8;
        plock(0, 4, TP_AP1, 127);
        plock(0, 0, TP_AP1, 127);
        start();
        run(16 * L16 - 16);
        for (i = 0; i < 16; i++) {
            t5 = on_in(0, W0(i), 0)->t;
            if (i % 8 == 4 || i % 8 == 0) {
                if (i)                                /* (step 1 of the first pass: no step before it decides) */
                    CHECK(t5 > base[i]);              /* pushed late */
            } else
                CHECK(t5 == base[i]);
        }
        stop();
    }
    if (!f1_skip("slow")) {
        /* (M3) the knob at 1/4, SPEED locked 1/32 on step 2: step 2 plays at 1/32 (the arp's next note was a beat away) */
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 0;                /* 1/4 */
        par[0][TP_P3] = 1;
        for (i = 0; i < 4; i++)
            chord_step(0, i, 4);
        P.pat[0][0].len = 4;
        plock(0, 1, TP_P1, 8);
        start();
        run(4 * L16 - 16);
        CHECK(ons_in(0, W0(0), W0(1)) == 1 && ons_in(0, W0(1), W0(2)) == 2);
        stop();
    }
    printf("ok %s\n", cur);
}

/* sm B5 fix 2. (N1) a SPEED lock's realign on a step a nudge or a groove delays fires no second note at the line the arp
 * just played; (N2) the realign's grid is the sixteenth in progress (step_tick - 1), a 1/8 lock on step 3 under a 1/4
 * knob plays on step 3's line, a 1/4T lock on step 6 on its own line; (N3) both patterns locking SPEED 1/8D: the switch
 * keeps the dotted grid (no note on the bar line); (N4) a lane that moves slot while it holds (a paste) keeps its lock */
static uint32_t f2_min_gap(int trk)                  /* the shortest time between two note-ons of trk */
{
    uint32_t g = 0xFFFFFFFFu, last = 0;
    int i, any = 0;
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_ON && ev[i].trk == trk) {
            if (any && ev[i].t - last < g)
                g = ev[i].t - last;
            last = ev[i].t;
            any = 1;
        }
    return g;
}
static void f2_arp(int knob, int len)   /* (len: each step's chord, quarter steps; past 4 the arp runs on between steps) */
{
    int i;
    reset();
    par[0][TP_PLAYER] = PL_ARP;
    par[0][TP_P1] = (uint8_t)knob;
    par[0][TP_P3] = 1;
    for (i = 0; i < 16; i++)
        chord_step(0, i, len);
}
static void t_player_locks_f2(void)
{
    int i;
    cur = "player-locks-f2";
    if (!f1_skip("n1")) {
        /* (N1) knob 1/16, 1/32 locked on step 2, which a nudge (+1) delays: the note on step 2's line is the arp's own; the
         * lock lands after it and waits for the next 1/32 line (no flam); and again on the release, step 3 */
        f2_arp(6, 6);
        P.pat[0][0].len = 4;
        st(0, 1)->nudge = 1;
        st(0, 2)->nudge = 1;
        plock(0, 1, TP_P1, 8);
        start();
        run(8 * L16 - 16);
        CHECK(f2_min_gap(0) >= L16 / 4u);                 /* (P/2 of the 1/32) */
        CHECK(ons_in(0, W0(1), W0(2)) == 2 && ons_in(0, W0(5), W0(6)) == 2);
        stop();
    }
    if (!f1_skip("n1g")) {
        /* (N1) the same under a groove: accent 99 (+1 tick on the off-beats) */
        f2_arp(6, 6);
        P.pat[0][0].len = 4;
        P.pat[0][0].groove = 99;
        S.groove_type = GR_ACCENT;
        plock(0, 1, TP_P1, 8);
        start();
        run(8 * L16 - 16);
        CHECK(f2_min_gap(0) >= L16 / 4u);
        stop();
    }
    if (!f1_skip("n2")) {
        /* (N2) knob 1/4, 1/8 locked on step 3: one note at step 3's line (2 sixteenths: a 1/8 line), none on step 4 */
        ev_t *e;
        f2_arp(0, 4);
        P.pat[0][0].len = 4;
        plock(0, 2, TP_P1, 3);
        start();
        run(4 * L16 - 16);
        CHECK(ons_in(0, W0(2), W0(3)) == 1);
        e = on_in(0, W0(2), 0);
        CHECK(e && near(e->t, 2 * L16, 4));
        CHECK(ons_in(0, W0(3), W0(4)) == 0);              /* (the knob's 1/4 again: its next line is step 5) */
        stop();
    }
    if (!f1_skip("n2t")) {
        /* (N2) knob 1/4, 1/4T (8/3 sixteenths) locked on step 6: a note on the 1/4T line inside it, 5 1/3 sixteenths */
        ev_t *e;
        f2_arp(0, 4);
        plock(0, 5, TP_P1, 2);
        start();
        run(8 * L16 - 16);
        CHECK(ons_in(0, W0(5), W0(6)) == 1);
        e = on_in(0, W0(5), 0);
        CHECK(e && near(e->t, 5 * L16 + L16 / 3u, 6));
        stop();
    }
    if (!f1_skip("n2c")) {
        /* (N2) the dotted grid across the 4-bar wrap: knob 1/4, 1/8D locked on step 4 of a 16-step pattern, five passes;
         * its line (every 3 sixteenths from the start) falls on that step in passes 1 and 4 only (sixteenths 3 and 51; 19,
         * 35 and 67 are off it): a note there then, none in the others (a 64-sixteenth cycle put one on 67) */
        f2_arp(0, 4);
        plock(0, 3, TP_P1, 1);
        start();
        run(80 * L16 - 16);
        for (i = 0; i < 5; i++)
            CHECK(ons_in(0, W0(16 * i + 3), W0(16 * i + 4)) == (i == 0 || i == 3));
        stop();
    }
    if (!f1_skip("n2k")) {
        /* (N2) a key starts an arp at 1/8 a quarter into step 2: its first note on the next 1/8 line, step 3 (arp_align;
         * one sixteenth ahead, it landed on step 4, an off-beat) */
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 3;
        par[0][TP_P3] = 1;
        start();
        run(L16 + L16 / 4);
        nev = 0;
        seq_key(&S, 0, 60, 1, 100);
        run(3 * L16);
        CHECK(on_n(0) && near(on_n(0)->t, 2 * L16, 4));
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    if (!f1_skip("n3")) {
        /* (N3) both patterns lock SPEED 1/8D (3 sixteenths) on every step; pattern 2 cued: the dotted grid goes on from the
         * start, 15 -> 18 -> 21, no note on the bar line (16) */
        int k1, k2;
        f2_arp(6, 4);
        for (i = 0; i < 16; i++)
            P.pat[0][1].st[i] = P.pat[0][0].st[i];
        k1 = lane_alloc(P.lane, 0, 0, TP_P1);
        k2 = lane_alloc(P.lane, 0, 1, TP_P1);
        for (i = 0; i < 16; i++)
            P.lane[k1].val[i] = P.lane[k2].val[i] = 1;
        start();
        run(2 * L16);
        S.pcue[0] = 1;
        run(14 * L16 - 16);
        nev = 0;
        run(8 * L16);
        CHECK(S.ppat[0] == 1);
        CHECK(ons_in(0, 16 * L16 - 16, 17 * L16) == 0);
        CHECK(ons_in(0, 18 * L16 - 16, 18 * L16 + 16) == 1 && ons_in(0, 21 * L16 - 16, 21 * L16 + 16) == 1);
        stop();
    }
    if (!f1_skip("n4")) {
        /* (N4) SPEED 1/32 locked on every step; a paste onto the playing pattern while it holds (its lane cleared and taken
         * again, now in a lower slot): the lock holds, two notes a step */
        int kd, k1, k2;
        f2_arp(6, 4);
        P.pat[0][0].len = 4;
        kd = lane_alloc(P.lane, 1, 0, TP_CUT);            /* (slot 0: another track's, freed before the paste) */
        k1 = lane_alloc(P.lane, 0, 0, TP_P1);
        for (i = 0; i < 16; i++)
            P.lane[k1].val[i] = 8;
        start();
        run(3 * L16 - 16);
        CHECK(ons_in(0, W0(1), W0(2)) == 2);
        lane_clear(P.lane, kd);
        lane_clear(P.lane, k1);                            /* (the paste: pat_copy clears, then allocates) */
        k2 = lane_alloc(P.lane, 0, 0, TP_P1);
        CHECK(k2 < k1);
        for (i = 0; i < 16; i++)
            P.lane[k2].val[i] = 8;
        nev = 0;
        run(L16 * 4);
        CHECK(count(E_ON, 0) >= 7);                       /* (two a step: the knob's 1/16 would be 4) */
        stop();
    }
    printf("ok %s\n", cur);
}

/* sm B5 fix 3: the arp's schedule (seq.c arp_sched), one rule for a SPEED change and a key's start. Named cases for the
 * re-review's R1-R4, then a seeded property test over thousands of runs: every arp note on a line of the speed in force
 * (the first after a schedule within its eighth's "now" window), no two notes closer than half the shorter period, the
 * knob's grid again after a lock lets go */
static const double F3_SIX[NARPSPD] = {4.0, 3.0, 8.0 / 3.0, 2.0, 1.5, 4.0 / 3.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25};
static double f3_dev(double pos, double per)          /* pos's distance past its line of period per (sixteenths), -per/2..per/2 */
{
    double k = pos / per, d = (k - (double)(long)(k + (k < 0 ? -0.5 : 0.5))) * per;
    return d;
}
static void t_player_locks_f3(void)
{
    int i;
    cur = "player-locks-f3";
    if (!f1_skip("r1")) {
        /* (R1) REC with a 1-bar count-in, an arp at 1/16; a key held in the count-in's last third of a step: the arp's notes
         * on the take's grid, its first on the downbeat */
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 6;
        par[0][TP_P3] = 1;
        S.rec = 1;
        S.count_in = 1;
        start();
        run_to(16 * L16 - L16 * 3 / 10);
        nev = 0;
        seq_key(&S, 0, 60, 1, 100);
        run(4 * L16);
        CHECK(count(E_ON, 0) >= 4);
        for (i = 0; i < 4; i++)
            CHECK(near(on_n(i)->t, (uint32_t)(16 + i) * L16 + (uint32_t)i / 2u, 12));
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    if (!f1_skip("r2")) {
        /* (R2) knob 1/4, 1/8 locked on steps 2 and 3 of 4 (held keys): the lock's 1/8 line inside it (sixteenth 2), then
         * the quarter's grid again from step 4 (its line 4), never the "and": sixteenths 0, 2, 4, 6, 8 ... */
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 0;
        par[0][TP_P3] = 1;
        P.pat[0][0].len = 4;
        for (i = 0; i < 4; i++)
            plock(0, i, TP_P1, i == 1 || i == 2 ? 3 : 0);
        start();
        seq_key(&S, 0, 60, 1, 100);
        run(16 * L16 - 16);
        CHECK(count(E_ON, 0) == 8);
        for (i = 0; i < 8; i++)
            CHECK(near(on_n(i)->t, (uint32_t)(2 * i) * L16 + (uint32_t)i, 12));
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    if (!f1_skip("r3")) {
        /* (R3) the external clock, 24 ppqn at 100 BPM with +-40 samples of jitter: 1/32 locked on step 2 of 4 under a
         * 1/16 knob: no double note (no gap under the gap floor, a twelfth of a sixteenth: sm B5 fix 4) */
        uint32_t tick = 1102, lcg = 12345;
        reset();
        S.clock = SEQ_CLK_RECEIVE;
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 6;
        par[0][TP_P3] = 1;
        P.pat[0][0].len = 4;
        for (i = 0; i < 4; i++)
            plock(0, i, TP_P1, i == 1 ? 8 : 6);
        seq_ext_clock(&S);
        start();
        seq_key(&S, 0, 60, 1, 100);
        for (i = 0; i < 6 * 24; i++) {
            lcg = lcg * 1103515245u + 12345u;
            run(tick - 40u + (lcg >> 16) % 81u);
            seq_ext_clock(&S);
            seq_advance(&S, 0, &sink);
        }
        CHECK(count(E_ON, 0) > 20);
        CHECK(f2_min_gap(0) >= 6u * 1102u / 12u - 64u);
        seq_key(&S, 0, 60, 0, 0);
        stop();
        /* ... and a tempo change between a note and the lock (internal clock) */
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 6;
        par[0][TP_P3] = 1;
        P.pat[0][0].len = 4;
        for (i = 0; i < 4; i++)
            plock(0, i, TP_P1, i == 1 ? 8 : 6);
        start();
        seq_key(&S, 0, 60, 1, 100);
        run(L16 / 2);
        S.bpm = 123.0f;
        run(8 * L16);
        CHECK(f2_min_gap(0) >= L16 / 12u - 64u);
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    if (!f1_skip("r4")) {
        /* (R4) REC waiting for its first key, an arp at 1/16: the key starts it on step 1's line at once, the next note a
         * sixteenth later */
        uint32_t t0;
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 6;
        par[0][TP_P3] = 1;
        seq_rec(&S, 2);
        start();
        run(3 * L16);
        t0 = now;
        nev = 0;
        seq_key(&S, 0, 60, 1, 100);
        run(2 * L16 - L16 / 2);
        CHECK(count(E_ON, 0) >= 2 && near(on_n(0)->t, t0, 4) && near(on_n(1)->t, t0 + L16, 6));
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    if (!f1_skip("r6")) {
        /* (invariant 6, as fix 4 rules it, Q1) arp_since runs on through a stop and a start: a key at a new run's start
         * plays on step 1's line at once, unless the run before's last note is a near double of it (under the gap floor, a
         * twelfth of a sixteenth: then the next line) */
        for (i = 0; i < 2; i++) {
            reset();
            par[0][TP_PLAYER] = PL_ARP;
            par[0][TP_P1] = 6;
            par[0][TP_P3] = 1;
            start();
            seq_key(&S, 0, 60, 1, 100);
            run(L16 + L16 / 32);
            seq_key(&S, 0, 60, 0, 0);
            stop();
            run(i ? L16 / 4 : 16);                    /* (the last note L16 / 32 + 16 or L16 / 4 + L16 / 32 ago) */
            nev = 0;
            start();
            seq_key(&S, 0, 60, 1, 100);
            run(L16 + L16 / 2);
            CHECK(count(E_ON, 0) == (i ? 2 : 1) && near(on_n(0)->t, i ? 0 : L16, 4));
            seq_key(&S, 0, 60, 0, 0);
            stop();
        }
    }
    if (!f1_skip("r7")) {
        /* (invariant 2, "played since") knob 1/64, held keys; 1/4 locked on step 5, nudged 10/24 late: the lock lands 0.42
         * of a sixteenth past the quarter's line, inside its "now" window, but the arp played at 4.25 since that line: no
         * note until the next quarter line, 8 */
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 10;
        par[0][TP_P3] = 1;
        plock(0, 4, TP_P1, 0);
        st(0, 4)->nudge = 10;
        start();
        seq_key(&S, 0, 60, 1, 100);
        run(9 * L16);
        CHECK(ons_in(0, 4 * L16 + L16 * 3 / 10, 8 * L16 - 16) == 0);
        CHECK(ons_in(0, 8 * L16 - 16, 8 * L16 + 16) == 1);
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    /* (the property test: t_player_locks_f4, over several seeds, since sm B5 fix 4) */
    printf("ok %s\n", cur);
}

/* sm B5 fix 4: arp_sched on every change of the grid under a running arp (a SPEED lock or the knob, a tempo, PLAY, the
 * count-in's end), the gap floor (a twelfth of a sixteenth at most: a near double only), arp_since a pure counter.
 * Named cases for the re-review's Q1-Q5 and Q10, then the property test over several seeds (Q7, Q8): every arp note on
 * a line of the speed in force (the sequencer's own sixteenth ticks, E_TICK: run() logs them, the count-in's too); the first after a schedule exactly where the invariant puts it ("now", the next line, or
 * the line after when the next would be a near double); no gap under the floor; no free-run gap over a period */
enum { E_MARK = 90, E_KNOB, E_KEYON };                  /* (the property test's own marks in the log) */
static uint32_t f4_six(float bpm) { return (uint32_t)((float)SEQ_FS * 60.0f / bpm / 4.0f); }   /* a sixteenth, samples */
static double f4_floorl(double x) { long k = (long)x; return (double)(x < (double)k ? k - 1 : k); }
static void t_player_locks_f4(void);
static double f4_pos_in(const uint32_t *at, int n, uint32_t t);
static double f4_pos_back(const uint32_t *cin, int nc, const uint32_t *at, uint32_t t);
static void f4_named(void)
{
    int i;
    if (!f1_skip("q1")) {
        /* (Q1) keys held while stopped run the arp at 1/16; step 1 locks SPEED 1/16 too (a lock's change at PLAY); PLAY:
         * one note on the downbeat (or the next line), never a second one a moment after the last */
        for (int lead = 0; lead < 8; lead++) {
            reset();
            par[0][TP_PLAYER] = PL_ARP;
            par[0][TP_P1] = 6;
            par[0][TP_P3] = 1;
            plock(0, 0, TP_P1, 8);
            uint32_t t0;
            int n0;
            seq_key(&S, 0, 60, 1, 100);
            run(L16 * 3 + (uint32_t)lead * (L16 / 8u));   /* (stopped: the arp free, its last note 0..7/8 of a sixteenth ago) */
            n0 = count(E_ON, 0);
            t0 = now;
            seq_start(&S, 1);
            seq_advance(&S, 0, &sink);
            run(2 * L16 - 16);
            CHECK(f2_min_gap(0) >= L16 / 12u - 16u);    /* (the free notes before PLAY counted: no flam on the downbeat) */
            CHECK(count(E_ON, 0) >= n0 + 3);
            for (i = n0; i < count(E_ON, 0); i++)        /* (1/32 from PLAY: every note on a half-sixteenth line of the run) */
                CHECK(near((on_n(i)->t - t0) % (L16 / 2u), 0, 8) || near((on_n(i)->t - t0) % (L16 / 2u), L16 / 2u, 8));
            seq_key(&S, 0, 60, 0, 0);
            stop();
        }
    }
    if (!f1_skip("q2")) {
        /* (Q2) a faster lock on its own step where the grids do not line up: 1/16 on step 4 of a 1/8T arp, and 1/8 on step
         * 7 under 1/4T: a note on that step's own line (the floor refuses only near doubles) */
        static const struct { int knob, lock, step; } C[2] = {{5, 6, 3}, {2, 3, 6}};
        for (int c = 0; c < 2; c++) {
            reset();
            par[0][TP_PLAYER] = PL_ARP;
            par[0][TP_P1] = (uint8_t)C[c].knob;
            par[0][TP_P3] = 1;
            plock(0, C[c].step, TP_P1, C[c].lock);
            plock(0, C[c].step + 1, TP_P1, C[c].knob);
            start();
            seq_key(&S, 0, 60, 1, 100);
            run(8 * L16);
            CHECK(ons_in(0, (uint32_t)C[c].step * L16 - 8u, (uint32_t)C[c].step * L16 + 8u) == 1);
            seq_key(&S, 0, 60, 0, 0);
            stop();
        }
    }
    if (!f1_skip("q3")) {
        /* (Q3) a tempo edit, 120 -> 90 BPM, under a running 1/4 arp: from the edit's next sixteenth on, its notes on the
         * new grid's quarter lines (every 4 sixteenths of 90 BPM from the edit's sixteenth's end) */
        uint32_t t0, s90 = f4_six(90.0f);
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 0;
        par[0][TP_P3] = 1;
        start();
        seq_key(&S, 0, 60, 1, 100);
        run(5 * L16 + L16 / 3);                          /* (the edit a third into sixteenth 6) */
        S.bpm = 90.0f;
        t0 = 6 * L16;                                    /* (sixteenth 6 ends at the old tempo; 7.. are 90 BPM's) */
        nev = 0;
        run(t0 + 12u * s90 - now);
        CHECK(count(E_ON, 0) == 3);                      /* (8, 12 and 16: lines 2 and 6 and 10 sixteenths on) */
        CHECK(near(on_n(0)->t, t0 + 2u * s90, 24) && near(on_n(1)->t, t0 + 6u * s90, 24) &&
              near(on_n(2)->t, t0 + 10u * s90, 24));
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    if (!f1_skip("q3m")) {
        /* (Q3) a tempo that moves and comes back inside a sixteenth (120 -> 160 -> 120 in sixteenth 14) under a 1/8T arp: a
         * note fired meanwhile took the passing tempo's period; the tick after reschedules it (six_moved), so from 14 on
         * every note on a 1/8T line (4/3 of a sixteenth) of the song */
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 5;
        par[0][TP_P3] = 1;
        start();
        seq_key(&S, 0, 60, 1, 100);
        run(13 * L16 + L16 / 5);
        S.bpm = 160.0f;
        run(L16 / 2);
        S.bpm = 120.0f;
        run_to(14 * L16 - 16);
        nev = 0;
        run(4 * L16);
        CHECK(count(E_ON, 0) == 3);
        for (i = 0; i < 3; i++) {
            uint32_t t = on_n(i)->t, k = (t * 3u + 2u * L16) / (4u * L16);   /* (the nearest 1/8T line's index) */
            CHECK(near(t, k * 4u * L16 / 3u, 24));
        }
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    if (!f1_skip("q3e")) {
        /* (Q3) an external clock at 83 BPM while its tempo is being learned (the estimate starts at 120): a 1/4 arp's
         * notes on the clock's quarter lines from its second note on */
        uint32_t tick = 1323, k;   /* (24 ppqn at 83 BPM) */
        reset();
        S.clock = SEQ_CLK_RECEIVE;
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 0;
        par[0][TP_P3] = 1;
        seq_ext_clock(&S);
        start();
        seq_key(&S, 0, 60, 1, 100);
        for (k = 0; k < 6 * 16; k++) {
            run(tick);
            seq_ext_clock(&S);
            seq_advance(&S, 0, &sink);
        }
        CHECK(count(E_ON, 0) >= 4);
        for (i = 1; i < count(E_ON, 0); i++)        /* (each on a line: 24 ticks a quarter) */
            CHECK(near(on_n(i)->t % (24u * tick), 0, 64) || near(on_n(i)->t % (24u * tick), 24u * tick, 64));
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    if (!f1_skip("q4")) {
        /* (Q4) keys held while stopped (the arp free at 1/4, off any grid); PLAY: its notes on the run's quarter lines */
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 0;
        par[0][TP_P3] = 1;
        seq_key(&S, 0, 60, 1, 100);
        run(L16 * 7 / 3);                 /* (PLAY over half a period after the free note: a free note within P/2 before
                                           * the downbeat is the downbeat's, sm B5 fix 5, S2) */
        nev = 0;
        now = 0;
        seq_start(&S, 1);
        seq_advance(&S, 0, &sink);
        run(9 * L16);
        CHECK(count(E_ON, 0) == 3 && near(on_n(0)->t, 0, 8) && near(on_n(1)->t, 4 * L16, 8) && near(on_n(2)->t, 8 * L16, 8));
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    if (!f1_skip("q5")) {
        /* (Q5) 120 -> 144 BPM a quarter into sixteenth 4, then a 1/32 lock applied in the rest of that sixteenth, which
         * began at 120 (its step nudged 10/24): the note on that sixteenth's own half line, at 120's length, and its
         * successors on 144's grid */
        uint32_t s144 = f4_six(144.0f);
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 6;
        par[0][TP_P3] = 1;
        plock(0, 3, TP_P1, 8);
        st(0, 3)->nudge = 10;                            /* (the lock 10/24 into sixteenth 4) */
        start();
        seq_key(&S, 0, 60, 1, 100);
        run(3 * L16 + L16 / 4);
        S.bpm = 144.0f;                                  /* (sixteenth 4 runs on at 120's length) */
        nev = 0;
        run(L16 + 2 * s144);
        CHECK(ons_in(0, 3 * L16 + L16 / 2 - 24, 3 * L16 + L16 / 2 + 24) == 1);   /* (its half line, 120's) */
        CHECK(ons_in(0, 4 * L16 - 24, 4 * L16 + 24) == 1 && ons_in(0, 4 * L16 + s144 / 2 - 24, 4 * L16 + s144 / 2 + 24) == 1);
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    if (!f1_skip("q6p")) {
        /* (clause 6, as fix 4 rules it) a player change resets "played since": an arp, its note on step 2's line; the player
         * to strum and back at once, a key again: its first note at once (the note a moment before was another player's) */
        uint32_t t1;
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 6;
        par[0][TP_P3] = 1;
        start();
        seq_key(&S, 0, 60, 1, 100);
        run(L16 + L16 / 32);
        par[0][TP_PLAYER] = PL_STRUM;
        run(16);
        seq_key(&S, 0, 60, 0, 0);
        par[0][TP_PLAYER] = PL_ARP;
        run(16);
        t1 = now;
        nev = 0;
        seq_key(&S, 0, 60, 1, 100);
        run(L16 / 2);
        CHECK(count(E_ON, 0) >= 1 && near(on_n(0)->t, t1, 4));
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    if (!f1_skip("q10")) {
        /* (Q10) the SPEED knob turned 1/4 -> 1/8 under a running arp, a sixteenth after a quarter line: the next note on
         * the 1/8 line (sixteenth 2), not a quarter after the last */
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 0;
        par[0][TP_P3] = 1;
        start();
        seq_key(&S, 0, 60, 1, 100);
        run(L16 + L16 / 4);
        nev = 0;
        par[0][TP_P1] = 3;
        run(3 * L16);
        CHECK(count(E_ON, 0) >= 1 && near(on_n(0)->t, 2 * L16, 8));
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
}

/* ---- the property test (Q7, Q8): one seed's cases; returns the failures (0) and adds its notes */
static int f4_bad_case = -1;
static double f4_ext_max;   /* (the largest external-clock deviation seen, sixteenths) */
static uint32_t f4_edit_at[4];   /* (a case's tempo edits: when) */
static int f4_prop(uint32_t seed, int ncase, int *notes, int *firsts, double *ext_dev)
{
    uint32_t lcg = seed;
#define F4R(n) ((lcg = lcg * 1103515245u + 12345u), (int)((lcg >> 16) % (uint32_t)(n)))
    static uint32_t six_at[400], cin_at[64];
    int ncin = 0;
    int i, c;
    for (c = 0; c < ncase; c++) {
        /* modes: 0-3 plain, 4 tempo edits, 5 external clock, 6 count-in, 7 REC waits, 8 keys before PLAY, 9 stop and start,
         * 10 a new project inside, 11 knob turns */
        int knob = F4R(NARPSPD), mode = F4R(12), ext, cin, wait, pre;
        if (getenv("SEQ_F4_MODE"))        /* (a diagnosis: every case in one mode; the draws as they were) */
            mode = atoi(getenv("SEQ_F4_MODE"));
        ext = mode == 5, cin = mode == 6, wait = mode == 7, pre = mode == 8;
        int stst = mode == 9, newp = mode == 10, knobm = mode == 11, bpmm = mode == 4;
        int grv = F4R(3) == 0, sw = mode < 4 && F4R(3) == 0;
        uint32_t tick = 1102u + (uint32_t)F4R(200), six = ext ? 6u * tick : L16;
        uint32_t l2 = (seed * 2654435761u) ^ ((uint32_t)c * 40503u + 977u);   /* (sm B5 fix 5, S4: the external clock's
                                                  * sub-modes, 0 steady, 1 a tempo step mid-case, 2 a stale estimate; a
                                                  * second generator, so the other cases' draws stay as they were) */
        int sub = ext ? (int)((l2 >> 16) % 3u) : 0;
        double stepd = 0.1 + 0.3 * (double)((l2 >> 4) & 255u) / 255.0;    /* (10-40%) */
        int stepup = (l2 >> 13) & 1;
        uint32_t tk = tick, tother = stepup ? (uint32_t)((double)tick / (1.0 + stepd)) : (uint32_t)((double)tick / (1.0 - stepd));
        uint32_t keyat = (uint32_t)F4R(8 * 64) * (six / 64u), startat = 0, end;
        reset();
        f4_ticks = 1;
        f4_last_st = 0;
        f4_last_cin = 0;
        for (i = 0; i < 4; i++)
            f4_edit_at[i] = 0xFFFFFFFFu;
        if (cin)
            keyat = 16u * L16 - (uint32_t)F4R(64) * (L16 / 16u);
        if (wait)
            keyat = (uint32_t)F4R(4 * 64) * (L16 / 64u) + 1u;
        if (pre) {
            startat = keyat + 1u + (uint32_t)F4R(4 * 64) * (L16 / 64u);   /* (keys first, PLAY later) */
        }
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = (uint8_t)knob;
        par[0][TP_P3] = 1;
        if (grv) {
            S.groove_type = (uint8_t)F4R(NGROOVE);
            P.pat[0][0].groove = (int8_t)(F4R(199) - 99);
            P.pat[0][1].groove = P.pat[0][0].groove;
        }
        for (int pt = 0; pt < 2; pt++) {
            int k = lane_alloc(P.lane, 0, pt, TP_P1);
            for (i = 0; i < 16; i++) {
                step_t *q = &P.pat[0][pt].st[i];
                if (F4R(3) == 0 && (cin || wait || pre || (uint32_t)i * six > keyat + six)) {   /* (none before the key: a
                                                  * step would start the arp on itself, no schedule's: Q9) */
                    q->note[0] = (uint8_t)(48 + F4R(24));
                    q->vel = 100;
                    q->len = (uint8_t)(1 + F4R(8));
                }
                if (F4R(3) == 0)
                    q->nudge = (int8_t)(F4R(25) - 12);
                P.lane[k].val[i] = F4R(3) == 0 ? (uint8_t)F4R(NARPSPD) : LOCK_NONE;
            }
        }
        if (ext)
            S.clock = SEQ_CLK_RECEIVE;
        if (cin) {
            S.rec = 1;
            S.count_in = 1;
        }
        if (wait)
            seq_rec(&S, 2);
        if (ext && sub == 2) {            /* (a stale estimate: two beats of another tempo while stopped, then over a
                                           * second of nothing, then this case's) */
            for (i = 0; i < 48; i++) {
                run(tother);
                seq_ext_clock(&S);
                seq_advance(&S, 0, &sink);
            }
            run(SEQ_FS + SEQ_FS / 4u);
        }
        if (ext)
            seq_ext_clock(&S);
        if (!pre) {                       /* (the mark before the start's first sixteenth: its step 1 is the run's) */
            now = 0;
            seq_start(&S, 1);
            log_ev(E_MARK, -1, 1, 0, 0, 0);
            f4_last_st = 0;   /* (a start: its first tick logged, whatever the run before reached) */
            f4_last_cin = 0;
            f4_adv0();
        }
        end = (pre ? startat : 0) + keyat + 32u * six;
        {
            uint32_t next_tick = tick, ev_at[4];
            int keyed = 0, started = !pre, done[4] = {0, 0, 0, 0};
            for (i = 0; i < 4; i++) {         /* (the case's own edits: a tempo, a stop and start, a new project, a knob) */
                ev_at[i] = keyat + six * (uint32_t)(4 + 4 * i + F4R(4));
                ev_at[i] += (uint32_t)F4R(64) * (six / 64u);
            }
            while (now < end) {
                uint32_t to = end;
                if (!keyed && keyat < to)
                    to = keyat;
                if (!started && startat < to)
                    to = startat;
                if (ext && started && next_tick < to)
                    to = next_tick;
                for (i = 0; i < 4; i++)
                    if (!done[i] && (bpmm || stst || newp || knobm || (sw && i == 0)) && ev_at[i] < to)
                        to = ev_at[i];
                run_to(to);
                if (!keyed && now >= keyat) {
                    log_ev(E_KEYON, 0, 0, 0, 0, 0);
                    seq_key(&S, 0, 60, 1, 100);
                    seq_key(&S, 0, 64, 1, 100);
                    f4_adv0();
                    keyed = 1;
                }
                if (!started && now >= startat) {
                    seq_start(&S, 1);
                    log_ev(E_MARK, -1, 1, 0, 0, 0);
            f4_last_st = 0;   /* (a start: its first tick logged, whatever the run before reached) */
            f4_last_cin = 0;
                    f4_adv0();
                    started = 1;
                }
                if (ext && started && now >= next_tick) {
                    seq_ext_clock(&S);
                    f4_adv0();
                    if (sub == 1 && tk == tick && now >= keyat + 8u * six)
                        tk = tother;                 /* (the tempo steps: a drop or a rise of 10-40%) */
                    next_tick += tk - 40u + (uint32_t)F4R(81);
                }
                for (i = 0; i < 4; i++)
                    if (!done[i] && now >= ev_at[i] && (bpmm || stst || newp || knobm || (sw && i == 0))) {
                        done[i] = 1;
                        if (sw && i == 0)
                            S.pcue[0] = 1;
                        if (bpmm) {
                            S.bpm = 80.0f + (float)F4R(80);
                            f4_edit_at[i] = now;
                        }
                        if (knobm) {
                            par[0][TP_P1] = (uint8_t)F4R(NARPSPD);
                            log_ev(E_KNOB, 0, par[0][TP_P1], 0, 0, 0);
                        }
                        if ((stst || newp) && i < 2) {
                            seq_stop(&S);
                            f4_adv0();
                            log_ev(E_MARK, -1, 0, 0, 0, 0);
                            run((uint32_t)F4R(64) * (L16 / 64u) + 1u);
                            if (newp)
                                patterns_init(&P);   /* (a New Project: its lanes gone, the generations again) */
                            seq_start(&S, 1);
                            log_ev(E_MARK, -1, 1, 0, 0, 0);
            f4_last_st = 0;   /* (a start: its first tick logged, whatever the run before reached) */
            f4_last_cin = 0;
                            f4_adv0();
                            log_ev(E_KEYON, 0, 0, 0, 0, 0);
                            seq_key(&S, 0, 60, 1, 100);   /* (the stop let the keys go: again) */
                            seq_key(&S, 0, 64, 1, 100);
                            f4_adv0();
                        }
                    }
            }
        }
        /* the checks, segment by segment (a start mark each): the song's sixteenths from track 7's steps */
        {
            int ns = 0, k, run_on = 0, first = 1, sp = knob, lockv = -1, kn = knob, bad = 0, seg_has_last = 0;
            double last_pos = 0.0, prun = 99.0, len6 = (double)six;
            int psame = 0, pplay = 0, last_sp = -1, chg = 0;   /* (chg: a speed change or a key's start since the last
                                                  * note, whose floor is fix 4's) */   /* (psame: the schedule's P0 is the speed in force, PLAY or a lock to it: the
                                            * same-speed floor if the last note was at it, last_sp; sm B5 fix 5) */
            int learn;
            uint32_t sched_t = 0, last_t = 0;
            int any = 0;
            for (i = 0; i < nev; i++) {
                ev_t *e = &ev[i];
                if (e->kind == E_MARK) {
                    run_on = e->a;
                    if (run_on) {             /* (a run's reference grid: its steps, from this mark to the next) */
                        ns = 0;
                        ncin = 0;
                        for (k = i + 1; k < nev && ev[k].kind != E_MARK && ns < 400; k++)
                            if (ev[k].kind == E_TICK && ev[k].b == 1) {
                                if (!ns && ncin < 64)    /* (the count-in's ticks, before the take's first) */
                                    cin_at[ncin++] = ev[k].t;
                            } else if (ev[k].kind == E_TICK)
                                six_at[ns++] = ev[k].t;
                        first = 1;
                        sched_t = e->t;
                        seg_has_last = 0;
                        prun = F3_SIX[sp];    /* (PLAY: P0 the speed itself) */
                        psame = 1;
                        pplay = 1;            /* (PLAY: the window capped at half a sixteenth, sm B5 fix 6) */
                    }
                    continue;
                }
#define F4POS(tt) (ns >= 2 ? ((tt) < six_at[0] ? f4_pos_back(cin_at, ncin, six_at, (tt)) : f4_pos_in(six_at, ns, (tt))) : 0.0)
                if (e->kind == E_LOCK && e->trk == 0 && e->a == TP_P1) {
                    int osp = sp;
                    lockv = e->b == LOCK_NONE ? -1 : e->b > NARPSPD - 1 ? NARPSPD - 1 : e->b;
                    sp = lockv >= 0 ? lockv : kn;
                    if (run_on) {
                        first = 1;
                        sched_t = e->t;
                    }
                    prun = F3_SIX[run_on ? osp : sp];   /* (the schedule's P0: the speed before; stopped, none) */
                    psame = run_on && osp == sp;
                    pplay = 0;
                    chg |= osp != sp;
                    continue;
                }
                if (e->kind == E_KNOB) {
                    int was = kn;
                    kn = e->a;
                    if (lockv < 0 && kn != was) {
                        sp = kn;
                        first = 1;
                        sched_t = e->t;
                        prun = F3_SIX[was];   /* (P0: the knob before) */
                        psame = 0;
                        pplay = 0;
                        chg = 1;
                    }
                    continue;
                }
                if (e->kind == E_KEYON) {
                    first = 1;
                    sched_t = e->t;
                    prun = F3_SIX[sp];        /* (a key's start: P0 the speed itself) */
                    psame = 0;                /* (a key's start: fix 4's floor) */
                    pplay = 0;
                    chg = 1;
                    continue;
                }
                if (e->kind != E_ON || e->trk != 0 || (e->tag & 0xF00u) != 0x200u)
                    continue;
                if (!run_on || ns < 3 || e->t >= six_at[ns - 1]) {   /* (stopped: free; past the run's reference: not checked) */
                    last_t = e->t;
                    any = 1;
                    seg_has_last = 0;
                    prun = F3_SIX[sp];        /* (its period: the next schedule's gap floor counts it) */
                    last_sp = sp;
                    chg = 0;
                    continue;
                }
                {
                    double pos = F4POS(e->t), per = F3_SIX[sp], d = f3_dev(pos, per), tol, fl, pmin;
                    k = 0;
                    while (k + 1 < ns && six_at[k + 1] <= e->t)
                        k++;
                    len6 = k + 1 < ns ? (double)(six_at[k + 1] - six_at[k]) : len6;
                    tol = (ext ? *ext_dev : 0.0) + 24.0 / len6;
                    pmin = F3_SIX[sp] < prun ? F3_SIX[sp] : prun;
                    fl = pmin / 4.0 < 1.0 / 12.0 ? pmin / 4.0 : 1.0 / 12.0;   /* (the gap floor, sixteenths) */
                    if (any && ((double)e->t - (double)last_t) / len6 < fl - tol)
                        bad = 1;                                             /* (b) */
                    learn = ext && (e->t < six_at[1] || (first && sched_t < six_at[1]));   /* (an external clock
                                                  * before its second sixteenth's tick: no interval of it measured yet,
                                                  * no reference line either) */
                    if (!learn && seg_has_last && last_sp == sp && !chg && pos - last_pos < per / 2.0 - tol)
                        bad = 5;                                             /* no line twice (sm B5 fix 5, S4: on the
                                                  * clock's own ticks, two notes of one speed with no change of speed or
                                                  * key's start between them closer than half its period: two lines of
                                                  * it are a period apart, so both were one line's; a lagging estimate
                                                  * moves the notes off their lines, never that close) */
                    if (learn || sub)
                        ;                     /* (a stepped or stale external estimate: its lines lag by design while
                                               * it settles; the floor (b) and no line twice only) */
                    else if (first) {
                        /* the invariant's place for it: now (within the window past a line, the arp not played since,
                         * the gap floor kept), else the next line, else the line after */
                        double s = F4POS(sched_t), L0 = f4_floorl((s + 24.0 / len6) / per) * per, r = s - L0, want;   /* (a hair under a line is
                                                  * on it: 24 samples, the clocks' carry; not the external clock's
                                                  * tolerance, which is a period of 1/64's at most) */
                        int played = seg_has_last && last_pos >= L0 - tol;
                        double gap_now = any ? ((double)sched_t - (double)last_t) / len6 : 99.0;
                        double alt = 0.0;     /* (on a boundary of the rule, within the tolerance: either outcome) */
                        int has_alt = 0;
                        int same = psame && last_sp == sp && any;   /* (the same-speed floor: a note within half a
                                                  * period before a line is that line's; sm B5 fix 5, S1 S2) */
                        if (same)
                            fl = pplay && per / 2.0 > 0.5 ? 0.5 : per / 2.0;
                        if (r < per / 8.0 && !played && gap_now >= fl - tol)
                            want = r < 0.0 ? L0 : s;   /* (a hair under the line: the line itself) */
                        else {
                            want = L0 + per;
                            if (any && gap_now + (want - s) < fl - tol)
                                want += per;
                            else if (any && gap_now + (want - s) < fl + 2.0 * tol) {
                                alt = want + per;     /* (the line itself a near double, within the tolerance: or the
                                                       * one after) */
                                has_alt = 1;
                            }
                        }
                        if (!has_alt && ((r > per / 8.0 - tol && r < per / 8.0 + tol) || (gap_now > fl - 2.0 * tol && gap_now < fl + tol) ||
                            (seg_has_last && last_pos > L0 - 2.0 * tol && last_pos < L0 + tol)))
                        {
                            alt = want == s ? L0 + per : s;
                            has_alt = 1;
                        }
                        if ((pos < want - tol || pos > want + tol) && (!has_alt || pos < alt - tol || pos > alt + tol)) {
                            bad = 2;                                         /* (a) and the completeness check */
                            if (f4_bad_case < 0)
                                printf("    (scheduled at %.3f, the line before %.3f, want %.3f or %.3f, tol %.3f; gap %.4f floor %.4f"
                                       " played %d)\n", s, L0, want, alt, tol, gap_now, fl, played);
                        }
                        (*firsts)++;
                    } else if (!learn) {
                        if (ext && (d < 0 ? -d : d) > f4_ext_max)
                            f4_ext_max = d < 0 ? -d : d;                     /* (measured: the report's tolerance) */
                        if (d < -tol || d > tol)
                            bad = 3;                                         /* (a): free run on its lines */
                        if (any && seg_has_last && !(ext && last_t < six_at[1]) && pos - last_pos > per + tol)
                            bad = 4;                                         /* no free-run gap over a period (the one
                                                  * before not in the external clock's learning) */
                    }
                    if (bad && f4_bad_case < 0) {
                        printf("  prop seed %u case %d (mode %d sub %d knob %d sp %d grv %d sw %d): bad %d, note at %u pos %.3f"
                               " dev %.3f first %d sched %u; the one before at %u\n", seed, c, mode, sub, knob, sp, grv, sw, bad,
                               e->t, pos, d, first, sched_t, last_t);
                        f4_bad_case = c;
                    }
                    first = 0;
                    any = 1;
                    seg_has_last = 1;
                    last_t = e->t;
                    last_pos = pos;
                    prun = F3_SIX[sp];
                    last_sp = sp;
                    chg = 0;
                    (*notes)++;
                }
#undef F4POS
            }
            if (bad) {
                stop();
                return 1;
            }
        }
        stop();
    }
#undef F4R
    return 0;
}
/* t before the run's first sixteenth: on the count-in's own ticks (cin[], its last one's sixteenth ending at the take's
 * first, at[0]), else the first sixteenth's length extrapolated back */
static double f4_pos_back(const uint32_t *cin, int nc, const uint32_t *at, uint32_t t)
{
    int k;
    if (!nc || t < cin[0])
        return nc ? -(double)nc - ((double)cin[0] - (double)t) / (double)((nc > 1 ? cin[1] : at[0]) - cin[0])
                  : ((double)t - (double)at[0]) / (double)(at[1] - at[0]);
    for (k = 0; k + 1 < nc && cin[k + 1] <= t; k++)
        ;
    return -(double)(nc - k) + ((double)t - (double)cin[k]) / (double)((k + 1 < nc ? cin[k + 1] : at[0]) - cin[k]);
}
static double f4_pos_in(const uint32_t *at, int n, uint32_t t)   /* t in sixteenths of the run (its steps' times at[]) */
{
    int k = 0;
    while (k + 1 < n && at[k + 1] <= t)
        k++;
    return (double)k + ((double)t - (double)at[k]) / (double)(at[k + 1] - at[k]);
}
static void t_player_locks_f4(void)
{
    cur = "player-locks-f4";
    f4_named();
    if (!f1_skip("prop4")) {
        static const uint32_t SEEDS[] = {0xB5F3u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u,
                                         719u};   /* (719: a lock inside a sixteenth begun at another tempo, just past a
                                                   * line: arp_back's case, which seeds 1-8 do not reach; found over 1,500) */
        int notes = 0, firsts = 0, fails = 0;
        double ext_dev = 0.045;   /* (the external clock's tolerance, sixteenths, from its jitter: +-40 samples a tick, six
                                   * ticks a sixteenth of ~6,600 samples, 6 x 40 / 6,600 = 0.036, the largest measured
                                   * over 1,501 seeds 0.0398; and an eighth over that for margin) */
        const char *e = getenv("SEQ_F4_SEEDS");   /* (more: SEQ_F4_SEEDS=N runs seeds 1..N too) */
        int extra = e ? atoi(e) : 0;
        for (unsigned k = 0; k < sizeof SEEDS / sizeof SEEDS[0]; k++)
            fails += f4_prop(SEEDS[k], 2000, &notes, &firsts, &ext_dev);
        for (int k = 9; k <= extra; k++)
            if (k != 719)
                fails += f4_prop((uint32_t)k, 2000, &notes, &firsts, &ext_dev);
        printf("    prop4: %d seeds, %d notes, %d firsts checked, %d failed; external clock: largest free-run deviation %.4f"
               " sixteenth\n", (int)(sizeof SEEDS / sizeof SEEDS[0]) + (extra > 8 ? extra - 8 - (extra >= 719) : 0), notes,
               firsts, fails, f4_ext_max);
        f4_ticks = 0;
        CHECK(!fails && notes > 50000);
    }
    printf("ok %s\n", cur);
}

/* sm B5 fix 5 (review/b5-fix5-findings.md): the same-speed floor (S1, S2), the external clock's estimate scaling the arps'
 * countdowns (S1). Named cases, SEQ_F1=NAME one at a time */
static uint32_t f5_ext_run(uint32_t tick, uint32_t nticks, uint32_t *at)   /* the external clock: nticks ticks of tick
                                                  * samples from now (each logged in at[], the clock's own); -> how many */
{
    uint32_t k;
    for (k = 0; k < nticks; k++) {
        run(tick);
        seq_ext_clock(&S);
        seq_advance(&S, 0, &sink);
        if (at)
            at[k] = now;
    }
    return nticks;
}
static double f5_dev_max;   /* (s1t: the largest early deviation of a note from the clock's sixteenth lines, sixteenths) */
static int f5_doubles(uint32_t from, uint32_t P2)   /* notes of track 1 from `from` closer than P2 to the one before */
{
    int i, n = 0, any = 0;
    uint32_t last = 0;
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_ON && ev[i].trk == 0) {
            if (any && ev[i].t >= from && ev[i].t - last < P2)
                n++;
            last = ev[i].t;
            any = 1;
        }
    return n;
}
static void t_player_locks_f5(void)
{
    int i;
    cur = "player-locks-f5";
    if (!f1_skip("s1d") || !f1_skip("s1t")) {
        /* (S1) an external clock at 120 BPM, a 1/16 arp; the DAW's tempo drops to 72 (40%) mid-run: no line twice (two
         * notes closer than half the new period: the countdown run at the old estimate fired early, then the tick's
         * reschedule played the line again). s1t: the countdown scaled with the estimate, every note after the drop
         * under 0.16 sixteenth early (unscaled, the countdown at the old estimate: 0.179) */
        static uint32_t at[6 * 64];
        uint32_t t120 = 919, t80 = 1531, n0, drop_at, k;   /* (t80: 72 BPM, a drop of 40%) */
        double worst = 0.0;
        reset();
        S.clock = SEQ_CLK_RECEIVE;
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 6;
        par[0][TP_P3] = 1;
        seq_ext_clock(&S);
        start();
        seq_key(&S, 0, 60, 1, 100);
        n0 = f5_ext_run(t120, 6 * 16, 0);           /* (four beats: the estimate settled) */
        (void)n0;
        drop_at = now;
        f5_ext_run(t80, 6 * 16, at);                /* (four beats at 72) */
        if (!f1_skip("s1d"))
            CHECK(f5_doubles(drop_at, 6u * t80 / 2u) == 0);
        for (i = 0; i < nev; i++)                   /* (each note after the drop against the clock's sixteenth lines) */
            if (ev[i].kind == E_ON && ev[i].trk == 0 && ev[i].t > drop_at + 6u * t80) {
                for (k = 5; k + 6 < 6 * 16 && at[k + 6] <= ev[i].t; k += 6)
                    ;
                {
                    double a = (double)at[k], b = (double)at[k + 6], x = ((double)ev[i].t - a) / (b - a);
                    double d = x > 0.5 ? 1.0 - x : x;          /* (to the nearest line: early is x near 1) */
                    if (x > 0.5 && d > worst)
                        worst = d;
                }
            }
        f5_dev_max = worst;
        printf("    s1t: the earliest note after the drop %.3f sixteenth before its line\n", worst);
        if (!f1_skip("s1t"))
            CHECK(worst < 0.16);      /* (a 40% drop: unscaled, fix 4: 0.179; scaled: 0.139) */
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    if (!f1_skip("s5i")) {
        /* (fix 5's floor by the real sixteenth) the internal clock: 1/8T, a 1/16 lock on step 14 nudged 2/24 (its note
         * "now", 2/24 past line 13), then 120 -> 60 BPM inside sixteenth 13: line 14 still plays (its last note was
         * line 13's, an old sixteenth back, not under half of 60's sixteenth before it) */
        reset();
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 5;
        par[0][TP_P3] = 1;
        plock(0, 13, TP_P1, 6);
        st(0, 13)->nudge = 2;
        start();
        seq_key(&S, 0, 60, 1, 100);
        run(13 * L16 + L16 / 2);
        S.bpm = 60.0f;
        nev = 0;
        run(L16 / 2 + 2 * f4_six(60.0f));
        if (ons_in(0, 14 * L16 - 24, 14 * L16 + 24) != 1)
            printf("    s5i: notes after 13.5: %d, the first at %u (line 14 at %u)\n", count(E_ON, 0),
                   count(E_ON, 0) ? on_n(0)->t : 0u, 14u * L16);
        CHECK(ons_in(0, 14 * L16 - 24, 14 * L16 + 24) == 1);
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    if (!f1_skip("s1s")) {
        /* (S1) a stale estimate: the clock at 160 BPM while stopped, then over a second of nothing (no estimate from that
         * gap), then PLAY at 100 BPM with a 1/16 arp held: no line twice while the estimate comes down */
        uint32_t t160 = 689, t100 = 1102;
        reset();
        S.clock = SEQ_CLK_RECEIVE;
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 6;
        par[0][TP_P3] = 1;
        f5_ext_run(t160, 48, 0);                     /* (two beats at 160, stopped: the estimate's) */
        run(SEQ_FS + SEQ_FS / 2);
        seq_ext_clock(&S);
        start();
        seq_key(&S, 0, 60, 1, 100);
        nev = 0;
        f5_ext_run(t100, 6 * 16, 0);
        CHECK(count(E_ON, 0) >= 12 && f5_doubles(0, 6u * t100 / 2u) == 0);
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
    if (!f1_skip("s2")) {
        /* (S2) keys run a 1/16 arp while stopped; PLAY lands 0..23/24 of a sixteenth after its last free note: never two
         * notes closer than half a sixteenth (the free note within P/2 before the downbeat is the downbeat's) */
        for (int ph = 0; ph < 24; ph++) {
            uint32_t g;
            reset();
            par[0][TP_PLAYER] = PL_ARP;
            par[0][TP_P1] = 6;
            par[0][TP_P3] = 1;
            seq_key(&S, 0, 60, 1, 100);
            run(L16 * 3 + 8u + (uint32_t)ph * (L16 / 24u));
            seq_start(&S, 1);
            seq_advance(&S, 0, &sink);
            run(4 * L16);
            g = f2_min_gap(0);
            if (g < L16 / 2u - 16u)
                printf("    s2: PLAY %d/24 after the last free note: a gap of %u (a sixteenth %u)\n", ph, g, L16);
            CHECK(g >= L16 / 2u - 16u);
            seq_key(&S, 0, 60, 0, 0);
            stop();
        }
    }
}

/* sm B5 fix 6: the same-speed window capped at half a sixteenth (a), six_meas's lower clamp (b). SEQ_F1=NAME */
static void t_player_locks_f6(void)
{
    cur = "player-locks-f6";
    if (!f1_skip("s6a")) {
        /* (a) keys run a 1/4 or a 1/8 arp while stopped; PLAY 0.6 to 1.9 sixteenths after a free note (within an eighth,
         * over half a sixteenth): the downbeat plays (a flam is closer than half a sixteenth; the arp does not wait for
         * beat 2) */
        static const int SP[2] = {0, 3};
        static const uint32_t D16[5] = {10, 13, 16, 24, 30};   /* (sixteenths x 16: 0.625 .. 1.875) */
        for (int k = 0; k < 2; k++)
            for (int j = 0; j < 5; j++) {
                uint32_t t0, d = D16[j] * (L16 / 16u);
                if (SP[k] == 3 && d >= 2u * L16)
                    continue;
                reset();
                par[0][TP_PLAYER] = PL_ARP;
                par[0][TP_P1] = (uint8_t)SP[k];
                par[0][TP_P3] = 1;
                seq_key(&S, 0, 60, 1, 100);                   /* (its free note at once) */
                run(d);
                t0 = now;
                nev = 0;
                seq_start(&S, 1);
                seq_advance(&S, 0, &sink);
                run(L16);
                if (!(count(E_ON, 0) >= 1 && near(on_n(0)->t, t0, 8)))
                    printf("    s6a: speed %d, PLAY %u/16 sixteenth after the free note: no downbeat\n", SP[k], D16[j]);
                CHECK(count(E_ON, 0) >= 1 && near(on_n(0)->t, t0, 8));
                seq_key(&S, 0, 60, 0, 0);
                stop();
            }
    }
    if (!f1_skip("s6b")) {
        /* (b) a 1/16 arp at 220 BPM; the tempo to 44 (5x) half way through sixteenth 8, which runs on at 220's length:
         * line 9 plays (its last note was line 8's, a 220 sixteenth back, not under half of 44's sixteenth before it) */
        uint32_t s220 = f4_six(220.0f);
        reset();
        S.bpm = 220.0f;
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 6;
        par[0][TP_P3] = 1;
        start();
        seq_key(&S, 0, 60, 1, 100);
        run(8u * s220 + s220 / 2u);
        S.bpm = 44.0f;
        nev = 0;
        run(s220 + f4_six(44.0f));
        if (ons_in(0, 9u * s220 - 24u, 9u * s220 + 24u) != 1)
            printf("    s6b: notes %d, the first at %u (line 9 at %u)\n", count(E_ON, 0), count(E_ON, 0) ? on_n(0)->t : 0u,
                   9u * s220);
        CHECK(ons_in(0, 9u * s220 - 24u, 9u * s220 + 24u) == 1);
        seq_key(&S, 0, 60, 0, 0);
        stop();
    }
}

static void t_hold_player(void)
{
    cur = "hold-player";
    reset();
    par[0][TP_PLAYER] = PL_HOLD;
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    CHECK(count(E_ON, 0) == 1 && count(E_OFF, 0) == 0);
    seq_key(&S, 0, 62, 1, 100);
    run(10);
    CHECK(count(E_ON, 0) == 2 && count(E_OFF, 0) == 1 && nth(E_OFF, 0, 0)->tag == on_n(0)->tag);
    stop();                           /* the transport stops: everything held goes */
    CHECK(count(E_OFF, 0) == 2);
    printf("ok %s\n", cur);
}

/* ------------------------------------------------------------ punch-in --- */
static void t_punch_keys(void)
{
    int k;
    cur = "punch-keys";
    CHECK(punch_of_key(0) == PX_MUTE && punch_of_key(1) == PX_WARBLE && punch_of_key(2) == PX_STUTTER &&
          punch_of_key(4) == PX_REPEAT && punch_of_key(6) == PX_ECHO && punch_of_key(7) == PX_BUILD &&
          punch_of_key(9) == PX_FLOOR && punch_of_key(11) == PX_JUMBLE);
    CHECK(punch_of_key(3) == PX_PAN && punch_of_key(5) == PX_OCTAVE && punch_of_key(8) == PX_CHOP &&
          punch_of_key(10) == PX_RING);
    CHECK(punch_of_key(12) == PX_MEL + PX_MUTE && punch_of_key(23) == PX_MEL + PX_JUMBLE);
    CHECK(punch_of_key(24) == -1 && punch_of_key(26) == -1 && punch_of_key(-1) == -1);
    for (k = 0; k < 24; k++)
        CHECK(punch_key_of(punch_of_key(k)) == k);
    CHECK(punch_key_of(12) == -1 && punch_key_of(15) == -1 && PX_VALID(27) && !PX_VALID(28) && !PX_VALID(12));
    CHECK(strcmp(PUNCH_NAME[PX_MUTE], "mute") == 0 && strcmp(PUNCH_NAME[PX_RING], "ring") == 0);
    reset();
    par[1][TP_ENGINE] = EG_DRUMLINE;
    CHECK(punch_group_of(&S, 0) == 1 && punch_group_of(&S, 1) == 0);
    printf("ok %s\n", cur);
}

static void t_duck(void)
{
    int i;
    cur = "duck";
    reset();
    par[1][TP_ENGINE] = EG_DRUMLINE;
    for (i = 0; i < 16; i++) {
        note(0, i, 60, 100);
        note(1, i, 1, 100);
        note(2, i, 60, 100);
    }
    start();
    run(10);
    seq_punch_key(&S, PX_MEL + PX_MUTE, 1, -1);     /* the melodic group: the drums go on */
    run(2 * L16);
    CHECK(count(E_ON, 0) == 1 && count(E_DRUM, 1) == 3);
    CHECK(count(E_PUNCH, -1) == 1 && nth(E_PUNCH, -1, 0)->a == 0 && nth(E_PUNCH, -1, 0)->b == (1 << PX_MUTE));
    CHECK(seq_punch_mask(&S, 0) == (1u << PX_MUTE) && seq_punch_mask(&S, 1) == 0);
    seq_punch_key(&S, PX_MEL + PX_MUTE, 0, -1);
    seq_punch_key(&S, PX_MUTE, 1, -1);              /* the percussive group */
    nev = 0;
    run(2 * L16);
    CHECK(count(E_ON, 0) == 2 && count(E_DRUM, 1) == 0 && nth(E_PUNCH, -1, 0)->a == 1 && nth(E_PUNCH, -1, 0)->b == 0);
    seq_punch_key(&S, PX_MUTE, 0, -1);
    /* aimed at one track: the lower octave's bit on a synth track reaches that track only */
    seq_punch_key(&S, PX_MUTE, 1, 0);
    nev = 0;
    run(2 * L16);
    CHECK(count(E_ON, 0) == 0 && count(E_ON, 2) == 2 && count(E_DRUM, 1) == 2);
    CHECK(seq_punch_mask(&S, 0) == (1u << PX_MUTE) && seq_punch_mask(&S, 2) == 0);
    seq_punch_key(&S, PX_MUTE, 0, 0);
    nev = 0;
    run(2 * L16);
    CHECK(count(E_ON, 0) == 2);
    /* the keys play through it: a held key on a ducked track is silent, the hold player too */
    seq_punch_key(&S, PX_MEL + PX_MUTE, 1, -1);
    run(10);
    stop();
    printf("ok %s\n", cur);
}

static void t_loops(void)
{
    int i;
    cur = "loops";
    reset();
    for (i = 0; i < 16; i++)
        note(0, i, 60 + i, 100);
    start();
    run(5 * L16 + 10);                /* on step 6 (index 5): loop 1 repeats steps 6 and 7 */
    seq_punch_key(&S, PX_MEL + PX_STUTTER, 1, -1);
    run(6 * L16);
    CHECK(on_n(6)->a == 66 && on_n(7)->a == 65 && on_n(8)->a == 66 && on_n(9)->a == 65 && on_n(10)->a == 66);
    CHECK(near(on_n(7)->t, 7 * L16 + 3, 2));
    seq_punch_key(&S, PX_MEL + PX_STUTTER, 0, -1);
    run(2 * L16);
    CHECK(on_n(12)->a == 72 && on_n(13)->a == 73);   /* released after the loop's step at 12: on at the grid's steps 13, 14 */
    /* loop 2: a beat */
    reset();
    for (i = 0; i < 16; i++)
        note(0, i, 60 + i, 100);
    start();
    run(5 * L16 + 10);
    seq_punch_key(&S, PX_MEL + PX_REPEAT, 1, -1);
    run(8 * L16);
    CHECK(on_n(6)->a == 66 && on_n(7)->a == 67 && on_n(8)->a == 68 && on_n(9)->a == 65 && on_n(10)->a == 66 &&
          on_n(13)->a == 65);
    seq_punch_key(&S, PX_MEL + PX_REPEAT, 0, -1);
    /* a drum track loops the same way, with the span in its own steps (scale 1/2: four steps) */
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    P.pat[0][0].scale = TS_HALF;
    for (i = 0; i < 16; i++)
        note(0, i, 1 + i % 11, 100);
    start();
    run(4 * L16 + 10);                /* step 9 (index 8) */
    seq_punch_key(&S, PX_STUTTER, 1, -1);
    run(4 * L16);
    CHECK(nth(E_DRUM, 0, 9)->a == 9 && nth(E_DRUM, 0, 12)->a == 8 && nth(E_DRUM, 0, 16)->a == 8);
    printf("ok %s\n", cur);
}

static int last_step(int trk)
{
    int i;
    for (i = nev - 1; i >= 0; i--)
        if (ev[i].kind == E_STEP && ev[i].trk == trk)
            return ev[i].a;
    return -1;
}
/* a loop throw let go: the track goes on at the step it would be at had it never looped (a track beside it, with the
 * same pattern, shows where), and its passes count on from there (conditions, weaves) */
static void t_loop_release(void)
{
    static const int fxs[3] = {PX_STUTTER, PX_REPEAT, PX_ECHO};
    static const struct { int len, scale; } cfg[4] = {{16, TS_1}, {12, TS_1}, {16, TS_2}, {20, TS_HALF}};
    int c, f, h, r, i;
    cur = "loop release";
    for (c = 0; c < 4; c++)
        for (f = 0; f < 3; f++)
            for (h = 0; h < 5; h++) {
                uint32_t punch_at = (uint32_t)(3 * c + 5) * L16 + 10u, hold = (uint32_t)(5 + 2 * h) * L16 / 2u + 40u * (uint32_t)h;
                reset();
                for (i = 0; i < 2; i++) {
                    P.pat[i][0].len = (uint8_t)cfg[c].len;
                    P.pat[i][0].scale = (uint8_t)cfg[c].scale;
                }
                start();
                run_to(punch_at);
                seq_punch_key(&S, PX_MEL + fxs[f], 1, 0);
                run(hold);
                seq_punch_key(&S, PX_MEL + fxs[f], 0, 0);
                run(2u * L16 + 100u);          /* (it steps on its own grid from the next step: from there it agrees) */
                for (r = 0; r < 12; r++) {
                    run(L16 / 3u + 7u);
                    if (last_step(0) != last_step(1) || S.t[0].pass != S.t[1].pass) {
                        printf("cfg %d fx %d hold %d at %d: steps %d / %d, pass %d / %d\n", c, f, h, r, last_step(0),
                               last_step(1), S.t[0].pass, S.t[1].pass);
                        fail("a released loop is out of step");
                    }
                }
            }
    {                                             /* LOOP THROWS "drift": it goes on from where the loop left it */
        int apart = 0;
        reset();
        S.loop_free = 1;
        for (i = 0; i < 2; i++)
            P.pat[i][0].len = 16;
        start();
        run_to(5u * L16 + 10u);
        seq_punch_key(&S, PX_MEL + PX_STUTTER, 1, 0);
        run(5u * L16 + L16 / 2u);
        seq_punch_key(&S, PX_MEL + PX_STUTTER, 0, 0);
        run(2u * L16 + 100u);
        for (r = 0; r < 12; r++) {
            run(L16 / 3u + 7u);
            apart |= last_step(0) != last_step(1);
        }
        CHECK(apart);
    }
    printf("ok %s\n", cur);
}

static void t_echo(void)
{
    cur = "echo";
    reset();
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    start();
    run(10);
    seq_punch_key(&S, PX_MEL + PX_ECHO, 1, -1);     /* steps 1 and 2 repeat, each pass 70 % as loud */
    run(6 * L16);
    CHECK(count(E_ON, 0) >= 6 && on_n(0)->b == 100 && on_n(1)->b == 100 && on_n(2)->b == 69 && on_n(3)->b == 69);
    CHECK(on_n(4)->b == 48 && on_n(5)->b == 48 && on_n(6)->b == 33);
    seq_punch_key(&S, PX_MEL + PX_ECHO, 0, -1);
    nev = 0;
    run(17 * L16);
    CHECK(count(E_ON, 0) >= 2 && on_n(0)->b == 100 && on_n(0)->a == 60 && on_n(1)->a == 62);   /* the grid's step 1 again, at full velocity */
    /* drums too */
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    note(0, 0, 1, 100);
    seq_punch_key(&S, PX_ECHO, 1, -1);
    start();
    run(4 * L16 + 10);
    CHECK(count(E_DRUM, 0) == 3 && nth(E_DRUM, 0, 0)->b == 100 && nth(E_DRUM, 0, 1)->b == 69 &&
          nth(E_DRUM, 0, 2)->b == 48);
    printf("ok %s\n", cur);
}

static void t_fills(void)
{
    int i, kicks = 0, snares = 0, hats = 0;
    cur = "fills";
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    note(0, 0, 5, 100);               /* the pattern's own hits are replaced while the fill runs */
    seq_punch_key(&S, PX_BUILD, 1, -1);
    start();
    run(16 * L16);
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_DRUM) {
            kicks += ev[i].a == 0;
            snares += ev[i].a == 1;
            hats += ev[i].a == 2;
        }
    CHECK(count(E_DRUM, 0) == 12 && snares == 12 && kicks == 0);
    CHECK(near(nth(E_DRUM, 0, 1)->t, 2 * L16 + 1, 2) && near(nth(E_DRUM, 0, 4)->t, 8 * L16 + 4, 2) &&
          near(nth(E_DRUM, 0, 5)->t, 9 * L16 + 4, 2) && nth(E_DRUM, 0, 5)->b == 110);
    seq_punch_key(&S, PX_BUILD, 0, -1);
    nev = 0;
    run(16 * L16);
    CHECK(count(E_DRUM, 0) == 1 && nth(E_DRUM, 0, 0)->a == 4);
    /* fill 2: a kick on the beats, hats in sixteenths */
    seq_punch_key(&S, PX_FLOOR, 1, -1);
    nev = 0;
    run(16 * L16);
    kicks = snares = hats = 0;
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_DRUM) {
            kicks += ev[i].a == 0;
            snares += ev[i].a == 1;
            hats += ev[i].a == 2;
        }
    CHECK(kicks == 4 && hats == 16 && snares == 0);
    seq_punch_key(&S, PX_FLOOR, 0, -1);
    /* the random fill: sounds 1..3 on most sixteenths */
    seq_punch_key(&S, PX_JUMBLE, 1, -1);
    nev = 0;
    run(32 * L16);
    CHECK(count(E_DRUM, 0) > 12 && count(E_DRUM, 0) < 32);
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_DRUM)
            CHECK(ev[i].a <= 2 && ev[i].b >= 70 && ev[i].b <= 110);
    seq_punch_key(&S, PX_JUMBLE, 0, -1);
    /* a synth track: its pattern's notes (60 67 64, distinct and sorted: 60 64 67) in a new rhythm */
    reset();
    note(0, 0, 60, 100);
    note(0, 2, 67, 100);
    note(0, 4, 64, 100);
    note(0, 6, 60, 100);
    seq_punch_key(&S, PX_MEL + PX_BUILD, 1, -1);
    start();
    run(8 * L16 - L16 / 2);
    CHECK(count(E_ON, 0) == 8 && on_n(0)->a == 60 && on_n(1)->a == 64 && on_n(2)->a == 67 && on_n(3)->a == 60 &&
          near(on_n(1)->t, L16, 1) && near(nth(E_OFF, 0, 0)->t, L16 / 2, 1));
    seq_punch_key(&S, PX_MEL + PX_BUILD, 0, -1);
    seq_punch_key(&S, PX_MEL + PX_FLOOR, 1, -1);
    nev = 0;
    run(8 * L16);
    CHECK(on_n(0)->a == 60 && on_n(1)->a == 67 && on_n(2)->a == 64 && on_n(3)->a == 60 && on_n(4)->a == 67);
    seq_punch_key(&S, PX_MEL + PX_FLOOR, 0, -1);
    seq_punch_key(&S, PX_MEL + PX_JUMBLE, 1, -1);
    nev = 0;
    run(32 * L16);
    CHECK(count(E_ON, 0) > 12 && count(E_ON, 0) < 32);
    for (i = 0; i < count(E_ON, 0); i++)
        CHECK(on_n(i)->a == 60 || on_n(i)->a == 64 || on_n(i)->a == 67);
    seq_punch_key(&S, PX_MEL + PX_JUMBLE, 0, -1);
    /* the fill's notes go through the brain of a routed track, and pitch takes them down an octave */
    par[0][TP_BRAIN] = 1;
    seq_brain_key(&S, 62, 1);         /* +1 degree */
    seq_punch_key(&S, PX_MEL + PX_BUILD, 1, -1);
    seq_punch_key(&S, PX_MEL + PX_OCTAVE, 1, -1);
    nev = 0;
    run(3 * L16);
    CHECK(on_n(0)->a == 62 - 12 && on_n(1)->a == 65 - 12 && on_n(2)->a == 69 - 12);
    printf("ok %s\n", cur);
}

/* cut 1 (2026-11-04): sample (6) and slice (7) are gone. A track holding either byte (no loader leaves one; the voice
 * plays knit) is melodic, as knit is: the melodic group, its notes down an octave under the octave throw (the slice
 * track that was percussive went with the engine) */
static void t_gone_throws(void)
{
    cur = "gone-throws";
    reset();
    par[0][TP_ENGINE] = EG_SLICE;
    par[1][TP_ENGINE] = EG_SAMPLE;
    note(0, 0, 60, 100);
    note(1, 0, 60, 100);
    CHECK(punch_group_of(&S, 0) == 1 && punch_group_of(&S, 1) == 1);
    seq_punch_key(&S, PX_MEL + PX_OCTAVE, 1, -1);
    start();
    run(10);
    CHECK(on_n(0)->a == 48 && nth(E_ON, 1, 0)->a == 48);
    CHECK(seq_punch_mask(&S, 0) == (1u << PX_OCTAVE) && seq_punch_mask(&S, 1) == (1u << PX_OCTAVE));
    seq_punch_key(&S, PX_MEL + PX_OCTAVE, 0, -1);
    stop();
    printf("ok %s\n", cur);
}

/* drum offs: the gated and loop play modes end with the step's length, the key's release, or stop */
static void t_drum_off(void)
{
    cur = "drum-off";
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    note(0, 0, 3, 100);               /* the pattern's 50 %: half a step */
    note(0, 4, 1, 100);
    st(0, 4)->len = 8;                /* two steps */
    note(0, 8, 2, 100);
    st(0, 8)->comp = SC_MULTIPLY;
    st(0, 8)->cval = 1;               /* two hits: each a half step */
    start();
    run(10 * L16);
    CHECK(count(E_DOFF, 0) == 4);
    CHECK(nth(E_DOFF, 0, 0)->a == 2 && near(nth(E_DOFF, 0, 0)->t, L16 / 2, 1));
    CHECK(nth(E_DOFF, 0, 1)->a == 0 && near(nth(E_DOFF, 0, 1)->t, 6 * L16 + 3, 2));
    CHECK(nth(E_DOFF, 0, 2)->a == 1 && near(nth(E_DOFF, 0, 2)->t, 8 * L16 + L16 / 2 + 4, 2) &&
          nth(E_DOFF, 0, 3)->a == 1 && near(nth(E_DOFF, 0, 3)->t, 9 * L16 + 4, 2));
    /* a key holds its sound until released; stop lets go of what is down */
    nev = 0;
    seq_key(&S, 0, 5, 1, 100);
    run(3 * L16);
    CHECK(count(E_DRUM, 0) == 1 && count(E_DOFF, 0) == 0);
    seq_key(&S, 0, 5, 0, 0);
    run(10);
    CHECK(count(E_DOFF, 0) == 1 && nth(E_DOFF, 0, 0)->a == 4);
    seq_key(&S, 0, 7, 1, 100);
    seq_key(&S, 0, 8, 1, 100);
    run(10);
    nev = 0;
    stop();
    CHECK(count(E_DOFF, 0) == 2 && nth(E_DOFF, 0, 0)->a == 6 && nth(E_DOFF, 0, 1)->a == 7);
    /* fills get offs too: a hat every sixteenth, off half a sixteenth later */
    nev = 0;
    seq_punch_key(&S, PX_FLOOR, 1, -1);
    start();
    run(2 * L16);
    CHECK(count(E_DOFF, 0) >= 3 && nth(E_DOFF, 0, 0)->a == 0 && near(nth(E_DOFF, 0, 1)->t, L16 / 2, 1));
    printf("ok %s\n", cur);
}

static void t_pitch_short_long(void)
{
    cur = "pitch-short-long";
    reset();
    par[1][TP_ENGINE] = EG_DRUMLINE;
    note(0, 0, 60, 100);
    note(1, 0, 3, 100);
    seq_punch_key(&S, PX_OCTAVE, 1, -1);
    seq_punch_key(&S, PX_MEL + PX_OCTAVE, 1, -1);
    start();
    run(10);
    CHECK(on_n(0)->a == 48 && nth(E_DRUM, 1, 0)->c == 12);   /* synths down, drums up */
    seq_punch_key(&S, PX_OCTAVE, 0, -1);
    seq_punch_key(&S, PX_MEL + PX_OCTAVE, 0, -1);
    seq_punch_key(&S, PX_CHOP, 1, -1);
    seq_punch_key(&S, PX_MEL + PX_CHOP, 1, -1);
    nev = 0;
    run_to(16 * L16 + 20);
    run(L16);
    CHECK(on_n(0)->a == 60 && near(off_of(on_n(0))->t - on_n(0)->t, L16 / 4, 2));   /* a quarter step */
    CHECK((nth(E_DRUM, 1, 0)->tag & 1u) == 1u && nth(E_DRUM, 1, 0)->c == 0);
    seq_punch_key(&S, PX_CHOP, 0, -1);
    seq_punch_key(&S, PX_MEL + PX_CHOP, 0, -1);
    seq_punch_key(&S, PX_RING, 1, -1);
    seq_punch_key(&S, PX_MEL + PX_RING, 1, -1);
    nev = 0;
    run_to(32 * L16 + 20);
    run(3 * L16);
    CHECK(near(off_of(on_n(0))->t - on_n(0)->t, 2 * L16, 2));                        /* two steps */
    CHECK((nth(E_DRUM, 1, 0)->tag & 2u) == 2u);
    /* filter / vibrato and stereo only reach the engine's masks */
    seq_punch_key(&S, PX_WARBLE, 1, -1);
    seq_punch_key(&S, PX_MEL + PX_PAN, 1, -1);
    run(10);
    CHECK(nth(E_PUNCH, -1, count(E_PUNCH, -1) - 1)->a == ((1 << PX_RING) | (1 << PX_WARBLE)) &&
          nth(E_PUNCH, -1, count(E_PUNCH, -1) - 1)->b == ((1 << PX_RING) | (1 << PX_PAN)));
    printf("ok %s\n", cur);
}

/* sequenced punch-ins, and recording held punch keys into the PUNCH track */
/* a muted track's steps: nothing plays, each would-be hit goes to the sink's ghost (the master's pump) at the
 * step's velocity; a playing track sends none */
static void t_kit11(void)            /* a kit step holds all eleven sounds, and plays them in key order */
{
    cur = "kit11";
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    for (int k = 1; k <= NDRUM; k++)
        note(0, 0, k, 100);
    CHECK(kit_mask(st(0, 0)) == KIT_ALL && !step_empty(st(0, 0)) && kit_first(st(0, 0)) == 1);
    start();
    run(10);
    CHECK(count(E_DRUM, 0) == NDRUM && nth(E_DRUM, 0, 0)->a == 0 && nth(E_DRUM, 0, NDRUM - 1)->a == NDRUM - 1);
    stop();
    kit_toggle(st(0, 0), 11);
    CHECK(!kit_has(st(0, 0), 11) && kit_has(st(0, 0), 10) && st(0, 0)->note[2] == 0 && st(0, 0)->note[3] == 0);
    {                                             /* a sound's own velocity (LANE_VEL0 + k): the snare at 50, the rest
                                                   * the step's 100; the scene's kit mutes: the hat silent */
        int ln = lane_alloc(P.lane, 0, 0, (int)(LANE_VEL0 + 1u));
        P.lane[ln].val[0] = 50;
        S.kmute[0] = 1u << 2;
        nev = 0;
        start();
        run(10);
        CHECK(count(E_DRUM, 0) == NDRUM - 2 && nth(E_DRUM, 0, 0)->a == 0 && nth(E_DRUM, 0, 0)->b == 100);
        CHECK(nth(E_DRUM, 0, 1)->a == 1 && nth(E_DRUM, 0, 1)->b == 50 && nth(E_DRUM, 0, 2)->a == 3);
        stop();
        S.kmute[0] = 0;
    }
    printf("ok %s\n", cur);
}

static void t_ghost(void)
{
    cur = "ghost";
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    note(0, 0, 1, 120);                           /* the kick (sound 0) */
    note(0, 4, 2, 90);                            /* snare and kick */
    note(0, 4, 1, 90);
    note(1, 0, 60, 70);                           /* a melodic chord on track 2 */
    st(1, 0)->note[1] = 64;
    S.mute = 3;
    start();
    run(6 * L16);
    CHECK(count(E_DRUM, 0) == 0 && count(E_ON, 1) == 0);
    CHECK(count(E_GHOST, 0) == 3 && nth(E_GHOST, 0, 0)->a == 0 && nth(E_GHOST, 0, 0)->b == 120);
    CHECK(nth(E_GHOST, 0, 1)->a == 0 && nth(E_GHOST, 0, 2)->a == 1 && nth(E_GHOST, 0, 2)->b == 90);   /* by key */
    CHECK(near(nth(E_GHOST, 0, 1)->t, 4 * L16 + 2, 3));
    CHECK(count(E_GHOST, 1) == 1 && nth(E_GHOST, 1, 0)->a == -1 && nth(E_GHOST, 1, 0)->b == 70);
    stop();
    S.mute = 0;
    nev = 0;
    start();
    run(6 * L16);
    CHECK(count(E_GHOST, -1) == 0 && count(E_DRUM, 0) == 3 && count(E_ON, 1) == 2);
    /* a mute throw (the punch track's) ghosts too */
    reset();
    note(0, 0, 60, 100);
    note(0, 1, 60, 100);
    P.pat[AUX_PUNCH][0].st[1].note[0] = 1 + PX_MEL + PX_MUTE;
    P.pat[AUX_PUNCH][0].st[1].vel = 100;
    P.pat[AUX_PUNCH][0].st[1].len = 4;
    start();
    run(2 * L16 + 100);
    CHECK(count(E_ON, 0) == 1 && count(E_GHOST, 0) == 1);
    printf("ok %s\n", cur);
}

static void t_punch_seq(void)
{
    cur = "punch-seq";
    reset();
    note(0, 0, 60, 100);
    note(0, 1, 60, 100);
    note(0, 2, 60, 100);
    P.pat[AUX_PUNCH][0].st[1].note[0] = 1 + PX_MEL + PX_MUTE;   /* the melodic duck on step 2, a step long */
    P.pat[AUX_PUNCH][0].st[1].vel = 100;
    P.pat[AUX_PUNCH][0].st[1].len = 4;
    start();
    run(3 * L16);
    CHECK(count(E_ON, 0) == 2 && near(on_n(1)->t, 2 * L16 + 1, 2));
    CHECK(nth(E_PUNCH, -1, 0) && nth(E_PUNCH, -1, 0)->b == (1 << PX_MUTE) && nth(E_PUNCH, -1, 1)->b == 0);
    /* an invalid value (an idle bit) does nothing */
    P.pat[AUX_PUNCH][0].st[1].note[0] = 1 + 13;
    stop();
    nev = 0;
    start();
    run(3 * L16);
    CHECK(count(E_ON, 0) == 3 && count(E_PUNCH, -1) == 0);
    /* recording: a punch key held two steps lands on the step it started with that length */
    reset();
    S.rec = 1;
    start();
    run(4 * L16 + 10);
    seq_punch_key(&S, PX_MEL + PX_STUTTER, 1, -1);
    run(2 * L16);
    seq_punch_key(&S, PX_MEL + PX_STUTTER, 0, -1);
    run(10);
    CHECK(P.pat[AUX_PUNCH][0].st[4].note[0] == 1 + PX_MEL + PX_STUTTER && P.pat[AUX_PUNCH][0].st[4].len == 8);
    /* a per-track one records the same way, in the track's octave */
    par[1][TP_ENGINE] = EG_DRUMLINE;
    run_to(8 * L16 + 10);
    seq_punch_key(&S, PX_MEL + PX_BUILD, 1, 1);     /* aimed at the drum track: the percussive bit */
    run(L16);
    seq_punch_key(&S, PX_MEL + PX_BUILD, 0, 1);
    run(10);
    CHECK(P.pat[AUX_PUNCH][0].st[8].note[0] == 1 + PX_BUILD && P.pat[AUX_PUNCH][0].st[8].len == 4);
    printf("ok %s\n", cur);
}

static void t_record(void)
{
    cur = "record";
    reset();
    S.rec = 1;
    start();
    run(L16 * 6 / 10);                /* 60 % into step 1: nearer step 2 */
    seq_key(&S, 0, 60, 1, 99);
    CHECK(seq_rec_pos(&S, 0) == 1);
    run(L16 * 5 / 10);                /* held for half a step: a quarter-step pair */
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    CHECK(st(0, 1)->note[0] == 60 && st(0, 1)->vel == 99 && st(0, 1)->nudge == 0 && st(0, 1)->len == 2);
    /* overdub: a second note on the same step, the next pass (60 % into step 1 again) */
    run_to(16 * L16 + L16 * 6 / 10);
    seq_key(&S, 0, 64, 1, 80);
    run(10);
    seq_key(&S, 0, 64, 0, 0);
    run(10);
    CHECK(st(0, 1)->note[0] == 60 && st(0, 1)->note[1] == 64);
    /* quant 0 keeps the timing as a nudge */
    P.pat[0][0].quant = 0;
    run_to(32 * L16 + L16 + L16 * 3 / 10);   /* 30 % into step 2 (index 1) */
    seq_key(&S, 0, 67, 1, 80);
    run(10);
    CHECK(st(0, 1)->note[2] == 67);
    run_to(32 * L16 + 2 * L16 + L16 * 3 / 10);
    seq_key(&S, 0, 62, 1, 80);        /* 30 % into step 3: a fresh step, nudged +7 ticks */
    run(10);
    CHECK(st(0, 2)->note[0] == 62 && st(0, 2)->nudge == 7);
    /* a knob while recording: a lock on the playing step */
    seq_rec_knob(&S, 0, TP_RES, 77);
    CHECK(lane_find(P.lane, 0, 0, TP_RES) >= 0 && P.lane[lane_find(P.lane, 0, 0, TP_RES)].val[2] == 77);
    /* step record */
    stop();
    CHECK(seq_step_rec(&S, 0, 5, 72, 100) == 1 && st(0, 5)->note[0] == 72);
    CHECK(seq_step_rec(&S, 0, 5, 72, 100) == 0 && seq_step_rec(&S, 0, 5, 76, 100) == 1 && st(0, 5)->note[1] == 76);
    /* a step held + keys: the notes toggled */
    {
        static const uint8_t add[2] = {72, 79};
        CHECK(seq_step_add_notes(&S, 0, 5, add, 2, 90) == 2 && st(0, 5)->note[0] == 76 && st(0, 5)->note[1] == 79 &&
              st(0, 5)->vel == 90);
        CHECK(seq_step_add_notes(&S, 0, 9, add, 2, 0) == 2 && st(0, 9)->note[0] == 72 && st(0, 9)->vel == 100);
    }
    /* momentary: rec goes off while a key is held: its length is still written */
    reset();
    start();
    run(L16 * 2);
    seq_rec(&S, 1);
    seq_key(&S, 0, 60, 1, 100);
    run(L16 / 2);
    seq_rec(&S, 0);
    run(L16 / 2);
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    seq_key(&S, 0, 64, 1, 100);       /* rec is off: not recorded */
    run(10);
    seq_key(&S, 0, 64, 0, 0);
    run(10);
    CHECK(st(0, 2)->note[0] == 60 && st(0, 2)->len == 4 && st(0, 2)->note[1] == 0 && st(0, 3)->note[0] == 0);
    printf("ok %s\n", cur);
}

/* live recording the OP-XY way: the transport waits for the first key, which lands on step 1 */
static void t_rec_wait(void)
{
    cur = "rec-wait";
    reset();
    note(1, 0, 67, 100);
    seq_rec(&S, 2);
    start();
    run(3 * L16);
    CHECK(S.playing && S.rec_wait && count(E_ON, -1) == 0 && count(E_STEP, -1) == 0);
    seq_key(&S, 0, 60, 1, 100);
    run(L16 / 2);
    CHECK(S.rec_wait == 0 && count(E_ON, 0) == 1 && on_n(0)->tag == (0x100u | 60u));   /* the key itself, once */
    CHECK(count(E_ON, 1) == 1 && near(nth(E_ON, 1, 0)->t, 3 * L16 + 1, 2));            /* the others start now */
    CHECK(st(0, 0)->note[0] == 60 && st(0, 0)->vel == 100 && st(0, 0)->nudge == 0);
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    CHECK(st(0, 0)->len == 2);
    run_to(3 * L16 + 1 + 16 * L16);  /* the next pass plays the recorded note */
    run(10);
    CHECK(count(E_ON, 0) == 2 && on_n(1)->a == 60 && (on_n(1)->tag & 0x10000u));
    /* a drum key the same way, with the metronome silent while waiting */
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    S.metronome = 2;
    seq_rec(&S, 2);
    start();
    run(2 * L16);
    CHECK(count(E_METRO, -1) == 0);
    seq_key(&S, 0, 3, 1, 100);
    run(10);
    CHECK(count(E_DRUM, 0) == 1 && count(E_METRO, -1) == 1 && kit_mask(st(0, 0)) == 1u << 2);   /* the hat (sound 3) */
    /* seq_rec(2) while playing is a plain rec */
    stop();
    seq_rec(&S, 0);
    start();
    seq_rec(&S, 2);
    run(L16);
    CHECK(S.rec == 1 && S.rec_wait == 0 && count(E_STEP, 0) >= 1);
    printf("ok %s\n", cur);
}

/* a note played just before a step lands on that step: heard once (the key), not again when the step comes */
static void t_rec_early(void)
{
    cur = "rec-early";
    reset();
    S.rec = 1;
    start();
    run(L16 * 6 / 10);                /* 60 % into step 1: nearer step 2 */
    seq_key(&S, 0, 60, 1, 99);
    run(L16 * 5 / 10);
    seq_key(&S, 0, 60, 0, 0);
    run(L16 * 2);
    CHECK(st(0, 1)->note[0] == 60);
    CHECK(count(E_ON, 0) == 1);       /* the key's own sound only */
    /* a chord of two early keys, and a kit's two sounds */
    reset();
    S.rec = 1;
    start();
    run(L16 * 6 / 10);
    seq_key(&S, 0, 60, 1, 99);
    seq_key(&S, 0, 64, 1, 99);
    run(L16);
    seq_key(&S, 0, 60, 0, 0);
    seq_key(&S, 0, 64, 0, 0);
    run(L16 * 2);
    CHECK(st(0, 1)->note[0] == 60 && st(0, 1)->note[1] == 64 && count(E_ON, 0) == 2);
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    S.rec = 1;
    start();
    run(L16 * 6 / 10);
    seq_key(&S, 0, 1, 1, 99);
    seq_key(&S, 0, 3, 1, 99);
    run(L16 * 3);
    CHECK(kit_mask(st(0, 1)) == 5u && count(E_DRUM, 0) == 2);
    /* the recorded step does sound on the next pass, and a note on the current step still records late */
    reset();
    S.rec = 1;
    start();
    run(L16 * 6 / 10);
    seq_key(&S, 0, 60, 1, 99);
    seq_key(&S, 0, 60, 0, 0);
    run_to(16 * L16 + 2 * L16);
    CHECK(count(E_ON, 0) == 2);
    printf("ok %s\n", cur);
}

static void t_ext_clock(void)
{
    int i;
    cur = "ext-clock";
    reset();
    seq_ext_clock(&S);                /* internal (and send): a clock in is not followed */
    seq_advance(&S, 64, &sink);
    CHECK(S.ext == 0 && S.ext_pending == 0);
    reset();
    S.clock = SEQ_CLK_RECEIVE;
    note(0, 0, 60, 100);
    note(0, 1, 62, 100);
    seq_ext_clock(&S);
    start();
    CHECK(S.ext == 1 && count(E_ON, 0) == 1 && on_n(0)->t == 0);
    for (i = 0; i < 12; i++) {        /* 24 ppqn at 100 BPM: a tick every 1102.5 samples */
        run(1102);
        seq_ext_clock(&S);
        seq_advance(&S, 0, &sink);
    }
    CHECK(count(E_ON, 0) == 2 && on_n(1)->a == 62 && near(on_n(1)->t, 6 * 1102, 1));
    CHECK(seq_tempo(&S) > 95.0f && seq_tempo(&S) < 105.0f);
    run(SEQ_FS);                      /* the clock stops: internal again after half a second */
    CHECK(S.ext == 0 && count(E_STEP, 0) >= 3 && nth(E_STEP, 0, 2)->a == 2);
    seq_ext_clock(&S);                /* following, then set to send: its own tempo at once */
    seq_advance(&S, 64, &sink);
    CHECK(S.ext == 1);
    S.clock = SEQ_CLK_SEND;
    seq_advance(&S, 64, &sink);
    CHECK(S.ext == 0);
    printf("ok %s\n", cur);
}

/* the clock in's tempo, ticks seen at the start of 256-sample blocks (as the FM-1 sees them): steady at 89 BPM (it
 * swung 88-90, and the delay bent with it), then 120 followed (up U6: upstream a024909's t_ext_tempo) */
static void t_ext_tempo(void)
{
    double at = 0.0, tn = 0.0;
    float lo = 999.0f, hi = 0.0f;
    int b;
    cur = "ext-tempo";
    reset();
    S.clock = SEQ_CLK_RECEIVE;
    start();
    for (b = 0; b < 40 * 44100 / 256; b++) {          /* 40 s */
        double tick = 44100.0 * 60.0 / ((tn < 30 * 44100.0 ? 89.0 : 120.0) * 24.0);
        tn += 256.0;
        while (at <= tn) {
            seq_ext_clock(&S);
            at += tick;
        }
        seq_advance(&S, 256, &sink);
        if (tn > 5 * 44100.0 && tn < 30 * 44100.0) {
            float t = seq_tempo(&S);
            lo = t < lo ? t : lo;
            hi = t > hi ? t : hi;
        }
    }
    CHECK(S.ext == 1 && lo == hi && lo > 88.7f && lo < 89.3f);
    CHECK(seq_tempo(&S) > 119.6f && seq_tempo(&S) < 120.4f);
    printf("ok %s\n", cur);
}

/* Review Focus 5 (up U6, a024909): an external USB clock with jitter, then unplugged. A 24 ppqn feed at 89 BPM, each
 * tick jittered by up to +-2 ms (a fixed pseudo-random sequence) and seen at its 256-sample block's start (run_blocks,
 * as engine_render), track 2 an arp (1/16, up) on a held chord:
 *   locked (from 5 s, as upstream's t_ext_tempo): seq_tempo() (what the display, the saved tempo and the delay take;
 *     tick by tick it swung 88-90) held as the controller's U6 I-1 ruling (a) reads it (up U6-U7 fix, jt_ok): it steps
 *     at most once, it stays in upstream's own band (at each beat's end within 0.3 % of the estimate it holds), and it is
 *     within 0.5 % of the clock's BPM (the band, the 0.05 BPM rounding and the estimate's own error: ticks seen at block
 *     starts, +-2 ms; measured up to 0.45 %, not 0.3 %); ext_lock 2 at every block; the arp keeps the clock's time: each
 *     note within 0.06 of a sixteenth of the clock's own sixteenth line (every sixth tick as seen), and no later in the run
 *     than early in it (no drift);
 *   the clock gone (no tick for 1 s): internal again (ext 0) and ext_lock 0;
 *   back at 120 BPM after the gap: locked anew, held as above from 3 s in;
 *   then a Stop: the arp stops cleanly: no note on after it, every note on has its off.
 * t_ext_jitter_grid: the held tempo as above over 5 seeds x 89, 127, 140, 174 and 240 BPM, +-2 ms, 20 s each, from the
 * settle (5 s and eight beats in) */
static uint32_t jit_rng = 0x1234567u;
static uint32_t jt_at[2048];          /* (the ticks' times as the sequencer saw them) */
static int jt_n;
static double jit_ms(double ms)       /* uniform in [-ms, ms] */
{
    jit_rng = jit_rng * 1664525u + 1013904223u;
    return ((double)(jit_rng >> 8) / 16777216.0 * 2.0 - 1.0) * ms;
}
typedef struct {                      /* the held tempo over a feed's window (up U6-U7 fix) */
    float lo, hi, last;
    int unl, steps, n;
    double err, band;                 /* the largest |held - bpm| / bpm; the largest excess over upstream's band */
} jt_t;
static void jt_init(jt_t *j)
{
    memset(j, 0, sizeof *j);
    j->lo = 999.0f;
}
static int jt_ok(const jt_t *j) { return j->n > 0 && j->unl == 0 && j->steps <= 1 && j->band <= 0.0 && j->err <= 0.005; }
static void ext_feed(double bpm, double secs, double jit, double *grid, jt_t *j, double from)
{
    uint32_t end = now + (uint32_t)(secs * 44100.0);
    double tick = 44100.0 * 60.0 / (bpm * 24.0), at = *grid + jit_ms(jit) * 44.1;
    while (now < end) {
        while (at <= (double)now) {   /* (the ticks since the last block: seen at this block's start) */
            seq_ext_clock(&S);
            if (jt_n < 2048)
                jt_at[jt_n++] = now;
            *grid += tick;
            at = *grid + jit_ms(jit) * 44.1;
        }
        run_blocks(256);
        if ((double)now > from) {
            float t = seq_tempo(&S);
            double e = ((double)t - bpm) / bpm;
            j->lo = t < j->lo ? t : j->lo;
            j->hi = t > j->hi ? t : j->hi;
            j->unl += S.ext_lock != 2;
            j->steps += j->n > 0 && t != j->last;
            j->last = t;
            j->n++;
            e = e < 0 ? -e : e;
            j->err = e > j->err ? e : j->err;
            if (S.ext_lock == 2 && S.ext_bn == 0 && S.ext_t) {   /* (a beat's end: ext_tempo decided; a tick a block at most) */
                double est = 44100.0 * 60.0 * (double)S.ext_n / (24.0 * (double)S.ext_t);
                double x = (est > (double)t ? est - (double)t : (double)t - est) / (double)t - 0.003 - 1e-6;
                j->band = x > j->band ? x : j->band;
            }
        }
    }
}
static double jt_dev(uint32_t t)      /* a note's distance from the nearest sixteenth line (every 6th tick), sixteenths */
{
    double best = 9.0;
    for (int j = 0; j + 6 < jt_n; j += 6) {
        double len = (double)(jt_at[j + 6] - jt_at[j]), d = ((double)t - (double)jt_at[j]) / len;
        if (d > 0.5)
            d -= 1.0;                 /* (closer to the next line) */
        if (d >= -0.5 && d <= 0.5 && (d < 0 ? -d : d) < (best < 0 ? -best : best))
            best = d;
    }
    return best;
}
static void t_ext_jitter(void)
{
    double grid = 0.0, dmax = 0.0, dearly = 0.0, dlate = 0.0;
    jt_t j;
    int i, n = 0, bad = 0;
    uint32_t stop_at;
    cur = "ext-jitter";
    reset();
    jt_n = 0;
    S.clock = SEQ_CLK_RECEIVE;
    par[1][TP_PLAYER] = PL_ARP;
    par[1][TP_P1] = 6;                /* 1/16 */
    par[1][TP_P2] = 0;                /* up */
    par[1][TP_P3] = 1;
    seq_ext_clock(&S);                /* (the clock's first tick, with the Start: the feed's next one a tick later) */
    jt_at[jt_n++] = 0;
    grid = 44100.0 * 60.0 / (89.0 * 24.0) - 128.0;   /* (the clock's ticks from half a block before 0: the first one,
                                                     * seen at 0 with the Start, as late as the rest on average) */
    start();
    seq_key(&S, 1, 60, 1, 100);
    seq_key(&S, 1, 64, 1, 100);
    seq_key(&S, 1, 67, 1, 100);
    jt_init(&j);
    ext_feed(89.0, 12.0, 2.0, &grid, &j, 5.0 * 44100.0);
    printf("  ext-jitter: tempo %.2f..%.2f, %d steps, error %.3f %%, unlocked %d\n", (double)j.lo, (double)j.hi, j.steps,
           j.err * 100.0, j.unl);
    CHECK(jt_ok(&j));                 /* (the tempo first: on the old code it swings) */
    CHECK(S.ext == 1);
    for (i = 0; i < nev; i++)         /* the arp's notes from 3 s to 11.5 s, against the clock's sixteenths */
        if (ev[i].kind == E_ON && ev[i].trk == 1 && ev[i].t > 3u * 44100u && ev[i].t < 23u * 22050u) {
            double d = jt_dev(ev[i].t), a = d < 0 ? -d : d;
            dmax = a > dmax ? a : dmax;
            if (ev[i].t < 6u * 44100u)
                dearly = a > dearly ? a : dearly;
            else if (ev[i].t > 9u * 44100u)
                dlate = a > dlate ? a : dlate;
            n++;
        }
    printf("  ext-jitter: %d arp notes, the largest distance from the clock's sixteenth %.4f (3-6 s %.4f, 9-11.5 s %.4f)\n",
           n, dmax, dearly, dlate);
    CHECK(n > 45 && dmax < 0.06 && dlate < dearly + 0.02);   /* (5.9 notes a second) */
    /* unplugged: no tick for a second */
    run_blocks(44100);
    CHECK(S.ext == 0 && S.ext_lock == 0 && S.playing);
    /* plugged back at 120: locked anew (the first tick after the gap counts from itself) */
    grid = (double)now;
    jt_init(&j);
    ext_feed(120.0, 8.0, 2.0, &grid, &j, (double)now + 3.0 * 44100.0);
    printf("  ext-jitter: back at 120: tempo %.2f..%.2f, %d steps, error %.3f %%, unlocked %d\n", (double)j.lo,
           (double)j.hi, j.steps, j.err * 100.0, j.unl);
    CHECK(S.ext == 1 && jt_ok(&j));
    /* a Stop: the arp ends with the transport, nothing left sounding */
    stop();
    stop_at = now;
    run_blocks(2 * 44100);
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_ON && ev[i].trk == 1) {
            bad += ev[i].t > stop_at;
            bad += off_of(&ev[i]) == 0;
        }
    CHECK(!S.playing && bad == 0);
    printf("ok %s\n", cur);
}

/* up U6-U7 fix (U6 review I-1, ruling (a)): the held tempo over seeds and tempos, each from a fresh start */
static void t_ext_jitter_grid(void)
{
    static const double BPM[] = {89.0, 127.0, 140.0, 174.0, 240.0};
    double worst = 0.0;
    int b, k, steps = 0;
    cur = "ext-jitter-grid";
    for (b = 0; b < 5; b++)
        for (k = 1; k <= 5; k++) {
            double grid, beat8 = 8.0 * 60.0 / BPM[b];
            jt_t j;
            reset();
            jit_rng = 0x9E3779B9u * (uint32_t)k + (uint32_t)b;
            S.clock = SEQ_CLK_RECEIVE;
            seq_ext_clock(&S);
            grid = 44100.0 * 60.0 / (BPM[b] * 24.0) - 128.0;
            start();
            jt_init(&j);
            ext_feed(BPM[b], 20.0, 2.0, &grid, &j, (beat8 > 5.0 ? beat8 : 5.0) * 44100.0);
            if (!jt_ok(&j))
                printf("  ext-jitter-grid: %.0f BPM seed %d: %.2f..%.2f, %d steps, error %.3f %%, band %.4f, unlocked %d\n",
                       BPM[b], k, (double)j.lo, (double)j.hi, j.steps, j.err * 100.0, j.band, j.unl);
            CHECK(jt_ok(&j));
            worst = j.err > worst ? j.err : worst;
            steps += j.steps;
        }
    printf("  ext-jitter-grid: 25 clocks, the largest error %.3f %%, %d steps in all\n", worst * 100.0, steps);
    printf("ok %s\n", cur);
}

/* up U9 fix (U8 review M2): the slow direction, deterministically. A steady clock (no jitter) at 127 BPM, locked for
 * 8 s; then the held tempo put 0.4 % low, as an estimate 0.4 % slow would hold it. The estimate (ticks seen at block
 * starts, over up to 8 s: within ~0.07 %) is then 0.4 % above it, past upstream's 0.3 % band, so ext_tempo moves it at
 * the next beat's end: from a second on, the held tempo within 0.2 % of the clock's BPM, no further step, locked. A
 * 0.4 % slow estimate (it holds the low value), a 0.4 % fast one (it steps to 0.4 % high) or a band wider above the
 * held value than 0.4 % (it never moves) fails here on any seed: the grid's jittered clocks catch those only where the
 * jitter adds to them. */
static void t_ext_slow_held(void)
{
    double grid;
    float low;
    jt_t j;
    cur = "ext-slow-held";
    reset();
    S.clock = SEQ_CLK_RECEIVE;
    seq_ext_clock(&S);
    grid = 44100.0 * 60.0 / (127.0 * 24.0) - 128.0;
    start();
    jt_init(&j);
    ext_feed(127.0, 8.0, 0.0, &grid, &j, 1e30);      /* (locked and settled; nothing measured) */
    CHECK(S.ext == 1 && S.ext_lock == 2);
    low = (float)(127.0 * 0.996);
    S.ext_held = low;
    jt_init(&j);
    ext_feed(127.0, 6.0, 0.0, &grid, &j, (double)now + 44100.0);
    printf("  ext-slow-held: held 0.4 %% low (%.2f), then %.2f..%.2f, %d steps, error %.3f %%, unlocked %d\n",
           (double)low, (double)j.lo, (double)j.hi, j.steps, j.err * 100.0, j.unl);
    CHECK(j.n > 0 && j.unl == 0 && j.steps == 0 && j.err <= 0.002 && j.lo != low);
    printf("ok %s\n", cur);
}

/* A host's loop seek can deliver Stop, SPP and Continue before one audio update (upstream 6d792ff): a later
 * Continue / Start survives the Stop's deferred clean-up; a Stop last wins */
static void t_transport_batch(void)
{
    cur = "transport-batch";
    reset();
    S.clock = SEQ_CLK_RECEIVE;
    note(0, 0, 60, 100);
    start();
    CHECK(S.playing);
    seq_stop(&S); seq_continue(&S);
    seq_advance(&S, 0, &sink);
    CHECK(S.playing);
    seq_continue(&S); seq_stop(&S);
    seq_advance(&S, 0, &sink);
    CHECK(!S.playing);
    seq_stop(&S); seq_start(&S, 1);
    seq_advance(&S, 0, &sink);
    CHECK(S.playing);
    seq_start(&S, 1); seq_stop(&S);
    seq_advance(&S, 0, &sink);
    CHECK(!S.playing);
    seq_continue(&S); seq_stop(&S); seq_continue(&S);
    seq_advance(&S, 0, &sink);
    CHECK(S.playing);
    stop();
    CHECK(!S.playing);
    seq_continue(&S); seq_advance(&S, 0, &sink);
    CHECK(S.playing);
    printf("ok %s\n", cur);
}

/* up U14a (upstream c3c3abc): a held FM-1 key's MIDI note ends with the note its press sent, whatever the conductor plays
 * now: at its release, at ALL NOTES OFF (keys_all_off) and at a player change (players_follow_par). heard[] keeps the
 * press's note by note & 31 (the known limit: two keys held 32+ semitones apart share a slot, last case) */
static int midi_hung(int ch)          /* MIDI notes on channel ch whose on has no off after it */
{
    int on[128] = {0}, i, n = 0;
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_MIDI && (ev[i].a & 0xF0) != 0xF0 && (ev[i].a & 15) == ch) {
            if ((ev[i].a & 0xF0) == 0x90 && ev[i].c)
                on[ev[i].b & 127] = 1;
            else if ((ev[i].a & 0xF0) == 0x80 || (ev[i].a & 0xF0) == 0x90)
                on[ev[i].b & 127] = 0;
        }
    for (i = 0; i < 128; i++)
        n += on[i];
    return n;
}
static int midi_on_note(int ch, int k)   /* the k-th MIDI note on's note on channel ch (from 0), -1 none */
{
    int i;
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_MIDI && (ev[i].a & 0xF0) == 0x90 && (ev[i].a & 15) == ch && ev[i].c && !k--)
            return ev[i].b;
    return -1;
}
static void hk_setup(int chord)       /* T1 direct keys, MIDI out on channel 1, following the conductor (diatonic) */
{
    reset();
    S.send_notes = 1;
    par[0][TP_CHAN] = 1;
    par[0][TP_BRAIN] = 1;
    seq_brain_key(&S, chord, 1);
    run(10);
}
static void hk_chord(int from, int to)
{
    seq_brain_key(&S, from, 0);
    seq_brain_key(&S, to, 1);
    run(10);
}
static void t_heldkeys_conductor(void)
{
    int a, b;
    cur = "heldkeys-conductor";
    /* A: the chord moves while a key is held, then the key goes */
    hk_setup(60);
    seq_key(&S, 0, 62, 1, 100);
    run(10);
    hk_chord(60, 64);                 /* +2 degrees now: the key would play another note */
    seq_key(&S, 0, 62, 0, 0);
    run(10);
    CHECK(midi_hung(0) == 0);
    /* (the control: the chord change does move the key's note, so A is a real case) */
    hk_setup(64);
    seq_key(&S, 0, 62, 1, 100);
    run(10);
    b = midi_on_note(0, 0);
    hk_setup(60);
    seq_key(&S, 0, 62, 1, 100);
    run(10);
    a = midi_on_note(0, 0);
    CHECK(a > 0 && b > 0 && a != b);
    /* B: the chord moves, then ALL NOTES OFF's keys_all_off */
    hk_setup(60);
    seq_key(&S, 0, 62, 1, 100);
    run(10);
    hk_chord(60, 64);
    seq_key_all_off(&S, 0);
    run(10);
    CHECK(midi_hung(0) == 0);
    /* B2: pressed under the other chord, the chord moves back, then keys_all_off */
    hk_setup(64);
    seq_key(&S, 0, 62, 1, 100);
    run(10);
    hk_chord(64, 60);
    seq_key_all_off(&S, 0);
    run(10);
    CHECK(midi_hung(0) == 0);
    /* P: the chord moves, then another player (the arp) is picked with the key down */
    hk_setup(60);
    seq_key(&S, 0, 62, 1, 100);
    run(10);
    hk_chord(60, 64);
    par[0][TP_PLAYER] = PL_ARP;
    run(10);
    CHECK(midi_hung(0) == 0);
    /* P2: pressed under the other chord (its note shifted), the chord moves back, then the arp is picked (B and P press
     * under C, where the key plays itself: those passed before the fix too, B2 and P2 did not) */
    hk_setup(64);
    seq_key(&S, 0, 62, 1, 100);
    run(10);
    hk_chord(64, 60);
    par[0][TP_PLAYER] = PL_ARP;
    run(10);
    CHECK(midi_hung(0) == 0);
    /* N: no chord change, two keys held: each its own off, as before */
    hk_setup(60);
    seq_key(&S, 0, 60, 1, 100);
    seq_key(&S, 0, 64, 1, 100);
    run(10);
    seq_key(&S, 0, 64, 0, 0);
    seq_key(&S, 0, 60, 0, 0);
    run(10);
    CHECK(midi_hung(0) == 0 && count(E_OFF, 0) == 2);
    /* K: the KNOWN LIMIT (upstream's design, kept): keys 32 semitones apart held together share heard[note & 31] (the
     * keyboard's octave moved with a key down). The voices still end by their tags; the first key's MIDI off goes out for
     * the second key's note, so the first's MIDI note stays on. Pinned so a change to it is seen */
    reset();
    S.send_notes = 1;
    par[0][TP_CHAN] = 1;
    seq_key(&S, 0, 40, 1, 100);
    run(10);
    seq_key(&S, 0, 72, 1, 100);
    run(10);
    seq_key(&S, 0, 40, 0, 0);
    seq_key(&S, 0, 72, 0, 0);
    run(10);
    CHECK(count(E_OFF, 0) == 2 && midi_hung(0) == 1);
    /* Q: a quiet key (from MIDI in) never writes heard[]: FM-1 key 62 held on T1 under a shifted chord, a MIDI-in key on
     * T2 sharing its slot (30, 94 = 62 & 31) goes down and up, the chord moves back, then the FM-1 key goes: its own
     * MIDI note must end (a MIDI-in press writing heard[] would overwrite the FM-1 key's note: hung 1, review I1) */
    for (a = 30; a <= 94; a += 64) {
        hk_setup(64);
        par[1][TP_CHAN] = 2;
        seq_key(&S, 0, 62, 1, 100);
        run(10);
        seq_key_midi(&S, 1, a, 1, 100);
        run(10);
        seq_key_midi(&S, 1, a, 0, 0);
        run(10);
        hk_chord(64, 60);
        seq_key(&S, 0, 62, 0, 0);
        run(10);
        CHECK(midi_hung(0) == 0);
    }
    /* Q2: a quiet key never reads heard[]: FM-1 key 62 held on T1 under a shifted chord (its MIDI note on), a MIDI-in
     * key on T1 sharing its slot goes down and up: the FM-1 key's MIDI note stays on until its own release (a MIDI-in
     * release reading heard[] would send the off for the FM-1 key's note: review I1) */
    for (a = 30; a <= 94; a += 64) {
        hk_setup(64);
        seq_key(&S, 0, 62, 1, 100);
        run(10);
        b = midi_hung(0);
        seq_key_midi(&S, 0, a, 1, 100);
        run(10);
        seq_key_midi(&S, 0, a, 0, 0);
        run(10);
        CHECK(b == 1 && midi_hung(0) == 1);
        seq_key(&S, 0, 62, 0, 0);
        run(10);
        CHECK(midi_hung(0) == 0);
    }
}
static void t_midi_out(void)
{
    int i, clocks = 0, starts = 0, ons = 0;
    cur = "midi-out";
    reset();
    S.clock = SEQ_CLK_SEND;
    S.send_notes = 1;
    par[2][TP_CHAN] = 1;              /* MIDI OUT on; the note goes out on the track's own channel (2 for T3) */
    note(2, 0, 60, 100);
    start();
    run_blocks(4 * L16 + 1);          /* (the clock waits for a stretch's end: at most a block late, never early) */
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_MIDI) {
            clocks += ev[i].a == 0xF8;
            starts += ev[i].a == 0xFA;
            ons += ev[i].a == 0x92 && ev[i].b == 60;
        }
    CHECK(clocks >= 24 && clocks <= 25 && starts == 1 && ons == 1);
    CHECK(nth(E_MIDI, -1, 3)->t >= 918 && nth(E_MIDI, -1, 3)->t < 918 + 256);   /* start, note on, clock, clock at
                                                                                * 1/24 of a quarter (by a block) */
    stop();
    CHECK(ev[nev - 1].kind == E_MIDI && ev[nev - 1].a == 0xFC);
    {                                             /* a kit's hit: its GM note, the off at its step's end (not at once) */
        uint32_t on_t = 0, off_t = 0;
        reset();
        S.send_notes = 1;
        par[3][TP_ENGINE] = EG_DRUMLINE;
        par[3][TP_CHAN] = 1;                      /* MIDI OUT on; the note goes out on T4's own channel (3) */
        note(3, 0, 1, 100);                       /* the kick */
        start();
        run(L16 + 10u);
        for (i = 0; i < nev; i++)
            if (ev[i].kind == E_MIDI && ev[i].b == 36) {
                if (ev[i].a == 0x93 && !on_t)
                    on_t = ev[i].t + 1u;
                if (ev[i].a == 0x83 && !off_t)
                    off_t = ev[i].t + 1u;
            }
        CHECK(on_t && off_t && off_t > on_t + L16 / 4u);
    }
    {                                             /* a note still on when the same note comes again: off, then on (never
                                                   * two ons, the first's off ending the second) */
        int last = 0, twice = 0, offs = 0;
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        note(0, 0, 60, 100);
        st(0, 0)->len = 8;                        /* two steps long */
        note(0, 1, 60, 100);
        start();
        run(4u * L16);
        for (i = 0; i < nev; i++)
            if (ev[i].kind == E_MIDI && ev[i].b == 60 && (ev[i].a & 0xF0) != 0xF0) {
                int on = (ev[i].a & 0xF0) == 0x90;
                twice |= on && last == 1;
                offs += !on;
                last = on ? 1 : 2;
            }
        CHECK(!twice && offs >= 2);
    }
    {                                             /* MIDI OUT off (TP_CHAN 0): no note out at all */
        int any = 0;
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 0;
        note(0, 0, 60, 100);
        start();
        run(2u * L16);
        for (i = 0; i < nev; i++)
            any |= ev[i].kind == E_MIDI && (ev[i].a & 0xF0) == 0x90;
        CHECK(!any);
    }
    {                                             /* a key from MIDI in plays (and records) but nothing of it goes back
                                                   * out: its note, or what its arp makes of it; the FM-1's own key
                                                   * does, and the arp it drives */
        int ons = 0, offs = 0;
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        seq_key_midi(&S, 0, 60, 1, 100);
        run(100);
        seq_key_midi(&S, 0, 60, 0, 0);
        run(100);
        CHECK(count(E_ON, 0) == 1 && count(E_OFF, 0) == 1 && count(E_MIDI, -1) == 0);
        seq_key(&S, 0, 62, 1, 100);
        run(100);
        seq_key(&S, 0, 62, 0, 0);
        run(100);
        for (i = 0; i < nev; i++)
            if (ev[i].kind == E_MIDI && ev[i].b == 62) {
                ons += ev[i].a == 0x90;
                offs += ev[i].a == 0x80;
            }
        CHECK(ons == 1 && offs == 1);
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        par[0][TP_PLAYER] = PL_ARP;
        par[0][TP_P1] = 6;
        par[0][TP_P3] = 1;
        seq_key_midi(&S, 0, 60, 1, 100);
        seq_key_midi(&S, 0, 64, 1, 100);
        run(4 * L16);
        CHECK(count(E_ON, 0) >= 3 && count(E_MIDI, -1) == 0);
        seq_key(&S, 0, 67, 1, 100);   /* the FM-1's own key joins: the arp is its playing now, out it goes */
        run(4 * L16);
        ons = 0;
        for (i = 0; i < nev; i++)
            ons += ev[i].kind == E_MIDI && ev[i].a == 0x90;
        CHECK(ons >= 3);
        seq_key(&S, 0, 60, 0, 0);
        seq_key(&S, 0, 64, 0, 0);
        seq_key(&S, 0, 67, 0, 0);
        run(2 * L16);
        CHECK(midi_n(0x90) == midi_n(0x80));
    }
    {                                             /* hold, and the strum rolled (roll > 0), from MIDI in: quiet; the
                                                   * FM-1's own key turns them back on, every on with its off */
        static const uint8_t chord[3] = {60, 64, 67};
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        par[0][TP_PLAYER] = PL_HOLD;
        seq_key_midi(&S, 0, 60, 1, 100);
        seq_key_midi(&S, 0, 60, 0, 0);
        run(100);
        CHECK(count(E_ON, 0) == 1 && count(E_MIDI, -1) == 0);
        seq_key(&S, 0, 62, 1, 100);
        seq_key(&S, 0, 62, 0, 0);
        run(100);
        CHECK(midi_n(0x90) == 1);
        seq_key_all_off(&S, 0);
        run(100);
        CHECK(midi_n(0x80) == 1);
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        par[0][TP_PLAYER] = PL_STRUM;
        par[0][TP_P1] = 20;                       /* rolled */
        seq_maestro_record(&S, 0, chord, 3);
        seq_key_midi(&S, 0, 62, 1, 100);
        run(2 * L16);
        seq_key_midi(&S, 0, 62, 0, 0);
        run(100);
        CHECK(count(E_ON, 0) == 3 && count(E_MIDI, -1) == 0);
        seq_key(&S, 0, 64, 1, 100);
        run(2 * L16);
        seq_key(&S, 0, 64, 0, 0);
        run(100);
        CHECK(midi_n(0x90) == 3 && midi_n(0x80) == 3);
    }
    for (int order = 0; order < 2; order++) {     /* MIDI in and the FM-1's key on one note, either way round: the one
                                                   * on out has its one off */
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        if (order)
            seq_key_midi(&S, 0, 60, 1, 100);
        seq_key(&S, 0, 60, 1, 100);
        if (!order)
            seq_key_midi(&S, 0, 60, 1, 100);
        run(100);
        if (order)
            seq_key(&S, 0, 60, 0, 0);
        seq_key_midi(&S, 0, 60, 0, 0);
        if (!order)
            seq_key(&S, 0, 60, 0, 0);
        run(100);
        CHECK(midi_n(0x90) == 1 && midi_n(0x80) == 1);
    }
    {                                             /* a key held while a step plays its note: two ons out, two offs (an
                                                   * off before the second on, so the receiver hears both) */
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        note(0, 0, 60, 100);
        seq_key(&S, 0, 60, 1, 100);
        run(100);
        start();
        run(L16 / 2);
        seq_key(&S, 0, 60, 0, 0);
        run(2u * L16);
        stop();
        CHECK(midi_n(0x90) == 2 && midi_n(0x80) == 2);
    }
    {                                             /* a kit key held when the keys let go (another track selected): its
                                                   * GM note's off goes out with it */
        reset();
        S.send_notes = 1;
        par[0][TP_ENGINE] = EG_DRUMLINE;
        par[0][TP_CHAN] = 1;
        seq_key(&S, 0, 1, 1, 100);                /* the kick: GM 36 */
        run(100);
        seq_key_all_off(&S, 0);
        run(100);
        seq_key(&S, 0, 1, 0, 0);
        run(100);
        CHECK(midi_n(0x90) == 1 && midi_n(0x80) == 1);
    }
    {                                             /* ALL NOTES OFF: every note still on out there gets its off, even one
                                                   * nothing else remembers (hold keeps sixteen: the seventeenth) */
        reset();
        S.send_notes = 1;
        par[0][TP_CHAN] = 1;
        par[0][TP_PLAYER] = PL_HOLD;
        for (i = 0; i < 17; i++)
            seq_key(&S, 0, 40 + i, 1, 100);
        run(100);
        for (i = 0; i < 17; i++)
            seq_key(&S, 0, 40 + i, 0, 0);
        run(100);
        CHECK(midi_n(0x90) == 17 && midi_n(0x80) == 0);
        seq_key_all_off(&S, 0);
        seq_midi_notes_off(&S);
        run(100);
        CHECK(midi_n(0x80) == 17);
        seq_midi_notes_off(&S);                   /* (once only) */
        run(100);
        CHECK(midi_n(0x80) == 17);
    }
    printf("ok %s\n", cur);
}

static void t_count_in(void)
{
    cur = "count-in";
    reset();
    note(0, 0, 60, 100);
    S.rec = 1;
    S.metronome = 1;
    S.count_in = 1;
    start();
    run(17 * L16);
    CHECK(count(E_METRO, -1) >= 5 && nth(E_METRO, -1, 0)->t == 0 && nth(E_METRO, -1, 0)->a == 1 &&
          near(nth(E_METRO, -1, 1)->t, 4 * L16 + 2, 2) && nth(E_METRO, -1, 1)->a == 0);
    CHECK(count(E_ON, 0) == 1 && near(on_n(0)->t, 16 * L16 + 8, 1) && S.count_in == 0 && S.rec == 1);
    /* keys in the count-in: the last half step before the downbeat lands on step 1, sounding once; earlier ones
     * are only heard */
    reset();
    S.rec = 1;
    S.count_in = 1;
    start();
    run_to(16 * L16 - L16 * 3 / 10);
    seq_key(&S, 0, 60, 1, 99);
    run(10);
    seq_key(&S, 0, 60, 0, 0);
    run_to(16 * L16 + L16);
    CHECK(S.count_in == 0 && st(0, 0)->note[0] == 60 && st(0, 0)->vel == 99);
    CHECK(count(E_ON, 0) == 1);
    reset();
    S.rec = 1;
    S.count_in = 1;
    start();
    run_to(16 * L16 - L16 * 7 / 10);
    seq_key(&S, 0, 60, 1, 99);
    seq_key(&S, 0, 60, 0, 0);
    run_to(16 * L16 + L16);
    CHECK(st(0, 0)->note[0] == 0 && count(E_ON, 0) == 1);
    reset();
    S.rec = 1;
    S.count_in = 2;
    start();
    run_to(16 * L16 - L16 * 3 / 10);
    seq_key(&S, 0, 60, 1, 99);
    seq_key(&S, 0, 60, 0, 0);
    run_to(32 * L16 + L16);
    CHECK(st(0, 0)->note[0] == 0);
    /* a kit key, and the second pass plays it */
    reset();
    par[0][TP_ENGINE] = EG_DRUMLINE;
    S.rec = 1;
    S.count_in = 1;
    start();
    run_to(16 * L16 - L16 * 2 / 10);
    seq_key(&S, 0, 3, 1, 99);
    run_to(16 * L16 + L16);
    CHECK(kit_mask(st(0, 0)) == 1u << 2 && count(E_DRUM, 0) == 1);
    run_to(32 * L16 + L16);
    CHECK(count(E_DRUM, 0) == 2);
    /* the metronome off while playing without rec */
    reset();
    S.metronome = 1;
    start();
    run(16 * L16);
    CHECK(count(E_METRO, -1) == 0);
    printf("ok %s\n", cur);
}

static void t_aux_tracks(void)
{
    cur = "aux-tracks";
    reset();
    note(0, 0, 60, 100);
    note(0, 1, 60, 100);
    P.pat[AUX_PUNCH][0].st[1].note[0] = 1 + PX_MEL + PX_MUTE;   /* the melodic duck on step 2, a step long */
    P.pat[AUX_PUNCH][0].st[1].vel = 100;
    P.pat[AUX_PUNCH][0].st[1].len = 4;
    start();
    run(3 * L16);
    CHECK(count(E_ON, 0) == 1);       /* step 2 muted by the sequenced FX */
    CHECK(nth(E_PUNCH, -1, 0) && nth(E_PUNCH, -1, 0)->b == 1);
    /* ten sequenced tracks (1-8, the conductor, the throws), then the two FX tracks: no tape */
    CHECK(NSEQT == 10 && AUX_PUNCH == NSEQT - 1 && AUX_FX1 == NSEQT && AUX_FX2 == NSEQT + 1 && AUX_WEAVE == NSEQT + 2 && NALLTRK == 13);
    printf("ok %s\n", cur);
}

static void t_pattern_helpers(void)
{
    step_t s;
    int a, b;
    cur = "pattern-helpers";
    reset();
    memset(&s, 0, sizeof s);
    CHECK(step_empty(&s));
    step_toggle_note(&s, 60);
    step_toggle_note(&s, 64);
    CHECK(!step_empty(&s) && s.note[0] == 60 && s.note[1] == 64 && s.vel == 100);
    step_toggle_note(&s, 60);
    CHECK(s.note[0] == 64 && s.note[1] == 0);
    cond_ab(0, &a, &b);
    CHECK(a == 1 && b == 2);
    cond_ab(2, &a, &b);
    CHECK(a == 1 && b == 3);
    cond_ab(COND_NAB - 1, &a, &b);
    CHECK(a == 8 && b == 8);
    CHECK(P.pat[AUX_BRAIN][0].scale == TS_4 && P.pat[0][0].len == 16 && P.scene[0].used);
    printf("ok %s\n", cur);
}

/* phase: a track's position comes from the time since its step 1, so a scale or length change while it plays
 * lands where it would be had it always run so; PLAY after STOP starts every track from step 1 */
static ev_t *step_after(int trk, uint32_t t0)
{
    for (int i = 0; i < nev; i++)
        if (ev[i].kind == E_STEP && ev[i].trk == trk && ev[i].t >= t0)
            return &ev[i];
    return 0;
}
#define T16(n) ((uint32_t)(n) * 11025u / 2u)   /* n sixteenths at 120 BPM, exactly */
static void t_phase(void)
{
    ev_t *e;
    uint32_t t0;
    cur = "phase";
    reset();
    for (int i = 0; i < 16; i++)
        note(0, i, 60, 100), note(1, i, 62, 100);
    start();
    run_to(5 * L16 + 100);                       /* step 6 (index 5) is playing */
    P.pat[0][0].scale = TS_2;                    /* two sixteenths a step from now */
    t0 = now;
    run(4 * L16);
    e = step_after(0, t0);                       /* on its new grid: at 6 sixteenths, index 3 */
    CHECK(e && near(e->t, T16(6), 3) && e->a == 3);
    P.pat[0][0].scale = TS_4;                    /* a beat a step, set between two of its steps (at ~9.x) */
    run_to(9 * L16 + 2000);
    t0 = now;
    run(6 * L16);
    e = step_after(0, t0);
    CHECK(e && near(e->t, T16(12), 3) && e->a == 3);
    P.pat[0][0].scale = TS_1;                    /* back to a sixteenth a step, at ~15.4: the next sixteenth */
    t0 = now;
    run(2 * L16);
    e = step_after(0, t0);
    CHECK(e && near(e->t, T16(16), 3) && e->a == 0);
    e = step_after(1, t0);                       /* the other track never moved: with it */
    CHECK(e && near(e->t, T16(16), 3) && e->a == 0);
    run_to(T16(17) + 2500);
    P.pat[0][0].len = 12;                        /* a shorter pattern at ~17.5: at 18, where 12 steps would be */
    t0 = now;
    run(2 * L16);
    e = step_after(0, t0);
    CHECK(e && near(e->t, T16(18), 3) && e->a == 18 % 12);
    /* stop, start: from step 1 */
    stop();
    nev = 0;
    start();
    run(L16 / 2);
    e = step_after(0, 0);
    CHECK(e && e->a == 0);
    e = step_after(1, 0);
    CHECK(e && e->a == 0);
    printf("ok %s\n", cur);
}

/* a pattern cued on a track switches at the next bar line (16 sixteenths), even when track 1's pattern is
 * longer (its span is the "bar" for scenes and the song) */
static void t_cue_bar(void)
{
    ev_t *e;
    cur = "cue-bar";
    reset();
    P.pat[0][0].len = 64;                        /* track 1: four bars */
    for (int i = 0; i < 16; i++)
        note(1, i, 60, 100);
    P.pat[1][1].st[0].note[0] = 72, P.pat[1][1].st[0].vel = 100;   /* track 2, pattern 2: one note on step 1 */
    start();
    run_to(T16(5) + 100);
    seq_cue_pattern(&S, 1, 1);
    run_to(T16(15) + 100);
    CHECK(S.ppat[1] == 0 && S.pcue[1] == 1);     /* still waiting */
    run_to(T16(16) + 100);
    CHECK(S.ppat[1] == 1 && S.pcue[1] == 0xFF);  /* switched at the bar line, from its step 1 */
    e = step_after(1, T16(16) - 10);
    CHECK(e && near(e->t, T16(16), 3) && e->a == 0);
    printf("ok %s\n", cur);
}

/* a scene cued while playing starts at the next bar line, or (cued to the end) when track 1's pattern ends; the
 * scene playing cued takes the cue off; seq_cue_left counts the sixteenths before it */
static void t_cue_scene(void)
{
    cur = "cue-scene";
    reset();
    P.pat[0][0].len = 32;                        /* track 1: two bars, in both scenes */
    P.pat[0][1].len = 32;
    note(0, 0, 60, 100);
    P.pat[0][1].st[0].note[0] = 72, P.pat[0][1].st[0].vel = 100;
    P.scene[1].used = 1;
    P.scene[1].pat[0] = 1;
    P.scene[2].used = 1;
    P.scene[2].pat[0] = 1;
    start();
    run_to(T16(5) + 100);
    CHECK(seq_cue_left(&S) == -1);
    seq_cue_scene(&S, 1, 0);                     /* at the bar */
    CHECK(seq_cue_left(&S) == 10);               /* sixteenths 6..15 before the bar line's */
    run_to(T16(15) + 100);
    CHECK(S.scene == 0 && S.cue == 1 && seq_cue_left(&S) == 0);
    run_to(T16(16) + 100);
    CHECK(S.scene == 1 && S.cue == 0xFF && S.ppat[0] == 1 && seq_cue_left(&S) == -1);
    CHECK(near(on_n(1)->t, T16(16), 3) && on_n(1)->a == 72);    /* track 1 from step 1, on the bar line */
    /* to the end: track 1's pattern, 32 steps from the bar line */
    seq_cue_scene(&S, 0, 1);
    run_to(T16(20) + 100);
    CHECK(S.cue == 0 && seq_cue_left(&S) == 27);
    run_to(T16(32) + 100);
    CHECK(S.scene == 1 && S.cue == 0);           /* the bar line passes: still waiting */
    run_to(T16(48) + 100);
    CHECK(S.scene == 0 && S.cue == 0xFF);        /* track 1's end */
    /* the scene playing: the cue is off */
    seq_cue_scene(&S, 2, 0);
    seq_cue_scene(&S, 0, 0);
    CHECK(S.cue == 0xFF);
    run_to(T16(64) + 100);
    CHECK(S.scene == 0);
    printf("ok %s\n", cur);
}


/* ---------------------------------------------------------------- a kit's hits: each sound its own chance and
 * tricks (LANE_HIT0 lanes into P.hit[]); the sounds without their own play by the step's, together */
static int nhit_used;
static void hit_set(int trk, int step, int sound, int cond, int comp, int cval, int comp2, int cval2)
{
    int ln = lane_alloc(P.lane, trk, 0, (int)(LANE_HIT0 + (unsigned)(sound - 1)));
    hit_t *h = &P.hit[nhit_used];
    h->cond = (uint8_t)cond;
    h->comp = (uint8_t)comp;
    h->cval = (uint8_t)cval;
    h->comp2 = (uint8_t)comp2;
    h->cval2 = (uint8_t)cval2;
    P.lane[ln].val[step] = (uint8_t)nhit_used++;
}
static int hits_of(int sound, uint32_t from, uint32_t to)   /* track 1's drum hits of sound (1..) in [from, to) */
{
    int i, n = 0;
    for (i = 0; i < nev; i++)
        n += ev[i].kind == E_DRUM && ev[i].trk == 0 && ev[i].a == sound - 1 && ev[i].t >= from && ev[i].t < to;
    return n;
}
static ev_t *hit_n(int sound, int k)
{
    int i;
    for (i = 0; i < nev; i++)
        if (ev[i].kind == E_DRUM && ev[i].trk == 0 && ev[i].a == sound - 1 && k-- == 0)
            return &ev[i];
    return 0;
}
static void kit_reset(void)
{
    reset();
    nhit_used = 0;
    par[0][TP_ENGINE] = EG_DRUMLINE;
}

static void t_hit_cond(void)
{
    int i, together = 1;
    cur = "hit cond";
    kit_reset();
    P.pat[0][0].len = 1;
    note(0, 0, 1, 100);                           /* the kick on 1:2, the hat always */
    note(0, 0, 3, 100);
    hit_set(0, 0, 1, COND_AB + 0, 0, 0, 0, 0);
    start();
    run(8 * L16 - L16 / 2);
    CHECK(hits_of(1, 0, ~0u) == 4 && hits_of(3, 0, ~0u) == 8);
    CHECK(near(hit_n(1, 1)->t, 2 * L16, 2));
    /* a chance on the hat alone, the kick plain: the kick every pass, the hat about half */
    stop();
    kit_reset();
    P.pat[0][0].len = 1;
    note(0, 0, 1, 100);
    note(0, 0, 3, 100);
    hit_set(0, 0, 3, 50, 0, 0, 0, 0);
    start();
    run(400 * L16);
    CHECK(hits_of(1, 0, ~0u) >= 399 && hits_of(3, 0, ~0u) > 150 && hits_of(3, 0, ~0u) < 250);
    /* the step's own chance (no hit of its own): its sounds together, as before */
    stop();
    kit_reset();
    P.pat[0][0].len = 1;
    note(0, 0, 1, 100);
    note(0, 0, 3, 100);
    st(0, 0)->cond = 50;
    start();
    run(400 * L16);
    CHECK(hits_of(1, 0, ~0u) > 150 && hits_of(1, 0, ~0u) < 250);
    for (i = 0; i < 400; i++)
        together &= hits_of(1, (uint32_t)i * L16 + L16 / 2, (uint32_t)(i + 1) * L16 + L16 / 2) ==
                    hits_of(3, (uint32_t)i * L16 + L16 / 2, (uint32_t)(i + 1) * L16 + L16 / 2);
    CHECK(together);
    /* a sound with its own beside the step's chance: the step's leaves it alone */
    stop();
    kit_reset();
    P.pat[0][0].len = 1;
    note(0, 0, 1, 100);
    note(0, 0, 3, 100);
    st(0, 0)->cond = COND_AB + 1;                 /* 2:2: the hat on the second of two */
    hit_set(0, 0, 1, COND_AB + 0, 0, 0, 0, 0);    /* the kick on the first */
    start();
    run(8 * L16 - L16 / 2);
    CHECK(hits_of(1, 0, ~0u) == 4 && hits_of(3, 0, ~0u) == 4 && hit_n(1, 0)->t < 4 && near(hit_n(3, 0)->t, L16, 2));
    /* a skip trigger of its own */
    stop();
    kit_reset();
    P.pat[0][0].len = 1;
    note(0, 0, 1, 100);
    note(0, 0, 3, 100);
    hit_set(0, 0, 3, 0, SC_SKIP, SK_VAL(2, 0), 0, 0);   /* the hat every third pass */
    start();
    run(9 * L16 - L16 / 2);
    CHECK(hits_of(1, 0, ~0u) == 9 && hits_of(3, 0, ~0u) == 3 && near(hit_n(3, 0)->t, 2 * L16 + 1, 2));
    printf("ok %s\n", cur);
}

static void t_hit_flam(void)                      /* the snare flams, the kick beside it hits once, on the step */
{
    cur = "hit flam";
    kit_reset();
    note(0, 0, 1, 100);
    note(0, 0, 2, 100);
    hit_set(0, 0, 2, 0, SC_FLAM, 3, 0, 0);        /* 4/32 of a step */
    start();
    run(L16 - L16 / 4);
    CHECK(hits_of(1, 0, ~0u) == 1 && hit_n(1, 0)->t < 4 && hit_n(1, 0)->b == 100);
    CHECK(hits_of(2, 0, ~0u) == 2 && hit_n(2, 0)->t < 4 && hit_n(2, 0)->b == 55);
    CHECK(near(hit_n(2, 1)->t, L16 / 8, 2) && hit_n(2, 1)->b == 100);
    printf("ok %s\n", cur);
}

static void t_hit_multiply(void)                  /* the hat in four, the snare flams, the kick once: on one step */
{
    cur = "hit multiply";
    kit_reset();
    note(0, 0, 1, 100);
    note(0, 0, 2, 100);
    note(0, 0, 3, 100);
    hit_set(0, 0, 3, 0, SC_MULTIPLY, 3, 0, 0);
    hit_set(0, 0, 2, 0, SC_FLAM, 3, 0, 0);
    note(0, 1, 3, 100);                           /* the next step's hat: once */
    start();
    run(2 * L16 - L16 / 4);
    CHECK(hits_of(1, 0, ~0u) == 1 && hits_of(2, 0, ~0u) == 2);
    CHECK(hits_of(3, 0, L16 - 4) == 4 && hits_of(3, L16 - 4, ~0u) == 1);
    CHECK(near(hit_n(3, 1)->t, L16 / 4, 2) && near(hit_n(3, 2)->t, L16 / 2, 2) && near(hit_n(3, 3)->t, 3 * L16 / 4, 2));
    CHECK(near(hit_n(2, 1)->t, L16 / 8, 2));
    printf("ok %s\n", cur);
}

static void t_hit_pulse(void)                     /* the kick's own pulse: it repeats, the hat on the step does not */
{
    cur = "hit pulse";
    kit_reset();
    note(0, 0, 1, 100);
    note(0, 0, 3, 80);
    hit_set(0, 0, 1, 0, SC_PULSE, 1, 0, 0);       /* three: steps 1-3 */
    note(0, 1, 2, 90);                            /* a snare on step 2: plays */
    note(0, 2, 1, 100);                           /* a kick on step 3: covered, the pulse's stands for it */
    note(0, 4, 1, 100);                           /* and on 5: where it was */
    start();
    run(5 * L16 + 10);
    CHECK(hits_of(1, 0, ~0u) == 4 && hits_of(3, 0, ~0u) == 1 && hits_of(2, 0, ~0u) == 1);
    CHECK(near(hit_n(1, 1)->t, L16, 2) && near(hit_n(1, 2)->t, 2 * L16 + 1, 2) && near(hit_n(1, 3)->t, 4 * L16 + 2, 2));
    /* a hold of its own: the kick's gate over the steps it covers, the hat's its own */
    stop();
    kit_reset();
    note(0, 0, 1, 100);
    note(0, 0, 3, 100);
    hit_set(0, 0, 1, 0, SC_HOLD, 1, 0, 0);
    note(0, 1, 1, 100);                           /* covered */
    start();
    run(4 * L16);
    CHECK(hits_of(1, 0, ~0u) == 1 && hits_of(3, 0, ~0u) == 1);
    printf("ok %s\n", cur);
}

static void t_hit_velocity(void)                  /* a velocity trick on the kick alone */
{
    cur = "hit velocity";
    kit_reset();
    note(0, 0, 1, 100);
    note(0, 0, 3, 100);
    hit_set(0, 0, 1, 0, SC_VELOCITY, 0, 0, 0);    /* 4 */
    start();
    run(L16 / 2);
    CHECK(hit_n(1, 0)->b == 4 && hit_n(3, 0)->b == 100);
    /* the jump on a hit: when the hit plays (its 1:2), the track jumps */
    stop();
    kit_reset();
    P.pat[0][0].len = 4;
    note(0, 0, 3, 100);
    note(0, 1, 1, 100);
    note(0, 1, 3, 100);
    note(0, 2, 3, 100);
    note(0, 3, 3, 100);
    hit_set(0, 1, 1, COND_AB + 0, SC_JUMP, 5, 0, 0);   /* the kick on step 2 jumps back, on the first of two passes */
    start();
    run(10 * L16 - L16 / 2);
    /* steps 1 2 (jump) 1 2 (no: pass 2) 3 4 | 1 2 (pass 3: jump) 1 2 = kicks on 2 at steps 0..9: the first, the third */
    CHECK(hits_of(1, 0, ~0u) == 2 && hits_of(3, 0, ~0u) == 10);
    printf("ok %s\n", cur);
}

static void t_hit_rec(void)                       /* a sound recorded back onto a step: none of its old settings there */
{
    int lh, lv;
    cur = "hit rec";
    kit_reset();
    P.pat[0][0].len = 4;
    note(0, 0, 3, 100);                           /* the hat on step 1; the kick taken off it, its flam and velocity left */
    hit_set(0, 0, 1, 0, SC_FLAM, 3, 0, 0);
    lh = lane_find(P.lane, 0, 0, (int)LANE_HIT0);
    lv = lane_alloc(P.lane, 0, 0, (int)LANE_VEL0);
    P.lane[lv].val[0] = 30;
    hit_set(0, 0, 2, 0, SC_FLAM, 3, 0, 0);        /* the snare's (not on the step either), left alone */
    S.rec = 1;
    start();
    run(4 * L16 + 50);                            /* step 1 again, just past */
    seq_key(&S, 0, 1, 1, 90);
    run(10);
    seq_key(&S, 0, 1, 0, 0);
    run(10);
    CHECK(kit_has(st(0, 0), 1) && P.lane[lh].val[0] == LOCK_NONE && P.lane[lv].val[0] == LOCK_NONE);
    CHECK(step_hit(&P, 0, 0, 0, 1) != 0);
    /* a sound already on the step keeps its own */
    hit_set(0, 0, 3, COND_AB, 0, 0, 0, 0);
    run(4 * L16 - 70);
    seq_key(&S, 0, 3, 1, 90);
    run(10);
    seq_key(&S, 0, 3, 0, 0);
    run(10);
    CHECK(step_hit(&P, 0, 0, 0, 2) && step_hit(&P, 0, 0, 0, 2)->cond == COND_AB);
    printf("ok %s\n", cur);
}

int main(void)
{
    if (getenv("SEQ_PROP_ONLY")) {      /* (sm B5 fix 4: the property test alone, with SEQ_F1=prop4: its mutants) */
        t_player_locks_f4();
        return 0;
    }
    t_pattern_helpers();
    t_phase();
    t_cue_bar();
    t_flam();
    t_cue_scene();
    t_timing();
    t_scale();
    t_groove();
    t_length();
    t_long_page();
    t_chord();
    t_pulse();
    t_pulse_kit();
    t_follow();
    t_harmony();
    t_hold();
    t_multiply();
    t_velocity();
    t_ramp();
    t_random();
    t_portamento();
    t_bend();
    t_jump();
    t_loop();
    t_jump_chance();
    t_skip();
    t_components();
    t_cond();
    t_locks();
    t_kit11();
    t_hit_cond();
    t_hit_flam();
    t_hit_multiply();
    t_hit_pulse();
    t_hit_velocity();
    t_hit_rec();
    t_scene();
    t_ghost();
    t_song();
    t_song_bars();
    t_song_end();
    t_brain();
    t_arp();
    t_maestro();
    t_player_switch();
    t_player_direct();
    t_player_all_off();
    t_stars_supersedes();
    t_gen_release();
    t_stars_emitters();
    t_stars_flam();
    t_step_players();
    t_hold_player();
    t_random_player();
    t_player_locks();
    t_player_locks_f1();
    t_player_locks_f2();
    t_player_locks_f3();
    t_player_locks_f4();
    t_player_locks_f5();
    t_player_locks_f6();
    t_punch_keys();
    t_duck();
    t_loops();
    t_echo();
    t_loop_release();
    t_fills();
    t_gone_throws();
    t_pitch_short_long();
    t_drum_off();
    t_punch_seq();
    t_record();
    t_rec_wait();
    t_rec_early();
    t_ext_clock();
    t_ext_tempo();
    t_ext_jitter();
    t_ext_jitter_grid();
    t_ext_slow_held();
    t_transport_batch();
    t_midi_out();
    t_heldkeys_conductor();
    t_count_in();
    t_aux_tracks();
    printf("all sequencer tests passed\n");
    return 0;
}
