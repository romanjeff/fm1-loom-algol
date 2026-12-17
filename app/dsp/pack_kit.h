/* SPDX-License-Identifier: MPL-2.0 */
/* What the themed packs' models share past the voice (pack.h): the tempo divisions' band and names, a rate's text
 * (pack_kit.c, moved out of pack_fiber.c: ps P1), and the dispatcher from a model number to its pack's recipes
 * (pack_fiber.h: Fiber Art's 64..67, pack_photo.h: PhotoSynthesis' 68..71), each pack on its own live flag
 * (drumline.h DM_FIBER_ON, DM_PHOTO_ON: a pack not built or not offered never reaches its recipes, and the linker
 * drops them). No pack.h here (its names stay out of the units that include this: synth.c), the patch by its tag.
 * Cold: a hit, a setting's text (tools/size_fns.py COLD). */
#pragma once
#include <stdint.h>
#include "drumline.h"
#include "pack_fiber.h"
#include "pack_photo.h"

/* a knob's value (0..127) as one of the tempo divisions' bands (pack.h div 1..PK_NDIV: band + 1): 1/4 1/8 1/16 1/32,
 * then their triplets (the sewing machine's rate with sync on; PhotoSynthesis' synced trains) */
int pack_band(int v);
extern const char *const PACK_DIV_N[];               /* (PK_NDIV) the bands' names: "1/4" .. "1/32T" */
/* a rate in onsets a second as "4.5/s" (tenths below 10, whole from 10: "12/s"); one buffer, the last call's */
const char *pack_rate_text(float per_s);

struct pk_patch;
/* a live pack's model's patch (its knobs k[0..7] raw, 0..1, and the hit's random draw: pack_fiber.h fiber_patch; cx
 * PhotoSynthesis' alone, pack_photo.h photo_patch: Fiber Art's recipes keep their signature). Only a live pack's
 * number comes here (drumline.c DV_PACK) */
static inline void pack_patch(int model, const float k[8], float rnd, const photo_cx_t *cx, struct pk_patch *out)
{
#if MOD_PHOTO && PHOTO_LIVE
    if (!(MOD_FIBER && FIBER_LIVE) || DM_IS_PHOTO(model)) {
        photo_patch(model, k, rnd, cx, out);
        return;
    }
#endif
    (void)cx;
    fiber_patch(model, k, rnd, out);
}
/* knob k's (0..7) own text at value v for a live pack's model (0: the knob's usual text; any other number: 0); key
 * its key's DP_* bytes, x its second page's four (TP_DRUMX: PhotoSynthesis' syncs) */
static inline const char *pack_knob_text(int model, int k, int v, const uint8_t *key, const uint8_t *x)
{
    return DM_FIBER_ON(model)   ? fiber_knob_text(model, k, v, key)
           : DM_PHOTO_ON(model) ? photo_knob_text(model, k, v, key, x)
                                : 0;
}
/* knob k (0..7) of a live pack's model is a switch (0 / 1) */
static inline int pack_switch(int model, int k)
{
    return (DM_FIBER_ON(model) && fiber_switch(model, k)) || (DM_PHOTO_ON(model) && photo_switch(model, k));
}
