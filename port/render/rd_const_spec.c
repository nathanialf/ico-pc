/* rd_const_spec.c: the constant fold's alpha alone drawn by its own entry,
 * fx_const_ps (rd_const_spec.h says what and why; docs/port/RENDER_PERF.md,
 * "The constant fold by its own entry").
 *
 *   rd__const_spec_why    the gate, pure: the DrawCB words fx_const_ps holds
 *                         as constants and the key's form
 *   rd__const_spec_pipe   rd_fx_plan.c fxDraw's constant fold: the pipeline
 *                         to draw with, counted per replay, run and 10 s
 *                         block
 *   rd__const_spec_selftest  the two modules compared byte for byte on the
 *                         device (the file's end)
 *
 * The module is made here (rd__const_spec_init, from rd__lamps_init after
 * rd__gpu_init) into g_rd.fs[RD_FS_FX_CONST], an entry past the name
 * table's count (rd_internal.h RD_FS_SLOTS), as rd_reduce_spec.c's, on
 * every backend whose shader table holds it (rd_reduce_hw.c's rule). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_const_spec.h"
#include "rd_check_kept.h"
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_CONST_SPEC_WHY_COUNT] = {
    [RD_CONST_SPEC_WHY_NONE] = "drawn by fx_const_ps",
    [RD_CONST_SPEC_WHY_OFF] = "off (ICO_RD_CONST_SPEC=0, the build's RD_CONST_SPEC_DEFAULT 0, the "
                              "bench's variant or the loss ladder)",
    [RD_CONST_SPEC_WHY_MODULE] = "no fx_const_ps module in the shader table",
    [RD_CONST_SPEC_WHY_TEST] = "its self-test has not passed",
    [RD_CONST_SPEC_WHY_KEY] = "not fx_sprite_ps's alpha-alone key (another entry, a colour mask, "
                              "a format, a destination read, a multisampled pass)",
    [RD_CONST_SPEC_WHY_FLAGS] = "a flag fx_const_ps holds clear (textured, a blend, the "
                                "destination read, DATE)",
    [RD_CONST_SPEC_WHY_ATEST] = "an alpha test other than ALWAYS",
    [RD_CONST_SPEC_WHY_PIPE] = "its pipeline not made",
};

const char *rd__const_spec_why_text(int why)
{
    return why >= 0 && why < RD_CONST_SPEC_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;   /* rd__const_spec_env, read at init */
    long lost; /* ICO_LOSS_ROW: the lost starts in a row before this one */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint32_t replay; /* g_rd.replayCounter of rTaken, rSeen */
    uint32_t rTaken, rSeen;
    uint64_t taken, seen; /* since rd_init */
    int lastWhy;
    bool said[RD_CONST_SPEC_WHY_COUNT], firstSaid;
    char stateSaid[480];
} s_cs = {.env = -1};

/* the start-up set's alpha-alone keys of fx_sprite_ps (rd_fx_plan.c
 * rd__fx_enumerate's constant fold), made once a renderer (keysMade) */
static struct {
    bool made;
    uint32_t n;
    RdPipeKeyInt k[RD_CONST_SPEC_KEYS];
} s_set;

/* the 10 s block's counts (__atomic: the render thread adds, the window's
 * line takes) */
static struct {
    uint64_t taken, seen, why[RD_CONST_SPEC_WHY_COUNT];
} s_blk;

int rd__const_spec_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_CONST_SPEC"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

/* the bench's variant (rd__const_spec_force): -1 none, 0, 1; kept apart
 * from s_cs, which each renderer's init clears */
static int s_csForce = -1;

/* asked for: not after a lost start (the loss ladder), the bench's
 * variant, the switch, else the build's default */
static bool wanted(void)
{
    if (s_cs.lost > 0) {
        return false;
    }
    if (s_csForce >= 0) {
        return s_csForce == 1;
    }
    return s_cs.env >= 1 || (s_cs.env < 0 && RD_CONST_SPEC_DEFAULT);
}

static void stateNote(void);

void rd__const_spec_force(int v)
{
    s_csForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

RdPipeKeyInt rd__const_spec_general_key(void)
{
    /* rd__fx_enumerate's constant fold at Z ALWAYS without the Z write: no
     * depth bound, the colour mask A alone (rd_pipeline.c rd__blur_key) */
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    RdPipeKeyInt k = rd__blur_key(&s, RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, NULL, 0);
    k.gs.colorMask = 8;
    return k;
}

RdPipeKeyInt rd__const_spec_twin(const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    t.fs = RD_FS_FX_CONST;
    return t;
}

/* rd__fx_enumerate's alpha-alone keys, the same loop: Z ALWAYS, GEQUAL or
 * GREATER, the Z write on or off, and the Z ALWAYS key in an open pass with
 * the depth it does not use (rd_fx_plan.c fxDepthAttached) */
static void keysMade(void)
{
    if (s_set.made) {
        return;
    }
    static const uint8_t kZ[3] = {RD_ZTST_ALWAYS, RD_ZTST_GEQUAL, RD_ZTST_GREATER};
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.colorMask = 0xF;
    s_set.n = 0;
    for (int zw = 0; zw < 2; zw++) {
        for (int z = 0; z < 3; z++) {
            s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
            s.ds.test.ztst = kZ[z];
            s.ds.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
            RdPipeKeyInt k = rd__blur_key(&s, RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, NULL, 0);
            k.gs.colorMask = 8;
            s_set.n = rd__add_pipe_key(s_set.k, RD_CONST_SPEC_KEYS, s_set.n, &k);
            if (z == 0 && !zw) {
                k.depthFmt = (uint8_t)RHI_FMT_D32F_S8;
                k.gs.ztst = RD_ZTST_ALWAYS;
                k.gs.zwrite = RD_ZWRITE_OFF;
                s_set.n = rd__add_pipe_key(s_set.k, RD_CONST_SPEC_KEYS, s_set.n, &k);
            }
        }
    }
    s_set.n = s_set.n < RD_CONST_SPEC_KEYS ? s_set.n : RD_CONST_SPEC_KEYS;
    s_set.made = true;
}

static bool inSet(const RdPipeKeyInt *k)
{
    keysMade();
    for (uint32_t i = 0; i < s_set.n; i++) {
        if (memcmp(&s_set.k[i], k, sizeof(*k)) == 0) {
            return true;
        }
    }
    return false;
}

int rd__const_spec_why(const IcoDrawCB *cb, const RdPipeKeyInt *key)
{
    if (key->fs != RD_FS_FX_SPRITE || key->gs.colorMask != 8u ||
        key->colorFmt != (uint8_t)RHI_FMT_RGBA8_UNORM || key->dst != 0u || key->gs.msaa > 1u) {
        return RD_CONST_SPEC_WHY_KEY;
    }
    if ((cb->mode[0] & RD_CONST_SPEC_HELD) != 0u) {
        return RD_CONST_SPEC_WHY_FLAGS;
    }
    /* fx_sprite_out's alpha test: ATE with ATST ALWAYS passes every alpha
     * (gs_math.hlsli gs_alpha_pass), which fx_const_ps's constant 0 is */
    if (((cb->mode[2] >> 8) & 1u) != 0u && (cb->mode[2] & 0xFFu) != (uint32_t)RD_ATST_ALWAYS) {
        return RD_CONST_SPEC_WHY_ATEST;
    }
    return RD_CONST_SPEC_WHY_NONE;
}

uint32_t rd__const_spec_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!g_rd.fs[RD_FS_FX_CONST].id || !g_rd.fs[RD_FS_FX_SPRITE].id || !wanted()) {
        return n;
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        if (out[i].fs == RD_FS_FX_SPRITE && inSet(&out[i])) {
            const RdPipeKeyInt t = rd__const_spec_twin(&out[i]);
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

bool rd__const_spec_on(void)
{
    return g_rd.fs[RD_FS_FX_CONST].id && wanted() && s_cs.test == 1;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

RhiPipeline rd__const_spec_pipe(const IcoDrawCB *cb, const RdPipeKeyInt *key, RhiPipeline general,
                                RdPipeKeyInt *spec, const RdPipeKeyInt **use)
{
    *use = key;
    if (key->gs.colorMask != 8u) {
        return general; /* the whole colour's constant fold: fx_sprite_ps, not counted */
    }
    if (s_cs.replay != g_rd.replayCounter) {
        s_cs.replay = g_rd.replayCounter;
        s_cs.rTaken = s_cs.rSeen = 0;
    }
    s_cs.rSeen++;
    s_cs.seen++;
    blkAdd(&s_blk.seen, 1);
    int why = RD_CONST_SPEC_WHY_NONE;
    if (!wanted()) {
        why = RD_CONST_SPEC_WHY_OFF;
    } else if (!g_rd.fs[RD_FS_FX_CONST].id) {
        why = RD_CONST_SPEC_WHY_MODULE;
    } else if (s_cs.test != 1) {
        why = RD_CONST_SPEC_WHY_TEST;
    } else if (g_rd.passSamples > 1) {
        why = RD_CONST_SPEC_WHY_KEY; /* rd__get_pipeline would turn it multisampled */
    } else {
        why = rd__const_spec_why(cb, key);
    }
    if (why == RD_CONST_SPEC_WHY_NONE) {
        *spec = rd__const_spec_twin(key);
        const RhiPipeline p = rd__get_pipeline(spec);
        if (p.id) {
            *use = spec;
            s_cs.rTaken++;
            s_cs.taken++;
            blkAdd(&s_blk.taken, 1);
            if (!s_cs.firstSaid) {
                s_cs.firstSaid = true;
                rd__log("const: a constant fold's alpha alone drawn by fx_const_ps, frame %u "
                        "(flags 0x%X, alpha %u; reported once)",
                        g_rd.replayCounter, cb->mode[0], cb->col[3]);
            }
            return p;
        }
        why = RD_CONST_SPEC_WHY_PIPE;
    }
    s_cs.lastWhy = why;
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_CONST_SPEC_WHY_OFF && !s_cs.said[why]) {
        s_cs.said[why] = true;
        rd__log("const: a constant fold's alpha alone kept fx_sprite_ps: %s (frame %u, flags "
                "0x%X, alpha test word 0x%X; reported once for this reason)",
                kWhy[why], g_rd.replayCounter, cb->mode[0], cb->mode[2]);
    }
    return general;
}

/* the state's line, when it changes */
static void stateNote(void)
{
    char line[sizeof(s_cs.stateSaid)];
    char lostWords[192];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
             "settings",
             s_cs.lost, s_cs.lost == 1 ? "" : "s", s_cs.lost);
    const char *how = s_cs.lost > 0    ? lostWords
                      : s_csForce == 0 ? "the bench's variant: off"
                      : s_csForce == 1 ? "the bench's variant: on"
                      : s_cs.env == 0  ? "ICO_RD_CONST_SPEC=0"
                      : s_cs.env == 1  ? "ICO_RD_CONST_SPEC=1"
                      : s_cs.env == 2  ? "ICO_RD_CONST_SPEC=sabotage"
                                       : (RD_CONST_SPEC_DEFAULT ? "the build's default"
                                                                : "RD_CONST_SPEC_DEFAULT 0");
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!g_rd.fs[RD_FS_FX_CONST].id) {
        snprintf(line, sizeof(line), "off (%s): %s", how,
                 !g_rd.hasDevice ? "no device"
                                 : "no fx_const_ps module in the shader table; fx_sprite_ps "
                                   "draws the constant fold");
    } else if (s_cs.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_cs.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_cs.words[0] ? s_cs.words : "not run yet");
    }
    if (strcmp(line, s_cs.stateSaid) != 0) {
        snprintf(s_cs.stateSaid, sizeof(s_cs.stateSaid), "%s", line);
        rd__log("const: the constant fold's alpha alone by its own entry (fx_const_ps, "
                "fx_sprite_ps's coverage test and colour alone): %s",
                line);
    }
}

void rd__const_spec_init(void)
{
    if (g_rd.fs[RD_FS_FX_CONST].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FX_CONST]); /* a renderer made again without a shutdown */
    }
    g_rd.fs[RD_FS_FX_CONST] = (RhiShader){0};
    memset(&s_cs, 0, sizeof(s_cs));
    memset(&s_set, 0, sizeof(s_set));
    s_cs.env = rd__const_spec_env(NULL);
    /* the loss ladder (port/rhi/rhi_tile_rule.h: a start after a lost one
     * draws with every attempt off; the platform's count, nothing written) */
    const char *row = getenv("ICO_LOSS_ROW");
    s_cs.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_cs.lost = s_cs.lost > 0 ? s_cs.lost : 0;
    /* every backend whose table holds the module (each behind its own
     * self-test) */
    if (g_rd.hasDevice && wanted() && g_rd.fs[RD_FS_FX_SPRITE].id &&
        ico_find_shader(RD_CONST_SPEC_NAME)) {
        g_rd.fs[RD_FS_FX_CONST] = rd__make_shader(RD_CONST_SPEC_NAME);
    }
    stateNote();
}

void rd__const_spec_shutdown(void)
{
    if (g_rd.fs[RD_FS_FX_CONST].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FX_CONST]);
    }
    g_rd.fs[RD_FS_FX_CONST] = (RhiShader){0};
}

int rd__const_spec_test_state(const char **words)
{
    if (words) {
        *words = s_cs.words[0] ? s_cs.words : "not run";
    }
    return s_cs.test;
}

void rd__const_spec_counts(uint64_t *taken, uint64_t *seen, int *lastWhy)
{
    *taken = s_cs.taken;
    *seen = s_cs.seen;
    *lastWhy = s_cs.lastWhy;
}

void rd__const_spec_replay(uint32_t *taken, uint32_t *seen)
{
    const bool now = s_cs.replay == g_rd.replayCounter;
    *taken = now ? s_cs.rTaken : 0u;
    *seen = now ? s_cs.rSeen : 0u;
}

void rd__const_spec_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_CONST_SPEC_WHY_COUNT];
    for (int i = 0; i < RD_CONST_SPEC_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[768] = "";
    size_t at = 0;
    for (int i = 1; i < RD_CONST_SPEC_WHY_COUNT; i++) {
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
            "window: const: %llu alpha-alone sprites by fx_const_ps of %llu, %llu kept on "
            "fx_sprite_ps%s%s\n",
            (unsigned long long)taken, (unsigned long long)seen, (unsigned long long)(seen - taken),
            why, at ? ")" : "");
}

/* ------------------------------------------------------------ the self-test
 * The alpha alone drawn both ways (fx_sprite_ps and fx_const_ps, each through
 * its own pipeline of the start-up set's Z ALWAYS key) over a random RGBA8
 * destination, read back and compared byte for byte (RGB the destination's
 * in both, kept by the colour mask; the alpha written).  Each case draws
 * five bands of rows, each a DrawCB form the gate takes:
 *   0  the aura's paste over the proven rows: RGBAQ's alpha 0, no flag
 *   1  FBA with alpha 77 (the MSB set by the flag)
 *   2  every flag the module leaves unread set (TFX, TCC, LINEAR, the
 *      clamps, PABE, DATM, ABOVE1X, FOLD, ALPHA_ONLY, OUT_PREMUL, the
 *      glow's), a TEXA word, an alpha test word with ATE off, the blend's
 *      and the UVs' words
 *   3  a rect that leaves texels out on every side by fractions of a pixel
 *      (the coverage test's discard), alpha 129
 *   4  ATE with ATST ALWAYS, alpha 255
 * The cases: own (SCENE's own texture size and GS frame, when made), 1x (a
 * 96 x 56 GS frame), the half-line offset, a 2x target and the Pixel's
 * 2.812 x 2.411 scale. */
#define CS_BANDS 5u

static uint8_t csLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

/* the DrawCB of band b on a GS frame gsW x gsH; sabotage: fx_const_ps's
 * draw given another alpha in band 0 (written through the mask: the
 * readback holds it) */
static void csCb(IcoDrawCB *cb, uint32_t b, uint32_t gsW, uint32_t gsH, bool sabotage)
{
    static const struct {
        uint32_t flags;
        uint8_t rgba[4];
        uint32_t texa, test, aref;
    } kBand[CS_BANDS] = {
        {0u, {37, 201, 90, 0}, 0u, 0u, 0u},
        {RD_FXF_FBA, {255, 0, 128, 77}, 0u, 0u, 0u},
        {(2u << RD_FXF_TFX_SHIFT) | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T |
             RD_FXF_PABE | RD_FXF_DATM | RD_FXF_ABOVE1X | RD_FXF_FOLD | RD_FXF_ALPHA_ONLY |
             RD_FXF_OUT_PREMUL | RD_FXF_GLOW_MASK | RD_FXF_GLOW_KEPT,
         {12, 34, 56, 200},
         0x2Au | (1u << 8),
         6u | (3u << 16),
         250u},
        {0u, {1, 2, 3, 129}, 0u, 0u, 0u},
        {0u, {200, 100, 50, 255}, 0u, (uint32_t)RD_ATST_ALWAYS | (1u << 8), 255u},
    };

    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (gsW >> 1)), oy = (int32_t)(2048u - (gsH >> 1));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kBand[b].rgba[k];
    }
    if (sabotage && b == 0) {
        cb->col[3] = 1u;
    }
    cb->mode[0] = kBand[b].flags;
    cb->mode[1] = kBand[b].texa;
    cb->mode[2] = kBand[b].test;
    cb->mode[3] = kBand[b].aref;
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_AS);
    cb->blend[1] = b == 2u ? 0x5A3C7F11u : 0u;
    cb->blend[2] = 1u;
    /* a rect over the whole frame and past it, or (band 3) inside it by
     * 1.25, 2.5, 3.75 and 0.5 pixels (12.4) */
    if (b == 3u) {
        cb->param[0] = (float)(16 * ox + 20);
        cb->param[1] = (float)(16 * oy + 40);
        cb->param[2] = (float)(16 * ox + 16 * (int32_t)gsW - 60);
        cb->param[3] = (float)(16 * oy + 16 * (int32_t)gsH - 8);
    } else {
        cb->param[0] = (float)(16 * ox - 4);
        cb->param[1] = (float)(16 * oy - 4);
        cb->param[2] = (float)(16 * ox + 16 * (int32_t)gsW + 12);
        cb->param[3] = (float)(16 * oy + 16 * (int32_t)gsH + 12);
    }
    cb->uvRect[0] = b == 2u ? 8.0f : 0.0f;
    cb->uvRect[1] = b == 2u ? 8.0f : 0.0f;
    cb->uvRect[2] = b == 2u ? 3656.0f : 0.0f;
    cb->uvRect[3] = b == 2u ? 2056.0f : 0.0f;
    cb->tex[0] = 256.0f;
    cb->tex[1] = 128.0f;
    cb->tex[2] = 228.0f;
    cb->tex[3] = 128.0f;
    cb->scale[0] = 1.0f;
    cb->scale[1] = 1.0f;
    rd__replay_blur_aux1(cb);
}

typedef struct CsCase {
    const char *name;
    uint32_t w, h;     /* the target's texels */
    uint32_t gsW, gsH; /* its GS frame */
    float sx, sy, oyAdd;
} CsCase;

/* one case: false with *why when it could not run; *bad the first texel
 * apart (-1 none) */
static bool csRun(const CsCase *c, bool sabotage, const char **why, int *bad, uint8_t got[4],
                  uint8_t want[4], uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (c->w * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * c->h;
    RhiTexture dst[2];
    for (int k = 0; k < 2; k++) {
        dst[k] = rhi_create_texture(
            &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd const spec test", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd const spec test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[2] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize)};
    *why = NULL;
    *bad = -1;
    const RdPipeKeyInt kg = rd__const_spec_general_key(), ks = rd__const_spec_twin(&kg);
    const RhiPipeline pipe[2] = {rd__get_pipeline(&kg), rd__get_pipeline(&ks)};
    if (!dst[0].id || !dst[1].id || !m || !back[0] || !back[1]) {
        *why = "no memory for its textures";
    } else if (!pipe[0].id || !pipe[1].id) {
        *why = "its pipelines missing";
    } else {
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * dPitch + x] = csLevel(y * c->w * 4u + x, 3u);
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
            RhiState ds[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
            const RdUniform frame = rd__frame_group_ex(
                c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)),
                (float)(2048u - (c->gsH >> 1)) + c->oyAdd, 1.0f / 16777216.0f, 1.0f, c->sx, c->sy);
            const RhiViewport vp = {0.0f, 0.0f, (float)c->w, (float)c->h, 0.0f, 1.0f};
            RhiBinding bd[3];
            memset(bd, 0, sizeof(bd));
            bd[0].slot = 1;
            bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[0].texture = g_rd.dummy; /* untextured: fxDraw binds the dummy */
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
                for (uint32_t b = 0; !*why && b < CS_BANDS; b++) {
                    const uint32_t y0 = c->h * b / CS_BANDS, y1 = c->h * (b + 1u) / CS_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    IcoDrawCB cb;
                    csCb(&cb, b, c->gsW, c->gsH, sabotage && k == 1);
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

bool rd__const_spec_selftest(void)
{
    s_cs.test = 0;
    s_cs.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !g_rd.fs[RD_FS_FX_CONST].id ||
        !g_rd.fs[RD_FS_FX_SPRITE].id || !wanted()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    bool kept;
    if (RD_CHECK_KEPT(&kept, RD_KEPT_P(s_cs.test), RD_KEPT_P(s_cs.words))) {
        stateNote();
        return kept; /* this size, drawn under the same state, before in this run */
    }
    s_cs.test = 2;
    /* every band's DrawCB passes the gate (the test's own premise) */
    const RdPipeKeyInt kg = rd__const_spec_general_key();
    for (uint32_t b = 0; b < CS_BANDS; b++) {
        IcoDrawCB cb;
        csCb(&cb, b, 96u, 56u, false);
        if (rd__const_spec_why(&cb, &kg) != RD_CONST_SPEC_WHY_NONE) {
            rd__kept_decided();
            snprintf(s_cs.words, sizeof(s_cs.words), "not run: band %u refused by the gate", b);
            rd__log("const: self-test not run (band %u refused by the gate): fx_sprite_ps draws "
                    "the constant fold",
                    b);
            stateNote();
            return false;
        }
    }
    CsCase cases[5] = {
        {"own", 0, 0, 0, 0, 1.0f, 1.0f, 0.0f},
        {"1x", 96, 56, 96, 56, 1.0f, 1.0f, 0.0f},
        {"half-line", 96, 56, 96, 56, 1.0f, 1.0f, 0.5f},
        {"2x", 192, 112, 96, 56, 2.0f, 2.0f, 0.0f},
        {"pixel", 270, 135, 96, 56, 2.8125f, 135.0f / 56.0f, 0.0f},
    };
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
    const bool sabotage = s_cs.env == 2;
    uint64_t texels = 0;
    const char *why = NULL;
    int bad = -1;
    uint32_t badCase = 0;
    uint8_t got[4] = {0}, want[4] = {0};
    for (uint32_t i = own ? 0u : 1u; i < 5u && !why && bad < 0; i++) {
        badCase = i;
        (void)csRun(&cases[i], sabotage, &why, &bad, got, want, &texels);
    }
    if (!why && bad < 0) {
        s_cs.test = 1;
        /* no brackets in the words: the tool's stats line holds them in its own */
        snprintf(s_cs.words, sizeof(s_cs.words),
                 "passed: %llu texels the same at %ux%u, %s, and at 1x, the half-line, a 2x "
                 "target and 2.812x2.411",
                 (unsigned long long)texels, own ? cases[0].w : 0u, own ? cases[0].h : 0u,
                 own ? "SCENE's own size" : "SCENE not made yet");
        rd__log("const: the constant fold's alpha alone by its own entry (fx_const_ps; self-test: "
                "%llu texels the same at %ux%u and four more cases, five DrawCB forms each): the "
                "same bytes",
                (unsigned long long)texels, own ? cases[0].w : 0u, own ? cases[0].h : 0u);
    } else if (why) {
        snprintf(s_cs.words, sizeof(s_cs.words), "not run: %s, case %s", why, cases[badCase].name);
        rd__log("const: self-test not run (%s, case %s): fx_sprite_ps draws the constant fold", why,
                cases[badCase].name);
    } else {
        const CsCase *c = &cases[badCase];
        snprintf(s_cs.words, sizeof(s_cs.words), "failed at texel %d of case %s", bad, c->name);
        rd__log("const: self-test failed at texel %d (%u, %u) of case %s (%ux%u): "
                "%02X%02X%02X%02X for %02X%02X%02X%02X%s: fx_sprite_ps draws the constant fold",
                bad, (uint32_t)bad % c->w, (uint32_t)bad / c->w, c->name, c->w, c->h, got[0],
                got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                sabotage ? " (ICO_RD_CONST_SPEC=sabotage)" : "");
    }
    stateNote();
    return s_cs.test == 1;
}
