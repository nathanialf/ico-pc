/* rd_comp_three.c: the shadow composites of one shadow as one draw (what,
 * where and why: rd_comp_three.h; docs/port/RENDER_PERF_2.md "The shadow
 * composites as one draw").
 *
 *   rd__c3_hold      doScreen, before a run opens: the open run held back
 *                    when it is the composite before this one
 *   rd__c3_flush     flushScreenRun, first: the held runs drawn as they
 *                    were, or the last turned into the one draw in place
 *   rd__c3_selftest  the gate on the device (the file's end)
 *
 * The held runs are copies of rd_replay.c's ScreenRun with their staged
 * vertices; drawn as they were, each is swapped into r->run and s_runVx and
 * flushed by rd_replay.c's own flushScreenRun (passed in), so its draw is
 * the one it would have been, only later in the same pass, before the run
 * that follows (nothing draws between: every action that records anything
 * flushes the open run first, rd_replay.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_comp_spec.h"
#include "rd_comp_three.h"
#include "rd_replay.h"
#include "rd_shadow_box.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_C3_WHY_COUNT] = {
    [RD_C3_WHY_NONE] = "inside the one draw",
    [RD_C3_WHY_OFF] = ("off (ICO_RD_COMP_THREE=0, the build's RD_COMP_THREE_DEFAULT 0, the bench's "
                       "variant or the loss ladder)"),
    [RD_C3_WHY_TEST] = "no sprite_comp3_ps module or its self-test not passed",
    [RD_C3_WHY_DEVICE] = "no dual-source blending, a multisampled pass or not Vulkan",
    [RD_C3_WHY_FORM] = "not the composite's form (key, flags, two passes, a joined run)",
    [RD_C3_WHY_ALPHA] = "a level's largest alpha above 0x80",
    [RD_C3_WHY_ALONE] = "no composite of the same shadow before or after it",
    [RD_C3_WHY_MATCH] = "the composite before differs (pass, key, DATE, vertices or colour)",
    [RD_C3_WHY_MAP] = "a level's UVs not an affine map of the last's",
    [RD_C3_WHY_PIPE] = "the one draw's pipeline or group not made",
};

const char *rd__c3_why_text(int why)
{
    return why >= 0 && why < RD_C3_WHY_COUNT ? kWhy[why] : "?";
}

#define C3_HELD 2 /* the composites held before the last: a shadow's three */

typedef struct C3Held {
    ScreenRun run;
    uint8_t *vx; /* its staged vertices */
    size_t cap;
} C3Held;

/* a run opened by a candidate (a composite the gate took) */
typedef struct C3Cand {
    bool live;
    uint32_t ord, count, replay;
    RhiRect all; /* its scissor before the volumes' box */
} C3Cand;

static struct {
    int env;
    long lost;
    int test; /* 0 not run, 1 passed, 2 failed or not run */
    char words[400];
    char stateSaid[560];
    /* the one draw's bias in levels (rd_c3_bias, chosen by the self-test
       from the native draw's measured rounding), and the rounding's words */
    float bias;
    char biasWords[96];
    bool said[RD_C3_WHY_COUNT], firstSaid, droppedSaid;
    uint64_t taken, draws, seen;
    int lastWhy;
    /* this replay's */
    uint32_t replay, rTaken, rDraws, rSeen;
    /* the run in r->run if a candidate opened it, and the draw about to */
    C3Cand cur, next;
    int pendWhy; /* why the held ones are drawn as they were at the next flush */
    C3Held held[C3_HELD];
    unsigned nHeld;
    bool justHeld, inFlush;
    /* the self-test's replays: arm 0 off, arm 1 on whatever the state */
    bool testing;
    int testArm;
    bool sabotage;
    RhiBindGroupLayout layout;
} s_c3 = {.env = -1};

static struct {
    uint64_t taken, draws, seen, why[RD_C3_WHY_COUNT];
} s_blk;

static int s_force = -1;

int rd__c3_test_state(const char **words)
{
    if (words) {
        *words = s_c3.words[0] ? s_c3.words : "not run";
    }
    return s_c3.test;
}

static bool wanted(void)
{
    if (s_c3.lost > 0) {
        return false;
    }
    if (s_force >= 0) {
        return s_force == 1;
    }
    return s_c3.env >= 1 || (s_c3.env < 0 && RD_COMP_THREE_DEFAULT);
}

static bool deviceOk(void)
{
    const RhiLimits *lim = g_rd.hasDevice ? rhi_limits() : NULL;
    return lim && lim->dualSourceBlend && !g_rd.noDual && rhi_backend() == RHI_BACKEND_VULKAN &&
           g_rd.passSamples <= 1u;
}

static bool made(void)
{
    return g_rd.fs[RD_FS_SPRITE_COMP3].id && s_c3.layout.id;
}

bool rd__c3_on(void)
{
    return wanted() && made() && s_c3.test == 1;
}

bool rd__c3_fs(uint8_t fs)
{
    return fs == RD_FS_SPRITE_COMP3 || fs == RD_FS_SPRITE_COMP3_DATE;
}

const char *rd__c3_fs_name(uint8_t fs)
{
    return fs == RD_FS_SPRITE_COMP3_DATE ? RD_C3_NAME_DATE : RD_C3_NAME;
}

RhiBindGroupLayout rd__c3_layout(void)
{
    return s_c3.layout;
}

static void stateNote(void)
{
    char line[sizeof(s_c3.stateSaid)];
    const char *how = s_c3.lost > 0           ? "the loss ladder (ICO_LOSS_ROW)"
                      : s_force == 0          ? "the bench's variant: off"
                      : s_force == 1          ? "the bench's variant: on"
                      : s_c3.env == 0         ? "ICO_RD_COMP_THREE=0"
                      : s_c3.env == 1         ? "ICO_RD_COMP_THREE=1"
                      : s_c3.env == 2         ? "ICO_RD_COMP_THREE=sabotage"
                      : RD_COMP_THREE_DEFAULT ? "the build's default (a release candidate)"
                                              : "RD_COMP_THREE_DEFAULT 0 (a release)";
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!made()) {
        snprintf(line, sizeof(line),
                 "off (%s): no sprite_comp3_ps module (Vulkan with dual-source blending alone)",
                 how);
    } else if (s_c3.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_c3.words);
    } else if (s_c3.test == 2) {
        snprintf(line, sizeof(line), "off for the run (self-test %s; %s)", s_c3.words, how);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s)", how);
    }
    if (strcmp(line, s_c3.stateSaid) != 0) {
        snprintf(s_c3.stateSaid, sizeof(s_c3.stateSaid), "%s", line);
        rd__log("comp three: the shadow composites of one shadow as one draw (sprite_comp3_ps, "
                "within %d levels of the draws one by one; the draws where it refuses): %s",
                RD_C3_LEVELS, line);
    }
}

void rd__c3_force(int v)
{
    s_force = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

void rd__c3_shutdown(void)
{
    for (int i = RD_FS_SPRITE_COMP3; i <= RD_FS_SPRITE_COMP3_DATE; i++) {
        if (g_rd.hasDevice && g_rd.fs[i].id) {
            rhi_destroy_shader(g_rd.fs[i]);
        }
        g_rd.fs[i] = (RhiShader){0};
    }
    if (g_rd.hasDevice && s_c3.layout.id) {
        rhi_destroy_bind_group_layout(s_c3.layout);
    }
    s_c3.layout = (RhiBindGroupLayout){0};
    for (unsigned i = 0; i < C3_HELD; i++) {
        free(s_c3.held[i].vx);
        s_c3.held[i].vx = NULL;
        s_c3.held[i].cap = 0;
    }
}

void rd__c3_init(void)
{
    rd__c3_shutdown();
    memset(&s_c3, 0, sizeof(s_c3));
    s_c3.env = rd_c3_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_c3.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_c3.lost = s_c3.lost > 0 ? s_c3.lost : 0;
    /* made where it may be asked (the bench's variant included: a release
     * candidate runs the self-test for its row), on Vulkan with the
     * dual-source blend alone (rd_init sets g_rd.noDual after this: the
     * hold reads it again) */
    const RhiLimits *lim = g_rd.hasDevice ? rhi_limits() : NULL;
    if (lim && lim->dualSourceBlend && rhi_backend() == RHI_BACKEND_VULKAN && s_c3.lost == 0 &&
        s_c3.env != 0 && (wanted() || RD_COMP_THREE_DEFAULT) && ico_find_shader(RD_C3_NAME)) {
        enum { FS = 1u << RHI_STAGE_FRAGMENT };

        static const RhiBindSlot kSlots[7] = {
            {1, RHI_BIND_SAMPLED_TEXTURE, FS}, {1, RHI_BIND_SAMPLER, FS},
            {2, RHI_BIND_SAMPLED_TEXTURE, FS}, {3, RHI_BIND_SAMPLED_TEXTURE, FS},
            {3, RHI_BIND_SAMPLER, FS},         {4, RHI_BIND_SAMPLED_TEXTURE, FS},
            {4, RHI_BIND_SAMPLER, FS}};
        s_c3.layout = rhi_create_bind_group_layout(
            &(RhiBindGroupLayoutDesc){kSlots, 7, "rd comp three: t1..t4"});
        if (s_c3.layout.id) {
            g_rd.fs[RD_FS_SPRITE_COMP3] = rd__make_shader(RD_C3_NAME);
            if (ico_find_shader(RD_C3_NAME_DATE)) {
                g_rd.fs[RD_FS_SPRITE_COMP3_DATE] = rd__make_shader(RD_C3_NAME_DATE);
            }
        }
    }
    stateNote();
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

/* n composites drawn inside a one draw (why NONE) or as before */
static void counted(int why, uint32_t n, uint32_t ord)
{
    if (s_c3.testing || n == 0) {
        return;
    }
    s_c3.lastWhy = why;
    s_c3.seen += n;
    s_c3.rSeen += n;
    blkAdd(&s_blk.seen, n);
    blkAdd(&s_blk.why[why], n);
    if (why == RD_C3_WHY_NONE) {
        s_c3.taken += n;
        s_c3.rTaken += n;
        blkAdd(&s_blk.taken, n);
    }
    if (why != RD_C3_WHY_NONE && why != RD_C3_WHY_OFF && !s_c3.said[why]) {
        s_c3.said[why] = true;
        rd__log("comp three: frame %u: a shadow composite drawn as before: %s (command %u; "
                "reported once for this reason)",
                g_rd.replayCounter, kWhy[why], ord);
    }
}

static void replayRoll(void)
{
    if (s_c3.replay == g_rd.replayCounter) {
        return;
    }
    if (s_c3.nHeld && !s_c3.droppedSaid) {
        /* never seen: the replay's end flushes the open run (rd_replay.h) */
        s_c3.droppedSaid = true;
        rd__log("comp three: frame %u: %u held composites left at a replay's end, not drawn "
                "(reported once)",
                s_c3.replay, s_c3.nHeld);
    }
    s_c3.replay = g_rd.replayCounter;
    s_c3.rTaken = s_c3.rDraws = s_c3.rSeen = 0;
    s_c3.cur.live = s_c3.next.live = false;
    s_c3.nHeld = 0;
    s_c3.justHeld = false;
    s_c3.pendWhy = RD_C3_WHY_NONE;
}

static bool curIs(const ScreenRun *q)
{
    return s_c3.cur.live && s_c3.cur.replay == g_rd.replayCounter && q->count &&
           q->ord == s_c3.cur.ord && q->count == s_c3.cur.count;
}

/* the composite this run's command would be drawn as, taken or why not */
static int gateWhy(const ScreenRun *nr)
{
    uint32_t hi = 0;
    if (!s_c3.testing) {
        if (!rd__c3_on()) {
            return RD_C3_WHY_TEST; /* wanted: no module, or its self-test not passed */
        }
        (void)rd__shadow_box_comp_alpha(&hi);
    }
    if (!deviceOk()) {
        return RD_C3_WHY_DEVICE;
    }
    if (nr->passes != 1 || nr->key.fs != RD_FS_SPRITE || nr->key.gs.nodual != 0 ||
        nr->key.dst != RHI_DST_READ_NONE ||
        rd_comp_spec_key_form(&nr->key) != RD_COMP_SPEC_FORM_COMPOSITE ||
        rd_comp_spec_flags_why(nr->cb.mode[0], nr->cb.mode[1]) != RD_COMP_SPEC_WHY_NONE ||
        nr->stride != sizeof(IcoSpriteVertex) || nr->count == 0) {
        return RD_C3_WHY_FORM;
    }
    if (hi > 128u) {
        return RD_C3_WHY_ALPHA;
    }
    return RD_C3_WHY_NONE;
}

/* the open run q (a candidate) and the next composite nr of the same shadow */
static bool pairs(const Replay *r, const ScreenRun *q, const ScreenRun *nr, const RhiRect *all)
{
    return q->passSerial == r->passSerial && q->writeSerial == r->writeSerial &&
           q->dateSerial == r->dateSerial && q->dateFor == r->dateFor &&
           q->dateTex == nr->dateTex && q->pipe.id == nr->pipe.id && q->prim == nr->prim &&
           q->stride == nr->stride && q->count == nr->count && q->passes == nr->passes &&
           memcmp(&q->key, &nr->key, sizeof(q->key)) == 0 &&
           q->frame.group.id == nr->frame.group.id && q->frame.offset == nr->frame.offset &&
           q->cb.mode[0] == nr->cb.mode[0] && q->cb.mode[1] == nr->cb.mode[1] &&
           q->cb.mode[2] == nr->cb.mode[2] && q->cb.mode[3] == nr->cb.mode[3] &&
           memcmp(&s_c3.cur.all, all, sizeof(*all)) == 0;
}

bool rd__c3_hold(Replay *r, const ScreenRun *nr, const RhiRect *scAll)
{
    if (!s_c3.testing && !wanted()) {
        return false; /* off: today's replay, nothing kept or counted */
    }
    replayRoll();
    s_c3.next.live = false;
    const bool comp = s_c3.testing ? s_c3.testArm == 1 && rd_comp_spec_key_form(&nr->key) ==
                                                              RD_COMP_SPEC_FORM_COMPOSITE
                                   : rd__shadow_box_comp_alpha(&(uint32_t){0});
    if (!comp) {
        return false; /* not a shadow composite */
    }
    const int why = gateWhy(nr);
    if (why != RD_C3_WHY_NONE) {
        counted(why, 1, g_rdStoreOrd);
        return false;
    }
    s_c3.next = (C3Cand){true, g_rdStoreOrd, nr->count, g_rd.replayCounter, *scAll};
    ScreenRun *q = &r->run;
    if (!curIs(q) || s_c3.nHeld >= C3_HELD) {
        return false; /* nr begins a shadow's composites (the flush draws the run before) */
    }
    if (!pairs(r, q, nr, scAll)) {
        s_c3.pendWhy = RD_C3_WHY_MATCH;
        return false;
    }
    C3Held *h = &s_c3.held[s_c3.nHeld];
    const size_t bytes = (size_t)q->count * q->stride;
    if (bytes > h->cap) {
        uint8_t *b = (uint8_t *)realloc(h->vx, bytes);
        if (!b) {
            return false;
        }
        h->vx = b;
        h->cap = bytes;
    }
    memcpy(h->vx, s_runVx, bytes);
    h->run = *q;
    s_c3.nHeld++;
    q->count = 0; /* held: the flush that follows draws nothing */
    s_c3.justHeld = true;
    return true;
}

static void promote(void)
{
    s_c3.cur = s_c3.next.live && s_c3.next.replay == g_rd.replayCounter ? s_c3.next : (C3Cand){0};
    s_c3.next.live = false;
}

/* the held runs drawn as they were, in order, by rd_replay.c's flush */
static void drawHeld(Replay *r, void (*flush)(Replay *))
{
    const ScreenRun keep = r->run;
    uint8_t *const keepVx = s_runVx;
    const int pending = r->perfPending; /* the post's change after the run that follows */
    r->perfPending = 0;
    s_c3.inFlush = true;
    for (unsigned i = 0; i < s_c3.nHeld; i++) {
        r->run = s_c3.held[i].run;
        s_runVx = s_c3.held[i].vx;
        flush(r);
    }
    s_c3.inFlush = false;
    s_runVx = keepVx;
    r->run = keep;
    r->perfPending = pending;
    s_c3.nHeld = 0;
}

/* a run's drawn region: its rectangles' hull, else its scissor */
static RhiRect region(const ScreenRun *q)
{
    if (!q->nRects) {
        return q->sc;
    }
    RhiRect h = {0, 0, 0, 0};
    for (unsigned i = 0; i < q->nRects; i++) {
        h = rd_c3_hull(h, q->rects[i]);
    }
    return h;
}

/* the last run q turned into the one draw of the held ones and itself;
 * RD_C3_WHY_NONE when done, else why not (q untouched) */
static int combine(Replay *r, ScreenRun *q)
{
    const unsigned n = s_c3.nHeld;
    const IcoSpriteVertex *cv = (const IcoSpriteVertex *)s_runVx;
    uint32_t col[3] = {0, 0, 0};
    float map[2][4] = {{1.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 0.0f, 0.0f}};
    RhiTexture tex[2] = {g_rd.dummy, g_rd.dummy};
    RhiSampler smp[2] = {{q->sampler}, {q->sampler}};
    if (!rd_c3_one_colour(cv, q->count, &col[2]) || col[2] == 0u) {
        return RD_C3_WHY_MATCH; /* colour 0 is a missing level's word (sprite_comp3_level) */
    }
    RhiRect hull = region(q);
    for (unsigned i = 0; i < n; i++) {
        const C3Held *h = &s_c3.held[i];
        const unsigned slot = n == 2 ? i : 1u; /* a pair: A missing, B and C */
        const IcoSpriteVertex *hv = (const IcoSpriteVertex *)h->vx;
        if (h->run.count != q->count || !rd_c3_same_places(hv, cv, q->count) ||
            !rd_c3_one_colour(hv, q->count, &col[slot]) || col[slot] == 0u) {
            return RD_C3_WHY_MATCH;
        }
        if (!rd_c3_uv_map(hv, h->run.cb.tex[2], h->run.cb.tex[3], h->run.cb.scale[2], cv,
                          q->cb.tex[2], q->cb.tex[3], q->cb.scale[2], q->count, map[slot])) {
            return RD_C3_WHY_MAP;
        }
        tex[slot] = (RhiTexture){h->run.tex};
        smp[slot] = (RhiSampler){h->run.sampler};
        hull = rd_c3_hull(hull, region(&h->run));
    }
    hull = rd_c3_cut(hull, s_c3.cur.all);
    const bool date = (q->cb.mode[0] & RD_COMP_SPEC_DATE) != 0u;
    if (date && !g_rd.fs[RD_FS_SPRITE_COMP3_DATE].id) {
        return RD_C3_WHY_PIPE;
    }
    RdPipeKeyInt k = q->key;
    k.fs = date ? RD_FS_SPRITE_COMP3_DATE : RD_FS_SPRITE_COMP3;
    k.gs.blend = RD_BLEND_CD_FIX_ADD_CS; /* Cs + Cd * c1: RD_BP_DST_FIX */
    const RhiPipeline p = rd__get_pipeline(&k);
    if (!p.id) {
        return RD_C3_WHY_PIPE;
    }
    RhiBinding b[7];
    memset(b, 0, sizeof(b));
    const uint32_t slots[7] = {1, 1, 2, 3, 3, 4, 4};
    const RhiBindType types[7] = {RHI_BIND_SAMPLED_TEXTURE, RHI_BIND_SAMPLER,
                                  RHI_BIND_SAMPLED_TEXTURE, RHI_BIND_SAMPLED_TEXTURE,
                                  RHI_BIND_SAMPLER,         RHI_BIND_SAMPLED_TEXTURE,
                                  RHI_BIND_SAMPLER};
    for (int i = 0; i < 7; i++) {
        b[i].slot = slots[i];
        b[i].type = types[i];
    }
    b[0].texture = (RhiTexture){q->tex};
    b[1].sampler = (RhiSampler){q->sampler};
    b[2].texture = q->dateTex ? (RhiTexture){q->dateTex} : g_rd.dummy;
    b[3].texture = tex[0];
    b[4].sampler = smp[0];
    b[5].texture = tex[1];
    b[6].sampler = smp[1];
    const RhiBindGroup g = rd__replay_bind_group(s_c3.layout, b, 7);
    if (!g.id) {
        return RD_C3_WHY_PIPE;
    }
    if (s_c3.testing && s_c3.sabotage) {
        /* the second level's vertex alpha at 3/4: the self-test must refuse */
        const uint32_t a = (col[1] >> 24) * 3u / 4u;
        col[1] = (col[1] & 0x00FFFFFFu) | a << 24;
    }
    IcoDrawCB cb = q->cb;
    cb.aux0[0] = col[0];
    cb.aux0[1] = col[1];
    cb.aux0[2] = col[2];
    memcpy(&cb.aux0[3], &s_c3.bias, sizeof(cb.aux0[3])); /* sprite_comp3_ps's bias */
    memcpy(cb.uvRect, map[0], sizeof(cb.uvRect));
    memcpy(cb.param, map[1], sizeof(cb.param));
    /* the composites' notes for their own entry dropped (rd_comp_spec.c):
     * drawn here, neither by sprite_comp_ps nor kept on sprite_ps */
    for (unsigned i = 0; i < n; i++) {
        rd__comp_spec_folded(s_c3.held[i].run.ord);
    }
    rd__comp_spec_folded(q->ord);
    const uint32_t first = n ? s_c3.held[0].run.ord : q->ord;
    q->key = k;
    q->pipe = p;
    q->cb = cb;
    q->g2 = g;
    q->sc = hull;
    q->nRects = 0;
    q->passes = 1;
    s_c3.rDraws++;
    if (!s_c3.testing) {
        s_c3.draws++;
        blkAdd(&s_blk.draws, 1);
        counted(RD_C3_WHY_NONE, n + 1u, q->ord);
        if (!s_c3.firstSaid) {
            s_c3.firstSaid = true;
            rd__log("comp three: frame %u: %u shadow composites drawn as one draw by %s "
                    "(commands %u to %u, %ux%u texels; reported once)",
                    g_rd.replayCounter, n + 1u, rd__c3_fs_name(k.fs), first, q->ord, hull.w,
                    hull.h);
        }
    } else {
        s_c3.rTaken += n + 1u;
    }
    return RD_C3_WHY_NONE;
}

void rd__c3_flush(Replay *r, void (*flush)(Replay *))
{
    if (s_c3.inFlush) {
        return; /* a held run drawn as it was */
    }
    if (s_c3.justHeld) {
        s_c3.justHeld = false; /* the flush after a hold: the held run's count is 0 */
        promote();
        return;
    }
    if (!s_c3.nHeld && !s_c3.cur.live && !s_c3.next.live) {
        return; /* nothing of a shadow's composites open (off: always) */
    }
    replayRoll(); /* a replay's first flush: nothing of the one before kept */
    ScreenRun *q = &r->run;
    const bool cand = curIs(q);
    /* the candidate's run joined by another command since (joinsRun) */
    const bool joined = !cand && s_c3.cur.live && s_c3.cur.replay == g_rd.replayCounter &&
                        q->count && q->ord == s_c3.cur.ord;
    if (s_c3.nHeld) {
        const uint32_t n = s_c3.nHeld, ord = s_c3.held[0].run.ord;
        const int why = cand && s_c3.pendWhy == RD_C3_WHY_NONE ? combine(r, q)
                        : s_c3.pendWhy                         ? s_c3.pendWhy
                        : joined                               ? RD_C3_WHY_FORM
                                                               : RD_C3_WHY_ALONE;
        if (why == RD_C3_WHY_NONE) {
            s_c3.nHeld = 0;
        } else {
            drawHeld(r, flush);
            counted(why, n + (cand ? 1u : 0u), ord);
        }
    } else if (cand) {
        counted(s_c3.pendWhy ? s_c3.pendWhy : RD_C3_WHY_ALONE, 1, q->ord);
    }
    if (joined) {
        counted(RD_C3_WHY_FORM, 1, q->ord);
    }
    s_c3.pendWhy = RD_C3_WHY_NONE;
    promote();
}

/* ------------------------------------------------------------- counts */

void rd__c3_counts(uint64_t *taken, uint64_t *draws, uint64_t *seen, int *lastWhy)
{
    *taken = s_c3.taken;
    *draws = s_c3.draws;
    *seen = s_c3.seen;
    *lastWhy = s_c3.lastWhy;
}

void rd__c3_replay(uint32_t *taken, uint32_t *draws, uint32_t *seen)
{
    const bool now = s_c3.replay == g_rd.replayCounter;
    *taken = now ? s_c3.rTaken : 0u;
    *draws = now ? s_c3.rDraws : 0u;
    *seen = now ? s_c3.rSeen : 0u;
}

void rd__c3_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t draws = __atomic_exchange_n(&s_blk.draws, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_C3_WHY_COUNT];
    for (int i = 0; i < RD_C3_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[1024] = "";
    size_t at = 0;
    for (int i = 1; i < RD_C3_WHY_COUNT; i++) {
        if (!w[i]) {
            continue;
        }
        const int m = snprintf(why + at, sizeof(why) - at, "%s%llu %s", at ? ", " : " (",
                               (unsigned long long)w[i], kWhy[i]);
        if (m < 0 || (size_t)m >= sizeof(why) - at) {
            break;
        }
        at += (size_t)m;
    }
    fprintf(stderr,
            "window: comp three: %llu shadow composites as %llu one draws of %llu seen, %llu "
            "drawn one by one%s%s\n",
            (unsigned long long)taken, (unsigned long long)draws, (unsigned long long)seen,
            (unsigned long long)(seen - taken), why, at ? ")" : "");
}

/* ----------------------------------------------------------- self-test */

/* The frame (rd_comp_three.h, the self-test): SCENE w x h GS pixels, two
 * bands.  Band 0 (the top half): the destination dst[0] (DECAL, nearest)
 * and three composites of 32x32 levels lv[0][0..2] in 4x4-texel cells, the
 * cells rd_c3_cases' inputs first; band 1: dst[1] and three composites of
 * the game's level sizes from random sources, the game's vertex alpha. */
#define C3_CELL 4u
#define C3_GRID 8u
#define C3_TEX (C3_CELL * C3_GRID)

static uint32_t c3Hash(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x2545F491u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return x;
}

/* the cells' textures: level k (0..2) or the destination (k 3) */
static RdTex c3CellTexture(int k, const char *name)
{
    uint8_t px[C3_TEX * C3_TEX * 4u];
    for (uint32_t y = 0; y < C3_TEX; y++) {
        for (uint32_t x = 0; x < C3_TEX; x++) {
            const uint32_t cell = (y / C3_CELL) * C3_GRID + x / C3_CELL;
            uint8_t *p = &px[(y * C3_TEX + x) * 4u];
            if (cell < RD_C3_CASES) {
                const RdC3Case *c = &rd_c3_cases[cell];
                const uint8_t v = k == 3 ? c->cd : c->cs;
                p[0] = p[1] = p[2] = v;
                p[3] = k == 3 ? 0 : c->a[k];
                continue;
            }
            for (int ch = 0; ch < 3; ch++) {
                p[ch] = (uint8_t)(c3Hash(cell * 4u + (uint32_t)ch, (uint32_t)k + 11u) >> 24);
            }
            const uint32_t a = c3Hash(cell, (uint32_t)k + 5u);
            p[3] = k == 3 ? 0 : (a >> 30) == 0 ? 0 : (uint8_t)((a >> 8) % 129u);
        }
    }
    return rd_create_texture(C3_TEX, C3_TEX, px, RD_TEXA_80_80, name);
}

/* a random source of w x h, its alphas 0 to 0x80, a third of them 0 */
static RdTex c3RandomTexture(uint32_t w, uint32_t h, uint32_t seed, bool holes, const char *name)
{
    uint8_t *px = (uint8_t *)malloc((size_t)w * h * 4u);
    if (!px) {
        return (RdTex){0};
    }
    for (uint32_t i = 0; i < w * h; i++) {
        for (int ch = 0; ch < 4; ch++) {
            px[i * 4u + (uint32_t)ch] = (uint8_t)(c3Hash(i * 4u + (uint32_t)ch, seed) >> 24);
        }
        px[i * 4u + 3u] = !holes                               ? 0
                          : (c3Hash(i, seed + 7u) >> 24) < 85u ? 0
                                                               : px[i * 4u + 3u] % 129u;
    }
    const RdTex t = rd_create_texture(w, h, px, RD_TEXA_80_80, name);
    free(px);
    return t;
}

static bool c3Tex(RdFrame *f, RdTex t, RdTexFn fn, RdFilter filter)
{
    RdCmd *c = rd__st_push(f, 0, RDC_TEXTURE);
    if (c) {
        c->u[0] = t.id;
        c->b[0] = (uint8_t)fn;
        c->b[1] = RD_TCC_RGBA;
    }
    c = c ? rd__st_push(f, 0, RDC_FILTER) : NULL;
    if (c) {
        c->b[0] = (uint8_t)filter;
        c->b[1] = (uint8_t)filter;
    }
    c = c ? rd__st_push(f, 0, RDC_WRAP) : NULL;
    if (c) {
        c->b[0] = RD_WRAP_CLAMP;
        c->b[1] = RD_WRAP_CLAMP;
    }
    return c != NULL;
}

static bool c3Blend(RdFrame *f, int abe)
{
    RdCmd *c = rd__st_push(f, 0, RDC_BLEND);
    if (c) {
        c->b[0] = RD_BLEND_LERP_AS;
        c->b[1] = 0;
        c->b[2] = (uint8_t)abe;
    }
    return c != NULL;
}

/* a sprite over GS rows y0..y1 of the w-wide frame, the source's whole
 * tw x th texels, vertex colour rgba */
static bool c3Sprite(RdFrame *f, uint32_t w, uint32_t h, uint32_t y0, uint32_t y1,
                     const uint8_t rgba[4], uint32_t tw, uint32_t th)
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    const int32_t ox = 2048 - (int32_t)(w / 2u), oy = 2048 - (int32_t)(h / 2u);
    for (int k = 0; k < 2; k++) {
        v[k].x = (ox + (k ? (int32_t)w : 0)) * 16;
        v[k].y = (oy + (int32_t)(k ? y1 : y0)) * 16;
        v[k].s = (float)(k ? tw * 16u : 0u);
        v[k].t = (float)(k ? th * 16u : 0u);
        v[k].q = 1.0f;
        memcpy(v[k].rgba, rgba, 4);
    }
    RdCmd *c = rd__st_push(f, 0, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_SPRITES;
        c->b[1] = RD_SPACE_WORLD; /* shadow.c's sprites */
        c->b[2] = 1;              /* UV in 12.4 texels */
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = 2;
    }
    return c != NULL;
}

static const uint32_t kGameW[3] = {106, 212, 424}, kGameH[3] = {64, 128, 256};

static bool c3Frame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, const RdTex dst[2],
                    const RdTex lv[2][3])
{
    static const uint8_t kGrey[4] = {128, 128, 128, 128}, kGame[4] = {128, 128, 128, 100};
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    const uint32_t mid = h / 2u;
    bool ok = rd__st_target(f, 0, scene, w, h) && rd__st_push1(f, 0, RDC_FBA, 0) &&
              rd__st_push1(f, 0, RDC_PABE, 0) && rd__st_push1(f, 0, RDC_COLCLAMP, 1) &&
              rd__st_push1(f, 0, RDC_SHADE, 0) && rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_OFF) &&
              rd__st_test(f, 0, RD_TEST_Z_ALWAYS) && c3Blend(f, 0);
    ok = ok && c3Tex(f, dst[0], RD_TEXFN_DECAL, RD_FILTER_NEAREST) &&
         c3Sprite(f, w, h, 0, mid, kGrey, C3_TEX, C3_TEX);
    ok = ok && c3Tex(f, dst[1], RD_TEXFN_DECAL, RD_FILTER_NEAREST) &&
         c3Sprite(f, w, h, mid, h, kGrey, 64, 32);
    /* the composites' form (GS TEST: ATE, ATST GREATER, AREF 0, AFAIL KEEP,
     * ZTE, ZTST ALWAYS), three in a row each band */
    ok = ok && c3Blend(f, 1) && rd__st_test(f, 0, 0x3000Du);
    for (int k = 0; k < 3 && ok; k++) {
        ok = c3Tex(f, lv[0][k], RD_TEXFN_MODULATE, RD_FILTER_LINEAR) &&
             c3Sprite(f, w, h, 0, mid, kGrey, C3_TEX, C3_TEX);
    }
    for (int k = 0; k < 3 && ok; k++) {
        ok = c3Tex(f, lv[1][k], RD_TEXFN_MODULATE, RD_FILTER_LINEAR) &&
             c3Sprite(f, w, h, mid, h, kGame, kGameW[k], kGameH[k]);
    }
    return ok;
}

bool rd__c3_selftest(void)
{
    s_c3.test = 0;
    s_c3.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !made() || !wanted() || !deviceOk()) {
        stateNote();
        return true; /* not asked or not offered here: nothing to check */
    }
    s_c3.test = 2;
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    RdTargetRec *t = scene ? rd__target_rec(scene) : NULL;
    if (!t || !t->withDepth || !t->color.id || t->format != RHI_FMT_RGBA8_UNORM || t->w < 64u ||
        t->h < 64u) {
        snprintf(s_c3.words, sizeof(s_c3.words), "not run: no SCENE target to run it on");
        stateNote();
        return false;
    }
    /* the targets still owed their first clear, owed it again after (as
     * rd_comp_spec.c's self-test) */
    static uint32_t owed[RD_MAX_TARGETS];
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        const RdTargetRec *o = &g_rd.targets[i];
        owed[i] = o->live && o->clearPending ? o->color.id : 0u;
    }
    const uint32_t w = t->w, h = t->h;
    const size_t texels = (size_t)t->tw * t->th, size = texels * 4u;
    uint8_t *px[2] = {malloc(size), malloc(size)};
    RdTex dst[2] = {c3CellTexture(3, "rd comp three self-test destination"),
                    c3RandomTexture(64, 32, 3u, false, "rd comp three self-test destination 1")};
    RdTex lv[2][3];
    for (int k = 0; k < 3; k++) {
        lv[0][k] = c3CellTexture(k, "rd comp three self-test cells");
        lv[1][k] = c3RandomTexture(kGameW[k], kGameH[k], 20u + (uint32_t)k, true,
                                   "rd comp three self-test level");
    }
    /* the bias by the device's blend rounding, the native draw's check's
       measure of today's blend (rd_native_round.h): none to nearest, within
       a level or unmeasured; RD_C3_BIAS_DOWN rounding down (rd_comp_three.h) */
    RdBlendRound kind = RD_BLEND_ROUND_NEAREST;
    const bool measured = rd__blend_round_device(&kind);
    s_c3.bias = rd_c3_bias(measured, kind);
    snprintf(s_c3.biasWords, sizeof(s_c3.biasWords), "the blend rounds %s%s: bias %g levels",
             measured ? rd__blend_round_name(kind) : "unmeasured",
             measured ? " by the native draw's measure" : "", (double)s_c3.bias);
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    uint32_t took[2] = {0, 0}, drew[2] = {0, 0};
    const char *err = NULL;
    bool texOk = dst[0].id && dst[1].id;
    for (int k = 0; k < 3; k++) {
        texOk = texOk && lv[0][k].id && lv[1][k].id;
    }
    if (!px[0] || !px[1]) {
        err = "no memory for its readbacks";
    } else if (!texOk) {
        err = "no memory for its textures";
    }
    for (int arm = 0; arm < 2 && !err; arm++) {
        static RdFrame f;
        memset(&f, 0, sizeof(f));
        if (!c3Frame(&f, scene, w, h, dst, (const RdTex(*)[3])lv)) {
            err = "could not build its frame";
            rd__frame_free(&f);
            break;
        }
        uint32_t rw = 0, rh = 0;
        t->clearPending = 1; /* each replay from SCENE's clear */
        s_c3.testing = true;
        s_c3.testArm = arm;
        s_c3.sabotage = arm == 1 && s_c3.env == 2;
        const bool done = rd__replay_frame(&f, 0, false);
        s_c3.testing = false;
        s_c3.sabotage = false;
        took[arm] = s_c3.replay == g_rd.replayCounter ? s_c3.rTaken : 0u;
        drew[arm] = s_c3.replay == g_rd.replayCounter ? s_c3.rDraws : 0u;
        rd__frame_free(&f);
        if (!done || !rd__read_target(rd_target(RD_TARGET_SCENE), px[arm], size, &rw, &rh) ||
            (size_t)rw * rh != texels) {
            err = "replay or readback error";
        }
    }
    s_c3.testing = false;
    s_c3.nHeld = 0;
    s_c3.cur.live = s_c3.next.live = false;
    s_c3.replay = 0;
    g_rd.msaaBlocked = wasBlocked;
    t->clearPending = 1;
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *o = &g_rd.targets[i];
        if (owed[i] && o->live && o->color.id == owed[i]) {
            o->clearPending = 1;
        }
    }
    for (int i = 0; i < 2; i++) {
        if (dst[i].id) {
            rd_destroy_texture(dst[i]);
        }
        for (int k = 0; k < 3; k++) {
            if (lv[i][k].id) {
                rd_destroy_texture(lv[i][k]);
            }
        }
    }
    int worst = 0;
    size_t at = 0, over1 = 0, over2 = 0, drawn[2] = {0, 0};
    if (!err) {
        for (size_t i = 0; i < texels; i++) {
            const uint8_t *p0 = &px[0][i * 4u], *p1 = &px[1][i * 4u];
            drawn[0] += (p0[0] | p0[1] | p0[2] | p0[3]) != 0;
            drawn[1] += (p1[0] | p1[1] | p1[2] | p1[3]) != 0;
            int d = 0;
            for (int ch = 0; ch < 4; ch++) {
                const int v =
                    abs((int)px[0][i * 4u + (size_t)ch] - (int)px[1][i * 4u + (size_t)ch]);
                d = v > d ? v : d;
            }
            over1 += d > 1;
            over2 += d > RD_C3_LEVELS;
            if (d > worst) {
                worst = d;
                at = i;
            }
        }
    }
    const bool tookAll = !err && took[1] == 6u && drew[1] == 2u && drew[0] == 0u;
    if (err) {
        snprintf(s_c3.words, sizeof(s_c3.words), "not run: %s", err);
    } else if (!drawn[0] || !drawn[1]) {
        /* a SCENE never drawn reads back the same on both arms: no proof */
        snprintf(s_c3.words, sizeof(s_c3.words),
                 "not run: SCENE read back all zero (%zu of %zu texels drawn one by one, %zu as "
                 "one draw)",
                 drawn[0], texels, drawn[1]);
    } else if (!tookAll) {
        snprintf(s_c3.words, sizeof(s_c3.words),
                 "not run: the composites not taken as asked, %u of 6 as %u of 2 draws, %u "
                 "draws in the replay one by one",
                 took[1], drew[1], drew[0]);
    } else if (worst > RD_C3_LEVELS) {
        const uint8_t *a = &px[1][at * 4u], *b = &px[0][at * 4u];
        snprintf(s_c3.words, sizeof(s_c3.words),
                 "failed: %d levels at (%zu,%zu), %02X%02X%02X%02X for %02X%02X%02X%02X, %zu "
                 "texels over %d of %zu (%s)%s",
                 worst, at % t->tw, at / t->tw, a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3],
                 over2, RD_C3_LEVELS, texels, s_c3.biasWords,
                 s_c3.env == 2 ? " (ICO_RD_COMP_THREE=sabotage)" : "");
    } else {
        s_c3.test = 1;
        snprintf(s_c3.words, sizeof(s_c3.words),
                 "passed: SCENE within %d levels at %zu texels of %ux%u, %zu over 1 level, 6 "
                 "composites as 2 draws (%s)",
                 worst, texels, t->tw, t->th, over1, s_c3.biasWords);
    }
    rd__log("comp three: self-test %s%s", s_c3.words,
            s_c3.test == 1 ? "" : ": the shadow composites drawn one by one for the run");
    free(px[0]);
    free(px[1]);
    s_c3.replay = 0;
    stateNote();
    return s_c3.test == 1;
}
