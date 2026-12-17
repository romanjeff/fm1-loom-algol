/* SPDX-License-Identifier: GPL-3.0-only */
/* Fixed-point Nebula engine. See nebula.h. int32/uint32 only (the device links no compiler-rt: no 64-bit helpers). */
#include "nebula.h"
#include "constellation.h"   /* con_build_snap, con_dens_thr, con_sin, the CON_COUNT counters */
#if __has_include(<string.h>)
#include <string.h>
#else
#include <stddef.h>
void *memset(void *, int, size_t);
#endif

#ifdef CON_COUNT   /* the op counters are constellation.c's con_cnt (one cost model for both engines) */
#define CNT(m, a, l, s, b) do { con_cnt[0] += (m); con_cnt[1] += (a); con_cnt[2] += (l); con_cnt[3] += (s); con_cnt[4] += (b); } while (0)
#else
#define CNT(m, a, l, s, b) do { } while (0)
#endif

#define PLANE 0xC0000000u        /* 3/4 turn: cos rises through 0 (Calc III's prev_z <= 0 < z) */

/* ---- speed ------------------------------------------------------------------------------------------------- */
uint32_t neb_rate_q16(unsigned idx)
{
    unsigned oct = 0;
    if (idx > NEB_RATE_N - 1u)
        idx = NEB_RATE_N - 1u;
    while (idx >= 13u) {          /* octave and step without a divide */
        idx -= 13u;
        oct++;
    }
    return neb_rate_m[idx] << oct;   /* at most 1.79e8 (idx 127) */
}

unsigned neb_rate_cap(unsigned idx, int n, int dens)
{
    uint32_t thr;
    if (idx > NEB_RATE_N - 1u)
        idx = NEB_RATE_N - 1u;
    if (n <= 0 || dens <= 0)
        return idx;
    /* (dA >> 8) * n * d would overflow u32 (4.4e9 at idx 127, n 64, d 100): compare against the quotient instead */
    thr = NEB_CAP_Q8 / ((uint32_t)n * (uint32_t)dens);
    while (idx > 0u && (neb_rate_q16(idx) >> 8) > thr)
        idx--;
    return idx;
}

/* ---- the log gate --------------------------------------------------------------------------------------------- */
int neb_log2_q8(uint32_t x)
{
    int e = 0, f = 0, i;
    uint32_t m = x ? x : 1u;
    if (m >= 65536u) { m >>= 16; e += 16; }
    if (m >= 0x100u) { m >>= 8; e += 8; }
    if (m >= 0x10u) { m >>= 4; e += 4; }
    if (m >= 0x4u) { m >>= 2; e += 2; }
    if (m >= 0x2u) e += 1;
    m = x ? x : 1u;                                  /* the mantissa in Q15, 1.0 .. 2.0 */
    m = e >= 15 ? m >> (e - 15) : m << (15 - e);
    for (i = 0; i < 8; i++) {                        /* a fraction bit a squaring (m < 2^16: m * m < 2^32) */
        m = (m * m) >> 15;
        f <<= 1;
        if (m >= 65536u) {
            m >>= 1;
            f |= 1;
        }
    }
    return e * 256 + f;
}

/* t = clamp((idx * 256 / 13 + log2_q8(k) - 16 * 256) / 2499, 0, 1), gate = round(384 - 380 t): Calc III's log curve of the
 * particle's rate, 0.0003 .. 0.2604 rad/tick (2499 = 256 log2(0.2604 / 0.0003)), onto 4 beats .. 4 ticks (decision 3) */
uint16_t neb_gate(unsigned idx_eff, uint32_t k)
{
    int32_t num;
    if (idx_eff > NEB_RATE_N - 1u)
        idx_eff = NEB_RATE_N - 1u;
    if (k == 0u)
        return NEB_GATE_MAX;
    num = (int32_t)((idx_eff * 256u + 6u) / 13u) + neb_log2_q8(k) - 16 * 256;
    if (num <= 0)
        return NEB_GATE_MAX;
    if (num >= 2499)
        return NEB_GATE_MIN;
    return (uint16_t)(NEB_GATE_MAX - (uint32_t)((num * (NEB_GATE_MAX - NEB_GATE_MIN) + 1249) / 2499));
}

/* ---- the particles ---------------------------------------------------------------------------------------- */
static uint32_t k_of(int32_t sig, const neb_row_t *r)
{
    int32_t k = (int32_t)NEB_K + ((sig * (int32_t)r->g) >> 13);   /* |sig * g| <= 32768 * 32767 */
    return k > 0 ? (uint32_t)k : 0u;
}

uint32_t neb_k(const neb_cfg_t *c, int row)
{
    return k_of((int32_t)c->sig, &neb_cat[row & (NEB_MAX - 1)]);
}

static uint32_t xorshift32(uint32_t x)
{
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x ? x : 1u;
}

void neb_reset(neb_state_t *s)
{
    memset(s, 0, sizeof *s);
    memset(s->age, 0xFF, sizeof s->age);   /* 15: old (never fired) */
}

int neb_tick(neb_state_t *s, const neb_cfg_t *c, uint32_t tick, uint32_t *rng, neb_event_t out[NEB_POLY], uint32_t crossed[2])
{
    uint32_t f = (uint32_t)s->af + (c->dA & 0xFFFFu);
    uint32_t step = (c->dA >> 16) + (f >> 16), A;
    int n = c->n, nev = 0, i, row = c->ofs;
    const int32_t sig = (int32_t)c->sig;

    s->af = (uint16_t)f;
    A = s->A += step;
    crossed[0] = crossed[1] = 0;
    CNT(0, 6, 4, 4, 0);

    if ((tick & 3u) == 0u) {                       /* the ages count 4-tick units, saturating at 15 */
        unsigned j;
        for (j = 0; j < NEB_MAX / 2u; j++) {
            unsigned b = s->age[j];
            if (b != 0xFFu) {
                if ((b & 0x0Fu) != 0x0Fu) b += 0x01u;
                if ((b & 0xF0u) != 0xF0u) b += 0x10u;
                s->age[j] = (uint8_t)b;
                CNT(0, 6, 0, 1, 2);
            }
            CNT(0, 1, 1, 0, 1);
        }
    }

    if (n > NEB_MAX)
        n = NEB_MAX;
    for (i = 0; i < n; i++, row = (row + 1) & (NEB_MAX - 1)) {
        const neb_row_t *r = &neb_cat[row];
        uint32_t k = k_of(sig, r);
        /* phase = phi + k * A (mod 2^32); it crossed the plane iff it is now less than this tick's advance past it */
        uint32_t ph = ((uint32_t)r->phi << 16) + k * A;
        CNT(2, 7, 2, 0, 2);
        if (ph - PLANE >= k * step)
            continue;
        if (!neb_hash_pass((unsigned)i, tick, c->dens_thr)) {   /* Calc III's density gate: the crossing is lost */
            CNT(2, 4, 0, 0, 1);
            continue;
        }
        crossed[i >> 5] |= 1u << (i & 31);
        s->age[i >> 1] = (uint8_t)(s->age[i >> 1] & ((i & 1) ? 0x0Fu : 0xF0u));
        CNT(2, 10, 2, 2, 2);
        if (nev >= c->poly)
            continue;
        {
            int32_t zn, raw, pc, tw, vel;
#if NEB_PITCH_EXACT
            /* y / r at the crossing tick: sin(phi + rot) * sin(theta + rot), theta + rot = theta - phi + phase */
            uint32_t th = ((uint32_t)r->theta << 24) - ((uint32_t)r->phi << 16) + ph;
            zn = (con_sin(ph) * con_sin(th)) >> 16;               /* Q15 * Q15 >> 16: Q14 */
            if (zn > 16384) zn = 16384;
            if (zn < -16384) zn = -16384;
            CNT(1, 6, 0, 0, 2);
#else
            zn = r->zn;                                           /* cos(theta - phi): fixed per particle */
#endif
            raw = (int32_t)c->base + (((zn + 16384) * (int32_t)c->span + 16384) >> 15);
            if (raw < 0) raw = 0;                                 /* (octave -1: the low notes pile at 0, as Stars and Calc III) */
            if (raw > 127) raw = 127;
            pc = raw - 12 * ((raw * 43) >> 9);                    /* raw % 12 for 0..127, a multiply */
            raw += c->snap[pc];
            if (raw < 0) raw = 0;
            if (raw > 127) raw = 127;
            /* velocity round(v0 / 2 * (1 + tw)), tw uniform in +-NEB_TWINKLE_PCT % */
            *rng = xorshift32(*rng);
            tw = (((int32_t)(*rng >> 16) - 32768) * (int32_t)(NEB_TWINKLE_PCT * 65536 / 100)) >> 15;   /* Q16 */
            vel = ((int32_t)r->v0 * (65536 + tw) + 65536) >> 17;
            if (vel < 1) vel = 1;
            if (vel > 127) vel = 127;
            out[nev].i = (uint8_t)i;
            out[nev].pitch = (uint8_t)raw;
            out[nev].vel = (uint8_t)vel;
            out[nev].pad = 0;
            nev++;
            CNT(6, 30, 6, 5, 6);
        }
    }
    return nev;
}

/* ---- configuration (setup path) ------------------------------------------------------------------------- */
static unsigned clampu(unsigned v, unsigned lo, unsigned hi) { return v < lo ? lo : v > hi ? hi : v; }

int neb_base(int oct)
{
    return 12 * (oct < -1 ? -1 : oct > 9 ? 9 : oct);
}

static int clamp_note(int v) { return v < 0 ? 0 : v > 127 ? 127 : v; }

int neb_drone_notes(int oct, int chord, int degree, int inv, int key_root, const int8_t snap[12], uint8_t out[4])
{
    int el[4], n, i, root;
    n = neb_chord_n[chord];
    for (i = 0; i < 4; i++)
        el[i] = neb_chords[chord][i];
    for (inv = inv > n - 1 ? n - 1 : inv; inv > 0; inv--) {   /* element 0 up an octave, re-sorted: it moves past the smaller */
        int v = el[0] + 12;
        for (i = 1; i < n && el[i] < v; i++)
            el[i - 1] = el[i];
        el[i - 1] = v;
    }
    root = neb_base(oct) + key_root + degree;
    for (i = 0; i < n; i++) {
        int v = clamp_note(root + el[i]);
        v += snap[v - 12 * ((v * 43) >> 9)];                     /* (v % 12 for 0..127, a multiply: as neb_tick) */
        out[i] = (uint8_t)clamp_note(v);
    }
    return n;
}

void neb_cfg_build(neb_cfg_t *c, const neb_params_t *p)
{
    unsigned n = clampu(p->n, 1u, NEB_MAX), dens = clampu(p->dens, 0u, 100u), sp = clampu(p->sigma_pct, 0u, 50u);
    unsigned vcap = p->vcap < 6u ? p->vcap : 6u;
    int base = neb_base(p->oct), poly = (int)vcap - (int)p->drone_n;

    memset(c, 0, sizeof *c);
    c->n = (uint8_t)n;
    c->idx_eff = (uint8_t)neb_rate_cap(p->rate, (int)n, (int)dens);
    c->dA = neb_rate_q16(c->idx_eff);
    c->dens_thr = con_dens_thr((int)dens);
    c->sig = (uint16_t)((sp * 65536u + 50u) / 100u);              /* 50 % = 32768 = 0.5 */
    c->base = (int8_t)base;                                        /* -12 .. 108: the tick clamps the note to 0..127 */
    c->span = (uint8_t)(12u * clampu(p->octs, 1u, 8u) - 1u);
    c->ofs = (uint8_t)((8u * p->trk) & (NEB_MAX - 1u));
    c->poly = (uint8_t)(poly < 1 ? 1 : poly > NEB_POLY ? NEB_POLY : poly);
    con_build_snap(p->scale_mask, (int)clampu(p->root, 0u, 11u), c->snap);
}

/* ---- the speed's text ------------------------------------------------------------------------------------- */
static char *ui_digits(char *o, uint32_t v, int w)         /* v as w decimal digits, zero padded */
{
    int i;
    for (i = w - 1; i >= 0; i--) {
        o[i] = (char)('0' + v % 10u);
        v /= 10u;
    }
    return o + w;
}

/* the base rate 0.0003 * 2^(idx / 13) rad/tick as rad/beat (x 96), as con_spin_text: "0.0288 r/b" .. "25.13 r/b". The
 * text is the requested index's; the cap (neb_rate_cap) is the caller's to show. */
void neb_speed_text(unsigned idx, char out[12])
{
    /* round(288 * 2^(k / 13)): 0.0288 rad/beat in 0.1 mrad per beat for k = 0..12; whole octaves are shifts */
    static const uint16_t T[13] = {288, 304, 320, 338, 356, 376, 397, 418, 441, 465, 491, 518, 546};
    unsigned oct = 0;
    uint32_t v;
    char *o = out;
    if (idx > NEB_RATE_N - 1u)
        idx = NEB_RATE_N - 1u;
    while (idx >= 13u) {
        idx -= 13u;
        oct++;
    }
    v = (uint32_t)T[idx] << oct;
    if (v < 10000u) {                                      /* under 1 rad/beat: 0.dddd */
        *o++ = '0';
        *o++ = '.';
        o = ui_digits(o, v, 4);
    } else {
        uint32_t ip = v / 10000u, fr = v % 10000u;
        if (ip >= 10u)
            *o++ = (char)('0' + ip / 10u);
        *o++ = (char)('0' + ip % 10u);
        *o++ = '.';
        o = ip >= 10u ? ui_digits(o, fr / 100u, 2) : ui_digits(o, fr / 10u, 3);
    }
    *o++ = ' ';
    *o++ = 'r';
    *o++ = '/';
    *o++ = 'b';
    *o = 0;
}

/* ---- the picture (Task 12, the owner's B1; main loop, cold: tools/size_fns.py) --------------------------------- */
int32_t neb_proj(unsigned rn, uint32_t ph, uint32_t az, int cx, int cy, int s, int16_t xy[2])
{
    int32_t sp = con_sin(ph), sa = con_sin(az), ca = con_sin(az + 0x40000000u);   /* (Q15: |sp * ca| <= 2^30) */
    int32_t m = (int32_t)rn * 257;                                            /* rn / 255 in Q16 (|32768 * m| < 2^31) */
    int32_t x = (((sp * ca) >> 15) * m) >> 16, y = (((sp * sa) >> 15) * m) >> 16;
    int32_t z = (con_sin(ph + 0x40000000u) * m) >> 16;
    xy[0] = (int16_t)(cx + ((x * s * 5 + 65536) >> 17));                      /* 1.25 s x, rounded */
    xy[1] = (int16_t)(cy + (((108 * y - 243 * z) * s + 4194304) >> 23));      /* -0.95 s z + 0.42 s y in 256ths, one rounding
                                                                               * (|108 y - 243 z| * s < 2^31 for s < 186) */
    return z;
}

int neb_view(const neb_cfg_t *c, const uint8_t snap[NEB_SNAP_B], int cx, int cy, int s, neb_px_t out[NEB_MAX])
{
    uint32_t A = (uint32_t)snap[0] | (uint32_t)snap[1] << 8 | (uint32_t)snap[2] << 16 | (uint32_t)snap[3] << 24;
    int n = c->n < NEB_MAX ? c->n : NEB_MAX, i;
    for (i = 0; i < n; i++) {
        const neb_row_t *r = &neb_cat[(c->ofs + i) & (NEB_MAX - 1)];
        uint32_t rot = k_of((int32_t)c->sig, r) * A;
        unsigned age = neb_age(snap + 4, (unsigned)i), sh = r->v0 * 179u / 254u + 38u;   /* 256 (0.7 w + 0.15) */
        int16_t xy[2];
        int up = neb_proj(r->r, ((uint32_t)r->phi << 16) + rot, ((uint32_t)r->theta << 24) + rot, cx, cy, s, xy) > 0;
        out[i].x = xy[0];
        out[i].y = xy[1];
        out[i].up = (uint8_t)up;
        out[i].shade = (uint8_t)(up ? sh : sh / 2u);
        out[i].flash = (uint8_t)(age < 8u && !(snap[4 + NEB_MAX / 2 + (i >> 3)] >> (i & 7) & 1u) ? 255u - age * 32u : 0u);
        out[i].pad = 0;
    }
    return n;
}

int neb_halo(int rmax, const uint8_t snap[NEB_SNAP_B], unsigned pulse, uint32_t n)
{
    unsigned lv = snap[NEB_SNAP_B - 2];
    int r;
    if (!lv || !snap[NEB_SNAP_B - 1])
        return 0;
    r = rmax * (int)(lv < 100u ? lv : 100u) / 100;
    if (pulse - 1u < 5u) {                                    /* 1..5 */
        uint32_t p = 24u << (5u - pulse);
        r -= (int)((uint32_t)r * (n % p) / (3u * p));
    }
    return r;
}
