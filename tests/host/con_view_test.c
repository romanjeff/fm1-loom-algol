/* SPDX-License-Identifier: GPL-3.0-only */
/* con_view (the plot's view of a snapshot) equals the rotated vectors con_tick computed, rounded from Q30 to Q15; con_project
 * (the Stars picture's perspective, flash and side of the plane). Needs -DCON_DEBUG (the engine's own x, y, z per star). Host only. */
#include <stdio.h>
#include <string.h>
#include "constellation.h"
#include "con_tables.h"

static int fails;
#define CHECK(c) do { if (!(c) && fails++ < 20) printf("FAIL line %d: %s\n", __LINE__, #c); } while (0)

static int16_t q15(int32_t q30)
{
    int32_t t = (q30 + 16384) >> 15;
    return (int16_t)(t > 32767 ? 32767 : t < -32768 ? -32768 : t);
}

static con_view_t vw(int x, int y, int z, int age)
{
    con_view_t v;
    v.x = (int16_t)x, v.y = (int16_t)y, v.z = (int16_t)z, v.age = (uint8_t)age;
    return v;
}

static void t_project_centre(void)   /* the sphere's centre is the picture's */
{
    con_view_t v[CON_MAX_STARS];
    con_px_t p[CON_MAX_STARS];
    memset(v, 0, sizeof v);
    v[0] = vw(0, 0, 0, 255);
    con_project(v, 1, 90, 66, 52, p);
    CHECK(p[0].x == 90 && p[0].y == 66);
    v[0] = vw(32767, 0, 0, 255);      /* the formulas, as written: x 1.25 r, y -0.95 r, z +0.42 r */
    v[1] = vw(0, 32767, 0, 255);
    v[2] = vw(0, 0, 32767, 255);
    v[3] = vw(-32768, -32768, -32768, 255);
    con_project(v, 4, 90, 66, 52, p);
    CHECK(p[0].x == 90 + 32767 * 52 * 5 / 4 / 32768 && p[0].y == 66);
    CHECK(p[1].x == 90 && p[1].y == 66 - 32767 * 52 * 19 / 20 / 32768);
    CHECK(p[2].x == 90 && p[2].y == 66 + 32767 * 52 * 21 / 50 / 32768);
    CHECK(p[3].x == 90 - 65 && p[3].y == 66 + 49 - 21);
}

static void t_project_up(void)       /* above the plane (y > 0) bright, on or below it dim */
{
    con_view_t v[CON_MAX_STARS];
    con_px_t p[CON_MAX_STARS];
    memset(v, 0, sizeof v);
    v[0] = vw(100, 1, -300, 255);
    v[1] = vw(100, -1, 300, 255);
    v[2] = vw(0, 0, 0, 255);
    v[3] = vw(0, 32767, 0, 255);
    v[4] = vw(0, -32768, 0, 255);
    con_project(v, 5, 90, 66, 52, p);
    CHECK(p[0].up == 1);
    CHECK(p[1].up == 0);
    CHECK(p[2].up == 0);
    CHECK(p[3].up == 1);
    CHECK(p[4].up == 0);
}

static void t_flash_decay(void)      /* 255 at the fire, 8 less a tick, gone at 32 ticks */
{
    static const uint8_t want[10] = {255, 247, 239, 231, 135, 127, 7, 0, 0, 0};
    static const uint8_t ages[10] = {0, 1, 2, 3, 15, 16, 31, 32, 33, 200};
    con_view_t v[CON_MAX_STARS];
    con_px_t p[CON_MAX_STARS];
    int a;
    memset(v, 0, sizeof v);
    for (a = 0; a < 10; a++)
        v[a] = vw(0, 0, 0, ages[a]);
    v[10] = vw(0, 0, 0, 254);
    v[11] = vw(0, 0, 0, 255);
    con_project(v, 12, 90, 66, 52, p);
    for (a = 0; a < 10; a++)
        CHECK(p[a].flash == want[a]);
    CHECK(p[10].flash == 0 && p[11].flash == 0);
}

static void t_view_idle(void)        /* the rest snapshot (phases 0, ages 255): every catalog at rest, nothing flashing */
{
    int cat, i;
    for (cat = 0; cat < CON_NUM_CATALOGS; cat++) {
        con_cfg_t cfg;
        uint32_t ph[3] = {0, 0, 0};
        uint8_t age[CON_MAX_STARS];
        con_view_t v[CON_MAX_STARS];
        con_px_t p[CON_MAX_STARS];
        memset(&cfg, 0, sizeof cfg);
        cfg.stars = &con_stars[con_cat_start[cat]];
        cfg.n_stars = (uint8_t)(con_cat_start[cat + 1] - con_cat_start[cat]);
        cfg.tilt[0] = 0x10000000u;
        memset(age, 255, sizeof age);
        con_view(&cfg, ph, age, v);
        con_project(v, cfg.n_stars, 90, 66, 52, p);
        for (i = 0; i < cfg.n_stars; i++)
            CHECK(p[i].flash == 0);
    }
}

int main(void)
{
    int cat, i;
    long k, checked = 0;

    for (cat = 0; cat < CON_NUM_CATALOGS; cat += 4) {
        con_cfg_t cfg;
        con_state_t s;
        con_event_t ev[CON_MAX_STARS];
        con_view_t v[CON_MAX_STARS];

        memset(&cfg, 0, sizeof cfg);
        cfg.stars = &con_stars[con_cat_start[cat]];
        cfg.n_stars = (uint8_t)(con_cat_start[cat + 1] - con_cat_start[cat]);
        cfg.rate[0] = 7000000; cfg.rate[1] = 5000000; cfg.rate[2] = 9000000;
        cfg.tilt[0] = 0x10000000u; cfg.tilt[2] = 0x20000000u;
        cfg.dens_thr = 65535u; cfg.spread = 1; cfg.base_vel = 100; cfg.poly = 8;
        con_reset(&s, &cfg, 0);
        for (k = 0; k < 3000; k++) {
            con_tick(&s, &cfg, (uint32_t)k, ev);
            con_view(&cfg, s.ph, s.age, v);
            for (i = 0; i < cfg.n_stars; i++) {
                CHECK(v[i].x == q15(con_dbg_x[i]));
                CHECK(v[i].y == q15(con_dbg_y[i]));
                CHECK(v[i].z == q15(con_dbg_z[i]));
                CHECK(v[i].age == s.age[i]);
                checked++;
            }
            for (; i < CON_MAX_STARS; i++)
                CHECK(v[i].x == 0 && v[i].y == 0 && v[i].z == 0);
        }
    }
    t_project_centre();
    t_project_up();
    t_flash_decay();
    t_view_idle();
    printf("con_view: %ld star poses compared; con_project: centre, up, flash decay, idle; %d failures\n", checked, fails);
    return fails != 0;
}
