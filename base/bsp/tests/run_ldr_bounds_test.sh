#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Where the update loader (loader/ldr_core.c) erases and programs: tests/ldr_bounds_test.c, with the defaults
# (0x93000 slot, no slot switch) and with a firmware's bigger slot (FL_APP_END, LDR_SLOT_SWITCH, LDR_CLEAR_END).
# LOOM-8 (up U9): the 0x93000 slot with the slot switch (fm1-base e2576fd: every loader tools/build.py builds has it)
# and LOOM-8's own, FL_APP_END 0x94000 with the switch (t_slot_94; V15's sectors and SMP_REG2 never written)
set -eu
cd "$(dirname "$0")/.."
LDR_BOUNDS_TEST_DIR=$(mktemp -d)
trap 'rm -rf "$LDR_BOUNDS_TEST_DIR"' EXIT HUP INT TERM
# LOOM-8 (up U9 fix, U9 review I-2): the flash model is loader.c's own FL_RANGE_OK: its #define line taken from
# loader/loader.c as it is (exactly one, on one line), so a change to that line changes what the test holds the loader to
FL_DEF='^#define FL_RANGE_OK(off, n) '
# (LOOM-8, up U10 follow-up, U9 fix review M1) and nothing may change it after that line: no #undef of it anywhere in
# loader/ or chip/ (what loader.c includes), and no other define of it in loader/ under any spelling (an #undef and a
# second define would be what the loader compiles, while the line above is what the test holds it to). chip/
# fm1_flash_policy.h's own define is the firmware's default, under #ifndef FL_RANGE_OK
nu=$(grep -Ec '^[[:space:]]*#[[:space:]]*undef[[:space:]]+FL_RANGE_OK([^A-Za-z0-9_]|$)' loader/*.c loader/*.h chip/*.c chip/*.h | awk -F: '{s += $NF} END {print s + 0}')
[ "$nu" = 0 ] || { echo "ldr_bounds: loader/ and chip/ have $nu '#undef FL_RANGE_OK' lines, not 0"; exit 1; }
nd=$(grep -Ec '^[[:space:]]*#[[:space:]]*define[[:space:]]+FL_RANGE_OK([^A-Za-z0-9_]|$)' loader/*.c loader/*.h | awk -F: '{s += $NF} END {print s + 0}')
[ "$nd" = 1 ] || { echo "ldr_bounds: loader/ has $nd defines of FL_RANGE_OK (any spelling), not 1"; exit 1; }
n=$(grep -c "$FL_DEF" loader/loader.c || true)
[ "$n" = 1 ] || { echo "ldr_bounds: loader/loader.c has $n lines '#define FL_RANGE_OK(off, n) ...', not 1"; exit 1; }
grep "$FL_DEF" loader/loader.c > "$LDR_BOUNDS_TEST_DIR/ldr_fl_range_ok.h"
if grep -q '\\$' "$LDR_BOUNDS_TEST_DIR/ldr_fl_range_ok.h"; then
    echo "ldr_bounds: loader.c's FL_RANGE_OK goes on past its line"; exit 1; fi
echo "ldr_bounds: the model is loader.c's $(cat "$LDR_BOUNDS_TEST_DIR/ldr_fl_range_ok.h")"
i=0
for defs in "" \
    "-DLDR_SLOT_SWITCH=1" \
    "-DFL_APP_END=0x94000u -DLDR_SLOT_SWITCH=1" \
    "-DFL_APP_END=0xB0000u -DLDR_SLOT_SWITCH=1" \
    "-DFL_APP_END=0xB0000u -DLDR_SLOT_SWITCH=1 -DLDR_CLEAR_END=0xD0000u" \
    "-DFL_APP_END=0xC0000u -DLDR_SLOT_SWITCH=1"; do
    i=$((i + 1))
    "${CC:-cc}" -std=c11 -O1 -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined \
        -fno-sanitize-recover=undefined -Ichip -I"$LDR_BOUNDS_TEST_DIR" -DLDR_FL_RANGE_OK_LOADER=1 $defs \
        tests/ldr_bounds_test.c -o "$LDR_BOUNDS_TEST_DIR/t$i"
    "$LDR_BOUNDS_TEST_DIR/t$i"
done
