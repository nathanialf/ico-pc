/* rd_snap_tile.c: the shadow composites over the live tiles on DATE's
 * snapshot path (rd_snap_tile.h says what, why and why exact; docs/port/
 * RENDER_POST.md "The shadow tiles on the snapshot path").
 *
 *   rd__snap_tile_why, _span, _copies  the gate and the quads' arithmetic, pure
 *   rd__snap_tile_prepare  rd_replay.c doScreen: the masks (rd_shadow_tile.c)
 *                   drawn and copied into vertex buffers, the composite's map
 *   rd__snap_tile_take     rd_replay.c bindDrawEx: bit 7 cleared once a pass,
 *                   then set under the composite's live quads
 *   rd__snap_tile_test_key, _comp_turn  the composite's passes: bit 7's test,
 *                   its early twin
 *   rd__snap_tile_selftest  rd_shadow_tile.c's frames (a corner, the edges)
 *                   off and on, byte for byte (the file's end)
 *
 * Its modules (snap_tile_quad_vs, snap_tile_comp_ps and its _nodual twin)
 * are made by the self-test into g_rd.vs[RD_VS_SNAP_TILE_QUAD] and
 * g_rd.fs[RD_FS_SNAP_TILE_COMP] (g_rd.fsNoDual too); nothing of this file
 * exists on the device before it.  The masks' vertex buffers are made at the
 * first composite that takes the tiles. */
#include "rd_snap_tile.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_lamps.h"     /* rd__lamps_lowres_on */
#include "rd_nodiscard.h" /* rd__pipeline_twin_queued, _make_all */
#include "rd_replay.h"
#include "rd_shadow_box.h"
#include "rd_shadow_tile.h"
#include "rd_shadowres.h"    /* rd__shadow_fine_level */
#include "shaders_gen.h"     /* ico_find_shader */
#include "rd_rc_words.h"     /* RD_RC_DEFAULT_WORDS */
#include "rd_shadow_cells.h" /* rd__shadow_cells_note */

static const char *const kWhy[RD_SNT_WHY_COUNT] = {
    [RD_SNT_WHY_NONE] = "over the live tiles",
    [RD_SNT_WHY_OFF] = ("off (ICO_RD_SNAP_TILE=0, a release's default, the loss ladder or the "
                        "bench's variant)"),
    [RD_SNT_WHY_BACKEND] = "not Vulkan",
    [RD_SNT_WHY_TEST] = "its self-test has not passed",
    [RD_SNT_WHY_MASK] = "no mask of its level this replay (a pass open, not made, or its wrap)",
    [RD_SNT_WHY_FORM] = "not one sprite, a degenerate map or too many copies",
    [RD_SNT_WHY_DEPTH] = "its pass without SCENE's writable single-sampled depth and stencil",
    [RD_SNT_WHY_PIPE] = "its quads' or clear's pipeline, or a mask's buffer, not made",
};

static const char *const kShort[RD_SNT_WHY_COUNT] = {"tiled", "off",  "not Vulkan", "self-test",
                                                     "mask",  "form", "depth",      "pipeline"};

const char *rd__snap_tile_why_text(int why)
{
    return why >= 0 && why < RD_SNT_WHY_COUNT ? kWhy[why] : "?";
}

int rd__snap_tile_why(int asked, int vulkan, int test)
{
    if (!asked) {
        return RD_SNT_WHY_OFF;
    }
    if (!vulkan) {
        return RD_SNT_WHY_BACKEND;
    }
    return test == 1 ? RD_SNT_WHY_NONE : RD_SNT_WHY_TEST;
}

/* ------------------------------------------------------------ the quads */

bool rd__snap_tile_span(float a, float c, uint32_t b, uint32_t B, uint32_t blocks, uint32_t size,
                        float base, bool repeat, uint32_t tsize, float *p0, float *p1)
{
    if (a == 0.0f || B == 0u || blocks == 0u) {
        return false;
    }
    const uint32_t end = (b + 1u) * B < size ? (b + 1u) * B : size;
    float lo = (float)(b * B) + base - (float)RD_SNAP_TILE_TEX_PAD;
    float hi = (float)end + base + (float)RD_SNAP_TILE_TEX_PAD;
    if (!repeat) {
        if (b == 0u) {
            lo = -1.0e7f;
        }
        if (b + 1u == blocks) {
            hi = 1.0e7f;
        }
    }
    const float x0 = (lo - c) / a, x1 = (hi - c) / a;
    const float t = (float)tsize;
    float e0 = floorf(x0 < x1 ? x0 : x1) - (float)RD_SNAP_TILE_PIX_PAD;
    float e1 = ceilf(x0 < x1 ? x1 : x0) + (float)RD_SNAP_TILE_PIX_PAD;
    e0 = e0 < -4.0f ? -4.0f : (e0 > t + 4.0f ? t + 4.0f : e0);
    e1 = e1 < -4.0f ? -4.0f : (e1 > t + 4.0f ? t + 4.0f : e1);
    *p0 = e0;
    *p1 = e1;
    return true;
}

bool rd__snap_tile_copies(float a, float c, uint32_t size, uint32_t B, uint32_t tsize, int *k0,
                          int *k1)
{
    if (size == 0u) {
        return false;
    }
    const double u0 = (double)c, u1 = (double)a * (double)tsize + (double)c;
    const double lo = (u0 < u1 ? u0 : u1) - (double)(RD_SNAP_TILE_TEX_PAD + B);
    const double hi = (u0 < u1 ? u1 : u0) + (double)(RD_SNAP_TILE_TEX_PAD + B);
    const double f0 = floor(lo / (double)size), f1 = floor(hi / (double)size);
    if (!(f1 - f0 < (double)RD_SNAP_TILE_COPIES) || f0 < -1.0e6 || f1 > 1.0e6) {
        return false;
    }
    *k0 = (int)f0;
    *k1 = (int)f1;
    return true;
}

/* ------------------------------------------------------------ the state */

enum { SN_NOT_RUN = 0, SN_PASSED = 1, SN_NOT = 2 };

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not decided */
    int force; /* the bench's: -1 none, 0, 1 */
    int test;  /* SN_* */
    char words[240];
    int testing; /* the self-test's replays: 1 off, 2 on, 0 none */

    struct {
        RhiBuffer buf;
        uint32_t size;
        uint32_t replay; /* the replay whose mask it holds (0 none) */
    } vb[RD_ST_MASKS];

    /* the composite between prepare and take */
    uint32_t curOrd;
    int curSlot;
    float affine[4];
    int k0[2], k1[2];
    /* bit 7 cleared in the pass of this serial, this replay */
    uint32_t clearPass, clearReplay;
    bool cleared;
    uint64_t taken, kept, why[RD_SNT_WHY_COUNT], instances, copies;
    bool firstSaid, keptSaid[RD_SNT_WHY_COUNT];
} s_sn = {.env = -2, .asked = -1, .force = -1, .curOrd = UINT32_MAX};

/* the 10 s block's (__atomic: the render thread adds, the window's line takes) */
static struct {
    uint64_t taken, kept, why[RD_SNT_WHY_COUNT], instances;
} s_blk;

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

int rd__snap_tile_env(const char *env)
{
    if (env == NULL) {
        if (s_sn.env == -2) {
            const char *w = getenv("ICO_RD_SNAP_TILE"); /* the tests' word */
            s_sn.env = w ? rd__snap_tile_env(w) : -1;
        }
        return s_sn.env;
    }
    if (!env[0]) {
        return -1;
    }
    if (strcmp(env, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(env, "1") == 0 || strcmp(env, "on") == 0) {
        return 1;
    }
    if (strcmp(env, "0") == 0 || strcmp(env, "off") == 0) {
        return 0;
    }
    return -1;
}

bool rd__snap_tile_asked(void)
{
    if (s_sn.asked < 0) {
        const int e = rd__snap_tile_env(NULL);
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_sn.asked = (e >= 1 || (e < 0 && RD_SNAP_TILE_DEFAULT)) && !lost ? 1 : 0;
        rd__log("snap tiles: %s (%s): on DATE's snapshot path the shadow composites over the "
                "live tiles of their level's mask, the stencil's bit 7 marked under one quad a "
                "live mask texel and tested before the composite's entry runs; the same bytes",
                s_sn.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0                 ? "ICO_RD_SNAP_TILE=0"
                : e == 1               ? "ICO_RD_SNAP_TILE=1"
                : e == 2               ? "ICO_RD_SNAP_TILE=sabotage"
                : lost                 ? "the loss ladder: a start after a lost one"
                : RD_SNAP_TILE_DEFAULT ? RD_RC_DEFAULT_WORDS
                                       : "the build's default");
    }
    return s_sn.asked != 0;
}

static bool vulkan(void)
{
    return g_rd.hasDevice && rhi_backend() == RHI_BACKEND_VULKAN;
}

static int whyNow(void)
{
    if (s_sn.testing) {
        return s_sn.testing == 2 ? RD_SNT_WHY_NONE : RD_SNT_WHY_OFF;
    }
    const int asked = s_sn.force >= 0 ? s_sn.force == 1 : rd__snap_tile_asked();
    return rd__snap_tile_why(asked, vulkan(), s_sn.test);
}

bool rd__snap_tile_on(void)
{
    return whyNow() == RD_SNT_WHY_NONE;
}

void rd__snap_tile_force(int v)
{
    s_sn.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__snap_tile_test_state(const char **words)
{
    if (words) {
        *words = s_sn.words[0] ? s_sn.words : "not run";
    }
    return s_sn.test;
}

static void kept(int why)
{
    s_sn.kept++;
    s_sn.why[why]++;
    blkAdd(&s_blk.kept, 1);
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_SNT_WHY_OFF && !(why == RD_SNT_WHY_TEST && s_sn.test == SN_NOT_RUN) &&
        !s_sn.testing && !s_sn.keptSaid[why]) {
        s_sn.keptSaid[why] = true;
        rd__log("snap tiles: a composite drawn whole: %s (command %u, frame %u; reported once "
                "for this reason)",
                kWhy[why], g_rdStoreOrd, g_rd.replayCounter);
    }
}

/* ------------------------------------------------------------ the replay */

/* the composite's pass keys: the clear of bit 7 (blit_vs, date_clear_ps) and
 * the live quads' mark (snap_tile_quad_vs, date_clear_ps), colour mask 0,
 * SCENE's depth bound with its test ALWAYS and no write */
static RdPipeKeyInt snapKey(uint8_t mode, RhiFormat colorFmt)
{
    RdPipeKeyInt k = rd__post_key(mode == RD_STENCIL_TILE_LIVE7 ? RD_VS_SNAP_TILE_QUAD : RD_VS_BLIT,
                                  RD_FS_DATE_CLEAR, colorFmt);
    k.depthFmt = RHI_FMT_D32F_S8;
    k.gs.ztst = RD_ZTST_ALWAYS;
    k.gs.zwrite = RD_ZWRITE_OFF;
    k.gs.colorMask = 0;
    k.gs.stencil = mode;
    return k;
}

static bool modules(void)
{
    return g_rd.vs[RD_VS_SNAP_TILE_QUAD].id && g_rd.fs[RD_FS_DATE_CLEAR].id;
}

/* this replay's masks copied into their vertex buffers (outside any pass) */
static bool copyMasks(Replay *r)
{
    bool all = true;
    for (int i = 0; i < RD_ST_MASKS; i++) {
        RdShadowTileMask m;
        if (!rd__shadow_tile_mask_get(i, &m) || s_sn.vb[i].replay == g_rd.replayCounter) {
            continue;
        }
        if (r->passOpen) {
            all = false; /* a copy needs no pass open: this mask's composites drawn whole */
            continue;
        }
        const uint32_t size = m.w * m.h * 4u;
        if (!s_sn.vb[i].buf.id || s_sn.vb[i].size < size) {
            if (s_sn.vb[i].buf.id) {
                rhi_destroy_buffer(s_sn.vb[i].buf);
            }
            s_sn.vb[i].buf = rhi_create_buffer(&(RhiBufferDesc){
                size, RHI_BUF_VERTEX | RHI_BUF_COPY_DST, RHI_MEM_DEVICE, "rd snap tile mask"});
            s_sn.vb[i].size = s_sn.vb[i].buf.id ? size : 0u;
            if (!s_sn.vb[i].buf.id) {
                all = false;
                continue;
            }
        }
        RhiCommandList cl = rd__replay_cl();
        rd__transition(cl, m.tex, m.state, RHI_STATE_COPY_SRC);
        rhi_cmd_copy_texture_to_buffer(cl, m.tex, RHI_ASPECT_COLOR, (RhiRect){0, 0, m.w, m.h},
                                       s_sn.vb[i].buf, 0, m.w * 4u);
        rd__transition(cl, m.tex, m.state, RHI_STATE_SHADER_READ);
        s_sn.vb[i].replay = g_rd.replayCounter;
    }
    return all;
}

void rd__snap_tile_prepare(Replay *r, DrawSetup *ds, const RdScreenVtx *v, uint32_t n)
{
    uint32_t src = 0;
    if (ds->dateStencil || r->dateDstNow || r->st.ds.test.date == RD_DATE_OFF ||
        !rd__shadow_box_composite(&src)) {
        return; /* not a boxed composite under DATE by the snapshot */
    }
    if (rd__shadow_fine_level(src)) {
        return; /* a level at the scene's scale, which no mask covers (as rd_shadow_tile.c) */
    }
    const int why = whyNow();
    if (why != RD_SNT_WHY_NONE) {
        kept(why);
        rd__shadow_cells_note(r, ds); /* over its live cells instead (rd_shadow_cells.c) */
        return;
    }
    if (!ds->tdId || g_rd.passSamples > 1u) {
        /* the DATE cut's pass without SCENE's depth, or the MSAA epoch: no
           bit 7 to mark (counted before any mask is drawn) */
        kept(RD_SNT_WHY_DEPTH);
        return;
    }
    if (rd__pipeline_gathering()) {
        /* a gathering replay names the keys the drawn replay asks for (the
           masks are not drawn: their pipeline names itself here) */
        const RdPipeKeyInt km = rd__shadow_tile_mask_key();
        const RdPipeKeyInt kc = snapKey(RD_STENCIL_TILE_CLEAR7, ds->tc->format);
        const RdPipeKeyInt kl = snapKey(RD_STENCIL_TILE_LIVE7, ds->tc->format);
        (void)rd__get_pipeline(&km);
        (void)rd__get_pipeline(&kc);
        if (modules()) {
            (void)rd__get_pipeline(&kl);
        }
        s_sn.curOrd = g_rdStoreOrd;
        ds->snapTile = 1;
        r->snapTileNow = 1;
        return;
    }
    const bool repS = r->st.ds.wrap.s == RD_WRAP_REPEAT, repT = r->st.ds.wrap.t == RD_WRAP_REPEAT;
    int mwhy = RD_ST_WHY_MASK;
    const int slot = rd__shadow_tile_masks_for(r, src, repS, repT, &mwhy);
    RdShadowTileMask m;
    if (slot < 0 || !rd__shadow_tile_mask_get(slot, &m)) {
        kept(mwhy == RD_ST_WHY_FORM ? RD_SNT_WHY_FORM : RD_SNT_WHY_MASK);
        return;
    }
    if (!copyMasks(r) && s_sn.vb[slot].replay != g_rd.replayCounter) {
        kept(s_sn.vb[slot].buf.id ? RD_SNT_WHY_MASK : RD_SNT_WHY_PIPE);
        return;
    }
    float a[4];
    if (!rd__shadow_tile_affine(r, ds, v, n, slot, a) || !(fabsf(a[0]) > 0.0f) ||
        !(fabsf(a[2]) > 0.0f) || !isfinite(a[1]) || !isfinite(a[3])) {
        kept(RD_SNT_WHY_FORM);
        return;
    }
    const RdTargetRec *tc = ds->tc;
    int k0[2] = {0, 0}, k1[2] = {0, 0};
    if ((repS && !rd__snap_tile_copies(a[0], a[1], m.lw, RD_ST_BLOCK, tc->tw, &k0[0], &k1[0])) ||
        (repT && !rd__snap_tile_copies(a[2], a[3], m.lh, RD_ST_BLOCK, tc->th, &k0[1], &k1[1]))) {
        kept(RD_SNT_WHY_FORM);
        return;
    }
    memcpy(s_sn.affine, a, sizeof(a));
    memcpy(s_sn.k0, k0, sizeof(k0));
    memcpy(s_sn.k1, k1, sizeof(k1));
    s_sn.curOrd = g_rdStoreOrd;
    s_sn.curSlot = slot;
    ds->snapTile = 1;
    r->snapTileNow = 1;
}

bool rd__snap_tile_take(Replay *r, const DrawSetup *ds)
{
    RdTargetRec *tc = ds->tc;
    if (s_sn.curOrd != g_rdStoreOrd || !tc) {
        return false; /* not the composite prepared (counted there) */
    }
    s_sn.curOrd = UINT32_MAX;
    const RdPipeKeyInt kc = snapKey(RD_STENCIL_TILE_CLEAR7, tc->format);
    const RdPipeKeyInt kl = snapKey(RD_STENCIL_TILE_LIVE7, tc->format);
    if (rd__pipeline_gathering()) {
        (void)rd__get_pipeline(&kc);
        if (modules()) {
            (void)rd__get_pipeline(&kl);
        }
        return true; /* the keys named; nothing is drawn while gathering */
    }
    const RdTargetRec *td = r->passDepth ? rd__target_rec(r->passDepth) : NULL;
    if (!r->passOpen || !td || !td->withDepth || r->passDepthReadable || r->passStorage ||
        g_rd.passSamples > 1u) {
        kept(RD_SNT_WHY_DEPTH);
        return false;
    }
    const int slot = s_sn.curSlot;
    RdShadowTileMask m;
    if (slot < 0 || slot >= RD_ST_MASKS || !rd__shadow_tile_mask_get(slot, &m) ||
        s_sn.vb[slot].replay != g_rd.replayCounter || !s_sn.vb[slot].buf.id) {
        kept(RD_SNT_WHY_MASK);
        return false;
    }
    const RhiPipeline pc = rd__get_pipeline(&kc);
    const RhiPipeline pl = modules() ? rd__get_pipeline(&kl) : (RhiPipeline){0};
    const RhiSampler nearest =
        rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    const RhiBindGroup gt = rd__tex_group(g_rd.dummy, nearest);
    if (!pc.id || !pl.id || !gt.id) {
        kept(RD_SNT_WHY_PIPE);
        return false;
    }
    rd__replay_flush_run(r); /* the run's draws (an earlier composite) before the bit changes */
    RhiCommandList cl = rd__replay_cl();
    const RdUniform frame = rd__frame_group(tc->tw, tc->th, 0.0f, 0.0f);
    const RhiRect all = {0, 0, tc->tw, tc->th};
    rhi_cmd_set_scissor(cl, &all);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    if (!(s_sn.cleared && s_sn.clearPass == r->passSerial &&
          s_sn.clearReplay == g_rd.replayCounter)) {
        /* bit 7 cleared over the target, once a pass: every later composite
           of the pass adds its live quads to it (a superset of its own) */
        rd__set_pipeline(cl, pc, &kc);
        rd__bind_uniform(cl, 0, frame);
        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
        rhi_cmd_set_bind_group(cl, 2, gt);
        rhi_cmd_set_stencil_ref(cl, 0);
        rd__replay_draw(cl, 3, 0, 1);
        s_sn.cleared = true;
        s_sn.clearPass = r->passSerial;
        s_sn.clearReplay = g_rd.replayCounter;
    }
    /* bit 7 set under the live texels' quads, each copy of a repeated axis */
    memcpy(cb.param, s_sn.affine, sizeof(cb.param));
    cb.aux0[0] = RD_ST_BLOCK;
    cb.aux0[1] = m.w;
    cb.aux0[2] = m.h;
    cb.aux0[3] = m.lw;
    cb.aux1[0] = m.repS ? 1u : 0u;
    cb.aux1[1] = m.repT ? 1u : 0u;
    cb.aux1[2] = m.lh;
    cb.uvRect[2] = (float)tc->tw;
    cb.uvRect[3] = (float)tc->th;
    /* the sabotage: every quad half the mask away from its block (the live
       texels' pixels culled: the self-test's bytes differ) */
    const float sab = rd__snap_tile_env(NULL) == 2 ? (float)((m.w / 2u + 1u) * RD_ST_BLOCK) : 0.0f;
    rd__set_pipeline(cl, pl, &kl);
    rd__bind_uniform(cl, 0, frame);
    rhi_cmd_set_bind_group(cl, 2, gt);
    rhi_cmd_set_stencil_ref(cl, (uint8_t)RD_TILE_STENCIL_BIT);
    rhi_cmd_set_vertex_buffer(cl, 0, s_sn.vb[slot].buf, 0);
    const uint32_t inst = m.w * m.h;
    uint32_t copies = 0;
    for (int ky = s_sn.k0[1]; ky <= s_sn.k1[1]; ky++) {
        for (int kx = s_sn.k0[0]; kx <= s_sn.k1[0]; kx++) {
            cb.uvRect[0] = (float)kx * (float)m.lw + sab;
            cb.uvRect[1] = (float)ky * (float)m.lh;
            rd__bind_uniform(cl, 1, rd__draw_group(&cb));
            rd__replay_draw(cl, 6, 0, inst);
            copies++;
        }
    }
    s_sn.taken++;
    s_sn.instances += (uint64_t)inst * copies;
    s_sn.copies += copies;
    blkAdd(&s_blk.taken, 1);
    blkAdd(&s_blk.instances, (uint64_t)inst * copies);
    if (!s_sn.firstSaid && !s_sn.testing) {
        s_sn.firstSaid = true;
        rd__log("snap tiles: the first composite over the live tiles (command %u, frame %u, %s "
                "%ux%u, its mask %ux%u, %u quads' draws of %u instances); reported once",
                g_rdStoreOrd, g_rd.replayCounter, rd__target_name(m.target), m.lw, m.lh, m.w, m.h,
                copies, inst);
    }
    return true;
}

void rd__snap_tile_test_key(RdPipeKeyInt *k)
{
    if (k->depthFmt != RHI_FMT_UNKNOWN && k->gs.stencil == RD_STENCIL_OFF) {
        k->gs.stencil = RD_STENCIL_TILE_TEST7;
    }
}

void rd__snap_tile_comp_turn(RdPipeKeyInt *k)
{
    if (k->gs.stencil != RD_STENCIL_TILE_TEST7) {
        return;
    }
    const bool nd = (k->gs.nodual & (uint32_t)RD_NODUAL_ON) != 0u;
    const RhiShader m = nd ? g_rd.fsNoDual[RD_FS_SNAP_TILE_COMP] : g_rd.fs[RD_FS_SNAP_TILE_COMP];
    if (m.id && g_rd.fs[RD_FS_SNAP_TILE_COMP].id) {
        k->fs = (uint8_t)RD_FS_SNAP_TILE_COMP;
    }
}

/* ------------------------------------------------------------ the lines */

void rd__snap_tile_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t keptN = __atomic_exchange_n(&s_blk.kept, 0, __ATOMIC_RELAXED);
    const uint64_t inst = __atomic_exchange_n(&s_blk.instances, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_SNT_WHY_COUNT];
    for (int i = 0; i < RD_SNT_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (taken + keptN == 0 || (taken == 0 && keptN == w[RD_SNT_WHY_OFF])) {
        return; /* no composite on the path, or every one off by choice */
    }
    char why[200];
    size_t at = 0;
    why[0] = '\0';
    for (int i = 1; i < RD_SNT_WHY_COUNT && at < sizeof(why); i++) {
        if (!w[i]) {
            continue;
        }
        const int k = snprintf(why + at, sizeof(why) - at, "%s%llu %s", at ? ", " : "",
                               (unsigned long long)w[i], kShort[i]);
        at += k > 0 && (size_t)k < sizeof(why) - at ? (size_t)k : 0;
    }
    fprintf(stderr,
            "window: snap tiles: %llu of %llu shadow composites under DATE by the snapshot over "
            "the live tiles of their level's mask (%llu quads' instances, a live mask texel's "
            "quad marking the stencil's bit 7) | drawn whole: %s\n",
            (unsigned long long)taken, (unsigned long long)(taken + keptN),
            (unsigned long long)inst, why[0] ? why : "none");
}

void rd__snap_tile_text(char *out, size_t size)
{
    const char *words = NULL;
    (void)rd__snap_tile_test_state(&words);
    snprintf(out, size,
             "snap tiles %s (self-test %s): %llu composites over the live tiles, %llu drawn "
             "whole, %llu quads' instances",
             rd__snap_tile_on() ? "on" : "off", words, (unsigned long long)s_sn.taken,
             (unsigned long long)s_sn.kept, (unsigned long long)s_sn.instances);
}

void rd__snap_tile_counts(uint64_t *taken, uint64_t *keptN, uint64_t *instances)
{
    if (taken) {
        *taken = s_sn.taken;
    }
    if (keptN) {
        *keptN = s_sn.kept;
    }
    if (instances) {
        *instances = s_sn.instances;
    }
}

void rd__snap_tile_shutdown(void)
{
    for (int i = 0; i < RD_ST_MASKS; i++) {
        if (s_sn.vb[i].buf.id && g_rd.hasDevice) {
            rhi_destroy_buffer(s_sn.vb[i].buf);
        }
    }
    if (g_rd.hasDevice) {
        if (g_rd.fs[RD_FS_SNAP_TILE_COMP].id) {
            rhi_destroy_shader(g_rd.fs[RD_FS_SNAP_TILE_COMP]);
        }
        if (g_rd.fsNoDual[RD_FS_SNAP_TILE_COMP].id) {
            rhi_destroy_shader(g_rd.fsNoDual[RD_FS_SNAP_TILE_COMP]);
        }
    }
    g_rd.fs[RD_FS_SNAP_TILE_COMP] = (RhiShader){0};
    g_rd.fsNoDual[RD_FS_SNAP_TILE_COMP] = (RhiShader){0};
    /* the vertex shader goes with the others (rd_replay.c's loop over
       RD_VS_COUNT); the next renderer's g_rd starts empty */
    const int env = s_sn.env;
    memset(&s_sn, 0, sizeof(s_sn));
    s_sn.env = env;
    s_sn.asked = -1;
    s_sn.force = -1;
    s_sn.curOrd = UINT32_MAX;
    memset(&s_blk, 0, sizeof(s_blk));
}

/* ------------------------------------------------------------ the self-test
 * rd_shadow_tile.c's frame at SCENE's size (a ground whose top half's alpha
 * MSB is set, one volume's count on WORK2, SHADOW0 from it, one composite
 * under DATE DATM 0 from SHADOW0, a later DATE DATM 1 sprite), the DATE cut
 * held off (the composite's pass keeps SCENE's depth and stencil); its
 * pipelines named by a gathering replay and made, then the twins' rounds;
 * replayed with the tiles off and on, MSAA held off; SCENE read back whole
 * and compared byte for byte. */

#define SN_MAKE_ROUNDS 4

static bool readScene(RdTargetRec *t, uint8_t *px, size_t size)
{
    return rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, size) &&
           !rhi_device_lost();
}

static void gatherAll(const RdFrame *f, RdTargetRec *t, RdTargetRec *k, RdTargetRec *l)
{
    rd__replay_set_window(UINT32_MAX, 0);
    rd__pipeline_gather(true);
    t->clearPending = k->clearPending = l->clearPending = 1;
    (void)rd__replay_frame(f, 0, false);
    rd__pipeline_gather(false);
    rd__replay_set_window(0, 0);
    rhi_wait_idle();
    if (!rhi_device_lost()) {
        bool stopped = false;
        (void)rd__pipeline_create_gathered(&stopped);
    }
    for (int round = 0; round < SN_MAKE_ROUNDS && !rhi_device_lost(); round++) {
        t->clearPending = k->clearPending = l->clearPending = 1;
        (void)rd__replay_frame(f, 0, false);
        rhi_wait_idle();
        if (rd__pipeline_twin_queued() == 0u) {
            break; /* this replay bound nothing not made */
        }
        (void)rd__pipeline_twin_make_all();
    }
}

bool rd__snap_tile_selftest_variant(int variant, char *words, size_t size)
{
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    const uint32_t work =
        rd_target(rd__lamps_lowres_on() ? RD_TARGET_AURA_WORK : RD_TARGET_WORK2).id;
    const uint32_t level = rd_target(RD_TARGET_SHADOW0).id;
    RdTargetRec *t = rd__target_rec(scene), *k = rd__target_rec(work), *l = rd__target_rec(level);
    if (!t || !t->withDepth || !t->color.id || !k || !k->color.id || k->w != t->w || k->h != t->h ||
        k->tw != t->tw || k->th != t->th || !l || !l->color.id || l->tw != l->w || l->th != l->h) {
        snprintf(words, size, "not run: no SCENE, WORK2 of its size and SHADOW0 at scale 1");
        return false;
    }
    if (g_rd.profile.dateStencil) {
        snprintf(words, size,
                 "not run: DATE takes the stencil bit here (rd_shadow_tile.c's own form)");
        return false;
    }
    static RdFrame f;
    if (!rd__shadow_tile_build_frame(&f, variant, scene, work, level, t->w, t->h, l->w, l->h)) {
        rd__frame_free(&f);
        snprintf(words, size, "not run: could not build its frame");
        return false;
    }
    const size_t bytes = (size_t)t->tw * t->th * 4u;
    uint8_t *ref = malloc(bytes), *got = malloc(bytes);
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    rd__date_cut_force(0);
    bool doneRef = false, doneGot = false;
    uint64_t tiled = 0, keptN = 0;
    uint32_t liveSum = 0, totalSum = 0;
    if (ref && got) {
        s_sn.testing = 2;
        gatherAll(&f, t, k, l); /* the on arm's keys gathered and made first */
        s_sn.testing = 1;
        t->clearPending = k->clearPending = l->clearPending = 1;
        doneRef = rd__replay_frame(&f, 0, false) && readScene(t, ref, bytes);
        s_sn.testing = 2;
        const uint64_t taken0 = s_sn.taken, kept0 = s_sn.kept;
        t->clearPending = k->clearPending = l->clearPending = 1;
        doneGot = rd__replay_frame(&f, 0, false);
        tiled = s_sn.taken - taken0;
        keptN = s_sn.kept - kept0;
        uint32_t tg[RD_ST_MASKS], lv[RD_ST_MASKS], tt[RD_ST_MASKS];
        const unsigned nm = doneGot ? rd__shadow_tile_count(tg, lv, tt, RD_ST_MASKS) : 0;
        for (unsigned i = 0; i < nm; i++) {
            liveSum += lv[i];
            totalSum += tt[i];
        }
        doneGot = doneGot && readScene(t, got, bytes);
    }
    s_sn.testing = 0;
    rd__date_cut_force(-1);
    g_rd.msaaBlocked = wasBlocked;
    rd__frame_free(&f);
    t->clearPending = k->clearPending = l->clearPending = 1;
    rd__shadow_count_forget(); /* the count's target was WORK2 */
    bool pass = false;
    if (!doneRef || !doneGot) {
        snprintf(words, size, "not run: a replay or its readback could not be done");
    } else {
        size_t diff = 0, first = 0;
        for (size_t i = 0; i < bytes; i += 4u) {
            if (memcmp(ref + i, got + i, 4) != 0 && !diff++) {
                first = i / 4u;
            }
        }
        if (diff) {
            snprintf(words, size, "failed: SCENE differs at %zu of %zu texels, the first %zu %zu%s",
                     diff, bytes / 4u, first % t->tw, first / t->tw,
                     rd__snap_tile_env(NULL) == 2 ? ", ICO_RD_SNAP_TILE=sabotage" : "");
        } else if (variant < 2 &&
                   (tiled != 1u || totalSum == 0u || liveSum == 0u || liveSum >= totalSum)) {
            snprintf(words, size,
                     "not run: the composite was not drawn over a mask with dead texels: %llu "
                     "over the live tiles, %llu whole, %u of %u mask texels live",
                     (unsigned long long)tiled, (unsigned long long)keptN, liveSum, totalSum);
        } else {
            pass = true;
            snprintf(words, size,
                     "passed: SCENE the same bytes over %zu texels, %llu composites over the live "
                     "tiles, %u of %u mask texels live",
                     bytes / 4u, (unsigned long long)tiled, liveSum, totalSum);
        }
    }
    free(ref);
    free(got);
    return pass;
}

static bool snFail(const char *words)
{
    s_sn.test = SN_NOT;
    snprintf(s_sn.words, sizeof(s_sn.words), "%s", words);
    rd__log("snap tiles: off for the run (self-test %s): the composites drawn whole", s_sn.words);
    return false;
}

static bool snSelftestRun(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !rd__snap_tile_asked()) {
        return true; /* not asked here: nothing made, nothing to check */
    }
    s_sn.test = SN_NOT_RUN;
    s_sn.words[0] = '\0';
    if (!vulkan()) {
        return snFail("not run: under Vulkan alone");
    }
    if (g_rd.profile.dateStencil) {
        return snFail("not run: DATE takes the stencil bit here (rd_shadow_tile.c's own form)");
    }
    if (!g_rd.vs[RD_VS_SNAP_TILE_QUAD].id && ico_find_shader(RD_SNAP_TILE_QUAD_NAME)) {
        g_rd.vs[RD_VS_SNAP_TILE_QUAD] = rd__make_shader(RD_SNAP_TILE_QUAD_NAME);
    }
    if (!g_rd.fs[RD_FS_SNAP_TILE_COMP].id && ico_find_shader(RD_SNAP_TILE_COMP_NAME)) {
        g_rd.fs[RD_FS_SNAP_TILE_COMP] = rd__make_shader(RD_SNAP_TILE_COMP_NAME);
    }
    if (!g_rd.fsNoDual[RD_FS_SNAP_TILE_COMP].id &&
        ico_find_shader(RD_SNAP_TILE_COMP_NAME "_nodual")) {
        g_rd.fsNoDual[RD_FS_SNAP_TILE_COMP] = rd__make_shader(RD_SNAP_TILE_COMP_NAME "_nodual");
    }
    if (!g_rd.vs[RD_VS_SNAP_TILE_QUAD].id || !g_rd.fs[RD_FS_SNAP_TILE_COMP].id) {
        return snFail("not run: its shaders are not in this build or could not be made");
    }
    /* both casters' frames: a corner (variant 0) and the edges (1).  The
     * corner's shadow lies in the ground's top half, whose alpha MSB is set,
     * so the composite's DATE DATM 0 writes nothing there and a wrong cull
     * leaves SCENE's bytes as they were (ICO_RD_SNAP_TILE=sabotage passed
     * it); the edges' bottom right caster lies under the half DATE passes,
     * as rd_shadow_rects.c's check draws it */
    char words[sizeof(s_sn.words)];
    for (int variant = 0; variant < 2; variant++) {
        if (!rd__snap_tile_selftest_variant(variant, words, sizeof(words))) {
            return snFail(words);
        }
    }
    s_sn.test = SN_PASSED;
    snprintf(s_sn.words, sizeof(s_sn.words), "%s", words);
    rd__log("snap tiles: on (self-test %s)", s_sn.words);
    return true;
}

/* The check's own draws are not the run's: the run's counts and the 10 s
 * block's are put back as they were before it (a refused check left its composites in --stats: rd_snap_tile_ab_sabotage read 4). */
bool rd__snap_tile_selftest(void)
{
    const uint64_t taken = s_sn.taken, kept = s_sn.kept, instances = s_sn.instances;
    uint64_t why[RD_SNT_WHY_COUNT];
    memcpy(why, s_sn.why, sizeof(why));
    const uint64_t bTaken = __atomic_load_n(&s_blk.taken, __ATOMIC_RELAXED);
    const uint64_t bKept = __atomic_load_n(&s_blk.kept, __ATOMIC_RELAXED);
    const uint64_t bInst = __atomic_load_n(&s_blk.instances, __ATOMIC_RELAXED);
    const bool ok = snSelftestRun();
    s_sn.taken = taken;
    s_sn.kept = kept;
    s_sn.instances = instances;
    memcpy(s_sn.why, why, sizeof(why));
    __atomic_store_n(&s_blk.taken, bTaken, __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.kept, bKept, __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.instances, bInst, __ATOMIC_RELAXED);
    return ok;
}
