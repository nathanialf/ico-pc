/* rd_vu_share_native_test.c: the native draw's shared lists of the skinned
 * meshes and of the later batches, and the two list shapes the native draw
 * never draws (port/render/rd_vu_share.c, rd_native_share.c; rd_native_share.h
 * says what and why).  Pure: no device.
 *
 *   rd_vu_share_native_test     (ctest rd_vu_share_native: ICO_RD_NATIVE_DRAW=1;
 *                                rd_vu_share_native_off: and ICO_RD_NATIVE_SHARE=0)
 *
 *   n1  a skinned strip of six vertices: a list under the new forms (none
 *       without them), every place naming its own vertex, a triangle's first
 *       value its own, no filler, six distinct values of twelve (six vertex
 *       invocations saved), no flag on the batch
 *   n2  a prelit strip with a later and a hidden triangle: the later batch's
 *       values (a plain triangle's every value names a plain triangle that
 *       has its vertex, a later triangle its own three, the hidden one its
 *       corner 0's three times), the hand-worked list, its distinct count;
 *       without the new forms the batch keeps the old rule's values; a plain
 *       batch's values the same under both
 *   n3  a batch hidden whole: RD_VU_SHARE_EMPTY, rd__vu_share_fillers_only
 *       true for it alone and false with a visible batch beside it
 *   n4  2000 random meshes (batches, strip breaks, hide and later marks, the
 *       three layouts): for every run of batches the native draw may take
 *       from the shared list, its smallest value a multiple of 4 and not
 *       every triangle a filler; a skinned list has no filler; every later
 *       batch's plain values name plain triangles
 *   n5  the decision: under ICO_RD_NATIVE_DRAW=1 asked and on, a skinned
 *       command a candidate, its list made, rd__native_share_skin taking a
 *       whole range and refusing a range off the batches, the bench's force
 *       off and back; under ICO_RD_NATIVE_SHARE=0 none of it
 *   n6  the counts and their text */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_native_share.h"
#include "rd_vu_share.h"
#include "shader_consts.h"

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

#define BOTH (RD_VU_SHARE_FORM_NATIVE | RD_VU_SHARE_FORM_NEW)

/* a mesh record of nv vertices of layout qpv, the kicks' triangles in the
 * order given, the batches (first vertex, vertex count, triangle count) back
 * to back */
static RdMeshRec *mesh(uint32_t qpv, uint32_t nv, const uint32_t *kicks, uint32_t nk,
                       const uint32_t (*bat)[3], uint32_t nb)
{
    RdMeshRec *m = calloc(1, sizeof(*m));
    m->vu = 1;
    m->qwPerVertex = qpv;
    m->vertexCount = nv;
    m->indexCount = nk * 3u;
    m->index = malloc((size_t)m->indexCount * 4u + 4u);
    for (uint32_t t = 0; t < nk; t++) {
        for (uint32_t c = 0; c < 3u; c++) {
            m->index[3u * t + c] = ICO_VU_INDEX(kicks[t], c);
        }
    }
    m->batchCount = nb;
    m->batches = calloc(nb ? nb : 1u, sizeof(RdVuBatchRec));
    uint32_t at = 0;
    for (uint32_t b = 0; b < nb; b++) {
        m->batches[b].firstVertex = bat[b][0];
        m->batches[b].vertexCount = bat[b][1];
        m->batches[b].firstIndex = at;
        m->batches[b].indexCount = bat[b][2] * 3u;
        at += bat[b][2] * 3u;
    }
    return m;
}

static void meshFree(RdMeshRec *m)
{
    rd__vu_share_free(m);
    free(m->index);
    free(m->batches);
    free(m->kickMark);
    free(m);
}

static void marks(RdMeshRec *m)
{
    m->kickMark = calloc(m->vertexCount ? m->vertexCount : 1u, 1);
    m->markCount = m->vertexCount;
}

static uint8_t markOf(const RdMeshRec *m, uint32_t k)
{
    return m->kickMark && k < m->markCount ? m->kickMark[k] : 0u;
}

static bool plain(const RdMeshRec *m, uint32_t k)
{
    return (markOf(m, k) & (ICO_VU_MARK_HIDE | ICO_VU_MARK_LATER)) == 0u;
}

/* the vertex a value names */
static uint32_t vtx(uint32_t value)
{
    return (value >> 2) - 2u + (value & 3u);
}

/* every place names its own vertex, a triangle's first value its own
   (hidden ones under the native draw: their three values one) */
static void sameVertices(const RdMeshRec *m, const char *what)
{
    for (uint32_t i = 0; m->indexShared && i < m->indexCount; i += 3u) {
        const uint32_t k = m->index[i] >> 2;
        const bool hidden =
            (markOf(m, k) & ICO_VU_MARK_HIDE) != 0u && m->qwPerVertex != RD_VU_QW_SKIN;
        for (uint32_t c = 0; c < 3u; c++) {
            const uint32_t s = m->indexShared[i + c];
            if (hidden) {
                CHECK(s == ICO_VU_INDEX(k, 0u), "%s: hidden triangle %u corner %u: %u", what, k, c,
                      s);
            } else {
                CHECK(vtx(s) == k - 2u + c && (s & 3u) < 3u, "%s: place %u names vertex %u", what,
                      i + c, vtx(s));
            }
        }
        CHECK(m->indexShared[i] == m->index[i], "%s: triangle %u's first value %u", what, k,
              m->indexShared[i]);
    }
}

static void n1(void)
{
    static const uint32_t kicks[] = {2, 3, 4, 5};
    static const uint32_t bat[][3] = {{0, 6, 4}};
    RdMeshRec *m = mesh(RD_VU_QW_SKIN, 6, kicks, 4, bat, 1);
    rd__vu_share_build_forms(m, RD_VU_SHARE_FORM_NATIVE);
    CHECK(m->indexShared == NULL, "n1: a skinned mesh without the new forms: a list");
    marks(m);
    m->kickMark[3] = ICO_VU_MARK_HIDE; /* read by no skinned draw: no filler */
    rd__vu_share_build_forms(m, BOTH);
    CHECK(m->indexShared != NULL && m->shareUnique != NULL, "n1: no skinned list");
    if (m->indexShared) {
        for (uint32_t i = 0; i < 12u; i++) {
            const uint32_t s = m->indexShared[i], o = m->index[i];
            CHECK(vtx(s) == vtx(o), "n1: place %u names vertex %u, not %u", i, vtx(s), vtx(o));
        }
        for (uint32_t i = 0; i < 12u; i += 3u) {
            CHECK(m->indexShared[i] != m->indexShared[i + 1u] ||
                      m->indexShared[i] != m->indexShared[i + 2u],
                  "n1: triangle %u a filler", i / 3u);
        }
        CHECK(m->shareUnique[0] == 6u, "n1: %u (flags and count), want 6 and no flag",
              m->shareUnique[0]);
    }
    meshFree(m);
}

static void n2(void)
{
    /* one batch, vertices 0..7, kicks 2..7: kick 4 later, kick 6 hidden */
    static const uint32_t kicks[] = {2, 3, 4, 5, 6, 7};
    static const uint32_t bat[][3] = {{0, 8, 6}};
    RdMeshRec *m = mesh(RD_VU_QW_PRELIT, 8, kicks, 6, bat, 1);
    marks(m);
    m->kickMark[4] = ICO_VU_MARK_LATER;
    m->kickMark[6] = ICO_VU_MARK_HIDE;
    rd__vu_share_build_forms(m, BOTH);
    CHECK(m->indexShared != NULL, "n2: no list");
    if (m->indexShared) {
        sameVertices(m, "n2");
        /* plain kicks 2, 3, 5, 7: vertex 0 by kick 2 (8), 1 by 3 (12),
           2 by kick 2 corner 2 (kick 4 is later: 10), 3 by 5 (20), 4 by
           kick 5 corner 1 (kick 6 hidden: 21), 5 by 7 (28), 6 by kick 7
           corner 1 (29), 7 by kick 7 corner 2 (30); kick 4 its own
           16 17 18; kick 6 its corner 0 three times (24) */
        static const uint32_t want[] = {8,  12, 10, 12, 10, 20, 16, 17, 18,
                                        20, 21, 28, 24, 24, 24, 28, 29, 30};
        for (uint32_t i = 0; i < 18u; i++) {
            CHECK(m->indexShared[i] == want[i], "n2: place %u: %u, want %u", i, m->indexShared[i],
                  want[i]);
        }
        /* eight vertices by plain values, three of the later one, one of the
           hidden one */
        CHECK((m->shareUnique[0] & RD_VU_SHARE_COUNT) == 12u, "n2: %u distinct, want 12",
              m->shareUnique[0] & RD_VU_SHARE_COUNT);
        CHECK((m->shareUnique[0] & RD_VU_SHARE_LATER) != 0u &&
                  (m->shareUnique[0] & RD_VU_SHARE_EMPTY) == 0u,
              "n2: flags %08x", m->shareUnique[0]);
        for (uint32_t i = 0; i < 18u; i++) {
            const uint32_t k = m->index[i] >> 2;
            if (plain(m, k)) {
                CHECK(plain(m, m->indexShared[i] >> 2), "n2: place %u names a marked triangle", i);
            }
        }
    }
    /* without the new forms: the old rule's values in the later batch */
    rd__vu_share_build_forms(m, RD_VU_SHARE_FORM_NATIVE);
    if (m->indexShared) {
        CHECK(m->indexShared[2] == ICO_VU_INDEX(4u, 0u) &&
                  m->indexShared[6] == ICO_VU_INDEX(4u, 0u),
              "n2: the old rule: vertex 2 by kick 4's corner 0 (%u, %u)", m->indexShared[2],
              m->indexShared[6]);
    }
    meshFree(m);
    /* a plain batch: the same values under both */
    static const uint32_t k2[] = {2, 3, 4, 5};
    static const uint32_t b2[][3] = {{0, 6, 4}};
    RdMeshRec *a = mesh(RD_VU_QW_PRELIT, 6, k2, 4, b2, 1);
    RdMeshRec *b = mesh(RD_VU_QW_PRELIT, 6, k2, 4, b2, 1);
    rd__vu_share_build_forms(a, RD_VU_SHARE_FORM_NATIVE);
    rd__vu_share_build_forms(b, BOTH);
    CHECK(a->indexShared && b->indexShared && memcmp(a->indexShared, b->indexShared, 48) == 0 &&
              a->shareUnique[0] == b->shareUnique[0],
          "n2: a plain batch's values differ between the forms");
    meshFree(a);
    meshFree(b);
}

static void n3(void)
{
    /* batch 0 hidden whole (kicks 2, 3), batch 1 visible (kicks 7, 8) */
    static const uint32_t kicks[] = {2, 3, 7, 8};
    static const uint32_t bat[][3] = {{0, 4, 2}, {5, 4, 2}};
    RdMeshRec *m = mesh(RD_VU_QW_PRELIT, 9, kicks, 4, bat, 2);
    marks(m);
    m->kickMark[2] = ICO_VU_MARK_HIDE;
    m->kickMark[3] = ICO_VU_MARK_HIDE;
    rd__vu_share_build_forms(m, BOTH);
    CHECK(m->shareUnique != NULL, "n3: no list");
    if (m->shareUnique) {
        CHECK((m->shareUnique[0] & RD_VU_SHARE_EMPTY) != 0u, "n3: batch 0 not hidden whole");
        CHECK((m->shareUnique[1] & RD_VU_SHARE_EMPTY) == 0u, "n3: batch 1 hidden whole");
        CHECK(rd__vu_share_fillers_only(m, 0, 1), "n3: batch 0 alone: not fillers only");
        CHECK(!rd__vu_share_fillers_only(m, 0, 2), "n3: both batches: fillers only");
        CHECK(!rd__vu_share_fillers_only(m, 1, 2), "n3: batch 1 alone: fillers only");
        CHECK(!rd__vu_share_fillers_only(m, 1, 1), "n3: an empty range: fillers only");
    }
    /* not under the record path's own list (no fillers made there) */
    rd__vu_share_build_forms(m, 0u);
    CHECK(m->shareUnique == NULL || (m->shareUnique[0] & RD_VU_SHARE_EMPTY) == 0u,
          "n3: hidden whole without the native draw");
    meshFree(m);
}

static uint32_t s_seed = 0x2545F491u;

static uint32_t rnd(uint32_t n)
{
    s_seed = s_seed * 1664525u + 1013904223u;
    return (s_seed >> 8) % n;
}

/* the shapes: for every run of batches b0 .. b1 - 1 a native draw may take
   from the shared list, its smallest value a multiple of 4 and not every
   triangle a filler */
static void shapes(const RdMeshRec *m, int it)
{
    for (uint32_t b0 = 0; b0 < m->batchCount; b0++) {
        for (uint32_t b1 = b0 + 1u; b1 <= m->batchCount; b1++) {
            if (rd__vu_share_fillers_only(m, b0, b1)) {
                continue; /* never drawn from the shared list */
            }
            const uint32_t i0 = m->batches[b0].firstIndex;
            const uint32_t i1 = m->batches[b1 - 1u].firstIndex + m->batches[b1 - 1u].indexCount;
            uint32_t lo = UINT32_MAX;
            bool any = false;
            for (uint32_t i = i0; i < i1; i += 3u) {
                const uint32_t *t = &m->indexShared[i];
                lo = t[0] < lo ? t[0] : lo;
                lo = t[1] < lo ? t[1] : lo;
                lo = t[2] < lo ? t[2] : lo;
                any = any || t[0] != t[1] || t[0] != t[2];
            }
            if (i1 > i0) {
                CHECK(lo % 4u == 0u, "n4 mesh %d: batches %u..%u: smallest value %u", it, b0,
                      b1 - 1u, lo);
                CHECK(any, "n4 mesh %d: batches %u..%u: fillers alone", it, b0, b1 - 1u);
            }
        }
    }
}

static void n4(void)
{
    static const uint32_t layouts[] = {RD_VU_QW_PRELIT, RD_VU_QW_LIT, RD_VU_QW_SKIN};
    int lists = 0, laterBatches = 0, emptyBatches = 0, skinLists = 0;
    for (int it = 0; it < 2000; it++) {
        const uint32_t nb = 1u + rnd(4u);
        uint32_t kicks[256], bat[4][3], nk = 0, v = 0;
        for (uint32_t b = 0; b < nb; b++) {
            const uint32_t nv = 3u + rnd(12u);
            uint32_t tris = 0;
            /* a strip with random breaks: a vertex after a break starts
               again two vertices on */
            for (uint32_t k = v + 2u; k < v + nv; k++) {
                if (rnd(5u) != 0u) {
                    kicks[nk++] = k;
                    tris++;
                }
            }
            if (tris == 0u) {
                kicks[nk++] = v + 2u;
                tris = 1u;
            }
            bat[b][0] = v;
            bat[b][1] = nv;
            bat[b][2] = tris;
            v += nv + rnd(2u); /* apart, or back to back */
        }
        RdMeshRec *m = mesh(layouts[rnd(3u)], v, kicks, nk, (const uint32_t (*)[3])bat, nb);
        marks(m);
        const uint32_t mode = rnd(4u); /* 0 none, 1 some, 2 many, 3 a batch hidden whole */
        for (uint32_t t = 0; t < nk; t++) {
            const uint32_t r = rnd(8u);
            if (mode == 1u && r == 0u) {
                m->kickMark[kicks[t]] = ICO_VU_MARK_HIDE;
            } else if (mode == 1u && r == 1u) {
                m->kickMark[kicks[t]] = ICO_VU_MARK_LATER;
            } else if (mode == 2u && r < 4u) {
                m->kickMark[kicks[t]] = r < 2u ? ICO_VU_MARK_HIDE : ICO_VU_MARK_LATER;
            } else if (mode == 3u && m->index[0] >> 2 <= kicks[t] &&
                       t < m->batches[0].indexCount / 3u) {
                m->kickMark[kicks[t]] = ICO_VU_MARK_HIDE;
            }
        }
        rd__vu_share_build_forms(m, BOTH);
        if (m->indexShared != NULL) {
            lists++;
            skinLists += m->qwPerVertex == RD_VU_QW_SKIN ? 1 : 0;
            sameVertices(m, "n4");
            shapes(m, it);
            for (uint32_t b = 0; b < nb; b++) {
                const RdVuBatchRec *br = &m->batches[b];
                const bool later = (m->shareUnique[b] & RD_VU_SHARE_LATER) != 0u;
                laterBatches += later ? 1 : 0;
                emptyBatches += (m->shareUnique[b] & RD_VU_SHARE_EMPTY) != 0u ? 1 : 0;
                for (uint32_t i = br->firstIndex; i < br->firstIndex + br->indexCount; i++) {
                    const uint32_t k = m->index[i] >> 2;
                    if (m->qwPerVertex == RD_VU_QW_SKIN) {
                        CHECK((m->shareUnique[b] & ~RD_VU_SHARE_COUNT) == 0u,
                              "n4 mesh %d: a skinned batch flagged", it);
                    } else if (later && plain(m, k)) {
                        CHECK(plain(m, m->indexShared[i] >> 2),
                              "n4 mesh %d: place %u of a later batch names a marked triangle", it,
                              i);
                    }
                }
            }
            if (m->qwPerVertex == RD_VU_QW_SKIN) {
                for (uint32_t i = 0; i < m->indexCount; i += 3u) {
                    const uint32_t *t = &m->indexShared[i];
                    CHECK(t[0] != t[1] || t[0] != t[2], "n4 mesh %d: a skinned filler", it);
                }
            }
        }
        meshFree(m);
    }
    printf("rd_vu_share_native_test: n4: %d lists (%d skinned), %d later batches, %d hidden "
           "whole\n",
           lists, skinLists, laterBatches, emptyBatches);
    /* the walk met every shape it is for */
    CHECK(lists > 1000 && skinLists > 100 && laterBatches > 100 && emptyBatches > 10,
          "n4: %d lists, %d skinned, %d later batches, %d hidden whole", lists, skinLists,
          laterBatches, emptyBatches);
}

static void n5(void)
{
    const char *w = getenv("ICO_RD_NATIVE_SHARE");
    const bool off = w != NULL && strcmp(w, "0") == 0;
    CHECK(rd__native_share_asked() == !off, "n5: asked %d under ICO_RD_NATIVE_SHARE=%s",
          (int)rd__native_share_asked(), w ? w : "(unset)");
    CHECK(rd__native_share_on() == !off, "n5: on %d", (int)rd__native_share_on());
    RdCmd c;
    RdVuPayload p;
    memset(&c, 0, sizeof(c));
    memset(&p, 0, sizeof(p));
    c.type = RDC_SKINNED;
    p.prog = RD_PROG_SKIN;
    CHECK(rd__vu_share_candidate(&c, &p) == !off, "n5: a skinned command a candidate: %d",
          (int)rd__vu_share_candidate(&c, &p));
    static const uint32_t kicks[] = {2, 3, 4, 5};
    static const uint32_t bat[][3] = {{0, 6, 4}};
    RdMeshRec *m = mesh(RD_VU_QW_SKIN, 6, kicks, 4, bat, 1);
    rd__vu_share_consider(m, &c, &p);
    CHECK((m->indexShared != NULL) == !off, "n5: the skinned list made: %d",
          m->indexShared != NULL);
    uint32_t saved = 99;
    CHECK(rd__native_share_skin(m, 0, 1, 0, 12, &saved) == !off && saved == (off ? 0u : 6u),
          "n5: the skinned form: saved %u", saved);
    CHECK(!rd__native_share_skin(m, 0, 1, 3, 12, &saved) && saved == 0u,
          "n5: a range off the batches taken");
    CHECK(!rd__native_share_later(m, 0, 1, 0, 12, &saved), "n5: a skinned mesh's later form");
    const int before = rd__native_share_force(0);
    CHECK(!rd__native_share_on() && !rd__native_share_skin(m, 0, 1, 0, 12, &saved),
          "n5: forced off: on");
    (void)rd__native_share_force(before);
    CHECK(rd__native_share_on() == !off, "n5: the force given back");
    meshFree(m);
}

static void n6(void)
{
    rd__native_share_reset();
    rd__native_share_drawn(true, 10u, 30u, 12u);
    rd__native_share_drawn(false, 4u, 12u, 8u);
    rd__native_share_skipped(5u);
    uint64_t d, v, i;
    rd__native_share_totals(&d, &v, &i);
    CHECK(d == 2u && v == 42u && i == 20u, "n6: totals %llu %llu %llu", (unsigned long long)d,
          (unsigned long long)v, (unsigned long long)i);
    char t[400];
    const int n = rd__native_share_text(t, sizeof(t));
    const char *w = getenv("ICO_RD_NATIVE_SHARE");
    const bool off = w != NULL && strcmp(w, "0") == 0;
    const char *want =
        off ? "shared vertices of the skinned and later-marked meshes: off (the tests' "
              "ICO_RD_NATIVE_SHARE=0): 2 draws (1 skinned, 1 in the marks form), 14 triangles, 20 "
              "vertex invocations of 42 index values, 1 draws of hidden batches alone drawn as "
              "nothing (5 triangles)"
            : "shared vertices of the skinned and later-marked meshes: on: 2 draws (1 skinned, 1 "
              "in the marks form), 14 triangles, 20 vertex invocations of 42 index values, 1 "
              "draws of hidden batches alone drawn as nothing (5 triangles)";
    CHECK(n > 0 && strcmp(t, want) == 0, "n6: the text:\n  %s\nwant\n  %s", t, want);
    rd__native_share_reset();
    rd__native_share_totals(&d, &v, &i);
    CHECK(d == 0u && v == 0u && i == 0u, "n6: not reset");
}

int main(void)
{
    n1();
    n2();
    n3();
    n4();
    n5();
    n6();
    if (s_fail) {
        printf("rd_vu_share_native_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_vu_share_native_test: ok\n");
    return 0;
}
