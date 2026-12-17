/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 on fm1-base: the app's unity build (compiled into fm1-base's device/unity.c after the platform, and into its
 * simulator host/plat_host.c) and the glue between fm1-base's contract (app.h) and LOOM-8's parts: its drawing
 * (gfx_loom.c), the engine (engine.c; the DSP and the sequencer in dsp/ and seq/, their own -O2 units), the project
 * (project.c), the pages (pages.c), the input (ui.c), the user sample bank over USB (samples.c), and on the FM-1 its
 * platform extras (plat_loom.c: the second core, the profiler's clock, the supplies). */
#if !FM1B_USB_HOST
/* no USB MIDI host in this build (fm1.toml usb_host; every build manifest, builds/NAME.toml, sets it false: up U1):
 * nothing of the app may reach the host's calls, so a use outside its #if FM1B_USB_HOST (app.c usb_host_poll, ui.c
 * A_USB_HOST, pages.c's USB PORT row) is a build error, not 3.8 KB of dead flash. (The platform defines them before
 * the app: device/unity.c, host/plat_host.c.) */
#pragma GCC poison plat_usb_host plat_usb_host_state plat_usb_host_msg plat_usb_lost
#endif
#include "res.c"                                    /* the resource region's sections (fm1-base plat_res) */
#include "gfx_loom.c"
#include "engine.c"
#include "project.c"
#include "seq/plpages.c"                                    /* the Players pages' tables (pure; seq.c takes only the header) */
#include "seq/gen_edit.c"                                   /* the generator knobs over the packed record (pure) */
#include "seq/gen_drop.c"                                   /* the header tag and message for refused generator notes (pure) */
#if MOD_FUGUE
#include "seq/fugue.c"                                      /* the fugue machine's core (pure; sg_rng from song.c, an -O2 unit) */
#endif
#if MOD_FUGUE && FUGUE_LIVE && SONG_LIVE
#include "seq/fugue_glue.c"                                 /* the fugue's bar-rate glue (fugue Task 5b: the voice set, the bar
                                                             * table in slices; the interrupt's, from seq.c gens_boundary) */
#endif
#include "seq/euclid.h"                                     /* euclid_bake (the unit itself is an -O2 unit: fm1.toml) */
#include "seq/constellation.h"                              /* con_catalog_name, con_spin_text, ... */
#include "seq/style.h"                                     /* the song machine's style tables (seq/song.c, an -O2 unit) */
#include "pages.c"
#include "machpages.c"                                      /* HOME page 1 (every build) and the machine's page 2 */
#include "ui.c"
#include "midicc.c"
#include "samples.c"
#if XY_SELFTEST
#include "selftest.c"                               /* the device self-test (a dev build: XY_SELFTEST=1, up U12d) */
#endif
#ifndef PLAT_HOST
#include "plat_loom.c"
#else
static uint32_t render_t0(void);
static uint32_t render_pct(uint32_t t0, uint32_t n);
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
static void work_begin(void);
static int work_end(uint32_t n);
#endif
static int load_force = -1;             /* the script's "load N": the guard sees N %, -1 measured (host.c) */
#endif

_Static_assert(OBJ_NOBJ == 24 && OBJ_PROJ0 == 2, "the store map lists every object (APP_STORE_MAP)");
_Static_assert(SMP_REG0 >= 0xC1000u && SMP_REG0 + SMP_REG0_SIZE <= 0xDC000u && SMP_REG0 >= PLAT_DATA_LO,
               "the user sample bank's first window between the project slots and the panel calibration");
_Static_assert(SMP_REG1 >= PLAT_XDATA1_LO && SMP_REG1 + SMP_REG1_SIZE <= PLAT_XDATA1_HI &&
               SMP_REG2 >= PLAT_XDATA0_LO && SMP_REG2 + SMP_REG2_SIZE <= PLAT_XDATA0_HI,
               "the user sample bank's other windows: inside fm1-base's two extra windows (plat.h)");
_Static_assert(SMP_REG1 + SMP_REG1_SIZE <= 0xE9000u && SMP_REG2 >= 0x94000u,
               "the user sample bank stops short of V15's Bluetooth data and voices (0xE9000..) and factory settings (0x93000..0x93FFF)");
_Static_assert(SMP_REG2 >= FM1B_APP_END && FM1B_APP_END <= 0x94000u &&
               (FM1B_APP_END == 0x93000u || SMP_REG2 == FM1B_APP_END),
               "SMP_REG2 starts at app_end (up U9: builds/*.toml app_end 0x94000; the default simulator's 0x93000 below it)");
_Static_assert(SMP_HDR_USED <= SMP_BANK_HDR, "the bank's entries fit its header");

/* no store object (the calibration, the presets, the projects: APP_STORE_MAP, two sectors each) in a window of the
 * sample bank: nothing else writes there (checked at every start; the store's own checks are fm1-base's) */
static int store_clear_of_bank(void)
{
    static const uint32_t map[OBJ_NOBJ] = APP_STORE_MAP;
    for (int o = 0; o < OBJ_NOBJ; o++)
        for (int r = 0; r < SMP_NREG; r++)
            if (map[o] + 0x2000u > smp_reg_off(r) && map[o] < smp_reg_off(r) + smp_reg_size(r))
                return 0;
    return 1;
}

/* the lights: LOOM-8's (the unlit buttons glowing, keys dim, PLAY green or red) on fm1-base's plat_lights */
void loom_lights(uint32_t buttons, uint32_t keys, int glow, uint32_t dim_keys, int red)
{
    uint32_t play = 1u << B_PLAY, b = buttons, dim = glow ? ((1u << NB) - 1u) & ~buttons : 0u;
    if (!red) {                                     /* PLAY's green LED, unless recording */
        b = (b & ~play) | (buttons & play ? LED_PLAY_GREEN : 0u);
        dim = (dim & ~play) | (dim & play ? LED_PLAY_GREEN : 0u);
    }
    plat_lights(b, keys, dim, dim_keys & ~keys, glow || dim_keys ? 2 : 0);
}

/* ---- the contract */
#ifdef PLAT_HOST
static void host_prot_arm(void);                    /* (host.c: V15's protected sectors marked, for "expect protwrites") */
#endif
void app_init(void)
{
#ifdef PLAT_HOST
    host_prot_arm();                                /* (before anything of the app's touches the simulated flash) */
#endif
#ifndef PLAT_HOST
    plat_loom_init();
#endif
    {   /* the sample bank, read in place through its windows (none without the flash, or over a store object) */
        const uint8_t *reg[SMP_NREG];
        int ok = store_clear_of_bank();
        for (int r = 0; r < SMP_NREG; r++)
            reg[r] = ok ? plat_data(smp_reg_off(r)) : 0;
        smp_user_attach(reg);
#ifdef PLAT_HOST
        if (!ok) {
            printf("the sample bank's windows overlap a store object (APP_STORE_MAP)\n");
            exit(2);
        }
#endif
    }
    smp_user_scan();                                /* (an empty or torn bank: no samples; an old bank's user entries ignored) */
    d909_res_get = res_samples;                     /* the 909 cymbals' samples: the resource region (fm1.toml) */
    loom_large_load();                              /* the large type faces, from there too (a build with it) */
    loom_fonts_sync();                              /* B, M and L from there (a build without it: gfx_loom.c) */
#if XY_SELFTEST
    if (stx_boot_check()) {                          /* the self-test boot (selftest.c): no project, no presets, no engine,
                                                     * no second core, nothing saved */
        stx_boot_init();
        return;
    }
#endif
    project_load(project_last_slot());              /* the slot used last; defaults when nothing (or another format) is saved */
    presets_load();
    engine_init(&pats, proj_par);
    project_apply();
#ifndef PLAT_HOST
    if (!DEBUG_BUILD)                               /* a release: two cores, unless the second was given up */
        proj.one_core = (uint8_t)(plat_cpu2_barred() != 0);
    else if (plat_cpu2_barred() && !proj.one_core) {     /* it crashed (or was given up) with two cores: one from now on */
        proj.one_core = 1;
        project_save(proj_slot);                    /* written now, on one core, the project as it loaded;
                                                     * Setup > 2nd core turns it back on */
    }
    if (!proj.one_core && plat_cpu2_set(1) == 0)  /* the second core: at power-on, before the audio and the timers */
        engine_set_core2(plat_cpu2_run, plat_cpu2_wait);   /* (fm1-base's: a failure of it restarts the FM-1) */
#else
    engine_set_core2(plat_cpu2_run, plat_cpu2_wait);
#endif
}

void app_render(int32_t *lr, uint32_t n, uint32_t gain_q12)
{
    uint32_t t0 = render_t0(), pct;
#if XY_SELFTEST
    if (stx_boot) {                                  /* (the self-test boot: the engines not started, silence) */
        memset(lr, 0, 2u * n * sizeof lr[0]);
        return;
    }
#endif
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    int wl;
    work_begin();                                   /* (the simulator's count of the block's work: host.c) */
#endif
    engine_render(lr, n, gain_q12);
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    wl = work_end(n);
#endif
    pct = render_pct(t0, n);
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    if (wl >= 0)
        pct = (uint32_t)wl;
#endif
#ifdef PLAT_HOST
#ifdef PLAT_WEB
    pct = load_force >= 0 ? (uint32_t)load_force : 0u;   /* a browser's timing is not the FM-1's */
#else
    pct = load_force >= 0 ? (uint32_t)load_force : pct;
#endif
#endif
    engine_load(pct);                               /* the overload guard's input */
}

void app_panic(void)
{
#if XY_SELFTEST
    if (stx_boot)
        return;
#endif
    engine_transport(0);
    engine_panic();
}
void app_ui_init(void)                              /* boot; again after an update that did not happen, a restore */
{
#if XY_SELFTEST
    if (stx_boot)
        return;
#endif
    ui_init();
}
#if FM1B_USB_HOST
/* the USB MIDI host (Setup's USB PORT): what changed, said; a session's end releases the notes its keys held (off in
 * every build since up U1, builds/NAME.toml usb_host = false: its 3.8 KB of flash for the app; the default simulator,
 * app/fm1.toml, keeps it) */
static void usb_host_poll(void)
{
    static const char *const MSG[][2] = {{0, 0}, {"USB MIDI HOST", "plug in a powered hub"}, {"USB", "to a computer"},
                                         {"USB MIDI", "connected"}, {"NO USB MIDI", "on that device"},
                                         {"NOT SUPPORTED", "a low-speed device"}, {"USB MIDI", "lost"}};
    int m = plat_usb_host_msg();
    if (plat_usb_lost())
        for (int t = 0; t < NTRK; t++)
            engine_keys_off(t);
    if (m > USBH_MSG_NONE && m <= USBH_MSG_LOST) {
        if (m == USBH_MSG_NOMIDI || m == USBH_MSG_LOW || m == USBH_MSG_LOST)
            say_no(MSG[m][0], MSG[m][1]);
        else
            say(MSG[m][0], MSG[m][1]);
    }
}
#endif
void app_frame(void)
{
#if XY_SELFTEST
    stx_restart_due();                               /* (a SELFTEST 1D 0 / 1D 3 answered: the restart now) */
    if (stx_boot) {
        stx_frame();                                 /* the self-test boot: a case a pass, no UI */
        return;
    }
#endif
    plat_usb_audio_full(proj.usb_full);             /* Setup's USB AUDIO: follows the knob, or full */
#if FM1B_USB_HOST
    usb_host_poll();
#endif
    ui_frame();
}
#if XY_SELFTEST
void app_input_only(void)
{
    if (!stx_boot)                                   /* (the self-test boot: the keys do nothing) */
        ui_input_only();
}
void app_say(const char *a, const char *b)
{
    if (!stx_boot)
        ui_say(a, b);
}
void app_redraw(void)
{
    if (!stx_boot)
        ui_redraw();
}
#else
void app_input_only(void) { ui_input_only(); }
void app_say(const char *a, const char *b) { ui_say(a, b); }
void app_redraw(void) { ui_redraw(); }
#endif
int app_sysex(const uint8_t *p, uint32_t n) { return smp_frame(p, n); }

/* the BeatNick boot card: tools/splash_art.txt (tools/gen_splash.py) as 40 x 20 cells of Terminus 12, so its columns
 * line up as in a fixed-width editor; the title rows gold, the credit dim, '?' gold, the rest white, on black;
 * drawn in two 240 x 120 bands (the canvas's largest) */
#include "splash.h"
#define SPL_RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
void app_splash(void)
{
    const uint16_t bg = 0, ink = SPL_RGB(232, 232, 232), gold = SPL_RGB(242, 193, 78), dim = SPL_RGB(154, 147, 184),
                   red = SPL_RGB(240, 56, 48);           /* '@': a red star (Algol on Algol's card) */
    for (int band = 0; band < 2; band++) {
        cv_begin(240, 120, bg);
        for (int r = band * 10; r < band * 10 + 10; r++)
            for (int c = 0; SPL_TEXT[r][c]; c++) {
                char ch = SPL_TEXT[r][c];
                int k = 0;
                uint16_t col = ch == '@' ? red : r < 4 || ch == '?' ? gold : r == SPL_ROWS - 1 ? dim : ink;
                while (k < SPL_NGLYPH && SPL_CHARS[k] != ch)  /* (the device's libc has no strchr) */
                    k++;
                if (k == SPL_NGLYPH)                     /* a space: nothing to draw */
                    continue;
                for (int y = 0; y < 12; y++)
                    for (int x = 0; x < 6; x++)
                        if (SPL_GLYPH[k][y] >> (5 - x) & 1u)
                            cv_rect(c * 6 + x, (r - band * 10) * 12 + y, 1, 1, col);
            }
        cv_blit(0, (uint32_t)band * 120u);
    }
}

/* backup and restore over USB (fm1-base's backup.c): the slots and the presets as saved (LOOM-8 saves when asked:
 * what is not saved stays so); no saving while a backup streams; a restore: everything from the flash again */
int app_backup_playing(void) { return seq.playing != 0; }
void app_backup_flush(void) {}
void app_backup_hold(int on) { store_held = (uint8_t)(on != 0); }
void app_backup_restored(void)
{
#if XY_SELFTEST
    if (stx_boot)                                    /* (the self-test boot loads nothing: a normal boot will) */
        return;
#endif
    memset(stored_known, 0, sizeof stored_known);  /* (what project.c knew of the flash is stale) */
    slot_known = 0;
    if (project_load(proj_slot) != 0)
        proj_slot = 0;
    presets_load();
    after_load();
    ui.dirty = 0;
}

#ifdef PLAT_HOST
#include "host.c"                                   /* the host simulator's part: LOOM-8's checks and commands */
#endif

/* the platform's own code after this (fm1-base's main_fm1.c) draws with its own fonts again */
#undef felucca_font_t
#undef FONT_XS
#undef FONT_S
#undef FONT_B
#undef FONT_M
#undef FONT_L
#undef cv_begin
#undef cv_line
#undef cv_text
#undef text_w
#undef draw_text_box
