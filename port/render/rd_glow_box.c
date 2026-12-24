/* rd_glow_box.c: the glow's WORK2 into WORK0 in two passes: the switch, the
 * counts and the lines (rd_glow_box.h says what, why and why exact; the
 * passes are rd_aura_box.c's). */
#include "rd_glow_box.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_check_kept.h"
#include "rd_aura_rows.h" /* the rows pass's fixed entries and their gate */
#include "rd_internal.h"
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_GB_WHY_COUNT] = {
    "off",
    "a destination read, DATE, a depth target, a part mask or another entry",
    "WORK0 not at its GS size",
    "its pipelines missing",
    "no memory for ROWBOX",
};

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    int force; /* -1 none */
    /* the start-up self-test (rd__glow_box_selftest): -1 not run yet, 0
       failed (off for the run), 1 passed, 2 not run with a reason (held,
       tried again at the next SCENE size) */
    int test;
    char words[320];
    uint64_t taken, kept, why[RD_GB_WHY_COUNT];
    uint32_t w, h;
    bool said[RD_GB_WHY_COUNT], saidTaken;
} s_gb = {.env = -2, .asked = -1, .force = -1, .test = -1};

/* the 10 s line's sums (the window's thread takes them) */
static struct {
    uint64_t taken, kept, why[RD_GB_WHY_COUNT];
} s_blk;

int rd__glow_box_env(void)
{
    if (s_gb.env == -2) {
        const char *e = getenv("ICO_RD_GLOW_BOX"); /* the tests' word: no config key */
        s_gb.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                   : strcmp(e, "checksabotage") == 0              ? 3
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_gb.env < 0) {
            rd__log("glow box: ICO_RD_GLOW_BOX=%s is none of 0, 1, sabotage, checksabotage: unset",
                    e);
        }
    }
    return s_gb.env;
}

static bool asked(void)
{
    if (s_gb.asked < 0) {
        const int e = rd__glow_box_env();
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_gb.asked = (e >= 1 || (e < 0 && RD_GLOW_BOX_DEFAULT)) && !lost ? 1 : 0;
        rd__log("glow box: %s (%s): the glow's WORK2 into WORK0 above 1x in two passes, the area "
                "box's rounded rows into a ROWBOX of its own (fx_aura_rows16_ps's 16 loads a "
                "texel, or fx_aura_rows_ps) then WORK0's sum of them (fx_aura_sum_ps), in place "
                "of fx_box9x13_ps's 117 loads a WORK0 texel: the aura's feedback read's two "
                "passes, the same bytes",
                s_gb.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0                ? "ICO_RD_GLOW_BOX=0"
                : e == 1              ? "ICO_RD_GLOW_BOX=1"
                : e == 2              ? "ICO_RD_GLOW_BOX=sabotage"
                : e == 3              ? "ICO_RD_GLOW_BOX=checksabotage"
                : lost                ? "the loss ladder: a start after a lost one"
                : RD_GLOW_BOX_DEFAULT ? "the build's default, on in a release"
                                      : "the build's default");
    }
    return s_gb.asked != 0;
}

bool rd__glow_box_wanted(void)
{
    if (s_gb.force >= 0) {
        return s_gb.force == 1; /* the rc bench's variant: no check (as the bench rows) */
    }
    /* on only once its own start-up self-test drew both forms on this
       device byte for byte (the third review's M1: the two passes had never
       drawn in play on the desktop classes, where the aura box is off) */
    return asked() && s_gb.test == 1;
}

int rd__glow_box_test(void)
{
    return s_gb.test;
}

void rd__glow_box_force(int v)
{
    s_gb.force = v < 0 ? -1 : (v ? 1 : 0);
}

float rd__glow_box_sabotage_du(void)
{
    return rd__glow_box_env() == 2 && s_gb.force < 0 ? 16.0f : 0.0f;
}

bool rd__glow_box_kept(int why)
{
    if (why < 0 || why >= RD_GB_WHY_COUNT) {
        why = RD_GB_WHY_FORM;
    }
    s_gb.kept++;
    s_gb.why[why]++;
    __atomic_fetch_add(&s_blk.kept, 1u, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_blk.why[why], 1u, __ATOMIC_RELAXED);
    if (why != RD_GB_WHY_OFF && !s_gb.said[why]) {
        s_gb.said[why] = true;
        rd__log("glow box: the glow's WORK2 into WORK0 kept its one pass: %s, frame %u (reported "
                "once for this reason)",
                kWhy[why], g_rd.replayCounter);
    }
    return false;
}

void rd__glow_box_taken(uint32_t w, uint32_t h)
{
    s_gb.taken++;
    s_gb.w = w;
    s_gb.h = h;
    __atomic_fetch_add(&s_blk.taken, 1u, __ATOMIC_RELAXED);
    if (!s_gb.saidTaken) {
        s_gb.saidTaken = true;
        rd__log("glow box: the glow's WORK2 into WORK0 in two passes (ROWBOX %ux%u, then WORK0's "
                "sum), frame %u (reported once)",
                w, h, g_rd.replayCounter);
    }
}

void rd__glow_box_init(void)
{
    s_gb.test = -1; /* a renderer's own self-test */
    s_gb.words[0] = '\0';
    s_gb.taken = s_gb.kept = 0;
    memset(s_gb.why, 0, sizeof(s_gb.why));
    memset(s_gb.said, 0, sizeof(s_gb.said));
    s_gb.saidTaken = false;
    memset(&s_blk, 0, sizeof(s_blk));
}

void rd__glow_box_line(void)
{
    const uint64_t t = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t k = __atomic_exchange_n(&s_blk.kept, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_GB_WHY_COUNT];
    for (int i = 0; i < RD_GB_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (t == 0 && k == w[RD_GB_WHY_OFF]) {
        return;
    }
    fprintf(stderr,
            "window: glow box: %llu of %llu glow reductions in two passes (ROWBOX %ux%u), %llu "
            "in one (%llu off, %llu form, %llu scale, %llu pipelines, %llu memory)\n",
            (unsigned long long)t, (unsigned long long)(t + k), s_gb.w, s_gb.h,
            (unsigned long long)k, (unsigned long long)w[RD_GB_WHY_OFF],
            (unsigned long long)w[RD_GB_WHY_FORM], (unsigned long long)w[RD_GB_WHY_SCALE],
            (unsigned long long)w[RD_GB_WHY_PIPES], (unsigned long long)w[RD_GB_WHY_MEMORY]);
}

void rd__glow_box_text(char *out, size_t size)
{
    snprintf(out, size,
             "glow box %s: %llu glow reductions in two passes, %llu in one (%llu form, %llu "
             "scale, %llu pipelines; self-test %s)",
             rd__glow_box_wanted() ? "on" : "off", (unsigned long long)s_gb.taken,
             (unsigned long long)s_gb.kept, (unsigned long long)s_gb.why[RD_GB_WHY_FORM],
             (unsigned long long)s_gb.why[RD_GB_WHY_SCALE],
             (unsigned long long)s_gb.why[RD_GB_WHY_PIPES],
             s_gb.test == 1   ? "passed"
             : s_gb.test == 0 ? "failed"
             : s_gb.test == 2 ? "not run"
                              : "not yet");
}

void rd__glow_box_counts(uint64_t *taken, uint64_t *kept)
{
    if (taken) {
        *taken = s_gb.taken;
    }
    if (kept) {
        *kept = s_gb.kept;
    }
}

/* ------------------------------------------------------------ the self-test
 * The third review's M1: the glow's two passes (an RGBA16_UINT ROWBOX by
 * the rows pass, then fx_aura_sum_ps into WORK0) are drawn in play on every
 * class once this unit is on, where the aura's own two passes are on only
 * on the tile-based classes (rd_profile.c auraBox): on desktop Vulkan,
 * D3D12, D3D11 and OpenGL no play had drawn them.  So the unit is on only
 * after this check drew both forms on the device byte for byte:
 *   arm 0  the one-pass reduction: fx_sprite_ps (the key rd_aura_box.c
 *          replaces, rd__blur_key's without a blend, depth or part mask)
 *          over the whole destination;
 *   arm 1  the two passes as rd_aura_box.c draws them: the rows pass
 *          (rd__aura_rows_pick's entry where the fixed taps take the case,
 *          else fx_aura_rows_ps) into a ROWBOX of the destination's width
 *          and the source's height, FrameCB at the destination's origin,
 *          scale 1, no crop, then fx_aura_sum_ps over the destination with
 *          the same DrawCB;
 *   arm 2  arm 0 again (a reference that does not give its own bytes twice
 *          is no verdict: "not run").
 * From a random RGBA8 source into an RGBA8 destination cleared first, read
 * back and compared texel for texel (arm 1 against arm 0).  The DrawCB is
 * doBlurSpriteDraw's for the glow's reduction (TCC, LINEAR, the clamps,
 * PABE, RGBAQ 128; the steps by blurAbove1xSteps' rule; Full pixel's crop
 * from the source's ox).  The cases:
 *   own  SCENE's own GS frame, texels, scale and crop as the source (WORK2
 *        is made at SCENE's), into a destination at scale 1 of half its
 *        width and two sevenths of its height (WORK0 408 x 128 for an 816 x
 *        448 frame); left out where SCENE is at 1x (no step: the glow's
 *        reduction is not drawn above 1x there)
 *   2x   GS 192 x 196 at 2 x 2 (384 x 392 texels) into 96 x 56
 * "not run" (no texture, pipeline, command list or readback, the arms not
 * steady) is never "failed": held, tried again at the next SCENE size.
 *   rd: glow box: on (self-test passed: N texels of WORK0 the same by
 *       fx_aura_sum_ps after the rows by E, cases own 3040x1440 at
 *       3.725x2.812 and 2x)
 *   rd: glow box: off for the run (self-test failed at texel ...)
 *   rd: glow box: held (self-test not run: ...)
 * ICO_RD_GLOW_BOX=checksabotage (the tests' word): arm 1's rows pass one GS
 * texel of U on, so the check must fail. */
typedef struct GbxCase {
    const char *name;
    uint32_t dw, dh; /* the destination's texels and GS frame (scale 1) */
    uint32_t gw, gh; /* the source's GS frame */
    float sx, sy;    /* its texels a GS texel */
    uint32_t sw, sh; /* its texels */
    float crop;      /* Full pixel's texels left out at its left (RdTargetRec.ox) */
} GbxCase;

static uint8_t gbxLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x2545F491u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

static uint32_t gbxPow2(uint32_t v)
{
    uint32_t t = 1u;
    while (t < v && t < 4096u) {
        t <<= 1u;
    }
    return t;
}

/* the glow's DrawCB for case c (doBlurSpriteDraw's words); 0: no step
   leaves the GS's filter (blurAbove1xSteps), the case is not drawn above 1x */
static uint32_t gbxCb(const GbxCase *c, IcoDrawCB *cb)
{
    const int32_t ox = (int32_t)(2048u - (c->dw >> 1)), oy = (int32_t)(2048u - (c->dh >> 1));
    memset(cb, 0, sizeof(*cb));
    const double kx = (double)c->gw / (double)c->dw * (double)c->sx * 32.0;
    const double ky = (double)c->gh / (double)c->dh * (double)c->sy * 32.0;
    const uint32_t stx = kx >= RD_FX_STEP_MAX ? RD_FX_STEP_MAX : (uint32_t)floor(kx + 0.5);
    const uint32_t sty = ky >= RD_FX_STEP_MAX ? RD_FX_STEP_MAX : (uint32_t)floor(ky + 0.5);
    const bool leaves = stx > RD_FX_BOX_MIN32 || sty > RD_FX_BOX_MIN32 ||
                        (stx > 0 && stx < RD_FX_BSPLINE_MAX32) ||
                        (sty > 0 && sty < RD_FX_BSPLINE_MAX32);
    if (!leaves || (c->sx == 1.0f && c->sy == 1.0f)) {
        return 0;
    }
    for (int k = 0; k < 4; k++) {
        cb->col[k] = 128u;
    }
    cb->mode[0] = (uint32_t)RD_FXF_TEXTURED | (uint32_t)RD_FXF_TCC | (uint32_t)RD_FXF_LINEAR |
                  (uint32_t)RD_FXF_CLAMP_S | (uint32_t)RD_FXF_CLAMP_T | (uint32_t)RD_FXF_PABE |
                  (uint32_t)RD_FXF_ABOVE1X;
    cb->mode[1] = 0u; /* TEXFMT RGBA32 */
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_AS);
    cb->blend[2] = 1u;
    cb->param[0] = (float)(16 * ox);
    cb->param[1] = (float)(16 * oy);
    cb->param[2] = (float)(16 * ox + 16 * (int32_t)c->dw);
    cb->param[3] = (float)(16 * oy + 16 * (int32_t)c->dh);
    cb->uvRect[0] = 8.0f;
    cb->uvRect[1] = 8.0f;
    cb->uvRect[2] = 8.0f + 16.0f * (float)c->gw;
    cb->uvRect[3] = 8.0f + 16.0f * (float)c->gh;
    cb->tex[0] = (float)gbxPow2(c->gw);
    cb->tex[1] = (float)gbxPow2(c->gh);
    cb->tex[2] = (float)c->sw;
    cb->tex[3] = (float)c->sh;
    cb->scale[0] = c->sx;
    cb->scale[1] = c->sy;
    if (c->crop > 0.0f) {
        cb->scale[2] = c->crop / (float)c->sw; /* Full pixel (fx_sprite.hlsl fx_src_crop16) */
    }
    cb->scale[3] = (float)(stx * 4096u + sty);
    rd__replay_blur_aux1(cb);
    return stx * 4096u + sty;
}

static RhiBindGroup gbxGroup(RhiTexture t1, RhiTexture t2, RdFilter f)
{
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = t1;
    b[0].aspect = RHI_ASPECT_COLOR;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = rd__sampler(f, f, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = t2;
    b[2].aspect = RHI_ASPECT_COLOR;
    return rd__replay_bind_group(g_rd.layoutTex, b, 3);
}

typedef struct GbxOut {
    const char *why; /* not run */
    int bad;         /* the first texel arm 1 differs at, -1 none */
    uint8_t got[4], want[4];
    int rowsEntry; /* 0 the loop, 16 or 24 a fixed window */
} GbxOut;

/* one render pass over dst (cleared to a fixed colour) with one triangle */
static void gbxPass(RhiCommandList cl, RhiTexture t, RhiState *st, uint32_t w, uint32_t h,
                    bool uint, RhiPipeline p, const RdPipeKeyInt *k, RdUniform frame, RdUniform du,
                    RhiBindGroup g)
{
    rd__transition(cl, t, st, RHI_STATE_RENDER_TARGET);
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    rp.color[0].texture = t;
    rp.color[0].load = uint ? RHI_LOAD_DONT_CARE : RHI_LOAD_CLEAR;
    rp.color[0].clear[0] = 0.25f;
    rp.color[0].clear[3] = 1.0f;
    rp.color[0].store = RHI_STORE_STORE;
    rp.colorCount = 1;
    rp.width = w;
    rp.height = h;
    rhi_cmd_begin_render_pass(cl, &rp);
    const RhiViewport vp = {0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
    rhi_cmd_set_viewport(cl, &vp);
    const RhiRect all = {0, 0, w, h};
    rhi_cmd_set_scissor(cl, &all);
    rd__set_pipeline(cl, p, k);
    rd__bind_uniform(cl, 0, frame);
    rd__bind_uniform(cl, 1, du);
    rhi_cmd_set_bind_group(cl, 2, g);
    rhi_cmd_draw(cl, 3, 0, 1);
    rhi_cmd_end_render_pass(cl);
}

static bool gbxRun(const GbxCase *c, bool sabotage, GbxOut *o, uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t sPitch = (c->sw * 4u + a - 1u) / a * a;
    const uint64_t sBytes = (uint64_t)sPitch * c->sh;
    IcoDrawCB cb, rowsCb;
    o->why = NULL;
    o->bad = -1;
    o->rowsEntry = 0;
    (void)gbxCb(c, &cb);
    rowsCb = cb;
    if (sabotage) {
        rowsCb.uvRect[0] += 16.0f; /* the tests' word: one GS texel of U on */
    }
    /* the keys: the one-pass reduction's, its sum's, the rows pass's as
       rd_aura_box.c picks it (not counted: rd_glow_band.c gbdKey's rule) */
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.colorMask = 0xF;
    const RdPipeKeyInt kOne = rd__blur_key(&s, fmt, RHI_FMT_UNKNOWN, NULL, 0);
    RdPipeKeyInt kSum = kOne;
    kSum.fs = RD_FS_FX_AURA_SUM;
    RdPipeKeyInt kRows = rd__post_key(RD_VS_FX_RECT, RD_FS_FX_AURA_ROWS, RHI_FMT_RGBA16_UINT);
    int wx = 0;
    if (rd__aura_rows_on() && rd__aura_rows_why(&cb, &wx) == RD_AFR_WHY_NONE) {
        const RdFsId fs = wx == 24 ? RD_FS_AURA_ROWS24 : RD_FS_AURA_ROWS16;
        if (g_rd.fs[fs].id) {
            kRows = rd__post_key(RD_VS_FX_RECT, fs, RHI_FMT_RGBA16_UINT);
            o->rowsEntry = wx;
        }
    }
    const RhiPipeline pOne = rd__get_pipeline(&kOne), pSum = rd__get_pipeline(&kSum);
    const RhiPipeline pRows = rd__get_pipeline(&kRows);
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC;
    RhiTexture src = rhi_create_texture(&(RhiTextureDesc){
        c->sw, c->sh, 1, fmt, RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, "rd glow box test source", 0});
    RhiTexture rows = rhi_create_texture(&(RhiTextureDesc){c->dw, c->sh, 1, RHI_FMT_RGBA16_UINT,
                                                           RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED,
                                                           "rd glow box test ROWBOX", 0});
    RhiTexture dst[3];
    for (int k = 0; k < 3; k++) {
        dst[k] = rhi_create_texture(
            &(RhiTextureDesc){c->dw, c->dh, 1, fmt, usage, "rd glow box test WORK0", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd glow box test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(c->dw * 4u + 1024u) * c->dh + 4096u;
    uint8_t *back[3] = {malloc(backSize), malloc(backSize), malloc(backSize)};
    uint32_t pitch[3] = {0, 0, 0};
    if (!src.id || !rows.id || !dst[0].id || !dst[1].id || !dst[2].id || !m || !back[0] ||
        !back[1] || !back[2]) {
        o->why = "no memory for its textures";
    } else if (!pOne.id || !pSum.id || !pRows.id) {
        o->why = "its pipelines missing";
    }
    if (!o->why) {
        for (uint32_t y = 0; y < c->sh; y++) {
            for (uint32_t x = 0; x < c->sw * 4u; x++) {
                m[(size_t)y * sPitch + x] = gbxLevel(y * c->sw * 4u + x, 71u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            o->why = "no command list";
        } else {
            rd__upload_textures(cl);
            RhiState ss = RHI_STATE_UNDEFINED, rs = RHI_STATE_UNDEFINED;
            RhiState ds[3] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, 0, sPitch, src, 0,
                                           (RhiRect){0, 0, c->sw, c->sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            const float ox = (float)(2048u - (c->dw >> 1)), oy = (float)(2048u - (c->dh >> 1));
            /* the destination's FrameCB, and rd_aura_box.c pass A's: its
               origin over ROWBOX's size, scale 1, no crop */
            const RdUniform fDst =
                rd__frame_group_ex(c->dw, c->dh, ox, oy, 1.0f / 16777216.0f, 1.0f, 1.0f, 1.0f);
            const RdUniform fRows =
                rd__frame_group_ex(c->dw, c->sh, ox, oy, 1.0f / 16777216.0f, 1.0f, 1.0f, 1.0f);
            const RdUniform du = rd__draw_group(&cb), duRows = rd__draw_group(&rowsCb);
            const RhiBindGroup gOne = gbxGroup(src, g_rd.dummy, RD_FILTER_LINEAR);
            const RhiBindGroup gA = gbxGroup(src, g_rd.dummy, RD_FILTER_NEAREST);
            const RhiBindGroup gB = gbxGroup(rows, rows, RD_FILTER_NEAREST);
            if (!gOne.id || !gA.id || !gB.id || !fDst.group.id || !fRows.group.id) {
                o->why = "no bind group";
            } else {
                gbxPass(cl, dst[0], &ds[0], c->dw, c->dh, false, pOne, &kOne, fDst, du, gOne);
                gbxPass(cl, rows, &rs, c->dw, c->sh, true, pRows, &kRows, fRows, duRows, gA);
                rd__transition(cl, rows, &rs, RHI_STATE_SHADER_READ);
                gbxPass(cl, dst[1], &ds[1], c->dw, c->dh, false, pSum, &kSum, fDst, du, gB);
                gbxPass(cl, dst[2], &ds[2], c->dw, c->dh, false, pOne, &kOne, fDst, du, gOne);
            }
            for (int k = 0; k < 3; k++) {
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_COPY_SRC);
            }
            rhi_end_commands(cl);
            rhi_submit(cl);
            rhi_wait_idle();
        }
        for (int k = 0; k < 3 && !o->why; k++) {
            if (rhi_device_lost() ||
                !rhi_readback_texture(dst[k], RHI_ASPECT_COLOR, back[k], backSize, &pitch[k]) ||
                pitch[k] < c->dw * 4u || (size_t)pitch[k] * c->dh > backSize) {
                o->why = rhi_device_lost() ? "the graphics device was lost" : "its readback failed";
            }
        }
        /* arm 2 against arm 0 first (steady), then arm 1 against arm 0 */
        for (uint32_t i = 0; !o->why && i < c->dw * c->dh; i++) {
            const uint32_t x = i % c->dw, y = i / c->dw;
            if (memcmp(back[0] + (size_t)y * pitch[0] + x * 4u,
                       back[2] + (size_t)y * pitch[2] + x * 4u, 4) != 0) {
                o->why = "the one-pass reduction drew other bytes the second time";
            }
        }
        for (uint32_t i = 0; !o->why && o->bad < 0 && i < c->dw * c->dh; i++) {
            const uint32_t x = i % c->dw, y = i / c->dw;
            memcpy(o->want, back[0] + (size_t)y * pitch[0] + x * 4u, 4);
            memcpy(o->got, back[1] + (size_t)y * pitch[1] + x * 4u, 4);
            if (memcmp(o->got, o->want, 4) != 0) {
                o->bad = (int)i;
            }
        }
        if (!o->why) {
            *texels += (uint64_t)c->dw * c->dh;
        }
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    rhi_wait_idle();
    if (src.id) {
        rhi_destroy_texture(src);
    }
    if (rows.id) {
        rhi_destroy_texture(rows);
    }
    for (int k = 0; k < 3; k++) {
        if (dst[k].id) {
            rhi_destroy_texture(dst[k]);
        }
        free(back[k]);
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    return o->why == NULL;
}

static bool gbxVerdict(int test, const char *words)
{
    s_gb.test = test;
    snprintf(s_gb.words, sizeof(s_gb.words), "%s", words);
    rd__log("glow box: %s (self-test %s)",
            test == 1   ? "on"
            : test == 0 ? "off for the run"
                        : "held",
            s_gb.words);
    return test != 0;
}

bool rd__glow_box_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !asked()) {
        return true; /* not asked here: nothing made, nothing to check */
    }
    if (s_gb.test == 0) {
        return false; /* failed: off for the run, not tried again */
    }
    bool kept;
    if (RD_CHECK_KEPT(&kept, RD_KEPT_P(s_gb.test), RD_KEPT_P(s_gb.words))) {
        return kept; /* this size, drawn under the same state, before in this run */
    }
    if (!g_rd.fs[RD_FS_FX_AURA_ROWS].id || !g_rd.fs[RD_FS_FX_AURA_SUM].id ||
        !g_rd.vs[RD_VS_FX_RECT].id) {
        rd__kept_decided();
        return gbxVerdict(2, "not run: fx_aura_rows_ps or fx_aura_sum_ps not in this build");
    }
    const RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    GbxCase cases[2];
    uint32_t n = 0;
    if (t != NULL && t->w >= 8u && t->h >= 8u && t->tw > 0u && t->th > 0u) {
        cases[n] = (GbxCase){
            "own", t->w / 2u, (t->h * 2u + 6u) / 7u, t->w, t->h, t->sx, t->sy, t->tw, t->th, t->ox};
        IcoDrawCB probe;
        n += gbxCb(&cases[n], &probe) != 0u ? 1u : 0u; /* SCENE at 1x: no step, left out */
    }
    cases[n++] = (GbxCase){"2x", 96, 56, 192, 196, 2.0f, 2.0f, 384, 392, 0.0f};
    const bool sabotage = rd__glow_box_env() == 3;
    uint64_t texels = 0;
    int entries = 0; /* bit 0 the loop, bit 1 the 16 window, bit 2 the 24 */
    char words[300];
    for (uint32_t i = 0; i < n; i++) {
        const GbxCase *c = &cases[i];
        GbxOut o;
        memset(&o, 0, sizeof(o));
        if (!gbxRun(c, sabotage, &o, &texels)) {
            snprintf(words, sizeof(words), "not run: %s, case %s", o.why, c->name);
            return gbxVerdict(2, words);
        }
        /* no brackets in the words: the tests read them up to the next ')' */
        if (o.bad >= 0) {
            snprintf(words, sizeof(words),
                     "failed at texel %d, %u %u, of case %s %ux%u at %.3fx%.3f: two passes %u %u "
                     "%u %u, one pass %u %u %u %u%s",
                     o.bad, (uint32_t)o.bad % c->dw, (uint32_t)o.bad / c->dw, c->name, c->sw, c->sh,
                     (double)c->sx, (double)c->sy, o.got[0], o.got[1], o.got[2], o.got[3],
                     o.want[0], o.want[1], o.want[2], o.want[3],
                     sabotage ? ", ICO_RD_GLOW_BOX=checksabotage" : "");
            return gbxVerdict(0, words);
        }
        entries |= o.rowsEntry == 24 ? 4 : o.rowsEntry == 16 ? 2 : 1;
    }
    snprintf(words, sizeof(words),
             "passed: %llu texels of WORK0 the same by fx_aura_sum_ps after the rows by%s%s%s, "
             "cases %s%s%ux%u at %.3fx%.3f and 2x",
             (unsigned long long)texels, (entries & 1) ? " fx_aura_rows_ps" : "",
             (entries & 2) ? " fx_aura_rows16_ps" : "", (entries & 4) ? " fx_aura_rows24_ps" : "",
             n == 2u ? "own " : "", n == 2u ? "" : "no own: SCENE at 1x ",
             n == 2u ? cases[0].sw : 0u, n == 2u ? cases[0].sh : 0u,
             n == 2u ? (double)cases[0].sx : 1.0, n == 2u ? (double)cases[0].sy : 1.0);
    return gbxVerdict(1, words);
}
