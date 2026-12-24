/* rd_mask_spec.c: the glow's mask drawn by its own entry, fx_mask_ps
 * (rd_mask_spec.h says what and why; docs/port/RENDER_PERF.md, "The glow's
 * mask by its own entry").
 *
 *   rd__mask_spec_why     the gate, pure: the DrawCB's first word against
 *                         the module's constants and the key's form
 *   rd__mask_spec_pipe    rd_fx_plan.c fxDraw's alpha alone: the pipeline to
 *                         draw with, counted per replay, run and 10 s block
 *   rd__mask_spec_selftest  the two modules compared byte for byte on the
 *                         device (the file's end)
 *
 * The module is made here (rd__mask_spec_init, from rd__lamps_init after
 * rd__gpu_init) into g_rd.fs[RD_FS_FX_MASK], an entry past the name table's
 * count (rd_internal.h RD_FS_SLOTS), as rd_const_spec.c's, on every backend
 * whose shader table holds it and fx_frame_ps. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_mask_spec.h"
#include "rd_check_kept.h"
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_MASK_SPEC_WHY_COUNT] = {
    [RD_MASK_SPEC_WHY_NONE] = "drawn by fx_mask_ps",
    [RD_MASK_SPEC_WHY_OFF] = "off (ICO_RD_MASK_SPEC=0, the build's RD_MASK_SPEC_DEFAULT 0, the "
                             "bench's variant or the loss ladder)",
    [RD_MASK_SPEC_WHY_MODULE] = "no fx_mask_ps module in the shader table",
    [RD_MASK_SPEC_WHY_TEST] = "its self-test has not passed",
    [RD_MASK_SPEC_WHY_KEY] = "not fx_frame_ps's key (another entry, a format, a destination "
                             "read, a multisampled pass)",
    [RD_MASK_SPEC_WHY_FLAGS] = "a flag fx_mask_ps holds (above 1x, a blend, the destination read, "
                               "DATE, the glow fold, the premultiplied output)",
    [RD_MASK_SPEC_WHY_PIPE] = "its pipeline not made",
};

const char *rd__mask_spec_why_text(int why)
{
    return why >= 0 && why < RD_MASK_SPEC_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;   /* rd__mask_spec_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint32_t replay; /* g_rd.replayCounter of rTaken, rSeen */
    uint32_t rTaken, rSeen;
    uint64_t taken, seen;
    int lastWhy;
    bool said[RD_MASK_SPEC_WHY_COUNT], firstSaid;
    char stateSaid[480];
} s_ms = {.env = -1};

static struct {
    uint64_t taken, seen, why[RD_MASK_SPEC_WHY_COUNT];
} s_blk;

static int s_msForce = -1; /* the bench's variant, kept apart from s_ms (init clears it) */

int rd__mask_spec_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_MASK_SPEC"); /* the tests only: no config key */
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
    if (s_ms.lost > 0) {
        return false;
    }
    if (s_msForce >= 0) {
        return s_msForce == 1;
    }
    return s_ms.env >= 1 || (s_ms.env < 0 && RD_MASK_SPEC_DEFAULT);
}

static void stateNote(void);

void rd__mask_spec_force(int v)
{
    s_msForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

int rd__mask_spec_why(const IcoDrawCB *cb, const RdPipeKeyInt *key)
{
    if (key->fs != RD_FS_FX_FRAME || key->colorFmt != (uint8_t)RHI_FMT_RGBA8_UNORM ||
        key->dst != 0u || key->gs.msaa > 1u) {
        return RD_MASK_SPEC_WHY_KEY;
    }
    if ((cb->mode[0] & ~RD_MASK_SPEC_FREE) != RD_MASK_SPEC_FIXED) {
        return RD_MASK_SPEC_WHY_FLAGS;
    }
    return RD_MASK_SPEC_WHY_NONE;
}

RdPipeKeyInt rd__mask_spec_twin(const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    t.fs = RD_FS_FX_MASK;
    return t;
}

uint32_t rd__mask_spec_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!g_rd.fs[RD_FS_FX_MASK].id || !g_rd.fs[RD_FS_FX_FRAME].id || !wanted()) {
        return n;
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        /* rd__fx_enumerate's alpha alone: fx_frame_ps without a blend (its
         * premultiplied forms blend) */
        if (out[i].fs == RD_FS_FX_FRAME && out[i].gs.blend == RD_BLEND_COUNT && out[i].dst == 0u) {
            const RdPipeKeyInt t = rd__mask_spec_twin(&out[i]);
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

bool rd__mask_spec_on(void)
{
    return g_rd.fs[RD_FS_FX_MASK].id && wanted() && s_ms.test == 1;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

RhiPipeline rd__mask_spec_pipe(const IcoDrawCB *cb, const RdPipeKeyInt *key, RhiPipeline general,
                               RdPipeKeyInt *spec, const RdPipeKeyInt **use)
{
    *use = key;
    if (s_ms.replay != g_rd.replayCounter) {
        s_ms.replay = g_rd.replayCounter;
        s_ms.rTaken = s_ms.rSeen = 0;
    }
    s_ms.rSeen++;
    s_ms.seen++;
    blkAdd(&s_blk.seen, 1);
    int why = RD_MASK_SPEC_WHY_NONE;
    if (!wanted()) {
        why = RD_MASK_SPEC_WHY_OFF;
    } else if (!g_rd.fs[RD_FS_FX_MASK].id) {
        why = RD_MASK_SPEC_WHY_MODULE;
    } else if (s_ms.test != 1) {
        why = RD_MASK_SPEC_WHY_TEST;
    } else if (g_rd.passSamples > 1) {
        why = RD_MASK_SPEC_WHY_KEY; /* rd__get_pipeline would turn it multisampled */
    } else {
        why = rd__mask_spec_why(cb, key);
    }
    if (why == RD_MASK_SPEC_WHY_NONE) {
        *spec = rd__mask_spec_twin(key);
        const RhiPipeline p = rd__get_pipeline(spec);
        if (p.id) {
            *use = spec;
            s_ms.rTaken++;
            s_ms.taken++;
            blkAdd(&s_blk.taken, 1);
            if (!s_ms.firstSaid) {
                s_ms.firstSaid = true;
                rd__log("mask: the glow's mask drawn by fx_mask_ps, frame %u (flags 0x%X, alpha "
                        "%u; reported once)",
                        g_rd.replayCounter, cb->mode[0], cb->col[3]);
            }
            return p;
        }
        why = RD_MASK_SPEC_WHY_PIPE;
    }
    s_ms.lastWhy = why;
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_MASK_SPEC_WHY_OFF && !s_ms.said[why]) {
        s_ms.said[why] = true;
        rd__log("mask: the glow's mask kept fx_frame_ps: %s (frame %u, flags 0x%X; reported once "
                "for this reason)",
                kWhy[why], g_rd.replayCounter, cb->mode[0]);
    }
    return general;
}

static void stateNote(void)
{
    char line[sizeof(s_ms.stateSaid)];
    char lostWords[192];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
             "settings",
             s_ms.lost, s_ms.lost == 1 ? "" : "s", s_ms.lost);
    const char *how =
        s_ms.lost > 0    ? lostWords
        : s_msForce == 0 ? "the bench's variant: off"
        : s_msForce == 1 ? "the bench's variant: on"
        : s_ms.env == 0  ? "ICO_RD_MASK_SPEC=0"
        : s_ms.env == 1  ? "ICO_RD_MASK_SPEC=1"
        : s_ms.env == 2 ? "ICO_RD_MASK_SPEC=sabotage"
                        : (RD_MASK_SPEC_DEFAULT ? "the build's default" : "RD_MASK_SPEC_DEFAULT 0");
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!g_rd.fs[RD_FS_FX_MASK].id) {
        snprintf(line, sizeof(line), "off (%s): %s", how,
                 !g_rd.hasDevice ? "no device"
                                 : "no fx_mask_ps or fx_frame_ps module in the shader table; "
                                   "fx_frame_ps draws the glow's mask");
    } else if (s_ms.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_ms.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_ms.words[0] ? s_ms.words : "not run yet");
    }
    if (strcmp(line, s_ms.stateSaid) != 0) {
        snprintf(s_ms.stateSaid, sizeof(s_ms.stateSaid), "%s", line);
        rd__log("mask: the glow's mask by its own entry (fx_mask_ps, fx_frame_ps's alpha alone "
                "without the kernels, the blend and DATE): %s",
                line);
    }
}

void rd__mask_spec_init(void)
{
    rd__mask_spec_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_ms, 0, sizeof(s_ms));
    s_ms.env = rd__mask_spec_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_ms.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_ms.lost = s_ms.lost > 0 ? s_ms.lost : 0;
    /* every backend whose table holds the module and fx_frame_ps (each
     * behind its own self-test) */
    if (g_rd.hasDevice && wanted() && g_rd.fs[RD_FS_FX_FRAME].id &&
        ico_find_shader(RD_MASK_SPEC_NAME)) {
        g_rd.fs[RD_FS_FX_MASK] = rd__make_shader(RD_MASK_SPEC_NAME);
    }
    stateNote();
}

void rd__mask_spec_shutdown(void)
{
    if (g_rd.fs[RD_FS_FX_MASK].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FX_MASK]);
    }
    g_rd.fs[RD_FS_FX_MASK] = (RhiShader){0};
}

int rd__mask_spec_test_state(const char **words)
{
    if (words) {
        *words = s_ms.words[0] ? s_ms.words : "not run";
    }
    return s_ms.test;
}

void rd__mask_spec_counts(uint64_t *taken, uint64_t *seen, int *lastWhy)
{
    *taken = s_ms.taken;
    *seen = s_ms.seen;
    *lastWhy = s_ms.lastWhy;
}

void rd__mask_spec_replay(uint32_t *taken, uint32_t *seen)
{
    const bool now = s_ms.replay == g_rd.replayCounter;
    *taken = now ? s_ms.rTaken : 0u;
    *seen = now ? s_ms.rSeen : 0u;
}

void rd__mask_spec_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_MASK_SPEC_WHY_COUNT];
    for (int i = 0; i < RD_MASK_SPEC_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[768] = "";
    size_t at = 0;
    for (int i = 1; i < RD_MASK_SPEC_WHY_COUNT; i++) {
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
    fprintf(stderr,
            "window: mask: %llu glow masks by fx_mask_ps of %llu, %llu kept on fx_frame_ps%s%s\n",
            (unsigned long long)taken, (unsigned long long)seen,
            (unsigned long long)(seen > taken ? seen - taken : 0u), why, at ? ")" : "");
}

/* ------------------------------------------------------------ the self-test
 * The mask drawn both ways (fx_frame_ps and fx_mask_ps, each through its own
 * pipeline of the start-up set's alpha-alone key at Z ALWAYS without a
 * depth) from a random RGBA8 source of the target's own size and scale (the
 * mask: SCENE into WORK2, the same size, scale and crop) over a random RGBA8
 * destination, read back and compared byte for byte.  Each case draws five
 * bands of rows, each a DrawCB form the gate takes:
 *   0  the mask's own: TCC, the GS's bilinear, RGBAQ's alpha 128
 *   1  TCC, nearest, FBA, alpha 200 (fx_alpha_only's clamp at 255)
 *   2  no TCC (RGBAQ's alpha alone), the GS's bilinear clamped on both axes
 *   3  TCC, bilinear, the alpha test GREATER 0x40 (AFAIL KEEP), TFX bits and
 *      PABE set (unread without the blend)
 *   4  TCC, bilinear clamped on S, alpha 255, a rect inside the frame by
 *      fractions of a pixel (the coverage test's discard)
 * The cases: own (SCENE's texture size and GS frame, when made), 1x (a
 * 96 x 56 GS frame), a 2x target and the Pixel's 2.812 x 2.411 scale.  The
 * sabotage (ICO_RD_MASK_SPEC=sabotage): fx_mask_ps's band 0 at alpha 127,
 * so every texel whose source alpha is above 0 differs. */
#define MS_BANDS 5u

static uint8_t msLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

typedef struct MsCase {
    const char *name;
    uint32_t w, h;     /* the target's and the source's texels */
    uint32_t gsW, gsH; /* their GS frame */
    float sx, sy;
} MsCase;

/* the DrawCB of band b on the case's frame */
static void msCb(IcoDrawCB *cb, uint32_t b, const MsCase *c, bool sabotage)
{
    static const struct {
        uint32_t flags;
        uint8_t alpha;
        uint32_t test, aref;
    } kBand[MS_BANDS] = {
        {RD_FXF_TCC | RD_FXF_LINEAR, 128, 0u, 0u},
        {RD_FXF_TCC | RD_FXF_FBA, 200, 0u, 0u},
        {RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T, 77, 0u, 0u},
        {RD_FXF_TCC | RD_FXF_LINEAR | (1u << RD_FXF_TFX_SHIFT) | RD_FXF_PABE, 128,
         (uint32_t)RD_ATST_GREATER | (1u << 8), 0x40u},
        {RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S, 255, 0u, 0u},
    };

    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (c->gsW >> 1)), oy = (int32_t)(2048u - (c->gsH >> 1));
    cb->col[3] = sabotage && b == 0 ? 127u : kBand[b].alpha;
    cb->mode[0] = RD_MASK_SPEC_FIXED | kBand[b].flags;
    cb->mode[1] = 0u; /* TEXA 0, TEXFMT RGBA32: SCENE's colour */
    cb->mode[2] = kBand[b].test;
    cb->mode[3] = kBand[b].aref;
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_AS);
    cb->blend[2] = 1u;
    /* the rect over the whole frame (12.4), or (band 4) inside it by 1.25,
     * 2.5, 3.75 and 0.5 pixels; the UVs the rect's span from the texel's
     * centre, as the game's mask sprite (rc1 from 8) */
    if (b == 4u) {
        cb->param[0] = (float)(16 * ox + 20);
        cb->param[1] = (float)(16 * oy + 40);
        cb->param[2] = (float)(16 * ox + 16 * (int32_t)c->gsW - 60);
        cb->param[3] = (float)(16 * oy + 16 * (int32_t)c->gsH - 8);
    } else {
        cb->param[0] = (float)(16 * ox);
        cb->param[1] = (float)(16 * oy);
        cb->param[2] = (float)(16 * ox + 16 * (int32_t)c->gsW);
        cb->param[3] = (float)(16 * oy + 16 * (int32_t)c->gsH);
    }
    cb->uvRect[0] = 8.0f;
    cb->uvRect[1] = 8.0f;
    cb->uvRect[2] = 8.0f + 16.0f * (float)c->gsW;
    cb->uvRect[3] = 8.0f + 16.0f * (float)c->gsH;
    cb->tex[0] = 1024.0f; /* TEX0's size, the GS frame within it */
    cb->tex[1] = 512.0f;
    cb->tex[2] = (float)c->w;
    cb->tex[3] = (float)c->h;
    cb->scale[0] = c->sx;
    cb->scale[1] = c->sy;
    rd__replay_blur_aux1(cb);
}

/* the start-up set's alpha-alone fx_frame_ps key at Z ALWAYS without the Z
 * write (rd_fx_plan.c rd__fx_enumerate) */
static RdPipeKeyInt msGeneralKey(void)
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    RdPipeKeyInt k = rd__blur_key(&s, RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, NULL, 0);
    k.fs = RD_FS_FX_FRAME;
    return k;
}

static bool msRun(const MsCase *c, bool sabotage, const char **why, int *bad, uint8_t got[4],
                  uint8_t want[4], uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t pitch = (c->w * 4u + a - 1u) / a * a;
    const uint64_t bytes = (uint64_t)pitch * c->h;
    RhiTexture src = rhi_create_texture(
        &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd mask spec test source", 0});
    RhiTexture dst[2];
    for (int k = 0; k < 2; k++) {
        dst[k] = rhi_create_texture(
            &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd mask spec test", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){2u * bytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd mask spec test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[2] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize)};
    *why = NULL;
    *bad = -1;
    const RdPipeKeyInt kg = msGeneralKey(), ks = rd__mask_spec_twin(&kg);
    const RhiPipeline pipe[2] = {rd__get_pipeline(&kg), rd__get_pipeline(&ks)};
    if (!src.id || !dst[0].id || !dst[1].id || !m || !back[0] || !back[1]) {
        *why = "no memory for its textures";
    } else if (!pipe[0].id || !pipe[1].id) {
        *why = "its pipelines missing";
    } else {
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * pitch + x] = msLevel(y * c->w * 4u + x, 5u);         /* dst */
                m[bytes + (size_t)y * pitch + x] = msLevel(y * c->w * 4u + x, 6u); /* src */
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
            rhi_cmd_copy_buffer_to_texture(cl, up, bytes, pitch, src, 0,
                                           (RhiRect){0, 0, c->w, c->h});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            const RdUniform frame = rd__frame_group_ex(
                c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)), (float)(2048u - (c->gsH >> 1)),
                1.0f / 16777216.0f, 1.0f, c->sx, c->sy);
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
                rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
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
                rhi_cmd_copy_buffer_to_texture(cl, up, 0, pitch, dst[k], 0,
                                               (RhiRect){0, 0, c->w, c->h});
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_RENDER_TARGET);
                RhiRenderPassDesc p;
                memset(&p, 0, sizeof(p));
                p.color[0].texture = dst[k];
                p.color[0].load = RHI_LOAD_LOAD; /* the random destination */
                p.color[0].store = RHI_STORE_STORE;
                p.colorCount = 1;
                p.width = c->w;
                p.height = c->h;
                rhi_cmd_begin_render_pass(cl, &p);
                rhi_cmd_set_viewport(cl, &vp);
                for (uint32_t b = 0; !*why && b < MS_BANDS; b++) {
                    const uint32_t y0 = c->h * b / MS_BANDS, y1 = c->h * (b + 1u) / MS_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    IcoDrawCB cb;
                    msCb(&cb, b, c, sabotage && k == 1);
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

bool rd__mask_spec_selftest(void)
{
    s_ms.test = 0;
    s_ms.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !g_rd.fs[RD_FS_FX_MASK].id ||
        !g_rd.fs[RD_FS_FX_FRAME].id || !wanted()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    bool kept;
    if (RD_CHECK_KEPT(&kept, RD_KEPT_P(s_ms.test), RD_KEPT_P(s_ms.words))) {
        stateNote();
        return kept; /* this size, drawn under the same state, before in this run */
    }
    s_ms.test = 2;
    MsCase cases[4] = {
        {"own", 0, 0, 0, 0, 1.0f, 1.0f},
        {"1x", 96, 56, 96, 56, 1.0f, 1.0f},
        {"2x", 192, 112, 96, 56, 2.0f, 2.0f},
        {"pixel", 270, 135, 96, 56, 2.8125f, 135.0f / 56.0f},
    };
    /* every band's DrawCB passes the gate (the test's own premise) */
    const RdPipeKeyInt kg = msGeneralKey();
    for (uint32_t b = 0; b < MS_BANDS; b++) {
        IcoDrawCB cb;
        msCb(&cb, b, &cases[1], false);
        if (rd__mask_spec_why(&cb, &kg) != RD_MASK_SPEC_WHY_NONE) {
            rd__kept_decided();
            snprintf(s_ms.words, sizeof(s_ms.words), "not run: band %u refused by the gate", b);
            rd__log("mask: self-test not run (band %u refused by the gate): fx_frame_ps draws "
                    "the glow's mask",
                    b);
            stateNote();
            return false;
        }
    }
    const RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const bool own = sc && sc->color.id && sc->tw && sc->th && sc->w && sc->h && sc->ox == 0.0f &&
                     sc->sx > 0.0f && sc->sy > 0.0f;
    if (own) {
        cases[0].w = sc->tw;
        cases[0].h = sc->th;
        cases[0].gsW = sc->w;
        cases[0].gsH = sc->h;
        cases[0].sx = sc->sx;
        cases[0].sy = sc->sy;
    }
    const bool sabotage = s_ms.env == 2;
    uint64_t texels = 0;
    const char *why = NULL;
    int bad = -1;
    uint32_t badCase = 0;
    uint8_t got[4] = {0}, want[4] = {0};
    for (uint32_t i = own ? 0u : 1u; i < 4u && !why && bad < 0; i++) {
        badCase = i;
        (void)msRun(&cases[i], sabotage, &why, &bad, got, want, &texels);
    }
    /* no brackets in the words: the tests read them up to the next ')' */
    if (!why && bad < 0) {
        s_ms.test = 1;
        snprintf(s_ms.words, sizeof(s_ms.words),
                 "passed: %llu texels the same at %ux%u, %s, and at 1x, a 2x target and "
                 "2.812x2.411, five DrawCB forms each",
                 (unsigned long long)texels, own ? cases[0].w : 0u, own ? cases[0].h : 0u,
                 own ? "SCENE's own size" : "SCENE not made yet");
        rd__log("mask: the glow's mask by its own entry (fx_mask_ps; self-test: %llu texels the "
                "same at %ux%u and three more cases, five DrawCB forms each): the same bytes",
                (unsigned long long)texels, own ? cases[0].w : 0u, own ? cases[0].h : 0u);
    } else if (why) {
        snprintf(s_ms.words, sizeof(s_ms.words), "not run: %s, case %s", why, cases[badCase].name);
        rd__log("mask: self-test not run (%s, case %s): fx_frame_ps draws the glow's mask", why,
                cases[badCase].name);
    } else {
        const MsCase *c = &cases[badCase];
        snprintf(s_ms.words, sizeof(s_ms.words), "failed at texel %d of case %s", bad, c->name);
        rd__log("mask: self-test failed at texel %d (%u, %u) of case %s (%ux%u): "
                "%02X%02X%02X%02X for %02X%02X%02X%02X%s: fx_frame_ps draws the glow's mask",
                bad, (uint32_t)bad % c->w, (uint32_t)bad / c->w, c->name, c->w, c->h, got[0],
                got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                sabotage ? " (ICO_RD_MASK_SPEC=sabotage)" : "");
    }
    stateNote();
    return s_ms.test == 1;
}
