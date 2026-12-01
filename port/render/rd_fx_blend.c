/* rd_fx_blend.c: a sprite that blends over its destination read from the
 * snapshot drawn by its own entry, fx_blend_ps (rd_fx_blend.h says what and
 * why; docs/port/RENDER_PERF.md, "Blended sprites by their own entry").
 *
 *   rd__fx_blend_why     the gate, pure: the DrawCB's first word against
 *                         the module's constants and the key's form
 *   rd__fx_blend_pipe    rd_replay.c doBlurSpriteDraw: the pipeline to
 *                         draw with, counted per replay, run and 10 s block
 *   rd__fx_blend_selftest  the two modules compared byte for byte on the
 *                         device (the file's end)
 *
 * The module is made here (rd__fx_blend_init, from rd__lamps_init after
 * rd__gpu_init) into g_rd.fs[RD_FS_FX_BLEND], an entry past the name table's
 * count (rd_internal.h RD_FS_SLOTS), as rd_fx_plain.c's, on every backend
 * whose shader table holds it and fx_sprite_ps. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fx_blend.h"
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_FX_BLEND_WHY_COUNT] = {
    [RD_FX_BLEND_WHY_NONE] = "drawn by fx_blend_ps",
    [RD_FX_BLEND_WHY_OFF] = "off (ICO_RD_FX_BLEND=0, the build's RD_FX_BLEND_DEFAULT 0, the "
                            "bench's variant or the loss ladder)",
    [RD_FX_BLEND_WHY_MODULE] = "no fx_blend_ps module in the shader table",
    [RD_FX_BLEND_WHY_TEST] = "its self-test has not passed",
    [RD_FX_BLEND_WHY_KEY] = "not fx_sprite_ps's key (another entry, a format, the local read, "
                            "a multisampled pass)",
    [RD_FX_BLEND_WHY_FLAGS] =
        "not blended with the destination read, or under DATE or the fades fold",
    [RD_FX_BLEND_WHY_PIPE] = "its pipeline not made",
};

const char *rd__fx_blend_why_text(int why)
{
    return why >= 0 && why < RD_FX_BLEND_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;   /* rd__fx_blend_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint32_t replay; /* g_rd.replayCounter of rTaken, rSeen */
    uint32_t rTaken, rSeen;
    uint64_t taken, seen;
    int lastWhy;
    bool said[RD_FX_BLEND_WHY_COUNT], firstSaid;
    char stateSaid[448];
} s_xb = {.env = -1};

static struct {
    uint64_t taken, seen, why[RD_FX_BLEND_WHY_COUNT];
} s_blk;

static int s_xbForce = -1; /* the bench's variant, kept apart from s_xb (init clears it) */

int rd__fx_blend_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_FX_BLEND"); /* the tests only: no config key */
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
    if (s_xb.lost > 0) {
        return false;
    }
    if (s_xbForce >= 0) {
        return s_xbForce == 1;
    }
    return s_xb.env >= 1 || (s_xb.env < 0 && RD_FX_BLEND_DEFAULT);
}

static void stateNote(void);

void rd__fx_blend_force(int v)
{
    s_xbForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

int rd__fx_blend_why(const IcoDrawCB *cb, const RdPipeKeyInt *key)
{
    if (key->fs != RD_FS_FX_SPRITE || key->colorFmt != (uint8_t)RHI_FMT_RGBA8_UNORM ||
        key->dst != 0u || key->gs.msaa > 1u) {
        return RD_FX_BLEND_WHY_KEY;
    }
    if ((cb->mode[0] & ~RD_FX_BLEND_FREE) != RD_FX_BLEND_FIXED) {
        return RD_FX_BLEND_WHY_FLAGS;
    }
    return RD_FX_BLEND_WHY_NONE;
}

RdPipeKeyInt rd__fx_blend_twin(const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    t.fs = RD_FS_FX_BLEND;
    return t;
}

uint32_t rd__fx_blend_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!g_rd.fs[RD_FS_FX_BLEND].id || !g_rd.fs[RD_FS_FX_SPRITE].id || !wanted()) {
        return n;
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        /* the blur family's keys without a hardware blend and without the
         * local read (rd_pipeline.c rd__enumerate_reachable_blur): a blended
         * staticBlur sprite blends in the shader over its destination read
         * from the snapshot (FXF_DST) under the same key */
        if (out[i].fs == RD_FS_FX_SPRITE && out[i].gs.blend == RD_BLEND_COUNT && out[i].dst == 0u) {
            const RdPipeKeyInt t = rd__fx_blend_twin(&out[i]);
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

bool rd__fx_blend_on(void)
{
    return g_rd.fs[RD_FS_FX_BLEND].id && wanted() && s_xb.test == 1;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

RhiPipeline rd__fx_blend_pipe(const IcoDrawCB *cb, const RdPipeKeyInt *key, RhiPipeline general,
                              RdPipeKeyInt *spec, const RdPipeKeyInt **use)
{
    if (*use != key) {
        return general; /* another entry took it (rd_reduce_spec.c, rd_mblur_spec.c,
                           rd_mblur_forms.c, rd_fx_plain.c) */
    }
    if (s_xb.replay != g_rd.replayCounter) {
        s_xb.replay = g_rd.replayCounter;
        s_xb.rTaken = s_xb.rSeen = 0;
    }
    s_xb.rSeen++;
    s_xb.seen++;
    blkAdd(&s_blk.seen, 1);
    int why = RD_FX_BLEND_WHY_NONE;
    if (!wanted()) {
        why = RD_FX_BLEND_WHY_OFF;
    } else if (!g_rd.fs[RD_FS_FX_BLEND].id) {
        why = RD_FX_BLEND_WHY_MODULE;
    } else if (s_xb.test != 1) {
        why = RD_FX_BLEND_WHY_TEST;
    } else if (g_rd.passSamples > 1) {
        why = RD_FX_BLEND_WHY_KEY; /* rd__get_pipeline would turn it multisampled */
    } else {
        why = rd__fx_blend_why(cb, key);
    }
    if (why == RD_FX_BLEND_WHY_NONE) {
        *spec = rd__fx_blend_twin(key);
        const RhiPipeline p = rd__get_pipeline(spec);
        if (p.id) {
            *use = spec;
            s_xb.rTaken++;
            s_xb.taken++;
            blkAdd(&s_blk.taken, 1);
            if (!s_xb.firstSaid) {
                s_xb.firstSaid = true;
                rd__log("blend: a blended sprite drawn by fx_blend_ps, frame %u (flags 0x%X, alpha "
                        "%u, ALPHA register 0x%X; reported once)",
                        g_rd.replayCounter, cb->mode[0], cb->col[3], cb->blend[0]);
            }
            return p;
        }
        why = RD_FX_BLEND_WHY_PIPE;
    }
    s_xb.lastWhy = why;
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_FX_BLEND_WHY_OFF && !s_xb.said[why]) {
        s_xb.said[why] = true;
        rd__log(
            "blend: a blended sprite kept fx_sprite_ps: %s (frame %u, flags 0x%X; reported once "
            "for this reason)",
            kWhy[why], g_rd.replayCounter, cb->mode[0]);
    }
    return general;
}

static void stateNote(void)
{
    char line[sizeof(s_xb.stateSaid)];
    char lostWords[192];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
             "settings",
             s_xb.lost, s_xb.lost == 1 ? "" : "s", s_xb.lost);
    const char *how = s_xb.lost > 0    ? lostWords
                      : s_xbForce == 0 ? "the bench's variant: off"
                      : s_xbForce == 1 ? "the bench's variant: on"
                      : s_xb.env == 0  ? "ICO_RD_FX_BLEND=0"
                      : s_xb.env == 1  ? "ICO_RD_FX_BLEND=1"
                      : s_xb.env == 2
                          ? "ICO_RD_FX_BLEND=sabotage"
                          : (RD_FX_BLEND_DEFAULT ? "the build's default" : "RD_FX_BLEND_DEFAULT 0");
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!g_rd.fs[RD_FS_FX_BLEND].id) {
        snprintf(line, sizeof(line), "off (%s): %s", how,
                 !g_rd.hasDevice ? "no device"
                                 : "no fx_blend_ps or fx_sprite_ps module in the shader table; "
                                   "fx_sprite_ps draws them");
    } else if (s_xb.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_xb.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_xb.words[0] ? s_xb.words : "not run yet");
    }
    if (strcmp(line, s_xb.stateSaid) != 0) {
        snprintf(s_xb.stateSaid, sizeof(s_xb.stateSaid), "%s", line);
        rd__log("blend: the blended sprites by their own entry (fx_blend_ps, fx_sprite_ps with the "
                "blend and the destination read held on, without the unblended paths, DATE and the "
                "fades fold): %s",
                line);
    }
}

void rd__fx_blend_init(void)
{
    rd__fx_blend_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_xb, 0, sizeof(s_xb));
    s_xb.env = rd__fx_blend_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_xb.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_xb.lost = s_xb.lost > 0 ? s_xb.lost : 0;
    /* every backend whose table holds the module and fx_sprite_ps (each
     * behind its own self-test) */
    if (g_rd.hasDevice && wanted() && g_rd.fs[RD_FS_FX_SPRITE].id &&
        ico_find_shader(RD_FX_BLEND_NAME)) {
        g_rd.fs[RD_FS_FX_BLEND] = rd__make_shader(RD_FX_BLEND_NAME);
    }
    stateNote();
}

void rd__fx_blend_shutdown(void)
{
    if (g_rd.fs[RD_FS_FX_BLEND].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FX_BLEND]);
    }
    g_rd.fs[RD_FS_FX_BLEND] = (RhiShader){0};
}

int rd__fx_blend_test_state(const char **words)
{
    if (words) {
        *words = s_xb.words[0] ? s_xb.words : "not run";
    }
    return s_xb.test;
}

void rd__fx_blend_counts(uint64_t *taken, uint64_t *seen, int *lastWhy)
{
    *taken = s_xb.taken;
    *seen = s_xb.seen;
    *lastWhy = s_xb.lastWhy;
}

void rd__fx_blend_replay(uint32_t *taken, uint32_t *seen)
{
    const bool now = s_xb.replay == g_rd.replayCounter;
    *taken = now ? s_xb.rTaken : 0u;
    *seen = now ? s_xb.rSeen : 0u;
}

void rd__fx_blend_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_FX_BLEND_WHY_COUNT];
    for (int i = 0; i < RD_FX_BLEND_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[768] = "";
    size_t at = 0;
    for (int i = 1; i < RD_FX_BLEND_WHY_COUNT; i++) {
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
        "window: blend: %llu blended sprites by fx_blend_ps of %llu, %llu kept on fx_sprite_ps%s%s\n",
        (unsigned long long)taken, (unsigned long long)seen,
        (unsigned long long)(seen > taken ? seen - taken : 0u), why, at ? ")" : "");
}

/* ------------------------------------------------------------ the self-test
 * Five forms of a blended staticBlur sprite drawn both ways (fx_sprite_ps
 * and fx_blend_ps, each through its own pipeline of the start-up set's key
 * at Z ALWAYS without a depth) from a random RGBA8 source over a random
 * RGBA8 destination, the destination read from a snapshot texture holding
 * the destination's own bytes (as the swap or the copy leaves it), read back
 * and compared byte for byte.  The sprite covers the destination's GS frame
 * and reads twice its size of the source's GS frame.  Each band a DrawCB
 * form, every one with ABE and DST:
 *   0  the aura's paste drawn whole: TCC, the GS bilinear, the B-spline
 *      above 1x (steps under half a texel), MODULATE by (64, 64, 64, 128),
 *      (Cs - Cd) As + Cd, COLCLAMP
 *   1  the aura's AURA_WORK into WORK0: TCC, the area box above 1x, Cs As +
 *      Cd
 *   2  the glow's WORK0 add: untextured, Cs FIX + Cd at FIX 0x30, FBA
 *   3  PABE with (Cs - Cd) As + Cd, the alpha test GREATER 50 (AFAIL KEEP:
 *      discard) and a TEXA word, the GS bilinear at the source's scale
 *   4  (Cs - Cd) Ad + Cd without COLCLAMP (the wrap), DECAL nearest
 *      clamped, the alpha test GREATER 0x40 with AFAIL RGB_ONLY (the
 *      destination's alpha kept)
 * The cases: p4xl (the target at the Pixel 4 XL's 3.75 x 3.214, SCENE's
 * scale, as the paste's), 2x, and 1x (a work buffer at scale 1 reading a
 * 2x source, as AURA_WORK into WORK0).  The sabotage (ICO_RD_FX_BLEND=
 * sabotage): the twin's band 0 with another RGBAQ, so it must refuse. */
#define XB_BANDS 5u

static uint8_t xbLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

typedef struct XbCase {
    const char *name;
    uint32_t gsW, gsH; /* the target's GS frame */
    uint32_t w, h;     /* its texels */
    float tx, ty;      /* its scale */
    float sx, sy;      /* the source's scale: its GS frame 2 gsW x 2 gsH */
    uint32_t sw, sh;   /* its texels */
} XbCase;

static void xbCb(IcoDrawCB *cb, uint32_t b, const XbCase *c, bool sabotage)
{
    static const struct {
        uint32_t flags;
        uint8_t rgba[4];
        uint32_t texa, test, aref;
        RdBlend blend;
        uint8_t fix, colclamp;
        uint32_t steps; /* the above-1x steps word, 0: none */
    } kBand[XB_BANDS] = {
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_ABOVE1X,
         {64, 64, 64, 128},
         0u,
         0u,
         0u,
         RD_BLEND_LERP_AS,
         0u,
         1u,
         12u * 4096u + 12u},
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_ABOVE1X,
         {128, 128, 128, 128},
         0u,
         0u,
         0u,
         RD_BLEND_CS_AS_ADD_CD,
         0u,
         1u,
         240u * 4096u + 206u},
        {RD_FXF_FBA, {12, 34, 56, 77}, 0u, 0u, 0u, RD_BLEND_CS_FIX_ADD_CD, 0x30u, 1u, 0u},
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_PABE,
         {64, 64, 64, 200},
         0x81u,
         (uint32_t)RD_ATST_GREATER | (1u << 8),
         50u,
         RD_BLEND_LERP_AS,
         0u,
         1u,
         0u},
        {RD_FXF_TEXTURED | (1u << RD_FXF_TFX_SHIFT) | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T,
         {200, 30, 90, 70},
         0u,
         (uint32_t)RD_ATST_GREATER | (1u << 8) | ((uint32_t)RD_AFAIL_RGB_ONLY << 16),
         0x40u,
         RD_BLEND_LERP_AD,
         0u,
         0u,
         0u},
    };

    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (c->gsW >> 1)), oy = (int32_t)(2048u - (c->gsH >> 1));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kBand[b].rgba[k];
    }
    if (sabotage && b == 0) {
        cb->col[0] = 127u; /* another RGBAQ: MODULATE changes the colour */
    }
    cb->mode[0] = kBand[b].flags | RD_FX_BLEND_FIXED;
    cb->mode[1] = kBand[b].texa; /* TEXFMT RGBA32 */
    cb->mode[2] = kBand[b].test;
    cb->mode[3] = kBand[b].aref;
    cb->blend[0] = rd__alpha_register(kBand[b].blend);
    cb->blend[1] = kBand[b].fix;
    cb->blend[2] = kBand[b].colclamp;
    cb->param[0] = (float)(16 * ox);
    cb->param[1] = (float)(16 * oy);
    cb->param[2] = (float)(16 * ox + 16 * (int32_t)c->gsW);
    cb->param[3] = (float)(16 * oy + 16 * (int32_t)c->gsH);
    cb->uvRect[0] = 8.0f;
    cb->uvRect[1] = 8.0f;
    cb->uvRect[2] = 8.0f + 32.0f * (float)c->gsW;
    cb->uvRect[3] = 8.0f + 32.0f * (float)c->gsH;
    cb->tex[0] = 1024.0f; /* TEX0's size, the source's GS frame within it */
    cb->tex[1] = 512.0f;
    cb->tex[2] = (float)c->sw;
    cb->tex[3] = (float)c->sh;
    cb->scale[0] = c->sx;
    cb->scale[1] = c->sy;
    cb->scale[3] = (float)kBand[b].steps;
    rd__replay_blur_aux1(cb);
}

/* the start-up set's fx_sprite_ps key without a hardware blend at Z ALWAYS
 * without the Z write (rd_pipeline.c rd__enumerate_reachable_blur) */
static RdPipeKeyInt xbGeneralKey(void)
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    return rd__blur_key(&s, RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, NULL, 0);
}

static RhiBinding xbTex(uint32_t slot, RhiTexture t)
{
    RhiBinding b;
    memset(&b, 0, sizeof(b));
    b.slot = slot;
    b.type = RHI_BIND_SAMPLED_TEXTURE;
    b.texture = t;
    b.aspect = RHI_ASPECT_COLOR;
    return b;
}

static bool xbRun(const XbCase *c, bool sabotage, const char **why, int *bad, uint8_t got[4],
                  uint8_t want[4], uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (c->w * 4u + a - 1u) / a * a, sPitch = (c->sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * c->h, sBytes = (uint64_t)sPitch * c->sh;
    RhiTexture src = rhi_create_texture(
        &(RhiTextureDesc){c->sw, c->sh, 1, fmt, usage, "rd fx blend test source", 0});
    RhiTexture snap = rhi_create_texture(
        &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd fx blend test snapshot", 0});
    RhiTexture dst[2];
    for (int k = 0; k < 2; k++) {
        dst[k] =
            rhi_create_texture(&(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd fx blend test", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd fx blend test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[2] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize)};
    *why = NULL;
    *bad = -1;
    const RdPipeKeyInt kg = xbGeneralKey(), ks = rd__fx_blend_twin(&kg);
    const RhiPipeline pipe[2] = {rd__get_pipeline(&kg), rd__get_pipeline(&ks)};
    if (!src.id || !snap.id || !dst[0].id || !dst[1].id || !m || !back[0] || !back[1]) {
        *why = "no memory for its textures";
    } else if (!pipe[0].id || !pipe[1].id) {
        *why = "its pipelines missing";
    } else {
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * dPitch + x] = xbLevel(y * c->w * 4u + x, 9u);
            }
        }
        for (uint32_t y = 0; y < c->sh; y++) {
            for (uint32_t x = 0; x < c->sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = xbLevel(y * c->sw * 4u + x, 10u);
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
            RhiState ss = RHI_STATE_UNDEFINED, ps = RHI_STATE_UNDEFINED;
            RhiState ds[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, dBytes, sPitch, src, 0,
                                           (RhiRect){0, 0, c->sw, c->sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            /* the snapshot: the destination's own bytes */
            rd__transition(cl, snap, &ps, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, snap, 0, (RhiRect){0, 0, c->w, c->h});
            rd__transition(cl, snap, &ps, RHI_STATE_SHADER_READ);
            const RdUniform frame = rd__frame_group_ex(
                c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)), (float)(2048u - (c->gsH >> 1)),
                1.0f / 16777216.0f, 1.0f, c->tx, c->ty);
            const RhiViewport vp = {0.0f, 0.0f, (float)c->w, (float)c->h, 0.0f, 1.0f};
            RhiBinding bd[3];
            bd[0] = xbTex(1, src);
            memset(&bd[1], 0, sizeof(bd[1]));
            bd[1].slot = 1;
            bd[1].type = RHI_BIND_SAMPLER;
            bd[1].sampler =
                rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
            bd[2] = xbTex(2, snap); /* the destination read */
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
                for (uint32_t b = 0; !*why && b < XB_BANDS; b++) {
                    const uint32_t y0 = c->h * b / XB_BANDS, y1 = c->h * (b + 1u) / XB_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    IcoDrawCB cb;
                    xbCb(&cb, b, c, sabotage && k == 1);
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
    if (snap.id) {
        rhi_destroy_texture(snap);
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

bool rd__fx_blend_selftest(void)
{
    s_xb.test = 0;
    s_xb.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !g_rd.fs[RD_FS_FX_BLEND].id ||
        !g_rd.fs[RD_FS_FX_SPRITE].id || !wanted()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    s_xb.test = 2;
    /* the target's GS frame 96 x 56; the source's twice it at its scale */
    static const XbCase cases[3] = {
        {"p4xl", 96, 56, 360, 180, 3.75f, 180.0f / 56.0f, 1.0f, 1.0f, 192, 112},
        {"2x", 96, 56, 192, 112, 2.0f, 2.0f, 2.0f, 2.0f, 384, 224},
        {"1x", 96, 56, 96, 56, 1.0f, 1.0f, 2.0f, 2.0f, 384, 224},
    };
    const RdPipeKeyInt kg = xbGeneralKey();
    for (uint32_t b = 0; b < XB_BANDS; b++) {
        IcoDrawCB cb;
        xbCb(&cb, b, &cases[1], false);
        if (rd__fx_blend_why(&cb, &kg) != RD_FX_BLEND_WHY_NONE) {
            snprintf(s_xb.words, sizeof(s_xb.words), "not run: band %u refused by the gate", b);
            stateNote();
            return false;
        }
    }
    const bool sabotage = s_xb.env == 2;
    uint64_t texels = 0;
    const char *why = NULL;
    int bad = -1;
    uint32_t badCase = 0;
    uint8_t got[4] = {0}, want[4] = {0};
    for (uint32_t i = 0; i < 3u && !why && bad < 0; i++) {
        badCase = i;
        (void)xbRun(&cases[i], sabotage, &why, &bad, got, want, &texels);
    }
    /* no brackets in the words: the tests read them up to the next ')' */
    if (!why && bad < 0) {
        s_xb.test = 1;
        snprintf(s_xb.words, sizeof(s_xb.words),
                 "passed: %llu texels the same at 3.75x3.214, 2x and 1x, five blended forms each",
                 (unsigned long long)texels);
        rd__log("blend: the blended sprites by their own entry (fx_blend_ps; self-test: %llu "
                "texels the same, the aura's paste's B-spline, the area box, untextured, PABE "
                "with the alpha test, the Ad lerp with RGB_ONLY): the same bytes",
                (unsigned long long)texels);
    } else if (why) {
        snprintf(s_xb.words, sizeof(s_xb.words), "not run: %s, case %s", why, cases[badCase].name);
        rd__log("blend: self-test not run (%s, case %s): fx_sprite_ps draws them", why,
                cases[badCase].name);
    } else {
        const XbCase *c = &cases[badCase];
        snprintf(s_xb.words, sizeof(s_xb.words), "failed at texel %d of case %s", bad, c->name);
        rd__log("blend: self-test failed at texel %d (%u, %u) of case %s (%ux%u): "
                "%02X%02X%02X%02X for %02X%02X%02X%02X%s: fx_sprite_ps draws them",
                bad, (uint32_t)bad % c->w, (uint32_t)bad / c->w, c->name, c->w, c->h, got[0],
                got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                sabotage ? " (ICO_RD_FX_BLEND=sabotage)" : "");
    }
    stateNote();
    return s_xb.test == 1;
}
