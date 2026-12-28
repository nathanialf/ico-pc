/* rd_drawjoin.c: the two-pass runs drawn pass by pass and the draw joins'
 * counts (rd_drawjoin.h). */
#include "rd_drawjoin.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_replay.h"
#include "rd_thread.h"      /* rd__stats_here: the draws recorded so far */
#include "rhi_bind_cache.h" /* the sets bound together, the bind cache */

/* the alpha passes a stretch holds at most (a full stretch is drawn and
   the next run begins one of its own) */
#define RD_DJ_MAX 32u

/* a held alpha pass: what the flush would have bound for it */
typedef struct DjAlpha {
    RhiPipeline p;
    RdPipeKeyInt key;
    RdUniform frame;
    RhiBindGroup g1, g2;
    uint32_t offs[3];
    RhiBuffer ib;
    uint64_t ibOff;
    uint32_t first, count;
    RhiRect sc;
} DjAlpha;

static struct {
    int state; /* -1 unread, 0 off, 1 on (the start's) */
    int force; /* the bench's: -1 none */
    bool drop; /* ICO_RD_PASS_JOIN_SABOTAGE=drop */
    bool lost; /* ICO_LOSS_ROW above 0 */
    char why[256];
    /* the last two-pass run the merge's flush drew before a draw it held
       (on or off): what the next run must match to join */
    bool last;
    uint32_t replay, pass, expect;
    int post;
    RhiPipeline p[2];
    RdPipeKeyInt key[2];
    RdUniform frame;
    /* the flush in progress joins the held passes */
    bool joined;
    /* the held alpha passes, of replay holdReplay and pass holdPass */
    uint32_t n, holdReplay, holdPass;
    DjAlpha a[RD_DJ_MAX];
    struct Replay *r; /* the replay of the flush in progress (rd__dj_lost) */
    uint32_t dropped; /* held passes a pass's end left (logged) */
} s_dj = {.state = -1, .force = -1};

/* the flush is vuRunTake's (rd__dj_flush_take) */
static bool s_take;

int rd_dj_choice(const char *batch, const char *lossRow, const char *sabotage, char *why,
                 size_t cap, bool *drop)
{
    const long lost = lossRow != NULL ? strtol(lossRow, NULL, 10) : 0;
    *drop = false;
    if (batch != NULL && (strcmp(batch, "0") == 0 || strcmp(batch, "false") == 0 ||
                          strcmp(batch, "off") == 0 || strcmp(batch, "no") == 0)) {
        snprintf(why, cap, "off (ICO_RD_PASS_JOIN=0: each run's two passes together)");
        return 0;
    }
    if (lost > 0) {
        snprintf(why, cap,
                 "off for this start (the loss ladder: %ld start%s in a row before this one "
                 "lost the graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing "
                 "written to the settings)",
                 lost, lost == 1 ? "" : "s", lost);
        return 0;
    }
    *drop = sabotage != NULL && strcmp(sabotage, "drop") == 0;
    snprintf(why, cap, "%s",
             *drop ? "on with the tests' sabotage (ICO_RD_PASS_JOIN_SABOTAGE=drop: the first "
                     "held alpha pass of every stretch not drawn)"
                   : "on (a run of the same two pipelines as the run before it in the pass: "
                     "every colour pass, then every alpha pass)");
    return 1;
}

static void djRead(void)
{
    if (s_dj.state >= 0) {
        return;
    }
    const char *row = getenv("ICO_LOSS_ROW");
    s_dj.lost = row != NULL && strtol(row, NULL, 10) > 0;
    s_dj.state = rd_dj_choice(getenv("ICO_RD_PASS_JOIN"), row, getenv("ICO_RD_PASS_JOIN_SABOTAGE"),
                              s_dj.why, sizeof(s_dj.why), &s_dj.drop);
    rd__log("two-pass runs drawn pass by pass: %s%s", s_dj.why,
            g_rd.noDual ? ""
                        : "; nothing to join on this device (dual-source blending: one pass a "
                          "draw)");
}

bool rd__dj_batch_on(void)
{
    djRead();
    return s_dj.force >= 0 ? s_dj.force != 0 : s_dj.state != 0;
}

void rd__dj_bench_force(int on)
{
    s_dj.force = on < 0 ? -1 : (on ? 1 : 0);
}

const char *rd__dj_batch_tag(void)
{
    djRead();
    if (s_dj.force >= 0) {
        return s_dj.force ? "on: the bench" : "off: the bench";
    }
    if (s_dj.state == 0) {
        return s_dj.lost ? "off: the loss ladder" : "off: ICO_RD_PASS_JOIN=0";
    }
    return s_dj.drop ? "on: the tests' sabotage" : "on";
}

/* The held alpha passes drawn in their order, cur the scissor the command
   list holds; it holds cur again after */
static void drain(struct Replay *r, RhiRect cur)
{
    const uint32_t n = s_dj.n;
    if (n == 0u) {
        return;
    }
    s_dj.n = 0;
    if (r == NULL || s_dj.holdReplay != g_rd.replayCounter || !r->passOpen ||
        s_dj.holdPass != r->passSerial) {
        /* never seen: every pass's end flushes first (rd_replay.c endPass) */
        s_dj.dropped += n;
        if (s_dj.dropped <= 8u || s_dj.dropped % 100u == 0u) {
            rd__log("two-pass runs: %u held alpha passes not drawn (their pass ended first; %u "
                    "so far)",
                    n, s_dj.dropped);
        }
        return;
    }
    const RhiCommandList cl = rd__replay_cl();
    RhiRect at = cur;
    for (uint32_t i = 0; i < n; i++) {
        const DjAlpha *e = &s_dj.a[i];
        if (s_dj.drop && i == 0u) {
            continue; /* the tests' mutation */
        }
        if (memcmp(&e->sc, &at, sizeof(at)) != 0) {
            rhi_cmd_set_scissor(cl, &e->sc);
            at = e->sc;
        }
        rhi_cmd_set_index_buffer(cl, e->ib, e->ibOff, true);
        rd__set_pipeline(cl, e->p, &e->key);
        rd__bind_uniform(cl, 0, e->frame);
        rhi_cmd_set_bind_group_offsets(cl, 1, e->g1, e->offs, 3);
        rhi_cmd_set_bind_group(cl, 2, e->g2);
        rd__replay_dst_bind(r, &e->key);
        rd__replay_draw_indexed(cl, e->count, e->first, 0, 1);
    }
    if (memcmp(&at, &cur, sizeof(at)) != 0) {
        rhi_cmd_set_scissor(cl, &cur);
    }
}

void rd__dj_flush_take(struct Replay *r)
{
    s_take = true;
    rd__replay_vu_flush(r);
    s_take = false;
}

/* a pass of the run's that can be held: no destination read, no stencil
   (the merge holds neither DATE nor the shadow volumes' passes: a guard) */
static bool plainKey(const RdPipeKeyInt *k)
{
    return k->dst == RHI_DST_READ_NONE && k->gs.stencil == RD_STENCIL_OFF &&
           k->gs.date == RD_DATE_OFF;
}

void rd__dj_enter(struct Replay *r, uint32_t n, uint32_t np, const RhiPipeline *p,
                  const RdPipeKeyInt *key, const RdUniform *frame, int post, bool cmp)
{
    djRead();
    s_dj.r = r;
    s_dj.joined = false;
    /* the run before it: drawn by the flush before this one with nothing
       recorded between (the draws' count where ownDraw left it; the walk
       flushes the run before any other command) */
    const bool like = n > 0u && np == 2u && !cmp && s_dj.last &&
                      s_dj.replay == g_rd.replayCounter && r->passOpen &&
                      s_dj.pass == r->passSerial && s_dj.post == post &&
                      s_dj.expect == rd__stats_here()->draws && p[0].id == s_dj.p[0].id &&
                      p[1].id == s_dj.p[1].id && memcmp(key, s_dj.key, sizeof(s_dj.key)) == 0 &&
                      frame->group.id == s_dj.frame.group.id &&
                      frame->offset == s_dj.frame.offset && plainKey(&key[0]) && plainKey(&key[1]);
    s_dj.last = false;
    if (like) {
        g_rdPerf.djJoinable++;
        s_dj.joined = rd__dj_batch_on() && s_dj.n > 0u && s_dj.n < RD_DJ_MAX;
    }
    if (!s_dj.joined) {
        drain(r, r->sc);
    }
}

void rd__dj_passes(struct Replay *r, const RdVuPasses *v)
{
    const RhiCommandList cl = rd__replay_cl();
    const bool two = v->np == 2u && !v->cmp && plainKey(&v->key[0]) && plainKey(&v->key[1]);
    const bool hold = two && rd__dj_batch_on();
    if (s_dj.n > 0u && !s_dj.joined) {
        drain(r, v->sc); /* never: the entry drew them (the bench switched between) */
    }
    for (uint32_t i = 0; i < v->np; i++) {
        /* b2 the first draw's VuCB (its mark[3] the table), b3 its VuBoneCB
           (the merge builds read neither else) */
        const uint32_t offs[3] = {(uint32_t)v->dOff[i], (uint32_t)v->vOff0, (uint32_t)v->bonesOff};
        if (hold && i == 1u) {
            if (s_dj.n >= RD_DJ_MAX) {
                drain(r, v->sc);
            }
            if (s_dj.n == 0u) {
                s_dj.holdReplay = g_rd.replayCounter;
                s_dj.holdPass = r->passSerial;
            }
            DjAlpha *e = &s_dj.a[s_dj.n++];
            e->p = v->p[1];
            e->key = v->key[1];
            e->frame = v->frame;
            e->g1 = v->g1;
            e->g2 = v->g2;
            memcpy(e->offs, offs, sizeof(offs));
            e->ib = v->ib;
            e->ibOff = v->ibOff;
            e->first = v->first;
            e->count = v->count;
            e->sc = v->sc;
            if (s_dj.joined) {
                /* its colour pass found the run before's bound, and its
                   alpha pass will find the one before it bound (the bind
                   cache skips both) */
                g_rdPerf.djJoined++;
                if (v->p[0].id != v->p[1].id && rhi_bind_cache_enabled()) {
                    g_rdPerf.djBindsFewer += 2u;
                }
            }
            continue;
        }
        rd__set_pipeline(cl, v->p[i], &v->key[i]);
        rd__bind_uniform(cl, 0, v->frame);
        rhi_cmd_set_bind_group_offsets(cl, 1, v->g1, offs, 3);
        rhi_cmd_set_bind_group(cl, 2, v->g2);
        rd__replay_dst_bind(r, &v->key[i]); /* the attachment read's group 3 (rd_uber.c) */
        rd__span_draw(v->first, i ? 0 : v->count);
        rd__replay_draw_indexed(cl, v->count, v->first, 0, 1);
    }
    s_dj.joined = false;
    /* the run before the next one: only a flush of vuRunTake's is followed
       by a held draw; the walk's flush is followed by other work */
    s_dj.last = two && s_take;
    if (s_dj.last) {
        s_dj.replay = g_rd.replayCounter;
        s_dj.pass = r->passSerial;
        s_dj.post = v->post;
        s_dj.p[0] = v->p[0];
        s_dj.p[1] = v->p[1];
        s_dj.key[0] = v->key[0];
        s_dj.key[1] = v->key[1];
        s_dj.frame = v->frame;
        s_dj.expect = rd__stats_here()->draws + 1u; /* ownDraw's, after this */
    }
    if (hold && !s_take) {
        drain(r, v->sc); /* the stretch's last run: everything after it is other work */
    }
}

void rd__dj_lost(void)
{
    /* the replay of the flush that held them, the one recording now (a held
       pass never outlives its list: the list's end flushes) */
    if (s_dj.n > 0u && s_dj.r != NULL && s_dj.holdReplay == g_rd.replayCounter) {
        drain(s_dj.r, s_dj.r->sc);
    }
    s_dj.last = false;
}

/* ------------------------------------------------------------ the counts */

static struct {
    bool valid;
    RhiPipeline p;
    RdPipeKeyInt key;
} s_pipe;

void rd__dj_pipe_note(RhiPipeline p, const RdPipeKeyInt *k)
{
    if (p.id == s_pipe.p.id) {
        /* the same object under another key: with the depth or the blend set
           dynamically (rd__key_dynamic_normalise) draws of different states
           share it, and rd__dj_bound answers for the draw bound now */
        s_pipe.valid = k != NULL;
        if (k != NULL) {
            s_pipe.key = *k;
        }
        return;
    }
    g_rdPerf.djPipeChanges++;
    if (k != NULL && s_pipe.valid) {
        RdPipeKeyInt a = *k, b = s_pipe.key;
        a.gs.ztst = b.gs.ztst = 0;
        a.gs.zwrite = b.gs.zwrite = 0;
        if (memcmp(&a, &b, sizeof(a)) == 0) {
            g_rdPerf.djPipeDepth++;
        }
    }
    s_pipe.p = p;
    s_pipe.valid = k != NULL;
    if (k != NULL) {
        s_pipe.key = *k;
    }
}

bool rd__dj_bound(RhiPipeline *p, RdPipeKeyInt *k)
{
    *p = s_pipe.p;
    if (s_pipe.valid) {
        *k = s_pipe.key;
    }
    return s_pipe.valid;
}

/* the bind groups' bindings by hash: this replay's and the two before's
   (open addressing, 0 empty; a full table takes no more) */
#define RD_DJ_GROUPS 1024u

static struct {
    uint32_t replay;
    uint32_t h[3][RD_DJ_GROUPS]; /* [0] this replay's */
} s_grp;

static uint32_t fnv(uint32_t h, uint64_t v)
{
    for (int i = 0; i < 8; i++) {
        h = (h ^ (uint32_t)(v & 0xFFu)) * 16777619u;
        v >>= 8;
    }
    return h;
}

static bool grpHas(const uint32_t *t, uint32_t h)
{
    for (uint32_t i = 0, at = h % RD_DJ_GROUPS; i < RD_DJ_GROUPS; i++) {
        const uint32_t v = t[(at + i) % RD_DJ_GROUPS];
        if (v == h) {
            return true;
        }
        if (v == 0u) {
            return false;
        }
    }
    return false;
}

static void grpPut(uint32_t *t, uint32_t h)
{
    for (uint32_t i = 0, at = h % RD_DJ_GROUPS; i < RD_DJ_GROUPS / 2u; i++) {
        uint32_t *v = &t[(at + i) % RD_DJ_GROUPS];
        if (*v == h) {
            return;
        }
        if (*v == 0u) {
            *v = h;
            return;
        }
    }
}

void rd__dj_group_note(uint32_t layout, const RhiBinding *b, uint32_t n)
{
    if (s_grp.replay != g_rd.replayCounter) {
        memcpy(s_grp.h[2], s_grp.h[1], sizeof(s_grp.h[2]));
        memcpy(s_grp.h[1], s_grp.h[0], sizeof(s_grp.h[1]));
        memset(s_grp.h[0], 0, sizeof(s_grp.h[0]));
        s_grp.replay = g_rd.replayCounter;
    }
    uint32_t h = fnv(2166136261u, layout);
    for (uint32_t i = 0; i < n; i++) {
        h = fnv(h, (uint64_t)b[i].slot | (uint64_t)b[i].type << 32);
        h = fnv(h, (uint64_t)b[i].buffer.id | (uint64_t)b[i].texture.id << 32);
        h = fnv(h, b[i].offset);
        h = fnv(h, b[i].size);
        h = fnv(h, (uint64_t)b[i].aspect | (uint64_t)b[i].sampler.id << 32);
    }
    h = h ? h : 1u;
    g_rdPerf.djGroupsMade++;
    if (grpHas(s_grp.h[1], h) || grpHas(s_grp.h[2], h)) {
        g_rdPerf.djGroupsAlike++;
    }
    grpPut(s_grp.h[0], h);
}

/* ---------------------------------------------------------- the clauses */

static RdDjSums s_sum;

void rd__dj_add(const struct RdPerfRecord *r)
{
    s_sum.joinable += r->djJoinable;
    s_sum.joined += r->djJoined;
    s_sum.fewer += r->djBindsFewer;
    s_sum.sets += r->bindGroupBinds;
    s_sum.calls += r->bindGroupCalls;
    s_sum.offsetOnly += r->bindGroupOffsetBinds;
    s_sum.pipeChanges += r->djPipeChanges;
    s_sum.pipeDepth += r->djPipeDepth;
    s_sum.made += r->djGroupsMade;
    s_sum.alike += r->djGroupsAlike;
}

static const char *joinTag(void)
{
    if (!rhi_bind_join_enabled()) {
        return "off";
    }
    return rhi_bind_join_sabotage() ? "on: the tests' sabotage" : "on";
}

/* fmt at out + *at; a text cut short ends the buffer (*at cap - 1), after
   which nothing more is written */
static void put(char *out, size_t cap, size_t *at, const char *fmt, ...)
{
    if (*at + 1u >= cap) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    const int k = vsnprintf(out + *at, cap - *at, fmt, ap);
    va_end(ap);
    if (k < 0) {
        out[*at] = '\0';
    } else if ((size_t)k >= cap - *at) {
        *at = cap - 1u;
    } else {
        *at += (size_t)k;
    }
}

size_t rd_dj_text(char *out, size_t cap, const RdDjSums *s, double replays, const char *batch,
                  const char *join, bool dynDepth)
{
    if (cap == 0u) {
        return 0;
    }
    out[0] = '\0';
    if (replays <= 0.0) {
        return 0;
    }
    const double n = replays;
    size_t at = 0;
    put(out, cap, &at,
        "; draw joins: %.1f two-pass runs a replay drawn pass by pass after the run before, of "
        "%.1f that could (%.1f pipeline binds fewer; %s), descriptor sets: %.1f bound",
        (double)s->joined / n, (double)s->joinable / n, (double)s->fewer / n, batch,
        (double)s->sets / n);
    if (s->calls) {
        /* Vulkan alone counts its calls */
        put(out, cap, &at, " in %.1f calls (together %s)", (double)s->calls / n, join);
    }
    put(out, cap, &at,
        ", %.1f a set bound again with new offsets alone; pipeline changes: %.1f, %.1f of them "
        "in the depth state alone (dynamic depth %s); bind groups: %.1f of %.1f made as one of "
        "the two pictures before made it",
        (double)s->offsetOnly / n, (double)s->pipeChanges / n, (double)s->pipeDepth / n,
        dynDepth ? "on" : "off", (double)s->alike / n, (double)s->made / n);
    return at;
}

void rd__dj_block(char *out, size_t cap, size_t *at, uint32_t replays)
{
    if (replays && s_sum.sets && *at < cap) {
        *at += rd_dj_text(out + *at, cap - *at, &s_sum, (double)replays, rd__dj_batch_tag(),
                          joinTag(), g_rd.dynDepth);
        if (*at >= cap) {
            *at = cap - 1u;
        }
    }
    memset(&s_sum, 0, sizeof(s_sum));
}

size_t rd__dj_stats_text(const struct RdPerfRecord *r, char *out, size_t cap)
{
    if (cap == 0u) {
        return 0;
    }
    const int k = snprintf(
        out, cap,
        "draw joins: %u of %u two-pass runs drawn pass by pass after the run before (%u "
        "pipeline binds fewer, %s), descriptor sets %u bound in %u calls (together %s), %u a set "
        "bound again with new offsets alone, %u pipeline changes (%u in the depth state alone), "
        "%u of %u bind groups made as one of the two replays before made it",
        r->djJoined, r->djJoinable, r->djBindsFewer, rd__dj_batch_on() ? "on" : "off",
        r->bindGroupBinds, r->bindGroupCalls, rhi_bind_join_enabled() ? "on" : "off",
        r->bindGroupOffsetBinds, r->djPipeChanges, r->djPipeDepth, r->djGroupsAlike,
        r->djGroupsMade);
    return k > 0 ? ((size_t)k < cap ? (size_t)k : cap - 1u) : 0u;
}
