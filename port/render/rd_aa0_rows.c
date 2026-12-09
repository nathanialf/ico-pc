/* rd_aa0_rows.c: the softening's SCENE into AA0 by the area box in two
 * steps (rd_aa0_rows.h says what, why and why exact). */
#include "rd_aa0_rows.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_a1x_form.h"       /* the column's forms, the forms' force */
#include "rd_a1x_hw.h"         /* the twin, rd__a1x_hw_on */
#include "rd_crack_straight.h" /* rd__refetch_module: the retry with the fetch rewrite */
#include "rd_jitter.h"         /* rd__frame_jitter_of */
#include "rd_post_cost.h"
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_A0R_WHY_COUNT] = {
    "in two passes",
    "off",
    "another form asked (the bench), sprite_a1x_ps off or one tap",
    "not the decimation's state",
    "steps no window holds",
    "a column's sample point near a rounding edge, out of range, or not a sprite",
    "its rows' pipeline missing",
    "no memory for ROWS or its group",
    "its rows drawn, but the draw's words not the fit's",
};

const char *rd__aa0_rows_why_text(int why)
{
    return why >= 0 && why < RD_A0R_WHY_COUNT ? kWhy[why] : "?";
}

/* the entries: the rows' two windows, the column's two */
static const struct {
    const char *name, *nodual;
    RdFsId fs;
} kEntry[4] = {
    {"aa0_rows9_ps", NULL, RD_FS_AA0_ROWS9},
    {"aa0_rows13_ps", NULL, RD_FS_AA0_ROWS13},
    {"aa0_col8_ps", "aa0_col8_ps_nodual", RD_FS_AA0_COL8},
    {"aa0_col13_ps", "aa0_col13_ps_nodual", RD_FS_AA0_COL13},
};

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    int force; /* -1 none */
    int test;  /* -1 not run, 0 failed or not run with a reason, 1 passed */
    char words[240];
    RhiTexture tex; /* ROWS */
    RhiState state;
    uint32_t w, h;

    /* the command whose rows were drawn, for its DrawCB (rd__aa0_rows_take) */
    struct {
        bool live, taken;
        uint32_t replay, ord, steps;
        float texz, scalez;
        int form;
    } armed;

    uint64_t two, one, why[RD_A0R_WHY_COUNT];
    bool said[RD_A0R_WHY_COUNT], saidTwo;
    bool refetched; /* the modules made again with the fetch rewrite (arRefetch) */
} s_ar = {.env = -2, .asked = -1, .force = -1, .test = -1};

static struct {
    uint64_t two, one, why[RD_A0R_WHY_COUNT];
} s_blk;

/* ----------------------------------------------------------------- pure */

int32_t rd__aa0_rows_c16(int32_t a, int32_t b, int32_t c)
{
    const int64_t v = (int64_t)a + (int64_t)b * (int64_t)c;
    /* the shader's arithmetic shift: a floor */
    return (int32_t)(v >= 0 ? v >> RD_AA0_ROWS_SHIFT
                            : -((-v + ((1 << RD_AA0_ROWS_SHIFT) - 1)) >> RD_AA0_ROWS_SHIFT));
}

bool rd__aa0_rows_windows(uint32_t steps, int *wx, int *wy)
{
    const uint32_t sx = steps >> 12, sy = steps & 4095u;
    /* a box of S 32nds touches at most floor((S + 30) / 32) + 1 texels:
       W taps hold S <= 32 W - 31 */
    if (sx <= 64u || sy <= 64u || sx > 32u * 13u - 31u || sy > 32u * 13u - 31u) {
        return false;
    }
    *wx = sx <= 32u * 9u - 31u ? 9 : 13;
    *wy = sy <= 32u * 8u - 31u ? 8 : 13;
    return true;
}

int rd__aa0_rows_fit(const RdAa0RowsMap *m, RdAa0RowsFit *out)
{
    memset(out, 0, sizeof(*out));
    out->margin = 1.0;
    out->at = -1;
    if (!m || !(m->xr > m->xl) || !m->srcW || !m->dstW || !isfinite(m->ul) || !isfinite(m->ur)) {
        return RD_A0R_WHY_MAP;
    }
    /* the reference's argument at column c: 16 W (uv(c)) + 0.5, uv the
       interpolated U (linear in x: no Q) through gs_uv_norm */
    const double k = 16.0 * (double)m->srcW;
    const double du = (m->ur - m->ul) / (m->xr - m->xl);
    const double alpha = du * (double)m->texz * k;
    const double beta = (m->ul - m->xl * du) * (double)m->texz * k - (double)m->scalez * k;
    const double one = (double)(1 << RD_AA0_ROWS_SHIFT);
    const double fa = floor((beta + 0.5) * one + 0.5), fb = floor(alpha * one + 0.5);
    if (!(fabs(fa) < 2147483647.0) || !(fabs(fb) < 2147483647.0)) {
        return RD_A0R_WHY_MAP;
    }
    out->a = (int32_t)fa;
    out->b = (int32_t)fb;
    /* the shader's int32 product never wraps, at every column of ROWS */
    for (uint32_t c = 0; c < m->dstW; c++) {
        const int64_t v = (int64_t)out->a + (int64_t)out->b * (int64_t)c;
        if (v > 2147483647ll || v < -2147483647ll) {
            out->at = (int32_t)c;
            return RD_A0R_WHY_MAP;
        }
    }
    /* every column the sprite can cover: the fit's c16 the reference's,
       its argument the margin from an edge */
    const double c0 = floor(m->xl) < 0.0 ? 0.0 : floor(m->xl);
    const double c1 = ceil(m->xr) > (double)(m->dstW - 1u) ? (double)(m->dstW - 1u) : ceil(m->xr);
    for (int32_t c = (int32_t)c0; (double)c <= c1; c++) {
        const double uv =
            ((m->ul + ((double)c - m->xl) * du) * (double)m->texz - (double)m->scalez);
        const double x = uv * k + 0.5;
        const double f = floor(x), d = x - f;
        const double dist = d < 1.0 - d ? d : 1.0 - d;
        if (dist < out->margin) {
            out->margin = dist;
            out->at = c;
        }
        if (dist < RD_AA0_ROWS_MARGIN || !(fabs(f) < 1073741824.0) ||
            rd__aa0_rows_c16(out->a, out->b, c) != (int32_t)f) {
            out->at = c;
            return RD_A0R_WHY_MAP;
        }
    }
    return RD_A0R_WHY_NONE;
}

/* -------------------------------------------------------------- the switch */

int rd__aa0_rows_env(void)
{
    if (s_ar.env == -2) {
        const char *e = getenv("ICO_RD_AA0_ROWS"); /* the tests' word: no config key */
        s_ar.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                   : strcmp(e, "leak") == 0                       ? 3
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_ar.env < 0) {
            rd__log("aa0 rows: ICO_RD_AA0_ROWS=%s is none of 0, 1, sabotage, leak: unset", e);
        }
    }
    return s_ar.env;
}

bool rd__aa0_rows_asked(void)
{
    if (s_ar.asked < 0) {
        const int e = rd__aa0_rows_env();
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_ar.asked = (e >= 1 || (e < 0 && RD_AA0_ROWS_DEFAULT)) && !lost ? 1 : 0;
        rd__log("aa0 rows: %s (%s): the softening's SCENE into AA0 above 1x in two passes, the "
                "box's rounded rows into ROWS (RGBA16F, AA0's width x SCENE's height, "
                "aa0_rows9_ps or aa0_rows13_ps) then AA0's column of them (aa0_col8_ps or "
                "aa0_col13_ps), held to the same bytes as the box in one pass",
                s_ar.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0                ? "ICO_RD_AA0_ROWS=0"
                : e == 1              ? "ICO_RD_AA0_ROWS=1"
                : e == 2              ? "ICO_RD_AA0_ROWS=sabotage"
                : e == 3              ? "ICO_RD_AA0_ROWS=leak"
                : lost                ? "the loss ladder: a start after a lost one"
                : RD_AA0_ROWS_DEFAULT ? "the build's default, on in a release"
                                      : "the build's default");
    }
    return s_ar.asked != 0;
}

bool rd__aa0_rows_on(void)
{
    if (s_ar.force >= 0) {
        return s_ar.force == 1 && s_ar.test == 1;
    }
    return rd__aa0_rows_asked() && s_ar.test == 1;
}

void rd__aa0_rows_force(int v)
{
    s_ar.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__aa0_rows_forced(void)
{
    return s_ar.force;
}

void rd__aa0_rows_hold_begin(int *was, uint64_t *two)
{
    *was = s_ar.force;
    *two = s_ar.two;
    if (rd__aa0_rows_env() != 3) {
        s_ar.force = 0; /* the tests' leak alone keeps the two steps on here */
    }
}

bool rd__aa0_rows_hold_end(int was, uint64_t two)
{
    s_ar.force = was;
    return s_ar.two != two;
}

int rd__aa0_rows_test_state(const char **words)
{
    if (words) {
        *words = s_ar.words[0] ? s_ar.words : "not run";
    }
    return s_ar.test;
}

const char *rd__aa0_rows_fs_name(uint32_t fs)
{
    for (int i = 0; i < 4; i++) {
        if ((uint32_t)kEntry[i].fs == fs) {
            return kEntry[i].name;
        }
    }
    return NULL;
}

static RhiShader colModule(int i)
{
    return g_rd.noDual ? g_rd.fsNoDual[kEntry[i].fs] : g_rd.fs[kEntry[i].fs];
}

bool rd__aa0_rows_col_ready(int form)
{
    const int i = form == RD_A1XF_COL8 ? 2 : form == RD_A1XF_COL13 ? 3 : -1;
    return i >= 0 && s_ar.test == 1 && colModule(i).id != 0;
}

static void modulesFree(void)
{
    for (int i = 0; i < 4; i++) {
        if (g_rd.hasDevice && g_rd.fs[kEntry[i].fs].id) {
            rhi_destroy_shader(g_rd.fs[kEntry[i].fs]);
        }
        if (g_rd.hasDevice && g_rd.fsNoDual[kEntry[i].fs].id) {
            rhi_destroy_shader(g_rd.fsNoDual[kEntry[i].fs]);
        }
        g_rd.fs[kEntry[i].fs] = (RhiShader){0};
        g_rd.fsNoDual[kEntry[i].fs] = (RhiShader){0};
    }
}

/* made in the self-test alone (nothing before its turn) */
static bool modulesMake(void)
{
    for (int i = 0; i < 4; i++) {
        const bool col = i >= 2;
        const char *n = col && g_rd.noDual ? kEntry[i].nodual : kEntry[i].name;
        if (!ico_find_shader(n)) {
            return false;
        }
        RhiShader *slot =
            col && g_rd.noDual ? &g_rd.fsNoDual[kEntry[i].fs] : &g_rd.fs[kEntry[i].fs];
        if (!slot->id) {
            *slot = rd__make_shader(n);
        }
        if (!slot->id) {
            return false;
        }
    }
    return true;
}

static void texFree(void)
{
    if (s_ar.tex.id && g_rd.hasDevice) {
        rhi_destroy_texture(s_ar.tex);
    }
    s_ar.tex = (RhiTexture){0};
    s_ar.state = RHI_STATE_UNDEFINED;
    s_ar.w = s_ar.h = 0;
}

void rd__aa0_rows_init(void)
{
    texFree();
    modulesFree();
    s_ar.test = -1;
    s_ar.words[0] = '\0';
    s_ar.two = s_ar.one = 0;
    memset(s_ar.why, 0, sizeof(s_ar.why));
    memset(s_ar.said, 0, sizeof(s_ar.said));
    s_ar.saidTwo = false;
    s_ar.refetched = false;
    memset(&s_ar.armed, 0, sizeof(s_ar.armed));
    memset(&s_blk, 0, sizeof(s_blk));
}

void rd__aa0_rows_shutdown(void)
{
    if (g_rd.hasDevice && s_ar.tex.id) {
        rhi_wait_idle();
    }
    texFree();
    modulesFree();
}

static void kept(int why)
{
    s_ar.one++;
    s_ar.why[why]++;
    __atomic_fetch_add(&s_blk.one, 1u, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_blk.why[why], 1u, __ATOMIC_RELAXED);
    if (why != RD_A0R_WHY_OFF && !s_ar.said[why]) {
        s_ar.said[why] = true;
        rd__log("aa0 rows: the softening's SCENE into AA0 drawn in one pass: %s, frame %u "
                "(reported once for this reason)",
                kWhy[why], g_rd.replayCounter);
    }
}

/* ROWS at w x h */
static bool ensure(uint32_t w, uint32_t h)
{
    if (s_ar.tex.id && s_ar.w == w && s_ar.h == h) {
        return true;
    }
    texFree();
    s_ar.tex = rhi_create_texture(&(RhiTextureDesc){
        w, h, 1, RHI_FMT_RGBA16F, RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED, "rd aa0 ROWS", 0});
    if (!s_ar.tex.id) {
        return false;
    }
    s_ar.w = w;
    s_ar.h = h;
    rd__log("aa0 rows: ROWS %ux%u made (RGBA16F, %.1f MB)", w, h,
            (double)w * (double)h * 8.0 / (1024.0 * 1024.0));
    return true;
}

/* t1 (the nearest sampler; the entries Load) and t2 */
static RhiBindGroup group(RhiTexture t1, RhiTexture t2)
{
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = t1;
    b[0].aspect = RHI_ASPECT_COLOR;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = t2;
    b[2].aspect = RHI_ASPECT_COLOR;
    return rd__replay_bind_group(g_rd.layoutTex, b, 3);
}

/* the sprite's x ends and their U from its expanded vertices: two x values,
   one U each */
static bool spriteEnds(const IcoSpriteVertex *v, uint32_t n, double ox, RdAa0RowsMap *m)
{
    if (n < 3) {
        return false;
    }
    uint16_t lo = v[0].x, hi = v[0].x;
    for (uint32_t i = 1; i < n; i++) {
        lo = v[i].x < lo ? v[i].x : lo;
        hi = v[i].x > hi ? v[i].x : hi;
    }
    float ul = 0.0f, ur = 0.0f;
    bool hasL = false, hasR = false;
    for (uint32_t i = 0; i < n; i++) {
        float *u = v[i].x == lo ? &ul : v[i].x == hi ? &ur : NULL;
        bool *has = v[i].x == lo ? &hasL : &hasR;
        if (!u || (*has && *u != v[i].u)) {
            return false;
        }
        *u = v[i].u;
        *has = true;
    }
    m->xl = (double)lo / 16.0 - ox;
    m->xr = (double)hi / 16.0 - ox;
    m->ul = ul;
    m->ur = ur;
    return hasL && hasR && hi > lo;
}

/* pass A: ROWS from src by the rows' entry, recorded on cl (no pass open) */
static void drawRows(RhiCommandList cl, RhiPipeline p, const RdPipeKeyInt *k, RhiTexture src,
                     RhiTexture rows, RhiState *rowsState, uint32_t w, uint32_t h,
                     const RdAa0RowsFit *fit, uint32_t sx, RdUniform frame, bool replay)
{
    rd__transition(cl, rows, rowsState, RHI_STATE_RENDER_TARGET);
    RhiRenderPassDesc pd;
    memset(&pd, 0, sizeof(pd));
    pd.color[0].texture = rows;
    pd.color[0].load = RHI_LOAD_DONT_CARE; /* every texel written */
    pd.color[0].store = RHI_STORE_STORE;
    pd.colorCount = 1;
    pd.width = w;
    pd.height = h;
    rhi_cmd_begin_render_pass(cl, &pd);
    if (replay) {
        rd__replay_viewport(w, h);
    } else {
        const RhiViewport vp = {0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
        rhi_cmd_set_viewport(cl, &vp);
    }
    const RhiRect all = {0, 0, w, h};
    rhi_cmd_set_scissor(cl, &all);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.mode[0] = (uint32_t)fit->a;
    cb.mode[1] = (uint32_t)fit->b;
    cb.mode[2] = sx;
    rd__set_pipeline(cl, p, k);
    rd__bind_uniform(cl, 0, frame);
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(cl, 2, group(src, g_rd.dummy));
    if (replay) {
        rd__replay_draw(cl, 3, 0, 1);
    } else {
        rhi_cmd_draw(cl, 3, 0, 1);
    }
    rhi_cmd_end_render_pass(cl);
    rd__transition(cl, rows, rowsState, RHI_STATE_SHADER_READ);
}

static RdPipeKeyInt rowsKey(int wx)
{
    return rd__post_key(RD_VS_FX_RECT, wx == 9 ? RD_FS_AA0_ROWS9 : RD_FS_AA0_ROWS13,
                        RHI_FMT_RGBA16F);
}

void rd__aa0_rows_before(Replay *r, DrawSetup *ds, const IcoSpriteVertex *v, uint32_t n,
                         uint8_t prim, int aa1)
{
    RdTargetRec *tc = ds ? ds->tc : NULL;
    if (!r || !tc || !g_rd.hasDevice || tc != rd__target_rec(rd_target(RD_TARGET_AA0).id) ||
        !ds->textured || !ds->a1xSteps) {
        return; /* not the decimation above 1x: nothing to say */
    }
    if (s_ar.armed.live && !s_ar.armed.taken) {
        kept(RD_A0R_WHY_NOTE); /* the last one's rows drawn for nothing */
    }
    s_ar.armed.live = false;
    if (!rd__aa0_rows_on()) {
        kept(RD_A0R_WHY_OFF);
        return;
    }
    if (rd__a1x_form_forced() >= 0 || !rd__a1x_hw_on() ||
        rd__post_cost_mode() == RD_PC_SOFT_ONE_TAP) {
        kept(RD_A0R_WHY_FORM);
        return;
    }
    const RdTexRec *t = rd__tex_rec(r->st.tex);
    const RdTargetRec *src = t && t->kind == RD_TEXKIND_TARGET && t->view != RD_VIEW_DEPTH
                                 ? rd__target_rec(t->target)
                                 : NULL;
    if (aa1 || prim != RD_PRIM_SPRITES || !src ||
        src != rd__target_rec(rd_target(RD_TARGET_SCENE).id) || !ds->tex.id || tc->sx != 1.0f ||
        tc->sy != 1.0f || tc->ox != 0.0f || ds->tfmt != 0u || ds->gsLevels || ds->replacement ||
        ds->dateStencil || ds->dateTex.id != g_rd.dummy.id || r->st.ds.test.date != RD_DATE_OFF ||
        r->dateDstNow || r->st.ds.magFilter != RD_FILTER_LINEAR ||
        r->st.ds.minFilter != RD_FILTER_LINEAR || rd__frame_jitter_of(tc) != NULL) {
        kept(RD_A0R_WHY_STATE);
        return;
    }
    int wx = 0, wy = 0;
    if (!rd__aa0_rows_windows(ds->a1xSteps, &wx, &wy)) {
        kept(RD_A0R_WHY_STEPS);
        return;
    }
    /* the reference's DrawCB words (rd_replay.c fillDrawCB): gs_uv_norm's */
    const float texz = ds->texCrop ? ds->texCrop->sx / (float)ds->texCrop->tw
                                   : 1.0f / (float)(ds->tw ? ds->tw : 1u);
    const float scalez = ds->texCrop ? ds->texCrop->ox / (float)ds->texCrop->tw : 0.0f;
    RdAa0RowsMap m;
    memset(&m, 0, sizeof(m));
    m.texz = texz;
    m.scalez = scalez;
    m.srcW = src->tw;
    m.dstW = tc->tw;
    RdAa0RowsFit fit;
    if (!spriteEnds(v, n, 2048.0 - (double)(r->st.gsW >> 1), &m) ||
        rd__aa0_rows_fit(&m, &fit) != RD_A0R_WHY_NONE) {
        kept(RD_A0R_WHY_MAP);
        return;
    }
    const RdPipeKeyInt k = rowsKey(wx);
    const RhiPipeline p = rd__get_pipeline(&k);
    if (!p.id) {
        if (!rd__pipeline_gathering()) {
            kept(RD_A0R_WHY_PIPE);
        }
        return;
    }
    /* ROWS: AA0's columns, SCENE's rows */
    rd__replay_end_pass(r); /* the pass before (ended for SCENE's read already) */
    if (!ensure(tc->tw, src->th)) {
        kept(RD_A0R_WHY_MEMORY);
        return;
    }
    RhiCommandList cl = rd__replay_cl();
    rd__perf_pass(cl, RD_PERF_PASS_RENDER, rd_target(RD_TARGET_AA0).id, s_ar.w, s_ar.h,
                  r->perfPost);
    rhi_cmd_checkpoint(cl, rd__replay_pass_push(RD_PASSK_PASS, rd_target(RD_TARGET_AA0).id, s_ar.w,
                                                s_ar.h, 0, 0, 0, 0, r->perfPost));
    const RdUniform frame =
        rd__frame_group_ex(s_ar.w, s_ar.h, 0.0f, 0.0f, 1.0f / 16777216.0f, 1.0f, 1.0f, 1.0f);
    drawRows(cl, p, &k, ds->tex, s_ar.tex, &s_ar.state, s_ar.w, s_ar.h, &fit, ds->a1xSteps >> 12,
             frame, true);
    rd__stats_here()->draws++;
    ds->dateTex = s_ar.tex; /* t2 of the draw's group: the column reads it */
    s_ar.armed.live = true;
    s_ar.armed.taken = false;
    s_ar.armed.replay = g_rd.replayCounter;
    s_ar.armed.ord = g_rdStoreOrd;
    s_ar.armed.steps = ds->a1xSteps;
    s_ar.armed.texz = texz;
    s_ar.armed.scalez = scalez;
    s_ar.armed.form = wy == 8 ? RD_A1XF_COL8 : RD_A1XF_COL13;
}

int rd__aa0_rows_take(const IcoDrawCB *cb, uint32_t steps)
{
    if (!cb || !s_ar.armed.live || s_ar.armed.replay != g_rd.replayCounter ||
        s_ar.armed.ord != g_rdStoreOrd) {
        return 0;
    }
    if (steps != s_ar.armed.steps || cb->tex[2] != s_ar.armed.texz ||
        cb->scale[2] != s_ar.armed.scalez || !rd__aa0_rows_col_ready(s_ar.armed.form)) {
        return 0; /* counted as drawn for nothing at the next decimation */
    }
    if (!s_ar.armed.taken) {
        /* once a command (its two-pass blend's second pass takes it too) */
        s_ar.armed.taken = true;
        s_ar.two++;
        __atomic_fetch_add(&s_blk.two, 1u, __ATOMIC_RELAXED);
        if (!s_ar.saidTwo) {
            s_ar.saidTwo = true;
            rd__log("aa0 rows: the softening's SCENE into AA0 (%ux%u, steps %ux%u) drawn in two "
                    "passes, ROWS %ux%u by aa0_rows%d_ps then %s, frame %u (reported once)",
                    s_ar.w, (uint32_t)rd__target_rec(rd_target(RD_TARGET_AA0).id)->th, steps >> 12,
                    steps & 4095u, s_ar.w, s_ar.h, (steps >> 12) <= 257u ? 9 : 13,
                    rd__a1x_form_name(rd__a1x_form_fs(s_ar.armed.form)), g_rd.replayCounter);
        }
    }
    return s_ar.armed.form;
}

void rd__aa0_rows_line(void)
{
    const uint64_t two = __atomic_exchange_n(&s_blk.two, 0, __ATOMIC_RELAXED);
    const uint64_t one = __atomic_exchange_n(&s_blk.one, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_A0R_WHY_COUNT];
    for (int i = 0; i < RD_A0R_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (two == 0 && one == w[RD_A0R_WHY_OFF]) {
        return;
    }
    fprintf(stderr,
            "window: aa0 rows: %llu of the softening's SCENE into AA0 in two passes (ROWS %ux%u), "
            "%llu in one (%llu off, %llu another form, %llu another state, %llu steps, %llu the "
            "fit, %llu pipeline, %llu memory, %llu rows drawn for nothing)\n",
            (unsigned long long)two, s_ar.w, s_ar.h, (unsigned long long)one,
            (unsigned long long)w[RD_A0R_WHY_OFF], (unsigned long long)w[RD_A0R_WHY_FORM],
            (unsigned long long)w[RD_A0R_WHY_STATE], (unsigned long long)w[RD_A0R_WHY_STEPS],
            (unsigned long long)w[RD_A0R_WHY_MAP], (unsigned long long)w[RD_A0R_WHY_PIPE],
            (unsigned long long)w[RD_A0R_WHY_MEMORY], (unsigned long long)w[RD_A0R_WHY_NOTE]);
}

void rd__aa0_rows_text(char *out, size_t size)
{
    const char *words = NULL;
    (void)rd__aa0_rows_test_state(&words);
    snprintf(out, size,
             "aa0 rows %s (self-test %s): %llu decimations in two passes, %llu in one (%llu the "
             "fit, %llu rows drawn for nothing)",
             rd__aa0_rows_on() ? "on" : "off", words, (unsigned long long)s_ar.two,
             (unsigned long long)s_ar.one, (unsigned long long)s_ar.why[RD_A0R_WHY_MAP],
             (unsigned long long)s_ar.why[RD_A0R_WHY_NOTE]);
}

void rd__aa0_rows_counts(uint64_t *two, uint64_t *one)
{
    if (two) {
        *two = s_ar.two;
    }
    if (one) {
        *one = s_ar.one;
    }
}

/* ------------------------------------------------------------ the self-test
 * A random RGBA8 source drawn into a target at each case's AA0 size, three
 * bands of states (rd_a1x_form.c's: postAaDownsample's MODULATE with TCC
 * and PABE; DECAL with TCC; an alpha test GREATER 50 with a TEXA word 0x81),
 * through the screen planner's passes, two arms:
 *   0  sprite_a1x_ps (the box by loads, DF_ABOVE1X, both TEXA clamps), its
 *      key's twin, SCENE at t1, the dummy at t2
 *   1  the rows (aa0_rows<WX>_ps, A and B fitted by rd__aa0_rows_fit from the
 *      case's own vertices and words) into ROWS, then the column's twin with
 *      ROWS at t2 (under ICO_RD_AA0_ROWS=sabotage the rows at the next
 *      sample point, A + 2^14)
 * Passed: arm 1 arm 0's bytes at every texel.  Cases (the sprite postAaDownsample
 * draws: from -0.25 to the width less 0.25 GS pixels, U from 0.25 two GS
 * texels a pixel):
 *   p4xl   SCENE 3042 x 1440 (GS 816 x 448 at 3.75 x 3.214, Full pixel's
 *          crop of 9 texels) into 408 x 256: steps 240 x 206, rows 9, column 8
 *   title  3040 x 1440 (GS 512 x 512 at 5.9375 x 2.8125) into 256 x 256:
 *          380 x 180, rows 13, column 8
 *   tall   448 x 308 (GS 128 x 64 at 3.5 x 4.8125) into 64 x 32: 224 x 308,
 *          rows 9, column 13 */
#define AR_BANDS 3u

typedef struct ArCase {
    const char *name;
    uint32_t w, h, sw, sh, gw, gh;
    float sx;  /* the source's texels a GS texel across (the crop's) */
    float cox; /* the crop's left-out texels, 0 none */
} ArCase;

static const ArCase kCases[3] = {
    {"p4xl", 408, 256, 3042, 1440, 816, 448, 3.75f, 9.0f},
    {"title", 256, 256, 3040, 1440, 512, 512, 0.0f, 0.0f},
    {"tall", 64, 32, 448, 308, 128, 64, 0.0f, 0.0f},
};

static const struct {
    uint32_t flags, texa, atst, aref;
} kBand[AR_BANDS] = {
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA, 0, 0, 0},
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA | ICO_DF_DECAL, 0, 0, 0},
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA, 0x81, 6u, 50u},
};

static uint8_t arLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

static int arPasses(uint32_t b, RdDrawPass out[4])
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

static float arTexz(const ArCase *c)
{
    return c->sx > 0.0f ? c->sx / (float)c->sw : 1.0f / (float)c->gw;
}

static float arScalez(const ArCase *c)
{
    return c->sx > 0.0f ? c->cox / (float)c->sw : 0.0f;
}

static uint32_t arSteps(const ArCase *c)
{
    const double kx = c->sx > 0.0f ? (double)c->sx : (double)c->sw / (double)c->gw;
    const double ky = (double)c->sh / (double)c->gh;
    const uint32_t sx = (uint32_t)(32.0 * 2.0 * kx + 0.5);
    const uint32_t sy = (uint32_t)(32.0 * 2.0 * ky + 0.5);
    return sx * 4096u + sy;
}

static void arCb(IcoDrawCB *cb, uint32_t b, const ArCase *c, const RdDrawPass *dp)
{
    memset(cb, 0, sizeof(*cb));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = 128u;
    }
    cb->mode[0] =
        kBand[b].flags | ICO_DF_ABOVE1X | ICO_DF_TEXA_CLAMP_S | ICO_DF_TEXA_CLAMP_T | dp->flags;
    cb->mode[1] = kBand[b].texa; /* TEXFMT RGBA32 (0) */
    cb->mode[2] = kBand[b].atst ? (kBand[b].atst | (1u << 8)) : dp->modeZ;
    cb->mode[3] = kBand[b].atst ? kBand[b].aref : dp->aref;
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_FIX);
    cb->blend[1] = dp->fix;
    cb->blend[2] = 1u;
    cb->tex[0] = (float)c->gw;
    cb->tex[1] = (float)c->gh;
    cb->tex[2] = arTexz(c);
    cb->tex[3] = 1.0f / (float)c->gh;
    cb->scale[0] = 1.0f;
    cb->scale[1] = 1.0f;
    cb->scale[2] = arScalez(c);
    cb->scale[3] = (float)arSteps(c);
}

/* postAaDownsample's sprite at the case's size: x from -0.25, U from 0.25
   two GS texels a pixel (rd_post.c makeSprite's -4 and 4) */
static void arVerts(const ArCase *c, IcoSpriteVertex v[6])
{
    const uint32_t ox = 2048u - (c->w >> 1), oy = 2048u - (c->h >> 1);
    const uint16_t x0 = (uint16_t)(16u * ox - 4u), y0 = (uint16_t)(16u * oy - 4u);
    const uint16_t x1 = (uint16_t)(x0 + 16u * c->w), y1 = (uint16_t)(y0 + 16u * c->h);
    const float u0 = 0.25f, v0 = 0.25f;
    const float u1 = 0.25f + 2.0f * (float)c->w, v1 = 0.25f + 2.0f * (float)c->h;
    const uint16_t px[6] = {x0, x1, x0, x1, x1, x0};
    const uint16_t py[6] = {y0, y0, y1, y0, y1, y1};
    const float pu[6] = {u0, u1, u0, u1, u1, u0};
    const float pv[6] = {v0, v0, v1, v0, v1, v1};
    for (int i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = px[i];
        v[i].y = py[i];
        memset(v[i].rgba, 128, 4);
        v[i].u = pu[i];
        v[i].v = pv[i];
    }
}

typedef struct ArResult {
    const char *why;
    int bad;
    uint8_t got[4], want[4];
    uint64_t texels;
} ArResult;

static bool arRun(const ArCase *c, bool sabotage, ArResult *res)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t al = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (c->w * 4u + al - 1u) / al * al;
    const uint32_t sPitch = (c->sw * 4u + al - 1u) / al * al;
    const uint64_t dBytes = (uint64_t)dPitch * c->h, sBytes = (uint64_t)sPitch * c->sh;
    RhiTexture src = rhi_create_texture(
        &(RhiTextureDesc){c->sw, c->sh, 1, fmt, usage, "rd aa0 rows test source", 0});
    RhiTexture rows = rhi_create_texture(&(RhiTextureDesc){c->w, c->sh, 1, RHI_FMT_RGBA16F,
                                                           RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED,
                                                           "rd aa0 rows test ROWS", 0});
    RhiTexture dst[2];
    uint8_t *back[2];
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    bool mem = src.id != 0 && rows.id != 0;
    for (int k = 0; k < 2; k++) {
        dst[k] =
            rhi_create_texture(&(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd aa0 rows test", 0});
        back[k] = (uint8_t *)malloc(backSize);
        mem = mem && dst[k].id && back[k];
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd aa0 rows test"});
    RhiBuffer vb = rhi_create_buffer(&(RhiBufferDesc){6u * sizeof(IcoSpriteVertex), RHI_BUF_VERTEX,
                                                      RHI_MEM_UPLOAD, "rd aa0 rows corners"});
    uint8_t *mp = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    IcoSpriteVertex *vm = vb.id ? (IcoSpriteVertex *)rhi_map_buffer(vb) : NULL;
    res->why = NULL;
    res->bad = -1;
    RdDrawPass dp[AR_BANDS][4];
    int np[AR_BANDS];
    if (!mem || !mp || !vm) {
        res->why = "no memory for its textures";
    }
    for (uint32_t b = 0; !res->why && b < AR_BANDS; b++) {
        np[b] = arPasses(b, dp[b]);
        if (np[b] <= 0) {
            res->why = "the screen planner gave no pass";
        }
        for (int j = 0; !res->why && j < np[b]; j++) {
            if (!rd__a1x_hw_key_ok(&dp[b][j].key)) {
                res->why = "the planner's key not of sprite_a1x_ps's form";
            }
        }
    }
    const uint32_t steps = arSteps(c);
    int wx = 0, wy = 0;
    RdAa0RowsFit fit;
    memset(&fit, 0, sizeof(fit));
    IcoSpriteVertex corners[6];
    arVerts(c, corners);
    if (!res->why && !rd__aa0_rows_windows(steps, &wx, &wy)) {
        res->why = "the case's steps no window's";
    }
    if (!res->why) {
        RdAa0RowsMap m;
        memset(&m, 0, sizeof(m));
        m.texz = arTexz(c);
        m.scalez = arScalez(c);
        m.srcW = c->sw;
        m.dstW = c->w;
        if (!spriteEnds(corners, 6, 2048.0 - (double)(c->w >> 1), &m) ||
            rd__aa0_rows_fit(&m, &fit) != RD_A0R_WHY_NONE) {
            res->why = "the case's fit refused";
        }
    }
    const RdPipeKeyInt kRows = rowsKey(wx);
    const RhiPipeline pRows = res->why ? (RhiPipeline){0} : rd__get_pipeline(&kRows);
    if (!res->why && !pRows.id) {
        res->why = "its rows' pipeline missing";
    }
    if (!res->why) {
        memcpy(vm, corners, sizeof(corners));
        rhi_unmap_buffer(vb);
        vm = NULL;
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                mp[(size_t)y * dPitch + x] = arLevel(y * c->w * 4u + x, 7u);
            }
        }
        for (uint32_t y = 0; y < c->sh; y++) {
            for (uint32_t x = 0; x < c->sw * 4u; x++) {
                mp[dBytes + (size_t)y * sPitch + x] = arLevel(y * c->sw * 4u + x, 8u);
            }
        }
        rhi_unmap_buffer(up);
        mp = NULL;
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            res->why = "no command list";
        } else {
            rd__upload_textures(cl);
            RhiState ss = RHI_STATE_UNDEFINED, rs = RHI_STATE_UNDEFINED;
            RhiState ds[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, dBytes, sPitch, src, 0,
                                           (RhiRect){0, 0, c->sw, c->sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            /* arm 1's rows first (their own pass), A one sample point on
               under the sabotage */
            RdAa0RowsFit use = fit;
            if (sabotage) {
                use.a += 1 << RD_AA0_ROWS_SHIFT;
            }
            const RdUniform rowsFrame =
                rd__frame_group_ex(c->w, c->sh, 0.0f, 0.0f, 1.0f / 16777216.0f, 1.0f, 1.0f, 1.0f);
            drawRows(cl, pRows, &kRows, src, rows, &rs, c->w, c->sh, &use, steps >> 12, rowsFrame,
                     false);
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
            const RhiBindGroup g0 = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
            bd[2].texture = rows;
            const RhiBindGroup g1 = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
            if (!g0.id || !g1.id || !frame.group.id || !rowsFrame.group.id) {
                res->why = "no bind group";
            }
            const RdFsId colFs = wy == 8 ? RD_FS_AA0_COL8 : RD_FS_AA0_COL13;
            for (int k = 0; !res->why && k < 2; k++) {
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
                for (uint32_t b = 0; !res->why && b < AR_BANDS; b++) {
                    const uint32_t y0 = c->h * b / AR_BANDS, y1 = c->h * (b + 1u) / AR_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    for (int j = 0; j < np[b] && !res->why; j++) {
                        IcoDrawCB cb;
                        arCb(&cb, b, c, &dp[b][j]);
                        const RdPipeKeyInt tw =
                            rd__a1x_hw_twin_fs(&dp[b][j].key, k ? colFs : RD_FS_SPRITE_A1X);
                        const RhiPipeline tp = rd__get_pipeline(&tw);
                        if (!tp.id) {
                            res->why = "its pipelines missing";
                            break;
                        }
                        rd__set_pipeline(cl, tp, &tw);
                        rd__bind_uniform(cl, 0, frame);
                        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                        rhi_cmd_set_bind_group(cl, 2, k ? g1 : g0);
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
        uint32_t rp[2] = {0, 0};
        for (int k = 0; k < 2 && !res->why; k++) {
            if (!rhi_readback_texture(dst[k], RHI_ASPECT_COLOR, back[k], backSize, &rp[k]) ||
                rp[k] < c->w * 4u || (size_t)rp[k] * c->h > backSize) {
                res->why = "its readback failed";
            }
        }
        for (uint32_t i = 0; !res->why && i < c->w * c->h; i++) {
            const uint32_t x = i % c->w, y = i / c->w;
            const uint8_t *pr = back[0] + (size_t)y * rp[0] + x * 4u;
            const uint8_t *pk = back[1] + (size_t)y * rp[1] + x * 4u;
            if (memcmp(pr, pk, 4) != 0) {
                res->bad = (int)i;
                memcpy(res->got, pk, 4);
                memcpy(res->want, pr, 4);
                break;
            }
        }
        if (!res->why) {
            res->texels += (uint64_t)c->w * c->h;
        }
    }
    if (mp) {
        rhi_unmap_buffer(up);
    }
    if (vm) {
        rhi_unmap_buffer(vb);
    }
    rhi_wait_idle();
    if (src.id) {
        rhi_destroy_texture(src);
    }
    if (rows.id) {
        rhi_destroy_texture(rows);
    }
    for (int k = 0; k < 2; k++) {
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

static bool arRefetch(const char *words);

static bool arFail(const char *words)
{
    s_ar.test = 0;
    snprintf(s_ar.words, sizeof(s_ar.words), "%s", words);
    rd__log("aa0 rows: off for the run (self-test %s): the box in one pass", s_ar.words);
    return false;
}

bool rd__aa0_rows_selftest(void)
{
    if (s_ar.test >= 0) {
        return s_ar.test == 1;
    }
    if (!g_rd.inited || !g_rd.hasDevice || !rd__aa0_rows_asked()) {
        return true; /* not asked here: nothing to check */
    }
    if (!(g_rd.noDual ? g_rd.fsNoDual[RD_FS_SPRITE_A1X] : g_rd.fs[RD_FS_SPRITE_A1X]).id) {
        return arFail("not run: no sprite_a1x_ps, its reference");
    }
    if (!modulesMake()) {
        return arFail("not run: its entries are not in this build");
    }
    const bool sabotage = rd__aa0_rows_env() == 2;
    uint64_t texels = 0;
    for (uint32_t i = 0; i < 3u; i++) {
        const ArCase *c = &kCases[i];
        ArResult res;
        memset(&res, 0, sizeof(res));
        char words[240];
        if (!arRun(c, sabotage, &res)) {
            snprintf(words, sizeof(words), "not run: %s, case %s", res.why, c->name);
            return arFail(words);
        }
        if (res.bad >= 0) {
            snprintf(words, sizeof(words),
                     "failed at texel %d (%u, %u) of case %s %ux%u: %02X%02X%02X%02X for "
                     "%02X%02X%02X%02X%s",
                     res.bad, (uint32_t)res.bad % c->w, (uint32_t)res.bad / c->w, c->name, c->w,
                     c->h, res.got[0], res.got[1], res.got[2], res.got[3], res.want[0], res.want[1],
                     res.want[2], res.want[3], sabotage ? " (ICO_RD_AA0_ROWS=sabotage)" : "");
            if (!sabotage && arRefetch(words)) {
                texels = 0;
                i = UINT32_MAX; /* every case again from the first (the loop's ++) */
                continue;
            }
            return arFail(words);
        }
        texels += res.texels;
    }
    s_ar.test = 1;
    snprintf(s_ar.words, sizeof(s_ar.words),
             "passed: %llu texels the same as sprite_a1x_ps's box at steps 240x206, 380x180 and "
             "224x308, three forms each%s",
             (unsigned long long)texels,
             s_ar.refetched ? ", the texts' constant-offset fetches as texelFetch at P + offset"
                            : "");
    rd__log("aa0 rows: %s (self-test %s)", rd__aa0_rows_asked() ? "on" : "off", s_ar.words);
    return true;
}

/* The texts as written failed on OpenGL ES: the four modules (the slots
 * modulesMake filled) made again with their constant-offset fetches
 * written as texelFetch(P + offset) (rd__refetch_module, the same value by
 * the GLSL ES specification; crack straight's retry, rd_crack_straight.c
 * csRefetch), once; true when the self-test is to run again.  Decided by
 * this self-test on the device; logged with the first failure. */
static bool arRefetch(const char *words)
{
    if (rhi_backend() != RHI_BACKEND_OPENGL_ES || s_ar.refetched) {
        return false;
    }
    bool ok = true;
    for (int i = 0; i < 4; i++) {
        const bool col = i >= 2;
        const char *n = col && g_rd.noDual ? kEntry[i].nodual : kEntry[i].name;
        RhiShader *slot =
            col && g_rd.noDual ? &g_rd.fsNoDual[kEntry[i].fs] : &g_rd.fs[kEntry[i].fs];
        ok = rd__refetch_module(n, slot, (uint8_t)kEntry[i].fs) && ok;
    }
    s_ar.refetched = ok;
    rd__log("aa0 rows: the self-test with the texts as written %s; %s", words,
            ok ? "the four modules made again with their constant-offset fetches as texelFetch "
                 "at P + offset (the same value), the self-test run again"
               : "the modules with the fetch rewrite not made: not run again");
    return ok;
}
