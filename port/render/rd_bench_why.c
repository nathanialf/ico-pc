/*
 * port/render/rd_bench_why.c
 *
 * The "why" of a picture that differs, steps 1 and 2 (rd_bench_why.h).
 */
#include "rd_bench_why.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/bench_pic.h"
#include "rd_bench.h"
#include "rd_overlap.h"
#include "rd_passring.h"
#include "rd_read_site.h" /* rd_read_display_here */
#include "rd_thread.h"
#include "rd_why_fake.h"

#define COME_TRIES 3

/* The steps' own time budget: their worst case of replays left, each at the
   time the steps' replays so far took (their reads included), half as much
   again and 2 s; never past the caller's ceiling.  Set at the start (the
   ceiling: the come-back step is at most 4 COME_TRIES probes), after the
   count (2 per pass left + 2 + 2 x 16 halvings + 4 probes) and after the
   pass is found (2 + 2 ceil(log2 draws) + 4).  A probe is one replay one at
   a time and two back to back.  Spent, the steps stop with their line
   saying so; that is a result, not a stop of the bench (the caller goes
   on). */
static double s_t0, s_deadline, s_ceilMs, s_budgetMs;
static uint32_t s_replays;

static void budget(uint32_t probesLeft, bool behind)
{
    const double now = rd__now_ms();
    const double each = s_replays ? (now - s_t0) / s_replays : 0.0;
    const double want = (double)probesLeft * (behind ? 2.0 : 1.0) * each * 1.5 + 2000.0;
    s_deadline = now + want;
    if (s_deadline > s_t0 + s_ceilMs) {
        s_deadline = s_t0 + s_ceilMs;
    }
    s_budgetMs = s_deadline - s_t0;
}

static uint32_t halvings(uint32_t n)
{
    uint32_t k = 0;
    while (n > 1u) {
        n = (n + 1u) / 2u;
        k++;
    }
    return k;
}

static const char *stopWords(int stopped, char *buf, size_t size)
{
    if (stopped != RD_BENCH_CAPPED) {
        return rd_bench_stop_words(stopped);
    }
    snprintf(buf, size, "its own time budget of %.1f s spent, %u replays at %.0f ms each",
             s_budgetMs / 1000.0, (unsigned)s_replays,
             s_replays ? (rd__now_ms() - s_t0) / s_replays : 0.0);
    return buf;
}

/* the reads' buffer (the render thread fills it while the caller waits)
   and the two DISPLAY pictures of the come-back step */
static uint8_t *s_buf;
static size_t s_cap;
static uint8_t *s_pic[2];
static size_t s_picCap[2];

static bool growTo(uint8_t **p, size_t *cap, size_t need)
{
    if (need <= *cap) {
        return true;
    }
    uint8_t *g = realloc(*p, need);
    if (!g) {
        return false;
    }
    *p = g;
    *cap = need;
    return true;
}

/* ------------------------------------------------------------ the reads */

enum { READ_TARGET, READ_DEPTH, READ_TEXTURE };

typedef struct ReadJob {
    int what;
    uint32_t id;
    bool ok;
    bool refused; /* a depth the store plan drops: not read (rd_store_plan.c) */
    uint64_t hash;
    uint32_t w, h;
} ReadJob;

static void readHere(ReadJob *r)
{
    r->ok = false;
    size_t bytes = 0;
    if (r->what == READ_TEXTURE) {
        const RdTexRec *t = rd__tex_rec(r->id);
        if (!t || !growTo(&s_buf, &s_cap, (size_t)t->w * t->h * 4u)) {
            return;
        }
        r->ok = rd__read_texture((RdTex){r->id}, s_buf, s_cap, &r->w, &r->h);
        bytes = (size_t)r->w * r->h * rd__texel_bytes(t->format);
    } else {
        const RdTargetRec *t = rd__target_rec(r->id);
        if (r->what == READ_DEPTH && g_rd.profile.storePlan && !rd__store_plan_kept(r->id)) {
            r->refused = true; /* a read keeps the target's depth stores from then on */
            return;
        }
        if (!t || !growTo(&s_buf, &s_cap, (size_t)t->tw * t->th * 4u)) {
            return;
        }
        r->ok = r->what == READ_DEPTH
                    ? rd__read_target_depth((RdTarget){r->id}, (float *)(void *)s_buf, s_cap, &r->w,
                                            &r->h)
                    : rd__read_target((RdTarget){r->id}, s_buf, s_cap, &r->w, &r->h);
        bytes = (size_t)r->w * r->h * 4u;
    }
    r->hash = r->ok ? ico_bench_pic_hash(s_buf, bytes) : 0u;
}

static void readJob(void *arg)
{
    readHere(arg);
}

/* on the render thread where there is one (its device and the targets'
   states are its own there) */
static bool readNow(int what, uint32_t id, ReadJob *r)
{
    memset(r, 0, sizeof(*r));
    r->what = what;
    r->id = id;
    if (!rd__render_call(readJob, r)) {
        readHere(r);
    }
    return r->ok;
}

/* ----------------------------------------------------------- the probes */

typedef struct Probe {
    RdReplayWindowStats st;
    RdDrawNote note;
    RdPassRec e;
    bool haveE;
    uint32_t replay;
} Probe;

static bool entryOf(uint64_t seq, RdPassRec *out)
{
    const uint32_t n = rd_passring_count();
    for (uint32_t i = n; seq && i-- > 0;) {
        const RdPassRec *e = rd_passring_get(i);
        if (e->seq == seq) {
            *out = *e;
            return true;
        }
        if (e->seq < seq) {
            break;
        }
    }
    return false;
}

/* the target a pass writes (a copy's or a snapshot's destination), 0 none
   (the VU pre-pass, an upload) */
static uint32_t targetOf(const Probe *p)
{
    if (!p->haveE) {
        return 0;
    }
    switch (p->e.kind) {
    case RD_PASSK_PASS:
    case RD_PASSK_EXACT:
        return p->e.color;
    case RD_PASSK_COPY:
    case RD_PASSK_SNAP:
        return p->e.depth;
    default:
        return 0;
    }
}

/* One replay of run's frame, not presented, under the window: last 0 the
   whole frame, UINT32_MAX no draw (every pass counted), else passes
   1 .. last with, when dLast is not 0, the draws dFirst .. dLast of pass
   last.  One at a time: the threads idle and the GPU drained first; behind:
   right behind a whole replay of the same run, its GPU work left running */
static bool probe(RdBenchFrame *b, const RdWhyRun *run, bool behind, uint32_t last, uint32_t dFirst,
                  uint32_t dLast, Probe *p)
{
    RdBenchVariant base;
    memset(&base, 0, sizeof(base));
    memset(p, 0, sizeof(*p));
    (void)rd_bench_apply(b, run->v ? run->v : &base); /* the threads idle */
    s_replays += behind ? 2u : 1u;                    /* the budget's count (budget above) */
    rd__replay_set_window(0, 0);
    if (!g_rd.hasDevice || rhi_device_lost()) {
        return false;
    }
    if (behind) {
        if (!rd__replay_frame_async(&b->f, 0, false)) {
            return false;
        }
        rd_bench_settle(); /* its CPU side done, its GPU work left running */
    } else {
        rhi_wait_idle();
        rd__why_fake_drained(); /* the overlap fault's drain mark (rd_why_fake.h) */
    }
    if (last == UINT32_MAX) {
        rd__replay_set_window(UINT32_MAX, 0);
    } else if (last && dLast) {
        rd__replay_set_window_draws(1, last, dFirst, dLast, 0, 0);
    } else if (last) {
        rd__replay_set_window(1, last);
    }
    const bool ok = rd__replay_frame(&b->f, 0, false);
    rd_bench_settle();
    rd__replay_window_stats(&p->st);
    rd__replay_window_note(&p->note);
    p->replay = rd__passring_replay_now();
    p->haveE = entryOf(p->st.lastSeq, &p->e);
    rd__replay_set_window(0, 0);
    return ok && g_rd.hasDevice && !rhi_device_lost();
}

/* both runs' pass `last` target after the window (dLast as probe's): 1
   they differ, 0 the same, -1 not read, -2 a probe failed */
static int compareAt(RdBenchFrame *b, const RdWhyRun *a, const RdWhyRun *bb, bool behind,
                     uint32_t last, uint32_t dFirst, uint32_t dLast, Probe *pa, Probe *pb)
{
    ReadJob ra, rb;
    if (!probe(b, a, behind, last, dFirst, dLast, pa)) {
        return -2;
    }
    const uint32_t ta = targetOf(pa);
    const bool okA = ta && readNow(READ_TARGET, ta, &ra);
    if (!probe(b, bb, behind, last, dFirst, dLast, pb)) {
        return -2;
    }
    const uint32_t tb = targetOf(pb);
    const bool okB = tb && readNow(READ_TARGET, tb, &rb);
    if (!okA || !okB || ta != tb) {
        return -1;
    }
    return ra.hash != rb.hash || ra.w != rb.w || ra.h != rb.h;
}

static int stopNow(const RdBenchRunCb *cb)
{
    if (!g_rd.hasDevice || rhi_device_lost()) {
        return RD_BENCH_LOST;
    }
    if (rd__now_ms() > s_deadline) {
        return RD_BENCH_CAPPED; /* the steps' own budget (budget above) */
    }
    return cb && cb->poll ? cb->poll(cb->user) : 0;
}

/* the whole frame of each run, DISPLAY read: 1 they differ */
static int wholeDiffers(RdBenchFrame *b, const RdWhyRun *a, const RdWhyRun *bb, bool behind)
{
    Probe p;
    uint32_t w[2] = {0, 0}, h[2] = {0, 0};
    for (int i = 0; i < 2; i++) {
        if (!probe(b, i == 0 ? a : bb, behind, 0, 0, 0, &p)) {
            return -2;
        }
        uint32_t nw = 0, nh = 0;
        if (!rd_read_display_here(NULL, &nw, &nh) ||
            !growTo(&s_pic[i], &s_picCap[i], (size_t)nw * nh * 4u)) {
            return -1;
        }
        if (!rd_read_display_here(s_pic[i], &w[i], &h[i])) {
            return -1;
        }
    }
    return w[0] != w[1] || h[0] != h[1] || memcmp(s_pic[0], s_pic[1], (size_t)w[0] * h[0] * 4u);
}

/* --------------------------------------------------------------- words */

static const char *typeWords(uint8_t type)
{
    switch (type) {
    case RDC_SKINNED:
        return "skinned";
    case RDC_GRID:
        return "grid";
    case RDC_MESH:
        return "mesh";
    default:
        return "particles";
    }
}

static void drawWords(const RdDrawNote *n, char *out, size_t size)
{
    if (!n->valid) {
        snprintf(out, size, "no draw noted");
    } else if (n->vu) {
        snprintf(out, size, "the model %s (list %d command %u, a %s draw, %u indices), pipeline %s",
                 n->mesh[0] ? n->mesh : "-", (int)n->list, (unsigned)n->cmd, typeWords(n->type),
                 (unsigned)n->count, n->key[0] ? n->key : "-");
    } else {
        const RdTexRec *t = n->tex ? rd__tex_rec(n->tex) : NULL;
        snprintf(out, size,
                 "a sprite or screen draw (list %d command %u, type %u), texture %u (%s %ux%u), "
                 "shaders vs %u fs %u",
                 (int)n->list, (unsigned)n->cmd, (unsigned)n->type, (unsigned)n->tex,
                 t && t->name[0] ? t->name : "-", t ? (unsigned)t->w : 0u, t ? (unsigned)t->h : 0u,
                 (unsigned)n->vs, (unsigned)n->fs);
    }
}

/* what a run's draw reads, after its probe at the draw */
typedef struct Inputs {
    int upload; /* 1 its mesh range uploaded in the replay (hash), 0 not, -1 no mesh */
    uint64_t uploadHash, uploadBytes;
    uint32_t meshId;
    int texture; /* 1 read (hash), 0 not read, -1 none */
    uint64_t textureHash;
    int depth; /* as texture */
    uint64_t depthHash;
    uint64_t cbHash;
    char key[96];
} Inputs;

static void inputsOf(const RdBenchFrame *b, const Probe *p, Inputs *in)
{
    memset(in, 0, sizeof(*in));
    in->upload = -1;
    in->texture = -1;
    in->depth = -1;
    const RdDrawNote *n = &p->note;
    snprintf(in->key, sizeof(in->key), "%s", n->key);
    in->cbHash = n->cbHash;
    if (n->list >= 0 && n->list < RD_LIST_COUNT && n->cmd < b->f.lists[n->list].count) {
        const RdCmd *c = &b->f.lists[n->list].cmds[n->cmd];
        if (n->vu && (c->type == RDC_MESH || c->type == RDC_SKINNED)) {
            uint32_t slot = 0;
            uint64_t off = 0, size = 0;
            in->meshId = c->u[0];
            in->upload = 0;
            if (rd__why_upload_of(c->u[0], &slot, &off, &size) && slot < RHI_FRAMES_IN_FLIGHT &&
                g_rd.ringMap[slot] && off + size <= g_rd.ringCap[slot]) {
                in->upload = 1;
                in->uploadBytes = size;
                in->uploadHash = ico_bench_pic_hash(g_rd.ringMap[slot] + off, (size_t)size);
            }
        }
    }
    ReadJob r;
    if (n->tex) {
        in->texture = readNow(READ_TEXTURE, n->tex, &r) ? 1 : 0;
        in->textureHash = r.hash;
    }
}

static const char *cmpWords(int a, int b, uint64_t ha, uint64_t hb, const char *none)
{
    if (a == -1 && b == -1) {
        return none;
    }
    if (a != 1 || b != 1) {
        return "not read back";
    }
    return ha == hb ? "the same" : "differs";
}

/* ---------------------------------------------------------- the steps */

int rd_bench_why_steps(RdBenchFrame *b, const char *head, const RdWhyRun *a, const RdWhyRun *bRun,
                       bool backToBack, double capMs, const RdBenchRunCb *cb, RdWhyResult *out)
{
    char drawA[384], ring[384], sw[160];
    s_t0 = rd__now_ms();
    s_replays = 0;
    s_ceilMs = capMs > 0.0 ? capMs : 1e9;
    s_deadline = s_t0 + s_ceilMs;
    s_budgetMs = s_ceilMs;
    Probe pa, pb;
    memset(out, 0, sizeof(*out));
    int stopped = 0, come = RD_WHY_NOT_BACK;
    /* does it come back: one at a time first, then back to back */
    for (int mode = backToBack ? 1 : 0; mode < 2 && come == RD_WHY_NOT_BACK && !stopped; mode++) {
        for (int t = 0; t < COME_TRIES && come == RD_WHY_NOT_BACK; t++) {
            if ((stopped = stopNow(cb)) != 0) {
                break;
            }
            const int d = wholeDiffers(b, a, bRun, mode == 1);
            if (d == -2) {
                stopped = RD_BENCH_LOST;
                break;
            }
            if (d == 1) {
                come = mode == 1 ? RD_WHY_BACK_TO_BACK : RD_WHY_ONE_AT_A_TIME;
            }
        }
    }
    out->come = come;
    const bool behind = come == RD_WHY_BACK_TO_BACK;
    const char *modeWords = behind
                                ? "each posted right behind a picture of its own still on the GPU"
                                : "each drawn one at a time with the GPU drained";
    if (stopped) {
        snprintf(out->where, sizeof(out->where), "%swhere: stopped (%s) before the passes", head,
                 stopWords(stopped, sw, sizeof(sw)));
        goto done;
    }
    if (come == RD_WHY_NOT_BACK) {
        snprintf(out->where, sizeof(out->where),
                 "%swhere: the difference did not come back with A (%s) and B (%s) drawn whole, "
                 "%d times one at a time with the GPU drained and %d times back to back: it needs "
                 "the timing it was seen with; the passes not compared",
                 head, a->name, bRun->name, backToBack ? 0 : COME_TRIES, COME_TRIES);
        goto done;
    }
    /* the passes counted (nothing drawn) */
    if (!probe(b, a, behind, UINT32_MAX, 0, 0, &pa)) {
        stopped = RD_BENCH_LOST;
        snprintf(out->where, sizeof(out->where), "%swhere: stopped (the device) at the count",
                 head);
        goto done;
    }
    out->passes = pa.st.passes;
    budget(2u * out->passes + 2u + 2u * 16u + 4u, behind);
    /* step 1: the first pass whose target differs */
    uint32_t unread = 0, skipped = 0;
    for (uint32_t k = 1; k <= out->passes && !out->pass; k++) {
        if ((stopped = stopNow(cb)) != 0) {
            snprintf(out->where, sizeof(out->where),
                     "%swhere: stopped (%s) at pass %u of %u, the passes before it the same", head,
                     stopWords(stopped, sw, sizeof(sw)), k, out->passes);
            goto done;
        }
        const int d = compareAt(b, a, bRun, behind, k, 0, 0, &pa, &pb);
        if (d == -2) {
            stopped = RD_BENCH_LOST;
            goto done;
        }
        if (d < 0) {
            if (targetOf(&pa) == 0) {
                skipped++;
            } else {
                unread++;
            }
            continue;
        }
        if (d == 1) {
            out->pass = k;
        }
    }
    if (!out->pass) {
        snprintf(out->where, sizeof(out->where),
                 "%swhere (A %s, B %s; %s): no pass's target differs of %u (%u without a target "
                 "of their own, %u not read back): the difference is in what the passes leave "
                 "outside their targets, or in the present",
                 head, a->name, bRun->name, modeWords, out->passes, skipped, unread);
        goto done;
    }
    /* the pass's own words, from A's probe at it */
    char passWords[384];
    passWords[0] = '\0';
    if (pa.haveE) {
        rd_passring_format_bisect(&pa.e, out->pass, out->passes, pa.st.lastDraws, rd_perf_post_name,
                                  passWords, sizeof(passWords));
    } else {
        snprintf(passWords, sizeof(passWords), "pass %u of %u (not in the pass ring)", out->pass,
                 out->passes);
    }
    out->draws = pa.st.lastDraws;
    /* the halving below compares A and B after the same number of draws of
       the pass: only the same commands where both draw as many (a row that
       adds or removes draws, the two-pass blend's alpha passes or the
       one-pass blend's, shifts B's draw numbers, and its draw and inputs
       would be another command's) */
    if (pb.st.lastDraws != pa.st.lastDraws) {
        snprintf(out->where, sizeof(out->where),
                 "%swhere (A %s, B %s; %s): %s differs first; its draws not halved: B draws %u "
                 "in it where A draws %u (the same draw number is not the same command in the "
                 "two runs)",
                 head, a->name, bRun->name, modeWords, passWords, (unsigned)pb.st.lastDraws,
                 (unsigned)pa.st.lastDraws);
        goto done;
    }
    budget(2u + 2u * halvings(out->draws) + 4u, behind);
    if (out->draws == 0) {
        snprintf(out->where, sizeof(out->where),
                 "%swhere (A %s, B %s; %s): %s differs first, with no draw in it (its clear, copy "
                 "or snapshot)",
                 head, a->name, bRun->name, modeWords, passWords);
        goto done;
    }
    /* before its first draw (a draw window that takes none of them) */
    {
        const int d0 =
            compareAt(b, a, bRun, behind, out->pass, out->draws + 1u, out->draws + 1u, &pa, &pb);
        if (d0 == 1) {
            snprintf(out->where, sizeof(out->where),
                     "%swhere (A %s, B %s; %s): %s differs first, already before its first draw "
                     "(its load or clear)",
                     head, a->name, bRun->name, modeWords, passWords);
            goto done;
        }
    }
    /* the draws halved */
    uint32_t lo = 0, hi = out->draws;
    while (hi - lo > 1u) {
        if ((stopped = stopNow(cb)) != 0) {
            snprintf(out->where, sizeof(out->where),
                     "%swhere (A %s, B %s; %s): %s differs first; stopped (%s) between its draws "
                     "%u and %u",
                     head, a->name, bRun->name, modeWords, passWords,
                     stopWords(stopped, sw, sizeof(sw)), lo + 1u, hi);
            goto done;
        }
        const uint32_t mid = lo + (hi - lo) / 2u;
        const int d = compareAt(b, a, bRun, behind, out->pass, 1, mid, &pa, &pb);
        if (d == -2) {
            stopped = RD_BENCH_LOST;
            goto done;
        }
        if (d == 1) {
            hi = mid;
        } else {
            lo = mid;
        }
    }
    out->draw = hi;
    /* the draw in both runs: its note and what it reads */
    Inputs ia, ib;
    Probe qa, qb;
    if (!probe(b, a, behind, out->pass, 1, out->draw, &qa)) {
        stopped = RD_BENCH_LOST;
        goto done;
    }
    inputsOf(b, &qa, &ia);
    if (!probe(b, bRun, behind, out->pass, 1, out->draw, &qb)) {
        stopped = RD_BENCH_LOST;
        goto done;
    }
    inputsOf(b, &qb, &ib);
    const uint32_t replayB = qb.replay;
    drawWords(&qb.note, drawA, sizeof(drawA));
    snprintf(out->where, sizeof(out->where),
             "%swhere (A %s, B %s; %s): %s differs first, its draw %u of %u first: %s", head,
             a->name, bRun->name, modeWords, passWords, out->draw, out->draws, drawA);
    /* the depth before the draw, in both runs */
    {
        const uint32_t dF = out->draw >= 2u ? 1u : out->draws + 1u;
        const uint32_t dL = out->draw >= 2u ? out->draw - 1u : out->draws + 1u;
        ReadJob r;
        for (int i = 0; i < 2; i++) {
            Probe pd;
            if (!probe(b, i == 0 ? a : bRun, behind, out->pass, dF, dL, &pd)) {
                stopped = RD_BENCH_LOST;
                goto done;
            }
            const uint32_t dt = pd.haveE && pd.e.kind == RD_PASSK_PASS ? pd.e.depth : 0u;
            Inputs *in = i == 0 ? &ia : &ib;
            if (dt) {
                in->depth = readNow(READ_DEPTH, dt, &r) ? 1 : (r.refused ? -2 : 0);
                in->depthHash = r.hash;
            }
        }
    }
    /* the inputs line */
    {
        const RdMeshRec *m = ib.meshId ? rd__mesh_rec(ib.meshId) : NULL;
        char meshName[32];
        snprintf(meshName, sizeof(meshName), "%.24s", m && m->name[0] ? m->name : "-");
        const bool upDiff = ia.upload == 1 && ib.upload == 1 && ia.uploadHash != ib.uploadHash;
        const bool texDiff = ia.texture == 1 && ib.texture == 1 && ia.textureHash != ib.textureHash;
        const bool cbDiff = qa.note.vu && qb.note.vu && ia.cbHash != ib.cbHash;
        const bool depthDiff = ia.depth == 1 && ib.depth == 1 && ia.depthHash != ib.depthHash;
        const bool keyDiff = strcmp(ia.key, ib.key) != 0;
        if (ib.upload == 1 || ia.upload == 1) {
            snprintf(ring, sizeof(ring),
                     "uploaded in the replay (%llu bytes from the upload ring, "
                     "the source of the arena's copy): %s",
                     (unsigned long long)ib.uploadBytes,
                     ia.upload == 1 && ib.upload == 1 ? (upDiff ? "differs" : "the same")
                                                      : "in one run alone");
        } else if (ib.upload == 0) {
            snprintf(ring, sizeof(ring),
                     "not uploaded in the replay (its arena bytes, uploaded earlier, not read "
                     "back)");
        } else {
            snprintf(ring, sizeof(ring), "none (not a mesh draw)");
        }
        size_t at = (size_t)snprintf(
            out->inputs, sizeof(out->inputs),
            "%sinputs of that draw (A against B): the mesh %s's range: %s; its texture %u: %s; "
            "its uniform block: %s; the depth before it: %s; the VU record: not read back (a "
            "device buffer made without the copy-source use); its pipeline: %s",
            head, meshName, ring, (unsigned)qb.note.tex,
            cmpWords(ia.texture, ib.texture, ia.textureHash, ib.textureHash, "none"),
            qa.note.vu && qb.note.vu ? (cbDiff ? "differs" : "the same")
                                     : "not noted (not a VU draw)",
            ia.depth == -2 || ib.depth == -2
                ? "not read back (its depth stores are dropped by the store plan, and a read "
                  "keeps them from then on)"
                : cmpWords(ia.depth, ib.depth, ia.depthHash, ib.depthHash, "none (no depth)"),
            keyDiff ? "differs" : "the same");
        if (at < sizeof(out->inputs) && keyDiff) {
            at += (size_t)snprintf(out->inputs + at, sizeof(out->inputs) - at, " (A %s; B %s)",
                                   ia.key[0] ? ia.key : "-", ib.key[0] ? ib.key : "-");
        }
        if (at < sizeof(out->inputs)) {
            if (upDiff) {
                RdOverlapNow ov;
                char when[192];
                if (rd_overlap_now(replayB, &ov)) {
                    if (ov.gapMs[RD_OV_MESH] >= 0.0) {
                        snprintf(when, sizeof(when),
                                 "submitted with the picture before %s, its end %.2f ms after "
                                 "the write's submission",
                                 rd_overlap_before_words(ov.beforeAtSubmit), ov.gapMs[RD_OV_MESH]);
                    } else {
                        snprintf(when, sizeof(when), "submitted with the picture before %s",
                                 rd_overlap_before_words(ov.beforeAtSubmit));
                    }
                } else {
                    snprintf(when, sizeof(when), "its submission's figures not followed any more");
                }
                at += (size_t)snprintf(out->inputs + at, sizeof(out->inputs) - at,
                                       "; the input that differs: the mesh %s's range, written by "
                                       "its upload in B's replay's first list, %s",
                                       meshName, when);
            } else if (texDiff) {
                at += (size_t)snprintf(out->inputs + at, sizeof(out->inputs) - at,
                                       "; the input that differs: its texture %u (as read back)",
                                       (unsigned)qb.note.tex);
            } else if (cbDiff) {
                at += (size_t)snprintf(out->inputs + at, sizeof(out->inputs) - at,
                                       "; the input that differs: its uniform block (the VuCB "
                                       "the CPU wrote)");
            } else if (depthDiff) {
                at += (size_t)snprintf(out->inputs + at, sizeof(out->inputs) - at,
                                       "; the input that differs: the depth before it");
            } else if (keyDiff) {
                at += (size_t)snprintf(out->inputs + at, sizeof(out->inputs) - at,
                                       "; the inputs read are equal and its pipeline differs: "
                                       "the draw's state is not the same in the two runs");
            } else {
                at += (size_t)snprintf(out->inputs + at, sizeof(out->inputs) - at,
                                       "; the inputs read are equal and its output differs: the "
                                       "driver executed equal inputs differently (the arena's "
                                       "and the record's device bytes not read back)");
            }
        }
        if (at < sizeof(out->inputs) && behind) {
            snprintf(out->inputs + at, sizeof(out->inputs) - at,
                     "; the condition: it differs only when posted right behind a picture still "
                     "on the GPU");
        }
    }
done:
    rd_bench_switches_restore();
    (void)rd_bench_mask(&b->f, b->orig, b->cls, 0, 0);
    out->stopped = stopped;
    return stopped == RD_BENCH_CAPPED ? 0 : stopped; /* its own budget: said in its line */
}
