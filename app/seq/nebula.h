/* SPDX-License-Identifier: GPL-3.0-only */
/* Fixed-point Nebula engine (port of Calc III's NebulaEngine, profile docs/superpowers/specs/2026-11-04-nebula-profile.md).
 *
 * A cloud of up to NEB_MAX particles, each turning on one axis at its own rate around a shared base speed. A particle plays
 * a note when its orbit crosses the plane going up (cos rising through 0: the phase passes 3/4 turn), through Calc III's
 * per-tick density hash. Stateless firing: one shared accumulator A (u32 with a u16 fraction) is the base phase, and
 * particle i's phase is (phi_i << 16) + k_i * A (mod 2^32, 2^32 = one turn), k_i = K + sigma * g_i its rate factor in Q16.
 * The particle constants are a ROM catalog baked from Calc III (tools/nebula/bake_catalog.py: neb_tables.c). The pitch is
 * fixed per particle (cos(theta - phi) at the crossing), the velocity is the catalog's with a +-10 % twinkle, the note
 * length follows Calc III's log curve mapped onto 4 ticks .. 4 beats.
 *
 * C99, int32/uint32 only: no float, no double, no libm, no malloc, no 64-bit arithmetic. Right shifts of negative signed
 * values are arithmetic (as constellation.h). Player-agnostic: no player number here. */
#ifndef NEBULA_H
#define NEBULA_H

#include <stdint.h>

#define NEB_MAX 64
#define NEB_K 65536u                  /* k = 1.0 in Q16 */
#define NEB_RATE_N 128                /* speed indices 0..127: 0.0003 * 2^(idx / 13) rad/tick */
#define NEB_RATE_DEF 35               /* about 0.00194 rad/tick, 1.1 % below Calc III's default 0.001962 */
#define NEB_POLY 4                    /* most events a tick, index order (Calc III's polyphony cap); cfg.poly <= it */
#define NEB_SNAP_B 46                 /* seq_neb_snap: A (LE 4), ages 32, nofl 8, drone vel 1, drone on 1 (seq.h asserts) */
#define NEB_NCHORD 15
#define NEB_TWINKLE_PCT 10            /* the velocity twinkle, +- percent (Calc III's default entropy 0.1) */
#define NEB_GATE_MIN 4                /* the note length at the fast end, ticks */
#define NEB_GATE_MAX 384              /* at the slow end: 4 beats (owner decision 3) */
/* The speed cap: at most about 3 expected fires a block at 300 BPM. The effective index is the largest whose
 * (dA >> 8) <= NEB_CAP_Q8 / (n * density%), compared in that divided form (the product overflows u32).
 * [MEASURED-LATER: tied to tools/perf_read.py on the unit, as CON_SPIN_MAX is.] */
#define NEB_CAP_Q8 1806332000u

/* NEB_PITCH_EXACT 1 recomputes the pitch height at the crossing tick with two con_sin (Calc III's jitter at high speed);
 * 0 (the default) uses the catalog's fixed cos(theta - phi), equal to Calc III at the default speeds. */
#ifndef NEB_PITCH_EXACT
#define NEB_PITCH_EXACT 0
#endif

extern const int8_t neb_chords[NEB_NCHORD][4];   /* Calc III's CHORD_SHAPES (models/orbiter.py:69-85), in order */
extern const uint8_t neb_chord_n[NEB_NCHORD];    /* voices 1..4 */
extern const char *const neb_chord_name[NEB_NCHORD];   /* "Degree" .. "I-III-V-VIII" */

/* A ROM particle: phi (u16 turns), g (the rate deviate, Q13), zn (cos(theta - phi), Q14), theta (u8 turns),
 * v0 (round(2 * 127 * w)), r (r / 0.6 * 255, the picture's radius). */
typedef struct { uint16_t phi; int16_t g, zn; uint8_t theta, v0, r, pad; } neb_row_t;   /* 10 B */
extern const neb_row_t neb_cat[NEB_MAX];
extern const uint32_t neb_rate_m[13];            /* round(205069.6 * 2^(j / 13)): 0.0003 rad/tick in 2^32-turn units */

/* What the persisted Nebula record and the track mean to the engine. drone_n: the drone's voices; vcap: the track's voice cap. */
typedef struct { uint8_t n, rate, sigma_pct, dens, octs; int8_t oct; uint8_t root, trk; uint16_t scale_mask;
                 uint8_t drone_n, vcap; } neb_params_t;
/* The compiled configuration (setup path): dA the base advance a tick (Q16 of A), dens_thr (con_dens_thr), sig the
 * spread in Q16 (0.5 = 32768), snap (con_build_snap), n particles, base note (12 * shown octave: -12 .. 108, as Stars), span = 12 * octaves - 1, ofs the catalog
 * row of particle 0 (8 * track), idx_eff the capped speed index, poly the most events a tick. */
typedef struct { uint32_t dA; uint16_t dens_thr, sig; int8_t snap[12]; uint8_t n; int8_t base; uint8_t span, ofs, idx_eff, poly; } neb_cfg_t;
typedef char neb_cfg_size_check[sizeof(neb_cfg_t) == 28 ? 1 : -1];   /* 26 B of fields: the 88 B rule counts 28 */
/* Per-track state: A and its fraction, 4-bit ages (two a byte, particle 2j in the low nibble of age[j]; 4-tick units,
 * 15 = old or never), nofl (the caller's: bit i, particle i's latest crossing made no note). */
typedef struct { uint32_t A; uint16_t af; uint8_t pad[2]; uint8_t age[NEB_MAX / 2]; uint32_t nofl[2]; } neb_state_t;
/* an event: the particle, its pitch and velocity. No gate: the player takes neb_gate(idx_eff, neb_k(c, ofs + i)) when the note
 * sounds (a queued note sounds with the cfg in force then: seq.c gen_neb_play), so the tick does not compute it */
typedef struct { uint8_t i, pitch, vel, pad; } neb_event_t;

uint32_t neb_rate_q16(unsigned idx);                       /* dA for idx 0..127 (clamped) */
unsigned neb_rate_cap(unsigned idx, int n, int dens);      /* the effective index */
int neb_log2_q8(uint32_t x);                               /* floor(256 * log2 x), x >= 1 (0 reads as 1) */
uint16_t neb_gate(unsigned idx_eff, uint32_t k);           /* the note length in ticks, NEB_GATE_MIN..MAX */
uint32_t neb_k(const neb_cfg_t *c, int row);               /* k_i for catalog row `row` */
void neb_cfg_build(neb_cfg_t *c, const neb_params_t *p);
void neb_reset(neb_state_t *s);
/* one tick at song tick `tick`: fills out[0..NEB_POLY) in index order, sets crossed[] (bit i: particle i crossed and
 * passed the gate, with or without an event), ages in 4-tick units (age 15 = old), returns the event count */
int neb_tick(neb_state_t *s, const neb_cfg_t *c, uint32_t tick, uint32_t *rng, neb_event_t out[NEB_POLY], uint32_t crossed[2]);
void neb_speed_text(unsigned idx, char out[12]);           /* rad/beat, as Stars' spin text ("0.0288 r/b" .. "25.13 r/b") */
int neb_base(int oct);                                     /* the base note of a shown octave -1..9 (Stars' rule: 12 * oct) */
/* The drone chord (Task 10): neb_chords[chord], each inversion step (inversions past voices - 1 are ignored) moves element 0 up an
 * octave and re-sorts, root = neb_base(oct) + key_root + degree (the degree counts from the key root, owner
 * decision 4, not from C as Calc III), each voice clamped to 0..127 and snapped (snap: con_build_snap's, as the particles').
 * Fills out[0..n) low to high and returns n, the chord's voices (1..4). Setup path. Preconditions (the record codec's ranges,
 * not checked here): chord 0..NEB_NCHORD - 1, degree and key_root 0..11, inv >= 0. */
int neb_drone_notes(int oct, int chord, int degree, int inv, int key_root, const int8_t snap[12], uint8_t out[4]);

/* The picture (Task 12, the owner's B1; main loop, cold). Particle i's point: x = r sin(ph) cos(az), y = r sin(ph) sin(az),
 * z = r cos(ph) with ph = (phi << 16) + k A and az = (theta << 24) + k A (z rises through 0 where it plays), seen as Stars' tilted
 * plane from above and in front: screen x = cx + 1.25 s x, y = cy - 0.95 s z + 0.42 s y (s the scale in pixels, r the
 * catalog's rn / 255). neb_proj: one point of a path (rn, ph, az: the orbit drawing too); returns z in Q15. */
int32_t neb_proj(unsigned rn, uint32_t ph, uint32_t az, int cx, int cy, int s, int16_t xy[2]);
/* each of the first c->n particles (not the stale ones past a COUNT decrease) from a seq_neb_snap copy: its point, up (above the
 * plane), shade (the dot's opacity: 0.7 w + 0.15 of the velocity weight w = v0 / 254 above the plane, half below) and flash (255
 * at the fire, 32 less each age step, 0 from age 8 = 32 ticks, and 0 for a crossing that made no note: nofl). Returns the count */
typedef struct { int16_t x, y; uint8_t shade, flash, up, pad; } neb_px_t;
int neb_view(const neb_cfg_t *c, const uint8_t snap[NEB_SNAP_B], int cx, int cy, int s, neb_px_t out[NEB_MAX]);
/* the drone halo's radius: rmax x level / 100 (the snapshot's drone velocity is the level, F14); 0 when the drone is off or
 * silent (dr_on 0: muted, hushed; stopped: the UI's rest pose). With the pulse on (1..5) it breathes from the song tick n: full
 * at each re-attack tick (n % period == 0, period 24 << (5 - pulse), as the drone's) and a third smaller by the period's end */
int neb_halo(int rmax, const uint8_t snap[NEB_SNAP_B], unsigned pulse, uint32_t n);

/* Calc III's density gate (physics_constants.py density_gate_threshold): a particle on tick `tick` passes iff
 * ((i * 2654435761 ^ tick * 2246822519) & 0xFFFF) <= thr, thr = con_dens_thr(density) (65535: no gate). */
static inline int neb_hash_pass(unsigned i, uint32_t tick, uint16_t thr)
{
    return (((uint32_t)i * 2654435761u ^ tick * 2246822519u) & 0xFFFFu) <= thr;
}

/* particle i's age (4-tick units, 15 = old) */
static inline unsigned neb_age(const uint8_t age[NEB_MAX / 2], unsigned i)
{
    return (age[i >> 1] >> ((i & 1u) << 2)) & 15u;
}

#endif
