/* rd_fx_plain.c: a sprite without a blend drawn by its own entry, fx_plain_ps
 * (rd_fx_plain.h says what and why; docs/port/RENDER_PERF.md, "Sprites without
 * a blend by their own entry").
 *
 *   rd__fx_plain_why     the gate, pure: the DrawCB's first word against
 *                         the module's constants and the key's form
 *   rd__fx_plain_pipe    rd_replay.c doBlurSpriteDraw: the pipeline to
 *                         draw with, counted per replay, run and 10 s block
 *   rd__fx_plain_selftest  the two modules compared byte for byte on the
 *                         device (the file's end)
 *
 * The module is made here (rd__fx_plain_init, from rd__lamps_init after
 * rd__gpu_init) into g_rd.fs[RD_FS_FX_PLAIN], an entry past the name table's
 * count (rd_internal.h RD_FS_SLOTS), as rd_const_spec.c's, on every backend
 * whose shader table holds it and fx_sprite_ps. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fx_plain.h"
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_FX_PLAIN_WHY_COUNT] = {
    [RD_FX_PLAIN_WHY_NONE] = "drawn by fx_plain_ps",
    [RD_FX_PLAIN_WHY_OFF] = "off (ICO_RD_FX_PLAIN=0, the build's RD_FX_PLAIN_DEFAULT 0, the "
                            "bench's variant or the loss ladder)",
    [RD_FX_PLAIN_WHY_MODULE] = "no fx_plain_ps module in the shader table",
    [RD_FX_PLAIN_WHY_TEST] = "its self-test has not passed",
    [RD_FX_PLAIN_WHY_KEY] = "not fx_sprite_ps's key (another entry, a format, a destination "
                            "read, a multisampled pass)",
    [RD_FX_PLAIN_WHY_FLAGS] =
        "a flag fx_plain_ps holds clear (a blend, the destination read, DATE, "
        "the fades fold)",
    [RD_FX_PLAIN_WHY_PIPE] = "its pipeline not made",
};

const char *rd__fx_plain_why_text(int why)
{
    return why >= 0 && why < RD_FX_PLAIN_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;   /* rd__fx_plain_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint32_t replay; /* g_rd.replayCounter of rTaken, rSeen */
    uint32_t rTaken, rSeen;
    uint64_t taken, seen;
    int lastWhy;
    bool said[RD_FX_PLAIN_WHY_COUNT], firstSaid;
    char stateSaid[448];
} s_xp = {.env = -1};

static struct {
    uint64_t taken, seen, why[RD_FX_PLAIN_WHY_COUNT];
} s_blk;

static int s_xpForce = -1; /* the bench's variant, kept apart from s_xp (init clears it) */

int rd__fx_plain_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_FX_PLAIN"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

static bool wanted(void)
{
    if (s_xp.lost > 0) {
        return false;
    }
    if (s_xpForce >= 0) {
        return s_xpForce == 1;
    }
    return s_xp.env >= 1 || (s_xp.env < 0 && RD_FX_PLAIN_DEFAULT);
}

static void stateNote(void);

void rd__fx_plain_force(int v)
{
    s_xpForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

int rd__fx_plain_why(const IcoDrawCB *cb, const RdPipeKeyInt *key)
{
    if (key->fs != RD_FS_FX_SPRITE || key->colorFmt != (uint8_t)RHI_FMT_RGBA8_UNORM ||
        key->dst != 0u || key->gs.msaa > 1u) {
        return RD_FX_PLAIN_WHY_KEY;
    }
    if ((cb->mode[0] & ~RD_FX_PLAIN_FREE) != 0u) {
        return RD_FX_PLAIN_WHY_FLAGS;
    }
    return RD_FX_PLAIN_WHY_NONE;
}

RdPipeKeyInt rd__fx_plain_twin(const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    t.fs = RD_FS_FX_PLAIN;
    return t;
}

uint32_t rd__fx_plain_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!g_rd.fs[RD_FS_FX_PLAIN].id || !g_rd.fs[RD_FS_FX_SPRITE].id || !wanted()) {
        return n;
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        /* the blur family's keys without a blend (rd_pipeline.c
         * rd__enumerate_reachable_blur): a blended staticBlur sprite reads its
         * destination (FXF_DST) */
        if (out[i].fs == RD_FS_FX_SPRITE && out[i].gs.blend == RD_BLEND_COUNT && out[i].dst == 0u) {
            const RdPipeKeyInt t = rd__fx_plain_twin(&out[i]);
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

bool rd__fx_plain_on(void)
{
    return g_rd.fs[RD_FS_FX_PLAIN].id && wanted() && s_xp.test == 1;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

RhiPipeline rd__fx_plain_pipe(const IcoDrawCB *cb, const RdPipeKeyInt *key, RhiPipeline general,
                              RdPipeKeyInt *spec, const RdPipeKeyInt **use)
{
    if (*use != key) {
        return general; /* another entry took it (rd_reduce_spec.c, rd_mblur_spec.c) */
    }
    if (s_xp.replay != g_rd.replayCounter) {
        s_xp.replay = g_rd.replayCounter;
        s_xp.rTaken = s_xp.rSeen = 0;
    }
    s_xp.rSeen++;
    s_xp.seen++;
    blkAdd(&s_blk.seen, 1);
    int why = RD_FX_PLAIN_WHY_NONE;
    if (!wanted()) {
        why = RD_FX_PLAIN_WHY_OFF;
    } else if (!g_rd.fs[RD_FS_FX_PLAIN].id) {
        why = RD_FX_PLAIN_WHY_MODULE;
    } else if (s_xp.test != 1) {
        why = RD_FX_PLAIN_WHY_TEST;
    } else if (g_rd.passSamples > 1) {
        why = RD_FX_PLAIN_WHY_KEY; /* rd__get_pipeline would turn it multisampled */
    } else {
        why = rd__fx_plain_why(cb, key);
    }
    if (why == RD_FX_PLAIN_WHY_NONE) {
        *spec = rd__fx_plain_twin(key);
        const RhiPipeline p = rd__get_pipeline(spec);
        if (p.id) {
            *use = spec;
            s_xp.rTaken++;
            s_xp.taken++;
            blkAdd(&s_blk.taken, 1);
            if (!s_xp.firstSaid) {
                s_xp.firstSaid = true;
                rd__log(
                    "plain: a sprite without a blend drawn by fx_plain_ps, frame %u (flags 0x%X, alpha "
                    "%u; reported once)",
                    g_rd.replayCounter, cb->mode[0], cb->col[3]);
            }
            return p;
        }
        why = RD_FX_PLAIN_WHY_PIPE;
    }
    s_xp.lastWhy = why;
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_FX_PLAIN_WHY_OFF && !s_xp.said[why]) {
        s_xp.said[why] = true;
        rd__log(
            "plain: a sprite without a blend kept fx_sprite_ps: %s (frame %u, flags 0x%X; reported once "
            "for this reason)",
            kWhy[why], g_rd.replayCounter, cb->mode[0]);
    }
    return general;
}

static void stateNote(void)
{
    char line[sizeof(s_xp.stateSaid)];
    char lostWords[192];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
             "settings",
             s_xp.lost, s_xp.lost == 1 ? "" : "s", s_xp.lost);
    const char *how = s_xp.lost > 0    ? lostWords
                      : s_xpForce == 0 ? "the bench's variant: off"
                      : s_xpForce == 1 ? "the bench's variant: on"
                      : s_xp.env == 0  ? "ICO_RD_FX_PLAIN=0"
                      : s_xp.env == 1  ? "ICO_RD_FX_PLAIN=1"
                      : s_xp.env == 2
                          ? "ICO_RD_FX_PLAIN=sabotage"
                          : (RD_FX_PLAIN_DEFAULT ? "the build's default" : "RD_FX_PLAIN_DEFAULT 0");
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!g_rd.fs[RD_FS_FX_PLAIN].id) {
        snprintf(line, sizeof(line), "off (%s): %s", how,
                 !g_rd.hasDevice ? "no device"
                                 : "no fx_plain_ps or fx_sprite_ps module in the shader table; "
                                   "fx_sprite_ps draws them");
    } else if (s_xp.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_xp.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_xp.words[0] ? s_xp.words : "not run yet");
    }
    if (strcmp(line, s_xp.stateSaid) != 0) {
        snprintf(s_xp.stateSaid, sizeof(s_xp.stateSaid), "%s", line);
        rd__log(
            "plain: the sprites without a blend by its own entry (fx_plain_ps, fx_sprite_ps's alpha alone "
            "without the kernels, the blend and DATE): %s",
            line);
    }
}

void rd__fx_plain_init(void)
{
    rd__fx_plain_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_xp, 0, sizeof(s_xp));
    s_xp.env = rd__fx_plain_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_xp.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_xp.lost = s_xp.lost > 0 ? s_xp.lost : 0;
    /* every backend whose table holds the module and fx_sprite_ps (each
     * behind its own self-test) */
    if (g_rd.hasDevice && wanted() && g_rd.fs[RD_FS_FX_SPRITE].id &&
        ico_find_shader(RD_FX_PLAIN_NAME)) {
        g_rd.fs[RD_FS_FX_PLAIN] = rd__make_shader(RD_FX_PLAIN_NAME);
    }
    stateNote();
}

void rd__fx_plain_shutdown(void)
{
    if (g_rd.fs[RD_FS_FX_PLAIN].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FX_PLAIN]);
    }
    g_rd.fs[RD_FS_FX_PLAIN] = (RhiShader){0};
}

int rd__fx_plain_test_state(const char **words)
{
    if (words) {
        *words = s_xp.words[0] ? s_xp.words : "not run";
    }
    return s_xp.test;
}

void rd__fx_plain_counts(uint64_t *taken, uint64_t *seen, int *lastWhy)
{
    *taken = s_xp.taken;
    *seen = s_xp.seen;
    *lastWhy = s_xp.lastWhy;
}

void rd__fx_plain_replay(uint32_t *taken, uint32_t *seen)
{
    const bool now = s_xp.replay == g_rd.replayCounter;
    *taken = now ? s_xp.rTaken : 0u;
    *seen = now ? s_xp.rSeen : 0u;
}

void rd__fx_plain_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_FX_PLAIN_WHY_COUNT];
    for (int i = 0; i < RD_FX_PLAIN_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[768] = "";
    size_t at = 0;
    for (int i = 1; i < RD_FX_PLAIN_WHY_COUNT; i++) {
        if (!w[i]) {
            continue;
        }
        const int m = snprintf(why + at, sizeof(why) - at, "%s%llu %s", at ? ", " : " (",
                               (unsigned long long)w[i], kWhy[i]);
        if (m < 0 || (size_t)m >= sizeof(why) - at) {
            break;
        }
        at += (size_t)m;
    }
    fprintf(
        stderr,
        "window: plain: %llu sprites without a blend by fx_plain_ps of %llu, %llu kept on fx_sprite_ps%s%s\n",
        (unsigned long long)taken, (unsigned long long)seen,
        (unsigned long long)(seen > taken ? seen - taken : 0u), why, at ? ")" : "");
}

/* ------------------------------------------------------------ the self-test
 * Five forms of a staticBlur sprite without a blend drawn both ways
 * (fx_sprite_ps and fx_plain_ps, each through its own pipeline of the
 * start-up set's key at Z ALWAYS without a depth) from a random RGBA8 source
 * at the case's scale into a random RGBA8 destination at scale 1, read back
 * and compared byte for byte.  The sprite covers the destination's frame and
 * reads twice its size of the source's GS frame.  Each band a DrawCB form:
 *   0  the glow's WORK2 into WORK0: TCC, the GS bilinear, the area box above
 *      1x (the steps word the source's texels a target texel times 32)
 *   1  the same nearest with FBA and the clamps
 *   2  the B-spline above 1x (steps under half a texel), DECAL
 *   3  no kernel: the GS bilinear at the source's own scale is not this
 *      draw's; the area box with an alpha test GREATER 50 and a TEXA word
 *   4  untextured, RGBAQ alone, FBA
 * The cases: p4xl (the source at 3.75 x 3.214, the Pixel 4 XL's WORK2, a
 * 212 x 64 destination), 2x (the source at 2 x 2, 96 x 56). */
#define XP_BANDS 5u

static uint8_t xpLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

typedef struct XpCase {
    const char *name;
    uint32_t w, h;   /* the destination's texels and GS frame (scale 1) */
    float sx, sy;    /* the source's scale: its GS frame 2w x 2h */
    uint32_t sw, sh; /* its texels */
} XpCase;

static void xpCb(IcoDrawCB *cb, uint32_t b, const XpCase *c, bool sabotage)
{
    static const struct {
        uint32_t flags;
        uint8_t rgba[4];
        uint32_t texa, test, aref;
        bool bspline;
    } kBand[XP_BANDS] = {
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_ABOVE1X,
         {128, 128, 128, 128},
         0u,
         0u,
         0u,
         false},
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_FBA | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T |
             RD_FXF_ABOVE1X,
         {100, 140, 60, 128},
         0u,
         0u,
         0u,
         false},
        {RD_FXF_TEXTURED | (1u << RD_FXF_TFX_SHIFT) | RD_FXF_LINEAR | RD_FXF_ABOVE1X,
         {200, 30, 90, 70},
         0u,
         0u,
         0u,
         true},
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_PABE | RD_FXF_ABOVE1X,
         {64, 64, 64, 200},
         0x81u,
         6u | (1u << 8),
         50u,
         false},
        {RD_FXF_FBA, {12, 34, 56, 77}, 0u, 0u, 0u, false},
    };

    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (c->w >> 1)), oy = (int32_t)(2048u - (c->h >> 1));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kBand[b].rgba[k];
    }
    if (sabotage && b == 0) {
        cb->col[0] = 127u; /* another RGBAQ: MODULATE changes the colour */
    }
    cb->mode[0] = kBand[b].flags;
    cb->mode[1] = kBand[b].texa; /* TEXFMT RGBA32 */
    cb->mode[2] = kBand[b].test;
    cb->mode[3] = kBand[b].aref;
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_AS);
    cb->blend[2] = 1u;
    cb->param[0] = (float)(16 * ox);
    cb->param[1] = (float)(16 * oy);
    cb->param[2] = (float)(16 * ox + 16 * (int32_t)c->w);
    cb->param[3] = (float)(16 * oy + 16 * (int32_t)c->h);
    cb->uvRect[0] = 8.0f;
    cb->uvRect[1] = 8.0f;
    cb->uvRect[2] = 8.0f + 32.0f * (float)c->w;
    cb->uvRect[3] = 8.0f + 32.0f * (float)c->h;
    cb->tex[0] = 1024.0f; /* TEX0's size, the source's GS frame within it */
    cb->tex[1] = 512.0f;
    cb->tex[2] = (float)c->sw;
    cb->tex[3] = (float)c->sh;
    cb->scale[0] = c->sx;
    cb->scale[1] = c->sy;
    const uint32_t stx = (uint32_t)(64.0f * c->sx + 0.5f), sty = (uint32_t)(64.0f * c->sy + 0.5f);
    cb->scale[3] = kBand[b].bspline ? (float)(12u * 4096u + 12u) : (float)(stx * 4096u + sty);
    rd__replay_blur_aux1(cb);
}

/* the start-up set's fx_sprite_ps key without a blend at Z ALWAYS without
 * the Z write (rd_pipeline.c rd__enumerate_reachable_blur) */
static RdPipeKeyInt xpGeneralKey(void)
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    return rd__blur_key(&s, RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, NULL, 0);
}

static bool xpRun(const XpCase *c, bool sabotage, const char **why, int *bad, uint8_t got[4],
                  uint8_t want[4], uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (c->w * 4u + a - 1u) / a * a, sPitch = (c->sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * c->h, sBytes = (uint64_t)sPitch * c->sh;
    RhiTexture src = rhi_create_texture(
        &(RhiTextureDesc){c->sw, c->sh, 1, fmt, usage, "rd fx plain test source", 0});
    RhiTexture dst[2];
    for (int k = 0; k < 2; k++) {
        dst[k] =
            rhi_create_texture(&(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd fx plain test", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd fx plain test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[2] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize)};
    *why = NULL;
    *bad = -1;
    const RdPipeKeyInt kg = xpGeneralKey(), ks = rd__fx_plain_twin(&kg);
    const RhiPipeline pipe[2] = {rd__get_pipeline(&kg), rd__get_pipeline(&ks)};
    if (!src.id || !dst[0].id || !dst[1].id || !m || !back[0] || !back[1]) {
        *why = "no memory for its textures";
    } else if (!pipe[0].id || !pipe[1].id) {
        *why = "its pipelines missing";
    } else {
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * dPitch + x] = xpLevel(y * c->w * 4u + x, 7u);
            }
        }
        for (uint32_t y = 0; y < c->sh; y++) {
            for (uint32_t x = 0; x < c->sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = xpLevel(y * c->sw * 4u + x, 8u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            *why = "no command list";
        } else {
            rd__upload_textures(cl);
            RhiState ss = RHI_STATE_UNDEFINED, ds[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, dBytes, sPitch, src, 0,
                                           (RhiRect){0, 0, c->sw, c->sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            const RdUniform frame = rd__frame_group_ex(c->w, c->h, (float)(2048u - (c->w >> 1)),
                                                       (float)(2048u - (c->h >> 1)),
                                                       1.0f / 16777216.0f, 1.0f, 1.0f, 1.0f);
            const RhiViewport vp = {0.0f, 0.0f, (float)c->w, (float)c->h, 0.0f, 1.0f};
            RhiBinding bd[3];
            memset(bd, 0, sizeof(bd));
            bd[0].slot = 1;
            bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[0].texture = src;
            bd[0].aspect = RHI_ASPECT_COLOR;
            bd[1].slot = 1;
            bd[1].type = RHI_BIND_SAMPLER;
            bd[1].sampler =
                rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
            bd[2].slot = 2;
            bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[2].texture = g_rd.dummy; /* no destination read */
            bd[2].aspect = RHI_ASPECT_COLOR;
            const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
            if (!g.id || !frame.group.id) {
                *why = "no bind group";
            }
            for (int k = 0; k < 2; k++) {
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_COPY_DST);
                rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, dst[k], 0,
                                               (RhiRect){0, 0, c->w, c->h});
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_RENDER_TARGET);
                RhiRenderPassDesc p;
                memset(&p, 0, sizeof(p));
                p.color[0].texture = dst[k];
                p.color[0].load = RHI_LOAD_LOAD;
                p.color[0].store = RHI_STORE_STORE;
                p.colorCount = 1;
                p.width = c->w;
                p.height = c->h;
                rhi_cmd_begin_render_pass(cl, &p);
                rhi_cmd_set_viewport(cl, &vp);
                for (uint32_t b = 0; !*why && b < XP_BANDS; b++) {
                    const uint32_t y0 = c->h * b / XP_BANDS, y1 = c->h * (b + 1u) / XP_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    IcoDrawCB cb;
                    xpCb(&cb, b, c, sabotage && k == 1);
                    rd__set_pipeline(cl, pipe[k], k ? &ks : &kg);
                    rd__bind_uniform(cl, 0, frame);
                    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                    rhi_cmd_set_bind_group(cl, 2, g);
                    rhi_cmd_draw(cl, 3, 0, 1);
                }
                rhi_cmd_end_render_pass(cl);
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_COPY_SRC);
            }
            rhi_end_commands(cl);
            rhi_submit(cl);
            rhi_wait_idle();
        }
        uint32_t rp[2] = {0, 0};
        for (int k = 0; k < 2 && !*why; k++) {
            if (!rhi_readback_texture(dst[k], RHI_ASPECT_COLOR, back[k], backSize, &rp[k]) ||
                rp[k] < c->w * 4u || (size_t)rp[k] * c->h > backSize) {
                *why = "its readback failed";
            }
        }
        for (uint32_t i = 0; !*why && i < c->w * c->h && *bad < 0; i++) {
            const uint32_t x = i % c->w, y = i / c->w;
            memcpy(want, back[0] + (size_t)y * rp[0] + x * 4u, 4);
            memcpy(got, back[1] + (size_t)y * rp[1] + x * 4u, 4);
            if (memcmp(got, want, 4) != 0) {
                *bad = (int)i;
            }
        }
        if (!*why) {
            *texels += (uint64_t)c->w * c->h;
        }
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    rhi_wait_idle();
    if (src.id) {
        rhi_destroy_texture(src);
    }
    for (int k = 0; k < 2; k++) {
        if (dst[k].id) {
            rhi_destroy_texture(dst[k]);
        }
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    free(back[0]);
    free(back[1]);
    return *why == NULL;
}

bool rd__fx_plain_selftest(void)
{
    s_xp.test = 0;
    s_xp.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !g_rd.fs[RD_FS_FX_PLAIN].id ||
        !g_rd.fs[RD_FS_FX_SPRITE].id || !wanted()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    s_xp.test = 2;
    /* the source's GS frame is twice the destination's: its texels at scale */
    static const XpCase cases[2] = {
        {"p4xl", 212, 64, 3.75f, 3.214f, 1590, 412},
        {"2x", 96, 56, 2.0f, 2.0f, 384, 224},
    };
    const RdPipeKeyInt kg = xpGeneralKey();
    for (uint32_t b = 0; b < XP_BANDS; b++) {
        IcoDrawCB cb;
        xpCb(&cb, b, &cases[1], false);
        if (rd__fx_plain_why(&cb, &kg) != RD_FX_PLAIN_WHY_NONE) {
            snprintf(s_xp.words, sizeof(s_xp.words), "not run: band %u refused by the gate", b);
            stateNote();
            return false;
        }
    }
    const bool sabotage = s_xp.env == 2;
    uint64_t texels = 0;
    const char *why = NULL;
    int bad = -1;
    uint32_t badCase = 0;
    uint8_t got[4] = {0}, want[4] = {0};
    for (uint32_t i = 0; i < 2u && !why && bad < 0; i++) {
        badCase = i;
        (void)xpRun(&cases[i], sabotage, &why, &bad, got, want, &texels);
    }
    /* no brackets in the words: the tests read them up to the next ')' */
    if (!why && bad < 0) {
        s_xp.test = 1;
        snprintf(s_xp.words, sizeof(s_xp.words),
                 "passed: %llu texels the same from sources at 3.75x3.214 and 2x, five forms each",
                 (unsigned long long)texels);
        rd__log("plain: the sprites without a blend by their own entry (fx_plain_ps; self-test: "
                "%llu texels the same, the area box, the B-spline, nearest and untextured): the "
                "same bytes",
                (unsigned long long)texels);
    } else if (why) {
        snprintf(s_xp.words, sizeof(s_xp.words), "not run: %s, case %s", why, cases[badCase].name);
        rd__log("plain: self-test not run (%s, case %s): fx_sprite_ps draws them", why,
                cases[badCase].name);
    } else {
        const XpCase *c = &cases[badCase];
        snprintf(s_xp.words, sizeof(s_xp.words), "failed at texel %d of case %s", bad, c->name);
        rd__log("plain: self-test failed at texel %d (%u, %u) of case %s (%ux%u): "
                "%02X%02X%02X%02X for %02X%02X%02X%02X%s: fx_sprite_ps draws them",
                bad, (uint32_t)bad % c->w, (uint32_t)bad / c->w, c->name, c->w, c->h, got[0],
                got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                sabotage ? " (ICO_RD_FX_PLAIN=sabotage)" : "");
    }
    stateNote();
    return s_xp.test == 1;
}
