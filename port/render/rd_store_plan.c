/* rd_store_plan.c: the store plan (RdProfile.storePlan; docs/port/WORK_BUFFERS.md
 * "The store plan").
 *
 * A tile-based GPU reads every loaded attachment into its tiles when a
 * pass begins and writes every stored one back when it ends: SCENE's depth
 * is 10 MB at 2364x1080, about 1 ms each way on the PowerVR phone, and
 * every pass on SCENE has its depth bound, read or not.  Before the walk
 * (rd__store_plan_scan) the replayed lists are read once with their state
 * (the same walk notes each command for the pass area, rd_pass_area.c, the
 * passes cut, rd_pass_cut.c, and the glow's chain, rd_glow_fold.c; the
 * fades fold plans before it, its sprites decided first), and for every depth texture the last command
 * that may touch its depth or stencil is found, by ordinal (the commands
 * of the replayed lists counted in order, state commands included).  A command touches a depth when it
 * is
 *   - a draw (screen prims, the VU draws, a post sprite) on the state's
 *     depth with the Z test on (ZTE and not ALWAYS), Z write on, DATE on
 *     (the stencil bit) or PRIM.AA1 (its stencil pairs); the passes DATE's
 *     snapshots open without the depth (rd_date_cut.c, the same walk) are
 *     begun without it and change no load or store here; DATE on a post
 *     sprite other than the reduction's is no touch (planPost: the sprite
 *     tests the destination alpha in its shader, from the snapshot or the
 *     local read, never through the stencil);
 *   - a draw whose texture is a target's depth view (RD_VIEW_DEPTH);
 *   - a shadow command (the stencil count, the volumes' Z test);
 *   - the fog (its depth read): the state's depth, the colour target's and
 *     a depth view the texture names; a fog that may arm the crack fill
 *     (rd__crack_fill_may) touches SCENE's depth again at the start of the
 *     next list from 7 on, where the fill reads it (as the command before:
 *     the passes begun up to there keep the store, and the last store's
 *     cut does not take the pass open there, PlanDepth.late); a picture
 *     without fog that takes the fill (rd_crack_nofog.c) the same;
 *   - a command the plan does not know: every depth.
 * A copy, an exact blend and a clear touch none (a clear only writes).
 * The walk counts the same ordinals (g_rdStoreOrd), and a pass begun while
 * command k is replayed holds the work of command k and later ones only (a
 * screen run or a VU merge is flushed into the pass it was recorded in; a
 * fold reads ahead, never back).  So when a depth's last touch lies before
 * k, nothing in the pass or after it reads that depth, and nothing in it
 * writes it: beginPass neither loads nor stores it (DONT_CARE; a pending
 * clear stays a CLEAR load), nor its stencil, unless a shadow window is
 * open on it.  Every other pass keeps its loads and stores as before, so
 * a pass that touches a depth stores it even when no later pass reads it
 * (beginPass cannot know where the pass will end).  The passes into
 * SCENE_MS (the MSAA epoch) keep theirs; the passes begun outside
 * beginPass (the new targets' clears, the shadow reset's own pass, the
 * crack filler's own pass, the MSAA resolves) keep theirs.
 *
 * Past the replay a depth counts as touched (no pass drops it) when the
 * present reads SCENE's (rd__effects_depth_wanted: [video] effects_depth
 * with an effects program loaded; the setting alone, on by default, reads
 * nothing: keeping on it kept SCENE's stores on every phone), when a
 * replay found it
 * read before its clear (a frame that draws on the depth the replay before
 * left: said once in the log, kept from then on; a target new this replay,
 * cleared by rd__clear_new_targets before the walk, holds no earlier
 * replay's depth: its read before the frame's own clear is not carried and
 * keeps nothing, said in the log too), after a caller read it
 * back (rd__read_target_depth, the tests), and in every replay with a pass
 * window (the tool's bisect reads targets mid-frame: no plan).  The passes
 * dropped lie after the depth's last touch and draw nothing into it, so a
 * device that skips the write-back leaves the memory as the last stored
 * pass wrote it.
 *
 * A planned replay that drops no depth store while a pass had a depth says
 * why at its end (rd__store_plan_end, the first 8 then every 100th; and
 * RdPerfRecord.storeWhy for the 10 s line): the depth's last touch (its
 * command's type, list and index), the passes begun after it with the
 * depth bound, and what kept the first of them (the effects depth, the
 * keep, the shadow window, a command the plan does not know) or that none
 * began after it.
 *
 * ICO_RD_STORE_POISON=1 (tests): lavapipe keeps an attachment's contents
 * whatever its load and store ops say (Mesa 25.0.7, measured), so a wrong
 * plan would not show there.  With the poison every load the plan leaves
 * undefined (a load it made DONT_CARE, or a load after a store it dropped)
 * clears the depth to 0.5 and the stencil to 0x5A instead, the garbage a
 * tile-based GPU may leave: a plan that drops a store some later pass
 * reads changes the picture (rd_store_plan_ab; ICO_RD_STORE_PLAN=all, which
 * drops every depth store and keeps the loads, must change it). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_alpha_drop.h"  /* the composites' alpha passes: its scan */
#include "rd_zero_cut.h"    /* lists 4-6's zero work: its scan */
#include "rd_sheet_add.h"   /* lists 4-6's additive sheets within 2 levels: its scan */
#include "rd_crack_nofog.h" /* the crack fill without a fog: its scan and verdict */
#include "rd_fog_early.h"   /* the fog's depth copy: its scan */
#include "rd_lamps.h"
#include "rd_layer.h"
#include "rd_replay.h"
#include "rd_shadow_box.h"
#include "rd_shadowres.h"  /* rd__shadow_count_end */
#include "rd_soft_fold.h"  /* the softening's composites: its scan and end */
#include "rd_tail_depth.h" /* the last step's dead depth: its scan and verdict */
#include "rd_sheet_half.h" /* the sheets' depths kept */
#include "rd_upscale.h"

/* the command the walk replays (rd_replay.c replayFrame), counted as the
 * scan counts */
uint32_t g_rdStoreOrd;

#define PLAN_DEPTHS 64
#define PLAN_NONE UINT32_MAX
#define PLAN_POST_FILL 0xFFu  /* lastPost: the crack fill's read, no command's own */
#define PLAN_AFTER UINT32_MAX /* PlanDepth.last: touched after the replay */

typedef struct PlanDepth {
    uint32_t tex;    /* the depth texture's id (RhiTexture.id) */
    uint32_t target; /* the target whose depth it is (the log's name) */
    /* the last command touching it plus one (0: none; PLAN_AFTER: touched
     * after the replay), and its first read (not a write alone), first
     * clear (0 when it was cleared before the walk) and first read's list
     * (PLAN_NONE: none) */
    uint32_t last, firstRead, firstClear;
    int firstList;
    /* the last touch that is a read or a write other than a screen draw's,
     * plus one (0: none; PLAN_AFTER with last's): from it on, a screen
     * draw's write under Z ALWAYS is read by nothing (rd_tail_depth.c) */
    uint32_t lastKept;
    bool dropped; /* its last pass begun so far dropped the store */
    /* fresh: its target is new this replay (clearPending: no replay before
     * wrote it); frameClear: the frame's own first clear of it (PLAN_NONE:
     * none), for the log's "not a carried read" */
    bool fresh;
    uint32_t frameClear;
    /* the diagnosis of a replay that drops nothing: the last touch in the
     * frame plus one (0: none; last is PLAN_AFTER past the replay), its
     * command's type, post kind (RDC_POST_STUB), list and index in it; why
     * last is PLAN_AFTER (RD_STORE_WHY_EFFECTS or _KEEP); the passes begun
     * with it bound, those begun after lastIn, and what kept the first of
     * those (RD_STORE_WHY_*) */
    uint32_t lastIn, lastCmd;
    uint8_t lastType, lastPost;
    int8_t lastList;
    uint8_t why, afterWhy;
    uint32_t passes, afterPasses;
    /* the crack fill's read (rd_crack_fill.c, drawn at the start of list 7
     * after the fog armed it): the ordinal it reads at, 0 none.  A pass
     * begun before it holds the depth the fill reads, so the last store's
     * cut (rd_pass_cut.c) does not take that pass */
    uint32_t late;
} PlanDepth;

static struct {
    uint8_t mode; /* this replay: 0 every store kept, 1 the plan, 2 every depth store dropped */
    bool poison;  /* ICO_RD_STORE_POISON=1 */
    bool full;    /* more depths than PLAN_DEPTHS: those not listed keep their stores */
    uint32_t anyTouch; /* a command the plan does not know, plus one (0: none) */
    /* the last such command's type, list and index in it (the line) */
    uint8_t anyType;
    int8_t anyList;
    uint32_t anyCmd;
    /* the command the scan reads (planTouch notes it) */
    uint8_t curType, curPost;
    int8_t curList;
    uint32_t curCmd;
    /* a fog that may arm the crack fill: its colour target (SCENE), whose
     * depth the fill reads at the start of the next list from 7 on; 0 none */
    uint32_t lateTarget;
    /* why SCENE's depth is read after this replay's lists, RD_STORE_WHY_EFFECTS
     * (the present for an effects program, rd__effects_depth_wanted), _UPSCALE
     * (the upscale point); NONE none */
    uint8_t effects;
    uint32_t fullPasses; /* passes with a depth the full plan does not hold */
    uint32_t n;
    PlanDepth d[PLAN_DEPTHS];
    /* across replays, by texture id: the depths touched after their replay
     * (keep: from a read before the clear or a readback), those whose last
     * pass in the replay before dropped the store (the log's word), and
     * those the poison holds undefined (in this replay) */
    uint32_t keep[PLAN_DEPTHS], nKeep;
    /* by the keep's entries: the target and the frame that kept each, for
     * the 10 s line (RdPerfRecord.storeKept*) */
    uint32_t keepTarget[PLAN_DEPTHS], keepFrame[PLAN_DEPTHS];
    uint32_t scanFrame; /* the last scanned frame's number (a readback's keep) */
    uint32_t prevDropped[PLAN_DEPTHS], nPrevDropped;
    uint32_t undef[PLAN_DEPTHS], nUndef;
} s_plan;

static bool planHas(const uint32_t *set, uint32_t n, uint32_t tex)
{
    for (uint32_t i = 0; i < n; i++) {
        if (set[i] == tex) {
            return true;
        }
    }
    return false;
}

static void planAdd(uint32_t *set, uint32_t *n, uint32_t tex)
{
    if (tex != 0 && *n < PLAN_DEPTHS && !planHas(set, *n, tex)) {
        set[(*n)++] = tex;
    }
}

static void planDel(uint32_t *set, uint32_t *n, uint32_t tex)
{
    for (uint32_t i = 0; i < *n; i++) {
        if (set[i] == tex) {
            set[i] = set[--*n];
            return;
        }
    }
}

/* target id's depth in the plan, made when add (NULL: no depth, or the
 * plan is full); a new one past the replay when the present reads it or a
 * replay found it read before its clear */
static PlanDepth *planDepth(uint32_t id, bool add)
{
    const RdTargetRec *t = rd__target_rec(id);
    if (!t || !t->withDepth || !t->depth.id) {
        return NULL;
    }
    for (uint32_t i = 0; i < s_plan.n; i++) {
        if (s_plan.d[i].tex == t->depth.id) {
            return &s_plan.d[i];
        }
    }
    if (!add || s_plan.n == PLAN_DEPTHS) {
        s_plan.full = s_plan.full || add;
        return NULL;
    }
    PlanDepth *p = &s_plan.d[s_plan.n++];
    memset(p, 0, sizeof(*p));
    p->tex = t->depth.id;
    p->target = id;
    p->firstRead = PLAN_NONE;
    p->fresh = t->clearPending != 0;
    p->firstClear = p->fresh ? 0u : PLAN_NONE; /* rd__clear_new_targets clears it */
    p->frameClear = PLAN_NONE;
    p->firstList = -1;
    const bool effects = s_plan.effects != RD_STORE_WHY_NONE && id == RD_TARGET_SCENE + 1u;
    if (effects || planHas(s_plan.keep, s_plan.nKeep, p->tex)) {
        p->last = PLAN_AFTER;
        p->lastKept = PLAN_AFTER;
        p->why = effects ? s_plan.effects : RD_STORE_WHY_KEEP;
    }
    p->lastList = -1;
    return p;
}

/* command ord (of list l) touches target id's depth; read: not a write alone */
static void planTouch(uint32_t id, uint32_t ord, int l, bool read)
{
    PlanDepth *p = planDepth(id, true);
    if (!p) {
        return;
    }
    if (p->last != PLAN_AFTER) {
        p->last = ord + 1u;
    }
    if (p->lastKept != PLAN_AFTER && (read || s_plan.curType != RDC_SCREEN)) {
        p->lastKept = ord + 1u;
    }
    p->lastIn = ord + 1u;
    p->lastType = s_plan.curType;
    p->lastPost = s_plan.curPost;
    p->lastList = s_plan.curList;
    p->lastCmd = s_plan.curCmd;
    if (read && p->firstRead == PLAN_NONE) {
        p->firstRead = ord;
        p->firstList = l;
    }
}

/* a draw's touches under the state st: its depth by the Z test, Z write,
 * DATE (when date: the stencil bit may hold it) or PRIM.AA1, and a depth
 * view it samples */
static void planDrawEx(const RdStateBlock *st, uint32_t ord, int l, bool date)
{
    const RdDrawState *ds = &st->ds;
    const bool test = ds->test.zte && ds->test.ztst != RD_ZTST_ALWAYS;
    const bool stencil = (date && ds->test.date != RD_DATE_OFF) || st->aa1;
    if (test || stencil || ds->zwrite == RD_ZWRITE_ON) {
        planTouch(st->depth, ord, l, test || stencil);
    }
    const RdTexRec *tv = ds->texEnabled ? rd__tex_rec(st->tex) : NULL;
    if (tv && tv->kind == RD_TEXKIND_TARGET && tv->view == RD_VIEW_DEPTH) {
        planTouch(tv->target, ord, l, true);
    }
}

/* DATE counts as a touch on every path (the stencil bit may hold it), as
 * before DATE's passes without the depth (rd_date_cut.c): the store plan's
 * loads and stores are the same with the cut on or off */
static void planDraw(const RdStateBlock *st, uint32_t ord, int l)
{
    planDrawEx(st, ord, l, true);
}

/* A scene draw the visibility test skipped (rd_vis.c, an RDC_NOP of the
 * shadow frame): no touch, since it draws nothing (the passes after the
 * touches before it may drop the store), but a read of a depth before the
 * depth's clear is the carried read it is in the frame as recorded, so the
 * stores are kept from then on (the loop after the walk) exactly as
 * without the test: a later replay whose draw reads that depth sees it. */
static void planCulledRead(const RdStateBlock *st, uint32_t ord, int l)
{
    const RdDrawState *ds = &st->ds;
    const bool test = ds->test.zte && ds->test.ztst != RD_ZTST_ALWAYS;
    const bool stencil = ds->test.date != RD_DATE_OFF || st->aa1;
    const RdTexRec *tv = ds->texEnabled ? rd__tex_rec(st->tex) : NULL;
    const uint32_t ids[2] = {
        test || stencil ? st->depth : 0u,
        tv && tv->kind == RD_TEXKIND_TARGET && tv->view == RD_VIEW_DEPTH ? tv->target : 0u};
    for (int k = 0; k < 2; k++) {
        PlanDepth *p = ids[k] ? planDepth(ids[k], true) : NULL;
        if (p && p->firstRead == PLAN_NONE) {
            p->firstRead = ord;
            p->firstList = l;
        }
    }
}

/* A post sprite (not the fog): a draw, but DATE is no touch of the depth
 * unless it is the reduction's.  Every staticBlur sprite but the
 * reduction's is drawn by rd_replay.c doBlurSpriteDraw through fx_rect_vs
 * and the fx shaders (the fx plan's forms, the snapshot's fx_sprite_ps,
 * the aura's two passes, the blur fold, Motion blur: Smooth, the glow's
 * edge strip), which test DATE in the shader against the destination alpha
 * they read (FXF_DATE: the snapshot or the local read) with no stencil
 * test in their pipelines (rd__blur_key), and set no DrawSetup.dateStencil;
 * only doScreen and the VU draws (prepareDrawEx with dateStencil) take the
 * stencil bit, and the reduction's hardware sprite on a scaled target goes
 * through doScreen (rd__blur_screen_fallback), so its DATE stays a touch.
 * The Z test, Z write, PRIM.AA1 and a depth view count as for any draw. */
static void planPost(const RdStateBlock *st, uint8_t kind, uint32_t ord, int l)
{
    const bool date = kind == RD_POST_REDUCTION;
    if (!date && st->ds.test.date != RD_DATE_OFF) {
        static uint32_t s_said;
        if (s_said < 1u) {
            s_said++;
            rd__log("store plan: a post sprite under DATE (list %d command %u) tests the "
                    "destination alpha in its shader, not through the stencil: DATE is no touch "
                    "of its depth (reported once)",
                    l, s_plan.curCmd);
        }
    }
    planDrawEx(st, ord, l, date);
}

/* the keep's state in this replay's record: the depths of the replay the
 * keep holds, and its first depth's target and frame where this replay has
 * it (the window's 10 s line) */
static void planKeepNote(void)
{
    g_rdPerf.storeKept = 0;
    g_rdPerf.storeKeptTarget = RD_PERF_TARGET_NONE;
    g_rdPerf.storeKeptFrame = 0;
    uint32_t first = PLAN_DEPTHS;
    for (uint32_t i = 0; i < s_plan.n; i++) {
        for (uint32_t j = 0; j < s_plan.nKeep; j++) {
            if (s_plan.keep[j] == s_plan.d[i].tex) {
                g_rdPerf.storeKept++;
                first = j < first ? j : first;
                break;
            }
        }
    }
    if (first < PLAN_DEPTHS) {
        g_rdPerf.storeKeptTarget = rd__target_code(s_plan.keepTarget[first]);
        g_rdPerf.storeKeptFrame = s_plan.keepFrame[first];
    }
}

/* tex kept from now on: the target and frame that kept it */
static void planKeep(uint32_t tex, uint32_t target, uint32_t frame)
{
    const uint32_t at = s_plan.nKeep;
    planAdd(s_plan.keep, &s_plan.nKeep, tex);
    if (s_plan.nKeep > at) {
        s_plan.keepTarget[at] = target;
        s_plan.keepFrame[at] = frame;
    }
}

/* the crack fill reads SCENE's depth before command ord (list l, index i
 * in it), where rd__crack_fill_place puts it as the walk does, or where the
 * late pass's held draw lands at the latest (rd_late_pass.c
 * rd__late_pass_scan: the walk may draw it earlier, never later): a touch
 * by the command before, so every pass begun up to it keeps the store, and
 * the last store's cut does not take the pass open there (PlanDepth.late) */
static void planLate(uint32_t ord, int l, uint32_t i)
{
    if (ord == 0) {
        s_plan.lateTarget = 0;
        return;
    }
    s_plan.curType = RDC_POST_STUB;
    s_plan.curPost = PLAN_POST_FILL;
    s_plan.curList = (int8_t)l;
    s_plan.curCmd = i;
    planTouch(s_plan.lateTarget, ord - 1u, l, true);
    PlanDepth *p = planDepth(s_plan.lateTarget, false);
    if (p) {
        p->late = ord;
    }
    s_plan.lateTarget = 0;
}

/* planLate's touch once the scan's walk is done (the late pass held the
 * fill: rd_late_pass.c rd__late_pass_scan_end picks its place after the
 * glow's plan): the same as planLate's in-order touch at ord - 1, every
 * later touch of the depth kept */
static void planLateAfter(uint32_t ord, int l, uint32_t i)
{
    PlanDepth *p = ord ? planDepth(s_plan.lateTarget, true) : NULL;
    if (p) {
        if (p->last != PLAN_AFTER && p->last < ord) {
            p->last = ord;
            p->lastType = RDC_POST_STUB;
            p->lastPost = PLAN_POST_FILL;
            p->lastList = (int8_t)l;
            p->lastCmd = i;
        }
        if (p->lastIn < ord) {
            p->lastIn = ord;
        }
        if (p->lastKept != PLAN_AFTER && p->lastKept < ord) {
            p->lastKept = ord; /* a read (rd_tail_depth.c) */
        }
        if (p->firstRead == PLAN_NONE || p->firstRead > ord - 1u) {
            p->firstRead = ord - 1u;
            p->firstList = l;
        }
        p->late = ord;
    }
    s_plan.lateTarget = 0;
}

void rd__store_plan_scan(const RdFrame *f, int keep)
{
    rd__crack_nofog_scan(f, keep); /* the crack fill without a fog to arm it (the walk reads it) */
    rd__layer_scan(f, keep);       /* the display layer's plan (rd_layer.c; the upscaler only) */
    rd_cpu_mark(RD_CPU_U_LAYER);   /* the upload's phases (rd_cpu_phase.c) */
    rd__fades_fold_scan(f, keep);  /* the sprites the reduction draws (rd_fades_fold.c) */
    rd__soft_fold_scan(f, keep);   /* and the softening's composites (rd_soft_fold.c) */
    rd_cpu_mark(RD_CPU_U_FADES);
    rd__shadow_merge_scan_begin(); /* the resets the volumes' merge looks for */
    /* one walk of the lists for the passes' areas (after the fold, whose
     * sprites draw nothing: rd_pass_area.c), the passes cut (rd_pass_cut.c)
     * and the plan: each notes every command under the same state */
    const bool area = rd__pass_area_scan_begin(f, keep);
    const bool cut = rd__pass_cut_scan_begin(f, keep);
    /* and the glow's chain, whose mask the reduction may compute
     * (rd_glow_fold.c: WORK2's fill, mask and reduction and nothing else
     * touching WORK2; the passes' area, cut and plan read its sprites as
     * drawn, which only keeps more) */
    const bool glow = rd__glow_fold_scan_begin(f);
    /* and the glow's light plan (rd_glow_light.c: which of the chain is
     * drawn; the area, cut and plan read its commands as drawn, which only
     * keeps more) */
    const bool light = rd__glow_light_scan_begin(f);
    /* and the lamps' writes into WORK2 for the lamps' pass area
     * (rd_lamps.c: read after the light plan's verdict) */
    rd__lamps_scan_begin(light ? f : NULL);
    /* and DATE's passes without the depth (rd_date_cut.c: the runs a DATE
     * snapshot opens whose draws never touch the depth) */
    const bool dateCut = rd__date_cut_scan_begin(f);
    /* and the shadows' sources and composites (rd_shadow_box.c) */
    const bool box = rd__shadow_box_scan_begin(f);
    rd__adrop_scan_begin(f); /* the composites' alpha passes (rd_alpha_drop.c) */
    rd__zc_scan_begin(f);    /* lists 4-6's zero work (rd_zero_cut.c) */
    rd__sadd_scan_begin(f);  /* and their additive sheets within 2 levels (rd_sheet_add.c) */
    /* and a shadow window with no volume (rd_no_volume.c: after the box's
     * roles, which it reads) */
    rd__no_volume_scan_begin(f, keep);
    /* and the fog's depth: where its copy may be taken (rd_fog_early.c) */
    rd__fog_early_scan_begin(f);
    rd__tail_depth_scan_begin(f); /* the last step's dead depth (rd_tail_depth.c) */
    s_plan.n = s_plan.nUndef = 0;
    s_plan.full = false;
    s_plan.anyTouch = 0;
    s_plan.anyList = -1;
    s_plan.fullPasses = 0;
    g_rdStoreOrd = 0;
    s_plan.mode = !g_rd.profile.storePlan ? 0 : g_rd.profile.storeAll ? 2 : 1;
    if (g_rdWin.first) {
        s_plan.mode = 0; /* a pass window reads targets mid-frame */
    }
    const char *poison = getenv("ICO_RD_STORE_POISON");
    s_plan.poison = poison && strcmp(poison, "1") == 0;
    g_rdPerf.storePlanMode = s_plan.mode;
    s_plan.scanFrame = f->number;
    const bool plan = s_plan.mode != 0;
    if (!plan && !area && !cut && !glow && !light && !dateCut && !box) {
        return;
    }
    const bool fxDepth = plan && rd__effects_depth_wanted();
    if (plan) {
        /* the present reads SCENE's depth, or the upscale point does after
         * the lists (rd_upscale.h: the temporal upscaler's depth input) */
        s_plan.effects = fxDepth                  ? RD_STORE_WHY_EFFECTS
                         : rd__upscale_point_on() ? RD_STORE_WHY_UPSCALE
                                                  : RD_STORE_WHY_NONE;
    }
    if (plan && g_rd.settings.effectsDepth) {
        /* once a run each way: the setting is on by default, and reads
         * nothing without an effects program */
        static bool s_saidOn, s_saidOff;
        bool *said = fxDepth ? &s_saidOn : &s_saidOff;
        if (!*said) {
            *said = true;
            rd__log(fxDepth
                        ? "store plan: the present reads SCENE's depth for an effects program "
                          "([video] effects_depth): its stores are kept"
                        : "store plan: [video] effects_depth is on but no effects program reads "
                          "it: SCENE's depth stores are planned");
        }
    }
    RdStateBlock st = f->startState;
    uint32_t ord = 0;
    s_plan.lateTarget = 0;
    /* rd__crack_fill_place's, as the walk's, and the late pass's hold: the
     * fill's read where the walk may draw it at the latest */
    RdLateScan late;
    rd__late_pass_scan_begin(&late);
    bool noFog = plan && rd__crack_nofog_wanted(); /* armed at the start of list 7 */
    int l = rd__first_list(keep);
    for (; l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++, ord++) {
            const RdCmd *c = &list->cmds[i];
            if (noFog && l >= RD_CRACK_LATE_LIST) {
                s_plan.lateTarget = RD_TARGET_SCENE + 1u; /* as the walk (rd_crack_nofog.h) */
                noFog = false;
            }
            if (plan && l >= RD_CRACK_LATE_LIST && s_plan.lateTarget &&
                rd__late_pass_scan(&late, f, c, &st, ord, l, i)) {
                planLate(ord, l, i); /* the fill before command ord, or in its pass */
            }
            const bool state = rd__apply_state(&st, c);
            if (area) {
                rd__pass_area_scan_cmd(f, c, &st, state, ord);
            }
            if (cut) {
                rd__pass_cut_scan_cmd(c, &st, state, ord);
            }
            if (glow) {
                rd__glow_fold_scan_cmd(f, c, &st, state, ord);
            }
            if (light) {
                rd__glow_light_scan_cmd(f, c, &st, state, ord);
                rd__lamps_scan_cmd(f, c, &st, state, ord);
            }
            /* the box's roles first: one DATE set-up for the composites
             * (rd_date_one.c, from the box scan) marks the composites whose
             * snapshot is shared, which the DATE cut's runs read */
            if (box) {
                rd__shadow_box_scan_cmd(f, c, &st, state, ord);
            }
            /* after the box's roles, which name the composites */
            rd__adrop_scan_cmd(f, c, &st, state, ord);
            rd__zc_scan_cmd(f, c, &st, state, ord,
                            l); /* the same rule, lists 4-6's (rd_zero_cut.c) */
            rd__sadd_scan_cmd(f, c, &st, state, ord, l); /* the same rule (rd_sheet_add.c) */
            if (dateCut) {
                rd__date_cut_scan_cmd(c, &st, state, ord);
            }
            rd__no_volume_scan_cmd(f, c, &st, state, ord);
            rd__fog_early_scan_cmd(c, &st, state, ord, l);
            rd__tail_depth_scan_cmd(c, &st, state, ord, l);
            if (state || !plan) {
                continue;
            }
            rd__shadow_merge_scan_cmd(c, &st); /* the count targets' clear (rd_shadow_merge.c) */
            s_plan.curType = c->type;
            s_plan.curPost = c->type == RDC_POST_STUB ? c->b[0] : 0;
            s_plan.curList = (int8_t)l;
            s_plan.curCmd = i;
            switch (c->type) {
            case RDC_NOP:
                if (rd__vis_culled(f, l, i)) {
                    planCulledRead(&st, ord, l); /* a scene draw rd_vis.c skipped */
                }
                break;
            case RDC_OVERLAY_TEXT:
            case RDC_COPY:
            case RDC_EXACT_BLEND:
            case RDC_WORLD_PRIMS: /* not replayed */
                break;
            case RDC_CLEAR: {
                PlanDepth *p = c->b[4] ? planDepth(c->u[0], true) : NULL;
                if (p && p->firstClear == PLAN_NONE) {
                    p->firstClear = ord;
                }
                if (p && p->frameClear == PLAN_NONE) {
                    p->frameClear = ord;
                }
                break;
            }
            case RDC_SHADOW_RESET:
                rd__shadow_merge_scan_reset(&st, ord); /* rd_shadow_merge.c */
                planTouch(st.depth, ord, l, true);
                break;
            case RDC_SHADOW_STRIP:
            case RDC_SHADOW_RESOLVE:
                planTouch(st.depth, ord, l, true);
                break;
            case RDC_POST_STUB:
                if (c->b[0] == RD_POST_FOG) {
                    planTouch(st.depth, ord, l, true);
                    planTouch(st.color, ord, l, true);
                    const RdTexRec *tv = rd__tex_rec(st.tex);
                    if (tv && tv->kind == RD_TEXKIND_TARGET && tv->view == RD_VIEW_DEPTH) {
                        planTouch(tv->target, ord, l, true);
                    }
                    if (rd__crack_fill_may(&st)) {
                        s_plan.lateTarget = st.color; /* SCENE: read again at list 7 */
                    }
                    break;
                }
                planPost(&st, c->b[0], ord, l); /* a post sprite: a draw */
                break;
            case RDC_SCREEN:
                if (!rd__fades_fold_skip(ord)) {
                    planDraw(&st, ord, l); /* a folded sprite is not drawn */
                }
                break;
            case RDC_MESH:
            case RDC_SKINNED:
            case RDC_GRID:
            case RDC_PARTICLES:
                planDraw(&st, ord, l);
                break;
            default:
                s_plan.anyTouch = ord + 1u; /* unknown: every depth */
                s_plan.anyType = c->type;
                s_plan.anyList = (int8_t)l;
                s_plan.anyCmd = i;
                break;
            }
        }
    }
    if (noFog) {
        s_plan.lateTarget = RD_TARGET_SCENE + 1u; /* nothing from list 7 on: the walk's end */
    }
    if (plan && s_plan.lateTarget && !late.held) {
        planLate(ord, l - 1, 0); /* held to the walk's end (rd__crack_fill_late) */
    }
    if (area) {
        rd__pass_area_scan_end(ord);
    }
    if (cut) {
        rd__pass_cut_scan_end(ord);
    }
    if (light) {
        rd__glow_light_scan_end(); /* the plan (rd_glow_light.c), before the fold's verdict */
    }
    rd__lamps_scan_end(); /* the lamps' pass area by the plan (rd_lamps.c) */
    uint32_t lateOrd = 0, lateI = 0;
    int lateL = 0;
    if (plan && s_plan.lateTarget &&
        rd__late_pass_scan_end(&late, ord, l - 1, &lateOrd, &lateL, &lateI)) {
        planLateAfter(lateOrd, lateL, lateI); /* the late pass's place, by the glow's plan */
    }
    if (glow) {
        rd__glow_fold_scan_end(); /* the verdict (rd_glow_fold.c) */
    }
    if (dateCut) {
        rd__date_cut_scan_end(ord); /* the replay's end closes the open run */
    }
    if (box) {
        rd__shadow_box_scan_end();
    }
    rd__adrop_scan_end();
    rd__zc_scan_end();
    rd__sadd_scan_end();
    rd__no_volume_scan_end();
    if (!plan) {
        (void)rd__tail_depth_scan_end(0, false, 0u, 0u, 0u, false); /* no plan: said */
        return;
    }
    rd__shadow_merge_scan_end();
    /* a depth read before its clear reads what the replay before left: kept
     * from now on (said for the first 4 a run).  A target new this replay
     * (rd__clear_new_targets clears it before the walk) holds no replay's
     * work: a read before the frame's own clear reads that clear, not a
     * carried depth (said for the first 8 a run, then every 100th) */
    static int s_carriedLogged;
    static uint32_t s_freshSeen;
    for (uint32_t i = 0; i < s_plan.n; i++) {
        PlanDepth *p = &s_plan.d[i];
        if (p->fresh && p->firstRead != PLAN_NONE &&
            (p->frameClear == PLAN_NONE || p->firstRead < p->frameClear)) {
            s_freshSeen++;
            if (s_freshSeen <= 8u || s_freshSeen % 100u == 0u) {
                rd__log("store plan: %s's depth is read in list %d before a clear in frame %u, "
                        "the target new this replay: not a carried read (%u so far)",
                        rd__target_name(p->target), p->firstList, f->number, s_freshSeen);
            }
        }
        const bool carried = p->firstRead != PLAN_NONE &&
                             (p->firstClear == PLAN_NONE || p->firstRead < p->firstClear);
        if (!carried || planHas(s_plan.keep, s_plan.nKeep, p->tex)) {
            continue;
        }
        planKeep(p->tex, p->target, f->number);
        p->last = PLAN_AFTER;
        p->lastKept = PLAN_AFTER;
        p->why = RD_STORE_WHY_KEEP;
        if (s_carriedLogged < 4) {
            s_carriedLogged++;
            const bool was = planHas(s_plan.prevDropped, s_plan.nPrevDropped, p->tex);
            rd__log("store plan: %s's depth is read in list %d before this replay clears it "
                    "(frame %u%s): its stores are kept from now on%s",
                    rd__target_name(p->target), p->firstList, f->number,
                    keep ? ", a keep frame" : "",
                    was ? " (the replay before had dropped its last store: this picture may "
                          "show a depth left undefined)"
                        : "");
        }
    }
    {
        /* the last step's dead Z writes (rd_tail_depth.c): from SCENE depth's
         * last kept touch on, the walk leaves a screen draw's write under Z
         * ALWAYS out, so those writes are no touch here; the passes begun
         * at or after the dead point load and store no depth */
        PlanDepth *p = planDepth(rd_target(RD_TARGET_SCENE).id, false);
        const bool after = p && (p->last == PLAN_AFTER || p->lastKept == PLAN_AFTER);
        const uint32_t back = rd__tail_depth_scan_end(s_plan.mode, p != NULL, p ? p->last : 0u,
                                                      p ? p->lastKept : 0u, s_plan.anyTouch, after);
        if (p && !after && back != UINT32_MAX && back < p->last) {
            p->last = back;
        }
    }
    planKeepNote();
}

void rd__store_plan_pass(const RdTargetRec *d, uint32_t did, RhiLoadOp *depthLoad,
                         RhiLoadOp *stencilLoad, RhiStoreOp *depthStore, RhiStoreOp *stencilStore,
                         float *clearDepth, uint8_t *clearStencil)
{
    g_rdPerf.storePasses++;
    if (!d) {
        return;
    }
    g_rdPerf.storeDepthPasses++;
    if (s_plan.mode == 0 || rd__lamps_own_depth(did) || rd__sheet_half_keeps_depth(did)) {
        /* WORK2's own depth under the lamps' LOWRES: not in the scan, kept;
         * the sheets target's, and SCENE's while its sheets may be reduced
         * (rd_sheet_half.h: the reduced depth reads it mid-pass) */
        return;
    }
    PlanDepth *p = planDepth(did, true);
    if (!p) {
        s_plan.fullPasses++;
        return; /* the plan is full: kept */
    }
    const uint32_t tex = d->depth.id;
    const bool live = rd__stencil_live(rd__replay_stencil(), tex);
    const bool drop =
        s_plan.mode == 2 || (!live && p->last <= g_rdStoreOrd && s_plan.anyTouch <= g_rdStoreOrd);
    const RhiLoadOp dl = *depthLoad, sl = *stencilLoad;
    p->dropped = drop;
    p->passes++;
    if (p->lastIn <= g_rdStoreOrd) {
        /* begun after the depth's last touch in the frame: dropped, or kept
         * by the first of these that holds (the drop's own order) */
        p->afterPasses++;
        if (!drop && p->afterWhy == RD_STORE_WHY_NONE) {
            p->afterWhy = live                     ? RD_STORE_WHY_STENCIL
                          : p->last > g_rdStoreOrd ? p->why
                                                   : RD_STORE_WHY_ANY;
        }
    }
    if (drop) {
        *depthStore = RHI_STORE_DONT_CARE;
        *stencilStore = RHI_STORE_DONT_CARE;
        g_rdPerf.storeDepthDropped++;
        if (s_plan.mode == 1) {
            /* nothing in the pass reads it either */
            *depthLoad = dl == RHI_LOAD_LOAD ? RHI_LOAD_DONT_CARE : dl;
            *stencilLoad = sl == RHI_LOAD_LOAD ? RHI_LOAD_DONT_CARE : sl;
        }
    } else if (s_plan.mode == 1 && !(p->late && g_rdStoreOrd < p->late) &&
               rd__last_store_drop(did, p->last, dl, live, s_plan.anyTouch)) {
        /* the pass holding the last touch, kept open to its end by the walk
         * (rd_pass_cut.c): loaded, not stored */
        p->dropped = true;
        *depthStore = RHI_STORE_DONT_CARE;
        *stencilStore = RHI_STORE_DONT_CARE;
        g_rdPerf.storeDepthDropped++;
    }
    if (!s_plan.poison) {
        return;
    }
    /* the tests' garbage where the plan left the depth undefined */
    const bool undef = planHas(s_plan.undef, s_plan.nUndef, tex);
    if (*depthLoad == RHI_LOAD_DONT_CARE && dl == RHI_LOAD_LOAD) {
        *depthLoad = RHI_LOAD_CLEAR;
        *clearDepth = 0.5f;
    } else if (*depthLoad == RHI_LOAD_LOAD && undef) {
        *depthLoad = RHI_LOAD_CLEAR;
        *clearDepth = 0.5f;
    }
    if ((*stencilLoad == RHI_LOAD_DONT_CARE && sl == RHI_LOAD_LOAD) ||
        (*stencilLoad == RHI_LOAD_LOAD && undef)) {
        *stencilLoad = RHI_LOAD_CLEAR;
        *clearStencil = 0x5A;
    }
    if (*depthStore == RHI_STORE_DONT_CARE) {
        planAdd(s_plan.undef, &s_plan.nUndef, tex);
    } else {
        planDel(s_plan.undef, &s_plan.nUndef, tex);
    }
}

const char *rd__store_why_text(int why)
{
    switch (why) {
    case RD_STORE_WHY_EFFECTS:
        return "kept for an effects program ([video] effects_depth)";
    case RD_STORE_WHY_KEEP:
        return "keep (a read before the clear or a readback)";
    case RD_STORE_WHY_STENCIL:
        return "stencil live (a shadow window open on it)";
    case RD_STORE_WHY_ANY:
        return "anyTouch (a command the plan does not know)";
    case RD_STORE_WHY_LAST:
        return "last touch in the last pass";
    case RD_STORE_WHY_FULL:
        return "more depths than the plan holds";
    case RD_STORE_WHY_UPSCALE:
        return "kept for the upscale point after the lists";
    default:
        return "none";
    }
}

/* a command type's words for the line */
static const char *cmdWords(uint8_t type, uint8_t post)
{
    switch (type) {
    case RDC_SCREEN:
        return "a screen draw";
    case RDC_MESH:
        return "a mesh draw";
    case RDC_SKINNED:
        return "a skinned mesh draw";
    case RDC_GRID:
        return "a grid draw";
    case RDC_PARTICLES:
        return "a particle draw";
    case RDC_SHADOW_RESET:
        return "the shadow reset";
    case RDC_SHADOW_STRIP:
        return "a shadow volume";
    case RDC_SHADOW_RESOLVE:
        return "the shadow resolve";
    case RDC_POST_STUB:
        return post == RD_POST_FOG      ? "the fog"
               : post == PLAN_POST_FILL ? "the crack fill"
                                        : "a post sprite";
    default:
        return "a command";
    }
}

/* a planned replay with a depth bound that dropped no store: why, in the
 * record (the 10 s line) and in the log (the first 8, then every 100th),
 * for SCENE's depth where the replay has it, else the first with a pass */
static void planNothingDropped(void)
{
    g_rdPerf.storeWhy = RD_STORE_WHY_NONE;
    if (s_plan.mode != 1 || g_rdPerf.storeDepthDropped != 0 || g_rdPerf.storeDepthPasses == 0) {
        return;
    }
    const PlanDepth *p = NULL;
    for (uint32_t i = 0; i < s_plan.n; i++) {
        const PlanDepth *q = &s_plan.d[i];
        if (q->passes && (!p || q->target == RD_TARGET_SCENE + 1u)) {
            p = q;
            if (q->target == RD_TARGET_SCENE + 1u) {
                break;
            }
        }
    }
    /* no pass begun after the last touch in the frame: where the depth is
     * read after the replay (an effects program, the upscale point, a keep)
     * that reader kept the last touch's pass's store, not the order (list 11
     * drawn without SCENE's depth while it is read after, rd_tail_depth.c,
     * leaves no pass after the touch to carry the reason) */
    const uint8_t why = !p               ? RD_STORE_WHY_FULL
                        : p->afterPasses ? (p->afterWhy ? p->afterWhy : RD_STORE_WHY_ANY)
                        : p->last == PLAN_AFTER && p->why ? p->why
                                                          : RD_STORE_WHY_LAST;
    g_rdPerf.storeWhy = why;
    static uint32_t s_seen;
    s_seen++;
    if (s_seen > 8u && s_seen % 100u != 0u) {
        return;
    }
    if (!p) {
        rd__log("store plan: nothing dropped (frame %u): %u passes with a depth the plan does not "
                "hold: %s (%u so far)",
                s_plan.scanFrame, s_plan.fullPasses, rd__store_why_text(why), s_seen);
        return;
    }
    char touch[96];
    if (p->lastIn) {
        snprintf(touch, sizeof(touch), "last touched by %s in list %d at command %u",
                 cmdWords(p->lastType, p->lastPost), p->lastList, p->lastCmd);
    } else {
        snprintf(touch, sizeof(touch), "not touched in the frame");
    }
    char reason[160];
    if (why == RD_STORE_WHY_ANY && s_plan.anyTouch) {
        snprintf(reason, sizeof(reason), "anyTouch from command type %u in list %d at command %u",
                 (unsigned)s_plan.anyType, s_plan.anyList, s_plan.anyCmd);
    } else if (why == RD_STORE_WHY_KEEP && rd__store_plan_kept(p->target)) {
        uint32_t frame = 0;
        for (uint32_t j = 0; j < s_plan.nKeep; j++) {
            if (s_plan.keep[j] == p->tex) {
                frame = s_plan.keepFrame[j];
            }
        }
        snprintf(reason, sizeof(reason), "%s since frame %u", rd__store_why_text(why), frame);
    } else {
        snprintf(reason, sizeof(reason), "%s", rd__store_why_text(why));
    }
    rd__log("store plan: nothing dropped (frame %u): %s's depth %s; %u passes began after it with "
            "the depth bound (%u in all): %s (%u so far)",
            s_plan.scanFrame, rd__target_name(p->target), touch, p->afterPasses, p->passes, reason,
            s_seen);
}

/* The shadow count's colour between its reset and its resolve
 * (WORK_BUFFERS.md "The shadow count's colour").  The volumes write only the
 * stencil (rd__shadow_volume_key: colour mask 0), and the count target's
 * colour from its reset on is the resolve's: the seven draws' pass clears
 * it at its load (doShadowResolve), the one draw at scale 1 writes every
 * texel (rd_shadow_one.c, its load DONT_CARE), and above 1x the one draw
 * leaves it undrawn and every read of it as a texture until the next reset
 * takes the reduced count instead (resolveTexture, s_shadowRedFor; Shadow.c
 * is its one user: the reset, the volumes, the resolve and the chain's
 * level 0).  So nothing reads what a pass in the window loads or stores of
 * it: on a tile-based GPU its 2364x1080 colour (10 MB) is read into the
 * tiles and written back for nothing at each such pass. */
void rd__store_plan_count_color(const RdTargetRec *c, RhiColorAttachment *a)
{
    if (s_plan.mode == 0 || !c || c->named || a->load != RHI_LOAD_LOAD) {
        return;
    }
    a->load = RHI_LOAD_DONT_CARE;
    a->store = RHI_STORE_DONT_CARE;
    g_rdPerf.storeColorDropped++;
    g_rdPerf.shadowColorDropped++;
    g_rdPerf.shadowColorW = (uint16_t)c->tw;
    g_rdPerf.shadowColorH = (uint16_t)c->th;
    static bool s_said;
    if (!s_said) {
        s_said = true;
        rd__log("store plan: the shadow count's colour (%ux%u, %.1f MB) is neither loaded nor "
                "stored while the count is made (the volumes write only the stencil; the "
                "resolve writes the colour, or the reduced count stands for it above 1x); "
                "reported once",
                c->tw, c->th, (double)c->tw * c->th * 4.0 / 1048576.0);
    }
    if (s_plan.poison) {
        /* the tests' garbage where the colour is left undefined */
        a->load = RHI_LOAD_CLEAR;
        a->clear[0] = a->clear[1] = a->clear[2] = a->clear[3] = 90.0f / 255.0f; /* 0x5A */
    }
}

void rd__store_plan_end(void)
{
    rd__fades_fold_end();        /* a fold no reduction took (rd_fades_fold.c) */
    rd__soft_fold_end();         /* the softening's likewise (rd_soft_fold.c) */
    rd__glow_fold_end();         /* the glow's likewise (rd_glow_fold.c) */
    rd__last_store_replay_end(); /* why a last touch's pass kept its store (rd_pass_cut.c) */
    rd__date_cut_end();          /* no run outside the walk (rd_date_cut.c) */
    rd__shadow_count_end();      /* the count's guard (rd_shadow_one.c) */
    planNothingDropped();
    s_plan.nPrevDropped = 0;
    for (uint32_t i = 0; i < s_plan.n; i++) {
        if (s_plan.d[i].dropped) {
            planAdd(s_plan.prevDropped, &s_plan.nPrevDropped, s_plan.d[i].tex);
        }
    }
    s_plan.mode = 0;
    s_plan.n = s_plan.nUndef = 0;
}

bool rd__store_plan_kept(uint32_t target)
{
    const RdTargetRec *t = rd__target_rec(target);
    return t && t->depth.id && planHas(s_plan.keep, s_plan.nKeep, t->depth.id);
}

void rd__store_plan_readback(uint32_t target)
{
    const RdTargetRec *t = rd__target_rec(target);
    if (!g_rd.profile.storePlan || !t || !t->depth.id ||
        planHas(s_plan.keep, s_plan.nKeep, t->depth.id)) {
        return;
    }
    /* this read sees what the last replay left: where the device keeps the
     * contents (lavapipe does) whatever the plan dropped */
    planKeep(t->depth.id, target, s_plan.scanFrame);
    rd__log("store plan: %s's depth is read back: its stores are kept from now on",
            rd__target_name(target));
}
