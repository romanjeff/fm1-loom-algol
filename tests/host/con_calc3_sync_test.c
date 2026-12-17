/* SPDX-License-Identifier: GPL-3.0-only */
/* The test-only Calc III table (tests/host/con_tables_calc3.c) against the firmware's (app/seq/con_tables.c) and the frozen
 * prototype's (tests/host/ref/con_tables.c). con_test.sh compiles the two other tables with their symbols renamed:
 *   c3_*   tests/host/con_tables_calc3.c      r_*   tests/host/ref/con_tables.c (its own header, 21 catalogs)
 * Checks: catalogs 21..26 of the Calc III table are the firmware's (stars, radii, counts, lines, names), so a re-bake of
 * app/seq without --calc3 is caught; catalogs 0..20 are the prototype's rows exactly; every name and the sine agree.
 * Host only. */
#include <stdio.h>
#include <string.h>
#include "con_tables.h"

#define REF_CATS 21
extern const uint16_t c3_sin_q15[CON_SIN_TAB_LEN];
extern const con_star_t c3_stars[];
extern const uint8_t c3_star_r8[];
extern const uint16_t c3_cat_start[CON_NUM_CATALOGS + 1];
extern const uint8_t c3_cat_line[];
extern const uint16_t c3_cat_line_start[CON_NUM_CATALOGS + 1];
extern const char *const c3_cat_name[CON_NUM_CATALOGS];
extern const uint16_t r_sin_q15[CON_SIN_TAB_LEN];
extern const con_star_t r_stars[];
extern const uint8_t r_star_r8[];
extern const uint8_t r_cat_start[REF_CATS + 1];
extern const char *const r_cat_name[REF_CATS];

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static int same_star(const con_star_t *a, const con_star_t *b)
{
    return a->x == b->x && a->y == b->y && a->z == b->z && a->w == b->w;
}

int main(void)
{
    int c, i, rows = 0, lines = 0;
    CHECK(memcmp(c3_sin_q15, con_sin_q15, sizeof c3_sin_q15) == 0);
    CHECK(memcmp(r_sin_q15, con_sin_q15, sizeof r_sin_q15) == 0);
    for (c = 0; c < CON_NUM_CATALOGS; c++)
        CHECK(strcmp(c3_cat_name[c], con_cat_name[c]) == 0);
    /* 0..20: the prototype's catalogs, row for row */
    for (c = 0; c <= REF_CATS; c++)
        CHECK(c3_cat_start[c] == r_cat_start[c]);
    for (c = 0; c < REF_CATS; c++) {
        CHECK(strcmp(r_cat_name[c], con_cat_name[c]) == 0);
        CHECK(c3_cat_line_start[c + 1] == c3_cat_line_start[c]);                      /* Calc III has no lines */
    }
    for (i = 0; i < r_cat_start[REF_CATS]; i++) {
        CHECK(same_star(&c3_stars[i], &r_stars[i]) && c3_star_r8[i] == r_star_r8[i]);
        rows++;
    }
    /* 21..26: the firmware's catalogs */
    for (c = REF_CATS; c < CON_NUM_CATALOGS; c++) {
        int n = con_cat_start[c + 1] - con_cat_start[c], nl = con_cat_line_start[c + 1] - con_cat_line_start[c];
        CHECK(c3_cat_start[c + 1] - c3_cat_start[c] == n);
        CHECK(c3_cat_line_start[c + 1] - c3_cat_line_start[c] == nl);
        for (i = 0; i < n; i++) {
            CHECK(same_star(&c3_stars[c3_cat_start[c] + i], &con_stars[con_cat_start[c] + i]));
            CHECK(c3_star_r8[c3_cat_start[c] + i] == con_star_r8[con_cat_start[c] + i]);
            rows++;
        }
        for (i = 0; i < nl; i++) {
            CHECK(c3_cat_line[c3_cat_line_start[c] + i] == con_cat_line[con_cat_line_start[c] + i]);
            lines++;
        }
    }
    printf("con_calc3_sync: %d rows and %d lines compared (0..20 with the prototype, 21..26 with the firmware) %s\n", rows,
           lines, fails ? "FAILED" : "ok");
    return fails != 0;
}
