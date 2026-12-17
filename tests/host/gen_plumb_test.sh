#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The shared generator plumbing (seq.c): types, effective player, lifecycle, division accumulator, dispatch, restart, ext clock, rotation.
#   sh tests/host/gen_plumb_test.sh
set -eu
cd "$(dirname "$0")/../.."
exec sh tests/host/gen_seq_run.sh gen_plumb_test gen_plumb_test
