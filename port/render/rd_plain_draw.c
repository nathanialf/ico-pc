/* rd_plain_draw.c: the plain path's draw behind the tests' ICO_RD_PLAIN_DRAW
 * (rd_plain_draw.h says what it does). */
#include <fenv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_plain_corner.h"
#include "rd_plain_draw.h"
#include "rd_plain_eval.h"
#include "rd_plain_tri.h"

/* rd_replay_vu.c: a ring range's first qword in t5 */
bool rd__vu_ring_index(uint64_t off, uint64_t size, uint32_t *out);

static struct {
    int mode; /* -1 not read */
    uint32_t max;
    bool maxSet;
    /* the command set last */
    const void *key;
    uint32_t replay;
    bool ok;
    IcoVuCB cb;
    IcoFrameCB fr;
    uint32_t (*stream)[4];
    uint64_t streamCap;
    uint32_t streamQw;
    uint32_t first, count;
    char mesh[24];
    RdPlainVtx *vtx;
    RdPlainTri *tri;
    uint32_t vtxCap, triCap;
    /* a corner's place in t5 for the draw being built (stamped) */
    uint32_t *at, *stamp, stampNow, atCap;
    /* counts over the process */
    uint64_t draws, replays, trisIn, trisOut, values, corners, bytes, fallbacks, counted,
        countedValues;
    uint32_t lastReplay;
    uint32_t taken; /* draws asked to take (ICO_RD_PLAIN_DRAW_MAX) */
    char why[96];
} s_pd = {.mode = -1};

int rd_plain_draw_mode(void)
{
    if (s_pd.mode < 0) {
        const char *e = getenv("ICO_RD_PLAIN_DRAW");
        s_pd.mode = e == NULL                 ? RD_PLAIN_DRAW_OFF
                    : strcmp(e, "1") == 0     ? RD_PLAIN_DRAW_ON
                    : strcmp(e, "count") == 0 ? RD_PLAIN_DRAW_COUNT
                                              : RD_PLAIN_DRAW_OFF;
        const char *m = getenv("ICO_RD_PLAIN_DRAW_MAX");
        if (m != NULL && m[0] != '\0') {
            s_pd.max = (uint32_t)strtoul(m, NULL, 10);
            s_pd.maxSet = true;
        }
        if (s_pd.mode != RD_PLAIN_DRAW_OFF) {
            rd__log("plain draw: %s (ICO_RD_PLAIN_DRAW=%s, the tests): every recorded prelit "
                    "mesh draw %s",
                    s_pd.mode == RD_PLAIN_DRAW_ON ? "on" : "counted", e,
                    s_pd.mode == RD_PLAIN_DRAW_ON
                        ? "drawn from the CPU's corners through plain_corner_vs"
                        : "counted, drawn through the record");
        }
    }
    return s_pd.mode;
}

bool rd_plain_draw_on(void)
{
    return rd_plain_draw_mode() == RD_PLAIN_DRAW_ON;
}

/* *p holds at least n elements of size bytes */
static bool grow(void **p, uint32_t *cap, uint32_t n, size_t size)
{
    if (n <= *cap) {
        return true;
    }
    void *g = realloc(*p, (size_t)n * size);
    if (g == NULL) {
        return false;
    }
    *p = g;
    *cap = n;
    return true;
}

bool rd__plain_cmd_ready(const void *key)
{
    return s_pd.ok && s_pd.key == key && s_pd.replay == g_rd.replayCounter;
}

bool rd__plain_cmd_set(const RdPlainCmd *c)
{
    s_pd.ok = false;
    s_pd.key = c->key;
    s_pd.replay = g_rd.replayCounter;
    if (c->count < 3u || c->cb == NULL || c->fr == NULL) {
        return false;
    }
    if (c->streamQw > s_pd.streamCap) {
        void *g = realloc(s_pd.stream, (size_t)c->streamQw * 16u);
        if (g == NULL) {
            return false;
        }
        s_pd.stream = g;
        s_pd.streamCap = c->streamQw;
    }
    if (!grow((void **)&s_pd.vtx, &s_pd.vtxCap, c->count, sizeof(*s_pd.vtx)) ||
        !grow((void **)&s_pd.tri, &s_pd.triCap, c->count, sizeof(*s_pd.tri))) {
        return false;
    }
    if (!grow((void **)&s_pd.at, &s_pd.atCap, 3u * c->count, sizeof(*s_pd.at))) {
        return false;
    }
    uint32_t sc = s_pd.atCap;
    void *st = realloc(s_pd.stamp, (size_t)sc * sizeof(*s_pd.stamp));
    if (st == NULL) {
        return false;
    }
    s_pd.stamp = st;
    memset(s_pd.stamp, 0, (size_t)sc * sizeof(*s_pd.stamp));
    s_pd.stampNow = 0;
    memcpy(s_pd.stream, c->stream, (size_t)c->streamQw * 16u);
    s_pd.streamQw = c->streamQw;
    s_pd.cb = *c->cb;
    s_pd.fr = *c->fr;
    s_pd.first = c->first;
    s_pd.count = c->count;
    snprintf(s_pd.mesh, sizeof(s_pd.mesh), "%s", c->mesh != NULL ? c->mesh : "?");
    /* the record's words, in round to nearest (the shader's), the caller's
       mode put back */
    const int mode = fegetround();
    if (mode != FE_TONEAREST) {
        fesetround(FE_TONEAREST);
    }
    const uint32_t clip = s_pd.cb.draw[2] & ICO_VU_CLIP_MASK;
    const uint32_t (*stream)[4] = (const uint32_t (*)[4])s_pd.stream;
    for (uint32_t id = 0; id < c->count; id++) {
        rd_plain_prelit_vertex(&s_pd.cb, stream, s_pd.streamQw, s_pd.cb.rec[2] + id, clip,
                               &s_pd.vtx[id]);
    }
    const RdPlainTriIn in = {&s_pd.cb, &s_pd.fr, c->bones, stream, s_pd.streamQw, c->zeroWord};
    for (uint32_t j = 0; j + 2u < c->count; j++) {
        rd_plain_tri(&in, s_pd.cb.rec[2] + 2u + j, &s_pd.vtx[j], &s_pd.vtx[j + 1u],
                     &s_pd.vtx[j + 2u], &s_pd.tri[j]);
    }
    if (mode != FE_TONEAREST) {
        fesetround(mode);
    }
    s_pd.ok = true;
    return true;
}

bool rd__plain_draw_take(uint32_t pass, int list)
{
    const uint32_t n = s_pd.taken++;
    if (s_pd.maxSet && n >= s_pd.max) {
        return false;
    }
    if (s_pd.maxSet && n + 1u == s_pd.max) {
        rd__log("plain draw: draw %u (the last ICO_RD_PLAIN_DRAW_MAX takes): replay %u, pass %u, "
                "list %d, mesh %s, vertices %u + %u",
                n, g_rd.replayCounter, pass, list, s_pd.mesh, s_pd.first, s_pd.count);
    }
    return true;
}

void rd__plain_draw_fallback(const char *why)
{
    s_pd.fallbacks++;
    if (s_pd.why[0] == '\0') {
        snprintf(s_pd.why, sizeof(s_pd.why), "%s", why);
    }
}

void rd__plain_draw_count(uint32_t count)
{
    s_pd.counted++;
    s_pd.countedValues += count;
    if (s_pd.lastReplay != g_rd.replayCounter) {
        s_pd.lastReplay = g_rd.replayCounter;
        s_pd.replays++;
    }
}

uint64_t rd__plain_ring_bytes(uint32_t indexCount)
{
    if (!rd_plain_draw_on()) {
        return 0;
    }
    /* every value its own corner, every third with planes; the list; a code
       36 command's cut and kick draws take the range twice */
    const uint64_t one = (uint64_t)indexCount * (RD_PLAIN_CORNER_QW * 16u + 4u) +
                         (uint64_t)(indexCount / 3u + 1u) * 7u * 16u + 64u;
    return 2u * one;
}

/* a corner's lanes into the ring at q (plain_corner.hlsl's form): its
   qwords */
static uint32_t writeCorner(uint8_t *q, const RdPlainOut *o, bool planes)
{
    uint32_t w[RD_PLAIN_CORNER_PLANES_QW * 4u];
    memset(w, 0, sizeof(w));
    memcpy(&w[0], o->pos, 16);
    memcpy(&w[4], o->col, 16);
    memcpy(&w[8], o->stq, 12);
    memcpy(&w[11], &o->plane[0], 4);
    memcpy(&w[12], &o->plane[1], 4);
    w[13] = planes ? 1u : 0u;
    if (planes) {
        memcpy(&w[16], o->a0, 16);
        memcpy(&w[20], o->a1, 16);
        memcpy(&w[24], o->x0, 16);
        memcpy(&w[28], o->x1, 16);
        memcpy(&w[32], o->y0, 16);
        memcpy(&w[36], o->y1, 16);
        memcpy(&w[40], o->r, 16);
    }
    const uint32_t qw = planes ? RD_PLAIN_CORNER_PLANES_QW : RD_PLAIN_CORNER_QW;
    memcpy(q, w, (size_t)qw * 16u);
    return qw;
}

static bool culledOut(const RdPlainOut *o)
{
    return o->pos[0] == 2.0f && o->pos[1] == 2.0f && o->pos[2] == 2.0f && o->pos[3] == 1.0f;
}

static uint32_t maxIndexValue(void)
{
    const uint32_t m = rhi_limits()->maxDrawIndexedIndexValue;
    return m == 0u ? 0xFFFFFFu : (m < 0xFFFFFFFEu ? m : 0xFFFFFFFEu);
}

bool rd__plain_draw_build(const uint32_t *values, uint32_t count, uint32_t drawZ, bool merge,
                          uint64_t *ibOff, uint32_t *outCount)
{
    if (!s_pd.ok || values == NULL || count < 3u || count % 3u != 0u) {
        rd__plain_draw_fallback("no command evaluated, or no list of whole triangles");
        return false;
    }
    const uint32_t kicks = s_pd.count - 2u;
    /* every value within the command */
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t kick = values[i] >> 2, corner = values[i] & 3u;
        if (corner > 2u || kick < s_pd.first + 2u || kick - s_pd.first - 2u >= kicks) {
            rd__plain_draw_fallback("an index value outside its command");
            return false;
        }
    }
    const uint64_t cBytes = (uint64_t)count * RD_PLAIN_CORNER_PLANES_QW * 16u;
    const uint64_t cOff = rd__ring_alloc(cBytes, 16);
    const uint64_t lOff = cOff == ~0ull ? ~0ull : rd__ring_alloc((uint64_t)count * 4u, 16);
    uint32_t q0 = 0;
    if (lOff == ~0ull || !rd__vu_ring_index(cOff, cBytes, &q0) ||
        (uint64_t)q0 + cBytes / 16u > maxIndexValue()) {
        rd__plain_draw_fallback("the ring full, or its corners past t5 or the index range");
        return false;
    }
    uint8_t *ring = g_rd.ringMap[rd__ring_slot()];
    uint32_t *list = (uint32_t *)(ring + lOff);
    if (++s_pd.stampNow == 0u) {
        memset(s_pd.stamp, 0, (size_t)s_pd.atCap * sizeof(*s_pd.stamp));
        s_pd.stampNow = 1u;
    }
    const int mode = fegetround();
    if (mode != FE_TONEAREST) {
        fesetround(FE_TONEAREST);
    }
    const RdPlainTriIn in = {&s_pd.cb,      &s_pd.fr, NULL, (const uint32_t (*)[4])s_pd.stream,
                             s_pd.streamQw, 0};
    uint32_t used = 0, n = 0, corners = 0;
    for (uint32_t t = 0; t < count; t += 3u) {
        uint32_t at[3];
        bool culled = true;
        for (uint32_t c = 0; c < 3u; c++) {
            const uint32_t v = values[t + c];
            const uint32_t kick = v >> 2, corner = v & 3u;
            const uint32_t j = kick - s_pd.first - 2u;
            const uint32_t slot = j * 3u + corner;
            if (s_pd.stamp[slot] == s_pd.stampNow) {
                at[c] = s_pd.at[slot];
                culled = culled && (s_pd.at[slot] & 0x80000000u) != 0u;
                at[c] &= 0x7FFFFFFFu;
                continue;
            }
            RdPlainOut o;
            rd_plain_corner(&in, kick, corner, &s_pd.vtx[j], &s_pd.tri[j], drawZ, merge, &o);
            /* the flat lanes where any is not 0 (the planes, or the fused
               pair's r.w alone) */
            static const float zero[28];
            const bool planes = memcmp(o.a0, zero, sizeof(zero)) != 0;
            const uint32_t qw = writeCorner(ring + cOff + (uint64_t)used * 16u, &o, planes);
            const bool cul = culledOut(&o);
            at[c] = q0 + used;
            used += qw;
            corners++;
            s_pd.stamp[slot] = s_pd.stampNow;
            s_pd.at[slot] = at[c] | (cul ? 0x80000000u : 0u);
            culled = culled && cul;
        }
        /* a triangle every corner of which is VU_CULLED draws nothing (the
           first kept where none is left, so the draw stays a draw) */
        if (!culled || (n == 0u && t + 3u >= count)) {
            list[n] = at[0];
            list[n + 1u] = at[1];
            list[n + 2u] = at[2];
            n += 3u;
        }
    }
    if (mode != FE_TONEAREST) {
        fesetround(mode);
    }
    *ibOff = lOff;
    *outCount = n;
    s_pd.draws++;
    if (s_pd.lastReplay != g_rd.replayCounter) {
        s_pd.lastReplay = g_rd.replayCounter;
        s_pd.replays++;
    }
    s_pd.trisIn += count / 3u;
    s_pd.trisOut += n / 3u;
    s_pd.values += n;
    s_pd.corners += corners;
    s_pd.bytes += (uint64_t)used * 16u + (uint64_t)n * 4u;
    g_rdPerf.uploadStreamBytes += (uint64_t)used * 16u + (uint64_t)n * 4u;
    return true;
}

void rd__plain_draw_shutdown(void)
{
    free(s_pd.stream);
    free(s_pd.vtx);
    free(s_pd.tri);
    free(s_pd.at);
    free(s_pd.stamp);
    s_pd.stream = NULL;
    s_pd.vtx = NULL;
    s_pd.tri = NULL;
    s_pd.at = NULL;
    s_pd.stamp = NULL;
    s_pd.streamCap = 0;
    s_pd.vtxCap = s_pd.triCap = s_pd.atCap = 0;
    s_pd.ok = false;
    s_pd.key = NULL;
}

int rd_plain_draw_stats_text(char *out, size_t cap)
{
    const int m = rd_plain_draw_mode();
    if (m == RD_PLAIN_DRAW_OFF) {
        if (cap > 0) {
            out[0] = '\0';
        }
        return 0;
    }
    if (m == RD_PLAIN_DRAW_COUNT) {
        return snprintf(out, cap,
                        "plain draw: counted: %llu draws of the record's prelit meshes over %llu "
                        "replays through the record: %llu triangles submitted, %llu index values "
                        "(vertex invocations at most), %u varying bytes a vertex",
                        (unsigned long long)s_pd.counted, (unsigned long long)s_pd.replays,
                        (unsigned long long)(s_pd.countedValues / 3u),
                        (unsigned long long)s_pd.countedValues, RD_PLAIN_VARYING_BYTES);
    }
    return snprintf(out, cap,
                    "plain draw: on: %llu draws of the record's prelit meshes over %llu replays "
                    "from the CPU's corners: %llu triangles submitted of %llu (%llu left out, "
                    "every corner culled), %llu index values (vertex invocations at most), %llu "
                    "corners written (%llu bytes with the lists), %u varying bytes a vertex; "
                    "%llu draws kept on the record path%s%s%s",
                    (unsigned long long)s_pd.draws, (unsigned long long)s_pd.replays,
                    (unsigned long long)s_pd.trisOut, (unsigned long long)s_pd.trisIn,
                    (unsigned long long)(s_pd.trisIn - s_pd.trisOut),
                    (unsigned long long)s_pd.values, (unsigned long long)s_pd.corners,
                    (unsigned long long)s_pd.bytes, RD_PLAIN_VARYING_BYTES,
                    (unsigned long long)s_pd.fallbacks, s_pd.why[0] ? " (the first: " : "",
                    s_pd.why, s_pd.why[0] ? ")" : "");
}
