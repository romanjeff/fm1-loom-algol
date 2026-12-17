/* SPDX-License-Identifier: GPL-3.0-only */
/* S7: the generator timer inside the real sequencer. The sequencer is #included (white box). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
static void tg_trace(const seq_t *s, int t, const gtrk_t *g);
#define GEN_TRACE(s, t, g) tg_trace((s), (t), (g))
#include "seq.c"
#include "gen_harness.h"

static void t_types(void)
{
    int t;
    tg_cur = "types";
    TG_CHECK(sizeof(gtrk_t) == 16 && GEN_SNAP_B == 30);
    TG_CHECK(PL_RAND == 4 && PL_EUCLID == 5 && PL_STARS == 6 && PL_NEBULA == 7 && PL_TURING == 8 && PL_GRIDS == 9 &&
             NPL == 13 + MOD_FUGUE);   /* (14: the fugue's 13, with its module) */
    TG_CHECK(GEN_TICKS == 24 && GEN_CAP == 20);
    TG_CHECK(TAG_GEN == 0x500u && GEN_IS_TAG(TAG_GEN | 7u) && GEN_IS_TAG(TAG_GEN | 0xFFu));
    TG_CHECK(!GEN_IS_TAG(TAG_FILL | 0x7Fu) && !GEN_IS_TAG(TAG_STEP) && !GEN_IS_TAG(TAG_KEY | 60u));
    tg_reset();
    for (t = 0; t < NTRK; t++)
        TG_CHECK(tg_S.gt[t].next == GEN_NONE);
    TG_CHECK(tg_S.gen_mask == 0 && tg_S.gen_six == 0);
    printf("ok %s\n", tg_cur);
}

static void t_s7_idle(void)           /* no STARS track: no cursor, no tick, nothing armed */
{
    tg_cur = "s7_idle";
    tg_reset();
    tg_start();
    tg_run_blocks(100000);
    TG_CHECK(tg_ntick == 0 && tg_S.gen_mask == 0);
    printf("ok %s\n", tg_cur);
}

/* 24 ticks a sixteenth, in order, none lost, on an independent grid and on the sequencer's own sixteenth clock
 * (the step events of T2, one a sixteenth), within one stretch of their time */
static void tg_fixed_one(int bpm, int bars)
{
    static uint32_t stp[20000];
    int64_t six = tg_six_q8(bpm);
    int i, ns;
    tg_reset();
    tg_S.bpm = (float)bpm;
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_start();
    tg_run_blocks((uint32_t)((int64_t)bars * 16 * six / 256));
    ns = tg_steps_of(1, stp, 20000);
    TG_CHECK(ns >= bars * 16 - 1);
    TG_CHECK(tg_ticks_of(0) == tg_ntick && tg_ntick > 24 * (bars * 16 - 2));
    for (i = 0; i < tg_ntick; i++) {
        const tg_tick_t *e = &tg_tick[i];
        int64_t due = (int64_t)e->now * 256 + e->next, n = (int64_t)e->s * 24 + e->k;
        TG_CHECK(n == i);
        TG_CHECK(e->next < 8 * 256 && -(int64_t)e->next <= 264 * 256);
        TG_CHECK(tg_abs64(due - tg_tnom_q8(six, n)) <= 256);
        if (e->s + 1 < (uint32_t)ns) {
            int64_t t0 = (int64_t)stp[e->s] * 256, t1 = (int64_t)stp[e->s + 1] * 256;
            TG_CHECK(tg_abs64(due - (t0 + (int64_t)e->k * ((t1 - t0) / 24))) <= 9 * 256);
        }
    }
    TG_CHECK(tg_abs64(tg_ntick - tg_count_due(six, (int64_t)tg_now * 256 + 8 * 256)) <= 1);
}
static void t_s7_fixed(void)
{
    static const int bpms[5] = {20, 60, 120, 200, 300};
    int i;
    tg_cur = "s7_fixed";
    for (i = 0; i < 5; i++)
        tg_fixed_one(bpms[i], 16);
    printf("ok %s\n", tg_cur);
}

/* the same under a tempo ramp (the tempo changes every block; each sixteenth is laid out at the tempo latched at its
 * boundary, so the ticks must follow the step clock, whatever it does) */
static void tg_ramp_one(float b0, float b1, uint32_t total)
{
    static uint32_t stp[20000];
    uint32_t done = 0;
    int i, ns;
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_S.bpm = b0;
    tg_start();
    while (done < total) {
        uint32_t b = total - done < 256u ? total - done : 256u;
        tg_S.bpm = b0 + (b1 - b0) * (float)done / (float)total;
        tg_run(b);
        done += b;
    }
    ns = tg_steps_of(1, stp, 20000);
    TG_CHECK(ns > 40 && tg_ntick > 24 * (ns - 3));
    for (i = 0; i < tg_ntick; i++) {
        const tg_tick_t *e = &tg_tick[i];
        int64_t due = (int64_t)e->now * 256 + e->next;
        TG_CHECK((int64_t)e->s * 24 + e->k == i);
        TG_CHECK(e->next < 8 * 256 && -(int64_t)e->next <= 264 * 256);
        if (e->s + 1 < (uint32_t)ns) {
            int64_t t0 = (int64_t)stp[e->s] * 256, t1 = (int64_t)stp[e->s + 1] * 256;
            TG_CHECK(tg_abs64(due - (t0 + (int64_t)e->k * ((t1 - t0) / 24))) <= 9 * 256);
        }
    }
}
static void t_s7_ramp(void)
{
    tg_cur = "s7_ramp";
    tg_ramp_one(100.0f, 140.0f, 1200000u);
    tg_ramp_one(300.0f, 60.0f, 1200000u);
    tg_ramp_one(40.0f, 240.0f, 1200000u);
    printf("ok %s\n", tg_cur);
}

/* a track that becomes STARS in the middle of a sixteenth starts on the next boundary, on that sixteenth's tick 0 */
static void t_s7_enter(void)
{
    uint32_t m;
    tg_cur = "s7_enter";
    tg_reset();
    tg_start();
    tg_run(20u * TG_L16 + 3000u);
    TG_CHECK(tg_ntick == 0);
    tg_par[2][TP_PLAYER] = PL_STARS;
    m = tg_S.step_tick;                       /* sixteenths begun so far: the next one has this index */
    tg_run_blocks(2u * TG_L16);
    TG_CHECK(tg_ntick >= 24 && tg_tick[0].t == 2 && tg_tick[0].s == m && tg_tick[0].k == 0);
    TG_CHECK((unsigned)tg_S.gen_mask == (1u << 2));
    printf("ok %s\n", tg_cur);
}

/* the cap: a cursor three sixteenths behind (300 BPM: ticks are 92 samples) fires exactly GEN_CAP ticks per call, keeps
 * the rest (the next time is absolute, so nothing is lost) and catches up in whole calls */
static void t_s7_cap(void)
{
    int i, calls = 0, before;
    uint32_t n0;
    tg_cur = "s7_cap";
    tg_reset();
    tg_S.bpm = 300.0f;
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_start();
    tg_run_blocks(9u * 2205u);
    TG_CHECK(tg_S.step_tick >= 9u);
    tg_ntick = 0;
    tg_S.gt[0].s = tg_S.step_tick - 4u;
    tg_S.gt[0].k = 0;
    tg_S.gt[0].v0 = tg_S.gt[0].v1 = 0;
    tg_S.gt[0].next = gt_time(&tg_S, &tg_S.gt[0]);
    n0 = tg_S.gt[0].s * 24u;
    TG_CHECK(tg_S.gt[0].next < -(int32_t)(2 * 2205 * 256));
    do {
        before = tg_ntick;
        tg_step_once(0);
        TG_CHECK(tg_ntick - before <= GEN_CAP);
        if (calls == 0)
            TG_CHECK(tg_ntick - before == GEN_CAP);
        calls++;
    } while (tg_S.gt[0].next < (int32_t)SEQ_DUE && calls < 30);
    TG_CHECK(calls >= 4 && calls < 30);
    for (i = 0; i < tg_ntick; i++)
        TG_CHECK(tg_tick[i].s * 24u + tg_tick[i].k == n0 + (uint32_t)i);
    printf("ok %s (%d calls, %d ticks)\n", tg_cur, calls, tg_ntick);
}

/* (Nebula round: Task 6's t_neb_stub_tick went with Task 7, which gave NEBULA its own path: tests/host/gen_neb_test.c) */

int main(void)
{
    t_types();
    t_s7_idle();
    t_s7_fixed();
    t_s7_ramp();
    t_s7_enter();
    t_s7_cap();
    printf("all generator timer tests passed\n");
    return 0;
}
