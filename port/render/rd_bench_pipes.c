/* rd_bench_pipes.c: the rc bench's pipelines made again (rd_bench_pipes.h):
 * the bind's turn, each mode's pipelines and counts.  Referenced by the
 * bench (rd_bench.c) alone, so a release program links none of it; every
 * call but the turn runs with the render and submit threads idle, the turn
 * on the drawing thread inside a bench replay. */
#include "rd_bench_pipes.h"

#include <string.h>

#include "rhi_native.h"       /* rhi_bench_pipeline */
#include "rd_vu_skin_check.h" /* rd__pipeline_desc, rd__pipeline_key_norm, the activity note */

typedef struct Remade {
    RdPipeKeyInt key; /* as the renderer caches it (rd__pipeline_cached) */
    RhiPipeline made; /* {0}: asked for and not made */
} Remade;

typedef struct RemadeSet {
    Remade e[RD_BENCH_PIPES_MOST];
    uint32_t n;
    RdBenchPipesCounts c;
} RemadeSet;

static RemadeSet s_set[RD_BENCH_PIPES_N];

static int s_mode;
/* LAMPS4: the lamps' 4-sample keys as cached (rd__pipeline_key_norm) */
static RdPipeKeyInt s_lamps[16];
static uint32_t s_lampsN;

static bool lampsKey(const RdPipeKeyInt *norm)
{
    for (uint32_t i = 0; i < s_lampsN; i++) {
        if (rd__pipe_key_equal(&s_lamps[i], norm)) {
            return true;
        }
    }
    return false;
}

static RhiPipeline turn(RhiPipeline p, const RdPipeKeyInt *k)
{
    if (s_mode <= 0 || s_mode >= RD_BENCH_PIPES_N) {
        return p;
    }
    RemadeSet *s = &s_set[s_mode];
    RdPipeKeyInt norm;
    const RhiPipeline cached = rd__pipeline_cached(k, &norm);
    s->c.binds++;
    if (cached.id != p.id) {
        s->c.notCached++; /* a twin's, another build's or one made beside the cache */
        return p;
    }
    for (uint32_t i = 0; i < s->n; i++) {
        if (rd__pipe_key_equal(&s->e[i].key, &norm)) {
            if (s->e[i].made.id) {
                s->c.turned++;
                return s->e[i].made;
            }
            return p; /* asked for once and not made: counted then */
        }
    }
    if (s_mode == RD_BENCH_PIPES_LAMPS4 && !lampsKey(&norm)) {
        s->c.outside++;
        return p;
    }
    if (s->n >= RD_BENCH_PIPES_MOST) {
        s->c.overBound++;
        return p;
    }
    Remade *e = &s->e[s->n++];
    memset(e, 0, sizeof(*e));
    e->key = norm;
    RhiPipelineDesc d;
    RhiBindGroupLayout layouts[4];
    if (rd__pipeline_desc(k, &d, layouts)) {
        /* the activity note a first-use creation writes (a stall in it
           names it), the time on this thread */
        rd__pipeline_note_begin(s_mode == RD_BENCH_PIPES_CACHED
                                    ? "again for the bench (through the driver's cache)"
                                    : "again for the bench (without the driver's cache)");
        const double t0 = rd__now_ms();
        int via = -1;
        e->made = rhi_bench_pipeline(&d, s_mode == RD_BENCH_PIPES_CACHED ? 1 : 0, &via);
        const double ms = rd__now_ms() - t0;
        rd__pipeline_note_end();
        if (e->made.id) {
            s->c.made++;
            s->c.viaCache += via == 1 ? 1u : 0u;
            s->c.noCache += via == 1 ? 0u : 1u;
            s->c.ms += ms;
            s->c.longestMs = ms > s->c.longestMs ? ms : s->c.longestMs;
        }
    }
    if (!e->made.id) {
        s->c.failed++;
        return p;
    }
    s->c.turned++;
    return e->made;
}

void rd_bench_pipes_on(int mode)
{
    if (mode <= 0 || mode >= RD_BENCH_PIPES_N) {
        return;
    }
    s_mode = mode;
    if (mode == RD_BENCH_PIPES_LAMPS4) {
        RdPipeKeyInt raw[16];
        const uint32_t n = rd__lamps_ms_keys(raw, 16, 0);
        s_lampsN = 0;
        for (uint32_t i = 0; i < n && i < 16u; i++) {
            RdPipeKeyInt norm;
            rd__pipeline_key_norm(&raw[i], &norm);
            if (!lampsKey(&norm)) {
                s_lamps[s_lampsN++] = norm;
            }
        }
        s_set[mode].c.lampsKeys = s_lampsN;
    }
    g_rdBenchPipeTurn = turn;
}

void rd_bench_pipes_off(void)
{
    g_rdBenchPipeTurn = NULL;
    s_mode = 0;
}

void rd_bench_pipes_forget(void)
{
    rd_bench_pipes_off();
    for (int m = 1; m < RD_BENCH_PIPES_N; m++) {
        for (uint32_t i = 0; i < s_set[m].n; i++) {
            if (s_set[m].e[i].made.id && g_rd.hasDevice) {
                rhi_destroy_pipeline(s_set[m].e[i].made); /* deferred past the frames in flight */
            }
        }
        memset(&s_set[m], 0, sizeof(s_set[m]));
    }
    s_lampsN = 0;
}

void rd_bench_pipes_counts(int mode, RdBenchPipesCounts *out)
{
    memset(out, 0, sizeof(*out));
    if (mode > 0 && mode < RD_BENCH_PIPES_N) {
        *out = s_set[mode].c;
    }
}
