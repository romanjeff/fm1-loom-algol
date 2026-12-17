/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8's input: the panel's buttons, keys and encoders, what they do on each page, and the screen reader.
 * Part of the unity build, after pages.c; the host simulator includes it too. The gestures are the OP-XY
 * notebook's, with HOME as shift and a held step as "what is on it":
 *
 *   HOME   Arrange (again: Song); held: HOME + key = punch-in fx, + step + white key = a component (black
 *          key = its value), + REC undo, + PLAY redo, + SELECT tempo, + K1 fine tempo, + PRESETS scene,
 *          + white key on Arrange = the scene at the end of track 1's pattern, + black key on Mix = mute
 *   SEQ    Steps (page 2 Bar)      EDIT Engine (Play; a drum key's pages)   ENV Envelope (filter envelope)
 *   FX     Filter (Sends)          LFO  LFO (LFO 2)        ARP  Players (its page 2, hold)
 *   GLO    Mix, Master, Setup, Status
 *   PLAY   start (from the top: every track's step 1) / stop; REC + PLAY = live recording (stopped: waits for the
 *          first key; playing: keeps REC on)
 *   REC    held while playing: records while held; stopped: a tap arms step record
 *   SAVE   save (held + white key: a slot, or a user preset on the sound pages)
 *   SELECT the button's pages     ALGORITHM the track      PRESETS the page's item     K1-K4 the page's four */

static void speak(void);
static void step_rec_start(void);
static void sp_msg(const char *a, const char *b, uint32_t flags);
static uint8_t sp_said;
static uint32_t sp_in_t;

static void say_as(const char *a, const char *b, uint32_t flags)
{
    uint32_t i;
    sp_msg(a, b, flags);
    for (i = 0; i < sizeof ui.msg[0] - 1u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < sizeof ui.msg[1] - 1u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    upcase(ui.msg[0]);
    upcase(ui.msg[1]);
    ui.msg_until = plat_ms() + 1300u;
    ui.msg_no = 0;
    {
        static const char *const DONE[] = {"SAVED", "CLEARED", "COPIED", "PASTED", "ROTATED", "DUPLICATED", "RECORDED",
                                           "LOCKS CLEARED", "NEW PROJECT", "LOADED", "SCRAMBLED",
                                           "RESET", "INSERTED", "DELETED", "PRESET SAVED", "ALL NOTES OFF", "REMOVED", "BAKED"};
        const char *m = ui.msg[0];
        ui.msg_kind = AL_INFO;
        if (m[0] == 'U' && m[1] == 'N' && m[2] == 'D' && m[3] == 'O')
            ui.msg_kind = AL_UNDO;
        else if (m[0] == 'R' && m[1] == 'E' && m[2] == 'D' && m[3] == 'O')
            ui.msg_kind = AL_REDO;
        else
            for (uint32_t k = 0; k < sizeof DONE / sizeof DONE[0]; k++) {
                const char *p = DONE[k], *q = m;
                while (*p && *p == *q)
                    p++, q++;
                if (!*p) {
                    ui.msg_kind = AL_DONE;
                    break;
                }
            }
    }
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    if (!LARGE && 8 + text_w(&FONT_B, ui.msg[0]) + 8 + text_w(&FONT_B, ui.msg[1]) > 232) {   /* (large type: the
                                                     * header's own check, pages.c hdr_cut) */
        printf("  FAIL message too wide for the header: %s %s\n", ui.msg[0], ui.msg[1]);
        msg_too_wide++;
    }
#endif
}
static void say(const char *a, const char *b) { say_as(a, b, ANN_NOW); }
static void say_no(const char *a, const char *b)
{
    say_as(a, b, ANN_NOW | ANN_KEEP);
    ui.msg_no = 1;
    ui.msg_until = plat_ms() + 2000u;
}
void ui_say(const char *a, const char *b) { say(a, b); }
#if SIG_BUILT
/* track trk's pattern shown is one a scene bake has (pages.c bake_target: in Deep Hauser and BeatNick also track 5's in a
 * signature bake's scene, the copy's source): no edit; says BAKING, as track 1's target (fix 2, fix 1 re-review I-A) */
static int bake_src_no(int trk)
{
    if (!bake_target(trk, cur_pat(trk)))
        return 0;
    say_no("BAKING", "into this pattern");
    return 1;
}
#endif
const char *ui_page_name(void) { return page_name_of(ui.page, sel_trk()); }   /* (the header's: a kit's Key, Sends ...) */

#define SONG_REP_DEF 4                           /* a song's first slot: four bars */
#if FUG_MODE
/* the fugue study's I-1 ruling: a blank project's fugue entry (no question) and nothing edited since (mark_dirty clears
 * on; so does a SAVE by hand, save_project, never the autosave: up R1) is still fresh, so KNOB 1 on to the song
 * converts it in place (mach_mode_set): no NEW PROJECT, no project saved
 * for it, no second slot. What the entry wrote that the song's own fresh entry does not write again: track 1's generator
 * record (rec, as it was) and the scale (e3: the minor start). fg T14 fix (the owner's knob order, compose -> song ->
 * fugue): the mirror too, a blank project's song entry untouched since goes on to the fugue in place (the scale the
 * style's start set back; scene 1 no machine scene; the fugue's own first entry), and a project converted either way is
 * fresh again (the blank project's e3 and rec kept), so the knob walks back as well. The fugue's entry makes a kit on
 * tracks 1-4 a synth (fug_kits_synth), and the walk back to the song puts the kit back from new_trk (up R1: the song had
 * no drums). Back to compose is no edit either (up R1 fix): still fresh there, so KNOB 1 goes on as if it never left */
static struct { uint8_t on, e3, rec[GEN_B]; uint16_t t; } fug_fr;
/* fg V2 (owner 2026-12-05, Q6 revised for a fresh fugue project only): a fresh fugue entry plays at FUG_BPM_X10, when the
 * tempo is the new project's (120.0) and not set by hand since the project was made or loaded (tempo_hand: SELECT and
 * HOME's KNOB 4, set_tempo_x10; after_load clears it). fug_fr.t: the blank project's tempo, put back when a fresh fugue
 * walks on to the song in place */
#define FUG_BPM_X10 600
static uint8_t tempo_hand;
#endif
/* up R1 fix (review C: hand-made sounds saved in compose, no steps: one click of KNOB 1 wrote a machine's over them with no
 * question): proj_new: PN_NEW the project is one NEW PROJECT or a first start made, never saved by hand (save_project) nor
 * loaded; new_trk: tracks 1-4 as it was made, so a sound changed since shows. Only such a project, its sounds as made, is
 * blank to KNOB 1 (idea_blank). PN_CLEAN: nothing edited since it was made (mark_dirty), so nothing to lose but its random
 * sounds. PN_BOOT: looked at once since power-on (ui_init runs again after an update that did not happen) */
enum { PN_NEW = 1, PN_CLEAN = 2, PN_BOOT = 4 };
static uint8_t proj_new;
#if MOD_SONG
static trk_t new_trk[MACH_NTRK];
#endif
static void proj_new_look(void)                  /* the project just in force: its slot holds one, or it is a new one */
{
    proj_new = PN_BOOT;
    if (project_exists(proj_slot))
        return;
    proj_new = PN_BOOT | PN_NEW | PN_CLEAN;
#if MOD_SONG
    memcpy(new_trk, proj.trk, sizeof new_trk);
#endif
}
static int unsaved_work(void) { return ui.dirty && !(proj_new & PN_CLEAN); }   /* (what LOAD and NEW PROJECT ask about) */
static void mark_dirty(void)
{
#if FUG_MODE
    fug_fr.on = 0;
#endif
    proj_new &= (uint8_t)~PN_CLEAN;
    ui.dirty = 1;
    ui.act_t = plat_ms();
}
int ui_dirty(void) { return ui.dirty; }
int ui_asking(void) { return ui.ask; }

static uint8_t accel_off;
#ifdef PLAT_HOST
#define ACCEL_OFF (accel_off || plat_host_exact)  /* the simulator's "spin": exactly the steps given */
#else
#define ACCEL_OFF accel_off
#endif
static int32_t accel(int role, int32_t s)
{
    uint32_t now = plat_ms(), dt = now - ui.enc_t[role], a = (uint32_t)(s < 0 ? -s : s), m;
    ui.enc_t[role] = now;
    if (!a || ACCEL_OFF)
        return s;
    if (a > 1)
        dt /= a;
    m = dt < 15u ? 6u : dt < 30u ? 4u : dt < 60u ? 2u : 1u;
    return s * (int32_t)m;
}
static void touch(int k)
{
    ui.touched = (int8_t)k;
    ui.touch_until = plat_ms() + 900u;
}
static int ordinal(const uint8_t *t, int n, int k)
{
    for (int i = 0; i < n; i++)
        if (t[i] == k)
            return i;
    return -1;
}
static int key_note(int k) { return KEY_BASE + k + ui.oct * 12; }
/* a drum track's keys: the 11 keys on the black keys, spread over the white keys too (a key is note 1..11,
 * as the steps hold it) */
static int key_sound(int k)
{
    int b = ordinal(BLACK_K, 11, k);
    if (b >= 0)
        return b + 1;
    return ordinal(WHITE_K, 16, k) % DL_NSOUND + 1;
}

/* ---------------------------------------------------- the engine glue --- */
static void apply_brain(void)
{
    const uint8_t *p = proj.trk[AUX_BRAIN].par;
    uint16_t route = 0;
    seq.brain_src = p[TP_E1] % 9u;
    seq.brain_key = p[TP_E2] % 12u;
    seq.brain_scale = p[TP_E3] % NBS;
    seq.brain_link = p[TP_E4] % 9u;
    for (int t = 0; t < NTRK; t++)
        if (proj.trk[t].par[TP_BRAIN] % NBM && t + 1 != seq.brain_src)
            route |= (uint16_t)(1u << t);
    seq.brain_route = route;
    pats.scene[cur_scene()].brain_key = seq.brain_key;
    pats.scene[cur_scene()].brain_scale = seq.brain_scale;
}
static void apply_fx(int trk)
{
    const uint8_t *p = proj.trk[trk].par;    /* the engine's layout: TP_ENGINE the effect, E1..E4 its knobs,
                                              * FENV the high-pass, CUT the low-pass, X1 the delay's PING WIDTH
                                              * (SEND2: the feed, by engine_set) */
    engine_fx(trk - AUX_FX1, p[TP_ENGINE] % NFXPICK, p + TP_E1, p[TP_FENV], p[TP_CUT], p[TP_FX_WIDTH]);
}
static void apply_aux(int trk)
{
    if (trk == AUX_BRAIN)
        apply_brain();
    else if (is_fx(trk))
        apply_fx(trk);
}
static void undo_keep(void);
static void undo_sound(int trk);
static void undo_sounds(int first, int n);
static void undo_master(void);
static void undo_arr(void);
static void cc_in_drain(void);                    /* midicc.c: MIDI in's CCs, Program Changes, scene notes */
static void cc_out_param(int trk, int p);         /* midicc.c: a parameter changed (sent when by hand, CC OUT on) */
static void cc_out_master(int m);
static void cc_out_scene(int n);                  /* midicc.c: the scene playing changed */
static uint8_t cc_hand;                           /* (midicc.c's: knob() and list_change() running) */
static void sound_reset(uint8_t *par, int engine)   /* the engine's defaults; MIDI OUT stays (routing, not sound) */
{
    int out = par[TP_CHAN];
    sound_default(par, engine);
    par[TP_CHAN] = (uint8_t)out;
}
/* random's knobs and the arp's share TP_P1..TP_AP4 (8 bytes). The "pristine" rule (Task 7 fix round 1): entering
 * random writes upstream's knobs (RAND_SD, and TP_RUP 0) only while the 8 bytes still hold the arp's defaults; leaving
 * random puts the arp's defaults back only while they still hold RAND_SD. Edited bytes are never overwritten, so a K1
 * walk through random (between hold and euclid) leaves any track as it found it */
static const uint8_t RAND_SD[8] = {64, 32, 32, 0, 0, 16, 0, 0};   /* note, pitch, rhythm, oct down, time, length, vel, gate */
static void arp_defaults(int trk, uint8_t d[8])
{
    for (int i = 0; i < 8; i++)
        d[i] = (uint8_t)tp_info(TP_P1 + i, proj.trk[trk].par[TP_ENGINE])->def;
}
/* (sm B3 fix 3, the controller's ruling 2026-11-17) the bytes are shared: the arp's speed, the strum's roll, random's
 * note %. There is no strum/arp default swap (a new strum takes the shared default, 6, as upstream). Random's pristine
 * rule depends on the player left: from the strum P1 must be its old default roll 4 (an old project's default strum
 * still takes random's knobs), from anything else the arp's 6 (ARP_1_16, format 23's 1/16); leaving random with its own
 * knobs gives the arp's defaults back. A machine scene's player change (tracks 1-4 in a machine scene) is the scene's,
 * never the track's: its bytes are left alone */
#define ROLL_DEF 4
static void player_knobs_follow(int trk, int was)
{
    uint8_t *par = proj.trk[trk].par, arp[8], to[8];
    int now = pl_type(trk);
#if MOD_SONG
    if (trk < MACH_NTRK && mach_scene(&pats.mach, cur_scene()))
        return;                                  /* (the scene's player: the track's stored bytes are not its) */
#endif
    if ((was == PL_RAND) == (now == PL_RAND))
        return;
    arp_defaults(trk, arp);
    if (now == PL_RAND ? memcmp(par + TP_P1 + 1, arp + 1, 7) != 0 || par[TP_P1] != (was == PL_STRUM ? ROLL_DEF : ARP_1_16)
                       : memcmp(par + TP_P1, RAND_SD, 8) != 0)
        return;                                  /* (edited: kept) */
    memcpy(to, now == PL_RAND ? RAND_SD : arp, 8);
    for (int i = 0; i < 8; i++)
        if (par[TP_P1 + i] != to[i]) {
            par[TP_P1 + i] = to[i];
            engine_set(trk, TP_P1 + i, to[i]);
        }
    if (now == PL_RAND) {
        par[TP_RUP] = 0;                         /* (oct up) */
        engine_set(trk, TP_RUP, 0);
    }
}
/* a sample knob's value v, come from `from`: a row no picker offers (sample.h smp_hidden: the gone rows 4..15, the
 * former user slots 16..47, a core not live) passed over the way it moved, onto the next offered row (sample.h
 * smp_near: the drums 0..3, the live packs' cores), so no picker lands on a silent sample (the kit's sample model, a
 * lock) */
static int smp_pass(const tp_info_t *in, int v, int from)
{
    return in->kind == PK_SAMPLE ? smp_near(v, from) : v;
}
/* a knob turned e from value v: a kit key's model steps over the numbers it has no row for (drumline.h dm_step: the
 * holes, a pack not offered); any other value by e */
static int knob_to(const tp_info_t *in, int v, int e) { return in->kind == PK_DMODEL ? dm_step(v, e) : v + e; }
/* THE choke point of a track parameter's write (set_tp calls it; K1, a bake and its undo too). und 0: no undo stage of
 * its own (a bake's player byte rides on the bake's stage) */
#if MOD_SONG
static void bake_unbake(int trk, int sc, int v);
static void snd_hold(int t);
static void undo_mach(int sc, int t, int n, uint32_t ms);
static void scenes_key(void);
static int style_sounds_reseed(int sc);
#if MOD_SONG
static struct { uint8_t on, pin, style, fam; uint16_t seed, bpm; } sty_key[MACH_NSC];   /* (style_sounds_follow's triple,
                                                  * and the family it gave: S16) */
#endif
#endif
#define UNDO_RUN_MS 1000u                        /* (a run of one knob's turns: one undo stage) */
/* a player's family (sm B5 fix 1, M1, the controller's ruling): what a lock on TP_P1..TP_AP4 or TP_RUP means on the track,
 * the arp's (speed ...), the strum's (roll ...), random's (note % ...) or nothing (off, hold, the generators) */
static int pl_family(int pl) { return pl == PL_ARP ? 1 : pl == PL_STRUM ? 2 : pl == PL_RAND ? 3 : 0; }
static int plk_param(int p) { return (p >= TP_P1 && p <= TP_AP4) || p == TP_RUP; }
/* the track's player changed family: its player-knob lanes (motion, locks: every pattern) go with the meaning they had (an
 * arp's SPEED locks read as random's NOTE % would silence it). Their slots and generations ride in the change's own undo
 * stage (U_SOUND of this track: pages.c undo.u.pl), so undo brings them back and redo takes them again (plk_lanes_swap). A
 * change made while recording takes no stage of its own (undo_sounds): the stage pending is then the take's (U_PAT of this
 * track), whose saved lanes lose these too (sm B5 fix 2, N5), so undoing the take cannot bring them back under the new
 * player; the change itself is not undone with the take */
static void plk_lanes_drop(int trk)
{
    int st = undo.valid && !undo.redo && undo.kind == U_SOUND && undo.trk == trk && undo.n == 1;
    if (!st && undo.valid && undo.kind == U_PAT && undo.trk == trk && undo.nl != 0xFFu) {
        int n = 0;
        for (int i = 0; i < undo.nl && i < UNDO_LANES; i++)
            if (!plk_param(undo.u.p.lane[i].param))
                undo.u.p.lane[n++] = undo.u.p.lane[i];
        undo.nl = (uint8_t)n;
    }
    for (int k = 0; k < NLANE; k++) {
        lane_t *l = &pats.lane[k];
        if (l->used && l->trk == trk && plk_param(l->param)) {
            lane_clear(pats.lane, k);
            if (st) {
                undo.u.pl.m[k >> 3] |= (uint8_t)(1u << (k & 7));
                undo.u.pl.g[k] = l->gen;
            }
        }
    }
}
static void plk_lanes_swap(int trk)              /* the undo (or redo) of plk_lanes_drop: each lane back, or gone again */
{
    for (int k = 0; k < NLANE; k++) {
        lane_t *l = &pats.lane[k];
        if (!(undo.u.pl.m[k >> 3] >> (k & 7) & 1u) || l->gen != undo.u.pl.g[k] || l->trk != trk || !plk_param(l->param))
            continue;                            /* (not one of them, or its slot taken since: lane_alloc moves gen) */
        if (l->used)
            lane_clear(pats.lane, k);
        else {
            __asm__ volatile("" ::: "memory");   /* (its values first, as lane_alloc) */
            l->used = 1;
            lane_epoch++;
        }
    }
}
static void set_tp_u(int trk, int p, int v, int und)
{
    uint8_t *par = proj.trk[trk].par;
    int was;                                     /* the player in force before the write */
    if (p < 0 || p >= NTP)
        return;
#if MOD_SONG
    if (p < NTP_SOUND || p == TP_O2FINE)
        snd_hold(trk);                           /* (a scene's sound staged for this track: ended before the write) */
#endif
    if (!is_aux(trk)) {
        const tp_info_t *in = tp_info_par(p, par_shown(trk));   /* (a machine scene's player's knobs: its ranges) */
        v = smp_pass(in, clampi(v, in->lo, in->hi), par[p]);
        if (in->kind == PK_DMODEL && dm_row(v) < 0)   /* (a number this build has no model row for, from a CC or a
                                                       * script: the next model the way it moved) */
            v = dm_step(v, v > par[p] ? 1 : -1);
        if (p == TP_ENGINE && eg_absent(v))      /* an absent engine (synth.h eg_absent; a MIDI CC, a script): knit */
            v = EG_KNIT;
        v = tp_skip(p, par[p], v);              /* the cut ring (synth.h tp_skip): past it the way it moved */
    } else {
        v = clampi(v, 0, 127);
        if (p == TP_ENGINE && (trk == AUX_FX1 || trk == AUX_FX2))
            v = fx_pick_load(v);                 /* (3, the phaser, cut: the chorus) */
    }
#if MOD_SONG
    if (p == TP_PLAYER && !is_aux(trk)) {
        if (v > PL_STARS && !plp_selectable(pl_kind(trk), v))
            return;                              /* (a player this track does not offer, from a CC or a script: G6) */
        if (trk < MACH_NTRK && mach_scene(&pats.mach, cur_scene())) {   /* a machine scene: its player, not the track's */
            mach_trk_t *m = &pats.mach.sc[cur_scene()].trk[trk];
            int bk = mach_baked(cur_scene(), trk);   /* (an un-bake waiting for its bar: live) */
            if (m->pl == v && !(bk && und))
                return;
            was = pl_type(trk);
            if (bk && und)                       /* the knob on a baked scene track: live again with this player (bake_unbake:
                                                  * one undo stage; an undo's or a bake's write, und 0, stages none) */
                bake_unbake(trk, cur_scene(), v);
            else {
                if (und && !ub_waits(cur_scene(), trk))   /* (an un-bake waiting: its stage holds the player from before) */
                    undo_mach(cur_scene(), trk, 1, UNDO_RUN_MS);   /* (the scene's track: its own stage, KNOB 2's run) */
                m->pl = (uint8_t)v;              /* (one byte: the sequencer reads it at use, seq.c gen_eff) */
            }
            player_knobs_follow(trk, was);
            if (trk == sel_trk() && PAGE_BTN[page_group(ui.page)].btn == B_ARP && grp_index(ui.page) < 0)
                ui.page = (uint8_t)grp_page(page_group(ui.page), 0);
            mark_dirty();
            return;
        }
    }
#endif
    if (par[p] == v)
        return;
    if (und)
        undo_sound(trk);
    was = pl_type(trk);
    if (p == TP_LTYPE && !is_aux(trk)) {         /* another LFO type: a knob that means the same there keeps its
                                                  * value (wave and drift share speed, amount, dest, param); one
                                                  * that means another thing starts from its default */
        static const uint8_t LQ[5] = {TP_LSPEED, TP_LAMT, TP_LDEST, TP_LX, TP_LX2};
        const char *was[5];
        for (int i = 0; i < 5; i++)
            was[i] = tp_info_par(LQ[i], par)->name;
        par[p] = (uint8_t)v;
        engine_set(trk, p, v);
        for (int i = 0; i < 5; i++) {
            const tp_info_t *in = tp_info_par(LQ[i], par);
            if (!s_eq(was[i], in->name) || par[LQ[i]] < in->lo || par[LQ[i]] > in->hi)
                par[LQ[i]] = in->def;
            engine_set(trk, LQ[i], par[LQ[i]]);
        }
        mark_dirty();
        return;
    }
    par[p] = (uint8_t)v;
    if (is_drum(trk) && tp_is_dkey(p) && (p - TP_DRUM0) % DP_N == DP_MODEL) {   /* another model on a key: its
                                                                                * own knobs from its defaults */
        int key = (p - TP_DRUM0) / DP_N, r = dm_row(v);   /* (its table row: set_tp_u writes no number without one) */
        engine_set(trk, p, v);
        for (int k = 0; k < 4 && r >= 0; k++) {
            par[TP_DRUM(key, DP_K1 + k)] = DM_DEFAULT[r][k];
            engine_set(trk, TP_DRUM(key, DP_K1 + k), par[TP_DRUM(key, DP_K1 + k)]);
            par[TP_DRUMX(key, k)] = DM_DEFAULT2[r][k];   /* (knobs 5..8: a model's with eight; else 0) */
            engine_set(trk, TP_DRUMX(key, k), par[TP_DRUMX(key, k)]);
        }
        if (v >= DM_909CH && v <= DM_909CRASH && !d909_res_ok())
            say_no("NO SAMPLES", "reinstall LOOM-8");   /* (the 909 cymbals: the installer writes them beside it) */
        mark_dirty();
        return;
    }
    if (p == TP_ENGINE && !is_aux(trk)) {
        sound_reset(par, v);
        memset(proj.trk[trk].name, 0, NAME_LEN);
        engine_set_all(trk);
        {                                        /* a kit has a page more under ENV: off it, back to the first */
            int g = page_group(ui.page);
            if (grp_index(ui.page) < 0)
                ui.page = (uint8_t)grp_page(g, 0);
        }
    } else
        engine_set(trk, p, v);
    if (!is_aux(trk))
        player_knobs_follow(trk, was);           /* (random's knobs on entering it, the arp's on leaving: pristine only) */
    if (p == TP_PLAYER && und && !is_aux(trk) && pl_family(was) != pl_family(pl_type(trk)))
        plk_lanes_drop(trk);                     /* (sm B5 fix 1, M1: the player knobs' lanes meant the old player's) */
    /* (random in force no more, by this write or any other: players_follow_par's next pass sees the player in force
     * change and calls seq_rand_leave, the ONE free path, stopped or playing; tests/scenarios/rand_gen_switch.xy) */
    if (p == TP_PLAYER && trk == sel_trk() && PAGE_BTN[page_group(ui.page)].btn == B_ARP && grp_index(ui.page) < 0)
        ui.page = (uint8_t)grp_page(page_group(ui.page), 0);   /* a player with fewer pages: its first */
    if (is_aux(trk))
        apply_aux(trk);
    if (p == TP_BRAIN)
        apply_brain();
    cc_out_param(trk, p);
    mark_dirty();
}
static void set_tp(int trk, int p, int v) { set_tp_u(trk, p, v, 1); }
static void tempo_put(int x10)
{
    x10 = clampi(x10, 400, 2200);
    proj.tempo_x10 = (uint16_t)x10;
    engine_tempo(x10);
    mark_dirty();
}
static void set_tempo_x10(int x10)               /* (the tempo set by hand) */
{
#if FUG_MODE
    tempo_hand = 1;
#endif
    tempo_put(x10);
}
static void set_groove_type(int g)
{
    proj.groove = (uint8_t)clampi(g, 0, NGROOVE - 1);
    engine_groove(proj.groove);
    mark_dirty();
}
/* Arrange: the key of a kit track's black key held (its white keys 1-11 then mute its sounds), -1 none */
static int kit_mute_hold(void)
{
    for (int i = 0; i < NKEYS; i++)
        if (ui.kmode[i] == KM_MUTE && (ui.keys >> i & 1u) && is_drum(ui.knote[i] & 0x7F))
            return i;
    return -1;
}
static void kit_sound_mute(int trk, int snd)     /* kit track trk's sound muted or back in the scene playing */
{
    int k = kit_slot(trk);
    uint16_t m;
    if (k < 0) {
        say_no("NO SOUND MUTES", "the first four kits only");
        return;
    }
    m = (uint16_t)(seq.kmute[k] ^ (1u << snd));
    seq.kmute[k] = m;
    pats.scene[cur_scene()].kmute[k] = m;
    mark_dirty();
    say(m >> snd & 1u ? "MUTED" : "UNMUTED", DL_SOUND_NAME[snd]);
}
static void solo_end(void);
static void set_mute(int trk, int on)
{
    uint16_t m;
    if (ui.solo_lat) {                           /* a mute changed: a double tap's solo ends first */
        ui.solo_lat = 0;
        solo_end();
    }
    m = seq.mute;
    if (on)
        m |= (uint16_t)(1u << trk);
    else
        m &= (uint16_t)~(1u << trk);
    seq.mute = m;
    pats.scene[cur_scene()].mute = m;
    mark_dirty();
}
/* a preset is the sound (its sends too); the track's level and pan stay its own */
static void load_preset(int trk, const preset_t *pr)
{
    uint8_t *par = proj.trk[trk].par;
    int was_kit = par[TP_ENGINE] == EG_DRUMLINE;
    int was = pl_type(trk);                      /* the player in force before the write */
    undo_sound(trk);
    memcpy(par, pr->par, NTP_SOUND);
    if (was_kit != (par[TP_ENGINE] == EG_DRUMLINE)) {   /* the engine kind changed under the player (the SEL list's PRESET row can pick any engine's) */
        par[TP_PLAYER] = PL_OFF;
        player_knobs_follow(trk, was);           /* (random ended by this direct write: its knobs go back to the arp's, or the
                                                  * next synth preset and K1 to the arp find RAND_SD; rand_kitsynth_preset.xy) */
    }
    /* (a preset that ends random, a kit's, frees its pools by players_follow_par's pass; a synth preset keeps the player
     * and so its pools: rand_gen_switch.xy) */
    par[TP_O2FINE] = 64;                         /* (the factory presets: no fine tune) */
    {                                            /* (the name's string ends at its 0: nothing read past it; upstream 12d8b97) */
        int i = 0;
        for (; i < NAME_LEN && pr->name[i]; i++)
            proj.trk[trk].name[i] = pr->name[i];
        for (; i < NAME_LEN; i++)
            proj.trk[trk].name[i] = 0;
    }
    engine_set_all(trk);
    mark_dirty();
}
static int presets_all(void) { return NPRESETS + NUSER_PRESETS; }
static const char *preset_name(int i, char *t)
{
    if (i < NPRESETS)
        return PRESETS[i].name;
    {
        int u = i - NPRESETS;
        char *e = num_s((uint32_t)u + 1u, s_cat(t, "U"));
        if (user_presets[u].name[0]) {
            e = s_cat(e, " ");
            for (int k = 0; k < NAME_LEN && user_presets[u].name[k]; k++)
                *e++ = user_presets[u].name[k];
            *e = 0;
        }
        return t;
    }
}
static int preset_engine(int i)                  /* a preset's engine (a user slot never saved: -1; one that holds a gone engine,
                                                  * synth.h eg_absent: knit's, as preset_apply loads it) */
{
    if (i < NPRESETS)
        return PRESETS[i].par[TP_ENGINE];
    i -= NPRESETS;
    return !user_presets[i].name[0] ? -1 : eg_absent(user_presets[i].engine) ? EG_KNIT : user_presets[i].engine;
}
static int name_is(const char *a, const char *b) /* two preset names (NAME_LEN, maybe unterminated) */
{
    for (int i = 0; i < NAME_LEN; i++) {
        if (a[i] != b[i])
            return 0;
        if (!a[i])
            return 1;
    }
    return 1;
}
static int preset_apply(int trk, int i);
/* PRESETS: the next sound of the track's own engine (its factory presets, then the user presets saved from it);
 * the message says what it is for and where: "PAD 3/16 MUSLIN PAD" (a user preset: "PRESET 17/18") */
static void preset_step(int trk, int d)
{
    int eng = proj.trk[trk].par[TP_ENGINE], n = 0, at = -1, i, to, all;
    char a[16], b[24];
    for (i = 0; i < presets_all(); i++)
        if (preset_engine(i) == eng) {
            if (at < 0 && ((i < NPRESETS && name_is(PRESETS[i].name, proj.trk[trk].name)) || i == ui.preset_i))
                at = n;
            n++;
        }
    if (!n) {
        say_no("NO PRESETS", "for this engine");
        return;
    }
    all = n;
    to = at < 0 ? (d > 0 ? 0 : n - 1) : ((at + d) % n + n) % n;
    for (i = 0, n = 0; i < presets_all(); i++)
        if (preset_engine(i) == eng && n++ == to)
            break;
    preset_apply(trk, i);
    ui.preset_i = (uint16_t)i;
    ui.pick_preset = (uint16_t)(i < NPRESETS ? i : 0);
    num_s((uint32_t)all, s_cat(num_s((uint32_t)to + 1u, s_cat(s_cat(a, i < NPRESETS ? RL_NAME[PRESETS[i].role % NRL] : "PRESET"), " ")), "/"));
    say(a, preset_name(i, b));
}
static int preset_apply(int trk, int i)
{
    if (i < NPRESETS) {
        load_preset(trk, &PRESETS[i]);
        return 1;
    }
    {
        int u = i - NPRESETS;
        if (!user_presets[u].name[0] && !user_presets[u].par[TP_E1])
            return 0;
        int was_kit = proj.trk[trk].par[TP_ENGINE] == EG_DRUMLINE;
        int was = pl_type(trk);                  /* the player in force before the write */
        undo_sound(trk);
        memcpy(proj.trk[trk].par, user_presets[u].par, NTP_SOUND);
        proj.trk[trk].par[TP_ENGINE] = user_presets[u].engine;
        if (eg_absent(user_presets[u].engine))   /* a sample, slice (or, absent, jacquard) sound loads as knit, its knobs at
                                                  * knit's defaults */
            sound_to_knit(proj.trk[trk].par);
        if (was_kit != (proj.trk[trk].par[TP_ENGINE] == EG_DRUMLINE)) {
            proj.trk[trk].par[TP_PLAYER] = PL_OFF;
            player_knobs_follow(trk, was);       /* (as load_preset) */
        }
        proj.trk[trk].par[TP_O2FINE] = user_presets[u].o2fine;
        memcpy(proj.trk[trk].name, user_presets[u].name, NAME_LEN);
        engine_set_all(trk);
        mark_dirty();
        return 1;
    }
}

#if MOD_SONG
/* ---- a machine scene's sound (song machine Task 5; spec S12) ----
 * A machine scene names, per track 1-4, an engine and a preset of it (mach_trk_t eng, snd: seq/mach.h), loaded when the
 * scene starts, at its bar line: the main loop stages it for the scene known to start next (a cue; the song's next slot
 * during its slot's last bar) on each track whose reference differs from the one loaded there (ui_snd_loaded), and the
 * sequencer's pass that starts the scene lands it before the line's first sixteenth fires (engine.h eng_stage_sound).
 * A scene come into force with its sound not loaded (stopped, a scene now, a stage made too late, a project loaded),
 * or the scene in force given another sound: staged for it on the change, landing at the next block (late, counted
 * while playing); an edit after that stays. ui_snd_loaded is 0 once the track's sound bytes differ from those loaded
 * (their hash: every edit path, a knob, an undo, a paste), so an edited sound is never equal; an equal one loads nothing.
 * While a stage is pending this file leaves that track's sound bytes to the interrupt: a write first ends it (snd_hold) */
uint16_t ui_snd_loaded[MACH_NTRK];
static uint32_t snd_sig[MACH_NTRK];                  /* the sound bytes' hash as loaded */
static uint16_t snd_stg[MACH_NTRK];                  /* the reference staged, 0 none; its scene; its knit osc 2 fine */
static uint8_t snd_stg_sc[MACH_NTRK], snd_stg_bar[MACH_NTRK];   /* (... and whether it waits for the bar line) */
static uint8_t snd_owed[MACH_NTRK];                  /* the scene in force's changed sound, its bar stage given way to the
                                                      * scene coming at that line: staged again if that scene does not come */
static uint16_t snd_bad[MACH_NTRK];                  /* a reference refused for scene snd_bad_sc (counted once) */
static uint8_t snd_bad_sc[MACH_NTRK];
static uint16_t snd_refused;                         /* stages refused: another kind of track (the host's sndrefused) */
static uint16_t snd_kitfail;                         /* a user kit a scene names that would not read (the host's sndkitfail) */
static void kit_factory(int k, uint8_t *img);
static uint16_t snd_loads;                           /* the sounds loaded so far (the host's expect sndloads) */
static uint8_t snd_seen = 0xFF;                      /* the scene in force at the last poll (0xFF: none yet, a load) */
/* a song started from a stop (play_press: the Song page's PLAY, SEL's PLAY SONG) at a slot whose scene is not the one in
 * force: that scene, the one known to start next (snd_next) until the sequencer's pass that starts the transport makes it
 * the scene in force (its scene call lands the stages made for it, before its first sixteenth: engine.h eng_stage_sound),
 * 0xFF none. Bounded: SND_PRE_MS without that pass (the interrupt not running) and it is let go (the scene's sounds then
 * staged as it comes into force, a block late, as before Task 18b) */
#define SND_PRE_MS 50u
static uint8_t snd_pre = 0xFF;
static uint32_t snd_pre_t;
static uint16_t snd_seen_ref[MACH_NTRK];             /* ... and its reference per track then (another: its choice changed) */
static uint32_t snd_hash(int t)                      /* track t's sound bytes (a kit's: its keys too) */
{
    const uint8_t *p = proj.trk[t].par;
    uint32_t h = 2166136261u;
    for (int i = 0; i < NTP_SOUND; i++)
        h = (h ^ p[i]) * 16777619u;
    for (int i = TP_DRUM0; is_drum(t) && i < TP_DRUM0 + KIT_KEYS; i++)
        h = (h ^ p[i]) * 16777619u;
    return (h ^ p[TP_O2FINE]) * 16777619u;
}
/* a kit's reference (track 1's, engine EG_DRUMLINE): a factory kit by its name (snd_ref_factory), SND_USER + a user kit
 * slot that holds one; its kit index (pages.c: the factory kits, then NFKITS + the slot), -1 none */
static int ui_kit_find(uint16_t ref)
{
    if (ref >= SND_USER)
        return ref - SND_USER < NUSER_KITS && user_kit_name[ref - SND_USER][0] ? NFKITS + ref - SND_USER : -1;
    for (int k = 0; ref && k < NFKITS; k++)
        if (snd_ref_factory(kit_name(k)) == ref)
            return k;
    return -1;
}
/* preset ref of engine eng (seq/mach.h SND_USER): its index (factory, then NPRESETS + a user slot), -1 none; a kit
 * (eng EG_DRUMLINE): its kit index (ui_kit_find). An engine absent from the build (synth.h eg_absent) is knit's, as a
 * project's load maps it */
int ui_snd_find(int eng, uint16_t ref)
{
    if (eg_absent(eng))
        eng = EG_KNIT;
    if (eng == EG_DRUMLINE)
        return ui_kit_find(ref);
    if (ref >= SND_USER)
        return ref - SND_USER < NUSER_PRESETS && preset_engine(NPRESETS + ref - SND_USER) == eng ? NPRESETS + ref - SND_USER
                                                                                                 : -1;
    return preset_of_ref(eng, ref);
}
static void snd_landed(int t)                        /* track t's stage landed: its sound is the reference's */
{
    ui_snd_loaded[t] = snd_stg[t];
    snd_sig[t] = snd_hash(t);
    snd_loads++;
}
static void snd_hold(int t)                          /* before this file writes track t's sound: its stage ended */
{
    if (t < 0 || t >= MACH_NTRK || !snd_stg[t])
        return;
    if (eng_stage_take(t))
        snd_landed(t);
    snd_stg[t] = 0;
}
static int snd_next(void)                            /* the scene known to start next, -1 none */
{
    int k;
    if (snd_pre < NSCENE && (seq.scene == snd_pre || plat_ms() - snd_pre_t >= SND_PRE_MS))
        snd_pre = 0xFF;                              /* (the song's start taken: its scene in force; or the bound) */
    if (snd_pre < NSCENE)
        return snd_pre;
    if (!seq.playing)
        return -1;
    if (seq.song_on && pats.song.len) {              /* (the song's next slot, in its slot's last bar) */
        if (seq.song_rep > 1)
            return -1;
        k = seq.song_pos + 1;
        if (k >= pats.song.len) {
            if (!pats.song.loop)
                return -1;
            k = 0;
        }
        return pats.song.slot[k].scene % NSCENE;
    }
    return seq.cue < NSCENE ? seq.cue : -1;
}
static const char *kit_name(int k);
/* scene sc's sound reference for track t, 0 the track's own. Track 1's style kit and its twin with LOOM-8's hats (Task 8:
 * the one without the resource region's 909 cymbals) are chosen here, as it is staged: the one the region allows now, so a
 * scene made while the region was missing gets the real kit once it is written (and back) */
static uint16_t snd_ref(int sc, int t)
{
    uint16_t r = sc >= 0 && mach_scene(&pats.mach, sc) ? pats.mach.sc[sc].trk[t].snd : 0;
    if (r && t == 0 && pats.mach.sc[sc].trk[0].eng == EG_DRUMLINE) {
        const style_t *st = &STYLE[pats.mach.sc[sc].style % NSTYLE];
        uint16_t real = snd_ref_factory(kit_name(st->kit)), twin = snd_ref_factory(kit_name(st->kit_nores));
        if (r == real || r == twin)
            r = d909_res_ok() ? real : twin;
    }
    return r;
}
/* preset i is a member of one of style st's pools of track t (1-3: the style's and its families' own; spec S18): its VOLUME in
 * the style's mix (sty_pool_t vol: tools/styles.py Sounds.mix, every member's; 0 the preset's own), -1 not */
static int sty_member(const style_t *st, int t, int i)
{
    for (int f = -1; f < st->nfam && f < STY_NFAM; f++) {   /* (-1: the style's own pool) */
        const sty_pool_t *p = style_pool(st, f, t - 1);
        for (int k = 0; k < style_pool_n(p); k++)
            if (p->snd[k] == i)
                return p->vol[k];
    }
    return -1;
}
#if FUG_MODE
/* track t (0-3) of machine scene sc is a fugue voice's: the scene a fugue scene (machpages.c fug_scene: a voice dropped
 * there keeps it; an all-off scene, neutral, is not one), or the track's own player the fugue's (a mixed scene's voice).
 * Its sound is its consort sound or a page-2 pick, never a style's: no style takes it (sty_holds_snd, the pool guard)
 * nor mixes it (sty_vol) (fugue T9b fix 1, M1 M2) */
static int fug_voice(int sc, int t)
{
    return t >= 0 && t < MACH_NTRK && (pats.mach.sc[sc].trk[t].pl == MACH_PL_FUGUE || fug_scene(sc) == FS_FUGUE);
}
#endif
/* the VOLUME machine scene sc's style gives preset i on track t (1-3) in its mix (song machine Task 16; any member of its
 * pools, Task 16p), 0 the preset's own: a sound the style does not give that track (a page-2 pick; a fugue voice's) */
static int sty_vol(int sc, int t, int i)
{
    int v;
    if (!mach_scene(&pats.mach, sc) || t < 1 || t >= MACH_NTRK)
        return 0;
#if FUG_MODE
    if (fug_voice(sc, t))
        return 0;                                /* (its preset's own volume: the consort's balance, not a style's mix) */
#endif
    v = sty_member(&STYLE[pats.mach.sc[sc].style % NSTYLE], t, i);
    return v < 0 ? 0 : v;
}
/* track t of the scene in force got its sound from a style (style_apply, its undo): the same preset loaded already, at
 * another volume than this style's mix gives it (hip hop's finger bass, then house's): staged again, as a changed choice
 * (at the bar line while playing). An edited sound (not loaded: ui_snd_loaded 0) stays */
static void snd_mix_check(int t)
{
    int cur = cur_scene(), i, v;
    uint16_t r = snd_ref(cur, t);
    if (t < 1 || t >= MACH_NTRK || !r || r != ui_snd_loaded[t] || eng_stage_state(t) != STG_NONE ||
        (i = ui_snd_find(pats.mach.sc[cur].trk[t].eng, r)) < 0 || i >= NPRESETS)
        return;
    v = sty_vol(cur, t, i);
    if ((v ? v : PRESETS[i].par[TP_VOLUME]) != proj.trk[t].par[TP_VOLUME]) {
        ui_snd_loaded[t] = 0;
        snd_seen_ref[t] = 0;
    }
}
#if FUG_MODE
/* fugue Task 11a (the T9b fix 1 carry): the scene in force's fugue voices (fug_voice: bit t) and the scene, as last seen.
 * A track of that scene that becomes a fugue voice (its player the fugue's again, or the scene a fugue scene again) or
 * leaves the fugue keeps its sound, but not its volume: a voice takes its preset's own (sty_vol 0), a style's track the
 * style's mix. snd_mix_check stages it again where the volume differs (at the bar line while playing); every frame */
static uint8_t fug_vseen = 0xFF;
static void fug_restage(void)
{
    int sc = cur_scene();
    unsigned m = (unsigned)sc << 4;
    if (!mach_scene(&pats.mach, sc)) {
        fug_vseen = 0xFF;
        return;
    }
    for (int t = 0; t < MACH_NTRK; t++)
        m |= (unsigned)fug_voice(sc, t) << t;
    if (m == fug_vseen)
        return;
    if (fug_vseen >> 4 == (unsigned)sc)          /* (a scene changed: its sounds are staged for it anyway, snd_poll) */
        for (int t = 1; t < MACH_NTRK; t++)
            if ((m ^ fug_vseen) >> t & 1u) {
                if (eng_stage_state(t) != STG_NONE)
                    m ^= 1u << t;                /* (a stage on its way: looked at again once it has landed) */
                else
                    snd_mix_check(t);
            }
    fug_vseen = (uint8_t)m;
}
#endif
#if SONG_LIVE
static int style_sounds_follow_fam(int sc, int fam);
/* the scene coming at the line (sc): its sounds follow the family its Groove will play from that line (seq.c grv_bar: its
 * first phrase's, sg_phrase_family at the sequencer's tempo times track 1's speed) before its stage is made, as the Groove's
 * post would have them follow only once the scene is in force (its bass and chords then landing late, after the line's
 * first notes: Task 18's stress, a tempo or a speed changed since the style was applied). Keyed (the same family again does
 * nothing); a scene with no Groove playing: nothing (no post would come) */
static void snd_fam_ahead(int sc)
{
    const mach_sc_t *c;
    int lo, hi, sp, grv = 0;
    if (!mach_scene(&pats.mach, sc))
        return;
    c = &pats.mach.sc[sc];
    for (int t = 0; t < MACH_NTRK; t++)
        grv |= mach_pl(&pats.mach, sc, t, MACH_PL_OFF) == MACH_PL_GROOVE;
    if (!grv)
        return;
    mach_speed_range(c->trk[0].pl, &lo, &hi);        /* (seq.c grv_par's fq2 and grv_bpm, exactly) */
    sp = mach_t1_speed(c) < lo ? lo : mach_t1_speed(c) > hi ? hi : mach_t1_speed(c);   /* (a fugue track 1: 1x) */
    style_sounds_follow_fam(sc, sg_phrase_family(&STYLE[c->style < NSTYLE ? c->style : 0], c->fam, c->trk[0].seed,
                                                 (int)(seq.bpm * 10.0f + 0.5f) / 10 * mach_speed_q2(sp) / 4,
                                                 c->trk[0].entropy > 100 ? 100 : c->trk[0].entropy, 0));
}
#endif
static void snd_poll(void)                           /* every frame: the stages landed taken, the next ones made */
{
    int cur = cur_scene(), nx = snd_next(), came = cur != snd_seen;
    int coming = nx >= 0 && nx != cur && !(seq.cue_end && !seq.song_on);   /* (another scene starts at the coming line; a cue
                                                      * at the pattern's end may be bars away: the bar stage stays) */
#if SONG_LIVE
    if (coming)
        snd_fam_ahead(nx);
#endif
    snd_seen = (uint8_t)cur;
    for (int t = 0; t < MACH_NTRK; t++) {
        int sc = cur, i, eng, o2, bar;
        uint16_t r;
        uint8_t par[NTP];
        char name[NAME_LEN];
        if (eng_stage_state(t) == STG_LANDED)
            snd_hold(t);
        if (eng_stage_state(t) == STG_NONE && ui_snd_loaded[t] && snd_sig[t] != snd_hash(t))
            ui_snd_loaded[t] = 0;                    /* (an edit: never equal again) */
        if (snd_stg[t] && snd_stg_sc[t] == cur && eng_stage_state(t) == STG_PENDING && snd_stg[t] == snd_ref(cur, t) &&
            (!snd_stg_bar[t] || !coming))
            continue;                                /* (staged for the scene in force: it lands at the next block, or its
                                                      * bar line; its choice changed again meanwhile: staged again; another
                                                      * scene starting at that line: its stage instead, below, this one owed) */
        if (snd_stg[t] && snd_stg_sc[t] == cur && snd_stg_bar[t] && eng_stage_state(t) == STG_PENDING)
            snd_owed[t] = 1;
        if (came)
            snd_owed[t] = 0;                         /* (another scene in force: its own sound, below) */
        r = snd_ref(cur, t);                         /* (the scene just come into force, or its choice changed, first: its
                                                      * sound missing; then the next one's) */
        if (!came && (r != snd_seen_ref[t] || snd_owed[t]) && coming) {
            snd_owed[t] = 1;                         /* (changed, or owed, with another scene coming at the line: that
                                                      * scene's stage first; this one when it does not come) */
            r = 0;
        } else if (!came && r == snd_seen_ref[t] && !snd_owed[t])
            r = 0;
        else
            snd_owed[t] = 0;
        bar = r && !came && seq.playing;             /* (its choice changed while it plays: a style, its undo, a page-2
                                                      * pick: the sound at its next bar line, S12; Task 14) */
        snd_seen_ref[t] = snd_ref(cur, t);
        if (!r || r == ui_snd_loaded[t]) {
            sc = nx;
            r = nx != cur ? snd_ref(nx, t) : 0;
        }
        if (r && r == snd_stg[t] && sc == snd_stg_sc[t])
            continue;                                /* (staged already) */
        snd_hold(t);                                 /* (a stage no scene starting wants, or another's: ended) */
        if (!r || r == ui_snd_loaded[t] || (r == snd_bad[t] && sc == snd_bad_sc[t]))
            continue;
        eng = eg_absent(pats.mach.sc[sc].trk[t].eng) ? EG_KNIT : pats.mach.sc[sc].trk[t].eng;
        if ((eng == EG_DRUMLINE) != is_drum(t) || (eng == EG_DRUMLINE && t != 0)) {
            snd_bad[t] = r;                          /* (another kind of track, or a kit on a track the machine keeps a
                                                      * synth: refused, counted once, the track's sound kept) */
            snd_bad_sc[t] = (uint8_t)sc;
            snd_refused++;
            continue;
        }
        if ((i = ui_snd_find(eng, r)) < 0)
            continue;
        o2 = 64;
        if (eng == EG_DRUMLINE) {                    /* (as act_kit and kit_apply write it) */
            uint8_t img[KIT_LEN];
            int dev = 0;
            if (i < NFKITS)
                kit_factory(i, img);
            else if ((dev = kit_load(i - NFKITS, img)) < 0) {
                snd_bad[t] = r;                      /* (a user kit that would not read: recorded, counted once, not read
                                                      * again every frame; snd_resaved lets it go when the slot is saved) */
                snd_bad_sc[t] = (uint8_t)sc;
                snd_kitfail++;
                continue;
            }
            memcpy(par, proj.trk[t].par, NTP);
            memcpy(par, img + NAME_LEN, NTP_SOUND);
            par[TP_ENGINE] = EG_DRUMLINE;
            memcpy(par + TP_DRUM0, img + NAME_LEN + NTP_SOUND, KIT_KEYS);
            keys_fix(par, dev);
            memcpy(name, img, NAME_LEN);
            name[NAME_LEN - 1] = 0;
            o2 = proj.trk[t].par[TP_O2FINE];
        } else if (i < NPRESETS) {                   /* (as load_preset and preset_apply write it) */
            int k = sty_vol(sc, t, i);
            memcpy(par, PRESETS[i].par, NTP_SOUND);
            if (k)                                   /* (the style's mix: its sound at the style's volume) */
                par[TP_VOLUME] = (uint8_t)k;
            k = 0;
            for (; k < NAME_LEN && PRESETS[i].name[k]; k++)
                name[k] = PRESETS[i].name[k];
            for (; k < NAME_LEN; k++)
                name[k] = 0;
        } else {
            const user_preset_t *u = &user_presets[i - NPRESETS];
            memcpy(par, u->par, NTP_SOUND);
            par[TP_ENGINE] = u->engine;
            if (eg_absent(u->engine))
                sound_to_knit(par);
            memcpy(name, u->name, NAME_LEN);
            o2 = u->o2fine;
        }
        snd_stg[t] = r;
        snd_stg_sc[t] = (uint8_t)sc;
        snd_stg_bar[t] = (uint8_t)(bar && sc == cur);
        eng_stage_sound(t, sc, par, name, o2, eng == EG_DRUMLINE ? par + TP_DRUM0 : 0, snd_stg_bar[t]);
    }
}
/* a song about to start from a stop at a slot of scene sc (play_press, before the scene and the transport are asked for):
 * its sounds staged now, by snd_poll as the slot lines' are (the scene coming at the start's line: its family ahead, its
 * stages for its scene, not waiting for a bar), so the start's pass lands them before the song's first notes. The scene in
 * force: nothing (its sounds are loaded, or stay as edited) */
static void snd_start(int sc)
{
    if (sc < 0 || sc >= NSCENE || sc == cur_scene())
        return;
    snd_pre = (uint8_t)sc;
    snd_pre_t = plat_ms();
    snd_poll();
}
static void snd_after_load(void)                     /* a project loaded (its references checked: project.c): nothing
                                                      * loaded nor staged */
{
    for (int t = 0; t < MACH_NTRK; t++) {
        snd_hold(t);
        ui_snd_loaded[t] = 0;
        snd_bad[t] = 0;
        snd_owed[t] = 0;
    }
    snd_seen = 0xFF;
    snd_pre = 0xFF;
    for (int k = 0; k < MACH_NSC * MACH_NTRK; k++) {  /* (a kit this build or this FM-1 has not: the track's own kit) */
        mach_trk_t *m = &pats.mach.sc[k / MACH_NTRK].trk[k % MACH_NTRK];
        if (m->eng == EG_DRUMLINE && m->snd && ui_kit_find(m->snd) < 0)
            m->snd = 0;
    }
}
static void snd_resaved(int kit, int slot)           /* user preset (kit 0) or kit (1) slot saved again: not equal now; a
                                                      * stage made from its old bytes withdrawn (snd_poll makes it again
                                                      * from the new ones); a failed read of it forgotten */
{
    for (int t = 0; t < MACH_NTRK; t++) {
        if (is_drum(t) != kit)
            continue;
        if (ui_snd_loaded[t] == SND_USER + (unsigned)slot)
            ui_snd_loaded[t] = 0;
        if (snd_stg[t] == SND_USER + (unsigned)slot)
            snd_hold(t);
        if (snd_bad[t] == SND_USER + (unsigned)slot)
            snd_bad[t] = 0;
    }
}
#endif

/* ------------------------------------------------------------- undo --- */
#define UNDO_REC_MS 3000u
static void swap_bytes(void *a, void *b, size_t n)
{
    uint8_t *x = a, *y = b;
    while (n--) {
        uint8_t c = *x;
        *x++ = *y;
        *y++ = c;
    }
}
enum { W_NONE, W_OFF, W_UNDO, W_BAKED };
static struct { uint8_t kind, trk, pat, redo, sc; } bk_wait;  /* what waits for a cued pattern (bake_wait_poll); W_BAKED: a
                                                 * scene bake's redo, machine scene sc's track baked when pat lands */
static uint8_t bk_pl_done;                       /* a W_UNDO switched the player already */
static uint8_t bk_now;                           /* bake_wait_poll applies a waiting undo: no second wait */
static int bake_wait_poll(int now);
#if SIG_BUILT
static void bake_sig_orphan(void);               /* (the bake's code, below: a signature bake's stage going, undone) */
#endif
#if FUG_BAKE
static int fbake_drop(int all);                  /* (BAKE FUGUE's undone stage: its patterns emptied; below) */
static void bake_lose(int sc);
#endif
static int undo_run(int kind, int trk, int n, int pt, uint32_t ms)   /* 1: the stage there goes on (kept as it is) */
{
    if (bk_wait.kind == W_UNDO)
        bake_wait_poll(1);                       /* (an undo waiting for the bar is done before a new stage replaces it) */
    uint32_t now = plat_ms();
    if (undo.valid && !undo.redo && undo.kind == kind && undo.trk == trk && undo.n == n && undo.pt == pt && now - undo.t < ms) {
        undo.t = now;
        return 1;
    }
#if SIG_BUILT
    bake_sig_orphan();
#endif
#if FUG_BAKE
    fbake_drop(1);                               /* (T13 fix M5: an undone BAKE FUGUE's patterns emptied: its redo goes) */
#endif
    undo.kind = (uint8_t)kind;
    undo.trk = (uint8_t)trk;
    undo.n = (uint8_t)n;
    undo.pt = (uint8_t)pt;
    undo.valid = 1;
    undo.redo = 0;
    undo.t = now;
    return 0;
}
static int lanes_get(int trk, int pt, lane_t *out, int max)   /* a pattern's lanes: how many (-1: more than max) */
{
    int n = 0;
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == trk && pats.lane[k].pat == pt) {
            if (n < max)
                out[n] = pats.lane[k];
            n++;
        }
    return n > max ? -1 : n;
}
static void lanes_set(int trk, int pt, const lane_t *src, int n)   /* a pattern's lanes become these */
{
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == trk && pats.lane[k].pat == pt) {
            int keep = 0;
            for (int i = 0; i < n; i++)
                keep |= src[i].param == pats.lane[k].param;
            if (!keep)
                lane_clear(pats.lane, k);
        }
    for (int i = 0; i < n; i++) {
        int k = lane_alloc(pats.lane, trk, pt, src[i].param);
        if (k >= 0)
            memcpy(pats.lane[k].val, src[i].val, NSTEP);
    }
}
static void gen_wrote(void)          /* a generator record changed: stamp the block (pattern.h GEN_VER) and mark the project dirty */
{
    pats.gen.ver = GEN_VER;
    mark_dirty();
}
static void undo_pat(int trk, int pt, uint32_t ms)
{
    if (!is_seqt(trk) || undo_run(U_PAT, trk, 0, pt, ms))
        return;
    undo.u.p.pat = pats.pat[trk][pt];
    undo.nl = (uint8_t)lanes_get(trk, pt, undo.u.p.lane, UNDO_LANES);   /* (-1 = 255: the locks stay out of it) */
    undo.u.p.gen_ok = 0;                                                /* (a plain step edit: its undo never rewinds generator knobs, N2) */
}
static void undo_pat_gen(int trk, int pt)           /* before a bake: the pattern, its locks, the track's record and its player byte (G7: undo turns Euclid back on) */
{
    undo_pat(trk, pt, 0);                           /* (ms = 0: always a stage of its own) */
    if (trk < NTRK && undo.valid && undo.kind == U_PAT && undo.trk == trk) {
        memcpy(undo.u.p.grec, pats.gen.rec[trk], GE_REC);
        undo.u.p.pl = proj.trk[trk].par[TP_PLAYER];
        undo.u.p.sc = 0xFF;                          /* (BAKE TO NEW PATTERN sets it: the scene it switched) */
        undo.u.p.gen_ok = 1;
    }
}
static void scene_pat_go(int sc, int trk, int p);
static void undo_keep(void)
{
    undo_pat(sel_trk(), cur_pat(sel_trk()), UNDO_RUN_MS);
}
static void undo_sounds(int first, int n)         /* tracks first.. (n of them) before a change to their sound */
{
#if MOD_SONG
    for (int i = 0; i < n; i++)
        snd_hold(first + i);                     /* (a scene's sound staged there: ended first) */
#endif
    if (seq.rec || seq.rec_wait || undo_run(U_SOUND, first, n, 0, UNDO_RUN_MS))
        return;
    for (int i = 0; i < n; i++)
        undo.u.s[i] = proj.trk[first + i];
    if (n == 1)
        memset(undo.u.pl.m, 0, sizeof undo.u.pl.m);   /* (no player-knob lanes dropped yet: plk_lanes_drop) */
}
/* (undo of a player change that left random puts the track's bytes back, its knobs with them, but not random's pools:
 * seq_rand_leave freed them when the player went, and the phrase restarts from the track's seeds; a known limit, MANUAL) */
static void undo_sound(int trk) { undo_sounds(trk, 1); }
static void undo_master(void)
{
    if (undo_run(U_MASTER, 0, 0, 0, UNDO_RUN_MS))
        return;
    memcpy(undo.u.master, proj.master, NMS);
}
/* before a change to the song or the scenes; key (1): page 1's key or scale, the project's in every scene: its undo
 * takes the playing scene's back too, and the conductor's from it (do_undo) */
static void undo_arr_n(int key)
{
    if (undo_run(U_ARR, 0, key, 0, UNDO_RUN_MS))
        return;
    undo.u.a.song = pats.song;
    memcpy(undo.u.a.scene, pats.scene, sizeof pats.scene);
#if MOD_SONG
    undo.u.a.mused = 0;
    for (int s = 0; s < MACH_NSC; s++)
        undo.u.a.mused |= (uint16_t)(pats.mach.sc[s].used << s);
    undo.u.a.msi = 0xFF;
#endif
}
static void undo_arr(void) { undo_arr_n(0); }
#if MOD_SONG
/* before a write to machine scene sc's track t (0xFF: its four seeds): the scene as it is (one stage per run of knob n's
 * turns on that scene's track, UNDO_RUN_MS; ms 0: a stage of its own). Undo puts that track (those seeds) back in that
 * scene, whichever scene plays */
static void undo_mach(int sc, int t, int n, uint32_t ms)
{
    if (undo_run(U_MACH, t, n, sc, ms))
        return;
    undo.u.m = pats.mach.sc[sc];
    undo.scale = proj.trk[AUX_BRAIN].par[TP_E3];   /* (a style change's stage, n 5: its sty_scale undone with it) */
    undo.nl = (uint8_t)mach_hand_of(&pats.mach, sc);   /* (its hand picks, kept in the block beside the scene: seq/mach.h
                                                  * mach_hand; nl is U_PAT's lanes, unused by this kind) */
}
#endif
/* BAKE TO NEW PATTERN while playing (G7): the switch to the new pattern, and back on its undo, is cued to the bar, so what
 * goes with it waits for the cue to land (bake_wait_poll, every frame). W_OFF turns Euclid off then: until then Euclid
 * plays over the pattern still playing, which is what was baked, so nothing is lost or doubled. W_UNDO applies the undo
 * then; Euclid goes back on at once (over the baked pattern still playing it merges, and the original has it from its
 * first cell). Stopped, a pick of another pattern, a new undo stage or another undo / redo: at once. */
static void bake_player_off(int trk, int pat)     /* Euclid off now, or when pattern pat lands on trk */
{
    if (playing() && seq.ppat[trk] != pat) {
        bk_wait.kind = W_OFF;
        bk_wait.trk = (uint8_t)trk;
        bk_wait.pat = (uint8_t)pat;
    } else
        set_tp_u(trk, TP_PLAYER, PL_OFF, 0);     /* (no stage of its own: the bake's carries the byte) */
}
static void do_undo(int redo);
#if FUG_BAKE
static void fbake_swap(int redo);                /* (BAKE FUGUE's stage, below) */
#endif
static int bake_wait_poll(int now)               /* now: apply what waits whatever the cue; 1: it applied a waiting undo */
{
    int t = bk_wait.trk, cued = playing() && seq.pcue[t] < NPATT ? seq.pcue[t] : seq.ppat[t];
    if (!bk_wait.kind || (!now && playing() && !(seq.ppat[t] == bk_wait.pat && seq.pcue[t] >= NPATT) && cued == bk_wait.pat))
        return 0;                                /* (still cued: waits) */
    if (bk_wait.kind == W_OFF) {
        bk_wait.kind = W_NONE;
        if (plp_is_euclid(pl_type(t)))           /* (the user may have picked another player meanwhile) */
            set_tp_u(t, TP_PLAYER, PL_OFF, 0);
        return 0;
    }
#if MOD_SONG
    if (bk_wait.kind == W_BAKED) {
        bk_wait.kind = W_NONE;
        if (pats.scene[bk_wait.sc].pat[t] == bk_wait.pat) {   /* (another pattern picked meanwhile: it stays live) */
            pats.mach.sc[bk_wait.sc].trk[t].baked = (uint8_t)(bk_wait.pat + 1u);
            mark_dirty();
        }
        return 0;
    }
#endif
    bk_wait.kind = W_NONE;
    bk_now = 1;
    do_undo(bk_wait.redo);
    bk_now = 0;
    return 1;
}

#if MOD_SONG
/* an un-bake (the player knob on a baked track, an un-bake's redo): the pattern from before is cued, and the baked byte goes
 * when that cue lands, on the same sixteenth, by the sequencer (seq.h ub_req, ub_ack): the player and the pattern change together,
 * so nothing doubles; several tracks of the scene playing land together. Stopped, another scene, or nothing cued: at once.
 * While one waits the track is live to the UI (pl_type, mach_baked): further player turns write the player only */
/* track t's waiting un-bake withdrawn (the request toggled back). If the sequencer landed it at the same moment (its ack
 * toggled too), the toggle made a new request: toggled back again, so the two agree. Returns 1 if it was still waiting
 * (not landed) */
static int ub_drop(int t)
{
    if (!seq_ub_waits(&seq, t))
        return 0;
    seq.ub_req = (uint8_t)(seq.ub_req ^ 1u << t);
    __asm__ volatile("" ::: "memory");
    if (seq_ub_waits(&seq, t)) {                 /* (it landed meanwhile: no new request) */
        seq.ub_req = (uint8_t)(seq.ub_req ^ 1u << t);
        return 0;
    }
    return 1;
}
static void ub_flush(int all)                    /* the waiting un-bakes in force now (all: whatever the transport) */
{
    for (int t = 0; seq.ub_req != seq.ub_ack && t < MACH_NTRK; t++)
        if (seq_ub_waits(&seq, t) && (all || !playing() || seq.ub_sc != cur_scene())) {
            ub_drop(t);
            pats.mach.sc[seq.ub_sc % MACH_NSC].trk[t].baked = 0;
        }
}
/* a project about to load (or a new one): the waits that belong to the project before dropped first, so nothing writes
 * into the one loaded (a waiting paste's bakes, a waiting un-bake) */
#if SIG_BUILT
static struct { uint8_t on, sc, baked[MACH_NTRK], pre[MACH_NTRK], sig; } pst;   /* (sig: the copy's track-5 pattern from
                                                  * before its signature bake, mach.h mach_sig_pre, with track 1's bake) */
#else
static struct { uint8_t on, sc, baked[MACH_NTRK], pre[MACH_NTRK]; } pst;
#endif
static void mach_waits_drop(void)
{
    pst.on = 0;
    for (int t = 0; t < MACH_NTRK; t++)
        ub_drop(t);
    __asm__ volatile("" ::: "memory");
    plat_cpu2_sync();                            /* (the withdrawal written, then the sequencer's busy read: seq.h ub_busy) */
    for (uint32_t n = 0; seq.ub_busy && n < 1000000u; n++)
        ;                                        /* (a landing that read the old request: its write done before the load;
                                                  * a few instructions on the sequencer's side. Bounded: should the
                                                  * sequencer ever leave this core's interrupt, a stuck flag costs
                                                  * milliseconds, not a hang) */
    seq.ub_sc = 0;
}
static void unbake_at_bar(int sc, int t)
{
    if (seq.ub_req != seq.ub_ack && seq.ub_sc != sc)
        ub_flush(1);                             /* (another scene's: in force now; one scene's wait at a time) */
    if (playing() && sc == cur_scene() && seq.pcue[t] < NPATT) {
        if (seq_ub_waits(&seq, t))
            return;                              /* (waiting already) */
        seq.ub_sc = (uint8_t)sc;
        __asm__ volatile("" ::: "memory");
        seq.ub_req = (uint8_t)(seq.ub_req ^ 1u << t);   /* (last: the sequencer reads it first) */
    } else
        pats.mach.sc[sc].trk[t].baked = 0;
}
static int ub_cancel(int sc, int t)              /* 1: track t's un-bake was waiting in scene sc (withdrawn; baked as before) */
{
    if (seq.ub_sc != sc || !ub_drop(t))
        return 0;
    return pats.mach.sc[sc].trk[t].baked != 0;   /* (the sequencer took it meanwhile: live already, nothing withdrawn) */
}
static void ub_poll(void) { ub_flush(0); }       /* every frame: stopped, or another scene: a waiting un-bake in force */
/* PASTE SCENE onto the scene playing (act_paste_scene): the copy's bakes (pst, above) wait for its patterns to land at the
 * bar (its un-bakes are unbake_at_bar's, on the line); every frame until then, paste_poll */
static void paste_poll(void)
{
    int sc = pst.sc % MACH_NSC;
    if (!pst.on)
        return;
    for (int t = 0; t < MACH_NTRK; t++)
        if (playing() && cur_scene() == sc && seq.pcue[t] < NPATT)
            return;                              /* (still cued) */
    pst.on = 0;
    for (int t = 0; t < MACH_NTRK; t++)
        if (!ub_waits(sc, t)) {
            pats.mach.sc[sc].trk[t].baked = pst.baked[t];
            pats.mach.sc[sc].trk[t].pre = pst.pre[t];
        }
#if SIG_BUILT
    mach_sig_pre_put(&pats.mach, sc, pst.sig);   /* (the copy's, landed with its patterns) */
#endif
}
/* a scene bake's undo / redo (act_bake_scene's stage, gen_ok 2; the steps and locks swap as any pattern's): the baked byte and
 * the pattern of the scene the stage was taken in (u.p.sc: whichever scene plays now), u.p.pl and u.p.spat holding the other
 * state's (also the un-bake's stage, gen_ok 3, through bake_unbake_swap). Back to live: a bake's undo at once (its pattern is
 * emptied by the same undo, so nothing plays twice), an un-bake's redo with the pattern at the bar (unbake_at_bar: its
 * pattern keeps its notes); the scene's pattern cued. To baked: the pattern cued, the player off when it lands (W_BAKED: it plays over
 * the steps until then); stopped or another scene, at once */
static void bake_scene_swap(int bar)            /* bar: back to live at the bar (an un-bake's redo: the baked pattern keeps its
                                                 * notes); 0: at once (a bake's undo: its pattern emptied now, nothing doubles) */
{
    int sc = undo.u.p.sc, t = undo.trk;
    mach_trk_t *m = &pats.mach.sc[sc].trk[t];
    uint8_t b = undo.u.p.pl, p = undo.u.p.spat;
    undo.u.p.pl = ub_cancel(sc, t) ? 0 : m->baked;   /* (an un-bake waiting for its bar: live) */
    undo.u.p.spat = pats.scene[sc].pat[t];
    scene_pat_go(sc, t, p);
#if SIG_BUILT
    if (t == 0 && undo.u.p.grec[2]) {            /* a signature bake's pack pattern: track 5's scene pattern swaps with it */
        uint8_t q = pats.scene[sc].pat[MACH_SIG_TRK];
        scene_pat_go(sc, MACH_SIG_TRK, undo.u.p.grec[3] % NPATT);
        undo.u.p.grec[3] = q;
        mach_sig_pre_put(&pats.mach, sc, b ? q + 1 : 0);
    }
#endif
    if (!b && bar)
        unbake_at_bar(sc, t);
    else if (!b)
        m->baked = 0;
    else if (sc == cur_scene() && playing() && seq.ppat[t] != p) {
        bk_wait.kind = W_BAKED;
        bk_wait.trk = (uint8_t)t;
        bk_wait.pat = p;
        bk_wait.sc = (uint8_t)sc;
    } else
        m->baked = b;
}
/* the player knob on a baked machine-scene track (set_tp_u, und): live again with player v, the scene's track back on its
 * pattern from before the bake (pre), the baked pattern kept, not in force (an ordinary pattern, to pick in compose); one
 * undo stage (gen_ok 3: the baked byte, the scene's pattern, the player and pre swap back: bake_unbake_swap). The player is
 * written before the baked byte goes, so no sixteenth runs the old one */
static void bake_unbake(int trk, int sc, int v)
{
    mach_trk_t *m = &pats.mach.sc[sc].trk[trk];
    int p = (m->baked - 1) % NPATT, back = m->pre ? (m->pre - 1) % NPATT : pats.scene[sc].pat[trk];
    undo_run(U_PAT, trk, 0, p, 0);
    undo.u.p.pat = pats.pat[trk][p];
    undo.nl = 0xFF;                              /* (its locks stay as they are) */
    undo.u.p.gen_ok = 3;
    undo.u.p.sc = (uint8_t)sc;
    undo.u.p.pl = m->baked;
    undo.u.p.spat = pats.scene[sc].pat[trk];
    undo.u.p.grec[0] = m->pl;
    undo.u.p.grec[1] = m->pre;
#if SIG_BUILT
    undo.u.p.grec[2] = 0;
    if (trk == 0 && mach_sig_pre(&pats.mach, sc)) {   /* a signature bake's: track 5 back on its pattern from before too */
        undo.u.p.grec[2] = 1;
        undo.u.p.grec[3] = pats.scene[sc].pat[MACH_SIG_TRK];
        scene_pat_go(sc, MACH_SIG_TRK, (mach_sig_pre(&pats.mach, sc) - 1) % NPATT);
        mach_sig_pre_put(&pats.mach, sc, 0);
    }
#endif
    m->pl = (uint8_t)v;                          /* (not in force while baked: from the bar with the pattern) */
    m->pre = 0;
    scene_pat_go(sc, trk, back);
    unbake_at_bar(sc, trk);
}
static void bake_unbake_swap(void)               /* the player and pre swap, then the baked byte and the scene's pattern */
{
    mach_trk_t *m = &pats.mach.sc[undo.u.p.sc].trk[undo.trk];
    uint8_t q = m->pl, r = m->pre;
    m->pl = undo.u.p.grec[0];
    m->pre = undo.u.p.grec[1];
    undo.u.p.grec[0] = q;
    undo.u.p.grec[1] = r;
    __asm__ volatile("" ::: "memory");
    bake_scene_swap(1);
}
#endif
static void do_undo(int redo)
{
    char t[24];
#if MOD_SONG
    if (!bk_now && (seq_bake_state(&seq) == BK_ARMED || seq_bake_state(&seq) == BK_REC)) {
        say_no("BAKING", "undo after it");   /* (a stage may hold the pattern being recorded into: none moves meanwhile) */
        return;
    }
#endif
    if (bake_wait_poll(1))                       /* a waiting undo: this press applies it now (and is used up) */
        return;
    if (!undo.valid || (redo && !undo.redo) || (!redo && undo.redo)) {
        say_no(redo ? "NOTHING TO REDO" : "NOTHING TO UNDO", 0);
        return;
    }
    switch (undo.kind) {
    case U_PAT: {
        if (!bk_now && undo.u.p.gen_ok == 1 && undo.trk < NTRK && undo.u.p.sc < NSCENE && undo.u.p.sc == cur_scene() && playing() &&
            seq.ppat[undo.trk] == undo.pt && pats.scene[undo.u.p.sc].pat[undo.trk] == undo.pt &&
            undo.u.p.spat != undo.pt) {          /* the baked new pattern plays (no other picked): back at the bar */
            seq_cue_pattern(&seq, undo.trk, undo.u.p.spat);
            {                                    /* Euclid on at once: over the baked pattern it merges, so nothing doubles, */
                uint8_t pl = proj.trk[undo.trk].par[TP_PLAYER];   /* and the original has it from its first cell */
                set_tp_u(undo.trk, TP_PLAYER, undo.u.p.pl, 0);
                undo.u.p.pl = pl;
                bk_pl_done = 1;                  /* (the undo at the bar leaves the player as it is) */
            }
            bk_wait.kind = W_UNDO;
            bk_wait.trk = undo.trk;
            bk_wait.pat = undo.u.p.spat;
            bk_wait.redo = (uint8_t)redo;
            say(redo ? "REDO" : "UNDO", "at the bar");
            return;
        }
        tpat_t tmp = pats.pat[undo.trk][undo.pt];
        pats.pat[undo.trk][undo.pt] = undo.u.p.pat;
        undo.u.p.pat = tmp;
        if (undo.nl != 0xFFu) {
            lane_t cur[UNDO_LANES];
            int cn = lanes_get(undo.trk, undo.pt, cur, UNDO_LANES);
            if (cn >= 0) {
                lanes_set(undo.trk, undo.pt, undo.u.p.lane, undo.nl);
                memcpy(undo.u.p.lane, cur, (size_t)cn * sizeof cur[0]);
                undo.nl = (uint8_t)cn;
            }
        }
#if MOD_SONG
        if (undo.u.p.gen_ok == 2 && undo.trk < MACH_NTRK && undo.u.p.sc < MACH_NSC)
            bake_scene_swap(0);                  /* a scene bake's: its scene's baked byte and pattern (act_bake_scene) */
        else if (undo.u.p.gen_ok == 3 && undo.trk < MACH_NTRK && undo.u.p.sc < MACH_NSC)
            bake_unbake_swap();                  /* the player knob's un-bake: baked and the player back */
#endif
        if (undo.u.p.gen_ok == 1 && undo.trk < NTRK) {   /* a bake's: the record, the player (Euclid on again) and the scene's pattern go back with the steps (and forth on redo) */
            uint8_t r[GE_REC], pl = proj.trk[undo.trk].par[TP_PLAYER];
            memcpy(r, pats.gen.rec[undo.trk], GE_REC);
            memcpy(pats.gen.rec[undo.trk], undo.u.p.grec, GE_REC);
            memcpy(undo.u.p.grec, r, GE_REC);
            pats.gen.ver = GEN_VER;
            if (undo.u.p.sc < NSCENE) {          /* BAKE TO NEW PATTERN moved the scene */
                uint8_t sp = pats.scene[undo.u.p.sc].pat[undo.trk];
                if (!redo) {                     /* undo: back to the original, unless another pattern was picked since */
                    if (sp == undo.pt)           /* (the user's pick stays) */
                        scene_pat_go(undo.u.p.sc, undo.trk, undo.u.p.spat);
                    undo.u.p.spat = undo.pt;     /* redo replays the bake on the baked pattern */
                } else {
                    scene_pat_go(undo.u.p.sc, undo.trk, undo.u.p.spat);
                    undo.u.p.spat = sp;
                }
            }
            if (bk_pl_done)                      /* (an undo that waited for the bar: the player went at once) */
                bk_pl_done = 0;
            else {
                if (undo.u.p.pl == PL_OFF && undo.u.p.sc == cur_scene())   /* a redo of BAKE TO NEW PATTERN: Euclid off when it lands */
                    bake_player_off(undo.trk, pats.scene[undo.u.p.sc].pat[undo.trk]);
                else
                    set_tp_u(undo.trk, TP_PLAYER, undo.u.p.pl, 0);   /* (no stage of its own: this one) */
                undo.u.p.pl = pl;
            }
        }
        num_s((uint32_t)undo.pt + 1u, s_cat(s_cat(t, TRACK_NAME[undo.trk]), " P"));
        break;
    }
    case U_SOUND:
        for (int i = 0; i < undo.n; i++) {
            int tr = undo.trk + i;
#if MOD_SONG
            snd_hold(tr);
#endif
            swap_bytes(&proj.trk[tr], &undo.u.s[i], sizeof proj.trk[0]);
            if (undo.n == 1)
                plk_lanes_swap(tr);              /* (a player change's dropped lanes: back, or gone again on redo) */
            engine_set_all(tr);
            if (is_aux(tr))
                apply_aux(tr);
        }
        apply_brain();
        if (grp_index(ui.page) < 0)              /* (a kit has a page more under ENV: off it, back to the first) */
            ui.page = (uint8_t)grp_page(page_group(ui.page), 0);
        if (undo.n > 1)
            s_cat(s_cat(s_cat(t, TRACK_NAME[undo.trk]), " to "), TRACK_NAME[undo.trk + undo.n - 1]);
        else
            s_cat(s_cat(t, TRACK_NAME[undo.trk]), " sound");
        break;
    case U_MASTER:
        swap_bytes(proj.master, undo.u.master, NMS);
        for (int m = 0; m < NMS; m++)
            engine_master(m, proj.master[m]);
        s_cat(t, "master");
        break;
#if MOD_SONG
    case U_MACH: {                               /* a machine scene's track (its sound, player, speed, entropy) or its seeds */
        int sc = undo.pt % MACH_NSC, h = mach_hand_of(&pats.mach, sc);
        mach_trk_t *c = pats.mach.sc[sc].trk, *u = undo.u.m.trk;
        mach_hand_put(&pats.mach, sc, undo.nl);  /* (the scene's hand picks as they were, with its sounds: undo_mach) */
        undo.nl = (uint8_t)h;
#if FUG_MODE
        if (undo.trk == 0xFD) {                  /* (a fugue scene's STRICT, page 1's ALGO: the scene byte alone, its
                                                  * ENTRY bit with it as it was; Task 11a) */
            swap_bytes(&pats.mach.sc[sc].rsv, &undo.u.m.rsv, 1);
            s_cat(num_s((uint32_t)sc + 1u, s_cat(t, "S")), " strict");
            break;
        }
#endif
        if (undo.trk == 0xFE) {                  /* (a style change: the style and tracks 1-4's player and sound; the
                                                  * seeds, speeds, entropies and bakes as they are) */
            swap_bytes(&pats.mach.sc[sc].style, &undo.u.m.style, 1);
            swap_bytes(&pats.mach.sc[sc].fam, &undo.u.m.fam, 1);   /* (the family pin too: the Groove page's, Task 10) */
            if (undo.n == 5 && undo.scale != proj.trk[AUX_BRAIN].par[TP_E3]) {   /* (a style's: the scale it set, Task 16c) */
                uint8_t w = proj.trk[AUX_BRAIN].par[TP_E3];
                set_tp_u(AUX_BRAIN, TP_E3, undo.scale, 0);
                undo.scale = w;
                scenes_key();
            }
            for (int i = 0; i < MACH_NTRK; i++) {
                int was = pl_type(i);
                uint16_t w = c[i].snd;
                if (!c[i].baked)
                    swap_bytes(&c[i].pl, &u[i].pl, 1);
                c[i].snd = u[i].snd;
                u[i].snd = w;
                swap_bytes(&c[i].eng, &u[i].eng, 1);
                if (sc == cur_scene()) {
                    player_knobs_follow(i, was);
                    snd_mix_check(i);
                }
            }
            sty_key[sc].on = 0;
            s_cat(num_s((uint32_t)sc + 1u, s_cat(t, "S")), " style");
            break;
        }
        for (int i = 0; i < MACH_NTRK; i++) {
            int was = pl_type(i);
            uint16_t w = c[i].seed;              /* (16 bits through a temporary: one store each, never half swapped) */
            if (undo.trk != 0xFF && undo.trk != i)
                continue;
            c[i].seed = u[i].seed;
            u[i].seed = w;
            if (undo.trk == i) {
                swap_bytes(&c[i].pl, &u[i].pl, 3);   /* (pl, speed, entropy, the sound; baked and pre are the bake's own
                                                      * stages', never touched here) */
                w = c[i].snd;
                c[i].snd = u[i].snd;
                u[i].snd = w;
                swap_bytes(&c[i].eng, &u[i].eng, 1);
                if (sc == cur_scene())
                    player_knobs_follow(i, was);
            }
        }
#if FUG_MODE
        if (undo.trk == 0xFF && undo.n == 8) {   /* (NEW THEME's stage: the scene byte, its ENTRY, with the seeds;
                                                  * the old theme back from the next bar built, no restart; T12 fix
                                                  * M1: its redo is NEW THEME again, the exposition from the next line) */
            swap_bytes(&pats.mach.sc[sc].rsv, &undo.u.m.rsv, 1);
            if (redo && playing()) {
#if FUG_BAKE
                bake_lose(sc);                   /* (T13 fix I-1: as NEW THEME, a BAKE FUGUE waiting is lost first) */
#endif
                seq_fug_restart(&seq, sc);
            }
        }
#endif
#if SONG_LIVE                                    /* (the machine held back: no sound follows, as before Task 16p) */
        style_sounds_reseed(sc);                 /* (track 1's seed back: the pools' picks it gives, Task 16p) */
#endif
        {
            char *e = s_cat(num_s((uint32_t)sc + 1u, s_cat(t, "S")), " ");
            s_cat(e, undo.trk == 0xFF ? "seeds" : TRACK_NAME[undo.trk % MACH_NTRK]);
        }
        break;
    }
#endif
#if FUG_BAKE
    case U_FBAKE:                                /* BAKE FUGUE's voices: live again at the bar, or baked again */
        fbake_swap(redo);
        s_cat(num_s((uint32_t)undo.u.fb.sc + 1u, s_cat(t, "S")), " fugue bake");
        break;
#endif
    default: {
        int cue = seq.cue;
#if MOD_SONG
        int cue_m = cue < MACH_NSC && mach_scene(&pats.mach, cue);
#endif
        scene_t live = pats.scene[cur_scene()];
        swap_bytes(&pats.song, &undo.u.a.song, sizeof pats.song);
        swap_bytes(pats.scene, undo.u.a.scene, sizeof pats.scene);
        {                                        /* the scene playing keeps its patterns and mutes: they are live */
            scene_t *c = &pats.scene[cur_scene()];
            memcpy(c->pat, live.pat, sizeof c->pat);
            c->mute = live.mute;
            c->used = 1;
            c->brain_deg = live.brain_deg;
            if (undo.n != 1) {                   /* (page 1's key: the project's, the playing scene's too) */
                c->brain_key = live.brain_key;
                c->brain_scale = live.brain_scale;
            }
        }
#if MOD_SONG
        {                                        /* the machine scenes in use, a paste's settings: the scene playing keeps
                                                  * its use and its bakes, as its patterns */
            int cs = cur_scene(), w = undo.u.a.msi;
            uint16_t now = 0;
            for (int s = 0; s < MACH_NSC; s++)
                now |= (uint16_t)(pats.mach.sc[s].used << s);
            if (w < MACH_NSC) {
                mach_sc_t *c = &pats.mach.sc[w];
                pst.on = 0;                      /* (a paste's bakes waiting: the undo's state instead) */
                if (w == cs) {                   /* (the scene playing: its live bakes and use stay, as its patterns) */
                    for (int i = 0; i < MACH_NTRK; i++) {
                        ub_cancel(w, i);
                        undo.u.a.msc.trk[i].baked = c->trk[i].baked;
                        undo.u.a.msc.trk[i].pre = c->trk[i].pre;
                    }
                    undo.u.a.msc.used = c->used;
                }
                swap_bytes(c, &undo.u.a.msc, sizeof *c);
                {                                /* (its hand picks with its sounds) */
                    int h = mach_hand_of(&pats.mach, w);
                    mach_hand_put(&pats.mach, w, undo.u.a.mhand);
#if SIG_BUILT
                    {                            /* (mhand's high nibble: its track-5 pattern from before a signature bake,
                                                  * with its bakes: the scene playing keeps its own, as its bakes; fix 1,
                                                  * review M-2) */
                        int q = mach_sig_pre(&pats.mach, w);
                        if (w != cs)
                            mach_sig_pre_put(&pats.mach, w, undo.u.a.mhand >> 4);
                        h |= q << 4;
                    }
#endif
                    undo.u.a.mhand = (uint8_t)h;
                }
            }
            for (int s = 0; s < MACH_NSC; s++)
                pats.mach.sc[s].used = (uint8_t)(s == cs ? now >> s & 1u : undo.u.a.mused >> s & 1u);
            undo.u.a.mused = now;
        }
#endif
        if (cue < NSCENE && (!pats.scene[cue].used   /* (the scene cued is undone: the cue is off, as act_clear_scene's, or */
#if MOD_SONG
                             || (cue_m && !mach_scene(&pats.mach, cue))   /* the song goes to an empty scene; up R1 fix) */
#endif
                             ))
            engine_scene(cur_scene(), SCENE_BAR);
        if (undo.n == 1) {                       /* the conductor's key and scale: the scene playing's, back */
            proj.trk[AUX_BRAIN].par[TP_E2] = pats.scene[cur_scene()].brain_key % 12u;
            proj.trk[AUX_BRAIN].par[TP_E3] = pats.scene[cur_scene()].brain_scale % NBS;
            apply_brain();
        }
        if (ui.name_slot > pats.song.len)
            ui.name_slot = pats.song.len;
        s_cat(t, undo.n == 1 ? "key and scale" : "song and scenes");   /* (n 1: page 1's key and scale, every scene's) */
        break;
    }
    }
    undo.redo = (uint8_t)!redo;
    undo.t = 0;
    mark_dirty();
    say(redo ? "REDO" : "UNDO", t);
}

/* -------------------------------------------------------- transport --- */
#define PLAY_TWICE_MS 400u
/* the count-in: REC's knobs; 0, 1 or 2 bars, or CIN_NOTE: the transport waits for the first note, which lands on step 1 */
static int count_in(void) { return proj.rsv[0] < NCIN ? proj.rsv[0] : 0; }
static void rec_begin(void)                      /* a take: one undo for it (and the punches close after it) */
{
    undo_pat(sel_trk(), cur_pat(sel_trk()), UNDO_REC_MS);
    seq_rec(&seq, !playing() && count_in() == CIN_NOTE ? 2 : 1);
}
static void rec_end(void)
{
    undo.t = plat_ms();
    seq_rec(&seq, 0);
}
static void rec_off(void)
{
    ui.rec_latched = 0;
    ui.rec_held = 0;
    if (seq.rec || seq.rec_wait)
        rec_end();
}
/* SEL's PLAY SONG while playing (A_PLAY_SONG): the song again from slot 1, as from a stop (owner, 2026-11-15). The stop is
 * asked for first and the start waits for it (song_top_poll: the next frame that finds the transport stopped): the
 * sequencer's stop pass ends what sounds (do_stop), and the start is then play_press's from a stop, its first slot's
 * sounds staged before it (snd_start). Bounded: SONG_TOP_MS without the stop (the interrupt not running), it is let go
 * (stopped). Any PLAY press in between is the user's own: the restart is dropped */
#define SONG_TOP_MS 100u
static uint8_t song_top;
static uint32_t song_top_t;
static void play_press(void)
{
    uint32_t now = plat_ms();
    int twice = now - ui.play_t < PLAY_TWICE_MS, rec_down = ui.btn >> B_REC & 1u;
    ui.play_t = now;
    song_top = 0;
    if (playing()) {
#if SIG_BUILT
        if (rec_down && bake_src_no(inst_trk())) {   /* (track 5 while a signature bake reads its pattern) */
            ui.btn_used |= 1u << B_REC;
            return;
        }
#endif
        if (rec_down) {                          /* REC + PLAY while playing: recording stays on */
            ui.rec_latched = 1;
            ui.btn_used |= 1u << B_REC;
            rec_begin();
            say("RECORDING", "latched");
            return;
        }
        engine_transport(0);
        rec_off();
        return;
    }
    if (ui.page == P_SONG) {
        if (!pats.song.len) {
            say_no("NO SONG", "white keys add scenes");
            return;
        }
        int from = ui.name_slot < pats.song.len ? ui.name_slot : 0;   /* from the slot picked (SLOT), else the first */
        seq.song_on = 1;
        seq.song_pos = (uint8_t)from;
        seq.song_rep = 0;
#if MOD_SONG
        snd_start(pats.song.slot[from].scene % NSCENE);   /* (its sounds staged first: they land in the start's pass) */
#endif
        engine_scene(pats.song.slot[from].scene % NSCENE, 0);
    } else if (!twice)
        seq.song_on = 0;
    if (rec_down) {                              /* REC + PLAY stopped: live recording from step 1, at once */
        ui.btn_used |= 1u << B_REC;
        ui.rec_armed = 0;
        ui.rec_latched = 1;
        seq.count_in = (uint8_t)(count_in() == CIN_NOTE ? 0 : count_in());
        rec_begin();
        if (count_in() == CIN_NOTE)
            say("RECORDING", "on the first note");
        else
            say(seq.count_in ? "COUNT-IN" : "RECORDING", seq.count_in ? "then recording" : "latched");
        engine_transport(3);
        return;
    }
    if (ui.rec_armed) {
        ui.rec_armed = 0;
        if (count_in()) {
            seq.count_in = (uint8_t)(count_in() == CIN_NOTE ? 0 : count_in());
            rec_begin();
            ui.rec_latched = 1;
        }
    }
    if ((ui.btn >> B_SEQ & 1u) && steps_page(ui.page) && is_seqt(sel_trk()) && ui.bar && !seq.rec && !seq.rec_wait) {
        char t[8];                               /* SEQ + PLAY: from the bar on screen (each track where it would be) */
        ui.btn_used |= 1u << B_SEQ;
        seq_start_at(&seq, sel_trk(), ui.bar * 16);
        num_s((uint32_t)ui.bar + 1u, t);
        say("PLAY FROM BAR", t);
        return;
    }
    engine_transport(3);                         /* from a stop, always from the top: every track's step 1 */
}
#define REC_TAP_MS 400u                          /* REC held longer (to see its knobs): not a tap */
static void rec_tap(void)                        /* REC released, unused, while stopped */
{
    if (plat_ms() - ui.btn_t[B_REC] >= REC_TAP_MS)
        return;
    if (playing())
        return;
    if (!ui.rec_armed && steps_locked(sel_trk())) {   /* a machine scene's track: no pattern to write (Task 14; U1 fix 1) */
        say_no("MACHINE SCENE", "bake to edit");
        return;
    }
    ui.rec_armed = (uint8_t)!ui.rec_armed;
    if (ui.rec_armed) {
        step_rec_start();
        say("STEP RECORD", "keys write steps");
    } else
        say("RECORD OFF", 0);
}
static void rec_down(void)                       /* REC pressed while playing: momentary recording */
{
    if (!playing())
        return;
    if (ui.rec_latched) {                        /* latched: a press turns it off */
        rec_off();
        say("RECORD OFF", 0);
        ui.btn_used |= 1u << B_REC;
        return;
    }
#if SIG_BUILT
    if (bake_src_no(inst_trk())) {               /* (track 5 while a signature bake reads its pattern: seq.c BAKE_SRC) */
        ui.btn_used |= 1u << B_REC;
        return;
    }
#endif
    ui.rec_held = 1;
    rec_begin();
    ui.btn_used |= 1u << B_REC;
}
static void rec_up(void)
{
    if (ui.rec_held && !ui.rec_latched)
        rec_end();
    ui.rec_held = 0;
}
/* REC held: the knobs are the record settings (turning one means the release does nothing else) */
static void rec_knob(int k, int32_t e)
{
    int trk = sel_trk();
    ui.btn_used |= 1u << B_REC;
    if (k == 0) {
        proj.metronome = (uint8_t)clampi(proj.metronome + e, 0, 2);
        engine_metronome(proj.metronome);
    } else if (k == 1)
        proj.rsv[0] = (uint8_t)clampi(count_in() + e, 0, NCIN - 1);
    else if (k == 2) {
        if (!is_seqt(trk))
            return;
#if SIG_BUILT
        if (bake_src_no(trk))                    /* (the pattern's QUANT: track 5 while a signature bake reads it) */
            return;
#endif
        tpat(trk)->quant = (uint8_t)clampi(tpat(trk)->quant + e, 0, 100);
    } else {
        proj.rsv[2] = (uint8_t)((proj.rsv[2] & ~1u) | (e > 0));   /* (bit 0; bit 1: SCENES_AT_END) */
        seq.rec_replace = (uint8_t)(proj.rsv[2] & 1u);
    }
    mark_dirty();
}

/* ------------------------------------------------------------ steps --- */
static void step_say(int s, int on)
{
    char t[24];
    num_s((uint32_t)s + 1u, s_cat(t, "step "));
    s_cat(t + s_len(t), on ? " on" : " off");
    if (ann_on()) {
        ann_say(t, 0, ANN_NOW);
        sp_said = 1;
    }
}
static void step_fresh_if_empty(step_t *st)      /* a step with no notes left forgets its length, nudge and comps */
{
    if (step_empty(st)) {
        memset(st, 0, sizeof *st);
        st->vel = 100;
    }
}
static void step_toggle(int i)
{
    int trk = sel_trk(), s = step_shown(i);
    step_t *st = &tpat(trk)->st[s];
    if (!is_seqt(trk))
        return;
    undo_keep();
    if (is_drum(trk)) {
        if (step_empty(st))                      /* (a step added back starts fresh: no length or comps of the one removed) */
            memset(st, 0, sizeof *st);
        kit_toggle(st, ui.dsound + 1);
        if (!kit_has(st, ui.dsound + 1))
            hit_sound_off(trk, cur_pat(trk), s, ui.dsound % NDRUM);
        step_fresh_if_empty(st);
        step_say(s, kit_has(st, ui.dsound + 1));
    } else if (step_empty(st)) {
        uint8_t one = 0;
        if (trk == AUX_PUNCH) {
            if (!ui.rem_fx) {
                say_no("NO EFFECT YET", "play a key on EDIT");
                return;
            }
            one = ui.rem_fx;
        } else if (pl_type(trk) == PL_RAND)
            one = ui.nrem ? ui.rem[0] : 60;      /* (a random slot's note only sets its register: the pitch is drawn) */
        if (one)
            step_set_notes(st, &one, 1, 100);
        else
            step_set_notes(st, ui.rem, ui.nrem ? ui.nrem : 1, 100);
        step_say(s, 1);
    } else {
        memset(st, 0, sizeof *st);
        st->vel = 100;
        step_say(s, 0);
    }
    if (s >= tpat(trk)->len)
        tpat(trk)->len = (uint8_t)(s + 1);
    mark_dirty();
}
static void step_length_to(int j)
{
    int trk = sel_trk(), s = step_shown(ui.held_first), e = step_shown(j);
    step_t *st = &tpat(trk)->st[s];
    char t[24];
    if (e <= s)
        return;
    undo_keep();
    st->len = (uint8_t)step_len_code((e - s + 1) * 4);
    ui.held_used = 1;
    num_s((uint32_t)(e - s + 1), s_cat(t, "to step "));
    say("LENGTH", t + 3);
    mark_dirty();
}
/* a jump's value turned: in the order to 1, 5 .. 61 (values 0..3, 10..21; only the beats the pattern has), then
 * forward, back, fwd/back, stay, align, random (4..9) */
static int jump_turn(int v, int d, int len)
{
    int beats = (len + 3) / 4, pos = v < 4 ? v : v >= 10 ? v - 6 : 16 + v - 4, n = pos;
    do
        n += d;
    while (n >= beats && n < 16 && n >= 0 && n <= 21);
    if (n < 0 || n > 21)
        return v;
    return n < 4 ? n : n < 16 ? n + 6 : n - 16 + 4;
}
/* a step held + ARP: its tricks on the knobs, on every step held: KNOB 1 / 3 the first / second trick (none, then
 * SC_*), KNOB 2 / 4 its value (0..8 = 1..9, 9 = random; the skips: their cycle 1..9 or random, in each of their
 * three modes). The interrupt reads comp then cval as two bytes: the kind goes off before its value changes and on
 * after, so it never pairs a kind with another's value */
static void hit_said(int r)                      /* hit_put's refusal, said */
{
    if (r == HIT_NO_LANE)
        say_no("NO LANE LEFT", "clear locks first");
    else if (r == HIT_NO_ROOM)
        say_no("NO ROOM", "too many different hits");
}
/* (on a kit step with the sound shown: that sound's tricks, its own; a step without it keeps its own) */
static void trick_knob(int k, int32_t e)
{
    int trk = sel_trk(), d = e > 0 ? 1 : -1, r = HIT_OK;
    undo_keep();
    for (int i = 0; i < 16; i++)
        if (ui.held >> i & 1u) {
            int sh = step_shown(i), mine = hit_edits(trk, sh);
            step_t *st = &tpat(trk)->st[sh];
            hit_t h;
            uint8_t *kind, *val;
            int c;
            if (is_drum(trk) && !mine && !step_empty(st))
                continue;
            if (mine)
                hit_get(trk, cur_pat(trk), sh, ui.dsound % NDRUM, &h);
            kind = mine ? (k < 2 ? &h.comp : &h.comp2) : k < 2 ? &st->comp : &st->comp2;
            val = mine ? (k < 2 ? &h.cval : &h.cval2) : k < 2 ? &st->cval : &st->cval2;
            c = *kind;
            if (!(k & 1)) {
                int n = clampi(c + d, SC_NONE, NSC - 1);
                if (n == c)
                    continue;
                *kind = SC_NONE;
                *val = n ? SC_DEFAULT[n] : 0;
                *kind = (uint8_t)n;
            } else if (sc_is_skip(c)) {         /* the cycle and its mode as one turn: 1..9, random, in each mode */
                int pos = clampi((int)SK_MODE(*val) * 10 + (int)SK_N(*val) + d, 0, 29);
                uint8_t v = SK_VAL((uint32_t)(pos % 10), (uint32_t)(pos / 10));
                *kind = SC_NONE;
                *val = v;
                *kind = (uint8_t)c;
            } else if (c == SC_JUMP) {           /* the beats the pattern has (to 1, 5 ..), then the moves */
                int v = jump_turn(*val, d, tpat(trk)->len);
                *kind = SC_NONE;
                *val = (uint8_t)v;
                *kind = (uint8_t)c;
            } else if (c) {
                uint8_t v = (uint8_t)clampi(*val + d, 0, 9);
                *kind = SC_NONE;
                *val = v;
                *kind = (uint8_t)c;
            } else
                continue;
            if (mine && r == HIT_OK)
                r = hit_put(trk, cur_pat(trk), sh, ui.dsound % NDRUM, &h);
        }
    ui.held_used = 1;
    touch(k);
    hit_said(r);
    mark_dirty();
}
/* KNOB 4 on a held step: its pitch. A synth step's notes move together by semitones (a chord keeps its shape, and
 * stops at the keyboard's ends); a drum step's hits play e semitones further from their keys' pitch (LANE_TUNE: the
 * step's note, apart from the key's own pitch and its locks) */
static void step_pitch(int trk, int s, int e)
{
    step_t *st = &tpat(trk)->st[s];
    if (is_drum(trk)) {
        int pt = cur_pat(trk), ln = lane_find(pats.lane, trk, pt, LANE_TUNE), v;
        if (ln < 0)
            ln = lane_alloc(pats.lane, trk, pt, LANE_TUNE);
        if (ln < 0) {
            say_no("NO LANE LEFT", "clear locks first");
            return;
        }
        v = pats.lane[ln].val[s] == LOCK_NONE ? TUNE_0 : pats.lane[ln].val[s];
        v = clampi(v + e, TUNE_0 - TUNE_MAX, TUNE_0 + TUNE_MAX);
        pats.lane[ln].val[s] = (uint8_t)(v == TUNE_0 ? LOCK_NONE : v);
        return;
    }
    for (int i = 0; i < SN; i++)
        if (st->note[i] && (st->note[i] + e < 1 || st->note[i] + e > 127))
            return;
    for (int i = 0; i < SN; i++)
        if (st->note[i])
            st->note[i] = (uint8_t)(st->note[i] + e);
}
/* KNOB 1 on a held kit step: the velocity of the sound shown (ui.dsound). With other sounds on the step its own (a
 * LANE_VEL0 lane, only while it differs from the step's), alone (or not on the step) the step's */
static void kit_vel(int trk, int s, int e)
{
    step_t *st = &tpat(trk)->st[s];
    int snd = ui.dsound % NDRUM, pt = cur_pat(trk), ln = lane_find(pats.lane, trk, pt, (int)(LANE_VEL0 + (unsigned)snd));
    int own = ln >= 0 ? pats.lane[ln].val[s] : LOCK_NONE, v;
    if (!kit_has(st, snd + 1) || __builtin_popcount(kit_mask(st)) < 2) {
        st->vel = (uint8_t)clampi((own != LOCK_NONE ? own : st->vel) + e, 1, 127);
        if (ln >= 0)
            pats.lane[ln].val[s] = LOCK_NONE;
        return;
    }
    v = clampi((own != LOCK_NONE ? own : st->vel) + e, 1, 127);
    if (v == st->vel) {
        if (ln >= 0)
            pats.lane[ln].val[s] = LOCK_NONE;
        return;
    }
    if (ln < 0)
        ln = lane_alloc(pats.lane, trk, pt, (int)(LANE_VEL0 + (unsigned)snd));
    if (ln < 0) {
        say_no("NO LANE LEFT", "clear locks first");
        return;
    }
    pats.lane[ln].val[s] = (uint8_t)v;
}
static void step_knob(int k, int32_t e)          /* k 4: the nudge (OCT-/OCT+) */
{
    int trk = sel_trk(), r = HIT_OK;
    undo_keep();
    for (int i = 0; i < 16; i++)
        if (ui.held >> i & 1u) {
            step_t *st = &tpat(trk)->st[step_shown(i)];
            if (k == 0 && is_drum(trk))
                kit_vel(trk, step_shown(i), (int)e);
            else if (k == 0)
                st->vel = (uint8_t)clampi(st->vel + e, 1, 127);
            else if (k == 1)
                st->len = (uint8_t)clampi(st->len + e, 0, step_len_code(tpat(trk)->len * 4));   /* (the pattern's
                                                                                                * length at most) */
            else if (k == 2) {                   /* the chance: a kit's sound shown's own (hit_edits) */
                int sh = step_shown(i), mine = hit_edits(trk, sh), c;
                hit_t h;
                if (is_drum(trk) && !mine && !step_empty(st))
                    continue;
                if (mine)
                    hit_get(trk, cur_pat(trk), sh, ui.dsound % NDRUM, &h);
                c = mine ? h.cond : st->cond;
                c = c < COND_AB ? c + (int)e : COND_AB + clampi(c - COND_AB + (int)e, -1, COND_NAB);
                if (c < 0)
                    c = 0;
                if (c >= 100 && c < COND_AB)
                    c = COND_AB;
                if (c == COND_AB - 1 && e < 0)
                    c = 99;
                if (c >= COND_AB + COND_NAB)
                    c = COND_AB + COND_NAB - 1;
                if (!mine)
                    st->cond = (uint8_t)c;
                else if (r == HIT_OK) {
                    h.cond = (uint8_t)c;
                    r = hit_put(trk, cur_pat(trk), sh, ui.dsound % NDRUM, &h);
                }
            } else if (k == 3)
                step_pitch(trk, step_shown(i), (int)e);
            else
                st->nudge = (int8_t)clampi(st->nudge + e, -12, 12);
        }
    ui.held_used = 1;
    if (k < 4)
        touch(k);
    hit_said(r);
    mark_dirty();
}
static void step_nudge(int d)                    /* a step held + OCT-/OCT+ */
{
    char t[8], *e = t;
    step_knob(4, d);
    {
        const step_t *st = &tpat(sel_trk())->st[step_shown(ui.held_first)];
        if (st->nudge > 0)
            e = s_cat(e, "+");
        num_i(st->nudge, e);
    }
    say("NUDGE", t);
}
static void lock_knob(int k, int32_t e)
{
    int trk = sel_trk(), pt = cur_pat(trk), p = tp_page_param(ui.lockpg - 1, k, trk), ln;
    const tp_info_t *in;
    if (p < 0)
        return;
    in = tp_info_par(p, proj.trk[trk].par);
    undo_keep();
    ln = lane_find(pats.lane, trk, pt, p);
    if (ln < 0)
        ln = lane_alloc(pats.lane, trk, pt, p);
    if (ln < 0) {
        say_no("NO LANE LEFT", "clear locks first");
        return;
    }
    for (int i = 0; i < 16; i++)
        if (ui.held >> i & 1u) {
            int s = step_shown(i), v = pats.lane[ln].val[s];
            if (is_drum(trk) && !steps_page(ui.page)) {   /* (a kit's EDIT pages: the key shown put on the step) */
                step_t *st = &tpat(trk)->st[s];
                if (!kit_has(st, ui.dsound + 1)) {
                    if (step_empty(st))
                        memset(st, 0, sizeof *st);
                    kit_toggle(st, ui.dsound + 1);
                }
            }
            if (v == LOCK_NONE)
                v = proj.trk[trk].par[p];
            pats.lane[ln].val[s] = (uint8_t)tp_skip(p, v, smp_pass(in, clampi(knob_to(in, v, e), in->lo, in->hi), v));   /* (the
                                                  * cut ring: synth.h tp_skip) */
        }
    ui.held_used = 1;
    touch(k);
    mark_dirty();
}
static void step_clear_locks_held(void)
{
    int trk = sel_trk(), pt = cur_pat(trk);
    undo_keep();
    for (int i = 0; i < 16; i++)
        if (ui.held >> i & 1u)
            step_clear_locks(pats.lane, trk, pt, step_shown(i));
    ui.held_used = 1;
    say("LOCKS CLEARED", 0);
    mark_dirty();
}
/* step record: the cursor starts after the pattern's last written step (step 1 if it is empty or full) */
static void step_rec_start(void)
{
    int trk = sel_trk(), last = -1;
    const tpat_t *tp;
    ui.cursor = 0;
    ui.srec_down = 0;
    if (!is_seqt(trk))
        return;
    tp = tpat(trk);
    for (int i = 0; i < tp->len; i++)
        if (!step_empty(&tp->st[i]))
            last = i;
    if (last >= 0 && last < tp->len - 1)
        ui.cursor = (uint8_t)(last + 1);
    ui.bar = (uint8_t)(ui.cursor / 16);
}
/* a key while step record is armed: the first of a chord replaces the cursor step (a drum track adds its sound),
 * the others held with it join the same step; v is what the step holds (a note, a sound, an effect + 1, a
 * segment + 1) */
static void step_rec_key(int v)
{
    int trk = sel_trk();
    step_t *st;
    if (!is_seqt(trk) || v <= 0 || v > 255)
        return;
    if (steps_locked(trk)) {                          /* armed, then a machine scene's track (any page): no pattern to
                                                       * write (Task 14; U1 fix 1) */
        say_no("MACHINE SCENE", "bake to edit");
        return;
    }
    if (ui.cursor >= tpat(trk)->len)
        ui.cursor = 0;
    st = &tpat(trk)->st[ui.cursor];
    undo_keep();
    if (!ui.srec_down && !is_drum(trk)) {
        memset(st, 0, sizeof *st);                    /* (the step's components and locks go with it: a new note) */
        st->vel = 100;
    }
    if (is_drum(trk)) {
        if (kit_add(st, v))                           /* (a sound new on the step: none of an old one's settings) */
            hit_sound_off(trk, cur_pat(trk), ui.cursor, v - 1);
        if (!st->vel)
            st->vel = 100;
    } else {
        int has = 0, k;
        for (k = 0; k < SN; k++)
            has |= st->note[k] == v;
        for (k = 0; !has && k < SN; k++)
            if (!st->note[k]) {
                st->note[k] = (uint8_t)v;
                break;
            }
        if (!st->vel)
            st->vel = 100;
    }
    ui.srec_down++;
    mark_dirty();
}
static void step_rec_move(int d)                  /* the cursor a step on (a rest, or the chord written) or back */
{
    int trk = sel_trk(), len;
    char t[16];
    if (!is_seqt(trk))
        return;
    len = tpat(trk)->len ? tpat(trk)->len : 1;
    ui.cursor = (uint8_t)((ui.cursor + d + len) % len);
    ui.bar = (uint8_t)(ui.cursor / 16);
    if (ann_on()) {
        num_s((uint32_t)ui.cursor + 1u, s_cat(t, "step "));
        ann_later(t, 0, 150u, plat_ms());
    }
}
static void step_rec_clear(void)                  /* REC held + OCT: the cursor's step emptied (a kit's: its sounds' own
                                                  * settings too), as a key's first note empties it (upstream 60ef245) */
{
    int trk = sel_trk();
    step_t *st;
    if (!is_seqt(trk))
        return;
    if (ui.cursor >= tpat(trk)->len)
        ui.cursor = 0;
    st = &tpat(trk)->st[ui.cursor];
    undo_keep();
    if (is_drum(trk))
        for (int k = 0; k < NDRUM; k++)
            if (kit_has(st, k + 1))
                hit_sound_off(trk, cur_pat(trk), ui.cursor, k);
    memset(st, 0, sizeof *st);
    st->vel = 100;
    mark_dirty();
}
static void step_rec_key_up(void)
{
    if (ui.srec_down && !--ui.srec_down)
        step_rec_move(1);
}
/* chord mode (a step held, SEQ tapped to turn it on): the keys write the chord onto chord_held's steps instead
 * of playing or picking a step (a drum track already toggles its sounds with the held step's black keys: this
 * is melodic tracks only) - on, even past the step's own release, until SEQ turns it off. A fresh group of keys
 * (none of this chord's still down) replaces the notes the steps held (not their length, tricks, nudge or
 * locks: this edits an existing step, unlike step record's brand-new one); held together, they all land on it */
static void step_chord_key(int v)
{
    int trk = sel_trk();
    if (!is_seqt(trk) || is_drum(trk) || v <= 0 || v > 127)
        return;
    undo_pat(trk, ui.chord_pat % NPATT, UNDO_RUN_MS);
    for (int i = 0; i < 16; i++)
        if (ui.chord_held >> i & 1u) {
            step_t *st = chord_step(trk, i);
            int has = 0, k;
            if (!ui.chord_down)
                memset(st->note, 0, sizeof st->note);
            if (!st->vel)
                st->vel = 100;
            for (k = 0; k < SN; k++)
                has |= st->note[k] == v;
            for (k = 0; !has && k < SN; k++)
                if (!st->note[k]) {
                    st->note[k] = (uint8_t)v;
                    break;
                }
        }
    ui.chord_down++;
    ui.held_used = 1;
    mark_dirty();
}
static void step_chord_key_up(void)
{
    if (ui.chord_down)
        ui.chord_down--;
}

/* the random pool picker's key: a pitch class of the current pattern's pool (pattern.h LANE_POOL) */
static void pool_toggle(int trk, int pat, int pc)
{
    uint16_t m;
    if (!is_seqt(trk) || is_drum(trk))
        return;
    m = lane_pool_get(pats.lane, trk, pat) ^ (uint16_t)(1u << pc);
    undo_pat(trk, pat, UNDO_RUN_MS);
    if (lane_pool_set(pats.lane, trk, pat, m) < 0)
        say_no("NO LANE LEFT", "clear locks first");
    else
        mark_dirty();
}

/* ------------------------------------------------------------- keys --- */
static void chord_add(int note)
{
    for (int i = 0; i < ui.nchord; i++)
        if (ui.chord[i] == note)
            return;
    if (ui.nchord < 8)
        ui.chord[ui.nchord++] = (uint8_t)note;
}
static void chord_remember(int note)   /* the key's note into the chord down, and the chord is what a step writes next */
{
    chord_add(note);
    for (int i = 0; i < SN && i < ui.nchord; i++)
        ui.rem[i] = ui.chord[i];
    ui.nrem = (uint8_t)(ui.nchord > SN ? SN : ui.nchord);
}
static void chord_del(int note)
{
    for (int i = 0; i < ui.nchord; i++)
        if (ui.chord[i] == note) {
            for (int j = i; j + 1 < ui.nchord; j++)
                ui.chord[j] = ui.chord[j + 1];
            ui.nchord--;
            return;
        }
}
/* a punch-in key: on the PUNCH track's page the octave's group; from an instrument track (HOME + key) the lower
 * octave aims at the selected track, the upper at its group */
static void punch_key(int k, int on)
{
    int fx = punch_of_key(k), trk = sel_trk(), target = -1, glob = trk == AUX_PUNCH || ui.page == P_THROWS;
    int latch = proj.trk[AUX_PUNCH].par[TP_E1] && glob;
    if (fx < 0)
        return;
    if (!glob) {
        if (k < 12)
            target = trk;
        else
            fx = (fx & 15) + (punch_group_of(&seq, trk) ? PX_MEL : 0);
    }
    if (on && glob)
        ui.rem_fx = (uint8_t)(fx + 1);
    if (latch) {
        if (!on)
            return;
        if (ui.punch_latched >> fx & 1u) {
            ui.punch_latched &= ~(1u << fx);
            engine_punch(fx, 0, -1);
        } else {
            ui.punch_latched |= 1u << fx;
            engine_punch(fx, 1, -1);
        }
        return;
    }
    engine_punch(fx, on, target);
}
/* a song slot inserted at (added) or deleted from AT while the song plays: the slot playing keeps playing (a deleted
 * one: the slot now in its place comes at the bar line, for all its bars; bar_end stays put while song_rep > 1) */
static void song_edited(int at, int added)
{
    const song_t *sg = &pats.song;
    if (!seq.song_on || !playing())
        return;
    if (added ? at <= seq.song_pos : at < seq.song_pos)
        seq.song_pos = (uint8_t)(seq.song_pos + (added ? 1 : -1));
    else if (!added && at == seq.song_pos && at < sg->len)
        seq.song_rep = (uint8_t)((sg->slot[at].rep ? sg->slot[at].rep : 1) + 1);
}
#if MOD_SONG
/* ---- a machine scene's style: its sounds and players (song machine plan Task 8; seq/style.h, tools/styles.py) ----
 * A style gives track 1 its kit (the twin with the synthesized hats where the resource region's 909 cymbals are missing:
 * d909_res_ok), tracks 2-4 the bass, chords and lead presets of the scene's family (its own where it has them, else the
 * style's), and the players Groove, Bass, Chords and the lead by its role (the arp, the one lead that follows the chords,
 * ruling 4; none: off). The family is the one the Groove player plays: style_family over the exact triple (the scene's
 * pin, track 1's seed, the tempo times track 1's speed). A part's sound is the member of the family's pool (its own, else
 * the style's) track 1's seed picks (spec S18, Task 16p: style_pool_pick; the family's seed, so drums and sounds change
 * together): a new scene or a reroll can give another */
#if MOD_FUGUE
static int sty_bpm(const mach_sc_t *c)               /* (a fugue track 1's speed byte is its BUSY: 1x, mach.h mach_t1_speed) */
{
    return (int)proj.tempo_x10 / 10 * mach_speed_q2(c->trk[0].pl == MACH_PL_FUGUE ? MACH_SPEED_DEF : mach_spd(&c->trk[0])) / 4;
}
#else
static int sty_bpm(const mach_sc_t *c) { return (int)proj.tempo_x10 / 10 * mach_speed_q2(mach_spd(&c->trk[0])) / 4; }
#endif
static int sty_fam_of(int sc, const style_t *st)
{
    const mach_sc_t *c = &pats.mach.sc[sc];
    return style_family(st, c->fam, c->trk[0].seed, sty_bpm(c));
}
/* the sound style st gives track t in family fam for track 1's seed: the kit (track 1), else the pool's pick */
static void sty_sound(const style_t *st, int fam, int t, uint16_t seed, uint8_t *eng, uint16_t *snd)
{
    if (t == 0) {
        *eng = EG_DRUMLINE;
        *snd = snd_ref_factory(kit_name(d909_res_ok() ? st->kit : st->kit_nores));
    } else {
        const sty_pool_t *p = style_pool(st, fam, t - 1);
        int i = p->snd[style_pool_pick(p, t - 1, seed)];
        *eng = PRESETS[i].par[TP_ENGINE];
        *snd = snd_ref_factory(PRESETS[i].name);
    }
}
static int sty_player(const style_t *st, int fam, int t)  /* ... its player */
{
    static const uint8_t PL[MACH_NTRK - 1] = {MACH_PL_GROOVE, MACH_PL_BASS, MACH_PL_CHORDS};
    int role = st->fam[fam].lead != STY_NONE ? st->fam[fam].lead : st->ld.role;
    return t < MACH_NTRK - 1 ? PL[t] : role == SLR_NONE ? MACH_PL_OFF : MACH_PL_ARP;
}
/* track t of machine scene sc holds a sound style st gives it (any member of its pools for that track, or its kit either
 * way: Task 16p): the style's, not one chosen on page 2. A track picked there (seq/mach.h mach_hand: page 2's sound knob,
 * even onto a member of the pools; fix 1, spec S18) holds none */
static int sty_holds_snd(int sc, const style_t *st, int t, const mach_trk_t *m)
{
    int i;
    if (mach_hand(&pats.mach, sc, t))
        return 0;
#if FUG_MODE
    if (fug_voice(sc, t))                        /* (fugue Task 9b, the pool guard: a fugue voice's sound is its consort
                                                  * sound or a page-2 pick, never a style's, though it be a pool member:
                                                  * no reroll, load, family follow or style change takes it; fix 1 M2:
                                                  * keyed on the scene, so a dropped voice keeps it too) */
        return 0;
#endif
    if (t == 0)
        return m->eng == EG_DRUMLINE && (m->snd == snd_ref_factory(kit_name(st->kit)) ||
                                         m->snd == snd_ref_factory(kit_name(st->kit_nores)));
    i = m->snd && m->snd < SND_USER ? ui_snd_find(m->eng, m->snd) : -1;
    return i >= 0 && i < NPRESETS && m->eng == PRESETS[i].par[TP_ENGINE] && sty_member(st, t, i) >= 0;
}
static int sty_holds_pl(const style_t *st, int t, const mach_trk_t *m)   /* ... a player it gives it */
{
    for (int f = 0; f < st->nfam; f++)
        if (m->pl == sty_player(st, f, t))
            return 1;
    return 0;
}
/* machine scene sc gets style `style` (page 1's ALGO; from < 0: a scene made from the defaults, every track taking it):
 * each track's sound and player that still hold the previous style's (from's) take the new style's; a sound or a player
 * chosen on page 2 stays. A baked track keeps its player (the bake's; an un-bake goes back to it). The sounds land at the
 * scene's bar line (snd_poll). The caller writes the style byte and the undo stage (ALGO: one U_MACH whole-scene stage a
 * run of turns) */
static void style_apply(int sc, int from, int style)
{
    mach_sc_t *c;
    const style_t *st, *old;
    int fam;
    if (!mach_scene(&pats.mach, sc) || style < 0 || style >= NSTYLE)
        return;
    c = &pats.mach.sc[sc];
    st = &STYLE[style];
    old = from >= 0 && from < NSTYLE ? &STYLE[from] : 0;
    fam = sty_fam_of(sc, st);
    for (int t = 0; t < MACH_NTRK; t++) {
        mach_trk_t *m = &c->trk[t];
        int was = sc == cur_scene() ? pl_type(t) : 0;
        if (!old || sty_holds_snd(sc, old, t, m)) {
            uint8_t e;
            uint16_t r;
            sty_sound(st, fam, t, c->trk[0].seed, &e, &r);
            m->eng = e;
            m->snd = r;
            mach_hand_set(&pats.mach, sc, t, 0); /* (the style's now: a scene from the defaults takes every track's) */
        }
        if (!mach_baked(sc, t) && (!old || sty_holds_pl(old, t, m)))
            m->pl = (uint8_t)sty_player(st, fam, t);   /* (one byte: the sequencer reads it at use) */
        if (sc == cur_scene()) {
            player_knobs_follow(t, was);
            snd_mix_check(t);                    /* (the same preset at another style's volume: staged again) */
        }
    }
    sty_key[sc].on = 0;                          /* (style_sounds_follow: from the next triple seen) */
}
/* the scene's family may have changed (its triple: a tempo, a speed, a seed, a pin; or, S16, high entropy's excursion to
 * another family at a phrase: song.h sg_phrase_family): the tracks whose sounds still hold the style's take the sounds
 * of family fam (-1: the triple's, style_family) (a page-2 choice stays; the players stay). Keyed on the exact triple,
 * the style and the family given: the same as last time does nothing. 1: it looked again. The Groove player (Task 10)
 * asks for it when its effective family changes (the host's "stylefollow" until then) */
static int style_sounds_follow_fam(int sc, int fam)
{
    mach_sc_t *c;
    const style_t *st;
    int bpm;
    if (!mach_scene(&pats.mach, sc))
        return 0;
    c = &pats.mach.sc[sc];
    st = &STYLE[c->style % NSTYLE];
    bpm = sty_bpm(c);
    if (fam < 0 || fam >= st->nfam || fam >= STY_NFAM)
        fam = sty_fam_of(sc, st);
    if (sty_key[sc].on && sty_key[sc].pin == c->fam && sty_key[sc].seed == c->trk[0].seed && sty_key[sc].bpm == bpm &&
        sty_key[sc].style == c->style && sty_key[sc].fam == fam)
        return 0;
    sty_key[sc].on = 1;
    sty_key[sc].pin = c->fam;
    sty_key[sc].style = c->style;
    sty_key[sc].seed = c->trk[0].seed;
    sty_key[sc].bpm = (uint16_t)bpm;
    sty_key[sc].fam = (uint8_t)fam;
    for (int t = 1; t < MACH_NTRK; t++) {        /* (the kit no family changes: the style's, or its twin, which the byte
                                                  * keeps and snd_ref chooses at the stage; Task 10 fix 1. So a load's
                                                  * follow, fix 1, leaves it as saved) */
        mach_trk_t *m = &c->trk[t];
        if (sty_holds_snd(sc, st, t, m)) {    /* (never a hand pick: its bit is clear where this writes) */
            uint8_t e;
            uint16_t r;
            sty_sound(st, fam, t, c->trk[0].seed, &e, &r);
            m->eng = e;
            m->snd = r;
        }
    }
    return 1;
}
static int style_sounds_follow(int sc) { return style_sounds_follow_fam(sc, -1); }   /* (the triple's family) */
/* track 1's seed changed (a reroll, the seed knob, a seeds stage's undo): the pools' picks follow it (spec S18, Task 16p).
 * While the scene plays, in the family its sounds follow now (the Groove's last post: an excursion's family stays the
 * drums' until the Groove posts another at its phrase line, which follows again, with the new seed); else the triple's */
static int style_sounds_reseed(int sc)
{
    return style_sounds_follow_fam(sc, seq.playing && sc == cur_scene() && sty_key[sc].on ? sty_key[sc].fam : -1);
}
#if SONG_LIVE
/* the Groove's family post (seq.h grv_post: a machine scene's track 1 changed family, a phrase's or the tempo's), every
 * frame: the scene's sounds follow it (keyed: the same family again does nothing) */
static uint32_t grv_seen;
static void grv_poll(void)
{
    uint32_t p = seq.grv_post;
    if (p == grv_seen)
        return;
    grv_seen = p;
    if ((p & 0xFFu) && (p & 0xFFu) <= MACH_NSC)
        style_sounds_follow_fam((int)(p & 0xFFu) - 1, (int)(p >> 8 & 0xFFu) - 1);
}
#endif
#endif
/* a scene: stopped, at once; playing, cued (SCENE_BAR / SCENE_END; the scene playing while another waits:
 * the cue is off) */
/* a new scene n from the one playing, one undo stage (a white key's, a black key's): the LOOM-8 scene copied where it is
 * unused, then a machine scene's settings: mach (a black key) a machine scene from the playing one's with fresh seeds
 * (mach_scene_new), else a copy (it sounds the same) */
static void scene_new(int n, int mach)
{
    int cur = cur_scene();
    char t[8];
    undo_arr();
    if (!pats.scene[n].used) {
        pats.scene[n] = pats.scene[cur];
        pats.scene[n].used = 1;
#if MOD_SONG
        if (!mach)
            mach_scene_copy(&pats.mach, n, cur);
#endif
    }
#if MOD_SONG
    if (mach) {
        int from = mach_scene(&pats.mach, cur) ? cur : -1;
        mach_scene_new(&pats.mach, n, from, plat_ms() * 2654435761u + ui.frame);
        if (from < 0)                            /* (the defaults: hip hop's sounds and players) */
            style_apply(n, -1, pats.mach.sc[n].style);
    }
    if (n < MACH_NSC)                            /* (a copy too, fresh seeds or not: its family follows on the first look) */
        sty_key[n].on = 0;
#if SONG_LIVE                                    /* (a black key's new scene needs a machine mode: none while the song
                                                  * machine is held back, so the follows and re-picks are its builds' alone) */
    if (mach)                                    /* (its fresh seeds' sounds at once, staged for its line: Task 16p) */
        style_sounds_follow(n);
#endif
#endif
    mark_dirty();
    num_s((uint32_t)n + 1u, s_cat(t, "S"));
#if FUG_MODE
    if (mach && mach_entry_dev(&pats.mach.sc[n]) && mode_now() == MODE_FUGUE) {   /* (fugue Task 12: a black key's new
                                                  * scene keeps the theme and opens with the development's episode) */
        char h[12];
        s_cat(s_cat(h, "NEW "), t);
        say(h, "episode");
        return;
    }
#endif
    say("NEW", t);
}
static void scene_go(int n, int when)
{
    if (!pats.scene[n].used)
        scene_new(n, 0);
    engine_scene(n, playing() ? when : SCENE_NOW);
    proj.scene = (uint8_t)n;
}
static int scene_aim(void) { return seq.cue < NSCENE ? seq.cue : cur_scene(); }   /* the knob steps from the cue */
static int scene_next(int d)                     /* PRESETS (HOME held anywhere, Arrange alone): the next scene in use
                                                  * from the cue, round; it makes none (a white key does: #28) */
{
    int n = scene_aim();
    for (int i = 0; i < NSCENE; i++) {
        n = ((n + d) % NSCENE + NSCENE) % NSCENE;
        if (pats.scene[n].used)
            break;
    }
    return n;
}
static void scene_key(int k, int w, int when)    /* a white key on Arrange; again while its scene waits: now */
{
    char t[8];
    ui.kmode[k] = KM_SCENE;
    ui.knote[k] = (uint8_t)w;
    ui.scene_from = (uint8_t)cur_scene();        /* (a long hold asks to clear it: scene_hold) */
    ui.scene_made = (uint8_t)!pats.scene[w].used;
    if (playing() && seq.cue == w && w != cur_scene())
        when = SCENE_NOW;
    else if (playing() && w != cur_scene()) {
        num_s((uint32_t)w + 1u, s_cat(t, "S"));
        sp_msg(t, when == SCENE_END ? "at the end" : "next bar", 0);
    }
    scene_go(w, when);
}
/* a scene's key held to clear it: what its press did is taken back first, so the scene playing stays while LOOM-8
 * asks (a cue withdrawn; a scene the press made, a copy, empty again and the one before it back). 1: nothing to ask */
static int scene_hold(int w)
{
    int from = ui.scene_from;
    char t[8];
    if (seq.cue == w)
        engine_scene(cur_scene(), SCENE_BAR);    /* (the scene playing again: the cue is off) */
    if (!ui.scene_made)
        return 0;
    if (cur_scene() == w && from < NSCENE && from != w) {
        engine_scene(from, SCENE_NOW);           /* (a copy of it: nothing changes to the ear) */
        proj.scene = (uint8_t)from;
    }
    pats.scene[w].used = 0;
    num_s((uint32_t)w + 1u, s_cat(t, "S"));
    say("EMPTY", t);
    return 1;
}
#if MOD_SONG
/* a black key on HOME's pages in a machine mode (spec S2, section 3 "Scenes"): machine scene b (0-10). Not one yet: made
 * from the scene playing (its settings, fresh seeds: mach_scene_new; the LOOM-8 scene from it too if unused), one undo
 * stage. Then cued to the next bar line ("next" on page 2's strip), or at once when stopped; its own key while it waits
 * changes nothing (the bar line takes it) */
static void mach_scene_key(int k, int b)
{
    int cur = cur_scene();
    char t[8];
    ui.kmode[k] = KM_IDLE;
    num_s((uint32_t)b + 1u, s_cat(t, "S"));
    if (!mach_scene(&pats.mach, b))
        scene_new(b, 1);
    else if (playing() && b != cur)
        sp_msg(t, "next bar", 0);
    engine_scene(b, playing() ? SCENE_BAR : SCENE_NOW);
    proj.scene = (uint8_t)b;
}
#endif
static void track_select(int t)
{
    t = (t % NALLTRK + NALLTRK) % NALLTRK;
    if (t == AUX_WEAVE)                          /* (the WEAVE track: stubbed since 2026-11-04, never selected) */
        t = 0;
    if (t == sel_trk())
        return;
    engine_keys_off(sel_trk());
    ui.nchord = 0;
    ui.held = 0;
    ui.trickpg = 0;
    ui.lockpg = 0;
    ui.chordmode = 0;
    proj.trk_sel = (uint8_t)t;
    if (!is_aux(t))
        ui.last_inst = (uint8_t)t;
    {                                            /* a track with fewer pages: back to the button's first */
        int g = page_group(ui.page);
        if (PAGE_BTN[g].btn == B_ARP && is_aux(t))   /* (the conductor, the throws: no Players group, their EDIT) */
            ui.page = P_ENGINE;
        else if (grp_index(ui.page) < 0)
            ui.page = (uint8_t)grp_page(g, 0);
    }
    ui.touched = -1;
    if (is_seqt(t) && ui.bar * 16 >= tpat(t)->len)  /* the bar shown inside the new track's pattern (its last): one
                                                 * past its end wrote steps there and made it longer, unasked (upstream
                                                 * 7575d0a: a tester's T2 grew from T1's bar 2, 2026-12-04) */
        ui.bar = (uint8_t)((tpat(t)->len - 1) / 16);
    if (ui.rec_armed)
        step_rec_start();
    if (ui.dsound >= DL_NSOUND)
        ui.dsound = 0;
}
/* ALGORITHM (and PRESETS on Mix) through the tracks the page has: Mix its strips (T1-T8, FX I, FX II), every other
 * page the tracks that play (T1-T8, the conductor, the throws; the WEAVE track is gone since 2026-11-04) */
static void track_step(int e)
{
    static const uint8_t MIXT[10] = {0, 1, 2, 3, 4, 5, 6, 7, AUX_FX1, AUX_FX2};
    static const uint8_t SEQT[10] = {0, 1, 2, 3, 4, 5, 6, 7, AUX_BRAIN, AUX_PUNCH};
    const uint8_t *L = ui.page == P_MIX ? MIXT : SEQT;
    int N = 10, cur = sel_trk(), i, d = e > 0 ? 1 : -1, n = e > 0 ? e : -e;
    for (i = 0; i < N && L[i] != cur; i++)
        ;
    if (i == N) {                                /* (not in the list: from where it would sit) */
        for (i = 0; i < N && L[i] < cur; i++)
            ;
        if (d > 0)
            n--;
    }
    i = ((i + d * n) % N + N) % N;
    track_select(L[i]);
}
static void solo_begin(int trk)                  /* a track joins the solo (the first: the mutes kept to go back to) */
{
    if (!ui.solo)
        ui.solo_mute = seq.mute;
    ui.solo |= (uint16_t)(1u << trk);
    seq.mute = (uint16_t)(((1u << NSEQT) - 1u) & ~ui.solo);
}
static void solo_end(void)
{
    ui.solo_lat = 0;
    if (!ui.solo)
        return;
    seq.mute = ui.solo_mute;
    ui.solo = 0;
}
#define SOLO_TWICE_MS 350u                       /* Mix: a track's key pressed again this soon after a tap: a double tap */
/* the keys as a keyboard for the selected track (the play pages; Steps with SEQ held or while recording): they
 * play it and set what a step press writes; step record writes the cursor step */
/* a sound page's own button held on its pages (EDIT on Engine...): the keys play, and ALGORITHM turns EDIT's engine */
static int page_btn_held(int b)
{
    return (ui.btn >> b & 1u) && PAGE_BTN[page_group(ui.page)].btn == b;
}
static void keyboard_down(int k)
{
    int trk = sel_trk(), b = ordinal(BLACK_K, 11, k), srec = ui.rec_armed && !playing();
    if (trk == AUX_BRAIN) {
        ui.kmode[k] = KM_BRAIN;
        ui.knote[k] = (uint8_t)key_note(k);
        engine_brain_key(key_note(k), 1);
        chord_remember(key_note(k));
        if (srec)
            step_rec_key(key_note(k));
        return;
    }
    if (trk == AUX_PUNCH) {
        ui.kmode[k] = KM_PUNCH;
        punch_key(k, 1);
        if (srec && punch_of_key(k) >= 0)
            step_rec_key(punch_of_key(k) + 1);
        return;
    }
    if (is_aux(trk))
        trk = inst_trk();                        /* FX tracks: the keys audition the instrument selected last */
    if (b >= 0 && is_drum(trk) && playing() && !srec && !seq.rec && !seq.rec_wait && !steps_page(ui.page) &&
        !page_btn_held(PAGE_BTN[page_group(ui.page)].btn)) {
        ui.kmode[k] = KM_IDLE;                   /* playing: a black key on a kit's page picks the key it edits,
                                                  * without a preview over the beat (white keys still play it) */
        ui.dsound = (uint8_t)(key_sound(k) - 1);
        say("KEY", DL_SOUND_NAME[ui.dsound]);
        return;
    }
    {
        int note = is_drum(trk) ? key_sound(k) : key_note(k);
        ui.kmode[k] = KM_PLAY;
        ui.knote[k] = (uint8_t)note;
        engine_key(trk, note, 1, 127);
        chord_add(note);
        if (is_drum(trk)) {                      /* a drum key: its sound is the one shown (Steps with SEQ held; a
                                                  * black key on the sound pages picks the key the knobs edit) */
            if ((steps_page(ui.page) || b >= 0) && ui.dsound != note - 1) {
                ui.dsound = (uint8_t)(note - 1);
                if (!steps_page(ui.page) || !playing())
                    say("KEY", DL_SOUND_NAME[ui.dsound]);
            }
        } else if (!is_aux(sel_trk())) {
            chord_remember(note);
        }
        if (srec && !is_aux(sel_trk()))
            step_rec_key(note);
    }
}
/* the Bar page, SEQ held: black keys 1-4 are the bars. One jumps there at the next bar line (and plays on through the
 * pattern), two held loop that range, one tapped twice loops that bar; all queued for the bar line while playing */
#define BAR_TAP_MS 350
static uint8_t barkeys_dn;
static void bar_key(int k, int b)
{
    tpat_t *tp = tpat(sel_trk());
    int len = tp->len < 1 ? 1 : tp->len > NSTEP ? NSTEP : tp->len, others = barkeys_dn & ~(1 << b), lo = b, hi = b, go, from, to;
    static int8_t tap_b = -1;
    static uint32_t tap_t;
    uint32_t now = plat_ms();
    char t[16], *e;
#if SIG_BUILT
    if (bake_src_no(sel_trk())) {                /* (a jump or a loop writes the pattern's loop at the bar line: none on
                                                  * track 5 while a signature bake reads its pattern, fix 3) */
        ui.kmode[k] = KM_IDLE;
        return;
    }
#endif
    ui.kmode[k] = KM_BARK;
    if (b * 16 >= len)
        return;
    barkeys_dn |= (uint8_t)(1 << b);
    ui.bar = (uint8_t)b;
    for (int i = 0; i < NBAR; i++)
        if (others >> i & 1 && i * 16 < len) {
            lo = i < lo ? i : lo;
            hi = i > hi ? i : hi;
        }
    undo_keep();
    if (lo != hi || (tap_b == b && now - tap_t < BAR_TAP_MS)) {
        from = lo * 16;
        to = (hi + 1) * 16 < len ? (hi + 1) * 16 : len;
        go = from;
        tap_b = -1;
        if (from == 0 && to == len)
            to = 0;
        e = num_s((uint32_t)lo + 1u, t);
        if (hi != lo)
            e = num_s((uint32_t)hi + 1u, s_cat(e, "-"));
        say(hi != lo ? "LOOP BARS" : "LOOP BAR", t);
    } else {
        from = to = 0;
        go = b * 16;
        tap_b = (int8_t)b;
        tap_t = now;
        num_s((uint32_t)b + 1u, t);
        say("JUMP TO BAR", t);
    }
    seq_bar_go(&seq, sel_trk(), go, from, to);
    if (!playing())
        mark_dirty();
}
static void ask_end(int yes);
static void act_clear_scene(void);
static void act_save_slot(int slot);
static void pattern_octave(int t, int d);          /* (below) */
static void key_down(int k)
{
    int trk = sel_trk(), w = ordinal(WHITE_K, 16, k), b = ordinal(BLACK_K, 11, k), p = ui.page;
    ui.kmode[k] = KM_NONE;
    ui.key_t[k] = plat_ms();
    if (ui.ask) {
        if (ui.ask_yes == act_clear_scene && w >= 0)   /* CLEAR SCENE?: a scene's key (that one again too) is no */
            ask_end(0);
        return;
    }
    if (ui.btn >> B_SAVE & 1u) {
        ui.kmode[k] = KM_SAVE;
        ui.knote[k] = (uint8_t)(w < 0 ? 255 : w);
        return;
    }
    if (lst.open) {                              /* (the keys play under a list: a preset auditioned as it is picked) */
        keyboard_down(k);
        return;
    }
    if (home_held())                             /* (HOME shifts the knobs and buttons, not the keys) */
        return;
    if (p == P_GLFO && w >= 0 && w < NDRUM + 1) {   /* the shared LFO on a kit: white keys 1-11 its sound, 12 every one */
        set_tp(AUX_BRAIN, TP_P1, w == NDRUM ? 0 : w + 1);
        say("KIT SOUND", w == NDRUM ? "all" : DL_SOUND_NAME[w]);
        return;
    }
    if (p == P_GLFO && b >= 0 && b < NTRK) {     /* the shared LFO: black keys 1-8 the tracks it moves */
        int q = b < 4 ? TP_LX : TP_LX2, bit = 1 << (b & 3);
        uint8_t v = proj.trk[AUX_BRAIN].par[q];
        set_tp(AUX_BRAIN, q, (v & 15) ^ bit);
        say(proj.trk[AUX_BRAIN].par[q] & bit ? "MOVES" : "LEAVES", TRACK_NAME[b]);
        return;
    }
    if (p == P_ARRANGE || p == P_SONG) {
        if (w >= 0) {
            if (p == P_SONG) {
                song_t *sg = &pats.song;
                int at = ui.name_slot < sg->len ? ui.name_slot + 1 : sg->len;   /* after the slot picked (or at the end) */
                if (sg->len >= NSONG) {
                    say_no("SONG FULL", "64 slots");
                    return;
                }
                undo_arr();
                for (int i = sg->len; i > at; i--)
                    sg->slot[i] = sg->slot[i - 1];
                sg->slot[at].scene = (uint8_t)(ui.scene_pg * 16 + w);
                sg->slot[at].rep = at ? sg->slot[at - 1].rep : SONG_REP_DEF;   /* the slot before's bars (the first: 4) */
                sg->len++;
                song_edited(at, 1);
                ui.name_slot = (uint8_t)at;              /* the knobs on the slot just added: its bars next */
                mark_dirty();
                {
                    char t[16];
                    num_s((uint32_t)sg->slot[at].scene + 1u, s_cat(t, "S"));
                    say("INSERTED", t);
                }
                return;
            }
            {
                int kh = kit_mute_hold();
                if (p == P_ARRANGE && kh >= 0) {   /* a kit's black key held: white keys 1-11 its sounds' mutes */
                    ui.knote[kh] |= 0x80;            /* (its release then leaves the track as it is) */
                    if (w < NDRUM)
                        kit_sound_mute(ui.knote[kh] & 0x7F, w);
                    return;
                }
            }
            scene_key(k, ui.scene_pg * 16 + w, proj.rsv[2] & SCENES_AT_END ? SCENE_END : SCENE_BAR);
        } else if (b >= 0 && b < NSEQT) {
            ui.kmode[k] = KM_MUTE;
            ui.knote[k] = (uint8_t)b;
            if (is_drum(b))                         /* a kit: muted when let go, unless its sounds were (kit_mute_hold) */
                return;
            set_mute(b, !(seq.mute >> b & 1u));
            say(seq.mute >> b & 1u ? "MUTED" : "UNMUTED", TRACK_NAME[b]);
        }
        return;
    }
    if (steps_page(p) && steps_locked(trk) &&    /* a machine scene's track: no pattern to write (Task 14). Not recording:
                                                  * SEQ held on Steps, the keys still play it; a kit's black key on Steps
                                                  * picks and hears its sound; SEQ + black 1-4 on Bar jump (review M2) */
        !(!ui.rec_armed && !seq.rec && !seq.rec_wait &&
          ((p == P_STEPS && (ui.btn >> B_SEQ & 1u) && !ui.chordmode) ||
           (p == P_STEPS && b >= 0 && is_drum(trk) && !ui.held && !(ui.btn >> B_SEQ & 1u)) ||
           (p == P_BAR && b >= 0 && b < NBAR && (ui.btn >> B_SEQ & 1u) && !ui.held)))) {
        ui.kmode[k] = KM_IDLE;
        say_no("MACHINE SCENE", "bake to edit");
        return;
    }
#if SIG_BUILT
    if (steps_page(p) && !(ui.btn >> B_SEQ & 1u) && !ui.rec_armed && !seq.rec && !seq.rec_wait &&
        !(b >= 0 && is_drum(trk) && !ui.held) && bake_src_no(trk)) {   /* (a key that writes: a step, a chord, a held
                                                  * step's sound, Bar's scale; not the keys played, a kit's sound picked) */
        ui.kmode[k] = KM_IDLE;
        return;
    }
#endif
    if (p == P_BAR && b >= 0 && b < NBAR && is_seqt(trk) && (ui.btn >> B_SEQ & 1u) && !ui.held && !ui.rec_armed &&
        !seq.rec && !seq.rec_wait) {             /* Bar, SEQ held: black keys 1-4 jump to a bar, or loop it (bar_key) */
        bar_key(k, b);
        return;
    }
    if (p == P_BAR && b >= 0 && is_seqt(trk) && !is_drum(trk) && !(ui.btn >> B_SEQ & 1u) && !ui.rec_armed &&
        !seq.rec && !seq.rec_wait) {             /* Bar: a synth track's black keys its step's scale (a kit's: its
                                                  * sounds, as on Steps; the rest as on Steps, below) */
        if (b < 9) {
            undo_keep();
            tpat(trk)->scale = BAR_SCALE_KEY[b];
            ui.kmode[k] = KM_SCALE;
            say("SCALE", TS_NAME[BAR_SCALE_KEY[b]]);
            mark_dirty();
        }
        return;
    }
    if (steps_page(p)) {                         /* Steps and Bar */
        if (!is_seqt(trk))
            return;
        if (p == P_STEPS && ui.chordmode && !is_drum(trk)) {   /* chord mode: a key writes the chord */
            int note = key_note(k);
            ui.kmode[k] = KM_STEPCHORD;
            ui.knote[k] = (uint8_t)note;
            engine_key(trk, note, 1, 127);
            if (ui.chord_pool)
                pool_toggle(trk, ui.chord_pat % NPATT, note % 12);
            else
                step_chord_key(note);
            return;
        }
        if ((ui.btn >> B_SEQ & 1u) || ui.rec_armed || seq.rec || seq.rec_wait) {   /* a keyboard: SEQ held, recording */
            keyboard_down(k);
            return;
        }
        if (w >= 0) {
            ui.kmode[k] = KM_STEP;
            ui.touched = -1;
            if (ui.held) {                       /* another step: held with the others (an edit now is on them
                                                  * all). The one held alone, a later key let go with nothing
                                                  * edited meanwhile was its length instead (key_up): len_key */
                int alone = !(ui.held & (ui.held - 1u));
                ui.len_key = (uint8_t)(alone && !ui.len_key && w > ui.held_first ? w + 1 : 0);
                if (ui.len_key)
                    ui.held_used = 0;            /* (what is edited from here decides it) */
                ui.held |= (uint16_t)(1u << w);
                ui.held_multi = 1;
                return;
            }
            ui.held = (uint16_t)(1u << w);
            ui.held_first = (uint8_t)w;
            ui.held_used = 0;
            ui.held_multi = 0;
            ui.len_key = 0;
            return;
        }
        if (b >= 0 && ui.held && is_drum(trk)) {   /* the sound on the held steps, or off them (as on the first) */
            int on = !kit_has(&tpat(trk)->st[step_shown(ui.held_first)], b + 1);
            undo_keep();
            for (int i = 0; i < 16; i++)
                if (ui.held >> i & 1u) {
                    step_t *st = &tpat(trk)->st[step_shown(i)];
                    if (kit_has(st, b + 1) != on) {
                        kit_toggle(st, b + 1);
                        if (!on)
                            hit_sound_off(trk, cur_pat(trk), step_shown(i), b);
                    }
                }
            ui.kmode[k] = KM_STEPSOUND;
            ui.held_used = 1;
            say(DL_SOUND_NAME[b], ui.held & (ui.held - 1u) ? (on ? "on the steps" : "off the steps")
                                                              : on ? "on the step" : "off the step");
            mark_dirty();
            return;
        }
        if (b >= 0 && is_drum(trk) && !ui.held) {   /* a drum track: pick (and hear, stopped) the sound */
            ui.kmode[k] = playing() ? KM_IDLE : KM_SOUND;   /* (playing: a pick only, no preview over the beat,
                                                              * and no note-off at its release) */
            ui.dsound = (uint8_t)b;
            ui.knote[k] = (uint8_t)(b + 1);
            if (!playing())
                engine_key(trk, b + 1, 1, 127);
            return;
        }
        ui.kmode[k] = KM_IDLE;                   /* (the other tracks' black keys: nothing, ALGORITHM picks a track) */
        return;
    }
    if (p == P_PLAYERS3 && b >= 0 && b < DL_NSOUND && is_drum(trk) && plp_kit_sounds(pl_type(trk))) {   /* SOUNDS: a black key toggles its sound */
        int gk = gen_kind_of(trk);
        ui.kmode[k] = KM_IDLE;
        if (ge_kit_toggle_k(pats.gen.rec[trk], gk, b, &GENV)) {
            gen_wrote();
            say(DL_SOUND_NAME[b], (ge_kit_sounds_k(pats.gen.rec[trk], gk, &GENV) >> b & 1u) ? "in the set" : "out of the set");
        } else
            say_no("KEEP ONE SOUND", 0);
        return;
    }
    if (p == P_MIX) {
        if (b >= 0) {
            static const uint8_t T[11] = {0, 1, 2, 3, 4, 5, 6, 7, AUX_FX1, AUX_FX2, 0xFF};
            if (T[b] == 0xFF)
                return;
            ui.kmode[k] = KM_SOLO;               /* a tap mutes it, a hold solos it (holds()) */
            ui.knote[k] = T[b];
            track_select(T[b]);
            return;
        }
        keyboard_down(k);                        /* (the white keys play: the keys play wherever a page gives them no
                                                  * job of their own) */
        return;
    }
    if (p == P_THROWS) {                         /* the throws' page: the keys fire them (punch_key) */
        ui.kmode[k] = KM_PUNCH;
        punch_key(k, 1);
        return;
    }
#if MOD_SONG
    if ((p == P_MODE || p == P_MACH) && mach_on()) {   /* a machine mode's HOME pages: black keys the scenes 1-11, white
                                                  * keys play the track ALGO picked (page 2: 1-4), OCT shifting them */
        if (b >= 0)
            mach_scene_key(k, b);
        else
            keyboard_down(k);
        return;
    }
#endif
    if (p >= P_MASTER) {                         /* (the master pages, Setup: the keys play) */
        keyboard_down(k);
        return;
    }
    if (trk == AUX_BRAIN && p == P_PLAY) {       /* the brain's routing page: black keys toggle the followers */
        if (b >= 0 && b < NTRK) {
            ui.kmode[k] = KM_ROUTE;
            set_tp(b, TP_BRAIN, proj.trk[b].par[TP_BRAIN] ? 0 : 1);
            say(TRACK_NAME[b], proj.trk[b].par[TP_BRAIN] ? "follows" : "on its own");
        }
        return;
    }
    if (trk == AUX_BRAIN && p == P_SUB) {        /* the Follow page: a black key picks the chords' track (again: off) */
        if (b >= 0 && b < NTRK) {
            int src = proj.trk[AUX_BRAIN].par[TP_E1] % 9u == (unsigned)b + 1u ? 0 : b + 1;
            ui.kmode[k] = KM_ROUTE;
            set_tp(AUX_BRAIN, TP_E1, src);
            say("FOLLOW", src ? TRACK_NAME[b] : "off");
        }
        return;
    }
    if (w >= 0 && kit_edit_steps()) {             /* a kit's EDIT pages: the key shown on the bar's steps. A tap toggles
                                                  * it (at the release, as on Steps); held, the knobs lock this page's
                                                  * knobs on the step (lock_knob: the key put on it if it has not) */
#if SIG_BUILT
        if (bake_src_no(trk)) {
            ui.kmode[k] = KM_IDLE;
            return;
        }
#endif
        ui.kmode[k] = KM_STEP;
        ui.touched = -1;
        if (!ui.held) {
            ui.held_first = (uint8_t)w;
            ui.held_used = 0;
            ui.held_multi = 0;
        } else
            ui.held_multi = 1;
        ui.len_key = 0;
        ui.held |= (uint16_t)(1u << w);
        ui.lockpg = (uint8_t)(ui.page + 1);
        ui.trickpg = 0;
        return;
    }
    keyboard_down(k);
}
#define STEP_TAP_MS 700u                         /* a step's key let go sooner: a tap (toggles the step) */
static void key_up(int k)
{
    int trk = sel_trk(), m = ui.kmode[k];
    ui.kmode[k] = KM_NONE;
    switch (m) {
    case KM_MUTE: {                               /* a kit track's black key on Arrange: its mute, if no sound was */
        int b = ui.knote[k] & 0x7F;
        if (!(ui.knote[k] & 0x80) && b < NSEQT && is_drum(b)) {
            set_mute(b, !(seq.mute >> b & 1u));
            say(seq.mute >> b & 1u ? "MUTED" : "UNMUTED", TRACK_NAME[b]);
        }
        break;
    }
    case KM_BARK: {
        int b = ordinal(BLACK_K, 11, k);
        if (b >= 0)
            barkeys_dn &= (uint8_t)~(1 << b);
        break;
    }
    case KM_PLAY:
        engine_key(is_aux(trk) ? inst_trk() : trk, ui.knote[k], 0, 0);
        chord_del(ui.knote[k]);
        if (ui.rec_armed && !playing())
            step_rec_key_up();
        break;
    case KM_STEPCHORD:
        engine_key(trk, ui.knote[k], 0, 0);
        if (!ui.chord_pool)
            step_chord_key_up();
        break;
    case KM_STEP: {
        int w = ordinal(WHITE_K, 16, k);
        if (w < 0)
            break;
        if (ui.len_key && (ui.held >> (ui.len_key - 1) & 1u) && (w == ui.len_key - 1 || w == ui.held_first)) {
            if (!ui.held_used)                   /* a later step let go (or the first) with nothing edited: the
                                                  * first's length to it; else both were edited, as a pair */
                step_length_to(ui.len_key - 1);
            ui.held_used = 1;
            ui.len_key = 0;
        }
        if (!ui.held_used && !ui.held_multi && plat_ms() - ui.key_t[k] < STEP_TAP_MS)
            step_toggle(w);                      /* a tap; a longer hold only looked at the step */
        ui.held &= (uint16_t)~(1u << w);
        if (!ui.held)                            /* (chord mode stays on past the step's own release) */
            ui.lockpg = ui.trickpg = 0;
        else
            for (int i = 0; i < 16; i++)
                if (ui.held >> i & 1u) {
                    ui.held_first = (uint8_t)i;
                    break;
                }
        ui.touched = -1;
        break;
    }
    case KM_PUNCH:
        punch_key(k, 0);
        if (ui.rec_armed && !playing() && trk == AUX_PUNCH && !home_held())
            step_rec_key_up();
        break;
    case KM_BRAIN:
        engine_brain_key(ui.knote[k], 0);
        chord_del(ui.knote[k]);
        if (ui.rec_armed && !playing())
            step_rec_key_up();
        break;
    case KM_SOUND:
        engine_key(trk, ui.knote[k], 0, 0);
        break;
    case KM_SOLO: {
        int b = ui.knote[k];
        uint32_t now = plat_ms();
        if (b >= NSEQT)
            break;
        if (now - ui.key_t[k] < STEP_TAP_MS && (!ui.solo || ui.solo_lat)) {   /* a tap (not while others are held) */
            int twice = ui.solo_tap_trk == b && ui.key_t[k] - ui.solo_tap_t < SOLO_TWICE_MS, muted = ui.solo_tap_mut;
            ui.solo_tap_trk = twice ? 0xFF : (uint8_t)b;
            ui.solo_tap_t = now;
            ui.solo_tap_mut = (uint8_t)(!twice && !ui.solo_lat);   /* (this tap mutes: a second undoes it) */
            if (twice) {                         /* a double tap: this track soloed, and it stays (the first tap's
                                                  * mute undone; a solo it ended is not brought back) */
                if (muted)
                    set_mute(b, !(seq.mute >> b & 1u));
                solo_end();
                solo_begin(b);
                ui.solo_lat = (uint16_t)(1u << b);
                say("SOLO", TRACK_NAME[b]);
            } else if (ui.solo_lat) {            /* a tap while a solo stays: the solo ends, the mutes back */
                solo_end();
                say("SOLO OFF", 0);
            } else {                             /* a tap: mute */
                set_mute(b, !(seq.mute >> b & 1u));
                say(seq.mute >> b & 1u ? "MUTED" : "UNMUTED", TRACK_NAME[b]);
            }
        } else if (ui.solo) {                    /* let go: that track leaves the solo (unless a double tap's); the
                                                  * last, the mutes back */
            ui.solo &= (uint16_t)~((1u << b) & ~ui.solo_lat);
            if (!ui.solo) {
                ui.solo = 1;                         /* (solo_end: only while one is on) */
                solo_end();
            } else
                seq.mute = (uint16_t)(((1u << NSEQT) - 1u) & ~ui.solo);
        }
        break;
    }
    default:
        break;
    }
}

/* --------------------------------------------------------- buttons --- */
static void list_open(void);
static void bt_audio_set(int on);
#if FM1B_BLE_MIDI
static void bt_midi_set(int on);
#endif
static void list_sel(void);
static int save_project(int slot);
static void save_user_preset(int slot);
static void page_button(int b)
{
    if (b != B_GLO && is_fx(sel_trk()))          /* (FX I and FX II are Mix's strips: elsewhere the instrument again) */
        track_select(ui.last_inst);
    if (b == B_ARP && is_aux(sel_trk()))
        return;                                  /* (the conductor and the throws have no Players group: the weave,
                                                  * their ARP's page, is stubbed since 2026-11-04) */
    if (is_aux(sel_trk()) && (b == B_ENV || b == B_LFO))
        track_select(ui.last_inst);              /* (the conductor and the throws have no such page: the track
                                                  * played last, as Mix's FX strips do) */
    if ((b == B_ENV || b == B_LFO) && is_midi(sel_trk()))
        say_no(b == B_ENV ? "NO ENVELOPE" : "NO LFO", "on a MIDI track");
    for (uint32_t i = 0; i < NPAGE_BTN; i++)
        if (PAGE_BTN[i].btn == b) {
            int at = page_group(ui.page) == (int)i ? grp_index(ui.page) : -1;   /* (HOME again: its next page, S1) */
            ui.page = (uint8_t)grp_page((int)i, b == B_HOME && at >= 0 ? (at + 1) % group_n((int)i) : 0);
            if (b == B_HOME && at < 0 && ui.home_last) {   /* from another button: the HOME page used last (none: page 1) */
                ui.grp = G_HOME;
                ui.page = (uint8_t)(ui.home_last - 1);
                if (grp_index(ui.page) < 0)      /* (the mode changed since: page 1) */
                    ui.page = (uint8_t)grp_page(G_HOME, 0);
            }
            if (i == G_HOME || i == G_SEQ)
                ui.grp = (uint8_t)i;                 /* (Arrange and Song: in the group entered) */
            ui.touched = -1;
            ui.held = 0;
            ui.trickpg = 0;
            ui.lockpg = 0;
            ui.chordmode = 0;
            return;
        }
}
static void page_turn(int d)
{
    int g = page_group(ui.page), n = group_n(g), i = grp_index(ui.page);
    ui.page = (uint8_t)grp_page(g, ((i < 0 ? 0 : i + d) % n + n) % n);
    ui.touched = -1;
}
static void button_down(int b)
{
    if (b == B_PLAY)
        play_press();
}
static void button_up(int b)
{
    if (lst.open && b == PAGE_BTN[page_group(ui.page)].btn && b != B_HOME) {
        ui.ask = 0;
        lst.open = 0;
        return;
    }
    if (b != B_HOME && b != B_SEL && b != B_SAVE && b != B_REC && b != B_PLAY && b != B_OCTDN && b != B_OCTUP) {
        ui.ask = 0;
        lst.open = 0;
        page_button(b);
        return;
    }
    switch (b) {
    case B_REC:
        rec_tap();
        break;
    case B_SEL:
        if (ui.ask)
            ask_end(1);
        else if (lst.open)
            list_sel();
        else
            list_open();
        break;
    case B_HOME:
        if (ui.ask)
            ask_end(0);
        else if (lst.open)
            lst.open = 0;
        else
            page_button(B_HOME);
        break;
    case B_SAVE:
        if (lst.open && lst.bt && !ui.ask && lst.n && lst.row[lst.sel].id == A_BT_DEV) {   /* (a device: connect) */
            list_sel();
            break;
        }
        if (proj_slot >= NPROJ)                  /* no slot yet: the one SAVE TO shows (asked if it holds another) */
            act_save_slot(ui.pick_save % NPROJ);
        else if (save_project(proj_slot) == 0)
            say("SAVED", 0);
        break;
    case B_OCTDN: case B_OCTUP: {
        int d = b == B_OCTUP ? 1 : -1;
        char t[12];
        if (ui.chordmode && ui.page == P_STEPS) {   /* chord mode: the keyboard's octave, not the step's nudge or bar */
            ui.oct = (int8_t)clampi(ui.oct + d, -4, 4);
            t[0] = ui.oct < 0 ? '-' : '+';
            t[1] = (char)('0' + (ui.oct < 0 ? -ui.oct : ui.oct));
            t[2] = 0;
            say("OCTAVE", t);
            break;
        }
        if (ui.held && steps_page(ui.page) && is_seqt(sel_trk())) {   /* a step held: its nudge */
            step_nudge(d);
            break;
        }
        if (ui.rec_armed && !playing() && is_seqt(sel_trk())) {   /* OCT+ a step on, OCT- back a step, the steps kept;
                                                                    * REC held: OCT+ clears the step and goes on (a
                                                                    * rest), OCT- goes back and clears that one */
            if (ui.btn >> B_REC & 1u) {
                ui.btn_used |= 1u << B_REC;         /* (REC's release: not a tap, step record stays on) */
                if (steps_locked(sel_trk())) {      /* a machine scene's track: no pattern to clear (Task 14; U1 fix 1) */
                    say_no("MACHINE SCENE", "bake to edit");
                    break;
                }
                if (d < 0)
                    step_rec_move(-1);
                num_s((uint32_t)ui.cursor + 1u, s_cat(t, "step "));
                step_rec_clear();
                if (d > 0)
                    step_rec_move(1);
                say("CLEARED", t);
                break;
            }
            step_rec_move(d);
            num_s((uint32_t)ui.cursor + 1u, t);
            say(d > 0 ? "SKIP" : "BACK", t);
            break;
        }
        if (steps_page(ui.page) && (ui.btn >> B_SEQ & 1u) && !home_held()) {
            pattern_octave(sel_trk(), d);           /* SEQ held: the pattern's notes an octave down or up */
            break;
        }
        if ((ui.page == P_ARRANGE || ui.page == P_SONG) && !home_held()) {   /* the white keys' scenes: 1-16, 17-32 */
            ui.scene_pg = (uint8_t)(d > 0);
            say("SCENES", ui.scene_pg ? "17 to 32" : "1 to 16");
            break;
        }
        if (steps_page(ui.page) && !(ui.btn >> B_SEQ & 1u)) {
            ui.bar = (uint8_t)clampi(ui.bar + d, 0, NBAR - 1);   /* (SEQ held: the keyboard's octave, below) */
            num_s((uint32_t)ui.bar + 1u, t);
            say("BAR", t);
            break;
        }
        ui.oct = (int8_t)clampi(ui.oct + d, -4, 4);
        t[0] = ui.oct < 0 ? '-' : '+';
        t[1] = (char)('0' + (ui.oct < 0 ? -ui.oct : ui.oct));
        t[2] = 0;
        say("OCTAVE", t);
        break;
    }
    default:
        break;
    }
}
#define CARD_MS 900u
#define KEY_LONG_MS 900u
static void holds(void)
{
    uint32_t now = plat_ms();
    for (int b = 0; b < NB; b++)
        if (ui.btn == 1u << b && !ui.keys && b != B_HOME && !(ui.btn_used >> b & 1u) &&
            now - ui.btn_t[b] >= CARD_MS) {
            ui.card = (uint8_t)(b + 1);
            ui.btn_used |= 1u << b;
        }
    if (home_held() && now - ui.btn_t[B_HOME] >= CARD_MS)
        ui.btn_used |= 1u << B_HOME;
    if (ui.solo && seq.mute != (uint16_t)(((1u << NSEQT) - 1u) & ~ui.solo)) {   /* a scene changed the mutes under a
                                                                              * solo: its mutes to go back to, the solo kept */
        ui.solo_mute = seq.mute;
        seq.mute = (uint16_t)(((1u << NSEQT) - 1u) & ~ui.solo);
    }
    for (int k = 0; k < NKEYS; k++)               /* Mix: a track's key held: solo while held */
        if ((ui.keys >> k & 1u) && ui.kmode[k] == KM_SOLO && ui.knote[k] < NSEQT && !(ui.solo >> ui.knote[k] & 1u) &&
            now - ui.key_t[k] >= STEP_TAP_MS)        /* (more held: more soloed) */
            solo_begin(ui.knote[k]);
    for (int k = 0; k < NKEYS; k++)
        if ((ui.keys >> k & 1u) && ui.kmode[k] == KM_SCENE && now - ui.key_t[k] >= KEY_LONG_MS) {
            char q[32];
            ui.kmode[k] = KM_NONE;
            if (scene_hold(ui.knote[k]))
                continue;
            ui.ask_arg = ui.knote[k];
            num_s((uint32_t)ui.ask_arg + 1u, s_cat(q, "CLEAR SCENE "));
            s_cat(q + s_len(q), "?");
            {
                uint32_t i;
                for (i = 0; i < sizeof ui.ask_q - 1u && q[i]; i++)
                    ui.ask_q[i] = q[i];
                ui.ask_q[i] = 0;
            }
            ui.ask = 1;
            ui.ask_yes = act_clear_scene;
            ui.ask_no = 0;
            ui.msg_until = now;
        }
}

/* -------------------------------------------------------------- knobs --- */
static int cued_pat(int trk);
static void pattern_pick(int trk, int p);
static void arrange_knob(int k, int32_t e)
{
    int trk = sel_trk();
    if (k == 0)
        set_tempo_x10((int)proj.tempo_x10 + (home_held() ? (int)e : (int)e * 10));
    else if (k == 1)
        set_groove_type(proj.groove + (int)e);
    else if (k == 2) {
        if (!is_seqt(trk))
            return;
        undo_keep();
        tpat(trk)->groove = (int8_t)clampi(tpat(trk)->groove + e, -99, 99);
        mark_dirty();
    } else if (is_seqt(trk))                     /* the selected track's pattern in this scene (ALGORITHM picks the track) */
        pattern_pick(trk, cued_pat(trk) + (e > 0 ? 1 : -1));
}
/* page 1's key and scale (the conductor's E2, E3) are the project's: written into every scene (spec §3 Harmony: per
 * project, stored per scene; the coordinator's ruling: all 32, in every mode) */
static void scenes_key(void)
{
    const uint8_t *g = proj.trk[AUX_BRAIN].par;
    for (int s = 0; s < NSCENE; s++) {
        pats.scene[s].brain_key = g[TP_E2] % 12u;
        pats.scene[s].brain_scale = g[TP_E3] % NBS;
    }
    mark_dirty();
}
#if MOD_SONG
/* a style change (page 1's ALGO, the Groove page's STYLE) takes the style's usual mode (STYLE mode_def) as the project's
 * scale, every scene's, until the user turns SCALE by hand (MACH_F_SCALE: page 1's, the conductor's): once turned, never
 * again (song machine Task 16b review, ruling 5; it reverses Task 13's "a later style never moves it"); and only a scale that
 * is a style's usual mode, the old style's (from's) or one a machine scene has (the scale is the project's, a style each
 * scene's: Task 16c fix 1, F2): a scale set by hand before the flag was kept (an older project's), no used style's, stays
 * (Task 16c, the 16b re-review). The style's undo stage holds the scale (undo_mach: undo.scale) and its undo puts it back */
static void sty_scale(int from, int style)
{
    int cur = proj.trk[AUX_BRAIN].par[TP_E3] % NBS, ok;
    if ((pats.mach.flags & MACH_F_SCALE) || from < 0 || from >= NSTYLE || style < 0 || style >= NSTYLE)
        return;
    ok = cur == STYLE[from].mode_def;
    for (int sc = 0; !ok && sc < MACH_NSC; sc++)
        ok = mach_scene(&pats.mach, sc) && STYLE[pats.mach.sc[sc].style % NSTYLE].mode_def == cur;
    if (!ok)
        return;
    set_tp_u(AUX_BRAIN, TP_E3, STYLE[style].mode_def, 0);
    scenes_key();
}
/* the project's mode written (S1, S13), the one writer of mach.mode (mach_mode_set's "new idea" question in front of it).
 * The first machine mode of a project with no machine scene makes scene 1 from the defaults (seq/mach.h mach_scene_new),
 * the conductor FOLLOWing track 2 (the bass: spec §3 Harmony) and the scenes' key and scale the project's; on a blank
 * project or a NEW PROJECT (fresh: never THIS PROJECT, whose scale is the user's, turned or not: fix 1 ruling 1) the
 * scale, never chosen by hand (MACH_F_SCALE) and still the default (major), first becomes scene 1's style's usual one
 * (STYLE mode_def; a later style change too, sty_scale; the key never). That first entry has no undo stage and drops the one before (a
 * mode is the project's, as a load is: an undo would take back half of it). Nothing else: the patterns and their locks
 * stay byte for byte both ways (S2), so compose -> song -> compose leaves the project as it was but for that first scene
 * and, in a build with the signature track (Deep Hauser, BeatNick: SIG_BUILT), track 5's sound: a free track 5 takes the
 * pack's kit at that first song entry (sig_take, by design: sig SIG0/SIG1; its player, steps and locks never written).
 * A mode the build holds back is the caller's to refuse (mode_offered: the encoder).
 * Fugue (fugue Task 9a; the plan's Q1, Q6), with no machine scene yet: scene 1 a fugue scene (seq/mach.c mach_scene_fugue:
 * tracks 1-4 the fugue's voices, BUSY mid, entropy 20, the scene byte 0, each voice its sound in the consort: Task 9b,
 * fug_snd; no style written), tracks 1-4 synths (and again on THIS PROJECT over the fugue's own scenes: fix 1
 * ruling b; fug_kits_synth) (a kit there through the Engine page's own engine change:
 * set_tp_u TP_ENGINE, its voices released and its hits choked, engine.c apply_all), the leader's (track 1's) record a fugue
 * record with THEME 2 (an empty one; one of another kind is left as it is: THEME auto), FOLLOW 1 (the soprano), and the
 * minor start: on a blank project, a NEW PROJECT (fresh) or THIS PROJECT (this_project), a scale never chosen by hand
 * (MACH_F_SCALE) and still major becomes natural minor (a deliberate deviation from fix 1 ruling 1, for fugue only: the
 * song's rule above never touches THIS PROJECT's scale).
 * The fugue's entry never calls sig_take: SIGNATURE is taken at a song scene's first entry only (tracks 5-8 keep
 * what compose put there: the fugue plan; a fugue scene's track 1 never plays grv_play, so the pack does nothing
 * there: sig SIG0 "Fugue"; fugue merge study) */
#if SIG_BUILT
/* ---- the signature rhythm track (sig SIG1; seq/mach.h MACH_F_SIG): the build's pack on track 5 in the song's scenes ---- */
_Static_assert(MACH_SIG_M0 == (SIG_PACK == 2 ? DM_SHUTTER : DM_SEW) && GKIT_SIG >= 0, "mach.h, gen_kits.py: the pack's kit");
#ifdef PLAT_HOST
static int sig_host_off;                         /* (the simulator's LOOM_SIG=0: no SIGNATURE at a song's first entry, as
                                                  * a project before SIG1; host.c host_env) */
#else
#define sig_host_off 0
#endif
static void kit_apply(int trk, const uint8_t *img, int dev);
static int sig_kit(void)                         /* track 5 holds the pack's kit: its key 1 one of the pack's models (seq.c
                                                  * sig_on's test) */
{
    const uint8_t *p = proj.trk[MACH_SIG_TRK].par;
    return p[TP_ENGINE] == EG_DRUMLINE && (unsigned)(p[TP_DRUM(0, DP_MODEL)] - MACH_SIG_M0) < 4u;
}
/* track 5 untouched: no player, no step (a note or a trick) in any pattern, no lock lane, and its sound the pack's kit or a
 * factory preset as loaded, whatever its engine (the default project's knit, NEW PROJECT's random lead: project.c
 * apply_preset, by its name; the voice mode aside, which project_random_sounds sets). A sound edited, a kit or a user
 * preset loaded: in use */
static int sig_free(void)
{
    const trk_t *tr = &proj.trk[MACH_SIG_TRK];
    if (tr->par[TP_PLAYER] != PL_OFF)
        return 0;
    for (int p = 0; p < NPATT; p++)
        for (int i = 0; i < NSTEP; i++)
            if (step_slot_set(&pats.pat[MACH_SIG_TRK][p], i))
                return 0;
    for (int l = 0; l < NLANE; l++)
        if (pats.lane[l].used && pats.lane[l].trk == MACH_SIG_TRK)
            return 0;
    if (sig_kit())
        return 1;
    for (int k = 0; tr->par[TP_O2FINE] == 64 && k < NPRESETS; k++)
        if (s_eq(PRESETS[k].name, tr->name) && !memcmp(PRESETS[k].par, tr->par, TP_VMODE) &&
            !memcmp(PRESETS[k].par + TP_VMODE + 1, tr->par + TP_VMODE + 1, NTP_SOUND - TP_VMODE - 1))
            return 1;
    return 0;
}
/* SIGNATURE on: track 5 untouched (sig_free) and a drum unit left for it (the engine's three, engine.c NDL: two other kits
 * take the rest) gets the pack's kit (its own player and steps none: nothing else written) and the flag. 0: refused,
 * nothing done */
static int sig_take(int knob)                    /* knob: SIGNATURE turned on (track 5 the pack's kit already: the flag
                                                  * alone, whatever track 5 holds: fix 1, review I-2) */
{
    uint8_t img[KIT_LEN];
    int n = 0;
    if (!(knob && sig_kit()) && !sig_free())
        return 0;
    for (int t = 0; t < NTRK; t++)
        n += t != MACH_SIG_TRK && is_drum(t);
    if (n >= 3)
        return 0;
    if (!sig_kit()) {
        kit_factory(GKIT_SIG + 1, img);
        kit_apply(MACH_SIG_TRK, img, 0);
    }
    pats.mach.flags |= MACH_F_SIG;               /* (one byte: the sequencer reads it at use) */
    mark_dirty();
    return 1;
}
static int sig_shown(void) { return (pats.mach.flags & MACH_F_SIG) && sig_kit(); }   /* (HOME page 2's ON: in force) */
/* HOME page 2's SEL list, SIGNATURE (ALGO: a setting): on (right: sig_take; track 5 the pack's kit: on; else refused while
 * track 5 is in use) or off (left: the flag only; track 5 keeps the kit) */
static void sig_knob(int32_t e)
{
    if (e < 0) {
        if (pats.mach.flags & MACH_F_SIG) {
            pats.mach.flags &= (uint8_t)~MACH_F_SIG;
            mark_dirty();
        }
    } else if (!sig_shown() && !sig_take(1))
        say_no("TRACK 5 IN USE", "signature off");
}
#endif
#if FUG_MODE
/* voice t's sound in the fugue's consort (Task 9b, Q7; seq/style.h FUGUE_SND: resolved per build by tools/gen_styles.py,
 * which stops a build missing a voice's preset and all its fallbacks, so there is no fallback here): its engine and its
 * reference */
static void fug_snd(int t, uint8_t *eng, uint16_t *snd)
{
    const int i = FUGUE_SND[t & 3];
    *eng = PRESETS[i].par[TP_ENGINE];
    *snd = snd_ref_factory(PRESETS[i].name);
}
/* tracks 1-4 synths: a kit there (an empty one: machpages.c idea_this_no's kit rule, on every entry) through the Engine
 * page's own engine change, to its voice's consort engine (fug_snd); 1 if a kit was switched */
static int fug_kits_synth(void)
{
    int n = 0;
    for (int t = 0; t < MACH_NTRK; t++)
        if (is_drum(t)) {
            uint8_t eng;
            uint16_t snd;
            fug_snd(t, &eng, &snd);
            set_tp_u(t, TP_ENGINE, eng, 0);
            n = 1;
        }
    return n;
}
static void fug_enter(mach_block_t *m, uint32_t rnd)   /* the fugue's scene 1, its tracks and its leader's record */
{
    uint8_t eng[MACH_NTRK];
    uint16_t snd[MACH_NTRK];
    gen_t g;
    fug_kits_synth();                            /* (before the scene reads as one: none of its voices meets a kit) */
    if (!gen_load(&pats, 0, GK_FUGUE, 0, &g)) {  /* (not a fugue record yet: written only where it was empty) */
        int e = 1;
        for (int i = 0; i < GEN_B && pats.gen.ver == GEN_VER; i++)
            e &= !pats.gen.rec[0][i];
        if (e) {
            g.fg.theme = 2;
            gen_store(&pats, 0, &g);
        }
    }
    for (int t = 0; t < MACH_NTRK; t++)
        fug_snd(t, &eng[t], &snd[t]);
    mach_scene_fugue(m, 0, rnd, eng, snd);
}
#endif
static void mach_mode_go(int mode, int fresh, int this_project)
{
    mach_block_t *m = &pats.mach;
    int any = 0, from = cur_scene();
#if FUG_MODE
    if (mode < 0 || mode >= NMODE)
        return;
#else
    (void)this_project;
    if (mode < 0 || mode >= NMODE || mode == MODE_FUGUE)
        return;                                  /* (fugue: round 2) */
#endif
    for (int s = 0; s < MACH_NSC; s++)
        any |= mach_scene(m, s);
#if FUG_MODE
    if (mode == MODE_FUGUE && !any) {
        const uint8_t *g = proj.trk[AUX_BRAIN].par;
        fug_enter(m, plat_ms() * 2654435761u + ui.frame);
        pats.scene[0].used = 1;
        set_tp(AUX_BRAIN, TP_E1, 1);             /* (FOLLOW the soprano, track 1; no style_apply: the song's FOLLOWs 2) */
        if ((fresh || this_project) && !(m->flags & MACH_F_SCALE) && g[TP_E3] % NBS == BS_MAJOR)
            set_tp_u(AUX_BRAIN, TP_E3, BS_MINOR, 0);
        if (fresh && !tempo_hand && proj.tempo_x10 == 1200)
            tempo_put(FUG_BPM_X10);              /* (fg V2: a fresh fugue project's tempo; one set by hand stays) */
        scenes_key();
        undo.valid = 0;
    } else if (mode == MODE_FUGUE && this_project) {   /* (fix 1, ruling b: back into fugue over its own scenes: an
                                                  * empty kit on tracks 1-4 a synth again, as on the first entry; fix 2,
                                                  * ruling b'': FOLLOW 1 too, as there: a song project's scene turned
                                                  * all fugue by hand kept the song's 2) */
        int ch = fug_kits_synth();
        if (proj.trk[AUX_BRAIN].par[TP_E1] != 1) {
            set_tp(AUX_BRAIN, TP_E1, 1);
            ch = 1;
        }
        if (ch)
            undo.valid = 0;                      /* (the engine change stages no undo: the stage before would undo past
                                                  * it; FOLLOW as on the first entry) */
    } else
#endif
    if (mode != MODE_COMPOSE && !any) {
        const uint8_t *g = proj.trk[AUX_BRAIN].par;
        mach_scene_new(m, 0, -1, plat_ms() * 2654435761u + ui.frame);
        style_apply(0, -1, m->sc[0].style);
#if SIG_BUILT
        if (mode == MODE_SONG && !sig_host_off)
            sig_take(0);                         /* (SIGNATURE on by default: the pack on track 5, if it is free) */
#endif
        pats.scene[0].used = 1;
        set_tp(AUX_BRAIN, TP_E1, 2);             /* (FOLLOW: 0 off, 1-8 the tracks) */
        if (fresh && !(m->flags & MACH_F_SCALE) && g[TP_E3] % NBS == BS_MAJOR)
            set_tp_u(AUX_BRAIN, TP_E3, STYLE[m->sc[0].style % NSTYLE].mode_def, 0);
        scenes_key();
        undo.valid = 0;
    }
    if (fresh && mode != MODE_COMPOSE && !any) { /* (a blank project's: scene 1 is the machine's, so it plays, not an empty
                                                  * one picked or cued in compose; up R1) */
        if (seq.cue < NSCENE)
            engine_scene(from, playing() ? SCENE_BAR : SCENE_NOW);   /* (the cue off) */
        if (from)
            engine_scene(0, SCENE_NOW);
        proj.scene = 0;
    }
    if (m->ver != MACH_VER || m->mode == mode)
        return;                                  /* (compose and no block yet: nothing to write) */
    m->mode = (uint8_t)mode;
    mark_dirty();
}
static void idea_ask(int mode);
/* an empty project (S13: it takes the style's scale): no step, lock lane, generator record or machine scene (seq/mach.c
 * mach_project_empty) and no player on a track (review I2). A blank one enters a machine mode without the question: empty,
 * new (proj_new: not saved by hand, not loaded) and tracks 1-4's sounds, which the machine replaces, as it was made */
static int idea_empty(void)
{
    for (int t = 0; t < NTRK; t++)
        if (proj.trk[t].par[TP_PLAYER] != PL_OFF)
            return 0;
    return mach_project_empty(&pats);
}
static int idea_blank(void)
{
    return (proj_new & PN_NEW) && !memcmp(new_trk, proj.trk, sizeof new_trk) && idea_empty();
}
/* page 1's mode (S13: the mode is per project). Compose -> a machine mode on a project not empty (a step, or a machine
 * scene: seq/mach.c mach_project_empty) asks first (idea_ask: a new project in that mode, or this one); an empty project,
 * back to compose, or between the machine modes: at once. With the fugue live (fugue Task 9a, S13 between the machines)
 * song <-> fugue asks too (NEW PROJECT only: machpages.c idea_this_no), and the mode in force again (KNOB 1 back over the
 * question) closes the question */
static void mach_mode_set(int mode)
{
#if FUG_MODE
    int fz = mode != MODE_COMPOSE && mode_now() == MODE_COMPOSE;   /* (a blank project's machine entry, below) */
    uint8_t e3 = proj.trk[AUX_BRAIN].par[TP_E3], rec[GEN_B];
    uint16_t t0 = proj.tempo_x10;
    if (mode < 0 || mode >= NMODE)
        return;
    if (fug_fr.on && !undo.valid && mode != mode_now() &&
        (mode == MODE_COMPOSE || (mode == MODE_FUGUE) == (fug_scene(0) == FS_FUGUE))) {   /* (untouched: to compose, and
                                                  * back to the machine it has: the same scene 1, fresh still; up R1 fix) */
        lst.open = ui.idea ? 0 : lst.open;
        mach_mode_go(mode, 0, 0);
        fug_fr.on = 1;
        return;
    }
    if (mode != MODE_COMPOSE && mode != mode_now() && fug_fr.on && !undo.valid) {
        /* (the study's I-1 ruling, both ways since fg T14 fix: the fresh machine project made the other machine's in
         * place, as the blank project it was entered from would be: track 1's record and the scale back, scene 1 no
         * machine scene, then the other's first entry; still fresh after) */
        memcpy(pats.gen.rec[0], fug_fr.rec, GEN_B);
        set_tp_u(AUX_BRAIN, TP_E3, fug_fr.e3, 0);
        pats.mach.sc[0].used = 0;
        for (int t = 0; t < MACH_NTRK; t++)      /* (a kit the fugue's entry made a synth: the kit again, whole) */
            if (new_trk[t].par[TP_ENGINE] == EG_DRUMLINE && !is_drum(t)) {
                snd_hold(t);
                proj.trk[t] = new_trk[t];
                engine_set_all(t);
            }
        tempo_put(t0 = fug_fr.t);                /* (fg V2: the blank project's tempo back) */
        e3 = fug_fr.e3, fz = 1;
    } else if (mode != MODE_COMPOSE && mode != mode_now() && (mode_now() != MODE_COMPOSE || !idea_blank())) {
#else
    if (mode < 0 || mode >= NMODE || mode == MODE_FUGUE)
        return;
    if (mode != MODE_COMPOSE && mode_now() == MODE_COMPOSE && !idea_blank()) {
#endif
        idea_ask(mode);
        return;
    }
    if (ui.idea)                                 /* (KNOB 1 back to compose under the question: no question) */
        lst.open = 0;
#if FUG_MODE
    memcpy(rec, pats.gen.rec[0], GEN_B);
#endif
    mach_mode_go(mode, 1, 0);                    /* (a machine scene's first entry here: a blank project) */
#if FUG_MODE
    if (fz && mode_now() == mode) {              /* (fresh until the next edit: mark_dirty) */
        fug_fr.on = 1, fug_fr.e3 = e3, fug_fr.t = t0;
        memcpy(fug_fr.rec, rec, GEN_B);
    }
#endif
}
#endif
/* HOME page 1: E1 the mode (the ones offered), E2 key, E3 scale, E4 the tempo (HOME held: fine, as on Arrange) */
static void mode_knob(int k, int32_t e)
{
    const uint8_t *g = proj.trk[AUX_BRAIN].par;
    int d = e > 0 ? 1 : -1;
    if (k == 0) {
#if FUG_MODE
        int from = ui.idea && lst.open ? ui.idea : mode_now();   /* (under the question: on from the mode it asks for,
                                                  * so KNOB 1 walks compose -> song -> fugue past a question either way:
                                                  * fg T14 fix, the owner's order, machpages.c MODE_ORD) */
        for (int i = mode_pos(from) + d, m; i >= 0 && i < NMODE && (m = MODE_ORD[i], 1); i += d)
#else
        for (int m = mode_now() + d; m >= 0 && m < NMODE; m += d)
#endif
            if (mode_offered(m)) {
#if MOD_SONG
                mach_mode_set(m);
#endif
                break;
            }
    } else if (k < 3) {
        int p = k == 1 ? TP_E2 : TP_E3;
        undo_arr_n(1);                           /* (one stage: the scenes and, through them, the conductor's) */
#if MOD_SONG
        if (p == TP_E3)
            mach_scale_chosen(&pats.mach);       /* (the user's scale: a machine mode's first entry keeps it) */
#endif
        set_tp_u(AUX_BRAIN, p, clampi(g[p] + (int)e, 0, k == 1 ? 11 : NBS - 1), 0);
        scenes_key();
    } else
        set_tempo_x10((int)proj.tempo_x10 + (home_held() ? (int)e : (int)e * 10));
}
#if MOD_SONG
/* HOME page 2 in a machine mode (spec S3, S12): the current scene's track ALGO picked (1-4): KNOB 1 its sound (msnd_list:
 * the track's own, then the engines' presets or the kits; staged at once for the scene playing: snd_poll), 2 its player
 * (the kind of track's, set_tp_u: a baked track live again), 3 its speed (the player's range), 4 its entropy (0-100; none
 * where the player has none). Each an undo stage of its own (a run of one knob's turns) */
static void mach_knob(int k, int32_t e)
{
    int sc = cur_scene(), t = sel_trk(), d = e > 0 ? 1 : -1, n = e > 0 ? (int)e : (int)-e;
    mach_trk_t *m;
    if (!mach_on() || t >= MACH_NTRK || !mach_scene(&pats.mach, sc))
        return;
    m = &pats.mach.sc[sc].trk[t];
    if (k == 1) {
        int v = pl_type(t);
        if (mach_baked(sc, t))
            v = m->pl;                           /* (a baked track: from the scene's player, live again) */
        for (; n > 0; n--)
            v = is_drum(t) ? plp_kit_step(v, d) : plp_synth_step(v, d);
        set_tp_u(t, TP_PLAYER, v, 1);
        return;
    }
    if (k == 0) {
        uint8_t eng;
        uint16_t ref;
        int at, cnt = msnd_list(t, -1, &eng, &ref, m->eng, m->snd, &at);
        at = clampi((at < 0 ? 0 : at) + (int)e, 0, cnt - 1);
        msnd_list(t, at, &eng, &ref, 0, 0, &n);
        if (eng == m->eng && ref == m->snd)
            return;
        undo_mach(sc, t, 0, UNDO_RUN_MS);
        m->eng = eng;
        m->snd = ref;                            /* (the main loop's alone: snd_poll stages it for the scene playing) */
        mach_hand_set(&pats.mach, sc, t, 1);     /* (picked by hand: no style's follow overwrites it, a pool's member
                                                  * too; spec S18, fix 1) */
    } else if (k == 2) {
        int lo, hi, v;
        if (mach_baked(sc, t))
            return;                              /* (a baked track: no speed, its knob "-", its row the pattern; nothing
                                                  * written, no undo stage, nothing to save: fix 1, review m1) */
        mach_speed_range(m->pl, &lo, &hi);
        v = clampi(clampi(m->speed, lo, hi) + (int)e, lo, hi);
        if (v == m->speed)
            return;
        undo_mach(sc, t, 2, UNDO_RUN_MS);
        m->speed = (uint8_t)v;                   /* (one byte: the sequencer reads it at use) */
    } else {
        int v = clampi(m->entropy + (int)e, 0, 100);
        if (!mach_has_entropy(m->pl) || v == m->entropy)
            return;
        undo_mach(sc, t, 3, UNDO_RUN_MS);
        m->entropy = (uint8_t)v;
    }
    mark_dirty();
}
#endif
static void song_knob(int k, int32_t e)
{
    song_t *sg = &pats.song;
    int cur = ui.name_slot <= sg->len ? ui.name_slot : sg->len;
    if (k == 0) {
        ui.name_slot = (uint8_t)clampi(cur + e, 0, sg->len);
        return;
    }
    if (k == 3) {
        undo_arr();
        sg->loop = (uint8_t)(e > 0);
        mark_dirty();
        return;
    }
    if (cur >= sg->len)
        return;
    undo_arr();
    if (k == 1)
        sg->slot[cur].scene = (uint8_t)clampi(sg->slot[cur].scene + e, 0, NSCENE - 1);
    else
        sg->slot[cur].rep = (uint8_t)clampi(sg->slot[cur].rep + e, 1, SONG_BARS);
    mark_dirty();
}
static int cued_pat(int trk)                     /* the pattern cued to come next, or the one playing */
{
    return playing() && seq.pcue[trk] < NPATT ? seq.pcue[trk] : cur_pat(trk);
}
static void scene_pat_go(int sc, int trk, int p)   /* scene sc's pattern for trk; the scene playing: cued (playing) or at once */
{
    if (sc == cur_scene() && (bake_target(trk, p)    /* (a scene bake records into it: not shown, so nothing edits it) */
#if SIG_BUILT
                              || bake_target(trk, pats.scene[sc].pat[trk])   /* (track 5's, the copy's source: none other
                                                  * either, fix 2) */
#endif
                              )) {
        say_no("BAKING", "into that pattern");
        return;
    }
    pats.scene[sc].pat[trk] = (uint8_t)p;
    if (sc == cur_scene()) {
        if (playing() && p == cur_pat(trk))
            seq.pcue[trk] = 0xFF;                /* back to the one playing: nothing to cue */
        else
            seq_cue_pattern(&seq, trk, p);
        ui.bar = 0;
    }
    mark_dirty();
}
static void pattern_pick(int trk, int p)
{
    p = clampi(p, 0, NPATT - 1);
    if (p == cued_pat(trk))
        return;
    scene_pat_go(cur_scene(), trk, p);
}
/* the pattern's notes N semitones up or down: a kit's (its sounds) and THROW's (effects) not, and nothing when a note
 * would leave MIDI's range. 1: moved. ms: the undo's run (0: a stage of its own) */
static int pattern_shift(int t, int n, uint32_t ms)
{
    int pt = cur_pat(t);
    tpat_t *tp;
    if (!is_seqt(t) || is_drum(t) || t == AUX_PUNCH) {
        say_no(n % 12 ? "NO TRANSPOSE" : "NO OCTAVES", is_drum(t) ? "on a kit" : "on this track");
        return 0;
    }
    tp = &pats.pat[t][pt];
    for (int s = 0; s < NSTEP; s++)
        for (int k = 0; k < SN; k++)
            if (tp->st[s].note[k] && (tp->st[s].note[k] + n < 1 || tp->st[s].note[k] + n > 127)) {
                say_no("OUT OF RANGE", n > 0 ? "a note is too high" : "a note is too low");
                return 0;
            }
    undo_pat(t, pt, ms);
    for (int s = 0; s < NSTEP; s++)
        for (int k = 0; k < SN; k++)
            if (tp->st[s].note[k])
                tp->st[s].note[k] = (uint8_t)(tp->st[s].note[k] + n);
    mark_dirty();
    return 1;
}
/* the pattern's notes an octave up (d 1) or down (-1): one undo */
static void pattern_octave(int t, int d)
{
    char a[16];
    if (!pattern_shift(t, 12 * d, 0))
        return;
    num_s((uint32_t)cur_pat(t) + 1u, s_cat(s_cat(a, TRACK_NAME[t]), " P"));
    say(d > 0 ? "OCTAVE UP" : "OCTAVE DOWN", a);
}
static void steps_knob(int k, int32_t e)
{
    int trk = sel_trk();
    tpat_t *tp = tpat(trk);
    if (!is_seqt(trk))
        return;
    if (k == 0) {
        pattern_pick(trk, cued_pat(trk) + (int)e);
        return;
    }
    undo_keep();
    if (k == 1) {
        tp->len = (uint8_t)clampi(tp->len + e, 1, NSTEP);
        if (ui.bar * 16 >= tp->len)
            ui.bar = (uint8_t)((tp->len - 1) / 16);
    } else if (k == 2)
        tp->scale = (uint8_t)clampi(tp->scale + e, 0, NTS - 1);
    else
        tp->groove = (int8_t)clampi(tp->groove + e, -99, 99);
    mark_dirty();
}
static void bar_knob(int k, int32_t e)
{
    int trk = sel_trk();
    tpat_t *tp = tpat(trk);
    if (!is_seqt(trk))
        return;
    undo_keep();
    if (k == 0)
        tp->quant = (uint8_t)clampi(tp->quant + e, 0, 100);
    else if (k == 1)
        tp->nlen = (uint8_t)clampi(tp->nlen + e, 0, 100);
    else if (k == 2)
        tp->groove = (int8_t)clampi(tp->groove + e, -99, 99);
    else
        tp->shape = (uint8_t)clampi(tp->shape + e, 0, 100);
    mark_dirty();
}
static void glfo_knob(int k, int32_t e)          /* the shared LFO's knobs (synth.h: the conductor's LFO slots) */
{
    static const uint8_t P[4] = {TP_LTYPE, TP_LSPEED, TP_LAMT, TP_LDEST};
    static const uint8_t HI[4] = {NGS, 127, 127, NGD - 1};
    const uint8_t *g = proj.trk[AUX_BRAIN].par;
    int d = k == 1 || k == 2 ? (int)e : (e > 0 ? 1 : -1);   /* (e: knob() accelerated it) */
    if (k < 0 || k > 3)
        return;
    set_tp(AUX_BRAIN, P[k], clampi(g[P[k]] + d, 0, HI[k]));
}
static void master_knob(int k, int32_t e)
{
    int m = mst_base(ui.page) + k, v;
    if (m == MS_RSV3)
        return;                                  /* (EQ: three knobs) */
    v = clampi(proj.master[m] + e, 0, master_max(m));
    if (v == proj.master[m])
        return;                                  /* (a knob past its end: no undo step, no CC) */
    undo_master();
    proj.master[m] = (uint8_t)v;
    engine_master(m, v);
    cc_out_master(m);
    mark_dirty();
}
static void setup_knob(int k, int32_t e)
{
    if (k == 0)
        proj.lights = (uint8_t)clampi(proj.lights + e, 0, 2);
    else if (k == 1)
        seq.clock = proj.clock = CLOCK_AT[clampi(CLOCK_POS[proj.clock % SEQ_NCLK] + (e > 0 ? 1 : -1), 0, SEQ_NCLK - 1)];
    else if (k == 2)
        seq.send_notes = proj.send_notes = (uint8_t)(e > 0);
    else
        theme_step(e > 0 ? 1 : -1);              /* the theme */
    mark_dirty();
}
static void debug_knob(int k, int32_t e)         /* Debug: KNOB 1 the cores */
{
    if (k)
        return;
    proj.one_core = (uint8_t)(e > 0);
    plat_cpu2_set(!proj.one_core);
    mark_dirty();
}
static void fx_pick(int trk, int d)              /* the effect (the reverb's modes among them): only those the slot can do */
{
    int t = proj.trk[trk].par[TP_ENGINE] % NFXPICK;
    for (int tries = 0; tries < NFXPICK; tries++) {
        t = clampi(t + d, 0, NFXPICK - 1);
        if (engine_fx_has(trk - AUX_FX1, t))
            break;
    }
    if (engine_fx_has(trk - AUX_FX1, t)) {
        set_tp(trk, TP_ENGINE, t);
        say("EFFECT", fx_label(t));
    }
}
/* an effect track's knob p turned by e: the delay's time a note value a click (the middle of its eleventh: fx.h;
 * upstream 2a6fcb0) */
static __attribute__((noinline)) int fx_turned(int ft, int p, int32_t e)
{
    const uint8_t *par = proj.trk[ft].par;
    int d;
    if (p != TP_E1 || fx_pick_type(par[TP_ENGINE] % NFXPICK) != FXT_DELAY)
        return par[p] + (int)e;
    d = clampi(fx_delay_div(par[p]) + (e > 0 ? 1 : -1), 0, FX_DL_N - 1);
    return fx_delay_mid(d);
}
static void aux_knob(int trk, int k, int32_t e)
{
    const uint8_t *par = proj.trk[trk].par;
    int p = tp_page_param(ui.page, k, trk), hi = 127;
    if (p < 0)
        return;
    if (trk == AUX_BRAIN)
        hi = p == TP_E2 ? 11 : p == TP_E3 ? NBS - 1 : 8;   /* key, scale; link and FOLLOW: off, T1-T8 */
    else if (trk == AUX_PUNCH)
        hi = 1;
#if MOD_SONG
    if (trk == AUX_BRAIN && p == TP_E3)
        mach_scale_chosen(&pats.mach);           /* (the conductor's SCALE: the user's, as page 1's) */
#endif
    set_tp(trk, p, clampi(is_fx(trk) ? fx_turned(trk, p, e) : par[p] + e, 0, hi));
}
/* SEL held, a knob turned: that knob's automation (its motion and locks) cleared, from the pattern, or from the steps
 * held (the lock editor's knob) */
static void knob_clear(int k)
{
    int trk = sel_trk(), pt, p, ln, n = 0;
    if (!is_seqt(trk))
        return;
    pt = cur_pat(trk);
    p = ui.held && ui.lockpg ? tp_page_param(ui.lockpg - 1, k, trk) : tp_page_param(ui.page, k, trk);
    if (p < 0)
        return;
    ln = lane_find(pats.lane, trk, pt, p);
    if (ln < 0) {
        say_no("NO AUTOMATION", tp_info_par(p, proj.trk[trk].par)->name);
        return;
    }
    undo_keep();
    if (ui.held) {
        for (int i = 0; i < 16; i++)
            if (ui.held >> i & 1u) {
                n += pats.lane[ln].val[step_shown(i)] != LOCK_NONE;
                pats.lane[ln].val[step_shown(i)] = LOCK_NONE;
            }
        ui.held_used = 1;
    } else {
        lane_clear(pats.lane, ln);
        n = 1;
    }
    mark_dirty();
    say(n ? "CLEARED" : "NOTHING TO CLEAR", tp_info_par(p, proj.trk[trk].par)->name);
}
/* the generator pages (Euclid, Stars): knobs and PRESET edit the track's record, never its sound */
#if MOD_SONG && SONG_LIVE
/* a machine scene's Groove or Bass (tracks 1-4): its Players knobs of style, family pin, speed, entropy and seed are the
 * scene's (the ones in force: seq.c grv_par, bas_par; shown so, pages.c gen_rec_shown), written there with its undo stage, as
 * page 1's ALGO (style, with style_apply) and page 2's knobs do; the others (fill, crash; the Bass's S7 knobs, length, octave)
 * are the record's. f: the Groove's field (GFGV_*; a Bass's mapped onto it: bs_scene_field). 1: handled */
#if FUG_MODE
#define GFGV_STRICT GFGV_N                           /* (a fugue voice's STRICT: the scene's byte, fugue Task 11b) */
/* machine scene sc's Strictness to s (0..100, clamped; ENTRY, bit 7, kept): one U_MACH stage a run of turns (0xFD: the
 * scene's byte alone), as page 1's ALGO in a fugue scene and a fugue voice's STRICT on its Players page (Task 11b) */
static void fug_strict_set(int sc, int s)
{
    mach_sc_t *c = &pats.mach.sc[sc];
    s = clampi(s, 0, 100);
    if (s == mach_strict(c))
        return;
    undo_mach(sc, 0xFD, 5, UNDO_RUN_MS);
    c->rsv = mach_rsv_put(s, mach_entry_dev(c));
    mark_dirty();
}
/* T11b fix I-1: track trk's seed is the theme's in the fugue scene shown (the soprano: track 1 playing the fugue), so no
 * knob or PRESET changes it there (NEW THEME does: Task 12); said, 1 */
static int fug_seed_refused(int trk)
{
    if (trk || pl_type(trk) != PL_FUGUE || fug_algo_sc() < 0)
        return 0;
    say_no("SEED", "the theme's");
    return 1;
}
/* a fugue field's scene-owned twin among the Groove's (STRICT: GFGV_STRICT), -1 the record's own (THEME, OCTAVE) */
static int fg_scene_field(int f)
{
    return f == GFFG_STRICT ? GFGV_STRICT : f == GFFG_BUSY ? GFGV_SPEED : f == GFFG_ENT ? GFGV_ENT : f == GFFG_SEED ? GFGV_SEED : -1;
}
#endif
static int grv_scene_knob(int trk, int f, int32_t e)
{
    int sc = cur_scene(), v;
    mach_sc_t *c;
    mach_trk_t *m;
    if (f < 0 || f == GFGV_FILL || f == GFGV_CRASH || trk >= MACH_NTRK ||
        (pl_type(trk) != PL_GROOVE && pl_type(trk) != PL_BASS && pl_type(trk) != PL_CHORDS
#if FUG_MODE
         && pl_type(trk) != PL_FUGUE                 /* (a fugue voice's: its BUSY the speed byte, fugue Task 11b) */
#endif
         ) || !mach_scene(&pats.mach, sc) || !e)
        return 0;
    c = &pats.mach.sc[sc];
    m = &c->trk[trk];
    switch (f) {
    case GFGV_STYLE:
        v = clampi(c->style + (e > 0 ? 1 : -1), 0, NSTYLE - 1);
        if (v != c->style) {
            int was = c->style;
            undo_mach(sc, 0xFE, 5, UNDO_RUN_MS);    /* (the whole scene, as ALGO's) */
            c->style = (uint8_t)v;
            style_apply(sc, was, v);
            sty_scale(was, v);
            mark_dirty();
        }
        say("STYLE", STYLE_NAME[c->style % NSTYLE]);
        return 1;
    case GFGV_FAM:
        v = clampi(c->fam + (int)e, 0, clampi(STYLE[c->style % NSTYLE].nfam, 1, STY_NFAM));
        if (v == c->fam)
            return 1;
        undo_mach(sc, 0xFE, 6, UNDO_RUN_MS);
        c->fam = (uint8_t)v;                     /* (one byte: the Groove's phrase reads it; playing, its sounds follow its
                                                  * post) */
        if (!seq.playing)                        /* (stopped: they follow now, staged before PLAY, so the first bar plays
                                                  * them, as the SEED knob's; fix 1) */
            style_sounds_follow(sc);
        break;
    case GFGV_SPEED:
        v = clampi(clampi(m->speed, 1, 3) + (int)e, 1, 3);
        if (v == m->speed)
            return 1;
        undo_mach(sc, trk, 2, UNDO_RUN_MS);
        m->speed = (uint8_t)v;
        break;
    case GFGV_ENT:
        v = clampi(m->entropy + (int)e, 0, 100);
        if (v == m->entropy)
            return 1;
        undo_mach(sc, trk, 3, UNDO_RUN_MS);
        m->entropy = (uint8_t)v;
        break;
#if FUG_MODE
    case GFGV_STRICT:                            /* (a fugue voice's STRICT: the scene's, as page 1's ALGO there) */
        fug_strict_set(sc, mach_strict(c) + (int)e);
        return 1;
#endif
    default:                                     /* the seed (0..65535, wrapping) */
#if FUG_MODE
        if (fug_seed_refused(trk))               /* (a fugue scene's soprano: its seed is the theme's, refused on every
                                                  * path as REROLL is: T11b fix I-1) */
            return 1;
#endif
        undo_mach(sc, 0xFF, 7, UNDO_RUN_MS);    /* (the scene's seeds: their stage) */
        m->seed = (uint16_t)(m->seed + (int)e);
        style_sounds_reseed(sc);                 /* (track 1's: the pools' picks follow, Task 16p) */
        break;
    }
    mark_dirty();
    return 1;
}
#endif
#if MOD_SONG && SONG_LIVE
/* a Bass field's scene-owned twin among the Groove's (GFGV_*), -1 the record's own */
static int bs_scene_field(int f)
{
    return f == GFBS_STYLE ? GFGV_STYLE : f == GFBS_FAM ? GFGV_FAM : f == GFBS_SPEED ? GFGV_SPEED : f == GFBS_ENT ? GFGV_ENT
         : f == GFBS_SEED ? GFGV_SEED : -1;
}
static int ch_scene_field(int f)                    /* the same of a Chords field (no family pin) */
{
    return f == GFCH_STYLE ? GFGV_STYLE : f == GFCH_SPEED ? GFGV_SPEED : f == GFCH_ENT ? GFGV_ENT : f == GFCH_SEED ? GFGV_SEED : -1;
}
#endif
static void gen_knob(int trk, int k, int32_t e)
{
#if MOD_SONG && SONG_LIVE
    if (gen_kind_of(trk) == GE_KIND_GROOVE && grv_scene_knob(trk, ge_gv_field(ui.page - P_PLAYERS, k), e))
        return;
    if (gen_kind_of(trk) == GE_KIND_BASS && grv_scene_knob(trk, bs_scene_field(ge_bs_field(ui.page - P_PLAYERS, k)), e))
        return;
    if (gen_kind_of(trk) == GE_KIND_CHORDS && grv_scene_knob(trk, ch_scene_field(ge_ch_field(ui.page - P_PLAYERS, k)), e))
        return;
#endif
#if FUG_MODE
    if (gen_kind_of(trk) == GE_KIND_FUGUE && grv_scene_knob(trk, fg_scene_field(ge_fg_field(ui.page - P_PLAYERS, k)), e))
        return;                                      /* (a machine scene's fugue voice: the scene's, fugue Task 11b) */
#endif
    if (ge_edit(pats.gen.rec[trk], gen_kind_of(trk), is_drum(trk), ui.page - P_PLAYERS, k, &ui.gsel, (int)e, &GENV) & GE_CH_REC)
        gen_wrote();                                 /* (the engine reads the record, clamped at use: a torn byte is one block of odd settings at worst) */
}
static void gen_preset(int trk, int d)
{
    char title[16], val[24];
    int pl = pl_type(trk), gk = gen_kind_of(trk);
#if FUG_MODE
    if (gk == GE_KIND_FUGUE && fug_seed_refused(trk))   /* (the soprano's in a fugue scene: the theme's, T11b fix I-1) */
        return;
#endif
#if MOD_SONG && SONG_LIVE
    if ((gk == GE_KIND_GROOVE || gk == GE_KIND_BASS || gk == GE_KIND_CHORDS
#if FUG_MODE
         || gk == GE_KIND_FUGUE                      /* (a fugue voice's seed: the scene's, fugue Task 11b) */
#endif
         ) && grv_scene_knob(trk, GFGV_SEED, d > 0 ? 1 : -1)) {   /* (a machine
                                                      * scene's: its seed) */
        num_s(pats.mach.sc[cur_scene()].trk[trk].seed, val);
        say("SEED", val);
        return;
    }
#endif
    if (ge_preset(pats.gen.rec[trk], gk, is_drum(trk), &ui.gsel, d, &GENV) & GE_CH_REC) {
        gen_wrote();
        if (pl == PL_TURING)
            seq_gen_restart(&seq, trk, 1);           /* the new seed starts the engine again at once: the sequencer pass that owns the notes does it */
    }
    ge_preset_text(pats.gen.rec[trk], gk, is_drum(trk), ui.gsel, &GENV, title, val);
    if (title[0])                                    /* (Nebula's PRESET does nothing: nothing to say) */
        say(title, val);
}
static void knob_do(int k, int32_t e)
{
    int trk = sel_trk(), p;
    e = accel(EN_K1 + k, e);
    touch(k);
    if (home_held())                             /* (HOME as shift: its release opens no page) */
        ui.btn_used |= 1u << B_HOME;
    if ((ui.btn >> B_SEL & 1u) && !lst.open && !ui.ask) {   /* SEL held: the knob's automation cleared */
#if SIG_BUILT
        if (bake_src_no(trk))                    /* (track 5 while a signature bake reads its pattern) */
            return;
#endif
        knob_clear(k);
        return;
    }
    if (rec_settings()) {                        /* (REC's own settings turn; its QUANT, the pattern's: rec_knob) */
        rec_knob(k, e);
        return;
    }
#if SIG_BUILT
    if ((steps_page(ui.page) || (k == 2 && ui.page == P_ARRANGE)) && bake_src_no(trk))
        return;                                  /* (a knob that writes the pattern: Steps' and Bar's, Arrange's GROOVE; a
                                                  * lock or a trick needs a step held, refused at its key; after
                                                  * rec_settings: fix 3) */
#endif
    if (steps_page(ui.page) && steps_locked(sel_trk())) {   /* a machine scene's track: no pattern to write (Task 14) */
        say_no("MACHINE SCENE", "bake to edit");
        return;
    }
    if (ui.lockpg) {
        lock_knob(k, e);
        return;
    }
    if (ui.trickpg) {
        trick_knob(k, e);
        return;
    }
    if (steps_page(ui.page) && ui.held) {
        step_knob(k, e);
        return;
    }
    switch (ui.page) {
    case P_THROWS:
        if (k == 0)
            set_tp(AUX_PUNCH, TP_E1, clampi(proj.trk[AUX_PUNCH].par[TP_E1] + (e > 0 ? 1 : -1), 0, 1));
        return;
    case P_MODE: mode_knob(k, e); return;
    case P_MACH:
#if MOD_SONG
        mach_knob(k, e);
#endif
        return;
    case P_ARRANGE: arrange_knob(k, e); return;
    case P_SONG: song_knob(k, e); return;
    case P_STEPS: steps_knob(k, e); return;
    case P_BAR: bar_knob(k, e); return;
    case P_MASTER: case P_MASTER2: case P_MASTER3: master_knob(k, e); return;
    case P_SETUP: setup_knob(k, e); return;
    case P_STATUS: debug_knob(k, e); return;
    case P_GLFO: glfo_knob(k, e); return;
    default: break;
    }
    if (fx_page(ui.page)) {                      /* an effect's knobs: the effect track's own */
        int ft = ui.page == P_FX1 ? AUX_FX1 : AUX_FX2;
        set_tp(ft, TP_E1 + k, fx_turned(ft, TP_E1 + k, e));
        return;
    }
    if (ui.page == P_SENDS) {
        trk = inst_trk();
        p = tp_page_param(P_SENDS, k, trk);
        if (p < 0)
            return;
        set_tp(trk, p, proj.trk[trk].par[p] + (int)e);
        if (seq.rec && playing() && trk == sel_trk())
            seq_rec_knob(&seq, trk, p, proj.trk[trk].par[p]);
        return;
    }
    if (ui.page == P_CHARACTER) {                /* the instrument's (an effect track selected: the last one played) */
        trk = inst_trk();
        p = tp_page_param(P_CHARACTER, k, trk);
        if (p < 0)
            return;
        set_tp(trk, p, proj.trk[trk].par[p] + (int)e);
        if (seq.rec && playing() && trk == sel_trk())
            seq_rec_knob(&seq, trk, p, proj.trk[trk].par[p]);
        return;
    }
    if (is_aux(trk) && ui.page != P_MIX) {
        aux_knob(trk, k, e);
        return;
    }
    if (ui.page >= P_PLAYERS && ui.page <= P_PLAYERS4 && !is_aux(trk)) {
        if (ui.page == P_PLAYERS && k == 0 && is_drum(trk)) {   /* a kit's player: off, euclid, stars (not arp, strum, hold) */
            set_tp(trk, TP_PLAYER, plp_kit_step(pl_type(trk), (int)e));
            return;
        }
        if (ui.page == P_PLAYERS && k == 0) {   /* a synth's player: its selectable list (no reserved or stub slot), a step a detent */
            int v = pl_type(trk);                /* (from the player in force: a machine scene's, seq/mach.h) */
            for (int32_t n = e < 0 ? -e : e; n > 0; n--)
                v = plp_synth_step(v, (int)e);
            set_tp(trk, TP_PLAYER, v);
            return;
        }
        if (plp_is_gen(pl_type(trk))) {      /* (K1 of the first page returned above) */
            gen_knob(trk, k, e);
            return;
        }
    }
    p = tp_page_param(ui.page, k, trk);
    if (p < 0)
        return;
#if MOD_SONG && SONG_LIVE
    if (ui.page >= P_PLAYERS && ui.page <= P_PLAYERS4 && arp_style_par(trk, p)) {
        say(p == TP_P1 ? "SPEED" : p == TP_P2 ? "PATTERN" : "RANGE", "the style's lead");   /* (inert: pages.c arp_style_par) */
        return;
    }
#endif
    set_tp(trk, p, knob_to(tp_info_par(p, par_shown(trk)), proj.trk[trk].par[p], (int)e));
    if (seq.rec && playing() && !is_aux(trk) && p != TP_PLAYER)   /* (a player change is not motion to record: U7) */
        seq_rec_knob(&seq, trk, p, proj.trk[trk].par[p]);
}
static void knob(int k, int32_t e)               /* a knob turned by hand: what it changes goes out as its CC */
{
    uint8_t was = cc_hand;
    cc_hand = 1;
    knob_do(k, e);
    cc_hand = was;
}
static void presets(int32_t e)
{
    int trk = sel_trk(), d = e > 0 ? 1 : -1;
    char t[24];
    if (lst.open) {
        list_sel();
        return;
    }
    if (ui.page >= P_PLAYERS && ui.page <= P_PLAYERS4 && !is_aux(trk) &&
        plp_preset(pl_kind(trk), pl_type(trk), ui.page - P_PLAYERS) == PLP_GEN) {
        gen_preset(trk, d);                          /* the generator's: sound design stays apart from sequencing */
        return;
    }
    switch (ui.page) {
    case P_ARRANGE:
        scene_go(scene_next(d), SCENE_BAR);
        break;
    case P_SONG:
        song_knob(0, d);
        break;
    case P_STEPS: case P_BAR:
        if (is_drum(trk) && ui.held && kit_mask(&tpat(trk)->st[step_shown(ui.held_first)])) {
            uint32_t m = kit_mask(&tpat(trk)->st[step_shown(ui.held_first)]);   /* a step held: its sounds in turn
                                                                                  * (the knobs reach the one shown) */
            int n = ui.dsound % NDRUM;
            do
                n = (n + d + NDRUM) % NDRUM;
            while (!(m >> n & 1u));
            ui.dsound = (uint8_t)n;
            ui.held_used = 1;
            say("SOUND", DL_SOUND_NAME[ui.dsound]);
        } else if (is_drum(trk)) {
            ui.dsound = (uint8_t)((ui.dsound + d + DL_NSOUND) % DL_NSOUND);
            say("SOUND", DL_SOUND_NAME[ui.dsound]);
        } else if ((ui.btn >> B_SEQ & 1u) && !is_aux(trk))   /* SEQ held (the keys a keyboard): the track's sound */
            preset_step(trk, d);
        else if (is_seqt(trk))
            pattern_pick(trk, cur_pat(trk) + d);
        break;
    case P_MIX:
        track_step(d);
        break;
    case P_FX1: case P_FX2:
        fx_pick(ui.page == P_FX1 ? AUX_FX1 : AUX_FX2, d);
        break;
    case P_CHARACTER:                            /* the character's type */
        trk = inst_trk();
        {
            const uint8_t *par = proj.trk[trk].par;
            set_tp(trk, TP_CTYPE, (par[TP_CTYPE] + d + NCT) % NCT);
            say("CHARACTER", tp_info_par(TP_CTYPE, par)->names[par[TP_CTYPE] % NCT]);
        }
        break;
    case P_FILTER: case P_KITF:                  /* the filter type (a kit: the key's; Kit filter: the bus on / off) */
        if (!is_aux(trk)) {
            const uint8_t *par = proj.trk[trk].par;
            int q = ftype_param(trk, ui.page), n = tp_info_par(q, par)->hi + 1;
            if (is_drum(trk) && q == TP_FTYPE) {
                set_tp(trk, TP_FTYPE, par[TP_FTYPE] == FT_DYNAMIC ? FT_LP24 : FT_DYNAMIC);
                say("KIT FILTER", par[TP_FTYPE] == FT_DYNAMIC ? "on" : "off");
                break;
            }
            set_tp(trk, q, (par[q] + d + n) % n);
            say("FILTER", tp_info_par(q, par)->names[par[q] % n]);
        }
        break;
    case P_THROWS:
        break;
    default:
        if (is_fx(trk))
            fx_pick(trk, d);
        else if (is_drum(trk) && (ui.page == P_ENGINE || ui.page == P_PLAY || ui.page == P_PLAY2 || ui.page == P_ENV ||
                                  ui.page == P_SENDS)) {
            ui.dsound = (uint8_t)((ui.dsound + d + DL_NSOUND) % DL_NSOUND);
            say("KEY", DL_SOUND_NAME[ui.dsound]);
        } else if (!is_aux(trk) && ui.page >= P_ENGINE && ui.page <= P_PLAYERS4)
            preset_step(trk, d);
        (void)t;
        break;
    }
}

/* ------------------------------------------------------------- lists --- */
static void ask(const char *q, void (*yes)(void))
{
    uint32_t i;
    for (i = 0; i < sizeof ui.ask_q - 1u && q[i]; i++)
        ui.ask_q[i] = q[i];
    ui.ask_q[i] = 0;
    ui.ask = 1;
    ui.ask_yes = yes;
    ui.ask_no = 0;
    ui.msg_until = plat_ms();
}
static void ask_end(int yes)
{
    void (*f)(void) = ui.ask_yes, (*n)(void) = ui.ask_no;
    ui.ask = 0;
    ui.ask_yes = 0;
    ui.ask_no = 0;
    if (yes) {
        lst.open = 0;
        if (f)
            f();
    } else if (n)
        n();
}
/* each button's list (GLO's Setup its own) opens on the row used last: the row itself, found again by what it is
 * (rows come and go: PASTE after a COPY), until the FM-1 is switched off */
static struct { const char *name; uint8_t kind, id, ok; } lst_mem[NPAGE_BTN + 1];
static const char *list_sec;                    /* the reader: the section it named last (said again on entering
                                                 * another) */
static int list_key(void)                         /* -1: not kept (a held step's list, a Bluetooth list) */
{
    if (lst.bt || (MOD_SONG && ui.idea) || (steps_page(ui.page) && ui.held && is_seqt(sel_trk())))
        return -1;
    return list_is_setup(ui.page) ? (int)NPAGE_BTN : page_group(ui.page);
}
static void list_mark(void)
{
    int k = list_key();
    if (k < 0 || !lst.n)
        return;
    lst_mem[k].name = lst.row[lst.sel].name;
    lst_mem[k].kind = lst.row[lst.sel].kind;
    lst_mem[k].id = lst.row[lst.sel].id;
    lst_mem[k].ok = 1;
}
static int list_pickable(int r) { return lst.row[r].kind != LK_NOTE && lst.row[r].kind != LK_HEAD; }
/* the engine picker's next engine from `from`, d steps (+-1) on, clamped; an absent engine (synth.h eg_absent: sample and slice,
 * removed by cut 1) is never offered (project.c loads a stored one as knit) */
static int eg_step(int from, int d)
{
    int n = from, s = d < 0 ? -1 : 1;
    for (int k = d < 0 ? -d : d; k > 0; k--) {
        int m = n + s;
        while (eg_absent(m))
            m += s;
        if (m < 0 || m >= NENGINE)
            break;
        n = m;
    }
    return n;
}
static void list_open(void)
{
    int a = -1, k;
    lst.open = 1;
    lst.bt = 0;
    ui.idea = 0;
    lst.sel = lst.top = 0;
    list_sec = 0;
    ui.pick_engine = proj.trk[sel_trk()].par[TP_ENGINE] % NENGINE;
    if (is_fx(sel_trk()))
        ui.pick_fx = proj.trk[sel_trk()].par[TP_ENGINE] % NFXPICK;
    if (fx_page(ui.page))
        ui.pick_fx = proj.trk[ui.page == P_FX1 ? AUX_FX1 : AUX_FX2].par[TP_ENGINE] % NFXPICK;
    if ((ui.page == P_ARRANGE || ui.page == P_SONG || ui.page == P_MODE || ui.page == P_MACH) && proj_slot < NPROJ)   /* LOAD and SAVE TO start on the slot open */
        ui.pick_slot = ui.pick_save = proj_slot;
    list_build();
    if (!lst.n) {
        lst.open = 0;
        say_no("LIST", "nothing here");
        return;
    }
    k = list_key();
    if (k >= 0 && lst_mem[k].ok)                 /* the row used last */
        for (int r = 0; r < lst.n && a < 0; r++)
            if (lst.row[r].kind == lst_mem[k].kind && lst.row[r].id == lst_mem[k].id &&
                (lst.row[r].name == lst_mem[k].name || s_eq(lst.row[r].name, lst_mem[k].name)))
                a = r;
    for (int r = 0; r < lst.n && a < 0; r++)     /* or the first row (the actions first, the knobs after) */
        if (list_pickable(r))
            a = r;
    lst.sel = (uint8_t)(a < 0 ? 0 : a);
    list_scroll(1);
}
static void list_move(int d)
{
    int s = lst.sel, t, dir = d > 0 ? 1 : -1;
    list_build();
    if (!lst.n)
        return;
    t = clampi(s + d, 0, lst.n - 1);
    while (t > 0 && t < lst.n - 1 && !list_pickable(t))   /* (a section's name, a Bluetooth list's first line: never
                                                         * picked) */
        t += dir;
    if (!list_pickable(t))
        t = s < lst.n ? s : lst.n - 1;
    for (int r = 0; r < lst.n && !list_pickable(t); r++)
        if (list_pickable(r))
            t = r;
    lst.sel = (uint8_t)t;
    list_scroll(0);
    list_mark();
}
static int list_follow_trk(void)
{
    const char *nm = lst.row[lst.sel].name;
    if (nm[0] == 'T' && nm[1] >= '1' && nm[1] <= '8' && nm[2] == ' ')
        return nm[1] - '1';
    return sel_trk();
}
/* a factory kit the KIT list skips: a style kit's twin with the synthesized hats (gen_kits.py), while the resource region's
 * 909 cymbals are there (it is the fallback a scene gets without them: style_apply) */
static int kit_hidden(int k) { return k >= 1 && k < NFKITS && GKIT_SYN(k - 1) && d909_res_ok(); }
static void list_change_do(int32_t e)
{
    int d = e > 0 ? 1 : -1;
    list_build();
    if (!lst.n)
        return;
    switch (lst.row[lst.sel].kind) {
    case LK_KNOB: {
        uint8_t keep = ui.page;
        ui.page = (uint8_t)(lst.row[lst.sel].id >> 2);
        knob(lst.row[lst.sel].id & 3, e);
        ui.page = keep;
        ui.touched = -1;
        break;
    }
    case LK_PICK:
        switch (lst.row[lst.sel].id) {
        case A_ENGINE: ui.pick_engine = (uint8_t)eg_step(ui.pick_engine, d); break;
        case A_CLEAR: ui.pick_clear = (uint8_t)clampi(ui.pick_clear % 3u + d, 0, 2); break;
        case A_ROTATE: case A_SHIFT: {           /* how far: never 0 (left / down past 1 goes to -1) */
            int8_t *v = lst.row[lst.sel].id == A_ROTATE ? &ui.pick_rot : &ui.pick_shift;
            int m = lst.row[lst.sel].id == A_ROTATE ? 16 : 24, n = pick_amount(*v) + d;
            if (n == 0)
                n = d;
            *v = (int8_t)clampi(n, -m, m);
            break;
        }
        case A_PASTE: ui.pick_paste = (uint8_t)(d > 0); break;
#if SIG_BUILT
        case A_SIGNATURE: sig_knob(d); break;
#endif
        case A_EFFECT: {
            int t = ui.pick_fx, trk = fx_page(ui.page) ? (ui.page == P_FX1 ? AUX_FX1 : AUX_FX2) : sel_trk();
            for (int tries = 0; tries < NFXPICK; tries++) {
                t = clampi(t + d, 0, NFXPICK - 1);
                if (engine_fx_has(trk - AUX_FX1, t))
                    break;
            }
            if (engine_fx_has(trk - AUX_FX1, t))
                ui.pick_fx = (uint8_t)t;
            break;
        }
        case A_PRESET: ui.pick_preset = (uint16_t)((ui.pick_preset + d + NPRESETS) % (NPRESETS ? NPRESETS : 1)); break;
        case A_SAVE_PRESET: ui.pick_slot = (uint8_t)((ui.pick_slot + d + NUSER_PRESETS) % NUSER_PRESETS); break;
        case A_KIT:
            for (int n = 0; n < NKITS; n++) {    /* (past the hidden ones) */
                ui.pick_kit = (uint8_t)((ui.pick_kit + d + NKITS) % NKITS);
                if (!kit_hidden(ui.pick_kit))
                    break;
            }
            break;
        case A_SAVE_KIT: ui.pick_kslot = (uint8_t)((ui.pick_kslot + d + NUSER_KITS) % NUSER_KITS); break;
        case A_LOAD_PROJ: ui.pick_slot = (uint8_t)((ui.pick_slot + d + NPROJ) % NPROJ); break;
        case A_SAVE_TO: ui.pick_save = (uint8_t)((ui.pick_save + d + NPROJ) % NPROJ); break;
        case A_USB_AUDIO:
            if (proj.usb_full != (uint8_t)(d > 0)) {
                proj.usb_full = (uint8_t)(d > 0);
                mark_dirty();
            }
            break;
        case A_BT_AUDIO:
            if (bt.want != (uint8_t)(d > 0))
                bt_audio_set(d > 0);
            break;
#if FM1B_BLE_MIDI
        case A_BT_MIDI:
            if (bt.midi != (uint8_t)(d > 0))
                bt_midi_set(d > 0);
            break;
#endif
        case A_BT_FORGET: {
            int n = 0;
            while (n < 4 && BTA(known)(n, 0))
                n++;
            ui.pick_bt = (uint8_t)(n ? (ui.pick_bt + d + n) % n : 0);
            break;
        }
#if FM1B_USB_HOST
        case A_USB_HOST:                         /* (not saved: every start is the computer's, as the update needs) */
            plat_usb_host(d > 0);
            break;
#endif
        case A_AUTOSAVE:                         /* (saved at once when stopped: off, nothing would save it) */
            proj.rsv[2] = (uint8_t)(d > 0 ? proj.rsv[2] & ~AUTOSAVE_OFF : proj.rsv[2] | AUTOSAVE_OFF);
            mark_dirty();
            if (!playing() && proj_slot < NPROJ)
                save_project(proj_slot);
            break;
        case A_SCENE_AT:
            proj.rsv[2] = (uint8_t)(d > 0 ? proj.rsv[2] | SCENES_AT_END : proj.rsv[2] & ~SCENES_AT_END);
            mark_dirty();
            break;
        case A_LOOP_FREE:
            proj.rsv[2] = (uint8_t)(d > 0 ? proj.rsv[2] | LOOP_FREE : proj.rsv[2] & ~LOOP_FREE);
            seq.loop_free = (uint8_t)((proj.rsv[2] & LOOP_FREE) != 0);
            mark_dirty();
            break;
        case A_COUNT_IN:
            proj.rsv[0] = (uint8_t)clampi(count_in() + d, 0, NCIN - 1);
            mark_dirty();
            break;
        case A_THEME:
            theme_step(d);
            mark_dirty();
            break;
#if MOD_LARGETYPE                                /* (a module: tools/mods.py) */
        case A_LARGE_TYPE:                       /* (its faces from the resource region: "on: reinstall" without it) */
            large_type_set(d > 0);
            mark_dirty();
            break;
#endif
        case A_PLAYMODE: {
            int t = sel_trk(), q = TP_DRUM(ui.dsound % DL_NSOUND, DP_MODE);
            set_tp(t, q, clampi(proj.trk[t].par[q] + d, 0, NPM - 1));
            break;
        }
        case A_FTYPE: {                          /* (a kit: the key's, KEY FILTER) */
            int t = sel_trk(), q = is_drum(t) ? TP_DRUM(ui.dsound % DL_NSOUND, DP_FTYPE) : ftype_param(t, ui.page);
            set_tp(t, q, clampi(proj.trk[t].par[q] + d, 0, tp_info_par(q, proj.trk[t].par)->hi));
            break;
        }
        case A_KIT_FILTER:                       /* the kit's bus: on (dynamic) / off */
            set_tp(sel_trk(), TP_FTYPE, d > 0 ? FT_DYNAMIC : FT_LP24);
            break;
        case A_FX_HP: case A_FX_LP: case A_FX_SEND: case A_FX_WIDTH: {
            int ft = ui.page == P_FX2 ? AUX_FX2 : AUX_FX1, id = lst.row[lst.sel].id;
            int q = id == A_FX_HP ? TP_FENV : id == A_FX_LP ? TP_CUT : id == A_FX_WIDTH ? TP_FX_WIDTH : TP_SEND2;
            set_tp(ft, q, proj.trk[ft].par[q] + (int)accel(EN_ALGO, e));
            break;
        }
        case A_MIDI_OUT:
            set_tp(sel_trk(), TP_CHAN, d > 0);
            break;
        case A_MIDI_CC: {                        /* a MIDI track's knob's CC, 0..119 ("KNOB 3 CC") */
            int k = lst.row[lst.sel].name[5] - '1', p = midi_cc_par(k & 7);
            set_tp(sel_trk(), p, clampi(proj.trk[sel_trk()].par[p] + (int)accel(EN_ALGO, e), 0, NMIDI_CC - 1));
            break;
        }
        case A_FOLLOW: {
            int t = list_follow_trk();
            int m = proj.trk[t].par[TP_BRAIN] % NBM;
            do                                   /* (owner decision 2) a generator ignores harmony and ch. deg: not
                                                  * offered while one plays the track; a value stored is kept */
                m = (m + (d < 0 ? -1 : 1) + NBM) % NBM;
            while (plp_is_gen(pl_type(t)) && (m == BM_HARMONY || m == BM_DEGREE));
            set_tp(t, TP_BRAIN, m);
            break;
        }
        case A_PUMP_BY: case A_PUMP_REL: case A_PUMP_ACC: case A_LEVEL: {   /* the master out page's list */
            int id = lst.row[lst.sel].id;
            int m = id == A_PUMP_BY ? MS_PUMP_BY : id == A_PUMP_REL ? MS_PUMP_REL : id == A_PUMP_ACC ? MS_PUMP_ACC : MS_LEVEL;
            int v = clampi(proj.master[m] + (m == MS_PUMP_REL || m == MS_LEVEL ? (int)accel(EN_ALGO, e) : d), 0,
                           master_max(m));
            if (v != proj.master[m]) {
                undo_master();
                proj.master[m] = (uint8_t)v;
                engine_master(m, v);
                cc_out_master(m);
                mark_dirty();
            }
            break;
        }
        case A_CC_OUT:
            proj.rsv[2] = (uint8_t)(d > 0 ? proj.rsv[2] & ~CC_OUT_OFF : proj.rsv[2] | CC_OUT_OFF);
            mark_dirty();
            break;
        case A_SCENES_OUT:
            proj.rsv[2] = (uint8_t)(d > 0 ? proj.rsv[2] | SCENES_OUT : proj.rsv[2] & ~SCENES_OUT);
            mark_dirty();
            break;
        case A_CC_IN:
            proj.rsv[3] = (uint8_t)(d > 0 ? proj.rsv[3] | CC_IN_ENDLESS : proj.rsv[3] & ~CC_IN_ENDLESS);
            mark_dirty();
            break;
        default: break;
        }
        break;
    default:
        break;
    }
}
static void list_change(int32_t e)               /* a SEL list row changed by hand: its CC (if any) goes out too */
{
    uint8_t was = cc_hand;
    cc_hand = 1;
    list_change_do(e);                            /* (calls knob() for LK_KNOB rows: its own wrapper leaves cc_hand be) */
    cc_hand = was;
}
static void act_clear_notes(void)
{
    tpat_t *tp = tpat(sel_trk());
    undo_keep();
    for (int i = 0; i < NSTEP; i++) {
        memset(&tp->st[i], 0, sizeof tp->st[i]);
        tp->st[i].vel = 100;
    }
    for (int k = 0; k < NLANE; k++)                /* (a kit's steps' notes: their tunes, their sounds' velocities) */
        if (pats.lane[k].used && pats.lane[k].trk == sel_trk() && pats.lane[k].pat == cur_pat(sel_trk()) &&
            lane_is_note(pats.lane[k].param))
            lane_clear(pats.lane, k);
    mark_dirty();
}
static void act_clear_locks(void)
{
    undo_keep();
    pattern_clear_locks(pats.lane, sel_trk(), cur_pat(sel_trk()));
    mark_dirty();
}
/* a track's kind for PASTE: the synth tracks share one, a kit, each aux track its own (each reads a step's notes its way) */
static int pat_kind(int trk) { return is_drum(trk) ? NSEQT : trk < NTRK ? 0 : trk; }
/* PASTE: the pattern copied, its steps and its lanes (locks, motion, a kit's tunes) over this one's */
static void act_paste_pat(void)
{
    int trk = sel_trk(), pt = cur_pat(trk), full = 0;
    if (clip_trk == trk && clip_pat == pt) {
        say("PASTED", "pattern");
        return;
    }
    if (pat_kind(clip_trk) != pat_kind(trk)) {
        say_no("CAN'T PASTE", is_drum(clip_trk) ? "a kit's pattern" : is_drum(trk) ? "on a kit" : "on this track");
        return;
    }
    undo_keep();
    pats.pat[trk][pt] = pats.pat[clip_trk][clip_pat];
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == trk && pats.lane[k].pat == pt)
            lane_clear(pats.lane, k);
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == clip_trk && pats.lane[k].pat == clip_pat) {
            int d = lane_alloc(pats.lane, trk, pt, pats.lane[k].param);
            if (d >= 0)
                memcpy(pats.lane[d].val, pats.lane[k].val, NSTEP);
            else
                full = 1;
        }
    mark_dirty();
    if (full)
        say_no("PASTED, LOCKS FULL", "some locks left out");
    else
        say("PASTED", "pattern");
}
/* N steps of the copied pattern from FROM onto this pattern's AT, with their locks (a lane of this pattern the copy
 * has not: those steps unlocked); locks_only: the locks and motion alone (not a kit's tunes: they are notes).
 * Returns 0 when a lock found no lane free */
static int paste_steps(int trk, int pt, int at, int from, int n, int locks_only)
{
    tpat_t *dst = &pats.pat[trk][pt];
    const tpat_t *src = &pats.pat[clip_trk][clip_pat];
    int ok = 1;
    for (int k = 0; k < NLANE; k++) {
        lane_t *l = &pats.lane[k];
        if (l->used && l->trk == trk && l->pat == pt && !lane_is_pool(l->param) &&
            !(locks_only && lane_is_note(l->param)))
            for (int i = 0; i < n && at + i < NSTEP; i++)
                if (!(clip_trk == trk && clip_pat == pt && at + i >= from && at + i < from + n))
                    l->val[at + i] = LOCK_NONE;
    }
    for (int k = 0; k < NLANE; k++) {
        const lane_t *l = &pats.lane[k];
        int d;
        if (!l->used || l->trk != clip_trk || l->pat != clip_pat || lane_is_pool(l->param) ||
            (locks_only && lane_is_note(l->param)))
            continue;
        d = lane_alloc(pats.lane, trk, pt, l->param);
        if (d < 0) {
            ok = 0;
            continue;
        }
        for (int i = 0; i < n && at + i < NSTEP && from + i < NSTEP; i++)
            pats.lane[d].val[at + i] = l->val[from + i];
    }
    if (!locks_only)
        for (int i = 0; i < n && at + i < NSTEP && from + i < NSTEP; i++)
            dst->st[at + i] = src->st[from + i];
    return ok;
}
/* PASTE BAR (onto the bar shown, the pattern made long enough), PASTE STEP (onto each step held), PASTE LOCKS ONLY
 * (what was copied, its locks alone: a pattern's all of them) */
static void act_paste(int locks_only)
{
    int trk = sel_trk(), pt = cur_pat(trk), ok = 1;
    ui.held_used = 1;                            /* (a step held: its release writes nothing) */
    if (pat_kind(clip_trk) != pat_kind(trk)) {
        say_no("CAN'T PASTE", is_drum(clip_trk) ? "a kit's steps" : is_drum(trk) ? "on a kit" : "on this track");
        return;
    }
    undo_keep();
    if (clip_kind == CK_STEP) {
        for (int i = 0; i < 16; i++)
            if (ui.held >> i & 1u)
                ok &= paste_steps(trk, pt, step_shown(i), clip_from, 1, locks_only);
        ui.held_used = 1;
    } else if (clip_kind == CK_BAR) {
        tpat_t *tp = tpat(trk);
        ok = paste_steps(trk, pt, ui.bar * 16, clip_from, 16, locks_only);
        if (!locks_only && tp->len < (ui.bar + 1) * 16)
            tp->len = (uint8_t)((ui.bar + 1) * 16);
    } else
        ok = paste_steps(trk, pt, 0, 0, NSTEP, 1);
    mark_dirty();
    if (!ok)
        say_no("PASTED, LOCKS FULL", "some locks left out");
    else
        say("PASTED", locks_only ? "locks" : clip_kind == CK_BAR ? "bar" : "step");
}
static void act_rotate(int d)
{
    tpat_t *tp = tpat(sel_trk());
    int trk = sel_trk(), pt = cur_pat(trk), n = tp->len;
    step_t keep;
    if (n < 2)
        return;
    undo_keep();
    if (d > 0) {
        keep = tp->st[n - 1];
        for (int i = n - 1; i > 0; i--)
            tp->st[i] = tp->st[i - 1];
        tp->st[0] = keep;
    } else {
        keep = tp->st[0];
        for (int i = 0; i + 1 < n; i++)
            tp->st[i] = tp->st[i + 1];
        tp->st[n - 1] = keep;
    }
    for (int l = 0; l < NLANE; l++)
        if (pats.lane[l].used && pats.lane[l].trk == trk && pats.lane[l].pat == pt && !lane_is_pool(pats.lane[l].param)) {
            uint8_t *v = pats.lane[l].val, k;
            if (d > 0) {
                k = v[n - 1];
                for (int i = n - 1; i > 0; i--)
                    v[i] = v[i - 1];
                v[0] = k;
            } else {
                k = v[0];
                for (int i = 0; i + 1 < n; i++)
                    v[i] = v[i + 1];
                v[n - 1] = k;
            }
        }
    mark_dirty();
}
/* pattern `from` of trk, with its locks, motion and loop, over pattern `to` (whose own locks go). 1: some locks left out (the lanes are full) */
static int pat_copy(int trk, int from, int to)
{
    int full = 0;
    pats.pat[trk][to] = pats.pat[trk][from];
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == trk && pats.lane[k].pat == to)
            lane_clear(pats.lane, k);
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == trk && pats.lane[k].pat == from) {
            int d = lane_alloc(pats.lane, trk, to, pats.lane[k].param);
            if (d >= 0)
                memcpy(pats.lane[d].val, pats.lane[k].val, NSTEP);
            else
                full = 1;
        }
    return full;
}
/* the track's Euclid record as euclid_bake wants it (euclid.h: gen_eu_t) */
static void bake_cfg(const ge_euclid_t *e, gen_eu_t *c)
{
    memset(c, 0, sizeof *c);
    for (int g = 0; g < GEN_NEU; g++) {
        c->g[g].en = e->g[g].on;
        c->g[g].pulses = e->g[g].pulses;
        c->g[g].steps = e->g[g].steps;
        c->g[g].rot = e->g[g].rot;
        c->g[g].note = e->g[g].note;
        c->g[g].vel = e->g[g].vel;
    }
    c->logic = e->logic;
    c->replace = e->replace;                         /* a pure Euclid step takes the pattern's note length: the writer has no gate */
}
/* the pitch a step's note sounds now (seq_step_pitch: the brain, the TONALITY trick), for the bake's same-pitch rule */
static int bake_fin(void *ctx, int cell, const step_t *st, int note)
{
    (void)cell;
    return seq_step_pitch(&seq, *(const int *)ctx, st, note);
}
/* G7: the bake freezes what is heard over the loop window (euclid_bake), then turns Euclid off (bake_player_off: when the
 * pattern baked into plays; the page falls back as for a K1 turn); the undo stage carries the player byte, so undo puts
 * the steps back and Euclid on. src >= 0: the destination first becomes a copy of pattern src (its steps, locks, motion
 * and loop: what plays under Euclid), after the undo snapshot. A dry run on what will be baked comes first: NOTHING TO
 * BAKE (no pulse sounds and nothing would be removed) leaves everything, the undo included, as it was, and Euclid on.
 * Returns 1 when it baked (2: some locks left out of the copy), 0 when not */
static int bake_run(int trk, int pt, int src)
{
    tpat_t *d = &pats.pat[trk][pt];
    step_t *from = pats.pat[trk][src >= 0 ? src : pt].st;
    ge_euclid_t e;
    gen_eu_t c;
    euclid_stats_t stt;
    euclid_bake_opt_t op;
    char t[32], *q;
    int lf, le, full = 0, kit = is_drum(trk), tk = trk;
    bake_wait_poll(1);                               /* (another bake's wait: done first) */
    ge_euclid_get(pats.gen.rec[trk], kit, &GENV, &e);
    bake_cfg(&e, &c);
    op.fin = kit ? 0 : bake_fin;
    op.ctx = &tk;
    op.dry = 1;
    pat_loop(&pats.pat[trk][src >= 0 ? src : pt], &lf, &le);   /* G7: each generator tiles on its own length, all restart at the loop end */
    euclid_bake(from, lf, le, &c, kit, &op, &stt);
    if (!stt.pulses && !stt.removed) {               /* (nothing to bake: nothing touched, the undo kept) */
        say_no("NOTHING TO BAKE", "turn one on");
        return 0;
    }
    undo_pat_gen(trk, pt);
    if (src >= 0)
        full = pat_copy(trk, src, pt);
    op.dry = 0;
    euclid_bake(d->st, lf, le, &c, kit, &op, &stt);
    bake_player_off(trk, pt);                        /* Euclid off: the steps alone now play what was heard */
    mark_dirty();
    q = s_cat(num_s(stt.added, t), " notes");
    if (stt.dropped)
        s_cat(num_s(stt.dropped, s_cat(q, ", ")), " dropped");
    say("BAKED", t);
    return full ? 2 : 1;
}
static void act_bake(void)                           /* BAKE TO STEPS: the pattern playing on this track */
{
    int trk = sel_trk();
    if (!is_aux(trk) && plp_is_euclid(pl_type(trk)))
        bake_run(trk, cur_pat(trk), -1);
}
/* BAKE TO NEW PATTERN: what is heard (the pattern playing and Euclid) into the first empty pattern (KEEP AS PATTERN's
 * idiom), which the track then plays: stopped, at once, Euclid off; playing, cued to the bar as KNOB 1's pick, and Euclid
 * goes off when it lands (bake_wait_poll). The pattern playing is left as it was. Its undo goes back to it, Euclid on (at
 * the bar while the new one plays) */
static void act_bake_new(void)
{
    int trk = sel_trk(), to = -1, sc = cur_scene(), r;
    char t[8];
    if (is_aux(trk) || !plp_is_euclid(pl_type(trk)))
        return;
    for (int p = 0; p < NPATT && to < 0; p++) {
        int empty = 1;
        for (int i = 0; i < NSTEP && empty; i++)
            empty = step_empty(&pats.pat[trk][p].st[i]);
        if (empty && p != cur_pat(trk) && !bake_target(trk, p))
            to = p;
    }
    if (to < 0) {
        say_no("NO EMPTY PATTERN", "clear one first");
        return;
    }
    r = bake_run(trk, to, cur_pat(trk));
    if (!r)
        return;                                      /* (the message says why) */
    undo.u.p.sc = (uint8_t)sc;                       /* (bake_run's stage: its undo puts the scene's pattern back) */
    undo.u.p.spat = pats.scene[sc].pat[trk];
    scene_pat_go(sc, trk, to);
    num_s((uint32_t)to + 1u, s_cat(t, "P"));
    if (r == 2)
        say_no("BAKED, LOCKS FULL", "some locks left out");
    else
        say("BAKED TO", t);
}
#if MOD_SONG
/* ---- BAKE SCENE TRACK (the song machine: spec S4 and section 3 "Bake"; seq.h seq_bake_arm) ----
 * A machine scene's track (1-4) whose player runs: its next loop recorded by the sequencer into the track's first free
 * pattern, which the scene then plays from the bar line that ends the loop, its player off there (the baked byte, set by the
 * sequencer on that line so no step is missed), for this scene only. Here: the pattern made ready, the arm; the outcome
 * (bake_scene_poll, every frame): the scene's pattern byte and one undo stage (the pattern empty again, its locks gone,
 * live again: bake_scene_swap), or, lost, the pattern put back */
static struct {
    uint8_t trk, pat, sc, hdr[8];                       /* the bake armed: its track, pattern and scene, the pattern's header
                                                        * before (its steps were empty: the undo's and a loss's pattern) */
#if SIG_BUILT
    uint8_t p5, hdr5[8];                                /* a signature scene's track 1: track 5's pattern for the pack lanes
                                                        * + 1 (0 none), its header before */
#endif
} bks;
_Static_assert(sizeof(tpat_t) - offsetof(tpat_t, len) == sizeof bks.hdr, "a pattern's header after its steps: 8 bytes");
#if FUG_BAKE
static int fbake_keeps(int t, int p);            /* (an undone BAKE FUGUE's pattern: below) */
#endif
#if SIG_BUILT
/* pattern p of track trk is a scene's: one plays it (the scenes in use, the one playing, a cue), a machine scene has it
 * baked, or (track 5's) a machine scene goes back to it from a signature bake */
static int bake_pat_held(int trk, int p)
{
    int i;
    if (p == cur_pat(trk) || p == seq.pcue[trk])
        return 1;
    for (i = 0; i < NSCENE; i++)
        if ((pats.scene[i].used || i == cur_scene()) && pats.scene[i].pat[trk] == p)
            return 1;
    for (i = 0; i < MACH_NSC; i++)
        if ((trk < MACH_NTRK && mach_scene(&pats.mach, i) && pats.mach.sc[i].trk[trk].baked == p + 1) ||
            (trk == MACH_SIG_TRK && mach_sig_pre(&pats.mach, i) == p + 1))
            return 1;
    return 0;
}
/* ... free for a bake: no scene's (bake_pat_held), no undone BAKE FUGUE's (fbake_keeps), no step holds a note or a
 * trick, no lane is its */
static int bake_pat_free(int trk, int p)
{
    int i;
    if (bake_pat_held(trk, p))
        return 0;
#if FUG_BAKE
    if (fbake_keeps(trk, p))                      /* (fg T16 fix2, re-review n-3: an undone BAKE FUGUE's
                                                  * pattern; fugue merge) */
        return 0;
#endif
    for (i = 0; i < NSTEP; i++)
        if (step_slot_set(&pats.pat[trk][p], i))
            return 0;
    for (i = 0; i < NLANE; i++)
        if (pats.lane[i].used && pats.lane[i].trk == trk && pats.lane[i].pat == p)
            return 0;
    return 1;
}
#else
/* pattern p of track trk is free for a bake: no scene plays it (the scenes in use, the one playing, a cue), no machine scene
 * has it baked, no step holds a note or a trick, no lane is its; fg T16 fix2 (re-review n-3): nor does an undone BAKE
 * FUGUE keep it for its redo or to empty at its line (fbake_keeps), whose emptying would take a new bake's pattern with it
 * (its steps and its header): a voice that played nothing in that bake leaves a pattern with no step */
static int bake_pat_free(int trk, int p)
{
    int i;
    if (p == cur_pat(trk) || p == seq.pcue[trk])
        return 0;
#if FUG_BAKE
    if (fbake_keeps(trk, p))
        return 0;
#endif
    for (i = 0; i < NSCENE; i++)
        if ((pats.scene[i].used || i == cur_scene()) && pats.scene[i].pat[trk] == p)
            return 0;
    for (i = 0; i < MACH_NSC; i++)
        if (mach_scene(&pats.mach, i) && pats.mach.sc[i].trk[trk].baked == p + 1)
            return 0;
    for (i = 0; i < NSTEP; i++)
        if (step_slot_set(&pats.pat[trk][p], i))
            return 0;
    for (i = 0; i < NLANE; i++)
        if (pats.lane[i].used && pats.lane[i].trk == trk && pats.lane[i].pat == p)
            return 0;
    return 1;
}
#endif
/* action a would write the pattern a scene bake records into (a pick made it the one shown): refused meanwhile */
static int act_writes_pat(int a);
static int bake_aimed(int a) { return bake_target(sel_trk(), cur_pat(sel_trk())) && act_writes_pat(a); }
/* action a writes the pattern shown (bake_aimed; a machine scene's track on Steps and Bar: steps_locked, Task 14) */
static int act_writes_pat(int a)
{
    switch (a) {
    case A_CLEAR_NOTES: case A_CLEAR_LOCKS: case A_CLEAR_BOTH: case A_CLEAR: case A_CLEAR_BAR: case A_CLEAR_STEP_LOCKS:
    case A_PASTE_PAT: case A_PASTE_BAR: case A_PASTE_STEP: case A_PASTE_LOCKS: case A_PASTE: case A_ROT_FWD: case A_ROT_BACK:
    case A_ROTATE: case A_DOUBLE: case A_DUP_BAR: case A_SHIFT: case A_BAKE: case A_BAKE_NEW:
        return 1;
    default:
        return 0;
    }
}
#if SIG_BUILT
static void sig_pat_wipe(int p, const uint8_t *hdr)  /* track 5's pattern p: no step, no lane, the header hdr (0: as it is) */
{
    tpat_t *d = &pats.pat[MACH_SIG_TRK][p];
    memset(d->st, 0, sizeof d->st);
    if (hdr)
        memcpy(&d->len, hdr, sizeof bks.hdr5);
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == MACH_SIG_TRK && pats.lane[k].pat == p)
            lane_clear(pats.lane, k);
}
static void bake_sig_back(void)                      /* track 5's pack pattern as before the arm (its copy gone) */
{
    if (bks.p5)
        sig_pat_wipe((bks.p5 - 1) % NPATT, bks.hdr5);
    bks.p5 = 0;
    seq.bk_p5 = 0;
}
/* the undo stage about to go (undo_run): a signature bake's, undone, kept track 5's pack pattern off the scene for its redo
 * (bake_scene_swap: grec[3]); with the stage that pattern goes too (emptied, its lanes freed: free for a bake again),
 * unless a scene has it now (bake_pat_held: picked meanwhile). Fix 1, review M-1 */
static void bake_sig_orphan(void)
{
    if (undo.valid && undo.redo && undo.kind == U_PAT && undo.trk == 0 && undo.u.p.gen_ok == 2 && undo.u.p.grec[2] &&
        !bake_pat_held(MACH_SIG_TRK, undo.u.p.grec[3] % NPATT)) {
        sig_pat_wipe(undo.u.p.grec[3] % NPATT, 0);
        hits_gc();
    }
}
/* a signature scene's track-1 bake (act_bake_scene, after track 1's own lanes: they come first, fix 2): track 5's pattern
 * for the pack lanes, a free one made a copy of the scene's track-5 pattern, so its own steps keep playing there (fix 1,
 * review I-1): its steps and locks repeated over the cycle (steps sixteenths), its header with that length; the pack's
 * hits go on top (seq.c bake_hit). The pattern + 1; else why there is none (the bake is refused: fix 2): 0 one the cycle
 * cannot repeat (a step not a sixteenth, a loop inside it, a groove amount, a length the cycle is no multiple of;
 * repeated: a step's A:B condition, a skip or a jump, a key's own hit settings), -1 no pattern free, -2 its locks find
 * no lanes. Its own steps' snapshot goes to seq.bk_own5 (fix 3) */
static int bake_sig_arm(int sc, int steps)
{
    int s5 = pats.scene[sc].pat[MACH_SIG_TRK] % NPATT, own = 0, f, e, len;
    const tpat_t *u = &pats.pat[MACH_SIG_TRK][s5];
    pat_loop(u, &f, &e);
    len = e;
    for (int i = 0; i < NSTEP; i++)
        own |= step_slot_set(u, i);
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == MACH_SIG_TRK && pats.lane[k].pat == s5) {
            own = 1;
            if (steps > len && lane_is_hit(pats.lane[k].param))
                return 0;
        }
    if (own) {
        if (u->scale != TS_1 || f || len != u->len || u->groove || steps % len)
            return 0;
        for (int i = 0; steps > len && i < len; i++) {
            const step_t *q = &u->st[i];
            if (q->cond >= COND_AB || q->comp == SC_JUMP || sc_is_skip(q->comp) || q->comp2 == SC_JUMP || sc_is_skip(q->comp2))
                return 0;
        }
    }
    for (int p = 0; p < NPATT; p++)
        if (bake_pat_free(MACH_SIG_TRK, p)) {
            tpat_t *d = &pats.pat[MACH_SIG_TRK][p];
            memcpy(bks.hdr5, &d->len, sizeof bks.hdr5);
            if (!own)
                pattern_init(d);
            else {
                *d = *u;
                for (int j = 0; j < NSTEP; j++)
                    if (j < steps)
                        d->st[j] = u->st[j % len];
                    else
                        memset(&d->st[j], 0, sizeof d->st[j]);
                for (int k = 0; k < NLANE; k++)
                    if (pats.lane[k].used && pats.lane[k].trk == MACH_SIG_TRK && pats.lane[k].pat == s5) {
                        int l = lane_alloc(pats.lane, MACH_SIG_TRK, p, pats.lane[k].param);
                        if (l < 0) {             /* (no lane left for one of its locks: none, the pattern as it was) */
                            sig_pat_wipe(p, bks.hdr5);
                            return -2;
                        }
                        for (int j = 0; j < NSTEP; j++)
                            pats.lane[l].val[j] = j < steps ? pats.lane[k].val[j % len] : LOCK_NONE;
                    }
            }
            d->len = (uint8_t)steps;
            d->scale = TS_1;
            seq.bk_own5[0] = seq.bk_own5[1] = 0;   /* the copy's own steps, as made (seq.h bk_own5: bake_hit reads them,
                                                  * not the source: fix 3) */
            for (int j = 0; j < steps; j++)
                if (step_slot_set(d, j))
                    seq.bk_own5[j >> 5] |= 1u << (j & 31);
            return p + 1;
        }
    return -1;
}
static int bake_sig_need(int sc)                     /* the lanes track 5's copy takes (bake_sig_arm): its pattern's in scene sc */
{
    int s5 = pats.scene[sc].pat[MACH_SIG_TRK] % NPATT, n = 0;
    for (int k = 0; k < NLANE; k++)
        n += pats.lane[k].used && pats.lane[k].trk == MACH_SIG_TRK && pats.lane[k].pat == s5;
    return n;
}
#endif
static void bake_scene_back(void)                    /* the pattern as before the arm: no step, its header, no lane */
{
    tpat_t *d = &pats.pat[bks.trk][bks.pat];
    memset(d->st, 0, sizeof d->st);
    memcpy(&d->len, bks.hdr, sizeof bks.hdr);
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == bks.trk && pats.lane[k].pat == bks.pat)
            lane_clear(pats.lane, k);
#if SIG_BUILT
    bake_sig_back();
#endif
}
/* a scene's settings about to change under a scene bake waiting or recording in it (a clear, a paste, a reroll): the bake
 * lost first, as a scene change loses it (nothing kept) */
#if FUG_BAKE
/* BAKE FUGUE (fugue Task 13): every live fugue voice of the scene playing (tracks 1-4) recorded together over the next
 * window (fugue_glue.c fug_bake_start: a development cycle's slots 5-6 at THEME 2, 5-8 at THEME 1, 4 bars; fg T14 fix, the
 * owner's seam rule: or the first later one, to the cycle's end, whose wrap has no parallel 5th or 8ve: fug_bake_clean;
 * none: NO CLEAN WINDOW, nothing armed), each into a free pattern of its track (none for one of them, after an undone
 * bake's patterns are freed: PATTERNS FULL, nothing changes); "BAKE AT BAR n" (the window chosen: the scene's bar,
 * counted as its bars play) until it starts; at the line that closes it every voice is baked (the sequencer's land), one
 * undo stage (U_FBAKE). fbk: the bake armed; fbw: a redo waiting for its patterns' cue to land */
static struct { uint8_t on, sc, mask, pat[MACH_NTRK], hdr[MACH_NTRK][8]; } fbk;
static struct { uint8_t on, sc, mask, pat[MACH_NTRK]; } fbw;
static void fbake_empty(int t, int p, const uint8_t *hdr)   /* pattern p of track t: no step, its header as hdr */
{
    tpat_t *d = &pats.pat[t][p % NPATT];
    memset(d->st, 0, sizeof d->st);
    memcpy(&d->len, hdr, sizeof fbk.hdr[t]);
}
static void fbake_back(void)                     /* the patterns as before the arm: no step, their headers */
{
    for (int t = 0; t < MACH_NTRK; t++)
        if (fbk.mask >> t & 1u)
            fbake_empty(t, fbk.pat[t], fbk.hdr[t]);
    fbk.on = 0;
}
/* fg T15 fix (review p-1): pattern p of track t named by a scene (in use, or the one playing) or baked in a machine
 * scene; scene ub's own bake of track t not counted while its un-bake waits for the line (unbake_at_bar) */
static int fbake_named(int t, int p, int ub)
{
    for (int i = 0; i < NSCENE; i++)
        if ((pats.scene[i].used || i == cur_scene()) && pats.scene[i].pat[t] == p)
            return 1;
    for (int i = 0; i < MACH_NSC; i++)
        if (mach_scene(&pats.mach, i) && pats.mach.sc[i].trk[t].baked == p + 1 &&
            !(i == ub && seq.ub_sc == i && seq_ub_waits(&seq, t)))
            return 1;
    return 0;
}
/* pattern p of track t: no scene plays it (in use, playing, cued) and no machine scene has it baked (bake_pat_free's,
 * without its steps and lanes) */
static int fbake_unused(int t, int p) { return p != cur_pat(t) && p != seq.pcue[t] && !fbake_named(t, p, -1); }
/* fg T15 fix (review p-1): an undone BAKE FUGUE's patterns that still played (or were cued, or their un-bake waited)
 * when another stage replaced its stage (fbake_drop's all 1, before the undo's line): emptied as soon as their cue lands
 * (fbake_settle, every frame: fbake_poll), unless a scene names them by then; at a save before that (save_project,
 * autosave) the undo is put in force first (its waiting un-bakes now: ub_flush, the voices live from there; else the
 * project saved would bake them on a scene that plays the pattern before) and they are emptied then, so the project saved
 * holds them as if the bake never happened; a load or a new project forgets them (after_load). fg T16 fix (review I-1):
 * a save ends an undone bake's redo first (fbake_drop's all 1, as a new stage would): its patterns kept for the redo
 * would be saved with their steps, and after the load no undo is left to free them (the redo lost with the load), so
 * every bake, undo, save and load would cost each voice's track a pattern until BAKE FUGUE found none */
static struct { uint8_t mask, sc, pat[MACH_NTRK], hdr[MACH_NTRK][8]; } fbd;
static void fbake_settle(int save)
{
    if (save)
        fbake_drop(1);                           /* (fg T16 fix I-1: the redo ends here; the ones still playing: fbd) */
    if (save && fbd.mask)
        ub_flush(1);
    for (int t = 0; t < MACH_NTRK; t++) {
        int p = fbd.pat[t];
        if (!(fbd.mask >> t & 1u))
            continue;
        if (!save && ((playing() && (p == cur_pat(t) || p == seq.pcue[t])) || seq_ub_waits(&seq, t)))
            continue;                            /* (its cue not landed yet) */
        if (!fbake_named(t, p, -1)) {
            fbake_empty(t, p, fbd.hdr[t]);
            if (undo.valid && undo.kind == U_PAT && undo.trk == t && undo.pt == p)
                undo.valid = 0;                  /* (an edit of it since, the stage now: its pattern gone) */
        }
        fbd.mask = (uint8_t)(fbd.mask & ~(1u << t));
    }
}
/* T13 fix M5: an undone BAKE FUGUE (its stage waiting for its redo) keeps its patterns' steps for that redo; once the redo
 * can no longer come (a new stage replaces it: undo_run; a new BAKE FUGUE wants patterns: act_bake_fugue) the patterns
 * are emptied, their headers as before the bake, so undone bakes never use the patterns up. all 0: only when none of them
 * is in use any more (the undo's bar not come yet: the stage kept, 0); all 1: the ones not in use (the stage goes; fg T15
 * fix p-1: the ones still playing at their line, fbd) */
static int fbake_drop(int all)
{
    if (!undo.valid || !undo.redo || undo.kind != U_FBAKE)
        return 1;
    for (int t = 0; t < MACH_NTRK && !all; t++)
        if (undo.u.fb.mask >> t & 1u && !fbake_unused(t, undo.u.fb.pat[t]))
            return 0;
    for (int t = 0; t < MACH_NTRK; t++) {
        int p = undo.u.fb.pat[t] % NPATT;
        if (!(undo.u.fb.mask >> t & 1u))
            continue;
        if (fbake_unused(t, p))
            fbake_empty(t, p, undo.u.fb.hdr[t]);
        else if (!fbake_named(t, p, undo.u.fb.sc)) {   /* (only its own playing, cue or un-bake left: at its line) */
            fbd.mask = (uint8_t)(fbd.mask | 1u << t), fbd.sc = undo.u.fb.sc, fbd.pat[t] = (uint8_t)p;
            memcpy(fbd.hdr[t], undo.u.fb.hdr[t], sizeof fbd.hdr[t]);
        }
    }
    undo.valid = 0;
    return 1;
}
/* fg T15 fix (review m-3): the undone BAKE FUGUE's voices (its patterns' tracks), 0 none */
static unsigned fbake_held(void) { return undo.valid && undo.redo && undo.kind == U_FBAKE ? undo.u.fb.mask : 0u; }
/* fg T16 fix2 (re-review n-3): pattern p of track t is the undone bake's (kept for its redo) or waits in fbd to be emptied */
static int fbake_keeps(int t, int p)
{
    return (fbake_held() >> t & 1u && undo.u.fb.pat[t] % NPATT == p) || (fbd.mask >> t & 1u && fbd.pat[t] == p);
}
/* fg T16 fix2 (re-review n-1): a save that fails keeps the undone bake's redo. fbake_settle(1) ends it before the write
 * (the project saved holds its patterns as before the bake), so their 776 B each wait meanwhile in the screen's canvas
 * past lz.c's lz_head (as lz_head itself: nothing reads the canvas between frames, and a save runs in the main loop, never
 * in a page's drawing; lz_head_ready: the last transfer done), and a write that fails (MEMORY FULL, a flash error) puts
 * them back with the redo, and the un-bakes the save put in force (ub_flush: a save inside the undo's bar while playing)
 * wait for their line again, their voices baked until then: the patterns back while they still play, nothing doubles */
#ifdef PLAT_HOST
static uint8_t fb_keep[MACH_NTRK * sizeof(tpat_t)];
#else
#define fb_keep ((uint8_t *)(void *)cv_px + (1u << LZ_HBITS) * sizeof(uint16_t))
_Static_assert(CV_MAX * sizeof cv_px[0] >= (1u << LZ_HBITS) * sizeof(uint16_t) + MACH_NTRK * sizeof(tpat_t),
               "an undone bake's four patterns fit the canvas past lz_head");
#endif
static int fbake_save(int slot)
{
    unsigned m = fbake_held(), ub = 0;
    int us = seq.ub_sc % MACH_NSC, rc;
    uint8_t bb[MACH_NTRK];
    if (m)
        lz_head_ready();
    for (int t = 0; t < MACH_NTRK; t++) {
        if (m >> t & 1u)
            memcpy(fb_keep + t * sizeof(tpat_t), &pats.pat[t][undo.u.fb.pat[t] % NPATT], sizeof(tpat_t));
        ub |= (unsigned)seq_ub_waits(&seq, t) << t;
        bb[t] = pats.mach.sc[us].trk[t].baked;
    }
    fbake_settle(1);
    rc = project_save(slot);
    if (rc && m) {
        for (int t = 0; t < MACH_NTRK; t++) {
            if (m >> t & 1u)
                memcpy(&pats.pat[t][undo.u.fb.pat[t] % NPATT], fb_keep + t * sizeof(tpat_t), sizeof(tpat_t));
            if (ub >> t & 1u && !seq_ub_waits(&seq, t)) {
                pats.mach.sc[us].trk[t].baked = bb[t];
                unbake_at_bar(us, t);            /* (its line passed meanwhile, or stopped: live at once, as before) */
            }
        }
        undo.valid = 1;                          /* (fbake_drop's end of it undone: the stage as it was) */
    }
    return rc;
}
static void fbake_no(int r)                     /* the arm's refusal r said (T13 fix M6: each its reason) */
{
    if (r == BK_R_LATE)
        say_no("TOO LATE", "press again");       /* (the window's start passed while it was found) */
    else if (r < 0)
        say_no("NOT PLAYING", TRACK_NAME[(BK_R_VOICE - r) & 3]);   /* (a voice whose player is not running) */
    else
        say_no("PLAY FIRST", "it bakes 4 bars");   /* (the transport stopped meanwhile) */
}
static void act_bake_fugue(void)
{
    int sc = fug_algo_sc(), m = 0, r;
    uint8_t pt[MACH_NTRK] = {0};
    uint32_t at, n;
    char b[12];
    if (sc < 0 || sc != cur_scene())
        return;
    if (seq_bake_state(&seq) != BK_IDLE) {
        say_no("BAKING", "one at a time");
        return;
    }
    if (!playing()) {
        say_no("PLAY FIRST", "it bakes 4 bars");
        return;
    }
    for (int t = 0; t < MACH_NTRK; t++)          /* (the voices playing the fugue live: a baked one stays as it is) */
        if (pats.mach.sc[sc].trk[t].pl == MACH_PL_FUGUE && !pats.mach.sc[sc].trk[t].baked)
            m |= 1 << t;
    if (!m) {
        say_no("NOTHING TO BAKE", "no voice live");
        return;
    }
    at = fug_bake_at(&seq);                      /* (fg T14 fix m2: the window first, so a refusal here never costs an
                                                  * undone bake its redo) */
    if (!at) {
        say_no("NO WINDOW", "the fugue has no cycle");
        return;
    }
    if (at == FUG_BAKE_DIRTY) {                  /* (fg T14 fix, the owner's seam rule: every window to the cycle's end
                                                  * wraps on a parallel 5th or 8ve; nothing armed) */
        say_no("NO CLEAN WINDOW", "try later");
        return;
    }
    for (int k = 0;; k++) {                      /* (k 1: the search again, the undone bake's patterns freed) */
        unsigned full = 0, x;
        for (int t = 0; t < MACH_NTRK; t++) {
            int to = -1;
            for (int p = 0; p < NPATT && to < 0 && (m >> t & 1); p++)
                if (bake_pat_free(t, p))
                    to = p;
            if (m >> t & 1 && to < 0)
                full |= 1u << t;
            pt[t] = (uint8_t)(to < 0 ? 0 : to);
        }
        if (!full)
            break;
        x = k ? full : full & ~fbake_held();     /* (fg T14 fix m2: a voice with none, and only then, an undone bake's
                                                  * patterns free again, its redo gone; fg T15 fix m-3: only when every
                                                  * such voice's track holds one of them, and the arm would take it) */
        if (x) {
            int t = 0;
            while (!(x >> t & 1u))
                t++;
            say_no("PATTERNS FULL", TRACK_NAME[t]);   /* (a voice with no free pattern: nothing taken) */
            return;
        }
        if ((r = seq_bake_arm_ok(&seq, (unsigned)m, at * 16u)) != 1) {
            fbake_no(r);                         /* (a refusal: the redo kept) */
            return;
        }
        fbake_drop(0);
    }
    fbk.sc = (uint8_t)sc, fbk.mask = (uint8_t)m;
    for (int t = 0; t < MACH_NTRK; t++)
        if (m >> t & 1) {
            tpat_t *d = &pats.pat[t][pt[t]];
            fbk.pat[t] = pt[t];
            memcpy(fbk.hdr[t], &d->len, sizeof fbk.hdr[t]);
            pattern_init(d);
            d->len = NSTEP;
            d->scale = TS_1;
        }
    if ((r = seq_bake_arm_mask(&seq, (unsigned)m, pt, NSTEP, at * 16u)) != 1) {   /* (T13 fix M6: each its reason) */
        fbake_back();
        fbake_no(r);
        return;
    }
    fbk.on = 1;
    n = at - ((seq.step_tick - 1u) >> 4) + seq.sc_bar + 1u;   /* (the scene's bar the window starts at, as counted) */
    num_s(n, b);
    say("BAKE AT BAR", b);
}
static void fbake_poll(void)                     /* every frame: the fugue's bake landed (the stage) or lost; a redo's land */
{
    int st = seq_bake_state(&seq), sc = fbk.sc;
    fbake_settle(0);                             /* (fg T15 fix p-1: a dropped undo's patterns, once their cue landed) */
    if (fbw.on && (!playing() || cur_scene() != fbw.sc ||
                   !(seq.pcue[0] < NPATT || seq.pcue[1] < NPATT || seq.pcue[2] < NPATT || seq.pcue[3] < NPATT))) {
        for (int t = 0; t < MACH_NTRK; t++)      /* (the redo's patterns landed: the voices baked from there) */
            if (fbw.mask >> t & 1)
                pats.mach.sc[fbw.sc].trk[t].baked = (uint8_t)(fbw.pat[t] + 1u);
        fbw.on = 0;
    }
    if (!fbk.on)
        return;
    if (st == BK_LOST) {
        seq_bake_clear(&seq);
        fbake_back();
        say_no("BAKE LOST", seq.bk_why ? "the fugue changed" : "play it through");   /* (T13 fix I-1: a restart
                                                  * or the form's parameters edited while it waited or recorded) */
        return;
    }
    if (st != BK_DONE)
        return;
    seq_bake_clear(&seq);
    fbk.on = 0;
    bake_wait_poll(1);
    undo_run(U_FBAKE, 0, 0, sc, 0);              /* (one stage: every voice live again; the steps stay for its redo) */
    undo.u.fb.sc = (uint8_t)sc, undo.u.fb.mask = fbk.mask;
    memcpy(undo.u.fb.hdr, fbk.hdr, sizeof fbk.hdr);   /* (T13 fix M5: the headers before, for fbake_drop) */
    for (int t = 0; t < MACH_NTRK; t++) {
        undo.u.fb.pat[t] = fbk.pat[t], undo.u.fb.spat[t] = seq.bk_msp[t];
        if (fbk.mask >> t & 1) {
            pats.scene[sc].pat[t] = fbk.pat[t];  /* (the sequencer set them on the line: the same) */
            pats.mach.sc[sc].trk[t].baked = (uint8_t)(fbk.pat[t] + 1u);
            pats.mach.sc[sc].trk[t].pre = (uint8_t)(seq.bk_msp[t] + 1u);
        }
    }
    mark_dirty();
    say("BAKED", "the fugue");
}
/* U_FBAKE's undo: every voice live again, at the bar (the scene's pattern before cued, the baked byte cleared when it
 * lands: unbake_at_bar); its redo: the baked patterns cued, the voices baked when they land (fbw); stopped or another
 * scene, at once */
static void fbake_swap(int redo)
{
    int sc = undo.u.fb.sc % MACH_NSC, now = playing() && sc == cur_scene();
    for (int t = 0; t < MACH_NTRK; t++) {
        if (!(undo.u.fb.mask >> t & 1))
            continue;
        if (!redo) {
            scene_pat_go(sc, t, undo.u.fb.spat[t]);
            unbake_at_bar(sc, t);
        } else {
            scene_pat_go(sc, t, undo.u.fb.pat[t]);
            if (!now)
                pats.mach.sc[sc].trk[t].baked = (uint8_t)(undo.u.fb.pat[t] + 1u);
        }
    }
    fbw.on = (uint8_t)(redo && now), fbw.sc = (uint8_t)sc, fbw.mask = undo.u.fb.mask;
    for (int t = 0; t < MACH_NTRK; t++)
        fbw.pat[t] = undo.u.fb.pat[t];
}
#endif
static void bake_lose(int sc)
{
    int st = seq_bake_state(&seq);
#if FUG_BAKE
    if (fbk.on) {                                /* (the fugue's bake: lost with its scene's settings) */
        if ((st != BK_ARMED && st != BK_REC) || fbk.sc != sc)
            return;
        seq_bake_clear(&seq);
        fbake_back();
        say_no("BAKE LOST", "the scene changed");
        return;
    }
#endif
    if ((st != BK_ARMED && st != BK_REC) || bks.sc != sc)
        return;
    seq_bake_clear(&seq);
    bake_scene_back();
    hits_gc();
    say_no("BAKE LOST", "the scene changed");
}
#if SIG_BUILT
/* a bake of track trk takes the pack's lanes too (bake_sig_arm): track 1 of a signature scene; with the fugue live, not
 * a fugue voice there (a mixed song scene's: it sends no pack hits, seq.c grv_play's are the Groove's alone; the
 * fugue's tracks are untouched by the pack: sig SIG0 "Fugue" and :424-427; fugue merge, study review M4) */
#if FUG_MODE
#define BK_SIG_ARM(trk) ((trk) == 0 && sig_shown() && pl_type(0) != PL_FUGUE)
#else
#define BK_SIG_ARM(trk) ((trk) == 0 && sig_shown())
#endif
#endif
static void act_bake_scene(void)
{
    static const uint8_t HALVES[NTS] = {1, 2, 4, 6, 8, 10, 12, 16, 32};   /* (a step's sixteenths x 2, TS_*) */
    int trk = sel_trk(), sc = cur_scene(), to = -1, f, e, steps, pb;
    const tpat_t *cp;
    tpat_t *d;
    if (trk >= MACH_NTRK || !mach_scene(&pats.mach, sc) || !(plp_runs(pl_type(trk)) || (SONG_LIVE && pl_type(trk) == PL_ARP)))
        return;                                      /* (the arp lead too: seq.c arp_bake) */
#if FUG_MODE
    if (fug_algo_sc() >= 0)
        return;                                      /* (a fugue scene: no per-voice bake, Task 11a; its rows absent) */
#endif
    if (seq_bake_state(&seq) != BK_IDLE) {
        say_no("BAKING", "one at a time");
        return;
    }
    if (!playing()) {
        say_no("PLAY FIRST", "it bakes a loop");
        return;
    }
#if SIG_BUILT
    if (bk_wait.kind == W_UNDO)
        bake_wait_poll(1);                           /* (a waiting undo: done first, as undo_run does, so it never lands inside
                                                      * this bake: fix 3, fix 2 re-review I-1; only an undo, and only once the
                                                      * press is not refused: a W_OFF or W_BAKED waits for its own cue, fix 4) */
#endif
    cp = tpat(trk);                                  /* (after it: an undo may have moved the track's pattern) */
    for (int p = 0; p < NPATT && to < 0; p++)
        if (bake_pat_free(trk, p))
            to = p;
    if (to < 0) {
        say_no("PATTERNS FULL", "all 8 in use");
        return;
    }
    pat_loop(cp, &f, &e);                            /* the track's length (Bass, Chords and the arp lead: their progression, the
                                                      * Bass record's length: Chords' and the arp's the Bass's on track 2;
                                                      * none: 4 bars) */
    {
        int bt = pl_type(trk) == PL_BASS ? trk : 1, sp = pats.mach.sc[sc].trk[trk].speed;
        pb = ge_kind(pats.gen.rec[bt]) == GE_KIND_BASS ? gen_bs_len(gen_fd_get(pats.gen.rec[bt], GK_BASS, GFBS_LEN)) : 4;
        if (bt != trk && pats.mach.sc[sc].trk[1].speed < sp)
            sp = pats.mach.sc[sc].trk[1].speed;      /* (the slower of its own and the Bass's: the chords' cycle is the Bass's) */
        steps = mach_cycle_steps(pl_type(trk), pb, sp, (e - f) * HALVES[cp->scale < NTS ? cp->scale : TS_1] / 2);
    }
    d = &pats.pat[trk][to];
    bks.trk = (uint8_t)trk;
    bks.pat = (uint8_t)to;
    bks.sc = (uint8_t)sc;
    memcpy(bks.hdr, &d->len, sizeof bks.hdr);
    pattern_init(d);
    d->len = (uint8_t)steps;
    d->scale = TS_1;
    if (is_drum(trk)) {                              /* the sounds' own velocities' lanes, then their own hit settings' (a roll), as
                                                      * many as the project has left, and the rolls' entries (multiply 2..9) */
        int k;
#if SIG_BUILT
        int room = NLANE - lane_count(pats.lane) - (BK_SIG_ARM(trk) ? bake_sig_need(sc) : 0);   /* (a signature
                                                      * scene: the lanes track 5's copy needs left for it, fix 3) */
#define BK_ROOM (room-- > 0)                         /* (one lane more taken, or tried: none tried once room is spent) */
#else
#define BK_ROOM 1
#endif
        for (k = 0; k < NDRUM && BK_ROOM && lane_alloc(pats.lane, trk, to, (int)(LANE_VEL0 + (unsigned)k)) >= 0; k++)
            ;
        for (k = 0; k < NDRUM && BK_ROOM && lane_alloc(pats.lane, trk, to, (int)(LANE_HIT0 + (unsigned)k)) >= 0; k++)
            ;
#undef BK_ROOM
        for (k = 1; k <= 8; k++) {
            hit_t h = {0, SC_MULTIPLY, (uint8_t)k, 0, 0};
            hit_intern(&h);
        }
    }
#if SIG_BUILT
    bks.p5 = 0;
    if (BK_SIG_ARM(trk)) {                           /* a signature scene: the pack's lanes into track 5's pattern, a copy of
                                                      * the scene's, with the lanes track 1's leave (fix 2: track 1's first;
                                                      * fix 3: track 1's leave the copy's need).
                                                      * None: no bake at all, the scene playing on as it did (fix 2) */
        int r = bake_sig_arm(sc, steps);
        if (r <= 0) {
            bake_scene_back();
            hits_gc();
            say_no(r < -1 ? "LOCKS FULL" : r ? "PATTERNS FULL" : "NOT BAKED",
                   r < -1 ? "no lane for track 5" : r ? "on track 5" : "track 5 can't repeat");
            return;
        }
        bks.p5 = (uint8_t)r;
    }
    seq.bk_p5 = bks.p5;                              /* (before the arm: the interrupt reads it once it records) */
#endif
    if (!seq_bake_arm(&seq, trk, to, steps)) {       /* (the transport stopped meanwhile) */
        bake_scene_back();
        hits_gc();
        say_no("PLAY FIRST", "it bakes a loop");
        return;
    }
    say("BAKING", "the next loop");
}
static void bake_scene_poll(void)                    /* every frame: a bake landed (the stage, the message) or lost */
{
    int st = seq_bake_state(&seq), t = bks.trk, p = bks.pat, sc = bks.sc;
    char m[24], *q;
#if FUG_BAKE
    fbake_poll();                                    /* (BAKE FUGUE's: its own) */
    if (fbk.on || seq.bk_fg)
        return;
#endif
    if (st == BK_LOST) {
        seq_bake_clear(&seq);
        bake_scene_back();
        hits_gc();
        say_no("BAKE LOST", "play its loop through");
        return;
    }
    if (st != BK_DONE)
        return;
    seq_bake_clear(&seq);
    for (int k = 0; k < NLANE; k++)                  /* the lanes nothing was written to go back, then the entries no lane holds */
        if (pats.lane[k].used && pats.lane[k].trk == t && pats.lane[k].pat == p)
            lane_drop_empty(k);
    hits_gc();
    bake_wait_poll(1);
    undo_run(U_PAT, t, 0, p, 0);                     /* (one stage: the pattern before, empty, no lane; the scene live) */
    memset(undo.u.p.pat.st, 0, sizeof undo.u.p.pat.st);
    memcpy(&undo.u.p.pat.len, bks.hdr, sizeof bks.hdr);
    undo.nl = 0;
    undo.u.p.gen_ok = 2;
    undo.u.p.sc = (uint8_t)sc;
    undo.u.p.spat = seq.bk_spat;                     /* (the sequencer set the scene's pattern and switched the track on the line) */
    undo.u.p.pl = 0;
    pats.scene[sc].pat[t] = (uint8_t)p;
    pats.mach.sc[sc].trk[t].baked = (uint8_t)(p + 1);   /* (its byte, set on the line: the same) */
    pats.mach.sc[sc].trk[t].pre = (uint8_t)(seq.bk_spat + 1u);   /* (where an un-bake goes back to) */
#if SIG_BUILT
    undo.u.p.grec[2] = 0;                            /* (bake_scene_swap: no pack pattern with it) */
    if (bks.p5 && seq.bk_sp5 < NPATT) {              /* the pack lanes landed: track 5 plays them in the scene (the sequencer
                                                      * set its pattern on the line), its pattern before kept for the
                                                      * un-bake and the undo */
        undo.u.p.grec[2] = 1;
        undo.u.p.grec[3] = seq.bk_sp5;
        pats.scene[sc].pat[MACH_SIG_TRK] = (uint8_t)(bks.p5 - 1);
        mach_sig_pre_put(&pats.mach, sc, seq.bk_sp5 + 1);
        bks.p5 = 0;
    }
    bake_sig_back();                                 /* (none recorded: the pattern as it was) */
#endif
    mark_dirty();
    q = num_s((uint32_t)p + 1u, s_cat(m, "P"));
    if (seq.bk_drop)                                 /* (notes a full step or a roll with no room dropped) */
        s_cat(num_s(seq.bk_drop, s_cat(q, ", ")), " dropped");
    if (seq.bk_full)
        say_no("BAKED, LOCKS FULL", "hits kept");
    else
        say("BAKED", m);
}
#endif
static void act_gen_reset(void)                      /* RESET GENERATORS (after the question): the kind's record to its defaults */
{
    int trk = sel_trk();
    if (is_aux(trk) || !plp_is_gen(pl_type(trk)))
        return;
    ge_default(pats.gen.rec[trk], gen_kind_of(trk), is_drum(trk), &GENV);
    ui.gsel = 0;
    gen_wrote();
    if (plp_runs(pl_type(trk)) && pl_type(trk) != PL_STARS && !plp_is_euclid(pl_type(trk)))
        seq_gen_restart(&seq, trk, 0);               /* NEBULA, TURING, GRIDS: built again from the defaults, with no immediate
                                                      * call (fire_now 0; Nebula's cloud from A = 0 waits for its next tick); STARS
                                                      * keeps its sky, EUCLID recompiles on the record change (gen_sig: a restart
                                                      * mid-cell could sound a pitch twice) */
    say("RESET", "generators");
}
/* COPY TO EMPTY: the pattern shown, with its locks, motion and loop, into the track's first empty pattern, which the
 * scene then plays (at the next bar while playing, as KNOB 1's pick): a variation to edit, the original kept. The
 * undo puts the scene back on the original */
static void act_copy_empty(void)
{
    int trk = sel_trk(), from = cur_pat(trk), to = pat_first_empty(trk), full = 0;
    char t[8];
    if (to < 0) {
        say_no("NO EMPTY PATTERN", "clear one first");
        return;
    }
    undo_arr();
    full = pat_copy(trk, from, to);
    pattern_pick(trk, to);
    num_s((uint32_t)to + 1u, s_cat(t, "P"));
    if (full)
        say_no("COPIED, LOCKS FULL", "some locks left out");
    else
        say("COPIED TO", t);
}
/* CLEAR BAR: the bar shown, its notes and locks (the pattern keeps its length) */
static void act_clear_bar(void)
{
    int trk = sel_trk(), pt = cur_pat(trk), b = ui.bar % NBAR;
    tpat_t *tp = tpat(trk);
    char t[8];
    undo_keep();
    for (int i = b * 16; i < b * 16 + 16; i++) {
        memset(&tp->st[i], 0, sizeof tp->st[i]);
        tp->st[i].vel = 100;
    }
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == trk && pats.lane[k].pat == pt && !lane_is_pool(pats.lane[k].param))
            for (int i = b * 16; i < b * 16 + 16; i++)
                pats.lane[k].val[i] = LOCK_NONE;
    mark_dirty();
    num_s((uint32_t)b + 1u, s_cat(t, "bar "));
    say("CLEARED", t);
}
static void kit_pack(const uint8_t *par, const char *name, uint8_t *img);
static void kit_apply(int trk, const uint8_t *img, int dev);
/* PASTE SOUND: the track copied's sound onto this one, as a preset or a kit loads (the mix, players, MIDI OUT stay):
 * synth onto synth, kit onto kit */
static void act_paste_sound(void)
{
    int trk = sel_trk(), src = snd_clip - 1;
    char t[8];
    if (src < 0 || src >= NTRK || src == trk || is_drum(src) != is_drum(trk))
        return;
    if (is_drum(trk)) {
        uint8_t img[KIT_LEN];
        kit_pack(proj.trk[src].par, proj.trk[src].name, img);
        kit_apply(trk, img, 0);
    } else {
        uint8_t *par = proj.trk[trk].par;
        undo_sound(trk);
        memcpy(par, proj.trk[src].par, NTP_SOUND);
        par[TP_O2FINE] = proj.trk[src].par[TP_O2FINE];
        memcpy(proj.trk[trk].name, proj.trk[src].name, NAME_LEN);
        engine_set_all(trk);
        mark_dirty();
    }
    num_s((uint32_t)src + 1u, s_cat(t, "T"));
    say("PASTED", t);
}
/* PASTE DRUM: a kit key's sound (its model, knobs, envelope, filter, sends) onto the key shown */
static void act_paste_key(void)
{
    int trk = sel_trk(), src = key_clip - 1, k = ui.dsound % DL_NSOUND, sk = key_clip_k % DL_NSOUND;
    uint8_t *par = proj.trk[trk].par;
    if (src < 0 || src >= NTRK || !is_drum(src) || !is_drum(trk) || (src == trk && sk == k))
        return;
    undo_sound(trk);
    memcpy(par + TP_DRUM(k, 0), proj.trk[src].par + TP_DRUM(sk, 0), DP_N);
    memcpy(par + TP_DRUMX(k, 0), proj.trk[src].par + TP_DRUMX(sk, 0), DPX_N);
    engine_set_all(trk);
    mark_dirty();
    say("PASTED", DL_SOUND_NAME[sk]);
}
/* PASTE SCENE: the scene copied (its patterns, mutes, the conductor's key, the weave) onto the scene playing, heard at
 * the next bar while playing */
static void act_paste_scene(void)
{
    int n = cur_scene(), src = scene_clip - 1;
    char t[8];
    if (src < 0 || src >= NSCENE || src == n || !pats.scene[src].used)
        return;
#if MOD_SONG
    bake_lose(n);
#endif
    undo_arr();
#if MOD_SONG
    if (n < MACH_NSC) {                          /* (its machine settings: the copy's, seeds and all; the undo's own back) */
        mach_sc_t live;
        for (int t = 0; t < MACH_NTRK; t++)
            ub_cancel(n, t);                     /* (an un-bake waiting: the paste's state is what lands) */
        live = pats.mach.sc[n];
        undo.u.a.msi = (uint8_t)n;
        undo.u.a.msc = live;
        undo.u.a.mhand = (uint8_t)mach_hand_of(&pats.mach, n);
#if SIG_BUILT
        undo.u.a.mhand = (uint8_t)(undo.u.a.mhand | mach_sig_pre(&pats.mach, n) << 4);   /* (with its bakes: do_undo) */
#endif
        mach_scene_copy(&pats.mach, n, src);
        pst.on = 0;
        if (playing() && pats.mach.sc[n].used) { /* (the scene playing: its bakes change with its patterns, at the bar) */
            pst.sc = (uint8_t)n;
            for (int t = 0; t < MACH_NTRK; t++) {
                mach_trk_t *m = &pats.mach.sc[n].trk[t];
                pst.baked[t] = m->baked;
                pst.pre[t] = m->pre;
                m->baked = live.trk[t].baked;    /* (the live bakes until the bar: paste_poll) */
                m->pre = live.trk[t].pre;
            }
#if SIG_BUILT
            pst.sig = (uint8_t)mach_sig_pre(&pats.mach, n);
            mach_sig_pre_put(&pats.mach, n, undo.u.a.mhand >> 4);   /* (the live one too, with track 1's bake) */
#endif
            pst.on = 1;
        }
    }
#endif
    pats.scene[n] = pats.scene[src];
    pats.scene[n].used = 1;
#if MOD_SONG
    for (int t = 0; pst.on && t < NSEQT; t++)    /* (the machine scene playing: its patterns cued to the bar, its bakes with
                                                  * them; a cue of the scene itself is none) */
        if (pats.scene[n].pat[t] != cur_pat(t))
            seq_cue_pattern(&seq, t, pats.scene[n].pat[t]);
    for (int t = 0; pst.on && t < MACH_NTRK; t++)
        if (pats.mach.sc[n].trk[t].baked && !pst.baked[t])
            unbake_at_bar(n, t);                 /* (live again with its pattern, on the line) */
#endif
    engine_scene(n, playing() ? SCENE_BAR : SCENE_NOW);
    mark_dirty();
    num_s((uint32_t)src + 1u, s_cat(t, "S"));
    say("PASTED", t);
}
static void act_dup_bar(void)
{
    tpat_t *tp = tpat(sel_trk());
    int b = ui.bar;
    if (b >= NBAR - 1) {
        say_no("NO ROOM", "four bars at most");
        return;
    }
    undo_keep();
    for (int i = 0; i < 16; i++)
        tp->st[(b + 1) * 16 + i] = tp->st[b * 16 + i];
    if (tp->len < (b + 2) * 16)
        tp->len = (uint8_t)((b + 2) * 16);
    ui.bar = (uint8_t)(b + 1);
    mark_dirty();
    say("DUPLICATED", "bar");
}
static void act_double(void)                     /* the pattern twice as long, played twice (its locks too) */
{
    int trk = sel_trk(), pt = cur_pat(trk);
    tpat_t *tp = tpat(trk);
    int n = tp->len < 1 ? 1 : tp->len;
    if (n * 2 > NSTEP) {
        say_no("NO ROOM", "64 steps at most");
        return;
    }
    undo_keep();
    for (int i = 0; i < n; i++)
        tp->st[n + i] = tp->st[i];
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == trk && pats.lane[k].pat == pt && !lane_is_pool(pats.lane[k].param))
            for (int i = 0; i < n; i++)
                pats.lane[k].val[n + i] = pats.lane[k].val[i];
    tp->len = (uint8_t)(n * 2);
    mark_dirty();
    {
        char t[16];
        s_cat(num_s((uint32_t)n * 2u, t), " steps");
        say("DOUBLED", t);
    }
}
static void act_scramble(void)                   /* a random sound: the engine stays (a drum key keeps its model) */
{
    int trk = sel_trk();
    uint8_t *par = proj.trk[trk].par;
    static const uint8_t P[] = {TP_E1, TP_E2, TP_E3, TP_E4, TP_CUT, TP_RES, TP_A, TP_D, TP_S, TP_R, TP_FENV, TP_LAMT};
    uint32_t r = plat_ms() * 2654435761u + ui.frame;
    int n = (int)sizeof P;
    undo_sound(trk);
    if (is_drum(trk)) {
        int key = ui.dsound % DL_NSOUND;
        for (int k = 0; k < dm_knobs(par[TP_DRUM(key, DP_MODEL)]); k++) {   /* (a model with eight: all of them) */
            int q = k < 4 ? TP_DRUM(key, DP_K1 + k) : TP_DRUMX(key, k - 4);
            const tp_info_t *in = tp_info_par(q, par);
            r = r * 1664525u + 1013904223u;
            par[q] = (uint8_t)(in->kind == PK_SAMPLE ? smp_offer((int)((r >> 8) % (uint32_t)smp_offer_n()))   /* (an
                                                  * offered row, each as likely) */
                                                  : in->lo + (int)((r >> 8) % (uint32_t)(in->hi - in->lo + 1)));
        }
        engine_set_all(trk);
        mark_dirty();
        return;
    }
    if (is_midi(trk)) {                          /* a MIDI track: its eight knobs (not their CCs), each sent */
        for (int k = 0; k < 8; k++) {
            int q = k < 4 ? TP_E1 + k : TP_X1 + k - 4;
            r = r * 1664525u + 1013904223u;
            par[q] = (uint8_t)((r >> 8) % 128u);
            engine_set(trk, q, par[q]);
        }
        mark_dirty();
        return;
    }
    for (int i = 0; i < n; i++) {
        const tp_info_t *in = tp_info_par(P[i], par);
        int span = in->hi - in->lo, v;
        r = r * 1664525u + 1013904223u;
        v = in->lo + (int)((r >> 8) % (uint32_t)(span + 1));
        if (P[i] == TP_A || P[i] == TP_S)
            v = in->lo + (v - in->lo) / 2 + (P[i] == TP_S ? span / 3 : 0);
        par[P[i]] = (uint8_t)smp_pass(in, clampi(v, in->lo, in->hi), 0);
    }
    memset(proj.trk[trk].name, 0, NAME_LEN);
    engine_set_all(trk);
    mark_dirty();
}
static void do_save_preset(void) { save_user_preset(ui.ask_arg); }
static void save_user_preset(int slot)
{
    int trk = sel_trk();
    char t[16];
    if (is_aux(trk))
        return;
#if MOD_SONG
    snd_resaved(0, slot);                        /* (a scene naming this slot loads it again) */
#endif
    user_presets[slot].engine = proj.trk[trk].par[TP_ENGINE];
    memcpy(user_presets[slot].par, proj.trk[trk].par, NTP_SOUND);
    user_presets[slot].o2fine = proj.trk[trk].par[TP_O2FINE];
    memcpy(user_presets[slot].name, proj.trk[trk].name, NAME_LEN);
    if (!user_presets[slot].name[0])
        s_cat(user_presets[slot].name, EG_NAME[proj.trk[trk].par[TP_ENGINE] % NENGINE]);
    if (presets_save() != 0) {
        say_no("NOT SAVED", "flash error");
        return;
    }
    num_s((uint32_t)slot + 1u, s_cat(t, "U"));
    say("PRESET SAVED", t);
}
static void act_save_preset(int slot)
{
    ui.ask_arg = (uint8_t)slot;
    if (user_presets[slot].name[0]) {
        char q[32];
        num_s((uint32_t)slot + 1u, s_cat(q, "REPLACE USER PRESET "));
        s_cat(q + s_len(q), "?");
        ask(q, do_save_preset);
    } else
        do_save_preset();
}
/* the kits: a kit is a name, the track's sound (par[0..NTP_SOUND)) and its keys (par[TP_DRUM0..TP_O2FINE)): app.h KIT_LEN.
 * Loading one keeps the track's mix, players and MIDI OUT */
static void kit_pack(const uint8_t *par, const char *name, uint8_t *img)
{
    memset(img, 0, NAME_LEN);
    for (int i = 0; i < NAME_LEN - 1 && name[i]; i++)
        img[i] = (uint8_t)name[i];
    memcpy(img + NAME_LEN, par, NTP_SOUND);
    memcpy(img + NAME_LEN + NTP_SOUND, par + TP_DRUM0, KIT_KEYS);
}
/* the factory kits, from the default kit (Loom): the others tools/gen_kits.py's (kits.h GKIT: each key's model, knobs 1..8,
 * volume, pan, play mode, the key's decay) */
static void kit_factory(int k, uint8_t *img)
{
    uint8_t par[NTP];
    sound_default(par, EG_DRUMLINE);
    if (k >= 1)
        for (int key = 0; key < DL_NSOUND; key++) {
            const uint8_t *g = GKIT[k - 1][key];
            par[TP_DRUM(key, DP_MODEL)] = g[0];
            for (int j = 0; j < 4; j++) {
                par[TP_DRUM(key, DP_K1 + j)] = g[1 + j];
                par[TP_DRUMX(key, j)] = g[5 + j];
            }
            par[TP_DRUM(key, DP_VOLUME)] = g[9];
            par[TP_DRUM(key, DP_PAN)] = g[10];
            par[TP_DRUM(key, DP_MODE)] = g[11];
            par[TP_DRUM(key, DP_DECAY)] = g[12];
        }
#if NGKIT_FILT
    for (int i = 0; i < NGKIT_FILT; i++)         /* (the few keys with a filter of their own: Fiber Art's wooden needles) */
        if (GKIT_FILT[i][0] == k - 1) {
            par[TP_DRUM(GKIT_FILT[i][1], DP_FTYPE)] = GKIT_FILT[i][2];
            par[TP_DRUM(GKIT_FILT[i][1], DP_CUT)] = GKIT_FILT[i][3];
        }
#endif
    kit_pack(par, kit_name(k), img);
}
static void kit_apply(int trk, const uint8_t *img, int dev)
{
    uint8_t *par = proj.trk[trk].par;
    undo_sound(trk);
    memcpy(par, img + NAME_LEN, NTP_SOUND);
    par[TP_ENGINE] = EG_DRUMLINE;
    memcpy(par + TP_DRUM0, img + NAME_LEN + NTP_SOUND, KIT_KEYS);
    keys_fix(par, dev);                          /* (dev: a user kit saved by a development build) */
    memcpy(proj.trk[trk].name, img, NAME_LEN);
    proj.trk[trk].name[NAME_LEN - 1] = 0;
    engine_set_all(trk);
    mark_dirty();
}
static void act_kit(int k)
{
    uint8_t img[KIT_LEN];
    char t[24];
    int trk = sel_trk();
    if (!is_drum(trk))
        return;
    int dev = 0;
    if (k < NFKITS)
        kit_factory(k, img);
    else if ((dev = kit_load(k - NFKITS, img)) < 0) {
        kit_label(k, t);
        say_no("NO KIT", t);
        return;
    }
    kit_apply(trk, img, dev);
    kit_label(k, t);
    say("KIT", t);
}
static void do_save_kit(void)
{
    uint8_t img[KIT_LEN];
    char nm[NAME_LEN], t[24];
    int trk = sel_trk(), slot = ui.ask_arg % NUSER_KITS;
    memcpy(nm, proj.trk[trk].name, NAME_LEN);
    nm[NAME_LEN - 1] = 0;
    if (!nm[0])
        num_s((uint32_t)slot + 1u, s_cat(nm, "kit "));
    kit_pack(proj.trk[trk].par, nm, img);
#if MOD_SONG
    snd_resaved(1, slot);                        /* (a scene naming this kit slot loads it again) */
#endif
    if (kit_save(slot, img) != 0) {
        say_no("NOT SAVED", "flash error");
        return;
    }
    num_s((uint32_t)slot + 1u, s_cat(t, "K"));
    say("KIT SAVED", t);
}
static void act_save_kit(int slot)
{
    if (!is_drum(sel_trk()))
        return;
    ui.ask_arg = (uint8_t)slot;
    if (user_kit_name[slot][0]) {
        char q[32];
        num_s((uint32_t)slot + 1u, s_cat(q, "REPLACE KIT K"));
        s_cat(q + s_len(q), "?");
        ask(q, do_save_kit);
    } else {
        lst.open = 0;
        do_save_kit();
    }
}
static void do_clear_song(void)
{
    undo_arr();
    memset(&pats.song, 0, sizeof pats.song);
    for (int k = 0; k < NSONG; k++)
        pats.song.slot[k].rep = 1;               /* (as a load reads an unused slot: a save and load byte-identical) */
    ui.name_slot = 0;
    mark_dirty();
    say("CLEARED", "song");
}
/* clear a scene; the one playing hands over to the nearest other scene (below first) at once, or, the only one,
 * starts again plain: pattern 1 on every track, nothing muted */
static void act_clear_scene(void)
{
    int n = ui.ask_arg % NSCENE, to = -1;
    char t[16];
#if MOD_SONG
    bake_lose(n);
#endif
    undo_arr();
#if MOD_SONG
    if (n < MACH_NSC)
        pats.mach.sc[n].used = 0;                /* (its machine settings go with it: not a machine scene now) */
#endif
    if (seq.cue == n)
        engine_scene(cur_scene(), SCENE_BAR);    /* (cued: the cue is off) */
    if (n == cur_scene()) {
        if (ui.scene_from < NSCENE && ui.scene_from != n && pats.scene[ui.scene_from].used)
            to = ui.scene_from;                  /* (its key pressed and held: back to the scene before it) */
        for (int d = 1; d < NSCENE && to < 0; d++)
            if (n - d >= 0 && pats.scene[n - d].used)
                to = n - d;
            else if (n + d < NSCENE && pats.scene[n + d].used)
                to = n + d;
        if (to < 0) {
            memset(pats.scene[n].pat, 0, sizeof pats.scene[n].pat);   /* (the brain's key stays) */
            pats.scene[n].mute = 0;
            to = n;
        } else
            pats.scene[n].used = 0;
        engine_scene(to, SCENE_NOW);
        proj.scene = (uint8_t)to;
    } else
        pats.scene[n].used = 0;
    mark_dirty();
    num_s((uint32_t)n + 1u, s_cat(t, "S"));
    say("CLEARED", t);
}
static void act_clear_scene_ask(void)
{
    char q[32];
    ui.ask_arg = (uint8_t)cur_scene();
    ui.scene_from = 0xFF;
    num_s((uint32_t)cur_scene() + 1u, s_cat(q, "CLEAR SCENE "));
    s_cat(q + s_len(q), "?");
    ask(q, act_clear_scene);
}
static int save_project(int slot)
{
    int rc;
    if (playing() && slot != proj_slot) {
        say_no("STOP FIRST", "to change slots");
        return -1;
    }
    if (seq.rec || seq.rec_wait) {    /* a recording writes the patterns while they are packed: the copy would not match its CRC */
        say_no("STOP RECORDING", "to save");
        return -1;
    }
#if FUG_BAKE
    rc = fbake_save(slot);                       /* (fg T15 fix p-1: a dropped undo's patterns not saved; fg T16 fix2 n-1:
                                                  * an undone bake's redo kept when the write fails) */
#else
    rc = project_save(slot);
#endif
    if (rc != 0) {
        say_no(rc == -7 ? "MEMORY FULL" : "NOT SAVED", rc == -7 ? "not saved" : "flash error");
        return rc;
    }
    proj_slot = (uint8_t)slot;
    ui.dirty = 0;
    proj_new &= (uint8_t)~PN_NEW;
#if FUG_MODE
    fug_fr.on = 0;                               /* (saved by hand: kept, so KNOB 1 on to the other machine asks, as for an
                                                  * edited one, and no autosave writes the other over it; the autosave
                                                  * itself, autosave(), keeps nothing: still fresh. up R1) */
#endif
    return 0;
}
static void do_save_slot(void)
{
    char t[16];
    if (save_project(ui.ask_arg) == 0) {
        num_s((uint32_t)ui.ask_arg + 1u, s_cat(t, "slot "));
        say("SAVED", t);
    }
}
static void act_save_slot(int slot)
{
    ui.ask_arg = (uint8_t)slot;
    if (project_exists(slot) && slot != proj_slot) {
        char q[32];
        num_s((uint32_t)slot + 1u, s_cat(q, "REPLACE PROJECT "));
        s_cat(q + s_len(q), "?");
        ask(q, do_save_slot);
    } else
        do_save_slot();
}
#if MOD_SONG
/* a project just in force (a load, a new project, a restore: after_load; power-on's load in app_init: ui_init): the style
 * key forgotten (the project before's triples are not this one's, so the first follow of each scene looks: Task 8
 * re-review), then, with the machine live, every machine scene's sounds follow its seed now, stopped (a load stops the
 * transport; power-on has not started it): snd_poll stages the scene in force's at once, before any PLAY, the others
 * before their line (snd_start, snd_fam_ahead). A project saved before the pools (each pool's first member) takes its
 * seed's picks here, not a bar into the song; a hand pick stays (Task 16p fix 1, fix 2) */
static void style_sounds_load(void)
{
    memset(sty_key, 0, sizeof sty_key);
#if SONG_LIVE
    for (int s = 0; s < MACH_NSC; s++)
        style_sounds_follow(s);
#endif
}
#endif
static void after_load(void)
{
    bt_keep(bt.want);                            /* (Bluetooth stays as it is, whichever project) */
    project_apply();
    apply_brain();
    engine_tempo(proj.tempo_x10);
    engine_groove(proj.groove);
    undo.valid = 0;
#if FUG_BAKE
    fbd.mask = 0;                                /* (fg T15 fix p-1: the project before's patterns) */
    fbk.on = fbw.on = 0;                         /* (up R1: its BAKE FUGUE armed, or a redo waiting for its line: neither
                                                  * writes into this project's scenes or patterns) */
#endif
#if FUG_MODE
    fug_fr.on = 0;                               /* (a fresh fugue entry was the project before's) */
    tempo_hand = 0;                              /* (fg V2: its tempo the project's, not one set by hand) */
#endif
    bk_wait.kind = W_NONE;                       /* (a bake's wait belonged to the project before: dropped with its undo) */
    song_top = 0;                                /* (SEL's PLAY SONG restart was the project before's: a load, a new project
                                                  * or a restore inside its window starts nothing; Task 18c) */
#if MOD_SONG
    seq_bake_clear(&seq);                        /* (a scene bake too: a load needs the transport stopped, which lost it) */
    snd_after_load();
    style_sounds_load();
#endif
    bk_pl_done = 0;
    ui.solo = ui.solo_lat = 0;                   /* (up R1 fix: a solo latched over the project before ends; the mutes are the
                                                  * scene's just loaded, not the ones it went back to) */
    snd_clip = key_clip = scene_clip = 0;        /* (and what COPY took there: a track's or a scene's number, not the thing) */
    proj_new_look();
    for (int fx = 0; ui.punch_latched; fx++)     /* (up R1: the throws latched over the project before let go, a fill too) */
        if (ui.punch_latched >> fx & 1u) {
            ui.punch_latched &= ~(1u << fx);
            engine_punch(fx, 0, -1);
        }
    ui.held = 0;
    ui.trickpg = 0;
    ui.lockpg = 0;
    ui.chordmode = 0;
    ui.bar = 0;
    ui.gsel = 0;
}
static void do_load_proj(void)
{
    int slot = ui.ask_arg % NPROJ;
    char t[16];
    engine_transport(0);
    engine_panic();
    project_device_get();                        /* (Setup's settings and the theme are the FM-1's, not the project's:
                                                  * they stay, and the touch below keeps them in the slot that opens
                                                  * at power-on) */
#if MOD_SONG
    mach_waits_drop();                           /* (before the load: nothing of the project before writes into it) */
#endif
    if (project_load(slot) != 0) {
        project_device_put();
        say_no(proj_slot >= NPROJ ? "OLD FORMAT" : "EMPTY SLOT", "defaults loaded");
    } else {
        project_device_put();
        num_s((uint32_t)slot + 1u, s_cat(t, "slot "));
        say("LOADED", t);
        project_touch(slot);                     /* (the slot loaded last opens at power-on) */
    }
    if (proj_slot < NPROJ)                       /* (an older format's project: project_load left no slot) */
        proj_slot = (uint8_t)slot;
    after_load();
    ui.dirty = 0;
}
static uint32_t proj_seed = 1;
static void do_random_sounds(void)               /* HOME's RANDOMIZE PRESETS: T2-T8 a new band, the patterns kept */
{
    undo_sounds(1, NTRK - 1);
    project_random_sounds(plat_ms() * 2654435761u ^ proj_seed++);
    for (int t = 1; t < NTRK; t++)
        engine_set_all(t);
    mark_dirty();
    say("RANDOMIZED", "T2 to T8");
}
static void do_new_proj(void)
{
    engine_transport(0);
    engine_panic();
#if MOD_SONG
    mach_waits_drop();
#endif
    project_defaults();
    project_random_sounds(plat_ms() * 2654435761u ^ proj_seed++);   /* a band of its own each time */
    after_load();
    ui.dirty = 1;
    proj_slot = PROJ_NOSLOT;                     /* its slot: the first free one; none free, SAVE TO picks one */
    for (int s = NPROJ - 1; s >= 0; s--)
        if (!project_exists(s))
            proj_slot = (uint8_t)s;
    proj_new_look();                             /* (new: its slot is free, or none) */
    if (proj_slot < NPROJ) {
        char t[16];
        num_s((uint32_t)proj_slot + 1u, s_cat(t, "slot "));
        say("NEW PROJECT", t);
    } else
        say("NEW PROJECT", "no free slot");
}
#if MOD_SONG
/* S13's "new idea": page 1's KNOB 1 chose a machine mode on a project already worked on in compose (mach_mode_set). The
 * question is a SEL list of two rows (machpages.c list_idea) on NEW PROJECT, the default */
static void idea_ask(int mode)
{
    lst.open = 1;
    lst.bt = 0;
    lst.top = 0;
    list_sec = 0;
    ui.idea = (uint8_t)mode;
    lst.sel = 1;                                 /* (row 0: the question's heading) */
    list_build();
}
/* its answer. THIS PROJECT: the mode set here, nothing else (mach_mode_go; the scale left as it is, but on an empty
 * project, whose sounds alone were the question: the entry a blank one has). NEW PROJECT: a
 * free slot needed (none: NEW PROJECT's message, nothing done). AUTOSAVE on: this project saved as autosave would (into
 * its own slot, when it has unsaved changes or was never written; a project with no slot and unsaved changes, which
 * autosave never saves, refused: SAVE TO first; a refused save, e.g. recording: nothing done). AUTOSAVE off (fix 1
 * ruling 2): as Setup's NEW PROJECT, which saves nothing (the slot as last saved), and with unsaved changes asked
 * first, as LOAD asks: LOSE UNSAVED CHANGES? (review C1; HOME: nothing done). Then NEW PROJECT's path (do_new_proj: that free slot) and the mode set there (scene 1 made, the scale
 * the style's). Every refusal leaves the mode compose and the project as it was */
static int idea_free(void)                       /* a free slot for the new project (never the project's own, even if
                                                  * never written), -1 none */
{
    int slot = -1;
    for (int s = NPROJ - 1; s >= 0; s--)
        if (s != proj_slot && !project_exists(s))
            slot = s;
    return slot;
}
static void idea_new(void)                       /* NEW PROJECT, past any question (ui.idea: the mode) */
{
    int mode = ui.idea;
    ui.idea = 0;
    if (proj_slot >= NPROJ && ui.dirty && !(proj.rsv[2] & AUTOSAVE_OFF)) {   /* (no slot: its changes would be lost;
                                                  * SAVE TO first) */
        say_no("SAVE FIRST", "no slot for this one");
        return;
    }
    if (idea_free() < 0) {
        say_no("NEW PROJECT", "no free slot");
        return;
    }
    if (!(proj.rsv[2] & AUTOSAVE_OFF) && proj_slot < NPROJ && (ui.dirty || !project_exists(proj_slot))) {
        engine_transport(0);                     /* (stopped before the flash write, as do_new_proj would anyway) */
        engine_panic();
        if (save_project(proj_slot) != 0)
            return;                              /* (save_project said why: nothing else done) */
    }
    do_new_proj();
    mach_mode_set(mode);                         /* (a blank project's entry, fresh after it as KNOB 1's own) */
}
static void idea_drop(void) { ui.idea = 0; }     /* (the question's HOME, or its own question's) */
static void idea_pick(int fresh)
{
    int mode = ui.idea;
#if FUG_MODE
    if (!fresh && idea_this_no(mode))
        return;                                  /* (THIS PROJECT not offered: its line says why; the question stays) */
#endif
    lst.open = 0;
    if (!fresh) {
        ui.idea = 0;
        mach_mode_go(mode, idea_empty(), 1);
        return;
    }
    if ((proj.rsv[2] & AUTOSAVE_OFF) && ui.dirty && idea_free() >= 0) {   /* (review C1: as LOAD asks) */
        ask("LOSE UNSAVED CHANGES?", idea_new);
        ui.ask_no = idea_drop;
        return;
    }
    idea_new();
}
#endif
static void act_remove_note(int row)             /* a step held: the row's note off the step */
{
    int trk = sel_trk();
    step_t *st = &tpat(trk)->st[step_shown(ui.held_first)];
    if (is_drum(trk)) {                          /* the row-th sound on the step */
        int snd = 0;
        for (int i = 1, r = 0; i <= NDRUM && !snd; i++)
            if (kit_has(st, i) && r++ == row)
                snd = i;
        if (!snd)
            return;
        undo_keep();
        kit_toggle(st, snd);
        hit_sound_off(trk, cur_pat(trk), step_shown(ui.held_first), snd - 1);
        step_fresh_if_empty(st);
        ui.held_used = 1;
        mark_dirty();
        say("REMOVED", DL_SOUND_NAME[snd - 1]);
        return;
    }
    if (row < 0 || row >= SN || !st->note[row])
        return;
    undo_keep();
    step_toggle_note(st, st->note[row]);
    step_fresh_if_empty(st);
    ui.held_used = 1;
    mark_dirty();
    say("REMOVED", 0);
}
/* ---- Bluetooth (bt.c): audio on or off, the lists' rows, and every frame what changed */
static void bt_audio_set(int on)                 /* GLO's BT AUDIO: on connects the last device */
{
    bt_keep(on);
    mark_dirty();
    BTA(on)(on);
    if (on && BTA(known)(0, 0) && !bt_linking(BTA(state)()) && BTA(state)() != PLAT_BTA_STREAMING) {
        bt.cur = 0;
        BTA(reconnect)(0);
    }
}
#if FM1B_BLE_MIDI
static void bt_midi_set(int on)                  /* GLO's BT MIDI: off ends its links and stops advertising (the audio
                                                  * goes on: the radio stays up for it) */
{
    bt.midi = (uint8_t)(on != 0);
    bt_keep(bt.want);
    mark_dirty();
    if (!on && lst.bt == 2)
        lst.open = 0;
    plat_ble_enable(on);
}
#endif
static void bt_list(int which)                   /* GLO's AUDIO DEVICE or MIDI DEVICE, SEL: its list */
{
#if FM1B_BLE_MIDI
    if (which == 2 && plat_ble_linked() && !btdev_busy()) {   /* (one Bluetooth MIDI link at a time) */
        say_no("NO DEVICE", "computer connected");
        return;
    }
#endif
    lst.bt = (uint8_t)which;
    lst.sel = lst.top = 0;
    ui.pick_bt = 0;
    bt.t0 = plat_ms();
    list_build();                                /* (on the first row past the note) */
}
static void do_bt_forget(void)
{
    int i = ui.ask_arg;
    char nm[17];
    if (!BTA(known)(i, nm))
        return;
    if (i == bt.cur && BTA(state)() != PLAT_BTA_OFF)
        BTA(hangup)();                           /* (the device forgotten plays no more) */
    BTA(forget)(i);
    bt.cur = (uint8_t)(i < bt.cur ? bt.cur - 1 : i == bt.cur ? 0 : bt.cur);
    say("FORGOTTEN", nm);
}
static void bt_row(void)                         /* a device's row, SEL (or SAVE): connect it */
{
    const char *nm = lst.row[lst.sel].name;
    int j = (int)((nm - bt_nm[0]) / (int)sizeof bt_nm[0]);
    if (j < 0 || j >= BT_ROWS)
        return;
#if FM1B_BLE_MIDI
    if (lst.bt == 2) {
        btdev_choose(j);
        if (btdev_save() == BTDEV_CONNECTING)
            say("CONNECTING", btdev_name());
        else
            say_no("NO DEVICE", "look again");
        return;
    }
#endif
    bt_keep(1);
    mark_dirty();
    BTA(on)(1);
    if (bt_ix[j] & 0x80) {
        bt.cur = (uint8_t)(bt_ix[j] & 0x7F);
        BTA(reconnect)(bt.cur);
    } else {
        bt.cur = 0;                              /* (a new one becomes the last one) */
        BTA(pick)(bt_ix[j]);
    }
    say("CONNECTING", bt_nm[j]);
}
static void bt_poll(void)
{
    int st, pk, up, ev;
    if (!lst.open)
        lst.bt = 0;
    up = lst.open ? lst.bt : 0;
    if (bt.boot && plat_ble_state() == BLE_READY) {   /* power-on: the last device again, if audio was on */
        bt.boot = 0;
        if (bt.want) {
            BTA(on)(1);
            if (BTA(known)(0, 0)) {
                bt.cur = 0;
                BTA(reconnect)(0);
            }
        }
#if FM1B_BLE_MIDI
        if (!bt.midi)                            /* Bluetooth MIDI was off: off again (fm1-base starts it at every
                                                  * power-on; the radio stays up for the audio) */
            plat_ble_enable(0);
#endif
    }
    if (up == 1 && bt.list != 1) {               /* the audio list opened: look (not while a device is linked) */
        BTA(on)(1);
        st = BTA(state)();
        if (!bt_linking(st) && st != PLAT_BTA_STREAMING)
            BTA(scan)(1);
    } else if (up != 1 && bt.list == 1) {        /* and closed: stop looking; off again if it was off */
        if (BTA(state)() == PLAT_BTA_SCANNING)
            BTA(scan)(0);
        if (!bt.want)
            BTA(on)(0);
    }
    bt.list = (uint8_t)up;
    st = BTA(state)();
    if (st != bt.was) {
        char nm[17];
        if (!BTA(known)(bt.cur, nm))
            nm[0] = 0;
        if (st == PLAT_BTA_STREAMING)
            say("BT AUDIO", nm);
        else if (st == PLAT_BTA_REFUSED)
            say_no("BT AUDIO", "refused");
        else if (st == PLAT_BTA_FAILED && (bt_linking(bt.was) || bt.was == PLAT_BTA_STREAMING))
            say_no("BT AUDIO", bt.was == PLAT_BTA_STREAMING ? "lost" : "no answer");
        bt.was = (uint8_t)st;
    }
#if FM1B_BLE_MIDI
    btdev_page(up == 2);                         /* the MIDI devices: looked for while their list is up */
    while ((ev = btdev_event()) != BTDEV_NONE)
        if (ev == BTDEV_CONNECTED)
            say("CONNECTED", btdev_name());
        else if (ev == BTDEV_NO_ANSWER || ev == BTDEV_LOST)
            say_no(btdev_word(ev), btdev_name());
    if (up == 2 && plat_ble_linked() && !btdev_busy()) {   /* a computer connected meanwhile: no devices */
        lst.open = 0;
        say_no("NO DEVICE", "computer connected");
    }
#else
    (void)ev;
#endif
    pk = BT_PASSKEY();
    if (pk != bt.pin) {                          /* the pairing code, said digit by digit (the header shows it) */
        bt.pin = pk;
        if (pk >= 0) {
            char t[12];
            for (int i = 5, v = pk; i >= 0; i--, v /= 10)
                t[2 * i] = (char)('0' + v % 10), t[2 * i + 1] = ' ';
            t[11] = 0;
            sp_msg("PIN", t, ANN_NOW);
        }
    }
}

static void action_run(int a)
{
    song_t *sg = &pats.song;
    int cur = ui.name_slot <= sg->len ? ui.name_slot : sg->len;
#if MOD_SONG
    if (bake_aimed(a)
#if SIG_BUILT
        || ((a == A_COPY_EMPTY || a == A_BAKE_NEW) && sel_trk() == MACH_SIG_TRK &&   /* (a pattern made and picked:
                                                  * track 5's pick refused in a signature bake's scene, scene_pat_go;
                                                  * refused first, fix 2) */
            bake_target(MACH_SIG_TRK, pats.scene[cur_scene()].pat[MACH_SIG_TRK]))
#endif
        ) {
        say_no("BAKING", "into this pattern");
        lst.open = 0;
        return;
    }
    if (steps_page(ui.page) && steps_locked(sel_trk()) && act_writes_pat(a)) {
        say_no("MACHINE SCENE", "bake to edit");
        lst.open = 0;
        return;
    }
#endif
    switch (a) {
    case A_CLEAR_NOTES:
        act_clear_notes();
        say("CLEARED", "notes");
        break;
    case A_CLEAR_LOCKS: act_clear_locks(); say("CLEARED", "locks"); break;
    case A_CLEAR_BOTH: act_clear_notes(); act_clear_locks(); say("CLEARED", "notes and locks"); break;
    case A_COPY_PAT: case A_COPY_BAR: case A_COPY_STEP:
        clip_trk = (uint8_t)sel_trk();
        clip_pat = (uint8_t)cur_pat(sel_trk());
        clip_kind = a == A_COPY_PAT ? CK_PAT : a == A_COPY_BAR ? CK_BAR : CK_STEP;
        clip_from = (uint8_t)(a == A_COPY_BAR ? ui.bar * 16 : a == A_COPY_STEP ? step_shown(ui.held_first) : 0);
        clip_ok = 1;
        ui.held_used = 1;
        say("COPIED", a == A_COPY_PAT ? "pattern" : a == A_COPY_BAR ? "bar" : "step");
        break;
    case A_PASTE_PAT: act_paste_pat(); break;
    case A_CLEAR_STEP_LOCKS: step_clear_locks_held(); break;
    case A_PASTE_BAR: case A_PASTE_STEP: case A_PASTE_LOCKS: act_paste(a == A_PASTE_LOCKS); break;
    case A_BAKE: act_bake(); break;
    case A_BAKE_NEW: act_bake_new(); break;
#if MOD_SONG
    case A_BAKE_SCENE: act_bake_scene(); break;
#if FUG_BAKE
    case A_BAKE_FUGUE: act_bake_fugue(); break;
#endif
    case A_REROLL_TRK: case A_REROLL_SC: {       /* page 2: new seeds, the scene's track (ALGO's) or its four; one stage */
        int sc = cur_scene(), t = a == A_REROLL_TRK ? sel_trk() % MACH_NTRK : -1;
        if (!mach_scene(&pats.mach, sc))
            break;
#if FUG_MODE
        if (fug_algo_sc() >= 0 && t <= 0)        /* (a fugue scene: REROLL VOICE for voices 2-4 only, voice 1's seed the
                                                  * theme's; no REROLL SCENE: Task 11a. Its rows are absent: pages.c) */
            break;
#endif
        bake_lose(sc);
        undo_mach(sc, t < 0 ? 0xFF : t, 4, 0);
        mach_reroll(&pats.mach, sc, t, plat_ms() * 2654435761u + ui.frame);
#if SONG_LIVE                                    /* (page 2's: a machine mode's; none while the machine is held back) */
        style_sounds_reseed(sc);                 /* (track 1's new seed: the pools' picks, at the bar line; Task 16p) */
#endif
        mark_dirty();
        say("REROLLED", t < 0 ? "the scene's seeds" : TRACK_NAME[t]);
        break;
    }
#endif
#if FUG_MODE
    case A_NEW_THEME: {                          /* (fugue Task 12) a fugue scene's new theme: four new seeds and ENTRY
                                                  * exposition, one U_MACH stage (the seeds' 0xFF, knob 8: the scene
                                                  * byte with them); playing, the exposition restarts at the next bar
                                                  * line, its first entrant alone with the new subject (the interrupt's:
                                                  * seq_fug_restart posts the request, after the seeds) */
        int sc = fug_algo_sc();
        mach_sc_t *c;
        if (sc < 0)
            break;
        c = &pats.mach.sc[sc];
        bake_lose(sc);
        undo_mach(sc, 0xFF, 8, 0);
        mach_reroll(&pats.mach, sc, -1, plat_ms() * 2654435761u + ui.frame);
        c->rsv = mach_rsv_put(mach_strict(c), 0);
        style_sounds_reseed(sc);
        if (playing())
            seq_fug_restart(&seq, sc);
        mark_dirty();
        say("NEW THEME", "exposition");
        break;
    }
#endif
    case A_GEN_RESET: ask("RESET GENERATORS?", act_gen_reset); return;   /* (the question: the parameters are outside the undo) */
    case A_ROT_FWD: act_rotate(1); say("ROTATED", "forward"); break;
    case A_CLEAR:
        action_run(ui.pick_clear % 3u == 0 ? A_CLEAR_NOTES : ui.pick_clear % 3u == 1 ? A_CLEAR_LOCKS : A_CLEAR_BOTH);
        return;
    case A_ROTATE: {                             /* (its steps one undo) */
        int r = pick_amount(ui.pick_rot);
        char t[12];
        undo_pat(sel_trk(), cur_pat(sel_trk()), 0);
        for (int i = 0; i < (r < 0 ? -r : r); i++)
            act_rotate(r < 0 ? -1 : 1);
        num_s((uint32_t)(r < 0 ? -r : r), s_cat(t, r < 0 ? "left " : "right "));
        say("ROTATED", t);
        break;
    }
    case A_SHIFT: {
        int v = pick_amount(ui.pick_shift);
        char t[12];
        if (pattern_shift(sel_trk(), v, 0)) {
            num_s((uint32_t)(v < 0 ? -v : v), s_cat(t, v < 0 ? "-" : "+"));
            say("SHIFTED", t);
        }
        break;
    }
    case A_PASTE:
        if (ui.pick_paste & 1u)
            act_paste(1);
        else if (clip_kind == CK_BAR)
            act_paste(0);
        else
            act_paste_pat();
        break;
    case A_COPY_EMPTY: act_copy_empty(); break;
    case A_COPY_SOUND: snd_clip = (uint8_t)(sel_trk() + 1); say("COPIED", "sound"); break;
    case A_PASTE_SOUND: act_paste_sound(); break;
    case A_COPY_KEY:
        key_clip = (uint8_t)(sel_trk() + 1);
        key_clip_k = (uint8_t)(ui.dsound % DL_NSOUND);
        say("COPIED", DL_SOUND_NAME[key_clip_k]);
        break;
    case A_PASTE_KEY: act_paste_key(); break;
    case A_COPY_SCENE: {
        char t[8];
        scene_clip = (uint8_t)(cur_scene() + 1);
        num_s((uint32_t)scene_clip, s_cat(t, "S"));
        say("COPIED", t);
        break;
    }
    case A_PASTE_SCENE: act_paste_scene(); break;
    case A_DUP_SLOT:
        if (cur >= sg->len) {
            say_no("NO SLOT HERE", 0);
            return;
        }
        if (sg->len >= NSONG) {
            say_no("SONG FULL", "64 slots");
            return;
        }
        undo_arr();
        for (int i = sg->len; i > cur + 1; i--)
            sg->slot[i] = sg->slot[i - 1];
        sg->slot[cur + 1] = sg->slot[cur];
        sg->len++;
        song_edited(cur + 1, 1);
        ui.name_slot = (uint8_t)(cur + 1);
        mark_dirty();
        say("DUPLICATED", "slot");
        break;
    case A_CLEAR_BAR: act_clear_bar(); break;
    case A_ROT_BACK: act_rotate(-1); say("ROTATED", "back"); break;
    case A_DUP_BAR: act_dup_bar(); break;
    case A_DOUBLE: act_double(); break;
    case A_ENGINE: {                             /* another engine: its first sound */
        int f = preset_first(ui.pick_engine);
        set_tp(sel_trk(), TP_ENGINE, ui.pick_engine);
        if (f >= 0) {
            preset_apply(sel_trk(), f);
            ui.preset_i = (uint16_t)f;
        }
        say("ENGINE", EG_NAME[ui.pick_engine % NENGINE]);
        break;
    }
    case A_EFFECT: {
        int ft = fx_page(ui.page) ? (ui.page == P_FX1 ? AUX_FX1 : AUX_FX2) : sel_trk();
        set_tp(ft, TP_ENGINE, ui.pick_fx % NFXPICK);
        say("EFFECT", fx_label(ui.pick_fx % NFXPICK));
        break;
    }
    case A_PRESET:
        if (NPRESETS) {
            load_preset(sel_trk(), &PRESETS[ui.pick_preset % NPRESETS]);
            ui.preset_i = ui.pick_preset;
            say("PRESET", PRESETS[ui.pick_preset % NPRESETS].name);
        }
        break;
    case A_SCRAMBLE: act_scramble(); say("SCRAMBLED", 0); break;
    case A_SAVE_PRESET: act_save_preset(ui.pick_slot % NUSER_PRESETS); return;
    case A_KIT: act_kit(ui.pick_kit % NKITS); break;
    case A_SAVE_KIT: act_save_kit(ui.pick_kslot % NUSER_KITS); return;
    case A_INIT:
        undo_sound(sel_trk());
        sound_reset(proj.trk[sel_trk()].par, proj.trk[sel_trk()].par[TP_ENGINE]);
        memset(proj.trk[sel_trk()].name, 0, NAME_LEN);
        engine_set_all(sel_trk());
        mark_dirty();
        say("RESET", EG_NAME[proj.trk[sel_trk()].par[TP_ENGINE] % NENGINE]);
        break;
#if SIG_BUILT
    case A_SIGNATURE:
#endif
    case A_FOLLOW: case A_USB_AUDIO: case A_COUNT_IN: case A_THEME: case A_LARGE_TYPE: case A_PLAYMODE: case A_FTYPE: case A_FX_HP: case A_FX_LP:
    case A_FX_SEND: case A_PUMP_BY: case A_PUMP_REL: case A_PUMP_ACC: case A_LEVEL: case A_SCENE_AT: case A_AUTOSAVE:
    case A_MIDI_OUT: case A_LOOP_FREE: case A_CC_OUT: case A_SCENES_OUT: case A_MIDI_CC: case A_USB_HOST: case A_KIT_FILTER:
    case A_CC_IN: case A_FX_WIDTH:
        return;   /* (ALGORITHM sets them; SEL
                                                                                    * leaves the list) */
    case A_REMOVE_NOTE: act_remove_note(lst.sel); break;
    case A_INSERT_SLOT:
        if (sg->len >= NSONG) {
            say_no("SONG FULL", "64 slots");
            return;
        }
        undo_arr();
        for (int i = sg->len; i > cur; i--)
            sg->slot[i] = sg->slot[i - 1];
        sg->slot[cur].scene = (uint8_t)cur_scene();
        sg->slot[cur].rep = cur ? sg->slot[cur - 1].rep : SONG_REP_DEF;
        sg->len++;
        song_edited(cur, 1);
        ui.name_slot = (uint8_t)cur;
        mark_dirty();
        say("INSERTED", "this scene");
        break;
    case A_DELETE_SLOT:
        if (cur >= sg->len) {
            say_no("NO SLOT HERE", 0);
            return;
        }
        undo_arr();
        for (int i = cur; i + 1 < sg->len; i++)
            sg->slot[i] = sg->slot[i + 1];
        sg->len--;
        song_edited(cur, 0);
        mark_dirty();
        say("DELETED", "slot");
        break;
    case A_CLEAR_SONG: ask("CLEAR THE SONG?", do_clear_song); return;
    case A_PLAY_SONG:                            /* (from the top: slot 1; playing: stopped, then from the top as from a stop) */
        ui.page = P_SONG;
        ui.name_slot = 0;
        if (playing()) {
            engine_transport(0);
            rec_off();
            song_top = 1;
            song_top_t = plat_ms();
            break;
        }
        play_press();
        break;
    case A_LOAD_PROJ:
        ui.ask_arg = ui.pick_slot % NPROJ;
        if (unsaved_work())
            ask("LOSE UNSAVED CHANGES?", do_load_proj);
        else {
            do_load_proj();
            lst.open = 0;                        /* (the other song: back to its page, as after the question) */
        }
        return;
    case A_NEW_PROJ: ask(unsaved_work() ? "LOSE UNSAVED CHANGES?" : "NEW PROJECT?", do_new_proj); return;
    case A_RANDOM_SOUNDS: ask("NEW SOUNDS ON T2 TO T8?", do_random_sounds); return;
    case A_SAVE_TO: act_save_slot(ui.pick_save % NPROJ); break;
    case A_CLEAR_SCENE: act_clear_scene_ask(); return;
    case A_PANIC: engine_panic(); say("ALL NOTES OFF", 0); break;
    case A_BT_AUDIO:                             /* (ALGORITHM or SEL: on or off) */
        bt_audio_set(!bt.want);
        say("BT AUDIO", bt.want ? "on" : "off");
        return;
    case A_BT_ADEV: bt_list(1); return;
#if FM1B_BLE_MIDI
    case A_BT_MIDI:                              /* (ALGORITHM or SEL: on or off) */
        bt_midi_set(!bt.midi);
        say("BT MIDI", bt.midi ? "on" : "off");
        return;
    case A_BT_DEVICE:
        if (!bt.midi) {
            say_no("BT MIDI OFF", "turn it on first");
            return;
        }
        bt_list(2);
        return;
#endif
    case A_BT_DEV: bt_row(); break;
    case A_BT_LOOK:
        if (bt_linking(BTA(state)()) || BTA(state)() == PLAT_BTA_STREAMING)
            BTA(hangup)();                       /* (looking ends the link: the radio does one or the other) */
        BTA(on)(1);
        BTA(scan)(1);
        say("LOOKING", "for headphones, speakers");
        return;
    case A_BT_FORGET: {
        char q[32], nm[17];
        if (!BTA(known)(ui.pick_bt, nm))
            return;
        ui.ask_arg = ui.pick_bt;
        s_cat(s_cat(s_cat(q, "FORGET "), nm), "?");
        ask(q, do_bt_forget);
        return;
    }
#if FM1B_BLE_MIDI
    case A_BT_DISCONNECT:
        if (btdev_save() == BTDEV_LET_GO)
            say("DISCONNECTED", btdev_name());
        break;
#endif
    default: break;
    }
    lst.open = 0;
}
#if MOD_SONG
static void idea_pick(int fresh);
#endif
static void list_sel(void)
{
    list_build();
    if (!lst.n)
        return;
#if MOD_SONG
    if (ui.idea) {                               /* the "new idea" question: NEW PROJECT or THIS PROJECT */
        idea_pick(lst.row[lst.sel].id == A_NEW_PROJ);
        return;
    }
#endif
    if (lst.row[lst.sel].kind == LK_KNOB || (lst.row[lst.sel].kind == LK_PICK && pick_sets(lst.row[lst.sel].id))) {
        lst.open = 0;                                /* (a setting or a knob: ALGORITHM changed it; SEL is back) */
        return;
    }
    if (lst.row[lst.sel].kind == LK_ACTION || lst.row[lst.sel].kind == LK_PICK)
        action_run(lst.row[lst.sel].id);
}

/* ------------------------------------------------------------- input --- */
static void save_key(int k)
{
    int w = ui.knote[k];
    if (w > 15)
        return;
    if (ui.page >= P_ENGINE && ui.page <= P_PLAYERS4 && ui.page != P_THROWS && !is_aux(sel_trk())) {
        act_save_preset(w);
        return;
    }
    if (w >= NPROJ) {
        say_no("THREE SLOTS", "white keys 1 to 3");
        return;
    }
    act_save_slot(w);
}
static void input(void)
{
    uint32_t btn = plat_buttons(), keys = plat_keys(), ch, i;
    int32_t e, ev[NE];
    ch = btn ^ ui.btn;
    ui.btn = btn;
    if (ch || keys != ui.keys)
        sp_in_t = plat_ms();
    for (i = 0; i < NB; i++) {
        uint32_t m = 1u << i;
        int hold = i != B_PLAY;
        if (!(ch & m))
            continue;
        if (btn & m) {
            ui.any_btn = 1;
            ui.card = 0;
            ui.btn_used |= btn & ~m;
            ui.btn_used &= ~m;
            ui.btn_t[i] = plat_ms();
            if (i == B_HOME && ui.ask) {
                ask_end(0);
                ui.btn_used |= m;
                continue;
            }
            if ((i == B_REC || i == B_PLAY) && home_held() && !ui.ask) {
                do_undo(i == B_PLAY);
                ui.btn_used |= m | 1u << B_HOME;
                continue;
            }

            if (ui.held && steps_page(ui.page) && i == B_ARP && is_seqt(sel_trk())) {   /* the held steps' tricks */
                ui.trickpg = 1;
                ui.lockpg = 0;
                ui.held_used = 1;
                ui.touched = -1;
                ui.btn_used |= m;
                continue;
            }
            if (ui.held && steps_page(ui.page) && (i == B_EDIT || i == B_ENV || i == B_FX || i == B_LFO) &&
                !is_aux(sel_trk())) {
                ui.trickpg = 0;
                ui.lockpg = (uint8_t)(1 + (i == B_EDIT ? P_ENGINE : i == B_ENV ? P_ENV
                                           : i == B_FX ? (is_drum(sel_trk()) ? P_SENDS : P_CHARACTER) : P_LFO));
                if (is_drum(sel_trk())) {           /* a kit's locks reach the key the step plays: the one shown
                                                     * if the step has it, else the step's first */
                    const step_t *st = &tpat(sel_trk())->st[step_shown(ui.held_first)];
                    if (!kit_has(st, ui.dsound + 1) && kit_first(st))
                        ui.dsound = (uint8_t)(kit_first(st) - 1);
                }
                ui.held_used = 1;
                ui.touched = -1;
                ui.btn_used |= m;
                continue;
            }
            if (ui.page == P_STEPS && i == B_SEQ && is_seqt(sel_trk()) && !is_drum(sel_trk()) &&
                (ui.held || ui.chordmode)) {   /* a tap toggles chord mode; on, it writes past the step's own
                                               * release too, until a tap turns it off again */
                if (!ui.chordmode) {
                    ui.chord_held = ui.held;
                    ui.chord_bar = ui.bar;
                    ui.chord_pat = (uint8_t)cur_pat(sel_trk());
                    ui.chord_pool = (uint8_t)(pl_type(sel_trk()) == PL_RAND);
                }
                ui.chordmode = (uint8_t)!ui.chordmode;
                if (!ui.chordmode)
                    ui.chord_pool = 0;
                ui.chord_down = 0;
                say(ui.chord_pool ? "POOL" : "CHORD", ui.chordmode ? "on" : "off");
                ui.held_used = 1;
                ui.touched = -1;
                ui.btn_used |= m;
                continue;
            }
            if (i == B_REC && playing() && !ui.ask) {
                rec_down();
                continue;
            }
            if (!hold)
                button_down((int)i);
        } else {
            if (ui.card == i + 1u)
                ui.card = 0;
            if (i == B_REC && ui.rec_held) {
                rec_up();
                continue;
            }
            if (hold && !(ui.btn_used & m))
                button_up((int)i);
        }
    }
    if ((btn & (1u << B_OCTDN | 1u << B_OCTUP)) == (1u << B_OCTDN | 1u << B_OCTUP))
        ui.btn_used |= 1u << B_OCTDN | 1u << B_OCTUP;
    holds();
    ch = keys ^ ui.keys;
    ui.keys = keys;
    for (i = 0; i < NKEYS; i++)
        if (ch >> i & 1u) {
            if (keys >> i & 1u) {
                ui.card = 0;
                ui.btn_used |= btn;
                key_down((int)i);
            } else {
                if (ui.kmode[i] == KM_SAVE) {
                    ui.kmode[i] = KM_NONE;
                    save_key((int)i);
                } else
                    key_up((int)i);
            }
        }
    for (i = 0; i < NE; i++)
        if ((ev[i] = plat_enc((int)i)) != 0) {
            sp_in_t = plat_ms();
            ui.card = 0;
            ui.btn_used |= btn;
        }
    if (btn || keys || ch)
        ui.act_t = plat_ms();
    if (ui.ask)
        return;
    if ((e = ev[EN_SELECT]) != 0 && ui.lockpg) {  /* the lock editor: the module's other pages (the track's own) */
        int g = page_group(ui.lockpg - 1), f = PAGE_BTN[g].first, n = group_n(g), pg = grp_index(ui.lockpg - 1);
        if (PAGE_BTN[g].btn == B_FX) {           /* the track's own: Character and Sends */
            f = P_CHARACTER;
            n = 2;
            pg = ui.lockpg - 1 - f;
            pg = ((pg + (e > 0 ? 1 : -1)) % n + n) % n;
            ui.lockpg = (uint8_t)(f + pg + 1);
        } else {                                 /* (grp_page: the track's own order, EDIT's remapped) */
            pg = ((pg < 0 ? 0 : pg) + (e > 0 ? 1 : -1)) % n;
            ui.lockpg = (uint8_t)(grp_page(g, (pg + n) % n) + 1);
        }
        e = 0;
    }
    if (e) {
        if (home_held())
            set_tempo_x10((int)proj.tempo_x10 + accel(EN_SELECT, e) * 10);
        else if (lst.open)
            list_move(e);
        else
            page_turn(e > 0 ? 1 : -1);
    }
    if ((e = ev[EN_ALGO]) != 0) {
        if (lst.open)
            list_change(e);
        else if (page_btn_held(B_EDIT) && !is_aux(sel_trk())) {   /* EDIT held: ALGORITHM picks the engine */
            ui.pick_engine = (uint8_t)eg_step(proj.trk[sel_trk()].par[TP_ENGINE], e > 0 ? 1 : -1);
            if (ui.pick_engine != proj.trk[sel_trk()].par[TP_ENGINE])
                action_run(A_ENGINE);
#if MOD_SONG
        } else if (ui.page == P_MACH && mach_on()) {   /* page 2: tracks 1-4, round */
            track_select(((sel_trk() % MACH_NTRK + (int)e) % MACH_NTRK + MACH_NTRK) % MACH_NTRK);
#if FUG_MODE
            if (fug_algo_sc() >= 0) {                /* (a fugue scene: the voice said, its row S A T B; then its knobs,
                                                  * as any track's; Task 11b) */
                static const char *const VOICE[MACH_NTRK] = {"soprano", "alto", "tenor", "bass"};
                sp_msg(VOICE[sel_trk() % MACH_NTRK], 0, ANN_NOW);
            }
#endif
#endif
#if FUG_MODE
        } else if (ui.page == P_MODE && fug_algo_sc() >= 0) {   /* a fugue scene's page 1 (fugue Task 11a): ALGO its STRICT,
                                                  * 0-100 in steps of 5 (rsv bits 0-6; ENTRY, bit 7, kept), one U_MACH
                                                  * whole-scene stage a run of turns, as the style's; no style there, so no
                                                  * sound and no player is ever assigned (the T9b fix 1 carry: a dropped
                                                  * track 4 stays off). The next bar built reads it (fugue_glue.c fug_read) */
            int s0 = mach_strict(&pats.mach.sc[fug_algo_sc()]);
            int s = clampi((e > 0 ? s0 / 5 * 5 : (s0 + 4) / 5 * 5) + 5 * (int)e, 0, 100);
            char w[24];
            fug_strict_set(fug_algo_sc(), s);      /* (0xFD: the scene's STRICT, U_MACH) */
            s_cat(s_cat(num_s((uint32_t)s, w), " "), fug_band(s));
            say("STRICT", w);
#endif
        } else if (ui.page == P_MODE && mach_style_sc() >= 0) {   /* a machine mode's page 1: the scene's style (product
                                                  * line §8), with its sounds and players (style_apply), one undo stage */
            mach_sc_t *c = &pats.mach.sc[mach_style_sc()];
            int s = clampi(c->style + (e > 0 ? 1 : -1), 0, NSTYLE - 1);
            if (s != c->style) {
#if MOD_SONG
                int was = c->style;
                undo_mach(mach_style_sc(), 0xFE, 5, UNDO_RUN_MS);   /* (the whole scene: one stage a run of ALGO's turns) */
                c->style = (uint8_t)s;           /* (one byte: the players read it at use) */
                style_apply(mach_style_sc(), was, s);
                sty_scale(was, s);
#else
                c->style = (uint8_t)s;
#endif
                mark_dirty();
            }
            say("STYLE", STYLE_NAME[s]);
        } else
            track_step((int)e);
    }
    if ((e = ev[EN_PRESET]) != 0) {
        if (home_held())
            scene_go(scene_next(e > 0 ? 1 : -1), SCENE_BAR);
        else
            presets(e);
    }
    for (i = 0; i < 4; i++)
        if ((e = ev[EN_K1 + i]) != 0) {
#if FUG_MODE
            if (lst.open && !ui.card && !(i == 0 && ui.idea))   /* (fugue Task 9a: KNOB 1 walks the modes under the "new
                                                  * idea" question, mode_knob; else song could not reach compose past fugue) */
#else
            if (lst.open && !ui.card)
#endif
                continue;
            knob((int)i, e);
        }
}

/* ------------------------------------------------------------- lights --- */
static void leds(void)
{
    uint32_t b = 0, k = 0, dim = 0, mid = 0, i;
    int trk = sel_trk(), rec = recording();
    if (playing())
        b |= 1u << B_PLAY;
    if (rec)
        b |= 1u << B_REC;
    if (ui.dirty)
        b |= 1u << B_SAVE;
    b |= 1u << PAGE_BTN[page_group(ui.page)].btn;   /* (Arrange and Song: the button they were entered from) */
    if (proj.lights) {
        if ((steps_page(ui.page) || kit_edit_steps()) && is_seqt(trk)) {   /* (a kit's EDIT pages: its steps too) */
            const tpat_t *tp = tpat(trk);
            int ph = eng_step[trk];
            for (i = 0; i < 16; i++) {
                int s = ui.bar * 16 + (int)i;
                if ((steps_page(ui.page) ? step_on(&tp->st[s], trk) : kit_has(&tp->st[s], ui.dsound + 1)) && s < tp->len)
                    mid |= 1u << WHITE_K[i];         /* (the steps with notes: the mid level, brighter than the glow; a
                                                      * kit's EDIT pages: the steps of the key shown) */
                if (playing() && s == ph)
                    k |= 1u << WHITE_K[i];
            }
            if (is_drum(trk))
                k |= 1u << BLACK_K[ui.dsound % 11];
            k |= ui.keys;
        } else if (ui.page == P_GLFO) {          /* the shared LFO: the tracks it moves, the kit sound (12: all) */
            int ks = proj.trk[AUX_BRAIN].par[TP_P1];
            for (i = 0; i < NTRK; i++)
                if (glfo_route() >> i & 1u)
                    k |= 1u << BLACK_K[i];
            k |= 1u << WHITE_K[ks >= 1 && ks <= NDRUM ? ks - 1 : NDRUM];
            k |= ui.keys;
        } else if (ui.page == P_ARRANGE && kit_mute_hold() >= 0) {   /* a kit's black key held: its sounds playing */
            int ks = kit_slot(ui.knote[kit_mute_hold()] & 0x7F);
            for (i = 0; i < NDRUM; i++)
                if (ks < 0 || !(seq.kmute[ks] >> i & 1u))
                    k |= 1u << WHITE_K[i];
            k |= 1u << kit_mute_hold();
        } else if (ui.page == P_ARRANGE) {       /* the page of scenes on the white keys (scene_pg) */
            int f = ui.scene_pg * 16;
            for (i = 0; i < 16; i++)
                if (pats.scene[f + i].used)
                    dim |= 1u << WHITE_K[i];
            if (cur_scene() / 16 == ui.scene_pg)
                k |= 1u << WHITE_K[cur_scene() % 16];
            if (playing() && seq.cue < NSCENE && seq.cue / 16 == ui.scene_pg && seq.cue != cur_scene() &&
                (seq.step_tick & 3u) < 2u)
                k |= 1u << WHITE_K[seq.cue % 16];        /* the scene cued blinks on the beat */
            for (i = 0; i < NSEQT; i++)              /* a track's black key: off muted, full the selected, mid the rest */
                if (!(seq.mute >> i & 1u)) {
                    if ((int)i == trk)
                        k |= 1u << BLACK_K[i];
                    else
                        mid |= 1u << BLACK_K[i];
                }
#if MOD_SONG
        } else if ((ui.page == P_MODE || ui.page == P_MACH) && mach_on()) {   /* a machine mode's HOME pages: the black
                                                  * keys' scenes (in use: dim; playing: full; cued: blinks on the beat) */
            for (i = 0; i < MACH_NSC; i++)
                if (mach_scene(&pats.mach, (int)i))
                    dim |= 1u << BLACK_K[i];
            if (cur_scene() < MACH_NSC)
                k |= 1u << BLACK_K[cur_scene()];
            if (playing() && seq.cue < MACH_NSC && seq.cue != cur_scene() && (seq.step_tick & 3u) < 2u)
                k |= 1u << BLACK_K[seq.cue];
            k |= ui.keys;
#endif
        } else if (ui.page == P_MIX) {           /* Mix's black keys: T1-T8, then FX I and FX II (they have no mute) */
            static const uint8_t MT[10] = {0, 1, 2, 3, 4, 5, 6, 7, AUX_FX1, AUX_FX2};
            for (i = 0; i < 10; i++)
                if (MT[i] >= NSEQT || !(seq.mute >> MT[i] & 1u)) {
                    if (MT[i] == trk)
                        k |= 1u << BLACK_K[i];
                    else
                        mid |= 1u << BLACK_K[i];
                }
            k |= ui.keys;                         /* (white keys: play, same as every other page) */
        } else
            k |= ui.keys;
        if (ui.page == P_THROWS || sel_trk() == AUX_PUNCH) {   /* the throws in effect */
            for (i = 0; i < 24; i++) {
                int fx = punch_of_key((int)i);
                if (fx >= 0 && (fx < PX_MEL ? (eng_punch_drum >> fx & 1u) : (eng_punch_mel >> (fx - PX_MEL) & 1u)))
                    k |= 1u << i;
            }
        }
    }
    loom_lights(b, k, proj.lights == 1, (dim | mid) & ~k, rec);
    plat_lights_mid(0, mid & ~k);
}

/* ------------------------------------------------------ screen reader --- */
#define SP_IN_MS 400u
static struct {
    uint32_t page, trk, kh[4], lh, nh;
    int16_t tempo;
    int8_t playing;
    uint8_t started, step, scene;
} sp PLAT_POOL;
static char sp_buf[ANN_MAX + 1] PLAT_POOL;
static uint32_t sp_n;
static void sp_cat(const char *s)
{
    while (s && *s && sp_n < ANN_MAX)
        sp_buf[sp_n++] = *s++;
    sp_buf[sp_n] = 0;
}
static void sp_int(int v)
{
    char b[12];
    if (v < 0) {
        sp_cat("minus ");
        v = -v;
    }
    num_s((uint32_t)v, b);
    sp_cat(b);
}
static void sp_end(const char *s)
{
    while (sp_n && sp_buf[sp_n - 1] == ' ')
        sp_n--;
    sp_buf[sp_n] = 0;
    if (sp_n && sp_buf[sp_n - 1] != '.' && sp_buf[sp_n - 1] != '?' && sp_buf[sp_n - 1] != ':')
        sp_cat(s);
    else if (sp_n)
        sp_cat(" ");
}
static void sp_text(const char *s)
{
    for (; s && *s && sp_n < ANN_MAX; s++)
        if (*s == '>' || *s == '|')
            sp_cat(", ");
        else if (*s != ' ' || (sp_n && sp_buf[sp_n - 1] != ' '))
            sp_buf[sp_n++] = *s;
    while (sp_n && sp_buf[sp_n - 1] == ' ')
        sp_n--;
    sp_buf[sp_n] = 0;
}
static void sp_note(const char *s)
{
    int k = 1, ok = s[0] >= 'A' && s[0] <= 'G';
    if (ok && (s[1] == '#' || s[1] == 'b'))
        k = 2;
    for (int j = k; ok && s[j]; j++)
        ok = (s[j] >= '0' && s[j] <= '9') || (s[j] == '-' && j == k);
    if (!ok || !s[k]) {
        sp_text(s);
        return;
    }
    sp_buf[sp_n < ANN_MAX ? sp_n++ : sp_n] = s[0];
    sp_buf[sp_n] = 0;
    if (k == 2)
        sp_cat(s[1] == '#' ? " sharp" : " flat");
    sp_cat(s[k] == '-' ? " minus " : " ");
    sp_cat(s + k + (s[k] == '-'));
}
static void sp_msg(const char *a, const char *b, uint32_t flags)
{
    char t[100];
    uint32_t i, k = 0;
    if (!ann_on())
        return;
    for (i = 0; i < 48u && a && a[i]; i++)
        t[k++] = a[i];
    if (b && b[0] && k)
        t[k++] = ' ';
    for (i = 0; i < 48u && b && b[i]; i++)
        t[k++] = b[i];
    while (k && t[k - 1] == '.')
        k--;
    t[k] = 0;
    sp_n = 0;
    sp_text(t);
    ann_say(sp_buf, 0, flags);
    sp_said = 1;
}
static void sp_value(const knob_t *k)
{
    const char *v = k->val;
    if (s_eq(v, "-")) {
        sp_cat("none");
        return;
    }
    if (k->name && s_eq(k->name, "pan")) {
        if (v[0] == 'C' && !v[1])
            sp_cat("center");
        else if (v[0] == 'L' || v[0] == 'R') {
            sp_cat(v[0] == 'L' ? "left " : "right ");
            sp_cat(v + 1);
        } else
            sp_text(v);
        return;
    }
    sp_note(v);
}
static void sp_knob(const knob_t *k)
{
    sp_text(k->name);
    sp_cat(" ");
    sp_value(k);
}
static void sp_parts(const char *s)
{
    while (*s) {
        uint32_t n = 0, c = ctl_len(s), colon = 0;
        while (s[n] && s[n] != '|')
            n++;
        for (uint32_t j = c; j < n; j++)
            colon |= s[j] == ':';
        if (c) {
            for (uint32_t a = 0, j = 0; j <= c; j++)
                if (j == c || (s[j] == '+' && !(j == 3 && s[0] == 'O'))) {
                    char w[8];
                    uint32_t m = j - a < 7u ? j - a : 7u;
                    for (uint32_t q = 0; q < m; q++)
                        w[q] = s[a + q];
                    w[m] = 0;
                    if (a)
                        sp_cat(" and ");
                    sp_cat(s_eq(w, "KEYS") ? "keys" : s_eq(w, "WHITE") ? "white keys" : s_eq(w, "BLACK") ? "black keys"
                           : s_eq(w, "PRESET") ? "PRESETS" : s_eq(w, "KNOBS") ? "knobs" : w);
                    a = j + 1;
                }
            if (!colon)
                sp_cat(":");
        }
        for (uint32_t j = c; j < n && sp_n < ANN_MAX; j++)
            sp_buf[sp_n++] = s[j];
        sp_buf[sp_n] = 0;
        sp_end(". ");
        s += n;
        if (*s == '|')
            s++;
    }
}
static void sp_knobs(knob_t *k)                     /* the page's knobs as they are said (the summary, a knob's change) */
{
    page_knobs(k);
#if MOD_SONG
    if (ui.page == P_MACH)
        mach_knobs_say(k);                           /* (a baked track: "baked P<n>", no speed, as its row shows it) */
#endif
}
static void sp_page(void)
{
    int g = page_group(ui.page), n = group_n(g), d = grp_index(ui.page), any = 0;
    char t[80];
    knob_t k[4];
    sp_cat(page_name_of(ui.page, sel_trk()));
    if (n > 1) {
        sp_cat(", page ");
        sp_int(d + 1);
        sp_cat(" of ");
        sp_int(n);
    } else
        sp_cat(" page");
    page_tag(t);
    if (*t) {
        sp_cat(". ");
        sp_text(t);
    }
    sp_knobs(k);
    for (int i = 0; i < 4; i++)
        if (k[i].name) {
            sp_cat(any++ ? ", " : ": ");
            sp_knob(&k[i]);
        }
}
static void sp_state(void)
{
    sp_cat(playing() ? "playing" : "stopped");
    if (seq.rec || seq.rec_wait)
        sp_cat(", recording");
    if (ui.rec_armed)
        sp_cat(", step record");
    sp_cat(", tempo ");
    sp_int((int)(proj.tempo_x10 / 10u));
    sp_cat(", scene ");
    sp_int(cur_scene() + 1);
}
static void sp_main(void)
{
    int trk = sel_trk();
    if (steps_page(ui.page) && is_seqt(trk)) {
        const tpat_t *tp = tpat(trk);
        int n = 0;
        sp_cat("steps on: ");
        for (int s = 0; s < tp->len; s++)
            if (step_on(&tp->st[s], trk) && n < 16) {
                if (n++)
                    sp_cat(", ");
                sp_int(s + 1);
            }
        if (!n)
            sp_cat("none");
    } else if (ui.page == P_ARRANGE) {
        int n = 0;
        sp_cat("muted: ");
        for (int t = 0; t < NSEQT; t++)
            if (seq.mute >> t & 1u) {
                if (n++)
                    sp_cat(", ");
                sp_cat(TRACK_NAME[t]);
            }
        if (!n)
            sp_cat("none");
    } else if (ui.page == P_ENGINE && !is_aux(trk)) {
        sp_cat("engine ");
        sp_cat(EG_NAME[proj.trk[trk].par[TP_ENGINE] % NENGINE]);
    } else if (ui.page == P_SETUP) {
        char t[24];
        bt_audio_text(t);
        sp_text("BT audio");
        sp_cat(" ");
        sp_text(t);
#if FM1B_BLE_MIDI
        bt_dev_text(t, "on", "off");
        sp_cat(", ");
        sp_text("BT MIDI");
        sp_cat(" ");
        sp_text(t);
#endif
    } else if (ui.page == P_STATUS) {
        sp_cat("audio load ");
        sp_int((int)plat_cpu_pct());
        sp_cat(" percent, voices ");
        sp_int(eng_voices);
        if (eng_voices_max < NVOICE) {           /* the rest of the page: the guard's limits, the peak since last said */
            sp_cat(" of ");
            sp_int(eng_voices_max);
        }
        sp_cat(", peak ");
        sp_int((int)status_peak);
        status_peak = 0;
        sp_cat(" percent, guard trips ");
        sp_int((int)eng_guard_count);
        sp_cat(", dropouts ");
        sp_int((int)plat_xruns());
    }
}
static int sp_list(void) { return lst.open && lst.n && !ui.card; }
static void sp_row(void)
{
    int i = lst.sel, n = 0, at = 0;
    const char *v = lst.row[i].val, *sec = 0;
    for (int r = 0; r < lst.n; r++)              /* N of M: the rows, not the sections' names */
        if (lst.row[r].kind != LK_HEAD) {
            n++;
            at += r <= i;
        } else if (r < i)
            sec = lst.row[r].name;
    if (sec && sec != list_sec) {                /* a section entered: its name first */
        sp_text(sec);
        sp_end(". ");
    }
    list_sec = sec;
    if (lst.row[i].kind == LK_KNOB) {
        knob_t kb;
        memset(&kb, 0, sizeof kb);
        kb.name = lst.row[i].name;
        s_cat(kb.val, v);
        sp_knob(&kb);
    } else {
        sp_text(lst.row[i].name);
        if (*v) {
            sp_cat(" ");
            sp_text(v);
        }
        if (lst.row[i].kind == LK_ACTION)
            sp_cat(", action");
    }
    sp_cat(", ");
    sp_int(at);
    sp_cat(" of ");
    sp_int(n);
}
static void sp_front(int all)
{
    sp_n = 0;
    sp_buf[0] = 0;
    if (ui.ask) {
        sp_text(ui.ask_q);
        sp_end(". ");
        sp_parts("SEL yes|HOME no");
    } else if (ui.card) {
        int c = card_find(ui.card - 1);
        sp_cat(BTN_LABEL[(ui.card - 1) % NB]);
        sp_cat(" button");
        if (c >= 0) {
            sp_end(". ");
            sp_cat(CARD[c].title);
            sp_end(". ");
            sp_cat(CARD[c].l1);
            if (CARD[c].l2) {
                sp_end(". ");
                sp_cat(CARD[c].l2);
            }
        }
    } else if (sp_list()) {
        sp_text(lst.bt ? (lst.bt == 1 ? "Audio devices" : "MIDI devices") : page_name_of(ui.page, sel_trk()));
        sp_cat(" list. ");
        if (lst.bt && lst.row[0].kind == LK_NOTE) {   /* (what to do first) */
            sp_text(lst.row[0].name);
            sp_end(". ");
            if (lst.sel == 0)
                return;
        }
        sp_row();
        return;
    } else {
        sp_page();
        if (all) {
            sp_end(". ");
            sp_state();
            sp_end(". ");
            sp_main();
        }
    }
    sp_end(".");
    while (sp_n && sp_buf[sp_n - 1] == ' ')
        sp_n--;
    sp_buf[sp_n] = 0;
}
static void sp_controls(void)
{
    char t[80];
    sp_n = 0;
    sp_buf[0] = 0;
    if (ui.ask || ui.card)
        return;
    page_footer(t);
    sp_parts(t);
    if (!sp_list()) {
        enc_line(t);
        sp_parts(t);
    }
    while (sp_n && sp_buf[sp_n - 1] == ' ')
        sp_n--;
    sp_buf[sp_n] = 0;
}
static uint32_t sp_page_sig(void)
{
    uint32_t h = hash_u(2166136261u, ui.page);
    h = hash_u(h, (uint32_t)sp_list() | (uint32_t)ui.card << 3 | (uint32_t)ui.ask << 8 | (uint32_t)ui.lockpg << 12 |
                      (uint32_t)(ui.held != 0) << 16 | (uint32_t)(ui.trickpg != 0) << 17 | (uint32_t)lst.bt << 18);
    return ui.ask ? hash_s(h, ui.ask_q) : h;
}
static uint32_t sp_trk_sig(void) { return ui.page >= P_STEPS && ui.page <= P_MIX ? hash_u(2166136261u, (uint32_t)sel_trk()) : 0u; }
static uint32_t sp_knob_sig(const knob_t *k) { return k->name ? hash_s(hash_s(2166136261u, k->name), k->val) : 0u; }
static uint32_t sp_row_sig(void)
{
    if (!sp_list())
        return 0;
    return hash_s(hash_s(hash_u(2166136261u, lst.sel), lst.row[lst.sel].name), lst.row[lst.sel].val);
}
static uint32_t sp_note_sig(void)                /* a Bluetooth list's first line (it changes as the scan goes) */
{
    return lst.open && lst.bt && lst.n && lst.row[0].kind == LK_NOTE ? hash_s(2166136261u, lst.row[0].name) : 0u;
}
static void sp_snap(void)
{
    knob_t k[4];
    sp_knobs(k);
    for (int i = 0; i < 4; i++)
        sp.kh[i] = sp_knob_sig(&k[i]);
    if (lst.open)
        list_build();
    sp.lh = sp_row_sig();
    sp.nh = sp_note_sig();
    sp.page = sp_page_sig();
    sp.trk = sp_trk_sig();
    sp.tempo = (int16_t)(proj.tempo_x10 / 10u);
    sp.scene = (uint8_t)cur_scene();
}
static int sp_knobs_changed(int input)
{
    knob_t k[4];
    uint32_t now = plat_ms();
    int any = 0;
    sp_knobs(k);
    sp_n = 0;
    sp_buf[0] = 0;
    for (int i = 0; i < 4; i++) {
        uint32_t h = sp_knob_sig(&k[i]);
        if (h == sp.kh[i])
            continue;
        sp.kh[i] = h;
        if (!k[i].name || !(input || (ui.touched == i && (int32_t)(ui.touch_until - now) > 0)))
            continue;
        if (any++)
            sp_cat(", ");
        sp_knob(&k[i]);
    }
    return any;
}
static void speak(void)
{
    uint32_t now = plat_ms(), pg, tr;
    int where = ann_where(), said = sp_said, input = now - sp_in_t < SP_IN_MS;
    sp_said = 0;
    if (!ann_on()) {
        sp.started = 0;
        sp.step = 0;
        return;
    }
    if (!sp.started || where) {
        sp.started = 1;
        sp.playing = (int8_t)playing();
        sp_snap();
        sp_front(1);
        ann_say(sp_buf, 0, ANN_NOW);
        sp.step = 1;
        return;
    }
    if (sp.step) {
        sp_controls();
        sp.step = 0;
        if (sp_n)
            ann_say(sp_buf, 0, 0);
    }
    if (playing() != sp.playing) {
        sp.playing = (int8_t)playing();
        ann_say(playing() ? (seq.count_in ? "Play, count-in" : "Play") : "Stop", 0, said ? 0 : ANN_NOW);
    }
    if (cur_scene() != sp.scene) {
        sp.scene = (uint8_t)cur_scene();
        sp_n = 0;
        sp_cat("Scene ");
        sp_int(sp.scene + 1);
        ann_say(sp_buf, 0, 0);
    }
    pg = sp_page_sig();
    tr = sp_trk_sig();
    if (said) {
        if (pg != sp.page && !ui.ask) {
            sp_front(0);
            ann_later(sp_buf, 0, 200u, now);
        } else if (pg == sp.page && tr == sp.trk && !ui.ask && !ui.card && !sp_list() && input && sp_knobs_changed(0))
            ann_later(sp_buf, 0, 120u, now);
        sp_snap();
        return;
    }
    if (pg != sp.page || tr != sp.trk) {
        int at_once = (ui.ask || ui.card) && pg != sp.page;
        sp_snap();
        sp_front(0);
        if (at_once)
            ann_say(sp_buf, 0, ANN_NOW);
        else
            ann_later(sp_buf, ANN_NOW, 200u, now);
        sp.step = 0;
        return;
    }
    if (ui.ask || ui.card)
        return;
    if (home_held()) {                           /* the tempo, else a knob HOME shifts (knit's osc 2 fine) */
        int tempo = (int)(proj.tempo_x10 / 10u), knobs = sp_knobs_changed(input);
        if (tempo != sp.tempo) {
            sp.tempo = (int16_t)tempo;
            sp_n = 0;
            sp_cat("Tempo ");
            sp_int(tempo);
            ann_later(sp_buf, ANN_NOW, 120u, now);
        } else if (knobs)
            ann_later(sp_buf, ANN_NOW, 120u, now);
        return;
    }
    sp.tempo = (int16_t)(proj.tempo_x10 / 10u);
    if (sp_list()) {
        uint32_t h;
        list_build();
        uint32_t nh = sp_note_sig();
        h = sp_row_sig();
        if (h != sp.lh || nh != sp.nh) {         /* the row picked, and a Bluetooth list's first line as it changes */
            sp_n = 0;
            sp_buf[0] = 0;
            if (nh != sp.nh && nh) {
                sp_text(lst.row[0].name);
                sp_end(". ");
            }
            if (h != sp.lh && lst.row[lst.sel].kind != LK_NOTE)
                sp_row();
            sp.lh = h;
            sp.nh = nh;
            ann_later(sp_buf, ANN_NOW, 120u, now);
        }
        return;
    }
    if (sp_knobs_changed(input))
        ann_later(sp_buf, ANN_NOW, 120u, now);
}

#ifdef PLAT_HOST
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {
        {"SAVED", 0}, {"NOT SAVED", "flash error"}, {"UNDO", "T1 P1"}, {"REDO", "T1 P1"}, {"NOTHING TO UNDO", 0},
        {"NOTHING TO REDO", 0}, {"COUNT-IN", "then recording"}, {"RECORDING", "latched"}, {"RECORDING", "on the first note"}, {"SOLO", "T1"}, {"PLAY FROM BAR", "2"},
        {"SOLO OFF", 0}, {"RECORDING", "play to start"},
        {"RECORD OFF", 0}, {"STEP RECORD", "keys write steps"},
        {"LENGTH", "to step 4"}, {"NUDGE", "+2"},
        {"NO LANE LEFT", "clear locks first"}, {"LOCKS CLEARED", 0}, {"NEW", "S3"}, {"MUTED", "T1"}, {"UNMUTED", "T1"},
        {"INSERTED", "S2"}, {"T3", 0}, {"SOUND", "snare"}, {"KEY", "snare"}, {"SCALE", "1/2"}, {"BAR", "2"}, {"CURSOR", "5"},
        {"OCTAVE", "+1"}, {"PRESET", "U3 knit"}, {"EFFECT", "delay"}, {"CLEARED", "notes"}, {"COPIED", "pattern"},
        {"PASTED", "pattern"}, {"ROTATED", "forward"}, {"DUPLICATED", "bar"}, {"NO ROOM", "four bars at most"},
        {"SCRAMBLED", 0}, {"PRESET SAVED", "U2"}, {"RESET", "knit"}, {"SONG FULL", "64 slots"}, {"NO SLOT HERE", 0},
        {"NO SONG", "white keys add scenes"}, {"LOADED", "slot 2"}, {"EMPTY SLOT", "defaults loaded"}, {"OLD FORMAT", "defaults loaded"},
        {"NEW PROJECT", "unsaved"}, {"RANDOMIZED", "T2 to T8"}, {"SCENE IN USE", "pick another first"}, {"ALL NOTES OFF", 0},
        {"STOP FIRST", "to change slots"}, {"THREE SLOTS", "white keys 1 to 3"}, {"ENGINE", "jacquard"}, {"LIST", "nothing here"},
        {"DELETED", "slot"}, {"REMOVED", 0}, {"NO EFFECT YET", "play a key on EDIT"}, {"NO SEGMENT YET", "play a key on EDIT"},
        {"snare", "on the step"}, {"snare", "off the step"}, {"T2", "follows"}, {"T2", "on its own"},
        {"BT AUDIO", "refused"}, {"BT AUDIO", "lost"}, {"BT AUDIO", "no answer"}, {"CONNECTING", "Speaker"},
        {"CONNECTED", 0}, {"NO ANSWER", 0}, {"DEVICE LOST", 0}, {"DISCONNECTED", 0}, {"FORGOTTEN", "Speaker"},
        {"NO DEVICE", "computer connected"}, {"NO DEVICE", "look again"}, {"LOOKING", "for headphones, speakers"},
        {"PIN", "0 4 2 6 1 3"}, {"BT MIDI", "on"}, {"BT MIDI", "off"}, {"BT MIDI OFF", "turn it on first"}, {"looking for devices...", 0}, {"still looking. SEL connects", 0},
        {"pick a device. SEL connects", 0}, {"none found. In pairing mode?", 0}, {"connected. SEL lets it go", 0},
        {"connecting...", 0}, {"looking for MIDI devices...", 0}, {"none found yet. Is it on?", 0}};
    static const char *const ASK[] = {"CLEAR SCENE 3?", "REPLACE USER PRESET 2?", "REPLACE PROJECT 2?", "REPLACE KIT K2?",
                                      "LOSE UNSAVED CHANGES?", "NEW PROJECT?", "CLEAR THE SONG?",
                                      "NEW SOUNDS ON T2 TO T8?", "FORGET Speaker?", "RESET GENERATORS?"};
    uint8_t keep_page = ui.page, keep_trk = proj.trk_sel, keep_lst = lst.open, keep_card = ui.card;
    knob_t k[4];
    char t[64];
    for (int trk = 0; trk < NALLTRK; trk += (trk == 1 ? NTRK - 1 : 1)) {
        proj.trk_sel = (uint8_t)trk;
        for (int p = 0; p < NPAGES; p++) {
            ui.page = (uint8_t)p;
            sp_front(0);
            sp_print("SCREEN", sp_buf);
            page_knobs(k);
            for (int i = 0; i < 4; i++) {
                if (!k[i].name)
                    continue;
                for (int d = -1; d <= 1; d += 2) {
                    accel_off = 1;
                    knob(i, d);
                    page_knobs(k);
                    sp_n = 0;
                    sp_knob(&k[i]);
                    sp_print("KNOB", sp_buf);
                    knob(i, -d);
                    accel_off = 0;
                }
            }
            lst.open = 1;
            list_build();
            list_sec = 0;
            for (int r = 0; r < lst.n; r++) {
                if (lst.row[r].kind == LK_HEAD)
                    continue;
                lst.sel = (uint8_t)r;
                sp_n = 0;
                sp_row();
                sp_print("ROW", sp_buf);
            }
            lst.open = 0;
            for (int b = 0; b < NB; b++)
                if (card_find(b) >= 0) {
                    ui.card = (uint8_t)(b + 1);
                    sp_front(0);
                    sp_print("CARD", sp_buf);
                }
            ui.card = 0;
        }
    }
    proj.trk_sel = keep_trk;
    ui.page = keep_page;
    for (uint32_t i = 0; i < sizeof MSG / sizeof MSG[0]; i++) {
        char *e = s_cat(t, MSG[i][0]);
        if (MSG[i][1])
            s_cat(s_cat(e, " "), MSG[i][1]);
        sp_n = 0;
        sp_text(t);
        sp_print("MSG", sp_buf);
    }
    for (uint32_t i = 0; i < sizeof ASK / sizeof ASK[0]; i++) {
        sp_n = 0;
        sp_text(ASK[i]);
        sp_end(". ");
        sp_parts("SEL yes|HOME no");
        sp_print("ASK", sp_buf);
    }
    for (int c = 1; c < NSC; c++) {                  /* the components and every value */
        sp_n = 0;
        sp_text(COMP_NAME[c]);
        sp_cat(" on the step");
        sp_print("MSG", sp_buf);
        for (int v = 0; v < 10; v++) {
            char vt[16];
            sp_n = 0;
            const char *val = comp_val_text(c, sc_is_skip(c) ? (int)SK_VAL((uint32_t)v, 0) : v, vt);
            sp_text(COMP_NAME[c]);
            sp_cat(" ");
            sp_text(s_eq(val, COMP_NAME[c]) ? "any" : val);
            sp_print("MSG", sp_buf);
        }
    }
    for (int c = SC_SKIP_LOCK; c <= SC_SKIP; c++)
        for (int m = 1; m < 3; m++) {
            char vt[16];
            sp_n = 0;
            sp_text(COMP_NAME[c]);
            sp_cat(" ");
            sp_text(comp_val_text(c, (int)SK_VAL(3u, (uint32_t)m), vt));
            sp_print("MSG", sp_buf);
        }
    for (int i = 0; i < NPUNCH; i++) {
        sp_n = 0;
        sp_text(PUNCH_NAME[i]);
        sp_print("MSG", sp_buf);
    }
    sp_front(1);
    sp_print("WHERE", sp_buf);
    lst.open = keep_lst;
    ui.card = keep_card;
    ui.dirty = 0;
}
#endif

void ui_init(void)
{
    memset(&ui, 0, sizeof ui);
    memset(&lst, 0, sizeof lst);
    ui.touched = -1;
    ui.solo_tap_trk = 0xFF;
    bt.want = (uint8_t)((proj.rsv[2] & BT_AUDIO_ON) != 0);   /* (Bluetooth audio as it was: on, the last device) */
    bt.midi = (uint8_t)((proj.rsv[2] & BT_MIDI_OFF) == 0);   /* (Bluetooth MIDI as it was: on unless switched off) */
    bt.boot = 1;
    bt.pin = -1;
#if !FM1B_BT_AUDIO
    sb.on = 0;                                   /* (the stand-in's radio starts off, as the FM-1's at power-on) */
    sb.st = PLAT_BTA_OFF;
#endif
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    cards_audit();
#endif
    if (!(proj_new & PN_BOOT))
        proj_new_look();                         /* (power-on's project: loaded, or a first start's) */
    ui.page = P_STEPS;
    ui.rem[0] = 60;
    ui.nrem = 1;
    ui.act_t = plat_ms();
    ui.scene_seen = 0xFF;
    ui.scene_from = 0xFF;
    ui.last_inst = (uint8_t)(is_aux(sel_trk()) ? 0 : sel_trk());
    apply_brain();
    engine_tempo(proj.tempo_x10);
    engine_groove(proj.groove);
#if MOD_SONG
    if (!seq.playing)                            /* (an update's screen again while a song plays: its follows as they are) */
        style_sounds_load();                     /* (power-on's load, app_init, never reaches after_load: its machine scenes'
                                                  * picks here, once the project is applied and before the first frame's
                                                  * snd_poll, which stages them, stopped, before any PLAY; also after a
                                                  * restore or a resource install, which reload the project: keyed, the
                                                  * same picks; Task 16p fix 2) */
#endif
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    if (getenv("LOOM_THEME"))                        /* the host's screenshots in another theme */
        proj.rsv[1] = (uint8_t)(THEME_SET | (uint32_t)atoi(getenv("LOOM_THEME")) % NTHEMES);
    theme = THEME_OF_PROJ();
#endif
    lcd_fill(0, 0, 240, 240, K_BG);
}

/* autosave: a change is saved AUTOSAVE_MS after the last touch, when stopped and silent (a flash write cuts the
 * audio: no voice sounding, the output under -60 dB for about half a second, tails and echoes gone), not recording,
 * nothing asked or typed, and the project has a slot; quietly ("unsaved" goes) */
#define AUTOSAVE_MS 3000u
#define AUTOSAVE_QUIET 90u                       /* blocks of quiet (256 samples: about 0.5 s) */
static void autosave(void)
{
    if (!ui.dirty || (proj.rsv[2] & AUTOSAVE_OFF) || proj_slot >= NPROJ || playing() || seq.rec || seq.rec_wait || ui.ask || lst.open ||
        ui.btn || ui.keys || plat_ms() - ui.act_t < AUTOSAVE_MS || eng_voices || eng_quiet < AUTOSAVE_QUIET)
        return;
#if FUG_BAKE
    if (fbake_save(proj_slot) == 0)              /* (fg T16 fix2 n-1: a failed one keeps an undone bake's redo) */
#else
    if (project_save(proj_slot) == 0)
#endif
        ui.dirty = 0;
    else
        ui.act_t = plat_ms();                    /* (a failed or held write: try again later) */
}
/* refused generator notes: the sequencer counts them per track (seq_gen_notes_dropped); the first after a quiet spell is announced, the
 * header tag of the selected track is gen_tag's (gen_drop.c) */
static void drop_poll(void)
{
    uint16_t c[GDU_N];
    int t;
    char m[4];
    for (t = 0; t < GDU_N; t++)
        c[t] = seq_gen_notes_dropped(&seq, t);
    t = gdu_poll(&gdrop, c, plat_ms());
    if (t >= 0) {
        num_s((uint32_t)t + 1u, s_cat(m, "t"));
        say("NOTES DROPPED", m);
    }
}

static void song_top_poll(void)                  /* SEL's PLAY SONG while playing: from slot 1 once stopped (play_press) */
{
    if (!song_top)
        return;
    if (playing()) {
        if (plat_ms() - song_top_t >= SONG_TOP_MS)
            song_top = 0;                        /* (the stop never taken: left stopping) */
        return;
    }
    ui.page = P_SONG;                            /* (as A_PLAY_SONG from a stop: the Song page's PLAY, slot 1) */
    ui.name_slot = 0;
    play_press();                                /* (clears song_top) */
}

void ui_frame(void)
{
    input();
    song_top_poll();                             /* (SEL's PLAY SONG while playing: the start, once stopped) */
    bake_wait_poll(0);                           /* (a BAKE TO NEW PATTERN's player or undo, when its cue lands) */
#if MOD_SONG
    bake_scene_poll();                           /* (BAKE SCENE TRACK landed or lost) */
    ub_poll();                                   /* (an un-bake waiting for its bar, the transport stopped: now) */
    paste_poll();                                /* (a paste's bakes, when its patterns land) */
    if (ui.page == P_MACH && sel_trk() >= MACH_NTRK)
        track_select(0);                         /* (page 2's tracks are 1-4: ALGO's) */
#if SONG_LIVE
    grv_poll();                                  /* (the Groove's family posted: the scene's sounds follow, staged below) */
#endif
#if FUG_MODE
    fug_restage();                               /* (before the poll: a voice again staged at its own volume) */
#endif
    snd_poll();                                  /* (a machine scene's sound: landed, staged) */
#endif
    if ((PAGE_BTN[page_group(ui.page)].btn == B_ARP || page_group(ui.page) <= G_SEQ) && grp_index(ui.page) < 0) {
        int g = page_group(ui.page);             /* (the ARP group's pages depend on the player, HOME's and SEQ's on the
                                                  * mode: a load is in compose) */
        ui.page = (uint8_t)grp_page(g, 0);
        if (g <= G_SEQ)
            ui.grp = (uint8_t)g;                 /* (SEQ's Steps in a machine mode: SEQ's Arrange) */
    }
    if (page_group(ui.page) == G_HOME)
        ui.home_last = (uint8_t)(ui.page + 1);   /* (HOME from another button comes back here) */
    bt_poll();
    if (ui.chordmode && (ui.page != P_STEPS || !is_seqt(sel_trk()) || is_drum(sel_trk()) ||
                         (pl_type(sel_trk()) == PL_RAND) != ui.chord_pool)) {
        ui.chordmode = 0;                        /* (chord mode lives on a melodic track's Steps page only: any way off
                                                  * it, SELECT to Bar, an engine turned kit, ends it) */
        ui.chord_pool = 0;
    }
    if (playing() != ui.playing) {
        ui.playing = (uint8_t)playing();
        if (!ui.playing)
            rec_off();
    }
    if (cur_scene() != ui.scene_seen) {
        if (ui.scene_seen != 0xFF)               /* not boot's first catch-up: no Program Change for that */
            cc_out_scene(cur_scene());            /* (MIDI: its Program Change, midicc.c) */
        ui.scene_seen = (uint8_t)cur_scene();
        ui.scene_pg = (uint8_t)(cur_scene() / 16);   /* (the keys follow the scene playing to its page) */
        proj.trk[AUX_BRAIN].par[TP_E2] = pats.scene[cur_scene()].brain_key % 12u;
        proj.trk[AUX_BRAIN].par[TP_E3] = pats.scene[cur_scene()].brain_scale % NBS;
        if (ui.bar * 16 >= tpat(sel_trk())->len)
            ui.bar = 0;
    }
    eng_midi_trk = (uint8_t)inst_trk();          /* channels 12-16's track, for midi_track() in the interrupt */
    cc_in_drain();                               /* MIDI in: the CC map, the scenes (midicc.c) */
    drop_poll();                                 /* refused generator notes: the message (the header tag is gen_tag's) */
    if (seq.crop_dirty) {                        /* a queued loop reached its bar line */
        seq.crop_dirty = 0;
        mark_dirty();
    }
    seq.rec_target = (uint8_t)(sel_trk() == AUX_BRAIN ? AUX_BRAIN : inst_trk());   /* where live recording writes */
    seq.rec_replace = (uint8_t)(proj.rsv[2] & 1u);
    ink_follow();
#if MOD_SONG
    if (!lst.open && !ui.ask)
        ui.idea = 0;                             /* (the "new idea" list closed, by HOME or another button) */
#endif
    autosave();
    draw_header();
    draw_page();
    draw_rec_strip();
    if (!(lst.open && !ui.card) && !(ui.card && band != &BANDS[0])) {   /* (large type: a card over them too) */
        draw_tag();
        draw_knobs();
    }
    draw_footer();
    leds();
    speak();
    ann_tick(plat_ms());
    ui.frame++;
}

#if MOD_SONG && defined(PLAT_HOST)
static uint8_t host_poll_input;                  /* (host.c pollinput: a press followed by the frame's polls before any block) */
void ui_input_only(void)
{
    input();
    if (host_poll_input) {
        song_top_poll();
        snd_poll();
    }
}
#else
void ui_input_only(void) { input(); }
#endif
void ui_redraw(void)                             /* every band drawn again at the next frame (their signatures forgotten) */
{
    for (uint32_t i = 0; i < sizeof ui.sig / sizeof ui.sig[0]; i++)
        ui.sig[i] = 0;
}
