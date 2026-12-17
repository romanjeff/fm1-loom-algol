/* SPDX-License-Identifier: MPL-2.0 */
/* Fiber Art's models (drumline.h DM_SEW .. DM_KNIT, the themed packs' 64..67) as patches of the packs' shared voice
 * (pack.h): each model's knobs to a pk_patch_t at a hit, and the knobs' text where a model's own differs from the
 * plain number. No pack.h here (its names stay out of the units that include this: synth.c), the patch by its tag.
 * Cold: a hit, a setting's text (tools/size_fns.py COLD). */
#pragma once
#include <stdint.h>

struct pk_patch;
/* the model's patch from its knobs k[0..7] (0..1, the key's raw values: page 1, then page 2) and rnd, the hit's random
 * draw (-1..1, already scaled by the key's and the track's random amounts: 0 = none). The switches read k as they are;
 * the continuous knobs move with rnd, each its own way (one gesture a hit). The train's count is the model's (0: runs
 * while held: the sewing machine, the scissors, the needles; the drumline makes it the train's unit for a hit that is
 * not held: one stitch, one snip, a click or a click-clack; the punch's flam is its count either way) */
void fiber_patch(int model, const float k[8], float rnd, struct pk_patch *out);
/* knob k's (0..7) text at value v (0..127) when the model's own: the sewing machine's rate, its division when key's
 * sync is on ("1/16"), else its stitches a second ("4.5/s"); the scissors' speed, snips a second ("1.5/s" .. "12/s");
 * the needles' pair ("single", "pair"); 0: the knob's usual text. key: the key's DP_* bytes */
const char *fiber_knob_text(int model, int k, int v, const uint8_t *key);
/* knob k (0..7) is a switch (0 / 1): the sewing machine's sync, the knitting needles' pair */
int fiber_switch(int model, int k);
