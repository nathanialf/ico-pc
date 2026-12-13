/* rd_mblur_spec.c: the motion blur drawn by its own entry, fx_mblur_ps
 * (rd_mblur_spec.h says what and why; docs/port/RENDER_POST.md, "The motion
 * blur by its own entry").
 *
 *   rd__mblur_spec_why   the gate, pure: the DrawCB words fx_mblur_ps holds
 *                        as constants and the key
 *   rd__mblur_spec_pipe  rd_replay.c doBlurSpriteDraw's motion blur: the
 *                        pipeline to draw with, counted per replay, run and
 *                        10 s block
 *   rd__mblur_spec_selftest  the two modules compared byte for byte on the
 *                        device (the file's end)
 *
 * The module is made here (rd__mblur_spec_init, from rd__lamps_init after
 * rd__gpu_init) into g_rd.fs[RD_FS_FX_MBLUR], an entry past the name
 * table's count (rd_internal.h RD_FS_SLOTS), as rd_reduce_spec.c's. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_mblur_spec.h"
#include "rd_check_record.h" /* the self-test's verdict kept between starts */
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_MBLUR_SPEC_WHY_COUNT] = {
    [RD_MBLUR_SPEC_WHY_NONE] = "drawn by fx_mblur_ps",
    [RD_MBLUR_SPEC_WHY_OFF] = "off (ICO_RD_MBLUR_SPEC=0, the build's RD_MBLUR_SPEC_DEFAULT 0, the "
                              "bench's variant or the loss ladder)",
    [RD_MBLUR_SPEC_WHY_MODULE] = "no fx_mblur_ps module in the shader table",
    [RD_MBLUR_SPEC_WHY_TEST] = "its self-test has not passed",
    [RD_MBLUR_SPEC_WHY_KEY] = "not fx_sprite_ps's plain key (the UINT twin, a depth, a colour "
                              "mask, another format, a multisampled pass)",
    [RD_MBLUR_SPEC_WHY_FLAGS] = "a flag fx_mblur_ps holds otherwise (above 1x, the fades fold, "
                                "DATE, no blend or no destination read, untextured)",
    [RD_MBLUR_SPEC_WHY_ATEST] = "an alpha test",
    [RD_MBLUR_SPEC_WHY_PIPE] = "its pipeline not made",
};

const char *rd__mblur_spec_why_text(int why)
{
    return why >= 0 && why < RD_MBLUR_SPEC_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;   /* rd__mblur_spec_env, read at init */
    long lost; /* ICO_LOSS_ROW: the lost starts in a row before this one */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint32_t replay; /* g_rd.replayCounter of rTaken, rSeen */
    uint32_t rTaken, rSeen;
    uint64_t taken, seen; /* since rd_init */
    int lastWhy;
    bool said[RD_MBLUR_SPEC_WHY_COUNT], firstSaid;
    char stateSaid[480];
} s_ms = {.env = -1};

/* the 10 s block's counts (__atomic: the render thread adds, the window's
 * line takes) */
static struct {
    uint64_t taken, seen, why[RD_MBLUR_SPEC_WHY_COUNT];
} s_blk;

int rd__mblur_spec_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_MBLUR_SPEC"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

/* the bench's variant (rd__mblur_spec_force): -1 none, 0, 1; kept apart
 * from s_ms, which each renderer's init clears */
static int s_msForce = -1;

static bool wanted(void)
{
    if (s_ms.lost > 0) {
        return false;
    }
    if (s_msForce >= 0) {
        return s_msForce == 1;
    }
    return s_ms.env >= 1 || (s_ms.env < 0 && RD_MBLUR_SPEC_DEFAULT);
}

static void stateNote(void);

void rd__mblur_spec_force(int v)
{
    s_msForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

RdPipeKeyInt rd__mblur_spec_general_key(void)
{
    /* the key doBlurSpriteDraw makes for MotionBlur's state (TEST 0x3000C:
     * Z ALWAYS; ZMSK on: no Z write, so no depth bound; FRAME's mask 0): the
     * colour mask whole, RGBA8 (rd_pipeline.c rd__blur_key) */
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    return rd__blur_key(&s, RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, NULL, 0);
}

RdPipeKeyInt rd__mblur_spec_key(void)
{
    RdPipeKeyInt k = rd__mblur_spec_general_key();
    k.fs = RD_FS_FX_MBLUR;
    return k;
}

int rd__mblur_spec_why(const IcoDrawCB *cb, const RdPipeKeyInt *key)
{
    const RdPipeKeyInt start = rd__mblur_spec_general_key();
    if (key->fs != RD_FS_FX_SPRITE || memcmp(key, &start, sizeof(*key)) != 0) {
        return RD_MBLUR_SPEC_WHY_KEY;
    }
    const uint32_t fl = cb->mode[0];
    if ((fl & ~(uint32_t)RD_MBLUR_SPEC_FREE) != RD_MBLUR_SPEC_FIXED) {
        return RD_MBLUR_SPEC_WHY_FLAGS;
    }
    if (((cb->mode[2] >> 8) & 1u) != 0u) {
        return RD_MBLUR_SPEC_WHY_ATEST;
    }
    return RD_MBLUR_SPEC_WHY_NONE;
}

static RhiShader module(void)
{
    return g_rd.fs[RD_FS_FX_MBLUR];
}

uint32_t rd__mblur_spec_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!module().id || !g_rd.fs[RD_FS_FX_SPRITE].id || !wanted()) {
        return n;
    }
    const RdPipeKeyInt k = rd__mblur_spec_key();
    return rd__add_pipe_key(out, max, n, &k);
}

bool rd__mblur_spec_on(void)
{
    return module().id && wanted() && s_ms.test == 1;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

RhiPipeline rd__mblur_spec_pipe(IcoDrawCB *cb, uint8_t post, const RdPipeKeyInt *key,
                                RhiPipeline general, RdPipeKeyInt *spec, const RdPipeKeyInt **use)
{
    if (post != RD_POST_MOTION_BLUR || *use != key) {
        return general; /* not the motion blur, or another entry took it: not counted */
    }
    if (s_ms.replay != g_rd.replayCounter) {
        s_ms.replay = g_rd.replayCounter;
        s_ms.rTaken = s_ms.rSeen = 0;
    }
    s_ms.rSeen++;
    s_ms.seen++;
    blkAdd(&s_blk.seen, 1);
    int why = RD_MBLUR_SPEC_WHY_NONE;
    if (!wanted()) {
        why = RD_MBLUR_SPEC_WHY_OFF;
    } else if (!module().id) {
        why = RD_MBLUR_SPEC_WHY_MODULE;
    } else if (s_ms.test != 1) {
        why = RD_MBLUR_SPEC_WHY_TEST;
    } else if (g_rd.passSamples > 1) {
        why = RD_MBLUR_SPEC_WHY_KEY; /* rd__get_pipeline would turn it multisampled */
    } else {
        why = rd__mblur_spec_why(cb, key);
    }
    if (why == RD_MBLUR_SPEC_WHY_NONE) {
        *spec = *key;
        spec->fs = RD_FS_FX_MBLUR;
        const RhiPipeline p = rd__get_pipeline(spec);
        if (p.id) {
            *use = spec;
            s_ms.rTaken++;
            s_ms.taken++;
            blkAdd(&s_blk.taken, 1);
            if (!s_ms.firstSaid) {
                s_ms.firstSaid = true;
                rd__log("mblur: the motion blur drawn by fx_mblur_ps, frame %u (flags 0x%X, TEXA "
                        "word 0x%X, FIX %u; reported once)",
                        g_rd.replayCounter, cb->mode[0], cb->mode[1], cb->blend[1]);
            }
            return p;
        }
        why = RD_MBLUR_SPEC_WHY_PIPE;
    }
    s_ms.lastWhy = why;
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_MBLUR_SPEC_WHY_OFF && !s_ms.said[why]) {
        s_ms.said[why] = true;
        rd__log("mblur: a motion blur kept fx_sprite_ps: %s (frame %u, flags 0x%X, TEXA word "
                "0x%X; reported once for this reason)",
                kWhy[why], g_rd.replayCounter, cb->mode[0], cb->mode[1]);
    }
    return general;
}

/* the state's line, when it changes */
static void stateNote(void)
{
    char line[sizeof(s_ms.stateSaid)];
    char lostWords[192];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
             "settings",
             s_ms.lost, s_ms.lost == 1 ? "" : "s", s_ms.lost);
    const char *how = s_ms.lost > 0    ? lostWords
                      : s_msForce == 0 ? "the bench's variant: off"
                      : s_msForce == 1 ? "the bench's variant: on"
                      : s_ms.env == 0  ? "ICO_RD_MBLUR_SPEC=0"
                      : s_ms.env == 1  ? "ICO_RD_MBLUR_SPEC=1"
                      : s_ms.env == 2  ? "ICO_RD_MBLUR_SPEC=sabotage"
                                       : (RD_MBLUR_SPEC_DEFAULT ? "the build's default"
                                                                : "RD_MBLUR_SPEC_DEFAULT 0");
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!module().id) {
        snprintf(line, sizeof(line), "off (%s): %s", how,
                 !g_rd.hasDevice ? "no device"
                                 : "no fx_mblur_ps module in the shader table; fx_sprite_ps "
                                   "draws the motion blur");
    } else if (s_ms.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_ms.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_ms.words[0] ? s_ms.words : "not run yet");
    }
    if (strcmp(line, s_ms.stateSaid) != 0) {
        snprintf(s_ms.stateSaid, sizeof(s_ms.stateSaid), "%s", line);
        rd__log("mblur: the motion blur by its own entry (fx_mblur_ps, fx_sprite_ps without the "
                "above-1x kernel, the fades fold, DATE and the alpha test): %s",
                line);
    }
}

void rd__mblur_spec_init(void)
{
    rd__mblur_spec_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_ms, 0, sizeof(s_ms));
    s_ms.env = rd__mblur_spec_env(NULL);
    /* the loss ladder (port/rhi/rhi_tile_rule.h: a start after a lost one
     * draws with every attempt off; the platform's count, nothing written) */
    const char *row = getenv("ICO_LOSS_ROW");
    s_ms.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_ms.lost = s_ms.lost > 0 ? s_ms.lost : 0;
    /* every backend whose shader table holds the module (the self-test
     * decides); no hardware blending in it, so no _nodual twin */
    if (g_rd.hasDevice && wanted() && g_rd.fs[RD_FS_FX_SPRITE].id &&
        ico_find_shader(RD_MBLUR_SPEC_NAME)) {
        g_rd.fs[RD_FS_FX_MBLUR] = rd__make_shader(RD_MBLUR_SPEC_NAME);
    }
    stateNote();
}

void rd__mblur_spec_shutdown(void)
{
    if (g_rd.fs[RD_FS_FX_MBLUR].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FX_MBLUR]);
    }
    g_rd.fs[RD_FS_FX_MBLUR] = (RhiShader){0};
}

int rd__mblur_spec_test_state(const char **words)
{
    if (words) {
        *words = s_ms.words[0] ? s_ms.words : "not run";
    }
    return s_ms.test;
}

void rd__mblur_spec_counts(uint64_t *taken, uint64_t *seen, int *lastWhy)
{
    *taken = s_ms.taken;
    *seen = s_ms.seen;
    *lastWhy = s_ms.lastWhy;
}

void rd__mblur_spec_replay(uint32_t *taken, uint32_t *seen)
{
    const bool now = s_ms.replay == g_rd.replayCounter;
    *taken = now ? s_ms.rTaken : 0u;
    *seen = now ? s_ms.rSeen : 0u;
}

void rd__mblur_spec_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_MBLUR_SPEC_WHY_COUNT];
    for (int i = 0; i < RD_MBLUR_SPEC_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[768] = "";
    size_t at = 0;
    for (int i = 1; i < RD_MBLUR_SPEC_WHY_COUNT; i++) {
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
            "window: mblur: %llu motion blurs by fx_mblur_ps of %llu, %llu kept on "
            "fx_sprite_ps%s%s\n",
            (unsigned long long)taken, (unsigned long long)seen, (unsigned long long)(seen - taken),
            why, at ? ")" : "");
}

/* ------------------------------------------------------------ the self-test
 * Motion blurs drawn both ways (fx_sprite_ps and fx_mblur_ps, each through
 * its own pipeline of the start-up set's key) from a random RGBA8 source of
 * DISPLAY's shape (the frame's GS width by half its height) over a random
 * destination, the destination read from a copy of it (t2, as the
 * snapshot), read back and compared byte for byte.  The sprite's rect and
 * UVs are MotionBlur's (corners a quarter pixel before pixel 0, U and V
 * from a quarter texel, V over half the rows: two target rows a source
 * row).  Each case draws five bands of rows, each a DrawCB form the gate
 * takes, so every run-time word fx_mblur_ps reads changes between the
 * bands: the motion blur itself (MODULATE, TCC, LINEAR, CLAMP, PSMCT24
 * under TEXA 0x80, LERP FIX 0x40); nearest with DECAL, REPEAT and FBA, the
 * add Cs FIX + Cd; HIGHLIGHT with RGBA32, LERP As and COLCLAMP 0 (the
 * wrap); HIGHLIGHT2 with PABE and the subtract Cd - Cs As; MODULATE with
 * TEXA's AEM form and FIX 0x7F.  The cases:
 *   own    SCENE's own size, GS size and scale with DISPLAY's (when both
 *          are made)
 *   1x     a 96 x 56 GS frame at scale 1, DISPLAY half its rows
 *   p4xl   the Pixel 4 XL's 3042 x 1440 at 3.728 x 3.214, DISPLAY's rows
 *          at full height (twice the scale down)
 *   2x     a 2x target, DISPLAY at its scale */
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
    uint32_t w, h;     /* the target's texels */
    uint32_t gsW, gsH; /* its GS frame */
    float sx, sy;      /* the target's texels per GS pixel */
    uint32_t sw, sh;   /* the source's texels (GS gsW x gsH / 2) */
    float ssx, ssy;    /* the source's texels per GS texel */
} MsCase;

/* the DrawCB of band b (sabotage: fx_mblur_ps's draw given another FIX) */
static void msCb(IcoDrawCB *cb, uint32_t b, const MsCase *c, bool sabotage)
{
    static const struct {
        uint32_t flags;
        uint8_t rgba[4];
        uint32_t texa; /* the TEXA mode | TEXFMT << 8 */
        uint32_t blend, fix, colclamp;
    } kBand[MS_BANDS] = {
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T |
             RD_FXF_ABE | RD_FXF_DST,
         {128, 128, 128, 128},
         1u << 8,
         RD_BLEND_LERP_FIX,
         0x40,
         1},
        {RD_FXF_TEXTURED | (1u << RD_FXF_TFX_SHIFT) | RD_FXF_FBA | RD_FXF_ABE | RD_FXF_DST,
         {150, 90, 200, 77},
         1u << 8,
         RD_BLEND_CS_FIX_ADD_CD,
         0x30,
         1},
        {RD_FXF_TEXTURED | (2u << RD_FXF_TFX_SHIFT) | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_T |
             RD_FXF_ABE | RD_FXF_DST,
         {64, 64, 64, 200},
         0u,
         RD_BLEND_LERP_AS,
         0,
         0},
        {RD_FXF_TEXTURED | (3u << RD_FXF_TFX_SHIFT) | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_PABE |
             RD_FXF_ABE | RD_FXF_DST,
         {100, 180, 40, 90},
         0u,
         RD_BLEND_CD_SUB_CS_AS,
         0,
         1},
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_ABE | RD_FXF_DST,
         {128, 100, 128, 128},
         1u | (1u << 8),
         RD_BLEND_LERP_FIX,
         0x7F,
         1},
    };

    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (c->gsW >> 1)), oy = (int32_t)(2048u - (c->gsH >> 1));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kBand[b].rgba[k];
    }
    cb->mode[0] = kBand[b].flags;
    cb->mode[1] = kBand[b].texa;
    cb->mode[2] = 3u | (1u << 16); /* an ATST and AFAIL word with ATE off: ignored */
    cb->mode[3] = 50u;
    cb->blend[0] = rd__alpha_register(kBand[b].blend);
    cb->blend[1] = kBand[b].fix + (sabotage && b == 0 ? 1u : 0u);
    cb->blend[2] = kBand[b].colclamp;
    cb->blend[3] = 0u;
    /* MotionBlur's sprite: corners a quarter pixel before pixel 0, the
     * source's UVs from a quarter texel, its rows half the target's */
    cb->param[0] = (float)(16 * ox - 4);
    cb->param[1] = (float)(16 * oy - 4);
    cb->param[2] = (float)(16 * ox - 4 + 16 * (int32_t)c->gsW);
    cb->param[3] = (float)(16 * oy - 4 + 16 * (int32_t)c->gsH);
    cb->uvRect[0] = 4.0f;
    cb->uvRect[1] = 4.0f;
    cb->uvRect[2] = 4.0f + 16.0f * (float)c->gsW;
    cb->uvRect[3] = 4.0f + 16.0f * (float)(c->gsH / 2u);
    cb->tex[0] = 512.0f; /* TEX0 512 x 512 (SB_TEX0_W(512), TH 9) */
    cb->tex[1] = 512.0f;
    cb->tex[2] = (float)c->sw;
    cb->tex[3] = (float)c->sh;
    cb->scale[0] = c->ssx;
    cb->scale[1] = c->ssy;
    rd__replay_blur_aux1(cb);
}

/* one case: false with *why when it could not run; *bad the first texel
 * apart (-1 none) */
static bool msRun(const MsCase *c, bool sabotage, const char **why, int *bad, uint8_t got[4],
                  uint8_t want[4], uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (c->w * 4u + a - 1u) / a * a, sPitch = (c->sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * c->h, sBytes = (uint64_t)sPitch * c->sh;
    RhiTexture src = rhi_create_texture(
        &(RhiTextureDesc){c->sw, c->sh, 1, fmt, usage, "rd mblur spec test source", 0});
    RhiTexture copy = rhi_create_texture(
        &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd mblur spec test snapshot", 0});
    RhiTexture dst[2];
    for (int k = 0; k < 2; k++) {
        dst[k] = rhi_create_texture(
            &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd mblur spec test", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd mblur spec test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[2] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize)};
    *why = NULL;
    *bad = -1;
    const RdPipeKeyInt kg = rd__mblur_spec_general_key(), ks = rd__mblur_spec_key();
    const RhiPipeline pipe[2] = {rd__get_pipeline(&kg), rd__get_pipeline(&ks)};
    if (!src.id || !copy.id || !dst[0].id || !dst[1].id || !m || !back[0] || !back[1]) {
        *why = "no memory for its textures";
    } else if (!pipe[0].id || !pipe[1].id) {
        *why = "its pipelines missing";
    } else {
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * dPitch + x] = msLevel(y * c->w * 4u + x, 1u);
            }
        }
        for (uint32_t y = 0; y < c->sh; y++) {
            for (uint32_t x = 0; x < c->sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = msLevel(y * c->sw * 4u + x, 2u);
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
            RhiState ss = RHI_STATE_UNDEFINED, cs = RHI_STATE_UNDEFINED;
            RhiState ds[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, dBytes, sPitch, src, 0,
                                           (RhiRect){0, 0, c->sw, c->sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            rd__transition(cl, copy, &cs, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, copy, 0, (RhiRect){0, 0, c->w, c->h});
            rd__transition(cl, copy, &cs, RHI_STATE_SHADER_READ);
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
            bd[2].texture = copy; /* the destination before the sprite (the snapshot) */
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
                    const RdPipeKeyInt *key = k ? &ks : &kg;
                    rd__set_pipeline(cl, pipe[k], key);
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
    if (copy.id) {
        rhi_destroy_texture(copy);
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

bool rd__mblur_spec_selftest(void)
{
    s_ms.test = 0;
    s_ms.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !module().id || !g_rd.fs[RD_FS_FX_SPRITE].id ||
        !wanted()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    s_ms.test = 2;
    /* the record (rd_check_record.h): the own case's SCENE and DISPLAY sizes, the blend's form */
    char ckIn[160];
    rd__ckr_targets(ckIn, sizeof(ckIn));
    const int ckRec = rd__ckr_front("mblur", ckIn, s_ms.words, sizeof(s_ms.words), NULL, 0);
    if (ckRec != RD_CKR_RUN) {
        s_ms.test = ckRec == RD_CKR_PASSED ? 1 : 2;
        stateNote();
        return s_ms.test == 1;
    }
    MsCase cases[4] = {
        {"own", 0, 0, 0, 0, 1.0f, 1.0f, 0, 0, 1.0f, 1.0f},
        {"1x", 96, 56, 96, 56, 1.0f, 1.0f, 96, 28, 1.0f, 1.0f},
        {"p4xl", 3042, 1440, 816, 448, 3042.0f / 816.0f, 1440.0f / 448.0f, 3042, 1440,
         3042.0f / 816.0f, 1440.0f / 224.0f},
        {"2x", 192, 112, 96, 56, 2.0f, 2.0f, 192, 56, 2.0f, 2.0f},
    };
    /* every band's DrawCB passes the gate (the test's own premise) */
    const RdPipeKeyInt kg = rd__mblur_spec_general_key();
    for (uint32_t b = 0; b < MS_BANDS; b++) {
        IcoDrawCB cb;
        msCb(&cb, b, &cases[1], false);
        if (rd__mblur_spec_why(&cb, &kg) != RD_MBLUR_SPEC_WHY_NONE) {
            snprintf(s_ms.words, sizeof(s_ms.words), "not run: band %u refused by the gate", b);
            rd__log("mblur: self-test not run (band %u refused by the gate): fx_sprite_ps draws "
                    "the motion blur",
                    b);
            stateNote();
            return false;
        }
    }
    const RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const RdTargetRec *dc = rd__target_rec(rd_target(RD_TARGET_DISPLAY).id);
    const bool own = sc && dc && sc->color.id && dc->color.id && sc->tw && sc->th && sc->w &&
                     sc->h && dc->tw && dc->th && sc->sx > 0.0f && sc->sy > 0.0f && dc->sx > 0.0f &&
                     dc->sy > 0.0f && sc->ox == 0.0f && dc->ox == 0.0f;
    if (own) {
        cases[0].w = sc->tw;
        cases[0].h = sc->th;
        cases[0].gsW = sc->w;
        cases[0].gsH = sc->h;
        cases[0].sx = sc->sx;
        cases[0].sy = sc->sy;
        cases[0].sw = dc->tw;
        cases[0].sh = dc->th;
        cases[0].ssx = dc->sx;
        cases[0].ssy = dc->sy;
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
    if (!why && bad < 0) {
        s_ms.test = 1;
        /* no brackets in the words: the tool's stats line holds them in its own */
        snprintf(s_ms.words, sizeof(s_ms.words),
                 "passed: %llu texels the same at %ux%u, %s, and at 1x, 3042x1440 3.728x3.214 "
                 "and a 2x target",
                 (unsigned long long)texels, own ? cases[0].w : 0u, own ? cases[0].h : 0u,
                 own ? "SCENE's own size" : "SCENE not made yet");
        rd__log("mblur: the motion blur by its own entry (fx_mblur_ps; self-test: %llu texels the "
                "same at %ux%u and three more cases, five DrawCB forms each): the same bytes",
                (unsigned long long)texels, own ? cases[0].w : 0u, own ? cases[0].h : 0u);
    } else if (why) {
        snprintf(s_ms.words, sizeof(s_ms.words), "not run: %s, case %s", why, cases[badCase].name);
        rd__log("mblur: self-test not run (%s, case %s): fx_sprite_ps draws the motion blur", why,
                cases[badCase].name);
    } else {
        const MsCase *c = &cases[badCase];
        snprintf(s_ms.words, sizeof(s_ms.words), "failed at texel %d of case %s", bad, c->name);
        rd__log("mblur: self-test failed at texel %d (%u, %u) of case %s (%ux%u): "
                "%02X%02X%02X%02X for %02X%02X%02X%02X%s: fx_sprite_ps draws the motion blur",
                bad, (uint32_t)bad % c->w, (uint32_t)bad / c->w, c->name, c->w, c->h, got[0],
                got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                sabotage ? " (ICO_RD_MBLUR_SPEC=sabotage)" : "");
    }
    if (s_ms.test == 1 || strncmp(s_ms.words, "failed", 6) == 0) {
        rd__ckr_keep("mblur", ckIn, s_ms.test == 1, "-");
    }
    stateNote();
    return s_ms.test == 1;
}
