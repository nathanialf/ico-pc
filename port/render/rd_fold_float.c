/* rd_fold_float.c: the present fold's g in float (rd_fold_float.h says what
 * and why).
 *
 *   rd__fold_float_fs        rd_present.c and rd_present_scene.c: the fold's
 *                            entry for its DrawCB's flags
 *   rd__fold_float_present   rd_present_fold.c rd__present_fold_note: a
 *                            present that took the fold, counted
 *   rd__fold_float_selftest  blit_fold_float_ps against blit_fold_ps on the
 *                            device (the file's end) */
#include "rd_fold_float.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../shaders/shader_consts.h" /* IcoDrawCB */
#include "rd_internal.h"
#include "shaders_gen.h" /* ico_find_shader */

static const char k_mod[] = "blit_fold_float_ps";

static struct {
    int env;  /* rd__fold_float_env, read at init */
    int test; /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    char stateSaid[320];
    bool saidBody[2]; /* the body logged once: [0] blit_fold_ps, [1] the float body */
    uint64_t byFloat, byUint;
} s_ff = {.env = -1};

static int s_ffForce = -1; /* the bench's variant, kept apart from s_ff (init clears it) */
static int s_ffRow = -1;   /* the bench's fold row (rd__fold_float_row) */

int rd__fold_float_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_FOLD_FLOAT"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

bool rd__fold_float_form(uint32_t mode0)
{
    const uint32_t need = (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA;
    return (mode0 & need) == need && (mode0 & (uint32_t)ICO_DF_DECAL) == 0u;
}

static bool wanted(void)
{
    if (s_ffForce >= 0) {
        return s_ffForce == 1;
    }
    return s_ff.env != 0;
}

static bool made(void)
{
    return g_rd.fs[RD_FS_BLIT_FOLD_FLOAT].id != 0;
}

bool rd__fold_float_on(void)
{
    return made() && wanted() && s_ff.test == 1;
}

static void stateNote(void)
{
    char line[sizeof(s_ff.stateSaid)];
    const char *how = s_ffForce == 0   ? "the bench's variant: blit_fold_ps"
                      : s_ffForce == 1 ? "the bench's variant: the float body"
                      : s_ff.env == 0  ? "ICO_RD_FOLD_FLOAT=0"
                      : s_ff.env == 1  ? "ICO_RD_FOLD_FLOAT=1"
                      : s_ff.env == 2  ? "ICO_RD_FOLD_FLOAT=sabotage"
                                       : "the build's default";
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!g_rd.hasDevice) {
        snprintf(line, sizeof(line), "off (%s): no device", how);
    } else if (!made()) {
        snprintf(line, sizeof(line), "off (%s): its module not in the shader table", how);
    } else if (s_ff.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_ff.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_ff.words[0] ? s_ff.words : "not run yet");
    }
    if (strcmp(line, s_ff.stateSaid) != 0) {
        snprintf(s_ff.stateSaid, sizeof(s_ff.stateSaid), "%s", line);
        rd__log("fold float: the present fold's read of SCENE with g in float "
                "(blit_fold_float_ps, where its g is MODULATE with TCC): %s",
                line);
    }
}

void rd__fold_float_force(int v)
{
    s_ffForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

void rd__fold_float_row(int row)
{
    s_ffRow = row < 0 || row > 2 ? -1 : row;
}

int rd__fold_float_row_now(void)
{
    return s_ffRow;
}

int rd__fold_float_fs(uint32_t mode0)
{
    return rd__fold_float_on() && rd__fold_float_form(mode0) ? RD_FS_BLIT_FOLD_FLOAT
                                                             : RD_FS_BLIT_FOLD;
}

void rd__fold_float_present(int fs)
{
    const bool fl = fs == RD_FS_BLIT_FOLD_FLOAT;
    if (fl) {
        s_ff.byFloat++;
    } else {
        s_ff.byUint++;
    }
    /* the bench's fold rows: a present the row's body drew replaced the
       reduction's pass (a row whose body never drew is flagged) */
    if ((s_ffRow == 1 && fl) || (s_ffRow == 0 && !fl)) {
        g_rdPerf.rowReplaced++;
    }
    if (!s_ff.saidBody[fl]) {
        s_ff.saidBody[fl] = true;
        rd__log("fold float: the present fold drawn by %s, frame %u (reported once a body)",
                fl ? "blit_fold_float_ps (g in float)" : "blit_fold_ps (g in uint)",
                g_rd.replayCounter);
    }
}

void rd__fold_float_counts(uint64_t *byFloat, uint64_t *byUint)
{
    if (byFloat) {
        *byFloat = s_ff.byFloat;
    }
    if (byUint) {
        *byUint = s_ff.byUint;
    }
}

const char *rd__fold_float_fs_name(int fs)
{
    return fs == RD_FS_BLIT_FOLD_FLOAT ? k_mod : NULL;
}

void rd__fold_float_init(void)
{
    rd__fold_float_shutdown(); /* a renderer made again without a shutdown */
    const int force = s_ffForce;
    memset(&s_ff, 0, sizeof(s_ff));
    s_ffForce = force < 0 ? -1 : force;
    s_ff.env = rd__fold_float_env(NULL);
    if (g_rd.hasDevice && s_ff.env != 0 && ico_find_shader(k_mod)) {
        g_rd.fs[RD_FS_BLIT_FOLD_FLOAT] = rd__make_shader(k_mod);
    }
    stateNote();
}

void rd__fold_float_shutdown(void)
{
    if (g_rd.hasDevice && g_rd.fs[RD_FS_BLIT_FOLD_FLOAT].id) {
        rhi_destroy_shader(g_rd.fs[RD_FS_BLIT_FOLD_FLOAT]);
    }
    g_rd.fs[RD_FS_BLIT_FOLD_FLOAT] = (RhiShader){0};
}

int rd__fold_float_test_state(const char **words)
{
    if (words) {
        *words = s_ff.words[0] ? s_ff.words : "not run";
    }
    return s_ff.test;
}

/* ------------------------------------------------------------ the self-test
 * A ramp SCENE (texel (x, y): R x + y, G 3x + 5y, B 255 - x - 7y, A 11x + y,
 * each mod 256, as rd_reduce_float.c's) of the target's size plus the
 * offset, presented one texel a pixel into an RGBA8 target by blit_fold_ps
 * and by blit_fold_float_ps (blit_vs, the present's DrawCB form: uvRect and
 * tex the target's size, the offset in scale.xy), read back and compared
 * byte for byte.  The strips: the target's first three and last two
 * columns, sampled with the fold's LINEAR CLAMP sampler at a U 0.3 texel
 * past the offset's column (left) and 1.6 texels before SCENE's right edge
 * (right), each between two texels.  Six bands of rows, each its tint and
 * DrawCB (rd_reduce_float.c kRfBand's words):
 *   0  the tint 0x80, no step       1  95 8e 8b 80 with the colour adjustment
 *   2  00 ff 01 fe (the edges)
 *   3  0x80: two steps, the rounding 64, the second bars-only
 *   4  64 b4 28 5a: four steps, the floor, the second and fourth bars-only,
 *      edge words (k 0x80 toward white, k 0 and k 1)
 *   5  ff ff ff ff: three steps, the rounding
 * the bars' SCENE rows inside each fades band (rows on both sides of each
 * edge).  Sabotage: the float arm's red tint one level up (it must refuse). */
#define FF_BANDS 6u

typedef struct FfCase {
    const char *name;
    uint32_t w, h; /* the target's texels (SCENE's: plus the offset) */
    int32_t dx, dy;
} FfCase;

static const struct {
    uint8_t rgba[4];
    uint32_t meta; /* the fades fold's aux1.x, 0: no step */
    uint32_t steps[4];
} kFfBand[FF_BANDS] = {
    {{0x80, 0x80, 0x80, 0x80}, 0u, {0, 0, 0, 0}},
    {{0x95, 0x8E, 0x8B, 0x80}, 0u, {0, 0, 0, 0}},
    {{0x00, 0xFF, 0x01, 0xFE}, 0u, {0, 0, 0, 0}},
    {{0x80, 0x80, 0x80, 0x80},
     2u | 8u | (1u << 5),
     {0x3CC83Cu | (0x50u << 24), 0x8C1EDCu | (0x33u << 24), 0, 0}},
    {{0x64, 0xB4, 0x28, 0x5A},
     4u | (1u << 5) | (1u << 7),
     {0xFFFFFFu | (0x80u << 24), 0x000000u | (0x00u << 24), 0x10F0A0u | (0x01u << 24),
      0xE0602Au | (0x6Au << 24)}},
    {{0xFF, 0xFF, 0xFF, 0xFF},
     3u | 8u,
     {0x000000u | (0x7Fu << 24), 0x7F80FFu | (0x21u << 24), 0xFF0000u | (0x80u << 24), 0}},
};

static void ffRamp(uint32_t x, uint32_t y, uint8_t o[4])
{
    o[0] = (uint8_t)(x + y);
    o[1] = (uint8_t)(3u * x + 5u * y);
    o[2] = (uint8_t)(255u - x - 7u * y);
    o[3] = (uint8_t)(11u * x + y);
}

/* band b's DrawCB (rd_present_scene.c fillCb's fold form) */
static void ffCb(IcoDrawCB *cb, uint32_t b, const FfCase *c, bool sabotage)
{
    memset(cb, 0, sizeof(*cb));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kFfBand[b].rgba[k];
    }
    if (sabotage) {
        cb->col[0] = (cb->col[0] + 1u) & 255u;
    }
    cb->mode[0] = (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA;
    cb->mode[2] = 0xFFFF0000u; /* no bars */
    const uint32_t sw = c->w + (uint32_t)c->dx;
    cb->scale[0] = (float)c->dx;
    cb->scale[1] = (float)c->dy;
    cb->scale[2] = ((float)c->dx + 0.3f) / (float)sw;
    cb->scale[3] = ((float)sw - 1.6f) / (float)sw;
    cb->aux1[2] = 3u | ((c->w - 2u) << 16); /* the strips' columns */
    cb->uvRect[2] = (float)c->w;
    cb->uvRect[3] = (float)c->h;
    cb->tex[0] = (float)c->w;
    cb->tex[1] = (float)c->h;
    cb->tex[2] = 1.0f / (float)c->w;
    cb->tex[3] = 1.0f / (float)c->h;
    if (b == 1u) {
        cb->mode[3] = 1u; /* the colour adjustment (blit_tone_ps's) */
        cb->param[0] = 1.1f;
        cb->param[1] = 0.95f;
        cb->param[2] = 1.2f;
        cb->param[3] = 0.9f;
    }
    if (kFfBand[b].meta) {
        const uint32_t y0 = c->h * b / FF_BANDS + (uint32_t)c->dy;
        const uint32_t y1 = c->h * (b + 1u) / FF_BANDS + (uint32_t)c->dy;
        cb->mode[0] |= (uint32_t)ICO_DF_FOLD;
        for (int k = 0; k < 4; k++) {
            cb->aux0[k] = kFfBand[b].steps[k];
        }
        cb->aux1[0] = kFfBand[b].meta;
        cb->aux1[1] = 0x90A0B0C0u;
        cb->mode[2] = (y0 + 3u) | ((y1 - 3u) << 16);
    }
}

typedef struct FfOut {
    const char *why;
    int bad;
    uint32_t badCase;
    uint8_t got[4], want[4];
    uint64_t texels;
} FfOut;

static void ffRun(const FfCase *c, uint32_t ci, bool sabotage, FfOut *o)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC;
    const uint32_t sw = c->w + (uint32_t)c->dx, sh = c->h + (uint32_t)c->dy;
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t sPitch = (sw * 4u + a - 1u) / a * a;
    RhiTexture src = rhi_create_texture(&(RhiTextureDesc){
        sw, sh, 1, fmt, RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, "rd fold float test SCENE", 0});
    RhiTexture dst[2];
    for (int k = 0; k < 2; k++) {
        dst[k] = rhi_create_texture(
            &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd fold float test", 0});
    }
    RhiBuffer up = rhi_create_buffer(&(RhiBufferDesc){(uint64_t)sPitch * sh, RHI_BUF_COPY_SRC,
                                                      RHI_MEM_UPLOAD, "rd fold float test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[2] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize)};
    if (!src.id || !dst[0].id || !dst[1].id || !m || !back[0] || !back[1]) {
        o->why = "no memory for its textures";
    }
    const RdPipeKeyInt key[2] = {rd__post_key(RD_VS_BLIT, RD_FS_BLIT_FOLD, fmt),
                                 rd__post_key(RD_VS_BLIT, RD_FS_BLIT_FOLD_FLOAT, fmt)};
    if (!o->why) {
        for (uint32_t y = 0; y < sh; y++) {
            for (uint32_t x = 0; x < sw; x++) {
                ffRamp(x, y, m + (size_t)y * sPitch + x * 4u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            o->why = "no command list";
        } else {
            rd__upload_textures(cl);
            RhiState ss = RHI_STATE_UNDEFINED, ds[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, 0, sPitch, src, 0, (RhiRect){0, 0, sw, sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            const RhiBindGroup g = rd__tex_group(
                src, rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP));
            const RdUniform frame = rd__frame_group(c->w, c->h, 0.0f, 0.0f);
            if (!g.id || !frame.group.id) {
                o->why = "no bind group";
            }
            const RhiViewport vp = {0.0f, 0.0f, (float)c->w, (float)c->h, 0.0f, 1.0f};
            for (uint32_t k = 0; k < 2u && !o->why; k++) {
                const RhiPipeline pp = rd__get_pipeline(&key[k]);
                if (!pp.id) {
                    o->why =
                        k ? "the float body's pipeline missing" : "blit_fold_ps's pipeline missing";
                    break;
                }
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_RENDER_TARGET);
                RhiRenderPassDesc p;
                memset(&p, 0, sizeof(p));
                p.color[0].texture = dst[k];
                p.color[0].load = RHI_LOAD_CLEAR;
                p.color[0].store = RHI_STORE_STORE;
                p.colorCount = 1;
                p.width = c->w;
                p.height = c->h;
                rhi_cmd_begin_render_pass(cl, &p);
                rhi_cmd_set_viewport(cl, &vp);
                rd__set_pipeline(cl, pp, &key[k]);
                rd__bind_uniform(cl, 0, frame);
                rhi_cmd_set_bind_group(cl, 2, g);
                for (uint32_t b = 0; b < FF_BANDS; b++) {
                    const uint32_t y0 = c->h * b / FF_BANDS, y1 = c->h * (b + 1u) / FF_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    IcoDrawCB cb;
                    ffCb(&cb, b, c, sabotage && k == 1u);
                    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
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
        for (int k = 0; k < 2 && !o->why; k++) {
            if (!rhi_readback_texture(dst[k], RHI_ASPECT_COLOR, back[k], backSize, &rp[k]) ||
                rp[k] < c->w * 4u || (size_t)rp[k] * c->h > backSize) {
                o->why = "its readback failed";
            }
        }
        for (uint32_t i = 0; !o->why && i < c->w * c->h && o->bad < 0; i++) {
            const uint32_t x = i % c->w, y = i / c->w;
            const uint8_t *w0 = back[0] + (size_t)y * rp[0] + x * 4u;
            const uint8_t *g1 = back[1] + (size_t)y * rp[1] + x * 4u;
            if (memcmp(w0, g1, 4) != 0) {
                o->bad = (int)i;
                o->badCase = ci;
                memcpy(o->want, w0, 4);
                memcpy(o->got, g1, 4);
            }
        }
        if (!o->why) {
            o->texels += (uint64_t)c->w * c->h;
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
}

bool rd__fold_float_selftest(void)
{
    s_ff.test = 0;
    s_ff.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !made() || s_ff.env == 0 ||
        !g_rd.fs[RD_FS_BLIT_FOLD].id) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    s_ff.test = 2;
    static const FfCase cases[2] = {
        {"p4xl", 3040, 1440, 1, 0},
        {"2x", 1024, 896, 1, 1},
    };
    const bool sabotage = s_ff.env == 2;
    FfOut o;
    memset(&o, 0, sizeof(o));
    o.bad = -1;
    for (uint32_t i = 0; i < 2u && !o.why && o.bad < 0; i++) {
        o.badCase = i;
        ffRun(&cases[i], i, sabotage, &o);
    }
    const FfCase *c = &cases[o.badCase];
    if (!o.why && o.bad < 0) {
        s_ff.test = 1;
        snprintf(s_ff.words, sizeof(s_ff.words),
                 "passed: %llu texels the same as blit_fold_ps at 3040x1440 and 2x, six bands "
                 "each",
                 (unsigned long long)o.texels);
        rd__log("fold float: self-test: %llu texels the same as blit_fold_ps at the Pixel 4 XL's "
                "3040x1440 (offset (1, 0)) and 2x (offset (1, 1)), a ramp of every value on every "
                "channel under three tints and three fades fold forms with the bars, the strips "
                "and the colour adjustment: the same bytes",
                (unsigned long long)o.texels);
    } else if (o.why) {
        snprintf(s_ff.words, sizeof(s_ff.words), "not run: %s, case %s", o.why, c->name);
        rd__log("fold float: self-test not run (%s, case %s): blit_fold_ps draws the fold", o.why,
                c->name);
    } else {
        const uint32_t x = (uint32_t)o.bad % c->w, y = (uint32_t)o.bad / c->w;
        snprintf(s_ff.words, sizeof(s_ff.words), "failed at texel (%u, %u) of case %s", x, y,
                 c->name);
        rd__log("fold float: self-test failed at texel (%u, %u) of case %s (%ux%u, band %u): "
                "the float body's %02X%02X%02X%02X, blit_fold_ps's %02X%02X%02X%02X%s: "
                "blit_fold_ps draws the fold",
                x, y, c->name, c->w, c->h, y * FF_BANDS / c->h, o.got[0], o.got[1], o.got[2],
                o.got[3], o.want[0], o.want[1], o.want[2], o.want[3],
                sabotage ? " (ICO_RD_FOLD_FLOAT=sabotage: the float arm's red tint one level up)"
                         : "");
    }
    stateNote();
    return s_ff.test == 1;
}
