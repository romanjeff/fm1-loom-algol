/* SPDX-License-Identifier: MPL-2.0 */
/* The update loader's write ranges: loader.c's FL_RANGE_OK, tests/ldr_pipe.c's harness and tests/ldr_bounds_test.c's
 * flash model share them (LOOM-8 sm B2-0: the harness had a stale copy that still let it write 0x93000 and
 * 0xE9000..0xFBFFF), and so does ldr_core.c's ldr_protected (the finish, the slot switch).
 * LOOM-8 (sm B1 fix 1; up U9, the app_end key: fm1-base 03fe71b, felucca-bsp 2bd9dbe): an app install writes the app
 * area [0x4000, FL_APP_END) (0x93000, or the build's bigger slot: LOOM-8's 0x94000) and the update's staging up to V15's
 * Bluetooth data [0xE0000, 0xE9000) (the records the loader clears: its own 0xE4F00, the stock firmware's 0xE8F00), and
 * besides those only inside the one window ldr_core.c opens (ldr_res_window: the package's resource region in the data
 * area, a slot switch's erases). Never, window or not (LDR_PROTECTED):
 *   [FL_APP_END, 0x97000)  what is left of XDATA0 above the app area: with the 0x93000 slot V15's factory settings
 *                          sector 0x93000..0x93FFF (no package brings it back) and 0x94000..0x96FFF; with LOOM-8's
 *                          0x94000 slot its sample bank's SMP_REG2 0x94000..0x96FFF (written only by the sample tools)
 *   [0xE9000, 0xFC000)     V15's per-unit Bluetooth data 0xE9000..0xE9FFF and the stock voices 0xEA000..0xFBFFF
 * No update record lives in them (ldr_core.c's ldr_finish skips them before it reads them). Before U9 the fixed ranges
 * also let the finish clear a record in 0x94000..0x96FFF; SMP_REG2 is out now, as the plan's protected set says. */
#ifndef LDR_RANGES_H
#define LDR_RANGES_H
#include <stdint.h>
#ifndef FL_APP_END
#define FL_APP_END 0x93000u                     /* (chip/fm1_flash_policy.h's default: the normal app area's end) */
#endif
/* [off, off + n) inside [lo, hi): as chip/fm1_flash_policy.h's FL_IN */
#define LDR_IN(off, n, lo, hi) ((uint32_t)(off) >= (uint32_t)(lo) && (uint32_t)(off) <= (uint32_t)(hi) && \
    (uint32_t)(n) <= (uint32_t)(hi) - (uint32_t)(off))
/* [off, off + n) meets [lo, hi) (n > 0, lo < hi: an empty range meets nothing; no sum that could wrap) */
#define LDR_MEETS(off, n, lo, hi) ((uint32_t)(n) != 0u && (uint32_t)(lo) < (uint32_t)(hi) && \
    (uint32_t)(off) < (uint32_t)(hi) && \
    ((uint32_t)(off) >= (uint32_t)(lo) || (uint32_t)(lo) - (uint32_t)(off) < (uint32_t)(n)))
#define LDR_XD0_LO (FL_APP_END < 0x97000u ? FL_APP_END : 0x97000u)   /* (XDATA0 above the app area; none from 0x97000) */
#define LDR_PROTECTED(off, n) (LDR_MEETS(off, n, LDR_XD0_LO, 0x97000u) || LDR_MEETS(off, n, 0xE9000u, 0xFC000u))
#define LDR_FIXED_OK(off, n) (LDR_IN(off, n, 0x4000u, FL_APP_END) || LDR_IN(off, n, 0xE0000u, 0xE9000u))
#define LDR_RANGE_OK(off, n, win_lo, win_hi) (!LDR_PROTECTED(off, n) && \
    (LDR_FIXED_OK(off, n) || ((win_hi) && LDR_IN(off, n, win_lo, win_hi))))
_Static_assert((!LDR_RANGE_OK(0x94000u, 1u, 0u, 0u) && !LDR_RANGE_OK(0x96FFFu, 1u, 0u, 0u) &&
                !LDR_RANGE_OK(0x93F00u, 0x200u, 0u, 0u) && !LDR_RANGE_OK(0x94000u, 0x1000u, 0x4000u, 0xFC000u)) ||
               FL_APP_END > 0x97000u, "the loader's ranges: SMP_REG2 out, a window never opens it");
_Static_assert(!LDR_RANGE_OK(0xE9000u, 1u, 0u, 0u) && !LDR_RANGE_OK(0xEA000u, 1u, 0u, 0u) &&
               !LDR_RANGE_OK(0xFBFFFu, 1u, 0u, 0u) && !LDR_RANGE_OK(0xE8F00u, 0x200u, 0u, 0u) &&
               !LDR_RANGE_OK(0xE9000u, 1u, 0x4000u, 0xFC000u) && !LDR_RANGE_OK(0xEA000u, 1u, 0x4000u, 0xFC000u),
               "the loader's ranges: V15's Bluetooth data and voices out, a window never opens them");
_Static_assert(LDR_RANGE_OK(0x93000u, 0x1000u, 0u, 0u) == (FL_APP_END > 0x93000u) &&
               LDR_RANGE_OK(0x95000u, 0x1000u, 0u, 0u) == (FL_APP_END > 0x95000u),
               "XDATA0's sectors: the app's below FL_APP_END, never written above it");
_Static_assert(LDR_FIXED_OK(0xE8F00u, 80u) && LDR_FIXED_OK(0xE4000u, 0x1000u) && LDR_FIXED_OK(0x4000u, 0x1000u) &&
               LDR_FIXED_OK(0x4000u, FL_APP_END - 0x4000u) && !LDR_FIXED_OK(0x4000u, FL_APP_END - 0x3FFFu) &&
               !LDR_FIXED_OK(0x3F00u, 0x200u), "the app area and the update records in, the head out");
#endif
