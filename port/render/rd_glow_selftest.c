/* rd_glow_selftest.c: the start-up self-test of the clean-up skipped in a
 * lamps picture (rd_glow_cleanup.h, RD_CHECK_GLOW_CLEANUP).
 *
 * It draws the glow's paste as the session draws it: the fixtures' DrawCB
 * (FIX 128, RGBAQ 128, CLAMP both: the form the lean entry takes), a source
 * of WORK3's shape (a quarter of the frame each way, scale 1) that is
 * (0, 0, 0, 0) but for a block of 4 x 4 random texels (alpha at most 200),
 * onto a destination of random RGB whose alpha is cleanUpFB's (0, and 192
 * over a lamp box away from the block) or the random alpha of lists 0-3.
 * The paste is its edge rects by fx_paste_ps (rd__paste_spec_key), or where
 * that module is not made (every backend but Vulkan: rd_paste_spec.c) by
 * fx_frame_ps, which draws the paste there (rd__paste_spec_general_key;
 * issue 233: on OpenGL the test asked for fx_paste_ps's pipeline, which
 * failed, and never ran), and its inside by each inside entry in force
 * (fx_paste_straight_ps, fx_paste_lean_ps), whole.  Two cases: the Pixel 4
 * XL's scale (3.75 x 3.214 over a GS frame of 204 x 112) and the same under
 * Full pixel's crop, 9 texels a side.
 *
 * The paste onto cleanUpFB's alpha and onto lists 0-3's (the clean-up not
 * drawn), each inside entry whole, every byte compared (the paste writes
 * the alpha everywhere).
 * ICO_RD_GLOW_CLEANUP_SKIP=sabotage leaves the paste out of the second arm
 * (the skip where the paste does not rewrite the alpha): the bytes differ.
 *
 * Nothing of its own is made but its textures; the pipelines are the start-up
 * set's (rd__paste_spec_keys and the entries'). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fx_box.h"      /* rd__fx_box_rest */
#include "rd_fx_straight.h" /* rd__fx_straight_inside, rd__fx_straight_view */
#include "rd_glow_cleanup.h"
#include "rd_glow_straight.h"
#include "rd_internal.h"
#include "rd_paste_spec.h"
#include "rd_post_lean.h"
#include "rd_replay.h"
#include "shader_consts.h"

typedef struct GtCase {
    const char *name;
    uint32_t gw, gh;
    float tx, ty;
    uint32_t crop;
} GtCase;

static const GtCase kCases[2] = {
    {"p4xl", 204, 112, 3.75f, 3.214f, 0},
    {"crop", 204, 112, 3.75f, 3.214f, 9},
};

/* the destination's alpha */
enum { DA_CLEAN, DA_LISTS };

typedef struct GtArm {
    uint8_t da;
    bool paste; /* false: nothing drawn (the clean-up's sabotage) */
    uint8_t *back;
    uint32_t pitch;
} GtArm;

typedef struct GtRun {
    const GtCase *c;
    int fs; /* the inside entry, -1 none (fx_paste_ps whole) */
    uint32_t w, h;
    RhiRect inside, lamp;
    const char *why;
} GtRun;

static uint8_t gtLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x6A09E667u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

static uint32_t pow2At(uint32_t v)
{
    uint32_t t = 1u;
    while (t < v && t < 4096u) {
        t <<= 1u;
    }
    return t;
}

/* rd_glow_straight.c glCb's paste, band 0 (the fixtures') */
static void pasteCb(IcoDrawCB *cb, const GtCase *c, uint32_t sw, uint32_t sh)
{
    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (c->gw >> 1)), oy = (int32_t)(2048u - (c->gh >> 1));
    cb->param[0] = (float)(16 * ox - 4);
    cb->param[1] = (float)(16 * oy - 4);
    cb->param[2] = (float)(16 * ox - 4 + 16 * (int32_t)c->gw);
    cb->param[3] = (float)(16 * oy - 4 + 16 * (int32_t)c->gh);
    cb->mode[0] = RD_FXF_TEXTURED | RD_FXF_OUT_PREMUL | RD_FXF_TCC | RD_FXF_LINEAR |
                  RD_FXF_CLAMP_S | RD_FXF_CLAMP_T;
    for (int k = 0; k < 4; k++) {
        cb->col[k] = 128u;
    }
    cb->blend[0] = RD_GLS_PASTE_REG;
    cb->blend[1] = 128u;
    cb->blend[2] = 1u;
    cb->uvRect[0] = 8.0f;
    cb->uvRect[1] = 8.0f;
    cb->uvRect[2] = (float)(16 * (int32_t)sw - 8);
    cb->uvRect[3] = (float)(16 * (int32_t)sh - 8);
    cb->tex[0] = (float)pow2At(sw);
    cb->tex[1] = (float)pow2At(sh);
    cb->tex[2] = (float)sw;
    cb->tex[3] = (float)sh;
    cb->scale[0] = 1.0f;
    cb->scale[1] = 1.0f;
    rd__replay_blur_aux1(cb);
}

static RhiBinding texBinding(uint32_t slot, RhiTexture t)
{
    RhiBinding b;
    memset(&b, 0, sizeof(b));
    b.slot = slot;
    b.type = RHI_BIND_SAMPLED_TEXTURE;
    b.texture = t;
    b.aspect = RHI_ASPECT_COLOR;
    return b;
}

static void fillDst(uint8_t *m, uint32_t pitch, const GtRun *g, int da)
{
    for (uint32_t y = 0; y < g->h; y++) {
        for (uint32_t x = 0; x < g->w; x++) {
            uint8_t *p = m + (size_t)y * pitch + x * 4u;
            const uint32_t i = (y * g->w + x) * 4u;
            p[0] = gtLevel(i, 61u);
            p[1] = gtLevel(i + 1u, 61u);
            p[2] = gtLevel(i + 2u, 61u);
            const bool lamp =
                (int32_t)x >= g->lamp.x && (int32_t)x < g->lamp.x + (int32_t)g->lamp.w &&
                (int32_t)y >= g->lamp.y && (int32_t)y < g->lamp.y + (int32_t)g->lamp.h;
            p[3] = da == DA_LISTS ? gtLevel(i + 3u, 71u) : (lamp ? 192u : 0u);
        }
    }
}

/* the paste whole as this device draws it: fx_paste_ps where it is made
   (Vulkan), else fx_frame_ps's premultiplied add */
static RdPipeKeyInt pasteKey(void)
{
    return g_rd.fs[RD_FS_FX_PASTE].id ? rd__paste_spec_key() : rd__paste_spec_general_key();
}

/* the arms of one case and entry, each read back into arm->back */
static bool gtRun(GtRun *g, GtArm *arms, uint32_t nArms)
{
    const GtCase *c = g->c;
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t w = (uint32_t)((float)c->gw * c->tx + 0.5f) - 2u * c->crop;
    const uint32_t h = (uint32_t)((float)c->gh * c->ty + 0.5f);
    const uint32_t sw = c->gw / 4u, sh = c->gh / 4u;
    g->w = w;
    g->h = h;
    g->lamp = (RhiRect){(int32_t)(w * 3u / 4u), (int32_t)(h * 3u / 4u), 24u, 20u};
    RdTargetRec crop;
    memset(&crop, 0, sizeof(crop));
    crop.w = c->gw;
    crop.h = c->gh;
    crop.tw = w;
    crop.th = h;
    crop.sx = c->tx;
    crop.sy = c->ty;
    crop.ox = (float)c->crop;
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (w * 4u + a - 1u) / a * a, sPitch = (sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * h, sBytes = (uint64_t)sPitch * sh;
    RhiTexture src =
        rhi_create_texture(&(RhiTextureDesc){sw, sh, 1, fmt, usage, "rd glow selftest source", 0});
    RhiTexture dst =
        rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt, usage, "rd glow selftest", 0});
    RhiBuffer up = rhi_create_buffer(&(RhiBufferDesc){2u * dBytes + sBytes, RHI_BUF_COPY_SRC,
                                                      RHI_MEM_UPLOAD, "rd glow selftest"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(w * 4u + 1024u) * h + 4096u;
    const RdPipeKeyInt kBase = pasteKey();
    RdPipeKeyInt kIn = kBase;
    kIn.fs = (uint8_t)(g->fs >= 0 ? g->fs : kBase.fs);
    const RhiPipeline pBase = rd__get_pipeline(&kBase);
    const RhiPipeline pIn = g->fs >= 0 ? rd__get_pipeline(&kIn) : pBase;
    for (uint32_t i = 0; i < nArms; i++) {
        arms[i].back = malloc(backSize);
        if (!arms[i].back) {
            g->why = "no memory for its readbacks";
        }
    }
    if (g->why) {
        /* said */
    } else if (!src.id || !dst.id || !m) {
        g->why = "no memory for its textures";
    } else if (!pBase.id || !pIn.id) {
        g->why = "its pipelines missing";
    } else {
        fillDst(m, dPitch, g, DA_CLEAN);
        fillDst(m + dBytes, dPitch, g, DA_LISTS);
        uint8_t *s = m + 2u * dBytes;
        memset(s, 0, sBytes);
        for (uint32_t y = 4u; y < 8u && y < sh; y++) {
            for (uint32_t x = 8u; x < 12u && x < sw; x++) {
                uint8_t *p = s + (size_t)y * sPitch + x * 4u;
                const uint32_t i = (y * sw + x) * 4u;
                p[0] = (uint8_t)(1u + gtLevel(i, 81u) % 255u);
                p[1] = gtLevel(i + 1u, 81u);
                p[2] = gtLevel(i + 2u, 81u);
                p[3] = (uint8_t)(gtLevel(i + 3u, 81u) % 201u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
    }
    RhiState ss = RHI_STATE_UNDEFINED, ds = RHI_STATE_UNDEFINED;
    const int32_t ox = (int32_t)(2048u - (c->gw >> 1)), oy = (int32_t)(2048u - (c->gh >> 1));
    const RhiRect all = {0, 0, w, h};
    for (uint32_t arm = 0; !g->why && arm < nArms; arm++) {
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            g->why = "no command list";
            break;
        }
        rd__upload_textures(cl);
        if (arm == 0u) {
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, 2u * dBytes, sPitch, src, 0,
                                           (RhiRect){0, 0, sw, sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
        }
        const RdUniform frame =
            c->crop
                ? rd__replay_frame_of_target(&crop, (float)ox, (float)oy, 1.0f / 16777216.0f, true)
                : rd__frame_group_ex(c->gw, c->gh, (float)ox, (float)oy, 1.0f / 16777216.0f, 1.0f,
                                     c->tx, c->ty);
        RdFxsView view;
        memset(&view, 0, sizeof(view));
        IcoDrawCB cb;
        pasteCb(&cb, c, sw, sh);
        RhiRect in = {0, 0, 0, 0};
        if (!rd__fx_straight_view(frame, &view)) {
            g->why = "its frame constants not seen made";
        } else if (!rd__fx_straight_inside(RD_FXS_AURA, &cb, &view, w, h, &in) || !in.w || !in.h) {
            g->why = "no inside";
        }
        g->inside = in;
        const RhiViewport vp = c->crop ? rd__replay_exact_viewport(w, h)
                                       : (RhiViewport){0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
        RhiBinding bd[3];
        bd[0] = texBinding(1, src);
        memset(&bd[1], 0, sizeof(bd[1]));
        bd[1].slot = 1;
        bd[1].type = RHI_BIND_SAMPLER;
        bd[1].sampler =
            rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
        bd[2] = texBinding(2, g_rd.dummy);
        const RhiBindGroup bg = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
        if (!g->why && (!bg.id || !frame.group.id)) {
            g->why = "no bind group";
        }
        const uint64_t from = arms[arm].da == DA_CLEAN ? 0u : dBytes;
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_DST);
        rhi_cmd_copy_buffer_to_texture(cl, up, from, dPitch, dst, 0, all);
        rd__transition(cl, dst, &ds, RHI_STATE_RENDER_TARGET);
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = dst;
        p.color[0].load = RHI_LOAD_LOAD;
        p.color[0].store = RHI_STORE_STORE;
        p.colorCount = 1;
        p.width = w;
        p.height = h;
        rhi_cmd_begin_render_pass(cl, &p);
        rhi_cmd_set_viewport(cl, &vp);
        if (!g->why && arms[arm].paste) {
            const RdUniform du = rd__draw_group(&cb);
            RhiRect rest[4];
            const uint32_t nRest = rd__fx_box_rest(all, in, rest);
            rd__set_pipeline(cl, pBase, &kBase);
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, du);
            rhi_cmd_set_bind_group(cl, 2, bg);
            for (uint32_t k = 0; k < nRest; k++) {
                if (rest[k].w && rest[k].h) {
                    rhi_cmd_set_scissor(cl, &rest[k]);
                    rhi_cmd_draw(cl, 3, 0, 1);
                }
            }
            rd__set_pipeline(cl, pIn, &kIn);
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, du);
            rhi_cmd_set_bind_group(cl, 2, bg);
            rhi_cmd_set_scissor(cl, &in);
            rhi_cmd_draw(cl, 3, 0, 1);
        }
        rhi_cmd_end_render_pass(cl);
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_SRC);
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_wait_idle();
        if (!g->why && (!rhi_readback_texture(dst, RHI_ASPECT_COLOR, arms[arm].back, backSize,
                                              &arms[arm].pitch) ||
                        arms[arm].pitch < w * 4u || (size_t)arms[arm].pitch * h > backSize)) {
            g->why = "its readback failed";
        }
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    rhi_wait_idle();
    if (src.id) {
        rhi_destroy_texture(src);
    }
    if (dst.id) {
        rhi_destroy_texture(dst);
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    return g->why == NULL;
}

static void freeArms(GtArm *arms, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        free(arms[i].back);
        arms[i].back = NULL;
    }
}

static const uint8_t *px(const GtArm *a, uint32_t x, uint32_t y)
{
    return a->back + (size_t)y * a->pitch + x * 4u;
}

/* the inside entries in force: their fs, at most two */
static uint32_t entries(int fs[2])
{
    uint32_t n = 0;
    const int gls = rd__glow_straight_fs(RD_GLS_PASTE);
    if (rd__glow_straight_on(RD_GLS_PASTE) && g_rd.fs[gls].id) {
        fs[n++] = gls;
    }
    if (rd__post_lean_on(RD_PL_PASTE) && g_rd.fs[RD_FS_PL_PASTE].id) {
        fs[n++] = RD_FS_PL_PASTE;
    }
    return n;
}

static const char *fsName(int fs)
{
    return fs == RD_FS_PL_PASTE         ? "fx_paste_lean_ps"
           : fs >= 0                    ? "fx_paste_straight_ps"
           : g_rd.fs[RD_FS_FX_PASTE].id ? "fx_paste_ps"
                                        : "fx_frame_ps";
}

/* ------------------------------------------------------------ the clean-up's */

bool rd__glow_cleanup_selftest(void)
{
    rd__glow_cleanup_set_test(0, NULL);
    if (!g_rd.inited || !g_rd.hasDevice || !rd__glow_cleanup_asked()) {
        return true;
    }
    char words[384];
    int fs[3];
    uint32_t nFs = entries(fs);
    if (nFs == 0) {
        fs[nFs++] = -1; /* the paste whole by fx_paste_ps, or fx_frame_ps (pasteKey) */
    }
    const bool sab = rd__glow_cleanup_env(NULL) == 2;
    uint64_t texels = 0;
    const char *why = NULL;
    char bad[200] = "";
    for (uint32_t ci = 0; ci < 2u && !why && !bad[0]; ci++) {
        for (uint32_t ei = 0; ei < nFs && !why && !bad[0]; ei++) {
            GtRun g = {&kCases[ci], fs[ei], 0, 0, {0, 0, 0, 0}, {0, 0, 0, 0}, NULL};
            GtArm arms[2] = {{DA_CLEAN, true, NULL, 0}, {DA_LISTS, !sab, NULL, 0}};
            if (!gtRun(&g, arms, 2u)) {
                why = g.why;
                freeArms(arms, 2);
                break;
            }
            for (uint32_t y = 0; y < g.h && !bad[0]; y++) {
                for (uint32_t x = 0; x < g.w; x++) {
                    const uint8_t *r = px(&arms[0], x, y), *o = px(&arms[1], x, y);
                    if (memcmp(r, o, 4) != 0) {
                        snprintf(bad, sizeof(bad),
                                 "pixel %u %u of case %s by %s whole: %02X%02X%02X%02X for "
                                 "%02X%02X%02X%02X",
                                 x, y, g.c->name, fsName(g.fs), o[0], o[1], o[2], o[3], r[0], r[1],
                                 r[2], r[3]);
                        break;
                    }
                }
            }
            texels += (uint64_t)g.w * g.h;
            freeArms(arms, 2);
        }
    }
    bool pass = false;
    if (why) {
        snprintf(words, sizeof(words), "not run: %s", why);
    } else if (bad[0]) {
        snprintf(words, sizeof(words),
                 "failed: the paste over lists 0-3's alpha differs from the paste over the "
                 "clean-up's at %s%s",
                 bad, sab ? ", ICO_RD_GLOW_CLEANUP_SKIP=sabotage" : "");
    } else {
        pass = true;
        snprintf(words, sizeof(words),
                 "passed: SCENE's RGB the same bytes over %llu texels with and without the "
                 "clean-up's alpha, the alpha the same wherever the paste writes it, %u entries, "
                 "whole",
                 (unsigned long long)texels, nFs);
    }
    rd__glow_cleanup_set_test(pass ? 1 : 2, words);
    if (pass) {
        rd__log("glow clean-up skip: on (self-test %s)", words);
    } else {
        rd__log("glow clean-up skip: off for the run (self-test %s): the clean-up drawn", words);
    }
    return pass;
}
