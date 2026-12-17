#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The simulator's own audits (the card text that overflows its box, a header message or bottom line too wide) print a
# "FAIL" line but do not change the run's exit status (msg_too_wide is only counted, app/pages.c). This check runs a short
# script on the built simulator and fails if any such line shows, so run_tests.sh sees them.
#   sh tests/host/audit_lines_check.sh app/build/host/loom_host [SCRIPT.xy ...]
set -u
cd "$(dirname "$0")/../.."
BIN="${1:?usage: audit_lines_check.sh SIMULATOR [SCRIPT.xy ...]}"
shift
[ $# -gt 0 ] || set -- tests/scenarios/smoke.xy tests/scenarios/gen_bake.xy
OUT=app/build/tests/audit_lines
rm -rf "$OUT" && mkdir -p "$OUT"
bad=0
for s in "$@"; do
    "$BIN" "$s" "$OUT" > "$OUT/$(basename "$s").log" 2>&1
    if grep -E '^[[:space:]]*FAIL (card|message|bottom)' "$OUT/$(basename "$s").log"; then
        bad=1
    fi
done
[ $bad -eq 0 ] && echo "audit lines: none in $*" || { echo "audit lines: FAILED"; exit 1; }
