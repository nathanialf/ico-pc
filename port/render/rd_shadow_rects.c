/* rd_shadow_rects.c: the shadow count and composites drawn over a few
 * rectangles inside the volumes' box (rd_shadow_rects.h says what, why and
 * why exact; docs/port/WORK_BUFFERS.md "The shadows over the volumes'
 * rectangles").
 *
 *   rd_sr_grid_*, rd_srect_bands, rd_srect_texels  the geometry, pure (the CPU test)
 *   rd__shadow_rects_tri, _count_set, _count_scissors  the count's bands
 *                   (rd_shadow_box.c's strips and count box; rd_shadow_one.c)
 *   rd__shadow_rects_made, _find, _level_*  each target's rectangles a replay
 *   rd__shadow_rects_comp_set, _comp_scissors, _comp_drawn  a composite's
 *                   bands (rd_shadow_box.c), in texels (rd_replay.c doScreen),
 *                   drawn (rd_replay.c flushScreenRun)
 *   rd__shadow_rects_selftest  rd_shadow_tile.c's two-caster frame off and
 *                   on, byte for byte (the file's end)
 *
 * Nothing here is made on the device: the draws are the count's and the
 * composites' own, each scissored once a rectangle. */
#include "rd_shadow_rects.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_check_record.h" /* the self-test's verdict kept between starts */
#include "rd_lamps.h"        /* rd__lamps_lowres_on */
#include "rd_replay.h"       /* ScreenRun's rectangles */
#include "rd_shadow_tile.h"  /* rd__shadow_tile_build_frame (the self-test's frame) */

_Static_assert(RD_SRECT_MAX <= 255, "a run's rectangle count is a byte");
_Static_assert(sizeof(((ScreenRun *)0)->rects) / sizeof(RhiRect) == RD_SRECT_MAX,
               "rd_replay.h ScreenRun.rects holds RD_SRECT_MAX");

/* ------------------------------------------------------------ the geometry */

void rd_srect_grid_init(RdSrectGrid *g, uint32_t w, uint32_t h)
{
    g->w = w;
    g->h = h;
    g->cols = (w + RD_SRECT_TILE - 1u) / RD_SRECT_TILE;
    g->rows = (h + RD_SRECT_TILE - 1u) / RD_SRECT_TILE;
    g->ok = w > 0u && h > 0u && g->cols <= RD_SRECT_GRID_COLS && g->rows <= RD_SRECT_GRID_ROWS;
    g->any = 0;
    if (g->ok) {
        memset(g->bits, 0, (size_t)g->rows * sizeof(g->bits[0]));
    }
}

void rd_srect_grid_mark(RdSrectGrid *g, RdSbBox b)
{
    if (!g->ok || b.empty) {
        return;
    }
    b = rd_sb_clip(b, g->w, g->h);
    if (b.empty) {
        return;
    }
    const uint32_t c0 = (uint32_t)b.x0 / RD_SRECT_TILE, c1 = (uint32_t)b.x1 / RD_SRECT_TILE;
    const uint32_t r0 = (uint32_t)b.y0 / RD_SRECT_TILE, r1 = (uint32_t)b.y1 / RD_SRECT_TILE;
    const uint32_t w0 = c0 / 64u, w1 = c1 / 64u;
    for (uint32_t r = r0; r <= r1; r++) {
        for (uint32_t k = w0; k <= w1; k++) {
            const uint32_t lo = k == w0 ? c0 % 64u : 0u, hi = k == w1 ? c1 % 64u : 63u;
            const uint64_t m =
                (hi == 63u ? ~0ull : ((1ull << (hi + 1u)) - 1ull)) & ~((1ull << lo) - 1ull);
            g->bits[r][k] |= m;
        }
    }
    g->any = 1;
}

bool rd_srect_grid_has(const RdSrectGrid *g, uint32_t col, uint32_t row)
{
    return g->ok && col < g->cols && row < g->rows &&
           ((g->bits[row][col / 64u] >> (col % 64u)) & 1u);
}

/* the marks' first and last tile along each line (a row, or a column when
 * cols): -1 for a line without one */
static void lineSpans(const RdSrectGrid *g, bool cols, int32_t *lo, int32_t *hi, uint32_t *n)
{
    const uint32_t words = (g->cols + 63u) / 64u;
    if (!cols) {
        *n = g->rows;
        for (uint32_t r = 0; r < g->rows; r++) {
            lo[r] = hi[r] = -1;
            for (uint32_t k = 0; k < words; k++) {
                if (g->bits[r][k]) {
                    if (lo[r] < 0) {
                        lo[r] = (int32_t)(k * 64u) + __builtin_ctzll(g->bits[r][k]);
                    }
                    hi[r] = (int32_t)(k * 64u) + 63 - __builtin_clzll(g->bits[r][k]);
                }
            }
        }
        return;
    }
    *n = g->cols;
    for (uint32_t c = 0; c < g->cols; c++) {
        lo[c] = hi[c] = -1;
    }
    for (uint32_t r = 0; r < g->rows; r++) {
        for (uint32_t k = 0; k < words; k++) {
            uint64_t m = g->bits[r][k];
            while (m) {
                const uint32_t c = k * 64u + (uint32_t)__builtin_ctzll(m);
                m &= m - 1ull;
                if (lo[c] < 0) {
                    lo[c] = (int32_t)r;
                }
                hi[c] = (int32_t)r;
            }
        }
    }
}

/* the dynamic programme over the lines with a mark (idx[0..m)): at most kmax
 * runs, each one span; the runs' starts into start[0..j), j returned, the
 * cost (tiles) into *cost */
static unsigned bandsOf(const int32_t *lo, const int32_t *hi, const uint32_t *idx, uint32_t m,
                        unsigned kmax, uint32_t *start, uint64_t *cost)
{
    static uint64_t best[RD_SRECT_MAX + 1][RD_SRECT_GRID_COLS + 1];
    static uint16_t cut[RD_SRECT_MAX + 1][RD_SRECT_GRID_COLS + 1];
    const uint64_t inf = ~0ull;
    for (unsigned j = 0; j <= kmax; j++) {
        for (uint32_t i = 0; i <= m; i++) {
            best[j][i] = inf;
        }
    }
    best[0][0] = 0;
    for (unsigned j = 1; j <= kmax; j++) {
        for (uint32_t i = 1; i <= m; i++) {
            int32_t mn = lo[idx[i - 1]], mx = hi[idx[i - 1]];
            for (uint32_t a = i; a-- > 0;) {
                mn = lo[idx[a]] < mn ? lo[idx[a]] : mn;
                mx = hi[idx[a]] > mx ? hi[idx[a]] : mx;
                if (best[j - 1][a] == inf) {
                    continue;
                }
                const uint64_t c =
                    best[j - 1][a] + (uint64_t)(idx[i - 1] - idx[a] + 1u) * (uint64_t)(mx - mn + 1);
                if (c < best[j][i]) {
                    best[j][i] = c;
                    cut[j][i] = (uint16_t)a;
                }
            }
        }
    }
    unsigned jb = 1;
    for (unsigned j = 2; j <= kmax; j++) {
        jb = best[j][m] < best[jb][m] ? j : jb;
    }
    *cost = best[jb][m];
    unsigned j = jb;
    uint32_t i = m;
    while (j > 0 && i > 0) {
        const uint32_t a = cut[j][i];
        start[j - 1] = a;
        i = a;
        j--;
    }
    return jb;
}

static unsigned bandsAxis(const RdSrectGrid *g, bool cols, unsigned kmax, RdSbBox *out,
                          uint64_t *cost)
{
    static int32_t lo[RD_SRECT_GRID_COLS], hi[RD_SRECT_GRID_COLS];
    static uint32_t idx[RD_SRECT_GRID_COLS];
    uint32_t n = 0, m = 0;
    lineSpans(g, cols, lo, hi, &n);
    for (uint32_t i = 0; i < n; i++) {
        if (lo[i] >= 0) {
            idx[m++] = i;
        }
    }
    if (m == 0) {
        return 0;
    }
    if (kmax > m) {
        kmax = m;
    }
    uint32_t start[RD_SRECT_MAX];
    const unsigned nb = bandsOf(lo, hi, idx, m, kmax, start, cost);
    const int32_t T = RD_SRECT_TILE;
    for (unsigned b = 0; b < nb; b++) {
        const uint32_t a = start[b], e = b + 1 < nb ? start[b + 1] : m; /* lines idx[a..e) */
        int32_t mn = lo[idx[a]], mx = hi[idx[a]];
        for (uint32_t i = a; i < e; i++) {
            mn = lo[idx[i]] < mn ? lo[idx[i]] : mn;
            mx = hi[idx[i]] > mx ? hi[idx[i]] : mx;
        }
        const int32_t l0 = (int32_t)idx[a] * T, l1 = ((int32_t)idx[e - 1] + 1) * T - 1;
        const int32_t s0 = mn * T, s1 = (mx + 1) * T - 1;
        const RdSbBox box = cols ? (RdSbBox){l0, s0, l1, s1, 0} : (RdSbBox){s0, l0, s1, l1, 0};
        out[b] = rd_sb_clip(box, g->w, g->h);
    }
    return nb;
}

unsigned rd_srect_bands(const RdSrectGrid *g, unsigned kmax, RdSbBox *out, bool *byRows)
{
    if (!g->ok || !g->any || kmax == 0) {
        return 0;
    }
    kmax = kmax > RD_SRECT_MAX ? RD_SRECT_MAX : kmax;
    RdSbBox r[RD_SRECT_MAX], c[RD_SRECT_MAX];
    uint64_t cr = 0, cc = 0;
    const unsigned nr = bandsAxis(g, false, kmax, r, &cr);
    const unsigned nc = bandsAxis(g, true, kmax, c, &cc);
    /* the fewer tiles; on a tie the fewer bands, then rows */
    const bool rows = cr < cc || (cr == cc && nr <= nc);
    *byRows = rows;
    memcpy(out, rows ? r : c, (rows ? nr : nc) * sizeof(RdSbBox));
    return rows ? nr : nc;
}

/* an edge outward as rd__gs_rect_texels takes it: the first texel of pixel
 * p (lo), the last texel of pixel p (hi) */
static int32_t outLo(float s, float o, int32_t p, bool crop)
{
    return crop ? (int32_t)floorf((float)p * s - o) : (int32_t)((float)p * s);
}

static int32_t outHi(float s, float o, int32_t p, bool crop)
{
    return crop ? (int32_t)ceilf(((float)(p + 1) * s - o) - 0.001f) - 1
                : (int32_t)((float)(p + 1) * s + 0.999f) - 1;
}

/* a shared edge at pixel boundary p (between p - 1 and p): the first texel
 * whose centre lies at or past it */
static int32_t centre(float s, float o, int32_t p)
{
    return (int32_t)ceilf(((float)p * s - o) - 0.5f);
}

unsigned rd_srect_texels(const RdSbBox *b, unsigned n, bool byRows, float sx, float sy, float ox,
                         uint32_t w, uint32_t h, uint32_t tw, uint32_t th, RhiRect *out)
{
    unsigned k = 0;
    const bool unit = sx == 1.0f && sy == 1.0f;
    for (unsigned i = 0; i < n; i++) {
        const RdSbBox c = rd_sb_clip(b[i], w, h);
        if (c.empty) {
            continue;
        }
        int32_t x0 = c.x0, y0 = c.y0, x1 = c.x1, y1 = c.y1;
        if (!unit) {
            const bool crop = ox > 0.0f;
            x0 = outLo(sx, ox, c.x0, crop);
            x1 = outHi(sx, ox, c.x1, crop);
            y0 = outLo(sy, 0.0f, c.y0, false);
            y1 = outHi(sy, 0.0f, c.y1, false);
            /* the edges this band shares with the band before and after it
             * along the band axis: split at the texels' centres */
            const RdSbBox *p = i > 0 ? &b[i - 1] : NULL, *q = i + 1 < n ? &b[i + 1] : NULL;
            if (byRows) {
                if (p && !p->empty && p->y1 + 1 == c.y0) {
                    y0 = centre(sy, 0.0f, c.y0);
                }
                if (q && !q->empty && c.y1 + 1 == q->y0) {
                    y1 = centre(sy, 0.0f, q->y0) - 1;
                }
            } else {
                if (p && !p->empty && p->x1 + 1 == c.x0) {
                    x0 = centre(sx, ox, c.x0);
                }
                if (q && !q->empty && c.x1 + 1 == q->x0) {
                    x1 = centre(sx, ox, q->x0) - 1;
                }
            }
        }
        x0 = x0 < 0 ? 0 : x0;
        y0 = y0 < 0 ? 0 : y0;
        x1 = x1 > (int32_t)tw - 1 ? (int32_t)tw - 1 : x1;
        y1 = y1 > (int32_t)th - 1 ? (int32_t)th - 1 : y1;
        if (x1 < x0 || y1 < y0) {
            continue;
        }
        out[k++] = (RhiRect){x0, y0, (uint32_t)(x1 - x0 + 1), (uint32_t)(y1 - y0 + 1)};
    }
    return k;
}

/* ------------------------------------------------------------ the state */

enum { SR_NOT_RUN = 0, SR_PASSED = 1, SR_NOT = 2 };

static const char *const kWhy[RD_SRECT_WHY_COUNT] = {
    [RD_SRECT_WHY_NONE] = "over its rectangles",
    [RD_SRECT_WHY_OFF] = "off (ICO_RD_SHADOW_RECTS=0, the loss ladder or the "
                         "bench's variant)",
    [RD_SRECT_WHY_TEST] = "its self-test has not passed",
    [RD_SRECT_WHY_SET] = "no rectangles of its level this replay (their count drawn whole, or more "
                         "than a composite takes)",
    [RD_SRECT_WHY_FORM] =
        "the shadow tiles' forms, a draw split into its passes, MSAA, or a target "
        "too large",
};

static const char *const kShort[RD_SRECT_WHY_COUNT] = {"rects", "off", "self-test", "set", "form"};

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not decided */
    int force; /* the bench's: -1 none, 0, 1 */
    int test;  /* SR_* */
    char words[240];
    int testing; /* the self-test's replays: 1 off, 2 on, 0 none */
    /* the count of this replay (reset .. count_set) */
    bool active;
    uint32_t replay;
    RdSrectGrid grid;
    bool countSet;
    uint32_t countReplay;
    unsigned nCount;
    RhiRect count[RD_SRECT_MAX];
    uint64_t countPendTexels, countPendBox;

    /* each target's rectangles this replay */
    struct {
        uint32_t target, ord;
        uint16_t n;
        RdSbBox r[RD_SRECT_SET];
    } made[16];

    unsigned nMade;
    uint32_t madeReplay;
    /* the level being drawn */
    uint32_t levelOrd, levelReplay;
    unsigned nLevel;
    RdSbBox level[RD_SRECT_SET];
    /* the composite being drawn */
    uint32_t compOrd, compReplay;
    unsigned nComp;
    bool compRows, compSet;
    RdSbBox comp[RD_SRECT_MAX];
    RdSrectGrid compGrid;
    /* the run's counts */
    uint64_t counts, countRects, countTexels, countBox, comps, compRects, compTexels, compBox,
        compAll, why[RD_SRECT_WHY_COUNT];
    bool firstSaid, whySaid[RD_SRECT_WHY_COUNT];
    /* the composite's texels before the draw (comp_scissors) for comp_drawn */
    uint64_t pendTexels, pendBox, pendAll;
} s_sr = {.env = -2, .asked = -1, .force = -1, .levelOrd = UINT32_MAX, .compOrd = UINT32_MAX};

/* the 10 s block's (__atomic: the render thread adds, the window's line takes) */
static struct {
    uint64_t counts, countTexels, countBox, comps, compRects, compTexels, compBox, compAll,
        why[RD_SRECT_WHY_COUNT];
} s_blk;

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

int rd__shadow_rects_env(const char *env)
{
    if (env == NULL) {
        if (s_sr.env == -2) {
            const char *w = getenv("ICO_RD_SHADOW_RECTS"); /* the tests' word */
            s_sr.env = w ? rd__shadow_rects_env(w) : -1;
        }
        return s_sr.env;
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

bool rd__shadow_rects_asked(void)
{
    if (s_sr.asked < 0) {
        const int e = rd__shadow_rects_env(NULL);
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_sr.asked = (e >= 1 || (e < 0 && RD_SHADOW_RECTS_DEFAULT)) && !lost ? 1 : 0;
        rd__log("shadow rects: %s (%s): the shadow count and its composites drawn once a "
                "rectangle of the volumes' own boxes (at most %d, scissored draws of the same "
                "vertices) inside the volumes' box; the same bytes",
                s_sr.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0   ? "ICO_RD_SHADOW_RECTS=0"
                : e == 1 ? "ICO_RD_SHADOW_RECTS=1"
                : e == 2 ? "ICO_RD_SHADOW_RECTS=sabotage"
                : lost   ? "the loss ladder: a start after a lost one"
                         : "the build's default, on in a release",
                RD_SRECT_MAX);
    }
    return s_sr.asked != 0;
}

static int whyNow(void)
{
    if (s_sr.testing) {
        return s_sr.testing == 2 ? RD_SRECT_WHY_NONE : RD_SRECT_WHY_OFF;
    }
    const bool asked = s_sr.force >= 0 ? s_sr.force == 1 : rd__shadow_rects_asked();
    if (!asked) {
        return RD_SRECT_WHY_OFF;
    }
    return s_sr.test == SR_PASSED ? RD_SRECT_WHY_NONE : RD_SRECT_WHY_TEST;
}

bool rd__shadow_rects_on(void)
{
    return whyNow() == RD_SRECT_WHY_NONE;
}

void rd__shadow_rects_force(int v)
{
    s_sr.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__shadow_rects_test_state(const char **words)
{
    if (words) {
        *words = s_sr.words[0] ? s_sr.words : "not run";
    }
    return s_sr.test;
}

void rd__shadow_rects_whole(int why)
{
    if (why <= RD_SRECT_WHY_NONE || why >= RD_SRECT_WHY_COUNT) {
        return;
    }
    s_sr.why[why]++;
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_SRECT_WHY_OFF && !(why == RD_SRECT_WHY_TEST && s_sr.test == SR_NOT_RUN) &&
        !s_sr.testing && !s_sr.whySaid[why]) {
        s_sr.whySaid[why] = true;
        rd__log("shadow rects: a composite drawn over its box: %s (command %u, frame %u; "
                "reported once for this reason)",
                kWhy[why], g_rdStoreOrd, g_rd.replayCounter);
    }
}

/* ------------------------------------------------------------ the count */

void rd__shadow_rects_reset(void)
{
    s_sr.active = rd__shadow_rects_on();
    s_sr.replay = g_rd.replayCounter;
    s_sr.grid.ok = 0;
    s_sr.grid.w = s_sr.grid.h = 0;
    s_sr.countSet = false;
    s_sr.nCount = 0;
}

void rd__shadow_rects_tri(RdSbBox b, uint32_t w, uint32_t h)
{
    if (!s_sr.active || s_sr.replay != g_rd.replayCounter) {
        return;
    }
    if (s_sr.grid.w == 0) {
        rd_srect_grid_init(&s_sr.grid, w, h);
    } else if (s_sr.grid.w != w || s_sr.grid.h != h) {
        s_sr.grid.ok = 0; /* strips of another size: the box alone */
    }
    rd_srect_grid_mark(&s_sr.grid, b);
}

static uint64_t boxArea(RdSbBox b)
{
    return b.empty ? 0u : (uint64_t)(b.x1 - b.x0 + 1) * (uint64_t)(b.y1 - b.y0 + 1);
}

unsigned rd__shadow_rects_count_set(RdSbBox box, uint32_t w, uint32_t h)
{
    s_sr.countSet = false;
    s_sr.nCount = 0;
    if (!s_sr.active || s_sr.replay != g_rd.replayCounter || box.empty || !s_sr.grid.ok ||
        s_sr.grid.w != w || s_sr.grid.h != h) {
        return 0;
    }
    RdSbBox b[RD_SRECT_MAX];
    bool rows = true;
    const unsigned n = rd_srect_bands(&s_sr.grid, RD_SRECT_MAX, b, &rows);
    uint64_t texels = 0;
    for (unsigned i = 0; i < n; i++) {
        /* the bands cut to the box (every mark lies inside it) */
        RdSbBox c = b[i];
        c.x0 = c.x0 < box.x0 ? box.x0 : c.x0;
        c.y0 = c.y0 < box.y0 ? box.y0 : c.y0;
        c.x1 = c.x1 > box.x1 ? box.x1 : c.x1;
        c.y1 = c.y1 > box.y1 ? box.y1 : c.y1;
        if (c.x1 < c.x0 || c.y1 < c.y0) {
            continue;
        }
        s_sr.count[s_sr.nCount++] =
            (RhiRect){c.x0, c.y0, (uint32_t)(c.x1 - c.x0 + 1), (uint32_t)(c.y1 - c.y0 + 1)};
        texels += boxArea(c);
    }
    if (s_sr.nCount == 0) {
        return 0;
    }
    s_sr.countSet = true;
    s_sr.countReplay = g_rd.replayCounter;
    s_sr.countPendTexels = texels;
    s_sr.countPendBox = boxArea(box);
    return s_sr.nCount;
}

void rd__shadow_rects_count_drawn(unsigned n)
{
    s_sr.counts++;
    s_sr.countRects += n;
    s_sr.countTexels += s_sr.countPendTexels;
    s_sr.countBox += s_sr.countPendBox;
    blkAdd(&s_blk.counts, 1);
    blkAdd(&s_blk.countTexels, s_sr.countPendTexels);
    blkAdd(&s_blk.countBox, s_sr.countPendBox);
}

unsigned rd__shadow_rects_count_scissors(RhiRect *out)
{
    if (!s_sr.countSet || s_sr.countReplay != g_rd.replayCounter) {
        return 0;
    }
    memcpy(out, s_sr.count, s_sr.nCount * sizeof(RhiRect));
    return s_sr.nCount;
}

/* ------------------------------------------------------------ the sets */

static void madeReset(void)
{
    if (s_sr.madeReplay != g_rd.replayCounter) {
        s_sr.madeReplay = g_rd.replayCounter;
        s_sr.nMade = 0;
    }
}

void rd__shadow_rects_made(uint32_t target, uint32_t ord, const RdSbBox *r, unsigned n)
{
    madeReset();
    unsigned at = s_sr.nMade;
    for (unsigned i = 0; i < s_sr.nMade; i++) {
        if (s_sr.made[i].target == target) {
            at = i; /* a later write of the target replaces it */
            break;
        }
    }
    if (at == s_sr.nMade) {
        if (s_sr.nMade >= sizeof(s_sr.made) / sizeof(s_sr.made[0])) {
            return; /* none kept: its consumers draw their box */
        }
        s_sr.nMade++;
    }
    n = n > RD_SRECT_SET ? 0u : n; /* more than kept: none (the box) */
    s_sr.made[at].target = target;
    s_sr.made[at].ord = ord;
    s_sr.made[at].n = (uint16_t)(r ? n : 0u);
    if (r && n) {
        memcpy(s_sr.made[at].r, r, n * sizeof(RdSbBox));
    }
}

unsigned rd__shadow_rects_find(uint32_t target, uint32_t ord, RdSbBox *out)
{
    madeReset();
    for (unsigned i = 0; i < s_sr.nMade; i++) {
        if (s_sr.made[i].target == target && s_sr.made[i].ord == ord) {
            memcpy(out, s_sr.made[i].r, s_sr.made[i].n * sizeof(RdSbBox));
            return s_sr.made[i].n;
        }
    }
    return 0;
}

void rd__shadow_rects_level_set(const RdSbBox *r, unsigned n)
{
    s_sr.levelOrd = g_rdStoreOrd;
    s_sr.levelReplay = g_rd.replayCounter;
    s_sr.nLevel = r && n <= RD_SRECT_SET ? n : 0u;
    if (s_sr.nLevel) {
        memcpy(s_sr.level, r, n * sizeof(RdSbBox));
    }
}

unsigned rd__shadow_rects_level_get(RdSbBox *out)
{
    if (s_sr.levelOrd != g_rdStoreOrd || s_sr.levelReplay != g_rd.replayCounter) {
        return 0;
    }
    memcpy(out, s_sr.level, s_sr.nLevel * sizeof(RdSbBox));
    return s_sr.nLevel;
}

/* ------------------------------------------------------------ the composites */

void rd__shadow_rects_comp_set(const RdSbBox *mapped, unsigned n, RdSbBox box, uint32_t w,
                               uint32_t h)
{
    s_sr.compOrd = g_rdStoreOrd;
    s_sr.compReplay = g_rd.replayCounter;
    s_sr.compSet = false;
    s_sr.nComp = 0;
    if (!mapped || n == 0 || box.empty) {
        return;
    }
    rd_srect_grid_init(&s_sr.compGrid, w, h);
    if (!s_sr.compGrid.ok) {
        return;
    }
    for (unsigned i = 0; i < n; i++) {
        rd_srect_grid_mark(&s_sr.compGrid, mapped[i]);
    }
    RdSbBox b[RD_SRECT_MAX];
    bool rows = true;
    const unsigned nb = rd_srect_bands(&s_sr.compGrid, RD_SRECT_MAX, b, &rows);
    for (unsigned i = 0; i < nb; i++) {
        /* cut to the box: every mapped rectangle lies inside it; a band cut
           away keeps its place (an empty band shares no edge) */
        RdSbBox c = b[i];
        c.x0 = c.x0 < box.x0 ? box.x0 : c.x0;
        c.y0 = c.y0 < box.y0 ? box.y0 : c.y0;
        c.x1 = c.x1 > box.x1 ? box.x1 : c.x1;
        c.y1 = c.y1 > box.y1 ? box.y1 : c.y1;
        c.empty = c.x1 < c.x0 || c.y1 < c.y0;
        s_sr.comp[s_sr.nComp++] = c;
    }
    s_sr.compRows = rows;
    s_sr.compSet = nb > 0;
}

unsigned rd__shadow_rects_comp_scissors(const RdTargetRec *tc, const RhiRect *sc, RhiRect *out)
{
    s_sr.pendTexels = s_sr.pendBox = s_sr.pendAll = 0;
    const int why = whyNow();
    if (why != RD_SRECT_WHY_NONE) {
        rd__shadow_rects_whole(why);
        return 0;
    }
    if (s_sr.compOrd != g_rdStoreOrd || s_sr.compReplay != g_rd.replayCounter || !s_sr.compSet ||
        !tc || tc->sx < 1.0f || tc->sy < 1.0f) {
        rd__shadow_rects_whole(RD_SRECT_WHY_SET);
        return 0;
    }
    RhiRect t[RD_SRECT_MAX];
    const unsigned nt = rd_srect_texels(s_sr.comp, s_sr.nComp, s_sr.compRows, tc->sx, tc->sy,
                                        tc->ox, tc->w, tc->h, tc->tw, tc->th, t);
    unsigned k = 0;
    uint64_t texels = 0;
    for (unsigned i = 0; i < nt; i++) {
        /* each cut to the draw's scissor (its box's texels) */
        const int64_t x0 = t[i].x > sc->x ? t[i].x : sc->x, y0 = t[i].y > sc->y ? t[i].y : sc->y;
        const int64_t ax = (int64_t)t[i].x + t[i].w, bx = (int64_t)sc->x + sc->w;
        const int64_t ay = (int64_t)t[i].y + t[i].h, by = (int64_t)sc->y + sc->h;
        const int64_t x1 = ax < bx ? ax : bx, y1 = ay < by ? ay : by;
        if (x1 <= x0 || y1 <= y0) {
            continue;
        }
        out[k] = (RhiRect){(int32_t)x0, (int32_t)y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0)};
        texels += (uint64_t)out[k].w * out[k].h;
        k++;
    }
    if (k == 0) {
        /* no rectangle inside the draw's scissor: drawn over it as before
           (the same nothing) */
        rd__shadow_rects_whole(RD_SRECT_WHY_FORM);
        return 0;
    }
    if (rd__shadow_rects_env(NULL) == 2 && k >= 1) {
        /* the sabotage: the largest rectangle left out (a caster's shadow
           lost: the self-test's bytes differ) */
        unsigned big = 0;
        for (unsigned i = 1; i < k; i++) {
            big = (uint64_t)out[i].w * out[i].h > (uint64_t)out[big].w * out[big].h ? i : big;
        }
        texels -= (uint64_t)out[big].w * out[big].h;
        if (k > 1) {
            out[big] = out[k - 1];
            k--;
        } else {
            out[0].w = out[0].w / 2u;
        }
    }
    s_sr.pendTexels = texels;
    s_sr.pendBox = (uint64_t)sc->w * sc->h;
    s_sr.pendAll = (uint64_t)tc->tw * tc->th;
    return k;
}

void rd__shadow_rects_comp_drawn(unsigned n)
{
    s_sr.comps++;
    s_sr.compRects += n;
    s_sr.compTexels += s_sr.pendTexels;
    s_sr.compBox += s_sr.pendBox;
    s_sr.compAll += s_sr.pendAll;
    blkAdd(&s_blk.comps, 1);
    blkAdd(&s_blk.compRects, n);
    blkAdd(&s_blk.compTexels, s_sr.pendTexels);
    blkAdd(&s_blk.compBox, s_sr.pendBox);
    blkAdd(&s_blk.compAll, s_sr.pendAll);
    if (!s_sr.firstSaid && !s_sr.testing) {
        s_sr.firstSaid = true;
        rd__log("shadow rects: the first composite over its rectangles (command %u, frame %u, "
                "%u rectangles, %llu of the box's %llu texels); reported once",
                g_rdStoreOrd, g_rd.replayCounter, n, (unsigned long long)s_sr.pendTexels,
                (unsigned long long)s_sr.pendBox);
    }
    s_sr.pendTexels = s_sr.pendBox = s_sr.pendAll = 0;
}

/* ------------------------------------------------------------ the lines */

static double pct(uint64_t a, uint64_t b)
{
    return b ? 100.0 * (double)a / (double)b : 0.0;
}

void rd__shadow_rects_line(void)
{
    const uint64_t counts = __atomic_exchange_n(&s_blk.counts, 0, __ATOMIC_RELAXED);
    const uint64_t ct = __atomic_exchange_n(&s_blk.countTexels, 0, __ATOMIC_RELAXED);
    const uint64_t cb = __atomic_exchange_n(&s_blk.countBox, 0, __ATOMIC_RELAXED);
    const uint64_t comps = __atomic_exchange_n(&s_blk.comps, 0, __ATOMIC_RELAXED);
    const uint64_t rects = __atomic_exchange_n(&s_blk.compRects, 0, __ATOMIC_RELAXED);
    const uint64_t tt = __atomic_exchange_n(&s_blk.compTexels, 0, __ATOMIC_RELAXED);
    const uint64_t tb = __atomic_exchange_n(&s_blk.compBox, 0, __ATOMIC_RELAXED);
    const uint64_t ta = __atomic_exchange_n(&s_blk.compAll, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_SRECT_WHY_COUNT], whole = 0;
    for (int i = 0; i < RD_SRECT_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
        whole += w[i];
    }
    if (counts + comps + whole == 0 || (counts + comps == 0 && whole == w[RD_SRECT_WHY_OFF])) {
        return; /* no shadow drawn, or every composite off by choice */
    }
    char why[200];
    size_t at = 0;
    why[0] = '\0';
    for (int i = 1; i < RD_SRECT_WHY_COUNT && at < sizeof(why); i++) {
        if (!w[i]) {
            continue;
        }
        const int k = snprintf(why + at, sizeof(why) - at, "%s%llu %s", at ? ", " : "",
                               (unsigned long long)w[i], kShort[i]);
        at += k > 0 && (size_t)k < sizeof(why) - at ? (size_t)k : 0;
    }
    fprintf(stderr,
            "window: shadow rects: %llu counts over %.0f %% of their box; %llu of %llu shadow "
            "composites over their rectangles (%.1f a composite, %.0f %% of their box's texels, "
            "%.0f %% of the whole target's) | over the box: %s\n",
            (unsigned long long)counts, pct(ct, cb), (unsigned long long)comps,
            (unsigned long long)(comps + whole), comps ? (double)rects / (double)comps : 0.0,
            pct(tt, tb), pct(tt, ta), why[0] ? why : "none");
}

void rd__shadow_rects_text(char *out, size_t size)
{
    const char *words = NULL;
    (void)rd__shadow_rects_test_state(&words);
    uint64_t whole = 0;
    for (int i = 1; i < RD_SRECT_WHY_COUNT; i++) {
        whole += s_sr.why[i];
    }
    snprintf(out, size,
             "shadow rects %s (self-test %s): %llu counts over %llu rectangles (%llu of %llu "
             "texels), %llu composites over %llu rectangles (%llu of %llu texels, %llu the "
             "targets'), %llu over their box",
             rd__shadow_rects_on() ? "on" : "off", words, (unsigned long long)s_sr.counts,
             (unsigned long long)s_sr.countRects, (unsigned long long)s_sr.countTexels,
             (unsigned long long)s_sr.countBox, (unsigned long long)s_sr.comps,
             (unsigned long long)s_sr.compRects, (unsigned long long)s_sr.compTexels,
             (unsigned long long)s_sr.compBox, (unsigned long long)s_sr.compAll,
             (unsigned long long)whole);
}

void rd__shadow_rects_counts(uint64_t *counts, uint64_t *comps, uint64_t *rects, uint64_t *texels,
                             uint64_t *boxTexels)
{
    if (counts) {
        *counts = s_sr.counts;
    }
    if (comps) {
        *comps = s_sr.comps;
    }
    if (rects) {
        *rects = s_sr.compRects;
    }
    if (texels) {
        *texels = s_sr.compTexels;
    }
    if (boxTexels) {
        *boxTexels = s_sr.compBox;
    }
}

/* ------------------------------------------------------------ the self-test
 * rd_shadow_tile.c's frame at SCENE's size, variant 1: a ground whose top
 * half's alpha MSB is set, two volumes at opposite corners (the count's box
 * the whole picture), SHADOW0 from the count, one composite under DATE DATM
 * 0 from SHADOW0, a later DATE DATM 1 sprite.  Replayed with the rectangles
 * off (s_sr.testing 1), then on (2), MSAA held off; SCENE read back whole and
 * compared byte for byte; on variant 1 the on replay must have drawn the
 * count and the composite over rectangles of fewer texels than their box
 * (variants 0, one caster, and 2, none: the bytes alone).  Nothing of its
 * own is made: the frame's pipelines are the shadow's (the off replay makes
 * them before the on replay draws). */

static bool readScene(RdTargetRec *t, uint8_t *px, size_t size)
{
    return rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, size) &&
           !rhi_device_lost();
}

bool rd__shadow_rects_selftest_variant(int variant, char *words, size_t size)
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
    uint64_t counts = 0, comps = 0, cTex = 0, cBox = 0, kTex = 0, kBox = 0;
    if (ref && got) {
        s_sr.testing = 1;
        t->clearPending = k->clearPending = l->clearPending = 1;
        doneRef = rd__replay_frame(&f, 0, false) && readScene(t, ref, bytes);
        s_sr.testing = 2;
        const uint64_t c0 = s_sr.counts, p0 = s_sr.comps, ct0 = s_sr.compTexels, cb0 = s_sr.compBox,
                       kt0 = s_sr.countTexels, kb0 = s_sr.countBox;
        t->clearPending = k->clearPending = l->clearPending = 1;
        doneGot = rd__replay_frame(&f, 0, false) && readScene(t, got, bytes);
        counts = s_sr.counts - c0;
        comps = s_sr.comps - p0;
        cTex = s_sr.compTexels - ct0;
        cBox = s_sr.compBox - cb0;
        kTex = s_sr.countTexels - kt0;
        kBox = s_sr.countBox - kb0;
    }
    s_sr.testing = 0;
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
                     rd__shadow_rects_env(NULL) == 2 ? ", ICO_RD_SHADOW_RECTS=sabotage" : "");
        } else if (variant == 1 && (counts == 0 || comps == 0 || kTex >= kBox || cTex >= cBox)) {
            snprintf(words, size,
                     "not run: the count and the composite were not drawn over rectangles of "
                     "fewer texels than their box (%llu counts, %llu of %llu texels; %llu "
                     "composites, %llu of %llu)",
                     (unsigned long long)counts, (unsigned long long)kTex, (unsigned long long)kBox,
                     (unsigned long long)comps, (unsigned long long)cTex, (unsigned long long)cBox);
        } else {
            pass = true;
            snprintf(words, size,
                     "passed: SCENE the same bytes over %zu texels, %llu counts over %llu of their "
                     "box's %llu texels, %llu composites over %llu of %llu",
                     bytes / 4u, (unsigned long long)counts, (unsigned long long)kTex,
                     (unsigned long long)kBox, (unsigned long long)comps, (unsigned long long)cTex,
                     (unsigned long long)cBox);
        }
    }
    free(ref);
    free(got);
    return pass;
}

static bool srFail(const char *words)
{
    s_sr.test = SR_NOT;
    snprintf(s_sr.words, sizeof(s_sr.words), "%s", words);
    rd__log("shadow rects: off for the run (self-test %s): the count and composites over their box",
            s_sr.words);
    return false;
}

/* the self-test's record (rd_check_record.h): its word, its inputs (SCENE's
   size and the blend's form; the shadow paths its frame draws through are the
   checks before it, in the key's digest) */
static const char *const kSrWords[] = {"ICO_RD_SHADOW_RECTS", NULL};

static bool srSelftestRun(void)
{
    s_sr.test = SR_NOT_RUN;
    s_sr.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !rd__shadow_rects_asked()) {
        return true; /* not asked here: nothing to check */
    }
    char inputs[120], date[48], detail[16];
    const RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    snprintf(inputs, sizeof(inputs), "SCENE %ux%u, %s", sc ? sc->tw : 0u, sc ? sc->th : 0u,
             g_rd.noDual ? "two-pass blend" : "dual-source blend");
    const int rec = rd__ckr_lookup("shadow rects", kSrWords, inputs, date, sizeof(date), detail,
                                   sizeof(detail));
    if (rec != RD_CKR_RUN) {
        char was[sizeof(s_sr.words)];
        snprintf(was, sizeof(was), "%s on %s under %s, not rerun",
                 rec == RD_CKR_PASSED ? "passed" : "failed", date, rd__ckr_version());
        if (rec == RD_CKR_FAILED) {
            return srFail(was);
        }
        s_sr.test = SR_PASSED;
        snprintf(s_sr.words, sizeof(s_sr.words), "%s", was);
        rd__log("shadow rects: on (self-test %s)", s_sr.words);
        return true;
    }
    char words[sizeof(s_sr.words)];
    if (!rd__shadow_rects_selftest_variant(1, words, sizeof(words))) {
        if (strncmp(words, "failed", 6) == 0) {
            rd__ckr_store("shadow rects", kSrWords, inputs, false, "-");
        }
        return srFail(words);
    }
    rd__ckr_store("shadow rects", kSrWords, inputs, true, "-");
    s_sr.test = SR_PASSED;
    snprintf(s_sr.words, sizeof(s_sr.words), "%s", words);
    rd__log("shadow rects: on (self-test %s)", s_sr.words);
    return true;
}

/* The check's own draws are not the run's: the run's counts and the 10 s
 * block's are put back as they were before it (a refused check left its count and composite in --stats: rd_shadow_rects_ab_sabotage read 1 and 1). */
bool rd__shadow_rects_selftest(void)
{
    const uint64_t run[9] = {s_sr.counts,     s_sr.countRects, s_sr.countTexels,
                             s_sr.countBox,   s_sr.comps,      s_sr.compRects,
                             s_sr.compTexels, s_sr.compBox,    s_sr.compAll};
    uint64_t why[RD_SRECT_WHY_COUNT];
    memcpy(why, s_sr.why, sizeof(why));
    const uint64_t blk[8] = {__atomic_load_n(&s_blk.counts, __ATOMIC_RELAXED),
                             __atomic_load_n(&s_blk.countTexels, __ATOMIC_RELAXED),
                             __atomic_load_n(&s_blk.countBox, __ATOMIC_RELAXED),
                             __atomic_load_n(&s_blk.comps, __ATOMIC_RELAXED),
                             __atomic_load_n(&s_blk.compRects, __ATOMIC_RELAXED),
                             __atomic_load_n(&s_blk.compTexels, __ATOMIC_RELAXED),
                             __atomic_load_n(&s_blk.compBox, __ATOMIC_RELAXED),
                             __atomic_load_n(&s_blk.compAll, __ATOMIC_RELAXED)};
    const bool ok = srSelftestRun();
    s_sr.counts = run[0];
    s_sr.countRects = run[1];
    s_sr.countTexels = run[2];
    s_sr.countBox = run[3];
    s_sr.comps = run[4];
    s_sr.compRects = run[5];
    s_sr.compTexels = run[6];
    s_sr.compBox = run[7];
    s_sr.compAll = run[8];
    memcpy(s_sr.why, why, sizeof(why));
    __atomic_store_n(&s_blk.counts, blk[0], __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.countTexels, blk[1], __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.countBox, blk[2], __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.comps, blk[3], __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.compRects, blk[4], __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.compTexels, blk[5], __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.compBox, blk[6], __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.compAll, blk[7], __ATOMIC_RELAXED);
    return ok;
}
