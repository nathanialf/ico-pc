/* rd_zc_judge_test.c: the zero cut's sprite check timed in play
 * (port/render/rd_zc_judge.h), pure: made-up pictures, their figures back two
 * pictures later.
 *   - the check dearer by 4.9 ms: off after 8 pairs, its line whole; cheaper:
 *     it stays; no difference but noise: it stays in 19 runs of 20
 *   - dearer by less than the noise: off in 4 runs of 5;
 *   - the saving is the GPU's: dearer on the render thread, cheaper in all: on;
 *   - the GPU the limit and spared by the check, the render thread paying more
 *     than that: on, in one trial and after five; the render thread the
 *     limit: off; a GPU of 56 or 110 ms a picture that the check spares
 *     nothing: its 10 ms of render thread found, off;
 *   - a cost at every second, fourth or eighth picture turns no check off;
 *   - the pictures' order, a record of another trial, two pictures that are no
 *     pair;
 *   - a new stage takes the last arm, is timed RD_ZCJ_START_MS into it and
 *     has its own answer; the stage come back to its own at once, timed again
 *     after RD_ZCJ_AGAIN_MS of its scenery, not before; a room that changed
 *     changes the answer;
 *   - a clock jump (a picture without times) costs its pair, nothing else;
 *   - GPU times that hold the waits for the render thread (OpenGL without a
 *     busy clock): a check that saves more GPU time than it costs is not
 *     turned off for its own time counted twice, the line says why; one that
 *     costs more than the whole span without it is; a saving seen in spite of
 *     the waits turns it on; two pictures of different kinds are no pair;
 *   - the renderer's half (rd_zc_judge_run.c): a record's figures by what its
 *     GPU times hold: the busy times of an OpenGL record that has them, its
 *     spans as such where it has none, the plain times elsewhere;
 *   - nothing timed out of the scenery, nor while not ready, nor on a device
 *     without GPU times (given up, tried again RD_ZCJ_AGAIN_MS later); a save
 *     state, the stage's end and the scenery's end end a trial with no answer;
 *   - pairs of unlike work left out; a picture shown again is in no trial;
 *   - a renderer made again forgets; after a lost device the arm stays over the
 *     renderer made again, and is timed anew there. */
#include "rd_zc_judge.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../../test/ico_check.h"
#include "rd_internal.h"

RdContext g_rd;
RdPerfRecord g_rdPerf;
static double s_now;
static char s_log[RD_ZCJ_LINE];

void rd__log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_log, sizeof(s_log), fmt, ap);
    va_end(ap);
}

double rd__now_ms(void)
{
    return s_now;
}

const RhiLimits *rhi_limits(void)
{
    static RhiLimits l;
    return &l;
}

static RdZcJudge J;
static int s_picture; /* played in all */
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
    bool waits;              /* the GPU's figures hold its waits */
    int waitsEvery;          /* those of every so many pictures do not */
    double cpuRest, gpuRest; /* the picture's other work */
    double gpuNoise;         /* the GPU's own, 0: noise */
    double stepMs;           /* from picture to picture, 0: 50 */
    int every, phase;        /* everyMs of render thread more, every so many */
    double everyMs;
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
        s_now += m->stepMs > 0.0 ? m->stepMs : 50.0;
        s_picture++;
        const bool keep = m->keepEvery && i % m->keepEvery == 1;
        const RdZcjTag tag = rd_zcj_begin(&J, m->stage, !m->menu, s_now, keep, !m->notReady);
        CHECK(!(keep && tag.trial != 0u), "a picture shown again in a trial");
        if (tag.trial) {
            s_off += tag.off;
            s_on += !tag.off;
        }
        const double cpu = (tag.off ? m->cpuWithout : m->cpuWith) + noise(m->noise) +
                           (m->every && s_picture % m->every == m->phase ? m->everyMs : 0.0);
        const double gpu = (tag.off ? m->gpuWithout : m->gpuWith) +
                           noise(m->gpuNoise > 0.0 ? m->gpuNoise : m->noise);
        RdZcjIn in = {tag,
                      !m->noTimes && !(m->jumpEvery && i % m->jumpEvery == 2),
                      cpu,
                      gpu,
                      cpu + m->cpuRest,
                      gpu + m->gpuRest,
                      m->workEvery && i % m->workEvery == 0 ? 960.0 : 480.0,
                      m->waits && !(m->waitsEvery && i % m->waitsEvery == 0)};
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

/* how many of runs end with the check off after trials answers */
static int offAfter(const Room *m, int trials, int runs)
{
    int off = 0;
    for (int r = 0; r < runs; r++) {
        fresh();
        for (int t = 0; t < trials; t++) {
            J.at[m->stage].waitMs = 0.0; /* a minute later */
            const uint32_t was = J.answers;
            for (int n = 0; n < 40 && J.answers == was; n++) {
                (void)play(m, 10);
            }
            CHECK(J.answers == was + 1u, "no answer in 400 pictures");
        }
        off += J.off;
    }
    return off;
}

/* what limits the picture */
static void checkLimit(void)
{
    /* 1.2 ms of render thread for 1.0 ms of GPU, the GPU at 28 ms */
    Room m = {.stage = 5,
              .cpuWith = 1.7,
              .gpuWith = 20.0,
              .cpuWithout = 0.5,
              .gpuWithout = 21.0,
              .cpuRest = 8.0,
              .gpuRest = 8.0,
              .stepMs = 1000.0 / 30.0};
    static const double kNoise[3] = {0.05, 0.5, 1.0};
    for (int k = 0; k < 3; k++) {
        m.noise = kNoise[k];
        const int one = offAfter(&m, 1, 200), five = offAfter(&m, 5, 200);
        printf("  the GPU the limit, noise %.2f ms: off in %d of 200 after a trial, %d after 5\n",
               m.noise, one, five);
        CHECK(one <= 6 && five <= 10, "a GPU at its limit lost its saving: %d, %d of 200", one,
              five);
    }
    fresh();
    m.noise = 0.0;
    J.off = true;
    (void)play(&m, 200);
    CHECK(!J.off && strstr(s_last, ": 8 pairs (all one way), ") != NULL &&
              strstr(s_last, ": but the GPU is the limit here and does less with it (8 of 8): "
                             "the check is on here") != NULL,
          "the refused off: %s", s_last);
    /* the same check where the render thread is the limit */
    m.cpuRest = 40.0;
    CHECK(offAfter(&m, 1, 1) == 1, "the render thread the limit: on");
    /* a handheld: 56 ms of GPU (then 110), 43 of render thread, 9 pictures a
       second, a check that spares the GPU nothing */
    static const double kCheck[4] = {10.3, 5.0, 1.7, 0.8}, kGpu[3] = {3.0, 6.0, 10.0};
    for (int g = 0; g < 2; g++) {
        for (int c = 0; c < 4; c++) {
            for (int s = 0; s < 3; s++) {
                const Room h = {.stage = 5,
                                .cpuWith = 2.0 + kCheck[c],
                                .cpuWithout = 2.0,
                                .gpuWith = 56.0,
                                .gpuWithout = 56.0,
                                .noise = 2.0,
                                .cpuRest = 31.0,
                                .gpuRest = g ? 54.0 : 0.0,
                                .gpuNoise = kGpu[s],
                                .stepMs = 110.0};
                const int off = offAfter(&h, 1, 200);
                printf("  handheld, GPU %d ms +- %.0f: a check of %.1f ms off in %d of 200\n",
                       g ? 110 : 56, kGpu[s], kCheck[c], off);
                CHECK(c != 0 || off >= 188, "10.3 ms of check found in %d of 200", off);
                CHECK(c != 1 || s != 0 || off >= 180, "5 ms of check found in %d of 200", off);
            }
        }
    }
}

/* a cost that comes back every so many pictures */
static void checkPeriodic(void)
{
    static const double kSaves[2] = {0.3, 0.05};
    for (int every = 2; every <= 8; every *= 2) {
        for (int k = 0; k < 2; k++) {
            int off = 0;
            Room m = {.stage = 5,
                      .cpuWith = 2.0 - kSaves[k],
                      .cpuWithout = 2.0,
                      .gpuWith = 2.0,
                      .gpuWithout = 2.0,
                      .noise = 0.3,
                      .every = every,
                      .everyMs = 2.0,
                      .stepMs = 1000.0 / 120.0};
            for (m.phase = 0; m.phase < every; m.phase++) {
                off += offAfter(&m, 1, 400 / every);
            }
            printf("  2 ms at one picture in %d, a check that saves %.2f ms: off in %d of 400\n",
                   every, kSaves[k], off);
            CHECK(off <= (k ? 12 : 2), "every %d: turned off in %d of 400", every, off);
        }
    }
}

/* the pictures' order, and which records make a pair */
static void checkOrder(void)
{
    fresh();
    RdZcjTag t[16];
    int n = 0;
    double now = 0.0;
    while (n < 16) {
        now += 50.0;
        const RdZcjTag g = rd_zcj_begin(&J, 5, true, now, false, true);
        if (g.trial != 0u) {
            CHECK(g.seq == (uint32_t)n && g.trial == J.serial, "place %u at %d", g.seq, n);
            t[n++] = g;
        }
    }
    char order[17] = "";
    for (int i = 0; i < 16; i++) {
        order[i] = t[i].off ? '-' : '+';
    }
    CHECK(strcmp(order, "+--+-++--++-+--+") == 0, "the order %s", order);
    RdZcjIn in = {t[0], true, 1.0, 1.0, 1.0, 1.0, 480.0, false};
    /* another trial's record is in no pair */
    in.tag.trial = t[0].trial + 1u;
    rd_zcj_collect(&J, &in);
    in.tag = t[1];
    rd_zcj_collect(&J, &in);
    CHECK(J.t.pairs == 0u, "a record of another trial made a pair");
    /* neighbours of two pairs, their arms apart (3 with, 4 without) */
    in.tag = t[3];
    rd_zcj_collect(&J, &in);
    in.tag = t[4];
    rd_zcj_collect(&J, &in);
    CHECK(J.t.pairs == 0u, "the end of a pair and the next one's start made a pair");
    /* the first of a pair and the second of a later one (2 without, 7 without
       are one arm; 0 with, 7 without are not) */
    in.tag = t[0];
    rd_zcj_collect(&J, &in);
    in.tag = t[7];
    rd_zcj_collect(&J, &in);
    CHECK(J.t.pairs == 0u, "two pairs' halves made a pair");
    in.tag = t[8];
    rd_zcj_collect(&J, &in);
    in.tag = t[9];
    rd_zcj_collect(&J, &in);
    CHECK(J.t.pairs == 1u, "a pair was not taken");
}

/* GPU times that hold its waits for the render thread */
static void checkGpuWaits(void)
{
    /* the check costs 0.5 ms and saves the GPU 0.7 of 0.9; its span with the
       check is the render thread's 1.0, waiting: the sum says 0.6 dearer */
    Room m = {.stage = 32,
              .cpuWith = 1.0,
              .gpuWith = 1.0,
              .cpuWithout = 0.5,
              .gpuWithout = 0.9,
              .waits = true};
    fresh();
    int n = play(&m, 400);
    CHECK(n == 400 && !J.off && J.answers == 1u &&
              strstr(s_last, ", the GPU's with its waits for the render thread; the median pair "
                             "0.60 ms dearer with it, 32 of 32") != NULL &&
              strstr(s_last, "not decided, the check stays on here") != NULL,
          "waits: a check that pays: %d, %s", n, s_last);
    /* the same figures without waits in them are the GPU's work: dearer */
    m.waits = false;
    fresh();
    n = play(&m, 400);
    CHECK(n < 400 && J.off && strstr(s_last, "waits") == NULL, "no waits: %s", s_last);
    /* dearer than all the GPU did without it: off as soon as ever */
    m = (Room){.stage = 32,
               .cpuWith = 5.8,
               .gpuWith = 5.8,
               .cpuWithout = 0.6,
               .gpuWithout = 0.7,
               .waits = true};
    fresh();
    n = play(&m, 100);
    CHECK(n >= 56 && n <= 60 && J.off && strstr(s_last, ": 8 pairs (all one way)") != NULL,
          "waits: a dear check: off after %d: %s", n, s_last);
    /* and back on where it saves in spite of them */
    m = (Room){.stage = 37,
               .cpuWith = 0.5,
               .gpuWith = 0.5,
               .cpuWithout = 0.2,
               .gpuWithout = 4.0,
               .waits = true};
    n = play(&m, 100);
    CHECK(n < 100 && !J.off, "waits: the GPU's saving: on after %d: %s", n, s_last);
    /* a picture of each kind: no pair (every picture's neighbour differs) */
    m.waitsEvery = 2;
    m.stage = 38;
    (void)play(&m, 100);
    CHECK(J.t.active && J.t.pairs == 0u && J.t.dropped > 0u, "two kinds made %u pairs", J.t.pairs);
}

/* n pictures through the renderer's half; r: with the check, q: without */
static void playRecords(const RdPerfRecord *with, const RdPerfRecord *without, int n)
{
    static RdPerfRecord wait[2];
    memset(wait, 0, sizeof(wait));
    rd__zcj_renderer();
    s_log[0] = '\0';
    for (int i = 0; i < n; i++) {
        s_now += 50.0;
        RdPerfRecord tag;
        memset(&tag, 0, sizeof(tag));
        rd__zcj_begin(&tag, 32, true, true, false);
        g_rdPerf.zcSprites = 0;
        rd__zcj_command(480);
        rd__zcj_end();
        RdPerfRecord r = tag.zcOff ? *without : *with;
        r.gpuValid = 1;
        r.zcTrial = tag.zcTrial;
        r.zcSeq = tag.zcSeq;
        r.zcOff = tag.zcOff;
        r.zcSprites = 480;
        r.totalMs = r.walkListMs[6] + 1.0;
        rd__zcj_collect(&wait[0]);
        wait[0] = wait[1];
        wait[1] = r;
    }
}

static void checkRecords(void)
{
    char st[200];
    /* the room of checkGpuWaits: render thread 1.0 and 0.5, spans 1.0 and 0.9 */
    RdPerfRecord a, b;
    memset(&a, 0, sizeof(a));
    a.gpuWaits = 1;
    a.walkListMs[6] = 1.0;
    a.gpuListMs[6] = 1.0;
    a.gpuMs = 1.5;
    b = a;
    b.walkListMs[6] = 0.5;
    b.gpuListMs[6] = 0.9;
    b.gpuMs = 1.4;
    playRecords(&a, &b, 400);
    (void)rd__zcj_state(st, sizeof(st));
    CHECK(strstr(st, ": on in stage 32 (its answer") != NULL &&
              strstr(s_log, "not decided, the check stays on here") != NULL,
          "records: spans: %s: %s", st, s_log);
    /* the busy clock: 0.2 and 0.9 of work, the check pays */
    a.gpuBusyValid = b.gpuBusyValid = 1;
    a.gpuBusyListMs[6] = 0.2;
    b.gpuBusyListMs[6] = 0.9;
    a.gpuBusyMs = 0.7;
    b.gpuBusyMs = 1.4;
    playRecords(&a, &b, 400);
    CHECK(strstr(s_log, "with the sprite check 1.20 ms (render thread 1.00, GPU 0.20), without it "
                        "1.40 ms (0.50, 0.90); the median pair 0.20 ms cheaper") != NULL,
          "records: busy: %s", s_log);
    /* and 0.05 and 0.1: it does not */
    a.gpuBusyListMs[6] = 0.05;
    b.gpuBusyListMs[6] = 0.1;
    playRecords(&a, &b, 400);
    CHECK(strstr(s_log, "the check is off here from now on") != NULL, "records: busy, dear: %s",
          s_log);
    /* no OpenGL: the stamps' own times */
    a.gpuWaits = b.gpuWaits = 0;
    a.gpuBusyValid = b.gpuBusyValid = 0;
    playRecords(&a, &b, 400);
    CHECK(strstr(s_log, "(render thread 1.00, GPU 1.00), without it 1.40 ms (0.50, 0.90); the "
                        "median pair 0.60 ms dearer") != NULL &&
              strstr(s_log, "the check is off here from now on") != NULL,
          "records: no waits: %s", s_log);
}

int main(void)
{
    const Room dear = {
        .stage = 32, .cpuWith = 5.8, .gpuWith = 0.3, .cpuWithout = 0.6, .gpuWithout = 0.6};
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
    CHECK(n < 90 && J.off && strstr(s_last, ", 0 left out") == NULL, "jumps: off after %d: %s", n,
          s_last);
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
    CHECK(J.off, "dear: on");
    rd_zcj_lost(&J);
    CHECK(J.off, "a lost device turned it on");
    rd_zcj_forget(&J);
    CHECK(J.off && !J.at[32].set, "the renderer after a lost device: on");
    n = play(&m, 30);
    CHECK(n == 30 && J.off && s_off + s_on == 0, "after a loss, untimed: changed at %d", n);
    m.cpuWith = 0.3; /* and timed anew there: it pays now */
    n = play(&m, 100);
    CHECK(n < 100 && !J.off && s_lines == 1, "after a loss: not timed again: %s", s_last);
    /* lost in a trial: no answer, the arm of before; a renderer made for
       another reason later begins with the check on */
    fresh();
    m = dear;
    (void)play(&m, 45);
    CHECK(J.t.active, "no trial to lose");
    rd_zcj_lost(&J);
    lines();
    CHECK(!J.t.active && !J.off && strstr(s_last, "the graphics device was lost") != NULL,
          "lost in a trial: %s", s_last);
    rd_zcj_forget(&J);
    (void)play(&m, 100);
    rd_zcj_forget(&J);
    CHECK(!J.off, "a new renderer without a loss keeps the arm");

    checkLimit();
    checkPeriodic();
    checkOrder();
    checkGpuWaits();
    checkRecords();
    return ico_check_summary("rd_zc_judge_test");
}
