/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 pattern store: the plain-data helpers of pattern.h (main loop side; the sequencer only reads). */
#include "pattern.h"
#include "con_tables.h"               /* CON_NUM_CATALOGS, CON_MAX_STARS: the Stars record's ranges */
#include <stddef.h>
#if __has_include(<string.h>)
#include <string.h>
#else
/* the firmware toolchain is freestanding: no string.h; the BSP links these two */
#include <stddef.h>
void *memcpy(void *, const void *, size_t);
void *memset(void *, int, size_t);
#endif

/* the value a component starts with (the notebook p. 139, 0-based): pulse 4, hold 4, multiply 2, velocity 64,
 * ramps 4 iterations, random 4, portamento 40 %, bend down-up, tonality 4 (fifth up), jump to 13, skips: a
 * cycle of 2 (mode 0: the step plays on the cycle's last pass) */
const uint8_t SC_DEFAULT[NSC] = {0, 3, 3, 1, 4, 3, 3, 3, 3, 0, 3, 3, SK_VAL(1, 0), SK_VAL(1, 0), SK_VAL(1, 0), 3};
const char *const GR_NAME[NGROOVE] = {"swing", "lilt", "weave", "stretch", "drunk", "jitter", "accent", "lazy",
                                      "push pull", "sway", "swell"};

static void zero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--)
        *b++ = 0;
}

void pattern_init(tpat_t *p)
{
    zero(p, sizeof *p);
    p->len = 16;
    p->scale = TS_1;
    p->groove = 0;                    /* no groove amount */
    p->quant = 100;
    p->nlen = 50;                     /* half a step */
    p->shape = 0;
}

void patterns_init(patterns_t *P)
{
    int t, k;
    zero(P, sizeof *P);
    for (t = 0; t < NSEQT; t++)
        for (k = 0; k < NPATT; k++) {
            pattern_init(&P->pat[t][k]);
            if (t == AUX_BRAIN)       /* a brain step is a beat: a chord progression at four to the bar */
                P->pat[t][k].scale = TS_4;
        }
    for (k = 0; k < NPATT; k++)
        P->weave[k].len = 16;
    for (k = 0; k < NLANE; k++)
        P->lane[k].used = 0;
    P->scene[0].used = 1;             /* scene 1: pattern 1 on every track (pat[] is already 0) */
    P->song.len = 0;
    P->song.loop = 1;
    for (k = 0; k < NSONG; k++)       /* (rep 1, as a load reads an unused slot: a fresh project saved and loaded is byte-identical) */
        P->song.slot[k].rep = 1;
}

/* ----------------------------------------------------------------- lanes --- */
int lane_find(const lane_t *L, int trk, int pat, int param)
{
    int k;
    for (k = 0; k < NLANE; k++)
        if (L[k].used && L[k].trk == trk && L[k].pat == pat && L[k].param == param)
            return k;
    return -1;
}

volatile uint16_t lane_epoch;

int lane_alloc(lane_t *L, int trk, int pat, int param)
{
    int k, i;
    k = lane_find(L, trk, pat, param);
    if (k >= 0)
        return k;
    for (k = 0; k < NLANE; k++)
        if (!L[k].used)
            break;
    if (k == NLANE)
        return -1;
    L[k].trk = (uint8_t)trk;
    L[k].pat = (uint8_t)pat;
    L[k].param = (uint16_t)param;
    for (i = 0; i < NSTEP; i++)
        L[k].val[i] = LOCK_NONE;
    L[k].gen++;                       /* the interrupt sees a new generation: a fresh runtime */
    __asm__ volatile("" ::: "memory");
    L[k].used = 1;
    lane_epoch++;
    return k;
}

void lane_clear(lane_t *L, int k)
{
    if (k >= 0 && k < NLANE) {
        L[k].used = 0;
        lane_epoch++;
    }
}

int lane_count(const lane_t *L)
{
    int k, n = 0;
    for (k = 0; k < NLANE; k++)
        n += L[k].used != 0;
    return n;
}

int step_has_lock(const lane_t *L, int trk, int pat, int step)
{
    int k;
    if (step < 0 || step >= NSTEP)
        return 0;
    for (k = 0; k < NLANE; k++)
        if (L[k].used && L[k].trk == trk && L[k].pat == pat && !lane_is_note(L[k].param) && L[k].val[step] != LOCK_NONE)
            return 1;
    return 0;
}

int step_tune(const lane_t *L, int trk, int pat, int step)
{
    int k;
    if (step < 0 || step >= NSTEP)
        return 0;
    for (k = 0; k < NLANE; k++)
        if (L[k].used && L[k].param == LANE_TUNE && L[k].trk == trk && L[k].pat == pat)
            return L[k].val[step] == LOCK_NONE ? 0 : (int)L[k].val[step] - TUNE_0;
    return 0;
}

int step_vel(const lane_t *L, int trk, int pat, int step, int sound)
{
    int k;
    if (step < 0 || step >= NSTEP)
        return 0;
    for (k = 0; k < NLANE; k++)
        if (L[k].used && L[k].param == LANE_VEL0 + (unsigned)sound && L[k].trk == trk && L[k].pat == pat)
            return L[k].val[step] == LOCK_NONE ? 0 : L[k].val[step];
    return 0;
}

const hit_t *step_hit(const patterns_t *P, int trk, int pat, int step, int sound)
{
    int k;
    if (step < 0 || step >= NSTEP || sound < 0 || sound >= NDRUM)
        return 0;
    for (k = 0; k < NLANE; k++) {
        const lane_t *l = &P->lane[k];
        if (l->used && l->param == LANE_HIT0 + (unsigned)sound && l->trk == trk && l->pat == pat)
            return l->val[step] < NHIT && !hit_plain(&P->hit[l->val[step]]) ? &P->hit[l->val[step]] : 0;
    }
    return 0;
}

/* a random pattern's pitch-class pool: val[0] the low eight bits, val[1] the top four (one lane for the
 * pattern, not a per-step lane) */
uint16_t lane_pool_get(const lane_t *L, int trk, int pat)
{
    int k = lane_find(L, trk, pat, LANE_POOL);
    return k < 0 ? 0u : (uint16_t)(L[k].val[0] | (uint16_t)(L[k].val[1] & 0x0Fu) << 8);
}

int lane_pool_set(lane_t *L, int trk, int pat, uint16_t mask)
{
    int k = lane_find(L, trk, pat, LANE_POOL);
    mask &= 0x0FFFu;
    if (!mask) {                      /* an empty pool: no lane at all */
        if (k >= 0)
            lane_clear(L, k);
        return 0;
    }
    if (k < 0 && (k = lane_alloc(L, trk, pat, LANE_POOL)) < 0)
        return -1;
    L[k].val[0] = (uint8_t)mask;
    L[k].val[1] = (uint8_t)(mask >> 8);
    return 0;
}

/* a track leaves the random player: its pools (one lane per pattern) go, so no lane stays taken that nothing shows */
void lane_pool_free(lane_t *L, int trk)
{
    int k;
    for (k = 0; k < NLANE; k++)
        if (L[k].used && L[k].trk == trk && lane_is_pool(L[k].param))
            lane_clear(L, k);
}

void step_clear_locks(lane_t *L, int trk, int pat, int step)
{
    int k;
    if (step < 0 || step >= NSTEP)
        return;
    for (k = 0; k < NLANE; k++)
        if (L[k].used && L[k].trk == trk && L[k].pat == pat && !lane_is_note(L[k].param))
            L[k].val[step] = LOCK_NONE;
}

void pattern_clear_locks(lane_t *L, int trk, int pat)
{
    int k;
    for (k = 0; k < NLANE; k++)
        if (L[k].used && L[k].trk == trk && L[k].pat == pat && !lane_is_note(L[k].param))
            L[k].used = 0;
}

/* COND_AB + k -> A:B in the order 1:2 2:2 1:3 2:3 3:3 1:4 ... 8:8 (X0X's) */
void cond_ab(int k, int *a, int *b)
{
    int n = 2;
    if (k < 0)
        k = 0;
    if (k >= COND_NAB)
        k = COND_NAB - 1;
    while (k >= n) {
        k -= n;
        n++;
    }
    *a = k + 1;
    *b = n;
}

/* ----------------------------------------------------------------- steps --- */
void step_set_notes(step_t *st, const uint8_t *notes, int n, int vel)
{
    int i;
    for (i = 0; i < SN; i++)
        st->note[i] = i < n ? notes[i] : 0;
    st->vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
}

void step_toggle_note(step_t *st, int note)
{
    int i;
    if (note <= 0 || note > 127)
        return;
    for (i = 0; i < SN; i++)
        if (st->note[i] == note) {    /* there: remove it, close the gap */
            for (; i < SN - 1; i++)
                st->note[i] = st->note[i + 1];
            st->note[SN - 1] = 0;
            return;
        }
    for (i = 0; i < SN; i++)
        if (!st->note[i]) {
            st->note[i] = (uint8_t)note;
            if (!st->vel)
                st->vel = 100;
            return;
        }
}

int step_empty(const step_t *st)
{
    int i;
    for (i = 0; i < SN; i++)
        if (st->note[i])
            return 0;
    return 1;
}

/* the kit's steps (seq.h): the interrupt reads note[0] and note[1] apart, so a change between them plays at
 * most one step half old */
void kit_set(step_t *st, uint32_t mask)
{
    mask &= KIT_ALL;
    st->note[2] = st->note[3] = 0;
    st->note[1] = (uint8_t)(mask >> 8);
    st->note[0] = (uint8_t)(mask & 255u);
}
void kit_toggle(step_t *st, int sound)
{
    if (sound < 1 || sound > NDRUM)
        return;
    kit_set(st, kit_mask(st) ^ 1u << (sound - 1));
    if (!st->vel)
        st->vel = 100;
}
int kit_add(step_t *st, int sound)
{
    if (sound < 1 || sound > NDRUM || kit_has(st, sound))
        return 0;
    kit_set(st, kit_mask(st) | 1u << (sound - 1));
    return 1;
}
int kit_first(const step_t *st)
{
    uint32_t m = kit_mask(st);
    return m ? __builtin_ctz(m) + 1 : 0;
}

/* ---- generators: the per-track record (design spec section 7), LSB first. Euclid and Stars share the 152 bits and
 * bits 0-1 say which. A kit reuses Stars bits that have no meaning for it (pattern.h gen_kit_*): those fields are
 * kept raw through unpack and pack and clamped only where they are used. ---- */
#define GE_LOGIC 2u
#define GE_REPL 5u
#define GE_G0 6u                      /* four generators of 35 bits: en 1, steps-1 6, pulses 7, rot+64 7, note 7, vel 7 */
#define GE_GW 35u
#define GE_QUIRK 146u
#define GS_CAT 2u
#define GS_SPIN 7u
#define GS_TILT 15u
#define GS_DENS 22u
#define GS_SPREAD 29u
#define GS_VEL 32u
#define GS_ENT 39u
#define GS_GATE 46u
#define GS_POLY 54u
#define GS_OCT 57u
#define GS_PROB 61u
#define GS_OWN 68u
#define GS_SCALE 69u
#define GS_ROOT 73u
#define GS_POLY_HI 77u                /* bit 3 of poly - 1 (16 stars): an older record holds 0 here, so its poly 1..8 reads the same */

static uint32_t gbits(const uint8_t *b, unsigned pos, unsigned n)
{
    uint32_t v = 0;
    unsigned i;
    for (i = 0; i < n; i++, pos++)
        v |= (uint32_t)((b[pos >> 3] >> (pos & 7u)) & 1u) << i;
    return v;
}
static void pbits(uint8_t *b, unsigned pos, unsigned n, uint32_t v)
{
    unsigned i;
    for (i = 0; i < n; i++, pos++) {
        uint8_t m = (uint8_t)(1u << (pos & 7u));
        if ((v >> i) & 1u)
            b[pos >> 3] |= m;
        else
            b[pos >> 3] &= (uint8_t)~m;
    }
}
static int gclamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---- EXTENDED records (tag GX_TAG): TURING and GRIDS (addendum 9.2, 9.4; LIFE's 9.3: cut 2026-11-04), NEBULA (the Nebula round, Task 6: stored
 * sub-kind 3, pattern.h gen_x_sub). One table of fields each; the generic
 * routines below serve pack, unpack and the editor. A table row: position, width, bias (decoded = stored + bias), the policy
 * for a value outside lo..hi, where the field is in its struct, its size, lo, hi, default. Spare bits are written 0. ---- */
#define FD(T, f, pos, w, bias, pol, lo, hi, def) \
    {(uint8_t)(pos), (uint8_t)(w), (uint8_t)(bias), (uint8_t)(pol), (uint8_t)offsetof(T, f), (uint8_t)sizeof(((T *)0)->f), \
     (uint16_t)(lo), (uint16_t)(hi), (uint16_t)(def)}

static const gen_fd_t FD_TU[GFT_N] = {
    FD(gen_tu_t, len, 5, 5, 4, GFD_CLAMP, 4, 32, 16),           /* stored above 28 reads 32 */
    FD(gen_tu_t, write, 10, 7, 0, GFD_CLAMP, 0, 100, 5),
    FD(gen_tu_t, pb, 17, 3, 1, GFD_CLAMP, 1, 8, 5),
    FD(gen_tu_t, vb, 20, 2, 1, GFD_CLAMP, 1, 4, 3),
    FD(gen_tu_t, gb, 22, 1, 1, GFD_CLAMP, 1, 2, 1),
    FD(gen_tu_t, thr, 23, 2, 0, GFD_CLAMP, 0, 3, 0),             /* then at most 2^gb - 1 (fd_relate) */
    FD(gen_tu_t, range, 25, 6, 1, GFD_CLAMP, 1, 48, 24),
    FD(gen_tu_t, vmin, 31, 7, 0, GFD_CLAMP, 1, 127, 50),
    FD(gen_tu_t, vmax, 38, 7, 0, GFD_CLAMP, 1, 127, 110),        /* then at least vmin (fd_relate) */
    FD(gen_tu_t, spf, 45, 5, 1, GFD_CLAMP, 1, 32, 1),
    FD(gen_tu_t, div_idx, 50, 4, 0, GFD_RESET, 0, 11, 0),        /* 12..15 read 0 */
    FD(gen_tu_t, nlen, 54, 7, 0, GFD_CLAMP, 1, 100, 50),         /* 1..100: never 0, so a payload of zeros is never written */
    FD(gen_tu_t, seed, 61, 16, 0, GFD_RAW, 0, 0, 0),
    FD(gen_tu_t, init, 77, 32, 0, GFD_RAW, 0, 0, 0),
    FD(gen_tu_t, pool[0], 109, 7, 0, GFD_RAW, 0, 0, 0),
    FD(gen_tu_t, pool[1], 116, 7, 0, GFD_RAW, 0, 0, 0),
    FD(gen_tu_t, pool[2], 123, 7, 0, GFD_RAW, 0, 0, 0),
    FD(gen_tu_t, pool[3], 130, 7, 0, GFD_RAW, 0, 0, 0),
    FD(gen_tu_t, kmask, 137, 11, 0, GFD_RAW, 0, 0, 0),
};
/* NEBULA: bits 5..58, the rest spare. Every knob's field may store 0 (count and octaves are biased), so every knob at its
 * lowest (count 1, speed 0, spread 0, density 0, 1 octave, octave -1, drone off, ...) would be a payload of zeros, which
 * reads as the defaults. The constant marker bit 58 (`set`, always 1, no knob) is the field that excludes 0, as each other
 * kind has one: every written record has a non-zero payload, and a zero payload still means never written */
static const gen_fd_t FD_NE[GFNB_N] = {
    FD(gen_ne_t, count, 5, 6, 1, GFD_CLAMP, 1, 64, 16),
    FD(gen_ne_t, rate, 11, 7, 0, GFD_CLAMP, 0, 127, 35),          /* nebula.h NEB_RATE_DEF */
    FD(gen_ne_t, spread, 18, 6, 0, GFD_CLAMP, 0, 50, 50),         /* sigma %: stored 51..63 read 50 */
    FD(gen_ne_t, dens, 24, 7, 0, GFD_CLAMP, 0, 100, 75),
    FD(gen_ne_t, octs, 31, 3, 1, GFD_CLAMP, 1, 8, 1),
    FD(gen_ne_t, oct, 34, 4, 0, GFD_CLAMP, 0, 10, 5),             /* shown -1..9: octave 4 */
    FD(gen_ne_t, drone, 38, 7, 0, GFD_CLAMP, 0, 100, 70),         /* 0 = off */
    FD(gen_ne_t, chord, 45, 4, 0, GFD_CLAMP, 0, 14, 0),           /* NEB_NCHORD - 1: 15 reads 14 */
    FD(gen_ne_t, degree, 49, 4, 0, GFD_CLAMP, 0, 11, 0),
    FD(gen_ne_t, inv, 53, 2, 0, GFD_CLAMP, 0, 3, 0),              /* used up to the chord's voices - 1 (gen_edit shows it so) */
    FD(gen_ne_t, pulse, 55, 3, 0, GFD_RESET, 0, 5, 0),            /* 6, 7 read off */
    FD(gen_ne_t, set, 58, 1, 0, GFD_CLAMP, 1, 1, 1),              /* the marker: 1 on every write (a stored 0 reads 1) */
};
static const gen_fd_t FD_GR[GFG_N] = {
    FD(gen_gr_t, x, 5, 8, 0, GFD_RAW, 0, 0, 128),
    FD(gen_gr_t, y, 13, 8, 0, GFD_RAW, 0, 0, 128),
    FD(gen_gr_t, chaos, 21, 8, 0, GFD_RAW, 0, 0, 0),
    FD(gen_gr_t, dens[0], 29, 8, 0, GFD_RAW, 0, 0, 128),
    FD(gen_gr_t, dens[1], 37, 8, 0, GFD_RAW, 0, 0, 128),
    FD(gen_gr_t, dens[2], 45, 8, 0, GFD_RAW, 0, 0, 128),
    FD(gen_gr_t, snd[0], 53, 4, 0, GFD_CLAMP, 0, 11, 0),         /* 12..15 read 11 */
    FD(gen_gr_t, snd[1], 57, 4, 0, GFD_CLAMP, 0, 11, 0),
    FD(gen_gr_t, snd[2], 61, 4, 0, GFD_CLAMP, 0, 11, 0),
    FD(gen_gr_t, vel_n, 65, 7, 0, GFD_CLAMP, 1, 127, 80),        /* 1..127: never 0 */
    FD(gen_gr_t, vel_a, 72, 7, 0, GFD_CLAMP, 1, 127, 127),
    FD(gen_gr_t, gate, 79, 7, 0, GFD_CLAMP, 4, 99, 50),
};

/* GROOVE (song machine Task 10, sub-kind 6): bits 5..38, the rest spare. The speed (1..3) is the field that excludes 0: a
 * written record's payload is never zero */
static const gen_fd_t FD_GV[GFGV_N] = {
    FD(gen_gv_t, fam, 5, 3, 0, GFD_CLAMP, 0, 4, 0),             /* 0 auto, 1..4: 5..7 read 4 */
    FD(gen_gv_t, fill, 8, 2, 0, GFD_RESET, 0, 2, 1),            /* 4, 8, 16 bars (gen_gv_fill): 3 reads 8 */
    FD(gen_gv_t, crash, 10, 1, 0, GFD_CLAMP, 0, 1, 1),
    FD(gen_gv_t, style, 11, 3, 0, GFD_RESET, 0, NSTYLE - 1, 0),  /* ST_*: 6, 7 read hip hop */
    FD(gen_gv_t, speed, 14, 2, 0, GFD_CLAMP, 1, 3, 2),           /* 1/2x, 1x, 2x (mach.h's indices): 0 reads 1/2x */
    FD(gen_gv_t, ent, 16, 7, 0, GFD_CLAMP, 0, 100, MACH_ENTROPY_DEF),
    FD(gen_gv_t, seed, 23, 16, 0, GFD_RAW, 0, 0, 0),
};

/* BASS (song machine Task 11, sub-kind 4): bits 5..59, the rest spare. The speed (1..3) is the field that excludes 0, as the
 * Groove's. Defaults (review I1, C1): the template as written (song.h SG_*_DEF: notes 50, anchor 50, leap 2, octaves 0), a
 * 4-bar progression, OCTAVE 0: the sounding roots E1..D#2 */
static const gen_fd_t FD_BS[GFBS_N] = {
    FD(gen_bs_t, dens, 5, 7, 0, GFD_CLAMP, 0, 100, 50),
    FD(gen_bs_t, anch, 12, 7, 0, GFD_CLAMP, 0, 100, 50),
    FD(gen_bs_t, intv, 19, 3, 1, GFD_CLAMP, 1, 7, 2),           /* stored 0..6; 2: song.h SG_LEAP_DEF */
    FD(gen_bs_t, octs, 22, 2, 0, GFD_CLAMP, 0, 2, 0),           /* 3 reads 2; 0: song.h SG_OCTS_DEF */
    FD(gen_bs_t, len, 24, 2, 0, GFD_RESET, 0, 2, 2),            /* 1, 2, 4 bars (gen_bs_len): 3 reads 4 */
    FD(gen_bs_t, oct, 26, 3, 0, GFD_CLAMP, 0, 3, 0),            /* the register: roots from E(1 + oct); 4..7 read 3 */
    FD(gen_bs_t, style, 29, 3, 0, GFD_RESET, 0, NSTYLE - 1, 0),  /* ST_*: 6, 7 read hip hop */
    FD(gen_bs_t, fam, 32, 3, 0, GFD_CLAMP, 0, 4, 0),            /* 0 auto, 1..4: 5..7 read 4 */
    FD(gen_bs_t, speed, 35, 2, 0, GFD_CLAMP, 1, 3, 2),           /* 1/2x, 1x, 2x: 0 reads 1/2x */
    FD(gen_bs_t, ent, 37, 7, 0, GFD_CLAMP, 0, 100, MACH_ENTROPY_DEF),
    FD(gen_bs_t, seed, 44, 16, 0, GFD_RAW, 0, 0, 0),
};

/* CHORDS (song machine Task 12, sub-kind 5): bits 5..119, the rest spare. The speed (1..3) and the velocity (1..127) exclude 0.
 * Defaults: sparse changes (a new voicing on the conductor's changes only), short-ish stabs on the style's rhythm (hold 30),
 * the style's own complexity, playfulness 30, the voicing near C4, velocity 96, no variation, every note always */
static const gen_fd_t FD_CH[GFCH_N] = {
    FD(gen_ch_t, chg, 5, 7, 0, GFD_CLAMP, 0, 100, 0),
    FD(gen_ch_t, hold, 12, 7, 0, GFD_CLAMP, 0, 100, 30),
    FD(gen_ch_t, cplx, 19, 7, 0, GFD_CLAMP, 0, 100, 0),         /* 0: the style's (seq.c CHD_CPLX) */
    FD(gen_ch_t, play, 26, 7, 0, GFD_CLAMP, 0, 100, 30),
    FD(gen_ch_t, oct, 33, 3, 0, GFD_CLAMP, 2, 6, 4),            /* C2..C6: 0, 1 read 2, 7 reads 6 */
    FD(gen_ch_t, vel, 36, 7, 0, GFD_CLAMP, 1, 127, 96),
    FD(gen_ch_t, vvar, 43, 7, 0, GFD_CLAMP, 0, 100, 0),
    FD(gen_ch_t, lvar, 50, 7, 0, GFD_CLAMP, 0, 100, 0),
    FD(gen_ch_t, gvar, 57, 7, 0, GFD_CLAMP, 0, 100, 0),
    FD(gen_ch_t, prob[0], 64, 7, 0, GFD_CLAMP, 0, 100, 100),
    FD(gen_ch_t, prob[1], 71, 7, 0, GFD_CLAMP, 0, 100, 100),
    FD(gen_ch_t, prob[2], 78, 7, 0, GFD_CLAMP, 0, 100, 100),
    FD(gen_ch_t, prob[3], 85, 7, 0, GFD_CLAMP, 0, 100, 100),
    FD(gen_ch_t, style, 92, 3, 0, GFD_RESET, 0, NSTYLE - 1, 0),  /* ST_*: 6, 7 read hip hop */
    FD(gen_ch_t, speed, 95, 2, 0, GFD_CLAMP, 1, 3, 2),           /* 1/2x, 1x, 2x: 0 reads 1/2x */
    FD(gen_ch_t, ent, 97, 7, 0, GFD_CLAMP, 0, 100, MACH_ENTROPY_DEF),
    FD(gen_ch_t, seed, 104, 16, 0, GFD_RAW, 0, 0, 0),
};

#if MOD_FUGUE
/* FUGUE (fugue Task 1, sub-kind 7): bits 5..47, the rest spare. BUSY (1..3) is the field that excludes 0: a written record's
 * payload is never zero; stored 0 reads mid (2), as the plan's zero-payload rule. STRICT is offset-coded as the scene's rsv
 * (mach.h mach_strict_of: 0 the default 80, 1..101 = 0..100), 102..127 read 0 */
static const gen_fd_t FD_FG[GFFG_N] = {
    FD(gen_fg_t, theme, 5, 2, 0, GFD_RESET, 0, 2, 0),         /* 0 auto, 1, 2 bars: 3 reads auto */
    FD(gen_fg_t, oct, 7, 2, 0, GFD_RESET, 0, 2, 1),           /* OCTAVE + 1: 3 reads 0 */
    FD(gen_fg_t, strict, 9, 7, 0, GFD_RESET, 0, 101, 0),
    FD(gen_fg_t, vel, 16, 7, 0, GFD_CLAMP, 1, 127, GEN_FG_VEL_DEF),
    FD(gen_fg_t, busy, 23, 2, 0, GFD_RESET, 1, 3, 2),         /* low, mid, high: 0 reads mid */
    FD(gen_fg_t, ent, 25, 7, 0, GFD_CLAMP, 0, 100, GEN_FG_ENT_DEF),
    FD(gen_fg_t, seed, 32, 16, 0, GFD_RAW, 0, 0, 0),
};
#endif

static const gen_fd_t *fd_tab(int kind, unsigned *n)
{
    switch (kind) {
    case GK_TURING:
        *n = GFT_N;
        return FD_TU;
    case GK_GRIDS:
        *n = GFG_N;
        return FD_GR;
    case GK_NEBULA:
        *n = GFNB_N;
        return FD_NE;
    case GK_GROOVE:
        *n = GFGV_N;
        return FD_GV;
    case GK_BASS:
        *n = GFBS_N;
        return FD_BS;
    case GK_CHORDS:
        *n = GFCH_N;
        return FD_CH;
#if MOD_FUGUE
    case GK_FUGUE:
        *n = GFFG_N;
        return FD_FG;
#endif
    default:
        *n = 0;
        return 0;
    }
}
const gen_fd_t *gen_fd(int kind, int field)
{
    unsigned n;
    const gen_fd_t *t = fd_tab(kind, &n);
    return t && field >= 0 && (unsigned)field < n ? &t[field] : 0;
}
unsigned gen_fd_count(int kind)
{
    unsigned n;
    fd_tab(kind, &n);
    return n;
}

static uint32_t fd_rd(const void *base, const gen_fd_t *d)       /* the decoded field of its struct */
{
    const uint8_t *p = (const uint8_t *)base + d->ofs;
    return d->sz == 1 ? *p : d->sz == 2 ? *(const uint16_t *)(const void *)p : *(const uint32_t *)(const void *)p;
}
static void fd_wr(void *base, const gen_fd_t *d, uint32_t v)
{
    uint8_t *p = (uint8_t *)base + d->ofs;
    if (d->sz == 1)
        *p = (uint8_t)v;
    else if (d->sz == 2)
        *(uint16_t *)(void *)p = (uint16_t)v;
    else
        *(uint32_t *)(void *)p = v;
}
static uint32_t fd_fix(const gen_fd_t *d, uint32_t v)            /* a decoded value into the field's range */
{
    if (d->policy == GFD_RAW)
        return v;
    if (v < d->lo || v > d->hi)
        return d->policy == GFD_RESET ? d->def : (v < d->lo ? d->lo : d->hi);
    return v;
}
static void fd_defaults(int kind, void *dst)
{
    unsigned n, i;
    const gen_fd_t *t = fd_tab(kind, &n);
    for (i = 0; i < n; i++)
        fd_wr(dst, &t[i], t[i].def);
}
static void fd_store_all(uint8_t *b, int kind, const void *src)  /* every field of a decoded struct into the record (b is zeroed) */
{
    unsigned n, i;
    const gen_fd_t *t = fd_tab(kind, &n);
    for (i = 0; i < n; i++)
        pbits(b, t[i].pos, t[i].width, fd_fix(&t[i], fd_rd(src, &t[i])) - t[i].bias);
}
static void fd_relate(int kind, gen_t *g)                        /* the rules between fields (decoded) */
{
    if (kind == GK_TURING) {
        unsigned m = (1u << g->tu.gb) - 1u;                      /* gb is 1..2 after the field rules */
        if (g->tu.thr > m)
            g->tu.thr = (uint8_t)m;
        if (g->tu.vmax < g->tu.vmin)
            g->tu.vmax = g->tu.vmin;
    }
}
static void fd_load_all(const uint8_t *b, int kind, void *dst)   /* every field of the record into a decoded struct, through the table's rules */
{
    unsigned n, i;
    const gen_fd_t *t = fd_tab(kind, &n);
    for (i = 0; i < n; i++)
        fd_wr(dst, &t[i], fd_fix(&t[i], gbits(b, t[i].pos, t[i].width) + t[i].bias));
}
const uint16_t GEN_DIV_TICKS[12] = {24, 48, 96, 192, 384, 12, 16, 32, 64, 36, 72, 144};
unsigned gen_div_ticks(unsigned idx) { return idx < 12u ? GEN_DIV_TICKS[idx] : 24u; }

static int ext_is(const uint8_t *b, int kind)                    /* tag 3 and this sub-kind */
{
    return gen_is_x(kind) && gbits(b, 0, 2) == GX_TAG && gbits(b, GX_SUB, 3) == gen_x_sub(kind);
}
unsigned gen_rec_div(const uint8_t b[GEN_B], int kind)
{
    unsigned v;
    if (kind != GK_TURING || !ext_is(b, kind))
        return 0;
    v = gbits(b, FD_TU[GFT_DIV].pos, 4);
    return v > 11u ? 0u : v;
}

static int ext_payload_zero(const uint8_t *b)                   /* bits 5..151 all zero */
{
    unsigned i;
    if (b[0] & 0xE0u)
        return 0;
    for (i = 1; i < GEN_B; i++)
        if (b[i])
            return 0;
    return 1;
}

void gen_defaults(gen_t *g, int kind, int kit)
{
    int i;
    zero(g, sizeof *g);
    if (kind == GK_EUCLID) {
        g->kind = GK_EUCLID;                               /* all generators off: an untouched record bakes nothing */
        for (i = 0; i < GEN_NEU; i++) {
            g->eu.g[i].steps = 16;
            g->eu.g[i].pulses = 4;
            g->eu.g[i].note = (uint8_t)(kit ? i + 1 : 60);  /* Calc III's 60; a kit has sounds 1 to 11 */
            g->eu.g[i].vel = 100;
        }
    } else if (kind == GK_STARS) {
        gen_st_t *s = &g->st;
        g->kind = GK_STARS;
        s->spin = GEN_SPIN_DEF;
        s->tilt = GEN_TILT_DEF;
        s->density = 100;
        s->spread = (uint8_t)(kit ? 1 : 3);                /* a kit: map HEIGHT (the field is the map there) */
        s->vel = 100;
        s->gate = 50;
        s->poly = 3;
        s->prob = 100;
        s->oct_raw = (uint8_t)(kit ? 0 : 5);               /* a kit: mask 0 = DRUMS8; a synth: octave 4 */
    } else if (gen_is_x(kind)) {
        g->kind = (uint8_t)kind;
        fd_defaults(kind, &g->tu);                         /* (the union: the four structs start at the same address) */
    }
}

uint32_t gen_fd_get(const uint8_t b[GEN_B], int kind, int field)
{
    const gen_fd_t *d = gen_fd(kind, field);
    if (!d)
        return 0;
    if (!ext_is(b, kind) || ext_payload_zero(b))
        return d->def;
    return fd_fix(d, gbits(b, d->pos, d->width) + d->bias);
}
void gen_fd_put(uint8_t b[GEN_B], int kind, int field, uint32_t v)
{
    const gen_fd_t *d = gen_fd(kind, field);
    if (d)
        pbits(b, d->pos, d->width, fd_fix(d, v) - d->bias);
}

void gen_pack(const gen_t *g, uint8_t b[GEN_B])
{
    unsigned i;
    zero(b, GEN_B);
    if (g->kind == GK_EUCLID) {
        const gen_eu_t *e = &g->eu;
        pbits(b, 0, 2, GK_EUCLID);
        pbits(b, GE_LOGIC, 3, (uint32_t)gclamp(e->logic, 0, EL_N - 1));
        pbits(b, GE_REPL, 1, e->replace & 1u);
        for (i = 0; i < GEN_NEU; i++) {
            const gen_eg_t *x = &e->g[i];
            unsigned p = GE_G0 + GE_GW * i;
            pbits(b, p, 1, x->en & 1u);
            pbits(b, p + 1, 6, (uint32_t)(gclamp(x->steps, 1, 64) - 1));
            pbits(b, p + 7, 7, (uint32_t)gclamp(x->pulses, 0, 64));
            pbits(b, p + 14, 7, (uint32_t)(gclamp(x->rot, -63, 63) + 64));
            pbits(b, p + 21, 7, (uint32_t)gclamp(x->note, 0, 127));
            pbits(b, p + 28, 7, (uint32_t)gclamp(x->vel, 1, 127));
        }
        pbits(b, GE_QUIRK, 1, e->quirk & 1u);
    } else if (g->kind == GK_STARS) {
        const gen_st_t *s = &g->st;
        pbits(b, 0, 2, GK_STARS);
        pbits(b, GS_CAT, 5, (uint32_t)gclamp(s->catalog, 0, CON_NUM_CATALOGS - 1));
        pbits(b, GS_SPIN, 8, s->spin);
        pbits(b, GS_TILT, 7, (uint32_t)gclamp(s->tilt, 0, 127));
        pbits(b, GS_DENS, 7, (uint32_t)gclamp(s->density, 0, 100));
        pbits(b, GS_SPREAD, 3, (uint32_t)(gclamp(s->spread, 1, 8) - 1));
        pbits(b, GS_VEL, 7, (uint32_t)gclamp(s->vel, 1, 127));
        pbits(b, GS_ENT, 7, (uint32_t)gclamp(s->entropy, 0, 100));
        pbits(b, GS_GATE, 8, (uint32_t)gclamp(s->gate, 1, 100));
        pbits(b, GS_POLY, 3, (uint32_t)(gclamp(s->poly, 1, CON_MAX_STARS) - 1));
        pbits(b, GS_POLY_HI, 1, (uint32_t)(gclamp(s->poly, 1, CON_MAX_STARS) - 1) >> 3);
        pbits(b, GS_OCT, 4, s->oct_raw & 15u);
        pbits(b, GS_PROB, 7, (uint32_t)gclamp(s->prob, 0, 100));
        pbits(b, GS_OWN, 1, s->own & 1u);
        pbits(b, GS_SCALE, 4, s->scale_raw & 15u);
        pbits(b, GS_ROOT, 4, s->root_raw & 15u);
    } else if (gen_is_x(g->kind)) {
        gen_t c = *g;                                      /* the rules between fields are applied to a copy, on fixed fields */
        unsigned n, i;
        const gen_fd_t *t = fd_tab(g->kind, &n);
        for (i = 0; i < n; i++)
            fd_wr(&c.tu, &t[i], fd_fix(&t[i], fd_rd(&g->tu, &t[i])));
        fd_relate(g->kind, &c);
        pbits(b, 0, 2, GX_TAG);
        pbits(b, GX_SUB, 3, gen_x_sub(g->kind));
        fd_store_all(b, g->kind, &c.tu);
    }
}

int gen_unpack(const uint8_t b[GEN_B], int want, int kit, gen_t *g)
{
    unsigned i;
    if (want < GK_EUCLID || want >= GK_N || (want > GK_GRIDS && !gen_is_x(want)))
        want = GK_NONE;
    if (gen_is_x(want)) {                                  /* EXTENDED: tag 3 and this sub-kind, else defaults */
        if (!ext_is(b, want)) {
            gen_defaults(g, want, kit);
            return 0;
        }
        if (ext_payload_zero(b)) {                         /* never written (each payload has a field that excludes 0): the defaults */
            gen_defaults(g, want, kit);
            return 1;
        }
        zero(g, sizeof *g);
        g->kind = (uint8_t)want;
        fd_load_all(b, want, &g->tu);
        fd_relate(want, g);
        return 1;
    }
    if (want == GK_NONE || (int)gbits(b, 0, 2) != want) {
        gen_defaults(g, want, kit);                        /* none, the other kind, or tag 3: defaults */
        return 0;
    }
    zero(g, sizeof *g);
    g->kind = (uint8_t)want;
    if (want == GK_EUCLID) {
        gen_eu_t *e = &g->eu;
        e->logic = (uint8_t)gclamp((int)gbits(b, GE_LOGIC, 3), 0, EL_N - 1);
        e->replace = (uint8_t)gbits(b, GE_REPL, 1);
        for (i = 0; i < GEN_NEU; i++) {
            gen_eg_t *x = &e->g[i];
            unsigned p = GE_G0 + GE_GW * i;
            x->en = (uint8_t)gbits(b, p, 1);
            x->steps = (uint8_t)(gbits(b, p + 1, 6) + 1u);
            x->pulses = (uint8_t)gclamp((int)gbits(b, p + 7, 7), 0, 64);
            x->rot = (int8_t)gclamp((int)gbits(b, p + 14, 7) - 64, -63, 63);
            x->note = (uint8_t)gbits(b, p + 21, 7);        /* raw: clamped where it is used (gen_note_use) */
            x->vel = (uint8_t)gclamp((int)gbits(b, p + 28, 7), 1, 127);
        }
        e->quirk = (uint8_t)gbits(b, GE_QUIRK, 1);
    } else {
        gen_st_t *s = &g->st;
        s->catalog = (uint8_t)gclamp((int)gbits(b, GS_CAT, 5), 0, CON_NUM_CATALOGS - 1);
        s->spin = (uint8_t)gbits(b, GS_SPIN, 8);
        s->tilt = (uint8_t)gbits(b, GS_TILT, 7);
        s->density = (uint8_t)gclamp((int)gbits(b, GS_DENS, 7), 0, 100);
        s->spread = (uint8_t)(gbits(b, GS_SPREAD, 3) + 1u);
        s->vel = (uint8_t)gclamp((int)gbits(b, GS_VEL, 7), 1, 127);
        s->entropy = (uint8_t)gclamp((int)gbits(b, GS_ENT, 7), 0, 100);
        s->gate = (uint8_t)gclamp((int)gbits(b, GS_GATE, 8), 1, 100);
        s->poly = (uint8_t)((gbits(b, GS_POLY, 3) | gbits(b, GS_POLY_HI, 1) << 3) + 1u);   /* 1..16 */
        s->oct_raw = (uint8_t)gbits(b, GS_OCT, 4);         /* these four are raw: a kit keeps its sound mask here */
        s->prob = (uint8_t)gclamp((int)gbits(b, GS_PROB, 7), 0, 100);
        s->own = (uint8_t)gbits(b, GS_OWN, 1);
        s->scale_raw = (uint8_t)gbits(b, GS_SCALE, 4);
        s->root_raw = (uint8_t)gbits(b, GS_ROOT, 4);
    }
    return 1;
}

void gen_clamp(patterns_t *P)
{
    gen_t g;
    int t, kind;
    if (P->gen.ver != GEN_VER) {                           /* never written (an older stream's tail), or not ours */
        zero(&P->gen, sizeof P->gen);
        return;
    }
    P->gen.rsv = 0;
    for (t = 0; t < NTRK; t++) {
        kind = (int)gbits(P->gen.rec[t], 0, 2);
        if (kind == (int)GX_TAG)                           /* EXTENDED: the sub-kinds 0, 2..6 are ours (7 the fugue's, live); 1
                                                            * (Life's, cut) reads none, and 7 held back (gen_x_kind) */
            kind = gen_x_kind(gbits(P->gen.rec[t], GX_SUB, 3));
        if (kind == GK_NONE) {                             /* none, or a sub-kind this build does not know */
            zero(P->gen.rec[t], GEN_B);
            continue;
        }
        gen_unpack(P->gen.rec[t], kind, 0, &g);            /* raw kit-view fields pass through unchanged; a zero payload reads as the defaults */
        gen_pack(&g, P->gen.rec[t]);
    }
}

int gen_load(const patterns_t *P, int trk, int want, int kit, gen_t *g)
{
    if (trk < 0 || trk >= NTRK || P->gen.ver != GEN_VER) {
        gen_defaults(g, want, kit);
        return 0;
    }
    return gen_unpack(P->gen.rec[trk], want, kit, g);
}

int gen_store(patterns_t *P, int trk, const gen_t *g)
{
    if (trk < 0 || trk >= NTRK)
        return -1;
    P->gen.ver = GEN_VER;
    gen_pack(g, P->gen.rec[trk]);
    return 0;
}

/* ---- the stream's layouts (project.c) ------------------------------------------------------------------------- */
typedef char scene_sizes[(sizeof(scene10_t) == 18 && sizeof(scene11_t) == 20 && sizeof(scene_t) == 26) ? 1 : -1];
typedef char songs_apart[(NSCENE10 * sizeof(scene10_t) + sizeof(song_t) <= NSCENE * sizeof(scene_t) &&
                          NSCENE * sizeof(scene11_t) + sizeof(song_t) <= NSCENE * sizeof(scene_t)) ? 1 : -1];   /* (an
                                                   * old song's bytes end before the new song's start) */

int patterns_stream_kind(uint32_t len)
{
    return len == PAT_RAW_LEN ? PS_CUR : len == PAT_RAW_LEN21 ? PS_F21 : len == PAT_RAW_LEN18 ? PS_F18 :
           len == PAT_RAW_LEN_PRE ? PS_PRE : len == PAT_RAW_LEN11 ? PS_F11 : len == PAT_RAW_LEN10 ? PS_F10 : PS_BAD;
}

int proj_len_ok(uint32_t fmt, uint32_t raw_len)
{
    return fmt == 19u || fmt == 20u ? raw_len == PAT_RAW_LEN18 : fmt == 21u ? raw_len == PAT_RAW_LEN21 :
           fmt >= 22u && fmt <= 24u ? raw_len == PAT_RAW_LEN : 0;
}
int proj_ours_old(uint32_t fmt, uint32_t raw_len) { return fmt == 19u && raw_len == PAT_RAW_LEN21; }
int proj_stream_ok(uint32_t fmt, uint32_t raw_len)
{
    if (fmt < 10u || fmt > 24u || patterns_stream_kind(raw_len) == PS_BAD || proj_ours_old(fmt, raw_len))
        return 0;
    return fmt < 19u || fmt > 20u || raw_len <= PAT_RAW_LEN18;   /* (19, 20: never the generator block, nor the machine
                                                           * block. 21's settings beside 22's stream, a torn save, must
                                                           * pass: project.c slot_format_ok checks the stream's header
                                                           * first and would refuse the whole slot otherwise; the
                                                           * stream's own length says its layout, 21's settings are 22's) */
}

/* an older format's store (10: 16 scenes of scene10_t; 11: 32 of scene11_t), unpacked at the start of *P, made this
 * layout: its scenes spread to their new size (format 10's other 16 unused; its kits' sounds unmuted; format 11's one
 * mask for every kit, each kit's), the song moved after them (moved from project.c migrate_old, unchanged) */
void patterns_migrate(patterns_t *P, int fmt)
{
    uint8_t *sc = (uint8_t *)P->scene;
    const uint32_t osz = fmt == 10 ? sizeof(scene10_t) : sizeof(scene11_t), on = fmt == 10 ? NSCENE10 : NSCENE;
    memcpy(&P->song, sc + on * osz, sizeof P->song);        /* (apart: songs_apart) */
    for (int i = (int)on - 1; i >= 0; i--) {                 /* (from the last: each moves up, over none not yet read) */
        scene11_t o;
        memset(&o, 0, sizeof o);
        memcpy(&o, sc + (uint32_t)i * osz, osz);              /* (format 10's: the same fields, no kmute) */
        memset(&P->scene[i], 0, sizeof P->scene[i]);
        memcpy(P->scene[i].pat, o.pat, NSEQT);
        P->scene[i].used = o.used;
        P->scene[i].mute = o.mute;
        P->scene[i].brain_key = o.brain_key;
        P->scene[i].brain_scale = o.brain_scale;
        P->scene[i].brain_deg = o.brain_deg;
        P->scene[i].weave = o.weave;
        for (int k = 0; k < NKITM; k++)
            P->scene[i].kmute[k] = o.kmute;
    }
    if (on < NSCENE)
        memset(&P->scene[on], 0, (NSCENE - on) * sizeof P->scene[0]);
}

void patterns_upgrade(patterns_t *P, uint32_t len)
{
    int kind = patterns_stream_kind(len);
    if (kind == PS_BAD)
        return;
    if (len < PAT_RAW_LEN)                                   /* before the migration: it writes the song into this tail (the
                                                              * machine block of a format 21 stream: zero, no machine scene) */
        memset((uint8_t *)P + len, 0, PAT_RAW_LEN - len);
    if (kind == PS_F10 || kind == PS_F11)
        patterns_migrate(P, kind == PS_F10 ? 10 : 11);
}

static const uint8_t KIT_ORD_H[NDRUM] = {0, 5, 9, 6, 7, 1, 10, 4, 8, 3, 2};   /* sounds low to high */

unsigned gen_kit_pick(uint32_t mask, int map, unsigned star, unsigned level)
{
    uint8_t a[NDRUM] = {0};
    unsigned m = (mask & 0x7FFu) ? (mask & 0x7FFu) : GEN_DRUMS8, k = 0, i;
    if (map == KMAP_STAR) {
        for (i = 0; i < NDRUM; i++)
            if (m >> i & 1u)
                a[k++] = (uint8_t)i;
        return a[star % k];
    }
    for (i = 0; i < NDRUM; i++)
        if (m >> KIT_ORD_H[i] & 1u)
            a[k++] = KIT_ORD_H[i];
    return a[(level > 95u ? 95u : level) * k / 96u];
}

unsigned gen_kit_lane(uint32_t mask, unsigned sound, unsigned *lanes)
{
    unsigned m = (mask & 0x7FFu) ? (mask & 0x7FFu) : GEN_DRUMS8, i, n = 0, lane = 0;
    for (i = 0; i < NDRUM; i++)
        if (m >> KIT_ORD_H[i] & 1u) {
            if (KIT_ORD_H[i] == sound)
                lane = n;
            n++;
        }
    if (lanes)
        *lanes = n;
    return lane;
}
