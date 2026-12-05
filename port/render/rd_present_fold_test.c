/* rd_present_fold_test.c: the present fold's self-test (rd_present_fold.h).
 *
 * Run once, before a replay records anything (rd__present_fold_due), with
 * the parameters the plan asked with: the device's real DISPLAY and SCENE
 * sizes, the real offset, the reduction's real vertices (the textured
 * sprite's pair and each strip's, after the snap) and the strips' real U.
 * A synthetic SCENE (random texels, its outer columns too) is presented
 * both ways into a target of the output's format with the present's
 * transform (rd__present_fold_test_blit: its box, crop, border mask,
 * mirror, quarter turns and tone):
 *   way A  the reduction as the replay draws it (the textured sprite, then
 *          the strips; its pipeline from the screen planner, the
 *          straight-line entry where the replay takes it; the replay's own
 *          exact viewport, FrameCB and vertex expansion, rd_replay_fold.inc)
 *          into a DISPLAY-sized RGBA8, then the present's box blit of it;
 *   way B  the present's pass through blit_fold_ps reading SCENE (or
 *          blit_fold_float_ps where rd_fold_float.c takes it).
 * Three runs, a tint not 0x80 on every channel in each, the second with two
 * fades fold steps, the third with the second step on the letterbox bars
 * alone (the bars' rows inside SCENE).  Every byte is compared; the first differing pixel is
 * the refusal's text, and in the first run which step of way A moved it
 * (ftWhere: way A's DISPLAY read back against g of SCENE on the CPU).  The
 * present reads one texel a pixel nearest (rd_present.c rd__present_record),
 * so way A's box blit cannot take a neighbour's weight.  The reduction's
 * textured sprite reads nearest too wherever the plan's map holds
 * (rd_present_scene.h rd__reduce_one_texel, asked by the replay's sampler
 * and by way A alike; the strips stay LINEAR): linear at SCENE's centres
 * leaves the weight's rounding to the device (subTexelPrecisionBits), and
 * the Adreno 640 refused again with the box blit nearest: "the reduction's
 * c7 db 37 4a, the fold's c8 dc 36 49; the reduction moved it: DISPLAY
 * (30, 0) 99 af a6 0e, g of SCENE (31, 0) b0 94 e7 0f = 9a af a6 0e" (one
 * level on one channel, before the box blit).  The pass line says which
 * sampler way A's sprite took.
 *
 * Why nearest: the Pixel 4 XL (Adreno 640, DISPLAY and SCENE 3042x1440, a
 * quarter turn, no strips) refused with the box blit linear: "run 0 (the
 * tint alone): the first differing pixel (181, 0) of 1440x3040: the
 * reduction's c7 db 37 4a, the fold's c8 dc 36 49".  The fold's bytes are g
 * of this test's SCENE texel (2, 1258), e5 ba 4c 4d, under kTint 70 98 5c
 * 7a: (229 x 112) >> 7 = 200, (186 x 152) >> 7 = 220, (76 x 92) >> 7 = 54,
 * (77 x 122) >> 7 = 73.  Way A's are a weight of 1/256 on the row above,
 * 4a 1c e5 d3: 229 - 155/256 = 228.39, 186 - 158/256 = 185.38,
 * 76 + 153/256 = 76.60, 77 + 134/256 = 77.52, rounded 228 185 77 78, and g
 * of that 199 219 55 74 (2/256 after the modulate gives the same bytes:
 * the one pixel does not say which of way A's two linear reads it was).
 * The weight starts at that row: one from pixel 0 would have moved row
 * 1438 (pixel 1), and on rows 1439 to 1259 neither form fits.  The modulate is the same integer statement
 * both ways (gs_tfx_modulate4, gs_tfx_mod; no reduced precision in either
 * SPIR-V) and k / 255 survives the 8-bit write and the next read exactly.
 * Sabotage (ICO_RD_PRESENT_FOLD=sabotage): way B's left strip U (without
 * strips, its offset) one SCENE texel further, which the test must refuse. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_present_fold.h"
#include "rd_present_scene.h" /* rd__reduce_one_texel */
#include "rd_sprite_straight.h"
#include "shader_consts.h"

#define FT_RUNS 3u

static uint8_t ftLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x3C6EF372u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

/* the reduction's textured sprite's state (planPair's form) */
static int ftPasses(RdDrawPass out[4])
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.texEnabled = 1;
    s.ds.texFn = RD_TEXFN_MODULATE;
    s.ds.tcc = RD_TCC_RGBA;
    s.ds.magFilter = RD_FILTER_LINEAR;
    s.ds.minFilter = RD_FILTER_LINEAR;
    s.ds.abe = 0;
    s.ds.colclamp = 1;
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    RdDrawPass pl[2];
    const int n = rd__plan_screen_draw(&s, RD_PRIM_SPRITES, RD_SPACE_FULLFRAME, RHI_FMT_RGBA8_UNORM,
                                       RHI_FMT_UNKNOWN, pl);
    if (n <= 0) {
        return 0;
    }
    if (!g_rd.noDual) {
        memcpy(out, pl, (size_t)n * sizeof(pl[0]));
        return n;
    }
    return rd__expand_no_dual(pl, n, out);
}

static const uint8_t kTint[4] = {0x70, 0x98, 0x5C, 0x7A};

/* the run's g words: the tint, two steps on the second run (the fixed
 * rounding, no bars), on the third the same with the second step on the
 * letterbox bars alone (rows below SCENE's fifth and from its four fifths:
 * ftBars) */
static void ftG(IcoDrawCB *cb, uint32_t run)
{
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kTint[k];
    }
    if (run >= 1u) {
        cb->mode[0] |= (uint32_t)ICO_DF_FOLD;
        cb->aux0[0] = 0x3CC83Cu | (0x50u << 24);
        cb->aux0[1] = 0x8C1EDCu | (0x33u << 24);
        cb->aux1[0] = 2u | 8u | (run == 2u ? 1u << 5 : 0u);
        cb->aux1[1] = 0x90A0B0C0u;
    }
}

/* the run's bars' SCENE rows (sprite_fold's g_aux1.z, the fold's g_mode.z):
 * none but on the third run */
static uint32_t ftBars(const RdFoldTestIn *in, uint32_t run)
{
    return run == 2u ? (in->sceneH / 5u) | ((in->sceneH * 4u / 5u) << 16) : 0xFFFFu << 16;
}

typedef struct FtScratch {
    RhiTexture scene, disp, out[2];
    RhiState sceneSt, dispSt, outSt[2];
    RhiBuffer up, vb;
    uint8_t *back[2], *dback; /* dback: way A's DISPLAY, read for the refusal's text */
    uint32_t pitch[2], dpitch;
    size_t backSize, dsize;
    bool dread;   /* dback holds this run's DISPLAY */
    bool nearest; /* way A's textured sprite read by nearest (ftReduce) */
} FtScratch;

static void ftFree(FtScratch *s)
{
    rhi_wait_idle();
    RhiTexture *t[4] = {&s->scene, &s->disp, &s->out[0], &s->out[1]};
    for (int k = 0; k < 4; k++) {
        if (t[k]->id) {
            rhi_destroy_texture(*t[k]);
        }
    }
    if (s->up.id) {
        rhi_destroy_buffer(s->up);
    }
    if (s->vb.id) {
        rhi_destroy_buffer(s->vb);
    }
    free(s->back[0]);
    free(s->back[1]);
    free(s->dback);
}

static RhiCommandList ftList(void)
{
    RhiCommandList cl =
        rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
    if (cl.id) {
        rd__upload_textures(cl);
    }
    return cl;
}

/* fillDrawCB's words for the reduction's draw reading SCENE */
static void ftReduceCb(IcoDrawCB *cb, const RdDrawPass *dp, const RdFoldTestIn *in, uint32_t run)
{
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = dp->flags | (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA;
    cb->mode[1] = (uint32_t)ICO_TEXFMT_RGBA32 << 8;
    cb->mode[2] = dp->modeZ;
    cb->mode[3] = dp->aref;
    cb->blend[1] = dp->fix;
    cb->blend[2] = 1u;
    ftG(cb, run);
    cb->aux1[2] = ftBars(in, run);
    cb->tex[0] = (float)in->sceneGsW;
    cb->tex[1] = (float)in->sceneGsH;
    cb->tex[2] = 1.0f / (float)in->sceneGsW;
    cb->tex[3] = 1.0f / (float)in->sceneGsH;
    if (in->sceneOx > 0.0f) { /* Full pixel's crop (texCropOf) */
        cb->tex[2] = in->sceneSx / (float)in->sceneW;
        cb->scale[2] = in->sceneOx / (float)in->sceneW;
    }
}

/* way A's reduction into s->disp: the textured sprite, then the strips */
static const char *ftReduce(RhiCommandList cl, FtScratch *s, const RdFoldTestIn *in,
                            const RdDrawPass *dp, int np, uint32_t run)
{
    const RdTargetRec *dr = rd__target_rec(RD_TARGET_DISPLAY + 1);
    if (!dr || dr->tw != in->dispW || dr->th != in->dispH) {
        return "DISPLAY's size changed since the plan";
    }
    rd__transition(cl, s->disp, &s->dispSt, RHI_STATE_RENDER_TARGET);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = s->disp;
    p.color[0].load = RHI_LOAD_CLEAR; /* the black sprite's (every texel drawn again) */
    p.color[0].store = RHI_STORE_STORE;
    p.colorCount = 1;
    p.width = in->dispW;
    p.height = in->dispH;
    rhi_cmd_begin_render_pass(cl, &p);
    rd__replay_fold_frame(cl, dr, (float)(2048u - (in->dispGsW >> 1)),
                          (float)(2048u - (in->dispGsH >> 1)));
    const RhiRect all = {0, 0, in->dispW, in->dispH};
    rhi_cmd_set_scissor(cl, &all);
    /* the textured sprite's sampler as the replay picks it (rd_replay.c
     * doBlurSpriteDraw: nearest where rd__reduce_one_texel holds and no
     * above-1x kernel is taken, which one texel a pixel never takes); the
     * strips LINEAR */
    const RdTargetRec *sr = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    s->nearest = sr && rd__reduce_nearest_on() && rd__a1x_gs_keep() &&
                 rd__reduce_one_texel(in->tex, in->dispGsW, in->dispGsH, dr, sr, NULL, NULL);
    const RdFilter tf = s->nearest ? RD_FILTER_NEAREST : RD_FILTER_LINEAR;
    const RhiBindGroup gs =
        rd__tex_group(s->scene, rd__sampler(tf, tf, RD_WRAP_CLAMP, RD_WRAP_CLAMP));
    const RhiBindGroup g = rd__tex_group(
        s->scene, rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP));
    const char *why = g.id && gs.id ? NULL : "no bind group";
    const uint32_t draws = in->strips ? 3u : 1u;
    for (int j = 0; !why && j < np; j++) {
        IcoDrawCB cb;
        ftReduceCb(&cb, &dp[j], in, run);
        RdPipeKeyInt k = dp[j].key;
        const int cs = rd__sstr_case(k.gs.nodual, &cb);
        if (cs >= 0 && rd__sstr_on(cs)) {
            k.fs = (uint8_t)rd__sstr_fs(cs); /* the straight-line entry the replay takes */
        }
        const RhiPipeline pp = rd__get_pipeline(&k);
        if (!pp.id) {
            why = "the reduction's pipeline missing";
            break;
        }
        rd__set_pipeline(cl, pp, &k);
        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
        for (uint32_t d = 0; d < draws; d++) {
            rhi_cmd_set_bind_group(cl, 2, d == 0u ? gs : g);
            rhi_cmd_set_vertex_buffer(cl, 0, s->vb, (uint64_t)(6u * d * sizeof(IcoSpriteVertex)));
            rhi_cmd_draw(cl, 6, 0, 1);
        }
    }
    rhi_cmd_end_render_pass(cl);
    rd__transition(cl, s->disp, &s->dispSt, RHI_STATE_SHADER_READ);
    return why;
}

static bool ftRead(FtScratch *s, int k, uint32_t w, uint32_t h)
{
    return rhi_readback_texture(s->out[k], RHI_ASPECT_COLOR, s->back[k], s->backSize,
                                &s->pitch[k]) &&
           s->pitch[k] >= w * 4u && (size_t)s->pitch[k] * h <= s->backSize;
}

/* the scratch made, SCENE's random texels and the reduction's real vertices
 * (the synthetic tint) written; NULL or why not */
static const char *ftMake(FtScratch *s, const RdFoldTestIn *in, RhiFormat fmt, uint32_t w,
                          uint32_t h, uint32_t sPitch)
{
    const uint32_t rt = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC;
    s->scene = rhi_create_texture(&(RhiTextureDesc){in->sceneW, in->sceneH, 1, RHI_FMT_RGBA8_UNORM,
                                                    RHI_TEX_SAMPLED | RHI_TEX_COPY_DST,
                                                    "rd present fold test SCENE", 0});
    s->disp = rhi_create_texture(&(RhiTextureDesc){in->dispW, in->dispH, 1, RHI_FMT_RGBA8_UNORM, rt,
                                                   "rd present fold test DISPLAY", 0});
    s->backSize = (size_t)(w * 4u + 1024u) * h + 4096u;
    for (int k = 0; k < 2; k++) {
        s->out[k] =
            rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt, rt, "rd present fold test out", 0});
        s->back[k] = (uint8_t *)malloc(s->backSize);
    }
    s->dsize = (size_t)(in->dispW * 4u + 1024u) * in->dispH + 4096u;
    s->dback = (uint8_t *)malloc(s->dsize);
    s->up = rhi_create_buffer(&(RhiBufferDesc){(uint64_t)sPitch * in->sceneH, RHI_BUF_COPY_SRC,
                                               RHI_MEM_UPLOAD, "rd present fold test upload"});
    s->vb = rhi_create_buffer(&(RhiBufferDesc){18u * sizeof(IcoSpriteVertex), RHI_BUF_VERTEX,
                                               RHI_MEM_UPLOAD, "rd present fold test corners"});
    if (!s->scene.id || !s->disp.id || !s->out[0].id || !s->out[1].id || !s->up.id || !s->vb.id ||
        !s->back[0] || !s->back[1] || !s->dback) {
        return "no memory for its textures";
    }
    uint8_t *m = (uint8_t *)rhi_map_buffer(s->up);
    IcoSpriteVertex *vm = (IcoSpriteVertex *)rhi_map_buffer(s->vb);
    const char *why = m && vm ? NULL : "its buffers not mapped";
    for (uint32_t y = 0; !why && y < in->sceneH; y++) {
        for (uint32_t x = 0; x < in->sceneW * 4u; x++) {
            m[(size_t)y * sPitch + x] = ftLevel(y * in->sceneW * 4u + x, 29u);
        }
    }
    const RdScreenVtx *pairs[3] = {in->tex, in->strip[0], in->strip[1]};
    for (int d = 0; !why && d < 3; d++) {
        RdScreenVtx v[2];
        memcpy(v, pairs[d], sizeof(v));
        memcpy(v[0].rgba, kTint, 4);
        memcpy(v[1].rgba, kTint, 4);
        if (rd__replay_fold_sprite(v, in->dispSx, in->dispSy, vm + 6 * d) != 6u) {
            why = "a sprite not six vertices";
        }
    }
    if (m) {
        rhi_unmap_buffer(s->up);
    }
    if (vm) {
        rhi_unmap_buffer(s->vb);
    }
    return why;
}

/* one way of one run into s->out[way], read back */
static const char *ftWay(FtScratch *s, const RdFoldTestIn *in, const RdDrawPass *dp, int np,
                         uint32_t run, int way, bool sabotage, uint32_t sPitch, uint32_t w,
                         uint32_t h)
{
    RhiCommandList cl = ftList();
    if (!cl.id) {
        return "no command list";
    }
    const char *why = NULL;
    if (run == 0u && way == 0) {
        rd__transition(cl, s->scene, &s->sceneSt, RHI_STATE_COPY_DST);
        rhi_cmd_copy_buffer_to_texture(cl, s->up, 0, sPitch, s->scene, 0,
                                       (RhiRect){0, 0, in->sceneW, in->sceneH});
        rd__transition(cl, s->scene, &s->sceneSt, RHI_STATE_SHADER_READ);
    }
    rd__transition(cl, s->out[way], &s->outSt[way], RHI_STATE_RENDER_TARGET);
    if (way == 0) {
        why = ftReduce(cl, s, in, dp, np, run);
        if (!why &&
            !rd__present_fold_test_blit(cl, s->disp, in->dispW, in->dispH, s->out[0], NULL)) {
            why = "no present box";
        }
        rd__transition(cl, s->disp, &s->dispSt, RHI_STATE_COPY_SRC);
    } else {
        IcoDrawCB f;
        memset(&f, 0, sizeof(f));
        f.mode[0] = (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA;
        ftG(&f, run);
        f.mode[2] = ftBars(in, run); /* the bars (blit_straight.hlsl g_mode.z) */
        f.scale[0] = (float)in->dx;
        f.scale[1] = (float)in->dy;
        RdFoldStrips st = in->st;
        if (sabotage && in->strips) {
            st.u[0] += 1.0f / (float)in->sceneW; /* one SCENE texel */
        } else if (sabotage) {
            f.scale[0] += 1.0f; /* no strips: the offset one SCENE texel off */
        }
        rd__present_fold_cb(&f, &st);
        if (!rd__present_fold_test_blit(cl, s->scene, in->dispW, in->dispH, s->out[1], &f)) {
            why = "no present box";
        }
    }
    rd__transition(cl, s->out[way], &s->outSt[way], RHI_STATE_COPY_SRC);
    rhi_end_commands(cl);
    rhi_submit(cl);
    rhi_wait_idle();
    if (!why && !ftRead(s, way, w, h)) {
        why = "its readback failed";
    }
    if (!why && way == 0 && run == 0u) {
        s->dread =
            rhi_readback_texture(s->disp, RHI_ASPECT_COLOR, s->dback, s->dsize, &s->dpitch) &&
            s->dpitch >= in->dispW * 4u && (size_t)s->dpitch * in->dispH <= s->dsize;
    }
    return why;
}

/* SCENE's synthetic texel (x, y) clamped to SCENE, as uploaded */
static void ftScene(const RdFoldTestIn *in, int32_t x, int32_t y, uint8_t t[4])
{
    const int32_t cx = x < 0 ? 0 : x >= (int32_t)in->sceneW ? (int32_t)in->sceneW - 1 : x;
    const int32_t cy = y < 0 ? 0 : y >= (int32_t)in->sceneH ? (int32_t)in->sceneH - 1 : y;
    for (uint32_t c = 0; c < 4u; c++) {
        t[c] = ftLevel(((uint32_t)cy * in->sceneW + (uint32_t)cx) * 4u + c, 29u);
    }
}

/* run 0's g of a SCENE texel on the CPU: MODULATE with TCC by the tint,
 * min((t c) >> 7, 255) a channel (gs_math.hlsli gs_tfx_mod) */
static void ftTint(const uint8_t t[4], uint8_t o[4])
{
    for (int c = 0; c < 4; c++) {
        const uint32_t m = ((uint32_t)t[c] * kTint[c]) >> 7;
        o[c] = (uint8_t)(m > 255u ? 255u : m);
    }
}

/* the refusal's second half (run 0, the tint alone): which of way A's two
 * steps moved the bytes.  Way A's DISPLAY against g of SCENE's texel at the
 * offset, every middle column (the strips' columns sampled at their U, left
 * out): the first DISPLAY texel that is not g of its SCENE texel, with that
 * texel and its four neighbours (the reduction's sample took a neighbour's
 * weight), or every one equal (the reduction exact: the box blit or the
 * fold moved them) */
static void ftWhere(const FtScratch *s, const RdFoldTestIn *in, char *out, size_t size)
{
    if (!s->dread) {
        snprintf(out, size, "; DISPLAY not read back");
        return;
    }
    const uint32_t lo = in->strips ? in->st.lcols : 0u;
    const uint32_t hi = in->strips && in->st.rfirst < in->dispW ? in->st.rfirst : in->dispW;
    for (uint32_t y = 0; y < in->dispH; y++) {
        for (uint32_t x = lo; x < hi; x++) {
            const int32_t qx = (int32_t)x + in->dx, qy = (int32_t)y + in->dy;
            uint8_t t[4], g[4], n[4][4];
            ftScene(in, qx, qy, t);
            ftTint(t, g);
            const uint8_t *d = s->dback + (size_t)y * s->dpitch + x * 4u;
            if (memcmp(d, g, 4) == 0) {
                continue;
            }
            ftScene(in, qx, qy - 1, n[0]);
            ftScene(in, qx, qy + 1, n[1]);
            ftScene(in, qx - 1, qy, n[2]);
            ftScene(in, qx + 1, qy, n[3]);
            snprintf(out, size,
                     "; the reduction moved it: DISPLAY (%u, %u) %02x %02x %02x %02x, g of SCENE "
                     "(%d, %d) %02x %02x %02x %02x = %02x %02x %02x %02x; SCENE above %02x %02x "
                     "%02x %02x, below %02x %02x %02x %02x, left %02x %02x %02x %02x, right %02x "
                     "%02x %02x %02x",
                     x, y, d[0], d[1], d[2], d[3], qx, qy, t[0], t[1], t[2], t[3], g[0], g[1], g[2],
                     g[3], n[0][0], n[0][1], n[0][2], n[0][3], n[1][0], n[1][1], n[1][2], n[1][3],
                     n[2][0], n[2][1], n[2][2], n[2][3], n[3][0], n[3][1], n[3][2], n[3][3]);
            return;
        }
    }
    snprintf(out, size,
             "; DISPLAY is g of SCENE at every middle texel (columns %u to %u): the reduction "
             "exact, the difference after it (the box blit or the fold)",
             lo, hi - 1u);
}

bool rd__present_fold_selftest(const RdFoldTestIn *in, bool sabotage, char *out, size_t size)
{
    RhiFormat fmt;
    uint32_t w, h;
    if (!g_rd.hasDevice || !g_rd.fs[RD_FS_BLIT_FOLD].id) {
        snprintf(out, size, "no blit_fold_ps in the shader table");
        return false;
    }
    if (!rd__present_fold_test_out(&fmt, &w, &h)) {
        snprintf(out, size, "no output known yet");
        return false;
    }
    RdDrawPass dp[4];
    const int np = ftPasses(dp);
    if (np <= 0) {
        snprintf(out, size, "the screen planner gave no pass");
        return false;
    }
    FtScratch s;
    memset(&s, 0, sizeof(s));
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t sPitch = (in->sceneW * 4u + a - 1u) / a * a;
    const char *why = ftMake(&s, in, fmt, w, h, sPitch);
    uint64_t pixels = 0;
    for (uint32_t run = 0; !why && run < FT_RUNS; run++) {
        for (int way = 0; way < 2 && !why; way++) {
            why = ftWay(&s, in, dp, np, run, way, sabotage, sPitch, w, h);
        }
        for (uint32_t i = 0; !why && i < w * h; i++) {
            const uint32_t x = i % w, y = i / w;
            const uint8_t *pa = s.back[0] + (size_t)y * s.pitch[0] + x * 4u;
            const uint8_t *pb = s.back[1] + (size_t)y * s.pitch[1] + x * 4u;
            if (memcmp(pa, pb, 4) != 0) {
                char where[288] = "";
                if (run == 0u) {
                    ftWhere(&s, in, where, sizeof(where));
                }
                snprintf(out, size,
                         "run %u (%s): the first differing pixel (%u, %u) of %ux%u: the "
                         "reduction's %02x %02x %02x %02x, the fold's %02x %02x %02x %02x%s",
                         run,
                         run == 2u   ? "two fade steps, the second on the bars"
                         : run == 1u ? "two fade steps"
                                     : "the tint alone",
                         x, y, w, h, pa[0], pa[1], pa[2], pa[3], pb[0], pb[1], pb[2], pb[3], where);
                ftFree(&s);
                return false;
            }
        }
        pixels += (uint64_t)w * h;
    }
    ftFree(&s);
    if (why) {
        snprintf(out, size, "not run: %s", why);
        return false;
    }
    snprintf(out, size, "%llu pixels the same, the reduction's sprite read by %s",
             (unsigned long long)pixels, s.nearest ? "nearest (one texel a pixel)" : "linear");
    return true;
}
