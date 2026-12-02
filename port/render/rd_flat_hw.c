/* rd_flat_hw.c: an untextured screen draw (the pause menu's dim) drawn by its
 * own entry, sprite_flat_ps (rd_flat_hw.h says what and why).
 *
 *   rd__flat_hw_key_ok, rd__flat_hw_flags_why  the gate, pure
 *   rd__flat_hw_note   rd_pixel_plan.c rd__fill_draw_cb_extra: an untextured
 *                      draw by sprite_ps counted, and noted where the gate
 *                      takes it
 *   rd__flat_hw_turn   rd_pipeline.c rd__set_pipeline: the noted key's bind
 *                      turned to its twin
 *   rd__flat_hw_selftest  the two modules compared byte for byte on the
 *                      device (the file's end)
 *
 * The modules are made here (rd__flat_hw_init, from rd__lamps_init after
 * rd__gpu_init) into g_rd.fs[RD_FS_SPRITE_FLAT] and, on a device without
 * dual-source blending, g_rd.fsNoDual[RD_FS_SPRITE_FLAT] (rd_pipeline.c
 * pipelineDesc picks the second for a key with gs.nodual), a slot past the
 * name table's count (rd_internal.h RD_FS_SLOTS), as rd_reduce_hw.c's. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_flat_hw.h"
#include "rd_reduce_hw.h"      /* RD_REDUCE_HW_HELD */
#include "rd_onepass_screen.h" /* RD_NODUAL_ONEPASS, rd__ops_lean_pipe */
#include "rd_replay.h"
#include "rd_start_checks.h" /* rd__checks_quiet: another unit's check replaying */
#include "rd_soft_hw.h"      /* the key's form, a note's run */
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_FLAT_HW_WHY_COUNT] = {
    [RD_FLAT_HW_WHY_NONE] = "drawn by sprite_flat_ps",
    [RD_FLAT_HW_WHY_OFF] = "off (ICO_RD_FLAT_HW=0, the build's RD_FLAT_HW_DEFAULT 0, the bench's "
                           "variant or the loss ladder)",
    [RD_FLAT_HW_WHY_MODULE] = "no sprite_flat_ps module in the shader table",
    [RD_FLAT_HW_WHY_TEST] = "its self-test has not passed",
    [RD_FLAT_HW_WHY_KEY] = "not a key of the form (a depth test or write, a mask, a stencil, an "
                           "alpha test's split, another build or format, a multisampled pass)",
    [RD_FLAT_HW_WHY_FLAGS] = "a flag whose code sprite_flat_ps leaves out (DATE, the planes, AA1)",
    [RD_FLAT_HW_WHY_PIPE] = "its pipeline not made",
    [RD_FLAT_HW_WHY_DRAW] = "noted, but its bind never came (another path drew it)",
};

const char *rd__flat_hw_why_text(int why)
{
    return why >= 0 && why < RD_FLAT_HW_WHY_COUNT ? kWhy[why] : "?";
}

/* notes waiting for their bind: a screen run's commands (each a note, the
 * two-pass blend's pair two), with room to spare; a longer run evicts its
 * oldest notes (counted as not drawn) and still binds the twin for the
 * notes it holds */
#define FH_PEND 32u

static struct {
    int env;   /* rd__flat_hw_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint32_t replay; /* g_rd.replayCounter of rTaken, rSeen */
    uint32_t rTaken, rSeen;
    uint64_t taken, seen;
    int lastWhy;
    bool said[RD_FLAT_HW_WHY_COUNT], firstSaid;
    char stateSaid[448];
    /* the self-test's own draw: noted and bound in turn */
    bool pend, testing;
    RdPipeKeyInt pendKey;

    /* the replay's notes waiting for their bind (rd__flat_hw_turn): the
     * command that drew each (g_rdStoreOrd) and its pass's key */
    struct {
        bool live;
        uint32_t replay, ord;
        RdPipeKeyInt key;
    } q[FH_PEND];

    unsigned nextQ, nQ;
} s_fh = {.env = -1};

static struct {
    uint64_t taken, seen, why[RD_FLAT_HW_WHY_COUNT];
} s_blk;

static int s_fhForce = -1; /* the bench's variant, kept apart from s_fh (init clears it) */

int rd__flat_hw_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_FLAT_HW"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

static bool wanted(void)
{
    if (s_fh.lost > 0) {
        return false;
    }
    if (s_fhForce >= 0) {
        return s_fhForce == 1;
    }
    return s_fh.env >= 1 || (s_fh.env < 0 && RD_FLAT_HW_DEFAULT);
}

static RhiShader module(void)
{
    return g_rd.noDual ? g_rd.fsNoDual[RD_FS_SPRITE_FLAT] : g_rd.fs[RD_FS_SPRITE_FLAT];
}

static void stateNote(void);

void rd__flat_hw_force(int v)
{
    s_fhForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

bool rd__flat_hw_key_ok(const RdPipeKeyInt *k)
{
    /* the softening composite's form (rd_soft_hw.c): sprite_ps's plain
     * build or its plain _nodual pass, any fixed-function blend, no depth
     * or Z ALWAYS without a write, the colour mask whole or the two-pass
     * blend's pair, RGBA8, single-sampled triangles of a screen program,
     * no DATE, stencil or AFAIL split: the twin changes the fragment module
     * alone and every fixed-function state stays the key's */
    return k != NULL && rd__soft_hw_key_ok(k);
}

bool rd__flat_hw_untextured(uint32_t mode0)
{
    return (mode0 & (uint32_t)ICO_DF_TEXTURED) == 0u;
}

int rd__flat_hw_flags_why(uint32_t mode0)
{
    return !rd__flat_hw_untextured(mode0) || (mode0 & RD_REDUCE_HW_HELD) != 0u
               ? RD_FLAT_HW_WHY_FLAGS
               : RD_FLAT_HW_WHY_NONE;
}

RdPipeKeyInt rd__flat_hw_twin(const RdPipeKeyInt *general)
{
    RdPipeKeyInt k = *general;
    k.fs = RD_FS_SPRITE_FLAT;
    return k;
}

uint32_t rd__flat_hw_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!module().id || !wanted()) {
        return n;
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        if (!g_rd.noDual || out[i].gs.nodual) {
            if (rd__flat_hw_key_ok(&out[i])) {
                const RdPipeKeyInt t = rd__flat_hw_twin(&out[i]);
                n = rd__add_pipe_key(out, max, n, &t);
            }
            continue;
        }
        /* the passes the two-pass blend draws of the key (as rd__soft_hw_keys) */
        RdDrawPass in, ex[4];
        memset(&in, 0, sizeof(in));
        in.key = out[i];
        const int m = rd__expand_no_dual(&in, 1, ex);
        for (int j = 0; j < m; j++) {
            if (rd__flat_hw_key_ok(&ex[j].key)) {
                const RdPipeKeyInt t = rd__flat_hw_twin(&ex[j].key);
                n = rd__add_pipe_key(out, max, n, &t);
            }
        }
    }
    return n;
}

bool rd__flat_hw_on(void)
{
    return module().id && wanted() && s_fh.test == 1;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void kept(int why)
{
    /* another unit's start-up check replaying: its draws are not play's
       (rd_start_checks.h rd__checks_quiet): nothing counted or said */
    if (rd__checks_quiet(RD_CHECK_FLAT_HW)) {
        return;
    }
    s_fh.lastWhy = why;
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_FLAT_HW_WHY_OFF && !s_fh.said[why]) {
        s_fh.said[why] = true;
        rd__log("flat: an untextured screen draw kept sprite_ps: %s (frame %u, command %u; "
                "reported once for this reason)",
                kWhy[why], g_rd.replayCounter, g_rdStoreOrd);
    }
}

void rd__flat_hw_note(const RdPipeKeyInt *key, const struct IcoDrawCB *cb)
{
    if (!key || !cb || key->fs != RD_FS_SPRITE || !rd__flat_hw_untextured(cb->mode[0])) {
        return; /* not sprite_ps's plain build, or textured: not this entry's */
    }
    if (s_fh.testing) {
        s_fh.pend = true; /* the self-test's own arm: drawn by the twin */
        s_fh.pendKey = *key;
        return;
    }
    if (s_fh.replay != g_rd.replayCounter) {
        s_fh.replay = g_rd.replayCounter;
        s_fh.rTaken = s_fh.rSeen = 0;
        for (unsigned i = 0; i < FH_PEND; i++) {
            if (s_fh.q[i].live) {
                kept(RD_FLAT_HW_WHY_DRAW); /* an earlier replay's note never bound */
                s_fh.q[i].live = false;
            }
        }
        s_fh.nQ = 0;
    }
    if (!rd__checks_quiet(RD_CHECK_FLAT_HW)) {
        s_fh.rSeen++;
        s_fh.seen++;
        blkAdd(&s_blk.seen, 1);
    }
    int why = RD_FLAT_HW_WHY_NONE;
    if (!wanted()) {
        why = RD_FLAT_HW_WHY_OFF;
    } else if (!module().id) {
        why = RD_FLAT_HW_WHY_MODULE;
    } else if (s_fh.test != 1) {
        why = RD_FLAT_HW_WHY_TEST;
    } else if (g_rd.passSamples > 1 || !rd__flat_hw_key_ok(key)) {
        why = RD_FLAT_HW_WHY_KEY; /* rd__get_pipeline would turn it multisampled */
    } else {
        why = rd__flat_hw_flags_why(cb->mode[0]);
    }
    if (why != RD_FLAT_HW_WHY_NONE) {
        kept(why);
        return;
    }
    /* noted: the bind of this command's pass draws it (rd__flat_hw_turn) */
    const unsigned at = s_fh.nextQ;
    s_fh.nextQ = (s_fh.nextQ + 1u) % FH_PEND;
    if (s_fh.q[at].live) {
        kept(RD_FLAT_HW_WHY_DRAW); /* an older note never bound (or a run longer than the ring) */
        s_fh.nQ--;
    }
    s_fh.q[at].live = true;
    s_fh.q[at].replay = g_rd.replayCounter;
    s_fh.q[at].ord = g_rdStoreOrd;
    s_fh.q[at].key = *key;
    s_fh.nQ++;
}

RhiPipeline rd__flat_hw_turn(RhiPipeline p, const RdPipeKeyInt *k)
{
    if (!p.id || !k || k->fs != RD_FS_SPRITE) {
        return p;
    }
    if (s_fh.testing) {
        if (!s_fh.pend || memcmp(&s_fh.pendKey, k, sizeof(*k)) != 0) {
            return p;
        }
        s_fh.pend = false;
        const RdPipeKeyInt t = rd__flat_hw_twin(k);
        const RhiPipeline tp = rd__get_pipeline(&t);
        return tp.id ? tp : p;
    }
    if (!s_fh.nQ) {
        return p;
    }
    /* every note of this bind's commands with this pass's key: a run's
     * joined commands draw in its one draw (rd_soft_hw.h
     * rd__soft_hw_run_holds) */
    uint32_t hits = 0;
    for (unsigned i = 0; i < FH_PEND; i++) {
        if (s_fh.q[i].live && s_fh.q[i].replay == g_rd.replayCounter &&
            rd__soft_hw_run_holds(s_fh.q[i].ord, g_rdDrawOwner, g_rdStoreOrd) &&
            memcmp(&s_fh.q[i].key, k, sizeof(*k)) == 0) {
            s_fh.q[i].live = false;
            s_fh.nQ--;
            hits++;
        }
    }
    if (!hits) {
        return p;
    }
    const RdPipeKeyInt t = rd__flat_hw_twin(k);
    const RhiPipeline tp = rd__ops_lean_pipe(&t); /* a one-pass key's in the background */
    if (!tp.id) {
        for (uint32_t i = 0; i < hits; i++) {
            kept(RD_FLAT_HW_WHY_PIPE);
        }
        return p;
    }
    if (rd__checks_quiet(RD_CHECK_FLAT_HW)) {
        return tp;
    }
    s_fh.rTaken += hits;
    s_fh.taken += hits;
    blkAdd(&s_blk.taken, hits);
    if (!s_fh.firstSaid) {
        s_fh.firstSaid = true;
        rd__log("flat: an untextured screen draw drawn by sprite_flat_ps, frame %u (command %u; "
                "reported once)",
                g_rd.replayCounter, g_rdDrawOwner ? g_rdDrawOwner - 1u : g_rdStoreOrd);
    }
    return tp;
}

static void stateNote(void)
{
    char line[sizeof(s_fh.stateSaid)];
    char lostWords[192];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
             "settings",
             s_fh.lost, s_fh.lost == 1 ? "" : "s", s_fh.lost);
    const char *how = s_fh.lost > 0    ? lostWords
                      : s_fhForce == 0 ? "the bench's variant: off"
                      : s_fhForce == 1 ? "the bench's variant: on"
                      : s_fh.env == 0  ? "ICO_RD_FLAT_HW=0"
                      : s_fh.env == 1  ? "ICO_RD_FLAT_HW=1"
                      : s_fh.env == 2
                          ? "ICO_RD_FLAT_HW=sabotage"
                          : (RD_FLAT_HW_DEFAULT ? "the build's default" : "RD_FLAT_HW_DEFAULT 0");
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!module().id) {
        snprintf(line, sizeof(line), "off (%s): %s", how,
                 !g_rd.hasDevice ? "no device"
                                 : "no sprite_flat_ps module in the shader table; sprite_ps "
                                   "draws them");
    } else if (s_fh.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_fh.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_fh.words[0] ? s_fh.words : "not run yet");
    }
    if (strcmp(line, s_fh.stateSaid) != 0) {
        snprintf(s_fh.stateSaid, sizeof(s_fh.stateSaid), "%s", line);
        rd__log("flat: untextured screen draws (the pause menu's dim) by their own entry "
                "(sprite_flat_ps, sprite_ps's untextured path alone): %s",
                line);
    }
}

void rd__flat_hw_init(void)
{
    rd__flat_hw_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_fh, 0, sizeof(s_fh));
    memset(&s_blk, 0, sizeof(s_blk));
    s_fh.env = rd__flat_hw_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_fh.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_fh.lost = s_fh.lost > 0 ? s_fh.lost : 0;
    /* every backend whose shader table holds the module (the self-test
     * decides); the dual-source build where the device blends so, else the
     * _nodual one (rd_core.c sets g_rd.noDual from the same limit after this
     * init: read the limit here) */
    if (g_rd.hasDevice && wanted()) {
        if (rhi_limits()->dualSourceBlend) {
            if (g_rd.fs[RD_FS_SPRITE].id && ico_find_shader(RD_FLAT_HW_NAME)) {
                g_rd.fs[RD_FS_SPRITE_FLAT] = rd__make_shader(RD_FLAT_HW_NAME);
            }
        } else if (ico_find_shader(RD_FLAT_HW_NAME_NODUAL)) {
            g_rd.fsNoDual[RD_FS_SPRITE_FLAT] = rd__make_shader(RD_FLAT_HW_NAME_NODUAL);
        }
    }
    stateNote();
}

void rd__flat_hw_shutdown(void)
{
    if (g_rd.hasDevice && g_rd.fs[RD_FS_SPRITE_FLAT].id) {
        rhi_destroy_shader(g_rd.fs[RD_FS_SPRITE_FLAT]);
    }
    if (g_rd.hasDevice && g_rd.fsNoDual[RD_FS_SPRITE_FLAT].id) {
        rhi_destroy_shader(g_rd.fsNoDual[RD_FS_SPRITE_FLAT]);
    }
    g_rd.fs[RD_FS_SPRITE_FLAT] = (RhiShader){0};
    g_rd.fsNoDual[RD_FS_SPRITE_FLAT] = (RhiShader){0};
}

int rd__flat_hw_test_state(const char **words)
{
    if (words) {
        *words = s_fh.words[0] ? s_fh.words : "not run";
    }
    return s_fh.test;
}

void rd__flat_hw_counts(uint64_t *taken, uint64_t *seen, int *lastWhy)
{
    *taken = s_fh.taken;
    *seen = s_fh.seen;
    *lastWhy = s_fh.lastWhy;
}

void rd__flat_hw_replay(uint32_t *taken, uint32_t *seen)
{
    const bool now = s_fh.replay == g_rd.replayCounter;
    *taken = now ? s_fh.rTaken : 0u;
    *seen = now ? s_fh.rSeen : 0u;
}

void rd__flat_hw_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_FLAT_HW_WHY_COUNT];
    for (int i = 0; i < RD_FLAT_HW_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[768] = "";
    size_t at = 0;
    for (int i = 1; i < RD_FLAT_HW_WHY_COUNT; i++) {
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
            "window: flat: %llu untextured screen draws by sprite_flat_ps of %llu, %llu kept on "
            "sprite_ps%s%s\n",
            (unsigned long long)taken, (unsigned long long)seen,
            (unsigned long long)(seen > taken ? seen - taken : 0u), why, at ? ")" : "");
}

/* ------------------------------------------------------------ the self-test
 * Five untextured forms drawn both ways (sprite_ps through the screen
 * planner's passes for each form's state on this device, sprite_flat_ps
 * through their twins) over a random RGBA8 destination at the case's size,
 * read back and compared byte for byte.  Each form is a band of rows, two
 * triangles over the whole frame (rd_replay.c expand's order of a sprite),
 * every run-time word sprite_flat_ps reads changed between them:
 *   0  the pause menu's dim: black at As 76, LERP As (ALPHA 0x44), one colour
 *   1  LERP As with PABE, the corners' colours apart (the interpolation and
 *      sprite_ps's rounding of it), As across 0x80 and above it
 *   2  LERP FIX at FIX 0x30 with FBA
 *   3  Cs As + Cd (the premultiplied add), the corners apart
 *   4  no blend, the alpha test GREATER 0x40 (AFAIL KEEP), As from 0 to 0x80
 * The cases:
 *   p4xl   the Pixel 4 XL's 3040 x 1440 (816 x 448 GS)
 *   pixel  the owner's Pixel's 2366 x 1080 (842 x 448 GS)
 *   2x     1024 x 896 (512 x 448 GS) */
#define FH_BANDS 5u

static uint8_t fhLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

typedef struct FhCase {
    const char *name;
    uint32_t w, h;     /* the target's texels */
    uint32_t gsW, gsH; /* its GS frame */
} FhCase;

static const struct {
    uint8_t blend; /* RdBlend, RD_BLEND_COUNT: ABE off */
    uint8_t fix, pabe, fba, atst, aref;
    uint8_t c[4][4]; /* the corners' RGBA: (x0, y0), (x1, y0), (x0, y1), (x1, y1) */
} kFhBand[FH_BANDS] = {
    {RD_BLEND_LERP_AS,
     0,
     0,
     0,
     RD_ATST_ALWAYS,
     0,
     {{0, 0, 0, 76}, {0, 0, 0, 76}, {0, 0, 0, 76}, {0, 0, 0, 76}}},
    {RD_BLEND_LERP_AS,
     0,
     1,
     0,
     RD_ATST_ALWAYS,
     0,
     {{255, 0, 40, 128}, {10, 200, 90, 30}, {128, 64, 250, 192}, {3, 7, 1, 127}}},
    {RD_BLEND_LERP_FIX,
     0x30,
     0,
     1,
     RD_ATST_ALWAYS,
     0,
     {{30, 60, 90, 80}, {30, 60, 90, 80}, {30, 60, 90, 80}, {30, 60, 90, 80}}},
    {RD_BLEND_CS_AS_ADD_CD,
     0,
     0,
     0,
     RD_ATST_ALWAYS,
     0,
     {{90, 40, 200, 100}, {90, 40, 200, 20}, {20, 250, 5, 64}, {200, 120, 60, 128}}},
    {RD_BLEND_COUNT,
     0,
     0,
     0,
     RD_ATST_GREATER,
     0x40,
     {{200, 100, 50, 0}, {200, 100, 50, 128}, {10, 20, 30, 48}, {10, 20, 30, 112}}},
};

/* band b's state as the screen planner sees it (TME off, Z ALWAYS without a
 * write, the colour mask whole, no depth) and its passes on this device */
static int fhPasses(uint32_t b, RdDrawPass out[4])
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.texEnabled = 0;
    s.ds.abe = kFhBand[b].blend < RD_BLEND_COUNT ? 1 : 0;
    s.ds.blend = kFhBand[b].blend < RD_BLEND_COUNT ? kFhBand[b].blend : RD_BLEND_LERP_AS;
    s.ds.blendFix = kFhBand[b].fix;
    s.ds.pabe = kFhBand[b].pabe;
    s.ds.fba = kFhBand[b].fba;
    s.ds.colclamp = 1;
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    if (kFhBand[b].atst != RD_ATST_ALWAYS) {
        s.ds.test.ate = 1;
        s.ds.test.atst = kFhBand[b].atst;
        s.ds.test.aref = kFhBand[b].aref;
        s.ds.test.afail = RD_AFAIL_KEEP;
    }
    s.ds.zwrite = RD_ZWRITE_OFF;
    RdDrawPass pl[2];
    const int n = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_FULLFRAME,
                                       RHI_FMT_RGBA8_UNORM, RHI_FMT_UNKNOWN, pl);
    if (n <= 0) {
        return 0;
    }
    if (!g_rd.noDual) {
        memcpy(out, pl, (size_t)n * sizeof(pl[0]));
        return n;
    }
    return rd__expand_no_dual(pl, n, out);
}

/* the DrawCB rd_replay.c fillDrawCB fills for an untextured draw of the
 * pass (sabotage: FBA on band 0, every stored alpha's MSB set) */
static void fhCb(IcoDrawCB *cb, uint32_t b, const FhCase *c, const RdDrawPass *dp, bool sabotage)
{
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = dp->flags;
    if (sabotage && b == 0) {
        cb->mode[0] |= ICO_DF_FBA;
    }
    cb->mode[2] = dp->modeZ;
    cb->mode[3] = dp->aref;
    cb->blend[0] =
        rd__alpha_register(kFhBand[b].blend < RD_BLEND_COUNT ? kFhBand[b].blend : RD_BLEND_LERP_AS);
    cb->blend[1] = dp->fix;
    cb->blend[2] = 1u; /* COLCLAMP */
    cb->tex[0] = 1.0f;
    cb->tex[1] = 1.0f;
    cb->tex[2] = 1.0f;
    cb->tex[3] = 1.0f;
    cb->scale[0] = (float)c->w / (float)c->gsW;
    cb->scale[1] = (float)c->h / (float)c->gsH;
}

/* the two triangles over the case's frame, the corners' colours */
static void fhVerts(const FhCase *c, uint32_t b, IcoSpriteVertex v[6])
{
    const uint32_t ox = 2048u - (c->gsW >> 1), oy = 2048u - (c->gsH >> 1);
    const uint16_t x0 = (uint16_t)(16u * ox), y0 = (uint16_t)(16u * oy);
    const uint16_t x1 = (uint16_t)(16u * (ox + c->gsW)), y1 = (uint16_t)(16u * (oy + c->gsH));
    const uint16_t px[6] = {x0, x1, x0, x1, x1, x0};
    const uint16_t py[6] = {y0, y0, y1, y0, y1, y1};
    const uint8_t corner[6] = {0, 1, 2, 1, 3, 2};
    for (int i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = px[i];
        v[i].y = py[i];
        v[i].z = 0u;
        memcpy(v[i].rgba, kFhBand[b].c[corner[i]], 4);
        v[i].u = 0.0f;
        v[i].v = 0.0f;
    }
}

static bool fhRun(const FhCase *c, bool sabotage, const char **why, int *bad, uint8_t got[4],
                  uint8_t want[4], uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (c->w * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * c->h;
    RhiTexture dst[2];
    for (int k = 0; k < 2; k++) {
        dst[k] =
            rhi_create_texture(&(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd flat hw test", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd flat hw test"});
    RhiBuffer vb =
        rhi_create_buffer(&(RhiBufferDesc){FH_BANDS * 6u * sizeof(IcoSpriteVertex), RHI_BUF_VERTEX,
                                           RHI_MEM_UPLOAD, "rd flat hw test corners"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    IcoSpriteVertex *vm = vb.id ? (IcoSpriteVertex *)rhi_map_buffer(vb) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[2] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize)};
    *why = NULL;
    *bad = -1;
    RdDrawPass dp[FH_BANDS][4];
    int np[FH_BANDS];
    if (!dst[0].id || !dst[1].id || !m || !vm || !back[0] || !back[1]) {
        *why = "no memory for its targets";
    }
    for (uint32_t b = 0; !*why && b < FH_BANDS; b++) {
        np[b] = fhPasses(b, dp[b]);
        if (np[b] <= 0) {
            *why = "the screen planner gave no pass";
        }
        for (int j = 0; !*why && j < np[b]; j++) {
            if (!rd__flat_hw_key_ok(&dp[b][j].key)) {
                *why = "the planner's key not of the form";
            }
        }
    }
    if (!*why) {
        for (uint32_t b = 0; b < FH_BANDS; b++) {
            fhVerts(c, b, vm + 6u * b);
        }
        rhi_unmap_buffer(vb);
        vm = NULL;
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * dPitch + x] = fhLevel(y * c->w * 4u + x, 1u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            *why = "no command list";
        } else {
            rd__upload_textures(cl);
            RhiState ds[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
            const float sx = (float)c->w / (float)c->gsW, sy = (float)c->h / (float)c->gsH;
            const RdUniform frame = rd__frame_group_ex(
                c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)), (float)(2048u - (c->gsH >> 1)),
                1.0f / 16777216.0f, 1.0f, sx, sy);
            const RhiViewport vp = {0.0f, 0.0f, (float)c->w, (float)c->h, 0.0f, 1.0f};
            /* no texture read: the dummy at t1 and t2, as an untextured draw binds */
            RhiBinding bd[3];
            memset(bd, 0, sizeof(bd));
            bd[0].slot = 1;
            bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[0].texture = g_rd.dummy;
            bd[0].aspect = RHI_ASPECT_COLOR;
            bd[1].slot = 1;
            bd[1].type = RHI_BIND_SAMPLER;
            bd[1].sampler =
                rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
            bd[2].slot = 2;
            bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[2].texture = g_rd.dummy;
            bd[2].aspect = RHI_ASPECT_COLOR;
            const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
            if (!g.id || !frame.group.id) {
                *why = "no bind group";
            }
            for (int k = 0; k < 2; k++) {
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_COPY_DST);
                rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, dst[k], 0,
                                               (RhiRect){0, 0, c->w, c->h});
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_RENDER_TARGET);
                RhiRenderPassDesc p;
                memset(&p, 0, sizeof(p));
                p.color[0].texture = dst[k];
                p.color[0].load = RHI_LOAD_LOAD; /* the random destination */
                p.color[0].store = RHI_STORE_STORE;
                p.colorCount = 1;
                p.width = c->w;
                p.height = c->h;
                rhi_cmd_begin_render_pass(cl, &p);
                rhi_cmd_set_viewport(cl, &vp);
                for (uint32_t b = 0; !*why && b < FH_BANDS; b++) {
                    const uint32_t y0 = c->h * b / FH_BANDS, y1 = c->h * (b + 1u) / FH_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    rhi_cmd_set_vertex_buffer(cl, 0, vb,
                                              (uint64_t)(6u * b * sizeof(IcoSpriteVertex)));
                    for (int j = 0; j < np[b] && !*why; j++) {
                        IcoDrawCB cb;
                        fhCb(&cb, b, c, &dp[b][j], sabotage && k == 1);
                        const RhiPipeline pg = rd__get_pipeline(&dp[b][j].key);
                        const RdPipeKeyInt tw = rd__flat_hw_twin(&dp[b][j].key);
                        s_fh.testing = k == 1;
                        if (k == 1) {
                            rd__flat_hw_note(&dp[b][j].key, &cb);
                        }
                        if (!pg.id || (k == 1 && !rd__get_pipeline(&tw).id)) {
                            *why = "its pipelines missing";
                        } else {
                            rd__set_pipeline(cl, pg, &dp[b][j].key);
                            if (k == 1 && s_fh.pend) {
                                *why = "the twin's bind not taken";
                            }
                            rd__bind_uniform(cl, 0, frame);
                            rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                            rhi_cmd_set_bind_group(cl, 2, g);
                            rhi_cmd_draw(cl, 6, 0, 1);
                        }
                        s_fh.testing = s_fh.pend = false;
                    }
                }
                rhi_cmd_end_render_pass(cl);
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_COPY_SRC);
            }
            rhi_end_commands(cl);
            rhi_submit(cl);
            rhi_wait_idle();
        }
        uint32_t rp[2] = {0, 0};
        for (int k = 0; k < 2 && !*why; k++) {
            if (!rhi_readback_texture(dst[k], RHI_ASPECT_COLOR, back[k], backSize, &rp[k]) ||
                rp[k] < c->w * 4u || (size_t)rp[k] * c->h > backSize) {
                *why = "its readback failed";
            }
        }
        for (uint32_t i = 0; !*why && i < c->w * c->h && *bad < 0; i++) {
            const uint32_t x = i % c->w, y = i / c->w;
            memcpy(want, back[0] + (size_t)y * rp[0] + x * 4u, 4);
            memcpy(got, back[1] + (size_t)y * rp[1] + x * 4u, 4);
            if (memcmp(got, want, 4) != 0) {
                *bad = (int)i;
            }
        }
        if (!*why) {
            *texels += (uint64_t)c->w * c->h;
        }
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    if (vm) {
        rhi_unmap_buffer(vb);
    }
    rhi_wait_idle();
    for (int k = 0; k < 2; k++) {
        if (dst[k].id) {
            rhi_destroy_texture(dst[k]);
        }
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    if (vb.id) {
        rhi_destroy_buffer(vb);
    }
    free(back[0]);
    free(back[1]);
    return *why == NULL;
}

bool rd__flat_hw_selftest(void)
{
    s_fh.test = 0;
    s_fh.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !module().id || !wanted()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    s_fh.test = 2;
    static const FhCase cases[3] = {
        {"p4xl", 3040, 1440, 816, 448},
        {"pixel", 2366, 1080, 842, 448},
        {"2x", 1024, 896, 512, 448},
    };
    const bool sabotage = s_fh.env == 2;
    uint64_t texels = 0;
    const char *why = NULL;
    int bad = -1;
    uint32_t badCase = 0;
    uint8_t got[4] = {0}, want[4] = {0};
    for (uint32_t i = 0; i < 3u && !why && bad < 0; i++) {
        badCase = i;
        (void)fhRun(&cases[i], sabotage, &why, &bad, got, want, &texels);
    }
    /* the words carry no brackets: the tests read them up to the next ')' */
    if (!why && bad < 0) {
        s_fh.test = 1;
        snprintf(s_fh.words, sizeof(s_fh.words),
                 "passed: %llu texels the same at 3040x1440, 2366x1080 and 2x, five untextured "
                 "forms each",
                 (unsigned long long)texels);
        rd__log("flat: untextured screen draws by sprite_flat_ps (self-test: %llu texels the same "
                "at the Pixel 4 XL's 3040x1440, the Pixel's 2366x1080 and 2x, five forms each, "
                "the pause menu's dim the first%s): the same bytes",
                (unsigned long long)texels,
                g_rd.noDual ? ", through the two-pass blend's passes" : "");
    } else if (why) {
        snprintf(s_fh.words, sizeof(s_fh.words), "not run: %s, case %s", why, cases[badCase].name);
        rd__log("flat: self-test not run (%s, case %s): sprite_ps draws the untextured screen "
                "draws",
                why, cases[badCase].name);
    } else {
        const FhCase *c = &cases[badCase];
        snprintf(s_fh.words, sizeof(s_fh.words), "failed at texel %d of case %s", bad, c->name);
        rd__log("flat: self-test failed at texel %d (%u, %u) of case %s (%ux%u): "
                "%02X%02X%02X%02X for %02X%02X%02X%02X%s: sprite_ps draws the untextured screen "
                "draws",
                bad, (uint32_t)bad % c->w, (uint32_t)bad / c->w, c->name, c->w, c->h, got[0],
                got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                sabotage ? " (ICO_RD_FLAT_HW=sabotage)" : "");
    }
    stateNote();
    return s_fh.test == 1;
}
