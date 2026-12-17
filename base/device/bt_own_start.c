/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* Bluetooth audio alone (fm1.toml ble_midi = false: FM1B_BLE_MIDI 0): the radio's start, apart so the host checks it
 * (tests/bt/bt_own_start_test.c, with stand-ins for what it calls). Part of bt_own.c (the unity build).
 *
 * ble_start, at power-on (main_fm1.c) or, after a crashed run, at the first BT AUDIO ON: the radio's start-up and its
 * calibration inside radio_begin's second (radio_quiet: the render held, no flash reads while the calibration draws
 * its ~500 ms of current; radio.c), as ble_hw_wl82_start does it with Bluetooth MIDI, through bt_inq.c bti_radio_up
 * (own_bt_trims: OWN_TRIMS, fm1_rf_cal_on). Then BLE_READY; a radio that did not start is BLE_FAILED.
 * own_bta_radio, plat_bta_on's first step: the radio started, never by the audio itself: when it is not up (failed),
 * the audio stays off, so no start-up ever runs outside the hold (bti_prepare finds it up: rf_share.h) */
static int bti_radio_up(void);                    /* (bt_inq.c, through bt_own_audio.c) */

static void ble_start(void)
{
    if (ble_state != BLE_OFF)
        return;
    ble_state = BLE_STARTING;
    radio_begin("BT: starting (audio)");
    if (plat_store_load(OBJ_BLE, &own, sizeof own) != (int)sizeof own || own.magic != OWN_MAGIC) {
        ble_zero((uint8_t *)&own, sizeof own);
        own.magic = OWN_MAGIC;
        own_addr(own.addr);
        own_dirty = 1;
    }
    own_bta_load();
    if (!bti_radio_up()) {
        shim_log("BT: the radio did not start");
        ble_state = BLE_FAILED;
        return;
    }
    own_cal_log();
    radio_cal_log();
    ble_state = BLE_READY;
}

static int own_bta_radio(void)                    /* plat_bta_on: the radio up (started now if never) -> 1 ready */
{
    if (ble_state == BLE_OFF)
        ble_start();
    return ble_state == BLE_READY;
}
