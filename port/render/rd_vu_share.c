/* rd_vu_share.c: shared vertices for clip-mode-none strips: the shared
 * list's making, a draw's verdict, the counts and their texts
 * (rd_vu_share.h says what and why). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_native.h"
#include "rd_native_share.h"
#include "rd_vtx_pos.h" /* the position-only stream after the lists */
#include "rd_vu_share.h"
#include "shader_consts.h"

bool rd_vu_share_word(const char *e)
{
    return !(e != NULL && (strcmp(e, "0") == 0 || strcmp(e, "off") == 0));
}

bool rd__vu_share_on(void)
{
    static int s_on = -1;
    if (s_on < 0) {
        s_on = rd_vu_share_word(getenv("ICO_RD_VU_SHARE")) ? 1 : 0;
    }
    return s_on != 0;
}

void rd__vu_share_free(RdMeshRec *m)
{
    if (m == NULL) {
        return;
    }
    free(m->indexShared);
    free(m->shareUnique);
    m->indexShared = NULL;
    m->shareUnique = NULL;
}

/* the form rd_vu_share.h names: batches back to back in index order, whole
 * triangles, vertex ranges in order and apart */
static bool batchesInOrder(const RdMeshRec *m)
{
    uint32_t at = 0, vEnd = 0;
    for (uint32_t b = 0; b < m->batchCount; b++) {
        const RdVuBatchRec *br = &m->batches[b];
        if (br->firstIndex != at || br->indexCount % 3u != 0u || br->firstVertex < vEnd ||
            (uint64_t)br->firstVertex + br->vertexCount > m->vertexCount) {
            return false;
        }
        at += br->indexCount;
        vEnd = br->firstVertex + br->vertexCount;
    }
    return at == m->indexCount;
}

static uint64_t s_markScans;

uint64_t rd__vu_share_mark_scans(void)
{
    return s_markScans;
}

void rd__vu_share_build(RdMeshRec *m)
{
    /* the native draw (rd_native.h) draws every mesh it takes from this
       list: made where it saves nothing too, and for the lit meshes; the
       skinned meshes' and the later batches' forms where they are asked
       for (rd_native_share.h) */
    const bool native = rd_native_draw_mode() != RD_NATIVE_DRAW_OFF;
    rd__vu_share_build_forms(m, native ? RD_VU_SHARE_FORM_NATIVE |
                                             (rd__native_share_asked() ? RD_VU_SHARE_FORM_NEW : 0u)
                                       : 0u);
}

static uint8_t markOf(const RdMeshRec *m, uint32_t k)
{
    return m->kickMark != NULL && k < m->markCount ? m->kickMark[k] : 0u;
}

/* a batch with a later mark, the marks form's values (rd_vu_share.h): a
   plain triangle's corner (no hide, no later mark) the value of a plain
   triangle that has its vertex (its own provoking value v + 2 where that
   triangle is plain, else the first plain triangle's in the list), a later
   triangle its own three, a hidden one its corner 0's three times; canon
   and kicked as the build's (kicked: the batch's kicks); the batch's
   distinct values */
static uint32_t laterForm(const RdMeshRec *m, uint32_t i0, uint32_t i1, uint32_t v0, uint32_t v1,
                          uint32_t *canon, const uint8_t *kicked, uint32_t *shared)
{
    const uint8_t odd = ICO_VU_MARK_HIDE | ICO_VU_MARK_LATER;
    for (uint32_t v = v0; v < v1; v++) {
        canon[v] = UINT32_MAX;
    }
    uint32_t n = 0;
    for (uint32_t i = i0; i < i1; i += 3u) {
        const uint32_t k = m->index[i] >> 2;
        const uint8_t mk = markOf(m, k);
        if ((mk & odd) != 0u) {
            const bool hidden = (mk & ICO_VU_MARK_HIDE) != 0u;
            for (uint32_t c = 0; c < 3u; c++) {
                shared[i + c] = ICO_VU_INDEX(k, hidden ? 0u : c);
            }
            n += hidden ? 1u : 3u;
            continue;
        }
        for (uint32_t c = 0; c < 3u; c++) {
            const uint32_t v = k - 2u + c;
            if (canon[v] == UINT32_MAX) {
                const bool own = v + 2u < v1 && kicked[v + 2u] && (markOf(m, v + 2u) & odd) == 0u;
                canon[v] = own ? ICO_VU_INDEX(v + 2u, 0u) : ICO_VU_INDEX(k, c);
                n++;
            }
            shared[i + c] = canon[v];
        }
    }
    return n;
}

bool rd__vu_share_fillers_only(const RdMeshRec *m, uint32_t first, uint32_t last)
{
    if (m == NULL || m->shareUnique == NULL || first >= last || last > m->batchCount) {
        return false;
    }
    for (uint32_t b = first; b < last; b++) {
        if ((m->shareUnique[b] & RD_VU_SHARE_EMPTY) == 0u) {
            return false;
        }
    }
    return true;
}

void rd__vu_share_build_forms(RdMeshRec *m, unsigned forms)
{
    rd__vu_share_free(m);
    const bool native = (forms & RD_VU_SHARE_FORM_NATIVE) != 0u;
    const bool fresh = native && (forms & RD_VU_SHARE_FORM_NEW) != 0u;
    /* a skinned mesh: the cluster program reads no hide or later mark, so
       no filler and no marks flag (its native draw reads every triangle) */
    const bool skin = m != NULL && m->qwPerVertex == RD_VU_QW_SKIN;
    if (m == NULL || !m->vu ||
        (m->qwPerVertex != RD_VU_QW_PRELIT && !(native && m->qwPerVertex == RD_VU_QW_LIT) &&
         !(fresh && skin)) ||
        m->index == NULL || m->batches == NULL || m->batchCount == 0 || m->indexCount < 3u ||
        m->indexCount % 3u != 0u || m->tiledFrom != 0u || m->vertexCount < 3u ||
        m->vertexCount >= ICO_VU_INDEX_KICK_LIMIT || !batchesInOrder(m)) {
        return;
    }
    uint32_t *shared = malloc((size_t)m->indexCount * 4u);
    uint32_t *unique = calloc(m->batchCount, sizeof(uint32_t));
    uint32_t *canon = malloc((size_t)m->vertexCount * 4u);
    uint8_t *kicked = calloc(m->vertexCount, 1);
    bool ok = shared && unique && canon && kicked;
    uint64_t distinct = 0;
    for (uint32_t b = 0; ok && b < m->batchCount; b++) {
        const RdVuBatchRec *br = &m->batches[b];
        const uint32_t i0 = br->firstIndex, i1 = br->firstIndex + br->indexCount;
        const uint32_t v0 = br->firstVertex, v1 = br->firstVertex + br->vertexCount;
        /* the form, and the batch's kicks */
        for (uint32_t i = i0; ok && i < i1; i += 3u) {
            const uint32_t k = m->index[i] >> 2;
            ok = m->index[i] == ICO_VU_INDEX(k, 0u) && m->index[i + 1u] == ICO_VU_INDEX(k, 1u) &&
                 m->index[i + 2u] == ICO_VU_INDEX(k, 2u) && k >= 2u && k - 2u >= v0 && k < v1 &&
                 kicked[k] == 0u;
            if (ok) {
                kicked[k] = 1u;
            }
        }
        for (uint32_t v = v0; ok && v < v1; v++) {
            canon[v] = UINT32_MAX;
        }
        /* each vertex's value: its own triangle's corner 0 where that
           triangle is in the batch, else its first triangle's corner */
        uint32_t n = 0;
        for (uint32_t i = i0; ok && i < i1; i += 3u) {
            const uint32_t k = m->index[i] >> 2;
            for (uint32_t c = 0; c < 3u; c++) {
                const uint32_t v = k - 2u + c;
                if (canon[v] == UINT32_MAX) {
                    /* v + 2 < v1 keeps the kick in this batch's vertices */
                    canon[v] = v + 2u < v1 && kicked[v + 2u] ? ICO_VU_INDEX(v + 2u, 0u)
                                                             : ICO_VU_INDEX(k, c);
                    n++;
                }
                shared[i + c] = canon[v];
            }
        }
        /* the hide and later marks of the batch's kicks, once (a triangle
           the verdict may cull or whose depth the later bias moves); under
           the native draw a hidden triangle's three values made one (zero
           area: drawn nowhere, as the hide mark's cull) */
        bool marked = false, later = false;
        uint32_t hiddenTris = 0;
        for (uint32_t i = i0; ok && !skin && m->kickMark && i < i1; i += 3u) {
            const uint32_t k = m->index[i] >> 2;
            const uint8_t mk = k < m->markCount ? m->kickMark[k] : 0u;
            marked = marked || (mk & (ICO_VU_MARK_HIDE | ICO_VU_MARK_LATER)) != 0u;
            later = later || (mk & ICO_VU_MARK_LATER) != 0u;
            if ((mk & ICO_VU_MARK_HIDE) != 0u && native) {
                shared[i + 1u] = shared[i];
                shared[i + 2u] = shared[i];
                hiddenTris++;
            }
        }
        /* a later batch's marks form values (made where the native draw's
           new forms are asked for: else no draw reads this batch's values) */
        if (ok && later && fresh) {
            n = laterForm(m, i0, i1, v0, v1, canon, kicked, shared);
        }
        /* hidden whole: every value a filler (never drawn from this list) */
        const bool empty = native && hiddenTris > 0u && hiddenTris * 3u == i1 - i0;
        unique[b] = n | (marked ? RD_VU_SHARE_MARKED : 0u) | (later ? RD_VU_SHARE_LATER : 0u) |
                    (empty ? RD_VU_SHARE_EMPTY : 0u);
        distinct += n;
    }
    s_markScans++;
    free(canon);
    free(kicked);
    if (!ok || (distinct >= m->indexCount && !native)) {
        free(shared);
        free(unique);
        return;
    }
    m->indexShared = shared;
    m->shareUnique = unique;
}

bool rd__vu_share_candidate(const RdCmd *c, const RdVuPayload *p)
{
    /* codes 32 and 36 too under the native draw (rd_native.h: its draws
       take the shared list; the record path keeps the list for them,
       rd__vu_share_draw's RD_VU_SHARE_CLIP), and the lit meshes' commands
       (normal_l: every code a clip mode, so the same) */
    const bool native = rd_native_draw_mode() != RD_NATIVE_DRAW_OFF;
    const bool lit = p != NULL && (p->prog == RD_PROG_LIT || p->prog == RD_PROG_LIT_SPEC ||
                                   p->prog == RD_PROG_REFLECT);
    /* and a skinned command's mesh where the native draw's new forms are
       asked for (rd_native_share.h: the cluster program, no chain plane) */
    const bool skin = p != NULL && (p->prog == RD_PROG_SKIN || p->prog == RD_PROG_SKIN_SPEC);
    if (c != NULL && c->type == RDC_SKINNED) {
        return skin && native && rd__native_share_asked();
    }
    return c != NULL && p != NULL && c->type == RDC_MESH &&
           ((p->prog == RD_PROG_PRELIT && (p->clip == RD_VU_CLIP_NONE || native)) ||
            (lit && native)) &&
           c->b[5] == 0;
}

/* whether rd__vu_share_consider makes m's list for c now */
static bool considerBuilds(const RdMeshRec *m, const RdCmd *c, const RdVuPayload *p)
{
    return m != NULL && !m->shareTried && !m->transient && rd__vu_share_candidate(c, p);
}

void rd__vu_share_consider(RdMeshRec *m, const RdCmd *c, const RdVuPayload *p)
{
    if (!considerBuilds(m, c, p)) {
        return;
    }
    m->shareTried = 1;
    rd__vu_share_build(m);
    if (m->indexShared && (p->clip != RD_VU_CLIP_NONE || p->prog != RD_PROG_PRELIT)) {
        rd__native_list_made((uint64_t)m->indexCount * 4u); /* for the native draw alone */
    }
    if (m->indexShared && m->gpuChunk) {
        m->gpuDirty = 1;      /* the device copy again, with the list (rd_upload.c) */
        m->gpuIndexDirty = 1; /* its lists into a fresh block (rd_arena_guard.h) */
    }
}

uint64_t rd__mesh_ring_bytes(const RdMeshRec *m, const RdCmd *c, const RdVuPayload *p,
                             uint64_t align)
{
    const uint64_t a = align > 16u ? align : 16u;
    const uint64_t lists = m->indexShared || considerBuilds(m, c, p) ? 2u : 1u;
    return (uint64_t)m->vertexCount * m->qwPerVertex * 16u + (uint64_t)rd__mesh_mark_qw(m) * 16u +
           (uint64_t)m->indexCount * 4u * lists + 2u * a + rd__vtx_pos_ring_bytes(m);
}

uint64_t rd__mesh_list_bytes(const RdMeshRec *m)
{
    return (uint64_t)m->indexCount * 4u * (m->indexShared ? 2u : 1u);
}

uint64_t rd__mesh_index_bytes(const RdMeshRec *m)
{
    const uint64_t lists = rd__mesh_list_bytes(m);
    return lists + rd__vtx_pos_tail_bytes(m, lists);
}

void rd__mesh_write_indices(const RdMeshRec *m, uint8_t *dst)
{
    if (m->indexCount != 0u) {
        memcpy(dst, m->index, (size_t)m->indexCount * 4u);
    }
    if (m->indexCount != 0u && m->indexShared) {
        memcpy(dst + (size_t)m->indexCount * 4u, m->indexShared, (size_t)m->indexCount * 4u);
    }
    rd__vtx_pos_write(m, rd__mesh_list_bytes(m), dst); /* its position-only stream */
}

/* the last verdict's triangles, for the rd__vu_share_kept after it (the
   replay's thread alone writes and reads it) */
static uint32_t s_lastTris;

int rd__vu_share_draw(const RdMeshRec *m, uint8_t type, uint32_t rule, uint32_t chain,
                      uint32_t flags, bool recorded, uint32_t first, uint32_t last,
                      uint32_t firstIndex, uint32_t end, uint32_t *saved)
{
    *saved = 0;
    s_lastTris = 0;
    if (m == NULL || type != RDC_MESH) {
        return -1;
    }
    s_lastTris = end > firstIndex ? (end - firstIndex) / 3u : 0u;
    /* the two that were left uncounted until v0.11.14, told apart for the
       log (issue 179: 4 % saved in the boat scene, the reasons not known) */
    if ((rule & ICO_VU_CLIP_MASK) != ICO_VU_CLIP_NONE) {
        return RD_VU_SHARE_CLIP;
    }
    if (!recorded) {
        return RD_VU_SHARE_NOREC;
    }
    if (!rd__vu_share_on()) {
        return RD_VU_SHARE_OFF;
    }
    if (m->indexShared == NULL || m->shareUnique == NULL) {
        return RD_VU_SHARE_FORM;
    }
    if (chain != 0u) {
        return RD_VU_SHARE_CHAIN;
    }
    if ((flags & ICO_VU_PROBE) != 0u || m->tiledFrom != 0u || first >= last ||
        last > m->batchCount || m->batches[first].firstIndex != firstIndex ||
        m->batches[last - 1u].firstIndex + m->batches[last - 1u].indexCount != end) {
        return RD_VU_SHARE_OTHER;
    }
    /* the hide and later marks, decided per batch at the build */
    uint32_t distinct = 0;
    for (uint32_t b = first; b < last; b++) {
        if ((m->shareUnique[b] & RD_VU_SHARE_MARKED) != 0u) {
            return RD_VU_SHARE_MARKS;
        }
        distinct += m->shareUnique[b] & RD_VU_SHARE_COUNT; /* (no flag on an unmarked batch) */
    }
    const uint32_t count = end - firstIndex;
    *saved = count > distinct ? count - distinct : 0u;
    return RD_VU_SHARE_YES;
}

/* The counts: the run's (the tool's stats) and the window's block (taken
   by rd_vu_share_text from another thread: atomics) */
static uint64_t s_tris, s_saved, s_rec, s_draws;
static uint64_t s_kept[RD_VU_SHARE_WHY_COUNT];
static uint64_t s_bTris, s_bSaved, s_bRec;
static uint64_t s_bKept[RD_VU_SHARE_WHY_COUNT]; /* the block's, in triangles */

void rd__vu_share_note(uint32_t tris, bool shared, uint32_t saved)
{
    __atomic_fetch_add(&s_rec, tris, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_bRec, tris, __ATOMIC_RELAXED);
    if (shared) {
        __atomic_fetch_add(&s_draws, 1u, __ATOMIC_RELAXED);
        __atomic_fetch_add(&s_tris, tris, __ATOMIC_RELAXED);
        __atomic_fetch_add(&s_saved, saved, __ATOMIC_RELAXED);
        __atomic_fetch_add(&s_bTris, tris, __ATOMIC_RELAXED);
        __atomic_fetch_add(&s_bSaved, saved, __ATOMIC_RELAXED);
    }
}

void rd__vu_share_kept(int why)
{
    if (why > RD_VU_SHARE_YES && why < RD_VU_SHARE_WHY_COUNT) {
        __atomic_fetch_add(&s_kept[why], 1u, __ATOMIC_RELAXED);
        __atomic_fetch_add(&s_bKept[why], s_lastTris, __ATOMIC_RELAXED);
    }
}

void rd__vu_share_totals(uint64_t *sharedTris, uint64_t *saved, uint64_t *recordedTris,
                         uint64_t *sharedDraws)
{
    *sharedTris = __atomic_load_n(&s_tris, __ATOMIC_RELAXED);
    *saved = __atomic_load_n(&s_saved, __ATOMIC_RELAXED);
    *recordedTris = __atomic_load_n(&s_rec, __ATOMIC_RELAXED);
    *sharedDraws = __atomic_load_n(&s_draws, __ATOMIC_RELAXED);
}

void rd__vu_share_reset(void)
{
    s_tris = s_saved = s_rec = s_draws = 0;
    s_markScans = 0;
    s_bTris = s_bSaved = s_bRec = 0;
    s_lastTris = 0;
    memset(s_kept, 0, sizeof(s_kept));
    memset(s_bKept, 0, sizeof(s_bKept));
}

int rd__vu_share_stats_text(char *out, size_t cap)
{
    uint64_t t, sv, rc, dr;
    rd__vu_share_totals(&t, &sv, &rc, &dr);
    const double all = 3.0 * (double)rc;
    return snprintf(
        out, cap,
        "VU shared vertices %s: %llu triangles in %llu draws, %llu vertex invocations "
        "saved of %.0f (%.1f %%); kept on the original list: off %llu, form %llu, "
        "chain plane %llu, hide or later marks %llu, other %llu, compaction or "
        "program entry %llu, rule mode not none %llu, not recorded %llu",
        rd__vu_share_on() ? "on" : "off (ICO_RD_VU_SHARE=0)", (unsigned long long)t,
        (unsigned long long)dr, (unsigned long long)sv, all,
        all > 0.0 ? 100.0 * (double)sv / all : 0.0, (unsigned long long)s_kept[RD_VU_SHARE_OFF],
        (unsigned long long)s_kept[RD_VU_SHARE_FORM], (unsigned long long)s_kept[RD_VU_SHARE_CHAIN],
        (unsigned long long)s_kept[RD_VU_SHARE_MARKS],
        (unsigned long long)s_kept[RD_VU_SHARE_OTHER],
        (unsigned long long)s_kept[RD_VU_SHARE_ENTRY], (unsigned long long)s_kept[RD_VU_SHARE_CLIP],
        (unsigned long long)s_kept[RD_VU_SHARE_NOREC]);
}

/* 61k, 4.1k, 550: the VU line's words (window_scene.c count_words) */
static void words(double v, char *out, size_t cap)
{
    if (v >= 1e4) {
        snprintf(out, cap, "%.0fk", v / 1e3);
    } else if (v >= 1e3) {
        snprintf(out, cap, "%.1fk", v / 1e3);
    } else {
        snprintf(out, cap, "%.0f", v);
    }
}

size_t rd__vu_share_kept_text(char *out, size_t cap, unsigned n)
{
    /* the log's order (the plan's): the form first, then what a draw of a
       mesh with a list met */
    static const struct {
        int why;
        const char *word;
    } k_words[] = {{RD_VU_SHARE_FORM, "form"},       {RD_VU_SHARE_CHAIN, "chain"},
                   {RD_VU_SHARE_MARKS, "marks"},     {RD_VU_SHARE_OTHER, "other"},
                   {RD_VU_SHARE_ENTRY, "entry"},     {RD_VU_SHARE_CLIP, "region"},
                   {RD_VU_SHARE_NOREC, "no verdict"}};

    if (cap == 0) {
        return 0;
    }
    const double d = n ? (double)n : 1.0;
    size_t at = 0;
    const uint64_t off = __atomic_exchange_n(&s_bKept[RD_VU_SHARE_OFF], 0u, __ATOMIC_RELAXED);
    int w = snprintf(out, cap, "; shared vertices kept (triangles a picture):");
    if (w < 0) {
        out[0] = '\0';
        return 0;
    }
    at = (size_t)w < cap ? (size_t)w : cap - 1;
    if (off != 0u && at + 1 < cap) {
        char v[24];
        words((double)off / d, v, sizeof(v));
        w = snprintf(out + at, cap - at, " off %s,", v);
        at = w < 0 ? at : (at + (size_t)w < cap ? at + (size_t)w : cap - 1);
    }
    for (size_t i = 0; i < sizeof k_words / sizeof k_words[0]; i++) {
        const uint64_t t = __atomic_exchange_n(&s_bKept[k_words[i].why], 0u, __ATOMIC_RELAXED);
        char v[24];
        words((double)t / d, v, sizeof(v));
        if (at + 1 < cap) {
            w = snprintf(out + at, cap - at, "%s %s %s", i ? "," : "", k_words[i].word, v);
            at = w < 0 ? at : (at + (size_t)w < cap ? at + (size_t)w : cap - 1);
        }
    }
    return at;
}

size_t rd_vu_share_text(char *out, size_t cap, unsigned n)
{
    if (cap == 0) {
        return 0;
    }
    const uint64_t t = __atomic_exchange_n(&s_bTris, 0u, __ATOMIC_RELAXED);
    const uint64_t sv = __atomic_exchange_n(&s_bSaved, 0u, __ATOMIC_RELAXED);
    const uint64_t rc = __atomic_exchange_n(&s_bRec, 0u, __ATOMIC_RELAXED);
    const double d = n ? (double)n : 1.0;
    char a[24], b[24];
    words((double)t / d, a, sizeof(a));
    words((double)sv / d, b, sizeof(b));
    const int w = snprintf(out, cap,
                           "; shared vertices: %s triangles, %s vertex invocations saved (%.0f %% "
                           "of the draws')",
                           a, b, rc ? 100.0 * (double)sv / (3.0 * (double)rc) : 0.0);
    if (w < 0) {
        out[0] = '\0';
        return 0;
    }
    const size_t at = (size_t)w < cap ? (size_t)w : cap - 1;
    return at + rd__vu_share_kept_text(out + at, cap - at, n);
}
