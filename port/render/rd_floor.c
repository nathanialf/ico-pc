/* rd_floor.c: the rc bench's floor rows (rd_floor.h says what and why). */
#include "rd_floor.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/bench_plan.h" /* ICO_BENCH_FLOOR_* */
#include "../rhi/rhi_native.h"      /* rhi_bench_draw_gate */
#include "rd_bench.h"
#include "rd_bench_skip.h"
#include "rd_cost_split.h" /* rd__cost_split_lost */
#include "rd_mesh.h"
#include "rd_replay.h"
#include "rd_soft_fold.h"
#include "rd_vis.h"

/* what a row draws (the account's rows, k_rows) */
enum {
    FL_DROP_NONE = 0,
    FL_DROP_L0,
    FL_DROP_L02,
    FL_DROP_L02_RED,
    FL_DROP_ALL,
    FL_DROP_L1,
    FL_DROP_L2
};

enum {
    FL_ST_NONE = 0,
    FL_ST_UNTEX,
    FL_ST_DEPTH,
    FL_ST_SCISSOR,
    FL_ST_NOZW,
    FL_ST_NOZ,
    FL_ST_RED_NEAREST
};

enum { FL_X_NONE = 0, FL_X_COLOR, FL_X_ALL };

typedef struct FlRow {
    int place;              /* ICO_BENCH_FLOOR_* */
    const char *name;       /* under 96 bytes: RdBenchVariant.name */
    uint8_t skipFrom;       /* the first list whose actions are passed over (RD_LIST_COUNT: none);
                           the reduction's sprites never */
    uint8_t skipAll;        /* every action of every list passed over, the reduction's too */
    uint8_t crackOff;       /* the crack fill off */
    uint8_t foldOff;        /* the softening not folded into the reduction */
    uint8_t drop;           /* FL_DROP_* */
    uint8_t st;             /* FL_ST_* */
    uint8_t extra;          /* FL_X_* */
    uint8_t area;           /* the pass area widened */
    uint8_t exact;          /* its picture must be the baseline's */
    uint8_t noCopy;         /* SCENE's depth not copied: the copy the replay before took read again
                         (rd_core.c rd__depth_copy_take, rd__depth_copy_floor_skip) */
    uint8_t formLo, formHi; /* the lists the state form (st) is forced on, formLo .. formHi
                               (0 and 0, the rows that leave them out: list 0 alone) */
} FlRow;

#define NO_SKIP RD_LIST_COUNT

static const FlRow k_rows[] = {
    {ICO_BENCH_FLOOR_A,
     "floor A: lists 0-2, the reduction and the present; the rest passed over (priced)", 3, 0, 1, 1,
     FL_DROP_NONE, FL_ST_NONE, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_B0, "floor A less list 0's draws, its passes kept (priced)", 3, 0, 1, 1,
     FL_DROP_L0, FL_ST_NONE, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_B, "floor B: A less the draws of lists 0-2, their passes kept (priced)", 3, 0,
     1, 1, FL_DROP_L02, FL_ST_NONE, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_C, "floor C: B less the reduction's draws, DISPLAY's pass kept (priced)", 3, 0,
     1, 1, FL_DROP_L02_RED, FL_ST_NONE, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_L3, "floor A with list 3, the shadows (priced)", 4, 0, 1, 1, FL_DROP_NONE,
     FL_ST_NONE, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_L6, "floor A with lists 3-6, the shadows and the fog (priced)", 7, 0, 1, 1,
     FL_DROP_NONE, FL_ST_NONE, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_CRACK, "floor A with lists 3-6 and the crack fill (priced)", 7, 0, 0, 1,
     FL_DROP_NONE, FL_ST_NONE, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_L7,
     "floor A with lists 3-7 and the crack fill: + the glow, the motion blur (priced)", 8, 0, 0, 1,
     FL_DROP_NONE, FL_ST_NONE, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_L9, "floor A with lists 3-9 and the crack fill: + the aura (priced)", 10, 0, 0,
     1, FL_DROP_NONE, FL_ST_NONE, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_L10,
     "floor A with lists 3-10, the crack fill and the softening's fold (priced)", 11, 0, 0, 0,
     FL_DROP_NONE, FL_ST_NONE, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_D,
     "floor D: every list's draws left out, every pass kept, the present (priced)", NO_SKIP, 0, 0,
     0, FL_DROP_ALL, FL_ST_NONE, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_E,
     "floor E: every list's actions passed over, no pass of theirs; the present (priced)", NO_SKIP,
     1, 0, 0, FL_DROP_NONE, FL_ST_NONE, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_A_UNTEX,
     "floor A, list 0 untextured: no texture, alpha test or blending (priced)", 3, 0, 1, 1,
     FL_DROP_NONE, FL_ST_UNTEX, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_A_DEPTH, "floor A, list 0 depth-only: its colour writes masked (priced)", 3, 0,
     1, 1, FL_DROP_NONE, FL_ST_DEPTH, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_UNTEX, "floor: list 0 untextured: no texture, alpha test or blending (priced)",
     NO_SKIP, 0, 0, 0, FL_DROP_NONE, FL_ST_UNTEX, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_DEPTH, "floor: list 0 depth-only: its colour writes masked (priced)", NO_SKIP,
     0, 0, 0, FL_DROP_NONE, FL_ST_DEPTH, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_X_COLOR,
     "floor: one pass more loading and storing SCENE's colour, nothing drawn", NO_SKIP, 0, 0, 0,
     FL_DROP_NONE, FL_ST_NONE, FL_X_COLOR, 0, 1, 0, 0, 0},
    {ICO_BENCH_FLOOR_X_ALL,
     "floor: one pass more loading and storing SCENE's colour, depth and stencil", NO_SKIP, 0, 0, 0,
     FL_DROP_NONE, FL_ST_NONE, FL_X_ALL, 0, 1, 0, 0, 0},
    {ICO_BENCH_FLOOR_AREA,
     "floor: SCENE's passes over their draws' boxes, meshes and DATE draws too (priced)", NO_SKIP,
     0, 0, 0, FL_DROP_NONE, FL_ST_NONE, FL_X_NONE, 1, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_X_COPY,
     "floor: SCENE's depth not copied for the fog, the copy the replay before took read (priced)",
     NO_SKIP, 0, 0, 0, FL_DROP_NONE, FL_ST_NONE, FL_X_NONE, 0, 0, 1, 0, 0},
    {ICO_BENCH_FLOOR_A_SCISSOR,
     "floor A, list 0 under a one-pixel scissor: its vertices and draws, no pixel (priced)", 3, 0,
     1, 1, FL_DROP_NONE, FL_ST_SCISSOR, FL_X_NONE, 0, 0, 0, 0, 0},
    /* what a world fragment costs beyond a stencil sample (docs/port/RENDER_PERF_2.md, "List 0's
       raster and depth cost"): its Z write, then its depth test too */
    {ICO_BENCH_FLOOR_A_NOZW,
     "floor A, list 0 without its Z write, its depth test kept (priced: the picture changes)", 3, 0,
     1, 1, FL_DROP_NONE, FL_ST_NOZW, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_A_NOZ,
     "floor A, list 0 with neither depth test nor Z write: every fragment shaded (priced)", 3, 0, 1,
     1, FL_DROP_NONE, FL_ST_NOZ, FL_X_NONE, 0, 0, 0, 0, 0},
    /* a bound on the reduction's read: its texture by one nearest tap */
    {ICO_BENCH_FLOOR_RED_NEAREST,
     "floor: the reduction's texture read by one nearest tap (a bound, priced: the picture "
     "changes)",
     NO_SKIP, 0, 0, 0, FL_DROP_NONE, FL_ST_RED_NEAREST, FL_X_NONE, 0, 0, 0, 0, 0},
    /* lists 1 and 2 (the characters' and the scenery's blended draws after the opaque world):
       which of the two, and whether their pixels, their texture and blending, or their depth
       work cost (docs/port/ANDROID_DIAGNOSTICS_BENCH.md, "Lists 1 and 2") */
    {ICO_BENCH_FLOOR_B1, "floor A less list 1's draws, its passes kept (priced)", 3, 0, 1, 1,
     FL_DROP_L1, FL_ST_NONE, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_B2, "floor A less list 2's draws, its passes kept (priced)", 3, 0, 1, 1,
     FL_DROP_L2, FL_ST_NONE, FL_X_NONE, 0, 0, 0, 0, 0},
    {ICO_BENCH_FLOOR_A1_SCISSOR,
     "floor A, list 1 under a one-pixel scissor: its vertices and draws, no pixel (priced)", 3, 0,
     1, 1, FL_DROP_NONE, FL_ST_SCISSOR, FL_X_NONE, 0, 0, 0, 1, 1},
    {ICO_BENCH_FLOOR_A2_SCISSOR,
     "floor A, list 2 under a one-pixel scissor: its vertices and draws, no pixel (priced)", 3, 0,
     1, 1, FL_DROP_NONE, FL_ST_SCISSOR, FL_X_NONE, 0, 0, 0, 2, 2},
    {ICO_BENCH_FLOOR_A1_UNTEX,
     "floor A, list 1 untextured: no texture, alpha test or blending (priced)", 3, 0, 1, 1,
     FL_DROP_NONE, FL_ST_UNTEX, FL_X_NONE, 0, 0, 0, 1, 1},
    {ICO_BENCH_FLOOR_A2_UNTEX,
     "floor A, list 2 untextured: no texture, alpha test or blending (priced)", 3, 0, 1, 1,
     FL_DROP_NONE, FL_ST_UNTEX, FL_X_NONE, 0, 0, 0, 2, 2},
    {ICO_BENCH_FLOOR_A12_NOZ,
     "floor A, lists 1-2 with neither depth test nor Z write: every fragment shaded (priced)", 3, 0,
     1, 1, FL_DROP_NONE, FL_ST_NOZ, FL_X_NONE, 0, 0, 0, 1, 2},
    {ICO_BENCH_FLOOR_A12_NOZW,
     "floor A, lists 1-2 without their Z write, the test kept (priced: the picture changes)", 3, 0,
     1, 1, FL_DROP_NONE, FL_ST_NOZW, FL_X_NONE, 0, 0, 0, 1, 2},
};

#define KROWS ((int)(sizeof(k_rows) / sizeof(k_rows[0])))

_Static_assert(KROWS <= RD_FL_ROWS, "every floor row fits the bench's block (RD_FL_ROWS)");

static struct {
    int row[RD_FL_ROWS]; /* the plan: k_rows' index of row k */
    int nRows;
    int force; /* the plan's row in force, -1 none */
    const FlRow *r;
    /* the switches it changed, put back by rd__floor_force(-1) */
    bool crackSet, foldSet;
    /* the draws it leaves out: those of the lists in dropLists (bit l), by
       the list the walk is in (a VU merge's run is drawn at its list's end,
       after the ordinal moved on), and the commands' own (the reduction's):
       one byte a command, by its ordinal as the store plan counts it
       (rd_replay.c g_rdStoreOrd) */
    uint32_t dropLists;
    uint8_t *drop;
    uint32_t nDrop, capDrop;
    uint8_t dropLate; /* a draw past the lists' commands (the late crack fill, a deferred paste) */
    /* the walk (rd__floor_list .. rd__floor_walk_end) */
    bool walking;
    uint64_t dropped; /* draws left out this replay */
    /* the state forms: the form lists' own values of the fields the form
       changes (rows' formLo .. formHi, list 0 alone by default), given back
       at the first list past them */
    bool inL0; /* in a list the form is forced on */
    uint8_t texEnabled, ate, abe, colorMask, zwrite, ztst;
    uint32_t fbmsk;
    int32_t scissor[4];                  /* list 0's own scissor (SCISSOR_1, the target's reset) */
    uint32_t boxes;                      /* the area row's mesh boxes this replay */
    uint32_t copiesSkipped, copiesTaken; /* the copy row's this replay */
    bool said[RD_FL_ROWS]; /* each row's line said this frame (a plan says each anew) */
} s_fl = {.force = -1};

/* ------------------------------------------------------------ the plan */

static bool isReduction(const RdCmd *c)
{
    return c->type == RDC_POST_STUB && c->b[0] == RD_POST_REDUCTION;
}

/* an action the walk passes over in a pinned row (not a state command, not
   a NOP, not the overlay's text the present collects) */
static bool action(const RdCmd *c)
{
    return !rd__cmd_is_state(c->type) && c->type != RDC_NOP && c->type != RDC_OVERLAY_TEXT;
}

static bool hasReduction(const RdBenchFrame *b)
{
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        const RdCmd *cmds = b->orig[l] ? b->orig[l] : b->f.lists[l].cmds;
        for (uint32_t i = 0; cmds && i < b->f.lists[l].count; i++) {
            if (isReduction(&cmds[i])) {
                return true;
            }
        }
    }
    return false;
}

static bool anyActions(const RdBenchFrame *b, int from, int to)
{
    for (int l = from; l <= to && l < RD_LIST_COUNT; l++) {
        if (b->listActions[l]) {
            return true;
        }
    }
    return false;
}

static bool sceneRec(RdTargetRec **out)
{
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    *out = t;
    return t && t->color.id;
}

/* row (k_rows' index) applies to frame b */
static bool applies(const RdBenchFrame *b, int k, bool red)
{
    const FlRow *r = &k_rows[k];
    RdTargetRec *scene = NULL;
    switch (r->place) {
    case ICO_BENCH_FLOOR_A:
    case ICO_BENCH_FLOOR_B:
    case ICO_BENCH_FLOOR_C:
        return b->listActions[0] && red;
    case ICO_BENCH_FLOOR_B0:
        return b->listActions[0] && red && anyActions(b, 1, 2); /* else B's twin */
    case ICO_BENCH_FLOOR_L3:
        return b->listActions[0] && red && b->listActions[3];
    case ICO_BENCH_FLOOR_L6:
        return b->listActions[0] && red && anyActions(b, 4, 6);
    case ICO_BENCH_FLOOR_CRACK:
        /* the crack fill on, and the fog that arms it */
        return b->listActions[0] && red && b->classCount[RD_BENCH_C_FOG] != 0 &&
               (rd__crack_fill_bench_save() & 4u) != 0u &&
               g_rd.settings.preset == RD_PRESET_ENHANCED; /* (drawn under Enhanced alone) */
    case ICO_BENCH_FLOOR_L7:
        return b->listActions[0] && red && b->listActions[7];
    case ICO_BENCH_FLOOR_L9:
        return b->listActions[0] && red && anyActions(b, 8, 9);
    case ICO_BENCH_FLOOR_L10:
        return b->listActions[0] && red && b->listActions[10] && anyActions(b, 11, 12);
    case ICO_BENCH_FLOOR_D:
    case ICO_BENCH_FLOOR_E:
        return anyActions(b, 0, RD_LIST_COUNT - 1);
    case ICO_BENCH_FLOOR_A_UNTEX:
    case ICO_BENCH_FLOOR_A_DEPTH:
    case ICO_BENCH_FLOOR_A_SCISSOR:
    case ICO_BENCH_FLOOR_A_NOZW:
    case ICO_BENCH_FLOOR_A_NOZ:
        return b->listActions[0] && red;
    case ICO_BENCH_FLOOR_B1:
    case ICO_BENCH_FLOOR_A1_SCISSOR:
    case ICO_BENCH_FLOOR_A1_UNTEX:
        return b->listActions[0] && red && b->listActions[1];
    case ICO_BENCH_FLOOR_B2:
    case ICO_BENCH_FLOOR_A2_SCISSOR:
    case ICO_BENCH_FLOOR_A2_UNTEX:
        return b->listActions[0] && red && b->listActions[2];
    case ICO_BENCH_FLOOR_A12_NOZ:
    case ICO_BENCH_FLOOR_A12_NOZW:
        return b->listActions[0] && red && anyActions(b, 1, 2);
    case ICO_BENCH_FLOOR_RED_NEAREST:
        return red && b->classCount[RD_BENCH_C_REDUCTION] != 0;
    case ICO_BENCH_FLOOR_UNTEX:
    case ICO_BENCH_FLOOR_DEPTH:
        return b->listActions[0] != 0;
    case ICO_BENCH_FLOOR_X_COLOR:
        return sceneRec(&scene);
    case ICO_BENCH_FLOOR_X_ALL:
        return sceneRec(&scene) && scene->withDepth && scene->depth.id;
    case ICO_BENCH_FLOOR_AREA:
        return rd__pass_area_on() && b->listActions[0];
    case ICO_BENCH_FLOOR_X_COPY:
        /* a fog, whose depth read may take a copy (rd_fog_early.c, the copy
           path); the row's line says how many it left out */
        return b->classCount[RD_BENCH_C_FOG] != 0 && sceneRec(&scene) && scene->withDepth &&
               scene->depth.id;
    default:
        return false;
    }
}

int rd__floor_plan(const RdBenchFrame *b)
{
    static bool s_lostSaid;
    rd__floor_force(-1);
    s_fl.nRows = 0;
    if (!g_rd.hasDevice || !b) {
        return 0;
    }
    if (rd__cost_split_lost()) {
        if (!s_lostSaid) {
            s_lostSaid = true;
            rd__log("floor: no row offered (a start after a lost one: the loss ladder)");
        }
        return 0;
    }
    const bool red = hasReduction(b);
    for (int k = 0; k < KROWS && s_fl.nRows < RD_FL_ROWS; k++) {
        if (applies(b, k, red)) {
            s_fl.row[s_fl.nRows++] = k;
        }
    }
    memset(s_fl.said, 0, sizeof(s_fl.said));
    return s_fl.nRows;
}

static const FlRow *rowOf(int k)
{
    return k >= 0 && k < s_fl.nRows ? &k_rows[s_fl.row[k]] : NULL;
}

const char *rd__floor_name(int k)
{
    const FlRow *r = rowOf(k);
    return r ? r->name : "";
}

int rd__floor_place(int k)
{
    const FlRow *r = rowOf(k);
    return r ? r->place : ICO_BENCH_FLOOR_NONE;
}

bool rd__floor_exact(int k)
{
    const FlRow *r = rowOf(k);
    return r && r->exact;
}

bool rd__floor_removes(int k)
{
    const FlRow *r = rowOf(k);
    return r && r->extra == FL_X_NONE;
}

bool rd__floor_pinned(int k)
{
    const FlRow *r = rowOf(k);
    return r && (r->skipAll || r->skipFrom < NO_SKIP) && !r->crackOff && !r->foldOff &&
           r->drop == FL_DROP_NONE && r->st == FL_ST_NONE;
}

/* ------------------------------------------------------------ the switches */

static int drawGate(void);

void rd__floor_force(int k)
{
    /* the threads idle (the bench's apply): no walk reads any of this now */
    if (s_fl.crackSet) {
        rd__crack_fill_floor_off(false);
        s_fl.crackSet = false;
    }
    if (s_fl.foldSet) {
        rd__soft_fold_floor_off(false);
        s_fl.foldSet = false;
    }
    rhi_bench_draw_gate(NULL);
    s_fl.walking = s_fl.inL0 = false;
    s_fl.force = -1;
    s_fl.r = NULL;
    const FlRow *r = rowOf(k);
    if (!r) {
        return;
    }
    s_fl.force = k;
    s_fl.r = r;
    if (r->crackOff) {
        s_fl.crackSet = true;
        rd__crack_fill_floor_off(true);
    }
    if (r->foldOff && rd__soft_fold_on()) {
        s_fl.foldSet = true;
        rd__soft_fold_floor_off(true);
    }
}

/* the row's line, once a frame */
static void taken(const char *what)
{
    if (s_fl.force < 0 || s_fl.force >= RD_FL_ROWS || s_fl.said[s_fl.force] || !s_fl.r) {
        return;
    }
    s_fl.said[s_fl.force] = true;
    rd__log("floor: %s: %s (the rc bench's row; replay %u; reported once a frame)", s_fl.r->name,
            what, g_rd.replayCounter);
}

/* the lists whose draws the row leaves out (bit l); a clear command pends
   its clear as the next pass's load op (rd_replay.c doClear), no draw, so
   the passes keep their clears */
static uint32_t dropLists(const FlRow *r)
{
    switch (r->drop) {
    case FL_DROP_L0:
        return 1u;
    case FL_DROP_L1:
        return 2u;
    case FL_DROP_L2:
        return 4u;
    case FL_DROP_L02:
    case FL_DROP_L02_RED:
        return 7u;
    case FL_DROP_ALL:
        return (1u << RD_LIST_COUNT) - 1u;
    default:
        return 0u;
    }
}

bool rd__floor_apply(RdBenchFrame *b, uint32_t *n)
{
    *n = 0;
    s_fl.dropped = 0;
    s_fl.boxes = 0;
    const FlRow *r = s_fl.r;
    if (!r || !b) {
        return false;
    }
    /* the pinned part: the actions passed over at the walk, every scan's
       plan the baseline's (rd_bench_skip.h) */
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &b->f.lists[l];
        if (!list->count || !b->skip[l]) {
            rd__bench_skip_set(l, NULL, 0);
            continue;
        }
        memset(b->skip[l], 0, list->count);
        bool any = false;
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (action(c) && (r->skipAll || (l >= r->skipFrom && !isReduction(c)))) {
                b->skip[l][i] = 1;
                any = true;
                (*n)++;
            }
        }
        rd__bench_skip_set(l, any ? b->skip[l] : NULL, any ? list->count : 0u);
    }
    /* the draws left out at the RHI, by their command's ordinal */
    if (r->drop != FL_DROP_NONE) {
        uint32_t total = 0;
        for (int l = 0; l < RD_LIST_COUNT; l++) {
            total += b->f.lists[l].count;
        }
        if (total > s_fl.capDrop) {
            uint8_t *p = realloc(s_fl.drop, total ? total : 1u);
            if (!p) {
                return true; /* no memory: the row draws as the baseline (its line says none) */
            }
            s_fl.drop = p;
            s_fl.capDrop = total;
        }
        s_fl.dropLists = dropLists(r);
        uint32_t ord = 0;
        for (int l = 0; l < RD_LIST_COUNT; l++) {
            const RdCmdList *list = &b->f.lists[l];
            for (uint32_t i = 0; i < list->count; i++, ord++) {
                const RdCmd *c = &list->cmds[i];
                s_fl.drop[ord] = (uint8_t)(r->drop == FL_DROP_L02_RED && isReduction(c) ? 1 : 0);
                *n += action(c) && (s_fl.drop[ord] || ((s_fl.dropLists >> l) & 1u)) ? 1u : 0u;
            }
        }
        s_fl.nDrop = total;
        s_fl.dropLate = (uint8_t)(r->drop == FL_DROP_ALL ? 1 : 0);
        rhi_bench_draw_gate(drawGate);
    }
    return true;
}

/* ------------------------------------------------------------ the walk */

/* the RHI's draw gate (rhi_native.h): the list the walk is in
   (rd__replay_list: -1 past the lists, the late crack fill and a deferred
   paste), else the draw's command as the occlusion measure takes it
   (rd_occlusion.c: the screen run's opener, else the command replayed) */
static int drawGate(void)
{
    if (!s_fl.walking || !s_fl.r) {
        return 0;
    }
    const int l = rd__replay_list();
    int d;
    if (l < 0) {
        d = s_fl.dropLate;
    } else if ((s_fl.dropLists >> l) & 1u) {
        d = 1;
    } else {
        const uint32_t ord = g_rdDrawOwner ? g_rdDrawOwner - 1u : g_rdStoreOrd;
        d = ord < s_fl.nDrop ? s_fl.drop[ord] : 0;
    }
    if (d) {
        s_fl.dropped++;
    }
    return d;
}

/* the row's form forced onto st (in its form lists).  The scissor row: one
   GS pixel at the scissor's first corner inside the target (SCISSOR_1 is
   inclusive), so every draw of the list is recorded, bound and drawn as before, its
   vertices shaded and its triangles binned, and its pixels are the few of
   that one GS pixel (rd_replay.c bindDrawEx: the scissor clipped to the
   target, in texels; never empty, so no draw is passed over for it) */
static void form(RdStateBlock *st)
{
    if (s_fl.r->st == FL_ST_UNTEX) {
        st->ds.texEnabled = 0;
        st->ds.test.ate = 0;
        st->ds.abe = 0;
    } else if (s_fl.r->st == FL_ST_SCISSOR) {
        int32_t x = s_fl.scissor[0] > 0 ? s_fl.scissor[0] : 0;
        int32_t y = s_fl.scissor[1] > 0 ? s_fl.scissor[1] : 0;
        if (st->gsW && x > (int32_t)st->gsW - 1) {
            x = (int32_t)st->gsW - 1;
        }
        if (st->gsH && y > (int32_t)st->gsH - 1) {
            y = (int32_t)st->gsH - 1;
        }
        st->scissor[0] = st->scissor[2] = x;
        st->scissor[1] = st->scissor[3] = y;
    } else if (s_fl.r->st == FL_ST_NOZW) {
        st->ds.zwrite = RD_ZWRITE_OFF; /* the test as it was */
    } else if (s_fl.r->st == FL_ST_NOZ) {
        st->ds.zwrite = RD_ZWRITE_OFF;
        st->ds.test.ztst = RD_ZTST_ALWAYS; /* (zte 0 is drawn as ALWAYS: rd_state.h) */
    } else {
        st->ds.colorMask = 0;
        st->ds.fbmsk = 0xFFFFFFFFu;
    }
}

void rd__floor_list(int l, RdStateBlock *st)
{
    if (s_fl.force < 0) {
        return;
    }
    if (!s_fl.walking) {
        s_fl.walking = true;
        s_fl.dropped = 0; /* (the boxes were given by the scans before the walk) */
        s_fl.copiesSkipped = s_fl.copiesTaken = 0;
    }
    if (s_fl.r->st == FL_ST_NONE) {
        return;
    }
    if (s_fl.r->st == FL_ST_RED_NEAREST) {
        if (l == RD_LIST_COUNT - 1) {
            st->ds.magFilter = st->ds.minFilter = RD_FILTER_NEAREST; /* the reduction's list */
        }
        return;
    }
    const int lo = s_fl.r->formLo, hi = s_fl.r->formHi > lo ? s_fl.r->formHi : lo;
    if (l == lo) {
        s_fl.texEnabled = st->ds.texEnabled;
        s_fl.ate = st->ds.test.ate;
        s_fl.abe = st->ds.abe;
        s_fl.colorMask = st->ds.colorMask;
        s_fl.fbmsk = st->ds.fbmsk;
        s_fl.zwrite = st->ds.zwrite;
        s_fl.ztst = st->ds.test.ztst;
        memcpy(s_fl.scissor, st->scissor, sizeof(s_fl.scissor));
        s_fl.inL0 = true;
        form(st);
    } else if (s_fl.inL0 && l <= hi) {
        form(st); /* the next form list goes on from the last one's own state */
    } else if (s_fl.inL0) {
        /* the list past the form lists starts from their own state, as the GS leaves it */
        st->ds.texEnabled = s_fl.texEnabled;
        st->ds.test.ate = s_fl.ate;
        st->ds.abe = s_fl.abe;
        st->ds.colorMask = s_fl.colorMask;
        st->ds.fbmsk = s_fl.fbmsk;
        st->ds.zwrite = s_fl.zwrite;
        st->ds.test.ztst = s_fl.ztst;
        memcpy(st->scissor, s_fl.scissor, sizeof(s_fl.scissor));
        s_fl.inL0 = false;
    }
}

void rd__floor_state(int l, const RdCmd *c, RdStateBlock *st)
{
    if (s_fl.force >= 0 && s_fl.r->st == FL_ST_RED_NEAREST && l == RD_LIST_COUNT - 1 &&
        c->type == RDC_FILTER) {
        st->ds.magFilter = st->ds.minFilter = RD_FILTER_NEAREST;
        return;
    }
    if (s_fl.force < 0 || !s_fl.inL0 || l < s_fl.r->formLo) {
        return;
    }
    switch (c->type) {
    case RDC_TEXTURE:
    case RDC_TEXTURE_OFF:
        s_fl.texEnabled = st->ds.texEnabled;
        break;
    case RDC_TEST:
        s_fl.ate = st->ds.test.ate;
        s_fl.ztst = st->ds.test.ztst;
        break;
    case RDC_ZWRITE:
        s_fl.zwrite = st->ds.zwrite;
        break;
    case RDC_BLEND:
    case RDC_ABE:
        s_fl.abe = st->ds.abe;
        break;
    case RDC_COLORMASK:
        s_fl.colorMask = st->ds.colorMask;
        s_fl.fbmsk = st->ds.fbmsk;
        break;
    case RDC_SCISSOR:
    case RDC_TARGET:
        memcpy(s_fl.scissor, st->scissor, sizeof(s_fl.scissor));
        break;
    default:
        break;
    }
    form(st);
}

/* one pass more on SCENE: its colour (and its depth and stencil) loaded and
   stored, nothing drawn; outside any pass (the walk's last ended) */
static bool extraPass(bool depth)
{
    RdTargetRec *t = NULL;
    if (!sceneRec(&t) || (depth && (!t->withDepth || !t->depth.id))) {
        return false;
    }
    const RhiCommandList cl = rd__replay_cl();
    const uint32_t cid = rd_target(RD_TARGET_SCENE).id;
    rd__transition(cl, t->color, &t->colorState, RHI_STATE_RENDER_TARGET);
    if (depth) {
        rd__transition(cl, t->depth, &t->depthState, RHI_STATE_DEPTH_WRITE);
    }
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = t->color;
    p.color[0].load = RHI_LOAD_LOAD;
    p.color[0].store = RHI_STORE_STORE;
    p.colorCount = 1;
    if (depth) {
        p.depth.texture = t->depth;
        p.depth.depthLoad = RHI_LOAD_LOAD;
        p.depth.stencilLoad = RHI_LOAD_LOAD;
        p.depth.store = RHI_STORE_STORE;
        p.depth.stencilStore = RHI_STORE_STORE;
    }
    p.width = t->tw;
    p.height = t->th;
    rd__perf_pass(cl, RD_PERF_PASS_RENDER, cid, t->tw, t->th, -1);
    rhi_cmd_checkpoint(cl, rd__replay_pass_push(RD_PASSK_PASS, cid, t->tw, t->th, depth ? cid : 0u,
                                                depth ? t->tw : 0u, depth ? t->th : 0u, 0, -1));
    rhi_cmd_begin_render_pass(cl, &p);
    rhi_cmd_end_render_pass(cl);
    return true;
}

void rd__floor_walk_end(struct Replay *r)
{
    (void)r;
    if (s_fl.force < 0) {
        return;
    }
    const FlRow *row = s_fl.r;
    char what[160];
    what[0] = '\0';
    if (row->extra != FL_X_NONE) {
        const bool depth = row->extra == FL_X_ALL;
        RdTargetRec *t = NULL;
        if (extraPass(depth) && sceneRec(&t)) {
            snprintf(what, sizeof(what), "one pass more on SCENE %ux%u, %s loaded and stored",
                     t->tw, t->th, depth ? "its colour, depth and stencil" : "its colour");
        }
    } else if (row->drop != FL_DROP_NONE) {
        snprintf(what, sizeof(what), "%llu draws left out at the RHI, every pass kept",
                 (unsigned long long)s_fl.dropped);
    } else if (row->st != FL_ST_NONE) {
        char lists[24];
        if (row->formHi > row->formLo) {
            snprintf(lists, sizeof(lists), "lists %d-%d's", row->formLo, row->formHi);
        } else {
            snprintf(lists, sizeof(lists), "list %d's", row->formLo);
        }
        snprintf(what, sizeof(what), "%s state %s at the walk", lists,
                 row->st == FL_ST_UNTEX         ? "without texture, alpha test or blending"
                 : row->st == FL_ST_SCISSOR     ? "under a one-pixel scissor"
                 : row->st == FL_ST_NOZW        ? "without its Z write"
                 : row->st == FL_ST_NOZ         ? "without its depth test or Z write"
                 : row->st == FL_ST_RED_NEAREST ? "(the reduction's) by one nearest tap"
                                                : "with its colour writes masked");
    } else if (row->area) {
        snprintf(what, sizeof(what), "%u mesh boxes given to the pass area's scan", s_fl.boxes);
    } else if (row->noCopy) {
        snprintf(what, sizeof(what),
                 "%u depth copies not taken (the copy the replay before took read again), %u "
                 "taken (none to read yet)",
                 s_fl.copiesSkipped, s_fl.copiesTaken);
    } else {
        snprintf(what, sizeof(what), "%llu actions passed over at the walk",
                 (unsigned long long)rd__bench_skip_taken());
    }
    if (what[0]) {
        taken(what);
    }
    s_fl.walking = s_fl.inL0 = false;
    s_fl.boxes = 0; /* the next replay's scan counts its own */
}

/* ------------------------------------------------------------ the copy row */

bool rd__depth_copy_floor_skip(bool can)
{
    if (!s_fl.r || !s_fl.r->noCopy || !s_fl.walking) {
        return false;
    }
    if (!can) {
        s_fl.copiesTaken++; /* no copy to read again yet: taken */
        return false;
    }
    s_fl.copiesSkipped++;
    return true;
}

/* ------------------------------------------------------------ the area row */

bool rd__floor_area_wide(void)
{
    return s_fl.r != NULL && s_fl.r->area;
}

bool rd__floor_mesh_box(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, RhiRect *box)
{
    if (!s_fl.r || !s_fl.r->area || c->type != RDC_MESH || !f->payload) {
        return false;
    }
    const RdTargetRec *tc = rd__target_rec(st->color);
    if (!tc || !tc->color.id || !tc->withDepth || !tc->depth.id) {
        return false; /* the pass area's targets alone */
    }
    /* the culler's bound under the draw's VU matrix (rd_bench.c benchAreaOf's) */
    const RdMeshRec *m = rd__mesh_rec(c->u[0]);
    const uint64_t after = sizeof(RdVuPayload) + sizeof(RdVuBlock);
    if (!m || !m->vu || !m->stream || !m->vertexCount || !m->qwPerVertex || c->u[2] < after ||
        (uint64_t)c->u[1] + c->u[2] > f->payloadSize) {
        return false;
    }
    RdVuPayload p;
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    if (p.clip != RD_VU_CLIP_REGION && p.clip != RD_VU_CLIP_SCISSOR) {
        return false; /* no region test: a triangle may reach past any bound */
    }
    float mem[36][4];
    memcpy(mem, f->payload + c->u[1] + sizeof(RdVuPayload), sizeof(mem));
    RdVisBox vb;
    double w[4];
    if (!rd__vis_box((const float (*)[4])m->stream, m->vertexCount, m->qwPerVertex, &vb) || !vb.n ||
        !rd__vis_hiz_screen_box((const float (*)[4]) & mem[16], &vb, p.clip == RD_VU_CLIP_SCISSOR,
                                w) ||
        !isfinite(w[0]) || !isfinite(w[1]) || !isfinite(w[2]) || !isfinite(w[3])) {
        return false;
    }
    /* window pixels to the target's GS pixels (the frame's XYOFFSET, as the
       pass area's screen boxes), two pixels of pad, then its texels in its
       scissor */
    const int32_t ox = 2048 - (int32_t)(st->gsW >> 1), oy = 2048 - (int32_t)(st->gsH >> 1);
    const int32_t x0 = (int32_t)floor(w[0]) - ox - 2, y0 = (int32_t)floor(w[1]) - oy - 2;
    const int32_t x1 = (int32_t)ceil(w[2]) - ox + 2, y1 = (int32_t)ceil(w[3]) - oy + 2;
    RhiRect a, sc;
    if (!rd__gs_rect_texels(tc, x0, y0, x1, y1, 0, &a) || !rd__scissor_texels(tc, st, 0, &sc)) {
        *box = (RhiRect){0, 0, 0, 0};
        s_fl.boxes++;
        return true; /* off the target: nothing drawn */
    }
    const int64_t bx0 = a.x > sc.x ? a.x : sc.x, by0 = a.y > sc.y ? a.y : sc.y;
    const int64_t ax1 = (int64_t)a.x + a.w, sx1 = (int64_t)sc.x + sc.w;
    const int64_t ay1 = (int64_t)a.y + a.h, sy1 = (int64_t)sc.y + sc.h;
    const int64_t bx1 = ax1 < sx1 ? ax1 : sx1, by1 = ay1 < sy1 ? ay1 : sy1;
    *box = bx1 > bx0 && by1 > by0
               ? (RhiRect){(int32_t)bx0, (int32_t)by0, (uint32_t)(bx1 - bx0), (uint32_t)(by1 - by0)}
               : (RhiRect){0, 0, 0, 0};
    s_fl.boxes++;
    return true;
}
