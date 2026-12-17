/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 drumline: the kit engine, a drum synth with eleven keys on the black keys, each a model
 * instance with the model's own four knobs, random, pan, volume and a play mode, its own envelope
 * (attack, hold, decay, lag) and its own filter (low-pass, high-pass or band-pass, cutoff, resonance,
 * the envelope's reach, drive) (synth.h TP_DRUM(key, DP_*)). Eleven models (DP_MODEL, DM_*): kick, snare,
 * hat, clap, shaker, tambourine, string, conga, tom, fm, sample. Ten are analytic (sines with pitch
 * envelopes, filtered noise bursts, six-square metal, a Karplus-Strong string, 2-op FM), the eleventh plays
 * a sample of the bank (dsp/sample.h). Up to NDVOICE keys at once. The track's TP_A..TP_R are the kit's
 * envelope: lag (a delay before every hit, 0..60 ms), attack (a fade-in, 0..100 ms), random (every model's
 * knobs vary per hit, the kick's pitch excepted), length (0.25x .. 4x the model's length, 64 = 1x): neutral
 * is 0 / 0 / 0 / 64. Float, fastmath.h. */
#pragma once
#include <stdint.h>
#include "synth.h"
#include "sample.h"
#include "packs.h"                   /* MOD_FIBER, MOD_PHOTO, FIBER_LIVE, PHOTO_LIVE: the build's packs (gen_packs.py) */

#define DL_NSOUND 11                 /* keys: the black keys, a model instance each */
#define NDVOICE 8
/* the ten models and each one's four knobs (what each does: drumline.c start()):
 *   kick       pitch  length  punch   tone
 *   snare      pitch  length  wires   punch
 *   hat        pitch  length  metal   focus     (metal: noise left, the six squares and their ring-mod
 *                                              right; focus: the high-passed shimmer left, a bandpass right)
 *   clap       tone   length  spread  tail
 *   shaker     color  length  swell   return    (swell: the fade-in; return: how soon the shake comes back)
 *   tambourine tone   length  jingle  hiss      (jingle: the metal partials; hiss: the noise)
 *   string     pitch  length  bright  pluck     (bright: the loop's damping; pluck: the strike)
 *   conga      pitch  length  slide   drive
 *   tom        pitch  length  sweep   rate
 *   fm         pitch  length  mod     feedback
 *   sample     sample pitch   start   reverse   (a sample of the bank; pitch +-24 semitones about its own
 *                                              rate; start 0..99 % of it; reverse: from its end back to the
 *                                              start. Its length is the sample's, or the key's decay)
 * DM_HIHAT is the hat, DM_TAMB the tambourine, DM_RESO the string. DM_DEFAULT[m] = the model's knobs on
 * its key of the default kit (the low tom's for the tom; the tambourine and the sample, not in the kit,
 * their own). */
enum { DM_KICK, DM_SNARE, DM_HIHAT, DM_CLAP, DM_SHAKER, DM_TAMB, DM_RESO, DM_CONGA, DM_TOM, DM_FM, DM_SAMPLE,
       /* the x models, after Omodaka9375's MACHINEDRUM (MIT, a Web Audio drum machine): its eight engines, seven
        * knobs each (its PITCH, DECAY, TONE and SWEEP, then NOISE, FM and DRIVE on the second page); and clang,
        * digisophie's Sophie core (MIT: dsp/digisophie.c), eight knobs; sophie, Sophie's own voice (Matt Estela,
        * MIT; after SPH-16's port), its seven models on one knob */
       DM_XKICK, DM_XSNARE, DM_XHAT, DM_XCLAP, DM_XTOM, DM_XRIM, DM_XFM, DM_XNOISE, DM_CLANG, DM_SOPHIE,
       /* the 909 models (2026-10-30): 9W9's TR-909 circuits (athousanddetails, GPL-3.0-only: dsp/d909.c), each hit in
        * one of the kits' shared N909 voice slots (drumline.c d9_slot) */
       DM_909KICK, DM_909SNARE, DM_909TOM, DM_909RIM, DM_909CLAP,
       /* the 909 cymbals (2026-10-31): 9W9's sampler on ER-99's hat, ride and crash, the samples in the resource
        * region (fm1-base device/res.c: written after an update; silent until then) */
       DM_909CH, DM_909OH, DM_909RIDE, DM_909CRASH,
       NDM };                                        /* (saved by number: a new model goes last; development builds
                                                      * had 21 more, 11..31: project.c keys_fix) */
/* the themed packs' models (docs/superpowers/specs/2026-11-03-themed-sound-packs-design.md): numbers of their own past
 * a gap, never renumbered (a model is a stored byte, DP_MODEL): 64..67 Fiber Art, 68..71 PhotoSynthesis (ps P1; the
 * spec 2026-11-17-photosynthesis-pack-design.md); 72 the fart engine's kit form is reserved. Every table indexed by
 * model is NDM_ROWS long and read through dm_row: the core models' rows, then Fiber Art's four (a build that carries it),
 * then PhotoSynthesis' four (one that carries it: BeatNick's at NDM..NDM+3, no Fiber Art there) */
enum { DM_PACK0 = 64, DM_SEW = 64, DM_SCISSORS, DM_PUNCH, DM_KNIT, DM_FIBER_END /* 68 */ };
enum { DM_SHUTTER = 68, DM_FLASH, DM_ADVANCE, DM_REWIND, DM_PHOTO_END /* 72 */ };
#define NDM_ROWS (NDM + 4 * MOD_FIBER + 4 * MOD_PHOTO)   /* the core models, then each pack's four the build carries */
#define DM_PHOTO_ROW (NDM + 4 * MOD_FIBER)           /* PhotoSynthesis' first row (a build that carries it) */
#define DM_IS_FIBER(m) ((m) >= DM_PACK0 && (m) < DM_FIBER_END)
#define DM_IS_PHOTO(m) ((m) >= DM_SHUTTER && (m) < DM_PHOTO_END)
#define DM_IS_PACK(m) ((m) >= DM_PACK0 && (m) < DM_PHOTO_END)   /* (any pack's number, built or not) */
/* a pack's model this build plays: the pack built and offered (each pack its own flag, Fiber F8). 0 for every number in
 * a build without a live pack: the pack code there is unreachable and the linker drops it */
#define DM_FIBER_ON(m) (MOD_FIBER && FIBER_LIVE && DM_IS_FIBER(m))
#define DM_PHOTO_ON(m) (MOD_PHOTO && PHOTO_LIVE && DM_IS_PHOTO(m))
#define DM_PACK_ON(m) (DM_FIBER_ON(m) || DM_PHOTO_ON(m))
#define PACK_LIVE ((MOD_FIBER && FIBER_LIVE) || (MOD_PHOTO && PHOTO_LIVE))   /* a pack offered (#if: the pack glue) */
#define DM_RESERVED_END 73                           /* (64..72: kept as stored on a load, project.c keys_fix) */
/* a model number's table row: the core models their own, a pack's in a build that carries it with it offered
 * (FIBER_LIVE, PHOTO_LIVE); -1 for every other number (a hole, a pack not built or not live: it plays silent and
 * shows "-") */
static inline int dm_row(int m)
{
    if (m >= 0 && m < NDM)
        return m;
    if (MOD_FIBER && FIBER_LIVE && DM_IS_FIBER(m))
        return NDM + m - DM_PACK0;
    if (MOD_PHOTO && PHOTO_LIVE && DM_IS_PHOTO(m))
        return DM_PHOTO_ROW + m - DM_SHUTTER;
    return -1;
}
#define DM_LAST_OFFERED (MOD_PHOTO && PHOTO_LIVE ? DM_PHOTO_END - 1 : MOD_FIBER && FIBER_LIVE ? DM_FIBER_END - 1 : NDM - 1)
                                                     /* (the model knob's scale: 0..this) */
int dm_step(int m, int d);                           /* d models on from m, over the holes (0..NDM-1, then 64..67 and
                                                      * 68..71 when offered); it stops at either end; a hole steps onto
                                                      * a model */
#define NDM_OFFERED (NDM + 4 * (MOD_FIBER && FIBER_LIVE) + 4 * (MOD_PHOTO && PHOTO_LIVE))   /* the models the knob
                                                      * offers (their offered places 0..this-1) */
int dm_from_cc(int v);                               /* a MIDI CC (0..127) on the model knob: spread evenly over the
                                                      * offered models in their order, never a hole (no jump from the
                                                      * 909 crash across the gap to 64, nor over a pack not offered);
                                                      * none offered, today's 0..NDM-1 */
static inline int dm_to_cc(int m)                    /* (its inverse: the CC value a model sits at; a hole: the model
                                                      * below it's) */
{
    int r = dm_row(dm_step(m, 0));
    if (MOD_FIBER && !FIBER_LIVE && MOD_PHOTO && PHOTO_LIVE && r >= NDM)
        r -= 4;                                      /* (its place among the offered: Fiber Art's rows not offered) */
    return (r * 127 + (NDM_OFFERED - 1) / 2) / (NDM_OFFERED - 1);
}
#define DM_ISX(m) ((m) >= DM_XKICK && (m) <= DM_XNOISE)
#define DM_IS909(m) ((m) >= DM_909KICK && (m) <= DM_909CRASH)
#define N909 8                                       /* 909 hits sounding at once, every kit together (a ninth takes
                                                      * the oldest's slot) */
extern const char *const DM9_SHAPE_N[7];             /* a 909 model's shape (its 9W9 distortion): diode .. crush */
extern const char *const DM9_SIZE_N[3];              /* the 909 tom's size: low mid high */
extern const char *const DM_NAME[NDM_ROWS];
extern const char *const DM_KNOB[NDM_ROWS][4];
extern const uint8_t DM_DEFAULT[NDM_ROWS][4];
/* a model with eight knobs has its second four on the key's second Engine page (synth.h TP_DRUMX); a model with
 * four (all of them, now) has 0 there */
extern const char *const DM_KNOB2[NDM_ROWS][4];
extern const uint8_t DM_DEFAULT2[NDM_ROWS][4];
extern const uint8_t DM_NKNOB[NDM_ROWS];
extern const char *const SPH_MODEL_N[7];             /* sophie's MODEL (its knob 5): fuse .. boom, kick */
extern const char *const CLANG_MODEL_N[4];           /* clang's: fuse boom pipe shard (digisophie's order) */               /* each model's knobs (4; up to 8) */
static inline int dm_knobs(int m) { return dm_row(m) >= 0 ? DM_NKNOB[dm_row(m)] : 4; }   /* (m: a model number) */
/* play modes: one-shot, gated (while the key / step is held), loop, choke groups 1..3 (one-shots that cut
 * each other within the group) */
enum { PM_ONESHOT, PM_GATED, PM_LOOP, PM_CHOKE1, PM_CHOKE2, PM_CHOKE3, NPM };
extern const char *const PM_NAME[NPM];
extern const char *const DL_SOUND_NAME[DL_NSOUND];     /* the default kit's key names: "kick", "snare", "hat", "open", ... */
extern const uint8_t DL_DEFAULT_KIT[DL_NSOUND][DP_N];  /* DP_* of each key of a new drum track */

typedef struct drumline drumline_t;
#define DRUMLINE_BYTES 2560                            /* 8 voices (each with its key's envelope and filter state),
                                                        * four sample windows (80 B each), the dynamic filter (the
                                                        * strings' lines and the 909 slots: drumline.c, every kit's) */

void drumline_init(drumline_t *d, const uint8_t *par);  /* par: the track's par[] (reads TP_DRUM0.., TP_A..TP_R at a hit,
                                                         * TP_SEND* each chunk) */
/* a hit: the key's model with its knobs as they are now (plus the random variations), vel 1..127, pitch_semi
 * added to the model's pitch (the fm model: steps), short_gate (DL_HIT_*: bit 0 caps the length at 60 ms, a short step),
 * long_tail x4 (the punch-in). A key retriggers its own voice; a choke-group key fades the group's others
 * (5 ms). Gated and loop modes hold the voice until drumline_release(sound). The key's envelope times and
 * lag are read at the hit; its filter and drive every chunk (a knob turned on a long sound is heard). */
void drumline_hit(drumline_t *d, int sound, int vel, int pitch_semi, int short_gate, int long_tail);
#define DL_HIT_SHORT 1                                 /* short_gate's bits: a short step (the chop throw) */
#define DL_HIT_GEN 2                                   /* a generator's hit (seq.h SEQ_SG_GEN): a pack's held model
                                                        * plays one unit (Fiber Art F21: one stitch, one snip, a click
                                                        * or a click-clack); the other models as any hit */
void drumline_release(drumline_t *d, int sound);       /* the key / step ends: gated and loop modes stop */
/* a key's model knob (1..8: TP_DRUM DP_K1..K4, TP_DRUMX) was written, by its knob or a step's lock: that key's sounding
 * pack voice follows it from the next render (no restart); any other parameter, nothing. From the audio context */
void drumline_knob(drumline_t *d, int param);
void drumline_choke(drumline_t *d);
#if MOD_SONG
/* a kit's sound changing under its ringing hits (a machine scene's kit landing at its line, engine.c stage_land):
 * keys (DL_NSOUND x DP_N bytes from TP_DRUM0) are the old kit's; every voice on now reads its gains and filter from
 * them until a new hit takes it, and chokes (5 ms): no ringing hit reads the new keys */
void drumline_hold_keys(drumline_t *d, const uint8_t *keys);
#ifdef PLAT_HOST
int drumline_host_held(const drumline_t *d);   /* the voices held on old keys, a bit each (tests) */
#endif
#endif
/* the song's tempo (engine.c, beside synth_tempo), 20..400 BPM: one for every kit (the pack models' beat-synced rates) */
void drumline_tempo(float bpm);
/* the dynamic filter (synth.h FT_DYNAMIC on a drum track): the Filter page's knobs = low cut (12 dB, 20 Hz ..
 * 2 kHz, 0 = off), compression (one knob: threshold, ratio and make-up together), drive (tanh-shaped, 1..16x),
 * hi cut (12 dB, 300 Hz .. 20 kHz, 127 = off); any other type = off. It runs on the track's dry L/R after the
 * keys are summed; the sends are taken before it. Call it from the audio context when a knob changes (a few
 * exps; nothing to do per block). */
void drumline_filter(drumline_t *d, int type, int locut, int comp, int drive, int hicut);
/* render n frames: dry L/R (through the dynamic filter when on) and sends (the track's TP_SEND*), added into
 * the buffers. Stack: about 400 bytes (three 32-sample sub-block buffers) */
void drumline_render(drumline_t *d, float *l, float *r, float *s1, float *s2, uint32_t n);
int drumline_sounding(const drumline_t *d);
int drumline_voices(const drumline_t *d);              /* the voices sounding (the engine's core split) */
/* the pack voice of key `sound` as a picture shows it (pack.h pk_view: the voice's phase, onsets, level, PKV_*); no
 * pack voice sounding there: zeros and PKV_END. (pack.h is not included here: its names stay out of synth.c) */
struct pk_view;
void drumline_pk_view(const drumline_t *d, int sound, struct pk_view *o);
extern volatile uint8_t drumline_hitv[DL_NSOUND];      /* the last hit of each sound, 255 = full (UI lets it fall) */
#ifdef PLAT_HOST
float drumline_tempo_now(void);                        /* (the tempo drumline_tempo holds: its tests) */
extern uint32_t (*drumline_host_clock)(void);    /* the simulator's profiler: each key's time rendering [0] and starting */
extern uint32_t drumline_host_cost[DL_NSOUND][2];   /* [1] its hits, in the clock's units (app/host.c LOOM_WORK) */
#endif
