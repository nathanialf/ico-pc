/* rd_shape.c: the draw shape audit's pure part (rd_shape.h). */
#include "rd_shape.h"

#include <stdarg.h>
#include <string.h>

void rd_shape_reset(RdShape *s)
{
    memset(s, 0, sizeof(*s));
    s->test = -1;
    s->open = -1;
}

/* the tallies a draw of ctx / test adds to: *a always (NULL: none), *b the
   block's for play */
static void tallies(RdShape *s, int ctx, int test, RdShapeTally **a, RdShapeTally **b)
{
    *a = NULL;
    *b = NULL;
    if (ctx == RD_SHAPE_CTX_PLAY) {
        *a = &s->play;
        *b = &s->block;
    } else if (ctx == RD_SHAPE_CTX_TEST && test >= 0 && test < RD_SHAPE_TESTS) {
        *a = &s->tests[test];
    }
}

unsigned rd_shape_kinds(const RdShapeTally *t)
{
    unsigned k = 0;
    k |= t->draws[RD_SHAPE_CMP] ? (unsigned)RD_SHAPE_K_CMP : 0u;
    k |= t->multi ? (unsigned)RD_SHAPE_K_MULTI : 0u;
    k |= t->first ? (unsigned)RD_SHAPE_K_FIRST : 0u;
    k |= t->low ? (unsigned)RD_SHAPE_K_LOW : 0u;
    k |= t->fillers ? (unsigned)RD_SHAPE_K_FILLER : 0u;
    k |= t->draws[RD_SHAPE_TWIN] ? (unsigned)RD_SHAPE_K_TWIN : 0u;
    k |= t->draws[RD_SHAPE_ZERO] ? (unsigned)RD_SHAPE_K_ZERO : 0u;
    return k;
}

static unsigned testKinds(const RdShape *s)
{
    unsigned k = 0;
    for (int i = 0; i < s->nTests; i++) {
        k |= rd_shape_kinds(&s->tests[i]);
    }
    return k;
}

/* appends to out at *at (cap bytes), as snprintf would: *at counts what
   would have been written */
static void put(char *out, size_t cap, size_t *at, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    const size_t room = *at < cap ? cap - *at : 0u;
    const int n = vsnprintf(room ? out + *at : NULL, room, fmt, ap);
    va_end(ap);
    if (n > 0) {
        *at += (size_t)n;
    }
}

static size_t done(char *out, size_t cap, size_t at)
{
    if (cap > 0 && at >= cap) {
        out[cap - 1] = '\0';
        return cap - 1;
    }
    return at;
}

size_t rd_shape_tally_text(const RdShapeTally *t, char *out, size_t cap)
{
    size_t at = 0;
    if (cap) {
        out[0] = '\0';
    }
    put(out, cap, &at,
        "%llu render passes; compacted %llu draws (%llu passes with 2 or more, %llu with a first "
        "index and %llu with a smallest value not a multiple of 4, %llu of %llu planned draws "
        "read back all fillers); twins %llu draw passes; zero-area cull %llu draws",
        (unsigned long long)t->passes, (unsigned long long)t->draws[RD_SHAPE_CMP],
        (unsigned long long)t->multi, (unsigned long long)t->first, (unsigned long long)t->low,
        (unsigned long long)t->fillers, (unsigned long long)t->read,
        (unsigned long long)t->draws[RD_SHAPE_TWIN], (unsigned long long)t->draws[RD_SHAPE_ZERO]);
    return done(out, cap, at);
}

static const char *const k_kindWords[RD_SHAPE_K_COUNT] = {
    "compacted draws",
    "two or more compacted draws in one render pass",
    "a compacted draw's first index not a multiple of 4",
    "a compacted draw's smallest value not a multiple of 4",
    "planned compacted draws of fillers alone",
    "draw passes through a discard-free twin",
    "draws of entries the zero-area cull marks",
};

size_t rd_shape_kinds_text(unsigned kinds, char *out, size_t cap)
{
    size_t at = 0;
    if (cap) {
        out[0] = '\0';
    }
    bool any = false;
    for (int i = 0; i < RD_SHAPE_K_COUNT; i++) {
        if (kinds & (1u << i)) {
            put(out, cap, &at, "%s%s", any ? ", " : "", k_kindWords[i]);
            any = true;
        }
    }
    if (!any) {
        put(out, cap, &at, "nothing");
    }
    return done(out, cap, at);
}

size_t rd_shape_pass_text(const RdShapePass *p, char *out, size_t cap)
{
    size_t at = 0;
    if (cap) {
        out[0] = '\0';
    }
    put(out, cap, &at, "replay %u, frame %u%s%s, pass %llu, lists ", p->replay, p->frame,
        p->test ? ", in " : "", p->test ? p->test : "", (unsigned long long)p->seq);
    bool any = false;
    for (int l = 0; l < 31; l++) {
        if (p->lists & (1u << l)) {
            put(out, cap, &at, "%s%d", any ? "," : "", l);
            any = true;
        }
    }
    if (p->lists & (1u << 31)) {
        put(out, cap, &at, "%snone", any ? "," : "");
        any = true;
    }
    if (!any) {
        put(out, cap, &at, "none");
    }
    put(out, cap, &at, ": compacted %u", p->draws[RD_SHAPE_CMP]);
    if (p->draws[RD_SHAPE_CMP]) {
        put(out, cap, &at,
            " (first index from %u, values %u..%u, %u first and %u smallest not a multiple of 4)",
            p->firstMin, p->loMin, p->hiMax, p->first, p->low);
    }
    put(out, cap, &at, ", twins %u, zero-area cull %u", p->draws[RD_SHAPE_TWIN],
        p->draws[RD_SHAPE_ZERO]);
    return done(out, cap, at);
}

bool rd_shape_begin(RdShape *s, uint32_t frame, const char *test, char *line, size_t cap)
{
    const int ctx = test != NULL  ? RD_SHAPE_CTX_TEST
                    : frame == 0u ? RD_SHAPE_CTX_OTHER
                                  : RD_SHAPE_CTX_PLAY;
    int idx = -1;
    if (ctx == RD_SHAPE_CTX_TEST) {
        for (int i = 0; i < s->nTests && idx < 0; i++) {
            if (s->testName[i] == test || strcmp(s->testName[i], test) == 0) {
                idx = i;
            }
        }
        if (idx < 0 && s->nTests < RD_SHAPE_TESTS) {
            idx = s->nTests++;
            s->testName[idx] = test;
        } else if (idx < 0) {
            idx = RD_SHAPE_TESTS - 1; /* the last counts the rest */
        }
    }
    bool wrote = false;
    if (s->open >= 0 &&
        (ctx == RD_SHAPE_CTX_PLAY || (ctx == RD_SHAPE_CTX_TEST && idx != s->open))) {
        const RdShapeTally *t = &s->tests[s->open];
        char a[400], b[400], c[400];
        (void)rd_shape_tally_text(t, a, sizeof a);
        (void)rd_shape_tally_text(&s->play, b, sizeof b);
        const unsigned miss = rd_shape_kinds(&s->play) & ~rd_shape_kinds(t);
        (void)rd_shape_kinds_text(miss, c, sizeof c);
        if (line && cap) {
            snprintf(line, cap, "shape coverage: %s start-up test: drew %s; play so far: %s%s%s",
                     s->testName[s->open], a, b,
                     miss ? "; play has drawn what this test did not: " : "", miss ? c : "");
        }
        wrote = true;
        s->open = -1;
    }
    if (ctx == RD_SHAPE_CTX_TEST) {
        s->open = idx;
    }
    s->ctx = ctx;
    s->test = idx;
    return wrote;
}

/* the replay's context remembered for its fillers */
static void noteReplay(RdShape *s, uint32_t replay)
{
    if (s->repN > 0 && s->repReplay[(s->repN - 1) % RD_SHAPE_REPLAYS] == replay) {
        return;
    }
    const uint32_t k = s->repN++ % RD_SHAPE_REPLAYS;
    s->repReplay[k] = replay;
    s->repCtx[k] = (int8_t)s->ctx;
    s->repTest[k] = (int8_t)s->test;
}

void rd_shape_draw(RdShape *s, int path, uint32_t replay, uint32_t frame, uint64_t seq, int list,
                   uint32_t first, uint32_t count, uint32_t lo, uint32_t hi)
{
    if (path < 0 || path >= RD_SHAPE_PATHS) {
        return;
    }
    (void)count;
    RdShapeTally *a, *b;
    tallies(s, s->ctx, s->test, &a, &b);
    noteReplay(s, replay);
    RdShapePass *p = s->ringN ? &s->ring[(s->ringN - 1) % RD_SHAPE_RING] : NULL;
    if (p == NULL || p->seq != seq || p->replay != replay) {
        p = &s->ring[s->ringN++ % RD_SHAPE_RING];
        memset(p, 0, sizeof(*p));
        p->replay = replay;
        p->frame = frame;
        p->seq = seq;
        p->test = s->ctx == RD_SHAPE_CTX_TEST && s->test >= 0 ? s->testName[s->test] : NULL;
        p->firstMin = p->loMin = UINT32_MAX;
        if (a) {
            a->passes++;
        }
        if (b) {
            b->passes++;
        }
    }
    p->lists |= list >= 0 && list < 31 ? 1u << list : 1u << 31;
    p->draws[path]++;
    RdShapeTally *const t2[2] = {a, b};
    for (int i = 0; i < 2; i++) {
        if (t2[i]) {
            t2[i]->draws[path]++;
        }
    }
    if (path != RD_SHAPE_CMP) {
        return;
    }
    const bool f4 = first % 4u != 0u, l4 = lo % 4u != 0u;
    p->first += f4;
    p->low += l4;
    p->firstMin = first < p->firstMin ? first : p->firstMin;
    p->loMin = lo < p->loMin ? lo : p->loMin;
    p->hiMax = hi > p->hiMax ? hi : p->hiMax;
    for (int i = 0; i < 2; i++) {
        if (t2[i]) {
            t2[i]->first += f4;
            t2[i]->low += l4;
            t2[i]->multi += p->draws[RD_SHAPE_CMP] == 2u;
        }
    }
}

void rd_shape_fillers(RdShape *s, uint32_t replay, uint32_t read, uint32_t fillers)
{
    const uint32_t n = s->repN < RD_SHAPE_REPLAYS ? s->repN : RD_SHAPE_REPLAYS;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t k = (s->repN - 1u - i) % RD_SHAPE_REPLAYS;
        if (s->repReplay[k] == replay) {
            RdShapeTally *a, *b;
            tallies(s, s->repCtx[k], s->repTest[k], &a, &b);
            RdShapeTally *const t2[2] = {a, b};
            for (int j = 0; j < 2; j++) {
                if (t2[j]) {
                    t2[j]->read += read;
                    t2[j]->fillers += fillers;
                }
            }
            return;
        }
    }
}

uint32_t rd_shape_cmp_fillers(const uint32_t *texels, uint32_t n, const uint32_t *groups,
                              uint32_t calls, uint32_t *read)
{
    uint32_t at = 0, all = 0, got = 0;
    for (uint32_t c = 0; c < calls; c++) {
        const uint32_t g = groups[c];
        if (g == 0u || at > n || g > n - at) {
            break; /* past the texels read back */
        }
        uint64_t kept = 0;
        for (uint32_t i = 0; i < g; i++) {
            kept += texels[4u * (at + i) + 2u];
        }
        all += kept == 0u;
        got++;
        at += g;
    }
    if (read) {
        *read = got;
    }
    return all;
}

size_t rd_shape_block_text(RdShape *s, char *out, size_t cap)
{
    if (cap) {
        out[0] = '\0';
    }
    if (s->block.passes == 0u && s->block.read == 0u) {
        memset(&s->block, 0, sizeof(s->block));
        return 0;
    }
    char a[400], c[400];
    (void)rd_shape_tally_text(&s->block, a, sizeof a);
    const unsigned miss = rd_shape_kinds(&s->play) & ~testKinds(s);
    (void)rd_shape_kinds_text(miss, c, sizeof c);
    memset(&s->block, 0, sizeof(s->block));
    size_t at = 0;
    put(out, cap, &at,
        "window: optional paths' draw shapes in the block: %s; play has drawn what no start-up "
        "test drew: %s",
        a, c);
    return done(out, cap, at);
}
