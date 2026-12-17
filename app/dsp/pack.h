/* SPDX-License-Identifier: MPL-2.0 */
/* The packs' shared voice (Fiber Art, the design's T8: a recorded core plus synthesized layers): a train of onsets, at a
 * free rate or a division of the tempo, each one retriggering a sample core (a pack core of the bank: sample.h
 * smp_pack) and the per-hit layers, over a held motor hum. Five blocks, each off at gain 0:
 *   core      the sample (core a, or a and b alternately), at semi semitones, through a one-pole low-pass
 *   motor     a sine and its second harmonic, its pitch wandering by a slow random walk (the train's jitter), its level
 *             following its own attack and release; optionally into the resonator (the fart engine's buzz)
 *   resonator a two-pole band-pass (state-variable, unity peak) rung by each onset and fed by the core and the noise
 *   noise     an LCG through a state-variable band-pass, a decaying burst at each onset
 *   thump     a sine with an exponential pitch drop, a decaying burst at each onset (from phase 0)
 * No kit-engine dependency: the drumline's pack models (Fiber Art), PhotoSynthesis and the fart engine use it as is.
 *
 * One core at a time per voice: a new onset cuts the sounding core, a voice needs one sample cache, and only while a
 * core sounds (pk_core_active, pk_onset_due); with no cache (c 0) or no core the layers play alone. What an onset (or
 * a core's end, or the cache taken) leaves sounding, the old core's last value and the thump's, fades out over 2 ms;
 * the new core starts at once, its transient kept (at half level, rising to full over the same 2 ms). Float,
 * fastmath.h; nothing allocated, every loop bounded by n. */
#pragma once
#include <stdint.h>
#include "sample.h"

#define PK_SR 44100.0f                    /* the output rate (synth.h SY_SR: not included, so the unit stands alone) */
#define PK_PERIOD_MIN 0.008f              /* the shortest gap between onsets, seconds */
#define PK_PERIOD_MAX 20.0f
#define PK_NDIV 8                         /* the tempo divisions (pk_train_t div 1..PK_NDIV): 1, 1/2, 1/4, 1/8, 2/3,
                                           * 1/3, 1/6, 1/12 beat (1/4 .. 1/32 notes, then their triplets) */
#define PK_NDIV_X 10                      /* and two long ones past them, div 9 and 10: 2 and 4 beats (the flash's
                                           * synced recharge, ps P2); the bands (pack_kit.h pack_band) keep PK_NDIV */
#define PK_XFADE 88                       /* the cut's fade, samples (2 ms) (not PK_FADE: synth.h's knob kind) */

typedef struct {
    float rate_hz;                        /* div 0: onsets a second */
    uint8_t div;                          /* 0: free (rate_hz); 1..PK_NDIV_X: a division of the tempo (pack_kit.h's
                                           * pack_band and PACK_DIV_N cover 1..PK_NDIV only) */
    uint8_t count;                        /* onsets, then the train stops; 0: until released (held 0) */
    uint8_t alt;                          /* 1: the onsets alternate core a and core b */
    float jitter;                         /* 0..0.5: the motor's pitch wanders by up to +-jitter; free (div 0), each gap
                                           * varies by +-jitter too (seeded); synced, the onsets stay on the grid */
    uint8_t unit;                         /* the onsets of one hit not held (a one-shot, a short step, a generator's):
                                           * the caller's (the drumline sets count to it); pk_start reads count only */
} pk_train_t;

/* A patch: what pk_start reads (it is not kept: the caller's copy may go). Gains 0..1; if they sum to more than 1
 * they are scaled to sum to 1 (the voice's output stays within +-1.5). Lengths are decays to -60 dB, seconds
 * (0.0025..1); frequencies Hz (clamped below 0.45 of the rate) */
typedef struct pk_patch {
    int8_t core_a, core_b;                /* pack cores (samples.h PKC_*), < 0: none */
    uint8_t motor_res;                    /* 1: the motor feeds the resonator too */
    float core_gain, b_gain, core_lp;     /* the core's level; core b's relative to it; its low-pass, Hz (0: open) */
    float semi;                           /* the core's pitch, semitones (-24..24) */
    pk_train_t train;
    float motor_hz, motor_gain;           /* the hum: its fundamental and level (it runs while the train runs) */
    float motor_att, motor_rel;           /* its level's rise and fall, time constants in seconds (0.006..2; 0: 10 ms,
                                           * 25 ms) */
    float res_hz, res_q, res_gain;        /* the resonator: centre, Q (0.5..60, held to a 40 ms ring), level */
    float res_kick;                       /* the onset's strike into the resonator over its usual (0..15.9: x 1 + 2
                                           * kick; 0: the usual, a ring at a level of about g / 2 = tan(pi f / SR) / 2) */
    float noise_hz, noise_bw, noise_gain, noise_len;   /* the noise burst: centre, bandwidth / centre (1/Q, 0.05..2) */
    float thump_hz, thump_drop, thump_gain, thump_len; /* the thump: end pitch (20..2000), the drop (its start is
                                                        * thump_hz * (1 + thump_drop), 0..8) */
    /* (ps P2: PhotoSynthesis' additions, each inert at 0: today's voice) */
    float swing;                          /* an alternating train swung: core b at swing x the period (the frame: a to
                                           * a) after core a, the next a a frame after that a (0: every gap the period;
                                           * coded on a log scale, 2^(k / 9) for k -62..-1: 0.0084 .. 0.926, the
                                           * nearest ninth-octave). A swung train has no motor (pk_voice_t ta): the
                                           * swing turned on while a motor sounds cuts it in a sample (a click, ps
                                           * P2r fix 1: no pack sets swing; a swung patch sets no motor) */
    float mglide_s;                       /* the motor's pitch glide: an exponential approach, time constant in seconds
                                           * (0.005..7.7, log-coded; 0: today's, ~3 ms) */
    float motor_hz0;                      /* the motor's pitch at the start (pk_start), gliding to motor_hz (0: there) */
    uint8_t lastb;                        /* 1: a counted train's last onset plays core b (< 0: silent, not core a) */
    uint8_t laststrike;                   /* 1: the resonator's strike and the thump at the last onset only */
} pk_patch_t;

/* The voice: 132 bytes, none of it padding since ps P2 (the drumline keeps it in dvoice_t's union: Task 5 asserts it fits there).
 * The patch's levels and constant coefficients are kept as 16-bit fractions to fit (q16: 65535 = 1; the decays and
 * the motor's rates as 1 - k in units of 2^-20 and k in 2^-24); the states are floats */
typedef struct {
    uint32_t rng;
    float left, per;                      /* the train: samples to the next onset; the gap at the tempo in use */
    int32_t cpos;                         /* the core: its position, fraction and step; the low-pass's state; what the */
    float cfr, cinc, lps, xold;           /* fade takes out (over xf samples) */
    union {                               /* (ps P2r: the bytes for ta, a swung train's, whose motor is off) */
        float mph;                        /* the motor: phase (turns) */
        float ta;                         /* a swung train (pk_swung): samples since core a's last onset (real: pk_render
                                           * counts it with left, an onset in a's place resets it; 0..a few frames) */
    };
    float minc, mtgt, menv;               /* the motor: step now and its target, level now */
    float rs[2], rg;                      /* the resonator: the state-variable filter's states, its g */
    float ns[2], ng, ne;                  /* the noise: states, g, the burst's envelope (0..1) */
    float tph, te;                        /* the thump: phase (turns), envelope (0..1) */
    uint16_t ga, gb, gm, gr, gn, gt;      /* levels (q16): core a, core b, motor, resonator, noise, thump */
    uint16_t jit, lpa, rk, nq, tdrop;     /* jitter (q16), the low-pass's coefficient (q16), the resonator's and the
                                           * noise's 1/Q (q14: 0..2), the thump's drop (q13: 0..8) */
    uint16_t nk, tk, tinc;                /* the noise's and the thump's decays (1 - k, 2^-20); the thump's end pitch
                                           * (Hz x 32) */
    uint16_t matt, mrel;                  /* the motor's level: its one-pole coefficients up and down (2^-24) */
    int16_t semi, mw;                     /* the core's pitch (1/256 semitone); the motor's walk (-1..1, q15) */
    uint8_t div, count, events, flags;    /* the train's division and count, onsets so far (255 at most), PKF_* */
    int8_t core_a, core_b;
    uint8_t xf, lvl;                      /* the fade left (samples); the voice's last block's peak (0..255) */
    uint8_t rkick;                        /* the resonator's strike (res_kick x 16) */
    int8_t ccore;                         /* the core sounding (core_a or core_b when it began: a patch may change them) */
    uint8_t shape, mglide;                /* PKS_*: the swing's share (log-coded), the last onset's bits; the glide
                                           * (0: today's; n: a time constant of 5 ms x 2^((n - 1) / 24)) (ps P2: in
                                           * what was the padding) */
} pk_voice_t;
_Static_assert(sizeof(pk_voice_t) <= 132, "pk_voice_t fits dvoice_t's union (ps F30: 132 B, no spare)");

enum {                                    /* pk_voice_t flags */
    PKF_ALT = 1, PKF_BNEXT = 2,           /* alternate a and b; the next onset is core b's */
    PKF_TRAIN = 4,                        /* onsets still to come */
    PKF_CORE = 8, PKF_CB = 16,            /* a core sounds; it is core b */
    PKF_END = 32,                         /* the voice has ended */
    PKF_MRES = 64,                        /* the motor feeds the resonator */
    PKF_TFADE = 128,                      /* the thump restarted under an onset's fade (it rises from half) */
};
enum {                                    /* pk_voice_t shape (the patch's swing, lastb, laststrike) */
    PKS_SWING = 63,                       /* the swing's share, n 1..62: 2^((n - 63) / 9) (0: none) */
    PKS_LASTB = 64, PKS_LASTSTRIKE = 128,
};
/* a swung train: alternating, with a swing share. Its onsets are placed from ta, the time since core a's last
 * (pack.c pk_place): core b at share x the frame after a (at least a sample), core a on the frame's line (synced:
 * the division's, from the last a; free: a frame after the last a, b's rest jittered), a place passed at once. Its
 * motor is silent: ta has the motor phase's room (the shutter's burst has no motor, ps spec §1.1) */
static inline int pk_swung(const pk_voice_t *v) { return (v->shape & PKS_SWING) && (v->flags & PKF_ALT); }

void pk_start(pk_voice_t *v, const pk_patch_t *p, float bpm, uint32_t seed);
/* the patch again on a sounding voice, in place (a knob turned while it sounds): its levels, tones, pitches and the
 * motor's target (gliding there: pk_set_motor) at once; the train's period too, the gap in progress rescaled (its
 * phase kept: no onset, no restart; synced to synced, the grid kept instead: the gap's rest on the new division's
 * lines); the alternation (a or a, b); the core sounding plays on (semi and the cores from the next onset); the count
 * and the layers' states stay. The motor's level then rises as quickly as it falls (its spin-up is
 * the hit's). The shape (swing, lastb, laststrike) and the glide's constant at once; the glide goes on from where
 * it is (motor_hz0 is the start's alone). A swung train (pk_swung) instead: its next onset placed again from the
 * time since core a (pk_place: b at the new share of the new frame after a, a on its line; passed, at once: left 0,
 * or its carry if due by under a sample); the swing off with b next, b on the even train's place (a period after a;
 * synced, the first line). A tempo change that reaches the voice here first is not kept in beats (ta and left as they
 * are, placed on the new frame; the even train likewise): only pk_render's is. Cold: a few hundred instructions,
 * once a knob's change */
void pk_update(pk_voice_t *v, const pk_patch_t *p, float bpm);
/* adds n samples of the voice to out[] (mono); c: the voice's sample cache (0: none, the layers alone); bpm: the tempo
 * now (a change applies at once, the gap in progress rescaled: synced, in beats, a swung train's ta with it); held:
 * the key is down (a count 0 train stops when it is not). Returns 0 once the voice has ended (every layer silent, no
 * onset to come) */
int pk_render(pk_voice_t *v, smp_cache_t *c, float bpm, int held, float *out, int n);
static inline int pk_core_active(const pk_voice_t *v) { return (v->flags & PKF_CORE) != 0; }
/* an onset falls within the next n samples (a core may start: the caller offers the voice a cache for that render) */
static inline int pk_onset_due(const pk_voice_t *v, int n)
{
    return (v->flags & PKF_TRAIN) && v->left <= (float)(n - 1);
}
/* a held train that alternates (count 0: the knitting needles' pair, the shutter's burst since ps P4) let go: it ends
 * on a whole pair (no onset yet: the pair; core b's to come: that one more), else where it is. Call it at the
 * release, before the render */
static inline void pk_finish_pair(pk_voice_t *v)
{
    if ((v->flags & (PKF_TRAIN | PKF_ALT)) != (PKF_TRAIN | PKF_ALT) || v->count)
        return;
    if (!v->events)
        v->count = 2;
    else if (v->flags & PKF_BNEXT)
        v->count = (uint8_t)(v->events < 255 ? v->events + 1 : 255);
}
/* a running train let go (the roll rewind's release: drumline_release, never a choke, panic or kit change): its next
 * onset is its last (lastb: core b's, the zip), within 5 ms. No train running, or none of its onsets yet (a tap: its
 * one onset, no b): nothing. Call it at the release, before the render. Cold */
void pk_release_last(pk_voice_t *v);
/* the motor's pitch and level now (the fart engine's sweep: call it once a block; the pitch glides there over ~3 ms,
 * the level follows the motor's attack and release). The level is not normalised with the patch's: the caller keeps
 * the voice's levels summing to 1 at most */
void pk_set_motor(pk_voice_t *v, float hz, float gain);
/* a patch transposed by semi semitones (a hit's pitch: the drumline's pk_patch_of): the core's pitch, the motor's
 * target and its start pitch (motor_hz0; 0 stays 0) */
void pk_transpose(pk_patch_t *p, float semi);
/* the gap between onsets, seconds: free 1 / rate_hz; synced 60 / bpm x the division's beats; PK_PERIOD_MIN..MAX */
float pk_period_s(const pk_train_t *t, float bpm);

/* what a picture shows: phase 0..255 through the gap to the next onset; onsets so far; the last block's level 0..255
 * (this voice's alone); PKV_* */
typedef struct pk_view { uint8_t phase, events, level, flags; } pk_view_t;
enum { PKV_TRAIN = 1, PKV_CORE = 2, PKV_B = 4, PKV_END = 8 };   /* train running; a core sounds; it is core b; ended */
void pk_view(const pk_voice_t *v, pk_view_t *o);
