/* rd_try_rows.c: the rc bench's experiment rows (rd_try_rows.h) */
#include "rd_try_rows.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_bench.h"     /* the crack fill's switch saved and put back (PASTE_CRACK) */
#include "rd_fog_ztest.h" /* FZT_ON, FZT_OFF: the unit's switch */
#include "rd_lamps.h"
#include "rd_replay.h"
#include "rd_start_checks.h" /* rd__checks_open: no row inside a check */
#include "rd_vol_empty.h"    /* VOL_EMPTY: the unit's self-test */
#include "rd_vtx_price.h"    /* L0_ONE, L3_ONE: the passes' draws */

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
    [RD_TR_V124_VOL_ZFAIL] = "v124: the shadow volumes counted on depth fail: every strip (exact)",
    [RD_TR_V124_VOL_ZFAIL_AUTO] =
        ("v124: the shadow volumes counted on depth fail: the strips the count favours "
         "(exact)"),
    [RD_TR_V124_COMP_BOX] =
        "v124: the shadow composites over the last shadow box (priced: the picture can change)",
    [RD_TR_V124_ZW_LATE] = ("v124: list 0: the alpha-tested passes that write depth drawn twice, "
                            "the repeat late (exact)"),
    [RD_TR_V124_ZW_EARLY] = ("v124: list 0: the alpha-tested passes that write depth drawn twice, "
                             "the repeat early (exact)"),
    [RD_TR_V124_ZW_NONE] =
        "v124: list 0: the alpha-tested passes that write depth not drawn (priced)",
    [RD_TR_V124_B_NONE] = "v124: list 0: the alpha-test splits' second passes not drawn (priced)",
    [RD_TR_V124_VOL_EMPTY] = ("v124: the shadow prisms that hold no scene point left out, measured "
                              "on the frame (exact)"),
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
    case RD_TR_V124_VOL_ZFAIL: /* the shadow: list 3 */
    case RD_TR_V124_VOL_ZFAIL_AUTO:
    case RD_TR_V124_COMP_BOX:
        return listActions[3] != 0u;
    case RD_TR_V124_VOL_EMPTY: /* the shadow, where the unit's self-test passed */
        return listActions[3] != 0u && rd__vol_empty_test_state(NULL) == 1;
    case RD_TR_V124_ZW_LATE: /* the world lists' passes */
    case RD_TR_V124_ZW_EARLY:
    case RD_TR_V124_ZW_NONE:
    case RD_TR_V124_B_NONE:
        return listActions[0] != 0u || listActions[1] != 0u || listActions[2] != 0u;
    default:
        return false;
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
    return k == RD_TR_V124_FZT_ON || k == RD_TR_V124_FZT_OFF || k == RD_TR_V124_VOL_ZFAIL ||
           k == RD_TR_V124_VOL_ZFAIL_AUTO || k == RD_TR_V124_ZW_LATE || k == RD_TR_V124_ZW_EARLY ||
           k == RD_TR_V124_VOL_EMPTY;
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

/* ------------------- list 0's passes with a discard (v124: ZW_LATE, ZW_EARLY, ZW_NONE, B_NONE) */

int rd__tr_l0_drop(void)
{
    const int k = rd__tr_forced();
    if (k < RD_TR_V124_ZW_LATE || k > RD_TR_V124_B_NONE || rd__checks_open()) {
        return 0; /* none, or inside a start-up check's replays (the tests' word is read from the
                     start): a check's picture is drawn as its unit draws it */
    }
    return k == RD_TR_V124_ZW_NONE   ? 1
           : k == RD_TR_V124_B_NONE  ? 2
           : k == RD_TR_V124_ZW_LATE ? 3
                                     : 4;
}
