/* rd_reduce_spec.c: the reduction drawn by its own entry at scale 1,
 * fx_reduce_ps (rd_reduce_spec.h says what and why; docs/port/RENDER_POST.md,
 * "The reduction by its own entry").
 *
 *   rd__reduce_spec_why   the gate, pure: the DrawCB words fx_reduce_ps
 *                         holds as constants and the key against the
 *                         start-up set's
 *   rd__reduce_spec_pipe  rd_replay.c doBlurSpriteDraw's reduction: the
 *                         pipeline to draw with, counted per replay, run and
 *                         10 s block
 *   rd__reduce_spec_selftest  the two modules compared byte for byte on the
 *                         device (the file's end)
 *
 * The module is made here (rd__reduce_spec_init, from rd__lamps_init after
 * rd__gpu_init) into g_rd.fs[RD_FS_FX_REDUCE], an entry past the name
 * table's count (rd_internal.h RD_FS_SLOTS), as rd_paste_spec.c's. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_reduce_spec.h"
#include "rd_check_kept.h"
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_REDUCE_SPEC_WHY_COUNT] = {
    [RD_REDUCE_SPEC_WHY_NONE] = "drawn by fx_reduce_ps",
    [RD_REDUCE_SPEC_WHY_OFF] = "off (ICO_RD_REDUCE_SPEC=0, the build's RD_REDUCE_SPEC_DEFAULT 0 "
                               "or the loss ladder)",
    [RD_REDUCE_SPEC_WHY_MODULE] = "no fx_reduce_ps module (made under Vulkan alone)",
    [RD_REDUCE_SPEC_WHY_TEST] = "its self-test has not passed",
    [RD_REDUCE_SPEC_WHY_KEY] = "not the start-up set's key (a depth, a colour mask, another "
                               "format, the UINT twin, a multisampled pass)",
    [RD_REDUCE_SPEC_WHY_FLAGS] = "a flag fx_reduce_ps holds otherwise (above 1x, a blend, DATE, "
                                 "the destination read)",
    [RD_REDUCE_SPEC_WHY_TEXFMT] = "the source not RGBA32",
    [RD_REDUCE_SPEC_WHY_ATEST] = "an alpha test",
    [RD_REDUCE_SPEC_WHY_SOURCE] = "the source scaled or cropped (above 1x, Full pixel)",
    [RD_REDUCE_SPEC_WHY_PIPE] = "its pipeline not made",
};

const char *rd__reduce_spec_why_text(int why)
{
    return why >= 0 && why < RD_REDUCE_SPEC_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;   /* rd__reduce_spec_env, read at init */
    long lost; /* ICO_LOSS_ROW: the lost starts in a row before this one */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint32_t replay; /* g_rd.replayCounter of rTaken, rSeen */
    uint32_t rTaken, rSeen;
    uint64_t taken, seen; /* since rd_init */
    int lastWhy;
    bool said[RD_REDUCE_SPEC_WHY_COUNT], firstSaid;
    char stateSaid[480];
} s_rs = {.env = -1};

/* the 10 s block's counts (__atomic: the render thread adds, the window's
 * line takes) */
static struct {
    uint64_t taken, seen, why[RD_REDUCE_SPEC_WHY_COUNT];
} s_blk;

int rd__reduce_spec_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_REDUCE_SPEC"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(e, "rowsabotage") == 0) {
        return 3;
    }
    return e[0] == '0' ? 0 : 1;
}

/* the bench's variant (rd__reduce_spec_force): -1 none, 0, 1; kept apart
 * from s_rs, which each renderer's init clears */
static int s_rsForce = -1;

/* asked for: not after a lost start (the loss ladder), the bench's
 * variant, the switch, else the build's default */
static bool wanted(void)
{
    if (s_rs.lost > 0) {
        return false;
    }
    if (s_rsForce >= 0) {
        return s_rsForce == 1;
    }
    return s_rs.env >= 1 || (s_rs.env < 0 && RD_REDUCE_SPEC_DEFAULT);
}

static void stateNote(void);

void rd__reduce_spec_force(int v)
{
    s_rsForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

RdPipeKeyInt rd__reduce_spec_general_key(void)
{
    /* rd__enumerate_reachable_blur's Z ALWAYS key without the Z write: no
     * depth bound, the colour mask whole (rd_pipeline.c rd__blur_key), the
     * key doBlurSpriteDraw makes for the reduction into DISPLAY */
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    return rd__blur_key(&s, RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, NULL, 0);
}

RdPipeKeyInt rd__reduce_spec_key(void)
{
    RdPipeKeyInt k = rd__reduce_spec_general_key();
    k.fs = RD_FS_FX_REDUCE;
    return k;
}

int rd__reduce_spec_why(const IcoDrawCB *cb, const RdPipeKeyInt *key, const RdPipeKeyInt *start)
{
    if (key->fs != RD_FS_FX_SPRITE || memcmp(key, start, sizeof(*key)) != 0) {
        return RD_REDUCE_SPEC_WHY_KEY;
    }
    const uint32_t fl = cb->mode[0];
    if ((fl & ~(uint32_t)RD_REDUCE_SPEC_FREE) != RD_REDUCE_SPEC_FIXED) {
        return RD_REDUCE_SPEC_WHY_FLAGS;
    }
    if ((cb->mode[1] >> 8) != 0u) {
        return RD_REDUCE_SPEC_WHY_TEXFMT; /* gs_math.hlsli TEXFMT_RGBA32 is 0 */
    }
    if (((cb->mode[2] >> 8) & 1u) != 0u) {
        return RD_REDUCE_SPEC_WHY_ATEST;
    }
    /* fx_src_scale: g_scale.xy, 1 where not above 0; fx_src_crop16: 0 where
     * g_scale.z is 0 */
    const float sx = cb->scale[0] > 0.0f ? cb->scale[0] : 1.0f;
    const float sy = cb->scale[1] > 0.0f ? cb->scale[1] : 1.0f;
    if (sx != 1.0f || sy != 1.0f || cb->scale[2] != 0.0f) {
        return RD_REDUCE_SPEC_WHY_SOURCE;
    }
    return RD_REDUCE_SPEC_WHY_NONE;
}

uint32_t rd__reduce_spec_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!g_rd.fs[RD_FS_FX_REDUCE].id || !g_rd.fs[RD_FS_FX_SPRITE].id || !wanted()) {
        return n;
    }
    const RdPipeKeyInt k = rd__reduce_spec_key();
    return rd__add_pipe_key(out, max, n, &k);
}

bool rd__reduce_spec_on(void)
{
    return g_rd.fs[RD_FS_FX_REDUCE].id && wanted() && s_rs.test == 1;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

RhiPipeline rd__reduce_spec_pipe(const IcoDrawCB *cb, uint8_t post, const RdPipeKeyInt *key,
                                 RhiPipeline general, RdPipeKeyInt *spec, const RdPipeKeyInt **use)
{
    *use = key;
    if (post != RD_POST_REDUCTION || (cb->mode[0] & RD_FXF_TEXTURED) == 0u) {
        return general; /* not the reduction's textured sprite: fx_sprite_ps, not counted */
    }
    if (s_rs.replay != g_rd.replayCounter) {
        s_rs.replay = g_rd.replayCounter;
        s_rs.rTaken = s_rs.rSeen = 0;
    }
    s_rs.rSeen++;
    s_rs.seen++;
    blkAdd(&s_blk.seen, 1);
    int why = RD_REDUCE_SPEC_WHY_NONE;
    if (!wanted()) {
        why = RD_REDUCE_SPEC_WHY_OFF;
    } else if (!g_rd.fs[RD_FS_FX_REDUCE].id) {
        why = RD_REDUCE_SPEC_WHY_MODULE;
    } else if (s_rs.test != 1) {
        why = RD_REDUCE_SPEC_WHY_TEST;
    } else if (g_rd.passSamples > 1) {
        why = RD_REDUCE_SPEC_WHY_KEY; /* rd__get_pipeline would turn it multisampled */
    } else {
        const RdPipeKeyInt start = rd__reduce_spec_general_key();
        why = rd__reduce_spec_why(cb, key, &start);
    }
    if (why == RD_REDUCE_SPEC_WHY_NONE) {
        *spec = *key;
        spec->fs = RD_FS_FX_REDUCE;
        const RhiPipeline p = rd__get_pipeline(spec);
        if (p.id) {
            *use = spec;
            s_rs.rTaken++;
            s_rs.taken++;
            blkAdd(&s_blk.taken, 1);
            if (!s_rs.firstSaid) {
                s_rs.firstSaid = true;
                rd__log("reduce: the reduction drawn by fx_reduce_ps, frame %u (SCENE into "
                        "DISPLAY at scale 1, flags 0x%X; reported once)",
                        g_rd.replayCounter, cb->mode[0]);
            }
            return p;
        }
        why = RD_REDUCE_SPEC_WHY_PIPE;
    }
    s_rs.lastWhy = why;
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_REDUCE_SPEC_WHY_OFF && !s_rs.said[why]) {
        s_rs.said[why] = true;
        rd__log("reduce: a reduction kept fx_sprite_ps: %s (frame %u, flags 0x%X, TEXA word 0x%X; "
                "reported once for this reason)",
                kWhy[why], g_rd.replayCounter, cb->mode[0], cb->mode[1]);
    }
    return general;
}

/* the state's line, when it changes */
static void stateNote(void)
{
    char line[sizeof(s_rs.stateSaid)];
    char lostWords[192];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
             "settings",
             s_rs.lost, s_rs.lost == 1 ? "" : "s", s_rs.lost);
    const char *how = s_rs.lost > 0    ? lostWords
                      : s_rsForce == 0 ? "the bench's variant: off"
                      : s_rsForce == 1 ? "the bench's variant: on"
                      : s_rs.env == 0  ? "ICO_RD_REDUCE_SPEC=0"
                      : s_rs.env == 1  ? "ICO_RD_REDUCE_SPEC=1"
                      : s_rs.env == 2  ? "ICO_RD_REDUCE_SPEC=sabotage"
                      : s_rs.env == 3  ? "ICO_RD_REDUCE_SPEC=rowsabotage"
                                       : (RD_REDUCE_SPEC_DEFAULT ? "the build's default"
                                                                 : "RD_REDUCE_SPEC_DEFAULT 0");
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!g_rd.fs[RD_FS_FX_REDUCE].id) {
        snprintf(line, sizeof(line), "off (%s): %s", how,
                 !g_rd.hasDevice ? "no device"
                 : rhi_backend() != RHI_BACKEND_VULKAN
                     ? "fx_reduce_ps is made under Vulkan alone; fx_sprite_ps draws the reduction"
                     : "no fx_reduce_ps module in the shader table");
    } else if (s_rs.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_rs.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_rs.words[0] ? s_rs.words : "not run yet");
    }
    if (strcmp(line, s_rs.stateSaid) != 0) {
        snprintf(s_rs.stateSaid, sizeof(s_rs.stateSaid), "%s", line);
        rd__log("reduce: the reduction by its own entry (fx_reduce_ps, fx_sprite_ps's reduction "
                "path alone at scale 1): %s",
                line);
    }
}

void rd__reduce_spec_init(void)
{
    if (g_rd.fs[RD_FS_FX_REDUCE].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FX_REDUCE]); /* a renderer made again without a shutdown */
    }
    g_rd.fs[RD_FS_FX_REDUCE] = (RhiShader){0};
    memset(&s_rs, 0, sizeof(s_rs));
    s_rs.env = rd__reduce_spec_env(NULL);
    /* the loss ladder (port/rhi/rhi_tile_rule.h: a start after a lost one
     * draws with every attempt off; the platform's count, nothing written) */
    const char *row = getenv("ICO_LOSS_ROW");
    s_rs.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_rs.lost = s_rs.lost > 0 ? s_rs.lost : 0;
    /* Vulkan alone (rd_paste_spec.c's rule): the other backends keep
     * fx_sprite_ps */
    if (g_rd.hasDevice && rhi_backend() == RHI_BACKEND_VULKAN && wanted() &&
        g_rd.fs[RD_FS_FX_SPRITE].id && ico_find_shader(RD_REDUCE_SPEC_NAME)) {
        g_rd.fs[RD_FS_FX_REDUCE] = rd__make_shader(RD_REDUCE_SPEC_NAME);
    }
    stateNote();
}

void rd__reduce_spec_shutdown(void)
{
    if (g_rd.fs[RD_FS_FX_REDUCE].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FX_REDUCE]);
    }
    g_rd.fs[RD_FS_FX_REDUCE] = (RhiShader){0};
}

int rd__reduce_spec_test_state(const char **words)
{
    if (words) {
        *words = s_rs.words[0] ? s_rs.words : "not run";
    }
    return s_rs.test;
}

void rd__reduce_spec_counts(uint64_t *taken, uint64_t *seen, int *lastWhy)
{
    *taken = s_rs.taken;
    *seen = s_rs.seen;
    *lastWhy = s_rs.lastWhy;
}

void rd__reduce_spec_replay(uint32_t *taken, uint32_t *seen)
{
    const bool now = s_rs.replay == g_rd.replayCounter;
    *taken = now ? s_rs.rTaken : 0u;
    *seen = now ? s_rs.rSeen : 0u;
}

void rd__reduce_spec_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_REDUCE_SPEC_WHY_COUNT];
    for (int i = 0; i < RD_REDUCE_SPEC_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[768] = "";
    size_t at = 0;
    for (int i = 1; i < RD_REDUCE_SPEC_WHY_COUNT; i++) {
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
            "window: reduce: %llu reductions by fx_reduce_ps of %llu at scale 1, %llu kept on "
            "fx_sprite_ps%s%s\n",
            (unsigned long long)taken, (unsigned long long)seen, (unsigned long long)(seen - taken),
            why, at ? ")" : "");
}

/* ------------------------------------------------------------ the self-test
 * Reductions drawn both ways (fx_sprite_ps and fx_reduce_ps, each through
 * its own pipeline of the start-up set's key) from a random RGBA8 source of
 * the reduction's shape (the frame's GS width by its height, or twice it at
 * half height) over a random destination, read back and compared byte for
 * byte.  The sprite's rect and UVs are the reduction's (corners a quarter
 * pixel before pixel 0, U and V from half a texel: the GS bilinear's taps
 * at a quarter across and, at half height, half down, as list 12's sprite
 * gives them).  Each case draws five bands of rows, each a DrawCB form the
 * gate takes (the reduction itself, the fades fold's two steps with the
 * rounding bit, nearest with DECAL, FBA and REPEAT, HIGHLIGHT with an
 * ignored TEXA and alpha test word, HIGHLIGHT2 with four steps), so every
 * run-time word fx_reduce_ps reads changes between the bands.  The cases:
 *   own         DISPLAY's own texture size, GS size and scale with a source
 *               of SCENE's rows (when both are made at scale 1)
 *   full, half  1x, a 96 x 56 GS frame, one source row a row or two
 *   half-line   half with the flip's half-line offset
 *   2x          a 2x target over a source at scale 1 */
#define RS_BANDS 5u

static uint8_t rsLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

static uint32_t rsPow2(uint32_t v)
{
    uint32_t p = 1;
    while (p < v && p < 0x80000000u) {
        p <<= 1;
    }
    return p;
}

/* a fold step: three colours and a weight k of at most 128 (gs_fold_ch) */
static uint32_t rsStep(uint32_t i)
{
    const uint32_t rgb = (uint32_t)rsLevel(i, 7u) | ((uint32_t)rsLevel(i, 8u) << 8) |
                         ((uint32_t)rsLevel(i, 9u) << 16);
    return rgb | ((uint32_t)(rsLevel(i, 10u) % 129u) << 24);
}

/* the DrawCB of band b on a GS frame gsW x gsH from a sw x sh source;
 * sabotage: fx_reduce_ps's draw given another tint */
static void rsCb(IcoDrawCB *cb, uint32_t b, uint32_t gsW, uint32_t gsH, uint32_t sw, uint32_t sh,
                 bool sabotage)
{
    static const struct {
        uint32_t flags;
        uint8_t rgba[4];
        uint8_t texa;
        uint32_t meta; /* the fold's count (bits 0..2) and rounding bit (8) */
    } kBand[RS_BANDS] = {
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T,
         {128, 128, 128, 128},
         0,
         0},
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T |
             RD_FXF_FOLD,
         {128, 128, 128, 128},
         0,
         2u | 8u},
        {RD_FXF_TEXTURED | (1u << RD_FXF_TFX_SHIFT) | RD_FXF_FBA, {150, 90, 200, 77}, 0x2A, 0},
        {RD_FXF_TEXTURED | (2u << RD_FXF_TFX_SHIFT) | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_T,
         {64, 64, 64, 200},
         0x81,
         0},
        {RD_FXF_TEXTURED | (3u << RD_FXF_TFX_SHIFT) | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_FOLD,
         {100, 180, 40, 90},
         0x13,
         4u},
    };

    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (gsW >> 1)), oy = (int32_t)(2048u - (gsH >> 1));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kBand[b].rgba[k];
    }
    if (sabotage && b == 0) {
        cb->col[0] = 127u;
    }
    cb->mode[0] = kBand[b].flags;
    cb->mode[1] = kBand[b].texa;   /* TEXFMT RGBA32 (0): the TEXA mode word ignored */
    cb->mode[2] = 3u | (1u << 16); /* an ATST and AFAIL word with ATE off: ignored */
    cb->mode[3] = 50u;
    /* the fades fold's words (fx_fold4: g_blend.x the count, g_blend.y the
     * alphas, g_blend.z the bars' rows: none), else the blend's (unread) */
    cb->blend[0] = kBand[b].meta ? kBand[b].meta : rd__alpha_register(RD_BLEND_LERP_AS);
    cb->blend[1] = kBand[b].meta ? 0x5A3C7F11u : 0u;
    cb->blend[2] = kBand[b].meta ? 0xFFFF0000u : 1u;
    cb->blend[3] = 0u;
    for (int k = 0; k < 4; k++) {
        cb->aux0[k] = kBand[b].meta ? rsStep(b * 4u + (uint32_t)k) : 0u;
    }
    /* postReduction's sprite: corners a quarter pixel before pixel 0, the
     * source's UVs from half a texel */
    cb->param[0] = (float)(16 * ox - 4);
    cb->param[1] = (float)(16 * oy - 4);
    cb->param[2] = (float)(16 * ox - 4 + 16 * (int32_t)gsW);
    cb->param[3] = (float)(16 * oy - 4 + 16 * (int32_t)gsH);
    cb->uvRect[0] = 8.0f;
    cb->uvRect[1] = 8.0f;
    cb->uvRect[2] = 8.0f + 16.0f * (float)sw;
    cb->uvRect[3] = 8.0f + 16.0f * (float)sh;
    cb->tex[0] = (float)rsPow2(sw);
    cb->tex[1] = (float)rsPow2(sh);
    cb->tex[2] = (float)sw;
    cb->tex[3] = (float)sh;
    cb->scale[0] = 1.0f;
    cb->scale[1] = 1.0f;
    rd__replay_blur_aux1(cb);
}

typedef struct RsCase {
    const char *name;
    uint32_t w, h;     /* the target's texels */
    uint32_t gsW, gsH; /* its GS frame */
    uint32_t sw, sh;   /* the source's texels (scale 1) */
    float sx, sy, oyAdd;
} RsCase;

/* one case: false with *why when it could not run; *bad the first texel
 * apart (-1 none) */
static bool rsRun(const RsCase *c, bool sabotage, const char **why, int *bad, uint8_t got[4],
                  uint8_t want[4], uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t sw = c->sw, sh = c->sh;
    const uint32_t dPitch = (c->w * 4u + a - 1u) / a * a, sPitch = (sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * c->h, sBytes = (uint64_t)sPitch * sh;
    RhiTexture src = rhi_create_texture(
        &(RhiTextureDesc){sw, sh, 1, fmt, usage, "rd reduce spec test source", 0});
    RhiTexture dst[2];
    for (int k = 0; k < 2; k++) {
        dst[k] = rhi_create_texture(
            &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd reduce spec test", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd reduce spec test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[2] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize)};
    *why = NULL;
    *bad = -1;
    const RdPipeKeyInt kg = rd__reduce_spec_general_key(), ks = rd__reduce_spec_key();
    const RhiPipeline pipe[2] = {rd__get_pipeline(&kg), rd__get_pipeline(&ks)};
    if (!src.id || !dst[0].id || !dst[1].id || !m || !back[0] || !back[1]) {
        *why = "no memory for its textures";
    } else if (!pipe[0].id || !pipe[1].id) {
        *why = "its pipelines missing";
    } else {
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * dPitch + x] = rsLevel(y * c->w * 4u + x, 1u);
            }
        }
        for (uint32_t y = 0; y < sh; y++) {
            for (uint32_t x = 0; x < sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = rsLevel(y * sw * 4u + x, 2u);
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
            rhi_cmd_copy_buffer_to_texture(cl, up, dBytes, sPitch, src, 0, (RhiRect){0, 0, sw, sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            const RdUniform frame = rd__frame_group_ex(
                c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)),
                (float)(2048u - (c->gsH >> 1)) + c->oyAdd, 1.0f / 16777216.0f, 1.0f, c->sx, c->sy);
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
            bd[2].texture = g_rd.dummy;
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
                for (uint32_t b = 0; !*why && b < RS_BANDS; b++) {
                    const uint32_t y0 = c->h * b / RS_BANDS, y1 = c->h * (b + 1u) / RS_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    IcoDrawCB cb;
                    rsCb(&cb, b, c->gsW, c->gsH, sw, sh, sabotage && k == 1);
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

bool rd__reduce_spec_selftest(void)
{
    s_rs.test = 0;
    s_rs.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !g_rd.fs[RD_FS_FX_REDUCE].id ||
        !g_rd.fs[RD_FS_FX_SPRITE].id || !wanted()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    bool kept;
    if (RD_CHECK_KEPT(&kept, RD_KEPT_P(s_rs.test), RD_KEPT_P(s_rs.words))) {
        stateNote();
        return kept; /* this size, drawn under the same state, before in this run */
    }
    s_rs.test = 2;
    /* every band's DrawCB passes the gate (the test's own premise) */
    const RdPipeKeyInt kg = rd__reduce_spec_general_key();
    for (uint32_t b = 0; b < RS_BANDS; b++) {
        IcoDrawCB cb;
        rsCb(&cb, b, 96u, 56u, 96u, 112u, false);
        if (rd__reduce_spec_why(&cb, &kg, &kg) != RD_REDUCE_SPEC_WHY_NONE) {
            rd__kept_decided();
            snprintf(s_rs.words, sizeof(s_rs.words), "not run: band %u refused by the gate", b);
            rd__log("reduce: self-test not run (band %u refused by the gate): fx_sprite_ps draws "
                    "the reduction",
                    b);
            stateNote();
            return false;
        }
    }
    RsCase cases[5] = {
        {"own", 0, 0, 0, 0, 0, 0, 1.0f, 1.0f, 0.0f},
        {"full", 96, 56, 96, 56, 96, 56, 1.0f, 1.0f, 0.0f},
        {"half", 96, 56, 96, 56, 96, 112, 1.0f, 1.0f, 0.0f},
        {"half-line", 96, 56, 96, 56, 96, 112, 1.0f, 1.0f, 0.5f},
        {"2x", 192, 112, 96, 56, 96, 112, 2.0f, 2.0f, 0.0f},
    };
    const RdTargetRec *dc = rd__target_rec(rd_target(RD_TARGET_DISPLAY).id);
    const RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const bool own = dc && sc && dc->color.id && sc->color.id && dc->tw && dc->th && dc->w &&
                     dc->h && sc->tw && sc->th && dc->sx == 1.0f && dc->sy == 1.0f &&
                     sc->sx == 1.0f && sc->sy == 1.0f && dc->ox == 0.0f && sc->ox == 0.0f;
    if (own) {
        cases[0].w = dc->tw;
        cases[0].h = dc->th;
        cases[0].gsW = dc->w;
        cases[0].gsH = dc->h;
        cases[0].sw = sc->tw;
        cases[0].sh = sc->th;
    }
    /* rowsabotage: a device that fails it at full rows alone (the tests) */
    const bool sabotage = s_rs.env == 2 || (s_rs.env == 3 && dc && sc && dc->sy > sc->sy);
    uint64_t texels = 0;
    const char *why = NULL;
    int bad = -1;
    uint32_t badCase = 0;
    uint8_t got[4] = {0}, want[4] = {0};
    for (uint32_t i = own ? 0u : 1u; i < 5u && !why && bad < 0; i++) {
        badCase = i;
        (void)rsRun(&cases[i], sabotage, &why, &bad, got, want, &texels);
    }
    if (!why && bad < 0) {
        s_rs.test = 1;
        /* no brackets in the words: the tool's stats line holds them in its own */
        snprintf(s_rs.words, sizeof(s_rs.words),
                 "passed: %llu texels the same at %ux%u, %s, and at 1x full and half height, "
                 "the half-line and a 2x target",
                 (unsigned long long)texels, own ? cases[0].w : 0u, own ? cases[0].h : 0u,
                 own ? "DISPLAY's own size" : "DISPLAY not made yet");
        rd__log("reduce: the reduction by its own entry (fx_reduce_ps; self-test: %llu texels the "
                "same at %ux%u and four more cases, five DrawCB forms each): the same bytes",
                (unsigned long long)texels, own ? cases[0].w : 0u, own ? cases[0].h : 0u);
    } else if (why) {
        snprintf(s_rs.words, sizeof(s_rs.words), "not run: %s, case %s", why, cases[badCase].name);
        rd__log("reduce: self-test not run (%s, case %s): fx_sprite_ps draws the reduction", why,
                cases[badCase].name);
    } else {
        const RsCase *c = &cases[badCase];
        snprintf(s_rs.words, sizeof(s_rs.words), "failed at texel %d of case %s", bad, c->name);
        rd__log("reduce: self-test failed at texel %d (%u, %u) of case %s (%ux%u): "
                "%02X%02X%02X%02X for %02X%02X%02X%02X%s: fx_sprite_ps draws the reduction",
                bad, (uint32_t)bad % c->w, (uint32_t)bad / c->w, c->name, c->w, c->h, got[0],
                got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                sabotage ? " (ICO_RD_REDUCE_SPEC, the tests' word)" : "");
    }
    stateNote();
    return s_rs.test == 1;
}
