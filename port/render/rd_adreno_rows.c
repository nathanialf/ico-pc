/* rd_adreno_rows.c: the rc bench's adreno rows (rd_adreno_rows.h says what
 * and why). */
#include "rd_adreno_rows.h"

#include <stdio.h>
#include <string.h>

#include "rd_cost_split.h"  /* rd__cost_split_lost: no row on a start after a lost one */
#include "rd_fx_straight.h" /* rd__fx_straight_on: the motion blur's inside and edge rects */
#include "rd_mblur_pass.h"  /* the constant form, RD_NODUAL_CONSTLERP, rd__mblur_pass_bind */
#include "rd_replay.h"
#include "rd_sheet_fold_draw.h" /* the sheet fold's module (rd__sfd_fs_name) */
#include "rd_sheet_price.h"     /* the sheet fold's price: its blend-off row's walk */
#include "rd_thread.h"          /* rd__stats_here: a probe's draw counted */
#include "shaders_gen.h"        /* ico_find_shader */

/* where a row draws, what its probe draws */
enum { AP_NONE = 0, AP_L0, AP_L3, AP_OPEN, AP_END, AP_MB, AP_BZ };

/* the probe kinds from AK_CONST on index k_mod and k_fs (kind - AK_CONST);
   AK_MB_EDGE draws no probe (the motion blur's own entries, its edge rects
   left out) */
enum {
    AK_NONE = 0,
    AK_EMPTY,
    AK_CONST,
    AK_POINT,
    AK_BIL,
    AK_MB_D1,
    AK_MB_D4,
    AK_MB_S1,
    AK_MB_D1S1,
    AK_MB_FULL,
    AK_MB_NOLERP,
    AK_MB_EDGE,
    AK_REJECT /* RD_REJ_LAYERS full-target layers failing the depth test (rejectDraw) */
};

/* the REJ rows' layers: each a full-target triangle at GS Z 0 (depth 0.0,
   the far end under GEQUAL: no texel of SCENE's depth holds less) under
   the depth test GREATER, Z write off, colour mask 0, the blend off: every
   fragment fails the test, and none could write anything if one passed */
#define RD_REJ_LAYERS 4u

static const struct {
    const char *name; /* under 96 bytes: RdBenchVariant.name */
    uint8_t exact;    /* its picture must be the baseline's */
    uint8_t place;    /* AP_* */
    uint8_t kind;     /* AK_* */
    uint8_t blend;    /* the probe's blend on (the exact form) */
    uint8_t depth;    /* the probe's pass with SCENE's depth attached */
    uint8_t dd;       /* AP_MB: DISPLAY bound as the snapshot too */
    uint8_t pre;      /* AK_REJECT: the LRZ-ending empty draw first */
} k_rows[RD_ADR_ROWS] = {
    [RD_ADR_FRAME_MB] = {"adreno: the motion blur by fx_frame_ps in its swap's pass (the constant "
                         "form's module)",
                         1, AP_NONE, AK_NONE, 0, 0, 0, 0},
    [RD_ADR_CLERP_NOBLEND] = {"adreno: the constant form's motion blur, its blend off, not its "
                              "swap (priced)",
                              0, AP_NONE, AK_NONE, 0, 0, 0, 0},
    [RD_ADR_LRZ_L0] = {"adreno: LRZ ended at list 0's first draw by an empty draw, Z ALWAYS with Z "
                       "write",
                       1, AP_L0, AK_EMPTY, 0, 0, 0, 0},
    [RD_ADR_LRZ_L3] = {"adreno: the same empty draw at list 2's end in SCENE's open pass", 1, AP_L3,
                       AK_EMPTY, 0, 0, 0, 0},
    [RD_ADR_BLEND_NOZ] = {"adreno: lists 0-2's blended draws without their Z write (priced)", 0,
                          AP_NONE, AK_NONE, 0, 0, 0, 0},
    [RD_ADR_PR_CONST_OWN] = {"adreno: one full-target draw in a pass of its own, a constant colour "
                             "(blend on)",
                             1, AP_END, AK_CONST, 1, 0, 0, 0},
    [RD_ADR_PR_POINT_OWN] = {"adreno: one full-target draw in a pass of its own, one point load "
                             "(blend on)",
                             1, AP_END, AK_POINT, 1, 0, 0, 0},
    [RD_ADR_PR_BIL_OWN] = {"adreno: one full-target draw in a pass of its own, one bilinear tap "
                           "(blend on)",
                           1, AP_END, AK_BIL, 1, 0, 0, 0},
    [RD_ADR_PR_POINT_OWN_NB] =
        {"adreno: one full-target draw in a pass of its own, one point load, "
         "blend off",
         0, AP_END, AK_POINT, 0, 0, 0, 0},
    [RD_ADR_PR_POINT_OWN_Z] = {"adreno: one full-target draw in a pass of its own with SCENE's "
                               "depth, one point load",
                               1, AP_END, AK_POINT, 1, 1, 0, 0},
    [RD_ADR_PR_CONST_OPEN] =
        {"adreno: one full-target draw in SCENE's open pass, a constant colour "
         "(blend on)",
         1, AP_OPEN, AK_CONST, 1, 1, 0, 0},
    [RD_ADR_PR_POINT_OPEN] = {"adreno: one full-target draw in SCENE's open pass, one point load "
                              "(blend on)",
                              1, AP_OPEN, AK_POINT, 1, 1, 0, 0},
    [RD_ADR_PR_BIL_OPEN] = {"adreno: one full-target draw in SCENE's open pass, one bilinear tap "
                            "(blend on)",
                            1, AP_OPEN, AK_BIL, 1, 1, 0, 0},
    [RD_ADR_PR_POINT_OPEN_NB] = {"adreno: one full-target draw in SCENE's open pass, one point "
                                 "load, blend off (priced)",
                                 0, AP_OPEN, AK_POINT, 0, 1, 0, 0},
    /* the motion blur's own pass (rd__adreno_mb_draw, rd__adreno_mb_rest) */
    [RD_ADR_MB_CONST] = {"adreno: the motion blur's draw by a constant colour in its pass (priced)",
                         0, AP_MB, AK_CONST, 0, 0, 0, 0},
    [RD_ADR_MB_D1] = {"adreno: the motion blur's draw by one load of DISPLAY (priced)", 0, AP_MB,
                      AK_MB_D1, 0, 0, 0, 0},
    [RD_ADR_MB_D4] = {"adreno: the motion blur's draw by four loads of DISPLAY (priced)", 0, AP_MB,
                      AK_MB_D4, 0, 0, 0, 0},
    [RD_ADR_MB_S1] = {"adreno: the motion blur's draw by one load of its snapshot (priced)", 0,
                      AP_MB, AK_MB_S1, 0, 0, 0, 0},
    [RD_ADR_MB_D1S1] = {"adreno: the motion blur's draw by one load of DISPLAY and one of its "
                        "snapshot (priced)",
                        0, AP_MB, AK_MB_D1S1, 0, 0, 0, 0},
    [RD_ADR_MB_FULL] = {"adreno: the motion blur's draw by its arithmetic at fixed offsets "
                        "(priced)",
                        0, AP_MB, AK_MB_FULL, 0, 0, 0, 0},
    [RD_ADR_MB_NOLERP] = {"adreno: the motion blur's draw by its arithmetic, no snapshot, no lerp "
                          "(priced)",
                          0, AP_MB, AK_MB_NOLERP, 0, 0, 0, 0},
    [RD_ADR_MB_FULL_DD] = {"adreno: the motion blur's draw by its arithmetic, DISPLAY as its "
                           "snapshot (priced)",
                           0, AP_MB, AK_MB_FULL, 0, 0, 1, 0},
    [RD_ADR_MB_NO_EDGE] = {"adreno: the motion blur's inside alone, its edge rects left out "
                           "(priced)",
                           0, AP_MB, AK_MB_EDGE, 0, 0, 0, 0},
    /* the rejection rows (rejectDraw): what LRZ holds where they draw */
    [RD_ADR_REJ_END] = {"adreno: 4 layers failing the depth test at list 2's end (LRZ as lists 0-2 "
                        "left it)",
                        1, AP_L3, AK_REJECT, 0, 1, 0, 0},
    [RD_ADR_REJ_OFF] = {"adreno: the 4 failing layers after the LRZ-ending empty draw at list 2's "
                        "end (no LRZ)",
                        1, AP_L3, AK_REJECT, 0, 1, 0, 1},
    [RD_ADR_REJ_BZ] = {"adreno: the 4 failing layers before lists 0-2's first blended draw with Z "
                       "write",
                       1, AP_BZ, AK_REJECT, 0, 1, 0, 0},
    [RD_ADR_REJ_NOZ] = {"adreno: lists 0-2's blended draws without Z write, then the 4 failing "
                        "layers (priced)",
                        0, AP_L3, AK_REJECT, 0, 1, 0, 0},
};

/* the probe modules (adreno_probe.hlsl), by AK_CONST .. AK_MB_NOLERP */
enum { AK_MODS = AK_MB_NOLERP - AK_CONST + 1 };

static const char *const k_mod[AK_MODS] = {
    "adreno_const_ps",   "adreno_point_ps",   "adreno_bilinear_ps",
    "adreno_mb_d1_ps",   "adreno_mb_d4_ps",   "adreno_mb_s1_ps",
    "adreno_mb_d1s1_ps", "adreno_mb_full_ps", "adreno_mb_nolerp_ps"};
static const int k_fs[AK_MODS] = {RD_FS_ADR_CONST,   RD_FS_ADR_POINT,   RD_FS_ADR_BILINEAR,
                                  RD_FS_ADR_MB_D1,   RD_FS_ADR_MB_D4,   RD_FS_ADR_MB_S1,
                                  RD_FS_ADR_MB_D1S1, RD_FS_ADR_MB_FULL, RD_FS_ADR_MB_NOLERP};

static struct {
    int force;         /* the row in force, -1 none */
    bool mblurPassSet; /* CLERP_NOBLEND forced the constant form on */
    uint32_t said;     /* each row's line said this frame (bit k) */
    uint32_t drawnAt;  /* the replay (g_rd.replayCounter + 1) the row drew in */
    /* BLEND_NOZ: the walk's own Z write in lists 0 to 2, the state commands
       whose Z write the row took off this replay */
    bool inLists;
    uint8_t ownZ;
    uint32_t changed;
    /* REJ_BZ: the walk's state in lists 0 to 2 is blended with Z write on
       SCENE with its depth (rd__adreno_list, rd__adreno_state) */
    bool bzState;
} s_adr = {.force = -1};

/* BLEND_NOZ's change of the walk's state: its own row, and REJ_NOZ */
static bool nozRow(void)
{
    return s_adr.force == RD_ADR_BLEND_NOZ || s_adr.force == RD_ADR_REJ_NOZ;
}

const char *rd__adreno_name(int k)
{
    return k >= 0 && k < RD_ADR_ROWS ? k_rows[k].name : "";
}

bool rd__adreno_exact(int k)
{
    return k >= 0 && k < RD_ADR_ROWS && k_rows[k].exact;
}

const char *rd__adreno_fs_name(int fs)
{
    for (int i = 0; i < AK_MODS; i++) {
        if (fs == k_fs[i]) {
            return k_mod[i];
        }
    }
    return rd__sfd_fs_name(fs); /* the sheet fold (rd_sheet_fold_draw.h) */
}

void rd__adreno_shutdown(void)
{
    for (int i = 0; i < AK_MODS; i++) {
        if (g_rd.fs[k_fs[i]].id && g_rd.hasDevice) {
            rhi_destroy_shader(g_rd.fs[k_fs[i]]);
        }
        g_rd.fs[k_fs[i]] = (RhiShader){0};
    }
    rd__sfd_shutdown();
}

static bool sceneRec(RdTargetRec **out)
{
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    *out = t;
    return t && t->color.id;
}

bool rd__adreno_offer(int k, bool motionBlur, bool list0, bool list3)
{
    if (!g_rd.hasDevice || rd__cost_split_lost() || k < 0 || k >= RD_ADR_ROWS) {
        return false;
    }
    RdTargetRec *scene = NULL;
    if (k_rows[k].place == AP_MB) {
        /* the motion blur by its swap (no local read, the constant form
           off), the probe's module in the program's table; the edge row
           where the straight-line entry takes its inside */
        const bool swap = motionBlur && !rd__mblur_pass_on() && !g_rd.profile.fxDstLocal;
        return swap && (k_rows[k].kind == AK_MB_EDGE
                            ? rd__fx_straight_on(RD_FXS_MBLUR)
                            : ico_find_shader(k_mod[k_rows[k].kind - AK_CONST]) != NULL);
    }
    switch (k) {
    case RD_ADR_FRAME_MB:
        /* the motion blur takes its swap (no local read, the constant form
           off) and the module is there */
        return motionBlur && !rd__mblur_pass_on() && !g_rd.profile.fxDstLocal &&
               g_rd.fs[RD_FS_FX_FRAME].id != 0;
    case RD_ADR_CLERP_NOBLEND:
        /* where the constant blend's own row is offered */
        return motionBlur && rd__mblur_pass_bench_ok() && g_rd.fs[RD_FS_FX_FRAME].id != 0;
    case RD_ADR_LRZ_L0:
    case RD_ADR_BLEND_NOZ:
        return list0;
    case RD_ADR_LRZ_L3:
        return list0 && list3;
    case RD_ADR_REJ_END:
    case RD_ADR_REJ_OFF:
    case RD_ADR_REJ_BZ:
    case RD_ADR_REJ_NOZ:
        /* SCENE with its depth, the constant probe's module in the
           program's table; list 3's start drawn in SCENE's pass (as LRZ_L3) */
        return list0 && (list3 || k_rows[k].place == AP_BZ) && sceneRec(&scene) &&
               scene->withDepth && scene->depth.id && ico_find_shader(k_mod[0]) != NULL;
    default:
        /* the probes: SCENE (with its depth where the row attaches it) and
           the module in the program's table; the open pass's where list 0
           draws (SCENE's pass with its depth then exists) */
        if (!sceneRec(&scene) || !ico_find_shader(k_mod[k_rows[k].kind - AK_CONST]) ||
            (k_rows[k].depth && (!scene->withDepth || !scene->depth.id))) {
            return false;
        }
        return k_rows[k].place != AP_OPEN || list0;
    }
}

void rd__adreno_plan(void)
{
    rd__adreno_force(-1);
    s_adr.said = 0;
}

void rd__adreno_force(int k)
{
    /* the threads idle (the bench's apply): no walk reads any of this now */
    if (s_adr.mblurPassSet) {
        rd__mblur_pass_force(-1);
        s_adr.mblurPassSet = false;
    }
    s_adr.force = k >= 0 && k < RD_ADR_ROWS ? k : -1;
    s_adr.drawnAt = 0;
    s_adr.inLists = false;
    s_adr.changed = 0;
    s_adr.bzState = false;
    if (s_adr.force == RD_ADR_CLERP_NOBLEND) {
        rd__mblur_pass_force(1); /* the constant form in place of the swap, as its own row */
        s_adr.mblurPassSet = true;
    }
}

int rd__adreno_forced(void)
{
    return s_adr.force;
}

/* the row's line, once a frame */
static void taken(const char *what)
{
    const int k = s_adr.force;
    if (k < 0 || (s_adr.said >> k) & 1u) {
        return;
    }
    s_adr.said |= 1u << k;
    rd__log("adreno: %s: %s (the rc bench's row; replay %u; reported once a frame)", k_rows[k].name,
            what, g_rd.replayCounter);
}

/* ------------------------------------------------------------ FRAME_MB */

RhiPipeline rd__adreno_frame_pipe(const IcoDrawCB *cb, uint8_t post, const RdPipeKeyInt *key,
                                  RhiPipeline p, RdPipeKeyInt *own, const RdPipeKeyInt **use)
{
    if (s_adr.force != RD_ADR_FRAME_MB || post != RD_POST_MOTION_BLUR || *use != key ||
        key->fs != RD_FS_FX_SPRITE) {
        return p; /* not the row, not the motion blur, or not fx_sprite_ps's plain key */
    }
    char what[160];
    /* fx_frame_ps has no FXF_FOLD (fx_sprite.hlsl); the frame-size forms
       are its own words, never the swap's */
    const uint32_t notHere =
        (uint32_t)RD_FXF_FOLD | (uint32_t)RD_FXF_ALPHA_ONLY | (uint32_t)RD_FXF_OUT_PREMUL;
    if ((cb->mode[0] & notHere) != 0u || g_rd.passSamples > 1 || !g_rd.fs[RD_FS_FX_FRAME].id) {
        snprintf(what, sizeof(what),
                 "the motion blur kept on its own entries (flags 0x%X: a word fx_frame_ps does "
                 "not draw as fx_sprite_ps, multisampled, or no module)",
                 cb->mode[0]);
        taken(what);
        return p;
    }
    *own = *key;
    own->fs = RD_FS_FX_FRAME;
    const RhiPipeline f = rd__get_pipeline(own);
    if (!f.id) {
        taken("the motion blur kept on its own entries (fx_frame_ps's pipeline not made)");
        return p;
    }
    *use = own;
    snprintf(what, sizeof(what),
             "the motion blur drawn whole by fx_frame_ps in its swap's pass (flags 0x%X, FIX %u)",
             cb->mode[0], cb->blend[1]);
    taken(what);
    return f;
}

/* ------------------------------------------------------------ CLERP_NOBLEND */

void rd__adreno_clerp_key(RdPipeKeyInt *k, uint32_t w, uint32_t h)
{
    if (s_adr.force != RD_ADR_CLERP_NOBLEND) {
        return;
    }
    k->gs.blend = RD_BLEND_COUNT; /* the blend off (as the aura's unblended row) */
    k->gs.nodual = 0;
    char what[120];
    snprintf(what, sizeof(what),
             "the motion blur by fx_frame_ps in place of its swap, the blend off, on %ux%u", w, h);
    taken(what);
}

/* ------------------------------------------------------------ where it draws */

bool rd__adreno_is_draw(uint8_t type)
{
    return type == RDC_SCREEN || (type >= RDC_MESH && type <= RDC_PARTICLES) ||
           type == RDC_WORLD_PRIMS;
}

bool rd__adreno_probe_due(int l, const RdCmd *c)
{
    if (c) {
        rd__sprice_action(c); /* the sheet fold's blend-off row: ABE back past the run */
    }
    if (s_adr.force < 0 || k_rows[s_adr.force].place == AP_NONE ||
        s_adr.drawnAt == g_rd.replayCounter + 1u) {
        return false; /* no draw of a row, or drawn this replay */
    }
    switch (k_rows[s_adr.force].place) {
    case AP_L0:
        return l == 0 && c != NULL && rd__adreno_is_draw(c->type);
    case AP_L3:
        return l == 3 && c == NULL;
    case AP_OPEN:
        return l >= 4 && l <= 7 && c == NULL;
    case AP_END:
        return l < 0 && c == NULL;
    case AP_BZ:
        return l >= 0 && l <= 2 && c != NULL && rd__adreno_is_draw(c->type) && s_adr.bzState;
    default:
        return false;
    }
}

/* the row drew (or gave up) this replay; its line once a frame */
static void done(bool drawn, const char *what)
{
    s_adr.drawnAt = g_rd.replayCounter + 1u;
    char text[240];
    snprintf(text, sizeof(text), "%s%s", drawn ? "" : "no draw: ", what);
    taken(text);
}

/* LRZ_L0, LRZ_L3: fx_sprite_ps's key with SCENE's depth, the depth test
   ALWAYS and Z write on, colour mask 0, under a 1 x 1 scissor with the
   sprite's rect empty, so its one fragment fails the coverage test: nothing
   written, its depth state recorded.  At list 0's first draw it begins
   SCENE's pass where that draw would (the pending clear its load); at list
   3's start only in the pass open on SCENE with its depth */
static bool emptyDraw(Replay *r, int l, bool quiet)
{
    RdTargetRec *tc = rd__target_rec(r->st.color);
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    if (!tc || !tc->color.id || r->st.color != scene || !r->st.depth || !tc->withDepth) {
        done(false, "the walk's target is not SCENE with its depth");
        return false;
    }
    if (g_rd.passSamples > 1 || g_rd.dstMode != RD_BLEND_EXACT_OFF) {
        done(false, "multisampled, or the exact blend");
        return false;
    }
    if (l != 0 && (!r->passOpen || r->passColor != r->st.color || r->passDepth != r->st.depth ||
                   r->passStorage)) {
        done(false, "SCENE's pass with its depth is not open here");
        return false;
    }
    RdPipeKeyInt k = rd__blur_key(&r->st, tc->format, RHI_FMT_UNKNOWN, NULL, 0);
    k.depthFmt = (uint8_t)RHI_FMT_D32F_S8;
    k.gs.ztst = RD_ZTST_ALWAYS;
    k.gs.zwrite = RD_ZWRITE_ON;
    k.gs.colorMask = 0;
    k.gs.blend = RD_BLEND_COUNT;
    const RhiPipeline pipe = rd__get_pipeline(&k);
    if (!pipe.id) {
        done(false, "its pipeline not made");
        return false;
    }
    DrawSetup ds;
    memset(&ds, 0, sizeof(ds));
    ds.tc = tc;
    ds.tdId = r->st.depth;
    ds.depthFmt = RHI_FMT_D32F_S8;
    ds.tex = ds.dateTex = g_rd.dummy;
    ds.tw = tc->tw;
    ds.th = tc->th;
    ds.screenCopy = 1;
    const RhiBindGroup g2 = rd__replay_bind_draw(r, &ds);
    if (!g2.id) {
        done(false, "no pass or group");
        return false;
    }
    const RhiCommandList cl = rd__replay_cl();
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb)); /* untextured, the rect empty: the coverage test fails */
    rd__replay_blur_aux1(&cb);
    const RhiRect one = {0, 0, 1, 1};
    rhi_cmd_set_scissor(cl, &one);
    rd__set_pipeline(cl, pipe, &k);
    rd__bind_uniform(cl, 0, r->frameBG);
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(cl, 2, g2);
    rd__replay_draw(cl, 3, 0, 1);
    rhi_cmd_set_scissor(cl, &r->sc);
    char what[160];
    snprintf(what, sizeof(what),
             "an empty draw (zero area, colour mask 0) with the depth test ALWAYS and Z write on "
             "drawn in SCENE's pass, %ux%u with its depth",
             tc->tw, tc->th);
    if (!quiet) {
        done(true, what);
    }
    return true;
}

/* the probe draws: one full-target draw over SCENE through adreno_probe.hlsl,
   t1 DISPLAY (the picture before, SCENE's size at Enhanced) */
static void probeDraw(Replay *r, int l)
{
    const int k = s_adr.force;
    const int m = k_rows[k].kind - AK_CONST;
    const bool open = k_rows[k].place == AP_OPEN;
    const bool depth = open || k_rows[k].depth;
    const bool blend = k_rows[k].blend != 0;
    RdTargetRec *sc = NULL;
    RdTargetRec *dp = rd__target_rec(rd_target(RD_TARGET_DISPLAY).id);
    const uint32_t sceneId = rd_target(RD_TARGET_SCENE).id;
    if (!sceneRec(&sc) || !dp || !dp->color.id || g_rd.passSamples > 1) {
        done(false, "no SCENE or DISPLAY, or multisampled");
        return;
    }
    if (depth && (!sc->withDepth || !sc->depth.id)) {
        done(false, "SCENE has no depth");
        return;
    }
    const RhiCommandList cl = rd__replay_cl();
    if (open) {
        if (!r->passOpen || r->passColor != sceneId || r->passDepth != sceneId || r->passStorage) {
            if (l >= 7) {
                done(false, "SCENE's pass with its depth not open at lists 4 to 7's starts");
            }
            return; /* the next list's start */
        }
        if (dp->colorState != RHI_STATE_SHADER_READ) {
            done(false, "DISPLAY not readable inside the open pass (no barrier there)");
            return;
        }
    } else if (r->passOpen) {
        done(false, "a pass still open at the walk's end");
        return;
    }
    if (!g_rd.fs[k_fs[m]].id) {
        g_rd.fs[k_fs[m]] = rd__make_shader(k_mod[m]); /* at the first probe of its kind */
    }
    RdPipeKeyInt key = rd__post_key(RD_VS_FX_RECT, (RdFsId)k_fs[m], sc->format);
    if (depth) {
        key.depthFmt = (uint8_t)RHI_FMT_D32F_S8;
        key.gs.ztst = RD_ZTST_ALWAYS;
        key.gs.zwrite = RD_ZWRITE_OFF;
    }
    if (blend) {
        /* ONE / ONE_MINUS_CONSTANT with the constant 0 over an output of 0:
           Cd itself; the alpha (ONE / ZERO) masked */
        key.gs.blend = RD_BLEND_LERP_FIX;
        key.gs.nodual = (uint8_t)RD_NODUAL_CONSTLERP;
        key.gs.colorMask = 7;
    }
    const RhiPipeline pipe = g_rd.fs[k_fs[m]].id ? rd__get_pipeline(&key) : (RhiPipeline){0};
    if (!pipe.id) {
        done(false, "the probe's module or pipeline not made");
        return;
    }
    if (!open) {
        /* a pass of its own after the walk's last: SCENE's colour (and its
           depth) loaded and stored, DISPLAY read */
        rd__transition(cl, dp->color, &dp->colorState, RHI_STATE_SHADER_READ);
        rd__transition(cl, sc->color, &sc->colorState, RHI_STATE_RENDER_TARGET);
        if (depth) {
            rd__transition(cl, sc->depth, &sc->depthState, RHI_STATE_DEPTH_WRITE);
        }
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = sc->color;
        p.color[0].load = RHI_LOAD_LOAD;
        p.color[0].store = RHI_STORE_STORE;
        p.colorCount = 1;
        if (depth) {
            p.depth.texture = sc->depth;
            p.depth.depthLoad = RHI_LOAD_LOAD;
            p.depth.stencilLoad = RHI_LOAD_LOAD;
            p.depth.store = RHI_STORE_STORE;
            p.depth.stencilStore = RHI_STORE_STORE;
        }
        p.width = sc->tw;
        p.height = sc->th;
        rd__perf_pass(cl, RD_PERF_PASS_RENDER, sceneId, sc->tw, sc->th, -1);
        rhi_cmd_checkpoint(cl, rd__replay_pass_push(RD_PASSK_PASS, sceneId, sc->tw, sc->th,
                                                    depth ? sceneId : 0u, depth ? sc->tw : 0u,
                                                    depth ? sc->th : 0u, 0, -1));
        rhi_cmd_begin_render_pass(cl, &p);
        rd__replay_viewport(sc->tw, sc->th);
    }
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.col[0] = cb.col[1] = cb.col[2] = 77u;
    cb.col[3] = 128u;
    cb.blend[0] = blend ? 0u : 255u; /* the output's scale (adreno_probe.hlsl): 0 the exact form */
    cb.tex[2] = (float)dp->tw;
    cb.tex[3] = (float)dp->th;
    const RhiRect full = {0, 0, sc->tw, sc->th};
    rhi_cmd_set_scissor(cl, &full);
    rd__set_pipeline(cl, pipe, &key);
    if (blend) {
        rd__mblur_pass_bind(cl, 0u); /* the blend constant 0 */
    }
    rd__bind_uniform(cl, 0, r->frameBG);
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    const RhiSampler smp =
        rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    rhi_cmd_set_bind_group(cl, 2, rd__tex_group_date(dp->color, smp, g_rd.dummy));
    rd__replay_draw(cl, 3, 0, 1);
    if (open) {
        rhi_cmd_set_scissor(cl, &r->sc);
    } else {
        rhi_cmd_end_render_pass(cl);
    }
    char what[200];
    snprintf(what, sizeof(what), "%s drawn over SCENE %ux%u %s (list %d), DISPLAY %ux%u read",
             k_mod[m], sc->tw, sc->th,
             open ? "in its open pass with its depth" : "in a pass of its own after the walk", l,
             dp->tw, dp->th);
    done(true, what);
}

/* the REJ rows: RD_REJ_LAYERS full-target draws through adreno_const_ps
   (RD_VS_FX_RECT's triangle at GS Z 0: depth 0.0) in SCENE's open pass
   with its depth, the depth test GREATER (LRZ's own direction, GEQUAL's),
   Z write off, colour mask 0, the blend off: every fragment fails the
   depth test, and the state writes nothing (no colour, no depth, no
   stencil) if one passed, so the picture is the baseline's by
   construction.  By turnip's rules (tu_lrz.cc tu6_calculate_lrz_state) and
   Qualcomm's list such a draw neither ends LRZ nor stops its writes (no Z
   write, no blend), and its fragments are rejected by LRZ where a block's
   bound is above 0.0 (a block LRZ-writing draws covered), else one by one
   by the depth test.  REJ_OFF draws the LRZ-ending empty draw first.  Each
   draw counts in g_rdPerf.rowReplaced (the row's draws added) */
static void rejectDraw(Replay *r, int l)
{
    const int k = s_adr.force;
    RdTargetRec *sc = NULL;
    RdTargetRec *dp = rd__target_rec(rd_target(RD_TARGET_DISPLAY).id);
    const uint32_t sceneId = rd_target(RD_TARGET_SCENE).id;
    if (!sceneRec(&sc) || !sc->withDepth || !sc->depth.id || !dp || !dp->color.id ||
        g_rd.passSamples > 1 || g_rd.dstMode != RD_BLEND_EXACT_OFF) {
        done(false, "no SCENE with its depth or DISPLAY, multisampled, or the exact blend");
        return;
    }
    if (!r->passOpen || r->passColor != sceneId || r->passDepth != sceneId || r->passStorage ||
        r->st.color != sceneId) {
        done(false, "SCENE's pass with its depth is not open here");
        return;
    }
    if (!g_rd.fs[k_fs[0]].id) {
        g_rd.fs[k_fs[0]] = rd__make_shader(k_mod[0]); /* at the first draw of its kind */
    }
    RdPipeKeyInt key = rd__post_key(RD_VS_FX_RECT, (RdFsId)k_fs[0], sc->format);
    key.depthFmt = (uint8_t)RHI_FMT_D32F_S8;
    key.gs.ztst = RD_ZTST_GREATER;
    key.gs.zwrite = RD_ZWRITE_OFF;
    key.gs.colorMask = 0;
    key.gs.blend = RD_BLEND_COUNT;
    const RhiPipeline pipe = g_rd.fs[k_fs[0]].id ? rd__get_pipeline(&key) : (RhiPipeline){0};
    if (!pipe.id) {
        done(false, "the layers' module or pipeline not made");
        return;
    }
    uint32_t added = 0;
    if (k_rows[k].pre) {
        if (!emptyDraw(r, l, true)) {
            return; /* emptyDraw said why */
        }
        added++;
    }
    const RhiCommandList cl = rd__replay_cl();
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb)); /* GS Z 0 (g_z.x's scale of 0: depth 0.0), the colour unused */
    cb.tex[2] = (float)dp->tw;
    cb.tex[3] = (float)dp->th;
    const RhiRect full = {0, 0, sc->tw, sc->th};
    rhi_cmd_set_scissor(cl, &full);
    rd__set_pipeline(cl, pipe, &key);
    rd__bind_uniform(cl, 0, r->frameBG);
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    const RhiSampler smp =
        rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    rhi_cmd_set_bind_group(cl, 2, rd__tex_group_date(dp->color, smp, g_rd.dummy));
    for (uint32_t i = 0; i < RD_REJ_LAYERS; i++) {
        rd__replay_draw(cl, 3, 0, 1);
        rd__stats_here()->draws++;
    }
    rhi_cmd_set_scissor(cl, &r->sc);
    added += RD_REJ_LAYERS;
    g_rdPerf.rowReplaced += added; /* the row's draws added this replay */
    char what[240];
    snprintf(what, sizeof(what),
             "%u full-target layers at depth 0.0 under GREATER, no Z or colour write, drawn in "
             "SCENE's open pass %ux%u at list %d%s%s (%u draws added)",
             RD_REJ_LAYERS, sc->tw, sc->th, l,
             k_rows[k].place == AP_BZ ? " before its first blended draw with Z write" : "'s start",
             k_rows[k].pre ? ", after the LRZ-ending empty draw" : "", added);
    if (k == RD_ADR_REJ_NOZ) {
        char more[80];
        snprintf(more, sizeof(more), "; %u states of lists 0-2 with the blend on without Z write",
                 s_adr.changed);
        strncat(what, more, sizeof(what) - strlen(what) - 1);
    }
    done(true, what);
}

void rd__adreno_draw(Replay *r, int l)
{
    if (s_adr.force < 0) {
        return;
    }
    if (k_rows[s_adr.force].kind == AK_EMPTY) {
        (void)emptyDraw(r, l, false);
    } else if (k_rows[s_adr.force].kind == AK_REJECT) {
        rejectDraw(r, l);
    } else if (k_rows[s_adr.force].kind != AK_NONE) {
        probeDraw(r, l);
    }
}

/* ------------------------------------------------------------ the motion blur's pass */

bool rd__adreno_mb_draw(Replay *r, const IcoDrawCB *cb, uint8_t post, const RdTargetRec *tc,
                        const RdTargetRec *src)
{
    const int k = s_adr.force;
    if (k < 0 || k_rows[k].place != AP_MB || k_rows[k].kind == AK_MB_EDGE ||
        post != RD_POST_MOTION_BLUR) {
        return false; /* not a probe of the motion blur's pass, or not the motion blur */
    }
    const int m = k_rows[k].kind - AK_CONST;
    const char *no = NULL;
    if (!tc || !tc->color.id || !tc->snap.id || !src || !src->color.id || src == tc) {
        no = "no target, no snapshot, or the source is not another target";
    } else if (src->tw < 2 || src->th < 2 || g_rd.passSamples > 1) {
        no = "a source under 2 x 2 texels, or multisampled";
    } else if (!r->passOpen || r->passColor != r->st.color || r->passStorage) {
        no = "the motion blur's pass is not open";
    }
    if (no == NULL && !g_rd.fs[k_fs[m]].id) {
        g_rd.fs[k_fs[m]] = rd__make_shader(k_mod[m]); /* at the first probe of its kind */
    }
    RdPipeKeyInt key = rd__post_key(RD_VS_FX_RECT, (RdFsId)k_fs[m], tc->format);
    if (r->passDepth) {
        /* a pass with a depth attachment: its format, never tested or written */
        key.depthFmt = (uint8_t)RHI_FMT_D32F_S8;
        key.gs.ztst = RD_ZTST_ALWAYS;
        key.gs.zwrite = RD_ZWRITE_OFF;
    }
    const RhiPipeline pipe =
        no == NULL && g_rd.fs[k_fs[m]].id ? rd__get_pipeline(&key) : (RhiPipeline){0};
    if (no == NULL && !pipe.id) {
        no = "the probe's module or pipeline not made";
    }
    if (no != NULL) {
        char what[160];
        snprintf(what, sizeof(what), "no draw: %s (the motion blur drawn as it is)", no);
        taken(what);
        return false;
    }
    const RhiCommandList cl = rd__replay_cl();
    IcoDrawCB pc;
    memset(&pc, 0, sizeof(pc));
    if (k_rows[k].kind == AK_CONST) {
        pc.col[0] = pc.col[1] = pc.col[2] = 77u;
        pc.col[3] = 128u;
    } else {
        pc.col[0] = 1u; /* the bilinear's weights in sixteenths (fu, fv): constant */
        pc.col[1] = 8u;
    }
    pc.blend[0] = 255u;         /* adreno_const_ps: its colour as it is */
    pc.blend[1] = cb->blend[1]; /* the motion blur's FIX */
    pc.tex[2] = (float)src->tw; /* the loads held 2 texels inside the source */
    pc.tex[3] = (float)src->th;
    const RhiTexture dest = k_rows[k].dd ? src->color : tc->snap;
    const RhiSampler smp =
        rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    const RhiRect full = {0, 0, tc->tw, tc->th};
    rhi_cmd_set_scissor(cl, &full);
    rd__set_pipeline(cl, pipe, &key);
    rd__bind_uniform(cl, 0, r->frameBG);
    rd__bind_uniform(cl, 1, rd__draw_group(&pc));
    rhi_cmd_set_bind_group(cl, 2, rd__tex_group_date(src->color, smp, dest));
    rd__replay_draw(cl, 3, 0, 1);
    rhi_cmd_set_scissor(cl, &r->sc);
    rd__stats_here()->draws++;
    /* what the probe reads a pixel, by AK_CONST .. AK_MB_NOLERP */
    static const char *const reads[AK_MODS] = {"nothing read",
                                               "",
                                               "",
                                               "its source read once",
                                               "its source read four times",
                                               "its snapshot read once",
                                               "its source and its snapshot read once each",
                                               "its source read four times, its snapshot once",
                                               "its source read four times, its snapshot not read"};
    char what[240];
    snprintf(what, sizeof(what),
             "%s drawn over %ux%u in the motion blur's pass (%s) in place of its draws: %s (the "
             "source %ux%u, FIX %u)",
             k_mod[m], tc->tw, tc->th, r->passDepth ? "with a depth attachment" : "colour alone",
             k_rows[k].dd ? "its source read four times, and once more bound as the snapshot"
                          : reads[m],
             src->tw, src->th, cb->blend[1]);
    taken(what);
    return true;
}

uint32_t rd__adreno_mb_rest(bool mblur, uint32_t n)
{
    if (!mblur || s_adr.force < 0 || k_rows[s_adr.force].kind != AK_MB_EDGE) {
        return n;
    }
    char what[160];
    snprintf(what, sizeof(what),
             "the motion blur's inside drawn alone, %u edge rects beside it left out (their "
             "texels not written)",
             n);
    taken(what);
    return 0;
}

/* ------------------------------------------------------------ BLEND_NOZ */

uint8_t rd__adreno_noz(uint8_t abe, uint8_t own)
{
    return abe ? (uint8_t)RD_ZWRITE_OFF : own;
}

static void noz(RdStateBlock *st)
{
    const uint8_t z = rd__adreno_noz(st->ds.abe, s_adr.ownZ);
    if (z != st->ds.zwrite) {
        s_adr.changed++;
    }
    st->ds.zwrite = z;
}

/* REJ_BZ: whether the walk's state draws blended with Z write on SCENE
   with its depth (the depth test on, not ALWAYS) */
static void bzTrack(int l, const RdStateBlock *st)
{
    s_adr.bzState = l >= 0 && l <= 2 && st->ds.abe && st->ds.zwrite == RD_ZWRITE_ON &&
                    st->ds.test.zte && st->ds.test.ztst != RD_ZTST_ALWAYS && st->depth &&
                    st->color == rd_target(RD_TARGET_SCENE).id;
}

void rd__adreno_list(int l, RdStateBlock *st)
{
    rd__sprice_list(l, st); /* the sheet fold's blend-off row: ABE back at a list's start */
    if (s_adr.force == RD_ADR_REJ_BZ) {
        bzTrack(l, st);
    }
    if (!nozRow()) {
        return;
    }
    if (l == 0) {
        s_adr.ownZ = st->ds.zwrite;
        s_adr.inLists = true;
        s_adr.changed = 0;
        noz(st);
    } else if (s_adr.inLists && l <= 2) {
        noz(st);
    } else if (s_adr.inLists) {
        /* list 3 starts from lists 0 to 2's own Z write, as the GS leaves it */
        st->ds.zwrite = s_adr.ownZ;
        s_adr.inLists = false;
        if (s_adr.force == RD_ADR_REJ_NOZ) {
            return; /* its layers' line says the count */
        }
        char what[120];
        snprintf(what, sizeof(what),
                 "%u states of lists 0-2 with the blend on drawn without their Z write",
                 s_adr.changed);
        taken(what);
    }
}

void rd__adreno_state(int l, const RdCmd *c, RdStateBlock *st)
{
    rd__sprice_state(c, st); /* the sheet fold's blend-off row inside its run */
    if (s_adr.force == RD_ADR_REJ_BZ) {
        bzTrack(l, st);
    }
    if (!nozRow() || !s_adr.inLists || l > 2) {
        return;
    }
    if (c->type == RDC_ZWRITE) {
        s_adr.ownZ = st->ds.zwrite; /* the GS's own, just applied */
    }
    if (c->type == RDC_ZWRITE || c->type == RDC_ABE || c->type == RDC_BLEND) {
        noz(st);
    }
}
