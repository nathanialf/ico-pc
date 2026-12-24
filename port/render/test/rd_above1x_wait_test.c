/* rd_above1x_wait_test: the units that draw only above 1x at a start at 1x
 * (rd_start_checks.h rd__above1x_now, rd__checks_display_run).
 *
 *   all    ICO_RD_ABOVE1X_WAIT=0, a start at Original 1x: the reachable set
 *          holds pipelines of the box's fixed taps, the a1x entries and the
 *          reduction in float, and the start's checks decide the a1x forms
 *   start  the same start without the word: none of those pipelines in the
 *          set, the set smaller by exactly their count, the forms' check
 *          not run
 *   above  the Enhanced preset at 2x: the frame's rd_begin_frame makes those
 *          pipelines and runs the check with the same verdict, and the
 *          frame's replay makes none; the progress screen opens once and
 *          counts through the pipelines and the checks to its end,
 *          and each check is named to the window's crash record before it
 *          runs, then the end of them
 *
 * The other checks are left out (ICO_RD_CHECKS_ONLY).  77 without a device. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_a1x_form.h"
#include "rd_internal.h"
#include "rd_start_checks.h"
#include "../../test/ico_check.h"

static void word(const char *k, const char *v)
{
#if defined(_WIN32)
    _putenv_s(k, v);
#else
    setenv(k, v, 1);
#endif
}

static bool above1xOnly(uint8_t fs)
{
    return fs == RD_FS_SPRITE_A1X || fs == RD_FS_FX_BOX || fs == RD_FS_RFL_TEX ||
           fs == RD_FS_RFL_FADES || fs == RD_FS_RFL_COPY || rd__a1x_form_name(fs) != NULL;
}

/* the reachable set's size, and how many of its keys are those units' */
static uint32_t setOf(uint32_t *units)
{
    static RdPipeKeyInt keys[RD_PIPELINE_CACHE_MAX];
    const uint32_t n = rd__enumerate_reachable(keys, RD_PIPELINE_CACHE_MAX);
    *units = 0;
    for (uint32_t i = 0; i < n && i < RD_PIPELINE_CACHE_MAX; i++) {
        *units += above1xOnly(keys[i].fs) ? 1u : 0u;
    }
    return n;
}

static void settings(RdSettings *st, bool enhanced)
{
    memset(st, 0, sizeof(*st));
    st->outputWidth = enhanced ? 1280 : 640;
    st->outputHeight = enhanced ? 960 : 480;
    st->aspect = 4.0f / 3.0f;
    st->sceneScale = enhanced ? 2.0f : 1.0f;
    st->preset = enhanced ? RD_PRESET_ENHANCED : RD_PRESET_ORIGINAL;
}

static void frame(void)
{
    static const uint8_t bg[4] = {16, 24, 32, 0x80};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    rd_select_list(0);
    rd_set_target(scene, scene, 512, 448, RD_TARGET_OFFSET);
    rd_clear_target(scene, bg, 1, 0);
    rd_select_list(12);
    RdPostParams p;
    memset(&p, 0, sizeof(p));
    p.src = scene;
    p.dst = rd_target(RD_TARGET_DISPLAY);
    memset(p.rgba, 0x80, 4);
    rd_post(RD_POST_REDUCTION, &p);
    rd_end_frame(0);
}

static bool start(void)
{
    RdSettings st;
    settings(&st, false);
    return rd_init(512, 448, &st, NULL);
}

static int verdict(void)
{
    const char *w = NULL;
    return rd__a1x_form_test_state(RD_A1XF_LOADS, &w);
}

/* the progress screen's calls: opened by a count of 0, closed by the total */
static uint32_t s_opens, s_ends, s_back, s_last, s_total;

static int progress(void *ctx, uint32_t done, uint32_t total)
{
    (void)ctx;
    s_opens += done == 0u && (s_last != 0u || s_total == 0u) ? 1u : 0u;
    s_back += done < s_last || (s_total != 0u && total != s_total) ? 1u : 0u;
    s_ends += done >= total ? 1u : 0u;
    s_last = done;
    s_total = total;
    return 0;
}

/* the window's crash record (rd_set_late_check_fn): the names, "-" the end */
static char s_late[256];

static void late(const char *name)
{
    const size_t at = strlen(s_late);
    snprintf(s_late + at, sizeof(s_late) - at, "%s;", name != NULL ? name : "-");
}

int main(void)
{
    word("ICO_RD_CHECKS_ONLY", "crack fill swap,lamps,soft fold,a1x,a1x forms");
    word("ICO_RD_ABOVE1X_WAIT", "0");
    if (!start()) {
        printf("SKIP: no device\n");
        return 77;
    }
    uint32_t unitsAll = 0, units1x = 0, units2x = 0;
    const uint32_t all = setOf(&unitsAll);
    CHECK(unitsAll > 0, "the whole set holds none of the units' keys");
    (void)rd_fog_selftest();
    const int want = verdict();
    CHECK(want >= 0, "the forms' check did not run at a start that has everything");
    printf("  all: %u keys, %u of the units above 1x, the forms' check %d\n", all, unitsAll, want);
    rd_shutdown();

    word("ICO_RD_ABOVE1X_WAIT", "");
    CHECK(start(), "no second start");
    const uint32_t at1x = setOf(&units1x);
    CHECK(units1x == 0, "%u pipelines of the units above 1x in the set at 1x", units1x);
    CHECK(at1x == all - unitsAll, "the set at 1x %u keys, %u less %u wanted", at1x, all, unitsAll);
    rd_precreate_pipelines(); /* as the window does after rd_init */
    (void)rd_fog_selftest();
    CHECK(verdict() == -1, "the forms' check ran at 1x (%d)", verdict());
    printf("  start: %u keys at 1x, %u of the units\n", at1x, units1x);
    rd_begin_frame();
    frame();
    CHECK(verdict() == -1, "the forms' check ran in play at 1x (%d)", verdict());

    RdSettings st;
    settings(&st, true);
    rd_set_settings(&st);
    rd_set_display_progress(progress, NULL); /* as the window does */
    rd_set_late_check_fn(late);
    CHECK(s_late[0] == '\0', "a check named before the change: %s", s_late);
    const uint32_t before = rd__pipeline_count();
    rd_begin_frame();
    const uint32_t begun = rd__pipeline_count();
    CHECK(verdict() == want, "the forms' check above 1x says %d, a whole start %d", verdict(),
          want);
    CHECK(s_opens == 1 && s_ends == 1 && s_back == 0 && s_last == s_total,
          "the progress screen: opened %u times, ended %u, went back %u times, stands at %u of %u",
          s_opens, s_ends, s_back, s_last, s_total);
    /* with them the checks a new size runs that ICO_RD_CHECKS_ONLY does not
       hold back: the fog's depth path and the shadow count under MSAA */
    CHECK(strcmp(s_late, "soft fold;a1x;a1x forms;fog;shadow count under MSAA;-;") == 0,
          "the checks named to the crash record: \"%s\"", s_late);
    (void)setOf(&units2x);
    CHECK(s_total >= units2x + 5u, "the count shown, %u, is not the pipelines and five checks",
          s_total);
    CHECK(units2x > 0 && begun >= before + units2x,
          "%u pipelines made at the change, %u the units'", begun - before, units2x);
    frame();
    CHECK(rd__pipeline_count() == begun, "the replay after the change made %u pipelines",
          rd__pipeline_count() - begun);
    printf("  above: %u pipelines made at the change, %u the units', none by the replay\n",
           begun - before, units2x);
    rd_shutdown();
    return ico_check_summary("rd_above1x_wait_test");
}
