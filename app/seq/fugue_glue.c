/* SPDX-License-Identifier: GPL-3.0-only */
/* The fugue machine's bar-rate glue (fugue plan Task 5b; F0's drift: driven from gens_boundary, not a voice's tick): the
 * voice-set latch, the parameters, and the bar table built a slice a sixteenth into seq_t.fug (seq.h fug_t), which the
 * FUGUE row (seq.c fug_call) plays. The interrupt only. In the unity build at -Oz (app.c), and only while the fugue
 * machine is live (MOD_FUGUE && FUGUE_LIVE && SONG_LIVE): held back, it is not compiled.
 *
 * The schedule (fugue T6b: the controller's CPU ruling, R1 + R2 + R4a; fugue_test cost_c prices each slice, eng_bench's
 * whole blocks are the gate). A two-bar pipeline (R4a): three slots, and while bar b sounds bar b + 1 is built and bar
 * b + 2 is being built, so a bar's build has up to the 32 sixteenths of bars b and b + 1 (it begins when the bar before
 * it is built and its slot is free: at bar b's line at the earliest). One slice a sixteenth, the line's included: the
 * score's steps the bar needs (0 and 1 together: the subject, its harmonisation and order, the answer; then the
 * countersubject's parts, fugue.h fg_score_step), then the bar's steps (the theme, then the countersubject and each free
 * voice in FG_NPART parts; fg_bar_step), the idle steps skipped. The score's countersubject is made only when a bar needs it (an
 * exposition's bar past its first entry; Task 7: a cycle's entry, slots 1, 3 and 5): the exposition's bar 0 needs only
 * the subject's step (R1: fugue.h, bar 0 is the leader's subject written exactly), the cycle's episodes, cadence and
 * final chord no more either. Task 7, the form (fugue.h fg_seek): a bar's place is the score's cached walk of the sections
 * (a da capo makes it depend on every toss before it), advanced a section at a time; after a jump (the fugue's bar 0 far
 * back, an ENTRY turned, a new score far into a compose fugue) it walks again from bar 0, at most FG_WALK (256; T7 fix
 * 1: was 32) sections a slice, continued on the next sixteenths. A bar whose walk is not done at its line is late and
 * not finished there: its voices hold the chord they sound (fug_t.hold) until the next line. T7 fix 1 (the plan's rule,
 * "a bar not ready at its line counts fug_late and plays the held chord"): so is one whose walk is done but took the
 * window, while the lane is behind (fug_ln_t.wk: a walk slice ran and lane 0 has not had both bars ahead built since):
 * such a line runs one slice and holds; the bars after have 16 slices (15 sixteenths and the line), and a bar's steps
 * with work are fewer (T8 fix 1: FG_BAR_STEPS is 17 with Task 8's ornaments, but a bar never has all of them: the
 * countersubject's parts and each free voice's later parts run only while that walk goes on: at most 10 in fugue_test
 * t_fg_determinism's sweep, which holds it to 15), so the lane catches up. A fugue's bar 0 (R1) is still built at its
 * line.
 *
 * Every sixteenth the parameters in force for the bars ahead are read (fug_want: the scene playing) and the built slots
 * and the build in progress are checked against them:
 *   - bar b + 1 (the next line's) is kept unless its scene or its fugue bar is not what the line will play: an edit of
 *     the stamps' parameters (Strictness, ENTRY, BUSY, entropy, OCTAVE, a seed, THEME, key, scale) or of the voice set
 *     (fix 1: a track's player turned to or from the fugue; fug_call plays a track only from a slot that holds it) is
 *     not heard there;
 *   - bar b + 2 is built again on any change, so an edit made anywhere in bar b is heard from bar b + 2, the second
 *     line (the ruling: "an edit lands within 2 bar lines"; t_fg_edit_latency, every sixteenth of the edit);
 *   - a slot that differs only by its scene (compose: the same fugue in two scenes) is kept and retagged.
 * R2: the scene the next line brings (one cued to it, or in song mode the song's next slot's: fix 1) has its first bar
 * built before the line, in the second lane (fug_t.ln[1], its own score, slot FUG_NSLOT), which goes first while it has
 * work; the scene playing's slots and score are left whole, so a cue cancelled or changed costs nothing (fix 1). A cued
 * scene is read without moving the glue's state (fug_want). At the line the cued scene's bar, built or being built, is
 * moved into lane 0 (fug_land: its slot, its score). A machine scene's first bar is its fugue bar 0 (the line is its first
 * whole bar: fug_t.l0, which seq.c scene_read then sets to it); a SCENE_NOW (or a cue landing at track 1's span end)
 * restarts l0 at the next line, and the new scene's bar 0 is built from the change on, while the part bar, its slot the
 * old scene's, plays nothing. A bar whose build is not finished at its line (the transport's start, a cue too late) is
 * finished there (late: fug_t.late); R1 keeps that to the subject's step and bar 0 when the bar is an exposition's first
 * (a development scene's bar 0 is not: Task 12's). T6c, the controller's ruling (e): a compose scene cued to the line
 * with a new score (another key, scale, theme, voice set or leader's seed) goes on mid-fugue when the cue lane built its
 * bar by the line; when it did not (a cue late in the bar, or at the line itself), the fugue's bar 0 restarts at that
 * line (fug_t.bar0), so the line is R1's 2 slices. T6d (the controller's F1): the same for a compose SCENE_NOW made
 * mid-bar with a new score whose bar the lane did not finish by the next line (fug_t.lsc, ls0: the scene and score at
 * the last line); one it finished goes on. Not for song mode's change (read ahead). T6d (F2): a same-score compose cue
 * whose bar an edit broke keeps lane 0's slot (fug_land), the edit heard from the second line. T7 fix 1: the cue lane's
 * bar, built or being built in this bar, is kept as lane 0's bar P + 1 is (its scene and fugue bar, not its stamps), so
 * an edit late in the bar is heard from the second line and song mode's read ahead does not build again for it.
 *
 * The voice set is read from the STORED players (seq_fg_stored_in: a baked or muted voice stays in it, so the others keep
 * their counterpoint, and no voice's own call drives the build), never from gen_eff. Voice = track & 3; a higher track on
 * a voice a lower one holds is refused (it plays nothing; counted in gen_disp once a collision). The leader is the lowest
 * fugue track: its seed is seed[0] (the theme's draws), its record's THEME and (compose) STRICT lead. A machine scene's
 * voices on tracks 1-4 take the scene's byte (Strictness, ENTRY) and their speed (BUSY), entropy and seed; compose, and
 * a machine scene's fugue tracks 5-8 (T11b fix M1: what their pages edit), take the records'.
 * The fugue's bar 0: a machine scene's first whole bar (fug_t.l0), else the bar line where the voice set last became
 * non-empty (fug_t.bar0: a compose scene changed at a line keeps it). The carry into bar B is the carry out of bar B - 1's
 * slot (fix 1: each slot keeps its own, so the builds need not come in order), or bar B's own from an earlier build of
 * it, when that was made from the same stamps; none otherwise (an edit: the new parameters' bar starts fresh, as
 * fugue_test's oracle) */
#include "mods.h"
#if MOD_FUGUE && FUGUE_LIVE && SONG_LIVE
#include "seq.h"
#include "mach.h"
#include "fugue.h"
#include "song.h"
#include "style.h"

#ifndef FUG_TRACE
#define FUG_TRACE(s, L, i, q) ((void)0)   /* the host tests count the slices (tests/host/gen_fugue_test.c): L the lane, i
                                           * the score's step (0: 0 and 1), or 0x10 + the bar's */
#endif

/* the barrier between the cores (seq.c ub_fence's: fm1-base plat.h plat_cpu2_sync, weak so the host tests have the
 * compiler's barrier alone), around fug_pre (T12 fix) */
extern void plat_cpu2_sync(void) __attribute__((weak));
static void fug_fence(void)
{
    __asm__ volatile("" ::: "memory");
    if (plat_cpu2_sync)
        plat_cpu2_sync();
}
/* the voice set's tracks (bit t; 0 none) and the parameters in force in scene scn into p; coll: the tracks refused */
static __attribute__((noinline)) unsigned fug_read(seq_t *s, int scn, fg_par_t *p, unsigned *coll)
{
    const mach_sc_t *c = mach_scene(&s->P->mach, scn) ? &s->P->mach.sc[scn] : 0;
    const scene_t *z = &s->P->scene[scn];
    unsigned tm = 0, vm = 0, cl = 0;
    int lead = -1;
    gen_t g;
    for (int t = 0; t < NTRK; t++)
        if (seq_fg_stored_in(s, t, scn)) {
            if (vm >> (t & 3) & 1u)
                cl |= 1u << t;
            else
                vm |= 1u << (t & 3), tm |= 1u << t, lead = lead < 0 ? t : lead;
        }
    *coll = cl;
    for (unsigned i = 0; i < sizeof *p; i++)
        ((uint8_t *)p)[i] = 0;
    if (scn == s->scene)                             /* (the conductor's; a scene cued: its own, as scene_read reads it) */
        p->key = (uint8_t)(s->brain_key % 12), p->scale = s->brain_scale;
    else
        p->key = (uint8_t)(z->brain_key % 12), p->scale = z->brain_scale < NBS ? z->brain_scale : BS_MAJOR;
    p->vmask = (uint8_t)vm;
    for (int t = 0; t < NTRK; t++)
        if (tm >> t & 1u) {
            const mach_trk_t *m = c && t < MACH_NTRK ? &c->trk[t] : 0;
            int v = t & 3, e;
            gen_load(s->P, t, GK_FUGUE, 0, &g);
            p->nvoice++;
            p->seed[v] = m ? m->seed : g.fg.seed;
            p->busy[v] = (uint8_t)(m ? mach_busy(m) : g.fg.busy >= 1 && g.fg.busy <= 3 ? g.fg.busy : 2);
            e = m ? m->entropy : g.fg.ent;
            p->ent[v] = (uint8_t)(e > 100 ? 100 : e);
            p->oct[v] = (int8_t)gen_fg_oct(&g.fg);
            if (t == lead) {                         /* (T11b fix M1: the scene's byte for a leader on tracks 1-4
                                                      * only; one on tracks 5-8 plays its record's, as its page edits) */
                p->L = g.fg.theme;
                p->strict = (uint8_t)(m ? mach_strict(c) : gen_fg_strict(&g.fg));
                p->dev = (uint8_t)(m ? mach_entry_dev(c) : 0);
            }
        }
    if (lead >= 0)                                   /* (T8 fix 1: the S16 redraw reads the leader's entropy, lead) */
        p->seed[0] = p->seed[lead & 3], p->lead = (uint8_t)(lead & 3);
    return tm;
}

/* what a build of the bars of scene scn reads: its parameters, tracks, stamps and the song bar of its fugue bar 0 */
typedef struct {
    fg_par_t p;
    unsigned tm;
    uint32_t base;
    uint16_t s0, s1;
    uint8_t scn;
    uint8_t rs;                                      /* (Task 12: the scene playing's bar 0 again, read as a cue) */
} fug_want_t;
/* scn's parameters in force (first: the first bar that would be built). Only the scene playing's read moves the glue's
 * state (the refusals counted, compose's bar 0 and nofg); a scene cued is read only (fix 1: its base is the next line's
 * when compose has no fugue yet or a machine scene plays, else compose's bar 0), so a cue cancelled leaves nothing */
static __attribute__((noinline)) void fug_want(seq_t *s, int scn, uint32_t first, fug_want_t *w, int rs)
{
    fug_t *f = &s->fug;
    unsigned cl;
    int mach = mach_scene(&s->P->mach, scn), own = scn == s->scene && !rs;   /* (rs, Task 12: the scene playing's
                                                      * restart, read as a cue: from first) */
    w->tm = fug_read(s, scn, &w->p, &cl), w->scn = (uint8_t)scn, w->rs = (uint8_t)rs;
    w->s0 = fg_stamp(&w->p, 0), w->s1 = fg_stamp(&w->p, 1);
    w->base = mach ? (own ? f->l0 : first) : f->nofg ? first : f->bar0;   /* (a machine scene: from its first whole
                                                      * bar; compose begins anew after one) */
    if (!own)
        return;
#if FUG_BAKE
    if (s->bk_fg && (s->bk_st == BK_ARMED || s->bk_st == BK_REC) &&
        ((f->l0 != s->bk_fl0 && s->fug_restart_req != scn + 1) || w->s0 != s->bk_fs0 || w->p.strict != s->bk_fst ||
         w->p.dev != s->bk_fdv))
        s->bk_st = BK_LOST, s->bk_why = 1;           /* (T13 fix I-1: the fugue its window was found in changed: a
                                                      * restart (l0; a restart waiting for its line: compared once the
                                                      * line has set it), or the form's parameters; read here, every
                                                      * sixteenth after its line's restart and before the bars ahead are
                                                      * built, not in seq.c bake_six, which runs before this sixteenth's
                                                      * read and would see an edit made just before the arm as one after) */
#endif
    for (int t = 0; t < NTRK; t++)                   /* (a refusal counted once, when the collision begins) */
        if ((cl & ~(unsigned)f->coll) >> t & 1u && s->gen_disp[t] < 0xFFFFu)
            s->gen_disp[t]++;
    f->coll = (uint8_t)cl;
    if (mach || !w->tm)
        f->nofg = 1;
    else if (f->nofg)                                /* (the voice set new here: its bar 0 is the first bar built) */
        f->bar0 = first, f->nofg = 0;
}
static uint16_t fug_fb(const fug_want_t *w, uint32_t B) { return (uint16_t)(B > w->base ? B - w->base : 0u); }
/* slot i holds bar B as w builds it: its bar and fugue bar, and (st, or its scene another) its stamps and tracks; tag:
 * retagged to w's scene */
static int fug_slot_ok(fug_t *f, unsigned i, uint32_t B, const fug_want_t *w, int st, int tag)
{
    if (f->tb[i] != B + 1u || f->tfb[i] != fug_fb(w, B) ||
        ((st || f->tsc[i] != w->scn) && (f->tvm[i] != w->tm || f->ts0[i] != w->s0 || f->ts1[i] != w->s1)))
        return 0;
    if (tag)
        f->tsc[i] = w->scn;
    return 1;
}
/* lane L's build in progress is bar B's as w builds it (st as fug_slot_ok's): 1, retagged */
static int fug_build_ok(fug_ln_t *L, uint32_t B, const fug_want_t *w, int st)
{
    if (L->bb != B + 1u || L->fb != fug_fb(w, B) || L->rs != w->rs ||
        ((st || L->bsc != w->scn) && (L->vm != w->tm || L->bs0 != w->s0 || L->bs1 != w->s1)))
        return 0;
    L->bsc = w->scn;
    return 1;
}
/* T12 fix (I-1, the review's sbev 32): a scene cued after the bar's last sixteenth had no sixteenth for the cue lane, so
 * its whole bar 0 was built at the line, its score too (a development scene with another theme: 1.36 x the song's worst
 * block). The main loop makes the score's steps 0 and 1 for a scene before it cues or sets it (engine_scene:
 * fug_cue_prep, into seq_t.fug_pre, never fug_t), and a lane's build of that score takes them here, the fields those
 * steps write and no other (as fg_score_step 0 and 1 run in place: the carry cleared, the form's walk again from bar 0),
 * when the parameters they read are the build's (THEME, key, scale, the voice set, the leader's seed: compared, not
 * the stamp's hash). Not taken: made here as before (an edit of them after the cue). The notes are the same either way;
 * the line's block loses the subject. The handshake is seq.c ub_busy's (the main loop: the flag cleared, fence, waits
 * while busy, writes, fence, sets it; here: busy set, fence, the flag read). 1 taken */
static int fug_take(seq_t *s, fg_score_t *d, const fg_par_t *p)
{
    const fg_score_t *q = &s->fug_pre;
    const fg_par_t *m = &s->fug_prp;
    int ok;
    s->fug_pre_busy = 1;
    fug_fence();
    ok = s->fug_pre_ok && m->L == p->L && m->key == p->key && m->scale == p->scale && m->vmask == p->vmask &&
         m->seed[0] == p->seed[0];
    if (ok) {
        d->L = q->L, d->ns = q->ns, d->na = q->na, d->nc = 0, d->order = q->order, d->nv = q->nv, d->stamp = q->stamp;
        d->fok = 0;
        for (int i = 0; i < 4; i++)
            d->harm[i] = q->harm[i], d->last[i] = 0, d->ob[i] = 0;
        for (int i = 0; i < q->nv && i < 4; i++)
            d->ord[i] = q->ord[i];
        for (int i = 0; i < FG_NEV; i++)
            d->subj[i] = q->subj[i], d->ans[i] = q->ans[i];
    }
    fug_fence();
    s->fug_pre_busy = 0;
    return ok;
}
void fug_cue_prep(seq_t *s, int scn)
{
    fg_par_t p;
    unsigned cl;
    s->fug_pre_ok = 0;
    fug_fence();
    while (s->fug_pre_busy)
        ;
    if (scn < 0 || scn >= NSCENE || !fug_read(s, scn, &p, &cl))
        return;
    fg_score_step(&s->fug_pre, &p, 0);
    fg_score_step(&s->fug_pre, &p, 1);
    s->fug_prp = p;
    fug_fence();
    s->fug_pre_ok = 1;
}
/* lane L begins bar B's build into slot sl (the one in progress, if any, left). Its carry in: bar B - 1's slot's carry out
 * (fix 1), when that slot holds bar B - 1 made from the same stamps, or this bar's own from an earlier build of it with
 * them; none otherwise. An earlier build in slot sl is no longer valid from here */
static void fug_begin(seq_t *s, fug_ln_t *L, unsigned sl, uint32_t B, const fug_want_t *w)
{
    fug_t *f = &s->fug;
    unsigned pv = (B + FUG_NSLOT - 1u) % FUG_NSLOT;
    const uint8_t *cl = 0;
    const int8_t *co = 0;
    uint16_t fb = fug_fb(w, B);
    if (L != f->ln && L->sc.stamp != w->s0 && f->ln[0].sc.stamp == w->s0)   /* (Task 12, the cue-ahead slicing: the cued
                                                      * scene's score is the one playing's, as a black key's keep-theme
                                                      * scene's or a song slot's repeat: taken, not made again) */
        L->sc = f->ln[0].sc, L->sk = f->ln[0].sk;
    if (B && f->tb[pv] == B && f->tfb[pv] + 1u == fb && f->ts0[pv] == w->s0 && f->ts1[pv] == w->s1)
        cl = f->tcl[pv], co = f->tco[pv];
    else if (f->tb[sl] == B + 1u && f->ts0[sl] == w->s0 && f->ts1[sl] == w->s1)
        cl = f->tab[sl].last, co = f->tab[sl].ob;
    for (int v = 0; v < 4; v++)                      /* (the score's steps that may run first leave it: a new score
                                                      * clears it, as it is then none) */
        L->sc.last[v] = (uint8_t)(cl ? cl[v] : 0), L->sc.ob[v] = (int8_t)(co ? co[v] : 0);
    f->tb[sl] = 0;
    L->par = w->p, L->vm = (uint8_t)w->tm, L->bsc = w->scn, L->bs0 = w->s0, L->bs1 = w->s1, L->fb = fb, L->rs = w->rs;
    if (L->sc.stamp != w->s0)                        /* (another score: made again from its first step, or its steps
                                                      * 0 and 1 the main loop's: T12 fix) */
        L->sk = (uint8_t)(fug_take(s, &L->sc, &w->p) ? FG_SC_SUBJ : 0);
    L->stale = !L->sk, L->bb = B + 1u, L->k = 0;
    if (L != f->ln)                                  /* (T7d: the cue lane is behind only since its build began) */
        L->wk = 0;
}

/* lane L's build's next slice, into slot sl (q: the sixteenth it runs at, 0 the line): 0 when the slice was the form's
 * walk and the walk goes on (Task 7), else 1 */
static __attribute__((noinline)) int fug_slice(seq_t *s, fug_ln_t *L, unsigned sl, int q)
{
    fug_t *f = &s->fug;
    uint32_t B = L->bb - 1u;
    fg_pos_t ps;
    (void)q;
    if (L->sk < FG_SC_SUBJ) {                        /* the score's subject first (the form's walk reads its voices) */
        FUG_TRACE(s, L, L->sk, q);
        if (!L->sk)
            fg_score_step(&L->sc, &L->par, 0);
        L->sk = (uint8_t)fg_score_step(&L->sc, &L->par, L->sk ? L->sk : 1);
        return 1;
    }
    if (!fg_seek(&L->sc, &L->par, L->fb, FG_WALK)) {   /* (Task 7: the form walked to the bar, FG_WALK sections a slice) */
        FUG_TRACE(s, L, 0x40, q);
        L->wk = 1;                                   /* (T7 fix 1: the lane behind; a late line holds) */
        return 0;
    }
    fg_form(&L->sc, &L->par, L->fb, &ps);
    if (L->sk < FG_SC_STEPS) {                       /* the countersubject, if this bar needs it (Task 7: a cycle's entry) */
        if (ps.sect == FG_SE_EXPO ? ps.slot : ps.slot & 1 && ps.slot < 6) {
            FUG_TRACE(s, L, L->sk, q);
            L->sk = (uint8_t)fg_score_step(&L->sc, &L->par, L->sk);
            return 1;
        }
        if (L->sk > FG_SC_SUBJ)
            L->sk = FG_SC_SUBJ;                      /* (the countersubject's walk left half-way: the bar's walks share
                                                      * its scratch, so it begins again when a bar needs it) */
    }
    FUG_TRACE(s, L, 0x10 + L->k, q);
    L->k = (uint8_t)fg_bar_step(&L->sc, &L->par, L->fb, L->k, &f->tab[sl]);
    if (L->k >= FG_BAR_STEPS) {                      /* done: its tags (the view's "bar 5 of 16", the key, the carry) */
        int Lb = L->sc.L;
        f->tpos[sl][0] = (uint8_t)(ps.slot * Lb + ps.sbar);
        f->tpos[sl][1] = (uint8_t)((ps.sect == FG_SE_EXPO ? L->sc.nv : 8) * Lb);
        f->tpos[sl][2] = (uint8_t)(L->par.key | L->par.scale << 4);
        f->ts0[sl] = L->bs0, f->ts1[sl] = L->bs1, f->tfb[sl] = L->fb, f->tsc[sl] = L->bsc, f->tvm[sl] = L->vm;
        for (int v = 0; v < 4; v++)
            f->tcl[sl][v] = L->sc.last[v], f->tco[sl][v] = L->sc.ob[v];
        f->tb[sl] = B + 1u, L->bb = 0;
    }
    return 1;
}
/* the line of bar P, scene scn playing: the cue lane's bar P (built or being built, for scn: the cue landed) becomes lane
 * 0's, its slot P % 3's and its score lane 0's (1); the cue lane is free again either way. cmp (a compose scene; T6d,
 * the controller's F2): when the lane's bar is unfinished and lane 0's slot holds the same bar of the same score, voices
 * and fugue bar (only the bar stamp differs: an edit made in the cue's bar), that slot is kept, retagged to scn; the edit
 * is heard from bar P + 2, as every edit (R4a), and the line runs no slice */
static int fug_land(fug_t *f, uint32_t P, int scn, int cmp, int rst)
{
    unsigned c = FUG_NSLOT, sl = P % FUG_NSLOT;
    fug_ln_t *L = &f->ln[1];
    int in = (L->bb == P + 1u || f->tb[c] == P + 1u) && L->bsc == scn && L->rs == rst;   /* (Task 12: a restart's bar
                                                      * at a restart's line only, a cue's at a cue's) */
    if (in && cmp && f->tb[c] != P + 1u && f->tb[sl] == P + 1u && f->tfb[sl] == L->fb && f->ts0[sl] == L->bs0 &&
        f->tvm[sl] == L->vm)
        f->tsc[sl] = (uint8_t)scn;
    else if (in) {
        f->ln[0] = *L;
        f->tab[sl] = f->tab[c];
        f->tb[sl] = f->tb[c], f->ts0[sl] = f->ts0[c], f->ts1[sl] = f->ts1[c], f->tfb[sl] = f->tfb[c];
        f->tsc[sl] = f->tsc[c], f->tvm[sl] = f->tvm[c];
        for (int i = 0; i < 4; i++)
            f->tcl[sl][i] = f->tcl[c][i], f->tco[sl][i] = f->tco[c][i];
        for (int i = 0; i < 3; i++)
            f->tpos[sl][i] = f->tpos[c][i];
    }
    L->bb = 0, L->wk = 0, f->tb[c] = 0;            /* (T7d: its wk went with the copy: lane 0 behind with it) */
    return in;
}
/* the scene the next line brings, when it is not the one playing: one cued to the line (a cue to track 1's span end
 * lands off the lines: not read ahead), or in song mode the song's next slot's (fix 1: read ahead as a cue, seq.c
 * bar_end's rule); -1 none */
static int fug_cue(const seq_t *s, int *rs)
{
    int c = s->cue < NSCENE && !s->cue_end ? s->cue : -1, m = mach_scene(&s->P->mach, s->scene);
    *rs = 0;
    if (s->song_on && s->P->song.len > 0) {
        const song_t *g = &s->P->song;
        int k = s->song_pos + 1;
        c = -1;
        if (s->song_rep <= 1 && (k < g->len || (g->loop && (k = 0, 1))))
            c = g->slot[k].scene < NSCENE ? g->slot[k].scene : 0;
        *rs = c == s->scene && m;                    /* (Task 12: the same machine scene's next slot: from its bar 0) */
    }
    if ((c < 0 || c == s->scene) && m && s->fug_restart_req == s->scene + 1u)
        c = s->scene, *rs = 1;                       /* (Task 12: NEW THEME's restart at the next line) */
    return c != s->scene || *rs ? c : -1;
}
/* Task 12, the cue-ahead slicing's fallback: at most the slices lane L's build of a development bar 0 has still to run
 * (the score's subject; its fixed step, countersubject and free voices' parts, not those of a voice placed already). Any
 * other bar the cue lane builds keeps its rule, one a sixteenth (0): an exposition's bar 0 (R1: the subject's step and
 * its fixed step, the rest at the line, T6b), a compose cue's bar (its bar 0 restarted when late, T6c) */
static int fug_rest(const fug_ln_t *L, const fg_bar_t *o)
{
    int n = L->sk < FG_SC_SUBJ, k = L->k, cs = 0;
    if (L->fb || !L->par.dev)                        /* (a compose cue's bar mid-fugue: T6c's rule, restart if late) */
        return 0;
    if (!k)
        return n + FG_BAR_STEPS;
    for (int v = 0; v < 4; v++)
        cs |= o->role[v] == FG_RO_CS;
    n += FG_BAR_STEPS - k - (!cs && k < 1 + FG_NPART ? 1 + FG_NPART - k : 0);
    for (int i = 0; i < 4; i++)                      /* (a voice placed, its parts still ahead: none run) */
        if (1 + FG_NPART * (i + 1) >= k && (o->placed >> FG_SLICE(i) & 1))
            n -= FG_NPART;
    return n;
}

/* The harmony hook (seq.c gen_eng_t.harmony; fugue Task 6): while a fugue voice's track is the FOLLOW source (FOLLOW 1:
 * the soprano's; live, muted or baked: seq.c gen_harm), the conductor holds the harmonisation's chord of each half-bar of
 * the bar sounding (fg_bar_t.ch, from the slot valid for this bar and scene), set at the half-bar's first tick and
 * whenever the one in force is not it (a key change, another source's while FOLLOW pointed elsewhere). By quality: the
 * triad's root and major or minor (an altered chord, minor's raised V or the Picardy I, is a major triad: its raised note,
 * the event's alt, is in the word), its word sg_chord_word_at at the Bass's complexity (seq.c BAS_CPLX 40: the triad),
 * brain_q its quality, so the Chords player colours it at its own complexity. A slot not built (no fugue yet, its scene
 * changed) or a chord with no major or minor triad (fg_chord_pcs 0): the chord in force stays. The key and scale are the
 * slot's, the ones its bar was built in (fix 1: a key turned is heard in the fugue's notes from the second line, R4a,
 * and the chords change with them, not a bar or two before). A position inside a half-bar returns at once while its
 * chord stands */
#define FUG_CPLX 40                   /* (seq.c BAS_CPLX: up to the 7th, the fifth kept; a triad stays a triad) */
int fug_chord(int key, int scale, int ch, int *q)
{
    fg_par_t p;
    unsigned m;
    int r;
    p.key = (uint8_t)(key % 12), p.scale = (uint8_t)scale;   /* (fg_chord_pcs reads these two only) */
    m = fg_chord_pcs(&p, ch, 0) & 0xFFFu;
    for (r = 0; r < 12; r++)                         /* (the root: the pitch class with its fifth and a third) */
        if ((m >> r & 1u) && (m >> ((r + 7) % 12) & 1u) && ((m >> ((r + 3) % 12) | m >> ((r + 4) % 12)) & 1u)) {
            *q = m >> ((r + 4) % 12) & 1u ? SQ_MAJ : SQ_MIN;
            return r;
        }
    return -1;
}
void fug_harmony(seq_t *s, int t, uint32_t n)
{
    fug_t *f = &s->fug;
    uint32_t sx = n / GEN_TICKS, bar = sx >> 4, hp = (sx >> 3) + 1u;
    unsigned sl = bar % FUG_NSLOT;
    int r, q, key = f->tpos[sl][2] & 15, sc = f->tpos[sl][2] >> 4;
    (void)t;
    if ((f->hp == hp && s->brain_chord == f->hw) || f->tb[sl] != bar + 1u ||
        f->tsc[sl] != s->scene || (r = fug_chord(key, sc, f->tab[sl].ch[(sx >> 3) & 1u], &q)) < 0)
        return;
    seq_brain_prog(s, 48 + r, sg_chord_word_at(48 + r, q, key, sc, FUG_CPLX), q);
    f->hp = hp, f->hw = s->brain_chord;
}

/* bar P's sixteenth q began: at the line the cue lane lands (fug_land) and bar P is finished if it is not (late), then one
 * slice for the bars ahead: the cued scene's first bar first (lane 1), else the scene playing's (lane 0). A line the cue
 * landed at runs no slice (its block has the scene change's own work: fix 1; the new scene's next bar has the 15
 * sixteenths after it) */
void fug_ensure(seq_t *s, uint32_t P, int q)
{
    fug_t *f = &s->fug;
    fug_want_t w, c;
    int rs, cue, chg = !q && f->lsc != s->scene && !s->song_on;   /* (another scene than at the last line: a cue landed
                                                      * here, or a SCENE_NOW in the bar before (T6d, F1); not song
                                                      * mode's, read ahead) */
    if (!q) {                                        /* the line: bar P's table, finished here if it is not */
        uint16_t os = f->ls0;                        /* (the score of the scene at the last line) */
        int mach = mach_scene(&s->P->mach, s->scene), r = s->fug_restart_req;
        if (r) {                                     /* (Task 12, NEW THEME: the scene playing's fugue bar 0 is this
                                                      * line, the interrupt's write; a request for another scene is
                                                      * dropped, that scene begins at its bar 0 when it comes) */
            s->fug_restart_req = 0;
            if (r == s->scene + 1 && mach)
                f->l0 = P;
        }
        f->hold = 0;
        int in = fug_land(f, P, s->scene, !mach, mach && f->lsc == s->scene && f->l0 == P);   /* (a restart's line: the
                                                      * same scene's bar 0 again here) */
        fug_want(s, s->scene, P, &w, 0);
        f->lsc = (uint8_t)s->scene, f->ls0 = w.s0;
        if (w.tm && !fug_slot_ok(f, P % FUG_NSLOT, P, &w, 0, 1)) {
            if (chg && w.s0 != os && !mach_scene(&s->P->mach, s->scene))
                f->bar0 = w.base = P;                /* (T6c, ruling (e): a compose cue with a new score the cue lane
                                                      * did not build by its line restarts the fugue's bar 0 here, R1:
                                                      * the leader's subject alone, in the new key, 2 slices) */
            if (!fug_build_ok(&f->ln[0], P, &w, 0))
                fug_begin(s, &f->ln[0], P % FUG_NSLOT, P, &w);
            f->late = (uint16_t)(f->late + (f->late < 0xFFFFu));
            int hl = f->ln[0].wk && f->ln[0].fb;     /* (T7 fix 1, the plan's rule: behind since a walk, a bar not
                                                      * ready holds after one slice; R1's bar 0 is built here) */
            while (f->ln[0].bb && fug_slice(s, &f->ln[0], P % FUG_NSLOT, 0) && !hl)
                ;
            f->hold = f->ln[0].bb != 0;              /* (Task 7: the bar not ready, its walk not done or (fix 1) the
                                                      * lane behind: the voices hold their chord until the next line) */
            return;
        }
        if (in)
            return;
    } else
        fug_want(s, s->scene, P + 1u, &w, 0);
    cue = fug_cue(s, &rs);
    if (cue >= 0) {                                  /* (R2: the cued scene's first bar, unless a slot holds it. T7 fix 1:
                                                      * the cue lane's bar and build, both of this bar's sixteenths, are
                                                      * kept as lane 0's bar P + 1 is, by their scene and fugue bar: an
                                                      * edit made in bar P is heard from P + 2, R4a; song mode's read
                                                      * ahead no longer builds again late in the bar for an edit) */
        fug_want(s, cue, P + 1u, &c, rs);
        if (c.tm && !fug_slot_ok(f, (P + 1u) % FUG_NSLOT, P + 1u, &c, 1, 0) && !fug_slot_ok(f, FUG_NSLOT, P + 1u, &c, 0, 0)) {
            if (!fug_build_ok(&f->ln[1], P + 1u, &c, 0))
                fug_begin(s, &f->ln[1], FUG_NSLOT, P + 1u, &c);
            if (fug_slice(s, &f->ln[1], FUG_NSLOT, q) && q && f->ln[1].bb &&
                fug_rest(&f->ln[1], &f->tab[FUG_NSLOT]) > 15 - q)
                fug_slice(s, &f->ln[1], FUG_NSLOT, q);   /* (Task 12, a development scene's start: too few sixteenths
                                                      * left for the rest at one a sixteenth, two this one; what is
                                                      * left at the line is finished there, late) */
            return;
        }
    }
    if (!w.tm) {
        f->ln[0].bb = 0;
        return;
    }
    for (uint32_t B = P + 1u; B <= P + 2u; B++) {    /* the next bar not built as the parameters say: one slice of it */
        int st = B == P + 2u || !q;                  /* (at the line, bar P + 1 was the bar after next: an edit made
                                                      * since the last sixteenth of bar P - 1 is heard there) */
        if (fug_slot_ok(f, B % FUG_NSLOT, B, &w, st, 1))
            continue;
        if (!fug_build_ok(&f->ln[0], B, &w, st))
            fug_begin(s, &f->ln[0], B % FUG_NSLOT, B, &w);
        fug_slice(s, &f->ln[0], B % FUG_NSLOT, q);
        return;
    }
    f->ln[0].wk = 0;                                 /* (T7 fix 1: both bars ahead built, the lane caught up) */
}

/* Task 7, the articulation: the gate (ticks) of voice v's note at sixteenth k of b, len sixteenths: 95 % of it, 75 %
 * after a leap (more than a whole step from the pitch sounding before it: the note before in the bar, or the carry into
 * it at its downbeat); a note to the bar's end its full length and a sixteenth more (the next line ties it or ends it) */
int fug_gate(const fg_bar_t *b, int v, int k, int len)
{
    int x = b->note[v][k] & 127, pp = k ? 0 : b->last[v], j = k - 1;
    if (k + len >= 16)
        return (len + 1) * GEN_TICKS;
    while (j >= 0 && !b->note[v][j])
        j--;
    if (j >= 0 && j + b->len[v][j] >= k)
        pp = b->note[v][j] & 127;
    return len * GEN_TICKS * (pp && (x - pp > 2 || pp - x > 2) ? 15 : 19) / 20;
}

#if FUG_BAKE
/* fugue Task 13, BAKE FUGUE's window (seq.h fug_bake_start): the 4 bars from a development cycle's slot 5's first bar
 * (1-based; fg_pos_t slot 4: slots 5-6 at THEME 2, 5-8 at THEME 1, 64 sixteenths), the first after now_bar. The walk is
 * fg_seek's from the score's step 0 (the subject, the order and the voices: what the form reads), FG_WALK sections a call
 * until it holds the bar, as the interrupt's; a da capo on the way puts the window in the cycle after the exposition */
uint32_t fug_bake_start(fg_score_t *sc, const fg_par_t *par, uint32_t bar0, uint32_t now_bar)
{
    fg_pos_t ps;
    uint32_t fb = now_bar + 1u > bar0 ? now_bar + 1u - bar0 : 0u;
    fg_score_step(sc, par, 0);
    for (uint32_t n = 0; n < FUG_BAKE_LOOK; n++, fb++) {
        while (!fg_seek(sc, par, (int)fb, FG_WALK))
            ;
        fg_form(sc, par, (int)fb, &ps);
        if (ps.sect == FG_SE_CYCLE && ps.slot == 4 && !ps.sbar)
            return bar0 + fb;
    }
    return 0;
}
/* fg T14 fix (the owner's seam rule): voice v's pitch sounding at the end of bar b (its last onset's, when it lasts to
 * the bar's end), 0 none; and 1 when the loop's wrap from pitches e (a bar's ends) into bar y's first sixteenth (its
 * onsets there; a tie into it is no onset) moves two voices the same way into the same 5th or 8ve (a parallel) */
static int fug_end_pitch(const fg_bar_t *b, int v)
{
    for (int k = 15; k >= 0; k--)
        if (b->note[v][k])
            return k + b->len[v][k] >= 16 ? b->note[v][k] & 127 : 0;
    return 0;
}
static int fug_onset0(const fg_bar_t *b, int v) { return b->note[v][0] & FG_TIE ? 0 : b->note[v][0] & 127; }   /* (voice
                                                      * v's onset at the bar's first sixteenth, 0 none or a tie) */
static int fug_seam_par(const uint8_t *e, const uint8_t *y)
{
    for (int u = 0; u < 4; u++)
        for (int v = u + 1; v < 4; v++) {
            int a0 = e[u], b0 = e[v], a1 = y[u], b1 = y[v], i0, i1;
            if (!a0 || !b0 || !a1 || !b1 || a0 == a1 || b0 == b1)
                continue;
            i0 = (a0 > b0 ? a0 - b0 : b0 - a0) % 12, i1 = (a1 > b1 ? a1 - b1 : b1 - a1) % 12;
            if (i0 == i1 && (i0 == 7 || i0 == 0) && (a1 > a0) == (b1 > b0))
                return 1;
        }
    return 0;
}
/* the first clean window from the designed one (seq.h fug_bake_clean): the bars built as the interrupt builds them
 * (fg_bar, from the cycle's first bar, where the carry is cut), each candidate's wrap (its 4th bar's end into its first
 * bar's first sixteenth) checked as it comes */
#ifndef FUG_SEAM_DIRTY
#define FUG_SEAM_DIRTY(w, d) (d)                     /* (window w's wrap dirty, d the rule's verdict: a host test of the bound
                                                      * defines its own before including this file, gen_bake_fugue_test.c) */
#endif
uint32_t fug_bake_clean(fg_score_t *sc, const fg_par_t *par, uint32_t bar0, uint32_t w0)
{
    fg_bar_t o;
    fg_pos_t ps;
    uint8_t ft[4][4], en[4];
    int w = (int)(w0 - bar0), c0, ce, last;
    for (int k = 1; k < FG_SC_STEPS; k++)            /* (the rest of the precompute: fug_bake_start ran step 0) */
        fg_score_step(sc, par, k);
    fg_form(sc, par, w, &ps);
    c0 = w - ps.rb, ce = c0 + 8 * sc->L;             /* (the cycle's first bar; the next section's) */
    last = ce - 1;                                   /* (a window starts at the cycle's last bar at the latest: its
                                                      * last 1-3 bars then the next cycle's first; the start stays in
                                                      * slots 5-8) */
    fg_form(sc, par, ce, &ps);
    if (ps.sect != FG_SE_CYCLE)                      /* (a da capo next: no window reaches into its exposition, where
                                                      * three voices rest) */
        last = ce - 4;
    for (int b = c0; b <= last + 3; b++) {
        fg_bar(sc, par, b, &o);
        for (int v = 0; v < 4; v++)
            ft[b & 3][v] = (uint8_t)fug_onset0(&o, v), en[v] = (uint8_t)fug_end_pitch(&o, v);
        if (b - 3 >= w && !FUG_SEAM_DIRTY(b - 3, fug_seam_par(en, ft[(b - 3) & 3])))
            return bar0 + (uint32_t)(b - 3);
    }
    return FUG_BAKE_DIRTY;
}
/* the scene playing's window (the main loop's: BAKE FUGUE in a fugue scene): its parameters as the interrupt reads them
 * (fug_read), its fugue's bar 0 (a machine scene's l0, a word the interrupt writes at a line), the song bar playing; the
 * scratch the main loop's made-ahead score (T12 fix: dropped first, as fug_cue_prep's handshake). fg T14 fix: the first
 * window from the designed one whose wrap is clean (fug_bake_clean); FUG_BAKE_DIRTY none */
uint32_t fug_bake_at(seq_t *s)
{
    fg_par_t p;
    unsigned cl;
    uint32_t b0 = s->fug.l0, now = s->step_tick >> 4, w;
    if (!fug_read(s, s->scene, &p, &cl))
        return 0;
    if (s->fug_restart_req == s->scene + 1u)         /* (T13 fix I-1: a restart waiting, NEW THEME's or its redo's: the
                                                      * fugue's bar 0 is the next line, where the interrupt sets l0) */
        b0 = (s->step_tick + 15u) >> 4;
    s->bk_fl0 = b0, s->bk_fs0 = fg_stamp(&p, 0), s->bk_fst = p.strict, s->bk_fdv = p.dev;   /* (the fugue the window
                                                      * is of: the interrupt loses the bake when it is another, fug_want;
                                                      * read by it only once a bake is armed) */
    s->fug_pre_ok = 0;
    fug_fence();
    while (s->fug_pre_busy)
        ;
    w = fug_bake_start(&s->fug_pre, &p, b0, now);
    return w ? fug_bake_clean(&s->fug_pre, &p, b0, w) : 0;   /* (fg T14 fix: the first with a clean wrap) */
}
#endif
void fug_reset(seq_t *s)
{
    fug_t *f = &s->fug;
    for (int i = 0; i <= FUG_NSLOT; i++)
        f->tb[i] = 0;
    f->ln[0].bb = f->ln[1].bb = 0, f->late = 0, f->coll = 0, f->l0 = 0, f->hp = 0, f->nofg = 1, f->hold = 0;
    f->ln[0].wk = f->ln[1].wk = 0;
    s->fug_restart_req = 0;                          /* (Task 12: a start from the top is every scene's bar 0) */
}
#endif
