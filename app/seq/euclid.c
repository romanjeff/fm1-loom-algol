/* SPDX-License-Identifier: GPL-3.0-only */
/* EUCLID: see euclid.h. Ported from the host-verified prototype (seq-port/euclid, 62,169 of 62,169 golden cases)
 * with the 64-bit words as {lo, hi} halves. */
#if __has_include(<string.h>)
#include <string.h>
#else
/* the firmware toolchain is freestanding: no string.h; the BSP links these two */
#include <stddef.h>
void *memcpy(void *, const void *, size_t);
void *memset(void *, int, size_t);
#endif
#include "euclid.h"

static eu64_t mk(uint32_t lo, uint32_t hi)
{
    eu64_t r;
    r.lo = lo;
    r.hi = hi;
    return r;
}
static eu64_t eu_or(eu64_t a, eu64_t b) { return mk(a.lo | b.lo, a.hi | b.hi); }
static eu64_t eu_and(eu64_t a, eu64_t b) { return mk(a.lo & b.lo, a.hi & b.hi); }
static eu64_t eu_not(eu64_t a) { return mk(~a.lo, ~a.hi); }

/* shifts by 0..63; a count of 32 or more moves a whole half (no C shift by 32) */
static eu64_t eu_shl(eu64_t x, int n)
{
    if (n == 0)
        return x;
    if (n >= 32)
        return mk(0, x.lo << (n - 32));
    return mk(x.lo << n, (x.hi << n) | (x.lo >> (32 - n)));
}
static eu64_t eu_shr(eu64_t x, int n)
{
    if (n == 0)
        return x;
    if (n >= 32)
        return mk(x.hi >> (n - 32), 0);
    return mk((x.lo >> n) | (x.hi << (32 - n)), x.hi >> n);
}
static eu64_t eu_low(int n)                           /* the low n bits, n 0..64 */
{
    if (n <= 0)
        return mk(0, 0);
    if (n >= 64)
        return mk(0xFFFFFFFFu, 0xFFFFFFFFu);
    if (n >= 32)
        return mk(0xFFFFFFFFu, (1u << (n - 32)) - 1u);
    return mk((1u << n) - 1u, 0);
}

static eu64_t bjorklund(int pulses, int steps)
{
    eu64_t A, B, out;
    int la, lb, ca, cb, pos, i;

    if (steps <= 0)
        return mk(0, 0);
    if (steps > EUCLID_MAX)
        steps = EUCLID_MAX;
    if (pulses < 0)
        pulses = 0;
    if (pulses > steps)
        pulses = steps;
    if (pulses == 0)
        return mk(0, 0);
    if (pulses == steps)
        return eu_low(steps);

    /* strings are LSB first: "X then Y" is X | (Y << len X); A is the group "1", B the group "0" */
    A = mk(1, 0);
    B = mk(0, 0);
    la = 1;
    lb = 1;
    ca = pulses;
    cb = steps - pulses;
    while (cb > 1) {
        int m = ca < cb ? ca : cb;
        eu64_t nA = eu_or(A, eu_shl(B, la));
        int nla = la + lb;
        if (ca > cb) {                                /* the leftover is the old groups */
            B = A;
            lb = la;
            cb = ca - cb;
        } else if (cb > ca) {                         /* the leftover is the old remainder */
            cb = cb - ca;
        } else {
            cb = 0;
        }
        A = nA;
        la = nla;
        ca = m;
    }
    out = mk(0, 0);
    pos = 0;
    for (i = 0; i < ca; i++) {
        out = eu_or(out, eu_shl(A, pos));
        pos += la;
    }
    for (i = 0; i < cb; i++) {
        out = eu_or(out, eu_shl(B, pos));
        pos += lb;
    }
    return out;
}

static eu64_t rotate(eu64_t w, int steps, int32_t rot)
{
    int32_t r;
    if (steps <= 0)
        return mk(0, 0);
    if (steps > EUCLID_MAX)
        steps = EUCLID_MAX;
    r = rot % steps;
    if (r < 0)
        r += steps;
    if (r == 0)
        return w;
    return eu_and(eu_or(eu_shl(w, r), eu_shr(w, steps - r)), eu_low(steps));   /* r and steps - r are in 1..63 */
}

eu64_t euclid_rhythm(int pulses, int steps, int32_t rot)
{
    return rotate(bjorklund(pulses, steps), steps, rot);
}

eu64_t euclid_gen_pattern(const gen_eg_t *g, int total)
{
    int s = g->steps;
    if (total > EUCLID_MAX)
        total = EUCLID_MAX;
    if (s > total)
        s = total;
    return eu_and(euclid_rhythm(g->pulses, s, g->rot), eu_low(total));
}

/* the logic over the per-generator patterns p[] (each already inside the window m); only enabled generators count */
static void combine_core(const gen_eg_t g[GEN_NEU], const eu64_t p[GEN_NEU], eu64_t m, int logic, eu64_t out[GEN_NEU])
{
    eu64_t all = mk(0xFFFFFFFFu, 0xFFFFFFFFu), any = mk(0, 0), ones = mk(0, 0), twos = mk(0, 0), x;
    int i, n = 0;

    for (i = 0; i < GEN_NEU; i++) {
        out[i] = mk(0, 0);
        if (!g[i].en)
            continue;
        n++;
        all = eu_and(all, p[i]);
        any = eu_or(any, p[i]);
        twos = eu_or(twos, eu_and(ones, p[i]));
        ones = eu_or(ones, p[i]);
    }
    if (n == 0)
        return;
    if (logic == EL_SUB) {                            /* the lowest enabled generator, less every cell another enabled one has */
        eu64_t others = mk(0, 0);
        int first = -1;
        for (i = 0; i < GEN_NEU; i++) {
            if (!g[i].en)
                continue;
            if (first < 0)
                first = i;
            else
                others = eu_or(others, p[i]);
        }
        out[first] = eu_and(p[first], eu_not(others));   /* (p[] is cut to total) */
        return;
    }
    all = eu_and(all, m);
    x = eu_and(ones, eu_not(twos));                   /* exactly one generator active */
    for (i = 0; i < GEN_NEU; i++) {
        if (!g[i].en)
            continue;
        switch (logic) {
        case EL_AND:
            out[i] = all;
            break;
        case EL_XOR:
            out[i] = eu_and(p[i], x);
            break;
        case EL_NOR:
            out[i] = eu_and(eu_not(any), m);
            break;
        case EL_NAND:
            out[i] = eu_and(eu_not(p[i]), m);         /* inactive means not all active */
            break;
        default:                                      /* EL_OR */
            out[i] = p[i];
            break;
        }
    }
}

void euclid_combine(const gen_eg_t g[GEN_NEU], int logic, int total, eu64_t out[GEN_NEU])
{
    eu64_t p[GEN_NEU];
    int i;
    for (i = 0; i < GEN_NEU; i++)
        p[i] = g[i].en ? euclid_gen_pattern(&g[i], total) : mk(0, 0);
    combine_core(g, p, eu_low(total), logic, out);
}

/* the window [first, end) as a mask, clamped to 0..64 */
static eu64_t win_mask(int first, int end)
{
    if (first < 0)
        first = 0;
    if (end > EUCLID_MAX)
        end = EUCLID_MAX;
    if (end <= first)
        return mk(0, 0);
    return eu_and(eu_low(end), eu_not(eu_low(first)));
}

eu64_t euclid_gen_tiled(const gen_eg_t *g, int first, int end)
{
    eu64_t r, out = mk(0, 0);
    int s = g->steps, c, k = 0;

    if (first < 0)
        first = 0;
    if (end > EUCLID_MAX)
        end = EUCLID_MAX;
    if (s > EUCLID_MAX)
        s = EUCLID_MAX;
    if (s < 1 || end <= first)
        return out;
    r = euclid_rhythm(g->pulses, s, g->rot);
    for (c = first; c < end; c++) {                   /* k = (c - first) % s, counted up (no division) */
        if (eu_bit(r, k)) {
            if (c < 32)
                out.lo |= (uint32_t)1 << c;
            else
                out.hi |= (uint32_t)1 << (c - 32);
        }
        if (++k == s)
            k = 0;
    }
    return out;
}

void euclid_combine_tiled(const gen_eg_t g[GEN_NEU], int logic, int first, int end, eu64_t out[GEN_NEU])
{
    eu64_t p[GEN_NEU];
    int i;
    for (i = 0; i < GEN_NEU; i++)
        p[i] = g[i].en ? euclid_gen_tiled(&g[i], first, end) : mk(0, 0);
    combine_core(g, p, win_mask(first, end), logic, out);
}

/* ---- the bake (G7: what is heard) ---- */
static int pop_bits(uint32_t m)
{
    int n = 0;
    for (; m; m >>= 1)
        n += (int)(m & 1u);
    return n;
}
void euclid_masks(const gen_eu_t *c, int first, int end, eu64_t out[GEN_NEU])
{
    euclid_combine_tiled(c->g, c->logic, first, end, out);
}

int euclid_any_enabled(const gen_eu_t *c)
{
    int i;
    for (i = 0; i < GEN_NEU; i++)
        if (c->g[i].en)
            return 1;
    return 0;
}

void euclid_bake(step_t st[NSTEP], int first, int end, const gen_eu_t *c, int kit, const euclid_bake_opt_t *opt, euclid_stats_t *stats)
{
    eu64_t out[GEN_NEU];
    euclid_stats_t sink = {0, 0, 0, 0, 0};
    uint8_t gn[GEN_NEU];
    int i, s, k, repl = c->replace && euclid_any_enabled(c);   /* (every generator off: the steps play, as live) */

    if (!stats)
        stats = &sink;
    stats->removed = stats->added = stats->dropped = stats->merged = stats->pulses = 0;
    if (first < 0)
        first = 0;
    if (end > NSTEP)
        end = NSTEP;
    euclid_masks(c, first, end, out);
    for (i = 0; i < GEN_NEU; i++)
        gn[i] = (uint8_t)gen_note_use(c->g[i].note, kit);
    for (s = first; s < end; s++) {                     /* (outside the loop window nothing is heard: untouched) */
        step_t nw = st[s];
        uint8_t add[GEN_NEU] = {0, 0, 0, 0}, addv[GEN_NEU] = {0, 0, 0, 0}, keep[SN] = {0, 0, 0, 0};
        uint32_t amask = 0, kmask = 0;
        int na = 0, nk = 0, vmax = 0, j;

        for (i = 0; i < GEN_NEU; i++) {                 /* the pulses here: a pitch once, at its loudest (generator order) */
            int n = gn[i], v = c->g[i].vel;
            if (!eu_bit(out[i], s) || n < 1 || n > (kit ? NDRUM : 127))
                continue;
            for (j = 0; j < na && add[j] != n; j++)
                ;
            if (j < na) {
                stats->merged++;
                if (v > addv[j])
                    addv[j] = (uint8_t)v;
                continue;
            }
            add[na] = (uint8_t)n;
            addv[na++] = (uint8_t)v;
        }
        for (j = 0; j < na; j++) {
            if (addv[j] > vmax)
                vmax = addv[j];
            if (kit)
                amask |= 1u << (add[j] - 1);
        }
        stats->pulses += (uint32_t)na;
        if (kit)
            kmask = kit_mask(&nw);
        else
            for (k = 0; k < SN; k++)
                if (nw.note[k])
                    keep[nk++] = nw.note[k];            /* compacted, order kept */
        if (repl) {                                     /* REPLACE: Euclid alone */
            int had = kit ? pop_bits(kmask) : nk;
            if (!had && !na)
                continue;                               /* (a note-less step keeps its fields) */
            stats->removed += (uint32_t)had;
            kmask = 0;
            nk = 0;
        } else if (!na) {
            continue;                                   /* OVERLAY, no pulse here: the step as it is */
        }
        if (kit ? !kmask : !nk) {                       /* none of the step's notes: a fresh step (ui.c step_fresh_if_empty's) */
            memset(&nw, 0, sizeof nw);                  /* with the pulses at the loudest, the pattern's length; or emptied */
            nw.vel = (uint8_t)(vmax ? vmax : 100);
            if (na && !kit) {                           /* pulses alone: the step sits out the brain, as live pulses do */
                nw.comp = SC_TONALITY;                  /* (TONALITY value 1, "ignore progression": fire_notes' tv 0) */
                nw.cval = 0;
            }
            for (j = 0; j < na; j++)
                keep[nk++] = add[j];
            kmask = amask;
            stats->added += (uint32_t)na;
        } else {                                        /* the step's notes and the pulses: a pitch once, at the louder (the */
            int nk0 = nk;                               /* pitch the step's note sounds: opt->fin); another pitch joins at */
            for (j = 0; j < na; j++) {                  /* the step's velocity, while SN allow */
                int have = kit ? (int)(kmask >> (add[j] - 1) & 1u) : 0;
                for (k = 0; !kit && k < nk0 && !have; k++)
                    have = (opt && opt->fin ? opt->fin(opt->ctx, s, &st[s], keep[k]) : keep[k]) == add[j];
                if (have) {
                    if (addv[j] > nw.vel)
                        nw.vel = addv[j];
                } else if (kit) {
                    kmask |= 1u << (add[j] - 1);
                    stats->added++;
                } else if (nk < SN) {
                    keep[nk++] = add[j];
                    stats->added++;
                } else {
                    stats->dropped++;
                }
            }
        }
        if (kit) {
            nw.note[0] = (uint8_t)(kmask & 255u);
            nw.note[1] = (uint8_t)(kmask >> 8);
            nw.note[2] = nw.note[3] = 0;
        } else {
            for (k = 0; k < SN; k++)
                nw.note[k] = k < nk ? keep[k] : 0;
        }
        if (!(opt && opt->dry))
            st[s] = nw;                                 /* one finished cell; the interrupt may read it half-old, as in every edit */
    }
}
