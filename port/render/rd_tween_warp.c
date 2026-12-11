/* rd_tween_warp.c: a picture between ticks made from the tick's first
 * picture by one re-projecting draw, a pricing unit off by default
 * (rd_tween.h; rd_price_env.h ICO_RD_TWEEN_WARP=stub).  Its purpose is a
 * price: the GPU time of such a picture against the replay of the whole
 * frame, and whether the pacing shows a dear picture and a cheap one in
 * turn evenly.  The picture is wrong wherever something but the camera
 * moved.
 *
 * A tick's first picture (the take): at list 11's start SCENE's open pass
 * ends (list 11 begins its own, loaded, as after the paused scene's take,
 * rd_hold.c), SCENE's colour is copied into the stub's colour copy and its
 * depth into a depth copy (rd__depth_copy_take), and the picture's camera
 * (its world-to-GS-screen matrix, svOf) kept.  The record says it took the
 * copy (RD_TWEEN_TOOK_TAKE): its cost is the first picture's.
 *
 * A later picture of the tick (the warp): lists 0-10's actions are RDC_NOP
 * (their state commands, ordinals and overlay text kept, as the paused
 * scene's held frame), and at list 11's start one pass draws all of SCENE
 * with tween_warp_ps: each pixel reads the copy's depth at its own place,
 * takes that point through this picture's camera back to the world and
 * through the copy's camera to the copy (rd_tween_warp_matrix), and samples
 * the copy's colour there (bilinear, clamped).  Then lists 11-12, the
 * reduction and the present as ever.  Approximations, all of a price's:
 * the depth is read where the pixel is, not where the point was (a forward
 * warp's work); no object's own motion; the fog's sheets, the halos and the
 * particles as the first picture drew them, re-projected with whatever lies
 * behind them; disoccluded pixels take the copy's nearest texel at the
 * clamp; SCENE's depth after the warp is not the scene's (list 11's draws
 * that test it); the GS frame's mapping takes SCENE as covering the gsW x
 * gsH frame about (2048, 2048) (a Full pixel crop not removed).
 *
 * Refused (the frame replayed) without this tick's copy, at another SCENE
 * size, in the MSAA epoch, while the paused scene's hold runs, and where
 * the pipeline cannot be made; each counted for the 10 s clause. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_tween.h"
#include "rd_hold.h"
#include "rd_price_env.h"
#include "rd_replay.h"

enum { TW_NONE = 0, TW_TAKE, TW_WARP };

enum {
    TW_WHY_NO_COPY = 0, /* no copy of this tick (or another SCENE size) */
    TW_WHY_PIPE,        /* the pipeline could not be made */
    TW_WHY_COUNT
};

static struct {
    int now;
    /* the copy and its camera */
    RhiTexture color;
    RhiState colorState;
    uint32_t w, h;
    RhiFormat fmt;
    RdDepthCopy depth;
    bool valid;
    uint32_t tick, gsW, gsH;
    float sv[16], zScale;
    /* this replay's: the tick and the camera (a take's, or the warp's) */
    uint32_t nowTick, nowGsW, nowGsH;
    float nowSv[16];
    /* the draw */
    RhiShader fs;
    RhiPipeline pipe;
    RhiFormat pipeFmt;
    bool pipeFailed;
    /* the held frame of a warp picture */
    RdFrame frame;
    RdCmd *cmds[RD_HOLD_LIST];
    uint32_t caps[RD_HOLD_LIST];
    /* the block's counts and the once-lines */
    uint64_t takes, warps, why[TW_WHY_COUNT];
    bool saidTake, saidWarp, saidRefuse;
} s_tw;

/* ------------------------------------------------------------ the frames */

static void refuse(int why, uint32_t frame)
{
    s_tw.why[why]++;
    if (!s_tw.saidRefuse) {
        s_tw.saidRefuse = true;
        rd__log("tween warp: frame %u's picture between ticks replayed its lists: %s (the first "
                "such picture; the 10 s clause counts every reason)",
                frame,
                why == TW_WHY_PIPE ? "its pipeline could not be made"
                                   : "no copy of the tick's first picture at this SCENE size");
    }
}

/* f's world to GS screen: the VU block's (RdVuCommon.screenView, as
 * rd_interp.c blended it) where the frame has one, else the camera's
 * projection times its view (gsb_MakeCommonMatrix's product, +0xC0 x
 * +0x80; the dumps and fixtures keep the camera, not the block); zeros
 * without either (the matrix then refuses: the copy where the pixel is) */
static void svOf(const RdFrame *f, float sv[16])
{
    if (f->hasVu) {
        memcpy(sv, f->vu.screenView, 16 * sizeof(float));
        return;
    }
    memset(sv, 0, 16 * sizeof(float));
    if (!f->hasCamera) {
        return;
    }
    const float *p = f->camera.proj, *v = f->camera.view;
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            double s = 0.0;
            for (int k = 0; k < 4; k++) {
                s += (double)p[k * 4 + r] * (double)v[c * 4 + k];
            }
            sv[c * 4 + r] = (float)s;
        }
    }
}

/* lists 0-10's actions RDC_NOP, every other field kept (rd_hold.c's rule) */
static const RdFrame *heldFrame(const RdFrame *f)
{
    for (int l = 0; l < RD_HOLD_LIST; l++) {
        const uint32_t n = f->lists[l].count;
        if (n > s_tw.caps[l]) {
            RdCmd *g = realloc(s_tw.cmds[l], (size_t)n * sizeof(RdCmd));
            if (!g) {
                return NULL;
            }
            s_tw.cmds[l] = g;
            s_tw.caps[l] = n;
        }
    }
    s_tw.frame = *f;
    for (int l = 0; l < RD_HOLD_LIST; l++) {
        const uint32_t n = f->lists[l].count;
        if (n) {
            memcpy(s_tw.cmds[l], f->lists[l].cmds, (size_t)n * sizeof(RdCmd));
        }
        for (uint32_t i = 0; i < n; i++) {
            RdCmd *c = &s_tw.cmds[l][i];
            if (!rd__cmd_is_state(c->type) && c->type != RDC_OVERLAY_TEXT) {
                c->type = RDC_NOP;
            }
        }
        s_tw.frame.lists[l].cmds = s_tw.cmds[l];
        s_tw.frame.lists[l].cap = n;
    }
    return &s_tw.frame;
}

const RdFrame *rd__tween_warp_frame(const RdFrame *f, int keep, bool picture, bool first)
{
    s_tw.now = TW_NONE;
    if (rd__price_tween_warp() != RD_TWEEN_WARP_STUB) {
        s_tw.valid = false;
        return f;
    }
    if (!picture || keep || rd__hold_active() || g_rd.passSamples > 1) {
        /* not one of rd_interp.c's pictures (a self-test's replay, the
           bench's, a keep frame): the copy stays its tick's */
        return f;
    }
    s_tw.nowTick = f->number;
    s_tw.nowGsW = f->gsW;
    s_tw.nowGsH = f->gsH;
    svOf(f, s_tw.nowSv);
    if (first) {
        s_tw.valid = false;
        s_tw.now = TW_TAKE;
        return f;
    }
    const RdTargetRec *tc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!s_tw.valid || s_tw.tick != f->number || !tc || tc->tw != s_tw.w || tc->th != s_tw.h) {
        refuse(TW_WHY_NO_COPY, f->number);
        return f;
    }
    if (s_tw.pipeFailed) {
        refuse(TW_WHY_PIPE, f->number);
        return f;
    }
    const RdFrame *h = heldFrame(f);
    if (!h) {
        refuse(TW_WHY_NO_COPY, f->number);
        return f;
    }
    s_tw.now = TW_WARP;
    g_rdPerf.tweenPrice |= (uint8_t)RD_TWEEN_TOOK_WARP;
    return h;
}

/* ------------------------------------------------------------ list 11 */

static bool colorEnsure(const RdTargetRec *tc)
{
    if (s_tw.color.id && s_tw.w == tc->tw && s_tw.h == tc->th && s_tw.fmt == tc->format) {
        return true;
    }
    if (s_tw.color.id) {
        rd__retire_texture(s_tw.color);
    }
    s_tw.color = rhi_create_texture(&(RhiTextureDesc){tc->tw, tc->th, 1, tc->format,
                                                      RHI_TEX_SAMPLED | RHI_TEX_COPY_DST,
                                                      "rd tween warp copy", 0});
    s_tw.colorState = RHI_STATE_UNDEFINED;
    s_tw.w = tc->tw;
    s_tw.h = tc->th;
    s_tw.fmt = tc->format;
    return s_tw.color.id != 0;
}

static void take(struct Replay *r)
{
    RdTargetRec *tc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!tc || !tc->color.id || !tc->withDepth || !tc->depth.id || !colorEnsure(tc)) {
        return;
    }
    rd__replay_end_pass(r); /* list 11 begins its own pass on SCENE, loaded */
    const RhiCommandList cl = rd__replay_cl();
    rd__transition(cl, tc->color, &tc->colorState, RHI_STATE_COPY_SRC);
    rd__transition(cl, s_tw.color, &s_tw.colorState, RHI_STATE_COPY_DST);
    rhi_cmd_copy_texture(cl, tc->color, (RhiRect){0, 0, tc->tw, tc->th}, s_tw.color, 0, 0);
    rd__transition(cl, s_tw.color, &s_tw.colorState, RHI_STATE_SHADER_READ);
    const RhiTexture z = rd__depth_copy_take(cl, tc, &s_tw.depth, "rd tween warp depth");
    if (!z.id) {
        return;
    }
    s_tw.valid = true;
    s_tw.tick = s_tw.nowTick;
    s_tw.gsW = s_tw.nowGsW;
    s_tw.gsH = s_tw.nowGsH;
    memcpy(s_tw.sv, s_tw.nowSv, sizeof(s_tw.sv));
    s_tw.zScale = rd_target_z_scale(rd_target(RD_TARGET_SCENE));
    s_tw.takes++;
    g_rdPerf.tweenPrice |= (uint8_t)RD_TWEEN_TOOK_TAKE;
    if (!s_tw.saidTake) {
        s_tw.saidTake = true;
        rd__log("tween warp: frame %u's first picture: SCENE's colour and depth copied at list "
                "11's start (%ux%u texels, the pass ended there), the tick's camera kept; every "
                "first picture so (ICO_RD_TWEEN_WARP=stub; reported once)",
                s_tw.tick, tc->tw, tc->th);
    }
}

static bool pipeEnsure(RhiFormat fmt)
{
    if (s_tw.pipe.id && s_tw.pipeFmt == fmt) {
        return true;
    }
    if (!s_tw.fs.id) {
        s_tw.fs = rd__make_shader("tween_warp_ps");
    }
    if (!s_tw.fs.id) {
        s_tw.pipeFailed = true;
        return false;
    }
    if (s_tw.pipe.id) {
        rhi_destroy_pipeline(s_tw.pipe);
        s_tw.pipe = (RhiPipeline){0};
    }
    RhiBindGroupLayout layouts[3] = {g_rd.layoutFrame, g_rd.layoutDraw, g_rd.layoutTex};
    RhiPipelineDesc d;
    memset(&d, 0, sizeof(d));
    d.vertex = g_rd.vs[RD_VS_BLIT];
    d.fragment = s_tw.fs;
    d.layouts = layouts;
    d.layoutCount = 3;
    d.cullNone = true;
    d.colorCount = 1;
    d.colorFormats[0] = fmt;
    d.blend[0].srcColor = RHI_BF_ONE;
    d.blend[0].dstColor = RHI_BF_ZERO;
    d.blend[0].colorOp = RHI_BO_ADD;
    d.blend[0].srcAlpha = RHI_BF_ONE;
    d.blend[0].dstAlpha = RHI_BF_ZERO;
    d.blend[0].alphaOp = RHI_BO_ADD;
    d.blend[0].writeMask = 0xF;
    d.topology = RHI_TOPO_TRIANGLE_LIST;
    d.debugName = "rd tween warp";
    rd__pipeline_note_begin(d.debugName);
    s_tw.pipe = rhi_create_pipeline(&d);
    rd__pipeline_note_end();
    if (!s_tw.pipe.id) {
        s_tw.pipeFailed = true;
        return false;
    }
    rd__stats_here()->pipelineCreates++;
    s_tw.pipeFmt = fmt;
    return true;
}

static void warp(struct Replay *r)
{
    RdTargetRec *tc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!tc || !tc->color.id || !s_tw.color.id || !s_tw.depth.tex.id || !pipeEnsure(tc->format)) {
        return;
    }
    float rows[12];
    const bool moved =
        rd_tween_warp_matrix(s_tw.sv, s_tw.nowSv, s_tw.gsW, s_tw.gsH, s_tw.zScale, rows);
    if (!moved) {
        /* the copy where the pixel is */
        memset(rows, 0, sizeof(rows));
        rows[0] = 1.0f;
        rows[5] = 1.0f;
        rows[11] = 1.0f;
    }
    rd__replay_end_pass(r);
    const RhiCommandList cl = rd__replay_cl();
    rd__transition(cl, s_tw.color, &s_tw.colorState, RHI_STATE_SHADER_READ);
    rd__transition(cl, tc->color, &tc->colorState, RHI_STATE_RENDER_TARGET);
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    rd__perf_pass(cl, RD_PERF_PASS_RENDER, scene, tc->tw, tc->th, r->perfPost);
    rhi_cmd_checkpoint(
        cl, rd__replay_pass_push(RD_PASSK_PASS, scene, tc->tw, tc->th, 0, 0, 0, 0, r->perfPost));
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = tc->color;
    p.color[0].load = RHI_LOAD_DONT_CARE; /* every texel written */
    p.colorCount = 1;
    p.width = tc->tw;
    p.height = tc->th;
    rhi_cmd_begin_render_pass(cl, &p);
    rd__replay_viewport(tc->tw, tc->th);
    const RhiRect all = {0, 0, tc->tw, tc->th};
    rhi_cmd_set_scissor(cl, &all);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.uvRect[2] = (float)tc->tw;
    cb.uvRect[3] = (float)tc->th;
    cb.tex[0] = (float)tc->tw;
    cb.tex[1] = (float)tc->th;
    cb.tex[2] = 1.0f / (float)tc->tw;
    cb.tex[3] = 1.0f / (float)tc->th;
    memcpy(cb.param, &rows[0], sizeof(cb.param));
    memcpy(cb.scale, &rows[4], sizeof(cb.scale));
    memcpy(cb.aux0, &rows[8], sizeof(cb.aux0)); /* asfloat in the shader */
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = s_tw.color;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = s_tw.depth.tex;
    b[2].aspect = RHI_ASPECT_DEPTH;
    const RhiBindGroup g2 = rhi_create_bind_group(&(RhiBindGroupDesc){g_rd.layoutTex, b, 3});
    if (g2.id) {
        rd__set_pipeline(cl, s_tw.pipe, NULL);
        rd__bind_uniform(cl, 0, rd__frame_group(tc->tw, tc->th, 0.0f, 0.0f));
        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
        rhi_cmd_set_bind_group(cl, 2, g2);
        rd__replay_draw(cl, 3, 0, 1);
        rd__stats_here()->draws++;
    }
    rhi_cmd_end_render_pass(cl);
    r->writeSerial++; /* SCENE's colour written (DATE's snapshot taken again) */
    s_tw.warps++;
    if (!s_tw.saidWarp) {
        s_tw.saidWarp = true;
        rd__log("tween warp: frame %u's picture between ticks: lists 0-10 not replayed, SCENE "
                "drawn from the tick's first picture's copy by one full-size pass (%ux%u "
                "texels) re-projecting it by the camera's change (%s), then lists 11-12; no "
                "object's motion, no disocclusion filled: the picture is wrong, a price "
                "(ICO_RD_TWEEN_WARP=stub; reported once)",
                s_tw.nowTick, tc->tw, tc->th,
                moved ? "the two pictures' cameras" : "none: a camera not invertible");
    }
}

void rd__tween_warp_list(struct Replay *r)
{
    if (s_tw.now == TW_TAKE) {
        take(r);
    } else if (s_tw.now == TW_WARP) {
        warp(r);
    }
    s_tw.now = TW_NONE;
}

void rd__tween_warp_forget(void)
{
    if (s_tw.color.id) {
        rd__retire_texture(s_tw.color);
    }
    rd__depth_copy_free(&s_tw.depth);
    s_tw.color = (RhiTexture){0};
    s_tw.valid = false;
}

void rd__tween_warp_text(char *out, size_t size, size_t *at)
{
    if (s_tw.takes + s_tw.warps + s_tw.why[TW_WHY_NO_COPY] + s_tw.why[TW_WHY_PIPE] == 0) {
        return;
    }
    const int n = snprintf(out + *at, size - *at,
                           "; tween warp: %llu first pictures copied SCENE, %llu pictures "
                           "between ticks drawn by the warp, %llu replayed (no copy %llu, no "
                           "pipeline %llu)",
                           (unsigned long long)s_tw.takes, (unsigned long long)s_tw.warps,
                           (unsigned long long)(s_tw.why[TW_WHY_NO_COPY] + s_tw.why[TW_WHY_PIPE]),
                           (unsigned long long)s_tw.why[TW_WHY_NO_COPY],
                           (unsigned long long)s_tw.why[TW_WHY_PIPE]);
    if (n > 0) {
        *at += (size_t)n < size - *at ? (size_t)n : size - *at - 1;
    }
    s_tw.takes = s_tw.warps = 0;
    memset(s_tw.why, 0, sizeof(s_tw.why));
}
