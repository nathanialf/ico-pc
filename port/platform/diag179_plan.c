/*
 * port/platform/diag179_plan.c
 *
 * Issue 179's test build, its pure parts (diag179_plan.h).
 */
#include "diag179_plan.h"

#include "attempt_ledger.h" /* the rows the steps cover */
#include "bench_plan.h"     /* the kept frames' kinds */

#include <limits.h>
#include <stdarg.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ the steps */

/* In order: a group's journey, its start, its safe bench steps, its risky
   ones, its live configurations.  The words are the player's and the
   result's (plain, no internal names). */
static const IcoD179Step k_steps[] = {
    /* Stage 1: G1, every step that cannot lose the device (the safe base,
       the costs, the picture checks, the live pacing on the safe forms).
       Stage 2, after the stage 1 results are shared (ico_d179_gate): the
       known loss triggers by what they answer for their risk, G4's
       reproduction, the compaction's first sub-steps, then the rest */
    /* G1: the safe base B0 (v0.11.16's second start, every attempt off) */
    {"journey", ICO_D179_G1, ICO_D179_K_JOURNEY, 0, 0, 0,
     "playing the opening by itself and keeping pictures of it"},
    {"base_self", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_NONE, 1, 0,
     "the safe settings drawn again and again: do they give the same picture each time"},
    {"passes", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_PASSES, 1, 0,
     "timing every part of every picture"},
    {"occlusion", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_OCCLUSION, 1, 0,
     "skipping what is hidden behind walls"},
    {"date_one", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_DATE_ONE, 1, 0,
     "shadows: one shared stencil set-up"},
    {"date_setup", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_DATE_SETUP, 0, 0,
     "shadows: the cost of the stencil set-ups"},
    {"volume_fs", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_VOLUME_FS, 1, 0,
     "shadows: the shadow shapes drawn the short way"},
    {"own_pass", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_OWN_PASS, 1, 0,
     "shadows: the shadow shapes in a pass of their own"},
    {"shadow_box", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_SHADOW_BOX, 1, 0,
     "shadows: every shadow drawn whole, none skipped"},
    {"paste_spec", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_PASTE_SPEC, 1, 0,
     "glow: drawn the short way"},
    {"lamps_1x", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_LAMPS_1X, 0, 0,
     "glow: the lamps' light at one sample (changes the picture)"},
    {"lamps_full", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_LAMPS_FULL, 0, 0,
     "glow: the lamps' light at full size (changes the picture)"},
    {"clear_due", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_CLEAR_DUE, 1, 0,
     "a work picture cleared later"},
    {"crack_off", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_CRACK_OFF, 0, 0,
     "the fog's gap filling off (changes the picture)"},
    {"scene_present", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_SCENE_PRESENT, 0, 0,
     "the picture shown without its last reduction (changes the picture)"},
    {"cut_carry", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_CUT_CARRY, 1, 0,
     "a clear carried into the next pass, the other way"},
    {"cut_skip", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_CUT_SKIP, 1, 0,
     "a clear left out where it is not seen, the other way"},
    {"cut_last", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_CUT_LAST, 1, 0,
     "a pass's last store left out, the other way"},
    /* one live configuration on the proven base (the release's own pacing),
       so pacing on it is on the disc, and in the share zip made at the
       part's end, before the pre-pass part runs */
    {"live_base", ICO_D179_G1, ICO_D179_K_LIVE, ICO_D179_LIVE_ORIG_ONE, 0, 0,
     "smoothness on the safe settings: the game's own rate, one picture at a time"},
    /* G2l (stage 1): the vertex pre-pass by the compute record with every
       speed-up off, no start-up test, no compaction, no one-pass blend (the
       form v0.11.7 ran on this phone for ten minutes without a loss: its
       log, v0118/evidence/179/unz/ico-pc.log); its baseline (the vertex
       against the pixel cost's pre-pass half), then the live phase in the
       release's own form: the opening played again, the first room held
       under each pacing configuration in turn, a second round only on
       drift */
    {"base_lean", ICO_D179_G2L, ICO_D179_K_BENCH, ICO_D179_SW_NONE, 1, 0,
     "the vertex pre-pass, every speed-up off: the same picture each time"},
    {"journey2", ICO_D179_G2L, ICO_D179_K_JOURNEY, 0, 0, 0,
     "playing the opening again to the first room"},
    {"live_orig_one", ICO_D179_G2L, ICO_D179_K_LIVE, ICO_D179_LIVE_ORIG_ONE, 0, 0,
     "smoothness: the game's own rate, one picture at a time"},
    {"live_orig_two", ICO_D179_G2L, ICO_D179_K_LIVE, ICO_D179_LIVE_ORIG_TWO, 0, 0,
     "smoothness: the game's own rate, two pictures at a time"},
    {"live_free_one", ICO_D179_G2L, ICO_D179_K_LIVE, ICO_D179_LIVE_FREE_ONE, 0, 0,
     "smoothness: as fast as it goes, one picture at a time"},
    {"live_free_two", ICO_D179_G2L, ICO_D179_K_LIVE, ICO_D179_LIVE_FREE_TWO, 0, 0,
     "smoothness: as fast as it goes, two pictures at a time"},
    {"live_res", ICO_D179_G2L, ICO_D179_K_LIVE, ICO_D179_LIVE_RES, 0, 0,
     "smoothness: the other picture size"},
    {"live_orig_one_b", ICO_D179_G2L, ICO_D179_K_LIVE, ICO_D179_LIVE_ORIG_ONE, 0, 0,
     "smoothness again: the game's own rate, one picture at a time"},
    {"live_orig_two_b", ICO_D179_G2L, ICO_D179_K_LIVE, ICO_D179_LIVE_ORIG_TWO, 0, 0,
     "smoothness again: the game's own rate, two pictures at a time"},
    {"live_free_one_b", ICO_D179_G2L, ICO_D179_K_LIVE, ICO_D179_LIVE_FREE_ONE, 0, 0,
     "smoothness again: as fast as it goes, one picture at a time"},
    {"live_free_two_b", ICO_D179_G2L, ICO_D179_K_LIVE, ICO_D179_LIVE_FREE_TWO, 0, 0,
     "smoothness again: as fast as it goes, two pictures at a time"},
    {"live_res_b", ICO_D179_G2L, ICO_D179_K_LIVE, ICO_D179_LIVE_RES, 0, 0,
     "smoothness again: the other picture size"},
#if ICO_DIAG179_DRYLOSS
    /* the owner's dry-run build alone (package diag179-dry): the loss
       recovery on a phone that does not lose the device by itself, first in
       stage 2; each risky, never run again; the results' "dry run" lines.
       Neither reaches outside the app (a reported-loss fake, the process
       ending itself) */
    {"dry_fake_loss", ICO_D179_GDRY, ICO_D179_K_BENCH, ICO_D179_SW_DRY_FAKE, 0, 1,
     "issue 179's dry run: a device loss faked in the middle of a step"},
    {"dry_kill", ICO_D179_GDRY, ICO_D179_K_BENCH, ICO_D179_SW_DRY_KILL, 0, 1,
     "issue 179's dry run: the app ended outright in the middle of a step"},
#endif
    /* G4: v0.11.16's first start on this phone, exactly: the speed-ups' start-up
       tests (the twins' replay 28 among them) with the compaction drawn; first
       without the breadcrumbs (the true timing), again with them from the first
       pass after a loss (ico_d179_end).  Its companions are G2's start (the
       twins, no compaction) and G3's (the compaction, no twins).  Before G3,
       its reopens kept (ico_d179_start) */
    {"g4_start", ICO_D179_G4, ICO_D179_K_START, 0, 0, 1,
     "starting as the version that closed: the speed-ups' tests with the compaction on"},
    /* G3: the index compaction, last */
    {"g3_start", ICO_D179_G3, ICO_D179_K_START, 0, 0, 1,
     "starting with the index compaction's own start-up test"},
    {"base_self4", ICO_D179_G3, ICO_D179_K_BENCH, ICO_D179_SW_NONE, 1, 1,
     "the compaction's memory layout, its gate shut (no list made, none drawn)"},
    {"c_none", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_NONE, 1, 1,
     "compaction: its lists made, no draw drawn from them"},
    {"c_one", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_ONE, 1, 1,
     "compaction: one draw a picture, the shape that passed before"},
    {"c_aligned", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_ALIGNED, 1, 1,
     "compaction: the draws starting at a multiple of 4"},
    {"c_unaligned", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_UNALIGNED, 1, 1,
     "compaction: the draws starting elsewhere"},
    {"c_list0", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_LIST0, 1, 1,
     "compaction: the first list's draws"},
    {"c_other", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_OTHER, 1, 1,
     "compaction: the other lists' draws"},
    {"c_low", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_LOW, 1, 1,
     "compaction: the draws placed early in its buffer"},
    {"c_high", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_HIGH, 1, 1,
     "compaction: the draws placed late in its buffer"},
    {"c_all", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_ALL, 1, 1, "compaction: every draw"},
    {"c_half1", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_ALL, 1, 1, "compaction: half the draws"},
    {"c_half2", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_ALL, 1, 1, "compaction: half the draws"},
    {"c_half3", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_ALL, 1, 1, "compaction: half the draws"},
    {"c_half4", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_ALL, 1, 1, "compaction: half the draws"},
    {"c_half5", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_ALL, 1, 1, "compaction: half the draws"},
    {"c_half6", ICO_D179_G3, ICO_D179_K_CMP, ICO_D179_CMP_ALL, 1, 1, "compaction: half the draws"},
    /* G1r (stage 2): the safe settings again, for their one risky step:
       the form of the first loss on this phone (narrowed barriers and the
       uploads' order with them) */
    {"scopes_narrow", ICO_D179_G1R, ICO_D179_K_BENCH, ICO_D179_SW_SCOPES_NARROW, 1, 1,
     "the graphics chip's waits between passes made narrower"},
    /* G2: the vertex pre-pass by the compute record */
    {"g2_start", ICO_D179_G2, ICO_D179_K_START, 0, 0, 1,
     "starting with the vertex pre-pass and the speed-ups' own start-up tests"},
    {"base_self2", ICO_D179_G2, ICO_D179_K_BENCH, ICO_D179_SW_NONE, 1, 0,
     "the vertex pre-pass drawn again and again: the same picture each time"},
    {"ab_zero", ICO_D179_G2, ICO_D179_K_BENCH, ICO_D179_SW_AB_ZERO, 1, 1,
     "speed-up: triangles too small to draw left out"},
    {"ab_nodiscard", ICO_D179_G2, ICO_D179_K_BENCH, ICO_D179_SW_AB_NODISCARD, 1, 1,
     "speed-up: the shorter pixel programs where a triangle is wholly in view"},
    {"ab_nd_camera", ICO_D179_G2, ICO_D179_K_BENCH, ICO_D179_SW_AB_ND_CAMERA, 1, 1,
     "speed-up: the shorter pixel programs near the camera"},
    {"ab_fastps", ICO_D179_G2, ICO_D179_K_BENCH, ICO_D179_SW_AB_FASTPS, 1, 1,
     "speed-up: the faster pixel programs"},
    {"ab_onepass", ICO_D179_G2, ICO_D179_K_BENCH, ICO_D179_SW_AB_ONEPASS, 1, 1,
     "speed-up: see-through surfaces in one pass (the small form)"},
    /* G2b: the start-time forms */
    {"g2b_start", ICO_D179_G2B, ICO_D179_K_START, 0, 0, 1,
     "starting with every corner read and the whole one-pass form"},
    {"base_self3", ICO_D179_G2B, ICO_D179_K_BENCH, ICO_D179_SW_NONE, 1, 0,
     "every corner read: the same picture each time, and against the part before"},
    {"ab_onepass_full", ICO_D179_G2B, ICO_D179_K_BENCH, ICO_D179_SW_AB_ONEPASS, 1, 1,
     "see-through surfaces in one pass, the whole form (the old wrong pictures' form)"},
};

#define N_STEPS ((int)(sizeof(k_steps) / sizeof(k_steps[0])))
_Static_assert(sizeof(k_steps) / sizeof(k_steps[0]) <= ICO_D179_STEPS_MAX, "the steps' table");

const IcoD179Step *ico_d179_steps(int *n)
{
    if (n) {
        *n = N_STEPS;
    }
    return k_steps;
}

int ico_d179_step_index(const char *id)
{
    for (int i = 0; id && i < N_STEPS; i++) {
        if (strcmp(k_steps[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

const char *ico_d179_state_word(int state)
{
    switch (state) {
    case ICO_D179_TODO:
        return "to do";
    case ICO_D179_RUNNING:
        return "running";
    case ICO_D179_DONE:
        return "done";
    case ICO_D179_LOST:
        return "lost the device";
    case ICO_D179_NA:
        return "not applicable";
    case ICO_D179_SKIPPED:
        return "skipped";
    case ICO_D179_PAUSED:
        return "paused";
    default:
        return "unknown";
    }
}

const char *ico_d179_group_words(int group)
{
    switch (group) {
    case ICO_D179_G1:
        return "the safe settings (every attempt off, as the second start of v0.11.16)";
    case ICO_D179_G2:
        return "the vertex pre-pass on (as v0.11.7 to v0.11.15)";
    case ICO_D179_G2B:
        return "two start-time forms (every corner read, the whole one-pass blend)";
    case ICO_D179_G3:
        return "the index compaction (the device losses of v0.11.6 and v0.11.16)";
    case ICO_D179_G4:
        return "the start of v0.11.16 itself (the speed-ups' tests with the compaction on)";
    case ICO_D179_G2L:
        return "the vertex pre-pass on, every speed-up off (as v0.11.7 ran on this phone)";
    case ICO_D179_G1R:
        return "the safe settings, with the graphics chip's waits narrower";
    case ICO_D179_GDRY:
        return "the safe settings, the dry run's losses";
    default:
        return "none";
    }
}

/* ------------------------------------------------------ the ledger */

/* Every attempt-ledger row (attempt_ledger.h), in its order: the step that
   runs it here, or why none does on this phone.  A new row without one
   here does not build (the assert), and diag179_plan's test checks the
   order and that each step named exists. */
typedef struct Cover {
    int row;
    const char *step;
    const char *why;
} Cover;

static const Cover k_cover[] = {
    {ICO_ATT_FEW_CORES, NULL, "a processor-core rule, the same in every part: no drawing change"},
    {ICO_ATT_PIPE_SET_CORES, NULL, "a processor-core rule for the start-up set: no drawing change"},
    {ICO_ATT_CAPTURE_TWO_STEP, NULL, "how a slow-scene capture is copied: no drawing change"},
    {ICO_ATT_FLAT0, "base_self3", NULL},
    {ICO_ATT_DATE_ONE, "date_one", NULL},
    {ICO_ATT_EMPTY_SKIP, "shadow_box", NULL},
    {ICO_ATT_NO_VOLUME_BREAK, NULL, "the PowerVR's and MoltenVK's alone"},
    {ICO_ATT_ADRENO_A, NULL, "Qualcomm's driver alone"},
    {ICO_ATT_ADRENO_B, NULL, "removed from every build"},
    {ICO_ATT_SUBPASS, NULL,
     "off on this driver since a lost start, a start-up probe this build never runs"},
    {ICO_ATT_BLEND_CONST, NULL, "not in this build"},
    {ICO_ATT_COMPACTION, "c_all", NULL},
    {ICO_ATT_VU_COMPUTE_CLASS, "g2_start", NULL},
    {ICO_ATT_TURN_FOLD, NULL, "off by default: the present's turn, not in question here"},
    {ICO_ATT_REC_NEED, "g2_start", NULL},
    {ICO_ATT_PACE_GPU, NULL, "not applicable where the pictures are paced (this phone's settings)"},
    {ICO_ATT_AS_MADE_TIMER, NULL,
     "not applicable where the pictures are paced (this phone's settings)"},
    {ICO_ATT_PACE_SCREEN, NULL,
     "not applicable where the pictures are paced (this phone's settings)"},
    {ICO_ATT_PACE_EVEN, NULL,
     "not applicable where the pictures are paced (this phone's settings)"},
    {ICO_ATT_PASTE_SPEC, "paste_spec", NULL},
    {ICO_ATT_CHAIN3, NULL, "not in this build"},
    {ICO_ATT_VOLUME_FS, "volume_fs", NULL},
    {ICO_ATT_COMP_SPEC, NULL, "not applicable on this phone (the log's own words)"},
    {ICO_ATT_ROBUST_LINE, NULL, "a settings line's removal: no drawing change"},
    {ICO_ATT_SKIN_RESET_SKIP, NULL, "the skin check is off on this phone"},
    {ICO_ATT_PICTURE_HEALTH, NULL, "counts only, nothing switched"},
    {ICO_ATT_PIN_RELEASE, NULL, "a processor-core rule: no drawing change"},
    {ICO_ATT_SHADOW_COUNT, NULL,
     "decided by the device's own timing at the first shadowed scene, above 1x alone"},
    {ICO_ATT_SET_SIZE, NULL, "the start-up set's size: no drawing change"},
    {ICO_ATT_PLAIN_CAMERA, NULL, "the plain set's devices alone"},
    {ICO_ATT_SCENE_HOLD, NULL, "the paused picture's own: the steps draw their pictures whole"},
    {ICO_ATT_SKIN_PHONE, NULL, "the skin check is off on this phone"},
    {ICO_ATT_AB_ZERO, "ab_zero", NULL},
    {ICO_ATT_AB_NODISCARD, "ab_nodiscard", NULL},
    {ICO_ATT_AB_FASTPS, "ab_fastps", NULL},
    {ICO_ATT_AB_ND_CAMERA, "ab_nd_camera", NULL},
    {ICO_ATT_AB_ONEPASS, "ab_onepass", NULL},
    {ICO_ATT_NATIVE_DRAW, NULL, "the device table's row mali: on behind its start-up check"},
};

_Static_assert(sizeof(k_cover) / sizeof(k_cover[0]) == ICO_ATT_COUNT,
               "every attempt-ledger row has its step or its reason here (issue 179's test build)");

const char *ico_d179_cover(int row, int *rowAt, const char **why)
{
    if (row < 0 || row >= ICO_ATT_COUNT) {
        return NULL;
    }
    if (rowAt) {
        *rowAt = k_cover[row].row;
    }
    if (why) {
        *why = k_cover[row].why;
    }
    return k_cover[row].step;
}

/* ------------------------------------------------------- the progress */

static void diag179_put(char *out, size_t cap, size_t *at, const char *fmt, ...)
    __attribute__((format(printf, 4, 5)));

static void diag179_put(char *out, size_t cap, size_t *at, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    const size_t room = *at < cap ? cap - *at : 0;
    const int n = vsnprintf(room ? out + *at : NULL, room, fmt, ap);
    va_end(ap);
    if (n > 0) {
        *at += (size_t)n;
    }
}

/* a note or a what: one line, no end of line, no bar (the file's own) */
static void clean(char *dst, size_t cap, const char *src)
{
    size_t j = 0;
    for (size_t i = 0; src && src[i] && j + 1 < cap; i++) {
        const char c = src[i];
        dst[j++] = (c == '\n' || c == '\r' || c == '|') ? ' ' : c;
    }
    if (cap) {
        dst[j] = '\0';
    }
}

void ico_d179_new(IcoD179Progress *p, const char *build)
{
    memset(p, 0, sizeof(*p));
    p->started = 1;
    clean(p->build, sizeof(p->build), build ? build : "");
    p->nSteps = N_STEPS;
    p->inflight = -1;
    p->stoppedStep = p->crashedStep = -1;
    p->robust = -1;
}

/* ------------------------------------------------------ the live phase */

const char *ico_d179_live_words(int kind)
{
    switch (kind) {
    case ICO_D179_LIVE_ORIG_ONE:
        return "Frame rate Original, one picture on the graphics chip at a time";
    case ICO_D179_LIVE_ORIG_TWO:
        return "Frame rate Original, two pictures on the graphics chip at a time";
    case ICO_D179_LIVE_FREE_ONE:
        return "Frame rate uncapped (pictures in between), one at a time";
    case ICO_D179_LIVE_FREE_TWO:
        return "Frame rate uncapped (pictures in between), two at a time";
    case ICO_D179_LIVE_RES:
        return "Frame rate Original, one at a time, the other resolution step";
    default:
        return "none";
    }
}

void ico_d179_live_reset(IcoD179Live *l)
{
    memset(l, 0, sizeof(*l));
}

void ico_d179_live_add(IcoD179Live *l, int presented, double presentEndMs, int gpuValid,
                       double gpuMs, int interpolated, int followed, int recRunning, int subRunning,
                       uint32_t overWrites)
{
    if (gpuValid && gpuMs > 0.0 && l->nGpu < ICO_D179_LIVE_SAMPLES) {
        l->gpu[l->nGpu++] = (float)gpuMs;
    }
    if (followed) {
        l->followed++;
        l->recRunning += recRunning != 0;
        l->subRunning += subRunning != 0;
        l->overWrites += overWrites;
    }
    if (!presented || presentEndMs <= 0.0) {
        return;
    }
    if (l->pictures > 0 && presentEndMs > l->lastMs && l->nIv < ICO_D179_LIVE_SAMPLES) {
        l->iv[l->nIv++] = (float)(presentEndMs - l->lastMs);
    }
    if (l->pictures == 0) {
        l->firstMs = presentEndMs;
    }
    l->lastMs = presentEndMs;
    l->pictures++;
    l->interpolated += interpolated != 0;
}

static int cmp_float(const void *a, const void *b)
{
    const float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

/* the q-quantile of sorted v[0..n) (type 7) */
static float quant(const float *v, uint32_t n, double q)
{
    if (n == 0) {
        return 0.0f;
    }
    const double h = (n - 1) * q;
    const uint32_t lo = (uint32_t)h;
    const uint32_t hi = lo + 1 < n ? lo + 1 : lo;
    return (float)(v[lo] + (h - lo) * (v[hi] - v[lo]));
}

void ico_d179_live_finish(const IcoD179Live *l, IcoD179LiveRes *out)
{
    float iv[ICO_D179_LIVE_SAMPLES], gpu[ICO_D179_LIVE_SAMPLES];
    const uint8_t step = out->step;
    memset(out, 0, sizeof(*out));
    out->step = step;
    out->pictures = l->pictures;
    out->interpolated = l->interpolated;
    out->followed = l->followed;
    out->recRunning = l->recRunning;
    out->subRunning = l->subRunning;
    out->overWrites = l->overWrites;
    out->seconds = (float)((l->lastMs - l->firstMs) / 1000.0);
    out->rate = out->seconds > 0.0f && l->pictures > 1
                    ? (float)((l->pictures - 1) / (double)out->seconds)
                    : 0.0f;
    memcpy(iv, l->iv, sizeof(float) * l->nIv);
    memcpy(gpu, l->gpu, sizeof(float) * l->nGpu);
    qsort(iv, l->nIv, sizeof(float), cmp_float);
    qsort(gpu, l->nGpu, sizeof(float), cmp_float);
    out->ivMed = quant(iv, l->nIv, 0.5);
    out->ivP95 = quant(iv, l->nIv, 0.95);
    out->ivMax = l->nIv ? iv[l->nIv - 1] : 0.0f;
    uint32_t over = 0;
    for (uint32_t i = 0; i < l->nIv; i++) {
        over += iv[i] > 1.5f * out->ivMed;
    }
    out->stutter = l->nIv ? (float)over / (float)l->nIv : 0.0f;
    out->gpuMed = quant(gpu, l->nGpu, 0.5);
    out->gpuQ1 = quant(gpu, l->nGpu, 0.25);
    out->gpuQ3 = quant(gpu, l->nGpu, 0.75);
    /* the drift check: the two halves of the measuring, in order */
    if (l->nIv >= 8) {
        const uint32_t h = l->nIv / 2;
        float a[ICO_D179_LIVE_SAMPLES], b[ICO_D179_LIVE_SAMPLES];
        memcpy(a, l->iv, sizeof(float) * h);
        memcpy(b, l->iv + h, sizeof(float) * (l->nIv - h));
        qsort(a, h, sizeof(float), cmp_float);
        qsort(b, l->nIv - h, sizeof(float), cmp_float);
        const float ma = quant(a, h, 0.5), mb = quant(b, l->nIv - h, 0.5);
        uint32_t oa = 0, ob = 0;
        for (uint32_t i = 0; i < h; i++) {
            oa += a[i] > 1.5f * ma;
        }
        for (uint32_t i = 0; i < l->nIv - h; i++) {
            ob += b[i] > 1.5f * mb;
        }
        const float lo = ma < mb ? ma : mb, hi = ma < mb ? mb : ma;
        const float sa = (float)oa / (float)h, sb = (float)ob / (float)(l->nIv - h);
        out->drift =
            (uint8_t)((lo > 0.0f && hi > 1.15f * lo) || (sa > sb ? sa - sb : sb - sa) > 0.10f);
    }
}

size_t ico_d179_live_text(const IcoD179LiveRes *r, char *out, size_t cap)
{
    size_t at = 0;
    if (cap) {
        out[0] = '\0';
    }
    diag179_put(
        out, cap, &at,
        "%.1f pictures a second over %.1f s (%u pictures, %u of them in between); the "
        "intervals %.1f ms median, 95 %% under %.1f, longest %.1f, %.1f %% over 1.5 times the "
        "median; GPU %.1f ms a picture (%.1f-%.1f)",
        (double)r->rate, (double)r->seconds, (unsigned)r->pictures, (unsigned)r->interpolated,
        (double)r->ivMed, (double)r->ivP95, (double)r->ivMax, 100.0 * (double)r->stutter,
        (double)r->gpuMed, (double)r->gpuQ1, (double)r->gpuQ3);
    if (r->followed) {
        diag179_put(out, cap, &at,
                    "; the gap: of %u pictures followed, %u recorded and %u handed over while the "
                    "picture before was unfinished, %u writes over an unfinished reader",
                    (unsigned)r->followed, (unsigned)r->recRunning, (unsigned)r->subRunning,
                    (unsigned)r->overWrites);
    } else {
        diag179_put(out, cap, &at, "; the gap: no picture followed (the 10 s lines have it)");
    }
    if (r->extra[0]) {
        diag179_put(out, cap, &at, " (%s)", r->extra);
    }
    return at;
}

void ico_d179_live_keep(IcoD179Progress *p, const IcoD179LiveRes *r)
{
    for (int i = 0; i < p->nLive; i++) {
        if (p->live[i].step == r->step) {
            p->live[i] = *r; /* run again (a pause): the newest */
            return;
        }
    }
    if (p->nLive >= ICO_D179_LIVE_MAX) {
        memmove(&p->live[0], &p->live[1], sizeof(p->live[0]) * (ICO_D179_LIVE_MAX - 1));
        p->nLive = ICO_D179_LIVE_MAX - 1;
    }
    p->live[p->nLive++] = *r;
}

/* ---------------------------------------------------- the compaction */

static int open_state(int s);
/* the dry run's steps (the owner's build alone) take no breadcrumbs words in
   their note's tail; 1 for every step in the reporter's build */
#if ICO_DIAG179_DRYLOSS
#define D179_NOT_DRY(sw) ((sw) < ICO_D179_SW_DRY_FAKE)
#else
#define D179_NOT_DRY(sw) 1
#endif
static int g4_open(const IcoD179Progress *p);

int ico_d179_cmp_take(const IcoD179CmpFilter *f, IcoD179CmpState *s, uint32_t firstValue, int list0,
                      uint32_t place)
{
    int ok;
    switch (f->kind) {
    case ICO_D179_CMP_ONE:
        ok = (firstValue & 3u) == 0u && s->takes == 0u;
        break;
    case ICO_D179_CMP_ALIGNED:
        ok = (firstValue & 3u) == 0u;
        break;
    case ICO_D179_CMP_UNALIGNED:
        ok = (firstValue & 3u) != 0u;
        break;
    case ICO_D179_CMP_LIST0:
        ok = list0 != 0;
        break;
    case ICO_D179_CMP_OTHER:
        ok = list0 == 0;
        break;
    case ICO_D179_CMP_LOW:
        ok = s->half == 0u || place < s->half;
        break;
    case ICO_D179_CMP_HIGH:
        ok = s->half != 0u && place >= s->half;
        break;
    case ICO_D179_CMP_ALL:
        ok = 1;
        break;
    default: /* ICO_D179_CMP_NONE: planned, never drawn */
        ok = 0;
        break;
    }
    if (!ok) {
        return 0;
    }
    const uint32_t ord = s->ordinal++;
    if (ord < f->lo || ord >= f->hi) {
        return 0;
    }
    s->takes++;
    return 1;
}

const char *ico_d179_cmp_words(int kind)
{
    switch (kind) {
    case ICO_D179_CMP_ONE:
        return "one draw a picture starting at a multiple of 4";
    case ICO_D179_CMP_ALIGNED:
        return "the draws whose smallest drawn index value is a multiple of 4";
    case ICO_D179_CMP_UNALIGNED:
        return "the draws whose smallest drawn index value is not a multiple of 4";
    case ICO_D179_CMP_LIST0:
        return "list 0's draws";
    case ICO_D179_CMP_OTHER:
        return "the other lists' draws";
    case ICO_D179_CMP_LOW:
        return "the draws placed in the first half of the picture's lists";
    case ICO_D179_CMP_HIGH:
        return "the draws placed in the second half of the picture's lists";
    case ICO_D179_CMP_ALL:
        return "every draw";
    case ICO_D179_CMP_NONE:
        return "no draw (the lists made and kept, none drawn from them)";
    default:
        return "no draw";
    }
}

/* a sub-step's filter: the table's (its kind, every ordinal) unless planned */
static IcoD179CmpFilter cmp_of(const IcoD179Progress *p, int i)
{
    if (p->cmpSet[i]) {
        return p->cmp[i];
    }
    IcoD179CmpFilter f;
    f.kind = k_steps[i].sw;
    f.lo = 0;
    f.hi = UINT32_MAX;
    return f;
}

/* the draws a lost sub-step covers: its range's width, from its takes when
   they were read (the app ended after it), else its range, else 64 */
static uint32_t cmp_width(const IcoD179Progress *p, int i)
{
    const IcoD179CmpFilter f = cmp_of(p, i);
    if (p->takes[i] > 0u) {
        const uint32_t span = f.hi - f.lo;
        return p->takes[i] < span ? p->takes[i] : span;
    }
    return f.hi != UINT32_MAX ? f.hi - f.lo : 64u;
}

static void cmp_close(IcoD179Progress *p, int from, const char *note)
{
    for (int i = from; i < N_STEPS; i++) {
        if (k_steps[i].kind == ICO_D179_K_CMP && open_state(p->state[i])) {
            p->state[i] = ICO_D179_NA;
            clean(p->note[i], sizeof(p->note[i]), note);
        }
    }
}

static int cmp_next_inner(IcoD179Progress *p)
{
    const int one = ico_d179_step_index("c_one"), al = ico_d179_step_index("c_aligned"),
              un = ico_d179_step_index("c_unaligned"), all = ico_d179_step_index("c_all"),
              h0 = ico_d179_step_index("c_half1");
    const int none = ico_d179_step_index("c_none");
    if (one < 0 || al < 0 || un < 0 || all < 0 || h0 < 0 || none < 0) {
        return -1;
    }
    /* first the plan and its keep stage alone (every call planned, no draw
       from the lists): a loss there is not the compacted draws' */
    if (open_state(p->state[none])) {
        return none;
    }
    if (p->state[none] == ICO_D179_LOST) {
        cmp_close(p, none + 1,
                  "not run: the compaction's lists made with no draw from them already lost the "
                  "device");
        return -1;
    }
    if (open_state(p->state[one])) {
        return one;
    }
    if (p->state[one] == ICO_D179_LOST) {
        cmp_close(p, one + 1, "not run: one compacted draw a picture already lost the device");
        return -1;
    }
    if (open_state(p->state[al])) {
        return al;
    }
    if (open_state(p->state[un])) {
        return un;
    }
    const int lostA = p->state[al] == ICO_D179_LOST, lostU = p->state[un] == ICO_D179_LOST;
    int x = -1; /* the sub-step the halves narrow */
    if (lostA || lostU) {
        for (int i = un + 1; i <= all; i++) {
            if (open_state(p->state[i])) {
                p->state[i] = ICO_D179_NA;
                clean(p->note[i], sizeof(p->note[i]),
                      "not run: the smallest drawn index value narrowed it already");
            }
        }
        x = lostA && lostU ? (cmp_width(p, al) < cmp_width(p, un) ? al : un) : lostU ? un : al;
    } else {
        for (int i = un + 1; i <= all; i++) {
            if (open_state(p->state[i])) {
                return i;
            }
        }
        for (int i = un + 1; i <= all && x < 0; i++) {
            if (p->state[i] == ICO_D179_LOST && i != all) {
                x = i;
            }
        }
        if (x < 0 && p->state[all] == ICO_D179_LOST) {
            x = all;
        }
    }
    if (x < 0) {
        cmp_close(p, h0, "not run: nothing lost the device before it");
        return -1;
    }
    /* the halves: cur is the range that lost it; each slot its first half,
       the next its second where the first ran clean */
    int cur = x;
    for (int k = h0; k < h0 + ICO_D179_CMP_HALVES && k < N_STEPS; k++) {
        const IcoD179CmpFilter cf = cmp_of(p, cur);
        const uint32_t w = cmp_width(p, cur);
        if (w <= 1u) {
            cmp_close(p, k, "not run: the halving reached one draw");
            return -1;
        }
        const uint32_t mid = cf.lo + w / 2u;
        if (!p->cmpSet[k]) {
            p->cmp[k].kind = cf.kind;
            p->cmp[k].lo = cf.lo;
            p->cmp[k].hi = mid;
            p->cmpSet[k] = 1;
        }
        if (open_state(p->state[k])) {
            return k;
        }
        if (p->state[k] == ICO_D179_LOST) {
            cur = k;
            continue;
        }
        if (p->state[k] != ICO_D179_DONE) {
            cmp_close(p, k + 1, "not run: the halving could not go on");
            return -1;
        }
        /* the first half ran clean: its other half */
        const int k2 = k + 1;
        if (k2 >= h0 + ICO_D179_CMP_HALVES || k2 >= N_STEPS) {
            return -1;
        }
        if (!p->cmpSet[k2]) {
            p->cmp[k2].kind = cf.kind;
            p->cmp[k2].lo = mid;
            p->cmp[k2].hi = cf.lo + w;
            p->cmpSet[k2] = 1;
        }
        if (open_state(p->state[k2])) {
            return k2;
        }
        if (p->state[k2] == ICO_D179_LOST) {
            cur = k2;
            k = k2; /* the loop's k++ moves past it */
            continue;
        }
        cmp_close(p, k2 + 1, "not run: both halves ran clean (it needs draws of both together)");
        return -1;
    }
    return -1;
}

int ico_d179_cmp_next(IcoD179Progress *p)
{
    const int r = cmp_next_inner(p);
    if (r < 0) {
        /* the bisection is over: no sub-step is left to do */
        const int none = ico_d179_step_index("c_none");
        if (none >= 0) {
            cmp_close(p, none, "not run: the bisection did not need it");
        }
    }
    return r;
}

int ico_d179_cmp_answer(const IcoD179Progress *p, char *out, size_t cap)
{
    const int all = ico_d179_step_index("c_all"), one = ico_d179_step_index("c_none");
    int last = -1, ran = 0;
    for (int i = one; i >= 0 && i < N_STEPS; i++) {
        if (k_steps[i].kind != ICO_D179_K_CMP) {
            continue;
        }
        ran += p->state[i] == ICO_D179_DONE || p->state[i] == ICO_D179_LOST;
        if (p->state[i] == ICO_D179_LOST) {
            last = i; /* the narrowest that lost it is the last in the order */
        }
    }
    if (last < 0) {
        if (cap) {
            snprintf(out, cap, "%s",
                     ran ? "no compaction sub-step lost the device on the kept pictures"
                         : "the compaction's sub-steps did not run");
        }
        return 0;
    }
    const IcoD179CmpFilter f = cmp_of(p, last);
    char range[96];
    if (f.lo == 0u && f.hi == UINT32_MAX) {
        snprintf(range, sizeof(range), "all of them");
    } else {
        snprintf(range, sizeof(range), "the %u-th to the %u-th of them in a picture",
                 (unsigned)f.lo + 1u, (unsigned)f.hi);
    }
    if (cap) {
        snprintf(out, cap,
                 "the index compaction loses the device with %s compacted (%s; step %s)%s",
                 ico_d179_cmp_words(f.kind), range, k_steps[last].id, last == all ? "" : "");
    }
    return 1;
}

size_t ico_d179_write(const IcoD179Progress *p, char *out, size_t cap)
{
    size_t at = 0;
    if (cap) {
        out[0] = '\0';
    }
    diag179_put(out, cap, &at, "diag179 1 %s\n", p->build);
    diag179_put(out, cap, &at, "starts %d\nasked %d\nfinished %d\nskipped %d\nused %.0f\n",
                p->starts, p->asked, p->finished, p->skipped, p->usedMs);
    diag179_put(out, cap, &at, "why %.0f\nends %d\nprep %.0f\n", p->whyMs, p->ends, p->prepMs);
    diag179_put(out, cap, &at, "boot %s\nopen %d\n", p->boot[0] ? p->boot : "-", p->startOpen);
    diag179_put(out, cap, &at,
                "stoppedask %d %d\nshared1 %d\ncool %d %.0f\nmemshort %d\nthermalread %d\n",
                p->stoppedAsk, p->stoppedStep, p->shared1, p->coolPauses, p->coolMs, p->memShort,
                p->thermalRead);
    diag179_put(out, cap, &at, "resdropped %d\nrobust %d\nblank %d %d\nskipopening %d\n",
                p->resDropped, p->robust, p->blankStarts, p->blankUnchecked, p->skipOpening);
    diag179_put(out, cap, &at, "hand %d\nself %d\nrestart %d\nviaride %d\nmenufails %d\n",
                p->handStarts, p->selfStarts, p->restartAsked, p->viaRide, p->menuFails);
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (p->armed[i]) {
            diag179_put(out, cap, &at, "armed %s\n", k_steps[i].id);
        }
    }
    diag179_put(out, cap, &at, "inflight %s %d|%s\n",
                p->inflight >= 0 && p->inflight < N_STEPS ? k_steps[p->inflight].id : "-",
                p->background, p->inflightWhat);
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        diag179_put(out, cap, &at, "step %s %d %d %.0f|%s\n", k_steps[i].id, p->state[i],
                    p->tries[i], (double)p->ms[i], p->note[i]);
    }
    for (int i = 0; i < p->nFrames; i++) {
        const IcoD179Frame *f = &p->frame[i];
        char file[48];
        snprintf(file, sizeof(file), "%s", f->file[0] ? f->file : "-");
        for (char *c = file; *c; c++) {
            *c = *c == ' ' || *c == '|' || *c == '\n' ? '_' : *c; /* one word in the file */
        }
        diag179_put(out, cap, &at, "frame %d %d %u %llu %s", f->stage, f->kind, (unsigned)f->number,
                    (unsigned long long)f->bytes, file);
        for (int g = 0; g < ICO_D179_GROUPS; g++) {
            diag179_put(out, cap, &at, " %016llx %.3f", (unsigned long long)f->baseHash[g],
                        (double)f->baseMs[g]);
        }
        diag179_put(out, cap, &at, "\n");
    }
    for (int i = 0; i < p->nRes; i++) {
        const IcoD179Res *r = &p->res[i];
        if (r->step >= N_STEPS) {
            continue;
        }
        diag179_put(
            out, cap, &at, "res %s %u %.3f %.3f %.3f %.3f %.3f %.3f %u %u %u %u %u %.3f %.3f\n",
            k_steps[r->step].id, (unsigned)r->frame, (double)r->baseMs, (double)r->varMs,
            (double)r->lo, (double)r->hi, (double)r->gpuBase, (double)r->gpuVar,
            (unsigned)r->outside, (unsigned)r->priced, (unsigned)r->compared,
            (unsigned)r->differing, (unsigned)r->pixels, (double)r->spread, (double)r->gpuSpread);
    }
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (p->cmpSet[i] || p->takes[i]) {
            diag179_put(out, cap, &at, "cmp %s %d %u %u %u %u\n", k_steps[i].id, p->cmp[i].kind,
                        (unsigned)p->cmp[i].lo, (unsigned)p->cmp[i].hi, (unsigned)p->cmpSet[i],
                        (unsigned)p->takes[i]);
        }
    }
    for (int i = 0; i < p->nLive; i++) {
        const IcoD179LiveRes *r = &p->live[i];
        if (r->step >= N_STEPS) {
            continue;
        }
        diag179_put(out, cap, &at,
                    "live %s %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.4f %u %u %u %u %u %u|%s\n",
                    k_steps[r->step].id, (double)r->seconds, (double)r->rate, (double)r->gpuMed,
                    (double)r->gpuQ1, (double)r->gpuQ3, (double)r->ivMed, (double)r->ivP95,
                    (double)r->ivMax, (double)r->stutter, (unsigned)r->pictures,
                    (unsigned)r->interpolated, (unsigned)r->followed, (unsigned)r->recRunning,
                    (unsigned)r->subRunning, (unsigned)r->overWrites, r->extra);
    }
    diag179_put(out, cap, &at, "end\n");
    return at;
}

/* the line from s to its end (copied into line, cut), the next line's start */
static const char *line_of(const char *s, char *line, size_t cap)
{
    size_t n = strcspn(s, "\n");
    const size_t keep = n < cap - 1 ? n : cap - 1;
    memcpy(line, s, keep);
    line[keep] = '\0';
    return s[n] == '\n' ? s + n + 1 : s + n;
}

int ico_d179_parse(IcoD179Progress *p, const char *text, const char *build)
{
    char line[1024];
    ico_d179_new(p, build);
    if (!text || strncmp(text, "diag179 1 ", 10) != 0) {
        return -1;
    }
    const char *s = line_of(text, line, sizeof(line));
    if (strcmp(line + 10, build ? build : "") != 0) {
        ico_d179_new(p, build);
        return -1; /* another build's run: a new one */
    }
    int sawEnd = 0;
    while (*s) {
        s = line_of(s, line, sizeof(line));
        char id[64];
        int a, b;
        double d;
        const char *bar = strchr(line, '|');
        if (sscanf(line, "starts %d", &a) == 1) {
            p->starts = a;
        } else if (sscanf(line, "asked %d", &a) == 1) {
            p->asked = a;
        } else if (sscanf(line, "finished %d", &a) == 1) {
            p->finished = a;
        } else if (sscanf(line, "skipped %d", &a) == 1) {
            p->skipped = a;
        } else if (sscanf(line, "used %lf", &d) == 1) {
            p->usedMs = d;
        } else if (sscanf(line, "why %lf", &d) == 1) {
            p->whyMs = d;
        } else if (sscanf(line, "ends %d", &a) == 1) {
            p->ends = a;
        } else if (sscanf(line, "prep %lf", &d) == 1) {
            p->prepMs = d;
        } else if (sscanf(line, "boot %15s", id) == 1) {
            clean(p->boot, sizeof(p->boot), strcmp(id, "-") == 0 ? "" : id);
        } else if (sscanf(line, "open %d", &a) == 1) {
            p->startOpen = a;
        } else if (sscanf(line, "stoppedask %d %d", &a, &b) == 2) {
            p->stoppedAsk = a;
            p->stoppedStep = b >= -1 && b < N_STEPS ? b : -1;
        } else if (sscanf(line, "shared1 %d", &a) == 1) {
            p->shared1 = a;
        } else if (sscanf(line, "cool %d %lf", &a, &d) == 2) {
            p->coolPauses = a;
            p->coolMs = d;
        } else if (sscanf(line, "memshort %d", &a) == 1) {
            p->memShort = a;
        } else if (sscanf(line, "thermalread %d", &a) == 1) {
            p->thermalRead = a;
        } else if (strncmp(line, "settings ", 9) == 0) {
            int v[8];
            if (sscanf(line, "settings %d %d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4],
                       &v[5], &v[6], &v[7]) == 8) {
                p->runScale = v[0];
                p->playerScale = v[1];
                p->playerResW = v[2];
                p->playerResH = v[3];
                p->playerAA = v[4];
                p->playerUp = v[5];
                p->glowOn = v[6];
                p->framerateUncapped = v[7];
            }
        } else if (sscanf(line, "skipopening %d", &a) == 1) {
            p->skipOpening = a;
        } else if (sscanf(line, "resdropped %d", &a) == 1) {
            p->resDropped = a;
        } else if (sscanf(line, "robust %d", &a) == 1) {
            p->robust = a;
        } else if (sscanf(line, "blank %d %d", &a, &b) >= 1) {
            p->blankStarts = a;
            p->blankUnchecked = sscanf(line, "blank %d %d", &a, &b) == 2 ? b : 0;
        } else if (sscanf(line, "hand %d", &a) == 1) {
            p->handStarts = a;
        } else if (sscanf(line, "self %d", &a) == 1) {
            p->selfStarts = a;
        } else if (sscanf(line, "restart %d", &a) == 1) {
            p->restartAsked = a;
        } else if (sscanf(line, "viaride %d", &a) == 1) {
            p->viaRide = a;
        } else if (sscanf(line, "menufails %d", &a) == 1) {
            p->menuFails = a;
        } else if (sscanf(line, "armed %63s", id) == 1) {
            const int i = ico_d179_step_index(id);
            if (i >= 0) {
                p->armed[i] = 1;
            }
        } else if (bar && sscanf(line, "inflight %63s %d", id, &a) == 2) {
            p->inflight = strcmp(id, "-") == 0 ? -1 : ico_d179_step_index(id);
            p->background = a != 0;
            clean(p->inflightWhat, sizeof(p->inflightWhat), bar + 1);
        } else if (bar && sscanf(line, "step %63s %d %d %lf", id, &a, &b, &d) == 4) {
            const int i = ico_d179_step_index(id);
            if (i >= 0 && a >= 0 && a < ICO_D179_STATES) {
                p->state[i] = (uint8_t)a;
                p->tries[i] = (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
                p->ms[i] = (float)d;
                clean(p->note[i], sizeof(p->note[i]), bar + 1);
            }
        } else if (strncmp(line, "frame ", 6) == 0 && p->nFrames < ICO_D179_FRAMES) {
            IcoD179Frame *f = &p->frame[p->nFrames];
            unsigned num;
            unsigned long long bytes, h[ICO_D179_GROUPS];
            double ms[ICO_D179_GROUPS];
            char file[48];
            memset(f, 0, sizeof(*f));
            int used = 0, ok = sscanf(line, "frame %d %d %u %llu %47s%n", &f->stage, &f->kind, &num,
                                      &bytes, file, &used) == 5;
            for (int g = 0; ok && g < ICO_D179_GROUPS; g++) {
                int more = 0;
                ok = sscanf(line + used, " %llx %lf%n", &h[g], &ms[g], &more) == 2;
                used += more;
            }
            if (ok) {
                f->number = num;
                f->bytes = bytes;
                snprintf(f->file, sizeof(f->file), "%s", strcmp(file, "-") == 0 ? "" : file);
                for (int g = 0; g < ICO_D179_GROUPS; g++) {
                    f->baseHash[g] = h[g];
                    f->baseMs[g] = (float)ms[g];
                }
                p->nFrames++;
            }
        } else if (strncmp(line, "res ", 4) == 0 && p->nRes < ICO_D179_RES_MAX) {
            IcoD179Res r;
            unsigned fr, out, pr, cmp, dif, px;
            double v[8];
            memset(&r, 0, sizeof(r));
            v[6] = v[7] = 0.0;
            if (sscanf(line, "res %63s %u %lf %lf %lf %lf %lf %lf %u %u %u %u %u %lf %lf", id, &fr,
                       &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &out, &pr, &cmp, &dif, &px, &v[6],
                       &v[7]) >= 13) {
                r.spread = (float)v[6];
                r.gpuSpread = (float)v[7];
                const int i = ico_d179_step_index(id);
                if (i >= 0) {
                    r.step = (uint8_t)i;
                    r.frame = (uint8_t)fr;
                    r.baseMs = (float)v[0];
                    r.varMs = (float)v[1];
                    r.lo = (float)v[2];
                    r.hi = (float)v[3];
                    r.gpuBase = (float)v[4];
                    r.gpuVar = (float)v[5];
                    r.outside = (uint8_t)(out != 0);
                    r.priced = (uint8_t)(pr != 0);
                    r.compared = (uint16_t)(cmp > 65535 ? 65535 : cmp);
                    r.differing = (uint16_t)(dif > 65535 ? 65535 : dif);
                    r.pixels = px;
                    p->res[p->nRes++] = r;
                }
            }
        } else if (strncmp(line, "cmp ", 4) == 0) {
            unsigned lo, hi, set, takes;
            if (sscanf(line, "cmp %63s %d %u %u %u %u", id, &a, &lo, &hi, &set, &takes) == 6) {
                const int i = ico_d179_step_index(id);
                if (i >= 0 && a >= 0 && a < ICO_D179_CMP_KINDS) {
                    p->cmp[i].kind = (uint8_t)a;
                    p->cmp[i].lo = lo;
                    p->cmp[i].hi = hi;
                    p->cmpSet[i] = (uint8_t)(set != 0);
                    p->takes[i] = takes;
                }
            }
        } else if (bar && strncmp(line, "live ", 5) == 0 && p->nLive < ICO_D179_LIVE_MAX) {
            IcoD179LiveRes r;
            double v[9];
            unsigned u[6];
            memset(&r, 0, sizeof(r));
            if (sscanf(line, "live %63s %lf %lf %lf %lf %lf %lf %lf %lf %lf %u %u %u %u %u %u", id,
                       &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &u[0], &u[1],
                       &u[2], &u[3], &u[4], &u[5]) == 16) {
                const int i = ico_d179_step_index(id);
                if (i >= 0) {
                    r.step = (uint8_t)i;
                    r.seconds = (float)v[0];
                    r.rate = (float)v[1];
                    r.gpuMed = (float)v[2];
                    r.gpuQ1 = (float)v[3];
                    r.gpuQ3 = (float)v[4];
                    r.ivMed = (float)v[5];
                    r.ivP95 = (float)v[6];
                    r.ivMax = (float)v[7];
                    r.stutter = (float)v[8];
                    r.pictures = u[0];
                    r.interpolated = u[1];
                    r.followed = u[2];
                    r.recRunning = u[3];
                    r.subRunning = u[4];
                    r.overWrites = u[5];
                    clean(r.extra, sizeof(r.extra), bar + 1);
                    p->live[p->nLive++] = r;
                }
            }
        } else if (strcmp(line, "end") == 0) {
            sawEnd = 1;
        }
    }
    /* a file cut short (the write itself interrupted) still holds what it
       held: the steps read are kept, the run goes on */
    (void)sawEnd;
    return 0;
}

int ico_d179_resume(IcoD179Progress *p)
{
    int lost = 0;
    p->starts++;
    if (p->starts > 1) {
        p->asked = p->starts - 1;
        if (p->restartAsked) {
            p->selfStarts++;
        } else {
            p->handStarts++;
        }
    }
    p->restartAsked = 0;
    for (int i = 0; i < p->nSteps; i++) {
        if (p->state[i] != ICO_D179_RUNNING) {
            continue;
        }
        char note[ICO_D179_NOTE * 2];
        if (p->rebooted) {
            /* the phone restarted (or was switched off) during this step:
               lost, and when it is a risky one every risky step of its kind
               in its part closed for the run (a safe step's kind stays: a
               flat battery or a restart by the player looks the same) */
            lost++;
            p->state[i] = ICO_D179_LOST;
            snprintf(note, sizeof(note),
                     "the phone restarted (or was switched off) during this step: %s%s",
                     i == p->inflight && p->inflightWhat[0] ? p->inflightWhat : "nothing named",
                     k_steps[i].risky ? "; the risky steps of its kind are not run" : "");
            clean(p->note[i], sizeof(p->note[i]), note);
            for (int k = 0; k < p->nSteps && k < N_STEPS && k_steps[i].risky; k++) {
                if (k != i && open_state(p->state[k]) && k_steps[k].group == k_steps[i].group &&
                    k_steps[k].kind == k_steps[i].kind && k_steps[k].risky) {
                    p->state[k] = ICO_D179_NA;
                    snprintf(note, sizeof(note),
                             "not run: %s was in flight when the phone restarted", k_steps[i].id);
                    clean(p->note[k], sizeof(p->note[k]), note);
                }
            }
            p->crashedStep = i;
            continue;
        } else if (i == p->inflight && p->background && p->tries[i] < 2) {
            /* the app was ended in the background inside it: again */
            p->state[i] = ICO_D179_PAUSED;
            snprintf(note, sizeof(note),
                     "the app was ended in the background during it (%s): "
                     "run again",
                     p->inflightWhat[0] ? p->inflightWhat : "nothing named");
        } else {
            lost++;
            snprintf(note, sizeof(note),
                     "the app ended during it (the device was lost, the "
                     "graphics chip hung or the app was closed): %s",
                     i == p->inflight && p->inflightWhat[0] ? p->inflightWhat : "nothing named");
            /* a note the step wrote itself is kept first (a breadcrumbs'
               run's note is its first run's loss: the end rule joins them) */
            char both[ICO_D179_NOTE * 4];
            if (p->note[i][0] != '\0' && !p->armed[i]) {
                snprintf(both, sizeof(both), "%s; %s", p->note[i], note);
            } else {
                snprintf(both, sizeof(both), "%s", note);
            }
            const int inflight = p->inflight;
            (void)ico_d179_end(p, i, ICO_D179_LOST, both, 0.0, 0);
            p->inflight = inflight;
            continue;
        }
        /* a note the step wrote itself is kept first */
        if (p->note[i][0] == '\0') {
            clean(p->note[i], sizeof(p->note[i]), note);
        } else {
            char both[ICO_D179_NOTE * 4];
            snprintf(both, sizeof(both), "%s; %s", p->note[i], note);
            clean(p->note[i], sizeof(p->note[i]), both);
        }
    }
    p->inflight = -1;
    p->inflightWhat[0] = '\0';
    p->background = 0;
    return lost;
}

static int open_state(int s)
{
    return s == ICO_D179_TODO || s == ICO_D179_PAUSED;
}

int ico_d179_group_now(const IcoD179Progress *p)
{
    if (p->finished) {
        return -1;
    }
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (open_state(p->state[i])) {
            return k_steps[i].group;
        }
    }
    return -1;
}

int ico_d179_group_start(int g)
{
    for (int i = 0; i < N_STEPS; i++) {
        if (k_steps[i].group == g && k_steps[i].kind == ICO_D179_K_START) {
            return i;
        }
    }
    return -1;
}

int ico_d179_start_settle(IcoD179Progress *p, int g)
{
    const int st = ico_d179_group_start(g);
    if (st < 0 || p->state[st] != ICO_D179_LOST) {
        return 0;
    }
    /* the group's start lost the device: the steps that need what it
       tried are not applicable (the rest of the group, its live phase and
       its journey, run with the lean start; window_diag179.c) */
    int n = 0;
    for (int i = 0; i < N_STEPS; i++) {
        if (k_steps[i].group == g && open_state(p->state[i]) &&
            (k_steps[i].risky || g != ICO_D179_G2)) {
            p->state[i] = ICO_D179_NA;
            clean(p->note[i], sizeof(p->note[i]),
                  "not run: this part's start lost the device (its own start-up tests)");
            n++;
        }
    }
    return n;
}

static int near_rgb(const uint8_t *q, int r, int g, int b)
{
    const int d[3] = {(int)q[0] - r, (int)q[1] - g, (int)q[2] - b};
    for (int c = 0; c < 3; c++) {
        if (d[c] > ICO_D179_MARK_TOL || d[c] < -ICO_D179_MARK_TOL) {
            return 0;
        }
    }
    return 1;
}

int ico_d179_marker_seen(const uint8_t *rgba, uint32_t w, uint32_t h)
{
    if (rgba == NULL || w < 2u * ICO_D179_MARK || h < ICO_D179_MARK) {
        return 0;
    }
    const uint32_t y = ICO_D179_MARK / 2u, x0 = ICO_D179_MARK / 2u, x1 = ICO_D179_MARK + x0;
    return near_rgb(rgba + ((size_t)y * w + x0) * 4u, 255, 0, 255) &&
           near_rgb(rgba + ((size_t)y * w + x1) * 4u, 0, 255, 0);
}

int ico_d179_blank_step(IcoD179Blank *b, int readOk, const uint8_t *rgba, uint32_t w, uint32_t h,
                        double nowMs)
{
    if (b->verdict != ICO_D179_BLANK_PENDING) {
        return b->verdict;
    }
    if (b->read == 0 && b->failed == 0) {
        b->firstMs = nowMs;
    }
    if (!readOk || rgba == NULL || w == 0 || h == 0) {
        b->failed++;
    } else if (ico_d179_marker_seen(rgba, w, h)) {
        b->verdict = ICO_D179_BLANK_SEEN;
        return b->verdict;
    } else {
        if (b->read == 0) {
            b->firstReadMs = nowMs;
        }
        b->read++;
        if (b->read >= ICO_D179_BLANK_READS && nowMs - b->firstReadMs >= ICO_D179_BLANK_SPAN_MS) {
            b->verdict = ICO_D179_BLANK_MISSING;
            return b->verdict;
        }
    }
    if (b->failed >= ICO_D179_BLANK_READS || nowMs - b->firstMs >= ICO_D179_BLANK_MOST_MS) {
        b->verdict = ICO_D179_BLANK_UNCHECKED;
    }
    return b->verdict;
}

int ico_d179_set_boot(IcoD179Progress *p, const char *bootNow)
{
    p->rebooted = bootNow != NULL && bootNow[0] != '\0' && p->boot[0] != '\0' &&
                  strcmp(bootNow, p->boot) != 0;
    if (bootNow != NULL && bootNow[0] != '\0') {
        clean(p->boot, sizeof(p->boot), bootNow);
    }
    return p->rebooted;
}

void ico_d179_mark_ended(IcoD179Progress *p)
{
    p->startOpen = 0;
}

int ico_d179_stopped_choice(int taps, double sinceTapMs, double shownMs)
{
    if (taps >= 2) {
        return 2;
    }
    if (taps == 1) {
        return sinceTapMs >= ICO_D179_TAP2_MS ? 1 : 0;
    }
    return shownMs >= ICO_D179_STOPPED_MS ? 3 : 0;
}

double ico_d179_gap_ms(double busyMs)
{
    const double g = busyMs > 0.0 ? busyMs * (1.0 - ICO_D179_DUTY) / ICO_D179_DUTY : 0.0;
    return g < ICO_D179_GAP_MOST_MS ? g : ICO_D179_GAP_MOST_MS;
}

int ico_d179_frame_fits(uint64_t frameBytes, int outW, int outH, long availKb)
{
    if (availKb <= 0) {
        return 1; /* not read: as before (the frames are loaded one at a time) */
    }
    const double need = 3.0 * (double)frameBytes +
                        2.0 * 4.0 * (double)(outW > 0 ? outW : 0) * (outH > 0 ? outH : 0);
    return need <= ICO_D179_MEM_SHARE * (double)availKb * 1024.0;
}

const char *ico_d179_step_worst(int step)
{
    if (step < 0 || step >= N_STEPS) {
        return "none";
    }
    const IcoD179Step *s = &k_steps[step];
    if (s->sw == ICO_D179_SW_DRY_KILL) {
        return "the app closes (it ends itself)";
    }
    if (s->risky || s->kind == ICO_D179_K_START) {
        return "the app closes (the graphics device lost: on the reporter's phone the game "
               "quit and the phone went on)";
    }
    return "a picture drawn otherwise (the app goes on)";
}

int ico_d179_step_outside(int step)
{
    if (step < 0 || step >= N_STEPS) {
        return 0;
    }
    /* a step reaches outside the app when its worst case is not the app's
       own: none in the table makes the graphics chip hang (the deliberate
       hang was removed), fills the memory past ico_d179_frame_fits, or
       draws above the game's own load (ico_d179_step_load_ok) */
    const char *w = ico_d179_step_worst(step);
    return strncmp(w, "the app ", 8) != 0 && strncmp(w, "a picture drawn otherwise", 25) != 0;
}

int ico_d179_step_load_ok(int step, const IcoD179Load *l, const char **why)
{
    const char *w = NULL;
    if (step < 0 || step >= N_STEPS) {
        w = "no such step";
    } else {
        const IcoD179Step *s = &k_steps[step];
        if (s->kind == ICO_D179_K_BENCH && s->sw == ICO_D179_SW_LAMPS_FULL) {
            w = "the lamps' light at full size draws more than the game does (it draws it at "
                "the console's size)";
        } else if (l != NULL && s->kind == ICO_D179_K_LIVE && s->sw == ICO_D179_LIVE_RES &&
                   l->playerAt1x) {
            w = "the other picture size is the larger here (the player's scene is at 1x)";
        } else if (l != NULL && s->kind == ICO_D179_K_LIVE &&
                   (s->sw == ICO_D179_LIVE_FREE_ONE || s->sw == ICO_D179_LIVE_FREE_TWO) &&
                   !l->playerUncapped && !(l->baseMs > 0.0 && l->baseMs >= l->origMs)) {
            /* as fast as it goes is more pictures a second than the player's
               own rate, unless the graphics chip already takes longer than
               the game's own rate allows (it is busy all the time either way) */
            w = "as fast as it goes draws more pictures a second than the player's own rate, "
                "and the graphics chip has time to spare at it";
        }
    }
    if (why) {
        *why = w;
    }
    return w == NULL;
}

int ico_d179_hold(int thermal, int *cooling, double waitedMs, double gapMs)
{
    if (thermal >= ICO_D179_THERMAL_PAUSE) {
        *cooling = 1;
    } else if (*cooling && thermal <= ICO_D179_THERMAL_RESUME) {
        *cooling = 0; /* (not read: no wait for it) */
    }
    return waitedMs < gapMs || (*cooling && waitedMs < gapMs + ICO_D179_COOL_MOST_MS);
}

int ico_d179_may_restart(const IcoD179Progress *p)
{
    return p->selfStarts < ICO_D179_SELF_RESTARTS;
}

int ico_d179_may_reopen(const IcoD179Progress *p)
{
    return ico_d179_may_restart(p) || p->handStarts < ICO_D179_RESTARTS;
}

static const char *const k_g3Least[4] = {"c_none", "c_one", "c_aligned", "c_unaligned"};

static int g3_least_member(int step)
{
    for (int i = 0; i < 4; i++) {
        if (ico_d179_step_index(k_g3Least[i]) == step) {
            return 1;
        }
    }
    return 0;
}

/* G3's least still to run (its start and c_none, c_one, c_aligned,
   c_unaligned): the starts by hand they may need */
static int g3_least(const IcoD179Progress *p)
{
    const int st = ico_d179_group_start(ICO_D179_G3);
    int n = 0;
    for (int i = 0; i < 4; i++) {
        const int k = ico_d179_step_index(k_g3Least[i]);
        n += k >= 0 && (open_state(p->state[k]) || p->state[k] == ICO_D179_RUNNING);
    }
    const int started = st >= 0 && !open_state(p->state[st]) && p->state[st] != ICO_D179_RUNNING;
    return n > 0 ? n + (started ? 0 : 1) : 0;
}

int ico_d179_hand_reserve(const IcoD179Progress *p)
{
    return (g4_open(p) ? ICO_D179_G4_RESERVE : 0) + g3_least(p);
}

int ico_d179_stage(int g)
{
    return g == ICO_D179_G1 || g == ICO_D179_G2L ? 1 : 2;
}

int ico_d179_gate_open(const IcoD179Progress *p, int g)
{
    return g < 0 || ico_d179_stage(g) == 1 || p->shared1 != 0;
}

void ico_d179_gate_mark(IcoD179Progress *p, int how)
{
    p->shared1 = how == ICO_D179_GATE_SHARED ? ICO_D179_GATE_SHARED : ICO_D179_GATE_WITHOUT;
}

void ico_d179_stopped_answer(IcoD179Progress *p, int answer)
{
    p->stoppedAsk = 0;
    if (answer == 2) {
        ico_d179_skip_rest(p, "not run: the player stopped the test after it stopped unexpectedly");
        p->skipped = 1;
    }
}

void ico_d179_start_go(IcoD179Progress *p, IcoD179Start *out)
{
    out->ask = out->gate = 0;
    out->env = out->group;
    const int st = out->group >= 0 ? ico_d179_group_start(out->group) : -1;
    out->lean = st >= 0 && p->state[st] == ICO_D179_LOST;
    if (st >= 0 && (p->state[st] == ICO_D179_TODO || p->state[st] == ICO_D179_PAUSED)) {
        /* (paused: the app was ended in the background during the start:
           the start again, a step no other path runs) */
        ico_d179_begin(p, st, "the renderer's start and its start-up tests");
    }
}

void ico_d179_start(IcoD179Progress *p, IcoD179Start *out)
{
    memset(out, 0, sizeof(*out));
    /* the start before did not reach its end (the phone stopped, the app
       was killed, the process died without its handler): this start asks
       before anything runs, and every later start asks again until the
       player answers (ico_d179_stopped_answer) */
    const int was = p->inflight;
    out->unexpected = p->startOpen && !p->finished;
    if (out->unexpected && !p->stoppedAsk) {
        p->stoppedAsk = 1;
        p->stoppedStep = was; /* (asked already: the step named the first time kept) */
    }
    if (!p->startOpen) {
        p->rebooted = 0; /* a restart of the phone between two ended starts: nothing in flight */
    }
    p->crashedStep = -1;
    out->lost = ico_d179_resume(p);
    out->crashed = p->crashedStep;
    p->startOpen = 1; /* this start reached (its end written by ico_d179_mark_ended) */
    if ((p->handStarts > ICO_D179_RESTARTS || p->selfStarts > ICO_D179_SELF_RESTARTS) &&
        ico_d179_group_now(p) >= 0) {
        /* past a bound (opened by hand past the cap, or the app's own
           restarts used up): the run ends at this start, with its answers */
        char note[ICO_D179_NOTE];
        snprintf(note, sizeof(note),
                 "not run: the app was opened again %d times by hand and started itself %d "
                 "times, the most this test asks",
                 p->handStarts, p->selfStarts);
        ico_d179_skip_rest(p, note);
    }
    out->group = ico_d179_group_now(p);
    if (out->group >= 0 && ico_d179_start_settle(p, out->group) > 0) {
        out->group = ico_d179_group_now(p);
    }
    if (out->group < 0) {
        ico_d179_finish(p); /* nothing left: this start is the end screen's */
    }
    out->stopped = p->stoppedStep;
    if (out->group >= 0 && p->stoppedAsk) {
        /* the screen asks first; nothing of the part begins (the safe
           settings, no start-up test: ico_d179_group_env -1) */
        out->ask = 1;
        out->env = -1;
        return;
    }
    if (out->group >= 0 && !ico_d179_gate_open(p, out->group)) {
        /* stage 2 waits for the stage 1 results to be shared */
        out->gate = 1;
        out->env = -1;
        return;
    }
    ico_d179_start_go(p, out);
}

int ico_d179_group_env(const IcoD179Progress *p, int g, int lean, const char *ride,
                       const char *room, const char *kv[][2], int max)
{
    int n = 0;
    const int armed = p != NULL && g >= 0 && ico_d179_group_armed(p, g);
#define KV(k, v)                                                                                   \
    do {                                                                                           \
        if (n < max) {                                                                             \
            kv[n][0] = (k);                                                                        \
            kv[n][1] = (v);                                                                        \
            n++;                                                                                   \
        }                                                                                          \
    } while (0)
    KV("ICO_RD_AB", "off");
    if (g == ICO_D179_G2 || g == ICO_D179_G2B || g == ICO_D179_G3 || g == ICO_D179_G4 ||
        g == ICO_D179_G2L) {
        KV("ICO_LOSS_ROW", "");
        KV("ICO_RD_VU_RECORD", "compute");
    } else {
        /* the safe settings: every attempt off and the VU pre-pass off, the
           loss ladder's second rung (rhi_tile_rule.h RHI_TILE_PREPASS_ROW:
           its first keeps the pre-pass) */
        KV("ICO_LOSS_ROW", "2");
    }
    if (g == ICO_D179_G3 || g == ICO_D179_G4) {
        KV("ICO_RD_VU_COMPACT", NULL);
        KV("ICO_RD_VU_COMPACT_ARM", "form");
    } else {
        KV("ICO_RD_VU_COMPACT", "0");
    }
    const int tests = (g == ICO_D179_G2 || g == ICO_D179_G2B || g == ICO_D179_G4) && !lean;
    KV("ICO_RD_VU_ZERO", tests ? NULL : "0");
    KV("ICO_RD_VU_NODISCARD", tests ? NULL : "0");
    KV("ICO_RD_VU_FASTPS", tests ? NULL : "0");
    KV("ICO_RD_ONEPASS", !tests ? "0" : g == ICO_D179_G2B ? "full" : "plain");
    KV("ICO_RD_VU_FLAT0", g == ICO_D179_G2B ? "0" : NULL);
    /* G4: the compaction drawn from the start (as the release did, the
       test build's gate open); the breadcrumbs armed from the first pass in
       its run with them alone (armed: ico_d179_group_armed) */
    KV("ICO_D179_CMP_START", g == ICO_D179_G4 ? "1" : NULL);
    if (g == ICO_D179_G2L) {
        /* robust access off, exactly the clean runs' form on the phone
           (v0.11.7's and v0.11.15's logs: "robust access off"); the robust
           step a loss would take writes nothing (the file gate refuses the
           settings: window_diag179_fs_root) */
        KV("ICO_GPU_ROBUST", "0");
    }
    KV("ICO_D179_CRUMBS_START", g == ICO_D179_G4 && armed ? "1" : NULL);
    /* the menu could not start the new game: every part starts in the ride
       in itself (the developer start, debug.c debug_TryToGetStartStage; the
       start-up tests run as the renderer starts, before any stage, so
       part 4's reproduction is the same start), its pause the still screen */
    const int scenes = p != NULL && ico_d179_scenes_kept(p);
    const int via = p != NULL && p->viaRide;
    const char *boot = g < 0                                 ? NULL
                       : scenes && (g != ICO_D179_G4 || via) ? room
                       : via                                 ? ride
                                                             : NULL;
    KV("ICO_START_STAGE", boot);
#undef KV
    return n;
}

int ico_d179_next(const IcoD179Progress *p, int g)
{
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (k_steps[i].group == g && open_state(p->state[i])) {
            return i;
        }
    }
    return -1;
}

void ico_d179_begin(IcoD179Progress *p, int step, const char *what)
{
    if (step < 0 || step >= p->nSteps) {
        return;
    }
    p->state[step] = ICO_D179_RUNNING;
    if (p->tries[step] < 255) {
        p->tries[step]++;
    }
    p->inflight = step;
    p->background = 0;
    clean(p->inflightWhat, sizeof(p->inflightWhat), what ? what : "");
}

void ico_d179_inflight(IcoD179Progress *p, const char *what)
{
    clean(p->inflightWhat, sizeof(p->inflightWhat), what ? what : "");
}

int ico_d179_reopens_after(const IcoD179Progress *p)
{
    const int left = ICO_D179_RESTARTS - p->handStarts;
    return left > 0 ? left : 0;
}

/* G4's start still to run (or running): its reopens are kept */
static int g4_open(const IcoD179Progress *p)
{
    const int st = ico_d179_group_start(ICO_D179_G4);
    return st >= 0 && (open_state(p->state[st]) || p->state[st] == ICO_D179_RUNNING);
}

int ico_d179_crumb_rerun(const IcoD179Progress *p, int step)
{
    if (step < 0 || step >= N_STEPS || p->armed[step] || !k_steps[step].risky) {
        return 0;
    }
    const IcoD179Step *s = &k_steps[step];
    /* where the pass is the answer still missing: the narrow scopes (an
       ordering question), the start of the version that closed, and each
       compaction sub-step (the root cause's pass); a judge's subject is its
       own answer */
    const int wanted = (s->kind == ICO_D179_K_BENCH && s->sw == ICO_D179_SW_SCOPES_NARROW) ||
                       (s->kind == ICO_D179_K_START && s->group == ICO_D179_G4) ||
                       s->kind == ICO_D179_K_CMP;
    if (!wanted) {
        return 0;
    }
    /* paid as a start by hand when the process dies: only beyond what is
       kept for the first answers (its own place in them not counted) */
    int keep = ico_d179_hand_reserve(p) - (s->group == ICO_D179_G4 ? ICO_D179_G4_RESERVE : 0);
    keep -= g3_least_member(step) ? 1 : 0;
    return ico_d179_may_restart(p) && ico_d179_reopens_after(p) >= 1 + (keep > 0 ? keep : 0);
}

void ico_d179_cmp_keep_takes(IcoD179Progress *p, int step, uint32_t takes)
{
    if (step < 0 || step >= N_STEPS || (p->armed[step] && p->takes[step] > 0u)) {
        return;
    }
    p->takes[step] = takes;
}

int ico_d179_end(IcoD179Progress *p, int step, int state, const char *note, double ms, int measured)
{
    if (step < 0 || step >= p->nSteps) {
        return state;
    }
    char joined[ICO_D179_NOTE * 4];
    if (state == ICO_D179_LOST && ico_d179_crumb_rerun(p, step)) {
        /* the first run, without the breadcrumbs (the true timing), lost
           it: the next start runs it again with them, to name the pass */
        snprintf(joined, sizeof(joined),
                 "lost the device in the run without the breadcrumbs (the true timing): %s; run "
                 "again with the breadcrumbs to name the pass (their waits change the timing)",
                 note ? note : "");
        note = joined;
        state = ICO_D179_TODO;
        p->armed[step] = 1;
    } else if (p->armed[step] && state != ICO_D179_PAUSED && state != ICO_D179_TODO &&
               state != ICO_D179_RUNNING) {
        /* the run with the breadcrumbs: the answer stays the first run's loss */
        snprintf(joined, sizeof(joined),
                 "%s; the run with the breadcrumbs (a different timing): %s", p->note[step],
                 state == ICO_D179_DONE   ? "ran clean (their waits hide what lost the device)"
                 : state == ICO_D179_LOST ? (note && note[0] ? note : "lost the device again")
                                          : (note && note[0] ? note : "not run"));
        note = joined;
        state = ICO_D179_LOST;
    } else if (state == ICO_D179_LOST && k_steps[step].risky && !p->armed[step] &&
               D179_NOT_DRY(k_steps[step].sw) &&
               (k_steps[step].kind == ICO_D179_K_BENCH || k_steps[step].kind == ICO_D179_K_CMP ||
                (k_steps[step].kind == ICO_D179_K_START && k_steps[step].group == ICO_D179_G4))) {
        const int wantedPass = (k_steps[step].kind == ICO_D179_K_BENCH &&
                                k_steps[step].sw == ICO_D179_SW_SCOPES_NARROW) ||
                               k_steps[step].kind != ICO_D179_K_BENCH;
        snprintf(joined, sizeof(joined),
                 "%s (in the run without the breadcrumbs; no run with them: %s)", note ? note : "",
                 wantedPass ? "the starts left are kept for the parts still to answer"
                            : "the subject itself is the answer");
        note = joined;
    }
    p->state[step] = (uint8_t)state;
    p->ms[step] += (float)ms;
    if (measured && ms > 0.0) {
        p->usedMs += ms;
    }
    if (note) {
        clean(p->note[step], sizeof(p->note[step]), note);
    }
    if (p->inflight == step) {
        p->inflight = -1;
        p->inflightWhat[0] = '\0';
        p->background = 0;
    }
    return state;
}

void ico_d179_close_group(IcoD179Progress *p, int g, int state, const char *note)
{
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (k_steps[i].group == g && open_state(p->state[i])) {
            p->state[i] = (uint8_t)state;
            clean(p->note[i], sizeof(p->note[i]), note ? note : "");
        }
    }
}

void ico_d179_skip_rest(IcoD179Progress *p, const char *note)
{
    for (int i = 0; i < p->nSteps; i++) {
        if (open_state(p->state[i])) {
            p->state[i] = ICO_D179_SKIPPED;
            clean(p->note[i], sizeof(p->note[i]), note ? note : "");
        }
    }
    ico_d179_finish(p);
}

void ico_d179_finish(IcoD179Progress *p)
{
    if (!p->finished) {
        p->finished = 1;
        p->ends++;
    }
}

int ico_d179_group_running(const IcoD179Progress *p)
{
    if (p->finished) {
        return -1;
    }
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (p->state[i] == ICO_D179_RUNNING && k_steps[i].kind == ICO_D179_K_START) {
            return k_steps[i].group;
        }
    }
    return ico_d179_group_now(p);
}

int ico_d179_step_pick(IcoD179Progress *p, int g)
{
    /* every pass ends a sub-step or returns one, so the loop ends: a
       compaction sub-step the bisection does not return is closed by it */
    for (int guard = 0; guard <= N_STEPS; guard++) {
        const int step = ico_d179_next(p, g);
        if (step < 0 || k_steps[step].kind != ICO_D179_K_CMP) {
            return step;
        }
        const int c = ico_d179_cmp_next(p);
        if (c >= 0) {
            return c;
        }
        if (open_state(p->state[step])) {
            /* the bisection left it open: closed here, never picked again */
            p->state[step] = ICO_D179_NA;
            clean(p->note[step], sizeof(p->note[step]), "not run: the bisection did not need it");
        }
    }
    return -1;
}

int ico_d179_part_end(IcoD179Progress *p, char *out, size_t cap)
{
    const int next = ico_d179_group_now(p);
    if (next < 0) {
        ico_d179_finish(p);
        if (cap) {
            snprintf(out, cap, "Every part is done.");
        }
        return -1;
    }
    /* the part just done: the one before the next in the run's order */
    int done = 0;
    for (int g = 0; g < next; g++) {
        done += ico_d179_part_of(g, NULL) > 0;
    }
    return ico_d179_ask_reopen(p, done, out, cap) ? next : -1;
}

int ico_d179_part_of(int g, int *total)
{
    int at = 0, n = 0;
    for (int k = 0; k < ICO_D179_GROUPS; k++) {
        int rows = 0;
        for (int i = 0; i < N_STEPS; i++) {
            rows += k_steps[i].group == k;
        }
        if (rows > 0) {
            n++;
            at = k == g ? n : at;
        }
    }
    if (total) {
        *total = n;
    }
    return at;
}

int ico_d179_ask_reopen(IcoD179Progress *p, int next, char *out, size_t cap)
{
    if (!ico_d179_may_reopen(p)) {
        char note[ICO_D179_NOTE];
        snprintf(note, sizeof(note),
                 "not reached: the app was opened again %d times by hand and started itself %d "
                 "times, the most this test asks",
                 p->handStarts, p->selfStarts);
        ico_d179_skip_rest(p, note);
        if (cap) {
            snprintf(out, cap, "The test has started again as often as it may. It ends here.");
        }
        return 0;
    }
    int parts = 0;
    (void)ico_d179_part_of(0, &parts);
    if (cap) {
        snprintf(out, cap,
                 "Part %d of %d is done. The app starts again to go on; if it only closes, "
                 "open it again (by hand %d of at most %d times so far).",
                 next, parts, p->handStarts, ICO_D179_RESTARTS);
    }
    return 1;
}

void ico_d179_place(const IcoD179Progress *p, int step, int *place, int *total)
{
    int at = 0, n = 0;
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (p->state[i] == ICO_D179_NA) {
            continue;
        }
        n++;
        if (i <= step) {
            at = n;
        }
    }
    if (place) {
        *place = at;
    }
    if (total) {
        *total = n;
    }
}

/* ------------------------------------------------------ time and size */

int ico_d179_bench_left(const IcoD179Progress *p, int g)
{
    int n = 0;
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (k_steps[i].group >= g &&
            (k_steps[i].kind == ICO_D179_K_BENCH || k_steps[i].kind == ICO_D179_K_CMP) &&
            open_state(p->state[i])) {
            n++;
        }
    }
    return n;
}

double ico_d179_frame_budget(const IcoD179Progress *p, int g, int frames, double liveLeftMs)
{
    const int steps = ico_d179_bench_left(p, g);
    const double left = ICO_D179_BOUND_MS - p->usedMs - (liveLeftMs > 0.0 ? liveLeftMs : 0.0) -
                        ico_d179_why_left_ms(p);
    const int n = steps * (frames > 0 ? frames : 1);
    double b = n > 0 && left > 0.0 ? left / n : ICO_D179_FRAME_LEAST_MS;
    if (b < ICO_D179_FRAME_LEAST_MS) {
        b = ICO_D179_FRAME_LEAST_MS;
    }
    if (b > ICO_D179_FRAME_MOST_MS) {
        b = ICO_D179_FRAME_MOST_MS;
    }
    return b;
}

int ico_d179_over_bound(const IcoD179Progress *p, int step)
{
    if (step < 0 || step >= N_STEPS || p->usedMs < ICO_D179_BOUND_MS) {
        return 0;
    }
    const IcoD179Step *s = &k_steps[step];
    return s->kind == ICO_D179_K_BENCH || s->kind == ICO_D179_K_LIVE;
}

double ico_d179_live_left_ms(const IcoD179Progress *p)
{
    double ms = 0.0;
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (k_steps[i].kind == ICO_D179_K_LIVE && open_state(p->state[i])) {
            const int two =
                k_steps[i].sw == ICO_D179_LIVE_ORIG_TWO || k_steps[i].sw == ICO_D179_LIVE_FREE_TWO;
            /* a two-at-a-time configuration may be held longer for its
               ahead order's verdict (the director) */
            ms += ICO_D179_LIVE_MS + ICO_D179_LIVE_SETTLE_MS + (two ? ICO_D179_LIVE_MORE_MS : 0.0);
        }
    }
    return ms;
}

const double ico_d179_mali_pic_ms[7] = {36.0, 28.0, 88.0, 36.0, 34.0, 41.0, 37.0};

int ico_d179_timed_kind(int kind)
{
    return kind == ICO_BENCH_BOAT || kind == ICO_BENCH_HALL43 || kind == ICO_BENCH_ROOM3;
}

void ico_d179_split_frames(const int *kinds, int n, int exact, int *timed, int *nt, int *pic,
                           int *np)
{
    int any = 0;
    *nt = *np = 0;
    for (int i = 0; i < n; i++) {
        any |= ico_d179_timed_kind(kinds[i]);
    }
    for (int i = 0; i < n; i++) {
        const int t = any ? ico_d179_timed_kind(kinds[i]) : *nt < 3;
        if (t) {
            timed[(*nt)++] = i;
        } else if (exact) {
            pic[(*np)++] = i;
        }
    }
}

double ico_d179_frame_pic_ms(const IcoD179Progress *p, int f, const double def[7])
{
    if (f < 0 || f >= p->nFrames) {
        return 0.0;
    }
    if (p->frame[f].baseMs[ICO_D179_G1] > 0.0f) {
        return (double)p->frame[f].baseMs[ICO_D179_G1];
    }
    const int slot = ico_d179_frame_slot(&p->frame[f]);
    return slot >= 0 && slot < 7 ? def[slot] : def[2];
}

double ico_d179_step_ms(const IcoD179Progress *p, int step, const double def[7])
{
    if (step < 0 || step >= N_STEPS ||
        (k_steps[step].kind != ICO_D179_K_BENCH && k_steps[step].kind != ICO_D179_K_CMP)) {
        return 0.0;
    }
    int kinds[ICO_D179_FRAMES], timed[ICO_D179_FRAMES], pic[ICO_D179_FRAMES], nt = 0, np = 0;
    const int n = p->nFrames < ICO_D179_FRAMES ? p->nFrames : ICO_D179_FRAMES;
    for (int i = 0; i < n; i++) {
        kinds[i] = p->frame[i].kind;
    }
    const int exact = k_steps[step].exact;
    ico_d179_split_frames(kinds, n, exact, timed, &nt, pic, &np);
    double ms = ICO_D179_STEP_OVERHEAD_MS;
    if (!ico_d179_step_load_ok(step, NULL, NULL)) {
        return 0.0; /* not run: above the game's own load */
    }
    /* each kept picture's replays, then its idle gap (the gentle rules) */
    for (int i = 0; i < nt; i++) {
        const double f = ICO_D179_WARM_LEAST_MS +
                         ICO_D179_REPLAYS_TIMED(exact) * ico_d179_frame_pic_ms(p, timed[i], def);
        /* the second round where the first is not decisive (a share of
           them: the run itself decides), its gap after it too */
        const double again = k_steps[step].sw != ICO_D179_SW_NONE ? ICO_D179_AGAIN_SHARE : 0.0;
        const double f2 = ICO_D179_WARM_LEAST_MS +
                          ICO_D179_REPLAYS_TIMED(0) * ico_d179_frame_pic_ms(p, timed[i], def);
        ms += f + ico_d179_gap_ms(f) + again * (f2 + ico_d179_gap_ms(f2));
    }
    for (int i = 0; i < np; i++) {
        const double f = ICO_D179_REPLAYS_PIC * ico_d179_frame_pic_ms(p, pic[i], def);
        ms += f + ico_d179_gap_ms(f);
    }
    return ms;
}

double ico_d179_model_ms(const IcoD179Progress *p, const double def[7], double prepMs)
{
    double ms = 0.0; /* the why runs on a difference alone: in the estimate, not here */
    const int h0 = ico_d179_step_index("c_half1");
    int parts = 0, opening = 0;
    for (int g = 0; g < ICO_D179_GROUPS; g++) {
        int open = 0;
        for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
            if (k_steps[i].group != g || !open_state(p->state[i])) {
                continue;
            }
            open = 1;
            const IcoD179Step *s = &k_steps[i];
            if (s->kind == ICO_D179_K_BENCH || (s->kind == ICO_D179_K_CMP && i < h0)) {
                ms += ico_d179_step_ms(p, i, def);
            } else if (s->kind == ICO_D179_K_LIVE && strstr(s->id, "_b") == NULL) {
                const int two = s->sw == ICO_D179_LIVE_ORIG_TWO || s->sw == ICO_D179_LIVE_FREE_TWO;
                ms += ICO_D179_LIVE_MS + ICO_D179_LIVE_SETTLE_MS +
                      (two ? ICO_D179_LIVE_MORE_MS : 0.0);
            } else if (s->kind == ICO_D179_K_JOURNEY) {
                ms += !opening && !ico_d179_scenes_kept(p) ? ICO_D179_JOURNEY_MS
                                                           : ICO_D179_ROOM_BOOT_MS;
                opening = 1;
            }
        }
        parts += open;
    }
    ms += parts * (ICO_D179_BOOT_MS + ICO_D179_PART_COOL_MS +
                   (prepMs > 0.0 ? prepMs : ICO_D179_PREPARE_MS));
    return ms;
}

int ico_d179_live_second(const IcoD179Progress *p, int step)
{
    if (step < 0 || step >= N_STEPS || k_steps[step].kind != ICO_D179_K_LIVE) {
        return 0;
    }
    const char *id = k_steps[step].id;
    const size_t n = strlen(id);
    if (n < 3 || strcmp(id + n - 2, "_b") != 0) {
        return 1; /* a first round's */
    }
    char first[64];
    snprintf(first, sizeof(first), "%.*s", (int)(n - 2), id);
    const int f = ico_d179_step_index(first);
    for (int i = 0; i < p->nLive; i++) {
        if (p->live[i].step == (uint8_t)f) {
            return p->live[i].drift != 0;
        }
    }
    return 1; /* its first round has no numbers: this round is the only one */
}

double ico_d179_estimate_ms(const IcoD179Progress *p, int frames, double liveLeftMs, int first)
{
    /* the modelled time (the steps sized by their samples, the kept frames'
       own picture times where G1 measured them, else the Mali-G52's), the
       why's reserve left, and the starts' preparation: the last start's
       own, measured, else the cold figure; this start's when first */
    (void)frames;
    (void)liveLeftMs;
    const double each = p->prepMs > 0.0 ? p->prepMs : ICO_D179_PREPARE_MS;
    double ms = ico_d179_model_ms(p, ico_d179_mali_pic_ms, each) + ico_d179_why_left_ms(p);
    /* this start is running: its boot and preparation are behind it */
    ms -= first ? 0.0 : ICO_D179_BOOT_MS + each;
    return ms > 0.0 ? ms : 0.0;
}

int ico_d179_group_armed(const IcoD179Progress *p, int g)
{
    const int st = ico_d179_group_start(g);
    return st >= 0 && p->armed[st];
}

double ico_d179_why_left_ms(const IcoD179Progress *p)
{
    const double left = ICO_D179_WHY_RESERVE_MS - p->whyMs;
    return left > 0.0 ? left : 0.0;
}

/* ------------------------------------------------------ the results */

int ico_d179_res_decisive(const IcoD179Res *r)
{
    double sp = 0.0, e = 0.0;
    (void)ico_d179_resolved(r, &sp, &e);
    if (ico_d179_res_by_gpu(r)) {
        return fabs(e) > 2.0 * sp;
    }
    return fabs(e) > 2.0 * sp && ((r->lo > 0.0f) == (r->hi > 0.0f)) && r->lo != 0.0f;
}

void ico_d179_res_merge(const IcoD179Res *a, const IcoD179Res *b, IcoD179Res *out)
{
    IcoD179Res m = *a;
    m.baseMs = (a->baseMs + b->baseMs) / 2.0f;
    m.varMs = (a->varMs + b->varMs) / 2.0f;
    m.gpuBase = (a->gpuBase + b->gpuBase) / 2.0f;
    m.gpuVar = (a->gpuVar + b->gpuVar) / 2.0f;
    m.lo = a->lo < b->lo ? a->lo : b->lo;
    m.hi = a->hi > b->hi ? a->hi : b->hi;
    m.spread = a->spread > b->spread ? a->spread : b->spread;
    m.gpuSpread = a->gpuSpread > b->gpuSpread ? a->gpuSpread : b->gpuSpread;
    m.outside = (uint8_t)(a->outside && b->outside && ((a->lo > 0.0f) == (b->lo > 0.0f)));
    m.compared = (uint16_t)(a->compared + b->compared);
    m.differing = (uint16_t)(a->differing + b->differing);
    m.pixels = a->pixels > b->pixels ? a->pixels : b->pixels;
    *out = m;
}

int ico_d179_res_by_gpu(const IcoD179Res *r)
{
    return r->gpuBase > 0.0f && r->gpuVar > 0.0f && r->gpuSpread > 0.0f;
}

int ico_d179_resolved(const IcoD179Res *r, double *spread, double *effect)
{
    if (ico_d179_res_by_gpu(r)) {
        /* by the GPU's time: its effect beyond the wider of the two GPU
           quartile ranges */
        const double e = (double)r->gpuVar - (double)r->gpuBase;
        const double sp = (double)r->gpuSpread;
        if (spread) {
            *spread = sp;
        }
        if (effect) {
            *effect = e;
        }
        return fabs(e) > sp;
    }
    const double e = (double)r->varMs - (double)r->baseMs;
    const double rounds = fabs((double)r->hi - (double)r->lo);
    const double sp = (double)r->spread > rounds ? (double)r->spread : rounds;
    if (spread) {
        *spread = sp;
    }
    if (effect) {
        *effect = e;
    }
    /* resolved: the effect beyond the base's own spread and the rounds'
       range, every round the same sign */
    return fabs(e) > sp && ((r->lo > 0.0f) == (r->hi > 0.0f)) && r->lo != 0.0f;
}

void ico_d179_result(IcoD179Progress *p, const IcoD179Res *r)
{
    if (p->nRes >= ICO_D179_RES_MAX) {
        /* full: the newest is not kept, the older (stage 1's first) are */
        p->resDropped++;
        return;
    }
    p->res[p->nRes++] = *r;
}

/* --------------------------------------------------------- the picks */

static const char *const k_pickWords[ICO_D179_PICK_STAGES] = {
    "the title's opening",     "the ride in (stage 41)", "the boat (stage 42)",
    "the hall (stage 43)",     "the hall (stage 45)",    "the cage (stage 40)",
    "the first room (stage 3)"};
static const uint32_t k_settle[ICO_D179_PICK_STAGES] = {120, 120, 150, 30, 30, 20, 150};

void ico_d179_pick_init(IcoD179Pick *p, const int stages[ICO_D179_PICK_STAGES], int title)
{
    memset(p, 0, sizeof(*p));
    for (int i = 0; i < ICO_D179_PICK_STAGES; i++) {
        p->stage[i] = i == 0 ? title : stages[i];
        p->settle[i] = k_settle[i];
        p->done[i] = p->stage[i] < 0;
    }
    p->named[3] = p->named[4] = 1;
    p->most[2] = 1;
    p->cur = -1;
    p->curStage = INT_MIN; /* no stage seen yet */
    p->armed = -1;
}

int ico_d179_pick_picture(IcoD179Pick *p, int stage, int opening, uint64_t vuTris, uint32_t frame)
{
    int slot = -1;
    if (stage == p->stage[0]) {
        slot = opening ? 0 : -1; /* the title's menus are not the opening */
    } else {
        for (int i = 1; i < ICO_D179_PICK_STAGES; i++) {
            if (stage == p->stage[i]) {
                slot = i;
                break;
            }
        }
    }
    if (stage != p->curStage || slot != p->cur) {
        /* a stage change (or the title's opening left): the count anew; an
           arm of another stage dropped */
        p->curStage = stage;
        p->cur = slot;
        p->pics = 0;
        p->stageMost = 0;
        if (p->armed >= 0 && p->armed != slot) {
            p->armed = -1;
        }
    }
    if (slot < 0 || p->done[slot]) {
        return -1;
    }
    p->pics++;
    if (vuTris > p->stageMost) {
        p->stageMost = vuTris;
    }
    if (p->pics < p->settle[slot]) {
        return -1;
    }
    /* at least half the stage's most so far (no fade or black picture);
       the boat's the most so far */
    const int heavy = p->most[slot] ? vuTris >= p->stageMost : vuTris * 2u >= p->stageMost;
    if (!heavy || vuTris == 0) {
        return -1;
    }
    p->armed = slot;
    p->armedFrame = frame; /* the newest that qualifies (the pump keeps it while held) */
    return slot;
}

void ico_d179_pick_done(IcoD179Pick *p, int kept)
{
    if (p->armed < 0) {
        return;
    }
    if (kept) {
        p->done[p->armed] = 1;
    }
    p->armed = -1;
}

const char *ico_d179_pick_words(int slot)
{
    return slot >= 0 && slot < ICO_D179_PICK_STAGES ? k_pickWords[slot] : "a picture";
}

int ico_d179_frame_slot(const IcoD179Frame *f)
{
    switch (f->kind) {
    case ICO_BENCH_BOAT:
        return 2;
    case ICO_BENCH_HALL43:
        return 3;
    case ICO_BENCH_HALL45:
        return 4;
    case ICO_BENCH_ROOM3:
        return 6;
    default:
        return f->kind >= ICO_D179_KIND_OTHER &&
                       f->kind < ICO_D179_KIND_OTHER + ICO_D179_PICK_STAGES
                   ? f->kind - ICO_D179_KIND_OTHER
                   : -1;
    }
}

int ico_d179_slot_kept(const IcoD179Progress *p, int slot)
{
    for (int i = 0; i < p->nFrames; i++) {
        if (ico_d179_frame_slot(&p->frame[i]) == slot) {
            return 1;
        }
    }
    return 0;
}

int ico_d179_scenes_kept(const IcoD179Progress *p)
{
    for (int s = 1; s < ICO_D179_PICK_STAGES; s++) {
        if (!ico_d179_slot_kept(p, s)) {
            return 0;
        }
    }
    return 1;
}

void ico_d179_pick_mark_kept(IcoD179Pick *k, const IcoD179Progress *p)
{
    for (int s = 0; s < ICO_D179_PICK_STAGES; s++) {
        k->done[s] |= (uint8_t)ico_d179_slot_kept(p, s);
    }
}

int ico_d179_pick_complete(const IcoD179Pick *p)
{
    for (int i = 0; i < ICO_D179_PICK_STAGES; i++) {
        if (!p->done[i]) {
            return 0;
        }
    }
    return 1;
}

/* --------------------------------------------------------- the journey */

/* the waits between presses (ms) */
#define J_GAP_MS 900.0
#define J_START_GAP_MS 2000.0

void ico_d179_journey_init(IcoD179Journey *j)
{
    memset(j, 0, sizeof(*j));
    j->lastMs = -1e9;
    j->sceneSince = -1.0;
    j->lastItem = -1;
}

static int press(IcoD179Journey *j, double nowMs, double gap, int word, const char *why,
                 const char **words)
{
    if (nowMs - j->lastMs < gap) {
        return 0;
    }
    j->lastMs = nowMs;
    if (words) {
        *words = why;
    }
    return word;
}

int ico_d179_journey_press(IcoD179Journey *j, const IcoD179Layouts *l, int stage, int layout,
                           int roomStage, int ready, double nowMs, const char **words)
{
    const int roomReady = (ready & ICO_D179_J_ROOM_KEPT) != 0;
    if (words) {
        *words = NULL;
    }
    if (stage == l->stageTitle) {
        if (j->phase != ICO_D179_J_TITLE) {
            j->phase = ICO_D179_J_TITLE; /* back at the title (the game's own end) */
        }
        if (layout == l->layoutScene) {
            /* the title's opening plays (START would end it) until its frame
               is kept and some more of it has played */
            if (!(ready & ICO_D179_J_TITLE_KEPT)) {
                j->sceneSince = -1.0;
                return 0;
            }
            if (j->sceneSince < 0.0) {
                j->sceneSince = nowMs;
            }
            if (nowMs - j->sceneSince < ICO_D179_J_OPENING_MS) {
                return 0;
            }
            return press(j, nowMs, J_START_GAP_MS, ICO_D179_PAD_START,
                         "the title's opening: START, its picture kept", words);
        }
        if (layout == l->layoutTitleContinue || layout == l->layoutTitleNew) {
            j->menuSeen = 1;
        }
        const int quit = l->layoutQuit >= 0 && layout == l->layoutQuit;
        const int cont =
            layout == l->layoutLoadFiles || layout == l->layoutMcFiles || layout == l->layoutLoad;
        const int known = layout == l->layoutTitleContinue || layout == l->layoutTitleNew ||
                          layout == l->layoutVibe ||
                          (l->layoutNewGame >= 0 && layout == l->layoutNewGame);
        if (j->menuFailed) {
            return 0; /* the director's fallback takes it from here */
        }
        if (known && l->inputReady == 0) {
            /* the layout's fade, or the title's card check not decided: a
               press there is dropped by the game (layout_texture.c) */
            return 0;
        }
        if (quit || cont || l->settingsOpen || (j->menuSeen && !known)) {
            if (j->confirmNew && (cont || !known)) {
                /* a confirm on New Game led to the Continue path: counted,
                   bounded */
                j->confirmNew = 0;
                if (++j->wrongConfirms >= ICO_D179_J_WRONG_CONFIRMS) {
                    j->menuFailed = 1;
                }
            }
            /* the Continue path (the card check, its file lists, the load),
               the port's Settings or its quit question, or a screen not
               known at the title once the menu was seen: Back alone (a
               confirm there could load a save or quit), and the next way to
               New Game */
            const int w = press(j, nowMs, J_GAP_MS, l->padBack,
                                quit              ? "the quit question: back"
                                : cont            ? "the Continue path: back to the menu"
                                : l->settingsOpen ? "the Settings menu: back to the title"
                                                  : "a screen not known at the title: back",
                                words);
            if (w) {
                j->menuTry++;
                j->moved = 0;
            }
            return w;
        }
        if (layout == l->layoutTitleContinue && l->menuItem >= 0 && l->itemNew >= 0) {
            /* the cursor read from the game (its item): moved until it is
               New Game, confirmed only there; Down first, Up where a Down
               did not move it */
            if (l->menuItem == l->itemNew) {
                const int w = press(j, nowMs, J_GAP_MS, l->padConfirm,
                                    "the title menu: New Game under the cursor, confirm", words);
                if (w) {
                    j->confirmNew = 1;
                }
                return w;
            }
            if (j->menuMoves >= ICO_D179_J_MENU_MOVES) {
                j->menuFailed = 1;
                return 0;
            }
            const int stuck = j->lastMove != 0 && j->lastItem == l->menuItem;
            const int mv =
                stuck ? (j->lastMove == ICO_D179_PAD_DOWN ? ICO_D179_PAD_UP : ICO_D179_PAD_DOWN)
                      : (j->lastMove ? j->lastMove : ICO_D179_PAD_DOWN);
            const int w = press(j, nowMs, J_GAP_MS, mv,
                                mv == ICO_D179_PAD_DOWN ? "the title menu: down towards New Game"
                                                        : "the title menu: up towards New Game",
                                words);
            if (w) {
                j->menuMoves++;
                j->lastMove = mv;
                j->lastItem = l->menuItem;
            }
            return w;
        }
        if (layout == l->layoutTitleContinue) {
            /* Continue (item 49) and New Game (50), the Settings row under
               50 (layout_action.c la_title_continue_or_new; settings.h), the
               cursor not readable: confirm where it is; then Down and
               confirm; then Up and confirm; round again */
            static const int k_move[3] = {0, ICO_D179_PAD_DOWN, ICO_D179_PAD_UP};
            const int mv = k_move[j->menuTry % 3];
            if (mv && !j->moved) {
                const int w = press(
                    j, nowMs, J_GAP_MS, mv,
                    mv == ICO_D179_PAD_DOWN ? "the title menu: down" : "the title menu: up", words);
                if (w) {
                    j->moved = 1;
                }
                return w;
            }
            return press(j, nowMs, J_GAP_MS, l->padConfirm, "the title menu: confirm", words);
        }
        if (layout == l->layoutTitleNew) {
            const int w =
                press(j, nowMs, J_GAP_MS, l->padConfirm, "the title menu: New Game", words);
            j->confirmNew = w ? 1 : j->confirmNew;
            return w;
        }
        if (layout == l->layoutVibe) {
            return press(j, nowMs, J_GAP_MS, l->padConfirm, "the vibration choice: as it is",
                         words);
        }
        if (l->layoutNewGame >= 0 && layout == l->layoutNewGame) {
            return press(j, nowMs, J_GAP_MS, ICO_D179_PAD_START,
                         "the New Game screen: start (Normal, mirror off)", words);
        }
        /* the boot's signs and the logo (port/input/pad-boot.txt's screens
           2-5), before the title menu was first seen: LEFT, confirm and
           START in turn, each of which advances the sign that is up or does
           nothing there */
        static const int k_boot[3] = {ICO_D179_PAD_LEFT, 0, ICO_D179_PAD_START};
        const int b = k_boot[j->bootTurn % 3];
        const int w = press(j, nowMs, J_START_GAP_MS, b ? b : l->padConfirm,
                            b == ICO_D179_PAD_LEFT    ? "a boot sign: LEFT"
                            : b == ICO_D179_PAD_START ? "a boot sign: START"
                                                      : "a boot sign: confirm",
                            words);
        if (w) {
            j->bootTurn++;
        }
        return w;
    }
    if (j->phase == ICO_D179_J_TITLE) {
        j->phase = ICO_D179_J_PLAY;
    }
    j->confirmNew = 0;
    if (layout == l->layoutPause) {
        j->phase = ICO_D179_J_PAUSED;
        return 0;
    }
    if (stage == roomStage && roomReady && j->phase != ICO_D179_J_PAUSED) {
        j->phase = ICO_D179_J_ROOM;
        if (!j->pausedAsked || nowMs - j->lastMs >= J_START_GAP_MS * 2.0) {
            j->pausedAsked = 1;
            return press(j, nowMs, J_START_GAP_MS, ICO_D179_PAD_START, "the first room: the pause",
                         words);
        }
    }
    return 0; /* the scenes play themselves (a press could end a cutscene) */
}

/* --------------------------------------------------------- the director */

void ico_d179_dir_init(IcoD179Dir *d, int group)
{
    memset(d, 0, sizeof(*d));
    d->group = group;
    d->step = -1;
    d->restAt = d->waitAt = d->gapAt = -1.0;
    d->lastNudge = -1e9;
    d->lastStage = d->lastLayout = INT_MIN;
    ico_d179_journey_init(&d->j);
}

void ico_d179_dir_rested(IcoD179Dir *d, double busyMs)
{
    d->gapAt = d->active;
    d->gapMs = ico_d179_gap_ms(busyMs);
}

void ico_d179_dir_bench_begun(IcoD179Dir *d, int step)
{
    d->mode = 3;
    d->step = step;
}

void ico_d179_dir_bench_over(IcoD179Dir *d)
{
    if (d->mode == 3) {
        d->mode = 0;
        d->step = -1;
    }
}

/* the gentle rules between steps (diag179_plan.h): 1 a step may begin, 0
   hold (the screen's words in *a), -1 the phone stayed warm past the
   bound (the part's steps left closed, its reason in a->why) */
static int dir_gentle(IcoD179Dir *d, IcoD179Progress *p, const IcoD179Obs *o, IcoD179Act *a)
{
    if (o->thermal >= 0 && !p->thermalRead) {
        p->thermalRead = 1;
        a->changed = 1;
    }
    if (d->gapAt < 0.0 && o->thermal >= ICO_D179_THERMAL_PAUSE) {
        d->gapAt = d->active; /* warm before a step: a hold of its own */
        d->gapMs = 0.0;
    }
    if (d->gapAt < 0.0) {
        return 1;
    }
    const int was = d->cooling;
    const double waited = d->active - d->gapAt;
    const int hold = ico_d179_hold(o->thermal, &d->cooling, waited, d->gapMs);
    if (d->cooling && !was) {
        p->coolPauses++;
        a->changed = 1;
    }
    if (d->cooling) {
        p->coolMs += d->dt;
    }
    if (hold) {
        a->screen = ICO_D179_SCR_COOL; /* a rest between steps, or the phone cooling */
        a->leftMs = d->cooling ? d->gapMs + ICO_D179_COOL_MOST_MS - waited : d->gapMs - waited;
        return 0;
    }
    d->gapAt = -1.0;
    if (d->cooling) {
        /* still warm at the bound: this part's steps left are not run */
        d->cooling = 0;
        snprintf(a->why, sizeof(a->why),
                 "not run: the phone stayed warm (Android's thermal status %d) for %.0f minutes "
                 "of waiting",
                 o->thermal, ICO_D179_COOL_MOST_MS / 60000.0);
        return -1;
    }
    return 1;
}

static int dir_at_rest(const IcoD179Obs *o)
{
    const IcoD179Layouts *l = o->lay;
    return (o->stage == l->stageTitle &&
            (o->layout == l->layoutTitleContinue || o->layout == l->layoutTitleNew)) ||
           o->layout == l->layoutPause;
}

/* the presses that bring the game to a still screen: at the title, towards
   its menu (the journey's rules: never a confirm off the known screens);
   elsewhere START to the pause, one every ICO_D179_PAUSE_GAP_MS */
static int dir_rest_press(IcoD179Dir *d, const IcoD179Obs *o, const char **why)
{
    const IcoD179Layouts *l = o->lay;
    if (o->stage == l->stageTitle) {
        if (o->layout == l->layoutScene) {
            return press(&d->j, d->active, J_START_GAP_MS, ICO_D179_PAD_START,
                         "the title's opening: START to the menu", why);
        }
        if ((l->layoutNewGame >= 0 && o->layout == l->layoutNewGame) ||
            o->layout == l->layoutVibe) {
            return press(&d->j, d->active, J_GAP_MS, l->padBack,
                         "the New Game path: back to the menu (no journey now)", why);
        }
        /* the journey's own rules for the rest (the boot signs before the
           menu, Back on the Continue path and the unknown screens) */
        const int w = ico_d179_journey_press(&d->j, l, o->stage, o->layout, o->opening[6],
                                             ICO_D179_J_TITLE_KEPT, d->active, why);
        return w == l->padConfirm &&
                       (o->layout == l->layoutTitleContinue || o->layout == l->layoutTitleNew)
                   ? 0 /* at the menu: nothing (the rest is reached) */
                   : w;
    }
    if (o->layout == l->layoutPause || d->active - d->lastNudge < ICO_D179_PAUSE_GAP_MS) {
        return 0;
    }
    d->lastNudge = d->active;
    if (why) {
        *why = "not still outside the title: START to the pause";
    }
    return ICO_D179_PAD_START;
}

/* 1 the screen held still (a step may run), 0 wait (a press in *a when
   due), -1 the bound ran out (its reason in a->why) */
static int dir_rest(IcoD179Dir *d, const IcoD179Obs *o, IcoD179Act *a)
{
    if (d->waitAt < 0.0) {
        d->waitAt = d->active;
    }
    const double w = d->active - d->waitAt;
    a->screen = ICO_D179_SCR_REST;
    a->leftMs = ICO_D179_REST_MS - w;
    if (dir_at_rest(o)) {
        if (d->restAt < 0.0) {
            d->restAt = d->active;
        }
        if (d->active - d->restAt >= ICO_D179_HOLD_MS) {
            d->waitAt = -1.0;
            return 1;
        }
    } else {
        d->restAt = -1.0;
        d->waited += d->dt; /* the part's time away from a still screen */
    }
    if (w > ICO_D179_REST_MS || d->waited > ICO_D179_REST_PART_MS) {
        snprintf(a->why, sizeof(a->why),
                 "not run: no still screen (the title menu or the pause) in %.0f s (this part's "
                 "time away from one %.0f s in all): the game at stage %d, screen %d",
                 w / 1000.0, d->waited / 1000.0, o->stage, o->layout);
        d->waitAt = -1.0;
        return -1;
    }
    if (!dir_at_rest(o) && d->active - d->layoutAt >= ICO_D179_STABLE_MS) {
        const char *why = NULL;
        const int word = dir_rest_press(d, o, &why);
        if (word) {
            a->kind = ICO_D179_DO_PRESS;
            a->word = word;
            snprintf(a->why, sizeof(a->why), "%s", why ? why : "");
        }
    }
    return 0;
}

/* the part's steps still to do closed with the reason (the start step,
   running, left to its own end) */
static void dir_close_part(IcoD179Dir *d, IcoD179Progress *p, int kind, const char *why)
{
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (k_steps[i].group == d->group && open_state(p->state[i]) &&
            (kind < 0 || k_steps[i].kind == kind)) {
            p->state[i] = ICO_D179_NA;
            clean(p->note[i], sizeof(p->note[i]), why);
        }
    }
}

static int dir_journey(IcoD179Dir *d, IcoD179Progress *p, const IcoD179Obs *o, IcoD179Act *a)
{
    const IcoD179Layouts *l = o->lay;
    const int room = o->opening[ICO_D179_PICK_STAGES - 1];
    const double elapsed = d->active - d->modeAt;
    int end = 0, state = ICO_D179_DONE;
    if (o->stage == o->opening[1]) {
        d->reached41 = 1;
    }
    /* the opening's order: a stage outside it, or one before the last seen,
       is not this new game's (a save loaded, or past the first room) */
    int place = -1;
    for (int i = 0; i < ICO_D179_PICK_STAGES; i++) {
        place = o->stage == o->opening[i] ? i : place;
    }
    /* no stage yet (the boot before the first stage loads: stage_no -1) is
       not a stage outside the opening */
    if (o->stage < 0) {
        place = d->openingAt;
    }
    if (o->stage != l->stageTitle && (place < 0 || place < d->openingAt)) {
        snprintf(a->why, sizeof(a->why),
                 "stopped: stage %d is not the new game's opening (a save loaded, or past the "
                 "first room); %d pictures kept",
                 o->stage, o->nFrames);
        end = 1;
        state = o->nFrames > 0 ? ICO_D179_DONE : ICO_D179_NA;
    } else if (place > d->openingAt) {
        d->openingAt = place;
    }
    /* the menu could not start the new game (its moves or its wrong
       confirms used up), or no ride in: the fallback, once a run, is the
       next start entering the opening at the ride in itself (the developer
       start, ICO_START_STAGE; ico_d179_group_env); the journey runs again
       there */
    const int noMenu = d->j.menuFailed || (!d->reached41 && elapsed > ICO_D179_J41_MS);
    if (!end && noMenu && !p->viaRide && o->stage == l->stageTitle) {
        p->viaRide = 1;
        p->menuFails++;
        snprintf(a->why, sizeof(a->why),
                 "the title menu did not start the new game (%s, at screen %d): the next start "
                 "enters the opening at the ride in",
                 d->j.menuFailed ? "the cursor did not reach New Game, or its confirm went the "
                                   "Continue way"
                                 : "no ride in within the journey's time",
                 o->layout);
        if (d->tracked && d->step >= 0) {
            /* to do again (not lost, not ended): the next start's */
            p->state[d->step] = ICO_D179_TODO;
            clean(p->note[d->step], sizeof(p->note[d->step]), a->why);
            if (p->inflight == d->step) {
                p->inflight = -1;
                p->inflightWhat[0] = '\0';
            }
        }
        a->kind = ICO_D179_DO_PART_END;
        a->step = d->step;
        a->changed = 1;
        d->mode = 0;
        d->step = -1;
        return a->kind;
    }
    if (!end && o->layout == l->layoutPause && (d->play || o->stage != room)) {
        /* paused outside the first room (a START that skipped a scene, a
           start that entered at the ride in): START to play on */
        if (d->active - d->lastNudge >= ICO_D179_PAUSE_GAP_MS &&
            d->active - d->layoutAt >= ICO_D179_STABLE_MS) {
            d->lastNudge = d->active;
            a->kind = ICO_D179_DO_PRESS;
            a->word = ICO_D179_PAD_START;
            snprintf(a->why, sizeof(a->why), "paused outside the first room: START to play on");
        }
        a->screen = d->play ? ICO_D179_SCR_PLAY : ICO_D179_SCR_KEEP;
        a->leftMs = ICO_D179_JOURNEY_MOST_MS - elapsed;
        if (elapsed <= ICO_D179_JOURNEY_MOST_MS) {
            return a->kind;
        }
    }
    if (!end && !d->play) {
        const int paused = o->layout == l->layoutPause;
        if (!d->reached41 && elapsed > ICO_D179_J41_MS) {
            snprintf(a->why, sizeof(a->why),
                     "did not reach the ride in (stage 41) in %.0f minutes (held at stage %d, "
                     "screen %d): the steps run on the %d pictures kept from the title",
                     ICO_D179_J41_MS / 60000.0, o->stage, o->layout, o->nFrames);
            end = 1;
            state = o->nFrames > 0 ? ICO_D179_DONE : ICO_D179_NA;
        } else if (paused && (o->ready & ICO_D179_J_ROOM_KEPT)) {
            snprintf(a->why, sizeof(a->why), "%d pictures kept", o->nFrames);
            end = 1;
        } else if (elapsed > ICO_D179_JOURNEY_MOST_MS) {
            snprintf(a->why, sizeof(a->why),
                     "%d pictures kept (the journey's time ran out before the first room's pause)",
                     o->nFrames);
            end = 1;
            state = o->nFrames > 0 ? ICO_D179_DONE : ICO_D179_NA;
        }
    } else if (!end) {
        if (o->stage == room && o->layout != l->layoutPause && o->roomPics >= ICO_D179_ROOM_PICS) {
            snprintf(a->why, sizeof(a->why), "the first room reached");
            end = 1;
        } else if (elapsed > ICO_D179_JOURNEY_MOST_MS) {
            snprintf(a->why, sizeof(a->why), "the first room not reached in the journey's time");
            end = 1;
            state = ICO_D179_NA;
        }
    }
    if (end) {
        if (d->tracked) {
            (void)ico_d179_end(p, d->step, state, a->why, elapsed, 0);
        }
        a->kind = ICO_D179_DO_JOURNEY_END;
        a->step = d->step;
        a->changed = 1;
        d->j.lastMs = -1e9; /* the play journey's clock ran ahead (its opening's wait) */
        d->mode = 0;
        d->step = -1;
        d->waitAt = d->restAt = -1.0;
        return a->kind;
    }
    a->screen = d->play ? ICO_D179_SCR_PLAY : ICO_D179_SCR_KEEP;
    a->leftMs = ICO_D179_JOURNEY_MOST_MS - elapsed;
    if (d->active - d->layoutAt < ICO_D179_STABLE_MS) {
        return ICO_D179_DO_NONE; /* a press decided on a screen held still */
    }
    const char *why = NULL;
    /* the play journey keeps nothing: the title's opening may move on at
       once (its wait passed), the first room never paused */
    const int w =
        ico_d179_journey_press(&d->j, l, o->stage, o->layout, d->play ? INT_MIN : room,
                               d->play ? ICO_D179_J_TITLE_KEPT : o->ready,
                               d->play ? d->active + ICO_D179_J_OPENING_MS : d->active, &why);
    if (w) {
        a->kind = ICO_D179_DO_PRESS;
        a->word = w;
        snprintf(a->why, sizeof(a->why), "%s", why ? why : "");
    }
    return a->kind;
}

static int dir_live(IcoD179Dir *d, const IcoD179Obs *o, IcoD179Act *a)
{
    a->step = d->step;
    a->screen = ICO_D179_SCR_LIVE;
    if (o->background) {
        a->kind = ICO_D179_DO_LIVE_END;
        a->liveState = ICO_D179_PAUSED;
        snprintf(a->why, sizeof(a->why), "the app left the screen: run again");
        d->mode = 0;
        d->step = -1;
        return a->kind;
    }
    const double held = d->active - d->liveAt;
    if (!d->liveMeasuring) {
        a->leftMs = ICO_D179_LIVE_MS + ICO_D179_LIVE_SETTLE_MS - held;
        if (held >= ICO_D179_LIVE_SETTLE_MS) {
            d->liveMeasuring = 1;
            d->liveAt = d->active;
            a->kind = ICO_D179_DO_LIVE_MEASURE;
        }
        return a->kind;
    }
    /* a two-at-a-time configuration held longer while its ahead order has
       no verdict, at most ICO_D179_LIVE_MORE_MS */
    const double want = ICO_D179_LIVE_MS + (o->liveWantMore ? ICO_D179_LIVE_MORE_MS : 0.0);
    a->leftMs = want - held;
    if (held >= want || held >= ICO_D179_LIVE_MS + ICO_D179_LIVE_MORE_MS) {
        a->kind = ICO_D179_DO_LIVE_END;
        a->liveState = ICO_D179_DONE;
        d->mode = 0;
        d->step = -1;
        d->liveMeasuring = 0;
    }
    return a->kind;
}

int ico_d179_dir_tick(IcoD179Dir *d, IcoD179Progress *p, const IcoD179Obs *o, IcoD179Act *a)
{
    memset(a, 0, sizeof(*a));
    a->step = -1;
    /* the clocks: the app's time on the screen alone */
    d->dt = 0.0;
    if (d->haveLast) {
        double dt = o->nowMs - d->last;
        dt = dt < 0.0 ? 0.0 : dt > ICO_D179_TICK_MOST_MS ? ICO_D179_TICK_MOST_MS : dt;
        d->dt = o->background ? 0.0 : dt;
        d->active += d->dt;
    }
    d->last = o->nowMs;
    d->haveLast = 1;
    if (o->stage != d->lastStage || o->layout != d->lastLayout) {
        d->lastStage = o->stage;
        d->lastLayout = o->layout;
        d->layoutAt = d->active;
    }
    if (p->finished) {
        return ICO_D179_DO_NONE;
    }
    if (o->deviceGone) {
        /* the loss's own path (the window's: the step lost, a restart or
           the loss box) takes over: no step picked on a lost device */
        snprintf(a->why, sizeof(a->why), "the graphics device is lost");
        a->screen = ICO_D179_SCR_LOST;
        return ICO_D179_DO_NONE;
    }
    if (d->mode == 1) {
        return dir_journey(d, p, o, a);
    }
    if (d->mode == 2) {
        return dir_live(d, o, a);
    }
    if (d->mode == 3) {
        /* a bench step in flight: its next frame once the hold after the
           last is over; nothing blocks the game thread in between (the
           game presents, input and the lifecycle are served) */
        a->step = d->step;
        if (o->background) {
            a->kind = ICO_D179_DO_BENCH_FRAME; /* the window ends it as left */
            return a->kind;
        }
        const int g = dir_gentle(d, p, o, a);
        if (g == 0) {
            return ICO_D179_DO_NONE;
        }
        if (g < 0) {
            for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
                if (i != d->step && k_steps[i].group == d->group && open_state(p->state[i]) &&
                    k_steps[i].kind != ICO_D179_K_START) {
                    p->state[i] = ICO_D179_NA;
                    clean(p->note[i], sizeof(p->note[i]), a->why);
                }
            }
            a->word = 1;
            a->changed = 1;
        }
        a->kind = ICO_D179_DO_BENCH_FRAME;
        return a->kind;
    }
    if (o->background) {
        return ICO_D179_DO_NONE; /* nothing begins while the app is away */
    }
    {
        const int g = dir_gentle(d, p, o, a);
        if (g == 0) {
            return ICO_D179_DO_NONE;
        }
        if (g < 0) {
            for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
                if (k_steps[i].group == d->group && open_state(p->state[i]) &&
                    k_steps[i].kind != ICO_D179_K_START) {
                    p->state[i] = ICO_D179_NA;
                    clean(p->note[i], sizeof(p->note[i]), a->why);
                }
            }
            a->kind = ICO_D179_DO_PART_END;
            a->changed = 1;
            return a->kind;
        }
    }
    uint8_t was[ICO_D179_STEPS_MAX];
    memcpy(was, p->state, sizeof(was));
    const int step = ico_d179_step_pick(p, d->group);
    a->changed = memcmp(was, p->state, sizeof(was)) != 0;
    const int st0 = ico_d179_group_start(d->group);
    const int startRunning = st0 >= 0 && p->state[st0] == ICO_D179_RUNNING;
    if (step >= 0 && k_steps[step].kind == ICO_D179_K_CMP && o->cmpOff) {
        snprintf(a->why, sizeof(a->why),
                 "the compaction turned itself off in this start: the next sub-step in a new "
                 "start");
        a->kind = ICO_D179_DO_PART_END;
        return a->kind;
    }
    if (step < 0) {
        if (startRunning) {
            /* a part whose only step is its start (G4): its start-up tests
               are over once the game holds still (or the wait's bound) */
            const int r = dir_rest(d, o, a);
            if (r == 0) {
                return a->kind;
            }
            a->kind = ICO_D179_DO_START_END;
            return a->kind;
        }
        if (!d->partCooled) {
            /* the cool-off between parts: a still screen before the next
               part's start */
            d->partCooled = 1;
            d->gapAt = d->active;
            d->gapMs = ICO_D179_PART_COOL_MS;
            a->screen = ICO_D179_SCR_COOL;
            a->leftMs = ICO_D179_PART_COOL_MS;
            return ICO_D179_DO_NONE;
        }
        a->kind = ICO_D179_DO_PART_END;
        return a->kind;
    }
    const IcoD179Step *st = &k_steps[step];
    a->step = step;
    {
        /* above the game's own load at the phone's settings: not run */
        const char *why = NULL;
        if (!ico_d179_step_load_ok(step, &o->load, &why)) {
            char note[ICO_D179_NOTE];
            snprintf(note, sizeof(note), "not run: above the game's own load here (%s)", why);
            (void)ico_d179_end(p, step, ICO_D179_NA, note, 0.0, 0);
            snprintf(a->why, sizeof(a->why), "%s: not run: above the game's own load (%s)", st->id,
                     why);
            a->kind = ICO_D179_DO_CLOSED;
            a->changed = 1;
            return a->kind;
        }
    }
    if (st->kind == ICO_D179_K_JOURNEY) {
        const int menuSeen = d->j.menuSeen;
        ico_d179_journey_init(&d->j);
        d->j.menuSeen = menuSeen;
        d->mode = 1;
        d->step = step;
        /* play alone only when the opening's scenes are all kept; else keep
           what is missing (a start that entered at the ride in keeps them) */
        d->play = o->scenesKept;
        d->tracked = 1;
        d->reached41 = 0;
        d->openingAt = 0;
        d->modeAt = d->active;
        ico_d179_begin(p, step,
                       d->play ? "the opening played again" : "the opening, played by itself");
        a->kind = ICO_D179_DO_JOURNEY_BEGIN;
        a->changed = 1;
        return a->kind;
    }
    if (st->kind == ICO_D179_K_LIVE && !ico_d179_live_second(p, step)) {
        /* the second round only where the first's two halves disagree */
        (void)ico_d179_end(p, step, ICO_D179_NA,
                           "not run: its first round's two halves agreed (no drift)", 0.0, 0);
        snprintf(a->why, sizeof(a->why), "%s: not run, its first round's halves agreed", st->id);
        a->kind = ICO_D179_DO_CLOSED;
        a->changed = 1;
        return a->kind;
    }
    if (st->kind == ICO_D179_K_LIVE) {
        const IcoD179Layouts *l = o->lay;
        const int room = o->opening[ICO_D179_PICK_STAGES - 1];
        if (o->stage == room && o->layout != l->layoutPause) {
            d->mode = 2;
            d->step = step;
            d->liveMeasuring = 0;
            d->liveAt = d->active;
            d->waitAt = -1.0;
            ico_d179_begin(p, step, ico_d179_live_words(st->sw));
            a->kind = ICO_D179_DO_LIVE_BEGIN;
            a->changed = 1;
            return a->kind;
        }
        if (o->stage == l->stageTitle && d->journey2Tries < ICO_D179_JOURNEY2_TRIES &&
            o->layout != l->layoutScene) {
            /* the opening again (its step's state left as it is): at most
               ICO_D179_JOURNEY2_TRIES plays a start */
            const int j2 = ico_d179_step_index("journey2");
            const int menuSeen = d->j.menuSeen;
            ico_d179_journey_init(&d->j);
            d->j.menuSeen = menuSeen;
            d->journey2Tries++;
            d->mode = 1;
            d->step = j2 >= 0 ? j2 : step;
            d->play = 1;
            d->tracked = 0;
            d->reached41 = 0;
            d->openingAt = 0;
            d->modeAt = d->active;
            d->waitAt = -1.0;
            a->kind = ICO_D179_DO_JOURNEY_BEGIN;
            a->step = d->step;
            return a->kind;
        }
        /* paused in the room, or elsewhere: START (to play, or to the
           title's menu by the rest rules), bounded as a rest wait */
        if (d->waitAt < 0.0) {
            d->waitAt = d->active;
        }
        const double w = d->active - d->waitAt;
        a->screen = ICO_D179_SCR_REST;
        a->leftMs = ICO_D179_REST_MS - w;
        d->waited += d->dt;
        if (w > ICO_D179_REST_MS || d->waited > ICO_D179_REST_PART_MS ||
            (o->stage == l->stageTitle && d->journey2Tries >= ICO_D179_JOURNEY2_TRIES)) {
            snprintf(a->why, sizeof(a->why),
                     "not run: the first room was not reached in play (stage %d, screen %d, after "
                     "%d plays of the opening and %.0f s of waiting)",
                     o->stage, o->layout, d->journey2Tries, w / 1000.0);
            d->waitAt = -1.0;
            dir_close_part(d, p, ICO_D179_K_LIVE, a->why);
            a->kind = ICO_D179_DO_CLOSED;
            a->changed = 1;
            return a->kind;
        }
        if (d->active - d->layoutAt >= ICO_D179_STABLE_MS) {
            const char *why = NULL;
            int word = 0;
            if (o->stage == room && o->layout == l->layoutPause) {
                if (d->active - d->lastNudge >= ICO_D179_PAUSE_GAP_MS) {
                    d->lastNudge = d->active;
                    word = ICO_D179_PAD_START;
                    why = "the first room's pause: START to play";
                }
            } else {
                word = dir_rest_press(d, o, &why);
            }
            if (word) {
                a->kind = ICO_D179_DO_PRESS;
                a->word = word;
                snprintf(a->why, sizeof(a->why), "%s", why ? why : "");
            }
        }
        return a->kind;
    }
    if (st->kind == ICO_D179_K_BENCH || st->kind == ICO_D179_K_CMP) {
        const int r = dir_rest(d, o, a);
        if (r == 0) {
            return a->kind;
        }
        if (r < 0) {
            /* no still screen in the bound: the part's bench and compaction
               steps left are not applicable, with the reason */
            dir_close_part(d, p, ICO_D179_K_BENCH, a->why);
            dir_close_part(d, p, ICO_D179_K_CMP, a->why);
            a->kind = startRunning ? ICO_D179_DO_START_END : ICO_D179_DO_CLOSED;
            a->changed = 1;
            return a->kind;
        }
        a->kind = startRunning ? ICO_D179_DO_START_END : ICO_D179_DO_BENCH;
        return a->kind;
    }
    (void)ico_d179_end(p, step, ICO_D179_NA, "not in this build", 0.0, 0);
    snprintf(a->why, sizeof(a->why), "not in this build");
    a->kind = ICO_D179_DO_CLOSED;
    a->changed = 1;
    return a->kind;
}

/* --------------------------------------------------------- the answers */

/* a kept frame's words from its kind (window_diag179.c keep_frame) */
static const char *frame_words(const IcoD179Progress *p, int f)
{
    if (f < 0 || f >= p->nFrames) {
        return "a picture";
    }
    switch (p->frame[f].kind) {
    case ICO_BENCH_BOAT:
        return ico_d179_pick_words(2);
    case ICO_BENCH_HALL43:
        return ico_d179_pick_words(3);
    case ICO_BENCH_HALL45:
        return ico_d179_pick_words(4);
    case ICO_BENCH_ROOM3:
        return ico_d179_pick_words(6);
    default:
        return ico_d179_pick_words(p->frame[f].kind - ICO_D179_KIND_OTHER);
    }
}

/* the step's frames' results: those of step i, in order */
static int res_of(const IcoD179Progress *p, int i, const IcoD179Res **out, int max)
{
    int n = 0;
    for (int k = 0; k < p->nRes && n < max; k++) {
        if (p->res[k].step == i) {
            out[n++] = &p->res[k];
        }
    }
    return n;
}

size_t ico_d179_summary(const IcoD179Progress *p, char *out, size_t cap)
{
    size_t at = 0;
    const IcoD179Res *r[ICO_D179_FRAMES * 2];
    char line[ICO_D179_NOTE * 2];
    int any;
    if (cap) {
        out[0] = '\0';
    }
    int ran = 0, lost = 0, notRun = 0;
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        ran += p->state[i] == ICO_D179_DONE || p->state[i] == ICO_D179_LOST;
        lost += p->state[i] == ICO_D179_LOST;
        notRun += p->state[i] == ICO_D179_NA || p->state[i] == ICO_D179_SKIPPED ||
                  open_state(p->state[i]) || p->state[i] == ICO_D179_RUNNING;
    }
    diag179_put(
        out, cap, &at,
        "diag179 results: %s; %d starts (%d by hand of at most %d, %d by the app of at most %d%s); "
        "%d steps ran, %d lost the "
        "device, %d not run; %d pictures kept; the measuring %.1f of %.0f minutes%s%s\n",
        p->build, p->starts, p->handStarts, ICO_D179_RESTARTS, p->selfStarts,
        ICO_D179_SELF_RESTARTS,
        p->viaRide ? "; the menu did not start the new game: the opening entered at the ride in"
                   : "",
        ran, lost, notRun, p->nFrames, p->usedMs / 60000.0, ICO_D179_BOUND_MS / 60000.0,
        p->finished ? "" : " (not finished)", p->skipped ? " (ended by the player)" : "");

    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (k_steps[i].kind == ICO_D179_K_JOURNEY && p->note[i][0]) {
            diag179_put(out, cap, &at, "the %s: %s: %s\n", k_steps[i].id,
                        ico_d179_state_word(p->state[i]), p->note[i]);
        }
    }
    {
        int s1 = 0, s1open = 0;
        for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
            if (ico_d179_stage(k_steps[i].group) == 1) {
                s1++;
                s1open += open_state(p->state[i]) || p->state[i] == ICO_D179_RUNNING;
            }
        }
        diag179_put(
            out, cap, &at,
            "the stages: stage 1 (the %d steps that cannot lose the device) %s; stage 2 (the "
            "steps that may) %s\n",
            s1, s1open ? "not finished" : "finished",
            p->shared1 == ICO_D179_GATE_SHARED    ? "began after stage 1's results were shared"
            : p->shared1 == ICO_D179_GATE_WITHOUT ? "began without stage 1's results shared"
                                                  : "not begun");
    }
    if (p->inflight >= 0 && p->inflight < N_STEPS && p->state[p->inflight] == ICO_D179_RUNNING) {
        diag179_put(out, cap, &at, "about to run %s (%s, stage %d): %s\n", k_steps[p->inflight].id,
                    k_steps[p->inflight].words, ico_d179_stage(k_steps[p->inflight].group),
                    p->inflightWhat[0] ? p->inflightWhat : "begun");
    }
    if (p->stoppedAsk && p->stoppedStep >= 0 && p->stoppedStep < N_STEPS) {
        diag179_put(out, cap, &at, "the last start stopped unexpectedly at %s (not gone on yet)\n",
                    k_steps[p->stoppedStep].id);
    }
    diag179_put(
        out, cap, &at,
        "the gentle rules: the graphics chip busy at most %.0f %% of the measuring's time (an "
        "idle gap after each kept picture's replays); the phone's heat %s, %d wait%s for it to "
        "cool (%.0f s in all); %d kept picture%s left out of a step for the free memory\n",
        ICO_D179_DUTY * 100.0,
        p->thermalRead ? "read from Android's thermal status" : "not read here (no thermal status)",
        p->coolPauses, p->coolPauses == 1 ? "" : "s", p->coolMs / 1000.0, p->memShort,
        p->memShort == 1 ? "" : "s");
    diag179_put(out, cap, &at, "robust access: %s\n",
                p->robust == 1 ? "on (an Arm Mali by the Vulkan device's vendor id 0x13B5, or the "
                                 "player's [dev] gpu_robust)"
                : p->robust == 0
                    ? "as the release chooses (not an Arm Mali, by the Vulkan vendor id)"
                    : "not known (no start made the device)");
    if (p->blankStarts > 0) {
        diag179_put(
            out, cap, &at,
            "%d start%s: the screen showed nothing of what the build draws (its marker never "
            "read back): the run went on\n",
            p->blankStarts, p->blankStarts == 1 ? "" : "s");
    }
    if (p->runScale > 0) {
        /* the answers that depend on a player's setting, and what the run
           forced */
        diag179_put(
            out, cap, &at,
            "the run's settings: the scene at %dx (the player's: %s), anti-aliasing and upscaling "
            "off (forced: the zero-area cull's start-up test needs a whole-number scale and no "
            "MSAA); the player's own kept: glow %s (the glow and lamps steps apply only with it "
            "on), frame rate %s (the load rule's as fast as it goes), and the aspect, height, "
            "texture filter and motion blur (each step's cost is at these settings)\n",
            p->runScale,
            p->playerScale >= 1 && p->playerResW == 0 ? "the same"
            : p->playerScale == -1                    ? "auto"
            : p->playerResW > 0                       ? "a pixel size"
                                                      : "the window's size",
            p->glowOn ? "on" : "off", p->framerateUncapped ? "uncapped" : "original");
    }
    if (p->nFrames > 0 && !ico_d179_slot_kept(p, 0)) {
        diag179_put(
            out, cap, &at,
            "the title's opening picture not kept%s: the steps ran on the %d pictures kept\n",
            p->skipOpening ? " (the player's Options > Gameplay > Skip the opening is on)"
                           : " (the title's scene did not settle in time)",
            p->nFrames);
    }
    if (p->blankUnchecked > 0) {
        diag179_put(
            out, cap, &at,
            "%d start%s could not check the first screen (its picture could not be read back): "
            "the run went on\n",
            p->blankUnchecked, p->blankUnchecked == 1 ? "" : "s");
    }
    if (p->resDropped > 0) {
        diag179_put(out, cap, &at,
                    "%d step results not kept: the store of %d was full (the first kept)\n",
                    p->resDropped, ICO_D179_RES_MAX);
    }
    /* (a) */
    diag179_put(out, cap, &at, "(a) what loses the device and where:\n");
    any = 0;
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (p->state[i] == ICO_D179_LOST) {
            diag179_put(out, cap, &at, "  %s (%s; %s): %s\n", k_steps[i].id, k_steps[i].words,
                        ico_d179_group_words(k_steps[i].group), p->note[i]);
            any = 1;
        }
    }
    if (ico_d179_cmp_answer(p, line, sizeof(line))) {
        diag179_put(out, cap, &at, "  the answer: %s\n", line);
    } else {
        diag179_put(out, cap, &at, "  the index compaction: %s\n", line);
    }
    if (!any) {
        diag179_put(out, cap, &at, "  no step lost the device\n");
    }

    /* (b) */
    diag179_put(out, cap, &at, "(b) what changes the picture and why:\n");
    any = 0;
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (k_steps[i].kind != ICO_D179_K_BENCH && k_steps[i].kind != ICO_D179_K_CMP) {
            continue;
        }
        const int n = res_of(p, i, r, ICO_D179_FRAMES * 2);
        int frames = 0, cmp = 0, dif = 0;
        uint32_t most = 0;
        for (int k = 0; k < n; k++) {
            cmp += r[k]->compared;
            dif += r[k]->differing;
            frames += r[k]->differing > 0;
            most = r[k]->pixels > most ? r[k]->pixels : most;
        }
        if (dif == 0) {
            continue;
        }
        any = 1;
        if (k_steps[i].sw == ICO_D179_SW_NONE && k_steps[i].kind == ICO_D179_K_BENCH) {
            diag179_put(
                out, cap, &at,
                "  %s: the base against itself differs on %d of %d pictures (%d of %d compared, "
                "most %u pixels): those pictures do not reproduce themselves, so a step's "
                "difference there is not its own\n",
                k_steps[i].id, frames, n, dif, cmp, (unsigned)most);
        } else {
            diag179_put(out, cap, &at,
                        "  %s (%s): differs on %d of %d pictures, %d of %d compared (most %u "
                        "pixels):",
                        k_steps[i].id, k_steps[i].words, frames, n, dif, cmp, (unsigned)most);
            for (int k = 0; k < n; k++) {
                if (r[k]->differing) {
                    diag179_put(out, cap, &at, " %s %u of %u;", frame_words(p, r[k]->frame),
                                (unsigned)r[k]->differing, (unsigned)r[k]->compared);
                }
            }
            diag179_put(out, cap, &at,
                        " why: the bench's lines for it in the log (the condition, the "
                        "pass and draw, their inputs)\n");
        }
    }
    /* the start-time forms: each part's baseline picture against the
       part before's on the same kept picture */
    for (int f = 0; f < p->nFrames; f++) {
        const IcoD179Frame *fr = &p->frame[f];
        /* each part's against the nearest part before with a baseline (G4
           has none: its start alone) */
        static const int forms[4] = {ICO_D179_G2L, ICO_D179_G2, ICO_D179_G2B, ICO_D179_G3};
        int prev = ICO_D179_G1;
        for (int k = 0; k < 4; k++) {
            const int g = forms[k];
            const uint64_t a = fr->baseHash[prev], b = fr->baseHash[g];
            if (a && b && a != b) {
                diag179_put(out, cap, &at, "  %s: %s draws it otherwise than %s\n",
                            frame_words(p, f), ico_d179_group_words(g), ico_d179_group_words(prev));
                any = 1;
            }
            prev = b ? g : prev;
        }
    }
    if (!any) {
        diag179_put(out, cap, &at, "  no step changed the picture where it must not\n");
    }

    /* (c) */
    diag179_put(out, cap, &at,
                "(c) what each switch costs or saves on this phone (the picture's time "
                "against the base's, per scene; outside: beyond the base's spread, "
                "every round the same way):\n");
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if ((k_steps[i].kind != ICO_D179_K_BENCH && k_steps[i].kind != ICO_D179_K_CMP) ||
            k_steps[i].sw == ICO_D179_SW_NONE || p->state[i] != ICO_D179_DONE) {
            continue; /* a step that did not take effect has no numbers here */
        }
        const int n = res_of(p, i, r, ICO_D179_FRAMES * 2);
        if (n == 0) {
            continue;
        }
        diag179_put(out, cap, &at, "  %s (%s):", k_steps[i].id, k_steps[i].words);
        for (int k = 0; k < n; k++) {
            double spread = 0.0, effect = 0.0;
            const int gpu = ico_d179_res_by_gpu(r[k]);
            if (!ico_d179_resolved(r[k], &spread, &effect)) {
                diag179_put(
                    out, cap, &at,
                    " %s not resolved: spread %.2f ms against an effect of %+.2f ms (%s; picture "
                    "%.2f against %.2f, GPU %.2f against %.2f);",
                    frame_words(p, r[k]->frame), spread, effect,
                    gpu ? "by the GPU's time" : "by the picture's time", (double)r[k]->varMs,
                    (double)r[k]->baseMs, (double)r[k]->gpuVar, (double)r[k]->gpuBase);
                continue;
            }
            if (gpu) {
                diag179_put(
                    out, cap, &at,
                    " %s GPU %.2f against %.2f ms (%+.2f, its spread %.2f: by the GPU's time; "
                    "picture %.2f against %.2f);",
                    frame_words(p, r[k]->frame), (double)r[k]->gpuVar, (double)r[k]->gpuBase,
                    effect, spread, (double)r[k]->varMs, (double)r[k]->baseMs);
                continue;
            }
            diag179_put(out, cap, &at,
                        " %s %.2f against %.2f ms (%+.2f, rounds %+.2f to %+.2f, %s; GPU "
                        "%.2f against %.2f);",
                        frame_words(p, r[k]->frame), (double)r[k]->varMs, (double)r[k]->baseMs,
                        (double)(r[k]->varMs - r[k]->baseMs), (double)r[k]->lo, (double)r[k]->hi,
                        r[k]->outside ? "outside" : "inside", (double)r[k]->gpuVar,
                        (double)r[k]->gpuBase);
        }
        diag179_put(out, cap, &at, "\n");
    }

    {
        /* the compaction's preparation alone (its lists made, none drawn)
           has a cost of its own, in every sub-step's */
        const int cn = ico_d179_step_index("c_none");
        if (cn >= 0 && p->state[cn] == ICO_D179_DONE && res_of(p, cn, r, ICO_D179_FRAMES * 2) > 0) {
            diag179_put(
                out, cap, &at,
                "  (the compaction's preparation alone, its lists made and none drawn from, costs "
                "what c_none shows; every compaction sub-step's cost above includes it)\n");
        }
    }

    /* (d) */
    diag179_put(out, cap, &at, "(d) pacing (the first room held, each configuration 10 s):\n");
    if (p->nLive == 0) {
        diag179_put(out, cap, &at, "  not measured\n");
    }
    for (int i = 0; i < p->nLive; i++) {
        const IcoD179LiveRes *lr = &p->live[i];
        if (lr->step >= N_STEPS) {
            continue;
        }
        (void)ico_d179_live_text(lr, line, sizeof(line));
        diag179_put(out, cap, &at, "  %s (%s): %s\n", k_steps[lr->step].id,
                    ico_d179_live_words(k_steps[lr->step].sw), line);
    }

    /* (e) */
#if ICO_DIAG179_DRYLOSS
    /* the dry run's own lines (the owner's build alone) */
    diag179_put(out, cap, &at, "(dry run) the loss recovery:\n");
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (k_steps[i].sw >= ICO_D179_SW_DRY_FAKE && k_steps[i].sw <= ICO_D179_SW_DRY_KILL &&
            k_steps[i].kind == ICO_D179_K_BENCH) {
            diag179_put(out, cap, &at, "  dry run: %s: %s: %s\n", k_steps[i].id,
                        ico_d179_state_word(p->state[i]), p->note[i]);
        }
    }
#endif
    diag179_put(out, cap, &at, "(e) the vertex against the pixel cost:\n");
    any = 0;
    for (int i = 0; i < p->nLive; i++) {
        const IcoD179LiveRes *a = &p->live[i];
        if (a->step >= N_STEPS || k_steps[a->step].sw != ICO_D179_LIVE_RES) {
            continue;
        }
        for (int k = 0; k < p->nLive; k++) {
            const IcoD179LiveRes *b = &p->live[k];
            if (b->step < N_STEPS && k_steps[b->step].sw == ICO_D179_LIVE_ORIG_ONE &&
                (strstr(k_steps[b->step].id, "_b") != NULL) ==
                    (strstr(k_steps[a->step].id, "_b") != NULL)) {
                diag179_put(out, cap, &at,
                            "  the resolution step (%s): GPU %.1f ms a picture against %.1f, %.1f "
                            "pictures a second against %.1f (the same room, the same order)\n",
                            a->extra[0] ? a->extra : "the other size", (double)a->gpuMed,
                            (double)b->gpuMed, (double)a->rate, (double)b->rate);
                any = 1;
            }
        }
    }
    for (int f = 0; f < p->nFrames; f++) {
        const IcoD179Frame *fr = &p->frame[f];
        /* the pre-pass's own part (stage 1, every speed-up off), else the
           speed-ups' part's baseline */
        const int g = fr->baseMs[ICO_D179_G2L] > 0.0f ? ICO_D179_G2L : ICO_D179_G2;
        if (fr->baseMs[ICO_D179_G1] > 0.0f && fr->baseMs[g] > 0.0f) {
            diag179_put(out, cap, &at,
                        "  %s: %.2f ms a picture with the vertex pre-pass, %.2f without (different "
                        "starts%s)\n",
                        frame_words(p, f), (double)fr->baseMs[g], (double)fr->baseMs[ICO_D179_G1],
                        g == ICO_D179_G2L ? ", stage 1" : "");
            any = 1;
        }
    }
    if (!any) {
        diag179_put(out, cap, &at, "  not measured\n");
    }

    /* the rest */
    diag179_put(out, cap, &at, "not run:\n");
    any = 0;
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (p->state[i] == ICO_D179_DONE || p->state[i] == ICO_D179_LOST) {
            continue;
        }
        diag179_put(out, cap, &at, "  %s: %s%s%s\n", k_steps[i].id,
                    ico_d179_state_word(p->state[i]), p->note[i][0] ? ": " : "", p->note[i]);
        any = 1;
    }
    if (!any) {
        diag179_put(out, cap, &at, "  none\n");
    }
    diag179_put(out, cap, &at,
                "not in the steps: the vertex stores (not offered on this graphics chip); "
                "MSAA (a setting that makes the pictures' targets anew, not switched)\n");
    return at;
}
