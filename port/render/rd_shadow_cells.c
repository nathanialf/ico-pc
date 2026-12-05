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
#include "rd_shadow_tile.h"     /* rd__shadow_tile_build_frame (the self-test's frame) */
#include "rd_sprite_straight.h" /* rd__sstr_case */

static const char *const kWhy[RD_SCELL_WHY_COUNT] = {
    "over its cells",
    "off",
    "its self-test has not passed",
    "not one clamped sprite in one pass of the composites' case",
    "the twin's module or pipeline not made",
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

void rd_shadow_cells_window(float u0, float u1, int m, int size, int *w0, int *w1)
{
    const float lo = u0 < u1 ? u0 : u1, hi = u0 < u1 ? u1 : u0;
    *w0 = clampI((int)floorf(lo - 0.5f) - m, 0, size - 1);
    *w1 = clampI((int)floorf(hi - 0.5f) + 1 + m, 0, size - 1);
}

bool rd_shadow_cells_live(const uint8_t *alpha, int lw, int lh, uint32_t cols, uint32_t rows,
                          uint32_t cx, uint32_t cy, const uint32_t area[4],
                          const uint32_t sprite[4], const float uv[4], int m)
{
    const uint32_t x0 = rd_shadow_cells_edge(area[0], area[2], cx, cols);
    const uint32_t x1 = rd_shadow_cells_edge(area[0], area[2], cx + 1u, cols);
    const uint32_t y0 = rd_shadow_cells_edge(area[1], area[3], cy, rows);
    const uint32_t y1 = rd_shadow_cells_edge(area[1], area[3], cy + 1u, rows);
    int u0, u1, v0, v1;
    rd_shadow_cells_window(rd_shadow_cells_uv(x0, sprite[0], sprite[2], uv[0], uv[2]),
                           rd_shadow_cells_uv(x1, sprite[0], sprite[2], uv[0], uv[2]), m, lw, &u0,
                           &u1);
    rd_shadow_cells_window(rd_shadow_cells_uv(y0, sprite[1], sprite[3], uv[1], uv[3]),
                           rd_shadow_cells_uv(y1, sprite[1], sprite[3], uv[1], uv[3]), m, lh, &v0,
                           &v1);
    if (u1 - u0 >= RD_SHADOW_CELLS_CAP || v1 - v0 >= RD_SHADOW_CELLS_CAP) {
        return true;
    }
    for (int y = v0; y <= v1; y++) {
        for (int x = u0; x <= u1; x++) {
            if (alpha[(size_t)y * (size_t)lw + (size_t)x] != 0u) {
                return true;
            }
        }
    }
    return false;
}

/* ------------------------------------------------------------ the state */

enum { SC_NOT_RUN = 0, SC_PASSED = 1, SC_NOT = 2 };

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not decided */
    int force; /* the bench's: -1 none, 0, 1 */
    int test;  /* SC_* */
    char words[240];
    int testing; /* the self-test's replays: 1 off, 2 on, 0 none */
    uint32_t cols, rows;
    /* the composite noted (rd__shadow_cells_note) and its target's map */
    uint32_t curOrd;
    float sx, sy, ox;
    uint32_t gsW, gsH;
    uint64_t taken, kept, why[RD_SCELL_WHY_COUNT], cells, draws;
    bool firstSaid, whySaid[RD_SCELL_WHY_COUNT];
} s_sc = {.env = -2, .asked = -1, .force = -1, .curOrd = UINT32_MAX};

/* the 10 s block's (__atomic: the render thread adds, the window's line takes) */
static struct {
    uint64_t taken, kept, cells, draws;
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
                "alpha above 0 (%d texel margin) collapsed by the vertex shader; the same bytes "
                "where its self-test passes",
                s_sc.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0                    ? "ICO_RD_SHADOW_CELLS=0"
                : e == 1                  ? "ICO_RD_SHADOW_CELLS=1"
                : e == 2                  ? "ICO_RD_SHADOW_CELLS=sabotage"
                : lost                    ? "the loss ladder: a start after a lost one"
                : RD_SHADOW_CELLS_DEFAULT ? RD_RC_DEFAULT_WORDS
                                          : "the build's default",
                RD_SHADOW_CELLS_COLS, RD_SHADOW_CELLS_ROWS, RD_SHADOW_CELLS_MARGIN);
    }
    return s_sc.asked != 0;
}

static int whyNow(void)
{
    if (s_sc.testing) {
        return s_sc.testing == 2 ? RD_SCELL_WHY_NONE : RD_SCELL_WHY_OFF;
    }
    if (s_sc.force >= 0) {
        return s_sc.force == 1 ? RD_SCELL_WHY_NONE : RD_SCELL_WHY_OFF;
    }
    if (!rd__shadow_cells_asked()) {
        return RD_SCELL_WHY_OFF;
    }
    return s_sc.test == SC_PASSED ? RD_SCELL_WHY_NONE : RD_SCELL_WHY_TEST;
}

/* the run's own state, without the bench's force: asked and its self-test
 * passed */
static bool sessionOn(void)
{
    return rd__shadow_cells_asked() && s_sc.test == SC_PASSED;
}

bool rd__shadow_cells_on(void)
{
    return whyNow() == RD_SCELL_WHY_NONE;
}

void rd__shadow_cells_force(int v)
{
    s_sc.force = v < 0 ? -1 : (v ? 1 : 0);
}

void rd__shadow_cells_grid(uint32_t cols, uint32_t rows)
{
    s_sc.cols = cols;
    s_sc.rows = rows;
}

bool rd__shadow_cells_offer(void)
{
    return g_rd.hasDevice && g_rd.vs[RD_VS_SHADOW_CELLS].id != 0u;
}

int rd__shadow_cells_test_state(const char **words)
{
    if (words) {
        *words = s_sc.words[0] ? s_sc.words : "not run";
    }
    return s_sc.test;
}

static void kept(int why)
{
    s_sc.kept++;
    s_sc.why[why]++;
    blkAdd(&s_blk.kept, 1);
    if (why != RD_SCELL_WHY_OFF && !(why == RD_SCELL_WHY_TEST && s_sc.test == SC_NOT_RUN) &&
        !s_sc.testing && !s_sc.whySaid[why]) {
        s_sc.whySaid[why] = true;
        rd__log("shadow cells: a composite drawn as before: %s (command %u, frame %u; reported "
                "once for this reason)",
                kWhy[why], g_rdStoreOrd, g_rd.replayCounter);
    }
}

/* ------------------------------------------------------------ the draws */

void rd__shadow_cells_note(const Replay *r, const DrawSetup *ds)
{
    const RdTargetRec *tc = ds->tc;
    if (!tc || !(tc->sx > 0.0f) || !(tc->sy > 0.0f)) {
        return;
    }
    s_sc.curOrd = g_rdStoreOrd;
    s_sc.sx = tc->sx;
    s_sc.sy = tc->sy;
    s_sc.ox = tc->ox;
    s_sc.gsW = r->st.gsW;
    s_sc.gsH = r->st.gsH;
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
    if (!rd__shadow_cells_asked() || g_rd.noDual) {
        return n; /* not asked, or the two-pass blend (its composites are drawn as before) */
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

bool rd__shadow_cells_run(const ScreenRun *q, const void *vx)
{
    if (s_sc.curOrd != q->ord) {
        return false; /* not a noted composite */
    }
    s_sc.curOrd = UINT32_MAX;
    const int why = whyNow();
    if (why != RD_SCELL_WHY_NONE) {
        if (s_sc.force == 0 && !s_sc.testing && sessionOn()) {
            g_rdPerf.rowReplaced++; /* the bench's row turned it to its whole draw */
        }
        kept(why);
        return false;
    }
    const IcoSpriteVertex *a = NULL, *b = NULL;
    if (q->count != 6u || q->stride != sizeof(IcoSpriteVertex) || q->passes == 2 ||
        g_rd.passSamples > 1u || q->st.ds.wrap.s != RD_WRAP_CLAMP ||
        q->st.ds.wrap.t != RD_WRAP_CLAMP ||
        rd__sstr_case(q->key.gs.nodual, &q->cb) != RD_SSTR_DATE_GT ||
        !spriteOf((const IcoSpriteVertex *)vx, &a, &b)) {
        kept(RD_SCELL_WHY_FORM);
        return false;
    }
    RdPipeKeyInt k = q->key;
    k.vs = (uint8_t)RD_VS_SHADOW_CELLS;
    const RhiPipeline p = g_rd.vs[RD_VS_SHADOW_CELLS].id ? rd__get_pipeline(&k) : (RhiPipeline){0};
    if (rd__pipeline_gathering()) {
        return false; /* the key named; the gathering replay draws as before */
    }
    if (!p.id) {
        kept(RD_SCELL_WHY_PIPE);
        return false;
    }
    const uint32_t cols = s_sc.cols ? s_sc.cols : RD_SHADOW_CELLS_COLS;
    const uint32_t rows = s_sc.rows ? s_sc.rows : RD_SHADOW_CELLS_ROWS;
    const uint32_t lo[2] = {a->x < b->x ? a->x : b->x, a->y < b->y ? a->y : b->y};
    const uint32_t hi[2] = {a->x < b->x ? b->x : a->x, a->y < b->y ? b->y : a->y};
    IcoDrawCB cb = q->cb;
    cb.aux0[0] = (uint32_t)a->x | (uint32_t)a->y << 16;
    cb.aux0[1] = (uint32_t)b->x | (uint32_t)b->y << 16;
    cb.aux0[2] = a->z;
    cb.aux0[3] = (uint32_t)a->rgba[0] | (uint32_t)a->rgba[1] << 8 | (uint32_t)a->rgba[2] << 16 |
                 (uint32_t)a->rgba[3] << 24;
    cb.aux1[0] = cols | rows << 16;
    cb.aux1[3] =
        (uint32_t)RD_SHADOW_CELLS_MARGIN | (rd__shadow_cells_env(NULL) == 2 ? 1u << 16 : 0u);
    cb.uvRect[0] = a->u;
    cb.uvRect[1] = a->v;
    cb.uvRect[2] = b->u;
    cb.uvRect[3] = b->v;
    RhiCommandList cl = rd__replay_cl();
    rd__set_pipeline(cl, p, &k);
    rd__bind_uniform(cl, 0, q->frame);
    rhi_cmd_set_bind_group(cl, 2, q->g2);
    const unsigned n = q->nRects ? q->nRects : 1u;
    unsigned drawn = 0;
    for (unsigned i = 0; i < n; i++) {
        const RhiRect *rc = q->nRects ? &q->rects[i] : &q->sc;
        uint32_t area[4];
        if (!areaOf(rc, lo, hi, area)) {
            continue; /* the sprite does not reach the rectangle: nothing to draw */
        }
        cb.aux1[1] = area[0] | area[1] << 16;
        cb.aux1[2] = area[2] | area[3] << 16;
        rhi_cmd_set_scissor(cl, rc);
        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
        rd__replay_draw(cl, 6, 0, cols * rows);
        drawn++;
    }
    rhi_cmd_set_scissor(cl, &q->sc);
    if (s_sc.force == 1 && !s_sc.testing && (!sessionOn() || s_sc.cols)) {
        g_rdPerf.rowReplaced++; /* the bench's row drew it over its cells, or at its grid */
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
    if (!taken && !keptN) {
        return;
    }
    rd__log("shadow cells: %llu composites over their cells (%llu draws, %llu cells issued, each "
            "collapsed or drawn by the GPU), %llu drawn as before",
            (unsigned long long)taken, (unsigned long long)draws, (unsigned long long)cells,
            (unsigned long long)keptN);
}

void rd__shadow_cells_text(char *out, size_t size)
{
    snprintf(out, size,
             "shadow cells %s: %llu composites over cells (%llu draws, %llu cells), %llu as "
             "before (off %llu, test %llu, form %llu, pipe %llu)",
             rd__shadow_cells_on() ? "on" : "off", (unsigned long long)s_sc.taken,
             (unsigned long long)s_sc.draws, (unsigned long long)s_sc.cells,
             (unsigned long long)s_sc.kept, (unsigned long long)s_sc.why[RD_SCELL_WHY_OFF],
             (unsigned long long)s_sc.why[RD_SCELL_WHY_TEST],
             (unsigned long long)s_sc.why[RD_SCELL_WHY_FORM],
             (unsigned long long)s_sc.why[RD_SCELL_WHY_PIPE]);
}

void rd__shadow_cells_counts(uint64_t *taken, uint64_t *keptN, uint64_t *cells)
{
    *taken = s_sc.taken;
    *keptN = s_sc.kept;
    *cells = s_sc.cells;
}

/* ------------------------------------------------------------ the self-test
 *
 * rd_shadow_tile.c's frame at SCENE's size (variant 0: one caster's shadow
 * over part of the picture, the composite under DATE DATM 0 from SHADOW0, a
 * later DATE DATM 1 sprite), replayed with the cells off (testing 1), then
 * on (2), MSAA held off; SCENE read back whole and compared byte for byte.
 * It passes only where the on replay drew a composite over its cells (the
 * frame on a device that takes DATE by the stencil draws none: not run).
 * Nothing of its own is made but the twin's pipeline. */

static bool readScene(RdTargetRec *t, uint8_t *px, size_t size)
{
    return rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, size) &&
           !rhi_device_lost();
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
    uint8_t *ref = malloc(bytes), *got = malloc(bytes);
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    bool doneRef = false, doneGot = false;
    uint64_t taken = 0, cells = 0;
    if (ref && got) {
        s_sc.testing = 1;
        t->clearPending = k->clearPending = l->clearPending = 1;
        doneRef = rd__replay_frame(&f, 0, false) && readScene(t, ref, bytes);
        s_sc.testing = 2;
        const uint64_t t0 = s_sc.taken, c0 = s_sc.cells;
        t->clearPending = k->clearPending = l->clearPending = 1;
        doneGot = rd__replay_frame(&f, 0, false) && readScene(t, got, bytes);
        taken = s_sc.taken - t0;
        cells = s_sc.cells - c0;
    }
    s_sc.testing = 0;
    g_rd.msaaBlocked = wasBlocked;
    rd__frame_free(&f);
    t->clearPending = k->clearPending = l->clearPending = 1;
    rd__shadow_count_forget(); /* the count's target was WORK2 */
    bool pass = false;
    if (!doneRef || !doneGot) {
        snprintf(words, size, "not run: a replay or its readback could not be done");
    } else {
        size_t diff = 0, first = 0;
        for (size_t i = 0; i < bytes; i += 4u) {
            if (memcmp(ref + i, got + i, 4) != 0 && !diff++) {
                first = i / 4u;
            }
        }
        if (diff) {
            snprintf(words, size, "failed: SCENE differs at %zu of %zu texels, the first %zu %zu%s",
                     diff, bytes / 4u, first % t->tw, first / t->tw,
                     rd__shadow_cells_env(NULL) == 2 ? ", ICO_RD_SHADOW_CELLS=sabotage" : "");
        } else if (taken == 0) {
            snprintf(words, size, "not run: no composite was drawn over its cells");
        } else {
            pass = true;
            snprintf(words, size,
                     "passed: SCENE the same bytes over %zu texels, %llu composites over %llu "
                     "cells",
                     bytes / 4u, (unsigned long long)taken, (unsigned long long)cells);
        }
    }
    free(ref);
    free(got);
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
    char words[sizeof(s_sc.words)];
    const bool ok = rd__shadow_cells_selftest_variant(0, words, sizeof(words));
    s_sc.taken = run[0];
    s_sc.kept = run[1];
    s_sc.cells = run[2];
    s_sc.draws = run[3];
    memcpy(s_sc.why, why, sizeof(why));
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
