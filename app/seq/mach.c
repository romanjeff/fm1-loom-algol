/* SPDX-License-Identifier: GPL-3.0-only */
/* The song machine's block: the load's clamp and a new machine scene (mach.h). Main loop only (a load, an edit). */
#include "pattern.h"
#include "plpages.h"
#include "mach.h"

static void mach_zero(void *p, uint32_t n)               /* (the firmware's -O2 units are freestanding: no string.h) */
{
    uint8_t *b = (uint8_t *)p;
    while (n--)
        *b++ = 0;
}
#if SIG_BUILT
int mach_sig_pre(const mach_block_t *m, int sc)          /* scene sc's nibble (mach.h; out of range: 0) */
{
    return sc < 0 || sc >= MACH_NSC ? 0 : (int)((unsigned)m->rsv2[1 + (sc >> 1)] >> (4 * (sc & 1)) & 15u);
}
void mach_sig_pre_put(mach_block_t *m, int sc, int v)    /* ... written whole (v & 15) */
{
    if (sc >= 0 && sc < MACH_NSC) {
        unsigned sh = 4u * (unsigned)(sc & 1);
        m->rsv2[1 + (sc >> 1)] = (uint8_t)(((unsigned)m->rsv2[1 + (sc >> 1)] & ~(15u << sh)) | ((unsigned)v & 15u) << sh);
    }
}
#endif

/* a player some kind of track offers (a kit's or a synth's): the kind is the track's engine's, which the block does not
 * know; the player in force is plp_eff's on top (seq.c gen_eff, pages.c pl_type) */
static int mach_pl_load(int pl)
{
    return plp_load(PLK_SYNTH, pl) == pl || plp_load(PLK_KIT, pl) == pl ? pl : PL_OFF;
}

void mach_clamp(mach_block_t *m)
{
    if (m->ver != MACH_VER) {                              /* never written (format 21's tail), or not this layout */
        mach_zero(m, sizeof *m);
        return;
    }
#if MOD_FUGUE && FUGUE_LIVE
    if (m->mode >= NMODE || (!SONG_LIVE && m->mode != MODE_COMPOSE))
#else
    if (m->mode >= NMODE || m->mode == MODE_FUGUE || (!SONG_LIVE && m->mode != MODE_COMPOSE))
#endif
        m->mode = MODE_COMPOSE;                            /* (no route to a machine mode while it is held back: G6) */
#if SIG_BUILT
    m->flags &= MACH_F_SCALE | MACH_F_SIG;                 /* (the two flags; the rest reserved) */
    m->rsv = 0;
    m->rsv2[0] = 0;                                        /* (the stream's mark: project.c's, read before the clamp) */
    for (int i = 1 + (MACH_NSC + 1) / 2; i < (int)sizeof m->rsv2; i++)
        m->rsv2[i] = 0;                                    /* (past the signature bakes' nibbles: reserved) */
    m->rsv2[1 + (MACH_NSC >> 1)] &= 0x0Fu;                 /* (past scene 11's nibble none) */
#else
    m->flags &= MACH_F_SCALE;                              /* (the one flag; the rest reserved) */
    m->rsv = 0;
    mach_zero(m->rsv2, sizeof m->rsv2);
#endif
    m->hand[MACH_NSC >> 1] &= 0x0Fu;                       /* (the hand picks kept: mach_hand; past scene 11's nibble none) */
    for (int s = 0; s < MACH_NSC; s++) {
        mach_sc_t *c = &m->sc[s];
        if (c->used != 1) {                                /* (a scene the machine does not use holds nothing) */
            mach_zero(c, sizeof *c);
            mach_hand_put(m, s, 0);
#if SIG_BUILT
            mach_sig_pre_put(m, s, 0);
#endif
            continue;
        }
#if SIG_BUILT
        if (mach_sig_pre(m, s) > NPATT || !c->trk[0].baked || c->trk[0].baked > NPATT)
            mach_sig_pre_put(m, s, 0);                     /* (only a baked track 1 keeps track 5's pattern from before) */
#endif
        mach_hand_put(m, s, mach_hand_of(m, s));           /* (tracks 2-4's bits only) */
        if (c->style >= NSTYLE)
            c->style = ST_HIPHOP;
        if (c->fam > 4)
            c->fam = 0;
#if MOD_FUGUE
        if ((c->rsv & 0x7Fu) > 101u)                       /* (the fugue's scene byte, mach.h mach_strict: Strictness past
                                                            * 101 reads the default 0; ENTRY, bit 7, kept) */
            c->rsv &= 0x80u;
#else
        c->rsv = 0;
#endif
        for (int t = 0; t < MACH_NTRK; t++) {
            mach_trk_t *k = &c->trk[t];
            k->pl = (uint8_t)mach_pl_load(k->pl);
            if (k->speed > 4)
                k->speed = MACH_SPEED_DEF;
            if (k->entropy > 100)
                k->entropy = 100;
            if (k->baked > NPATT)
                k->baked = 0;
            if (k->eng >= NENGINE) {                       /* (a sound of an engine this build does not number: the track's) */
                k->eng = 0;
                k->snd = 0;
            }
            if (!k->baked || k->pre > NPATT)
                k->pre = 0;                                /* (only a baked track keeps where it came from) */
        }
    }
}

static __attribute__((noinline)) uint32_t mach_hash(uint32_t x)                     /* (lowbias32: a well-mixed seed from a number and a track) */
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

/* the lead's player per style: the arp over the chords in every style (ruling 4: only the arp lead follows the chords);
 * ui.c style_apply sets it by the style table's lead role (none: off) when a scene gets its style */
static const uint8_t MACH_LEAD[NSTYLE] = {MACH_PL_ARP, MACH_PL_ARP, MACH_PL_ARP, MACH_PL_ARP, MACH_PL_ARP, MACH_PL_ARP};

void mach_scene_new(mach_block_t *m, int sc, int from, uint32_t rnd)
{
    mach_sc_t *c, n;
    if (sc < 0 || sc >= MACH_NSC || from >= MACH_NSC || (from >= 0 && !mach_scene(m, from)))
        return;
    if (m->ver != MACH_VER) {                              /* the first machine scene: the block from nothing */
        mach_zero(m, sizeof *m);
        m->ver = MACH_VER;
    }
    c = &m->sc[sc];
    if (from >= 0)
        n = m->sc[from];
    else {
        static const uint8_t PL[MACH_NTRK - 1] = {MACH_PL_GROOVE, MACH_PL_BASS, MACH_PL_CHORDS};
        mach_zero(&n, sizeof n);
        n.style = ST_HIPHOP;
        for (int t = 0; t < MACH_NTRK; t++) {
            n.trk[t].pl = t < MACH_NTRK - 1 ? PL[t] : MACH_LEAD[ST_HIPHOP];
            n.trk[t].speed = MACH_SPEED_DEF;
            n.trk[t].entropy = MACH_ENTROPY_DEF;
        }
    }
#if MOD_FUGUE && FUGUE_LIVE
    int keep = -1;                                         /* (fugue Task 12: a black key in fugue mode keeps the theme: the
                                                            * leader's seed, the lowest fugue voice's, seed[0]; the other
                                                            * voices fresh; ENTRY development) */
    if (from >= 0 && m->mode == MODE_FUGUE)
        for (int t = MACH_NTRK - 1; t >= 0; t--)
            keep = n.trk[t].pl == MACH_PL_FUGUE ? t : keep;
#endif
    for (int t = 0; t < MACH_NTRK; t++) {                  /* fresh seeds: never the ones the scene came from */
        uint16_t was = n.trk[t].seed, v = (uint16_t)mach_hash(rnd + (uint32_t)t * 0x9E3779B9u);
#if MOD_FUGUE && FUGUE_LIVE
        if (t == keep)
            continue;
#endif
        n.trk[t].seed = from >= 0 && v == was ? (uint16_t)(v ^ 1u) : v;
    }
#if MOD_FUGUE && FUGUE_LIVE
    if (keep >= 0)
        n.rsv = mach_rsv_put(mach_strict(&n), 1);
#endif
    n.used = c->used;                                      /* (the scene complete, seeds and all, before it reads as a
                                                            * machine scene: the sequencer reads the block at use) */
    mach_hand_put(m, sc, from >= 0 ? mach_hand_of(m, from) : 0);   /* (from's hand picks come with its sounds) */
#if SIG_BUILT
    mach_sig_pre_put(m, sc, from >= 0 ? mach_sig_pre(m, from) : 0);   /* (with its baked bytes) */
#endif
    *c = n;
    c->used = 1;                                           /* last */
}

#if MOD_FUGUE && FUGUE_LIVE
void mach_scene_fugue(mach_block_t *m, int sc, uint32_t rnd, const uint8_t *eng, const uint16_t *snd)
{
    mach_sc_t n;
    if (sc < 0 || sc >= MACH_NSC)
        return;
    if (m->ver != MACH_VER) {
        mach_zero(m, sizeof *m);
        m->ver = MACH_VER;
    }
    mach_zero(&n, sizeof n);
    n.style = ST_HIPHOP;
    for (int t = 0; t < MACH_NTRK; t++) {
        n.trk[t].pl = MACH_PL_FUGUE;
        n.trk[t].speed = MACH_SPEED_DEF;                   /* (BUSY mid: mach_busy's index 2) */
        n.trk[t].entropy = MACH_FG_ENT_DEF;
        n.trk[t].seed = (uint16_t)mach_hash(rnd + (uint32_t)t * 0x9E3779B9u);
        n.trk[t].eng = eng[t];
        n.trk[t].snd = snd[t];
    }
    n.used = m->sc[sc].used;
    mach_hand_put(m, sc, 0);
    m->sc[sc] = n;
    m->sc[sc].used = 1;                                    /* last */
}
#endif

void mach_scale_chosen(mach_block_t *m)
{
    if (m->ver != MACH_VER) {
        mach_zero(m, sizeof *m);
        m->ver = MACH_VER;
    }
    m->flags |= MACH_F_SCALE;
}

/* S13: an empty project (no step in any pattern, no lock lane, no generator record byte, no machine scene) enters a
 * machine mode without the "new idea" question (ui.c idea_blank adds the tracks' players) */
int mach_project_empty(const patterns_t *P)
{
    for (int s = 0; s < MACH_NSC; s++)
        if (mach_scene(&P->mach, s))
            return 0;
    for (int l = 0; l < NLANE; l++)
        if (P->lane[l].used)
            return 0;
    for (int t = 0; t < NTRK; t++)
        for (int i = 0; i < GEN_B; i++)
            if (P->gen.rec[t][i])
                return 0;
    for (int t = 0; t < NSEQT; t++)
        for (int p = 0; p < NPATT; p++)
            for (int i = 0; i < NSTEP; i++)
                for (int k = 0; k < SN; k++)               /* (seq.h step_empty's rule: a note, or a kit's sound bits) */
                    if (P->pat[t][p].st[i].note[k])
                        return 0;
    return 1;
}

__attribute__((noinline)) void mach_reroll(mach_block_t *m, int sc, int t, uint32_t rnd)
{
    if (!mach_scene(m, sc))
        return;
    for (int i = 0; i < MACH_NTRK; i++)
        if (t < 0 || i == t) {
            uint16_t was = m->sc[sc].trk[i].seed, v = (uint16_t)mach_hash(rnd + (uint32_t)i * 0x9E3779B9u);
            m->sc[sc].trk[i].seed = v == was ? (uint16_t)(v ^ 1u) : v;   /* (one byte pair: the sequencer recompiles on it) */
        }
}

void mach_scene_copy(mach_block_t *m, int to, int from)
{
    if (to < 0 || to >= MACH_NSC || to == from)
        return;
    if (!mach_scene(m, from)) {
        m->sc[to].used = 0;
        return;
    }
    m->sc[to].used = 0;                                    /* (the settings whole before it reads as a machine scene) */
    {
        mach_sc_t n = m->sc[from];
        n.used = 0;
        m->sc[to] = n;
    }
    mach_hand_put(m, to, mach_hand_of(m, from));           /* (its hand picks with its sounds) */
#if SIG_BUILT
    mach_sig_pre_put(m, to, mach_sig_pre(m, from));        /* (with its baked bytes) */
#endif
    m->sc[to].used = 1;
}

uint16_t snd_ref_factory(const char name[NAME_LEN])
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < NAME_LEN && name[i]; i++)
        h = (h ^ (uint8_t)name[i]) * 16777619u;
    return (uint16_t)(1u + h % (SND_USER - 1u));
}
