/* SPDX-License-Identifier: GPL-3.0-only */
/* Task 43B: the generator must never be what overflows the v0.8 look-ahead queue (engine.c la_q, LA_N 192, la_put falls
 * back to the live sink when full). Eight STARS tracks (four synth, four kit, MIDI out on) at the spin clamp, swing +99,
 * 300 BPM; the ahead pass records into an emulated queue of LA_N entries that already holds LA_N - GEN_Q_MAX foreign
 * entries (upstream's stress song), a full queue plays the call at once like la_put's callers. Asserts: the generators'
 * entries per block never exceed GEN_Q_MAX; nothing sounds after a stop and a drain and no off sounds before its on;
 * notes the budget refuses are counted. Built with -DGEN_Q_MAX=100000 (GEN_EXTRA) the same run must fail: the proof
 * that the test can fail. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
#include "seq.c"
#include "gen_harness.h"
#include "gen_ref.h"

#define LA_N_EMU 192
static uint32_t BLK = 256u;
static uint32_t act[256];
static int nact, orphan, drum_act;
static uint8_t dring[8][64];                    /* (track, sound) hit and not yet ended: a re-hit moves the off, it does not add one */
static void s_on(uint32_t tag) { if (nact < 256) act[nact++] = tag; }
static void s_off(uint32_t tag)
{
    int i;
    for (i = 0; i < nact; i++)
        if (act[i] == tag) { act[i] = act[--nact]; return; }
    orphan++;
}
static void d_on(int t, int snd) { if (t < 8 && snd >= 0 && snd < 64 && !dring[t][snd]) { dring[t][snd] = 1; drum_act++; } }
static void d_off(int t, int snd)
{
    if (t < 8 && snd >= 0 && snd < 64 && dring[t][snd]) { dring[t][snd] = 0; drum_act--; } else orphan++;
}
enum { Q_OFF, Q_ON, Q_DRUM, Q_DOFF, Q_MIDI, Q_FOREIGN };
typedef struct { uint16_t at; uint8_t kind; uint32_t tag; } q_t;
static q_t q[LA_N_EMU];
static int qn, adds, overflow, max_adds, peak_total;
static uint16_t qat;
static void play_kind(int kind, uint32_t tag)
{
    switch (kind) {
    case Q_ON: s_on(tag); break;
    case Q_OFF: s_off(tag); break;
    case Q_DRUM: d_on(tag >> 8, (int)(tag & 255u)); break;
    case Q_DOFF: d_off(tag >> 8, (int)(tag & 255u)); break;
    default: break;
    }
}
static void q_add(int kind, uint32_t tag)             /* la_put: queued, or (full) played at once on the live sink */
{
    adds++;
    if (qn < LA_N_EMU) {
        q[qn].at = qat; q[qn].kind = (uint8_t)kind; q[qn++].tag = tag;
    } else {
        overflow++;
        play_kind(kind, tag);
    }
}
static void R_on(void *x, int t, int n, int v, int g, uint32_t tag) { (void)x; (void)t; (void)n; (void)v; (void)g; q_add(Q_ON, tag); }
static void R_off(void *x, int t, uint32_t tag) { (void)x; (void)t; q_add(Q_OFF, tag); }
static void R_drum(void *x, int t, int snd, int v, int p, int sh, int lg) { (void)x; (void)v; (void)p; (void)sh; (void)lg; q_add(Q_DRUM, (uint32_t)(t << 8 | snd)); }
static void R_doff(void *x, int t, int snd) { (void)x; q_add(Q_DOFF, (uint32_t)(t << 8 | snd)); }
static void R_midi(void *x, uint8_t a, uint8_t b, uint8_t c) { (void)x; (void)a; (void)b; (void)c; q_add(Q_MIDI, 0); }
static const seq_sink_t REC = {R_on, R_off, R_drum, 0, 0, 0, R_midi, 0, 0, 0, 0, R_doff, 0, 0, 0, 0};
static int la_ok;
static void L_on(void *x, int t, int n, int v, int g, uint32_t tag) { (void)x; (void)t; (void)n; (void)v; (void)g; s_on(tag); }
static void L_off(void *x, int t, uint32_t tag) { (void)x; (void)t; s_off(tag); }
static void L_drum(void *x, int t, int snd, int v, int p, int sh, int lg) { (void)x; (void)v; (void)p; (void)sh; (void)lg; d_on(t, snd); }
static void L_doff(void *x, int t, int snd) { (void)x; d_off(t, snd); }
static const seq_sink_t LIVE = {L_on, L_off, L_drum, 0, 0, 0, 0, 0, 0, 0, 0, L_doff, 0, 0, 0, 0};

static void play_to(int *i, uint32_t frame)
{
    while (*i < qn && q[*i].at <= frame) {
        play_kind(q[*i].kind, q[*i].tag);
        (*i)++;
    }
}
static void block(int lookahead, int foreign)          /* one engine_render block */
{
    int i = 0;
    uint32_t done = 0, t;
    if (la_ok) play_to(&i, 0); else seq_advance(&tg_S, 0, &LIVE);
    while (done < BLK) {
        uint32_t k = la_ok ? (uint32_t)(i < qn ? q[i].at : BLK) - done : seq_until_event(&tg_S, BLK - done);
        if (k > BLK - done) k = BLK - done;
        if (!k) k = 1;
        done += k;
        if (la_ok) play_to(&i, done); else seq_advance(&tg_S, k, &LIVE);
    }
    qn = 0;
    la_ok = 0;
    tg_S.ahead = 0;
    if (lookahead && tg_S.playing) {        /* the ahead pass for the next block */
        int f;
        t = 0; qat = 0; adds = 0;
        for (f = 0; f < foreign; f++) {     /* upstream's own calls of this block, queued before the generators' */
            q[qn].at = 0; q[qn].kind = Q_FOREIGN; q[qn++].tag = 0;
        }
        seq_advance(&tg_S, 0, &REC);
        while (t < BLK) {
            uint32_t k = seq_until_event(&tg_S, BLK - t);
            if (k > BLK - t) k = BLK - t;
            if (!k) k = 1;
            t += k; qat = (uint16_t)t;
            seq_advance(&tg_S, k, &REC);
        }
        if (adds > max_adds)
            max_adds = adds;
        if (qn > peak_total)
            peak_total = qn;
        la_ok = 1;
        tg_S.ahead = BLK << 8;
    }
}
/* eight tracks at the spin clamp; returns 1 when a note is left sounding or an off came before its on */
static int trial(int poly, int gate_s, int gate_k, int blocks, int foreign)
{
    tg_sp_t p;
    int t, b;
    tg_spins();
    tg_reset();
    tg_S.bpm = 300.0f;
    tg_S.groove_type = 1;
    tg_S.send_notes = 1;
    for (t = 0; t < 8; t++) {
        p = TG_SP0;
        p.density = 100; p.entropy = 40; p.poly = poly; p.vel = 100;
        p.catalog = t;
        tg_par[t][TP_PLAYER] = PL_STARS;
        tg_par[t][TP_CHAN] = (uint8_t)(t + 1);
        tg_P.pat[t][0].groove = 99;
        if (t < 4) {
            p.spin = (int)CON_SPIN_MAX_SYNTH; p.gate = gate_s;
            tg_stars(t, &p);
        } else {
            p.spin = (int)CON_SPIN_MAX_KIT; p.gate = gate_k;
            tg_par[t][TP_ENGINE] = EG_DRUMLINE;
            tg_kit(t, &p, 0x0FFu, 0);
        }
    }
    nact = orphan = drum_act = 0; memset(dring, 0, sizeof dring); qn = 0; la_ok = 0; max_adds = 0; peak_total = 0; overflow = 0;
    seq_start(&tg_S, 1);
    for (b = 0; b < blocks; b++)
        block(1, foreign);
    seq_stop(&tg_S);
    for (b = 0; b < 8; b++)
        block(1, 0);
    if (nact || orphan || drum_act)
        printf("   left: sounding %d, orphan offs %d, drum hits %d\n", nact, orphan, drum_act);
    return nact || orphan || drum_act;
}
int main(void)
{
    static const int polys[2] = {3, 8};
    int i, bad = 0, worst = 0, dropped_hot = 0, lost_hot = 0;
    uint32_t blks[4] = {256u, 1024u, 4096u, 16384u};   /* 256 is the engine's; the larger blocks are synthetic overloads that make the budget bite */
    int bi;
    for (bi = 0; bi < 4; bi++) {
        BLK = blks[bi];
        for (i = 0; i < 2; i++) {
            int r = trial(polys[i], 1, 1, 400, LA_N_EMU - GEN_Q_MAX);       /* the shortest gates: on and off in one pass */
            bad += r;
            if (max_adds > worst) worst = max_adds;
            dropped_hot += seq_gen_dropped(&tg_S);
            lost_hot += overflow;
            printf("block %u poly %d: peak generator entries %d, queue peak %d, overflowed %d, bad %d, dropped notes %d\n",
                   (unsigned)BLK, polys[i], max_adds, peak_total, overflow, r, seq_gen_dropped(&tg_S));
            TG_CHECK(max_adds <= GEN_Q_MAX);                                 /* (1) */
            r = trial(polys[i], 100, 30, 400, LA_N_EMU - GEN_Q_MAX);       /* hold pads and longer gates */
            bad += r;
            TG_CHECK(max_adds <= GEN_Q_MAX);
        }
    }
    printf("generator entries a block at worst %d (budget %d); notes dropped in the hot runs %d; queue overflows %d; bad %d\n",
           worst, GEN_Q_MAX, dropped_hot, lost_hot, bad);
    TG_CHECK(bad == 0);                                                      /* (2) */
    TG_CHECK(lost_hot == 0);
    TG_CHECK(dropped_hot > 0);                                               /* (3) the budget bites in the run that exceeds it */
    /* a quiet run drops nothing */
    BLK = 256u;
    {
        tg_sp_t p = TG_SP0;
        tg_spins();
        tg_reset();
        tg_par[0][TP_PLAYER] = PL_STARS;
        p.spin = tg_spin_slow; p.density = 100;
        tg_stars(0, &p);
        nact = orphan = drum_act = 0; qn = 0; la_ok = 0;
        seq_start(&tg_S, 1);
        for (i = 0; i < 200; i++)
            block(1, 0);
        TG_CHECK(seq_gen_dropped(&tg_S) == 0);                               /* (3) */
    }
    printf("ok la_queue\n");
    return 0;
}
