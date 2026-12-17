/* SPDX-License-Identifier: MPL-2.0 */
/* The packs' shared voice (dsp/pack.c) on its own: the train's timing (free, synced, tempo changes, count, held), the
 * cores (alternation, one at a time, the cut), the layers' bounds, no core, the jitter's seed, the view. Linked with
 * dsp/sample.c alone (the factory set built in: the pack cores are the recordings Task 4 imported, app/samples/fiber/).
 *   tests/host/pack_test.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <stddef.h>
#include "pack.h"
#define SMP_PKC_ONLY                             /* (samples.h: the pack cores' enum, PKC_*, not the tables) */
#include "samples.h"
#include "pack_kit.h"                               /* pack_band: the sewing bands (t_div_x) */

static int bad;
static void check(const char *what, int ok)
{
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    bad |= !ok;
}

static pk_patch_t quiet(void)                    /* a core and nothing else, a free train at 10 Hz */
{
    pk_patch_t p;
    memset(&p, 0, sizeof p);
    p.core_a = PKC_STITCH_H;
    p.core_b = PKC_STITCH_L;
    p.core_gain = 0.8f;
    p.b_gain = 1.0f;
    p.train.rate_hz = 10.0f;
    p.motor_hz = 120.0f;
    p.res_hz = 1000.0f;
    p.res_q = 2.0f;
    p.noise_hz = 3000.0f;
    p.noise_bw = 1.0f;
    p.noise_len = 0.05f;
    p.thump_hz = 60.0f;
    p.thump_len = 0.1f;
    return p;
}

#define MAXON 64
/* render one sample at a time for len samples (held for the first hold samples, the tempo bpm2 from sample at on):
 * the onsets' sample indices into on[] (their count returned), *end the sample it ended at (-1: still on) */
static int onsets(pk_voice_t *v, smp_cache_t *c, float bpm, float bpm2, int at, int hold, int len, int32_t *on,
                  int *end)
{
    int k = 0;
    uint8_t ev = v->events;
    *end = -1;
    for (int i = 0; i < len; i++) {
        float x = 0.0f;
        int r = pk_render(v, c, i < at ? bpm : bpm2, i < hold, &x, 1);
        if (v->events != ev) {
            ev = v->events;
            if (k < MAXON)
                on[k++] = i;
        }
        if (!r) {
            *end = i;
            break;
        }
    }
    return k;
}

static void t_period_free(void)
{
    pk_train_t t = {10.0f, 0, 0, 0, 0.0f, 0};
    float a = pk_period_s(&t, 120.0f);
    t.rate_hz = 1000.0f;
    float b = pk_period_s(&t, 120.0f);
    t.rate_hz = 0.0f;
    float z = pk_period_s(&t, 120.0f);
    t.rate_hz = -5.0f;
    float n = pk_period_s(&t, 120.0f);
    check("t_period_free: 10 Hz -> 0.1 s, the tempo ignored", fabsf(a - 0.1f) < 1e-6f);
    check("  1000 Hz -> held at 8 ms; 0 and negative -> finite, within 8 ms .. 20 s",
          b == PK_PERIOD_MIN && isfinite(z) && z >= PK_PERIOD_MIN && z <= PK_PERIOD_MAX && isfinite(n) &&
          n >= PK_PERIOD_MIN && n <= PK_PERIOD_MAX);
}

static void t_train_sync_120(void)
{
    static smp_cache_t c;
    pk_voice_t v;
    pk_patch_t p = quiet();
    int32_t on[MAXON];
    int end;
    p.train.div = 3;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    int k = onsets(&v, &c, 120.0f, 120.0f, 0, 1 << 30, 11100, on, &end);
    check("t_train_sync_120: div 3 at 120 BPM = 0.125 s", fabsf(pk_period_s(&p.train, 120.0f) - 0.125f) < 1e-6f);
    check("  onsets at 0, 5512, 11025 (+-1)", k == 3 && on[0] == 0 && abs(on[1] - 5512) <= 1 && abs(on[2] - 11025) <= 1);
    if (k == 3)
        printf("       (onsets %d %d %d)\n", (int)on[0], (int)on[1], (int)on[2]);
}

static void t_train_sync_edges(void)
{
    int ok = 1, gaps = 1;
    static smp_cache_t c;
    for (int b = 0; b < 2; b++)
        for (int d = 1; d <= PK_NDIV; d++) {
            float bpm = b ? 400.0f : 20.0f;
            pk_train_t t = {10.0f, (uint8_t)d, 0, 0, 0.0f, 0};
            float s = pk_period_s(&t, bpm);
            ok &= isfinite(s) && s >= PK_PERIOD_MIN && s <= PK_PERIOD_MAX;
            if (b) {                              /* at 400 BPM: the onsets' gaps are the period, never under 8 ms */
                pk_voice_t v;
                pk_patch_t p = quiet();
                int32_t on[MAXON];
                int end;
                p.train.div = (uint8_t)d;
                smp_cache_reset(&c);
                pk_start(&v, &p, bpm, 3);
                int k = onsets(&v, &c, bpm, bpm, 0, 1 << 30, 44100, on, &end);
                for (int i = 1; i < k; i++)
                    gaps &= on[i] - on[i - 1] >= (int)(PK_PERIOD_MIN * PK_SR) &&
                            abs(on[i] - on[i - 1] - (int)(s * PK_SR + 0.5f)) <= 1;
                gaps &= k >= 2;
            }
        }
    {
        pk_train_t t = {10.0f, 9, 0, 0, 0.0f, 0};    /* out of range: the last division; a silly tempo: finite */
        float s1 = pk_period_s(&t, 120.0f), s2 = pk_period_s(&t, 0.0f), s3 = pk_period_s(&t, 1e9f);
        ok &= isfinite(s1) && isfinite(s2) && isfinite(s3) && s2 >= PK_PERIOD_MIN && s3 >= PK_PERIOD_MIN &&
              s2 <= PK_PERIOD_MAX;
    }
    check("t_train_sync_edges: 20 and 400 BPM, all 8 divisions: >= 8 ms, finite", ok);
    check("  at 400 BPM each division's onsets are its period apart (+-1)", gaps);
}

static void t_train_tempo_change(void)
{
    static smp_cache_t c;
    pk_voice_t v;
    pk_patch_t p = quiet();
    int32_t on[MAXON];
    int end;
    p.train.div = 3;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    /* 120 BPM until the third onset (11025), then 60 */
    int k = onsets(&v, &c, 120.0f, 60.0f, 11030, 1 << 30, 40000, on, &end);
    check("t_train_tempo_change: 120 -> 60 while held: the next gap doubles (5512.5 -> 11025, +-1)",
          k >= 5 && abs(on[1] - on[0] - 5512) <= 1 && abs(on[4] - on[3] - 11025) <= 1);
    /* the gap in progress at the change (5 samples gone of 5512.5) is rescaled: 5 + 5507.5 x 2 = 11020 */
    check("  the gap in progress rescaled at the change (on[3] - on[2] = 11020, +-1)",
          k >= 5 && abs(on[3] - on[2] - 11020) <= 1);
    if (k >= 5)
        printf("       (gaps %d %d %d %d)\n", (int)(on[1] - on[0]), (int)(on[2] - on[1]), (int)(on[3] - on[2]),
               (int)(on[4] - on[3]));
}

/* (I2) synced with jitter: the onsets stay on the grid (no drift over 200 onsets); the jitter is the motor's only */
static void t_sync_jitter_grid(void)
{
    static smp_cache_t c;
    static int32_t on[256];
    pk_voice_t v;
    pk_patch_t p = quiet();
    int k = 0, worst = 0;
    p.train.div = 3;
    p.train.jitter = 0.08f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 5);
    uint8_t ev = 0;
    float x[64];
    for (int b = 0; b < 200 * 5513 / 64 + 2 && k < 200; b++) {
        memset(x, 0, sizeof x);
        for (int i = 0; i < 64; i++) {
            pk_render(&v, &c, 120.0f, 1, &x[i], 1);
            if (v.events != ev) {
                ev = v.events;
                on[k++] = b * 64 + i;
            }
        }
        if (v.events == 255)
            break;
    }
    for (int i = 0; i < k; i++) {
        int d = abs(on[i] - (int)((float)i * 5512.5f + 0.5f));
        worst = d > worst ? d : worst;
    }
    check("t_sync_jitter_grid: 1/16 at 120 BPM, jitter 0.08: 200 onsets each on the grid (+-1)", k == 200 && worst <= 1);
    printf("       (%d onsets, worst %d samples off the grid)\n", k, worst);
}

static void t_train_count(void)
{
    static smp_cache_t c;
    pk_voice_t v;
    pk_patch_t p = quiet();
    int32_t on[MAXON];
    int end;
    p.train.count = 3;
    p.train.rate_hz = 20.0f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    int k = onsets(&v, &c, 120.0f, 120.0f, 0, 0, 3 * 44100, on, &end);   /* (held 0 throughout: count rules) */
    check("t_train_count: 3 onsets, then the voice ends", k == 3 && end > on[2] && pk_core_active(&v) == 0);
}

static void t_train_held(void)
{
    static smp_cache_t c;
    pk_voice_t v;
    pk_patch_t p = quiet();
    int32_t on[MAXON];
    int end;
    p.motor_gain = 0.5f;
    p.noise_gain = 0.3f;
    p.res_gain = 0.3f;
    p.train.rate_hz = 20.0f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    int rel = 13230;                              /* released at 0.3 s */
    int k = onsets(&v, &c, 120.0f, 120.0f, 0, rel, 5 * 44100, on, &end);
    check("t_train_held: onsets while held (0.3 s at 20 Hz: 6), none after the release", k == 6 && on[k - 1] < rel);
    check("  ends within 0.5 s of the release", end >= rel && end - rel <= 22050);
    printf("       (ended %d samples after the release)\n", end - rel);
    /* a tap: released before the first render, it still makes its one onset */
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    k = onsets(&v, &c, 120.0f, 120.0f, 0, 0, 5 * 44100, on, &end);
    check("  a tap (held 0 from the start): one onset, then the end", k == 1 && end > 0);
}

static void t_alt(void)
{
    static smp_cache_t c;
    pk_voice_t v;
    pk_patch_t p = quiet();
    int seq = 0, n = 0, ok = 1;
    p.train.alt = 1;
    p.train.rate_hz = 20.0f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    uint8_t ev = 0;
    for (int i = 0; i < 44100 && n < 6; i++) {
        float x = 0.0f;
        pk_render(&v, &c, 120.0f, 1, &x, 1);
        if (v.events != ev) {
            pk_view_t w;
            ev = v.events;
            pk_view(&v, &w);
            ok &= (w.flags & PKV_CORE) != 0;
            seq |= ((w.flags & PKV_B) ? 1 : 0) << n;
            n++;
        }
    }
    check("t_alt: the onsets alternate a, b, a, b, a, b", ok && n == 6 && seq == 0x2A);
    /* alternate with no core b: core a every time */
    p.core_b = -1;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    ev = 0;
    seq = n = 0;
    for (int i = 0; i < 44100 && n < 4; i++) {
        float x = 0.0f;
        pk_render(&v, &c, 120.0f, 1, &x, 1);
        if (v.events != ev) {
            pk_view_t w;
            ev = v.events;
            pk_view(&v, &w);
            seq |= ((w.flags & PKV_B) ? 1 : 0) << n;
            seq |= ((w.flags & PKV_CORE) ? 0 : 1) << (n + 8);
            n++;
        }
    }
    check("  alternating with no core b: core a each time", n == 4 && seq == 0);
    /* core b at level 0: its onsets start no core (a core starts only at its own level) */
    p = quiet();
    p.train.alt = 1;
    p.train.rate_hz = 20.0f;
    p.b_gain = 0.0f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    ev = 0;
    seq = n = 0;
    for (int i = 0; i < 44100 && n < 4; i++) {
        float x = 0.0f;
        pk_render(&v, &c, 120.0f, 1, &x, 1);
        if (v.events != ev) {
            ev = v.events;
            seq |= pk_core_active(&v) << n;
            n++;
        }
    }
    check("  core b at level 0: a's onsets start a core, b's none", n == 4 && seq == 0x5);
}

static void t_core_cut(void)
{
    static smp_cache_t c;
    pk_voice_t v;
    pk_patch_t p = quiet();
    static float y[44100];
    int32_t on[MAXON];
    int k = 0, ok = 1;
    float jump = 0.0f, inner = 0.0f;
    p.core_a = PKC_PUNCH_A;                      /* 5512 samples at 22050 Hz: 0.25 s, longer than the 50 ms gap */
    p.core_gain = 1.0f;
    p.train.rate_hz = 20.0f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    memset(y, 0, sizeof y);
    uint8_t ev = 0;
    for (int i = 0; i < 44100; i++) {
        pk_render(&v, &c, 120.0f, 1, &y[i], 1);
        if (v.events != ev) {
            ev = v.events;
            if (k < MAXON)
                on[k++] = i;
            ok &= v.cpos < 4;                     /* the new core from its start: the one position restarted */
        }
        if (k >= 2)
            ok &= pk_core_active(&v);             /* one core sounding throughout (each cut by the next) */
    }
    for (int j = 1; j < k; j++)                   /* the step at each cut against the core's own steps */
        for (int i = on[j] - 1; i <= on[j] + 1; i++)
            jump = fmaxf(jump, fabsf(y[i] - y[i - 1]));
    for (int i = on[1] + 200; i < on[2] - 200; i++)
        inner = fmaxf(inner, fabsf(y[i] - y[i - 1]));
    check("t_core_cut: a new onset restarts the voice's one core (cut, not mixed): one core at a time",
          ok && k == 20 && sizeof(((pk_voice_t *)0)->cpos) == 4);
    /* the cut without the fade: the old core's output stops dead (a step of up to its level) */
    check("  the cut fades (2 ms): no step at an onset larger than the core's own largest", jump <= inner + 1e-3f);
    printf("       (step at the cuts %.4f, within a core %.4f)\n", (double)jump, (double)inner);
}

/* the cache taken while a core sounds (c 0 from then on): the core stops at once, fading (no step), not needed again */
static void t_cache_lost(void)
{
    static smp_cache_t c;
    pk_voice_t v;
    pk_patch_t p = quiet();
    static float y[4000];
    float jump = 0.0f, inner = 0.0f;
    int at = -1;
    p.core_a = PKC_PUNCH_A;
    p.core_gain = 1.0f;
    p.train.count = 1;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    memset(y, 0, sizeof y);
    for (int i = 0; i < 4000; i++) {
        if (at < 0 && i >= 1500 && fabsf(y[i - 1]) > 0.05f)
            at = i;                               /* (lost where the core is loud) */
        pk_render(&v, at < 0 ? &c : 0, 120.0f, 1, &y[i], 1);
    }
    for (int i = 200; i < at; i++)
        inner = fmaxf(inner, fabsf(y[i] - y[i - 1]));
    for (int i = at; i < 4000; i++)
        jump = fmaxf(jump, fabsf(y[i] - y[i - 1]));
    check("t_cache_lost: the cache taken mid-core: the core stops (no cache needed), fading, no step",
          at > 0 && !pk_core_active(&v) && jump <= inner + 1e-3f && fabsf(y[at + PK_XFADE + 2]) < 1e-6f);
    printf("       (lost at %d from %.3f; step after %.4f, within the core %.4f)\n", at, (double)y[at - 1],
           (double)jump, (double)inner);
}

/* (I3) the cache taken during a cut's fade (30 samples after an onset): no step either */
static void t_cut_cache_lost(void)
{
    static smp_cache_t c;
    pk_voice_t v;
    pk_patch_t p = quiet();
    static float y[8000];
    float jump = 0.0f, inner = 0.0f;
    int at = -1, k = 0;
    p.core_a = PKC_PUNCH_A;                      /* long: the second onset cuts it */
    p.core_gain = 1.0f;
    p.train.rate_hz = 20.0f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    memset(y, 0, sizeof y);
    uint8_t ev = 0;
    for (int i = 0; i < 8000; i++) {
        pk_render(&v, at < 0 || i < at ? &c : 0, 120.0f, 1, &y[i], 1);
        if (v.events != ev) {
            ev = v.events;
            if (++k == 2)
                at = i + 30;                      /* within the cut's 88 samples */
        }
    }
    for (int i = 200; i < 2205 - 10; i++)
        inner = fmaxf(inner, fabsf(y[i] - y[i - 1]));
    for (int i = at - 1; i < at + 200; i++)
        jump = fmaxf(jump, fabsf(y[i] - y[i - 1]));
    check("t_cut_cache_lost: the cache taken 30 samples into a cut's fade: no step", at > 0 && jump <= inner + 1e-3f);
    printf("       (step %.4f, within the core %.4f)\n", (double)jump, (double)inner);
}

/* (I1) the thump retriggers from phase 0 at each onset: no step at an onset, and each hit as loud as the first */
static void t_thump(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    static float y[44100];
    int32_t on[MAXON];
    int k = 0, ok = 1;
    float jump = 0.0f, inner = 0.0f, first = 0.0f;
    p.core_a = p.core_b = -1;
    p.thump_gain = 1.0f;
    p.thump_hz = 60.0f;
    p.thump_drop = 2.0f;
    p.thump_len = 0.3f;                           /* longer than the 50 ms gap: a residual at each onset */
    p.train.rate_hz = 20.0f;
    pk_start(&v, &p, 120.0f, 1);
    memset(y, 0, sizeof y);
    uint8_t ev = 0;
    for (int i = 0; i < 44100; i++) {
        pk_render(&v, 0, 120.0f, 1, &y[i], 1);
        if (v.events != ev) {
            ev = v.events;
            if (k < MAXON)
                on[k++] = i;
        }
    }
    for (int j = 0; j + 1 < k; j++) {
        float pk = 0.0f;
        for (int i = on[j] + 1; i < on[j + 1]; i++) {
            if (i > on[j] + 3 && i < on[j + 1] - 3)
                inner = fmaxf(inner, fabsf(y[i] - y[i - 1]));
            pk = fmaxf(pk, fabsf(y[i]));
        }
        if (j == 0)
            first = pk;
        ok &= pk > 0.5f * first;
        if (j)
            for (int i = on[j] - 1; i <= on[j] + 3; i++)
                jump = fmaxf(jump, fabsf(y[i] - y[i - 1]));
    }
    check("t_thump: retriggered at each onset (each gap's peak > half the first's)", k == 20 && ok && first > 0.3f);
    check("  from phase 0, the old one faded: no step at an onset beyond its own", jump <= inner + 1e-3f);
    printf("       (step at the onsets %.4f, within a hit %.4f)\n", (double)jump, (double)inner);
}

#ifndef PK_OLD
static float peak_in(const float *y, int a, int b)
{
    float pk = 0.0f;
    for (int i = a; i < b; i++)
        pk = fmaxf(pk, fabsf(y[i]));
    return pk;
}

/* the motor's own attack (the ruling): slow, 0.5 s; and the default, 10 ms */
static void t_motor_attack(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    static float y[88200];
    p.core_a = p.core_b = -1;
    p.motor_gain = 1.0f;
    p.motor_hz = 100.0f;
    p.motor_att = 0.5f;
    p.core_gain = 0.0f;                          /* (the motor alone: its level not shared) */
    p.train.rate_hz = 1.0f;
    pk_start(&v, &p, 120.0f, 1);
    memset(y, 0, sizeof y);
    for (int i = 0; i < 88200; i += 64)
        pk_render(&v, 0, 120.0f, 1, &y[i], 64);
    float early = peak_in(y, 0, 2205), late = peak_in(y, 86000, 88200);
    p.motor_att = 0.0f;
    pk_start(&v, &p, 120.0f, 1);
    memset(y, 0, sizeof y);
    for (int i = 0; i < 4410; i += 64)
        pk_render(&v, 0, 120.0f, 1, &y[i], 64);
    float dflt = peak_in(y, 1764, 2205);
    check("t_motor_attack: a 0.5 s attack: quiet at 50 ms, full by 2 s; the default (10 ms) full by 40 ms",
          early < 0.15f && late > 0.75f && dflt > 0.75f);
    printf("       (0.5 s: %.3f at 50 ms, %.3f at 2 s; default %.3f at 40 ms)\n", (double)early, (double)late,
           (double)dflt);
}

/* pk_set_motor: the pitch glides to the new one (no step), the level follows */
static void t_set_motor(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    static float y[22050];
    int zc = 0;
    p.core_a = p.core_b = -1;
    p.motor_gain = 0.5f;
    p.motor_hz = 100.0f;
    p.train.rate_hz = 1.0f;
    pk_start(&v, &p, 120.0f, 1);
    memset(y, 0, sizeof y);
    for (int i = 0; i < 22050; i += 64) {
        if (i >= 8820)
            pk_set_motor(&v, 400.0f, 0.8f);
        pk_render(&v, 0, 120.0f, 1, &y[i], 64 < 22050 - i ? 64 : 22050 - i);
    }
    float step = 0.0f;
    for (int i = 8800; i < 9500; i++)
        step = fmaxf(step, fabsf(y[i] - y[i - 1]));
    for (int i = 17640; i < 22050; i++)          /* the last 0.1 s: 400 Hz, two crossings a cycle */
        zc += (y[i - 1] < 0.0f) != (y[i] < 0.0f);
    float lvl = peak_in(y, 17640, 22050);
    check("t_set_motor: to 400 Hz (80 crossings in 0.1 s, +-6) and level 0.8, no step on the way",
          abs(zc - 80) <= 6 && lvl > 0.6f && lvl < 1.0f && step < 0.12f);
    printf("       (%d crossings, level %.3f, largest step %.4f)\n", zc, (double)lvl, (double)step);
}

/* the motor into the resonator (the fart engine's buzz): the resonator rings with it */
static void t_motor_res(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    static float a[22050], b[22050];
    double d = 0.0;
    p.core_a = p.core_b = -1;
    p.motor_gain = 0.4f;
    p.motor_hz = 200.0f;
    p.res_gain = 0.5f;
    p.res_hz = 200.0f;
    p.res_q = 10.0f;
    p.train.rate_hz = 0.5f;
    for (int r = 0; r < 2; r++) {
        float *y = r ? b : a;
        p.motor_res = (uint8_t)r;
        pk_start(&v, &p, 120.0f, 3);
        memset(y, 0, sizeof a);
        for (int i = 0; i < 22050; i += 64)
            pk_render(&v, 0, 120.0f, 1, &y[i], 64 < 22050 - i ? 64 : 22050 - i);
    }
    for (int i = 8820; i < 17640; i++)
        d += (double)((b[i] - a[i]) * (b[i] - a[i]));
    d = sqrt(d / 8820.0);
    check("t_motor_res: routed, the resonator rings with the motor (0.2..0.4 s, after the onset's ring)", d > 0.02);
    printf("       (rms of the difference %.4f)\n", d);
}

/* the resonator's strike (res_kick, Fiber Art Task 6 fix 1): its ring after an onset x (1 + 2 kick); 0 the usual */
static void t_res_kick(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    float pk[2];
    p.core_a = p.core_b = -1;
    p.res_gain = 0.3f;
    p.res_hz = 3000.0f;
    p.res_q = 40.0f;
    p.train.rate_hz = 0.5f;
    for (int r = 0; r < 2; r++) {
        float y[441] = {0};
        p.res_kick = r ? 1.0f : 0.0f;
        pk_start(&v, &p, 120.0f, 3);
        pk_render(&v, 0, 120.0f, 0, y, 441);
        pk[r] = 0.0f;
        for (int i = 0; i < 441; i++)
            pk[r] = y[i] > pk[r] ? y[i] : -y[i] > pk[r] ? -y[i] : pk[r];
    }
    check("t_res_kick: kick 1 strikes the ring 3x (2.9..3.1) the usual", pk[1] > 2.9f * pk[0] && pk[1] < 3.1f * pk[0]);
    printf("       (peaks %.4f, %.4f)\n", (double)pk[0], (double)pk[1]);
}

/* pk_onset_due: whether an onset falls in the next n samples (the caller offers a cache then) */
static void t_onset_due(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    float x[64] = {0};
    p.train.rate_hz = 10.0f;                      /* 4410 a gap */
    pk_start(&v, &p, 120.0f, 1);
    int a = pk_onset_due(&v, 1);
    pk_render(&v, 0, 120.0f, 1, x, 64);           /* the first onset; 4346 to the next */
    int b = pk_onset_due(&v, 4000), cc = pk_onset_due(&v, 4400), d = pk_onset_due(&v, 4347);
    pk_render(&v, 0, 120.0f, 0, x, 64);           /* released: none to come */
    int e = pk_onset_due(&v, 100000);
    check("t_onset_due: at the start; not in 4000, in 4400 (and 4347, exactly); none once released",
          a && !b && cc && d && !e);
}

/* the view's level is the voice's own, not the bus it adds into */
static void t_level_own(void)
{
    static smp_cache_t c;
    pk_voice_t v;
    pk_view_t w;
    pk_patch_t p = quiet();
    float x[64];
    p.core_gain = 0.05f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    for (int i = 0; i < 64; i++)
        x[i] = 0.9f;                              /* the bus, loud */
    for (int b = 0; b < 20; b++)
        pk_render(&v, &c, 120.0f, 1, x, 64);
    pk_view(&v, &w);
    check("t_level_own: a quiet voice on a loud bus shows its own level", w.level > 0 && w.level < 16);
    printf("       (level %d)\n", w.level);
}
#endif

static float run_peak(pk_patch_t *p, smp_cache_t *c, int secs, uint32_t seed, int *finite)
{
    pk_voice_t v;
    float buf[64], pk = 0.0f;
    pk_start(&v, p, 120.0f, seed);
    *finite = 1;
    for (int b = 0; b < secs * 44100 / 64; b++) {
        memset(buf, 0, sizeof buf);
        pk_render(&v, c, 120.0f, 1, buf, 64);
        for (int i = 0; i < 64; i++) {
            *finite &= isfinite(buf[i]);
            pk = fmaxf(pk, fabsf(buf[i]));
        }
    }
    return pk;
}

static void t_layers_bounded(void)
{
    static smp_cache_t c;
    pk_patch_t p = quiet();
    int fin, ok = 1;
    float worst = 0.0f;
    static const float hz[3] = {20.0f, 2000.0f, 40000.0f};
    p.core_gain = p.b_gain = p.motor_gain = p.res_gain = p.noise_gain = p.thump_gain = 1.0f;
    p.res_q = 1000.0f;
    p.noise_bw = 0.0f;
    p.noise_len = p.thump_len = 100.0f;
    p.thump_drop = 100.0f;
    p.train.rate_hz = 1000.0f;
    p.train.jitter = 5.0f;
    p.train.alt = 1;
    p.core_lp = 0.0f;
    p.semi = 48.0f;
    for (int f = 0; f < 3; f++) {
        p.motor_hz = p.res_hz = p.noise_hz = p.thump_hz = hz[f];
        p.motor_res = (uint8_t)(f & 1);          /* (the motor into the resonator too) */
        smp_cache_reset(&c);
        float pk = run_peak(&p, &c, 10, 7, &fin);
        ok &= fin;
        worst = fmaxf(worst, pk);
    }
    /* each layer alone at its maximum */
    for (int l = 0; l < 5; l++) {
        pk_patch_t q = p;
        q.core_gain = l == 0;
        q.motor_gain = l == 1;
        q.res_gain = l == 2;
        q.noise_gain = l == 3;
        q.thump_gain = l == 4;
        q.motor_hz = q.res_hz = q.noise_hz = 3000.0f;
        q.thump_hz = 90.0f;
        q.res_q = l == 2 ? 60.0f : 1.0f;
        smp_cache_reset(&c);
        float pk = run_peak(&q, &c, 2, 9, &fin);
        ok &= fin;
        worst = fmaxf(worst, pk);
    }
    check("t_layers_bounded: every layer at its maximum, 10 s: |x| <= 1.5, finite (and sounding)", ok && worst <= 1.5f && worst > 0.1f);
    printf("       (peak %.3f)\n", (double)worst);
}

static void t_no_core(void)
{
    pk_patch_t p = quiet();
    int fin;
    p.motor_gain = 0.4f;
    p.noise_gain = 0.4f;
    p.thump_gain = 0.4f;
    p.res_gain = 0.4f;
    p.train.rate_hz = 20.0f;
    float a = run_peak(&p, 0, 1, 1, &fin);       /* no cache */
    int ok = fin && a > 0.05f;
    p.core_a = p.core_b = -1;                     /* no core */
    {
        static smp_cache_t c;
        smp_cache_reset(&c);
        float b = run_peak(&p, &c, 1, 1, &fin);
        ok &= fin && b > 0.05f;
    }
    p.core_a = SMP_NPACK;                         /* a core that is not there */
    p.core_b = 100;
    {
        static smp_cache_t c;
        smp_cache_reset(&c);
        float b = run_peak(&p, &c, 1, 1, &fin);
        ok &= fin && b > 0.05f;
    }
    pk_voice_t v;
    float x[64] = {0};
    p.core_a = PKC_STITCH_H;
    pk_start(&v, &p, 120.0f, 1);
    pk_render(&v, 0, 120.0f, 1, x, 64);
    check("t_no_core: no cache, no core, an absent core: the layers sound", ok);
    check("  with no cache no core sounds (the cache is not needed)", !pk_core_active(&v));
}

static void t_jitter_seeded(void)
{
    static smp_cache_t c;
    pk_patch_t p = quiet();
    int32_t a[MAXON], b[MAXON], d[MAXON];
    int end, ka, kb, kd, same = 1, diff = 0, within = 1;
    p.train.jitter = 0.08f;
    p.train.rate_hz = 20.0f;
    pk_voice_t v;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 42);
    ka = onsets(&v, &c, 120.0f, 120.0f, 0, 1 << 30, 44100, a, &end);
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 42);
    kb = onsets(&v, &c, 120.0f, 120.0f, 0, 1 << 30, 44100, b, &end);
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 43);
    kd = onsets(&v, &c, 120.0f, 120.0f, 0, 1 << 30, 44100, d, &end);
    for (int i = 0; i < ka && i < kb; i++)
        same &= a[i] == b[i];
    for (int i = 0; i < ka && i < kd; i++)
        diff |= a[i] != d[i];
    for (int i = 1; i < ka; i++)
        within &= abs(a[i] - a[i - 1] - 2205) <= (int)(0.08f * 2205.0f) + 1;
    int varied = 0;
    for (int i = 2; i < ka; i++)
        varied |= a[i] - a[i - 1] != a[1] - a[0];
    check("t_jitter_seeded: the same seed, the same onsets; another seed, others", ka == kb && same && diff && ka > 15);
    check("  each gap within +-jitter of the period, and they vary", within && varied);
}

static void t_view(void)
{
    static smp_cache_t c;
    pk_voice_t v;
    pk_view_t w0, w1, w2, w3;
    pk_patch_t p = quiet();
    float x[64];
    p.train.rate_hz = 10.0f;                       /* 4410 samples a gap */
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    memset(x, 0, sizeof x);
    pk_render(&v, &c, 120.0f, 1, x, 64);          /* the first onset, at 0 */
    pk_view(&v, &w0);
    for (int i = 0; i < 34; i++)                   /* to ~2240: about half way */
        pk_render(&v, &c, 120.0f, 1, x, 64);
    pk_view(&v, &w1);
    for (int i = 0; i < 33; i++)                   /* to ~4350: near the gap's end */
        pk_render(&v, &c, 120.0f, 1, x, 64);
    pk_view(&v, &w2);
    check("t_view: one onset; the phase rises through the gap (0 .. ~128 .. ~255)",
          w0.events == 1 && w1.events == 1 && w2.events == 1 && w0.phase < 10 && w1.phase > 110 && w1.phase < 150 &&
          w2.phase > 240);
    check("  a core sounding, the train running, a level", (w0.flags & PKV_CORE) && (w0.flags & PKV_TRAIN) &&
          !(w0.flags & PKV_END) && w0.level > 0);
    for (int i = 0; i < 2000; i++)                 /* released: the end */
        if (!pk_render(&v, &c, 120.0f, 0, x, 64))
            break;
    pk_view(&v, &w3);
    check("  released and ended: PKV_END, no train, no core, level 0", (w3.flags & PKV_END) && !(w3.flags & PKV_TRAIN) &&
          !(w3.flags & PKV_CORE) && w3.level == 0);
}

/* the cost: a sewing voice with every layer on, 64-sample blocks, host time a sample (informative) */
static void t_cost(void)
{
    static smp_cache_t c;
    pk_voice_t v;
    pk_patch_t p = quiet();
    static float buf[64];
    p.motor_gain = p.res_gain = p.noise_gain = p.thump_gain = 0.3f;
    p.core_lp = 4000.0f;
    p.train.rate_hz = 15.0f;
    p.train.jitter = 0.05f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    clock_t t0 = clock();
    int n = 0;
    for (int r = 0; r < 200; r++)
        for (int b = 0; b < 44100 / 64; b++, n += 64)
            pk_render(&v, &c, 120.0f, 1, buf, 64);
    double ns = (double)(clock() - t0) / CLOCKS_PER_SEC * 1e9 / n;
    printf("  info all layers + core: %.1f ns a sample on the host (%d samples; sizeof pk_voice_t %u)\n", ns, n,
           (unsigned)sizeof(pk_voice_t));
}

#ifndef PK_OLD
/* ---- ps P2: the features PhotoSynthesis adds to the voice (pack.h: swing, lastb, laststrike, the motor's glide and
 * start pitch, pk_release_last, the two long divisions), each inert at 0 ---- */

/* render len samples one at a time (held throughout): each onset's sample and whether it was core b's (the view after
 * it); an onset seen as the gap to the next growing (events stops at 255: 200 frames are 400 onsets) */
#define MAXSW 1024
static int sw_onsets(pk_voice_t *v, smp_cache_t *c, int len, int32_t *on, uint8_t *isb)
{
    int k = 0;
    for (int i = 0; i < len && k < MAXSW; i++) {
        float x = 0.0f, lb = v->left;
        int tr = (v->flags & PKF_TRAIN) != 0;
        pk_render(v, c, 120.0f, 1, &x, 1);
        if (tr && v->left > lb - 0.5f) {
            pk_view_t w;
            pk_view(v, &w);
            on[k] = i;
            isb[k++] = (w.flags & PKV_B) != 0;
        }
    }
    return k;
}
/* the onsets as frames: a at frame f's line f x per (+-1), b at that + share x per (+-1), alternating, f from f0 */
static int sw_frames(const int32_t *on, const uint8_t *isb, int k, int from, double per, double share, int *worst)
{
    int ok = 1;
    *worst = 0;
    for (int i = from; i < k; i++) {
        int f = i / 2;
        double want = (double)f * per + ((i & 1) ? share * per : 0.0);
        int d = abs(on[i] - (int)(want + 0.5));
        *worst = d > *worst ? d : *worst;
        ok &= d <= 1 && isb[i] == (uint8_t)(i & 1);
    }
    return ok;
}

/* swing: in an alternating train core a's gap is share x the period (the frame), core b's the rest; 200 frames, free
 * and synced; 0 = today's even gaps */
static void t_swing_gap(void)
{
    static smp_cache_t c;
    static int32_t on[MAXSW];
    static uint8_t isb[MAXSW];
    pk_voice_t v;
    pk_patch_t p = quiet();
    int k, w1 = 0, w2 = 0, w0 = 0, ok1, ok2, ok0;
    p.train.alt = 1;
    p.train.rate_hz = 10.0f;                      /* free: 4410 a frame */
    p.swing = 0.25f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    k = sw_onsets(&v, &c, 200 * 4410 + 10, on, isb);
    ok1 = k >= 400 && sw_frames(on, isb, 400, 0, 4410.0, 0.25, &w1);
    p.train.div = 3;                              /* synced: 1/16 at 120 BPM, 5512.5 a frame; share 2^-1/3 (a code) */
    p.swing = 0.7937005f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    k = sw_onsets(&v, &c, 200 * 5513 + 10, on, isb);
    ok2 = k >= 400 && sw_frames(on, isb, 400, 0, 5512.5, 0.7937005, &w2);
    p.swing = 0.0f;                               /* 0: even, every onset a period apart (today's) */
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    k = sw_onsets(&v, &c, 200 * 5513 + 10, on, isb);
    ok0 = k >= 200 && sw_frames(on, isb, 200, 0, 2.0 * 5512.5, 0.5, &w0);
    check("t_swing_gap: free 10 Hz, share 0.25: a-to-b = 0.25 x 4410, frames on 4410 (+-1, 200 frames)", ok1);
    check("  synced 1/16 at 120 BPM, share 2^-1/3: a-to-b = 0.794 x 5512.5, frames on the grid (+-1, 200 frames)", ok2);
    check("  share 0: even, a period apart (today's)", ok0);
    printf("       (worst %d %d %d samples)\n", w1, w2, w0);
}

/* swing while held: the share and the division change through pk_update in core a's gap (b next): core b moves to its
 * new place, the frames (core a's onsets) stay on their lines (free: the frame kept; synced: the new division's grid) */
static void t_swing_update(void)
{
    static smp_cache_t c;
    static int32_t on[MAXSW];
    static uint8_t isb[MAXSW];
    pk_voice_t v;
    pk_patch_t p = quiet();
    int k, j, ok1 = 1, ok2 = 1, ok3 = 1, ok4 = 1;
    p.train.alt = 1;
    p.train.rate_hz = 10.0f;
    p.swing = 0.25f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    for (j = 0; j < 5000; j++) {                  /* frame 1's a at 4410; its b due at 5512.5 */
        float x = 0.0f;
        pk_render(&v, &c, 120.0f, 1, &x, 1);
    }
    p.swing = 0.5f;
    pk_update(&v, &p, 120.0f);
    k = sw_onsets(&v, &c, 40000, on, isb);        /* from 5000: b at 6615, then a at 8820, b at 11025 .. */
    for (j = 0; j < k && j < 16; j++) {
        double want = 4410.0 * (double)((j + 3) / 2) + ((j & 1) ? 0.0 : 2205.0) - 5000.0;
        ok1 &= abs(on[j] - (int)(want + 0.5)) <= 1 && isb[j] == (uint8_t)!(j & 1);
    }
    ok1 &= k >= 16;
    p = quiet();                                  /* synced 1/16 -> 1/8 (share 0.25) in a's gap */
    p.train.alt = 1;
    p.train.div = 3;
    p.swing = 0.25f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    for (j = 0; j < 6000; j++) {                  /* frame 1's a at 5512.5, its b due at 6890.6 */
        float x = 0.0f;
        pk_render(&v, &c, 120.0f, 1, &x, 1);
    }
    p.train.div = 2;
    pk_update(&v, &p, 120.0f);
    k = sw_onsets(&v, &c, 100000, on, isb);       /* (P2r) b at the new share of the new frame after its a (5512.5 +
                                                   * 2756.25: 2268.75 on), then a on the new division's line from that
                                                   * a (5512.5 + 11025: 10537.5 on), b a quarter frame after .. */
    for (j = 0; j < k && j < 12; j++) {
        double want = j == 0 ? 2268.75 : 10537.5 + 11025.0 * (double)((j - 1) / 2) + ((j & 1) ? 0.0 : 2756.25);
        ok2 &= abs(on[j] - (int)(want + 0.5)) <= 1 && isb[j] == (uint8_t)!(j & 1);
    }
    ok2 &= k >= 12;
    p = quiet();                                  /* free, share 0.5 -> 0.125 in a's gap, past b's new place */
    p.train.alt = 1;
    p.train.rate_hz = 10.0f;
    p.swing = 0.5f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    for (j = 0; j < 5000; j++) {                  /* a at 4410, b due at 6615; 590 gone (b's new place 551.25) */
        float x = 0.0f;
        pk_render(&v, &c, 120.0f, 1, &x, 1);
    }
    p.swing = 0.125f;
    pk_update(&v, &p, 120.0f);
    k = sw_onsets(&v, &c, 40000, on, isb);        /* b at once, a at 8820 (3820 on), b 551.25 after, a at 13230 .. */
    for (j = 0; j < k && j < 8; j++) {
        double want = j == 0 ? 0.0 : 3820.0 + 4410.0 * (double)((j - 1) / 2) + ((j & 1) ? 0.0 : 551.25);
        ok3 &= abs(on[j] - (int)(want + 0.5)) <= 1 && isb[j] == (uint8_t)!(j & 1);
    }
    ok3 &= k >= 8;
    p = quiet();                                  /* b close before the next a's line: b kept (P2r I1), a on its line */
    p.train.alt = 1;
    p.train.div = 3;                              /* synced 1/16 (5512.5), share 2^-1/9: b at 5103.8 */
    p.swing = 0.9258747f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    for (j = 0; j < 1700; j++) {                  /* in frame 0's a gap */
        float x = 0.0f;
        pk_render(&v, &c, 120.0f, 1, &x, 1);
    }
    p.train.div = 8;                              /* 1/32T (1837.5): b at 0.926 x 1837.5 = 1701.3 after a (1.3 on), a
                                                   * on the line 1837.5 (137.5 on), b 1701.3 after it .. */
    pk_update(&v, &p, 120.0f);
    k = sw_onsets(&v, &c, 40000, on, isb);
    for (j = 0; j < k && j < 8; j++) {
        double want = j == 0 ? 1.3 : 137.5 + 1837.5 * (double)((j - 1) / 2) + ((j & 1) ? 0.0 : 0.9258747 * 1837.5);
        ok4 &= abs(on[j] - (int)(want + 0.5)) <= 1 && isb[j] == (uint8_t)!(j & 1);
    }
    ok4 &= k >= 8;
    check("t_swing_update: free, share 0.25 -> 0.5 in a's gap: b at its new place, the frames kept (+-1)", ok1);
    check("  synced 1/16 -> 1/8 in a's gap: b at the new share after its a, then a on the new division's line from "
          "that a (+-1)", ok2);
    check("  free, share 0.5 -> 0.125 past b's new place: b at once, a on its frame line (+-1)", ok3);
    check("  synced 1/16 -> 1/32T: b kept at its new place (1.3 on), a on the line 137.5 on, alternating (+-1)", ok4);
}

/* the swing's share log-coded (64 codes: 2^((n - 63) / 9), n 1..62): 2.5 ms (1/400 s) in a 0.25 s frame (4 fps: synced
 * 1/8 at 120 BPM; before P2r a free train floored each gap at 8 ms) is 0.01 of it, coded 2^(-60/9) = 0.009843 (1.6 %
 * off, within the half step 3.9 %; 64ths made it 1/64, 56 % long); a focal-plane 1/1000 (41 ms) and 1/250 (44 ms) at
 * 5 fps code apart */
static void t_swing_log(void)
{
    static smp_cache_t c;
    static int32_t on[MAXSW];
    static uint8_t isb[MAXSW];
    pk_voice_t v;
    pk_patch_t p = quiet();
    int k, ok = 1, g[2];
    double want = 0.0098431 * 11025.0;
    p.train.alt = 1;
    p.train.div = 2;
    p.swing = 0.01f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    k = sw_onsets(&v, &c, 10 * 11025 + 10, on, isb);
    for (int i = 0; i + 1 < k && i < 18; i += 2)
        ok &= fabs((double)(on[i + 1] - on[i]) - want) <= 1.0 && isb[i + 1] && !isb[i];
    ok &= k >= 18 && fabs(0.0098431 / 0.01 - 1.0) < 0.039;
    p.swing = 0.21f;                              /* the nearest code: 42.74 -> 43, 2^(-20/9) = 0.21435 (not 42's 0.1984) */
    pk_start(&v, &p, 120.0f, 1);
    k = sw_onsets(&v, &c, 11035, on, isb);
    ok &= k >= 2 && fabs((double)(on[1] - on[0]) - 0.2143547 * 11025.0) <= 1.0;
    p.train.div = 0;
    p.train.rate_hz = 5.0f;
    for (int r = 0; r < 2; r++) {
        p.swing = r ? 0.22f : 0.205f;
        pk_start(&v, &p, 120.0f, 1);
        k = sw_onsets(&v, &c, 8830, on, isb);
        g[r] = k >= 2 ? (int)(on[1] - on[0]) : -1;
    }
    check("t_swing_log: 2.5 ms in a 1/8 frame: a-to-b 2^(-60/9) x 11025 = 108.5 (+-1), within 3.9 % of 0.01; 0.21 to the "
          "nearest code (2^(-20/9))", ok);
    check("  41 ms and 44 ms at 5 fps (focal plane 1/1000, 1/250): different gaps", g[0] > 0 && g[1] > g[0]);
    printf("       (a-to-b %d; at 5 fps %d %d)\n", k > 0 ? (int)want : 0, g[0], g[1]);
}

/* lastb: the last onset of a counted train plays core b (no alternation needed) */
static void t_lastb_core(void)
{
    static smp_cache_t c;
    pk_voice_t v;
    pk_patch_t p = quiet();
    int seq[2] = {0, 0}, n[2] = {0, 0};
    p.train.rate_hz = 20.0f;
    p.train.count = 3;
    for (int r = 0; r < 2; r++) {
        uint8_t ev = 0;
        p.lastb = (uint8_t)r;
        smp_cache_reset(&c);
        pk_start(&v, &p, 120.0f, 1);
        for (int i = 0; i < 44100; i++) {
            float x = 0.0f;
            pk_render(&v, &c, 120.0f, 0, &x, 1);
            if (v.events != ev) {
                pk_view_t w;
                ev = v.events;
                pk_view(&v, &w);
                seq[r] |= ((w.flags & PKV_B) ? 1 : 0) << n[r];
                seq[r] |= ((w.flags & PKV_CORE) ? 0 : 1) << (n[r] + 8);
                n[r]++;
            }
        }
    }
    check("t_lastb_core: count 3, lastb: a, a, then core b; without it a, a, a", n[1] == 3 && seq[1] == 0x4 &&
          n[0] == 3 && seq[0] == 0);
}

/* lastb with core b -1: the last onset is silent (no core starts, no fallback to a) */
static void t_lastb_silent(void)
{
    static smp_cache_t c;
    pk_voice_t v;
    pk_patch_t p = quiet();
    static float y[44100];
    int on2 = -1, act = 0;
    float after = 0.0f, before = 0.0f;
    p.core_b = -1;
    p.lastb = 1;
    p.train.rate_hz = 2.0f;                       /* 22050 apart: core a long over by onset 2 */
    p.train.count = 2;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    memset(y, 0, sizeof y);
    uint8_t ev = 0;
    for (int i = 0; i < 44100; i++) {
        pk_render(&v, &c, 120.0f, 0, &y[i], 1);
        if (v.events != ev) {
            ev = v.events;
            if (v.events == 2) {
                on2 = i;
                act = pk_core_active(&v);
            }
        }
    }
    before = peak_in(y, 0, 4000);
    if (on2 > 0)
        after = peak_in(y, on2 + PK_XFADE + 2, 44100);   /* (a core still sounding at it would fade, 2 ms) */
    check("t_lastb_silent: core b -1: onset 2 starts no core, and nothing sounds after it (core a heard before)",
          on2 > 0 && !act && after == 0.0f && before > 0.01f);
    printf("       (onset 2 at %d; peak before %.4f, after %.6f)\n", on2, (double)before, (double)after);
}

/* lastb with core b -1 (G5/G6): the silent last onset only ends the train: the core still sounding plays on unfaded,
 * no noise, thump or strike; the voice from there as if it had been a count-1 train (the motor off) */
static void t_lastb_silent_quiet(void)
{
    static smp_cache_t c;
    static float y[2][8000];
    pk_voice_t v;
    int on2 = -1, act = 0;
    float d = 0.0f, lvl = 0.0f;
    for (int r = 0; r < 2; r++) {
        pk_patch_t p = quiet();
        uint8_t ev = 0;
        p.core_a = PKC_PUNCH_A;                  /* 0.25 s: sounding at onset 2 (50 ms) */
        p.core_b = -1;
        p.lastb = (uint8_t)!r;                    /* (the reference: count 1, plain) */
        p.noise_gain = 0.2f;
        p.thump_gain = 0.2f;
        p.res_gain = 0.2f;
        p.train.rate_hz = 20.0f;
        p.train.count = (uint8_t)(r ? 1 : 2);
        smp_cache_reset(&c);
        pk_start(&v, &p, 120.0f, 1);
        memset(y[r], 0, sizeof y[r]);
        for (int i = 0; i < 8000; i++) {
            pk_render(&v, &c, 120.0f, 0, &y[r][i], 1);
            if (!r && v.events != ev && (ev = v.events) == 2) {
                on2 = i;
                act = pk_core_active(&v);
            }
        }
    }
    for (int i = on2 > 0 ? on2 : 0; i < 8000; i++) {
        d = fmaxf(d, fabsf(y[0][i] - y[1][i]));
        lvl = fmaxf(lvl, fabsf(y[1][i]));
    }
    check("t_lastb_silent_quiet: the silent onset: the core plays on unfaded, no noise, thump or strike (as count 1)",
          on2 > 0 && act && lvl > 1e-3f && d < 1e-6f);
    printf("       (onset 2 at %d; largest difference from count 1 after it %.2g, level %.3f)\n", on2, (double)d,
           (double)lvl);
}

/* laststrike: the resonator's strike and the thump only at the last onset (no core, no noise: nothing else feeds
 * them); without it, at each */
static void t_laststrike_only_last(void)
{
    static float y[44100];
    int ok = 1;
    float pre[4], post[4];
    for (int r = 0; r < 4; r++) {                 /* both layers, the thump alone, the resonator alone; both, bit off */
        pk_voice_t v;
        pk_patch_t p = quiet();
        int on4 = -1;
        uint8_t ev = 0;
        p.core_a = p.core_b = -1;
        p.thump_gain = r == 2 ? 0.0f : 0.5f;
        p.res_gain = r == 1 ? 0.0f : 0.5f;
        p.res_hz = 2500.0f;
        p.res_q = 20.0f;
        p.train.rate_hz = 20.0f;
        p.train.count = 4;
        p.laststrike = (uint8_t)(r < 3);
        pk_start(&v, &p, 120.0f, 1);
        memset(y, 0, sizeof y);
        for (int i = 0; i < 44100; i++) {
            pk_render(&v, 0, 120.0f, 0, &y[i], 1);
            if (v.events != ev && (ev = v.events) == 4)
                on4 = i;
        }
        pre[r] = on4 > 0 ? peak_in(y, 0, on4) : -1.0f;
        post[r] = on4 > 0 ? peak_in(y, on4, on4 + 4410) : -1.0f;
        if (r < 3)
            ok &= on4 > 0 && pre[r] == 0.0f && post[r] > 0.01f;
        else
            ok &= on4 > 0 && pre[r] > 0.01f;
    }
    check("t_laststrike_only_last: thump and resonator silent until the last onset, then struck (both, each alone)", ok);
    check("  without the bit: struck from the first onset", pre[3] > 0.01f);
    printf("       (before %.4f %.4f %.4f; after %.4f %.4f %.4f; bit off before %.4f)\n", (double)pre[0],
           (double)pre[1], (double)pre[2], (double)post[0], (double)post[1], (double)post[2], (double)pre[3]);
}

/* the shape followed live: pk_update mid-train (after onset 1 of 3) takes lastb on and laststrike off; the last onset
 * then plays core b, and the thump strikes at onset 2 (no longer the last only) */
static void t_shape_follow(void)
{
    static smp_cache_t c;
    pk_voice_t v;
    pk_patch_t p = quiet();
    int n = 0, seq = 0, th = 0;
    uint8_t ev = 0;
    p.thump_gain = 0.3f;
    p.train.rate_hz = 20.0f;
    p.train.count = 3;
    p.laststrike = 1;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    for (int i = 0; i < 44100; i++) {
        float x = 0.0f;
        pk_render(&v, &c, 120.0f, 1, &x, 1);
        if (v.events != ev) {
            pk_view_t w;
            ev = v.events;
            pk_view(&v, &w);
            seq |= ((w.flags & PKV_B) ? 1 : 0) << n;
            th |= (v.te > 0.5f) << n;             /* (the thump struck at this onset) */
            if (++n == 1) {
                p.lastb = 1;
                p.laststrike = 0;
                pk_update(&v, &p, 120.0f);
            }
        }
    }
    check("t_shape_follow: pk_update after onset 1 (lastb on, laststrike off): onset 3 core b, the thump at 2 and 3",
          n == 3 && seq == 0x4 && th == 0x6);
}

/* (G9) laststrike turned on live while the thump rings: the next onset leaves the thump ringing (not restarted), and
 * the cut's fade does not count it a second time: no step at the onset beyond the thump's own */
static void t_thump_no_double(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    static float y[22050];
    int on2 = -1, k = 0;
    float jump = 0.0f, inner = 0.0f;
    uint8_t ev = 0;
    p.core_a = p.core_b = -1;
    p.thump_gain = 1.0f;
    p.thump_hz = 65.0f;                           /* (3.25 cycles in the 50 ms gap: at its peak at onset 2) */
    p.thump_len = 0.5f;                           /* ringing through the 50 ms gap */
    p.train.rate_hz = 20.0f;
    pk_start(&v, &p, 120.0f, 1);
    memset(y, 0, sizeof y);
    for (int i = 0; i < 22050; i++) {
        pk_render(&v, 0, 120.0f, 1, &y[i], 1);
        if (v.events != ev) {
            ev = v.events;
            if (++k == 1) {
                p.laststrike = 1;
                pk_update(&v, &p, 120.0f);
            } else if (k == 2)
                on2 = i;
        }
    }
    for (int i = 300; on2 > 0 && i < on2 - 3; i++)
        inner = fmaxf(inner, fabsf(y[i] - y[i - 1]));
    for (int i = on2 - 1; on2 > 0 && i <= on2 + 3; i++)
        jump = fmaxf(jump, fabsf(y[i] - y[i - 1]));
    check("t_thump_no_double: laststrike on live: the thump rings on through onset 2, no doubled step", on2 > 0 &&
          jump <= inner + 1e-4f);
    printf("       (step at onset 2 %.4f, within the thump %.4f)\n", (double)jump, (double)inner);
}

/* ---- ps P2 fix 2: the guards ---- */

/* a render target with canaries: GUARD floats each side of the one sample a call writes (a chunk that ran backwards,
 * F1: m < 0, writes before out[]; the voice audible, so a write changes a canary) */
#define GUARD 16384
static float gbuf[2 * GUARD + 1];
static void guard_fill(void)
{
    for (int i = 0; i < 2 * GUARD + 1; i++)
        gbuf[i] = 777.0f;
}
static int guard_ok(void)
{
    for (int i = 0; i < 2 * GUARD + 1; i++)
        if (i != GUARD && gbuf[i] != 777.0f)
            return 0;
    return 1;
}
/* one sample into the guarded target; returns 1 if an onset fell in it (the gap to the next grew) */
static int guard_step(pk_voice_t *v)
{
    float lb = v->left;
    int tr = (v->flags & PKF_TRAIN) != 0;
    gbuf[GUARD] = 0.0f;
    pk_render(v, 0, 120.0f, 1, &gbuf[GUARD], 1);
    return tr && v->left > lb - 0.5f;
}

/* (F1; P2r) a free, jittered swung train whose share drops in core a's gap, far past b's new place: b at once (the
 * next sample), then the next a at the frame's place after the last a (P2r I3: share x 4410 plus the rest jittered,
 * +-50 %, and at least a sample after b), the gap after any onset positive: no chunk runs backwards (the canaries
 * intact). 64 seeds, jitter 0.5 */
static void t_swing_wrap_jitter(void)
{
    int can = 1, at_u = 1, runs = 0;
    for (uint32_t seed = 1; seed <= 64; seed++) {
        pk_voice_t v;
        pk_patch_t p = quiet();
        int i, k = 0, la = -1, tb = -1;
        double s1 = 0.0084290, g, lo, hi;
        p.core_a = p.core_b = -1;
        p.core_gain = 0.0f;
        p.noise_gain = 0.3f;                      /* (audible at each onset: a stray write changes a canary) */
        p.thump_gain = 0.3f;
        p.train.alt = 1;
        p.train.rate_hz = 10.0f;
        p.train.jitter = 0.5f;
        p.swing = 0.9258747f;                     /* (b 326.9 before the next a) */
        pk_start(&v, &p, 120.0f, seed);
        guard_fill();
        for (i = 0; i < 40000; i++) {             /* to core b next, 30..100 samples off */
            int a = !(v.flags & PKF_BNEXT);
            if (guard_step(&v) && a)
                la = i;
            if ((v.flags & PKF_BNEXT) && v.left > 30.0f && v.left < 100.0f)
                break;
        }
        if (i == 40000 || la < 0)
            continue;
        runs++;
        p.swing = 0.0084f;                        /* (code 1: b's new place 37 after a, ~4000 samples gone) */
        pk_update(&v, &p, 120.0f);
        g = (1.0 - s1) * 4410.0;
        lo = s1 * 4410.0 + 0.5 * g;
        hi = s1 * 4410.0 + 1.5 * g;
        for (int j = i + 1; j < i + 9000 && k < 2; j++)
            if (guard_step(&v)) {
                if (k == 0) {
                    at_u &= j == i + 1;           /* b at once: the next sample */
                    tb = j;
                } else                            /* a at its frame's place after the last a, past b */
                    at_u &= j > tb && (j - tb == 1 || ((double)(j - la) >= lo - 1.5 && (double)(j - la) <= hi + 1.5));
                k++;
            }
        at_u &= k == 2;
        can &= guard_ok();
    }
    check("t_swing_wrap_jitter: jittered free wrap (64 seeds): b at once, a at its frame's place (+-1), no write "
          "outside the sample", runs >= 32 && can && at_u);
    printf("       (%d runs; canaries %s)\n", runs, can ? "intact" : "HIT");
}

/* (F1) a late onset (left far below 0, as after a large rescale) never leaves a gap under PK_PERIOD_MIN after it, and
 * no chunk runs backwards */
static void t_late_onset(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    int i, k = 0, at[2] = {-1, -1};
    p.core_a = p.core_b = -1;
    p.core_gain = 0.0f;
    p.motor_gain = 0.3f;
    p.train.rate_hz = 10.0f;
    pk_start(&v, &p, 120.0f, 1);
    guard_fill();
    guard_step(&v);                               /* the first onset */
    v.left = -5000.0f;                            /* (white box: 5000 samples late, the gap 4410) */
    for (i = 0; i < 2000 && k < 2; i++)
        if (guard_step(&v))
            at[k++] = i;
    check("t_late_onset: an onset 5000 samples late: at once, the next no sooner than 8 ms, no stray write",
          at[0] == 0 && at[1] >= (int)(PK_PERIOD_MIN * PK_SR) && guard_ok());
    printf("       (onsets at %d, %d)\n", at[0], at[1]);
}

/* (F2) the swing turned off in core a's gap: b on the next line (the frame's next a's place; 8594b88's), not at once */
static void t_swing_off(void)
{
    static smp_cache_t c;
    static int32_t on[MAXSW];
    static uint8_t isb[MAXSW];
    pk_voice_t v;
    pk_patch_t p = quiet();
    int k, j, ok = 1;
    p.train.alt = 1;
    p.train.rate_hz = 10.0f;
    p.swing = 0.25f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    for (j = 0; j < 5000; j++) {                  /* a at 4410, b due at 5512.5 */
        float x = 0.0f;
        pk_render(&v, &c, 120.0f, 1, &x, 1);
    }
    p.swing = 0.0f;
    pk_update(&v, &p, 120.0f);
    k = sw_onsets(&v, &c, 30000, on, isb);        /* b at 8820 (3820 on), then a, b every 4410 */
    for (j = 0; j < k && j < 6; j++)
        ok &= abs(on[j] - (3820 + 4410 * j)) <= 1 && isb[j] == (uint8_t)!(j & 1);
    check("t_swing_off: share 0.25 -> 0 in a's gap: b on the next line (3820 on), then a period apart (+-1)",
          ok && k >= 6);
}

/* (F3; P2r) an update one sample after core a whose b comes within 8 ms of that a: b at its share after a (P2r I2:
 * share x np, at least a sample after a; no 8 ms floor, no drop), a on its frame line (free: np after the last a;
 * synced: the division's line) */
static void t_swing_near_a(void)
{
    static smp_cache_t c;
    static int32_t on[MAXSW];
    static uint8_t isb[MAXSW];
    pk_voice_t v;
    pk_patch_t p = quiet();
    int k, j, ok1, ok2, f0, f1;
    p.train.alt = 1;
    p.train.rate_hz = 10.0f;
    p.swing = 0.5f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    for (j = 0; j < 4411; j++) {                  /* a at 4410: one sample after it */
        float x = 0.0f;
        pk_render(&v, &c, 120.0f, 1, &x, 1);
    }
    p.swing = 0.0084f;                            /* (b's new place 37 samples after a) */
    pk_update(&v, &p, 120.0f);
    k = sw_onsets(&v, &c, 20000, on, isb);        /* b at 37.2 after a (36.2 on), a at 8820 (4409 on) */
    ok1 = k >= 2 && abs(on[0] - 37) <= 1 && isb[0] && abs(on[1] - 4409) <= 1 && !isb[1];
    f0 = k > 0 ? (int)on[0] : -1;
    f1 = k > 1 ? (int)on[1] : -1;
    p = quiet();
    p.train.alt = 1;
    p.train.div = 3;                              /* synced 1/16 (5512.5) */
    p.swing = 0.5f;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    for (j = 0; j < 5514; j++) {                  /* a at 5512.5 (sample 5513): one sample after it */
        float x = 0.0f;
        pk_render(&v, &c, 120.0f, 1, &x, 1);
    }
    p.swing = 0.0084f;
    pk_update(&v, &p, 120.0f);
    k = sw_onsets(&v, &c, 20000, on, isb);        /* b at 46.5 after a (5512.5 + 46.5: 45 on), a on the line 11025
                                                   * (5511 on), b 46.5 after it */
    ok2 = k >= 3 && abs(on[0] - 45) <= 1 && isb[0] && abs(on[1] - 5511) <= 1 && !isb[1] && abs(on[2] - on[1] - 46) <= 1 &&
          isb[2];
    check("t_swing_near_a: free, an update 1 sample after a: b at its share after a (37), a on its frame line (+-1)",
          ok1);
    check("  synced: b kept at its share after a, a on its line, b its share after (+-1)", ok2);
    printf("       (free %d %d; synced %d %d)\n", f0, f1, k > 0 ? (int)on[0] : -1, k > 1 ? (int)on[1] : -1);
}

/* ---- ps P2r: the swung train placed from the time since core a's last onset (the round-cap redesign). The
 * binding invariants (task-P2r-brief.md), each asserted below:
 *   I1 onsets alternate a, b while swing and alt are on; b never dropped or doubled; a passed b at once
 *   I2 b at time-since-a >= share x np (now's), at least a sample after a
 *   I3 a: synced, on a line of the division from the last a (the first after b); free, np after the last a
 *      (jittered), never at or before b
 *   I4 left bounded (-1 < left <= 2 np after an update: a due onset's carry, fix 1; 0 < left after an onset), finite
 *   I5 a constant rate's window of N frames: 2N +-2 onsets; a sweep follows the rate's integral
 * ---- */

/* one sample (held, bpm) of v, no cache: 1 if an onset falls in it (the train due at the sample's start); *b: it is
 * core b's place (alternating, b next) */
static int p2r_step(pk_voice_t *v, float bpm, int *b)
{
    float x = 0.0f;
    int due = (v->flags & PKF_TRAIN) && v->left <= 0.0f;
    *b = (v->flags & (PKF_ALT | PKF_BNEXT)) == (PKF_ALT | PKF_BNEXT);
    pk_render(v, 0, bpm, 1, &x, 1);
    return due;
}
static double p2r_share(int n) { return exp2((double)(n - 63) / 9.0); }   /* the share of code n (pack.h PKS_SWING) */

/* (fix 3's blocking case) a 5 fps free alternating train at the shortest share (code 1: b 37 samples after a, under
 * PK_PERIOD_MIN) while its rate sweeps 5 -> 6.5 Hz over 2 s, pk_update every 32 samples (the firmware's block): the
 * rate's integral is 11.5 frames, so 12 frames start in the window: 24 onsets (fix 2's ratchet: 1, and left grew to
 * 7.9 s); left never past 2 frames */
static void t_swing_sweep32(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    int n = 0, isb;
    double lmax = 0.0;
    p.core_a = p.core_b = -1;
    p.train.alt = 1;
    p.train.rate_hz = 5.0f;
    p.swing = 0.0084f;
    pk_start(&v, &p, 120.0f, 1);
    for (int t = 0; t < 88200; t++) {
        if (t && !(t & 31)) {
            p.train.rate_hz = 5.0f + 1.5f * (float)t * (1.0f / 88200.0f);
            pk_update(&v, &p, 120.0f);
            lmax = fmax(lmax, (double)v.left * (double)p.train.rate_hz / 44100.0);
        }
        n += p2r_step(&v, 120.0f, &isb);
    }
    check("t_swing_sweep32: free 5 -> 6.5 Hz, share code 1, pk_update every 32 samples, 2 s: 24 onsets, left <= 2 "
          "frames", n == 24 && lmax <= 2.0);
    printf("       (%d onsets; left at most %.3f frames)\n", n, lmax);
}

/* (fix 3's minor) a synced short share (b 46.5 or 50.7 after a, under 8 ms), pk_update every 32 samples with b
 * pending and not, the share's code 1 and 2 by turns (a change each time): 16 frames keep all 32 onsets, a on the
 * 1/16 lines, b 46.5..50.7 after each */
static void t_swing_sync_short(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    int n = 0, isb, ok = 1, la = -1;
    p.core_a = p.core_b = -1;
    p.train.alt = 1;
    p.train.div = 3;
    p.swing = 0.0084f;
    pk_start(&v, &p, 120.0f, 1);
    for (int t = 0; t < 88200; t++) {
        if (t && !(t & 31)) {
            p.swing = (t & 32) ? 0.0092f : 0.0084f;   /* (codes 2 and 1: 2^(-61/9), 2^(-62/9)) */
            pk_update(&v, &p, 120.0f);
        }
        if (p2r_step(&v, 120.0f, &isb)) {
            ok &= isb == (n & 1);
            if (!isb) {
                ok &= abs(t - (int)ceil(5512.5 * (double)(n / 2))) <= 1;
                la = t;
            } else
                ok &= la >= 0 && t - la >= 45 && t - la <= 52;
            n++;
        }
    }
    check("t_swing_sync_short: synced 1/16, share codes 1 and 2 by turns, pk_update every 32 samples: 32 of 32 onsets, "
          "a on the lines, b 46.5..50.7 after (+-1)", n == 32 && ok);
    printf("       (%d onsets)\n", n);
}

/* the onsets from sample `from` (the sample after the update) as offsets; returns their count */
static int p2r_onsets(pk_voice_t *v, int len, int *on, int *isb, int max)
{
    int k = 0, b;
    for (int i = 0; i < len && k < max; i++)
        if (p2r_step(v, 120.0f, &b)) {
            on[k] = i;
            isb[k++] = b;
        }
    return k;
}
/* renders to sample `to` (from 0, one at a time) */
static void p2r_to(pk_voice_t *v, int to)
{
    int b;
    for (int i = 0; i < to; i++)
        p2r_step(v, 120.0f, &b);
}
/* onsets on[0..n) at want[] (+-1, offsets) with the cores isb[] */
static int p2r_at(const int *on, const int *isb, int k, const double *want, const int *wb, int n)
{
    int ok = k >= n;
    for (int j = 0; j < n && j < k; j++)
        ok &= abs(on[j] - (int)floor(want[j] + 0.5)) <= 1 && isb[j] == wb[j];
    return ok;
}

/* a share change with b pending, synced (1/16, share 0.25 -> 0.5 1000 after a: b at 2756.25 after a, a on its line);
 * the swing off with b pending, synced (b on the first line after a, then the even train) */
static void t_swing_share_sync(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    int on[8], isb[8], k;
    static const int wb[6] = {1, 0, 1, 0, 1, 0};
    static const int we[6] = {1, 0, 1, 0, 1, 0};
    double w1[6], w2[6];
    p.core_a = p.core_b = -1;
    p.train.alt = 1;
    p.train.div = 3;                              /* 5512.5 */
    p.swing = 0.25f;
    pk_start(&v, &p, 120.0f, 1);
    p2r_to(&v, 6513);                             /* a at 5512.5 (5513), 1000 on */
    p.swing = 0.5f;
    pk_update(&v, &p, 120.0f);
    k = p2r_onsets(&v, 30000, on, isb, 8);
    for (int j = 0; j < 6; j++)                   /* b at 5512.5 + 2756.25, a at 11025, b at 11025 + 2756.25 .. */
        w1[j] = 5512.5 * (double)((j + 1) / 2 + 1) + ((j & 1) ? 0.0 : 2756.25) - 6513.0;
    check("t_swing_share_sync: synced 1/16, share 0.25 -> 0.5 with b pending: b at 0.5 x 5512.5 after a, a on its lines "
          "(+-1)", p2r_at(on, isb, k, w1, wb, 6));
    p = quiet();
    p.core_a = p.core_b = -1;
    p.train.alt = 1;
    p.train.div = 3;
    p.swing = 0.25f;
    pk_start(&v, &p, 120.0f, 1);
    p2r_to(&v, 6013);                             /* a at 5512.5, 500 on; b due at 6890.6 */
    p.swing = 0.0f;
    pk_update(&v, &p, 120.0f);
    k = p2r_onsets(&v, 40000, on, isb, 8);
    for (int j = 0; j < 6; j++)                   /* b on the line 11025, then a, b every 5512.5 */
        w2[j] = 11025.0 + 5512.5 * (double)j - 6013.0;
    check("  synced, the swing off with b pending: b on the next line (11025), then a, b a line apart (+-1)",
          p2r_at(on, isb, k, w2, we, 6));
}

/* rate steps x8 and x1/8, free (share 0.25), with b pending and with a pending: b at the new share after a (or at
 * once), a at the new period after a (or at once), then frames at the new period */
static void t_swing_steps(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    int on[8], isb[8], k, ok[4];
    static const int ba[6] = {1, 0, 1, 0, 1, 0}, ab[6] = {0, 1, 0, 1, 0, 1};
    double w[6];
    p.core_a = p.core_b = -1;
    p.train.alt = 1;
    p.swing = 0.25f;
    p.train.rate_hz = 5.0f;                       /* 8820: a 0, b 2205, a 8820, b 11025 */
    pk_start(&v, &p, 120.0f, 1);
    p2r_to(&v, 9000);                             /* b pending, 180 after a */
    p.train.rate_hz = 40.0f;                      /* 1102.5: b at 275.6 after a (8820), a at 9922.5 .. */
    pk_update(&v, &p, 120.0f);
    k = p2r_onsets(&v, 20000, on, isb, 8);
    for (int j = 0; j < 6; j++)
        w[j] = 8820.0 + 1102.5 * (double)((j + 1) / 2) + ((j & 1) ? 0.0 : 275.625) - 9000.0;
    ok[0] = p2r_at(on, isb, k, w, ba, 6);
    p.train.rate_hz = 5.0f;
    pk_start(&v, &p, 120.0f, 1);
    p2r_to(&v, 12000);                            /* a pending (b at 11025), 3180 after a */
    p.train.rate_hz = 40.0f;                      /* a's place 1102.5 after a: passed, at once; b 275.6 after it */
    pk_update(&v, &p, 120.0f);
    k = p2r_onsets(&v, 20000, on, isb, 8);
    for (int j = 0; j < 6; j++)
        w[j] = 1102.5 * (double)(j / 2) + ((j & 1) ? 275.625 : 0.0);
    ok[1] = p2r_at(on, isb, k, w, ab, 6);
    p.train.rate_hz = 40.0f;                      /* 1102.5: a 0, b 275.6, a 1102.5, b 1378.1, a 2205, b 2480.6 */
    pk_start(&v, &p, 120.0f, 1);
    p2r_to(&v, 2300);                             /* b pending, 95 after a (2205) */
    p.train.rate_hz = 5.0f;                       /* b at 2205 after a (4410), a at 11025, b at 13230 .. */
    pk_update(&v, &p, 120.0f);
    k = p2r_onsets(&v, 40000, on, isb, 8);
    for (int j = 0; j < 6; j++)
        w[j] = 2205.0 + 8820.0 * (double)((j + 1) / 2) + ((j & 1) ? 0.0 : 2205.0) - 2300.0;
    ok[2] = p2r_at(on, isb, k, w, ba, 6);
    p.train.rate_hz = 40.0f;
    pk_start(&v, &p, 120.0f, 1);
    p2r_to(&v, 2600);                             /* a pending (b at 2480.6), 395 after a */
    p.train.rate_hz = 5.0f;                       /* a at 8820 after a (11025), b 2205 after it .. */
    pk_update(&v, &p, 120.0f);
    k = p2r_onsets(&v, 40000, on, isb, 8);
    for (int j = 0; j < 6; j++)
        w[j] = 11025.0 + 8820.0 * (double)(j / 2) + ((j & 1) ? 2205.0 : 0.0) - 2600.0;
    ok[3] = p2r_at(on, isb, k, w, ab, 6);
    check("t_swing_steps: free 5 -> 40 Hz with b pending: b 275.6 after a, frames of 1102.5 from that a (+-1)", ok[0]);
    check("  5 -> 40 Hz with a pending, its new place passed: a at once, then frames of 1102.5 (+-1)", ok[1]);
    check("  40 -> 5 Hz with b pending: b 2205 after a, a 8820 after a (+-1)", ok[2]);
    check("  40 -> 5 Hz with a pending: a 8820 after a, b 2205 after it (+-1)", ok[3]);
}

/* the swing (or the alternation) on in a running even train: the time since a taken from the even train's last gap
 * (unjittered: exact), so the frame goes on from the real last a: free 10 Hz alt, b pending 1000 after a: b at 0.5 x
 * 4410 after a; synced 1/16 alt, a pending 5975 after a (b fired): a on the line 11025 after that a; synced 1/16 not
 * alternating, alt on 487.5 after an onset: a on the line 5512.5 after it, b a quarter frame later */
static void t_swing_enter(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    int on[8], isb[8], k, ok[4];
    double w[4];
    static const int b0[4] = {1, 0, 1, 0}, a0[4] = {0, 1, 0, 1};
    p.core_a = p.core_b = -1;
    p.train.alt = 1;
    p.train.rate_hz = 10.0f;                      /* even: a 0, b 4410, a 8820, b 13230 */
    pk_start(&v, &p, 120.0f, 1);
    p2r_to(&v, 9820);
    p.swing = 0.5f;                               /* b at 8820 + 2205, a at 13230, b at 15435 .. */
    pk_update(&v, &p, 120.0f);
    k = p2r_onsets(&v, 20000, on, isb, 8);
    for (int j = 0; j < 4; j++)
        w[j] = 8820.0 + 4410.0 * (double)((j + 1) / 2) + ((j & 1) ? 0.0 : 2205.0) - 9820.0;
    ok[0] = p2r_at(on, isb, k, w, b0, 4);
    p.train.rate_hz = 10.0f;
    p.swing = 0.0f;
    p.train.div = 3;                              /* even, synced 5512.5: a 0, b 5512.5, a 11025, b 16537.5 */
    pk_start(&v, &p, 120.0f, 1);
    p2r_to(&v, 17000);
    p.swing = 0.25f;                              /* a on 22050, b 1378.1 after, a 27562.5 .. */
    pk_update(&v, &p, 120.0f);
    k = p2r_onsets(&v, 20000, on, isb, 8);
    for (int j = 0; j < 4; j++)
        w[j] = 22050.0 + 5512.5 * (double)(j / 2) + ((j & 1) ? 1378.125 : 0.0) - 17000.0;
    ok[1] = p2r_at(on, isb, k, w, a0, 4);
    p.train.alt = 0;                              /* not alternating (the swing set, inert): onsets every 5512.5 */
    pk_start(&v, &p, 120.0f, 1);
    p2r_to(&v, 6000);
    p.train.alt = 1;                              /* a on 11025, b 1378.1 after, a 16537.5 .. */
    pk_update(&v, &p, 120.0f);
    k = p2r_onsets(&v, 20000, on, isb, 8);
    for (int j = 0; j < 4; j++)
        w[j] = 11025.0 + 5512.5 * (double)(j / 2) + ((j & 1) ? 1378.125 : 0.0) - 6000.0;
    ok[2] = p2r_at(on, isb, k, w, a0, 4);
    p.train.div = 10;                             /* synced 4 beats (88200), share 0.25: a 0, b 22050 */
    pk_start(&v, &p, 120.0f, 1);
    p2r_to(&v, 30000);
    p.train.div = 3;                              /* 1/16: a on the line 33075 (six lines out) */
    pk_update(&v, &p, 120.0f);
    p2r_to(&v, 10);
    p.train.div = 0;                              /* free 1 Hz (44100): a at most two frames after the last a, 88200 */
    p.train.rate_hz = 1.0f;
    pk_update(&v, &p, 120.0f);
    k = p2r_onsets(&v, 100000, on, isb, 8);
    w[0] = 88200.0 - 30010.0;
    w[1] = w[0] + 11025.0;
    ok[3] = p2r_at(on, isb, k, w, a0, 2);
    check("t_swing_enter: the swing on, free, b pending 1000 after a: b at 0.5 x 4410 after a, then the frame (+-1)", ok[0]);
    check("  the swing on, synced, a pending: a on the line after the last a, then swung (+-1)", ok[1]);
    check("  alt on (swung), synced: a on the line after the last onset, b its share after (+-1)", ok[2]);
    check("  synced, a six lines out, then free 1 Hz: a two frames after the last a at most (88200), b its share "
          "after (+-1)", ok[3]);
}

/* a tempo change in pk_render, synced (1/16, share 0.25; 120 -> 240 BPM 1000 after a, b pending): the frame's phase
 * kept, the time since a with it (in beats): b at 1189.1, a at 3256.25 (where the old frame's line lands), then
 * frames of 2756.25, b 689.1 after each a */
static void t_swing_tempo(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    int on[8], isb[8], k = 0, b;
    static const int wb[6] = {1, 0, 1, 0, 1, 0};
    double w[6];
    p.core_a = p.core_b = -1;
    p.train.alt = 1;
    p.train.div = 3;
    p.swing = 0.25f;
    pk_start(&v, &p, 120.0f, 1);
    p2r_to(&v, 1000);
    for (int i = 0; i < 20000 && k < 8; i++) {
        float x = 0.0f;
        int due = (v.flags & PKF_TRAIN) && v.left <= 0.0f;
        b = (v.flags & PKF_BNEXT) != 0;
        pk_render(&v, 0, 240.0f, 1, &x, 1);
        if (due) {
            on[k] = i;
            isb[k++] = b;
        }
    }
    for (int j = 0; j < 6; j++)
        w[j] = j == 0 ? 189.06 : 2256.25 + 2756.25 * (double)((j - 1) / 2) + ((j & 1) ? 0.0 : 689.0625);
    check("t_swing_tempo: synced, 120 -> 240 BPM in pk_render with b pending: b and a where the frame's phase puts "
          "them, then frames of 2756.25 (+-1)", p2r_at(on, isb, k, w, wb, 6));
}

/* a swung train's motor is off (its phase's room holds the time since a: pack.h): a patch's motor stays silent
 * while it swings, the frames exact; the swing off, the motor sounds again */
static void t_swing_motor_off(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    int n = 0, isb, ok = 1, la = -1;
    float pk0 = 0.0f, pk1 = 0.0f;
    p.core_a = p.core_b = -1;
    p.train.alt = 1;
    p.train.rate_hz = 10.0f;
    p.swing = 0.25f;
    p.motor_gain = 0.5f;
    pk_start(&v, &p, 120.0f, 1);
    for (int t = 0; t < 44100; t++) {
        float x = 0.0f;
        int due = (v.flags & PKF_TRAIN) && v.left <= 0.0f;
        isb = (v.flags & PKF_BNEXT) != 0;
        pk_render(&v, 0, 120.0f, 1, &x, 1);
        pk0 = fmaxf(pk0, fabsf(x));
        if (due) {
            if (!isb) {
                ok &= abs(t - 4410 * (n / 2)) <= 1;
                la = t;
            } else
                ok &= abs(t - la - 1103) <= 1;
            n++;
        }
    }
    p.swing = 0.0f;
    pk_update(&v, &p, 120.0f);
    for (int t = 0; t < 4410; t++) {
        float x = 0.0f;
        pk_render(&v, 0, 120.0f, 1, &x, 1);
        pk1 = fmaxf(pk1, fabsf(x));
    }
    check("t_swing_motor_off: swung, motor 0.5: silent, frames on 4410, b 1102.5 after a (+-1); unswung: the motor "
          "sounds", ok && n == 20 && pk0 == 0.0f && pk1 > 0.1f);
    printf("       (%d onsets; peaks %.3f swung, %.3f not)\n", n, (double)pk0, (double)pk1);
}

/* (P2r fix 1, the review's R2) a b that fires late within a sample after a line (its place passed at an update): a
 * on the next line, not at once. Synced 1/16, share 0.75 (code 59: 0.7349, b 4051.2 after a), 1/32 at 2757 (ta 2757,
 * under a sample past the line at 2756.25; b's new place, 2025.6, passed): b at once, a on the line at 5512.5, b
 * 2025.6 after it */
static void t_swing_late_b(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    int on[8], isb[8], k;
    static const int wb[3] = {1, 0, 1};
    double w[3] = {0.0, 2755.5, 0.0};
    p.core_a = p.core_b = -1;
    p.train.alt = 1;
    p.train.div = 3;
    p.swing = 0.75f;
    w[2] = 2755.5 + p2r_share(59) * 2756.25;
    pk_start(&v, &p, 120.0f, 1);
    p2r_to(&v, 2757);
    p.train.div = 4;
    pk_update(&v, &p, 120.0f);
    k = p2r_onsets(&v, 8000, on, isb, 8);
    check("t_swing_late_b: synced, b passed a sample after a 1/32 line: b at once, a on the next line (5512.5), b its "
          "share after (+-1)", p2r_at(on, isb, k, w, wb, 3));
}

/* (P2r fix 1) a due a's sub-sample carry kept through an update: the firmware's shape (32-sample renders, a knob-free
 * pk_update before each, pk_follow's), synced 1/16 swing 0.5 for 60 s at 120 and 133 BPM: every a on the train's own
 * grid from its first (+-1; the review: 15.5 and 15.9 samples behind after 60 s with the carry dropped). Free,
 * 125 Hz, code 62, an update every sample for 10 s: every a on k x 352.8 (+-1; dropped: frames of 353) */
static void t_swing_carry(void)
{
    static const float bpms[2] = {120.0f, 133.0f};
    int ok[3] = {1, 1, 1}, na[3] = {0, 0, 0};
    double worst[3] = {0.0, 0.0, 0.0};
    for (int r = 0; r < 2; r++) {
        pk_voice_t v;
        pk_patch_t p = quiet();
        float buf[32];
        double np;
        p.core_a = p.core_b = -1;
        p.train.alt = 1;
        p.train.div = 3;
        p.swing = 0.5f;
        pk_start(&v, &p, bpms[r], 5);
        np = (double)(pk_period_s(&p.train, bpms[r]) * PK_SR);
        for (long t = 0; t < 60L * 44100L; t += 32) {
            pk_update(&v, &p, bpms[r]);
            if (pk_onset_due(&v, 32) && !(v.flags & PKF_BNEXT)) {   /* (a and b are frames apart: one a a block) */
                long on = t + (v.left <= 0.0f ? 0L : (long)ceilf(v.left));
                double d = (double)on - ceil(np * (double)na[r]);
                ok[r] &= fabs(d) <= 1.0;
                worst[r] = fmax(worst[r], fabs(d));
                na[r]++;
            }
            memset(buf, 0, sizeof buf);
            pk_render(&v, 0, bpms[r], 1, buf, 32);
        }
        ok[r] &= na[r] >= (int)(60.0 * 44100.0 / np) - 1;
    }
    {
        pk_voice_t v;
        pk_patch_t p = quiet();
        int isb;
        p.core_a = p.core_b = -1;
        p.train.alt = 1;
        p.train.rate_hz = 125.0f;
        p.swing = (float)p2r_share(62);
        pk_start(&v, &p, 120.0f, 5);
        for (long t = 0; t < 441000L; t++) {
            if (t)
                pk_update(&v, &p, 120.0f);
            if (p2r_step(&v, 120.0f, &isb) && !isb) {
                double d = (double)t - ceil(352.8 * (double)na[2]);
                ok[2] &= fabs(d) <= 1.0;
                worst[2] = fmax(worst[2], fabs(d));
                na[2]++;
            }
        }
        ok[2] &= na[2] >= 1249;
    }
    check("t_swing_carry: synced 1/16 swing 0.5, 32-sample renders, a pk_update each: every a on its grid for 60 s, "
          "120 and 133 BPM (+-1)", ok[0] && ok[1]);
    check("t_swing_carry: free 125 Hz code 62, a pk_update every sample: every a on k x 352.8 for 10 s (+-1)", ok[2]);
    printf("       (a's %d %d %d; worst %.1f %.1f %.1f samples off)\n", na[0], na[1], na[2], worst[0], worst[1],
           worst[2]);
}

/* (P2r fix 1) leaving swung mode zeroes the motor's phase (ta had its room): a 0.5 Hz swung train with a motor runs
 * 30,000 samples (ta 30,000), the swing off: the motor sounds finite and bounded, its phase in [-0.5, 0.5) (the
 * review's R6, the zeroing removed: every sample non-finite) */
static void t_swing_off_motor(void)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    float pk = 0.0f;
    int fin = 1, ph = 1;
    p.core_a = p.core_b = -1;
    p.train.alt = 1;
    p.train.rate_hz = 0.5f;
    p.swing = 0.5f;
    p.motor_gain = 0.5f;
    pk_start(&v, &p, 120.0f, 3);
    for (int t = 0; t < 30000; t++) {
        float x = 0.0f;
        pk_render(&v, 0, 120.0f, 1, &x, 1);
    }
    p.swing = 0.0f;
    pk_update(&v, &p, 120.0f);
    ph &= v.mph >= -0.5f && v.mph < 0.5f;
    for (int t = 0; t < 20000; t++) {
        float x = 0.0f;
        pk_render(&v, 0, 120.0f, 1, &x, 1);
        fin &= isfinite(x);
        pk = fmaxf(pk, fabsf(x));
        ph &= v.mph >= -0.5f && v.mph < 0.5f;
    }
    check("t_swing_off_motor: swung 0.5 Hz with a motor, 30,000 samples, the swing off: the motor finite, bounded "
          "(0.1 .. 1), its phase in [-0.5, 0.5)", fin && ph && pk > 0.1f && pk <= 1.0f);
    printf("       (peak %.3f)\n", (double)pk);
}

/* ---- the seeded property test: random episodes (each a fresh voice) of a train while held, every 1..512 samples a
 * pk_update, most of them knob-free (pk_follow's), the rest (0.1 .. 30 %, the episode's) one change: the rate (any, a x8 or x1/8 step, a small
 * step), the division, sync on/off, the share (any of the 62 codes), the swing on/off, alt on/off, the jitter
 * 0..0.5, or pk_release_last; rates from the slowest train to the fastest (PK_PERIOD_MAX .. PK_PERIOD_MIN), bpm
 * 30..300; some episodes counted (2..40), some a free sweep (x1/8 .. x8). I1-I5 at every step. PK_PROP_SEEDS=n
 * runs n seeds (default 10), PK_PROP_LEN samples a seed (default 4,000,000) ---- */
typedef struct { long on, upd, i2, i3, i5, sw, ep, tp, ch, tr; double lmax, swerr; } p2r_stat_t;
static uint32_t p2r_s;
static int p2r_bad;
static char p2r_msg[240];
static uint32_t p2r_rnd(void)
{
    uint32_t x = p2r_s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return p2r_s = x;
}
static double p2r_u(void) { return (double)(p2r_rnd() >> 8) * (1.0 / 16777216.0); }
static void p2r_req(int ok, const char *what, uint32_t seed, int ep, long t, double a, double b)
{
    if (!ok && !p2r_bad) {
        p2r_bad = 1;
        snprintf(p2r_msg, sizeof p2r_msg, "seed %u episode %d t %ld: %s (%.3f, %.3f)", seed, ep, t, what, a, b);
    }
}
static float p2r_rate(void)                       /* 3 in 4 a burst's 2..40 Hz, else the whole range */
{
    double lo = p2r_u() < 0.75 ? 2.0 : 1.0 / (double)PK_PERIOD_MAX, hi = p2r_u() < 0.75 ? 40.0 : 1.0 / (double)PK_PERIOD_MIN;
    return (float)(lo * pow(hi / lo, p2r_u()));
}
/* (fix 1) the tempo and chunk episodes' own stream (the main one, and so every other episode, as before) */
static uint32_t p2r_s2;
static uint32_t p2r_rnd2(void)
{
    uint32_t x = p2r_s2;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return p2r_s2 = x;
}
static double p2r_u2(void) { return (double)(p2r_rnd2() >> 8) * (1.0 / 16777216.0); }
/* n samples of v in one pk_render (held, no cache), the caller's chunk: no onset before its last sample (pk_onset_due:
 * the smallest chunk that reaches one). 1 if an onset falls at its last; *b its core b's place, *l0 left at that
 * sample's start (the onset's place: its sample plus l0, l0 in (-1, 0]) */
static int p2r_stepn(pk_voice_t *v, float bpm, int n, int *b, double *l0)
{
    static float x[32];
    int due = pk_onset_due(v, n);
    *b = (v->flags & (PKF_ALT | PKF_BNEXT)) == (PKF_ALT | PKF_BNEXT);
    *l0 = (double)v->left - (double)(n - 1);
    memset(x, 0, sizeof x);
    pk_render(v, 0, bpm, 1, x, n);
    return due;
}
static void p2r_episode(uint32_t seed, int ep, long len, p2r_stat_t *st)
{
    pk_voice_t v;
    pk_patch_t p = quiet();
    float bpm = (float)(30.0 + 270.0 * p2r_u());
    int code = 1 + (int)(p2r_rnd() % 62u), sweep = p2r_u() < 0.15, isb;
    int prev_b = 0, have_on = 0, alt_kept = 0, exact = 0, i3 = 0, rel = 0, rel_n = 0, seg_ok = 0, sync_pl = 0;
    long t, nxt, seg_a = -1, seg_n = 0, n_on = 0, t_rel = -1, nbpm = -1;
    const double NONE = -1e30;                    /* (no onset yet: the times are the frame's, rescaled with it) */
    double last_a = NONE, t_b = NONE, t_upd = NONE, l0 = 0.0;
    double np, s, pmin = 0.0, pmax = 0.0, np_pl = 0.0, seg_np = 0.0, integ = 0.0, r0 = 0.0, lnr = 0.0;
    int tempo, chunk;                             /* (fix 1) the tempo's steps (in pk_update and in pk_render); renders
                                                   * in chunks of 1..32 (pk_onset_due) */
    double pch = 0.3 * pow(0.003, p2r_u());      /* (the episode's share of updates with a change: 0.3 .. 0.001) */
    p.core_a = p.core_b = -1;
    p.core_gain = 0.0f;
    p.train.alt = p2r_u() < 0.85;
    p.swing = p2r_u() < 0.85 ? (float)p2r_share(code) : 0.0f;
    p.train.div = p2r_u() < 0.5 ? 0 : (uint8_t)(1 + p2r_rnd() % 10u);
    p.train.rate_hz = p2r_rate();
    p.train.jitter = p2r_u() < 0.5 ? 0.0f : (float)(0.5 * p2r_u());
    p.train.count = p2r_u() < 0.8 ? 0 : (uint8_t)(2 + p2r_rnd() % 39u);
    if (sweep) {                                  /* a free sweep: swung, jitter 0, the rate x1/8 .. x8 */
        p.train.div = 0;
        p.train.jitter = 0.0f;
        p.train.alt = 1;
        p.train.count = 0;
        p.swing = (float)p2r_share(code);
        p.train.rate_hz = (float)(2.0 * pow(10.0, p2r_u()));
        lnr = log(8.0) * (2.0 * p2r_u() - 1.0);
        r0 = (double)p.train.rate_hz;
        st->sw++;
    }
    p2r_s2 = (seed * 2246822519u + (uint32_t)ep * 3266489917u) | 1u;
    tempo = !sweep && p2r_u2() < 0.3;
    chunk = p2r_u2() < 0.3;
    if (tempo)
        nbpm = 1 + (long)(p2r_rnd2() % 4096u);
    st->tp += tempo;
    st->ch += chunk;
    pk_start(&v, &p, bpm, seed * 977u + (uint32_t)ep);
    np = (double)(pk_period_s(&p.train, bpm) * PK_SR);
    s = p2r_share(code);
    nxt = 1 + (long)(p2r_rnd() % 512u);
    seg_np = np;
    seg_ok = p.swing > 0.0f && p.train.alt && (p.train.div || p.train.jitter == 0.0f);
    for (t = 0; t < len && !p2r_bad; t++) {
        int swg = p.swing > 0.0f && p.train.alt, on, k1 = 1, tstep = 0;
        double rs = 1.0, rl = 1.0;                /* (a tempo step at this sample: a due onset's carry scaled too) */
        if (t == nxt) {                           /* an update */
            pk_patch_t o = p;
            float obpm = bpm;
            int k = (int)(p2r_rnd() % 9u), sw1, ch;
            double L, onp = np;
            nxt = t + 1 + (long)(p2r_rnd() % 512u);
            if (sweep)
                p.train.rate_hz = (float)(r0 * exp(lnr * (double)t / (double)len));
            else if (p2r_u() < pch) {
                if (k == 0)
                    p.train.rate_hz = p2r_rate();
                else if (k == 1)
                    p.train.rate_hz *= p2r_u() < 0.5 ? 8.0f : 0.125f;
                else if (k == 2)
                    p.train.rate_hz *= (float)(0.9 + 0.2 * p2r_u());
                else if (k == 3 && p.train.div)
                    p.train.div = (uint8_t)(1 + p2r_rnd() % 10u);
                else if (k == 4)
                    p.train.div = p.train.div ? 0 : (uint8_t)(1 + p2r_rnd() % 10u);
                else if (k == 5) {
                    code = 1 + (int)(p2r_rnd() % 62u);
                    if (p.swing > 0.0f)
                        p.swing = (float)p2r_share(code);
                } else if (k == 6)
                    p.swing = p.swing > 0.0f ? 0.0f : (float)p2r_share(code);
                else if (k == 7)
                    p.train.alt = !p.train.alt;
                else
                    p.train.jitter = p2r_u() < 0.5 ? 0.0f : (float)(0.5 * p2r_u());
            }
            p.train.rate_hz = fminf(fmaxf(p.train.rate_hz, 0.04f), 130.0f);
            if (tempo && p2r_u2() < 0.05)         /* (a tempo step the update carries: the frame not rescaled) */
                bpm = (float)(30.0 + 270.0 * p2r_u2());
            if (!sweep && !rel && n_on && p2r_u() < 0.004) {
                pk_release_last(&v);
                rel = 1;
                t_rel = t;
                exact = i3 = 0;
            }
            pk_update(&v, &p, bpm);
            st->upd++;
            np = (double)(pk_period_s(&p.train, bpm) * PK_SR);
            s = p2r_share(code);
            sw1 = p.swing > 0.0f && p.train.alt;
            ch = o.train.rate_hz != p.train.rate_hz || o.train.div != p.train.div || o.swing != p.swing ||
                 o.train.alt != p.train.alt || o.train.jitter != p.train.jitter || obpm != bpm;
            if (o.train.alt != p.train.alt)
                alt_kept = 0;
            if (sw1 != swg || o.train.alt != p.train.alt) /* (entered or left: the frame's ta estimated, pack.c) */
                exact = i3 = 0;
            if ((o.train.div != 0) != (p.train.div != 0))
                i3 = 0;
            if (sw1 && exact && i3 && !(v.flags & PKF_BNEXT)) {   /* a pending: its place now */
                double ta = (double)(t - last_a);
                if (p.train.div) {
                    sync_pl = 1;
                    np_pl = np;
                } else {
                    pmin *= np / np_pl;
                    pmax *= np / np_pl;
                    np_pl = np;
                    pmin = fmax(pmin, ta);        /* (passed: at once) */
                    pmax = fmax(pmax, ta);
                }
            }
            if (sw1 && exact)
                t_upd = t;
            L = (double)v.left;                   /* (swung: (-1, 2 np], a due onset's carry kept (fix 1); the even
                                                   * train's as it was (Fiber's): an onset due at the next sample has
                                                   * left in (-1, 0], rescaled with the gap: a late onset, pk_onset's
                                                   * F1 guard) */
            p2r_req(isfinite(v.left) && (sw1 ? L > -1.0 : L >= -fmax(1.0, np / onp)) && L <= 2.0 * np + 1e-3,
                    "I4 left after an update", seed, ep, t, L, np);
            st->lmax = fmax(st->lmax, L / np);
            if (ch) {                             /* I5: the window from the segment's first a */
                if (seg_ok && seg_a >= 0 && (double)(t - seg_a) >= 4.0 * seg_np) {
                    double want = 2.0 * (double)(t - seg_a) / seg_np;
                    p2r_req(fabs((double)seg_n - want) <= 2.0, "I5 a constant window's onsets", seed, ep, t,
                            (double)seg_n, want);
                    st->i5++;
                }
                seg_ok = sw1 && (p.train.div || p.train.jitter == 0.0f) && !rel;
                seg_a = -1;
                seg_n = 0;
                seg_np = np;
            }
            swg = sw1;
        }
        if (t == nbpm) {                          /* (fix 1) a tempo step pk_render sees first: synced, the frame
                                                   * rescaled in beats (ta with left), so are the frame's times */
            float nb = p2r_u2() < 0.5 ? (float)(30.0 + 270.0 * p2r_u2()) : bpm * (p2r_u2() < 0.5 ? 2.0f : 0.5f);
            nb = fminf(fmaxf(nb, 30.0f), 300.0f);
            nbpm = t + 1 + (long)(p2r_rnd2() % 4096u);
            if (nb != bpm) {
                double nnp = (double)(pk_period_s(&p.train, nb) * PK_SR);
                bpm = nb;
                tstep = 1;
                if (p.train.div) {
                    double r = nnp / np;
                    rs = fmax(1.0, r);
                    rl = r;
                    if (last_a > NONE)
                        last_a = (double)t - ((double)t - last_a) * r;
                    if (t_b > NONE)
                        t_b = (double)t - ((double)t - t_b) * r;
                    if (t_upd > NONE)
                        t_upd = (double)t - ((double)t - t_upd) * r;
                    pmin *= r;
                    pmax *= r;
                    np_pl *= r;
                    np = nnp;
                    st->tr++;
                }
                seg_ok = swg && (p.train.div || p.train.jitter == 0.0f) && !rel;   /* (I5: a new window) */
                seg_a = -1;
                seg_n = 0;
                seg_np = np;
            }
        }
        if (chunk) {                              /* (fix 1) a chunk: to the next update or tempo step at most, and
                                                   * to the first onset in it (its last sample) */
            long cap = nxt - t;
            k1 = 1 + (int)(p2r_rnd2() % 32u);
            if (nbpm > t && nbpm - t < cap)
                cap = nbpm - t;
            if (len - t < cap)
                cap = len - t;
            if ((long)k1 > cap)
                k1 = (int)cap;
            if (tstep)                            /* (the render rescales left first: the sample alone) */
                k1 = 1;
            if (pk_onset_due(&v, k1))
                for (k1 = 1; !pk_onset_due(&v, k1); k1++)
                    ;
        }
        if (sweep)
            integ += (double)k1 / np;
        on = p2r_stepn(&v, bpm, k1, &isb, &l0);
        l0 *= rl;                                 /* (pk_render rescales left before the onset) */
        t += k1 - 1;                              /* (t: the chunk's last sample, the onset's) */
        if (!on) {
            if (!(v.flags & PKF_TRAIN))
                break;
            continue;
        }
        /* an onset at t: I1, I4; then I2 (b) or I3 (a) */
        n_on++;
        st->on++;
        if (have_on && alt_kept && p.train.alt)
            p2r_req(isb != prev_b, "I1 a, b alternate", seed, ep, t, (double)prev_b, (double)isb);
        if (v.flags & PKF_TRAIN) {
            double L = (double)v.left + 1.0;      /* (the gap after it: one sample since) */
            p2r_req(isfinite(v.left) && L > 0.0 && L <= 2.0 * np + 1e-3, "I4 left after an onset", seed, ep, t, L, np);
        }
        if (rel) {
            rel_n++;
            p2r_req(rel_n == 1 && !(v.flags & PKF_TRAIN), "pk_release_last: the next onset the last", seed, ep, t,
                    (double)rel_n, 0.0);
        }
        if (swg && !isb) {                        /* core a's */
            if (exact && i3 && t_b > NONE) {
                double d = (double)t - last_a, tl = 1.5 * rs + 2e-6 * np_pl;
                st->i3++;
                p2r_req(t > t_b, "I3 a after b", seed, ep, t, (double)t_b, 0.0);
                if (sync_pl) {                    /* on a line of np_pl from the last a, the first not passed */
                    double kk = floor(d / np_pl + 0.5);
                    p2r_req(kk >= 1.0 && fabs(d - kk * np_pl) <= tl, "I3 synced a on a line", seed, ep, t, d, np_pl);
                    p2r_req((kk - 1.0) * np_pl <= (t_upd > t_b ? t_upd : t_b) - last_a + tl,
                            "I3 synced a: no line skipped", seed, ep, t, d, np_pl);
                } else
                    p2r_req(d >= pmin - tl && d <= pmax + tl, "I3 free a np after the last a", seed, ep, t, d,
                            pmin);
            }
            if (seg_ok && seg_a < 0)
                seg_a = t;
            last_a = (double)t + (l0 > -1.0 ? l0 : 0.0);   /* (its place: the carry, as pk_onset's ta) */
            exact = !rel;
            i3 = 0;
            t_b = t_upd = NONE;
        } else if (swg) {                         /* core b's */
            double pb = fmax(s * np, 1.0), d = (double)t - last_a, tl = 1.01 * rs + 2e-6 * np;   /* (fm_exp2f) */
            if (exact && last_a > NONE) {
                st->i2++;
                p2r_req(d >= pb - tl && d >= 1.0, "I2 b at share x np after a", seed, ep, t, d, pb);
                p2r_req(d <= pb + tl || t <= t_upd, "I2 b on its place, or at once", seed, ep, t, d, pb);
            }
            t_b = t;
            i3 = exact;
            t_upd = NONE;
            sync_pl = p.train.div != 0;
            np_pl = np;
            if (!sync_pl) {                       /* a's place: share x np + the rest, jittered (pack.c) */
                double g = (1.0 - s) * np, j = (double)p.train.jitter, lo = fmin((double)(PK_PERIOD_MIN * PK_SR), g);
                pmin = s * np + fmax(g * (1.0 - j), lo);
                pmax = s * np + fmax(g * (1.0 + j), lo);
                pmin = fmax(pmin, d + 1.0);       /* (passed: the next sample) */
                pmax = fmax(pmax, d + 1.0);
            }
        } else {
            exact = i3 = 0;
            if (!isb)
                last_a = (double)t + (l0 > -1.0 ? l0 : 0.0);
        }
        if (seg_a >= 0)
            seg_n++;
        prev_b = isb;
        have_on = 1;
        alt_kept = 1;
        if (!(v.flags & PKF_TRAIN))
            break;
    }
    if (rel && !p2r_bad && t < len)
        p2r_req(rel_n == 1, "pk_release_last: one onset", seed, ep, t, (double)rel_n, 0.0);
    if (!rel && p.train.count && !(v.flags & PKF_TRAIN) && !p2r_bad)
        p2r_req(n_on == (long)p.train.count, "a counted train's onsets", seed, ep, t, (double)n_on,
                (double)p.train.count);
    if (sweep && !p2r_bad) {                      /* I5: a sweep follows the rate's integral */
        double want = 2.0 * integ, tol = 3.0 + fabs(lnr);
        p2r_req(fabs((double)n_on - want) <= tol, "I5 a sweep's onsets follow the integral", seed, ep, t, (double)n_on,
                want);
        st->swerr = fmax(st->swerr, fabs((double)n_on - want));
    }
    if (seg_ok && seg_a >= 0 && (double)(t - seg_a) >= 4.0 * seg_np && !p2r_bad && !rel) {
        double want = 2.0 * (double)(t - seg_a) / seg_np;
        p2r_req(fabs((double)seg_n - want) <= 2.0, "I5 a constant window's onsets (end)", seed, ep, t, (double)seg_n,
                want);
        st->i5++;
    }
    (void)t_rel;
}
static void t_swing_prop(void)
{
    const char *e = getenv("PK_PROP_SEEDS"), *el = getenv("PK_PROP_LEN");
    int seeds = e ? atoi(e) : 10;
    long per = el ? atol(el) : 4000000L;
    p2r_stat_t st;
    memset(&st, 0, sizeof st);
    p2r_bad = 0;
    for (int sd = 1; sd <= seeds && !p2r_bad; sd++) {
        long used = 0;
        int ep = 0;
        p2r_s = (uint32_t)sd * 2654435761u | 1u;
        while (used < per && !p2r_bad) {
            long len = 20000 + (long)(p2r_rnd() % 400000u);
            p2r_episode((uint32_t)sd, ep++, len, &st);
            used += len;
            st.ep++;
        }
    }
    check("t_swing_prop: seeded episodes (updates every 1..512 samples, shares, swing, alt, sync, divisions, rates, "
          "jitter, release, tempo steps, chunks): I1-I5 hold",
          !p2r_bad && st.i2 > 1000 && st.i3 > 1000 && st.i5 > 20 && st.sw > 10 && st.tr > 20 && st.ch > 10);
    printf("       (%d seeds, %ld episodes (%ld sweeps), %ld onsets, %ld updates; I2 %ld, I3 %ld, I5 %ld checks; left at "
           "most %.3f np; a sweep off its integral by %.2f at most)\n", seeds, st.ep, st.sw, st.on, st.upd, st.i2, st.i3,
           st.i5, st.lmax, st.swerr);
    printf("       (%ld tempo episodes, %ld synced tempo steps in pk_render; %ld chunked episodes)\n", st.tp, st.tr,
           st.ch);
    if (p2r_bad)
        printf("       FIRST: %s\n", p2r_msg);
}

/* the motor's step across n samples, 32-sample renders: steps[i] after (i + 1) x 32 samples */
static void glide_run(pk_voice_t *v, int nb, float *steps)
{
    for (int b = 0; b < nb; b++) {
        float x[32] = {0};
        pk_render(v, 0, 120.0f, 1, x, 32);
        steps[b] = v->minc;
    }
}
static pk_patch_t glide_patch(void)               /* the motor alone, 250 Hz gliding to 1 kHz, tau 0.08 s */
{
    pk_patch_t p = quiet();
    p.core_a = p.core_b = -1;
    p.core_gain = 0.0f;
    p.motor_gain = 0.5f;
    p.motor_hz = 1000.0f;
    p.motor_hz0 = 250.0f;
    p.mglide_s = 0.08f;
    p.train.rate_hz = 0.1f;
    return p;
}

/* the glide: motor_hz0 to motor_hz, an exponential approach (time constant mglide_s): monotonic, ~63 % in tau, 95 %
 * within 3 tau; mglide_s 0: today's (~3 ms); motor_hz0 0: at the target from the start */
static void t_glide_rise(void)
{
    static float st[1200];
    pk_voice_t v;
    pk_patch_t p = glide_patch();
    float m0 = 250.0f / PK_SR, m1 = 1000.0f / PK_SR;
    int mono = 1, nb = 1200, tau = (int)ceilf(0.08f * PK_SR / 32.0f);   /* tau in blocks (111) */
    pk_start(&v, &p, 120.0f, 1);
    float s0 = v.minc;
    glide_run(&v, nb, st);
    for (int i = 1; i < nb; i++)
        mono &= st[i] >= st[i - 1];
    float half = (st[tau / 2 - 1] - m0) / (m1 - m0), one = (st[tau - 1] - m0) / (m1 - m0);
    float three = (st[3 * tau - 1] - m0) / (m1 - m0);
    check("t_glide_rise: starts at motor_hz0, rises monotonically", fabsf(s0 - m0) < 1e-7f && mono && st[0] > m0);
    check("  ~63 % of the way in tau (0.60..0.67), under half in tau / 2, 95 % within 3 tau",
          one > 0.60f && one < 0.67f && half < 0.5f && three >= 0.95f);
    printf("       (%.3f at tau / 2, %.3f at tau, %.4f at 3 tau)\n", (double)half, (double)one, (double)three);
    p.mglide_s = 0.0f;                            /* today's glide: there in ~3 ms */
    pk_start(&v, &p, 120.0f, 1);
    glide_run(&v, 20, st);
    float fast = (st[19] - m0) / (m1 - m0), first = (st[0] - m0) / (m1 - m0);   /* (today's: 32 / 128 a block) */
    int coded0 = v.mglide == 0;
    p.motor_hz0 = 0.0f;                           /* no start pitch: at the target at once (today's) */
    pk_start(&v, &p, 120.0f, 1);
    float at = v.minc;
    check("  mglide_s 0: today's glide exactly (mglide 0; a quarter of the way a 32-sample block, > 0.95 in 640 samples); "
          "motor_hz0 0: the target from the start",
          coded0 && first > 0.249f && first < 0.251f && fast > 0.95f && at == v.mtgt && fabsf(at - m1) < 1e-7f);
    printf("       (today's: %.4f of the way in 32 samples, %.4f in 640)\n", (double)first, (double)fast);
}

/* (G2) a slow glide reaches its target: 3 s (the rewind's), 220 -> 400 Hz, within 1 cent after 8 tau */
static void t_glide_tail(void)
{
    pk_voice_t v;
    pk_patch_t p = glide_patch();
    float x[64];
    p.motor_hz0 = 220.0f;
    p.motor_hz = 400.0f;
    p.mglide_s = 3.0f;
    p.train.rate_hz = 0.06f;
    pk_start(&v, &p, 120.0f, 1);
    for (int b = 0; b < 8 * 3 * 44100 / 64 + 1; b++) {
        memset(x, 0, sizeof x);
        pk_render(&v, 0, 120.0f, 1, x, 64);
    }
    double cents = 1200.0 * log2((double)v.mtgt / (double)v.minc);
    check("t_glide_tail: a 3 s glide, 220 -> 400 Hz: within 1 cent of the target after 8 tau", fabs(cents) < 1.0);
    printf("       (%.3f cents short)\n", cents);
}

/* (G3) the glide's time constant does not depend on the render's block: 10 ms, blocks of 1, 32, 64: tau within 1 % */
static void t_glide_blocks(void)
{
    int ok = 1;
    static const int bs[3] = {1, 32, 64};
    float est[3];
    for (int r = 0; r < 3; r++) {
        pk_voice_t v;
        pk_patch_t p = glide_patch();
        float x[64];
        p.mglide_s = 0.01f;
        pk_start(&v, &p, 120.0f, 1);
        float d0 = v.mtgt - v.minc;
        for (int i = 0; i < 448; i += bs[r]) {
            memset(x, 0, sizeof x);
            pk_render(&v, 0, 120.0f, 1, x, bs[r]);
        }
        est[r] = -448.0f / logf((v.mtgt - v.minc) / d0);
        ok &= fabsf(est[r] / 441.0f - 1.0f) < 0.01f;
    }
    check("t_glide_blocks: a 10 ms glide's tau the same (within 1 %) at blocks of 1, 32 and 64", ok);
    printf("       (tau %.1f %.1f %.1f samples, 441 asked)\n", (double)est[0], (double)est[1], (double)est[2]);
}

/* (G8) a hit's pitch transposes the motor's start pitch with its target (pk_transpose: the drumline's pk_patch_of):
 * +12 doubles both (0 stays 0, today's); the voice then glides from twice the start */
static void t_transpose(void)
{
    pk_voice_t v;
    pk_patch_t p = glide_patch(), q;
    pk_transpose(&p, 12.0f);
    pk_start(&v, &p, 120.0f, 1);
    q = glide_patch();
    q.motor_hz0 = 0.0f;
    pk_transpose(&q, 12.0f);
    check("t_transpose: +12: motor_hz and motor_hz0 doubled, the glide from 500 Hz; motor_hz0 0 stays 0",
          fabsf(p.motor_hz - 2000.0f) < 0.01f && fabsf(p.motor_hz0 - 500.0f) < 0.01f && fabsf(p.semi - 12.0f) < 1e-6f &&
          fabsf(v.minc * PK_SR - 500.0f) < 0.01f && q.motor_hz0 == 0.0f);
}

/* the glide followed live: pk_update mid-glide moves the target (and the time constant) and keeps the step and the
 * phase (no restart at motor_hz0) */
static void t_glide_follow(void)
{
    static float st[1200];
    pk_voice_t v;
    pk_patch_t p = glide_patch();
    float m2 = 2000.0f / PK_SR;
    pk_start(&v, &p, 120.0f, 1);
    glide_run(&v, 55, st);                        /* tau / 2 */
    float inc = v.minc, ph = v.mph;
    uint8_t g0 = v.mglide;
    p.motor_hz = 2000.0f;
    p.mglide_s = 0.32f;
    pk_update(&v, &p, 120.0f);
    int kept = v.minc == inc && v.mph == ph && fabsf(v.mtgt - m2) < 1e-7f && v.mglide != g0 && v.mglide != 0;
    glide_run(&v, 1200, st);
    int mono = st[0] >= inc;
    for (int i = 1; i < 1200; i++)
        mono &= st[i] >= st[i - 1];
    int tau = (int)(0.32f * PK_SR / 32.0f + 0.5f);   /* 441 blocks */
    float one = (st[tau - 1] - inc) / (m2 - inc);
    check("t_glide_follow: pk_update mid-glide: the step and the phase kept, the new target and time constant taken",
          kept);
    check("  then on from there, monotonically, at the new constant (~63 % in its tau)", mono && one > 0.60f &&
          one < 0.67f);
    printf("       (%.3f of the way at the new tau)\n", (double)one);
}

/* the flash's whine: count 2, lastb, core b -1: the motor sounds through the gap (gliding up); onset 2 is silent and
 * releases it (motor_rel), the voice ends */
static void t_motor_gap_whine(void)
{
    static smp_cache_t c;
    static float y[88200];
    pk_voice_t v;
    pk_patch_t p = quiet();
    int on2 = -1, end = -1, ok = 1;
    float gap = 1.0f, rel;
    p.core_b = -1;
    p.lastb = 1;
    p.core_gain = 0.5f;
    p.motor_gain = 0.3f;
    p.motor_hz = 3000.0f;
    p.motor_hz0 = 750.0f;
    p.mglide_s = 0.15f;
    p.motor_rel = 0.05f;
    p.train.rate_hz = 2.0f;                       /* the recharge: 0.5 s */
    p.train.count = 2;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    memset(y, 0, sizeof y);
    for (int i = 0; i < 88200; i += 32) {
        uint8_t ev = v.events;
        int r = pk_render(&v, &c, 120.0f, 0, &y[i], 32);
        if (v.events != ev && v.events == 2)
            on2 = i;
        if (!r && end < 0)
            end = i;
    }
    for (int w = 1323; on2 > 0 && w + 441 <= on2; w += 441) {   /* every 10 ms of the gap from 30 ms */
        float pk = peak_in(y, w, w + 441);
        gap = fminf(gap, pk);
        ok &= pk > 0.1f;
    }
    rel = on2 > 0 ? peak_in(y, on2 + 2205 + 32, on2 + 2205 + 32 + 441) : 1.0f;   /* motor_rel + a chunk on */
    check("t_motor_gap_whine: the motor sounds through the gap (each 10 ms > 0.1)", on2 > 0 && ok);
    check("  onset 2 silent: the motor released over motor_rel (<= e^-1 + 10 % of the gap's within motor_rel + a "
          "chunk), the voice ends", on2 > 0 && rel <= 0.47f * gap && end > on2 && end < on2 + 44100);
    printf("       (gap min %.3f, %.3f after motor_rel; onset 2 at %d, end at %d)\n", (double)gap, (double)rel, on2,
           end);
}

/* pk_release_last: a running train's next onset is its last, within 5 ms (lastb: core b's, the rewind's zip); then
 * it ends. Before the first onset (a tap): no-op (the tap's one onset, core a, no b) */
static void t_release_last(void)
{
    static smp_cache_t c;
    static int32_t on[MAXSW];
    static uint8_t isb[MAXSW];
    pk_voice_t v;
    pk_patch_t p = quiet();
    int j, k, end = -1;
    p.lastb = 1;
    p.train.rate_hz = 2.0f;                       /* 22050 apart, held: count 0 */
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    for (j = 0; j < 30000; j++) {                 /* onsets at 0 and 22050 */
        float x = 0.0f;
        pk_render(&v, &c, 120.0f, 1, &x, 1);
    }
    pk_release_last(&v);
    k = 0;
    uint8_t ev = v.events;
    for (j = 0; j < 88200; j++) {
        float x = 0.0f;
        int r = pk_render(&v, &c, 120.0f, 0, &x, 1);
        if (v.events != ev) {
            pk_view_t w;
            ev = v.events;
            pk_view(&v, &w);
            on[k] = j;
            isb[k++] = (w.flags & PKV_B) != 0;
        }
        if (!r) {
            end = j;
            break;
        }
    }
    check("t_release_last: one onset within 5 ms (core b's: lastb), then the voice ends", k == 1 && on[0] <= 221 &&
          isb[0] && v.events == 3 && end > on[0]);
    if (k)
        printf("       (the last onset %d samples after the call; ended %d)\n", (int)on[0], end);
    smp_cache_reset(&c);                          /* a tap: called before the first onset */
    pk_start(&v, &p, 120.0f, 1);
    pk_release_last(&v);
    k = 0;
    ev = 0;
    for (j = 0; j < 88200; j++) {
        float x = 0.0f;
        int r = pk_render(&v, &c, 120.0f, 0, &x, 1);
        if (v.events != ev) {
            pk_view_t w;
            ev = v.events;
            pk_view(&v, &w);
            isb[k++] = (w.flags & PKV_B) != 0;
        }
        if (!r)
            break;
    }
    check("  before the first onset (a tap): the tap's one onset, core a (no b)", k == 1 && !isb[0]);
}

/* pk_release_last on a voice with no train running (its count played, or ended): nothing changes, no onset */
static void t_release_last_idle(void)
{
    static smp_cache_t c;
    pk_voice_t v, w;
    pk_patch_t p = quiet();
    int same = 1, more = 0;
    p.lastb = 1;
    p.train.count = 1;
    smp_cache_reset(&c);
    pk_start(&v, &p, 120.0f, 1);
    for (int r = 0; r < 2; r++) {                 /* the count played (the core sounds on); then ended */
        float x[64] = {0};
        for (int i = 0; i < (r ? 4000 : 2); i++)
            if (!pk_render(&v, &c, 120.0f, 0, x, 64))
                break;
        w = v;
        pk_release_last(&v);
        same &= memcmp(&v, &w, sizeof v) == 0;
        uint8_t ev = v.events;
        for (int i = 0; i < 100; i++)
            pk_render(&v, &c, 120.0f, 0, x, 64);
        more |= v.events != ev;
    }
    check("t_release_last_idle: no train (count played; ended): the voice unchanged, no onset", same && !more &&
          (v.flags & PKF_END));
}

/* the two long divisions: div 9 = 2 beats, 10 = 4 beats (the flash's synced recharge); 1..8 and the sewing bands as
 * before (PK_NDIV 8) */
static void t_div_x(void)
{
    static const float old[8] = {1.0f, 0.5f, 0.25f, 0.125f, 2.0f / 3.0f, 1.0f / 3.0f, 1.0f / 6.0f, 1.0f / 12.0f};
    pk_train_t t = {10.0f, 9, 0, 0, 0.0f, 0};
    int ok = 1, bands = 1, ons = 1;
    float s9 = pk_period_s(&t, 120.0f);
    t.div = 10;
    float s10 = pk_period_s(&t, 120.0f);
    t.div = 11;
    float s11 = pk_period_s(&t, 120.0f);
    for (int d = 1; d <= 8; d++) {
        t.div = (uint8_t)d;
        ok &= pk_period_s(&t, 120.0f) == 0.5f * old[d - 1];
    }
    for (int v = 0; v <= 127; v++)
        bands &= pack_band(v) == v * 8 / 128;
    for (int d = 9; d <= 10; d++) {               /* a voice at them: onsets 1 and 2 s apart at 120 BPM */
        static smp_cache_t c;
        pk_voice_t v;
        pk_patch_t p = quiet();
        int32_t on[MAXON];
        int end;
        p.train.div = (uint8_t)d;
        smp_cache_reset(&c);
        pk_start(&v, &p, 120.0f, 1);
        int k = onsets(&v, &c, 120.0f, 120.0f, 0, 1 << 30, 3 * 44100 * (d - 8) + 10, on, &end);
        ons &= k == 4 && abs(on[1] - 44100 * (d - 8)) <= 1 && abs(on[3] - 3 * 44100 * (d - 8)) <= 1;
    }
    check("t_div_x: div 9 = 2 beats (1 s at 120), 10 = 4 beats (2 s), past 10 held at 10", s9 == 1.0f && s10 == 2.0f &&
          s11 == 2.0f && PK_NDIV_X == 10);
    check("  a train at div 9 and 10: its onsets 1 and 2 s apart (+-1)", ons);
    check("  divisions 1..8 as before; PK_NDIV 8: the sewing bands (pack_band) unchanged", ok && bands &&
          PK_NDIV == 8);
}

/* the voice: 132 B (dvoice_t's union, ps F30): shape and mglide in the padding after ccore */
_Static_assert(sizeof(pk_voice_t) <= 132, "pk_voice_t fits dvoice_t's union");
static void t_voice_size(void)
{
    check("t_voice_size: sizeof(pk_voice_t) 132; shape at 130, mglide at 131 (the padding)",
          sizeof(pk_voice_t) == 132 && offsetof(pk_voice_t, shape) == 130 && offsetof(pk_voice_t, mglide) == 131);
}
#endif

int main(void)
{
    t_period_free();
    t_train_sync_120();
    t_train_sync_edges();
    t_train_tempo_change();
    t_sync_jitter_grid();
    t_train_count();
    t_train_held();
    t_alt();
    t_core_cut();
    t_cache_lost();
    t_cut_cache_lost();
    t_thump();
#ifndef PK_OLD
    t_motor_attack();
    t_set_motor();
    t_motor_res();
    t_res_kick();
    t_onset_due();
    t_level_own();
    t_swing_gap();
    t_swing_update();
    t_swing_log();
    t_swing_wrap_jitter();
    t_late_onset();
    t_swing_off();
    t_swing_near_a();
    t_swing_sweep32();
    t_swing_sync_short();
    t_swing_share_sync();
    t_swing_steps();
    t_swing_enter();
    t_swing_tempo();
    t_swing_motor_off();
    t_swing_carry();
    t_swing_off_motor();
    t_swing_late_b();
    t_swing_prop();
    t_lastb_core();
    t_lastb_silent();
    t_lastb_silent_quiet();
    t_laststrike_only_last();
    t_thump_no_double();
    t_shape_follow();
    t_glide_rise();
    t_glide_follow();
    t_glide_tail();
    t_glide_blocks();
    t_transpose();
    t_motor_gap_whine();
    t_release_last();
    t_release_last_idle();
    t_div_x();
    t_voice_size();
#endif
    t_layers_bounded();
    t_no_core();
    t_jitter_seeded();
    t_view();
    t_cost();
    printf(bad ? "pack: FAILED\n" : "pack: all passed\n");
    return bad;
}
