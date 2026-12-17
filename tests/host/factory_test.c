/* SPDX-License-Identifier: MPL-2.0 */
/* The factory set in the bank (0.8), as the FM-1 has it: sample.c built with SMP_FACT_MOVED (no factory samples in
 * the image), an old bank of two user samples and this build's factory set after them (build/gen/legacy_built.bin:
 * tests/host/make_banks.py, as LOOM-8's load made it before Fiber Art Task 3b). Each factory row plays its entry, the
 * same bytes as the image's until 0.8 (samples.h, built in here for the comparison); the user samples are ignored (no
 * user slots since Task 3b: the former user 1 and 2 silent); a bank without the factory set leaves its rows silent
 * (and named). The sample model's offered rows (smp_offer: the drums, then the live packs' cores, the factory kits'
 * pack sounds) each play their entry: every pack's live since ps P9 (FT_LIVE0, FT_NLIVE: the first offered core and
 * their count, factory_test.sh). Built twice (factory_test.sh): the default simulator's set (every pack), and BeatNick's
 * (LOOM_PACKS=photo: its own samples.h, PhotoSynthesis' cores alone, Fiber Art's rows empty), each with its own old
 * bank (argv[1]; argv[2] the user samples alone). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sample.h"
#define SMP_FACT_BUILTIN 1
#include "samples.h"

#ifndef FT_LIVE0
#define FT_LIVE0 0                                    /* (every pack, both live: the default simulator's since ps P9) */
#define FT_NLIVE 16
#endif

static int bad;
static void check(const char *what, int ok)
{
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    bad |= !ok;
}

static uint8_t w0[SMP_REG0_SIZE], w1[SMP_REG1_SIZE], w2[SMP_REG2_SIZE];
static int attach(const char *path)
{
    static const uint8_t *w[SMP_NREG] = {w0, w1, w2};
    uint8_t *const dst[SMP_NREG] = {w0, w1, w2};
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "no %s\n", path);
        exit(1);
    }
    for (int r = 0; r < SMP_NREG; r++)
        memset(dst[r], 0xFF, smp_reg_size(r));
    for (int r = 0; r < SMP_NREG; r++)
        if (fread(dst[r], 1, smp_reg_size(r), f) < smp_reg_size(r))
            break;
    fclose(f);
    smp_user_attach(w);
    return smp_user_scan();
}
/* the entry's bytes: the ADPCM and checkpoints gen_samples.py built in at adp / ck */
static int same_bytes(const smp_t *s, uint32_t adp, uint32_t ck)
{
    uint32_t nb = (s->n + 1u) / 2u, nck = (s->n + SMP_BLK - 1u) / SMP_BLK;
    for (uint32_t j = 0; j < nb; j++) {
        uint8_t b = j * 2u < s->split ? s->adp[j] : s->adp2[j - s->split / 2u];
        if (b != SMP_FACT_ADP[adp + j])
            return 0;
    }
    return memcmp(s->ck, SMP_FACT_CK + ck, nck * 4u) == 0;
}

int main(int argc, char **argv)
{
    int n = attach(argc > 1 ? argv[1] : "build/gen/legacy_built.bin"), all = 1, named = 1, cores = 1, real = 0, rows = 0;
    int offered = 1;
    for (int i = 0; i < SMP_NPACK; i++) {             /* (the cores with audio: every built pack's since ps P3b) */
        real += SMP_PACK_AT[i].n != 0;
        rows += SMP_PACK[i][0] != 0;                  /* (a pack not built: its rows "", ps P1 fix 1) */
    }
    check("the bank: the factory set's entries (the four drums and the built packs' cores: Fiber Art's and"
          " PhotoSynthesis' sixteen, BeatNick's PhotoSynthesis' eight), its two user samples ignored", n == SMP_FACT_NSET + real && SMP_FACT_NSET + SMP_NPACK <= SMP_NFENT &&
          smp_user_count() == n);
    for (int i = 0; i < SMP_FACT_NSET; i++) {
        const smp_t *s = smp_get(i);
        all &= s && s->n == SMP_FACT[i].n && s->rate == SMP_FACT[i].rate && s->root == SMP_FACT[i].root &&
               s->ls == SMP_FACT[i].ls && s->le == SMP_FACT[i].le && !strcmp(s->name, SMP_FACT[i].name) &&
               same_bytes(s, SMP_FACT[i].adp, SMP_FACT[i].ck);
    }
    check("each factory row plays its entry: the image's bytes until 0.8", all);
    for (int i = 0; i < SMP_NPACK; i++) {
        const smp_t *s = smp_pack(i);
        if (!SMP_PACK_AT[i].n) {                      /* (a placeholder core: no entry, silent) */
            cores &= !s;
            continue;
        }
        cores &= s && s->n == SMP_PACK_AT[i].n && s->rate == SMP_PACK_AT[i].rate && !strcmp(s->name, SMP_PACK[i]) &&
                 s->ls == SMP_PACK_AT[i].ls && s->le == SMP_PACK_AT[i].le &&
                 same_bytes(s, SMP_PACK_AT[i].adp, SMP_PACK_AT[i].ck);
    }
    check("each pack core (smp_pack) is its factory entry: gen_samples.py's bytes (every built core recorded, ps P3b)",
          real == rows && rows > 0 && SMP_NPACK == 16 && cores);
    for (int k = 0; k < smp_offer_n(); k++) {         /* (ps P9: what a kit's sample keys and its pack models play) */
        const int r = smp_offer(k), c = r - SMP_PKROW;
        const smp_t *s = smp_get(r);
        offered &= s && (k < SMP_FACT_NSET ? !strcmp(s->name, SMP_FACT[k].name)
                                           : c >= 0 && c < SMP_NPACK && s == smp_pack(c) && !strcmp(s->name, SMP_PACK[c]));
    }
    check("the offered rows (the drums, then the live packs' cores: each pack live, ps P9) each play their entry",
          offered && SMP_PKLIVE0 == FT_LIVE0 && SMP_NPACK_LIVE == FT_NLIVE && smp_offer_n() == SMP_FACT_NSET + FT_NLIVE);
    check("the former user 1 and 2 (kick two, clap two in the bank): silent, shown \"-\"",
          !smp_get(SMP_NFACT) && !smp_get(SMP_NFACT + 1) && !strcmp(smp_name(SMP_NFACT), "-"));
    check("the breaks' rows: still empty (their pack not installed)", !smp_get(SMP_BREAK));
    for (int i = SMP_FACT_NSET; i < SMP_BREAK; i++)
        all &= !smp_get(i);
    check("the gone rows (4..11): empty", all);
    n = attach(argc > 2 ? argv[2] : "build/gen/nofactory_bank.bin");
    for (int i = 0; i < SMP_FACT_NSET; i++)
        named &= !smp_get(i) && !strcmp(smp_name(i), SMP_FACT[i].name);
    for (int i = 0; i < SMP_NPACK; i++)
        named &= !smp_pack(i);
    check("a bank of user samples alone: nothing read; the rows silent, still named; no core", n == 0 && named);
    puts(bad ? "FACTORY FAILED" : "factory: the bank's entries play the factory rows");
    return bad;
}
