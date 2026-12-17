/* SPDX-License-Identifier: MPL-2.0 */
/* Host test of Bluetooth audio's radio start without Bluetooth MIDI (device/bt_own_start.c, fm1.toml ble_midi = false):
 * the firmware's own ble_start and own_bta_radio, compiled as they are, against stand-ins for what they call. The
 * radio's start-up is a counting stand-in behind the real ble/rf_share.h (as tests/bt/bt_coex_test.c); radio_begin sets
 * radio_quiet (the render's hold, radio.c) and the test ends the hold before the audio comes on, as radio_settle does a
 * second into the start. bti_radio_up and plat_bta_on's radio part are bt_inq.c's and bt_own_audio.c's sequences as
 * written (bti_st.rf_up, rfs_is_up, the trims hook, rfs_rf_up; own_bta_radio, then bti_prepare).
 * Checks: the start-up runs once, inside the hold, from ble_start at power-on, and BLE_READY follows; the audio coming
 * on later starts nothing again; a radio that did not start is BLE_FAILED and the audio then never starts it outside
 * the hold; a crashed last run (no start at boot): the first BT AUDIO ON starts it, inside a hold of its own. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { BLE_OFF, BLE_STARTING, BLE_READY, BLE_FAILED };   /* (plat.h's) */
#define OBJ_BLE 7
static volatile uint8_t ble_state;                        /* (radio.c's) */

/* the radio, counted: how often started, whether the render was held each time */
static uint8_t radio_quiet;
static struct {
    uint32_t rf, rf_unheld, begins, cal_logs, store_loads;
} hw;
static void fm1_ble_rf_init(const uint8_t *x106, const uint8_t *x107, const uint8_t *x108, const uint8_t *x187)
{
    (void)x106, (void)x107, (void)x108, (void)x187;
    hw.rf++;
    hw.rf_unheld += !radio_quiet;
}
static void fm1_ble_bb_init(uint32_t base, uint32_t size) { (void)base, (void)size; }
#include "../../bt/ble/rf_share.h"

/* radio.c's and bt_own.c's parts ble_start calls */
static void radio_begin(const char *what) { (void)what; radio_quiet = 1; hw.begins++; }
static void radio_settle_end(void) { radio_quiet = 0; }   /* (radio_settle, a second in: the render back) */
static void shim_log(const char *s) { (void)s; }
static void radio_cal_log(void) { hw.cal_logs++; }
static void own_cal_log(void) { hw.cal_logs++; }
#define OWN_MAGIC 0x4F574E33u
static struct { uint32_t magic; uint8_t addr[6]; } own;
static volatile uint8_t own_dirty;
static int plat_store_load(int obj, void *p, int n) { (void)obj, (void)p; hw.store_loads++; return n - 1; }   /* (none kept) */
static void ble_zero(uint8_t *p, uint32_t n) { memset(p, 0, n); }
static void own_addr(uint8_t a[6]) { memset(a, 0xC1, 6); }
static void own_bta_load(void) {}

#include "../../device/bt_own_start.c"

/* bt_inq.c bti_radio_up, its sequence (the firmware's trims hook own_bt_trims always gives the trims; trims_ok 0: the
 * failure the start must survive) */
static uint8_t br_rf_up, trims_ok = 1;
static const uint8_t T[4] = {1, 2, 3, 4};
static int bti_radio_up(void)
{
    if (br_rf_up)
        return 1;
    if (rfs_is_up()) {
        br_rf_up = 1;
        return 1;
    }
    if (!trims_ok)
        return 0;
    (void)rfs_rf_up(T, T + 1, T + 2, T + 3);
    br_rf_up = 1;
    return 1;
}
/* bt_own_audio.c plat_bta_on(1): own_bta_radio, then (bta_start, a page or a scan) bti_prepare: bti_radio_up */
static void bta_on(void)
{
    if (!own_bta_radio())
        return;
    (void)bti_radio_up();
}
static void boot(void)
{
    memset(&hw, 0, sizeof hw);
    memset(&own, 0, sizeof own);
    rfs = 0;
    br_rf_up = 0;
    trims_ok = 1;
    radio_quiet = 0;
    ble_state = BLE_OFF;
}

static int fails;
static void check(const char *what, int ok)
{
    printf("%-112s %s\n", what, ok ? "ok" : "FAIL");
    fails += !ok;
}

int main(void)
{
    boot();
    ble_start();                                          /* power-on (main_fm1.c) */
    check("power-on: the radio started once, inside radio_begin's hold (radio_quiet set when it ran)",
          hw.rf == 1u && hw.rf_unheld == 0u && hw.begins == 1u);
    check("power-on: BLE_READY when ble_start returns, the calibration logged, the store read", ble_state == BLE_READY &&
          hw.cal_logs == 2u && hw.store_loads == 1u && own.magic == OWN_MAGIC);
    radio_settle_end();
    bta_on();                                             /* BT AUDIO ON later: the radio found up */
    bta_on();
    check("BT AUDIO ON after the hold ended: no start-up again (one in all), no second radio_begin",
          hw.rf == 1u && hw.rf_unheld == 0u && hw.begins == 1u && ble_state == BLE_READY);
    ble_start();
    check("ble_start again (plat_ble_enable 1): nothing", hw.rf == 1u && hw.begins == 1u);

    boot();
    trims_ok = 0;
    ble_start();
    check("a radio that does not start: BLE_FAILED, not BLE_READY", ble_state == BLE_FAILED && hw.rf == 0u);
    radio_settle_end();
    trims_ok = 1;                                         /* (were it to start now, it would be outside the hold) */
    bta_on();
    check("then BT AUDIO ON: the audio stays off, the radio never started outside the hold",
          hw.rf == 0u && hw.rf_unheld == 0u && ble_state == BLE_FAILED);

    boot();                                               /* the last run crashed: no start at power-on */
    bta_on();
    check("no start at power-on: the first BT AUDIO ON starts the radio once, inside a hold of its own, then READY",
          hw.rf == 1u && hw.rf_unheld == 0u && hw.begins == 1u && ble_state == BLE_READY);
    printf("bt_own_start: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
