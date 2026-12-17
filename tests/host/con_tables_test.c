/* SPDX-License-Identifier: GPL-3.0-only */
/* The baked tables (con_tables.c): shape, ranges, the stick-figure lines, and the quarter sine against libm. Host only
 * (libm). */
#include <math.h>
#include <stdio.h>
#include "con_tables.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void)
{
    int i, c;
    double node = 0.0, len = 0.0;

    CHECK(CON_NUM_CATALOGS == 27 && CON_SIN_TAB_LEN == 258);
    CHECK(con_cat_start[0] == 0 && con_cat_start[CON_NUM_CATALOGS] == CON_TOTAL_STARS);
    CHECK(con_cat_line_start[0] == 0 && con_cat_line_start[CON_NUM_CATALOGS] == CON_TOTAL_LINES);
    for (c = 0; c < CON_NUM_CATALOGS; c++) {
        int n = con_cat_start[c + 1] - con_cat_start[c], k;
        unsigned on = 0;
        CHECK(con_cat_start[c + 1] > con_cat_start[c] && con_cat_line_start[c + 1] > con_cat_line_start[c]);
        CHECK(n >= 3 && n <= 16 && n <= CON_MAX_STARS);
        CHECK(con_cat_name[c] != NULL && con_cat_name[c][0] != 0);
        for (k = con_cat_line_start[c]; k < con_cat_line_start[c + 1]; k++) {   /* each line: i << 4 | j, i < j < n */
            int a = con_cat_line[k] >> 4, b = con_cat_line[k] & 15, m;
            CHECK(a < b && b < n);
            for (m = con_cat_line_start[c]; m < k; m++)
                CHECK(con_cat_line[m] != con_cat_line[k]);
            on |= 1u << a | 1u << b;
        }
        CHECK(on == (1u << n) - 1u);                                              /* every star is on a line */
    }
    for (i = 0; i < CON_TOTAL_STARS; i++) {
        double x = con_stars[i].x / 32768.0, y = con_stars[i].y / 32768.0, z = con_stars[i].z / 32768.0;
        double e = fabs(sqrt(x * x + y * y + z * z) - 1.0);
        if (e > len)
            len = e;
        CHECK(con_stars[i].w <= 32768u);
    }
    CHECK(len < 5e-5);
    for (i = 0; i <= 256; i++) {
        double e = fabs((double)con_sin_q15[i] - 32768.0 * sin((double)i * M_PI / 512.0));
        if (e > node)
            node = e;
        if (i)
            CHECK(con_sin_q15[i] >= con_sin_q15[i - 1]);
    }
    CHECK(node <= 0.5 && con_sin_q15[256] == 32768 && con_sin_q15[257] == 32768);
    printf("con_tables: %d catalogs, %d stars, %d lines, sine node error %.3f LSB, star length error %.2e\n",
           CON_NUM_CATALOGS, CON_TOTAL_STARS, CON_TOTAL_LINES, node, len);
    return fails != 0;
}
