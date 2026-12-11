/* rd_try_fog_half.c: the experiment rows' fog at half and at a quarter of
 * SCENE's size (rd_try_rows.h RD_TR_FOG_HALF, RD_TR_FOG_QUARTER;
 * port/shaders/try_fog_half.hlsl; docs/port/RENDER_PERF_3.md "Experiments
 * priced by rows").  Never in play: only while the bench runs the row or
 * under the tests' word ICO_RD_TRY_ROW.
 *
 * Where.  The fog draws inside SCENE's open pass after the shadow break
 * (rd_fog_early.h, held), reading SCENE's depth (read in place, or a copy
 * taken where the pass began).  This profile cannot read its open pass's
 * own attachments, but the small target is a texture of its own, so the
 * fog's draw may sample it.  The small target's pass therefore sits where
 * SCENE's pass is ended anyway: at the begin of the pass that holds the
 * fog, after its depth source is made ready (rd_fog_ro.c
 * rd__fog_early_take: one call), so no full-target pass is added; the
 * small pass (a quarter or a sixteenth of the pixels) is the added one.
 *
 *   rd__tr_fog_half_pass  rd_fog_ro.c: the small pass, fog_straight_ps
 *                         with the blend off into the small target from
 *                         the fog draw's words kept at the replay before
 *                         (the bench replays one frame, so the same words;
 *                         the first replay of a run draws the fog as
 *                         today)
 *   rd__tr_fog_up         rd_fog_straight.c rd__fog_straight_pipe: the fog's
 *                         own draw turned to try_fog_up_ps (the same key
 *                         and blend) where the small pass ran this replay
 *   rd__tr_fog_group      rd_replay.c doFog: the bind group (the small
 *                         target in the table's place) and the fog draw's
 *                         words kept for the next replay
 *
 * Each fog draw turned counts 1 in g_rdPerf.rowReplaced. */
#include <stdio.h>
#include <string.h>

#include "rd_fog_ro.h"
#include "rd_replay.h"
#include "rd_try_rows.h"
#include "shader_consts.h"

static struct {
    bool have;        /* a fog draw's words kept */
    RdPipeKeyInt key; /* its key (fog_straight_ps's) */
    IcoDrawCB cb;     /* its DrawCB */
    IcoSpriteVertex v[6];
    uint32_t nv;
    uint32_t color, gsW, gsH; /* its colour target and the native frame */
    float zScale;
    RhiTexture half;
    RhiState halfState;
    uint32_t hw, hh, hf;
    uint8_t fmt;
    uint32_t halfReplay; /* the replay the small pass ran in (+1) */
    uint64_t passes, turned;
    bool saidPass, saidTurn;
} s_fh;

static int factorNow(void)
{
    const int k = rd__tr_forced();
    return k == RD_TR_FOG_HALF ? 2 : k == RD_TR_FOG_QUARTER ? 4 : 0;
}

static bool halfMake(const RdTargetRec *tc, uint32_t f)
{
    const uint32_t w = (tc->tw + f - 1u) / f, h = (tc->th + f - 1u) / f;
    if (s_fh.half.id && s_fh.hw == w && s_fh.hh == h && s_fh.fmt == (uint8_t)tc->format) {
        return true;
    }
    if (s_fh.half.id) {
        rhi_destroy_texture(s_fh.half);
    }
    s_fh.half = rhi_create_texture(&(RhiTextureDesc){
        w, h, 1, (RhiFormat)tc->format, RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED, "rd try fog", 0});
    s_fh.halfState = RHI_STATE_UNDEFINED;
    s_fh.hw = w;
    s_fh.hh = h;
    s_fh.fmt = (uint8_t)tc->format;
    return s_fh.half.id != 0;
}

static RhiBindGroup group(RhiTexture depth, RhiViewAspect aspect, RhiTexture t2)
{
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = depth;
    b[0].aspect = aspect;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = t2;
    return rd__replay_bind_group(g_rd.layoutTex, b, 3);
}

void rd__tr_fog_half_pass(Replay *r)
{
    const int f = factorNow();
    if (f == 0 || !s_fh.have || g_rd.noDual) {
        return;
    }
    const RdFogSource *src = rd__fog_early_src();
    RdTargetRec *tc = rd__target_rec(s_fh.color);
    const RhiTexture lut = rd__fog_lut_tex();
    if (!src || !src->tex.id || src->buffer || !src->state || !tc || !lut.id) {
        return;
    }
    RdPipeKeyInt k = s_fh.key;   /* the fog's entry (fog_lut_ps or fog_straight_ps) */
    k.gs.blend = RD_BLEND_COUNT; /* the blend off: the colour and the factor as they are */
    k.gs.pabe = 0;
    k.gs.fba = 0;
    k.gs.colorMask = 0xF;
    k.gs.ztst = RD_ZTST_ALWAYS;
    k.gs.zwrite = RD_ZWRITE_OFF;
    k.depthFmt = RHI_FMT_UNKNOWN;
    k.colorFmt = (uint8_t)tc->format;
    k.dst = 0;
    const RhiPipeline pipe = rd__get_pipeline(&k);
    if (!pipe.id || !halfMake(tc, (uint32_t)f)) {
        return;
    }
    const uint64_t vOff = rd__ring_alloc((uint64_t)s_fh.nv * sizeof(IcoSpriteVertex), 16);
    if (vOff == ~0ull) {
        return;
    }
    const uint32_t slot = rd__ring_slot();
    memcpy(g_rd.ringMap[slot] + vOff, s_fh.v, (size_t)s_fh.nv * sizeof(IcoSpriteVertex));
    rd__replay_end_pass(r);
    RhiCommandList cl = rd__replay_cl();
    rd__transition(cl, src->tex, src->state, RHI_STATE_SHADER_READ);
    rd__transition(cl, s_fh.half, &s_fh.halfState, RHI_STATE_RENDER_TARGET);
    const RhiBindGroup g = group(src->tex, src->aspect, lut);
    if (!g.id) {
        return;
    }
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.colorCount = 1;
    p.color[0].texture = s_fh.half;
    p.color[0].load = RHI_LOAD_CLEAR; /* factor 0 where the fog discards */
    p.color[0].store = RHI_STORE_STORE;
    p.width = s_fh.hw;
    p.height = s_fh.hh;
    rhi_cmd_begin_render_pass(cl, &p);
    /* SCENE's exact viewport taken down by the factor: the small texel h
       covers SCENE's texels h f .. h f + f - 1 */
    RhiViewport vp = rd__replay_exact_viewport(tc->tw, tc->th);
    vp.x /= (float)f;
    vp.y /= (float)f;
    vp.w /= (float)f;
    vp.h /= (float)f;
    rhi_cmd_set_viewport(cl, &vp);
    rhi_cmd_set_scissor(cl, &(const RhiRect){0, 0, s_fh.hw, s_fh.hh});
    IcoDrawCB cb = s_fh.cb;
    cb.mode[0] &= ~(uint32_t)ICO_DF_FBA;  /* the factor itself as the stored alpha */
    cb.uvRect[0] = (float)(s_fh.hw / 2u); /* the dither from the small target's centre */
    cb.uvRect[1] = (float)(s_fh.hh / 2u);
    const float ox = 2048.0f - (float)(s_fh.gsW >> 1), oy = 2048.0f - (float)(s_fh.gsH >> 1);
    rd__set_pipeline(cl, pipe, &k);
    rd__bind_uniform(cl, 0, rd__replay_frame_of_target(tc, ox, oy, s_fh.zScale, true));
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(cl, 2, g);
    rhi_cmd_set_vertex_buffer(cl, 0, g_rd.ring[slot], vOff);
    rd__replay_draw(cl, s_fh.nv, 0, 1);
    rd__stats_here()->draws++;
    rhi_cmd_end_render_pass(cl);
    rd__transition(cl, s_fh.half, &s_fh.halfState, RHI_STATE_SHADER_READ);
    s_fh.hf = (uint32_t)f;
    s_fh.halfReplay = g_rd.replayCounter + 1u;
    s_fh.passes++;
    if (!s_fh.saidPass) {
        s_fh.saidPass = true;
        rd__log("try rows: the fog at 1/%d size: its colour and factor drawn into %ux%u from "
                "SCENE's %ux%u depth before the pass that holds the fog (replay %u, reported "
                "once)",
                f, s_fh.hw, s_fh.hh, tc->tw, tc->th, (unsigned)g_rd.replayCounter);
    }
}

RhiPipeline rd__tr_fog_up(RdPipeKeyInt *k, IcoDrawCB *cb)
{
    const int f = factorNow();
    if (f == 0 || s_fh.halfReplay != g_rd.replayCounter + 1u || s_fh.hf != (uint32_t)f ||
        (k->fs != RD_FS_FOG_STRAIGHT && k->fs != RD_FS_FOG) || k->gs.nodual ||
        cb->col[1] != RD_ZTST_GEQUAL) {
        return (RhiPipeline){0};
    }
    if (!g_rd.fs[RD_FS_TR_FOG_UP].id) {
        g_rd.fs[RD_FS_TR_FOG_UP] = rd__make_shader("try_fog_up_ps");
    }
    RdPipeKeyInt up = *k;
    up.fs = RD_FS_TR_FOG_UP;
    const RhiPipeline pipe = g_rd.fs[RD_FS_TR_FOG_UP].id ? rd__get_pipeline(&up) : (RhiPipeline){0};
    if (!pipe.id) {
        return pipe;
    }
    *k = up;
    cb->param[2] = (float)f; /* the small target's factor (try_fog_half.hlsl) */
    s_fh.turned++;
    if (rd__tr_bench_row()) {
        g_rdPerf.rowReplaced++; /* the bench's count of the fog draws turned */
    }
    if (!s_fh.saidTurn) {
        s_fh.saidTurn = true;
        rd__log("try rows: the fog at 1/%d size applied to SCENE by try_fog_up_ps in the fog's "
                "place (its key and blend; depth-aware: the nearest depth of four at edges) "
                "(replay %u, reported once)",
                f, (unsigned)g_rd.replayCounter);
    }
    return pipe;
}

RhiBindGroup rd__tr_fog_group(Replay *r, RhiBindGroup g2, const RdPipeKeyInt *k,
                              const IcoDrawCB *cb, const void *v, uint32_t nv,
                              const RdFogSource *src, uint32_t zid)
{
    if (factorNow() == 0 || !k || !cb || !v || nv == 0 || nv > 6) {
        return g2;
    }
    const bool up = k->fs == RD_FS_TR_FOG_UP;
    const bool zt = k->fs == RD_FS_FOG_ZTEST; /* the straight entry by the depth test */
    if ((up || zt || k->fs == RD_FS_FOG_STRAIGHT || k->fs == RD_FS_FOG) && !k->gs.nodual &&
        r->st.color == rd_target(RD_TARGET_SCENE).id) {
        /* the words the next replay's small pass draws from */
        s_fh.key = *k;
        s_fh.key.fs = up || zt ? RD_FS_FOG_STRAIGHT : k->fs; /* fog_lut_ps or its straight entry */
        if (zt) {
            s_fh.key.gs.ztst =
                RD_ZTST_ALWAYS; /* its Z test the entry's own again (rd_fog_ztest.h) */
        }
        s_fh.cb = *cb;
        s_fh.cb.param[2] = 0.0f;
        memcpy(s_fh.v, v, (size_t)nv * sizeof(IcoSpriteVertex));
        s_fh.nv = nv;
        s_fh.color = r->st.color;
        s_fh.gsW = r->st.gsW;
        s_fh.gsH = r->st.gsH;
        s_fh.zScale = rd__target_z_scale(zid);
        s_fh.have = true;
    }
    if (!up || !src) {
        return g2;
    }
    const RhiBindGroup g = group(src->tex, src->aspect, s_fh.half);
    return g.id ? g : g2;
}

int rd__tr_fog_text(char *out, size_t cap)
{
    if (s_fh.passes == 0u && s_fh.turned == 0u) {
        return 0;
    }
    return snprintf(out, cap, "the fog's small passes %llu, fog draws turned %llu",
                    (unsigned long long)s_fh.passes, (unsigned long long)s_fh.turned);
}
