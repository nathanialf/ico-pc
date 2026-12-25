/* rd_display_checks_test: the checks a display change asks for
 * (rd_start_checks.h rd__checks_display_run), at small targets.
 *
 *   behind  1x -> 2x: every check of the change begins after the progress
 *           screen opened (rd_set_display_progress with a count of 0), the
 *           screen moves between two of them, never goes back, ends once
 *           after the last, and each is named to the window's crash record
 *   kept    2x -> 1x -> 2x: the checks that draw at SCENE's size draw
 *           nothing the second time at a size: the ones with a record line
 *           take it (rd_check_record.h), the others are kept in memory, a
 *           record file or none (rd_check_kept.h).  Nor does any other check
 *           of the change, the blend's and the fog's among them, and none is
 *           named to the crash record; the renderer says the change is quick
 *           before it starts (rd_display_expected_ms)
 *   again   a change of what a verdict is judged under (the build's name in
 *           the record's key) draws again: a kept verdict is not taken
 *   start   a start at 1x, a run through more sizes than a unit keeps lines
 *           for, and a start at 1x again: the second start draws nothing in
 *           the shadow count's check
 *
 *   flip    a preset or an aspect change as the game's flip makes it: new
 *           settings and a new GS size with a frame open.  Every check runs
 *           once, behind one screen, and is decided before that frame is
 *           replayed
 *   back    a flip with Frame rate Original's picture still kept
 *           back: walked at its own size before the first check; the frame
 *           that closes, recorded for the layout before, not asked for and
 *           not walked (rd_layout_epoch.h); the checks no busy renderer to
 *           the gate at the next one, the change's time told to the pace
 *   verdict a kept verdict leaves each unit as the check it stands for did:
 *           on where it passed, off where it failed (argv[2] "failing": a run
 *           of its own, every one failing by its tests' word)
 *   order   a run whose set is finished in the background: the list made
 *           after a change has every pipeline the verdicts reach
 *
 *   stands  a change that leaves SCENE's size (the texture filter; DISPLAY's
 *           rows) asks for no check, and coming back to that state from
 *           another size runs none either
 *   rows    (argv[2] "rows") the parts of a state a verdict depends on
 *           (rd_check_state.h): DISPLAY's full rows run the reduction's and
 *           the motion blur's checks, those alone, once, and the renderer says
 *           so before it starts; a reduction that failed at them is off on
 *           every arrival; another fog depth path runs the fog's two when the
 *           state comes back; a verdict judged in a state is not replaced by
 *           the one brought along from another; a scale a float's last place
 *           off is another state
 *   play    (argv[2] "play") the start on the host's thread at the window's
 *           size, the game's first frame size and every change on a thread that
 *           rounds toward zero as the game's does: the start's state is play's
 *           to the last bit, the first return to it runs no check
 *   guard   (argv[2] "guard", OpenGL ES with the Adreno 640's fault faked,
 *           ICO_GL_FAKE_FIRST_PASS_DUAL=1f) the second-source guard's level
 *           raised inside the start's soft fold check, after the motion
 *           blur's was judged: up and back runs no check from the first time
 *           back, and the next start takes the motion blur's line; a level
 *           raised after a size was left: the checks its passes can change
 *           run again there, once, and the renderer says so before it starts;
 *           the line the raise writes is no result of the check it is in
 *
 * A check that draws is named to the crash record first, a kept one is not.
 * What a check drew is the RHI's own draw count across it.  77 without a
 * device. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fpenv.h"
#include "rd_const_spec.h"
#include "rd_fog_straight.h"
#include "rd_glow_box.h"
#include "rd_change_plan.h"
#include "rd_check_kept.h"
#include "rd_check_state.h"
#include "rd_flat_hw.h"
#include "rd_internal.h"
#include "rd_mask_spec.h"
#include "rd_paste_spec.h"
#include "rd_reduce_spec.h"
#include "rd_start_checks.h"
#include "rd_thread.h"
#include "rd_volume_pairs.h"
#include "../../test/ico_check.h"

static void word(const char *k, const char *v)
{
#if defined(_WIN32)
    _putenv_s(k, v);
#else
    setenv(k, v, 1);
#endif
}

static const char *const kRecorded[] = {"shadow count", "tail depth"};
static const char *const kKept[] = {"paste", "const", "mask", "glow box", "volume pairs"};
#define NR ((int)(sizeof(kRecorded) / sizeof(kRecorded[0])))
#define NK ((int)(sizeof(kKept) / sizeof(kKept[0])))

/* the draws of each named check since watchReset, the checks begun with the
   screen shut, and the ones begun with no step since the one before */
static struct {
    uint64_t at;
    uint64_t draws[NR + NK];
    int begun[NR + NK];
    int named[NR + NK];
    int unnamed; /* checks that drew before they were named */
    uint64_t allAt;
    uint64_t allDraws; /* every check's of the change */
    int all, shut, together;
    int depth;
} s_w;

/* the progress screen's calls */
static struct {
    bool open;
    int opens, ends, back, steps, stepsAtCheck;
    uint32_t last;
    bool known;      /* the renderer's word at the first call: made before */
    double expectMs; /* and what it expects the change to take */
} s_p;

static uint64_t drawsNow(void)
{
    RhiStats st;
    memset(&st, 0, sizeof(st));
    rhi_get_stats(&st);
    return st.draws;
}

static int slot(const char *name)
{
    for (int i = 0; i < NR + NK; i++) {
        if (strcmp(name, i < NR ? kRecorded[i] : kKept[i - NR]) == 0) {
            return i;
        }
    }
    return -1;
}

static char s_lastNamed[64];

/* the pictures walked wanted before a check begins (keptBack, below), and the
   checks begun with fewer */
static int s_wantWalks, s_early;
static int walks(void);

static void watch(int what, const char *name)
{
    const int i = slot(name);
    if (what == RD_CHECK_PROGRESS_BEGIN) {
        if (s_w.depth++ == 0) {
            s_w.all++;
            s_early += walks() < s_wantWalks ? 1 : 0;
            s_w.shut += s_p.open ? 0 : 1;
            s_w.together += s_w.all > 1 && s_p.steps == s_p.stepsAtCheck ? 1 : 0;
            s_p.stepsAtCheck = s_p.steps;
            s_w.allAt = drawsNow();
        }
        if (i >= 0) {
            s_w.begun[i]++;
            s_w.at = drawsNow();
        }
    } else if (what == RD_CHECK_PROGRESS_END) {
        if (s_w.depth == 1) {
            s_w.allDraws += drawsNow() - s_w.allAt;
        }
        if (--s_w.depth == 0 && s_p.open && drawsNow() != s_w.allAt &&
            strcmp(s_lastNamed, name) != 0) {
            s_w.unnamed++;
            printf("the %s check drew unnamed\n", name);
        }
        if (i >= 0) {
            s_w.draws[i] += drawsNow() - s_w.at;
        }
    }
}

static int progress(void *ctx, uint32_t done, uint32_t total)
{
    (void)ctx;
    if (done == 0u) {
        s_p.opens += s_p.open ? 0 : 1;
        s_p.expectMs = rd_display_expected_ms(&s_p.known);
        s_p.open = true;
    } else {
        s_p.back += done < s_p.last ? 1 : 0;
    }
    s_p.last = done;
    s_p.steps++;
    if (done >= total) {
        s_p.ends++;
        s_p.open = false;
    }
    return 0;
}

static int s_named, s_namedEnd, s_namedFog;
static char s_names[400]; /* every name since watchReset */
static int s_loseAt;      /* the device is lost in the change's check of this number */

static void late(const char *name)
{
    const int i = name != NULL ? slot(name) : -1;
    if (i >= 0) {
        s_w.named[i]++;
    }
    snprintf(s_lastNamed, sizeof(s_lastNamed), "%s", name != NULL ? name : "");
    s_named += name != NULL;
    if (name != NULL) {
        const size_t n = strlen(s_names);
        snprintf(s_names + n, sizeof(s_names) - n, "%s%s", n ? "," : "", name);
    }
    s_namedEnd += name == NULL;
    s_namedFog += name != NULL && strcmp(name, "fog") == 0;
    if (s_loseAt != 0 && s_named == s_loseAt) {
        rhi__test_lost_fake(true);
    }
}

static void watchReset(void)
{
    memset(&s_w, 0, sizeof(s_w));
    memset(&s_p, 0, sizeof(s_p));
    s_named = s_namedEnd = s_namedFog = 0;
    s_names[0] = '\0';
}

static void settings(RdSettings *st, float scale)
{
    memset(st, 0, sizeof(*st));
    st->outputWidth = 640;
    st->outputHeight = 480;
    st->aspect = 4.0f / 3.0f;
    st->sceneScale = scale;
    st->preset = RD_PRESET_ENHANCED;
}

static bool start(float scale)
{
    RdSettings st;
    settings(&st, scale);
    if (!rd_init(256, 224, &st, NULL)) {
        return false;
    }
    rd_precreate_pipelines(); /* as the window does after rd_init */
    (void)rd_fog_selftest();
    rd_set_display_progress(progress, NULL);
    rd_set_late_check_fn(late);
    return true;
}

static void change(float scale)
{
    RdSettings st;
    settings(&st, scale);
    watchReset();
    rd_set_settings(&st);
    rd_begin_frame();
    rd_end_frame(0);
}

/* every named check begun once; drew (want) or not */
static void expect(const char *what, int from, int to, bool want)
{
    for (int i = from; i < to; i++) {
        const char *n = i < NR ? kRecorded[i] : kKept[i - NR];
        CHECK(s_w.begun[i] == 1, "%s: the %s check begun %d times", what, n, s_w.begun[i]);
        CHECK((s_w.draws[i] > 0u) == want, "%s: the %s check drew %llu times", what, n,
              (unsigned long long)s_w.draws[i]);
        if (s_p.opens > 0) { /* a change, not a start */
            CHECK((s_w.named[i] == 1) == want, "%s: the %s check named %d times", what, n,
                  s_w.named[i]);
        }
    }
    CHECK(s_w.unnamed == 0, "%s: %d checks drew unnamed", what, s_w.unnamed);
}

/* a size of this run again: nothing of it is checked */
static void again(const char *what)
{
    CHECK(s_w.allDraws == 0u, "%s: the change's checks drew %llu times", what,
          (unsigned long long)s_w.allDraws);
    CHECK(s_named == 0, "%s: %d checks named to the crash record: %s", what, s_named, s_names);
    CHECK(s_p.known && s_p.expectMs == 0.0, "%s: the renderer expected %.1f ms of it (known %d)",
          what, s_p.expectMs, s_p.known);
}

/* what the kept units decided: on or off, the test's result and its words */
typedef struct {
    int on[NK], test[NK];
    char words[NK][200];
} Units;

static void units(Units *u)
{
    const char *w[NK] = {"", "", "", "", ""};
    memset(u, 0, sizeof(*u));
    u->test[0] = rd__paste_spec_test_state(&w[0]);
    u->on[0] = rd__paste_spec_on();
    u->test[1] = rd__const_spec_test_state(&w[1]);
    u->on[1] = rd__const_spec_on();
    u->test[2] = rd__mask_spec_test_state(&w[2]);
    u->on[2] = rd__mask_spec_on();
    u->test[3] = rd__glow_box_test();
    u->on[3] = rd__glow_box_wanted();
    u->test[4] = rd__volume_pairs_test_state(&w[4]);
    u->on[4] = rd__volume_pairs_on();
    for (int i = 0; i < NK; i++) {
        snprintf(u->words[i], sizeof(u->words[i]), "%s", w[i]);
    }
}

/* each unit on (or off) after its check ran at 2x and at 1x, and the same,
   word for word, after both were taken again */
static void verdicts(const char *what, bool on)
{
    static Units ran[2], kept;
    static const float kAt[2] = {2.0f, 1.0f};
    for (int s = 0; s < 2; s++) {
        change(kAt[s]);
        units(&ran[s]);
        for (int i = 0; i < NK; i++) {
            CHECK((ran[s].on[i] != 0) == on, "%s at %gx: %s is %s (%s)", what, (double)kAt[s],
                  kKept[i], ran[s].on[i] ? "on" : "off", ran[s].words[i]);
        }
    }
    for (int s = 0; s < 2; s++) {
        change(kAt[s]);
        units(&kept);
        for (int i = 0; i < NK; i++) {
            CHECK(s_w.draws[NR + i] == 0u, "%s: %s drew again at %gx", what, kKept[i],
                  (double)kAt[s]);
            CHECK(kept.on[i] == ran[s].on[i] && kept.test[i] == ran[s].test[i] &&
                      strcmp(kept.words[i], ran[s].words[i]) == 0,
                  "%s at %gx: %s kept as %d, %d \"%s\", its check said %d, %d \"%s\"", what,
                  (double)kAt[s], kKept[i], kept.on[i], kept.test[i], kept.words[i], ran[s].on[i],
                  ran[s].test[i], ran[s].words[i]);
        }
    }
}

/* a flip with the picture of the frame before still kept back (Frame rate
 * Original, rd_thread.h "the next frame"): it is walked at the size it was
 * recorded for before a check begins; the checks are no busy renderer to the
 * closing frame's gate, which is asked once and makes its picture; and the
 * change's time is told to the window's pace, once */
static struct {
    int walks, asks, busy; /* walks: atomic, the render thread's */
    uint32_t w[4];
} s_k;

static int walks(void)
{
    return __atomic_load_n(&s_k.walks, __ATOMIC_ACQUIRE);
}

static void walked(int at)
{
    if (at == RD_READ_WALK) {
        const int n = __atomic_load_n(&s_k.walks, __ATOMIC_ACQUIRE);
        if (n < 4) {
            s_k.w[n] = g_rd.gsW;
        }
        __atomic_store_n(&s_k.walks, n + 1, __ATOMIC_RELEASE);
    }
}

static int gate(int keep, bool busy)
{
    (void)keep;
    s_k.asks++;
    s_k.busy += busy ? 1 : 0;
    return RD_GATE_PRESENT;
}

/* sized: the frame's size alone changes (no rd_set_settings, whose own wait
 * hands the picture over already) */
static void keptBack(bool sized)
{
    RdSettings st;
    RdFramePost post;
    if (!rd_thread_local_start(RD_THREAD_ON)) {
        printf("kept: no thread of the renderer's own here: left out\n");
        return;
    }
    memset(&s_k, 0, sizeof(s_k));
    rd__thread_test_hook(walked);
    rd_set_replay_gate(gate);
    rd_begin_frame();
    const uint32_t was = g_rd.gsW;
    rd_frame_go();
    rd_end_frame(0);
    rd_begin_frame();
    CHECK(rd__picture_held(), "kept: the picture is not kept back");
    CHECK(__atomic_load_n(&s_k.walks, __ATOMIC_ACQUIRE) == 0, "kept: it was walked already");
    settings(&st, 1.5f);
    watchReset();
    s_early = 0;
    s_wantWalks = 1;
    (void)rd_display_change_take_ns();
    rd_frame_post_take(&post);
    s_k.asks = s_k.busy = 0;
    if (!sized) {
        rd_set_settings(&st);
    }
    rd_reset_scene(was + 64, 224);
    s_wantWalks = 0;
    CHECK(s_w.all > 0 && s_early == 0,
          "kept: %d of the change's %d checks began before the picture kept back was walked",
          s_early, s_w.all);
    CHECK(__atomic_load_n(&s_k.walks, __ATOMIC_ACQUIRE) == 1 && s_k.w[0] == was,
          "kept: %d pictures walked, the first at %u wide, recorded at %u", s_k.walks, s_k.w[0],
          was);
    CHECK(rd_display_change_take_ns() > 0u && rd_display_change_take_ns() == 0u,
          "kept: the change's time is not told once");
    rd_end_frame(0); /* recorded for the width before */
    CHECK(s_k.asks == 0, "kept: the frame of the layout before was asked for %d times", s_k.asks);
    rd_begin_frame();
    rd_end_frame(0);
    CHECK(s_k.asks == 1 && s_k.busy == 0,
          "kept: the close after the checks asked %d times, %d of them busy", s_k.asks, s_k.busy);
    rd_begin_frame();
    rd_frame_go();
    (void)rd_thread_drain();
    rd_frame_post_take(&post);
    CHECK(post.posts == 2u && post.busySkips == 0u && post.lateSkips == 0u && post.inlines == 0u,
          "kept: %u pictures handed over, %u and %u left out, %u in the step", post.posts,
          post.busySkips, post.lateSkips, post.inlines);
    CHECK(__atomic_load_n(&s_k.walks, __ATOMIC_ACQUIRE) == 2 && s_k.w[1] == was + 64,
          "kept: the first frame after the change was walked at %u wide", s_k.w[1]);
    rd_end_frame(0);
    rd__picture_go(); /* none left for the next round */
    (void)rd_thread_drain();
    rd_set_replay_gate(NULL);
    rd__thread_test_hook(NULL);
    rd_thread_local_stop();
}

/* the flip: the frame that closes was recorded before the change */
static void flip(uint32_t gsW, float scale)
{
    RdSettings st;
    settings(&st, scale);
    rd_begin_frame();
    watchReset();
    rd_set_settings(&st);
    rd_reset_scene(gsW, 224);
    CHECK(rd__checks_display_due() == 0u, "%u checks undecided before the closing frame's replay",
          rd__checks_display_due());
    const int before = s_w.all;
    float sx = 0.0f, sy = 0.0f;
    rd_get_scene_scale(&sx, &sy);
    CHECK(sx == scale, "the checks ran at %gx, the change is to %gx", (double)sx, (double)scale);
    rd_end_frame(0);
    rd_begin_frame();
    rd_end_frame(0);
    CHECK(s_w.all == before && s_p.opens == 1 && s_p.ends == 1,
          "a flip to %ux224 at %gx: %d checks, then %d more; the screen opened %d times, ended %d",
          gsW, (double)scale, before, s_w.all - before, s_p.opens, s_p.ends);
}

static int stopAfterFirstBatch(char *why, size_t size)
{
    snprintf(why, size, "a test floor");
    return 1;
}

static int memoryFine(char *why, size_t size)
{
    snprintf(why, size, "a test reading");
    return 0;
}

static void order(void)
{
    static RdPipeKeyInt keys[RD_PIPELINE_CACHE_MAX];
    /* the fog's straight entry: undecided at 1x, its pipelines in the set
       only once its check above 1x passed */
    word("ICO_RD_CHECKS_ONLY", "fog straight");
    CHECK(start(1.0f), "no start for the background set");
    rd__pipeline_cache_clear();
    rd_set_low_memory_fn(stopAfterFirstBatch);
    rd_precreate_pipelines();
    rd_set_low_memory_fn(NULL);
    if (rd_pipelines_background_start(memoryFine) == 0u) {
        printf("no background set on this graphics API: its order not checked\n");
        rd_shutdown();
        return;
    }
    const uint32_t was = rd__enumerate_reachable(keys, RD_PIPELINE_CACHE_MAX);
    change(2.0f);
    const uint32_t n = rd__enumerate_reachable(keys, RD_PIPELINE_CACHE_MAX);
    uint32_t left = 0;
    for (uint32_t i = 0; i < n; i++) {
        left += rd__pipeline_in_background(&keys[i]) ? 0u : 1u;
    }
    CHECK(rd__fog_straight_on(), "the fog's straight entry off after the change");
    CHECK(rd_pipelines_background_on() && n > was, "the change reached no new pipeline (%u, %u)",
          was, n);
    CHECK(left == 0u, "%u of %u pipelines the verdicts reach not in the background set's list",
          left, n);
    rd_shutdown();
}

/* the time expected of a check at a size, from one and from two others */
static void costs(void)
{
    struct {
        double texels, ms, at, wasMs, wasAt, want;
    } k[] = {{100.0, 40.0, 100.0, 0.0, 0.0, 40.0},    {400.0, 40.0, 100.0, 0.0, 0.0, 100.0},
             {50.0, 40.0, 100.0, 0.0, 0.0, 40.0},     {400.0, 60.0, 200.0, 40.0, 100.0, 100.0},
             {100.0, 60.0, 200.0, 40.0, 100.0, 40.0}, {400.0, 40.0, 200.0, 60.0, 100.0, 60.0},
             {1.0, 100.0, 200.0, 1.0, 100.0, 25.0}};

    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
        const double got = rd__check_cost_at(k[i].texels, k[i].ms, k[i].at, k[i].wasMs, k[i].wasAt);
        CHECK(got > k[i].want - 0.01 && got < k[i].want + 0.01,
              "the cost at %.0f texels (case %zu): %.2f ms, %.2f expected", k[i].texels, i, got,
              k[i].want);
    }
}

/* a replay of the fog's test that failed once: not that size's answer */
static void fogError(void)
{
    const int path = g_rd.fogPath;
    char name[16];
    snprintf(name, sizeof(name), "%s", rd__fog_path_name(path));
    word("ICO_RD_FOG_ERROR", name);
    change(2.25f);
    word("ICO_RD_FOG_ERROR", "");
    CHECK(s_namedFog == 1 && g_rd.fogPath != path, "fog error: the check named %d times, path %s",
          s_namedFog, rd__fog_path_name(g_rd.fogPath));
    change(1.0f);
    CHECK(s_namedFog == 0 && g_rd.fogPath == path, "fog error: 1x: named %d times, path %s",
          s_namedFog, rd__fog_path_name(g_rd.fogPath));
    change(2.25f);
    CHECK(!s_p.known, "fog error: the check that runs again was not expected");
    CHECK(s_namedFog == 1 && g_rd.fogPath == path,
          "fog error: the size of the failed replay again: the check named %d times, path %s",
          s_namedFog, rd__fog_path_name(g_rd.fogPath));
    change(1.0f);
    change(2.25f);
    CHECK(s_namedFog == 0, "fog error: a sound answer not kept: named %d times", s_namedFog);
}

/* the device lost in a change's third check: that name stays; the renderer
   made again ends it, once */
static void lostInside(void)
{
    s_loseAt = 3;
    change(2.75f);
    s_loseAt = 0;
    CHECK(s_named >= 3 && s_namedEnd == 0, "lost: %d checks named, the end %d times", s_named,
          s_namedEnd);
    rd_shutdown();
    rhi__test_lost_fake(false);
    CHECK(start(1.0f), "lost: no start after it");
    CHECK(s_namedEnd == 1, "lost: the end came %d times with the renderer made again", s_namedEnd);
    change(2.0f);
    CHECK(s_named == 0 || s_namedEnd == 1, "lost: the next change's end came %d times", s_namedEnd);
}

/* one setting changed at SCENE's size, another size, and back to it */
static void stands(void)
{
    for (int k = 0; k < 2; k++) {
        const char *what = k ? "stands: DISPLAY's rows" : "stands: the texture filter";
        RdSettings st;
        change(2.0f);
        for (int i = 0; i < 3; i++) {
            settings(&st, i == 1 ? 1.0f : 2.0f);
            st.filterUpgrade = k ? 0 : 1;
            st.fullHeightScene = k ? 1 : 0;
            watchReset();
            rd_set_settings(&st);
            rd_begin_frame();
            rd_end_frame(0);
            if (i == 0) {
                CHECK(s_w.all == 0, "%s changed: %d checks begun", what, s_w.all);
            } else if (i == 2) {
                again(what);
            }
        }
    }
    change(1.0f);
}

/* the checks whose verdicts a state's parts reach */
static void table(void)
{
    static const int kRows[] = {RD_CHECK_REDUCE, RD_CHECK_MBLUR_SPEC, RD_CHECK_MBLUR_FORMS,
                                RD_CHECK_MBG, RD_CHECK_MBLUR_AXIS};
    static const int kFog[] = {RD_CHECK_FOG, RD_CHECK_FOG_FILL, RD_CHECK_FOG_STRAIGHT,
                               RD_CHECK_FOG_ZTEST};
    for (int i = 0; i < RD_CHECK_COUNT; i++) {
        bool rows = !rd__cs_row(i), fog = rows;
        for (size_t k = 0; k < sizeof(kRows) / sizeof(kRows[0]); k++) {
            rows = rows || kRows[k] == i;
        }
        for (size_t k = 0; k < sizeof(kFog) / sizeof(kFog[0]); k++) {
            fog = fog || kFog[k] == i;
        }
        CHECK(rd__cs_carries(i, RD_CS_DISPLAY) == !rows, "table: %s and DISPLAY's size",
              rd__check_name(i));
        CHECK(rd__cs_carries(i, RD_CS_FOG_PATH) == !fog, "table: %s and the fog's path",
              rd__check_name(i));
        CHECK(rd__cs_carries(i, RD_CS_PRESET) == !fog, "table: %s and the preset",
              rd__check_name(i));
        CHECK(rd__cs_carries(i, RD_CS_FILTER) == rd__cs_row(i), "table: %s and the filter",
              rd__check_name(i));
        CHECK(!rd__cs_carries(i, RD_CS_SCENE) && !rd__cs_carries(i, RD_CS_VERDICTS),
              "table: %s and SCENE's size, a check before it", rd__check_name(i));
    }
}

static void state(float scale, int full, int filter)
{
    RdSettings st;
    settings(&st, scale);
    st.fullHeightScene = (uint8_t)full;
    st.filterUpgrade = (uint8_t)filter;
    watchReset();
    rd_set_settings(&st);
    rd_begin_frame();
    rd_end_frame(0);
}

static bool ran(const char *name)
{
    char all[420], one[70];
    snprintf(all, sizeof(all), ",%s,", s_names);
    snprintf(one, sizeof(one), ",%s,", name);
    return strstr(all, one) != NULL;
}

static int rows(void)
{
    word("ICO_RD_CHECKS_ONLY", "crack fill swap,lamps,paste,reduce,mblur,fog fill,fog straight,"
                               "tail depth,glow box");
    table();
    if (!start(1.0f)) {
        printf("SKIP: no device\n");
        return 77;
    }
    if (!rd__reduce_spec_on()) {
        printf("SKIP: the reduction's own entry is not on with this graphics API\n");
        rd_shutdown();
        return 77;
    }
    /* full rows, never judged there: the checks at DISPLAY's size, once */
    state(2.0f, 0, 0);
    state(2.0f, 1, 0);
    CHECK(strcmp(s_names, "reduce,mblur") == 0, "rows: DISPLAY's rows changed: ran %s", s_names);
    CHECK(!s_p.known && s_p.expectMs > 0.0 && s_p.opens == 1 && s_p.ends == 1,
          "rows: known %d, %.1f ms expected, the screen opened %d times, ended %d", s_p.known,
          s_p.expectMs, s_p.opens, s_p.ends);
    state(2.0f, 0, 0);
    again("rows: half rows again");
    state(2.0f, 1, 0);
    again("rows: full rows again");
    state(1.0f, 0, 0);
    state(2.0f, 1, 0);
    again("rows: full rows from another size");

    /* a verdict judged in a state stays when another's is brought there */
    state(1.0f, 0, 0);
    state(2.0f, 0, 0);
    rd__plan_gone(rd__kept_state(), RD_CHECK_PASTE);
    state(2.0f, 1, 0);
    CHECK(rd__plan_under(RD_CHECK_PASTE) != RD_UNDER_AGAIN,
          "rows: paste judged at the full rows is to run again there");

    /* the fog's checks brought along to a state on another depth path */
    state(1.0f, 0, 0);
    state(2.0f, 0, 0);
    const int path = g_rd.fogPath;
    const int other = path == RD_FOG_COPY ? RD_FOG_BUFFER : RD_FOG_COPY;
    rd__set_fog_path(other);
    state(2.0f, 0, 1);
    CHECK(s_w.all == 0, "rows: the filter changed: %d checks begun", s_w.all);
    CHECK(rd__plan_under(RD_CHECK_FOG_FILL) == RD_UNDER_AGAIN &&
              rd__plan_under(RD_CHECK_FOG_STRAIGHT) == RD_UNDER_AGAIN &&
              rd__plan_under(RD_CHECK_MBLUR_SPEC) != RD_UNDER_AGAIN,
          "rows: on the path %s: fog fill %u, fog straight %u, mblur %u", rd__fog_path_name(other),
          rd__plan_under(RD_CHECK_FOG_FILL), rd__plan_under(RD_CHECK_FOG_STRAIGHT),
          rd__plan_under(RD_CHECK_MBLUR_SPEC));
    rd__set_fog_path(path);
    state(1.0f, 0, 0);
    state(2.0f, 0, 1);
    CHECK(!s_p.known && ran("fog straight") && !ran("mblur") && !ran("paste"),
          "rows: back from another depth path: known %d, ran: %s", s_p.known, s_names);

    /* the last place of a scale: another state, by its own checks */
    const float last = nextafterf(2.40625f, 3.0f);
    state(2.40625f, 0, 0);
    state(1.0f, 0, 0);
    state(last, 0, 0);
    CHECK(g_rd.sceneSx != 2.40625f, "rows: the scale is 2.40625 to the last place");
    CHECK(!s_p.known && s_p.expectMs > 0.0 && ran("paste") && ran("glow box"),
          "rows: a scale a float's last place above 2.40625: known %d, %.1f ms expected, ran: %s",
          s_p.known, s_p.expectMs, s_names);
    state(1.0f, 0, 0);
    state(last, 0, 0);
    again("rows: that scale again");
    rd_shutdown();

    /* a device that fails the reduction's check at full rows alone */
    word("ICO_RD_REDUCE_SPEC", "rowsabotage");
    CHECK(start(1.0f), "rows: no second start");
    state(2.0f, 0, 0);
    CHECK(rd__reduce_spec_on(), "rows: the reduction off at half rows");
    state(2.0f, 1, 0);
    CHECK(ran("reduce") && !rd__reduce_spec_on(), "rows: failing at full rows: ran %s, it is %s",
          s_names, rd__reduce_spec_on() ? "on" : "off");
    /* judged there now: in force on every arrival, by the rows or by the size */
    state(2.0f, 0, 0);
    again("rows: half rows after the failure");
    CHECK(rd__reduce_spec_on(), "rows: the reduction off at half rows again");
    state(2.0f, 1, 0);
    again("rows: full rows after the failure");
    CHECK(!rd__reduce_spec_on(), "rows: on where it failed, from the half rows");
    state(1.0f, 0, 0);
    state(2.0f, 0, 0);
    state(2.0f, 1, 0);
    CHECK(!rd__reduce_spec_on(), "rows: on where it failed, from another size and the half rows");
    state(1.0f, 0, 0);
    state(2.0f, 1, 0);
    /* the ones after it in the table were judged with it passing: once more
       under what it says here, expected, and the reduction not among them */
    CHECK(!ran("reduce") && ran("glow box") && !s_p.known && s_p.expectMs > 0.0,
          "rows: back where the reduction failed: known %d, %.1f ms expected, ran: %s", s_p.known,
          s_p.expectMs, s_names);
    state(1.0f, 0, 0);
    state(2.0f, 1, 0);
    again("rows: back where the reduction failed, the second time");
    CHECK(!rd__reduce_spec_on(), "rows: on where it failed, from another size");
    rd_shutdown();
    word("ICO_RD_REDUCE_SPEC", "");
    return -1;
}

/* port/platform/sched.c run_host_call: a call from the game's thread */
static void hostCall(void (*fn)(void *), void *arg)
{
    ico_fpenv_host_enter();
    fn(arg);
    ico_fpenv_sim_enter();
}

/* the window at another size, taken at the game's flip */
static void window(uint32_t w, uint32_t h)
{
    RdSettings st;
    ico_fpenv_host_enter();
    settings(&st, 0.0f);
    st.outputWidth = w;
    st.outputHeight = h;
    watchReset();
    rd_set_settings(&st);
    ico_fpenv_sim_enter();
    rd_begin_frame();
    rd_end_frame(0);
}

static int play(void)
{
    /* 270 rows over 224 lines: 1.20535719 to nearest, 1.20535707 toward zero */
    RdSettings st;
    ico_fpenv_host_enter();
    settings(&st, 0.0f);
    st.outputWidth = 360;
    st.outputHeight = 270;
    if (!rd_init(256, 224, &st, NULL)) {
        printf("SKIP: no device\n");
        return 77;
    }
    rd_precreate_pipelines();
    (void)rd_fog_selftest();
    rd_set_display_progress(progress, NULL);
    rd_set_late_check_fn(late);
    rd_set_host_call(hostCall);
    RdCheckState atStart, inPlay;
    rd__cs_read(&atStart);

    /* the game's first frame at the size the renderer was made for */
    watchReset();
    ico_fpenv_sim_enter();
    rd_reset_scene(256, 224);
    rd_begin_frame();
    rd_end_frame(0);
    ico_fpenv_host_enter();
    rd__cs_read(&inPlay);
    char values[400] = "";
    rd__cs_values(rd__cs_diff(&atStart, &inPlay), &atStart, &inPlay, values, sizeof(values));
    CHECK(rd__cs_diff(&atStart, &inPlay) == 0, "play: another state at the first frame: %s",
          values);
    /* (a pipeline the start's last verdicts chose may be made here) */
    CHECK(s_w.all == 0, "play: the first frame ran %d checks (%s)", s_w.all, s_names);

    window(360, 270); /* the window's first event: nothing new in it */
    CHECK(s_w.all == 0, "play: the window's own size ran %d checks (%s)", s_w.all, s_names);
    window(500, 375);
    CHECK(s_w.all > 0, "play: a new size ran no check");
    window(480, 360);
    window(360, 270);
    again("play: the first return to the start's size");
    window(500, 375);
    again("play: the second size again");
    ico_fpenv_host_enter();
    rd_set_host_call(NULL);
    rd_shutdown();
    return -1;
}

/* the motion blur's draws at a start */
static uint64_t s_mblurAt, s_mblurDraws;

static void watchMblur(int what, const char *name)
{
    if (strcmp(name, "mblur") == 0 && what == RD_CHECK_PROGRESS_BEGIN) {
        s_mblurAt = drawsNow();
    } else if (strcmp(name, "mblur") == 0 && what == RD_CHECK_PROGRESS_END) {
        s_mblurDraws += drawsNow() - s_mblurAt;
    }
    watch(what, name);
}

static int guard(void)
{
    word("ICO_RD_CHECKS_ONLY", "flat,crack fill swap,lamps,paste,mblur,soft fold,tail depth");
    rd_set_check_progress_fn(watchMblur);
    if (!start(2.0f)) {
        printf("SKIP: no device\n");
        return 77;
    }
    const int level = rd__flat_hw_guard_level();
    CHECK(level == 3, "guard: the start left it at level %d", level);
    CHECK(s_mblurDraws > 0u, "guard: the start's motion blur check drew nothing");
    change(3.0f);
    CHECK(s_named > 0 && !s_p.known, "guard: a new size named %d checks", s_named);
    change(2.0f);
    again("guard: back at the start's size, the first time");
    change(3.0f);
    again("guard: up again");
    /* the level raised with both sizes behind: the size in force has every
       check judged under the level before */
    rd__check_begin(RD_CHECK_SOFT_FOLD);
    rd__check_will_run(NULL);
    CHECK(rd__flat_hw_guard_raise("a test") && rd__flat_hw_guard_level() == 4,
          "guard: level %d after a raise from 3", rd__flat_hw_guard_level());
    rd__check_end(RD_CHECK_SOFT_FOLD);
    rd__plan_known();
    CHECK(rd__plan_under(RD_CHECK_SOFT_FOLD) == RD_UNDER_AGAIN,
          "guard: a check that kept nothing, the guard raised in it, stands as %u",
          rd__plan_under(RD_CHECK_SOFT_FOLD));
    for (int i = 0; i < 2; i++) {
        const float at = i ? 3.0f : 2.0f;
        change(at);
        CHECK(!s_p.known && s_p.expectMs > 0.0,
              "guard: at %gx after a raise: known %d, %.1f ms expected", (double)at, s_p.known,
              s_p.expectMs);
        CHECK(strstr(s_names, "soft fold") != NULL && strstr(s_names, "mblur") == NULL &&
                  strstr(s_names, "paste") == NULL,
              "guard: at %gx after a raise ran: %s", (double)at, s_names);
    }
    change(2.0f);
    again("guard: 2x after a raise, the second time");
    change(3.0f);
    again("guard: 3x after a raise, the second time");
    rd_shutdown();
    /* the next start: the guard's level and the motion blur's verdict, which
       was reached under another one, from the record */
    s_mblurDraws = 0;
    CHECK(start(2.0f), "guard: no second start");
    CHECK(rd__flat_hw_guard_level() == 4, "guard: the second start's level %d",
          rd__flat_hw_guard_level());
    CHECK(s_mblurDraws == 0u, "guard: the second start's motion blur check drew %llu times",
          (unsigned long long)s_mblurDraws);
    rd_shutdown();
    return -1;
}

int main(int argc, char **argv)
{
    costs();
    char file[600];
    snprintf(file, sizeof(file), "%s", argc > 1 ? argv[1] : "rd_display_checks_test.txt");
    (void)remove(file);
    word("ICO_CHECKS_FILE", file);
    word("ICO_RATECARD_VERSION", "test 1");
    word("ICO_RD_CHECKS_ONLY",
         "shadow count,crack fill swap,lamps,paste,const,mask,aa0 pairs,aa0 quads,"
         "count straight,fog straight,tail depth,glow box,volume pairs,fog ztest");
    if (argc > 2 && strcmp(argv[2], "guard") == 0) {
        const int skip = guard();
        (void)remove(file);
        return skip >= 0 ? skip : ico_check_summary("rd_display_checks_test guard");
    }
    if (argc > 2 && strcmp(argv[2], "rows") == 0) {
        rd_set_check_progress_fn(watch);
        const int skip = rows();
        (void)remove(file);
        return skip >= 0 ? skip : ico_check_summary("rd_display_checks_test rows");
    }
    if (argc > 2 && strcmp(argv[2], "play") == 0) {
        rd_set_check_progress_fn(watch);
        const int skip = play();
        (void)remove(file);
        return skip >= 0 ? skip : ico_check_summary("rd_display_checks_test play");
    }
    const bool failing = argc > 2 && strcmp(argv[2], "failing") == 0;
    if (failing) {
        /* read once a run by some of the units: so a run of its own */
        word("ICO_RD_PASTE_SPEC", "sabotage");
        word("ICO_RD_CONST_SPEC", "sabotage");
        word("ICO_RD_MASK_SPEC", "sabotage");
        word("ICO_RD_GLOW_BOX", "checksabotage");
        word("ICO_RD_VOLUME_PAIRS", "sabotage");
    }
    rd_set_check_progress_fn(watch);
    if (!start(1.0f)) {
        printf("SKIP: no device\n");
        return 77;
    }
    if (failing) {
        verdicts("failing", false);
        rd_shutdown();
        (void)remove(file);
        return ico_check_summary("rd_display_checks_test failing");
    }

    /* behind */
    change(2.0f);
    CHECK(s_w.all >= NR + NK, "the change to 2x began %d checks", s_w.all);
    CHECK(s_w.shut == 0, "%d of the change's %d checks began with no progress screen", s_w.shut,
          s_w.all);
    CHECK(s_w.together == 0, "%d checks began with no step of the screen since the one before",
          s_w.together);
    CHECK(s_p.opens == 1 && s_p.ends == 1 && s_p.back == 0,
          "the screen opened %d times, ended %d, went back %d", s_p.opens, s_p.ends, s_p.back);
    CHECK(!s_p.known && s_p.expectMs > 0.0, "a new size: the renderer expected %.1f ms (known %d)",
          s_p.expectMs, s_p.known);
    CHECK(s_named >= NR + NK && s_named <= s_w.all && s_namedEnd == 1,
          "%d of %d checks named, the end %d times", s_named, s_w.all, s_namedEnd);
    CHECK(rd_display_change_ms() > 0.0, "the change has no time (%g)", rd_display_change_ms());
    expect("the first time at 2x", 0, NR + NK, true);

    /* kept */
    change(1.0f);
    expect("1x again after its start", 0, NR + NK, false);
    again("1x again after its start");
    change(2.0f);
    expect("2x again", 0, NR + NK, false);
    again("2x again");
    word("ICO_CHECKS_FILE", "");
    change(1.0f);
    expect("1x again without a record", NR, NR + NK, false);
    expect("1x again without a record", 0, NR, true);
    word("ICO_CHECKS_FILE", file);

    /* again: the record's key changed (a build change) */
    word("ICO_RATECARD_VERSION", "test 2");
    change(2.0f);
    expect("2x under another build's record", 0, NR, true);
    word("ICO_RATECARD_VERSION", "test 1");

    /* flip */
    flip(320, 1.5f);
    flip(256, 1.0f);

    keptBack(false);
    keptBack(true);
    rd_shutdown();

    /* verdict: passing (failing: the run with the word "failing") */
    CHECK(start(1.0f), "no start for the verdicts");
    CHECK(rd_display_change_ms() < 0.0, "a new renderer has a change's time (%g)",
          rd_display_change_ms());
    verdicts("passing", true);
    stands();
    fogError();
    lostInside();
    rd_shutdown();

    /* order */
    order();

    /* start */
    word("ICO_RD_CHECKS_ONLY", "shadow count");
    watchReset();
    CHECK(start(1.0f), "no second start");
    static const float kSizes[] = {1.1f, 1.2f, 1.3f, 1.4f, 1.5f, 1.6f, 1.7f, 1.8f, 1.9f};
    for (size_t i = 0; i < sizeof(kSizes) / sizeof(kSizes[0]); i++) {
        change(kSizes[i]);
        expect("a new size", 0, 1, true);
    }
    /* more sizes than the record keeps for a unit: this run still has them */
    change(kSizes[0]);
    expect("the first of nine sizes again", 0, 1, false);
    again("the first of nine sizes again");
    rd_shutdown();
    watchReset();
    CHECK(start(1.0f), "no third start");
    expect("the start after a run through nine sizes", 0, 1, false);
    rd_shutdown();
    (void)remove(file);
    return ico_check_summary("rd_display_checks_test");
}
