/*
 * port/render/test/rd_pace_even_rate_test.c
 *
 * The even cadence's rates per picture time on the Pixel 4 XL's panels
 * (rd_pace_even.c, its plan, take and score as the renderer calls them),
 * with a GPU whose clocks follow its own busy share: pictures shown a
 * second and the content's speed on the glass (its step over the time
 * between the refreshes that show it, 1.00 real time) over the last 10 s of
 * a 20 s run, 90 and 60 Hz, the GPU's work at its full clock W 18.8, 21.5,
 * 24 and 27.9 ms (v0.12.4-rc12's first room in play, the third and second
 * cutscenes, the second cutscene's heavy blocks).
 *
 * The phone's figures the model takes (v0.12.4-rc12, Vulkan, pictures as
 * made with ICO_RD_PACE_EVEN=1 on a 90 Hz panel, the first room in play):
 * three refreshes a picture the whole run, the GPU's work 25.2 ms a picture
 * against 18.8 ms in the same room as made and paced (1.34 times), the GPU
 * idle 7.9 ms a picture; the latch "shown at the first refresh at or after
 * the predicted GPU end + 8.81 ms", the prediction's spread 0.44 to 1.31
 * ms over the play blocks; the GPU's work spread 0.2 ms between its median
 * and 90th (present intervals p50 19.0, p90 19.2 ms).
 *
 * The GPU's clock (a model, not measured: the phone's GPU clock is not
 * readable, its kernel files EACCES): every 20 ms its busy share over the
 * last 100 ms; over 0.90 the work's factor 0.05 lower (at least 1.00),
 * under 0.80 0.05 higher (at most 1.34); between, held.  With three
 * refreshes a picture at W 18.8 the factor settles at 1.34 (75 % busy), the
 * phone's 25.2 ms.
 *
 * The display: a refresh every P from 0; a picture shown at the first
 * refresh at or after its GPU end + X (X 8.81 ms with a uniform spread of
 * 1.31 ms either way), not before its desired time (its refresh less half
 * a refresh), at most one a refresh (FIFO, the Qualcomm driver's present
 * mode with vsync off).  The render thread: 10 ms a picture, the hand-over
 * to its first submit 11 ms, two pictures in flight.
 *
 * Requirements (the probe on, ICO_RD_PACE_EVEN_PROBE=1's state): 90 Hz,
 * W 18.8 and 21.5: at least 44.0 shown a second (two refreshes) with a
 * deviation of the speed on the glass under 0.05; W 24 and 27.9: at least
 * 29.5 (three) under 0.15, no trial kept (its trials of two refreshes,
 * 1 s each, 4 s and then twice as far apart, show late pictures: the
 * probe's cost, 0.000 without it).  60 Hz, every W: at least 29.5 (two
 * refreshes) under 0.05.  The sabotage: the probe off (today's even
 * cadence) at 90 Hz W 18.8 stays at three refreshes, under 31 a second,
 * which the requirement must catch; and with the GPU's clock held at its
 * full speed the probe is not needed (the trap is the clock).
 */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_pace_even.h"

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* the phone's figures (the file's comment) */
#define TICK_MS 33.3667
#define CPU_MS 10.0
#define LEAD_MS 11.0
#define LATCH_MS 8.81
#define LATCH_SPREAD_MS 1.31
#define WORK_SPREAD_MS 0.3
/* one picture in 25 up to 8 ms longer (the phone's play blocks: present
   intervals p90 19.2 ms, the longest 26.6-28.0 ms) */
#define SPIKE_SHARE 0.04
#define SPIKE_MS 8.0
/* the GPU clock model */
#define GOV_EVERY_MS 20.0
#define GOV_WINDOW_MS 100.0
#define GOV_UP_BUSY 0.90
#define GOV_DOWN_BUSY 0.80
#define GOV_STEP 0.05
#define GOV_SLOW 1.34
/* the scene before (the opening logo's 33 ms a picture: N starts at three
   on 90 Hz, two on 60 Hz, as on the phone) */
#define OPENING_MS 3000.0
#define OPENING_WORK_MS 33.0
/* the run and its measured tail */
#define RUN_MS 20000.0
#define MEASURE_FROM_MS 10000.0

static uint32_t s_rng;

static double urand(void)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return (double)(s_rng >> 8) / 16777216.0;
}

typedef struct Busy {
    double from, to;
} Busy;

typedef struct Res {
    double shownFps, dev, mean;
    uint32_t nLast, probes, kept, back, early;
    double factorLast;
} Res;

static int cmpd(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

static Res run(double periodMs, double workMs, bool probe, bool governor)
{
    RdPaceEven e;
    rd_pace_even_reset(&e);
    s_rng = 20261211u;
    Res r;
    memset(&r, 0, sizeof r);
    Busy busy[16];
    memset(busy, 0, sizeof busy);
    uint32_t busyAt = 0;
    double factor = 1.0;
    double govAt = 0.0;
    double works[15];
    uint32_t nWorks = 0;
    double gpuFree = 0.0, prevEnd[2] = {0.0, 0.0}, prevPred = 0.0, handPrev = -CPU_MS;
    double lastShown = -1.0, lastTarget = 0.0;
    double sum = 0.0, sum2 = 0.0;
    uint32_t pairs = 0, shownN = 0;
    for (uint32_t i = 0; i < 4000u; i++) {
        /* the poster free: the render thread's picture before, two in flight */
        double now = handPrev + CPU_MS;
        now = now > prevEnd[0] ? now : prevEnd[0];
        if (now > RUN_MS) {
            break;
        }
        RdPaceEvenIn in;
        memset(&in, 0, sizeof in);
        in.nowMs = now;
        in.fit = true;
        in.anchorMs = 0.0;
        in.periodMs = periodMs;
        in.xMs = LATCH_MS;
        double g = 0.0;
        if (nWorks > 0u) {
            double s[15];
            memcpy(s, works, sizeof(double) * nWorks);
            qsort(s, nWorks, sizeof(double), cmpd);
            g = s[nWorks / 2u];
        }
        in.gMs = g;
        in.dMs = LEAD_MS;
        in.prevEndMs = prevPred;
        in.tickMs = TICK_MS;
        e.probe = probe;
        RdPaceEvenPlan pl;
        rd_pace_even_plan(&e, &in, &pl);
        r.probes += pl.probe == RD_PE_PROBE_TRIED ? 1u : 0u;
        r.kept += pl.probe == RD_PE_PROBE_KEPT ? 1u : 0u;
        r.back += pl.probe == RD_PE_PROBE_BACK ? 1u : 0u;
        const double hand = now + (pl.how == RD_PE_AIMED ? pl.holdMs : 0.0);
        /* the GPU model's prediction (rd_pace_gpu.c endOf) */
        const double base = hand + LEAD_MS;
        const double gg = g > 0.0 ? g : workMs;
        const double pred = (prevPred > base ? prevPred : base) + gg;
        bool late = false;
        const double target = rd_pace_even_take(&e, &in, pred, false, &late);
        prevPred = pred;
        /* the GPU: its clock, then the work */
        const double start = base > gpuFree ? base : gpuFree;
        while (governor && govAt + GOV_EVERY_MS <= start) {
            govAt += GOV_EVERY_MS;
            double b = 0.0;
            for (uint32_t k = 0; k < 16u; k++) {
                const double f =
                    busy[k].from > govAt - GOV_WINDOW_MS ? busy[k].from : govAt - GOV_WINDOW_MS;
                const double t = busy[k].to < govAt ? busy[k].to : govAt;
                b += t > f ? t - f : 0.0;
            }
            const double share = b / GOV_WINDOW_MS;
            if (share > GOV_UP_BUSY) {
                factor = factor - GOV_STEP < 1.0 ? 1.0 : factor - GOV_STEP;
            } else if (share < GOV_DOWN_BUSY) {
                factor = factor + GOV_STEP > GOV_SLOW ? GOV_SLOW : factor + GOV_STEP;
            }
        }
        const double w = start < OPENING_MS ? OPENING_WORK_MS : workMs;
        const double spike = urand() < SPIKE_SHARE ? urand() * SPIKE_MS : 0.0;
        const double work = w * factor + (2.0 * urand() - 1.0) * WORK_SPREAD_MS + spike;
        const double end = start + work;
        busy[busyAt % 16u] = (Busy){start, end};
        busyAt++;
        gpuFree = end;
        works[nWorks < 15u ? nWorks : (i % 15u)] = work;
        nWorks += nWorks < 15u ? 1u : 0u;
        prevEnd[0] = prevEnd[1];
        prevEnd[1] = end;
        handPrev = hand;
        /* the display */
        const double ready = end + LATCH_MS + (2.0 * urand() - 1.0) * LATCH_SPREAD_MS;
        double at = ready;
        if (target > 0.0) {
            const double desired = rd_pace_even_desired_ms(target, periodMs);
            at = at > desired ? at : desired;
        }
        double shown = ceil(at / periodMs - 1e-9) * periodMs;
        if (lastShown >= 0.0 && shown < lastShown + periodMs - 1e-6) {
            shown = lastShown + periodMs;
        }
        if (target > 0.0) {
            const int score = (int)floor((shown - target) / periodMs + 0.5);
            rd_pace_even_shown(&e, score);
            r.early += score < 0 ? 1u : 0u;
        }
        /* the content drawn for its refresh (the aimed one, else the
           predicted end's) */
        const double content =
            target > 0.0 ? target : ceil((pred + LATCH_MS) / periodMs) * periodMs;
        if (shown >= MEASURE_FROM_MS && lastShown >= 0.0) {
            const double speed = (content - lastTarget) / (shown - lastShown);
            sum += speed;
            sum2 += speed * speed;
            pairs++;
        }
        if (shown >= MEASURE_FROM_MS) {
            shownN++;
        }
        lastShown = shown;
        lastTarget = content;
    }
    r.shownFps = (double)shownN * 1000.0 / (RUN_MS - MEASURE_FROM_MS);
    r.mean = pairs ? sum / pairs : 0.0;
    const double v = pairs ? sum2 / pairs - r.mean * r.mean : 0.0;
    r.dev = v > 0.0 ? sqrt(v) : 0.0;
    r.nLast = e.n;
    r.factorLast = factor;
    return r;
}

static void line(const char *what, double hz, double w, const Res *r)
{
    printf("  model: %s, %.0f Hz, W %.1f ms: %.1f shown a second, the speed on the glass %.3f "
           "(deviation %.3f), N %u at the end, the GPU's clock factor %.2f; trials %u, kept %u, "
           "gone back %u; shown early %u\n",
           what, hz, w, r->shownFps, r->mean, r->dev, r->nLast, r->factorLast, r->probes, r->kept,
           r->back, r->early);
}

int main(void)
{
    printf("rd_pace_even_rate_test\n");
    static const double ws[] = {18.8, 21.5, 24.0, 27.9};
    static const double hzs[] = {90.0, 60.0};
    for (unsigned h = 0; h < 2u; h++) {
        const double p = 1000.0 / hzs[h] * (h == 0u ? 1.0036 : 1.0018); /* 11.154, 16.70 */
        for (unsigned i = 0; i < sizeof ws / sizeof ws[0]; i++) {
            const Res off = run(p, ws[i], false, true);
            const Res on = run(p, ws[i], true, true);
            line("the even cadence as built (no probe)", hzs[h], ws[i], &off);
            line("with the probe", hzs[h], ws[i], &on);
            CHECK(on.early == 0u); /* never before its refresh: the desired time */
            if (h == 0u && ws[i] < 22.0) {
                CHECK(on.shownFps >= 44.0 && on.dev < 0.05 && on.nLast == 2u);
            } else if (h == 0u) {
                /* (N two at the end where a trial runs) */
                CHECK(on.shownFps >= 29.5 && on.dev < 0.15 && on.kept == 0u);
            } else {
                CHECK(on.shownFps >= 29.5 && on.dev < 0.05 && on.nLast == 2u);
            }
        }
    }
    /* the sabotage: without the probe the 90 Hz first room stays at three
       refreshes (the phone's rc12), which the requirement catches */
    {
        const Res off = run(1000.0 / 90.0 * 1.0036, 18.8, false, true);
        CHECK(off.nLast == 3u && off.shownFps < 31.0);
        CHECK(!(off.shownFps >= 44.0 && off.dev < 0.05 && off.nLast == 2u));
    }
    /* the GPU's clock held at its full speed: two refreshes without the
       probe (the trap is the clock, not the cadence) */
    {
        const Res full = run(1000.0 / 90.0 * 1.0036, 18.8, false, false);
        line("the even cadence as built, the GPU's clock held full", 90.0, 18.8, &full);
        CHECK(full.nLast == 2u && full.shownFps >= 44.0);
    }
    if (failures) {
        printf("rd_pace_even_rate_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_pace_even_rate_test: ok\n");
    return 0;
}
