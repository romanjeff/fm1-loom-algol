/* SPDX-License-Identifier: MPL-2.0 */
/* up U13a (sweep 2026-11-30 T1 + C1): fm1-base's restore (base/device/backup.c) on storage.c's pool over a simulated NOR
 * flash, with LOOM-8's own store (app/app.h's object map, pool, placeholders and backup list, copied into
 * restore_room_app.h by tests/host/restore_room_test.py). A restore stages every pooled object into a pool sector no
 * current copy holds before it asks (RESTORE FROM USB?); LOOM-8's default for C1 (CONTROLLER 2026-11-30, the owner
 * pending): when the pool cannot stage the whole backup, the restore is REFUSED before the question (RS_E_ROOM, 32;
 * "NO ROOM TO RESTORE / NOTHING CHANGED"), never upstream's erase-then-fetch. Checked here:
 * The FM-1's projects are saved TWICE first (three()), so each object has a previous copy, as on a used unit: the copy
 * project.c falls back to for a stream torn by a power cut (st_load_prev; up U13a review I1).
 *   three large song/fugue-sized projects on the FM-1 and three in the backup: refused, not asked, the host told 32
 *     with the blocks needed and free, nothing reloaded, every object as before, every previous copy as before, the
 *     whole pool and the presets' pair byte for byte as before: NO flash erase or write at all (the room is counted
 *     from the backup's records before anything is staged; up U13a fix I1(a), M3), a save after it works
 *   a save torn by a power cut (a stream object new, the next one old), then that refused restore: the fallback copy
 *     project.c loads the project through is still there
 *   declined (HOME) and timed out: every object as before; with erased room enough, every previous copy as before;
 *     with less, only as many previous copies used as the room past the erased (and twice-older) sectors (I1(b))
 *   the same backup onto an FM-1 with room: restored, and restored with the host gone right after SEL
 *   the rule: a backup of B pool sectors restores over projects holding C iff B + C <= APP_STORE_POOL_N (a sweep)
 *   the measured song projects (dhsong_seqos_ab_song: settings 1,208 B, stream 1,942 B): three over three restore
 *   restore_room_test   (prints the pool's capacity) */
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define PLAT_HOST 1
#include "plat.h"
#define FELUCCA_ID "FM-1_10"
#include "restore_room_app.h"                          /* LOOM-8's app.h store lines (restore_room_test.py) */
#ifdef ROOM_TEST_OLDWAY
#define RS_NOROOM_REWRITE                              /* (a mutant's control: upstream's old way) */
#endif

static uint8_t nor[0x100000];
static int fails, cut_at = -1, ops, fetch_left = -1, asks, reloads, gone_at_ask, answer = 1;
static jmp_buf cut;
static uint32_t notes[8], nnotes;
uint8_t loom_io_buf[PLAT_STORE_MAX] __attribute__((aligned(4)));   /* project.c's, lent (APP_BACKUP_BUF) */

static int in_store(uint32_t off, uint32_t n);
static void op(void)
{
    if (cut_at >= 0 && ops++ == cut_at)
        longjmp(cut, 1);
}
static int st_read(uint32_t off, void *dst, uint32_t n)
{
    if (off > sizeof nor || n > sizeof nor - off)
        return -1;
    memcpy(dst, nor + off, n);
    return 0;
}
static int st_erase(uint32_t off)
{
    if (!in_store(off, 4096) || (off & 0xFFFu)) {
        printf("erase outside the objects: %#x\n", off);
        exit(1);
    }
    op();
    memset(nor + off, 0xFF, 4096);
    return 0;
}
static int st_prog(uint32_t off, const void *src, uint32_t n)
{
    const uint8_t *s = src;
    if (!in_store(off, n)) {
        printf("program outside the objects: %#x+%u\n", off, n);
        exit(1);
    }
    if (cut_at >= 0 && ops == cut_at)
        for (uint32_t i = 0; i < n / 2; i++)
            nor[off + i] &= s[i];
    op();
    for (uint32_t i = 0; i < n; i++)
        nor[off + i] &= s[i];
    return 0;
}
#include "../../base/device/storage.c"

static int ota_wire_send(const uint8_t *p, uint32_t n) { (void)p; (void)n; return -1; }
static int ota_frame_get(const uint8_t **p, uint32_t *n) { (void)p; (void)n; return 0; }
static void ota_frame_done(void) {}
static uint32_t ota_now_ms(void) { return 0; }
static void ota_idle(void) {}
static int ota_erase(uint32_t off) { (void)off; return -1; }
static int ota_prog(uint32_t off, const void *p, uint32_t n) { (void)off; (void)p; (void)n; return -1; }
static int ota_fread(uint32_t off, void *p, uint32_t n) { (void)off; (void)p; (void)n; return -1; }
static void ota_show(uint32_t step, int32_t code) { (void)step; (void)code; }
static void ota_commit(const uint8_t *parm) { (void)parm; }
#include "../../base/bsp/chip/ota.c"
#include "../../base/device/backup.c"

static int in_store(uint32_t off, uint32_t n)       /* the pool (and its old A/B area), the presets' pair, the record */
{
    uint32_t p = st_sector(OBJ_PRESETS, 0);
    if (off >= APP_STORE_POOL_BASE && off + n <= APP_STORE_POOL_BASE + APP_STORE_POOL_OLD * ST_SECTOR)
        return 1;
    if (off >= p && off + n <= p + 2u * ST_SECTOR)
        return 1;
    return off >= RS_REC && off + n <= RS_REC + ST_SECTOR;
}

static uint8_t img[BU_MAXIMG + 64];
static uint32_t img_n;
static int rs_fetch(uint32_t addr, uint8_t *dst, uint32_t n)
{
    if (fetch_left == 0)
        return -1;
    if (fetch_left > 0)
        fetch_left--;
    memset(dst, 0, n);
    if (addr < img_n)
        memcpy(dst, img + addr, addr + n <= img_n ? n : img_n - addr);
    return 0;
}
static int rs_note(uint32_t addr)
{
    if (nnotes < 8)
        notes[nnotes++] = addr;
    return 0;
}
static int rs_playing(void) { return 0; }
static void rs_begin(void) {}
static void rs_show(uint32_t pct) { (void)pct; }
static int rs_ask(void)
{
    asks++;
    if (gone_at_ask)
        fetch_left = 0;                               /* the host gone once SEL is pressed */
    return answer;
}
static void rs_reload(void) { reloads++; }
static int rs_rec_erase(void) { return st_erase(RS_REC); }
static int rs_rec_prog(uint32_t off, const void *src, uint32_t n) { return st_prog(RS_REC + off, src, n); }
static int rs_rec_read(uint32_t off, void *dst, uint32_t n) { return st_read(RS_REC + off, dst, n); }
static int bu_room(void) { return -1; }
static int bu_send(const uint8_t *p, uint32_t n) { (void)p; (void)n; return 0; }
static void bu_flush(void) {}
static void bu_hold(int on) { (void)on; }

static int check(const char *what, int ok)
{
    printf("%-100s %s\n", what, ok ? "ok" : "FAIL");
    fails += !ok;
    return ok;
}

/* the objects as st_load gives them, and each pooled object's previous copy as st_load_prev does (project.c's fallback
 * for a torn stream; the presets' other copy is read by nothing) */
typedef struct { int n[BU_NOBJ], p[BU_NOBJ]; uint8_t d[BU_NOBJ][ST_PAYLOAD_MAX], q[BU_NOBJ][ST_PAYLOAD_MAX]; } set_t;
static set_t was, now, want;
static void snap(set_t *s)
{
    for (uint32_t i = 0; i < BU_NOBJ; i++) {
        s->n[i] = st_load(bu_obj(i), s->d[i], ST_PAYLOAD_MAX);
        s->p[i] = st_pooled(bu_obj(i)) ? st_load_prev(bu_obj(i), s->q[i], ST_PAYLOAD_MAX) : -1;
    }
}
static int nprev(const set_t *s)                      /* pooled objects with a previous copy */
{
    int k = 0;
    for (uint32_t i = 0; i < BU_NOBJ; i++)
        k += s->p[i] > 0;
    return k;
}
static int prev_lost(const set_t *a, const set_t *b)  /* previous copies a had that b no longer has (or not the same) */
{
    int k = 0;
    for (uint32_t i = 0; i < BU_NOBJ; i++)
        k += a->p[i] > 0 && (b->p[i] != a->p[i] || memcmp(a->q[i], b->q[i], (size_t)a->p[i]));
    return k;
}
static int same(const set_t *a, const set_t *b)
{
    for (uint32_t i = 0; i < BU_NOBJ; i++)
        if (a->n[i] != b->n[i] || (a->n[i] > 0 && memcmp(a->d[i], b->d[i], (size_t)a->n[i])))
            return 0;
    return 1;
}

/* a project as project.c stores it: the settings object, then its packed stream over objects 1..6 (the first with the
 * stream's 16-byte header, each with its 4-byte format word: PLAT_STORE_MAX - 4 of stream a object); objects past the
 * stream absent (no sector). Its pool sectors: 1 + ceil((stream + 12) / 3836) */
#define STREAM_PER (PLAT_STORE_MAX - 4u)
static uint32_t proj_sectors(uint32_t settings, uint32_t stream)
{
    return (settings ? 1u : 0u) + (stream ? (stream + 12u + STREAM_PER - 1u) / STREAM_PER : 0u);
}
typedef struct { uint32_t len[OBJ_NOBJ]; uint8_t d[OBJ_NOBJ][PLAT_STORE_MAX]; } img_set_t;
static img_set_t is;
static void fill(uint8_t *p, uint32_t n, uint32_t seed)
{
    for (uint32_t i = 0; i < n; i++)
        p[i] = (uint8_t)((i * 31u + seed * 7u) ^ (i >> 5) ^ (seed >> 3));
}
static void proj_set(int slot, uint32_t settings, uint32_t stream, uint32_t seed)
{
    uint32_t left = stream ? stream + 12u : 0u;
    is.len[OBJ_PROJ(slot, 0)] = settings;
    fill(is.d[OBJ_PROJ(slot, 0)], settings, seed);
    for (int k = 1; k < PROJ_NOBJ; k++) {
        uint32_t o = OBJ_PROJ(slot, k), n = left > STREAM_PER ? STREAM_PER : left;
        is.len[o] = n ? n + 4u : 0u;
        if (n) {
            fill(is.d[o], n + 4u, seed * 13u + (uint32_t)k);
            is.d[o][0] = 2, is.d[o][1] = is.d[o][2] = is.d[o][3] = 0;   /* PROJ_STREAM */
        }
        left -= n;
    }
}
static void presets_set(uint32_t seed)
{
    is.len[OBJ_PRESETS] = 2000u;
    fill(is.d[OBJ_PRESETS], 2000u, seed);
}
static void store_set(void)                           /* is onto the flash, as saves */
{
    for (uint32_t i = 0; i < BU_NOBJ; i++) {
        uint32_t o = bu_obj(i);
        if (st_save(o, is.d[o], is.len[o]))
            printf("save of %u (%u B) failed\n", o, is.len[o]);
    }
}
static void image_set(void)                           /* is as a backup image (LOOM-8's: "LM8B", version 1) */
{
    uint32_t pos = BU_HEAD;
    memset(img, 0, sizeof img);
    bu_wr32(img, BU_MAGIC);
    img[4] = (uint8_t)BU_VERSION, img[5] = (uint8_t)(BU_VERSION >> 8);
    img[6] = (uint8_t)BU_NOBJ, img[7] = 0;
    bu_wr32(img + 12, bu_crc(0, img, 12));
    for (uint32_t i = 0; i < BU_NOBJ; i++) {
        uint32_t o = bu_obj(i), n = is.len[o];
        img[pos] = (uint8_t)o, img[pos + 1] = (uint8_t)(o >> 8);
        img[pos + 2] = (uint8_t)n, img[pos + 3] = (uint8_t)(n >> 8);
        bu_wr32(img + pos + 4, bu_crc(0, is.d[o], n));
        memcpy(img + pos + 8, is.d[o], n);
        pos += 8 + n;
    }
    bu_wr32(img + pos, bu_crc(0, img, pos));
    img_n = pos + 4;
}
static void wipe(void)
{
    memset(nor, 0x5A, sizeof nor);
    for (uint32_t i = 0; i < APP_STORE_POOL_OLD; i++)
        st_erase(APP_STORE_POOL_BASE + i * ST_SECTOR);
    st_erase(st_sector(OBJ_PRESETS, 0));
    st_erase(st_sector(OBJ_PRESETS, 1));
    st_erase(RS_REC);
    st_pool_scan = APP_STORE_POOL_OLD;
    st_pool_boot();
    memset(&is, 0, sizeof is);
}
static int restore(void)
{
    nnotes = 0;
    asks = reloads = 0;
    return restore_rx(img_n, bu_crc(0, img, img_n), 0);
}
static int pool_used(void)                            /* sectors holding a current copy */
{
    return (int)APP_STORE_POOL_N - st_pool_room();
}
/* three projects of (settings, stream) each on the flash, each saved twice (so every object has a previous copy, as
 * on a used unit: up U13a review I1(c)), then a backup of three of (settings2, stream2) */
static void three(uint32_t s1, uint32_t st1, uint32_t s2, uint32_t st2)
{
    wipe();
    presets_set(1);
    for (int k = 0; k < NPROJ; k++)
        proj_set(k, s1, st1, 100u + (uint32_t)k);
    store_set();
    presets_set(3);
    for (int k = 0; k < NPROJ; k++)
        proj_set(k, s1, st1, 150u + (uint32_t)k);
    store_set();
    memset(&is, 0, sizeof is);
    presets_set(2);
    for (int k = 0; k < NPROJ; k++)
        proj_set(k, s2, st2, 200u + (uint32_t)k);
    image_set();
}

int main(void)
{
    int rc;
    const uint32_t BIG_SET = 1230u, BIG_STREAM = 15000u;   /* a large song/fugue-sized project: 5 sectors */
    printf("LOOM-8's pool: %u sectors from %#x, %u B of payload each = %u B; a project: %u objects (settings + %u of "
           "stream, %u B each), at most %u sectors\n", (unsigned)APP_STORE_POOL_N, (unsigned)APP_STORE_POOL_BASE,
           (unsigned)ST_PAYLOAD_MAX, (unsigned)(APP_STORE_POOL_N * ST_PAYLOAD_MAX), (unsigned)PROJ_NOBJ,
           (unsigned)PROJ_NOBJ - 1u, (unsigned)STREAM_PER, (unsigned)PROJ_NOBJ);
    check("geometry: LOOM-8's backup list is the presets and the 3 slots' 21 objects; the pool 20 sectors",
          BU_NOBJ == 1u + NPROJ * PROJ_NOBJ && APP_STORE_POOL_N == 20u && APP_STORE_POOL_OBJN == NPROJ * PROJ_NOBJ);
#ifdef RS_NOROOM_REWRITE
    printf("(built with RS_NOROOM_REWRITE: upstream's old way, a control)\n");
#endif

    /* ---- three large projects on the FM-1 (each saved twice: previous copies), three in the backup: no room */
    three(BIG_SET, BIG_STREAM, BIG_SET, BIG_STREAM);
    {
        static uint8_t nor_was[sizeof nor];
        uint32_t need = 3u * proj_sectors(BIG_SET, BIG_STREAM), room = (uint32_t)st_pool_room(), p0, d;
        printf("  large project: settings %u B + stream %u B = %u sectors; three: %u; pool used %d of %u\n", BIG_SET,
               BIG_STREAM, proj_sectors(BIG_SET, BIG_STREAM), need, pool_used(), (unsigned)APP_STORE_POOL_N);
        snap(&was);
        memcpy(nor_was, nor, sizeof nor);
        ops = 0;
        cut_at = 1 << 30;                             /* (counted, never cut) */
        rc = restore();
        cut_at = -1;
        snap(&now);
        check("three large projects over three: refused (RS_E_ROOM, 32), not asked, the host told 32, nothing reloaded",
              rc == RS_E_ROOM && asks == 0 && reloads == 0 && nnotes == 1 && (notes[0] & 0xFF0000FFu) ==
                                                                                (RS_FAIL_ADDR | RS_E_ROOM));
        printf("  the host told %#x: needs %u blocks, %u free (expected %u, %u)\n", notes[0], notes[0] >> 8 & 0xFFu,
               notes[0] >> 16 & 0xFFu, need, room);
        check("... the host told the blocks the backup needs and the blocks free (code 32 | need << 8 | free << 16; M1)",
              nnotes == 1 && notes[0] == (RS_FAIL_ADDR | RS_E_ROOM | need << 8 | room << 16));
        check("... every object as before", same(&now, &was));
        printf("  previous copies before %d, after %d (lost %d)\n", nprev(&was), nprev(&now), prev_lost(&was, &now));
        check("... every previous copy as before (project.c's fallback for a torn save; review I1: was 5 -> 0)",
              nprev(&was) >= 5 && !prev_lost(&was, &now));
        printf("  %d flash erases/writes in the refused restore\n", ops);
        p0 = st_sector(OBJ_PRESETS, 0);
        d = memcmp(nor_was + APP_STORE_POOL_BASE, nor + APP_STORE_POOL_BASE, APP_STORE_POOL_OLD * ST_SECTOR) != 0 ||
            memcmp(nor_was + p0, nor + p0, 2u * ST_SECTOR) != 0 || memcmp(nor_was + RS_REC, nor + RS_REC, ST_SECTOR) != 0;
        check("... NO flash erase or write at all: the pool, the presets' pair and the record byte for byte as before "
              "(the room counted from the records first: I1(a), M3)", ops == 0 && !d);
    }
    check("... the journal record not written (nothing to finish at the next boot)", rs_boot() == 0 &&
                                                                                    (snap(&now), same(&now, &was)));
    {
        uint8_t b[100];
        fill(b, sizeof b, 9);
        check("... a save after it works and the rest loads as before",
              st_save(OBJ_PROJ(0, 0), b, sizeof b) == 0 && st_load(OBJ_PROJ(0, 0), now.d[0], ST_PAYLOAD_MAX) == 100 &&
                  !memcmp(now.d[0], b, 100) && st_load(OBJ_PROJ(2, 1), now.d[1], ST_PAYLOAD_MAX) == was.n[16] &&
                  !memcmp(now.d[1], was.d[16], (size_t)was.n[16]));
    }

    /* ---- a save torn by a power cut (slot 0's stream object 1 saved anew, the cut before object 2: project.c loads
     * object 1's previous copy, stream_obj_load's prev bit), then that refused restore: the fallback is still there */
    three(BIG_SET, BIG_STREAM, BIG_SET, BIG_STREAM);
    {
        static uint8_t keep[ST_PAYLOAD_MAX], v3[ST_PAYLOAD_MAX], got[ST_PAYLOAD_MAX];
        int np = st_load(OBJ_PROJ(0, 1), keep, ST_PAYLOAD_MAX), n2;
        fill(v3, (uint32_t)np, 99);
        v3[0] = 2, v3[1] = v3[2] = v3[3] = 0;
        st_save(OBJ_PROJ(0, 1), v3, (uint32_t)np);
        n2 = st_load_prev(OBJ_PROJ(0, 1), got, ST_PAYLOAD_MAX);
        check("a torn save: object 1's previous copy is the consistent one (what project.c falls back to)",
              np > 0 && n2 == np && !memcmp(got, keep, (size_t)np));
        rc = restore();
        n2 = st_load_prev(OBJ_PROJ(0, 1), got, ST_PAYLOAD_MAX);
        check("... then a refused restore (32): the fallback is still there, byte for byte (review I1's scenario)",
              rc == RS_E_ROOM && n2 == np && !memcmp(got, keep, (size_t)np));
    }

    /* ---- declined (HOME) and timed out, with erased room enough: three song projects (2 sectors) saved twice take
     * 12 sectors (6 current, 6 previous, at the pool's start), 8 erased; a backup of 6. Index order would stage into
     * the previous copies; the best rank (erased first) keeps them all (I1(b)) */
    {
        static const int ans[2] = {RS_ASK_HOME, RS_ASK_TIMEOUT};
        static const int want_rc[2] = {RS_E_NO, RS_E_TIMEOUT};
        for (int a = 0; a < 2; a++) {
            three(1208u, 1942u - 12u, 1230u, 1937u - 12u);
            snap(&was);
            answer = ans[a];
            rc = restore();
            answer = 1;
            snap(&now);
            printf("  %s: previous copies before %d, after %d (lost %d)\n", a ? "timed out" : "HOME", nprev(&was),
                   nprev(&now), prev_lost(&was, &now));
            check(a ? "a fitting restore timed out (a minute): every object as before, every previous copy as before"
                    : "a fitting restore declined (HOME): every object as before, every previous copy as before (I1(b))",
                  rc == want_rc[a] && asks == 1 && reloads == 0 && same(&now, &was) && nprev(&was) >= 6 &&
                      !prev_lost(&was, &now));
        }
    }
    /* ---- declined with less erased room than the backup needs: three projects of 3 sectors saved twice take 18
     * (9 current, 9 previous), 2 erased; a backup of 6 song-sized sectors: 4 previous copies must go, no more */
    {
        uint32_t erased = 0, cheap = 0, B = 3u * proj_sectors(1230u, 1937u - 12u);
        three(BIG_SET, 2u * STREAM_PER - 12u, 1230u, 1937u - 12u);
        st_pool_read();
        for (uint32_t i = 0; i < APP_STORE_POOL_N; i++) {
            uint32_t r = st_pool_rank(0xFFFFu, i);
            erased += r == 0;
            cheap += r == 2;
        }
        snap(&was);
        answer = RS_ASK_HOME;
        rc = restore();
        answer = 1;
        snap(&now);
        printf("  HOME, %u erased + %u twice-older sectors for a backup of %u: previous copies before %d, after %d (lost "
               "%d)\n", erased, cheap, B, nprev(&was), nprev(&now), prev_lost(&was, &now));
        check("a fitting restore declined with less erased room than it needs: every object as before; previous copies "
              "used only past the erased ones (I1(b))",
              rc == RS_E_NO && same(&now, &was) && erased + cheap < B &&
                  prev_lost(&was, &now) == (int)(B - erased - cheap));
    }

    /* ---- a used unit: three song projects saved THREE times take 18 (6 current, 6 previous, 6 twice-older), 2
     * erased; a backup of 6 song-sized sectors declined with HOME: the twice-older sectors (rank 2) go before any
     * previous copy (rank 3), so no previous copy is lost (up U13a fix tidy, review M1: the order D7 claims) */
    {
        uint32_t erased = 0, cheap = 0;
        wipe();
        for (int rnd = 0; rnd < 3; rnd++) {
            presets_set(1u + (uint32_t)rnd);
            for (int k = 0; k < NPROJ; k++)
                proj_set(k, 1208u, 1942u - 12u, 100u + 50u * (uint32_t)rnd + (uint32_t)k);
            store_set();
        }
        memset(&is, 0, sizeof is);
        presets_set(9);
        for (int k = 0; k < NPROJ; k++)
            proj_set(k, 1230u, 1937u - 12u, 900u + (uint32_t)k);
        image_set();
        st_pool_read();
        for (uint32_t i = 0; i < APP_STORE_POOL_N; i++) {
            uint32_t r = st_pool_rank(0xFFFFu, i);
            erased += r == 0;
            cheap += r == 2;
        }
        snap(&was);
        answer = RS_ASK_HOME;
        rc = restore();
        answer = 1;
        snap(&now);
        printf("  used unit, HOME, %u erased + %u twice-older sectors: previous copies before %d, after %d (lost %d)\n",
               erased, cheap, nprev(&was), nprev(&now), prev_lost(&was, &now));
        check("a used unit (projects saved three times) declined with HOME: twice-older copies used before any previous "
              "copy, none lost (review M1)",
              rc == RS_E_NO && same(&now, &was) && erased < 6u && cheap >= 4u && nprev(&was) >= 6 &&
                  !prev_lost(&was, &now));
    }

    /* ---- rs_room's count: an older save's placeholders (APP_STORE_POOL_EMPTY: a stream object past object 1 holding
     * its format word alone) take no sector: 15 on the FM-1, a backup of one 5-sector project plus slot 1's five
     * placeholders needs 5, so it restores (counted as sectors: 15 + 10 = 25, refused) */
    three(BIG_SET, BIG_STREAM, 0, 0);
    proj_set(0, BIG_SET, 4u * STREAM_PER - 12u, 300u);
    for (int k = 2; k < PROJ_NOBJ; k++) {
        uint32_t o = OBJ_PROJ(1, k);
        is.len[o] = 4u;
        is.d[o][0] = 2, is.d[o][1] = is.d[o][2] = is.d[o][3] = 0;
    }
    image_set();
    rc = restore();
    check("rs_room: placeholders take no sector (15 + 5 = 20 restores; were they counted, 25 would be refused)",
          rc == 0 && asks == 1 && reloads == 1);
    /* ---- rs_room reads records before anything is written: a damaged record (another object's id) or a cable cut
     * at each of its reads, on an FM-1 with previous copies: the error said, nothing erased or written */
    {
        static uint8_t nor_was[sizeof nor];
        int all = 1, n_rec = 0;
        three(BIG_SET, BIG_STREAM, BIG_SET, BIG_STREAM);
        memcpy(nor_was, nor, sizeof nor);
        img[BU_HEAD + 8u + is.len[bu_obj(0)]] ^= 1u;    /* the 2nd record's id */
        ops = 0;
        cut_at = 1 << 30;
        rc = restore();
        cut_at = -1;
        img[BU_HEAD + 8u + is.len[bu_obj(0)]] ^= 1u;
        check("a damaged record with no room: RS_E_OBJ (said as damaged, not as room), nothing written",
              rc == RS_E_OBJ && ops == 0 && !memcmp(nor_was, nor, sizeof nor));
        for (int k = 0; k <= (int)BU_NOBJ + 1; k++) { /* the head, then rs_room's record reads */
            fetch_left = k;
            ops = 0;
            cut_at = 1 << 30;
            rc = restore();
            cut_at = -1;
            all &= (rc == RS_E_FETCH || (rc == RS_E_ROOM && k > (int)BU_NOBJ)) && ops == 0 && asks == 0 &&
                   !memcmp(nor_was, nor, sizeof nor);
            n_rec++;
        }
        fetch_left = -1;
        check("a cable cut at each of rs_room's reads: RS_E_FETCH, never asked, nothing erased or written", all && n_rec);
    }
    /* ---- the same backup onto an FM-1 with room (its slots empty): restored; the host gone after SEL too */
    three(0, 0, BIG_SET, BIG_STREAM);
    rc = restore();
    snap(&now);
    memcpy(&want, &now, sizeof want);
    {
        int ok = rc == 0 && asks == 1 && reloads == 1;
        for (uint32_t i = 0; i < BU_NOBJ && ok; i++)
            ok = (now.n[i] < 0 ? 0u : (uint32_t)now.n[i]) == is.len[bu_obj(i)] &&
                 (!is.len[bu_obj(i)] || !memcmp(now.d[i], is.d[bu_obj(i)], is.len[bu_obj(i)]));
        check("the same backup onto empty slots: restored, every object the backup's", ok);
    }
    three(0, 0, BIG_SET, BIG_STREAM);
    gone_at_ask = 1;
    rc = restore();
    gone_at_ask = 0;
    fetch_left = -1;
    snap(&now);
    check("... with the host gone right after SEL: restored all the same (nothing fetched after SEL)",
          rc == 0 && same(&now, &want));

    /* ---- the rule: B + C <= the pool's sectors */
    {
        int wrong = 0, rows = 0;
        printf("  current sectors C / backup sectors B: restored (R) or refused (-):\n");
        for (uint32_t st1 = STREAM_PER - 12u; st1 < 5u * STREAM_PER; st1 += STREAM_PER) {   /* 2..6 sectors a project */
            printf("   C %2u:", 3u * proj_sectors(BIG_SET, st1));
            for (uint32_t st2 = STREAM_PER - 12u; st2 < 5u * STREAM_PER; st2 += STREAM_PER) {
                uint32_t C = 3u * proj_sectors(BIG_SET, st1), B = 3u * proj_sectors(BIG_SET, st2);
                three(BIG_SET, st1, BIG_SET, st2);
                if (pool_used() != (int)C)
                    wrong++;
                rc = restore();
                printf(" B %2u %c", B, rc == 0 ? 'R' : rc == RS_E_ROOM ? '-' : '?');
                wrong += (B + C <= APP_STORE_POOL_N) != (rc == 0) || (rc != 0 && rc != RS_E_ROOM);
                rows++;
            }
            printf("\n");
        }
        check("the rule over 25 pairs (2..6 sectors a project): restored iff the backup's sectors + the FM-1's current ones <= 20, else 32",
              rows == 25 && !wrong);
        /* at the edge: 15 sectors on the FM-1 (three large projects), a backup of one project of k sectors (the other
         * slots empty): 4 and 5 restore (19, 20), 6 and 7 do not (21, 22) */
        wrong = 0;
        for (uint32_t k = 4; k <= 7; k++) {
            uint32_t st2 = (k - 1u) * STREAM_PER - 12u;
            three(BIG_SET, BIG_STREAM, 0, 0);
            proj_set(0, BIG_SET, st2, 300u);
            image_set();
            rc = restore();
            printf("   C 15, B %u (one project): %s\n", proj_sectors(BIG_SET, st2),
                   rc == 0 ? "restored" : rc == RS_E_ROOM ? "refused (32)" : "?");
            wrong += (proj_sectors(BIG_SET, st2) + 15u <= APP_STORE_POOL_N) != (rc == 0) || (rc != 0 && rc != RS_E_ROOM) ||
                     proj_sectors(BIG_SET, st2) != k;
        }
        check("... at the edge: 15 on the FM-1, a backup of one project of 4 or 5 sectors restores, of 6 or 7 is refused",
              !wrong);
    }

    /* ---- measured song projects (app/build/scenarios/dhsong_seqos_ab_song/seqos-song.loom8: 1,208 + 1,942 B) */
    three(1208u, 1942u - 12u, 1230u, 1937u - 12u);
    printf("  a song project: %u sectors; three over three: %u + %u\n", proj_sectors(1208u, 1942u - 12u),
           3u * proj_sectors(1208u, 1942u - 12u), 3u * proj_sectors(1230u, 1937u - 12u));
    rc = restore();
    check("three measured song projects over three: restored", rc == 0 && asks == 1);

    printf(fails ? "restore room test: %d FAIL\n" : "restore room test passed\n", fails);
    return fails ? 1 : 0;
}
