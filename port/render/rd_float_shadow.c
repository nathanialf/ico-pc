/* rd_float_shadow.c: per-pixel arithmetic in exact float (rd_float_shadow.h says
 * what, why and how exact; port/shaders/sprite_straight.hlsl SS_FLOAT,
 * port/shaders/fog_float.hlsl).
 *
 *   rd__float_shadow_turn  rd_sprite_straight.c / rd_fog_straight.c: the bind's
 *                       slot turned to the twin's
 *   the self-tests      the straight-line entries' own (their units), the
 *                       twin in the straight entry's arm; their verdicts
 *                       land here (rd__float_shadow_test_set)
 *
 * The modules are made by those self-tests (nothing of them exists on the
 * device before) into g_rd.fs[RD_FS_FSH_*], slots past the name table's
 * count (rd_internal.h RD_FS_SLOTS). */
#include "rd_float_shadow.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_nodiscard.h" /* RD_NODUAL_ON */
#include "shaders_gen.h"  /* ico_find_shader */

typedef struct FshEntry {
    const char *name, *replaced, *what, *env;
    int slot, from;
} FshEntry;

static const FshEntry kE[RD_FSH_COUNT] = {
    [RD_FSH_COMP] = {"sprite_float_date_gt_ps", "sprite_straight_date_gt_ps",
                     "the shadow composites", "ICO_RD_FLOAT_SHADOW", RD_FS_FSH_COMP,
                     RD_FS_SSTR_DATE_GT},
    [RD_FSH_FOG] = {"fog_float_ps", "fog_straight_ps", "the fog", "ICO_RD_FLOAT_FOG", RD_FS_FSH_FOG,
                    RD_FS_FOG_STRAIGHT},
};

static struct {
    int env[RD_FSH_COUNT];
    long lost;
    int test[RD_FSH_COUNT];
    char words[RD_FSH_COUNT][200];
    uint64_t taken[RD_FSH_COUNT], kept[RD_FSH_COUNT];
    bool firstSaid[RD_FSH_COUNT], keptSaid[RD_FSH_COUNT];
    bool testing;
    char stateSaid[300];
} s_fp = {.env = {-1, -1}};

static struct {
    uint64_t taken[RD_FSH_COUNT], kept[RD_FSH_COUNT];
} s_blk;

static int s_force[RD_FSH_COUNT] = {-1, -1}; /* the bench's, kept apart (init clears s_fp) */
static bool s_row[RD_FSH_COUNT];

int rd__float_shadow_env(int which, const char *env)
{
    if (which < 0 || which >= RD_FSH_COUNT) {
        return -1;
    }
    const char *e = env ? env : getenv(kE[which].env); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

const char *rd__float_shadow_entry_name(int e)
{
    return e >= 0 && e < RD_FSH_COUNT ? kE[e].name : NULL;
}

int rd__float_shadow_slot(int e)
{
    return e >= 0 && e < RD_FSH_COUNT ? kE[e].slot : -1;
}

const char *rd__float_shadow_replaced_name(int e)
{
    return e >= 0 && e < RD_FSH_COUNT ? kE[e].replaced : NULL;
}

const char *rd__float_shadow_fs_name(int fs)
{
    for (int e = 0; e < RD_FSH_COUNT; e++) {
        if (fs == kE[e].slot) {
            return kE[e].name;
        }
    }
    return NULL;
}

static bool wanted(int e)
{
    if (s_fp.lost > 0) {
        return false;
    }
    if (s_force[e] >= 0) {
        return s_force[e] == 1;
    }
    return s_fp.env[e] >= 1 || (s_fp.env[e] < 0 && RD_FLOAT_SHADOW_DEFAULT);
}

static void stateNote(void);

void rd__float_shadow_force(int e, int v, bool row)
{
    if (e < 0 || e >= RD_FSH_COUNT) {
        return;
    }
    s_force[e] = v < 0 ? -1 : (v ? 1 : 0);
    s_row[e] = v >= 0 && row;
    stateNote();
}

bool rd__float_shadow_on(int e)
{
    return e >= 0 && e < RD_FSH_COUNT && g_rd.fs[kE[e].slot].id && wanted(e) && s_fp.test[e] == 1;
}

bool rd__float_shadow_sabotage(int e)
{
    return e >= 0 && e < RD_FSH_COUNT && s_fp.env[e] == 2;
}

int rd__float_shadow_test_state(int e, const char **words)
{
    if (e < 0 || e >= RD_FSH_COUNT) {
        return 0;
    }
    if (words) {
        *words = s_fp.words[e][0] ? s_fp.words[e] : "not run";
    }
    return s_fp.test[e];
}

void rd__float_shadow_test_set(int e, int state, const char *words)
{
    if (e < 0 || e >= RD_FSH_COUNT) {
        return;
    }
    s_fp.test[e] = state;
    snprintf(s_fp.words[e], sizeof(s_fp.words[e]), "%s", words ? words : "");
    rd__log("float shadow: self-test of %s against %s: %s", kE[e].name, kE[e].replaced,
            s_fp.words[e][0] ? s_fp.words[e] : "not run");
    stateNote();
}

bool rd__float_shadow_make(int e, char *missing, size_t size)
{
    if (e < 0 || e >= RD_FSH_COUNT) {
        return false;
    }
    /* asked off (the switch, the loss ladder): not made, not checked */
    if (s_fp.lost > 0 || s_fp.env[e] == 0) {
        snprintf(missing, size, "off");
        return false;
    }
    RhiShader *slot = &g_rd.fs[kE[e].slot];
    if (!slot->id && ico_find_shader(kE[e].name)) {
        *slot = rd__make_shader(kE[e].name);
    }
    if (!slot->id) {
        snprintf(missing, size, "no %s module in the shader table", kE[e].name);
        return false;
    }
    return true;
}

void rd__float_shadow_testing(bool on)
{
    s_fp.testing = on;
}

/* ------------------------------------------------------------- the turn */

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

bool rd__float_shadow_turn(int e, RdPipeKeyInt *k, uint32_t n)
{
    if (e < 0 || e >= RD_FSH_COUNT || !k || k->fs != kE[e].from ||
        (k->gs.nodual & (uint32_t)RD_NODUAL_ON) != 0u) {
        return false;
    }
    const bool play = !s_fp.testing;
    /* a self-test's arm takes the twin before its verdict */
    if (!g_rd.fs[kE[e].slot].id || (play && (!wanted(e) || s_fp.test[e] != 1))) {
        if (play) {
            s_fp.kept[e] += n;
            blkAdd(&s_blk.kept[e], n);
            if (s_row[e] && s_force[e] == 0) {
                g_rdPerf.rowReplaced += n; /* the bench's off row: kept by today's entry */
            }
            if (wanted(e) && !s_fp.keptSaid[e]) {
                s_fp.keptSaid[e] = true;
                rd__log("float shadow: %s kept by %s: %s (frame %u; reported once)", kE[e].what,
                        kE[e].replaced,
                        s_fp.test[e] == 1 ? "its module not made" : "its self-test has not passed",
                        g_rd.replayCounter);
            }
        }
        return false;
    }
    k->fs = (uint8_t)kE[e].slot;
    if (play) {
        s_fp.taken[e] += n;
        blkAdd(&s_blk.taken[e], n);
        if (s_row[e] && s_force[e] == 1) {
            g_rdPerf.rowReplaced += n; /* the bench's on row: drawn by the twin */
        }
        if (!s_fp.firstSaid[e]) {
            s_fp.firstSaid[e] = true;
            rd__log("float shadow: %s drawn by %s in place of %s, frame %u (reported once)",
                    kE[e].what, kE[e].name, kE[e].replaced, g_rd.replayCounter);
        }
    }
    return true;
}

uint32_t rd__float_shadow_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        for (int e = 0; e < RD_FSH_COUNT; e++) {
            if (out[i].fs == kE[e].from && rd__float_shadow_on(e) &&
                (out[i].gs.nodual & (uint32_t)RD_NODUAL_ON) == 0u) {
                RdPipeKeyInt t = out[i];
                t.fs = (uint8_t)kE[e].slot;
                n = rd__add_pipe_key(out, max, n, &t);
            }
        }
    }
    return n;
}

/* ------------------------------------------------------------ state, lines */

static const char *howOf(int e)
{
    static const char *const kHow[RD_FSH_COUNT][3] = {
        {"ICO_RD_FLOAT_SHADOW=0", "ICO_RD_FLOAT_SHADOW=1", "ICO_RD_FLOAT_SHADOW=sabotage"},
        {"ICO_RD_FLOAT_FOG=0", "ICO_RD_FLOAT_FOG=1", "ICO_RD_FLOAT_FOG=sabotage"},
    };
    return s_fp.lost > 0      ? "the loss ladder: off for this start"
           : s_fp.env[e] >= 0 ? kHow[e][s_fp.env[e]]
           : s_force[e] == 1  ? "the bench: on"
           : s_force[e] == 0  ? "the bench: off"
                              : "the default";
}

static void stateNote(void)
{
    char line[sizeof(s_fp.stateSaid)];
    snprintf(line, sizeof(line), "%s %s (%s), %s %s (%s)", kE[0].name,
             rd__float_shadow_on(0) ? "on" : "off", howOf(0), kE[1].name,
             rd__float_shadow_on(1) ? "on" : "off", howOf(1));
    if (strcmp(line, s_fp.stateSaid) != 0) {
        snprintf(s_fp.stateSaid, sizeof(s_fp.stateSaid), "%s", line);
        rd__log("float shadow: %s", line);
    }
}

void rd__float_shadow_init(void)
{
    rd__float_shadow_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_fp, 0, sizeof(s_fp));
    memset(&s_blk, 0, sizeof(s_blk));
    for (int e = 0; e < RD_FSH_COUNT; e++) {
        s_fp.env[e] = rd__float_shadow_env(e, NULL);
    }
    const char *row = getenv("ICO_LOSS_ROW");
    s_fp.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_fp.lost = s_fp.lost > 0 ? s_fp.lost : 0;
    for (int e = 0; e < RD_FSH_COUNT; e++) {
        s_force[e] = -1;
        s_row[e] = false;
    }
    /* nothing made here: the modules are made by the self-tests */
    stateNote();
}

void rd__float_shadow_shutdown(void)
{
    for (int e = 0; e < RD_FSH_COUNT; e++) {
        if (g_rd.fs[kE[e].slot].id && g_rd.hasDevice) {
            rhi_destroy_shader(g_rd.fs[kE[e].slot]);
        }
        g_rd.fs[kE[e].slot] = (RhiShader){0};
    }
}

void rd__float_shadow_counts(int e, uint64_t *taken, uint64_t *kept)
{
    if (e < 0 || e >= RD_FSH_COUNT) {
        return;
    }
    if (taken) {
        *taken = s_fp.taken[e];
    }
    if (kept) {
        *kept = s_fp.kept[e];
    }
}

void rd__float_shadow_text(char *out, size_t size)
{
    const char *w0 = NULL, *w1 = NULL;
    (void)rd__float_shadow_test_state(0, &w0);
    (void)rd__float_shadow_test_state(1, &w1);
    snprintf(
        out, size,
        "float shadow: %s %llu draws taken, %llu kept (self-test %s); %s %llu taken, %llu kept "
        "(self-test %s)",
        kE[0].name, (unsigned long long)s_fp.taken[0], (unsigned long long)s_fp.kept[0], w0,
        kE[1].name, (unsigned long long)s_fp.taken[1], (unsigned long long)s_fp.kept[1], w1);
}

/* the 10 s window's line (rd_replay.c's window lines): the block's counts */
void rd__float_shadow_line(void)
{
    uint64_t t[RD_FSH_COUNT], k[RD_FSH_COUNT], any = 0;
    for (int e = 0; e < RD_FSH_COUNT; e++) {
        t[e] = __atomic_exchange_n(&s_blk.taken[e], 0, __ATOMIC_RELAXED);
        k[e] = __atomic_exchange_n(&s_blk.kept[e], 0, __ATOMIC_RELAXED);
        any |= t[e] | k[e];
    }
    if (!any) {
        return;
    }
    fprintf(stderr, "window: float shadow: %llu by %s, %llu kept; %llu by %s, %llu kept\n",
            (unsigned long long)t[0], kE[0].name, (unsigned long long)k[0],
            (unsigned long long)t[1], kE[1].name, (unsigned long long)k[1]);
}
