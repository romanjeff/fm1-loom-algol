#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# LOOM-8 project stream, the pure part: the raw layouts, the upgrade of older streams, the generator block through
# the packer and its cost in the slot (app/seq/pattern.c and app/lz.c); then project.c against a store
# (projload_test.sh: formats 19..21, the pool, the flash map; the whole app's are the scenarios).
#   sh tests/host/projstream_test.sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
CC="${CC:-cc}"
FLAGS="-O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion ${WERROR--Werror} -DPLAT_HOST -Iapp -Iapp/seq -Iapp/dsp -Ibuild/gen -Ibase/include"
# the slot budget is derived from the files that define it, not copied
[ -f base/include/plat.h ] || { echo "projstream_test.sh: base/include/plat.h is absent (base/ is not populated)"; exit 2; }
STORE_MAX="$(sed -n 's/^#define PLAT_STORE_MAX \([0-9]*\)u*.*/\1/p' base/include/plat.h)"
NOBJ="$(sed -n 's/^#define PROJ_NOBJ \([0-9]*\).*/\1/p' app/app.h)"
[ -n "$STORE_MAX" ] && [ -n "$NOBJ" ] || { echo "projstream_test.sh: could not read PLAT_STORE_MAX ($STORE_MAX) or PROJ_NOBJ ($NOBJ)"; exit 2; }
FLAGS="$FLAGS -DPLAT_STORE_MAX=${STORE_MAX}u -DPROJ_NOBJ=${NOBJ}u"
mkdir -p build/host
$CC $FLAGS -o build/host/projstream_test tests/host/projstream_test.c app/seq/pattern.c app/seq/plpages.c app/seq/mach.c
build/host/projstream_test
sh tests/host/projload_test.sh
