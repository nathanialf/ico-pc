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
 *           record file or none (rd_check_kept.h)
 *   again   a change of what a verdict is judged under (the build's name in
 *           the record's key) draws again: a kept verdict is not taken
 *   start   a start at 1x, a run through more sizes than a unit keeps lines
 *           for, and a start at 1x again: the second start draws nothing in
 *           the shadow count's check
 *
 * What a check drew is the RHI's own draw count across it.  77 without a
 * device. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    int all, shut, together;
    int depth;
} s_w;

/* the progress screen's calls */
static struct {
    bool open;
    int opens, ends, back, steps, stepsAtCheck;
    uint32_t last;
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

static void watch(int what, const char *name)
{
    const int i = slot(name);
    if (what == RD_CHECK_PROGRESS_BEGIN) {
        if (s_w.depth++ == 0) {
            s_w.all++;
            s_w.shut += s_p.open ? 0 : 1;
            s_w.together += s_w.all > 1 && s_p.steps == s_p.stepsAtCheck ? 1 : 0;
            s_p.stepsAtCheck = s_p.steps;
        }
        if (i >= 0) {
            s_w.begun[i]++;
            s_w.at = drawsNow();
        }
    } else if (what == RD_CHECK_PROGRESS_END) {
        s_w.depth--;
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

static int s_named, s_namedEnd;

static void late(const char *name)
{
    s_named += name != NULL;
    s_namedEnd += name == NULL;
}

static void watchReset(void)
{
    memset(&s_w, 0, sizeof(s_w));
    memset(&s_p, 0, sizeof(s_p));
    s_named = s_namedEnd = 0;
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
    }
}

int main(int argc, char **argv)
{
    char file[600];
    snprintf(file, sizeof(file), "%s", argc > 1 ? argv[1] : "rd_display_checks_test.txt");
    (void)remove(file);
    word("ICO_CHECKS_FILE", file);
    word("ICO_RATECARD_VERSION", "test 1");
    word("ICO_RD_CHECKS_ONLY",
         "shadow count,crack fill swap,lamps,paste,const,mask,tail depth,glow box,"
         "volume pairs");
    rd_set_check_progress_fn(watch);
    if (!start(1.0f)) {
        printf("SKIP: no device\n");
        return 77;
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
    CHECK(s_named == s_w.all && s_namedEnd == 1, "%d of %d checks named, the end %d times", s_named,
          s_w.all, s_namedEnd);
    expect("the first time at 2x", 0, NR + NK, true);

    /* kept */
    change(1.0f);
    expect("1x again after its start", 0, NR + NK, false);
    change(2.0f);
    expect("2x again", 0, NR + NK, false);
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

    /* start */
    word("ICO_RD_CHECKS_ONLY", "shadow count");
    rd_shutdown();
    watchReset();
    CHECK(start(1.0f), "no second start");
    static const float kSizes[] = {1.1f, 1.2f, 1.3f, 1.4f, 1.5f, 1.6f, 1.7f, 1.8f, 1.9f};
    for (size_t i = 0; i < sizeof(kSizes) / sizeof(kSizes[0]); i++) {
        change(kSizes[i]);
        expect("a new size", 0, 1, true);
    }
    rd_shutdown();
    watchReset();
    CHECK(start(1.0f), "no third start");
    expect("the start after a run through nine sizes", 0, 1, false);
    rd_shutdown();
    (void)remove(file);
    return ico_check_summary("rd_display_checks_test");
}
