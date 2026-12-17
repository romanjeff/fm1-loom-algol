/* SPDX-License-Identifier: GPL-3.0-only */
/* The sequencer's fingerprint cases (seq_cases.h; up U12d): seq_advance over fixed projects into a sink that hands every
 * event to the driver (kind, sample time, track, its three fields, its tag: tests/host/seqhash_test.c's words, in its
 * order). The device's self-test (app/selftest.c) runs the same list as this file's own
 * host main (SEQ_CASES_MAIN: seq_cases --h32), so the FM-1's sequencer is compared with the host's, case by case:
 *   seq basic                    seqhash_test.c's project (two melodic tracks, one swung, one of 12 steps, and a kit; 4
 *                                bars at 120 in 256-sample blocks, its own loop): its h32 is seqhash's line's hash
 *   seq arp S M O H              the arp (PL_ARP) on a held chord: speed S (TP_P1, the dotted ones too), mode M (TP_P2),
 *                                octaves O, hold H; a tempo change inside the second bar (arp_real, arp_sched: the
 *                                sixteenth begun at another tempo), the keys let go in the third; the engine's blocks
 *                                (seq_advance(0) at each block, then the stretches to the events)
 *   seq euclid, seq stars        the Euclid on a kit track, Stars on a melodic one (their defaults), 4 bars
 *   song STYLE e E sig G         the song machine (MOD_SONG and SONG_LIVE builds): a machine scene of the style, track 1
 *                                the Groove, 2 the Bass, 3 the Chords, 4 the arp, entropy E; sig 1 (a build with a
 *                                signature pack: Deep Hauser's Fiber Art, BeatNick's PhotoSynthesis, its photo gate)
 *                                SIGNATURE on, track 5 the pack's kit; 8 bars
 * then (tests/host/lz_cases.c, run by the drivers after these) lz.c's packing and unpacking. No stdio but the host main's. */
#include <stdint.h>
#if __has_include(<string.h>)
#include <string.h>
#else
/* the firmware toolchain is freestanding (app/seq/pattern.c): no string.h; the BSP links these two */
#include <stddef.h>
void *memcpy(void *, const void *, size_t);
void *memset(void *, int, size_t);
#endif
#include "seq_cases.h"
#include "pattern.h"
#include "mach.h"

static sc_mem_t M;
#define S (M.S)
#define P (M.P)
#define PAR (M.par)

enum { E_ON, E_OFF, E_DRUM, E_LOCK, E_BEND, E_PUNCH, E_MIDI, E_STEP, E_SCENE, E_METRO, E_PAN, E_DOFF, E_GHOST, E_BAR };
static const char *cur;
static uint32_t now;
static void ev(int kind, int trk, int a, int b, int c, uint32_t tag)
{
    uint32_t w[7];
    w[0] = (uint32_t)kind;
    w[1] = now;
    w[2] = (uint32_t)trk;
    w[3] = (uint32_t)a;
    w[4] = (uint32_t)b;
    w[5] = (uint32_t)c;
    w[6] = tag;
    case_words(cur, w, 7);
}
static void s_on(void *x, int trk, int note, int vel, int glide, uint32_t tag) { (void)x; ev(E_ON, trk, note, vel, glide, tag); }
static void s_off(void *x, int trk, uint32_t tag) { (void)x; ev(E_OFF, trk, 0, 0, 0, tag); }
static void s_drum(void *x, int trk, int sound, int vel, int pitch, int sh, int lg)
{
    (void)x;
    ev(E_DRUM, trk, sound, vel, pitch, (uint32_t)(sh | lg << 1));
}
static void s_lock(void *x, int trk, int param, int val) { (void)x; ev(E_LOCK, trk, param, val, 0, 0); }
static void s_bend(void *x, int trk, int cents) { (void)x; ev(E_BEND, trk, cents, 0, 0, 0); }
static void s_punch(void *x, uint32_t d, uint32_t m) { (void)x; ev(E_PUNCH, -1, (int)d, (int)m, 0, 0); }
static void s_midi(void *x, uint8_t st, uint8_t d1, uint8_t d2) { (void)x; ev(E_MIDI, -1, st, d1, d2, 0); }
static void s_step(void *x, int trk, int step) { (void)x; ev(E_STEP, trk, step, 0, 0, 0); }
static void s_scene(void *x, int sc) { (void)x; ev(E_SCENE, -1, sc, 0, 0, 0); }
static void s_metro(void *x, int acc) { (void)x; ev(E_METRO, -1, acc, 0, 0, 0); }
static void s_pan(void *x, int trk, int pan) { (void)x; ev(E_PAN, trk, pan, 0, 0, 0); }
static void s_drum_off(void *x, int trk, int sound) { (void)x; ev(E_DOFF, trk, sound, 0, 0, 0); }
static void s_ghost(void *x, int trk, int sound, int vel) { (void)x; ev(E_GHOST, trk, sound, vel, 0, 0); }
static void s_bar(void *x) { (void)x; ev(E_BAR, -1, 0, 0, 0, 0); }
/* seqhash's sink (no bar line: its stream as it was), and the one with the song module's bar lines */
static const seq_sink_t SINK0 = {s_on, s_off, s_drum, s_lock, s_bend, s_punch, s_midi, s_step,
                                 s_scene, s_metro, s_pan, s_drum_off, s_ghost, 0, 0, 0};
static const seq_sink_t SINK = {s_on, s_off, s_drum, s_lock, s_bend, s_punch, s_midi, s_step,
                                s_scene, s_metro, s_pan, s_drum_off, s_ghost, 0, 0, s_bar};

/* ---- the walk (dsp_cases.c's) ---- */
enum { SC_ALL, SC_ONE, SC_COUNT, SC_NAME };
static int sc_mode, sc_want, sc_at;
static char sc_found[64];
static int sc_take(const char *name)
{
    int k = sc_at++;
    if (sc_mode == SC_ALL)
        return 1;
    if (sc_mode == SC_ONE)
        return k == sc_want;
    if (sc_mode == SC_NAME && k == sc_want) {
        size_t i;
        for (i = 0; name[i] && i + 1 < sizeof sc_found; i++)
            sc_found[i] = name[i];
        sc_found[i] = 0;
    }
    return 0;
}
/* a division the compiler cannot turn into a 64-bit multiply by the reciprocal (the divisor read back through a volatile):
 * the device self-test's image keeps no 64-bit multiply of its own (the mul64 rule, base/tools/build.py; up U12d) */
static unsigned sc_div(unsigned a, unsigned b)
{
    volatile unsigned v = b;
    return a / v;
}
static char nb[64];
static int nn;
static void nm_0(void) { nn = 0; nb[0] = 0; }
static void nm_s(const char *s)
{
    while (s && *s && nn + 1 < (int)sizeof nb)
        nb[nn++] = *s++;
    nb[nn] = 0;
}
static void nm_d(int v)
{
    char t[12];
    int k = 0;
    unsigned u = v < 0 ? 0u - (unsigned)v : (unsigned)v;
    if (v < 0)
        nm_s("-");
    do {
        unsigned q = sc_div(u, 10u);
        t[k++] = (char)('0' + (u - 10u * q));
        u = q;
    } while (u && k < 11);
    while (k--) {
        char c[2] = {t[k], 0};
        nm_s(c);
    }
}

/* ---- running ---- */
static void reset(void)
{
    int t;
    patterns_init(P);
    memset(PAR, 0, (uint32_t)NALLTRK * NTP);
    for (t = 0; t < NTRK; t++)
        PAR[t][TP_ENGINE] = EG_KNIT;
    seq_init(S, P, PAR);
    S->clock = SEQ_CLK_INTERNAL;
    now = 0;
}
static void run_hash(uint32_t n)              /* seqhash_test.c's loop: to each event, no block start */
{
    while (n) {
        uint32_t k = seq_until_event(S, n);
        now += k;
        seq_advance(S, k, &SINK0);
        n -= k;
    }
}
static void blocks(uint32_t n)                /* as engine_render: each 256-sample block a seq_advance(0), then its stretches */
{
    while (n) {
        uint32_t b = n < 256u ? n : 256u;
        seq_advance(S, 0, &SINK);
        while (b) {
            uint32_t k = seq_until_event(S, b);
            now += k;
            seq_advance(S, k, &SINK);
            b -= k;
            n -= k;
        }
    }
}
static uint32_t bar_samples(void) { return (uint32_t)(4.0f * 60.0f * 44100.0f / S->bpm); }

static void basic_setup(void)
{
    int i;
    reset();
    PAR[2][TP_ENGINE] = EG_DRUMLINE;
    seq_init(S, P, PAR);
    S->clock = SEQ_CLK_INTERNAL;
    S->groove_type = GR_SWING;
    P->pat[0][0].groove = 50;
    for (i = 0; i < 16; i += 4) {
        P->pat[0][0].st[i].note[0] = (uint8_t)(60 + i / 2);
        P->pat[0][0].st[i].vel = 100;
    }
    P->pat[1][0].len = 12;
    for (i = 1; i < 12; i += 3) {
        P->pat[1][0].st[i].note[0] = (uint8_t)(48 + i);
        P->pat[1][0].st[i].note[1] = (uint8_t)(55 + i);
        P->pat[1][0].st[i].vel = 90;
    }
    for (i = 0; i < 16; i += 2) {
        kit_add(&P->pat[2][0].st[i], 3);
        P->pat[2][0].st[i].vel = 80;
    }
    kit_add(&P->pat[2][0].st[0], 1);
    kit_add(&P->pat[2][0].st[8], 2);
}
void sc_setup_basic(const sc_mem_t *m)
{
    M = *m;
    basic_setup();
}
static void case_basic(void)
{
    uint32_t b;
    cur = "seq basic";
    if (!sc_take(cur))
        return;
    basic_setup();
    seq_start(S, 1);
    seq_advance(S, 0, &SINK0);
    for (b = 0; b < 1378u; b++)           /* 1378 blocks of 256 = 352,768 samples = 4 bars of 16 x 5512 */
        run_hash(256);
    case_end(cur);
}

static void case_arp(int spd, int mode, int oct, int hold)
{
    static const uint8_t CH[3] = {60, 64, 67};
    int i;
    nm_0(); nm_s("seq arp "); nm_d(spd); nm_s(" "); nm_d(mode); nm_s(" "); nm_d(oct); nm_s(" "); nm_d(hold);
    cur = nb;
    if (!sc_take(cur))
        return;
    reset();
    S->bpm = 120.0f;
    PAR[0][TP_PLAYER] = PL_ARP;
    PAR[0][TP_P1] = (uint8_t)spd;
    PAR[0][TP_P2] = (uint8_t)mode;
    PAR[0][TP_P3] = (uint8_t)oct;
    PAR[0][TP_P4] = (uint8_t)hold;
    seq_start(S, 1);
    seq_advance(S, 0, &SINK);
    for (i = 0; i < 3; i++)
        seq_key(S, 0, CH[i], 1, 100 - 10 * i);
    blocks(bar_samples() + sc_div(bar_samples(), 3u));
    S->bpm = 97.0f;                       /* inside the second bar: the sixteenth begun at another tempo */
    blocks(bar_samples());
    for (i = 0; i < 3; i++)
        seq_key(S, 0, CH[i], 0, 0);
    seq_key(S, 0, 72, 1, 90);             /* a new key after the chord let go (hold: added to the held) */
    blocks(bar_samples() / 2);
    seq_key(S, 0, 72, 0, 0);
    blocks(bar_samples() / 2);
    case_end(cur);
}

static void case_gen(const char *name, int trk, int kind, int player)
{
    gen_t g;
    cur = name;
    if (!sc_take(cur))
        return;
    reset();
    S->bpm = 124.0f;
    if (kind == GK_EUCLID) {
        PAR[trk][TP_ENGINE] = EG_DRUMLINE;
        seq_init(S, P, PAR);
        S->clock = SEQ_CLK_INTERNAL;
        S->bpm = 124.0f;
    }
    PAR[trk][TP_PLAYER] = (uint8_t)player;
    gen_defaults(&g, kind, kind == GK_EUCLID);
    gen_store(P, trk, &g);
    seq_start(S, 1);
    seq_advance(S, 0, &SINK);
    blocks(4u * bar_samples());
    case_end(cur);
}

#if MOD_SONG && SONG_LIVE
static void song_setup(int sty, int ent, int sig);
static void case_song(int sty, int ent, int sig)
{
    static const char *const STYN[NSTYLE] = {"hiphop", "newwave", "goth", "house", "trance", "techno"};
    nm_0(); nm_s("song "); nm_s(STYN[sty]); nm_s(" e "); nm_d(ent); nm_s(" sig "); nm_d(sig);
    cur = nb;
    if (!sc_take(cur))
        return;
    song_setup(sty, ent, sig);
    seq_start(S, 1);
    seq_advance(S, 0, &SINK);
    blocks(8u * bar_samples());
    case_end(cur);
}
static void song_setup(int sty, int ent, int sig)
{
    gen_t g;
    int t;
    reset();
    PAR[0][TP_ENGINE] = EG_DRUMLINE;
    PAR[0][TP_PLAYER] = PL_GROOVE;
    PAR[1][TP_PLAYER] = PL_BASS;
    PAR[2][TP_PLAYER] = PL_CHORDS;
    PAR[2][TP_OCT] = 2;
    PAR[3][TP_PLAYER] = PL_ARP;
    PAR[3][TP_P1] = 0;                    /* (the arp's own rate: a quarter; the lead's grid is the style's) */
    PAR[3][TP_P3] = 1;
    PAR[3][TP_AP1] = 1;
    PAR[3][TP_OCT] = 2;
#if SIG_BUILT
    PAR[MACH_SIG_TRK][TP_ENGINE] = EG_DRUMLINE;
    PAR[MACH_SIG_TRK][TP_DRUM(0, DP_MODEL)] = (uint8_t)MACH_SIG_M0;
#endif
    seq_init(S, P, PAR);
    S->clock = SEQ_CLK_INTERNAL;
    S->bpm = (float)(96 + 8 * sty);
    gen_defaults(&g, GK_GROOVE, 1);
    g.gv.style = (uint8_t)sty;
    g.gv.fill = 1;
    g.gv.crash = 1;
    g.gv.ent = (uint8_t)ent;
    g.gv.seed = (uint16_t)(1000 + sty);
    gen_store(P, 0, &g);
    gen_defaults(&g, GK_BASS, 0);
    g.bs.style = (uint8_t)sty;
    g.bs.seed = (uint16_t)(2000 + sty);
    gen_store(P, 1, &g);
    gen_defaults(&g, GK_CHORDS, 0);
    g.ch.style = (uint8_t)sty;
    gen_store(P, 2, &g);
    P->scene[0].used = 1;
    P->scene[0].brain_key = 9;            /* A minor */
    P->scene[0].brain_scale = BS_MINOR;
    P->mach.ver = MACH_VER;
    P->mach.mode = MODE_SONG;
    P->mach.flags = (uint8_t)(sig ? MACH_F_SIG : 0);
    P->mach.sc[0].used = 1;
    P->mach.sc[0].style = (uint8_t)sty;
    P->mach.sc[0].fam = 0;
    for (t = 0; t < MACH_NTRK; t++) {
        P->mach.sc[0].trk[t].pl = (uint8_t)(t == 0 ? PL_GROOVE : t == 1 ? PL_BASS : t == 2 ? PL_CHORDS : PL_ARP);
        P->mach.sc[0].trk[t].speed = MACH_SPEED_DEF;
        P->mach.sc[0].trk[t].entropy = (uint8_t)ent;
        P->mach.sc[0].trk[t].seed = (uint16_t)(4321 + 17 * sty + t);
    }
}
void sc_setup_song(const sc_mem_t *m, int sty, int ent, int sig)
{
    M = *m;
    song_setup(sty, ent, sig);
}
#endif

static void sc_walk(void)
{
    static const uint8_t SPD[] = {0, 3, 5, 6, 9, 10};
    sc_at = 0;
    case_basic();
    for (unsigned i = 0; i < sizeof SPD; i++)
        for (int mode = 0; mode < 4; mode++)
            for (int oct = 1; oct <= 2; oct++)
                case_arp(SPD[i], mode, oct, mode == 2 && oct == 2);
    case_gen("seq euclid", 2, GK_EUCLID, PL_EUCLID);
    case_gen("seq stars", 0, GK_STARS, PL_STARS);
#if MOD_SONG && SONG_LIVE
    for (int sty = 0; sty < NSTYLE; sty++)
        for (int ent = 0; ent < 2; ent++) {
            case_song(sty, ent ? 85 : 25, 0);
#if SIG_BUILT
            case_song(sty, ent ? 85 : 25, 1);
#endif
        }
#endif
}

static int sc_n = -1;
int sc_count(void)
{
    if (sc_n < 0) {
        sc_mode = SC_COUNT;
        sc_walk();
        sc_n = sc_at;
    }
    return sc_n;
}
const char *sc_name(int k)
{
    sc_found[0] = 0;
    if (k < 0 || k >= sc_count())
        return 0;
    sc_mode = SC_NAME;
    sc_want = k;
    sc_walk();
    return sc_found;
}
int sc_run(const sc_mem_t *m, int k)
{
    if (k < 0 || k >= sc_count())
        return -1;
    M = *m;
    sc_mode = SC_ONE;
    sc_want = k;
    sc_walk();
    return 0;
}
void sc_run_all(const sc_mem_t *m)
{
    M = *m;
    sc_mode = SC_ALL;
    sc_walk();
}

#ifdef SEQ_CASES_MAIN
/* the host's driver: seq_cases --h32 (the other driver is the FM-1's, app/selftest.c) */
#include <stdio.h>
#include <stdlib.h>
static uint32_t h32 = 2166136261u, nw;
static int dump = -1, at;                     /* --dump K: case K's words, a line each */
void case_words(const char *name, const uint32_t *w, int n)
{
    (void)name;
    if (at == dump)
        for (int i = 0; i < n; i++)
            printf("w %08x\n", (unsigned)w[i]);
    for (int i = 0; i < n; i++) {
        for (int k = 0; k < 4; k++) {
            h32 ^= (w[i] >> (8 * k)) & 0xFFu;
            h32 *= 16777619u;
        }
    }
    nw += (uint32_t)n;
}
void case_end(const char *name)
{
    printf("h32\t%s\t%08x\t%08x\t%08x\t%u\n", name, (unsigned)h32, 0u, 0u, (unsigned)nw);
    h32 = 2166136261u;
    nw = 0;
    at++;
}
static patterns_t pats;
static uint8_t par[NALLTRK][NTP];
static seq_t seq;
#include "lz.c"                               /* (the device's: project.c's, in its unity) */
#include "lz_cases.c"
static uint8_t lz_out[LZC_MAX + LZC_MAX / 64u + 64u], lz_back[LZC_MAX];
int main(int argc, char **argv)
{
    sc_mem_t m = {&pats, par, &seq};
    lzc_mem_t lm = {(uint8_t *)&pats, (uint32_t)sizeof pats, lz_out, (uint32_t)sizeof lz_out, lz_back};
    if (argc == 4 && !strcmp(argv[1], "--h32") && !strcmp(argv[2], "--dump"))
        dump = atoi(argv[3]);
    else if (argc != 2 || strcmp(argv[1], "--h32")) {
        fprintf(stderr, "seq_cases --h32 [--dump K]\n");
        return 2;
    }
    sc_run_all(&m);
    for (int k = 0; k < LZC_N; k++)
        lzc_run(&lm, k);
    return 0;
}
#endif
