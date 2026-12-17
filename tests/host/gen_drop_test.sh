#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The refusal display logic (app/seq/gen_drop.c): pure.
#   sh tests/host/gen_drop_test.sh
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
mkdir -p build/host
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion ${WERROR--Werror} -Iapp/seq \
    -o build/host/gen_drop_test tests/host/gen_drop_test.c app/seq/gen_drop.c
build/host/gen_drop_test
