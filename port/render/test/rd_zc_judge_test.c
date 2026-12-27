/* rd_zc_judge_test.c: the zero cut's sprite check timed in play
 * (port/render/rd_zc_judge.h), pure: made-up pictures, their figures back two
 * pictures later.
 *   - the check dearer by 4.9 ms: off after 8 pairs, its line whole; cheaper:
 *     it stays; no difference but noise: it stays in 19 runs of 20
 *   - dearer by less than the noise: off in 4 runs of 5;
 *   - the saving is the GPU's: dearer on the render thread, cheaper in all: on;
 *   - a new stage takes the last arm, is timed RD_ZCJ_START_MS into it and
 *     has its own answer; the stage come back to its own at once, timed again
 *     after RD_ZCJ_AGAIN_MS of its scenery, not before; a room that changed
 *     changes the answer;
 *   - a clock jump (a picture without times) costs its pair, nothing else;
 *   - nothing timed out of the scenery, nor while not ready, nor on a device
 *     without GPU times (given up, tried again RD_ZCJ_AGAIN_MS later); a save
 *     state, the stage's end and the scenery's end end a trial with no answer;
 *   - pairs of unlike work left out; a picture shown again is in no trial;
 *   - a renderer made again forgets; a lost device ends it, the arm kept. */
#include "rd_zc_judge.h"

#include <stdio.h>
#include <string.h>

#include "../../test/ico_check.h"

static RdZcJudge J;
static double s_now;
static char s_last[RD_ZCJ_LINE];
static int s_lines, s_off, s_on;
static uint32_t s_rng = 12345u;

typedef struct Room {
    int32_t stage;
    double cpuWith, gpuWith, cpuWithout, gpuWithout, noise;
    int jumpEvery; /* a picture without GPU times, every so many */
    int workEvery; /* a picture with twice the sprites */
    int keepEvery; /* a picture shown again */
    bool menu, notReady, noTimes;
} Room;

static double noise(double n)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return n * ((double)(s_rng >> 16) / 32767.5 - 1.0);
}

static void lines(void)
{
    char l[RD_ZCJ_LINE];
    while (rd_zcj_take_line(&J, l, sizeof(l))) {
        snprintf(s_last, sizeof(s_last), "%s", l);
        s_lines++;
    }
}

/* n pictures of 50 ms; the pictures drawn until the arm in force changed, n
   where it did not */
static int play(const Room *m, int n)
{
    static RdZcjIn wait[2];
    static int nWait;
    nWait = 0;
    s_lines = s_off = s_on = 0;
    s_last[0] = '\0';
    const bool was = J.off;
    int at = n;
    for (int i = 0; i < n; i++) {
        s_now += 50.0;
        const bool keep = m->keepEvery && i % m->keepEvery == 1;
        const RdZcjTag tag = rd_zcj_begin(&J, m->stage, !m->menu, s_now, keep, !m->notReady);
        CHECK(!(keep && tag.trial != 0u), "a picture shown again in a trial");
        if (tag.trial) {
            s_off += tag.off;
            s_on += !tag.off;
        }
        RdZcjIn in = {tag, !m->noTimes && !(m->jumpEvery && i % m->jumpEvery == 2),
                      (tag.off ? m->cpuWithout : m->cpuWith) + noise(m->noise),
                      (tag.off ? m->gpuWithout : m->gpuWith) + noise(m->noise),
                      m->workEvery && i % m->workEvery == 0 ? 960.0 : 480.0};
        if (nWait == 2) {
            rd_zcj_collect(&J, &wait[0]);
            wait[0] = wait[1];
            nWait = 1;
        }
        wait[nWait++] = in;
        lines();
        if (J.off != was && at == n) {
            at = i;
        }
    }
    return at;
}

static void fresh(void)
{
    rd_zcj_init(&J);
}

int main(void)
{
    const Room dear = {32, 5.8, 0.3, 0.6, 0.6, 0.0, 0, 0, 0, false, false, false};
    Room m = dear;
    /* 40 pictures to RD_ZCJ_START_MS, 16 of 8 pairs, 2 to come back */
    fresh();
    int n = play(&m, 100);
    CHECK(n >= 56 && n <= 60 && J.off, "dearer: off after %d pictures", n);
    CHECK(strcmp(s_last, "zero cut timed in play, stage 32: 8 pairs (all one way), lists 4-6 with "
                         "the sprite check 6.10 ms (render thread 5.80, GPU 0.30), without it 1.20 "
                         "ms (0.60, 0.60); the median pair 4.90 ms dearer with it, 8 of 8, 0 left "
                         "out: the check is off here from now on") == 0 &&
              s_lines == 1,
          "dearer: %d lines, %s", s_lines, s_last);
    char st[200];
    (void)rd_zcj_state_text(rd_zcj_state(&J), st, sizeof(st));
    CHECK(strcmp(st, "the sprite check timed in play: off in stage 32 (its answer; 1 "
                     "answers of 1 trials)") == 0,
          "state: %s", st);
    CHECK(rd_zcj_state_text(0u, st, sizeof(st)) == 0u && st[0] == '\0', "no state");

    /* another room, where it pays: the last arm until its own answer */
    m.stage = 37;
    m.cpuWith = 0.3, m.gpuWith = 0.4, m.cpuWithout = 0.2, m.gpuWithout = 4.0;
    n = play(&m, 100);
    CHECK(n >= 56 && n <= 60 && !J.off, "the GPU's saving: on after %d", n);
    /* back in 32: its own answer at its first picture, no trial before
       RD_ZCJ_AGAIN_MS of its scenery (1200 pictures, 42 gone) */
    m = dear;
    n = play(&m, 1100);
    CHECK(n == 0 && J.off && s_off + s_on == 0, "back: off at %d, %d timed", n, s_off + s_on);
    /* the room changed: timed again, the other answer */
    m.cpuWith = 0.5, m.gpuWith = 0.1;
    n = play(&m, 200);
    CHECK(n < 200 && !J.off && s_lines == 1, "changed: on after %d: %s", n, s_last);

    /* no difference but noise: it stays on */
    int turned = 0;
    for (int run = 0; run < 200; run++) {
        fresh();
        m = dear;
        m.cpuWith = m.cpuWithout, m.gpuWith = m.gpuWithout, m.noise = 0.5;
        turned += play(&m, 120) != 120;
    }
    CHECK(turned <= 10, "noise alone turned it off in %d runs of 200", turned);
    /* a real difference under the noise: found by the 32 pairs */
    int found = 0;
    for (int run = 0; run < 100; run++) {
        fresh();
        m.cpuWith = m.cpuWithout + 0.4;
        found += play(&m, 120) != 120;
    }
    CHECK(found >= 80, "0.4 ms under 0.5 of noise found in %d runs of 100", found);

    /* clock jumps: pairs lost, the answer all the same */
    fresh();
    m = dear;
    m.jumpEvery = 5;
    n = play(&m, 120);
    CHECK(n < 90 && J.off && !J.stopped && strstr(s_last, ", 0 left out") == NULL,
          "jumps: off after %d: %s", n, s_last);
    fresh();
    m = dear;
    m.workEvery = 5;
    n = play(&m, 120);
    CHECK(n < 90 && J.off && strstr(s_last, ", 0 left out") == NULL, "work: %d: %s", n, s_last);
    fresh();
    m = dear;
    m.keepEvery = 3;
    n = play(&m, 120);
    CHECK(n < 120 && J.off, "shown again: off after %d", n);

    /* not timed */
    fresh();
    m = dear;
    m.menu = true;
    (void)play(&m, 200);
    CHECK(s_off + s_on == 0, "a menu: %d timed", s_off + s_on);
    m = dear;
    m.notReady = true;
    (void)play(&m, 200);
    CHECK(s_off + s_on == 0 && !J.off, "not ready: %d timed", s_off + s_on);
    m = dear;
    m.noTimes = true;
    fresh();
    (void)play(&m, 1000);
    CHECK(!J.off && s_off + s_on == (int)RD_ZCJ_GIVE_UP && s_lines == 1 &&
              strstr(s_last, "no answer (too few pictures could be compared, 0 pairs"),
          "no GPU times: %d timed, %s", s_off + s_on, s_last);

    /* cut short: a save state, the stage's end, the scenery's end */
    for (int how = 0; how < 3; how++) {
        fresh();
        m = dear;
        (void)play(&m, 45);
        CHECK(J.t.active, "cut %d: no trial to cut", how);
        s_last[0] = '\0';
        if (how == 0) {
            rd_zcj_break(&J, "a save state was loaded");
            lines();
        } else {
            m.stage += how == 1;
            m.menu = how == 2;
            (void)play(&m, 1);
        }
        CHECK(!J.t.active && !J.off && strstr(s_last, "no answer (") != NULL, "cut %d: %s", how,
              s_last);
        m = dear;
        n = play(&m, 100);
        CHECK(J.off && n >= 55, "cut %d: timed again: %d", how, n);
    }

    /* a renderer made again; a lost device */
    const uint32_t serial = J.serial;
    rd_zcj_forget(&J);
    CHECK(!J.off && !J.at[32].set && J.serial == serial, "a new renderer keeps answers");
    m = dear;
    (void)play(&m, 100);
    rd_zcj_stop(&J, "the graphics device was lost");
    rd_zcj_forget(&J);
    (void)play(&m, 200);
    CHECK(s_off + s_on == 0 && !J.off, "after a lost device: %d timed", s_off + s_on);
    return ico_check_summary("rd_zc_judge_test");
}
