/* SPDX-License-Identifier: MPL-2.0 */
/* The bank scan against a bank made for the 140 KB windows (0.12 to the Nebula round): window 1 then ran to 0xE9FFF,
 * and 0xE9000..0xE9FFF is V15's per-unit Bluetooth data, so the bank's window 1 now ends at 0xE8FFF (the bank is 136 KB:
 * dsp/sample.h). A 140 KB bank is read where both layouts agree, below virtual 0x1F000 (124 KB). One with data past it
 * is a REAL old image here: old virtual 0x1F000..0x1FFFF lay at flash 0xE9000 (gone from the windows), old 0x20000..
 * at 0x94000 (now virtual 0x1F000..): the CRC over the data fails and the bank reads as empty.
 *   tests/host/smp_scan_test.sh */
#include "bank.h"
#define SMP_PKC_ONLY                             /* (samples.h: the pack cores' enum, PKC_*, not the tables) */
#include "samples.h"

static int bad;
static void check(const char *what, int ok)
{
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    bad |= !ok;
}
static float gen_sine(int i) { return 8000.0f * (float)((i * 7) % 61 - 30) / 30.0f; }

#define AGREE (SMP_REG0_SIZE + SMP_REG1_SIZE)    /* where the 140 KB layout and this one part: virtual 0x1F000 */
#define OLD_W1_END 0x20000u                      /* the 140 KB layout's window 1 end (virtual), flash 0xEA000 */

/* bank[] holds the image in the 140 KB layout's virtual space; its windows as that layout's flash held them, then as this
 * build's windows see them: window 0 and the first 16 KB of window 1 are the same flash, the old 0xE9000 sector is not in
 * any window now, and the old third window (virtual 0x20000..) is the new third window (flash 0x94000..) */
static void attach_old140(void)
{
    static const uint8_t *w[SMP_NREG] = {bank_w0, bank_w1, bank_w2};
    memset(bank_w0, 0xFF, sizeof bank_w0);
    memset(bank_w1, 0xFF, sizeof bank_w1);
    memset(bank_w2, 0xFF, sizeof bank_w2);
    memcpy(bank_w0, bank, SMP_REG0_SIZE);
    memcpy(bank_w1, bank + SMP_REG0_SIZE, SMP_REG1_SIZE);
    memcpy(bank_w2, bank + OLD_W1_END, SMP_BANK_SIZE - OLD_W1_END);
    smp_user_attach(w);
}

static void factory_mark(int slot) { bank[SMP_ENT0 + (uint32_t)slot * SMP_ENT + 33u] = SMP_E_FACTORY; }

/* Fiber Art Task 2: a pack's core is the bank's factory-marked entry of its name (tools/packs.py; smp_pack), resolved
 * in smp_user_scan; a user sample of that name is not it */
static void t_pack_by_name(void)
{
    const smp_t *a, *u;
    int n;
    bank_reset();
    bank_add("mine", gen_sine, 3000, 60, 0, 16000);
    factory_mark(bank_add("kick", gen_sine, 2000, 60, 0, 16000));
    factory_mark(bank_add("fa snip a", gen_sine, 2500, 60, 0, 22050));
    bank_add("fa punch a", gen_sine, 1500, 60, 0, 22050);           /* (a user's, not the factory set's) */
    bank_seal();
    bank_attach();
    n = smp_user_scan();
    check("t_pack_by_name: the bank's factory entry of the name", n == 2 && (a = smp_pack(PKC_SNIP_A)) &&
                                                                   a->n == 2500 && !strcmp(a->name, "fa snip a"));
    check("  a core not in the bank: 0", !smp_pack(PKC_STITCH_H) && !smp_pack(PKC_CLICK_B));
    check("  a user sample of a core's name: not the core, and no user slot (Task 3b: none)", !smp_pack(PKC_PUNCH_A) &&
          !smp_get(smp_factory()) && !smp_get(smp_factory() + 1) && (u = smp_entry(1)) && !strcmp(u->name, "fa snip a"));
    check("  out of range: 0", !smp_pack(-1) && !smp_pack(SMP_NPACK));
    check("  the drums' rows still play their entries", smp_get(0) && smp_get(0)->n == 2000);
    smp_user_drop();
    check("  the bank dropped (being written): no core", !smp_pack(PKC_SNIP_A));
}

/* the gone factory rows (4..11: sweep .. vinyl, unused since cut 1) and the breaks (12..15): hidden from the pickers;
 * the gone rows play nothing, their names kept */
static void t_gone_rows_hidden(void)
{
    int hid = 1, shown = 1, silent = 1;
    for (int i = 0; i < SMP_PKROW; i++) {
        if (i >= SMP_FACT_NSET)
            hid &= smp_hidden(i);
        else
            shown &= !smp_hidden(i);
    }
    bank_reset();
    factory_mark(bank_add("piano", gen_sine, 2000, 60, 0, 16000));   /* (an old installer's entry) */
    factory_mark(bank_add("vinyl", gen_sine, 2000, 60, 0, 16000));
    bank_seal();
    bank_attach();
    smp_user_scan();
    for (int i = SMP_FACT_NSET; i < SMP_BREAK; i++)
        silent &= !smp_get(i);
    check("t_gone_rows_hidden: rows 4..15 and the former user slots (16..47) hidden, 0..3 not", SMP_FACT_NSET == 4 &&
          hid && shown);
    check("  rows 4..11 play nothing, even with an old factory entry of the name", silent);
    check("  their names kept (piano, vinyl)", !strcmp(smp_name(5), "piano") && !strcmp(smp_name(11), "vinyl"));
}

static void t_gone_row_ignores_user_name(void)
{
    const smp_t *u;
    int n;
    bank_reset();
    bank_add("piano", gen_sine, 2000, 60, 0, 16000);
    bank_seal();
    bank_attach();
    n = smp_user_scan();
    (void)u;
    check("t_gone_row_ignores_user_name: a user sample named piano does not play on row 5 (nor anywhere: ignored)",
          n == 0 && !smp_get(5) && !smp_get(smp_factory()));
}

/* Task 3b (owner, 2026-11-04: no user samples): a bank written before, with user entries (up to 32 of them beside the
 * factory set's), still loads: its factory entries play, its user entries are ignored (never played, no slot), the
 * former user slots' numbers (16..47) silent and shown "-" */
static void t_old_bank_user_ignored(void)
{
    const smp_t *a;
    char nm[12];
    int n, k;
    bank_reset();
    bank_add("mine", gen_sine, 3000, 60, 0, 16000);
    factory_mark(bank_add("kick", gen_sine, 2000, 60, 0, 16000));
    factory_mark(bank_add("fa snip a", gen_sine, 2500, 60, 0, 22050));
    for (k = 0; k < 30; k++) {                   /* (32 user entries in all: the old maximum) */
        snprintf(nm, sizeof nm, "u%d", k);
        bank_add(nm, gen_sine, 300, 60, 0, 16000);
    }
    bank_add("fa punch a", gen_sine, 1500, 60, 0, 22050);
    bank_seal();
    bank_attach();
    n = smp_user_scan();
    check("t_old_bank_user_ignored: an old bank of 34 entries (32 user) loads: its 2 factory entries", n == 2 &&
          smp_user_count() == 2 && bank_cnt == 34 && bank_cnt > SMP_NENT);
    check("  the factory entries play (kick row, a core)", smp_get(0) && smp_get(0)->n == 2000 &&
          (a = smp_pack(PKC_SNIP_A)) && a->n == 2500 && !smp_pack(PKC_PUNCH_A));
    check("  every former user slot (16..47): silent, shown \"-\"", !smp_get(SMP_NFACT) && !smp_get(SMP_NFACT + 31) &&
          !strcmp(smp_name(SMP_NFACT), "-") && !strcmp(smp_name(SMP_NFACT + 31), "-") && SMP_PKROW == SMP_NFACT + 32);
    check("  smp_entry: only the factory entries", smp_entry(0) && !strcmp(smp_entry(0)->name, "kick") && smp_entry(1) &&
          !strcmp(smp_entry(1)->name, "fa snip a") && !smp_entry(2));
}

/* the header holds (2048 - 64) / 40 = 49 entries: an old bank's count up to that is read, past it refused */
static void t_hdr_cap(void)
{
    int k, n;
    bank_reset();
    factory_mark(bank_add("kick", gen_sine, 200, 60, 0, 16000));
    for (k = 1; k < (int)SMP_HDR_CAP; k++)
        bank_add("x", gen_sine, 200, 60, 0, 16000);
    bank_seal();
    bank_attach();
    n = smp_user_scan();
    check("t_hdr_cap: 49 entries (the header's room) read, the one factory entry kept", SMP_HDR_CAP == 49 && n == 1 &&
          smp_get(0) && smp_get(0)->n == 200);
    bank[6] = SMP_HDR_CAP + 1;
    bank_attach();
    check("  50 refused", smp_user_scan() == 0 && !smp_get(0));
}

/* the bank's factory entries: room for Fiber (8 cores) + PhotoSynthesis (8) + the fart engine's (~4) + the 4 drums */
static void t_nfent(void)
{
    check("t_nfent: SMP_NFENT 28, the header's entries (SMP_NENT) the factory set's alone", SMP_NFENT == 28 &&
          SMP_NENT == SMP_NFENT && SMP_HDR_USED == 64u + 28u * 40u && SMP_FACT_NSET + SMP_NPACK <= SMP_NFENT);
}

/* the sample picker (the kit's sample model; a lock, a scramble, a MIDI CC): rows 0..3 (the drums) and the pack cores'
 * rows (SMP_PKROW.., after the former user slots) while their pack is live (samples.h SMP_PKLIVE0, SMP_NPACK_LIVE: per
 * pack since ps P1; Fiber Art's here, first in the enum, PhotoSynthesis' held back), nothing else */
static void t_offer(void)
{
    int live = SMP_NPACK_LIVE, ok = 1, k;
    const int last = SMP_PKROW + SMP_PKLIVE0 + live - 1;   /* (the last live core's row) */
    const smp_t *a;
    bank_reset();
    factory_mark(bank_add("kick", gen_sine, 2000, 60, 0, 16000));
    factory_mark(bank_add("fa snip a", gen_sine, 2500, 60, 0, 22050));
    bank_seal();
    bank_attach();
    smp_user_scan();
    check(live ? "t_offer (live): the drums and the 8 cores" : "t_offer (not live): the drums alone",
          smp_offer_n() == SMP_FACT_NSET + live && live == (live ? 8 : 0) && SMP_PKLIVE0 == 0);
    for (k = 0; k < smp_offer_n(); k++)
        ok &= smp_offer(k) == (k < SMP_FACT_NSET ? k : SMP_PKROW + SMP_PKLIVE0 + k - SMP_FACT_NSET) &&
              !smp_hidden(smp_offer(k));
    check("  in order: 0..3, then the cores' rows",
          ok && smp_offer(-1) == 0 && smp_offer(99) == smp_offer(smp_offer_n() - 1));
    check("  the knob's range covers the former user slots and every core row", smp_slots() == SMP_PKROW + SMP_NPACK &&
          SMP_PKROW == 48);
    check("  up from 3: the first core (live), else 3", smp_near(4, 3) == (live ? SMP_PKROW : 3));
    check("  down from the first core: 3", !live || smp_near(SMP_PKROW - 1, SMP_PKROW) == 3);
    check("  a former user slot (20) turned up: the first core (live), else 3; down: 3",
          smp_near(21, 20) == (live ? SMP_PKROW : 3) && smp_near(19, 20) == 3);
    check("  a gone row (11) up / a break (15) down", smp_near(12, 11) == (live ? SMP_PKROW : 3) && smp_near(14, 15) == 3);
    check("  an offered row stays", smp_near(2, 3) == 2 && smp_near(0, 1) == 0);
    check("  past the last live core: the last", !live || smp_near(last + 1, last) == last);
    check("  a core not live (another pack's, held back): hidden, silent",
          live == SMP_NPACK || (smp_hidden(last + 1) && !smp_get(last + 1)));
    a = smp_get(SMP_PKROW + PKC_SNIP_A);
    check(live ? "  a core's row plays its core, named" : "  a core's row: silent, shown \"-\" (the pack not live)",
          live ? a && a == smp_pack(PKC_SNIP_A) && !strcmp(smp_name(SMP_PKROW + PKC_SNIP_A), "fa snip a")
               : !a && !strcmp(smp_name(SMP_PKROW + PKC_SNIP_A), "-"));
    check("  a core's row whose entry is missing: silent", !smp_get(SMP_PKROW + PKC_STITCH_H));
    check("  past the core rows: silent", !smp_get(SMP_PKROW + SMP_NPACK) && !smp_get(255));
    {   /* a MIDI CC (0..127) maps over the offered rows, evenly, both ends reached */
        int seen[256] = {0}, all = 1;
        for (k = 0; k < 128; k++)
            seen[smp_from_cc(k)]++;
        for (k = 0; k < smp_offer_n(); k++)
            all &= seen[smp_offer(k)] >= 128 / smp_offer_n() - 1;
        check("  a MIDI CC maps over the offered rows (0 the first, 127 the last, each reached)",
              smp_from_cc(0) == 0 && smp_from_cc(127) == smp_offer(smp_offer_n() - 1) && all &&
              !smp_hidden(smp_from_cc(64)));
    }
}

int main(void)
{
    const smp_t *s;
    check("the bank is 136 KB, its windows 108 + 16 + 12", SMP_BANK_SIZE == 136u * 1024u && SMP_REG1_SIZE == 0x4000u &&
                                                             SMP_REG1 + SMP_REG1_SIZE == 0xE9000u);
    check("virtual 0x1F000 is the third window's first byte, flash 0x94000", AGREE == 0x1F000u && smp_reg_v(2) == AGREE);
    /* a 140 KB bank wholly below the line reads whole */
    bank_reset();
    factory_mark(bank_add("kick", gen_sine, 8000, 60, 0, 16000));
    factory_mark(bank_add("snare", gen_sine, 8000, 62, 0, 16000));
    bank_seal();
    put32(bank + 16, SMP_BANK_SIZE_140);
    attach_old140();
    check("a 140 KB bank within 124 KB: both read", smp_user_scan() == 2 && smp_get(0) && smp_get(1));
    /* one ending exactly at 0xE8FFF (virtual 0x1F000) reads too */
    bank_reset();
    factory_mark(bank_add_at("kick", gen_sine, 8000, 60, 0, 16000, AGREE - (63u * 4u + 4000u)));
    bank_seal();
    put32(bank + 16, SMP_BANK_SIZE_140);
    attach_old140();
    check("a 140 KB bank whose data ends at 0xE8FFF: read", smp_user_scan() == 1 && (s = smp_get(0)) &&
                                                          s->n == 8000 && !s->adp2);
    /* a real 140 KB image with data past 124 KB: a second sample in the old 0xE9000 sector, a third beyond it */
    bank_reset();
    factory_mark(bank_add_at("kick", gen_sine, 8000, 60, 0, 16000, AGREE - (63u * 4u + 4000u)));
    factory_mark(bank_add_at("snare", gen_sine, 8000, 61, 0, 16000, AGREE + 0x100u));
    factory_mark(bank_add_at("hat", gen_sine, 8000, 62, 0, 16000, OLD_W1_END + 0x100u));
    bank_seal();
    put32(bank + 16, SMP_BANK_SIZE_140);
    attach_old140();
    check("a 140 KB image with data past 124 KB: the CRC fails, the bank reads as empty",
          smp_user_scan() == 0 && smp_user_count() == 0 && smp_get(0) == 0 && smp_get(1) == 0);
    /* a length past this bank's whole data is refused before the CRC reads anything */
    put32(bank + 8, 138000u);
    attach_old140();
    check("a 140 KB header claiming 138000 B of data: refused", smp_user_scan() == 0 && smp_user_count() == 0);
    t_pack_by_name();
    t_gone_rows_hidden();
    t_gone_row_ignores_user_name();
    t_old_bank_user_ignored();
    t_hdr_cap();
    t_nfent();
    t_offer();
    printf("smp scan: %s\n", bad ? "FAILED" : "all ok");
    return bad;
}
