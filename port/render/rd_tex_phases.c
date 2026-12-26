/* rd_tex_phases.c: the states of a texture whose content comes back
 * (rd_tex_phases.h). */
#include "rd_tex_phases.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_early_plan.h"
#include "rd_internal.h"
#include "xxh3.h"

typedef struct Phase {
    uint64_t px, chain; /* the content: the base's texels, the TIM2's levels */
    RhiTexture rhi;     /* in RHI_STATE_SHADER_READ while put aside */
    RdTexAlphaScan scan;
    bool scanned;
} Phase;

typedef struct RdTexPhases {
    Phase *v;
    uint32_t n, cap;
    int cur;            /* the state t->rhi is, -1: it is none of them */
    int prev;           /* aside's, for undo */
    uint64_t px, chain; /* what find was asked for */
    uint32_t bytes;     /* a state's on the device */
    uint8_t boost, ref; /* the alpha coverage its levels keep (rd__mip_boost) */
    uint8_t levels;
    bool off;  /* given up */
    bool back; /* a content came back: the log's line is written */
} RdTexPhases;

/* The window reads the counts (relaxed atomics); the rest is the textures'
   thread's */
static struct {
    RdEarlyMemoryFn memory;
    bool off;
    uint32_t textures, states; /* with two states or more; every state of them */
    uint64_t bytes;
    uint64_t grant;   /* the bytes the bound allows */
    uint64_t askedAt; /* bytes at the last question, UINT64_MAX never asked */
    uint32_t grantStates;
    char why[240];
    uint32_t backLines, offLines;
    uint32_t hits, uploads; /* of the 10 s block */
    uint32_t ask;
} s_ph = {.askedAt = UINT64_MAX};

#define LOAD(x) __atomic_load_n(&(x), __ATOMIC_RELAXED)
#define STORE(x, v) __atomic_store_n(&(x), (v), __ATOMIC_RELAXED)
#define ADD(x, v) (void)__atomic_fetch_add(&(x), (v), __ATOMIC_RELAXED)

void rd_tex_phases_memory(RdEarlyMemoryFn memory)
{
    s_ph.memory = memory;
    s_ph.askedAt = UINT64_MAX;
}

void rd__tex_phases_off(bool off)
{
    s_ph.off = off;
}

uint32_t rd__tex_phases_kept(uint64_t *bytes)
{
    if (bytes) {
        *bytes = LOAD(s_ph.bytes);
    }
    return LOAD(s_ph.states);
}

/* the bound in words: "at most N MB", or that no figure bounds it */
static const char *mostText(char *out, size_t size)
{
    const uint64_t grant = LOAD(s_ph.grant);
    if (grant == UINT64_MAX) {
        snprintf(out, size, "at most %u states", LOAD(s_ph.grantStates));
    } else {
        snprintf(out, size, "at most %llu MB", (unsigned long long)(grant >> 20));
    }
    return out;
}

/* what the states may take, all of them together */
static void askBound(void)
{
    const uint64_t mb = 1024u * 1024u;
    long availMb = 0, floorMb = 0;
    char said[160] = "";
    const int m =
        s_ph.memory ? s_ph.memory(&availMb, &floorMb, said, sizeof(said)) : RD_EARLY_MEM_UNKNOWN;
    RhiStats st;
    memset(&st, 0, sizeof(st));
    rhi_get_stats(&st);
    s_ph.askedAt = s_ph.bytes;
    s_ph.ask = 0;
    /* free without them: what is free now and what they hold */
    uint64_t grant = UINT64_MAX;
    if (m == RD_EARLY_MEM_SIGNAL || m == RD_EARLY_MEM_FLOOR ||
        (m == RD_EARLY_MEM_OK && availMb <= floorMb)) {
        grant = 0;
        snprintf(s_ph.why, sizeof(s_ph.why), "no memory to spare: %s", said);
    } else {
        if (m == RD_EARLY_MEM_OK) {
            grant = ((uint64_t)(availMb - floorMb) * mb + s_ph.bytes) / 2u;
            snprintf(s_ph.why, sizeof(s_ph.why), "half of the memory free without them: %s", said);
        } else {
            snprintf(s_ph.why, sizeof(s_ph.why), "the system does not say how much is free");
        }
        if (st.videoMemBudget != 0 && (st.videoMemAvailable + s_ph.bytes) / 2u < grant) {
            grant = (st.videoMemAvailable + s_ph.bytes) / 2u;
            snprintf(s_ph.why, sizeof(s_ph.why),
                     "half of the video memory free without them: %llu MB free now",
                     (unsigned long long)(st.videoMemAvailable / mb));
        }
    }
    STORE(s_ph.grant, grant);
    /* the renderer's own slots at most a quarter filled with them (the RHI's
       texture pools are as large), and the device's memory objects */
    uint64_t states = RD_MAX_TEXTURES / 4u;
    if (st.memoryLimit != 0) {
        const uint64_t left = st.memoryLimit > st.memoryLive ? st.memoryLimit - st.memoryLive : 0u;
        const uint64_t half = (left + s_ph.states) / 2u;
        states = half < states ? half : states;
    }
    STORE(s_ph.grantStates, (uint32_t)states);
}

/* room for `more` states of b bytes each beyond those kept; why into *why */
static bool room(uint32_t more, uint32_t b, const char **why)
{
    const uint64_t want = s_ph.bytes + (uint64_t)more * b;
    if (s_ph.askedAt == UINT64_MAX || s_ph.ask || want > s_ph.grant ||
        s_ph.states + more > s_ph.grantStates || want >= s_ph.askedAt + RD_PHASES_ASK) {
        askBound();
    }
    if (want > s_ph.grant) {
        *why = s_ph.why;
        return false;
    }
    if (s_ph.states + more > s_ph.grantStates) {
        *why = "the device's textures would run short";
        return false;
    }
    return true;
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
    count(p, p->n, 0);
    p->n = 0;
    p->cur = p->prev = -1;
}

static void giveUp(RdTexRec *t, const char *why)
{
    RdTexPhases *p = t->phases;
    const uint32_t n = p->n;
    const unsigned long long kb = (unsigned long long)n * p->bytes / 1024u;
    dropAll(t, rhi_destroy_texture);
    p->off = true;
    s_ph.offLines++;
    if (s_ph.offLines <= 16u || s_ph.offLines % 100u == 0u) {
        rd__log("texture \"%s\" (%ux%u): its %u states (%llu KB) are not kept any more (%s): "
                "uploaded at every change (number %u of these)",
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
    const bool gs = t->gsLevels > 1 && t->gsChain;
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
    if (!LOAD(s_ph.ask)) {
        return;
    }
    askBound();
    if (s_ph.states == 0 || (s_ph.bytes <= s_ph.grant && s_ph.states <= s_ph.grantStates)) {
        return;
    }
    /* the memory went elsewhere: all of it back */
    for (uint32_t i = 0; i < RD_MAX_TEXTURES; i++) {
        RdTexRec *t = &g_rd.textures[i];
        if (t->live && t->phases && t->phases->n > 1u) {
            giveUp(t, s_ph.why);
        }
    }
}

bool rd__tex_phases_find(RdTexRec *t, uint8_t levels, RdTexAlphaScan *scan, bool *scanned)
{
    RdTexPhases *p = t->phases;
    if (!p || p->off) {
        return false;
    }
    /* without an RHI texture too (made again in another layout): the key is
       what `made` files the upload under */
    uint8_t boost = 0, ref = 0;
    if (levels > 1 && !(t->gsLevels > 1 && t->gsChain)) {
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
            rhi_destroy_texture(t->rhi); /* an upload cut short: no state */
        }
        t->rhi = a->rhi;
        t->state = RHI_STATE_SHADER_READ;
        t->mipLevels = levels;
        *scan = a->scan;
        *scanned = a->scanned;
        p->cur = (int)i;
        ADD(s_ph.hits, 1u);
        if (!p->back) {
            p->back = true;
            s_ph.backLines++;
            char most[48];
            if (s_ph.backLines <= 16u || s_ph.backLines % 100u == 0u) {
                rd__log("texture \"%s\" (%ux%u): its content came back: %u states kept (%llu KB), "
                        "each drawn again without an upload; all textures' %u states %llu KB, "
                        "%s (%s) (number %u of these)",
                        t->name, t->w, t->h, p->n, (unsigned long long)p->n * p->bytes / 1024u,
                        s_ph.states, (unsigned long long)(s_ph.bytes / 1024u),
                        mostText(most, sizeof(most)), s_ph.why, s_ph.backLines);
            }
        }
        return true;
    }
    return false;
}

void rd__tex_phases_aside(RdTexRec *t)
{
    RdTexPhases *p = t->phases;
    if (!p) {
        return;
    }
    p->prev = -1;
    if (p->off || s_ph.off || p->cur < 0 || !t->rhi.id) {
        return; /* rewritten in place */
    }
    const char *why = NULL;
    if (p->n >= RD_PHASES_MAX) {
        giveUp(t, "none came back: its round is too long, or it has none");
        return;
    }
    if (!room(p->n > 1u ? 1u : 2u, p->bytes, &why)) {
        giveUp(t, why);
        return;
    }
    if (!grow(p)) {
        giveUp(t, "no memory for their list");
        return;
    }
    p->prev = p->cur;
    p->cur = -1;
    t->rhi = (RhiTexture){0};
    t->state = RHI_STATE_UNDEFINED;
}

void rd__tex_phases_undo(RdTexRec *t)
{
    RdTexPhases *p = t->phases;
    if (!p || p->prev < 0) {
        return;
    }
    if (t->rhi.id) {
        rhi_destroy_texture(t->rhi);
    }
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
    giveUp(t, "the graphics card refused one more texture");
    return true;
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
        if (!grow(p)) {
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
        free(t->phases->v);
        free(t->phases);
        t->phases = NULL;
    }
}

int rd_tex_phases_block(char *out, size_t size)
{
    const uint32_t hits = __atomic_exchange_n(&s_ph.hits, 0u, __ATOMIC_RELAXED);
    const uint32_t ups = __atomic_exchange_n(&s_ph.uploads, 0u, __ATOMIC_RELAXED);
    const uint32_t states = LOAD(s_ph.states);
    if (size) {
        out[0] = '\0';
    }
    if (states != 0u) {
        STORE(s_ph.ask, 1u); /* the next replay asks for the free memory again */
    }
    if (hits == 0u && ups == 0u && states == 0u) {
        return 0;
    }
    char most[48];
    return snprintf(out, size,
                    "textures whose content changes: %u changes drawn from a state kept (no "
                    "upload), %u uploaded; %u textures keep %u states, %llu KB (%s)",
                    hits, ups, LOAD(s_ph.textures), states,
                    (unsigned long long)(LOAD(s_ph.bytes) / 1024u), mostText(most, sizeof(most)));
}
