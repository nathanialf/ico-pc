/* rd_glow_cells.c: the glow's paste over its live cells (what, why exact
 * and where: rd_glow_cells.h). */
#include "rd_glow_cells.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fx_straight.h" /* RdFxsView */
#include "rd_glow_straight.h"
#include "rd_internal.h"
#include "rd_lamps.h"    /* rd__lamps_boxes */
#include "rd_rc_words.h" /* RD_RC_DEFAULT_WORDS */
#include "rd_replay.h"

static const char *const kWhy[RD_GCELL_WHY_COUNT] = {
    "over its cells",
    "off",
    "its self-test has not passed",
    "not a LAMPS picture whose lamps' boxes are all known",
    "not the paste's inside entry, WORK2 not at SCENE's size, or the cells' area past 16 bits",
    "the twin's module or pipeline not made",
};

const char *rd__glow_cells_why_text(int why)
{
    return why >= 0 && why < RD_GCELL_WHY_COUNT ? kWhy[why] : "?";
}

enum { GC_NOT_RUN = 0, GC_PASSED = 1, GC_FAILED = 2 };

static struct {
    int env, asked, force, test;
    uint32_t cols, rows;
    char words[256];
    /* the taken inside: its pipeline, key and DrawCB */
    RhiPipeline pipe;
    RdPipeKeyInt key;
    IcoDrawCB cb;
    uint32_t n;
    uint64_t taken, kept, why[RD_GCELL_WHY_COUNT], cells;
    bool firstSaid, whySaid[RD_GCELL_WHY_COUNT];
} s_gc = {.env = -2, .asked = -1, .force = -1};

/* the 10 s block's (__atomic: the render thread adds, the window's line takes) */
static struct {
    uint64_t taken, kept, cells;
} s_blk;

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

int rd__glow_cells_env(const char *env)
{
    if (env == NULL) {
        if (s_gc.env == -2) {
            const char *w = getenv("ICO_RD_GLOW_CELLS"); /* the tests' word */
            s_gc.env = w ? rd__glow_cells_env(w) : -1;
        }
        return s_gc.env;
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

bool rd__glow_cells_asked(void)
{
    if (s_gc.asked < 0) {
        const int e = rd__glow_cells_env(NULL);
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_gc.asked = (e >= 1 || (e < 0 && RD_GLOW_CELLS_DEFAULT)) && !lost ? 1 : 0;
        rd__log("glow cells: %s (%s): the glow's paste's inside drawn as a grid of %ux%u cells "
                "in a lamps picture, a cell no bilinear tap of whose pixels reaches a WORK3 "
                "texel other than (0, 0, 0, 0) (%u texel margin) and that holds no lamp texel "
                "collapsed by the vertex shader; on where its self-test finds SCENE the same "
                "bytes both ways",
                s_gc.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0                  ? "ICO_RD_GLOW_CELLS=0"
                : e == 1                ? "ICO_RD_GLOW_CELLS=1"
                : e == 2                ? "ICO_RD_GLOW_CELLS=sabotage"
                : lost                  ? "the loss ladder: a start after a lost one"
                : RD_GLOW_CELLS_DEFAULT ? RD_RC_DEFAULT_WORDS
                                        : "the build's default",
                RD_GLOW_CELLS_COLS, RD_GLOW_CELLS_ROWS, RD_GLOW_CELLS_MARGIN);
    }
    return s_gc.asked != 0;
}

/* the run's own state, without the bench's force: asked and its self-test
 * passed */
static bool sessionOn(void)
{
    return rd__glow_cells_asked() && s_gc.test == GC_PASSED;
}

static int whyNow(void)
{
    if (s_gc.force >= 0) {
        return s_gc.force == 1 ? RD_GCELL_WHY_NONE : RD_GCELL_WHY_OFF;
    }
    if (!rd__glow_cells_asked()) {
        return RD_GCELL_WHY_OFF;
    }
    return s_gc.test == GC_PASSED ? RD_GCELL_WHY_NONE : RD_GCELL_WHY_TEST;
}

bool rd__glow_cells_on(void)
{
    return whyNow() == RD_GCELL_WHY_NONE;
}

void rd__glow_cells_force(int v)
{
    s_gc.force = v < 0 ? -1 : (v ? 1 : 0);
}

void rd__glow_cells_grid(uint32_t cols, uint32_t rows)
{
    s_gc.cols = cols > 255u ? 255u : cols;
    s_gc.rows = rows > 255u ? 255u : rows;
}

bool rd__glow_cells_offer(void)
{
    return g_rd.hasDevice && g_rd.vs[RD_VS_GLOW_CELLS].id != 0u;
}

void rd__glow_cells_set_test(int state, const char *words)
{
    s_gc.test = state == 1 ? GC_PASSED : (state == 2 ? GC_FAILED : GC_NOT_RUN);
    snprintf(s_gc.words, sizeof(s_gc.words), "%s", words ? words : "");
}

int rd__glow_cells_test_state(const char **words)
{
    if (words) {
        *words = s_gc.words[0] ? s_gc.words : "not run";
    }
    return s_gc.test;
}

/* ------------------------------------------------------------ the arithmetic */

uint32_t rd_glow_cells_edge(uint32_t lo, uint32_t hi, uint32_t k, uint32_t n)
{
    return lo + ((hi - lo) * k) / n;
}

/* the cell of n over [lo, hi] holding GS place g (clamped), then one wider */
static int cellOf(double g, uint32_t lo, uint32_t hi, uint32_t n, int widen)
{
    const double c = floor((g - (double)lo) * (double)n / ((double)hi - (double)lo)) + widen;
    return c < 0.0 ? 0 : (c > (double)(n - 1u) ? (int)(n - 1u) : (int)c);
}

uint32_t rd_glow_cells_box_word(const int32_t box[4], const uint32_t area[4], uint32_t cols,
                                uint32_t rows, const double o[2], const double k[2])
{
    if (box[2] <= box[0] || box[3] <= box[1]) {
        return 0x0000FFFFu;
    }
    const int x0 = cellOf(o[0] + k[0] * box[0], area[0], area[2], cols, -1);
    const int x1 = cellOf(o[0] + k[0] * box[2], area[0], area[2], cols, 1);
    const int y0 = cellOf(o[1] + k[1] * box[1], area[1], area[3], rows, -1);
    const int y1 = cellOf(o[1] + k[1] * box[3], area[1], area[3], rows, 1);
    return (uint32_t)x0 | (uint32_t)y0 << 8 | (uint32_t)x1 << 16 | (uint32_t)y1 << 24;
}

/* ------------------------------------------------------------ the draws */

static bool insideFs(uint8_t fs)
{
    return fs == RD_FS_PL_PASTE || fs == (uint8_t)rd__glow_straight_fs(RD_GLS_PASTE);
}

uint32_t rd__glow_cells_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!rd__glow_cells_asked() || !g_rd.vs[RD_VS_GLOW_CELLS].id) {
        return n;
    }
    const uint32_t n0 = n;
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        if (insideFs(out[i].fs) && out[i].vs == RD_VS_FX_RECT && out[i].gs.msaa <= 1u) {
            RdPipeKeyInt t = out[i];
            t.vs = (uint8_t)RD_VS_GLOW_CELLS;
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

static void kept(int why)
{
    s_gc.kept++;
    s_gc.why[why]++;
    blkAdd(&s_blk.kept, 1);
    if (why != RD_GCELL_WHY_OFF && !(why == RD_GCELL_WHY_TEST && s_gc.test == GC_NOT_RUN) &&
        !s_gc.whySaid[why]) {
        s_gc.whySaid[why] = true;
        rd__log("glow cells: the paste's inside drawn whole: %s (command %u, frame %u; reported "
                "once for this reason)",
                kWhy[why], g_rdStoreOrd, g_rd.replayCounter);
    }
}

bool rd__glow_cells_take(const IcoDrawCB *cb, const RdPipeKeyInt *kb, RhiRect inside,
                         const RdFxsView *v, const RdTargetRec *tc)
{
    int why = whyNow();
    if (why != RD_GCELL_WHY_NONE) {
        if (s_gc.force == 0 && sessionOn()) {
            g_rdPerf.rowReplaced++; /* the bench's row turned it to its whole draw */
        }
        kept(why);
        return false;
    }
    RhiRect boxes[RD_GLOW_CELLS_BOXES];
    const int nb = rd__lamps_boxes(boxes, RD_GLOW_CELLS_BOXES);
    const RdTargetRec *t2 = rd__target_rec(rd_target(RD_TARGET_WORK2).id);
    if (nb < 0) {
        kept(RD_GCELL_WHY_PLAN);
        return false;
    }
    if (!kb || !insideFs(kb->fs) || kb->vs != RD_VS_FX_RECT || !tc || !t2 || t2->tw != tc->tw ||
        t2->th != tc->th) {
        kept(RD_GCELL_WHY_FORM);
        return false;
    }
    IcoDrawCB out;
    uint32_t n = 0;
    if (!rd__glow_cells_cb(cb, inside, v, boxes, nb, rd__glow_cells_env(NULL) == 2, &out, &n)) {
        kept(RD_GCELL_WHY_FORM);
        return false;
    }
    RdPipeKeyInt key = *kb;
    key.vs = (uint8_t)RD_VS_GLOW_CELLS;
    const RhiPipeline p = g_rd.vs[RD_VS_GLOW_CELLS].id ? rd__get_pipeline(&key) : (RhiPipeline){0};
    if (!p.id) {
        kept(RD_GCELL_WHY_PIPE);
        return false;
    }
    if (s_gc.force == 1 && (!sessionOn() || s_gc.cols)) {
        g_rdPerf.rowReplaced++; /* the bench's row drew it over its cells, or at its grid */
    }
    s_gc.cb = out;
    s_gc.pipe = p;
    s_gc.key = key;
    s_gc.n = n;
    s_gc.taken++;
    s_gc.cells += s_gc.n;
    blkAdd(&s_blk.taken, 1);
    blkAdd(&s_blk.cells, s_gc.n);
    if (!s_gc.firstSaid) {
        s_gc.firstSaid = true;
        rd__log("glow cells: the first paste's inside over its cells (command %u, frame %u, %ux%u "
                "cells over %ux%u at %d,%d, %d lamp boxes); reported once",
                g_rdStoreOrd, g_rd.replayCounter, out.aux0[0] & 255u, (out.aux0[0] >> 8) & 255u,
                inside.w, inside.h, inside.x, inside.y, nb);
    }
    return true;
}

bool rd__glow_cells_cb(const IcoDrawCB *cb, RhiRect inside, const RdFxsView *v,
                       const RhiRect *boxes, int nb, bool sabotage, IcoDrawCB *out, uint32_t *n)
{
    /* the cells' area: the inside's GS 12.4 box (fx_sprite_ps's block of
       texel t: origin 16 + 16 (t + vpo) / scale), a GS pixel wider each
       side so every pixel of the scissor lies in a cell */
    if (!(v->sx > 0.0f) || !(v->sy > 0.0f)) {
        return false;
    }
    const double o[2] = {(double)v->originX * 16.0 + 16.0 * (double)v->vpo / (double)v->sx,
                         (double)v->originY * 16.0};
    const double k[2] = {16.0 / (double)v->sx, 16.0 / (double)v->sy};
    const double lx = floor(o[0] + k[0] * inside.x) - 16.0;
    const double ly = floor(o[1] + k[1] * inside.y) - 16.0;
    const double hx = ceil(o[0] + k[0] * ((double)inside.x + inside.w)) + 16.0;
    const double hy = ceil(o[1] + k[1] * ((double)inside.y + inside.h)) + 16.0;
    if (lx < 0.0 || ly < 0.0 || hx > 65535.0 || hy > 65535.0) {
        return false;
    }
    const uint32_t cols = s_gc.cols ? s_gc.cols : RD_GLOW_CELLS_COLS;
    const uint32_t rows = s_gc.rows ? s_gc.rows : RD_GLOW_CELLS_ROWS;
    const uint32_t area[4] = {(uint32_t)lx, (uint32_t)ly, (uint32_t)hx, (uint32_t)hy};
    uint32_t bw[RD_GLOW_CELLS_BOXES];
    for (int i = 0; i < RD_GLOW_CELLS_BOXES; i++) {
        bw[i] = 0x0000FFFFu;
        if (i < nb) {
            const int32_t b[4] = {boxes[i].x, boxes[i].y, boxes[i].x + (int32_t)boxes[i].w,
                                  boxes[i].y + (int32_t)boxes[i].h};
            bw[i] = rd_glow_cells_box_word(b, area, cols, rows, o, k);
        }
    }
    *out = *cb;
    out->aux0[0] = cols | rows << 8 | RD_GLOW_CELLS_MARGIN << 16 | (uint32_t)sabotage << 24;
    out->aux0[1] = area[0] | area[1] << 16;
    out->aux0[2] = area[2] | area[3] << 16;
    out->aux0[3] = bw[0];
    out->mode[1] = bw[1]; /* neither inside entry reads g_mode.yz */
    out->mode[2] = bw[2];
    *n = cols * rows;
    return true;
}

void rd__glow_cells_issue(const Replay *r, RhiCommandList cl, RhiBindGroup g2, RhiRect inside)
{
    rd__set_pipeline(cl, s_gc.pipe, &s_gc.key);
    rd__bind_uniform(cl, 0, r->frameBG);
    rd__bind_uniform(cl, 1, rd__draw_group(&s_gc.cb));
    rhi_cmd_set_bind_group(cl, 2, g2);
    rhi_cmd_set_scissor(cl, &inside);
    rd__replay_draw(cl, 6, 0, s_gc.n);
}

/* ------------------------------------------------------------ the lines */

void rd__glow_cells_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t keptN = __atomic_exchange_n(&s_blk.kept, 0, __ATOMIC_RELAXED);
    const uint64_t cells = __atomic_exchange_n(&s_blk.cells, 0, __ATOMIC_RELAXED);
    if (!taken && !keptN) {
        return;
    }
    rd__log("glow cells: %llu pastes' insides over their cells (%llu cells issued: issued, not "
            "collapsed, the vertex shader's verdict is not read back here), %llu drawn whole",
            (unsigned long long)taken, (unsigned long long)cells, (unsigned long long)keptN);
}

void rd__glow_cells_text(char *out, size_t size)
{
    snprintf(out, size,
             "glow cells %s: %llu pastes over cells (%llu cells), %llu whole (off %llu, test "
             "%llu, plan %llu, form %llu, pipe %llu)",
             rd__glow_cells_on() ? "on" : "off", (unsigned long long)s_gc.taken,
             (unsigned long long)s_gc.cells, (unsigned long long)s_gc.kept,
             (unsigned long long)s_gc.why[RD_GCELL_WHY_OFF],
             (unsigned long long)s_gc.why[RD_GCELL_WHY_TEST],
             (unsigned long long)s_gc.why[RD_GCELL_WHY_PLAN],
             (unsigned long long)s_gc.why[RD_GCELL_WHY_FORM],
             (unsigned long long)s_gc.why[RD_GCELL_WHY_PIPE]);
}

void rd__glow_cells_counts(uint64_t *cells, uint64_t *whole, uint64_t *issued)
{
    *cells = s_gc.taken;
    *whole = s_gc.kept;
    *issued = s_gc.cells;
}
