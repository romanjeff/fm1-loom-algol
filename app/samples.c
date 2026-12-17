/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* LOOM-8's sample bank over USB-MIDI SysEx (tools/loom_samples.py; the installer and the samples page: app/web/):
 * LOOM-8's own sounds, the factory set (no user samples since Fiber Art Task 3b, owner 2026-11-04). F0 7D 46 4C cmd args.. F7, the
 * the framing X0X's and Felucca's editors also speak, 7-bit bytes, data packed 7 to 8 (a byte of high bits, then up
 * to seven bytes).
 * One bank (slot 0), 136 KB over three flash windows (dsp/sample.h SMP_REG*); an offset is virtual, through the
 * windows end to end: a 2048-byte header (at 0xC1000), then the data.
 *   INFO        1                    -> "LOOM-8 <version>", 0 0 0 0 0 0
 *   SMP_BEGIN  11 slot               -> slot, rc     the bank's user samples vanish, its first sector is erased
 *   SMP_WRITE  12 slot off3 data     -> slot, off3, rc    256 bytes (packed) at off (>= 2048, 256-aligned) of the
 *                                       bank; a 4 KB boundary (a sector of a window) is erased first
 *   SMP_END    13 slot               -> slot, rc     the header staged by SMP_HDR checked (its CRC against the
 *                                       data in flash; no update record in the extra windows; every entry the
 *                                       factory set's, at most SMP_NENT: a user entry refused, rc 5), written last:
 *                                       the commit
 *   (SMP_ERASE 14: gone with the user samples, Fiber Art Task 3b; no tool sends it. Not ours now: unanswered)
 *   SMP_INFO   15 [from]             -> 2, size KB (2 bytes, 7 bits each, low first), used KB (2), count, from, k,
 *                                       then samples from .. from + k - 1: name (0-terminated), rate (3), length
 *                                       in samples (3); k at most SB_INFO_K (ask again from from + k). The count
 *                                       and the samples: the bank's factory entries (an old bank's user entries
 *                                       not counted)
 *   SMP_HDR    16 slot part data     -> slot, part, rc    the header in parts of 320 bytes (packed), into RAM:
 *                                       parts 0..3 (the 1184 bytes used: 64 + SMP_NENT, 28, entries of 40)
 *   SMP_READ   17 slot off3 n2       -> slot, off3, rc, data    n bytes (1..224, 7 bits each, low first) of the bank
 *                                       from virtual offset off, packed: the header and the data as stored (the
 *                                       samples page reads a bank back to keep it as it is: app/web/samples/); rc 1
 *                                       offset, 4 the bank being written (no data)
 *   PING       25                    -> 0
 *   PROF       26 part               -> part, count, then count 32-bit values (5 bytes each, 7 bits, low first): the
 *                                       profiler's running totals (tools/perf_read.py takes differences). part 0:
 *                                       the clock, the frames, engine.h's stages, the slowest block's stages, the
 *                                       load, voices, their cap, saws, guard trips, dropouts, the note-start
 *                                       check's steals; part 1: synth.h's synth_prof (each engine's time, both
 *                                       halves); part 2: each drum track's time.
 *                                       part | 64: the slowest block starts again after this reply
 *   BENCH      27 k reps             -> k, count, name (0-terminated), runs, then 4 32-bit values (5 bytes each, as PROF):
 *                                       the fastest run, the median, the slowest, the samples a run (dsp/bench.h): the
 *                                       hardware profiler's kernel k timed in plat_cycles() (24 MHz) over reps runs
 *                                       (at most 64, and no longer than ~100 ms); k 127: only the count. A build with
 *                                       XY_BENCH=1 only (tools/hw_bench.py); the audio keeps running meanwhile
 *   SELFTEST   29, TORTURE 30         (a build with XY_SELFTEST=1 only: app/selftest.c, app/selftest_mul.c)
 *   SOUND      28 trk pre_lo pre_hi  -> trk, NPRESETS (2 bytes, 7 bits), the preset's engine, its name: factory preset
 *                                       pre (14 bits) put on track trk (0-based), which is selected (USB MIDI in
 *                                       plays it); pre past the table: only the count. tools/preset_prof.py
 * rc: 0 ok, 1 size / offset, 2 erase, 3 write, 4 not begun (the bank is live), 5 header, 6 CRC, 7 no samples,
 * 8 an update record's mark ("AT" at 0xF06 of a sector in PLAT_XDATA0 / 1: the loader would erase it).
 * Every frame is answered (the tool waits for each). The erases and writes run with the interrupts off a
 * sector or a page at a time (the audio drops out while a bank is written): fm1-base's plat_data_erase /
 * plat_data_write (the data area and its extra windows); the bank is read in place (plat_data). Part of the app's
 * unity build, after ui.c; fm1-base hands it the SysEx frames it does not take (app_sysex). */
#define SB_HDR0 0x7D
#define SB_HDR1 0x46
#define SB_HDR2 0x4C
#include "dsp/bench.h"
enum { SB_INFO = 1, SB_BEGIN = 11, SB_WRITE, SB_END, SB_SINFO = 15, SB_HDR, SB_READ, SB_PING = 25, SB_PROF, SB_BENCH, SB_SOUND,
       SB_SELFTEST, SB_TORTURE };
#if XY_SELFTEST
/* SELFTEST 29 (a build with XY_SELFTEST=1 only; app/selftest.c, after this file: its commands and its boot) */
/* its RAM in a section of its own: the optimiser's global merge (LLVM's, JieLi's too) leaves a global with a section
 * alone, so the release's statics keep their merged blocks and engine_render its offsets (tools/u12d/samecode.py) */
#define STX_BSS __attribute__((section(".bss.stx")))
static STX_BSS uint8_t stx_boot;                      /* the self-test boot: every write of the bank refused (-1) */
static STX_BSS uint32_t stx_refused;                  /* the writes refused in it (the bank's, the store's) */
static int stx_sysex(const uint8_t *a, uint32_t na);
static void stm_sysex(const uint8_t *a, uint32_t na);   /* TORTURE 30 (up U12e: app/selftest_mul.c) */
#endif
#define SB_PART 320u                                 /* SMP_HDR: a header part, bytes */
#define SB_NPART ((SMP_HDR_USED + SB_PART - 1u) / SB_PART)
#define SB_INFO_K 12u                                /* SMP_INFO: samples a reply (12 x 18 bytes at most) */
#define SB_READ_MAX 224u                             /* SMP_READ: bytes a reply (256 packed) */

/* the reply being made: F0 7D 46 4C cmd, then 7-bit bytes (rp_*), F7 added as it goes out */
static struct { uint8_t b[320]; uint32_t n; } rp;
/* the staged header (1184 bytes used) and a page of data live in project.c's io_buf (3840 B): a project is
 * never loaded or saved between the frames of an upload (a save in the middle spoils the staged header: the
 * END then fails and the tool says so; so does a restore or a resource transfer in the middle, which borrow the
 * buffer: app.h APP_BACKUP_BUF, sm B2c) */
#define sb_hdr io_buf
#define sb_buf (io_buf + SMP_BANK_HDR)
typedef char sb_fits[(SMP_BANK_HDR + 256u <= sizeof io_buf && SB_NPART * SB_PART <= SMP_BANK_HDR &&
                      SB_INFO_K * (SMP_NAME + 6u) + 16u <= sizeof rp.b &&
                      10u + (SB_READ_MAX + 6u) / 7u * 8u <= sizeof rp.b) ? 1 : -1];
#if XY_BENCH
typedef char sb_bench_fits[BENCH_RAM_BYTES <= sizeof io_buf ? 1 : -1];
#endif
static uint8_t sb_open;                              /* begun: the bank is being written */

static void rp_start(uint32_t cmd)
{
    static const uint8_t head[5] = {0xF0, SB_HDR0, SB_HDR1, SB_HDR2};
    memcpy(rp.b, head, 4);
    rp.b[4] = (uint8_t)cmd;
    rp.n = sizeof head;
}
static void rp_byte(uint32_t v)                      /* one data byte (its low seven bits); room kept for the F7 */
{
    if (rp.n + 1u < sizeof rp.b)
        rp.b[rp.n++] = (uint8_t)(v & 0x7Fu);
}
static void rp_num(uint32_t v, uint32_t groups)      /* v in groups of seven bits, the lowest first */
{
    while (groups--) {
        rp_byte(v);
        v >>= 7;
    }
}
static void rp_text(const char *s, uint32_t max)     /* up to max characters, then a 0 */
{
    while (s && *s && max--)
        rp_byte((uint8_t)*s++);
    rp_byte(0);
}
static void rp_end(void)
{
    rp.b[rp.n++] = 0xF7;
    plat_sysex_send(rp.b, rp.n);
}
/* packed data: groups of up to eight bytes, the first carrying the eighth bits of the rest (bit k: its byte k);
 * returns the bytes made (at most cap) */
static uint32_t rp_unpack(const uint8_t *in, uint32_t nin, uint8_t *out, uint32_t cap)
{
    uint32_t made = 0;
    for (uint32_t g = 0; g < nin && made < cap; g += 8u) {
        uint32_t last = nin - g < 8u ? nin - g : 8u;
        for (uint32_t k = 1; k < last && made < cap; k++)
            out[made++] = (uint8_t)(in[g + k] | (in[g] >> (k - 1u) & 1u) << 7);
    }
    return made;
}
static uint32_t rp_arg(const uint8_t *a, uint32_t groups)   /* a number in groups of seven bits, the lowest first */
{
    uint32_t v = 0;
    for (uint32_t k = groups; k--;)
        v = v << 7 | a[k];
    return v;
}
static int sb_flash(void)                            /* the flash is there (fm1-base's data area and its windows) */
{
    for (int r = 0; r < SMP_NREG; r++)
        if (!plat_data(smp_reg_off(r)) || !plat_data(smp_reg_off(r) + smp_reg_size(r) - 1u))
            return 0;
    return 1;
}
/* the bank's only flash writes: the pages, the sectors, and sb_end's header commit (through sb_write). None ever
 * touches V15's protected ranges (sample.h smp_flash_protected: the factory settings sector, the Bluetooth data and the voices, protected
 * in every build): the windows end before them, and these refuse them anyway */
static int sb_erase(uint32_t v)                      /* the 4 KB sector at virtual offset v (the audio silenced) */
{
    uint32_t off;
#if XY_SELFTEST
    if (stx_boot) {
        stx_refused++;
        return -1;
    }
#endif
    if (smp_reg_of(v, &off) < 0 || smp_flash_protected(off & ~0xFFFu, 0x1000u))
        return -1;
    return plat_data_erase(off);
}
static int sb_write(uint32_t v, const uint8_t *p, uint32_t n)   /* n bytes at v, inside one window */
{
    uint32_t off;
    int r = smp_reg_of(v, &off);
#if XY_SELFTEST
    if (stx_boot) {
        stx_refused++;
        return -1;
    }
#endif
    if (r < 0 || n > smp_reg_off(r) + smp_reg_size(r) - off || smp_flash_protected(off, n))
        return -1;
    return plat_data_write(off, p, n);
}
/* an update record's mark in the bank's data: "AT" at bytes 0xF06..0xF07 of a sector of an extra window (the
 * update loader erases a sector it takes for a record: base/bsp/loader/ldr_core.c) */
static int sb_record_mark(uint32_t len)
{
    for (int r = 1; r < SMP_NREG; r++)
        for (uint32_t s = 0; s < smp_reg_size(r); s += 0x1000u) {
            uint32_t v = smp_reg_v(r) + s + 0xF06u;
            const uint8_t *p = plat_data(smp_reg_off(r) + s + 0xF06u);
            if (v + 2u <= SMP_BANK_HDR + len && p && p[0] == 'A' && p[1] == 'T')
                return 1;
        }
    return 0;
}
static uint32_t sb_rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static uint32_t sb_end(void)
{
    uint32_t len = sb_rd32(sb_hdr + 8), cnt = sb_hdr[6], crc, i;
    if (sb_rd32(sb_hdr) != SMP_BANK_MAGIC || !SMP_BANK_VER_OK(sb_hdr[4]) || sb_hdr[5] || !cnt || cnt > SMP_NENT ||
        len > SMP_BANK_SIZE - SMP_BANK_HDR || sb_rd32(sb_hdr + 16) != SMP_BANK_SIZE)
        return 5;
    for (i = 0; i < cnt; i++)                        /* the factory set's entries alone (no user samples: Task 3b),
                                                      * each of a name the set has (a drum's, a pack core's: not a
                                                      * user sample flagged as the set's, Fiber Art Task 4) */
        if (!(sb_hdr[SMP_ENT0 + i * SMP_ENT + 33u] & SMP_E_FACTORY) || !smp_fact_known(sb_hdr + SMP_ENT0 + i * SMP_ENT))
            return 5;
    if (smp_bank_crc(len, &crc) || crc != sb_rd32(sb_hdr + 12))
        return 6;
    if (sb_record_mark(len))
        return 8;
    if (sb_write(0u, sb_hdr, SMP_ENT0 + cnt * SMP_ENT))   /* (virtual 0: SMP_BANK_BASE, through the guard as the rest) */
        return 3;
    sb_open = 0;
    return smp_user_scan() == (int)cnt ? 0u : 7u;
}

/* SMP_WRITE's work: 256 bytes (fewer at the end) at virtual offset off of an open bank -> its rc */
static uint32_t sb_page(uint32_t off, uint32_t len)
{
    if (!len || (off & 0xFFu) || off < SMP_BANK_HDR || off + len > SMP_BANK_SIZE)
        return 1;                                    /* (pages are 256-aligned, after the header, in the bank) */
    if (!sb_open || smp_user_count())
        return 4;                                    /* (not begun: the bank is live) */
    if (!sb_flash())
        return 3;
    if ((off & 0xFFFu) == 0u && sb_erase(off))      /* a sector's first page: the sector goes first. (A page
                                                      * never crosses a window: they are 4 KB aligned) */
        return 2;
    return sb_write(off, sb_buf, len) ? 3u : 0u;
}

/* a frame (between F0 and F7): 1 = ours, answered */
static int smp_frame(const uint8_t *p, uint32_t n)
{
    static const uint8_t ours[3] = {SB_HDR0, SB_HDR1, SB_HDR2};
    uint32_t rc = 0, i, cmd, na;
    const uint8_t *a;
    if (n < 4u || memcmp(p, ours, sizeof ours))
        return 0;
    cmd = p[3], a = p + 4, na = n - 4u;              /* the command, its arguments */
    rp_start(cmd);
    switch (cmd) {
    case SB_INFO: {
        const char *nm = "LOOM-8 " APP_VERSION;
        for (i = 0; nm[i] && i < 24u; i++)
            rp_byte((uint8_t)nm[i]);
        rp_byte(0);
        for (i = 0; i < 6u; i++)
            rp_byte(0);
        break;
    }
    case SB_PING:
        rp_byte(0);
        break;
    case SB_PROF: {
        uint32_t part = na ? a[0] & 63u : 0u, v[2 + 2 * ENG_PROF_N + 7], nv = 0;
        if (part == 0u) {
            v[nv++] = plat_cycles();
            v[nv++] = eng_prof_frames;
            for (i = 0; i < ENG_PROF_N; i++)
                v[nv++] = eng_prof[i];
            for (i = 0; i < ENG_PROF_N; i++)
                v[nv++] = eng_prof_worst[i];
            v[nv++] = plat_cpu_pct();
            v[nv++] = eng_voices;
            v[nv++] = eng_voices_max;
            v[nv++] = eng_acid_lite_count;           /* (once brocade's saws under the guard; now the 303s' lite
                                                      * switches: engine.c ACID_LITE_ON) */
            v[nv++] = eng_guard_count;
            v[nv++] = plat_xruns();
            v[nv++] = synth_load_steals;
        } else if (part == 1u) {
            for (i = 0; i < 2u * (NENGINE + 1u); i++)
                v[nv++] = synth_prof[i / (NENGINE + 1u)][i % (NENGINE + 1u)];
            for (i = 0; i < 3u; i++)
                v[nv++] = synth_vworst[i];
            if (na && (a[0] & 64u))
                synth_vworst[0] = 0;
        } else if (part == 2u) {
            for (i = 0; i < NTRK; i++)
                v[nv++] = eng_prof_drum[i];
        } else if (part == 4u) {                     /* the slowest block's voices (engine.h eng_vworst) */
            for (i = 0; i < NVOICE + 2u; i++)
                v[nv++] = eng_vworst[i];
        } else if (part == 3u) {                     /* the trace up to the slowest block, two values a word */
            for (i = 0; i < TRACE_N * TRACE_K / 2u; i++)
                v[nv++] = (uint32_t)trace_worst[0][2u * i] | (uint32_t)trace_worst[0][2u * i + 1u] << 16;
        }
        rp_byte(part);
        rp_byte(nv);
        for (i = 0; i < nv; i++)
            rp_num(v[i], 5);
        if (na && (a[0] & 64u))
            eng_prof_reset = 1;
        break;
    }
    case SB_SOUND: {
        uint32_t t = na ? a[0] : 0u, k = na > 2u ? (uint32_t)a[1] | (uint32_t)a[2] << 7 : 0x3FFFu;
        rp_byte(t);
        rp_num((uint32_t)NPRESETS, 2);
#if XY_SELFTEST
        if (stx_boot)                                 /* (the self-test boot: no project to put it on) */
            k = 0x3FFFu;
#endif
        if (t >= NTRK || k >= (uint32_t)NPRESETS || eg_absent(PRESETS[k].par[TP_ENGINE])) {   /* (an absent engine's: refused,
                                                                                          * synth.h eg_absent) */
            rp_byte(127);
            rp_byte(0);
            break;
        }
        load_preset((int)t, &PRESETS[k]);
        proj.trk_sel = (uint8_t)t;
        rp_byte(PRESETS[k].par[TP_ENGINE]);
        rp_text(PRESETS[k].name, SMP_NAME);
        break;
    }
#if XY_SELFTEST
    case SB_SELFTEST:
        stx_sysex(a, na);
        break;
    case SB_TORTURE:
        stm_sysex(a, na);
        break;
#endif
#if XY_BENCH
    case SB_BENCH: {   /* (io_buf lent to the kernels: free between frames, as the upload's staging) */
        uint32_t k = na ? a[0] : 127u, reps = na > 1u ? a[1] : 16u, t[64], nr = 0, start, v[4], j;
        volatile float sink;
        rp_byte(k);
        rp_byte((uint32_t)bench_count());
        if (k >= (uint32_t)bench_count())
            break;
        reps = reps < 1u ? 1u : reps > 64u ? 64u : reps;
        bench_prep((int)k, io_buf);
        sink = bench_run((int)k);                    /* (the first run warms the caches; not counted) */
        start = plat_cycles();
        while (nr < reps && plat_cycles() - start < 2400000u) {
            uint32_t t0 = plat_cycles();
            sink = bench_run((int)k);
            t[nr++] = plat_cycles() - t0;
        }
        (void)sink;
        for (i = 1; i < nr; i++)                     /* (sorted: a few dozen) */
            for (j = i; j > 0u && t[j - 1u] > t[j]; j--) {
                uint32_t x = t[j];
                t[j] = t[j - 1u];
                t[j - 1u] = x;
            }
        v[0] = t[0], v[1] = t[nr / 2u], v[2] = t[nr - 1u], v[3] = BENCH_N;
        rp_text(bench_name((int)k), SMP_NAME);
        rp_byte(nr);
        for (i = 0; i < 4u; i++)
            rp_num(v[i], 5);
        break;
    }
#endif
    case SB_SINFO: {
        uint32_t from = na ? a[0] : 0u, used = (smp_user_bytes() + 1023u) / 1024u, cnt = (uint32_t)smp_user_count(), k;
        k = from < cnt ? cnt - from : 0u;
        k = k > SB_INFO_K ? SB_INFO_K : k;
        rp_byte(2);
        rp_num(SMP_BANK_SIZE / 1024u, 2);
        rp_num(used, 2);
        rp_byte(cnt);
        rp_byte(from);
        rp_byte(k);
        for (i = from; i < from + k; i++) {
            const smp_t *sm = smp_entry((int)i);     /* (every entry: the factory set's too) */
            rp_text(sm->name, SMP_NAME);
            rp_num(sm->rate, 3);
            rp_num(sm->n, 3);
        }
        break;
    }
    case SB_BEGIN:
        if (na < 1u || a[0] != 0u)
            return 1;
        rp_byte(a[0]);
        if (!sb_flash()) {
            rp_byte(2);
            break;
        }
        smp_user_drop();                             /* nothing may read the bank from here */
        sb_open = 1;
        if (sb_erase(0u))                            /* (the header's sector) */
            rc = 2;
        rp_byte(rc);
        break;
    case SB_WRITE:
        if (na < 5u || a[0] != 0u)
            return 1;
        rp_byte(a[0]);
        rp_num(rp_arg(a + 1, 3), 3);                 /* (the offset, back as it came) */
        rp_byte(sb_page(rp_arg(a + 1, 3), rp_unpack(a + 4, na - 4u, sb_buf, 256u)));
        break;
    case SB_READ: {
        uint32_t off, len, j;
        if (na < 6u || a[0] != 0u)
            return 1;
        off = rp_arg(a + 1, 3);
        len = rp_arg(a + 4, 2);
        rp_byte(a[0]);
        rp_num(off, 3);
        if (!len || len > SB_READ_MAX || off >= SMP_BANK_SIZE || !sb_flash())
            rc = 1;
        else if (sb_open)
            rc = 4;
        rp_byte(rc);
        if (rc)
            break;
        if (len > SMP_BANK_SIZE - off)
            len = SMP_BANK_SIZE - off;
        for (i = 0; i < len; i += 7u) {              /* packed 7 to 8, as the pages come (a byte at a time through
                                                      * the windows: a run may cross from one into the next) */
            uint8_t g[7], m = 0;
            for (j = 0; j < 7u && i + j < len; j++) {
                uint32_t fo;
                const uint8_t *p = smp_reg_of(off + i + j, &fo) < 0 ? 0 : plat_data(fo);
                g[j] = p ? *p : 0xFFu;
                m |= (uint8_t)((g[j] >> 7) << j);
            }
            rp_byte(m);
            for (uint32_t k = 0; k < j; k++)
                rp_byte(g[k]);
        }
        break;
    }
    case SB_HDR: {
        uint32_t part;
        if (na < 2u || a[0] != 0u || a[1] >= SB_NPART)
            return 1;
        part = a[1];
        if (part == 0u)
            for (i = 0; i < SB_NPART * SB_PART; i++)
                sb_hdr[i] = 0;
        rp_unpack(a + 2, na - 2u, sb_hdr + part * SB_PART, SB_PART);
        rp_byte(a[0]);
        rp_byte(part);
        rp_byte(0);
        break;
    }
    case SB_END:
        if (na < 1u || a[0] != 0u)
            return 1;
        rp_byte(a[0]);
        rc = !sb_flash() ? 3u : !sb_open ? 4u : sb_end();
        rp_byte(rc);
        if (!rc) {
            char t[16];
            char *e = t;
            int c = smp_user_count();
            if (c >= 10)
                *e++ = (char)('0' + c / 10);
            *e++ = (char)('0' + c % 10);
            for (const char *w = c == 1 ? " sample" : " samples"; *w; w++)
                *e++ = *w;
            *e = 0;
            ui_say("LOADED", t);
        }
        break;
    default:
        return 0;                                    /* not ours */
    }
    rp_end();
    return 1;
}
