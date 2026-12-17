#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# R-OFF: generators never evict a pending off (note budget off: this test isolates the off table).
#   sh tests/host/gen_roff_test.sh
set -eu
cd "$(dirname "$0")/../.."
exec sh tests/host/gen_seq_run.sh gen_roff_test gen_roff_test -DGEN_NOTE_MAX=65535
