/* SPDX-License-Identifier: MPL-2.0 */
/* The packs' shared voice (pack.h): the train, the core and four synthesized layers. Rendered in chunks of up to PK_CH
 * samples that end where an onset falls, so an onset always starts a chunk; within a chunk each block runs its own
 * loop (a silent block costs one test a chunk). The two band-passes share one filter (svf_bp); the fades (after a cut,
 * a core's end or its cache taken: 2 ms after an onset at most) are one helper (pk_fades). Cold: pk_start, the onset,
 * the fades, the view, pk_update and their helpers (tools/size_fns.py COLD). */
#include "pack.h"
#include "fastmath.h"

#define PK_CH 32                          /* samples a chunk, at most */
#define Q16 65535.0f
#define PK_FMAX (0.45f * PK_SR)           /* the filters' and oscillators' ceiling, Hz */
#define PK_QUIET 1e-5f                    /* a layer below this (its level now) is silent */
#define PK_NOINLINE __attribute__((noinline))
#define MOTOR_H2 0.35f                    /* the motor's second harmonic's level */
#define MOTOR_NORM 0.82f                  /* 1 / the peak of sin x + 0.35 sin 2x (1.21) */
#define MOTOR_GLIDE (1.0f / 128.0f)       /* pk_set_motor's pitch: the share of the way a sample (~3 ms) */
#define K20 (1.0f / 1048576.0f)           /* 2^-20: the decays' unit (1 - k) */
#define K24 (1.0f / 16777216.0f)          /* 2^-24: the motor's rates' unit */
#define MG_T0 0.005f                      /* the motor's glide (pk_voice_t mglide n): 5 ms x 2^((n - 1) / 24), n 1..255 */
#define PK_REL_LAST (0.005f * PK_SR)      /* pk_release_last: the last onset within 5 ms */

/* the divisions in beats: 1/4, 1/8, 1/16, 1/32 notes, then their triplets; then 2 and 4 beats (the flash's, ps P2) */
static const float DIV_BEATS[PK_NDIV_X] = {1.0f, 0.5f, 0.25f, 0.125f, 2.0f / 3.0f, 1.0f / 3.0f, 1.0f / 6.0f,
                                           1.0f / 12.0f, 2.0f, 4.0f};

static uint16_t q16(float x) { return (uint16_t)(fm_clampf(x, 0.0f, 1.0f) * Q16 + 0.5f); }
static float clampf(float x, float lo, float hi) { return x >= lo ? (x <= hi ? x : hi) : lo; }   /* (NaN -> lo) */
/* a decay to -60 dB in len seconds: 1 - k, 2^-20 (len 0.0025..1) */
static uint16_t decay16(float len)
{
    return (uint16_t)((1.0f - fm_expf(-6.9078f / (clampf(len, 0.0025f, 1.0f) * PK_SR))) * 1048576.0f + 0.5f);
}
/* a one-pole's coefficient for a time constant of t seconds (0.006..2; 0: dflt), 2^-24 */
static uint16_t rate16(float t, float dflt)
{
    t = t > 0.0f ? clampf(t, 0.006f, 2.0f) : dflt;
    return (uint16_t)((1.0f - fm_expf(-1.0f / (t * PK_SR))) * 16777216.0f + 0.5f);
}
static float svf_g(float hz) { return fm_tanf(FM_PI * clampf(hz, 20.0f, PK_FMAX) * (1.0f / PK_SR)); }
static uint32_t lcg(uint32_t r) { return r * 1664525u + 1013904223u; }
static float bip(uint32_t r) { return (float)(int32_t)r * (1.0f / 2147483648.0f); }   /* -1..1 */
static float core_g(const pk_voice_t *v) { return (float)((v->flags & PKF_CB) ? v->gb : v->ga) * (1.0f / Q16); }
/* the swing's share of code n (shape & PKS_SWING) 1..62: 2^((n - 63) / 9), 0.0084 .. 0.926 of the frame in ninth-octave
 * steps (0: none). Called only with a swing set (the callers test the code: no exponential for an even train) */
static PK_NOINLINE float swing_q(int n) { return fm_exp2f((float)(n - 63) * (1.0f / 9.0f)); }
/* a share's code (> 0): the nearest of swing_q's, 1..62 (cold: out of pk_params' body, only with a swing) */
static PK_NOINLINE int swing_code(float sw) { return (int)(clampf(63.0f + 9.0f * fm_log2f(sw), 1.0f, 62.0f) + 0.5f); }

/* the motor's glide over a chunk of m samples from step bi (mglide n 1..255: tau = 5 ms x 2^((n - 1) / 24)): the
 * exponential's value at the chunk's end into minc (the difference to the target kept, e^(-m / (tau SR)) of it: exact
 * at each chunk's end, whatever the chunk; no stall short of the target), and the step a sample to it (a line within
 * the chunk). At the target: no exponential. Cold: built for size, out of pk_render's body; once a chunk while the
 * motor sounds with a glide set (two exponentials while on its way, ~1 % of a voice's chunk) */
/* (A one-sample chunk can still stall a slow glide's tail: dl x m / (tau SR) under half an ulp of the target. Host
 * only: the firmware renders in SUB 32 chunks, and an onset's short chunk is one of many) */
static PK_NOINLINE float glide_d(pk_voice_t *v, float bi, int m)
{
    float dl = v->mtgt - bi, end;
    if (dl == 0.0f)
        return 0.0f;
    dl *= fm_expf(-(float)m * (1.0f / (MG_T0 * PK_SR)) * fm_exp2f((float)(1 - (int)v->mglide) * (1.0f / 24.0f)));
    end = v->mtgt - dl;
    v->minc = end;                        /* (the chunk's end, exact: pk_render keeps it) */
    return (end - bi) / (float)m;
}

float pk_period_s(const pk_train_t *t, float bpm)
{
    float s;
    if (t->div) {
        int d = t->div > PK_NDIV_X ? PK_NDIV_X : t->div;
        s = 60.0f / clampf(bpm, 1.0f, 1000.0f) * DIV_BEATS[d - 1];
    } else
        s = t->rate_hz > 1.0f / PK_PERIOD_MAX ? 1.0f / t->rate_hz : PK_PERIOD_MAX;
    return clampf(s, PK_PERIOD_MIN, PK_PERIOD_MAX);
}

void pk_transpose(pk_patch_t *p, float semi)
{
    float r = fm_exp2f(semi * (1.0f / 12.0f));
    p->semi += semi;
    p->motor_hz *= r;
    p->motor_hz0 *= r;
}

void pk_set_motor(pk_voice_t *v, float hz, float gain)
{
    v->mtgt = clampf(hz, 20.0f, 0.2f * PK_SR) * (1.0f / PK_SR);
    v->gm = q16(gain);
}

/* the patch's levels and coefficients into the voice (pk_start, pk_update): all but the train's place, its count and
 * its alternation, and the layers' states */
static PK_NOINLINE void pk_params(pk_voice_t *v, const pk_patch_t *p)
{
    float cg = clampf(p->core_gain, 0.0f, 1.0f), bg = clampf(p->b_gain, 0.0f, 2.0f);
    float gm = clampf(p->motor_gain, 0.0f, 1.0f), gr = clampf(p->res_gain, 0.0f, 1.0f);
    float gn = clampf(p->noise_gain, 0.0f, 1.0f), gt = clampf(p->thump_gain, 0.0f, 1.0f);
    float sum = cg * fm_maxf(1.0f, bg) + gm + gr + gn + gt, sc = sum > 1.0f ? 1.0f / sum : 1.0f;
    float rhz = clampf(p->res_hz, 20.0f, PK_FMAX), lp = p->core_lp;
    const pk_train_t *t = &p->train;
    v->ga = q16(cg * sc);
    v->gb = q16(cg * bg * sc);
    v->gr = q16(gr * sc);
    v->gn = q16(gn * sc);
    v->gt = q16(gt * sc);
    v->jit = q16(clampf(t->jitter, 0.0f, 0.5f));
    v->lpa = lp > 0.0f && lp < PK_FMAX ? q16(1.0f - fm_expf(-FM_TWO_PI * lp * (1.0f / PK_SR))) : 65535u;
    /* the resonator's Q: 0.5..60, and a ring of 40 ms at most (amplitude time constant Q / (pi f)) */
    v->rk = (uint16_t)(16384.0f / clampf(p->res_q, 0.5f, fm_maxf(0.5f, fm_minf(60.0f, 0.04f * FM_PI * rhz))) + 0.5f);
    v->rg = svf_g(rhz);
    v->rkick = (uint8_t)(clampf(p->res_kick, 0.0f, 15.9f) * 16.0f + 0.5f);
    v->nq = (uint16_t)(clampf(p->noise_bw, 0.05f, 2.0f) * 16384.0f + 0.5f);
    v->ng = svf_g(p->noise_hz);
    v->nk = decay16(p->noise_len);
    v->tinc = (uint16_t)(clampf(p->thump_hz, 20.0f, 2000.0f) * 32.0f + 0.5f);
    v->tdrop = (uint16_t)(clampf(p->thump_drop, 0.0f, 8.0f) * 8191.0f + 0.5f);
    v->tk = decay16(p->thump_len);
    pk_set_motor(v, p->motor_hz, gm * sc);
    v->matt = rate16(p->motor_att, 0.010f);
    v->mrel = rate16(p->motor_rel, 0.025f);
    v->semi = (int16_t)(clampf(p->semi, -24.0f, 24.0f) * 256.0f);
    v->div = t->div > PK_NDIV_X ? PK_NDIV_X : t->div;
    v->shape = (uint8_t)((p->swing > 0.0f ? swing_code(p->swing) : 0) | (p->lastb ? PKS_LASTB : 0) |
                         (p->laststrike ? PKS_LASTSTRIKE : 0));
    v->mglide = p->mglide_s > 0.0f
                    ? (uint8_t)(1.0f + clampf(24.0f * fm_log2f(p->mglide_s * (1.0f / MG_T0)), 0.0f, 254.0f) + 0.5f)
                    : 0;
    v->core_a = p->core_a;
    v->core_b = p->core_b;
    v->flags = (uint8_t)((v->flags & ~PKF_MRES) | (p->motor_res ? PKF_MRES : 0));
}

void pk_start(pk_voice_t *v, const pk_patch_t *p, float bpm, uint32_t seed)
{
    uint8_t *z = (uint8_t *)v;
    for (unsigned i = 0; i < sizeof *v; i++)
        z[i] = 0;
    v->rng = lcg(seed ^ 2654435769u);
    pk_params(v, p);
    v->per = pk_period_s(&p->train, bpm) * PK_SR;
    v->left = 0.0f;                       /* the first onset at once */
    v->minc = p->motor_hz0 > 0.0f ? clampf(p->motor_hz0, 20.0f, 0.2f * PK_SR) * (1.0f / PK_SR) : v->mtgt;
    v->count = p->train.count;
    v->flags |= PKF_TRAIN | (p->train.alt ? PKF_ALT : 0);
}

/* a swung train's next onset (ps P2r), placed from ta (the time since core a's last onset: real, pk_render counts it
 * with left) and np (the frame now, a to a), on the frame's own terms whatever happened before:
 *   b next (b):  share x np after a, at least 1 sample after it
 *   a next:      synced, the division's line from the last a: the first not passed (an update's: due within the
 *                sample to come, or later; an onset's: after this one, strictly); free, at pa after the last a (the
 *                caller's: b's place plus the rest, jittered, or the place it had, rescaled)
 * A place passed: at once, the next sample rendered (an update's: left 0, so a run of updates never pushes it on; one
 * due by under a sample keeps its carry, left in (-1, 0] as the even train's, so pk_onset's ta is the true fraction
 * and the grid does not drift; an onset's: left 1, a sample after it). left ends in (-1, 2 np] (finite: pk_render's
 * int cast in range); per = np. Cold: once an onset of a swung train, once a knob's change */
static PK_NOINLINE void pk_place(pk_voice_t *v, float np, float pa, int b, int onset)
{
    float at;
    if (b)
        at = fm_maxf(swing_q(v->shape & PKS_SWING) * np, 1.0f);
    else if (v->div)                      /* (an update's: a line under a sample ago is due now, not passed) */
        at = np * fm_maxf(fm_floorf((onset ? v->ta : v->ta - 1.0f) / np) + 1.0f, 1.0f);
    else
        at = pa;
    at -= v->ta;
    v->left = at > 0.0f ? fm_minf(at, 2.0f * np) : onset ? 1.0f : at > -1.0f ? at : 0.0f;   /* (NaN: at once) */
    v->per = np;
}

void pk_update(pk_voice_t *v, const pk_patch_t *p, float bpm)
{
    float np;
    uint8_t was = v->div, f0 = v->flags;
    int sw0 = pk_swung(v);
    if (v->flags & PKF_END)
        return;
    pk_params(v, p);
    np = pk_period_s(&p->train, bpm) * PK_SR;
    if (p->train.alt)                     /* (the needles' pair switch) */
        v->flags |= PKF_ALT;
    else
        v->flags &= (uint8_t)~(PKF_ALT | PKF_BNEXT);
    if (pk_swung(v)) {                    /* (ps P2r) a swung train: its next onset placed again */
        if (!sw0) {                       /* swung from now: ta from the even train's last gap (exact unless it was
                                           * jittered: there is no other record), the motor off (ta has its room) */
            v->ta = fm_maxf(((f0 & PKF_ALT) && !(f0 & PKF_BNEXT) ? 2.0f : 1.0f) * v->per - v->left, 0.0f);
            v->menv = 0.0f;
        }
        if (v->events)                    /* (none yet: the first, core a's, at once still). Free, a next: its place
                                           * rescaled with the frame, at most two frames after the last a (a place
                                           * further out: lines a synced train put there) */
            pk_place(v, np, fm_minf(v->ta + v->left, 2.0f * v->per) * (np / v->per), (v->flags & PKF_BNEXT) != 0, 0);
        v->per = np;
    } else {
        if (sw0 && (v->flags & PKF_BNEXT))    /* the swing off, b next: b on the even train's place, a period after a
                                               * (synced: the first line after now), then the even train */
            pk_place(v, np, np, 0, 0);
        else if (np != v->per) {
            if (was && v->div)            /* synced to synced: the grid kept (the next line of the new division) */
                v->left -= np * fm_floorf(v->left / np);
            else                          /* free: the gap in progress rescaled, its phase kept (as a tempo's change) */
                v->left *= np / v->per;
            v->per = np;
        }
        if (sw0)                          /* (the motor's phase from 0: ta had its room) */
            v->mph = 0.0f;
    }
    if (v->mrel > v->matt)                /* the level after a knob: as quick up as down (the spin-up was the hit's) */
        v->matt = v->mrel;
}

void pk_release_last(pk_voice_t *v)
{
    if (!(v->flags & PKF_TRAIN) || !v->events)
        return;
    v->count = (uint8_t)(v->events < 255 ? v->events + 1 : 255);
    if (v->left > PK_REL_LAST)
        v->left = PK_REL_LAST;
}

/* the core's part of the last sample made (its own, the fade's) */
static float pk_last(const pk_voice_t *v)
{
    float y = (v->flags & PKF_CORE) ? v->lps * core_g(v) : 0.0f;
    if (v->xf) {
        float r = fm_minf((float)(v->xf + 1) * (1.0f / PK_XFADE), 1.0f);
        y = y * (1.0f - 0.5f * r) + v->xold * r;
    }
    return y;
}

/* a swung train's onset done (the alternation turned, ta from this onset if it was core a's): the next onset placed
 * (pk_place). After core b's, free: a at b's place plus the rest of the frame, jittered (the even train's rule for
 * a gap, floored at the lesser of PK_PERIOD_MIN and the rest): a frame after the last a, whenever b came. Cold */
static PK_NOINLINE void pk_swing_next(pk_voice_t *v)
{
    float np = v->per, pa = 0.0f;
    if (!(v->flags & PKF_BNEXT) && !v->div) {
        float s = swing_q(v->shape & PKS_SWING), g = (1.0f - s) * np;
        pa = s * np + fm_maxf(g * (1.0f + (float)v->jit * (1.0f / Q16) * bip(v->rng)),
                              fm_minf(PK_PERIOD_MIN * PK_SR, g));
    }
    pk_place(v, np, pa, (v->flags & PKF_BNEXT) != 0, 1);
}

/* an onset: the next gap (free: jittered; synced: on the grid; swung: pk_swing_next), the core (cutting the one
 * sounding; lastb: core b's at the last), the layers' bursts (laststrike: the resonator's strike and the thump at the
 * last only); what sounds now of the old core and the old thump fades out (pk_fades). Returns 1: the resonator is
 * struck */
static int pk_onset(pk_voice_t *v, smp_cache_t *c)
{
    float x, g = v->per, l0 = v->left;
    int b, ci, last, st, sw;
    const smp_t *s;
    if ((v->shape & PKS_LASTB) && v->core_b < 0 && v->count && v->events + 1 >= v->count) {
        if (v->events < 255)              /* the silent last (lastb, no core b): it only ends the train; the core */
            v->events++;                  /* sounding plays on, no layer struck, nothing cut */
        v->flags &= (uint8_t)~PKF_TRAIN;
        return 0;
    }
    v->rng = lcg(v->rng);
    sw = pk_swung(v);
    if (sw) {                             /* (ps P2r) swung: in a's place, the frame begins (ta from the onset's own
                                           * time: left's carry, under a sample); the next onset placed after the
                                           * alternation's turn (pk_swing_next) */
        if (!(v->flags & PKF_BNEXT))
            v->ta = l0 > -1.0f ? -l0 : 0.0f;
    } else {
        v->left += v->div || l0 < -1.0f
                       ? g
                       : fm_maxf(g * (1.0f + (float)v->jit * (1.0f / Q16) * bip(v->rng)), PK_PERIOD_MIN * PK_SR);
        if (l0 < -1.0f && v->left < PK_PERIOD_MIN * PK_SR)
            v->left = PK_PERIOD_MIN * PK_SR;  /* a late onset (a large rescale): its gap unjittered and never under
                                               * PK_PERIOD_MIN: the gap after any onset positive (on time, left is in
                                               * (-1, 0]: Fiber's) */
    }
    if (v->events < 255)
        v->events++;
    last = v->count && v->events >= v->count;
    if (last)
        v->flags &= (uint8_t)~PKF_TRAIN;
    st = last || !(v->shape & PKS_LASTSTRIKE);
    b = ((v->flags & PKF_ALT) && (v->flags & PKF_BNEXT) && v->core_b >= 0) || (last && (v->shape & PKS_LASTB));
    if (v->flags & PKF_ALT)
        v->flags ^= PKF_BNEXT;
    if (sw)
        pk_swing_next(v);
    ci = b ? v->core_b : v->core_a;
    x = pk_last(v);
    if (v->te > 0.0f && st)               /* the thump's last sample (made before its envelope's last step), when it
                                           * restarts (not struck: it rings on, not counted twice) */
        x += fm_sin_pi(v->tph * FM_TWO_PI) * v->te / (1.0f - (float)v->tk * K20) * (float)v->gt * (1.0f / Q16);
    v->xold = x;
    v->xf = x != 0.0f ? PK_XFADE : 0;
    v->flags &= (uint8_t)~(PKF_CORE | PKF_CB);
    v->lps = 0.0f;
    s = ci >= 0 ? smp_pack(ci) : 0;
    if (s && c && s->n && (b ? v->gb : v->ga)) {
        v->cpos = 0;
        v->cfr = 0.0f;
        v->cinc = (float)s->rate * fm_exp2f((float)v->semi * (1.0f / (12.0f * 256.0f))) * (1.0f / PK_SR);
        v->flags |= PKF_CORE | (b ? PKF_CB : 0);
        v->ccore = (int8_t)ci;
    }
    if (v->gn)
        v->ne = 1.0f;
    if (v->gt && st) {                    /* the thump from phase 0 */
        v->te = 1.0f;
        v->tph = 0.0f;
        if (v->xf)
            v->flags |= PKF_TFADE;
    }
    return st;
}

static int fade(float *cb, int i, int e, float x, int f)
{
    for (; i < e && f > 0; i++, f--) {
        float r = (float)f * (1.0f / PK_XFADE);
        cb[i] = cb[i] * (1.0f - 0.5f * r) + x * r;   /* the new core at half, rising; the old value out */
    }
    return f;
}

/* the fades in a chunk whose core samples are cb[0, got): the one running, and a core that ended at got (its sample's
 * end, the cache taken, the bank gone): its last value (with what was fading) fades out from there */
static void pk_fades(pk_voice_t *v, float *cb, int got, int m)
{
    float x = v->xold;
    int f = fade(cb, 0, got, x, v->xf);
    if ((v->flags & PKF_CORE) && got < m) {
        x = got ? cb[got - 1] : pk_last(v);
        f = x != 0.0f ? PK_XFADE : 0;
        v->flags &= (uint8_t)~(PKF_CORE | PKF_CB);
        v->lps = 0.0f;
    }
    f = fade(cb, got, m, x, f);
    v->xf = (uint8_t)f;
    v->xold = f ? x : 0.0f;
}

/* the band-pass of b[0, m) in place, out = og x the band (Zavalishin's TPT state-variable filter: g = tan(pi f / SR),
 * k = 1/Q; a1 = 1 / (1 + g (g + k)), a2 = g a1, a3 = g a2); st: its two states */
static PK_NOINLINE void svf_bp(float *st, float g, float k, float *b, int m, float og)
{
    float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2, s1 = st[0], s2 = st[1];
    for (int i = 0; i < m; i++) {
        float v3 = b[i] - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;
        b[i] = v1 * og;
    }
    st[0] = fm_flush(s1);
    st[1] = fm_flush(s2);
}

int pk_render(pk_voice_t *v, smp_cache_t *c, float bpm, int held, float *out, int n)
{
    float cb[PK_CH], nb[PK_CH], mb[PK_CH], peak = 0.0f, lpa, gr, gn, gt, jit, drop, rk;
    if (v->flags & PKF_END)
        return 0;
    lpa = v->lpa == 65535u ? 1.0f : (float)v->lpa * (1.0f / Q16);
    gr = (float)v->gr * (1.0f / Q16);
    gn = (float)v->gn * (1.0f / Q16);
    gt = (float)v->gt * (1.0f / Q16);
    jit = (float)v->jit * (1.0f / Q16);
    drop = (float)v->tdrop * (1.0f / 8191.0f);
    rk = (float)v->rk * (1.0f / 16384.0f);
    if (v->div) {                         /* the tempo now: the gap in progress rescaled (its phase kept; swung, the
                                           * time since a too: the frame in beats) */
        pk_train_t t = {0.0f, v->div, 0, 0, 0.0f, 0};
        float np = pk_period_s(&t, bpm) * PK_SR;
        if (np != v->per) {
            float r = np / v->per;
            v->left *= r;
            if (pk_swung(v))
                v->ta *= r;
            v->per = np;
        }
    }
    while (n > 0) {
        int m = n < PK_CH ? n : PK_CH, i, imp = 0, got = 0, mon = 0, f0;
        if ((v->flags & PKF_TRAIN) && !v->count && !held && v->events)
            v->flags &= (uint8_t)~PKF_TRAIN;  /* released: no more onsets (a tap still has its first) */
        if ((v->flags & PKF_TRAIN) && v->left <= 0.0f) {
            imp = pk_onset(v, c);
        }
        if (v->flags & PKF_TRAIN) {           /* the chunk ends where the next onset falls */
            int u = (int)v->left;
            u += (float)u < v->left;
            if (u < m)
                m = u;
        }
        m = m < 1 ? 1 : m;                /* (never under 1: a chunk never runs backwards, whatever left is) */
        /* the core: its samples, the low-pass, its level; the fades */
        if (v->flags & PKF_CORE) {
            const smp_t *s = c ? smp_pack(v->ccore) : 0;
            float g = core_g(v), l = v->lps;
            got = s ? smp_play(c, s, &v->cpos, &v->cfr, v->cinc, 1, 0, (int32_t)s->n, cb, m) : 0;
            for (i = 0; i < got; i++) {
                l += (cb[i] - l) * lpa;
                cb[i] = l * g;
            }
            v->lps = fm_flush(l);
        }
        for (i = got; i < m; i++)
            cb[i] = 0.0f;
        f0 = (v->flags & PKF_TFADE) ? v->xf : 0;   /* (the thump's own fade-in, below) */
        if (v->xf || ((v->flags & PKF_CORE) && got < m))
            pk_fades(v, cb, got, m);
        if (!v->xf)
            v->flags &= (uint8_t)~PKF_TFADE;
        /* the noise burst: white noise, decaying, through the band */
        if (v->ne * gn > PK_QUIET) {
            float e = v->ne, k = 1.0f - (float)v->nk * K20;
            uint32_t r = v->rng;
            for (i = 0; i < m; i++) {
                r = lcg(r);
                nb[i] = bip(r) * e;
                e *= k;
            }
            v->rng = r;
            v->ne = e;
            svf_bp(v->ns, v->ng, (float)v->nq * (1.0f / 16384.0f), nb, m, gn * (float)v->nq * (1.0f / 16384.0f));
        } else {
            v->ne = v->ns[0] = v->ns[1] = 0.0f;
            for (i = 0; i < m; i++)
                nb[i] = 0.0f;
        }
        /* the motor: a sine and its second harmonic while the train runs, its pitch gliding to its target and on a
         * slow random walk, its level following its attack and release */
        {
            float tgt = (v->flags & PKF_TRAIN) ? (float)v->gm * (1.0f / Q16) : 0.0f;
            if ((v->menv > PK_QUIET || tgt > 0.0f) && !pk_swung(v)) {   /* (swung: no motor, ta in its phase's room) */
                float ph = v->mph, e = v->menv, a = (float)(tgt > e ? v->matt : v->mrel) * K24;
                float w = (float)v->mw * (1.0f / 32768.0f), wf, bi = v->minc, d;
                v->rng = lcg(v->rng);
                w += (0.03f * bip(v->rng) - 0.005f * w) * (float)m * (1.0f / PK_CH);
                w = fm_clampf(w, -1.0f, 1.0f);
                v->mw = (int16_t)(w * 32767.0f);
                wf = 1.0f + jit * w;
                d = v->mglide ? glide_d(v, bi, m) : (v->mtgt - bi) * MOTOR_GLIDE;   /* (0: a share a sample) */
                for (i = 0; i < m; i++) {
                    float p2;
                    bi += d;
                    ph += bi * wf;
                    if (ph >= 0.5f)
                        ph -= 1.0f;
                    p2 = ph + ph;
                    p2 = p2 >= 0.5f ? p2 - 1.0f : p2 < -0.5f ? p2 + 1.0f : p2;
                    e += (tgt - e) * a;
                    mb[i] = (fm_sin_pi(ph * FM_TWO_PI) + MOTOR_H2 * fm_sin_pi(p2 * FM_TWO_PI)) * (MOTOR_NORM * e);
                }
                if (!v->mglide)                   /* (a glide: glide_d set the chunk's exact end) */
                    v->minc = bi;
                v->mph = ph;
                v->menv = e;
                mon = 1;
                if (v->flags & PKF_MRES) {    /* into the resonator (and heard through the same sum) */
                    for (i = 0; i < m; i++)
                        nb[i] += mb[i];
                    mon = 0;
                }
            } else {
                v->menv = 0.0f;
                v->minc = v->mtgt;
            }
        }
        /* the sum so far; the resonator: rung by the onset, fed by what is heard of the core and the noise (and the
         * motor, routed); unity peak (k v1) */
        for (i = 0; i < m; i++)
            cb[i] += nb[i];
        if (v->gr) {
            for (i = 0; i < m; i++)
                nb[i] = 0.5f * fm_clampf(cb[i], -1.0f, 1.0f);
            if (imp)                          /* (the strike: 0.5 / k, more by the kick) */
                nb[0] += (0.5f + (float)v->rkick * (1.0f / 16.0f)) / rk;
            svf_bp(v->rs, v->rg, rk, nb, m, gr * rk);
            for (i = 0; i < m; i++)
                cb[i] += nb[i];
        }
        if (mon)
            for (i = 0; i < m; i++)
                cb[i] += mb[i];
        /* the thump: a sine from phase 0 at the onset, its pitch dropping with the square of its level; while the old
         * one fades out (an onset's fade: f0) it rises from half level, as the new core does */
        if (v->te * gt > PK_QUIET) {
            float ph = v->tph, e = v->te, k = 1.0f - (float)v->tk * K20;
            float inc = (float)v->tinc * (1.0f / (32.0f * PK_SR));
            for (i = 0; i < m; i++, f0--) {
                float s = f0 > 0 ? 1.0f - 0.5f * (float)f0 * (1.0f / PK_XFADE) : 1.0f;
                ph += inc * (1.0f + drop * e * e);
                if (ph >= 0.5f)
                    ph -= 1.0f;
                cb[i] += fm_sin_pi(ph * FM_TWO_PI) * e * gt * s;
                e *= k;
            }
            v->tph = ph;
            v->te = e;
        } else
            v->te = 0.0f;
        for (i = 0; i < m; i++) {
            out[i] += cb[i];
            peak = fm_maxf(peak, fm_fabsf(cb[i]));
        }
        if (v->flags & PKF_TRAIN) {
            v->left -= (float)m;
            if (pk_swung(v))              /* (the time since a: real, as left is consumed) */
                v->ta += (float)m;
        }
        out += m;
        n -= m;
    }
    v->lvl = (uint8_t)(fm_minf(peak, 1.0f) * 255.0f + 0.5f);
    if (!(v->flags & (PKF_TRAIN | PKF_CORE)) && !v->xf && v->ne == 0.0f && v->te == 0.0f && v->menv == 0.0f &&
        fm_fabsf(v->rs[0]) + fm_fabsf(v->rs[1]) < PK_QUIET) {
        v->flags |= PKF_END;
        v->lvl = 0;
        return 0;
    }
    return 1;
}

void pk_view(const pk_voice_t *v, pk_view_t *o)
{
    float ph = v->per > 0.0f ? 1.0f - v->left / v->per : 0.0f;
    o->phase = (v->flags & PKF_TRAIN) ? (uint8_t)(fm_clampf(ph, 0.0f, 1.0f) * 255.0f + 0.5f) : 0;
    o->events = v->events;
    o->level = v->lvl;
    o->flags = (uint8_t)(((v->flags & PKF_TRAIN) ? PKV_TRAIN : 0) | ((v->flags & PKF_CORE) ? PKV_CORE : 0) |
                         ((v->flags & PKF_CB) ? PKV_B : 0) | ((v->flags & PKF_END) ? PKV_END : 0));
}
