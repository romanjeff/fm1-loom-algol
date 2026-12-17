#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The firmware manifests against the sources (text checks only): every app/seq unit is in fm1.toml's o2 list and has a COLD
# entry, or is a UI unit of the unity build (cold_check.py).
set -eu
cd "$(dirname "$0")/../.."
python3 -I tests/host/cold_check.py
echo "ok manifests"
