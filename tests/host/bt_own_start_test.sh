#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Bluetooth audio's radio start without Bluetooth MIDI (fm1-base device/bt_own_start.c, fm1.toml ble_midi = false): at
# power-on, inside the render's hold, once; BLE_READY after; never again from the audio (base/tests/bt/bt_own_start_test.c)
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/host
${CC:-cc} -O2 -std=c99 -Wall -Wextra -Werror -Wno-unused-function -o build/host/bt_own_start_test base/tests/bt/bt_own_start_test.c
build/host/bt_own_start_test
