/* SPDX-License-Identifier: GPL-3.0-only */
/* con_spin_rates: the 24-step table against libm, the per-axis clamps, monotonicity, the default. Host only. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "constellation.h"
#include "con_spin_inputs.h"

static int fails;
#define CHECK(c) do { if (!(c) && fails++ < 20) printf("FAIL line %d: %s\n", __LINE__, #c); } while (0)

#define K (4294967296.0 / (2.0 * M_PI * 96.0))             /* phase delta a tick for one rad/beat */
static const double R_XY = 0.024578, R_Z = 0.664978;       /* Calc III's default rates, rad/beat */

static void ref_rates(unsigned s, double r[3])
{
    double g0 = cbrt(R_XY * R_XY * R_Z), g = 0.0125 * pow(2.0, (double)s / 24.0);
    double lo = 0.0125 * K, hi = 8.0 * M_PI * K;
    int i;
    r[0] = r[1] = R_XY / g0 * g * K;
    r[2] = R_Z / g0 * g * K;
    for (i = 0; i < 3; i++)
        r[i] = r[i] < lo ? lo : r[i] > hi ? hi : r[i];
}

/* the cost model's inputs against the pinned line: changing one without the fixture fails (the clamp constants depend on them) */
static void pin_inputs(void)
{
    char want[256], have[256];
    FILE *f = fopen("tests/fixtures/con_spin_inputs.txt", "r");
    snprintf(have, sizeof have, CON_SPIN_INPUTS_LINE, CON_SPIN_INPUTS_ARGS);
    CHECK(f != NULL);
    if (f) {
        CHECK(fgets(want, sizeof want, f) != NULL);
        want[strcspn(want, "\r\n")] = 0;
        if (strcmp(want, have)) {
            printf("model inputs differ from tests/fixtures/con_spin_inputs.txt:\n  fixture: %s\n  model:   %s\n", want, have);
            CHECK(0);
        }
        fclose(f);
    }
}

int main(void)
{
    pin_inputs();
    unsigned s;
    int32_t prev[3] = {0, 0, 0}, now[3], a[3], b[3];
    double ref[3], worst = 0.0;
    int i;

    CHECK(CON_DELTA_MIN == (uint32_t)llround(0.0125 * K));
    CHECK(CON_DELTA_MAX == (uint32_t)llround(8.0 * M_PI * K));
    CHECK(CON_DELTA_2PI == (uint32_t)llround(2.0 * M_PI * K));
    for (s = 0; s <= 255; s++) {
        unsigned oct = s / 24;
        con_spin_rates(s, now);
        ref_rates(s, ref);
        CHECK(now[0] == now[1]);
        for (i = 0; i < 3; i++) {
            double err = fabs((double)now[i] - ref[i]);
            if (err > worst)
                worst = err;
            CHECK(err <= 0.5 * (double)(1u << oct) + 1.0);     /* the table's rounding, shifted up with the octave */
            CHECK((uint32_t)now[i] >= CON_DELTA_MIN && (uint32_t)now[i] <= CON_DELTA_MAX);
            CHECK(now[i] >= prev[i]);
            prev[i] = now[i];
        }
    }
    con_spin_rates(1000, a);                                   /* past the index range: the last */
    con_spin_rates(255, b);
    CHECK(a[0] == b[0] && a[1] == b[1] && a[2] == b[2]);
    con_spin_rates(0, a);                                      /* the floor: x and y clamp up to the slider's 0.0125 */
    CHECK((uint32_t)a[0] == CON_DELTA_MIN && (uint32_t)a[2] > CON_DELTA_MIN);
    con_spin_rates(255, a);                                    /* the top: z at 8 pi, x and y below it */
    CHECK((uint32_t)a[2] == CON_DELTA_MAX && (uint32_t)a[0] < CON_DELTA_MAX);
    con_spin_rates(CON_SPIN_DEFAULT, now);                     /* the default: within 2 % of Calc III's rates */
    CHECK(fabs((double)now[0] / (R_XY * K) - 1.0) < 0.02);
    CHECK(fabs((double)now[2] / (R_Z * K) - 1.0) < 0.02);
    printf("con_spin: 256 indices, worst table error %.1f (of a delta up to %u), default x %d y %d z %d\n", worst,
           (unsigned)CON_DELTA_MAX, (int)now[0], (int)now[1], (int)now[2]);
    return fails != 0;
}
