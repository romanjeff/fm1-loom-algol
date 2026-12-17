/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 samples: the factory set (build/gen/samples.h, tools/gen_samples.py: the kits' drums and the sound packs'
 * cores), compiled in on the host, in the bank in flash on the FM-1 (136 KB over three windows, written over USB by the
 * installer or tools/loom_samples.py factory), mono IMA ADPCM at each sample's own rate (4000..48000 Hz), read in place
 * (through the XIP plaintext window). No user samples since Fiber Art Task 3b (owner, 2026-11-04): an old bank's user
 * entries are ignored. One index space, the numbers projects store (a key's sample knob): 0..SMP_NFACT-1 the factory
 * rows (0..3 the drums; 4..15 gone, silent), SMP_NFACT..SMP_PKROW-1 the former user slots (silent, shown "-"), then
 * SMP_PKROW.. the packs' cores (silent until their pack is live). A picker offers the drums and the live cores
 * alone (smp_offer, smp_near).
 *
 * Every SMP_BLK samples a checkpoint holds the decoder's state, so a voice reads any sample through a
 * small cache (smp_cache_t, 80 bytes: a window of SMP_WIN + 1 decoded samples and the decoder's state after
 * it). Forward, the next window carries on from that state (32 IMA steps per 32 samples); backward or after
 * a jump (a loop, a start anywhere) it starts again from the window's checkpoint (33 to SMP_BLK + 1 steps). The
 * format and the sample bank's layout: tools/sampleio.py.
 *
 * The sample bank's windows (SMP_REG*): the data area from the projects' end to the panel calibration, and
 * fm1-base's two extra windows (plat.h PLAT_XDATA1, PLAT_XDATA0), in that order. An offset in the bank is
 * virtual: it runs through the windows end to end (0 = the header, at 0xC1000). A sample's checkpoints lie
 * in one window; its ADPCM may run on from one window into the next (once: smp_t adp2 / split). In the two
 * extra windows no sector holds an update record at 0xF00 (plat.h; tools/sampleio.py keeps "AT" from bytes
 * 0xF06..0xF07, the commit refuses a bank that has it there).
 *
 * Threads: smp_get / smp_at run in the audio interrupt; smp_user_drop / smp_user_scan in the main loop
 * (the upload). A drop makes every user sample vanish at once (smp_get returns 0 from then on: a voice
 * reading one stops) before the flash under them is erased. */
#pragma once
#include <stdint.h>

#define SMP_RATE 22050                    /* the factory samples' rate (a user sample states its own) */
#define SMP_RATE_MIN 4000u                /* a user sample's rate, Hz */
#define SMP_RATE_MAX 48000u
#ifndef SMP_BLK
#define SMP_BLK 128                       /* samples per checkpoint (a power of two): the factory set's, and a bank's
                                           * since version 3 (0.8; 64 before: the checkpoints' 11 % of the bytes
                                           * halved, a jump or a step backwards decoding up to 129 samples, not 65) */
#endif
#define SMP_BLK_V2 64                     /* a version 2 bank's (still read) */
#define SMP_WIN 32                        /* samples a cache window holds (and the next one's first) */
#define SMP_NFENT 28                      /* the bank's entries for the factory set (since 0.8: SMP_E_FACTORY): the 4
                                           * drums, Fiber Art's 8 cores, PhotoSynthesis's 8, the fart engine's (about
                                           * 4), room for 4 (tools/sampleio.py NFENT, loom_samples.js NFENT agree:
                                           * tests/host/bank_test.py) */
#define SMP_NENT SMP_NFENT                /* the entries a bank written now holds: the factory set's alone (formerly
                                           * 44: the set's 12 and 32 user slots, until Fiber Art Task 3b) */
#define SMP_OLD_USER 32                   /* the former user slots' numbers, SMP_NFACT..: kept in the sample knob's
                                           * range, so a project, kit or lock naming one loads as stored (silent) */
#define SMP_PKROW (SMP_NFACT + SMP_OLD_USER)   /* 48: the packs' cores' rows (core i: SMP_PKROW + i, samples.h PKC_*) */
#define SMP_NAME 12
#define SMP_NREG 3                        /* the bank's windows, in the order it fills them */
#define SMP_REG0 0xC1000u                 /* the data area after the projects, up to the calibration: 108 KB */
#define SMP_REG0_SIZE 0x1B000u
/* The two extra windows stop short of V15's protected ranges (owner, 2026-11-03: protected in every build): the factory
 * settings sector 0x93000..0x93FFF, its per-unit Bluetooth data 0xE9000..0xE9FFF (from the Nebula round) and the
 * voices 0xEA000..0xFBFFF, which the FM-1's own firmware keeps there and no package restores. Until the 0.12 merge the
 * windows were PLAT_XDATA1 whole (0xE5000..0xFBFFF, 92 KB) and PLAT_XDATA0 whole (0x93000..0x96FFF, 16 KB): 216 KB, an
 * upload past 128 KB erasing the voices; from the merge to the Nebula round window 1 ran to 0xE9FFF (20 KB, 140 KB in
 * all), over the Bluetooth data */
/* (The SysEx protocol addresses the bank by virtual offset (samples.c smp_reg_of), which maps only these three windows
 * and nothing past them: no frame can name a protected offset, so there is no hostile frame to test; the flash
 * wrappers sb_erase / sb_write refuse the protected ranges anyway) */
#define SMP_REG1 0xE5000u                 /* PLAT_XDATA1 up to the Bluetooth data: 16 KB */
#define SMP_REG1_SIZE 0x4000u
#define SMP_REG2 0x94000u                 /* PLAT_XDATA0 after the factory settings sector: 12 KB */
#define SMP_REG2_SIZE 0x3000u
#define SMP_BANK_SIZE (SMP_REG0_SIZE + SMP_REG1_SIZE + SMP_REG2_SIZE)   /* 136 KB, 134 KB of data */
#define SMP_BANK_SIZE_216 0x36000u        /* a bank made for the old windows: read while its data lies below SMP_REG0_SIZE +
                                           * SMP_REG1_SIZE (124 KB), where both layouts agree (sample.c smp_user_scan) */
#define SMP_BANK_SIZE_140 0x23000u        /* a bank made for the 140 KB windows: read there too (its CRC guards the rest) */
/* flash [off, off + n) touches a protected range (V15's factory settings, per-unit Bluetooth data or voices):
 * samples.c refuses to erase or write it, whatever the windows say */
static inline int smp_flash_protected(uint32_t off, uint32_t n)
{
    uint32_t end = off + n;
    if (end < off)
        return 1;                         /* (wraps: refused) */
    return (off < 0x94000u && 0x93000u < end) || (off < 0xFC000u && 0xE9000u < end);
}
#define SMP_BANK_BASE SMP_REG0            /* flash offset of the bank's header */
#define SMP_BANK_HDR 2048u                /* the header; the data follows */
#define SMP_BANK_MAGIC 0x504D534Cu        /* "LSMP" */
#define SMP_BANK_VER 3u                   /* 3: a checkpoint every SMP_BLK (0.8); 2: every 64 (still read); 1: one
                                           * window at 0xCF000, 16 slots, 22050 Hz (no longer read) */
#define SMP_BANK_VER_OK(v) ((v) == 2u || (v) == 3u)
#define SMP_ENT0 64u                      /* the header's first entry */
#define SMP_ENT 40u                       /* bytes an entry */
#define SMP_HDR_USED (SMP_ENT0 + SMP_NENT * SMP_ENT)    /* 1184: what an upload stages */
#define SMP_HDR_CAP ((SMP_BANK_HDR - SMP_ENT0) / SMP_ENT)   /* 49: the entries the header has room for (an old bank's
                                                              * count is read up to this; its user entries skipped) */
#define SMP_E_FACTORY 0x01u               /* an entry's flags (byte 33): one of the factory set, installed in the bank
                                           * (the installer, the samples page): its factory row or core plays it. An
                                           * entry without it (an old bank's user sample) is ignored */
#define SMP_FACT_NSET 4                   /* the factory set's rows: the drums, 0..3 (tools/gen_samples.py); the set's
                                           * other entries are the packs' cores (smp_pack), no rows */
#define SMP_BREAK 12                      /* the factory break (tools/gen_samples.py): the gone slice engine's default */
#define SMP_NBREAK 4                      /* the breaks' rows, from SMP_BREAK: empty, the break pack having no install
                                           * route since 0.12 (the slice engine gone since) */
#define SMP_BARS_MAX 16                   /* an entry's bars above this: not stated */

typedef struct {
    const uint8_t *adp;                   /* IMA ADPCM, the low nibble first */
    const uint8_t *adp2;                  /* from sample split on (a user sample running into the next window):
                                           * sample split + i is adp2's nibble i */
    const uint32_t *ck;                   /* a checkpoint a block: (predictor & 0xFFFF) | index << 16 */
    uint32_t n;                           /* samples */
    uint32_t split;                       /* where adp2 takes over (even; n: never) */
    uint32_t ls, le;                      /* its loop (le 0: none) */
    uint16_t rate;                        /* Hz: its root plays it at this rate */
    uint8_t root;                         /* the MIDI note it plays at its own rate (kept in the bank format and the
                                           * web tool; no engine reads it since cut 1) */
    uint8_t bars;                         /* a loop of this many bars, 0: not stated (kept in the bank format and the
                                           * web tool) */
    char name[SMP_NAME];
} smp_t;

typedef struct {
    int32_t w;                            /* the window's first sample (a multiple of SMP_WIN), -1 none */
    const smp_t *s;                       /* of this sample */
    int16_t pred;                         /* the decoder after the window's last sample (b[SMP_WIN]) */
    uint8_t idx, rsv;
    int16_t b[SMP_WIN + 1];               /* its samples and the next window's first */
} smp_cache_t;

extern const uint16_t smp_nslots;
static inline int smp_slots(void) { return smp_nslots; }   /* SMP_PKROW + SMP_NPACK: the sample knob's range (every
                                                            * number a project may hold: the former user slots too) */
int smp_factory(void);                    /* the factory rows (16) */
const smp_t *smp_get(int i);              /* 0: nothing there (a gone row, a former user slot, a core not live or not
                                           * in the bank, the bank being written) */
/* the picker's rows (the kit's sample model; a lock, a scramble, a MIDI CC map over them): the drums (0..3), then the
 * live packs' cores (SMP_PKROW + SMP_PKLIVE0..: samples.h SMP_NPACK_LIVE, each pack's own flag); nothing else */
int smp_offer_n(void);                    /* how many */
int smp_offer(int k);                     /* the k-th (k clamped to 0 .. smp_offer_n() - 1) */
int smp_hidden(int i);                    /* row i is not offered */
int smp_near(int v, int from);            /* the knob's value v, come from `from`: v if offered, else the next offered row
                                           * on the way it moved (none: the nearest the other way) */
int smp_from_cc(int v);                   /* a MIDI CC value (0..127) over the offered rows, evenly */
extern const smp_t *(*volatile smp_get_far)(int i);   /* the same through a pointer: for the note-start code in
                                                         * RAM, which cannot call the flash directly (size_fns.py) */
const char *smp_name(int i);              /* "kick", a core's name; a gone row's old name; "-" for any other */
const smp_t *smp_pack(int i);             /* a pack's core i (samples.h PKC_*: tools/packs.py): built in on the host; on
                                           * the FM-1 the bank's factory entry of its name (smp_user_scan); 0: absent */
void smp_fill(smp_cache_t *c, const smp_t *s, int32_t w);     /* decode the window from sample w (a multiple of
                                                                 * SMP_WIN) into the cache */
static inline void smp_cache_reset(smp_cache_t *c) { c->w = -1; c->s = 0; }
/* sample i (0 outside the sample), as a float -1..1 */
static inline float smp_one(smp_cache_t *c, const smp_t *s, int32_t i)
{
    if (i < 0 || (uint32_t)i >= s->n)
        return 0.0f;
    if (i - c->w >= SMP_WIN || i < c->w || c->s != s)
        smp_fill(c, s, i & ~(SMP_WIN - 1));
    return (float)c->b[i - c->w] * (1.0f / 32768.0f);
}
/* play: up to m samples into out[], linearly interpolated, from the position *pos + *fr stepping inc a
 * sample (dir +1 forward, -1 backward) while the position stays in [lo, hi) (clipped to the sample); returns
 * how many it wrote: fewer than m when the position left the range (the caller loops, bounces or ends).
 * *pos and *fr are left where it stopped */
int smp_play(smp_cache_t *c, const smp_t *s, int32_t *pos, float *fr, float inc, int dir, int32_t lo, int32_t hi,
             float *out, int m);

/* the bank's windows: flash offset, size and first virtual offset of window r */
static inline uint32_t smp_reg_off(int r) { return r == 0 ? SMP_REG0 : r == 1 ? SMP_REG1 : SMP_REG2; }
static inline uint32_t smp_reg_size(int r) { return r == 0 ? SMP_REG0_SIZE : r == 1 ? SMP_REG1_SIZE : SMP_REG2_SIZE; }
static inline uint32_t smp_reg_v(int r) { return r == 0 ? 0u : r == 1 ? SMP_REG0_SIZE : SMP_REG0_SIZE + SMP_REG1_SIZE; }
/* the window of virtual offset v (-1: past the bank), *off its flash offset */
static inline int smp_reg_of(uint32_t v, uint32_t *off)
{
    for (int r = 0; r < SMP_NREG; r++)
        if (v - smp_reg_v(r) < smp_reg_size(r)) {
            *off = smp_reg_off(r) + (v - smp_reg_v(r));
            return r;
        }
    return -1;
}

/* the bank (its functions keep the name "user": the bank was the user's until Fiber Art Task 3b) */
void smp_user_attach(const uint8_t *const *reg);   /* where it reads: each window's first byte (the XIP window, RAM
                                                     * on the host; 0: none) */
int smp_user_scan(void);                  /* (re)read its header: its factory entries (the others ignored), 0 = none /
                                           * not valid */
void smp_user_drop(void);                 /* about to be rewritten: its samples vanish now */
int smp_user_count(void);                 /* the bank's factory entries */
const smp_t *smp_entry(int i);            /* factory entry i, 0 .. smp_user_count() - 1 (0: none) */
uint32_t smp_user_bytes(void);            /* its data, bytes */
int smp_fact_known(const uint8_t *e);     /* an entry's name (SMP_NAME bytes) is one of the factory set's: a drum's or
                                           * any pack's core's (app/samples.c sb_end refuses others) */
uint32_t smp_crc32(const uint8_t *p, uint32_t n);
uint32_t smp_crc32_more(uint32_t c, const uint8_t *p, uint32_t n);   /* on from c (start: 0) */
int smp_bank_crc(uint32_t len, uint32_t *crc);   /* the CRC of the bank's data, len bytes from SMP_BANK_HDR through
                                                  * the windows attached; 0 = done */
