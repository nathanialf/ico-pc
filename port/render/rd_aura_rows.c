/* rd_aura_rows.c: the aura's SCENE into ROWBOX by a fixed window of loads
 * (rd_aura_rows.h says what, why and why exact). */
#include "rd_aura_rows.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_crack_straight.h" /* rd__refetch_module: the retry with the fetch rewrite */
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_AFR_WHY_COUNT] = {
    "by the fixed taps",
    "off",
    "not the box, or a step no window holds",
    "REPEAT on x, or a TEX0 size short of the texture and its crop",
    "not an RGBA32 source",
    "the source narrower than the window",
    "its pipeline missing",
};

const char *rd__aura_rows_why_text(int why)
{
    return why >= 0 && why < RD_AFR_WHY_COUNT ? kWhy[why] : "?";
}

/* the two windows' entries */
static const struct {
    const char *name;
    RdFsId fs;
    int wx;
} kEntry[2] = {
    {"fx_aura_rows16_ps", RD_FS_AURA_ROWS16, 16},
    {"fx_aura_rows24_ps", RD_FS_AURA_ROWS24, 24},
};

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    int force; /* -1 none */
    int test;  /* -1 not run, 0 failed or not run with a reason, 1 passed */
    char words[240];
    uint64_t fixed[2], kept, why[RD_AFR_WHY_COUNT];
    bool said[RD_AFR_WHY_COUNT], saidFixed[2];
    bool refetched; /* the modules made again with the fetch rewrite (afrRefetch) */
} s_afr = {.env = -2, .asked = -1, .force = -1, .test = -1};

/* the 10 s line's sums (the window's thread takes them) */
static struct {
    uint64_t fixed[2], kept, why[RD_AFR_WHY_COUNT];
} s_blk;

/* ----------------------------------------------------------------- pure */

int rd__aura_rows_window(uint32_t sx)
{
    /* a box of S 32nds touches at most floor((S + 30) / 32) + 1 texels: W
       taps hold S <= 32 W - 31 */
    if (sx <= 64u) {
        return 0; /* not the box (gs_rs_kind) */
    }
    return sx <= 32u * 16u - 31u ? 16 : sx <= 32u * 24u - 31u ? 24 : 0;
}

int rd__aura_rows_why(const IcoDrawCB *cb, int *wx)
{
    if (!cb) {
        return RD_AFR_WHY_STEPS;
    }
    const float stepsF = cb->scale[3];
    if (!(stepsF >= 0.0f) || !(stepsF < 16777216.0f)) {
        return RD_AFR_WHY_STEPS;
    }
    const uint32_t steps = (uint32_t)stepsF; /* the shader's uint(g_scale.w) */
    const int w = rd__aura_rows_window(steps >> 12);
    if (w == 0) {
        return RD_AFR_WHY_STEPS;
    }
    /* fx_axis_x is clamp(c, 0, W - 1) for every c: CLAMP on x, a crop of k
       whole texels (k >= 0) and the TEX0 size lsz >= W + k (the clamp to
       [0, lsz - 1] in the crop's frame never bites inside the texture) */
    if ((cb->mode[0] & (uint32_t)RD_FXF_CLAMP_S) == 0u || !(cb->scale[2] >= 0.0f) ||
        !(cb->tex[2] >= 1.0f) || !(cb->tex[2] < 65536.0f)) {
        return RD_AFR_WHY_CLAMP;
    }
    const double n = floor((double)cb->tex[2]);
    /* fx_src_crop16's round(scale.z tex.z 16) >> 4, bounded above with room
       for the float's rounding */
    const double kmax =
        cb->scale[2] > 0.0f ? ceil((double)cb->scale[2] * (double)cb->tex[2]) + 1.0 : 0.0;
    if ((double)cb->aux1[2] < n + kmax) {
        return RD_AFR_WHY_CLAMP;
    }
    if ((cb->mode[1] >> 8) != (uint32_t)ICO_TEXFMT_RGBA32) {
        return RD_AFR_WHY_TEXA; /* gs_texa_expand leaves only RGBA32 as it is */
    }
    if (n < (double)w || (double)cb->tex[2] != n) {
        return RD_AFR_WHY_WIDTH;
    }
    if (wx) {
        *wx = w;
    }
    return RD_AFR_WHY_NONE;
}

/* -------------------------------------------------------------- the switch */

int rd__aura_rows_env(void)
{
    if (s_afr.env == -2) {
        const char *e = getenv("ICO_RD_AURA_ROWS"); /* the tests' word: no config key */
        s_afr.env = e == NULL || e[0] == '\0'                      ? -1
                    : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                    : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                    : strcmp(e, "sabotage") == 0                   ? 2
                                                                   : -1;
        if (e != NULL && e[0] != '\0' && s_afr.env < 0) {
            rd__log("aura rows: ICO_RD_AURA_ROWS=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_afr.env;
}

bool rd__aura_rows_asked(void)
{
    if (s_afr.asked < 0) {
        const int e = rd__aura_rows_env();
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_afr.asked = (e >= 1 || (e < 0 && RD_AURA_ROWS_DEFAULT)) && !lost ? 1 : 0;
        rd__log("aura rows: %s (%s): the aura's SCENE into ROWBOX, the area box's rounded rows, by "
                "a fixed window of loads (fx_aura_rows16_ps, fx_aura_rows24_ps: no loop, every tap "
                "a load at an immediate offset) in place of fx_aura_rows_ps's loop, held to the "
                "same bytes",
                s_afr.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0                 ? "ICO_RD_AURA_ROWS=0"
                : e == 1               ? "ICO_RD_AURA_ROWS=1"
                : e == 2               ? "ICO_RD_AURA_ROWS=sabotage"
                : lost                 ? "the loss ladder: a start after a lost one"
                : RD_AURA_ROWS_DEFAULT ? "the build's default, on in a release"
                                       : "the build's default");
    }
    return s_afr.asked != 0;
}

bool rd__aura_rows_on(void)
{
    if (s_afr.force >= 0) {
        return s_afr.force == 1 && s_afr.test == 1;
    }
    return rd__aura_rows_asked() && s_afr.test == 1;
}

void rd__aura_rows_force(int v)
{
    s_afr.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__aura_rows_test_state(const char **words)
{
    if (words) {
        *words = s_afr.words[0] ? s_afr.words : "not run";
    }
    return s_afr.test;
}

const char *rd__aura_rows_fs_name(uint32_t fs)
{
    for (int i = 0; i < 2; i++) {
        if ((uint32_t)kEntry[i].fs == fs) {
            return kEntry[i].name;
        }
    }
    return NULL;
}

static void modulesFree(void)
{
    for (int i = 0; i < 2; i++) {
        if (g_rd.hasDevice && g_rd.fs[kEntry[i].fs].id) {
            rhi_destroy_shader(g_rd.fs[kEntry[i].fs]);
        }
        g_rd.fs[kEntry[i].fs] = (RhiShader){0};
    }
}

/* made in the self-test alone (nothing before its turn) */
static bool modulesMake(void)
{
    for (int i = 0; i < 2; i++) {
        if (!ico_find_shader(kEntry[i].name)) {
            return false;
        }
        if (!g_rd.fs[kEntry[i].fs].id) {
            g_rd.fs[kEntry[i].fs] = rd__make_shader(kEntry[i].name);
        }
        if (!g_rd.fs[kEntry[i].fs].id) {
            return false;
        }
    }
    return true;
}

void rd__aura_rows_init(void)
{
    modulesFree();
    s_afr.test = -1;
    s_afr.words[0] = '\0';
    memset(s_afr.fixed, 0, sizeof(s_afr.fixed));
    s_afr.kept = 0;
    memset(s_afr.why, 0, sizeof(s_afr.why));
    s_afr.refetched = false;
    memset(s_afr.said, 0, sizeof(s_afr.said));
    memset(s_afr.saidFixed, 0, sizeof(s_afr.saidFixed));
    memset(&s_blk, 0, sizeof(s_blk));
}

void rd__aura_rows_shutdown(void)
{
    modulesFree();
}

static RdPipeKeyInt rowsKey(RdFsId fs)
{
    return rd__post_key(RD_VS_FX_RECT, fs, RHI_FMT_RGBA16_UINT);
}

static void kept(int why)
{
    s_afr.kept++;
    s_afr.why[why]++;
    __atomic_fetch_add(&s_blk.kept, 1u, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_blk.why[why], 1u, __ATOMIC_RELAXED);
    if (why != RD_AFR_WHY_OFF && !s_afr.said[why]) {
        s_afr.said[why] = true;
        rd__log("aura rows: the aura's SCENE into ROWBOX kept fx_aura_rows_ps: %s, frame %u "
                "(reported once for this reason)",
                kWhy[why], g_rd.replayCounter);
    }
}

void rd__aura_rows_pick(const IcoDrawCB *cb, RdPipeKeyInt *key)
{
    if (!cb || !key || key->fs != RD_FS_FX_AURA_ROWS) {
        return;
    }
    if (!rd__aura_rows_on()) {
        kept(RD_AFR_WHY_OFF);
        return;
    }
    int wx = 0;
    const int why = rd__aura_rows_why(cb, &wx);
    if (why != RD_AFR_WHY_NONE) {
        kept(why);
        return;
    }
    const int i = wx == 16 ? 0 : 1;
    const RdPipeKeyInt k = rowsKey(kEntry[i].fs);
    if (rd__pipeline_gathering()) {
        return; /* a gathering replay names the reference's key */
    }
    if (!g_rd.fs[kEntry[i].fs].id || !rd__get_pipeline(&k).id) {
        kept(RD_AFR_WHY_PIPE);
        return;
    }
    *key = k;
    s_afr.fixed[i]++;
    __atomic_fetch_add(&s_blk.fixed[i], 1u, __ATOMIC_RELAXED);
    if (!s_afr.saidFixed[i]) {
        s_afr.saidFixed[i] = true;
        rd__log("aura rows: the aura's SCENE into ROWBOX by %s (the box of %u 32nds, %d loads a "
                "texel at immediate offsets), frame %u (reported once)",
                kEntry[i].name, (uint32_t)cb->scale[3] >> 12, wx, g_rd.replayCounter);
    }
}

void rd__aura_rows_line(void)
{
    uint64_t f[2], w[RD_AFR_WHY_COUNT];
    for (int i = 0; i < 2; i++) {
        f[i] = __atomic_exchange_n(&s_blk.fixed[i], 0, __ATOMIC_RELAXED);
    }
    const uint64_t k = __atomic_exchange_n(&s_blk.kept, 0, __ATOMIC_RELAXED);
    for (int i = 0; i < RD_AFR_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (f[0] + f[1] == 0 && k == w[RD_AFR_WHY_OFF]) {
        return;
    }
    fprintf(stderr,
            "window: aura rows: %llu of %llu reads of SCENE into ROWBOX at fixed taps (%llu by "
            "fx_aura_rows16_ps, %llu by fx_aura_rows24_ps), %llu by fx_aura_rows_ps (%llu off, "
            "%llu steps, %llu addressing, %llu TEXA, %llu width, %llu pipeline)\n",
            (unsigned long long)(f[0] + f[1]), (unsigned long long)(f[0] + f[1] + k),
            (unsigned long long)f[0], (unsigned long long)f[1], (unsigned long long)k,
            (unsigned long long)w[RD_AFR_WHY_OFF], (unsigned long long)w[RD_AFR_WHY_STEPS],
            (unsigned long long)w[RD_AFR_WHY_CLAMP], (unsigned long long)w[RD_AFR_WHY_TEXA],
            (unsigned long long)w[RD_AFR_WHY_WIDTH], (unsigned long long)w[RD_AFR_WHY_PIPE]);
}

void rd__aura_rows_text(char *out, size_t size)
{
    const char *words = NULL;
    (void)rd__aura_rows_test_state(&words);
    snprintf(out, size,
             "aura rows %s (self-test %s): %llu reads at fixed taps (%llu by fx_aura_rows16_ps, "
             "%llu by fx_aura_rows24_ps), %llu by fx_aura_rows_ps (%llu steps, %llu addressing)",
             rd__aura_rows_on() ? "on" : "off", words,
             (unsigned long long)(s_afr.fixed[0] + s_afr.fixed[1]),
             (unsigned long long)s_afr.fixed[0], (unsigned long long)s_afr.fixed[1],
             (unsigned long long)s_afr.kept, (unsigned long long)s_afr.why[RD_AFR_WHY_STEPS],
             (unsigned long long)s_afr.why[RD_AFR_WHY_CLAMP]);
}

void rd__aura_rows_counts(uint64_t *fixed, uint64_t *keptOut)
{
    if (fixed) {
        *fixed = s_afr.fixed[0] + s_afr.fixed[1];
    }
    if (keptOut) {
        *keptOut = s_afr.kept;
    }
}

/* ------------------------------------------------------------ the self-test
 * A random RGBA8 source read into a ROWBOX of each case's size three times
 * (arm 0 fx_aura_rows_ps, arm 1 the case's fixed entry, arm 2 fx_aura_rows_ps
 * again), each through the rows pass's own key, DrawCB and FrameCB as
 * rd_aura_box.c draws them (copyCurrentFBToFeedBackArea's sprite: UV from
 * 8 over the GS frame, a FEED128 column four GS texels; MODULATE with TCC,
 * both clamps, RGBA32), read back (RGBA16 UINT) and compared texel for
 * texel: arm 0 against arm 2 (the reference steady), arm 1 against arm 0.
 * The sprite covers every column, so both write every texel.  Cases:
 *   p4xl  the Pixel 4 XL's play: GS 816 wide at 3.75, Full pixel's crop of
 *         9 texels (SCENE 3042), ROWBOX 204 wide: step 480, the 16 window
 *   pvr   the PowerVR phone's Auto: GS 512 at 4.617 (2364), ROWBOX 128:
 *         step 590, the 24 window
 *   edge  GS 256 at 2 (512), ROWBOX 64, U from 3 GS texels before the
 *         texture to 3 past it (both clamps reached): step 262, 16
 * 24 rows each (a row's sum does not depend on the others).  Sabotage
 * (ICO_RD_AURA_ROWS=sabotage): arm 1's U one GS texel on. */
#define AFR_CASES 3u
#define AFR_ROWS 24u

typedef struct AfrCase {
    const char *name;
    uint32_t gw;   /* the GS frame's width */
    float scale;   /* SCENE texels a GS texel across */
    uint32_t crop; /* Full pixel's left-out texels a side */
    int32_t du;    /* U past each end, 16ths */
} AfrCase;

static const AfrCase kCases[AFR_CASES] = {
    {"p4xl", 816, 3.75f, 9, 0},
    {"pvr", 512, 4.617f, 0, 0},
    {"edge", 256, 2.0f, 0, 48},
};

static uint8_t afrLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x3C6EF372u;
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

static uint32_t afrSrcW(const AfrCase *c)
{
    return (uint32_t)lrintf((float)c->gw * c->scale) - 2u * c->crop;
}

/* the rows pass's DrawCB for case c (rd_replay.c doBlurSpriteDraw's words;
   blurAbove1xSteps' steps) */
static void afrCb(const AfrCase *c, IcoDrawCB *cb, bool sabotage)
{
    const uint32_t fw = c->gw / 4u, sw = afrSrcW(c);
    const int32_t ox = (int32_t)(2048u - (fw >> 1)), oy = (int32_t)(2048u - (AFR_ROWS >> 1));
    memset(cb, 0, sizeof(*cb));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = 128u;
    }
    cb->mode[0] = (uint32_t)RD_FXF_TEXTURED | (uint32_t)RD_FXF_TCC | (uint32_t)RD_FXF_LINEAR |
                  (uint32_t)RD_FXF_CLAMP_S | (uint32_t)RD_FXF_CLAMP_T | (uint32_t)RD_FXF_ABOVE1X;
    cb->mode[1] = (uint32_t)ICO_TEXFMT_RGBA32 << 8;
    cb->blend[2] = 1u;
    cb->param[0] = (float)(16 * ox);
    cb->param[1] = (float)(16 * oy);
    cb->param[2] = (float)(16 * ox + 16 * (int32_t)fw);
    cb->param[3] = (float)(16 * oy + 16 * (int32_t)AFR_ROWS);
    const int32_t shift = sabotage ? 16 : 0;
    cb->uvRect[0] = (float)(8 - c->du + shift);
    cb->uvRect[1] = 8.0f;
    cb->uvRect[2] = (float)(16 * (int32_t)c->gw + c->du + shift);
    cb->uvRect[3] = (float)(16 * (int32_t)AFR_ROWS);
    cb->tex[0] = (float)pow2At(c->gw);
    cb->tex[1] = (float)pow2At(AFR_ROWS);
    cb->tex[2] = (float)sw;
    cb->tex[3] = (float)AFR_ROWS;
    cb->scale[0] = c->scale;
    cb->scale[1] = 1.0f;
    cb->scale[2] = c->crop ? (float)c->crop / (float)sw : 0.0f;
    /* the steps from the unsabotaged U span (the gate's window the same) */
    const double kx =
        (double)(16 * (int32_t)c->gw + 2 * c->du - 8) / (double)(16 * fw) * (double)c->scale * 32.0;
    const uint32_t sx = (uint32_t)floor(kx + 0.5), sy = 411u;
    cb->scale[3] = (float)(sx * 4096u + sy);
    rd__replay_blur_aux1(cb);
}

typedef struct AfrOut {
    const char *why;
    int bad, badArm;
    uint16_t got[4], want[4];
} AfrOut;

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

static bool afrRun(const AfrCase *c, bool sabotage, AfrOut *o, uint64_t *texels, int *usedWx)
{
    const uint32_t w = c->gw / 4u, h = AFR_ROWS, sw = afrSrcW(c), sh = AFR_ROWS;
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t sPitch = (sw * 4u + a - 1u) / a * a;
    const uint64_t sBytes = (uint64_t)sPitch * sh;
    RhiTexture src = rhi_create_texture(&(RhiTextureDesc){sw, sh, 1, RHI_FMT_RGBA8_UNORM,
                                                          RHI_TEX_SAMPLED | RHI_TEX_COPY_DST,
                                                          "rd aura rows source", 0});
    RhiTexture rows = rhi_create_texture(&(RhiTextureDesc){
        w, h, 1, RHI_FMT_RGBA16_UINT, RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC,
        "rd aura rows test ROWBOX", 0});
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd aura rows test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(w * 8u + 1024u) * h + 4096u;
    uint8_t *back[3] = {malloc(backSize), malloc(backSize), malloc(backSize)};
    uint32_t pitch[3] = {0, 0, 0};
    o->why = NULL;
    IcoDrawCB cbRef, cbFix;
    afrCb(c, &cbRef, false);
    afrCb(c, &cbFix, sabotage);
    int wx = 0;
    if (!src.id || !rows.id || !m || !back[0] || !back[1] || !back[2]) {
        o->why = "no memory for its textures";
    } else if (rd__aura_rows_why(&cbRef, &wx) != RD_AFR_WHY_NONE ||
               rd__aura_rows_why(&cbFix, NULL) != RD_AFR_WHY_NONE) {
        o->why = "the case refused by the gate";
    }
    *usedWx = wx;
    const RdPipeKeyInt kr = rowsKey(RD_FS_FX_AURA_ROWS);
    const RdPipeKeyInt kf = rowsKey(wx == 24 ? RD_FS_AURA_ROWS24 : RD_FS_AURA_ROWS16);
    const RhiPipeline pr = o->why ? (RhiPipeline){0} : rd__get_pipeline(&kr);
    const RhiPipeline pf = o->why ? (RhiPipeline){0} : rd__get_pipeline(&kf);
    if (!o->why && (!pr.id || !pf.id)) {
        o->why = "its pipelines missing";
    }
    if (!o->why) {
        for (uint32_t y = 0; y < sh; y++) {
            for (uint32_t x = 0; x < sw * 4u; x++) {
                m[(size_t)y * sPitch + x] = afrLevel(y * sw * 4u + x, 41u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
    }
    RhiState ss = RHI_STATE_UNDEFINED, rs = RHI_STATE_UNDEFINED;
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
        /* rd_aura_box.c's FrameCB: FEED128's origin, scale 1, no crop */
        const RdUniform frame =
            rd__frame_group_ex(w, h, ox, oy, 1.0f / 16777216.0f, 1.0f, 1.0f, 1.0f);
        RhiBinding bd[3];
        bd[0] = texBinding(1, src);
        memset(&bd[1], 0, sizeof(bd[1]));
        bd[1].slot = 1;
        bd[1].type = RHI_BIND_SAMPLER;
        bd[1].sampler =
            rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
        bd[2] = texBinding(2, g_rd.dummy);
        const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
        if (!g.id || !frame.group.id) {
            o->why = "no bind group";
        }
        rd__transition(cl, rows, &rs, RHI_STATE_RENDER_TARGET);
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = rows;
        p.color[0].load = RHI_LOAD_DONT_CARE; /* every texel written by each arm */
        p.color[0].store = RHI_STORE_STORE;
        p.colorCount = 1;
        p.width = w;
        p.height = h;
        rhi_cmd_begin_render_pass(cl, &p);
        const RhiViewport vp = {0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
        rhi_cmd_set_viewport(cl, &vp);
        const RhiRect all = {0, 0, w, h};
        rhi_cmd_set_scissor(cl, &all);
        if (!o->why) {
            const bool fix = arm == 1u;
            rd__set_pipeline(cl, fix ? pf : pr, fix ? &kf : &kr);
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, rd__draw_group(fix ? &cbFix : &cbRef));
            rhi_cmd_set_bind_group(cl, 2, g);
            rhi_cmd_draw(cl, 3, 0, 1);
        }
        rhi_cmd_end_render_pass(cl);
        rd__transition(cl, rows, &rs, RHI_STATE_COPY_SRC);
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_wait_idle();
        if (!o->why &&
            (!rhi_readback_texture(rows, RHI_ASPECT_COLOR, back[arm], backSize, &pitch[arm]) ||
             pitch[arm] < w * 8u || (size_t)pitch[arm] * h > backSize)) {
            o->why = "its readback failed";
        }
    }
    /* arm 0 against arm 2 first (a reference that does not give its own
       bytes twice is no verdict), then the fixed taps against arm 0 */
    for (uint32_t k = 2u; !o->why && k >= 1u && o->bad < 0; k--) {
        for (uint32_t i = 0; i < w * h; i++) {
            const uint32_t x = i % w, y = i / w;
            const uint8_t *r0 = back[0] + (size_t)y * pitch[0] + x * 8u;
            const uint8_t *rk = back[k] + (size_t)y * pitch[k] + x * 8u;
            if (memcmp(r0, rk, 8) != 0) {
                o->bad = (int)i;
                o->badArm = (int)k;
                memcpy(o->want, r0, 8);
                memcpy(o->got, rk, 8);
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
    if (rows.id) {
        rhi_destroy_texture(rows);
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    for (int k = 0; k < 3; k++) {
        free(back[k]);
    }
    return o->why == NULL;
}

static bool afrRefetch(const char *words);

static bool afrFail(const char *words)
{
    s_afr.test = 0;
    snprintf(s_afr.words, sizeof(s_afr.words), "%s", words);
    rd__log("aura rows: off for the run (self-test %s): the rows by fx_aura_rows_ps", s_afr.words);
    return false;
}

bool rd__aura_rows_selftest(void)
{
    if (s_afr.test >= 0) {
        return s_afr.test == 1;
    }
    if (!g_rd.inited || !g_rd.hasDevice || !rd__aura_rows_asked()) {
        return true; /* not asked here: nothing made, nothing to check */
    }
    if (!g_rd.fs[RD_FS_FX_AURA_ROWS].id || !g_rd.vs[RD_VS_FX_RECT].id) {
        return afrFail("not run: no fx_aura_rows_ps, its reference");
    }
    /* its modules made here, after every check that runs before it */
    if (!modulesMake()) {
        return afrFail("not run: its entries are not in this build");
    }
    const bool sabotage = rd__aura_rows_env() == 2;
    uint64_t texels = 0;
    bool used[2] = {false, false};
    for (uint32_t i = 0; i < AFR_CASES; i++) {
        const AfrCase *c = &kCases[i];
        AfrOut o;
        memset(&o, 0, sizeof(o));
        o.bad = -1;
        int wx = 0;
        char words[240];
        if (!afrRun(c, sabotage, &o, &texels, &wx)) {
            snprintf(words, sizeof(words), "not run: %s, case %s", o.why, c->name);
            return afrFail(words);
        }
        /* no brackets in the words: the tests read them up to the next ')' */
        if (o.bad >= 0) {
            const uint32_t w = c->gw / 4u;
            snprintf(words, sizeof(words),
                     "failed at texel %d, %u %u, of case %s, %s: %u %u %u %u for %u %u %u %u%s",
                     o.bad, (uint32_t)o.bad % w, (uint32_t)o.bad / w, c->name,
                     o.badArm == 2 ? "fx_aura_rows_ps not steady" : "the fixed taps apart",
                     (unsigned)o.got[0], (unsigned)o.got[1], (unsigned)o.got[2], (unsigned)o.got[3],
                     (unsigned)o.want[0], (unsigned)o.want[1], (unsigned)o.want[2],
                     (unsigned)o.want[3], sabotage ? ", ICO_RD_AURA_ROWS=sabotage" : "");
            if (o.badArm != 2 && !sabotage && afrRefetch(words)) {
                texels = 0;
                used[0] = used[1] = false;
                i = UINT32_MAX; /* every case again from the first (the loop's ++) */
                continue;
            }
            return afrFail(words);
        }
        used[wx == 24 ? 1 : 0] = true;
    }
    if (!used[0] || !used[1]) {
        return afrFail("not run: a window no case drew");
    }
    s_afr.test = 1;
    snprintf(s_afr.words, sizeof(s_afr.words),
             "passed: %llu texels of ROWBOX the same as fx_aura_rows_ps's at steps 480, 590 and "
             "262, windows 16 and 24%s",
             (unsigned long long)texels,
             s_afr.refetched ? ", the texts' constant-offset fetches as texelFetch at P + offset"
                             : "");
    rd__log("aura rows: %s (self-test %s)", rd__aura_rows_asked() ? "on" : "off", s_afr.words);
    return true;
}

/* The texts as written failed on OpenGL ES with the fixed taps apart: both
 * modules made again with their constant-offset fetches written as
 * texelFetch(P + offset) (rd__refetch_module, the same value by the GLSL
 * ES specification; crack straight's retry, rd_crack_straight.c csRefetch),
 * once; true when the self-test is to run again.  Decided by this
 * self-test on the device; logged with the first failure. */
static bool afrRefetch(const char *words)
{
    if (rhi_backend() != RHI_BACKEND_OPENGL_ES || s_afr.refetched) {
        return false;
    }
    bool ok = true;
    for (int i = 0; i < 2; i++) {
        ok =
            rd__refetch_module(kEntry[i].name, &g_rd.fs[kEntry[i].fs], (uint8_t)kEntry[i].fs) && ok;
    }
    s_afr.refetched = ok;
    rd__log("aura rows: the self-test with the texts as written %s; %s", words,
            ok ? "both modules made again with their constant-offset fetches as texelFetch at "
                 "P + offset (the same value), the self-test run again"
               : "the modules with the fetch rewrite not made: not run again");
    return ok;
}
