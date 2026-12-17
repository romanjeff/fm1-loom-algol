/* SPDX-License-Identifier: MPL-2.0 */
/* The packs' shared knob helpers (pack_kit.h): the tempo divisions' band and names and a rate's text, Fiber Art's since
 * its Task 5 (moved from pack_fiber.c, ps P1: PhotoSynthesis' synced trains and rates use them too; the text the
 * same, tests/scenarios/live/dm_model_cc_live.xy). Cold: a hit, a setting's text (tools/size_fns.py COLD). */
#include "pack.h"
#include "pack_kit.h"

const char *const PACK_DIV_N[PK_NDIV] = {"1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T", "1/16T", "1/32T"};

int pack_band(int v) { return (v < 0 ? 0 : v > 127 ? 127 : v) * PK_NDIV / 128; }

const char *pack_rate_text(float per_s)
{
    static char t[8];
    int d = (int)(per_s * 10.0f + 0.5f);              /* tenths of an onset a second */
    char *o = t;
    if (d >= 100)
        *o++ = (char)('0' + d / 100);
    *o++ = (char)('0' + d / 10 % 10);
    if (d < 100) {
        *o++ = '.';
        *o++ = (char)('0' + d % 10);
    }
    *o++ = '/';
    *o++ = 's';
    *o = 0;
    return t;
}
