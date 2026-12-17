#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The generators' per-track random numbers (app/seq/genrng.h).
#   sh tests/host/gen_rng_test.sh
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
mkdir -p build/host
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion ${WERROR--Werror} -Iapp/seq \
    -o build/host/gen_rng_test tests/host/gen_rng_test.c
build/host/gen_rng_test
