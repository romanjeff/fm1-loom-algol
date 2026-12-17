/* SPDX-License-Identifier: GPL-3.0-only */
/* What the user sees of a refused generator note (design addendum 3.2): a ">DROP n" tag on the selected track's header for two
 * seconds after a refusal, and a rate-limited message "NOTES DROPPED" with the track number on any page. Pure: the caller feeds
 * it the sequencer's per-track counts (seq_gen_notes_dropped) and the clock (plat_ms), once per frame. A UI unit of the unity
 * build (app.c), like plpages.c and gen_edit.c. */
#ifndef GEN_DROP_H
#define GEN_DROP_H
#include <stdint.h>

#define GDU_N 8                       /* tracks (NTRK) */
#define GDU_TAG_MS 2000u              /* the header tag shows this long after a refusal */
#define GDU_QUIET_MS 2000u            /* a message needs this long without a refusal on any track */
#define GDU_MSG_GAP_MS 3000u          /* and at least this long since the last message */

typedef struct {
    uint16_t seen[GDU_N];             /* the counts at the last poll */
    uint32_t last_ms[GDU_N];          /* the poll that last saw a track's count grow */
    uint32_t any_ms, msg_ms;          /* the last refusal on any track; the last message */
    uint8_t active;                   /* bit t: track t has had a refusal since its count was last cleared */
    uint8_t any, msg;                 /* any_ms / msg_ms are valid */
} gdu_t;

void gdu_init(gdu_t *u);
/* one frame: cnt[t] = seq_gen_notes_dropped(t), now_ms = plat_ms(). Returns the track (0..7) to announce with
 * say("NOTES DROPPED", "t<track + 1>"), or -1. A count that fell was cleared by a start from the top: no event. */
int gdu_poll(gdu_t *u, const uint16_t cnt[GDU_N], uint32_t now_ms);
/* the n of ">DROP n" for a track at now_ms, or 0 when no tag is due */
unsigned gdu_tag(const gdu_t *u, int trk, uint32_t now_ms);
#endif
