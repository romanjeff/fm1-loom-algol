/* SPDX-License-Identifier: GPL-3.0-only */
/* The RAM the generator adds to seq_t. On the 64-bit host the pointer in con_cfg_t makes gen_rt_t larger than on the
 * device; the 32-bit figures are asserted when the target has 32-bit pointers (compile with -target armv7em-none-eabi
 * -ffreestanding -fsyntax-only as a proxy, as the analysis did; the pi32v2 value is measured by G4). */
#include "seq.h"
#ifndef GEN_SIZES_ONLY
#include <stdio.h>
#endif

typedef char sz_gtrk[sizeof(gtrk_t) == 16 ? 1 : -1];
typedef char sz_snap[GEN_SNAP_B == 30 ? 1 : -1];
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
typedef char sz_rt[sizeof(gen_rt_t) == 152 ? 1 : -1];   /* 128 (the union) + sig, acc, rng 12 + kmask 2 + kmap, prob 2 + sus_on 2 + 5 bytes of flags = 151, to 4: addendum 10.1; checked by the 32-bit proxy compile and by G4 */
typedef char sz_state[sizeof(con_state_t) == 36 ? 1 : -1];   /* 16 stars: ph 12 + rng 4 + age 16 + pos 2, to 4 */
typedef char sz_stars[sizeof(gen_stars_t) == 128 ? 1 : -1];   /* st 36 + cfg 52 + the quantize queue 6 x 6 + q_n, q_r 2 = 126, to 4: the whole union */
typedef char sz_cfg[sizeof(con_cfg_t) == 52 ? 1 : -1];
#endif

#ifndef GEN_SIZES_ONLY
int main(void)
{
    unsigned per = (unsigned)(sizeof(gtrk_t) + sizeof(gen_rt_t));
    printf("sizeof gtrk_t %u, gen_rt_t %u, seq_t %u\n", (unsigned)sizeof(gtrk_t), (unsigned)sizeof(gen_rt_t), (unsigned)sizeof(seq_t));
    printf("per generator track %u bytes, eight tracks %u, plus gen_six and gen_mask %u\n", per, 8 * per, (unsigned)(4 + 2 + 2));
    return 0;
}
#endif
