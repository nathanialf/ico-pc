/* rd_count_straight.c: the shadow count in one draw by a fixed window of
 * stencil gathers (rd_count_straight.h says what, why and why exact). */
#include "rd_count_straight.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_check_kept.h"
#include "rd_replay.h"    /* rd__shadow_reduce_cb: the count's DrawCB */
#include "rd_state.h"     /* RD_TEST_Z_ALWAYS: the band frame's test */
#include "rd_volume_fs.h" /* the shadow count's band frame and its replay */
#include "shaders_gen.h"

static const char *const kWhy[RD_CST_WHY_COUNT] = {
    "by the window",           "off",
    "a scale no window holds", "the stencil read by loads, or not in the view's red channel",
    "its pipeline missing",
};

const char *rd__count_straight_why_text(int why)
{
    return why >= 0 && why < RD_CST_WHY_COUNT ? kWhy[why] : "?";
}

/* the windows' entries, by n - RD_CST_MIN */
static const struct {
    const char *name;
    RdFsId fs;
} kEntry[RD_CST_ENTRIES] = {
    {"shadow_count_straight3_ps", RD_FS_SCS3},
    {"shadow_count_straight4_ps", RD_FS_SCS4},
    {"shadow_count_straight5_ps", RD_FS_SCS5},
    {"shadow_count_straight6_ps", RD_FS_SCS6},
};

static struct {
    int env;     /* -2 not read */
    int asked;   /* -1 not read */
    int force;   /* -1 none */
    int test;    /* -1 not run, 0 failed or not run with a reason, 1 passed */
    int testArm; /* the self-test's: -1 none, 0 shadow_count_ps, 1 the window */
    char words[240];
    uint64_t taken[RD_CST_ENTRIES], kept, why[RD_CST_WHY_COUNT];
    bool said[RD_CST_WHY_COUNT], saidTaken[RD_CST_ENTRIES];
} s_cst = {.env = -2, .asked = -1, .force = -1, .test = -1, .testArm = -1};

/* the 10 s line's sums (the window's thread takes them) */
static struct {
    uint64_t taken[RD_CST_ENTRIES], kept, why[RD_CST_WHY_COUNT];
} s_blk;

/* ----------------------------------------------------------------- pure */

int rd__count_straight_window(float fx, float fy)
{
    /* a box of f texels from any start touches at most floor(f) + 2 */
    if (!(fx > 0.0f) || !(fy > 0.0f) || !(fx < 64.0f) || !(fy < 64.0f)) {
        return 0;
    }
    const float f = fx > fy ? fx : fy;
    const int n = (int)floorf(f) + 2;
    return n < RD_CST_MIN ? RD_CST_MIN : n > RD_CST_MAX ? 0 : n;
}

int rd__count_straight_why(const IcoDrawCB *cb, int *n)
{
    if (!cb) {
        return RD_CST_WHY_SCALE;
    }
    if (cb->mode[0] != 0u || cb->mode[1] != 0u) {
        return RD_CST_WHY_FORM; /* the view's green channel, or the loads */
    }
    const int w = rd__count_straight_window(cb->param[0], cb->param[1]);
    if (w == 0) {
        return RD_CST_WHY_SCALE;
    }
    if (n) {
        *n = w;
    }
    return RD_CST_WHY_NONE;
}

/* -------------------------------------------------------------- the switch */

int rd__count_straight_env(void)
{
    if (s_cst.env == -2) {
        const char *e = getenv("ICO_RD_COUNT_STRAIGHT"); /* the tests' word: no config key */
        s_cst.env = e == NULL || e[0] == '\0'                      ? -1
                    : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                    : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                    : strcmp(e, "sabotage") == 0                   ? 2
                                                                   : -1;
        if (e != NULL && e[0] != '\0' && s_cst.env < 0) {
            rd__log("count straight: ICO_RD_COUNT_STRAIGHT=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_cst.env;
}

bool rd__count_straight_asked(void)
{
    if (s_cst.asked < 0) {
        const int e = rd__count_straight_env();
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_cst.asked = (e >= 1 || (e < 0 && RD_COUNT_STRAIGHT_DEFAULT)) && !lost ? 1 : 0;
        rd__log("count straight: %s (%s): the shadow count at its GS size by a fixed window of "
                "stencil gathers (shadow_count_straight3_ps to _6_ps: no loop, no branch, the "
                "gathers at constant offsets) in place of shadow_count_ps's loops, held to the "
                "same bytes",
                s_cst.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0                      ? "ICO_RD_COUNT_STRAIGHT=0"
                : e == 1                    ? "ICO_RD_COUNT_STRAIGHT=1"
                : e == 2                    ? "ICO_RD_COUNT_STRAIGHT=sabotage"
                : lost                      ? "the loss ladder: a start after a lost one"
                : RD_COUNT_STRAIGHT_DEFAULT ? "the build's default, on in a release"
                                            : "the build's default");
    }
    return s_cst.asked != 0;
}

bool rd__count_straight_on(void)
{
    if (s_cst.testArm >= 0) {
        return s_cst.testArm == 1; /* the self-test's own arms */
    }
    if (s_cst.force >= 0) {
        return s_cst.force == 1 && s_cst.test == 1;
    }
    return rd__count_straight_asked() && s_cst.test == 1;
}

void rd__count_straight_force(int v)
{
    s_cst.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__count_straight_test_state(const char **words)
{
    if (words) {
        *words = s_cst.words[0] ? s_cst.words : "not run";
    }
    return s_cst.test;
}

const char *rd__count_straight_fs_name(uint32_t fs)
{
    for (int i = 0; i < RD_CST_ENTRIES; i++) {
        if ((uint32_t)kEntry[i].fs == fs) {
            return kEntry[i].name;
        }
    }
    return NULL;
}

static void modulesFree(void)
{
    for (int i = 0; i < RD_CST_ENTRIES; i++) {
        if (g_rd.hasDevice && g_rd.fs[kEntry[i].fs].id) {
            rhi_destroy_shader(g_rd.fs[kEntry[i].fs]);
        }
        g_rd.fs[kEntry[i].fs] = (RhiShader){0};
    }
}

/* made in the self-test alone (nothing before its turn): the window the
   device's own count takes, n */
static bool moduleMake(int n)
{
    const int i = n - RD_CST_MIN;
    if (i < 0 || i >= RD_CST_ENTRIES || !ico_find_shader(kEntry[i].name)) {
        return false;
    }
    if (!g_rd.fs[kEntry[i].fs].id) {
        g_rd.fs[kEntry[i].fs] = rd__make_shader(kEntry[i].name);
    }
    return g_rd.fs[kEntry[i].fs].id != 0;
}

void rd__count_straight_init(void)
{
    modulesFree();
    s_cst.test = -1;
    s_cst.testArm = -1;
    s_cst.words[0] = '\0';
    memset(s_cst.taken, 0, sizeof(s_cst.taken));
    s_cst.kept = 0;
    memset(s_cst.why, 0, sizeof(s_cst.why));
    memset(s_cst.said, 0, sizeof(s_cst.said));
    memset(s_cst.saidTaken, 0, sizeof(s_cst.saidTaken));
    memset(&s_blk, 0, sizeof(s_blk));
}

void rd__count_straight_shutdown(void)
{
    modulesFree();
}

static RdPipeKeyInt windowKey(int n)
{
    return rd__post_key(RD_VS_BLIT, kEntry[n - RD_CST_MIN].fs, RHI_FMT_RGBA8_UNORM);
}

static void kept(int why)
{
    s_cst.kept++;
    s_cst.why[why]++;
    __atomic_fetch_add(&s_blk.kept, 1u, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_blk.why[why], 1u, __ATOMIC_RELAXED);
    if (why != RD_CST_WHY_OFF && !s_cst.said[why]) {
        s_cst.said[why] = true;
        rd__log("count straight: the shadow count kept shadow_count_ps: %s, frame %u (reported "
                "once for this reason)",
                kWhy[why], g_rd.replayCounter);
    }
}

void rd__count_straight_pick(IcoDrawCB *cb, RdPipeKeyInt *key, RhiPipeline *pipe)
{
    if (!cb || !key || !pipe ||
        (key->fs != RD_FS_SHADOW_COUNT && key->fs != RD_FS_SHADOW_COUNT_LOAD)) {
        return;
    }
    if (!rd__count_straight_on()) {
        kept(RD_CST_WHY_OFF);
        return;
    }
    if (s_cst.testArm == 1 && rd__count_straight_env() == 2) {
        /* the sabotage: the window arm's box a sixteenth taller, so the
           self-test must see the count change */
        cb->param[1] *= 1.0625f;
    }
    int n = 0;
    const int why = rd__count_straight_why(cb, &n);
    if (why != RD_CST_WHY_NONE) {
        kept(why);
        return;
    }
    const int i = n - RD_CST_MIN;
    const RdPipeKeyInt k = windowKey(n);
    if (rd__pipeline_gathering()) {
        return; /* a gathering replay names the reference's key */
    }
    const RhiPipeline p = g_rd.fs[kEntry[i].fs].id ? rd__get_pipeline_held(&k) : (RhiPipeline){0};
    if (!p.id) {
        kept(RD_CST_WHY_PIPE);
        return;
    }
    *key = k;
    *pipe = p;
    s_cst.taken[i]++;
    __atomic_fetch_add(&s_blk.taken[i], 1u, __ATOMIC_RELAXED);
    if (!s_cst.saidTaken[i] && s_cst.testArm < 0) {
        s_cst.saidTaken[i] = true;
        rd__log("count straight: the shadow count by %s (%.3f x %.3f stencil texels a GS pixel, "
                "%d x %d texels a window), frame %u (reported once)",
                kEntry[i].name, (double)cb->param[0], (double)cb->param[1], n, n,
                g_rd.replayCounter);
    }
}

void rd__count_straight_line(void)
{
    uint64_t t[RD_CST_ENTRIES], w[RD_CST_WHY_COUNT], all = 0;
    for (int i = 0; i < RD_CST_ENTRIES; i++) {
        t[i] = __atomic_exchange_n(&s_blk.taken[i], 0, __ATOMIC_RELAXED);
        all += t[i];
    }
    const uint64_t k = __atomic_exchange_n(&s_blk.kept, 0, __ATOMIC_RELAXED);
    for (int i = 0; i < RD_CST_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (all == 0 && k == w[RD_CST_WHY_OFF]) {
        return;
    }
    fprintf(stderr,
            "window: count straight: %llu of %llu shadow counts by a fixed window (%llu by "
            "shadow_count_straight3_ps, %llu by _4_ps, %llu by _5_ps, %llu by _6_ps), %llu by "
            "shadow_count_ps (%llu off, %llu scale, %llu form, %llu pipeline)\n",
            (unsigned long long)all, (unsigned long long)(all + k), (unsigned long long)t[0],
            (unsigned long long)t[1], (unsigned long long)t[2], (unsigned long long)t[3],
            (unsigned long long)k, (unsigned long long)w[RD_CST_WHY_OFF],
            (unsigned long long)w[RD_CST_WHY_SCALE], (unsigned long long)w[RD_CST_WHY_FORM],
            (unsigned long long)w[RD_CST_WHY_PIPE]);
}

void rd__count_straight_text(char *out, size_t size)
{
    const char *words = NULL;
    (void)rd__count_straight_test_state(&words);
    uint64_t all = 0;
    for (int i = 0; i < RD_CST_ENTRIES; i++) {
        all += s_cst.taken[i];
    }
    snprintf(out, size,
             "count straight %s (self-test %s): %llu shadow counts by a fixed window (%llu by "
             "shadow_count_straight5_ps), %llu by shadow_count_ps (%llu scale, %llu form)",
             rd__count_straight_on() ? "on" : "off", words, (unsigned long long)all,
             (unsigned long long)s_cst.taken[5 - RD_CST_MIN], (unsigned long long)s_cst.kept,
             (unsigned long long)s_cst.why[RD_CST_WHY_SCALE],
             (unsigned long long)s_cst.why[RD_CST_WHY_FORM]);
}

void rd__count_straight_counts(uint64_t *taken, uint64_t *keptOut)
{
    if (taken) {
        uint64_t all = 0;
        for (int i = 0; i < RD_CST_ENTRIES; i++) {
            all += s_cst.taken[i];
        }
        *taken = all;
    }
    if (keptOut) {
        *keptOut = s_cst.kept;
    }
}

/* ------------------------------------------------------------ the self-test
 * The shadow count's own band frame (rd_shadow_selftest.c: every stencil
 * value 0..63 in bands whose edges fall seven sixteenths past a GS pixel's,
 * so the boxes mix them) on SCENE at its size and scale, replayed three
 * times: arm 0 by shadow_count_ps (its gathers), arm 1 by the window the
 * count's scale takes, arm 2 by shadow_count_ps again; the count at its GS
 * size read back each time and compared texel for texel: arm 0 against arm
 * 2 (the reference steady), arm 1 against arm 0.  The window's own taken
 * count must be the replay's one count.  Sabotage (ICO_RD_COUNT_STRAIGHT=
 * sabotage): arm 1's box rows a sixteenth taller. */

static bool cstFail(const char *words)
{
    s_cst.test = 0;
    snprintf(s_cst.words, sizeof(s_cst.words), "%s", words);
    /* a check that could not run here runs again at a SCENE of a new size
       (rd_fog_path.c rd__scene_checks_note): held, not off for the run */
    if (strncmp(words, "not run", 7) == 0) {
        rd__log("count straight: held until a SCENE of another size (self-test %s): the shadow "
                "count by shadow_count_ps until then",
                s_cst.words);
    } else {
        rd__log("count straight: off for the run (self-test %s): the shadow count by "
                "shadow_count_ps",
                s_cst.words);
    }
    return false;
}

bool rd__count_straight_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !rd__count_straight_asked()) {
        return true; /* not asked here: nothing made, nothing to check */
    }
    bool kept;
    if (RD_CHECK_KEPT(&kept, RD_KEPT_P(s_cst.test), RD_KEPT_P(s_cst.words))) {
        return kept; /* this size, drawn under the same state, before in this run */
    }
    /* a SCENE of a new size tests again (rd_fog_path.c rd__scene_checks_note) */
    s_cst.test = -1;
    s_cst.words[0] = '\0';
    if (!g_rd.profile.shadowOne || !g_rd.fs[RD_FS_SHADOW_COUNT].id) {
        rd__kept_decided();
        return cstFail("not run: the count is not drawn in one draw here");
    }
    if (g_rd.shadowLoad || !rhi_limits()->stencilGather || rhi_limits()->stencilViewChannel != 0u) {
        rd__kept_decided();
        return cstFail("not run: the count reads its stencil by loads, or not in red, here");
    }
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    RdTargetRec *t = scene ? rd__target_rec(scene) : NULL;
    if (!t || !t->withDepth || !t->color.id || !t->depth.id || t->format != RHI_FMT_RGBA8_UNORM ||
        t->w == 0 || t->h == 0) {
        return cstFail("not run: no SCENE target to run it on");
    }
    /* the window the count takes at SCENE's scale (rd__shadow_reduce_cb's
       words), its module made here, after every check before it */
    IcoDrawCB cb;
    rd__shadow_reduce_cb(t, &cb);
    int n = 0;
    if (rd__count_straight_why(&cb, &n) != RD_CST_WHY_NONE) {
        char w[160];
        snprintf(w, sizeof(w), "not run: no window holds the scale %.3f x %.3f",
                 (double)cb.param[0], (double)cb.param[1]);
        rd__kept_decided();
        return cstFail(w);
    }
    if (!moduleMake(n)) {
        rd__kept_decided();
        return cstFail("not run: its entry is not in this build");
    }
    static uint32_t owed[RD_MAX_TARGETS];
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        const RdTargetRec *o = &g_rd.targets[i];
        owed[i] = rd__target_live(o) && o->clearPending ? o->color.id : 0u;
    }
    const uint32_t w = t->w, h = t->h;
    const size_t texels = (size_t)w * h, size = texels * 4u;
    uint8_t *px[3] = {malloc(size), malloc(size), malloc(size)};
    const uint32_t step = rd__shadow_disc_step();
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true; /* SCENE's colour is this count's target */
    const char *err = NULL;
    uint64_t took[3] = {0, 0, 0};
    static RdFrame f;
    memset(&f, 0, sizeof(f));
    if (!px[0] || !px[1] || !px[2]) {
        err = "no memory for its readbacks";
    } else if (!rd__shadow_selftest_frame(&f, scene, w, h, step, RD_TEST_Z_ALWAYS)) {
        err = "could not build its frame";
    }
    for (int arm = 0; arm < 3 && !err; arm++) {
        uint64_t before = 0, after = 0;
        rd__count_straight_counts(&before, NULL);
        s_cst.testArm = arm == 1 ? 1 : 0;
        const bool done = rd__shadow_selftest_replay(&f, scene, px[arm], size, w, h);
        s_cst.testArm = -1;
        rd__count_straight_counts(&after, NULL);
        took[arm] = after - before;
        if (!done) {
            err = "replay or readback error";
        }
    }
    s_cst.testArm = -1;
    rd__frame_free(&f);
    g_rd.msaaBlocked = wasBlocked;
    rd__shadow_count_forget(); /* the count's target was SCENE */
    t->clearPending = 1;       /* the next replay starts SCENE from its clear */
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *o = &g_rd.targets[i];
        if (owed[i] && rd__target_live(o) && o->color.id == owed[i]) {
            o->clearPending = 1; /* owed its first clear again (rd_volume_fs.c) */
        }
    }
    /* the taken counts of the self-test's arms are not the game's */
    memset(s_cst.taken, 0, sizeof(s_cst.taken));
    s_cst.kept = 0;
    memset(s_cst.why, 0, sizeof(s_cst.why));
    memset(&s_blk, 0, sizeof(s_blk));
    const bool sabotage = rd__count_straight_env() == 2;
    char words[240];
    if (err) {
        snprintf(words, sizeof(words), "not run: %s", err);
    } else if (took[1] != 1u || took[0] != 0u || took[2] != 0u) {
        snprintf(words, sizeof(words),
                 "not run: the counts not drawn as asked, %llu by the window in its arm, %llu "
                 "and %llu in shadow_count_ps's",
                 (unsigned long long)took[1], (unsigned long long)took[0],
                 (unsigned long long)took[2]);
    } else {
        words[0] = '\0';
        for (int k = 2; k >= 1 && !words[0]; k--) {
            for (size_t i = 0; i < texels; i++) {
                if (memcmp(&px[0][i * 4u], &px[k][i * 4u], 4) != 0) {
                    const uint8_t *a = &px[k][i * 4u], *b = &px[0][i * 4u];
                    /* no brackets in the words: the tests read them up to the next ')' */
                    snprintf(words, sizeof(words),
                             "failed at texel %zu, %zu %zu, %s: %02X%02X%02X%02X for "
                             "%02X%02X%02X%02X%s",
                             i, i % w, i / w,
                             k == 2 ? "shadow_count_ps not steady" : "the window apart", a[0], a[1],
                             a[2], a[3], b[0], b[1], b[2], b[3],
                             sabotage ? ", ICO_RD_COUNT_STRAIGHT=sabotage" : "");
                    break;
                }
            }
        }
    }
    for (int k = 0; k < 3; k++) {
        free(px[k]);
    }
    if (words[0]) {
        return cstFail(words);
    }
    s_cst.test = 1;
    snprintf(s_cst.words, sizeof(s_cst.words),
             "passed: %zu texels of the count the same as shadow_count_ps's at %ux%u from %ux%u "
             "stencil texels, by %s",
             texels, w, h, t->tw, t->th, kEntry[n - RD_CST_MIN].name);
    rd__log("count straight: %s (self-test %s)", rd__count_straight_asked() ? "on" : "off",
            s_cst.words);
    return true;
}
