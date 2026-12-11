/* rd_volume_zfail.c: the shadow volumes counted where the depth test fails
 * (rd_volume_zfail.h says what, where and why it is exact). */
#include "rd_volume_zfail.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_perf_hooks.h"         /* rd__perf_shadow_tris */
#include "rd_replay.h"             /* rd__replay_draw */
#include "rd_thread.h"             /* rd__stats_here */
#include "rd_volume_bounds.h"      /* rd__volume_bounds_draw */
#include "rd_try_rows.h"           /* the bench's rows (RD_TR_V124_VOL_ZFAIL, _ZFAIL_AUTO) */
#include "rd_volume_bounds_plan.h" /* rd_vb_prism */
#include "rd_volume_fs.h"          /* the shadow count's self-test frame's replay */
#include "rhi_ledger.h"            /* g_rhiLedgerLayers: the tool's own queries */

/* the queries of one strip: passing at RD_VZF_Q0 + 2 k, rasterised (the
 * tool's exact count) at + 1 */
#define VZ_QUERIES (RD_VZF_Q0 + 2u * RD_VZF_STRIPS)

typedef struct VzRec {
    uint32_t ord;    /* the strip's place in its replay */
    uint64_t raster; /* the CPU's area of its triangles inside the target, samples */
    uint32_t prisms; /* its prisms (0: not Shadow.c's) */
    uint8_t closed;  /* every prism closed */
    uint8_t fail;    /* drawn on depth fail */
    uint8_t exact;   /* the rasterised count by a query (the tool) */
} VzRec;

static struct {
    bool envRead;
    int env;  /* rd__volume_zfail_env */
    int test; /* 0 not run, 1 passed, 2 failed */
    char words[200];
    char stateSaid[640];
    bool testing;
    int testArm;
    uint32_t testFail, testRefused; /* the current arm's strips on depth fail, open ones refused */
    /* the strip in flight (rd__volume_zfail_strip .. rd__volume_strip_draw) */
    bool cur;
    uint32_t curN;      /* vertices drawn */
    uint32_t curOrd;    /* its place in the replay (RD_VZF_STRIPS: past the table) */
    uint64_t curRaster; /* the CPU's area */
    uint32_t curPrisms;
    bool curClosed, curDecided;
    uint32_t ordReplay; /* the replay the places count in (+1) */
    uint32_t ordNext;
    bool queryOpen;
    /* AUTO: the last measured choice by place, -1 not measured */
    int8_t fav[RD_VZF_STRIPS];

    /* the records of each frame slot, read when the slot comes round */
    struct {
        uint32_t replay; /* g_rd.replayCounter + 1 of its replay, 0 none */
        uint32_t n;
        VzRec rec[RD_VZF_STRIPS];
    } slot[RHI_FRAMES_IN_FLIGHT];

    bool measure;  /* the word count: every strip measured exactly */
    bool prepared; /* the queries' range widened (rhi_occlusion_prepare) */
    bool firstSaid;
} s_vz;

/* the 10 s line's block */
static struct {
    uint64_t strips, proven, fails, measured, wPass, wFail;
} s_blk;

int rd__volume_zfail_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_VOLUME_ZFAIL"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 3;
    }
    if (strcmp(e, "count") == 0) {
        return 4;
    }
    if (strcmp(e, "auto") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

static void envRead(void)
{
    if (!s_vz.envRead) {
        s_vz.envRead = true;
        s_vz.env = rd__volume_zfail_env(NULL);
        s_vz.measure = s_vz.env == 4; /* every strip measured, on depth pass */
        memset(s_vz.fav, -1, sizeof(s_vz.fav));
    }
}

/* the bench's rows (and the tests' ICO_RD_TRY_ROW) first */
static int rowMode(void)
{
    const int k = rd__tr_forced();
    return k == RD_TR_V124_VOL_ZFAIL        ? RD_VZF_ALL
           : k == RD_TR_V124_VOL_ZFAIL_AUTO ? RD_VZF_AUTO
                                            : -1;
}

int rd__volume_zfail_mode(void)
{
    envRead();
    const int row = rowMode();
    if (row >= 0) {
        return row;
    }
    switch (s_vz.env) {
    case 0:
        return RD_VZF_OFF;
    case 1:
    case 3:
        return RD_VZF_ALL;
    case 2:
        return RD_VZF_AUTO;
    default:
        return RD_VOLUME_ZFAIL_DEFAULT ? RD_VZF_ALL : RD_VZF_OFF;
    }
}

/* Vulkan's precise sample counts (AUTO's measurement) */
static bool precise(void)
{
    return g_rd.hasDevice && rhi_occlusion_supported() && rhi_limits() &&
           rhi_limits()->occlusionPrecise;
}

static const char *modeWords(int m)
{
    return m == RD_VZF_ALL    ? "every proven strip"
           : m == RD_VZF_AUTO ? "the strips the count favours"
                              : "none";
}

static void stateNote(void)
{
    char line[sizeof(s_vz.stateSaid)];
    const int m = rd__volume_zfail_mode();
    const char *how = rowMode() >= 0            ? "the bench's row"
                      : s_vz.env == 0           ? "ICO_RD_VOLUME_ZFAIL=0"
                      : s_vz.env == 1           ? "ICO_RD_VOLUME_ZFAIL=1"
                      : s_vz.env == 2           ? "ICO_RD_VOLUME_ZFAIL=auto"
                      : s_vz.env == 3           ? "ICO_RD_VOLUME_ZFAIL=sabotage"
                      : s_vz.env == 4           ? "ICO_RD_VOLUME_ZFAIL=count: every strip measured"
                      : RD_VOLUME_ZFAIL_DEFAULT ? "the build's default"
                                                : "the build's default: off until priced";
    if (m == RD_VZF_OFF) {
        snprintf(line, sizeof(line), "off (%s%s%s)", how, s_vz.words[0] ? "; self-test " : "",
                 s_vz.words);
    } else if (s_vz.test == 1) {
        snprintf(line, sizeof(line), "on: %s (%s%s; self-test %s)", modeWords(m), how,
                 m == RD_VZF_AUTO && !precise()
                     ? "; no sample count on this backend: every strip stays on depth pass"
                     : "",
                 s_vz.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_vz.words[0] ? s_vz.words : "not run yet");
    }
    if (strcmp(line, s_vz.stateSaid) != 0) {
        snprintf(s_vz.stateSaid, sizeof(s_vz.stateSaid), "%s", line);
        rd__log("shadow volumes on depth fail: %s", line);
    }
}

int rd__volume_zfail_test_state(const char **words)
{
    if (words) {
        *words = s_vz.words[0] ? s_vz.words : "not run";
    }
    return s_vz.test;
}

bool rd__volume_zfail_want(void)
{
    if (s_vz.testing) {
        return true;
    }
    if (!g_rd.hasDevice || s_vz.test != 1) {
        return false;
    }
    const int m = rd__volume_zfail_mode();
    if (m != RD_VZF_OFF) {
        stateNote(); /* a bench row's change said once */
    }
    return m == RD_VZF_ALL || (m == RD_VZF_AUTO && precise()) || s_vz.measure;
}

/* the measurement's queries: AUTO or the tool's, not under the tool's own
 * per-draw queries (--occlusion, --layers) nor in a self-test */
static bool measuring(void)
{
    return s_vz.prepared && (s_vz.measure || rd__volume_zfail_mode() == RD_VZF_AUTO) && precise() &&
           !s_vz.testing && !rd__occlusion_armed() && !g_rhiLedgerLayers;
}

/* the records of the slot that comes round now (its last replay's queries
 * are rhi_read_occlusion's), read once a replay */
static void harvest(void)
{
    const uint32_t slot = rhi_frame_slot() % RHI_FRAMES_IN_FLIGHT;
    if (s_vz.slot[slot].replay == g_rd.replayCounter + 1u) {
        return; /* this replay's own */
    }
    const uint32_t n = s_vz.slot[slot].n;
    s_vz.slot[slot].n = 0;
    s_vz.slot[slot].replay = g_rd.replayCounter + 1u;
    if (n == 0) {
        return;
    }
    static uint64_t res[VZ_QUERIES];
    const uint32_t nr = rhi_read_occlusion(res, VZ_QUERIES);
    for (uint32_t i = 0; i < n; i++) {
        const VzRec *r = &s_vz.slot[slot].rec[i];
        const uint32_t q = RD_VZF_Q0 + 2u * r->ord;
        if (q >= nr || res[q] == RHI_OCCLUSION_NONE ||
            (r->exact && (q + 1u >= nr || res[q + 1u] == RHI_OCCLUSION_NONE))) {
            continue;
        }
        const uint64_t pass = res[q], raster = r->exact ? res[q + 1u] : r->raster;
        const uint64_t fail = raster > pass ? raster - pass : 0u;
        s_vz.fav[r->ord] = (int8_t)((double)fail < RD_VZF_AUTO_RATIO * (double)pass);
        __atomic_add_fetch(&s_blk.measured, 1u, __ATOMIC_RELAXED);
        __atomic_add_fetch(&s_blk.wPass, pass, __ATOMIC_RELAXED);
        __atomic_add_fetch(&s_blk.wFail, fail, __ATOMIC_RELAXED);
        if (s_vz.measure) {
            rd__log("shadow volumes on depth fail: measured strip %u of a replay: %llu passing, "
                    "%llu rasterised (%s), %llu failing; drawn on depth %s; %u prisms, %s",
                    r->ord + 1u, (unsigned long long)pass, (unsigned long long)raster,
                    r->exact ? "a query of the strip drawn without the depth test"
                             : "the CPU's area of its triangles",
                    (unsigned long long)fail, r->fail ? "fail" : "pass", r->prisms,
                    r->prisms == 0 ? "not Shadow.c's"
                    : r->closed    ? "every one closed"
                                   : "some open");
        }
    }
}

void rd__volume_zfail_strip_begin(void)
{
    envRead();
    s_vz.cur = false;
    s_vz.curDecided = false;
    s_vz.curN = 0;
    s_vz.curRaster = 0;
    s_vz.curPrisms = 0;
    s_vz.curClosed = false;
    if (s_vz.ordReplay != g_rd.replayCounter + 1u) {
        s_vz.ordReplay = g_rd.replayCounter + 1u;
        s_vz.ordNext = 0;
        if (measuring()) {
            harvest();
        }
    }
    s_vz.curOrd = s_vz.ordNext < RD_VZF_STRIPS ? s_vz.ordNext : RD_VZF_STRIPS;
    s_vz.ordNext++;
}

/* the samples triangle a, b, c (GS 12.4, relative to the origin) covers
 * inside the w x h target, by its area clipped to it, in texels */
static double clippedArea(const double (*p)[2], double w, double h)
{
    double a[9][2], b[9][2];
    int n = 3;
    memcpy(a, p, sizeof(double) * 6);
    for (int e = 0; e < 4 && n > 0; e++) {
        const int axis = e & 1;
        const double at = e < 2 ? 0.0 : (axis ? h : w), s = e < 2 ? 1.0 : -1.0;
        int m = 0;
        for (int i = 0; i < n; i++) {
            const double *u = a[i], *v = a[(i + 1) % n];
            const double du = (u[axis] - at) * s, dv = (v[axis] - at) * s;
            if (du >= 0.0) {
                b[m][0] = u[0];
                b[m][1] = u[1];
                m++;
            }
            if ((du >= 0.0) != (dv >= 0.0)) {
                const double t = du / (du - dv);
                b[m][0] = u[0] + (v[0] - u[0]) * t;
                b[m][1] = u[1] + (v[1] - u[1]) * t;
                m++;
            }
        }
        n = m;
        memcpy(a, b, sizeof(double) * 2 * (size_t)m);
    }
    double s2 = 0.0;
    for (int i = 0; i < n; i++) {
        s2 += a[i][0] * a[(i + 1) % n][1] - a[(i + 1) % n][0] * a[i][1];
    }
    return s2 < 0.0 ? -s2 * 0.5 : s2 * 0.5;
}

static uint64_t rasterOf(const IcoSpriteVertex *v, uint32_t n, const RdTargetRec *tc)
{
    if (!tc || tc->w == 0 || tc->h == 0) {
        return 0;
    }
    const double ox = (2048.0 - (double)(tc->w / 2u)) * 16.0;
    const double oy = (2048.0 - (double)(tc->h / 2u)) * 16.0;
    double sum = 0.0;
    for (uint32_t t = 0; t + 3u <= n; t += 3u) {
        double p[3][2];
        for (int j = 0; j < 3; j++) {
            p[j][0] = ((double)v[t + (uint32_t)j].x - ox) / 16.0;
            p[j][1] = ((double)v[t + (uint32_t)j].y - oy) / 16.0;
        }
        sum += clippedArea((const double (*)[2])p, (double)tc->w, (double)tc->h);
    }
    return (uint64_t)(sum * ((double)tc->tw / (double)tc->w) * ((double)tc->th / (double)tc->h));
}

void rd__volume_zfail_strip(bool closed, uint32_t prisms, const IcoSpriteVertex *v, uint32_t n,
                            const RdTargetRec *tc)
{
    s_vz.curDecided = true;
    s_vz.curN = n;
    s_vz.curPrisms = prisms;
    s_vz.curClosed = closed && prisms > 0;
    if (s_vz.testing) {
        s_vz.cur = s_vz.testArm == 1 && s_vz.curClosed;
        s_vz.testFail += s_vz.cur;
        s_vz.testRefused += s_vz.testArm == 1 && !s_vz.curClosed && prisms > 0;
        return;
    }
    const int m = rd__volume_zfail_mode();
    if (measuring()) {
        s_vz.curRaster = rasterOf(v, n, tc);
    }
    bool fail = false;
    if (s_vz.curClosed && s_vz.test == 1) {
        if (m == RD_VZF_ALL) {
            fail = true;
        } else if (m == RD_VZF_AUTO) {
            /* the strip's last measured verdict (want(): Vulkan's precise
             * counts alone; the state line says so elsewhere) */
            fail = s_vz.curOrd < RD_VZF_STRIPS && s_vz.fav[s_vz.curOrd] == 1;
        }
    }
    s_vz.cur = fail;
    __atomic_add_fetch(&s_blk.strips, 1u, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s_blk.proven, s_vz.curClosed ? 1u : 0u, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s_blk.fails, fail ? 1u : 0u, __ATOMIC_RELAXED);
    if (fail && rd__tr_bench_row()) {
        g_rdPerf.rowReplaced++; /* the bench's rows: a strip drawn on depth fail */
    }
    if (fail && !s_vz.firstSaid) {
        s_vz.firstSaid = true;
        rd__log("shadow volumes on depth fail: first strip, frame %u: %u prisms, all closed, %u "
                "triangles (reported once)",
                g_rd.replayCounter, prisms, n / 3u);
    }
}

RdPipeKeyInt rd__volume_zfail_turn(const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    if (!s_vz.cur || t.gs.program != RD_PROG_SHADOW_VOLUME) {
        return t;
    }
    const bool sabotage = s_vz.testing && s_vz.testArm == 1 && s_vz.env == 3;
    if (t.gs.stencil == RD_STENCIL_INCR) {
        t.gs.stencil = sabotage ? RD_STENCIL_DECR_ZF : RD_STENCIL_INCR_ZF;
    } else if (t.gs.stencil == RD_STENCIL_DECR) {
        t.gs.stencil = sabotage ? RD_STENCIL_INCR_ZF : RD_STENCIL_DECR_ZF;
    }
    return t;
}

RdPipeKeyInt rd__volume_zfail_key(const RdStateBlock *st, RhiFormat colorFmt, int decr)
{
    const RdPipeKeyInt k = rd__shadow_volume_key(st, colorFmt, decr);
    return rd__volume_zfail_turn(&k);
}

bool rd__volume_zfail_stencil(uint8_t mode, RhiDepthStencilState *ds, RhiStencilFace *f)
{
    if (mode < RD_STENCIL_INCR_ZF || mode > RD_STENCIL_DECR_ZF_DB) {
        return false;
    }
    if (ds && f) {
        /* the count's op where the depth test fails, the sign swapped;
         * nothing where it passes; the count's masks (rd_pipeline.c) */
        ds->depthBounds = mode == RD_STENCIL_INCR_ZF_DB || mode == RD_STENCIL_DECR_ZF_DB;
        f->depthFail = mode == RD_STENCIL_INCR_ZF || mode == RD_STENCIL_INCR_ZF_DB
                           ? RHI_SO_DECR_WRAP
                           : RHI_SO_INCR_WRAP;
        ds->stencilReadMask = 0xFF;
        ds->stencilWriteMask = RD_SHADOW_STENCIL_MASK;
    }
    return true;
}

uint8_t rd__volume_zfail_bounded(uint8_t stencil)
{
    return stencil == RD_STENCIL_INCR_ZF   ? (uint8_t)RD_STENCIL_INCR_ZF_DB
           : stencil == RD_STENCIL_DECR_ZF ? (uint8_t)RD_STENCIL_DECR_ZF_DB
                                           : (uint8_t)0;
}

uint32_t rd__volume_zfail_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    envRead();
    if (s_vz.env != 1 && s_vz.env != 2) {
        return n; /* first use elsewhere (the bench's rows: their warm-up) */
    }
    const uint32_t n0 = n;
    for (uint32_t i = 0; i < n0; i++) {
        const RdPipeKeyInt *k = &out[i];
        if (k->gs.program != RD_PROG_SHADOW_VOLUME || k->gs.ztst != RD_ZTST_GEQUAL) {
            continue;
        }
        RdPipeKeyInt t = *k;
        if (k->gs.stencil == RD_STENCIL_INCR || k->gs.stencil == RD_STENCIL_INCR_DB) {
            t.gs.stencil =
                k->gs.stencil == RD_STENCIL_INCR ? RD_STENCIL_INCR_ZF : RD_STENCIL_INCR_ZF_DB;
        } else if (k->gs.stencil == RD_STENCIL_DECR || k->gs.stencil == RD_STENCIL_DECR_DB) {
            t.gs.stencil =
                k->gs.stencil == RD_STENCIL_DECR ? RD_STENCIL_DECR_ZF : RD_STENCIL_DECR_ZF_DB;
        } else {
            continue;
        }
        n = rd__add_pipe_key(out, max, n, &t);
    }
    return n;
}

static void drawsBegin(RhiCommandList cl)
{
    if (!s_vz.curDecided || s_vz.curOrd >= RD_VZF_STRIPS || !measuring()) {
        return;
    }
    rhi_cmd_begin_occlusion(cl, RD_VZF_Q0 + 2u * s_vz.curOrd);
    s_vz.queryOpen = true;
}

static void drawsEnd(RhiCommandList cl, const RdStateBlock *st, RhiFormat colorFmt,
                     RdUniform frameBG, RdUniform g1, RhiBindGroup g2)
{
    if (!s_vz.queryOpen) {
        return;
    }
    s_vz.queryOpen = false;
    const uint32_t q = RD_VZF_Q0 + 2u * s_vz.curOrd;
    rhi_cmd_end_occlusion(cl, q);
    const uint32_t slot = rhi_frame_slot() % RHI_FRAMES_IN_FLIGHT;
    if (s_vz.slot[slot].n >= RD_VZF_STRIPS) {
        return;
    }
    VzRec *r = &s_vz.slot[slot].rec[s_vz.slot[slot].n++];
    s_vz.slot[slot].replay = g_rd.replayCounter + 1u;
    r->ord = s_vz.curOrd;
    r->raster = s_vz.curRaster;
    r->prisms = s_vz.curPrisms;
    r->closed = s_vz.curClosed;
    r->fail = s_vz.cur;
    r->exact = 0;
    if (!s_vz.measure || s_vz.curN == 0) {
        return;
    }
    /* the tool's exact rasterised count: the strip once more without the
     * depth test, writing nothing, in a query of its own */
    RdPipeKeyInt k = rd__shadow_volume_key(st, colorFmt, 0); /* not turned */
    k.gs.ztst = RD_ZTST_ALWAYS;
    k.gs.stencil = RD_STENCIL_OFF;
    const RhiPipeline p = rd__get_pipeline(&k);
    if (!p.id) {
        return;
    }
    rd__set_pipeline(cl, p, &k);
    rd__bind_uniform(cl, 0, frameBG);
    rd__bind_uniform(cl, 1, g1);
    rhi_cmd_set_bind_group(cl, 2, g2);
    rhi_cmd_begin_occlusion(cl, q + 1u);
    rd__replay_draw(cl, s_vz.curN, 0, 1);
    rhi_cmd_end_occlusion(cl, q + 1u);
    r->exact = 1;
}

void rd__volume_strip_draw(RhiCommandList cl, const RdStateBlock *st, RhiFormat colorFmt,
                           RdUniform frameBG, RdUniform g1, RhiBindGroup g2, bool tris,
                           const uint32_t count[2])
{
    if (!tris) {
        s_vz.cur = s_vz.curDecided = false; /* not Shadow.c's form: no decision made */
    }
    drawsBegin(cl);
    if (!tris || !rd__volume_bounds_draw(cl, st, colorFmt, frameBG, g1, g2)) {
        uint32_t first = 0;
        for (int decr = 0; decr < 2; decr++) {
            if (count[decr] == 0) {
                continue;
            }
            const RdPipeKeyInt k = rd__volume_zfail_key(st, colorFmt, decr);
            const RhiPipeline p = rd__get_pipeline(&k);
            if (p.id) {
                rd__set_pipeline(cl, p, &k);
                rd__bind_uniform(cl, 0, frameBG);
                rd__bind_uniform(cl, 1, g1);
                rhi_cmd_set_bind_group(cl, 2, g2);
                rhi_cmd_set_stencil_ref(cl, 0);
                rd__replay_draw(cl, count[decr], first, 1);
                rd__perf_shadow_tris(count[decr] / 3u);
                rd__stats_here()->draws++;
            }
            first += count[decr];
        }
    }
    drawsEnd(cl, st, colorFmt, frameBG, g1, g2);
    s_vz.cur = s_vz.curDecided = false; /* the decision is this strip's alone */
}

void rd__volume_zfail_line(void)
{
    const uint64_t strips = __atomic_exchange_n(&s_blk.strips, 0, __ATOMIC_RELAXED);
    const uint64_t proven = __atomic_exchange_n(&s_blk.proven, 0, __ATOMIC_RELAXED);
    const uint64_t fails = __atomic_exchange_n(&s_blk.fails, 0, __ATOMIC_RELAXED);
    const uint64_t measured = __atomic_exchange_n(&s_blk.measured, 0, __ATOMIC_RELAXED);
    const uint64_t wPass = __atomic_exchange_n(&s_blk.wPass, 0, __ATOMIC_RELAXED);
    const uint64_t wFail = __atomic_exchange_n(&s_blk.wFail, 0, __ATOMIC_RELAXED);
    if (strips == 0) {
        return; /* off, or no volume strip: nothing to say each 10 s */
    }
    fprintf(stderr,
            "window: volumes on depth fail: %llu of %llu strips on depth fail (%s; %llu proven, "
            "the rest with an open prism or not Shadow.c's); measured %llu (%llu samples written "
            "on depth pass, %llu on depth fail by the estimate)\n",
            (unsigned long long)fails, (unsigned long long)strips,
            modeWords(rd__volume_zfail_mode()), (unsigned long long)proven,
            (unsigned long long)measured, (unsigned long long)wPass, (unsigned long long)wFail);
}

/* ------------------------------------------------------------ the self-test
 * Two strips over SCENE, Z GEQUAL against its depth cleared to VZ_ZC:
 *   A: a mesh of VZ_GX x VZ_GY cells (two caster triangles a cell, corners
 *      shared, a third turned clockwise and extruded with the opposite
 *      sign, so some shared side quads are the same two primitives: the
 *      exact pairs' cut takes part where it is on), extruded by each
 *      corner's own offset, in three bands: in front of the depth, across
 *      it and behind it.  Every prism closed: drawn on depth fail.
 *   B: VZ_SINGLE single prisms across the depth, one with a sign flipped
 *      (open): the strip stays on depth pass.
 * Replayed with the unit off (arm 0) and on (arm 1). */
#define VZ_ZC 0x80000000u
#define VZ_GX 8
#define VZ_GY 3
#define VZ_BANDS 3
#define VZ_CORNERS ((VZ_GX + 1) * (VZ_GY + 1))
#define VZ_MESH (VZ_BANDS * VZ_GX * VZ_GY * 2)
#define VZ_SINGLE 6

static int32_t gsAt(uint32_t size, int32_t sixteenths)
{
    return (2048 - (int32_t)(size / 2)) * 16 + sixteenths;
}

static int32_t jit(uint32_t i, uint32_t salt, int32_t r)
{
    uint32_t h = (i + 1u) * 0x9E3779B1u ^ salt * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return r ? (int32_t)(h % (uint32_t)(2 * r + 1)) - r : 0;
}

/* corner c of band b of the mesh (the left two thirds of the frame): top
 * and extruded end, their Z */
static void meshCorner(int b, int c, uint32_t w, uint32_t h, int32_t top[2], int32_t bot[2],
                       uint32_t z[2])
{
    const int i = c % (VZ_GX + 1), j = c / (VZ_GX + 1);
    const int32_t cw = (int32_t)(w * 16u * 2u / 3u / (VZ_GX + 2)),
                  ch = (int32_t)(h * 16u / (VZ_BANDS * 5));
    const int32_t x0 = cw / 2, y0 = (int32_t)(h * 16u / VZ_BANDS) * b + ch / 2;
    const uint32_t k = (uint32_t)(b * VZ_CORNERS + c);
    /* the extrusion at about 62 degrees, between the grid's edges' (0, 90
     * and +-35 degrees), so every side quad is wide (rd_vb_tri_wide) */
    top[0] = gsAt(w, x0 + i * cw + jit(k, 1, cw / 16));
    top[1] = gsAt(h, y0 + j * ch + jit(k, 2, ch / 16));
    bot[0] = top[0] + ch * 23 / 100 + jit(k, 3, cw / 32);
    bot[1] = top[1] + ch * 44 / 100 + jit(k, 4, ch / 32);
    const uint32_t zj = (uint32_t)jit(k, 5, 0x40000) + 0x40000u;
    switch (b) {
    case 0: /* in front: every fragment passes */
        z[0] = VZ_ZC + 0x30000000u + zj;
        z[1] = VZ_ZC + 0x20000000u + zj;
        break;
    case 1: /* across: the depth inside the prisms */
        z[0] = VZ_ZC + 0x30000000u + zj;
        z[1] = VZ_ZC - 0x30000000u + zj;
        break;
    default: /* behind: every one fails */
        z[0] = VZ_ZC - 0x20000000u + zj;
        z[1] = VZ_ZC - 0x30000000u + zj;
        break;
    }
}

/* the prisms' triangles into one strip command (rd_shadow_tris's form:
 * the increments, then the decrements, each vertex tagged 1-based) */
static bool pushStrip(RdFrame *f, int np, const int32_t (*xs)[6], const int32_t (*ys)[6],
                      const uint32_t (*zs)[6], const int *s0, int flip)
{
    const uint32_t nt = (uint32_t)np * RD_VB_PRISM_TRIS;
    RdScreenVtx *v = calloc((size_t)nt * 3u, sizeof(*v));
    bool *incOf = calloc(nt, sizeof(bool));
    uint8_t (*corner)[3] = calloc(nt, 3);
    if (!v || !incOf || !corner) {
        free(v);
        free(incOf);
        free(corner);
        return false;
    }
    uint32_t nInc = 0;
    for (int p = 0; p < np; p++) {
        rd_vb_prism(xs[p], ys[p], s0[p], &corner[p * RD_VB_PRISM_TRIS],
                    &incOf[p * RD_VB_PRISM_TRIS]);
        if (p == flip) {
            incOf[p * RD_VB_PRISM_TRIS + 4] ^= 1; /* open: one sign flipped */
        }
        for (int k = 0; k < RD_VB_PRISM_TRIS; k++) {
            nInc += incOf[p * RD_VB_PRISM_TRIS + k];
        }
    }
    uint32_t at[2] = {0, nInc};
    for (uint32_t t = 0; t < nt; t++) {
        const uint32_t p = t / RD_VB_PRISM_TRIS;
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
    free(incOf);
    free(corner);
    RdCmd *c = rd__st_push(f, 3, RDC_SHADOW_STRIP);
    if (!c) {
        return false;
    }
    c->b[0] = RD_SHADOW_TRIS;
    c->u[0] = nInc * 3u;
    c->u[1] = off;
    c->u[2] = bytes;
    c->u[3] = (nt - nInc) * 3u;
    return true;
}

static bool buildFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, uint32_t step)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    const uint8_t b0 = (uint8_t)(step == 8 ? 8 : 0);
    bool ok = rd__st_target(f, 3, scene, w, h);
    RdCmd *cl = ok ? rd__st_push(f, 3, RDC_CLEAR) : NULL; /* colour 0, depth VZ_ZC */
    if (cl) {
        cl->u[0] = scene;
        cl->b[4] = 1;
        cl->u[1] = VZ_ZC;
    }
    RdCmd *rc = NULL;
    ok = cl && rd__st_push(f, 3, RDC_TEXTURE_OFF) && rd__st_push1(f, 3, RDC_ABE, 0) &&
         rd__st_test(f, 3, RD_TEST_Z_GEQUAL) && rd__st_push1(f, 3, RDC_ZWRITE, RD_ZWRITE_OFF) &&
         (rc = rd__st_push(f, 3, RDC_SHADOW_RESET)) != NULL;
    if (!ok) {
        return false;
    }
    rc->b[0] = b0;
    static int32_t xs[VZ_MESH][6], ys[VZ_MESH][6];
    static uint32_t zs[VZ_MESH][6];
    static int s0[VZ_MESH];
    for (int p = 0; p < VZ_MESH; p++) {
        const int b = p / (VZ_GX * VZ_GY * 2), cell = (p / 2) % (VZ_GX * VZ_GY);
        const int ci = cell % VZ_GX, cj = cell / VZ_GX, half = p & 1;
        const int c00 = cj * (VZ_GX + 1) + ci, c10 = c00 + 1, c01 = c00 + VZ_GX + 1, c11 = c01 + 1;
        int cs[3];
        if ((ci + cj) & 1) {
            const int a[2][3] = {{c00, c01, c10}, {c10, c01, c11}};
            memcpy(cs, a[half], sizeof(cs));
        } else {
            const int a[2][3] = {{c00, c01, c11}, {c00, c11, c10}};
            memcpy(cs, a[half], sizeof(cs));
        }
        s0[p] = 1;
        if (jit((uint32_t)p, 6, 1) == 1) {
            const int r = jit((uint32_t)p, 7, 1) + 1;
            const int t[3] = {cs[r % 3], cs[(r + 2) % 3], cs[(r + 1) % 3]};
            memcpy(cs, t, sizeof(cs));
            s0[p] = -1;
        }
        for (int k = 0; k < 3; k++) {
            int32_t top[2], bot[2];
            uint32_t z[2];
            meshCorner(b, cs[k], w, h, top, bot, z);
            xs[p][k] = top[0];
            ys[p][k] = top[1];
            xs[p][3 + k] = bot[0];
            ys[p][3 + k] = bot[1];
            zs[p][k] = z[0];
            zs[p][3 + k] = z[1];
        }
    }
    if (!pushStrip(f, VZ_MESH, (const int32_t (*)[6])xs, (const int32_t (*)[6])ys,
                   (const uint32_t (*)[6])zs, s0, -1)) {
        return false;
    }
    /* B: single prisms across the depth in the right third, one open */
    for (int p = 0; p < VZ_SINGLE; p++) {
        const int32_t cw = (int32_t)(w * 16u / 3u), ch = (int32_t)(h * 16u / VZ_SINGLE);
        const int32_t cx = (int32_t)(w * 16u * 2u / 3u), cy = ch * p;
        static const float kTop[3][2] = {{0.10f, 0.10f}, {0.55f, 0.18f}, {0.15f, 0.50f}};
        static const float kMove[3][2] = {{0.30f, 0.40f}, {0.33f, 0.36f}, {0.28f, 0.42f}};
        for (int i = 0; i < 3; i++) {
            xs[p][i] = gsAt(w, cx + (int32_t)(kTop[i][0] * (float)cw) + 7);
            ys[p][i] = gsAt(h, cy + (int32_t)(kTop[i][1] * (float)ch) + 5);
            xs[p][3 + i] = gsAt(w, cx + (int32_t)((kTop[i][0] + kMove[i][0]) * (float)cw) + 3);
            ys[p][3 + i] = gsAt(h, cy + (int32_t)((kTop[i][1] + kMove[i][1]) * (float)ch) + 11);
            zs[p][i] = VZ_ZC + 0x30000000u + (uint32_t)i * 0x10000u;
            zs[p][3 + i] = VZ_ZC - 0x30000000u + (uint32_t)i * 0x10000u;
        }
        s0[p] = (p & 1) ? 1 : -1;
    }
    if (!pushStrip(f, VZ_SINGLE, (const int32_t (*)[6])xs, (const int32_t (*)[6])ys,
                   (const uint32_t (*)[6])zs, s0, VZ_SINGLE / 2)) {
        return false;
    }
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

/* the self-test is asked: a mode, the bench's build, or the tests' row */
static bool asked(void)
{
    return rd__volume_zfail_mode() != RD_VZF_OFF || s_vz.env == 3 || RD_VZF_BENCH || s_vz.measure;
}

bool rd__volume_zfail_selftest(void)
{
    envRead();
    s_vz.test = 0;
    s_vz.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !asked()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    if (rd__volume_zfail_mode() == RD_VZF_AUTO || RD_VZF_BENCH || s_vz.measure) {
        /* AUTO's queries' range, outside a recording */
        s_vz.prepared = s_vz.prepared || rhi_occlusion_prepare(VZ_QUERIES);
    }
    s_vz.test = 2;
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    RdTargetRec *t = scene ? rd__target_rec(scene) : NULL;
    if (!t || !t->withDepth || !t->color.id || !t->depth.id || t->format != RHI_FMT_RGBA8_UNORM) {
        snprintf(s_vz.words, sizeof(s_vz.words), "not run: no SCENE target to run it on");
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
    uint32_t fails[2] = {0, 0}, refused = 0;
    const char *err = NULL;
    static RdFrame f;
    memset(&f, 0, sizeof(f));
    if (!px[0] || !px[1]) {
        err = "no memory for its readbacks";
    } else if (!buildFrame(&f, scene, w, h, rd__shadow_disc_step())) {
        err = "could not build its frame";
    } else {
        for (int arm = 0; arm < 2 && !err; arm++) {
            s_vz.testing = true;
            s_vz.testArm = arm;
            s_vz.testFail = s_vz.testRefused = 0;
            const bool done = rd__shadow_selftest_replay(&f, scene, px[arm], size, w, h);
            fails[arm] = s_vz.testFail;
            refused += s_vz.testRefused;
            s_vz.testing = false;
            if (!done) {
                err = "replay or readback error";
            }
        }
    }
    rd__frame_free(&f);
    s_vz.testing = false;
    s_vz.cur = s_vz.curDecided = false;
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
    const bool sabotage = s_vz.env == 3;
    if (err) {
        snprintf(s_vz.words, sizeof(s_vz.words), "not run: %s", err);
    } else if (fails[1] == 0 || fails[0] != 0) {
        snprintf(s_vz.words, sizeof(s_vz.words),
                 "not run: the strips not drawn as asked, %u on depth fail with it on, %u off "
                 "(the gates: Z GEQUAL, a 32-bit Z, one sample, 0.5 texels a GS pixel or more)",
                 fails[1], fails[0]);
    } else if (refused == 0) {
        snprintf(s_vz.words, sizeof(s_vz.words), "failed: the strip with an open prism was taken");
    } else if (nd) {
        const uint8_t *a = &px[1][first * 4u], *b = &px[0][first * 4u];
        snprintf(s_vz.words, sizeof(s_vz.words), "failed at texel %zu", first);
        rd__log("shadow volumes on depth fail: self-test failed: the count differs at %zu of %zu "
                "texels, the first (%zu,%zu): %02X%02X%02X%02X for %02X%02X%02X%02X%s",
                nd, texels, first % w, first / w, a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3],
                sabotage ? " (ICO_RD_VOLUME_ZFAIL=sabotage)" : "");
    } else if (lit == 0) {
        snprintf(s_vz.words, sizeof(s_vz.words),
                 "not run: the count is empty, the depth test did not act");
    } else {
        s_vz.test = 1;
        snprintf(s_vz.words, sizeof(s_vz.words),
                 "passed: the same count over %ux%u with %u strip%s on depth fail and %u with an "
                 "open prism kept on depth pass, %zu texels shadowed",
                 w, h, fails[1], fails[1] == 1 ? "" : "s", refused, lit);
    }
    free(px[0]);
    free(px[1]);
    stateNote();
    return s_vz.test == 1;
}
