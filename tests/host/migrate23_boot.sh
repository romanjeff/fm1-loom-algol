#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Format 23's migration at power-on (sm B3 fix 1, I2): the format 22 fixture's flash (tests/fixtures/f22_dlyarp.proj, its
# last save slot 2: FX I's delay at the old 1/32D, 20; track 8's arp at a stored 9) as an FM-1 boots with it after the
# update: a fresh simulator (FM1B_FLASH) loads the last slot BEFORE engine_init (app.c app_init), the effects' slots
# still empty, and must still move the delay's time (29) and the arp speeds as a load from the menu does.
#   sh tests/host/migrate23_boot.sh HOST
set -eu
cd "$(dirname "$0")/../.."
HOST=${1:-build/host/loom_host}
OUT=build/host/migrate23_boot
rm -rf "$OUT"; mkdir -p "$OUT/a" "$OUT/b"
printf 'wait 300\nstoreload tests/fixtures/f22_dlyarp.proj\nflash_dump %s/f22.img\n' "$OUT" > "$OUT/dump.xy"
LOOM_LOAD=0 "$HOST" "$OUT/dump.xy" "$OUT/a" > "$OUT/dump.log" 2>&1 || { tail -5 "$OUT/dump.log"; exit 1; }
cat > "$OUT/boot.xy" <<'EOF'
wait 400
expect projslot 2
expect par11.e1 29
expect epar11.e1 29
expect par11.e2 90
expect par3.p1 2
expect par8.p1 6
expect lockv 2 1 13 p1 9
EOF
LOOM_LOAD=0 FM1B_FLASH="$OUT/f22.img" "$HOST" "$OUT/boot.xy" "$OUT/b" > "$OUT/boot.log" 2>&1 || { grep -E "FAIL|power-on" "$OUT/boot.log"; tail -2 "$OUT/boot.log"; exit 1; }
grep -E "power-on|ok " "$OUT/boot.log"
