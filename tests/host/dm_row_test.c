/* SPDX-License-Identifier: MPL-2.0 */
/* The kit's model numbers (dsp/drumline.h dm_row, dm_step): a model is a stored byte; the core models 0..NDM-1 are their
 * own table rows; each themed pack's numbers have rows only in a build that carries the pack with it live, each pack on
 * its own flag (ps P1, Fiber F8): Fiber Art's 64..67 (MOD_FIBER, FIBER_LIVE) rows NDM..NDM+3, PhotoSynthesis' 68..71
 * (MOD_PHOTO, PHOTO_LIVE) the four rows after Fiber Art's (NDM + 4 MOD_FIBER..: BeatNick's NDM..NDM+3). Every other
 * number (NDM..63, 72..255: holes, the fart engine's 72 reserved) has no row. dm_step walks the models a knob offers:
 * 0..NDM-1, then 64..67 when Fiber Art is live, then 68..71 when PhotoSynthesis is; dm_from_cc spreads a CC over them in
 * that order. The sample model's offered core rows (sample.h smp_offer, samples.h SMP_PKLIVE0 / SMP_NPACK_LIVE) follow
 * the same flags; the knob dispatchers (pack_kit.h pack_switch, pack_knob_text) the models' own packs. Built over the
 * packs x live grid by dm_row_test.sh.
 *   tests/host/dm_row_test.sh */
#include <stdio.h>
#include <string.h>
#include "drumline.h"
#include "pack.h"                                 /* pk_patch_t (pack_patch) */
#include "pack_kit.h"
#define SMP_PKC_ONLY
#include "samples.h"                              /* SMP_PKLIVE0, SMP_NPACK_LIVE, SMP_NPACK (the cores' rows) */

static int bad;
static void check(const char *what, int ok)
{
    printf("%-72s %s\n", what, ok ? "ok" : "FAIL");
    bad += !ok;
}
#define FL (MOD_FIBER && FIBER_LIVE)
#define PL (MOD_PHOTO && PHOTO_LIVE)

static int offered[NDM + 8], noff;                     /* the models a knob offers, in their order */
static void offered_make(void)
{
    noff = 0;
    for (int m = 0; m < NDM; m++)
        offered[noff++] = m;
    for (int m = 64; FL && m < 68; m++)
        offered[noff++] = m;
    for (int m = 68; PL && m < 72; m++)
        offered[noff++] = m;
}
static int off_index(int m)
{
    for (int i = 0; i < noff; i++)
        if (offered[i] == m)
            return i;
    return -1;
}

static void t_dm_row_core(void)
{
    int ok = 1;
    for (int m = 0; m < NDM; m++)
        ok &= dm_row(m) == m;
    check("t_dm_row_core: 0..NDM-1 are their own rows", ok);
}
static void t_dm_row_packs(void)
{
    int ok = 1;
    for (int m = DM_SEW; m <= DM_KNIT; m++)
        ok &= dm_row(m) == (FL ? NDM + m - DM_PACK0 : -1);
    check(FL ? "t_dm_row_packs: 64..67 are rows NDM..NDM+3 (Fiber Art live)"
             : "t_dm_row_packs: 64..67 have no row (Fiber Art not built or not live)", ok);
    ok = 1;
    for (int m = DM_SHUTTER; m <= DM_REWIND; m++)
        ok &= dm_row(m) == (PL ? NDM + 4 * MOD_FIBER + m - DM_SHUTTER : -1);
    check(PL ? "t_dm_row_packs: 68..71 are the rows after Fiber Art's (PhotoSynthesis live)"
             : "t_dm_row_packs: 68..71 have no row (PhotoSynthesis not built or not live)", ok);
    check("t_dm_row_packs: the numbers fixed (64..67, 68..71), the tables NDM + 4 a pack built",
          DM_PACK0 == 64 && DM_SEW == 64 && DM_SCISSORS == 65 && DM_PUNCH == 66 && DM_KNIT == 67 && DM_FIBER_END == 68 &&
          DM_SHUTTER == 68 && DM_FLASH == 69 && DM_ADVANCE == 70 && DM_REWIND == 71 && DM_PHOTO_END == 72 &&
          NDM_ROWS == NDM + 4 * MOD_FIBER + 4 * MOD_PHOTO && sizeof DM_NAME / sizeof DM_NAME[0] == NDM_ROWS &&
          sizeof DM_DEFAULT / sizeof DM_DEFAULT[0] == NDM_ROWS && sizeof DM_KNOB2 / sizeof DM_KNOB2[0] == NDM_ROWS &&
          sizeof DM_NKNOB == NDM_ROWS);
    check("t_dm_row_packs: DM_IS_FIBER 64..67, DM_IS_PHOTO 68..71, DM_IS_PACK both",
          DM_IS_FIBER(64) && DM_IS_FIBER(67) && !DM_IS_FIBER(63) && !DM_IS_FIBER(68) && DM_IS_PHOTO(68) &&
          DM_IS_PHOTO(71) && !DM_IS_PHOTO(67) && !DM_IS_PHOTO(72) && DM_IS_PACK(64) && DM_IS_PACK(71) &&
          !DM_IS_PACK(63) && !DM_IS_PACK(72) && !DM_IS_PACK(0));
    check("t_dm_row_packs: PACK_LIVE is a pack live", PACK_LIVE == (FL || PL));
    if (FL)
        check("t_dm_row_packs: the Fiber Art rows named (sewing .. knit)",
              !strcmp(DM_NAME[dm_row(DM_SEW)], "sewing") && !strcmp(DM_NAME[dm_row(DM_KNIT)], "knit") &&
              dm_knobs(DM_SEW) == 7 && dm_knobs(DM_PUNCH) == 4);
    if (PL)
        check("t_dm_row_packs: the PhotoSynthesis rows named (shutter flash advance rewind), their knob counts",
              !strcmp(DM_NAME[dm_row(DM_SHUTTER)], "shutter") && !strcmp(DM_NAME[dm_row(DM_FLASH)], "flash") &&
              !strcmp(DM_NAME[dm_row(DM_ADVANCE)], "advance") && !strcmp(DM_NAME[dm_row(DM_REWIND)], "rewind") &&
              dm_knobs(DM_SHUTTER) == 6 && dm_knobs(DM_FLASH) == 6 && dm_knobs(DM_ADVANCE) == 6 &&
              dm_knobs(DM_REWIND) == 7 && !strcmp(DM_KNOB[dm_row(DM_SHUTTER)][0], "speed") &&
              !strcmp(DM_KNOB2[dm_row(DM_REWIND)][2], "pitch"));
}
static void t_dm_row_holes(void)
{
    int ok = dm_row(-1) == -1;
    for (int m = NDM; m < DM_PACK0; m++)
        ok &= dm_row(m) == -1;
    for (int m = DM_PHOTO_END; m < 256; m++)
        ok &= dm_row(m) == -1;
    check("t_dm_row_holes: NDM..63 and 72..255 have no row", ok);
    check("t_dm_row_holes: a hole's knob count is 4 (no second page)", dm_knobs(40) == 4 && dm_knobs(72) == 4);
}
static void t_dm_step_skips(void)
{
    int n = 0, v = 0, ok = 1;
    const int first_pack = noff > NDM ? offered[NDM] : NDM - 1;
    check("t_dm_step_skips: NDM-1 up is the first pack model offered (else stays)", dm_step(NDM - 1, 1) == first_pack);
    check("t_dm_step_skips: DM_LAST_OFFERED is the last model a knob reaches",
          DM_LAST_OFFERED == offered[noff - 1] && dm_step(DM_LAST_OFFERED, 1) == DM_LAST_OFFERED);
    for (int i = 0; i < 300; i++) {                   /* up from 0 to the end: the offered models in their order */
        int w = dm_step(v, 1);
        if (w == v)
            break;
        n++;
        ok &= n < noff && w == offered[n];
        v = w;
    }
    check("t_dm_step_skips: up from 0 walks the offered models in order (0..NDM-1, 64..67, 68..71), no hole",
          ok && n + 1 == noff && v == DM_LAST_OFFERED);
    for (ok = 1; v != 0 && n > 0; n--) {              /* and back down */
        int w = dm_step(v, -1);
        ok &= w == offered[n - 1];
        v = w;
    }
    check("t_dm_step_skips: down from the last back to 0, the same models", ok && v == 0);
    check("t_dm_step_skips: a hole steps onto an offered model either way",
          dm_step(40, -1) == NDM - 1 && dm_step(40, 1) == first_pack && dm_step(200, -1) == DM_LAST_OFFERED &&
          dm_step(72, -1) == DM_LAST_OFFERED);
    check("t_dm_step_skips: a pack number not offered steps onto an offered model",
          off_index(dm_step(DM_SEW, 1)) >= 0 && off_index(dm_step(DM_SHUTTER, -1)) >= 0 &&
          (FL || !PL || dm_step(DM_SEW, 1) == DM_SHUTTER) && (FL || dm_step(DM_KNIT, -1) == NDM - 1));
    check("t_dm_step_skips: 0 down stays 0; a step of 3 is three models",
          dm_step(0, -1) == 0 && dm_step(0, 3) == 3 && (noff < NDM + 2 || dm_step(NDM - 2, 3) == offered[NDM + 1]));
}
/* a MIDI CC on the model knob (midicc.c cc_par): 0..127 spread over the models the knob offers, in their order (the
 * core models, then each live pack's), never a hole: no jump from the 909 crash to 64 across the gap, nor from 67 to 68
 * past a pack not live. None offered, the scale is today's (0..NDM-1, as cc_to's) */
static void t_dm_cc(void)
{
    int ok = 1, seen = 0, last = -1;
    for (int v = 0; v < 128; v++) {
        int m = dm_from_cc(v);
        ok &= off_index(m) >= 0 && m >= last;
        seen += m != last;
        last = m;
    }
    check("t_dm_cc: every CC value an offered model, rising, never a hole", ok);
    check("t_dm_cc: 0 the kick, 127 the last offered",
          dm_from_cc(0) == 0 && dm_from_cc(127) == DM_LAST_OFFERED && dm_from_cc(127) == offered[noff - 1]);
    check("t_dm_cc: every offered model reached by some CC value", seen == noff);
    ok = 1;
    for (int i = 0; i < noff; i++) {
        int m = offered[i];
        ok &= dm_from_cc(dm_to_cc(m)) == m && dm_to_cc(m) == (i * 127 + (noff - 1) / 2) / (noff - 1);
    }
    check("t_dm_cc: a model's CC out comes back in as it (evenly spaced over the offered)", ok);
    if (noff == NDM) {
        for (int v = 0; v < 128; v++)                   /* (today's scale: cc_to(v, 0, NDM - 1)) */
            ok &= dm_from_cc(v) == (v * (NDM - 1) + 63) / 127;
        check("t_dm_cc: none offered: the scale unchanged (0..NDM-1)", ok);
    }
}
/* the sample model's core rows (sample.h): each pack a fixed block in every build (ps P1 fix 1, F1: Fiber Art's
 * SMP_PKROW + 0..7, PhotoSynthesis' + 8..15, whatever the build carries: a stored row is the same core everywhere);
 * offered the live packs' cores only, contiguous (samples.h SMP_PKLIVE0 .. + SMP_NPACK_LIVE); a core not live (or of
 * a pack not built) hidden and silent */
static void t_smp_rows(void)
{
    const int first = FL ? 0 : 8, n = 8 * FL + 8 * PL;
    int ok = SMP_PKLIVE0 == (n ? first : 0) && SMP_NPACK_LIVE == n && SMP_NPACK == (MOD_PHOTO ? 16 : 8 * MOD_FIBER);
    check("t_smp_rows: the live cores: SMP_PKLIVE0, SMP_NPACK_LIVE per pack; SMP_NPACK the last built block's end", ok);
#if MOD_FIBER
    check("t_smp_rows: Fiber Art's cores at 0..7 (a fixed block)", PKC_STITCH_H == 0 && PKC_CLICK_B == 7);
#endif
#if MOD_PHOTO
    check("t_smp_rows: PhotoSynthesis' cores at 8..15 in every build (a fixed block)", PKC_FP_OPEN == 8 && PKC_ZIP == 15);
#endif
    ok = smp_offer_n() == SMP_FACT_NSET + n;
    for (int k = 0; k < n; k++)
        ok &= smp_offer(SMP_FACT_NSET + k) == SMP_PKROW + first + k && !smp_hidden(SMP_PKROW + first + k);
    for (int i = 0; i < SMP_NPACK; i++)
        ok &= smp_hidden(SMP_PKROW + i) == !(i >= first && i < first + n);
    check("t_smp_rows: the picker offers the live cores' rows alone, in order", ok);
    ok = 1;
    for (int i = 0; i < SMP_NPACK; i++)
        if (i < first || i >= first + n)
            ok &= !smp_get(SMP_PKROW + i);
    check("t_smp_rows: a core not live plays nothing (no row offered)", ok);
    if (PL)                                           /* (ps P3b imported them: no placeholders) */
        check("t_smp_rows: a live photo core plays its recording (ps P3b)",
              smp_get(SMP_PKROW + 8) && smp_get(SMP_PKROW + 8)->n > 0);
}
/* the knob dispatchers (pack_kit.h): a live pack's model's own switch and text, nothing for another number */
static void t_dispatch(void)
{
    uint8_t key[DP_N] = {0}, x[4] = {0};
    key[DP_K2] = 1;                                   /* (the sewing machine's sync on) */
    check("t_dispatch: Fiber Art's switches (sewing sync, knit pair) when live",
          pack_switch(DM_SEW, 1) == FL && pack_switch(DM_KNIT, 2) == FL && !pack_switch(DM_SEW, 0));
    check("t_dispatch: PhotoSynthesis' switches (sync: shutter, flash, advance k6; rewind k2) when live",
          pack_switch(DM_SHUTTER, 5) == PL && pack_switch(DM_FLASH, 5) == PL && pack_switch(DM_ADVANCE, 5) == PL &&
          pack_switch(DM_REWIND, 1) == PL && !pack_switch(DM_SHUTTER, 1) && !pack_switch(DM_REWIND, 5));
    check("t_dispatch: no switch on a hole or a core model", !pack_switch(40, 1) && !pack_switch(72, 1) &&
          !pack_switch(DM_KICK, 1));
    {
        const char *t = pack_knob_text(DM_SEW, 0, 40, key, x);
        check("t_dispatch: the sewing machine's rate text (moved helpers: \"1/16\") when live",
              FL ? t && !strcmp(t, "1/16") : !t);
    }
    key[DP_K2] = 0;
    {
        const char *t = pack_knob_text(DM_SCISSORS, 0, 64, key, x);
        check("t_dispatch: the scissors' speed text (\"4.3/s\": 1.5 x 2^(3 x 64/127)) when live",
              FL ? t && !strcmp(t, "4.3/s") : !t);
    }
    check("t_dispatch: no text for a hole, a core model",
          !pack_knob_text(40, 0, 64, key, x) && !pack_knob_text(DM_KICK, 0, 64, key, x));
    {   /* (ps P5) the advance's length "14" and rate "34/s" (synced, x[1]: the throw's span "1/8T" .. "1/4", ps P5 fix 1);
         * the rewind's rate in turns "1.6/s" (synced, its first page's k2: "1/16") */
        const char *t;
        int ok = 1;
        static const struct { int m, k, v, sync; const char *want; } T[7] = {
            {DM_ADVANCE, 0, 56, 0, "14"}, {DM_ADVANCE, 1, 64, 0, "34/s"}, {DM_ADVANCE, 1, 48, 1, "1/8"},
            {DM_ADVANCE, 1, 0, 1, "1/8T"}, {DM_ADVANCE, 1, 127, 1, "1/4"},
            {DM_REWIND, 0, 49, 0, "1.6/s"}, {DM_REWIND, 0, 40, 1, "1/16"}};
        for (int i = 0; i < 7; i++) {
            x[1] = (uint8_t)(T[i].m == DM_ADVANCE && T[i].sync);
            key[DP_K2] = (uint8_t)(T[i].m == DM_REWIND && T[i].sync);
            t = pack_knob_text(T[i].m, T[i].k, T[i].v, key, x);
            ok &= PL ? t && !strcmp(t, T[i].want) : !t;
        }
        x[1] = 0;
        key[DP_K2] = 0;
        check("t_dispatch: the advance's texts (length \"14\", rate \"34/s\", synced \"1/8\", \"1/8T\", \"1/4\"), the rewind's (\"1.6/s\", "
              "synced \"1/16\") when live", ok);
    }
    {   /* (ps P4) the shutter's speed and drive, through the dispatcher, its sync on its second page (x[1]) */
        const char *a = pack_knob_text(DM_SHUTTER, 0, 30, key, x), *b;
        int ok = PL ? a && !strcmp(a, "1/250") : !a;
        x[1] = 1;
        b = pack_knob_text(DM_SHUTTER, 4, 40, key, x);
        ok &= PL ? b && !strcmp(b, "1/16") : !b;
        x[1] = 0;
        check("t_dispatch: the shutter's texts (speed \"1/250\", synced drive \"1/16\") when live", ok);
    }
    {   /* the patch: a live photo model's its recipe (P4, P5), never Fiber Art's; a live Fiber Art model's
         * fiber_patch's, byte for byte */
        float k[8] = {0.5f, 0.5f, 0.5f, 1.0f, 0.5f, 0.5f, 0.5f, 0.5f};
        pk_patch_t a, b;
        int ok = 1;
        for (int m = DM_SEW; FL && m <= DM_KNIT; m++) {
            memset(&a, 0, sizeof a);
            memset(&b, 0, sizeof b);
            pack_patch(m, k, 0.25f, 0, &a);
            fiber_patch(m, k, 0.25f, &b);
            ok &= !memcmp(&a, &b, sizeof a);
        }
        for (int m = DM_SHUTTER; PL && m <= DM_REWIND; m++) {   /* (ps P4, P5: a recipe, not Fiber Art's) */
            memset(&a, 0, sizeof a);
            pack_patch(m, k, 0.0f, 0, &a);
            ok &= a.core_a >= 0 && a.core_gain > 0.0f && a.train.count + a.train.unit > 0;
        }
        check("t_dispatch: pack_patch: the four photo models their recipes, a Fiber Art model fiber_patch's (live packs)",
              ok);
    }
}

int main(void)
{
    printf("dm_row: MOD_FIBER %d, FIBER_LIVE %d, MOD_PHOTO %d, PHOTO_LIVE %d\n", MOD_FIBER, FIBER_LIVE, MOD_PHOTO,
           PHOTO_LIVE);
    offered_make();
    t_dm_row_core();
    t_dm_row_packs();
    t_dm_row_holes();
    t_dm_step_skips();
    t_dm_cc();
    t_smp_rows();
    t_dispatch();
    printf("dm_row: %s\n", bad ? "FAILED" : "ok");
    return bad != 0;
}
