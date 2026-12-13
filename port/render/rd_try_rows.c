/* rd_try_rows.c: the rc bench's experiment rows (rd_try_rows.h) */
#include "rd_try_rows.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_bench.h"     /* the crack fill's switch saved and put back (PASTE_CRACK) */
#include "rd_flat_hw.h"   /* FLAT_REFUSED: the unit's refused state */
#include "rd_fog_ztest.h" /* FZT_ON, FZT_OFF: the unit's switch */
#include "rd_lamps.h"
#include "rd_replay.h"
#include "rd_vtx_price.h" /* L0_ONE, L3_ONE: the passes' draws */

/* rd_core.c: a named target made again at the scale in force (the bench's
   thread, the render thread idle); every named target so is rd__targets_remake */
void rd__target_remake_one(int named);
/* rd_lamps.c: dst's depth taken down from sc's (depth_down_ps), a pass of
   its own stamped as target id's */
void rd__lamps_lowres_bench(int on);
bool rd__lamps_depth_down(Replay *r, RdTargetRec *dst, RdTargetRec *sc, uint32_t id);
static const char *const k_names[RD_TR_ROWS] = {
    [RD_TR_AURA_GS] =
        "tryrev: the aura's work buffer at the game's size (priced: the picture changes)",
    [RD_TR_FADE_FOLD] =
        "tryrev: list 11's fade folded into the reduction (priced: the picture changes)",
    [RD_TR_RES_85] =
        "tryrev: the scene at 0.85 of its size, upscaled (priced: the picture changes)",
    [RD_TR_RES_75] =
        "tryrev: the scene at 0.75 of its size, upscaled (priced: the picture changes)",
    [RD_TR_GLOW_LOWRES] =
        "tryrev: the glow's WORK2 at the game's size (priced: the picture changes)",
    [RD_TR_FOG_HALF] =
        "tryrev: the fog at half size, a depth-aware upsample (priced: the picture changes)",
    [RD_TR_FOG_QUARTER] =
        "tryrev: the fog at quarter size, a depth-aware upsample (priced: the picture changes)",
    [RD_TR_V124_VOL_HALF] =
        "v124: the shadow volumes under a half-width half-height scissor (priced)",
    [RD_TR_V124_PASTE_CRACK] =
        "v124: the glow paste and the crack fill not drawn together (priced)",
    [RD_TR_V124_TINT] = "v124: the fog's flat tint not drawn (priced)",
    [RD_TR_V124_L0_ONE] = ("v124: list 0's pass with one draw kept under a one-pixel scissor, the "
                           "rest not drawn (priced)"),
    [RD_TR_V124_L3_ONE] = ("v124: list 3's pass with one draw kept under a one-pixel scissor, the "
                           "rest not drawn (priced)"),
    [RD_TR_V124_FZT_ON] = "v124: the fog by the depth test on (exact)",
    [RD_TR_V124_FZT_OFF] = "v124: the fog by the depth test off (exact)",
    [RD_TR_V125_LISTS12] = "v125: lists 1 and 2 not drawn (a bound, priced: the picture changes)",
    [RD_TR_V125_L2_SECOND] = "v125: list 2's blended second passes not drawn (a bound, priced)",
    [RD_TR_V125_L2_LARGEST] = "v125: list 2's largest blended draw not drawn (a bound, priced)",
    [RD_TR_V125_FPS_PLAIN] = "v125: the frame rate counter drawn plain (priced)",
    [RD_TR_V125_FPS_OUTLINE] = "v125: the frame rate counter drawn with the menu outline (priced)",
    [RD_TR_V125_FLAT_REFUSED] =
        "v125: untextured sprites by sprite_flat_ps where its self-test refused it (exact)",
    [RD_TR_V125_GUARD_OFF] = "v125: no second-source guard (a bound, priced: the picture differs "
                             "on a device with the fault)",
    [RD_TR_V125_GUARD_1] = "v125: second-source guard level 1, a scratch pass first (exact)",
    [RD_TR_V125_GUARD_2] = "v125: second-source guard level 2, a list's first pass (exact)",
    [RD_TR_V125_GUARD_3] = "v125: second-source guard level 3, every such pass (exact)",
    [RD_TR_V125_GUARD_4] = "v125: second-source guard level 4, D32F cleared (exact)",
};

static struct {
    int force;            /* the bench's row, -1 none */
    int env;              /* ICO_RD_TRY_ROW's, -1 none, -2 not read */
    float scale;          /* the scale rows' factor in force (1 none) */
    uint32_t depthReplay; /* the replay AURA_WORK's depth was taken down in (+1) */
    uint32_t countReplay; /* the replay the scale and glow rows were counted in (+1) */
    uint64_t moved, fills, dropped, folded, remade; /* since the start */
    bool saidAura, saidDrop, saidFold;
} s_tr = {.force = -1, .env = -2, .scale = 1.0f};

const char *rd__tr_name(int k)
{
    return k >= 0 && k < RD_TR_ROWS ? k_names[k] : "";
}

static bool s_first; /* the bench's rows chosen by ROWS: offered first */

/* this release's rows' switch (the crack fill off and back), at the file's end */
static void v124Switch(int was, int now);
/* the next release's rows' offers (v125), at the file's end */
static bool v125Offer(int k, const uint32_t listActions[RD_LIST_COUNT]);

void rd__tr_first(bool first)
{
    s_first = first;
}

bool rd__tr_first_get(void)
{
    return s_first;
}

int rd__tr_forced(void)
{
    if (s_tr.force >= 0) {
        return s_tr.force;
    }
    if (s_tr.env == -2) {
        const char *e = getenv("ICO_RD_TRY_ROW"); /* the tests' word: the row's index */
        const int k = e && e[0] >= '0' && e[0] <= '9' ? atoi(e) : -1;
        s_tr.env = k >= 0 && k < RD_TR_ROWS ? k : -1;
        if (s_tr.env >= 0) {
            rd__log("try rows: %s in force by ICO_RD_TRY_ROW (the tests' word)", k_names[s_tr.env]);
        }
    }
    return s_tr.env;
}

static float rowScale(int k)
{
    return k == RD_TR_RES_85 ? 0.85f : k == RD_TR_RES_75 ? 0.75f : 1.0f;
}

float rd__tr_scene_factor(void)
{
    /* the bench's own factor (set around its remake), else the tests' word */
    return s_tr.force >= 0 ? s_tr.scale : rowScale(rd__tr_forced());
}

bool rd__tr_aura_gs(void)
{
    return rd__tr_forced() == RD_TR_AURA_GS;
}

void rd__tr_force(int k)
{
    const int was = s_tr.force;
    if (k == was) {
        return;
    }
    s_tr.force = k >= 0 && k < RD_TR_ROWS ? k : -1;
    if (!g_rd.hasDevice) {
        return;
    }
    /* AURA_WORK made again at the size the row asks (and back) */
    if ((was == RD_TR_AURA_GS) != (s_tr.force == RD_TR_AURA_GS)) {
        rd__target_remake_one(RD_TARGET_AURA_WORK);
        s_tr.depthReplay = 0;
    }
    v124Switch(was, s_tr.force); /* this release's rows (at the file's end) */
    /* the second-source guard's level a row asks (and back to the flat
       self-test's) */
    {
        const bool wasGuard = was >= RD_TR_V125_GUARD_OFF && was <= RD_TR_V125_GUARD_4;
        const bool nowGuard =
            s_tr.force >= RD_TR_V125_GUARD_OFF && s_tr.force <= RD_TR_V125_GUARD_4;
        if (nowGuard) {
            rd__flat_hw_guard_row(s_tr.force - RD_TR_V125_GUARD_OFF);
        } else if (wasGuard) {
            rd__flat_hw_guard_row(-1);
        }
    }
    /* WORK2 at the game's size (the lamps' LOWRES) and back */
    if ((was == RD_TR_GLOW_LOWRES) != (s_tr.force == RD_TR_GLOW_LOWRES)) {
        rd__lamps_lowres_bench(s_tr.force == RD_TR_GLOW_LOWRES);
    }
    /* the scene's scale: every named target made again at it (and back) */
    const float f = rowScale(s_tr.force);
    if (f != s_tr.scale) {
        s_tr.scale = f;
        if (rd__apply_display()) {
            rd__targets_remake();
            rd__fog_scene_remade(); /* a new SCENE size: the fog's probe and self-test */
            s_tr.remade++;
            rd__log("try rows: the scene at %g of its size: targets remade at scene %gx%g (the "
                    "rc bench's row)",
                    (double)f, (double)g_rd.sceneSx, (double)g_rd.sceneSy);
        }
    }
}

bool rd__tr_offer(int k, const uint32_t listActions[RD_LIST_COUNT])
{
    const RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const bool above = sc && (sc->sx > 1.0f || sc->sy > 1.0f);
    switch (k) {
    case RD_TR_AURA_GS:
        return above && listActions[8] != 0u;
    case RD_TR_FADE_FOLD:
        return listActions[11] != 0u;
    case RD_TR_RES_85:
    case RD_TR_RES_75:
        return above;
    case RD_TR_GLOW_LOWRES:
        return above && listActions[7] != 0u;
    case RD_TR_FOG_HALF: /* the fog: a list 4 post sprite */
    case RD_TR_FOG_QUARTER:
        return above && listActions[4] != 0u;
    case RD_TR_V124_VOL_HALF: /* the shadow: list 3 */
        return listActions[3] != 0u;
    case RD_TR_V124_PASTE_CRACK: /* the glow (list 7); the crack fill above 1x alone */
        return above && listActions[7] != 0u;
    case RD_TR_V124_TINT: /* the fog (list 4) */
        return above && listActions[4] != 0u;
    case RD_TR_V124_L0_ONE:
        return listActions[0] != 0u;
    case RD_TR_V124_L3_ONE:
        return listActions[3] != 0u;
    case RD_TR_V124_FZT_ON: /* the fog above 1x, where the unit's self-test passed */
    case RD_TR_V124_FZT_OFF:
        return above && listActions[4] != 0u && rd__fog_zt_test_state(NULL) == 1;
    default:
        return v125Offer(k, listActions); /* the v125 rows (at the file's end) */
    }
}

bool rd__tr_aura_depth(Replay *r, DrawSetup *ds)
{
    /* the scale and glow rows: counted once a replay drawn under them (every
       draw's bind passes here) */
    const int f = s_tr.force;
    if ((f == RD_TR_RES_85 || f == RD_TR_RES_75 || f == RD_TR_GLOW_LOWRES ||
         f == RD_TR_V124_PASTE_CRACK) &&
        s_tr.countReplay != g_rd.replayCounter + 1u) {
        s_tr.countReplay = g_rd.replayCounter + 1u;
        if (f == RD_TR_V124_PASTE_CRACK ? true
            : f == RD_TR_GLOW_LOWRES    ? rd__lamps_lowres_on()
                                        : s_tr.scale != 1.0f) {
            g_rdPerf.rowReplaced++; /* a replay at the row's size */
        }
    }
    if (!rd__tr_aura_gs() || !ds) {
        return false;
    }
    const uint32_t id = rd_target(RD_TARGET_AURA_WORK).id;
    RdTargetRec *aw = rd__target_rec(id);
    if (!aw || ds->tc != aw) {
        return false;
    }
    RdTargetRec *td = ds->tdId ? rd__target_rec(ds->tdId) : NULL;
    if (!td || td == aw || (td->tw == aw->tw && td->th == aw->th)) {
        return true; /* no depth, or one of AURA_WORK's size already */
    }
    bool ok = aw->withDepth && aw->depth.id && !ds->dateStencil && !r->dateStNow;
    if (ok && s_tr.depthReplay != g_rd.replayCounter + 1u) {
        ok = rd__lamps_depth_down(r, aw, td, id);
        if (ok) {
            s_tr.depthReplay = g_rd.replayCounter + 1u;
            s_tr.fills++;
        }
    }
    if (!ok) {
        ds->tdId = 0; /* the pass cannot pair AURA_WORK with SCENE's larger depth */
        ds->depthFmt = RHI_FMT_UNKNOWN;
        s_tr.dropped++;
        if (!s_tr.saidDrop) {
            s_tr.saidDrop = true;
            rd__log("try rows: a draw into AURA_WORK %ux%u drawn without a depth (%s; reported "
                    "once)",
                    aw->tw, aw->th,
                    !aw->depth.id                     ? "no depth of its own"
                    : ds->dateStencil || r->dateStNow ? "its DATE takes SCENE's stencil"
                                                      : "SCENE's depth not taken down");
        }
        return true;
    }
    aw->zFormat = td->zFormat; /* SCENE's Z format: the draw's FrameCB scale */
    ds->tdId = id;
    s_tr.moved++;
    if (s_tr.force == RD_TR_AURA_GS) {
        g_rdPerf.rowReplaced++; /* the bench's count of the draws moved */
    }
    if (!s_tr.saidAura) {
        s_tr.saidAura = true;
        rd__log("try rows: the aura's work buffer at the game's size: AURA_WORK %ux%u with its "
                "own depth taken down from SCENE's %ux%u (depth_down_ps), in place of %ux%u "
                "(replay %u, reported once)",
                aw->tw, aw->th, td->tw, td->th, td->tw, td->th, (unsigned)g_rd.replayCounter);
    }
    return true;
}

bool rd__tr_fade_take(uint32_t sprites)
{
    if (rd__tr_forced() != RD_TR_FADE_FOLD) {
        return false;
    }
    s_tr.folded += sprites;
    if (s_tr.force == RD_TR_FADE_FOLD) {
        g_rdPerf.rowReplaced += sprites; /* the bench's count of the sprites folded */
    }
    if (!s_tr.saidFold) {
        s_tr.saidFold = true;
        rd__log("try rows: list 11's fade folded into the reduction past the two-step refusal: %u "
                "sprites (replay %u, reported once)",
                (unsigned)sprites, (unsigned)g_rd.replayCounter);
    }
    return true;
}

bool rd__tr_bench_row(void)
{
    return s_tr.force >= 0;
}

int rd__tr_text(char *out, size_t cap)
{
    if (s_tr.moved + s_tr.dropped + s_tr.folded + s_tr.remade == 0u) {
        return rd__tr_fog_text(out, cap);
    }
    return snprintf(out, cap,
                    "try rows: aura draws moved %llu (depth taken down %llu, dropped %llu), fade "
                    "sprites folded %llu, scene remade %llu",
                    (unsigned long long)s_tr.moved, (unsigned long long)s_tr.fills,
                    (unsigned long long)s_tr.dropped, (unsigned long long)s_tr.folded,
                    (unsigned long long)s_tr.remade);
}

/* ---------------------------------------------- this release's rows (v124) */

static struct {
    uint32_t crack; /* PASTE_CRACK: the crack fill's switch before it (rd__crack_fill_bench_save) */
    uint64_t halved; /* VOL_HALF: the volume draws scissored, since the start */
    bool saidHalf, saidPaste;
} s_v124;

static void v124Switch(int was, int now)
{
    /* L0_ONE, L3_ONE: SCENE's first or second pass to one draw (and back) */
    rd__vtxp_one(now == RD_TR_V124_L0_ONE ? 1 : now == RD_TR_V124_L3_ONE ? 2 : 0);
    /* FZT_ON, FZT_OFF: the unit forced (and back to its default) */
    if (now == RD_TR_V124_FZT_ON || now == RD_TR_V124_FZT_OFF) {
        rd__fog_zt_force(now == RD_TR_V124_FZT_ON ? 1 : 0);
    } else if (was == RD_TR_V124_FZT_ON || was == RD_TR_V124_FZT_OFF) {
        rd__fog_zt_force(-1);
    }
    /* PASTE_CRACK: the crack fill off as its own row turns it (and back to
       the switch as it stood); the paste's commands are the bench's knock-out */
    if (was == RD_TR_V124_PASTE_CRACK) {
        rd__crack_fill_bench_restore(s_v124.crack);
    }
    if (now == RD_TR_V124_PASTE_CRACK) {
        s_v124.crack = rd__crack_fill_bench_save();
        rd__crack_fill_set_enabled(false);
        if (!s_v124.saidPaste) {
            s_v124.saidPaste = true;
            rd__log("try rows: %s: the paste's commands knocked out by the bench, the crack fill "
                    "off, the glow's light plan the baseline's (reported once)",
                    k_names[RD_TR_V124_PASTE_CRACK]);
        }
    }
}

RhiRect rd__tr_half_rect(RhiRect sc)
{
    RhiRect h;
    h.w = sc.w / 2u;
    h.h = sc.h / 2u;
    h.x = sc.x + (int32_t)((sc.w - h.w) / 2u);
    h.y = sc.y + (int32_t)((sc.h - h.h) / 2u);
    return h;
}

bool rd__tr_volumes_half(RhiRect *sc)
{
    if (s_tr.force != RD_TR_V124_VOL_HALF || !sc) {
        return false; /* the bench's alone (no tests' word: a price, never a picture to keep) */
    }
    const RhiRect was = *sc;
    *sc = rd__tr_half_rect(was);
    s_v124.halved++;
    g_rdPerf.rowReplaced++; /* the bench's count of the volume draws scissored */
    if (!s_v124.saidHalf) {
        s_v124.saidHalf = true;
        rd__log("try rows: %s: the volumes' scissor %ux%u at %d,%d made %ux%u at %d,%d (replay "
                "%u, reported once)",
                k_names[RD_TR_V124_VOL_HALF], was.w, was.h, (int)was.x, (int)was.y, sc->w, sc->h,
                (int)sc->x, (int)sc->y, (unsigned)g_rd.replayCounter);
    }
    return true;
}

bool rd__tr_glow_pin(void)
{
    return s_tr.force == RD_TR_V124_PASTE_CRACK;
}

/* ------------------------------------------- the fog's flat tint (v124, TINT) */

static uint32_t s_tintSaid; /* the replay its line was said in (+1), 0 not said */

bool rd__tr_exact(int k)
{
    return k == RD_TR_V124_FZT_ON || k == RD_TR_V124_FZT_OFF || k == RD_TR_V125_FLAT_REFUSED ||
           (k >= RD_TR_V125_GUARD_1 && k <= RD_TR_V125_GUARD_4);
}

bool rd__tr_is_tint(int l, int post, bool textured, const RdCmd *c)
{
    /* ZFog.c fogHostDraw: after the table sprite (rd_post RD_POST_FOG, the
       fog's effect in force), the fogOffsetA sprite: untextured, sprites, the
       full frame */
    return l == 4 && post == RD_PERF_POST_FOG && !textured && c->b[0] == RD_PRIM_SPRITES &&
           c->b[1] == RD_SPACE_FULLFRAME;
}

bool rd__tr_tint_skip(Replay *r, const RdCmd *c)
{
    if (s_tr.force != RD_TR_V124_TINT || !r || !c) {
        return false; /* the bench's alone (a price, never a picture to keep) */
    }
    if (!rd__tr_is_tint(rd__replay_list(), r->perfPost, r->st.ds.texEnabled != 0, c)) {
        return false;
    }
    g_rdPerf.rowReplaced++; /* the bench's count of the sprites left out */
    if (!s_tintSaid) {
        s_tintSaid = g_rd.replayCounter + 1u;
        rd__log("try rows: %s: list 4's flat tint at command %u not drawn (replay %u, reported "
                "once)",
                k_names[RD_TR_V124_TINT], (unsigned)g_rdStoreOrd, (unsigned)g_rd.replayCounter);
    }
    return true;
}

/* ------------------------------------------- the next release's rows (v125) */

static struct {
    bool split;        /* L2_SECOND: list 2 has a VU command under the alpha test, blending on */
    int pick;          /* L2_LARGEST: the chosen command's index in list 2, -1 none */
    uint32_t pickMesh; /* its mesh and payload offset (the command's identity at the replay) */
    uint32_t pickOff;
    double pickArea;    /* its box's share of the target, -1 not measured */
    uint32_t pickVerts; /* its mesh's vertices */
    uint32_t blended;   /* list 2's mesh commands with blending on */
    int lastDropped;    /* the passes the last rd__tr_l2_passes took out */
    int saidPick;       /* the pick's line said for this plan */
    bool saidSecond;
    bool fpsDrawer; /* window_bench.c's counter drawer registered */
    bool saidFlat;  /* FLAT_REFUSED's first draw said */
} s_v125 = {.pick = -1, .pickArea = -1.0};

static bool v125Offer(int k, const uint32_t listActions[RD_LIST_COUNT])
{
    switch (k) {
    case RD_TR_V125_LISTS12:
        return listActions[1] != 0u || listActions[2] != 0u;
    case RD_TR_V125_L2_SECOND:
        return listActions[2] != 0u && s_v125.split;
    case RD_TR_V125_L2_LARGEST:
        return listActions[2] != 0u && s_v125.pick >= 0;
    case RD_TR_V125_FPS_PLAIN:
    case RD_TR_V125_FPS_OUTLINE:
        return s_v125.fpsDrawer;
    case RD_TR_V125_FLAT_REFUSED: /* the fog's offset sprite (list 4), list 11's sprites */
        return (listActions[4] != 0u || listActions[11] != 0u) && rd__flat_hw_refused();
    case RD_TR_V125_GUARD_OFF:
    case RD_TR_V125_GUARD_1:
    case RD_TR_V125_GUARD_2:
    case RD_TR_V125_GUARD_3:
    case RD_TR_V125_GUARD_4:
        return rd__flat_hw_guard_level() != 0 &&
               rd__flat_hw_guard_level() != k - RD_TR_V125_GUARD_OFF;
    default:
        return false;
    }
}

void rd__tr_plan(const RdFrame *f, RdTrAreaFn areaFn)
{
    s_v125.split = false;
    s_v125.pick = -1;
    s_v125.pickArea = -1.0;
    s_v125.pickVerts = 0u;
    s_v125.blended = 0u;
    s_v125.saidPick = 0;
    if (!f) {
        return;
    }
    /* the state through lists 0 and 1 to list 2, as the bench's classes
       walk it (rd_bench.c rd_bench_classify) */
    RdStateBlock st = f->startState;
    bool known = false; /* the pick's area measured */
    for (int l = 0; l <= 2 && l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__cmd_is_state(c->type)) {
                (void)rd__apply_state(&st, c);
                continue;
            }
            if (l != 2 || c->type < RDC_MESH || c->type > RDC_GRID || !st.ds.abe) {
                continue;
            }
            s_v125.split |= st.ds.test.ate != 0;
            if (c->type != RDC_MESH) {
                continue;
            }
            s_v125.blended++;
            const RdMeshRec *m = rd__mesh_rec(c->u[0]);
            const double area = areaFn ? areaFn(f, c, &st) : -1.0;
            const uint32_t verts = m ? m->vertexCount : 0u;
            /* a measured box beats none; then the larger box, or (none
               measured) the more vertices; the first of equals */
            const bool better = s_v125.pick < 0 ? true
                                : area >= 0.0   ? !known || area > s_v125.pickArea
                                                : !known && verts > s_v125.pickVerts;
            if (better) {
                s_v125.pick = (int)i;
                s_v125.pickMesh = c->u[0];
                s_v125.pickOff = c->u[1];
                s_v125.pickArea = area;
                s_v125.pickVerts = verts;
                known = area >= 0.0;
            }
        }
    }
}

int rd__tr_l2_pick(double *area, uint32_t *verts)
{
    if (area) {
        *area = s_v125.pickArea;
    }
    if (verts) {
        *verts = s_v125.pickVerts;
    }
    return s_v125.pick;
}

bool rd__tr_l2_second(const RdDrawPass *p)
{
    return p && ((p->modeZ >> 16) & 3u) == 2u && p->key.gs.blend != RD_BLEND_COUNT;
}

int rd__tr_l2_passes(RdDrawPass *dp, int n)
{
    s_v125.lastDropped = 0;
    if (s_tr.force != RD_TR_V125_L2_SECOND || !dp || rd__replay_list() != 2) {
        return n; /* the bench's alone (a price, never a picture to keep) */
    }
    const int m = rd__tr_l2_drop(dp, n);
    s_v125.lastDropped = n - m;
    return m;
}

int rd__tr_l2_drop(RdDrawPass *dp, int n)
{
    int m = 0;
    for (int i = 0; dp && i < n; i++) {
        if (rd__tr_l2_second(&dp[i])) {
            continue;
        }
        if (m != i) {
            dp[m] = dp[i];
        }
        m++;
    }
    return dp ? m : n;
}

void rd__tr_l2_count(void)
{
    if (s_v125.lastDropped <= 0) {
        return;
    }
    g_rdPerf.rowReplaced += (uint32_t)s_v125.lastDropped; /* the passes left out */
    if (!s_v125.saidSecond) {
        s_v125.saidSecond = true;
        rd__log("try rows: %s: %d blended second pass%s of a list 2 draw left out at command %u "
                "(replay %u, reported once)",
                k_names[RD_TR_V125_L2_SECOND], s_v125.lastDropped,
                s_v125.lastDropped == 1 ? "" : "es", (unsigned)g_rdStoreOrd,
                (unsigned)g_rd.replayCounter);
    }
    s_v125.lastDropped = 0;
}

bool rd__tr_l2_skip(const RdCmd *c)
{
    if (s_tr.force != RD_TR_V125_L2_LARGEST || !c || s_v125.pick < 0 || c->type != RDC_MESH ||
        c->u[0] != s_v125.pickMesh || c->u[1] != s_v125.pickOff || rd__replay_list() != 2) {
        return false; /* the bench's alone */
    }
    g_rdPerf.rowReplaced++; /* the command left out */
    if (!s_v125.saidPick) {
        s_v125.saidPick = 1;
        if (s_v125.pickArea >= 0.0) {
            rd__log("try rows: %s: list 2's command %d left out, its box %.1f %% of the target "
                    "(%u vertices), the largest of %u blended mesh draws (replay %u, reported "
                    "once a frame)",
                    k_names[RD_TR_V125_L2_LARGEST], s_v125.pick, s_v125.pickArea * 100.0,
                    (unsigned)s_v125.pickVerts, (unsigned)s_v125.blended,
                    (unsigned)g_rd.replayCounter);
        } else {
            rd__log("try rows: %s: list 2's command %d left out, %u vertices, the most of %u "
                    "blended mesh draws (no box measured; replay %u, reported once a frame)",
                    k_names[RD_TR_V125_L2_LARGEST], s_v125.pick, (unsigned)s_v125.pickVerts,
                    (unsigned)s_v125.blended, (unsigned)g_rd.replayCounter);
        }
    }
    return true;
}

int rd__tr_fps_row(void)
{
    return s_tr.force == RD_TR_V125_FPS_OUTLINE ? 1 : s_tr.force == RD_TR_V125_FPS_PLAIN ? 0 : -1;
}

void rd__tr_fps_drawer(bool on)
{
    s_v125.fpsDrawer = on;
}

void rd__tr_fps_note(void)
{
    if (rd__tr_fps_row() >= 0) {
        g_rdPerf.rowReplaced++; /* a counter drawn under its row */
    }
}

void rd__tr_guard_note(void)
{
    static uint64_t s_last;
    static bool s_said;
    const int k = rd__tr_forced();
    if (k < RD_TR_V125_GUARD_OFF || k > RD_TR_V125_GUARD_4 || !g_rd.hasDevice) {
        s_last = 0;
        return;
    }
    RhiStats st;
    rhi_get_stats(&st);
    /* the passes the row's level decided: without a depth, drawn by the
       second source, since the last replay under the row */
    const uint64_t n =
        s_last && st.dualNoDepthPasses >= s_last ? st.dualNoDepthPasses - s_last : 0u;
    s_last = st.dualNoDepthPasses ? st.dualNoDepthPasses : 1u;
    g_rdPerf.rowReplaced += (uint32_t)n;
    if (n && !s_said) {
        s_said = true;
        rd__log("try rows: %s: %u passes without a depth drawn by the second source since the "
                "replay before (replay %u, reported once)",
                k_names[k], (unsigned)n, (unsigned)g_rd.replayCounter);
    }
}

bool rd__tr_flat_refused(void)
{
    return rd__tr_forced() == RD_TR_V125_FLAT_REFUSED;
}

void rd__tr_flat_note(uint32_t n)
{
    if (!n || !rd__tr_flat_refused()) {
        return;
    }
    g_rdPerf.rowReplaced += n; /* the draws by the entry */
    if (!s_v125.saidFlat) {
        s_v125.saidFlat = true;
        rd__log("try rows: %s: an untextured screen draw by sprite_flat_ps at command %u (replay "
                "%u, reported once)",
                k_names[RD_TR_V125_FLAT_REFUSED], (unsigned)g_rdStoreOrd,
                (unsigned)g_rd.replayCounter);
    }
}
