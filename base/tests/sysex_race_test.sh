#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The main loop's SysEx hand-out against the USB interrupt (tests/sysex_race_test.c; upstream 8e361a5, LOOM-8 up U8): the
# block of device/main_fm1.c fm1_main from the screen reader's look to the updater's call, cut out as it is and compiled
# against the test's frame queue.
#   sh tests/sysex_race_test.sh [OUTDIR]       (run from base/, or from a tree with base/ in it)
set -eu
cd "$(dirname "$0")/.."
OUT="${1:-build/host}"
mkdir -p "$OUT"
awk '/a screen reader.s SysEx \(announce\.c\), before the updater looks/ { p = 1 }
     p { print }
     p && /other SysEx is dropped \*\// { exit }' device/main_fm1.c > "$OUT/sysex_pass.inc"
grep -q 'ota_frame_get' "$OUT/sysex_pass.inc" && grep -q 'ota_service()' "$OUT/sysex_pass.inc" || {
    echo "sysex_race: the block was not found in device/main_fm1.c"; exit 1; }
echo "sysex_race: $(wc -l < "$OUT/sysex_pass.inc") lines of fm1_main under test"
${CC:-cc} -std=c99 -Wall -Wextra -Werror -Wno-unused-function -O2 -I"$OUT" -o "$OUT/sysex_race_test" tests/sysex_race_test.c
"$OUT/sysex_race_test"
