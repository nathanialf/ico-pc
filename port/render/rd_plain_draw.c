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
#include "rd_plain_rule.h" /* rd_plain_verdict */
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
    /* for the draw being built (stamped): a shared corner's index value by
       its vertex, position code and side band (8 a vertex), a triangle's
       verdict by its kick */
    uint32_t *at, *stamp, stampNow, atCap;
    uint32_t *ver, *verStamp, verCap;
    /* counts over the process */
    uint64_t draws, replays, trisIn, trisOut, values, corners, shared, bytes, bytesUnshared,
        fallbacks, counted, countedValues;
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
    const uint32_t atOld = s_pd.atCap, verOld = s_pd.verCap;
    if (!grow((void **)&s_pd.at, &s_pd.atCap, 8u * c->count, sizeof(*s_pd.at)) ||
        !grow((void **)&s_pd.ver, &s_pd.verCap, c->count, sizeof(*s_pd.ver))) {
        return false;
    }
    if (s_pd.atCap != atOld || s_pd.stamp == NULL) {
        void *st = realloc(s_pd.stamp, (size_t)s_pd.atCap * sizeof(*s_pd.stamp));
        if (st == NULL) {
            return false;
        }
        s_pd.stamp = st;
    }
    if (s_pd.verCap != verOld || s_pd.verStamp == NULL) {
        void *st = realloc(s_pd.verStamp, (size_t)s_pd.verCap * sizeof(*s_pd.verStamp));
        if (st == NULL) {
            return false;
        }
        s_pd.verStamp = st;
    }
    memset(s_pd.stamp, 0, (size_t)s_pd.atCap * sizeof(*s_pd.stamp));
    memset(s_pd.verStamp, 0, (size_t)s_pd.verCap * sizeof(*s_pd.verStamp));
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
    /* the room a draw takes before it knows its corners: every value its
       own corner at its largest, and the list; a code 36 command's cut and
       kick draws take the range twice */
    const uint64_t one = (uint64_t)indexCount * (RD_PLAIN_CORNER_MAX_QW * 16u + 4u) + 64u;
    return 2u * one;
}

/* a corner into the ring at q in plain_corner.hlsl's form, kind its
   layout (the index value's low two bits): its qwords
     q0      pos
     q1      stq.xyz, col a byte a channel (R lowest)
     kind 1, 3: q2 plane.xy (else the plane is (1, 0))
     kind 2, 3: then six qwords: (r.x, r.y, a0 a byte a channel, bit 0 r.z,
                bit 1 r.w), a1, x0, x1, y0, y1 (else every flat lane 0) */
static uint32_t writeCorner(uint8_t *q, const RdPlainOut *o, uint32_t kind)
{
    uint32_t w[RD_PLAIN_CORNER_MAX_QW * 4];
    memset(w, 0, sizeof(w));
    memcpy(&w[0], o->pos, 16);
    memcpy(&w[4], o->stq, 12);
    uint32_t col = 0;
    for (int i = 0; i < 4; i++) {
        col |= ((uint32_t)o->col[i] & 255u) << (8 * i);
    }
    w[7] = col;
    uint32_t k = 8;
    if ((kind & 1u) != 0u) {
        memcpy(&w[k], o->plane, 8);
        k += 4;
    }
    if ((kind & 2u) != 0u) {
        memcpy(&w[k], o->r, 8);
        uint32_t a0 = 0;
        for (int i = 0; i < 4; i++) {
            a0 |= ((uint32_t)o->a0[i] & 255u) << (8 * i);
        }
        w[k + 2] = a0;
        w[k + 3] = (o->r[2] != 0.0f ? 1u : 0u) | (o->r[3] != 0.0f ? 2u : 0u);
        memcpy(&w[k + 4], o->a1, 16);
        memcpy(&w[k + 8], o->x0, 16);
        memcpy(&w[k + 12], o->x1, 16);
        memcpy(&w[k + 16], o->y0, 16);
        memcpy(&w[k + 20], o->y1, 16);
        k += 24;
    }
    memcpy(q, w, (size_t)k * 4u);
    return k / 4u;
}

/* whether a corner's lanes are what writeCorner's kind keeps (the plane
   (1, 0) or carried; the flat lanes 0, or a0 bytes, r.z and r.w 0 or 1):
   anything else (never from rd_plain_corner) keeps the record path */
static bool cornerFits(const RdPlainOut *o, uint32_t kind)
{
    for (int i = 0; i < 4; i++) {
        const float c = o->col[i], a = o->a0[i];
        if (!(c >= 0.0f && c <= 255.0f && c == (float)(uint32_t)c) ||
            !(a >= 0.0f && a <= 255.0f && a == (float)(uint32_t)a)) {
            return false;
        }
    }
    if ((kind & 2u) != 0u &&
        ((o->r[2] != 0.0f && o->r[2] != 1.0f) || (o->r[3] != 0.0f && o->r[3] != 1.0f))) {
        return false;
    }
    return true;
}

static uint32_t maxIndexValue(void)
{
    const uint32_t m = rhi_limits()->maxDrawIndexedIndexValue;
    return m == 0u ? 0xFFFFFFu : (m < 0xFFFFFFFEu ? m : 0xFFFFFFFEu);
}

/* the verdict of the command's triangle j under the draw's flags (stamped
   per draw): at | exact << 2 | beside << 3 | culled << 4 */
static uint32_t verdictOf(uint32_t j, uint32_t drawZ)
{
    if (s_pd.verStamp[j] == s_pd.stampNow) {
        return s_pd.ver[j];
    }
    uint32_t exact = 0, beside = 0, culled = 0;
    const uint32_t at = rd_plain_verdict(&s_pd.cb, s_pd.tri[j].a[0], s_pd.tri[j].c, drawZ, &exact,
                                         &beside, &culled);
    const uint32_t v = at | (exact << 2) | (beside << 3) | (culled << 4);
    s_pd.ver[j] = v;
    s_pd.verStamp[j] = s_pd.stampNow;
    return v;
}

static bool flatZero(const RdPlainOut *o)
{
    static const float zero[28];
    return memcmp(o->a0, zero, sizeof(zero)) == 0;
}

static bool planeDefault(const RdPlainOut *o)
{
    static const float def[2] = {1.0f, 0.0f};
    return memcmp(o->plane, def, sizeof(def)) == 0;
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
    if (++s_pd.stampNow == 0u) {
        memset(s_pd.stamp, 0, (size_t)s_pd.atCap * sizeof(*s_pd.stamp));
        memset(s_pd.verStamp, 0, (size_t)s_pd.verCap * sizeof(*s_pd.verStamp));
        s_pd.stampNow = 1u;
    }
    const uint32_t clip = s_pd.cb.rec[3] & ICO_VU_CLIP_MASK;
    const bool chainLater = (s_pd.cb.rec[3] & ICO_VU_TRI_CHAIN) != 0u;
    /* the verdicts first: the kept triangles and the room their corners
       can take (RD_PLAIN_CORNER_MAX_QW at most a corner) */
    uint32_t kept = 0;
    uint64_t unshared = 0;
    for (uint32_t t = 0; t < count; t += 3u) {
        bool culled = true;
        for (uint32_t c = 0; c < 3u; c++) {
            const uint32_t j = (values[t + c] >> 2) - s_pd.first - 2u;
            const uint32_t v = verdictOf(j, drawZ);
            culled = culled && (v & 16u) != 0u;
            /* the unshared form's bytes (a corner a value, its flat lanes
               with it at a provoking corner whose planes hold) */
            const bool planes = (values[t + c] & 3u) == 0u && (v & 4u) != 0u &&
                                s_pd.fr.vp[0] != 0.0f && (v & 16u) == 0u;
            unshared += 4u * 16u + (planes ? 7u * 16u : 0u) + 4u;
        }
        kept += culled ? 0u : 1u;
    }
    const uint32_t listN = kept != 0u ? 3u * kept : 3u;
    const uint64_t cBytes = (uint64_t)listN * RD_PLAIN_CORNER_MAX_QW * 16u;
    const uint64_t cOff = rd__ring_alloc(cBytes, 16);
    const uint64_t lOff = cOff == ~0ull ? ~0ull : rd__ring_alloc((uint64_t)listN * 4u, 16);
    uint32_t q0 = 0;
    if (lOff == ~0ull || !rd__vu_ring_index(cOff, cBytes, &q0) ||
        ((uint64_t)q0 + cBytes / 16u) * 4u + 3u > maxIndexValue()) {
        rd__plain_draw_fallback("the ring full, or its corners past t5 or the index range");
        return false;
    }
    uint8_t *ring = g_rd.ringMap[rd__ring_slot()];
    uint32_t *list = (uint32_t *)(ring + lOff);
    const int mode = fegetround();
    if (mode != FE_TONEAREST) {
        fesetround(FE_TONEAREST);
    }
    const RdPlainTriIn in = {&s_pd.cb,      &s_pd.fr, NULL, (const uint32_t (*)[4])s_pd.stream,
                             s_pd.streamQw, 0};
    uint32_t used = 0, n = 0, corners = 0, shared = 0;
    bool fits = true;
    for (uint32_t t = 0; t < count && fits; t += 3u) {
        bool culled = true;
        for (uint32_t c = 0; c < 3u; c++) {
            const uint32_t j = (values[t + c] >> 2) - s_pd.first - 2u;
            culled = culled && (verdictOf(j, drawZ) & 16u) != 0u;
        }
        /* a triangle every corner of which is VU_CULLED draws nothing (the
           first kept where none is, so the draw stays a draw) */
        if (culled && !(kept == 0u && t == 0u)) {
            continue;
        }
        for (uint32_t c = 0; c < 3u; c++) {
            const uint32_t v = values[t + c];
            const uint32_t kick = v >> 2, corner = v & 3u;
            const uint32_t j = kick - s_pd.first - 2u;
            const uint32_t ver = verdictOf(j, drawZ);
            /* a corner whose lanes depend on its vertex, position code and
               side band alone is shared: not a provoking corner with flat
               lanes, not one with the later bias (its triangle's) */
            const uint32_t vid = j + corner;
            const bool later =
                chainLater && (s_pd.tri[j].a[0] & RD_PLAIN_TF_LATER) != 0u && (ver & 16u) == 0u;
            const bool flatMaybe =
                corner == 0u && (ver & 16u) == 0u &&
                (((ver & 4u) != 0u && s_pd.fr.vp[0] != 0.0f) ||
                 (merge && clip == ICO_VU_CLIP_SCISSOR && (drawZ & ICO_VU_FUSED) != 0u));
            const bool share = !later && !flatMaybe;
            const uint32_t slot = vid * 8u + (ver & 3u) * 2u + ((ver >> 3) & 1u);
            if (share && s_pd.stamp[slot] == s_pd.stampNow) {
                list[n++] = s_pd.at[slot];
                shared++;
                continue;
            }
            RdPlainOut o;
            rd_plain_corner(&in, kick, corner, &s_pd.vtx[j], &s_pd.tri[j], drawZ, merge, &o);
            const uint32_t kind = (planeDefault(&o) ? 0u : 1u) | (flatZero(&o) ? 0u : 2u);
            if ((kind & 2u) != 0u && share) {
                fits = false; /* a flat lane where none was foreseen */
                break;
            }
            if (!cornerFits(&o, kind)) {
                fits = false;
                break;
            }
            const uint32_t q = q0 + used;
            used += writeCorner(ring + cOff + (uint64_t)used * 16u, &o, kind);
            const uint32_t value = q * 4u + kind;
            corners++;
            if (share) {
                s_pd.stamp[slot] = s_pd.stampNow;
                s_pd.at[slot] = value;
            }
            list[n++] = value;
        }
    }
    if (mode != FE_TONEAREST) {
        fesetround(mode);
    }
    if (!fits) {
        rd__plain_draw_fallback("a corner's lanes outside the packed form");
        return false;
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
    s_pd.shared += shared;
    s_pd.bytes += (uint64_t)used * 16u + (uint64_t)n * 4u;
    s_pd.bytesUnshared += unshared;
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
    free(s_pd.ver);
    free(s_pd.verStamp);
    s_pd.ver = s_pd.verStamp = NULL;
    s_pd.verCap = 0;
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
                    "every corner culled, their corners not evaluated), %llu index values "
                    "(vertex invocations at most), %llu corners written and %llu shared through "
                    "the list (%llu bytes with the lists, %llu in the unshared form), %u varying "
                    "bytes a vertex; %llu draws kept on the record path%s%s%s",
                    (unsigned long long)s_pd.draws, (unsigned long long)s_pd.replays,
                    (unsigned long long)s_pd.trisOut, (unsigned long long)s_pd.trisIn,
                    (unsigned long long)(s_pd.trisIn - s_pd.trisOut),
                    (unsigned long long)s_pd.values, (unsigned long long)s_pd.corners,
                    (unsigned long long)s_pd.shared, (unsigned long long)s_pd.bytes,
                    (unsigned long long)s_pd.bytesUnshared, RD_PLAIN_VARYING_BYTES,
                    (unsigned long long)s_pd.fallbacks, s_pd.why[0] ? " (the first: " : "",
                    s_pd.why, s_pd.why[0] ? ")" : "");
}
