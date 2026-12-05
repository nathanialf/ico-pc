/* rd_shadow_cells.c: the shadow composites over their live cells (what,
 * why exact and where: rd_shadow_cells.h). */
#include "rd_shadow_cells.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_lamps.h"           /* rd__lamps_lowres_on */
#include "rd_rc_words.h"        /* RD_RC_DEFAULT_WORDS */
#include "rd_replay.h"          /* ScreenRun, Replay, DrawSetup */
#include "rd_shadow_box.h"      /* rd__shadow_box_composite_sources (the levels to mask) */
#include "rd_shadow_tile.h"     /* the self-test's frame, the mask entry's key */
#include "rd_sprite_straight.h" /* rd__sstr_case */
#include "shaders_gen.h"        /* ico_find_shader (the self-test's cover entry) */

static const char *const kWhy[RD_SCELL_WHY_COUNT] = {
    [RD_SCELL_WHY_NONE] = "over its cells",
    [RD_SCELL_WHY_OFF] = "off",
    [RD_SCELL_WHY_TEST] = "its self-test has not passed",
    [RD_SCELL_WHY_FORM] = "its run not six staged sprite vertices",
    [RD_SCELL_WHY_PIPE] = "the twin's module or pipeline not made",
    [RD_SCELL_WHY_UNMET] = "its command opened no run of its own (drawn split or immediate)",
    [RD_SCELL_WHY_PASSES] = "the two-pass fallback",
    [RD_SCELL_WHY_MSAA] = "the MSAA epoch",
    [RD_SCELL_WHY_CASE] = "not the shadow composites' straight-line case (DATE GT)",
    [RD_SCELL_WHY_SPRITE] = "its vertices not one axis-aligned box with per-corner UV",
    [RD_SCELL_WHY_LEVEL] = "its texture not a shadow level",
    [RD_SCELL_WHY_MASK] = ("its level's mask not made this replay (a pass on its target open at "
                           "the first composite, its texture or pipeline)"),
};

const char *rd__shadow_cells_why_text(int why)
{
    return why >= 0 && why < RD_SCELL_WHY_COUNT ? kWhy[why] : "?";
}

/* ------------------------------------------------------------ the arithmetic */

uint32_t rd_shadow_cells_edge(uint32_t lo, uint32_t hi, uint32_t k, uint32_t n)
{
    return lo + ((hi - lo) * k) / n;
}

float rd_shadow_cells_uv(uint32_t g, uint32_t a, uint32_t b, float ua, float ub)
{
    const float t = ((float)g - (float)a) / ((float)b - (float)a);
    return ua * (1.0f - t) + ub * t;
}

static int clampI(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void rd_shadow_cells_window(float u0, float u1, int m, int size, bool rep, int *w0, int *w1)
{
    const float lo = u0 < u1 ? u0 : u1, hi = u0 < u1 ? u1 : u0;
    const int a = (int)floorf(lo - 0.5f) - m, b = (int)floorf(hi - 0.5f) + 1 + m;
    *w0 = rep ? a : clampI(a, 0, size - 1);
    *w1 = rep ? b : clampI(b, 0, size - 1);
}

int rd_shadow_cells_texel(int i, int size)
{
    const int r = i % size;
    return r < 0 ? r + size : r;
}

bool rd_shadow_cells_live(const uint8_t *alpha, int lw, int lh, uint32_t cols, uint32_t rows,
                          uint32_t cx, uint32_t cy, const uint32_t area[4],
                          const uint32_t sprite[4], const float uv[4], int m, unsigned rep)
{
    const bool rs = (rep & 1u) != 0u, rt = (rep & 2u) != 0u;
    const uint32_t x0 = rd_shadow_cells_edge(area[0], area[2], cx, cols);
    const uint32_t x1 = rd_shadow_cells_edge(area[0], area[2], cx + 1u, cols);
    const uint32_t y0 = rd_shadow_cells_edge(area[1], area[3], cy, rows);
    const uint32_t y1 = rd_shadow_cells_edge(area[1], area[3], cy + 1u, rows);
    int u0, u1, v0, v1;
    rd_shadow_cells_window(rd_shadow_cells_uv(x0, sprite[0], sprite[2], uv[0], uv[2]),
                           rd_shadow_cells_uv(x1, sprite[0], sprite[2], uv[0], uv[2]), m, lw, rs,
                           &u0, &u1);
    rd_shadow_cells_window(rd_shadow_cells_uv(y0, sprite[1], sprite[3], uv[1], uv[3]),
                           rd_shadow_cells_uv(y1, sprite[1], sprite[3], uv[1], uv[3]), m, lh, rt,
                           &v0, &v1);
    if ((rs && u1 - u0 + 1 >= lw) || (rt && v1 - v0 + 1 >= lh)) {
        return true;
    }
    for (int y = v0; y <= v1; y++) {
        for (int x = u0; x <= u1; x++) {
            const int tu = rs ? rd_shadow_cells_texel(x, lw) : x;
            const int tv = rt ? rd_shadow_cells_texel(y, lh) : y;
            if (alpha[(size_t)tv * (size_t)lw + (size_t)tu] != 0u) {
                return true;
            }
        }
    }
    return false;
}

void rd_shadow_cells_mask_shape(uint32_t lw, uint32_t lh, uint32_t cols, uint32_t rows, uint32_t *b,
                                uint32_t *r)
{
    /* a cell over the whole level's span: lw / cols texels across, lh /
       rows down; its window that many, the margin each side and three for
       the taps' floors; B half of it, R the rest (B + 2 R + 1 >= w) */
    const uint32_t cw = (lw + cols - 1u) / cols, ch = (lh + rows - 1u) / rows;
    const uint32_t w = (cw > ch ? cw : ch) + 2u * (uint32_t)RD_SHADOW_CELLS_MARGIN + 3u;
    uint32_t bb = w / 2u, rr;
    bb = bb < 1u ? 1u : (bb > 15u ? 15u : bb);
    rr = w > bb + 1u ? (w - bb) / 2u : 0u;
    *b = bb;
    *r = rr > 15u ? 15u : rr;
}

static int wrapI(int v, int n)
{
    const int q = v % n;
    return q < 0 ? q + n : q;
}

void rd_shadow_cells_mask_build(const uint8_t *alpha, int lw, int lh, int b, int r, uint8_t *mask)
{
    const int mw = (lw + b - 1) / b, mh = (lh + b - 1) / b;
    for (int j = 0; j < mh; j++) {
        for (int i = 0; i < mw; i++) {
            uint8_t hit = 0;
            for (int y = j * b - r; y <= j * b + b - 1 + r && !hit; y++) {
                for (int x = i * b - r; x <= i * b + b - 1 + r && !hit; x++) {
                    hit = alpha[(size_t)wrapI(y, lh) * (size_t)lw + (size_t)wrapI(x, lw)] != 0u;
                }
            }
            mask[(size_t)j * (size_t)mw + (size_t)i] = hit;
        }
    }
}

/* shadow_cells.hlsl sc_axis on one axis's window [a, b] of a level of size
   texels: the two mask texels (j[0], j[1]), true where the window is live
   unread */
static bool maskAxis(int a, int b, int size, bool rep, int bk, int rc, int j[2])
{
    const int mw = (size + bk - 1) / bk;
    const int j0 = (int)floor((double)(a + rc) / bk);
    int j1 = (int)floor((double)(b - rc) / bk);
    j1 = j1 > j0 ? j1 : j0;
    j[0] = clampI(j0, 0, mw - 1);
    j[1] = clampI(j1, 0, mw - 1);
    return (rep && b - a + 1 >= size) || j0 < 0 || j1 > mw - 1 || j1 > j0 + 1;
}

bool rd_shadow_cells_mask_live(const uint8_t *mask, int lw, int lh, int bk, int rc, uint32_t cols,
                               uint32_t rows, uint32_t cx, uint32_t cy, const uint32_t area[4],
                               const uint32_t sprite[4], const float uv[4], int m, unsigned rep)
{
    const bool rs = (rep & 1u) != 0u, rt = (rep & 2u) != 0u;
    const uint32_t x0 = rd_shadow_cells_edge(area[0], area[2], cx, cols);
    const uint32_t x1 = rd_shadow_cells_edge(area[0], area[2], cx + 1u, cols);
    const uint32_t y0 = rd_shadow_cells_edge(area[1], area[3], cy, rows);
    const uint32_t y1 = rd_shadow_cells_edge(area[1], area[3], cy + 1u, rows);
    int u0, u1, v0, v1, ju[2], jv[2];
    rd_shadow_cells_window(rd_shadow_cells_uv(x0, sprite[0], sprite[2], uv[0], uv[2]),
                           rd_shadow_cells_uv(x1, sprite[0], sprite[2], uv[0], uv[2]), m, lw, rs,
                           &u0, &u1);
    rd_shadow_cells_window(rd_shadow_cells_uv(y0, sprite[1], sprite[3], uv[1], uv[3]),
                           rd_shadow_cells_uv(y1, sprite[1], sprite[3], uv[1], uv[3]), m, lh, rt,
                           &v0, &v1);
    const bool wu = maskAxis(u0, u1, lw, rs, bk, rc, ju), wv = maskAxis(v0, v1, lh, rt, bk, rc, jv);
    if (wu || wv) {
        return true;
    }
    const size_t mw = (size_t)((lw + bk - 1) / bk);
    return mask[(size_t)jv[0] * mw + (size_t)ju[0]] || mask[(size_t)jv[0] * mw + (size_t)ju[1]] ||
           mask[(size_t)jv[1] * mw + (size_t)ju[0]] || mask[(size_t)jv[1] * mw + (size_t)ju[1]];
}

/* ------------------------------------------------------------ the state */

enum { SC_NOT_RUN = 0, SC_PASSED = 1, SC_NOT = 2 };

#define SC_PEND 8 /* composites noted and not yet met by their run, at most */

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not decided */
    int force; /* the bench's: -1 none, 0, 1 */
    int test;  /* SC_* */
    char words[900];
    int testing; /* the self-test's replays: 1 off, 2 on, 4 no composite, 3 the cover, 0 none */
    /* the composites noted (rd__shadow_cells_note) and not yet met by their
     * run (a run stays open past the next composite's note), each with its
     * target's map; the one met copied into sx .. gsH */
    unsigned nPend;

    struct {
        uint32_t ord, replay;
        float sx, sy, ox;
        uint32_t gsW, gsH;
    } pend[SC_PEND];

    float sx, sy, ox;
    uint32_t gsW, gsH;
    uint64_t taken, kept, why[RD_SCELL_WHY_COUNT], cells, draws;
    bool firstSaid, whySaid[RD_SCELL_WHY_COUNT];
    char detail[RD_SCELL_WHY_COUNT][160]; /* each reason's first case, said */
} s_sc = {.env = -2, .asked = -1, .force = -1};

/* the self-test's cover replay (testing 3): the cells drawn by a constant
 * colour, the draws after them not drawn; each rectangle's cells kept to
 * count the covered ones on the CPU */
#define SC_COVER_RECTS 16

static struct {
    bool drawn, swallow, failed;
    unsigned nRects;
    uint32_t cols, rows;
    uint32_t area[SC_COVER_RECTS][4];
} s_cov;

/* the levels' masks (maskDraw): one a level a replay, drawn before the
 * composites' pass at the first composite noted */
#define SC_MASKS 4

static struct {
    uint32_t target, texId, replay;
    RhiTexture tex;
    RhiState state;
    uint32_t w, h, lw, lh, b, r;
    bool ok;
} s_mk[SC_MASKS];

static uint32_t s_mkReplay;               /* the replay whose masks were drawn (0 none yet) */
static uint64_t s_mkMade;                 /* mask passes the run made (the self-test's apart) */
static uint64_t s_mkTest;                 /* mask passes the self-test's replays made */
static uint32_t s_mkLast, s_mkLastReplay; /* the run's last replay with masks: its passes */

/* the 10 s block's (__atomic: the render thread adds, the window's line takes) */
static struct {
    uint64_t taken, kept, cells, draws, masks;
} s_blk;

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

int rd__shadow_cells_env(const char *env)
{
    if (env == NULL) {
        if (s_sc.env == -2) {
            const char *w = getenv("ICO_RD_SHADOW_CELLS"); /* the tests' word */
            s_sc.env = w ? rd__shadow_cells_env(w) : -1;
        }
        return s_sc.env;
    }
    if (strcmp(env, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(env, "1") == 0 || strcmp(env, "on") == 0) {
        return 1;
    }
    if (strcmp(env, "0") == 0 || strcmp(env, "off") == 0) {
        return 0;
    }
    return -1;
}

bool rd__shadow_cells_asked(void)
{
    if (s_sc.asked < 0) {
        const int e = rd__shadow_cells_env(NULL);
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_sc.asked = (e >= 1 || (e < 0 && RD_SHADOW_CELLS_DEFAULT)) && !lost ? 1 : 0;
        rd__log("shadow cells: %s (%s): each shadow composite's rectangle drawn as a grid of "
                "%ux%u cells, a cell no bilinear tap of whose pixels reaches a level texel with "
                "alpha above 0 (%d texel margin) by its level's mask (one small pass a level a "
                "replay) collapsed by the vertex shader in four fixed reads; on where its "
                "self-test finds SCENE's bytes within %d level and no pixel changed outside the "
                "live cells",
                s_sc.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0                    ? "ICO_RD_SHADOW_CELLS=0"
                : e == 1                  ? "ICO_RD_SHADOW_CELLS=1"
                : e == 2                  ? "ICO_RD_SHADOW_CELLS=sabotage"
                : lost                    ? "the loss ladder: a start after a lost one"
                : RD_SHADOW_CELLS_DEFAULT ? RD_RC_DEFAULT_WORDS
                                          : "the build's default",
                RD_SHADOW_CELLS_COLS, RD_SHADOW_CELLS_ROWS, RD_SHADOW_CELLS_MARGIN,
                RD_SHADOW_CELLS_LEVELS);
    }
    return s_sc.asked != 0;
}

static int whyNow(void)
{
    if (s_sc.testing) {
        return s_sc.testing >= 2 ? RD_SCELL_WHY_NONE : RD_SCELL_WHY_OFF; /* 2 on, 3 the cover */
    }
    if (s_sc.force >= 0) {
        return s_sc.force == 1 ? RD_SCELL_WHY_NONE : RD_SCELL_WHY_OFF;
    }
    if (!rd__shadow_cells_asked()) {
        return RD_SCELL_WHY_OFF;
    }
    return s_sc.test == SC_PASSED ? RD_SCELL_WHY_NONE : RD_SCELL_WHY_TEST;
}

bool rd__shadow_cells_on(void)
{
    return whyNow() == RD_SCELL_WHY_NONE;
}

void rd__shadow_cells_force(int v)
{
    s_sc.force = v < 0 ? -1 : (v ? 1 : 0);
}

bool rd__shadow_cells_offer(void)
{
    return g_rd.hasDevice && g_rd.vs[RD_VS_SHADOW_CELLS].id != 0u &&
           g_rd.fs[RD_FS_SHADOW_TILE_MASK].id != 0u;
}

int rd__shadow_cells_test_state(const char **words)
{
    if (words) {
        *words = s_sc.words[0] ? s_sc.words : "not run";
    }
    return s_sc.test;
}

/* a composite drawn as before, and why: each reason logged once a run with
 * its first case (detail, may be NULL), the self-test's replays apart (their
 * reasons go into its verdict), the off state unsaid (its own line says it) */
static void kept(int why, const char *detail)
{
    s_sc.kept++;
    s_sc.why[why]++;
    blkAdd(&s_blk.kept, 1);
    if (!s_sc.detail[why][0]) {
        snprintf(s_sc.detail[why], sizeof(s_sc.detail[why]), "%s", detail ? detail : "");
        if (!s_sc.detail[why][0]) {
            snprintf(s_sc.detail[why], sizeof(s_sc.detail[why]), "command %u", g_rdStoreOrd);
        }
    }
    if (why != RD_SCELL_WHY_OFF && !(why == RD_SCELL_WHY_TEST && s_sc.test == SC_NOT_RUN) &&
        !s_sc.testing && !s_sc.whySaid[why]) {
        s_sc.whySaid[why] = true;
        rd__log("shadow cells: a composite drawn as before: %s (%s; command %u, frame %u; "
                "reported once for this reason)",
                kWhy[why], detail && detail[0] ? detail : "-", g_rdStoreOrd, g_rd.replayCounter);
    }
}

/* ------------------------------------------------------------ the draws */

/* noted composite i dropped: met by its run (met), or not (its command
 * opened no run of its own: drawn split or immediate, joined to the run
 * before it, or its replay ended first), drawn as before and said */
static void dropPend(unsigned i, bool met)
{
    if (!met) {
        char d[64];
        snprintf(d, sizeof(d), "the noted command %u", s_sc.pend[i].ord);
        const int why = whyNow();
        kept(why == RD_SCELL_WHY_OFF ? why : RD_SCELL_WHY_UNMET, d);
    }
    s_sc.nPend--;
    memmove(&s_sc.pend[i], &s_sc.pend[i + 1], (s_sc.nPend - i) * sizeof(s_sc.pend[0]));
}

/* every noted composite left (after a self-test replay) */
static void unmet(void)
{
    while (s_sc.nPend) {
        dropPend(0, false);
    }
}

/* the run opened by command ord of this replay: its noted composite found
 * (its map in sx .. gsH), the earlier ones and another replay's dropped */
static bool metPend(uint32_t ord)
{
    for (unsigned i = 0; i < s_sc.nPend;) {
        if (s_sc.pend[i].replay != g_rd.replayCounter || s_sc.pend[i].ord < ord) {
            dropPend(i, false); /* runs flush in order: its run was passed */
            continue;
        }
        if (s_sc.pend[i].ord == ord) {
            s_sc.sx = s_sc.pend[i].sx;
            s_sc.sy = s_sc.pend[i].sy;
            s_sc.ox = s_sc.pend[i].ox;
            s_sc.gsW = s_sc.pend[i].gsW;
            s_sc.gsH = s_sc.pend[i].gsH;
            dropPend(i, true);
            return true;
        }
        i++;
    }
    return false;
}

/* the mask of level target src into slot i (outside any pass): an RGBA8
 * target of ceil(level / B) texels by shadow_tile_mask_ps with both axes
 * wrapped (shadow_cells.hlsl's header), made for the vertex stage's read */
static bool maskDraw(Replay *r, int i, uint32_t src)
{
    RdTargetRec *ts = rd__target_rec(src);
    s_mk[i].target = src;
    s_mk[i].replay = g_rd.replayCounter;
    s_mk[i].ok = false;
    if (!ts || !ts->color.id || ts->tw != ts->w || ts->th != ts->h || ts->w == 0 || ts->h == 0 ||
        ts->format != RHI_FMT_RGBA8_UNORM || !g_rd.fs[RD_FS_SHADOW_TILE_MASK].id) {
        return false;
    }
    uint32_t b, rr;
    rd_shadow_cells_mask_shape(ts->w, ts->h, RD_SHADOW_CELLS_COLS, RD_SHADOW_CELLS_ROWS, &b, &rr);
    const uint32_t mw = (ts->w + b - 1u) / b, mh = (ts->h + b - 1u) / b;
    if (!s_mk[i].tex.id || s_mk[i].w != mw || s_mk[i].h != mh) {
        if (s_mk[i].tex.id) {
            rhi_destroy_texture(s_mk[i].tex);
        }
        s_mk[i].tex = rhi_create_texture(
            &(RhiTextureDesc){mw, mh, 1, RHI_FMT_RGBA8_UNORM,
                              RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_VERTEX_READ,
                              "rd shadow cells mask", 0});
        s_mk[i].state = RHI_STATE_UNDEFINED;
        s_mk[i].w = s_mk[i].tex.id ? mw : 0u;
        s_mk[i].h = s_mk[i].tex.id ? mh : 0u;
        if (!s_mk[i].tex.id) {
            return false;
        }
    }
    const RdPipeKeyInt k = rd__shadow_tile_mask_key(); /* rd_shadow_tile.c's entry and key */
    RhiPipeline pipe = rd__get_pipeline_held(&k);
    if (!pipe.id) {
        return false;
    }
    RhiCommandList cl = rd__replay_cl();
    rd__transition(cl, ts->color, &ts->colorState, RHI_STATE_SHADER_READ);
    rd__transition(cl, s_mk[i].tex, &s_mk[i].state, RHI_STATE_RENDER_TARGET);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = s_mk[i].tex;
    p.color[0].load = RHI_LOAD_DONT_CARE; /* every texel is written */
    p.colorCount = 1;
    p.width = mw;
    p.height = mh;
    rd__perf_pass(cl, RD_PERF_PASS_RENDER, src, mw, mh, r->perfPost);
    rhi_cmd_checkpoint(cl,
                       rd__replay_pass_push(RD_PASSK_PASS, src, mw, mh, 0, 0, 0, 0, r->perfPost));
    rhi_cmd_begin_render_pass(cl, &p);
    rd__replay_viewport(mw, mh);
    const RhiRect all = {0, 0, mw, mh};
    rhi_cmd_set_scissor(cl, &all);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.aux0[0] = b;
    cb.aux0[1] = rr;
    cb.aux0[2] = ts->w;
    cb.aux0[3] = ts->h;
    cb.aux1[0] = 1u; /* both axes wrapped: a superset of a clamped window's texels */
    cb.aux1[1] = 1u;
    rd__set_pipeline(cl, pipe, &k);
    rd__bind_uniform(cl, 0, rd__frame_group(mw, mh, 0.0f, 0.0f));
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(
        cl, 2,
        rd__tex_group(ts->color, rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP,
                                             RD_WRAP_CLAMP)));
    rd__replay_draw(cl, 3, 0, 1);
    rhi_cmd_end_render_pass(cl);
    rd__transition(cl, s_mk[i].tex, &s_mk[i].state, RHI_STATE_SHADER_READ);
    s_mk[i].texId = ts->color.id;
    s_mk[i].lw = ts->w;
    s_mk[i].lh = ts->h;
    s_mk[i].b = b;
    s_mk[i].r = rr;
    s_mk[i].ok = true;
    if (!s_sc.testing) {
        s_mkMade++;
        blkAdd(&s_blk.masks, 1);
        s_mkLast = s_mkLastReplay == g_rd.replayCounter ? s_mkLast + 1u : 1u;
        s_mkLastReplay = g_rd.replayCounter;
    } else {
        s_mkTest++;
    }
    return true;
}

/* this replay's mask of the level whose texture is tex: its slot, -1 none */
static int maskOf(uint32_t tex)
{
    for (int i = 0; i < SC_MASKS; i++) {
        if (s_mk[i].ok && s_mk[i].replay == g_rd.replayCounter && s_mk[i].texId == tex) {
            return i;
        }
    }
    return -1;
}

/* the masks of the levels every composite from this command on reads, once
 * a replay, where the composite is to be drawn over its cells and no pass
 * on its target is open (a pass there is not broken for them) */
static void masksFor(Replay *r)
{
    if (s_mkReplay == g_rd.replayCounter || s_sc.testing == 1 || s_sc.testing == 4 ||
        whyNow() != RD_SCELL_WHY_NONE || rd__pipeline_gathering() ||
        !g_rd.fs[RD_FS_SHADOW_TILE_MASK].id || (r->passOpen && r->passColor == r->st.color)) {
        return;
    }
    s_mkReplay = g_rd.replayCounter;
    uint32_t srcs[SC_MASKS];
    const unsigned ns = rd__shadow_box_composite_sources(g_rdStoreOrd, srcs, SC_MASKS);
    if (!ns) {
        return;
    }
    rd__replay_end_pass(r); /* the levels' or the snapshot's pass (it ends here anyway) */
    for (unsigned k = 0; k < ns; k++) {
        (void)maskDraw(r, (int)k, srcs[k]);
    }
}

void rd__shadow_cells_shutdown(void)
{
    for (int i = 0; i < SC_MASKS; i++) {
        if (s_mk[i].tex.id) {
            rhi_destroy_texture(s_mk[i].tex);
        }
    }
    memset(s_mk, 0, sizeof(s_mk));
    s_mkReplay = 0;
}

void rd__shadow_cells_note(Replay *r, const DrawSetup *ds)
{
    const RdTargetRec *tc = ds->tc;
    if (!tc || !(tc->sx > 0.0f) || !(tc->sy > 0.0f)) {
        return;
    }
    masksFor(r);
    if (s_sc.nPend == SC_PEND) {
        dropPend(0, false);
    }
    s_sc.pend[s_sc.nPend].ord = g_rdStoreOrd;
    s_sc.pend[s_sc.nPend].replay = g_rd.replayCounter;
    s_sc.pend[s_sc.nPend].sx = tc->sx;
    s_sc.pend[s_sc.nPend].sy = tc->sy;
    s_sc.pend[s_sc.nPend].ox = tc->ox;
    s_sc.pend[s_sc.nPend].gsW = r->st.gsW;
    s_sc.pend[s_sc.nPend].gsH = r->st.gsH;
    s_sc.nPend++;
}

/* the sprite's two corners from its six staged vertices (q0 q1 q2 q2 q1 q3):
 * every vertex at a corner of the axis-aligned box of v[0] and v[5], with
 * that corner's UV, one Z and one colour */
static bool spriteOf(const IcoSpriteVertex *v, const IcoSpriteVertex **a, const IcoSpriteVertex **b)
{
    const IcoSpriteVertex *p = &v[0], *q = &v[5];
    if (p->x == q->x || p->y == q->y || p->u == q->u || p->v == q->v) {
        return false; /* no area, or a UV constant on an axis (left as before) */
    }
    for (int i = 0; i < 6; i++) {
        const IcoSpriteVertex *t = &v[i];
        const bool xa = t->x == p->x, ya = t->y == p->y;
        if ((!xa && t->x != q->x) || (!ya && t->y != q->y) || t->u != (xa ? p->u : q->u) ||
            t->v != (ya ? p->v : q->v) || t->z != p->z || memcmp(t->rgba, p->rgba, 4) != 0) {
            return false;
        }
    }
    *a = p;
    *b = q;
    return true;
}

uint32_t rd__shadow_cells_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!rd__shadow_cells_asked() || g_rd.noDual || !g_rd.vs[RD_VS_SHADOW_CELLS].id) {
        return n; /* not asked, the two-pass blend (drawn as before), or no twin module */
    }
    if (g_rd.fs[RD_FS_SHADOW_TILE_MASK].id) {
        const RdPipeKeyInt mk = rd__shadow_tile_mask_key(); /* the masks' (maskDraw) */
        n = rd__add_pipe_key(out, max, n, &mk);
    }
    const int date = rd__sstr_fs(RD_SSTR_DATE_GT);
    const uint32_t n0 = n < max ? n : max;
    for (uint32_t i = 0; i < n0; i++) {
        const int fs = out[i].fs;
        if ((fs == date || fs == RD_FS_SPRITE_COMP) && out[i].gs.msaa <= 1u &&
            out[i].gs.nodual == 0u && out[i].vs != RD_VS_SHADOW_CELLS) {
            RdPipeKeyInt t = out[i];
            t.vs = (uint8_t)RD_VS_SHADOW_CELLS;
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

/* a rectangle of target texels as GS 12.4 places, one GS pixel wider each
 * side (rd__gs_texel_x's inverse), inside [lo, hi] of the sprite */
static bool areaOf(const RhiRect *rc, const uint32_t lo[2], const uint32_t hi[2], uint32_t out[4])
{
    const double ox16 = 16.0 * (2048.0 - (double)(s_sc.gsW >> 1));
    const double oy16 = 16.0 * (2048.0 - (double)(s_sc.gsH >> 1));
    const double x0 = floor(16.0 * (((double)rc->x + s_sc.ox) / s_sc.sx) + ox16) - 16.0;
    const double x1 = ceil(16.0 * (((double)rc->x + rc->w + s_sc.ox) / s_sc.sx) + ox16) + 16.0;
    const double y0 = floor(16.0 * ((double)rc->y / s_sc.sy) + oy16) - 16.0;
    const double y1 = ceil(16.0 * ((double)(rc->y + rc->h) / s_sc.sy) + oy16) + 16.0;
    const double ax = x0 > lo[0] ? x0 : lo[0], bx = x1 < hi[0] ? x1 : hi[0];
    const double ay = y0 > lo[1] ? y0 : lo[1], by = y1 < hi[1] ? y1 : hi[1];
    if (!(ax < bx) || !(ay < by)) {
        return false;
    }
    out[0] = (uint32_t)ax;
    out[1] = (uint32_t)ay;
    out[2] = (uint32_t)bx;
    out[3] = (uint32_t)by;
    return true;
}

/* the cover replay's pipeline: the cells' key with reduce_row_const_ps
 * (a constant colour, no texture read) drawn without a blend, every
 * channel written, no depth test or write, no alpha test, no DATE */
static RhiPipeline coverPipe(RdPipeKeyInt *k)
{
    RhiShader *slot = &g_rd.fs[RD_FS_RDR_CONST];
    if (!slot->id && ico_find_shader("reduce_row_const_ps")) {
        *slot = rd__make_shader("reduce_row_const_ps"); /* shared with the reduction rows */
    }
    if (!slot->id) {
        return (RhiPipeline){0};
    }
    RdPipeKeyInt c = *k;
    c.fs = (uint8_t)RD_FS_RDR_CONST;
    c.dst = 0;
    c.gs.blend = (uint8_t)RD_BLEND_COUNT;
    c.gs.colorMask = 0xFu;
    c.gs.atst = (uint8_t)RD_ATST_ALWAYS;
    c.gs.afailSplit = 0;
    c.gs.date = (uint8_t)RD_DATE_OFF;
    c.gs.ztst = (uint8_t)RD_ZTST_ALWAYS;
    c.gs.zwrite = (uint8_t)RD_ZWRITE_OFF;
    c.gs.pabe = 0;
    c.gs.fba = 0;
    c.gs.stencil = 0;
    *k = c; /* the key the pipeline is set with */
    return rd__get_pipeline(&c);
}

/* the run's form: RD_SCELL_WHY_NONE where it can be drawn over its cells,
 * else the first reason it cannot, said in d */
static int formOf(const ScreenRun *q, const void *vx, const IcoSpriteVertex **a,
                  const IcoSpriteVertex **b, int *mi, char *d, size_t size)
{
    d[0] = '\0';
    *mi = -1;
    if (q->count != 6u || q->stride != sizeof(IcoSpriteVertex)) {
        snprintf(d, size, "%u vertices of %u bytes (one sprite: 6 of %zu)", q->count, q->stride,
                 sizeof(IcoSpriteVertex));
        return RD_SCELL_WHY_FORM;
    }
    if (q->passes == 2) {
        return RD_SCELL_WHY_PASSES;
    }
    if (g_rd.passSamples > 1u) {
        snprintf(d, size, "%u samples", g_rd.passSamples);
        return RD_SCELL_WHY_MSAA;
    }
    const int c = rd__sstr_case(q->key.gs.nodual, &q->cb);
    if (c != RD_SSTR_DATE_GT) {
        snprintf(d, size, "case %d, mode 0x%08x 0x%08x 0x%08x, nodual %u, fs %u", c, q->cb.mode[0],
                 q->cb.mode[1], q->cb.mode[2], (unsigned)q->key.gs.nodual, (unsigned)q->key.fs);
        return RD_SCELL_WHY_CASE;
    }
    if (!spriteOf((const IcoSpriteVertex *)vx, a, b)) {
        const IcoSpriteVertex *v = (const IcoSpriteVertex *)vx;
        snprintf(d, size, "first %u,%u uv %g,%g; last %u,%u uv %g,%g", (unsigned)v[0].x,
                 (unsigned)v[0].y, (double)v[0].u, (double)v[0].v, (unsigned)v[5].x,
                 (unsigned)v[5].y, (double)v[5].u, (double)v[5].v);
        return RD_SCELL_WHY_SPRITE;
    }
    /* a level, and its mask drawn this replay (the vertex shader reads the
       mask alone, made for the vertex stage's read: RHI_TEX_VERTEX_READ) */
    bool level = false;
    for (int i = RD_TARGET_SHADOW0; i <= RD_TARGET_SHADOW2 && !level; i++) {
        level = q->tex != 0u && g_rd.targets[i].color.id == q->tex;
    }
    if (!level) {
        snprintf(d, size, "texture %u", q->tex);
        return RD_SCELL_WHY_LEVEL;
    }
    *mi = maskOf(q->tex);
    if (*mi < 0 && whyNow() == RD_SCELL_WHY_NONE) { /* else drawn as before for that reason */
        snprintf(d, size, "texture %u, masks drawn in replay %u", q->tex, s_mkReplay);
        return RD_SCELL_WHY_MASK;
    }
    return RD_SCELL_WHY_NONE;
}

bool rd__shadow_cells_run(const ScreenRun *q, const void *vx)
{
    if (s_sc.testing == 3 && s_cov.swallow) {
        return true; /* the cover replay: nothing after the cells is drawn */
    }
    if (!s_sc.nPend || !metPend(q->ord)) {
        return false; /* not a noted composite */
    }
    if (s_sc.testing == 4) {
        return true; /* the self-test's replay without the composites */
    }
    const bool asked = s_sc.testing || s_sc.force >= 0 || rd__shadow_cells_asked();
    if (!asked) {
        kept(RD_SCELL_WHY_OFF, NULL);
        return false;
    }
    /* the form first, whatever the state: a bench row forces it on or off
       over every composite of the form, and says each reason it is not */
    const IcoSpriteVertex *a = NULL, *b = NULL;
    char d[160];
    int mi = -1;
    const int form = formOf(q, vx, &a, &b, &mi, d, sizeof(d));
    if (form != RD_SCELL_WHY_NONE) {
        kept(form, d);
        return false;
    }
    const int why = whyNow();
    if (why != RD_SCELL_WHY_NONE) {
        if (s_sc.force == 0 && !s_sc.testing) {
            g_rdPerf.rowReplaced++; /* the bench's row drew one of the form whole */
        }
        kept(why, NULL);
        return false;
    }
    RdPipeKeyInt k = q->key;
    k.vs = (uint8_t)RD_VS_SHADOW_CELLS;
    /* the twin reads t3, the level's mask, in its vertex stage (layoutTex3) */
    RhiPipeline p = g_rd.vs[RD_VS_SHADOW_CELLS].id ? rd__get_pipeline(&k) : (RhiPipeline){0};
    if (p.id && s_sc.testing == 3) {
        p = coverPipe(&k);
        s_cov.failed = !p.id;
    }
    if (rd__pipeline_gathering()) {
        return false; /* the key named; the gathering replay draws as before */
    }
    if (!p.id) {
        snprintf(d, sizeof(d), "the vertex module %s, fs %u%s",
                 g_rd.vs[RD_VS_SHADOW_CELLS].id ? "made" : "not made", (unsigned)q->key.fs,
                 s_sc.testing == 3 ? ", the cover's replay" : "");
        kept(RD_SCELL_WHY_PIPE, d);
        return false;
    }
    const uint32_t cols = RD_SHADOW_CELLS_COLS, rows = RD_SHADOW_CELLS_ROWS;
    const uint32_t lo[2] = {a->x < b->x ? a->x : b->x, a->y < b->y ? a->y : b->y};
    const uint32_t hi[2] = {a->x < b->x ? b->x : a->x, a->y < b->y ? b->y : a->y};
    IcoDrawCB cb = q->cb;
    cb.aux0[0] = (uint32_t)a->x | (uint32_t)a->y << 16;
    cb.aux0[1] = (uint32_t)b->x | (uint32_t)b->y << 16;
    cb.aux0[2] = a->z;
    cb.aux0[3] = (uint32_t)a->rgba[0] | (uint32_t)a->rgba[1] << 8 | (uint32_t)a->rgba[2] << 16 |
                 (uint32_t)a->rgba[3] << 24;
    cb.aux1[0] = cols | rows << 16;
    /* the margin, the mask's B and R, the sabotage, and each repeating axis
       (its window left unwrapped; a clamped one clamped) */
    cb.aux1[3] = (uint32_t)RD_SHADOW_CELLS_MARGIN | s_mk[mi].b << 8 | s_mk[mi].r << 12 |
                 (rd__shadow_cells_env(NULL) == 2 ? 1u << 16 : 0u) |
                 (q->st.ds.wrap.s == RD_WRAP_REPEAT ? 1u << 17 : 0u) |
                 (q->st.ds.wrap.t == RD_WRAP_REPEAT ? 1u << 18 : 0u);
    cb.uvRect[0] = a->u;
    cb.uvRect[1] = a->v;
    cb.uvRect[2] = b->u;
    cb.uvRect[3] = b->v;
    /* group 2 with t3 the mask (rd_pipeline.c: the twin's layout is rd's
       tex3, t3 seen by the vertex stage); t1, s1 and t2 the run's own */
    RhiBinding bd[4];
    memset(bd, 0, sizeof(bd));
    const uint32_t tex[4] = {q->tex, 0u, q->dateTex ? q->dateTex : q->tex, s_mk[mi].tex.id};
    for (uint32_t i = 0; i < 4u; i++) {
        bd[i].slot = i ? i : 1u;
        bd[i].type = i == 1u ? RHI_BIND_SAMPLER : RHI_BIND_SAMPLED_TEXTURE;
        bd[i].texture = (RhiTexture){tex[i]};
        bd[i].aspect = RHI_ASPECT_COLOR;
    }
    bd[1].sampler = (RhiSampler){q->sampler};
    const RhiBindGroup g2 = rd__replay_bind_group(g_rd.layoutTex3, bd, 4);
    if (!g2.id) {
        kept(RD_SCELL_WHY_MASK, "its group with the mask not made");
        return false;
    }
    RhiCommandList cl = rd__replay_cl();
    rd__set_pipeline(cl, p, &k);
    rd__bind_uniform(cl, 0, q->frame);
    rhi_cmd_set_bind_group(cl, 2, g2);
    const unsigned n = q->nRects ? q->nRects : 1u;
    unsigned drawn = 0;
    for (unsigned i = 0; i < n; i++) {
        const RhiRect *rc = q->nRects ? &q->rects[i] : &q->sc;
        uint32_t area[4];
        if (!areaOf(rc, lo, hi, area)) {
            continue; /* the sprite does not reach the rectangle: nothing to draw */
        }
        if (s_sc.testing == 3 && s_cov.nRects < SC_COVER_RECTS) {
            memcpy(s_cov.area[s_cov.nRects++], area, sizeof(area));
        }
        cb.aux1[1] = area[0] | area[1] << 16;
        cb.aux1[2] = area[2] | area[3] << 16;
        rhi_cmd_set_scissor(cl, rc);
        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
        rd__replay_draw(cl, 6, 0, cols * rows);
        drawn++;
    }
    rhi_cmd_set_scissor(cl, &q->sc);
    if (s_sc.testing == 3) {
        s_cov.drawn = true;
        s_cov.swallow = true;
        s_cov.cols = cols;
        s_cov.rows = rows;
    }
    if (s_sc.force == 1 && !s_sc.testing) {
        g_rdPerf.rowReplaced++; /* the bench's row drew it over its cells (at its grid) */
    }
    s_sc.taken++;
    s_sc.draws += drawn;
    s_sc.cells += (uint64_t)drawn * cols * rows;
    blkAdd(&s_blk.taken, 1);
    blkAdd(&s_blk.draws, drawn);
    blkAdd(&s_blk.cells, (uint64_t)drawn * cols * rows);
    if (!s_sc.firstSaid && !s_sc.testing) {
        s_sc.firstSaid = true;
        rd__log("shadow cells: the first composite over its cells (command %u, frame %u, %u "
                "draws of %ux%u cells); reported once",
                q->ord, g_rd.replayCounter, drawn, cols, rows);
    }
    return true;
}

/* ------------------------------------------------------------ the lines */

void rd__shadow_cells_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t keptN = __atomic_exchange_n(&s_blk.kept, 0, __ATOMIC_RELAXED);
    const uint64_t cells = __atomic_exchange_n(&s_blk.cells, 0, __ATOMIC_RELAXED);
    const uint64_t draws = __atomic_exchange_n(&s_blk.draws, 0, __ATOMIC_RELAXED);
    const uint64_t masks = __atomic_exchange_n(&s_blk.masks, 0, __ATOMIC_RELAXED);
    if (!taken && !keptN && !masks) {
        return;
    }
    rd__log("shadow cells: %llu composites over their cells (%llu draws, %llu cells issued: cells "
            "issued, not collapsed, the vertex shader's verdict is not read back here; the "
            "start-up self-test counts the collapsed ones), %llu level mask passes made, %llu "
            "drawn as before",
            (unsigned long long)taken, (unsigned long long)draws, (unsigned long long)cells,
            (unsigned long long)masks, (unsigned long long)keptN);
}

/* "N reason (its first case), ..." of the counts since since[] (NULL: the
 * run's) */
static void reasonsText(char *out, size_t size, const uint64_t *since)
{
    size_t at = 0;
    out[0] = '\0';
    for (int i = RD_SCELL_WHY_OFF; i < RD_SCELL_WHY_COUNT && at + 1u < size; i++) {
        const uint64_t n = s_sc.why[i] - (since ? since[i] : 0u);
        if (!n) {
            continue;
        }
        const int w = snprintf(out + at, size - at, "%s%llu %s (%s)", at ? ", " : "",
                               (unsigned long long)n, kWhy[i], s_sc.detail[i]);
        at += w > 0 ? (size_t)w : 0u;
    }
    if (!at) {
        snprintf(out, size, "none noted");
    }
}

void rd__shadow_cells_text(char *out, size_t size)
{
    char why[600];
    reasonsText(why, sizeof(why), NULL);
    snprintf(out, size,
             "shadow cells %s: %llu composites over cells (%llu draws, %llu cells), %llu mask "
             "passes (%u in the last replay with them), %llu as before: %s",
             rd__shadow_cells_on() ? "on" : "off", (unsigned long long)s_sc.taken,
             (unsigned long long)s_sc.draws, (unsigned long long)s_sc.cells,
             (unsigned long long)s_mkMade, s_mkLast, (unsigned long long)s_sc.kept, why);
}

void rd__shadow_cells_counts(uint64_t *taken, uint64_t *keptN, uint64_t *cells, uint64_t *masks)
{
    *taken = s_sc.taken;
    *keptN = s_sc.kept;
    *cells = s_sc.cells;
    *masks = s_mkMade;
}

/* ------------------------------------------------------------ the self-test
 *
 * rd_shadow_tile.c's frame at SCENE's size (variant 0: one caster's shadow
 * over part of the picture, the composite under DATE DATM 0 from SHADOW0, a
 * later DATE DATM 1 sprite), replayed with the cells off (testing 1: today's
 * draw), on (2), and once more with the cells drawn by a constant colour
 * and nothing after them (3: the cover), MSAA held off; SCENE read back
 * whole after each.  The cover's pixels of that colour are the live cells'
 * (the GPU's own verdict): a cell with none collapsed.  Verdict, on the
 * bytes of 1 and 2: equal, exact on this device; else every byte within
 * RD_SHADOW_CELLS_LEVELS levels and no pixel today's draw changed outside
 * the live cells, on (a release candidate's: not exact, the counts said);
 * else off, the first differing pixel said.  It passes only where the on
 * replay drew a composite over its cells and the cover found a collapsed
 * and a live cell.  Nothing of its own is made but the twins' pipelines. */

static bool readScene(RdTargetRec *t, uint8_t *px, size_t size)
{
    return rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, size) &&
           !rhi_device_lost();
}

static int absDiff(int a, int b)
{
    return a > b ? a - b : b - a;
}

/* the cover's colour (reduce_row_const_ps: 0.25 0.5 0.75 as bytes), in
 * either byte order */
static bool covered(const uint8_t *p)
{
    const bool g = absDiff(p[1], 128) <= 1;
    return g && ((absDiff(p[0], 64) <= 1 && absDiff(p[2], 191) <= 1) ||
                 (absDiff(p[0], 191) <= 1 && absDiff(p[2], 64) <= 1));
}

/* the target pixel of a GS 12.4 place (areaOf's inverse) */
static double pxOf(uint32_t g, bool y)
{
    const double o16 = 16.0 * (2048.0 - (double)((y ? s_sc.gsH : s_sc.gsW) >> 1));
    return y ? ((double)g - o16) / 16.0 * s_sc.sy : ((double)g - o16) / 16.0 * s_sc.sx - s_sc.ox;
}

/* the cover's cells with a covered pixel centre: *live of *cells */
static void coverCount(const uint8_t *cov, uint32_t tw, uint32_t th, uint64_t *live,
                       uint64_t *cells, uint8_t *mark)
{
    *live = *cells = 0;
    for (unsigned r = 0; r < s_cov.nRects; r++) {
        const uint32_t *ar = s_cov.area[r];
        const uint32_t n = s_cov.cols * s_cov.rows;
        memset(mark, 0, n);
        for (uint32_t cy = 0; cy < s_cov.rows; cy++) {
            const double y0 = pxOf(rd_shadow_cells_edge(ar[1], ar[3], cy, s_cov.rows), true);
            const double y1 = pxOf(rd_shadow_cells_edge(ar[1], ar[3], cy + 1u, s_cov.rows), true);
            for (uint32_t cx = 0; cx < s_cov.cols; cx++) {
                const double x0 = pxOf(rd_shadow_cells_edge(ar[0], ar[2], cx, s_cov.cols), false);
                const double x1 =
                    pxOf(rd_shadow_cells_edge(ar[0], ar[2], cx + 1u, s_cov.cols), false);
                const int ia = (int)ceil(x0 - 0.5), ib = (int)ceil(x1 - 0.5);
                const int ja = (int)ceil(y0 - 0.5), jb = (int)ceil(y1 - 0.5);
                for (int j = ja < 0 ? 0 : ja; j < jb && j < (int)th && !mark[cy * s_cov.cols + cx];
                     j++) {
                    for (int i = ia < 0 ? 0 : ia; i < ib && i < (int)tw; i++) {
                        if (covered(cov + ((size_t)j * tw + (size_t)i) * 4u)) {
                            mark[cy * s_cov.cols + cx] = 1;
                            break;
                        }
                    }
                }
            }
        }
        for (uint32_t i = 0; i < n; i++) {
            *live += mark[i];
        }
        *cells += n;
    }
}

bool rd__shadow_cells_selftest_variant(int variant, char *words, size_t size)
{
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    const uint32_t work =
        rd_target(rd__lamps_lowres_on() ? RD_TARGET_AURA_WORK : RD_TARGET_WORK2).id;
    const uint32_t level = rd_target(RD_TARGET_SHADOW0).id;
    RdTargetRec *t = rd__target_rec(scene), *k = rd__target_rec(work), *l = rd__target_rec(level);
    if (!t || !t->withDepth || !t->color.id || !k || !k->color.id || k->w != t->w || k->h != t->h ||
        k->tw != t->tw || k->th != t->th || !l || !l->color.id || l->tw != l->w || l->th != l->h) {
        snprintf(words, size, "not run: no SCENE, WORK2 of its size and SHADOW0 at scale 1");
        return false;
    }
    static RdFrame f;
    if (!rd__shadow_tile_build_frame(&f, variant, scene, work, level, t->w, t->h, l->w, l->h)) {
        rd__frame_free(&f);
        snprintf(words, size, "not run: could not build its frame");
        return false;
    }
    const size_t bytes = (size_t)t->tw * t->th * 4u;
    uint8_t *ref = malloc(bytes), *got = malloc(bytes), *cov = malloc(bytes), *non = malloc(bytes);
    uint8_t *mark = malloc(256u * 256u);
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    bool doneRef = false, doneGot = false, doneCov = false, doneNon = false;
    uint64_t taken = 0, cells = 0, why0[RD_SCELL_WHY_COUNT] = {0};
    const uint64_t mk0 = s_mkTest;
    memset(&s_cov, 0, sizeof(s_cov));
    if (ref && got && cov && non && mark) {
        s_sc.testing = 1;
        t->clearPending = k->clearPending = l->clearPending = 1;
        doneRef = rd__replay_frame(&f, 0, false) && readScene(t, ref, bytes);
        unmet();
        s_sc.testing = 2;
        const uint64_t t0 = s_sc.taken, c0 = s_sc.cells;
        memcpy(why0, s_sc.why, sizeof(why0));
        t->clearPending = k->clearPending = l->clearPending = 1;
        doneGot = rd__replay_frame(&f, 0, false) && readScene(t, got, bytes);
        unmet();
        taken = s_sc.taken - t0;
        cells = s_sc.cells - c0;
        s_sc.testing = 4; /* the composites not drawn: what today's draw changes */
        t->clearPending = k->clearPending = l->clearPending = 1;
        doneNon = rd__replay_frame(&f, 0, false) && readScene(t, non, bytes);
        unmet();
        s_sc.testing = 3;
        t->clearPending = k->clearPending = l->clearPending = 1;
        doneCov = rd__replay_frame(&f, 0, false) && readScene(t, cov, bytes);
        unmet();
    }
    s_sc.testing = 0;
    g_rd.msaaBlocked = wasBlocked;
    rd__frame_free(&f);
    t->clearPending = k->clearPending = l->clearPending = 1;
    rd__shadow_count_forget(); /* the count's target was WORK2 */
    bool pass = false;
    const char *sab = rd__shadow_cells_env(NULL) == 2 ? ", ICO_RD_SHADOW_CELLS=sabotage" : "";
    size_t changed = 0, changedOut = 0, firstChanged = 0;
    for (size_t i = 0; doneRef && doneNon && doneCov && i < bytes; i += 4u) {
        if (memcmp(ref + i, non + i, 4) != 0) {
            changed++;
            if (!covered(cov + i) && !changedOut++) {
                firstChanged = i / 4u; /* today's composite wrote it, no live cell covers it */
            }
        }
    }
    if (!doneRef || !doneGot || !doneNon) {
        snprintf(words, size, "not run: a replay or its readback could not be done");
    } else if (taken == 0) {
        char why[600];
        reasonsText(why, sizeof(why), why0);
        snprintf(words, size, "not run: no composite was drawn over its cells: %s", why);
    } else if (!doneCov || !s_cov.drawn || s_cov.failed || s_cov.cols * s_cov.rows > 256u * 256u) {
        snprintf(words, size,
                 "not run: the cover replay (the cells by a constant colour) could not be drawn");
    } else if (changed == 0) {
        snprintf(words, size,
                 "not run: today's composites changed no pixel of SCENE in its frame (nothing to "
                 "compare)");
    } else if (changedOut) {
        snprintf(words, size,
                 "failed: %zu pixels today's composites wrote lie in no live cell (a collapsed "
                 "cell), the first %zu %zu%s",
                 changedOut, firstChanged % t->tw, firstChanged / t->tw, sab);
    } else {
        uint64_t live = 0, all = 0;
        coverCount(cov, t->tw, t->th, &live, &all, mark);
        size_t diff = 0, first = 0, outside = 0, firstOut = 0;
        int maxLv = 0;
        for (size_t i = 0; i < bytes; i += 4u) {
            int lv = 0;
            for (int c = 0; c < 4; c++) {
                const int d = absDiff(ref[i + c], got[i + c]);
                lv = d > lv ? d : lv;
                diff += d != 0;
            }
            if (lv && !covered(cov + i) && !outside++) {
                firstOut = i / 4u; /* today's draw changed it, the cells' did not */
            }
            if (lv && !first) {
                first = i / 4u + 1u; /* the first differing pixel, + 1 */
            }
            maxLv = lv > maxLv ? lv : maxLv;
        }
        const size_t px = first ? first - 1u : 0u;
        const size_t texels = bytes / 4u;
        if (outside) {
            snprintf(words, size,
                     "failed: %zu pixels today's draw changed outside the live cells (a collapsed "
                     "cell), the first %zu %zu; %zu bytes differ, the largest by %d levels%s",
                     outside, firstOut % t->tw, firstOut / t->tw, diff, maxLv, sab);
        } else if (maxLv > RD_SHADOW_CELLS_LEVELS) {
            snprintf(words, size,
                     "failed: %zu bytes differ, the largest by %d levels (more than %d), the first "
                     "pixel %zu %zu%s",
                     diff, maxLv, RD_SHADOW_CELLS_LEVELS, px % t->tw, px / t->tw, sab);
        } else if (live == 0 || live >= all) {
            snprintf(words, size,
                     "not run: the cover found %llu of %llu cells live (none collapsed or none "
                     "drawn)",
                     (unsigned long long)live, (unsigned long long)all);
        } else if (diff == 0) {
            pass = true;
            snprintf(words, size,
                     "passed, exact on this device: SCENE the same bytes over %zu texels (%zu "
                     "of them written by today's composites), %llu composites over %llu cells, "
                     "%llu of them collapsed (the cover's count), %llu level mask passes",
                     texels, changed, (unsigned long long)taken, (unsigned long long)cells,
                     (unsigned long long)(all - live), (unsigned long long)(s_mkTest - mk0));
        } else {
            pass = true;
            snprintf(
                words, size,
                "passed, not exact (on in a release candidate): %zu bytes differ over %zu "
                "texels (%zu written by today's composites), the largest by %d level, the first pixel %zu %zu; none outside the "
                "live cells; %llu composites over %llu cells, %llu of them collapsed (the "
                "cover's count), %llu level mask passes",
                diff, texels, changed, maxLv, px % t->tw, px / t->tw, (unsigned long long)taken,
                (unsigned long long)cells, (unsigned long long)(all - live),
                (unsigned long long)(s_mkTest - mk0));
        }
    }
    memset(&s_cov, 0, sizeof(s_cov));
    free(ref);
    free(got);
    free(cov);
    free(non);
    free(mark);
    return pass;
}

static bool scFail(const char *words)
{
    s_sc.test = SC_NOT;
    snprintf(s_sc.words, sizeof(s_sc.words), "%s", words);
    rd__log("shadow cells: off for the run (self-test %s): the composites drawn as before",
            s_sc.words);
    return false;
}

/* The check's own draws are not the run's: the run's counts and the 10 s
 * block's are put back as they were before it. */
bool rd__shadow_cells_selftest(void)
{
    s_sc.test = SC_NOT_RUN;
    s_sc.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !rd__shadow_cells_asked()) {
        return true; /* not asked here: nothing to check */
    }
    const uint64_t run[4] = {s_sc.taken, s_sc.kept, s_sc.cells, s_sc.draws};
    uint64_t why[RD_SCELL_WHY_COUNT];
    memcpy(why, s_sc.why, sizeof(why));
    static char detail[RD_SCELL_WHY_COUNT][160];
    memcpy(detail, s_sc.detail, sizeof(detail));
    char words[sizeof(s_sc.words)];
    const bool ok = rd__shadow_cells_selftest_variant(1, words, sizeof(words));
    s_sc.taken = run[0];
    s_sc.kept = run[1];
    s_sc.cells = run[2];
    s_sc.draws = run[3];
    memcpy(s_sc.why, why, sizeof(why));
    memcpy(s_sc.detail, detail, sizeof(detail));
    __atomic_store_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.kept, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.cells, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.draws, 0, __ATOMIC_RELAXED);
    if (!ok) {
        return scFail(words);
    }
    s_sc.test = SC_PASSED;
    snprintf(s_sc.words, sizeof(s_sc.words), "%s", words);
    rd__log("shadow cells: on (self-test %s)", s_sc.words);
    return true;
}
