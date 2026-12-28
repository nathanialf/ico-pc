/* rd_tex_phases.c: the states of a texture whose content comes back
 * (rd_tex_phases.h). */
#include "rd_tex_phases.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "xxh3.h"

typedef struct Phase {
    uint64_t px, chain; /* the content: the base's texels, the TIM2's levels */
    RhiTexture rhi;     /* in RHI_STATE_SHADER_READ while put aside */
    RdTexAlphaScan scan;
    bool scanned;
} Phase;

typedef struct RdTexPhases {
    struct RdTexPhases *next; /* s_ph.sets */
    RdTexRec *t;
    Phase *v;
    uint32_t n, cap;
    int cur;            /* the state t->rhi is, -1: it is none of them */
    int prev;           /* aside's, for undo */
    uint64_t px, chain; /* what find was asked for */
    RhiTexture spare;   /* for the contents not kept, while t->rhi is a state */
    RhiState spareState;
    uint32_t bytes;     /* a state's on the device */
    uint32_t seen;      /* g_rd.replayCounter at the last change */
    uint32_t refusals;  /* the changes without room, for the log's line */
    uint8_t boost, ref; /* the alpha coverage its levels keep (rd__mip_boost) */
    uint8_t levels;
    bool keep; /* the content being uploaded becomes a state */
    bool off;  /* given up */
    bool back; /* a content came back: the log's line is written */
} RdTexPhases;

/* what set the bound */
enum { WHY_NOT_SAID, WHY_SYSTEM, WHY_VIDEO };

/* The window reads the counts (relaxed atomics); the rest is the textures'
   thread's */
static struct {
    RdPhasesMemoryFn memory;
    RdPhasesSignalsFn signals;
    RdTexPhases *sets;
    bool off;
    uint32_t max, idle;        /* the tests', 0 as built */
    uint32_t textures, states; /* with two states or more; every state of them */
    uint64_t bytes;
    uint64_t grant;   /* the bytes the memory allows, UINT64_MAX no figure */
    uint64_t freeNow; /* the figure it came from */
    int why;
    uint64_t askedAt; /* bytes at the last question, UINT64_MAX never asked */
    uint32_t grantStates;
    /* after a cut: no more than held, for `wait` blocks (and until sigFree
       and a quarter are available after a signal, 0 none) */
    uint64_t held; /* UINT64_MAX: no cut in force */
    uint32_t wait, cuts, signalsSeen, signalCut;
    uint64_t sigFree;
    uint32_t backLines, offLines, fullLines, cutLines;
    /* of the 10 s block */
    uint32_t hits, uploads, made, allocs, createUs;
    uint64_t sharedSeen;
    uint32_t ask;
} s_ph = {.askedAt = UINT64_MAX, .grant = UINT64_MAX, .held = UINT64_MAX};

#define LOAD(x) __atomic_load_n(&(x), __ATOMIC_RELAXED)
#define STORE(x, v) __atomic_store_n(&(x), (v), __ATOMIC_RELAXED)
#define ADD(x, v) (void)__atomic_fetch_add(&(x), (v), __ATOMIC_RELAXED)
#define MB (1024u * 1024u)

bool rd__tex_phases_available(uint64_t *available)
{
    return s_ph.memory != NULL && s_ph.memory(available);
}

/* the first 16 lines of a kind, then every 100th */
static bool sayIt(uint32_t *n)
{
    ++*n;
    return *n <= 16u || *n % 100u == 0u;
}

void rd_tex_phases_memory(RdPhasesMemoryFn memory, RdPhasesSignalsFn signals)
{
    s_ph.memory = memory;
    s_ph.signals = signals;
    s_ph.signalsSeen = signals ? signals() : 0u;
    s_ph.askedAt = UINT64_MAX;
    STORE(s_ph.held, UINT64_MAX);
    STORE(s_ph.wait, 0u);
    s_ph.cuts = 0;
}

void rd__tex_phases_off(bool off)
{
    s_ph.off = off;
}

void rd__tex_phases_limits(uint32_t max, uint32_t idle)
{
    s_ph.max = max;
    s_ph.idle = idle;
}

uint32_t rd__tex_phases_cuts(void)
{
    return s_ph.cuts;
}

uint32_t rd__tex_phases_kept(uint64_t *bytes)
{
    if (bytes) {
        *bytes = LOAD(s_ph.bytes);
    }
    return LOAD(s_ph.states);
}

/* the bound in words with its figures: "at most 84 MB (an eighth of ...)" */
static const char *boundText(char *out, size_t size)
{
    const uint64_t grant = LOAD(s_ph.grant), held = LOAD(s_ph.held);
    const unsigned long long now = LOAD(s_ph.freeNow) / MB;
    if (held != UINT64_MAX && held <= grant) {
        const uint32_t wait = LOAD(s_ph.wait);
        char until[80];
        if (wait != 0u) {
            snprintf(until, sizeof(until), "for %u s more", wait * 10u);
        } else {
            snprintf(until, sizeof(until), "until %llu MB are available",
                     (unsigned long long)(LOAD(s_ph.sigFree) / 4u * 5u / MB));
        }
        snprintf(out, size, "at most %llu KB %s: %s, %llu MB available at the last look",
                 (unsigned long long)(held / 1024u), until,
                 LOAD(s_ph.signalCut) ? "the system said memory was short"
                                      : "the free memory fell below what they need",
                 now);
        return out;
    }
    switch (LOAD(s_ph.why)) {
    case WHY_SYSTEM:
        snprintf(out, size,
                 "at most %.1f MB: an eighth of the memory available without them, "
                 "%llu MB available now",
                 (double)grant / MB, now);
        break;
    case WHY_VIDEO:
        snprintf(out, size,
                 "at most %.1f MB: half of the video memory free without them, "
                 "%llu MB free now",
                 (double)grant / MB, now);
        break;
    default:
        snprintf(out, size, "at most %u states: the system does not say how much memory is free",
                 LOAD(s_ph.grantStates));
        break;
    }
    return out;
}

/* what the states may take, all of them together */
static void askBound(void)
{
    uint64_t avail = 0, grant = UINT64_MAX;
    int why = WHY_NOT_SAID;
    RhiStats st;
    memset(&st, 0, sizeof(st));
    rhi_get_stats(&st);
    s_ph.askedAt = s_ph.bytes;
    /* free without them: what is free now and what they hold */
    if (s_ph.memory && s_ph.memory(&avail)) {
        grant = (avail + s_ph.bytes) / 8u;
        why = WHY_SYSTEM;
    }
    if (st.videoMemBudget != 0 && (st.videoMemAvailable + s_ph.bytes) / 2u < grant) {
        avail = st.videoMemAvailable;
        grant = (avail + s_ph.bytes) / 2u;
        why = WHY_VIDEO;
    }
    STORE(s_ph.grant, grant);
    STORE(s_ph.freeNow, avail);
    STORE(s_ph.why, why);
    uint64_t states = RD_PHASES_ALL;
    if (st.memoryLimit != 0) {
        const uint64_t left = st.memoryLimit > st.memoryLive ? st.memoryLimit - st.memoryLive : 0u;
        const uint64_t half = (left + s_ph.states) / 2u;
        states = half < states ? half : states;
    }
    STORE(s_ph.grantStates, (uint32_t)states);
}

/* the counts as the set goes from `was` states to `now` (one alone is the
   texture itself and is not counted) */
static void count(const RdTexPhases *p, uint32_t was, uint32_t now)
{
    was = was > 1u ? was : 0u;
    now = now > 1u ? now : 0u;
    STORE(s_ph.textures, s_ph.textures + (now != 0u) - (was != 0u));
    STORE(s_ph.states, s_ph.states + now - was);
    STORE(s_ph.bytes, s_ph.bytes + (uint64_t)now * p->bytes - (uint64_t)was * p->bytes);
    if (s_ph.states == 0u) {
        s_ph.askedAt = UINT64_MAX; /* a stage or a device later: asked anew */
    }
}

/* every state goes but t->rhi, which is no state from here on */
static void dropAll(RdTexRec *t, void (*retire)(RhiTexture))
{
    RdTexPhases *p = t->phases;
    for (uint32_t i = 0; i < p->n; i++) {
        if ((int)i != p->cur && p->v[i].rhi.id && g_rd.hasDevice) {
            retire(p->v[i].rhi);
        }
    }
    if (p->spare.id && g_rd.hasDevice) {
        retire(p->spare);
    }
    p->spare = (RhiTexture){0};
    count(p, p->n, 0);
    p->n = 0;
    p->cur = p->prev = -1;
}

/* the state made last goes, but not the one drawn now */
static void dropLast(RdTexPhases *p)
{
    uint32_t i = p->n - 1u;
    if ((int)i == p->cur) {
        i--;
    }
    rhi_destroy_texture(p->v[i].rhi);
    if (i != p->n - 1u) {
        p->v[i] = p->v[p->n - 1u];
        p->cur = (int)i;
    }
    count(p, p->n, p->n - 1u);
    p->n--;
}

/* the set with states whose content changed longest ago, `idle` replays at
   least; not `but` */
static RdTexPhases *oldest(uint32_t idle, const RdTexPhases *but)
{
    RdTexPhases *best = NULL;
    uint32_t age = 0;
    for (RdTexPhases *p = s_ph.sets; p; p = p->next) {
        const uint32_t a = g_rd.replayCounter - p->seen;
        if (p != but && p->n > 1u && a >= idle && (!best || a > age)) {
            best = p;
            age = a;
        }
    }
    return best;
}

static bool fits(uint64_t bytes, uint64_t states)
{
    const uint64_t grant = s_ph.grant < s_ph.held ? s_ph.grant : s_ph.held;
    return bytes <= grant && states <= s_ph.grantStates;
}

/* room for `more` states of b bytes each beyond those kept: the textures
   unchanged for long give theirs up for it */
static bool room(const RdTexPhases *p, uint32_t more)
{
    const uint64_t add = (uint64_t)more * p->bytes;
    if (s_ph.askedAt == UINT64_MAX || s_ph.bytes + add >= s_ph.askedAt + RD_PHASES_ASK) {
        askBound();
    }
    while (!fits(s_ph.bytes + add, (uint64_t)s_ph.states + more)) {
        RdTexPhases *o = oldest(s_ph.idle ? s_ph.idle : RD_PHASES_IDLE, p);
        if (!o) {
            return false;
        }
        dropAll(o->t, rhi_destroy_texture);
    }
    return true;
}

/* the memory went elsewhere: the states down to `bytes`, the textures
   changed longest ago first, and none added for a while */
static void cut(uint64_t bytes, bool signal)
{
    const uint32_t states = s_ph.states;
    const unsigned long long kb = (unsigned long long)s_ph.bytes / 1024u;
    while (s_ph.states != 0u &&
           (bytes == 0u || s_ph.bytes > bytes || s_ph.states > s_ph.grantStates)) {
        RdTexPhases *o = oldest(0, NULL);
        if (bytes == 0u || oldest(s_ph.idle ? s_ph.idle : RD_PHASES_IDLE, NULL)) {
            dropAll(o->t, rhi_destroy_texture);
        } else {
            dropLast(o);
        }
    }
    uint32_t wait = 1u << (s_ph.cuts < 6u ? s_ph.cuts : 6u);
    if (signal && wait < 6u) {
        wait = 6u;
    }
    s_ph.cuts++;
    STORE(s_ph.held, bytes);
    STORE(s_ph.wait, wait);
    STORE(s_ph.signalCut, signal ? 1u : 0u);
    STORE(s_ph.sigFree, signal && s_ph.why == WHY_SYSTEM ? s_ph.freeNow : 0u);
    if (sayIt(&s_ph.cutLines)) {
        rd__log("texture states kept: %u (%llu KB) cut to %u (%llu KB): %s, %llu MB available; "
                "none is added for %u s, the contents without one are uploaded at every change "
                "(number %u of these)",
                states, kb, s_ph.states, (unsigned long long)s_ph.bytes / 1024u,
                signal ? "the system said memory is short"
                       : "the free memory fell below what they need",
                (unsigned long long)s_ph.freeNow / MB, wait * 10u, s_ph.cutLines);
    }
}

static void phasesGiveUp(RdTexRec *t, const char *why)
{
    RdTexPhases *p = t->phases;
    const uint32_t n = p->n;
    const unsigned long long kb = (unsigned long long)n * p->bytes / 1024u;
    dropAll(t, rhi_destroy_texture);
    p->off = true;
    if (sayIt(&s_ph.offLines)) {
        rd__log("texture \"%s\" (%ux%u): its %u states (%llu KB) are not kept any more (%s): "
                "uploaded at every change until it is loaded again (number %u of these)",
                t->name, t->w, t->h, n, kb, why, s_ph.offLines);
    }
}

static uint32_t deviceBytes(const RdTexRec *t, uint8_t levels)
{
    uint32_t w = t->w, h = t->h, b = 0;
    for (uint8_t l = 0; l < levels; l++) {
        b += w * h * 4u;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    return b;
}

static void contentKey(const RdTexRec *t, uint64_t *px, uint64_t *chain)
{
    const bool gs = rd__tex_own_levels(t);
    *px = xxh3_64(t->pixels, (size_t)t->w * t->h * 4u);
    *chain = gs ? xxh3_64(t->gsChain, rd__gs_chain_bytes(t->w, t->h, t->gsLevels)) : 0u;
}

/* room in the list for one state more */
static bool grow(RdTexPhases *p)
{
    if (p->n < p->cap) {
        return true;
    }
    const uint32_t cap = p->cap ? p->cap * 2u : 16u;
    Phase *v = realloc(p->v, cap * sizeof(*v));
    if (!v) {
        return false;
    }
    p->v = v;
    p->cap = cap;
    return true;
}

void rd__tex_phases_note(RdTexRec *t)
{
    if (t->phases || s_ph.off || t->kind != RD_TEXKIND_IMAGE || t->replacement ||
        t->format != RD_TEXEL_RGBA8 || !t->pixels) {
        return;
    }
    RdTexPhases *p = calloc(1, sizeof(*p));
    if (!p) {
        return;
    }
    p->cur = p->prev = -1;
    p->t = t;
    p->seen = g_rd.replayCounter;
    p->next = s_ph.sets;
    s_ph.sets = p;
    t->phases = p;
    if (!t->rhi.id || t->dirty || t->state != RHI_STATE_SHADER_READ || !grow(p)) {
        return; /* the device holds none of it yet */
    }
    p->levels = t->mipLevels;
    p->bytes = deviceBytes(t, t->mipLevels);
    p->boost = t->mipBuiltBoost;
    p->ref = t->mipBuiltRef;
    Phase *a = &p->v[0];
    memset(a, 0, sizeof(*a));
    contentKey(t, &a->px, &a->chain);
    a->rhi = t->rhi;
    a->scanned = rd__tex_alpha_scan((t->gen << 16) | (uint32_t)(t - g_rd.textures + 1), &a->scan);
    p->n = 1;
    p->cur = 0;
}

void rd__tex_phases_replay(void)
{
    const uint32_t signals = s_ph.signals ? s_ph.signals() : 0u;
    const bool tick = __atomic_exchange_n(&s_ph.ask, 0u, __ATOMIC_RELAXED) != 0u;
    if (signals != s_ph.signalsSeen) {
        s_ph.signalsSeen = signals;
        if (s_ph.sets) {
            askBound();
            cut(0, true);
        }
        return;
    }
    if (!tick) {
        return;
    }
    askBound();
    if (s_ph.held != UINT64_MAX) {
        if (s_ph.wait != 0u) {
            STORE(s_ph.wait, s_ph.wait - 1u);
        }
        if (s_ph.wait == 0u && (s_ph.sigFree == 0u || s_ph.why != WHY_SYSTEM ||
                                s_ph.freeNow >= s_ph.sigFree / 4u * 5u)) {
            STORE(s_ph.held, UINT64_MAX);
            char bound[240];
            if (s_ph.cutLines <= 16u) {
                rd__log("texture states kept: new ones are added again, %s",
                        boundText(bound, sizeof(bound)));
            }
        }
    }
    /* a quarter over it: the figure moves by itself, and a state dropped is
       an upload later */
    if (s_ph.states != 0u &&
        (s_ph.bytes / 5u * 4u > s_ph.grant || s_ph.states > s_ph.grantStates)) {
        cut(s_ph.grant, false);
    }
}

bool rd__tex_phases_find(RdTexRec *t, uint8_t levels, RdTexAlphaScan *scan, bool *scanned)
{
    RdTexPhases *p = t->phases;
    if (!p || p->off) {
        return false;
    }
    p->seen = g_rd.replayCounter;
    /* without an RHI texture too (made again in another layout): the key is
       what `made` files the upload under */
    uint8_t boost = 0, ref = 0;
    if (levels > 1 && !rd__tex_own_levels(t)) {
        boost = (uint8_t)rd__mip_boost(t, &ref);
        ref = boost ? ref : 0u;
    }
    if (s_ph.off || p->levels != levels || p->boost != boost || (boost && p->ref != ref)) {
        /* states of another layout: none is what this upload makes */
        dropAll(t, rhi_destroy_texture);
        p->levels = levels;
        p->bytes = deviceBytes(t, levels);
        p->boost = boost;
        p->ref = ref;
    }
    contentKey(t, &p->px, &p->chain);
    for (uint32_t i = 0; i < p->n; i++) {
        const Phase *a = &p->v[i];
        if (a->px != p->px || a->chain != p->chain) {
            continue;
        }
        if (p->cur < 0 && t->rhi.id) {
            /* no state: kept for the next content without one */
            if (p->spare.id) {
                rhi_destroy_texture(p->spare);
            }
            p->spare = t->rhi;
            p->spareState = t->state;
        }
        t->rhi = a->rhi;
        t->state = RHI_STATE_SHADER_READ;
        t->mipLevels = levels;
        t->mipOwn = rd__tex_own_levels(t) ? 1u : 0u; /* the chain is in the key */
        *scan = a->scan;
        *scanned = a->scanned;
        p->cur = (int)i;
        ADD(s_ph.hits, 1u);
        if (!p->back) {
            p->back = true;
            char bound[240];
            if (sayIt(&s_ph.backLines)) {
                rd__log("texture \"%s\" (%ux%u): its content came back: %u states kept (%llu KB), "
                        "each drawn again without an upload; all textures' %u states %llu KB, %s "
                        "(number %u of these)",
                        t->name, t->w, t->h, p->n, (unsigned long long)p->n * p->bytes / 1024u,
                        s_ph.states, (unsigned long long)(s_ph.bytes / 1024u),
                        boundText(bound, sizeof(bound)), s_ph.backLines);
            }
        }
        return true;
    }
    return false;
}

/* the content about to be uploaded has no room: the log's line at the 8th
   time (a content that changed once or twice says nothing) */
static void noRoom(RdTexPhases *p)
{
    char bound[240];
    if (++p->refusals != 8u || !sayIt(&s_ph.fullLines)) {
        return;
    }
    rd__log("texture \"%s\" (%ux%u): %u of its states are kept (%llu KB), its other contents "
            "uploaded at every change: %s; all textures keep %u states, %llu KB (number %u of "
            "these)",
            p->t->name, p->t->w, p->t->h, p->n > 1u ? p->n : 0u,
            (unsigned long long)(p->n > 1u ? p->n : 0u) * p->bytes / 1024u,
            s_ph.states >= s_ph.grantStates ? s_ph.grantStates == RD_PHASES_ALL
                                                  ? "the table of states is full"
                                                  : "half of the device's memory objects are used"
                                            : boundText(bound, sizeof(bound)),
            s_ph.states, (unsigned long long)(s_ph.bytes / 1024u), s_ph.fullLines);
}

void rd__tex_phases_aside(RdTexRec *t)
{
    RdTexPhases *p = t->phases;
    if (!p) {
        return;
    }
    p->prev = -1;
    p->keep = false;
    if (p->off || s_ph.off) {
        return; /* rewritten in place */
    }
    if (p->n >= (s_ph.max ? s_ph.max : RD_PHASES_MAX)) {
        phasesGiveUp(t,
                     "the most states kept of one texture, its content taken for one without end");
        return;
    }
    p->keep = p->n == 0u || (room(p, p->n > 1u ? 1u : 2u) && grow(p));
    if (!p->keep) {
        noRoom(p);
        if (p->n <= 1u) {
            return; /* the one content rewritten in place, as without states */
        }
    }
    if (p->cur < 0 || !t->rhi.id) {
        return; /* t->rhi is no state: written, and one from then on if kept */
    }
    p->prev = p->cur;
    p->cur = -1;
    t->rhi = p->spare;
    t->state = p->spare.id ? p->spareState : RHI_STATE_UNDEFINED;
    p->spare = (RhiTexture){0};
    /* it holds another content whole */
    t->dirtyX0 = t->dirtyY0 = 0;
    t->dirtyX1 = t->w;
    t->dirtyY1 = t->h;
}

void rd__tex_phases_undo(RdTexRec *t)
{
    RdTexPhases *p = t->phases;
    if (!p || p->prev < 0) {
        return;
    }
    p->spare = t->rhi;
    p->spareState = t->state;
    p->cur = p->prev;
    p->prev = -1;
    t->rhi = p->v[p->cur].rhi;
    t->state = RHI_STATE_SHADER_READ;
}

bool rd__tex_phases_refused(RdTexRec *t)
{
    if (!t->phases || t->phases->prev < 0) {
        return false;
    }
    rd__tex_phases_undo(t);
    phasesGiveUp(t, "the graphics card refused one more texture");
    return true;
}

uint32_t rd__tex_phases_usage(const RdTexRec *t)
{
    return t->phases && !t->phases->off && !s_ph.off ? RHI_TEX_SHARED_MEMORY : 0u;
}

void rd__tex_phases_created(const RdTexRec *t, double ms)
{
    if (!rd__tex_phases_usage(t)) {
        return;
    }
    RhiStats st;
    memset(&st, 0, sizeof(st));
    rhi_get_stats(&st);
    /* a new device counts from 0 */
    const uint64_t seen = st.sharedAllocs < s_ph.sharedSeen ? 0u : s_ph.sharedSeen;
    ADD(s_ph.made, 1u);
    ADD(s_ph.allocs, (uint32_t)(st.sharedAllocs - seen));
    ADD(s_ph.createUs, (uint32_t)(ms * 1000.0));
    s_ph.sharedSeen = st.sharedAllocs;
}

void rd__tex_phases_made(RdTexRec *t, bool whole, const RdTexAlphaScan *scan)
{
    RdTexPhases *p = t->phases;
    if (!p) {
        return;
    }
    ADD(s_ph.uploads, 1u);
    if (p->off || s_ph.off) {
        return;
    }
    p->prev = -1;
    if (!whole) {
        if (p->cur >= 0) {
            dropAll(t, rhi_destroy_texture); /* written over: no state */
        }
        return;
    }
    if (p->cur < 0) {
        if (!p->keep || !grow(p)) {
            return;
        }
        count(p, p->n, p->n + 1u);
        p->cur = (int)p->n++;
    }
    Phase *a = &p->v[p->cur];
    a->px = p->px;
    a->chain = p->chain;
    a->rhi = t->rhi;
    a->scanned = scan != NULL;
    if (scan) {
        a->scan = *scan;
    }
}

void rd__tex_phases_relayout(RdTexRec *t)
{
    if (t->phases) {
        dropAll(t, rhi_destroy_texture);
    }
}

bool rd__tex_phases_keeps(const RdTexRec *t)
{
    return t->phases && t->phases->n > 1u;
}

void rd__tex_phases_free(RdTexRec *t, void (*retire)(RhiTexture))
{
    if (t->phases) {
        dropAll(t, retire);
        for (RdTexPhases **p = &s_ph.sets; *p; p = &(*p)->next) {
            if (*p == t->phases) {
                *p = t->phases->next;
                break;
            }
        }
        free(t->phases->v);
        free(t->phases);
        t->phases = NULL;
    }
}

int rd_tex_phases_block(char *out, size_t size)
{
    const uint32_t hits = __atomic_exchange_n(&s_ph.hits, 0u, __ATOMIC_RELAXED);
    const uint32_t ups = __atomic_exchange_n(&s_ph.uploads, 0u, __ATOMIC_RELAXED);
    const uint32_t made = __atomic_exchange_n(&s_ph.made, 0u, __ATOMIC_RELAXED);
    const uint32_t allocs = __atomic_exchange_n(&s_ph.allocs, 0u, __ATOMIC_RELAXED);
    const uint32_t us = __atomic_exchange_n(&s_ph.createUs, 0u, __ATOMIC_RELAXED);
    const uint32_t states = LOAD(s_ph.states);
    if (size) {
        out[0] = '\0';
    }
    STORE(s_ph.ask, 1u); /* the next replay asks for the free memory again */
    if (hits == 0u && ups == 0u && states == 0u) {
        return 0;
    }
    char bound[240];
    return snprintf(out, size,
                    "textures whose content changes: %u changes drawn from a state kept (no "
                    "upload), %u uploaded; %u textures keep %u states, %llu KB (%s); made in the "
                    "10 s: %u textures for them in %u shared memory allocations, %.2f ms in all",
                    hits, ups, LOAD(s_ph.textures), states,
                    (unsigned long long)(LOAD(s_ph.bytes) / 1024u), boundText(bound, sizeof(bound)),
                    made, allocs, us / 1000.0);
}
