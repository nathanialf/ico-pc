/*
 * port/render/rd_walk_cost.c
 *
 * The walk's CPU counts and their clauses of the render CPU line, and the
 * pre-pass's memo (rd_walk_cost.h).  No renderer state: the sums are
 * atomics added on the render thread and taken on the game thread.
 */
#include "rd_walk_cost.h"

#include <stdio.h>
#include <string.h>

static struct {
    uint64_t prePictures;
    uint64_t preNs[RD_WALK_PRE_PARTS];
    uint64_t preLooked, preMemo;
    uint64_t vuPictures, vuSources, vuBoneBlocks, vuTakes, vuBytes, vuBytesStack;
    uint64_t planPictures, planAsked, planKept, cutAsks, cutSteps;
    uint64_t pipePictures, pipeLookups, pipeLast;
    uint64_t cbPictures, cbAsked, cbReach, cbKept;
    uint64_t copyPictures, copies, copiesStack;
} s_sum;

/* the VU blocks' since the start (rd_walk_cost_vu_totals) */
static uint64_t s_vuAllPictures, s_vuAllBytes, s_vuAllBytesStack;

/* the VuCB copies' since the start (rd_walk_cost_vu_copy_totals) */
static uint64_t s_copyAllPictures, s_copyAll, s_copyAllStack;

static void add(uint64_t *at, uint64_t v)
{
    if (v) {
        __atomic_fetch_add(at, v, __ATOMIC_RELAXED);
    }
}

static uint64_t take(uint64_t *at)
{
    return __atomic_exchange_n(at, 0u, __ATOMIC_RELAXED);
}

void rd_walk_cost_prepass(const double ms[RD_WALK_PRE_PARTS], uint32_t looked, uint32_t memo)
{
    add(&s_sum.prePictures, 1u);
    for (int k = 0; k < RD_WALK_PRE_PARTS; k++) {
        add(&s_sum.preNs[k], ms[k] > 0.0 ? (uint64_t)(ms[k] * 1.0e6) : 0u);
    }
    add(&s_sum.preLooked, looked);
    add(&s_sum.preMemo, memo);
}

void rd_walk_cost_vu(uint32_t sources, uint32_t boneBlocks, uint32_t takes, uint64_t bytes,
                     uint64_t bytesStack)
{
    add(&s_sum.vuPictures, 1u);
    add(&s_sum.vuSources, sources);
    add(&s_sum.vuBoneBlocks, boneBlocks);
    add(&s_sum.vuTakes, takes);
    add(&s_sum.vuBytes, bytes);
    add(&s_sum.vuBytesStack, bytesStack);
    add(&s_vuAllPictures, 1u);
    add(&s_vuAllBytes, bytes);
    add(&s_vuAllBytesStack, bytesStack);
}

void rd_walk_cost_vu_totals(uint64_t *pictures, uint64_t *bytes, uint64_t *bytesStack)
{
    *pictures = __atomic_load_n(&s_vuAllPictures, __ATOMIC_RELAXED);
    *bytes = __atomic_load_n(&s_vuAllBytes, __ATOMIC_RELAXED);
    *bytesStack = __atomic_load_n(&s_vuAllBytesStack, __ATOMIC_RELAXED);
}

void rd_walk_cost_plans(uint32_t pictures, uint64_t asked, uint64_t kept, uint64_t cutAsks,
                        uint64_t cutSteps)
{
    add(&s_sum.planPictures, pictures);
    add(&s_sum.planAsked, asked);
    add(&s_sum.planKept, kept);
    add(&s_sum.cutAsks, cutAsks);
    add(&s_sum.cutSteps, cutSteps);
}

void rd_walk_cost_pipes(uint32_t lookups, uint32_t last)
{
    add(&s_sum.pipePictures, 1u);
    add(&s_sum.pipeLookups, lookups);
    add(&s_sum.pipeLast, last);
}

void rd_walk_cost_vu_copies(uint32_t copies, uint32_t copiesStack)
{
    add(&s_sum.copyPictures, 1u);
    add(&s_sum.copies, copies);
    add(&s_sum.copiesStack, copiesStack);
    add(&s_copyAllPictures, 1u);
    add(&s_copyAll, copies);
    add(&s_copyAllStack, copiesStack);
}

void rd_walk_cost_vu_copy_totals(uint64_t *pictures, uint64_t *copies, uint64_t *copiesStack)
{
    *pictures = __atomic_load_n(&s_copyAllPictures, __ATOMIC_RELAXED);
    *copies = __atomic_load_n(&s_copyAll, __ATOMIC_RELAXED);
    *copiesStack = __atomic_load_n(&s_copyAllStack, __ATOMIC_RELAXED);
}

void rd_walk_cost_cbs(uint32_t pictures, uint64_t asked, uint64_t reach, uint64_t kept)
{
    add(&s_sum.cbPictures, pictures);
    add(&s_sum.cbAsked, asked);
    add(&s_sum.cbReach, reach);
    add(&s_sum.cbKept, kept);
}

void rd_walk_cost_take(RdWalkCost *out)
{
    memset(out, 0, sizeof(*out));
    out->prePictures = take(&s_sum.prePictures);
    for (int k = 0; k < RD_WALK_PRE_PARTS; k++) {
        out->preMs[k] = (double)take(&s_sum.preNs[k]) / 1.0e6;
    }
    out->preLooked = take(&s_sum.preLooked);
    out->preMemo = take(&s_sum.preMemo);
    out->vuPictures = take(&s_sum.vuPictures);
    out->vuSources = take(&s_sum.vuSources);
    out->vuBoneBlocks = take(&s_sum.vuBoneBlocks);
    out->vuTakes = take(&s_sum.vuTakes);
    out->vuBytes = take(&s_sum.vuBytes);
    out->vuBytesStack = take(&s_sum.vuBytesStack);
    out->planPictures = take(&s_sum.planPictures);
    out->planAsked = take(&s_sum.planAsked);
    out->planKept = take(&s_sum.planKept);
    out->cutAsks = take(&s_sum.cutAsks);
    out->cutSteps = take(&s_sum.cutSteps);
    out->pipePictures = take(&s_sum.pipePictures);
    out->pipeLookups = take(&s_sum.pipeLookups);
    out->pipeLast = take(&s_sum.pipeLast);
    out->cbPictures = take(&s_sum.cbPictures);
    out->cbAsked = take(&s_sum.cbAsked);
    out->cbReach = take(&s_sum.cbReach);
    out->cbKept = take(&s_sum.cbKept);
    out->copyPictures = take(&s_sum.copyPictures);
    out->copies = take(&s_sum.copies);
    out->copiesStack = take(&s_sum.copiesStack);
}

static size_t put(char *out, size_t cap, size_t at, int n)
{
    if (n < 0) {
        return at;
    }
    return at + (size_t)n < cap ? at + (size_t)n : (cap ? cap - 1u : 0u);
}

size_t rd_walk_cost_text(const RdWalkCost *c, char *out, size_t cap, size_t at)
{
    if (cap == 0 || at >= cap) {
        return at;
    }
    if (c->prePictures) {
        const double n = (double)c->prePictures;
        double all = 0.0;
        for (int k = 0; k < RD_WALK_PRE_PARTS; k++) {
            all += c->preMs[k];
        }
        at = put(out, cap, at,
                 snprintf(out + at, cap - at,
                          "; the pre-pass %.2f ms a picture over %llu pictures: entries %.2f, "
                          "pipelines %.2f (%.0f looked up, %.0f from the memo), items %.2f, sort "
                          "%.2f, batch draws %.2f",
                          all / n, (unsigned long long)c->prePictures,
                          c->preMs[RD_WALK_PRE_ENTRIES] / n, c->preMs[RD_WALK_PRE_PIPES] / n,
                          (double)c->preLooked / n, (double)c->preMemo / n,
                          c->preMs[RD_WALK_PRE_ITEMS] / n, c->preMs[RD_WALK_PRE_SORT] / n,
                          c->preMs[RD_WALK_PRE_DRAWS] / n));
    }
    if (c->vuPictures) {
        const double n = (double)c->vuPictures;
        at = put(out, cap, at,
                 snprintf(out + at, cap - at,
                          "; the VU blocks' copies outside the ring %.0f KB a picture of the stack "
                          "form's %.0f KB (%.0f sources, %.0f with a VuBoneCB, %.0f merge takes)",
                          (double)c->vuBytes / 1024.0 / n, (double)c->vuBytesStack / 1024.0 / n,
                          (double)c->vuSources / n, (double)c->vuBoneBlocks / n,
                          (double)c->vuTakes / n));
    }
    if (c->planPictures) {
        const double n = (double)c->planPictures;
        at = put(out, cap, at,
                 snprintf(out + at, cap - at,
                          "; the VU plans %.0f a picture, %.0f of them kept from an equal key; the "
                          "cut rule's bound %.0f looked up a picture (%.2f M loop steps left out)",
                          (double)c->planAsked / n, (double)c->planKept / n, (double)c->cutAsks / n,
                          (double)c->cutSteps / n / 1.0e6));
    }
    if (c->pipePictures && c->pipeLookups) {
        const double n = (double)c->pipePictures;
        at = put(out, cap, at,
                 snprintf(out + at, cap - at,
                          "; the pipeline look-ups %.0f a picture, %.0f of them answered by the "
                          "last hit's entry (no hash)",
                          (double)c->pipeLookups / n, (double)c->pipeLast / n));
    }
    if (c->copyPictures) {
        const double n = (double)c->copyPictures;
        at = put(out, cap, at,
                 snprintf(out + at, cap - at,
                          "; the commands' VuCB copies %.0f a picture of the copying form's %.0f",
                          (double)c->copies / n, (double)c->copiesStack / n));
    }
    if (c->cbPictures) {
        const double n = (double)c->cbPictures;
        at = put(out, cap, at,
                 snprintf(out + at, cap - at,
                          "; the VU DrawCBs %.0f a picture, %.0f in the memo's reach, %.0f of them "
                          "kept from an equal key",
                          (double)c->cbAsked / n, (double)c->cbReach / n, (double)c->cbKept / n));
    }
    return at;
}

/* ------------------------------------------------- the pre-pass's memo */

void rd_pre_memo_begin(RdPreMemo *m)
{
    if (++m->stamp == 0u) {
        /* the stamp came round: every slot's stamp could match again */
        memset(m->slot, 0, sizeof(m->slot));
        m->stamp = 1u;
    }
    m->looked = m->memo = 0;
}

bool rd_pre_memo_made(RdPreMemo *m, uint32_t tuple, uint8_t tag, uint32_t n, RdPreLook look,
                      RdPreNote note, void *ctx, uint32_t *failedAt)
{
    RdPreMemoSlot *s = tuple < RD_PRE_MEMO_TUPLES ? &m->slot[tuple] : NULL;
    if (failedAt) {
        *failedAt = n;
    }
    if (s && s->stamp == m->stamp && s->tag == tag) {
        /* the loop again would hit every key it looked up (the first entry's
           made or failed them; a failed one stays failed) and hand the pass
           ring each found one in turn, the last of them last */
        m->memo += s->looked;
        if (s->lastAt != 0xFFu && note) {
            note(ctx, s->lastAt, s->lastId);
        }
        return s->made != 0u;
    }
    bool made = true;
    uint32_t k = 0, lastAt = 0xFFu, lastId = 0;
    for (; k < n && made; k++) {
        const uint32_t id = look(ctx, k, &made);
        if (id) {
            lastAt = k;
            lastId = id;
        }
        if (!made && failedAt) {
            *failedAt = k;
        }
    }
    m->looked += k;
    if (s) {
        s->stamp = m->stamp;
        s->tag = tag;
        s->made = made ? 1u : 0u;
        s->lastAt = (uint8_t)lastAt;
        s->lastId = lastId;
        s->looked = (uint8_t)k;
    }
    return made;
}
