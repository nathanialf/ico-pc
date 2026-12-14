/* rd_tail_depth.c: the last step's draws on SCENE without its dead depth
 * (rd_tail_depth.h says what and why; docs/port/WORK_BUFFERS.md, "The last
 * step without SCENE's dead depth").
 *
 *   rd__tail_depth_dead_from ... _scale_ok  the gate, pure
 *   rd__tail_depth_scan_*     the store plan's walk: the dead point and
 *                             whether form 2 holds over the dead zone
 *   rd__tail_depth_key        form 1, rd_replay.c doScreen
 *   rd__tail_depth_draw       form 2, rd_replay.c prepareDrawEx
 *   rd__tail_depth_selftest   the last step's forms three ways on the
 *                             device (the file's end)
 *
 * No shader module or pipeline of its own: the keys it draws through are
 * the screen family's (rd_pipeline.c rd__enumerate_reachable_screen draws
 * each state with the Z write on and off, with and without the depth). */
#include "rd_tail_depth.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_flat_hw.h"   /* the second-source guard's next level for a failed check */
#include "rd_date_cut.h"  /* rd_date_cut_scale_ok */
#include "rd_late_pass.h" /* rd__late_pass_cmd_type */
#include "rd_menu_lean.h" /* the menu's bands for list 11's check, its entries */
#include "rd_replay.h"
#include "rd_start_checks.h" /* rd__checks_quiet: a start-up check's replay */
#include "rd_check_record.h" /* the self-test's verdict kept between starts */

static const char *const kWhy[RD_TD_WHY_COUNT] = {
    [RD_TD_WHY_NONE] = "SCENE's depth dead in the last step",
    [RD_TD_WHY_OFF] = ("off (ICO_RD_TAIL_DEPTH=0, the loss ladder or the "
                       "bench's variant)"),
    [RD_TD_WHY_TEST] = "its self-test has not passed",
    [RD_TD_WHY_PLAN] = "no store plan in this replay (the device's profile, a pass window)",
    [RD_TD_WHY_AFTER] = ("SCENE's depth read after the replay (the effects depth, the "
                         "upscaler's capture, a later replay before its clear)"),
    [RD_TD_WHY_UNKNOWN] = "a command the store plan does not know (every depth kept)",
    [RD_TD_WHY_UNKNOWN_RUN] = ("a command the store plan does not know met earlier in the run "
                               "(a later picture may read the depth before its clear)"),
};

static const char *const kWhy3[RD_TD3_WHY_COUNT] = {
    [RD_TD3_WHY_NONE] = "the depth left off",
    [RD_TD3_WHY_OFF] = "off",
    [RD_TD3_WHY_EMPTY] = "no draw on SCENE",
    [RD_TD3_WHY_DEPTH] = ("a draw that writes the depth or stencil (the Z write, DATE, PRIM.AA1) "
                          "or samples a depth view"),
    [RD_TD3_WHY_TEXTURED] = ("a textured screen draw at a fractional scale, its start-up check "
                             "refused the pass without the depth"),
    [RD_TD3_WHY_OTHER] = "a draw on SCENE that is no screen prim",
    [RD_TD3_WHY_RO_TEST] = "a draw tests the depth without writing it",
};

static const char *const kWhy2[RD_TD2_WHY_COUNT] = {
    [RD_TD2_WHY_NONE] = "the depth left off",
    [RD_TD2_WHY_OFF] = "the writes alone (ICO_RD_TAIL_DEPTH=writes or the bench's variant)",
    [RD_TD2_WHY_TEXTURED] = "a textured screen draw on SCENE at a fractional scale",
    [RD_TD2_WHY_OTHER] = "a draw on SCENE that is no screen prim",
    [RD_TD2_WHY_TEST] = "the depth left off refused by its self-test on this device",
};

const char *rd__tail_depth_why_text(int why)
{
    return why >= 0 && why < RD_TD_WHY_COUNT ? kWhy[why] : "?";
}

const char *rd__tail_depth_why2_text(int why)
{
    return why >= 0 && why < RD_TD2_WHY_COUNT ? kWhy2[why] : "?";
}

/* ---------------------------------------------------------------- pure */

uint32_t rd__tail_depth_dead_from(uint32_t lastKept, uint32_t anyTouch, uint32_t list10, bool after)
{
    if (after || lastKept == UINT32_MAX || list10 == UINT32_MAX) {
        return UINT32_MAX;
    }
    uint32_t d = list10;
    d = lastKept > d ? lastKept : d;
    d = anyTouch > d ? anyTouch : d;
    return d;
}

bool rd__tail_depth_key_dead(const RdPipeKeyInt *k)
{
    const RdPipelineKey *g = &k->gs;
    return k->depthFmt != RHI_FMT_UNKNOWN && g->program == RD_PROG_SCREEN &&
           g->ztst == RD_ZTST_ALWAYS && g->zwrite == RD_ZWRITE_ON && g->date == RD_DATE_OFF &&
           g->stencil == RD_STENCIL_OFF && !g->aa1 && g->afailSplit == 0 && !g->msaa;
}

bool rd__tail_depth_state_free(const RdDrawState *d, int aa1, bool depthView)
{
    const bool test = d->test.zte && d->test.ztst != RD_ZTST_ALWAYS;
    return !test && d->test.date == RD_DATE_OFF && !aa1 && !depthView;
}

bool rd__tail_depth_scale_ok(bool textured, float sx, float sy)
{
    return !textured || rd_date_cut_scale_ok(sx, sy);
}

int rd__tail_depth_env(const char *env);

/* ---------------------------------------------------------- the switch */

static struct {
    int env;           /* -2 not read */
    int asked;         /* -1 not decided */
    int test;          /* 0 not run, 1 passed, 2 failed or not run with a reason */
    bool form2Refused; /* passed, its arm without the depth apart (form 2 refused) */
    char words[400];
    uint64_t replays, seen, writes, nodepth, passes, joined, keptOpen, keptState;
    uint64_t why[RD_TD_WHY_COUNT], why2[RD_TD2_WHY_COUNT];
    bool firstSaid, nodepthSaid, keptSaid[RD_TD_WHY_COUNT], kept2Said[RD_TD2_WHY_COUNT];
    bool unknownSeen; /* a replay of the game met a command the store plan does not know */
    /* list 11 apart: replays judged, taken, its draws without the depth */
    uint64_t l11Seen, l11Replays, l11Draws, why3[RD_TD3_WHY_COUNT];
    bool kept3Said[RD_TD3_WHY_COUNT], l11Said, l11RoSaid;
    /* list 11 apart: its passes begun (A, B), open passes ended for it,
       form B's passes refused at the begin (their loads), draws kept */
    uint64_t l11PassesA, l11PassesB, l11Ended, l11RoRefused, l11Kept;
    /* form A's textured check (rd__tail_depth_l11_selftest): 0 not run, 1
       passed, 2 refused or not run */
    int l11Tex;
    char l11Words[240];
} s_td = {.env = -2, .asked = -1};

static int s_l11Force = -1; /* the bench's (init keeps it apart, as s_tdForce) */

static int s_tdForce = -1; /* the bench's: kept apart from s_td (init clears it) */

/* the 10 s block's (__atomic: the render thread adds, the window's line takes) */
static struct {
    uint64_t replays, seen, writes, nodepth, passes, joined, keptOpen, keptState;
    uint64_t why[RD_TD_WHY_COUNT], why2[RD_TD2_WHY_COUNT];
    uint64_t l11Seen, l11Replays, l11Draws, why3[RD_TD3_WHY_COUNT];
    uint64_t l11PassesA, l11PassesB, l11Ended, l11RoRefused, l11Kept;
} s_blk;

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

int rd__tail_depth_env(const char *env)
{
    if (env == NULL) {
        if (s_td.env == -2) {
            const char *w = getenv("ICO_RD_TAIL_DEPTH"); /* the tests' word */
            s_td.env = w ? rd__tail_depth_env(w) : -1;   /* unset: no word (never NULL again) */
        }
        return s_td.env;
    }
    if (!env[0]) {
        return -1;
    }
    if (strcmp(env, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(env, "writes") == 0) {
        return 3;
    }
    if (strcmp(env, "1") == 0 || strcmp(env, "on") == 0) {
        return 1;
    }
    if (strcmp(env, "0") == 0 || strcmp(env, "off") == 0) {
        return 0;
    }
    return -1;
}

bool rd__tail_depth_asked(void)
{
    if (s_td.asked < 0) {
        const int e = rd__tail_depth_env(NULL);
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_td.asked = (e >= 1 || (e < 0 && RD_TAIL_DEPTH_DEFAULT)) && !lost ? 1 : 0;
        rd__log("tail depth: %s (%s): from SCENE depth's last read in a replay, lists 10 to 12's "
                "screen draws on SCENE leave their Z writes out (nothing reads them) and, where "
                "every such draw allows it, draw without the depth attached; the same bytes",
                s_td.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0   ? "ICO_RD_TAIL_DEPTH=0"
                : e == 1 ? "ICO_RD_TAIL_DEPTH=1"
                : e == 2 ? "ICO_RD_TAIL_DEPTH=sabotage"
                : e == 3 ? "ICO_RD_TAIL_DEPTH=writes, the writes alone"
                : lost   ? "the loss ladder: a start after a lost one"
                         : "the build's default, on in a release");
    }
    return s_td.asked != 0;
}

static bool wanted(void)
{
    return s_tdForce >= 0 ? s_tdForce >= 1 : rd__tail_depth_asked();
}

bool rd__tail_depth_on(void)
{
    return g_rd.hasDevice && wanted() && s_td.test == 1;
}

bool rd__tail_depth_form2(void)
{
    if (!rd__tail_depth_on() || s_td.form2Refused) {
        return false;
    }
    return s_tdForce >= 0 ? s_tdForce == 2 : rd__tail_depth_env(NULL) != 3;
}

void rd__tail_depth_force(int v)
{
    s_tdForce = v < 0 ? -1 : (v > 2 ? 2 : v);
}

int rd__tail_depth_test_state(const char **words)
{
    if (words) {
        *words = s_td.words[0] ? s_td.words : "not run";
    }
    return s_td.test;
}

/* ------------------------------------------------------- the store plan */

static struct {
    uint32_t scene;  /* SCENE's target id */
    uint32_t list10; /* the first ordinal of list 10 on (UINT32_MAX: not reached) */
    uint32_t bad;    /* form 2: the last draw on SCENE from list 10 that refuses it, plus one */
    int badWhy;
    float sx, sy;
    bool on;
    /* list 11 apart from the dead point (the depth live after it): its first
       ordinal (UINT32_MAX: not reached), a draw on SCENE in it, and the last
       one that touches the depth or that form 2 refuses, plus one, and why */
    uint32_t l11From, l11Bad;
    int l11BadWhy;
    bool l11Any, l11RoTest, l11TexFrac;
} s_scan;

/* this replay's verdict (g_rd.replayCounter's, as the fades fold's) */
static struct {
    uint32_t replay;
    uint32_t deadFrom; /* UINT32_MAX: none */
    bool valid, form2;
    int why, why2;
    uint32_t frame;
    uint32_t ourSerial, joinedSerial; /* the pass form 2 began, the last open one it joined */
    bool ourValid, joinedValid;
    /* list 11 without the depth while it lives on (rd_tail_depth.h, "List 11
       apart"): from l11From, every draw of the list checked again at the walk */
    bool l11;
    uint32_t l11From;
    int l11Form; /* 1 A (without the depth), 2 B (the depth read-only) */
    /* the pass list 11 apart began (its serial, its form), and form B's
       pass about to begin (its depth's target) */
    uint32_t l11Serial, roPendDid;
    int l11PassForm;
    bool l11PassValid;
} s_rp = {.deadFrom = UINT32_MAX};

void rd__tail_depth_scan_begin(const RdFrame *f)
{
    memset(&s_scan, 0, sizeof(s_scan));
    s_scan.list10 = UINT32_MAX;
    s_scan.l11From = UINT32_MAX;
    s_scan.scene = rd_target(RD_TARGET_SCENE).id;
    const RdTargetRec *sc = rd__target_rec(s_scan.scene);
    s_scan.sx = sc ? sc->sx : 1.0f;
    s_scan.sy = sc ? sc->sy : 1.0f;
    s_scan.on = f != NULL;
    s_rp.valid = false;
    s_rp.frame = f ? f->number : 0u;
}

/* ---------------------------------------- list 11 apart (rd_tail_depth.h) */

int rd__tail_depth_l11_env(const char *env)
{
    if (env == NULL) {
        static int s_env = -2;
        if (s_env == -2) {
            const char *w = getenv("ICO_RD_L11_NODEPTH"); /* the tests' word */
            s_env = w ? rd__tail_depth_l11_env(w) : -1;
        }
        return s_env;
    }
    return strcmp(env, "sabotage") == 0 ? 2
           : strcmp(env, "1") == 0      ? 1
           : strcmp(env, "0") == 0      ? 0
                                        : -1;
}

bool rd__tail_depth_l11_free(const RdDrawState *d, int aa1, bool depthView)
{
    return rd__tail_depth_state_free(d, aa1, depthView) && d->zwrite == RD_ZWRITE_OFF;
}

bool rd__tail_depth_l11_ro_free(const RdDrawState *d, int aa1, bool depthView)
{
    return d->zwrite == RD_ZWRITE_OFF && d->test.date == RD_DATE_OFF && !aa1 && !depthView;
}

void rd__tail_depth_l11_force(int v)
{
    s_l11Force = v < 0 ? -1 : (v ? 1 : 0);
}

bool rd__tail_depth_l11_on(void)
{
    if (!rd__tail_depth_on()) {
        return false;
    }
    return s_l11Force >= 0 ? s_l11Force == 1 : rd__tail_depth_l11_env(NULL) != 0;
}

int rd__tail_depth_l11_test_state(const char **words)
{
    if (words) {
        *words = s_td.l11Words[0] ? s_td.l11Words : "not run";
    }
    return s_td.l11Tex;
}

/* a command of list 11 on SCENE (after the state's own) */
static void l11Cmd(const RdCmd *c, const RdStateBlock *st, uint32_t ord)
{
    if (c->type == RDC_NOP || c->type == RDC_OVERLAY_TEXT) {
        return;
    }
    if (c->type != RDC_SCREEN) {
        s_scan.l11Any = true;
        s_scan.l11Bad = ord + 1u;
        s_scan.l11BadWhy = RD_TD3_WHY_OTHER;
        return;
    }
    if (rd__fades_fold_skip(ord) || (g_rd.deferText && c->b[3] == RD_SCREEN_TEXT_QUADS)) {
        return; /* not drawn into SCENE */
    }
    s_scan.l11Any = true;
    const RdTexRec *t = st->ds.texEnabled ? rd__tex_rec(st->tex) : NULL;
    const bool view = t && t->kind == RD_TEXKIND_TARGET && t->view == RD_VIEW_DEPTH;
    if (!rd__tail_depth_l11_ro_free(&st->ds, (int)st->aa1, view)) {
        s_scan.l11Bad = ord + 1u;
        s_scan.l11BadWhy = RD_TD3_WHY_DEPTH;
        return;
    }
    if (!rd__tail_depth_l11_free(&st->ds, (int)st->aa1, view)) {
        s_scan.l11RoTest = true; /* a Z test that reads: form B */
    }
    if (!rd__tail_depth_scale_ok(st->ds.texEnabled != 0, s_scan.sx, s_scan.sy)) {
        s_scan.l11TexFrac = true; /* form A only where its textured check passed */
    }
}

int rd__tail_depth_l11_verdict(int env, bool on, bool texOk, int why, bool any, uint32_t bad,
                               int badWhy, bool roTest, bool texFrac)
{
    if (env == 0 || !on) {
        return RD_TD3_WHY_OFF;
    }
    if (why != RD_TD_WHY_AFTER && why != RD_TD_WHY_UNKNOWN && why != RD_TD_WHY_UNKNOWN_RUN) {
        return RD_TD3_WHY_OFF; /* not the depth live after the step (the dead point's own form) */
    }
    if (!any) {
        return RD_TD3_WHY_EMPTY;
    }
    if (bad != 0u) {
        return badWhy;
    }
    if (roTest) {
        return RD_TD3_WHY_RO_TEST;
    }
    return texFrac && !texOk ? RD_TD3_WHY_TEXTURED : RD_TD3_WHY_NONE;
}

int rd__tail_depth_l11_form(int verdict)
{
    return verdict == RD_TD3_WHY_NONE                                        ? 1
           : verdict == RD_TD3_WHY_TEXTURED || verdict == RD_TD3_WHY_RO_TEST ? 2
                                                                             : 0;
}

/* the replay's verdict for list 11 where the dead point was not taken */
static void l11End(int why)
{
    const int env = rd__tail_depth_l11_env(NULL);
    int w = rd__tail_depth_l11_verdict(env, rd__tail_depth_l11_on(), s_td.l11Tex == 1, why,
                                       s_scan.l11Any, s_scan.l11Bad, s_scan.l11BadWhy,
                                       s_scan.l11RoTest, s_scan.l11TexFrac);
    if (env == 2 && w == RD_TD3_WHY_DEPTH) {
        w = RD_TD3_WHY_NONE; /* sabotage: a list that writes the depth taken by form A too */
    }
    if (w == RD_TD3_WHY_OFF || w == RD_TD3_WHY_EMPTY || s_scan.l11From == UINT32_MAX) {
        return;
    }
    s_td.l11Seen++;
    blkAdd(&s_blk.l11Seen, 1);
    s_td.why3[w]++;
    blkAdd(&s_blk.why3[w], 1);
    if (rd__tail_depth_l11_form(w) == 0) {
        if (!s_td.kept3Said[w]) {
            s_td.kept3Said[w] = true;
            rd__log("tail depth: list 11 keeps SCENE's depth attached: %s (frame %u; reported "
                    "once for this reason)",
                    kWhy3[w], s_rp.frame);
        }
        return;
    }
    s_rp.l11 = true;
    s_rp.l11From = s_scan.l11From;
    s_rp.l11Form = rd__tail_depth_l11_form(w);
    s_td.l11Replays++;
    blkAdd(&s_blk.l11Replays, 1);
}

static bool l11Active(void)
{
    return s_rp.valid && s_rp.replay == g_rd.replayCounter && s_rp.l11 &&
           g_rdStoreOrd >= s_rp.l11From && rd__replay_list() == RD_TAIL_DEPTH_L11;
}

void rd__tail_depth_scan_cmd(const RdCmd *c, const RdStateBlock *st, bool state, uint32_t ord,
                             int l)
{
    if (!s_scan.on || l < RD_TAIL_DEPTH_LIST) {
        return;
    }
    if (s_scan.list10 == UINT32_MAX) {
        s_scan.list10 = ord;
    }
    if (l == RD_TAIL_DEPTH_L11 && s_scan.l11From == UINT32_MAX) {
        s_scan.l11From = ord;
    }
    if (state || st->color != s_scan.scene) {
        return;
    }
    if (l == RD_TAIL_DEPTH_L11) {
        l11Cmd(c, st, ord);
    }
    switch (c->type) {
    case RDC_NOP:
    case RDC_OVERLAY_TEXT:
        return;
    case RDC_SCREEN:
        if (rd__fades_fold_skip(ord) || (g_rd.deferText && c->b[3] == RD_SCREEN_TEXT_QUADS)) {
            return; /* not drawn into SCENE */
        }
        if (!rd__tail_depth_scale_ok(st->ds.texEnabled != 0, s_scan.sx, s_scan.sy)) {
            s_scan.bad = ord + 1u;
            s_scan.badWhy = RD_TD2_WHY_TEXTURED;
        }
        return;
    default:
        /* a post sprite, a VU draw, a clear, a copy on SCENE: its own depth
           rule, which a pass begun without the depth could break */
        s_scan.bad = ord + 1u;
        s_scan.badWhy = RD_TD2_WHY_OTHER;
        return;
    }
}

int rd__tail_depth_verdict(bool wanted, int test, int mode, bool have, bool after,
                           uint32_t anyTouch, bool unknownSeen)
{
    if (!wanted) {
        return RD_TD_WHY_OFF;
    }
    if (test != 1) {
        return RD_TD_WHY_TEST;
    }
    if (mode != 1 || !have) {
        return RD_TD_WHY_PLAN;
    }
    if (after) {
        return RD_TD_WHY_AFTER;
    }
    if (anyTouch != 0u) {
        return RD_TD_WHY_UNKNOWN;
    }
    return unknownSeen ? RD_TD_WHY_UNKNOWN_RUN : RD_TD_WHY_NONE;
}

static void keptOnce(int why)
{
    if (why == RD_TD_WHY_OFF || (why == RD_TD_WHY_TEST && s_td.test == 0) || s_td.keptSaid[why]) {
        return;
    }
    s_td.keptSaid[why] = true;
    rd__log("tail depth: a replay kept SCENE's depth in its last step: %s (frame %u; reported "
            "once for this reason)",
            kWhy[why], s_rp.frame);
}

uint32_t rd__tail_depth_scan_end(int mode, bool have, uint32_t last, uint32_t lastKept,
                                 uint32_t anyTouch, bool after)
{
    s_rp.replay = g_rd.replayCounter;
    s_rp.valid = true;
    s_rp.deadFrom = UINT32_MAX;
    s_rp.form2 = false;
    s_rp.ourValid = s_rp.joinedValid = false;
    s_rp.why2 = RD_TD2_WHY_OFF;
    s_rp.l11 = false;
    s_rp.l11Form = 0;
    s_rp.l11PassValid = false;
    s_rp.roPendDid = 0;
    if (!s_scan.on || s_scan.list10 == UINT32_MAX) {
        s_rp.valid = false; /* no list 10 on: no last step to take */
        return UINT32_MAX;
    }
    const int why =
        rd__tail_depth_verdict(wanted(), s_td.test, mode, have, after, anyTouch, s_td.unknownSeen);
    /* a command the plan does not know in a replay of the game (a start-up
       check's frames are the checks' own): the depth kept for the run */
    if (anyTouch != 0u && mode == 1 && !rd__checks_quiet(RD_CHECK_TAIL_DEPTH)) {
        s_td.unknownSeen = true;
    }
    s_rp.why = why;
    s_td.seen++;
    blkAdd(&s_blk.seen, 1);
    s_td.why[why]++;
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_TD_WHY_NONE) {
        keptOnce(why);
        l11End(why);
        return UINT32_MAX;
    }
    s_rp.deadFrom = rd__tail_depth_dead_from(lastKept, anyTouch, s_scan.list10, false);
    s_td.replays++;
    blkAdd(&s_blk.replays, 1);
    if (s_td.form2Refused) {
        s_rp.why2 = RD_TD2_WHY_TEST;
    } else if (!rd__tail_depth_form2()) {
        s_rp.why2 = RD_TD2_WHY_OFF;
    } else if (s_scan.bad > s_rp.deadFrom) {
        s_rp.why2 = s_scan.badWhy;
    } else {
        s_rp.why2 = RD_TD2_WHY_NONE;
        s_rp.form2 = true;
    }
    s_td.why2[s_rp.why2]++;
    blkAdd(&s_blk.why2[s_rp.why2], 1);
    if (s_rp.why2 != RD_TD2_WHY_NONE && s_rp.why2 != RD_TD2_WHY_OFF && !s_td.kept2Said[s_rp.why2]) {
        s_td.kept2Said[s_rp.why2] = true;
        rd__log("tail depth: a replay's last step keeps SCENE's depth attached, its dead Z writes "
                "left out: %s (frame %u; reported once for this reason)",
                kWhy2[s_rp.why2], s_rp.frame);
    }
    /* the writes from the dead point are no touch: the passes begun at or
       after it load and store no depth (rd_store_plan.c) */
    return s_rp.deadFrom < last ? s_rp.deadFrom : UINT32_MAX;
}

static bool active(void)
{
    return s_rp.valid && s_rp.replay == g_rd.replayCounter && s_rp.deadFrom != UINT32_MAX &&
           g_rdStoreOrd >= s_rp.deadFrom;
}

static void firstSay(const char *what)
{
    if (!s_td.firstSaid) {
        s_td.firstSaid = true;
        rd__log("tail depth: SCENE's dead Z writes left out from list %d, frame %u (%s; reported "
                "once)",
                rd__replay_list(), s_rp.frame, what);
    }
}

/* ------------------------------------------------------------ the walk */

void rd__tail_depth_key(const DrawSetup *ds, RdDrawPass *dp, int np)
{
    if (!active() || !ds || ds->tdId != s_scan.scene) {
        return;
    }
    bool any = false;
    for (int i = 0; i < np; i++) {
        if (rd__tail_depth_key_dead(&dp[i].key)) {
            dp[i].key.gs.zwrite = RD_ZWRITE_OFF;
            any = true;
        }
    }
    if (any) {
        s_td.writes++;
        blkAdd(&s_blk.writes, 1);
        firstSay("a screen draw's Z write under Z ALWAYS, SCENE's depth kept attached");
    }
}

/* the pass list 11 apart began, still open, of this form */
static bool l11Ours(const Replay *r, int form)
{
    return s_rp.l11PassValid && s_rp.l11PassForm == form && r->passOpen &&
           r->passSerial == s_rp.l11Serial && r->passColor == s_scan.scene &&
           s_rp.replay == g_rd.replayCounter;
}

static void l11Count(uint64_t *v, uint64_t *b)
{
    (*v)++;
    blkAdd(b, 1);
}

/* list 11 apart (rd_tail_depth.h): the draw in the list's own pass, form A
   without the depth, form B with it read-only; any other draw keeps its
   pass as today (its depth differs from the pass's, so bindDrawEx begins
   one with the depth) */
static void l11Draw(Replay *r, DrawSetup *ds)
{
    const RdDrawState *d = &r->st.ds;
    const RdTexRec *t = d->texEnabled ? rd__tex_rec(r->st.tex) : NULL;
    const bool view = t && t->kind == RD_TEXKIND_TARGET && t->view == RD_VIEW_DEPTH;
    const RdTargetRec *td = rd__target_rec(ds->tdId);
    const bool sab = rd__tail_depth_l11_env(NULL) == 2;
    const bool roFree = rd__tail_depth_l11_ro_free(d, (int)r->st.aa1, view) && !ds->dateStencil &&
                        !r->dateStNow && !r->dateDstNow;
    const bool aFree = rd__tail_depth_l11_free(d, (int)r->st.aa1, view) && roFree;
    int form = 0;
    if (td && ds->tc && !rd__stencil_live(rd__replay_stencil(), td->depth.id) &&
        rd__target_z_scale(ds->tdId) == rd__target_z_scale(0) && g_rd.passSamples <= 1u &&
        rd__replay_msaa_want() <= 1u && g_rd.dstMode == RD_BLEND_EXACT_OFF && !rd__uber_on()) {
        const bool texOk =
            rd__tail_depth_scale_ok(d->texEnabled != 0, ds->tc->sx, ds->tc->sy) || s_td.l11Tex == 1;
        if (s_rp.l11Form == 1 && (aFree || sab) && texOk) {
            form = 1; /* sabotage: a draw that writes the depth taken too */
        } else if (roFree) {
            form = 2;
        }
    }
    if (form == 0) {
        l11Count(&s_td.l11Kept, &s_blk.l11Kept);
        return; /* its own pass with the depth, as today */
    }
    const bool openHere = r->passOpen && r->passColor == r->st.color;
    if (!l11Ours(r, form)) {
        if (openHere) {
            /* never joined: the open pass on SCENE (the aura's paste) ends */
            rd__replay_end_pass(r);
            l11Count(&s_td.l11Ended, &s_blk.l11Ended);
        }
        /* bindDrawEx begins the draw's pass: the next serial */
        s_rp.l11Serial = r->passSerial + 1u;
        s_rp.l11PassForm = form;
        s_rp.l11PassValid = true;
        if (form == 1) {
            l11Count(&s_td.l11PassesA, &s_blk.l11PassesA);
        } else {
            s_rp.roPendDid = ds->tdId; /* rd__tail_depth_ro_pass makes it read-only */
            l11Count(&s_td.l11PassesB, &s_blk.l11PassesB);
        }
    }
    if (form == 1) {
        ds->tdId = 0;
        ds->depthFmt = RHI_FMT_UNKNOWN;
        s_td.nodepth++;
        blkAdd(&s_blk.nodepth, 1);
    }
    s_td.l11Draws++;
    blkAdd(&s_blk.l11Draws, 1);
    if (form == 1 && !s_td.l11Said) {
        s_td.l11Said = true;
        rd__log("tail depth: list 11 in a pass of its own without SCENE's depth while the depth "
                "is read after it, frame %u (no draw of the list tests or writes it; reported "
                "once)",
                s_rp.frame);
    } else if (form == 2 && !s_td.l11RoSaid) {
        s_td.l11RoSaid = true;
        rd__log("tail depth: list 11 in a pass of its own with SCENE's depth read-only, frame %u "
                "(%s; reported once)",
                s_rp.frame,
                s_rp.l11Form == 1 ? "a draw the pass without the depth does not take"
                                  : "a draw tests the depth, or the textured check refused the "
                                    "pass without it");
    }
}

bool rd__tail_depth_ro_pending(uint32_t did)
{
    return did != 0u && s_rp.roPendDid == did && s_rp.replay == g_rd.replayCounter;
}

void rd__tail_depth_ro_pass(Replay *r, uint32_t did, RhiRenderPassDesc *p)
{
    if (!rd__tail_depth_ro_pending(did)) {
        return;
    }
    s_rp.roPendDid = 0;
    RdTargetRec *td = rd__target_rec(did);
    if (!td || p->depth.texture.id != td->depth.id || p->depth.readable ||
        p->depth.depthLoad != RHI_LOAD_LOAD || p->depth.stencilLoad == RHI_LOAD_CLEAR ||
        r->passSerial + 1u != s_rp.l11Serial) {
        /* a clear taken as the load, a readable depth, the MSAA twin: the
           pass as today, its depth back to its writable state */
        if (td && td->depthState == RHI_STATE_DEPTH_READ) {
            rd__transition(rd__replay_cl(), td->depth, &td->depthState, RHI_STATE_DEPTH_WRITE);
        }
        s_rp.l11PassValid = false;
        l11Count(&s_td.l11RoRefused, &s_blk.l11RoRefused);
        return;
    }
    /* a stencil nothing reads (not live: rd_shadow.c rd__stencil_ops gives
       it DONT_CARE wherever rd__stencil_cut_forced does not hold, the
       desktop's and the PowerVR class's) is loaded: a DONT_CARE load is a
       write (rhi.h readOnlyDepth), as rd_fog_ro.c loads both aspects */
    p->depth.stencilLoad = RHI_LOAD_LOAD;
    p->depth.readOnlyDepth = true;
    p->depth.store = RHI_STORE_DONT_CARE; /* the backend's NONE: nothing written */
    p->depth.stencilStore = RHI_STORE_DONT_CARE;
}

bool rd__tail_depth_ro_breaks(const Replay *r, const DrawSetup *ds)
{
    if (!l11Ours(r, 2) || r->passDepth != ds->tdId) {
        return false;
    }
    /* a draw that may write the depth or stencil: the read-only pass ends */
    return (ds->tdId && r->st.ds.zwrite == RD_ZWRITE_ON) || ds->dateStencil || ds->shadowTile ||
           ds->snapTile || r->st.aa1;
}

void rd__tail_depth_draw(Replay *r, DrawSetup *ds)
{
    /* the dead zone's form 2, or list 11 apart while the depth lives on */
    const bool dead = active() && s_rp.form2;
    const bool l11 = !dead && l11Active();
    if ((!dead && !l11) || !ds->tdId || rd__late_pass_cmd_type() != RDC_SCREEN ||
        r->st.color != s_scan.scene || ds->tdId != s_scan.scene) {
        return;
    }
    if (l11) {
        l11Draw(r, ds);
        return;
    }
    const RdDrawState *d = &r->st.ds;
    const RdTexRec *t = d->texEnabled ? rd__tex_rec(r->st.tex) : NULL;
    const bool view = t && t->kind == RD_TEXKIND_TARGET && t->view == RD_VIEW_DEPTH;
    const RdTargetRec *td = rd__target_rec(ds->tdId);
    if (!rd__tail_depth_state_free(d, r->st.aa1, view) || ds->dateStencil || r->dateStNow ||
        r->dateDstNow || !td || !ds->tc || rd__stencil_live(rd__replay_stencil(), td->depth.id) ||
        rd__target_z_scale(ds->tdId) != rd__target_z_scale(0) || g_rd.passSamples > 1u ||
        rd__replay_msaa_want() > 1u || g_rd.dstMode != RD_BLEND_EXACT_OFF || rd__uber_on() ||
        !rd__tail_depth_scale_ok(d->texEnabled != 0, ds->tc->sx, ds->tc->sy)) {
        s_td.keptState++;
        blkAdd(&s_blk.keptState, 1);
        return; /* form 1 takes its write, the depth stays attached */
    }
    const bool openHere = r->passOpen && r->passColor == r->st.color;
    if (openHere && (r->passDepth != 0 || r->passStorage)) {
        s_td.keptOpen++;
        blkAdd(&s_blk.keptOpen, 1);
        return; /* the open pass has the depth: the draw joins it with it */
    }
    if (!openHere) {
        /* bindDrawEx begins the draw's pass, now without the depth */
        s_rp.ourSerial = r->passSerial + 1u;
        s_rp.ourValid = true;
        s_td.passes++;
        blkAdd(&s_blk.passes, 1);
    } else if (!(s_rp.ourValid && r->passSerial == s_rp.ourSerial) &&
               !(s_rp.joinedValid && r->passSerial == s_rp.joinedSerial)) {
        /* an open pass on SCENE without the depth (the motion blur's swap
           pass): the draw joins it instead of beginning one with the depth */
        s_rp.joinedSerial = r->passSerial;
        s_rp.joinedValid = true;
        s_td.joined++;
        blkAdd(&s_blk.joined, 1);
    }
    ds->tdId = 0;
    ds->depthFmt = RHI_FMT_UNKNOWN;
    s_td.nodepth++;
    blkAdd(&s_blk.nodepth, 1);
    firstSay("a screen draw without SCENE's depth attached");
    if (!s_td.nodepthSaid) {
        s_td.nodepthSaid = true;
        rd__log("tail depth: a screen draw on SCENE drawn without its depth in list %d, frame %u "
                "(%s; reported once)",
                rd__replay_list(), s_rp.frame,
                openHere ? "the open pass without the depth joined" : "its pass begun without it");
    }
}

/* --------------------------------------------------------- the rest */

void rd__tail_depth_init(void)
{
    const int env = s_td.env;
    memset(&s_td, 0, sizeof(s_td));
    s_td.env = env;
    s_td.asked = -1;
    memset(&s_blk, 0, sizeof(s_blk));
    memset(&s_scan, 0, sizeof(s_scan));
    memset(&s_rp, 0, sizeof(s_rp));
    s_rp.deadFrom = UINT32_MAX;
}

void rd__tail_depth_line(void)
{
    uint64_t v[8];
    uint64_t *src[8] = {&s_blk.replays, &s_blk.seen,   &s_blk.writes,   &s_blk.nodepth,
                        &s_blk.passes,  &s_blk.joined, &s_blk.keptOpen, &s_blk.keptState};
    for (int i = 0; i < 8; i++) {
        v[i] = __atomic_exchange_n(src[i], 0, __ATOMIC_RELAXED);
    }
    uint64_t w[RD_TD_WHY_COUNT], w2[RD_TD2_WHY_COUNT];
    for (int i = 0; i < RD_TD_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    for (int i = 0; i < RD_TD2_WHY_COUNT; i++) {
        w2[i] = __atomic_exchange_n(&s_blk.why2[i], 0, __ATOMIC_RELAXED);
    }
    uint64_t l3[8], w3[RD_TD3_WHY_COUNT];
    uint64_t *src3[8] = {&s_blk.l11Seen,      &s_blk.l11Replays, &s_blk.l11Draws,
                         &s_blk.l11PassesA,   &s_blk.l11PassesB, &s_blk.l11Ended,
                         &s_blk.l11RoRefused, &s_blk.l11Kept};
    for (int i = 0; i < 8; i++) {
        l3[i] = __atomic_exchange_n(src3[i], 0, __ATOMIC_RELAXED);
    }
    for (int i = 0; i < RD_TD3_WHY_COUNT; i++) {
        w3[i] = __atomic_exchange_n(&s_blk.why3[i], 0, __ATOMIC_RELAXED);
    }
    if (v[1] == 0 || v[1] == w[RD_TD_WHY_OFF]) {
        return; /* no last step, or every one off by choice: nothing to say each 10 s */
    }
    fprintf(stderr,
            "window: tail depth: %llu of %llu replays with SCENE's depth dead in the last step, "
            "%llu dead Z writes left out, %llu draws without the depth (%llu passes begun without "
            "it, %llu open passes joined without it; %llu draws kept on an open pass with it, "
            "%llu by their state); kept: %llu off, %llu its self-test not passed, %llu no store "
            "plan, %llu the depth read after the replay, %llu an unknown command, %llu one met "
            "earlier in the run; the depth attached: %llu the writes alone, %llu its self-test "
            "refused the depth off, %llu a textured draw at a fractional scale, %llu another draw "
            "on SCENE; list 11 with the depth read after it: %llu of %llu replays in a pass of its "
            "own (%llu without the depth, %llu with it read-only: %llu a Z-tested draw, %llu a "
            "textured draw at a fractional scale), %llu draws, %llu passes begun without the "
            "depth, %llu read-only, %llu open passes ended for it, %llu read-only refused at the "
            "begin, %llu draws kept; the depth attached: %llu a draw that writes it, %llu another "
            "draw on SCENE\n",
            (unsigned long long)v[0], (unsigned long long)v[1], (unsigned long long)v[2],
            (unsigned long long)v[3], (unsigned long long)v[4], (unsigned long long)v[5],
            (unsigned long long)v[6], (unsigned long long)v[7],
            (unsigned long long)w[RD_TD_WHY_OFF], (unsigned long long)w[RD_TD_WHY_TEST],
            (unsigned long long)w[RD_TD_WHY_PLAN], (unsigned long long)w[RD_TD_WHY_AFTER],
            (unsigned long long)w[RD_TD_WHY_UNKNOWN], (unsigned long long)w[RD_TD_WHY_UNKNOWN_RUN],
            (unsigned long long)w2[RD_TD2_WHY_OFF], (unsigned long long)w2[RD_TD2_WHY_TEST],
            (unsigned long long)w2[RD_TD2_WHY_TEXTURED], (unsigned long long)w2[RD_TD2_WHY_OTHER],
            (unsigned long long)l3[1], (unsigned long long)l3[0],
            (unsigned long long)w3[RD_TD3_WHY_NONE],
            (unsigned long long)(w3[RD_TD3_WHY_RO_TEST] + w3[RD_TD3_WHY_TEXTURED]),
            (unsigned long long)w3[RD_TD3_WHY_RO_TEST], (unsigned long long)w3[RD_TD3_WHY_TEXTURED],
            (unsigned long long)l3[2], (unsigned long long)l3[3], (unsigned long long)l3[4],
            (unsigned long long)l3[5], (unsigned long long)l3[6], (unsigned long long)l3[7],
            (unsigned long long)w3[RD_TD3_WHY_DEPTH], (unsigned long long)w3[RD_TD3_WHY_OTHER]);
}

void rd__tail_depth_text(char *out, size_t size)
{
    const char *words = NULL;
    (void)rd__tail_depth_test_state(&words);
    snprintf(out, size,
             "tail depth %s (self-test %s): %llu of %llu replays with SCENE's depth dead in the "
             "last step, %llu draws changed: %llu dead Z writes left out, %llu draws without the "
             "depth (%llu passes begun without it, %llu open passes joined); list 11 apart: %llu "
             "replays, %llu draws, %llu passes without the depth, %llu read-only, %llu open "
             "passes ended, %llu read-only refused, %llu draws kept (its check %s)",
             rd__tail_depth_on() ? "on" : "off", words, (unsigned long long)s_td.replays,
             (unsigned long long)s_td.seen, (unsigned long long)(s_td.writes + s_td.nodepth),
             (unsigned long long)s_td.writes, (unsigned long long)s_td.nodepth,
             (unsigned long long)s_td.passes, (unsigned long long)s_td.joined,
             (unsigned long long)s_td.l11Replays, (unsigned long long)s_td.l11Draws,
             (unsigned long long)s_td.l11PassesA, (unsigned long long)s_td.l11PassesB,
             (unsigned long long)s_td.l11Ended, (unsigned long long)s_td.l11RoRefused,
             (unsigned long long)s_td.l11Kept, s_td.l11Words[0] ? s_td.l11Words : "not run");
}

void rd__tail_depth_counts(uint64_t *replays, uint64_t *writes, uint64_t *nodepth)
{
    if (replays) {
        *replays = s_td.replays;
    }
    if (writes) {
        *writes = s_td.writes;
    }
    if (nodepth) {
        *nodepth = s_td.nodepth;
    }
}

/* ------------------------------------------------------------ the self-test
 * The last step's forms, each a band of rows (two triangles over the whole
 * frame, rd_replay.c expand's order of a sprite), drawn through sprite_ps
 * by the screen planner's passes on this device over one random RGBA8
 * destination three ways:
 *   arm 0  with a D32F_S8 depth attached (SCENE's format, cleared, Z ALWAYS),
 *          each band's Z write as the game sets it;
 *   arm 1  the depth attached, every Z write off (form 1);
 *   arm 2  no depth (form 2);
 * read back and compared byte for byte, arm 1 and arm 2 against arm 0.
 * The bands:
 *   0  the dim in play: black at As 0, LERP As
 *   1  the brightness step: white at As 7, LERP As (ALPHA mode 7)
 *   2  a fade: white at As 126, LERP As (effects-4228's)
 *   3  the letterbox bars: black, LERP FIX 0x80, the Z write on
 *   4  corners apart, Cs As + Cd, the Z write on (interpolation and rounding
 *      under a write)
 *   5  the pause menu's dim: black at As 76, LERP As
 * The cases: the Pixel 4 XL's 3040 x 1440 (816 x 448 GS) and SCENE's own
 * size and scale when SCENE is made and differs.  Arm 1 decides form 1 and
 * arm 2 form 2, each against arm 0 over every texel: arm 2 apart alone keeps
 * form 1 with form 2 refused.  Sabotage: the bars at FIX 0x7F in arms 1 and
 * 2, so their stored colour differs wherever the destination is not black
 * and both forms are refused. */
#define TD_BANDS 6u
#define TD_ARMS 3

typedef struct TdCase {
    const char *name;
    uint32_t w, h;     /* the target's texels */
    uint32_t gsW, gsH; /* its GS frame */
} TdCase;

static const struct {
    uint8_t blend; /* RdBlend */
    uint8_t fix, zw;
    uint8_t c[4][4]; /* the corners' RGBA: (x0, y0), (x1, y0), (x0, y1), (x1, y1) */
} kTdBand[TD_BANDS] = {
    {RD_BLEND_LERP_AS, 0, 0, {{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}},
    {RD_BLEND_LERP_AS_ALT,
     0,
     0,
     {{255, 255, 255, 7}, {255, 255, 255, 7}, {255, 255, 255, 7}, {255, 255, 255, 7}}},
    {RD_BLEND_LERP_AS,
     0,
     0,
     {{255, 255, 255, 126}, {255, 255, 255, 126}, {255, 255, 255, 126}, {255, 255, 255, 126}}},
    {RD_BLEND_LERP_FIX, 0x80, 1, {{0, 0, 0, 128}, {0, 0, 0, 128}, {0, 0, 0, 128}, {0, 0, 0, 128}}},
    {RD_BLEND_CS_AS_ADD_CD,
     0,
     1,
     {{90, 40, 200, 100}, {90, 40, 200, 20}, {20, 250, 5, 64}, {200, 120, 60, 128}}},
    {RD_BLEND_LERP_AS, 0, 0, {{0, 0, 0, 76}, {0, 0, 0, 76}, {0, 0, 0, 76}, {0, 0, 0, 76}}},
};

static uint8_t tdLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

/* band b's state as the screen planner sees it in arm a, and its passes on
   this device */
static int tdPasses(uint32_t b, int a, bool fix7f, RdDrawPass out[4])
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.texEnabled = 0;
    s.ds.abe = 1;
    s.ds.blend = kTdBand[b].blend;
    s.ds.blendFix = fix7f && b == 3 ? 0x7F : kTdBand[b].fix;
    s.ds.colclamp = 1;
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.zwrite = a == 0 && kTdBand[b].zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
    RdDrawPass pl[2];
    const int n =
        rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_FULLFRAME, RHI_FMT_RGBA8_UNORM,
                             a < 2 ? RHI_FMT_D32F_S8 : RHI_FMT_UNKNOWN, pl);
    if (n <= 0) {
        return 0;
    }
    if (!g_rd.noDual) {
        memcpy(out, pl, (size_t)n * sizeof(pl[0]));
        return n;
    }
    return rd__expand_no_dual(pl, n, out);
}

/* the DrawCB rd_replay.c fillDrawCB fills for an untextured draw of the pass */
static void tdCb(IcoDrawCB *cb, uint32_t b, const TdCase *c, const RdDrawPass *dp)
{
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = dp->flags;
    cb->mode[2] = dp->modeZ;
    cb->mode[3] = dp->aref;
    cb->blend[0] = rd__alpha_register(kTdBand[b].blend == RD_BLEND_LERP_AS_ALT ? RD_BLEND_LERP_AS
                                                                               : kTdBand[b].blend);
    cb->blend[1] = dp->fix;
    cb->blend[2] = 1u; /* COLCLAMP */
    cb->tex[0] = 1.0f;
    cb->tex[1] = 1.0f;
    cb->tex[2] = 1.0f;
    cb->tex[3] = 1.0f;
    cb->scale[0] = (float)c->w / (float)c->gsW;
    cb->scale[1] = (float)c->h / (float)c->gsH;
}

/* the two triangles over the case's frame, the corners' colours */
static void tdVerts(const TdCase *c, uint32_t b, IcoSpriteVertex v[6])
{
    const uint32_t ox = 2048u - (c->gsW >> 1), oy = 2048u - (c->gsH >> 1);
    const uint16_t x0 = (uint16_t)(16u * ox), y0 = (uint16_t)(16u * oy);
    const uint16_t x1 = (uint16_t)(16u * (ox + c->gsW)), y1 = (uint16_t)(16u * (oy + c->gsH));
    const uint16_t px[6] = {x0, x1, x0, x1, x1, x0};
    const uint16_t py[6] = {y0, y0, y1, y0, y1, y1};
    const uint8_t corner[6] = {0, 1, 2, 1, 3, 2};
    for (int i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = px[i];
        v[i].y = py[i];
        v[i].z = 0x00FFFFFFu; /* the bars' Z, written in arm 0 */
        memcpy(v[i].rgba, kTdBand[b].c[corner[i]], 4);
    }
}

/* bad[k], got[k], want[k]: arm k's first texel apart from arm 0's (-1 none;
   k 1 and 2), kept from the first case that differs */
static bool tdRun(const TdCase *c, bool sabotage, const char **why, int bad[TD_ARMS],
                  uint8_t got[TD_ARMS][4], uint8_t want[TD_ARMS][4], uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t al = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (c->w * 4u + al - 1u) / al * al;
    const uint64_t dBytes = (uint64_t)dPitch * c->h;
    RhiTexture dst[TD_ARMS];
    for (int k = 0; k < TD_ARMS; k++) {
        dst[k] = rhi_create_texture(
            &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd tail depth test", 0});
    }
    RhiTexture depth = rhi_create_texture(&(RhiTextureDesc){
        c->w, c->h, 1, RHI_FMT_D32F_S8, RHI_TEX_DEPTH_STENCIL, "rd tail depth test depth", 0});
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd tail depth test"});
    RhiBuffer vb =
        rhi_create_buffer(&(RhiBufferDesc){TD_BANDS * 6u * sizeof(IcoSpriteVertex), RHI_BUF_VERTEX,
                                           RHI_MEM_UPLOAD, "rd tail depth test corners"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    IcoSpriteVertex *vm = vb.id ? (IcoSpriteVertex *)rhi_map_buffer(vb) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[TD_ARMS];
    for (int k = 0; k < TD_ARMS; k++) {
        back[k] = (uint8_t *)malloc(backSize);
    }
    *why = NULL;
    RdDrawPass dp[TD_ARMS][TD_BANDS][4];
    int np[TD_ARMS][TD_BANDS];
    /* arm 1's source: arm 0's passes (the walk's form 1 is arm 0's key with
       the write off), under the sabotage arm 0's with the bars at FIX 0x7F */
    RdDrawPass dp1[TD_BANDS][4];
    int np1[TD_BANDS];
    if (!dst[0].id || !dst[1].id || !dst[2].id || !depth.id || !m || !vm || !back[0] || !back[1] ||
        !back[2]) {
        *why = "no memory for its targets";
    }
    for (int a = 0; !*why && a < TD_ARMS; a++) {
        for (uint32_t b = 0; !*why && b < TD_BANDS; b++) {
            np[a][b] = tdPasses(b, a, sabotage && a == 2, dp[a][b]);
            if (np[a][b] <= 0) {
                *why = "the screen planner gave no pass";
            }
            if (!*why && a == 0) {
                np1[b] = tdPasses(b, 0, sabotage, dp1[b]);
                if (np1[b] != np[0][b]) {
                    *why = "the screen planner gave the sabotaged bars other passes";
                }
            }
            /* arm 1's keys are the ones form 1 makes of arm 0's: every pass of a band
               with the write that writes Z is form 1's, and one does.  The two-pass
               blend's alpha pass (rd__expand_no_dual) writes no Z: the walk leaves it
               as it is, and so does arm 1 (it was "not of form 1's" on every device
               without dual-source blending, the check never ran there) */
            int zPasses = 0;
            for (int j = 0; !*why && a == 0 && kTdBand[b].zw && j < np[a][b]; j++) {
                RdPipeKeyInt k1 = dp[0][b][j].key;
                if (k1.gs.zwrite != RD_ZWRITE_ON) {
                    continue;
                }
                zPasses++;
                if (!rd__tail_depth_key_dead(&k1)) {
                    *why = "the bars' key not of form 1's";
                }
            }
            if (!*why && a == 0 && kTdBand[b].zw && zPasses == 0) {
                *why = "the bars' passes write no Z";
            }
        }
    }
    if (!*why) {
        for (uint32_t b = 0; b < TD_BANDS; b++) {
            tdVerts(c, b, vm + 6u * b);
        }
        rhi_unmap_buffer(vb);
        vm = NULL;
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * dPitch + x] = tdLevel(y * c->w * 4u + x, 3u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            *why = "no command list";
        } else {
            rd__upload_textures(cl);
            RhiState ds[TD_ARMS] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
            RhiState dz = RHI_STATE_UNDEFINED;
            const float sx = (float)c->w / (float)c->gsW, sy = (float)c->h / (float)c->gsH;
            const RdUniform frame = rd__frame_group_ex(
                c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)), (float)(2048u - (c->gsH >> 1)),
                1.0f / 16777216.0f, 1.0f, sx, sy);
            const RhiViewport vp = {0.0f, 0.0f, (float)c->w, (float)c->h, 0.0f, 1.0f};
            /* no texture read: the dummy at t1 and t2, as an untextured draw binds */
            RhiBinding bd[3];
            memset(bd, 0, sizeof(bd));
            bd[0].slot = 1;
            bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[0].texture = g_rd.dummy;
            bd[0].aspect = RHI_ASPECT_COLOR;
            bd[1].slot = 1;
            bd[1].type = RHI_BIND_SAMPLER;
            bd[1].sampler =
                rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
            bd[2].slot = 2;
            bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[2].texture = g_rd.dummy;
            bd[2].aspect = RHI_ASPECT_COLOR;
            const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
            if (!g.id || !frame.group.id) {
                *why = "no bind group";
            }
            for (int a = 0; a < TD_ARMS && !*why; a++) {
                rd__transition(cl, dst[a], &ds[a], RHI_STATE_COPY_DST);
                rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, dst[a], 0,
                                               (RhiRect){0, 0, c->w, c->h});
                rd__transition(cl, dst[a], &ds[a], RHI_STATE_RENDER_TARGET);
                RhiRenderPassDesc p;
                memset(&p, 0, sizeof(p));
                p.color[0].texture = dst[a];
                p.color[0].load = RHI_LOAD_LOAD; /* the random destination */
                p.color[0].store = RHI_STORE_STORE;
                p.colorCount = 1;
                if (a < 2) {
                    rd__transition(cl, depth, &dz, RHI_STATE_DEPTH_WRITE);
                    p.depth.texture = depth;
                    p.depth.depthLoad = RHI_LOAD_CLEAR;
                    p.depth.stencilLoad = RHI_LOAD_CLEAR;
                    p.depth.clearDepth = 0.0f;
                    p.depth.clearStencil = 0;
                    p.depth.store = RHI_STORE_DONT_CARE;
                    p.depth.stencilStore = RHI_STORE_DONT_CARE;
                }
                p.width = c->w;
                p.height = c->h;
                rhi_cmd_begin_render_pass(cl, &p);
                rhi_cmd_set_viewport(cl, &vp);
                for (uint32_t b = 0; !*why && b < TD_BANDS; b++) {
                    const uint32_t y0 = c->h * b / TD_BANDS, y1 = c->h * (b + 1u) / TD_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    rhi_cmd_set_vertex_buffer(cl, 0, vb,
                                              (uint64_t)(6u * b * sizeof(IcoSpriteVertex)));
                    for (int j = 0; j < np[a][b] && !*why; j++) {
                        RdDrawPass pass = dp[a][b][j];
                        if (a == 1) {
                            /* form 1 as the walk makes it: the arm-0 key with the
                               write turned off (rd__tail_depth_key) */
                            pass = dp1[b][j];
                            if (rd__tail_depth_key_dead(&pass.key)) {
                                pass.key.gs.zwrite = RD_ZWRITE_OFF;
                            }
                        }
                        IcoDrawCB cb;
                        tdCb(&cb, b, c, &pass);
                        const RhiPipeline pg = rd__get_pipeline(&pass.key);
                        if (!pg.id) {
                            *why = "its pipelines missing";
                        } else {
                            rd__set_pipeline(cl, pg, &pass.key);
                            rd__bind_uniform(cl, 0, frame);
                            rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                            rhi_cmd_set_bind_group(cl, 2, g);
                            rhi_cmd_draw(cl, 6, 0, 1);
                        }
                    }
                }
                rhi_cmd_end_render_pass(cl);
                rd__transition(cl, dst[a], &ds[a], RHI_STATE_COPY_SRC);
            }
            rhi_end_commands(cl);
            rhi_submit(cl);
            rhi_wait_idle();
        }
        uint32_t rp[TD_ARMS] = {0, 0, 0};
        for (int k = 0; k < TD_ARMS && !*why; k++) {
            if (!rhi_readback_texture(dst[k], RHI_ASPECT_COLOR, back[k], backSize, &rp[k]) ||
                rp[k] < c->w * 4u || (size_t)rp[k] * c->h > backSize) {
                *why = "its readback failed";
            }
        }
        /* each arm against arm 0 on its own: its first texel apart (an arm
           already apart in an earlier case keeps that one) */
        for (int k = 1; k < TD_ARMS && !*why; k++) {
            for (uint32_t i = 0; i < c->w * c->h && bad[k] < 0; i++) {
                const uint32_t x = i % c->w, y = i / c->w;
                const uint8_t *w0 = back[0] + (size_t)y * rp[0] + x * 4u;
                const uint8_t *gk = back[k] + (size_t)y * rp[k] + x * 4u;
                if (memcmp(gk, w0, 4) != 0) {
                    bad[k] = (int)i;
                    memcpy(want[k], w0, 4);
                    memcpy(got[k], gk, 4);
                }
            }
        }
        if (!*why) {
            *texels += (uint64_t)c->w * c->h;
        }
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    if (vm) {
        rhi_unmap_buffer(vb);
    }
    rhi_wait_idle();
    for (int k = 0; k < TD_ARMS; k++) {
        if (dst[k].id) {
            rhi_destroy_texture(dst[k]);
        }
        free(back[k]);
    }
    if (depth.id) {
        rhi_destroy_texture(depth);
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    if (vb.id) {
        rhi_destroy_buffer(vb);
    }
    return *why == NULL;
}

static void l11Selftest(const TdCase *cases, uint32_t nc);

/* the self-test's record (rd_check_record.h): its words, its inputs (SCENE's
   size, the blend's form and the menu lean's, which list 11's check draws
   through), the verdict's detail (form 2 refused, list 11's check) */
static const char *const kTdWords[] = {"ICO_RD_TAIL_DEPTH", "ICO_RD_L11_NODEPTH", NULL};

static void tdInputs(const RdTargetRec *sc, char *out, size_t cap)
{
    snprintf(out, cap, "SCENE %ux%u GS %ux%u, %s, menu lean %s", sc ? sc->tw : 0u, sc ? sc->th : 0u,
             sc ? sc->w : 0u, sc ? sc->h : 0u, g_rd.noDual ? "two-pass blend" : "dual-source blend",
             rd__mlean_on() ? "on" : "off");
}

/* a recorded verdict taken (true: passed): the state the test would leave */
static bool tdRecorded(int v, const char *date, const char *detail)
{
    if (v == RD_CKR_FAILED) {
        s_td.test = 2;
        snprintf(s_td.words, sizeof(s_td.words), "failed on %s under %s, not rerun", date,
                 rd__ckr_version());
        rd__log("tail depth: off for the run (self-test %s): the last step keeps SCENE's depth "
                "and its writes",
                s_td.words);
        return false;
    }
    int f2 = 0, l11 = 2;
    if (sscanf(detail, "form2 refused %d, list 11 %d", &f2, &l11) != 2) {
        f2 = 1; /* a detail this program does not read: the narrower form */
        l11 = 2;
    }
    s_td.test = 1;
    s_td.form2Refused = f2 != 0;
    snprintf(s_td.words, sizeof(s_td.words), "passed on %s under %s, not rerun", date,
             rd__ckr_version());
    rd__log("tail depth: on (self-test %s%s)%s", s_td.words,
            g_rd.noDual ? ", through the two-pass blend's passes" : "",
            s_td.form2Refused ? ": the dead Z writes left out, the depth kept attached" : "");
    s_td.l11Tex = l11 == 1 ? 1 : 2;
    snprintf(s_td.l11Words, sizeof(s_td.l11Words), "%s on %s, not rerun",
             s_td.l11Tex == 1 ? "passed" : "refused or not run", date);
    rd__log("tail depth: list 11's own pass without the depth: its check %s%s", s_td.l11Words,
            s_td.l11Tex == 1 ? ": textured draws at a fractional scale taken"
                             : ": a list with textured draws at a fractional scale takes the depth "
                               "read-only instead");
    return true;
}

bool rd__tail_depth_selftest(void)
{
    s_td.test = 0;
    s_td.form2Refused = false;
    s_td.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !rd__tail_depth_asked()) {
        return true; /* not asked here: nothing made, nothing to check */
    }
    s_td.test = 2;
    TdCase cases[2] = {{"p4xl", 3040, 1440, 816, 448}, {"scene", 0, 0, 0, 0}};
    uint32_t nc = 1;
    const RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (sc && sc->tw && sc->th && sc->w && sc->h && (sc->tw != 3040u || sc->th != 1440u)) {
        cases[1].w = sc->tw;
        cases[1].h = sc->th;
        cases[1].gsW = sc->w;
        cases[1].gsH = sc->h;
        nc = 2;
    }
    char inputs[160], date[48], detail[96];
    tdInputs(sc, inputs, sizeof(inputs));
    const int rec =
        rd__ckr_lookup("tail depth", kTdWords, inputs, date, sizeof(date), detail, sizeof(detail));
    if (rec != RD_CKR_RUN) {
        return tdRecorded(rec, date, detail);
    }
    const bool sabotage = rd__tail_depth_env(NULL) == 2;
    uint64_t texels = 0;
    const char *why = NULL;
    int bad[TD_ARMS] = {-1, -1, -1};
    uint32_t badCase[TD_ARMS] = {0, 0, 0}, whyCase = 0;
    uint8_t got[TD_ARMS][4] = {{0}}, want[TD_ARMS][4] = {{0}};
    /* every case while form 1 holds: form 2's verdict needs each case too */
    for (uint32_t i = 0; i < nc && !why && bad[1] < 0; i++) {
        whyCase = i;
        const int was[TD_ARMS] = {bad[0], bad[1], bad[2]};
        (void)tdRun(&cases[i], sabotage, &why, bad, got, want, &texels);
        for (int k = 1; k < TD_ARMS; k++) {
            if (was[k] < 0 && bad[k] >= 0) {
                badCase[k] = i;
            }
        }
    }
    /* the words carry no brackets: the tests read them up to the next ')' */
    if (!why && bad[1] < 0) {
        s_td.test = 1;
        s_td.form2Refused = bad[2] >= 0;
        int n;
        if (nc == 2) {
            n = snprintf(s_td.words, sizeof(s_td.words),
                         "passed: %llu texels the same at 3040x1440 and SCENE's %ux%u, six "
                         "last-step forms each, with the depth and its writes, with the depth "
                         "and no write%s",
                         (unsigned long long)texels, cases[1].w, cases[1].h,
                         s_td.form2Refused ? "" : ", without the depth");
        } else {
            n = snprintf(s_td.words, sizeof(s_td.words),
                         "passed: %llu texels the same at 3040x1440, six last-step forms, with "
                         "the depth and its writes, with the depth and no write%s",
                         (unsigned long long)texels,
                         s_td.form2Refused ? "" : ", without the depth");
        }
        if (s_td.form2Refused && n > 0 && (size_t)n < sizeof(s_td.words)) {
            const TdCase *c = &cases[badCase[2]];
            snprintf(s_td.words + n, sizeof(s_td.words) - (size_t)n,
                     "; without the depth refused: texel %d, %u %u, of case %s, %02X%02X%02X%02X "
                     "for %02X%02X%02X%02X",
                     bad[2], (uint32_t)bad[2] % c->w, (uint32_t)bad[2] / c->w, c->name, got[2][0],
                     got[2][1], got[2][2], got[2][3], want[2][0], want[2][1], want[2][2],
                     want[2][3]);
        }
        rd__log("tail depth: on (self-test %s%s)%s", s_td.words,
                g_rd.noDual ? ", through the two-pass blend's passes" : "",
                s_td.form2Refused ? ": the dead Z writes left out, the depth kept attached" : "");
    } else if (why) {
        snprintf(s_td.words, sizeof(s_td.words), "not run: %s, case %s", why, cases[whyCase].name);
        rd__log("tail depth: off for the run (self-test %s): the last step keeps SCENE's depth "
                "and its writes",
                s_td.words);
    } else {
        const TdCase *c = &cases[badCase[1]];
        snprintf(s_td.words, sizeof(s_td.words), "failed at texel %d of case %s, arm 1", bad[1],
                 c->name);
        rd__log("tail depth: off for the run (self-test failed at texel %d, %u %u, of case %s, "
                "%ux%u, the depth and no write: %02X%02X%02X%02X for %02X%02X%02X%02X%s): the "
                "last step keeps SCENE's depth and its writes",
                bad[1], (uint32_t)bad[1] % c->w, (uint32_t)bad[1] / c->w, c->name, c->w, c->h,
                got[1][0], got[1][1], got[1][2], got[1][3], want[1][0], want[1][1], want[1][2],
                want[1][3], sabotage ? ", ICO_RD_TAIL_DEPTH=sabotage" : "");
    }
    if (s_td.test == 1) {
        l11Selftest(cases, nc);
    }
    /* a verdict kept (not a test that could not run) */
    if (s_td.test == 1 || !why) {
        snprintf(detail, sizeof(detail), "form2 refused %d, list 11 %d", s_td.form2Refused ? 1 : 0,
                 s_td.l11Tex);
        rd__ckr_store("tail depth", kTdWords, inputs, s_td.test == 1, detail);
    }
    return s_td.test == 1;
}

/* ------------------------------------------------ list 11's own pass check
 * Form A's draws (rd_tail_depth.h, "List 11 apart") at the session's scale:
 * over one random RGBA8 destination, filled again before each arm, the pause
 * menu's dim over the whole target (black at As 76, LERP As: kTdBand[5]),
 * then rd_menu_lean.c's nine bands (the menu's image band, a Gouraud image
 * magnified with a fraction, LERP As minified, the sheet text at scales 2, 3
 * and 4 in two styles through font_sheet_ps), each band's passes by the
 * general modules in the left half and, where the menu lean is on, by its
 * entries in the right half (the keys the walk draws), two ways:
 *   arm 0  a D32F_S8 depth attached (cleared), the keys planned with it:
 *          list 11's pass today;
 *   arm 1  no depth, the keys planned without it: form A.
 * Read back and compared byte for byte.  The cases: SCENE's own size and
 * scale (the session's) and the Pixel 4 XL's 3040 x 1440 (816 x 448 GS)
 * where SCENE differs.  Sabotage (ICO_RD_L11_NODEPTH=sabotage): arm 1's dim
 * at As 77.  A mismatch refuses form A's textured draws at a fractional
 * scale for the session (the list takes form B, the depth read-only). */
#define L11_MAXB 12u

/* 1: each arm's destination filled and drawn twice in its list, the second
   read (l11Selftest's second run, after a mismatch: a device whose first
   pass of a list, without a depth, blends by the first output, rd_flat_hw.c fhProbe) */
static int s_l11Twice;

static bool l11Run(const TdCase *c, uint32_t ci, bool sabotage, const char **why, int *bad,
                   uint8_t got[4], uint8_t want[4], uint64_t *texels)
{
    const uint32_t w = c->w, h = c->h;
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t al = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    uint32_t iw, ih, sw, sh;
    rd__mlean_band_sources(&iw, &ih, &sw, &sh);
    const uint32_t nb = rd__mlean_band_count();
    const uint32_t dPitch = (w * 4u + al - 1u) / al * al, iPitch = (iw * 4u + al - 1u) / al * al;
    const uint32_t sPitch = (sw + al - 1u) / al * al;
    const uint64_t imgOff = ((uint64_t)dPitch * h + 4095u) & ~(uint64_t)4095u;
    const uint64_t sheetOff = (imgOff + (uint64_t)iPitch * ih + 4095u) & ~(uint64_t)4095u;
    const uint64_t upBytes = sheetOff + (uint64_t)sPitch * sh;
    RhiTexture dst = rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt,
                                                          RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED |
                                                              RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST |
                                                              rd__dst_target_usage(fmt, NULL),
                                                          "rd list 11 test", 0});
    RhiTexture depth = rhi_create_texture(&(RhiTextureDesc){
        w, h, 1, RHI_FMT_D32F_S8, RHI_TEX_DEPTH_STENCIL, "rd list 11 test depth", 0});
    RhiTexture img = rhi_create_texture(&(RhiTextureDesc){
        iw, ih, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, "rd list 11 image", 0});
    RhiTexture sheet = rhi_create_texture(&(RhiTextureDesc){
        sw, sh, 1, RHI_FMT_R8_UNORM, RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, "rd list 11 sheet", 0});
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){upBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd list 11 test"});
    RhiBuffer vb =
        rhi_create_buffer(&(RhiBufferDesc){(L11_MAXB + 2u) * 6u * sizeof(IcoSpriteVertex),
                                           RHI_BUF_VERTEX, RHI_MEM_UPLOAD, "rd list 11 corners"});
    const size_t backSize = (size_t)(w * 4u + 1024u) * h + 4096u;
    uint8_t *back[2] = {malloc(backSize), malloc(backSize)};
    uint32_t pitch[2] = {0, 0};
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    IcoSpriteVertex *vm = vb.id ? (IcoSpriteVertex *)rhi_map_buffer(vb) : NULL;
    if (!dst.id || !depth.id || !img.id || !sheet.id || !m || !vm || !back[0] || !back[1]) {
        *why = "no memory for its textures";
    } else if (nb > L11_MAXB) {
        *why = "more menu bands than it holds";
    }
    if (!*why) {
        /* slot 0 the dim, 1 the sabotage's dim, 2.. the menu's bands */
        tdVerts(c, 5u, vm);
        tdVerts(c, 5u, vm + 6u);
        for (int i = 0; i < 6; i++) {
            vm[6 + i].rgba[3] = 77u;
        }
        for (uint32_t b = 0; b < nb; b++) {
            rd__mlean_band_verts(w, h, c->gsW, c->gsH, b, vm + 6u * (2u + b));
        }
        rhi_unmap_buffer(vb);
        vm = NULL;
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w * 4u; x++) {
                m[(size_t)y * dPitch + x] = tdLevel(y * w * 4u + x, 5u + ci);
            }
        }
        rd__mlean_band_fill(m + imgOff, iPitch, m + sheetOff, sPitch, ci);
        rhi_unmap_buffer(up);
        m = NULL;
    }
    RhiState ds = RHI_STATE_UNDEFINED, dz = RHI_STATE_UNDEFINED;
    RhiState is = RHI_STATE_UNDEFINED, ss = RHI_STATE_UNDEFINED;
    const RdMleanTex imgTex = {true, RD_TEXEL_RGBA8, 1u, (uint8_t)ICO_TEXFMT_RGBA32};
    const bool lean = rd__mlean_on();
    for (int a = 0; !*why && a < 2; a++) {
        RhiCommandList cl = rd__begin_own_frame((s_l11Twice ? 256u : 64u) * 1024u)
                                ? rhi_begin_commands()
                                : (RhiCommandList){0};
        if (!cl.id) {
            *why = "no command list";
            break;
        }
        rd__upload_textures(cl);
        if (a == 0) {
            rd__transition(cl, img, &is, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, imgOff, iPitch, img, 0, (RhiRect){0, 0, iw, ih});
            rd__transition(cl, img, &is, RHI_STATE_SHADER_READ);
            rd__transition(cl, sheet, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, sheetOff, sPitch, sheet, 0,
                                           (RhiRect){0, 0, sw, sh});
            rd__transition(cl, sheet, &ss, RHI_STATE_SHADER_READ);
        }
        for (int rep = 0; rep < (s_l11Twice ? 2 : 1); rep++) {
            rd__transition(cl, dst, &ds, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, dst, 0, (RhiRect){0, 0, w, h});
            rd__transition(cl, dst, &ds, RHI_STATE_RENDER_TARGET);
            RhiRenderPassDesc p;
            memset(&p, 0, sizeof(p));
            p.color[0].texture = dst;
            p.color[0].load = RHI_LOAD_LOAD;
            p.color[0].store = RHI_STORE_STORE;
            p.colorCount = 1;
            if (a == 0) {
                rd__transition(cl, depth, &dz, RHI_STATE_DEPTH_WRITE);
                p.depth.texture = depth;
                p.depth.depthLoad = RHI_LOAD_CLEAR;
                p.depth.stencilLoad = RHI_LOAD_CLEAR;
                p.depth.store = RHI_STORE_DONT_CARE;
                p.depth.stencilStore = RHI_STORE_DONT_CARE;
            }
            p.width = w;
            p.height = h;
            rhi_cmd_begin_render_pass(cl, &p);
            const RhiViewport vp = {0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
            rhi_cmd_set_viewport(cl, &vp);
            const float tx = (float)w / (float)c->gsW, ty = (float)h / (float)c->gsH;
            const RdUniform frame = rd__frame_group_ex(
                c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)), (float)(2048u - (c->gsH >> 1)),
                1.0f / 16777216.0f, 1.0f, tx, ty);
            const RhiSampler smp =
                rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
            const RhiBindGroup gi = rd__tex_group(img, smp);
            const RhiBindGroup gs = rd__tex_group(sheet, smp);
            RhiBinding bd[3];
            memset(bd, 0, sizeof(bd));
            bd[0].slot = 1;
            bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[0].texture = g_rd.dummy;
            bd[0].aspect = RHI_ASPECT_COLOR;
            bd[1].slot = 1;
            bd[1].type = RHI_BIND_SAMPLER;
            bd[1].sampler =
                rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
            bd[2].slot = 2;
            bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[2].texture = g_rd.dummy;
            bd[2].aspect = RHI_ASPECT_COLOR;
            const RhiBindGroup gd = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
            if (!gi.id || !gs.id || !gd.id || !frame.group.id) {
                *why = "no bind group";
            }
            /* the dim over the whole target */
            RdDrawPass dp[4];
            const RhiRect all = {0, 0, w, h};
            rhi_cmd_set_scissor(cl, &all);
            int n = *why ? 0 : tdPasses(5u, a == 0 ? 0 : 2, false, dp);
            if (!*why && n <= 0) {
                *why = "the screen planner gave the dim no pass";
            }
            rhi_cmd_set_vertex_buffer(
                cl, 0, vb, (uint64_t)((sabotage && a == 1 ? 6u : 0u) * sizeof(IcoSpriteVertex)));
            for (int j = 0; !*why && j < n; j++) {
                IcoDrawCB cb;
                tdCb(&cb, 5u, c, &dp[j]);
                const RhiPipeline pg = rd__get_pipeline(&dp[j].key);
                if (!pg.id) {
                    *why = "its pipelines missing";
                    break;
                }
                rd__set_pipeline(cl, pg, &dp[j].key);
                rd__bind_uniform(cl, 0, frame);
                rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                rhi_cmd_set_bind_group(cl, 2, gd);
                rhi_cmd_draw(cl, 6, 0, 1);
            }
            /* the menu's bands: the general modules left, the walk's keys right */
            for (int half = 0; !*why && half < 2; half++) {
                const RhiRect sc = {half ? (int32_t)(w / 2u) : 0, 0, half ? w - w / 2u : w / 2u, h};
                rhi_cmd_set_scissor(cl, &sc);
                for (uint32_t b = 0; !*why && b < nb; b++) {
                    n = rd__mlean_band_passes(b, a == 0 ? RHI_FMT_D32F_S8 : RHI_FMT_UNKNOWN, dp);
                    if (n <= 0) {
                        *why = "the screen planner gave a band no pass";
                        break;
                    }
                    rhi_cmd_set_vertex_buffer(cl, 0, vb,
                                              (uint64_t)(6u * (2u + b) * sizeof(IcoSpriteVertex)));
                    for (int j = 0; !*why && j < n; j++) {
                        IcoDrawCB cb;
                        rd__mlean_band_cb(&cb, b, &dp[j]);
                        RdPipeKeyInt k = dp[j].key;
                        if (half == 1 && lean) {
                            const int cs = rd__mlean_case(&k, &cb, &imgTex, NULL);
                            if (cs >= 0) {
                                k = rd__mlean_twin(&k, cs);
                            }
                        }
                        const RhiPipeline pg = rd__get_pipeline(&k);
                        if (!pg.id) {
                            *why = "its pipelines missing";
                            break;
                        }
                        rd__set_pipeline(cl, pg, &k);
                        rd__bind_uniform(cl, 0, frame);
                        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                        rhi_cmd_set_bind_group(cl, 2, rd__mlean_band_sheet(b) ? gs : gi);
                        rhi_cmd_draw(cl, 6, 0, 1);
                    }
                }
            }
            rhi_cmd_end_render_pass(cl);
        }
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_SRC);
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_wait_idle();
        if (!*why && (!rhi_readback_texture(dst, RHI_ASPECT_COLOR, back[a], backSize, &pitch[a]) ||
                      pitch[a] < w * 4u || (size_t)pitch[a] * h > backSize)) {
            *why = "its readback failed";
        }
    }
    for (uint32_t i = 0; !*why && *bad < 0 && i < w * h; i++) {
        const uint32_t x = i % w, y = i / w;
        const uint8_t *r0 = back[0] + (size_t)y * pitch[0] + x * 4u;
        const uint8_t *r1 = back[1] + (size_t)y * pitch[1] + x * 4u;
        if (memcmp(r0, r1, 4) != 0) {
            *bad = (int)i;
            memcpy(want, r0, 4);
            memcpy(got, r1, 4);
        }
    }
    if (!*why) {
        *texels += (uint64_t)w * h;
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    if (vm) {
        rhi_unmap_buffer(vb);
    }
    rhi_wait_idle();
    RhiTexture tex[4] = {dst, depth, img, sheet};
    for (int k = 0; k < 4; k++) {
        if (tex[k].id) {
            rhi_destroy_texture(tex[k]);
        }
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    if (vb.id) {
        rhi_destroy_buffer(vb);
    }
    free(back[0]);
    free(back[1]);
    return *why == NULL;
}

static void l11Selftest(const TdCase *cases, uint32_t nc)
{
    s_td.l11Tex = 2;
    s_td.l11Words[0] = '\0';
    if (rd__tail_depth_l11_env(NULL) == 0) {
        snprintf(s_td.l11Words, sizeof(s_td.l11Words), "not run: ICO_RD_L11_NODEPTH=0");
        return;
    }
    const bool sabotage = rd__tail_depth_l11_env(NULL) == 2;
    /* SCENE's own case first (the session's scale), then the Pixel 4 XL's */
    const TdCase *order[2] = {nc == 2 ? &cases[1] : &cases[0], nc == 2 ? &cases[0] : NULL};
    const char *why = NULL;
    int bad = -1;
    uint8_t got[4] = {0}, want[4] = {0};
    uint64_t texels = 0;
    uint32_t at = 0;
    /* under the back end's second-source guard (rd_flat_hw.h) each arm is
       drawn twice in its list and the second read from the start: the judged
       pass is then not its list's first, as play's list 11 is not, so a
       guard level that only changes a list's first pass cannot pass the
       check for a pass it leaves alone in play.  A mismatch there: the
       guard's next level (3 or 4), the check run again under it */
    const bool guardForm = !sabotage && rd__flat_hw_guard_level() > 0;
    s_l11Twice = guardForm ? 1 : 0;
    do {
        why = NULL;
        bad = -1;
        texels = 0;
        for (uint32_t i = 0; i < 2u && order[i] && !why && bad < 0; i++) {
            at = i;
            (void)l11Run(order[i], i, sabotage, &why, &bad, got, want, &texels);
        }
    } while (!why && bad >= 0 && !sabotage &&
             rd__flat_hw_guard_raise("list 11's check without the depth"));
    s_l11Twice = 0;
    const TdCase *c = order[at];
    /* a mismatch (not the tests' sabotage): the cases again with each arm
       drawn twice in its list and the second read.  The same then: the
       mismatch was the list's first pass's (the Adreno 640's OpenGL ES blends
       a list's first pass, without a depth, by the first output; arm 1
       is such a pass, arm 0 has a depth), not the missing depth's: play's
       list 11 is never a list's first pass */
    bool twice = false;
    if (!why && bad >= 0 && !sabotage && !guardForm) {
        const char *why2 = NULL;
        int bad2 = -1;
        uint8_t g2[4] = {0}, w2[4] = {0};
        uint64_t t2 = 0;
        s_l11Twice = 1;
        for (uint32_t i = 0; i < 2u && order[i] && !why2 && bad2 < 0; i++) {
            (void)l11Run(order[i], i, false, &why2, &bad2, g2, w2, &t2);
        }
        s_l11Twice = 0;
        twice = !why2 && bad2 < 0;
        rd__log("tail depth: list 11's own pass without the depth: drawn once, apart at texel "
                "%d of case %s: %02X%02X%02X%02X without the depth for %02X%02X%02X%02X with "
                "it; each arm drawn twice and the second read: %s",
                bad, c->name, got[0], got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                twice ? "the same at every texel (the first pass's, not the depth's)"
                      : (why2 ? why2 : "apart again"));
        if (!twice && !why2) {
            rd__log("tail depth: list 11's own pass without the depth: drawn twice, apart at "
                    "texel %d: %02X%02X%02X%02X without the depth for %02X%02X%02X%02X with it",
                    bad2, g2[0], g2[1], g2[2], g2[3], w2[0], w2[1], w2[2], w2[3]);
        }
        if (twice) {
            texels = t2;
        }
    }
    /* no brackets in the words: the tests read them up to the next ')' */
    if (why) {
        snprintf(s_td.l11Words, sizeof(s_td.l11Words), "not run: %s, case %s %ux%u", why, c->name,
                 c->w, c->h);
    } else if (bad >= 0 && !twice) {
        snprintf(s_td.l11Words, sizeof(s_td.l11Words),
                 "refused at texel %d, %u %u, of case %s %ux%u: %02X%02X%02X%02X without the "
                 "depth for %02X%02X%02X%02X with it%s",
                 bad, (uint32_t)bad % c->w, (uint32_t)bad / c->w, c->name, c->w, c->h, got[0],
                 got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                 sabotage ? ", ICO_RD_L11_NODEPTH=sabotage" : "");
    } else {
        s_td.l11Tex = 1;
        snprintf(s_td.l11Words, sizeof(s_td.l11Words),
                 "passed: %llu texels the same with and without the depth, the menu's dim and "
                 "nine image and sheet text bands%s%s",
                 (unsigned long long)texels,
                 rd__mlean_on() ? ", by the general modules and the menu lean's entries" : "",
                 guardForm ? ", each arm drawn twice and the second judged, as play's pass lies"
                 : twice   ? ", each arm drawn twice"
                           : "");
    }
    rd__log("tail depth: list 11's own pass without the depth: its check %s%s", s_td.l11Words,
            s_td.l11Tex == 1 ? ": textured draws at a fractional scale taken"
                             : ": a list with textured draws at a fractional scale takes the depth "
                               "read-only instead");
}
