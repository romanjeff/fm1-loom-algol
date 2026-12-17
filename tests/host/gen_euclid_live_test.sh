#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# G7: Euclid plays live as a layer over the track's steps (overlay / replace, the same-pitch rule, kits, SCALE, the loop window).
#   sh tests/host/gen_euclid_live_test.sh        (one test alone: build/host/gen_euclid_live_test NAME)
set -eu
cd "$(dirname "$0")/../.."
exec sh tests/host/gen_seq_run.sh gen_euclid_live_test gen_euclid_live_test
