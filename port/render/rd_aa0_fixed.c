/* rd_aa0_fixed.c: the softening's SCENE into AA0 by the area box's taps
 * loaded at fixed offsets (rd_aa0_fixed.h says what, why and why exact). */
#include "rd_aa0_fixed.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_a1x_hw.h"      /* rd__a1x_hw_on, its key form and twin: the form is sprite_a1x_ps's */
#include "rd_device_rows.h" /* rd__device_value: AA0_FIXED */
#include "rd_replay.h"
#include "shader_consts.h"

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    int force; /* -1 none */
    int test;  /* -1 not run, 0 failed or not run with a reason, 1 passed */
    char words[240];
    bool inSelftest, saidDrawn;
    uint64_t drawn;
} s_af = {.env = -2, .asked = -1, .force = -1, .test = -1};

static uint64_t s_afBlock; /* drawn since the last 10 s line */

int rd__aa0_fixed_env(void)
{
    if (s_af.env == -2) {
        const char *e = getenv("ICO_RD_AA0_FIXED"); /* the tests' word: no config key */
        s_af.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_af.env < 0) {
            rd__log("aa0 fixed: ICO_RD_AA0_FIXED=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_af.env;
}

bool rd__aa0_fixed_asked(void)
{
    if (s_af.asked < 0) {
        const int e = rd__aa0_fixed_env();
        const bool row = e < 0 && rd__device_value(RHI_DC_AA0_FIXED) != 0;
        const bool rc = e < 0 && !row && RD_AA0_FIXED_RC_DEFAULT;
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_af.asked = (e >= 1 || row || rc) && !lost ? 1 : 0;
        rd__log("aa0 fixed: %s (%s): the softening's SCENE into AA0 above 1x by sprite_a1x_ps "
                "with the area box's taps loaded at fixed offsets from one texel over a window "
                "of 9 x 8 or 13 x 8 taps, the loops unrolled, held to the same bytes as the box "
                "by loads",
                s_af.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0   ? "ICO_RD_AA0_FIXED=0"
                : e == 1 ? "ICO_RD_AA0_FIXED=1"
                : e == 2 ? "ICO_RD_AA0_FIXED=sabotage"
                : lost   ? "the loss ladder: a start after a lost one"
                : row    ? "the device table's AA0_FIXED"
                : rc     ? "a release candidate's default"
                         : "the build's default");
    }
    return s_af.asked != 0;
}

bool rd__aa0_fixed_on(void)
{
    if (s_af.force >= 0) {
        return s_af.force == 1 && s_af.test == 1;
    }
    return rd__aa0_fixed_asked() && s_af.test == 1;
}

void rd__aa0_fixed_force(int v)
{
    s_af.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__aa0_fixed_test_state(const char **words)
{
    if (words) {
        *words = s_af.words[0] ? s_af.words : "not run";
    }
    return s_af.test;
}

bool rd__aa0_fixed_due(const RdTargetRec *tc, uint32_t tfmt)
{
    if (!tc || tfmt != 0u || s_af.inSelftest || !rd__aa0_fixed_on() || !rd__a1x_hw_on() ||
        tc != rd__target_rec(rd_target(RD_TARGET_AA0).id)) {
        return false;
    }
    s_af.drawn++;
    __atomic_fetch_add(&s_afBlock, 1u, __ATOMIC_RELAXED);
    if (!s_af.saidDrawn) {
        s_af.saidDrawn = true;
        rd__log("aa0 fixed: the softening's SCENE into AA0 (%ux%u) drawn with the box's taps at "
                "fixed offsets, frame %u (reported once)",
                tc->tw, tc->th, g_rd.replayCounter);
    }
    return true;
}

uint64_t rd__aa0_fixed_drawn(void)
{
    return s_af.drawn;
}

void rd__aa0_fixed_line(void)
{
    const uint64_t n = __atomic_exchange_n(&s_afBlock, 0, __ATOMIC_RELAXED);
    if (n == 0) {
        return;
    }
    fprintf(stderr,
            "window: aa0 fixed: %llu of the softening's SCENE into AA0 drawn with the box's taps "
            "at fixed offsets (the run: %llu)\n",
            (unsigned long long)n, (unsigned long long)s_af.drawn);
}

/* ------------------------------------------------------------ the self-test
 * A random RGBA8 source (levels 0 .. 254, so a mark of one level shows) at
 * each case's SCENE size drawn into a target at the case's AA0 size (scale
 * 1) by sprite_a1x_ps with the box on both axes (DrawCB scale.w the steps,
 * step32x * 4096 + step32y, as rd_fx_plan.c rd__a1x_sprite_steps gives
 * them), three bands of rows, each its state's passes from the screen
 * planner, three arms:
 *   0  the box by loads (no word)
 *   1  the fixed taps (RD_A0F_WORD; under sabotage RD_A0F_MARK too)
 *   2  the fixed taps with RD_A0F_MARK (each texel the path drew one up)
 * Passed: arms 0 and 1 the same bytes everywhere, and arms 1 and 2 apart
 * at every texel of bands 0 and 1 two or more texels in from each edge
 * (where every window lies inside the source: the path ran there).
 * Bands:
 *   0  postAaDownsample's: MODULATE at 128, TCC, PABE, the TEXA clamps
 *   1  DECAL with TCC, REPEAT (no clamp flags)
 *   2  MODULATE at 128 with an alpha test GREATER 50 and a TEXA word 0x81
 * Cases (the Pixel 4 XL's steps, from its logs' scales; each case's steps
 * its source over its target, the UVs over the whole source):
 *   play  3060x1440 into 408x224: 240 x 206 (its play, SCENE at 3.75x3.214
 *         and two GS texels an AA0 texel), 9 x 8
 *   p3725 3042x1440 into 408x256: 239 x 180 (its 3.725x2.871), 9 x 8
 *   title 3040x1286 into 256x256: 380 x 161 (its title, 5.94x2.51), 13 x 8 */
#define AF_BANDS 3u
#define AF_ARMS 3
#define AF_MARGIN 2u

typedef struct AfCase {
    const char *name;
    uint32_t w, h;   /* the target's texels (scale 1) */
    uint32_t sw, sh; /* the source's texels */
} AfCase;

static const struct {
    uint32_t flags;
    uint32_t texa, atst, aref;
} kAfBand[AF_BANDS] = {
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA | ICO_DF_TEXA_CLAMP_S | ICO_DF_TEXA_CLAMP_T, 0, 0, 0},
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA | ICO_DF_DECAL, 0, 0, 0},
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA | ICO_DF_TEXA_CLAMP_S | ICO_DF_TEXA_CLAMP_T, 0x81, 6u, 50u},
};

static uint8_t afLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)((x >> 24) % 255u); /* 0 .. 254 */
}

/* band b's passes as the screen planner gives them (no blend, PABE on band
 * 0 as postAaDownsample's, Z ALWAYS without a write, no depth) */
static int afPasses(uint32_t b, RdDrawPass out[4])
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.texEnabled = 1;
    s.ds.abe = 0;
    s.ds.blend = RD_BLEND_LERP_FIX;
    s.ds.blendFix = 128;
    s.ds.pabe = b == 0u ? 1 : 0;
    s.ds.colclamp = 1;
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    RdDrawPass pl[2];
    const int n = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_FULLFRAME,
                                       RHI_FMT_RGBA8_UNORM, RHI_FMT_UNKNOWN, pl);
    if (n <= 0) {
        return 0;
    }
    if (!g_rd.noDual) {
        memcpy(out, pl, (size_t)n * sizeof(pl[0]));
        return n;
    }
    return rd__expand_no_dual(pl, n, out);
}

static void afCb(IcoDrawCB *cb, uint32_t b, const AfCase *c, const RdDrawPass *dp, uint32_t word)
{
    memset(cb, 0, sizeof(*cb));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = 128u;
    }
    cb->mode[0] = kAfBand[b].flags | ICO_DF_ABOVE1X | dp->flags;
    cb->mode[1] = kAfBand[b].texa; /* TEXFMT RGBA32 (0) */
    cb->mode[2] = kAfBand[b].atst ? (kAfBand[b].atst | (1u << 8)) : dp->modeZ;
    cb->mode[3] = kAfBand[b].atst ? kAfBand[b].aref : dp->aref;
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_FIX);
    cb->blend[1] = dp->fix;
    cb->blend[2] = 1u;
    cb->tex[0] = (float)c->sw;
    cb->tex[1] = (float)c->sh;
    cb->tex[2] = 1.0f / (float)c->sw;
    cb->tex[3] = 1.0f / (float)c->sh;
    cb->scale[0] = 1.0f; /* the target: a work buffer at scale 1 */
    cb->scale[1] = 1.0f;
    const uint32_t sx = (uint32_t)((32.0 * c->sw) / c->w + 0.5);
    const uint32_t sy = (uint32_t)((32.0 * c->sh) / c->h + 0.5);
    cb->scale[3] = (float)(sx * 4096u + sy);
    cb->aux0[0] = word;
}

/* the sprite over the target's frame, UVs over the whole source in texels */
static void afVerts(const AfCase *c, IcoSpriteVertex v[6])
{
    const uint32_t ox = 2048u - (c->w >> 1), oy = 2048u - (c->h >> 1);
    const uint16_t x0 = (uint16_t)(16u * ox), y0 = (uint16_t)(16u * oy);
    const uint16_t x1 = (uint16_t)(16u * (ox + c->w)), y1 = (uint16_t)(16u * (oy + c->h));
    const float u1 = (float)c->sw, v1 = (float)c->sh;
    const uint16_t px[6] = {x0, x1, x0, x1, x1, x0};
    const uint16_t py[6] = {y0, y0, y1, y0, y1, y1};
    const float pu[6] = {0.0f, u1, 0.0f, u1, u1, 0.0f};
    const float pv[6] = {0.0f, 0.0f, v1, 0.0f, v1, v1};
    for (int i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = px[i];
        v[i].y = py[i];
        memset(v[i].rgba, 128, 4);
        v[i].u = pu[i];
        v[i].v = pv[i];
    }
}

typedef struct AfResult {
    const char *why; /* not run */
    int bad;         /* the first texel arms 0 and 1 differ at, -1 none */
    uint8_t got[4], want[4];
    uint64_t texels, marked, unmarked; /* the inner texels of bands 0, 1: marked, not */
    int firstUnmarked;
} AfResult;

static bool afRun(const AfCase *c, bool sabotage, AfResult *res)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (c->w * 4u + a - 1u) / a * a, sPitch = (c->sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * c->h, sBytes = (uint64_t)sPitch * c->sh;
    RhiTexture src = rhi_create_texture(
        &(RhiTextureDesc){c->sw, c->sh, 1, fmt, usage, "rd aa0 fixed test source", 0});
    RhiTexture dst[AF_ARMS];
    for (int k = 0; k < AF_ARMS; k++) {
        dst[k] = rhi_create_texture(
            &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd aa0 fixed test", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd aa0 fixed test"});
    RhiBuffer vb = rhi_create_buffer(&(RhiBufferDesc){6u * sizeof(IcoSpriteVertex), RHI_BUF_VERTEX,
                                                      RHI_MEM_UPLOAD, "rd aa0 fixed corners"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    IcoSpriteVertex *vm = vb.id ? (IcoSpriteVertex *)rhi_map_buffer(vb) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[AF_ARMS];
    bool mem = true;
    for (int k = 0; k < AF_ARMS; k++) {
        back[k] = (uint8_t *)malloc(backSize);
        mem = mem && dst[k].id && back[k];
    }
    res->why = NULL;
    res->bad = -1;
    RdDrawPass dp[AF_BANDS][4];
    int np[AF_BANDS];
    if (!src.id || !mem || !m || !vm) {
        res->why = "no memory for its textures";
    }
    for (uint32_t b = 0; !res->why && b < AF_BANDS; b++) {
        np[b] = afPasses(b, dp[b]);
        if (np[b] <= 0) {
            res->why = "the screen planner gave no pass";
        }
        for (int j = 0; !res->why && j < np[b]; j++) {
            if (!rd__a1x_hw_key_ok(&dp[b][j].key)) {
                res->why = "the planner's key not of sprite_a1x_ps's form";
            }
        }
    }
    if (!res->why) {
        afVerts(c, vm);
        rhi_unmap_buffer(vb);
        vm = NULL;
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * dPitch + x] = afLevel(y * c->w * 4u + x, 3u);
            }
        }
        for (uint32_t y = 0; y < c->sh; y++) {
            for (uint32_t x = 0; x < c->sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = afLevel(y * c->sw * 4u + x, 4u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            res->why = "no command list";
        } else {
            rd__upload_textures(cl);
            RhiState ss = RHI_STATE_UNDEFINED;
            RhiState ds[AF_ARMS];
            for (int k = 0; k < AF_ARMS; k++) {
                ds[k] = RHI_STATE_UNDEFINED;
            }
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, dBytes, sPitch, src, 0,
                                           (RhiRect){0, 0, c->sw, c->sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            const RdUniform frame = rd__frame_group_ex(c->w, c->h, (float)(2048u - (c->w >> 1)),
                                                       (float)(2048u - (c->h >> 1)),
                                                       1.0f / 16777216.0f, 1.0f, 1.0f, 1.0f);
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
                rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
            bd[2].slot = 2;
            bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[2].texture = g_rd.dummy;
            bd[2].aspect = RHI_ASPECT_COLOR;
            const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
            if (!g.id || !frame.group.id) {
                res->why = "no bind group";
            }
            static const uint32_t kWord[AF_ARMS] = {0u, RD_A0F_WORD, RD_A0F_WORD | RD_A0F_MARK};
            for (int k = 0; !res->why && k < AF_ARMS; k++) {
                const uint32_t word = k == 1 && sabotage ? kWord[2] : kWord[k];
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
                rhi_cmd_set_vertex_buffer(cl, 0, vb, 0);
                for (uint32_t b = 0; !res->why && b < AF_BANDS; b++) {
                    const uint32_t y0 = c->h * b / AF_BANDS, y1 = c->h * (b + 1u) / AF_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    for (int j = 0; j < np[b] && !res->why; j++) {
                        IcoDrawCB cb;
                        afCb(&cb, b, c, &dp[b][j], word);
                        /* every arm by sprite_a1x_ps (the twin of the planner's key) */
                        const RdPipeKeyInt tw = rd__a1x_hw_twin(&dp[b][j].key);
                        const RhiPipeline tp = rd__get_pipeline(&tw);
                        if (!tp.id) {
                            res->why = "its pipelines missing";
                            break;
                        }
                        rd__set_pipeline(cl, tp, &tw);
                        rd__bind_uniform(cl, 0, frame);
                        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                        rhi_cmd_set_bind_group(cl, 2, g);
                        rhi_cmd_draw(cl, 6, 0, 1);
                    }
                }
                rhi_cmd_end_render_pass(cl);
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_COPY_SRC);
            }
            rhi_end_commands(cl);
            rhi_submit(cl);
            rhi_wait_idle();
        }
        uint32_t rp[AF_ARMS] = {0, 0, 0};
        for (int k = 0; k < AF_ARMS && !res->why; k++) {
            if (!rhi_readback_texture(dst[k], RHI_ASPECT_COLOR, back[k], backSize, &rp[k]) ||
                rp[k] < c->w * 4u || (size_t)rp[k] * c->h > backSize) {
                res->why = "its readback failed";
            }
        }
        const uint32_t innerEnd = c->h * 2u / AF_BANDS; /* bands 0 and 1 */
        for (uint32_t i = 0; !res->why && i < c->w * c->h; i++) {
            const uint32_t x = i % c->w, y = i / c->w;
            const uint8_t *p0 = back[0] + (size_t)y * rp[0] + x * 4u;
            const uint8_t *p1 = back[1] + (size_t)y * rp[1] + x * 4u;
            const uint8_t *p2 = back[2] + (size_t)y * rp[2] + x * 4u;
            if (res->bad < 0 && memcmp(p0, p1, 4) != 0) {
                res->bad = (int)i;
                memcpy(res->got, p1, 4);
                memcpy(res->want, p0, 4);
            }
            if (x >= AF_MARGIN && x + AF_MARGIN < c->w && y >= AF_MARGIN &&
                y + AF_MARGIN < innerEnd) {
                if (memcmp(p1, p2, 4) != 0) {
                    res->marked++;
                } else {
                    if (res->unmarked++ == 0) {
                        res->firstUnmarked = (int)i;
                    }
                }
            }
        }
        if (!res->why) {
            res->texels += (uint64_t)c->w * c->h;
        }
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    if (vm) {
        rhi_unmap_buffer(vb);
    }
    rhi_wait_idle();
    if (src.id) {
        rhi_destroy_texture(src);
    }
    for (int k = 0; k < AF_ARMS; k++) {
        if (dst[k].id) {
            rhi_destroy_texture(dst[k]);
        }
        free(back[k]);
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    if (vb.id) {
        rhi_destroy_buffer(vb);
    }
    return res->why == NULL;
}

static bool afFail(const char *words)
{
    s_af.test = 0;
    snprintf(s_af.words, sizeof(s_af.words), "%s", words);
    rd__log("aa0 fixed: off for the run (self-test %s): the box by its loops", s_af.words);
    return false;
}

bool rd__aa0_fixed_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !rd__aa0_fixed_asked()) {
        return true; /* not asked here: nothing to check */
    }
    if (!rd__a1x_hw_on()) {
        return afFail("not run: sprite_a1x_ps does not draw the decimation (the fixed taps are "
                      "its alone)");
    }
    static const AfCase cases[3] = {
        {"play", 408, 224, 3060, 1440},
        {"p3725", 408, 256, 3042, 1440},
        {"title", 256, 256, 3040, 1286},
    };
    const bool sabotage = rd__aa0_fixed_env() == 2;
    AfResult res;
    memset(&res, 0, sizeof(res));
    uint64_t marked = 0;
    s_af.inSelftest = true;
    for (uint32_t i = 0; i < 3u; i++) {
        res.marked = res.unmarked = 0;
        res.firstUnmarked = -1;
        const bool ran = afRun(&cases[i], sabotage, &res);
        char words[240];
        if (!ran) {
            s_af.inSelftest = false;
            snprintf(words, sizeof(words), "not run: %s, case %s", res.why, cases[i].name);
            return afFail(words);
        }
        if (res.bad >= 0) {
            s_af.inSelftest = false;
            const AfCase *c = &cases[i];
            snprintf(words, sizeof(words),
                     "failed at texel %d (%u, %u) of case %s %ux%u: %02X%02X%02X%02X for "
                     "%02X%02X%02X%02X",
                     res.bad, (uint32_t)res.bad % c->w, (uint32_t)res.bad / c->w, c->name, c->w,
                     c->h, res.got[0], res.got[1], res.got[2], res.got[3], res.want[0], res.want[1],
                     res.want[2], res.want[3]);
            return afFail(words);
        }
        if (res.unmarked > 0 || res.marked == 0) {
            s_af.inSelftest = false;
            const AfCase *c = &cases[i];
            snprintf(words, sizeof(words),
                     "failed: the fixed taps not drawn at %llu of %llu inner texels of case %s "
                     "(the first at %d)",
                     (unsigned long long)res.unmarked,
                     (unsigned long long)(res.marked + res.unmarked), c->name, res.firstUnmarked);
            return afFail(words);
        }
        marked += res.marked;
    }
    s_af.inSelftest = false;
    s_af.test = 1;
    snprintf(s_af.words, sizeof(s_af.words),
             "passed: %llu texels the same as the box by loads at steps 240x206, 239x180 and "
             "380x161, three forms each; the fixed taps drawn at all %llu inner texels",
             (unsigned long long)res.texels, (unsigned long long)marked);
    rd__log("aa0 fixed: %s (self-test %s)", rd__aa0_fixed_asked() ? "on" : "off", s_af.words);
    return true;
}
