#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The port's host tests, in the order of tests/host/port_tests.txt (one script name a line); stops at the first failure.
#   sh tests/host/port_all.sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/host
rm -f build/host/port_*.sh.log
n=0
while read -r t; do
    case "$t" in ''|'#'*) continue ;; esac
    echo "== $t"
    sh "tests/host/$t" > "build/host/port_$t.log" 2>&1 || { echo "FAIL $t (build/host/port_$t.log)"; tail -20 "build/host/port_$t.log"; exit 1; }
    tail -2 "build/host/port_$t.log"
    n=$((n + 1))
done < tests/host/port_tests.txt
skipped="$(grep -h '^SKIPPED' build/host/port_*.sh.log 2>/dev/null || true)"
if [ -n "$skipped" ]; then
    echo "skipped parts (not failures; the data or the option for them was absent):"
    echo "$skipped"
fi
echo "port tests passed: $n"
