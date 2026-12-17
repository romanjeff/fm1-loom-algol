/* SPDX-License-Identifier: MPL-2.0 */
/* Fiber Art's models as patches of the packs' voice (pack_fiber.h, pack.h). Each is a mapping, its knobs to a
 * pk_patch_t: the voice does the rest. The layers' gains at their maxima sum to 1 at most (pk_start's normalisation
 * never engages, so a knob's level is the level heard). A hit's random (rnd) moves each model's continuous knobs a
 * little, together; the switches and the counts read their knobs raw. pitch: +-12 semitones (64 = 0) on the core and
 * every pitched layer.
 *
 * sewing (64), held: a train of stitches while the key or the step is held, each the needle's core (fa stitch h, the
 * heavy, slower machine; fa stitch l, the light one) over the motor's hum. Two layers only (a resonator cost ~30
 * instructions a sample a voice more, past twice the sample model's cost: Task 5's measure).
 *   rate    free: 1..20 stitches a second (exponential); sync on: eight bands, 1/4 1/8 1/16 1/32 and their triplets
 *   sync    off / on (a switch)
 *   hum     the motor's level (0..0.35)
 *   click   the needle's core: its level (0..0.55) and its low-pass (1.2 kHz .. open)
 *   weight  heavy (core h, the motor 50 Hz, a slow spin-up) .. light (core l, 140 Hz, quick); the core switches at 64
 *   wobble  the rate's and the motor pitch's jitter, 0..8 %
 *
 * scissors (65), held: cutting while the key or the step is held (as the sewing machine), the snips alternating the two
 * cores (fa snip a, b; +-8 % in time, seeded), each with a tear (the noise burst) and the blade's ring (the resonator);
 * one snip when not held (a one-shot, a short step, a generator's hit).
 *   speed   1.5 .. 12 snips a second (exponential), apart from the pitch (a fast cut pitched low: each snip cut by the
 *           next, through the voice's 2 ms fade)
 *   blade   dull .. bright: the ring 2 .. 6 kHz, its Q 20 .. 60 and its level (0 .. 0.4: none at 0), struck at each
 *           snip (pack.h res_kick); the core 0.3
 *   fabric  silk (a quiet high tear, 6 kHz, the core open) .. denim (a louder low-mid tear, 800 Hz, the core low-passed
 *           to 1.5 kHz). The band is unity-peak, so a lower band of the same Q passes less of the white noise (its
 *           power goes as its width): the level is made up by sqrt(6 kHz / the band) before the fabric's own rise
 *
 * punch (66): the punch's press (fa punch b: low, 125..250 Hz) under a thump and a metal ring; its crack (fa punch a:
 * bright, 2..4 kHz, the louder hit) a flam 10 ms before. (One core at a time a voice, pack.h: the crack's core is cut
 * by the press's after its first 10 ms, its transient.) The cores' roles are their sounds, not their names: the
 * plan's "core b over core a" assumed b the crack; Task 4's cuts made a the bright one. Both through a 4 kHz low-pass
 * (punch b's room tone, broadband, 30 dB under: gated out of its cut since Task 10, the top kept off).
 *   thud    the thump: a sine falling to 90 .. 45 Hz (from 2.5x), its level 0 .. 0.2 (0.01 + its square root: the
 *           knob's lower half heard; 0 none), its decay 80 .. 250 ms
 *   crack   the crack's level over the press's: 0 none (the press alone, one onset), then 0.5x .. 1.5x
 *   ring    the metal's ring at 1.2 kHz: Q 4 .. 60 (its decay: pack.h holds Q to 60, a 16 ms time constant here)
 *           and its level, 0 .. 0.35 (0: none)
 *
 * knit (67), held: the needles knit while the key or the step is held: a click again and again (single), or click,
 * clack, click, clack (pair: the clack at 3/4 level); not held, one click or one click-clack.
 *   rate     the gap between onsets, 250 .. 40 ms (exponential)
 *   material wood (fa click b, low-passed from 3 kHz, its level made up a little: still ~8 dB under metal; the
 *            resonator 900 Hz, Q 8) .. metal (fa click a, open; 3.2 kHz, Q 30); the core switches at 64
 *   pair     single / click-clack (a switch) */
#include "drumline.h"
#include "pack.h"
#include "pack_fiber.h"
#include "pack_kit.h"                                 /* (the divisions' band and names, a rate's text: ps P1) */
#include "fastmath.h"
#define SMP_PKC_ONLY                          /* (samples.h: the cores' enum, PKC_*, not the tables) */
#include "samples.h"

#define LOG2_20 4.32192809f                         /* the free rate: 20^k = 2^(k log2 20) */
#if MOD_FIBER                                       /* (a build without the pack has no cores, and no voice) */
#define CORE(c) ((int8_t)(c))
#else
#define CORE(c) ((int8_t)-1)
#endif

static const char *const KNIT_PAIR_N[2] = {"single", "pair"};

static float clamp01(float x) { return fm_clampf(x, 0.0f, 1.0f); }
static int raw(float k) { return (int)(k * 127.0f + 0.5f); }
static float semi_of(float k) { return fm_clampf((float)(raw(k) - 64) * (12.0f / 63.0f), -12.0f, 12.0f); }
static float snip_hz(float k) { return 1.5f * fm_exp2f(3.0f * k); }   /* the scissors' speed: 1.5 .. 12 snips a second */

static void sew_patch(const float k[8], float rnd, pk_patch_t *p)
{
    float w = clamp01(k[4] + 0.15f * rnd), semi = semi_of(k[6]);
    float click = clamp01(k[3] + 0.2f * rnd);
    semi += 0.5f * rnd;
    p->core_a = CORE(raw(k[4]) < 64 ? PKC_STITCH_H : PKC_STITCH_L);
    p->core_gain = 0.55f * click;
    p->core_lp = click < 0.99f ? 1200.0f * fm_exp2f(4.0f * click) : 0.0f;
    p->semi = semi;
    if (k[1] > 0.0f) {                                /* sync: the band, raw (no random onto the grid) */
        p->train.div = (uint8_t)(pack_band(raw(k[0])) + 1);
        p->train.rate_hz = 0.0f;
    } else
        p->train.rate_hz = fm_exp2f(k[0] * LOG2_20) * (1.0f + 0.1f * rnd);
    p->train.jitter = 0.08f * clamp01(k[5] + 0.3f * fm_fabsf(rnd));
    p->train.unit = 1;
    p->motor_hz = 50.0f * fm_exp2f(1.5f * w + semi * (1.0f / 12.0f));
    p->motor_gain = 0.35f * clamp01(k[2] + 0.2f * rnd);
    p->motor_att = 0.02f + 0.25f * (1.0f - w);
    p->motor_rel = 0.05f;
}

/* scissors: core 0.38, ring 0.25, tear 0.3 at most (blade 127 peaks near -9 dBFS at the default volume); pr: the pitch's
 * ratio (the ring and the tear follow it; the speed does not) */
static void snip_patch(const float k[8], float rnd, float pr, pk_patch_t *p)
{
    float blade = clamp01(k[1] + 0.15f * rnd), fab = clamp01(k[2] + 0.15f * rnd);
    p->core_a = CORE(PKC_SNIP_A);
    p->core_b = CORE(PKC_SNIP_B);
    p->core_gain = 0.38f;
    p->b_gain = 1.0f;
    p->core_lp = fab > 0.02f ? 12000.0f * fm_exp2f(-3.0f * fab) : 0.0f;
    p->train.rate_hz = snip_hz(k[0]);
    p->train.unit = 1;
    p->train.alt = 1;
    p->train.jitter = 0.08f;
    p->res_hz = 2000.0f * fm_exp2f(1.585f * blade) * pr;
    p->res_q = 20.0f + 40.0f * blade;
    p->res_gain = 0.25f * blade;
    p->res_kick = 1.0f;                               /* (struck at each snip: x 3 the usual) */
    p->noise_hz = 6000.0f * fm_exp2f(-2.907f * fab) * pr;   /* 6 kHz .. 800 Hz */
    p->noise_bw = 1.5f;
    p->noise_len = 0.06f + 0.1f * fab;
    p->noise_gain = 0.1096f * (0.35f + 0.65f * fab) * fm_exp2f(1.4535f * fab);   /* (x sqrt(6000 / the band)) */
}

/* punch: core 0.45 at most (the crack: 0.3 x 1.5), thump 0.2, ring 0.35 */
static void punch_patch(const float k[8], float rnd, float pr, pk_patch_t *p)
{
    float thud = clamp01(k[0] * (1.0f + 0.2f * rnd)), crack = clamp01(k[1] + 0.1f * rnd);
    float ring = clamp01(k[2] * (1.0f + 0.2f * rnd));
    p->core_a = CORE(PKC_PUNCH_B);
    p->core_gain = 0.3f;
    if (raw(k[1]) > 0) {                              /* the crack, then the press (alternating: a's core first) */
        float c = 0.3f * (0.5f + crack);
        p->core_a = CORE(PKC_PUNCH_A);
        p->core_b = CORE(PKC_PUNCH_B);
        p->core_gain = c;
        p->b_gain = 0.3f / c;
        p->train.alt = 1;
    }
    p->core_lp = 4000.0f;                             /* (punch b's room tone, 30 dB under: its top off) */
    p->train.rate_hz = 100.0f;
    p->train.count = p->train.unit = (uint8_t)(1 + p->train.alt);   /* (a one-shot: no train while held) */
    p->thump_hz = 90.0f * fm_exp2f(-thud) * pr;
    p->thump_drop = 1.5f;
    p->thump_gain = thud > 0.0f ? 0.2f * (0.05f + 0.95f * fm_sqrtf(thud)) : 0.0f;   /* (the lower half heard) */
    p->thump_len = 0.08f + 0.17f * thud;
    p->res_hz = 1200.0f * pr;
    p->res_q = 4.0f + 56.0f * ring;
    p->res_gain = 0.35f * ring;
}

/* knit: core 0.85 (wood) .. 0.65 (metal), ring 0.15 .. 0.3 */
static void knit_patch(const float k[8], float rnd, float pr, pk_patch_t *p)
{
    float r = clamp01(k[0] + 0.1f * rnd), m = clamp01(k[1] + 0.1f * rnd);
    p->core_a = p->core_b = CORE(raw(k[1]) < 64 ? PKC_CLICK_B : PKC_CLICK_A);
    p->core_gain = 0.85f - 0.2f * m;                  /* (wood's low-pass takes its click's top: made up) */
    p->b_gain = 0.75f;
    p->core_lp = 3000.0f * fm_exp2f(3.0f * m);       /* (open from m 0.7: past PK_FMAX) */
    p->train.rate_hz = 4.0f * fm_exp2f(2.64385619f * r);   /* the gap 250 .. 40 ms */
    p->train.unit = (uint8_t)(k[2] > 0.0f ? 2 : 1);
    p->train.alt = (uint8_t)(p->train.unit - 1);
    p->res_hz = 900.0f * fm_exp2f(1.83f * m) * pr;
    p->res_q = 8.0f + 22.0f * m;
    p->res_gain = 0.15f + 0.15f * m;
}

void fiber_patch(int model, const float k[8], float rnd, pk_patch_t *out)
{
    uint8_t *z = (uint8_t *)out;
    float semi;
    for (unsigned i = 0; i < sizeof *out; i++)
        z[i] = 0;
    out->core_a = out->core_b = -1;
    rnd = fm_clampf(rnd, -1.0f, 1.0f);
    if (model == DM_SEW) {
        sew_patch(k, rnd, out);
        return;
    }
    semi = semi_of(k[3]) + 0.5f * rnd;
    out->semi = semi;
    semi = fm_exp2f(semi * (1.0f / 12.0f));           /* (the layers' ratio) */
    if (model == DM_SCISSORS)
        snip_patch(k, rnd, semi, out);
    else if (model == DM_PUNCH)
        punch_patch(k, rnd, semi, out);
    else if (model == DM_KNIT)
        knit_patch(k, rnd, semi, out);
}

const char *fiber_knob_text(int model, int k, int v, const uint8_t *key)
{
    if (model == DM_KNIT && k == 2)
        return KNIT_PAIR_N[v != 0];
    if ((model != DM_SEW && model != DM_SCISSORS) || k != 0)
        return 0;
    if (model == DM_SEW && key[DP_K2])
        return PACK_DIV_N[pack_band(v)];
    return pack_rate_text(model == DM_SEW ? fm_exp2f((float)v * (LOG2_20 / 127.0f)) : snip_hz((float)v * (1.0f / 127.0f)));
}

int fiber_switch(int model, int k) { return (model == DM_SEW && k == 1) || (model == DM_KNIT && k == 2); }
