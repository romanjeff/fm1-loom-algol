#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A mutation check: copy the tree to /tmp, replace ONE exact text once, run one test script there, and require that it FAILS.
#   sh tests/host/mutate_check.sh TESTSCRIPT FILE OLD NEW
# TESTSCRIPT is a name in tests/host (for example gen_budget_test.sh), FILE is relative to the repository root, OLD must occur
# exactly once in FILE. Exit 0: the mutant was killed (the test failed). Exit 1: it survived (the test cannot fail here).
# Exit 2: OLD was not found exactly once (the plan's text has drifted: look at the file).
set -eu
W="$(cd "$(dirname "$0")/../.." && pwd)"
M="/tmp/loom8_mut_$$"
rm -rf "$M"
mkdir -p "$M"
rsync -a --exclude .git --exclude build --exclude base "$W/" "$M/"
ln -s "$W/base" "$M/base"
python3 -I - "$M/$2" "$3" "$4" <<'PY' || { rc=$?; rm -rf "$M"; exit "$rc"; }
import sys
path, old, new = sys.argv[1:4]
src = open(path).read()
n = src.count(old)
if n != 1:
    print("mutate_check: OLD text found %d times in %s (need exactly 1)" % (n, path))
    sys.exit(2)
open(path, "w").write(src.replace(old, new))
PY
set +e
(cd "$M" && sh "tests/host/$1" > "$M/mutant.log" 2>&1)
rc=$?
set -e
if [ "$rc" -eq 0 ]; then
    echo "MUTANT SURVIVED: $1 passes with $2 changed"
    tail -3 "$M/mutant.log"
    rm -rf "$M"
    exit 1
fi
echo "mutant killed (exit $rc): $1 fails with $2 changed"
rm -rf "$M"
