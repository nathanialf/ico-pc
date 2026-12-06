/* rd_aura_lerp.c: the aura's moved paste by its own entry, fx_aura_lerp_ps
 * (rd_aura_lerp.h says what, why and why exact; its gate in
 * rd_aura_lerp_why.c), and the rc bench's fx_frame_noload_ps
 * (rd_aura_cost.h RD_AC_NOLOAD). */
#include "rd_aura_lerp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_aura_cost.h"  /* the bench's NOLOAD row */
#include "rd_aura_move.h"  /* the move's key and self-test */
#include "rd_mblur_spec.h" /* rd__mblur_spec_general_key: the move's start-up key's base */
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    int force; /* -1 none */
    int test;  /* -1 not run, 0 failed or not run with a reason, 1 passed */
    char words[240];
    uint64_t taken, seen, why[RD_ALP_WHY_COUNT];
    bool said[RD_ALP_WHY_COUNT], saidTaken;
} s_alp = {.env = -2, .asked = -1, .force = -1, .test = -1};

/* the 10 s line's sums (the window's thread takes them) */
static struct {
    uint64_t taken, seen, why[RD_ALP_WHY_COUNT];
} s_blk;

/* -------------------------------------------------------------- the switch */

int rd__aura_lerp_env(void)
{
    if (s_alp.env == -2) {
        const char *e = getenv("ICO_RD_AURA_LERP"); /* the tests' word: no config key */
        s_alp.env = e == NULL || e[0] == '\0'                      ? -1
                    : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                    : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                    : strcmp(e, "sabotage") == 0                   ? 2
                                                                   : -1;
        if (e != NULL && e[0] != '\0' && s_alp.env < 0) {
            rd__log("aura lerp: ICO_RD_AURA_LERP=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_alp.env;
}

bool rd__aura_lerp_asked(void)
{
    if (s_alp.asked < 0) {
        const int e = rd__aura_lerp_env();
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_alp.asked = (e >= 1 || (e < 0 && RD_AURA_LERP_DEFAULT)) && !lost ? 1 : 0;
    }
    return s_alp.asked != 0;
}

bool rd__aura_lerp_on(void)
{
    if (s_alp.force >= 0) {
        return s_alp.force == 1 && s_alp.test == 1;
    }
    return rd__aura_lerp_asked() && s_alp.test == 1;
}

void rd__aura_lerp_force(int v)
{
    s_alp.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__aura_lerp_test_state(const char **words)
{
    if (words) {
        *words = s_alp.words[0] ? s_alp.words : "not run";
    }
    return s_alp.test;
}

const char *rd__aura_lerp_fs_name(uint32_t fs)
{
    return fs == (uint32_t)RD_FS_AURA_LERP      ? RD_AURA_LERP_NAME
           : fs == (uint32_t)RD_FS_FRAME_NOLOAD ? RD_AURA_NOLOAD_NAME
                                                : NULL;
}

static void moduleFree(uint32_t fs)
{
    if (g_rd.hasDevice && g_rd.fs[fs].id) {
        rhi_destroy_shader(g_rd.fs[fs]);
    }
    g_rd.fs[fs] = (RhiShader){0};
}

/* made where it is first needed (the self-test; the bench's row) */
static bool moduleMake(uint32_t fs)
{
    const char *name = rd__aura_lerp_fs_name(fs);
    if (!name || !ico_find_shader(name)) {
        return false;
    }
    if (!g_rd.fs[fs].id) {
        g_rd.fs[fs] = rd__make_shader(name);
    }
    return g_rd.fs[fs].id != 0;
}

void rd__aura_lerp_init(void)
{
    moduleFree(RD_FS_AURA_LERP);
    moduleFree(RD_FS_FRAME_NOLOAD);
    s_alp.test = -1;
    s_alp.words[0] = '\0';
    s_alp.taken = s_alp.seen = 0;
    memset(s_alp.why, 0, sizeof(s_alp.why));
    memset(s_alp.said, 0, sizeof(s_alp.said));
    s_alp.saidTaken = false;
    memset(&s_blk, 0, sizeof(s_blk));
}

void rd__aura_lerp_shutdown(void)
{
    moduleFree(RD_FS_AURA_LERP);
    moduleFree(RD_FS_FRAME_NOLOAD);
}

static void kept(int why, const IcoDrawCB *cb)
{
    s_alp.why[why]++;
    __atomic_fetch_add(&s_blk.why[why], 1u, __ATOMIC_RELAXED);
    if (why != RD_ALP_WHY_OFF && !s_alp.said[why]) {
        s_alp.said[why] = true;
        rd__log("aura lerp: a moved aura paste kept fx_frame_ps: %s, frame %u (flags 0x%X, "
                "TEXA word 0x%X, crop %g; reported once for this reason)",
                rd__aura_lerp_why_text(why), g_rd.replayCounter, cb->mode[0], cb->mode[1],
                (double)cb->scale[2]);
    }
}

bool rd__aura_lerp_pipe(const IcoDrawCB *cb, const RdPipeKeyInt *key, RhiPipeline *pipe,
                        RdPipeKeyInt *spec, const RdPipeKeyInt **use)
{
    if (!rd__aura_lerp_seen(cb) || !key || !pipe || !spec || !use) {
        return false; /* not a moved paste: not counted */
    }
    s_alp.seen++;
    __atomic_fetch_add(&s_blk.seen, 1u, __ATOMIC_RELAXED);
    if (!rd__aura_lerp_on()) {
        kept(RD_ALP_WHY_OFF, cb);
        return false;
    }
    const int why = g_rd.passSamples > 1 ? RD_ALP_WHY_KEY : rd__aura_lerp_why(cb, key);
    if (why != RD_ALP_WHY_NONE) {
        kept(why, cb);
        return false;
    }
    if (rd__pipeline_gathering()) {
        return false; /* a gathering replay names the reference's key */
    }
    RdPipeKeyInt k = *key;
    k.fs = RD_FS_AURA_LERP;
    const RhiPipeline p = g_rd.fs[RD_FS_AURA_LERP].id ? rd__get_pipeline(&k) : (RhiPipeline){0};
    if (!p.id) {
        kept(RD_ALP_WHY_PIPE, cb);
        return false;
    }
    *spec = k;
    *use = spec;
    *pipe = p;
    s_alp.taken++;
    __atomic_fetch_add(&s_blk.taken, 1u, __ATOMIC_RELAXED);
    if (!s_alp.saidTaken) {
        s_alp.saidTaken = true;
        rd__log("aura lerp: the aura's moved paste by fx_aura_lerp_ps (the GS bilinear's four "
                "loads, MODULATE and the As factor, no loop), frame %u (reported once)",
                g_rd.replayCounter);
    }
    return true;
}

bool rd__aura_noload_pipe(const RdPipeKeyInt *key, RhiPipeline *pipe, RdPipeKeyInt *spec,
                          const RdPipeKeyInt **use)
{
    if (rd__aura_cost_mode() != RD_AC_NOLOAD || !key || key->fs != RD_FS_FX_FRAME ||
        rd__pipeline_gathering()) {
        return false;
    }
    RdPipeKeyInt k = *key;
    k.fs = RD_FS_FRAME_NOLOAD;
    const RhiPipeline p = moduleMake(RD_FS_FRAME_NOLOAD) ? rd__get_pipeline(&k) : (RhiPipeline){0};
    if (!p.id) {
        rd__aura_cost_kept(RD_AC_NOLOAD, "fx_frame_noload_ps or its pipeline not made");
        return false;
    }
    if (!rd__aura_cost_take(RD_AC_NOLOAD)) {
        return false;
    }
    *spec = k;
    *use = spec;
    *pipe = p;
    return true;
}

void rd__aura_lerp_line(void)
{
    const uint64_t t = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t s = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_ALP_WHY_COUNT];
    for (int i = 0; i < RD_ALP_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (s == 0) {
        return; /* no moved paste (the move off: every release) */
    }
    fprintf(stderr,
            "window: aura lerp: %llu of %llu moved aura pastes by fx_aura_lerp_ps, %llu kept on "
            "fx_frame_ps (%llu off, %llu key, %llu flags, %llu TEXA or alpha test, %llu crop or "
            "sizes, %llu pipeline)\n",
            (unsigned long long)t, (unsigned long long)s, (unsigned long long)(s > t ? s - t : 0u),
            (unsigned long long)w[RD_ALP_WHY_OFF], (unsigned long long)w[RD_ALP_WHY_KEY],
            (unsigned long long)w[RD_ALP_WHY_FLAGS], (unsigned long long)w[RD_ALP_WHY_TEXA],
            (unsigned long long)w[RD_ALP_WHY_FORM], (unsigned long long)w[RD_ALP_WHY_PIPE]);
}

void rd__aura_lerp_text(char *out, size_t size)
{
    const char *words = NULL;
    (void)rd__aura_lerp_test_state(&words);
    snprintf(out, size,
             "aura lerp %s (self-test %s): %llu of %llu moved aura pastes by fx_aura_lerp_ps, %llu "
             "kept on fx_frame_ps (%llu flags, %llu crop or sizes)",
             rd__aura_lerp_on() ? "on" : "off", words, (unsigned long long)s_alp.taken,
             (unsigned long long)s_alp.seen,
             (unsigned long long)(s_alp.seen > s_alp.taken ? s_alp.seen - s_alp.taken : 0u),
             (unsigned long long)s_alp.why[RD_ALP_WHY_FLAGS],
             (unsigned long long)s_alp.why[RD_ALP_WHY_FORM]);
}

void rd__aura_lerp_counts(uint64_t *taken, uint64_t *seen)
{
    if (taken) {
        *taken = s_alp.taken;
    }
    if (seen) {
        *seen = s_alp.seen;
    }
}

/* ------------------------------------------------------------ the self-test
 * A random RGBA8 source (FEED128's place) drawn over a random RGBA8
 * destination (SCENE's) three times: arm 0 fx_frame_ps, arm 1
 * fx_aura_lerp_ps, arm 2 fx_frame_ps again, read back and compared byte for
 * byte: arm 0 against arm 2 (the reference steady), arm 1 against arm 0.
 * Every pipeline is made before anything is drawn; one missing is "not run",
 * never "failed".  The destination has columns and rows the sprite does
 * not cover (the coverage's discard).  Three bands of rows, each a DrawCB
 * and key the gate takes:
 *   0  the move's key (the As blend, rd__aura_move_key_of), RGBAQ (64, 64,
 *      64, 128): pasteFeedBackAreaToFB's
 *   1  the same key with the blend off (the shader's term and factor
 *      written as they are), RGBAQ (200, 90, 17, 255): the clamps at 255
 *      and a' at 128
 *   2  the move's key, RGBAQ (128, 128, 128, 77)
 * Cases (the source at scale 1, as FEED128 is):
 *   p4xl  the Pixel 4 XL's SCENE (3.728 x 3.214 texels a GS pixel) over the
 *         sprite's top-left corner, FEED128 164 x 128 (TEX0 256 x 128), UV
 *         (8, 8) to (2611, 1792) over 816 x 448 GS pixels: the game's
 *   2x    2 x 2, a 40 x 24 source, UV from 3 texels before it to 3 past it
 *         on both axes (every clamp reached)
 *   tex0  1 x 1, a 40 x 20 source with TEX0 32 x 16 (the clamp at the TEX0
 *         size, short of the texture), UV past both ends
 * Sabotage (ICO_RD_AURA_LERP=sabotage): arm 1's U one GS texel on. */
#define ALP_CASES 3u
#define ALP_BANDS 3u
#define ALP_KEYS 2u /* the move's key, the same without the blend */

typedef struct AlpCase {
    const char *name;
    float sx, sy;           /* the destination's texels a GS pixel */
    uint32_t dw, dh;        /* the destination's texels */
    uint32_t gw, gh;        /* the sprite's GS pixels */
    uint32_t srcW, srcH;    /* the source's texels */
    uint32_t lszW, lszH;    /* its TEX0 sizes */
    int32_t u0, v0, u1, v1; /* the UV, 12.4 */
} AlpCase;

static const AlpCase kCases[ALP_CASES] = {
    {"p4xl", 3.728f, 3.214f, 412, 24, 816, 448, 164, 128, 256, 128, 8, 8, 2611, 1792},
    {"2x", 2.0f, 2.0f, 110, 66, 48, 28, 40, 24, 64, 32, -40, -40, 16 * 40 + 48, 16 * 24 + 48},
    {"tex0", 1.0f, 1.0f, 70, 36, 64, 32, 40, 20, 32, 16, -24, -24, 16 * 40 + 24, 16 * 20 + 24},
};

static uint8_t alpLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x6A09E667u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

/* the sprite's rect starts this many GS pixels into the destination (the
   columns and rows before it not covered) */
#define ALP_INSET 3

/* band b's DrawCB for case c (rd_fx_plan.c fxDraw's words); sabotage: U one
   GS texel on */
static void alpCb(const AlpCase *c, uint32_t b, IcoDrawCB *cb, bool sabotage)
{
    static const uint8_t kCol[ALP_BANDS][4] = {
        {64, 64, 64, 128}, {200, 90, 17, 255}, {128, 128, 128, 77}};
    const int32_t ox = 2048, oy = 2048; /* the destination's origin, GS pixels */
    memset(cb, 0, sizeof(*cb));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kCol[b][k];
    }
    cb->mode[0] = RD_AURA_LERP_FLAGS;
    cb->mode[1] = 0u | ((uint32_t)ICO_TEXFMT_RGBA32 << 8);
    cb->mode[2] = 3u | (1u << 16); /* an ATST and AFAIL word with ATE off: ignored */
    cb->mode[3] = 50u;
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_AS);
    cb->blend[2] = 1u; /* COLCLAMP */
    cb->param[0] = (float)(16 * (ox + ALP_INSET));
    cb->param[1] = (float)(16 * (oy + ALP_INSET));
    cb->param[2] = cb->param[0] + (float)(16 * c->gw);
    cb->param[3] = cb->param[1] + (float)(16 * c->gh);
    const int32_t shift = sabotage ? 16 : 0;
    cb->uvRect[0] = (float)(c->u0 + shift);
    cb->uvRect[1] = (float)c->v0;
    cb->uvRect[2] = (float)(c->u1 + shift);
    cb->uvRect[3] = (float)c->v1;
    cb->tex[0] = (float)c->lszW;
    cb->tex[1] = (float)c->lszH;
    cb->tex[2] = (float)c->srcW;
    cb->tex[3] = (float)c->srcH;
    cb->scale[0] = 1.0f;
    cb->scale[1] = 1.0f;
    rd__replay_blur_aux1(cb);
}

typedef struct AlpOut {
    const char *why;
    int bad, badArm;
    uint8_t got[4], want[4];
} AlpOut;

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

/* the move's start-up key (rd_aura_move.c rd__aura_move_keys) and the same
   with the blend off, each on fx_frame_ps (fs) or the entry */
static RdPipeKeyInt alpKey(uint32_t kk, uint32_t fs)
{
    RdPipeKeyInt k = rd__mblur_spec_general_key();
    rd__aura_move_key_of(&k);
    if (kk == 1u) {
        k.gs.blend = RD_BLEND_COUNT;
        k.gs.nodual = 0;
    }
    k.fs = (uint8_t)fs;
    return k;
}

static bool alpRun(const AlpCase *c, bool sabotage, AlpOut *o, uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t sw = c->srcW, sh = c->srcH, w = c->dw, h = c->dh;
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t sPitch = (sw * 4u + a - 1u) / a * a, dPitch = (w * 4u + a - 1u) / a * a;
    const uint64_t sBytes = (uint64_t)sPitch * sh, dBytes = (uint64_t)dPitch * h;
    RhiTexture src = rhi_create_texture(&(RhiTextureDesc){
        sw, sh, 1, fmt, RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, "rd aura lerp source", 0});
    RhiTexture dst = rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt,
                                                          RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED |
                                                              RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST |
                                                              rd__dst_target_usage(fmt, NULL),
                                                          "rd aura lerp test SCENE", 0});
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){sBytes + dBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd aura lerp test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(w * 4u + 1024u) * h + 4096u;
    uint8_t *back[3] = {malloc(backSize), malloc(backSize), malloc(backSize)};
    uint32_t pitch[3] = {0, 0, 0};
    o->why = NULL;
    IcoDrawCB cbRef[ALP_BANDS], cbFix[ALP_BANDS];
    RdPipeKeyInt kr[ALP_KEYS], kf[ALP_KEYS];
    RhiPipeline pr[ALP_KEYS], pf[ALP_KEYS];
    for (uint32_t kk = 0; kk < ALP_KEYS; kk++) {
        kr[kk] = alpKey(kk, RD_FS_FX_FRAME);
        kf[kk] = alpKey(kk, RD_FS_AURA_LERP);
    }
    for (uint32_t b = 0; b < ALP_BANDS; b++) {
        alpCb(c, b, &cbRef[b], false);
        alpCb(c, b, &cbFix[b], sabotage);
        if (!o->why && (rd__aura_lerp_why(&cbRef[b], &kr[b == 1u]) != RD_ALP_WHY_NONE ||
                        rd__aura_lerp_why(&cbFix[b], &kr[b == 1u]) != RD_ALP_WHY_NONE)) {
            o->why = "a band refused by the gate";
        }
    }
    if (!o->why && (!src.id || !dst.id || !m || !back[0] || !back[1] || !back[2])) {
        o->why = "no memory for its textures";
    }
    /* every pipeline made before anything is drawn */
    for (uint32_t kk = 0; kk < ALP_KEYS; kk++) {
        pr[kk] = o->why ? (RhiPipeline){0} : rd__get_pipeline(&kr[kk]);
        pf[kk] = o->why ? (RhiPipeline){0} : rd__get_pipeline(&kf[kk]);
        if (!o->why && (!pr[kk].id || !pf[kk].id)) {
            o->why = "its pipelines not made";
        }
    }
    if (!o->why) {
        for (uint32_t y = 0; y < sh; y++) {
            for (uint32_t x = 0; x < sw * 4u; x++) {
                m[(size_t)y * sPitch + x] = alpLevel(y * sw * 4u + x, 61u);
            }
        }
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w * 4u; x++) {
                m[sBytes + (size_t)y * dPitch + x] = alpLevel(y * w * 4u + x, 62u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
    }
    RhiState ss = RHI_STATE_UNDEFINED, ds = RHI_STATE_UNDEFINED;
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
        /* SCENE's FrameCB: its origin, its scale */
        const RdUniform frame =
            rd__frame_group_ex(w, h, 2048.0f, 2048.0f, 1.0f / 16777216.0f, 1.0f, c->sx, c->sy);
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
        for (uint32_t b = 0; !o->why && b < ALP_BANDS; b++) {
            const uint32_t y0 = h * b / ALP_BANDS, y1 = h * (b + 1u) / ALP_BANDS;
            const RhiRect band = {0, (int32_t)y0, w, y1 - y0};
            const uint32_t kk = b == 1u ? 1u : 0u;
            rhi_cmd_set_scissor(cl, &band);
            rd__set_pipeline(cl, fix ? pf[kk] : pr[kk], fix ? &kf[kk] : &kr[kk]);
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
       bytes twice is no verdict), then the entry against arm 0; a picture
       the sprite left as the destination was is no verdict either */
    uint64_t moved = 0;
    for (uint32_t k = 2u; !o->why && k >= 1u && o->bad < 0; k--) {
        for (uint32_t i = 0; i < w * h; i++) {
            const uint32_t x = i % w, y = i / w;
            const uint8_t *r0 = back[0] + (size_t)y * pitch[0] + x * 4u;
            const uint8_t *rk = back[k] + (size_t)y * pitch[k] + x * 4u;
            if (k == 2u) {
                uint8_t was[4];
                for (int j = 0; j < 4; j++) {
                    was[j] = alpLevel(y * w * 4u + x * 4u + (uint32_t)j, 62u);
                }
                moved += memcmp(r0, was, 4) != 0;
            }
            if (memcmp(r0, rk, 4) != 0) {
                o->bad = (int)i;
                o->badArm = (int)k;
                memcpy(o->want, r0, 4);
                memcpy(o->got, rk, 4);
                break;
            }
        }
    }
    if (!o->why && o->bad < 0 && moved == 0) {
        o->why = "fx_frame_ps changed no texel";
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
static bool alpNotRun(const char *words)
{
    s_alp.test = 0;
    snprintf(s_alp.words, sizeof(s_alp.words), "not run: %s", words);
    moduleFree(RD_FS_AURA_LERP);
    rd__log("aura lerp: held for the run (self-test %s): fx_frame_ps draws the moved paste",
            s_alp.words);
    return false;
}

static bool alpFail(const char *words)
{
    s_alp.test = 0;
    snprintf(s_alp.words, sizeof(s_alp.words), "%s", words);
    moduleFree(RD_FS_AURA_LERP);
    rd__log("aura lerp: off for the run (self-test %s): fx_frame_ps draws the moved paste",
            s_alp.words);
    return false;
}

bool rd__aura_lerp_selftest(void)
{
    if (s_alp.test >= 0) {
        return s_alp.test == 1;
    }
    /* nothing draws through the entry but the moved paste: run where the
       move's own self-test passed (a release candidate, or the move asked) */
    if (!g_rd.inited || !g_rd.hasDevice || !rd__aura_lerp_asked() ||
        rd__aura_move_test_state(NULL) != 1) {
        return true; /* nothing made, nothing to check */
    }
    if (!g_rd.fs[RD_FS_FX_FRAME].id || !g_rd.vs[RD_VS_FX_RECT].id) {
        return alpNotRun("no fx_frame_ps, its reference");
    }
    /* its module made here, after every check that runs before it */
    if (!moduleMake(RD_FS_AURA_LERP)) {
        return alpNotRun("its entry is not in this build");
    }
    const bool sabotage = rd__aura_lerp_env() == 2;
    uint64_t texels = 0;
    for (uint32_t i = 0; i < ALP_CASES; i++) {
        const AlpCase *c = &kCases[i];
        AlpOut o;
        memset(&o, 0, sizeof(o));
        o.bad = -1;
        char words[200];
        if (!alpRun(c, sabotage, &o, &texels)) {
            snprintf(words, sizeof(words), "%s, case %s", o.why, c->name);
            return alpNotRun(words);
        }
        /* no brackets in the words: the tests read them up to the next ')' */
        if (o.bad >= 0) {
            snprintf(words, sizeof(words),
                     "failed at texel %d, %u %u, of case %s, %s: %02X%02X%02X%02X for "
                     "%02X%02X%02X%02X%s",
                     o.bad, (uint32_t)o.bad % c->dw, (uint32_t)o.bad / c->dw, c->name,
                     o.badArm == 2 ? "fx_frame_ps not steady" : "the entry apart", o.got[0],
                     o.got[1], o.got[2], o.got[3], o.want[0], o.want[1], o.want[2], o.want[3],
                     sabotage ? ", ICO_RD_AURA_LERP=sabotage" : "");
            return alpFail(words);
        }
    }
    s_alp.test = 1;
    snprintf(s_alp.words, sizeof(s_alp.words),
             "passed: %llu texels the same as fx_frame_ps's at 3.728 x 3.214, 2 x 2 and 1 x 1, "
             "three forms each, the blend on and off",
             (unsigned long long)texels);
    rd__log("aura lerp: %s (self-test %s): the aura's moved paste by fx_aura_lerp_ps where it is "
            "drawn (the GS bilinear's four loads, MODULATE and the As factor, no loop), held to "
            "fx_frame_ps's bytes",
            rd__aura_lerp_on() ? "on" : "off", s_alp.words);
    return true;
}
