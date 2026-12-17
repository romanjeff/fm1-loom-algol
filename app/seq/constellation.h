/* SPDX-License-Identifier: GPL-3.0-only */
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

#define CON_MAX_STARS 16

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

/* Per-track engine state. Payload for 16 stars: 3*4 + 4 + 16 + 2 = 34 bytes (36 with padding). */
typedef struct {
    uint32_t ph[3];                /* rot_x, rot_y, rot_z accumulators (turns, wrap) */
#if CON_PHASE_FRAC
    uint16_t fr[3];                /* fractional phase bits */
#endif
    uint32_t rng;                  /* xorshift32 state, never 0 */
    uint8_t age[CON_MAX_STARS];    /* fire_age, saturates at 254, 255 = never fired */
    uint16_t pos;                  /* bit i set when star i is NOT armed (previous y was > 0); see CON_HYST */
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
int32_t con_sin(uint32_t ph);                     /* Q15 sine (-32768..32768) of a u32 phase, 2^32 = one turn */
void con_build_snap(uint16_t scale_mask, int root, int8_t snap[12]);
uint16_t con_dens_thr(int density_pct);          /* 0..100 percent -> threshold */
uint8_t con_gate_ticks(int gate_pct);            /* controller formula: >=100 sustain(0), else max(4,round(p*96/100)) */
#ifdef CON_TEST_HOOKS   /* host tests only (the lab's Q24 rate path and static code the tests reach) */
int32_t con_rate_to_delta(int32_t turns_per_beat_q24); /* Q24 turns/beat -> phase delta per tick, exact /3 */
uint32_t con_div3_dbg(uint32_t n);
uint32_t con_sin_q15_dbg(uint32_t phase);        /* Q15 sine of phase, returned as int32 bits */
#endif

/* ---- rates and configuration from the persisted Stars parameters (setup path: main loop or a sixteenth's boundary) ---- */
#define CON_SPIN_DEFAULT 61u           /* the log index nearest Calc III's default rates (1.4 % below them) */
#define CON_DELTA_MIN 89006u           /* 0.0125 rad/beat as a phase delta a tick: Calc III's slider floor, a per-axis clamp */
#define CON_DELTA_MAX 178956971u       /* 8 pi rad/beat (2^32 / 24 a tick): the slider ceiling, a per-axis clamp */
#define CON_DELTA_2PI 44739243u        /* 2 pi rad/beat (2^32 / 96 a tick) */

/* Spin log index 0..255 -> the phase delta a tick of the X, Y and Z rotations (2^32 = one turn). The geometric mean of
 * the rates is 0.0125 * 2^(spin/24) rad/beat at Calc III's default ratio, each axis clamped to CON_DELTA_MIN..MAX. */
void con_spin_rates(unsigned spin, int32_t rate[3]);

/* The spin clamp: the highest log index a track may use, by kind. Plan-time model values from tests/host/con_spin_model.c
 * (eight synth tracks, or three kit tracks, at the highest index stay within BUDGET_PCT 8 % of a 256-frame block at 300 BPM,
 * kits also within 2 pi rad/beat per axis, which is what binds the kit at 139). The inputs are pinned in
 * tests/fixtures/con_spin_inputs.txt.
 * [MEASURED-LATER: v0.8 plan-time model. Sources: 92 % is pop's busiest block with the look-ahead (v0.8 report), so about
 * 8 points of headroom; generator ticks run serially on core 1 inside the ahead pass; the drum-hit factor 3 is stale (new
 * drum models) and the core clock is unknown (320 or 360 MHz). Tie both numbers to engine_lookahead_most() and the device
 * profiler (plan Tasks 60, 61), re-run the model with the measured inputs and edit these two numbers.]
 * Phase 1 Task 4: the stick-figure catalogs (up to 16 stars) fire more notes a tick; the model moved the synth ceiling
 * from 165 to 142 (the kit's stays 139, bound by 2 pi rad/beat). */
#define CON_SPIN_MAX_SYNTH 142u
#define CON_SPIN_MAX_KIT 139u

typedef struct {                       /* what the persisted Stars record means to the engine (bytes only: no padding) */
    uint8_t catalog;                   /* 0..CON_NUM_CATALOGS - 1; out of range reads as 0 */
    uint8_t spin;                      /* 0..255 log index, clamped to the track kind's ceiling at use */
    uint8_t tilt;                      /* 0..127, 64 = no tilt: (tilt - 64) * 2.8125 degrees about z */
    uint8_t density;                   /* 0..100 % */
    uint8_t spread;                    /* 1..8 octaves (kit: fixed at 8) */
    uint8_t vel;                       /* 1..127 */
    uint8_t entropy;                   /* 0..100 % */
    uint8_t gate;                      /* 1..100 % of a quarter note, 100 = hold (kit: 4..99) */
    uint8_t poly;                      /* 1..16 events a tick */
    int8_t oct;                        /* -1..9 (kit: fixed at 0) */
    uint8_t root;                      /* 0..11 */
    uint8_t kit;                       /* 1: a kit track: the pitch level 0..95 is the sound, no scale snap */
    uint16_t scale_mask;               /* 12 bits, bit d = degree d above root is in the scale, 0 = chromatic */
} con_params_t;

void con_params_default(con_params_t *p);                  /* Calc III's defaults with polyphony 3 (spec decision 10), a synth track */
void con_cfg_build(con_cfg_t *c, const con_params_t *p);   /* the whole configuration; every field clamped at use */


/* ---- texts for the generator pages (UI path, total for any input) ---- */
const char *con_catalog_name(unsigned idx);   /* the catalog's name, "?" past the last */
void con_spin_text(unsigned idx, char out[12]);   /* the mean rate in rad/beat as text ("0.0125 r/b" .. "19.76 r/b"); idx clamped to 255 */
int con_tilt_deg(unsigned v);                 /* tilt 0..127 (64 = none) as whole degrees about z, -180 .. 177; v clamped to 127 */


/* The plot's view of an ISR snapshot (ph = con_state_t.ph, age = con_state_t.age): each star's rotated unit vector in
 * Q15 (x: velocity, y: the firing plane, z: pitch height) from the same rotation code as con_tick, and its fire age.
 * Stars past n_stars read zero. Main loop; the tilt is added here. */
typedef struct { int16_t x, y, z; uint8_t age; } con_view_t;
void con_view(const con_cfg_t *c, const uint32_t ph[3], const uint8_t age[CON_MAX_STARS], con_view_t out[CON_MAX_STARS]);

/* The Stars picture's perspective of a view (spec S1, the mockup's option C): a star at screen (x, y) about the centre
 * (cx, cy) at scale r pixels, x = 1.25 r v.x, y = -0.95 r v.y + 0.42 r v.z (the plane y = 0 seen from above and in front);
 * up: above the plane (v.y > 0); flash: 255 at the fire, down 8 a tick, 0 from age 32 (and for 255, never fired): a third of a
 * beat at 96 PPQN, so it shows for some frames at any tempo.
 * Stars from n on are left alone. Main loop. */
typedef struct { int16_t x, y; uint8_t up, flash; } con_px_t;
void con_project(const con_view_t v[CON_MAX_STARS], int n, int cx, int cy, int r, con_px_t out[CON_MAX_STARS]);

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
