/* Fixed-point Constellation engine (port of calc3 ConstellationEngine).
 *
 * C99, int32/uint32 only: no float, no double, no libm, no malloc, no 64-bit
 * arithmetic anywhere. Phase is a uint32 turn counter (2^32 = one turn), sin/cos
 * come from a 258-entry quarter-wave Q15 ROM table with linear interpolation,
 * the 3x3 rotation is composed in Q15 and applied to Q15 star unit vectors.
 *
 * Right shifts of negative signed values are used as arithmetic shifts
 * (implementation-defined in C99, arithmetic on every compiler of interest).
 */
#ifndef CONSTELLATION_H
#define CONSTELLATION_H

#include <stdint.h>

#define CON_MAX_STARS 8

/* Refractory guard: a star that fired is not allowed to fire again until its
 * fire_age exceeds this many ticks. Chatter guard only; see proto_constellation.md. */
/* Optional re-arm hysteresis in Q30 y units: a star is armed (allowed to fire on its next upward
 * crossing) only after its rotated y has been <= -CON_HYST since it last fired. 0 = exact reference
 * semantics (armed whenever the previous y was <= 0). Experimental chatter guard. */
#ifndef CON_HYST
#define CON_HYST 0
#endif

#ifndef CON_REFRACT_TICKS
#define CON_REFRACT_TICKS 2
#endif

/* Sine table decimation for the table-size lever: 0 = 256 segments per quarter
 * wave (ROM 516 B), 1 = 128 segments, 2 = 64, 3 = 32. The ROM table is always
 * emitted at full size; decimation just strides through it, so the ROM figure
 * for a coarser table is (256 >> k) + 2 entries of 2 bytes. */
/* Optional 16 fractional phase bits per axis (phase = 32.16 turns). Removes the linear drift
 * caused by rounding the per-tick increment to 2^-32 turn. Costs 6 B state + 6 B config + about
 * 3 adds/tick. 0 = plain 32-bit phase (baseline). */
#ifndef CON_PHASE_FRAC
#define CON_PHASE_FRAC 0
#endif

#ifndef CON_SIN_SHIFT
#define CON_SIN_SHIFT 0
#endif

/* ROM star: unit direction in Q15 and velocity weight in Q15 (0..32768). 8 bytes. */
typedef struct {
    int16_t x, y, z;
    uint16_t w;
} con_star_t;

/* Per-track configuration (RAM or ROM, read-only to the engine). */
typedef struct {
    const con_star_t *stars;
    int32_t rate[3];       /* phase increment per tick for X,Y,Z; 2^32 = 1 turn; sign = direction */
#if CON_PHASE_FRAC
    uint16_t rate_fr[3];   /* low 16 bits of the 48-bit two's complement increment (rate = high 32) */
#endif
    uint32_t tilt[3];      /* static angle added to the accumulator, same units */
    uint16_t dens_thr;     /* skip a star when hash16 > dens_thr; 65535 = density gate off */
    uint16_t entropy_q15;  /* 0..32768 (32768 = 1.0); 0 = no twinkle, RNG untouched */
    uint8_t n_stars;       /* 0..CON_MAX_STARS */
    uint8_t spread;        /* octaves 1..8 */
    uint8_t base_vel;      /* 1..127 */
    uint8_t poly;          /* per-tick event cap, 1..CON_MAX_STARS effective */
    uint8_t gate_ticks;    /* 0 = sustain until the same star refires, else note length in ticks */
    int8_t base_oct;       /* -1..9; base note = 12 * base_oct */
    int8_t snap[12];       /* scale snap offset by absolute pitch class, see con_build_snap() */
} con_cfg_t;

/* Per-track engine state. Payload for 8 stars: 3*4 + 4 + 8 + 1 = 25 bytes. */
typedef struct {
    uint32_t ph[3];                /* rot_x, rot_y, rot_z accumulators (turns, wrap) */
#if CON_PHASE_FRAC
    uint16_t fr[3];                /* fractional phase bits */
#endif
    uint32_t rng;                  /* xorshift32 state, never 0 */
    uint8_t age[CON_MAX_STARS];    /* fire_age, saturates at 254, 255 = never fired */
    uint8_t pos;                   /* bit i set when star i is NOT armed (previous y was > 0); see CON_HYST */
} con_state_t;

typedef struct {
    uint8_t star, pitch, vel;
} con_event_t;

/* Reset rotation to zero, seed prev-y from the tilt-only pose, fire_age = never.
 * seed 0..255 (track index); mapped away from the xorshift32 zero state. */
void con_reset(con_state_t *s, const con_cfg_t *c, uint32_t seed);

/* One 96-PPQN tick. Fills out[] (capacity CON_MAX_STARS) in star order, returns the
 * number of events (<= min(poly, n_stars)). clock_tick feeds only the density hash. */
int con_tick(con_state_t *s, const con_cfg_t *c, uint32_t clock_tick, con_event_t *out);

/* Helpers (off the hot path). */
void con_build_snap(uint16_t scale_mask, int root, int8_t snap[12]);
uint16_t con_dens_thr(int density_pct);          /* 0..100 percent -> threshold */
uint8_t con_gate_ticks(int gate_pct);            /* controller formula: >=100 sustain(0), else max(4,round(p*96/100)) */
int32_t con_rate_to_delta(int32_t turns_per_beat_q24); /* Q24 turns/beat -> phase delta per tick, exact /3 */
uint32_t con_div3_dbg(uint32_t n);               /* test hook */
uint32_t con_sin_q15_dbg(uint32_t phase);        /* test hook: Q15 sine of phase, returned as int32 bits */

#ifdef CON_DEBUG
/* Harness hook: when non-NULL after con_tick, holds the Q30 rotated y of each star. */
extern int32_t con_dbg_y[CON_MAX_STARS];
extern int32_t con_dbg_x[CON_MAX_STARS], con_dbg_z[CON_MAX_STARS];
extern int con_dbg_refract_blocked;   /* count of fires suppressed by the refractory guard */
#endif

#ifdef CON_COUNT
extern uint32_t con_cnt[5]; /* mul, alu, load, store, branch (dynamic, accumulated) */
#endif

#endif
