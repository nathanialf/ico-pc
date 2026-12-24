/* rd_a1x_hw.c: a screen draw above 1x (the softening's SCENE into AA0) drawn by its
 * own entry, sprite_a1x_ps (rd_a1x_hw.h says what and why).
 *
 *   rd__a1x_hw_key_ok, rd__a1x_hw_flags_why  the gate, pure
 *   rd__a1x_hw_note   rd_pixel_plan.c rd__fill_draw_cb_extra: a textured draw
 *                      above 1x by sprite_ps counted, and noted where the gate
 *                      takes it
 *   rd__a1x_hw_turn   rd_pipeline.c rd__set_pipeline: the noted key's bind
 *                      turned to its twin
 *   rd__a1x_hw_selftest  the two modules compared byte for byte on the
 *                      device (the file's end)
 *
 * The modules are made here (rd__a1x_hw_init, from rd__lamps_init after
 * rd__gpu_init) into g_rd.fs[RD_FS_SPRITE_A1X] and, on a device without
 * dual-source blending, g_rd.fsNoDual[RD_FS_SPRITE_A1X] (rd_pipeline.c
 * pipelineDesc picks the second for a key with gs.nodual), a slot past the
 * name table's count (rd_internal.h RD_FS_SLOTS), as rd_reduce_hw.c's. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_a1x_hw.h"
#include "rd_a1x_form.h"       /* one entry a form: the turn's entry, the modules */
#include "rd_aa0_fixed.h"      /* the fixed taps' entries in the start-up set */
#include "rd_aa0_rows.h"       /* the column over its rows: its twins there too */
#include "rd_check_record.h"   /* the self-test's verdict kept between starts */
#include "rd_onepass_screen.h" /* RD_NODUAL_ONEPASS, rd__ops_lean_pipe */
#include "rd_replay.h"
#include "rd_soft_hw.h"      /* the key's form, a note's run */
#include "rd_start_checks.h" /* rd__above1x_now */
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_A1X_HW_WHY_COUNT] = {
    [RD_A1X_HW_WHY_NONE] = "drawn by sprite_a1x_ps",
    [RD_A1X_HW_WHY_OFF] = "off (ICO_RD_A1X_HW=0, the build's RD_A1X_HW_DEFAULT 0, the bench's "
                          "variant or the loss ladder)",
    [RD_A1X_HW_WHY_MODULE] = "no sprite_a1x_ps module in the shader table",
    [RD_A1X_HW_WHY_TEST] = "its self-test has not passed",
    [RD_A1X_HW_WHY_KEY] = "not a key of the form (a depth test or write, a mask, a stencil, an "
                          "alpha test's split, another build or format, a multisampled pass)",
    [RD_A1X_HW_WHY_FLAGS] = "a flag whose code sprite_a1x_ps leaves out (DATE, the planes, AA1)",
    [RD_A1X_HW_WHY_PIPE] = "its pipeline not made",
    [RD_A1X_HW_WHY_DRAW] = "noted, but its bind never came (another path drew it)",
};

const char *rd__a1x_hw_why_text(int why)
{
    return why >= 0 && why < RD_A1X_HW_WHY_COUNT ? kWhy[why] : "?";
}

/* notes waiting for their bind: a screen run's commands (each a note, the
 * two-pass blend's pair two), with room to spare; a longer run evicts its
 * oldest notes (counted as not drawn) and still binds the twin for the
 * notes it holds */
#define AH_PEND 32u

static struct {
    int env;   /* rd__a1x_hw_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint32_t replay; /* g_rd.replayCounter of rTaken, rSeen */
    uint32_t rTaken, rSeen;
    uint64_t taken, seen;
    int lastWhy;
    bool said[RD_A1X_HW_WHY_COUNT], firstSaid;
    char stateSaid[480];
    /* the self-test's own draw: noted and bound in turn */
    bool pend, testing;
    RdPipeKeyInt pendKey;
    int pendForm; /* its form's entry (rd_a1x_form.c) */

    /* the replay's notes waiting for their bind (rd__a1x_hw_turn): the
     * command that drew each (g_rdStoreOrd) and its pass's key */
    struct {
        bool live;
        uint32_t replay, ord;
        RdPipeKeyInt key;
        int form; /* the form's entry (rd_a1x_form.c), 0 sprite_a1x_ps */
    } q[AH_PEND];

    unsigned nextQ, nQ;
} s_ah = {.env = -1};

static struct {
    uint64_t taken, seen, why[RD_A1X_HW_WHY_COUNT];
} s_blk;

static int s_ahForce = -1; /* the bench's variant, kept apart from s_ah (init clears it) */

int rd__a1x_hw_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_A1X_HW"); /* the tests only: no config key */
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
    if (s_ah.lost > 0) {
        return false;
    }
    if (s_ahForce >= 0) {
        return s_ahForce == 1;
    }
    return s_ah.env >= 1 || (s_ah.env < 0 && RD_A1X_HW_DEFAULT);
}

static RhiShader module(void)
{
    return g_rd.noDual ? g_rd.fsNoDual[RD_FS_SPRITE_A1X] : g_rd.fs[RD_FS_SPRITE_A1X];
}

static void stateNote(void);

void rd__a1x_hw_force(int v)
{
    s_ahForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

bool rd__a1x_hw_key_ok(const RdPipeKeyInt *k)
{
    /* the softening composite's form (rd_soft_hw.c): sprite_ps's plain
     * build or its plain _nodual pass, any fixed-function blend, no depth
     * or Z ALWAYS without a write, the colour mask whole or the two-pass
     * blend's pair, RGBA8, single-sampled triangles of a screen program,
     * no DATE, stencil or AFAIL split: the twin changes the fragment module
     * alone and every fixed-function state stays the key's */
    return k != NULL && rd__soft_hw_key_ok(k);
}

bool rd__a1x_hw_wanted_draw(uint32_t mode0)
{
    return (mode0 & ((uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_ABOVE1X)) ==
           ((uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_ABOVE1X);
}

int rd__a1x_hw_flags_why(uint32_t mode0)
{
    return !rd__a1x_hw_wanted_draw(mode0) || (mode0 & RD_A1X_HW_HELD) != 0u ? RD_A1X_HW_WHY_FLAGS
                                                                            : RD_A1X_HW_WHY_NONE;
}

RdPipeKeyInt rd__a1x_hw_twin(const RdPipeKeyInt *general)
{
    RdPipeKeyInt k = *general;
    k.fs = RD_FS_SPRITE_A1X;
    return k;
}

RdPipeKeyInt rd__a1x_hw_twin_fs(const RdPipeKeyInt *general, RdFsId fs)
{
    RdPipeKeyInt k = *general;
    k.fs = (uint8_t)fs;
    return k;
}

/* the twins of the form entries play binds (rd_a1x_form.c): the loads and
   pairs where the forms are asked, the fixed taps where they are */
static uint32_t formKeys(RdPipeKeyInt *out, uint32_t max, uint32_t n, const RdPipeKeyInt *k)
{
    for (int f = RD_A1XF_LOADS; f < RD_A1XF_COUNT; f++) {
        const bool want = f == RD_A1XF_LOADS || f == RD_A1XF_PAIRS ? rd__a1x_form_asked()
                          : f >= RD_A1XF_COL8                      ? rd__aa0_rows_asked()
                          : f >= RD_A1XF_FIX240                    ? rd__aa0_fixed_asked()
                                                                   : false;
        const RhiShader m =
            g_rd.noDual ? g_rd.fsNoDual[rd__a1x_form_fs(f)] : g_rd.fs[rd__a1x_form_fs(f)];
        if (want && m.id) {
            const RdPipeKeyInt t = rd__a1x_hw_twin_fs(k, rd__a1x_form_fs(f));
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

uint32_t rd__a1x_hw_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!module().id || !wanted() || !rd__above1x_now()) {
        return n;
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        if (!g_rd.noDual || out[i].gs.nodual) {
            if (rd__a1x_hw_key_ok(&out[i])) {
                const RdPipeKeyInt t = rd__a1x_hw_twin(&out[i]);
                n = rd__add_pipe_key(out, max, n, &t);
                n = formKeys(out, max, n, &out[i]);
            }
            continue;
        }
        /* the passes the two-pass blend draws of the key (as rd__soft_hw_keys) */
        RdDrawPass in, ex[4];
        memset(&in, 0, sizeof(in));
        in.key = out[i];
        const int m = rd__expand_no_dual(&in, 1, ex);
        for (int j = 0; j < m; j++) {
            if (rd__a1x_hw_key_ok(&ex[j].key)) {
                const RdPipeKeyInt t = rd__a1x_hw_twin(&ex[j].key);
                n = rd__add_pipe_key(out, max, n, &t);
                n = formKeys(out, max, n, &ex[j].key);
            }
        }
    }
    return n;
}

bool rd__a1x_hw_on(void)
{
    return module().id && wanted() && s_ah.test == 1;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void kept(int why)
{
    s_ah.lastWhy = why;
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_A1X_HW_WHY_OFF && !s_ah.said[why]) {
        s_ah.said[why] = true;
        rd__log("a1x: a screen draw above 1x kept sprite_ps: %s (frame %u, command %u; "
                "reported once for this reason)",
                kWhy[why], g_rd.replayCounter, g_rdStoreOrd);
    }
}

void rd__a1x_hw_note(const RdPipeKeyInt *key, const struct IcoDrawCB *cb)
{
    if (!key || !cb || key->fs != RD_FS_SPRITE || !rd__a1x_hw_wanted_draw(cb->mode[0])) {
        return; /* not sprite_ps's plain build, or not a textured draw above 1x */
    }
    if (s_ah.testing) {
        s_ah.pend = true; /* the self-test's own arm: drawn by the twin */
        s_ah.pendKey = *key;
        s_ah.pendForm = RD_A1XF_GENERAL; /* its arms compare sprite_a1x_ps itself */
        return;
    }
    if (s_ah.replay != g_rd.replayCounter) {
        s_ah.replay = g_rd.replayCounter;
        s_ah.rTaken = s_ah.rSeen = 0;
        for (unsigned i = 0; i < AH_PEND; i++) {
            if (s_ah.q[i].live) {
                kept(RD_A1X_HW_WHY_DRAW); /* an earlier replay's note never bound */
                s_ah.q[i].live = false;
            }
        }
        s_ah.nQ = 0;
    }
    s_ah.rSeen++;
    s_ah.seen++;
    blkAdd(&s_blk.seen, 1);
    int why = RD_A1X_HW_WHY_NONE;
    if (!wanted()) {
        why = RD_A1X_HW_WHY_OFF;
    } else if (!module().id) {
        why = RD_A1X_HW_WHY_MODULE;
    } else if (s_ah.test != 1) {
        why = RD_A1X_HW_WHY_TEST;
    } else if (g_rd.passSamples > 1 || !rd__a1x_hw_key_ok(key)) {
        why = RD_A1X_HW_WHY_KEY; /* rd__get_pipeline would turn it multisampled */
    } else {
        why = rd__a1x_hw_flags_why(cb->mode[0]);
    }
    if (why != RD_A1X_HW_WHY_NONE) {
        kept(why);
        return;
    }
    /* noted: the bind of this command's pass draws it (rd__a1x_hw_turn) */
    const unsigned at = s_ah.nextQ;
    s_ah.nextQ = (s_ah.nextQ + 1u) % AH_PEND;
    if (s_ah.q[at].live) {
        kept(RD_A1X_HW_WHY_DRAW); /* an older note never bound (or a run longer than the ring) */
        s_ah.nQ--;
    }
    s_ah.q[at].live = true;
    s_ah.q[at].replay = g_rd.replayCounter;
    s_ah.q[at].ord = g_rdStoreOrd;
    s_ah.q[at].key = *key;
    s_ah.q[at].form = rd__a1x_form_current();
    s_ah.nQ++;
}

RhiPipeline rd__a1x_hw_turn(RhiPipeline p, const RdPipeKeyInt *k)
{
    if (!p.id || !k || k->fs != RD_FS_SPRITE) {
        return p;
    }
    if (s_ah.testing) {
        if (!s_ah.pend || memcmp(&s_ah.pendKey, k, sizeof(*k)) != 0) {
            return p;
        }
        s_ah.pend = false;
        const RdPipeKeyInt t = rd__a1x_hw_twin_fs(k, rd__a1x_form_fs(s_ah.pendForm));
        const RhiPipeline tp = rd__get_pipeline(&t);
        return tp.id ? tp : p;
    }
    if (!s_ah.nQ) {
        return p;
    }
    /* every note of this bind's commands with this pass's key: a run's
     * joined commands draw in its one draw (rd_soft_hw.h
     * rd__soft_hw_run_holds) */
    uint32_t hits = 0;
    int form = -1; /* the first hit's form: a run's commands are one draw */
    for (unsigned i = 0; i < AH_PEND; i++) {
        if (s_ah.q[i].live && s_ah.q[i].replay == g_rd.replayCounter &&
            rd__soft_hw_run_holds(s_ah.q[i].ord, g_rdDrawOwner, g_rdStoreOrd) &&
            memcmp(&s_ah.q[i].key, k, sizeof(*k)) == 0) {
            s_ah.q[i].live = false;
            s_ah.nQ--;
            hits++;
            form = form < 0 ? s_ah.q[i].form : (form == s_ah.q[i].form ? form : 0);
        }
    }
    if (!hits) {
        return p;
    }
    const RdPipeKeyInt t = rd__a1x_hw_twin_fs(k, rd__a1x_form_fs(form < 0 ? 0 : form));
    const RhiPipeline tp = rd__ops_lean_pipe(&t); /* a one-pass key's in the background */
    if (!tp.id) {
        for (uint32_t i = 0; i < hits; i++) {
            kept(RD_A1X_HW_WHY_PIPE);
        }
        return p;
    }
    s_ah.rTaken += hits;
    s_ah.taken += hits;
    blkAdd(&s_blk.taken, hits);
    if (!s_ah.firstSaid) {
        s_ah.firstSaid = true;
        rd__log("a1x: a screen draw above 1x drawn by sprite_a1x_ps, frame %u (command %u; "
                "reported once)",
                g_rd.replayCounter, g_rdDrawOwner ? g_rdDrawOwner - 1u : g_rdStoreOrd);
    }
    return tp;
}

static void stateNote(void)
{
    char line[sizeof(s_ah.stateSaid)];
    char lostWords[192];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
             "settings",
             s_ah.lost, s_ah.lost == 1 ? "" : "s", s_ah.lost);
    const char *how = s_ah.lost > 0    ? lostWords
                      : s_ahForce == 0 ? "the bench's variant: off"
                      : s_ahForce == 1 ? "the bench's variant: on"
                      : s_ah.env == 0  ? "ICO_RD_A1X_HW=0"
                      : s_ah.env == 1  ? "ICO_RD_A1X_HW=1"
                      : s_ah.env == 2
                          ? "ICO_RD_A1X_HW=sabotage"
                          : (RD_A1X_HW_DEFAULT ? "the build's default" : "RD_A1X_HW_DEFAULT 0");
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!module().id) {
        snprintf(line, sizeof(line), "off (%s): %s", how,
                 !g_rd.hasDevice ? "no device"
                                 : "no sprite_a1x_ps module in the shader table; sprite_ps "
                                   "draws them");
    } else if (s_ah.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_ah.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_ah.words[0] ? s_ah.words : "not run yet");
    }
    if (strcmp(line, s_ah.stateSaid) != 0) {
        snprintf(s_ah.stateSaid, sizeof(s_ah.stateSaid), "%s", line);
        rd__log("a1x: screen draws above 1x (the softening's SCENE into AA0) by their own entry "
                "(sprite_a1x_ps, sprite_ps without DATE, the GS's levels and the fades fold): %s",
                line);
    }
}

void rd__a1x_hw_init(void)
{
    rd__a1x_hw_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_ah, 0, sizeof(s_ah));
    memset(&s_blk, 0, sizeof(s_blk));
    s_ah.env = rd__a1x_hw_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_ah.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_ah.lost = s_ah.lost > 0 ? s_ah.lost : 0;
    /* every backend whose shader table holds the module (the self-test
     * decides); the dual-source build where the device blends so, else the
     * _nodual one (rd_core.c sets g_rd.noDual from the same limit after this
     * init: read the limit here) */
    if (g_rd.hasDevice && wanted()) {
        if (rhi_limits()->dualSourceBlend) {
            if (g_rd.fs[RD_FS_SPRITE].id && ico_find_shader(RD_A1X_HW_NAME)) {
                g_rd.fs[RD_FS_SPRITE_A1X] = rd__make_shader(RD_A1X_HW_NAME);
            }
        } else if (ico_find_shader(RD_A1X_HW_NAME_NODUAL)) {
            g_rd.fsNoDual[RD_FS_SPRITE_A1X] = rd__make_shader(RD_A1X_HW_NAME_NODUAL);
        }
    }
    rd__a1x_form_init(); /* the form entries (rd_a1x_form.c) */
    stateNote();
}

void rd__a1x_hw_shutdown(void)
{
    rd__a1x_form_shutdown();
    if (g_rd.hasDevice && g_rd.fs[RD_FS_SPRITE_A1X].id) {
        rhi_destroy_shader(g_rd.fs[RD_FS_SPRITE_A1X]);
    }
    if (g_rd.hasDevice && g_rd.fsNoDual[RD_FS_SPRITE_A1X].id) {
        rhi_destroy_shader(g_rd.fsNoDual[RD_FS_SPRITE_A1X]);
    }
    g_rd.fs[RD_FS_SPRITE_A1X] = (RhiShader){0};
    g_rd.fsNoDual[RD_FS_SPRITE_A1X] = (RhiShader){0};
}

int rd__a1x_hw_test_state(const char **words)
{
    if (words) {
        *words = s_ah.words[0] ? s_ah.words : "not run";
    }
    return s_ah.test;
}

void rd__a1x_hw_counts(uint64_t *taken, uint64_t *seen, int *lastWhy)
{
    *taken = s_ah.taken;
    *seen = s_ah.seen;
    *lastWhy = s_ah.lastWhy;
}

void rd__a1x_hw_replay(uint32_t *taken, uint32_t *seen)
{
    const bool now = s_ah.replay == g_rd.replayCounter;
    *taken = now ? s_ah.rTaken : 0u;
    *seen = now ? s_ah.rSeen : 0u;
}

void rd__a1x_hw_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_A1X_HW_WHY_COUNT];
    for (int i = 0; i < RD_A1X_HW_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[768] = "";
    size_t at = 0;
    for (int i = 1; i < RD_A1X_HW_WHY_COUNT; i++) {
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
            "window: a1x: %llu screen draws above 1x by sprite_a1x_ps of %llu, %llu kept on "
            "sprite_ps%s%s\n",
            (unsigned long long)taken, (unsigned long long)seen,
            (unsigned long long)(seen > taken ? seen - taken : 0u), why, at ? ")" : "");
}

/* ------------------------------------------------------------ the self-test
 * Five forms of a textured sprite above 1x drawn both ways (sprite_ps
 * through the screen planner's passes for the form's state on this device,
 * sprite_a1x_ps through their twins and the real note and turn) from a
 * random RGBA8 source at the case's scene size into a random destination at
 * scale 1 (an AA0-sized work buffer), read back and compared byte for byte.
 * Each form is a band of rows with its DrawCB and its steps word (DrawCB
 * scale.w, step32x * 4096 + step32y: source texels a target texel times
 * 32, as rd_fx_plan.c rd__a1x_sprite_steps gives it):
 *   0  postAaDownsample's: MODULATE, TCC, PABE, the area box by loads, the
 *      TEXA clamps (no blend)
 *   1  the same with DF_A1X_PAIRS: the box's x by bilinear pairs
 *   2  nearest DECAL with FBA, the box
 *   3  the B-spline (both axes under half a texel: steps 12)
 *   4  MODULATE with an alpha test GREATER 50 and a TEXA word, over a LERP As
 *      blend, the box
 * The cases:
 *   p4xl  the Pixel 4 XL's SCENE 3040 x 1440 into 408 x 224
 *   2x    1696 x 896 into 424 x 224 */
#define AH_BANDS 5u

static uint8_t ahLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

typedef struct AhCase {
    const char *name;
    uint32_t w, h;   /* the target's texels (scale 1: its GS frame too) */
    uint32_t sw, sh; /* the source's texels */
} AhCase;

static const struct {
    uint32_t flags;
    uint8_t blend; /* RdBlend, RD_BLEND_COUNT: ABE off */
    uint8_t rgba[4];
    uint32_t texa, atst, aref;
    bool box;
} kAhBand[AH_BANDS] = {
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA | ICO_DF_TEXA_CLAMP_S | ICO_DF_TEXA_CLAMP_T,
     RD_BLEND_COUNT,
     {128, 128, 128, 128},
     0,
     0,
     0,
     true},
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA | ICO_DF_TEXA_CLAMP_S | ICO_DF_TEXA_CLAMP_T |
         ICO_DF_A1X_PAIRS,
     RD_BLEND_COUNT,
     {128, 128, 128, 128},
     0,
     0,
     0,
     true},
    {ICO_DF_TEXTURED | ICO_DF_DECAL | ICO_DF_FBA | ICO_DF_NEAREST,
     RD_BLEND_COUNT,
     {150, 90, 200, 77},
     0,
     0,
     0,
     true},
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA, RD_BLEND_COUNT, {100, 180, 40, 90}, 0, 0, 0, false},
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA, RD_BLEND_LERP_AS, {64, 64, 64, 200}, 0x81, 6u, 50u, true},
};

/* band b's state as the screen planner sees it (TME on, PABE as
 * postAaDownsample's, Z ALWAYS without a write, no depth) and its passes */
static int ahPasses(uint32_t b, RdDrawPass out[4])
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.texEnabled = 1;
    s.ds.abe = kAhBand[b].blend < RD_BLEND_COUNT ? 1 : 0;
    s.ds.blend = kAhBand[b].blend < RD_BLEND_COUNT ? kAhBand[b].blend : RD_BLEND_LERP_FIX;
    s.ds.blendFix = 128;
    s.ds.pabe = b == 0u || b == 1u ? 1 : 0;
    s.ds.colclamp = 1;
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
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

static void ahCb(IcoDrawCB *cb, uint32_t b, const AhCase *c, const RdDrawPass *dp, bool sabotage)
{
    memset(cb, 0, sizeof(*cb));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kAhBand[b].rgba[k];
    }
    cb->mode[0] = kAhBand[b].flags | ICO_DF_ABOVE1X | dp->flags;
    if (sabotage && b == 0) {
        cb->mode[0] |= ICO_DF_FBA; /* every texel's alpha with its MSB set */
    }
    cb->mode[1] = kAhBand[b].texa; /* TEXFMT RGBA32 (0) */
    cb->mode[2] = kAhBand[b].atst ? (kAhBand[b].atst | (1u << 8)) : dp->modeZ;
    cb->mode[3] = kAhBand[b].atst ? kAhBand[b].aref : dp->aref;
    cb->blend[0] = rd__alpha_register(kAhBand[b].blend < RD_BLEND_COUNT ? kAhBand[b].blend
                                                                        : RD_BLEND_LERP_FIX);
    cb->blend[1] = dp->fix;
    cb->blend[2] = 1u;
    cb->tex[0] = (float)c->sw;
    cb->tex[1] = (float)c->sh;
    cb->tex[2] = 1.0f / (float)c->sw;
    cb->tex[3] = 1.0f / (float)c->sh;
    cb->scale[0] = 1.0f; /* the target: a work buffer at scale 1 */
    cb->scale[1] = 1.0f;
    const uint32_t sx = (uint32_t)((32.0 * c->sw) / c->w + 0.5);
    const uint32_t sy = (uint32_t)((32.0 * c->sh) / c->h + 0.5);
    cb->scale[3] = kAhBand[b].box ? (float)(sx * 4096u + sy) : (float)(12u * 4096u + 12u);
}

/* the sprite over the target's frame, UVs over the whole source in texels */
static void ahVerts(const AhCase *c, uint32_t b, IcoSpriteVertex v[6])
{
    const uint32_t ox = 2048u - (c->w >> 1), oy = 2048u - (c->h >> 1);
    const uint16_t x0 = (uint16_t)(16u * ox), y0 = (uint16_t)(16u * oy);
    const uint16_t x1 = (uint16_t)(16u * (ox + c->w)), y1 = (uint16_t)(16u * (oy + c->h));
    const float u1 = (float)c->sw, v1 = (float)c->sh;
    const uint16_t px[6] = {x0, x1, x0, x1, x1, x0};
    const uint16_t py[6] = {y0, y0, y1, y0, y1, y1};
    const float pu[6] = {0.0f, u1, 0.0f, u1, u1, 0.0f};
    const float pv[6] = {0.0f, 0.0f, v1, 0.0f, v1, v1};
    for (int i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = px[i];
        v[i].y = py[i];
        memcpy(v[i].rgba, kAhBand[b].rgba, 4);
        v[i].u = pu[i];
        v[i].v = pv[i];
    }
}

static bool ahRun(const AhCase *c, bool sabotage, const char **why, int *bad, uint8_t got[4],
                  uint8_t want[4], uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (c->w * 4u + a - 1u) / a * a, sPitch = (c->sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * c->h, sBytes = (uint64_t)sPitch * c->sh;
    RhiTexture src = rhi_create_texture(
        &(RhiTextureDesc){c->sw, c->sh, 1, fmt, usage, "rd a1x hw test source", 0});
    RhiTexture dst[2];
    for (int k = 0; k < 2; k++) {
        dst[k] =
            rhi_create_texture(&(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd a1x hw test", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd a1x hw test"});
    RhiBuffer vb =
        rhi_create_buffer(&(RhiBufferDesc){AH_BANDS * 6u * sizeof(IcoSpriteVertex), RHI_BUF_VERTEX,
                                           RHI_MEM_UPLOAD, "rd a1x hw test corners"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    IcoSpriteVertex *vm = vb.id ? (IcoSpriteVertex *)rhi_map_buffer(vb) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[2] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize)};
    *why = NULL;
    *bad = -1;
    RdDrawPass dp[AH_BANDS][4];
    int np[AH_BANDS];
    if (!src.id || !dst[0].id || !dst[1].id || !m || !vm || !back[0] || !back[1]) {
        *why = "no memory for its textures";
    }
    for (uint32_t b = 0; !*why && b < AH_BANDS; b++) {
        np[b] = ahPasses(b, dp[b]);
        if (np[b] <= 0) {
            *why = "the screen planner gave no pass";
        }
        for (int j = 0; !*why && j < np[b]; j++) {
            if (!rd__a1x_hw_key_ok(&dp[b][j].key)) {
                *why = "the planner's key not of the form";
            }
        }
    }
    if (!*why) {
        for (uint32_t b = 0; b < AH_BANDS; b++) {
            ahVerts(c, b, vm + 6u * b);
        }
        rhi_unmap_buffer(vb);
        vm = NULL;
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * dPitch + x] = ahLevel(y * c->w * 4u + x, 1u);
            }
        }
        for (uint32_t y = 0; y < c->sh; y++) {
            for (uint32_t x = 0; x < c->sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = ahLevel(y * c->sw * 4u + x, 2u);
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
            RhiState ss = RHI_STATE_UNDEFINED, ds[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, dBytes, sPitch, src, 0,
                                           (RhiRect){0, 0, c->sw, c->sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            const RdUniform frame = rd__frame_group_ex(c->w, c->h, (float)(2048u - (c->w >> 1)),
                                                       (float)(2048u - (c->h >> 1)),
                                                       1.0f / 16777216.0f, 1.0f, 1.0f, 1.0f);
            const RhiViewport vp = {0.0f, 0.0f, (float)c->w, (float)c->h, 0.0f, 1.0f};
            RhiBinding bd[3];
            memset(bd, 0, sizeof(bd));
            bd[0].slot = 1;
            bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[0].texture = src;
            bd[0].aspect = RHI_ASPECT_COLOR;
            bd[1].slot = 1;
            bd[1].type = RHI_BIND_SAMPLER;
            bd[1].sampler =
                rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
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
                p.color[0].load = RHI_LOAD_LOAD;
                p.color[0].store = RHI_STORE_STORE;
                p.colorCount = 1;
                p.width = c->w;
                p.height = c->h;
                rhi_cmd_begin_render_pass(cl, &p);
                rhi_cmd_set_viewport(cl, &vp);
                for (uint32_t b = 0; !*why && b < AH_BANDS; b++) {
                    const uint32_t y0 = c->h * b / AH_BANDS, y1 = c->h * (b + 1u) / AH_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    rhi_cmd_set_vertex_buffer(cl, 0, vb,
                                              (uint64_t)(6u * b * sizeof(IcoSpriteVertex)));
                    for (int j = 0; j < np[b] && !*why; j++) {
                        IcoDrawCB cb;
                        ahCb(&cb, b, c, &dp[b][j], sabotage && k == 1);
                        const RhiPipeline pg = rd__get_pipeline(&dp[b][j].key);
                        const RdPipeKeyInt tw = rd__a1x_hw_twin(&dp[b][j].key);
                        s_ah.testing = k == 1;
                        if (k == 1) {
                            rd__a1x_hw_note(&dp[b][j].key, &cb);
                        }
                        if (!pg.id || (k == 1 && !rd__get_pipeline(&tw).id)) {
                            *why = "its pipelines missing";
                        } else {
                            rd__set_pipeline(cl, pg, &dp[b][j].key);
                            if (k == 1 && s_ah.pend) {
                                *why = "the twin's bind not taken";
                            }
                            rd__bind_uniform(cl, 0, frame);
                            rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                            rhi_cmd_set_bind_group(cl, 2, g);
                            rhi_cmd_draw(cl, 6, 0, 1);
                        }
                        s_ah.testing = s_ah.pend = false;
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
    if (src.id) {
        rhi_destroy_texture(src);
    }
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

bool rd__a1x_hw_selftest(void)
{
    s_ah.test = 0;
    s_ah.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !module().id || !wanted()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    s_ah.test = 2;
    /* the record (rd_check_record.h): fixed cases, so the blend's form alone */
    const char *ckIn = g_rd.noDual ? "two-pass blend" : "dual-source blend";
    const int ckRec = rd__ckr_front("a1x", ckIn, s_ah.words, sizeof(s_ah.words), NULL, 0);
    if (ckRec != RD_CKR_RUN) {
        s_ah.test = ckRec == RD_CKR_PASSED ? 1 : 2;
        stateNote();
        return s_ah.test == 1;
    }
    static const AhCase cases[2] = {
        {"p4xl", 408, 224, 3040, 1440},
        {"2x", 424, 224, 1696, 896},
    };
    for (uint32_t b = 0; b < AH_BANDS; b++) {
        if (rd__a1x_hw_flags_why(kAhBand[b].flags | ICO_DF_ABOVE1X) != RD_A1X_HW_WHY_NONE) {
            snprintf(s_ah.words, sizeof(s_ah.words), "not run: band %u refused by the gate", b);
            stateNote();
            return false;
        }
    }
    const bool sabotage = s_ah.env == 2;
    uint64_t texels = 0;
    const char *why = NULL;
    int bad = -1;
    uint32_t badCase = 0;
    uint8_t got[4] = {0}, want[4] = {0};
    for (uint32_t i = 0; i < 2u && !why && bad < 0; i++) {
        badCase = i;
        (void)ahRun(&cases[i], sabotage, &why, &bad, got, want, &texels);
    }
    /* the words carry no brackets: the tests read them up to the next ')' */
    if (!why && bad < 0) {
        s_ah.test = 1;
        snprintf(s_ah.words, sizeof(s_ah.words),
                 "passed: %llu texels the same from 3040x1440 and 1696x896, five forms each, the "
                 "box by loads and by pairs among them",
                 (unsigned long long)texels);
        rd__log(
            "a1x: screen draws above 1x by sprite_a1x_ps (self-test: %llu texels the same "
            "from the Pixel 4 XL's 3040x1440 and 2x into AA0-sized targets, five forms each%s): "
            "the same bytes",
            (unsigned long long)texels, g_rd.noDual ? ", through the two-pass blend's passes" : "");
    } else if (why) {
        snprintf(s_ah.words, sizeof(s_ah.words), "not run: %s, case %s", why, cases[badCase].name);
        rd__log("a1x: self-test not run (%s, case %s): sprite_ps draws the screen draws above 1x",
                why, cases[badCase].name);
    } else {
        const AhCase *c = &cases[badCase];
        snprintf(s_ah.words, sizeof(s_ah.words), "failed at texel %d of case %s", bad, c->name);
        rd__log("a1x: self-test failed at texel %d (%u, %u) of case %s (%ux%u): "
                "%02X%02X%02X%02X for %02X%02X%02X%02X%s: sprite_ps draws the screen draws above "
                "1x",
                bad, (uint32_t)bad % c->w, (uint32_t)bad / c->w, c->name, c->w, c->h, got[0],
                got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                sabotage ? " (ICO_RD_A1X_HW=sabotage)" : "");
    }
    if (s_ah.test == 1 || strncmp(s_ah.words, "failed", 6) == 0) {
        rd__ckr_keep("a1x", ckIn, s_ah.test == 1, "-");
    }
    stateNote();
    return s_ah.test == 1;
}
