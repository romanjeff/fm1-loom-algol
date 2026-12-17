#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# EUCLID core test: unpacks the owner's golden file (checksum-pinned), builds the production core with the device's
# rules (C99, no libm, no 64-bit types in the core) and the uint64 prototype as a reference, runs the checks.
#   sh tests/host/euclid_test.sh
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
GOLDEN_SHA=fdef887cff646e336fd0b78057c51481aec74ca032474761b632166627dc48b2
mkdir -p build/host
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, pattern.h: tools/mods.py, from the environment)
gzip -dc tests/host/data/euclid_golden.txt.gz > build/host/euclid_golden.txt
[ "$(shasum -a 256 < build/host/euclid_golden.txt | cut -d' ' -f1)" = "$GOLDEN_SHA" ] || { echo "golden file differs from the pinned checksum"; exit 2; }
$CC -O2 -std=c99 -w -c tests/host/euclid_ref.c -o build/host/euclid_ref.o
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion ${WERROR--Werror} -DPLAT_HOST -Ibuild/gen -Iapp/seq -Itests/host \
    -o build/host/euclid_test tests/host/euclid_test.c app/seq/euclid.c build/host/euclid_ref.o
build/host/euclid_test build/host/euclid_golden.txt
