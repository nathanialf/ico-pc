/* rd_a1x_form.c: the softening's SCENE into AA0 by one entry a form of the
 * area box (rd_a1x_form.h says what, why and why exact).
 *
 * The modules are made here (rd__a1x_form_init, from rd__a1x_hw_init once
 * sprite_a1x_ps's are) into g_rd.fs[RD_FS_A1X_*] and, on a device without
 * dual-source blending, g_rd.fsNoDual[RD_FS_A1X_*] (rd_pipeline.c
 * pipelineDesc picks the second for a key with gs.nodual), slots past the
 * name table's count (rd_internal.h RD_FS_SLOTS). */
#include "rd_a1x_form.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_a1x_hw.h"         /* the gate, the twin, rd__a1x_hw_on */
#include "rd_aa0_fixed.h"      /* the fixed taps' switch */
#include "rd_aa0_quads.h"      /* the quads' switch */
#include "rd_aa0_rows.h"       /* the column over its rows */
#include "rd_crack_straight.h" /* rd__refetch_module: the retry with the fetch rewrite */
#include "rd_device_rows.h"
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const struct {
    const char *name, *nodual;
    RdFsId fs;
    uint32_t steps; /* the fixed taps' steps (step32x << 12 | step32y), 0 the others */
} kForm[RD_A1XF_COUNT] = {
    [RD_A1XF_GENERAL] = {RD_A1X_HW_NAME, RD_A1X_HW_NAME_NODUAL, RD_FS_SPRITE_A1X, 0u},
    [RD_A1XF_LOADS] = {"sprite_a1x_loads_ps", "sprite_a1x_loads_ps_nodual", RD_FS_A1X_LOADS, 0u},
    [RD_A1XF_PAIRS] = {"sprite_a1x_pairs_ps", "sprite_a1x_pairs_ps_nodual", RD_FS_A1X_PAIRS, 0u},
    [RD_A1XF_QUADS] = {"sprite_a1x_quads_ps", "sprite_a1x_quads_ps_nodual", RD_FS_A1X_QUADS, 0u},
    [RD_A1XF_FIX240] = {"sprite_a1x_fixed_240x206_ps", "sprite_a1x_fixed_240x206_ps_nodual",
                        RD_FS_A1X_FIX240, (240u << 12) | 206u},
    [RD_A1XF_FIX239] = {"sprite_a1x_fixed_239x180_ps", "sprite_a1x_fixed_239x180_ps_nodual",
                        RD_FS_A1X_FIX239, (239u << 12) | 180u},
    [RD_A1XF_FIX380] = {"sprite_a1x_fixed_380x161_ps", "sprite_a1x_fixed_380x161_ps_nodual",
                        RD_FS_A1X_FIX380, (380u << 12) | 161u},
    [RD_A1XF_COL8] = {"aa0_col8_ps", "aa0_col8_ps_nodual", RD_FS_AA0_COL8, 0u},
    [RD_A1XF_COL13] = {"aa0_col13_ps", "aa0_col13_ps_nodual", RD_FS_AA0_COL13, 0u},
};

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    bool lost;
    int force; /* -1 none */
    bool ran;  /* the self-test ran for this renderer */
    int test[RD_A1XF_COUNT];
    char words[RD_A1XF_COUNT][200];
    int cur;
    bool said[RD_A1XF_COUNT];
    bool refetched; /* the failed entries made again with the fetch rewrite (fmRefetch) */
} s_fm = {.env = -2, .asked = -1, .force = -1};

static uint64_t s_fmBlock[RD_A1XF_COUNT], s_fmRun[RD_A1XF_COUNT];

int rd__a1x_form_env(void)
{
    if (s_fm.env == -2) {
        const char *e = getenv("ICO_RD_A1X_FORM"); /* the tests' word: no config key */
        s_fm.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_fm.env < 0) {
            rd__log("a1x forms: ICO_RD_A1X_FORM=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_fm.env;
}

bool rd__a1x_form_asked(void)
{
    if (s_fm.asked < 0) {
        const int e = rd__a1x_form_env();
        const bool row = e < 0 && rd__device_value(RHI_DC_A1X_FORMS) != 0;
        const bool rc = e < 0 && !row && RD_A1X_FORM_RC_DEFAULT;
        const char *lr = getenv("ICO_LOSS_ROW");
        s_fm.lost = lr != NULL && strtol(lr, NULL, 10) > 0;
        const bool lost = e < 0 && s_fm.lost;
        s_fm.asked = (e >= 1 || row || rc) && !lost ? 1 : 0;
        rd__log("a1x forms: %s (%s): the softening's SCENE into AA0 by one entry a form of the "
                "area box (sprite_a1x_loads_ps, sprite_a1x_pairs_ps; the fixed taps' and the "
                "quads' entries by their own switches), the pipeline's entry the form, held to "
                "sprite_a1x_ps's bytes",
                s_fm.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0   ? "ICO_RD_A1X_FORM=0"
                : e == 1 ? "ICO_RD_A1X_FORM=1"
                : e == 2 ? "ICO_RD_A1X_FORM=sabotage"
                : lost   ? "the loss ladder: a start after a lost one"
                : row    ? "the device table's A1X_FORMS"
                : rc     ? "the build's default, on in a release"
                         : "the build's default");
    }
    return s_fm.asked != 0;
}

static RhiShader moduleOf(int f)
{
    return g_rd.noDual ? g_rd.fsNoDual[kForm[f].fs] : g_rd.fs[kForm[f].fs];
}

bool rd__a1x_form_usable(int form)
{
    if (form == RD_A1XF_COL8 || form == RD_A1XF_COL13) {
        return rd__aa0_rows_col_ready(form); /* rd_aa0_rows.c's modules and self-test */
    }
    if (form <= RD_A1XF_GENERAL || form >= RD_A1XF_COUNT || !moduleOf(form).id) {
        return false;
    }
    return form == RD_A1XF_QUADS || s_fm.test[form] == 1;
}

bool rd__a1x_form_on(void)
{
    return rd__a1x_form_asked() && rd__a1x_form_usable(RD_A1XF_LOADS) &&
           rd__a1x_form_usable(RD_A1XF_PAIRS);
}

static bool wantedHere(void)
{
    /* the modules and the self-test: the forms asked, or the fixed taps or
       the quads (their entries are here) */
    return rd__a1x_form_asked() || rd__aa0_fixed_asked() || rd__aa0_quads_asked() ||
           (RD_AA0_QUADS_BENCH && rd__aa0_quads_env() < 0 && !s_fm.lost);
}

void rd__a1x_form_init(void)
{
    rd__a1x_form_shutdown();
    for (int f = 0; f < RD_A1XF_COUNT; f++) {
        s_fm.test[f] = -1;
        s_fm.words[f][0] = '\0';
        s_fm.said[f] = false;
    }
    s_fm.ran = false;
    s_fm.refetched = false;
    s_fm.cur = 0;
    if (!g_rd.hasDevice || !wantedHere()) {
        return;
    }
    const bool dual = rhi_limits()->dualSourceBlend;
    if (dual ? !g_rd.fs[RD_FS_SPRITE_A1X].id : !g_rd.fsNoDual[RD_FS_SPRITE_A1X].id) {
        return; /* the forms ride on sprite_a1x_ps's gate and turn */
    }
    for (int f = RD_A1XF_LOADS; f <= RD_A1XF_OWN_LAST; f++) {
        const char *n = dual ? kForm[f].name : kForm[f].nodual;
        if (ico_find_shader(n)) {
            if (dual) {
                g_rd.fs[kForm[f].fs] = rd__make_shader(n);
            } else {
                g_rd.fsNoDual[kForm[f].fs] = rd__make_shader(n);
            }
        }
    }
}

void rd__a1x_form_shutdown(void)
{
    for (int f = RD_A1XF_LOADS; f <= RD_A1XF_OWN_LAST; f++) {
        if (g_rd.hasDevice && g_rd.fs[kForm[f].fs].id) {
            rhi_destroy_shader(g_rd.fs[kForm[f].fs]);
        }
        if (g_rd.hasDevice && g_rd.fsNoDual[kForm[f].fs].id) {
            rhi_destroy_shader(g_rd.fsNoDual[kForm[f].fs]);
        }
        g_rd.fs[kForm[f].fs] = (RhiShader){0};
        g_rd.fsNoDual[kForm[f].fs] = (RhiShader){0};
    }
}

int rd__a1x_form_bench_nodual(char *made, size_t size)
{
    int n = 0;
    size_t at = 0;
    if (made && size) {
        made[0] = '\0';
    }
    /* freed by their owners' shutdowns: rd__a1x_hw_shutdown (sprite_a1x_ps),
       rd__a1x_form_shutdown (the forms), rd_aa0_rows.c modulesFree (the
       columns), each both builds */
    for (int f = RD_A1XF_GENERAL; f < RD_A1XF_COUNT; f++) {
        const int fs = kForm[f].fs;
        if (!g_rd.fs[fs].id || g_rd.fsNoDual[fs].id || !ico_find_shader(kForm[f].nodual)) {
            continue;
        }
        g_rd.fsNoDual[fs] = rd__make_shader(kForm[f].nodual);
        if (!g_rd.fsNoDual[fs].id) {
            continue;
        }
        n++;
        if (made && at < size) {
            const int w = snprintf(made + at, size - at, "%s%s", at ? ", " : "", kForm[f].nodual);
            at += w > 0 ? (size_t)w : 0u;
        }
    }
    return n;
}

const char *rd__a1x_form_name(uint32_t fs)
{
    for (int f = RD_A1XF_LOADS; f < RD_A1XF_COUNT; f++) {
        if ((uint32_t)kForm[f].fs == fs) {
            return kForm[f].name;
        }
    }
    return NULL;
}

RdFsId rd__a1x_form_fs(int form)
{
    return form > RD_A1XF_GENERAL && form < RD_A1XF_COUNT ? kForm[form].fs : RD_FS_SPRITE_A1X;
}

int rd__a1x_form_fixed_of(uint32_t steps)
{
    for (int f = RD_A1XF_FIX240; f <= RD_A1XF_FIX380; f++) {
        if (kForm[f].steps == steps) {
            return f;
        }
    }
    return 0;
}

void rd__a1x_form_force(int form)
{
    s_fm.force = form < 0 || form >= RD_A1XF_COUNT ? -1 : form;
}

int rd__a1x_form_forced(void)
{
    return s_fm.force;
}

int rd__a1x_form_current(void)
{
    return s_fm.cur;
}

int rd__a1x_form_note(const RdTargetRec *tc, uint32_t tfmt, const struct IcoDrawCB *cb)
{
    s_fm.cur = RD_A1XF_GENERAL;
    const uint32_t need = (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_ABOVE1X |
                          (uint32_t)ICO_DF_TEXA_CLAMP_S | (uint32_t)ICO_DF_TEXA_CLAMP_T;
    if (!cb || !tc || tfmt != 0u || (cb->mode[0] & need) != need ||
        (cb->mode[0] & RD_A1X_HW_HELD) != 0u || (cb->mode[1] >> 8) != 0u || !rd__a1x_hw_on() ||
        tc != rd__target_rec(rd_target(RD_TARGET_AA0).id)) {
        return s_fm.cur;
    }
    const uint32_t steps = (uint32_t)cb->scale[3];
    if ((steps >> 12) <= 64u || (steps & 4095u) <= 64u) {
        return s_fm.cur; /* not the box on both axes */
    }
    const int fixed = rd__a1x_form_fixed_of(steps);
    /* this command's rows drawn before its pass (rd_aa0_rows.c): the
       column over them, for these words */
    const int rows = rd__aa0_rows_take(cb, steps);
    int f = RD_A1XF_GENERAL;
    if (s_fm.force >= 0) {
        f = s_fm.force >= RD_A1XF_FIX240 && s_fm.force <= RD_A1XF_OWN_LAST ? fixed : s_fm.force;
    } else if (rows) {
        f = rows;
    } else if (fixed && rd__aa0_fixed_on()) {
        f = fixed;
    } else if (rd__aa0_quads_on()) {
        f = RD_A1XF_QUADS;
    } else if (rd__a1x_form_on()) {
        f = (cb->mode[0] & ICO_DF_A1X_PAIRS) != 0u ? RD_A1XF_PAIRS : RD_A1XF_LOADS;
    }
    if (!rd__a1x_form_usable(f)) {
        f = RD_A1XF_GENERAL;
    }
    /* their switches' counts and once-lines (and the quads' self-test's
       check that its arm drew them) */
    if (f == RD_A1XF_QUADS) {
        (void)rd__aa0_quads_due(tc, tfmt);
    } else if (f >= RD_A1XF_FIX240) {
        (void)rd__aa0_fixed_due(tc, tfmt);
    }
    s_fm.cur = f;
    __atomic_fetch_add(&s_fmBlock[f], 1u, __ATOMIC_RELAXED);
    s_fmRun[f]++;
    if (f != RD_A1XF_GENERAL && !s_fm.said[f]) {
        s_fm.said[f] = true;
        rd__log("a1x forms: the softening's SCENE into AA0 (%ux%u, steps %ux%u) drawn by %s, "
                "frame %u (reported once a form)",
                tc->tw, tc->th, steps >> 12, steps & 4095u,
                g_rd.noDual ? kForm[f].nodual : kForm[f].name, g_rd.replayCounter);
    }
    return f;
}

void rd__a1x_form_line(void)
{
    uint64_t n[RD_A1XF_COUNT], all = 0;
    for (int f = 0; f < RD_A1XF_COUNT; f++) {
        n[f] = __atomic_exchange_n(&s_fmBlock[f], 0, __ATOMIC_RELAXED);
        all += n[f];
    }
    if (all == 0 || all == n[RD_A1XF_GENERAL]) {
        return;
    }
    fprintf(stderr,
            "window: a1x forms: %llu of the softening's SCENE into AA0: %llu by the loads entry, "
            "%llu by the pairs entry, %llu by the quads entry, %llu by the fixed taps "
            "(240x206 %llu, 239x180 %llu, 380x161 %llu), %llu by sprite_a1x_ps, %llu by the "
            "column over its rows\n",
            (unsigned long long)all, (unsigned long long)n[RD_A1XF_LOADS],
            (unsigned long long)n[RD_A1XF_PAIRS], (unsigned long long)n[RD_A1XF_QUADS],
            (unsigned long long)(n[RD_A1XF_FIX240] + n[RD_A1XF_FIX239] + n[RD_A1XF_FIX380]),
            (unsigned long long)n[RD_A1XF_FIX240], (unsigned long long)n[RD_A1XF_FIX239],
            (unsigned long long)n[RD_A1XF_FIX380], (unsigned long long)n[RD_A1XF_GENERAL],
            (unsigned long long)(n[RD_A1XF_COL8] + n[RD_A1XF_COL13]));
}

int rd__a1x_form_test_state(int form, const char **words)
{
    if (form < 0 || form >= RD_A1XF_COUNT) {
        return -1;
    }
    if (words) {
        *words = s_fm.words[form][0] ? s_fm.words[form] : "not run";
    }
    return s_fm.test[form];
}

/* ------------------------------------------------------------ the self-test
 * A random RGBA8 source at each case's SCENE size drawn into a target at
 * the case's AA0 size (scale 1) with the box on both axes (DrawCB scale.w
 * the steps, as rd_fx_plan.c rd__a1x_sprite_steps gives them), both TEXA
 * clamps, three bands of states, each its passes from the screen planner,
 * five arms through the planner key's twins:
 *   0  sprite_a1x_ps, the loads (no DF_A1X_PAIRS)
 *   1  sprite_a1x_ps with DF_A1X_PAIRS
 *   2  the loads entry, as 0 (under ICO_RD_A1X_FORM=sabotage at the next
 *      step down)
 *   3  the pairs entry, as 1
 *   4  the case's fixed-taps entry, as 0 (under ICO_RD_AA0_FIXED=sabotage
 *      another case's entry)
 * Passed: arm 2 and arm 4 arm 0's bytes, arm 3 arm 1's, at every texel.
 * Bands: postAaDownsample's (MODULATE at 128, TCC, PABE); DECAL with TCC;
 * MODULATE with an alpha test GREATER 50 and a TEXA word 0x81.
 * Cases (the Pixel 4 XL's logged steps; each case's steps its source over
 * its target, the UVs over the whole source):
 *   play   3060x1440 into 408x224: 240 x 206 (its play, SCENE at 3.75x3.214)
 *   p3725  3042x1440 into 408x256: 239 x 180 (its 3.725x2.871)
 *   title  3040x1286 into 256x256: 380 x 161 (its title, 5.94x2.51) */
#define FM_BANDS 3u
#define FM_ARMS 5

typedef struct FmCase {
    const char *name;
    uint32_t w, h, sw, sh;
    int fixed; /* the case's fixed-taps form */
} FmCase;

static const FmCase kCases[3] = {
    {"play", 408, 224, 3060, 1440, RD_A1XF_FIX240},
    {"p3725", 408, 256, 3042, 1440, RD_A1XF_FIX239},
    {"title", 256, 256, 3040, 1286, RD_A1XF_FIX380},
};

static const struct {
    uint32_t flags, texa, atst, aref;
} kBand[FM_BANDS] = {
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA, 0, 0, 0},
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA | ICO_DF_DECAL, 0, 0, 0},
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA, 0x81, 6u, 50u},
};

static uint8_t fmLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

static int fmPasses(uint32_t b, RdDrawPass out[4])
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

static uint32_t fmSteps(const FmCase *c)
{
    const uint32_t sx = (uint32_t)((32.0 * c->sw) / c->w + 0.5);
    const uint32_t sy = (uint32_t)((32.0 * c->sh) / c->h + 0.5);
    return sx * 4096u + sy;
}

static void fmCb(IcoDrawCB *cb, uint32_t b, const FmCase *c, const RdDrawPass *dp, bool pairs,
                 uint32_t steps)
{
    memset(cb, 0, sizeof(*cb));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = 128u;
    }
    cb->mode[0] = kBand[b].flags | ICO_DF_ABOVE1X | ICO_DF_TEXA_CLAMP_S | ICO_DF_TEXA_CLAMP_T |
                  (pairs ? (uint32_t)ICO_DF_A1X_PAIRS : 0u) | dp->flags;
    cb->mode[1] = kBand[b].texa; /* TEXFMT RGBA32 (0) */
    cb->mode[2] = kBand[b].atst ? (kBand[b].atst | (1u << 8)) : dp->modeZ;
    cb->mode[3] = kBand[b].atst ? kBand[b].aref : dp->aref;
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_FIX);
    cb->blend[1] = dp->fix;
    cb->blend[2] = 1u;
    cb->tex[0] = (float)c->sw;
    cb->tex[1] = (float)c->sh;
    cb->tex[2] = 1.0f / (float)c->sw;
    cb->tex[3] = 1.0f / (float)c->sh;
    cb->scale[0] = 1.0f;
    cb->scale[1] = 1.0f;
    cb->scale[3] = (float)steps;
}

static void fmVerts(const FmCase *c, IcoSpriteVertex v[6])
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

typedef struct FmResult {
    const char *why; /* not run */
    int bad[FM_ARMS];
    uint8_t got[FM_ARMS][4], want[FM_ARMS][4];
    uint64_t texels;
} FmResult;

/* each arm's form (0 sprite_a1x_ps), its pairs word, its reference arm */
static int armForm(int k, const FmCase *c, bool fixedSabotage)
{
    static const int kForms[FM_ARMS] = {RD_A1XF_GENERAL, RD_A1XF_GENERAL, RD_A1XF_LOADS,
                                        RD_A1XF_PAIRS, 0};
    if (k < 4) {
        return kForms[k];
    }
    if (!fixedSabotage) {
        return c->fixed;
    }
    return c->fixed == RD_A1XF_FIX240 ? RD_A1XF_FIX239 : RD_A1XF_FIX240;
}

static bool fmRun(const FmCase *c, bool formSabotage, bool fixedSabotage, FmResult *res)
{
    static const bool kPairs[FM_ARMS] = {false, true, false, true, false};
    static const int kRef[FM_ARMS] = {-1, -1, 0, 1, 0};
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (c->w * 4u + a - 1u) / a * a, sPitch = (c->sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * c->h, sBytes = (uint64_t)sPitch * c->sh;
    RhiTexture src = rhi_create_texture(
        &(RhiTextureDesc){c->sw, c->sh, 1, fmt, usage, "rd a1x forms test source", 0});
    RhiTexture dst[FM_ARMS];
    uint8_t *back[FM_ARMS];
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    bool mem = src.id != 0;
    for (int k = 0; k < FM_ARMS; k++) {
        dst[k] = rhi_create_texture(
            &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd a1x forms test", 0});
        back[k] = (uint8_t *)malloc(backSize);
        mem = mem && dst[k].id && back[k];
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd a1x forms test"});
    RhiBuffer vb = rhi_create_buffer(&(RhiBufferDesc){6u * sizeof(IcoSpriteVertex), RHI_BUF_VERTEX,
                                                      RHI_MEM_UPLOAD, "rd a1x forms corners"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    IcoSpriteVertex *vm = vb.id ? (IcoSpriteVertex *)rhi_map_buffer(vb) : NULL;
    res->why = NULL;
    for (int k = 0; k < FM_ARMS; k++) {
        res->bad[k] = -1;
    }
    RdDrawPass dp[FM_BANDS][4];
    int np[FM_BANDS];
    if (!mem || !m || !vm) {
        res->why = "no memory for its textures";
    }
    for (uint32_t b = 0; !res->why && b < FM_BANDS; b++) {
        np[b] = fmPasses(b, dp[b]);
        if (np[b] <= 0) {
            res->why = "the screen planner gave no pass";
        }
        for (int j = 0; !res->why && j < np[b]; j++) {
            if (!rd__a1x_hw_key_ok(&dp[b][j].key)) {
                res->why = "the planner's key not of sprite_a1x_ps's form";
            }
        }
    }
    const uint32_t steps = fmSteps(c);
    if (!res->why && kForm[c->fixed].steps != steps) {
        res->why = "the case's steps are not its entry's";
    }
    if (!res->why) {
        fmVerts(c, vm);
        rhi_unmap_buffer(vb);
        vm = NULL;
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * dPitch + x] = fmLevel(y * c->w * 4u + x, 5u);
            }
        }
        for (uint32_t y = 0; y < c->sh; y++) {
            for (uint32_t x = 0; x < c->sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = fmLevel(y * c->sw * 4u + x, 6u);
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
            RhiState ds[FM_ARMS];
            for (int k = 0; k < FM_ARMS; k++) {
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
            for (int k = 0; !res->why && k < FM_ARMS; k++) {
                const int form = armForm(k, c, fixedSabotage);
                if (form != RD_A1XF_GENERAL && !moduleOf(form).id) {
                    res->why = "an entry's module missing";
                    break;
                }
                /* the loads entry's sabotage: its arm at the next step down */
                const uint32_t armSteps = k == 2 && formSabotage ? steps - 1u : steps;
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
                for (uint32_t b = 0; !res->why && b < FM_BANDS; b++) {
                    const uint32_t y0 = c->h * b / FM_BANDS, y1 = c->h * (b + 1u) / FM_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    for (int j = 0; j < np[b] && !res->why; j++) {
                        IcoDrawCB cb;
                        fmCb(&cb, b, c, &dp[b][j], kPairs[k], armSteps);
                        const RdPipeKeyInt tw =
                            rd__a1x_hw_twin_fs(&dp[b][j].key, rd__a1x_form_fs(form));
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
        uint32_t rp[FM_ARMS] = {0};
        for (int k = 0; k < FM_ARMS && !res->why; k++) {
            if (!rhi_readback_texture(dst[k], RHI_ASPECT_COLOR, back[k], backSize, &rp[k]) ||
                rp[k] < c->w * 4u || (size_t)rp[k] * c->h > backSize) {
                res->why = "its readback failed";
            }
        }
        for (int k = 2; !res->why && k < FM_ARMS; k++) {
            const int r = kRef[k];
            for (uint32_t i = 0; i < c->w * c->h; i++) {
                const uint32_t x = i % c->w, y = i / c->w;
                const uint8_t *pr = back[r] + (size_t)y * rp[r] + x * 4u;
                const uint8_t *pk = back[k] + (size_t)y * rp[k] + x * 4u;
                if (memcmp(pr, pk, 4) != 0) {
                    res->bad[k] = (int)i;
                    memcpy(res->got[k], pk, 4);
                    memcpy(res->want[k], pr, 4);
                    break;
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
    for (int k = 0; k < FM_ARMS; k++) {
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

static bool fmRefetch(const bool ok[RD_A1XF_COUNT], char why[RD_A1XF_COUNT][200], bool sab);

static void fmSet(int form, int test, const char *words)
{
    s_fm.test[form] = test;
    snprintf(s_fm.words[form], sizeof(s_fm.words[form]), "%s", words);
}

bool rd__a1x_form_selftest(void)
{
    if (s_fm.ran) {
        return rd__a1x_form_on();
    }
    if (!g_rd.inited || !g_rd.hasDevice || !wantedHere()) {
        return true; /* not asked here: nothing to check */
    }
    s_fm.ran = true;
    const bool formSab = rd__a1x_form_env() == 2, fixedSab = rd__aa0_fixed_env() == 2;
    if (!rd__a1x_hw_on()) {
        for (int f = RD_A1XF_LOADS; f <= RD_A1XF_OWN_LAST; f++) {
            fmSet(f, 0, "not run: sprite_a1x_ps does not draw the decimation");
        }
    } else {
        bool ok[RD_A1XF_COUNT];
        for (int f = 0; f < RD_A1XF_COUNT; f++) {
            ok[f] = true;
        }
        uint64_t texels = 0;
        char why[RD_A1XF_COUNT][200];
        memset(why, 0, sizeof(why));
        for (uint32_t i = 0; i < 3u; i++) {
            const FmCase *c = &kCases[i];
            FmResult res;
            memset(&res, 0, sizeof(res));
            if (!fmRun(c, formSab, fixedSab, &res)) {
                for (int f = RD_A1XF_LOADS; f <= RD_A1XF_OWN_LAST; f++) {
                    if (f != RD_A1XF_QUADS && ok[f]) {
                        ok[f] = false;
                        snprintf(why[f], sizeof(why[f]), "not run: %s, case %s", res.why, c->name);
                    }
                }
                continue;
            }
            texels += res.texels;
            for (int k = 2; k < FM_ARMS; k++) {
                const int f = k == 2 ? RD_A1XF_LOADS : k == 3 ? RD_A1XF_PAIRS : c->fixed;
                if (res.bad[k] >= 0 && ok[f]) {
                    ok[f] = false;
                    snprintf(why[f], sizeof(why[f]),
                             "failed at texel %d (%u, %u) of case %s %ux%u: %02X%02X%02X%02X "
                             "for %02X%02X%02X%02X",
                             res.bad[k], (uint32_t)res.bad[k] % c->w, (uint32_t)res.bad[k] / c->w,
                             c->name, c->w, c->h, res.got[k][0], res.got[k][1], res.got[k][2],
                             res.got[k][3], res.want[k][0], res.want[k][1], res.want[k][2],
                             res.want[k][3]);
                }
            }
            if (i == 2u && fmRefetch(ok, why, formSab || fixedSab)) {
                for (int f = 0; f < RD_A1XF_COUNT; f++) {
                    ok[f] = true;
                }
                memset(why, 0, sizeof(why));
                texels = 0;
                i = UINT32_MAX; /* every case again from the first (the loop's ++) */
            }
        }
        for (int f = RD_A1XF_LOADS; f <= RD_A1XF_OWN_LAST; f++) {
            if (f == RD_A1XF_QUADS) {
                continue; /* the quads: rd_aa0_quads.c's own gate */
            }
            char words[200] = "";
            if (ok[f] && f >= RD_A1XF_FIX240) {
                snprintf(words, sizeof(words),
                         "passed: the same bytes as sprite_a1x_ps's loads at its steps, three "
                         "forms%s",
                         s_fm.refetched ? ", the texts' constant-offset fetches as texelFetch at "
                                          "P + offset"
                                        : "");
            } else if (ok[f]) {
                snprintf(words, sizeof(words),
                         "passed: %llu texels the same as sprite_a1x_ps's at steps 240x206, "
                         "239x180 and 380x161, three forms each",
                         (unsigned long long)texels);
            }
            fmSet(f, ok[f] ? 1 : 0, ok[f] ? words : why[f]);
        }
    }
    rd__log("a1x forms: self-test: the loads entry %s; the pairs entry %s; the fixed taps at "
            "240x206 %s, at 239x180 %s, at 380x161 %s",
            s_fm.words[RD_A1XF_LOADS], s_fm.words[RD_A1XF_PAIRS], s_fm.words[RD_A1XF_FIX240],
            s_fm.words[RD_A1XF_FIX239], s_fm.words[RD_A1XF_FIX380]);
    if (rd__a1x_form_asked()) {
        rd__log("a1x forms: %s (self-test of the loads and pairs entries %s)",
                rd__a1x_form_on() ? "on" : "off for the run",
                rd__a1x_form_on() ? "passed" : "failed or not run");
    }
    return rd__a1x_form_on();
}

/* The texts as written failed on OpenGL ES at a texel: each entry of its
 * own that failed so (the loads, the pairs, the fixed taps) made again
 * with its constant-offset fetches written as texelFetch(P + offset)
 * (rd__refetch_module, the same value by the GLSL ES specification; crack
 * straight's retry, rd_crack_straight.c csRefetch), once; true when the
 * self-test is to run again.  Decided by this self-test on the device;
 * logged with the first failures. */
static bool fmRefetch(const bool ok[RD_A1XF_COUNT], char why[RD_A1XF_COUNT][200], bool sab)
{
    if (rhi_backend() != RHI_BACKEND_OPENGL_ES || s_fm.refetched || sab) {
        return false;
    }
    const bool dual = rhi_limits()->dualSourceBlend;
    bool any = false, made = true;
    for (int f = RD_A1XF_LOADS; f <= RD_A1XF_OWN_LAST; f++) {
        if (f == RD_A1XF_QUADS || ok[f] || strncmp(why[f], "failed", 6) != 0) {
            continue; /* the quads: rd_aa0_quads.c's own gate; "not run": no texel */
        }
        any = true;
        RhiShader *slot = dual ? &g_rd.fs[kForm[f].fs] : &g_rd.fsNoDual[kForm[f].fs];
        const bool m =
            rd__refetch_module(dual ? kForm[f].name : kForm[f].nodual, slot, (uint8_t)kForm[f].fs);
        made = made && m;
        rd__log("a1x forms: the self-test of %s with the text as written %s; %s",
                dual ? kForm[f].name : kForm[f].nodual, why[f],
                m ? "made again with its constant-offset fetches as texelFetch at P + offset (the "
                    "same value)"
                  : "the module with the fetch rewrite not made");
    }
    if (!any) {
        return false;
    }
    s_fm.refetched = made;
    rd__log("a1x forms: %s", made ? "the self-test run again" : "not run again");
    return made;
}
