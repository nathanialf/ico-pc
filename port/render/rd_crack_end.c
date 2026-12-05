/* rd_crack_end.c: the crack fill at the end (rd_crack_end.h; docs/port/RENDER_PERF_2.md
 * "The crack fill at the end").  The fill's own side is rd_crack_fill.c (the words,
 * the owed fill drawn after all), the debt's rd_present_scene.c, the shader
 * blit_straight.hlsl blit_fold_ps.
 *
 * The self-test (once, before a replay): a synthetic SCENE of LT_W x LT_H
 * texels (a random colour; a depth of three kinds of texel, a near surface in
 * blocks, a farther one behind it with its own small slope, texels no draw
 * covered: runs of every length up to the reach and past it, as CRACKTAP's
 * test makes them) filled at the reaches 1x1, 2x2, 3x2 and 3x3 by today's
 * fill (crack_fill_ps with COPY, the full path: every texel the crack's end
 * or its own) and by blit_fold_ps with the end fill and the identity g (the
 * tint 0x80, MODULATE with TCC: (t 128) >> 7 = t) twice, the full path and
 * EARLY.  Every byte of both end arms must equal today's fill, and today's
 * fill must have changed some texel (the input has cracks); a difference
 * keeps the end fill off for the session, the first differing texel in the
 * log.  The sabotage gives the end arms a reach of 0 (no crack found). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_crack_end.h"
#include "rd_present_fold.h"
#include "rd_replay.h"
#include "shader_consts.h"

/* the build's default: off (the Adreno 640 priced it at nothing in play and
 * about 1 ms worse paused while its read of SCENE carries the reduction's
 * integer arithmetic; the bench rows and the tests-only switch turn it on) */
#define RD_CRACK_END_DEFAULT 0

/* crack_fill_ps's mode bits (rd_crack_fill.c CRACK_MODE_*) */
#define LT_MODE_COPY 1u
#define LT_MODE_EARLY 4u

static const char *const kWhy[RD_CE_WHY_COUNT] = {
    [RD_CE_WHY_NONE] = "none",
    [RD_CE_WHY_OFF] = "the switch off",
    [RD_CE_WHY_TEST] = "its self-test not passed",
    [RD_CE_WHY_FOLD] = "the present fold not wanted (off, or its self-test refused)",
    [RD_CE_WHY_PREV] = "the replay before did not fold its reduction without strips",
    [RD_CE_WHY_STRIPS] = "the open border's strips",
    [RD_CE_WHY_KEPT] = "the reduction drawn (the owed fill drawn before it)",
    [RD_CE_WHY_NOFOLD] = ("the reduction read through the present from SCENE without the fold "
                          "(the owed fill drawn before it)"),
    [RD_CE_WHY_END] = "no reduction before the walk's end (the owed fill drawn there)",
};

const char *rd__crack_end_why_text(int why)
{
    return why >= 0 && why < RD_CE_WHY_COUNT ? kWhy[why] : "?";
}

static int s_force = -1;

/* the replay owing the fill (0: none), the MSAA epoch closed before its fog;
 * the last replay whose reduction folded without strips (0: none) */
static struct {
    uint32_t replay;
    bool resolved;
    uint32_t clean;
} s_owe;

static struct {
    int state; /* 0 not run, 1 passed, 2 refused */
    char text[256];
} s_test;

/* since start, and the window's (the 10 s line) */
static uint64_t s_fills, s_late;

static struct {
    uint32_t fills, late;
    int first;
} s_win;

int rd__crack_end_mode(void)
{
    static int mode = -1;
    if (mode < 0) {
        const char *e = getenv("ICO_RD_CRACK_END");
        const bool set = e && ((e[0] == '0' || e[0] == '1') && e[1] == '\0');
        const bool sab = e && strcmp(e, "sabotage") == 0;
        mode = sab ? 2 : set ? e[0] - '0' : RD_CRACK_END_DEFAULT;
        rd__log(
            "crack fill at the end: %s%s: where the present fold takes the reduction, the crack "
            "fill's test is made in the fold's read of SCENE and the fill's own pass is not "
            "drawn (a crack takes its neighbour as the frame ends), behind its self-test "
            "(docs/port/RENDER_PERF_2.md)",
            mode == 2   ? "sabotage"
            : mode == 1 ? "on"
                        : "off",
            sab || set             ? " (ICO_RD_CRACK_END)"
            : RD_CRACK_END_DEFAULT ? " (the release candidate's default)"
                                   : " (the release's default)");
    }
    if (s_force >= 0) {
        return s_force == 0 ? 0 : mode == 2 ? 2 : 1;
    }
    return mode;
}

void rd__crack_end_force(int mode)
{
    s_force = mode < 0 ? -1 : (mode != 0);
}

/* why this replay would not owe the fill at the end (RD_CE_WHY_NONE: it would) */
static int expectWhy(void)
{
    if (rd__crack_end_mode() == 0) {
        return RD_CE_WHY_OFF;
    }
    if (s_test.state != 1) {
        return RD_CE_WHY_TEST;
    }
    if (!rd__present_fold_wanted() || rd__present_fold_test_state() != 1) {
        return RD_CE_WHY_FOLD;
    }
    if (!s_owe.clean || s_owe.clean + 1u != g_rd.replayCounter) {
        return RD_CE_WHY_PREV;
    }
    return RD_CE_WHY_NONE;
}

bool rd__crack_end_expected(void)
{
    return expectWhy() == RD_CE_WHY_NONE;
}

static void refused(int why)
{
    if (!s_win.first && why != RD_CE_WHY_NONE) {
        s_win.first = why;
    }
}

bool rd__crack_end_owe(bool resolved)
{
    s_fills++;
    s_win.fills++;
    const int why = expectWhy();
    if (why != RD_CE_WHY_NONE) {
        if (why != RD_CE_WHY_OFF) {
            refused(why);
        }
        return false;
    }
    s_owe.replay = g_rd.replayCounter;
    s_owe.resolved = resolved;
    return true;
}

bool rd__crack_end_owed(bool *resolved)
{
    if (s_owe.replay == 0 || s_owe.replay != g_rd.replayCounter) {
        return false;
    }
    if (resolved) {
        *resolved = s_owe.resolved;
    }
    return true;
}

void rd__crack_end_fold_seen(bool clean)
{
    if (clean) {
        s_owe.clean = g_rd.replayCounter;
    } else if (s_owe.clean == g_rd.replayCounter) {
        s_owe.clean = 0;
    }
}

bool rd__crack_end_take(struct Replay *r, const RdTargetRec *sc, const RdFoldStrips *st,
                        uint32_t words[4])
{
    memset(words, 0, 4u * sizeof(words[0]));
    const bool strips = st->lcols != 0u || st->rfirst != 0xFFFFu;
    rd__crack_end_fold_seen(!strips);
    if (!rd__crack_end_owed(NULL)) {
        return false;
    }
    if (strips || !sc || !sc->depth.id || !sc->depthSampled) {
        rd__crack_end_settle(r, RD_CE_WHY_STRIPS);
        return false;
    }
    rd__crack_fill_end_words(sc, words);
    s_owe.replay = 0;
    s_late++;
    s_win.late++;
    g_rdPerf.crackEnd = 1;
    return true;
}

void rd__crack_end_settle(struct Replay *r, int why)
{
    if (why != RD_CE_WHY_END) {
        rd__crack_end_fold_seen(false);
    }
    bool resolved = false;
    if (!rd__crack_end_owed(&resolved)) {
        return;
    }
    s_owe.replay = 0;
    refused(why);
    static uint32_t seen;
    seen++;
    if (seen <= 8u || seen % 100u == 0u) {
        rd__log(
            "crack fill at the end: the owed fill drawn in its own pass after all: %s (the first "
            "8, then every 100th: %u so far)",
            kWhy[why], seen);
    }
    rd__crack_fill_mopup(r, resolved);
}

RhiBindGroup rd__crack_end_group(RhiTexture color, RhiSampler s, RhiTexture depth)
{
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = color;
    b[0].aspect = RHI_ASPECT_COLOR;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = s;
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = depth;
    b[2].aspect = RHI_ASPECT_DEPTH;
    return rd__replay_bind_group(g_rd.layoutTex, b, 3);
}

void rd__crack_end_counts(uint64_t *fills, uint64_t *late)
{
    *fills = s_fills;
    *late = s_late;
}

int rd__crack_end_test_state(void)
{
    return s_test.state;
}

void rd__crack_end_line(char *out, size_t size)
{
    snprintf(
        out, size,
        "crack fill at the end: %u of %u replays with a fill took it in the present fold's read "
        "of SCENE; first refusal: %s (self-test %s)",
        s_win.late, s_win.fills, s_win.first ? kWhy[s_win.first] : "none",
        s_test.state == 1   ? "passed"
        : s_test.state == 2 ? "refused"
                            : "not run");
    memset(&s_win, 0, sizeof(s_win));
}

/* --------------------------------------------------------- the self-test */

#define LT_W 96u
#define LT_H 64u
#define LT_REACHES 4u
#define LT_ARMS 3 /* today's fill, the end fill's full path, its EARLY */

static uint8_t ltLevel(uint32_t x, uint32_t y, uint32_t ch)
{
    uint32_t h = (x + 1u) * 0x9E3779B1u ^ (y + 7u) * 0x85EBCA77u ^ (ch + 3u) * 0xC2B2AE3Du;
    h ^= h >> 13;
    h *= 0x27D4EB2Fu;
    return (uint8_t)(h >> 24);
}

static uint16_t ltHalf(uint32_t m)
{
    /* 0.5 * (1 + m / 1024) in fp16: exponent 14 (2^-1), mantissa m < 1024 */
    return (uint16_t)((14u << 10) | (m & 1023u));
}

static uint16_t ltDepth(uint32_t x, uint32_t y)
{
    uint32_t h = x * 2654435761u ^ (y * 0x9E3779B9u + 0x7F4A7C15u);
    h ^= h >> 15;
    h *= 2246822519u;
    h = (h >> 24) & 255u;
    const uint32_t behind = 200u + (x * 3u + y * 2u) % 16u; /* one surface: steps under 1/64 */
    const bool nearBlock = ((x / 12u + y / 9u) & 1u) == 0u;
    if (nearBlock) {
        return h < 30u ? ltHalf(behind) : (h < 45u ? 0u : ltHalf(behind + 500u));
    }
    return h < 12u ? 0u : ltHalf(behind);
}

static const uint32_t kReach[LT_REACHES][2] = {{1, 1}, {2, 2}, {3, 2}, {3, 3}};

/* arm a's draws into dst (LT_REACHES blocks of LT_W columns) */
static void ltArm(RhiCommandList cl, int a, RhiPipeline pipe, const RdPipeKeyInt *k, RhiBindGroup g,
                  uint32_t tw, bool sabotage)
{
    rd__set_pipeline(cl, pipe, k);
    rd__bind_uniform(cl, 0, rd__frame_group(tw, LT_H, 0.0f, 0.0f));
    rhi_cmd_set_bind_group(cl, 2, g);
    const float share = 1.0f / (float)RD_CRACK_BEHIND;
    for (uint32_t r = 0; r < LT_REACHES; r++) {
        const RhiRect blk = {(int32_t)(r * LT_W), 0, LT_W, LT_H};
        IcoDrawCB cb;
        memset(&cb, 0, sizeof(cb));
        if (a == 0) {
            /* crack_fill_ps: COPY, the full path, the block's columns moved
             * back to the depth's (g_param.w) */
            const RhiViewport vp = {0.0f, 0.0f, (float)tw, (float)LT_H, 0.0f, 1.0f};
            rhi_cmd_set_viewport(cl, &vp);
            cb.param[0] = (float)kReach[r][0];
            cb.param[1] = (float)kReach[r][1];
            cb.param[2] = share;
            cb.param[3] = -(float)(r * LT_W);
            cb.mode[0] = LT_MODE_COPY;
        } else {
            /* blit_fold_ps: the block its viewport (x = floor(uv W)), the
             * identity g, no strips, no offset, the end fill's words */
            const RhiViewport vp = {(float)(r * LT_W), 0.0f, (float)LT_W, (float)LT_H, 0.0f, 1.0f};
            rhi_cmd_set_viewport(cl, &vp);
            for (int i = 0; i < 4; i++) {
                cb.col[i] = 0x80;
            }
            cb.mode[0] = ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
            cb.uvRect[2] = (float)LT_W;
            cb.uvRect[3] = (float)LT_H;
            cb.tex[0] = (float)LT_W;
            cb.tex[1] = (float)LT_H;
            cb.tex[2] = 1.0f / (float)LT_W;
            cb.tex[3] = 1.0f / (float)LT_H;
            cb.aux1[2] = 0xFFFF0000u; /* no strips */
            cb.blend[0] = sabotage ? 0u : kReach[r][0];
            cb.blend[1] = sabotage ? 0u : kReach[r][1];
            memcpy(&cb.blend[2], &share, sizeof(share));
            cb.blend[3] = RD_CRACK_END_ON | (a == 2 ? LT_MODE_EARLY : 0u);
        }
        rhi_cmd_set_scissor(cl, &blk);
        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
        rhi_cmd_draw(cl, 3, 0, 1);
    }
}

/* the test's GPU part: the textures filled, the three arms drawn and read
 * back into back[] (pitches rp[]); NULL or why not */
static const char *ltRun(RhiTexture col, RhiTexture dep, RhiTexture dst[LT_ARMS], RhiBuffer up,
                         uint32_t cPitch, uint64_t cBytes, uint32_t zPitch, uint8_t *back[LT_ARMS],
                         size_t backSize, uint32_t rp[LT_ARMS], bool sabotage)
{
    const uint32_t tw = LT_W * LT_REACHES;
    const RdPipeKeyInt kFill = rd__crack_fill_key(RD_CRACK_KEY_FILL);
    const RdPipeKeyInt kFold = rd__post_key(RD_VS_BLIT, RD_FS_BLIT_FOLD, RHI_FMT_RGBA8_UNORM);
    const RhiPipeline pFill = rd__get_pipeline(&kFill), pFold = rd__get_pipeline(&kFold);
    if (!pFill.id || !pFold.id) {
        return "its pipelines missing";
    }
    RhiCommandList cl =
        rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
    if (!cl.id) {
        return "no command list";
    }
    rd__upload_textures(cl);
    RhiState cs = RHI_STATE_UNDEFINED, zs = RHI_STATE_UNDEFINED;
    RhiState ds[LT_ARMS] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
    rd__transition(cl, col, &cs, RHI_STATE_COPY_DST);
    rhi_cmd_copy_buffer_to_texture(cl, up, 0, cPitch, col, 0, (RhiRect){0, 0, LT_W, LT_H});
    rd__transition(cl, col, &cs, RHI_STATE_SHADER_READ);
    rd__transition(cl, dep, &zs, RHI_STATE_COPY_DST);
    rhi_cmd_copy_buffer_to_texture(cl, up, cBytes, zPitch, dep, 0, (RhiRect){0, 0, LT_W, LT_H});
    rd__transition(cl, dep, &zs, RHI_STATE_SHADER_READ);
    /* the depth is an RGBA16F texture read through Texture2D<float> (its R:
     * fp16-exact values), as CRACKTAP's test reads it */
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = col;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = dep;
    const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, b, 3);
    const char *why = g.id ? NULL : "no bind group";
    for (int a = 0; a < LT_ARMS && !why; a++) {
        rd__transition(cl, dst[a], &ds[a], RHI_STATE_RENDER_TARGET);
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = dst[a];
        p.color[0].load = RHI_LOAD_CLEAR; /* every texel drawn by each arm */
        p.colorCount = 1;
        p.width = tw;
        p.height = LT_H;
        rhi_cmd_begin_render_pass(cl, &p);
        ltArm(cl, a, a == 0 ? pFill : pFold, a == 0 ? &kFill : &kFold, g, tw, sabotage);
        rhi_cmd_end_render_pass(cl);
        rd__transition(cl, dst[a], &ds[a], RHI_STATE_COPY_SRC);
    }
    rhi_end_commands(cl);
    rhi_submit(cl);
    rhi_wait_idle();
    for (int a = 0; a < LT_ARMS && !why; a++) {
        if (!rhi_readback_texture(dst[a], RHI_ASPECT_COLOR, back[a], backSize, &rp[a]) ||
            rp[a] < tw * 4u || (size_t)rp[a] * LT_H > backSize) {
            why = "its readback failed";
        }
    }
    return why;
}

/* the verdict on the read-back arms: NULL passed, else the text in out */
static const char *ltJudge(uint8_t *back[LT_ARMS], const uint32_t rp[LT_ARMS], char *out,
                           size_t size)
{
    const uint32_t tw = LT_W * LT_REACHES;
    uint32_t filled = 0;
    for (uint32_t y = 0; y < LT_H; y++) {
        for (uint32_t x = 0; x < tw; x++) {
            const uint8_t *t = back[0] + (size_t)y * rp[0] + x * 4u;
            for (uint32_t ch = 0; ch < 4u; ch++) {
                if (t[ch] != ltLevel(x % LT_W, y, ch)) {
                    filled++;
                    break;
                }
            }
        }
    }
    if (filled == 0u) {
        snprintf(out, size, "today's fill changed no texel of the synthetic input");
        return out;
    }
    for (int a = 1; a < LT_ARMS; a++) {
        for (uint32_t y = 0; y < LT_H; y++) {
            for (uint32_t x = 0; x < tw; x++) {
                const uint8_t *t = back[0] + (size_t)y * rp[0] + x * 4u;
                const uint8_t *l = back[a] + (size_t)y * rp[a] + x * 4u;
                if (memcmp(t, l, 4) != 0) {
                    snprintf(out, size,
                             "the end fill%s differs from today's at texel (%u, %u) of reach "
                             "%ux%u: today's %02x %02x %02x %02x, the end's %02x %02x %02x %02x "
                             "(the input %02x %02x %02x %02x; %u texels filled)",
                             a == 2 ? " (EARLY)" : "", x % LT_W, y, kReach[x / LT_W][0],
                             kReach[x / LT_W][1], t[0], t[1], t[2], t[3], l[0], l[1], l[2], l[3],
                             ltLevel(x % LT_W, y, 0), ltLevel(x % LT_W, y, 1),
                             ltLevel(x % LT_W, y, 2), ltLevel(x % LT_W, y, 3), filled);
                    return out;
                }
            }
        }
    }
    snprintf(out, size, "%u", filled);
    return NULL;
}

static void ltSelftest(void)
{
    const bool sabotage = rd__crack_end_mode() == 2;
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t al = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t cPitch = (LT_W * 4u + al - 1u) / al * al,
                   zPitch = (LT_W * 8u + al - 1u) / al * al;
    const uint64_t cBytes = (uint64_t)cPitch * LT_H;
    const uint32_t tw = LT_W * LT_REACHES;
    RhiTexture col = rhi_create_texture(
        &(RhiTextureDesc){LT_W, LT_H, 1, fmt, usage, "rd crack end test colour", 0});
    RhiTexture dep = rhi_create_texture(&(RhiTextureDesc){LT_W, LT_H, 1, RHI_FMT_RGBA16F,
                                                          RHI_TEX_SAMPLED | RHI_TEX_COPY_DST,
                                                          "rd crack end test depth", 0});
    RhiTexture dst[LT_ARMS];
    for (int a = 0; a < LT_ARMS; a++) {
        dst[a] =
            rhi_create_texture(&(RhiTextureDesc){tw, LT_H, 1, fmt, usage, "rd crack end test", 0});
    }
    RhiBuffer up = rhi_create_buffer(&(RhiBufferDesc){
        cBytes + (uint64_t)zPitch * LT_H, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd crack end test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(tw * 4u + 1024u) * LT_H + 4096u;
    uint8_t *back[LT_ARMS] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize),
                              (uint8_t *)malloc(backSize)};
    uint32_t rp[LT_ARMS] = {0, 0, 0};
    char text[sizeof(s_test.text)] = "";
    const char *why = NULL;
    if (!col.id || !dep.id || !dst[0].id || !dst[1].id || !dst[2].id || !m || !back[0] ||
        !back[1] || !back[2]) {
        why = "no memory for its textures";
    } else {
        for (uint32_t y = 0; y < LT_H; y++) {
            for (uint32_t x = 0; x < LT_W; x++) {
                for (uint32_t ch = 0; ch < 4u; ch++) {
                    m[(size_t)y * cPitch + x * 4u + ch] = ltLevel(x, y, ch);
                }
                const uint16_t d = ltDepth(x, y);
                uint8_t *z = m + cBytes + (size_t)y * zPitch + x * 8u;
                memset(z, 0, 8);
                z[0] = (uint8_t)(d & 255u);
                z[1] = (uint8_t)(d >> 8);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
        why = ltRun(col, dep, dst, up, cPitch, cBytes, zPitch, back, backSize, rp, sabotage);
        if (!why) {
            why = ltJudge(back, rp, text, sizeof(text));
        }
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    rhi_wait_idle();
    for (int a = 0; a < LT_ARMS; a++) {
        if (dst[a].id) {
            rhi_destroy_texture(dst[a]);
        }
        free(back[a]);
    }
    if (col.id) {
        rhi_destroy_texture(col);
    }
    if (dep.id) {
        rhi_destroy_texture(dep);
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    if (why) {
        s_test.state = 2;
        snprintf(s_test.text, sizeof(s_test.text), "%s", why);
        rd__log("crack fill at the end: off for this session: the self-test refused: %s", why);
        return;
    }
    s_test.state = 1;
    rd__log(
        "crack fill at the end: self-test passed (%ux%u texels at reaches 1x1, 2x2, 3x2 and 3x3, "
        "%s texels filled: the end fill's full path and EARLY the same bytes as today's "
        "fill, every other texel its own)",
        LT_W, LT_H, text);
}

void rd__crack_end_due(void)
{
    if (s_test.state != 0 || rd__crack_end_mode() == 0) {
        return;
    }
    if (!g_rd.inited || !g_rd.hasDevice || !g_rd.fs[RD_FS_CRACK_FILL].id ||
        !g_rd.fs[RD_FS_BLIT_FOLD].id) {
        s_test.state = 2;
        snprintf(s_test.text, sizeof(s_test.text), "no device or no shaders");
        rd__log("crack fill at the end: off for this session: no device, or no crack_fill_ps or "
                "blit_fold_ps");
        return;
    }
    ltSelftest();
}
