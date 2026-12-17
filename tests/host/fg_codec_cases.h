/* SPDX-License-Identifier: GPL-3.0-only */
/* The generator codec's cases for the fugue's Task 1 golden (tests/host/fg_codec_golden.c writes, at d73a81b, what the
 * encoder made of them before the sentinel moved; tests/host/fg_codec_test.c holds today's encoder to it): records drawn
 * from one LCG, so both programs draw the same inputs. Only d73a81b's API: the kinds GK_EUCLID..GK_GROOVE (1..8). */
#pragma once
#include <stdint.h>
#include <string.h>
#include "pattern.h"

#define FGC_OLD_LO 1                  /* GK_EUCLID */
#define FGC_OLD_HI 8                  /* GK_GROOVE: the last kind before the fugue's */
#define FGC_OLD_N (FGC_OLD_HI - FGC_OLD_LO + 1)
#define FGC_RAND 16                   /* random records per kind (unpacked, then packed) */
#define FGC_BLOCKS 24                 /* random generator blocks through gen_clamp */

static uint32_t fgc_lcg;
static uint32_t fgc_next(void)
{
    fgc_lcg = fgc_lcg * 1664525u + 1013904223u;
    return fgc_lcg >> 8;
}
/* an old kind's stored sub-kind as d73a81b numbered them (7: not EXTENDED): pattern.h's SUB[] then */
static unsigned fgc_old_sub(int kind)
{
    static const uint8_t SUB[9] = {7, 7, 7, 3, 0, 2, 4, 5, 6};
    return kind >= 0 && kind < 9 ? SUB[kind] : 7u;
}
/* record i of kind k: random bytes, then the kind's tag (and sub-kind); every third with a zeroed payload past bit 40
 * (short records, as the editor's lazy writes leave them) */
static void fgc_rand_rec(int kind, int i, uint8_t r[GEN_B])
{
    fgc_lcg = 0x9E3779B9u * (uint32_t)(kind * 131 + i + 1);
    for (int b = 0; b < GEN_B; b++)
        r[b] = (uint8_t)fgc_next();
    if (i % 3 == 2)
        memset(r + 5, 0, GEN_B - 5);
    if (fgc_old_sub(kind) == 7u)
        r[0] = (uint8_t)((r[0] & ~3u) | (unsigned)kind);
    else
        r[0] = (uint8_t)((r[0] & ~0x1Fu) | 3u | fgc_old_sub(kind) << 2);
}
/* block j: GEN_VER, each record random with a random tag; a tag 3 record's sub-kind random over all eight (1 and 7 too) */
static void fgc_rand_block(int j, gen_block_t *g)
{
    fgc_lcg = 0x85EBCA6Bu * (uint32_t)(j + 7);
    g->ver = GEN_VER;
    g->rsv = (uint8_t)fgc_next();
    for (int t = 0; t < NTRK; t++) {
        for (int b = 0; b < GEN_B; b++)
            g->rec[t][b] = (uint8_t)fgc_next();
        if ((t + j) % 4 == 3)
            memset(g->rec[t] + 6, 0, GEN_B - 6);
    }
}
