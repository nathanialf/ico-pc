/* rd_volume_bounds.c: the shadow volumes' closed groups drawn under the depth
 * bounds test (rd_volume_bounds.h says what, where and why it is exact). */
#include "rd_volume_bounds.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_perf_hooks.h" /* rd__perf_shadow_tris */
#include "rd_replay.h"
#include "rd_thread.h"       /* rd__stats_here */
#include "rd_volume_fs.h"    /* the shadow count's self-test frame's replay */
#include "rd_volume_pairs.h" /* the shared side quads left out first */
#include "rd_vol_empty.h"    /* the prisms that hold no scene point left out first */
#include "rd_volume_zfail.h" /* the strips counted on depth fail (its decision here) */

static struct {
    bool envRead;
    int env;   /* rd__volume_bounds_env */
    int force; /* -1, 0, 1 */
    int test;  /* 0 not run, 1 passed, 2 failed */
    char words[200];
    char stateSaid[320];
    bool testing; /* the self-test's replays */
    int testArm;  /* 0 bounds off, 1 on */
    bool firstSaid;
    /* the strip in flight (rd__volume_bounds_in .. _draw) */
    bool pending, planned;
    bool pairs, bounds; /* the strip's: cut its pairs, plan its groups */
    bool cutOnly;       /* planned: the cut strip as two lists (no groups) */
    IcoSpriteVertex *ring;
    uint32_t count[2];
    float scale;
    int32_t lim[4]; /* the corners' limit, 12.4 GS units (stripFits) */
    IcoSpriteVertex *buf;
    uint32_t cap; /* vertices */
    RdVbPlan plan;
    /* the run's */
    uint64_t strips, prisms, closed, groups, boundedTris, openTris;
    uint32_t testGroups; /* bounded groups drawn in the self-test's current replay */
} s_vb = {.force = -1};

/* the strips counted on depth fail (rd_volume_zfail.h): whether this strip
 * is planned for it, its closure before the pairs' cut, and its decision on
 * the vertices drawn (at the file's end) */
static bool zfTake(const RdStateBlock *st);
static void zfBefore(void);
static void zfAfter(void);

int rd__volume_bounds_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_VOLUME_BOUNDS"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

static void envRead(void)
{
    if (!s_vb.envRead) {
        s_vb.envRead = true;
        s_vb.env = rd__volume_bounds_env(NULL);
    }
}

bool rd__volume_bounds_wanted(void)
{
    envRead();
    if (s_vb.force >= 0) {
        return s_vb.force == 1;
    }
    return s_vb.env >= 1 || (s_vb.env < 0 && RD_VOLUME_BOUNDS_DEFAULT);
}

/* ICO_RD_VOLUME_BOUNDS_FAKE=1 (the tests' alone, on a device without the
 * feature: lavapipe): the plan, its order and its draws taken with the
 * volume keys as they are and no range set, so the glue is checked where
 * the test itself is not offered (dropping no fragment, the count is the
 * same by the order's commuting alone) */
static bool fake(void)
{
    static int f = -1;
    if (f < 0) {
        const char *e = getenv("ICO_RD_VOLUME_BOUNDS_FAKE");
        f = e && e[0] == '1';
    }
    return f == 1;
}

/* a Vulkan device that offers the test */
static bool offered(void)
{
    return g_rd.hasDevice && rhi_backend() == RHI_BACKEND_VULKAN && rhi_limits() &&
           (rhi_limits()->depthBounds || fake());
}

static bool real(void)
{
    return rhi_limits() && rhi_limits()->depthBounds;
}

bool rd__volume_bounds_on(void)
{
    return offered() && rd__volume_bounds_wanted() && s_vb.test == 1;
}

static void stateNote(void)
{
    char line[sizeof(s_vb.stateSaid)];
    const char *how = s_vb.force == 0   ? "the bench's variant: off"
                      : s_vb.force == 1 ? "the bench's variant: on"
                      : s_vb.env == 0   ? "ICO_RD_VOLUME_BOUNDS=0"
                      : s_vb.env == 1   ? "ICO_RD_VOLUME_BOUNDS=1"
                      : s_vb.env == 2   ? "ICO_RD_VOLUME_BOUNDS=sabotage"
                                        : (RD_VOLUME_BOUNDS_DEFAULT ? "the build's default"
                                                                    : "RD_VOLUME_BOUNDS_DEFAULT 0");
    if (!rd__volume_bounds_wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!offered()) {
        snprintf(line, sizeof(line), "off (%s): %s", how,
                 !g_rd.hasDevice                       ? "no device"
                 : rhi_backend() != RHI_BACKEND_VULKAN ? "under Vulkan alone"
                                                       : "the device does not offer depthBounds");
    } else if (s_vb.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_vb.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_vb.words[0] ? s_vb.words : "not run yet");
    }
    if (strcmp(line, s_vb.stateSaid) != 0) {
        snprintf(s_vb.stateSaid, sizeof(s_vb.stateSaid), "%s", line);
        rd__log("shadow volumes' depth bounds: %s", line);
    }
}

void rd__volume_bounds_force(int v)
{
    s_vb.force = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

int rd__volume_bounds_test_state(const char **words)
{
    if (words) {
        *words = s_vb.words[0] ? s_vb.words : "not run";
    }
    return s_vb.test;
}

void rd__volume_bounds_counts(uint64_t *strips, uint64_t *prisms, uint64_t *closed,
                              uint64_t *groups, uint64_t *boundedTris, uint64_t *openTris)
{
    *strips = s_vb.strips;
    *prisms = s_vb.prisms;
    *closed = s_vb.closed;
    *groups = s_vb.groups;
    *boundedTris = s_vb.boundedTris;
    *openTris = s_vb.openTris;
}

RdPipeKeyInt rd__volume_bounds_twin(const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    if (g_rd.hasDevice && !real()) {
        return t; /* the fake: the volume key as it is */
    }
    if (t.gs.program == RD_PROG_SHADOW_VOLUME) {
        if (t.gs.stencil == RD_STENCIL_INCR) {
            t.gs.stencil = RD_STENCIL_INCR_DB;
        } else if (t.gs.stencil == RD_STENCIL_DECR) {
            t.gs.stencil = RD_STENCIL_DECR_DB;
        } else if (rd__volume_zfail_bounded(t.gs.stencil)) {
            t.gs.stencil = rd__volume_zfail_bounded(t.gs.stencil); /* on depth fail */
        }
    }
    return t;
}

uint32_t rd__volume_bounds_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    n = rd__volume_zfail_keys(out, max, n); /* the depth-fail twins, bounded below */
    if (!offered() || !real() || !rd__volume_bounds_wanted()) {
        return n;
    }
    const uint32_t n0 = n;
    for (uint32_t i = 0; i < n0; i++) {
        const RdPipeKeyInt *k = &out[i];
        if (k->gs.program == RD_PROG_SHADOW_VOLUME && k->gs.ztst == RD_ZTST_GEQUAL &&
            (k->gs.stencil == RD_STENCIL_INCR || k->gs.stencil == RD_STENCIL_DECR ||
             rd__volume_zfail_bounded(k->gs.stencil))) {
            const RdPipeKeyInt t = rd__volume_bounds_twin(k);
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

/* the gates of rd_volume_bounds.h's "Where", the device's and the
 * self-test's aside */
static bool stripFits(const RdStateBlock *st, float *scale)
{
    const RdTargetRec *td = rd__target_rec(st->depth);
    if (!td || !td->withDepth || !st->ds.test.zte ||
        (st->ds.test.ztst != RD_ZTST_GEQUAL && st->ds.test.ztst != RD_ZTST_GREATER) ||
        td->zFormat != RD_ZFMT_32 || g_rd.passSamples > 1 || td->tw * 2u < td->w ||
        td->th * 2u < td->h) {
        return false;
    }
    *scale = rd__target_z_scale(st->depth);
    /* the corners within 8000 texels of the target's origin (the XYOFFSET
     * at 2048 - w / 2, 2048 - h / 2): rd_volume_bounds_plan.h */
    const int64_t ox = (2048 - (int64_t)td->w / 2) * 16, oy = (2048 - (int64_t)td->h / 2) * 16;
    const int64_t rx = 8000 * 16 * (int64_t)td->w / td->tw,
                  ry = 8000 * 16 * (int64_t)td->h / td->th;
    s_vb.lim[0] = (int32_t)(ox - rx);
    s_vb.lim[1] = (int32_t)(oy - ry);
    s_vb.lim[2] = (int32_t)(ox + rx);
    s_vb.lim[3] = (int32_t)(oy + ry);
    return true;
}

IcoSpriteVertex *rd__volume_bounds_in(const RdStateBlock *st, const uint32_t count[2],
                                      IcoSpriteVertex *ring)
{
    s_vb.pending = s_vb.planned = s_vb.cutOnly = false;
    /* the bounds stay out of the pairs' self-test, the pairs out of the
     * bounds' (each compares its own two arms) */
    const bool want = s_vb.testing                 ? s_vb.testArm == 1
                      : rd__volume_pairs_testing() ? false
                                                   : rd__volume_bounds_on();
    const uint32_t n = count[0] + count[1];
    rd__volume_zfail_strip_begin(); /* its place in the replay (rd_volume_zfail.c) */
    if (n < 3u * RD_VB_PRISM_TRIS || count[0] % 3u || count[1] % 3u) {
        return ring;
    }
    s_vb.bounds = want && offered() && stripFits(st, &s_vb.scale);
    s_vb.pairs = !s_vb.testing && rd__volume_pairs_want(st); /* rd_volume_pairs.c */
    const bool zf = zfTake(st);
    const bool ve = rd__vol_empty_want(st, count); /* rd_vol_empty.c */
    if (!s_vb.bounds && !s_vb.pairs && !zf && !ve) {
        return ring;
    }
    if (n > s_vb.cap) {
        const uint32_t cap = n + n / 2u;
        IcoSpriteVertex *b = realloc(s_vb.buf, (size_t)cap * sizeof(IcoSpriteVertex));
        if (!b) {
            return ring;
        }
        s_vb.buf = b;
        s_vb.cap = cap;
    }
    s_vb.pending = true;
    s_vb.ring = ring;
    s_vb.count[0] = count[0];
    s_vb.count[1] = count[1];
    return s_vb.buf;
}

void rd__volume_bounds_out(void)
{
    if (!s_vb.pending) {
        return;
    }
    s_vb.pending = false;
    /* the prisms an earlier measure found holding no scene point taken out
     * first (rd_vol_empty.c): the closure and the pairs see what is left */
    const bool ve = rd__vol_empty_strip(s_vb.buf, s_vb.count);
    zfBefore(); /* the closure on the strip as Shadow.c sent it, before the cut */
    if ((s_vb.pairs && rd__volume_pairs_cut(s_vb.buf, s_vb.count)) || ve) {
        /* pairs left out: some prisms lack faces, so no groups; the
         * two lists drawn by rd__volume_bounds_draw with their new counts */
        memcpy(s_vb.ring, s_vb.buf,
               (size_t)(s_vb.count[0] + s_vb.count[1]) * sizeof(IcoSpriteVertex));
        s_vb.planned = s_vb.cutOnly = true;
        zfAfter();
        return;
    }
    if (!s_vb.bounds) {
        memcpy(s_vb.ring, s_vb.buf,
               (size_t)(s_vb.count[0] + s_vb.count[1]) * sizeof(IcoSpriteVertex));
        zfAfter();
        return;
    }
    if (!rd_vb_plan(s_vb.buf, s_vb.count[0] / 3u, s_vb.count[1] / 3u, RD_VB_GROUPS, s_vb.lim,
                    &s_vb.plan, s_vb.ring)) {
        /* nothing written: the strip as converted */
        memcpy(s_vb.ring, s_vb.buf,
               (size_t)(s_vb.count[0] + s_vb.count[1]) * sizeof(IcoSpriteVertex));
        zfAfter();
        return;
    }
    s_vb.planned = true;
    zfAfter();
}

static void range(const RdVbGroup *g, float *lo, float *hi)
{
    const float dMin = rd__gs_depth(g->zMin, s_vb.scale), dMax = rd__gs_depth(g->zMax, s_vb.scale);
    rd_vb_bounds(dMin, dMax, lo, hi);
    if (s_vb.testing && s_vb.env == 2) {
        *hi = dMin; /* the sabotage: its upper bound at its least depth, unwidened */
    }
}

bool rd__volume_bounds_draw(RhiCommandList cl, const RdStateBlock *st, RhiFormat colorFmt,
                            RdUniform frameBG, RdUniform g1, RhiBindGroup g2)
{
    if (!s_vb.planned) {
        return false;
    }
    s_vb.planned = false;
    if (s_vb.cutOnly) {
        /* the cut strip: increments then decrements, as the replay's own loop */
        s_vb.cutOnly = false;
        uint32_t first = 0;
        for (int decr = 0; decr < 2; decr++) {
            const uint32_t count = s_vb.count[decr];
            if (count == 0) {
                continue;
            }
            const RdPipeKeyInt k = rd__volume_zfail_key(st, colorFmt, decr);
            const RhiPipeline pipe = rd__get_pipeline(&k);
            if (pipe.id) {
                rd__set_pipeline(cl, pipe, &k);
                rd__bind_uniform(cl, 0, frameBG);
                rd__bind_uniform(cl, 1, g1);
                rhi_cmd_set_bind_group(cl, 2, g2);
                rhi_cmd_set_stencil_ref(cl, 0);
                rd__replay_draw(cl, count, first, 1);
                rd__perf_shadow_tris(count / 3u);
                rd__stats_here()->draws++;
            }
            first += count;
        }
        return true;
    }
    const RdVbPlan *p = &s_vb.plan;
    if (!s_vb.testing) {
        s_vb.strips++;
        s_vb.prisms += p->prisms;
        s_vb.closed += p->closed;
    }
    for (int decr = 0; decr < 2; decr++) {
        if (s_vb.count[decr] == 0) {
            continue; /* as the replay's own loop: no key asked for an empty side */
        }
        const RdPipeKeyInt k = rd__volume_zfail_key(st, colorFmt, decr);
        const RdPipeKeyInt kb = rd__volume_bounds_twin(&k);
        bool bound = false;
        uint32_t tris = 0;
        /* the closed groups by the bounded key, each its range, then the
         * open triangles by the volume key as before */
        for (int pass = 0; pass < 2; pass++) {
            const RdPipeKeyInt *key = pass == 0 ? &kb : &k;
            RhiPipeline pipe = {0};
            bool set = false;
            for (uint32_t g = 0; g < p->groups; g++) {
                const RdVbGroup *gr = &p->group[g];
                const uint32_t first = decr ? gr->decFirst : gr->incFirst;
                const uint32_t count = decr ? gr->decCount : gr->incCount;
                if (gr->bounded != (pass == 0) || count == 0) {
                    continue;
                }
                if (!set) {
                    set = true;
                    pipe = rd__get_pipeline(key);
                    if (!pipe.id) {
                        break;
                    }
                    rd__set_pipeline(cl, pipe, key);
                    rd__bind_uniform(cl, 0, frameBG);
                    rd__bind_uniform(cl, 1, g1);
                    rhi_cmd_set_bind_group(cl, 2, g2);
                    rhi_cmd_set_stencil_ref(cl, 0);
                }
                if (pass == 0) {
                    float lo, hi;
                    range(gr, &lo, &hi);
                    if (real()) {
                        rhi_cmd_set_depth_bounds(cl, lo, hi);
                    } else if (s_vb.testing && s_vb.env == 2 && decr) {
                        continue; /* the fake's sabotage: the group's decrements left out */
                    }
                    bound = true;
                    if (s_vb.testing) {
                        s_vb.testGroups++;
                    } else {
                        s_vb.groups++;
                        s_vb.boundedTris += count / 3u;
                    }
                } else if (!s_vb.testing) {
                    s_vb.openTris += count / 3u;
                }
                rd__replay_draw(cl, count, first, 1);
                rd__stats_here()->draws++;
                tris += count / 3u;
            }
            if (set && !pipe.id && pass == 0) {
                /* no bounded pipeline: these groups by the volume key */
                for (uint32_t g = 0; g < p->groups; g++) {
                    const RdVbGroup *gr = &p->group[g];
                    const uint32_t count = decr ? gr->decCount : gr->incCount;
                    if (gr->bounded && count) {
                        const RhiPipeline q = rd__get_pipeline(&k);
                        if (q.id) {
                            rd__set_pipeline(cl, q, &k);
                            rd__bind_uniform(cl, 0, frameBG);
                            rd__bind_uniform(cl, 1, g1);
                            rhi_cmd_set_bind_group(cl, 2, g2);
                            rhi_cmd_set_stencil_ref(cl, 0);
                            rd__replay_draw(cl, count, decr ? gr->decFirst : gr->incFirst, 1);
                            rd__stats_here()->draws++;
                            tris += count / 3u;
                        }
                    }
                }
            }
        }
        if (tris) {
            rd__perf_shadow_tris(tris);
        }
        if (bound && !s_vb.testing && !s_vb.firstSaid) {
            s_vb.firstSaid = true;
            rd__log("shadow volumes' depth bounds: first bounded strip, frame %u: %u prisms, %u "
                    "closed in %u groups (reported once)",
                    g_rd.replayCounter, p->prisms, p->closed, p->groups - (p->openTris ? 1u : 0u));
        }
    }
    return true;
}

/* ------------------------------------------------------------ the self-test
 * 52 prisms over SCENE, Z GEQUAL against SCENE's depth cleared to ZC: in
 * front of it (every fragment passes), behind it (every one fails), across
 * it, and across it with one triangle's sign flipped (open: drawn without
 * bounds), 48 in an 8 x 6 grid and 4 screen-wide ones across it over them
 * all, at sub-pixel corners; replayed with the bounds off (arm 0) and on
 * (arm 1), the count read back at its GS size each time. */
#define VB_ZC 0x80000000u
#define VB_GRID_X 8
#define VB_GRID_Y 6
#define VB_BIG 4
#define VB_PRISMS (VB_GRID_X * VB_GRID_Y + VB_BIG)

static int32_t gsAt(uint32_t size, int32_t sixteenths)
{
    return (2048 - (int32_t)(size / 2)) * 16 + sixteenths;
}

/* prism p's six corners (1/16 GS pixels inside the frame), Z and kind */
static void prismOf(int p, uint32_t w, uint32_t h, int32_t x[6], int32_t y[6], uint32_t z[6],
                    int *kind)
{
    /* the top cap in a unit cell, then the bottom one moved down and right */
    static const float kTop[3][2] = {{0.10f, 0.10f}, {0.55f, 0.18f}, {0.15f, 0.50f}};
    static const float kMove[3][2] = {{0.30f, 0.40f}, {0.33f, 0.36f}, {0.28f, 0.42f}};
    float cx, cy, cw, ch;
    if (p < VB_GRID_X * VB_GRID_Y) {
        cw = (float)w * 16.0f / VB_GRID_X;
        ch = (float)h * 16.0f / VB_GRID_Y;
        cx = (float)(p % VB_GRID_X) * cw;
        cy = (float)(p / VB_GRID_X) * ch;
        *kind = p % 4;
    } else {
        const int b = p - VB_GRID_X * VB_GRID_Y;
        /* past the frame's edges (the bottom cap below and right of it) */
        cw = (float)w * 16.0f * (1.6f - 0.05f * (float)b);
        ch = (float)h * 16.0f * (1.5f - 0.04f * (float)b);
        cx = (float)w * 16.0f * (0.02f * (float)b - 0.2f);
        cy = (float)h * 16.0f * (0.03f * (float)b - 0.15f);
        *kind = 2;
    }
    for (int i = 0; i < 3; i++) {
        x[i] = gsAt(w, (int32_t)(cx + kTop[i][0] * cw) + 7);
        y[i] = gsAt(h, (int32_t)(cy + kTop[i][1] * ch) + 5);
        x[3 + i] = gsAt(w, (int32_t)(cx + (kTop[i][0] + kMove[i][0]) * cw) + 3);
        y[3 + i] = gsAt(h, (int32_t)(cy + (kTop[i][1] + kMove[i][1]) * ch) + 11);
    }
    const uint32_t j = (uint32_t)p * 0x01000193u & 0x00FFFFFFu; /* a little apart */
    uint32_t top, bottom;
    switch (*kind) {
    case 0: /* in front: every fragment passes */
        top = VB_ZC + 0x30000000u + j;
        bottom = VB_ZC + 0x20000000u + j;
        break;
    case 1: /* behind: every one fails */
        top = VB_ZC - 0x30000000u + j;
        bottom = VB_ZC - 0x40000000u + j;
        break;
    default: /* across */
        top = VB_ZC + 0x30000000u + j;
        bottom = VB_ZC - 0x30000000u + j;
        break;
    }
    for (int i = 0; i < 3; i++) {
        z[i] = top + (uint32_t)i * 0x10000u;
        z[3 + i] = bottom + (uint32_t)i * 0x10000u;
    }
}

static bool buildFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, uint32_t step)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    const uint8_t b0 = (uint8_t)(step == 8 ? 8 : 0);
    bool ok = rd__st_target(f, 3, scene, w, h);
    RdCmd *cl = ok ? rd__st_push(f, 3, RDC_CLEAR) : NULL; /* colour 0, depth VB_ZC */
    if (cl) {
        cl->u[0] = scene;
        cl->b[4] = 1;
        cl->u[1] = VB_ZC;
    }
    RdCmd *rc = NULL;
    ok = cl && rd__st_push(f, 3, RDC_TEXTURE_OFF) && rd__st_push1(f, 3, RDC_ABE, 0) &&
         rd__st_test(f, 3, RD_TEST_Z_GEQUAL) && rd__st_push1(f, 3, RDC_ZWRITE, RD_ZWRITE_OFF) &&
         (rc = rd__st_push(f, 3, RDC_SHADOW_RESET)) != NULL;
    if (!ok) {
        return false;
    }
    rc->b[0] = b0;
    /* rd_shadow_tris's form: the increments, then the decrements, each
     * vertex tagged with its triangle's place in the call (1-based) */
    const uint32_t nt = VB_PRISMS * RD_VB_PRISM_TRIS;
    RdScreenVtx *v = calloc((size_t)nt * 3u, sizeof(*v));
    if (!v) {
        return false;
    }
    bool incOf[VB_PRISMS * RD_VB_PRISM_TRIS];
    uint8_t corner[VB_PRISMS * RD_VB_PRISM_TRIS][3];
    int32_t xs[VB_PRISMS][6], ys[VB_PRISMS][6];
    uint32_t zs[VB_PRISMS][6];
    uint32_t nInc = 0;
    for (int p = 0; p < VB_PRISMS; p++) {
        int kind;
        prismOf(p, w, h, xs[p], ys[p], zs[p], &kind);
        rd_vb_prism(xs[p], ys[p], (p & 1) ? 1 : -1, &corner[p * RD_VB_PRISM_TRIS],
                    &incOf[p * RD_VB_PRISM_TRIS]);
        if (kind == 3) {
            incOf[p * RD_VB_PRISM_TRIS + 4] ^= 1; /* open: one sign flipped */
        }
        for (int k = 0; k < RD_VB_PRISM_TRIS; k++) {
            nInc += incOf[p * RD_VB_PRISM_TRIS + k];
        }
    }
    uint32_t at[2] = {0, nInc};
    for (uint32_t t = 0; t < nt; t++) {
        const int p = (int)(t / RD_VB_PRISM_TRIS);
        uint32_t *a = &at[incOf[t] ? 0 : 1];
        for (int j = 0; j < 3; j++) {
            RdScreenVtx *o = &v[*a * 3u + (uint32_t)j];
            const int c = corner[t][j];
            o->x = xs[p][c];
            o->y = ys[p][c];
            o->z = zs[p][c];
            o->q = 1.0f;
            const uint32_t tag = t + 1u;
            o->rgba[0] = (uint8_t)tag;
            o->rgba[1] = (uint8_t)(tag >> 8);
            o->rgba[2] = (uint8_t)(tag >> 16);
            o->rgba[3] = (uint8_t)(tag >> 24);
        }
        (*a)++;
    }
    const uint32_t bytes = nt * 3u * (uint32_t)sizeof(*v);
    const uint32_t off = rd__frame_payload(f, v, bytes);
    free(v);
    RdCmd *c = rd__st_push(f, 3, RDC_SHADOW_STRIP);
    if (!c) {
        return false;
    }
    c->b[0] = RD_SHADOW_TRIS;
    c->u[0] = nInc * 3u;
    c->u[1] = off;
    c->u[2] = bytes;
    c->u[3] = (nt - nInc) * 3u;
    RdCmd *rv = rd__st_push(f, 3, RDC_SHADOW_RESOLVE);
    if (rv) {
        rv->b[0] = b0;
    }
    return rv != NULL;
}

static size_t diffCount(const uint8_t *a, const uint8_t *b, size_t texels, size_t *first)
{
    size_t n = 0;
    *first = 0;
    for (size_t i = 0; i < texels; i++) {
        if (memcmp(&a[i * 4u], &b[i * 4u], 4) != 0 && !n++) {
            *first = i;
        }
    }
    return n;
}

bool rd__volume_bounds_selftest(void)
{
    envRead();
    s_vb.test = 0;
    s_vb.words[0] = '\0';
    if (!g_rd.inited || !offered() || !rd__volume_bounds_wanted()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    s_vb.test = 2;
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    RdTargetRec *t = scene ? rd__target_rec(scene) : NULL;
    if (!t || !t->withDepth || !t->color.id || !t->depth.id || t->format != RHI_FMT_RGBA8_UNORM) {
        snprintf(s_vb.words, sizeof(s_vb.words), "not run: no SCENE target to run it on");
        stateNote();
        return false;
    }
    /* the targets still owed their first clear: owed it again afterwards
     * (rd_volume_fs.c rd__volume_fs_selftest says why) */
    static uint32_t owed[RD_MAX_TARGETS];
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        const RdTargetRec *o = &g_rd.targets[i];
        owed[i] = o->live && o->clearPending ? o->color.id : 0u;
    }
    const uint32_t w = t->w, h = t->h;
    const size_t texels = (size_t)w * h, size = texels * 4u;
    uint8_t *px[2] = {malloc(size), malloc(size)};
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true; /* SCENE's colour is this count's target */
    uint32_t groups[2] = {0, 0};
    const char *err = NULL;
    static RdFrame f;
    memset(&f, 0, sizeof(f)); /* the last one was freed: nothing of it held */
    if (!px[0] || !px[1]) {
        err = "no memory for its readbacks";
    } else if (!buildFrame(&f, scene, w, h, rd__shadow_disc_step())) {
        err = "could not build its frame";
    } else {
        for (int arm = 0; arm < 2 && !err; arm++) {
            s_vb.testing = true;
            s_vb.testArm = arm;
            s_vb.testGroups = 0;
            const bool done = rd__shadow_selftest_replay(&f, scene, px[arm], size, w, h);
            groups[arm] = s_vb.testGroups;
            s_vb.testing = false;
            if (!done) {
                err = "replay or readback error";
            }
        }
    }
    rd__frame_free(&f);
    s_vb.testing = false;
    s_vb.pending = s_vb.planned = false;
    g_rd.msaaBlocked = wasBlocked;
    rd__shadow_count_forget(); /* the count's target was SCENE */
    t->clearPending = 1;       /* the next replay starts SCENE from its clear */
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *o = &g_rd.targets[i];
        if (owed[i] && o->live && o->color.id == owed[i]) {
            o->clearPending = 1;
        }
    }
    size_t first = 0, lit = 0;
    const size_t nd = err ? 0 : diffCount(px[0], px[1], texels, &first);
    if (!err) {
        for (size_t i = 0; i < texels; i++) {
            const uint8_t *q = &px[0][i * 4u];
            lit += (q[0] | q[1] | q[2] | q[3]) != 0; /* a texel the count reached */
        }
    }
    const bool sabotage = s_vb.env == 2;
    if (err) {
        snprintf(s_vb.words, sizeof(s_vb.words), "not run: %s", err);
    } else if (groups[1] == 0 || groups[0] != 0) {
        snprintf(s_vb.words, sizeof(s_vb.words),
                 "not run: the bounded groups not drawn as asked, %u with the bounds on, %u off",
                 groups[1], groups[0]);
    } else if (nd) {
        const uint8_t *a = &px[1][first * 4u], *b = &px[0][first * 4u];
        snprintf(s_vb.words, sizeof(s_vb.words), "failed at texel %zu", first);
        rd__log("shadow volumes' depth bounds: self-test failed: the count differs at %zu of %zu "
                "texels, the first (%zu,%zu): %02X%02X%02X%02X for %02X%02X%02X%02X%s",
                nd, texels, first % w, first / w, a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3],
                sabotage ? " (ICO_RD_VOLUME_BOUNDS=sabotage)" : "");
    } else if (lit == 0) {
        snprintf(s_vb.words, sizeof(s_vb.words),
                 "not run: the count is empty, the depth test did not act");
    } else {
        s_vb.test = 1;
        snprintf(s_vb.words, sizeof(s_vb.words),
                 "passed: the same count over %ux%u with %u bounded groups, %zu texels shadowed", w,
                 h, groups[1], lit);
    }
    free(px[0]);
    free(px[1]);
    stateNote();
    return s_vb.test == 1;
}

/* ------------------------------------- the strips counted on depth fail
 * (rd_volume_zfail.h): the closure of the strip as Shadow.c sent it (every
 * prism closed by rd_vb_plan's rules, the corners inside stripFits' limit),
 * taken before the pairs' cut; the decision on the vertices drawn */
static struct {
    bool take;
    const RdTargetRec *td;
    bool closed;
    uint32_t prisms;
    IcoSpriteVertex *out;
    uint32_t cap;
    RdVbPlan plan;
} s_zf;

static bool zfTake(const RdStateBlock *st)
{
    s_zf.take = false;
    s_zf.closed = false;
    s_zf.prisms = 0;
    /* not in the bounds' or the pairs' self-tests (each compares its own
     * arms), and the bounds' gates (stripFits: its limit for the plan) */
    if (s_vb.testing || rd__volume_pairs_testing() || !rd__volume_zfail_want()) {
        return false;
    }
    float scale;
    if (!stripFits(st, &scale)) {
        return false;
    }
    if (!s_vb.bounds) {
        s_vb.scale = scale;
    }
    s_zf.take = true;
    s_zf.td = rd__target_rec(st->depth);
    return true;
}

static void zfBefore(void)
{
    if (!s_zf.take) {
        return;
    }
    const uint32_t n = s_vb.count[0] + s_vb.count[1];
    if (n > s_zf.cap) {
        const uint32_t cap = n + n / 2u;
        IcoSpriteVertex *b = realloc(s_zf.out, (size_t)cap * sizeof(IcoSpriteVertex));
        if (!b) {
            s_zf.take = false;
            return;
        }
        s_zf.out = b;
        s_zf.cap = cap;
    }
    if (rd_vb_plan(s_vb.buf, s_vb.count[0] / 3u, s_vb.count[1] / 3u, 1u, s_vb.lim, &s_zf.plan,
                   s_zf.out)) {
        s_zf.prisms = s_zf.plan.prisms;
        s_zf.closed =
            s_zf.plan.prisms > 0 && s_zf.plan.closed == s_zf.plan.prisms && s_zf.plan.openTris == 0;
    }
}

static void zfAfter(void)
{
    if (!s_zf.take) {
        return;
    }
    s_zf.take = false;
    rd__volume_zfail_strip(s_zf.closed, s_zf.prisms, s_vb.ring, s_vb.count[0] + s_vb.count[1],
                           s_zf.td);
}
