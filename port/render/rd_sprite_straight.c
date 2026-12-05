/* rd_sprite_straight.c: the full-picture screen sprites, the softening in
 * the reduction and the present by straight-line entries, one a per-draw
 * case (rd_sprite_straight.h says what, why and how exact;
 * port/shaders/sprite_straight.hlsl, blit_straight.hlsl).
 *
 *   rd__sstr_case, rd__sstr_fold_case, rd__sstr_blit_case  the gates, pure
 *   rd__sstr_note   rd_pixel_plan.c rd__fill_draw_cb_extra: a screen draw's
 *                   case, kept for its bind
 *   rd__sstr_turn   rd_pipeline.c rd__set_pipeline: a lean entry's bind
 *                   turned to the case's entry
 *   rd__sstr_fold_pipe, rd__sstr_blit_pipe  rd_soft_fold.c, rd_present.c
 *   rd__sstr_selftest  the references against the entries, byte for byte
 *                   (the file's end)
 *
 * The modules are made by the self-tests (nothing of this file exists on
 * the device before them) into g_rd.fs[RD_FS_SSTR_TEX + c] and, on a device
 * without dual-source blending, g_rd.fsNoDual[...] (rd_pipeline.c
 * pipelineDesc picks the second for a key with gs.nodual), slots past the
 * name table's count (rd_internal.h RD_FS_SLOTS). */
#include "rd_sprite_straight.h"

#include <stdio.h>
#include "rd_float_shadow.h" /* sprite_float_date_gt_ps: its self-test arm, the turn after this one */
#include <stdlib.h>
#include <string.h>

#include "rd_nodiscard.h"      /* RD_NODUAL_ON */
#include "rd_onepass.h"        /* RD_NODUAL_ONEPASS */
#include "rd_onepass_screen.h" /* rd__ops_lean_pipe */
#include "rd_reduce_hw.h"      /* rd__reduce_hw_window: the reduction's own run */
#include "rd_replay.h"
#include "rd_soft_fold.h" /* rd__soft_fold_key: the reference's key */
#include "rd_soft_hw.h"   /* rd__soft_hw_run_holds: a run's commands */
#include "rd_snap_tile.h" /* rd__snap_tile_comp_turn */
#include "shader_consts.h"
#include "shaders_gen.h"

_Static_assert(RD_FS_SSTR_BLIT_TONE - RD_FS_SSTR_TEX + 1 == RD_SSTR_FOLD_ONE_FADES &&
                   RD_FS_SSTR_TEX_FADES - RD_FS_SSTR_FOLD_ONE_FADES + 1 ==
                       RD_SSTR_COUNT - RD_SSTR_FOLD_ONE_FADES,
               "one slot an entry, in the entries' order (the fades cases' block apart)");

static const char *const kWhy[RD_SSTR_WHY_COUNT] = {
    [RD_SSTR_WHY_NONE] = "drawn by its straight-line entry",
    [RD_SSTR_WHY_OFF] = ("off (ICO_RD_SPRITE_STRAIGHT=0, the build's RD_SPRITE_STRAIGHT_DEFAULT 0, "
                         "the bench's variant or the loss ladder)"),
    [RD_SSTR_WHY_TEST] = "its self-test has not passed",
    [RD_SSTR_WHY_CASE] = "its DrawCB not one of the built cases",
    [RD_SSTR_WHY_MIXED] = "its run's commands of different cases",
    [RD_SSTR_WHY_PIPE] = "its pipeline not made",
};

typedef struct SstrEntry {
    const char *name; /* the module (the _nodual twin adds "_nodual") */
    bool dual, nodual;
    int group;
    int test;
} SstrEntry;

static const SstrEntry kEntry[RD_SSTR_COUNT] = {
    [RD_SSTR_TEX] = {"sprite_straight_tex_ps", true, true, RD_SSTR_G_TEX, RD_SSTR_T_SPRITE},
    [RD_SSTR_TEX_FIX] = {"sprite_straight_tex_fix_ps", true, true, RD_SSTR_G_TEX_FIX,
                         RD_SSTR_T_SPRITE},
    [RD_SSTR_DATE_GT] = {"sprite_straight_date_gt_ps", true, true, RD_SSTR_G_SHADOW,
                         RD_SSTR_T_SPRITE},
    [RD_SSTR_DATE_GT_ASF] = {"sprite_straight_date_gt_asf_ps", false, true, RD_SSTR_G_SHADOW,
                             RD_SSTR_T_SPRITE},
    [RD_SSTR_FLAT] = {"sprite_straight_flat_ps", true, true, RD_SSTR_G_FLAT, RD_SSTR_T_SPRITE},
    [RD_SSTR_FLAT_FIX] = {"sprite_straight_flat_fix_ps", true, true, RD_SSTR_G_FLAT,
                          RD_SSTR_T_SPRITE},
    [RD_SSTR_FLAT_ASF] = {"sprite_straight_flat_asf_ps", false, true, RD_SSTR_G_FLAT,
                          RD_SSTR_T_SPRITE},
    [RD_SSTR_FOLD_ONE] = {"soft_fold_one_ps", true, false, RD_SSTR_G_FOLD, RD_SSTR_T_FOLD},
    [RD_SSTR_FOLD_TWO] = {"soft_fold_two_ps", true, false, RD_SSTR_G_FOLD, RD_SSTR_T_FOLD},
    [RD_SSTR_BLIT] = {"blit_copy_ps", true, false, RD_SSTR_G_BLIT, RD_SSTR_T_BLIT},
    [RD_SSTR_BLIT_TONE] = {"blit_copy_tone_ps", true, false, RD_SSTR_G_BLIT, RD_SSTR_T_BLIT},
    [RD_SSTR_FOLD_ONE_FADES] = {"soft_fold_one_fades_ps", true, false, RD_SSTR_G_FOLD,
                                RD_SSTR_T_FOLD},
    [RD_SSTR_FOLD_TWO_FADES] = {"soft_fold_two_fades_ps", true, false, RD_SSTR_G_FOLD,
                                RD_SSTR_T_FOLD},
    [RD_SSTR_TEX_FADES] = {"sprite_straight_tex_fades_ps", true, true, RD_SSTR_G_TEX_FADES,
                           RD_SSTR_T_FADES},
};

static const char *const kTag[RD_SSTR_G_COUNT] = {
    [RD_SSTR_G_TEX] = "reduce",
    [RD_SSTR_G_TEX_FIX] = "softcomp",
    [RD_SSTR_G_SHADOW] = "shadow",
    [RD_SSTR_G_FLAT] = "flat",
    [RD_SSTR_G_FOLD] = "fold",
    [RD_SSTR_G_BLIT] = "present",
    [RD_SSTR_G_TEX_FADES] = "reducefades",
};

static const char *const kWhat[RD_SSTR_G_COUNT] = {
    [RD_SSTR_G_TEX] = "the reduction and the shadow levels by sprite_straight_tex_ps",
    [RD_SSTR_G_TEX_FIX] = "the softening's composites by sprite_straight_tex_fix_ps",
    [RD_SSTR_G_SHADOW] = "the shadow composites by sprite_straight_date_gt_ps",
    [RD_SSTR_G_FLAT] = "the untextured sprites by sprite_straight_flat_ps",
    [RD_SSTR_G_FOLD] = "the softening in the reduction by soft_fold_one_ps and soft_fold_two_ps",
    [RD_SSTR_G_BLIT] = "the present by blit_copy_ps",
    [RD_SSTR_G_TEX_FADES] = "the reduction with the fades fold by sprite_straight_tex_fades_ps",
};

static const char *const kTestWhat[RD_SSTR_T_COUNT] = {"sprite", "fold", "present",
                                                       "reduction with the fades fold"};

/* a self-test of screen sprites (sprRun; _nodual twins without dual-source
   blending) */
static bool spriteTest(int t)
{
    return t == RD_SSTR_T_SPRITE || t == RD_SSTR_T_FADES;
}

const char *rd__sstr_why_text(int why)
{
    return why >= 0 && why < RD_SSTR_WHY_COUNT ? kWhy[why] : "?";
}

const char *rd__sstr_name(int c)
{
    return c >= 0 && c < RD_SSTR_COUNT ? kEntry[c].name : "?";
}

int rd__sstr_group(int c)
{
    return c >= 0 && c < RD_SSTR_COUNT ? kEntry[c].group : 0;
}

const char *rd__sstr_group_tag(int g)
{
    return g >= 0 && g < RD_SSTR_G_COUNT ? kTag[g] : "?";
}

int rd__sstr_fs(int c)
{
    return c >= RD_SSTR_FOLD_ONE_FADES ? RD_FS_SSTR_FOLD_ONE_FADES + (c - RD_SSTR_FOLD_ONE_FADES)
                                       : RD_FS_SSTR_TEX + c;
}

const char *rd__sstr_fs_name(int fs)
{
    if (fs >= RD_FS_SSTR_FOLD_ONE_FADES && fs <= RD_FS_SSTR_TEX_FADES) {
        return kEntry[RD_SSTR_FOLD_ONE_FADES + (fs - RD_FS_SSTR_FOLD_ONE_FADES)].name;
    }
    return fs >= RD_FS_SSTR_TEX && fs <= RD_FS_SSTR_BLIT_TONE ? kEntry[fs - RD_FS_SSTR_TEX].name
                                                              : NULL;
}

bool rd__sstr_fs_tex3(int fs)
{
    return fs == RD_FS_SSTR_FOLD_ONE || fs == RD_FS_SSTR_FOLD_TWO ||
           fs == RD_FS_SSTR_FOLD_ONE_FADES || fs == RD_FS_SSTR_FOLD_TWO_FADES;
}

int rd__sstr_group_test(int g)
{
    return g == RD_SSTR_G_FOLD        ? RD_SSTR_T_FOLD
           : g == RD_SSTR_G_BLIT      ? RD_SSTR_T_BLIT
           : g == RD_SSTR_G_TEX_FADES ? RD_SSTR_T_FADES
                                      : RD_SSTR_T_SPRITE;
}

/* the notes waiting for their bind: a run's joined commands, the two-pass
 * blend's pairs, and room to spare */
#define SS_PEND 32u

static struct {
    int env;   /* rd__sstr_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    int test[RD_SSTR_T_COUNT];
    char words[RD_SSTR_T_COUNT][200];
    uint64_t taken[RD_SSTR_G_COUNT], seen[RD_SSTR_G_COUNT];
    int lastWhy[RD_SSTR_G_COUNT];
    uint64_t noCase; /* lean binds whose DrawCB is no built case */
    bool said[RD_SSTR_G_COUNT][RD_SSTR_WHY_COUNT], firstSaid[RD_SSTR_G_COUNT], noCaseSaid;
    char stateSaid[900];

    struct {
        bool live;
        int8_t c;
        uint32_t replay, ord;
        RdPipeKeyInt key;
    } q[SS_PEND];

    unsigned nextQ, nQ;

    /* the reduction's own run (rd__sstr_own_holds) */
    int ownEnv;                         /* rd__sstr_own_env, read at init */
    uint64_t ownTaken[RD_SSTR_G_COUNT]; /* by a group's entry through it */
    uint64_t ownKept;                   /* kept on the lean entry by the bench's off row */
    bool ownSaid;
} s_ss = {.env = -1, .ownEnv = -1};

static struct {
    uint64_t taken[RD_SSTR_G_COUNT], seen[RD_SSTR_G_COUNT], noCase;
    uint64_t why[RD_SSTR_G_COUNT][RD_SSTR_WHY_COUNT];
} s_blk;

/* the bench's, kept apart (init clears s_ss) */
static int s_force[RD_SSTR_G_COUNT] = {-1, -1, -1, -1, -1, -1, -1};
static int s_ownForce = -1;

int rd__sstr_env(const char *env)
{
    const char *e =
        env ? env : getenv("ICO_RD_SPRITE_STRAIGHT"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

bool rd__sstr_own_holds(uint32_t ord, uint32_t owner, uint32_t cur, bool window)
{
    return window && owner != 0u && owner == cur + 1u && ord == cur;
}

int rd__sstr_own_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_SSTR_OWN_RUN"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

bool rd__sstr_own_on(void)
{
    if (s_ownForce >= 0) {
        return s_ownForce == 1;
    }
    return s_ss.ownEnv != 0;
}

void rd__sstr_own_force(int v)
{
    s_ownForce = v < 0 ? -1 : (v ? 1 : 0);
}

void rd__sstr_own_counts(uint64_t *taken, uint64_t *keptByRow)
{
    *taken = 0;
    for (int g = 0; g < RD_SSTR_G_COUNT; g++) {
        *taken += s_ss.ownTaken[g];
    }
    *keptByRow = s_ss.ownKept;
}

static bool wantedGroup(int g)
{
    if (s_ss.lost > 0) {
        return false;
    }
    if (s_force[g] >= 0) {
        return s_force[g] == 1;
    }
    return s_ss.env >= 1 || (s_ss.env < 0 && RD_SPRITE_STRAIGHT_DEFAULT);
}

/* the fold's fades cases (soft_fold_one_fades_ps, soft_fold_two_fades_ps):
 * the build's default (on), or ICO_RD_SPRITE_STRAIGHT=1 */
static bool fadesWanted(void)
{
    return s_ss.env >= 1 || (s_ss.env < 0 && RD_SSTR_FADES_DEFAULT);
}

/* whether any group is asked: the self-tests run (and make the modules)
 * only then; the bench's force cannot ask for one the start did not test */
static bool wantedAny(void)
{
    if (s_ss.lost > 0) {
        return false;
    }
    return s_ss.env >= 1 || (s_ss.env < 0 && RD_SPRITE_STRAIGHT_DEFAULT);
}

/* a screen sprite's case (sprite_straight.hlsl: a _nodual twin on a device
   without dual-source blending), not the fold's or the present's */
static bool isSprite(int c)
{
    return (c >= 0 && c <= RD_SSTR_FLAT_ASF) || c == RD_SSTR_TEX_FADES;
}

static RhiShader moduleOf(int c, bool nodual)
{
    const int fs = rd__sstr_fs(c);
    return nodual ? g_rd.fsNoDual[fs] : g_rd.fs[fs];
}

bool rd__sstr_on(int c)
{
    if (c < 0 || c >= RD_SSTR_COUNT) {
        return false;
    }
    const bool nd = isSprite(c) && g_rd.noDual;
    return moduleOf(c, nd).id && wantedGroup(kEntry[c].group) && s_ss.test[kEntry[c].test] == 1;
}

bool rd__sstr_group_on(int g)
{
    for (int c = 0; c < RD_SSTR_COUNT; c++) {
        if (kEntry[c].group == g && rd__sstr_on(c)) {
            return true;
        }
    }
    return false;
}

static void stateNote(void);

void rd__sstr_force(int g, int v)
{
    if (g < 0 || g >= RD_SSTR_G_COUNT) {
        return;
    }
    s_force[g] = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

int rd__sstr_test_state(int t, const char **words)
{
    if (t < 0 || t >= RD_SSTR_T_COUNT) {
        return 0;
    }
    if (words) {
        *words = s_ss.words[t][0] ? s_ss.words[t] : "not run";
    }
    return s_ss.test[t];
}

/* ------------------------------------------------------------- pure parts */

/* the flags sprite_ps reads (rd_comp_spec.h RD_COMP_SPEC_READ and the ones
 * whose code the lean entries leave out): every one not in a case's
 * constants must be clear */
#define SS_READ                                                                                    \
    ((uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_DECAL | (uint32_t)ICO_DF_TCC_RGBA |              \
     (uint32_t)ICO_DF_FBA | (uint32_t)ICO_DF_PABE | (uint32_t)ICO_DF_FIX_FACTOR |                  \
     (uint32_t)ICO_DF_PREMUL | (uint32_t)ICO_DF_DATE | (uint32_t)ICO_DF_DATM |                     \
     (uint32_t)ICO_DF_AA1_FULL | (uint32_t)ICO_DF_C1_DST | (uint32_t)ICO_DF_NODUAL_FACTOR |        \
     (uint32_t)ICO_DF_NODUAL_ALPHA_PASS | (uint32_t)ICO_DF_GS_LOD | (uint32_t)ICO_DF_PLANE |       \
     (uint32_t)ICO_DF_NEAREST | (uint32_t)ICO_DF_ABOVE1X | (uint32_t)ICO_DF_GS_BILINEAR_GRID |     \
     (uint32_t)ICO_DF_AA1_MSB_SET | (uint32_t)ICO_DF_AA1_MSB_CLEAR | (uint32_t)ICO_DF_FOLD |       \
     (uint32_t)ICO_DF_DATE_DST | (uint32_t)ICO_DF_A1X_PAIRS)
#define SS_TEX ((uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA)
#define SS_PASS ((uint32_t)ICO_DF_NODUAL_FACTOR | (uint32_t)ICO_DF_NODUAL_ALPHA_PASS)
/* gs_alpha_discard's word for ATST GREATER with AFAIL KEEP: atst | ate << 8 */
#define SS_GREATER_KEEP (6u | (1u << 8))

int rd__sstr_case(uint32_t nodual, const IcoDrawCB *cb)
{
    if ((nodual & ~((uint32_t)RD_NODUAL_ON | (uint32_t)RD_NODUAL_ONEPASS)) != 0u ||
        nodual == (uint32_t)RD_NODUAL_ONEPASS) {
        return -1; /* another build (the discard-free, the fast, ...) */
    }
    const bool nd = (nodual & (uint32_t)RD_NODUAL_ON) != 0u;
    const uint32_t m = cb->mode[0] & SS_READ;
    if (!nd && (m & SS_PASS) != 0u) {
        return -1;
    }
    /* the output: 0 As (or c0 alone), 1 FIX, 2 the colour pass's As */
    int out;
    if (!nd) {
        out = (m & (uint32_t)ICO_DF_FIX_FACTOR) != 0u ? 1 : 0;
    } else if ((m & (uint32_t)ICO_DF_NODUAL_ALPHA_PASS) != 0u) {
        out = 0;
    } else if ((m & (uint32_t)ICO_DF_NODUAL_FACTOR) != 0u) {
        out = (m & (uint32_t)ICO_DF_FIX_FACTOR) != 0u ? 1 : 2;
    } else {
        out = 0;
    }
    const uint32_t base = m & ~((uint32_t)ICO_DF_FIX_FACTOR | SS_PASS);
    const bool ate = ((cb->mode[2] >> 8) & 1u) != 0u;
    const bool rgba32 = (cb->mode[1] >> 8) == (uint32_t)ICO_TEXFMT_RGBA32;
    if (base == SS_TEX && !ate && rgba32) {
        return out == 0 ? RD_SSTR_TEX : (out == 1 ? RD_SSTR_TEX_FIX : -1);
    }
    /* the reduction with the fades fold: one to four steps (sprite_fold's
       loop runs i < aux1.x & 7, a step i >= 3 reads aux0.w: four written
       out), the output TEX's (As, or c0 alone); the steps' constants and
       the bars' rows are uniforms, read as sprite_fold reads them */
    if (base == (SS_TEX | (uint32_t)ICO_DF_FOLD) && !ate && rgba32) {
        const uint32_t steps = cb->aux1[0] & 7u;
        return out == 0 && steps >= 1u && steps <= 4u ? RD_SSTR_TEX_FADES : -1;
    }
    if (base == (SS_TEX | (uint32_t)ICO_DF_DATE) && cb->mode[2] == SS_GREATER_KEEP && rgba32) {
        return out == 0 ? RD_SSTR_DATE_GT : (out == 2 ? RD_SSTR_DATE_GT_ASF : -1);
    }
    if (base == 0u && !ate) {
        return out == 0 ? RD_SSTR_FLAT : (out == 1 ? RD_SSTR_FLAT_FIX : RD_SSTR_FLAT_ASF);
    }
    return -1;
}

bool rd__sstr_built(int c, bool nodual)
{
    return c >= 0 && c < RD_SSTR_COUNT && (nodual ? kEntry[c].nodual : kEntry[c].dual);
}

int rd__sstr_fold_case(const IcoDrawCB *cb)
{
    const uint32_t b = cb->blend[0];
    const uint32_t tfx = (uint32_t)ICO_DF_DECAL | (uint32_t)ICO_DF_TCC_RGBA;
    const uint32_t comp = tfx | (uint32_t)ICO_DF_FBA;
    /* the fixed-function rounding, no bit above the second composite's */
    if (((b >> 16) & 255u) != 64u || (b >> 26) != 0u) {
        return -1;
    }
    /* g: MODULATE with TCC (with mode[0]'s DF_FOLD, the only flags
       soft_fold_ps reads of it) */
    if ((cb->mode[0] & tfx) != (uint32_t)ICO_DF_TCC_RGBA) {
        return -1;
    }
    /* the fades fold: its steps' count (soft_fold_ps's loop runs k < count,
       a step k >= 3 reads aux0.w): none is the plain case, one to four the
       fades entries (their four steps written out), more refused */
    const uint32_t steps = (cb->mode[0] & (uint32_t)ICO_DF_FOLD) != 0u ? cb->aux1[0] & 7u : 0u;
    if (steps > 4u) {
        return -1;
    }
    const uint32_t which = (b >> 24) & 3u;
    if (which == 1u && (cb->mode[2] & comp) == (uint32_t)ICO_DF_TCC_RGBA) {
        return steps ? RD_SSTR_FOLD_ONE_FADES : RD_SSTR_FOLD_ONE;
    }
    if (which == 3u && (cb->mode[2] & comp) == (uint32_t)ICO_DF_TCC_RGBA &&
        (cb->mode[3] & comp) == (uint32_t)ICO_DF_TCC_RGBA) {
        return steps ? RD_SSTR_FOLD_TWO_FADES : RD_SSTR_FOLD_TWO;
    }
    return -1;
}

int rd__sstr_blit_case(const IcoDrawCB *cb, bool tone)
{
    const uint32_t tfx =
        (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_DECAL | (uint32_t)ICO_DF_TCC_RGBA;
    if ((cb->mode[0] & tfx) != SS_TEX || (cb->mode[1] >> 8) != (uint32_t)ICO_TEXFMT_RGBA32) {
        return -1;
    }
    for (int k = 0; k < 4; k++) {
        if (cb->col[k] != 0x80u) {
            return -1; /* MODULATE by 0x80 alone leaves the texel */
        }
    }
    return tone ? RD_SSTR_BLIT_TONE : RD_SSTR_BLIT;
}

/* ------------------------------------------------------------ the replay */

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void kept(int g, int why, uint32_t n)
{
    s_ss.lastWhy[g] = why;
    blkAdd(&s_blk.why[g][why], n);
    if (why != RD_SSTR_WHY_OFF && !s_ss.said[g][why]) {
        s_ss.said[g][why] = true;
        rd__log("sprite straight: %s: one kept its lean entry: %s (frame %u; reported once for "
                "this reason)",
                kWhat[g], kWhy[why], g_rd.replayCounter);
    }
}

static void taken(int g, int c, uint32_t n)
{
    s_ss.taken[g] += n;
    blkAdd(&s_blk.taken[g], n);
    if (!s_ss.firstSaid[g]) {
        s_ss.firstSaid[g] = true;
        rd__log("sprite straight: %s, frame %u (%s; reported once)", kWhat[g], g_rd.replayCounter,
                kEntry[c].name);
    }
}

static void seen(int g, uint32_t n)
{
    s_ss.seen[g] += n;
    blkAdd(&s_blk.seen[g], n);
}

void rd__sstr_note(const RdPipeKeyInt *key, const IcoDrawCB *cb)
{
    if (!key || !cb || key->fs != RD_FS_SPRITE) {
        return;
    }
    if (s_ss.nQ && s_ss.q[s_ss.nextQ].live) {
        s_ss.nQ--; /* the oldest note, never bound by a lean entry: dropped */
    }
    const unsigned at = s_ss.nextQ;
    s_ss.nextQ = (s_ss.nextQ + 1u) % SS_PEND;
    s_ss.q[at].live = true;
    s_ss.q[at].c = (int8_t)rd__sstr_case(key->gs.nodual, cb);
    s_ss.q[at].replay = g_rd.replayCounter;
    s_ss.q[at].ord = g_rdStoreOrd;
    s_ss.q[at].key = *key;
    s_ss.nQ++;
}

/* whether case c may stand for the lean entry turn took (1 the composites'
 * and levels', 2 the reduction's and the softening's, 3 the untextured) */
static bool turnTakes(int turn, int c)
{
    switch (turn) {
    case 1:
        return c == RD_SSTR_TEX || c == RD_SSTR_DATE_GT || c == RD_SSTR_DATE_GT_ASF;
    case 2:
        return c == RD_SSTR_TEX || c == RD_SSTR_TEX_FIX || c == RD_SSTR_TEX_FADES;
    case 3:
        return c == RD_SSTR_FLAT || c == RD_SSTR_FLAT_FIX || c == RD_SSTR_FLAT_ASF;
    default:
        return false;
    }
}

RhiPipeline rd__sstr_turn(RhiPipeline p, const RdPipeKeyInt *k, int turn)
{
    if (!s_ss.nQ || !p.id || !k || k->fs != RD_FS_SPRITE || turn < 1 || turn > 3) {
        return p;
    }
    /* the untextured cases' self-test draws rd_soft_hw.h's form alone: the
       flat entry's second form (a Z write, a part mask: rd_flat_hw.c) stays
       on sprite_flat_ps, whose self-test draws it */
    if (turn == 3 && !rd__soft_hw_key_ok(k)) {
        return p;
    }
    int c = -2;
    bool mixed = false;
    uint32_t hits = 0;
    /* the reduction's sprite, flushed by the command that recorded it: its
       own note (ord == cur) is the bind's (rd__sstr_own_holds); matched while
       on, and while the bench's off row is set (to count what it keeps) */
    const bool own =
        turn == 2 && (rd__sstr_own_on() || s_ownForce == 0) &&
        rd__sstr_own_holds(g_rdStoreOrd, g_rdDrawOwner, g_rdStoreOrd, rd__reduce_hw_window());
    for (unsigned i = 0; i < SS_PEND; i++) {
        if (s_ss.q[i].live && s_ss.q[i].replay == g_rd.replayCounter &&
            (own ? s_ss.q[i].ord == g_rdStoreOrd
                 : rd__soft_hw_run_holds(s_ss.q[i].ord, g_rdDrawOwner, g_rdStoreOrd)) &&
            memcmp(&s_ss.q[i].key, k, sizeof(*k)) == 0) {
            s_ss.q[i].live = false;
            s_ss.nQ--;
            hits++;
            if (c == -2) {
                c = s_ss.q[i].c;
            } else if (c != s_ss.q[i].c) {
                mixed = true;
            }
        }
    }
    if (!hits) {
        return p;
    }
    if (own && !rd__sstr_own_on()) {
        /* the bench's off row: the bind stays as it was before the own run
           (nothing seen, kept or said); counted where the entry would have
           drawn it */
        const bool nd0 = (k->gs.nodual & (uint32_t)RD_NODUAL_ON) != 0u;
        if (c >= 0 && !mixed && turnTakes(turn, c) && wantedGroup(kEntry[c].group) &&
            rd__sstr_built(c, nd0) && moduleOf(c, nd0).id && s_ss.test[kEntry[c].test] == 1) {
            s_ss.ownKept += hits;
            g_rdPerf.rowReplaced += hits;
        }
        return p;
    }
    if (c < 0 || !turnTakes(turn, c)) {
        s_ss.noCase += hits;
        blkAdd(&s_blk.noCase, hits);
        if (!s_ss.noCaseSaid) {
            s_ss.noCaseSaid = true;
            rd__log("sprite straight: a lean entry's draw whose DrawCB is none of the built cases "
                    "kept its lean entry (frame %u; reported once)",
                    g_rd.replayCounter);
        }
        return p;
    }
    const int g = kEntry[c].group;
    seen(g, hits);
    const bool nd = (k->gs.nodual & (uint32_t)RD_NODUAL_ON) != 0u;
    int why = RD_SSTR_WHY_NONE;
    if (mixed) {
        why = RD_SSTR_WHY_MIXED;
    } else if (!wantedGroup(g)) {
        why = RD_SSTR_WHY_OFF;
    } else if (!rd__sstr_built(c, nd) || !moduleOf(c, nd).id || s_ss.test[kEntry[c].test] != 1) {
        why = RD_SSTR_WHY_TEST;
    }
    RhiPipeline tp = {0};
    RdPipeKeyInt t = *k;
    if (why == RD_SSTR_WHY_NONE) {
        /* ICO_RD_SSTR_OWN_RUN=sabotage: the own run's draw by the untextured
           entry, which the tests' bytes must catch */
        t.fs = (uint8_t)rd__sstr_fs(own && s_ss.ownEnv == 2 ? RD_SSTR_FLAT : c);
        if (c == RD_SSTR_DATE_GT) {
            rd__snap_tile_comp_turn(&t); /* over the live tiles: its early twin (rd_snap_tile.c) */
            /* else its arithmetic in float where that self-test passed (rd_float_shadow.c) */
            (void)rd__float_shadow_turn(RD_FSH_COMP, &t, hits);
        }
        tp = rd__ops_lean_pipe(&t); /* a one-pass key's in the background */
        why = tp.id ? RD_SSTR_WHY_NONE : RD_SSTR_WHY_PIPE;
    }
    if (why != RD_SSTR_WHY_NONE) {
        kept(g, why, hits);
        return p;
    }
    taken(g, c, hits);
    if (own) {
        s_ss.ownTaken[g] += hits;
        if (s_ownForce == 1) {
            g_rdPerf.rowReplaced += hits; /* the bench's on row turned it */
        }
        if (!s_ss.ownSaid) {
            s_ss.ownSaid = true;
            rd__log("sprite straight: the reduction's sprite, its run flushed by its own command, "
                    "drawn by %s%s in place of its lean entry, frame %u (its own run; reported "
                    "once)",
                    kEntry[s_ss.ownEnv == 2 ? RD_SSTR_FLAT : c].name, nd ? "_nodual" : "",
                    g_rd.replayCounter);
        }
    }
    return tp;
}

/* the fold's and the present's draws: the entry's pipeline for case c of
 * key k, else pipe */
static RhiPipeline directPipe(int c, const RdPipeKeyInt *k, RhiPipeline pipe, RdPipeKeyInt *outKey)
{
    *outKey = *k;
    const int g = kEntry[c].group;
    seen(g, 1);
    int why = RD_SSTR_WHY_NONE;
    if (!wantedGroup(g)) {
        why = RD_SSTR_WHY_OFF;
    } else if (!g_rd.fs[rd__sstr_fs(c)].id || s_ss.test[kEntry[c].test] != 1) {
        why = RD_SSTR_WHY_TEST;
    } else if (g_rd.passSamples > 1) {
        why = RD_SSTR_WHY_CASE; /* rd__get_pipeline would turn it multisampled */
    }
    if (why == RD_SSTR_WHY_NONE) {
        RdPipeKeyInt t = *k;
        t.fs = (uint8_t)rd__sstr_fs(c);
        const RhiPipeline tp = rd__get_pipeline(&t);
        if (tp.id) {
            *outKey = t;
            taken(g, c, 1);
            return tp;
        }
        why = RD_SSTR_WHY_PIPE;
    }
    kept(g, why, 1);
    return pipe;
}

RhiPipeline rd__sstr_fold_pipe(const IcoDrawCB *cb, const RdPipeKeyInt *k, RhiPipeline pipe,
                               RdPipeKeyInt *outKey)
{
    *outKey = *k;
    if (!cb || !k || !pipe.id || k->fs != RD_FS_SOFT_FOLD) {
        return pipe;
    }
    const int c = rd__sstr_fold_case(cb);
    if (c < 0) {
        seen(RD_SSTR_G_FOLD, 1);
        kept(RD_SSTR_G_FOLD, RD_SSTR_WHY_CASE, 1);
        return pipe;
    }
    if (c >= RD_SSTR_FOLD_ONE_FADES && !fadesWanted()) {
        seen(RD_SSTR_G_FOLD, 1);
        kept(RD_SSTR_G_FOLD, RD_SSTR_WHY_CASE, 1); /* not asked: the fades cases not built in */
        return pipe;
    }
    return directPipe(c, k, pipe, outKey);
}

RhiPipeline rd__sstr_blit_pipe(const IcoDrawCB *cb, bool tone, const RdPipeKeyInt *k,
                               RhiPipeline pipe, RdPipeKeyInt *outKey)
{
    *outKey = *k;
    if (!cb || !k || !pipe.id || k->fs != (tone ? RD_FS_BLIT_TONE : RD_FS_BLIT)) {
        return pipe;
    }
    const int c = rd__sstr_blit_case(cb, tone);
    if (c < 0) {
        seen(RD_SSTR_G_BLIT, 1);
        kept(RD_SSTR_G_BLIT, RD_SSTR_WHY_CASE, 1);
        return pipe;
    }
    return directPipe(c, k, pipe, outKey);
}

/* the cases a lean slot's key may be drawn with */
static bool leanTakes(int fs, int c)
{
    switch (fs) {
    case RD_FS_SPRITE_REDUCE:
        return turnTakes(2, c);
    case RD_FS_SPRITE_COMP:
        return c == RD_SSTR_TEX;
    case RD_FS_SPRITE_COMP_DATE:
        return c == RD_SSTR_DATE_GT || c == RD_SSTR_DATE_GT_ASF;
    case RD_FS_SPRITE_FLAT:
        return turnTakes(3, c);
    default:
        return false;
    }
}

uint32_t rd__sstr_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    const uint32_t n0 = n;
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        const int fs = out[i].fs;
        const bool nd = (out[i].gs.nodual & (uint32_t)RD_NODUAL_ON) != 0u;
        for (int c = 0; c < RD_SSTR_COUNT; c++) {
            bool take = false;
            if (isSprite(c) && nd != g_rd.noDual) {
                take = false; /* a key of the other build: its module is not made */
            } else if (isSprite(c)) {
                /* the two-pass blend's passes: the alpha pass (mask A) c0
                   alone, the colour pass (mask RGB, or the one-pass's RGBA)
                   a factor */
                const bool alphaPass = nd && out[i].gs.colorMask == 0x8u;
                const bool colourPass = nd && !alphaPass &&
                                        (out[i].gs.colorMask == 0x7u ||
                                         (out[i].gs.nodual & (uint32_t)RD_NODUAL_ONEPASS) != 0u);
                const bool plain = c == RD_SSTR_TEX || c == RD_SSTR_DATE_GT || c == RD_SSTR_FLAT ||
                                   c == RD_SSTR_TEX_FADES;
                take = leanTakes(fs, c) && rd__sstr_built(c, nd) && (!alphaPass || plain) &&
                       (!colourPass || !plain || c == RD_SSTR_TEX || c == RD_SSTR_FLAT ||
                        c == RD_SSTR_TEX_FADES);
            } else if (c <= RD_SSTR_FOLD_TWO || c >= RD_SSTR_FOLD_ONE_FADES) {
                take = fs == RD_FS_SOFT_FOLD && (c < RD_SSTR_FOLD_ONE_FADES || fadesWanted());
            } else {
                take = fs == (c == RD_SSTR_BLIT_TONE ? RD_FS_BLIT_TONE : RD_FS_BLIT) &&
                       out[i].vs == RD_VS_BLIT;
            }
            if (take && rd__sstr_on(c) && out[i].gs.msaa <= 1u) {
                RdPipeKeyInt t = out[i];
                t.fs = (uint8_t)rd__sstr_fs(c);
                n = rd__add_pipe_key(out, max, n, &t);
            }
        }
    }
    return n;
}

/* ------------------------------------------------------------ state, lines */

static void stateNote(void)
{
    char line[sizeof(s_ss.stateSaid)];
    size_t at = 0;
    line[0] = '\0';
    char lostWords[160];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld",
             s_ss.lost, s_ss.lost == 1 ? "" : "s", s_ss.lost);
    for (int g = 0; g < RD_SSTR_G_COUNT; g++) {
        const int t = rd__sstr_group_test(g);
        const char *how = s_ss.lost > 0                ? lostWords
                          : s_force[g] == 0            ? "the bench's variant: off"
                          : s_force[g] == 1            ? "the bench's variant: on"
                          : s_ss.env == 0              ? "ICO_RD_SPRITE_STRAIGHT=0"
                          : s_ss.env == 1              ? "ICO_RD_SPRITE_STRAIGHT=1"
                          : s_ss.env == 2              ? "ICO_RD_SPRITE_STRAIGHT=sabotage"
                          : RD_SPRITE_STRAIGHT_DEFAULT ? "the build's default"
                                                       : "RD_SPRITE_STRAIGHT_DEFAULT 0";
        const char *state = !wantedGroup(g)        ? "off"
                            : rd__sstr_group_on(g) ? "on"
                            : s_ss.test[t] == 2    ? "off, its self-test refused"
                            : !g_rd.hasDevice      ? "off, no device"
                            : s_ss.words[t][0]     ? "off, its self-test not run"
                                                   : "held until its self-test passes";
        /* how it was asked: the first group's, and any group's own (the
           bench's force, the ladder) */
        const bool sayHow = s_ss.lost > 0 || s_force[g] >= 0 || g == 0;
        const int m =
            snprintf(line + at, sizeof(line) - at, "%s%s %s%s%s%s", g ? "; " : "", kTag[g], state,
                     sayHow ? " (" : "", sayHow ? how : "", sayHow ? ")" : "");
        if (m < 0 || (size_t)m >= sizeof(line) - at) {
            break;
        }
        at += (size_t)m;
    }
    if (strcmp(line, s_ss.stateSaid) != 0) {
        snprintf(s_ss.stateSaid, sizeof(s_ss.stateSaid), "%s", line);
        rd__log("sprite straight: the reduction, the shadow levels and composites, the softening's "
                "composites, the untextured sprites, the softening in the reduction, the "
                "present and the reduction with the fades fold by straight-line entries, one a "
                "per-draw case (no loop, no branch on a DrawCB word): %s",
                line);
    }
}

void rd__sstr_init(void)
{
    rd__sstr_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_ss, 0, sizeof(s_ss));
    memset(&s_blk, 0, sizeof(s_blk));
    s_ss.env = rd__sstr_env(NULL);
    s_ss.ownEnv = rd__sstr_own_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_ss.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_ss.lost = s_ss.lost > 0 ? s_ss.lost : 0;
    /* nothing made here: the modules are made by the self-tests */
    stateNote();
}

void rd__sstr_shutdown(void)
{
    for (int c = 0; c < RD_SSTR_COUNT; c++) {
        const int fs = rd__sstr_fs(c);
        if (g_rd.hasDevice && g_rd.fs[fs].id) {
            rhi_destroy_shader(g_rd.fs[fs]);
        }
        if (g_rd.hasDevice && g_rd.fsNoDual[fs].id) {
            rhi_destroy_shader(g_rd.fsNoDual[fs]);
        }
        g_rd.fs[fs] = (RhiShader){0};
        g_rd.fsNoDual[fs] = (RhiShader){0};
    }
}

void rd__sstr_counts(int g, uint64_t *takenOut, uint64_t *seenOut, int *lastWhy)
{
    const int k = g >= 0 && g < RD_SSTR_G_COUNT ? g : 0;
    *takenOut = s_ss.taken[k];
    *seenOut = s_ss.seen[k];
    *lastWhy = s_ss.lastWhy[k];
}

void rd__sstr_text(int g, char *out, size_t size)
{
    const int k = g >= 0 && g < RD_SSTR_G_COUNT ? g : 0;
    const int t = rd__sstr_group_test(k);
    /* the reduction's groups add their draws through its own run */
    char own[96] = "";
    if (k == RD_SSTR_G_TEX || k == RD_SSTR_G_TEX_FADES) {
        snprintf(own, sizeof(own), "; the reduction's own run %s: %llu turned",
                 rd__sstr_own_on() ? (s_ss.ownEnv == 2 ? "sabotage" : "on") : "off",
                 (unsigned long long)s_ss.ownTaken[k]);
    }
    snprintf(out, size, "sprite straight %s %s (self-test %s): %llu of %llu turned%s%s%s", kTag[k],
             rd__sstr_group_on(k) ? "on" : "off", s_ss.words[t][0] ? s_ss.words[t] : "not run",
             (unsigned long long)s_ss.taken[k], (unsigned long long)s_ss.seen[k],
             s_ss.taken[k] < s_ss.seen[k] ? "; last kept: " : "",
             s_ss.taken[k] < s_ss.seen[k] ? kWhy[s_ss.lastWhy[k]] : "", own);
}

void rd__sstr_line(void)
{
    char text[2048];
    size_t at = 0;
    text[0] = '\0';
    for (int g = 0; g < RD_SSTR_G_COUNT; g++) {
        const uint64_t tk = __atomic_exchange_n(&s_blk.taken[g], 0, __ATOMIC_RELAXED);
        const uint64_t sn = __atomic_exchange_n(&s_blk.seen[g], 0, __ATOMIC_RELAXED);
        uint64_t w[RD_SSTR_WHY_COUNT];
        for (int i = 0; i < RD_SSTR_WHY_COUNT; i++) {
            w[i] = __atomic_exchange_n(&s_blk.why[g][i], 0, __ATOMIC_RELAXED);
        }
        if (sn == 0) {
            continue;
        }
        char why[512] = "";
        size_t wa = 0;
        for (int i = 1; i < RD_SSTR_WHY_COUNT; i++) {
            if (!w[i]) {
                continue;
            }
            const int m = snprintf(why + wa, sizeof(why) - wa, "%s%llu %s", wa ? ", " : " (",
                                   (unsigned long long)w[i], kWhy[i]);
            if (m < 0 || (size_t)m >= sizeof(why) - wa) {
                break;
            }
            wa += (size_t)m;
        }
        const int m =
            snprintf(text + at, sizeof(text) - at, "%s%s: %llu of %llu, %llu kept%s%s",
                     at ? "; " : "", kTag[g], (unsigned long long)tk, (unsigned long long)sn,
                     (unsigned long long)(sn > tk ? sn - tk : 0u), why, wa ? ")" : "");
        if (m < 0 || (size_t)m >= sizeof(text) - at) {
            break;
        }
        at += (size_t)m;
    }
    const uint64_t nc = __atomic_exchange_n(&s_blk.noCase, 0, __ATOMIC_RELAXED);
    if (at || nc) {
        fprintf(stderr,
                "window: sprite straight: %s%s%llu lean draws of no built case kept their lean "
                "entry\n",
                text, at ? "; " : "", (unsigned long long)nc);
    }
}

/* ------------------------------------------------------------ the self-tests
 * Each draws its draws three times into one random RGBA8 destination
 * re-filled before each arm: arm 0 the reference (sprite_ps, soft_fold_ps,
 * blit_ps or blit_tone_ps: the general entries, which the lean entries are
 * held to by their own self-tests), arm 1 the straight-line entries, arm 2
 * the reference again; arm 0 against arm 2 first (a reference that does not
 * give its own bytes twice is no verdict), then arm 1 against arm 0, byte
 * for byte.  Bands of rows, each a DrawCB form of a case with the run-time
 * words the entries still read (the vertex colours, FIX, the alpha test's
 * reference, the tint, the composites' maps) changed between them.  The
 * cases: p4xl (3040 x 1440, an 816 x 448 GS frame: 3.725 x 3.214) and 2x
 * (1024 x 896, 512 x 448).  Sabotage (ICO_RD_SPRITE_STRAIGHT=sabotage): arm
 * 1's first band another vertex colour (the sprites), FIX (the fold) or
 * source rect (the present). */
typedef struct SsCase {
    const char *name;
    uint32_t w, h;     /* the target's texels */
    uint32_t gsW, gsH; /* its GS frame */
} SsCase;

static const SsCase kCases[2] = {
    {"p4xl", 3040, 1440, 816, 448},
    {"2x", 1024, 896, 512, 448},
};

static uint8_t ssLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x3C6EF372u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

static uint32_t align4k(uint64_t v)
{
    return (uint32_t)((v + 4095u) & ~(uint64_t)4095u);
}

typedef struct SsOut {
    const char *why; /* not run */
    int bad;         /* the first texel apart, -1 none */
    int badArm;      /* 1 the straight entries, 2 the reference again */
    uint32_t badCase;
    uint8_t got[4], want[4];
    uint64_t texels;
    uint32_t drawn[RD_SSTR_COUNT]; /* the bands' draws by each entry */
} SsOut;

/* the scratch of one run: a destination of w x h, an upload buffer of up
 * bytes, three readbacks */
typedef struct SsScratch {
    RhiTexture dst;
    RhiBuffer up;
    uint8_t *back[3];
    uint32_t pitch[3];
    size_t backSize;
    uint32_t dPitch;
} SsScratch;

static bool scratchMake(SsScratch *s, uint32_t w, uint32_t h, uint64_t upBytes, const char *name)
{
    memset(s, 0, sizeof(*s));
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    s->dPitch = (w * 4u + a - 1u) / a * a;
    s->dst = rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt, usage, name, 0});
    s->up = rhi_create_buffer(&(RhiBufferDesc){upBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, name});
    s->backSize = (size_t)(w * 4u + 1024u) * h + 4096u;
    for (int k = 0; k < 3; k++) {
        s->back[k] = (uint8_t *)malloc(s->backSize);
    }
    return s->dst.id && s->up.id && s->back[0] && s->back[1] && s->back[2];
}

static void scratchFree(SsScratch *s)
{
    rhi_wait_idle();
    if (s->dst.id) {
        rhi_destroy_texture(s->dst);
    }
    if (s->up.id) {
        rhi_destroy_buffer(s->up);
    }
    for (int k = 0; k < 3; k++) {
        free(s->back[k]);
    }
}

/* the random destination (seed) into the upload buffer at 0 */
static void fillDst(uint8_t *m, const SsScratch *s, uint32_t w, uint32_t h, uint32_t seed)
{
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w * 4u; x++) {
            m[(size_t)y * s->dPitch + x] = ssLevel(y * w * 4u + x, seed);
        }
    }
}

/* the arm's destination read back; false with o->why */
static bool readArm(SsScratch *s, uint32_t arm, uint32_t w, uint32_t h, SsOut *o)
{
    if (!rhi_readback_texture(s->dst, RHI_ASPECT_COLOR, s->back[arm], s->backSize,
                              &s->pitch[arm]) ||
        s->pitch[arm] < w * 4u || (size_t)s->pitch[arm] * h > s->backSize) {
        o->why = "its readback failed";
        return false;
    }
    return true;
}

/* arm 0 against arm 2, then arm 1 against arm 0 */
static void compareArms(const SsScratch *s, uint32_t w, uint32_t h, uint32_t ci, SsOut *o)
{
    for (uint32_t k = 2u; !o->why && k >= 1u && o->bad < 0; k--) {
        for (uint32_t i = 0; i < w * h; i++) {
            const uint32_t x = i % w, y = i / w;
            const uint8_t *r0 = s->back[0] + (size_t)y * s->pitch[0] + x * 4u;
            const uint8_t *rk = s->back[k] + (size_t)y * s->pitch[k] + x * 4u;
            if (memcmp(r0, rk, 4) != 0) {
                o->bad = (int)i;
                o->badArm = (int)k;
                o->badCase = ci;
                memcpy(o->want, r0, 4);
                memcpy(o->got, rk, 4);
                break;
            }
        }
    }
    if (!o->why) {
        o->texels += (uint64_t)w * h;
    }
}

/* the arm's destination filled from the upload buffer and its pass begun
 * (load), the viewport the target */
static void beginPass(RhiCommandList cl, SsScratch *s, RhiState *ds, uint32_t w, uint32_t h)
{
    rd__transition(cl, s->dst, ds, RHI_STATE_COPY_DST);
    rhi_cmd_copy_buffer_to_texture(cl, s->up, 0, s->dPitch, s->dst, 0, (RhiRect){0, 0, w, h});
    rd__transition(cl, s->dst, ds, RHI_STATE_RENDER_TARGET);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = s->dst;
    p.color[0].load = RHI_LOAD_LOAD; /* the random destination */
    p.color[0].store = RHI_STORE_STORE;
    p.colorCount = 1;
    p.width = w;
    p.height = h;
    rhi_cmd_begin_render_pass(cl, &p);
    const RhiViewport vp = {0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
    rhi_cmd_set_viewport(cl, &vp);
}

static RhiCommandList armList(void)
{
    RhiCommandList cl =
        rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
    if (cl.id) {
        rd__upload_textures(cl);
    }
    return cl;
}

static void endArm(SsScratch *s, RhiCommandList cl, RhiState *ds)
{
    rhi_cmd_end_render_pass(cl);
    rd__transition(cl, s->dst, ds, RHI_STATE_COPY_SRC);
    rhi_end_commands(cl);
    rhi_submit(cl);
    rhi_wait_idle();
}

static RhiTexture makeTex(uint32_t w, uint32_t h, RhiFormat fmt, const char *name)
{
    const uint32_t usage = RHI_TEX_SAMPLED | RHI_TEX_COPY_DST;
    return rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt, usage, name, 0});
}

/* a random texture's bytes (bpp 4 or 1; 1: 0 or 255) into m at off, its pitch */
static uint32_t fillTex(uint8_t *m, uint64_t off, uint32_t w, uint32_t h, uint32_t bpp,
                        uint32_t seed)
{
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t pitch = (w * bpp + a - 1u) / a * a;
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w * bpp; x++) {
            const uint8_t v = ssLevel(y * w * bpp + x, seed);
            m[off + (size_t)y * pitch + x] = bpp == 1u ? (v & 0x40u ? 255u : 0u) : v;
        }
    }
    return pitch;
}

static void upload(RhiCommandList cl, RhiBuffer up, uint64_t off, uint32_t pitch, RhiTexture t,
                   RhiState *st, uint32_t w, uint32_t h)
{
    rd__transition(cl, t, st, RHI_STATE_COPY_DST);
    rhi_cmd_copy_buffer_to_texture(cl, up, off, pitch, t, 0, (RhiRect){0, 0, w, h});
    rd__transition(cl, t, st, RHI_STATE_SHADER_READ);
}

/* --- the sprites */

#define SS_BANDS 12u
#define SS_FOLD_BAND0 10u /* the fades fold's bands: the last two */

/* the bands: each a form of a case, its state as the screen planner sees it
 * (Z ALWAYS without a write, the colour mask whole, no depth); the last two
 * the reduction with the fades fold (fold: its aux1.x, the steps' count and
 * which are bars-only: two steps under the fixed-function rounding, the
 * second bars-only; four under the GS's floor, the second and fourth
 * bars-only), the bars' rows inside the band so its rows at a bar's edge take
 * the split */
static const struct {
    uint8_t textured, date, blend; /* RdBlend, RD_BLEND_COUNT: ABE off */
    uint8_t fix, aref;             /* aref with date: ATST GREATER, AFAIL KEEP */
    uint8_t c[4][4];               /* the corners: (x0, y0), (x1, y0), (x0, y1), (x1, y1) */
    uint8_t fold;                  /* the fades fold's aux1.x, 0 none */
} kSsBand[SS_BANDS] = {
    /* the reduction's and the levels' form: no blend, the tint 0x80 and apart */
    {1,
     0,
     RD_BLEND_COUNT,
     0,
     0,
     {{128, 128, 128, 128}, {128, 128, 128, 128}, {128, 128, 128, 128}, {128, 128, 128, 128}},
     0},
    {1,
     0,
     RD_BLEND_COUNT,
     0,
     0,
     {{149, 142, 139, 128}, {30, 200, 90, 200}, {255, 64, 1, 77}, {0, 255, 128, 255}},
     0},
    /* the softening's composites: LERP FIX */
    {1,
     0,
     RD_BLEND_LERP_FIX,
     24,
     0,
     {{128, 128, 128, 128}, {128, 128, 128, 128}, {128, 128, 128, 128}, {128, 128, 128, 128}},
     0},
    {1,
     0,
     RD_BLEND_LERP_FIX,
     100,
     0,
     {{90, 128, 200, 40}, {128, 7, 128, 128}, {60, 60, 255, 128}, {128, 128, 128, 0}},
     0},
    /* the shadow composites: DATE, GREATER, LERP As */
    {1,
     1,
     RD_BLEND_LERP_AS,
     0,
     0,
     {{128, 128, 128, 128}, {128, 128, 128, 128}, {128, 128, 128, 128}, {128, 128, 128, 128}},
     0},
    {1,
     1,
     RD_BLEND_LERP_AS,
     0,
     60,
     {{200, 100, 50, 30}, {20, 40, 60, 128}, {128, 128, 128, 90}, {255, 0, 255, 160}},
     0},
    /* the untextured sprites: LERP As (the pause dim), LERP As 7, LERP FIX, none */
    {0, 0, RD_BLEND_LERP_AS, 0, 0, {{0, 0, 0, 76}, {0, 0, 0, 76}, {0, 0, 0, 76}, {0, 0, 0, 76}}, 0},
    {0,
     0,
     RD_BLEND_LERP_AS_ALT,
     0,
     0,
     {{255, 0, 40, 128}, {10, 200, 90, 30}, {128, 64, 250, 192}, {3, 7, 1, 127}},
     0},
    {0,
     0,
     RD_BLEND_LERP_FIX,
     48,
     0,
     {{30, 60, 90, 80}, {30, 60, 90, 80}, {200, 1, 90, 255}, {30, 60, 90, 80}},
     0},
    {0,
     0,
     RD_BLEND_COUNT,
     0,
     0,
     {{200, 100, 50, 0}, {200, 100, 50, 128}, {10, 20, 30, 48}, {10, 20, 30, 112}},
     0},
    /* the reduction with the fades fold: the tint 0x80, then apart */
    {1,
     0,
     RD_BLEND_COUNT,
     0,
     0,
     {{128, 128, 128, 128}, {128, 128, 128, 128}, {128, 128, 128, 128}, {128, 128, 128, 128}},
     2u | 8u | (1u << 5)},
    {1,
     0,
     RD_BLEND_COUNT,
     0,
     0,
     {{149, 142, 139, 128}, {30, 200, 90, 200}, {255, 64, 1, 77}, {0, 255, 128, 255}},
     4u | (1u << 5) | (1u << 7)},
};

static int ssPasses(uint32_t b, RdDrawPass out[4])
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.texEnabled = kSsBand[b].textured;
    s.ds.texFn = RD_TEXFN_MODULATE;
    s.ds.tcc = RD_TCC_RGBA;
    s.ds.magFilter = RD_FILTER_LINEAR;
    s.ds.minFilter = RD_FILTER_LINEAR;
    s.ds.abe = kSsBand[b].blend < RD_BLEND_COUNT ? 1 : 0;
    s.ds.blend = kSsBand[b].blend < RD_BLEND_COUNT ? kSsBand[b].blend : RD_BLEND_LERP_AS;
    s.ds.blendFix = kSsBand[b].fix;
    s.ds.colclamp = 1;
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    if (kSsBand[b].date) {
        s.ds.test.ate = 1;
        s.ds.test.atst = RD_ATST_GREATER;
        s.ds.test.aref = kSsBand[b].aref;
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

/* the DrawCB fillDrawCB fills for the pass: DATE by the snapshot (the
 * planner keeps it out of the key: a uniform), an RGBA32 texel; the fades
 * fold's words (rd_fades_fold.c's: steps R | G << 8 | B << 16 | K << 24,
 * their alphas a byte each, the bars' texel rows of the source a few rows
 * inside the band's) */
static void ssCb(IcoDrawCB *cb, uint32_t b, const RdDrawPass *dp, uint32_t sw, uint32_t sh)
{
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = dp->flags;
    if (kSsBand[b].textured) {
        cb->mode[0] |= SS_TEX;
    }
    if (kSsBand[b].date) {
        cb->mode[0] |= (uint32_t)ICO_DF_DATE;
    }
    cb->mode[1] = (uint32_t)ICO_TEXFMT_RGBA32 << 8;
    cb->mode[2] = dp->modeZ;
    cb->mode[3] = dp->aref;
    cb->blend[0] =
        rd__alpha_register(kSsBand[b].blend < RD_BLEND_COUNT ? kSsBand[b].blend : RD_BLEND_LERP_AS);
    cb->blend[1] = dp->fix;
    cb->blend[2] = 1u; /* COLCLAMP */
    cb->tex[0] = (float)sw;
    cb->tex[1] = (float)sh;
    cb->tex[2] = 1.0f / (float)sw;
    cb->tex[3] = 1.0f / (float)sh;
    if (kSsBand[b].fold) {
        const uint32_t y0 = sh * b / SS_BANDS, y1 = sh * (b + 1u) / SS_BANDS;
        cb->mode[0] |= (uint32_t)ICO_DF_FOLD;
        cb->aux0[0] = 0x3CC83Cu | (0x50u << 24);
        cb->aux0[1] = 0x8C1EDCu | (0x33u << 24);
        cb->aux0[2] = 0x10F0A0u | (0x21u << 24);
        cb->aux0[3] = 0xE0602Au | (0x6Au << 24);
        cb->aux1[0] = kSsBand[b].fold;
        cb->aux1[1] = 0x90A0B0C0u;
        cb->aux1[2] = (y0 + 3u) | ((y1 > 3u ? y1 - 3u : 0u) << 16);
    }
}

/* the six corners over the case's frame, the source magnified about 2.8
 * times with a fraction (sabotage: another colour) */
static void ssVerts(const SsCase *c, uint32_t b, uint32_t sw, uint32_t sh, bool sabotage,
                    IcoSpriteVertex v[6])
{
    const uint32_t ox = 2048u - (c->gsW >> 1), oy = 2048u - (c->gsH >> 1);
    const uint16_t x0 = (uint16_t)(16u * ox), y0 = (uint16_t)(16u * oy);
    const uint16_t x1 = (uint16_t)(16u * (ox + c->gsW)), y1 = (uint16_t)(16u * (oy + c->gsH));
    const float u0 = 0.3f, v0 = 0.45f, u1 = (float)sw - 0.7f, v1 = (float)sh - 0.2f;
    const uint16_t px[6] = {x0, x1, x0, x1, x1, x0};
    const uint16_t py[6] = {y0, y0, y1, y0, y1, y1};
    const float pu[6] = {u0, u1, u0, u1, u1, u0};
    const float pv[6] = {v0, v0, v1, v0, v1, v1};
    const uint8_t corner[6] = {0, 1, 2, 1, 3, 2};
    for (int i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = px[i];
        v[i].y = py[i];
        v[i].z = 0u;
        memcpy(v[i].rgba, kSsBand[b].c[corner[i]], 4);
        if (sabotage) {
            v[i].rgba[0] = (uint8_t)(v[i].rgba[0] ^ 0x10u);
        }
        v[i].u = pu[i];
        v[i].v = pv[i];
    }
}

/* the bands of the sprite cases (fades false: 0 .. SS_FOLD_BAND0 - 1) or of
   the reduction with the fades fold (SS_FOLD_BAND0 ..) */
static bool bandOf(uint32_t b, bool fades)
{
    return (b >= SS_FOLD_BAND0) == fades;
}

/* the float twin's run (rd_float_shadow.h): arm 1 draws the shadow composite's
 * case by sprite_float_date_gt_ps (ICO_RD_FLOAT_SHADOW=sabotage: by the
 * untextured entry, which must differ); its draws counted */
static bool s_fpArm;
static uint32_t s_fpDrawn;

static void sprRun(const SsCase *c, uint32_t ci, bool fades, bool sabotage, SsOut *o)
{
    const uint32_t w = c->w, h = c->h;
    const uint32_t sw = c->gsW * 10u / 28u + 3u, sh = c->gsH * 10u / 28u + 1u;
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (w * 4u + a - 1u) / a * a;
    const uint64_t srcOff = align4k((uint64_t)dPitch * h);
    const uint64_t snapOff = align4k(srcOff + (uint64_t)((sw * 4u + a - 1u) / a * a) * sh);
    const uint64_t upBytes = snapOff + (uint64_t)((w + a - 1u) / a * a) * h;
    SsScratch s;
    const bool ok = scratchMake(&s, w, h, upBytes, "rd sprite straight test");
    RhiTexture src = makeTex(sw, sh, RHI_FMT_RGBA8_UNORM, "rd sprite straight source");
    RhiTexture snap = makeTex(w, h, RHI_FMT_R8_UNORM, "rd sprite straight snapshot");
    RhiBuffer vb = rhi_create_buffer(
        &(RhiBufferDesc){(SS_BANDS + 1u) * 6u * sizeof(IcoSpriteVertex), RHI_BUF_VERTEX,
                         RHI_MEM_UPLOAD, "rd sprite straight corners"});
    uint8_t *m = ok ? (uint8_t *)rhi_map_buffer(s.up) : NULL;
    IcoSpriteVertex *vm = vb.id ? (IcoSpriteVertex *)rhi_map_buffer(vb) : NULL;
    RdDrawPass dp[SS_BANDS][4];
    int np[SS_BANDS];
    uint32_t sPitch = 0, rPitch = 0;
    if (!ok || !src.id || !snap.id || !m || !vm) {
        o->why = "no memory for its textures";
    }
    for (uint32_t b = 0; !o->why && b < SS_BANDS; b++) {
        np[b] = bandOf(b, fades) ? ssPasses(b, dp[b]) : 0;
        if (!bandOf(b, fades)) {
            continue;
        }
        if (np[b] <= 0) {
            o->why = "the screen planner gave no pass";
        }
    }
    if (!o->why) {
        for (uint32_t b = 0; b < SS_BANDS; b++) {
            ssVerts(c, b, sw, sh, false, vm + 6u * b);
        }
        /* the sabotage's band: the first of this test's */
        ssVerts(c, fades ? SS_FOLD_BAND0 : 0u, sw, sh, true, vm + 6u * SS_BANDS);
        rhi_unmap_buffer(vb);
        vm = NULL;
        fillDst(m, &s, w, h, 3u + ci);
        sPitch = fillTex(m, srcOff, sw, sh, 4u, 11u + ci);
        rPitch = fillTex(m, snapOff, w, h, 1u, 17u + ci);
        rhi_unmap_buffer(s.up);
        m = NULL;
    }
    RhiState ds = RHI_STATE_UNDEFINED, ss = RHI_STATE_UNDEFINED, rs = RHI_STATE_UNDEFINED;
    for (uint32_t arm = 0; !o->why && arm < 3u; arm++) {
        RhiCommandList cl = armList();
        if (!cl.id) {
            o->why = "no command list";
            break;
        }
        if (arm == 0u) {
            upload(cl, s.up, srcOff, sPitch, src, &ss, sw, sh);
            upload(cl, s.up, snapOff, rPitch, snap, &rs, w, h);
        }
        beginPass(cl, &s, &ds, w, h);
        const float tx = (float)w / (float)c->gsW, ty = (float)h / (float)c->gsH;
        const RdUniform frame =
            rd__frame_group_ex(c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)),
                               (float)(2048u - (c->gsH >> 1)), 1.0f / 16777216.0f, 1.0f, tx, ty);
        const RhiBindGroup g = rd__tex_group_date(
            src, rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP),
            snap);
        if (!g.id || !frame.group.id) {
            o->why = "no bind group";
        }
        for (uint32_t b = 0; !o->why && b < SS_BANDS; b++) {
            if (!bandOf(b, fades)) {
                continue;
            }
            const uint32_t y0 = h * b / SS_BANDS, y1 = h * (b + 1u) / SS_BANDS;
            const RhiRect band = {0, (int32_t)y0, w, y1 - y0};
            rhi_cmd_set_scissor(cl, &band);
            const bool sab = sabotage && arm == 1u && b == (fades ? SS_FOLD_BAND0 : 0u);
            rhi_cmd_set_vertex_buffer(
                cl, 0, vb, (uint64_t)(6u * (sab ? SS_BANDS : b) * sizeof(IcoSpriteVertex)));
            for (int j = 0; !o->why && j < np[b]; j++) {
                IcoDrawCB cb;
                ssCb(&cb, b, &dp[b][j], sw, sh);
                RdPipeKeyInt k = dp[b][j].key;
                const bool nd = (k.gs.nodual & (uint32_t)RD_NODUAL_ON) != 0u;
                const int cs = rd__sstr_case(k.gs.nodual, &cb);
                if (k.fs != RD_FS_SPRITE || cs < 0 || !rd__sstr_built(cs, nd) ||
                    !moduleOf(cs, nd).id) {
                    o->why = "a band's pass not a built case";
                    break;
                }
                if (arm == 1u) {
                    k.fs = (uint8_t)rd__sstr_fs(cs);
                    o->drawn[cs]++;
                    if (s_fpArm && cs == RD_SSTR_DATE_GT && !nd) {
                        k.fs = (uint8_t)(rd__float_shadow_sabotage(RD_FSH_COMP)
                                             ? rd__sstr_fs(RD_SSTR_FLAT)
                                             : rd__float_shadow_slot(RD_FSH_COMP));
                        s_fpDrawn++;
                    }
                }
                const RhiPipeline pp = rd__get_pipeline(&k);
                if (!pp.id) {
                    o->why = "its pipelines missing";
                    break;
                }
                rd__set_pipeline(cl, pp, &k);
                rd__bind_uniform(cl, 0, frame);
                rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                rhi_cmd_set_bind_group(cl, 2, g);
                rhi_cmd_draw(cl, 6, 0, 1);
            }
        }
        endArm(&s, cl, &ds);
        if (!o->why) {
            (void)readArm(&s, arm, w, h, o);
        }
    }
    compareArms(&s, w, h, ci, o);
    if (m) {
        rhi_unmap_buffer(s.up);
    }
    if (vm) {
        rhi_unmap_buffer(vb);
    }
    scratchFree(&s);
    if (src.id) {
        rhi_destroy_texture(src);
    }
    if (snap.id) {
        rhi_destroy_texture(snap);
    }
    if (vb.id) {
        rhi_destroy_buffer(vb);
    }
}

/* --- the fold: one composite and two, at FIX 24, 128, 39 then 38, 64 then 100;
 * then the fades fold on (the fades cases): one composite at FIX 24 with two
 * steps (the second bars-only, the fixed-function rounding), two at 39 then
 * 38 with four (the second and fourth bars-only, the GS's floor), the bars
 * a few rows inside each band's edges */

#define SF_BANDS 6u

static const struct {
    uint32_t n, fix[2], tint;
    uint32_t meta; /* the fades fold's aux1.x: 0 none */
} kSfBand[SF_BANDS] = {
    {1u, {24u, 0u}, 0x80808080u, 0u},
    {1u, {128u, 0u}, 0x808B8E95u, 0u},
    {2u, {39u, 38u}, 0x80808080u, 0u},
    {2u, {64u, 100u}, 0x80285A70u, 0u},
    {1u, {24u, 0u}, 0x80808080u, 2u | 8u | (1u << 5)},
    {2u, {39u, 38u}, 0x80907060u, 4u | (1u << 5) | (1u << 7)},
};

static void sfCb(IcoDrawCB *cb, uint32_t b, uint32_t w, uint32_t h, bool sabotage)
{
    memset(cb, 0, sizeof(*cb));
    uint32_t bw = 64u << 16;
    for (uint32_t k = 0; k < kSfBand[b].n; k++) {
        uint32_t fix = kSfBand[b].fix[k];
        if (sabotage && k == kSfBand[b].n - 1u) {
            fix = fix + 16u > 0x80u ? fix - 16u : fix + 16u;
        }
        bw |= fix << (8u * k);
        bw |= 1u << (24u + k);
        /* the composite's map of SCENE texel q into its texture: a scale a
           little off the halves and quarters, an offset of a fraction */
        float *mp = k == 0 ? cb->param : cb->uvRect;
        const float d = k == 0 ? 1.03f : 0.97f;
        mp[0] = 1.0f / ((float)w * d);
        mp[1] = 0.37f / (float)w;
        mp[2] = 1.0f / ((float)h * d);
        mp[3] = 0.61f / (float)h;
        cb->blend[1 + k] = k == 0 ? 0x80808080u : 0x80706050u;
        cb->mode[2 + k] = (uint32_t)ICO_DF_TCC_RGBA;
    }
    cb->blend[0] = bw;
    const uint32_t t = kSfBand[b].tint;
    cb->col[0] = t & 255u;
    cb->col[1] = (t >> 8) & 255u;
    cb->col[2] = (t >> 16) & 255u;
    cb->col[3] = t >> 24;
    cb->mode[0] = SS_TEX;
    cb->scale[0] = 1.0f; /* the reduction's whole offset */
    cb->scale[1] = 0.0f;
    if (kSfBand[b].meta) {
        /* the fades fold (rd_fades_fold.c's words): steps R | G << 8 | B << 16
           | K << 24, their alphas a byte each, the bars' SCENE rows (DISPLAY
           row y reads SCENE row y: scale.y 0) a few rows inside the band */
        const uint32_t dh = h / 2u, y0 = dh * b / SF_BANDS, y1 = dh * (b + 1u) / SF_BANDS;
        cb->mode[0] |= (uint32_t)ICO_DF_FOLD;
        cb->aux0[0] = 0x3CC83Cu | (0x50u << 24);
        cb->aux0[1] = 0x8C1EDCu | (0x33u << 24);
        cb->aux0[2] = 0x10F0A0u | (0x21u << 24);
        cb->aux0[3] = 0xE0602Au | (0x6Au << 24);
        cb->aux1[0] = kSfBand[b].meta;
        cb->aux1[1] = 0x90A0B0C0u;
        cb->aux1[2] = (y0 + 3u) | ((y1 > 3u ? y1 - 3u : 0u) << 16);
    }
}

static void foldRun(const SsCase *c, uint32_t ci, bool sabotage, SsOut *o)
{
    /* DISPLAY w x h / 2 from SCENE w x h, AA0 and AA1 at the GS frame's
       halves and quarters */
    const uint32_t w = c->w, h = c->h / 2u, scW = c->w + 2u, scH = c->h;
    const uint32_t a0w = c->gsW / 2u, a0h = 256u, a1w = c->gsW / 4u, a1h = 128u;
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (w * 4u + a - 1u) / a * a;
    const uint64_t scOff = align4k((uint64_t)dPitch * h);
    const uint64_t a0Off = align4k(scOff + (uint64_t)((scW * 4u + a - 1u) / a * a) * scH);
    const uint64_t a1Off = align4k(a0Off + (uint64_t)((a0w * 4u + a - 1u) / a * a) * a0h);
    const uint64_t upBytes = a1Off + (uint64_t)((a1w * 4u + a - 1u) / a * a) * a1h;
    SsScratch s;
    const bool ok = scratchMake(&s, w, h, upBytes, "rd sprite straight fold test");
    RhiTexture sc = makeTex(scW, scH, RHI_FMT_RGBA8_UNORM, "rd sprite straight fold scene");
    RhiTexture t0 = makeTex(a0w, a0h, RHI_FMT_RGBA8_UNORM, "rd sprite straight fold aa0");
    RhiTexture t1 = makeTex(a1w, a1h, RHI_FMT_RGBA8_UNORM, "rd sprite straight fold aa1");
    uint8_t *m = ok ? (uint8_t *)rhi_map_buffer(s.up) : NULL;
    uint32_t pSc = 0, p0 = 0, p1 = 0;
    if (!ok || !sc.id || !t0.id || !t1.id || !m) {
        o->why = "no memory for its textures";
    } else {
        fillDst(m, &s, w, h, 5u + ci);
        pSc = fillTex(m, scOff, scW, scH, 4u, 23u + ci);
        p0 = fillTex(m, a0Off, a0w, a0h, 4u, 29u + ci);
        p1 = fillTex(m, a1Off, a1w, a1h, 4u, 37u + ci);
        rhi_unmap_buffer(s.up);
        m = NULL;
    }
    const RdPipeKeyInt kr = rd__soft_fold_key();
    RhiState ds = RHI_STATE_UNDEFINED, ss = RHI_STATE_UNDEFINED, s0 = RHI_STATE_UNDEFINED,
             s1 = RHI_STATE_UNDEFINED;
    for (uint32_t arm = 0; !o->why && arm < 3u; arm++) {
        RhiCommandList cl = armList();
        if (!cl.id) {
            o->why = "no command list";
            break;
        }
        if (arm == 0u) {
            upload(cl, s.up, scOff, pSc, sc, &ss, scW, scH);
            upload(cl, s.up, a0Off, p0, t0, &s0, a0w, a0h);
            upload(cl, s.up, a1Off, p1, t1, &s1, a1w, a1h);
        }
        beginPass(cl, &s, &ds, w, h);
        RhiBinding bd[4];
        memset(bd, 0, sizeof(bd));
        bd[0].slot = 1;
        bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
        bd[0].texture = sc;
        bd[0].aspect = RHI_ASPECT_COLOR;
        bd[1].slot = 1;
        bd[1].type = RHI_BIND_SAMPLER;
        bd[1].sampler =
            rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
        bd[2].slot = 2;
        bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
        bd[2].texture = t1; /* the first composite's: AA1 */
        bd[2].aspect = RHI_ASPECT_COLOR;
        bd[3].slot = 3;
        bd[3].type = RHI_BIND_SAMPLED_TEXTURE;
        bd[3].texture = t0; /* the second's: AA0 */
        bd[3].aspect = RHI_ASPECT_COLOR;
        const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex3, bd, 4);
        const RdUniform frame = rd__frame_group(w, h, 0.0f, 0.0f);
        if (!g.id || !frame.group.id) {
            o->why = "no bind group";
        }
        for (uint32_t b = 0; !o->why && b < SF_BANDS; b++) {
            const uint32_t y0 = h * b / SF_BANDS, y1 = h * (b + 1u) / SF_BANDS;
            const RhiRect band = {0, (int32_t)y0, w, y1 - y0};
            rhi_cmd_set_scissor(cl, &band);
            IcoDrawCB cb;
            sfCb(&cb, b, scW, scH, sabotage && arm == 1u && b == 0u);
            RdPipeKeyInt k = kr;
            if (arm == 1u) {
                const int cs = rd__sstr_fold_case(&cb);
                if (cs < 0) {
                    o->why = "a band not a fold case";
                    break;
                }
                k.fs = (uint8_t)rd__sstr_fs(cs);
                o->drawn[cs]++;
            }
            const RhiPipeline pp = rd__get_pipeline(&k);
            if (!pp.id) {
                o->why = "its pipelines missing";
                break;
            }
            rd__set_pipeline(cl, pp, &k);
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, rd__draw_group(&cb));
            rhi_cmd_set_bind_group(cl, 2, g);
            rhi_cmd_draw(cl, 3, 0, 1);
        }
        endArm(&s, cl, &ds);
        if (!o->why) {
            (void)readArm(&s, arm, w, h, o);
        }
    }
    compareArms(&s, w, h, ci, o);
    if (m) {
        rhi_unmap_buffer(s.up);
    }
    scratchFree(&s);
    if (sc.id) {
        rhi_destroy_texture(sc);
    }
    if (t0.id) {
        rhi_destroy_texture(t0);
    }
    if (t1.id) {
        rhi_destroy_texture(t1);
    }
}

/* --- the present: the box blit linear, nearest mirrored, linear cropped,
 * each with and without the colour adjustment */

#define SB_BANDS 6u

static void sbCb(IcoDrawCB *cb, uint32_t b, uint32_t sw, uint32_t sh, bool sabotage)
{
    memset(cb, 0, sizeof(*cb));
    for (int i = 0; i < 4; i++) {
        cb->col[i] = 0x80;
    }
    cb->mode[0] = SS_TEX;
    const uint32_t form = b % 3u;
    const float crop = form == 2u ? 3.5f : 0.0f;
    float u0 = crop, u1 = (float)sw - crop;
    if (form == 1u) {
        const float t = u0;
        u0 = u1;
        u1 = t; /* mirrored */
    }
    if (sabotage) {
        u0 += 1.0f;
        u1 += 1.0f;
    }
    cb->uvRect[0] = u0;
    cb->uvRect[2] = u1;
    cb->uvRect[3] = (float)sh;
    cb->tex[0] = (float)sw;
    cb->tex[1] = (float)sh;
    cb->tex[2] = 1.0f / (float)sw;
    cb->tex[3] = 1.0f / (float)sh;
    /* the colour adjustment's four factors (tone.hlsli), none the identity */
    cb->param[0] = 1.08f;
    cb->param[1] = 0.92f;
    cb->param[2] = 1.24f;
    cb->param[3] = 0.86f;
}

static void blitRun(const SsCase *c, uint32_t ci, bool sabotage, SsOut *o)
{
    const uint32_t w = c->w, h = c->h, sw = c->gsW, sh = c->gsH;
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (w * 4u + a - 1u) / a * a;
    const uint64_t srcOff = align4k((uint64_t)dPitch * h);
    const uint64_t upBytes = srcOff + (uint64_t)((sw * 4u + a - 1u) / a * a) * sh;
    SsScratch s;
    const bool ok = scratchMake(&s, w, h, upBytes, "rd sprite straight present test");
    RhiTexture src = makeTex(sw, sh, RHI_FMT_RGBA8_UNORM, "rd sprite straight present source");
    uint8_t *m = ok ? (uint8_t *)rhi_map_buffer(s.up) : NULL;
    uint32_t sPitch = 0;
    if (!ok || !src.id || !m) {
        o->why = "no memory for its textures";
    } else {
        fillDst(m, &s, w, h, 7u + ci);
        sPitch = fillTex(m, srcOff, sw, sh, 4u, 41u + ci);
        rhi_unmap_buffer(s.up);
        m = NULL;
    }
    RhiState ds = RHI_STATE_UNDEFINED, ss = RHI_STATE_UNDEFINED;
    for (uint32_t arm = 0; !o->why && arm < 3u; arm++) {
        RhiCommandList cl = armList();
        if (!cl.id) {
            o->why = "no command list";
            break;
        }
        if (arm == 0u) {
            upload(cl, s.up, srcOff, sPitch, src, &ss, sw, sh);
        }
        beginPass(cl, &s, &ds, w, h);
        const RdUniform frame = rd__frame_group(w, h, 0.0f, 0.0f);
        if (!frame.group.id) {
            o->why = "no bind group";
        }
        for (uint32_t b = 0; !o->why && b < SB_BANDS; b++) {
            const uint32_t y0 = h * b / SB_BANDS, y1 = h * (b + 1u) / SB_BANDS;
            const RhiRect band = {0, (int32_t)y0, w, y1 - y0};
            rhi_cmd_set_scissor(cl, &band);
            const bool tone = b >= 3u;
            const RdFilter f = b % 3u == 1u ? RD_FILTER_NEAREST : RD_FILTER_LINEAR;
            const RhiBindGroup g =
                rd__tex_group(src, rd__sampler(f, f, RD_WRAP_CLAMP, RD_WRAP_CLAMP));
            IcoDrawCB cb;
            sbCb(&cb, b, sw, sh, sabotage && arm == 1u && b == 0u);
            RdPipeKeyInt k =
                rd__post_key(RD_VS_BLIT, tone ? RD_FS_BLIT_TONE : RD_FS_BLIT, RHI_FMT_RGBA8_UNORM);
            if (arm == 1u) {
                const int cs = rd__sstr_blit_case(&cb, tone);
                if (cs < 0) {
                    o->why = "a band not a present case";
                    break;
                }
                k.fs = (uint8_t)rd__sstr_fs(cs);
                o->drawn[cs]++;
            }
            const RhiPipeline pp = rd__get_pipeline(&k);
            if (!pp.id || !g.id) {
                o->why = "its pipelines missing";
                break;
            }
            rd__set_pipeline(cl, pp, &k);
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, rd__draw_group(&cb));
            rhi_cmd_set_bind_group(cl, 2, g);
            rhi_cmd_draw(cl, 3, 0, 1);
        }
        endArm(&s, cl, &ds);
        if (!o->why) {
            (void)readArm(&s, arm, w, h, o);
        }
    }
    compareArms(&s, w, h, ci, o);
    if (m) {
        rhi_unmap_buffer(s.up);
    }
    scratchFree(&s);
    if (src.id) {
        rhi_destroy_texture(src);
    }
}

/* the modules of self-test t's entries made (this build's: the _nodual
 * twins without dual-source blending); false when one is missing */
static bool makeModules(int t, char *missing, size_t size)
{
    bool all = true;
    for (int c = 0; c < RD_SSTR_COUNT; c++) {
        if (kEntry[c].test != t) {
            continue;
        }
        const bool nd = spriteTest(t) && g_rd.noDual;
        if (!rd__sstr_built(c, nd)) {
            continue;
        }
        const int fs = rd__sstr_fs(c);
        RhiShader *slot = nd ? &g_rd.fsNoDual[fs] : &g_rd.fs[fs];
        char name[64];
        snprintf(name, sizeof(name), "%s%s", kEntry[c].name, nd ? "_nodual" : "");
        if (!slot->id && ico_find_shader(name)) {
            *slot = rd__make_shader(name);
        }
        if (!slot->id) {
            snprintf(missing, size, "%s", name);
            all = false;
        }
    }
    return all;
}

/* the shadow composite's float twin: the sprite test's two cases again, arm
 * 1 drawing its case by sprite_float_date_gt_ps, byte for byte against
 * sprite_ps (rd_float_shadow.h); dual-source alone */
static void fpSelftest(void)
{
    char missing[96] = "";
    if (g_rd.noDual) {
        rd__float_shadow_test_set(RD_FSH_COMP, 2, "not run: no dual-source blending");
        return;
    }
    if (!rd__float_shadow_make(RD_FSH_COMP, missing, sizeof(missing))) {
        rd__float_shadow_test_set(RD_FSH_COMP, strcmp(missing, "off") == 0 ? 0 : 2, missing);
        return;
    }
    SsOut o;
    memset(&o, 0, sizeof(o));
    o.bad = -1;
    s_fpArm = true;
    s_fpDrawn = 0;
    rd__float_shadow_testing(true);
    uint32_t at = 0;
    for (uint32_t i = 0; i < 2u && !o.why && o.bad < 0; i++) {
        at = i;
        sprRun(&kCases[i], i, false, false, &o);
    }
    rd__float_shadow_testing(false);
    s_fpArm = false;
    char w[200];
    int st = 2;
    if (o.why) {
        snprintf(w, sizeof(w), "not run: %s, case %s", o.why, kCases[at].name);
    } else if (!s_fpDrawn) {
        snprintf(w, sizeof(w), "not run: no draw by sprite_float_date_gt_ps: the path did not run");
    } else if (o.bad >= 0) {
        snprintf(w, sizeof(w),
                 "failed at texel %d of case %s: %02X%02X%02X%02X for %02X%02X%02X%02X: today's "
                 "entry draws the shadow composites%s",
                 o.bad, kCases[o.badCase].name, o.got[0], o.got[1], o.got[2], o.got[3], o.want[0],
                 o.want[1], o.want[2], o.want[3],
                 rd__float_shadow_sabotage(RD_FSH_COMP) ? ", ICO_RD_FLOAT_SHADOW=sabotage" : "");
    } else {
        st = 1;
        snprintf(w, sizeof(w),
                 "passed: %llu texels the same as sprite_ps at 3040x1440 and 2x, %u draws by "
                 "sprite_float_date_gt_ps",
                 (unsigned long long)o.texels, s_fpDrawn);
    }
    rd__float_shadow_test_set(RD_FSH_COMP, st, w);
}

static void selftestOne(int t)
{
    s_ss.test[t] = 0;
    s_ss.words[t][0] = '\0';
    bool asked = false;
    for (int g = 0; g < RD_SSTR_G_COUNT; g++) {
        asked = asked || (rd__sstr_group_test(g) == t && wantedGroup(g));
    }
    if (!asked) {
        return; /* not asked here: nothing made, nothing to check */
    }
    if (t == RD_SSTR_T_FOLD && !g_rd.fs[RD_FS_SOFT_FOLD].id) {
        /* the fold is off for this start: nothing of it drawn, nothing to
           check (not a refusal) */
        snprintf(s_ss.words[t], sizeof(s_ss.words[t]), "not run: soft_fold_ps not made");
        return;
    }
    s_ss.test[t] = 2;
    char missing[64] = "";
    if (!makeModules(t, missing, sizeof(missing))) {
        snprintf(s_ss.words[t], sizeof(s_ss.words[t]), "not run: no %s module in the shader table",
                 missing);
        return;
    }
    const bool sabotage = s_ss.env == 2;
    SsOut o;
    memset(&o, 0, sizeof(o));
    o.bad = -1;
    uint32_t at = 0;
    for (uint32_t i = 0; i < 2u && !o.why && o.bad < 0; i++) {
        at = i;
        if (spriteTest(t)) {
            sprRun(&kCases[i], i, t == RD_SSTR_T_FADES, sabotage, &o);
        } else if (t == RD_SSTR_T_FOLD) {
            foldRun(&kCases[i], i, sabotage, &o);
        } else {
            blitRun(&kCases[i], i, sabotage, &o);
        }
    }
    /* every entry of this build drawn: the path ran */
    uint32_t entries = 0;
    for (int c = 0; c < RD_SSTR_COUNT && !o.why && o.bad < 0; c++) {
        const bool nd = spriteTest(t) && g_rd.noDual;
        if (kEntry[c].test == t && rd__sstr_built(c, nd)) {
            entries++;
            if (!o.drawn[c]) {
                o.why = "an entry not drawn: the path did not run";
            }
        }
    }
    /* no brackets in the words: the tests read them up to the next ')' */
    if (!o.why && o.bad < 0) {
        s_ss.test[t] = 1;
        snprintf(s_ss.words[t], sizeof(s_ss.words[t]),
                 "passed: %llu texels the same, %u entries, at 3040x1440 and 2x",
                 (unsigned long long)o.texels, entries);
    } else if (o.why) {
        snprintf(s_ss.words[t], sizeof(s_ss.words[t]), "not run: %s, case %s", o.why,
                 kCases[at].name);
    } else {
        snprintf(s_ss.words[t], sizeof(s_ss.words[t]),
                 "failed at texel %d of case %s, %s: %02X%02X%02X%02X for %02X%02X%02X%02X%s",
                 o.bad, kCases[o.badCase].name,
                 o.badArm == 2 ? "the reference not steady" : "the straight entries apart",
                 o.got[0], o.got[1], o.got[2], o.got[3], o.want[0], o.want[1], o.want[2], o.want[3],
                 sabotage ? ", ICO_RD_SPRITE_STRAIGHT=sabotage" : "");
    }
    if (t == RD_SSTR_T_SPRITE && s_ss.test[t] == 1) {
        fpSelftest();
    }
    rd__log("sprite straight: self-test of the %s entries against %s: %s", kTestWhat[t],
            spriteTest(t) ? "sprite_ps"
                          : (t == RD_SSTR_T_FOLD ? "soft_fold_ps" : "blit_ps and blit_tone_ps"),
            s_ss.words[t]);
}

bool rd__sstr_selftest(void)
{
    bool ok = true;
    for (unsigned i = 0; i < SS_PEND; i++) {
        s_ss.q[i].live = false;
    }
    s_ss.nQ = 0;
    if (g_rd.inited && g_rd.hasDevice && wantedAny()) {
        for (int t = 0; t < RD_SSTR_T_COUNT; t++) {
            selftestOne(t);
            ok = ok && s_ss.test[t] != 2;
        }
    }
    stateNote();
    return ok;
}
