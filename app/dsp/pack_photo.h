/* SPDX-License-Identifier: MPL-2.0 */
/* PhotoSynthesis' models (drumline.h DM_SHUTTER .. DM_REWIND, the themed packs' 68..71; the ps spec
 * 2026-11-17-photosynthesis-pack-design.md) as patches of the packs' shared voice (pack.h), as Fiber Art's
 * (pack_fiber.h). The shutter (68) and the flash (69) since the ps plan's Task 4, the film advance (70) and the roll
 * rewind (71) since its Task 5. No pack.h here, the patch by its tag. Cold (tools/size_fns.py COLD); every build compiles them (a build without the
 * pack never calls them: pack_kit.h, the linker drops them). */
#pragma once
#include <stdint.h>

/* the recipes' measured constants (the samples appendix, 2026-11-17-photosynthesis-samples.md section 3, P3b; the ledger's
 * ruling on measured timings: defaults, tuned by ear at checkpoint 3) */
#define PS_MECH_S 0.040f                  /* the focal plane's mirror and curtain time before the exposure (khenshom
                                           * 516489: 59.5 ms onset to onset at 1/60, 42.8 ms past the 16.7 ms) */
#define PS_LEAF_B 0.45f                   /* the leaf shutter's close against its open (jgrzinich 170139, Electro 35:
                                           * ~7 dB under) */
#define PS_LEAF_L 0.6f                    /* the leaf's tick and blade ring against the focal plane's (its close then ~7 dB
                                           * under its open as heard, the layers too: ps P4 fix 1) */
#define PS_FP_B 2.0f                      /* the focal plane's close against its open (khenshom 516489, the cores' own
                                           * take: the close's peak 7.0 dB over the open's; prep normalises both cores) */
#define PS_WHINE0 0.40f                   /* the flash's whine starts at this share of its ready pitch (148267 0.40x,
                                           * 125326 0.43x) */
/* (#ifndef, here and in pack_photo.c: tools/render_photo.sh builds its checkpoint-3 A/B renders on the host with another
 * value, -D; a firmware build never defines one, so its code is this file's) */
#ifndef PS_PRE_S
#define PS_PRE_S 0.24f                    /* the flash's silence between the pop and the whine (125326: 160-320 ms) */
#endif
#ifndef PS_CLACK_S
#define PS_CLACK_S 0.064f                 /* the advance's clack (the cock) after its last click (170139, the Spotmatic:
                                           * the clack 64 ms after the 14th click; whether its 1413.5 ms event is a 15th
                                           * click, 15 ms before the clack, is checkpoint 3's question: one constant) */
#endif
#define PS_ADV_RAMP 0.2f                  /* the hand's throw: its gaps ramp across it, the first 1 +- this of 1 / rate, the
                                           * last 1 -+ (a throw speeding up or slowing down, the hit's draw: XE-7 up, FM,
                                           * XG-1 down, the samples doc 3.3) */
#define PS_ADV_JIT 0.15f                  /* and each gap +-15 % about the ramp (the doc's "~15 % jitter", by eye 10-20 %) */
#ifndef PS_ADV_END
#define PS_ADV_END 1.6f                   /* the hand's first and last click gaps this x 1 / rate, the middle's scaled so the
                                           * throw's mean gap stays 1 / rate (0.8 at least: a short throw's ends less long):
                                           * 170139's 48.5 and 44 ms against its ~28 ms mean (1.70, 1.54; ps P5 fix 1).
                                           * 1.0: the plain ramp. Checkpoint 3's ear decides */
#endif
#define PS_NBAND 12                       /* the shutter's speeds: 1/1000 .. 1 s in stops (11), then B */
#define PS_BULB (PS_NBAND - 1)

/* what a photo recipe reads past its knobs (the drumline's: drumline.c pk_patch_of): the tempo (a synced train's
 * length in seconds), the time since the hit (the flash's whine after its silence), the hit's velocity (vel 100: the
 * knobs' sound; the ps spec section 2) and whether the key is held (the shutter's burst, its bulb) */
typedef struct photo_cx { float bpm, t; uint8_t vel, held; } photo_cx_t;

struct pk_patch;
/* the model's patch from its knobs k[0..7] (0..1, raw: page 1, then page 2), rnd, the hit's random draw (-1..1), and
 * cx (0: 120 BPM, at the hit, vel 100, not held): pack_fiber.h fiber_patch's contract, plus cx.
 *   shutter  a pair: core a the open, b the close, mech + exposure apart (the leaf: the exposure, >= PK_PERIOD_MIN);
 *            count 2. Held: the motor-drive burst (count 0, swung: a frame at the drive, the pair's gap its share);
 *            held on B: the bulb (one pair, open: the close at the release, drumline.c, or at 20 s). Never a motor
 *   flash    the pop, then (whine > 0) a silent last onset at the recharge's end, the whine (the motor) gliding up
 *            from PS_WHINE0 of its pitch over the gap after photo_pre_s; until then (cx->t, within half a sample) a
 *            motor at -90 dB, its glide at its slowest. whine 0: the flashbulb, one onset: the pop low, a fizz and a glass tink
 *   advance  one throw (count = unit = the clicks + 1, held or not: loop mode repeats it): the ratchet's clicks, the last
 *            onset the clack (lastb, core b) with the tink and the thump (laststrike). Free, its gaps are the drumline's
 *            (drumline.c photo_adv, photo_adv_gap: the ramp, the jitter, the long ends, the clack's PS_CLACK_S); synced
 *            too (a free train: the throw spans the division, its clack on the span's line)
 *   rewind   held (count 0, unit 1: the drumline's unit hit, one half-turn, lastb cleared there): the crank's train; the
 *            release > 0 makes the last onset the zip (lastb, core b: drumline_release's pk_release_last). The rasp
 *            tied to the gap while held (cx->held), 120 ms at most not held (a tap; let go, the zip's: drumline_release
 *            takes the patch again) */
void photo_patch(int model, const float k[8], float rnd, const photo_cx_t *cx, struct pk_patch *out);
/* knob k's (0..7) text at value v when the model's own (the shutter's speed "1/250", "B", its drive "5fps" or "1/16";
 * the flash's whine "bulb", its recharge "1.2s" or "1/4"); 0: the knob's usual text. key: the key's DP_* bytes, x its
 * second page's four (TP_DRUMX: the syncs) */
const char *photo_knob_text(int model, int k, int v, const uint8_t *key, const uint8_t *x);
/* the advance's gap after its onset e (1 .. count: the onset about to fire) in seconds, from its key's knobs as they
 * are (key its DP_* bytes, x its second page's: the rate, the winder, the sync), the hit's draw h (dvoice_t rng, fixed
 * for the hit), the tempo bpm and the onset's time t (seconds since the throw's first onset). The click's gap g: free
 * 1 / rate; synced (ps P5 fix 1) the span's (1/8T, 1/8, 1/4T, 1/4) less PS_CLACK_S over the clicks' gaps (PK_PERIOD_MIN
 * at least). Before the last onset the clack's: free PS_CLACK_S, synced to the span's first line PK_PERIOD_MIN or more
 * after t. The winder (motor on) even, g; the hand's throw g x PS_ADV_END at its ends and its middle scaled (the mean g),
 * on a ramp of +-PS_ADV_RAMP across the throw (its sign the draw's), +-PS_ADV_JIT about it (the draw's and e's). The
 * drumline sets the voice's gap to it before each onset (drumline.c photo_adv: pk.h's period, pk_onset adds it) */
float photo_adv_gap(const uint8_t *key, const uint8_t *x, int e, int count, uint32_t h, float bpm, float t);
/* knob k (0..7) is a switch (0 / 1): sync, the shutter's, the flash's and the advance's on their second page (knob 6),
 * the rewind's on its first (knob 2) */
int photo_switch(int model, int k);
/* the shutter's speed band of a knob's value (0..127): 0 = 1/1000 .. 10 = 1 s, PS_BULB = B */
static inline int photo_speed_band(int v) { return (v < 0 ? 0 : v > 127 ? 127 : v) * PS_NBAND / 128; }
/* the flash's silence before the whine, a recharge of gap seconds: PS_PRE_S, at most a quarter of it (a synced short
 * recharge keeps its riser) */
static inline float photo_pre_s(float gap_s) { return gap_s * 0.25f < PS_PRE_S ? gap_s * 0.25f : PS_PRE_S; }
