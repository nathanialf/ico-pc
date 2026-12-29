/* rd_fog_early.c: the fog drawn inside SCENE's open pass from a copy of the
 * depth taken where SCENE's pass is ended anyway (rd_fog_early.h). */
#include "rd_fog_early.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_device_rows.h"
#include "rd_fog_ro.h" /* the fog reading SCENE's depth in place */

static const char *const kWhy[RD_FE_WHY_COUNT] = {
    [RD_FE_WHY_DRAWN] = "drawn in the pass",
    [RD_FE_WHY_OFF] = "off",
    [RD_FE_WHY_PATH] = "the fog reads the depth in place, by the local read or through a buffer",
    [RD_FE_WHY_MSAA] = "the MSAA epoch",
    [RD_FE_WHY_EXACT] = "the exact blend or GS state as shader data",
    [RD_FE_WHY_TARGET] = "the fog's colour and depth not one target",
};

const char *rd__fog_early_why_text(int why)
{
    return why >= 0 && why < RD_FE_WHY_COUNT ? kWhy[why] : "?";
}

/* ------------------------------------------------------------ the scan */

void rd__fog_early_scan_reset(RdFogEarlyScan *s, uint32_t scene)
{
    memset(s, 0, sizeof(*s));
    s->scene = scene;
    s->lastWrite = RD_FE_ORD_NONE;
    s->lastList = -1;
    s->fogOrd = RD_FE_ORD_NONE;
}

static void wrote(RdFogEarlyScan *s, uint32_t ord, int list)
{
    s->lastWrite = ord;
    s->lastList = list;
}

void rd__fog_early_scan_step(RdFogEarlyScan *s, const RdCmd *c, const RdStateBlock *st, bool state,
                             uint32_t ord, int list, uint32_t viewTarget)
{
    if (s->done || state || s->scene == 0) {
        return;
    }
    /* a draw with SCENE's depth bound and its write on writes it */
    const bool zw = st->depth == s->scene && st->ds.zwrite == RD_ZWRITE_ON;
    switch (c->type) {
    case RDC_NOP:          /* a culled draw, a held glow's colour repeat */
    case RDC_OVERLAY_TEXT: /* collected by the present */
    case RDC_WORLD_PRIMS:  /* not replayed */
    case RDC_SHADOW_RESET: /* the stencil alone: the fog reads the depth */
    case RDC_SHADOW_STRIP:
    case RDC_SHADOW_RESOLVE:
        break;
    case RDC_SCREEN:
    case RDC_MESH:
    case RDC_SKINNED:
    case RDC_GRID:
    case RDC_PARTICLES:
        if (zw) {
            wrote(s, ord, list);
        }
        break;
    case RDC_CLEAR:
        if (c->b[4] && c->u[0] == s->scene) {
            wrote(s, ord, list); /* the depth cleared */
        }
        break;
    case RDC_POST_STUB:
        if (c->b[0] == RD_POST_FOG) {
            const uint32_t zid = viewTarget ? viewTarget : st->depth;
            s->done = true;
            s->fogOrd = ord;
            s->ok = zid == s->scene && st->color == s->scene;
            break;
        }
        if (zw) {
            wrote(s, ord, list); /* a post sprite on SCENE's depth with its write on */
        }
        break;
    default:
        /* a copy, an exact blend, an upscale point, anything unknown: taken
         * as a write (the copy then waits for a later pass, or the fog) */
        wrote(s, ord, list);
        break;
    }
}

bool rd__fog_early_scan_due(const RdFogEarlyScan *s, uint32_t did, uint32_t ord, int list)
{
    return s->done && s->ok && s->fogOrd != RD_FE_ORD_NONE && did == s->scene && ord <= s->fogOrd &&
           (s->lastWrite == RD_FE_ORD_NONE || ord > s->lastWrite) && list > s->lastList;
}

/* ------------------------------------------------------------ the state */

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read, else 0/1 */
    int force; /* -1 none, else the bench's or the self-test's 0/1 */
    int test;  /* -1 not run, 0 failed, 1 passed, 2 not applicable */
    char words[160];
    long lost;        /* ICO_LOSS_ROW */
    bool said;        /* the mode's line */
    bool sabotageNow; /* the self-test's sabotaged arm: the copy at the first pass */
    bool inSelftest;
    /* this replay's scan and copy */
    RdFogEarlyScan scan;
    uint32_t scanReplay;
    uint32_t takenReplay; /* the replay whose copy was taken at a pass's begin */
    bool firstHeldSaid, firstHereSaid;
    /* this replay's counts */
    uint32_t rReplay, rHeld, rHere, rKept;
    int rWhy;
    /* the run's */
    uint64_t held, here, kept;
} s_fe = {.env = -2, .asked = -1, .force = -1, .test = -1};

/* the 10 s block's (the line's thread reads them) */
static struct {
    uint64_t held, here, kept;
    uint64_t why[RD_FE_WHY_COUNT];
    uint32_t w, h;
} s_blk;

int rd__fog_early_env(void)
{
    if (s_fe.env == -2) {
        const char *e = getenv("ICO_RD_FOG_EARLY");
        s_fe.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_fe.env < 0) {
            rd__log("fog early: ICO_RD_FOG_EARLY=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_fe.env;
}

bool rd__fog_early_asked(void)
{
    if (s_fe.asked < 0) {
        const int e = rd__fog_early_env();
        const bool row = e < 0 && rd__device_value(RHI_DC_FOG_EARLY) != 0;
        /* held back by the device table (FOG_EARLY_OFF, the row mali), over
           the build's default; a test word still decides */
        const bool held = e < 0 && !row && rd__device_value(RHI_DC_FOG_EARLY_OFF) != 0;
        const bool rc = e < 0 && !row && !held && RD_FOG_EARLY_DEFAULT;
        s_fe.asked = e >= 1 || row || rc ? 1 : 0;
        const char *lr = getenv("ICO_LOSS_ROW");
        s_fe.lost = lr != NULL ? strtol(lr, NULL, 10) : 0;
        if (s_fe.lost > 0 && s_fe.asked && e < 0) {
            s_fe.asked = 0;
        }
        if (!s_fe.said) {
            s_fe.said = true;
            rd__log("fog early: %s (%s): the fog drawn inside SCENE's open pass from a copy of the "
                    "depth taken where SCENE's pass is ended anyway, or with the depth bound after "
                    "its copy so the draws after it stay in its pass",
                    s_fe.asked ? "asked, held until its start-up self-test passes" : "off",
                    e == 0          ? "ICO_RD_FOG_EARLY=0"
                    : e >= 1        ? (e == 2 ? "ICO_RD_FOG_EARLY=sabotage" : "ICO_RD_FOG_EARLY=1")
                    : s_fe.lost > 0 ? "the loss ladder: a start after a lost one"
                    : row           ? "the device table's FOG_EARLY"
                    : held          ? ("the device table's FOG_EARLY_OFF, row mali: held back on "
                                       "this device, the fog's depth read in place with it")
                    : rc            ? "the build's default, on in a release"
                                    : "the build's default");
        }
    }
    return s_fe.asked != 0;
}

bool rd__fog_early_on(void)
{
    if (s_fe.force >= 0) {
        return s_fe.force == 1;
    }
    return rd__fog_early_asked() && s_fe.test == 1;
}

void rd__fog_early_force(int v)
{
    s_fe.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__fog_early_test_state(const char **words)
{
    if (words) {
        *words = s_fe.words[0] ? s_fe.words : "not run";
    }
    return s_fe.test;
}

/* ------------------------------------------------------------ the walk */

void rd__fog_early_scan_begin(const RdFrame *f)
{
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    rd__fog_early_scan_reset(&s_fe.scan, g_rdWin.first ? 0u : scene); /* a pass window: none */
    rd__fog_ro_scan_begin(g_rdWin.first ? 0u : scene, f);             /* the read in place's plan */
    s_fe.scanReplay = g_rd.replayCounter;
    s_fe.takenReplay = 0;
}

void rd__fog_early_scan_cmd(const RdCmd *c, const RdStateBlock *st, bool state, uint32_t ord,
                            int list)
{
    rd__fog_ro_scan_cmd(c, st, state, ord, list); /* past the fog too */
    if (s_fe.scan.done || state) {
        return;
    }
    uint32_t view = 0;
    if (c->type == RDC_POST_STUB && c->b[0] == RD_POST_FOG && st->ds.texEnabled) {
        const RdTexRec *tv = rd__tex_rec(st->tex);
        if (tv && tv->kind == RD_TEXKIND_TARGET && tv->view == RD_VIEW_DEPTH) {
            view = tv->target;
        }
    }
    rd__fog_early_scan_step(&s_fe.scan, c, st, state, ord, list, view);
}

bool rd__fog_early_due(uint32_t did, bool loaded)
{
    if (s_fe.scanReplay != g_rd.replayCounter || s_fe.takenReplay == g_rd.replayCounter ||
        !rd__fog_early_on()) {
        return false;
    }
    if (s_fe.sabotageNow) {
        /* the self-test's sabotaged arm: the first pass on SCENE's depth
         * begun with it loaded, before the last write (its frame's second
         * half of cells); not list 0's first pass, whose load op clears the
         * depth after the copy, which would copy what the arm before left */
        return loaded && s_fe.scan.done && s_fe.scan.ok && did == s_fe.scan.scene &&
               g_rdStoreOrd <= s_fe.scan.fogOrd;
    }
    /* a pass that clears the depth as its load op holds no copy's depth */
    return loaded && rd__fog_early_scan_due(&s_fe.scan, did, g_rdStoreOrd, rd__replay_list());
}

void rd__fog_early_taken(bool ok)
{
    if (ok) {
        s_fe.takenReplay = g_rd.replayCounter;
    } else {
        s_fe.scan.ok = false; /* not tried again this replay: the fog copies as before */
    }
}

bool rd__fog_early_path_ok(const RdTargetRec *tz, const RdTargetRec *tc)
{
    if (!tz || !tc || tz != tc || !tz->withDepth || !tz->depth.id) {
        return false;
    }
    if (g_rd.fogPath == RD_FOG_COPY) {
        return true;
    }
    /* in place where the depth is not sampled or copies are forced: a copy
     * (rd_core.c rd__sampled_depth) */
    return g_rd.fogPath == RD_FOG_INPLACE && (g_rd.depthCopy || !tz->depthSampled);
}

bool rd__fog_early_held_path_ok(const RdTargetRec *tz, const RdTargetRec *tc)
{
    return tz && tc && tz == tc && tz->withDepth && tz->depth.id &&
           (g_rd.fogPath == RD_FOG_COPY || g_rd.fogPath == RD_FOG_INPLACE);
}

/* the form noted for the fog at this command (rd__fog_early_now; at the file's end) */
static int feNow(int how);

int rd__fog_early_at_fog(const RdTargetRec *tz, const RdTargetRec *tc, uint32_t zid, bool local,
                         bool ms, bool exact, int *why)
{
    int w = RD_FE_WHY_DRAWN;
    if (!rd__fog_early_on()) {
        w = RD_FE_WHY_OFF;
    } else if (local || !rd__fog_early_held_path_ok(tz, tc)) {
        w = tz != tc ? RD_FE_WHY_TARGET : RD_FE_WHY_PATH;
    } else if (ms) {
        w = RD_FE_WHY_MSAA;
    } else if (exact) {
        w = RD_FE_WHY_EXACT;
    }
    *why = w;
    if (w != RD_FE_WHY_DRAWN) {
        return feNow(RD_FE_NONE);
    }
    /* the copy taken at a pass's begin this replay, for this fog */
    const bool held = s_fe.takenReplay == g_rd.replayCounter &&
                      s_fe.scanReplay == g_rd.replayCounter && s_fe.scan.ok &&
                      zid == s_fe.scan.scene && g_rdStoreOrd == s_fe.scan.fogOrd;
    /* a source read in place needs its read-only pass still open
     * (rd_fog_ro.c); else the forms below */
    if (held && rd__fog_ro_held_ok()) {
        return feNow(RD_FE_HELD);
    }
    if (rd__fog_ro_here(tz, tc, zid)) {
        /* the fog in a pass with the depth bound read-only, reading it in
         * place (doFog's in-place source): no copy */
        s_fe.scan.ok = false;
        return feNow(RD_FE_HERE);
    }
    if (!rd__fog_early_path_ok(tz, tc)) {
        /* in place (rd_fog_one.h): no copy at the fog, FOGONE's own pass */
        *why = RD_FE_WHY_PATH;
        return feNow(RD_FE_NONE);
    }
    s_fe.scan.ok = false; /* the copy at the fog: none again at its own pass's begin */
    return feNow(RD_FE_HERE);
}

void rd__fog_early_keys_of(RdDrawPass *pl, int n)
{
    for (int i = 0; i < n; i++) {
        pl[i].key.depthFmt = RHI_FMT_D32F_S8;
        pl[i].key.gs.ztst = RD_ZTST_ALWAYS;
        pl[i].key.gs.zwrite = RD_ZWRITE_OFF;
    }
}

uint32_t rd__fog_early_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!rd__fog_early_asked()) {
        return n;
    }
    /* fog_DrawFog's state (rd_pipeline.c rd__enumerate_reachable_fog) */
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.test = rd_test_from_gs(RD_TEST_Z_GEQUAL);
    s.ds.zwrite = RD_ZWRITE_OFF;
    s.ds.abe = 1;
    s.ds.blend = RD_BLEND_LERP_AS;
    RdDrawPass dp[2];
    const int np = rd__fog_plan(&s, RHI_FMT_RGBA8_UNORM, RD_FOG_INPLACE, dp);
    rd__fog_early_keys_of(dp, np);
    for (int i = 0; i < np; i++) {
        n = rd__add_pipe_key(out, max, n, &dp[i].key);
    }
    return n;
}

void rd__fog_early_drawn(int how, int why, uint32_t w, uint32_t h)
{
    if (s_fe.rReplay != g_rd.replayCounter) {
        s_fe.rReplay = g_rd.replayCounter;
        s_fe.rHeld = s_fe.rHere = s_fe.rKept = 0;
        s_fe.rWhy = RD_FE_WHY_DRAWN;
    }
    if (how == RD_FE_HELD) {
        s_fe.rHeld++;
    } else if (how == RD_FE_HERE) {
        s_fe.rHere++;
    } else {
        s_fe.rKept++;
        s_fe.rWhy = why;
    }
    if (s_fe.inSelftest) {
        return; /* the self-test's replays: this replay's counts alone */
    }
    if (how == RD_FE_HELD) {
        s_fe.held++;
        __atomic_add_fetch(&s_blk.held, 1, __ATOMIC_RELAXED);
        if (!s_fe.firstHeldSaid) {
            s_fe.firstHeldSaid = true;
            rd__log("fog early: the fog drawn inside SCENE's open pass from the depth copied at "
                    "an earlier pass's begin (command %u, %ux%u; up to two full-target passes "
                    "fewer: the fog's own, and the one begun again after it where a draw on "
                    "SCENE's depth follows; reported once)",
                    (unsigned)g_rdStoreOrd, w, h);
        }
    } else if (how == RD_FE_HERE) {
        s_fe.here++;
        __atomic_add_fetch(&s_blk.here, 1, __ATOMIC_RELAXED);
        if (!s_fe.firstHereSaid) {
            s_fe.firstHereSaid = true;
            rd__log("fog early: the fog drawn with SCENE's depth bound after its copy (command %u, "
                    "%ux%u; no pass on SCENE's depth began after its last write: up to one "
                    "full-target pass fewer, the one begun again after it where a draw on SCENE's "
                    "depth follows; reported once)",
                    (unsigned)g_rdStoreOrd, w, h);
        }
    } else {
        s_fe.kept++;
        __atomic_add_fetch(&s_blk.kept, 1, __ATOMIC_RELAXED);
        if (why >= 0 && why < RD_FE_WHY_COUNT) {
            __atomic_add_fetch(&s_blk.why[why], 1, __ATOMIC_RELAXED);
        }
    }
    __atomic_store_n(&s_blk.w, w, __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.h, h, __ATOMIC_RELAXED);
}

/* ------------------------------------------------------------ the lines */

void rd__fog_early_replay(uint32_t *held, uint32_t *here, uint32_t *kept, int *why)
{
    const bool now = s_fe.rReplay == g_rd.replayCounter;
    *held = now ? s_fe.rHeld : 0u;
    *here = now ? s_fe.rHere : 0u;
    *kept = now ? s_fe.rKept : 0u;
    *why = now ? s_fe.rWhy : RD_FE_WHY_DRAWN;
}

void rd__fog_early_counts(uint64_t *held, uint64_t *here, uint64_t *kept)
{
    *held = s_fe.held;
    *here = s_fe.here;
    *kept = s_fe.kept;
}

int rd__fog_early_line_text(char *buf, size_t n, uint64_t held, uint64_t here, uint64_t kept,
                            const uint64_t why[RD_FE_WHY_COUNT], uint32_t w, uint32_t h)
{
    const uint64_t fogs = held + here + kept;
    /* the passes not drawn against drawing each fog as before, at most: 2
     * held, 1 here (the pass begun again after the fog is saved only where a
     * draw on SCENE's depth follows it, and the fog's probe and edge reads,
     * rd_fog_path.c, end the pass after it in the pictures that take them);
     * a full-target pass is w x h texels loaded and stored */
    const uint64_t passes = held * 2u + here;
    const double mpx = (double)passes * (double)w * (double)h / 1e6;
    char whyText[512] = "";
    size_t at = 0;
    for (int i = 1; i < RD_FE_WHY_COUNT; i++) {
        if (!why[i]) {
            continue;
        }
        const int m = snprintf(whyText + at, sizeof(whyText) - at, "%s%llu %s", at ? ", " : " (",
                               (unsigned long long)why[i], kWhy[i]);
        if (m < 0 || (size_t)m >= sizeof(whyText) - at) {
            break;
        }
        at += (size_t)m;
    }
    return snprintf(buf, n,
                    "window: fog early: %llu fogs in SCENE's open pass from the depth copied at "
                    "an earlier pass's begin, %llu with the depth bound after its copy, %llu as "
                    "before%s%s, of %llu; at most %llu full-target passes fewer (%.1f Mpx of %ux%u "
                    "not loaded and stored again)",
                    (unsigned long long)held, (unsigned long long)here, (unsigned long long)kept,
                    whyText, at ? ")" : "", (unsigned long long)fogs, (unsigned long long)passes,
                    mpx, w, h);
}

void rd__fog_early_line(void)
{
    const uint64_t held = __atomic_exchange_n(&s_blk.held, 0, __ATOMIC_RELAXED);
    const uint64_t here = __atomic_exchange_n(&s_blk.here, 0, __ATOMIC_RELAXED);
    const uint64_t kept = __atomic_exchange_n(&s_blk.kept, 0, __ATOMIC_RELAXED);
    uint64_t why[RD_FE_WHY_COUNT];
    for (int i = 0; i < RD_FE_WHY_COUNT; i++) {
        why[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    rd__fog_ro_line(); /* the read in place's (rd_fog_ro.c) */
    if (held + here + kept == 0 || (held + here == 0 && why[RD_FE_WHY_OFF] == kept)) {
        return; /* no fog, or the path off: nothing to say */
    }
    char line[1024];
    (void)rd__fog_early_line_text(line, sizeof(line), held, here, kept, why,
                                  __atomic_load_n(&s_blk.w, __ATOMIC_RELAXED),
                                  __atomic_load_n(&s_blk.h, __ATOMIC_RELAXED));
    fprintf(stderr, "%s\n", line);
}

/* ------------------------------------------------------------ the self-test
 * A frame of its own on SCENE at its real size and scale: list 0 clears
 * SCENE and draws an 8 x 8 grid of cells with their own colour and GS Z
 * (index (3 c + 1) << 16, so every cell reads another entry of the table),
 * the depth written, a sprite into AA1 between the top four rows and the
 * bottom four (SCENE's pass ended and begun again with its depth loaded);
 * list 3 a sprite into AA1 (another target: SCENE's
 * pass ends, as the shadow count ends it); list 4 a sprite on SCENE over
 * the top left quarter with the depth bound and not written (the pass on
 * SCENE's depth begun in a later list than the last write: the copy is
 * taken there), then fog_DrawFog's state and the fog with a table whose
 * every entry differs; list 5 a sprite over the bottom right quarter, the
 * depth bound and not written (in the fog's pass).  Replayed with the path
 * off and on, MSAA held off; SCENE's colour read back at a 16 x 16 grid of
 * texels and compared byte for byte.  It passes when both replays read the
 * same, the replay with the path on drew its fog held and the one with it
 * off drew it as before.  Both replays draw the fog the same way: no probe
 * in either (rd__fog_timing; the first fogged replay after start would
 * otherwise take the probe, and the probe's replay reads the exact table
 * entry, rd__fog_exact, while the other reads between entries above 1x:
 * up to 2 a channel apart, which failed it at every scale above 1x).
 * ICO_RD_FOG_EARLY=sabotage takes the copy at the first pass on SCENE's
 * depth begun with it loaded instead (list 0's second, before the bottom
 * four rows of cells): the fog then reads the clear's Z there, so the
 * readbacks differ and it must refuse. */

#define FE_CELLS 8
#define FE_GRID 16
#define FE_SAMPLES (FE_GRID * FE_GRID)

static bool feSprite(RdFrame *f, int list, int32_t ox, int32_t oy, int32_t x0, int32_t y0,
                     int32_t x1, int32_t y1, uint32_t z, const uint8_t rgba[4])
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    for (int k = 0; k < 2; k++) {
        v[k].x = (ox + (k ? x1 : x0)) * 16;
        v[k].y = (oy + (k ? y1 : y0)) * 16;
        v[k].z = z;
        v[k].q = 1.0f;
        memcpy(v[k].rgba, rgba, 4);
    }
    RdCmd *c = rd__st_push(f, list, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_SPRITES;
        c->b[1] = RD_SPACE_FULLFRAME;
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = 2;
    }
    return c != NULL;
}

/* a flat sprite's state: no texture, no blend, Z ALWAYS, the write as asked */
static bool feFlat(RdFrame *f, int list, uint8_t zwrite)
{
    return rd__st_push(f, list, RDC_TEXTURE_OFF) && rd__st_push1(f, list, RDC_ABE, 0) &&
           rd__st_test(f, list, RD_TEST_Z_ALWAYS) && rd__st_push1(f, list, RDC_ZWRITE, zwrite) &&
           rd__st_push1(f, list, RDC_FBA, 0) && rd__st_push1(f, list, RDC_SHADE, 0);
}

static bool feBuildFrame(RdFrame *f, uint32_t scene, uint32_t aa1, uint32_t w, uint32_t h)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    const int32_t ox = 2048 - (int32_t)(w / 2), oy = 2048 - (int32_t)(h / 2);
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = rd__st_push(f, 0, RDC_CLEAR);
    if (c) {
        c->u[0] = scene;
        c->b[0] = 0x10;
        c->b[1] = 0x20;
        c->b[2] = 0x30;
        c->b[3] = 0x40;
        c->b[4] = 1; /* the depth too */
        c->u[1] = 0;
    }
    ok = ok && c && feFlat(f, 0, RD_ZWRITE_ON);
    static const uint8_t kAa[4] = {0x55, 0x66, 0x77, 0x80};
    for (int cell = 0; ok && cell < FE_CELLS * FE_CELLS; cell++) {
        const int cx = cell % FE_CELLS, cy = cell / FE_CELLS;
        if (cell == FE_CELLS * FE_CELLS / 2) {
            /* half the rows drawn: a sprite into AA1 ends SCENE's pass, and
             * the other half's pass begins with SCENE's depth loaded (the
             * sabotaged copy is taken there: the bottom half still holds the
             * clear's Z, whatever depth an earlier replay left) */
            c = rd__st_push(f, 0, RDC_TARGET);
            if (c) {
                c->u[0] = aa1;
                c->u[1] = 0;
                c->u[2] = 128u | (128u << 16);
                c->b[0] = RD_TARGET_OFFSET;
            }
            ok = c && feFlat(f, 0, RD_ZWRITE_OFF) &&
                 feSprite(f, 0, 2048 - 64, 2048 - 64, 0, 0, 128, 128, 0, kAa) &&
                 rd__st_target(f, 0, scene, w, h) && feFlat(f, 0, RD_ZWRITE_ON);
            if (!ok) {
                break;
            }
        }
        const uint8_t rgba[4] = {(uint8_t)(cell * 4), (uint8_t)(255 - cell * 3),
                                 (uint8_t)(64 + cell * 2), 0x40};
        ok = feSprite(f, 0, ox, oy, (int32_t)((uint32_t)cx * w / FE_CELLS),
                      (int32_t)((uint32_t)cy * h / FE_CELLS),
                      (int32_t)((uint32_t)(cx + 1) * w / FE_CELLS),
                      (int32_t)((uint32_t)(cy + 1) * h / FE_CELLS),
                      ((uint32_t)(cell * 3 + 1) << 16) | 0x8000u, rgba);
    }
    /* list 3: AA1 (another target, no depth): SCENE's pass ends */
    c = rd__st_push(f, 3, RDC_TARGET);
    if (c) {
        c->u[0] = aa1;
        c->u[1] = 0;
        c->u[2] = 128u | (128u << 16);
        c->b[0] = RD_TARGET_OFFSET;
    }
    ok = ok && c && feFlat(f, 3, RD_ZWRITE_OFF) &&
         feSprite(f, 3, 2048 - 64, 2048 - 64, 0, 0, 128, 128, 0, kAa);
    /* list 4: a sprite on SCENE with the depth bound, not written; the fog */
    static const uint8_t kA[4] = {200, 30, 30, 0x80};
    ok = ok && rd__st_target(f, 4, scene, w, h) && feFlat(f, 4, RD_ZWRITE_OFF) &&
         feSprite(f, 4, ox, oy, 0, 0, (int32_t)(w / 4), (int32_t)(h / 4), 0, kA);
    const RdTex depthView = rd_target_texture((RdTarget){scene}, RD_VIEW_DEPTH);
    ok = ok && depthView.id && rd__st_push1(f, 4, RDC_PABE, 0);
    c = rd__st_push(f, 4, RDC_ALPHA);
    if (c) {
        c->b[0] = RD_BLEND_LERP_AS;
        c->b[1] = 128;
    }
    ok = ok && c;
    c = rd__st_push(f, 4, RDC_TEXTURE);
    if (c) {
        c->u[0] = depthView.id;
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    ok = ok && c && rd__st_push1(f, 4, RDC_ZWRITE, RD_ZWRITE_OFF) &&
         rd__st_test(f, 4, RD_TEST_Z_GEQUAL);
    c = rd__st_push(f, 4, RDC_FILTER);
    if (c) {
        c->b[0] = RD_FILTER_NEAREST;
        c->b[1] = RD_FILTER_NEAREST;
    }
    ok = ok && c && rd__st_push1(f, 4, RDC_ABE, 1) && rd__st_push1(f, 4, RDC_SHADE, 0);
    uint8_t lut[256 * 4];
    for (int i = 0; i < 256; i++) {
        lut[i * 4 + 0] = (uint8_t)(i * 7);
        lut[i * 4 + 1] = (uint8_t)(255 - i * 5);
        lut[i * 4 + 2] = (uint8_t)(i * 13);
        lut[i * 4 + 3] = (uint8_t)(0x30 + (i & 0x3F));
    }
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    p.rgba[0] = p.rgba[1] = p.rgba[2] = 0x80;
    p.rgba[3] = 0x80;
    p.z = 0xFFFFFF;
    p.rect[0] = (float)(0x8000 - (int32_t)w * 8);
    p.rect[1] = (float)(0x8000 - (int32_t)h * 8);
    p.rect[2] = (float)(0x8000 + (int32_t)w * 8);
    p.rect[3] = (float)(0x8000 + (int32_t)h * 8);
    p.uv[0] = 8.0f;
    p.uv[1] = 8.0f;
    p.uv[2] = (float)(8 + w * 16);
    p.uv[3] = (float)(8 + h * 16);
    p.lutOffset = rd__frame_payload(f, lut, sizeof(lut));
    c = rd__st_push(f, 4, RDC_POST_STUB);
    if (c) {
        c->b[0] = RD_POST_FOG;
        c->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
        c->u[2] = (uint32_t)sizeof(p);
    }
    ok = ok && c;
    /* list 5: after the fog, the depth bound and not written */
    static const uint8_t kB[4] = {30, 200, 30, 0x80};
    ok = ok && rd__st_target(f, 5, scene, w, h) && feFlat(f, 5, RD_ZWRITE_OFF) &&
         feSprite(f, 5, ox, oy, (int32_t)(w * 3 / 4), (int32_t)(h * 3 / 4), (int32_t)w, (int32_t)h,
                  0, kB);
    return ok;
}

static struct {
    RhiTexture tex;
    RhiState state;
} s_feRead;

/* one replay of f with the path on or off, SCENE read at the grid */
static bool feRun(const RdFrame *f, RdTargetRec *t, int on, uint8_t px[FE_SAMPLES * 4],
                  uint32_t *held, uint32_t *here)
{
    s_fe.force = on;
    s_fe.sabotageNow = on && rd__fog_early_env() == 2;
    s_fe.inSelftest = true;
    const bool ok = rd__replay_frame(f, 0, false);
    uint32_t kept = 0;
    int why = RD_FE_WHY_DRAWN;
    rd__fog_early_replay(held, here, &kept, &why);
    s_fe.inSelftest = false;
    s_fe.sabotageNow = false;
    s_fe.force = -1;
    if (!ok) {
        return false;
    }
    if (!s_feRead.tex.id) {
        s_feRead.tex = rhi_create_texture(&(RhiTextureDesc){FE_SAMPLES, 1, 1, t->format,
                                                            RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC,
                                                            "rd fog early self-test", 0});
        s_feRead.state = RHI_STATE_UNDEFINED;
        if (!s_feRead.tex.id) {
            return false;
        }
    }
    RhiCommandList cl = rhi_begin_commands();
    if (!cl.id) {
        return false;
    }
    rd__transition(cl, t->color, &t->colorState, RHI_STATE_COPY_SRC);
    rd__transition(cl, s_feRead.tex, &s_feRead.state, RHI_STATE_COPY_DST);
    for (uint32_t k = 0; k < FE_SAMPLES; k++) {
        const uint32_t gx = k % FE_GRID, gy = k / FE_GRID;
        const uint32_t x = (2u * gx + 1u) * t->tw / (2u * FE_GRID);
        const uint32_t y = (2u * gy + 1u) * t->th / (2u * FE_GRID);
        rhi_cmd_copy_texture(cl, t->color, (RhiRect){(int32_t)x, (int32_t)y, 1, 1}, s_feRead.tex,
                             (int32_t)k, 0);
    }
    rhi_end_commands(cl);
    rhi_submit(cl);
    return rd__read_rhi_texture(s_feRead.tex, &s_feRead.state, FE_SAMPLES, 1, px, FE_SAMPLES * 4u);
}

/* AA1's texels as they were before the self-test, where AA1 was live (made
 * by an earlier start-up check): the self-test's sprite into AA1 is not left
 * in it for the first frames, which may not write that corner of AA1 (the
 * release gate's exact arm compares every target with fog early off) */
static struct {
    RhiTexture tex;
    RhiState state;
    bool saved;
} s_feAa1;

static void feAa1Copy(RdTargetRec *a, bool save)
{
    RhiCommandList cl = rhi_begin_commands();
    if (!cl.id) {
        return;
    }
    const RhiRect all = {0, 0, a->tw, a->th};
    if (save) {
        rd__transition(cl, a->color, &a->colorState, RHI_STATE_COPY_SRC);
        rd__transition(cl, s_feAa1.tex, &s_feAa1.state, RHI_STATE_COPY_DST);
        rhi_cmd_copy_texture(cl, a->color, all, s_feAa1.tex, 0, 0);
    } else {
        rd__transition(cl, s_feAa1.tex, &s_feAa1.state, RHI_STATE_COPY_SRC);
        rd__transition(cl, a->color, &a->colorState, RHI_STATE_COPY_DST);
        rhi_cmd_copy_texture(cl, s_feAa1.tex, all, a->color, 0, 0);
    }
    rhi_end_commands(cl);
    rhi_submit(cl);
    s_feAa1.saved = save;
}

static void feAa1Save(RdTargetRec *a)
{
    s_feAa1.saved = false;
    if (!a || !a->live || !a->color.id || !a->tw || !a->th) {
        return;
    }
    s_feAa1.tex = rhi_create_texture(&(RhiTextureDesc){a->tw, a->th, 1, a->format,
                                                       RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST,
                                                       "rd fog early self-test AA1", 0});
    s_feAa1.state = RHI_STATE_UNDEFINED;
    if (s_feAa1.tex.id) {
        feAa1Copy(a, true);
    }
}

static void feAa1Restore(RdTargetRec *a)
{
    if (s_feAa1.saved && a && a->live && a->color.id) {
        feAa1Copy(a, false);
    }
    if (s_feAa1.tex.id) {
        rd__retire_texture(s_feAa1.tex);
    }
    memset(&s_feAa1, 0, sizeof(s_feAa1));
}

/* the read in place's arm (rd_fog_ro.c rd__fog_ro_selftest): fog early on */
static bool feRunRo(const RdFrame *f, RdTargetRec *t, uint8_t *px, uint32_t *held, uint32_t *here)
{
    return feRun(f, t, 1, px, held, here);
}

bool rd__fog_early_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !rd__fog_early_asked()) {
        return true; /* not asked here: nothing to check */
    }
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!t || !t->withDepth || !t->color.id || !t->depth.id || t->format != RHI_FMT_RGBA8_UNORM) {
        s_fe.test = 0;
        snprintf(s_fe.words, sizeof(s_fe.words), "not run: no SCENE target");
        rd__log("fog early: off for the run (self-test not run: no SCENE target to run it on)");
        return false;
    }
    if (!rd__fog_early_held_path_ok(t, t)) {
        s_fe.test = 2;
        snprintf(s_fe.words, sizeof(s_fe.words), "not applicable: %s",
                 g_rd.fogPath == RD_FOG_LOCAL    ? "the fog reads the depth by the local read"
                 : g_rd.fogPath == RD_FOG_BUFFER ? "the fog reads the depth through a buffer"
                                                 : "the fog reads the depth in place");
        rd__log("fog early: not applicable here (%s): the fog's pass as before", s_fe.words);
        return true;
    }
    const uint32_t aa1 = rd_target(RD_TARGET_AA1).id;
    static RdFrame f;
    if (!aa1 || !feBuildFrame(&f, rd_target(RD_TARGET_SCENE).id, aa1, t->w, t->h)) {
        rd__frame_free(&f);
        s_fe.test = 0;
        snprintf(s_fe.words, sizeof(s_fe.words), "not run: could not build its frame");
        rd__log("fog early: off for the run (self-test not run: could not build its frame)");
        return false;
    }
    /* the targets still owed their first clear (rd_volume_fs.c's rule):
     * owed again afterwards, so the replay after the self-test begins and
     * stores the same passes as without it */
    const RdTargetRec *aaBefore = rd__target_rec(aa1);
    const bool aaLive = aaBefore != NULL && aaBefore->live;
    static uint32_t owed[RD_MAX_TARGETS];
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        const RdTargetRec *o = &g_rd.targets[i];
        owed[i] = rd__target_live(o) && o->clearPending ? o->color.id : 0u;
    }
    if (aaLive) {
        feAa1Save(rd__target_rec(aa1));
    }
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true; /* single-sampled: the path's own rule */
    /* no probe in either replay (it is left armed for the first game frame):
     * both fogs read the table alike.  Under rd_fog_selftest's run both read
     * the exact entry; in rd_replay_tool, the game's form above 1x */
    rd__fog_timing(true);
    static uint8_t px0[FE_SAMPLES * 4], px1[FE_SAMPLES * 4];
    uint32_t held0 = 0, here0 = 0, held1 = 0, here1 = 0;
    rd__fog_ro_force(0); /* both arms with the depth copied (rd_fog_ro.c) */
    const bool ran = feRun(&f, t, 0, px0, &held0, &here0) && feRun(&f, t, 1, px1, &held1, &here1);
    rd__fog_ro_force(-1);
    if (ran && held1 == 1u && memcmp(px0, px1, sizeof(px0)) == 0) {
        /* the third arm: list 4's pass read-only, the fog reading SCENE's
         * depth in it, against the first arm */
        rd__fog_ro_selftest(&f, t, px0, FE_SAMPLES, feRunRo);
    }
    rd__fog_timing(false);
    g_rd.msaaBlocked = wasBlocked;
    rd__frame_free(&f);
    if (s_feRead.tex.id) {
        rhi_destroy_texture(s_feRead.tex);
    }
    s_feRead.tex = (RhiTexture){0};
    /* the next replay starts SCENE and AA1 from their clears, not from these */
    t->clearPending = 1;
    RdTargetRec *ta = rd__target_rec(aa1);
    if (ta && !aaLive) {
        ta->clearPending = 1; /* made by the self-test: cleared as a new target would be */
    }
    feAa1Restore(ta); /* live before: its texels as they were */
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *o = &g_rd.targets[i];
        if (owed[i] && rd__target_live(o) && o->color.id == owed[i]) {
            o->clearPending = 1;
        }
    }
    if (!ran) {
        s_fe.test = 0;
        snprintf(s_fe.words, sizeof(s_fe.words), "not run: a replay or the readback failed");
        rd__log("fog early: off for the run (self-test not run: a replay or the readback failed)");
        return false;
    }
    int first = -1, differ = 0;
    for (int k = 0; k < FE_SAMPLES; k++) {
        if (memcmp(px0 + k * 4, px1 + k * 4, 4) != 0) {
            differ++;
            first = first < 0 ? k : first;
        }
    }
    const bool drawn = held1 == 1u && here1 == 0u && held0 == 0u && here0 == 0u;
    if (differ == 0 && drawn) {
        s_fe.test = 1;
        snprintf(s_fe.words, sizeof(s_fe.words),
                 "passed: SCENE the same at %d texels of %ux%u, the fog held in the pass",
                 FE_SAMPLES, t->tw, t->th);
        rd__log("fog early: on (self-test passed: SCENE the same at %d texels of %ux%u both ways, "
                "the fog drawn in the open pass from the depth copied at list 4's pass)",
                FE_SAMPLES, t->tw, t->th);
        return true;
    }
    s_fe.test = 0;
    if (differ) {
        const uint8_t *a = px0 + first * 4, *b = px1 + first * 4;
        snprintf(s_fe.words, sizeof(s_fe.words),
                 "failed at texel %d of %d (%d differ): %02X%02X%02X%02X for %02X%02X%02X%02X",
                 first, FE_SAMPLES, differ, b[0], b[1], b[2], b[3], a[0], a[1], a[2], a[3]);
    } else {
        snprintf(s_fe.words, sizeof(s_fe.words),
                 "failed: the fog not drawn as asked (held %u here %u on, held %u here %u off)",
                 held1, here1, held0, here0);
    }
    rd__log("fog early: off for the run (self-test %s%s): the fog's pass as before", s_fe.words,
            rd__fog_early_env() == 2 ? "; ICO_RD_FOG_EARLY=sabotage" : "");
    return false;
}

/* ------------------------------------------------ the fog drawn now (at the file's end) */

/* rd__fog_early_at_fog's answer for the fog at its command: its replay (+1)
   and command, read by rd__fog_early_now (the fog by the depth test,
   rd_fog_ztest.c) */
static struct {
    uint32_t replay, ord;
    int how;
} s_feNow;

static int feNow(int how)
{
    s_feNow.replay = g_rd.replayCounter + 1u;
    s_feNow.ord = g_rdStoreOrd;
    s_feNow.how = how;
    return how;
}

int rd__fog_early_now(void)
{
    return s_feNow.replay == g_rd.replayCounter + 1u && s_feNow.ord == g_rdStoreOrd ? s_feNow.how
                                                                                    : RD_FE_NONE;
}
