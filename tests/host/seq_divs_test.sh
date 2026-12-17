#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# LOOM-8 (up U10 follow-up, U10 review M3): seq.c's out-of-line divisions (mod12, m12u, fdiv12, gtdiv, gtudiv, mod9u, gtd99),
# each as the open LLVM builds it (FM1B_TOOLCHAIN_LLVM 1: a noinline function) against itself as JieLi builds it (0:
# the macro, the expression its sites had), over every value from -300 to 300 (the unsigned ones also over the same
# values cast to unsigned), plus what each must be (mod12 in 0..11 and congruent, fdiv12 the floor, gtdiv C's
# truncation, mod9u in 0..8 and congruent, gtd99 C's truncation by 99). The block is taken from app/seq/seq.c as it is: from its floor_div line to
# the #endif marked as the block's end (exactly one of each), so a change there changes what this test holds.
#   sh tests/host/seq_divs_test.sh
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
D=build/host/seq_divs; rm -rf "$D"; mkdir -p "$D"
S=app/seq/seq.c
a=$(grep -n '^static int floor_div(int a, int b) ' $S | cut -d: -f1)
b=$(grep -n '^#endif   /\* (the out-of-line divisions end here' $S | cut -d: -f1)
[ "$(echo "$a" | wc -w)" = 1 ] && [ "$(echo "$b" | wc -w)" = 1 ] && [ "$a" -lt "$b" ] ||
    { echo "seq_divs: seq.c has no single floor_div .. marked #endif block (floor_div at '$a', end at '$b')"; exit 1; }
sed -n "${a},${b}p" $S > "$D/divs.h"
for f in mod12 m12u fdiv12 gtdiv gtudiv mod9u gtd99; do
    nf=$(grep -c "^static __attribute__((noinline)) [a-z0-9_]* $f(" "$D/divs.h" || true)
    nm=$(grep -c "^#define $f(x) " "$D/divs.h" || true)
    [ "$nf" = 1 ] && [ "$nm" = 1 ] || { echo "seq_divs: $f: $nf functions and $nm macros in the block, not 1 and 1"; exit 1; }
done
grep '^#define GEN_TICKS ' app/seq/seq.h > "$D/gen_ticks.h"
[ "$(wc -l < "$D/gen_ticks.h")" = 1 ] || { echo "seq_divs: seq.h has no single GEN_TICKS"; exit 1; }
for v in 1 0; do
    p=$([ $v = 1 ] && echo L || echo M)
    cat > "$D/tu_$p.c" <<EOF
#include <stdint.h>
#include "gen_ticks.h"
#define FM1B_TOOLCHAIN_LLVM $v
#include "divs.h"
int ${p}_mod12(int x) { return mod12(x); }
int ${p}_m12u(int x) { return m12u(x); }
int ${p}_fdiv12(int x) { return fdiv12(x); }
int32_t ${p}_gtdiv(int32_t x) { return gtdiv(x); }
uint32_t ${p}_gtudiv(uint32_t x) { return gtudiv(x); }
uint32_t ${p}_mod9u(uint32_t x) { return mod9u(x); }
int32_t ${p}_gtd99(int32_t x) { return gtd99(x); }
EOF
done
cat > "$D/main.c" <<'EOF'
#include <stdint.h>
#include <stdio.h>
#include "gen_ticks.h"
#define F(p) int p##_mod12(int); int p##_m12u(int); int p##_fdiv12(int); int32_t p##_gtdiv(int32_t); \
    uint32_t p##_gtudiv(uint32_t); uint32_t p##_mod9u(uint32_t); int32_t p##_gtd99(int32_t);
F(L)
F(M)
static int bad;
static void ck(int ok, const char *what, long x, long got, long want)
{
    if (!ok && bad++ < 20)
        printf("  FAIL %s(%ld): %ld, want %ld\n", what, x, got, want);
}
int main(void)
{
    int x, n = 0;
    for (x = -300; x <= 300; x++, n++) {
        uint32_t u = (uint32_t)x;
        int r = M_mod12(x), q = M_fdiv12(x), g = M_gtdiv(x);
        ck(L_mod12(x) == r, "mod12 llvm vs jieli", x, L_mod12(x), r);
        ck(L_m12u(x) == M_m12u(x), "m12u llvm vs jieli", x, L_m12u(x), M_m12u(x));
        ck(L_fdiv12(x) == q, "fdiv12 llvm vs jieli", x, L_fdiv12(x), q);
        ck(L_gtdiv(x) == g, "gtdiv llvm vs jieli", x, L_gtdiv(x), g);
        ck(L_gtudiv(u) == M_gtudiv(u), "gtudiv llvm vs jieli", x, (long)L_gtudiv(u), (long)M_gtudiv(u));
        ck(L_gtd99(x * 37) == M_gtd99(x * 37), "gtd99 llvm vs jieli", x * 37, L_gtd99(x * 37), M_gtd99(x * 37));
        ck(M_gtd99(x * 37) * 99 == x * 37 - x * 37 % 99, "gtd99 truncation", x * 37, M_gtd99(x * 37), -1);
        ck(L_mod9u(u) == M_mod9u(u), "mod9u llvm vs jieli", x, (long)L_mod9u(u), (long)M_mod9u(u));
        /* what each must be, whichever way it is built */
        ck(r >= 0 && r < 12 && (x - r) % 12 == 0, "mod12 range", x, r, -1);
        ck(12 * q <= x && x < 12 * q + 12, "fdiv12 floor", x, q, -1);
        ck(x < 0 || M_m12u(x) == x % 12, "m12u", x, M_m12u(x), x % 12);
        ck(g * GEN_TICKS == x - x % GEN_TICKS, "gtdiv truncation", x, g, (x - x % GEN_TICKS) / GEN_TICKS);
        ck(M_gtudiv(u) == u / GEN_TICKS, "gtudiv", x, (long)M_gtudiv(u), (long)(u / GEN_TICKS));
        ck(M_mod9u(u) < 9u && (u - M_mod9u(u)) % 9u == 0u, "mod9u range", x, (long)M_mod9u(u), -1);
    }
    printf("seq_divs: %d values (-300..300), %d failures: mod12 m12u fdiv12 gtdiv gtudiv mod9u gtd99 (x37), LLVM's functions = "
           "JieLi's macros\n", n, bad);
    return bad != 0;
}
EOF
W="-std=c99 -O2 -Wall -Wextra -Werror -Wno-unused-function -I$D"
$CC $W -c "$D/tu_L.c" -o "$D/tu_L.o"
$CC $W -c "$D/tu_M.c" -o "$D/tu_M.o"
$CC $W "$D/main.c" "$D/tu_L.o" "$D/tu_M.o" -o "$D/seq_divs"
"$D/seq_divs"
