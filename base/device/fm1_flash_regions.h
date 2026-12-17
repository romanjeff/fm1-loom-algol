/* SPDX-License-Identifier: MPL-2.0 */
/* The flash driver's write regions on the FM-1 (felucca-bsp chip/fm1_flash_policy.h FM1_FLASH_WRITE_REGIONS),
 * included by unity.c before fm1_flash.h.
 *
 * felucca-bsp's default list is the old Felucca layout, whose extra-data windows (0x93000..0x96FFF and
 * 0xE7000..0xFBFFF) hold sectors a V15 unit keeps and no package brings back: the factory settings sector
 * 0x93000..0x93FFF (55 AA AA 55), the per-unit Bluetooth data 0xE9000..0xE9FFF and the stock voices 0xEA000..0xFBFFF.
 * This list is the default with those ranges taken out, so the driver itself refuses an erase or a write there
 * (FL_ERR_RANGE), whatever a caller's own check says:
 *   0x94000..0x96FFF  PLAT_XDATA0 above the factory settings sector (LOOM-8's SMP_REG2: the sample tools)
 *   0x97000..0xDFFFF  the store (and an app's resource region in it)
 *   0xE0000..0xE4FFF  the update's staging
 *   0xE5000..0xE6FFF  the autosave
 *   0xE7000..0xE8FFF  PLAT_XDATA1 below the Bluetooth data
 *   0xFC000..0xFEFFF  the globals
 * The update loader (felucca-bsp loader/loader.c) has its own FL_RANGE_OK (loader/ldr_ranges.h); this file does not
 * change it.
 *
 * LOOM-8 up U9 (the app_end key, fm1-base 03fe71b: FM1B_APP_END, tools/build.py slot_flags): the app area is
 * [0x4000, FM1B_APP_END), 0x93000 or LOOM-8's 0x94000 (LOOM-8's four builds/ manifests: app_end). With 0x94000 the sector 0x93000 is the
 * app's last code sector, written by an install only (FM1B_INSTALL_OK, below: the area an app install writes, the
 * update loader's FL_APP_END and m-bootloader's MIDI mode); the run-time driver still never writes it (PROT0: V15's
 * factory settings sector with the normal slot, the app's own code with the bigger one). An install never writes
 * 0x94000..0x96FFF (SMP_REG2), 0xE9000 or 0xEA000; at run time only the sample tools write SMP_REG2.
 * Test: tests/flash_regions_test.c (every protected sector refused, every other window open; t_app_end_94, once per
 * slot). */
#pragma once
#include <stdint.h>
#ifdef FL_RANGE_OK
#error "fm1_flash_regions.h: fm1_flash_policy.h was included first (its default regions would hold)"
#endif
#ifndef FM1B_APP_END
#define FM1B_APP_END 0x93000u                      /* (as include/plat.h: the normal app area's end) */
#endif
_Static_assert(FM1B_APP_END == 0x93000u || FM1B_APP_END == 0x94000u,
               "LOOM-8's slots: 0x93000 or 0x94000 (SMP_REG2 starts at 0x94000; a bigger slot would take it)");
#define FM1B_FLASH_PROT0_LO 0x93000u               /* V15's factory settings sector, or (app_end 0x94000) the app's */
#define FM1B_FLASH_PROT0_HI 0x94000u               /* last code sector: never written at run time */
#define FM1B_FLASH_PROT1_LO 0xE9000u               /* V15's per-unit Bluetooth data and the stock voices */
#define FM1B_FLASH_PROT1_HI 0xFC000u
#define FM1_FLASH_WRITE_REGIONS(X) \
    X(0x94000u, 0x97000u) X(0x97000u, 0xE0000u) X(0xE0000u, 0xE5000u) \
    X(0xE5000u, 0xE7000u) X(0xE7000u, 0xE9000u) X(0xFC000u, 0xFF000u)
/* what an app install writes: [off, off + n) inside the app area [0x4000, FM1B_APP_END) (as FL_IN) */
#define FM1B_INSTALL_OK(off, n) ((uint32_t)(off) >= 0x4000u && (uint32_t)(off) <= (uint32_t)FM1B_APP_END && \
    (uint32_t)(n) <= (uint32_t)FM1B_APP_END - (uint32_t)(off))
/* no run-time region inside the app area (its code), whichever slot */
#define FM1B_RT_ABOVE_APP(lo, hi) && (lo) >= FM1B_APP_END && (lo) < (hi)
_Static_assert(1 FM1_FLASH_WRITE_REGIONS(FM1B_RT_ABOVE_APP), "a run-time write region inside the app area");
_Static_assert(!FM1B_INSTALL_OK(0x94000u, 1u) && !FM1B_INSTALL_OK(0xE9000u, 1u) && !FM1B_INSTALL_OK(0xEA000u, 1u) &&
               !FM1B_INSTALL_OK(0x93F00u, 0x200u) && !FM1B_INSTALL_OK(0x3F00u, 0x200u) &&
               FM1B_INSTALL_OK(0x93000u, 1u) == (FM1B_APP_END == 0x94000u),
               "an app install: [0x4000, app_end), never SMP_REG2 nor V15's per-unit sectors");
