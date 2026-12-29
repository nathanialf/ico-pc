/* rd_aura_move.c: the aura's small passes drawn at the shadow break and its
 * paste inside SCENE's open pass (rd_aura_move.h). */
#include "rd_aura_move.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_device_rows.h"
#include "rd_mblur_pass.h" /* RD_NODUAL_CONSTLERP: the source factor ONE */
#include "rd_mblur_spec.h" /* rd__mblur_spec_general_key: a sprite's key */
#include "rd_onepass.h"    /* RD_NODUAL_ONEPASS: the colour form with the alpha's constant */
#include "rd_replay.h"

static const char *const kWhy[RD_AM_WHY_COUNT] = {
    [RD_AM_WHY_MOVED] = "moved",
    [RD_AM_WHY_OFF] = "off",
    [RD_AM_WHY_TEST] = "its self-test has not passed",
    [RD_AM_WHY_RESOLVE] = "no break of SCENE's pass before it",
    [RD_AM_WHY_DEPTH] = "SCENE's depth written between",
    [RD_AM_WHY_TOUCH] = "an aura target used between",
    [RD_AM_WHY_RANGE] = "more than the aura's sprites before its paste",
    [RD_AM_WHY_PASTE] = "the paste not LERP As (or PABE, FBA, DATE, an alpha test, RGBAQ above 64)",
    [RD_AM_WHY_PATH] = "the local read, the exact blend, GS state as data, MSAA or a window",
    [RD_AM_WHY_PIPE] = "the paste's pipeline not made",
};

const char *rd__aura_move_why_text(int why)
{
    return why >= 0 && why < RD_AM_WHY_COUNT ? kWhy[why] : "?";
}

/* ------------------------------------------------------------ the arithmetic */

int rd__aura_move_paste_why(const RdDrawState *d, int textured)
{
    if (!textured || !d->abe || d->blend >= RD_BLEND_COUNT ||
        rd__alpha_register(d->blend) != 0x44u /* A Cs, B Cd, C As, D Cd */ || d->pabe || d->fba ||
        d->test.date != RD_DATE_OFF || d->test.ate) {
        return RD_AM_WHY_PASTE;
    }
    return RD_AM_WHY_MOVED;
}

bool rd__aura_move_gain_ok(const uint8_t rgba[4])
{
    return rgba[0] <= RD_AM_RGBAQ_MAX && rgba[1] <= RD_AM_RGBAQ_MAX && rgba[2] <= RD_AM_RGBAQ_MAX;
}

/* the paste record's RGBAQ within the gain the drift bound holds for (a
   command without its record: not the game's paste, refused) */
static bool pasteGainOk(const RdFrame *f, const RdCmd *c)
{
    RdPostRec p;
    if (f->payload == NULL || c->u[2] < (uint32_t)sizeof(p) ||
        (uint64_t)c->u[1] + sizeof(p) > (uint64_t)f->payloadSize) {
        return false;
    }
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    return rd__aura_move_gain_ok(p.rgba);
}

int rd__aura_move_gs(int cs, int cd, int as)
{
    const int p = (cs - cd) * as;
    const int q = p >= 0 ? p / 128 : -((-p + 127) / 128); /* p >> 7, arithmetic */
    const int v = q + cd;
    return v < 0 ? 0 : (v > 255 ? 255 : v); /* COLCLAMP (As above 128 extrapolates) */
}

static double sig(double x, int m)
{
    if (m <= 0 || x == 0.0) {
        return x;
    }
    int e;
    (void)frexp(x, &e);
    const double u = ldexp(1.0, e - m);
    return floor(x / u + 0.5) * u;
}

int rd__aura_move_hw(int cs, int cd, int as, int abits, int mbits, int perTerm)
{
    const int a128 = as < 0 ? 0 : (as > 128 ? 128 : as);
    /* fx_frame_ps's premultiplied source term, the GS's floor: exact */
    const int src = (cs * a128) >> 7;
    double a = (double)a128 / 128.0; /* dyadic: exact */
    if (abits > 0) {
        const double m = (double)((1u << abits) - 1u);
        a = floor(a * m + 0.5) / m; /* c0.a as the blender holds it */
    }
    if (perTerm) {
        /* an 8-bit blender rounding each product (lavapipe) */
        const int v = src + (int)floor((double)cd * (1.0 - a) + 0.5);
        return v < 0 ? 0 : (v > 255 ? 255 : v);
    }
    const double s =
        sig(sig((double)src / 255.0, mbits) + sig((double)cd / 255.0 * sig(1.0 - a, mbits), mbits),
            mbits);
    const int v = (int)floor(s * 255.0 + 0.5);
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

/* ------------------------------------------------------------ the plan's walk */

static bool isDraw(uint8_t t)
{
    return t == RDC_SCREEN || t == RDC_EXACT_BLEND || (t >= RDC_MESH && t <= RDC_SHADOW_STRIP) ||
           t == RDC_POST_STUB || t == RDC_AA1;
}

static bool inSet(uint32_t id, const uint32_t ids[5])
{
    return id != 0u && (id == ids[1] || id == ids[2] || id == ids[3] || id == ids[4]);
}

/* the target a texture id is a view of, 0 for none */
static uint32_t texTarget(uint32_t tex)
{
    const RdTexRec *t = tex ? rd__tex_rec(tex) : NULL;
    return t && t->kind == RD_TEXKIND_TARGET ? t->target : 0u;
}

int rd__aura_move_scan(const RdFrame *f, int firstList, const uint32_t ids[5], RdAuraMovePlan *out)
{
    const RdCmdList *al = &f->lists[RD_AURA_LIST];
    /* list 8's range: up to its first TARGET on SCENE, holding an aura sprite */
    uint32_t a1 = al->count;
    bool aura = false;
    for (uint32_t i = 0; i < al->count; i++) {
        const RdCmd *c = &al->cmds[i];
        if (c->type == RDC_TARGET && c->u[0] == ids[0]) {
            a1 = i;
            break;
        }
        aura |= c->type == RDC_POST_STUB && c->b[0] == RD_POST_AURA;
    }
    if (!aura || a1 >= al->count) {
        return -1; /* no aura drawn before a paste on SCENE: not this frame's subject */
    }
    if (firstList > RD_AURA_LIST) {
        return -1;
    }
    RdStateBlock st = f->startState;
    uint32_t ord = 0;
    int resolveList = -1;
    uint32_t resolveIdx = 0;
    int kind = RD_AM_BREAK_RESOLVE;
    /* a draw on another colour target since SCENE's last draw: SCENE's
       pass is ended there, so a TARGET binding SCENE again is a break of
       its own (the glow's small passes in list 7) */
    bool away = false;
    int why = RD_AM_WHY_MOVED;
    RdAuraMovePlan p;
    memset(&p, 0, sizeof(p));
    for (int l = firstList; l < RD_AURA_LIST; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__apply_state(&st, c)) {
                if (c->type == RDC_TARGET && st.color == ids[0] && away) {
                    /* SCENE bound again after a pass on another target: the
                       range may run here, after every command before it
                       (only what lies after the last break counts) */
                    resolveList = l;
                    resolveIdx = i;
                    kind = RD_AM_BREAK_SMALL;
                    away = false;
                    why = RD_AM_WHY_MOVED;
                    continue;
                }
                if (resolveList >= 0 && c->type == RDC_TARGET && inSet(c->u[0], ids)) {
                    why = RD_AM_WHY_TOUCH; /* bound: what follows may draw into it */
                }
                continue;
            }
            if (c->type == RDC_SHADOW_RESOLVE) {
                resolveList = l;
                resolveIdx = i;
                kind = RD_AM_BREAK_RESOLVE;
                away = false;
                why = RD_AM_WHY_MOVED; /* only what lies after the last one counts */
                continue;
            }
            if (isDraw(c->type)) {
                away = st.color != ids[0];
            }
            if (resolveList < 0) {
                continue;
            }
            if (isDraw(c->type) && st.depth == ids[0] && st.ds.zwrite == RD_ZWRITE_ON) {
                why = why == RD_AM_WHY_MOVED ? RD_AM_WHY_DEPTH : why;
            }
            const bool tex = isDraw(c->type) && st.ds.texEnabled && inSet(texTarget(st.tex), ids);
            const bool named = (c->type == RDC_CLEAR && inSet(c->u[0], ids)) ||
                               ((c->type == RDC_COPY || c->type == RDC_EXACT_BLEND ||
                                 c->type == RDC_UPSCALE_POINT) &&
                                (inSet(c->u[0], ids) || inSet(c->u[1], ids))) ||
                               (isDraw(c->type) && inSet(st.color, ids));
            if (tex || named) {
                why = why == RD_AM_WHY_MOVED ? RD_AM_WHY_TOUCH : why;
            }
        }
        ord += list->count;
    }
    if (resolveList < 0) {
        return RD_AM_WHY_RESOLVE;
    }
    if (why != RD_AM_WHY_MOVED) {
        return why;
    }
    p.resolveList = resolveList;
    p.resolveIdx = resolveIdx;
    p.kind = kind;
    p.base = ord;
    p.count = a1;
    p.st = st;
    /* the range: state, the aura's sprites on its targets (SCENE's depth or
       none), their textures its targets' or images, no DATE */
    for (uint32_t i = 0; i < a1; i++) {
        const RdCmd *c = &al->cmds[i];
        if (rd__apply_state(&st, c) || c->type == RDC_NOP) {
            continue;
        }
        if (c->type == RDC_CLEAR && inSet(c->u[0], ids)) {
            continue;
        }
        const uint32_t tt = st.ds.texEnabled ? texTarget(st.tex) : 0u;
        if (c->type != RDC_POST_STUB || c->b[0] != RD_POST_AURA || !inSet(st.color, ids) ||
            (st.depth != 0u && st.depth != ids[0]) || (tt != 0u && !inSet(tt, ids)) ||
            st.ds.test.date != RD_DATE_OFF) {
            return RD_AM_WHY_RANGE;
        }
    }
    /* the paste: the first post sprite after the range, on SCENE */
    for (uint32_t i = a1; i < al->count; i++) {
        const RdCmd *c = &al->cmds[i];
        if (rd__apply_state(&st, c) || c->type == RDC_NOP) {
            continue;
        }
        if (c->type != RDC_POST_STUB || c->b[0] != RD_POST_AURA || st.color != ids[0] ||
            rd__aura_move_paste_why(&st.ds, st.ds.texEnabled) != RD_AM_WHY_MOVED ||
            !pasteGainOk(f, c)) {
            return RD_AM_WHY_PASTE;
        }
        p.pasteIdx = i;
        *out = p;
        return RD_AM_WHY_MOVED;
    }
    return RD_AM_WHY_PASTE;
}

/* ------------------------------------------------------------ the mode */

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    int force; /* -1 none */
    int test;  /* -1 not run, 0 failed, 1 passed, 2 not applicable */
    bool lost; /* a start after a lost one (ICO_LOSS_ROW), read with asked */
    char words[200];
    bool inSelftest, selfOn, sabotageNow;
    bool said[RD_AM_WHY_COUNT];
    bool breakSaid[2];  /* the run line of each break kind said */
    uint32_t ranReplay; /* the replay the last range ran in */
    /* this replay's plan */
    uint32_t planReplay;
    bool planned, ran, pasteDue;
    uint32_t end; /* list 8's commands [0, end) drawn at the shadow break */
    const RdCmd *paste;
    RdAuraMovePlan plan;
    uint32_t rReplay, rMoved, rKept;
    int rWhy;
    uint64_t moved, kept;
} s_am = {.env = -2, .asked = -1, .force = -1, .test = -1};

static struct {
    uint64_t moved;
    uint64_t why[RD_AM_WHY_COUNT];
    uint32_t w, h;
} s_blk;

int rd__aura_move_env(void)
{
    if (s_am.env == -2) {
        const char *e = getenv("ICO_RD_AURA_MOVE"); /* the tests' word: no config key */
        s_am.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_am.env < 0) {
            rd__log("aura move: ICO_RD_AURA_MOVE=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_am.env;
}

bool rd__aura_move_asked(void)
{
    if (s_am.asked < 0) {
        const int e = rd__aura_move_env();
        const bool row = e < 0 && rd__device_value(RHI_DC_AURA_MOVE) != 0;
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_am.lost = lost;
        s_am.asked = (e >= 1 || row) && !lost ? 1 : 0;
        const bool bench = !s_am.asked && e < 0 && !lost && RD_AURA_MOVE_BENCH;
        rd__log(
            "aura move: %s (%s): the aura's small passes drawn at the shadow break and its "
            "paste inside SCENE's open pass by the blend (Cs As >> 7) + Cd (1 - a), a = As / 128, "
            "where the pass cannot read its own colour, held to the gate (%u level a "
            "picture, %u after 12)",
            s_am.asked ? "asked, held until its start-up self-test passes"
            : bench    ? "off (its self-test still run for the bench's priced row)"
                       : "off",
            e == 0   ? "ICO_RD_AURA_MOVE=0"
            : e == 1 ? "ICO_RD_AURA_MOVE=1"
            : e == 2 ? "ICO_RD_AURA_MOVE=sabotage"
            : lost   ? "the loss ladder: a start after a lost one"
            : row    ? "the device table's AURA_MOVE"
                     : "the build's default: it priced slower than its break on the Adreno 640",
            RD_AM_GATE_LEVELS, RD_AM_DRIFT_LEVELS);
    }
    return s_am.asked != 0;
}

/* the self-test runs where the path is asked, and in a release candidate
 * where nothing turned it off, so the bench can draw it the other way */
static bool amTestWanted(void)
{
    return rd__aura_move_asked() || (RD_AURA_MOVE_BENCH && rd__aura_move_env() < 0 && !s_am.lost);
}

bool rd__aura_move_on(void)
{
    if (s_am.inSelftest) {
        return s_am.selfOn;
    }
    if (s_am.force >= 0) {
        return s_am.force == 1 && s_am.test == 1;
    }
    return rd__aura_move_asked() && s_am.test == 1;
}

void rd__aura_move_force(int v)
{
    s_am.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__aura_move_test_state(const char **words)
{
    if (words) {
        *words = s_am.words[0] ? s_am.words : "not run";
    }
    return s_am.test;
}

static bool pathOk(void)
{
    return !(g_rd.profile.fxDstLocal && g_rd.fs[RD_FS_FX_LOCAL].id && g_rd.layoutLocal.id) &&
           g_rd.profile.fxPlan && g_rd.dstMode == RD_BLEND_EXACT_OFF &&
           rd__replay_msaa_want() <= 1u && !rd__uber_on() && g_rd.fs[RD_FS_FX_FRAME].id &&
           !g_rdWin.first;
}

/* ------------------------------------------------------------ the counts */

static void note(int why, uint32_t w, uint32_t h)
{
    if (why < 0 || why >= RD_AM_WHY_COUNT) {
        return;
    }
    if (s_am.rReplay != g_rd.replayCounter) {
        s_am.rReplay = g_rd.replayCounter;
        s_am.rMoved = s_am.rKept = 0;
        s_am.rWhy = RD_AM_WHY_MOVED;
    }
    if (why == RD_AM_WHY_MOVED) {
        s_am.rMoved++;
    } else {
        s_am.rKept++;
        s_am.rWhy = why;
    }
    if (s_am.inSelftest) {
        return;
    }
    if (why == RD_AM_WHY_MOVED) {
        s_am.moved++;
        __atomic_add_fetch(&s_blk.moved, 1, __ATOMIC_RELAXED);
    } else {
        s_am.kept++;
        __atomic_add_fetch(&s_blk.why[why], 1, __ATOMIC_RELAXED);
    }
    if (w && h) {
        __atomic_store_n(&s_blk.w, w, __ATOMIC_RELAXED);
        __atomic_store_n(&s_blk.h, h, __ATOMIC_RELAXED);
    }
    if (s_am.said[why]) {
        return;
    }
    s_am.said[why] = true;
    if (why == RD_AM_WHY_MOVED) {
        rd__log("aura move: the aura's small passes drawn at the shadow break and its paste "
                "by the one-pass blend (%ux%u; the paste begins its own pass on SCENE, FEED128 "
                "made readable there: the passes are its break's; reported once)",
                w, h);
    } else if (why != RD_AM_WHY_OFF) {
        rd__log("aura move: an aura keeps its break: %s (reported once for each reason)",
                kWhy[why]);
    }
}

/* ------------------------------------------------------------ the replay */

void rd__aura_move_plan(const RdFrame *f, int keep)
{
    s_am.planReplay = g_rd.replayCounter;
    s_am.planned = s_am.ran = s_am.pasteDue = false;
    s_am.paste = NULL;
    if (!f || (!s_am.inSelftest && !rd__aura_move_asked() && s_am.force != 1)) {
        return; /* not asked, and not the bench's variant */
    }
    const uint32_t ids[5] = {rd_target(RD_TARGET_SCENE).id, rd_target(RD_TARGET_AURA_WORK).id,
                             rd_target(RD_TARGET_WORK0).id, rd_target(RD_TARGET_FEED128).id,
                             rd_target(RD_TARGET_AURA_TAP).id};
    RdAuraMovePlan p;
    const int why = rd__aura_move_scan(f, rd__first_list(keep), ids, &p);
    if (why < 0 || s_am.inSelftest) {
        return; /* no aura; the self-test's frame has no shadow and draws its paste alone */
    }
    if (!rd__aura_move_on()) {
        /* not applicable (the local read: the paste reads SCENE in the
           pass already) is the path's reason, not a self-test failure */
        note(s_am.force == 0  ? RD_AM_WHY_OFF
             : s_am.test == 2 ? RD_AM_WHY_PATH
                              : RD_AM_WHY_TEST,
             0, 0);
        return;
    }
    if (why != RD_AM_WHY_MOVED || !pathOk()) {
        note(why != RD_AM_WHY_MOVED ? why : RD_AM_WHY_PATH, 0, 0);
        return;
    }
    s_am.plan = p;
    s_am.planned = true;
    s_am.paste = &f->lists[RD_AURA_LIST].cmds[p.pasteIdx];
}

bool rd__aura_move_due(int l, uint32_t i, const RdAuraMovePlan **plan)
{
    if (!s_am.planned || s_am.ran || s_am.planReplay != g_rd.replayCounter ||
        l != s_am.plan.resolveList || i != s_am.plan.resolveIdx) {
        return false;
    }
    *plan = &s_am.plan;
    return true;
}

void rd__aura_move_ran(struct Replay *r, uint32_t end)
{
    if (rd__aura_cost_mode() == RD_AC_OPEN) {
        RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_FEED128).id);
        if (t && t->color.id && rd__aura_cost_take(RD_AC_OPEN)) {
            rd__replay_end_pass(r); /* the range's last pass (FEED128 attached) */
            rd__transition(rd__replay_cl(), t->color, &t->colorState, RHI_STATE_SHADER_READ);
        }
    }
    rd__aura_cost_arm_load(); /* RD_AC_NO_LOAD's: SCENE's next pass */
    s_am.ran = true;
    s_am.end = end;
    s_am.pasteDue = end <= s_am.plan.pasteIdx;
    const int k = s_am.plan.kind == RD_AM_BREAK_SMALL ? 1 : 0;
    s_am.ranReplay = g_rd.replayCounter;
    if (!s_am.inSelftest && !s_am.breakSaid[k]) {
        s_am.breakSaid[k] = true;
        rd__log("aura move: the aura's small passes drawn at %s (after list %d command %u; "
                "reported once for each kind)",
                k ? "the break of SCENE's pass by small passes (SCENE bound again after them: "
                    "the glow's)"
                  : "the shadow break",
                s_am.plan.resolveList, s_am.plan.resolveIdx);
    }
    if (!s_am.pasteDue) {
        rd__log("aura move: a fold read past the aura's range at the shadow break (to command "
                "%u of list 8): its paste drawn as before",
                end);
    }
}

bool rd__aura_move_moved(int l, uint32_t i)
{
    return s_am.ran && l == RD_AURA_LIST && i < s_am.end && s_am.planReplay == g_rd.replayCounter;
}

bool rd__aura_move_paste_due(const RdFxDraw *x)
{
    if (x->c->b[0] != RD_POST_AURA) {
        return false;
    }
    if (s_am.inSelftest) {
        return s_am.selfOn && rd__aura_move_paste_why(x->d, x->textured) == RD_AM_WHY_MOVED &&
               rd__aura_move_gain_ok(x->p->rgba) && x->tc->format == RHI_FMT_RGBA8_UNORM;
    }
    return s_am.pasteDue && x->c == s_am.paste && x->tc->format == RHI_FMT_RGBA8_UNORM &&
           rd__aura_move_paste_why(x->d, x->textured) == RD_AM_WHY_MOVED &&
           rd__aura_move_gain_ok(x->p->rgba);
}

void rd__aura_move_key_of(RdPipeKeyInt *k)
{
    k->fs = RD_FS_FX_FRAME;
    k->gs.blend = RD_BLEND_LERP_AS;
    /* both bits: CONSTLERP makes the source factor ONE (the shader's term
       is premultiplied), ONEPASS with A the destination's 1 - c0.a and
       the alpha by the constant (rd_pipeline.c blendState).  ONEPASS alone
       is the one-pass blend's colour pass, SRC_ALPHA: the premultiplied
       term weighted again, (Cs a) a + Cd (1 - a), the Pixel 4 XL's
       self-test's 0B0E1125 for 1F272625 */
    k->gs.nodual = (uint8_t)(RD_NODUAL_ONEPASS | RD_NODUAL_CONSTLERP);
    k->gs.colorMask = 0xFu;
}

uint32_t rd__aura_move_flags(void)
{
    /* the sabotage: no factor output, so Cs whole and c0.a As / 255: Cs
       added unweighted over Cd (1 - As / 255) */
    return s_am.sabotageNow ? 0u : (uint32_t)RD_FXF_AS_FACTOR;
}

void rd__aura_move_paste_note(bool drawn, uint32_t w, uint32_t h)
{
    if (!s_am.inSelftest) {
        s_am.pasteDue = false;
    }
    note(drawn ? RD_AM_WHY_MOVED : RD_AM_WHY_PIPE, w, h);
}

uint32_t rd__aura_move_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!amTestWanted() || !g_rd.fs[RD_FS_FX_FRAME].id || rd__uber_on()) {
        return n;
    }
    RdPipeKeyInt k = rd__mblur_spec_general_key();
    rd__aura_move_key_of(&k);
    return rd__add_pipe_key(out, max, n, &k);
}

void rd__aura_move_replay(uint32_t *moved, uint32_t *kept, int *why)
{
    const bool now = s_am.rReplay == g_rd.replayCounter;
    *moved = now ? s_am.rMoved : 0u;
    *kept = now ? s_am.rKept : 0u;
    *why = now ? s_am.rWhy : RD_AM_WHY_MOVED;
}

int rd__aura_move_replay_break(int *list, uint32_t *cmd)
{
    if (!s_am.ran || s_am.ranReplay != g_rd.replayCounter ||
        s_am.planReplay != g_rd.replayCounter) {
        return -1;
    }
    *list = s_am.plan.resolveList;
    *cmd = s_am.plan.resolveIdx;
    return s_am.plan.kind;
}

void rd__aura_move_counts(uint64_t *moved, uint64_t *kept)
{
    *moved = s_am.moved;
    *kept = s_am.kept;
}

int rd__aura_move_line_text(char *buf, size_t n, uint64_t moved,
                            const uint64_t why[RD_AM_WHY_COUNT], uint32_t w, uint32_t h)
{
    char whyText[600] = "";
    size_t at = 0;
    uint64_t kept = 0;
    for (int i = 1; i < RD_AM_WHY_COUNT; i++) {
        kept += why[i];
        if (!why[i]) {
            continue;
        }
        const int m = snprintf(whyText + at, sizeof(whyText) - at, "%s%llu %s", at ? ", " : " (",
                               (unsigned long long)why[i], kWhy[i]);
        if (m < 0 || (size_t)m >= sizeof(whyText) - at) {
            break;
        }
        at += (size_t)m;
    }
    /* no passes claimed: the paste begins its own pass (rd_aura_move.h) */
    return snprintf(buf, n,
                    "window: aura move: %llu auras with the small passes at the shadow break and "
                    "the paste by the one-pass blend, %llu kept the break%s%s (%ux%u)",
                    (unsigned long long)moved, (unsigned long long)kept, whyText, at ? ")" : "", w,
                    h);
}

void rd__aura_move_line(void)
{
    const uint64_t moved = __atomic_exchange_n(&s_blk.moved, 0, __ATOMIC_RELAXED);
    uint64_t why[RD_AM_WHY_COUNT];
    uint64_t kept = 0;
    for (int i = 0; i < RD_AM_WHY_COUNT; i++) {
        why[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
        kept += i ? why[i] : 0u;
    }
    if (moved + kept == 0 || (moved == 0 && why[RD_AM_WHY_OFF] == kept)) {
        return;
    }
    char line[1200];
    (void)rd__aura_move_line_text(line, sizeof(line), moved, why,
                                  __atomic_load_n(&s_blk.w, __ATOMIC_RELAXED),
                                  __atomic_load_n(&s_blk.h, __ATOMIC_RELAXED));
    fprintf(stderr, "%s\n", line);
}

/* ------------------------------------------------------------ the self-test
 * A frame of its own: list 0 draws an 8 x 8 grid of bright cells into
 * DISPLAY, their alpha 0 to 128 (no depth), and an 8 x 8 grid of dark cells
 * into SCENE (cleared, its depth too); list 8 is an aura paste (LERP As,
 * RGBAQ (64, 64, 64, 128) as the game's, DISPLAY's RGBA view, bilinear)
 * over SCENE.  Replayed with the
 * form off (the snapshot) and on, MSAA held off; SCENE read at a 16 x 16 grid
 * of texels.  It passes when the replay with the form on drew the paste by
 * it, the one with it off did not, and every channel (alpha too) is within
 * RD_AM_GATE_LEVELS.  The sabotage (no factor output: As / 255) halves every
 * factor: the cells at As 128 show half the contrast (at least 70 levels). */
#define AM_CELLS 8
#define AM_GRID 16
#define AM_SAMPLES (AM_GRID * AM_GRID)

static bool amSprite(RdFrame *f, int list, int32_t ox, int32_t oy, int32_t x0, int32_t y0,
                     int32_t x1, int32_t y1, const uint8_t rgba[4])
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    for (int k = 0; k < 2; k++) {
        v[k].x = (ox + (k ? x1 : x0)) * 16;
        v[k].y = (oy + (k ? y1 : y0)) * 16;
        v[k].q = 1.0f;
        memcpy(v[k].rgba, rgba, 4);
    }
    RdCmd *c = rd__st_push(f, list, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_SPRITES;
        c->b[1] = RD_SPACE_FULLFRAME;
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = 2;
    }
    return c != NULL;
}

static bool amFlat(RdFrame *f, int list)
{
    return rd__st_push(f, list, RDC_TEXTURE_OFF) && rd__st_push1(f, list, RDC_ABE, 0) &&
           rd__st_test(f, list, RD_TEST_Z_ALWAYS) &&
           rd__st_push1(f, list, RDC_ZWRITE, RD_ZWRITE_OFF) && rd__st_push1(f, list, RDC_FBA, 0) &&
           rd__st_push1(f, list, RDC_SHADE, 0);
}

static bool amCells(RdFrame *f, uint32_t w, uint32_t h, int bright)
{
    const int32_t ox = 2048 - (int32_t)(w / 2), oy = 2048 - (int32_t)(h / 2);
    bool ok = true;
    for (int cell = 0; ok && cell < AM_CELLS * AM_CELLS; cell++) {
        const int cx = cell % AM_CELLS, cy = cell / AM_CELLS;
        uint8_t rgba[4] = {(uint8_t)((cell * 3) % 40), (uint8_t)((cell * 5) % 30),
                           (uint8_t)((cell * 11) % 45), 0x40};
        if (bright) {
            rgba[0] = (uint8_t)(200 + (cell * 7) % 56);
            rgba[1] = (uint8_t)(255 - (cell * 5) % 50);
            rgba[2] = (uint8_t)(210 + (cell * 3) % 46);
            /* 0 to 128: every factor from none to whole, 128 most often */
            rgba[3] = (uint8_t)(cell % 3 == 0 ? 128 : (cell * 37) % 129);
        }
        ok = amSprite(f, 0, ox, oy, (int32_t)((uint32_t)cx * w / AM_CELLS),
                      (int32_t)((uint32_t)cy * h / AM_CELLS),
                      (int32_t)((uint32_t)(cx + 1) * w / AM_CELLS),
                      (int32_t)((uint32_t)(cy + 1) * h / AM_CELLS), rgba);
    }
    return ok;
}

static bool amBuildFrame(RdFrame *f, uint32_t scene, uint32_t display, uint32_t w, uint32_t h,
                         uint32_t dw, uint32_t dh)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    RdCmd *c = rd__st_push(f, 0, RDC_TARGET);
    if (c) {
        c->u[0] = display;
        c->u[1] = 0;
        c->u[2] = (dw & 0xFFFF) | ((dh & 0xFFFF) << 16);
        c->b[0] = RD_TARGET_OFFSET;
    }
    bool ok = c && amFlat(f, 0) && amCells(f, dw, dh, 1) && rd__st_target(f, 0, scene, w, h);
    c = rd__st_push(f, 0, RDC_CLEAR);
    if (c) {
        c->u[0] = scene;
        c->b[0] = 0x08;
        c->b[1] = 0x10;
        c->b[2] = 0x18;
        c->b[3] = 0x40;
        c->b[4] = 1;
        c->u[1] = 0;
    }
    ok = ok && c && amFlat(f, 0) && amCells(f, w, h, 0);
    /* list 8: the paste's state and sprite (pasteFeedBackAreaToFB's, with
       DISPLAY for FEED128) */
    const RdTex view = rd_target_texture((RdTarget){display}, RD_VIEW_RGBA);
    ok = ok && view.id && rd__st_target(f, RD_AURA_LIST, scene, w, h) && amFlat(f, RD_AURA_LIST) &&
         rd__st_push1(f, RD_AURA_LIST, RDC_PABE, 0);
    c = rd__st_push(f, RD_AURA_LIST, RDC_ALPHA);
    if (c) {
        c->b[0] = RD_BLEND_LERP_AS_ALT;
        c->b[1] = 0;
    }
    ok = ok && c;
    c = rd__st_push(f, RD_AURA_LIST, RDC_TEXTURE);
    if (c) {
        c->u[0] = view.id;
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    ok = ok && c;
    c = rd__st_push(f, RD_AURA_LIST, RDC_FILTER);
    if (c) {
        c->b[0] = RD_FILTER_LINEAR;
        c->b[1] = RD_FILTER_LINEAR;
    }
    ok = ok && c && rd__st_push1(f, RD_AURA_LIST, RDC_ABE, 1);
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    p.src = display;
    p.dst = scene;
    p.srcView = RD_VIEW_RGBA;
    /* pasteFeedBackAreaToFB's RGBAQ (64, 64, 64, 128): Cs half the texel */
    p.rgba[0] = p.rgba[1] = p.rgba[2] = (uint8_t)RD_AM_RGBAQ_MAX;
    p.rgba[3] = 0x80;
    p.blend = RD_BLEND_LERP_AS_ALT;
    p.abe = 1;
    p.exactInt = 1;
    p.rect[0] = (float)(0x8000 - (int32_t)w * 8 - 4);
    p.rect[1] = (float)(0x8000 - (int32_t)h * 8 - 4);
    p.rect[2] = p.rect[0] + (float)(w * 16);
    p.rect[3] = p.rect[1] + (float)(h * 16);
    p.uv[0] = 4.0f;
    p.uv[1] = 4.0f;
    p.uv[2] = (float)(4 + dw * 16);
    p.uv[3] = (float)(4 + dh * 16);
    p.scalar[0] = 1024.0f;
    p.scalar[1] = 1024.0f;
    p.scalar[2] = 1.0f;
    p.lutOffset = ~0u;
    c = rd__st_push(f, RD_AURA_LIST, RDC_POST_STUB);
    if (c) {
        c->b[0] = RD_POST_AURA;
        c->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
        c->u[2] = (uint32_t)sizeof(p);
    }
    return ok && c;
}

static struct {
    RhiTexture tex;
    RhiState state;
} s_amRead;

static bool amRun(const RdFrame *f, RdTargetRec *t, bool on, uint8_t px[AM_SAMPLES * 4],
                  uint32_t *drawn)
{
    s_am.inSelftest = true;
    s_am.selfOn = on;
    s_am.sabotageNow = on && rd__aura_move_env() == 2;
    const bool ok = rd__replay_frame(f, 0, false);
    uint32_t kept = 0;
    int why = RD_AM_WHY_MOVED;
    rd__aura_move_replay(drawn, &kept, &why);
    s_am.inSelftest = false;
    s_am.selfOn = false;
    s_am.sabotageNow = false;
    if (!ok) {
        return false;
    }
    if (!s_amRead.tex.id) {
        s_amRead.tex = rhi_create_texture(&(RhiTextureDesc){AM_SAMPLES, 1, 1, t->format,
                                                            RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC,
                                                            "rd aura move self-test", 0});
        s_amRead.state = RHI_STATE_UNDEFINED;
        if (!s_amRead.tex.id) {
            return false;
        }
    }
    RhiCommandList cl = rhi_begin_commands();
    if (!cl.id) {
        return false;
    }
    rd__transition(cl, t->color, &t->colorState, RHI_STATE_COPY_SRC);
    rd__transition(cl, s_amRead.tex, &s_amRead.state, RHI_STATE_COPY_DST);
    for (uint32_t k = 0; k < AM_SAMPLES; k++) {
        const uint32_t gx = k % AM_GRID, gy = k / AM_GRID;
        const uint32_t x = (2u * gx + 1u) * t->tw / (2u * AM_GRID);
        const uint32_t y = (2u * gy + 1u) * t->th / (2u * AM_GRID);
        rhi_cmd_copy_texture(cl, t->color, (RhiRect){(int32_t)x, (int32_t)y, 1, 1}, s_amRead.tex,
                             (int32_t)k, 0);
    }
    rhi_end_commands(cl);
    rhi_submit(cl);
    return rd__read_rhi_texture(s_amRead.tex, &s_amRead.state, AM_SAMPLES, 1, px, AM_SAMPLES * 4u);
}

static bool amFail(int test, const char *words)
{
    s_am.test = test;
    snprintf(s_am.words, sizeof(s_am.words), "%s", words);
    rd__log("aura move: off for the run (self-test %s): every aura keeps its break", s_am.words);
    return false;
}

bool rd__aura_move_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !amTestWanted()) {
        return true; /* not asked here, nor a release candidate's bench: nothing to check */
    }
    if (g_rd.profile.fxDstLocal && g_rd.fs[RD_FS_FX_LOCAL].id && g_rd.layoutLocal.id) {
        s_am.test = 2;
        snprintf(s_am.words, sizeof(s_am.words),
                 "not applicable: the paste reads SCENE by the local read in the open pass");
        rd__log("aura move: not applicable here (%s)", s_am.words);
        return true;
    }
    if (!g_rd.profile.fxPlan || !g_rd.fs[RD_FS_FX_FRAME].id || rd__uber_on() ||
        g_rd.dstMode != RD_BLEND_EXACT_OFF) {
        return amFail(0, "not run: no frame-size plan, no fx_frame_ps, or a blend in the shader");
    }
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id, display = rd_target(RD_TARGET_DISPLAY).id;
    RdTargetRec *t = rd__target_rec(scene);
    const RdTargetRec *dt = rd__target_rec(display);
    if (!t || !dt || !t->withDepth || !t->color.id || t->format != RHI_FMT_RGBA8_UNORM ||
        !dt->color.id) {
        return amFail(0, "not run: no SCENE or DISPLAY target");
    }
    static RdFrame f;
    if (!amBuildFrame(&f, scene, display, t->w, t->h, dt->w, dt->h)) {
        rd__frame_free(&f);
        return amFail(0, "not run: could not build its frame");
    }
    static uint32_t owed[RD_MAX_TARGETS];
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        const RdTargetRec *o = &g_rd.targets[i];
        owed[i] = rd__target_live(o) && o->clearPending ? o->color.id : 0u;
    }
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    static uint8_t px0[AM_SAMPLES * 4], px1[AM_SAMPLES * 4];
    uint32_t drawn0 = 0, drawn1 = 0;
    const bool ran = amRun(&f, t, false, px0, &drawn0) && amRun(&f, t, true, px1, &drawn1);
    g_rd.msaaBlocked = wasBlocked;
    rd__frame_free(&f);
    if (s_amRead.tex.id) {
        rhi_destroy_texture(s_amRead.tex);
    }
    s_amRead.tex = (RhiTexture){0};
    t->clearPending = 1;
    RdTargetRec *dd = rd__target_rec(display);
    if (dd) {
        dd->clearPending = 1;
    }
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *o = &g_rd.targets[i];
        if (owed[i] && rd__target_live(o) && o->color.id == owed[i]) {
            o->clearPending = 1;
        }
    }
    if (!ran) {
        return amFail(0, "not run: a replay or the readback failed");
    }
    int first = -1, differ = 0, wide = 0, largest = 0;
    for (int k = 0; k < AM_SAMPLES; k++) {
        int d = 0;
        for (int ch = 0; ch < 4; ch++) {
            const int e = abs((int)px0[k * 4 + ch] - (int)px1[k * 4 + ch]);
            d = e > d ? e : d;
        }
        differ += d > 0;
        largest = d > largest ? d : largest;
        if (d > (int)RD_AM_GATE_LEVELS) {
            wide++;
            first = first < 0 ? k : first;
        }
    }
    if (wide == 0 && drawn1 >= 1u && drawn0 == 0u) {
        s_am.test = 1;
        snprintf(s_am.words, sizeof(s_am.words),
                 "passed: %d of %d texels of %ux%u differ, the largest by %d", differ, AM_SAMPLES,
                 t->tw, t->th, largest);
        rd__log("aura move: %s (self-test %s level; As 0 to 128, the gate %u)",
                rd__aura_move_asked() ? "on" : "off by default, the bench's priced row may draw it",
                s_am.words, RD_AM_GATE_LEVELS);
        return true;
    }
    char words[200];
    if (wide) {
        const uint8_t *a = px0 + first * 4, *b = px1 + first * 4;
        snprintf(words, sizeof(words),
                 "failed at texel %d of %d (%d beyond %u level, the largest by %d): "
                 "%02X%02X%02X%02X for %02X%02X%02X%02X%s",
                 first, AM_SAMPLES, wide, RD_AM_GATE_LEVELS, largest, b[0], b[1], b[2], b[3], a[0],
                 a[1], a[2], a[3], rd__aura_move_env() == 2 ? "; ICO_RD_AURA_MOVE=sabotage" : "");
    } else {
        snprintf(words, sizeof(words),
                 "failed: the paste not drawn as asked (%u by the form on, %u off)", drawn1,
                 drawn0);
    }
    return amFail(0, words);
}
