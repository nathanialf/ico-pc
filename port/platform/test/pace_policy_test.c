/*
 * port/platform/test/pace_policy_test.c
 *
 * The slow-present decision (pace_policy.h): the threshold, entering after 3
 * presents above it and leaving below 80 % of it, no flicker on a borderline
 * sequence, one spike changing nothing, the injector's higher threshold.
 * Resolution "auto"'s steps (testAutoResolution).  The gap between presents
 * (testPresentGap).  The vsync lock's n and alphas (testLockTable), its
 * period's sanity (testGridPeriod: n refreshes within 1 % of the game's
 * period, a display 1 % off refused); its loop is pace_loop_test's.
 * The vblank clock's laws on a synthetic display (testVblankLaws): the 1 %
 * bound on the measured refresh, and the phase law's sign (the steps
 * follow a display that moves later or earlier, a sixteenth of a refresh
 * after its vblanks).
 * The late-present skip (testLateSkip*: a whole period behind skips, with
 * or without sound, less does not; slow presents skip past the deadline;
 * never two frames in a row, the same frame again allowed; never a frame
 * already presented, never before the deadline; the vsync lock's use of it
 * is pace_loop_test's testLateSkipLock; testLateSkipLoop: the window's loop under a fake clock, a 30
 * frames a second game on 39 ms presents keeps real time with no resync and
 * every other frame at least, the one-step rule fell behind).
 * Frame rate Original's late skip (testOriginalRule: pace_original_present,
 * a whole period late at the replay's start leaves the frame out, a keep
 * frame never; testOriginalLoop: the window's Original loop under a fake
 * clock, rates per picture time: 9 to 17 ms a picture every frame presented
 * and no skip, 20 to 90 ms the game at 50 steps a second of real time,
 * about 1000 / (picture + step ms) pictures a second, no resync, and up to
 * 60 ms the audio's lead under its 120 ms bound; without the skip 30 ms ran
 * the game under its rate; a 30 frames a second game and a GPU-bound
 * replay waiting on its fence; pace_original_gate's busy arm: a frame on
 * time left out while the render thread or the submit thread is busy with
 * the picture before, a keep frame never; testOriginalSplit: the picture
 * handed over to the render thread, walks of 5-40 ms and presents of
 * 1-300 ms on the submit thread, a frame every step or every second: the
 * game at 50 steps a second within 2 %, no resync, the pictures between
 * 1000 / (present + walk + a frame interval) and 1000 / (present + walk)
 * a second, the audio's lead under its bound; the same 320 ms picture
 * replayed inside the step resyncs and runs the game under its rate).
 * The present allowance (testBudgetRule: the arm, the drop, hold, climb
 * (under the lock a probe), excuse and limits; testBudgetUnbound: the timer
 * path's start unbound, 15 presents a step never refused, a drop to max at
 * most, the GPU gate and the climb back unbound; testBudgetHitch130,
 * testBudgetSustained, testBudgetGlWait126: the reporters' sequences from
 * their logs; testBudgetLines: the window's lines word for word;
 * testBudgetProbe126: issue 126's 30 fps locks, the lock back at 60 a
 * second 120 steps after the drop whatever the GPU figure;
 * testBudgetProbeWait: a failed probe doubles the wait to 960 steps at
 * most, a probe that holds sets it back to 120; testBudgetTimerLoop: the timer path with a GPU queue,
 * nothing binds on a GPU that keeps up, back-to-back cheap presents
 * unchanged, the in-betweens dropped before a
 * step ends half a period late on one that does not, FIFO's display wait
 * excused: the whole-number allowance, vsync on or no GPU time);
 * testBudgetPaced: the timer path paced by the GPU's time, vsync off or
 * mailbox, not FIFO (the balance of GPU time within a period: 12 ms a
 * picture 83 a second, 9 ms 111, 17 ms 58, 20 ms 50, 25 ms 40, 29 ms the new
 * frames only, 1 ms not held, no timestamps as before, the late-step safety
 * net and the straight climb); testBudgetPacedLoop: the same under the fake
 * clock, no step a quarter of a period late, the GPU's queue never past a
 * period, the presents the GPU's budget; testBudgetFifo120: the FIFO
 * fallback at 120 Hz with vsync off and a GPU of 28 ms, 30 presents a
 * second, nothing armed or dropped; testBudgetDiscWait126: the disc's
 * excuse (a step late by no more than its wait for the disc and half a
 * refresh is not late: 100 ms late with 100 ms of disc wait drops nothing,
 * with none or 20 ms it drops; the edge; the timer path paced by the GPU;
 * the drop line's ", disc wait" only when the step waited).
 */
#include <stdio.h>
#include <string.h>
#include "pace_policy.h"

static int fails;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

#define MS 1000000ull
#define REFRESH (16667ull * 1000)
#define PERIOD (16683ull * 1000)

static bool feed(PaceHist *h, uint64_t ms10, bool inj)
{
    return pace_slow_present(h, ms10 * MS / 10, REFRESH, PERIOD, inj);
}

/* The window's loop over pace_auto_resolution_step: a sample
   per present at 60 a second for sec seconds, each cost ms10 tenths of a
   ms; every 2 s a step decision, a new window, the step's time kept */
static int autoRun(PaceSamples *s, uint64_t *clock, int scale, float winScale, uint64_t ms10,
                   int sec, int *steps)
{
    if (s->firstNs == 0) {
        pace_samples_reset(s, *clock);
    }
    for (int i = 0; i < sec * 60; i++) {
        *clock += 16666667ull;
        pace_samples_add(s, *clock, ms10 * MS / 10);
        if (s->lastNs - s->firstNs >= PACE_AUTO_WINDOW_NS) {
            const int next = pace_auto_resolution_step(s, scale, winScale);
            if (next != scale) {
                scale = next;
                s->lastStepNs = *clock;
                ++*steps;
            }
            pace_samples_reset(s, *clock);
        }
    }
    return scale;
}

static void testAutoResolution(void)
{
    PaceSamples s = {0};
    uint64_t clock = 1000 * MS;
    int steps = 0, scale;

    s.budgetNs = 16666667ull; /* 1/60 s: 70 % is 11.67 ms */
    /* under the budget's 70 %: never a step, however long */
    scale = autoRun(&s, &clock, 0, 2.41f, 110, 20, &steps);
    CHECK(scale == 0 && steps == 0);
    /* over it: nothing before 2 s of samples, then one step; a 2400 x 1080
       window (2.41x) goes to 2x, not 3x (larger than the window) */
    pace_samples_reset(&s, clock);
    for (int i = 0; i < 100; i++) {
        clock += 16666667ull;
        pace_samples_add(&s, clock, 14 * MS);
    }
    CHECK(pace_auto_resolution_step(&s, 0, 2.41f) == 0); /* 1.65 s */
    pace_samples_reset(&s, clock);
    steps = 0;
    scale = autoRun(&s, &clock, 0, 2.41f, 140, 2, &steps);
    CHECK(scale == 2 && steps == 1);
    /* a 4K window (4.82x): window -> 3x */
    {
        PaceSamples k = {0};
        uint64_t c = 1000 * MS;
        int n = 0;
        k.budgetNs = 16666667ull;
        CHECK(autoRun(&k, &c, 0, 4.82f, 140, 2, &n) == 3 && n == 1);
        /* then one step per 2 s: 6 s of slow presents reach 1x, no faster */
        CHECK(autoRun(&k, &c, 3, 4.82f, 140, 2, &n) == 2 && n == 2);
        CHECK(autoRun(&k, &c, 2, 4.82f, 140, 2, &n) == 1 && n == 3);
        /* the floor: 1x stays 1x */
        CHECK(autoRun(&k, &c, 1, 4.82f, 300, 10, &n) == 1 && n == 3);
    }
    /* at most one step per 2 s: a step at time t, then a full window of
       slow samples (over 2 s of them) ending under 2 s after it changes
       nothing */
    {
        PaceSamples k = {0};
        k.budgetNs = 16666667ull;
        k.lastStepNs = 10000 * MS;
        for (int i = 0; i < 66; i++) {
            pace_samples_add(&k, 8800 * MS + (uint64_t)i * 33 * MS, 20 * MS); /* to 10.945 s */
        }
        CHECK(pace_auto_resolution_step(&k, 3, 4.82f) == 3); /* 0.95 s after the step */
        pace_samples_add(&k, 12000 * MS, 20 * MS);
        CHECK(pace_auto_resolution_step(&k, 3, 4.82f) == 2); /* 2 s after it */
    }
    /* never back up: fast presents at 1x or 2x leave the scale */
    steps = 0;
    CHECK(autoRun(&s, &clock, 2, 2.41f, 10, 20, &steps) == 2 && steps == 0);
    CHECK(autoRun(&s, &clock, 1, 2.41f, 10, 20, &steps) == 1 && steps == 0);
    /* a window at 1x or below has no step below it */
    CHECK(autoRun(&s, &clock, 0, 1.0f, 300, 10, &steps) == 0 && steps == 0);
    /* under a temporal upscaler the steps act on the scene's scale, drawn at
       the window's over the ratio: no upscaler leaves the window's scale; a
       2400 x 1080 window (2.41x) at ratio 1.5 draws the scene at 1.61x, so
       the first step is 1x (2x would be above it); a 4K window (4.82x) at
       1.5 starts at 3.21x and steps to 3x, then 2x, then 1x; at ratio 3 the
       2.41x window's scene is 0.80x (drawn at 1x): no step below */
    CHECK(pace_auto_window_scale(2.41f, 0.0f) == 2.41f);
    CHECK(pace_auto_window_scale(2.41f, 1.5f) > 1.6f &&
          pace_auto_window_scale(2.41f, 1.5f) < 1.61f);
    {
        PaceSamples k = {0};
        uint64_t c = 1000 * MS;
        int n = 0;
        k.budgetNs = 16666667ull;
        CHECK(autoRun(&k, &c, 0, pace_auto_window_scale(2.41f, 1.5f), 140, 2, &n) == 1 && n == 1);
        PaceSamples q = {0};
        uint64_t cq = 1000 * MS;
        int m = 0;
        q.budgetNs = 16666667ull;
        CHECK(autoRun(&q, &cq, 0, pace_auto_window_scale(4.82f, 1.5f), 140, 2, &m) == 3 && m == 1);
        CHECK(autoRun(&q, &cq, 3, pace_auto_window_scale(4.82f, 1.5f), 140, 2, &m) == 2 && m == 2);
        PaceSamples z = {0};
        uint64_t cz = 1000 * MS;
        int o = 0;
        z.budgetNs = 16666667ull;
        CHECK(autoRun(&z, &cz, 0, pace_auto_window_scale(2.41f, 3.0f), 300, 10, &o) == 0 && o == 0);
    }
    /* a fixed 30 a second limit: its period is the budget (70 %: 23.3 ms) */
    {
        PaceSamples k = {0};
        uint64_t c = 1000 * MS;
        int n = 0;
        k.budgetNs = 33333333ull;
        CHECK(autoRun(&k, &c, 0, 2.41f, 200, 6, &n) == 0 && n == 0);
        CHECK(autoRun(&k, &c, 0, 2.41f, 250, 2, &n) == 2 && n == 1);
    }
    /* the median: one slow present in eight changes nothing */
    {
        PaceSamples k = {0};
        uint64_t c = 1000 * MS;
        k.budgetNs = 16666667ull;
        for (int i = 0; i < 160; i++) {
            c += 16666667ull;
            pace_samples_add(&k, c, i % 8 == 0 ? 40 * MS : 5 * MS);
        }
        CHECK(pace_samples_median(&k) == 5 * MS);
        CHECK(pace_auto_resolution_step(&k, 0, 2.41f) == 0);
    }
}

/* pace_present_gap: "uncapped" with vsync presents a sixteenth of a refresh
   early, in mailbox mode as under FIFO, on every platform, and never fewer
   than sixty a second whatever refresh the display reports; a limit is its
   own period, except one above the refresh in mailbox mode, which presents
   as "uncapped" does (the clamp: 120 on 60 Hz); a limit equal to the
   refresh or below it, and any limit under FIFO, keep their own;
   "uncapped" without vsync has no gap */
static void testPresentGap(void)
{
    static const struct {
        int cap;
        bool uncappedVsync, mailbox;
        uint64_t refresh, gap;
    } t[] = {
        /* 60 Hz, 90 Hz (a Steam Deck OLED), 144 Hz */
        {-1, true, true, 16666667ull, 16666667ull - 16666667ull / 16},
        {-1, true, true, 11111111ull, 11111111ull - 11111111ull / 16},
        {-1, true, true, 6944444ull, 6944444ull - 6944444ull / 16},
        /* a screen reported at 30 Hz presents as if it ran at 60 in mailbox
           mode; under FIFO a present would block, so it keeps its rate */
        {-1, true, true, 33333333ull, 16666667ull - 16666667ull / 16},
        {-1, true, false, 33333333ull, 33333333ull - 33333333ull / 16},
        {-1, true, false, 20000000ull, 20000000ull - 20000000ull / 16},
        {-1, false, true, 11111111ull, 0},
        {0, false, false, 16666667ull, 0},
        {120, false, false, 11111111ull, 8333333ull},
        {60, false, false, 6944444ull, 16666666ull},
        /* the clamp: 120 on 60 Hz in mailbox mode, once a refresh; on a
           screen reported at 30 Hz sixty a second; under FIFO 120's own */
        {120, false, true, 16666667ull, 16666667ull - 16666667ull / 16},
        {120, false, true, 33333333ull, 16666667ull - 16666667ull / 16},
        {120, false, false, 16666667ull, 8333333ull},
        /* equal (60 on 60.00, 144 on 144) or below the refresh: its own */
        {60, false, true, 16666667ull, 16666666ull},
        {144, false, true, 6944444ull, 6944444ull},
        {60, false, true, 8333333ull, 16666666ull},
    };

    for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        const uint64_t g =
            pace_present_gap(t[i].cap, t[i].uncappedVsync, t[i].mailbox, t[i].refresh);
        if (g != t[i].gap) {
            printf("FAIL present gap row %u: %llu, want %llu\n", i, (unsigned long long)g,
                   (unsigned long long)t[i].gap);
            fails++;
        }
    }
    /* a little under a refresh: never more than 16 presents in 15 refreshes,
       and a late present still leaves the next refresh a new picture */
    for (uint64_t r = 4000000ull; r <= 33333334ull; r += 1234567ull) {
        const uint64_t g = pace_present_gap(-1, true, true, r);
        const uint64_t e = r < 16666667ull ? r : 16666667ull;
        CHECK(g >= e * 15 / 16);
        CHECK(g < e);
        const uint64_t f = pace_present_gap(-1, true, false, r);
        CHECK(f >= r * 15 / 16);
        CHECK(f < r);
    }
}

/* The mode a numeric cap takes with vsync on: a cap equal to the
   refresh within 0.5 Hz takes FIFO with no timer gap; below it, mailbox
   with the cap's own gap; above it, mailbox and one present a refresh (the
   clamp; under FIFO its own gap) */
static void testCapEqualsRefresh(void)
{
    const uint64_t r6000 = 16666667ull, r5994 = 16683350ull, r120 = 8333333ull, r11988 = 8341675ull,
                   r144 = 6944444ull;

    /* equal: 60 on 60.00 and 59.94, 120 on 120.00 and 119.88, 144 on 144 */
    CHECK(pace_cap_equals_refresh(60, r6000));
    CHECK(pace_cap_equals_refresh(60, r5994));
    CHECK(pace_cap_equals_refresh(120, r120));
    CHECK(pace_cap_equals_refresh(120, r11988));
    CHECK(pace_cap_equals_refresh(144, r144));
    /* the window's rule: equal -> gap 0 (FIFO); otherwise the cap's gap */
    CHECK(pace_present_gap(-1, true, true, r6000) != 0); /* uncapped: unchanged */
    /* above the refresh: not equal; in mailbox mode one present a refresh
       (the clamp), under FIFO the cap's own gap */
    CHECK(!pace_cap_equals_refresh(144, r6000));
    CHECK(!pace_cap_equals_refresh(144, r120));
    CHECK(!pace_cap_equals_refresh(240, r144));
    CHECK(pace_cap_above_refresh(144, true, r6000) && !pace_cap_above_refresh(144, false, r6000));
    CHECK(pace_present_gap(144, false, true, r6000) == r6000 - r6000 / 16);
    CHECK(pace_present_gap(240, false, true, r144) == r144 - r144 / 16);
    CHECK(pace_present_gap(144, false, false, r6000) == 1000000000ull / 144);
    /* equal (60 on 59.94 and 60.00, 144 on a reported 143) or below: no clamp */
    CHECK(!pace_cap_above_refresh(60, true, r6000) && !pace_cap_above_refresh(60, true, r5994));
    CHECK(!pace_cap_above_refresh(144, true, (uint64_t)(1e9 / 143.0)));
    CHECK(!pace_cap_above_refresh(60, true, r120) && !pace_cap_above_refresh(0, true, r6000));
    CHECK(!pace_cap_above_refresh(-1, true, r6000) && !pace_cap_above_refresh(120, true, 0));
    /* below the refresh: 60 on 120, 59 on 60, 30 on 60 */
    CHECK(!pace_cap_equals_refresh(60, r120));
    CHECK(!pace_cap_equals_refresh(59, r6000));
    CHECK(!pace_cap_equals_refresh(30, r6000));
    CHECK(pace_present_gap(60, false, true, r120) == 16666666ull);
    /* the edges: 0.5 Hz either side of 60 still equal, a whole Hz above not */
    CHECK(pace_cap_equals_refresh(60, 1000000000ull * 2 / 119));
    CHECK(pace_cap_equals_refresh(60, 1000000000ull * 2 / 121 + 1));
    CHECK(!pace_cap_equals_refresh(60, 1000000000ull / 61));
    /* What SDL 3.4 reports on Windows (src/video/windows/SDL_windowsmodes.c
       WIN_GetRefreshRate): the mode's whole dmDisplayFrequency, except 29,
       59 and 119, which become (x + 1) * 1000 / 1001 (unless DXGI's closest
       mode gives the exact rate).  A whole report of 100 Hz or more may be
       a rate cut down (143.9 reads 143): up to 1 Hz above it equals.  Below
       100 Hz a whole report is the true rate (59 is a 59.00 Hz mode, as on
       Linux), and a cap of 60 locked to it would run the game 1.7 % slow.
         Windows mode   SDL reports        cap  locks
         59             60000/1001 59.94   60   yes
         60             60                 60   yes
         59 (true)      59                 60   no
         119            120000/1001        120  yes
         143            143                144  yes
         239            239                240  yes
         99             99                 100  no
         74             74                 75   no */
    {
        static const struct {
            uint64_t num, den;
            int cap;
            bool locks;
        } k_table[] = {
            {60000, 1001, 60, true},   {60, 1, 60, true},       {59, 1, 60, false},
            {120000, 1001, 120, true}, {143, 1, 144, true},     {239, 1, 240, true},
            {99, 1, 100, false},       {74, 1, 75, false},      {58, 1, 60, false},
            {142, 1, 144, false},      {30000, 1001, 30, true}, {59951, 1000, 60, true},
        };

        for (unsigned i = 0; i < sizeof k_table / sizeof k_table[0]; i++) {
            const uint64_t ns = 1000000000ull * k_table[i].den / k_table[i].num;

            if (pace_cap_equals_refresh(k_table[i].cap, ns) != k_table[i].locks) {
                printf("FAIL cap %d on %llu/%llu Hz: want %s\n", k_table[i].cap,
                       (unsigned long long)k_table[i].num, (unsigned long long)k_table[i].den,
                       k_table[i].locks ? "locked" : "not locked");
                fails++;
            }
        }
    }
    /* Windows reports 143.9 Hz as 143.0 and 239.8 as 239.0;
       within 1.0 Hz above a whole number, 0.5 Hz otherwise */
    CHECK(pace_cap_equals_refresh(144, (uint64_t)(1e9 / 143.0)));
    CHECK(!pace_cap_equals_refresh(144, (uint64_t)(1e9 / 142.0)));
    CHECK(pace_cap_equals_refresh(240, (uint64_t)(1e9 / 239.0)));
    CHECK(pace_cap_equals_refresh(144, (uint64_t)(1e9 / 143.9)));
    CHECK(!pace_cap_equals_refresh(144, (uint64_t)(1e9 / 143.4)));
    CHECK(pace_cap_equals_refresh(60, (uint64_t)(1e9 / 59.94)));
    CHECK(pace_cap_equals_refresh(60, (uint64_t)(1e9 / 60.0)));
    CHECK(pace_cap_equals_refresh(120, (uint64_t)(1e9 / 119.88)));
    CHECK(!pace_cap_equals_refresh(143, (uint64_t)(1e9 / 144.0)));
    /* no cap */
    CHECK(!pace_cap_equals_refresh(0, r6000));
    CHECK(!pace_cap_equals_refresh(-1, r6000));
    CHECK(!pace_cap_equals_refresh(60, 0));
}

/* The limiter's grid under a fake clock.  pace() in window_host.c loops per
   simulated vsync: a game step (stepNs, no presents), then presents due on
   the grid until the vsync's deadline; a present of a frame already shown
   that would end past the deadline is skipped.  newGrid 0 is the old
   scheduling (due at the last present's start + gap), 1 the grid. */
static double simulate(int cap, int newGrid, uint64_t stepNs, uint64_t costNs, double seconds)
{
    const uint64_t period = 16683333ull, gap = 1000000000ull / (uint64_t)cap;
    const uint64_t end = (uint64_t)(seconds * 1e9);
    uint64_t t = 1000000000ull, deadline = t, last = 0, next = 0;
    unsigned presents = 0;

    while (t < 1000000000ull + end) {
        int shown = 0;

        deadline += period;
        t += stepNs;
        for (;;) {
            const uint64_t due = newGrid ? next : (last ? last + gap : 0);

            if (shown && t + costNs > deadline) {
                break;
            }
            if (due && t < due) {
                if (due >= deadline) {
                    break;
                }
                t = due;
                continue;
            }
            last = t;
            next = pace_next_present(next, t, gap);
            t += costNs;
            presents++;
            shown = 1;
        }
        if (t < deadline) {
            t = deadline;
        }
    }
    return presents / seconds;
}

static void testLimiterGrid(void)
{
    uint64_t n = 0;

    CHECK(pace_next_present(0, 5000, 100) == 5100);
    CHECK(pace_next_present(1000, 1050, 100) == 1100); /* on the grid */
    CHECK(pace_next_present(1000, 1100, 100) == 1100); /* a gap late: still the grid */
    CHECK(pace_next_present(1000, 1101, 100) == 1201); /* more than a gap: restart */
    for (int i = 0; i < 1000; i++) {
        n = pace_next_present(n, n ? n + 30 : 1, 100); /* late by 30 every time: no drift */
    }
    CHECK(n == 1 + 100 * 1000);

    /* 4K-like costs: a 3 ms step and a 2.5 ms present up to 165 presents a
       second, a 1 ms present at 240 */
    static const int caps[] = {60, 120, 144, 165, 240};

    for (unsigned i = 0; i < sizeof(caps) / sizeof(caps[0]); i++) {
        const double g =
            simulate(caps[i], 1, 3000000ull, caps[i] > 165 ? 1000000ull : 2500000ull, 10.0);

        if (g < caps[i] - 0.5 || g > caps[i] + 0.5) {
            printf("FAIL limiter cap %d: %.2f presents/s\n", caps[i], g);
            fails++;
        }
    }
    {
        const double g = simulate(144, 1, 3000000ull, 2500000ull, 10.0);
        const double o = simulate(144, 0, 3000000ull, 2500000ull, 10.0);

        CHECK(g >= 143.5 && g <= 144.5);
        CHECK(o < 143.0); /* the old scheduling fell short */
    }
}

/* The vsync lock's n (presents a simulated vsync) for the caps a display
   runs at, under NTSC (59.94) and PAL (50); 0: no whole multiple, the
   window steps on the game's timer.  The k-th vblank's alpha after a frame
   closed (frames every two vsyncs) is k / (n * 2). */
static void testLockTable(void)
{
    static const struct {
        int cap;
        unsigned ntsc, pal;
    } t[] = {{60, 1, 0}, {120, 2, 0}, {144, 0, 0}, {240, 4, 0}, {50, 0, 1}, {100, 0, 2}};

    const uint64_t ntsc = 16683333ull, pal = 20000000ull;

    for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        const unsigned a = pace_lock_presents(t[i].cap, ntsc),
                       b = pace_lock_presents(t[i].cap, pal);

        if (a != t[i].ntsc || b != t[i].pal) {
            printf("FAIL lock n cap %d: %u/%u, want %u/%u\n", t[i].cap, a, b, t[i].ntsc, t[i].pal);
            fails++;
        }
        /* the alphas of a two-vsync frame: k / (2n), the last exactly 1 */
        const unsigned n = a ? a : b;

        for (unsigned k = 1; n && k <= 2 * n; k++) {
            CHECK(pace_lock_alpha(k, n, 2) == (float)k / (float)(2 * n));
        }
        CHECK(!n || pace_lock_alpha(2 * n, n, 2) == 1.0f);
        CHECK(!n || pace_lock_alpha(2 * n + 1, n, 2) == 1.0f); /* a late frame holds */
    }
    CHECK(pace_lock_alpha(1, 1, 2) == 0.5f);
    CHECK(pace_lock_alpha(3, 2, 2) == 0.75f);
    CHECK(pace_lock_alpha(1, 4, 2) == 0.125f);
    CHECK(pace_lock_alpha(1, 1, 3) == 1.0f / 3.0f); /* a three-vsync frame */
    CHECK(pace_lock_alpha(1, 0, 2) == 0.0f);
    CHECK(pace_lock_presents(0, ntsc) == 0);
    CHECK(pace_lock_presents(-1, ntsc) == 0);
}

/* The grid's sanity (pace_grid_period_ok): n refreshes within 1 % of the
   simulation's period, else no lock.  The display's own report decides it;
   a display 1 % or more off n simulated rates is refused. */
static void testGridPeriod(void)
{
    const uint64_t ntsc = 16683333ull, pal = 20000000ull;

    CHECK(pace_grid_period_ok(1, 16666667ull, ntsc));         /* 60.00 Hz: 0.1 % */
    CHECK(pace_grid_period_ok(1, 16683350ull, ntsc));         /* 59.94 */
    CHECK(pace_grid_period_ok(2, 8333333ull, ntsc));          /* 120 */
    CHECK(pace_grid_period_ok(2, 8341675ull, ntsc));          /* 119.88 */
    CHECK(pace_grid_period_ok(4, 1000000000ull / 239, ntsc)); /* 240 on a reported 239: 0.3 % */
    CHECK(pace_grid_period_ok(1, pal, pal));
    CHECK(pace_grid_period_ok(2, pal / 2, pal));
    /* 1 % off (rounded away): refused, either way; 0.99 % kept */
    CHECK(!pace_grid_period_ok(1, (ntsc * 101 + 99) / 100, ntsc));
    CHECK(!pace_grid_period_ok(1, ntsc * 99 / 100, ntsc));
    CHECK(pace_grid_period_ok(1, ntsc * 10099 / 10000, ntsc));
    CHECK(pace_grid_period_ok(1, ntsc * 9901 / 10000, ntsc));
    CHECK(!pace_grid_period_ok(2, ntsc * 1011 / 2000, ntsc)); /* 1.1 % */
    /* nothing to lock */
    CHECK(!pace_grid_period_ok(0, 16666667ull, ntsc));
    CHECK(!pace_grid_period_ok(1, 0, ntsc));
    CHECK(!pace_grid_period_ok(1, 16666667ull, 0));
    /* 60 on PAL's 50: no n (pace_lock_presents), and one refresh is 17 %
       off the period anyway */
    CHECK(pace_lock_presents(60, pal) == 0);
    CHECK(!pace_grid_period_ok(1, 16666667ull, pal));
}

/* A host pause (pace_lock_pause): the grid moves by it, so the next vsync
   is on time, not a resync nor a burst of steps */
static void testLockPause(void)
{
    PaceLock L;
    const uint64_t r60 = 16666667ull, ntsc = 16683333ull;

    pace_lock_reset(&L, 1, r60, ntsc, 1000000000ull, false, PACE_CLOCK_KIND_NONE);
    L.lastReturn = 1000000000ull + 100000ull;
    L.rateFirst = 1000000000ull;
    L.rateLast = 1000000000ull;
    L.pendCount = 1;
    L.pendSlot[0] = 1000000000.0;
    pace_lock_pause(&L, 140000000ull);
    CHECK(L.due == 1140000000ull);
    CHECK(L.lastReturn == 1140100000ull);
    CHECK(L.rateFirst == 1140000000ull && L.rateLast == 1140000000ull);
    CHECK(L.pendSlot[0] == 1140000000.0);
    CHECK(L.resyncs == 0 && L.droppedNs == 0);
}

/* A synthetic display for the vblank clock: vblank k at phase + k *
   period, noted exactly; presents return at once */
typedef struct Synth {
    uint64_t now;
    double phase, period;
    uint64_t k; /* the next vblank to note */
} Synth;

static uint64_t s_now(void *u)
{
    return ((Synth *)u)->now;
}

static bool s_present(void *u, float a)
{
    (void)u;
    (void)a;
    return true;
}

static void s_sleep(void *u, uint64_t ns)
{
    Synth *d = u;

    if (ns > d->now) {
        d->now = ns;
    }
}

static int s_vblank(void *u, uint64_t *ns)
{
    Synth *d = u;
    const double v = d->phase + (double)d->k * d->period;

    if (v > (double)d->now) {
        return 0;
    }
    *ns = (uint64_t)v;
    d->k++;
    return 1;
}

/* steps vsyncs, each 3 ms of work; returns the last due time */
static uint64_t synth_run(PaceLock *L, Synth *d, unsigned vsyncs)
{
    const PaceLockIo io = {d,    s_now,    s_present, s_sleep, NULL, NULL,
                           NULL, s_vblank, NULL,      NULL,    NULL, NULL};
    uint64_t due = 0;

    for (unsigned v = 0; v < vsyncs; v++) {
        due = pace_lock_vsync(L, &io, v % 2 == 0);
        d->now += 3 * MS;
    }
    return due;
}

/* the due time's offset after the vblank before it (ns) */
static double synth_offset(const Synth *d, uint64_t due)
{
    double x = (double)due - d->phase;

    return x - d->period * (double)(int64_t)(x / d->period);
}

static void testVblankLaws(void)
{
    const uint64_t rep = 16680600ull, ntsc = 16683333ull, t0 = 5000000000ull;
    PaceLock L;

    /* the measured refresh 1.5 % off the report: another output, left at
       its first use, the slot back on the report; 0.9 % off: believed,
       the slot on it */
    for (int i = 0; i < 2; i++) {
        Synth d = {t0, (double)t0 - 3e6, (double)rep * (i ? 1.009 : 1.015), 0};

        while (d.phase + (double)d.k * d.period <= (double)t0) {
            d.k++;
        }
        pace_lock_reset(&L, 1, rep, ntsc, t0, false, PACE_CLOCK_KIND_VBLANK);
        (void)synth_run(&L, &d, 3000);
        if (i == 0) {
            CHECK(L.clock == PACE_CLOCK_LEFT_PERIOD);
            CHECK(L.slotNs == (double)rep);
        } else {
            CHECK(L.clock == PACE_CLOCK_ON);
            CHECK(L.slotNs > d.period - 1.0 && L.slotNs < d.period + 1.0);
            CHECK(L.measuredNs > d.period - 1.0 && L.measuredNs < d.period + 1.0);
        }
    }
    /* the phase: vblanks 5 ms after the steps; once PACE_VB_MIN are in the
       grid moves at once to a sixteenth of a refresh after them.  Then the
       display a fifth of a ms later, then earlier: the steps follow it
       (moved later, then earlier) and sit a sixteenth after it again */
    {
        Synth d = {t0, (double)t0 + 5e6, (double)rep, 1};
        const double want = (double)rep / PACE_VB_OFFSET_DIV;
        uint64_t due;
        double moved;

        pace_lock_reset(&L, 1, rep, ntsc, t0, false, PACE_CLOCK_KIND_VBLANK);
        due = synth_run(&L, &d, PACE_VB_MIN + 4);
        CHECK(L.phaseSet && L.phaseSnaps == 1);
        CHECK(synth_offset(&d, due) > want - 1000.0 && synth_offset(&d, due) < want + 1000.0);
        due = synth_run(&L, &d, 600);
        CHECK(synth_offset(&d, due) > want - 100.0 && synth_offset(&d, due) < want + 100.0);
        /* the steps move later (nudges above 0) within 40 steps; the
           period law takes up a part of the move later (one interval 200 us
           long is in the mean) and the nudges give it back, the steps a
           sixteenth after the vblanks throughout */
        moved = L.nudgeSum;
        d.phase += 200000.0;
        (void)synth_run(&L, &d, 40);
        printf("vblank phase: a sixteenth %.1f us; the display 200 us later: the steps moved "
               "%+.1f us in 40 steps\n",
               want / 1e3, (L.nudgeSum - moved) / 1e3);
        CHECK(L.nudgeSum - moved > 150000.0 && L.nudgeSum - moved < 210000.0);
        due = synth_run(&L, &d, 600);
        CHECK(synth_offset(&d, due) > want - 10000.0 && synth_offset(&d, due) < want + 10000.0);
        /* earlier: the steps move earlier */
        moved = L.nudgeSum;
        d.phase -= 400000.0;
        (void)synth_run(&L, &d, 40);
        CHECK(L.nudgeSum - moved < -300000.0);
        due = synth_run(&L, &d, 600);
        CHECK(synth_offset(&d, due) > want - 10000.0 && synth_offset(&d, due) < want + 10000.0);
        CHECK(L.clock == PACE_CLOCK_ON && L.phaseSnaps == 1 && L.skipped == 0);
    }
}

/* The first present on a swapchain made since the last one
   (pace_first_present_pause): its cost over a refresh, once; any other
   present, or a first one within a refresh, nothing */
static void testFirstPresentPause(void)
{
    uint64_t seen = 0;
    const uint64_t r60 = 16666667ull;

    /* the first swapchain's first present (the open): within a refresh */
    CHECK(pace_first_present_pause(1, &seen, 5000000ull, r60) == 0 && seen == 1);
    /* the same swapchain: a slow present is the game's, not a pause */
    CHECK(pace_first_present_pause(1, &seen, 153400000ull, r60) == 0);
    /* a rebuild (a logged 153.4 ms first present): the excess over a refresh,
       once */
    CHECK(pace_first_present_pause(2, &seen, 153400000ull, r60) == 153400000ull - r60);
    CHECK(seen == 2);
    CHECK(pace_first_present_pause(2, &seen, 153400000ull, r60) == 0);
    /* two rebuilds before a present: one first present */
    CHECK(pace_first_present_pause(4, &seen, 20000000ull, r60) == 20000000ull - r60);
    CHECK(pace_first_present_pause(4, &seen, 20000000ull, r60) == 0 && seen == 4);
}

/* The display's intervals for the log (pace_intervals_*): one-refresh
   intervals give the mean, min and max; an early wake-up (under half a
   slot) is dropped and the next interval counts from the time before it;
   2 and 3 slots count as that many refreshes and late; 4 slots is missed
   and out of the mean; the reset keeps last.  pace_ppm's sign: a longer
   measured refresh than the report is positive.  pace_shown_add: repeats
   from refreshes past pictures, a count that goes back and a long gap
   start again. */
static void testIntervals(void)
{
    const uint64_t slot = 16680600ull;
    PaceIntervals s = {0};
    uint64_t t = 1000 * MS;

    CHECK(pace_intervals_mean(&s) == 0.0);
    pace_intervals_add(&s, t, slot); /* the first time: no interval */
    CHECK(s.intervals == 0 && s.n == 0 && s.last == t);
    for (int i = 0; i < 10; i++) {
        t += slot + (i % 2 ? 100000ull : 0ull) - 50000ull; /* 16.6306 and 16.7306 */
        pace_intervals_add(&s, t, slot);
    }
    CHECK(s.intervals == 10 && s.n == 10 && s.late == 0 && s.missed == 0);
    CHECK(s.min == slot - 50000ull && s.max == slot + 50000ull);
    CHECK(pace_intervals_mean(&s) > (double)slot - 1.0 && pace_intervals_mean(&s) < slot + 1.0);
    /* an early wake-up 3 ms after the last: dropped, last stays */
    pace_intervals_add(&s, t + 3 * MS, slot);
    CHECK(s.intervals == 10 && s.last == t);
    t += slot;
    pace_intervals_add(&s, t, slot);
    CHECK(s.intervals == 11 && s.n == 11 && s.late == 0);
    /* two slots: late, two refreshes; three: late, three */
    t += 2 * slot;
    pace_intervals_add(&s, t, slot);
    CHECK(s.intervals == 12 && s.n == 13 && s.late == 1 && s.missed == 0);
    t += 3 * slot + 2 * MS;
    pace_intervals_add(&s, t, slot);
    CHECK(s.intervals == 13 && s.n == 16 && s.late == 2 && s.missed == 0);
    CHECK(s.max == 3 * slot + 2 * MS);
    /* four slots (a pause): late and missed, not in the mean */
    const double sum = s.sum;

    t += 4 * slot;
    pace_intervals_add(&s, t, slot);
    CHECK(s.intervals == 14 && s.n == 16 && s.late == 3 && s.missed == 1 && s.sum == sum);
    /* 1.4 slots is one refresh, 1.5 is late */
    t += slot * 14 / 10;
    pace_intervals_add(&s, t, slot);
    CHECK(s.n == 17 && s.late == 3);
    t += slot * 3 / 2;
    pace_intervals_add(&s, t, slot);
    CHECK(s.n == 19 && s.late == 4);
    /* a time that went back: a new start, no interval */
    pace_intervals_add(&s, t - MS, slot);
    CHECK(s.intervals == 16 && s.last == t - MS);
    /* the reset keeps last: the next interval counts */
    t -= MS;
    pace_intervals_reset(&s);
    CHECK(s.n == 0 && s.intervals == 0 && s.late == 0 && s.min == 0 && s.max == 0);
    CHECK(s.last == t);
    pace_intervals_add(&s, t + slot, slot);
    CHECK(s.n == 1 && s.min == slot && pace_intervals_mean(&s) == (double)slot);

    /* ppm: 59.940 Hz measured against 59.951 reported: about +183 ppm (the
       grid on the report runs faster); 60.000 against it: negative */
    {
        const double rep = 1e9 / 59.951;
        const double p = pace_ppm(1e9 / 59.940, rep);
        const double q = pace_ppm(1e9 / 60.0, rep);

        CHECK(p > 180.0 && p < 186.0);
        CHECK(q < -810.0 && q > -820.0);
        CHECK(pace_ppm(0.0, rep) == 0.0 && pace_ppm(rep, 0.0) == 0.0);
        CHECK(pace_ppm(rep, rep) == 0.0);
    }

    /* the pictures shown */
    {
        PaceShown d = {0};

        pace_shown_add(&d, 100, 1000); /* the first sample */
        CHECK(d.have && d.shown == 0 && d.refreshes == 0 && d.repeats == 0);
        pace_shown_add(&d, 101, 1001);
        pace_shown_add(&d, 101, 1001); /* nothing new: nothing */
        pace_shown_add(&d, 102, 1002);
        CHECK(d.shown == 2 && d.refreshes == 2 && d.repeats == 0);
        pace_shown_add(&d, 103, 1004); /* a picture shown twice */
        CHECK(d.shown == 3 && d.refreshes == 4 && d.repeats == 1);
        pace_shown_add(&d, 106, 1007); /* three a refresh apart, sampled late */
        CHECK(d.shown == 6 && d.refreshes == 7 && d.repeats == 1);
        pace_shown_add(&d, 108, 1008); /* more pictures than refreshes: no repeat */
        CHECK(d.shown == 8 && d.refreshes == 8 && d.repeats == 1);
        /* a new swapchain: the counts go back, a new start */
        pace_shown_add(&d, 2, 1010);
        CHECK(d.resets == 1 && d.shown == 8 && d.refreshes == 8);
        pace_shown_add(&d, 3, 1012);
        CHECK(d.shown == 9 && d.refreshes == 10 && d.repeats == 2);
        /* a gap past PACE_SHOWN_GAP refreshes: a new start */
        pace_shown_add(&d, 4, 1012 + PACE_SHOWN_GAP + 1);
        CHECK(d.resets == 2 && d.shown == 9 && d.repeats == 2);
        pace_shown_add(&d, 5, 1012 + PACE_SHOWN_GAP + 2);
        CHECK(d.shown == 10 && d.repeats == 2 && d.resets == 2);
    }
}

/* the late-present skip: pace_late_skip's arguments (newFrame,
   skippedLast, paceSlow, now, deadline, period); times in ms past a
   deadline at 100 ms */
static PaceSkip skipAt(bool newFrame, bool skippedLast, bool slow, uint64_t pastMs10)
{
    const uint64_t deadline = 100 * MS;

    return pace_late_skip(newFrame, skippedLast, slow, deadline + pastMs10 * MS / 10, deadline,
                          PERIOD);
}

/* late: the next step a whole period (16.683 ms) or more behind its due
   time skips without slow presents and whatever the audio queue holds (the
   device's clock keeps none); less than a period behind does not */
static void testLateSkipLate(void)
{
    CHECK(skipAt(true, false, false, 167) == PACE_SKIP_LATE);
    CHECK(skipAt(true, false, false, 500) == PACE_SKIP_LATE);
    CHECK(skipAt(true, false, false, 166) == PACE_SKIP_NONE);
    CHECK(skipAt(true, false, false, 0) == PACE_SKIP_NONE);
    /* exactly a period behind is late */
    CHECK(pace_late_skip(true, false, false, 100 * MS + PERIOD, 100 * MS, PERIOD) ==
          PACE_SKIP_LATE);
    CHECK(pace_late_skip(true, false, false, 100 * MS + PERIOD - 1, 100 * MS, PERIOD) ==
          PACE_SKIP_NONE);
    /* late and slow: named late */
    CHECK(skipAt(true, false, true, 200) == PACE_SKIP_LATE);
    /* no period: never late */
    CHECK(pace_late_skip(true, false, false, 500 * MS, 100 * MS, 0) == PACE_SKIP_NONE);
}

/* slow: past the deadline by less than a period, presents slow */
static void testLateSkipSlow(void)
{
    CHECK(skipAt(true, false, true, 0) == PACE_SKIP_SLOW);
    CHECK(skipAt(true, false, true, 100) == PACE_SKIP_SLOW);
    CHECK(skipAt(true, false, false, 100) == PACE_SKIP_NONE);
}

/* never two frames in a row; the same frame again is not two */
static void testLateSkipNeverTwice(void)
{
    /* the frame after a skipped one is presented, late or slow */
    CHECK(skipAt(true, true, true, 500) == PACE_SKIP_NONE);
    CHECK(skipAt(true, true, false, 500) == PACE_SKIP_NONE);
    CHECK(skipAt(true, true, true, 0) == PACE_SKIP_NONE);
    /* pace_skipped_last: frame 7 skipped, no present since */
    CHECK(!pace_skipped_last(false, 7, 7));
    CHECK(!pace_skipped_last(false, 7, 8));
    CHECK(!pace_skipped_last(true, 7, 7)); /* frame 7 still the newest: it may stay skipped */
    CHECK(pace_skipped_last(true, 7, 8));  /* frame 8 closed: it is presented */
    /* a new frame every step, always late: every other one presented */
    {
        bool open = false;
        uint32_t skipped = 0;
        int skips = 0;

        for (uint32_t f = 1; f <= 10; f++) {
            if (skipAt(true, pace_skipped_last(open, skipped, f), false, 400) != PACE_SKIP_NONE) {
                open = true;
                skipped = f;
                skips++;
            } else {
                open = false; /* presented */
            }
        }
        CHECK(skips == 5);
    }
}

static void testLateSkipPresentedFrame(void)
{
    /* a frame already presented is never skipped here (the paths below
       leave it) */
    CHECK(skipAt(false, false, true, 500) == PACE_SKIP_NONE);
    CHECK(skipAt(false, false, false, 500) == PACE_SKIP_NONE);
    CHECK(skipAt(false, false, true, 0) == PACE_SKIP_NONE);
}

static void testLateSkipBeforeDeadline(void)
{
    /* before the deadline a new frame is presented, slow or not */
    CHECK(pace_late_skip(true, false, true, 99 * MS, 100 * MS, PERIOD) == PACE_SKIP_NONE);
    CHECK(pace_late_skip(true, false, false, 99 * MS, 100 * MS, PERIOD) == PACE_SKIP_NONE);
    CHECK(pace_late_skip(true, false, true, 0, 100 * MS, PERIOD) == PACE_SKIP_NONE);
}

/* window_host.c pace's timer path under a fake clock (a cap of 60 in
   mailbox mode on a 120 Hz display, no lock): `steps` simulation steps of
   stepNs each, a game frame closing every `every` steps, each present
   costing presentNs; the lag dropped past 100 ms (RESYNC_NS).  The rule:
   pace_late_skip with pace_skipped_last (SKIP_RULE_NOW), with a skip flag
   only a present clears, so a frame stays skipped for one step at most
   (SKIP_RULE_ONE_STEP, the rule before), or without the late arm (period
   0: SKIP_RULE_NO_LATE, the slow arm alone, as with the audio's arm inert
   on the device's clock) */
enum { SKIP_RULE_NOW, SKIP_RULE_ONE_STEP, SKIP_RULE_NO_LATE };

typedef struct SkipRun {
    unsigned frames, presents, late, slow, resyncs;
    unsigned unshownRun; /* the most frames in a row never presented */
} SkipRun;

static SkipRun skipLoop(unsigned steps, unsigned every, uint64_t stepNs, uint64_t presentNs,
                        int rule)
{
    const uint64_t refresh = 8333333ull, gap = 16666667ull, resyncNs = 100 * MS;
    PaceHist h = {0};
    SkipRun r = {0};
    uint64_t t = 0, deadline = 0, next = 0;
    uint32_t frame = 0, presented = 0, skipFrame = 0;
    bool skipOpen = false, slow = false;

    for (unsigned k = 0; k < steps; k++) {
        t += stepNs;
        if (k % every == 0) {
            frame++;
            r.frames++;
        }
        deadline += PERIOD;
        for (;;) {
            const bool newFrame = presented != frame;
            const bool last = rule == SKIP_RULE_ONE_STEP
                                  ? skipOpen
                                  : pace_skipped_last(skipOpen, skipFrame, frame);
            const PaceSkip why = pace_late_skip(newFrame, last, slow, t, deadline,
                                                rule == SKIP_RULE_NO_LATE ? 0 : PERIOD);

            if (why != PACE_SKIP_NONE) {
                skipOpen = true;
                skipFrame = frame;
                r.late += why == PACE_SKIP_LATE;
                r.slow += why == PACE_SKIP_SLOW;
                break;
            }
            if (!newFrame && (t >= deadline || slow || t + presentNs > deadline)) {
                t = t < deadline ? deadline : t;
                break;
            }
            if (next != 0 && t < next) {
                if (next >= deadline) {
                    t = t < deadline ? deadline : t;
                    break;
                }
                t = next;
                continue;
            }
            {
                const uint64_t start = t;

                t += presentNs;
                slow = pace_slow_present(&h, presentNs, refresh, PERIOD, false);
                if (newFrame && frame - presented - 1 > r.unshownRun) {
                    r.unshownRun = frame - presented - 1;
                }
                presented = frame;
                skipOpen = false;
                r.presents++;
                next = pace_next_present(next, start, gap);
            }
        }
        if (t > deadline && t - deadline > resyncNs) {
            r.resyncs++;
            deadline = t;
        }
    }
    return r;
}

/* the loop: a 30 frames a second game on a renderer whose presents take
   39 ms (a GPU-bound phone at 2x: two steps and a present are 44 ms against
   33.4) keeps real time by leaving frames unpresented, never two in a row;
   the rule that skipped a frame for one step only presented every frame
   and fell behind until the pacer dropped the lag.  At 60 frames a second
   with 20 ms presents (not slow) the late arm alone keeps real time, and
   without it the game falls behind.  A fast renderer never skips. */
static void testLateSkipLoop(void)
{
    const uint64_t step = 2400000ull;
    SkipRun r = skipLoop(600, 2, step, 39 * MS, SKIP_RULE_NOW);
    SkipRun old = skipLoop(600, 2, step, 39 * MS, SKIP_RULE_ONE_STEP);

    CHECK(r.resyncs == 0);
    CHECK(r.unshownRun == 1);
    CHECK(r.presents < r.frames && r.presents >= r.frames / 2);
    CHECK(r.late > 0 && r.slow > 0);
    CHECK(old.presents == old.frames && old.resyncs > 0);
    printf("pace_policy_test: 30 fps, 39 ms presents: %u of %u frames presented, %u late and %u "
           "slow skips, %u resyncs (skipped for one step only: %u presented, %u resyncs)\n",
           r.presents, r.frames, r.late, r.slow, r.resyncs, old.presents, old.resyncs);

    r = skipLoop(600, 1, step, 20 * MS, SKIP_RULE_NOW);
    old = skipLoop(600, 1, step, 20 * MS, SKIP_RULE_NO_LATE);
    CHECK(r.resyncs == 0 && r.unshownRun == 1 && r.slow == 0 && r.late > 0);
    CHECK(old.resyncs > 0 && old.presents == old.frames);
    printf("pace_policy_test: 60 fps, 20 ms presents: %u of %u frames presented, %u late skips, "
           "%u resyncs (without the late arm: %u presented, %u resyncs)\n",
           r.presents, r.frames, r.late, r.resyncs, old.presents, old.resyncs);

    r = skipLoop(600, 2, step, 5 * MS, SKIP_RULE_NOW);
    CHECK(r.late == 0 && r.slow == 0 && r.resyncs == 0 && r.unshownRun == 0);
}

/* pace_original_ask, not a keep frame, no read waits: the job's end alone */
static PaceOrig ask_ended(PaceOrigAsk *a, bool busy, uint64_t nowNs, uint64_t dueNs, uint64_t p,
                          uint64_t readsAgoNs, uint64_t endedAgoNs)
{
    return pace_original_ask(a, false, busy, nowNs, dueNs, p, readsAgoNs, endedAgoNs, 0);
}

/* Frame rate Original's late skip (pace_original_present): the frame is
   left out when, at the point its replay starts, the step is a whole period
   or more past its due time; a keep frame is always drawn; the pacer not
   started (due 0) presents */
static void testOriginalRule(void)
{
    const uint64_t p = 20 * MS, due = 1000 * MS;

    CHECK(pace_original_present(false, due - MS, due, p));      /* early */
    CHECK(pace_original_present(false, due, due, p));           /* on time */
    CHECK(pace_original_present(false, due + 10 * MS, due, p)); /* half a period */
    CHECK(pace_original_present(false, due + p - 1, due, p));
    CHECK(!pace_original_present(false, due + p, due, p)); /* a whole period */
    CHECK(!pace_original_present(false, due + 90 * MS, due, p));
    CHECK(pace_original_present(true, due + 90 * MS, due, p)); /* a keep frame */
    CHECK(pace_original_present(false, 5000 * MS, 0, p));      /* not started */
    CHECK(pace_original_present(false, due + PERIOD - 1, due, PERIOD));
    CHECK(!pace_original_present(false, due + PERIOD, due, PERIOD));
    /* pace_original_gate: the same late arm, and with the render thread
       busy with the picture before a frame on time is left out too; a keep
       frame never (it waits for the picture before) */
    CHECK(pace_original_gate(false, false, due + 10 * MS, due, p) == PACE_ORIG_PRESENT);
    CHECK(pace_original_gate(false, true, due + 10 * MS, due, p) == PACE_ORIG_BUSY);
    CHECK(pace_original_gate(false, true, due - MS, due, p) == PACE_ORIG_BUSY);
    CHECK(pace_original_gate(false, false, due + p, due, p) == PACE_ORIG_LATE);
    CHECK(pace_original_gate(false, true, due + p, due, p) == PACE_ORIG_LATE);
    CHECK(pace_original_gate(true, true, due + 90 * MS, due, p) == PACE_ORIG_PRESENT);
    CHECK(pace_original_gate(true, false, due + 90 * MS, due, p) == PACE_ORIG_PRESENT);
    CHECK(pace_original_gate(false, true, 5000 * MS, 0, p) == PACE_ORIG_BUSY);
    CHECK(pace_original_gate(false, false, 5000 * MS, 0, p) == PACE_ORIG_PRESENT);
    {
        /* pace_original_ask: a frame shown at 100 ms, then a tick of 8 ms
           (the pace slept 5 of the 23 to the next close, 10 of them in the
           wait for the reads): a busy picture whose reads ended under 8 ms
           ago is asked about again, the step not a period late */
        PaceOrigAsk a;

        memset(&a, 0, sizeof a);
        CHECK(pace_original_ask(&a, false, false, 100 * MS, 100 * MS, p, UINT64_MAX, UINT64_MAX,
                                0) == PACE_ORIG_PRESENT);
        pace_original_slept(&a, 5 * MS);
        CHECK(pace_original_ask(&a, false, true, 123 * MS, 120 * MS, p, 0, UINT64_MAX, 10 * MS) ==
              PACE_ORIG_WAIT);
        CHECK(a.tickNs == 8 * MS);
        CHECK(pace_original_ask(&a, false, true, 130 * MS, 120 * MS, p, 7 * MS, UINT64_MAX,
                                10 * MS) == PACE_ORIG_WAIT);
        PaceOrigAsk b = a, c = a, d = a, e = a;
        e.firstNs = 0;
        /* it ended: shown, the wait counted */
        CHECK(pace_original_ask(&b, false, false, 130 * MS, 120 * MS, p, 7 * MS, UINT64_MAX,
                                10 * MS) == PACE_ORIG_PRESENT &&
              b.waited == 1 && b.waitedNs == 7 * MS);
        /* its reads' end a tick ago: left out, as before */
        CHECK(pace_original_ask(&c, false, true, 131 * MS, 120 * MS, p, 8 * MS, UINT64_MAX,
                                10 * MS) == PACE_ORIG_BUSY);
        /* the step a period late first: the picture before's doing, the close
           was on time (the GPU-bound hint counts it).  Its first ask that
           late already: the step's */
        CHECK(pace_original_ask(&d, false, true, 120 * MS + p, 120 * MS, p, 7 * MS, UINT64_MAX,
                                10 * MS) == PACE_ORIG_BUSY);
        CHECK(pace_original_ask(&e, false, true, 120 * MS + p, 120 * MS, p, 7 * MS, UINT64_MAX,
                                10 * MS) == PACE_ORIG_LATE);
        /* a keep frame and a pacer not started never wait */
        CHECK(pace_original_ask(&a, true, true, 130 * MS, 120 * MS, p, 0, UINT64_MAX, 10 * MS) ==
              PACE_ORIG_PRESENT);
        pace_original_slept(&a, 0);
        CHECK(pace_original_ask(&a, false, true, 160 * MS, 0, p, 0, UINT64_MAX, 10 * MS) ==
              PACE_ORIG_BUSY);
    }
    {
        /* the room of a frame: shown at 100 ms (due then, a frame of 2
           periods), its reads ended at 118, a tick of 8 ms.  The next close
           may be 40 - 18 ms late with the one after it on time, so a busy
           picture is asked about again until the step is a period late; with
           reads of 35 ms only 5 ms; after a load (due far later) not at all */
        PaceOrigAsk a;

        memset(&a, 0, sizeof a);
        CHECK(pace_original_ask(&a, false, false, 100 * MS, 100 * MS, p, UINT64_MAX, UINT64_MAX,
                                0) == PACE_ORIG_PRESENT);
        pace_original_slept(&a, 32 * MS);
        PaceOrigAsk b = a, c = a;
        pace_original_slept(&b, 4 * MS);
        CHECK(pace_original_ask(&a, false, true, 140 * MS, 140 * MS, p, 22 * MS, UINT64_MAX, 0) ==
              PACE_ORIG_WAIT);
        CHECK(a.tickNs == 8 * MS && a.roomNs == 2 * p - 18 * MS);
        CHECK(pace_original_ask(&a, false, true, 159 * MS, 140 * MS, p, 41 * MS, UINT64_MAX, 0) ==
              PACE_ORIG_WAIT);
        CHECK(pace_original_ask(&a, false, true, 140 * MS + p, 140 * MS, p, 42 * MS, UINT64_MAX,
                                0) == PACE_ORIG_BUSY);
        CHECK(pace_original_ask(&b, false, true, 144 * MS, 140 * MS, p, 9 * MS, UINT64_MAX, 0) ==
              PACE_ORIG_WAIT);
        CHECK(b.roomNs == 5 * MS);
        CHECK(pace_original_ask(&b, false, true, 145 * MS, 140 * MS, p, 10 * MS, UINT64_MAX, 0) ==
              PACE_ORIG_BUSY);
        CHECK(pace_original_ask(&c, false, true, 400 * MS, 400 * MS, p, 282 * MS, UINT64_MAX, 0) ==
              PACE_ORIG_BUSY);
        CHECK(c.roomNs == 0);
    }
    {
        /* the last ended job's length: shown at 100 ms and ended at 155, so
           55 ms, taken as the next frame is shown (at 180).  The one after,
           asked about from 220 ms (due then), may wait for 18 (22 of reads):
           a job of 55 ends at 235, in the wait; one of 60 past it, and the
           close does not wait at all */
        for (int k = 0; k < 2; k++) {
            const uint64_t job = (k == 0 ? 55 : 60) * MS;
            PaceOrigAsk a;

            memset(&a, 0, sizeof a);
            CHECK(ask_ended(&a, false, 100 * MS, 100 * MS, p, UINT64_MAX, UINT64_MAX) ==
                      PACE_ORIG_PRESENT &&
                  a.jobNs == 0);
            pace_original_slept(&a, 72 * MS);
            CHECK(ask_ended(&a, false, 180 * MS, 180 * MS, p, 58 * MS, 80 * MS - job) ==
                      PACE_ORIG_PRESENT &&
                  a.jobNs == job);
            pace_original_slept(&a, 32 * MS);
            CHECK(ask_ended(&a, true, 220 * MS, 220 * MS, p, 18 * MS, UINT64_MAX) ==
                  (k == 0 ? PACE_ORIG_WAIT : PACE_ORIG_BUSY));
            CHECK(a.roomNs == (k == 0 ? 18 * MS : 0));
            /* a keep frame shown over the busy one: its length is not known */
            PaceOrigAsk b = a;
            CHECK(pace_original_ask(&b, true, true, 220 * MS, 220 * MS, p, 18 * MS, 90 * MS, 0) ==
                      PACE_ORIG_PRESENT &&
                  b.jobNs == 0);
        }
    }
    {
        /* the GPU stays fed without this close's picture: not waited for.
           Shown at 140 ms, reads of 18, a job of `job`; the next close at 180,
           frames of 40.  The close after's picture is at the GPU by 180 + 40
           + 18 + rest, and 1 ms is left; the GPU goes on to the job's end +
           gpu, unless the job held its own GPU work (18 + 0.9 gpu or more) */
        static const struct {
            unsigned job, gpu;
            int rest;
            bool waits;
        } fed[] = {
            {45, 54, 0, false},  /* work to 239: fed */
            {45, 53, 0, true},   /* to 238: dry */
            {45, 54, 1, true},   /* the next picture 1 ms later: dry */
            {45, 53, -1, false}, /* less a wait inside its reads: fed */
            {60, 47, 0, false},  /* 60 is under 18 + 42.3 */
            {60, 46, 0, true},   /* over 18 + 41.4: its own GPU work, idle after */
            {45, 0, 0, true},    /* the GPU's time not known */
            {0, 54, 0, true},    /* the job's length not known */
        };

        for (unsigned i = 0; i < sizeof fed / sizeof fed[0]; i++) {
            const uint64_t job = fed[i].job * MS;
            PaceOrigAsk a;

            memset(&a, 0, sizeof a);
            CHECK(ask_ended(&a, false, 60 * MS, 60 * MS, p, UINT64_MAX, UINT64_MAX) ==
                  PACE_ORIG_PRESENT);
            pace_original_slept(&a, 72 * MS);
            CHECK(ask_ended(&a, false, 140 * MS, 140 * MS, p, 62 * MS,
                            job != 0 ? 80 * MS - job : UINT64_MAX) == PACE_ORIG_PRESENT &&
                  a.jobNs == job);
            pace_original_slept(&a, 32 * MS);
            pace_original_gpu(&a, fed[i].gpu * MS, fed[i].rest * (int64_t)MS);
            CHECK(ask_ended(&a, true, 180 * MS, 180 * MS, p, 22 * MS, UINT64_MAX) ==
                  (fed[i].waits ? PACE_ORIG_WAIT : PACE_ORIG_BUSY));
            CHECK(a.roomNs == (fed[i].waits ? 22 * MS : 0));
        }
    }
    {
        /* a display change of 3 s behind its progress screen in a tick of
           8 ms: the due time moves by it, so the close after it is shown and
           not left out as late, and the tick measured is still 8 ms */
        const uint64_t due = 120 * MS, change = 3000 * MS, now = due + change + 4 * MS;
        PaceOrigAsk a;

        memset(&a, 0, sizeof a);
        CHECK(pace_original_ask(&a, false, false, 116 * MS, due, p, UINT64_MAX, UINT64_MAX, 0) ==
              PACE_ORIG_PRESENT);
        CHECK(pace_original_gate(false, false, now, due, p) == PACE_ORIG_LATE);
        const uint64_t pause = pace_change_pause(change, now - due);
        CHECK(pause == change);
        pace_original_slept(&a, change);
        PaceOrigAsk b = a;
        CHECK(pace_original_ask(&a, false, false, now, due + pause, p, UINT64_MAX, UINT64_MAX, 0) ==
                  PACE_ORIG_PRESENT &&
              a.waited == 0);
        CHECK(pace_original_ask(&b, false, true, now, due + pause, p, 7 * MS, UINT64_MAX, 0) ==
              PACE_ORIG_WAIT);
        CHECK(b.tickNs == 8 * MS);
        CHECK(pace_original_ask(&b, false, true, now + MS, due + pause, p, 8 * MS, UINT64_MAX, 0) ==
              PACE_ORIG_BUSY);
        /* a change that ended before the step was due moves nothing past now */
        CHECK(pace_change_pause(change, 0) == 0 && pace_change_pause(change, 5 * MS) == 5 * MS);
    }
}

/* The window's Original loop (window_host.c pace and original_replay_gate)
   under a fake clock: `steps` steps of period periodNs, each with stepNs of
   game time; a frame closes every `every` steps and is replayed and
   presented inside the step (the replay's time replayNs on the CPU, or with
   gpuNs the GPU's time a picture: the replay then waits for the picture two
   before, RHI_FRAMES_IN_FLIGHT 2, and takes replayNs of CPU besides), unless
   the late skip leaves it out (gate false: every frame replayed, the rule
   before).  The pacer sleeps to the next due time or, more than 100 ms
   behind (RESYNC_NS), drops the lag.  The audio's lead over the game's
   frames is the steady lead (two 20 ms device periods) plus how far the
   step ends past the next step's due time (out_sdl.c holds sound back at
   120 ms). */
typedef struct OrigRun {
    unsigned frames, presents, skipped, late, resyncs;
    uint64_t endNs;    /* the clock at the end */
    uint64_t lagMaxNs; /* the most a step ended past the next due time */
} OrigRun;

#define ORIG_AUDIO_STEADY (40 * MS)
#define ORIG_AUDIO_BOUND (120 * MS)

static OrigRun origLoop(unsigned steps, unsigned every, uint64_t periodNs, uint64_t stepNs,
                        uint64_t replayNs, uint64_t gpuNs, bool gate)
{
    const uint64_t resyncNs = 100 * MS;
    OrigRun r = {0};
    uint64_t t = 1000 * MS, deadline = 1000 * MS, gpuFree = 0;
    uint64_t done[2] = {0, 0}; /* the last two pictures' GPU ends */

    for (unsigned k = 0; k < steps; k++) {
        t += stepNs;
        if (k % every == 0) {
            r.frames++;
            if (!gate || pace_original_present(false, t, deadline, periodNs)) {
                if (gpuNs != 0) {
                    if (done[0] > t) {
                        t = done[0]; /* the fence of the picture two before */
                    }
                    t += replayNs;
                    gpuFree = (gpuFree > t ? gpuFree : t) + gpuNs;
                    done[0] = done[1];
                    done[1] = gpuFree;
                } else {
                    t += replayNs;
                }
                r.presents++;
            } else {
                r.skipped++;
            }
        }
        deadline += periodNs;
        if (t > deadline && t - deadline > r.lagMaxNs) {
            r.lagMaxNs = t - deadline;
        }
        if (t < deadline) {
            t = deadline;
        } else {
            r.late++;
            if (t - deadline > resyncNs) {
                r.resyncs++;
                deadline = t;
            }
        }
    }
    r.endNs = t - 1000 * MS;
    return r;
}

/* The window's Original loop with the render thread (rd_end_frame's
   hand-over, rd.h RdReplayGate): the step closing a frame pays only the
   hand-over (handNs) and posts the picture; the render thread walks it
   (walkNs: its reads, which the next step's first renderer call waits for,
   texLock) and the submit thread then presents it (presentNs, the driver's
   present call: the swapchain's lock held through it).  At each close the
   gate (pace_original_gate) skips the frame while the picture before is
   not done, its present included (busy).  The pacer as origLoop's. */
typedef struct OrigSplit {
    OrigRun r;
    unsigned busy; /* frames left out with the render thread busy */
} OrigSplit;

static OrigSplit origSplitLoop(unsigned steps, unsigned every, uint64_t periodNs, uint64_t stepNs,
                               uint64_t handNs, uint64_t walkNs, uint64_t presentNs)
{
    const uint64_t resyncNs = 100 * MS;
    OrigSplit o = {{0}, 0};
    uint64_t t = 1000 * MS, deadline = 1000 * MS;
    uint64_t readsEnd = 0, freeAt = 0; /* the picture's reads' end, its present's end */

    for (unsigned k = 0; k < steps; k++) {
        if (readsEnd > t) {
            t = readsEnd; /* the step's first renderer call: the reads (texLock) */
        }
        t += stepNs;
        if (k % every == 0) {
            o.r.frames++;
            switch (pace_original_gate(false, t < freeAt, t, deadline, periodNs)) {
            case PACE_ORIG_PRESENT:
                t += handNs;
                readsEnd = t + walkNs;
                freeAt = readsEnd + presentNs; /* one present in flight */
                o.r.presents++;
                break;
            case PACE_ORIG_BUSY:
                o.busy++;
                o.r.skipped++;
                break;
            default:
                o.r.skipped++;
                break;
            }
        }
        deadline += periodNs;
        if (t > deadline && t - deadline > o.r.lagMaxNs) {
            o.r.lagMaxNs = t - deadline;
        }
        if (t < deadline) {
            t = deadline;
        } else {
            o.r.late++;
            if (t - deadline > resyncNs) {
                o.r.resyncs++;
                deadline = t;
            }
        }
    }
    o.r.endNs = t - 1000 * MS;
    return o;
}

/* The rule with the render thread, a rate requirement (issue 179: a
   Mali-G52 whose present call blocked 165-300 ms in a scene, inside the
   step): the game keeps the disc's rate (50 steps a second, within 2 %)
   whatever the present costs, the pictures come at about 1000 / (present +
   walk) a second (one present in flight; a frame closes every frame
   interval, so a picture waits for the first close after the one before
   is done: never faster than that, never slower than with one interval
   more), and the audio's lead stays under its bound.  The old model
   (the picture replayed and presented inside the step, origLoop) on the
   same 300 ms presents holds the game below its rate and resyncs: why the
   picture left the step. */
static void testOriginalSplit(void)
{
    static const unsigned walks[] = {5, 10, 20, 40};
    static const unsigned presents[] = {1, 30, 165, 300};
    const uint64_t p = 20 * MS, step = 9 * MS / 10, hand = MS / 2;

    for (unsigned every = 1; every <= 2; every++) {
        for (unsigned i = 0; i < sizeof walks / sizeof walks[0]; i++) {
            for (unsigned j = 0; j < sizeof presents / sizeof presents[0]; j++) {
                const unsigned steps = 3000; /* 60 s */
                const uint64_t w = walks[i] * MS, pr = presents[j] * MS;
                const OrigSplit o = origSplitLoop(steps, every, p, step, hand, w, pr);
                const double sec = (double)o.r.endNs / 1e9;
                const double stepsPerSec = steps / sec, presentsPerSec = o.r.presents / sec;
                const double cycleMs = (double)(w + pr + hand) / 1e6;
                const double frameMs = (double)(every * p) / 1e6;
                /* at most every frame; at most one picture per present +
                   walk; at least one per present + walk + a frame interval */
                const double top = 1000.0 / (cycleMs > frameMs ? cycleMs : frameMs);
                const double least = 1000.0 / (cycleMs + frameMs);

                CHECK(o.r.resyncs == 0);
                CHECK(stepsPerSec >= 0.98 * 50.0 && stepsPerSec <= 50.01);
                CHECK(presentsPerSec <= top * 1.01 && presentsPerSec >= 0.98 * least);
                CHECK(o.r.presents + o.r.skipped == o.r.frames);
                CHECK(ORIG_AUDIO_STEADY + o.r.lagMaxNs < ORIG_AUDIO_BOUND);
                if (cycleMs <= frameMs - (double)step / 1e6) {
                    CHECK(o.busy == 0 && o.r.skipped == 0); /* the picture fits its frame */
                }
                if (presents[j] == 300 && every == 1) {
                    /* the brief's 10 %: at 50 frames a second the interval is
                       small against the present */
                    CHECK(presentsPerSec >= 0.9 * 1000.0 / cycleMs);
                }
                if (presents[j] == 300 && walks[i] == 20) {
                    printf("pace_policy_test: Original, the picture handed over, %u ms walk and "
                           "%u ms present, a frame every %u steps: %.2f steps and %.2f presents "
                           "a second (1000 / (present + walk) = %.2f), %u of %u frames not "
                           "presented (%u the render thread busy), %u resyncs, lag at most %.1f "
                           "ms\n",
                           walks[i], presents[j], every, stepsPerSec, presentsPerSec,
                           1000.0 / cycleMs, o.r.skipped, o.r.frames, o.busy, o.r.resyncs,
                           (double)o.r.lagMaxNs / 1e6);
                }
            }
        }
    }
    /* the old model: the same 20 ms walk and 300 ms present replayed inside
       the step (the late gate on), a frame every second step as in the
       reporter's scene: the step runs 320 ms, past RESYNC_NS, so the pacer
       drops the lag again and again and the game runs below its rate */
    {
        const unsigned steps = 3000;
        const OrigRun old = origLoop(steps, 2, p, step, 320 * MS, 0, true);
        const OrigSplit now = origSplitLoop(steps, 2, p, step, hand, 20 * MS, 300 * MS);
        const double oldSec = (double)old.endNs / 1e9, nowSec = (double)now.r.endNs / 1e9;

        CHECK(old.resyncs > 0 && now.r.resyncs == 0);
        CHECK(steps / oldSec < 0.9 * 50.0 && steps / nowSec >= 0.98 * 50.0);
        CHECK(old.lagMaxNs > 100 * MS && ORIG_AUDIO_STEADY + now.r.lagMaxNs < ORIG_AUDIO_BOUND);
        printf("pace_policy_test: Original, 320 ms pictures replayed inside the step: %.2f steps "
               "a second, %u resyncs, lag at most %.1f ms; handed over: %.2f steps a second, %u "
               "resyncs, lag at most %.1f ms\n",
               steps / oldSec, old.resyncs, (double)old.lagMaxNs / 1e6, steps / nowSec,
               now.r.resyncs, (double)now.r.lagMaxNs / 1e6);
    }
}

/* the rates per picture time (memory: a pacing rule is a throughput
   requirement): the game keeps 50 steps a second of real time whatever the
   picture costs, presents about 1000 / picture ms a second (all 50 while a
   step and its picture fit the period), and its audio never reaches the
   bound */
static void testOriginalLoop(void)
{
    static const unsigned pics[] = {9, 12, 17, 20, 25, 30, 45, 60, 70, 90};
    const uint64_t p = 20 * MS, step = 1 * MS;
    const unsigned steps = 3000; /* 60 s */

    for (unsigned i = 0; i < sizeof pics / sizeof pics[0]; i++) {
        const uint64_t g = pics[i] * MS;
        const OrigRun r = origLoop(steps, 1, p, step, g, 0, true);
        const double sec = (double)r.endNs / 1e9;
        const double stepsPerSec = steps / sec, presentsPerSec = r.presents / sec;
        /* a picture and its step's game time: no more often than that,
           nor (the skips' own steps aside) much less */
        const double want = 1000.0 / (pics[i] + 1) < 50.0 ? 1000.0 / (pics[i] + 1) : 50.0;

        CHECK(r.resyncs == 0);
        CHECK(stepsPerSec > 49.5 && stepsPerSec <= 50.01);
        CHECK(presentsPerSec >= 0.93 * want && presentsPerSec <= want * 1.01);
        CHECK(r.presents + r.skipped == r.frames);
        if (pics[i] <= 70) {
            CHECK(ORIG_AUDIO_STEADY + r.lagMaxNs < ORIG_AUDIO_BOUND);
        }
        if (g + step <= p) {
            CHECK(r.skipped == 0 && r.late == 0 && r.presents == steps);
        } else {
            CHECK(r.skipped > 0);
        }
        printf("pace_policy_test: Original, %u ms a picture at 20 ms: %.2f steps and %.1f "
               "presents a second, %u of %u frames not presented, %u steps late, %u resyncs, "
               "lag at most %.1f ms\n",
               pics[i], stepsPerSec, presentsPerSec, r.skipped, r.frames, r.late, r.resyncs,
               (double)r.lagMaxNs / 1e6);
    }
    /* the brief's pair: 30 ms at 20 keeps 50 steps a second with frames not
       presented counted; 10 ms presents every frame; without the skip 30
       ms ran the game at about 1000 / 31 steps a second, the pacer
       dropping the lag again and again (the reporter's sound and gaps) */
    {
        const OrigRun r = origLoop(500, 1, p, step, 30 * MS, 0, true);
        const OrigRun fast = origLoop(500, 1, p, step, 10 * MS, 0, true);
        const OrigRun old = origLoop(500, 1, p, step, 30 * MS, 0, false);

        CHECK(r.resyncs == 0 && r.skipped > 0 && r.endNs <= 500 * p + 30 * MS);
        CHECK(fast.skipped == 0 && fast.presents == 500 && fast.late == 0);
        CHECK(old.skipped == 0 && old.resyncs > 0);
        CHECK(500 / ((double)old.endNs / 1e9) < 40.0 || old.resyncs > 10);
    }
    /* NTSC, a 30 frames a second game (a frame every second step) on 39 ms
       pictures: the steps at 59.94 a second, no resync; a skip frees two
       periods where one would do, so the pictures come at 90 % of 1000 /
       (picture + the two steps' game time) or more */
    {
        const OrigRun r = origLoop(3600, 2, PERIOD, step, 39 * MS, 0, true);
        const double sec = (double)r.endNs / 1e9;

        CHECK(r.resyncs == 0 && 3600 / sec > 59.8);
        CHECK(r.presents / sec >= 0.9 * (1000.0 / 41.0) && r.presents / sec <= 1000.0 / 39.0);
        CHECK(ORIG_AUDIO_STEADY + r.lagMaxNs < ORIG_AUDIO_BOUND);
        printf("pace_policy_test: Original, NTSC, 30 frames a second on 39 ms pictures: %.2f "
               "steps and %.1f presents a second, %u of %u frames not presented, lag at most "
               "%.1f ms\n",
               3600 / sec, r.presents / sec, r.skipped, r.frames, (double)r.lagMaxNs / 1e6);
    }
    /* a GPU-bound replay (the phone: 3 ms of CPU and 30 ms of GPU a picture,
       the replay waiting on the fence of the picture two before): the game
       at 50 steps a second, about 33 pictures a second */
    {
        const OrigRun r = origLoop(3000, 1, p, step, 3 * MS, 30 * MS, true);
        const double sec = (double)r.endNs / 1e9;

        CHECK(r.resyncs == 0 && 3000 / sec > 49.5);
        CHECK(r.presents / sec >= 0.9 * (1000.0 / 34.0) && r.presents / sec <= 1000.0 / 30.0 + 0.5);
        CHECK(ORIG_AUDIO_STEADY + r.lagMaxNs < ORIG_AUDIO_BOUND);
        printf("pace_policy_test: Original, 30 ms of GPU a picture behind a fence: %.2f steps and "
               "%.1f presents a second, lag at most %.1f ms\n",
               3000 / sec, r.presents / sec, (double)r.lagMaxNs / 1e6);
    }
}

/* the present allowance's steps: each makes `presents` presents (the first
   of a new frame when newFirst, the rest of a frame already shown) and ends
   lateNs late; the allowance's changes */
static unsigned budgetSteps(PaceBudget *b, unsigned steps, unsigned presents, bool newFirst,
                            uint64_t lateNs, uint64_t waitNs, uint64_t gpuNs)
{
    unsigned changes = 0;

    for (unsigned k = 0; k < steps; k++) {
        for (unsigned i = 0; i < presents; i++) {
            pace_budget_present(b, newFirst && i == 0);
        }
        changes += pace_budget_step(b, lateNs, PERIOD, REFRESH, waitNs, gpuNs, 3 * MS, 0);
    }
    return changes;
}

/* the paced allowance's steps as the window drives them: each step tries
   `want` presents, the first of a new frame every newEvery steps, the
   in-betweens through pace_budget_allows_paced with the GPU's time gpuNs
   and a step of stepNs, stopping at the first refused (counted, as the
   window counts it); each step ends lateNs late.  The presents made, each
   step's in counts[] when given, the lowest balance a step ended with in
   pacedLowNs */
static int64_t pacedLowNs; /* pacedSteps: the lowest balance a step ended with */

static unsigned pacedSteps(PaceBudget *b, unsigned steps, unsigned want, unsigned newEvery,
                           uint64_t gpuNs, uint64_t stepNs, uint64_t lateNs, unsigned *counts)
{
    unsigned total = 0;

    pacedLowNs = INT64_MAX;

    for (unsigned k = 0; k < steps; k++) {
        const bool newFrame = newEvery != 0 && k % newEvery == 0;
        unsigned made = 0;

        for (unsigned i = 0; i < want; i++) {
            const bool fresh = newFrame && i == 0;

            if (!pace_budget_allows_paced(b, fresh, gpuNs, PERIOD)) {
                b->refused++;
                break;
            }
            pace_budget_present(b, fresh);
            made++;
        }
        (void)pace_budget_step(b, lateNs, PERIOD, REFRESH, 0, gpuNs, stepNs, 0);
        if (b->balanceNs < pacedLowNs) {
            pacedLowNs = b->balanceNs;
        }
        if (counts != NULL) {
            counts[k] = made;
        }
        total += made;
    }
    return total;
}

/* The present allowance (pace_budget_*): a late step with an optional
   present arms it, a second late step while armed (within PACE_ALLOW_HOLD
   steps) drops it to one below that step's presents and holds it
   PACE_ALLOW_HOLD steps; PACE_ALLOW_CLIMB_STEP steps on time after the
   hold it goes straight back to max (the lock's probe; the timer path's:
   testBudgetTimerProbe), armed PACE_ALLOW_CLIMB_STEP steps,
   which on time leave the probe's wait at PACE_PROBE_WAIT; half a period
   is late; the display's own wait less
   than a refresh late is excused; late steps of new frames only arm
   nothing, but one while armed confirms the drop (one below the arming
   step's presents); a new frame is always allowed; never above max.
   pace_display_wait's choice; pace_hist_add's median. */
static void testBudgetRule(void)
{
    PaceBudget b;

    pace_budget_reset(&b, PACE_ALLOW_MAX);
    CHECK(b.allow == PACE_ALLOW_MAX && b.lowest == PACE_ALLOW_MAX && b.drops == 0 && b.arm == 0);
    /* one late step (a new frame and an in-between, 10 ms late): armed only */
    pace_budget_present(&b, true);
    pace_budget_present(&b, false);
    CHECK(!pace_budget_step(&b, 10 * MS, PERIOD, REFRESH, 0, 0, 3 * MS, 0));
    CHECK(b.allow == PACE_ALLOW_MAX && b.arm == PACE_ALLOW_HOLD && b.arms == 1 && b.drops == 0);
    CHECK(b.lateMaxNs == 10 * MS && b.presents == 0 && b.optional == 0);
    /* the second while armed (the next step, 11 ms late): 1, held */
    pace_budget_present(&b, true);
    pace_budget_present(&b, false);
    CHECK(pace_budget_step(&b, 11 * MS, PERIOD, REFRESH, 0, 0, 3 * MS, 0));
    CHECK(b.allow == 1 && b.hold == PACE_ALLOW_HOLD && b.drops == 1 && b.lowest == 1);
    CHECK(b.dropPresents == 2 && b.dropLateNs == 11 * MS && b.lateMaxNs == 11 * MS);
    CHECK(b.dropAgo == 1 && b.dropPrevLateNs == 10 * MS && b.dropPrevPresents == 2);
    CHECK(b.sinceDrop == 0 && b.arm == PACE_ALLOW_HOLD && b.presents == 0);
    /* at 1: an in-between first is allowed, none after a present; a new
       frame always */
    CHECK(pace_budget_allows(&b, false));
    pace_budget_present(&b, true);
    CHECK(!pace_budget_allows(&b, false) && pace_budget_allows(&b, true));
    CHECK(!pace_budget_step(&b, 0, PERIOD, REFRESH, 0, 0, 3 * MS, 0));
    /* held: 59 more on time, then PACE_ALLOW_CLIMB_STEP - 1 on time, still
       1; the next goes straight back to max (no GPU time: the climb probes) */
    CHECK(budgetSteps(&b, 59, 1, true, 0, 0, 0) == 0 && b.allow == 1 && b.hold == 0);
    CHECK(budgetSteps(&b, PACE_ALLOW_CLIMB_STEP - 1, 1, true, 0, 0, 0) == 0 && b.allow == 1);
    CHECK(budgetSteps(&b, 1, 1, true, 0, 0, 0) == 1 && b.allow == PACE_ALLOW_MAX && b.climbs == 1);
    CHECK(!b.climbPaced && b.sinceDrop == PACE_ALLOW_HOLD + PACE_ALLOW_CLIMB_STEP);
    /* the probe: armed PACE_ALLOW_CLIMB_STEP steps; on time through them it
       held (the wait stays PACE_PROBE_WAIT), nothing armed after */
    CHECK(b.arm == PACE_ALLOW_CLIMB_STEP && b.probeLeft == PACE_ALLOW_CLIMB_STEP);
    CHECK(budgetSteps(&b, PACE_ALLOW_CLIMB_STEP - 1, 1, true, 0, 0, 0) == 0 && b.probeLeft == 1);
    CHECK(budgetSteps(&b, 1, 1, true, 0, 0, 0) == 0 && b.probeLeft == 0 && b.arm == 0);
    CHECK(b.probeWait == PACE_PROBE_WAIT && b.drops == 1 && b.allow == PACE_ALLOW_MAX);
    /* under half a period is not late (nothing armed); half a period is */
    CHECK(budgetSteps(&b, 2, 2, true, PERIOD / 2 - 1, 0, 0) == 0 && b.arm == 0 && b.arms == 1);
    CHECK(budgetSteps(&b, 2, 2, true, PERIOD / 2, 0, 0) == 1 && b.allow == 1 && b.arms == 2);
    /* the display's wait (5 ms, a quarter of a refresh or more) with the
       step less than a refresh late: excused, nothing armed; 3 ms is not
       the display's; 20 ms late is a refresh or more, not excused */
    pace_budget_reset(&b, PACE_ALLOW_MAX);
    CHECK(budgetSteps(&b, 2, 2, true, 10 * MS, 5 * MS, 0) == 0 && b.arms == 0 && b.drops == 0);
    CHECK(budgetSteps(&b, 2, 2, true, 7 * MS, 5 * MS, 0) == 0 && b.arms == 0);
    CHECK(budgetSteps(&b, 2, 2, true, 10 * MS, 3 * MS, 0) == 1 && b.allow == 1);
    pace_budget_reset(&b, PACE_ALLOW_MAX);
    CHECK(budgetSteps(&b, 2, 2, true, 20 * MS, 5 * MS, 0) == 1 && b.allow == 1);
    /* late steps of new frames only (a hitch's catch-up): nothing armed */
    pace_budget_reset(&b, PACE_ALLOW_MAX);
    CHECK(budgetSteps(&b, 2, 1, true, 30 * MS, 0, 0) == 0 && b.allow == PACE_ALLOW_MAX);
    CHECK(budgetSteps(&b, 2, 0, true, 30 * MS, 0, 0) == 0 && b.arms == 0 && b.drops == 0);
    /* a late step of new frames only while armed: the lateness lasts, one
       below the arming step's presents (3 - 1); at 2 another lowers
       nothing and is no drop */
    pace_budget_reset(&b, PACE_ALLOW_MAX);
    CHECK(budgetSteps(&b, 1, 3, true, 10 * MS, 0, 0) == 0 && b.arms == 1);
    CHECK(budgetSteps(&b, 1, 1, true, 12 * MS, 0, 0) == 1 && b.allow == 2);
    CHECK(b.dropPresents == 1 && b.dropAgo == 1 && b.dropPrevPresents == 3);
    CHECK(budgetSteps(&b, 1, 1, true, 12 * MS, 0, 0) == 0 && b.drops == 1 && b.allow == 2);
    /* late steps with one in-between: 0; a new frame still presented */
    pace_budget_reset(&b, PACE_ALLOW_MAX);
    CHECK(budgetSteps(&b, 2, 1, false, 10 * MS, 0, 0) == 1 && b.allow == 0 && b.lowest == 0);
    CHECK(pace_budget_allows(&b, true) && !pace_budget_allows(&b, false));
    /* the block: lowest from the allowance now, the latest step cleared */
    pace_budget_block(&b);
    CHECK(b.lowest == 0 && b.lateMaxNs == 0);
    /* the arm lasts PACE_ALLOW_HOLD steps: a late step 61 steps after the
       one before arms again, one 60 steps after drops */
    pace_budget_reset(&b, 2);
    CHECK(budgetSteps(&b, 1, 2, true, 10 * MS, 0, 0) == 0 && b.arm == PACE_ALLOW_HOLD);
    CHECK(budgetSteps(&b, PACE_ALLOW_HOLD, 1, true, 0, 0, 0) == 0 && b.arm == 0);
    CHECK(budgetSteps(&b, 1, 2, true, 10 * MS, 0, 0) == 0 && b.arms == 2 && b.drops == 0);
    CHECK(budgetSteps(&b, PACE_ALLOW_HOLD - 1, 1, true, 0, 0, 0) == 0 && b.arm == 1);
    CHECK(budgetSteps(&b, 1, 2, true, 10 * MS, 0, 0) == 1 && b.allow == 1);
    CHECK(b.dropAgo == PACE_ALLOW_HOLD && b.drops == 1);
    /* never above max: the lock's n = 2 back to 2 (a probe that holds) and
       no further */
    CHECK(budgetSteps(&b, 2000, 1, true, 0, 0, 0) == 1 && b.allow == 2 && b.max == 2);
    CHECK(b.climbs == 1);
    /* pace_display_wait: the acquire and the present, or with the fence
       waits where they hold the display's wait (OpenGL); never above the
       present's time */
    CHECK(pace_display_wait(1 * MS, 8 * MS, 20 * MS, false) == 1 * MS);
    CHECK(pace_display_wait(1 * MS, 8 * MS, 20 * MS, true) == 9 * MS);
    CHECK(pace_display_wait(1 * MS, 30 * MS, 20 * MS, true) == 20 * MS);
    CHECK(pace_display_wait(25 * MS, 0, 20 * MS, false) == 20 * MS);
    /* pace_hist_add: the median of the last PACE_HIST_LEN */
    {
        PaceHist g = {0};

        CHECK(pace_hist_add(&g, 10 * MS) == 10 * MS);
        CHECK(pace_hist_add(&g, 12 * MS) == 11 * MS);
        for (int i = 0; i < PACE_HIST_LEN; i++) {
            (void)pace_hist_add(&g, i == 0 ? 40 * MS : 12 * MS);
        }
        CHECK(pace_hist_add(&g, 12 * MS) == 12 * MS && g.count == PACE_HIST_LEN && !g.slow);
    }
}

/* The timer path's allowance (pace_budget_reset_unbound): unbound at the
   start, so 15 presents a step (a new frame and 14 in-betweens) with no late
   step are never refused and nothing changes; two late steps of 15 drop it
   to max (8), not 14, and the probe after the hold makes it unbound again
   (no GPU time); two late steps of 2, and a late step of 5 and one of 2, go
   straight back to unbound too, at 4 and at 26 ms a picture. */
static void testBudgetUnbound(void)
{
    PaceBudget b;
    unsigned refused = 0, changes = 0;

    pace_budget_reset_unbound(&b, PACE_ALLOW_MAX);
    CHECK(b.allow == PACE_ALLOW_NONE && b.lowest == PACE_ALLOW_NONE && b.max == PACE_ALLOW_MAX);
    for (unsigned k = 0; k < 600; k++) {
        for (unsigned i = 0; i < 15; i++) {
            if (!pace_budget_allows(&b, i == 0)) {
                refused++;
            }
            pace_budget_present(&b, i == 0);
        }
        changes += pace_budget_step(&b, 0, PERIOD, REFRESH, 0, 0, 3 * MS, 0) ? 1u : 0u;
    }
    CHECK(refused == 0 && changes == 0 && b.allow == PACE_ALLOW_NONE && b.drops == 0);
    CHECK(b.climbs == 0 && b.lowest == PACE_ALLOW_NONE);
    /* two late steps of 15: held to max, not 14 */
    CHECK(budgetSteps(&b, 2, 15, true, 10 * MS, 0, 0) == 1 && b.allow == PACE_ALLOW_MAX);
    CHECK(b.drops == 1 && b.lowest == PACE_ALLOW_MAX && b.dropPresents == 15 && b.dropMost == 15);
    /* the hold and PACE_ALLOW_CLIMB_STEP - 1 on time: still max; the next: unbound */
    CHECK(budgetSteps(&b, PACE_ALLOW_HOLD + PACE_ALLOW_CLIMB_STEP - 1, 1, true, 0, 0, 0) == 0);
    CHECK(b.allow == PACE_ALLOW_MAX);
    CHECK(budgetSteps(&b, 1, 1, true, 0, 0, 0) == 1 && b.allow == PACE_ALLOW_NONE);
    CHECK(b.climbs == 1 && !b.climbPaced && b.dropMost == 0);
    /* unbound: no climb counted on time */
    CHECK(budgetSteps(&b, 1000, 1, true, 0, 0, 0) == 0 && b.climbs == 1);
    /* two late steps of 2 at 4 ms a picture, a late step of 5 then one of 2
       at 26 ms (one more picture is not under a period): 1, and
       PACE_PROBE_WAIT steps on time later straight back to unbound */
    for (unsigned g = 0; g < 2; g++) {
        const uint64_t gpu = g ? 26 * MS : 4 * MS;

        CHECK(budgetSteps(&b, 1, g ? 5 : 2, true, 10 * MS, 0, gpu) == 0);
        CHECK(budgetSteps(&b, 1, 2, true, 10 * MS, 0, gpu) == 1 && b.allow == 1);
        CHECK(b.dropMost == (g ? 5u : 2u));
        CHECK(budgetSteps(&b, PACE_PROBE_WAIT - 1, 1, true, 0, 0, gpu) == 0 && b.allow == 1);
        CHECK(budgetSteps(&b, 1, 1, true, 0, 0, gpu) == 1 && b.allow == PACE_ALLOW_NONE);
        CHECK(b.climbs == 2 + g && b.dropMost == 0);
        /* the probe holds: nothing left of it */
        CHECK(budgetSteps(&b, PACE_PROBE_WAIT_MAX, 1, true, 0, 0, gpu) == 0);
        CHECK(b.allow == PACE_ALLOW_NONE && b.probesHeld == g + 2 && b.probesFailed == 0);
    }
    /* the block's lowest from an unbound allowance: unbound */
    pace_budget_block(&b);
    CHECK(b.lowest == PACE_ALLOW_NONE);
    /* the lock's allowance (pace_budget_reset) never goes unbound */
    pace_budget_reset(&b, 2);
    CHECK(!b.unbind && budgetSteps(&b, 2000, 1, true, 0, 0, 0) == 0 && b.allow == 2);
}

/* The reporters' sequences (their logs read for v0.9.2, not in the repo; the
   numbers below are typed from them), replayed through the allowance as
   the window drives it: each step wants `want` presents, a new frame's
   first every `newEvery` steps (0: none, every present of a frame already
   shown), a present past the allowance refused (counted); a step that
   made at least lateFrom presents (and one or more) ends lateNs late, its
   last present having waited waitNs for the display.  The period, the
   refresh, the GPU time a presented replay and the simulation step's time
   are the sequence's. */
typedef struct BudgetSeq {
    PaceBudget b;
    unsigned k, refused, changes, presents; /* presents: made, all steps */
    uint64_t periodNs, refreshNs, gpuNs, stepNs;
    uint64_t discNs; /* every step's wait for the disc (0: none) */
} BudgetSeq;

static void seqSteps(BudgetSeq *q, unsigned steps, unsigned want, unsigned newEvery,
                     uint64_t lateNs, unsigned lateFrom, uint64_t waitNs)
{
    for (unsigned s = 0; s < steps; s++, q->k++) {
        const bool newFrame = newEvery != 0 && q->k % newEvery == 0;
        unsigned made = 0;

        for (unsigned i = 0; i < want; i++) {
            if (!pace_budget_allows(&q->b, newFrame && i == 0)) {
                q->refused++;
                q->b.refused++; /* as the window counts them */
                continue;
            }
            pace_budget_present(&q->b, newFrame && i == 0);
            made++;
        }
        q->presents += made;
        q->changes +=
            pace_budget_step(&q->b, made > 0 && made >= lateFrom ? lateNs : 0, q->periodNs,
                             q->refreshNs, waitNs, q->gpuNs, q->stepNs, q->discNs)
                ? 1u
                : 0u;
    }
}

/* the window's climb line for a sequence (window_host.c budget_lines) */
static void seqClimbLine(const char *who, const BudgetSeq *q)
{
    const PaceBudget *b = &q->b;

    if (b->allow == PACE_ALLOW_NONE) {
        printf("pace_policy_test: %s: presents back to not held after %u steps (GPU span %.1f ms "
               "a replay, step %.1f ms, period %.1f ms)\n",
               who, b->sinceDrop, (double)q->gpuNs / 1e6, (double)q->stepNs / 1e6,
               (double)q->periodNs / 1e6);
    } else {
        printf(
            "pace_policy_test: %s: presents at %u a step, %u steps since the drop (GPU span %.1f "
            "ms a replay, step %.1f ms, period %.1f ms; %u climbs)\n",
            who, b->allow, b->sinceDrop, (double)q->gpuNs / 1e6, (double)q->stepNs / 1e6,
            (double)q->periodNs / 1e6, b->climbs);
    }
}

/* issue 130 (evidence/130/ico-pc-previous-v091.log, RTX 4090, uncapped,
   immediate, 360 Hz): block 1 made 6.7 presents a step with the GPU at
   1.2 ms a presented replay in block 2; line 909's step ended 8.7 ms late
   after 2 presents (the display's wait 0.1 ms), line 982's 12.6 ms after
   2.  v0.9.1 held the presents to 1 a step at the first and needed 8
   climbs of 180 steps (28 s on time) to be unbound again.  Now: one such
   step only arms (600 steps of 6 presents either side, nothing refused,
   unbound); two within 60 steps drop to 1, and 120 steps on time later it
   is unbound again, nothing refused after, with the GPU at 9 ms (two
   pictures over a period) as at 1.2: no step is late, so nothing holds
   it. */
static void testBudgetHitch130(void)
{
    const uint64_t refresh360 = 2777778ull, wait = 100000ull, gpu = 1200000ull;
    BudgetSeq q = {.periodNs = PERIOD, .refreshNs = refresh360, .gpuNs = gpu, .stepNs = MS / 2};

    pace_budget_reset_unbound(&q.b, PACE_ALLOW_MAX);
    seqSteps(&q, 600, 6, 2, 0, 0, wait);
    seqSteps(&q, 1, 2, 0, 8700000ull, 2, wait);
    seqSteps(&q, 600, 6, 2, 0, 0, wait);
    printf("pace_policy_test: issue 130, one step 8.7 ms late among 1200 of 6 presents: allowance "
           "%s, %u armed, %u drops, %u refused\n",
           q.b.allow == PACE_ALLOW_NONE ? "not held" : "held", q.b.arms, q.b.drops, q.refused);
    CHECK(q.b.allow == PACE_ALLOW_NONE && q.refused == 0 && q.changes == 0);
    CHECK(q.b.arms == 1 && q.b.drops == 0 && q.b.lowest == PACE_ALLOW_NONE);
    for (int g = 0; g < 2; g++) {
        unsigned refused;

        q = (BudgetSeq){.periodNs = PERIOD,
                        .refreshNs = refresh360,
                        .gpuNs = g ? 9 * MS : gpu,
                        .stepNs = MS / 2};
        pace_budget_reset_unbound(&q.b, PACE_ALLOW_MAX);
        seqSteps(&q, 600, 6, 2, 0, 0, wait);
        seqSteps(&q, 1, 2, 0, 8700000ull, 2, wait);
        seqSteps(&q, 30, 6, 2, 0, 0, wait);
        seqSteps(&q, 1, 2, 0, 12600000ull, 2, wait);
        printf("pace_policy_test: issue 130, a second late step %u steps after the first: presents "
               "held to %u a step (the step %.1f ms late after %u presents, the one before %.1f "
               "ms after %u)\n",
               q.b.dropAgo, q.b.allow, (double)q.b.dropLateNs / 1e6, q.b.dropPresents,
               (double)q.b.dropPrevLateNs / 1e6, q.b.dropPrevPresents);
        CHECK(q.b.allow == 1 && q.b.drops == 1 && q.b.dropAgo == 31 && q.refused == 0);
        CHECK(q.b.dropPrevLateNs == 8700000ull && q.b.dropMost == 2);
        seqSteps(&q, PACE_ALLOW_HOLD + PACE_ALLOW_CLIMB_STEP - 1, 6, 2, 0, 0, wait);
        CHECK(q.b.allow == 1 && q.refused == 5 * (PACE_ALLOW_HOLD + PACE_ALLOW_CLIMB_STEP - 1));
        seqSteps(&q, 1, 6, 2, 0, 0, wait);
        seqClimbLine(g ? "issue 130, GPU 9 ms" : "issue 130", &q);
        refused = q.refused;
        seqSteps(&q, 600, 6, 2, 0, 0, wait);
        CHECK(q.b.allow == PACE_ALLOW_NONE && q.b.climbs == 1);
        CHECK(q.refused == refused && q.b.drops == 1);
    }
}

/* Lateness that lasts is still held.  The issue-130 item-3 case (v0.8.6:
   cap 120, two presents a step empty the audio's lead): every step that
   makes two presents ends 9 ms late, the GPU 9 ms a picture: held to 1 at
   the second step; the probes 120 and 240 steps on time after a drop fail,
   the first at its second late step and the one after it at its first (3
   drops, 5 presents over one a step in 600 steps, the next probe 480 on).  Issue 139 (evidence/139: Frame rate
   60, 4x supersampling on an RTX 2000 Ada, the vsync lock n = 1): the GPU
   19 ms a picture and a 2 ms step, every step with a present 10 ms late:
   armed at the first in-between's step, held to 0 at the next late step
   (the new frame's: the lateness lasts).  The lock's probes (v0.9.6) try 1
   again 120 steps after the drop and 240 after the first failed probe;
   each fails at its first late step (the in-between's at step 123, the new
   frame's at 364) and the next waits 480: 302 presents in 600 steps, the
   game's own 30 a second and two pictures more. */
static void testBudgetSustained(void)
{
    const uint64_t lockPeriod = 16667ull * 1000;
    BudgetSeq q = {.periodNs = PERIOD, .refreshNs = 2777778ull, .gpuNs = 9 * MS, .stepNs = MS / 2};

    pace_budget_reset_unbound(&q.b, PACE_ALLOW_MAX);
    seqSteps(&q, 600, 2, 2, 9 * MS, 2, 0);
    seqClimbLine("item 3, cap 120", &q);
    CHECK(q.b.allow == 1 && q.b.drops == 3 && q.b.lowest == 1);
    CHECK(q.b.climbs == 2 && q.b.probeFailed == 1 && q.b.probeWait == 4 * PACE_PROBE_WAIT);
    CHECK(q.refused == 595 && q.presents == 605);
    q = (BudgetSeq){
        .periodNs = lockPeriod, .refreshNs = lockPeriod, .gpuNs = 19 * MS, .stepNs = 2 * MS};
    pace_budget_reset(&q.b, 1);
    seqSteps(&q, 600, 1, 2, 10 * MS, 1, 0);
    seqClimbLine("issue 139, the lock at 1", &q);
    CHECK(q.b.allow == 0 && q.b.drops == 3 && q.b.lowest == 0 && q.b.dropAgo == 1);
    CHECK(q.b.climbs == 2 && !q.b.climbPaced && q.refused == 298);
    CHECK(q.b.probeWait == 4 * PACE_PROBE_WAIT && q.b.probeFailed == 1 && q.presents == 302);
}

/* Issue 126 (evidence/126/ico-pc-opengl-v091.log, GTX 750 Ti, OpenGL,
   vsync lock n = 1 at 60): line 413's step ended 8.9 ms late after 1
   present whose fences waited 8.3 ms and whose swap 0.1 ms, GPU 3.6 ms a
   replay.  On OpenGL the fence wait is FIFO's queue (pace_display_wait
   with fenceHoldsDisplay: 8.4 ms, a quarter of a refresh or more, and the
   step less than a refresh late): two such steps two apart are excused,
   nothing armed, the lock's 1 kept.  The same numbers from Vulkan, whose
   fence waits are the GPU's (0.1 ms the display's), drop to 0 at the
   second, and 120 steps on time later back to 1.
   The GPU-bound OpenGL blocks (line 343, GPU 22 ms; line 429's step 22.0
   ms late, the fence 14.6 ms, the swap 1.6 ms) are a refresh or more late,
   not excused: held to 0, the game's own 30, and the lock's probes fail
   as testBudgetSustained's (3 drops, 2 climbs). */
static void testBudgetGlWait126(void)
{
    const uint64_t lockPeriod = 16667ull * 1000;

    for (int gl = 1; gl >= 0; gl--) {
        BudgetSeq q = {
            .periodNs = lockPeriod, .refreshNs = lockPeriod, .gpuNs = 3600000ull, .stepNs = 2 * MS};
        const uint64_t wait = pace_display_wait(100000ull, 8300000ull, 20800000ull, gl != 0);

        pace_budget_reset(&q.b, 1);
        seqSteps(&q, 100, 1, 2, 0, 0, 0);
        seqSteps(&q, 1, 1, 0, 8900000ull, 1, wait);
        seqSteps(&q, 1, 1, 0, 0, 0, 0);
        seqSteps(&q, 1, 1, 0, 8900000ull, 1, wait);
        printf("pace_policy_test: issue 126 line 413 twice on %s: the display's wait %.1f ms, "
               "allowance %u (%u armed, %u drops)\n",
               gl ? "OpenGL" : "Vulkan", (double)wait / 1e6, q.b.allow, q.b.arms, q.b.drops);
        if (gl) {
            CHECK(wait == 8400000ull);
            CHECK(q.b.allow == 1 && q.b.arms == 0 && q.b.drops == 0 && q.changes == 0);
        } else {
            CHECK(wait == 100000ull);
            CHECK(q.b.allow == 0 && q.b.arms == 1 && q.b.drops == 1 && q.b.dropAgo == 2);
            seqSteps(&q, PACE_ALLOW_HOLD + PACE_ALLOW_CLIMB_STEP - 1, 1, 2, 0, 0, 0);
            CHECK(q.b.allow == 0 && q.refused == 60);
            seqSteps(&q, 1, 1, 2, 0, 0, 0);
            seqClimbLine("issue 126 on Vulkan", &q);
            CHECK(q.b.allow == 1 && q.b.climbs == 1);
        }
    }
    {
        BudgetSeq q = {
            .periodNs = lockPeriod, .refreshNs = lockPeriod, .gpuNs = 22 * MS, .stepNs = 2 * MS};
        const uint64_t wait = pace_display_wait(1600000ull, 14600000ull, 22700000ull, true);

        pace_budget_reset(&q.b, 1);
        seqSteps(&q, 600, 1, 2, 22 * MS, 1, wait);
        seqClimbLine("issue 126, GPU-bound on OpenGL", &q);
        CHECK(wait == 16200000ull && q.b.allow == 0 && q.b.drops == 3);
        CHECK(q.b.climbs == 2 && q.refused == 298);
    }
}

/* The window's lines (pace_budget_event_text, pace_budget_block_text,
   pace_lock_timing_text) word for word on the reporters' sequences: issue
   130's drop at its second late step, its probe back to unbound at 1.2 and
   at 9 ms of GPU, and the probe's failure; issue 126's GPU-bound OpenGL drop
   naming the fence waits; issue 139's 10 s line; the lock's clock part. */
static bool textIs(const char *got, const char *want)
{
    if (strcmp(got, want) != 0) {
        printf("pace_policy_test: got  \"%s\"\npace_policy_test: want \"%s\"\n", got, want);
        return false;
    }
    printf("pace_policy_test: window: %s\n", got);
    return true;
}

/* one step of the timer path's allowance with n in-betweens, late by lateNs,
   its presents holding the game thread heldNs of it (measured) */
static bool ownStep(PaceBudget *b, unsigned n, uint64_t lateNs, uint64_t heldNs)
{
    for (unsigned i = 0; i < n; i++) {
        pace_budget_present(b, false);
    }
    b->heldNs = heldNs;
    b->callNs = heldNs + 1 * MS;
    b->heldTimed = true;
    b->resyncNs = 100 * MS;
    return pace_budget_step(b, lateNs, PERIOD, REFRESH, 0, 20 * MS, 3 * MS, 0);
}

/* A late step with no wait of its presents in it (a late wake and a processor
   lost read the same): not held against them while rare, theirs from a quarter of the last
   32 steps with an in-between; the holds measured but short of the lateness
   by under half a period (lateness built up over steps) count as before, and
   so does every step with nothing measured. */
static void testBudgetOwnLate(void)
{
    const uint64_t half = PERIOD / 2;
    PaceBudget b;
    char t[512];

    /* two within a second, over and over: nothing armed, nothing dropped */
    pace_budget_reset_unbound(&b, PACE_ALLOW_MAX);
    for (unsigned k = 0; k < 6000; k++) {
        (void)ownStep(&b, 1, k % 40 < 2 ? 12 * MS : 0, 0);
    }
    CHECK(b.drops == 0 && b.arms == 0 && b.ownLate == 300 && b.ownLateMaxNs == 12 * MS);
    pace_budget_block_text(&b, 0, 0, 0, 0, true, "GPU not timed yet", t, sizeof(t));
    CHECK(textIs(t, "; presents not held (lowest not held, 0 refused, 0 drops, 0 climbs, probes "
                    "held 0, failed 0; 300 steps half a period late past their presents' own waits "
                    "(at most 12.0 ms, its presents' calls 1.0 ms; 0 with calls of half a period "
                    "or more) not counted); GPU not timed yet"));
    pace_budget_block(&b);
    CHECK(b.ownLate == 0 && b.ownLateMaxNs == 0 && b.ownLateCallNs == 0 && b.ownLateCalls == 0);
    /* a long hand-over told from a late wake by the calls' length: the
       latest step's, and how many were half a period or more */
    pace_budget_reset_unbound(&b, PACE_ALLOW_MAX);
    for (unsigned k = 0; k < 3; k++) {
        static const uint64_t late[3] = {15 * MS, 30 * MS, 20 * MS};
        static const uint64_t held[3] = {8 * MS, 0, 11 * MS}; /* and 1 ms more of call */

        (void)ownStep(&b, 1, late[k] + (k != 1 ? half : 0), held[k]);
    }
    CHECK(b.ownLate == 3 && b.ownLateMaxNs == 30 * MS && b.ownLateCallNs == 1 * MS &&
          b.ownLateCalls == 2);
    /* the pace's resync limit: that late the game's time is dropped, so two
       such steps drop the allowance, a nanosecond less neither */
    pace_budget_reset_unbound(&b, PACE_ALLOW_MAX);
    CHECK(!ownStep(&b, 1, 100 * MS - 1, 0) && !ownStep(&b, 1, 100 * MS - 1, 0) && b.arms == 0);
    CHECK(!ownStep(&b, 1, 100 * MS, 0) && b.arms == 1);
    CHECK(ownStep(&b, 1, 100 * MS, 0) && b.allow == 0);
    /* no limit given: nothing excused */
    pace_budget_reset_unbound(&b, PACE_ALLOW_MAX);
    for (unsigned k = 0; k < 2; k++) {
        pace_budget_present(&b, false);
        b.heldTimed = true;
        (void)pace_budget_step(&b, 12 * MS, PERIOD, REFRESH, 0, 20 * MS, 3 * MS, 0);
    }
    CHECK(b.allow == 0);
    /* what a present held (pace_present_held_ns): made here or waited for
       whole, all of it; handed over, its measured waits, at most the call */
    CHECK(pace_present_held_ns(false, 45 * MS, 1 * MS, 0, 0) == 45 * MS);
    CHECK(pace_present_held_ns(true, 45 * MS, 1 * MS, 2 * MS, 0) == 3 * MS);
    CHECK(pace_present_held_ns(true, 45 * MS, 1 * MS, 2 * MS, 40 * MS) == 43 * MS);
    CHECK(pace_present_held_ns(true, 45 * MS, 1 * MS, 2 * MS, 50 * MS) == 45 * MS);
    /* a 3040x1440 output read back inside the present (a phone's figures:
       the step's lateness, the call, the display's wait in it): the call
       waited for whole counts, two such steps drop the allowance as before.
       So does the same time spent waiting for the render thread in a call
       handed over */
    for (unsigned k = 0; k < 6; k++) {
        static const uint64_t us[3][3] = {
            {31700, 45200, 600}, {32300, 42600, 500}, {22900, 36300, 700}};
        const uint64_t *const c = us[k % 3];
        const uint64_t held =
            k < 3 ? pace_present_held_ns(false, c[1] * 1000, c[2] * 1000, 0, 0)
                  : pace_present_held_ns(true, c[1] * 1000, c[2] * 1000, 0, (c[1] - 5000) * 1000);

        pace_budget_reset_unbound(&b, PACE_ALLOW_MAX);
        CHECK(!ownStep(&b, 1, c[0] * 1000, held) && b.arms == 1);
        CHECK(ownStep(&b, 1, c[0] * 1000, held) && b.allow == 0 && b.ownLate == 0);
    }
    /* the edge: half a period past the holds is not held against them, a
       nanosecond less is */
    pace_budget_reset_unbound(&b, PACE_ALLOW_MAX);
    (void)ownStep(&b, 1, 3 * MS + half, 3 * MS);
    CHECK(b.arms == 0 && b.ownLate == 1);
    (void)ownStep(&b, 1, 3 * MS + half - 1, 3 * MS);
    CHECK(b.arms == 1);
    CHECK(ownStep(&b, 1, 12 * MS, 11 * MS) && b.allow == 0 && b.dropHeldNs == 11 * MS);
    {
        const PaceBudgetWaits w = {11 * MS, 0, 0, 20 * MS, 3 * MS, PERIOD, false, true, 0};

        pace_budget_event_text(&b, PACE_BUDGET_TEXT_DROP, &w, t, sizeof(t));
        CHECK(strstr(t, "GPU span 20.0 ms a replay; the step's presents held the game thread 11.0 "
                        "ms); back to not held after 120 steps on time: a probe") != NULL);
    }
    /* every in-between's step: the eighth of the last 32 arms, the ninth
       drops; the count starts again with the probe */
    pace_budget_reset_unbound(&b, PACE_ALLOW_MAX);
    for (unsigned k = 0; k < PACE_OWN_LATE_MOST; k++) {
        CHECK(!ownStep(&b, 1, 12 * MS, 0) && b.drops == 0);
    }
    CHECK(b.arms == 1 && ownStep(&b, 1, 12 * MS, 0) && b.allow == 0 && b.ownLateBits == 0);
    /* nothing measured: two late steps drop it */
    pace_budget_reset_unbound(&b, PACE_ALLOW_MAX);
    pace_budget_present(&b, false);
    (void)pace_budget_step(&b, 12 * MS, PERIOD, REFRESH, 0, 20 * MS, 3 * MS, 0);
    pace_budget_present(&b, false);
    CHECK(pace_budget_step(&b, 12 * MS, PERIOD, REFRESH, 0, 20 * MS, 3 * MS, 0) && b.allow == 0);
    /* the lock judges late steps as before */
    pace_budget_reset(&b, 1);
    (void)ownStep(&b, 1, 12 * MS, 0);
    CHECK(ownStep(&b, 1, 12 * MS, 0) && b.allow == 0);
}

/* ownStep with the step's one present a new frame's */
static bool freshStep(PaceBudget *b, uint64_t lateNs, uint64_t heldNs)
{
    pace_budget_present(b, true);
    return ownStep(b, 0, lateNs, heldNs);
}

/* The same paced by the GPU's time (issue 243, OpenGL on Wayland: a mailbox,
   Uncapped with vsync on): two steps 12 ms late a second with no wait of
   their presents dropped the in-betweens for 60 steps each time.  Rare ones
   drop nothing; the presents' measured waits and lost game time drop at the
   second as before; a quarter of the last 32 drops, and after that two late
   steps do, until 32 steps with an in-between went by. */
static void testBudgetOwnLatePaced(void)
{
    PaceBudget b;
    char t[1024];

    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    for (unsigned k = 0; k < 6000; k++) {
        (void)ownStep(&b, 1, k % 40 < 2 ? 12 * MS : 0, 0);
    }
    CHECK(b.drops == 0 && b.arms == 0 && b.allow == PACE_ALLOW_NONE && b.ownLate == 300);
    pace_budget_block_text(&b, 0, 0, 0, 20 * MS, true, "GPU not timed yet", t, sizeof(t));
    CHECK(strstr(t, "; the balance halved by ") != NULL);
    CHECK(strstr(t, "backed off); 300 steps half a period late past their presents' own waits (at "
                    "most 12.0 ms, its presents' calls 1.0 ms; 0 with calls of half a period or "
                    "more) not counted); GPU span 20.0 ms") != NULL);
    /* measured waits, and lost game time: the second late step */
    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    CHECK(!ownStep(&b, 1, 12 * MS, 11 * MS) && b.arms == 1);
    CHECK(ownStep(&b, 1, 12 * MS, 11 * MS) && b.allow == 0 && b.dropWhy == PACE_DROP_HELD);
    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    CHECK(!ownStep(&b, 1, 100 * MS, 0) && ownStep(&b, 1, 100 * MS, 0));
    CHECK(b.allow == 0 && b.dropWhy == PACE_DROP_LOST);
    /* nothing measured: two late steps drop it */
    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    for (unsigned k = 0; k < 2; k++) {
        pace_budget_present(&b, false);
        CHECK(pace_budget_step(&b, 12 * MS, PERIOD, REFRESH, 0, 20 * MS, 3 * MS, 0) == (k == 1));
    }
    CHECK(b.allow == 0 && b.dropWhy == PACE_DROP_LATE && !b.ownStrict);
    /* armed by a measured wait: what that step left confirms it in a step of
       new frames only, a later late step of the game's own does not */
    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    CHECK(!ownStep(&b, 1, 12 * MS, 11 * MS) && freshStep(&b, 12 * MS, 0) && b.drops == 1);
    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    CHECK(!ownStep(&b, 1, 12 * MS, 11 * MS) && !ownStep(&b, 1, 0, 0));
    CHECK(!freshStep(&b, 12 * MS, 0) && b.drops == 0 && b.ownLate == 1);
    /* the quarter, then two at once */
    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    for (unsigned k = 0; k < PACE_OWN_LATE_MOST; k++) {
        CHECK(!ownStep(&b, 1, 12 * MS, 0) && b.drops == 0);
    }
    CHECK(b.arms == 1 && ownStep(&b, 1, 12 * MS, 0) && b.allow == 0);
    CHECK(b.dropWhy == PACE_DROP_SHARE && b.ownStrict);
    for (unsigned k = 0; k < PACE_ALLOW_HOLD; k++) {
        (void)freshStep(&b, 0, 0);
    }
    CHECK(b.allow == PACE_ALLOW_NONE && b.climbs == 1 && b.climbPaced && b.ownStrict);
    CHECK(!ownStep(&b, 1, 12 * MS, 0) && ownStep(&b, 1, 12 * MS, 0) && b.drops == 2);
    CHECK(b.ownStrict && b.dropWhy == PACE_DROP_LATE);
    {
        const PaceBudgetWaits w = {1 * MS, 0, 0, 20 * MS, 3 * MS, PERIOD, false, true, 0};

        pace_budget_event_text(&b, PACE_BUDGET_TEXT_DROP, &w, t, sizeof(t));
        CHECK(strstr(t, "; dropped by 2 late steps within 60, soon after a quarter of them were "
                        "(12.0 ms late") != NULL);
    }
    for (unsigned k = 0; k < PACE_ALLOW_HOLD; k++) {
        (void)freshStep(&b, 0, 0);
    }
    for (unsigned k = 0; k < PACE_OWN_LATE_OF; k++) {
        (void)ownStep(&b, 1, 0, 0);
    }
    CHECK(!b.ownStrict && b.allow == PACE_ALLOW_NONE);
    CHECK(!ownStep(&b, 1, 12 * MS, 0) && !ownStep(&b, 1, 12 * MS, 0) && b.drops == 2);
}

/* one step under the lock at one present a step (60 Hz): made in-betweens
   (0: left out, or none), late by lateNs, waitNs of it spent waiting for the
   render thread's picture before, to a limit */
static bool pictureStep(PaceBudget *b, unsigned made, uint64_t lateNs, uint64_t waitNs,
                        uint64_t discNs)
{
    const uint64_t T = 16667ull * 1000;

    for (unsigned i = 0; i < made; i++) {
        pace_budget_present(b, false);
    }
    b->pictureLimitNs = T;
    b->pictureWaitNs += waitNs;
    return pace_budget_step(b, lateNs, T, T, waitNs, 0, 3 * MS / 2, discNs);
}

/* The lock's waits for the picture before (issue 243, Frame rate 60 on 60
   Hz): they end a period past the step's end at the latest, so a step held by
   a slow picture ends a period and the wake late, 16.8 ms, just past the
   display's excuse of less than a refresh; two within a second, one present
   made and the next left out, held play at the game's own 30.  The lateness
   those waits leave is not counted, in the step that waited and in the ones
   that catch up; the rest of it is, from half a period on. */
static void testBudgetPictureWait(void)
{
    const uint64_t T = 16667ull * 1000, half = T / 2, late = 16800000ull;
    PaceBudget b;
    char t[640];

    /* the log's pair: 1 present, then 0; over and over */
    pace_budget_reset(&b, 1);
    for (unsigned k = 0; k < 100; k++) {
        CHECK(!pictureStep(&b, 1, late, 31900000ull, 0) && b.pictureLateNs == T);
        CHECK(!pictureStep(&b, 0, late, 15100000ull, 0));
        CHECK(!pictureStep(&b, 0, 0, 0, 0) && b.pictureLateNs == 0 && b.pictureWaitNs == 0);
    }
    CHECK(b.drops == 0 && b.arms == 0 && b.allow == 1 && b.pictureLate == 200);
    pace_budget_block_text(&b, 0, 0, 0, 0, true, "GPU not timed yet", t, sizeof(t));
    CHECK(textIs(t,
                 "; presents held to 1 a step (lowest 1, 0 refused, 0 drops, 0 climbs, probes "
                 "held 0, failed 0; 200 late steps not counted: without the wait for the picture "
                 "before under half a period late (that wait at most 16.7 ms of it, its limit "
                 "16.7 ms)); GPU not timed yet"));
    pace_budget_block(&b);
    CHECK(b.pictureLate == 0 && b.pictureLateMaxNs == 0);
    /* the same pair with no limited wait named: as before */
    pace_budget_reset(&b, 1);
    CHECK(!pictureStep(&b, 1, late, 0, 0) && b.arms == 1);
    CHECK(pictureStep(&b, 0, late, 0, 0) && b.allow == 0 && b.pictureLate == 0);
    /* a step catching up after one: its lateness is still the wait's; what
       comes on top counts from half a period on, a nanosecond less does not */
    for (unsigned less = 0; less < 2; less++) {
        pace_budget_reset(&b, 1);
        (void)pictureStep(&b, 1, late, 31900000ull, 0);
        (void)pictureStep(&b, 1, 12 * MS, 0, 0);
        CHECK(b.arms == 0 && b.pictureLateNs == 12 * MS);
        (void)pictureStep(&b, 1, 12 * MS + half - less, 0, 0);
        CHECK(b.arms == (less ? 0u : 1u));
    }
    /* a wait of nearly two periods leaves one at most, the rest of it ran
       inside the step: half a period of the thread's own time beside it
       counts, a nanosecond less does not */
    for (unsigned less = 0; less < 2; less++) {
        pace_budget_reset(&b, 1);
        (void)pictureStep(&b, 1, T + half - less, 2 * T - 1, 0);
        CHECK(b.arms == (less ? 0u : 1u) && b.pictureLateNs == T);
    }
    /* a present that takes the game thread's own time beside such a wait:
       two within a second drop it, and the line names the wait */
    pace_budget_reset(&b, 1);
    (void)pictureStep(&b, 1, 5 * MS + T, 5 * MS, 0);
    (void)pictureStep(&b, 0, 0, 0, 0);
    CHECK(pictureStep(&b, 1, 5 * MS + T, 5 * MS, 0) && b.allow == 0);
    {
        PaceBudgetWaits w = {21 * MS, 0, 5 * MS, 8 * MS, 3 * MS / 2, T, false, true, 0};

        pace_budget_event_text(&b, PACE_BUDGET_TEXT_DROP, &w, t, sizeof(t));
        CHECK(strstr(t, "and 5.0 ms for the display or the picture before; GPU span 8.0 ms a "
                        "replay); back to 1 a step") != NULL);
        w.displayNs = 2 * MS; /* the last present's; the step had another */
        pace_budget_event_text(&b, PACE_BUDGET_TEXT_DROP, &w, t, sizeof(t));
        CHECK(strstr(t, "and 2.0 ms for the display or the picture before, the step's presents "
                        "5.0 ms for it; GPU span 8.0 ms") != NULL);
    }
    /* beside a disc read: the rest is judged against the disc's wait */
    pace_budget_reset(&b, 1);
    (void)pictureStep(&b, 1, late + 20 * MS, late, 20 * MS);
    CHECK(b.arms == 0 && b.discExcused == 1);
}

static void testBudgetLines(void)
{
    const uint64_t lockPeriod = 16667ull * 1000, wait = 100000ull;
    char t[640];

    for (int g = 0; g < 2; g++) {
        BudgetSeq q = {.periodNs = PERIOD,
                       .refreshNs = 2777778ull,
                       .gpuNs = g ? 9 * MS : 1200000ull,
                       .stepNs = MS / 2};
        PaceBudgetWaits w = {22 * MS, 21500000ull, wait, 1 * MS, MS / 2, PERIOD, false, true, 0};

        pace_budget_reset_unbound(&q.b, PACE_ALLOW_MAX);
        seqSteps(&q, 600, 6, 2, 0, 0, wait);
        seqSteps(&q, 1, 2, 0, 8700000ull, 2, wait);
        seqSteps(&q, 30, 6, 2, 0, 0, wait);
        seqSteps(&q, 1, 2, 0, 12600000ull, 2, wait);
        pace_budget_event_text(&q.b, PACE_BUDGET_TEXT_DROP, &w, t, sizeof(t));
        CHECK(textIs(t, "presents held to 1 a step: the step ended 12.6 ms late after 2 presents, "
                        "31 steps after one 8.7 ms late after 2 (the last present 22.0 ms, waited "
                        "21.5 ms for the GPU and 0.1 ms for the display; GPU span 1.0 ms a "
                        "replay); back to not held after 120 steps on time: a probe"));
        seqSteps(&q, PACE_ALLOW_HOLD + PACE_ALLOW_CLIMB_STEP, 6, 2, 0, 0, wait);
        w.gpuNs = q.gpuNs;
        pace_budget_event_text(&q.b, PACE_BUDGET_TEXT_CLIMB, &w, t, sizeof(t));
        CHECK(textIs(t, g ? "presents back to not held (where they started) after 120 steps: a "
                            "probe (GPU span 9.0 ms a replay, step 0.5 ms, period 16.7 ms)"
                          : "presents back to not held (where they started) after 120 steps: a "
                            "probe (GPU span 1.2 ms a replay, step 0.5 ms, period 16.7 ms)"));
        /* the probe fails at its second late step: at 9 ms the next may come
           sooner by the GPU's figure; at 1.2 the figure was wrong */
        seqSteps(&q, 2, 2, 0, 9 * MS, 2, wait);
        pace_budget_event_text(&q.b, PACE_BUDGET_TEXT_DROP, &w, t, sizeof(t));
        CHECK(textIs(t, g ? "presents held to 1 a step: the step ended 9.0 ms late after 2 "
                            "presents, the probe failed after 2 steps (the last present 22.0 ms, "
                            "waited 21.5 ms for the GPU and 0.1 ms for the display; GPU span 9.0 "
                            "ms a replay); next probe after 240 steps, sooner if the GPU has the "
                            "time"
                          : "presents held to 1 a step: the step ended 9.0 ms late after 2 "
                            "presents, the probe failed after 2 steps (the last present 22.0 ms, "
                            "waited 21.5 ms for the GPU and 0.1 ms for the display; GPU span 1.2 "
                            "ms a replay); next probe after 240 steps"));
    }
    {
        BudgetSeq q = {
            .periodNs = lockPeriod, .refreshNs = lockPeriod, .gpuNs = 22 * MS, .stepNs = 2 * MS};
        const PaceBudgetWaits w = {22700000ull, 14600000ull, 16200000ull, 22 * MS, 2 * MS,
                                   lockPeriod,  true,        true,        0};

        pace_budget_reset(&q.b, 1);
        seqSteps(&q, 3, 1, 2, 22 * MS, 1, w.displayNs);
        pace_budget_event_text(&q.b, PACE_BUDGET_TEXT_DROP, &w, t, sizeof(t));
        CHECK(textIs(t, "presents held to 0 a step: the step ended 22.0 ms late after 1 presents, "
                        "1 steps after one 22.0 ms late after 1 (the last present 22.7 ms, waited "
                        "14.6 ms for the GPU and 16.2 ms for the display, the fence waits "
                        "included: OpenGL; GPU span 22.0 ms a replay); back to 1 a step after 120 "
                        "steps on time: a probe"));
    }
    {
        BudgetSeq q = {
            .periodNs = lockPeriod, .refreshNs = lockPeriod, .gpuNs = 19 * MS, .stepNs = 2 * MS};

        pace_budget_reset(&q.b, 1);
        seqSteps(&q, 600, 1, 2, 10 * MS, 1, 0);
        pace_budget_block_text(&q.b, 0, 0, 0, q.gpuNs, true, "no GPU timestamps", t, sizeof(t));
        CHECK(textIs(t, "; presents held to 0 a step (lowest 0, 298 refused, 3 drops, 2 climbs, "
                        "probes held 0, failed 2); "
                        "GPU span 19.0 ms (the median of the last 8 timed replays)"));
        pace_budget_block(&q.b);
        pace_budget_block_text(&q.b, q.b.refused, q.b.drops, q.b.climbs, 0, true,
                               "no GPU timestamps", t, sizeof(t));
        CHECK(textIs(t, "; presents held to 0 a step (lowest 0, 0 refused, 0 drops, 0 climbs, "
                        "probes held 0, failed 0); "
                        "no GPU timestamps"));
    }
    {
        PaceBudget b;

        pace_budget_reset_unbound(&b, PACE_ALLOW_MAX);
        pace_budget_block_text(&b, 0, 0, 0, 0, true, "GPU not timed yet", t, sizeof(t));
        CHECK(textIs(t, "; presents not held (lowest not held, 0 refused, 0 drops, 0 climbs, "
                        "probes held 0, failed 0); "
                        "GPU not timed yet"));
        /* a busy time (gpuIsSpan false) is named so */
        pace_budget_block_text(&b, 0, 0, 0, 3 * MS, false, "GPU not timed yet", t, sizeof(t));
        CHECK(textIs(t, "; presents not held (lowest not held, 0 refused, 0 drops, 0 climbs, "
                        "probes held 0, failed 0); "
                        "GPU busy 3.0 ms (the median of the last 8 timed replays)"));
    }
    {
        /* paced by the GPU (12 ms a picture: 1.4 a step): the budget's
           line, the 10 s part, the drop's ending and the straight climb;
           1 ms: not held */
        PaceBudget b;
        PaceBudgetWaits w = {22 * MS, 21500000ull, wait, 12 * MS, MS / 2, PERIOD, false, true, 0};

        pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
        (void)pacedSteps(&b, 120, 8, 1, 12 * MS, MS / 2, 0, NULL);
        pace_budget_event_text(&b, PACE_BUDGET_TEXT_PACED, &w, t, sizeof(t));
        CHECK(textIs(t, "presents paced by the GPU: 1.4 a step (GPU span 12.0 ms a picture, "
                        "period 16.7 ms)"));
        pace_budget_block_text(&b, 0, 0, 0, 12 * MS, true, "GPU not timed yet", t, sizeof(t));
        CHECK(textIs(
            t,
            "; presents paced to 1.4 a step (lowest not held, 120 refused, 0 drops, 0 "
            "climbs, probes held 0, failed 0; the balance halved by 0 steps late, 0 steps past their due "
            "time by the wake alone (at most 0.00 ms), the wake allowance 0.50 ms (the start value: "
            "0 of 16 sleeps measured); charged 1.99 s for 166 presents, their own 0.00 s (0 timed), "
            "0.00 s lost at its ceiling in 0 steps (0.00 s where the step rule held, 0.00 s of it backed off)); GPU span 12.0 ms (the median of the last 8 "
            "timed replays)"));
        pace_budget_present(&b, true);
        pace_budget_present(&b, false);
        (void)pace_budget_step(&b, 10 * MS, PERIOD, REFRESH, 0, 12 * MS, MS / 2, 0);
        pace_budget_present(&b, true);
        pace_budget_present(&b, false);
        (void)pace_budget_step(&b, 11 * MS, PERIOD, REFRESH, 0, 12 * MS, MS / 2, 0);
        pace_budget_event_text(&b, PACE_BUDGET_TEXT_DROP, &w, t, sizeof(t));
        CHECK(textIs(t, "presents held to 1 a step: the step ended 11.0 ms late after 2 presents, "
                        "1 steps after one 10.0 ms late after 2 (the last present 22.0 ms, waited "
                        "21.5 ms for the GPU and 0.1 ms for the display; GPU span 12.0 ms a "
                        "replay); back to paced by the GPU after 60 steps on time"));
        pace_budget_block_text(&b, 120, 0, 0, 12 * MS, true, "GPU not timed yet", t, sizeof(t));
        CHECK(textIs(
            t,
            "; presents held to 1 a step (lowest 1, 0 refused, 1 drops, 0 climbs, probes held 0, failed 0; "
            "the balance halved by 0 steps late, 0 steps past their due time "
            "by the wake alone (at most 0.00 ms), the wake allowance 0.50 ms (the start value: 0 of "
            "16 sleeps measured); charged 2.04 s for 170 presents, their own 0.00 s (0 timed), 0.00 "
            "s lost at its ceiling in 0 steps (0.00 s where the step rule held, 0.00 s of it backed off)); GPU span 12.0 ms (the median of the last 8 "
            "timed replays)"));
        (void)pacedSteps(&b, PACE_ALLOW_HOLD, 8, 1, 12 * MS, MS / 2, 0, NULL);
        pace_budget_event_text(&b, PACE_BUDGET_TEXT_CLIMB, &w, t, sizeof(t));
        CHECK(textIs(t, "presents back to paced by the GPU (where they started) after 60 steps "
                        "(GPU span 12.0 ms a picture, step 0.5 ms, period 16.7 ms)"));
        pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
        (void)pacedSteps(&b, 10, 8, 1, 1 * MS, MS / 2, 0, NULL);
        w.gpuNs = 1 * MS;
        pace_budget_event_text(&b, PACE_BUDGET_TEXT_PACED, &w, t, sizeof(t));
        CHECK(textIs(t, "presents paced by the GPU: not held (GPU span 1.0 ms a picture, period "
                        "16.7 ms)"));
        pace_budget_block_text(&b, 0, 0, 0, 1 * MS, true, "GPU not timed yet", t, sizeof(t));
        CHECK(textIs(
            t,
            "; presents not held (lowest not held, 0 refused, 0 drops, 0 climbs, probes held 0, failed 0; "
            "the balance halved by 0 steps late, 0 steps past their due time "
            "by the wake alone (at most 0.00 ms), the wake allowance 0.50 ms (the start value: 0 of "
            "16 sleeps measured); charged 0.08 s for 80 presents, their own 0.00 s (0 timed), 0.07 "
            "s lost at its ceiling in 9 steps (0.00 s where the step rule held, 0.00 s of it backed off)); GPU span 1.0 ms (the median of the last 8 "
            "timed replays)"));
        /* the ceiling's loss where the step rule held, and of it the steps
           planned at the whole period (the back-off; the caller sets both
           before the step, which clears them): 12 steps with no present,
           the rule holding in all, backed off in the last 3 */
        pace_budget_block(&b);
        for (unsigned k = 0; k < 12; k++) {
            b.ruleHeld = true;
            b.backedOff = k >= 9;
            (void)pacedSteps(&b, 1, 0, 1, 12 * MS, MS / 2, 0, NULL);
            CHECK(!b.ruleHeld && !b.backedOff);
        }
        CHECK(b.ceilBackNs > 0 && b.ceilBackNs < b.ceilRuleNs && b.ceilRuleNs == b.ceilNs);
        CHECK(b.ceilBackNs * 5u > b.ceilRuleNs && b.ceilBackNs * 3u < b.ceilRuleNs);
    }
    {
        PaceLock L = {0};

        pace_lock_timing_text(&L, "", 0, 0.0, 0, 0, t, sizeof(t));
        CHECK(textIs(t, "display clock off"));
        L.clockKind = PACE_CLOCK_KIND_VBLANK;
        L.clock = PACE_CLOCK_ON;
        L.measuredNs = L.slotNs = 16664500.0;
        L.refreshNs = 16666667ull;
        L.vbPhaseNs = 1.0e6;
        pace_lock_timing_text(&L, "\\\\.\\DISPLAY1", 0, 0.0, 0, 0, t, sizeof(t));
        CHECK(textIs(t, "display clock vblank (output \\\\.\\DISPLAY1, measured 16.6645 ms, slot "
                        "-130 ppm, phase +1.00 ms)"));
    }
}

/* Issue 126 (v0.9.6; evidence/126/ico-pc-v094-d3d11-playthrough.log, GTX
   750 Ti, D3D11, Frame rate 60 on a 60 Hz display with vsync: the lock at
   n = 1, a game frame every two steps).  Line 1064: a step 21.2 ms late
   after 1 present, the next 20.6 ms late after 1: held to 0, the game's own
   30.  Line 4013: the climb refused for 2040 steps on a GPU span of 14 ms
   and a 5 ms step (1 * 14 + 5 > 16.7), the card idle half the time (line
   413: 598 of 601 presents waited for the display at a 12.4 ms span).  As
   a rate requirement: with the span at 15 ms and a 3 ms step (the old
   gate's 18 ms over the period), 120 steps on time after the drop the
   allowance is back at 1 (a probe, whatever the figure), and the next 600
   steps on time present 600 pictures in 10.0 s of simulated time: 60 a
   second, not 30; the probe held, the next wait 120 again. */
static void testBudgetProbe126(void)
{
    const uint64_t lockPeriod = 16667ull * 1000, wait = 3800000ull;
    BudgetSeq q = {
        .periodNs = lockPeriod, .refreshNs = lockPeriod, .gpuNs = 15 * MS, .stepNs = 3 * MS};
    const PaceBudgetWaits w = {13 * MS, 0, wait, 15 * MS, 3 * MS, lockPeriod, false, true, 0};
    char t[400];
    unsigned presents;
    double perSecond;

    /* the old gate would refuse: one picture's span and the step are over
       the period */
    CHECK(1 * q.gpuNs + q.stepNs >= lockPeriod);
    pace_budget_reset(&q.b, 1);
    seqSteps(&q, 101, 1, 2, 0, 0, 0);            /* steps 0 .. 100 on time */
    seqSteps(&q, 1, 1, 2, 21200000ull, 1, wait); /* 101, an in-between: armed */
    seqSteps(&q, 1, 1, 2, 20600000ull, 1, wait); /* 102, a new frame: held to 0 */
    CHECK(q.b.allow == 0 && q.b.arms == 1 && q.b.drops == 1 && q.b.dropAgo == 1);
    CHECK(q.b.probeFailed == 0 && q.b.probeWait == PACE_PROBE_WAIT && q.changes == 1);
    pace_budget_event_text(&q.b, PACE_BUDGET_TEXT_DROP, &w, t, sizeof(t));
    CHECK(textIs(t, "presents held to 0 a step: the step ended 20.6 ms late after 1 presents, 1 "
                    "steps after one 21.2 ms late after 1 (the last present 13.0 ms, waited 0.0 "
                    "ms for the GPU and 3.8 ms for the display; GPU span 15.0 ms a replay); back "
                    "to 1 a step after 120 steps on time: a probe"));
    seqSteps(&q, PACE_PROBE_WAIT - 1, 1, 2, 0, 0, 0);
    CHECK(q.b.allow == 0 && q.b.climbs == 0);
    seqSteps(&q, 1, 1, 2, 0, 0, 0);
    CHECK(q.b.allow == 1 && q.b.climbs == 1);
    CHECK(q.b.sinceDrop == PACE_PROBE_WAIT && q.b.probeLeft == PACE_ALLOW_CLIMB_STEP);
    pace_budget_event_text(&q.b, PACE_BUDGET_TEXT_CLIMB, &w, t, sizeof(t));
    CHECK(textIs(t, "presents back to 1 a step (where they started) after 120 steps: a probe "
                    "(GPU span 15.0 ms a replay, step 3.0 ms, period 16.7 ms)"));
    presents = q.presents;
    seqSteps(&q, 600, 1, 2, 0, 0, 0);
    presents = q.presents - presents;
    perSecond = (double)presents * 1e9 / (600.0 * (double)lockPeriod);
    printf("pace_policy_test: issue 126, the lock after a drop with a 15 ms GPU span: back to 1 a "
           "step after %u steps, then %u presents in 600 steps (%.2f a second)\n",
           PACE_PROBE_WAIT, presents, perSecond);
    CHECK(presents == 600 && perSecond > 59.9 && perSecond < 60.1);
    CHECK(q.b.allow == 1 && q.b.drops == 1 && q.b.probeLeft == 0);
    CHECK(q.b.probeWait == PACE_PROBE_WAIT && q.changes == 2 && q.refused == 60);
}

/* A failed probe (the lock, n = 1): a late step within
   PACE_ALLOW_CLIMB_STEP steps of the climb (the first after it, or the
   60th) drops again at once and doubles the wait before the next probe:
   240, 480, 960, then 960 (the cap); over each wait the presents are the
   new frames only (30 a second).  A probe on time through its 60 steps
   sets the wait back: after it a late step only arms, the drop at the
   second waits 120, and its failed probe 240.  No climb is ever refused
   and the GPU figure (15 ms) changes none of it. */
static void testBudgetProbeWait(void)
{
    static const unsigned waits[] = {2 * PACE_PROBE_WAIT, 4 * PACE_PROBE_WAIT, PACE_PROBE_WAIT_MAX,
                                     PACE_PROBE_WAIT_MAX};
    const uint64_t lockPeriod = 16667ull * 1000;
    BudgetSeq q = {
        .periodNs = lockPeriod, .refreshNs = lockPeriod, .gpuNs = 15 * MS, .stepNs = 3 * MS};
    const PaceBudgetWaits w = {13 * MS, 0, 0, 15 * MS, 3 * MS, lockPeriod, false, true, 0};
    char t[400];

    CHECK(PACE_PROBE_WAIT_MAX == 8 * PACE_PROBE_WAIT);
    pace_budget_reset(&q.b, 1);
    seqSteps(&q, 2, 1, 0, 20 * MS, 1, 0); /* two in-betweens late: armed, held to 0 */
    CHECK(q.b.allow == 0 && q.b.drops == 1 && q.b.probeWait == PACE_PROBE_WAIT);
    seqSteps(&q, PACE_PROBE_WAIT, 1, 2, 0, 0, 0);
    CHECK(q.b.allow == 1 && q.b.climbs == 1);
    for (unsigned i = 0; i < 4; i++) {
        const unsigned after = i == 2 ? PACE_ALLOW_CLIMB_STEP : 1;
        const unsigned n = waits[i] - 1;
        unsigned presents;

        /* the late step `after` steps after the climb */
        seqSteps(&q, after - 1, 1, 2, 0, 0, 0);
        seqSteps(&q, 1, 1, 0, 20 * MS, 1, 0);
        CHECK(q.b.allow == 0 && q.b.drops == 2 + i && q.b.probeFailed == after);
        CHECK(q.b.probeWait == waits[i] && q.b.probeLeft == 0);
        if (i == 0) {
            pace_budget_event_text(&q.b, PACE_BUDGET_TEXT_DROP, &w, t, sizeof(t));
            CHECK(textIs(t, "presents held to 0 a step: the step ended 20.0 ms late after 1 "
                            "presents, the probe failed after 1 steps (the last present 13.0 ms, "
                            "waited 0.0 ms for the GPU and 0.0 ms for the display; GPU span 15.0 "
                            "ms a replay); next probe after 240 steps"));
        }
        presents = q.presents;
        seqSteps(&q, n, 1, 2, 0, 0, 0);
        presents = q.presents - presents;
        CHECK(q.b.allow == 0 && q.b.climbs == 1 + i);
        CHECK(2 * presents + 1 >= n && 2 * presents <= n + 1); /* the new frames only */
        seqSteps(&q, 1, 1, 2, 0, 0, 0);
        CHECK(q.b.allow == 1 && q.b.climbs == 2 + i && q.b.sinceDrop == waits[i]);
        printf("pace_policy_test: failed probe %u after %u steps: the next after %u steps on time "
               "(%u presents in them)\n",
               i + 1, after, waits[i], presents);
    }
    /* the probe on time through its 60 steps: the wait back at 120 */
    seqSteps(&q, PACE_ALLOW_CLIMB_STEP - 1, 1, 2, 0, 0, 0);
    CHECK(q.b.probeLeft == 1 && q.b.probeWait == PACE_PROBE_WAIT_MAX);
    seqSteps(&q, 1, 1, 2, 0, 0, 0);
    CHECK(q.b.probeLeft == 0 && q.b.probeWait == PACE_PROBE_WAIT && q.b.allow == 1);
    /* a late step now only arms; the second drops (no probe failed) */
    seqSteps(&q, 1, 1, 0, 20 * MS, 1, 0);
    CHECK(q.b.allow == 1 && q.b.drops == 5 && q.b.arm == PACE_ALLOW_HOLD);
    seqSteps(&q, 1, 1, 0, 20 * MS, 1, 0);
    CHECK(q.b.allow == 0 && q.b.drops == 6 && q.b.probeFailed == 0);
    CHECK(q.b.probeWait == PACE_PROBE_WAIT);
    seqSteps(&q, PACE_PROBE_WAIT, 1, 2, 0, 0, 0);
    CHECK(q.b.allow == 1 && q.b.sinceDrop == PACE_PROBE_WAIT);
    seqSteps(&q, 1, 1, 0, 20 * MS, 1, 0);
    CHECK(q.b.allow == 0 && q.b.probeFailed == 1 && q.b.probeWait == 2 * PACE_PROBE_WAIT);
    CHECK(q.b.drops == 7 && q.b.climbs == 6);
}

/* The timer path's allowance over a minute and more (no mailbox: OpenGL,
   Direct3D, FIFO; one in-between a step wanted), as bounds.  At 26.6 ms of
   GPU, held to 0 after two late steps: all the presents again within 2.5 s,
   and one late step in every 100 (a hitch) costs none.  In-betweens that
   always make their steps late: from 20 s on under one step in 200 late,
   but the machine still asked (a present) in every 40 s.  A scene that
   becomes light (4 ms) after that minute: all its presents within 2.5 s.
   The in-betweens still late at 4 ms of GPU (the figure wrong): the same
   bound on the late steps as with the figure right. */
static void testBudgetTimerProbe(void)
{
    const unsigned second = 60;
    BudgetSeq q = {
        .periodNs = PERIOD, .refreshNs = 11111111ull, .gpuNs = 26600000ull, .stepNs = 3700000ull};
    unsigned made;

    pace_budget_reset_unbound(&q.b, PACE_ALLOW_MAX);
    seqSteps(&q, 2, 1, 0, 12 * MS, 1, 0);
    CHECK(q.b.allow == 0);
    seqSteps(&q, 5 * second / 2, 1, 0, 0, 0, 0);
    made = q.presents;
    for (unsigned i = 0; i < 10; i++) {
        seqSteps(&q, 99, 1, 0, 0, 0, 0);
        seqSteps(&q, 1, 1, 0, 12 * MS, 1, 0);
    }
    CHECK(q.presents - made == 1000);
    for (unsigned g = 0; g < 2; g++) {
        q.gpuNs = g ? 4 * MS : 26600000ull;
        pace_budget_reset_unbound(&q.b, PACE_ALLOW_MAX);
        seqSteps(&q, 20 * second, 1, 0, 12 * MS, 1, 0);
        for (unsigned i = 0; i < 3; i++) {
            /* each present made is a late step */
            made = q.presents;
            seqSteps(&q, 40 * second, 1, 0, 12 * MS, 1, 0);
            CHECK(q.presents > made && (q.presents - made) * 200 < 40 * second);
        }
        if (g == 0) {
            q.gpuNs = 4 * MS;
            seqSteps(&q, 5 * second / 2, 1, 0, 0, 0, 0);
            made = q.presents;
            seqSteps(&q, 10 * second, 1, 0, 0, 0, 0);
            CHECK(q.presents - made == 10 * second);
        }
    }
}

/* window_host.c pace's timer path with the present allowance under a fake
   clock: a game frame every two steps of 3 ms, presents on a gap's grid
   (8.33 ms: a cap of 120 without the clamp, as under D3D12's FIFO; 0: back
   to back, FIFO's blocking present the timer), each present's CPU time 1 ms
   and its wait for the GPU's picture two before (RHI_FRAMES_IN_FLIGHT 2:
   max(0, ready[k-2] - now)), the GPU finishing pictures in order, gpuNs
   each (ready[k] = max(ready[k-1], submit) + gpuNs); the lag dropped past
   100 ms.  fifoPastNs: a present of a frame already shown returns that long
   past the deadline (FIFO blocking to a vblank), a wait for the display, or
   for the GPU with waitAsGpu.  budget false: the rule before.  paced: the
   timer path with vsync off or mailbox (pace_budget_reset_paced, the GPU's
   time gpuNs known); else the whole-number allowance (FIFO).  queueMax:
   the GPU time a present's picture waited behind (ready[k-1] - submit).
   budgetLoopAt also takes the display's refresh (refreshNs, REFRESH in
   budgetLoop) and vblankNs: FIFO with a free image, every present returns
   at the next vblank of that grid (the display's wait, excused as it is),
   and deep: the picture a present waits for on the GPU, that many before. */
typedef struct BudgetRun {
    unsigned frames, presents, shown, refused, resyncs, drops, climbs, allow, lowest, arms;
    unsigned halfLate; /* the steps half a period late or more after the first second */
    uint64_t lateMax;  /* the latest step after the first second */
    uint64_t queueMax; /* the most GPU time a present waited behind, after it */
} BudgetRun;

static BudgetRun budgetLoopAt(unsigned steps, uint64_t gpuNs, uint64_t gapNs, bool budget,
                              uint64_t fifoPastNs, bool waitAsGpu, bool paced, uint64_t refreshNs,
                              uint64_t vblankNs, unsigned deep)
{
    const uint64_t own = 1 * MS, stepNs = 3 * MS, resyncNs = 100 * MS;
    PaceHist h = {0};
    PaceBudget b;
    BudgetRun r = {0};
    uint64_t t = 0, deadline = 0, next = 0, cost = 0, waitNs = 0;
    uint64_t ready[4] = {0, 0, 0, 0};
    unsigned made = 0;
    uint32_t frame = 0, presented = 0, skipFrame = 0;
    bool skipOpen = false, slow = false;

    if (paced) {
        pace_budget_reset_paced(&b, PACE_ALLOW_MAX); /* as window_host.c timer_budget_reset */
    } else {
        pace_budget_reset_unbound(&b, PACE_ALLOW_MAX); /* vsync on: the whole-number rule */
    }
    for (unsigned k = 0; k < steps; k++) {
        t += stepNs;
        if (k % 2 == 0) {
            frame++;
            r.frames++;
        }
        deadline += PERIOD;
        for (;;) {
            const bool newFrame = presented != frame;

            if (pace_late_skip(newFrame, pace_skipped_last(skipOpen, skipFrame, frame), slow, t,
                               deadline, PERIOD) != PACE_SKIP_NONE) {
                skipOpen = true;
                skipFrame = frame;
                break;
            }
            if (!newFrame) {
                /* the cost guard, then the allowance as the last term */
                const bool old = t >= deadline || slow || t + cost > deadline;

                const bool allowed = paced ? pace_budget_allows_paced(&b, false, gpuNs, PERIOD)
                                           : pace_budget_allows(&b, false);

                if (old || (budget && !allowed)) {
                    r.refused += old ? 0u : 1u;
                    t = t < deadline ? deadline : t;
                    break;
                }
            }
            if (gapNs != 0 && next != 0 && t < next) {
                if (next >= deadline) {
                    t = t < deadline ? deadline : t;
                    break;
                }
                t = next;
                continue;
            }
            {
                const uint64_t start = t;
                const uint64_t two = made >= deep ? ready[(made - deep) % 4] : 0;
                const uint64_t prev = made >= 1 ? ready[(made - 1) % 4] : 0;
                const uint64_t fence = two > t ? two - t : 0;
                const uint64_t submit = t + fence + own;

                waitNs = fifoPastNs != 0 && !newFrame && submit < deadline + fifoPastNs
                             ? deadline + fifoPastNs - submit
                             : 0;
                if (vblankNs != 0) {
                    waitNs += (submit / vblankNs + 1) * vblankNs - submit;
                }
                cost = fence + own + waitNs;
                t += cost;
                if (k >= 60 && prev > submit && prev - submit > r.queueMax) {
                    r.queueMax = prev - submit;
                }
                ready[made % 4] = (prev > submit ? prev : submit) + gpuNs;
                made++;
                slow = pace_slow_present(&h, cost, refreshNs, PERIOD, false);
                r.shown += newFrame ? 1u : 0u;
                presented = frame;
                skipOpen = false;
                r.presents++;
                pace_budget_present(&b, newFrame);
                next = gapNs != 0 ? pace_next_present(next, start, gapNs) : 0;
            }
        }
        {
            const uint64_t late = t > deadline ? t - deadline : 0;

            if (k >= 60 && late > r.lateMax) {
                r.lateMax = late;
            }
            r.halfLate += k >= 60 && late >= PERIOD / 2 ? 1u : 0u;
            if (budget) {
                (void)pace_budget_step(&b, late, PERIOD, refreshNs, waitAsGpu ? 0 : waitNs, gpuNs,
                                       stepNs, 0);
            }
        }
        if (t > deadline && t - deadline > resyncNs) {
            r.resyncs++;
            deadline = t;
        }
    }
    r.drops = b.drops;
    r.climbs = b.climbs;
    r.allow = b.allow;
    r.lowest = b.lowest;
    r.arms = b.arms;
    r.refused += b.refused;
    return r;
}

static BudgetRun budgetLoop(unsigned steps, uint64_t gpuNs, uint64_t gapNs, bool budget,
                            uint64_t fifoPastNs, bool waitAsGpu, bool paced)
{
    return budgetLoopAt(steps, gpuNs, gapNs, budget, fifoPastNs, waitAsGpu, paced, REFRESH, 0, 2);
}

/* The timer path with the allowance, 10 s each.  A GPU of 4 ms or 12 ms a
   picture: the steps never end half a period late, nothing binds, the
   presents are the rule before's to the one (at 12 ms the GPU's own pace
   holds them to 1.4 a step, the steps at most 3.5 ms late in this model).
   20 ms a picture: the rule before ends 34 of the 600 steps half a period late
   or more (up to 11.6 ms), as long as it lasts; the allowance drops the in-betweens
   to one a step and only its probes' own steps are late, two a probe, the
   next probe after twice the steps, every frame presented, no resync, the
   presents within one in a hundred of the rule before's.
   FIFO returns 10 ms past the deadline: the display's own wait, excused,
   nothing dropped; the same wait counted as the GPU's drops them. */
static void testBudgetTimerLoop(void)
{
    const uint64_t gap = 1000000000ull / 120;

    for (int g = 0; g < 2; g++) {
        const uint64_t gpu = g ? 12 * MS : 4 * MS;
        const BudgetRun old = budgetLoop(600, gpu, gap, false, 0, false, false);
        const BudgetRun r = budgetLoop(600, gpu, gap, true, 0, false, false);

        CHECK(r.presents == old.presents && r.drops == 0 && r.refused == 0);
        CHECK(r.resyncs == 0 && old.resyncs == 0 && r.lateMax < PERIOD / 2);
        CHECK(r.shown == r.frames && r.allow == PACE_ALLOW_NONE);
    }
    {
        /* Uncapped without vsync: back to back (gap 0), 1 ms a present and a
           GPU of 1 ms, about 13 presents a step held only by the cost guard
           (more than PACE_ALLOW_MAX, which bound them before the allowance
           started unbound): the presents are the rule before's to the one */
        const BudgetRun old = budgetLoop(600, 1 * MS, 0, false, 0, false, false);
        const BudgetRun r = budgetLoop(600, 1 * MS, 0, true, 0, false, false);

        printf("pace_policy_test: back-to-back presents of 1 ms: %u presents (%.1f a step), the "
               "rule before %u, %u refused, %u drops\n",
               r.presents, (double)r.presents / 600.0, old.presents, r.refused, r.drops);
        CHECK(r.presents == old.presents && r.refused == 0 && r.drops == 0);
        CHECK(r.presents > 600u * PACE_ALLOW_MAX && r.allow == PACE_ALLOW_NONE);
    }
    {
        const BudgetRun old = budgetLoop(600, 20 * MS, gap, false, 0, false, false);
        const BudgetRun r = budgetLoop(600, 20 * MS, gap, true, 0, false, false);

        printf("pace_policy_test: a GPU of 20 ms a picture at 120 a second: the rule before %u "
               "presents, %u steps half a period late, the latest %.1f ms; the allowance %u "
               "presents, %u steps, %.1f ms (%u drops, %u probes, %u refused), %u resyncs\n",
               old.presents, old.halfLate, (double)old.lateMax / 1e6, r.presents, r.halfLate,
               (double)r.lateMax / 1e6, r.drops, r.climbs, r.refused, r.resyncs);
        CHECK(old.halfLate >= 30);
        CHECK(r.halfLate <= 2 * r.climbs && r.climbs <= 3 && r.lateMax < PERIOD);
        CHECK(r.halfLate * 5 <= old.halfLate);
        CHECK(r.resyncs == 0 && r.shown == r.frames);
        CHECK(r.drops >= 1 && r.refused > 0);
        CHECK(r.presents * 100 >= old.presents * 99);
        CHECK(r.presents <= 600 && r.presents >= r.frames);
    }
    {
        const BudgetRun old = budgetLoop(600, 2 * MS, 0, false, 10 * MS, false, false);
        const BudgetRun r = budgetLoop(600, 2 * MS, 0, true, 10 * MS, false, false);
        const BudgetRun gpu = budgetLoop(600, 2 * MS, 0, true, 10 * MS, true, false);

        CHECK(r.drops == 0 && r.presents == old.presents && r.refused == 0);
        CHECK(gpu.drops > 0 && gpu.presents < old.presents);
        CHECK(r.resyncs == 0 && gpu.resyncs == 0 && gpu.shown == gpu.frames);
    }
}

/* The GPU's backlog under a hand-over that blocks the game thread, 10
   minutes: a picture a little faster than two steps (30 to 33 ms), a
   present waiting for the picture one or two before.  The in-between
   returns on time and the next new frame's present waits behind it, so the
   late steps are those of new frames only, and the backlog lasts for
   seconds.  Without the allowance 44 to 50 in 100 steps are half a period
   late; with it under 1 in 20 at a cap of 60, under 1 in 8 at 120, no lag
   dropped, the new frames all shown. */
static void testBudgetBacklog(void)
{
    static const struct {
        unsigned deep;
        uint64_t gpuMs;
    } c[] = {{1, 30}, {1, 31}, {1, 32}, {2, 30}, {2, 31}, {2, 32}, {2, 33}};

    for (unsigned i = 0; i < 2 * sizeof c / sizeof c[0]; i++) {
        const unsigned cap = i % 2 ? 120 : 60, n = i / 2;
        const uint64_t gpu = c[n].gpuMs * MS, gap = 1000000000ull / cap;
        const BudgetRun old =
            budgetLoopAt(36000, gpu, gap, false, 0, false, false, REFRESH, 0, c[n].deep);
        const BudgetRun r =
            budgetLoopAt(36000, gpu, gap, true, 0, false, false, REFRESH, 0, c[n].deep);

        printf("pace_policy_test: a GPU of %u ms a picture, a present waiting for the one %u "
               "before, cap %u: %.1f %% of the steps half a period late (without the allowance "
               "%.1f), %u drops, %u presents in 36000 steps, %u resyncs\n",
               (unsigned)c[n].gpuMs, c[n].deep, cap, r.halfLate / 360.0, old.halfLate / 360.0,
               r.drops, r.presents, r.resyncs);
        CHECK(old.halfLate > 36000 * 4 / 10);
        CHECK(r.halfLate < 36000u / (cap == 60 ? 20 : 8));
        CHECK(r.resyncs == 0 && r.shown + 2 >= r.frames);
    }
}

/* A probe's watch counts steps on time: 1000 steps that end late with new
   frames only (what an earlier step left) are not a probe that held; the
   960 on time after them are. */
static void testBudgetWatchLate(void)
{
    PaceBudget b;

    pace_budget_reset_unbound(&b, PACE_ALLOW_MAX);
    (void)budgetSteps(&b, 2, 1, false, 12 * MS, 0, 20 * MS);
    CHECK(b.allow == 0);
    (void)budgetSteps(&b, PACE_PROBE_WAIT, 1, true, 0, 0, 20 * MS);
    CHECK(b.allow == PACE_ALLOW_NONE);
    (void)budgetSteps(&b, 1000, 1, true, 12 * MS, 0, 20 * MS);
    CHECK(b.probesHeld == 0 && b.allow == PACE_ALLOW_NONE);
    (void)budgetSteps(&b, PACE_PROBE_WAIT_MAX, 1, true, 0, 0, 20 * MS);
    CHECK(b.probesHeld == 1 && b.probesFailed == 0);
}

/* The timer path paced by the GPU (pace_budget_reset_paced; issue 130,
   v0.9.4): with the GPU's time known the budget is a balance of GPU time
   within a period either way (every present owes the GPU's time, every
   step pays a period, an in-between only while the balance stays within a
   period owed), so the presents average period / GPU a step with no step
   term.  A game frame every two steps (the game's own 30), 8 presents
   wanted, a 0.5 ms step, 120 steps (2 s):
   12 ms a picture: 1,1,2 a step, 166 presents (83 a second; a whole number
   a step held it to 1, 60 a second), the budget 1.4 a step;
   9 ms: 1,2,2,2,2,2, 222 (111 a second), 1.9 a step;
   17 ms: 117 (58 a second), never two in a step, 1.0;
   20 ms (the phone at 2x): 100 (50 a second: the new frames and two
   in-betweens every six steps), 0.8;
   25 ms: 80 (40 a second: one in-between every six steps), 0.7;
   29 ms (the phone at Auto): 69 (34.5 a second, the GPU's own pace: the
   balance kept in hand up to a picture's GPU time where that is over a
   period; a period in hand left the new frames only, 30 a second, issue
   230's model), 0.6;
   1 ms: 8 a step never refused, the budget "not held".
   The balance never ends a step more than a period owed (the lowest:
   12 and 9 ms 0.003 ms in hand, 17 ms 0.3 owed, 20 ms 3.3, 25 ms 8.3,
   29 ms 12.3),
   no step is late in any of them, nothing drops.  A new frame every step
   that the GPU cannot keep up with (29 ms): the balance held at a period
   owed, never past it, no in-between.  No GPU time (0: no timestamps): the
   whole-number allowance as testBudgetUnbound (15 a step never refused,
   two late steps of 15 drop to 8, the probe after 120 steps unbound
   again).  The safety net: a step 10 ms late leaves the balance at 0 and
   arms; a second late step drops to 1 held 60 steps (no in-between at 1
   whatever the balance) and the 60th is straight back (the budget the
   gate, climbPaced), then two at once from a period in hand; a step past its
   due time by less than half a period halves a balance in hand.  Paced
   with vsync off or mailbox (a present never waits for the display), not
   under FIFO. */
static void testBudgetPaced(void)
{
    static const struct {
        unsigned gpuMs, total, tenths, most;
        int64_t lowNs;
    } rates[] = {
        {12, 166, 14, 2, 3000},    {9, 222, 19, 2, 3000},    {17, 117, 10, 1, -317000},
        {20, 100, 8, 1, -3317000}, {25, 80, 7, 1, -8317000}, {29, 69, 6, 1, -12317000},
    };

    const uint64_t step = MS / 2;
    unsigned c[120];
    PaceBudget b;

    CHECK(pace_budget_paced_mode(false, false) && pace_budget_paced_mode(true, true));
    CHECK(!pace_budget_paced_mode(true, false));

    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    CHECK(b.paced && b.unbind && b.allow == PACE_ALLOW_NONE && b.max == PACE_ALLOW_MAX);
    CHECK(b.balanceNs == 0 && b.pacedTenths == PACE_PACED_UNKNOWN && b.pacedChanges == 0);
    for (unsigned i = 0; i < sizeof(rates) / sizeof(rates[0]); i++) {
        unsigned most = 0;

        pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
        CHECK(pacedSteps(&b, 120, 8, 2, rates[i].gpuMs * MS, step, 0, c) == rates[i].total);
        for (unsigned k = 0; k < 120; k++) {
            most = c[k] > most ? c[k] : most;
        }
        printf("pace_policy_test: paced, %u ms a picture: %u presents in 120 steps (%.1f a "
               "second), at most %u a step, the lowest balance %.1f ms\n",
               rates[i].gpuMs, rates[i].total,
               (double)rates[i].total / 120.0 * 1e9 / (double)PERIOD, most,
               (double)pacedLowNs / 1e6);
        CHECK(most == rates[i].most && pacedLowNs == rates[i].lowNs);
        CHECK(pacedLowNs >= -(int64_t)PERIOD && b.balanceNs <= (int64_t)PERIOD);
        CHECK(b.pacedTenths == rates[i].tenths && b.pacedChanges == 1 && b.refused == 120);
        CHECK(b.arms == 0 && b.drops == 0 && b.allow == PACE_ALLOW_NONE);
    }
    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    (void)pacedSteps(&b, 120, 8, 2, 12 * MS, step, 0, c);
    CHECK(c[0] == 1 && c[1] == 1 && c[2] == 2 && c[3] == 1 && c[4] == 1 && c[5] == 2);
    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    (void)pacedSteps(&b, 120, 8, 2, 9 * MS, step, 0, c);
    CHECK(c[0] == 1 && c[1] == 2 && c[2] == 2 && c[3] == 2 && c[4] == 2 && c[5] == 2);
    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    (void)pacedSteps(&b, 120, 8, 2, 25 * MS, step, 0, c);
    CHECK(c[0] == 1 && c[1] == 0 && c[2] == 1 && c[3] == 0 && c[4] == 1 && c[5] == 1);

    /* a new frame every step on a GPU slower than them: a period owed, no
       more, and no in-between */
    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    CHECK(pacedSteps(&b, 120, 8, 1, 29 * MS, step, 0, NULL) == 120 && b.refused == 120);
    CHECK(b.balanceNs == -(int64_t)PERIOD && pacedLowNs == -(int64_t)PERIOD);

    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    CHECK(pacedSteps(&b, 120, 8, 1, 1 * MS, step, 0, NULL) == 960 && b.refused == 0);
    CHECK(b.pacedTenths == PACE_PACED_HIGH && b.allow == PACE_ALLOW_NONE);

    /* no GPU time: the whole-number allowance and its probing climb */
    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    CHECK(pacedSteps(&b, 600, 15, 1, 0, step, 0, NULL) == 15u * 600 && b.refused == 0);
    CHECK(b.pacedTenths == PACE_PACED_UNKNOWN && b.balanceNs == 0);
    CHECK(budgetSteps(&b, 2, 15, true, 10 * MS, 0, 0) == 1 && b.allow == PACE_ALLOW_MAX);
    CHECK(budgetSteps(&b, PACE_ALLOW_HOLD + PACE_ALLOW_CLIMB_STEP - 1, 1, true, 0, 0, 0) == 0);
    CHECK(b.allow == PACE_ALLOW_MAX);
    CHECK(budgetSteps(&b, 1, 1, true, 0, 0, 0) == 1 && b.allow == PACE_ALLOW_NONE);
    CHECK(b.climbs == 1 && !b.climbPaced);

    /* the safety net at 12 ms a picture */
    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    (void)pacedSteps(&b, 30, 8, 1, 12 * MS, step, 0, NULL);
    pace_budget_present(&b, true);
    pace_budget_present(&b, false);
    CHECK(!pace_budget_step(&b, 10 * MS, PERIOD, REFRESH, 0, 12 * MS, step, 0));
    CHECK(b.arms == 1 && b.drops == 0 && b.balanceNs == 0 && b.allow == PACE_ALLOW_NONE);
    pace_budget_present(&b, true);
    pace_budget_present(&b, false);
    CHECK(pace_budget_step(&b, 11 * MS, PERIOD, REFRESH, 0, 12 * MS, step, 0));
    CHECK(b.allow == 1 && b.drops == 1 && b.hold == PACE_ALLOW_HOLD && b.balanceNs == 0);
    CHECK(pacedSteps(&b, PACE_ALLOW_HOLD - 1, 8, 1, 12 * MS, step, 0, NULL) == PACE_ALLOW_HOLD - 1);
    CHECK(b.allow == 1 && b.hold == 1 && b.balanceNs == (int64_t)PERIOD && b.climbs == 0);
    CHECK(pacedSteps(&b, 1, 8, 1, 12 * MS, step, 0, NULL) == 1);
    CHECK(b.allow == PACE_ALLOW_NONE && b.climbs == 1 && b.climbPaced);
    CHECK(b.sinceDrop == PACE_ALLOW_HOLD && b.dropMost == 0);
    /* back home with a period in hand: two at once */
    CHECK(pacedSteps(&b, 1, 8, 1, 12 * MS, step, 0, NULL) == 2);
    /* past its due time by less than half a period: half the balance in hand */
    {
        PaceBudget e;

        pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
        (void)pacedSteps(&b, 4, 1, 1, 12 * MS, step, 0, NULL);
        e = b;
        (void)pacedSteps(&b, 1, 1, 1, 12 * MS, step, 0, NULL);
        (void)pacedSteps(&e, 1, 1, 1, 12 * MS, step, 3 * MS, NULL);
        CHECK(b.balanceNs == (int64_t)PERIOD && e.balanceNs == b.balanceNs / 2 && e.arms == 0);
        CHECK(e.halved == 1 && e.wakeOnly == 0 && b.halved == 0);
    }
    /* past its due time by the pacer's wake alone (the window reads the
       clock after its sleep to the due time): on time, the balance kept;
       a nanosecond more is late and halves it (the phone's cliff: halved on
       every wake, none in-between from 20 ms a picture on) */
    {
        PaceBudget w, x;
        char t[400];

        pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
        (void)pacedSteps(&b, 4, 1, 1, 12 * MS, step, 0, NULL);
        w = x = b;
        (void)pacedSteps(&b, 1, 1, 1, 12 * MS, step, 0, NULL);
        (void)pacedSteps(&w, 1, 1, 1, 12 * MS, step, PACE_WAKE_START_NS, NULL);
        (void)pacedSteps(&x, 1, 1, 1, 12 * MS, step, PACE_WAKE_START_NS + 1, NULL);
        CHECK(w.balanceNs == b.balanceNs && x.balanceNs == b.balanceNs / 2);
        CHECK(w.wakeOnly == 1 && w.wakeMaxNs == PACE_WAKE_START_NS && w.halved == 0);
        CHECK(x.wakeOnly == 0 && x.halved == 1 && w.arms == 0 && x.arms == 0);
        pace_budget_block_text(&w, 0, 0, 0, 12 * MS, true, "GPU not timed yet", t, sizeof(t));
        CHECK(strstr(t, "; the balance halved by 0 steps late, 1 steps past their due time by "
                        "the wake alone (at most 0.50 ms), the wake allowance 0.50 ms (the start "
                        "value: 0 of 16 sleeps measured); charged") != NULL);
        /* the device's measured wake in force: 1.5 ms on time under a
           measured 1.6, halving under a measured 0.05 */
        {
            PaceWake slow, quick;
            PaceBudget y = b, z = b;

            pace_wake_reset(&slow);
            pace_wake_reset(&quick);
            for (unsigned i = 0; i < 64; i++) {
                pace_wake_note(&slow, (uint64_t)(i % 17) * 100000ull);
                pace_wake_note(&quick, 20000ull + (uint64_t)(i % 3) * 10000ull);
            }
            y.wake = &slow;
            z.wake = &quick;
            (void)pacedSteps(&y, 1, 1, 1, 12 * MS, step, 1500000ull, NULL);
            (void)pacedSteps(&z, 1, 1, 1, 12 * MS, step, 60000ull, NULL);
            CHECK(pace_wake_ns(&slow) == 1600000ull && pace_wake_ns(&quick) == PACE_WAKE_FLOOR_NS);
            CHECK(y.wakeOnly == 1 && y.halved == 0 && z.wakeOnly == 0 && z.halved == 1);
            pace_budget_block_text(&y, 0, 0, 0, 12 * MS, true, "-", t, sizeof(t));
            CHECK(strstr(t, "(at most 1.50 ms), the wake allowance 1.60 ms (the second latest of "
                            "the last 64 sleeps' wakes); charged") != NULL);
            pace_budget_block_text(&z, 0, 0, 0, 12 * MS, true, "-", t, sizeof(t));
            CHECK(
                strstr(t, "the wake allowance 0.05 ms (the floor: the sleeps' 0.04 ms); charged") !=
                NULL);
        }
        pace_budget_block(&w);
        CHECK(w.wakeOnly == 0 && w.wakeMaxNs == 0 && w.halved == 0);
        /* the phone's step: 26.4 ms a picture, a game frame every two steps,
           every step past its due time by 0.2 ms: about 1.26 a step
           (37.8 a second over 59.94 steps), where every wake halving the
           balance held it to the new frames alone (0.5 a step) */
        pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
        {
            const unsigned n = pacedSteps(&b, 600, 8, 2, 26400000ull, step, 200000ull, NULL);

            printf("pace_policy_test: paced, 26.4 ms a picture, every step 0.2 ms past its due "
                   "time: %u presents in 600 steps\n",
                   n);
            CHECK(n >= 375 && n <= 380 && b.halved == 0 && b.wakeOnly == 600);
        }
    }
}

/* The FIFO fallback's pacing (window_host.c, present_fallback.h): vsync
   off on a 120 Hz display (refresh 8.33 ms) whose presents went FIFO, the
   game's period 16.68 ms, a GPU of 28 ms a picture (the stock Adreno 740 at
   3x), framerate 60: vsync off is still the paced mode whatever the
   present mode (pace_budget_paced_mode), every present waits for the next
   vblank at most a refresh, back to back: the GPU's own pace, 35.7 presents
   a second (the game's own 30 before the balance kept a picture's time in
   hand), every frame shown, no step late, nothing armed or dropped, no
   resync. */
static void testBudgetFifo120(void)
{
    const uint64_t refresh = 8333333ull;
    const BudgetRun r = budgetLoopAt(600, 28 * MS, 0, true, 0, false,
                                     pace_budget_paced_mode(false, false), refresh, refresh, 2);
    const double sec = 600.0 * (double)PERIOD / 1e9;

    printf("pace_policy_test: FIFO at 120 Hz, vsync off, GPU 28 ms a picture: %u presents (%.1f a "
           "second), latest step %.1f ms, %u arms, %u drops\n",
           r.presents, (double)r.presents / sec, (double)r.lateMax / 1e6, r.arms, r.drops);
    CHECK(pace_budget_paced_mode(false, false));
    CHECK(r.frames == 300 && r.presents >= 300 && r.shown == r.frames);
    /* the GPU's own pace (35.7 a second), no more */
    CHECK((uint64_t)r.presents * 28 * MS <= 601u * PERIOD &&
          (uint64_t)r.presents + 5 >= 600u * PERIOD / (28 * MS));
    CHECK(r.drops == 0 && r.arms == 0 && r.resyncs == 0);
    CHECK(r.lateMax < PERIOD / 4 && r.allow == PACE_ALLOW_NONE);
}

/* The timer path paced by the GPU under the same fake clock (Uncapped
   without vsync: back to back, gap 0; a game frame every two steps, a 3 ms
   step).  12, 9, 17, 20 and 25 ms a picture: no step ends a quarter of a
   period late, nothing drops, every frame presented, no resync, no picture
   waits behind more than one picture of the GPU's time (12 ms 11.0, 9 ms
   8.0, 17 ms 16.0, 20 ms 19.0, 25 ms 24.0), and the presents are the GPU's own
   pace (834, 1112, 588, 500, 400 in 10 s: at least 600 x period / GPU less
   5) without asking the GPU for more than the time there was (presents x
   GPU within 601 periods); at 20 ms the whole-number allowance ended steps
   13 ms late and dropped.  29 ms (the phone at Auto): the GPU's own pace,
   34 a second (the new frames only, the game's 30, before the balance kept
   a picture's time in hand), no picture waiting behind more than one
   picture's GPU time (20 ms 19.0, 25 ms 24.0).  1 ms: the presents of the whole-number rule to the
   one (13 a step, held only by the cost guard). */
/* The pacer's wake measured (pace_wake_note): the start value until 16
   sleeps, then the second latest of the last 64 within the floor and the
   ceiling; an outlier passes, a wake that recurs is taken; the window rolls */
/* The balance settled by the pictures' own GPU times (pace_budget_settle):
   a step's end charges each present the GPU figure in force (the median),
   a picture's record gives the charge less its own time back, within the
   balance's bounds; with none charged it settles nothing, untimed it
   settles at the charge, at most PACE_SETTLE_MAX wait.  As a rate: the
   Pixel 4 XL's pause menu (rc27: 31 of 404 pictures keep frames of about
   1.2 ms, the rest 24.7 ms, the median charged) on the allowance alone,
   new frames every other step, in-betweens while it allows, each record
   two pictures late: settled, the presents reach 0.97 of 600 x period /
   the mean picture; charged the median alone, 600 x period / 24.7 (405). */
static void testBudgetSettle(void)
{
    PaceBudget b;

    pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
    pace_budget_present(&b, true);
    (void)pace_budget_step(&b, 0, PERIOD, REFRESH, 0, 24 * MS, MS / 2, 0);
    CHECK(b.balanceNs == (int64_t)PERIOD - 24 * (int64_t)MS && b.unsettled == 1);
    pace_budget_settle(&b, true, 1200000ull);
    CHECK(b.balanceNs == (int64_t)PERIOD - 1200000 && b.unsettled == 0);
    CHECK(b.ownNs == 1200000ull && b.ownCount == 1 && b.chargedNs == 24 * MS);
    pace_budget_settle(&b, true, 1200000ull); /* none charged: nothing settled */
    CHECK(b.balanceNs == (int64_t)PERIOD - 1200000 && b.ownCount == 2);
    for (unsigned i = 0; i < 12; i++) {
        pace_budget_present(&b, false);
    }
    (void)pace_budget_step(&b, 0, PERIOD, REFRESH, 0, 24 * MS, MS / 2, 0);
    CHECK(b.unsettled == PACE_SETTLE_MAX && b.balanceNs == -(int64_t)PERIOD);
    pace_budget_settle(&b, false, 0); /* untimed: at the charge */
    CHECK(b.unsettled == PACE_SETTLE_MAX - 1 && b.balanceNs == -(int64_t)PERIOD);
    for (unsigned i = 0; i < 7; i++) {
        pace_budget_settle(&b, true, 0); /* 7 x 24 ms back, the ceiling 24 ms */
    }
    CHECK(b.unsettled == 0 && b.balanceNs == 24 * (int64_t)MS && b.ceilNs > 0);
    for (int settle = 0; settle < 2; settle++) {
        uint64_t own[8];
        unsigned presents = 0, made = 0, recs = 0;
        double sum = 0.0;
        const uint64_t g = 24700000ull;

        pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
        for (unsigned k = 0; k < 600; k++) {
            if (settle) {
                while (recs + 2 < made) {
                    pace_budget_settle(&b, true, own[recs++ % 8]);
                }
            }
            for (bool fresh = k % 2 == 0; fresh || pace_budget_allows_paced(&b, false, g, PERIOD);
                 fresh = false) {
                own[made % 8] = made % 13 == 6 ? 1200000ull : g;
                sum += (double)own[made++ % 8];
                pace_budget_present(&b, fresh);
                presents++;
            }
            (void)pace_budget_step(&b, 0, PERIOD, REFRESH, 0, g, MS / 2, 0);
        }
        const double mean = sum / presents;

        printf("pace_policy_test: the pause menu's pictures on the allowance, %s: %u presents in "
               "600 steps, 600 x period / the mean %.1f ms = %.0f, / the median %.0f\n",
               settle ? "settled" : "charged the median", presents, mean / 1e6,
               600.0 * (double)PERIOD / mean, 600.0 * (double)PERIOD / (double)g);
        CHECK(!settle || presents >= 0.97 * 600.0 * (double)PERIOD / mean);
        CHECK(settle || presents <= 600.0 * (double)PERIOD / (double)g + 2.0);
    }
}

static void testWake(void)
{
    PaceWake w;
    char t[128];

    pace_wake_reset(&w);
    CHECK(pace_wake_ns(&w) == PACE_WAKE_START_NS && pace_wake_ns(NULL) == PACE_WAKE_START_NS);
    pace_wake_text(&w, t, sizeof(t));
    CHECK(strcmp(t, "the start value: 0 of 16 sleeps measured") == 0);
    for (unsigned i = 0; i < 15; i++) {
        pace_wake_note(&w, 100000ull);
    }
    CHECK(pace_wake_ns(&w) == PACE_WAKE_START_NS);
    pace_wake_note(&w, 100000ull);
    CHECK(pace_wake_ns(&w) == 100000ull);
    /* one outlier: the second latest stays 0.1 ms; a second: taken */
    pace_wake_note(&w, 9 * MS);
    CHECK(pace_wake_ns(&w) == 100000ull);
    pace_wake_note(&w, 300000ull);
    CHECK(pace_wake_ns(&w) == 300000ull);
    /* the outlier and the 0.3 ms leave the window after 64 more */
    for (unsigned i = 0; i < 64; i++) {
        pace_wake_note(&w, 200000ull);
    }
    CHECK(pace_wake_ns(&w) == 200000ull && w.n == PACE_WAKE_WINDOW);
    pace_wake_text(&w, t, sizeof(t));
    CHECK(strcmp(t, "the second latest of the last 64 sleeps' wakes") == 0);
    /* the floor and the ceiling */
    for (unsigned i = 0; i < 64; i++) {
        pace_wake_note(&w, 10000ull);
    }
    CHECK(pace_wake_ns(&w) == PACE_WAKE_FLOOR_NS && w.rawNs == 10000ull);
    pace_wake_text(&w, t, sizeof(t));
    CHECK(strcmp(t, "the floor: the sleeps' 0.01 ms") == 0);
    for (unsigned i = 0; i < 64; i++) {
        pace_wake_note(&w, 6 * MS);
    }
    CHECK(pace_wake_ns(&w) == PACE_WAKE_CEIL_NS);
    pace_wake_text(&w, t, sizeof(t));
    CHECK(strcmp(t, "the ceiling: the sleeps' 6.00 ms") == 0);
    /* the idle ask's wait, not idle: a sleep's end when begun before the
       deadline, the step's own lateness when begun at or past it */
    CHECK(pace_idle_wait_slept(10 * MS, 16 * MS));
    CHECK(pace_idle_wait_slept(16 * MS - 1u, 16 * MS));
    CHECK(!pace_idle_wait_slept(16 * MS, 16 * MS));
    CHECK(!pace_idle_wait_slept(18 * MS, 16 * MS));
}

static void testBudgetPacedLoop(void)
{
    static const unsigned gpus[] = {12, 9, 17, 20, 25};

    for (unsigned i = 0; i < sizeof(gpus) / sizeof(gpus[0]); i++) {
        const uint64_t gpu = gpus[i] * MS;
        const BudgetRun old = budgetLoop(600, gpu, 0, true, 0, false, false);
        const BudgetRun r = budgetLoop(600, gpu, 0, true, 0, false, true);

        printf("pace_policy_test: paced, back to back, GPU %u ms a picture: %u presents (%.2f a "
               "step), latest step %.1f ms, queue %.1f ms, %u drops; the whole-number allowance "
               "%u presents, latest step %.1f ms, %u drops\n",
               gpus[i], r.presents, (double)r.presents / 600.0, (double)r.lateMax / 1e6,
               (double)r.queueMax / 1e6, r.drops, old.presents, (double)old.lateMax / 1e6,
               old.drops);
        CHECK(r.lateMax < PERIOD / 4 && r.drops == 0 && r.resyncs == 0);
        /* no picture waits behind more than one picture of the GPU's time
           (a period where the GPU is quicker than one) */
        CHECK(r.shown == r.frames && r.allow == PACE_ALLOW_NONE &&
              r.queueMax <= (gpu > PERIOD ? gpu : PERIOD));
        CHECK((uint64_t)r.presents * gpu <= 601u * PERIOD);
        CHECK((uint64_t)r.presents + 5 >= 600u * PERIOD / gpu);
        if (gpus[i] == 20) {
            CHECK(old.lateMax >= PERIOD / 2 && old.drops >= 1);
        }
    }
    {
        const BudgetRun r = budgetLoop(600, 29 * MS, 0, true, 0, false, true);

        /* the GPU's own pace, 34 a second, not the game's 30 */
        CHECK(r.presents + 5 >= 600u * PERIOD / (29 * MS) &&
              r.presents * (29 * MS) <= 601u * PERIOD);
        CHECK(r.presents > r.frames && r.shown == r.frames && r.lateMax < PERIOD / 4);
        CHECK(r.drops == 0 && r.resyncs == 0);
    }
    {
        const BudgetRun old = budgetLoop(600, 1 * MS, 0, true, 0, false, false);
        const BudgetRun r = budgetLoop(600, 1 * MS, 0, true, 0, false, true);

        CHECK(r.presents == old.presents && r.refused == 0 && r.drops == 0);
    }
}

/* Issue 126's disc waits (the reporter's D3D11 log: steps of 16 to 123 ms
   waiting for 16-sector reads on a z: drive, each late step under the
   lock's one present a step dropping it to 0): the lock (n 1, 60 Hz, a new
   frame every two steps) with three steps 100 ms late, each with the step's
   wait for the disc.  100 ms of disc wait excuses them (nothing armed or
   dropped, three counted in discExcused); none, or 20 ms (100 > 20 + half
   a refresh), drops to 0 as before.  The edge: late by the wait and half a
   refresh is excused, a nanosecond more is not.  The timer path paced by
   the GPU: the same steps with the wait drop nothing and keep the balance.
   The drop line names the step's disc wait when it had one, and is the
   line without it when it had none. */
static void testBudgetDiscWait126(void)
{
    const uint64_t lockPeriod = 16667ull * 1000;
    const PaceBudgetWaits w0 = {22700000ull, 14600000ull, 16200000ull, 22 * MS, 2 * MS,
                                lockPeriod,  false,       true,        0};
    char t[400];

    for (int c = 0; c < 3; c++) {
        static const uint64_t disc[3] = {100 * MS, 0, 20 * MS};
        BudgetSeq q = {.periodNs = lockPeriod,
                       .refreshNs = lockPeriod,
                       .gpuNs = 22 * MS,
                       .stepNs = 2 * MS,
                       .discNs = disc[c]};

        pace_budget_reset(&q.b, 1);
        seqSteps(&q, 3, 1, 2, 100 * MS, 1, 0);
        if (c == 0) {
            CHECK(q.b.drops == 0 && q.b.arms == 0 && q.b.allow == 1);
            CHECK(q.b.discExcused == 3 && q.b.lateMaxNs == 100 * MS);
        } else {
            CHECK(q.b.drops == 1 && q.b.allow == 0 && q.b.discExcused == 0);
        }
        if (c == 2) {
            PaceBudgetWaits w = w0;

            w.discNs = q.discNs;
            pace_budget_event_text(&q.b, PACE_BUDGET_TEXT_DROP, &w, t, sizeof(t));
            CHECK(textIs(t, "presents held to 0 a step: the step ended 100.0 ms late after 1 "
                            "presents, 1 steps after one 100.0 ms late after 1 (the last present "
                            "22.7 ms, waited 14.6 ms for the GPU and 16.2 ms for the display; GPU "
                            "span 22.0 ms a replay, disc wait 20.0 ms); back to 1 a step after "
                            "120 steps on time: a probe"));
        }
        if (c == 1) {
            pace_budget_event_text(&q.b, PACE_BUDGET_TEXT_DROP, &w0, t, sizeof(t));
            CHECK(textIs(t, "presents held to 0 a step: the step ended 100.0 ms late after 1 "
                            "presents, 1 steps after one 100.0 ms late after 1 (the last present "
                            "22.7 ms, waited 14.6 ms for the GPU and 16.2 ms for the display; GPU "
                            "span 22.0 ms a replay); back to 1 a step after 120 steps on time: a "
                            "probe"));
        }
    }
    for (int over = 0; over < 2; over++) {
        /* late by exactly the wait and half a refresh, then a nanosecond more */
        BudgetSeq q = {.periodNs = lockPeriod,
                       .refreshNs = lockPeriod,
                       .gpuNs = 22 * MS,
                       .stepNs = 2 * MS,
                       .discNs = 30 * MS};

        pace_budget_reset(&q.b, 1);
        seqSteps(&q, 3, 1, 2, 30 * MS + lockPeriod / 2 + (uint64_t)over, 1, 0);
        CHECK(q.b.drops == (unsigned)over && q.b.discExcused == (over ? 0u : 3u));
    }
    {
        /* the timer path paced by the GPU (vsync off): the excused steps
           are not late, so the balance is kept */
        PaceBudget b;

        pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
        for (int k = 0; k < 10; k++) {
            pace_budget_present(&b, k % 2 == 0);
            pace_budget_present(&b, false);
            (void)pace_budget_step(&b, k % 3 == 2 ? 100 * MS : 0, PERIOD, REFRESH, 0, 5 * MS,
                                   MS / 2, k % 3 == 2 ? 100 * MS : 0);
        }
        CHECK(b.drops == 0 && b.arms == 0 && b.allow == PACE_ALLOW_NONE);
        CHECK(b.discExcused == 3 && b.balanceNs > 0);
        /* the same steps without the wait: armed, then dropped */
        pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
        for (int k = 0; k < 10; k++) {
            pace_budget_present(&b, k % 2 == 0);
            pace_budget_present(&b, false);
            (void)pace_budget_step(&b, k % 3 == 2 ? 100 * MS : 0, PERIOD, REFRESH, 0, 5 * MS,
                                   MS / 2, 0);
        }
        CHECK(b.drops >= 1 && b.discExcused == 0);
    }
}

/* The step-deadline rule's arithmetic (pace_policy.h pace_rt_step_miss,
   PaceStepEst, PaceRtPipe, pace_rt_further_ask, pace_rt_as_made; the
   model's rates are pace_loop_test.c testStepRule's): at the NTSC period
   (16.683 ms), a 4.5 ms step and the 2 ms margin the slack is 10.18 ms, a
   further present held only when the next step would start later than
   that past its due time, or the one after it behind the next new frame's
   picture */
static void testStepRule(void)
{
    const uint64_t P = 16683333ull, step = 4500000ull;
    const uint64_t slack = P - step - PACE_RT_STEP_MARGIN_NS;
    const PaceRtPipe none = {0, {0, 0}};
    PaceRtAsk q;
    char t[512];

    /* as made: vsync off, uncapped, the timer path, the render thread on; never else */
    CHECK(pace_rt_as_made(false, true, false, true));
    CHECK(!pace_rt_as_made(true, true, false, true));
    CHECK(!pace_rt_as_made(false, false, false, true)); /* a cap, or Original */
    CHECK(!pace_rt_as_made(false, true, true, true));
    CHECK(!pace_rt_as_made(false, true, false, false)); /* the render thread off: its cost guards */

    /* the step's estimate: up at once, down an eighth a step.  A miss of
       the pictures' under the floor (2 ms) changes nothing; over it the
       margin widens by its lateness at once, falling an eighth a step, and
       the miss is judged two steps on, once the GPU's records around it
       are in (none here: counted); the third counted within 300 steps
       plans the whole period for at most 120 steps (PACEBACK: no doubling
       to 480, no halving by clean spells; v0.11.4 began it at the third
       miss's own step) */
    {
        PaceStepEst e;

        memset(&e, 0, sizeof e);
        CHECK(pace_step_est_ns(&e, P) == P); /* none yet: the whole period */
        CHECK(pace_step_plan_normal_ns(&e, true, P) == P);
        CHECK(pace_step_est_note(&e, step, false, 0, false) == PACE_STEP_NONE);
        CHECK(e.estNs == step && pace_step_est_ns(&e, P) == step && e.steps == 1);
        pace_step_est_note(&e, 10 * MS, false, 0, false);
        CHECK(e.estNs == 10 * MS);
        pace_step_est_note(&e, step, false, 0, false);
        CHECK(e.estNs == 9312500ull);
        /* under the floor (rc9: 0.0-0.6 ms): nothing changed, nothing to judge */
        CHECK(pace_step_est_note(&e, 0, true, MS, true) == PACE_STEP_SMALL);
        CHECK(pace_step_est_note(&e, 0, true, PACE_STEP_MISS_FLOOR_NS - 1, true) ==
              PACE_STEP_SMALL);
        CHECK(e.widenNs == 0 && e.backoff == 0 && e.pending == 0 && e.backoffs == 0);
        CHECK(e.misses == 2 && e.pictureMisses == 2 && e.smallMisses == 2 && e.widens == 0);
        CHECK(pace_step_est_ns(&e, P) == 9312500ull);
        /* over it (step 6): the margin wider by the lateness at once, an
           eighth less a step; judged at step 8 */
        CHECK(pace_step_est_note(&e, 0, true, 3 * MS, true) == PACE_STEP_WIDEN);
        CHECK(e.widenNs == 3 * MS && e.pending == 1 && e.widens == 1 && e.backoff == 0);
        CHECK(e.ev.judged == PACE_STEP_UNJUDGED && e.pend[0].at == 6u);
        CHECK(pace_step_est_ns(&e, P) == 9312500ull + 3 * MS);
        CHECK(pace_step_est_note(&e, 0, false, 0, false) == PACE_STEP_NONE);
        CHECK(e.widenNs == 2625000ull && pace_step_est_ns(&e, P) == 11937500ull);
        CHECK(e.pending == 1 && e.ev.judged == PACE_STEP_UNJUDGED);
        /* the game's own miss widens nothing; the miss at step 6 judged:
           counted (no record came: no outlier) */
        CHECK(pace_step_est_note(&e, 0, true, 13 * MS, false) == PACE_STEP_NONE);
        CHECK(e.widenNs == 2296875ull && e.gameMisses == 1 && e.pending == 0);
        CHECK(e.ev.judged == PACE_STEP_COUNTED && e.ev.miss.at == 6u && e.ev.miss.lateNs == 3 * MS);
        CHECK(e.ev.miss.picNs == 0 && e.counted == 1 && pace_step_est_recent(&e) == 1u);
        /* a second over the floor (step 9): wider again */
        CHECK(pace_step_est_note(&e, 0, true, 4 * MS, true) == PACE_STEP_WIDEN);
        CHECK(e.widenNs == 6009766ull && e.backoff == 0);
        /* the third (step 10): the back-off begins once it is judged, at
           step 12; step 11 judges step 9's */
        CHECK(pace_step_est_note(&e, 0, true, 2 * MS, true) == PACE_STEP_WIDEN);
        CHECK(e.ev.judged == PACE_STEP_UNJUDGED && e.pending == 2 && e.backoff == 0);
        CHECK(pace_step_est_note(&e, 0, false, 0, false) == PACE_STEP_NONE);
        CHECK(e.ev.judged == PACE_STEP_COUNTED && !e.ev.began && e.backoff == 0);
        CHECK(pace_step_est_recent(&e) == 2u && e.pending == 1);
        CHECK(pace_step_est_note(&e, 0, false, 0, false) == PACE_STEP_NONE);
        CHECK(e.ev.judged == PACE_STEP_COUNTED && e.ev.began && e.ev.miss.at == 10u);
        CHECK(e.backoff == PACE_STEP_BACKOFF_STEPS && e.backoffs == 1 && e.widens == 3);
        CHECK(e.cnt[0].at == 10u && e.cnt[1].at == 9u && e.cnt[2].at == 6u && e.recent == 3u);
        CHECK(e.cnt[2].lateNs == 3 * MS && e.cnt[1].lateNs == 4 * MS && e.cnt[0].lateNs == 2 * MS);
        CHECK(pace_step_est_ns(&e, P) == P && e.missMaxNs == 13 * MS);
        /* backed off: the plan the whole period, the normal plan beside it */
        CHECK(pace_step_plan_ns(&e, true, P) == P && pace_step_plan_ns(&e, false, P) == P);
        CHECK(pace_step_plan_normal_ns(&e, true, P) == e.estNs + e.widenNs);
        /* at its limit of 120 steps it ends */
        for (unsigned i = 1; i < PACE_STEP_BACKOFF_STEPS; i++) {
            pace_step_est_note(&e, step, false, 0, false);
        }
        CHECK(e.backoff == 1 && e.ev.ended == PACE_STEP_END_NONE);
        pace_step_est_note(&e, step, false, 0, false);
        CHECK(e.backoff == 0 && e.ev.ended == PACE_STEP_END_LIMIT && e.limitEnds == 1);
        CHECK(e.ev.endSteps == PACE_STEP_BACKOFF_STEPS && e.ev.endFrames == 0 && e.fitEnds == 0);
        /* the widening gone, the estimate back down */
        CHECK(e.estNs == 4500007ull && e.widenNs == 0 && pace_step_est_ns(&e, P) == 4500007ull);
        CHECK(e.steps == 132u && pace_step_est_recent(&e) == 2u);
        /* a fourth inside the window of the two before it (step 133): 120
           steps again, not 240 */
        CHECK(pace_step_est_note(&e, step, true, 3 * MS, true) == PACE_STEP_WIDEN);
        pace_step_est_note(&e, step, false, 0, false);
        CHECK(e.backoff == 0);
        pace_step_est_note(&e, step, false, 0, false);
        CHECK(e.ev.began && e.backoff == PACE_STEP_BACKOFF_STEPS && e.backoffs == 2);
        /* the evidence: a judgement only while backed off, the frame's
           first ask (a later one changes nothing), fifteen frames in a row
           of 33.4 ms (half a second) */
        CHECK(pace_step_fit_frames(2u * 16683333ull) == 15u);
        CHECK(pace_step_fit_frames(0) == 15u);
        CHECK(pace_step_fit_frames(40 * MS) == 13u); /* PAL: 12.5 rounded up */
        CHECK(pace_step_fit_frames(16683333ull) == 30u);
        CHECK(pace_step_fit_frames(2000 * MS) == 1u);
        for (unsigned f = 0; f < 14; f++) {
            pace_step_est_note(&e, step, false, 0, false);
            pace_step_est_judge(&e, true);
            pace_step_est_judge(&e, false); /* a later one: the frame still fitted */
            pace_step_est_note(&e, step, false, 0, false);
            CHECK(!pace_step_est_frame(&e, 2u * 16683333ull));
        }
        CHECK(e.fitRun == 14u && e.backoff == PACE_STEP_BACKOFF_STEPS - 28u);
        /* a frame whose picture between frames would not have fitted: the
           run again from none; a frame with no ask judged: unchanged */
        pace_step_est_judge(&e, false);
        pace_step_est_judge(&e, true); /* a later one: still not */
        CHECK(!pace_step_est_frame(&e, 2u * 16683333ull) && e.fitRun == 0);
        pace_step_est_judge(&e, true);
        CHECK(!pace_step_est_frame(&e, 2u * 16683333ull) && e.fitRun == 1u);
        CHECK(!pace_step_est_frame(&e, 2u * 16683333ull) && e.fitRun == 1u);
        /* a counted miss is evidence against: the run again from none */
        CHECK(pace_step_est_note(&e, step, true, 3 * MS, true) == PACE_STEP_WIDEN);
        pace_step_est_note(&e, step, false, 0, false);
        pace_step_est_note(&e, step, false, 0, false);
        CHECK(e.ev.judged == PACE_STEP_COUNTED && e.ev.began && e.fitRun == 0);
        CHECK(e.backoffs == 3 && e.backoff == PACE_STEP_BACKOFF_STEPS);
        for (unsigned f = 0; f < 15; f++) {
            pace_step_est_note(&e, step, false, 0, false);
            pace_step_est_judge(&e, true);
            pace_step_est_note(&e, step, false, 0, false);
            CHECK(pace_step_est_frame(&e, 2u * 16683333ull) == (f == 14u));
        }
        CHECK(e.backoff == 0 && e.ev.ended == PACE_STEP_END_FIT && e.ev.endFrames == 15u);
        CHECK(e.ev.endSteps == 30u && e.fitEnds == 1 && e.limitEnds == 1 && e.fitRun == 0);
        CHECK(pace_step_plan_ns(&e, true, P) == pace_step_plan_normal_ns(&e, true, P));
        /* not backed off: no judgement, no run */
        pace_step_est_judge(&e, true);
        CHECK(e.judgedFrame == 0 && !pace_step_est_frame(&e, 2u * 16683333ull) && e.fitRun == 0);
    }

    /* an outlier miss (pace_step_est_gpu): a GPU record over 7/4 of the
       median of the 8 before it, from 3 steps before the miss to 1 after
       it, makes the miss an outlier one: not counted, its widening taken
       back; a record at exactly 7/4, or one 4 steps before, or the first 8
       (no typical yet), does not */
    {
        PaceStepEst e;
        PaceHist h;
        const uint64_t g = 13500000ull;

        memset(&e, 0, sizeof e);
        memset(&h, 0, sizeof h);
        CHECK(pace_step_est_gpu(&e, &h, 40 * MS) == 40 * MS); /* no typical yet */
        CHECK(e.pic[0].maxNs == 40 * MS && e.pic[0].maxTypNs == 0 && e.pic[0].overNs == 0);
        for (unsigned i = 0; i < 8; i++) {
            pace_step_est_gpu(&e, &h, g);
        }
        CHECK(h.count == PACE_HIST_LEN && pace_step_est_gpu(&e, &h, g) == g);
        for (unsigned i = 0; i < 4; i++) {
            pace_step_est_note(&e, step, false, 0, false);
        }
        /* after step 4's note: 7/4 of the median, then just over */
        CHECK(pace_step_est_gpu(&e, &h, g * 7u / 4u) == g);
        CHECK(e.pic[4].at == 4u && e.pic[4].maxNs == g * 7u / 4u && e.pic[4].overNs == 0);
        CHECK(e.pic[4].maxTypNs == g);
        pace_step_est_gpu(&e, &h, g * 7u / 4u + 1u);
        CHECK(e.pic[4].maxNs == g * 7u / 4u + 1u && e.pic[4].overNs == g * 7u / 4u + 1u);
        CHECK(e.pic[4].overTypNs == g);
        /* a miss at step 5 (the record one step before): an outlier at 7 */
        CHECK(pace_step_est_note(&e, 0, true, 5 * MS, true) == PACE_STEP_WIDEN);
        pace_step_est_note(&e, 0, false, 0, false);
        CHECK(e.widenNs == 4375000ull && e.ev.judged == PACE_STEP_UNJUDGED);
        pace_step_est_note(&e, 0, false, 0, false);
        CHECK(e.ev.judged == PACE_STEP_OUTLIER && e.ev.miss.at == 5u);
        CHECK(e.ev.miss.picNs == g * 7u / 4u + 1u && e.ev.miss.typNs == g);
        CHECK(e.outliers == 1 && e.counted == 0 && e.widenNs == 0 && e.recent == 0);
        for (unsigned i = 0; i < 8; i++) {
            pace_step_est_gpu(&e, &h, g); /* the median back to 13.5 */
        }
        /* a record after step 9's note, a miss at step 13 (4 steps on):
           counted, its longest record around it a typical one */
        pace_step_est_note(&e, step, false, 0, false);
        pace_step_est_note(&e, step, false, 0, false);
        CHECK(e.steps == 9u);
        pace_step_est_gpu(&e, &h, 40 * MS);
        for (unsigned i = 0; i < 3; i++) {
            pace_step_est_note(&e, step, false, 0, false);
            pace_step_est_gpu(&e, &h, g);
        }
        CHECK(pace_step_est_note(&e, step, true, 3 * MS, true) == PACE_STEP_WIDEN);
        CHECK(e.steps == 13u);
        pace_step_est_note(&e, step, false, 0, false);
        pace_step_est_note(&e, step, false, 0, false);
        CHECK(e.ev.judged == PACE_STEP_COUNTED && e.ev.miss.picNs == g && e.ev.miss.typNs == g);
        CHECK(e.counted == 1 && e.outliers == 1);
        /* a miss at step 16 whose record comes one step after it (after
           step 17's note): an outlier, judged at 18 */
        CHECK(pace_step_est_note(&e, step, true, 3 * MS, true) == PACE_STEP_WIDEN);
        pace_step_est_note(&e, step, false, 0, false);
        CHECK(e.steps == 17u);
        pace_step_est_gpu(&e, &h, 40 * MS);
        pace_step_est_note(&e, step, false, 0, false);
        CHECK(e.ev.judged == PACE_STEP_OUTLIER && e.ev.miss.picNs == 40 * MS);
        CHECK(e.outliers == 2 && e.counted == 1 && pace_step_est_recent(&e) == 1u);
    }

    /* an outlier miss by a picture's reads (pace_step_est_reads): a picture
       whose own reads on the render thread ran over 7/4 of their typical,
       from 3 steps before the miss to 1 after it, makes the miss an outlier
       one as a GPU record does (not counted, its widening taken back, named
       by the reads where no GPU record is over); at exactly 7/4, or with no
       typical, it does not, and the miss counts */
    {
        PaceStepEst e;
        const uint64_t typ = 14 * MS;

        memset(&e, 0, sizeof e);
        CHECK(!pace_step_reads_outlier(40 * MS, 0));
        CHECK(!pace_step_reads_outlier(typ * 7u / 4u, typ));
        CHECK(pace_step_reads_outlier(typ * 7u / 4u + 1u, typ));
        for (unsigned i = 0; i < 4; i++) {
            pace_step_est_note(&e, step, false, 0, false);
        }
        pace_step_est_reads(&e, 40 * MS, 0);         /* no typical: nothing */
        pace_step_est_reads(&e, typ * 7u / 4u, typ); /* at 7/4: nothing */
        CHECK(e.pic[4].at == 4u && e.pic[4].readsOverNs == 0 && e.pic[4].overNs == 0);
        pace_step_est_reads(&e, 34 * MS, typ);
        CHECK(e.pic[4].readsOverNs == 34 * MS && e.pic[4].readsOverTypNs == typ);
        CHECK(pace_step_est_note(&e, 0, true, 5 * MS, true) == PACE_STEP_WIDEN);
        pace_step_est_note(&e, 0, false, 0, false);
        pace_step_est_note(&e, 0, false, 0, false);
        CHECK(e.ev.judged == PACE_STEP_OUTLIER && e.ev.miss.at == 5u);
        CHECK(e.ev.miss.picNs == 34 * MS && e.ev.miss.typNs == typ && e.ev.byReads);
        CHECK(e.outliers == 1 && e.readOutliers == 1 && e.counted == 0 && e.widenNs == 0);
        /* three misses with no picture over: the third begins a back-off */
        for (unsigned m = 0; m < 3; m++) {
            pace_step_est_reads(&e, typ, typ);
            CHECK(pace_step_est_note(&e, step, true, 3 * MS, true) == PACE_STEP_WIDEN);
            pace_step_est_note(&e, step, false, 0, false);
            pace_step_est_note(&e, step, false, 0, false);
            CHECK(e.ev.judged == PACE_STEP_COUNTED);
        }
        CHECK(e.counted == 3 && e.backoffs == 1 && e.backoff != 0 && e.readOutliers == 1);
    }

    /* the back-off's evidence (pace_step_normal_fits): a further present
       the whole period holds (its reads past the next step's due time),
       the normal plan by the kinds' typical times hands over while its
       reads end within the slack (16.683 - 4.5 - 2 ms) */
    {
        PaceStepEst e;
        const PaceRtPipe none = {0, {0, 0}};

        memset(&e, 0, sizeof e);
        pace_step_typ_note(&e.typ[0], step, P, false);
        pace_step_typ_note(&e.typ[1], step, P, false);
        e.estNs = step;
        e.backoff = PACE_STEP_BACKOFF_STEPS;
        memset(&q, 0, sizeof q);
        q.nowNs = 10 * MS;
        q.dueNs = 10 * MS;
        q.periodNs = P;
        q.stepNs = pace_step_plan_ns(&e, true, P);
        q.afterNs = pace_step_plan_ns(&e, false, P);
        q.nextBetween = false;
        q.readsNs = q.pictureNs = 10 * MS;
        CHECK(q.stepNs == P && pace_rt_further_ask(&q, &none) == PACE_RT_MISS);
        CHECK(pace_step_normal_fits(&e, &q, &none, true, false));
        q.readsNs = q.pictureNs = slack;
        CHECK(pace_step_normal_fits(&e, &q, &none, true, false));
        q.readsNs = q.pictureNs = slack + 1;
        CHECK(!pace_step_normal_fits(&e, &q, &none, true, false));
        /* the picture in progress past its estimate: held by the normal plan too */
        q.readsNs = q.pictureNs = 5 * MS;
        q.paced = true;
        q.sinceNs = 1;
        CHECK(!pace_step_normal_fits(&e, &q, &none, true, false));
    }

    /* rc9's pattern (the v0.9.8-rc9 test log): 15.1 ms,
       then 0.6, 4.6 and 7.1 ms within 30 steps, 0.0 (the game's now), 12.2,
       3.4 ms 300 steps apart, 0.1 (the game's): the rule before planned
       the whole period for 120, 240, 480, 960 then 1920 steps; now one
       fall-back at most (the 4.6 and 7.1 ms after the 15.1 ms were not
       within 300 steps of it: none) */
    {
        PaceStepEst e;

        static const struct {
            unsigned gap;  /* steps since the one before */
            uint64_t late; /* past the deadline */
            bool pictures;
            PaceStepAct act;
        } seq[] = {
            {300, 15100000ull, true, PACE_STEP_WIDEN}, {430, 600000ull, true, PACE_STEP_SMALL},
            {15, 4600000ull, true, PACE_STEP_WIDEN},   {13, 7100000ull, true, PACE_STEP_WIDEN},
            {670, 100000ull, false, PACE_STEP_NONE},   {800, 12200000ull, true, PACE_STEP_WIDEN},
            {320, 3400000ull, true, PACE_STEP_WIDEN},  {10, 100000ull, false, PACE_STEP_NONE}};

        unsigned strict = 0;

        memset(&e, 0, sizeof e);
        for (unsigned i = 0; i < sizeof(seq) / sizeof(seq[0]); i++) {
            for (unsigned k = 1; k < seq[i].gap; k++) {
                pace_step_est_note(&e, step, false, 0, false);
                strict += e.backoff != 0 ? 1u : 0u;
            }
            CHECK(pace_step_est_note(&e, step, true, seq[i].late, seq[i].pictures) == seq[i].act);
        }
        CHECK(strict == 0 && e.backoffs == 0 && e.widens == 5 && e.smallMisses == 1);
        CHECK(e.gameMisses == 2 && e.misses == 8);
    }

    /* the back-off's cause: a miss the game made (a long step, a load, a
       capture, the lateness a long step carries) changes nothing and
       counts as the game's; a back-off counts it down as a step */
    {
        PaceStepEst e;

        memset(&e, 0, sizeof e);
        pace_step_est_note(&e, step, false, 0, false);
        pace_step_est_note(&e, 30 * MS, true, 13 * MS, false);
        CHECK(e.misses == 1 && e.gameMisses == 1 && e.pictureMisses == 0);
        CHECK(e.backoff == 0 && e.backoffs == 0 && e.widenNs == 0 && e.recent == 0);
        CHECK(e.missMaxNs == 13 * MS && e.estNs == 30 * MS); /* the estimate sees the long step */
        for (unsigned i = 0; i < 3; i++) {
            pace_step_est_note(&e, step, true, 2 * MS, true);
        }
        /* the third judged two steps on */
        CHECK(e.backoff == 0 && e.backoffs == 0 && e.pictureMisses == 3);
        pace_step_est_note(&e, step, false, 0, false);
        pace_step_est_note(&e, step, false, 0, false);
        CHECK(e.backoff == PACE_STEP_BACKOFF_STEPS && e.backoffs == 1 && e.ev.began);
        pace_step_est_note(&e, 30 * MS, true, 13 * MS, false); /* inside the back-off */
        CHECK(e.backoff == PACE_STEP_BACKOFF_STEPS - 1 && e.backoffs == 1 && e.gameMisses == 2);
        CHECK(e.misses == 5);
    }
    /* which miss is the pictures': the presents' run past the later of the
       due time and the step before's end (less the pacer's wake), plus the
       read waits, at least the lateness */
    {
        const uint64_t wk = PACE_WAKE_START_NS;

        CHECK(pace_step_start_late(10 * MS, 10 * MS, 0, wk) == 0);
        CHECK(pace_step_start_late(12 * MS, 10 * MS, 0, wk) == 2 * MS - wk);
        CHECK(pace_step_start_late(12 * MS, 10 * MS, 11 * MS, wk) ==
              MS - wk); /* the step before ran late */
        CHECK(pace_step_start_late(12 * MS, 10 * MS, 13 * MS, wk) == 0);
        CHECK(pace_step_start_late(10 * MS + wk, 10 * MS, 0, wk) == 0); /* the wake */
        CHECK(pace_step_start_late(10 * MS + wk + 1, 10 * MS, 0, wk) == 1);
        /* a device's measured wake: 1.5 ms */
        CHECK(pace_step_start_late(12 * MS, 10 * MS, 0, 1500000ull) == 500000ull);
    }
    CHECK(!pace_step_by_pictures(false, 0, 5 * MS, 5 * MS));
    CHECK(!pace_step_by_pictures(true, 3 * MS, 0, 0));      /* no picture held it: the game's */
    CHECK(pace_step_by_pictures(true, 3 * MS, 0, 3 * MS));  /* a read wait of the lateness */
    CHECK(pace_step_by_pictures(true, 3 * MS, 2 * MS, MS)); /* the presents' run plus a wait */
    CHECK(!pace_step_by_pictures(true, 3 * MS, MS, MS));    /* late beyond the holds: the game's */
    CHECK(!pace_step_by_pictures(true, 700 * MS, 0, MS));   /* a capture's stall */
    /* a hold under the floor is noise (rc9: 0.0-0.1 ms late, the presents
       0.3-0.4 ms past the step's start, no wait): the game's */
    CHECK(!pace_step_by_pictures(true, 100000ull, 400000ull, 0));
    CHECK(!pace_step_by_pictures(true, MS, MS / 2, MS));
    CHECK(pace_step_by_pictures(true, 600000ull, 0, PACE_STEP_MISS_FLOOR_NS)); /* rc9's 0.6 ms */

    /* the next step: its start at most the slack past its due time */
    memset(&q, 0, sizeof q);
    q.nowNs = 10 * MS;
    q.dueNs = 10 * MS;
    q.periodNs = P;
    q.stepNs = step;
    q.readsNs = q.pictureNs = slack;
    CHECK(!pace_rt_step_miss(&q, &none, 0));
    q.readsNs = q.pictureNs = slack + 1;
    CHECK(pace_rt_step_miss(&q, &none, 0));
    /* the picture in progress first: posted when it is done */
    q.nowNs = 0;
    q.readsNs = q.pictureNs = slack;
    CHECK(!pace_rt_step_miss(&q, &none, 10 * MS));
    CHECK(pace_rt_step_miss(&q, &none, 10 * MS + 1));
    q.readsNs = q.pictureNs = 10 * MS;
    /* backed off (the step planned at the whole period): the reads end by
       the due time, the rule before it */
    q.stepNs = P;
    CHECK(!pace_rt_step_miss(&q, &none, 0));
    q.readsNs = q.pictureNs = 10 * MS + 1;
    CHECK(pace_rt_step_miss(&q, &none, 0));
    /* the step after, behind the next new frame's picture (due 3 ms, the
       slack's end of that step at 3 + 16.683 + 10.183 = 29.867 ms): reads
       of 12.5 ms make it start at 12.5 + 4.5 + 12.5 = 29.5 (taken), 13 ms
       at 30.5 (held) */
    q.stepNs = step;
    q.dueNs = 3 * MS;
    q.readsNs = q.pictureNs = 12500000ull;
    CHECK(!pace_rt_step_miss(&q, &none, 0));
    q.readsNs = q.pictureNs = 13 * MS;
    CHECK(pace_rt_step_miss(&q, &none, 0));
    /* a step that needs the whole period itself: only the further
       picture's own delay is held */
    q.stepNs = P + MS;
    q.dueNs = 10 * MS;
    q.readsNs = q.pictureNs = 9 * MS;
    CHECK(!pace_rt_step_miss(&q, &none, 0));

    /* the pipeline: the interpolation, the submit thread idle, the fence
       of the picture two before (one before, behind), then the reads of
       its own, never before the reads as measured */
    {
        PaceRtPipe p = {5 * MS, {8 * MS, 20 * MS}};

        memset(&q, 0, sizeof q);
        q.readsNs = 10 * MS;
        q.interpNs = 3 * MS;
        q.cpuNs = 10 * MS;
        q.submitNs = 2 * MS;
        q.gpuNs = 8 * MS;
        CHECK(pace_rt_pipe_reads_end(&p, 0, &q, false) == 15 * MS);
        CHECK(pace_rt_pipe_reads_end(&p, 0, &q, true) == 27 * MS);
        q.cpuNs = 0; /* not known: the reads as measured */
        CHECK(pace_rt_pipe_reads_end(&p, 0, &q, true) == 10 * MS);
        q.cpuNs = 4 * MS; /* the measured reads bound it from below */
        CHECK(pace_rt_pipe_reads_end(&p, 0, &q, false) == 10 * MS);
        q.gpuNs = 0; /* no GPU time: no fence predicted */
        q.cpuNs = 10 * MS;
        CHECK(pace_rt_pipe_reads_end(&p, 0, &q, true) == 12 * MS);
        q.gpuNs = 8 * MS;
        pace_rt_pipe_post(&p, 15 * MS, &q);
        CHECK(p.submitFreeNs == 17 * MS && p.gpuDoneNs[0] == 20 * MS && p.gpuDoneNs[1] == 28 * MS);
        q.gpuNs = 0;
        pace_rt_pipe_post(&p, 30 * MS, &q);
        CHECK(p.submitFreeNs == 32 * MS && p.gpuDoneNs[0] == 20 * MS && p.gpuDoneNs[1] == 28 * MS);
        /* a keep frame's picture (PaceRtAsk.postGpuNs): its own GPU time, the
           next picture's slot two pictures on by it; with no GPU time known
           the ends are kept as before */
        q.gpuNs = 24 * MS;
        q.postGpuNs = MS;
        pace_rt_pipe_post(&p, 40 * MS, &q);
        CHECK(p.gpuDoneNs[0] == 28 * MS && p.gpuDoneNs[1] == 41 * MS);
        q.postGpuNs = 0;
        pace_rt_pipe_post(&p, 42 * MS, &q);
        CHECK(p.gpuDoneNs[0] == 41 * MS && p.gpuDoneNs[1] == 66 * MS);
        q.gpuNs = 0;
        q.postGpuNs = MS;
        pace_rt_pipe_post(&p, 70 * MS, &q);
        CHECK(p.gpuDoneNs[0] == 41 * MS && p.gpuDoneNs[1] == 66 * MS);
    }
    {
        /* pace_rt_post_gpu_ns: the keep frames' typical for a keep frame's
           picture, under the picture estimate only; none timed, or not a keep
           frame: 0 (the estimate) */
        PaceRtTyp k;

        memset(&k, 0, sizeof k);
        CHECK(pace_rt_post_gpu_ns(true, &k, 24 * MS) == 0);
        for (int i = 0; i < 16; i++) {
            pace_rt_typ_note(&k, 1200000ull);
        }
        CHECK(pace_rt_post_gpu_ns(true, &k, 24 * MS) == pace_rt_typ_ns(&k));
        CHECK(pace_rt_typ_ns(&k) >= 1200000ull && pace_rt_typ_ns(&k) < 2 * MS);
        CHECK(pace_rt_post_gpu_ns(false, &k, 24 * MS) == 0);
        CHECK(pace_rt_post_gpu_ns(true, &k, MS) == 0);
    }

    /* the holds: paced, the picture in progress past its estimate (as made
       too: the drain would hold the game thread), the presents behind the
       display or the GPU (not as made); then the step rule; unpaced only
       the step rule */
    memset(&q, 0, sizeof q);
    q.nowNs = 5 * MS;
    q.dueNs = P;
    q.periodNs = P;
    q.stepNs = step;
    q.sinceNs = MS;
    q.readsNs = MS;
    q.pictureNs = 3 * MS;
    q.refreshNs = 8333333ull;
    q.paced = true;
    CHECK(pace_rt_further_ask(&q, &none) == PACE_RT_OVERRUN);
    q.asMade = true;
    CHECK(pace_rt_further_ask(&q, &none) == PACE_RT_OVERRUN);
    q.paced = q.asMade = false;
    CHECK(pace_rt_further_ask(&q, &none) == PACE_RT_GO);
    q.sinceNs = 0;
    q.presentNs = 34 * MS;
    q.paced = true;
    CHECK(pace_rt_further_ask(&q, &none) == PACE_RT_BEHIND);
    /* the submit thread on (a job before the next picture, or the frame
       slots apart with its job 0): the present's wait is its job's, no
       hold by it; the step rule decides (Android's defaults on a 120 Hz
       mailbox, vsync on with Frame rate 60: the paced path, not as made) */
    q.submitOn = true;
    CHECK(pace_rt_further_ask(&q, &none) == PACE_RT_GO);
    q.submitNs = 6 * MS;
    CHECK(pace_rt_further_ask(&q, &none) == PACE_RT_GO);
    q.readsNs = q.pictureNs = 30 * MS;
    CHECK(pace_rt_further_ask(&q, &none) == PACE_RT_MISS);
    q.readsNs = MS;
    q.pictureNs = 3 * MS;
    q.sinceNs = MS; /* the overrun hold stays */
    CHECK(pace_rt_further_ask(&q, &none) == PACE_RT_OVERRUN);
    q.sinceNs = 0;
    q.submitOn = false; /* a job of its own before the next picture: its wait */
    CHECK(pace_rt_further_ask(&q, &none) == PACE_RT_GO);
    q.submitNs = 0; /* the submit thread off: the render thread's own wait */
    CHECK(pace_rt_further_ask(&q, &none) == PACE_RT_BEHIND);
    q.asMade = true;
    CHECK(pace_rt_further_ask(&q, &none) == PACE_RT_GO);
    q.readsNs = q.pictureNs = 30 * MS;
    CHECK(pace_rt_further_ask(&q, &none) == PACE_RT_MISS);
    q.paced = q.asMade = false;
    CHECK(pace_rt_further_ask(&q, &none) == PACE_RT_MISS);
    CHECK(pace_rt_behind(8333333ull / 2 + 1, 8333333ull) && !pace_rt_behind(4 * MS, 8333333ull));
    CHECK(!pace_rt_behind(34 * MS, 0));

    /* the 10 s line's allowance part with the pictures as made: the
       allowance refused nothing, its pace only measured */
    {
        PaceBudget b;

        pace_budget_reset_paced(&b, PACE_ALLOW_MAX);
        b.asMade = 2;
        pace_budget_block_text(&b, 0, 0, 0, 0, true, "GPU not timed yet", t, sizeof(t));
        CHECK(textIs(
            t, "; vsync off, uncapped: pictures as made (2 in flight at most) (lowest "
               "not held, 0 refused, 0 drops, 0 climbs, probes held 0, failed 0); GPU not timed "
               "yet"));
        b.pacedTenths = 7;
        pace_budget_block_text(&b, 0, 0, 0, 24 * MS, true, "GPU not timed yet", t, sizeof(t));
        CHECK(textIs(
            t,
            "; vsync off, uncapped: pictures as made (2 in flight at most, the GPU's "
            "time would pace them to 0.7 a step) (lowest not held, 0 refused, 0 "
            "drops, 0 climbs, probes held 0, failed 0); GPU span 24.0 ms (the median of the last 8 timed replays)"));
    }
}

/* The step's typical time by kind and the rule by the game's frame
   (pace_policy.h PaceStepTyp, pace_step_plan_ns, pace_step_closes,
   pace_rt_step_miss's afterNs / nextBetween).  Numbers from
   docs/port/evidence/pacing/pace3/typ_cells.py (.out), the C line for
   line, the plans re-run with the deviation's share (pace_typ_share_ns:
   half the deviation, at most a quarter of the mean;
   docs/port/evidence/pacing/pace4/typ_cells.py, .out).  A phone's steps
   (its 10 s line: step 4.4-5.1 ms; every slow step line at the vsync that
   closes a frame, 8-10.8 ms): the step that closes a frame carries the
   game's work, the one between frames under 1 ms.  The recent maximum of
   both (pace_rt_estimate) plans every step at 8.4 ms; by kind 9.2 ms and
   0.5 ms (the mean and one deviation: 9.6 ms).  A 15 ms closing step among
   9 ms ones plans the next at 10.7 ms (one deviation: 11.7), 9.5 ms 16
   steps later; a run of 6 and 16 ms steps in turn at the mean and a
   quarter of it (13.2 ms; one deviation: 15.7) */
static void testStepTyp(void)
{
    const uint64_t P = 16683333ull;

    {
        PaceStepTyp t;

        memset(&t, 0, sizeof t);
        CHECK(pace_step_typ_ns(&t) == 0);
        pace_step_typ_note(&t, 0, P, false); /* not known: nothing */
        CHECK(t.n == 0 && t.skipped == 0);
        pace_step_typ_note(&t, 9 * MS, P, false);
        CHECK(t.meanNs == 9 * MS && t.varNs == 0 && pace_step_typ_ns(&t) == 9 * MS);
        pace_step_typ_note(&t, 10 * MS, P, false);
        CHECK(t.meanNs == 9125000u && t.varNs == 109375000000ull);
        CHECK(pace_step_typ_ns(&t) == 9290359u);
        CHECK(pace_step_typ_dev_ns(&t) == 330718u);
        pace_step_typ_note(&t, 8 * MS, P, false);
        CHECK(t.meanNs == 8984375u && t.varNs == 234130859375ull);
        CHECK(pace_step_typ_ns(&t) == 9226310u);
        /* an isolated step over the period: the game's, left out */
        pace_step_typ_note(&t, 40 * MS, P, false);
        CHECK(t.meanNs == 8984375u && t.varNs == 234130859375ull && t.skipped == 1 && t.over);
        pace_step_typ_note(&t, 9 * MS, P, false);
        CHECK(t.meanNs == 8986328u && t.varNs == 204891204834ull && !t.over);
        CHECK(pace_step_typ_ns(&t) == 9212652u);
        /* two over it in a row: the scene's time, the second counts */
        pace_step_typ_note(&t, 20 * MS, P, false);
        pace_step_typ_note(&t, 20 * MS, P, false);
        CHECK(t.skipped == 2 && t.meanNs == 10363037u && t.varNs == 13446573498997ull);
        CHECK(pace_step_typ_ns(&t) == 12196515u);
        CHECK(pace_step_typ_dev_ns(&t) == 3666956u);
        /* the game's loading work: left out */
        pace_step_typ_note(&t, 9 * MS, P, true);
        CHECK(t.skipped == 3 && t.meanNs == 10363037u);
    }
    {
        /* the phone's frame, 30 frames: the closing step 8, 9, 8.5, 10, 7.5,
           9.5, 8.5, 9 ms in turn, the step between 0.5 ms */
        static const uint64_t w[8] = {8 * MS,      9 * MS,      17 * MS / 2, 10 * MS,
                                      15 * MS / 2, 19 * MS / 2, 17 * MS / 2, 9 * MS};
        PaceStepTyp close, between, both;
        uint64_t old = 0;

        memset(&close, 0, sizeof close);
        memset(&between, 0, sizeof between);
        memset(&both, 0, sizeof both);
        for (unsigned f = 0; f < 30; f++) {
            pace_step_typ_note(&close, w[f % 8], P, false);
            pace_step_typ_note(&both, w[f % 8], P, false);
            old = pace_rt_estimate(old, w[f % 8]);
            pace_step_typ_note(&between, MS / 2, P, false);
            pace_step_typ_note(&both, MS / 2, P, false);
            old = pace_rt_estimate(old, MS / 2);
        }
        CHECK(close.meanNs == 8777902u && close.varNs == 674988560645ull);
        CHECK(pace_step_typ_ns(&close) == 9188690u);
        CHECK(pace_step_typ_ns(&between) == MS / 2);
        CHECK(both.meanNs == 4390129u && pace_step_typ_ns(&both) == 5487661u);
        CHECK(old == 8375000u);
    }
    {
        /* a rare long closing step raises the plan by its share; a run of
           long ones by half the deviation (a quarter of the mean at most:
           6 / 16 ms in turn plan 13.20 ms, half the 4.99 ms deviation under
           the 2.68 ms cap; pace4/typ_cells.out) */
        PaceStepTyp t;

        memset(&t, 0, sizeof t);
        for (unsigned i = 0; i < 40; i++) {
            pace_step_typ_note(&t, 9 * MS, P, false);
        }
        CHECK(pace_step_typ_ns(&t) == 9 * MS);
        pace_step_typ_note(&t, 15 * MS, P, false);
        CHECK(pace_step_typ_ns(&t) == 10742156u && pace_step_typ_dev_ns(&t) == 1984313u);
        pace_step_typ_note(&t, 9 * MS, P, false);
        CHECK(pace_step_typ_ns(&t) == 10592577u);
        for (unsigned i = 0; i < 15; i++) {
            pace_step_typ_note(&t, 9 * MS, P, false);
        }
        CHECK(pace_step_typ_ns(&t) == 9450307u);
        memset(&t, 0, sizeof t);
        for (unsigned i = 0; i < 8; i++) {
            pace_step_typ_note(&t, 6 * MS, P, false);
            pace_step_typ_note(&t, 16 * MS, P, false);
        }
        CHECK(t.meanNs == 10703642u && pace_step_typ_dev_ns(&t) == 4991209u);
        CHECK(pace_step_typ_ns(&t) == 10703642u + 4991209u / 2u);
        CHECK(pace_step_typ_ns(&t) == 13199246u && 4991209u / 2u < 10703642u / 4u);
        CHECK(pace_typ_share_ns(9 * MS, 4 * MS * MS) == MS);
        CHECK(pace_typ_share_ns(4 * MS, 9 * MS * MS) == MS); /* the quarter */
        CHECK(pace_typ_share_ns(0, 9 * MS * MS) == 0);
    }
    {
        /* the plan by kind: the estimate before a sample, the widening
           added, the whole period while backed off */
        PaceStepEst e;

        memset(&e, 0, sizeof e);
        CHECK(pace_step_plan_ns(&e, true, P) == P);
        pace_step_est_note(&e, 9 * MS, false, 0, false);
        CHECK(pace_step_plan_ns(&e, false, P) == 9 * MS); /* no sample of its kind yet */
        pace_step_typ_note(&e.typ[0], MS / 2, P, false);
        pace_step_typ_note(&e.typ[1], 9 * MS, P, false);
        CHECK(pace_step_plan_ns(&e, false, P) == MS / 2);
        CHECK(pace_step_plan_ns(&e, true, P) == 9 * MS);
        e.widenNs = 3 * MS;
        CHECK(pace_step_plan_ns(&e, false, P) == MS / 2 + 3 * MS);
        e.backoff = 5;
        CHECK(pace_step_plan_ns(&e, false, P) == P && pace_step_plan_ns(&e, true, P) == P);
    }
    /* which step closes a frame: a frame every two steps, every step,
       three, not known (every step) */
    CHECK(!pace_step_closes(0, 1, 2) && pace_step_closes(0, 2, 2));
    CHECK(pace_step_closes(1, 1, 2) && !pace_step_closes(1, 2, 2));
    CHECK(pace_step_closes(0, 1, 1) && pace_step_closes(5, 2, 1));
    CHECK(!pace_step_closes(0, 1, 3) && !pace_step_closes(0, 2, 3) && pace_step_closes(1, 2, 3));
    CHECK(pace_step_closes(0, 1, 0) && pace_step_closes(3, 2, 0));
    {
        /* the step after the next by its own time: the next step closes a
           frame (9.5 ms), 10 ms reads from now, the next step due in 5 ms.
           Behind the new frame's picture the step after starts 7.8 ms past
           its due time: past a 9.5 ms step's slack (5.2 ms), inside a 0.5
           ms step's (14.2 ms).  With the next step between frames, no new
           frame's picture follows it: only its own slack counts */
        const PaceRtPipe none = {0, {0, 0}};
        PaceRtAsk q;

        memset(&q, 0, sizeof q);
        q.dueNs = 5 * MS;
        q.periodNs = P;
        q.stepNs = 19 * MS / 2;
        q.readsNs = q.pictureNs = 10 * MS;
        CHECK(pace_rt_step_miss(&q, &none, 0)); /* afterNs 0: the next step's time */
        q.afterNs = 19 * MS / 2;
        CHECK(pace_rt_step_miss(&q, &none, 0));
        q.afterNs = MS / 2;
        CHECK(!pace_rt_step_miss(&q, &none, 0));
        q.afterNs = 0;
        q.nextBetween = true;
        CHECK(!pace_rt_step_miss(&q, &none, 0));
        /* the next step's own slack still holds: 1 ns past it */
        q.readsNs = q.pictureNs = 5 * MS + (P - 19 * MS / 2 - PACE_RT_STEP_MARGIN_NS) + 1u;
        CHECK(pace_rt_step_miss(&q, &none, 0));
        q.readsNs = q.pictureNs = q.readsNs - 1u;
        CHECK(!pace_rt_step_miss(&q, &none, 0));
    }
}

/* A render thread's time as the rule plans by (pace_policy.h PaceRtTyp:
   the decaying mean, a sixteenth a picture, and half its deviation, at most
   a quarter of the mean; a lone sample over twice the mean counted at twice
   the mean).  Numbers from docs/port/evidence/pacing/pace4/typ_cells.py
   (.out), the C line for line.  rc11 (a PowerVR phone's log): reads of
   about 10 ms with a deviation of 2.5 ms planned at their recent longest,
   10.2-17.7 ms; the typical time of the same reads 10.5-12.0 ms */
static void testRtTyp(void)
{
    {
        PaceRtTyp t;

        memset(&t, 0, sizeof t);
        CHECK(pace_rt_typ_ns(&t) == 0 && pace_rt_typ_dev_ns(&t) == 0);
        pace_rt_typ_note(&t, 10 * MS);
        CHECK(t.n == 1 && t.meanNs == 10 * MS && t.varNs == 0 && pace_rt_typ_ns(&t) == 10 * MS);
        pace_rt_typ_note(&t, 12 * MS);
        CHECK(t.meanNs == 10125000u && t.varNs == 234375000000ull);
        CHECK(pace_rt_typ_ns(&t) == 10367061u);
        pace_rt_typ_note(&t, 8 * MS);
        CHECK(t.meanNs == 9992188u && t.varNs == 484313964843ull);
        CHECK(pace_rt_typ_ns(&t) == 10340151u && pace_rt_typ_dev_ns(&t) == 695926u);
        /* a 100 ms spike counts as twice the mean: the plan rises by its
           share (11.9 ms), not to the spike (a recent maximum: 100 ms; the
           spike in full: 19.5 ms) */
        pace_rt_typ_note(&t, 100 * MS);
        CHECK(t.over && t.meanNs == 10616699u && t.varNs == 6304268230361ull);
        CHECK(pace_rt_typ_ns(&t) == 11872114u);
        pace_rt_typ_note(&t, 10 * MS);
        CHECK(!t.over && t.meanNs == 10578156u && pace_rt_typ_ns(&t) == 11795995u);
        /* the decay: 60 pictures after it, 0.2 ms over the 10 ms */
        for (unsigned i = 0; i < 59; i++) {
            pace_rt_typ_note(&t, 10 * MS);
        }
        CHECK(t.meanNs == 10012840u && t.varNs == 138943463880ull);
        CHECK(pace_rt_typ_ns(&t) == 10199215u);
    }
    {
        /* two in a row over twice the mean: the scene's time, the second
           counted in full */
        PaceRtTyp t;

        memset(&t, 0, sizeof t);
        for (unsigned i = 0; i < 10; i++) {
            pace_rt_typ_note(&t, 10 * MS);
        }
        pace_rt_typ_note(&t, 30 * MS);
        CHECK(t.meanNs == 10625000u && t.over);
        pace_rt_typ_note(&t, 30 * MS);
        CHECK(t.meanNs == 11835937u && t.varNs == 27488708496093ull && t.over);
        CHECK(pace_rt_typ_ns(&t) == 14457420u);
    }
    {
        /* 0 counts (no interpolation made), and the way back from it */
        PaceRtTyp t;

        memset(&t, 0, sizeof t);
        pace_rt_typ_note(&t, 0);
        pace_rt_typ_note(&t, 0);
        CHECK(t.n == 2 && t.meanNs == 0 && pace_rt_typ_ns(&t) == 0);
        pace_rt_typ_note(&t, 4 * MS);
        CHECK(t.meanNs == 0 && t.over);
        pace_rt_typ_note(&t, 4 * MS);
        CHECK(t.n == 4 && t.meanNs == 250000u && t.varNs == 937500000000ull);
        CHECK(pace_rt_typ_ns(&t) == 312500u);
    }
    {
        /* a stall counts as PACE_RT_TYP_MAX_NS at most */
        PaceRtTyp t;

        memset(&t, 0, sizeof t);
        pace_rt_typ_note(&t, 10 * MS);
        pace_rt_typ_note(&t, 900 * MS);
        pace_rt_typ_note(&t, 900 * MS);
        CHECK(t.meanNs == 25585937u && t.varNs == 3362937927246093ull);
        CHECK(pace_rt_typ_ns(&t) == 31982421u);
    }
    {
        /* rc11's reads (pace4/rc11_load.py: 61 pictures in tenths of a ms,
           a mean of 10 ms and a deviation of 2.5 ms), 300 pictures */
        static const unsigned short reads[61] = {
            75,  107, 96,  56,  105, 121, 141, 80,  113, 113, 156, 124, 73, 109, 91,  128,
            147, 80,  69,  91,  120, 72,  85,  109, 65,  93,  88,  66,  99, 79,  140, 125,
            118, 87,  111, 58,  103, 119, 96,  159, 73,  108, 99,  91,  69, 150, 124, 94,
            77,  106, 87,  136, 123, 64,  101, 83,  107, 66,  81,  93,  98};
        PaceRtTyp t;
        uint64_t old = 0, lo = UINT64_MAX, hi = 0, oldLo = UINT64_MAX, oldHi = 0;

        memset(&t, 0, sizeof t);
        for (unsigned i = 0; i < 300; i++) {
            const uint64_t x = (uint64_t)reads[i % 61u] * MS / 10u;

            pace_rt_typ_note(&t, x);
            old = pace_rt_estimate(old, x);
            if (i >= 60) {
                const uint64_t p = pace_rt_typ_ns(&t);

                lo = p < lo ? p : lo;
                hi = p > hi ? p : hi;
                oldLo = old < oldLo ? old : oldLo;
                oldHi = old > oldHi ? old : oldHi;
            }
        }
        CHECK(t.meanNs == 10027194u && pace_rt_typ_dev_ns(&t) == 2495688u);
        CHECK(pace_rt_typ_ns(&t) == 11275038u);
        CHECK(lo == 10514577u && hi == 11963847u);
        CHECK(oldLo == 9650000u && oldHi == 15900000u);
    }
}

static bool textHas(const char *got, const char *want)
{
    if (strstr(got, want) != NULL) {
        return true;
    }
    printf("  text: %s\n  lacks: %s\n", got, want);
    return false;
}

/* The decision trace (pace_policy.h PaceRtTrace, pace_rt_step_trace,
   pace_rt_trace_text, PaceRtTraceSum) and the pipe's fence with the submit
   thread on (pace_rt_pipe_behind; PACE5, rc12's block :654,
   the v0.9.8-rc12 test log: the typical times the
   clause read, reads 9.1 ms, 8.6 of its own, 3.2 the interpolation, the
   submit thread's part 7.7, the GPU span 21.7, the present's wait 7.6 ms
   at the longest lately over half the 120 Hz refresh, the closing step
   planned at 9.2 ms).  A further present asked 7 ms before the closing
   step's due time D, the render thread idle, the frame's own picture's
   submit done at D - 3, the picture two before on the GPU until D - 5,
   the frame's picture until D + 12 */
static void testStepTrace(void)
{
    const uint64_t P = 16683333ull, D = 100 * MS;
    const PaceRtPipe p = {D - 3 * MS, {D - 5 * MS, D + 12 * MS}};
    PaceRtAsk q;
    PaceRtTrace t;
    PaceRtEnd e;
    PaceRtTraceSum sum;
    char text[1536];

    /* the pipe's fence: the picture before's only with the submit thread
       off and the presents behind */
    memset(&q, 0, sizeof q);
    q.refreshNs = 8333333ull;
    q.presentNs = 7600000ull;
    CHECK(pace_rt_behind(q.presentNs, q.refreshNs) && pace_rt_pipe_behind(&q));
    q.submitNs = 7700000ull;
    CHECK(!pace_rt_pipe_behind(&q));
    /* the frame slots apart (VKSLOTS): the submit thread on with no job
       before the next picture (render_thread.c ico_render_thread_plan's
       submitNs 0 and submitOn, which window_present.c rt_ask hands on: rc13
       predicted the picture before's fence in 595 of 770 asks, 540 held,
       45.6 presented fps at the Original preset) */
    q.submitNs = 0;
    q.submitOn = true;
    CHECK(!pace_rt_pipe_behind(&q));
    q.submitOn = false;
    CHECK(pace_rt_pipe_behind(&q));
    q.presentNs = 4 * MS;
    CHECK(!pace_rt_pipe_behind(&q));

    /* the reads' end and what set it (testStepRule's pipe) */
    {
        const PaceRtPipe a = {5 * MS, {8 * MS, 20 * MS}}, idle = {0, {0, 0}};

        memset(&q, 0, sizeof q);
        q.readsNs = 10 * MS;
        q.interpNs = 3 * MS;
        q.cpuNs = 10 * MS;
        q.submitNs = 2 * MS;
        q.gpuNs = 8 * MS;
        CHECK(pace_rt_pipe_reads_end_parts(&a, 0, &q, false, &e) == 15 * MS);
        CHECK(e.bound == PACE_RT_BY_FENCE && e.fenceNs == 8 * MS && e.submitNs == 5 * MS);
        CHECK(e.interpNs == 3 * MS && e.measuredNs == 10 * MS && e.endNs == 15 * MS);
        CHECK(pace_rt_pipe_reads_end_parts(&a, 0, &q, true, &e) == 27 * MS);
        CHECK(e.bound == PACE_RT_BY_FENCE && e.fenceNs == 20 * MS);
        q.cpuNs = 4 * MS; /* the measured reads bound it */
        CHECK(pace_rt_pipe_reads_end_parts(&a, 0, &q, false, &e) == 10 * MS);
        CHECK(e.bound == PACE_RT_BY_READS);
        q.cpuNs = 10 * MS;
        q.gpuNs = 0; /* no fence predicted: the submit thread */
        CHECK(pace_rt_pipe_reads_end_parts(&a, 0, &q, true, &e) == 12 * MS);
        CHECK(e.bound == PACE_RT_BY_SUBMIT && e.fenceNs == 0);
        q.cpuNs = 11 * MS; /* nothing to wait for: the interpolation */
        CHECK(pace_rt_pipe_reads_end_parts(&idle, 0, &q, false, &e) == 11 * MS);
        CHECK(e.bound == PACE_RT_BY_INTERP && e.submitNs == 0);
        q.cpuNs = 0; /* not known: the reads as measured alone */
        CHECK(pace_rt_pipe_reads_end_parts(&a, 0, &q, true, &e) == 10 * MS);
        CHECK(e.bound == PACE_RT_BY_READS && e.interpNs == 0 && e.fenceNs == 0);
    }

    memset(&q, 0, sizeof q);
    q.nowNs = D - 7 * MS;
    q.dueNs = D;
    q.periodNs = P;
    q.stepNs = 9200000ull;
    q.afterNs = 600000ull;
    q.readsNs = 9100000ull;
    q.pictureNs = 9200000ull;
    q.presentNs = 7600000ull;
    q.refreshNs = 8333333ull;
    q.cpuNs = 8600000ull;
    q.interpNs = 3200000ull;
    q.submitNs = 7700000ull;
    q.gpuNs = 21700000ull;
    q.paced = q.asMade = true;
    memset(&sum, 0, sizeof sum);

    /* the pipe as before PACE5 (the picture before's fence, the presents
       behind): the further picture waits for the frame's picture's GPU,
       its reads end 17.4 ms past D, 11.9 ms past the closing step's slack
       of 5.48: held, as rc12's 581 a block */
    CHECK(pace_rt_step_trace(&q, &p, 0, true, &t));
    CHECK(t.test == PACE_RT_TEST_NEXT && t.behind && t.fenceBefore && !t.afterAsked);
    CHECK(t.postNs == D - 7 * MS && t.busyLeftNs == 0 && t.tailNs == 100000u);
    CHECK(t.slackNs == 5483333u && t.slackBNs == 14083333u);
    CHECK(t.reads.endNs == D + 17400000u && t.reads.bound == PACE_RT_BY_FENCE);
    CHECK(t.reads.fenceNs == D + 12 * MS && t.reads.submitNs == D - 3 * MS);
    CHECK(t.reads.interpNs == D - 3800000u && t.reads.measuredNs == D + 2100000u);
    (void)pace_rt_trace_text(&q, &t, 3, text, sizeof text);
    CHECK(textIs(text,
                 "held (hold 3 in this 10 s block): asked 7.0 ms before the next step's due "
                 "time, the picture in progress done in 0.0 ms, posted at -7.0; its reads would "
                 "end at +17.4 ms, set by the GPU's slot fence [the measured reads +2.1, the "
                 "interpolation -3.8, the submit thread free -3.0, the fence +12.0, then 5.4 ms of "
                 "its own]; the fence the picture before's: the presents wait 7.6 ms at the "
                 "longest lately, at or over half a refresh; the next step closes a frame or is "
                 "not known, planned at 9.2 ms and the 2.0 ms margin: it may start 5.5 ms late; "
                 "held: its start past that by 11.9 ms; the inputs: reads 9.1 ms (8.6 its own, "
                 "3.2 the interpolation), the whole job 9.2, the submit thread's part 7.7, the GPU "
                 "21.7 a picture, the period 16.7"));
    pace_rt_trace_sum_add(&sum, &q, &t, PACE_RT_MISS);

    /* now (the submit thread on: the picture two before's fence): its
       reads end 2.4 ms past D, set by the submit thread; the step after
       starts at D + 20.7 (18.3 without it), inside its slack: handed over */
    CHECK(pace_rt_further_trace(&q, &p, &t) == PACE_RT_GO);
    CHECK(pace_rt_further_ask(&q, &p) == PACE_RT_GO && !pace_rt_step_miss(&q, &p, 0));
    CHECK(t.test == PACE_RT_TEST_NONE && t.behind && !t.fenceBefore && t.afterAsked);
    CHECK(t.reads.endNs == D + 2400000u && t.reads.bound == PACE_RT_BY_SUBMIT);
    CHECK(t.reads.fenceNs == D - 5 * MS);
    CHECK(t.endANs == D + 11600000u && t.endA0Ns == D + 9200000u && t.newPostNs == D + 11600000u);
    CHECK(t.newReads.endNs == D + 20700000u && t.newReads.bound == PACE_RT_BY_READS);
    CHECK(t.newReads.submitNs == D + 10100000u && t.newReads.fenceNs == D + 12 * MS);
    CHECK(t.newReads0.endNs == D + 18300000u && t.newReads0.bound == PACE_RT_BY_READS);
    CHECK(t.startBNs == D + 20700000u && t.startB0Ns == D + 18300000u);
    pace_rt_trace_sum_add(&sum, &q, &t, PACE_RT_GO);

    /* the step after planned at 12 ms (its slack 2.68): held by it, 1.3 ms
       past */
    q.afterNs = 12 * MS;
    CHECK(pace_rt_further_trace(&q, &p, &t) == PACE_RT_MISS);
    CHECK(t.test == PACE_RT_TEST_AFTER && t.slackBNs == 2683333u && t.startBNs == D + 20700000u);
    (void)pace_rt_trace_text(&q, &t, 100, text, sizeof text);
    CHECK(textHas(text, "held (hold 100 in this 10 s block): asked 7.0 ms before"));
    CHECK(textHas(text, "its reads would end at +2.4 ms, set by the submit thread, busy with the "
                        "picture before [the measured reads +2.1, the interpolation -3.8, the "
                        "submit thread free -3.0, the fence -5.0, then 5.4 ms of its own]; the "
                        "fence the picture two before's: the presents wait 7.6 ms at the longest "
                        "lately, at or over half a refresh, that wait the submit thread's;"));
    CHECK(textHas(text, "; the step after: the next step ends at +11.6 (+9.2 without the further "
                        "picture), the next frame's picture posted at +11.6, its reads end at "
                        "+20.7 ms, set by the reads as measured [the measured reads +20.7, the "
                        "interpolation +14.8, the submit thread free +10.1, the fence +12.0, then "
                        "5.4 ms of its own] (+18.3 without); the step after starts at +20.7 "
                        "against +18.3 without, planned at 12.0 ms: it may start 2.7 ms past its "
                        "due time +16.7; held: its start past that by 1.3 ms; the inputs:"));
    pace_rt_trace_sum_add(&sum, &q, &t, PACE_RT_MISS);

    /* the block's sums and line */
    CHECK(sum.asks == 3 && sum.held == 2 && sum.byNext == 1 && sum.byAfter == 1);
    CHECK(sum.behind == 3 && sum.fenceBefore == 1);
    CHECK(sum.bound[PACE_RT_BY_FENCE] == 1 && sum.bound[PACE_RT_BY_READS] == 1);
    CHECK(sum.overNextNs == 11916667u && sum.overAfterNs == 1333334u);
    (void)pace_rt_trace_sum_text(&sum, 10.0, text, sizeof text);
    CHECK(textIs(
        text,
        "in 10 s 3 further presents asked of the rule, 2 held by a step's period (1 the "
        "next step's start past its slack, by 11.9 ms on average; 1 the step after's, by "
        "1.3 ms), 1 passed by the rule; the held ones' reads ended by the measured reads 1, the "
        "interpolation 0, the submit thread 0, the GPU's slot fence 1; the presents "
        "waited half a refresh or more in 3 asks (the fence of the picture before "
        "predicted in 1: the rest the submit thread's wait); the asks' means: the "
        "picture in progress done in 0.0 ms, reads 9.1 ms (8.6 its own, 3.2 the "
        "interpolation), the submit thread's part 7.7 ms, the GPU 21.7 ms a picture, the "
        "present's wait 7.6 ms at the longest lately, the next step planned at 9.2 ms, "
        "the step after at 4.4 ms"));
    memset(&sum, 0, sizeof sum);
    (void)pace_rt_trace_sum_text(&sum, 10.0, text, sizeof text);
    CHECK(textIs(text, "in 10 s 0 further presents asked of the rule"));

    /* the steps wait for no picture's reads: the same picture passes, the
       tests not asked, and the block's line counts it; the holds before the
       rule stay (below) */
    CHECK(pace_step_reads_free(true, false, false));
    CHECK(!pace_step_reads_free(false, false, false)); /* ICO_RD_DECOUPLE=0 */
    CHECK(!pace_step_reads_free(true, true, false) && !pace_step_reads_free(true, false, true));
    CHECK(pace_rt_further_trace(&q, &p, &t) == PACE_RT_MISS && !t.readsFree);
    q.readsFree = true;
    CHECK(pace_rt_further_trace(&q, &p, &t) == PACE_RT_GO);
    CHECK(t.readsFree && !t.afterAsked && !t.gpuAsked && t.test == PACE_RT_TEST_NONE);
    pace_rt_trace_sum_add(&sum, &q, &t, PACE_RT_GO);
    (void)pace_rt_trace_sum_text(&sum, 10.0, text, sizeof text);
    CHECK(textHas(text, "in 10 s 1 further presents asked of the rule, 0 held"));
    CHECK(
        textHas(text, "; 1 asked with no step waiting for a picture's reads (none of them held)"));

    /* held before the rule: no trace */
    q.sinceNs = q.nowNs - 10 * MS; /* the picture in progress past its estimate */
    CHECK(pace_rt_further_trace(&q, &p, &t) == PACE_RT_OVERRUN && t.test == PACE_RT_TEST_NONE);
    q.readsFree = false; /* the same where the steps wait */
    CHECK(pace_rt_further_trace(&q, &p, &t) == PACE_RT_OVERRUN && t.test == PACE_RT_TEST_NONE);
    /* a short buffer: cut, NUL-terminated, the length snprintf gives */
    {
        char small[32];
        const int n = pace_rt_trace_text(&q, &t, 1, small, sizeof small);

        CHECK(n > 32 && strlen(small) == sizeof small - 1);
    }
}

/* The GPU's time between timed replays (pace_policy.h PaceGpuGap,
   pace_gpu_gap_text: the 10 s 'window: GPU between replays' line).  rc13's
   Original preset (the v0.9.8-rc13 test log :768-:779):
   consecutive replays' spans of 21.2 and 8.2 ms; here the first after a
   4.0 ms idle GPU, the second right behind it (a 0.02 ms gap, under the
   idle floor), and a third whose first stamp came 3.0 ms before the one
   before ended (a driver that writes its first stamp early: its 10.0 ms
   span counts 3.0 ms of the one before); an overlap past the span counts
   the span alone.  Issue 123: gaps timed across untimed replays counted,
   the gaps after the presents that blocked listed (the first 8 kept, every
   one counted) */
static void testGpuGap(void)
{
    PaceGpuGap g;
    char text[768];

    memset(&g, 0, sizeof g);
    CHECK(pace_gpu_gap_text(&g, text, sizeof text) == 0 && text[0] == '\0');
    pace_gpu_gap_add(&g, 21200000ull, 4000000ll, 0);
    pace_gpu_gap_add(&g, 8200000ull, 20000ll, 0);
    pace_gpu_gap_add(&g, 10000000ull, -3000000ll, 0);
    CHECK(g.n == 3 && g.idle == 1 && g.overlap == 1);
    CHECK(g.idleNs == 4000000ull && g.idleMaxNs == 4000000ull && g.overlapNs == 3000000ull);
    CHECK(g.spanNs == 39400000ull);
    pace_gpu_gap_text(&g, text, sizeof text);
    CHECK(textIs(text, "3 timed replays after the one before: the GPU idle before 1 of them (4.0 "
                       "ms on average, the longest 4.0 ms), 1 begun before the one before ended "
                       "(by 3.0 ms on average: their spans count that end too); the GPU's time a "
                       "replay past the one before's end 12.13 ms, its span 13.13 ms"));
    pace_gpu_gap_add(&g, 2000000ull, -5000000ll, 0);
    CHECK(g.overlap == 2 && g.overlapNs == 5000000ull && g.spanNs == 41400000ull);
    /* a short buffer: cut, the whole length returned */
    CHECK(pace_gpu_gap_text(&g, text, 16) > 16 && strlen(text) == 15);
    /* the replays after a keep frame (window_host.c perf_drain: the timed
       replay before had keep set) and the GPU's idle before them: the
       phone's fades idle the GPU about 10-15 ms after each 1 ms keep frame
       while the next picture waits for its slot (docs/port/evidence/pacing/
       pace9/) */
    pace_gpu_gap_keep(&g, 12500000ll, false);
    pace_gpu_gap_keep(&g, 20000ll, false);
    CHECK(g.keepAfter == 2 && g.keepIdle == 1 && g.keepIdleNs == 12500000ull);
    /* a stage load's run: a keep frame after a keep frame, its idle apart
       (ico2/common/src/StageManager.c keeps the picture through the load) */
    pace_gpu_gap_keep(&g, 15500000ll, true);
    CHECK(g.keepRun == 1 && g.keepRunIdle == 1 && g.keepRunIdleNs == 15500000ull);
    pace_gpu_gap_text(&g, text, sizeof text);
    CHECK(strstr(text, "its span 10.35 ms; 3 after a keep frame (1 of them keep frames too), the "
                       "GPU idle before 2 of them (0.03 s in all, 0.02 s before the 1 keep "
                       "frames')") != NULL);

    /* issue 123: a reporter's block with three stalls, the replay after
       each one 301.2, 298.0 and 310.5 ms behind (the first across one
       untimed replay) */
    memset(&g, 0, sizeof g);
    pace_gpu_gap_add(&g, 27000000ull, 1000000ll, 0);
    pace_gpu_gap_add(&g, 27000000ull, 301200000ll, 1);
    pace_gpu_gap_stall(&g, 301200000ll);
    pace_gpu_gap_add(&g, 27000000ull, 298000000ll, 0);
    pace_gpu_gap_stall(&g, 298000000ll);
    pace_gpu_gap_add(&g, 27000000ull, 310500000ll, 0);
    pace_gpu_gap_stall(&g, 310500000ll);
    CHECK(g.n == 4 && g.across == 1 && g.stalls == 3);
    pace_gpu_gap_text(&g, text, sizeof text);
    CHECK(textIs(text, "4 timed replays after the one before: the GPU idle before 4 of them (227.7 "
                       "ms on average, the longest 310.5 ms), 0 begun before the one before ended "
                       "(by 0.0 ms on average: their spans count that end too); the GPU's time a "
                       "replay past the one before's end 27.00 ms, its span 27.00 ms; 1 of them "
                       "timed across untimed replays; after the 3 presents blocked over 50 ms: the "
                       "GPU was idle 301.2, "
                       "298.0, 310.5 ms before the next replay"));
    /* one stall; then past the 8 kept */
    memset(&g, 0, sizeof g);
    pace_gpu_gap_add(&g, 27000000ull, -400000ll, 0);
    pace_gpu_gap_stall(&g, -400000ll);
    pace_gpu_gap_text(&g, text, sizeof text);
    CHECK(strstr(text, "its span 27.00 ms; after the 1 present blocked over 50 ms: the GPU was "
                       "idle -0.4 ms before the next replay") != NULL);
    for (int i = 0; i < 10; i++) {
        pace_gpu_gap_stall(&g, (int64_t)(i + 1) * 1000000ll);
    }
    CHECK(g.stalls == 11 && g.stallNs[7] == 7000000ll);
    pace_gpu_gap_text(&g, text, sizeof text);
    CHECK(strstr(text, "; after the first 8 of the 11 presents blocked over 50 ms: the GPU was "
                       "idle -0.4, 1.0, 2.0, "
                       "3.0, 4.0, 5.0, 6.0, 7.0 ms before the next replay") != NULL);

    /* the window's buffer (PACE_GPU_GAP_TEXT_MAX, window_host.c perf_log;
       v0.10.2's first build gave it 384 and cut the stall list): the
       longest text fits whole: counts far past any 10 s block's (10 digits
       where the sums allow, a million idle and overlapped replays at the
       60 s refusal's mean, rd_perf_gap.h), the longest gap 59999.9 ms and
       8 kept stalls each -59999.9 ms */
    {
        char big[PACE_GPU_GAP_TEXT_MAX];

        memset(&g, 0, sizeof g);
        g.n = g.across = g.stalls = 4000000000u;
        g.keepAfter = g.keepIdle = 4000000000u;
        g.keepIdleNs = 1000000ull * 59999900000ull;
        g.idle = g.overlap = 1000000u;
        g.idleNs = g.overlapNs = 1000000ull * 59999900000ull;
        g.idleMaxNs = 59999900000ull;
        g.spanNs = 18000000000000000000ull;
        for (unsigned i = 0; i < PACE_GPU_GAP_STALLS; i++) {
            g.stallNs[i] = -59999900000ll;
        }
        const int w = pace_gpu_gap_text(&g, big, sizeof big);
        CHECK(w > 0 && (unsigned)w < sizeof big && strlen(big) == (size_t)w);
        CHECK(strstr(big, "; after the first 8 of the 4000000000 presents blocked over 50 ms: the "
                          "GPU was idle "
                          "-59999.9, -59999.9, -59999.9, -59999.9, -59999.9, -59999.9, -59999.9, "
                          "-59999.9 ms before the next replay") != NULL);
        /* a reporter's block (review S1): 3 stalls and the across part
           were past 383 bytes */
        CHECK(w > 383);
    }
}

/* FIFO from the first swapchain on Qualcomm's own driver (QCOMFIX): vsync
   off with a FIFO swapchain (rhi_present_mailbox false) is the state the
   FIFO fallback leaves after its switch, and every uncapped rule reads the
   options and the render thread, never the present mode: the pictures are
   as made, the allowance is paced, and the presents go back to back */
static void testFifoFromStart(void)
{
    const uint64_t r6000 = 16666667ull;

    /* vsync off, uncapped, render thread on: as made, FIFO or not */
    CHECK(pace_rt_as_made(false, true, false, true));
    /* the paced allowance is for vsync off whatever the present mode */
    CHECK(pace_budget_paced_mode(false, false));
    /* uncapped, vsync off, FIFO: not the mailbox "one a refresh" gap, the
       presents are back to back */
    CHECK(pace_present_gap(-1, false, false, r6000) == 0);
    /* a cap above the refresh keeps its own gap under FIFO (mailbox false) */
    CHECK(!pace_cap_above_refresh(144, false, r6000));
    CHECK(pace_present_gap(144, false, false, r6000) == 1000000000ull / 144u);
}

/* The idle ask's parts (pace_policy.h pace_rt_fill, pace_rt_pipe_idle,
   pace_rt_gpu_long, pace_rt_fill_gpu_ns, PACE_RT_TEST_GPU, the block's
   line); their rates are pace_loop_test's testFill */
static PaceRtAsk fillAsk(void)
{
    PaceRtAsk q;

    memset(&q, 0, sizeof q);
    q.nowNs = 90 * MS;
    q.dueNs = 100 * MS;
    q.periodNs = 16683333ull;
    q.stepNs = 5 * MS;
    q.afterNs = 7 * MS / 10;
    q.readsNs = 8 * MS;
    q.pictureNs = 20 * MS;
    q.cpuNs = 8 * MS;
    q.interpNs = 3 * MS;
    q.submitOn = true;
    q.gpuNs = 20 * MS;
    q.gpuTypNs = 22 * MS;
    q.gpuLongNs = 30 * MS;
    q.slotAhead = true;
    q.paced = true;
    q.asMade = true;
    return q;
}

static void testFillParts(void)
{
    /* the pace's answer before an ask */
    CHECK(pace_rt_fill(10 * MS, 0, 20 * MS) == PACE_FILL_ASK);
    CHECK(pace_rt_fill(10 * MS, 5 * MS, 20 * MS) == PACE_FILL_WAIT);
    CHECK(pace_rt_fill(20 * MS, 0, 20 * MS) == PACE_FILL_NONE);
    CHECK(pace_rt_fill(25 * MS, 5 * MS, 20 * MS) == PACE_FILL_NONE);

    /* the GPU's longest lately: up at once, down a 32nd of the way a record;
       20 ms over, 40 records later 5.5-5.7 ms over */
    {
        uint64_t e = pace_rt_gpu_long(0, 20 * MS);

        CHECK(e == 20 * MS);
        e = pace_rt_gpu_long(e, 40 * MS);
        CHECK(e == 40 * MS);
        e = pace_rt_gpu_long(e, 20 * MS);
        CHECK(e == 40 * MS - 20 * MS / 32u);
        e = 40 * MS;
        for (unsigned i = 0; i < 40; i++) {
            e = pace_rt_gpu_long(e, 20 * MS);
        }
        CHECK(e >= 20 * MS + 55 * MS / 10 && e <= 20 * MS + 57 * MS / 10);
    }

    /* the pipe's GPU time: the larger of the records' median and mean */
    {
        PaceHist h;
        static const unsigned a[8] = {20, 20, 20, 20, 20, 20, 20, 36};
        static const unsigned b[8] = {30, 30, 30, 30, 30, 10, 10, 10};

        memset(&h, 0, sizeof h);
        CHECK(pace_hist_mean(&h) == 0 && pace_rt_fill_gpu_ns(&h) == 0);
        for (unsigned i = 0; i < 8; i++) {
            (void)pace_hist_add(&h, a[i] * MS);
        }
        CHECK(pace_hist_mean(&h) == 22 * MS && pace_rt_fill_gpu_ns(&h) == 22 * MS);
        memset(&h, 0, sizeof h);
        for (unsigned i = 0; i < 8; i++) {
            (void)pace_hist_add(&h, b[i] * MS);
        }
        CHECK(pace_hist_mean(&h) == 45 * MS / 2 && pace_rt_fill_gpu_ns(&h) == 30 * MS);
    }

    /* the step rule's GPU records keep the typical and the longest lately */
    {
        PaceStepEst e;
        PaceHist h;

        memset(&e, 0, sizeof e);
        memset(&h, 0, sizeof h);
        for (unsigned i = 0; i < 3; i++) {
            (void)pace_step_est_gpu(&e, &h, 20 * MS);
        }
        (void)pace_step_est_gpu(&e, &h, 36 * MS);
        CHECK(e.gpuLongNs == 36 * MS && e.gpuTyp.n == 4);
        CHECK(e.gpuTyp.meanNs == 21 * MS); /* a 16th of the way: 20 + 16 / 16 */
    }

    /* the pipe at an ask with the render thread idle */
    {
        PaceRtAsk q = fillAsk();
        PaceRtPipe p;

        q.nowNs = 100 * MS;
        q.slotAhead = false;
        p = (PaceRtPipe){110 * MS, {105 * MS, 130 * MS}};
        CHECK(pace_rt_pipe_idle(&p, &q, 90 * MS, true) == 20 * MS);
        CHECK(p.submitFreeNs == 90 * MS && p.gpuDoneNs[0] == 105 * MS &&
              p.gpuDoneNs[1] == 130 * MS);
        /* the slot ahead blocked: the GPU's end of the picture before is
           the job's end, the one after it a picture later at the earliest */
        q.slotAhead = true;
        p = (PaceRtPipe){95 * MS, {105 * MS, 108 * MS}};
        CHECK(pace_rt_pipe_idle(&p, &q, 96 * MS, true) == 17 * MS);
        CHECK(p.submitFreeNs == 95 * MS && p.gpuDoneNs[0] == 96 * MS && p.gpuDoneNs[1] == 116 * MS);
        /* it found its slot free: that end is past, the other kept */
        p = (PaceRtPipe){95 * MS, {105 * MS, 108 * MS}};
        CHECK(pace_rt_pipe_idle(&p, &q, 96 * MS, false) == 9 * MS);
        CHECK(p.gpuDoneNs[0] == 96 * MS && p.gpuDoneNs[1] == 108 * MS);
        /* no job end known (0) or one later than now: now */
        p = (PaceRtPipe){110 * MS, {105 * MS, 108 * MS}};
        (void)pace_rt_pipe_idle(&p, &q, 0, false);
        CHECK(p.submitFreeNs == 100 * MS && p.gpuDoneNs[0] == 100 * MS);
        p = (PaceRtPipe){110 * MS, {105 * MS, 108 * MS}};
        (void)pace_rt_pipe_idle(&p, &q, 120 * MS, false);
        CHECK(p.submitFreeNs == 100 * MS && p.gpuDoneNs[0] == 100 * MS);
        /* the submit thread's job before the next picture: its end not the
           render thread's */
        q.submitNs = 7 * MS;
        p = (PaceRtPipe){110 * MS, {80 * MS, 108 * MS}};
        CHECK(pace_rt_pipe_idle(&p, &q, 96 * MS, false) == 0);
        CHECK(p.submitFreeNs == 110 * MS);
        /* nothing to move */
        q.submitNs = 0;
        p = (PaceRtPipe){90 * MS, {80 * MS, 108 * MS}};
        CHECK(pace_rt_pipe_idle(&p, &q, 96 * MS, false) == 0);
    }

    /* the GPU test (PACE_RT_TEST_GPU), the next step closing a frame: the
       reads end at +98 ms (measured 8 ms from 90), the picture before ends
       on the GPU at 120 ms, typical 22 ms against the pipe's 20 */
    {
        const PaceRtPipe p = {0, {80 * MS, 120 * MS}};
        const uint64_t period = 16683333ull;
        const uint64_t slackB = period - 7 * MS / 10 - PACE_RT_STEP_MARGIN_NS;
        PaceRtAsk q = fillAsk();
        PaceRtTrace t;

        /* its job ends at 122 (the GPU's end of the picture before at its
           typical), the GPU ends it at 152 (its longest lately, 30): the
           steps between after the next two frames' pictures may start by
           +130.7 and +164.0: passed by this test (the step after's test
           then: 130 against 130.7, passed) */
        CHECK(!pace_rt_step_trace(&q, &p, 0, false, &t));
        CHECK(t.gpuAsked && t.jobEndNs == 122 * MS && t.gpuEndNs == 152 * MS);
        CHECK(t.limitANs == 100 * MS + period + slackB);
        CHECK(t.limitBNs == 100 * MS + 3u * period + slackB);
        CHECK(t.test == PACE_RT_TEST_NONE && t.afterAsked);
        /* a GPU the frames fill (a frame of 33.4 ms under 22 + 45 - 20): the
           picture before at its longest lately, 145, the further one 190,
           past +164.0 */
        q.gpuLongNs = 45 * MS;
        CHECK(pace_rt_step_trace(&q, &p, 0, false, &t));
        CHECK(t.test == PACE_RT_TEST_GPU && t.jobEndNs == 145 * MS && t.gpuEndNs == 190 * MS);
        {
            char line[1536];
            PaceRtTraceSum sum;

            (void)pace_rt_trace_text(&q, &t, 1, line, sizeof(line));
            CHECK(strstr(line, "; its job would end at +45.0 (a new frame's picture after it "
                               "waits for that), the GPU end it at +90.0 at its longest lately "
                               "(45.0 ms a picture; the new frame's picture after the next waits "
                               "for that): the steps between frames after them may start by "
                               "+30.7 and +64.0; held: past them by 26.0 ms") != NULL);
            memset(&sum, 0, sizeof sum);
            pace_rt_trace_sum_add(&sum, &q, &t, PACE_RT_MISS);
            CHECK(sum.held == 1 && sum.byGpu == 1 && sum.byNext == 0 && sum.byAfter == 0);
            pace_rt_trace_sum_fill(&sum, 4 * MS, false);
            pace_rt_trace_sum_fill(&sum, 2 * MS, true);
            pace_rt_trace_sum_fix(&sum, 0);
            pace_rt_trace_sum_fix(&sum, 6 * MS);
            CHECK(sum.fillWaits == 2 && sum.fillLate == 1 && sum.fixes == 1);
            (void)pace_rt_trace_sum_text(&sum, 10.0, line, sizeof(line));
            CHECK(strstr(line,
                         "; 1 more held by the GPU's ends behind the next new frames' "
                         "pictures, by 26.0 ms on average; asked with the render thread "
                         "idle: 2 waits for it before an ask (3.0 ms on average; 1 not "
                         "idle by the step's deadline, none asked), the pipe's ends "
                         "corrected by what had ended in 1 asks (6.0 ms on average)") != NULL);
            memset(&sum, 0, sizeof sum);
            pace_rt_trace_sum_fill(&sum, 4 * MS, true);
            (void)pace_rt_trace_sum_text(&sum, 10.0, line, sizeof(line));
            CHECK(strcmp(line, "in 10 s 0 further presents asked of the rule; 1 waits for the "
                               "render thread before an ask (4.0 ms on average), 1 not idle by "
                               "the step's deadline") == 0);
        }
        /* without the slot ahead: not asked */
        q.slotAhead = false;
        (void)pace_rt_step_trace(&q, &p, 0, false, &t);
        CHECK(!t.gpuAsked && t.test != PACE_RT_TEST_GPU);
        /* the next step between frames: the further picture's job before the
           next frame's own picture, the step between after it by +147.4 (its
           slack 14.0 ms, the closing step a period on) */
        q = fillAsk();
        q.nextBetween = true;
        q.stepNs = 7 * MS / 10;
        q.afterNs = 5 * MS;
        {
            const PaceRtPipe p2 = {0, {80 * MS, 140 * MS}};

            CHECK(pace_rt_step_trace(&q, &p, 0, false, &t) == false && t.gpuAsked);
            CHECK(t.limitANs == 100 * MS + 2u * period + slackB);
            /* its job at 142 (140 and the typical's 2 ms), the GPU's end of
               it at 172, under +80.7: held by neither; at the longest 45 the
               GPU's frames full: 165 past +147.4 */
            CHECK(!pace_rt_step_trace(&q, &p2, 0, false, &t) && t.jobEndNs == 142 * MS);
            q.gpuLongNs = 45 * MS;
            CHECK(pace_rt_step_trace(&q, &p2, 0, false, &t) && t.test == PACE_RT_TEST_GPU);
            CHECK(t.jobEndNs == 165 * MS && t.jobEndNs > t.limitANs);
        }
    }
}

/* The back-off held only while it brings the steps in on time
   (pace_policy.c pace_step_est_note, PACE_STEP_END_MISS): its own steps
   missed by the pictures over the floor three times within
   PACE_STEP_MISS_WINDOW steps end it, the counted misses that began it go
   with it, and no back-off begins until the pictures' misses over the
   floor stop for a window; then one may begin again */
static void testStepBackoffOwnMisses(void)
{
    const uint64_t step = 5 * MS;
    PaceStepEst e;

    memset(&e, 0, sizeof e);
    /* three counted misses a few steps apart: the back-off */
    for (unsigned k = 0; k < 3; k++) {
        CHECK(pace_step_est_note(&e, step, true, 3 * MS, true) == PACE_STEP_WIDEN);
        pace_step_est_note(&e, step, false, 0, false);
        pace_step_est_note(&e, step, false, 0, false);
    }
    CHECK(e.backoffs == 1 && e.backoff != 0 && e.ownMisses == 0 && !e.missRest);
    /* its own steps miss: the first two restart it (each judged the third
       counted in the window) and are kept */
    for (unsigned k = 0; k < 2; k++) {
        CHECK(pace_step_est_note(&e, step, true, 3 * MS, true) == PACE_STEP_WIDEN);
        CHECK(e.ownMisses == k + 1u && e.backoff != 0 && e.ev.ended == PACE_STEP_END_NONE);
        pace_step_est_note(&e, step, false, 0, false);
        pace_step_est_note(&e, step, false, 0, false);
        CHECK(e.ev.judged == PACE_STEP_COUNTED && e.ev.began);
    }
    CHECK(e.backoffs == 3 && e.ownMisses == 2);
    /* the third of its own within the window ends it */
    CHECK(pace_step_est_note(&e, step, true, 3 * MS, true) == PACE_STEP_WIDEN);
    CHECK(e.ev.ended == PACE_STEP_END_MISS && e.backoff == 0 && e.missEnds == 1);
    CHECK(e.missRest && e.recent == 0 && e.ev.endSteps == e.backoffRun);
    CHECK(pace_step_plan_ns(&e, true, 16683333ull) ==
          pace_step_plan_normal_ns(&e, true, 16683333ull));
    /* the misses go on: a third counted begins none */
    pace_step_est_note(&e, step, false, 0, false);
    pace_step_est_note(&e, step, false, 0, false);
    CHECK(e.ev.judged == PACE_STEP_COUNTED && !e.ev.began && e.recent == 1u);
    for (unsigned k = 0; k < 2; k++) {
        pace_step_est_note(&e, step, true, 3 * MS, true);
        pace_step_est_note(&e, step, false, 0, false);
        pace_step_est_note(&e, step, false, 0, false);
    }
    CHECK(e.ev.judged == PACE_STEP_COUNTED && !e.ev.began && e.ev.refused);
    CHECK(e.backoff == 0 && e.restRefused == 1 && e.backoffs == 3);
    /* a window without a miss over the floor (one under it changes
       nothing): the rest ends */
    for (unsigned k = 0; e.steps - e.overAt < PACE_STEP_MISS_WINDOW; k++) {
        pace_step_est_note(&e, step, k == 7u, MS, k == 7u);
        CHECK(e.missRest && k < PACE_STEP_MISS_WINDOW);
    }
    pace_step_est_note(&e, step, false, 0, false);
    CHECK(!e.missRest);
    /* three counted misses: a back-off again, its own misses from none */
    for (unsigned k = 0; k < 3; k++) {
        pace_step_est_note(&e, step, true, 3 * MS, true);
        pace_step_est_note(&e, step, false, 0, false);
        pace_step_est_note(&e, step, false, 0, false);
    }
    CHECK(e.backoffs == 4 && e.backoff != 0 && e.ownMisses == 0);
}

/* The hand-over (pace_rt_pipe_hand): with no submit thread the pipe's ends
   held to what it can hold (the job before done, the pictures on the GPU at
   its longest lately) before the picture is posted, so a run of hand-overs
   closer together than its predicted cost stays within that; OpenGL ES and
   the submit thread's as pace_rt_pipe_post alone */
static void testPipeHand(void)
{
    PaceRtAsk q = fillAsk();
    PaceRtPipe p = {50 * MS, {50000 * MS, 50025 * MS}};

    q.submitOn = false;
    q.refreshNs = 16666667ull;
    /* two before done at 90, the one before at most 30 ms (the longest) on:
       this one's reads end at 98, its GPU time 20 after 120 */
    CHECK(pace_rt_pipe_hand(&p, 90 * MS, &q) == 50025 * MS - 120 * MS);
    CHECK(p.submitFreeNs == 98 * MS && p.gpuDoneNs[0] == 120 * MS && p.gpuDoneNs[1] == 140 * MS);
    /* ends the pipe can hold: untouched */
    p = (PaceRtPipe){80 * MS, {85 * MS, 110 * MS}};
    CHECK(pace_rt_pipe_hand(&p, 90 * MS, &q) == 0);
    CHECK(p.submitFreeNs == 98 * MS && p.gpuDoneNs[0] == 110 * MS && p.gpuDoneNs[1] == 130 * MS);
    /* without the slot ahead two pictures may still be on the GPU */
    q.slotAhead = false;
    p = (PaceRtPipe){0, {50000 * MS, 50025 * MS}};
    CHECK(pace_rt_pipe_hand(&p, 90 * MS, &q) == 50025 * MS - 150 * MS);
    CHECK(p.gpuDoneNs[0] == 150 * MS && p.gpuDoneNs[1] == 170 * MS);
    q.slotAhead = true;

    /* the presents behind, a picture every 21 ms of 8 ms of reads and 20 of
       GPU: by the post alone 4 ms more each, 4 s after 1000 (interpolation
       3); the hand-over's never past the longest, the reads and the GPU's
       time */
    q.presentNs = 50 * MS;
    CHECK(pace_rt_pipe_behind(&q));
    for (unsigned es = 0; es < 2; es++) {
        PaceRtPipe a = {0, {0, 0}}, b = {0, {0, 0}};

        q.backendGles = es != 0;
        for (unsigned k = 1; k <= 1000; k++) {
            const uint64_t t = k * 21 * MS;

            (void)pace_rt_pipe_hand(&a, t, &q);
            pace_rt_pipe_post(&b, pace_rt_pipe_reads_end(&b, t, &q, true), &q);
            if (!es) {
                CHECK(a.gpuDoneNs[1] <= t + q.gpuLongNs + q.cpuNs + q.gpuNs);
            } else {
                CHECK(memcmp(&a, &b, sizeof a) == 0); /* OpenGL ES's as posted */
            }
        }
        CHECK(b.gpuDoneNs[1] > 21000 * MS + 3900 * MS);
    }
    q.backendGles = false;
    /* the submit thread on, or its job before the next picture: as posted */
    for (unsigned k = 0; k < 2; k++) {
        PaceRtPipe a = {500 * MS, {50000 * MS, 50025 * MS}}, b = a;

        q.submitOn = k == 0;
        q.submitNs = k == 0 ? 0 : 7 * MS;
        CHECK(pace_rt_pipe_hand(&a, 90 * MS, &q) == 0);
        pace_rt_pipe_post(&b, pace_rt_pipe_reads_end(&b, 90 * MS, &q, false), &q);
        CHECK(memcmp(&a, &b, sizeof a) == 0);
    }
}

/* A backend that presents without waiting whatever was asked (OpenGL on
   Wayland): a cap equal to the refresh keeps its own gap there and none under
   a FIFO that waits; the swap's time is the GPU's on OpenGL ES always, on
   desktop OpenGL there alone, on no other backend */
static void testUnwaited(void)
{
    const uint64_t hz60 = 16666667ull, hz144 = 6944444ull;

    CHECK(pace_fifo_waits(true, false));
    CHECK(!pace_fifo_waits(true, true));
    CHECK(!pace_fifo_waits(false, false) && !pace_fifo_waits(false, true));
    CHECK(pace_timer_gap(144, false, true, false, hz144) == 0);
    CHECK(pace_timer_gap(144, false, true, true, hz144) == 1000000000ull / 144u);
    CHECK(pace_timer_gap(0, true, false, true, hz60) == hz60 - hz60 / 16);
    CHECK(pace_timer_gap(0, true, false, false, hz60) == 0);
    CHECK(pace_timer_gap(120, false, false, true, hz60) == hz60 - hz60 / 16);
    CHECK(pace_timer_gap(30, false, false, false, hz60) == 1000000000ull / 30u);
    for (unsigned k = 0; k < 2; k++) {
        CHECK(pace_present_gpu(true, true, k != 0));
        CHECK(pace_present_gpu(false, true, k != 0) == (k != 0));
        CHECK(!pace_present_gpu(false, false, k != 0));
    }
}

/* The pipe with no submit thread and the slot ahead on (OpenGL ES on the
   Pixel 4 XL; desktop OpenGL, Direct3D 11 and Vulkan with the submit thread
   off, the same shape: window_present.c rt_ask leaves backendGles and
   presentGpu false there): the newer GPU end, carried 50 s ahead of the
   clock, pulled back at an idle ask to the job's end and the GPU's longest
   picture lately, whatever backendGles and presentGpu say, and not with the
   submit thread on; the block's clause; the swap's wait read as the
   GPU's (PaceRtAsk.presentGpu): no PACE_RT_BEHIND and no fence before
   from it with the slot ahead, both without it */
static void testGlPipe(void)
{
    PaceRtAsk q = fillAsk();
    PaceRtPipe p = {0, {50000 * MS, 50025 * MS}};
    PaceRtTraceSum sum;
    PaceRtTrace t;
    char line[2048];

    q.nowNs = 100 * MS;
    q.submitOn = false;
    q.backendGles = true;
    /* the job ended at 96: the newer end no later than 96 + 30 */
    CHECK(pace_rt_pipe_cap_ns(&p, &q, 96 * MS) == 50025 * MS - 126 * MS);
    (void)pace_rt_pipe_idle(&p, &q, 96 * MS, false);
    CHECK(p.gpuDoneNs[0] == 96 * MS && p.gpuDoneNs[1] == 126 * MS);
    CHECK(pace_rt_pipe_cap_ns(&p, &q, 96 * MS) == 0);
    /* blocked on the slot: the newer end a picture later, inside the bound */
    p = (PaceRtPipe){0, {50000 * MS, 50025 * MS}};
    (void)pace_rt_pipe_idle(&p, &q, 96 * MS, true);
    CHECK(p.gpuDoneNs[0] == 96 * MS && p.gpuDoneNs[1] == 126 * MS);
    /* the submit thread on: the newer picture may reach the GPU after the
       job's end, kept */
    q.submitOn = true;
    p = (PaceRtPipe){0, {50000 * MS, 50025 * MS}};
    CHECK(pace_rt_pipe_cap_ns(&p, &q, 96 * MS) == 0);
    (void)pace_rt_pipe_idle(&p, &q, 96 * MS, false);
    CHECK(p.gpuDoneNs[1] == 50025 * MS);
    /* the slot ahead off: kept */
    q.submitOn = false;
    q.slotAhead = false;
    p = (PaceRtPipe){0, {50000 * MS, 50025 * MS}};
    CHECK(pace_rt_pipe_cap_ns(&p, &q, 96 * MS) == 0);
    q.slotAhead = true;
    /* every backend's reading (backendGles, presentGpu): pulled back alike;
       blocked on the slot, an end sooner than a picture later raised to it */
    for (unsigned k = 0; k < 4; k++) {
        q.backendGles = (k & 1u) != 0;
        q.presentGpu = (k & 2u) != 0;
        for (unsigned fence = 0; fence < 2; fence++) {
            p = (PaceRtPipe){0, {50000 * MS, 50025 * MS}};
            CHECK(pace_rt_pipe_cap_ns(&p, &q, 96 * MS) == 50025 * MS - 126 * MS);
            (void)pace_rt_pipe_idle(&p, &q, 96 * MS, fence != 0);
            CHECK(p.gpuDoneNs[0] == 96 * MS && p.gpuDoneNs[1] == 126 * MS);
        }
        p = (PaceRtPipe){0, {50 * MS, 60 * MS}};
        (void)pace_rt_pipe_idle(&p, &q, 96 * MS, true);
        CHECK(p.gpuDoneNs[0] == 96 * MS && p.gpuDoneNs[1] == 116 * MS);
    }
    q.presentGpu = false;

    memset(&sum, 0, sizeof sum);
    sum.asks = 1;
    pace_rt_trace_sum_cap(&sum, 0);
    pace_rt_trace_sum_cap(&sum, 49899 * MS);
    pace_rt_trace_sum_cap(&sum, 101 * MS);
    CHECK(sum.caps == 2 && sum.capNs == 50000 * MS);
    (void)pace_rt_trace_sum_text(&sum, 10.0, line, sizeof line);
    CHECK(strstr(line, "; the newer GPU end pulled back to the job's end and the GPU's longest "
                       "picture lately in 2 asks (25000.0 ms on average)") != NULL);
    /* the hand-overs' cuts: none said nothing; two, their mean and the
       longer, after the asks' parts and with no ask */
    CHECK(strstr(line, "hand-overs") == NULL);
    pace_rt_trace_sum_hand(&sum, 0);
    pace_rt_trace_sum_hand(&sum, 30 * MS);
    pace_rt_trace_sum_hand(&sum, 10 * MS);
    CHECK(sum.hands == 2 && sum.handNs == 40 * MS && sum.handMaxNs == 30 * MS);
    {
        static const char said[] = "; the newer GPU end cut to the pictures the GPU can have at 2 "
                                   "hand-overs (20.0 ms on average, at most 30.0)";

        (void)pace_rt_trace_sum_text(&sum, 10.0, line, sizeof line);
        CHECK(strstr(line, "(25000.0 ms on average)") != NULL && strstr(line, said) != NULL);
        sum.asks = 0;
        (void)pace_rt_trace_sum_text(&sum, 10.0, line, sizeof line);
        CHECK(strstr(line, "in 10 s 0 further presents asked of the rule") == line &&
              strstr(line, said) != NULL);
    }
    {
        /* every part at once, large counts and times: whole in the log's
           buffer (render_thread.c) */
        PaceRtTraceSum full;
        char all[PACE_RT_SUM_TEXT_MAX];

        memset(&full, 0, sizeof full);
        full.asks = full.held = full.byNext = full.byAfter = full.byGpu = 6000;
        full.behind = full.fenceBefore = full.frames = full.framesHeld = full.readsFree = 6000;
        full.fillWaits = full.fillLate = full.fixes = full.caps = full.hands = 6000;
        for (unsigned k = 0; k < PACE_RT_BOUNDS; k++) {
            full.bound[k] = 6000;
        }
        full.overNextNs = full.overAfterNs = full.overGpuNs = 6000 * (300000 * MS);
        full.fillWaitNs = full.fixNs = full.capNs = full.handNs = 6000 * (300000 * MS);
        full.busyLeftNs = full.readsNs = full.cpuNs = full.interpNs = 6000 * (10000 * MS);
        full.submitNs = full.gpuNs = full.presentNs = 6000 * (10000 * MS);
        full.stepNs = full.afterNs = 6000 * (10000 * MS);
        full.handMaxNs = 300000 * MS;
        CHECK(pace_rt_trace_sum_text(&full, 10.0, all, sizeof all) < (int)sizeof all);
        CHECK(strstr(all, "hand-overs (300000.0 ms on average, at most 300000.0)") != NULL);
        printf("the step rule's block line with every part: %u bytes of %u\n",
               (unsigned)strlen(all), (unsigned)sizeof all);
    }

    /* the presents behind: a swap of 10 ms on a 90 Hz display, paced, not
       as made, no submit thread */
    q.asMade = false;
    q.presentNs = 10 * MS;
    q.refreshNs = 11111111ull;
    q.submitNs = 0;
    p = (PaceRtPipe){0, {80 * MS, 100 * MS}};
    CHECK(pace_rt_further_trace(&q, &p, &t) == PACE_RT_BEHIND);
    CHECK(pace_rt_pipe_behind(&q));
    CHECK(!pace_rt_present_planned(&q));
    q.presentGpu = true;
    CHECK(pace_rt_present_planned(&q));
    CHECK(pace_rt_further_trace(&q, &p, &t) != PACE_RT_BEHIND);
    CHECK(!pace_rt_pipe_behind(&q));
    /* without the slot ahead the swap's wait is not planned: held as before */
    q.slotAhead = false;
    CHECK(!pace_rt_present_planned(&q));
    CHECK(pace_rt_further_trace(&q, &p, &t) == PACE_RT_BEHIND);
}

int main(void)
{
    PaceHist h = {0};
    testFifoFromStart();
    testStepRule();
    testStepBackoffOwnMisses();
    testStepTrace();
    testGpuGap();
    testStepTyp();
    testRtTyp();
    testBudgetDiscWait126();
    testBudgetOwnLate();
    testBudgetOwnLatePaced();
    testBudgetPictureWait();
    testBudgetRule();
    testBudgetUnbound();
    testBudgetHitch130();
    testBudgetSustained();
    testBudgetGlWait126();
    testBudgetLines();
    testBudgetProbe126();
    testBudgetProbeWait();
    testBudgetTimerProbe();
    testBudgetTimerLoop();
    testBudgetBacklog();
    testBudgetWatchLate();
    testBudgetPaced();
    testBudgetPacedLoop();
    testBudgetFifo120();
    testLateSkipLate();
    testLateSkipSlow();
    testLateSkipNeverTwice();
    testLateSkipPresentedFrame();
    testLateSkipBeforeDeadline();
    testLateSkipLoop();
    testOriginalRule();
    testOriginalLoop();
    testOriginalSplit();
    testLockPause();
    testIntervals();
    testFirstPresentPause();
    int i, flips;
    bool last;

    /* max(refresh, period) + period / 2, and that plus a refresh with an effects program */
    CHECK(pace_slow_threshold(REFRESH, PERIOD, false) == PERIOD + PERIOD / 2);
    CHECK(pace_slow_threshold(33333ull * 1000, PERIOD, false) == 33333ull * 1000 + PERIOD / 2);
    CHECK(pace_slow_threshold(REFRESH, PERIOD, true) == PERIOD + REFRESH + PERIOD / 2);
    /* 144 Hz and 50 Hz displays against the 60 Hz game period: never below
       the plain threshold (2 * refresh + period / 2 was, at 144 Hz) */
    CHECK(pace_slow_threshold(6944444ull, PERIOD, true) == PERIOD + 6944444ull + PERIOD / 2);
    CHECK(pace_slow_threshold(6944444ull, PERIOD, true) >
          pace_slow_threshold(6944444ull, PERIOD, false));
    CHECK(pace_slow_threshold(20000000ull, PERIOD, true) == 20000000ull + 20000000ull + PERIOD / 2);
    CHECK(pace_slow_threshold(20000000ull, PERIOD, true) >
          pace_slow_threshold(20000000ull, PERIOD, false));

    /* a steady vsync-blocked present (one refresh) is never slow */
    for (i = 0; i < 40; i++) {
        CHECK(!feed(&h, 167, false));
    }

    /* one spike among normal presents changes nothing */
    CHECK(!feed(&h, 1000, false));
    for (i = 0; i < 10; i++) {
        CHECK(!feed(&h, 167, false));
    }

    /* a sustained slow renderer (30 ms against a 25 ms threshold) turns it
       on within a few presents and keeps it on */
    h = (PaceHist){0};
    for (i = 0; i < 8; i++) {
        feed(&h, 167, false);
    }
    flips = 0;
    for (i = 0; i < 20; i++) {
        flips += feed(&h, 300, false) ? 1 : 0;
    }
    CHECK(h.slow);
    CHECK(flips >= 10);

    /* back to normal: off once the median is below 80 % of the threshold
       (20 ms), and not before */
    for (i = 0; i < 20; i++) {
        feed(&h, 167, false);
    }
    CHECK(!h.slow);

    /* hysteresis: in the slow state, a cost between 80 % and 100 % of the
       threshold (22 ms against 25 ms) stays slow ... */
    h = (PaceHist){0};
    for (i = 0; i < 12; i++) {
        feed(&h, 300, false);
    }
    CHECK(h.slow);
    for (i = 0; i < 20; i++) {
        CHECK(feed(&h, 220, false));
    }
    /* ... and in the normal state the same cost stays normal */
    h = (PaceHist){0};
    for (i = 0; i < 20; i++) {
        CHECK(!feed(&h, 220, false));
    }

    /* a borderline sequence around the threshold (24 and 26 ms alternating)
       does not flicker: at most one change in 40 presents */
    h = (PaceHist){0};
    flips = 0;
    last = false;
    for (i = 0; i < 40; i++) {
        const bool s = feed(&h, i % 2 ? 260 : 240, false);
        flips += s != last;
        last = s;
    }
    CHECK(flips <= 1);

    /* the same with random-looking jitter straddling the threshold */
    h = (PaceHist){0};
    flips = 0;
    last = false;
    for (i = 0; i < 80; i++) {
        static const unsigned c[] = {230, 270, 250, 260, 240, 280, 220, 255};
        const bool s = feed(&h, c[i % 8], false);
        flips += s != last;
        last = s;
    }
    CHECK(flips <= 1);

    /* an effects program: 30 ms is slow without one, not slow with one
       (threshold 2 * 16.7 + 8.3 = 41.7 ms); 50 ms is slow with one */
    h = (PaceHist){0};
    for (i = 0; i < 20; i++) {
        CHECK(!feed(&h, 300, true));
    }
    h = (PaceHist){0};
    for (i = 0; i < 20; i++) {
        feed(&h, 500, true);
    }
    CHECK(h.slow);

    testAutoResolution();
    testWake();
    testBudgetSettle();
    testPresentGap();
    testCapEqualsRefresh();
    testLimiterGrid();
    testLockTable();
    testGridPeriod();
    testVblankLaws();
    testFillParts();
    testPipeHand();
    testGlPipe();
    testUnwaited();

    if (fails) {
        printf("pace_policy_test: %d failures\n", fails);
        return 1;
    }
    printf("pace_policy_test: ok\n");
    return 0;
}
