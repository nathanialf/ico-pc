/* rd_aura_lean.c: the aura's paste drawn whole by fx_straight_aura_ps's
 * statements in exact floats (rd_aura_lean.h says what, why and how exact;
 * port/shaders/post_lean.hlsl POST_LEAN=3).
 *
 *   rd__aura_lean_pick      rd_fx_straight.c: the inside's pipeline swapped
 *   rd__aura_lean_selftest  fx_straight_aura_ps's self-test with this entry
 *                           inside (rd__fx_straight_check_inside)
 *
 * The module is made by the self-test (nothing of it exists on the device
 * before it) into g_rd.fs[RD_FS_AURA_LEAN], a slot past the name table's
 * count (rd_internal.h RD_FS_SLOTS). */
#include "rd_aura_lean.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fx_straight.h"  /* rd__fx_straight_check_inside, RD_FXS_AURA */
#include "rd_start_checks.h" /* rd__checks_quiet: another unit's check replaying */
#include "shaders_gen.h"     /* ico_find_shader */

static const char *const kWhy[RD_ALN_WHY_COUNT] = {
    [RD_ALN_WHY_NONE] = "its inside drawn by fx_aura_lean_ps",
    [RD_ALN_WHY_OFF] = "off (ICO_RD_AURA_LEAN=0, the bench's variant or the loss ladder)",
    [RD_ALN_WHY_TEST] = "its self-test has not passed",
    [RD_ALN_WHY_PIPE] = "its pipeline not made",
};

const char *rd__aura_lean_why_text(int why)
{
    return why >= 0 && why < RD_ALN_WHY_COUNT ? kWhy[why] : "?";
}

const char *rd__aura_lean_fs_name(int fs)
{
    return fs == RD_FS_AURA_LEAN ? RD_AURA_LEAN_NAME : NULL;
}

static struct {
    int env;
    long lost;
    int test; /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[200];
    uint64_t taken, seen, inTexels;
    int lastWhy;
    bool said[RD_ALN_WHY_COUNT], firstSaid;
    char stateSaid[400];
} s_al = {.env = -1};

static struct {
    uint64_t taken, seen, inTexels, why[RD_ALN_WHY_COUNT];
} s_blk;

static int s_force = -1; /* the bench's, kept apart (init clears s_al) */
static bool s_row;       /* the bench's row pair: the insides counted */

int rd__aura_lean_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_AURA_LEAN"); /* the tests only: no config key */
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
    if (s_al.lost > 0) {
        return false;
    }
    if (s_force >= 0) {
        return s_force == 1;
    }
    return s_al.env >= 1 || (s_al.env < 0 && RD_AURA_LEAN_DEFAULT);
}

static void stateNote(void);

void rd__aura_lean_force(int v, bool row)
{
    s_force = v < 0 ? -1 : (v ? 1 : 0);
    s_row = v >= 0 && row;
    stateNote();
}

bool rd__aura_lean_on(void)
{
    return g_rd.fs[RD_FS_AURA_LEAN].id && wanted() && s_al.test == 1;
}

int rd__aura_lean_test_state(const char **words)
{
    if (words) {
        *words = s_al.words[0] ? s_al.words : "not run";
    }
    return s_al.test;
}

/* --------------------------------------------------------- the inside's pick */

static RdPipeKeyInt twin(const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    t.fs = (uint8_t)RD_FS_AURA_LEAN;
    return t;
}

uint32_t rd__aura_lean_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!rd__aura_lean_on()) {
        return n;
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        if (out[i].fs == RD_FS_FX_STRAIGHT_AURA) {
            const RdPipeKeyInt t = twin(&out[i]);
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

bool rd__aura_lean_pick(uint64_t insideTexels, RdPipeKeyInt *kb, RhiPipeline *pb)
{
    if (!kb || !pb || kb->fs != RD_FS_FX_STRAIGHT_AURA) {
        return false;
    }
    /* another unit's start-up check replaying: its draws are not play's */
    const bool quiet = rd__checks_quiet(RD_CHECK_FX_STRAIGHT);
    if (!quiet) {
        s_al.seen++;
        blkAdd(&s_blk.seen, 1);
    }
    int why = RD_ALN_WHY_NONE;
    if (!wanted()) {
        why = RD_ALN_WHY_OFF;
    } else if (!g_rd.fs[RD_FS_AURA_LEAN].id || s_al.test != 1) {
        why = RD_ALN_WHY_TEST;
    }
    RdPipeKeyInt kl;
    RhiPipeline pl = {0};
    if (why == RD_ALN_WHY_NONE) {
        kl = twin(kb);
        pl = rd__get_pipeline(&kl);
        why = pl.id ? RD_ALN_WHY_NONE : RD_ALN_WHY_PIPE;
    }
    if (why != RD_ALN_WHY_NONE) {
        if (quiet) {
            return false;
        }
        if (s_row && s_force == 0) {
            g_rdPerf.rowReplaced++; /* the bench's row: the inside by fx_straight_aura_ps */
        }
        s_al.lastWhy = why;
        blkAdd(&s_blk.why[why], 1);
        if (why != RD_ALN_WHY_OFF && !s_al.said[why]) {
            s_al.said[why] = true;
            rd__log("aura lean: the aura's paste's inside kept by fx_straight_aura_ps: %s (frame "
                    "%u; reported once for this reason)",
                    kWhy[why], g_rd.replayCounter);
        }
        return false;
    }
    *kb = kl;
    *pb = pl;
    if (quiet) {
        return true;
    }
    if (s_row && s_force == 1) {
        g_rdPerf.rowReplaced++; /* the bench's row: the inside by fx_aura_lean_ps */
    }
    s_al.taken++;
    s_al.inTexels += insideTexels;
    blkAdd(&s_blk.taken, 1);
    blkAdd(&s_blk.inTexels, insideTexels);
    if (!s_al.firstSaid) {
        s_al.firstSaid = true;
        rd__log("aura lean: the aura's paste's inside drawn by fx_aura_lean_ps in place of "
                "fx_straight_aura_ps (%llu texels), frame %u (reported once)",
                (unsigned long long)insideTexels, g_rd.replayCounter);
    }
    return true;
}

/* ------------------------------------------------------------ state, lines */

static void stateNote(void)
{
    const char *how = s_al.lost > 0          ? "the loss ladder: off for this start"
                      : s_force == 0         ? "the bench's variant: off"
                      : s_force == 1         ? "the bench's variant: on"
                      : s_al.env == 0        ? "ICO_RD_AURA_LEAN=0"
                      : s_al.env == 1        ? "ICO_RD_AURA_LEAN=1"
                      : s_al.env == 2        ? "ICO_RD_AURA_LEAN=sabotage"
                      : RD_AURA_LEAN_DEFAULT ? "the build's default, on in a release"
                                             : "RD_AURA_LEAN_DEFAULT 0";
    const char *state = !wanted()            ? "off"
                        : rd__aura_lean_on() ? "on"
                        : s_al.test == 2     ? "off, its self-test refused"
                        : !g_rd.hasDevice    ? "off, no device"
                                             : "held until its self-test passes";
    char line[sizeof(s_al.stateSaid)];
    snprintf(line, sizeof(line), "%s (%s; self-test %s)", state, how,
             s_al.words[0] ? s_al.words : "not run yet");
    if (strcmp(line, s_al.stateSaid) != 0) {
        snprintf(s_al.stateSaid, sizeof(s_al.stateSaid), "%s", line);
        rd__log("aura lean: the aura's paste drawn whole with fx_straight_aura_ps's inside by "
                "fx_aura_lean_ps (the GS bilinear, MODULATE, the As blend, PABE and FBA in "
                "exact floats): %s",
                line);
    }
}

void rd__aura_lean_init(void)
{
    rd__aura_lean_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_al, 0, sizeof(s_al));
    memset(&s_blk, 0, sizeof(s_blk));
    s_al.env = rd__aura_lean_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_al.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_al.lost = s_al.lost > 0 ? s_al.lost : 0;
    /* nothing made here: the module is made by the self-test */
    stateNote();
}

void rd__aura_lean_shutdown(void)
{
    if (g_rd.fs[RD_FS_AURA_LEAN].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_AURA_LEAN]);
    }
    g_rd.fs[RD_FS_AURA_LEAN] = (RhiShader){0};
}

void rd__aura_lean_text(char *out, size_t size)
{
    snprintf(out, size, "aura lean %s (self-test %s): %llu of %llu lean, %llu texels by %s%s%s",
             rd__aura_lean_on() ? "on" : "off", s_al.words[0] ? s_al.words : "not run",
             (unsigned long long)s_al.taken, (unsigned long long)s_al.seen,
             (unsigned long long)s_al.inTexels, RD_AURA_LEAN_NAME,
             s_al.taken < s_al.seen ? "; last kept: " : "",
             s_al.taken < s_al.seen ? kWhy[s_al.lastWhy] : "");
}

void rd__aura_lean_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    const uint64_t inT = __atomic_exchange_n(&s_blk.inTexels, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_ALN_WHY_COUNT];
    for (int i = 0; i < RD_ALN_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[300] = "";
    size_t wa = 0;
    for (int i = 1; i < RD_ALN_WHY_COUNT; i++) {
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
    fprintf(stderr,
            "window: aura lean: %llu of %llu of the aura's paste's insides by fx_aura_lean_ps "
            "(%llu texels), %llu kept by fx_straight_aura_ps%s%s\n",
            (unsigned long long)taken, (unsigned long long)seen, (unsigned long long)inT,
            (unsigned long long)(seen > taken ? seen - taken : 0u), why, wa ? ")" : "");
}

/* ------------------------------------------------------------ the self-test */

bool rd__aura_lean_selftest(void)
{
    s_al.test = 0;
    s_al.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || s_al.lost > 0 || !wanted()) {
        stateNote();
        return true; /* not asked here: nothing made, nothing to check */
    }
    s_al.test = 2;
    if (!g_rd.fs[RD_FS_AURA_LEAN].id && ico_find_shader(RD_AURA_LEAN_NAME)) {
        g_rd.fs[RD_FS_AURA_LEAN] = rd__make_shader(RD_AURA_LEAN_NAME);
    }
    if (!g_rd.fs[RD_FS_AURA_LEAN].id) {
        snprintf(s_al.words, sizeof(s_al.words), "not run: no %s module in the shader table",
                 RD_AURA_LEAN_NAME);
    } else if (rd__fx_straight_check_inside(RD_FXS_AURA, RD_FS_AURA_LEAN, s_al.env == 2, s_al.words,
                                            sizeof(s_al.words))) {
        s_al.test = 1;
    }
    rd__log("aura lean: self-test of %s inside fx_straight_aura_ps's split against fx_blend_ps "
            "whole: %s",
            RD_AURA_LEAN_NAME, s_al.words);
    stateNote();
    return s_al.test != 2;
}
