/* rd_glow_band.c: the glow's rows pass over the lamps' rows alone
 * (rd_glow_band.h says what, why and why exact; the pass is rd_aura_box.c's,
 * the rows rd_lamps.c's rd__lamps_lit_rows). */
#include "rd_glow_band.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_aura_rows.h" /* the rows pass's fixed entries and their gate */
#include "rd_lamps.h"     /* rd__lamps_lit_rows */
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_GBAND_WHY_COUNT] = {
    "over the lamps' rows",
    "off",
    "not a lamps picture",
    "a lamp's box not known, or another draw into WORK2",
    "WORK2's passes not begun with the fill's clear to 0, then loaded",
    "not the planned reduction, WORK2 at the GS size, or another height",
    "not an RGBA32 source",
    "the lamps' rows are every row",
};

const char *rd__glow_band_why_text(int why)
{
    return why >= 0 && why < RD_GBAND_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    int force; /* -1 none */
    int test;  /* -1 not run, 0 failed or not run with a reason, 1 passed */
    char words[240];
    uint64_t banded, kept, why[RD_GBAND_WHY_COUNT];
    uint64_t rowsDrawn, rowsAll;
    bool said[RD_GBAND_WHY_COUNT], saidTaken;
} s_gbd = {.env = -2, .asked = -1, .force = -1, .test = -1};

/* the 10 s line's sums (the window's thread takes them) */
static struct {
    uint64_t banded, kept, why[RD_GBAND_WHY_COUNT], rowsDrawn, rowsAll;
} s_blk;

/* ----------------------------------------------------------------- pure */

int rd__glow_band_why(bool on, int lit, uint32_t texfmt, uint32_t h, uint32_t y0, uint32_t y1)
{
    if (!on) {
        return RD_GBAND_WHY_OFF;
    }
    switch (lit) {
    case RD_LAMPS_LIT_ROWS:
        break;
    case RD_LAMPS_LIT_PLAN:
        return RD_GBAND_WHY_PLAN;
    case RD_LAMPS_LIT_BOX:
        return RD_GBAND_WHY_BOX;
    case RD_LAMPS_LIT_CLEAR:
        return RD_GBAND_WHY_CLEAR;
    default:
        return RD_GBAND_WHY_ORDER;
    }
    if (texfmt != (uint32_t)ICO_TEXFMT_RGBA32) {
        return RD_GBAND_WHY_TEXA; /* gs_texa_expand leaves only RGBA32 as it is */
    }
    if (y0 > y1 || y1 > h || h == 0u) {
        return RD_GBAND_WHY_ORDER;
    }
    if (y0 == 0u && y1 == h) {
        return RD_GBAND_WHY_WHOLE;
    }
    return RD_GBAND_WHY_NONE;
}

/* -------------------------------------------------------------- the switch */

int rd__glow_band_env(void)
{
    if (s_gbd.env == -2) {
        const char *e = getenv("ICO_RD_GLOW_BAND"); /* the tests' word: no config key */
        s_gbd.env = e == NULL || e[0] == '\0'                      ? -1
                    : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                    : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                    : strcmp(e, "sabotage") == 0                   ? 2
                                                                   : -1;
        if (e != NULL && e[0] != '\0' && s_gbd.env < 0) {
            rd__log("glow band: ICO_RD_GLOW_BAND=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_gbd.env;
}

bool rd__glow_band_asked(void)
{
    if (s_gbd.asked < 0) {
        const int e = rd__glow_band_env();
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_gbd.asked = (e >= 1 || (e < 0 && RD_GLOW_BAND_DEFAULT)) && !lost ? 1 : 0;
        rd__log("glow band: %s (%s): the glow's rows pass into ROWBOX over the lamps' rows of "
                "WORK2 alone, ROWBOX cleared to 0 first (every other row of WORK2 is the fill's "
                "(0, 0, 0, 0), whose rows are 0); the same bytes",
                s_gbd.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0                 ? "ICO_RD_GLOW_BAND=0"
                : e == 1               ? "ICO_RD_GLOW_BAND=1"
                : e == 2               ? "ICO_RD_GLOW_BAND=sabotage"
                : lost                 ? "the loss ladder: a start after a lost one"
                : RD_GLOW_BAND_DEFAULT ? "the build's default, on in a release"
                                       : "the build's default");
    }
    return s_gbd.asked != 0;
}

bool rd__glow_band_on(void)
{
    if (s_gbd.force >= 0) {
        return s_gbd.force == 1 && s_gbd.test == 1;
    }
    return rd__glow_band_asked() && s_gbd.test == 1;
}

void rd__glow_band_force(int v)
{
    s_gbd.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__glow_band_test_state(const char **words)
{
    if (words) {
        *words = s_gbd.words[0] ? s_gbd.words : "not run";
    }
    return s_gbd.test;
}

void rd__glow_band_init(void)
{
    s_gbd.test = -1; /* a renderer's own self-test */
    s_gbd.words[0] = '\0';
    s_gbd.banded = s_gbd.kept = s_gbd.rowsDrawn = s_gbd.rowsAll = 0;
    memset(s_gbd.why, 0, sizeof(s_gbd.why));
    memset(s_gbd.said, 0, sizeof(s_gbd.said));
    s_gbd.saidTaken = false;
    memset(&s_blk, 0, sizeof(s_blk));
}

/* ------------------------------------------------------------ the pass */

static bool kept(int why, uint32_t h)
{
    if (why < 0 || why >= RD_GBAND_WHY_COUNT) {
        why = RD_GBAND_WHY_ORDER;
    }
    s_gbd.kept++;
    s_gbd.why[why]++;
    s_gbd.rowsDrawn += h;
    s_gbd.rowsAll += h;
    __atomic_fetch_add(&s_blk.kept, 1u, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_blk.why[why], 1u, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_blk.rowsDrawn, (uint64_t)h, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_blk.rowsAll, (uint64_t)h, __ATOMIC_RELAXED);
    if (why != RD_GBAND_WHY_OFF && !s_gbd.said[why]) {
        s_gbd.said[why] = true;
        rd__log("glow band: the glow's rows pass drawn over every row of WORK2: %s, frame %u "
                "(reported once for this reason)",
                kWhy[why], g_rd.replayCounter);
    }
    return false;
}

bool rd__glow_band_rows(const IcoDrawCB *cb, uint32_t h, uint32_t *y0, uint32_t *y1)
{
    *y0 = 0;
    *y1 = h;
    const bool on = rd__glow_band_on();
    uint32_t a = 0, b = h;
    const int lit = on ? rd__lamps_lit_rows(h, &a, &b) : RD_LAMPS_LIT_PLAN;
    const int why = rd__glow_band_why(on, lit, cb ? cb->mode[1] >> 8 : 0u, h, a, b);
    if (why != RD_GBAND_WHY_NONE) {
        return kept(why, h);
    }
    *y0 = a;
    *y1 = b;
    s_gbd.banded++;
    s_gbd.rowsDrawn += b - a;
    s_gbd.rowsAll += h;
    __atomic_fetch_add(&s_blk.banded, 1u, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_blk.rowsDrawn, (uint64_t)(b - a), __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_blk.rowsAll, (uint64_t)h, __ATOMIC_RELAXED);
    if (!s_gbd.saidTaken) {
        s_gbd.saidTaken = true;
        rd__log("glow band: the glow's rows pass drawn over WORK2's rows %u to %u of %u alone "
                "(the lamps' boxes), ROWBOX cleared to 0 first, frame %u (reported once)",
                a, b, h, g_rd.replayCounter);
    }
    return true;
}

/* ------------------------------------------------------------ the lines */

void rd__glow_band_line(void)
{
    const uint64_t t = __atomic_exchange_n(&s_blk.banded, 0, __ATOMIC_RELAXED);
    const uint64_t k = __atomic_exchange_n(&s_blk.kept, 0, __ATOMIC_RELAXED);
    const uint64_t rd = __atomic_exchange_n(&s_blk.rowsDrawn, 0, __ATOMIC_RELAXED);
    const uint64_t ra = __atomic_exchange_n(&s_blk.rowsAll, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_GBAND_WHY_COUNT];
    for (int i = 0; i < RD_GBAND_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (t == 0 && k == w[RD_GBAND_WHY_OFF]) {
        return;
    }
    fprintf(stderr,
            "window: glow band: %llu of %llu glow rows passes over the lamps' rows alone (%llu of "
            "%llu ROWBOX rows drawn, the rest cleared), %llu over every row (%llu off, %llu not a "
            "lamps picture, %llu a box not known, %llu WORK2's passes, %llu order, %llu TEXA, "
            "%llu every row lit)\n",
            (unsigned long long)t, (unsigned long long)(t + k), (unsigned long long)rd,
            (unsigned long long)ra, (unsigned long long)k, (unsigned long long)w[RD_GBAND_WHY_OFF],
            (unsigned long long)w[RD_GBAND_WHY_PLAN], (unsigned long long)w[RD_GBAND_WHY_BOX],
            (unsigned long long)w[RD_GBAND_WHY_CLEAR], (unsigned long long)w[RD_GBAND_WHY_ORDER],
            (unsigned long long)w[RD_GBAND_WHY_TEXA], (unsigned long long)w[RD_GBAND_WHY_WHOLE]);
}

void rd__glow_band_text(char *out, size_t size)
{
    const char *words = NULL;
    (void)rd__glow_band_test_state(&words);
    snprintf(out, size,
             "glow band %s (self-test %s): %llu glow rows passes over the lamps' rows alone "
             "(%llu of %llu rows drawn), %llu over every row (%llu not a lamps picture, %llu a "
             "box not known, %llu WORK2's passes, %llu order, %llu every row lit)",
             rd__glow_band_on() ? "on" : "off", words, (unsigned long long)s_gbd.banded,
             (unsigned long long)s_gbd.rowsDrawn, (unsigned long long)s_gbd.rowsAll,
             (unsigned long long)s_gbd.kept, (unsigned long long)s_gbd.why[RD_GBAND_WHY_PLAN],
             (unsigned long long)s_gbd.why[RD_GBAND_WHY_BOX],
             (unsigned long long)s_gbd.why[RD_GBAND_WHY_CLEAR],
             (unsigned long long)s_gbd.why[RD_GBAND_WHY_ORDER],
             (unsigned long long)s_gbd.why[RD_GBAND_WHY_WHOLE]);
}

void rd__glow_band_counts(uint64_t *banded, uint64_t *whole, uint64_t *rowsDrawn, uint64_t *rowsAll)
{
    if (banded) {
        *banded = s_gbd.banded;
    }
    if (whole) {
        *whole = s_gbd.kept;
    }
    if (rowsDrawn) {
        *rowsDrawn = s_gbd.rowsDrawn;
    }
    if (rowsAll) {
        *rowsAll = s_gbd.rowsAll;
    }
}

/* ------------------------------------------------------------ the self-test
 * A random RGBA8 source whose rows outside a band are 0 (the band's levels
 * 1 .. 255, so every banded row sums above 0) read into a ROWBOX three
 * times (arm 0 over every row with DONT_CARE, arm 1 the band's rows under
 * a scissor after a CLEAR to 0, arm 2 arm 0 again), each through the rows
 * pass's key as rd_aura_box.c picks it (rd__aura_rows_pick's entry where
 * the fixed taps are on and take the case, else fx_aura_rows_ps), its
 * DrawCB and FrameCB as the pass binds them (the reduction's sprite: UV
 * from 8 over the GS frame, a ROWBOX column two GS texels; MODULATE with
 * TCC, both clamps, RGBA32), read back (RGBA16 UINT) and compared texel
 * for texel: arm 0 against arm 2 (the reference steady), arm 1 against arm
 * 0.  The sprite covers every column, so arms 0 and 2 write every texel.
 * Cases (48 rows each; a row's sum depends on its own row alone):
 *   middle  the Pixel 4 XL's glow: GS 816 at 3.75, Full pixel's crop of 9
 *           texels (WORK2 3042), ROWBOX 408 wide: step 240; band 13 .. 31
 *   top     the PowerVR phone's: GS 512 at 4.617 (2364), ROWBOX 256: step
 *           295; band 0 .. 11
 *   bottom  GS 256 at 2 (512), ROWBOX 128, U from 3 GS texels before the
 *           texture to 3 past it (both clamps reached): step 131; band
 *           37 .. 48
 * Sabotage (ICO_RD_GLOW_BAND=sabotage): arm 1's band one row short at its
 * end, a row of levels 1 .. 255 left 0: it must refuse. */
#define GBD_CASES 3u
#define GBD_ROWS 48u

typedef struct GbdCase {
    const char *name;
    uint32_t gw;     /* the GS frame's width */
    float scale;     /* WORK2 texels a GS texel across */
    uint32_t crop;   /* Full pixel's left-out texels a side */
    int32_t du;      /* U past each end, 16ths */
    uint32_t b0, b1; /* the band's rows */
} GbdCase;

static const GbdCase kCases[GBD_CASES] = {
    {"middle", 816, 3.75f, 9, 0, 13, 31},
    {"top", 512, 4.617f, 0, 0, 0, 11},
    {"bottom", 256, 2.0f, 0, 48, 37, 48},
};

static uint8_t gbdLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x3C6EF372u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)((x >> 24) | 1u); /* 1 .. 255: every banded texel lit */
}

static uint32_t pow2At(uint32_t v)
{
    uint32_t t = 1u;
    while (t < v && t < 4096u) {
        t <<= 1u;
    }
    return t;
}

static uint32_t gbdSrcW(const GbdCase *c)
{
    return (uint32_t)lrintf((float)c->gw * c->scale) - 2u * c->crop;
}

/* the rows pass's DrawCB for case c (rd_replay.c doBlurSpriteDraw's words
   for the glow's WORK2 into WORK0, a WORK0 column two GS texels) */
static void gbdCb(const GbdCase *c, IcoDrawCB *cb)
{
    const uint32_t dw = c->gw / 2u, sw = gbdSrcW(c);
    const int32_t ox = (int32_t)(2048u - (dw >> 1)), oy = (int32_t)(2048u - (GBD_ROWS >> 1));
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
    cb->param[2] = (float)(16 * ox + 16 * (int32_t)dw);
    cb->param[3] = (float)(16 * oy + 16 * (int32_t)GBD_ROWS);
    cb->uvRect[0] = (float)(8 - c->du);
    cb->uvRect[1] = 8.0f;
    cb->uvRect[2] = (float)(16 * (int32_t)c->gw + c->du);
    cb->uvRect[3] = (float)(16 * (int32_t)GBD_ROWS);
    cb->tex[0] = (float)pow2At(c->gw);
    cb->tex[1] = (float)pow2At(GBD_ROWS);
    cb->tex[2] = (float)sw;
    cb->tex[3] = (float)GBD_ROWS;
    cb->scale[0] = c->scale;
    cb->scale[1] = 1.0f;
    cb->scale[2] = c->crop ? (float)c->crop / (float)sw : 0.0f;
    const double kx =
        (double)(16 * (int32_t)c->gw + 2 * c->du - 8) / (double)(16 * dw) * (double)c->scale * 32.0;
    const uint32_t sx = (uint32_t)floor(kx + 0.5), sy = 360u;
    cb->scale[3] = (float)(sx * 4096u + sy);
    rd__replay_blur_aux1(cb);
}

/* the rows pass's key as rd_aura_box.c draws it for cb (rd__aura_rows_pick's
   choice, not counted): *fixed 16 or 24 for a fixed entry, 0 the loop */
static RdPipeKeyInt gbdKey(const IcoDrawCB *cb, int *fixed)
{
    RdPipeKeyInt k = rd__post_key(RD_VS_FX_RECT, RD_FS_FX_AURA_ROWS, RHI_FMT_RGBA16_UINT);
    int wx = 0;
    *fixed = 0;
    if (rd__aura_rows_on() && rd__aura_rows_why(cb, &wx) == RD_AFR_WHY_NONE) {
        const RdFsId fs = wx == 24 ? RD_FS_AURA_ROWS24 : RD_FS_AURA_ROWS16;
        if (g_rd.fs[fs].id) {
            k = rd__post_key(RD_VS_FX_RECT, fs, RHI_FMT_RGBA16_UINT);
            *fixed = wx;
        }
    }
    return k;
}

typedef struct GbdOut {
    const char *why;
    int bad, badArm;
    uint16_t got[4], want[4];
} GbdOut;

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

static bool gbdRun(const GbdCase *c, bool sabotage, GbdOut *o, uint64_t *texels, int *usedFixed)
{
    const uint32_t w = c->gw / 2u, h = GBD_ROWS, sw = gbdSrcW(c), sh = GBD_ROWS;
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t sPitch = (sw * 4u + a - 1u) / a * a;
    const uint64_t sBytes = (uint64_t)sPitch * sh;
    RhiTexture src = rhi_create_texture(&(RhiTextureDesc){sw, sh, 1, RHI_FMT_RGBA8_UNORM,
                                                          RHI_TEX_SAMPLED | RHI_TEX_COPY_DST,
                                                          "rd glow band source", 0});
    RhiTexture rows = rhi_create_texture(&(RhiTextureDesc){
        w, h, 1, RHI_FMT_RGBA16_UINT, RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC,
        "rd glow band test ROWBOX", 0});
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd glow band test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(w * 8u + 1024u) * h + 4096u;
    uint8_t *back[3] = {malloc(backSize), malloc(backSize), malloc(backSize)};
    uint32_t pitch[3] = {0, 0, 0};
    o->why = NULL;
    IcoDrawCB cb;
    gbdCb(c, &cb);
    int fixed = 0;
    const RdPipeKeyInt key = gbdKey(&cb, &fixed);
    *usedFixed = fixed;
    if (!src.id || !rows.id || !m || !back[0] || !back[1] || !back[2]) {
        o->why = "no memory for its textures";
    }
    /* the pipeline made here, in the check's own turn */
    const RhiPipeline pipe = o->why ? (RhiPipeline){0} : rd__get_pipeline(&key);
    if (!o->why && !pipe.id) {
        o->why = "its pipeline missing";
    }
    if (!o->why) {
        for (uint32_t y = 0; y < sh; y++) {
            const bool lit = y >= c->b0 && y < c->b1;
            for (uint32_t x = 0; x < sw * 4u; x++) {
                m[(size_t)y * sPitch + x] = lit ? gbdLevel(y * sw * 4u + x, 59u) : 0u;
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
    }
    /* the band arm 1 draws: the case's, one row short under the sabotage */
    const uint32_t b0 = c->b0, b1 = sabotage && c->b1 > c->b0 ? c->b1 - 1u : c->b1;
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
        /* rd_aura_box.c's FrameCB: WORK0's origin, scale 1, no crop */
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
        const bool band = arm == 1u;
        rd__transition(cl, rows, &rs, RHI_STATE_RENDER_TARGET);
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = rows;
        /* as rd_aura_box.c begins the pass: the band after a clear to 0, the
           whole pass over every texel */
        p.color[0].load = band ? RHI_LOAD_CLEAR : RHI_LOAD_DONT_CARE;
        p.color[0].store = RHI_STORE_STORE;
        p.colorCount = 1;
        p.width = w;
        p.height = h;
        rhi_cmd_begin_render_pass(cl, &p);
        const RhiViewport vp = {0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
        rhi_cmd_set_viewport(cl, &vp);
        const RhiRect sc = band ? (RhiRect){0, (int32_t)b0, w, b1 - b0} : (RhiRect){0, 0, w, h};
        if (!o->why && sc.h > 0u) {
            rhi_cmd_set_scissor(cl, &sc);
            rd__set_pipeline(cl, pipe, &key);
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, rd__draw_group(&cb));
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
       bytes twice is no verdict), then the band against arm 0 */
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

static bool gbdFail(const char *words)
{
    s_gbd.test = 0;
    snprintf(s_gbd.words, sizeof(s_gbd.words), "%s", words);
    rd__log("glow band: off for the run (self-test %s): the glow's rows pass over every row",
            s_gbd.words);
    return false;
}

bool rd__glow_band_selftest(void)
{
    if (s_gbd.test >= 0) {
        return s_gbd.test == 1;
    }
    if (!g_rd.inited || !g_rd.hasDevice || !rd__glow_band_asked()) {
        return true; /* not asked here: nothing made, nothing to check */
    }
    if (!g_rd.fs[RD_FS_FX_AURA_ROWS].id || !g_rd.vs[RD_VS_FX_RECT].id) {
        return gbdFail("not run: no fx_aura_rows_ps, the rows pass's entry");
    }
    const bool sabotage = rd__glow_band_env() == 2;
    uint64_t texels = 0;
    int entries = 0; /* bit 0 the loop, bit 1 the 16 window, bit 2 the 24 */
    for (uint32_t i = 0; i < GBD_CASES; i++) {
        const GbdCase *c = &kCases[i];
        GbdOut o;
        memset(&o, 0, sizeof(o));
        o.bad = -1;
        int fixed = 0;
        char words[240];
        if (!gbdRun(c, sabotage, &o, &texels, &fixed)) {
            snprintf(words, sizeof(words), "not run: %s, case %s", o.why, c->name);
            return gbdFail(words);
        }
        /* no brackets in the words: the tests read them up to the next ')' */
        if (o.bad >= 0) {
            const uint32_t w = c->gw / 2u;
            snprintf(words, sizeof(words),
                     "failed at texel %d, %u %u, of case %s, %s: %u %u %u %u for %u %u %u %u%s",
                     o.bad, (uint32_t)o.bad % w, (uint32_t)o.bad / w, c->name,
                     o.badArm == 2 ? "the whole pass not steady" : "the band apart",
                     (unsigned)o.got[0], (unsigned)o.got[1], (unsigned)o.got[2], (unsigned)o.got[3],
                     (unsigned)o.want[0], (unsigned)o.want[1], (unsigned)o.want[2],
                     (unsigned)o.want[3], sabotage ? ", ICO_RD_GLOW_BAND=sabotage" : "");
            return gbdFail(words);
        }
        entries |= fixed == 24 ? 4 : fixed == 16 ? 2 : 1;
    }
    s_gbd.test = 1;
    snprintf(s_gbd.words, sizeof(s_gbd.words),
             "passed: %llu texels of ROWBOX the same with the band cleared and drawn as drawn "
             "whole, three bands at steps 240, 295 and 131 by%s%s%s",
             (unsigned long long)texels, (entries & 1) ? " fx_aura_rows_ps" : "",
             (entries & 2) ? " fx_aura_rows16_ps" : "", (entries & 4) ? " fx_aura_rows24_ps" : "");
    rd__log("glow band: %s (self-test %s)", rd__glow_band_asked() ? "on" : "off", s_gbd.words);
    return true;
}
