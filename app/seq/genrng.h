/* SPDX-License-Identifier: GPL-3.0-only */
/* The generators' per-track random numbers (design addendum 3.1, 4.1, 5.2): xorshift32, the effective seed, probability
 * thresholds. Pure: no includes beyond stdint.h, no 64-bit types, no libm. Header only. A track's state lives in
 * gen_rt_t.rng; an engine resets it with genrng_init(genrng_eff_seed(stored seed, track)) and draws with genrng_next. */
#pragma once
#include <stdint.h>

static inline uint32_t genrng_next(uint32_t *state)          /* Marsaglia xorshift32 (13, 17, 5); never 0 from a nonzero state */
{
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}
/* stored seed 0 = auto = the track index 0..7; a stored seed s >= 1 is s + 7, so it never equals an auto seed */
static inline uint32_t genrng_eff_seed(unsigned stored, int trk) { return stored ? (uint32_t)stored + 7u : (uint32_t)(trk & 7); }
/* the state of an effective seed: the con_reset form (constellation.c), remapped to 1 if it came out 0 (it cannot: 2654435761 is odd) */
static inline uint32_t genrng_init(uint32_t eff)
{
    uint32_t r = (eff + 1u) * 2654435761u;
    return r ? r : 1u;
}
/* floor(pct * 2^32 / 100) in 32 bits, exact for pct 0..99 (42949672 = floor(2^32 / 100), the rest is pct * 0.96); 100 and more: all ones */
static inline uint32_t genrng_thr(unsigned pct) { return pct >= 100u ? 0xFFFFFFFFu : pct * 42949672u + pct * 96u / 100u; }
/* a draw against a percent: true with probability pct / 100; 100 percent is always (even the largest draw) */
static inline int genrng_hit(uint32_t draw, unsigned pct) { return pct >= 100u || draw < genrng_thr(pct); }
