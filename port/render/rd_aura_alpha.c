/* rd_aura_alpha.c: the aura's AURA_WORK into WORK0 by a fixed window of
 * loads, fx_aura_alpha_ps (rd_aura_alpha.h says what, why and why exact). */
#include "rd_aura_alpha.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_crack_straight.h" /* rd__refetch_module: the retry with the fetch rewrite */
#include "rd_paste_spec.h" /* rd__paste_spec_general_key: the premultiplied add's start-up key */
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_AAL_WHY_COUNT] = {
    "by fx_aura_alpha_ps",
    "off",
    "not the start-up key of the premultiplied add, or a multisampled pass",
    ("a flag the entry holds otherwise (the blend in the shader, DATE, the destination read, the "
     "alpha alone, the folds, REPEAT, not MODULATE with TCC)"),
    "RGBAQ's RGB not 0",
    "not an RGBA32 source, or an alpha test",
    "an axis not the area box, or its taps past the 9 x 14 window",
    "a TEX0 size short of the texture and its crop, or a texture smaller than the window",
    "its pipeline missing",
};

const char *rd__aura_alpha_why_text(int why)
{
    return why >= 0 && why < RD_AAL_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    int force; /* -1 none */
    int test;  /* -1 not run, 0 failed or not run with a reason, 1 passed */
    char words[240];
    uint64_t taken, seen, why[RD_AAL_WHY_COUNT];
    bool said[RD_AAL_WHY_COUNT], saidTaken;
    bool fixed; /* the module made again with the fetch rewrite (aalRefetch) */
} s_aal = {.env = -2, .asked = -1, .force = -1, .test = -1};

/* the 10 s line's sums (the window's thread takes them) */
static struct {
    uint64_t taken, seen, why[RD_AAL_WHY_COUNT];
} s_blk;

/* ----------------------------------------------------------------- pure */

int rd__aura_alpha_taps(uint32_t step32)
{
    if (step32 <= 64u) {
        return 0; /* not the box (gs_rs_kind) */
    }
    const uint32_t s = step32 < 1024u ? step32 : 1024u;
    /* gs_rs_count: ((lo + s - 1) >> 5) - (lo >> 5) + 1, largest at lo & 31 = 31 */
    return (int)((31u + s - 1u) / 32u + 1u);
}

bool rd__aura_alpha_seen(const IcoDrawCB *cb)
{
    const uint32_t both = (uint32_t)RD_FXF_ABOVE1X | (uint32_t)RD_FXF_OUT_PREMUL;
    return cb && (cb->mode[0] & both) == both;
}

int rd__aura_alpha_why(const IcoDrawCB *cb, const RdPipeKeyInt *key, const RdPipeKeyInt *start)
{
    if (!cb || !key || !start || key->fs != RD_FS_FX_FRAME ||
        memcmp(key, start, sizeof(*key)) != 0) {
        return RD_AAL_WHY_KEY;
    }
    const uint32_t m = cb->mode[0];
    if ((m & RD_AURA_ALPHA_FIXED) != RD_AURA_ALPHA_FIXED ||
        (m & ~(RD_AURA_ALPHA_FIXED | RD_AURA_ALPHA_FREE)) != 0u) {
        return RD_AAL_WHY_FLAGS; /* TFX 0 (MODULATE) among the clear bits */
    }
    if (cb->col[0] != 0u || cb->col[1] != 0u || cb->col[2] != 0u) {
        return RD_AAL_WHY_COLOUR;
    }
    if ((cb->mode[1] >> 8) != (uint32_t)ICO_TEXFMT_RGBA32 || ((cb->mode[2] >> 8) & 1u) != 0u) {
        return RD_AAL_WHY_TEXA; /* gs_texa_expand leaves RGBA32 as it is; ATE off */
    }
    const float stepsF = cb->scale[3];
    if (!(stepsF >= 0.0f) || !(stepsF < 16777216.0f)) {
        return RD_AAL_WHY_STEPS;
    }
    const uint32_t steps = (uint32_t)stepsF; /* the shader's uint(g_scale.w) */
    const int tx = rd__aura_alpha_taps(steps >> 12), ty = rd__aura_alpha_taps(steps & 4095u);
    if (tx == 0 || ty == 0 || tx > RD_AURA_ALPHA_NX || ty > RD_AURA_ALPHA_NY) {
        return RD_AAL_WHY_STEPS;
    }
    /* fx_axis_x and fx_axis_y are clamp(c, 0, n - 1) for every c: CLAMP
       (the flags above), a crop of k whole texels on x (k >= 0) and the TEX0
       sizes lsz >= n + k on x, >= n on y (the clamp to [0, lsz - 1] in the
       crop's frame never bites inside the texture) */
    if (!(cb->scale[2] >= 0.0f) || !(cb->tex[2] >= 1.0f) || !(cb->tex[2] < 65536.0f) ||
        !(cb->tex[3] >= 1.0f) || !(cb->tex[3] < 65536.0f)) {
        return RD_AAL_WHY_SIZE;
    }
    const double nx = floor((double)cb->tex[2]), ny = floor((double)cb->tex[3]);
    /* fx_src_crop16's round(scale.z tex.z 16) >> 4, bounded above with room
       for the float's rounding */
    const double kmax =
        cb->scale[2] > 0.0f ? ceil((double)cb->scale[2] * (double)cb->tex[2]) + 1.0 : 0.0;
    if ((double)cb->aux1[2] < nx + kmax || (double)cb->aux1[3] < ny) {
        return RD_AAL_WHY_SIZE;
    }
    if ((double)cb->tex[2] != nx || (double)cb->tex[3] != ny || nx < RD_AURA_ALPHA_NX ||
        ny < RD_AURA_ALPHA_NY) {
        return RD_AAL_WHY_SIZE;
    }
    return RD_AAL_WHY_NONE;
}

/* -------------------------------------------------------------- the switch */

int rd__aura_alpha_env(void)
{
    if (s_aal.env == -2) {
        const char *e = getenv("ICO_RD_AURA_ALPHA"); /* the tests' word: no config key */
        s_aal.env = e == NULL || e[0] == '\0'                      ? -1
                    : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                    : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                    : strcmp(e, "sabotage") == 0                   ? 2
                                                                   : -1;
        if (e != NULL && e[0] != '\0' && s_aal.env < 0) {
            rd__log("aura alpha: ICO_RD_AURA_ALPHA=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_aal.env;
}

bool rd__aura_alpha_asked(void)
{
    if (s_aal.asked < 0) {
        const int e = rd__aura_alpha_env();
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_aal.asked = (e >= 1 || (e < 0 && RD_AURA_ALPHA_DEFAULT)) && !lost ? 1 : 0;
        rd__log("aura alpha: %s (%s): the aura's AURA_WORK into WORK0 above 1x (the premultiplied "
                "add of the alpha alone, RGBAQ's RGB 0) by fx_aura_alpha_ps: the area box's alpha "
                "over a window of 9 x 14 loads at immediate offsets, no loop, in place of "
                "fx_frame_ps's two loops; held to the same bytes",
                s_aal.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0                  ? "ICO_RD_AURA_ALPHA=0"
                : e == 1                ? "ICO_RD_AURA_ALPHA=1"
                : e == 2                ? "ICO_RD_AURA_ALPHA=sabotage"
                : lost                  ? "the loss ladder: a start after a lost one"
                : RD_AURA_ALPHA_DEFAULT ? "the build's default, on in a release"
                                        : "the build's default");
    }
    return s_aal.asked != 0;
}

bool rd__aura_alpha_on(void)
{
    if (s_aal.force >= 0) {
        return s_aal.force == 1 && s_aal.test == 1;
    }
    return rd__aura_alpha_asked() && s_aal.test == 1;
}

void rd__aura_alpha_force(int v)
{
    s_aal.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__aura_alpha_test_state(const char **words)
{
    if (words) {
        *words = s_aal.words[0] ? s_aal.words : "not run";
    }
    return s_aal.test;
}

const char *rd__aura_alpha_fs_name(uint32_t fs)
{
    return fs == (uint32_t)RD_FS_AURA_ALPHA ? RD_AURA_ALPHA_NAME : NULL;
}

static void moduleFree(void)
{
    if (g_rd.hasDevice && g_rd.fs[RD_FS_AURA_ALPHA].id) {
        rhi_destroy_shader(g_rd.fs[RD_FS_AURA_ALPHA]);
    }
    g_rd.fs[RD_FS_AURA_ALPHA] = (RhiShader){0};
}

/* made in the self-test alone (nothing before its turn) */
static bool moduleMake(void)
{
    if (!ico_find_shader(RD_AURA_ALPHA_NAME)) {
        return false;
    }
    if (!g_rd.fs[RD_FS_AURA_ALPHA].id) {
        g_rd.fs[RD_FS_AURA_ALPHA] = rd__make_shader(RD_AURA_ALPHA_NAME);
    }
    return g_rd.fs[RD_FS_AURA_ALPHA].id != 0;
}

void rd__aura_alpha_init(void)
{
    moduleFree();
    s_aal.test = -1;
    s_aal.words[0] = '\0';
    s_aal.taken = s_aal.seen = 0;
    memset(s_aal.why, 0, sizeof(s_aal.why));
    memset(s_aal.said, 0, sizeof(s_aal.said));
    s_aal.saidTaken = false;
    s_aal.fixed = false;
    memset(&s_blk, 0, sizeof(s_blk));
}

void rd__aura_alpha_shutdown(void)
{
    moduleFree();
}

static void kept(int why, const IcoDrawCB *cb)
{
    s_aal.why[why]++;
    __atomic_fetch_add(&s_blk.why[why], 1u, __ATOMIC_RELAXED);
    if (why != RD_AAL_WHY_OFF && !s_aal.said[why]) {
        s_aal.said[why] = true;
        rd__log("aura alpha: a premultiplied add above 1x kept fx_frame_ps: %s, frame %u (flags "
                "0x%X, RGBAQ %u %u %u %u, steps %u x %u; reported once for this reason)",
                kWhy[why], g_rd.replayCounter, cb->mode[0], cb->col[0], cb->col[1], cb->col[2],
                cb->col[3], (uint32_t)cb->scale[3] >> 12, (uint32_t)cb->scale[3] & 4095u);
    }
}

bool rd__aura_alpha_pipe(const IcoDrawCB *cb, const RdPipeKeyInt *key, RhiPipeline *pipe,
                         RdPipeKeyInt *spec, const RdPipeKeyInt **use)
{
    if (!rd__aura_alpha_seen(cb) || !key || !pipe || !spec || !use) {
        return false; /* not a premultiplied add above 1x: not counted */
    }
    s_aal.seen++;
    __atomic_fetch_add(&s_blk.seen, 1u, __ATOMIC_RELAXED);
    if (!rd__aura_alpha_on()) {
        kept(RD_AAL_WHY_OFF, cb);
        return false;
    }
    int why = RD_AAL_WHY_NONE;
    if (g_rd.passSamples > 1) {
        why = RD_AAL_WHY_KEY; /* rd__get_pipeline would turn it multisampled */
    } else {
        const RdPipeKeyInt start = rd__paste_spec_general_key();
        why = rd__aura_alpha_why(cb, key, &start);
    }
    if (why != RD_AAL_WHY_NONE) {
        kept(why, cb);
        return false;
    }
    RdPipeKeyInt k = *key;
    k.fs = RD_FS_AURA_ALPHA;
    if (rd__pipeline_gathering()) {
        return false; /* a gathering replay names the reference's key */
    }
    const RhiPipeline p = g_rd.fs[RD_FS_AURA_ALPHA].id ? rd__get_pipeline(&k) : (RhiPipeline){0};
    if (!p.id) {
        kept(RD_AAL_WHY_PIPE, cb);
        return false;
    }
    *spec = k;
    *use = spec;
    *pipe = p;
    s_aal.taken++;
    __atomic_fetch_add(&s_blk.taken, 1u, __ATOMIC_RELAXED);
    if (!s_aal.saidTaken) {
        s_aal.saidTaken = true;
        rd__log("aura alpha: the aura's AURA_WORK into WORK0 by fx_aura_alpha_ps (the box of %u x "
                "%u 32nds, 9 x 14 loads a texel at immediate offsets), frame %u (reported once)",
                (uint32_t)cb->scale[3] >> 12, (uint32_t)cb->scale[3] & 4095u, g_rd.replayCounter);
    }
    return true;
}

void rd__aura_alpha_line(void)
{
    const uint64_t t = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t s = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_AAL_WHY_COUNT];
    for (int i = 0; i < RD_AAL_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (s == 0 || (t == 0 && w[RD_AAL_WHY_OFF] == s)) {
        return; /* none seen, or the unit not asked (a release) */
    }
    fprintf(stderr,
            "window: aura alpha: %llu of %llu premultiplied adds above 1x by fx_aura_alpha_ps (the "
            "aura's AURA_WORK into WORK0 at fixed taps), %llu kept on fx_frame_ps (%llu off, %llu "
            "key, %llu flags, %llu colour, %llu TEXA or alpha test, %llu steps, %llu sizes, %llu "
            "pipeline)\n",
            (unsigned long long)t, (unsigned long long)s, (unsigned long long)(s > t ? s - t : 0u),
            (unsigned long long)w[RD_AAL_WHY_OFF], (unsigned long long)w[RD_AAL_WHY_KEY],
            (unsigned long long)w[RD_AAL_WHY_FLAGS], (unsigned long long)w[RD_AAL_WHY_COLOUR],
            (unsigned long long)w[RD_AAL_WHY_TEXA], (unsigned long long)w[RD_AAL_WHY_STEPS],
            (unsigned long long)w[RD_AAL_WHY_SIZE], (unsigned long long)w[RD_AAL_WHY_PIPE]);
}

void rd__aura_alpha_text(char *out, size_t size)
{
    const char *words = NULL;
    (void)rd__aura_alpha_test_state(&words);
    snprintf(out, size,
             "aura alpha %s (self-test %s): %llu of %llu premultiplied adds above 1x by "
             "fx_aura_alpha_ps, %llu kept on fx_frame_ps (%llu steps, %llu colour)",
             rd__aura_alpha_on() ? "on" : "off", words, (unsigned long long)s_aal.taken,
             (unsigned long long)s_aal.seen,
             (unsigned long long)(s_aal.seen > s_aal.taken ? s_aal.seen - s_aal.taken : 0u),
             (unsigned long long)s_aal.why[RD_AAL_WHY_STEPS],
             (unsigned long long)s_aal.why[RD_AAL_WHY_COLOUR]);
}

void rd__aura_alpha_counts(uint64_t *taken, uint64_t *seen)
{
    if (taken) {
        *taken = s_aal.taken;
    }
    if (seen) {
        *seen = s_aal.seen;
    }
}

/* ------------------------------------------------------------ the self-test
 * A random RGBA8 source drawn into a random RGBA8 destination three times
 * (arm 0 fx_frame_ps, arm 1 fx_aura_alpha_ps, arm 2 fx_frame_ps again),
 * each through the premultiplied add's start-up key (rd__paste_spec_general_
 * key: the one play's WORK0 sprite asks for) and its twin, the sprite's
 * DrawCB as rd_fx_plan.c fills it for reduceCopyAlphaChannelOfWork1ToWork0
 * (UV from 16 over the GS frame, a WORK0 texel two GS columns and four GS
 * rows; MODULATE with TCC, both clamps, ABOVE1X, OUT_PREMUL, RGBA32), read
 * back and compared byte for byte: arm 0 against arm 2 (the reference
 * steady), arm 1 against arm 0.  Both pipelines are made before anything is
 * drawn; one missing is "not run", never "failed".  The destination has
 * columns and rows the sprite does not cover (the coverage's discard).
 * Three bands of rows, each a DrawCB form the gate takes:
 *   0  the game's: LINEAR, RGBAQ (0, 0, 0, 128), Cs As + Cd
 *   1  nearest, FBA, RGBAQ alpha 200 (the clamp at 255), Cs FIX + Cd FIX 37
 *   2  LINEAR, RGBAQ alpha 77, a TEXA mode word RGBA32 ignores
 * Cases:
 *   p4xl  the Pixel 4 XL's play: GS 816 wide at 3.75 x 3.214, Full pixel's
 *         crop of 9 texels (AURA_WORK 3042 wide), 64 GS rows (206 texels):
 *         steps 240 x 411, the 9 x 14 window's own
 *   2x    GS 96 x 56 at 2 x 2: steps 128 x 256
 *   edge  GS 128 x 32 at 2 x 2, UV from 3 GS texels before the texture to 3
 *         past it on both axes (every clamp reached): steps 134 x 304
 * Sabotage (ICO_RD_AURA_ALPHA=sabotage): arm 1's U one GS texel on. */
#define AAL_CASES 3u
#define AAL_BANDS 3u

typedef struct AalCase {
    const char *name;
    uint32_t gw, gh; /* the source's GS frame */
    float sx, sy;    /* its texels a GS texel */
    uint32_t crop;   /* Full pixel's left-out texels a side */
    uint32_t rw, rh; /* the sprite's texels in the destination (scale 1) */
    uint32_t dw, dh; /* the destination's (the rest not covered) */
    int32_t du;      /* UV past each end, 16ths */
} AalCase;

static const AalCase kCases[AAL_CASES] = {
    {"p4xl", 816, 64, 3.75f, 3.214f, 9, 408, 16, 412, 20, 0},
    {"2x", 96, 56, 2.0f, 2.0f, 0, 48, 14, 50, 16, 0},
    {"edge", 128, 32, 2.0f, 2.0f, 0, 64, 8, 66, 10, 48},
};

static uint8_t aalLevel(uint32_t i, uint32_t seed)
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

static uint32_t aalSrcW(const AalCase *c)
{
    return (uint32_t)lrintf((float)c->gw * c->sx) - 2u * c->crop;
}

static uint32_t aalSrcH(const AalCase *c)
{
    return (uint32_t)lrintf((float)c->gh * c->sy);
}

/* band b's DrawCB for case c (rd_fx_plan.c fxDraw's words); sabotage: U one
   GS texel on */
static void aalCb(const AalCase *c, uint32_t b, IcoDrawCB *cb, bool sabotage)
{
    static const struct {
        uint32_t flags;
        uint8_t a, fix, texa;
        uint8_t blend;
    } kBand[AAL_BANDS] = {
        {RD_AURA_ALPHA_FIXED | (uint32_t)RD_FXF_LINEAR, 128, 0, 0, RD_BLEND_CS_AS_ADD_CD},
        {RD_AURA_ALPHA_FIXED | (uint32_t)RD_FXF_FBA, 200, 37, 0, RD_BLEND_CS_FIX_ADD_CD},
        {RD_AURA_ALPHA_FIXED | (uint32_t)RD_FXF_LINEAR, 77, 0, 0x2A, RD_BLEND_CS_AS_ADD_CD},
    };

    const uint32_t sw = aalSrcW(c), sh = aalSrcH(c);
    const int32_t ox = (int32_t)(2048u - (c->dw >> 1)), oy = (int32_t)(2048u - (c->dh >> 1));
    memset(cb, 0, sizeof(*cb));
    cb->col[3] = kBand[b].a;
    cb->mode[0] = kBand[b].flags;
    cb->mode[1] = kBand[b].texa | ((uint32_t)ICO_TEXFMT_RGBA32 << 8);
    cb->mode[2] = 3u | (1u << 16); /* an ATST and AFAIL word with ATE off: ignored */
    cb->mode[3] = 50u;
    cb->blend[0] = rd__alpha_register(kBand[b].blend);
    cb->blend[1] = kBand[b].fix;
    cb->blend[2] = 1u; /* COLCLAMP */
    cb->param[0] = (float)(16 * ox);
    cb->param[1] = (float)(16 * oy);
    cb->param[2] = (float)(16 * ox + 16 * (int32_t)c->rw);
    cb->param[3] = (float)(16 * oy + 16 * (int32_t)c->rh);
    const int32_t shift = sabotage ? 16 : 0;
    cb->uvRect[0] = (float)(16 - c->du + shift);
    cb->uvRect[1] = (float)(16 - c->du);
    cb->uvRect[2] = (float)(16 + 16 * (int32_t)c->gw + c->du + shift);
    cb->uvRect[3] = (float)(16 + 16 * (int32_t)c->gh + c->du);
    cb->tex[0] = (float)pow2At(c->gw);
    cb->tex[1] = (float)pow2At(c->gh);
    cb->tex[2] = (float)sw;
    cb->tex[3] = (float)sh;
    cb->scale[0] = c->sx;
    cb->scale[1] = c->sy;
    cb->scale[2] = c->crop ? (float)c->crop / (float)sw : 0.0f;
    /* the steps from the unsabotaged UV spans (the gate's window the same) */
    const double kx =
        (double)(16 * (int32_t)c->gw + 2 * c->du) / (double)(16 * c->rw) * (double)c->sx * 32.0;
    const double ky =
        (double)(16 * (int32_t)c->gh + 2 * c->du) / (double)(16 * c->rh) * (double)c->sy * 32.0;
    const uint32_t stx = (uint32_t)floor(kx + 0.5), sty = (uint32_t)floor(ky + 0.5);
    cb->scale[3] = (float)(stx * 4096u + sty);
    rd__replay_blur_aux1(cb);
}

typedef struct AalOut {
    const char *why;
    int bad, badArm;
    uint8_t got[4], want[4];
} AalOut;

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

static bool aalRun(const AalCase *c, bool sabotage, AalOut *o, uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t sw = aalSrcW(c), sh = aalSrcH(c), w = c->dw, h = c->dh;
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t sPitch = (sw * 4u + a - 1u) / a * a, dPitch = (w * 4u + a - 1u) / a * a;
    const uint64_t sBytes = (uint64_t)sPitch * sh, dBytes = (uint64_t)dPitch * h;
    RhiTexture src = rhi_create_texture(&(RhiTextureDesc){
        sw, sh, 1, fmt, RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, "rd aura alpha source", 0});
    RhiTexture dst = rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt,
                                                          RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED |
                                                              RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST |
                                                              rd__dst_target_usage(fmt, NULL),
                                                          "rd aura alpha test WORK0", 0});
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){sBytes + dBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd aura alpha test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(w * 4u + 1024u) * h + 4096u;
    uint8_t *back[3] = {malloc(backSize), malloc(backSize), malloc(backSize)};
    uint32_t pitch[3] = {0, 0, 0};
    o->why = NULL;
    IcoDrawCB cbRef[AAL_BANDS], cbFix[AAL_BANDS];
    const RdPipeKeyInt kr = rd__paste_spec_general_key();
    RdPipeKeyInt kf = kr;
    kf.fs = RD_FS_AURA_ALPHA;
    for (uint32_t b = 0; b < AAL_BANDS; b++) {
        aalCb(c, b, &cbRef[b], false);
        aalCb(c, b, &cbFix[b], sabotage);
        if (!o->why && (rd__aura_alpha_why(&cbRef[b], &kr, &kr) != RD_AAL_WHY_NONE ||
                        rd__aura_alpha_why(&cbFix[b], &kr, &kr) != RD_AAL_WHY_NONE)) {
            o->why = "a band refused by the gate";
        }
    }
    if (!o->why && (!src.id || !dst.id || !m || !back[0] || !back[1] || !back[2])) {
        o->why = "no memory for its textures";
    }
    /* both pipelines made before anything is drawn */
    const RhiPipeline pr = o->why ? (RhiPipeline){0} : rd__get_pipeline(&kr);
    const RhiPipeline pf = o->why ? (RhiPipeline){0} : rd__get_pipeline(&kf);
    if (!o->why && (!pr.id || !pf.id)) {
        o->why = "its pipelines not made";
    }
    if (!o->why) {
        for (uint32_t y = 0; y < sh; y++) {
            for (uint32_t x = 0; x < sw * 4u; x++) {
                m[(size_t)y * sPitch + x] = aalLevel(y * sw * 4u + x, 51u);
            }
        }
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w * 4u; x++) {
                m[sBytes + (size_t)y * dPitch + x] = aalLevel(y * w * 4u + x, 52u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
    }
    RhiState ss = RHI_STATE_UNDEFINED, ds = RHI_STATE_UNDEFINED;
    const float ox = (float)(2048u - (w >> 1)), oy = (float)(2048u - (h >> 1));
    for (uint32_t arm = 0; !o->why && arm < 3u; arm++) {
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            o->why = "no command list";
            break;
        }
        rd__upload_textures(cl);
        if (arm == 0u) {
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, 0, sPitch, src, 0, (RhiRect){0, 0, sw, sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
        }
        /* the destination's random bytes again for each arm */
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_DST);
        rhi_cmd_copy_buffer_to_texture(cl, up, sBytes, dPitch, dst, 0, (RhiRect){0, 0, w, h});
        rd__transition(cl, dst, &ds, RHI_STATE_RENDER_TARGET);
        /* WORK0's FrameCB: its origin, scale 1, no crop */
        const RdUniform frame =
            rd__frame_group_ex(w, h, ox, oy, 1.0f / 16777216.0f, 1.0f, 1.0f, 1.0f);
        RhiBinding bd[3];
        bd[0] = texBinding(1, src);
        memset(&bd[1], 0, sizeof(bd[1]));
        bd[1].slot = 1;
        bd[1].type = RHI_BIND_SAMPLER;
        bd[1].sampler =
            rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
        bd[2] = texBinding(2, g_rd.dummy); /* no destination read */
        const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
        if (!g.id || !frame.group.id) {
            o->why = "no bind group";
        }
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = dst;
        p.color[0].load = RHI_LOAD_LOAD; /* the random destination */
        p.color[0].store = RHI_STORE_STORE;
        p.colorCount = 1;
        p.width = w;
        p.height = h;
        rhi_cmd_begin_render_pass(cl, &p);
        const RhiViewport vp = {0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
        rhi_cmd_set_viewport(cl, &vp);
        const bool fix = arm == 1u;
        for (uint32_t b = 0; !o->why && b < AAL_BANDS; b++) {
            const uint32_t y0 = h * b / AAL_BANDS, y1 = h * (b + 1u) / AAL_BANDS;
            const RhiRect band = {0, (int32_t)y0, w, y1 - y0};
            rhi_cmd_set_scissor(cl, &band);
            rd__set_pipeline(cl, fix ? pf : pr, fix ? &kf : &kr);
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, rd__draw_group(fix ? &cbFix[b] : &cbRef[b]));
            rhi_cmd_set_bind_group(cl, 2, g);
            rhi_cmd_draw(cl, 3, 0, 1);
        }
        rhi_cmd_end_render_pass(cl);
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_SRC);
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_wait_idle();
        if (!o->why &&
            (!rhi_readback_texture(dst, RHI_ASPECT_COLOR, back[arm], backSize, &pitch[arm]) ||
             pitch[arm] < w * 4u || (size_t)pitch[arm] * h > backSize)) {
            o->why = "its readback failed";
        }
    }
    /* arm 0 against arm 2 first (a reference that does not give its own
       bytes twice is no verdict), then the fixed taps against arm 0 */
    for (uint32_t k = 2u; !o->why && k >= 1u && o->bad < 0; k--) {
        for (uint32_t i = 0; i < w * h; i++) {
            const uint32_t x = i % w, y = i / w;
            const uint8_t *r0 = back[0] + (size_t)y * pitch[0] + x * 4u;
            const uint8_t *rk = back[k] + (size_t)y * pitch[k] + x * 4u;
            if (memcmp(r0, rk, 4) != 0) {
                o->bad = (int)i;
                o->badArm = (int)k;
                memcpy(o->want, r0, 4);
                memcpy(o->got, rk, 4);
                break;
            }
        }
    }
    if (!o->why) {
        *texels += (uint64_t)w * h;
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
    for (int k = 0; k < 3; k++) {
        free(back[k]);
    }
    return o->why == NULL;
}

/* not run: held for the run, never "failed" (the module released) */
static bool aalNotRun(const char *words)
{
    s_aal.test = 0;
    snprintf(s_aal.words, sizeof(s_aal.words), "not run: %s", words);
    moduleFree();
    rd__log("aura alpha: held for the run (self-test %s): fx_frame_ps draws the sprite",
            s_aal.words);
    return false;
}

static bool aalRefetch(const char *words);

static bool aalFail(const char *words)
{
    s_aal.test = 0;
    snprintf(s_aal.words, sizeof(s_aal.words), "%s", words);
    moduleFree();
    rd__log("aura alpha: off for the run (self-test %s): fx_frame_ps draws the sprite",
            s_aal.words);
    return false;
}

bool rd__aura_alpha_selftest(void)
{
    if (s_aal.test >= 0) {
        return s_aal.test == 1;
    }
    if (!g_rd.inited || !g_rd.hasDevice || !rd__aura_alpha_asked()) {
        return true; /* not asked here: nothing made, nothing to check */
    }
    if (!g_rd.fs[RD_FS_FX_FRAME].id || !g_rd.vs[RD_VS_FX_RECT].id) {
        return aalNotRun("no fx_frame_ps, its reference");
    }
    /* its module made here, after every check that runs before it */
    if (!moduleMake()) {
        return aalNotRun("its entry is not in this build");
    }
    const bool sabotage = rd__aura_alpha_env() == 2;
    uint64_t texels = 0;
    for (uint32_t i = 0; i < AAL_CASES; i++) {
        const AalCase *c = &kCases[i];
        AalOut o;
        memset(&o, 0, sizeof(o));
        o.bad = -1;
        char words[200];
        if (!aalRun(c, sabotage, &o, &texels)) {
            snprintf(words, sizeof(words), "%s, case %s", o.why, c->name);
            return aalNotRun(words);
        }
        /* no brackets in the words: the tests read them up to the next ')' */
        if (o.bad >= 0) {
            snprintf(words, sizeof(words),
                     "failed at texel %d, %u %u, of case %s, %s: %02X%02X%02X%02X for "
                     "%02X%02X%02X%02X%s",
                     o.bad, (uint32_t)o.bad % c->dw, (uint32_t)o.bad / c->dw, c->name,
                     o.badArm == 2 ? "fx_frame_ps not steady" : "the fixed taps apart", o.got[0],
                     o.got[1], o.got[2], o.got[3], o.want[0], o.want[1], o.want[2], o.want[3],
                     sabotage ? ", ICO_RD_AURA_ALPHA=sabotage" : "");
            if (o.badArm != 2 && !sabotage && aalRefetch(words)) {
                texels = 0;
                i = UINT32_MAX; /* every case again from the first (the loop's ++) */
                continue;
            }
            return aalFail(words);
        }
    }
    s_aal.test = 1;
    snprintf(s_aal.words, sizeof(s_aal.words),
             "passed: %llu texels of WORK0 the same as fx_frame_ps's at steps 240 x 411, 128 x "
             "256 and 134 x 304, three forms each%s",
             (unsigned long long)texels,
             s_aal.fixed ? ", the text's constant-offset fetches as texelFetch at P + offset" : "");
    rd__log("aura alpha: %s (self-test %s)", rd__aura_alpha_asked() ? "on" : "off", s_aal.words);
    return true;
}

/* The text as written failed on OpenGL ES with the fixed taps apart: the
 * module made again with its constant-offset fetches written as
 * texelFetch(P + offset) (rd__refetch_module, the same value by the GLSL
 * ES specification; crack straight's retry, rd_crack_straight.c csRefetch),
 * once; true when the self-test is to run again.  Decided by this
 * self-test on the device; logged with the first failure. */
static bool aalRefetch(const char *words)
{
    if (rhi_backend() != RHI_BACKEND_OPENGL_ES || s_aal.fixed) {
        return false;
    }
    const bool ok = rd__refetch_module(RD_AURA_ALPHA_NAME, &g_rd.fs[RD_FS_AURA_ALPHA],
                                       (uint8_t)RD_FS_AURA_ALPHA);
    s_aal.fixed = ok;
    rd__log("aura alpha: the self-test with the text as written %s; %s", words,
            ok ? "the module made again with its constant-offset fetches as texelFetch at P + "
                 "offset (the same value), the self-test run again"
               : "the module with the fetch rewrite not made: not run again");
    return ok;
}
