/* SPDX-License-Identifier: GPL-3.0-only */
/* The sequencer's event stream for a fixed project, hashed (FNV-1a over kind, sample time, track and the event's
 * fields): two melodic tracks (one with swing, one of 12 steps) and a kit, four bars at 120 BPM in 256-sample
 * blocks. port/seq_stream_baseline.txt holds the pristine build's line; a change that must not move the
 * events of existing content keeps it. */
#include <stdio.h>
#include <string.h>
#include "seq.h"

enum { E_ON, E_OFF, E_DRUM, E_LOCK, E_BEND, E_PUNCH, E_MIDI, E_STEP, E_SCENE, E_METRO, E_PAN, E_DOFF, E_GHOST };
static uint32_t hash = 2166136261u, nev, now;
static patterns_t P;
static uint8_t par[NALLTRK][NTP];
static seq_t S;

static void mix(uint32_t v)
{
    int i;
    for (i = 0; i < 4; i++) {
        hash ^= (v >> (8 * i)) & 0xFFu;
        hash *= 16777619u;
    }
}
static void ev(int kind, int trk, int a, int b, int c, uint32_t tag)
{
    nev++;
    mix((uint32_t)kind);
    mix(now);
    mix((uint32_t)trk);
    mix((uint32_t)a);
    mix((uint32_t)b);
    mix((uint32_t)c);
    mix(tag);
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
static const seq_sink_t sink = {s_on, s_off, s_drum, s_lock, s_bend, s_punch, s_midi, s_step,
                                s_scene, s_metro, s_pan, s_drum_off, s_ghost, 0, 0, 0};

static void run(uint32_t n)
{
    while (n) {
        uint32_t k = seq_until_event(&S, n);
        now += k;
        seq_advance(&S, k, &sink);
        n -= k;
    }
}

int main(void)
{
    int t, i;
    uint32_t b;
    patterns_init(&P);
    memset(par, 0, sizeof par);
    for (t = 0; t < NTRK; t++)
        par[t][TP_ENGINE] = EG_KNIT;
    par[2][TP_ENGINE] = EG_DRUMLINE;
    seq_init(&S, &P, par);
    S.clock = SEQ_CLK_INTERNAL;
    S.groove_type = GR_SWING;
    P.pat[0][0].groove = 50;
    for (i = 0; i < 16; i += 4) {
        P.pat[0][0].st[i].note[0] = (uint8_t)(60 + i / 2);
        P.pat[0][0].st[i].vel = 100;
    }
    P.pat[1][0].len = 12;
    for (i = 1; i < 12; i += 3) {
        P.pat[1][0].st[i].note[0] = (uint8_t)(48 + i);
        P.pat[1][0].st[i].note[1] = (uint8_t)(55 + i);
        P.pat[1][0].st[i].vel = 90;
    }
    for (i = 0; i < 16; i += 2) {
        kit_add(&P.pat[2][0].st[i], 3);
        P.pat[2][0].st[i].vel = 80;
    }
    kit_add(&P.pat[2][0].st[0], 1);
    kit_add(&P.pat[2][0].st[8], 2);
    nev = 0;
    now = 0;
    seq_start(&S, 1);
    seq_advance(&S, 0, &sink);
    for (b = 0; b < 1378u; b++)           /* 1378 blocks of 256 = 352,768 samples = 4 bars of 16 x 5512 */
        run(256);
    printf("seqhash events=%u hash=0x%08x\n", (unsigned)nev, (unsigned)hash);
    return 0;
}
