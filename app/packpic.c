/* SPDX-License-Identifier: MPL-2.0 */
/* The Fiber Art pictures (Fiber Art Task 9; the owner's picks at checkpoint 1): on the Engine page of a kit, a key whose
 * model is a Fiber Art one shows its picture in place of the pads. Included by pages.c (its theme, boxes and lines),
 * before draw_engine; built for size (tools/size_fns.py SIZE_FILES). Each is drawn from the key's eight knobs (page 1,
 * then page 2) and the voice's view (engine_pk_view: the phase 0..255 through the gap to the next onset, the onsets so
 * far, the level, the flags), plus one clock of its own: the milliseconds since the onsets last rose (a flash, a fall).
 *   sewing:   a cartoon machine, 3/4 of the width: the needle down at an onset, up half a gap later; the fabric steps a
 *             stitch along while it is up, the stitches behind (spaced by wobble); the handwheel turns once a stitch;
 *             a flash at the strike (click); the hum's arcs round the pillar (hum)
 *   scissors: the blades closing at each snip, open half a gap later; the cloth moves on under them a mark a snip (a
 *             moving cut line: the cut behind, the newest marks at the blades, as long as the snips go on), the cut as
 *             heavy as the fabric; the blades' shade and glint the blade's; a burst where they close
 *   punch:    a drive punch on leather struck by a mallet: down at the onset, the tube driven in as deep as the thud,
 *             the hole; the ring's arcs; the crack's spark
 *   knitting: two needles meeting at each click (a pair: both swing; single: one), a ball of yarn feeding the right
 *             needle, a loop on it each onset (one to three, round again while held); the needles' shade wood .. steel
 *             (material); "click" / "clack" (a pair's every second)
 * Everything is in a 220 x 90 frame scaled to the band (large type: 56 px tall, the frame centred), integer geometry.
 * The work a frame does is bounded by the counts drawn (18 stitches, 9 snip marks, 3 loops): tests/scenarios/live/
 * fiber_pics.xy measures it (packwork: the pixels blended; packfill: the pixels filled).
 * PhotoSynthesis' (the ps plan's Task 8, layout A of each; built only with the pack live, PHOTO_LIVE): the shutter as a
 * camera (ps-sh2, the owner's pick F2 + L2: a medium-format body, its gate through the lens; a rangefinder, its iris),
 * the flash's speedlight (a flashbulb's dish), the advance's lever and frame counter, the
 * rewind's cassette and crank; tests/scenarios/live/photo_pics.xy. */
#if MOD_FIBER || MOD_PHOTO                           /* (ps P1: either pack; a PhotoSynthesis key not live, a
                                                      * placeholder: pp_photo) */
#include "dsp/pack_fiber.h"

typedef struct {
    const uint8_t *k;                                /* the eight knobs, 0..127 */
    int32_t ev, train, ph, lvl, run, age;            /* onsets; a train running; phase 0..255; level 0..255; a voice;
                                                      * ms since an onset (1023: long ago) */
    uint16_t ink;
#if MOD_PHOTO && PHOTO_LIVE
    int32_t fl;                                      /* the view's flags (PKV_*: the rewind's zip is core b) */
#endif
} pp_t;
static struct {
    int32_t ox, oy, h;                               /* the frame: its left, its top, its height (90: 1 px a unit) */
    uint32_t t_ev;                                   /* plat_ms when the onsets last rose */
    int32_t on, age, who;                            /* the onsets, unwrapped (the voice's count stops at 255: past it a
                                                      * train's phase wrap is one more); ms since one; the track and key shown */
    uint8_t pev, pph, idle, have;                    /* the voice's onsets and phase last seen; no voice then; an onset seen */
#if MOD_PHOTO && PHOTO_LIVE
    int32_t hits;                                    /* the hits (a new voice +1, unwrapped; on another track or key, 1 if
                                                      * its voice runs, else 0): the advance's frame counter */
    int32_t gap;                                     /* ms between the onsets' last two rises, as the frames saw them (0 at
                                                      * a new voice; at most 1023): the shutter's a-to-b */
    pk_view_t lv;                                    /* the voice's last view while it ran (lv.events 0: none; another
                                                      * track or key clears it): a picture's tail after its voice ends */
#endif
} pq = {0, 0, 90, 0, 0, 1023, -1, 0, 0, 1, 0};
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
static struct { uint32_t n, work, fill; int32_t pose, ev, flash, hits, age, clear; uint8_t ph, lvl, fl; } pp_dbg;   /* (host.c's probes) */
#define PP_FILL(n) (pp_dbg.fill += (uint32_t)(n))
#else
#define PP_FILL(n) ((void)0)
#endif

/* the clock, every frame the picture is on show (draw_engine, before its hash): the onsets unwrapped (pq.on) and the ms
 * since they last rose (pq.age, at most 1023). who: the track and key shown; another one starts afresh (no flash for a
 * voice already running). Called again in one frame it changes nothing */
static int32_t pp_tick(const pk_view_t *v, int32_t who)
{
    uint32_t now = plat_ms();
    int up = 0;
    if (who != pq.who) {
        pq.who = who;
        pq.on = v->events;
        pq.have = 0;
#if MOD_PHOTO && PHOTO_LIVE
        pq.hits = v->events != 0;                    /* a voice running is a hit (as pq.on takes its onsets), whether the
                                                      * tap that selects the key shows its onset in this frame or the next */
        pq.lv.events = 0;
#endif
    } else if (v->events && (v->events < pq.pev || pq.idle)) {   /* a new voice */
        pq.on = v->events;
        up = 1;
#if MOD_PHOTO && PHOTO_LIVE
        pq.hits++;
        pq.have = 0;                                 /* (no gap: up sets it again) */
#endif
    } else if (v->events > pq.pev) {
        pq.on += v->events - pq.pev;
        up = 1;
    } else if (v->events == 255 && (v->flags & PKV_TRAIN) && v->phase + 128 < pq.pph) {   /* (past the count's end) */
        pq.on++;
        up = 1;
    }
    if (up) {
#if MOD_PHOTO && PHOTO_LIVE
        pq.gap = !pq.have ? 0 : now - pq.t_ev < 1023u ? (int32_t)(now - pq.t_ev) : 1023;
#endif
        pq.t_ev = now;
        pq.have = 1;
    }
    pq.pev = v->events;
    pq.pph = v->phase;
    pq.idle = v->events == 0;
#if MOD_PHOTO && PHOTO_LIVE
    if (v->events)
        pq.lv = *v;
#endif
    now -= pq.t_ev;
    pq.age = pq.have && now < 1023u ? (int32_t)now : 1023;
    return pq.age;
}

/* frame units to pixels; r sin / r cos of a in 1/1024 turns (SIN32, interpolated) */
static int32_t pku(int32_t v) { return v * pq.h / 90; }
static float pkx(int32_t v) { return (float)pq.ox + (float)(v * pq.h) * (1.0f / 90.0f); }
static float pky(int32_t v) { return (float)pq.oy + (float)(v * pq.h) * (1.0f / 90.0f); }
static int32_t pksn(int32_t r, int32_t a)
{
    uint32_t i = (uint32_t)a >> 5 & 31u, f = (uint32_t)a & 31u;
    return r * (SIN32[i] * (int32_t)(32u - f) + SIN32[(i + 1u) & 31u] * (int32_t)f) / 3200;
}
static int32_t pkcs(int32_t r, int32_t a) { return pksn(r, a + 256); }
static int32_t pksm(int32_t a, int32_t b, int32_t x)   /* smoothstep a..b, 0..256 */
{
    int32_t t = x <= a ? 0 : x >= b ? 256 : (x - a) * 256 / (b - a);
    return t * t * (768 - 2 * t) >> 16;
}
static uint16_t pkfade(uint16_t c, int32_t a) { return col_mix(K_BG, c, (uint32_t)(a < 0 ? 0 : a > 256 ? 256 : a)); }
/* a line (w: quarter pixels at 90 tall), a soft dot (r: quarter pixels; a/256), a rounded box (frame units) */
static void pkl(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c, int32_t w)
{
    w = pku(w);
    cv_linef(pkx(x0), pky(y0), pkx(x1), pky(y1), c, (float)(w < 4 ? 4 : w) * 0.25f);
}
static void pkd(int32_t x, int32_t y, int32_t r, uint16_t c, int32_t a)
{
    cv_dota(pkx(x), pky(y), (float)pku(r) * 0.25f, c, (uint32_t)a);
}
static void pkb(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c)
{
    int32_t X = pq.ox + pku(x), Y = pq.oy + pku(y), W = pq.ox + pku(x + w) - X, H = pq.oy + pku(y + h) - Y;
    PP_FILL(W * H);
    cv_round(X, Y, W > 0 ? W : 1, H > 0 ? H : 1, pku(r), c);
}
static void pkrim(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t line, uint16_t fill)   /* a rim, then the fill */
{
    pkb(x - 1, y - 1, w + 2, h + 2, r + 1, line);
    pkb(x, y, w, h, r, fill);
}
static void pkarc(int32_t cx, int32_t cy, int32_t r, int32_t a0, int32_t a1, uint16_t c, int32_t w)   /* a0..a1: 1/1024 turns */
{
    for (int32_t a = a0; a < a1; a += 64)
        pkl(cx + pkcs(r, a), cy + pksn(r, a), cx + pkcs(r, a + 64 < a1 ? a + 64 : a1), cy + pksn(r, a + 64 < a1 ? a + 64 : a1), c, w);
}
static void pkburst(int32_t x, int32_t y, int32_t r, uint16_t c)   /* eight rays: a strike */
{
    for (int32_t a = 30; a < 1024; a += 128)
        pkl(x + pkcs(r, a) / 3, y + pksn(r, a) / 3, x + pkcs(r, a), y + pksn(r, a), c, 5);
}
static int32_t pkfl(const pp_t *s, int32_t ms) { return s->ev && s->age < ms ? 256 - s->age * 256 / ms : 0; }   /* a flash's fade */

/* ---- sewing: the pillar at the left (the handwheel on it), the arm over the throat (a spool on top), the head at the
 * right with the needle bar and the presser foot, the bed under, the fabric on it running into the throat */
static const uint8_t SEW_BODY[4][5] = {{27, 6, 165, 22, 9}, {27, 6, 28, 81, 9}, {164, 6, 28, 32, 7}, {27, 70, 165, 17, 6}};
static void pp_fillet(int32_t x, int32_t y, int32_t sx, int32_t r)   /* the throat's corner at x, y rounded (sx: into it) */
{
    int32_t cx = x + sx * (r + 2), cy = y + r + 2;
    pkb(sx > 0 ? x : cx, y, r + 2, r + 2, 0, K_PANEL2);
    pkd(cx, cy, 4 * r, K_BG, 256);
    pkarc(cx, cy, r + 1, sx > 0 ? 512 : 768, sx > 0 ? 768 : 1024, K_DIM, 7);
}
static int32_t pk_sew(const pp_t *s)
{
    int32_t d = s->train ? 128 + pkcs(128, s->ph << 2) : 0, tip = 51 + 21 * d / 256, nx = 179, wh = s->train ? s->ph << 2 : 0;
    int32_t adv = s->train ? pksm(64, 192, s->ph) : s->ev ? 256 : 0, wob = s->k[5] * 4 / 127, f = pkfl(s, 80), c = s->k[3];
    for (int p = 0; p < 2; p++)                      /* the body: every part's rim, then every part's fill */
        for (int i = 0; i < 4; i++) {
            const uint8_t *b = SEW_BODY[i];
            int32_t g = p ? 0 : 2;
            pkb(b[0] - g, b[1] - g, b[2] + 2 * g, b[3] + 2 * g, b[4] + g, p ? K_PANEL2 : K_DIM);
        }
    pp_fillet(55, 28, 1, 10);
    pp_fillet(164, 28, -1, 6);
    pkb(55, 65, 137, 5, 0, col_mix(K_PANEL2, K_DIM, 70));   /* the fabric */
    for (int32_t j = 0; j < s->ev && j < 18; j++) {          /* the stitches: the newest at the needle */
        int32_t x = nx - ((j * 256 + adv) * 11 >> 8) + pksn(wob, (s->ev - 1 - j) * 633);
        if (x < 60)
            break;
        pkl(x - 3, 65, x + 3, 65, s->ink, 8);
    }
    pkrim(52, 0, 7, 6, 2, K_TEXT, s->ink);                    /* the spool and its thread */
    pkl(58, 3, nx - 4, 12, K_DIM, 4);
    pkl(nx - 4, 12, nx, tip - 3, K_DIM, 4);
    pkl(nx + 7, 38, nx + 7, 61, K_LINE, 12);                  /* the presser foot */
    pkb(nx - 2, 61, 16, 3, 0, K_DIM);
    pkl(nx, 38, nx, tip - 6, K_DIM, 12);                      /* the needle bar, the needle */
    pkl(nx, tip - 14, nx, tip, K_TEXT, 8);
    pkd(41, 42, 34, K_TEXT, 256);                             /* the handwheel, a turn a stitch */
    pkd(41, 42, 27, K_PANEL, 256);
    pkl(41, 42, 41 + pkcs(6, wh), 42 + pksn(6, wh), K_TEXT, 6);
    if (f)                                                   /* the strike, by the click knob */
        pkd(nx, 65, 6 + (77 + c * 179 / 127) * f / 4096, K_NOW, f * (102 + c * 154 / 127) / 256);
    if (s->run && s->k[2] > 5)                               /* the hum, round the pillar */
        for (int32_t i = 0; i <= s->k[2] * 2 / 127; i++)
            pkarc(41, 42, 17 + 4 * i, 400, 624, pkfade(K_NOW, 90 + s->k[2] * 166 / 127), 6);
    return d;
}

/* ---- scissors: a pair of blades about a screw at px (64 long, the handles 20), half-open th (1/1024 turns); the cloth
 * under them moves left a mark (9) a snip while they open */
static int32_t pk_snip(const pp_t *s)
{
    int32_t done = s->ev, bl = s->k[1], fab = s->k[2], f = pkfl(s, 80);
    int32_t adv = (s->train ? pksm(0, 128, s->ph) : 0) * 9 / 256, px = 76, xe = px + 46;
    int32_t th = s->train ? 69 * (128 - pkcs(128, s->ph << 2)) / 256 : done ? 0 : 34, ht = th + 61;
    uint16_t col = col_mix(K_DIM, K_TEXT, (uint32_t)bl * 2u);
    pkl(xe, 47, 214, 47, K_FAINT, 4);                        /* the cloth ahead, faint; the cut behind, the fabric's weight */
    if (done > 0) {
        pkl(6, 47, xe, 47, K_TEXT, 4 + fab * 10 / 127);
        for (int32_t x = 8 + (3 - (done * 9 + adv) % 3) % 3; fab > 45 && x < xe; x += 3)   /* (denim: woven, moving) */
            pkl(x, 45 - fab / 64, x + 2, 49 + fab / 64, K_FAINT, 4);
    }
    for (int32_t j = 0; j < done && j < 9; j++)              /* a mark a snip, the newest at the blades (the cores alternate) */
        pkl(xe - 9 * j - adv, 40, xe - 9 * j - adv, 44, ((done - 1 - j) & 1) ? K_TEXT : s->ink, 6);
    for (int32_t sg = -1; sg <= 1; sg += 2) {                /* the blades (the upper rises), the handles, their rings */
        int32_t ex = px + pkcs(64, th), ey = 47 + sg * pksn(64, th), rx = px - pkcs(25, ht), ry = 47 - sg * pksn(25, ht);
        pkl(px - pkcs(20, ht), 47 - sg * pksn(20, ht), px, 47, col, 9);
        pkl(px, 47, (2 * px + ex) / 3, (94 + ey) / 3, col, 17);
        pkl((2 * px + ex) / 3, (94 + ey) / 3, (px + 2 * ex) / 3, (47 + 2 * ey) / 3, col, 11);
        pkl((px + 2 * ex) / 3, (47 + 2 * ey) / 3, ex, ey, col, 5);
        if (bl > 64)                                         /* bright blades: a glint along them */
            pkl((3 * px + 2 * ex) / 5, (141 + 2 * ey) / 5 - sg, (px + 19 * ex) / 20, (47 + 19 * ey) / 20 - sg, pkfade(K_NOW, (bl - 64) * 4), 4);
        pkd(rx, ry, 20, K_DIM, 256);
        pkd(rx, ry, 13, K_BG, 256);
    }
    pkd(px, 47, 7, K_TEXT, 256);
    if (f)
        pkburst(xe, 47, (2 + 8 * (77 + bl * 179 / 127) / 256) * (102 + f * 154 / 256) / 256, pkfade(K_NOW, f));
    return th * 256 / 69;
}

/* ---- punch: the board, the leather on it (dented under the punch), the drive punch, the mallet about the hand */
static int32_t pk_punch(const pp_t *s)
{
    int32_t thud = s->k[0], crack = s->k[1], ring = s->k[2], cx = 92, ly = 68;
    int32_t lift = s->train ? pksm(0, 90, s->ph) * (256 - pksm(205, 255, s->ph)) / 256 : s->ev ? pksm(0, 200, s->age) : 256;
    int32_t dep = s->ev ? (2 + 9 * thud / 127) * (256 - pksm(0, 90, s->age)) / 256 : 0, yb = ly + dep, yt = yb - 26;
    int32_t th = 154 * lift / 256, px = cx + 27, py = yt - 12, f = pkfl(s, 70);
    int32_t hx = px + pkcs(-27, th) - pksn(5, th), hy = py + pksn(-27, th) + pkcs(5, th), dx = px - hx, dy = py - hy;
    int32_t amp = s->lvl * (77 + ring * 179 / 127) / 256 * (256 - pksm(0, 120 + 700 * ring / 127, s->age)) / 256;
    pkrim(22, 76, 158, 8, 3, K_DIM, col_mix(K_PANEL2, K_DIM, 80));   /* the board */
    pkb(26, ly, 150, 8, 0, K_PANEL2);                                /* the leather, its top edge dented */
    for (int32_t x = -9; dep && x <= 9; x++)
        pkb(cx + x, ly, 1, dep * (81 - x * x) / 81, 0, K_BG);
    pkl(26, ly, cx - 9, ly, K_DIM, 6);
    pkl(cx - 9, ly, cx - 3, yb, K_DIM, 6);
    pkl(cx + 3, yb, cx + 9, ly, K_DIM, 6);
    pkl(cx + 9, ly, 176, ly, K_DIM, 6);
    pkrim(cx - 4, yb - 20, 8, 20, 1, K_TEXT, K_PANEL);              /* the punch: its tube, its struck head */
    pkl(cx - 4, yb - 13, cx + 4, yb - 13, K_DIM, 4);
    pkrim(cx - 6, yt, 12, 6, 2, K_TEXT, col_mix(K_DIM, K_TEXT, 120));
    pkl(hx - dx / 5, hy - dy / 5, px + dx / 2, py + dy / 2, K_TEXT, 18);   /* the mallet: its handle, its head across it */
    pkl(hx, hy, px + dx / 2, py + dy / 2, s->ink, 13);
    pkl(hx + dy * 7 / 27, hy - dx * 7 / 27, hx - dy * 7 / 27, hy + dx * 7 / 27, K_TEXT, 44);
    pkl(hx + dy * 6 / 27, hy - dx * 6 / 27, hx - dy * 6 / 27, hy + dx * 6 / 27, K_DIM, 32);
    if (s->ev) {
        pkb(cx - 3, ly, 6, 8 * (77 + thud * 179 / 127) / 256, 0, K_BG);   /* the hole */
        if (ring > 4 && amp > 5) {                                   /* the ring */
            pkarc(cx, yt + 3, 13, 410, 614, pkfade(K_NOW, amp), 6);
            pkarc(cx, yt + 3, 13, -102, 102, pkfade(K_NOW, amp), 6);
        }
        if (f && crack)                                              /* the crack's spark */
            pkburst(cx, ly, (2 + 8 * crack / 127) * (102 + f * 154 / 256) / 256, pkfade(K_NOW, f));
    }
    return lift;
}

/* ---- knitting: two needles standing from x 61 and 115 (76 long), a ball of yarn at the right */
static void pp_needle(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t m, uint16_t c)
{
    pkl(x0, y0, x1, y1, c, 14 - 6 * m / 127);
    pkd(x0, y0, 10 - 2 * m / 127, c, 256);            /* the cap, the point */
    pkd(x1, y1, 5, K_TEXT, 256);
}
static int32_t pk_knit(const pp_t *s)
{
    int32_t m = s->k[1], pair = s->k[2] != 0, f = pkfl(s, 90);
    int32_t c = s->train ? 128 + pkcs(128, s->ph << 2) : s->ev ? 256 - pksm(0, 200, s->age) : 0;
    int32_t t1 = 23 + c * (pair ? 37 : 78) / 256, t2 = pair ? t1 : 23, tip = 87 - pkcs(76, pair ? 60 : 101);
    int32_t tx[2] = {61 + pksn(76, t1), 115 - pksn(76, t2)}, ty[2] = {87 - pkcs(76, t1), 87 - pkcs(76, t2)};
    int32_t ex = 115 + (tx[1] - 115) * 3 / 10, ey = 87 + (ty[1] - 87) * 3 / 10, qx = (169 + ex) / 2, qy = (62 > ey ? 62 : ey) + 10;
    int32_t lx = 169, ly = 62;
    uint16_t nc = col_mix(col_mix(theme->ink[2], K_BG, 70), K_TEXT, (uint32_t)m * 2u);
    pkd(180, 73, 64, s->ink, 256);                    /* the ball, wound */
    pkd(180, 73, 58, col_mix(s->ink, K_BG, 150), 256);
    for (int32_t i = 0; i < 3; i++)
        pkl(180 + pkcs(14, 82 + 317 * i), 73 + pksn(14, 82 + 317 * i), 180 + pkcs(14, 430 + 317 * i), 73 + pksn(14, 430 + 317 * i),
           pkfade(K_BG, 154), 4);
    for (int32_t i = 1; i <= 10; i++) {              /* the yarn: a sag from the ball to the right needle */
        int32_t x = (169 * (10 - i) * (10 - i) + 2 * qx * i * (10 - i) + ex * i * i) / 100;
        int32_t y = (62 * (10 - i) * (10 - i) + 2 * qy * i * (10 - i) + ey * i * i) / 100;
        pkl(lx, ly, x, y, s->ink, 7);
        lx = x;
        ly = y;
    }
    pp_needle(61, 87, tx[0], ty[0], m, nc);
    pp_needle(115, 87, tx[1], ty[1], m, nc);
    for (int32_t n = 0; n < 2; n++)                  /* the stitches: three on the left, one an onset on the right */
        for (int32_t i = 0; i < (n ? (s->ev ? (s->ev - 1) % 3 + 1 : 0) : 3); i++) {
            int32_t x0 = n ? 115 : 61, t = 128 + 36 * i;
            pkarc(x0 + (tx[n] - x0) * t / 256, 87 + (ty[n] - 87) * t / 256, 4, 0, 1024, n ? s->ink : col_mix(s->ink, K_BG, 110), 7);
        }
    if (f) {
        pkburst(88, tip, (2 + 7 * (128 + m) / 255) * (102 + f * 154 / 256) / 256, pkfade(K_NOW, f));
        text_c((int32_t)pkx(88), (int32_t)pky(tip) - 16, &FONT_XS, pair && !(s->ev & 1) ? "clack" : "click", pkfade(K_TEXT, f));
    }
    return c;
}

#if MOD_PHOTO && PHOTO_LIVE
/* ---- PhotoSynthesis' pictures (the ps plan's Task 8; layout A of each, the owner's pick at checkpoint 2: the mock-ups
 * in docs/superpowers/mockups/photo). The knob strip says the numbers (photo_knob_text): a picture keeps only the
 * shutter's speed and the advance's counter as text. Where the sound is faster than a frame, the picture's own slow
 * motion */
#include "dsp/pack_photo.h"                          /* (photo_speed_band, photo_knob_text) */
static uint16_t ps_light(const pp_t *s) { return col_mix(s->ink, K_TEXT, 110); }   /* light through the gate */
/* a disc as a rounded box (its corners blended: 4 r^2 px of packwork, about a pkd's; keep r <= ~24, rings by pkarc) */
static void ps_disc(int32_t x, int32_t y, int32_t r, uint16_t c) { pkb(x - r, y - r, 2 * r, 2 * r, r, c); }
#ifdef GFX_AUDIT
/* (host only: host.c's packclear) the squared distance in px from a canvas point to a label's ink box (its pixels' extent;
 * the audit's boxes are on the screen: y less cv_oy) */
static float ps_d2(float x, float y, const ga_box_t *b)
{
    float y0 = (float)(b->y0 - cv_oy), y1 = (float)(b->y1 + 1 - cv_oy);
    float dx = x < (float)b->x0 ? (float)b->x0 - x : x > (float)(b->x1 + 1) ? x - (float)(b->x1 + 1) : 0.0f;
    float dy = y < y0 ? y0 - y : y > y1 ? y - y1 : 0.0f;
    return dx * dx + dy * dy;
}
#endif
static void ps_whirr(const pp_t *s, int32_t x, int32_t y, int32_t r, int32_t a0)   /* a motor's arcs (page 2's knob 1) */
{
    if (s->train && s->k[4] > 5)
        for (int32_t i = 0; i <= s->k[4] * 2 / 127; i++)
            pkarc(x, y, r + 4 * i, a0, a0 + 224, pkfade(K_NOW, 90 + s->k[4] * 166 / 127), 5);
}

/* (ps-sh2) a ring: 32 chords (pkarc's 16 show their corners at the lens's radii) */
static void ps_ring(int32_t x, int32_t y, int32_t r, uint16_t c, int32_t w)
{
    for (int32_t a = 0; a < 1024; a += 32)
        pkl(x + pkcs(r, a), y + pksn(r, a), x + pkcs(r, a + 32), y + pksn(r, a + 32), c, w);
}
/* (ps-sh2) the leaf's iris at x, y: its housing (radius R), the aperture (open 0..256), the blades' edges turning */
static void ps_iris(const pp_t *s, int32_t x, int32_t y, int32_t R, int32_t open)
{
    int32_t ra = (R - 3) * open / 256;
    ps_disc(x, y, R, K_PANEL2);
    ps_ring(x, y, R, K_DIM, 8);
    if (ra > 0)
        ps_disc(x, y, ra, ps_light(s));
    for (int32_t i = 0; i < 6; i++) {
        int32_t a = i * 171 + open / 2;
        pkl(x + pkcs(ra, a), y + pksn(ra, a), x + pkcs(R, a + 190), y + pksn(R, a + 190), K_DIM, 4);
    }
}
/* ---- shutter (ps-sh2, the owner's pick F2 + L2): a camera. Onset a (odd) opens, b (even: core b, PKV_B) closes. The
 * focal plane (mech >= 64, F2): a medium-format body from the front, a little to its side, its square gate seen through
 * the lens: the first curtain drops away, the second follows; at rest the mirror covers the gate and lifts out of view at
 * a, its slap a spark at the top of the opening sized by the mirror knob (mirror 0: a rangefinder, no mirror, no hood).
 * The leaf (mech < 64, L2): a rangefinder body from the front, the lens's rings round an iris whose blades turn as it
 * opens; mirror > 0 makes it a leaf SLR (the prism hump in place of the windows, the slap over it). The speed at the
 * right (left out in large type). The curtains (p1: the
 * first's travel, 0 covers the gate, 256 gone; p2: the second's, 256 covers) cross in tr ms (focal plane 120, leaf 60):
 * a speed faster than the real travel (12 ms, leaf 6) shows as a slit tr x e / travel wide; a slower one opens the whole
 * gate and holds it until b (B: until the release), or, b sooner than tr, until the first curtain is gone (pq.gap: the
 * frames' a-to-b, so the pose runs on across b). After the voice the close plays out (pic_pack's tail). e, the exposure in ms, as 1 << band: exact where it is read (the
 * bands under 12 ms) */
static int32_t ps_shutter(const pp_t *s)
{
    int32_t b = photo_speed_band(s->k[0]), leaf = s->k[1] < 64, e = 1 << b, tr = leaf ? 60 : 120, ref = leaf ? 6 : 12;
    int32_t odd = s->ev & 1, mir = s->k[2], p1 = 0, p2 = 0, m = 0, open, ta, s2;
    if (s->ev) {
        m = odd ? pksm(0, 24, s->age) : 256 - pksm(40, 90, s->age);   /* the mirror: up at a, down after b */
        if (e < ref) {                               /* fast: a slit */
            ta = odd ? s->age : s->age + (leaf ? 0 : 40) + e;
            s2 = tr * e / ref;
            p1 = pksm(0, tr, ta);
            p2 = pksm(s2, s2 + tr, ta);
        } else {                                     /* slow: the first curtain away, the gate open; the second from b, or
                                                      * from when the first is gone if b comes sooner (1/60 .. 1/15: b at
                                                      * 40 ms + e). ta: ms since a, by the frames' own a-to-b gap */
            ta = odd ? s->age : s->age + pq.gap;
            s2 = pq.gap > tr ? pq.gap : tr;
            p1 = pksm(0, tr, ta);
            p2 = odd ? 0 : pksm(s2, s2 + tr, ta);
        }
    }
    open = s->ev ? (p1 < 256 - p2 ? p1 : 256 - p2) : 0;
    if (leaf) {
        /* L2: the whole camera from the front, the lens and its iris at the centre: the body (its top plate's edge, the
         * rewind knob, the advance and the release, the strap lugs); a rangefinder's windows (mirror 0) or a leaf SLR's
         * prism, the slap over it; the lens's rings round the iris */
        int32_t f = mir && odd ? pkfl(s, 90) : 0;
        pkb(30, 15, 16, 8, 2, K_DIM);
        pkb(124, 15, 22, 8, 2, K_DIM);
        pkb(12, 32, 5, 9, 1, K_DIM);
        pkb(159, 32, 5, 9, 1, K_DIM);
        pkrim(16, 22, 144, 60, 7, K_DIM, K_PANEL);
        pkl(17, 37, 60, 37, K_DIM, 4);
        pkl(116, 37, 159, 37, K_DIM, 4);
        if (mir) {
            pkl(70, 22, 79, 9, K_DIM, 6);
            pkl(79, 9, 97, 9, K_DIM, 6);
            pkl(97, 9, 106, 22, K_DIM, 6);
            if (f)
                pkburst(88, 15, (4 + 8 * mir / 127) * f / 256, pkfade(K_NOW, f));
        } else {
            pkrim(24, 26, 22, 8, 2, K_DIM, K_PANEL2);
            pkrim(132, 26, 14, 8, 2, K_DIM, K_PANEL2);
        }
        ps_ring(88, 55, 26, K_DIM, 8);
        ps_ring(88, 55, 23, K_PANEL2, 10);
        ps_iris(s, 88, 55, 20, open);
    } else {
        /* F2: the same camera from the front, a little to its side (the side and the film back's seam in depth): the
         * hood on top (mirror 0: none), the release, the lens's rings and, through the lens, cut away, the square gate (6 x
         * 6) with its curtains; the mirror in front of it at rest, its lower edge rising out of view at the release; the
         * slap at the top of the opening, only with a mirror (mirror 0: no slap, as the leaf's and as pack_photo.c) */
        int32_t y1 = 37 + 32 * p1 / 256, y2 = 37 + 32 * p2 / 256, ym = 69 - 32 * m / 256;
        int32_t f = mir && odd ? pkfl(s, 90) : 0;
        uint16_t lt = ps_light(s);
        pkb(60, 12, 96, 8, 0, K_PANEL2);
        pkb(142, 12, 14, 66, 0, K_PANEL2);
        pkl(47, 21, 60, 12, K_DIM, 6);
        pkl(60, 12, 156, 12, K_DIM, 6);
        pkl(156, 12, 156, 78, K_DIM, 6);
        pkl(156, 78, 141, 86, K_DIM, 6);
        pkl(141, 21, 156, 12, K_DIM, 4);
        pkl(148, 17, 148, 82, K_DIM, 4);
        if (mir)
            pkrim(60, 6, 66, 14, 1, K_DIM, K_PANEL2);
        pkrim(46, 20, 96, 66, 5, K_DIM, K_PANEL);
        ps_disc(132, 29, 3, K_DIM);
        ps_ring(94, 53, 31, K_DIM, 8);
        ps_ring(94, 53, 28, K_PANEL2, 10);
        ps_disc(94, 53, 25, K_BG);
        pkrim(78, 37, 32, 32, 1, K_DIM, lt);
        if (p1 < 256)
            pkb(78, y1, 32, 69 - y1, 0, K_PANEL2);
        if (p2 > 0)
            pkb(78, 37, 32, y2 - 37, 0, K_PANEL2);
        if (p1 > 0 && p1 < 256)
            pkl(78, y1, 110, y1, K_TEXT, 6);
        if (p2 > 0 && p2 < 256)
            pkl(78, y2, 110, y2, K_TEXT, 6);
        if (mir && ym > 37) {
            pkb(78, 37, 32, ym - 37, 0, col_mix(K_PANEL2, K_TEXT, 110));
            pkl(78, ym, 110, ym, K_TEXT, 6);
            if (ym > 49)
                pkl(82, ym - 4, 82 + ym - 45, 41, pkfade(K_TEXT, 150), 4);
        }
        if (f)
            pkburst(94, 36, (4 + 8 * mir / 127) * f / 256, pkfade(K_NOW, f));
    }
    if (!LARGE)                                      /* the speed: the knob's own text */
        text_c((int32_t)pkx(190), (int32_t)pky(4), &FONT_B, photo_knob_text(DM_SHUTTER, 0, s->k[0], 0, 0), K_TEXT);
    return open;
}

/* ---- flash: the speedlight from the front. The count-2 train: onset 1 the pop, the gap the recharge (the phase: the
 * charge), onset 2 (silent) ready. The head (its Fresnel lens) whitens and bursts at the pop, as large as the pop knob;
 * the ready lamp, the charge bar filling over the recharge; the whine's arcs while it charges (as many as the whine
 * knob says). The bulb (whine 0): a flashgun's dish, the bulb flaring at the pop, then spent; its fizz a widening,
 * falling spray as long as the fizz knob */
static int32_t ps_flash(const pp_t *s)
{
    int32_t f = (s->ev & 1) ? pkfl(s, 160) : 0, ready = !s->ev || !s->train, ch = ready ? 256 : s->ph;
    if (!s->k[0]) {
        int32_t sp = s->ev && !f, dur = 150 + s->k[3] * 600 / 127;
        pkarc(95, 38, 30, 0, 1024, K_DIM, 10);       /* the dish, the stick */
        pkarc(95, 38, 19, 0, 1024, K_FAINT, 4);
        pkrim(90, 70, 10, 18, 2, K_DIM, K_PANEL);
        if (f)
            ps_disc(95, 38, 11 + 14 * f / 256, pkfade(K_NOW, f));
        pkd(95, 38, 44, f ? K_TEXT : sp ? col_mix(K_BG, s->ink, 140) : col_mix(K_PANEL, K_TEXT, 70), 256);
        if (!sp && !f) {                             /* the filament */
            pkl(91, 40, 95, 33, K_DIM, 4);
            pkl(95, 33, 99, 40, K_DIM, 4);
        }
        if (f)
            pkburst(95, 38, (20 + 30 * s->k[2] / 127) * f / 256, pkfade(K_NOW, f));
        if (s->ev && s->age < dur)                   /* the fizz: the sparks flying out, falling */
            pkburst(95, 38 + s->age * s->age * 20 / (dur * dur), 21 + s->age * 50 / dur, pkfade(K_NOW, 256 - s->age * 128 / dur));
        return f;
    }
    if (f)
        pkburst(95, 23, (24 + 40 * s->k[2] / 127) * f / 256, pkfade(K_NOW, f));
    pkrim(60, 8, 70, 30, 4, K_DIM, f ? col_mix(K_PANEL2, K_TEXT, (uint32_t)f) : K_PANEL2);   /* the head */
    for (int32_t i = 1; i < 6; i++)
        pkl(60 + 70 * i / 6, 11, 60 + 70 * i / 6, 35, f ? K_TEXT : K_FAINT, 4);
    pkb(86, 38, 18, 6, 0, K_DIM);                    /* the neck, the body, the foot */
    pkrim(74, 44, 42, 38, 4, K_DIM, K_PANEL);
    pkb(80, 82, 30, 6, 1, K_DIM);
    pkd(95, 54, 4 * 6, K_DIM, 256);                  /* the ready lamp */
    pkd(95, 54, 4 * 4, ready ? K_NOW : K_BG, 256);
    pkrim(80, 66, 30, 6, 1, K_DIM, K_BG);            /* the charge */
    if (ch > 8)
        pkb(80, 66, 30 * ch / 256, 6, 0, s->ink);
    if (!ready)                                      /* the whine */
        for (int32_t i = 0; i <= s->k[0] * 2 / 127; i++)
            pkarc(116, 60, 8 + 5 * i, -150, 150, pkfade(K_NOW, 60 + ch * 196 / 256), 5);
    return ch;
}

/* ---- film advance: the top plate from above (the lens to the front). A hit: n onsets (the clicks + 1, the last the
 * clack: pack_photo.c adv_patch's count), n - 1 gaps. The lever at the right swings out over the back by the clicks (its
 * throw 0..256 from the onsets and the phase) and springs back after the train; the ratchet's teeth step a tooth a
 * click; the frame counter in its window counts the hits (pq.hits; E after 36); the clack's spark at the last onset; the
 * winder's whirr round the hub. Large type: the type keeps its pixel size while the picture shrinks to 58 px, so the
 * counter's window grows by the ratio there (FONT_XS "36" needs 22 x 18 px: 34 x 28 frame units), down and out from the
 * normal one's top, which keeps it under the lever's home line (host.c's packclear). The selecting tap is frame 1
 * (pp_tick); after the voice the lever's spring plays out (pic_pack's tail) */
static int32_t ps_advance(const pp_t *s)
{
    int32_t n = 7 + (s->k[0] * 18 + 63) / 127, e = s->ev ? (s->ev - 1) % n + 1 : 0, hx = 182, hy = 46;
    int32_t th = !s->ev ? 0 : !s->train ? 256 - pksm(0, 160, s->age) : e >= n ? 256 : ((e - 1) * 256 + s->ph) / (n - 1);
    int32_t f = e == n || !s->train ? pkfl(s, 100) : 0, la = 572 + 300 * th / 256;
    int32_t ex = hx + pkcs(44, la), ey = hy + pksn(44, la);
    char t[12];
    pkrim(10, 26, 200, 44, 8, K_DIM, K_PANEL);       /* the body, the lens, the prism, the rewind knob */
    pkrim(90, 70, 40, 16, 2, K_DIM, K_PANEL2);
    pkrim(88, 30, 44, 36, 3, K_LINE, K_PANEL2);
    pkd(36, 48, 4 * 12, K_DIM, 256);
    pkd(36, 48, 4 * 9, K_PANEL2, 256);
#ifdef GFX_AUDIT
    uint32_t gi = ga_ntxt;                           /* (the counter's ink box: the audit's next label) */
#endif
    pkrim(140 - 6 * LARGE, 40, 22 + 12 * LARGE, 16 + 12 * LARGE, 3, K_DIM, K_BG);   /* the counter (large: grown down,
                                                      * under the lever's home line) */
    if (pq.hits > 36) {
        t[0] = 'E';
        t[1] = 0;
    } else
        num_s((uint32_t)pq.hits, t);
    text_c((int32_t)pkx(151), (int32_t)pky(41), LARGE ? &FONT_XS : &FONT_S, t, K_TEXT);
    pkd(hx, hy, 4 * 11, K_DIM, 256);                 /* the hub, its ratchet */
    for (int32_t i = 0; i < 12; i++) {
        int32_t a = i * 85 + s->ev * 85 / 2;
        pkl(hx + pkcs(6, a), hy + pksn(6, a), hx + pkcs(10, a), hy + pksn(10, a), K_TEXT, 4);
    }
    pkl(hx, hy, ex, ey, K_TEXT, 14);                 /* the lever */
    pkd(ex, ey, 4 * 5, K_TEXT, 256);
    pkd(ex, ey, 4 * 3, s->ink, 256);
#ifdef GFX_AUDIT
    if (ga_ntxt > gi) {                              /* (host.c's packclear: the lever's stroke and its knob 0.5 px clear of
                                                      * the counter's ink) */
        float w = (float)(pku(14) < 4 ? 4 : pku(14)) * 0.125f + 0.5f, r = (float)pku(20) * 0.25f + 0.5f;
        pp_dbg.clear = ps_d2(pkx(ex), pky(ey), &ga_txt[gi]) > r * r;
        for (int32_t i = 0; i <= 32; i++)
            if (ps_d2(pkx(hx) + (pkx(ex) - pkx(hx)) * (float)i / 32.0f, pky(hy) + (pky(ey) - pky(hy)) * (float)i / 32.0f,
                      &ga_txt[gi]) <= w * w)
                pp_dbg.clear = 0;
    }
#endif
    ps_whirr(s, hx, hy, 15, 0);
    if (f)                                           /* the clack, by the spring knob */
        pkburst(hx, hy, (6 + 10 * s->k[2] / 127) * (102 + f * 154 / 256) / 256, pkfade(K_NOW, f));
    return th;
}

/* ---- roll rewind: the cassette in profile with the crank on top turning on an ellipse, two onsets a turn (from the
 * onsets unwrapped: on past the voice's 255); the film running out of its lips to the take-up spool and in, a hole a
 * half-turn; the rasp at the lips (friction). At the zip (core b: PKV_B), or rewound (the train over, a release set), the
 * strip gone and the leader flicking out, then hanging. The motor's whirr. Its pose: the crank's angle, unwrapped */
static int32_t ps_rewind(const pp_t *s)
{
    int32_t a = s->ev ? (s->ev - 1) * 512 + (s->train ? s->ph * 2 : 0) : 0, hx = 50 + pkcs(26, a), hy = 22 + pksn(6, a);
    pkb(46, 24, 8, 10, 1, K_DIM);                    /* the spindle, the cassette, its label */
    pkb(24, 34, 52, 6, 2, K_DIM);
    pkrim(28, 39, 44, 42, 3, K_DIM, K_PANEL2);
    pkb(24, 80, 52, 6, 2, K_DIM);
    pkb(28, 54, 44, 12, 0, s->ink);
    if (s->ev && ((s->fl & PKV_B) || (!s->train && s->k[3]))) {   /* the leader, its streaks */
        int32_t b = 880 + 260 * pksm(0, 220, s->age) / 256, x1 = 72 + pkcs(16, b), y1 = 56 + pksn(16, b);
        uint16_t c = col_mix(K_PANEL2, s->ink, 90);
        pkl(72, 56, x1, y1, c, 20);
        pkl(x1, y1, x1 + pkcs(12, b + 90), y1 + pksn(12, b + 90), c, 20);
        for (int32_t i = 0, g = pkfl(s, 220); g && i < 3; i++)
            pkl(x1 + 6, y1 - 6 + 6 * i, x1 + 24 - 4 * i, y1 - 10 + 6 * i, pkfade(K_NOW, g), 4);
    } else {
        int32_t off = ((s->ev * 256 + (s->train ? s->ph : 0)) * 9 / 256) % 9;
        pkb(72, 50, 124, 18, 0, K_PANEL);            /* the strip, its holes, the take-up spool */
        for (int32_t x = 76 + 9 - off; x < 192; x += 9) {
            pkb(x, 52, 3, 3, 0, K_BG);
            pkb(x, 63, 3, 3, 0, K_BG);
        }
        ps_disc(204, 59, 13, K_DIM);
        ps_disc(204, 59, 9, K_PANEL2);
        if (s->train)                                /* the rasp at the lips */
            for (int32_t i = 0; i <= s->k[2] * 3 / 127; i++) {
                int32_t y = 51 + (s->ev * 5 + i * 7) % 16;
                pkl(74, y, 84, y - 3, pkfade(K_NOW, 256 - s->ph), 4);
            }
    }
    pkl(50, 22, hx, hy, K_TEXT, 10);                 /* the crank, its knob */
    pkl(hx, hy, hx, hy - 9, K_TEXT, 14);
    ps_whirr(s, 76, 40, 8, -112);
    return a;
}
#elif MOD_PHOTO
/* PhotoSynthesis' placeholder (ps P1; the pack not live: never reached): the frame, and a burst at each onset */
static int32_t pp_photo(const pp_t *s)
{
    pkrim(20, 10, 180, 70, 8, s->ink, K_PANEL);
    if (pkfl(s, 80))
        pkburst(110, 45, 20, pkfade(s->ink, pkfl(s, 80)));
    return 0;
}
#endif
/* the picture of key's model (a live pack's: DM_SEW .. DM_KNIT, DM_SHUTTER .. DM_REWIND) in the band x0, y0, w, h: k its
 * eight knobs, v its voice's view */
static void pic_pack(int32_t x0, int32_t y0, int32_t w, int32_t h, int model, const uint8_t *k, const pk_view_t *v)
{
    pp_t s;
    int32_t pose;
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    uint32_t b0 = cv_nblend;
    pp_dbg.fill = 0;
    pp_dbg.clear = 1;
#endif
#if MOD_PHOTO && PHOTO_LIVE
    /* the voice has ended: its last view while the picture's tail runs (pq.age: ms since the last onset): the shutter's
     * close (at most 2 x its travel, 240 ms), the lever's spring (160 ms); the rewind's leader hangs (the zip, or rewound)
     * until the next hit or another track or key */
    if (!v->events && pq.lv.events && DM_IS_PHOTO(model) &&
        pq.age < (model == DM_SHUTTER ? 240 : model == DM_ADVANCE ? 160 : model == DM_REWIND &&
                  ((pq.lv.flags & PKV_B) || (!(pq.lv.flags & PKV_TRAIN) && k[3])) ? 1024 : 0))
        v = &pq.lv;
#endif
    pq.h = h;
    pq.ox = x0 + (w - h * 220 / 90) / 2;
    pq.oy = y0;
    s.k = k;
    s.age = pq.age;                                  /* (pp_tick: draw_engine, this frame) */
    s.ev = v->events ? pq.on : 0;
    s.train = (v->flags & PKV_TRAIN) != 0;
    s.run = !(v->flags & PKV_END);
    s.ph = v->phase;
    s.lvl = v->level;
    s.ink = trk_ink(sel_trk());
#if MOD_PHOTO && PHOTO_LIVE
    s.fl = v->flags;
    if (DM_IS_PHOTO(model))
        pose = model == DM_SHUTTER ? ps_shutter(&s) : model == DM_FLASH ? ps_flash(&s) : model == DM_ADVANCE ? ps_advance(&s)
             : ps_rewind(&s);
    else
#elif MOD_PHOTO
    if (DM_IS_PHOTO(model))
        pose = pp_photo(&s);
    else
#endif
#if MOD_FIBER
    pose = model == DM_SEW ? pk_sew(&s) : model == DM_SCISSORS ? pk_snip(&s) : model == DM_PUNCH ? pk_punch(&s) : pk_knit(&s);
#else
    pose = 0;
#endif
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    pp_dbg.n++;
    pp_dbg.work = cv_nblend - b0;
    pp_dbg.pose = pose;
    pp_dbg.ev = s.ev;
    pp_dbg.flash = pkfl(&s, 80);
    pp_dbg.age = s.age;
#if MOD_PHOTO && PHOTO_LIVE
    pp_dbg.hits = pq.hits;
#endif
    pp_dbg.ph = v->phase;
    pp_dbg.lvl = v->level;
    pp_dbg.fl = v->flags;
#else
    (void)pose;
#endif
}
#endif
