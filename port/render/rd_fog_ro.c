/* rd_fog_ro.c: the fog sampling SCENE's depth in place inside SCENE's pass,
 * that pass's depth bound read-only (rd_fog_ro.h). */
#include "rd_fog_ro.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fog_early.h"
#include "rd_replay.h"
#include "rd_tail_depth.h" /* list 11's read-only pass (form B) */

static const char *const kWhy[RD_FRO_WHY_COUNT] = {
    [RD_FRO_OK] = "read in place",
    [RD_FRO_CAP] = "the device has no read-only depth sampled by its own pass",
    [RD_FRO_OFF] = "off",
    [RD_FRO_PATH] = ("the fog's depth not read in place (its path, forced copies or a depth "
                     "not sampleable)"),
    [RD_FRO_DEPTH] = "a draw after the fog writes SCENE's depth in the pass",
    [RD_FRO_STENCIL] = "a stencil write (DATE, PRIM.AA1 or a shadow command) in the pass",
    [RD_FRO_OTHER] = ("a clear of SCENE, a copy, an exact blend or a command the plan does not "
                      "know after the fog"),
    [RD_FRO_OPS] = "the pass's stencil load a shadow reset's clear",
    [RD_FRO_MET] = "the read-only pass ended before the fog",
};

const char *rd__fog_ro_why_text(int why)
{
    return why >= 0 && why < RD_FRO_WHY_COUNT ? kWhy[why] : "?";
}

/* ------------------------------------------------------------ the plan */

void rd__fog_ro_scan_reset(RdFogRoScan *s, uint32_t scene)
{
    memset(s, 0, sizeof(*s));
    s->scene = scene;
    s->whyList = -1;
}

static void refuse(RdFogRoScan *s, int why, uint32_t ord, int list)
{
    if (s->why == RD_FRO_OK) {
        s->why = why;
        s->whyOrd = ord;
        s->whyList = list;
    }
}

/* a draw's stencil write on SCENE's depth: DATE's bit (its set-up and
 * the AA1 pairs under it) or PRIM.AA1's pairs */
static bool stencilDraw(const RdFogRoScan *s, const RdStateBlock *st)
{
    return st->depth == s->scene && (st->ds.test.date != RD_DATE_OFF || st->aa1 != 0);
}

void rd__fog_ro_scan_step(RdFogRoScan *s, const RdCmd *c, const RdStateBlock *st, bool state,
                          uint32_t ord, int list)
{
    /* the point upscale is an action the walk counts with the state
     * (rd__cmd_is_state): a copy between targets here */
    if ((state && c->type != RDC_UPSCALE_POINT) || s->scene == 0 || s->closed ||
        s->why != RD_FRO_OK) {
        return;
    }
    const bool draw = c->type == RDC_SCREEN || c->type == RDC_MESH || c->type == RDC_SKINNED ||
                      c->type == RDC_GRID || c->type == RDC_PARTICLES || c->type == RDC_POST_STUB;
    if (!s->fog) {
        /* before the fog: only where the stencil is written (the depth's
         * last write is fog early's scan's) */
        if (c->type == RDC_POST_STUB && c->b[0] == RD_POST_FOG) {
            s->fog = true;
            s->fogOrd = ord;
        } else if (c->type == RDC_SHADOW_RESET || c->type == RDC_SHADOW_STRIP ||
                   c->type == RDC_SHADOW_RESOLVE || (draw && stencilDraw(s, st))) {
            s->lastStencil = ord + 1u;
        }
        return;
    }
    switch (c->type) {
    case RDC_NOP:          /* a culled draw, a held glow's colour repeat */
    case RDC_OVERLAY_TEXT: /* collected by the present */
    case RDC_WORLD_PRIMS:  /* not replayed */
        return;
    case RDC_SHADOW_RESET:
    case RDC_SHADOW_STRIP:
    case RDC_SHADOW_RESOLVE:
        refuse(s, RD_FRO_STENCIL, ord, list);
        return;
    case RDC_CLEAR:
        if (c->u[0] == s->scene) {
            refuse(s, RD_FRO_OTHER, ord, list); /* SCENE's clear: pending or a pass of its own */
        }
        return; /* another target's clear: pending, its own pass or its next pass's load */
    default:
        break;
    }
    if (!draw) {
        refuse(s, RD_FRO_OTHER, ord, list); /* a copy, an exact blend, anything unknown */
        return;
    }
    if (st->color != s->scene || st->depth != s->scene) {
        /* another colour target, or SCENE's colour without its depth: the
         * pass on SCENE's colour and depth ends there */
        s->closed = true;
        return;
    }
    if (st->ds.zwrite == RD_ZWRITE_ON) {
        refuse(s, RD_FRO_DEPTH, ord, list);
    } else if (stencilDraw(s, st)) {
        refuse(s, RD_FRO_STENCIL, ord, list);
    }
}

int rd__fog_ro_scan_verdict(const RdFogRoScan *s, uint32_t ord)
{
    if (s->scene == 0 || !s->fog) {
        return RD_FRO_OTHER;
    }
    if (s->lastStencil && ord < s->lastStencil) {
        return RD_FRO_STENCIL; /* a stencil write at or after the pass's begin */
    }
    return s->why;
}

/* ------------------------------------------------------------ the state */

static struct {
    int env;   /* -2 not read */
    int force; /* -1 none */
    int test;  /* -1 not run, 0 failed, 1 passed, 2 not applicable */
    char words[200];
    bool inSelftest;
    RdFogRoScan scan;
    uint32_t scanReplay;
    /* the source fog early's take gave (held), and whether it is the depth */
    RdFogSource src;
    bool srcRo;
    uint32_t srcReplay;
    /* the pass to begin read-only: its depth's target, the replay, the form */
    uint32_t pendDid, pendReplay;
    int pendForm;
    /* the read-only pass begun: the walk, its serial, the replay */
    const struct Replay *r;
    uint32_t serial, openReplay;
    bool broken; /* a pass made read-only that did not load its depth: off for the run */
    /* this replay's */
    uint32_t rReplay, rHeld, rHere, rKept;
    int rWhy;
    bool saidHeld, saidHere;
    uint32_t metSeen;
} s_ro = {.env = -2, .force = -1, .test = -1};

/* the 10 s block's */
static struct {
    uint64_t held, here, met;
    uint64_t why[RD_FRO_WHY_COUNT];
} s_blk;

int rd__fog_ro_env(void)
{
    if (s_ro.env == -2) {
        const char *e = getenv("ICO_RD_FOG_RO");
        s_ro.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_ro.env < 0) {
            rd__log("fog in place: ICO_RD_FOG_RO=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_ro.env;
}

static bool capable(void)
{
    return g_rd.hasDevice && rhi_limits()->depthSampledReadOnly;
}

bool rd__fog_ro_on(void)
{
    if (s_ro.broken || !capable() || !rd__fog_early_on()) {
        return false;
    }
    if (s_ro.force >= 0) {
        return s_ro.force == 1;
    }
    return rd__fog_ro_env() != 0 && s_ro.test == 1;
}

void rd__fog_ro_force(int v)
{
    s_ro.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__fog_ro_test_state(const char **words)
{
    if (words) {
        *words = s_ro.words[0] ? s_ro.words : "not run";
    }
    return s_ro.test;
}

void rd__fog_ro_scan_begin(uint32_t scene)
{
    rd__fog_ro_scan_reset(&s_ro.scan, scene);
    s_ro.scanReplay = g_rd.replayCounter;
}

void rd__fog_ro_scan_cmd(const RdCmd *c, const RdStateBlock *st, bool state, uint32_t ord, int list)
{
    rd__fog_ro_scan_step(&s_ro.scan, c, st, state, ord, list);
}

/* ------------------------------------------------------------ the walk */

static void counted(int form, int why)
{
    if (s_ro.rReplay != g_rd.replayCounter) {
        s_ro.rReplay = g_rd.replayCounter;
        s_ro.rHeld = s_ro.rHere = s_ro.rKept = 0;
        s_ro.rWhy = RD_FRO_OK;
    }
    if (form == RD_FRO_HELD) {
        s_ro.rHeld++;
    } else if (form == RD_FRO_HERE) {
        s_ro.rHere++;
    } else {
        s_ro.rKept++;
        s_ro.rWhy = why;
    }
    if (s_ro.inSelftest) {
        return;
    }
    if (form == RD_FRO_HELD) {
        __atomic_add_fetch(&s_blk.held, 1, __ATOMIC_RELAXED);
    } else if (form == RD_FRO_HERE) {
        __atomic_add_fetch(&s_blk.here, 1, __ATOMIC_RELAXED);
    } else if (why > RD_FRO_OK && why < RD_FRO_WHY_COUNT) {
        __atomic_add_fetch(&s_blk.why[why], 1, __ATOMIC_RELAXED);
    }
}

/* the plan's verdict and the switches for a read-only pass on d begun at
 * the walk's command */
static int whyNot(const RdTargetRec *d)
{
    if (!capable()) {
        return RD_FRO_CAP;
    }
    if (!rd__fog_ro_on()) {
        return RD_FRO_OFF;
    }
    if (g_rd.fogPath != RD_FOG_INPLACE || g_rd.depthCopy || !d || !d->depthSampled ||
        !d->depth.id || g_rd.dstMode != RD_BLEND_EXACT_OFF || rd__uber_on()) {
        return RD_FRO_PATH;
    }
    if (s_ro.scanReplay != g_rd.replayCounter) {
        return RD_FRO_OTHER;
    }
    return rd__fog_ro_scan_verdict(&s_ro.scan, g_rdStoreOrd);
}

void rd__fog_early_take(struct Replay *r, RdTargetRec *d, uint32_t did, RhiLoadOp depthLoad,
                        RhiLoadOp stencilLoad)
{
    if (!rd__fog_early_due(did, depthLoad == RHI_LOAD_LOAD)) {
        return;
    }
    s_ro.srcRo = false;
    s_ro.srcReplay = g_rd.replayCounter;
    int why = whyNot(d);
    if (why == RD_FRO_OK && stencilLoad == RHI_LOAD_CLEAR) {
        why = RD_FRO_OPS;
    }
    if (why == RD_FRO_OK) {
        /* the pass about to begin read-only (rd__fog_ro_pass), the fog's
         * source SCENE's depth itself, in RHI_STATE_DEPTH_READ from the
         * pass's begin (rd__fog_ro_depth_state) */
        memset(&s_ro.src, 0, sizeof(s_ro.src));
        s_ro.src.tex = d->depth;
        s_ro.src.state = &d->depthState;
        s_ro.src.aspect = RHI_ASPECT_DEPTH;
        s_ro.src.sabotaged = (uint8_t)(s_ro.inSelftest && rd__fog_ro_env() == 2);
        s_ro.srcRo = true;
        s_ro.pendDid = did;
        s_ro.pendReplay = g_rd.replayCounter;
        s_ro.pendForm = RD_FRO_HELD;
        s_ro.r = r;
        rd__fog_early_taken(true);
        return;
    }
    if (why != RD_FRO_CAP && why != RD_FRO_OFF) {
        counted(0, why); /* a fog fog early holds by its copy here */
    }
    /* the copy (as fog early took it before the read in place) */
    RhiCommandList cl = rd__replay_cl();
    RdDepthCopy *copy = rd__replay_fog_depth();
    bool ok = false;
    if (rd__fog_early_held_path_ok(d, d)) { /* a piece of its own, not the DATE snapshot's */
        rd__perf_pass(cl, RD_PERF_PASS_FOG_COPY, did, d->tw, d->th, RD_PERF_POST_FOG);
    }
    if (rd__fog_early_path_ok(d, d)) {
        /* the copy path: the fog's own source, as doFog would take it */
        ok = rd__fog_source(cl, d, copy, &s_ro.src) && !s_ro.src.buffer;
    } else if (rd__fog_early_held_path_ok(d, d)) {
        /* the in-place read (rd_fog_one.h, the tile-based order): a copy all
         * the same, so the depth stays bound in the open pass */
        memset(&s_ro.src, 0, sizeof(s_ro.src));
        s_ro.src.tex = rd__depth_copy_take(cl, d, copy, "rd fog depth");
        s_ro.src.state = &copy->state;
        s_ro.src.aspect = RHI_ASPECT_DEPTH;
        ok = s_ro.src.tex.id != 0;
    }
    rd__fog_early_taken(ok);
}

const RdFogSource *rd__fog_early_src(void)
{
    return &s_ro.src;
}

static bool roOpen(void)
{
    return s_ro.r && s_ro.openReplay == g_rd.replayCounter && s_ro.r->passOpen &&
           s_ro.r->passSerial == s_ro.serial;
}

bool rd__fog_ro_held_ok(void)
{
    if (s_ro.srcReplay != g_rd.replayCounter || !s_ro.srcRo) {
        return true; /* a copy, or none taken: fog early's own test */
    }
    if (roOpen()) {
        counted(RD_FRO_HELD, RD_FRO_OK);
        if (!s_ro.saidHeld && !s_ro.inSelftest) {
            s_ro.saidHeld = true;
            rd__log("fog in place: the fog read SCENE's depth in its read-only pass (held, "
                    "command %u, the pass begun at fog early's copy point: no depth copy, no "
                    "depth store; reported once)",
                    (unsigned)g_rdStoreOrd);
        }
        return true;
    }
    counted(0, RD_FRO_MET);
    return false;
}

bool rd__fog_ro_here(const RdTargetRec *tz, const RdTargetRec *tc, uint32_t zid)
{
    if (tz != tc || !tz) {
        return false;
    }
    const int why = whyNot(tz);
    if (why != RD_FRO_OK) {
        if (why != RD_FRO_CAP && why != RD_FRO_OFF) {
            counted(0, why);
        }
        return false;
    }
    /* doFog ends the open pass (recording any pending clear and shadow
     * reset), reads the depth in place (rd__fog_source: RHI_STATE_DEPTH_READ)
     * and begins the fog's pass with the depth bound: that pass read-only */
    s_ro.pendDid = zid;
    s_ro.pendReplay = g_rd.replayCounter;
    s_ro.pendForm = RD_FRO_HERE;
    s_ro.srcRo = false;
    counted(RD_FRO_HERE, RD_FRO_OK);
    if (!s_ro.saidHere && !s_ro.inSelftest) {
        s_ro.saidHere = true;
        rd__log("fog in place: the fog read SCENE's depth in its read-only pass (here, command "
                "%u, %ux%u: the fog's own pass and the depth's store not drawn; reported once)",
                (unsigned)g_rdStoreOrd, tz->tw, tz->th);
    }
    return true;
}

static bool pending(uint32_t did)
{
    return s_ro.pendReplay == g_rd.replayCounter && s_ro.pendDid != 0 && s_ro.pendDid == did;
}

RhiState rd__fog_ro_depth_state(uint32_t did)
{
    /* and list 11's read-only pass (rd_tail_depth.c form B) */
    return pending(did) || rd__tail_depth_ro_pending(did) ? RHI_STATE_DEPTH_READ
                                                          : RHI_STATE_DEPTH_WRITE;
}

void rd__fog_ro_pass(struct Replay *r, uint32_t did, RhiRenderPassDesc *p)
{
    rd__tail_depth_ro_pass(r, did, p); /* list 11's read-only pass (rd_tail_depth.c form B) */
    if (!pending(did) || !p->depth.texture.id) {
        return;
    }
    s_ro.pendDid = 0;
    if (p->depth.depthLoad != RHI_LOAD_LOAD || p->depth.stencilLoad == RHI_LOAD_CLEAR) {
        /* not reached by construction (the take and doFog see the loads
         * first): loaded all the same, so the pass stays read-only, and off
         * for the run */
        s_ro.broken = true;
        rd__log("fog in place: the read-only pass's depth load %d, stencil load %d (a path this "
                "file does not know): loaded instead; off for the run",
                (int)p->depth.depthLoad, (int)p->depth.stencilLoad);
    }
    /* both aspects loaded (a CLEAR or DONT_CARE load is a write: rhi.h
     * readOnlyDepth), neither stored (the backend's NONE) */
    p->depth.readOnlyDepth = true;
    p->depth.readable = false;
    p->depth.depthLoad = RHI_LOAD_LOAD;
    p->depth.stencilLoad = RHI_LOAD_LOAD;
    p->depth.store = RHI_STORE_DONT_CARE;
    p->depth.stencilStore = RHI_STORE_DONT_CARE;
    s_ro.r = r;
    s_ro.serial = r->passSerial + 1u; /* beginPass counts the pass after this */
    s_ro.openReplay = g_rd.replayCounter;
}

bool rd__fog_ro_breaks(const struct Replay *r, const struct DrawSetup *ds)
{
    if (rd__tail_depth_ro_breaks(r, ds)) {
        return true; /* list 11's read-only pass met a draw that writes (rd_tail_depth.c) */
    }
    if (r != s_ro.r || !roOpen() || r->passDepth != ds->tdId) {
        return false;
    }
    if (s_ro.scanReplay == g_rd.replayCounter && s_ro.scan.fog &&
        g_rdStoreOrd == s_ro.scan.fogOrd) {
        return false; /* the fog itself: its keys test ALWAYS, write nothing (rd_fog_early.c) */
    }
    const bool writes = (ds->tdId && r->st.ds.zwrite == RD_ZWRITE_ON) || ds->dateStencil ||
                        ds->shadowTile || ds->snapTile || r->st.aa1;
    if (!writes) {
        return false;
    }
    s_ro.openReplay = 0; /* the pass ends: bindDrawEx begins this draw's own */
    s_ro.metSeen++;
    if (!s_ro.inSelftest) {
        __atomic_add_fetch(&s_blk.met, 1, __ATOMIC_RELAXED);
    }
    if (s_ro.metSeen <= 8u || s_ro.metSeen % 100u == 0u) {
        rd__log("fog in place: a draw that may write SCENE's depth or stencil met the read-only "
                "pass at command %u (list %d): the pass ended there (%u so far)",
                (unsigned)g_rdStoreOrd, rd__replay_list(), s_ro.metSeen);
    }
    return true;
}

/* ------------------------------------------------------------ the lines */

void rd__fog_ro_replay(uint32_t *held, uint32_t *here, uint32_t *kept, int *why)
{
    const bool now = s_ro.rReplay == g_rd.replayCounter;
    *held = now ? s_ro.rHeld : 0u;
    *here = now ? s_ro.rHere : 0u;
    *kept = now ? s_ro.rKept : 0u;
    *why = now ? s_ro.rWhy : RD_FRO_OK;
}

int rd__fog_ro_line_text(char *buf, size_t n, uint64_t held, uint64_t here, uint64_t met,
                         const uint64_t why[RD_FRO_WHY_COUNT])
{
    char whyText[600] = "";
    size_t at = 0;
    uint64_t kept = 0;
    for (int i = 1; i < RD_FRO_WHY_COUNT; i++) {
        if (!why[i]) {
            continue;
        }
        kept += why[i];
        const int m = snprintf(whyText + at, sizeof(whyText) - at, "%s%llu %s", at ? ", " : " (",
                               (unsigned long long)why[i], kWhy[i]);
        if (m < 0 || (size_t)m >= sizeof(whyText) - at) {
            break;
        }
        at += (size_t)m;
    }
    return snprintf(buf, n,
                    "window: fog in place: %llu held, %llu here (%llu depth copies and %llu depth "
                    "stores not made, %llu fog passes not drawn), %llu by today's path%s%s; %llu "
                    "read-only passes ended by a write",
                    (unsigned long long)held, (unsigned long long)here, (unsigned long long)held,
                    (unsigned long long)(held + here), (unsigned long long)here,
                    (unsigned long long)kept, whyText, at ? ")" : "", (unsigned long long)met);
}

void rd__fog_ro_line(void)
{
    const uint64_t held = __atomic_exchange_n(&s_blk.held, 0, __ATOMIC_RELAXED);
    const uint64_t here = __atomic_exchange_n(&s_blk.here, 0, __ATOMIC_RELAXED);
    const uint64_t met = __atomic_exchange_n(&s_blk.met, 0, __ATOMIC_RELAXED);
    uint64_t why[RD_FRO_WHY_COUNT];
    uint64_t kept = 0;
    for (int i = 0; i < RD_FRO_WHY_COUNT; i++) {
        why[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
        kept += i ? why[i] : 0u;
    }
    if (held + here + kept + met == 0) {
        return;
    }
    char line[1024];
    (void)rd__fog_ro_line_text(line, sizeof(line), held, here, met, why);
    fprintf(stderr, "%s\n", line);
}

/* ------------------------------------------------------------ the self-test
 * Fog early's frame (rd_fog_early.c feBuildFrame: list 4's pass on SCENE's
 * depth begun after the depth's last write, the fog, list 5's sprite in the
 * same pass) replayed once more with the fog read in place forced on: list
 * 4's pass begun read-only, the fog sampling SCENE's depth in it.  SCENE's
 * colour read at the grid must be the frame with fog early off byte for
 * byte, and the fog must have read in place (held, once).  Under
 * ICO_RD_FOG_RO=sabotage the read-only arm's fog reads zeros (fog_lut.hlsl's
 * sabotage word): it must refuse. */
void rd__fog_ro_selftest(const RdFrame *f, RdTargetRec *t, const uint8_t *px0, uint32_t samples,
                         RdFogRoRun run)
{
    const int env = rd__fog_ro_env();
    if (!capable()) {
        s_ro.test = 2;
        snprintf(s_ro.words, sizeof(s_ro.words),
                 "not applicable: the device has no read-only depth sampled by its own pass");
        rd__log("fog in place: not applicable here (%s): the fog's depth copied as before",
                s_ro.words);
        return;
    }
    if (env == 0) {
        s_ro.test = -1;
        snprintf(s_ro.words, sizeof(s_ro.words), "not run: ICO_RD_FOG_RO=0");
        rd__log("fog in place: off (ICO_RD_FOG_RO=0): the fog's depth copied as before");
        return;
    }
    if (g_rd.fogPath != RD_FOG_INPLACE || g_rd.depthCopy || !t->depthSampled) {
        s_ro.test = 2;
        snprintf(s_ro.words, sizeof(s_ro.words),
                 "not applicable: the fog does not read the depth in place here");
        rd__log("fog in place: not applicable here (%s)", s_ro.words);
        return;
    }
    uint8_t *px = malloc((size_t)samples * 4u);
    if (!px) {
        s_ro.test = 0;
        snprintf(s_ro.words, sizeof(s_ro.words), "not run: no memory");
        rd__log("fog in place: off for the run (self-test not run: no memory)");
        return;
    }
    s_ro.force = 1;
    s_ro.inSelftest = true;
    uint32_t held = 0, here = 0, roHeld = 0, roHere = 0, roKept = 0;
    int roWhy = RD_FRO_OK;
    const bool ran = run(f, t, px, &held, &here);
    rd__fog_ro_replay(&roHeld, &roHere, &roKept, &roWhy);
    s_ro.inSelftest = false;
    s_ro.force = -1;
    int first = -1, differ = 0;
    for (uint32_t k = 0; ran && k < samples; k++) {
        if (memcmp(px0 + k * 4, px + k * 4, 4) != 0) {
            differ++;
            first = first < 0 ? (int)k : first;
        }
    }
    const bool drawn = held == 1u && roHeld == 1u && roKept == 0u;
    if (ran && differ == 0 && drawn) {
        s_ro.test = 1;
        snprintf(s_ro.words, sizeof(s_ro.words),
                 "passed: SCENE the same at %u texels of %ux%u, the fog reading SCENE's depth in "
                 "its read-only pass",
                 samples, t->tw, t->th);
        rd__log("fog in place: on (self-test passed: SCENE the same at %u texels of %ux%u both "
                "ways, the fog reading SCENE's depth in list 4's read-only pass; %s)",
                samples, t->tw, t->th,
                env == 1 ? "ICO_RD_FOG_RO=1" : "the build's default, behind the self-test");
    } else {
        s_ro.test = 0;
        if (!ran) {
            snprintf(s_ro.words, sizeof(s_ro.words), "not run: a replay or the readback failed");
        } else if (differ) {
            const uint8_t *a = px0 + first * 4, *b = px + first * 4;
            snprintf(s_ro.words, sizeof(s_ro.words),
                     "failed at texel %d of %u (%d differ): %02X%02X%02X%02X for %02X%02X%02X%02X",
                     first, samples, differ, b[0], b[1], b[2], b[3], a[0], a[1], a[2], a[3]);
        } else {
            snprintf(s_ro.words, sizeof(s_ro.words),
                     "failed: the fog not read in place (held %u, in place %u, kept %u: %s)", held,
                     roHeld, roKept, kWhy[roWhy >= 0 && roWhy < RD_FRO_WHY_COUNT ? roWhy : 0]);
        }
        rd__log("fog in place: off for the run (self-test %s%s): the fog's depth copied as before",
                s_ro.words, env == 2 ? "; ICO_RD_FOG_RO=sabotage" : "");
    }
    free(px);
}
