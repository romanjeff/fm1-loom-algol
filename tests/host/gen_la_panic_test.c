/* SPDX-License-Identifier: GPL-3.0-only */
/* Task 43A: panic under the look-ahead. Emulates engine.c's order: ahead pass into a recording sink, seq_keys_live on the
 * live sink at the block start, queue playback at the queued frames. After a panic and a stop and a drain, nothing may
 * be left sounding and no off may sound before its on (orphan off). Owner decision N16: only the panic (seq_key_panic,
 * C_PANIC) releases generator notes; a plain seq_key_all_off (track select) must leave them sounding. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
#include "seq.c"
#include "gen_harness.h"
#include "gen_ref.h"

#define BLK 256u
enum { P_NONE, P_PANIC, P_ALLOFF, P_PANIC2 };       /* what the main loop raises */
/* the main loop's pre-roll offset, in blocks: at QUANT 100 (gen_harness.h TG_QUANT) a crossing after tick 0 waits for the step
 * line at tick 24 (about 21.5 blocks), so the trials start one sixteenth and a block later to find a pad sounding */
#define LA_PRE_Q (TG_QUANT ? 23 : 0)
static uint32_t act[64];
static int nact, orphan, drum_act, held_before_stop, held_at_req;
/* the kit's sounding sounds, one bit a sound: a hit of a sound that is already sounding retriggers it and moves its one
 * drum_off (emit_drum), as the drum voice does; with more stars than kit sounds (Task 4: up to 16 stars on 8 sounds) two
 * stars share a sound, so hits are not counted one for one against offs. drum_act = the number of sounds sounding. */
static uint32_t dmask;
static void d_on(int snd) { dmask |= 1u << (snd & 31); drum_act = __builtin_popcount(dmask); }
static void d_off(int snd)
{
    if (dmask >> (snd & 31) & 1u) dmask &= ~(1u << (snd & 31)); else orphan++;
    drum_act = __builtin_popcount(dmask);
}
/* the notes sounding when the request came, and which of them have ended since (any off of their tag) */
static uint32_t snap[64];
static int nsnap, snap_ended, snap_ended1;   /* snap_ended1: two blocks after the request */
static void s_on(uint32_t tag) { if (nact < 64) act[nact++] = tag; }
static void s_off(uint32_t tag)
{
    int i;
    for (i = 0; i < nsnap; i++)
        if (snap[i] == tag) snap_ended |= 1 << i;
    for (i = 0; i < nact; i++)
        if (act[i] == tag) { act[i] = act[--nact]; return; }
    orphan++;
}
static void L_on(void *x, int t, int n, int v, int g, uint32_t tag) { (void)x; (void)t; (void)n; (void)v; (void)g; s_on(tag); }
static void L_off(void *x, int t, uint32_t tag) { (void)x; (void)t; s_off(tag); }
static void L_drum(void *x, int t, int snd, int v, int p, int sh, int lg) { (void)x; (void)t; (void)snd; (void)v; (void)p; (void)sh; (void)lg; d_on(snd); }
static void L_doff(void *x, int t, int snd) { (void)x; (void)t; d_off(snd); }
static const seq_sink_t LIVE = {L_on, L_off, L_drum, 0, 0, 0, 0, 0, 0, 0, 0, L_doff, 0, 0, 0, 0};
enum { Q_OFF, Q_ON, Q_DRUM, Q_DOFF };
typedef struct { uint16_t at; uint8_t kind; uint32_t tag; } q_t;
static q_t q[512];
static int qn;
static uint16_t qat;
static void q_add(int kind, uint32_t tag) { if (qn < 512) { q[qn].at = qat; q[qn].kind = (uint8_t)kind; q[qn++].tag = tag; } }
static void R_on(void *x, int t, int n, int v, int g, uint32_t tag) { (void)x; (void)t; (void)n; (void)v; (void)g; q_add(Q_ON, tag); }
static void R_off(void *x, int t, uint32_t tag) { (void)x; (void)t; q_add(Q_OFF, tag); }
static void R_drum(void *x, int t, int snd, int v, int p, int sh, int lg) { (void)x; (void)t; (void)snd; (void)v; (void)p; (void)sh; (void)lg; q_add(Q_DRUM, (uint32_t)snd); }
static void R_doff(void *x, int t, int snd) { (void)x; (void)t; q_add(Q_DOFF, (uint32_t)snd); }
static const seq_sink_t REC = {R_on, R_off, R_drum, 0, 0, 0, 0, 0, 0, 0, 0, R_doff, 0, 0, 0, 0};
static int la_ok;

static void play_q(const q_t *e)
{
    switch (e->kind) {
    case Q_ON: s_on(e->tag); break;
    case Q_OFF: s_off(e->tag); break;
    case Q_DRUM: d_on((int)e->tag); break;
    default: d_off((int)e->tag); break;
    }
}
static void play_to(int *i, uint32_t frame)
{
    while (*i < qn && q[*i].at <= frame) {
        play_q(&q[*i]);
        (*i)++;
    }
}
static void block(int lookahead)            /* one engine_render block */
{
    int i = 0;
    uint32_t done = 0, t;
    if (la_ok) seq_keys_live(&tg_S, BLK << 8, &LIVE); else seq_advance(&tg_S, 0, &LIVE);
    if (la_ok) play_to(&i, 0);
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
        t = 0; qat = 0;
        seq_advance(&tg_S, 0, &REC);
        while (t < BLK) {
            uint32_t k = seq_until_event(&tg_S, BLK - t);
            if (k > BLK - t) k = BLK - t;
            if (!k) k = 1;
            t += k; qat = (uint16_t)t;
            seq_advance(&tg_S, k, &REC);
        }
        la_ok = 1;
        tg_S.ahead = BLK << 8;
    }
}
/* one trial: a STARS track (gate 100 = hold, or 30 = timed), a request after `pre` blocks (and `skew` samples of phase),
 * then stop and drain; returns 1 when a note is left sounding or an off came before its on. extra: 1 = the track is
 * muted, 2 = the request comes during a count-in */
static int trial(int lookahead, int gate, int pre, int skew, int req, int kit, int extra)
{
    tg_sp_t p;
    int b;
    tg_spins();
    p = TG_SP0; p.spin = tg_spin_fast; p.gate = gate; p.poly = 8;
    tg_reset();
    if (kit) { tg_par[0][TP_ENGINE] = EG_DRUMLINE; tg_par[0][TP_PLAYER] = PL_STARS; tg_kit(0, &p, 0x0FFu, 0); }
    else { tg_par[0][TP_PLAYER] = PL_STARS; tg_stars(0, &p); }
    nact = orphan = drum_act = 0; dmask = 0; nsnap = 0; snap_ended = 0; qn = 0; la_ok = 0;
    if (extra == 2) tg_S.count_in = 1;
    if (extra == 2) seq_rec(&tg_S, 2);
    seq_start(&tg_S, 1);
    if (extra == 1) tg_S.mute |= 1u;
    if (skew) seq_advance(&tg_S, (uint32_t)skew, &LIVE);
    block(lookahead);
    for (b = 0; b < pre; b++) block(lookahead);
    held_at_req = nact + drum_act;
    nsnap = nact < 31 ? nact : 31;
    memcpy(snap, act, (size_t)nsnap * sizeof snap[0]);
    snap_ended = 0;
    if (req == P_PANIC || req == P_PANIC2) seq_key_panic(&tg_S, 0);
    if (req == P_PANIC2) seq_key_panic(&tg_S, 0);
    if (req == P_ALLOFF) seq_key_all_off(&tg_S, 0);
    for (b = 0; b < 5; b++) {
        block(lookahead);
        if (b == 1) snap_ended1 = snap_ended;      /* two blocks on: the request's block and the look-ahead's next */
    }
    held_before_stop = nact + drum_act;
    seq_stop(&tg_S);
    for (b = 0; b < 6; b++) block(lookahead);
    return nact || orphan || drum_act;
}
int main(void)
{
    int bad_ctl = 0, bad = 0, bad_off = 0, bad2 = 0, kept = 0, kept_n = 0, n = 0, la, gate, pre, skew, kit;
    for (la = 0; la < 2; la++)              /* live (no look-ahead) and ahead mode */
        for (kit = 0; kit < 2; kit++)
            for (gate = 30; gate <= 100; gate += 70)
                for (skew = 0; skew < 256; skew += 51)      /* the request at several phases inside a block */
                    for (pre = 8 + LA_PRE_Q; pre < 48 + LA_PRE_Q; pre++) {
                        if (kit && gate == 100) continue;     /* a kit has no hold */
                        bad_ctl += trial(la, gate, pre, skew, P_NONE, kit, 0);
                        bad += trial(la, gate, pre, skew, P_PANIC, kit, 0);
                        bad2 += trial(la, gate, pre, skew, P_PANIC2, kit, 0);
                        /* N16: a plain all-keys-off (track select) is not a panic; a held generator pad sounds on until the stop */
                        bad_off += trial(la, gate, pre, skew, P_ALLOFF, kit, 0);
                        if (!kit && gate == 100 && held_at_req) {   /* a pad was sounding when all-off came */
                            kept_n++;
                            kept += held_before_stop > 0;
                        }
                        n++;
                    }
    printf("panic trials %d: control (no panic) bad %d, panic bad %d, double panic bad %d, all-off bad %d, "
           "hold pad kept by all-off %d of %d\n", n, bad_ctl, bad, bad2, bad_off, kept, kept_n);
    TG_CHECK(bad_ctl == 0);
    TG_CHECK(bad == 0);
    TG_CHECK(bad2 == 0);
    TG_CHECK(bad_off == 0);
    TG_CHECK(kept == kept_n && kept_n >= 360);   /* of 480: 480 on the shipped catalogs, 384 on Calc III's at spin 142 */
    /* a panic really ends the hold pads sounding at the request, before the stop (the track plays on, so stars that fire
     * after the panic may sound again: Task 4's 16-star figures do, within the five blocks) */
    trial(1, 100, 20 + LA_PRE_Q, 0, P_NONE, 0, 0);                              /* (the check can fail: without a panic they hold) */
    TG_CHECK(nsnap > 0 && snap_ended1 != (1 << nsnap) - 1);
    trial(1, 100, 20 + LA_PRE_Q, 0, P_PANIC, 0, 0);
    TG_CHECK(nsnap > 0 && snap_ended1 == (1 << nsnap) - 1);
    /* a muted STARS track and a count-in: nothing may stick */
    for (la = 0; la < 2; la++)
        for (pre = 8 + LA_PRE_Q; pre < 20 + LA_PRE_Q; pre++) {
            TG_CHECK(trial(la, 100, pre, 0, P_PANIC, 0, 1) == 0);
            TG_CHECK(trial(la, 30, pre, 0, P_PANIC, 0, 2) == 0);
            TG_CHECK(trial(la, 100, (pre - LA_PRE_Q) % 4, 0, P_PANIC, 0, 2) == 0);
        }
    printf("ok la_panic\n");
    return 0;
}
