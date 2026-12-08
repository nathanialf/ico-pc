/*
 * port/platform/test/gfx_trial_test.c
 *
 * Android's renderer switch by a restart of the app (gfx_trial.h): ctest
 * gfx_trial.  Each run of the app is played as the start's decision on the
 * marker the run before left:
 *
 *  - switch -> restart -> up -> Keep: the trial's renderer, the countdown,
 *    the moment loaded; Keep leaves no marker;
 *  - switch -> up -> Revert (or the countdown's end): one more start, on
 *    the renderer before, no popup;
 *  - switch -> the renderer on trial did not start: back with the popup;
 *  - switch -> the run ended in the start (a crash): the next start is on
 *    the renderer before with the popup, the moment loaded;
 *  - the run ended in the countdown: back with the popup;
 *  - from the title: no moment to load, the countdown at Options;
 *  - a stale marker (more starts than a switch makes) is dropped;
 *  - the marker's text back and forth, and texts that are not one.
 */
#include <stdio.h>
#include <string.h>

#include "gfx_trial.h"

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            failures++;                                                                            \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

/* the marker on the disc between two runs: written as text, read back;
   and the one a start read (the decision's names point into it, as
   window_gfx_restart.c keeps it for the run) */
static GfxTrial disc, readNow;

static void put(const GfxTrial *t)
{
    char text[GFX_TRIAL_TEXT];

    CHECK(gfx_trial_format(t, text, sizeof(text)) == 0, "format");
    CHECK(gfx_trial_parse(text, &disc) == 0, "parse: %s", text);
}

/* one start: the decision on the marker on the disc, and the disc after it */
static void start(GfxTrialStart *d)
{
    readNow = disc;
    gfx_trial_start(&readNow, d);
    if (d->write) {
        put(&d->next);
    } else {
        memset(&disc, 0, sizeof(disc));
    }
}

static GfxTrial asked(int origin, int haveState)
{
    GfxTrial t;

    memset(&t, 0, sizeof(t));
    t.phase = GFX_TRIAL_SWITCHING;
    snprintf(t.from, sizeof(t.from), "vulkan");
    snprintf(t.to, sizeof(t.to), "opengles");
    snprintf(t.value, sizeof(t.value), "opengles");
    t.origin = origin;
    t.haveState = haveState;
    t.askedAt = 1700000000.0;
    return t;
}

static int isB(const char *a, const char *b)
{
    return a != NULL && strcmp(a, b) == 0;
}

static void testKeep(void)
{
    GfxTrialStart d;
    GfxTrial t = asked(GFX_TRIAL_PLAY, 1);

    put(&t);
    start(&d);
    CHECK(isB(d.backend, "opengles") && d.prompt && d.loadState && !d.box,
          "the restart starts the trial with the moment and the countdown");
    CHECK(disc.phase == GFX_TRIAL_STARTING && disc.starts == 1, "STARTING written first (%s)",
          gfx_trial_phase_name(disc.phase));
    GfxTrial up = disc;
    CHECK(gfx_trial_up(&up) && up.phase == GFX_TRIAL_ON_TRIAL, "up: ON_TRIAL");
    CHECK(!gfx_trial_up(&up), "up once");
    put(&up);
    /* Keep: the marker deleted (window_gfx_trial_kept) */
    memset(&disc, 0, sizeof(disc));
    start(&d);
    CHECK(d.backend == NULL && !d.box && !d.prompt && !d.loadState, "after Keep: the config's");
}

static void testRevert(void)
{
    GfxTrialStart d;
    GfxTrial t = asked(GFX_TRIAL_PLAY, 1);

    put(&t);
    start(&d);
    GfxTrial on = disc;
    (void)gfx_trial_up(&on);
    /* Revert or the countdown's end: the moment saved again, then REVERTING */
    CHECK(gfx_trial_revert(&on, 1) && on.phase == GFX_TRIAL_REVERTING, "revert");
    put(&on);
    start(&d);
    CHECK(isB(d.backend, "vulkan") && !d.box && !d.prompt && d.loadState,
          "revert: back on vulkan at the moment, no popup");
    CHECK(disc.phase == GFX_TRIAL_NONE, "the marker read once");
    GfxTrial off = asked(GFX_TRIAL_PLAY, 1);
    CHECK(!gfx_trial_revert(&off, 1), "revert only from ON_TRIAL");
}

static void testFailedStart(void)
{
    GfxTrialStart d;
    GfxTrial t = asked(GFX_TRIAL_PLAY, 1);

    put(&t);
    start(&d);
    GfxTrial st = disc;
    CHECK(gfx_trial_failed(&st) && st.phase == GFX_TRIAL_BACK, "did not start: BACK");
    put(&st);
    start(&d);
    CHECK(isB(d.backend, "vulkan") && d.box && isB(d.failed, "opengles") && isB(d.kept, "vulkan"),
          "back on vulkan with the popup");
    CHECK(d.loadState && !d.prompt, "the moment loaded, no countdown");
}

static void testCrashAtStart(void)
{
    GfxTrialStart d;
    GfxTrial t = asked(GFX_TRIAL_PLAY, 1);

    put(&t);
    start(&d);
    /* the run ended with STARTING on the disc */
    start(&d);
    CHECK(isB(d.backend, "vulkan") && d.box && d.loadState && !d.prompt,
          "a crash in the start: vulkan, the popup, the moment");
    CHECK(disc.phase == GFX_TRIAL_NONE, "no third start on the trial");
}

static void testCrashInCountdown(void)
{
    GfxTrialStart d;
    GfxTrial t = asked(GFX_TRIAL_PLAY, 1);

    put(&t);
    start(&d);
    GfxTrial on = disc;
    (void)gfx_trial_up(&on);
    put(&on);
    start(&d);
    CHECK(isB(d.backend, "vulkan") && d.box && !d.prompt, "a crash in the countdown: back");
}

static void testTitle(void)
{
    GfxTrialStart d;
    GfxTrial t = asked(GFX_TRIAL_TITLE, 0);

    put(&t);
    start(&d);
    CHECK(isB(d.backend, "opengles") && d.prompt && !d.loadState,
          "from the title: the countdown, nothing to load");
}

static void testStale(void)
{
    GfxTrialStart d;
    GfxTrial t = asked(GFX_TRIAL_PLAY, 1);

    t.phase = GFX_TRIAL_STARTING;
    t.starts = GFX_TRIAL_MAX_STARTS;
    put(&t);
    start(&d);
    CHECK(d.backend == NULL && !d.box && !d.write && d.line != NULL, "stale: dropped");
}

static void testText(void)
{
    GfxTrial t = asked(GFX_TRIAL_PLAY, 1), u;
    char text[GFX_TRIAL_TEXT];

    snprintf(t.entry, sizeof(t.entry), "%s", "");
    CHECK(gfx_trial_format(&t, text, sizeof(text)) == 0 && gfx_trial_parse(text, &u) == 0 &&
              u.phase == t.phase && strcmp(u.from, t.from) == 0 && strcmp(u.to, t.to) == 0 &&
              strcmp(u.value, t.value) == 0 && u.entry[0] == '\0' && u.origin == t.origin &&
              u.haveState == 1 && u.askedAt == t.askedAt,
          "round trip: %s", text);
    CHECK(gfx_trial_parse("ico-pc renderer trial 2\nphase switching\n", &u) != 0 &&
              u.phase == GFX_TRIAL_NONE,
          "another version");
    CHECK(gfx_trial_parse("ico-pc renderer trial 1\nphase nonsense\nfrom vulkan\nto opengles\n",
                          &u) != 0,
          "an unknown phase");
    CHECK(gfx_trial_parse("ico-pc renderer trial 1\nphase switching\nfrom vulkan\nto ../x\n", &u) !=
              0,
          "a name that is not a renderer's");
    CHECK(gfx_trial_parse("", &u) != 0 && gfx_trial_parse(NULL, &u) != 0, "empty");
    CHECK(gfx_trial_format(&t, text, 8) != 0, "too small a buffer");
    CHECK(strcmp(gfx_trial_phase_name(GFX_TRIAL_ON_TRIAL), "on-trial") == 0, "phase words");
}

/* the trial start's way to the countdown (gfx_trial_resume_next): the
   rc4 Pixel run's order: the request made in the boot (no Main tick), the
   title's menu up some 190 ticks later, then the page */
static int step(GfxResume *r, unsigned tick, int menuUp, int page, int loaded, int failed)
{
    GfxResumeView v;

    v.tick = tick;
    v.titleMenuUp = menuUp;
    v.pageShown = page;
    v.loaded = loaded;
    v.loadFailed = failed;
    return gfx_trial_resume_next(r, &v);
}

static void testResumeTitle(void)
{
    GfxResume r;

    gfx_trial_resume_begin(&r, 0);
    CHECK(strcmp(gfx_trial_resume_word(r.step), "waiting-title") == 0, "begins waiting");
    /* the boot: the page cannot open, nothing is asked (the rc4 run asked
       here and nothing ever opened it) */
    CHECK(step(&r, 0, 0, 0, 0, 0) == GFX_RESUME_NOTHING, "nothing before the first Main tick");
    CHECK(step(&r, 1, 0, 0, 0, 0) == GFX_RESUME_ARM, "the title masked at the first tick");
    for (unsigned t = 2; t < 187; t++) {
        CHECK(step(&r, t, 0, 0, 0, 0) == GFX_RESUME_NOTHING, "the menu screens settle (%u)", t);
    }
    CHECK(r.step == GFX_RESUME_WAIT_TITLE, "still waiting for the title's menu");
    CHECK(step(&r, 187, 1, 0, 0, 0) == GFX_RESUME_OPEN, "the menu up: the page opened");
    CHECK(step(&r, 188, 1, 0, 0, 0) == GFX_RESUME_NOTHING && r.step == GFX_RESUME_WAIT_PAGE,
          "the page awaited");
    CHECK(step(&r, 190, 0, 1, 0, 0) == GFX_RESUME_START && r.step == GFX_RESUME_COUNTDOWN,
          "the page shows: the countdown");
    CHECK(step(&r, 191, 0, 1, 0, 0) == GFX_RESUME_NOTHING, "once");
}

static void testResumeLoad(void)
{
    GfxResume r;

    gfx_trial_resume_begin(&r, 1);
    CHECK(step(&r, 1, 0, 0, 0, 0) == GFX_RESUME_NOTHING, "a moment to load: the title not masked");
    CHECK(step(&r, 50, 1, 0, 0, 0) == GFX_RESUME_LOAD && r.step == GFX_RESUME_LOADING,
          "the menu up: the load");
    CHECK(step(&r, 51, 0, 0, 0, 0) == GFX_RESUME_NOTHING, "loading");
    CHECK(step(&r, 60, 0, 0, 1, 0) == GFX_RESUME_NOTHING && r.step == GFX_RESUME_WAIT_PAGE,
          "loaded: the state's page awaited");
    CHECK(step(&r, 61, 0, 1, 1, 0) == GFX_RESUME_START, "the state's page: the countdown");

    gfx_trial_resume_begin(&r, 1);
    (void)step(&r, 1, 0, 0, 0, 0);
    (void)step(&r, 50, 1, 0, 0, 0);
    CHECK(step(&r, 55, 0, 0, 0, 1) == GFX_RESUME_NOTHING && r.step == GFX_RESUME_WAIT_TITLE,
          "a failed load: back to the title's Options");
    CHECK(step(&r, 56, 0, 0, 0, 1) == GFX_RESUME_ARM, "masked");
    CHECK(step(&r, 70, 1, 0, 0, 1) == GFX_RESUME_OPEN, "then opened");
}

static void testResumeLate(void)
{
    GfxResume r;

    gfx_trial_resume_begin(&r, 0);
    (void)step(&r, 1, 0, 0, 0, 0);
    CHECK(step(&r, 2 + GFX_RESUME_TITLE_TICKS, 0, 0, 0, 0) == GFX_RESUME_START_LATE,
          "no title's menu in its limit: the countdown anyway");
    gfx_trial_resume_begin(&r, 0);
    (void)step(&r, 1, 0, 0, 0, 0);
    (void)step(&r, 10, 1, 0, 0, 0);
    CHECK(step(&r, 11 + GFX_RESUME_PAGE_TICKS, 0, 0, 0, 0) == GFX_RESUME_START_LATE,
          "no page in its limit: the countdown anyway");
}

int main(void)
{
    testResumeTitle();
    testResumeLoad();
    testResumeLate();
    testKeep();
    testRevert();
    testFailedStart();
    testCrashAtStart();
    testCrashInCountdown();
    testTitle();
    testStale();
    testText();
    printf("gfx_trial_test: %s\n", failures ? "failed" : "ok");
    return failures ? 1 : 0;
}
