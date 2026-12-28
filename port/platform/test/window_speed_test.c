/*
 * port/platform/test/window_speed_test.c
 *
 * Game speed in the window (window_speed.c), its real rule over the real
 * speed_group.c, game_speed.c and ico_start_opens_pause, with the game's two
 * switches, its streams, the audio and the mark faked here:
 *   play     the chosen speed is in force only while the player has the
 *            controls: not in a scene, a menu, a film, a load, photo mode, a
 *            Quick save, nor while a script has taken them on the play
 *            layout, the way the European and Japanese programs do it
 *            (enable_game_pause 0) and the way the 2001 previews do
 *            (scpBoyControlReadDisable alone), nor while a game over is on
 *            its way; on every disc;
 *   voice    a voice that began in play and ends by itself holds 1x until it
 *            ends; the end of a scene's voice, a loop and a hint voice do not;
 *            a new voice in the same slot counts anew; one a save state's load
 *            brought back under its pause menu counts by what comes after it;
 *   steps    the steps between paces through window_speed_more as
 *            ico_window_pace calls it, the vsyncs the audio is not given, a
 *            speed that ends in the middle of a group, a slow device's group
 *            of several periods, Original's gate with a picture under way;
 *   glue     window_host.c hands each of these what it should (a scan of its
 *            source: the calls and their order in ico_window_pace), and
 *            window_present.c a picture's own time and the periods passed.
 * CPU only.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "game_speed.h"
#include "options.h"
#include "stream_watch.h" /* ICO_AUDIO_STREAM_SLOTS */
#include "window_speed.h"

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond);                                 \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define MS 1000000ull
#define PERIOD 20000000ull

/* --- the game, the audio and the mark ------------------------------------------- */

int enable_game_pause = 1;
int scpBoyControlReadDisable;

static struct {
    unsigned int open; /* 0: nothing playing */
    int no;
} s_stream[ICO_AUDIO_STREAM_SLOTS];

static int s_dying; /* gamestate.c's rule is difficulty_knock_test's */

static int s_loops; /* the streams that play once end by themselves; this one loops */
static int s_mark = 1;
static int s_skip;
static unsigned s_skipCalls;

unsigned int ico_audio_stream_keyed(int slot, int *no)
{
    if (s_stream[slot].open != 0) {
        *no = s_stream[slot].no;
    }
    return s_stream[slot].open;
}

/* voice_bank_live.c's rule is voice_bank_test's; here: the loop and the hints */
int ico_voice_plays_once(int no)
{
    return no != s_loops && (no < 101 || no > 104);
}

int ico_gs_dying(void)
{
    return s_dying;
}

void ico_audio_host_skip_vsync(int on)
{
    s_skip = on;
    s_skipCalls++;
}

void ui_fps_set_speed(int speed)
{
    s_mark = speed;
}

/* --- the cases ------------------------------------------------------------------- */

static IcoCaptureState play(void)
{
    IcoCaptureState c;

    memset(&c, 0, sizeof(c));
    c.boy = 1;
    c.stage = 11;
    c.layout = ICO_CAPTURE_LAYOUT_PLAY;
    return c;
}

/* one pump: the speed in force after it, which the mark shows too */
static int pump(const IcoCaptureState *c, int busy)
{
    window_speed_play(c, busy);
    CHECK(s_mark == window_speed_now(), "the mark %d, the speed %d", s_mark, window_speed_now());
    return window_speed_now();
}

static void test_play(const char *disc)
{
    IcoCaptureState c = play();

    CHECK(pump(&c, 0) == 3, "%s: play", disc);
    CHECK(pump(&c, 1) == 1, "%s: a Quick save under way", disc);
    c.layout = ICO_CAPTURE_LAYOUT_SCENE;
    CHECK(pump(&c, 0) == 1, "%s: a scene", disc);
    c = play();
    c.paused = 1;
    CHECK(pump(&c, 0) == 1, "%s: the pause menu", disc);
    c = play();
    c.movie = 1;
    CHECK(pump(&c, 0) == 1, "%s: a film", disc);
    c = play();
    c.loading = 1;
    CHECK(pump(&c, 0) == 1, "%s: a load", disc);
    c = play();
    c.photo = 1;
    CHECK(pump(&c, 0) == 1, "%s: photo mode", disc);
    c = play();
    CHECK(pump(&c, 0) == 3, "%s: play again", disc);
    /* a script takes the controls and leaves the play layout: the queen's scene */
    enable_game_pause = 0;
    CHECK(pump(&c, 0) == 1, "%s: Start does not pause", disc);
    scpBoyControlReadDisable = 1;
    CHECK(pump(&c, 0) == 1, "%s: both", disc);
    enable_game_pause = 1;
    CHECK(pump(&c, 0) == 1, "%s: the controls off alone (the 2001 previews)", disc);
    scpBoyControlReadDisable = 0;
    CHECK(pump(&c, 0) == 3, "%s: the controls back", disc);
    /* a death that leaves both alone (the 2001 stone death, a fatal fall) */
    s_dying = 1;
    CHECK(pump(&c, 0) == 1, "%s: a game over on its way", disc);
    s_dying = 0;
    CHECK(pump(&c, 0) == 3, "%s: play after it", disc);
}

static void test_voice(void)
{
    IcoCaptureState c = play(), scene = play();

    scene.layout = ICO_CAPTURE_LAYOUT_SCENE;
    /* the boss room's line, started in play */
    s_stream[0].open = 1;
    s_stream[0].no = 36;
    CHECK(pump(&c, 0) == 1 && pump(&c, 0) == 1, "a voice that began in play");
    s_stream[0].open = 0;
    CHECK(pump(&c, 0) == 3, "it ended");
    /* a scene's voice that goes on into play */
    s_stream[1].open = 2;
    s_stream[1].no = 50;
    CHECK(pump(&scene, 0) == 1, "the scene");
    CHECK(pump(&c, 0) == 3, "its voice's end is no reason");
    /* another in the same slot, begun in play, counts */
    s_stream[1].open = 3;
    CHECK(pump(&c, 0) == 1, "the next open of the same stream");
    /* and holds through a scene in between */
    CHECK(pump(&scene, 0) == 1 && pump(&c, 0) == 1, "still playing");
    s_stream[1].open = 0;
    CHECK(pump(&c, 0) == 3, "over");
    /* one that begins while a script holds the controls is a scene's */
    scpBoyControlReadDisable = 1;
    s_stream[0].open = 4;
    s_stream[0].no = 60;
    CHECK(pump(&c, 0) == 1, "the queen's scene");
    scpBoyControlReadDisable = 0;
    CHECK(pump(&c, 0) == 3, "its voice's end is no reason either");
    /* music that loops, Yorda's hint */
    s_loops = 37;
    s_stream[0].open = 5;
    s_stream[0].no = 37;
    CHECK(pump(&c, 0) == 3, "a loop");
    s_stream[1].open = 6;
    s_stream[1].no = 101;
    CHECK(pump(&c, 0) == 3, "a hint voice");
    s_stream[0].open = s_stream[1].open = 0;
    CHECK(pump(&c, 0) == 3, "play");
    /* a Quick save made while a voice played, loaded: its pause menu first,
       then play or a scene */
    for (int slot = 0; slot < ICO_AUDIO_STREAM_SLOTS; slot++) {
        IcoCaptureState menu = play();

        menu.paused = 1;
        menu.layout = ico_region_cur()->layout_pause;
        s_stream[slot].open = 10 + 2 * (unsigned)slot;
        s_stream[slot].no = 36;
        CHECK(pump(&menu, 0) == 1, "slot %d: the loaded pause menu", slot);
        menu.paused = 0;
        CHECK(pump(&menu, 0) == 1, "slot %d: the menu on its way out", slot);
        CHECK(pump(&c, 1) == 1, "slot %d: a Quick save's way out", slot);
        CHECK(pump(&c, 0) == 1 && pump(&c, 0) == 1, "slot %d: its voice in play", slot);
        s_stream[slot].open = 0;
        CHECK(pump(&c, 0) == 3, "slot %d: over", slot);
        s_stream[slot].open = 11 + 2 * (unsigned)slot;
        CHECK(pump(&menu, 1) == 1 && pump(&scene, 0) == 1, "slot %d: into a scene", slot);
        CHECK(pump(&c, 0) == 3, "slot %d: the scene's voice's end", slot);
        s_stream[slot].open = 0;
        CHECK(pump(&c, 0) == 3, "slot %d: none", slot);
    }
}

/* steps of 2 ms until the pace, as ico_window_pace asks; *t the clock */
static int group(uint64_t *t, uint64_t due)
{
    int steps = 1;

    window_speed_start(*t, 0);
    *t += 2 * MS;
    while (window_speed_more(*t, due, PERIOD, 0, 0)) {
        CHECK(window_speed_quiet() && s_skip, "a further step has no vsync for the audio");
        *t += 2 * MS;
        steps++;
    }
    CHECK(!window_speed_quiet() && !s_skip, "after the group the audio has its vsync");
    CHECK(window_speed_steps() == steps, "%d steps counted, %d made", window_speed_steps(), steps);
    CHECK(window_speed_periods() == 1, "in one period, not %u", window_speed_periods());
    return steps;
}

static void test_steps(void)
{
    IcoCaptureState c = play();
    uint64_t t = 1000 * MS;

    CHECK(pump(&c, 0) == 3 && group(&t, t) == 3, "3x: three steps a pace");
    enable_game_pause = 0;
    const unsigned calls = s_skipCalls;
    CHECK(pump(&c, 0) == 1 && group(&t, t) == 1, "the script's scene: one");
    CHECK(s_skipCalls == calls, "1x never touches the audio");
    CHECK(!window_speed_pause(5 * MS) && !window_speed_grouped(), "1x: a pause waits for the pace");
    enable_game_pause = 1;
    CHECK(pump(&c, 0) == 3 && group(&t, t) == 3, "and three again");
    /* the scene begins in a group's first step: the group ends there */
    window_speed_start(t, 0);
    t += 2 * MS;
    CHECK(window_speed_more(t, t - 2 * MS, PERIOD, 0, 0), "a further step");
    CHECK(window_speed_pause(0), "a pause in a group is handed over at once");
    scpBoyControlReadDisable = 1;
    CHECK(pump(&c, 0) == 1, "the controls went in it");
    CHECK(window_speed_pause(0), "and still, the group being open");
    t += 2 * MS;
    CHECK(!window_speed_more(t, t - 4 * MS, PERIOD, 0, 0) && !s_skip, "the group ends");
    scpBoyControlReadDisable = 0;
    CHECK(pump(&c, 0) == 3, "back");
    /* a slow device: a group of several periods, one audio vsync in each of them */
    const uint64_t due = t;
    unsigned heard = 1, steps = 1;

    window_speed_start(t, 0);
    t += 15 * MS;
    while (window_speed_more(t, due, PERIOD, 0, 0)) {
        CHECK(window_speed_quiet() == s_skip, "the audio and the popups' clock together");
        heard += s_skip ? 0u : 1u;
        steps++;
        t += 15 * MS;
    }
    CHECK(window_speed_grouped(), "its frame is not held back");
    CHECK(window_speed_periods() > 1 && heard == window_speed_periods() &&
              steps > window_speed_periods() && !s_skip,
          "%u steps, %u vsyncs heard in %u periods", steps, heard, window_speed_periods());
    CHECK(window_speed_step_ns() == 15 * MS, "one step's time");
    /* Original's gate: a picture still under way holds no faster step, and at 1x
       it is asked as before */
    CHECK(window_speed_leave(0, true) && !window_speed_leave(1, true) &&
              !window_speed_leave(0, false),
          "busy: left out");
    enable_game_pause = 0;
    CHECK(pump(&c, 0) == 1 && !window_speed_leave(0, true), "1x: the gate's own rule");
    enable_game_pause = 1;
}

/* window_host.c needs SDL and a device: its calls read from its source */
static void test_glue(void)
{
    static char src[300000];
    FILE *f = fopen(ICO_WINDOW_HOST_SRC, "rb");

    CHECK(f != NULL, "%s", ICO_WINDOW_HOST_SRC);
    if (f == NULL) {
        return;
    }
    src[fread(src, 1, sizeof(src) - 1, f)] = '\0';
    fclose(f);
    CHECK(strstr(src, "capture_state(&cs);") != NULL &&
              strstr(src, "window_speed_play(&cs, ui_state_key_busy());") >
                  strstr(src, "capture_state(&cs);"),
          "the pump hands on the state it read");
    const char *pace = strstr(src, "\nvoid ico_window_pace(int hz)\n{");
    CHECK(pace != NULL, "ico_window_pace");
    if (pace == NULL) {
        return;
    }
    const char *more = strstr(pace, "if (window_speed_more(now, s_deadline, window_period_ns(hz), "
                                    "window_speed_picture_ns(),\n                          "
                                    "rd_thread_read_wait_ns())) {");
    const char *pause =
        strstr(pace, "if (s_pres.pausePendingNs && window_speed_pause(s_pres.pausePendingNs)) {");
    const char *paced = strstr(pace, "if (window_speed_grouped()) {\n        "
                                     "window_speed_paced(window_period_ns(hz));");
    const char *present = strstr(pace, "window_present_pace(hz);");
    const char *start = strstr(pace, "window_speed_start(s_pres.paceEnd - s_pres.pausePendingNs, "
                                     "rd_thread_read_wait_ns());");
    CHECK(pause != NULL && pause < more, "a rebuild's pause before the group counts its time");
    CHECK(more != NULL && paced != NULL && present != NULL && start != NULL && more < paced &&
              paced < present && present < start,
          "asked before the pace, its periods passed, the next step timed from its end");
    CHECK(strstr(src, "if (window_speed_leave(keep, busy)) {") != NULL &&
              strstr(src, "window_speed_due(s_deadline, window_period_ns(s_pres.paceHz))") !=
                  NULL &&
              strstr(src, "window_speed_shown();") != NULL && strstr(src, "window_speed_block();"),
          "Frame rate Original's gate and the 10 s line");
    /* the values are speed_group_test's; here what is measured is handed on */
    f = fopen(ICO_WINDOW_PRESENT_SRC, "rb");
    CHECK(f != NULL, "%s", ICO_WINDOW_PRESENT_SRC);
    if (f == NULL) {
        return;
    }
    src[fread(src, 1, sizeof(src) - 1, f)] = '\0';
    fclose(f);
    const char *cost = strstr(src, "\nuint64_t window_speed_picture_ns(void)\n{");
    const char *paces = strstr(src, "\nvoid window_speed_paced(Uint64 period)\n{");
    CHECK(cost != NULL && paces != NULL, "window_speed_picture_ns, window_speed_paced");
    if (cost == NULL || paces == NULL) {
        return;
    }
    const char *off = strstr(cost, "if (window_speed_now() < 2 || !rd_interpolation_active() || "
                                   "s_pres.offScreen) {\n        return 0;");
    const char *own = strstr(cost, "s_pres.cost - s_pres.lockWaitNs : 0;");
    CHECK(off != NULL && own != NULL && off < own && own < paces, "a present less its waits");
    CHECK(strstr(paces, "pace_lock_pass(&s_pres.lock, window_speed_periods() - 1u)") != NULL &&
              strstr(paces, ": s_deadline + passed;") != NULL,
          "the lock's grid and the timer's deadline pass the periods");
    CHECK(strstr(src, "s_pres.lock.onePicture = window_speed_periods() > 1u;") != NULL &&
              strstr(src, "if (window_speed_periods() > 1u) {\n        return PACE_RT_MISS;") !=
                  NULL,
          "no frame twice while the game is short of time");
    CHECK(strstr(src, ".skippedLast = window_speed_grouped() ||") != NULL &&
              strstr(src, ".heldNext = window_speed_grouped() ||") != NULL,
          "a group's frame is neither held nor skipped");
}

int main(void)
{
    IcoCaptureState c;

#ifdef _WIN32
    _putenv_s("ICO_FIXED_CLOCK", "");
#else
    unsetenv("ICO_FIXED_CLOCK");
#endif
    ico_config_reset("window_speed_test.toml", "");
    ico_opt_reload();
    /* 1x: nothing, in play or not */
    c = play();
    CHECK(pump(&c, 0) == 1, "1x");
    ico_game_speed_set(3, ICO_GAME_SPEED_BY_MENU);
    for (int i = 0; i < ico_region_count(); i++) {
        CHECK(ico_region_select(ico_region_at(i)->slug) == 0, "region row %d", i);
        test_play(ico_region_at(i)->slug);
    }
    CHECK(ico_region_select("pal") == 0, "pal");
    test_voice();
    test_steps();
    test_glue();
    ico_config_reset(NULL, NULL);
    printf("window_speed_test: %s\n", failures ? "failed" : "ok");
    return failures ? 1 : 0;
}
