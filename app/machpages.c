/* SPDX-License-Identifier: MPL-2.0 */
/* The song machine's HOME pages (song machine plan Task 6; spec 2026-11-07-song-fugue-machine-design.md S1, S3, S13):
 * page 1, every build: the project's mode, the key and scale (the conductor's, written into every scene: per project),
 * the tempo; page 2 in a machine mode: the scene's tracks 1-4 (Task 7 gives it its knobs and keys). Included by app.c
 * after pages.c (its bands, faces and knob strip) and before ui.c (which turns the knobs: mode_knob, mach_mode_set).
 * The page groups (HOME: Mode, Arrange, Song; Mode, Machine in a machine mode) are pages.c's grp_page. */

static const char *const MODE_NAME[NMODE] = {"compose", "fugue", "song"};
static const char *const STYLE_NAME[NSTYLE] = {"hip hop", "new wave", "goth", "house", "trance", "techno"};
#if MOD_SONG && SONG_LIVE
static const char *mach_style_name(int sc) { return STYLE_NAME[pats.mach.sc[sc % MACH_NSC].style % NSTYLE]; }   /* (pages.c's
                                                     * Arrange and Song: a machine scene's style, Task 14) */
#endif
/* the fugue machine live (fugue Task 9a: its mode on page 1, its entry and exit, ui.c mach_mode_go's fugue branch) */
#define FUG_MODE (MOD_FUGUE && FUGUE_LIVE && SONG_LIVE)
#define FUG_PIC (FUG_MODE && MOD_FUGUE_PIC)       /* (fugue Task 14: the fugue player's picture; 0 the plan's cut 1) */
/* a mode page 1's encoder offers: compose; song while the song machine is live (G6: no route to it while it is held
 * back); fugue while the fugue machine is live (fugue Task 9a; fg T14 fix, the owner's order: compose -> song -> fugue on
 * the knob, mode_pos; the stored mode numbers, mach.h MODE_*, as they were; the knob shows the mode's name only) */
#if FUG_MODE
static int mode_offered(int m) { return m == MODE_COMPOSE || m == MODE_SONG || m == MODE_FUGUE; }
static const uint8_t MODE_ORD[NMODE] = {MODE_COMPOSE, MODE_SONG, MODE_FUGUE};   /* (the knob's order: ui.c mode_knob) */
static int mode_pos(int m) { return m == MODE_SONG ? 1 : m == MODE_FUGUE ? 2 : 0; }   /* (a mode's place in it) */
#else
static int mode_offered(int m) { return m == MODE_COMPOSE || (MOD_SONG && SONG_LIVE && m == MODE_SONG); }
#endif
static int mode_now(void) { return mach_on() ? pats.mach.mode % NMODE : MODE_COMPOSE; }
/* the current scene in a machine mode, a machine scene (its style on page 1, ALGO's): -1 none */
static int mach_style_sc(void) { return mach_on() && mach_scene(&pats.mach, cur_scene()) ? cur_scene() : -1; }
#if FUG_MODE
static int fug_algo_sc(void);                       /* (below: the current scene a fugue's, ALGO its STRICT) */
static char *fug_strict_s(const mach_sc_t *c, char *t);
#endif

static void mode_knobs(knob_t *k)
{
    const uint8_t *g = proj.trk[AUX_BRAIN].par;
    char t[12];
    kname(&k[0], "MODE", MODE_NAME, mode_now(), NMODE);   /* (its name only: no dial, so the knob's order is mode_knob's) */
    kname(&k[1], "KEY", NOTE_NAME, g[TP_E2] % 12u, 12);
    kname(&k[2], "SCALE", BS_NAME, g[TP_E3] % NBS, NBS);
    tempo_text(t);
    kv(&k[3], "BPM", t, (int)proj.tempo_x10 / 10 - 40, 180);
}
static void mode_tag(char *t)                       /* "project"; a machine scene's: "S1>hip hop" */
{
    int sc = mach_style_sc();
    if (sc < 0) {
        s_cat(t, ui.page == P_MACH ? "no machine scene" : "project");
        return;
    }
#if FUG_MODE
    if (fug_algo_sc() >= 0) {                       /* (a fugue scene: "S1>strict 80", fugue Task 11a) */
        fug_strict_s(&pats.mach.sc[sc], s_cat(num_s((uint32_t)sc + 1u, s_cat(t, "S")), ">"));
        return;
    }
#endif
    s_cat(s_cat(num_s((uint32_t)sc + 1u, s_cat(t, "S")), ">"), STYLE_NAME[pats.mach.sc[sc].style % NSTYLE]);
}

#if !(MOD_SONG && SONG_LIVE)                         /* (the song machine live: page 1 the circle of fifths, below) */
/* page 1: the mode, the key and scale, the tempo; the scene's style in a machine mode */
static void draw_mode(void)
{
    const uint8_t *g = proj.trk[AUX_BRAIN].par;
    int m = mode_now(), key = g[TP_E2] % 12u, sc = g[TP_E3] % NBS, st = mach_style_sc();
    uint32_t h = hash_u(hash_u(2166136261u, 0x3Du), (uint32_t)m | (uint32_t)key << 4 | (uint32_t)sc << 8 |
                                                     (uint32_t)proj.tempo_x10 << 16);
    char t[40], *e;
    h = hash_u(h, st < 0 ? 0u : (uint32_t)st + 1u + ((uint32_t)pats.mach.sc[st].style << 8));
    if (!begin_main(h))
        return;
    text_c(120, LY(8, 4), &FONT_M, m == MODE_SONG ? "Song machine" : "Compose", K_TEXT);
    e = s_cat(s_cat(t, NOTE_NAME[key]), " ");
    s_cat(e, BS_NAME[sc]);
    text_c(120, LY(46, 40), &FONT_B, t, K_TEXT);
    tempo_text(t);
    s_cat(t + s_len(t), " BPM");
    text_c(120, LY(70, 60), LY(&FONT_B, &FONT_S), t, K_DIM);
    if (st >= 0) {
        s_cat(s_cat(num_s((uint32_t)st + 1u, s_cat(t, "scene ")), ": "), STYLE_NAME[pats.mach.sc[st].style % NSTYLE]);
        if (!LARGE)
            text_c(120, 98, &FONT_S, t, K_NOW);
    } else if (!LARGE)
        text_c(120, 100, F_CAP, "key and scale: every scene's", K_DIM);
    cv_blit(0, MAIN_Y);
}
#endif

#if MOD_SONG
/* ---- HOME page 2 in a machine mode (spec S3, S12): the scene's tracks 1-4, ALGO's on the knobs ---- */
static const char *const SPEED_NAME[5] = {"1/4x", "1/2x", "1x", "2x", "4x"};
#if FUG_MODE
/* fugue Task 11a (the plan's Q2): a fugue voice's speed byte is its BUSY, the busy level (how many notes the voice plays):
 * 1..3 low, mid, high (mach_busy), never a tempo; the rows labelled by voice */
static const char *const BUSY_NAME[3] = {"low", "mid", "high"};
static const char *const VOICE_NAME[MACH_NTRK] = {"S", "A", "T", "B"};
static const char *mach_row_name(int t) { return fug_algo_sc() >= 0 ? VOICE_NAME[t & 3] : TRACK_NAME[t]; }
#else
#define mach_row_name(t) TRACK_NAME[t]
#endif
static int presets_all(void);                       /* (ui.c, below) */
static int preset_engine(int i);
static const char *preset_name(int i, char *t);
/* track t's un-bake waits for its bar in machine scene sc (seq.h ub_req, ub_ack) */
static int ub_waits(int sc, int t) { return seq_ub_waits(&seq, t) && seq.ub_sc == sc; }
/* track t of machine scene sc is baked, as the knobs see it: an un-bake waiting for its bar is live */
static int mach_baked(int sc, int t) { return pats.mach.sc[sc].trk[t].baked && !ub_waits(sc, t); }
static int mach_spd(const mach_trk_t *m)            /* the speed index in force: in the player's range (mach.h) */
{
    int lo, hi;
    mach_speed_range(m->pl, &lo, &hi);
    return clampi(m->speed, lo, hi);
}
static int mach_spd_fixed(int pl)                   /* a player with one speed (off, the steps): "-" */
{
    int lo, hi;
    mach_speed_range(pl, &lo, &hi);
    return lo == hi;
}
#if FUG_MODE
static const char *mach_spd_name(const mach_trk_t *m)   /* the speed's value: a fugue voice's its BUSY (Task 11a) */
{
    return m->pl == MACH_PL_FUGUE ? BUSY_NAME[mach_busy(m) - 1] : SPEED_NAME[mach_spd(m)];
}
#else
#define mach_spd_name(m) SPEED_NAME[mach_spd(m)]
#endif
/* the engine of the scene's sound for track t (its own: the track's engine), KNOB 1's label */
static const char *mach_eng_name(int t, const mach_trk_t *m)
{
    int e = m->snd && (m->eng == EG_DRUMLINE) == is_drum(t) ? m->eng : proj.trk[t].par[TP_ENGINE];
    return EG_NAME[eg_absent(e) ? EG_KNIT : e % NENGINE];
}
static const char *mach_pl_name(int t, int pl) { return tp_info(TP_PLAYER, is_drum(t) ? EG_DRUMLINE : EG_KNIT)->names[pl % NPL]; }
/* KNOB 1's list for track t: entry 0 the track's own sound; then a kit track's kits (the factory kits, the user kits
 * saved), a synth track's presets engine by engine in engine order (each engine's factory presets, then the user presets
 * saved from it; an engine the build leaves out: none). Entry `want`'s engine and reference (mach.h SND_USER) into
 * *eng, *ref; *at: the entry (ce, cr) is, -1 none. Returns the entries */
static int msnd_list(int t, int want, uint8_t *eng, uint16_t *ref, int ce, uint16_t cr, int *at)
{
    int n = 1;
    *at = cr ? -1 : 0;
    *eng = 0;
    *ref = 0;
    if (is_drum(t)) {
        for (int k = 0; k < NKITS; k++) {
            uint16_t r;
            if (k >= NFKITS && !user_kit_name[k - NFKITS][0])
                continue;
            r = k < NFKITS ? snd_ref_factory(kit_name(k)) : (uint16_t)(SND_USER + (unsigned)(k - NFKITS));
            if (ce == EG_DRUMLINE && r == cr)
                *at = n;
            if (n++ == want) {
                *eng = EG_DRUMLINE;
                *ref = r;
            }
        }
        return n;
    }
    for (int e = 0; e < NENGINE; e++) {
        if (!eg_synth(e) || eg_absent(e))
            continue;
        for (int i = 0; i < presets_all(); i++) {
            uint16_t r;
            if (preset_engine(i) != e)
                continue;
            r = i < NPRESETS ? snd_ref_factory(PRESETS[i].name) : (uint16_t)(SND_USER + (unsigned)(i - NPRESETS));
            if (ce == e && r == cr)
                *at = n;
            if (n++ == want) {
                *eng = (uint8_t)e;
                *ref = r;
            }
        }
    }
    return n;
}
static const char *mach_snd_name(int t, const mach_trk_t *m, char *b)   /* the scene's sound for track t ("own": the track's) */
{
    int i;
    *b = 0;
    if (!m->snd || (m->eng == EG_DRUMLINE) != is_drum(t) || (i = ui_snd_find(m->eng, m->snd)) < 0)
        return "own";
    if (m->eng == EG_DRUMLINE) {
        kit_label(i, b);
        return b;
    }
    return preset_name(i, b);
}
static void mach_knobs(knob_t *k)                   /* KNOB 1 the sound, 2 the player, 3 the speed, 4 the entropy */
{
    int sc = cur_scene(), t = sel_trk();
    const mach_trk_t *m;
    static char b[24];
    if (!mach_on() || t >= MACH_NTRK || !mach_scene(&pats.mach, sc))
        return;
    m = &pats.mach.sc[sc].trk[t];
    {                                               /* (the engine's name on the knob, as the knobs' names: "KNIT", "KIT") */
        static char lab[12];
        const char *n = mach_eng_name(t, m);
        int i = 0;
        for (; n[i] && i < (int)sizeof lab - 1; i++)
            lab[i] = (char)(n[i] >= 'a' && n[i] <= 'z' ? n[i] - 32 : n[i]);
        lab[i] = 0;
        while (i > 4 && text_w(&FONT_XS, lab) > 44)
            lab[--i] = 0;                           /* ("JACQ": a long name to the knob's room) */
#if FUG_MODE
        {                                           /* (one word too wide for the knob, the tenor's "harmonium": two
                                                     * lines, broken with a hyphen, not cut; fugue Task 11a) */
            const char *v = mach_snd_name(t, m, b);
            uint32_t n = s_len(v), h = n / 2 + (n & 1u);
            if (!v[s_find_sp(v)] && text_w(&FONT_XS, v) > 48 && n < sizeof k[0].val - 3u) {
                char w[sizeof k[0].val];
                for (uint32_t j = 0; j < h; j++)
                    w[j] = v[j];
                s_cat(s_cat(w + h, "- "), v + h);
                kv(&k[0], lab, w, 0, 0);
            } else
                kv(&k[0], lab, v, 0, 0);
        }
#else
        kv(&k[0], lab, mach_snd_name(t, m, b), 0, 0);
#endif
    }
    kv(&k[1], "PLAYER", mach_baked(sc, t) ? "baked" : mach_pl_name(t, m->pl), 0, 0);
#if FUG_MODE
    if (fug_algo_sc() >= 0 && (m->pl == MACH_PL_FUGUE || m->pl == MACH_PL_OFF)) {   /* (a fugue scene's voice, or one
                                                     * dropped there: KNOB 3 its BUSY, Task 11a; another player its speed) */
        if (m->pl == MACH_PL_FUGUE && !mach_baked(sc, t))
            kname(&k[2], "BUSY", BUSY_NAME, mach_busy(m) - 1, 3);
        else
            kv(&k[2], "BUSY", "-", 0, 0);
    } else
#endif
    if (mach_spd_fixed(m->pl) || mach_baked(sc, t))   /* (a baked track: KNOB 3 inert, mach_knob) */
        kv(&k[2], "SPEED", "-", 0, 0);
    else
        kname(&k[2], "SPEED", SPEED_NAME, mach_spd(m), 5);
    if (mach_has_entropy(m->pl))
        kn(&k[3], "ENTROPY", m->entropy, 100);
    else
        kv(&k[3], "ENTROPY", "-", 0, 0);
}
/* the spoken words of page 2's knobs (ui.c sp_knobs): ALGO's track baked is said as its row shows it, "PLAYER baked P<n>" (its
 * pattern) and no speed (Task 17's re-review ruling, Task 18); the knob band (mach_knobs) draws its SPEED "-",
 * KNOB 3 inert there (ui.c mach_knob; fix 1) */
static void mach_knobs_say(knob_t *k)
{
    int sc = cur_scene(), t = sel_trk();
    static char b[16];
    if (!mach_on() || t >= MACH_NTRK || !mach_scene(&pats.mach, sc) || !mach_baked(sc, t))
        return;
    b[0] = 0;
    num_s((uint32_t)pats.mach.sc[sc].trk[t].baked, s_cat(b, "baked P"));
    kv(&k[1], "PLAYER", b, 0, 0);
    k[2].name = 0;
}
/* the machine scenes 1-11 (the black keys) in a row at y: the one playing filled, the others in use framed bright, the
 * unused faint; the one cued framed, "next" under it until it comes */
static void mach_strip(int32_t y, int32_t h)
{
    int sc = cur_scene(), cue = playing() && seq.cue < MACH_NSC && seq.cue != sc ? seq.cue : -1;
    char n[4];
    for (int i = 0; i < MACH_NSC; i++) {
        int32_t x = 10 + i * 20;
        int on = mach_scene(&pats.mach, i);
        if (i == sc)
            cv_round(x, y, 18, h, 3, K_NOW);
        else
            cv_frame(x, y, 18, h, 3, i == cue ? K_TEXT : on ? K_DIM : K_LINE, K_BG);
        num_s((uint32_t)i + 1u, n);
        text_c(x + 9, cap_y(y, h, F_CAP), F_CAP, n, i == sc ? K_BG : on || i == cue ? K_TEXT : K_DIM);
    }
    if (cue >= 0)
        text_c(19 + cue * 20, y + h + 2, F_CAP, "next", K_TEXT);
}
#if !SONG_LIVE                                       /* (live: page 2 the table, below) */
/* page 2: the strip, then tracks 1-4 (small type: each its sound, player and speed; large: ALGO's) */
static void draw_mach(void)
{
    int sc = cur_scene(), on = mach_scene(&pats.mach, sc), sel = sel_trk(),
        cue = playing() && seq.cue < MACH_NSC && seq.cue != sc ? seq.cue : 0xFF;
    uint32_t h = hash_u(hash_u(2166136261u, 0x3Eu), (uint32_t)sc | (uint32_t)on << 8 | (uint32_t)sel << 12 |
                                                     (uint32_t)cue << 16);
    char t[32], b[24];
    for (int i = 0; i < MACH_NSC; i++)
        h = hash_u(h, (uint32_t)mach_scene(&pats.mach, i));
    for (int i = 0; on && i < MACH_NTRK; i++) {
        const mach_trk_t *m = &pats.mach.sc[sc].trk[i];
        h = hash_u(h, (uint32_t)m->pl | (uint32_t)mach_baked(sc, i) << 8 | (uint32_t)mach_spd(m) << 12 |
                          (uint32_t)m->eng << 16 | (uint32_t)is_drum(i) << 24);
        h = hash_u(h, m->snd);
    }
    if (!begin_main(h))
        return;
    mach_strip(LY(4, 2), LY(16, 18));
    if (!on) {
        num_s((uint32_t)sc + 1u, s_cat(t, "Scene "));
        text_c(120, LY(48, 40), &FONT_B, t, K_TEXT);
        text_c(120, LY(76, 64), F_CAP, "not a machine scene: a black key makes one", K_DIM);
        cv_blit(0, MAIN_Y);
        return;
    }
    for (int i = 0; i < MACH_NTRK; i++) {
        const mach_trk_t *m = &pats.mach.sc[sc].trk[i];
        char *e;
        if (LARGE && i != sel % MACH_NTRK)
            continue;
        e = s_cat(t, mach_baked(sc, i) ? "baked" : mach_pl_name(i, m->pl));
        if (mach_baked(sc, i))
            num_s((uint32_t)m->baked, s_cat(e, " P"));
        else if (!mach_spd_fixed(m->pl))
            s_cat(s_cat(e, " "), SPEED_NAME[mach_spd(m)]);
        if (LARGE) {                                 /* (large type: ALGO's track alone) */
            char n[40];
            s_cat(s_cat(s_cat(n, TRACK_NAME[i]), "  "), t);
            text_c(120, 32, &FONT_B, n, K_NOW);
            text_c(120, 60, &FONT_S, mach_snd_name(i, m, b), K_TEXT);
            continue;
        }
        {
            int32_t y = 38 + i * 20, r = 230 - text_w(&FONT_S, t);
            cv_text(10, y, &FONT_S, TRACK_NAME[i], i == sel ? K_NOW : K_DIM);
            text_fit(36, y, &FONT_S, mach_snd_name(i, m, b), r - 44, i == sel ? K_TEXT : K_DIM);
            cv_text(r, y, &FONT_S, t, mach_baked(sc, i) ? K_DIM : i == sel ? K_NOW : K_TEXT);
        }
    }
    cv_blit(0, MAIN_Y);
}
#endif
/* the "new idea" question (S13; ui.c mach_mode_set): a machine mode chosen on a project already worked on in compose.
 * NEW PROJECT first, the default (this one saved as usual, a new one in that mode); THIS PROJECT: back into the machine
 * here. HOME: neither */
#if FUG_MODE
/* fugue Task 9a (S13 between the machines): THIS PROJECT for mode, asked from the mode in force: 0 offered, else why not
 * (the question's line in its place). Between the machines: never (a song project has song scenes, a fugue project fugue
 * scenes: they stay, and FOLLOW would mean two things). From compose (fix 1, the controller's ruling a-d), neither
 * machine runs over the other's scenes: song where no machine scene is a fugue scene (song's own rule otherwise); fugue
 * where every machine scene (if any: the fugue's scene 1 is made where there is none) is a fugue scene, and where no kit
 * on tracks 1-4 has content (the kit becomes a synth on every entry, for every scene: its steps would play on it).
 * Fix 2 (the controller's ruling a'): a fugue scene has at least one of tracks 1-4 on the fugue's voice and every other
 * one of them off (a voice dropped by hand on page 2 keeps it a fugue scene); a fugue voice beside a song player there is
 * a mixed scene, which neither machine takes (NEW PROJECT only, "mixed scenes here"); a song scene is a song player
 * there and no fugue voice. T9b fix 1 (the controller's T9a fix 2 M1): a scene with every one of tracks 1-4 off is
 * NEUTRAL (FS_NONE): neither machine's, so it blocks neither THIS PROJECT, and no fugue voice's guard holds there
 * (ui.c fug_voice) */
enum { FS_SONG, FS_FUGUE, FS_MIXED, FS_NONE };
static int fug_scene(int s)
{
    int fg = 0, other = 0;
    for (int t = 0; t < MACH_NTRK; t++) {
        int pl = pats.mach.sc[s].trk[t].pl;
        fg |= pl == MACH_PL_FUGUE;
        other |= pl != MACH_PL_FUGUE && pl != MACH_PL_OFF;
    }
    return !fg ? (other ? FS_SONG : FS_NONE) : other ? FS_MIXED : FS_FUGUE;
}
/* fugue Task 11a: the current scene, when its HOME pages are the fugue's (-1 not): a machine scene in fugue mode (a voice
 * set to another player there leaves the fugue, the scene still the project's fugue), or a fugue scene in song mode. Page
 * 1's ALGO is its STRICT (ui.c: no style there, no player ever assigned: the T9b fix 1 carry), page 2's rows S A T B
 * and E3 BUSY, its SEL rows the fugue's (pages.c list_home) */
static int fug_algo_sc(void)
{
    int sc = mach_style_sc();
    return sc >= 0 && (mode_now() == MODE_FUGUE || fug_scene(sc) == FS_FUGUE) ? sc : -1;
}
/* Strictness s's word (the design's §2 band table: the manual's and the picture's) */
static const char *fug_band(int s)
{
    return s >= 80 ? "strict" : s >= 50 ? "imitative" : s >= 20 ? "free imitation" : "free";
}
static char *fug_strict_s(const mach_sc_t *c, char *t)   /* "strict 80" */
{
    return num_s((uint32_t)mach_strict(c), s_cat(t, "strict "));
}
/* no kit on tracks 1-4 has content: a step, a lock lane, a player (the track's compose player not off) or a generator
 * record (the fugue's own record is not the kit's: a fugue project's leader keeps THEME there) */
static int fug_kits_empty(void)
{
    gen_t g;
    for (int t = 0; t < MACH_NTRK; t++) {
        int r = 0;
        if (!is_drum(t))
            continue;
        for (int i = 0; i < GEN_B; i++)
            r |= pats.gen.rec[t][i];
        if (proj.trk[t].par[TP_PLAYER] != PL_OFF || (r && !gen_load(&pats, t, GK_FUGUE, 0, &g)))
            return 0;
        for (int p = 0; p < NPATT; p++)
            for (int i = 0; i < NSTEP; i++)
                if (!step_empty(&pats.pat[t][p].st[i]))
                    return 0;
        for (int l = 0; l < NLANE; l++)
            if (pats.lane[l].used && pats.lane[l].trk == t)
                return 0;
    }
    return 1;
}
static const char *idea_this_no(int mode)
{
    int fg = 0, song = 0;
    if (mode_now() != MODE_COMPOSE)
        return mode == MODE_FUGUE ? "song scenes stay here" : "fugue scenes stay here";
    for (int s = 0; s < MACH_NSC; s++)
        if (mach_scene(&pats.mach, s)) {
            int k = fug_scene(s);
            if (k == FS_MIXED)
                return "mixed scenes here";      /* (both questions: neither machine takes the other's tracks) */
            if (k == FS_FUGUE)
                fg = 1;
            else if (k == FS_SONG)
                song = 1;                        /* (FS_NONE, every track off: neither's) */
        }
    if (mode != MODE_FUGUE)
        return fg ? "fugue scenes stay here" : 0;
    if (song)
        return "song scenes stay here";
    return fug_kits_empty() ? 0 : "kit in use here";   /* (steps, lanes, a player or a record: ruling c'') */
}
#endif
static void list_idea(void)
{
    list_head(ui.idea == MODE_FUGUE ? "fugue machine" : "song machine");
    list_add(ACTION_NAME[A_NEW_PROJ], !(proj.rsv[2] & AUTOSAVE_OFF) ? "this one saved" : ui.dirty ? "unsaved lost" : 0,
             LK_ACTION, A_NEW_PROJ);   /* (AUTOSAVE off: nothing saved, as Setup's NEW PROJECT: review C1) */
#if FUG_MODE
    if (idea_this_no(ui.idea)) {
        list_add(idea_this_no(ui.idea), 0, LK_NOTE, 0);   /* (NEW PROJECT the only answer: the line says why) */
        return;
    }
#endif
    list_add("THIS PROJECT", 0, LK_ACTION, 0);
}
#else
static void draw_mach(void) {}                      /* (no song machine: no page 2; pages.c names it) */
#endif


#if MOD_SONG && SONG_LIVE
/* ---- the owner's picks (song machine Task 17; checkpoint 1, from Task 15's mock-ups: docs/superpowers/mockups/song/) ----
 * HOME page 1 the circle of fifths (B), page 2 the table and the scene strip (A); the players' pictures on their Players pages
 * (spec G5, pages.c draw_gen): the Groove a 6 x 16 grid (A), the Bass a piano roll (A), the Chords a keyboard (A). The
 * pictures and page 1's chord read the players only through seq_sg_view's copy (seq.h sg_view_t: the sequencer's words are
 * the interrupt's). The song machine live only: the other builds keep page 1 and page 2 as they were (above). The pictures
 * are noinline: inlined into draw_page they cost Deep Hauser's song image 384 B more. */
#include "seq/song.h"
static const char *const SG_QN[NSQ] = {"", "m", "m7", "maj7", "7", "m9", "sus2", "sus4", "5", "add9", "9", "m11", "dim"};
static const int16_t S12[12] = {0, 128, 222, 256, 222, 128, 0, -128, -222, -256, -222, -128};   /* sin(30 i deg), Q8 */
static char *sg_chord_name(int pc, int q, char *t) { return s_cat(s_cat(t, NOTE_NAME[pc % 12]), SG_QN[q % NSQ]); }
static int sg_minor(int q) { return q == SQ_MIN || q == SQ_M7 || q == SQ_M9 || q == SQ_M11 || q == SQ_DIM; }
static char *sg_roman(int deg, int q, char *t)       /* "bVI", "i7", "iio" */
{
    static const char *const UP[7] = {"I", "II", "III", "IV", "V", "VI", "VII"};
    char *e = SCH_FLAT(deg) ? s_cat(t, "b") : t, r[6];
    s_cat(r, UP[SCH_DEG(deg) % 7u]);
    if (sg_minor(q))
        for (char *c = r; *c; c++)
            *c = (char)(*c + 32);                    /* (the numeral in lower case: a minor chord) */
    e = s_cat(e, r);
    return s_cat(e, q == SQ_DIM ? "o" : q == SQ_M7 || q == SQ_7 ? "7" : q == SQ_MAJ7 ? "M7" : q == SQ_M9 || q == SQ_9 ? "9"
                    : q == SQ_M11 ? "11" : q == SQ_SUS2 || q == SQ_SUS4 ? "sus" : q == SQ_ADD9 ? "add9" : "");
}
/* a ring of radius r about (cx, cy), from turn a0 to a1 (0 the top, clockwise), segments of a 48th of a turn */
static void sg_arc(float cx, float cy, float r, float a0, float a1, uint16_t c, float w)
{
    int n = (int)((a1 - a0) * 48.0f + 0.5f);
    for (int k = 0; k < n; k++) {
        float p = a0 + (float)k / 48.0f, q = p + 1.0f / 48.0f;
        cv_linef(cx + r * fm_sin_turns(p), cy - r * fm_sin_turns(p + 0.25f), cx + r * fm_sin_turns(q),
                 cy - r * fm_sin_turns(q + 0.25f), c, w);
    }
}
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
static struct { uint32_t n, work, max, b0; int32_t step, tag; } mp_dbg = {0, 0, 0, 0, -1, 0};   /* (host.c's probes:
                                                     * machwork, machstep; machtag: the fugue's tagged voice + 1) */
#define MP_LIT(s) (mp_dbg.step = (int32_t)(s))
#define MP_TAG(v) (mp_dbg.tag = (int32_t)(v) + 1)
static void mp_begin(void) { mp_dbg.b0 = cv_nblend; mp_dbg.step = -1; mp_dbg.tag = 0; }   /* (a frame of page 1 or a
                                                     * picture: its work) */
static void mp_end(void)
{
    mp_dbg.n++;
    mp_dbg.work = cv_nblend - mp_dbg.b0;
    if (mp_dbg.work > mp_dbg.max)
        mp_dbg.max = mp_dbg.work;
}
#else
#define MP_LIT(s) ((void)0)
#define MP_TAG(v) ((void)0)
#define mp_begin() ((void)0)
#define mp_end() ((void)0)
#endif

/* ---- HOME page 1: the circle of fifths (C at the top, clockwise), the key in a disc, the scale's notes bright with a dot on
 * the ring and a band between neighbours both in it, the others faint; the conductor's chord as a figure joining its tones;
 * at the right the key and scale, the scene's style, the chord, the tempo with a dot that swells on each beat and fades */
static void draw_mode(void)
{
    const uint8_t *g = proj.trk[AUX_BRAIN].par;
    int key = g[TP_E2] % 12u, scl = g[TP_E3] % NBS, st = mach_style_sc(), chord;
    unsigned m = BRAIN_SCALE[scl];
    sg_view_t v;
    float cx = 62.0f, cy = (float)MAIN_H / 2.0f, R = (float)MAIN_H / 2.0f - 9.0f, rr = R - LY(14.0f, 12.0f), f;
    int32_t rx = LY(136, 128);
    uint32_t h = hash_u(hash_u(2166136261u, 0x3Du), (uint32_t)mode_now() | (uint32_t)key << 4 | (uint32_t)scl << 8 |
                                                     (uint32_t)proj.tempo_x10 << 16);
    char t[32];
#if FUG_MODE
    int fs, cy0 = 0;                                 /* (a fugue scene's; the chord's line moved down under its words) */
#else
    const int cy0 = 0;
#endif
    chord = seq_sg_view(&seq, SGV_CONDUCTOR, &v);
    if (!chord && (v.flags & SGV_TORN))
        return;                                      /* (the copy torn four times: the last frame stays) */
    chord = chord && v.step != SGV_NONE;
    f = chord ? 1.0f - (float)((v.step & 3u) * 24u + v.tick) / 96.0f : 0.0f;   /* (the beat's fade) */
    h = hash_u(h, st < 0 ? 0u : (uint32_t)st + 1u + ((uint32_t)pats.mach.sc[st].style << 8));
    h = hash_u(h, chord ? 1u + (uint32_t)v.chord_q + ((uint32_t)v.notes[0] << 8 | (uint32_t)v.notes[1] << 16 |
                                                      (uint32_t)v.notes[2] << 24) : 0u);
    h = hash_u(h, (uint32_t)v.notes[3] | (uint32_t)playing() << 8 | (uint32_t)(f * 8.0f) << 9);
#if FUG_MODE
    fs = fug_algo_sc();
    h = hash_u(h, fs < 0 ? 0u : 0x100u | pats.mach.sc[fs].rsv);
#endif
    if (!begin_main(h))
        return;
    mp_begin();
    sg_arc(cx, cy, rr, 0.0f, 1.0f, K_LINE, 1.0f);
    for (int i = 0; i < 12; i++) {                   /* the scale: a band between neighbours both in it */
        int p0 = (key + 7 * i) % 12, p1 = (key + 7 * i + 7) % 12;
        if ((m >> ((p0 - key + 12) % 12) & 1u) && (m >> ((p1 - key + 12) % 12) & 1u))
            sg_arc(cx, cy, rr, (float)(p0 * 7 % 12) / 12.0f, (float)(p0 * 7 % 12 + 1) / 12.0f, col_mix(K_BG, K_NOW, 110),
                   LY(5.0f, 3.0f));             /* (pitch class -> position: 7 is its own inverse mod 12) */
    }
    if (chord) {                                     /* the chord: its tones joined, in fifths order */
        int pos[4], n = 0;
        for (int i = 0; i < 12 && n < 4; i++)
            for (int k = 0; k < v.nn; k++)
                if (v.notes[k] % 12 == i * 7 % 12) {
                    pos[n++] = i;
                    break;
                }
        for (int k = 0; k < n; k++) {
            float a = rr - 3.0f, x = cx + a * (float)S12[pos[k]] / 256.0f, y = cy - a * (float)S12[(pos[k] + 3) % 12] / 256.0f;
            int j = pos[(k + 1) % n];
            if (n > 1)
                cv_linef(x, y, cx + a * (float)S12[j] / 256.0f, cy - a * (float)S12[(j + 3) % 12] / 256.0f, K_NOW, 1.6f);
            cv_dotf(x, y, 2.6f, K_NOW);
        }
    }
    for (int i = 0; i < 12; i++) {                   /* the notes round it */
        int pc = i * 7 % 12, in_s = m >> ((pc - key + 12) % 12) & 1u;
        float x = cx + R * (float)S12[i] / 256.0f, y = cy - R * (float)S12[(i + 3) % 12] / 256.0f;
        if (pc == key)
            cv_dotf(x, y, LY(9.0f, 8.0f), K_NOW);
        else if (in_s)
            cv_dotf(cx + rr * (float)S12[i] / 256.0f, cy - rr * (float)S12[(i + 3) % 12] / 256.0f, 2.0f, K_TEXT);
        text_c((int32_t)x, (int32_t)y - LY(7, 6), F_CAP, NOTE_NAME[pc], pc == key ? K_BG : in_s ? K_TEXT : K_FAINT);
    }
    s_cat(s_cat(s_cat(t, NOTE_NAME[key]), " "), BS_NAME[scl]);
    text_fit(rx, LY(4, 2), &FONT_B, t, 236 - rx, K_TEXT);
#if FUG_MODE
    if (fs >= 0) {                                   /* a fugue scene (Task 11a): its Strictness, ALGO's, and the band's
                                                      * word under it; the chord a line lower */
        if (!LARGE) {
            t[0] = 0;
            fug_strict_s(&pats.mach.sc[fs], t);
            cv_text(rx, 26, &FONT_S, t, K_NOW);
            cv_text(rx, 42, &FONT_XS, fug_band(mach_strict(&pats.mach.sc[fs])), K_TEXT);
        }
        cy0 = 8;
    } else
#endif
    if (!LARGE && st >= 0)
        cv_text(rx, 30, &FONT_S, STYLE_NAME[pats.mach.sc[st].style % NSTYLE], K_NOW);
    if (chord) {
        t[0] = 0;
        sg_chord_name(v.chord_root, v.chord_q, t);
        if (!LARGE)
            cv_text(rx, 50 + cy0, &FONT_XS, "chord", K_DIM);
        cv_text(LY(170, rx), LY(46 + cy0, 26), &FONT_B, t, K_TEXT);
    } else if (!LARGE)
        cv_text(rx, 50 + cy0, &FONT_XS, playing() ? "no chord" : "stopped", K_DIM);
    tempo_text(t);                                   /* the tempo, a dot that swells on the beat and fades through it */
    s_cat(t + s_len(t), " BPM");
    if (chord)
        cv_dota((float)rx + 8.0f, (float)LY(92, 62), 3.0f + 5.0f * f, K_NOW, (uint32_t)(90.0f + 165.0f * f));
    else
        cv_dotf((float)rx + 8.0f, (float)LY(92, 62), 3.0f, K_FAINT);
    cv_text(rx + 22, LY(84, 52), LY(&FONT_S, &FONT_XS), t, K_TEXT);
    mp_end();
    cv_blit(0, MAIN_Y);
}

/* ---- HOME page 2: the table, a row a track (its sound, player, speed, entropy), ALGO's row large in a panel; the scene strip
 * under it (large type: ALGO's row and the strip) ---- */
static void mach_meter(int32_t x, int32_t y, int32_t w, int32_t h, int v, uint16_t ink)   /* 0..100 */
{
    cv_round(x, y, w, h, h / 2, col_mix(K_BG, K_LINE, 200));
    if (v > 0)
        cv_round(x, y, w * v / 100 < h ? h : w * v / 100, h, h / 2, ink);
}
static void draw_mach(void)
{
    int sc = cur_scene(), on = mach_scene(&pats.mach, sc), sel = sel_trk() % MACH_NTRK,
        cue = playing() && seq.cue < MACH_NSC && seq.cue != sc ? seq.cue : 0xFF;
    uint32_t h = hash_u(hash_u(2166136261u, 0x3Eu), (uint32_t)sc | (uint32_t)on << 8 | (uint32_t)sel << 12 |
                                                     (uint32_t)cue << 16);
    int32_t y = 2;
    char t[32], b[24];
    for (int i = 0; i < MACH_NSC; i++)
        h = hash_u(h, (uint32_t)mach_scene(&pats.mach, i));
    for (int i = 0; on && i < MACH_NTRK; i++) {
        const mach_trk_t *m = &pats.mach.sc[sc].trk[i];
        h = hash_u(h, (uint32_t)m->pl | (uint32_t)mach_baked(sc, i) << 8 | (uint32_t)mach_spd(m) << 12 |
                          (uint32_t)m->eng << 16 | (uint32_t)m->entropy << 24);
        h = hash_u(h, m->snd);
        h = hash_u(h, m->baked);
    }
#if FUG_MODE
    h = hash_u(h, (uint32_t)(fug_algo_sc() >= 0));   /* (the rows S A T B: Task 11a) */
#endif
    if (!begin_main(h))
        return;
    if (!on) {
        mach_strip(LY(4, 2), LY(16, 18));
        num_s((uint32_t)sc + 1u, s_cat(t, "Scene "));
        text_c(120, LY(48, 40), &FONT_B, t, K_TEXT);
        text_c(120, LY(76, 64), F_CAP, "not a machine scene: a black key makes one", K_DIM);
        cv_blit(0, MAIN_Y);
        return;
    }
    for (int i = 0; i < MACH_NTRK; i++) {
        const mach_trk_t *m = &pats.mach.sc[sc].trk[i];
        const char *pl = mach_pl_name(i, m->pl);
        char bk[12];
        uint16_t ink = trk_ink(i);
        t[0] = 0;                                    /* (the row's speed text fresh: a baked row writes none) */
        if (mach_baked(sc, i)) {                     /* a baked track: "baked P<n>", its pattern, in place of the speed */
            num_s((uint32_t)m->baked, s_cat(bk, "baked P"));
            pl = bk;
        } else
            s_cat(t, mach_spd_fixed(m->pl) ? "-" : mach_spd_name(m));
        if (i == sel) {                              /* ALGO's row: large, in a panel */
            int32_t x;
            cv_round(4, y, 232, 34, 6, K_PANEL);
            cv_text(10, y + LY(7, 6), &FONT_B, mach_row_name(i), ink);
            x = cv_text(42, y + LY(1, 6), &FONT_B, pl, K_TEXT);
            cv_text(x + 8, y + LY(5, 9), &FONT_S, t, K_TEXT);   /* (then the sound: "drawn arp|1x" reads the pair) */
            if (!LARGE)
                text_fit(42, y + 18, &FONT_XS, mach_snd_name(i, m, b), 120, K_DIM);
            if (mach_has_entropy(m->pl)) {
                num_s(m->entropy, t);
                text_r(230, y + LY(1, 6), &FONT_B, t, K_TEXT);
                if (!LARGE)
                    mach_meter(186, y + 25, 44, 4, m->entropy, ink);
            }
            y += 34 + LY(2, 4);
        } else if (!LARGE) {
            cv_text(10, y + 1, &FONT_S, mach_row_name(i), ink);
            text_fit(38, y + 1, &FONT_S, mach_snd_name(i, m, b), 82, K_DIM);
            cv_text(124, y + 1, &FONT_S, pl, mach_baked(sc, i) ? K_DIM : K_TEXT);
            cv_text(170, y + 3, &FONT_XS, t, K_DIM);
            if (mach_has_entropy(m->pl))
                mach_meter(196, y + 7, 34, 4, m->entropy, ink);
            y += 17;
        }
    }
    mach_strip(MAIN_H - LY(30, 38), LY(14, 16));
    cv_blit(0, MAIN_Y);
}

/* ---- the Groove: the bar as a grid, six lanes by 16 steps: ghosts small and dim, hits plain, accents in the track's ink (a
 * fill bar's in the record colour), rolls as strokes, the swinging lanes' odd steps late by the family's swing; the beats
 * banded, the playhead's column lit and the hits on it glowing. Header: the style and family, the bar in the fill period
 * and A or B, a fill bar's FILL ---- */
__attribute__((noinline)) static void pic_groove(int32_t x0, int32_t y0, int32_t w, int32_t h, const sg_view_t *v)
{
    static const char *const LANE[6] = {"K", "S", "H", "O", "P1", "P2"};
    int fill = v->bar_kind == SB_FILL, ph = v->step;
    int32_t top = y0 + LY(17, 2), rh = (h - (top - y0) - 2) / 6, gx = x0 + 26, cw8 = (w - 30) / 2;   /* (a step: cw8 / 8 px) */
    uint16_t hi = fill ? K_REC : K_NOW;
    char t[40], *e;
    if (!LARGE) {
        num_s((uint32_t)v->fam + 1u, s_cat(s_cat(t, STYLE_NAME[v->sty % NSTYLE]), "  family "));
        cv_text(x0 + 6, y0 + 1, &FONT_XS, t, K_DIM);
        e = num_s((uint32_t)v->bar + 1u, s_cat(t, "bar "));
        e = num_s(v->bars, s_cat(e, " of "));
        if (fill) {
            cv_round(x0 + w - 44, y0 + 1, 40, 14, 4, K_REC);
            text_c(x0 + w - 24, y0 + 1, &FONT_XS, "FILL", K_BG);
            text_r(x0 + w - 50, y0 + 1, &FONT_XS, t, K_DIM);
        } else {
            s_cat(e, v->bar_kind == SB_B ? "  B" : "  A");
            text_r(x0 + w - 6, y0 + 1, &FONT_XS, t, K_DIM);
        }
    }
    for (int s = 0; s < 16; s += 4)                  /* the beats */
        cv_rect(gx + s * cw8 / 8, top, cw8 / 8, rh * 6, col_mix(K_BG, K_PANEL, 150));
    if (ph < 16) {                                   /* the playhead */
        cv_rect(gx + ph * cw8 / 8, top - 1, cw8 / 8, rh * 6 + 2, col_mix(K_BG, K_NOW, 70));
        MP_LIT(ph);
    }
    for (int l = 0; l < 6; l++) {
        int32_t cy = top + l * rh + rh / 2;
        cv_text(x0 + 4, cy - 7, F_CAP, LANE[l], K_DIM);
        for (int s = 0; s < 16; s++) {
            int c = v->cell[l][s] & 15, rl = v->cell[l][s] >> 4;
            int32_t mx = gx + (s * cw8 + cw8 / 2 + ((s & 1) && (v->swl >> l & 1u) ? cw8 * v->sw / 256 : 0) + 4) / 8, cw, ch;
            if (!c) {
                cv_rect(mx, cy, 1, 1, K_FAINT);
                continue;
            }
            cw = c == SCL_GHOST ? 5 : c == SCL_HIT ? 9 : 11;
            ch = c == SCL_GHOST ? 5 : rh - (c == SCL_HIT ? 6 : 4);
            if (ch < 3)
                ch = 3;
            cv_round(mx - cw / 2, cy - ch / 2, cw, ch, 2,
                     c == SCL_ACCENT ? hi : c == SCL_HIT ? col_mix(K_TEXT, hi, fill ? 90 : 0) : col_mix(K_BG, K_TEXT, 120));
            for (int k = 1; k < rl; k++)             /* a roll: its strokes */
                cv_rect(mx - cw / 2 + k * cw / rl, cy - ch / 2, 1, ch, K_BG);
            if (s == ph)
                cv_dota((float)mx, (float)cy, 7.0f, K_NOW, 90);
        }
    }
}

/* ---- the Bass: the bar as a piano roll: a note a bar of its length (a tie into the next drawn through), its shade the
 * velocity class; the chord's root rows a band behind (their names as they sound), its other tones faint lines; the
 * playhead. Header: the chord ("Cm7", lit on its first bar), its numeral, the bar in the progression ---- */
__attribute__((noinline)) static void pic_bass(int32_t x0, int32_t y0, int32_t w, int32_t h, const sg_view_t *v)
{
    int lo = 127, hi = 0, ph = v->step;
    int32_t top = y0 + LY(17, 2), H = h - (top - y0) - 2, gx = x0 + LY(26, 40), gw = x0 + w - 4 - gx, rh;
    char t[24];
    for (int s = 0; s < 16; s++)
        if (v->note[s]) {
            lo = v->note[s] < lo ? v->note[s] : lo;
            hi = v->note[s] > hi ? v->note[s] : hi;
        }
    if (lo > hi)
        lo = hi = 36;
    lo -= 2;
    hi += 2;
    while (hi - lo < 14)
        hi++, lo -= (hi - lo < 14);
    rh = H * 16 / (hi - lo + 1);                     /* (a row: rh / 16 px) */
    if (!LARGE) {
        int32_t x;
        t[0] = 0;
        sg_chord_name(v->chord_root, v->chord_q, t);
        x = cv_text(x0 + 6, y0, &FONT_S, t, v->flags & SGV_FIRST && ph < 16 ? K_NOW : K_TEXT);
        t[0] = 0;
        sg_roman(v->chord_deg, v->chord_q, t);
        cv_text(x + 6, y0 + 2, &FONT_XS, t, K_DIM);
        num_s(v->bars, s_cat(num_s((uint32_t)v->bar + 1u, s_cat(t, "bar ")), " of "));
        text_r(x0 + w - 6, y0 + 2, &FONT_XS, t, K_DIM);
    }
    for (int p = lo; p <= hi; p++) {                 /* the chord behind: the root's rows a band, its tones lines */
        int32_t y = top + (hi - p) * rh / 16;
        int tone = 0;
        for (int k = 1; k < 4; k++)
            tone |= (v->cw >> (8 * k) & 0xFFu) && (int)((v->cw >> (8 * k) & 0xFFu) % 12) == p % 12;
        if (p % 12 == v->chord_root) {
            cv_rect(gx, y, gw, (rh + 8) / 16, col_mix(K_BG, K_NOW, 55));
            t[0] = 0;
            note_name(p + v->shift, t);
            cv_text(x0 + 2, y + rh / 32 - 7, &FONT_XS, t, K_DIM);
        } else if (tone)
            cv_rect(gx, y + rh / 32, gw, 1, col_mix(K_BG, K_LINE, 200));
    }
    for (int s = 4; s < 16; s += 4)
        cv_rect(gx + s * gw / 16, top, 1, H, col_mix(K_BG, K_LINE, 120));
    if (ph < 16) {
        cv_rect(gx + ph * gw / 16, top, 2, H, col_mix(K_BG, K_NOW, 160));
        MP_LIT(ph);
    }
    for (int s = 0; s < 16; s++) {
        int m = v->meta[s], len = m & 31, vc = m >> 5 & 3;
        int32_t y;
        if (!v->note[s])
            continue;
        y = top + (hi - v->note[s]) * rh / 16;
        if (s + len > 16)
            len = 16 - s;
        cv_round(gx + s * gw / 16 + 1, y, len * gw / 16 - (m >> 7 & 1 ? 0 : 2), rh < 64 ? 4 : rh / 16, 2,
                 vc >= 2 ? K_NOW : vc == 1 ? K_TEXT : col_mix(K_BG, K_TEXT, 150));
        if (ph >= s && ph < s + len)
            cv_dota((float)gx + ((float)s + 0.5f) * (float)gw / 16.0f, (float)y + (float)rh / 32.0f, 7.0f, K_NOW, 100);
    }
}

/* ---- the Chords: the voicing on a short keyboard (two octaves from the C under its lowest note), its keys lit (thinned
 * between the stabs), the chord's name large, its numeral and inversion, the next chord; the notes as they sound ---- */
__attribute__((noinline)) static void pic_chords(int32_t x0, int32_t y0, int32_t w, int32_t h, const sg_view_t *v)
{
    static const char *const INV[4] = {"root position", "1st inversion", "2nd inversion", "3rd inversion"};
    int n = v->nn, base = n ? v->notes[0] / 12 * 12 : 48, snd = v->flags & SGV_SOUND, wi = 0;
    int32_t ky = y0 + LY(54, 30), kh = y0 + h - ky - 2, ww = 15, kx = x0 + (w - 15 * ww) / 2;
    char t[24], *e;
    if (n && v->notes[n - 1] >= base + 24)
        base += 12;
    t[0] = 0;
    if (v->chord_q != SGV_NONE)
        sg_chord_name(v->chord_root, v->chord_q, t);
    {
        int32_t x = cv_text(x0 + 8, y0 + LY(2, 0), &FONT_B, t, K_TEXT);
        if (!LARGE) {
            t[0] = 0;
            if (v->chord_deg != SGV_NONE)
                sg_roman(v->chord_deg, v->chord_q, t);
            if (v->flags & SGV_PASS)
                s_cat(t + s_len(t), " passing");
            cv_text(x + 8, y0 + 6, &FONT_S, t, v->flags & SGV_PASS ? K_NOW : K_DIM);
            cv_text(x0 + 8, y0 + 24, &FONT_XS, INV[v->inv & 3u], K_DIM);
            if (v->next_q != SGV_NONE) {
                t[0] = 0;
                sg_chord_name(v->next_root, v->next_q, t);
                text_r(x0 + w - 6, y0 + 2, &FONT_XS, "next", K_FAINT);
                text_r(x0 + w - 6, y0 + 16, &FONT_S, t, K_DIM);
            }
            e = t;                                   /* the notes, low to high */
            t[0] = 0;
            for (int i = 0; i < n; i++)
                e = note_name(v->notes[i] + v->shift, i ? s_cat(e, "  ") : e);
            cv_text(x0 + 8, y0 + 38, &FONT_XS, t, K_TEXT);
        }
    }
    if (v->step < 16)                                /* (the keys show this step's stab: lit, or thinned between) */
        MP_LIT(v->step);
    for (int k = 0; k < 25; k++) {                   /* the white keys, then the black over them */
        int lit = 0;
        for (int i = 0; i < n; i++)
            lit |= v->notes[i] == base + k;
        if (BLACK_KEY(base + k))
            continue;
        cv_round(kx + wi * ww, ky, ww - 1, kh, 2, lit ? (snd ? K_NOW : col_mix(K_BG, K_NOW, 150)) : col_mix(K_BG, K_TEXT, 60));
        if (lit && !LARGE)
            text_c(kx + wi * ww + 7, ky + kh - 15, &FONT_XS, NOTE_NAME[(base + k) % 12], K_BG);
        wi++;
    }
    wi = 0;
    for (int k = 0; k < 25; k++) {
        int lit = 0;
        if (!BLACK_KEY(base + k)) {
            wi++;
            continue;
        }
        for (int i = 0; i < n; i++)
            lit |= v->notes[i] == base + k;
        cv_round(kx + wi * ww - 5, ky, 9, kh * 3 / 5, 2, K_BG);
        cv_round(kx + wi * ww - 4, ky, 7, kh * 3 / 5 - 1, 2, lit ? (snd ? K_NOW : col_mix(K_BG, K_NOW, 170))
                                                                  : col_mix(K_BG, K_PANEL, 200));
    }
}
#if FUG_PIC
/* ---- the Fugue (fugue Task 14, the design's G5, Q9 = B): the bar sounding as one roll across the four voices, each in its
 * track's ink: the voice stating the theme or its answer (the view's roles) thick and bright and tagged THEME or ANSWER
 * in its ink under the roll, at its first note (a strip of its own: no note crosses the tag), the countersubject and the
 * free voices thinner; the octaves' C rows named; the playhead's column lit, the notes sounding on it glowing. Header:
 * the section (the exposition; a cycle's episode, entry or cadence), its bar ("bar 5 of 16"), the half-bar's chord.
 * Large type: no header and no tag (the page's header names the page), as the song machine's pictures. Built from
 * pic_bass's roll; the view is the sequencer's sgv_fugue (the bar table's slot sounding, through seq_sg_view) */
static const char *fug_sect(const sg_view_t *v)
{
    int L = v->bars >= 8 ? v->bars / 8 : 1, sl = v->bar / L;
    return v->bar_kind == FG_SE_EXPO ? "exposition" : sl >= 6 ? "cadence" : sl & 1 ? "entry" : "episode";
}
__attribute__((noinline)) static void pic_fugue(int32_t x0, int32_t y0, int32_t w, int32_t h, const sg_view_t *v)
{
    const uint8_t *nt = &v->cell[0][0], *ln = nt + 64;   /* (voice u's note at k: nt[16 u + k]; its length ln[16 u + k]) */
    int lo = 127, hi = 0, ph = v->step, tu = -1;
    int32_t top = y0 + LY(21, 2), H = h - (top - y0) - LY(15, 2), gx = x0 + LY(24, 34), gw = x0 + w - 4 - gx, rh, tx = 0;
    char t[24];
    for (int i = 0; i < 64; i++)
        if (nt[i]) {
            int p = nt[i] & 127;
            lo = p < lo ? p : lo;
            hi = p > hi ? p : hi;
        }
    if (lo > hi)
        lo = hi = 60;
    lo -= 2;
    hi += 2;
    while (hi - lo < 14)
        hi++, lo -= (hi - lo < 14);
    if (hi - lo > 42)                                /* (3.5 octaves: a wider bar's lowest notes on the bottom row) */
        lo = hi - 42;
    rh = H * 16 / (hi - lo + 1);                     /* (a row: rh / 16 px) */
    if (!LARGE) {
        int32_t x = cv_text(x0 + 6, y0, &FONT_S, fug_sect(v), K_TEXT);
        num_s(v->bars, s_cat(num_s((uint32_t)v->bar + 1u, s_cat(t, "bar ")), " of "));
        cv_text(x + 8, y0 + 2, &FONT_XS, t, K_DIM);
        if (v->chord_q != SGV_NONE) {
            t[0] = 0;
            sg_chord_name(v->chord_root, v->chord_q, t);
            text_r(x0 + w - 6, y0, &FONT_S, t, K_TEXT);
        }
    }
    for (int p = lo; p <= hi; p++)                   /* the octaves' C rows, named */
        if (p % 12 == 0) {
            int32_t y = top + (hi - p) * rh / 16 + rh / 32;
            cv_rect(gx, y, gw, 1, col_mix(K_BG, K_LINE, 160));
            t[0] = 0;
            note_name(p, t);
            cv_text(x0 + 2, y - 7, &FONT_XS, t, K_DIM);
        }
    for (int s = 4; s < 16; s += 4)
        cv_rect(gx + s * gw / 16, top, 1, H, col_mix(K_BG, K_LINE, 120));
    if (ph < 16) {
        cv_rect(gx + ph * gw / 16, top, (gw + 15) / 16, H, col_mix(K_BG, K_NOW, 60));
        MP_LIT(ph);
    }
    for (int u = 0; u < 4; u++) {
        int r = v->notes[u], st = r == FG_RO_THEME || r == FG_RO_ANSWER;
        int32_t th = st ? LY(6, 8) : LY(3, 4);
        uint16_t ink = trk_ink(u), c = st ? ink : col_mix(K_BG, ink, 150);
        for (int k = 0; k < 16; k++) {
            int x = nt[16 * u + k], len = ln[16 * u + k], p;
            int32_t y, nx;
            if (!x)
                continue;
            p = (x & 127) < lo ? lo : x & 127;
            len = len < 1 ? 1 : k + len > 16 ? 16 - k : len;
            y = top + (hi - p) * rh / 16 + rh / 32;
            nx = gx + k * gw / 16 + ((x & FG_TIE) && !k ? 0 : 1);
            cv_round(nx, y - th / 2, gx + (k + len) * gw / 16 - 1 - nx, th, th / 2, c);
            if (ph >= k && ph < k + len)
                cv_dota((float)gx + ((float)ph + 0.5f) * (float)gw / 16.0f, (float)y, st ? 7.0f : 5.0f, ink, 110);
            if (st && tu < 0)                        /* (the theme's or the answer's first note in the bar: its tag) */
                tu = u, tx = nx;
        }
    }
    if (tu >= 0 && !LARGE) {                         /* (the tag under the roll, inside the band) */
        const char *tg = v->notes[tu] == FG_RO_THEME ? "THEME" : "ANSWER";
        int32_t m = x0 + w - 4 - text_w(&FONT_XS, tg);
        cv_text(tx < m ? tx : m, top + H + 1, &FONT_XS, tg, trk_ink(tu));
        MP_TAG(tu);
    }
}
#endif
/* pages.c draw_gen: the picture of track trk's player (pl) in the main band, its view v (none: "press PLAY") */
__attribute__((noinline)) static void draw_sg_pic(int pl, int32_t h, int have, const sg_view_t *v)
{
    mp_begin();
    if (!have)
        text_c(120, h / 2 - 10, &FONT_S, pl == PL_GROOVE ? "press PLAY: the groove's bar" : pl == PL_BASS
                                         ? "press PLAY: the bass's bar" :
#if FUG_PIC
                                         pl == PL_FUGUE ? "press PLAY: the fugue" :
#endif
                                         "press PLAY: the chords", K_DIM);
#if FUG_PIC
    else if (pl == PL_FUGUE)
        pic_fugue(0, 0, 240, h, v);
#endif
    else if (pl == PL_GROOVE)
        pic_groove(0, 0, 240, h, v);
    else if (pl == PL_BASS)
        pic_bass(0, 0, 240, h, v);
    else
        pic_chords(0, 0, 240, h, v);
    mp_end();
}
#endif
