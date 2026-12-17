/* SPDX-License-Identifier: MPL-2.0 */
/* device/fm1_flash_regions.h through felucca-bsp's policy (chip/fm1_flash_policy.h FL_WRITE_OK, as the RAM driver
 * checks every erase and write): V15's protected sectors (0x93000..0x93FFF, 0xE9000..0xFBFFF) refused for an erase,
 * every page and any write that reaches into them; every other window fm1-base and the app use open.
 * -DFLASH_REGIONS_DEFAULT builds it on felucca-bsp's default list instead (the RED: the protected sectors open).
 * t_app_end_94 (LOOM-8 up U9, the app_end key): the install's area FM1B_INSTALL_OK, built once per slot
 * (-DFM1B_APP_END=0x93000u, and -DFM1B_APP_END=0x94000u -DFL_APP_END=0x94000u as tools/build.py slot_flags passes
 * them): 0x93000 is the app's with app_end 0x94000 and refused with 0x93000; 0x94000 (SMP_REG2), 0xE9000 and 0xEA000
 * refused for an install either way; the run-time driver's view unchanged (0x93000 refused: V15's factory settings,
 * or the app's code with the bigger slot) */
#include <stdint.h>
#include <stdio.h>
#ifndef FLASH_REGIONS_DEFAULT
#include "fm1_flash_regions.h"
#else
#define FM1B_FLASH_PROT0_LO 0x93000u
#define FM1B_FLASH_PROT0_HI 0x94000u
#define FM1B_FLASH_PROT1_LO 0xE9000u
#define FM1B_FLASH_PROT1_HI 0xFC000u
#endif
#include "fm1_flash_policy.h"
#ifndef FM1B_APP_END
#define FM1B_APP_END 0x93000u                      /* (the build's slot: none set, the normal app area) */
#endif
#ifndef FM1B_INSTALL_OK                            /* (before U9 no install gate here: the fixed area the update loader
                                                    * wrote, [0x4000, 0x93000), whatever app_end says: the RED) */
#define FM1B_INSTALL_OK(off, n) FL_IN(off, n, 0x4000u, 0x93000u)
#endif

static unsigned checks, fails;
static void want(int got, int exp, const char *what, uint32_t off, uint32_t n)
{
    checks++;
    if (!got != !exp) {
        fails++;
        if (fails <= 20)
            printf("FAIL %s %#x+%#x: %s\n", what, off, n, got ? "allowed" : "refused");
    }
}
static int prot(uint32_t off, uint32_t n)
{
    return !(off + n <= FM1B_FLASH_PROT0_LO || off >= FM1B_FLASH_PROT0_HI) ||
           !(off + n <= FM1B_FLASH_PROT1_LO || off >= FM1B_FLASH_PROT1_HI);
}
/* the install's area with this build's slot: [0x4000, FM1B_APP_END), and never SMP_REG2 nor V15's per-unit sectors */
static void t_app_end_94(void)
{
    const int big = FM1B_APP_END == 0x94000u;
    uint32_t s;
    unsigned f0 = fails;
    want(FM1B_INSTALL_OK(0x93000u, 0x1000u), big, "install: 0x93000's sector", 0x93000u, 0x1000u);
    want(FM1B_INSTALL_OK(0x93000u, 1u), big, "install: byte", 0x93000u, 1u);
    want(FM1B_INSTALL_OK(0x93FFFu, 1u), big, "install: byte", 0x93FFFu, 1u);
    want(FM1B_INSTALL_OK(0x92F00u, 0x200u), big, "install: across 0x93000", 0x92F00u, 0x200u);
    want(FM1B_INSTALL_OK(0x94000u, 1u), 0, "install: byte (SMP_REG2)", 0x94000u, 1u);
    want(FM1B_INSTALL_OK(0x94000u, 0x1000u), 0, "install: SMP_REG2's first sector", 0x94000u, 0x1000u);
    want(FM1B_INSTALL_OK(0x93F00u, 0x200u), 0, "install: across 0x94000", 0x93F00u, 0x200u);
    want(FM1B_INSTALL_OK(0xE9000u, 1u), 0, "install: byte (V15's Bluetooth data)", 0xE9000u, 1u);
    want(FM1B_INSTALL_OK(0xEA000u, 1u), 0, "install: byte (V15's voices)", 0xEA000u, 1u);
    want(FM1B_INSTALL_OK(0x4000u, 0x1000u), 1, "install: the app area's first sector", 0x4000u, 0x1000u);
    want(FM1B_INSTALL_OK(0x3F00u, 0x200u), 0, "install: across the head", 0x3F00u, 0x200u);
    want(FM1B_INSTALL_OK(0x4000u, FM1B_APP_END - 0x4000u), 1, "install: the whole app area", 0x4000u,
         FM1B_APP_END - 0x4000u);
    want(FM1B_INSTALL_OK(0x4000u, FM1B_APP_END - 0x3FFFu), 0, "install: one byte past the app area", 0x4000u,
         FM1B_APP_END - 0x3FFFu);
    for (s = 0x4000u; s < 0x100000u; s += 0x1000u)    /* every sector: the install's exactly [0x4000, app_end) */
        want(FM1B_INSTALL_OK(s, 0x1000u), s < FM1B_APP_END, "install: sector", s, 0x1000u);
    /* the run-time driver: 0x93000 never (V15's factory settings; with the bigger slot the app's own code), SMP_REG2 open
     * to the sample tools as before, V15's Bluetooth data and voices never */
    want(FL_WRITE_OK(0x93000u, 0x1000u), 0, "run time: 0x93000's sector", 0x93000u, 0x1000u);
    want(FL_WRITE_OK(0x94000u, 0x1000u), 1, "run time: SMP_REG2's first sector (the sample tools)", 0x94000u, 0x1000u);
    want(FL_WRITE_OK(0xE9000u, 1u), 0, "run time: byte", 0xE9000u, 1u);
    want(FL_WRITE_OK(0xEA000u, 1u), 0, "run time: byte", 0xEA000u, 1u);
    printf("t_app_end_94 (app_end %#x): %s\n", (unsigned)FM1B_APP_END, fails == f0 ? "ok" : "FAIL");
}

int main(void)
{
    uint32_t s, p;
    t_app_end_94();
    /* every 4 KiB sector of the data windows (0x93000..0xFEFFF): an erase, then each 256-byte page */
    for (s = 0x93000u; s < 0xFF000u; s += 0x1000u) {
        want(FL_WRITE_OK(s, 0x1000u), !prot(s, 0x1000u), "erase", s, 0x1000u);
        for (p = s; p < s + 0x1000u; p += 0x100u)
            want(FL_WRITE_OK(p, 0x100u), !prot(p, 0x100u), "page", p, 0x100u);
        want(FL_WRITE_OK(s + 0xF00u, 8u), !prot(s + 0xF00u, 8u), "record", s + 0xF00u, 8u);
    }
    /* the protected bytes named one by one (the owner's three addresses), and writes that reach into them */
    want(FL_WRITE_OK(0x93000u, 1u), 0, "byte", 0x93000u, 1u);
    want(FL_WRITE_OK(0xE9000u, 1u), 0, "byte", 0xE9000u, 1u);
    want(FL_WRITE_OK(0xEA000u, 1u), 0, "byte", 0xEA000u, 1u);
    want(FL_WRITE_OK(0x93FFFu, 1u), 0, "byte", 0x93FFFu, 1u);
    want(FL_WRITE_OK(0xFBFFFu, 1u), 0, "byte", 0xFBFFFu, 1u);
    want(FL_WRITE_OK(0x92F00u, 0x200u), 0, "across 0x93000", 0x92F00u, 0x200u);
    want(FL_WRITE_OK(0xE8F00u, 0x200u), 0, "across 0xE9000", 0xE8F00u, 0x200u);
    want(FL_WRITE_OK(0xFBF00u, 0x200u), 0, "across 0xFC000", 0xFBF00u, 0x200u);
    want(FL_WRITE_OK(0x93F00u, 0x200u), 0, "across 0x94000", 0x93F00u, 0x200u);
    /* the windows still open at their edges */
    want(FL_WRITE_OK(0x94000u, 0x1000u), 1, "XDATA0 first", 0x94000u, 0x1000u);
    want(FL_WRITE_OK(0xE8000u, 0x1000u), 1, "XDATA1 last below", 0xE8000u, 0x1000u);
    want(FL_WRITE_OK(0xFC000u, 0x1000u), 1, "globals", 0xFC000u, 0x1000u);
    want(FL_WRITE_OK(0xAB000u, 0x16000u), 1, "the resource region (app.h APP_RES_BASE, 22 sectors)", 0xAB000u, 0x16000u);
    want(FL_WRITE_OK(0xE4000u, 0x1000u), 1, "update staging", 0xE4000u, 0x1000u);
    /* never the app area or the head (unchanged from the default) */
    want(FL_WRITE_OK(0x4000u, 0x1000u), 0, "app area", 0x4000u, 0x1000u);
    want(FL_WRITE_OK(0x92000u, 0x1000u), 0, "app area end", 0x92000u, 0x1000u);
    want(FL_WRITE_OK(0x0u, 0x100u), 0, "head", 0x0u, 0x100u);
    want(FL_WRITE_OK(0xFF000u, 0x1000u), 0, "past the globals", 0xFF000u, 0x1000u);
    printf("flash regions: %u checks, %u failed\n", checks, fails);
    return fails != 0;
}
