#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The random player beside the generators (merge Task 5): pool and slots, random beside Stars, leaving random for Euclid
# (seq_rand_leave), the Euclid overlay kept by the plays line, random's keys released.
#   sh tests/host/rand_gen_test.sh        (one test alone: build/host/rand_gen_test NAME)
set -eu
cd "$(dirname "$0")/../.."
exec sh tests/host/gen_seq_run.sh rand_gen_test rand_gen_test
