/* SPDX-License-Identifier: MPL-2.0 */
/* The image's faces, Huffman-coded (tools/gen_font.py huff_face, runs 2; app/gfx_loom.c loom_alpha: LOOM-8 sm B2b,
 * upstream fm1-loom 47c571e): every glyph of every face (XS, S, B, M, L: the faces any build holds in its image) drawn
 * by gfx_loom.c's own loom_text from the Huffman data and from the uncompressed table (the same face coded as before:
 * nibbles, or runs of 0 and 15), on three backgrounds in two colours each: every pixel the same. With white on black
 * each of the 16 alphas gives a different pixel, so the same pixels are the same alphas. build/host/font_pair.h
 * (tests/host/font_huff_test.sh, from gen_font.face) holds both codings of each face as FONT_PAIRS */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CV_W 96u
#define CV_H 64
static uint16_t cv_px[CV_W * CV_H];
static uint32_t cv_w = CV_W;
static int32_t cv_y0 = 0, cv_y1 = CV_H, cv_oy = 0;
static uint16_t swap16(uint16_t v) { return (uint16_t)(v >> 8 | v << 8); }
static void cv_begin(uint32_t w, uint32_t h, uint16_t bg) { (void)w; (void)h; (void)bg; }
static void cv_blit(uint32_t x, uint32_t y) { (void)x; (void)y; }
static void lcd_sync(void) {}
static uint32_t res_rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static const uint8_t *plat_res(uint32_t *n) { if (n) *n = 0; return 0; }
#define C_BLACK 0u
#include "gfx_loom.c"
#include "font_pair.h"

static uint16_t a_px[CV_W * CV_H];

static void draw(const loom_font_t *f, int ch, uint16_t bg, uint16_t fg)
{
    char s[2] = {(char)ch, 0};
    uint32_t i;
    for (i = 0; i < CV_W * CV_H; i++)
        cv_px[i] = bg;
    loom_text(8, 8, f, s, fg);
}

int main(void)
{
    static const uint16_t BG[3] = {0x0000u, 0xFFFFu, 0x39E7u}, FG[2] = {0xFFFFu, 0xF81Fu};
    int p, ch, k, j, glyphs = 0, bad = 0, huff = 0, inked = 0;
    for (p = 0; p < (int)(sizeof FONT_PAIRS / sizeof FONT_PAIRS[0]); p++) {
        const loom_font_t *pl = FONT_PAIRS[p].plain, *hf = FONT_PAIRS[p].huff;
        int faults = 0;
        huff += hf->rle == 2u;
        if (pl->first != hf->first || pl->last != hf->last || pl->h != hf->h || pl->rle == 2u) {
            printf("  FAIL %s: the two codings' heads differ\n", FONT_PAIRS[p].name);
            bad++;
            continue;
        }
        for (ch = pl->first; ch <= pl->last; ch++) {
            if (ch >= 127 && ch < 160)
                continue;
            glyphs++;
            for (k = 0; k < 3; k++)
                for (j = 0; j < 2; j++) {
                    uint32_t i, n = 0;
                    draw(pl, ch, BG[k], FG[j]);
                    memcpy(a_px, cv_px, sizeof a_px);
                    draw(hf, ch, BG[k], FG[j]);
                    for (i = 0; i < CV_W * CV_H; i++)
                        n += a_px[i] != cv_px[i];
                    if (!k && !j)
                        for (i = 0; i < CV_W * CV_H; i++)
                            inked += a_px[i] != BG[0];
                    if (n && faults++ < 3)
                        printf("  FAIL %s '%c' (0x%02x), background %04x, colour %04x: %u pixels differ\n",
                               FONT_PAIRS[p].name, ch > 32 && ch < 127 ? ch : '?', ch, BG[k], FG[j], n);
                    bad += n != 0;
                }
        }
        printf("  %-3s %s: %d..%d, %u B Huffman vs %u B as before\n", FONT_PAIRS[p].name,
               hf->rle == 2u ? "Huffman" : "kept (not smaller)", pl->first, pl->last, FONT_PAIRS[p].huff_bytes,
               FONT_PAIRS[p].plain_bytes);
    }
    printf("font_huff: %d faces (%d Huffman), %d glyphs, %d inked pixels compared on 6 grounds: %s\n",
           (int)(sizeof FONT_PAIRS / sizeof FONT_PAIRS[0]), huff, glyphs, inked, bad ? "FAILED" : "all the same");
    return bad || !huff || inked < 1000;
}
