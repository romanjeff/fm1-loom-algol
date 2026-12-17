/* SPDX-License-Identifier: GPL-3.0-only */
/* S8: groove and swing on generator ticks (G2 to G7; G0, G0b and G1 need the note path and are added in Task 38).
 * The reference below never calls seq.c's gt_*: exact rationals in int64. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
static void tg_trace(const seq_t *s, int t, const gtrk_t *g);
#define GEN_TRACE(s, t, g) tg_trace((s), (t), (g))
#include "seq.c"
#define TG_QUANT 0                            /* the oracle: notes at their crossing tick (Stars unquantized) */
#include "gen_harness.h"
#include "gen_ref.h"

static const int TG_DET[8] = {GR_SWING, GR_LILT, GR_WEAVE, GR_STRETCH, GR_ACCENT, GR_LAZY, GR_PUSHPULL, GR_SWELL};
static const int TG_RND[3] = {GR_DRUNK, GR_JITTER, GR_SWAY};

/* due time (Q8) of tick k of sixteenth s on a grid of `six` per sixteenth, offsets v0, v1 in 1/99 tick:
 *   s*six + k*six/24 + six*v0/(24*99) + six*(v1-v0)/(24*99) * k/24, rounded once */
static int64_t tg_ref_due(int64_t six, int64_t s, int64_t k, int64_t v0, int64_t v1)
{
    const int64_t D = 24 * 99 * 24;
    int64_t num = s * six * D + six * k * 99 * 24 + six * v0 * 24 + six * (v1 - v0) * k;
    return num >= 0 ? (num + D / 2) / D : -((-num + D / 2) / D);
}
/* the rejected alternative: the whole sixteenth shifted by its own offset (no interpolation) */
static int64_t tg_wrong_due(int64_t six, int64_t s, int64_t k, int64_t v0)
{
    const int64_t D = 24 * 99 * 24;
    int64_t num = s * six * D + six * k * 99 * 24 + six * v0 * 24;
    return num >= 0 ? (num + D / 2) / D : -((-num + D / 2) / D);
}
static int tg_first_inversion(const int64_t *d, int n)     /* index i with d[i + 1] <= d[i], -1 if strictly increasing */
{
    int i;
    for (i = 0; i + 1 < n; i++)
        if (d[i + 1] <= d[i])
            return i;
    return -1;
}
static int tg_ref_v(int type, int64_t sx, int amt) { return GROOVE_T[type][sx & 15] * amt; }

static void t_g6_tables(void)
{
    int a, b, i, sa, sb, maxabs = 0, worst = 0;
    tg_cur = "g6_tables";
    TG_CHECK(GROOVE_T[GR_SWING][1] == 12 && GROOVE_T[GR_WEAVE][2] == 8 && GROOVE_T[GR_WEAVE][6] == -4);   /* pins the copy the law test reads */
    for (a = 0; a < NGROOVE; a++)
        for (i = 0; i < 16; i++) {
            int r = GROOVE_T[a][i] < 0 ? -GROOVE_T[a][i] : GROOVE_T[a][i];
            if (r > maxabs)
                maxabs = r;
        }
    TG_CHECK(maxabs <= 12);
    for (a = 0; a < NGROOVE; a++)                          /* a type and an amount change at the latch: any pair, any signs */
        for (b = 0; b < NGROOVE; b++)
            for (i = 0; i < 16; i++)
                for (sa = -1; sa <= 1; sa += 2)
                    for (sb = -1; sb <= 1; sb += 2) {
                        int d = sb * GROOVE_T[b][(i + 1) & 15] - sa * GROOVE_T[a][i];
                        if (d < worst)
                            worst = d;
                    }
    TG_CHECK(worst >= -20 && worst > -24);
    printf("ok %s (max |T| %d ticks, worst step down %d ticks)\n", tg_cur, maxabs, worst);
}

static void t_g6_floor(void)
{
    tg_cur = "g6_floor";
    TG_CHECK(gt_floor(1188, -1188) == 1188 - 1980);
    TG_CHECK(gt_floor(0, -1980) == -1980 && gt_floor(0, -1981) == -1980);
    TG_CHECK(gt_floor(500, 400) == 400 && gt_floor(-100, 100) == 100);
    printf("ok %s\n", tg_cur);
}

static void t_oracle_selftest(void)                        /* the order oracle can fail */
{
    static int64_t good[8 * 24], bad[8 * 24];
    int64_t six = tg_six_q8(300);
    int s, k, n = 0;
    tg_cur = "g6_oracle_selftest";
    for (s = 0; s < 8; s++)
        for (k = 0; k < 24; k++, n++) {
            int v0 = tg_ref_v(GR_SWING, s, 99), v1 = tg_ref_v(GR_SWING, s + 1, 99);
            good[n] = tg_ref_due(six, s, k, v0, v1);
            bad[n] = tg_wrong_due(six, s, k, v0);
        }
    TG_CHECK(tg_first_inversion(good, n) < 0);             /* the warp keeps the order at swing +99 ... */
    TG_CHECK(tg_first_inversion(bad, n) >= 0);             /* ... and a whole-sixteenth shift does not: the check is live */
    printf("ok %s (the shift inverts at tick %d)\n", tg_cur, tg_first_inversion(bad, n));
}

/* G2: the timing law, deterministic types, fixed settings: logged v0 and v1 are the tables times the amount, the due
 * time is the reference's within a sample, strictly increasing, within one stretch of itself */
static void tg_law_run(int type, int amt, int bpm, int bars)
{
    static int64_t due[40000];
    int64_t six = tg_six_q8(bpm);
    int i;
    tg_reset();
    tg_S.bpm = (float)bpm;
    tg_S.groove_type = (uint8_t)type;
    tg_P.pat[0][0].groove = (int8_t)amt;
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_start();
    tg_run_blocks((uint32_t)((int64_t)bars * 16 * six / 256));
    TG_CHECK(tg_ntick > 24 * (bars * 16 - 3));
    for (i = 0; i < tg_ntick; i++) {
        const tg_tick_t *e = &tg_tick[i];
        int v0 = tg_ref_v(type, e->s, amt), v1 = tg_ref_v(type, (int64_t)e->s + 1, amt);
        due[i] = (int64_t)e->now * 256 + e->next;
        TG_CHECK((int64_t)e->s * 24 + e->k == i);
        TG_CHECK(e->v0 == v0 && e->v1 == v1);
        TG_CHECK(tg_abs64(due[i] - tg_ref_due(six, e->s, e->k, v0, v1)) <= 256);
        TG_CHECK(e->next < 8 * 256 && -(int64_t)e->next <= 264 * 256);
    }
    TG_CHECK(tg_first_inversion(due, tg_ntick) < 0);
}
static void t_g2_law(void)
{
    static const int amts[4] = {-99, -50, 50, 99};
    static const int bpms[2] = {120, 300};
    int a, b, c;
    tg_cur = "g2_law";
    for (a = 0; a < 8; a++)
        for (b = 0; b < 4; b++)
            for (c = 0; c < 2; c++)
                tg_law_run(TG_DET[a], amts[b], bpms[c], 4);
    printf("ok %s\n", tg_cur);
}

/* G3: the random types roll from a stateless hash: two runs from the top are identical, a step track with a random
 * groove of its own (it draws from its own tr->rng) changes nothing, the rolls stay in range */
typedef struct { int64_t due; uint32_t s; int16_t v0, v1; uint8_t k; } tg_pt_t;
static int tg_save(tg_pt_t *a, int cap)
{
    int i, n = tg_ntick < cap ? tg_ntick : cap;
    for (i = 0; i < n; i++) {
        a[i].due = (int64_t)tg_tick[i].now * 256 + tg_tick[i].next;
        a[i].s = tg_tick[i].s;
        a[i].v0 = tg_tick[i].v0;
        a[i].v1 = tg_tick[i].v1;
        a[i].k = tg_tick[i].k;
    }
    return n;
}
static int tg_rnd_run(int type, int amt, int with_steps, tg_pt_t *a, int cap)
{
    int p;
    tg_reset();
    tg_S.bpm = 150.0f;
    tg_S.groove_type = (uint8_t)type;
    tg_P.pat[0][0].groove = (int8_t)amt;
    tg_par[0][TP_PLAYER] = PL_STARS;
    if (with_steps) {
        tg_P.pat[3][0].groove = 99;
        for (p = 0; p < 16; p++) {
            tg_P.pat[3][0].st[p].note[0] = 60;
            tg_P.pat[3][0].st[p].vel = 100;
        }
        tg_S.t[3].rng ^= 0x5A5A5A5Au;
    }
    tg_start();
    tg_run_blocks(4u * 16u * 4410u);                       /* four bars at 150 BPM */
    return tg_save(a, cap);
}
static void t_g3_random(void)
{
    static tg_pt_t a[4000], b[4000], c[4000];
    static const int amts[2] = {99, -50};
    int i, j, k, na, nb, nc, nonzero;
    tg_cur = "g3_random";
    for (i = 0; i < 3; i++)
        for (j = 0; j < 2; j++) {
            int type = TG_RND[i], amt = amts[j];
            na = tg_rnd_run(type, amt, 0, a, 4000);
            nb = tg_rnd_run(type, amt, 0, b, 4000);
            nc = tg_rnd_run(type, amt, 1, c, 4000);
            TG_CHECK(na > 24 * 60 && na == nb && na == nc);
            nonzero = 0;
            for (k = 0; k < na; k++) {
                int r = GROOVE_T[type][a[k].s & 15], lim = (r < 0 ? -r : r) * (amt < 0 ? -amt : amt);
                TG_CHECK(a[k].due == b[k].due && a[k].v0 == b[k].v0 && a[k].v1 == b[k].v1);   /* replay from the top */
                TG_CHECK(a[k].due == c[k].due && a[k].v0 == c[k].v0 && a[k].v1 == c[k].v1);   /* independent of tr->rng */
                TG_CHECK(a[k].v0 >= -lim && a[k].v0 <= lim);
                nonzero += a[k].v0 != 0;
            }
            TG_CHECK(nonzero > na / 4);                    /* it does roll */
        }
    printf("ok %s\n", tg_cur);
}
static void t_g3_hash(void)                                /* the hash is flat enough for the ranges in use (+-6) */
{
    int bucket[13] = {0}, i, t, s, lo = 1 << 30, hi = 0;
    tg_cur = "g3_hash";
    for (t = 0; t < 8; t++)
        for (s = 0; s < 12500; s++)
            bucket[gh_roll(gh3((uint32_t)t, (uint32_t)s, 1u), 6) + 6]++;
    for (i = 0; i < 13; i++) {
        if (bucket[i] < lo)
            lo = bucket[i];
        if (bucket[i] > hi)
            hi = bucket[i];
    }
    TG_CHECK(lo > 6900 && hi < 8460);                      /* 100,000 rolls: 7,692 expected a bucket, +-10 percent */
    printf("ok %s (buckets %d..%d)\n", tg_cur, lo, hi);
}

/* G4: tick 0 of a sixteenth gets exactly the offset of a step on that sixteenth (the same integer expression, spec
 * U4: for the deterministic types the random roll source is the only difference), and in the running sequencer the
 * two land together */
static void t_g4_tick0(void)
{
    static const int amts[4] = {-99, -50, 50, 99};
    int a, b, p, i;
    tg_cur = "g4_tick0";
    for (a = 0; a < 8; a++)
        for (b = 0; b < 4; b++) {
            tg_reset();
            tg_S.groove_type = (uint8_t)TG_DET[a];
            tg_P.pat[0][0].groove = (int8_t)amts[b];
            tg_P.pat[1][0].groove = (int8_t)amts[b];
            tg_S.gen_six = six_q8(&tg_S);
            for (p = 0; p < 16; p++) {
                int32_t so = step_off(&tg_S, 1, p, seq_step_q8(&tg_S, 1));
                int32_t go = (int32_t)(tg_S.gen_six / GEN_TICKS) * gt_v(&tg_S, 0, (uint32_t)p) / 99;
                TG_CHECK(so == go);
            }
        }
    for (a = 0; a < 8; a += 3) {                           /* in the running sequencer: a step a sixteenth on T2, the generator on T1 */
        tg_reset();
        tg_S.bpm = 120.0f;
        tg_S.groove_type = (uint8_t)TG_DET[a];
        tg_P.pat[0][0].groove = 99;
        tg_P.pat[1][0].groove = 99;
        for (p = 0; p < 16; p++) {
            tg_P.pat[1][0].st[p].note[0] = 60;
            tg_P.pat[1][0].st[p].vel = 100;
        }
        tg_par[0][TP_PLAYER] = PL_STARS;
        tg_start();
        tg_run_blocks(4u * 16u * TG_L16);
        for (i = 0; i < tg_ntick; i++) {
            const tg_tick_t *e = &tg_tick[i];
            tg_ev_t *on;
            if (e->k != 0 || e->s < 2)
                continue;
            on = tg_nth(E_ON, 1, (int)e->s);
            if (!on)
                continue;
            TG_CHECK(tg_abs64(((int64_t)e->now * 256 + e->next) - (int64_t)on->t * 256) <= 9 * 256);
        }
    }
    printf("ok %s\n", tg_cur);
}

/* G5: live changes of type and amount every 1 and every 3 sixteenths (all eleven types, amounts -99..99), at 120 and
 * 300 BPM: no tick lost, doubled or reordered (strict increase of the absolute due times, the independent check),
 * within one stretch, never closer than the slope floor allows, never more than GEN_CAP ticks a call */
static uint32_t tg_rng_state;
static uint32_t tg_rand(void)
{
    tg_rng_state = tg_rng_state * 1664525u + 1013904223u;
    return tg_rng_state >> 8;
}
static uint32_t g5_last, g5_every, g5_cnt;
static void g5_hook(void)
{
    static const int amts[6] = {-99, -50, 0, 20, 50, 99};
    if (tg_S.step_tick == g5_last)
        return;
    g5_last = tg_S.step_tick;
    if (++g5_cnt % g5_every)
        return;
    tg_S.groove_type = (uint8_t)(tg_rand() % NGROOVE);
    tg_P.pat[0][0].groove = (int8_t)amts[tg_rand() % 6u];
}
static void tg_g5_run(int bpm, uint32_t every, int bars)
{
    static int64_t due[40000];
    int64_t six = tg_six_q8(bpm), tq = six / 24;
    int i, run = 0, maxrun = 0;
    tg_reset();
    tg_S.bpm = (float)bpm;
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_rng_state = 12345u + (uint32_t)bpm;
    g5_last = 0xFFFFFFFFu;
    g5_every = every;
    g5_cnt = 0;
    tg_hook = g5_hook;
    tg_start();
    tg_run_blocks((uint32_t)((int64_t)bars * 16 * six / 256));
    TG_CHECK(tg_ntick > 24 * (bars * 16 - 3));
    for (i = 0; i < tg_ntick; i++) {
        const tg_tick_t *e = &tg_tick[i];
        due[i] = (int64_t)e->now * 256 + e->next;
        TG_CHECK((int64_t)e->s * 24 + e->k == i);
        TG_CHECK(e->next < 8 * 256 && -(int64_t)e->next <= 264 * 256);
        TG_CHECK(e->v0 >= -1188 && e->v0 <= 1188 && e->v1 >= e->v0 - 1980);
        if (i > 0) {
            TG_CHECK(due[i] > due[i - 1]);
            TG_CHECK(due[i] - due[i - 1] >= tq / 6 - 512);
        }
        run = i > 0 && tg_tick[i - 1].adv == e->adv ? run + 1 : 1;
        if (run > maxrun)
            maxrun = run;
    }
    TG_CHECK(tg_first_inversion(due, tg_ntick) < 0);
    TG_CHECK(maxrun <= GEN_CAP);
    printf("   %3d BPM, change every %u sixteenths: max %d ticks in one call\n", bpm, (unsigned)every, maxrun);
}
static void t_g5_live(void)
{
    tg_cur = "g5_live";
    tg_g5_run(120, 1, 40);
    tg_g5_run(120, 3, 40);
    tg_g5_run(300, 1, 40);
    tg_g5_run(300, 3, 40);
    printf("ok %s\n", tg_cur);
}

/* G7: with the groove on, the cursor stays within the offset and the lateness of the grid at every boundary: at most
 * 12 ticks (the largest table entry) plus the stretch (3 ticks at 300 BPM) */
static void tg_g7_run(int bpm, int type, int amt)
{
    static uint32_t stp[20000];
    int64_t six = tg_six_q8(bpm);
    int ns, s, i = 0;
    tg_reset();
    tg_S.bpm = (float)bpm;
    tg_S.groove_type = (uint8_t)type;
    tg_P.pat[0][0].groove = (int8_t)amt;
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_start();
    tg_run_blocks((uint32_t)(16 * 16 * six / 256));
    ns = tg_steps_of(1, stp, 20000);
    for (s = 2; s < ns - 3; s++) {
        int f, d;
        while (i < tg_ntick && tg_tick[i].now <= stp[s])
            i++;
        f = i;
        d = f - 24 * s;
        TG_CHECK(d >= -15 && d <= 15);
    }
}
static void t_g7_count(void)
{
    tg_cur = "g7_count";
    tg_g7_run(300, GR_SWING, 99);
    tg_g7_run(300, GR_SWING, -99);
    tg_g7_run(120, GR_WEAVE, 99);
    tg_g7_run(60, GR_SWELL, 50);
    printf("ok %s\n", tg_cur);
}

static ref_ev_t g_ref[20000];
static tg_ev_t *g_ons[20000];

/* G0 and G0b: amount 0 reproduces the prototype exactly, for every groove type; and the type is inert at amount 0
 * (the note events, with their sample times, hash identically for all eleven types) */
static void t_g0_amount0(void)
{
    int type, i, nt, nref, non;
    uint32_t sig0 = 0;
    int64_t six = tg_six_q8(120);
    tg_sp_t p = TG_SP0;
    tg_spins();
    tg_cur = "g0_amount0";
    p.spin = tg_spin_mid;
    for (type = 0; type < NGROOVE; type++) {
        tg_reset();
        tg_S.groove_type = (uint8_t)type;
        tg_P.pat[0][0].groove = 0;
        tg_par[0][TP_PLAYER] = PL_STARS;
        tg_stars(0, &p);
        tg_start();
        tg_run_blocks(8u * 16u * TG_L16);
        nt = tg_ticks_of(0);
        nref = tg_ref(0, (uint32_t)nt, g_ref, 20000);
        non = tg_gen_ons(0, g_ons, 20000);
        TG_CHECK(nref >= 20 && non == nref);
        for (i = 0; i < nref; i++) {
            int64_t due = tg_tnom_q8(six, g_ref[i].tick), at = (int64_t)g_ons[i]->t * 256;
            TG_CHECK(g_ons[i]->a == g_ref[i].pitch && g_ons[i]->b == g_ref[i].vel);
            TG_CHECK(g_ons[i]->tag == (TAG_GEN | g_ref[i].star));
            TG_CHECK(at + 8 * 256 >= due && at <= due + 264 * 256);
            if (g_ref[i].tick % 24 == 0)
                TG_CHECK(at + 8 * 256 >= due && at <= due + 8 * 256);
        }
        for (i = 0; i < tg_ntick; i++)
            TG_CHECK(tg_tick[i].v0 == 0 && tg_tick[i].v1 == 0);
        if (type == 0)
            sig0 = tg_sig(0);
        else
            TG_CHECK(tg_sig(0) == sig0);
    }
    printf("ok %s\n", tg_cur);
}

/* G1: with the groove on the notes are the prototype's (star, pitch, gate) and only time and velocity move; velocity
 * is the interpolated GROOVE_V entry times |amount| / 99 (exact for the types without a random velocity, bounded for
 * the others) */
static int tg_exp_vel(int type, int amt, uint32_t tick, int vel)
{
    uint32_t s = tick / 24u, k = tick % 24u;
    int r = (GROOVE_V[type][s & 15] * (int)(24u - k) + GROOVE_V[type][(s + 1u) & 15] * (int)k) / 24;
    vel += r * (amt < 0 ? -amt : amt) / 99;
    return vel < 1 ? 1 : vel > 127 ? 127 : vel;
}
static void t_g1_content(void)
{
    static const int amts[4] = {-99, -50, 50, 99};
    int64_t six = tg_six_q8(120);
    tg_sp_t p = TG_SP0;
    int type, a, i, nt, nref, non, vdet;
    tg_cur = "g1_content";
    tg_spins();
    p.spin = tg_spin_mid;
    p.gate = 60;
    for (type = 0; type < NGROOVE; type++)
        for (a = 0; a < 4; a++) {
            vdet = !(GROOVE_RND_V >> type & 1u);
            tg_reset();
            tg_S.groove_type = (uint8_t)type;
            tg_P.pat[0][0].groove = (int8_t)amts[a];
            tg_par[0][TP_PLAYER] = PL_STARS;
            tg_stars(0, &p);
            tg_start();
            tg_run_blocks(8u * 16u * TG_L16);
            nt = tg_ticks_of(0);
            nref = tg_ref(0, (uint32_t)nt, g_ref, 20000);
            non = tg_gen_ons(0, g_ons, 20000);
            TG_CHECK(nref >= 20 && non == nref);
            for (i = 0; i < nref; i++) {
                int ev = tg_exp_vel(type, amts[a], g_ref[i].tick, g_ref[i].vel);
                TG_CHECK(g_ons[i]->a == g_ref[i].pitch && g_ons[i]->tag == (TAG_GEN | g_ref[i].star));
                if (vdet)
                    TG_CHECK(g_ons[i]->b == ev);
                else
                    TG_CHECK(g_ons[i]->b - g_ref[i].vel <= 24 && g_ref[i].vel - g_ons[i]->b <= 24 && g_ons[i]->b >= 1 && g_ons[i]->b <= 127);
            }
            tg_gates(0, six, tg_S.gen[0].cfg.gate_ticks);
        }
    printf("ok %s\n", tg_cur);
}

int main(void)
{
    t_g6_tables();
    t_g6_floor();
    t_oracle_selftest();
    t_g2_law();
    t_g3_hash();
    t_g3_random();
    t_g4_tick0();
    t_g5_live();
    t_g7_count();
    t_g0_amount0();
    t_g1_content();
    printf("all generator groove tests passed\n");
    return 0;
}
