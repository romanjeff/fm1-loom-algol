/* SPDX-License-Identifier: GPL-3.0-only */
/* Shared by the generator tests; included AFTER seq.c. Prefix tg_ avoids every name seq.c defines. */
#pragma once

#define TG_U __attribute__((unused))
/* the QUANT tg_reset gives every pattern. Stars quantizes from it (seq.c gen_stars_tick): the shipped default 100 (pattern_init)
 * unless a test needs notes at their crossing tick (the oracle tests) and defines TG_QUANT 0 before including this file */
#ifndef TG_QUANT
#define TG_QUANT 100
#endif
enum { E_ON, E_OFF, E_DRUM, E_LOCK, E_BEND, E_PUNCH, E_MIDI, E_STEP, E_SCENE, E_METRO, E_PAN, E_DOFF, E_GHOST };
typedef struct {
    int kind;
    uint32_t t;
    int trk, a, b, c;
    uint32_t tag;
} tg_ev_t;
typedef struct {                      /* one generator tick as gen_ticks saw it (GEN_TRACE) */
    int t;
    uint32_t s, adv, now;
    int32_t next;                     /* Q8 to the tick, signed, at the advance that fired it (negative = late) */
    int16_t v0, v1;
    uint8_t k;
} tg_tick_t;

#define TG_NEV 200000
#define TG_NTICK 600000
#define TG_L16 5512u                  /* a sixteenth at 120 BPM, whole samples (the exact value is 5512.5) */
static tg_ev_t tg_ev[TG_NEV];
static tg_tick_t tg_tick[TG_NTICK];
static int tg_nev, tg_ntick;
static uint32_t tg_now, tg_adv, tg_stretches;
static void (*tg_hook)(void);
static patterns_t tg_P;
static uint8_t tg_par[NALLTRK][NTP];
static seq_t tg_S;
static const char *tg_cur = "";

static void tg_fail(const char *what, int line)
{
    printf("FAIL %s (line %d): %s\n", tg_cur, line, what);
    exit(1);
}
#define TG_CHECK(c) do { if (!(c)) tg_fail(#c, __LINE__); } while (0)

static void tg_log(int kind, int trk, int a, int b, int c, uint32_t tag)
{
    tg_ev_t *e;
    if (tg_nev >= TG_NEV) {
        printf("event log full\n");
        exit(2);
    }
    e = &tg_ev[tg_nev++];
    e->kind = kind;
    e->t = tg_now;
    e->trk = trk;
    e->a = a;
    e->b = b;
    e->c = c;
    e->tag = tag;
}
static void tg_on(void *x, int trk, int note, int vel, int glide, uint32_t tag) { (void)x; tg_log(E_ON, trk, note, vel, glide, tag); }
static void tg_off(void *x, int trk, uint32_t tag) { (void)x; tg_log(E_OFF, trk, 0, 0, 0, tag); }
static void tg_drum(void *x, int trk, int sound, int vel, int pitch, int sh, int lg)
{
    (void)x;
    tg_log(E_DRUM, trk, sound, vel, pitch, (uint32_t)(sh | lg << 1));
}
static void tg_lock(void *x, int trk, int param, int val) { (void)x; tg_log(E_LOCK, trk, param, val, 0, 0); }
static void tg_bend(void *x, int trk, int cents) { (void)x; tg_log(E_BEND, trk, cents, 0, 0, 0); }
static void tg_punch(void *x, uint32_t d, uint32_t m) { (void)x; tg_log(E_PUNCH, -1, (int)d, (int)m, 0, 0); }
static void tg_midi(void *x, uint8_t st, uint8_t d1, uint8_t d2) { (void)x; tg_log(E_MIDI, -1, st, d1, d2, 0); }
static void tg_step(void *x, int trk, int step) { (void)x; tg_log(E_STEP, trk, step, 0, 0, 0); }
static void tg_scene(void *x, int sc) { (void)x; tg_log(E_SCENE, -1, sc, 0, 0, 0); }
static void tg_metro(void *x, int acc) { (void)x; tg_log(E_METRO, -1, acc, 0, 0, 0); }
static void tg_pan(void *x, int trk, int pan) { (void)x; tg_log(E_PAN, trk, pan, 0, 0, 0); }
static void tg_doff(void *x, int trk, int sound) { (void)x; tg_log(E_DOFF, trk, sound, 0, 0, 0); }
static void tg_ghost(void *x, int trk, int sound, int vel) { (void)x; tg_log(E_GHOST, trk, sound, vel, 0, 0); }
static const seq_sink_t tg_sink = {tg_on, tg_off, tg_drum, tg_lock, tg_bend, tg_punch, tg_midi, tg_step,
                                   tg_scene, tg_metro, tg_pan, tg_doff, tg_ghost, 0, 0, 0};

static void tg_trace(const seq_t *s, int t, const gtrk_t *g)
{
    tg_tick_t *e;
    (void)s;
    if (tg_ntick >= TG_NTICK) {
        printf("tick trace full\n");
        exit(2);
    }
    e = &tg_tick[tg_ntick++];
    e->t = t;
    e->s = g->s;
    e->adv = tg_adv;
    e->now = tg_now;
    e->next = g->next;
    e->v0 = g->v0;
    e->v1 = g->v1;
    e->k = g->k;
}

static void tg_reset(void)
{
    int t, k;
    patterns_init(&tg_P);
    for (t = 0; t < NSEQT; t++)               /* every pattern's QUANT: TG_QUANT (above) */
        for (k = 0; k < NPATT; k++)
            tg_P.pat[t][k].quant = TG_QUANT;
    memset(tg_par, 0, sizeof tg_par);
    for (t = 0; t < NTRK; t++)
        tg_par[t][TP_ENGINE] = EG_KNIT;
    seq_init(&tg_S, &tg_P, tg_par);
    tg_S.clock = SEQ_CLK_INTERNAL;
    tg_nev = 0;
    tg_ntick = 0;
    tg_now = 0;
    tg_adv = 0;
    tg_stretches = 0;
    tg_hook = 0;
}

static void tg_step_once(uint32_t k)       /* one seq_advance of k samples, as the engine would call it */
{
    tg_now += k;
    tg_adv++;
    seq_advance(&tg_S, k, &tg_sink);
    if (tg_hook)
        tg_hook();
}
static void tg_run(uint32_t n)             /* split at the sequencer's events, as engine_render does */
{
    seq_advance(&tg_S, 0, &tg_sink);       /* a block starts with seq_advance(0) (engine.c): the generators' queue budget starts again */
    while (n) {
        uint32_t k = seq_until_event(&tg_S, n);
        tg_stretches++;
        tg_step_once(k);
        n -= k;
    }
}
static void tg_run_blocks(uint32_t n)      /* blocks of 256 frames, each split at its events */
{
    while (n) {
        uint32_t b = n < 256u ? n : 256u;
        tg_run(b);
        n -= b;
    }
}
static void tg_start(void)
{
    tg_now = 0;
    seq_start(&tg_S, 1);
    tg_step_once(0);
}
static void tg_stop(void)
{
    seq_stop(&tg_S);
    tg_step_once(0);
}

static int tg_count(int kind, int trk)
{
    int i, n = 0;
    for (i = 0; i < tg_nev; i++)
        n += tg_ev[i].kind == kind && (trk < 0 || tg_ev[i].trk == trk);
    return n;
}
static tg_ev_t *tg_nth(int kind, int trk, int k)
{
    int i;
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == kind && (trk < 0 || tg_ev[i].trk == trk) && k-- == 0)
            return &tg_ev[i];
    return 0;
}
static int tg_steps_of(int trk, uint32_t *out, int cap)   /* the sample times of a track's step events (the sixteenth clock) */
{
    int i, n = 0;
    for (i = 0; i < tg_nev && n < cap; i++)
        if (tg_ev[i].kind == E_STEP && tg_ev[i].trk == trk)
            out[n++] = tg_ev[i].t;
    return n;
}
static int tg_ticks_of(int trk)
{
    int i, n = 0;
    for (i = 0; i < tg_ntick; i++)
        n += tg_tick[i].t == trk;
    return n;
}

/* time arithmetic of the tests: Q8 samples, int64, written apart from seq.c */
static int64_t tg_abs64(int64_t v) { return v < 0 ? -v : v; }
static int64_t tg_six_q8(int bpm) { return 169344000 / bpm; }      /* 44100 * 60 * 256 / 4 / bpm, whole BPM */
static int64_t tg_tnom_q8(int64_t six, int64_t n) { return (n / GEN_TICKS) * six + (n % GEN_TICKS) * (six / GEN_TICKS); }
static int64_t tg_count_due(int64_t six, int64_t x)               /* ticks whose nominal time is before x (Q8) */
{
    int64_t s, rem, tq = six / GEN_TICKS, c;
    if (x <= 0)
        return 0;
    s = x / six;
    rem = x - s * six;
    c = rem == 0 ? 0 : (rem + tq - 1) / tq;
    return s * GEN_TICKS + (c > GEN_TICKS ? GEN_TICKS : c);
}

/* a Stars record for track trk through Part 1's record API; unit meanings are asserted where they matter (Task 38) */
typedef struct { int catalog, spin, tilt, density, vel, entropy, gate, poly, prob; } tg_sp_t;
static const tg_sp_t TG_SP0 TG_U = {0, 128, 64, 100, 100, 0, 50, 3, 100};
static void tg_fill(gen_t *g, const tg_sp_t *p)
{
    g->st.catalog = (uint8_t)p->catalog;
    g->st.spin = (uint8_t)p->spin;
    g->st.tilt = (uint8_t)p->tilt;
    g->st.density = (uint8_t)p->density;
    g->st.vel = (uint8_t)p->vel;
    g->st.entropy = (uint8_t)p->entropy;
    g->st.gate = (uint8_t)p->gate;
    g->st.poly = (uint8_t)p->poly;
    g->st.prob = (uint8_t)p->prob;
}
static void tg_stars(int trk, const tg_sp_t *p)
{
    gen_t g;
    gen_defaults(&g, GK_STARS, 0);
    tg_fill(&g, p);
    TG_CHECK(gen_store(&tg_P, trk, &g) == 0);
}
static void tg_kit(int trk, const tg_sp_t *p, unsigned mask, int map)
{
    gen_t g;
    gen_defaults(&g, GK_STARS, 1);
    tg_fill(&g, p);
    gen_kit_set(&g.st, mask, map);
    TG_CHECK(gen_store(&tg_P, trk, &g) == 0);
}
