/* SPDX-License-Identifier: GPL-3.0-only */
/* The texts the generator pages show for Constellation's knobs (constellation.c con_catalog_name, con_spin_text,
 * con_tilt_deg): total for any input, and the values against libm. Host only (libm is the test's, not the engine's). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "constellation.h"
#include "con_tables.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void)
{
    char t[16];
    unsigned i, s;
    int v;
    double r, p, step, err, prev = -1.0, worst_rel = 0.0;

    for (i = 0; i < CON_NUM_CATALOGS; i++)
        CHECK(con_catalog_name(i) == con_cat_name[i] && con_catalog_name(i)[0] != 0);
    CHECK(strcmp(con_catalog_name(CON_NUM_CATALOGS), "?") == 0 && strcmp(con_catalog_name(1000u), "?") == 0);

    for (i = 0; i < 128u; i++) {                       /* 0 is -180 degrees, 64 is none, 127 is 177 */
        v = con_tilt_deg(i);
        CHECK(fabs((double)v - ((double)i - 64.0) * 2.8125) <= 1.0);
        if (i)
            CHECK(v >= con_tilt_deg(i - 1));
    }
    CHECK(con_tilt_deg(0) == -180 && con_tilt_deg(64) == 0 && con_tilt_deg(127) == 177);
    CHECK(con_tilt_deg(128u) == 177 && con_tilt_deg(0xFFFFFFFFu) == 177);   /* any input: clamped */

    for (s = 0; s < 256u; s++) {
        memset(t, 'x', sizeof t);
        con_spin_text(s, t);
        CHECK(memchr(t, 0, 12) != NULL);               /* terminated within 11 characters */
        CHECK(strlen(t) <= 11 && strlen(t) >= 8);
        CHECK(strcmp(t + strlen(t) - 4, " r/b") == 0);
        p = atof(t);
        r = 0.0125 * pow(2.0, (double)s / 24.0);
        step = r < 1.0 ? 0.0001 : r < 10.0 ? 0.001 : 0.01;       /* the digits shown */
        err = fabs(p - r);
        CHECK(err <= 0.005 * r + step);
        if (err / r > worst_rel)
            worst_rel = err / r;
        CHECK(p >= prev - 1e-9);                       /* rises with the index */
        prev = p;
    }
    /* the 24-entry table is meant to be exact, not within the display step: round(125 * 2^(k / 24)) in 0.1 mrad per beat, whole
     * octaves are shifts. Every one of the 256 texts is compared, as a string, with the digits formed here independently (a table
     * entry one unit off, 157 for 158, fails). */
    for (s = 0; s < 256u; s++) {
        uint32_t tv = (uint32_t)llround(125.0 * pow(2.0, (double)(s % 24u) / 24.0)) << (s / 24u);
        char want[16];
        if (tv < 10000u)
            snprintf(want, sizeof want, "0.%04u r/b", (unsigned)tv);
        else if (tv >= 100000u)
            snprintf(want, sizeof want, "%u.%02u r/b", (unsigned)(tv / 10000u), (unsigned)(tv % 10000u / 100u));
        else
            snprintf(want, sizeof want, "%u.%03u r/b", (unsigned)(tv / 10000u), (unsigned)(tv % 10000u / 10u));
        con_spin_text(s, t);
        if (strcmp(t, want)) {
            printf("spin text %u: got \"%s\" want \"%s\"\n", s, t, want);
            fails++;
        }
    }
    con_spin_text(0, t);
    CHECK(strcmp(t, "0.0125 r/b") == 0);
    con_spin_text(24, t);
    CHECK(strcmp(t, "0.0250 r/b") == 0);
    con_spin_text(255, t);
    CHECK(strcmp(t, "19.76 r/b") == 0);
    con_spin_text(100000u, t);                          /* any input: clamped to 255 */
    CHECK(strcmp(t, "19.76 r/b") == 0);
    printf("con_ui: %d catalogs, 128 tilts, 256 spin texts (worst error %.3f %%) %s\n", (int)CON_NUM_CATALOGS, worst_rel * 100.0,
           fails ? "FAILED" : "ok");
    return fails != 0;
}
