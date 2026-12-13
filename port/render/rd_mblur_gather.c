/* rd_mblur_gather.c: the motion blur's DISPLAY by three gathers, by its own
 * entry fx_mblur_gather_ps (rd_mblur_gather.h says what, why and how
 * exact).
 *
 *   rd__mblur_gather_gate  the DrawCB the gathers take, pure
 *   rd__mblur_gather_pipe  rd_replay.c doBlurSpriteDraw: the entry's
 *                          pipeline, counted
 *   rd__mbg_selftest  fx_mblur_ps against fx_mblur_gather_ps on the
 *                          device (the file's end)
 *
 * The module is made here (rd__mbg_init, from rd__lamps_init after
 * rd__mblur_forms_init) into g_rd.fs[RD_FS_FX_MBLUR_GATHER], an entry past
 * the name table's count (rd_internal.h RD_FS_SLOTS). */
#include "rd_mblur_gather.h"
#include "rd_check_record.h" /* the self-test's verdict kept between starts */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_device_rows.h" /* rd__device_value: MBLUR_GATHER */
#include "rd_mblur_forms.h" /* RD_MBF_DIRECT: the forms' direct taps alone */
#include "rd_mblur_spec.h"
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"
#include "rd_rc_words.h" /* RD_RC_DEFAULT_WORDS */

static struct {
    int env;   /* rd__mblur_gather_word_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[160];
    uint32_t replay, rDrawn, rSeen;
    uint64_t drawn, seen;
    bool saidDrawn;
    char stateSaid[400];
} s_mg;

static struct {
    uint64_t drawn, seen;
} s_blk;

static int s_bench = -1; /* 1 the other way; kept apart from s_mg (init clears it) */

int rd__mblur_gather_word_env(const char *v)
{
    if (!v || !v[0]) {
        return -1;
    }
    if (strcmp(v, "sabotage") == 0) {
        return 2;
    }
    return v[0] == '0' ? 0 : 1;
}

bool rd__mblur_gather_gate(const IcoDrawCB *cb)
{
    const uint32_t fl = cb->mode[0];
    return (fl & (uint32_t)RD_FXF_TEXTURED) != 0u && (fl & (uint32_t)RD_FXF_LINEAR) != 0u &&
           (cb->mode[1] >> 8) == 1u; /* TEXFMT RGB24: the texel's own alpha unread */
}

static bool lostOr(void)
{
    return s_mg.lost > 0;
}

static RhiShader module(void)
{
    return g_rd.fs[RD_FS_FX_MBLUR_GATHER];
}

/* asked, before the self-test: the switch, the device table's
   MBLUR_GATHER, a release candidate's default; the bench's flip over it */
static bool asked(void)
{
    if (lostOr()) {
        return false;
    }
    bool v = s_mg.env >= 0
                 ? s_mg.env >= 1
                 : rd__device_value(RHI_DC_MBLUR_GATHER) != 0 || RD_MBLUR_GATHER_RC_DEFAULT;
    if (s_bench == 1) {
        v = !v;
    }
    return v;
}

bool rd__mblur_gather_on(void)
{
    return module().id && rd__mblur_spec_on() && asked() && s_mg.test == 1;
}

int rd__mblur_gather_test_state(const char **words)
{
    if (words) {
        *words = s_mg.words[0] ? s_mg.words : "not run";
    }
    return s_mg.test;
}

RdPipeKeyInt rd__mblur_gather_key(void)
{
    RdPipeKeyInt k = rd__mblur_spec_key();
    k.fs = RD_FS_FX_MBLUR_GATHER;
    return k;
}

uint32_t rd__mbg_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!module().id || !g_rd.fs[RD_FS_FX_MBLUR].id || lostOr()) {
        return n;
    }
    const RdPipeKeyInt k = rd__mblur_gather_key();
    return rd__add_pipe_key(out, max, n, &k);
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

RhiPipeline rd__mblur_gather_pipe(IcoDrawCB *cb, uint8_t post, RhiPipeline p, RdPipeKeyInt *own,
                                  const RdPipeKeyInt **use)
{
    if (post != RD_POST_MOTION_BLUR || !*use || !module().id) {
        return p;
    }
    /* fx_mblur_ps's draw, or the forms' with the direct taps alone, by their
       own entry (fx_mblur_direct_ps) or by fx_mblur_forms_ps where that entry
       is not made (their hardware-filter forms and the rc bench's words stay
       theirs): the gathers first where on, then the direct taps, then
       fx_mblur_ps */
    const bool spec = (*use)->fs == RD_FS_FX_MBLUR;
    const bool direct = ((*use)->fs == RD_FS_FX_MBLUR_FORMS || (*use)->fs == RD_FS_FX_MB_DIRECT) &&
                        cb->aux0[0] == RD_MBF_DIRECT;
    if (!spec && !direct) {
        return p; /* not counted */
    }
    if (s_mg.replay != g_rd.replayCounter) {
        s_mg.replay = g_rd.replayCounter;
        s_mg.rDrawn = s_mg.rSeen = 0;
    }
    s_mg.rSeen++;
    s_mg.seen++;
    blkAdd(&s_blk.seen, 1);
    if (!rd__mblur_gather_on() || !rd__mblur_gather_gate(cb)) {
        return p;
    }
    *own = **use;
    own->fs = RD_FS_FX_MBLUR_GATHER;
    const RhiPipeline q = rd__get_pipeline(own);
    if (!q.id) {
        return p;
    }
    cb->aux0[0] = 0u; /* fx_mblur_gather_ps reads no form word */
    *use = own;
    s_mg.rDrawn++;
    s_mg.drawn++;
    blkAdd(&s_blk.drawn, 1);
    if (!s_mg.saidDrawn) {
        s_mg.saidDrawn = true;
        rd__log("mblur gather: the motion blur drawn by fx_mblur_gather_ps (DISPLAY by three "
                "gathers), frame %u (flags 0x%X, TEXA word 0x%X, FIX %u; in place of %s; "
                "reported once)",
                g_rd.replayCounter, cb->mode[0], cb->mode[1], cb->blend[1],
                spec                               ? "fx_mblur_ps"
                : (*use)->fs == RD_FS_FX_MB_DIRECT ? "fx_mblur_direct_ps"
                                                   : "fx_mblur_forms_ps's direct taps");
    }
    return q;
}

void rd__mblur_gather_bench(int mode)
{
    s_bench = mode < 0 ? -1 : 1;
}

/* the state's line, when it changes */
static void stateNote(void)
{
    char line[sizeof(s_mg.stateSaid)];
    const int e = s_mg.env;
    const char *how = lostOr()       ? "the loss ladder: a start after a lost one"
                      : s_bench >= 0 ? "the bench's variant"
                      : e == 0       ? "the switch 0"
                      : e == 1       ? "the switch 1"
                      : e == 2       ? "the switch sabotage"
                      : rd__device_value(RHI_DC_MBLUR_GATHER) != 0
                          ? "the device table's MBLUR_GATHER"
                      : RD_MBLUR_GATHER_RC_DEFAULT ? RD_RC_DEFAULT_WORDS
                                                   : "the build's default: off";
    snprintf(line, sizeof(line), "%s (%s; self-test %s)%s",
             rd__mblur_gather_on() ? "on"
             : asked()             ? "asked, held"
                                   : "off",
             how, s_mg.words[0] ? s_mg.words : "not run yet",
             module().id ? "" : " (no fx_mblur_gather_ps module)");
    if (strcmp(line, s_mg.stateSaid) != 0) {
        snprintf(s_mg.stateSaid, sizeof(s_mg.stateSaid), "%s", line);
        rd__log("mblur gather: the motion blur's DISPLAY by three gathers in its own entry "
                "(fx_mblur_gather_ps, the same bytes as fx_mblur_ps): %s",
                line);
    }
}

void rd__mbg_init(void)
{
    rd__mbg_shutdown();
    memset(&s_mg, 0, sizeof(s_mg));
    s_mg.env = rd__mblur_gather_word_env(getenv("ICO_RD_MBLUR_GATHER")); /* the tests only */
    const char *row = getenv("ICO_LOSS_ROW");
    s_mg.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_mg.lost = s_mg.lost > 0 ? s_mg.lost : 0;
    if (g_rd.hasDevice && !lostOr() && g_rd.fs[RD_FS_FX_MBLUR].id &&
        ico_find_shader(RD_MBLUR_GATHER_NAME)) {
        g_rd.fs[RD_FS_FX_MBLUR_GATHER] = rd__make_shader(RD_MBLUR_GATHER_NAME);
    }
    stateNote();
}

void rd__mbg_shutdown(void)
{
    if (g_rd.fs[RD_FS_FX_MBLUR_GATHER].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FX_MBLUR_GATHER]);
    }
    g_rd.fs[RD_FS_FX_MBLUR_GATHER] = (RhiShader){0};
}

void rd__mblur_gather_counts(uint64_t *drawn, uint64_t *seen, uint32_t *rDrawn, uint32_t *rSeen)
{
    const bool now = s_mg.replay == g_rd.replayCounter;
    *drawn = s_mg.drawn;
    *seen = s_mg.seen;
    *rDrawn = now ? s_mg.rDrawn : 0u;
    *rSeen = now ? s_mg.rSeen : 0u;
}

void rd__mblur_gather_text(char *out, size_t size)
{
    uint64_t d = 0, s = 0;
    uint32_t rd = 0, rs = 0;
    rd__mblur_gather_counts(&d, &s, &rd, &rs);
    snprintf(out, size,
             "mblur gather %s (self-test %s): %u of %u in the last replay, %llu of %llu "
             "in the run",
             rd__mblur_gather_on() ? "on" : "off", s_mg.words[0] ? s_mg.words : "not run", rd, rs,
             (unsigned long long)d, (unsigned long long)s);
}

void rd__mbg_line(void)
{
    const uint64_t drawn = __atomic_exchange_n(&s_blk.drawn, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    if (seen == 0) {
        return;
    }
    fprintf(stderr,
            "window: mblur gather: %llu motion blurs by fx_mblur_gather_ps (DISPLAY by three "
            "gathers) of %llu it could take\n",
            (unsigned long long)drawn, (unsigned long long)seen);
}

/* ------------------------------------------------------------ the self-test
 * The motion blur drawn by fx_mblur_ps (arm 0) and by fx_mblur_gather_ps
 * (arm 1), each from the same random DISPLAY over the same random
 * destination (the snapshot a copy of it), into one target re-filled before
 * each arm, read back, byte for byte.  MotionBlur's sprite (corners a quarter
 * pixel before pixel 0, U and V from a quarter texel, V over half the rows),
 * TEX0 the frame's power of two across (1024 at 816 GS pixels) by 512. */
#define MG_BANDS 5u

static uint8_t mgLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x2545F491u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

typedef struct MgCase {
    const char *name;
    uint32_t w, h;     /* the target's texels */
    uint32_t gsW, gsH; /* its GS frame */
    float sx, sy;      /* the target's texels per GS pixel */
    uint32_t sw, sh;   /* DISPLAY's texels */
    float ssx, ssy;    /* DISPLAY's texels per GS texel (its rows half the frame's) */
} MgCase;

static uint32_t tex0W(uint32_t gsW)
{
    uint32_t t = 512u;
    while (t < gsW && t < 4096u) {
        t <<= 1u;
    }
    return t;
}

/* band b's DrawCB (sabotage: arm 1's first band another RGBAQ) */
static void mgCb(IcoDrawCB *cb, uint32_t b, const MgCase *c, bool sabotage)
{
    static const struct {
        uint32_t flags;
        uint8_t rgba[4];
        uint32_t texa; /* TEXA mode | TEXFMT << 8 */
        uint32_t fix;
    } kBand[MG_BANDS] = {
        /* the motion blur itself (flags 0x1099, TEXA word 0x100, FIX 36) */
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_ABE | RD_FXF_DST,
         {128, 128, 128, 128},
         1u << 8,
         36},
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T |
             RD_FXF_ABE | RD_FXF_DST,
         {100, 128, 60, 128},
         1u << 8,
         100},
        {RD_FXF_TEXTURED | (1u << RD_FXF_TFX_SHIFT) | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_FBA |
             RD_FXF_ABE | RD_FXF_DST,
         {200, 30, 90, 77},
         1u << 8,
         64},
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_ABE | RD_FXF_DST, {128, 128, 128, 128}, 1u << 8, 36},
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_ABE | RD_FXF_DST,
         {128, 100, 128, 128},
         (uint32_t)RD_TEXA_7F_81_AEM | (1u << 8),
         0x7F},
    };

    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (c->gsW >> 1)), oy = (int32_t)(2048u - (c->gsH >> 1));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kBand[b].rgba[k];
    }
    if (sabotage && b == 0u) {
        cb->col[0] = 64u;
    }
    cb->mode[0] = kBand[b].flags;
    cb->mode[1] = kBand[b].texa;
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_FIX);
    cb->blend[1] = kBand[b].fix;
    cb->blend[2] = 1u;
    cb->param[0] = (float)(16 * ox - 4);
    cb->param[1] = (float)(16 * oy - 4);
    cb->param[2] = (float)(16 * ox - 4 + 16 * (int32_t)c->gsW);
    cb->param[3] = (float)(16 * oy - 4 + 16 * (int32_t)c->gsH);
    cb->uvRect[0] = 4.0f;
    cb->uvRect[1] = 4.0f;
    cb->uvRect[2] = 4.0f + 16.0f * (float)c->gsW;
    cb->uvRect[3] = 4.0f + 16.0f * (float)(c->gsH / 2u);
    cb->tex[0] = (float)tex0W(c->gsW);
    cb->tex[1] = 512.0f;
    cb->tex[2] = (float)c->sw;
    cb->tex[3] = (float)c->sh;
    cb->scale[0] = c->ssx;
    cb->scale[1] = c->ssy;
    rd__replay_blur_aux1(cb);
}

typedef struct MgOut {
    const char *why; /* not run */
    int bad;         /* the first texel apart, -1 none */
    int largest;
    uint64_t differ;
} MgOut;

/* one case, both arms; false with o->why when it could not run */
static bool mgRun(const MgCase *c, bool sabotage, MgOut *o, uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (c->w * 4u + a - 1u) / a * a, sPitch = (c->sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * c->h, sBytes = (uint64_t)sPitch * c->sh;
    RhiTexture src = rhi_create_texture(
        &(RhiTextureDesc){c->sw, c->sh, 1, fmt, usage, "rd mblur gather test source", 0});
    RhiTexture copy = rhi_create_texture(
        &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd mblur gather test snapshot", 0});
    RhiTexture dst =
        rhi_create_texture(&(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd mblur gather test", 0});
    RhiBuffer up = rhi_create_buffer(&(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC,
                                                      RHI_MEM_UPLOAD, "rd mblur gather test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *ref = malloc(backSize), *back = malloc(backSize);
    const RdPipeKeyInt ks = rd__mblur_spec_key(), kg = rd__mblur_gather_key();
    const RhiPipeline pipe[2] = {rd__get_pipeline(&ks), rd__get_pipeline(&kg)};
    o->why = NULL;
    uint32_t refPitch = 0;
    if (!src.id || !copy.id || !dst.id || !m || !ref || !back) {
        o->why = "no memory for its textures";
    } else if (!pipe[0].id || !pipe[1].id) {
        o->why = "its pipelines missing";
    } else {
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * dPitch + x] = mgLevel(y * c->w * 4u + x, 3u);
            }
        }
        for (uint32_t y = 0; y < c->sh; y++) {
            for (uint32_t x = 0; x < c->sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = mgLevel(y * c->sw * 4u + x, 4u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
    }
    RhiState ss = RHI_STATE_UNDEFINED, cs = RHI_STATE_UNDEFINED, ds = RHI_STATE_UNDEFINED;
    for (uint32_t arm = 0; !o->why && arm < 2u; arm++) {
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            o->why = "no command list";
            break;
        }
        rd__upload_textures(cl);
        if (arm == 0u) {
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, dBytes, sPitch, src, 0,
                                           (RhiRect){0, 0, c->sw, c->sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            rd__transition(cl, copy, &cs, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, copy, 0, (RhiRect){0, 0, c->w, c->h});
            rd__transition(cl, copy, &cs, RHI_STATE_SHADER_READ);
        }
        const RdUniform frame = rd__frame_group_ex(c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)),
                                                   (float)(2048u - (c->gsH >> 1)),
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
        /* the motion blur's own: bilinear magnified, nearest minified,
           REPEAT (a gather takes no filter) */
        bd[1].sampler =
            rd__sampler(RD_FILTER_LINEAR, RD_FILTER_NEAREST, RD_WRAP_REPEAT, RD_WRAP_REPEAT);
        bd[2].slot = 2;
        bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
        bd[2].texture = copy;
        bd[2].aspect = RHI_ASPECT_COLOR;
        const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
        if (!g.id || !frame.group.id) {
            o->why = "no bind group";
        }
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_DST);
        rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, dst, 0, (RhiRect){0, 0, c->w, c->h});
        rd__transition(cl, dst, &ds, RHI_STATE_RENDER_TARGET);
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = dst;
        p.color[0].load = RHI_LOAD_LOAD; /* the random destination */
        p.color[0].store = RHI_STORE_STORE;
        p.colorCount = 1;
        p.width = c->w;
        p.height = c->h;
        rhi_cmd_begin_render_pass(cl, &p);
        rhi_cmd_set_viewport(cl, &vp);
        for (uint32_t b = 0; !o->why && b < MG_BANDS; b++) {
            const uint32_t y0 = c->h * b / MG_BANDS, y1 = c->h * (b + 1u) / MG_BANDS;
            const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
            rhi_cmd_set_scissor(cl, &band);
            IcoDrawCB cb;
            mgCb(&cb, b, c, arm == 1u && sabotage);
            const RdPipeKeyInt *key = arm ? &kg : &ks;
            rd__set_pipeline(cl, pipe[arm], key);
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, rd__draw_group(&cb));
            rhi_cmd_set_bind_group(cl, 2, g);
            rhi_cmd_draw(cl, 3, 0, 1);
        }
        rhi_cmd_end_render_pass(cl);
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_SRC);
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_wait_idle();
        uint32_t rp = 0;
        uint8_t *into = arm == 0u ? ref : back;
        if (!o->why && (!rhi_readback_texture(dst, RHI_ASPECT_COLOR, into, backSize, &rp) ||
                        rp < c->w * 4u || (size_t)rp * c->h > backSize)) {
            o->why = "its readback failed";
        }
        if (arm == 0u) {
            refPitch = rp;
            continue;
        }
        for (uint32_t i = 0; !o->why && i < c->w * c->h; i++) {
            const uint32_t x = i % c->w, y = i / c->w;
            const uint8_t *w0 = ref + (size_t)y * refPitch + x * 4u;
            const uint8_t *w1 = back + (size_t)y * rp + x * 4u;
            int d = 0;
            for (int ch = 0; ch < 4; ch++) {
                const int e = abs((int)w0[ch] - (int)w1[ch]);
                d = e > d ? e : d;
            }
            o->differ += d > 0;
            o->largest = d > o->largest ? d : o->largest;
            if (d > 0 && o->bad < 0) {
                o->bad = (int)i;
            }
        }
    }
    if (!o->why) {
        *texels += (uint64_t)c->w * c->h;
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
    if (dst.id) {
        rhi_destroy_texture(dst);
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    free(ref);
    free(back);
    return o->why == NULL;
}

bool rd__mbg_selftest(void)
{
    s_mg.test = 0;
    s_mg.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !module().id || !rd__mblur_spec_on() || lostOr() ||
        !asked()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    /* the record (rd_check_record.h): the own case's SCENE and DISPLAY sizes, the blend's form */
    char ckIn[160];
    rd__ckr_targets(ckIn, sizeof(ckIn));
    const int ckRec = rd__ckr_front("mblur gather", ckIn, s_mg.words, sizeof(s_mg.words), NULL, 0);
    if (ckRec != RD_CKR_RUN) {
        s_mg.test = ckRec == RD_CKR_PASSED ? 1 : 2;
        stateNote();
        return s_mg.test == 1;
    }
    MgCase cases[4] = {
        {"own", 0, 0, 0, 0, 1.0f, 1.0f, 0, 0, 1.0f, 1.0f},
        {"p4xl", 3042, 1440, 816, 448, 3042.0f / 816.0f, 1440.0f / 448.0f, 3040, 1440,
         3040.0f / 816.0f, 1440.0f / 224.0f},
        {"2x", 192, 112, 96, 56, 2.0f, 2.0f, 192, 56, 2.0f, 2.0f},
        {"1x", 96, 56, 96, 56, 1.0f, 1.0f, 96, 28, 1.0f, 1.0f},
    };
    const RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const RdTargetRec *dc = rd__target_rec(rd_target(RD_TARGET_DISPLAY).id);
    const bool own = sc && dc && sc->color.id && dc->color.id && sc->tw && sc->th && sc->w &&
                     sc->h && dc->tw && dc->th && sc->sx > 0.0f && sc->sy > 0.0f && dc->sx > 0.0f &&
                     dc->sy > 0.0f && sc->ox == 0.0f && dc->ox == 0.0f;
    if (own) {
        cases[0] = (MgCase){"own",  sc->tw, sc->th, sc->w,  sc->h, sc->sx,
                            sc->sy, dc->tw, dc->th, dc->sx, dc->sy};
    }
    const bool sabotage = s_mg.env == 2;
    uint64_t texels = 0;
    MgOut o;
    memset(&o, 0, sizeof(o));
    o.bad = -1;
    const char *why = NULL;
    uint32_t at = 0;
    int badCase = -1;
    for (uint32_t i = own ? 0u : 1u; i < 4u && !why; i++) {
        const int before = o.bad;
        at = i;
        if (!mgRun(&cases[i], sabotage, &o, &texels)) {
            why = o.why;
        }
        if (before < 0 && o.bad >= 0) {
            badCase = (int)i;
        }
    }
    if (why) {
        s_mg.test = 2;
        snprintf(s_mg.words, sizeof(s_mg.words), "not run: %s, case %s", why, cases[at].name);
    } else if (o.bad < 0) {
        s_mg.test = 1;
        snprintf(s_mg.words, sizeof(s_mg.words), "passed: %llu of %llu texels apart",
                 (unsigned long long)o.differ, (unsigned long long)texels);
    } else {
        s_mg.test = 2;
        snprintf(s_mg.words, sizeof(s_mg.words),
                 "failed at texel %d of case %s, %llu texels apart, the largest by %d%s", o.bad,
                 cases[badCase >= 0 ? badCase : 0].name, (unsigned long long)o.differ, o.largest,
                 sabotage ? ", the switch sabotage" : "");
    }
    rd__log("mblur gather: self-test at %ux%u (%s) and %s more cases, five bands each: %s",
            own ? cases[0].w : 0u, own ? cases[0].h : 0u,
            own ? "SCENE's own size" : "SCENE not made yet", own ? "three" : "two", s_mg.words);
    if (s_mg.test == 1 || strncmp(s_mg.words, "failed", 6) == 0) {
        rd__ckr_keep("mblur gather", ckIn, s_mg.test == 1, "-");
    }
    stateNote();
    return s_mg.test == 1;
}
