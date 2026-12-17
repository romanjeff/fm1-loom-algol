/* SPDX-License-Identifier: GPL-3.0-only */
/* The generators' per-track random numbers (app/seq/genrng.h): xorshift32 vectors worked out by hand, the seed rule,
 * the probability threshold against 64-bit arithmetic, hit rates, replay. */
#include <stdint.h>
#include <stdio.h>
#include "genrng.h"

static int bad;
#define CHECK(c) do { if (!(c)) { if (bad++ < 20) printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main(void)
{
    uint32_t s = 1u, a, b, v;
    unsigned p, t, e;
    long n, hits;
    static const unsigned pcts[5] = {1, 5, 30, 50, 99};
    int k;

    /* Marsaglia's xorshift32 (13, 17, 5) from state 1, by hand: 1 -> 270369 -> 67634689 -> 2647435461 */
    v = genrng_next(&s);
    CHECK(v == 270369u && s == 270369u);
    v = genrng_next(&s);
    CHECK(v == 67634689u && s == 67634689u);
    v = genrng_next(&s);
    CHECK(v == 2647435461u);

    /* never 0 from a nonzero state */
    s = 0xDEADBEEFu;
    for (n = 0; n < 2000000; n++)
        if (genrng_next(&s) == 0u) {
            CHECK(0);
            break;
        }

    /* the seed rule: stored 0 = the track index, stored s >= 1 = s + 7 (never 0..7) */
    for (t = 0; t < 8; t++)
        CHECK(genrng_eff_seed(0, (int)t) == t);
    CHECK(genrng_eff_seed(1, 3) == 8u && genrng_eff_seed(65535u, 0) == 65542u && genrng_eff_seed(7, 5) == 14u);
    for (e = 1; e <= 65535u; e++)
        CHECK(genrng_eff_seed(e, 0) >= 8u);

    /* the state: (eff + 1) * 2654435761, never 0, one stream per effective seed */
    CHECK(genrng_init(0) == 2654435761u);
    CHECK(genrng_init(1) == 2u * 2654435761u);
    for (e = 0; e <= 65542u; e++)
        if (genrng_init(e) == 0u) {
            CHECK(0);
            break;
        }
    for (a = 0; a < 8; a++)
        for (b = a + 1; b < 8; b++)
            CHECK(genrng_init(genrng_eff_seed(0, (int)a)) != genrng_init(genrng_eff_seed(0, (int)b)));

    /* the threshold: floor(p * 2^32 / 100) for 0..99, anchors, 100 and more are "always" */
    for (p = 0; p < 100; p++)
        CHECK(genrng_thr(p) == (uint32_t)(((uint64_t)p << 32) / 100u));
    CHECK(genrng_thr(0) == 0u && genrng_thr(1) == 42949672u && genrng_thr(5) == 214748364u && genrng_thr(50) == 2147483648u &&
          genrng_thr(99) == 4252017623u);
    CHECK(genrng_thr(100) == 0xFFFFFFFFu && genrng_thr(250) == 0xFFFFFFFFu);
    CHECK(genrng_hit(0xFFFFFFFFu, 100) == 1 && genrng_hit(0xFFFFFFFFu, 200) == 1);   /* 100 percent: even the largest draw */
    CHECK(genrng_hit(0u, 0) == 0 && genrng_hit(0xFFFFFFFFu, 99) == 0 && genrng_hit(0u, 1) == 1);
    CHECK(genrng_hit(2147483647u, 50) == 1 && genrng_hit(2147483648u, 50) == 0);   /* draw < thr */

    /* hit rates over a million draws (a deterministic stream, six sigma of room) */
    for (k = 0; k < 5; k++) {
        s = genrng_init(genrng_eff_seed(0, k));
        hits = 0;
        for (n = 0; n < 1000000; n++)
            hits += genrng_hit(genrng_next(&s), pcts[k]);
        CHECK(hits > (long)pcts[k] * 10000 - 3000 && hits < (long)pcts[k] * 10000 + 3000);
    }

    /* replay: the same seed gives the same stream */
    {
        uint32_t x = genrng_init(genrng_eff_seed(777, 2)), y = genrng_init(genrng_eff_seed(777, 6));
        CHECK(x == y);                                              /* a stored seed does not depend on the track */
        for (n = 0; n < 1000; n++)
            CHECK(genrng_next(&x) == genrng_next(&y));
    }
    if (bad)
        printf("gen_rng: %d failures\n", bad);
    else
        printf("gen_rng: all ok\n");
    return bad != 0;
}
