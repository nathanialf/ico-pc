/* resize_settle_test: a window being resized (port/platform/resize_settle.h),
 * on a fake clock: a pump every 16 ms, a size at each while the drag lasts,
 * an output rebuild and a display change of a given cost.
 *
 *   drag     3 s: the output follows, the picture keeps being drawn, and the
 *            scene's size is followed once a second at most and once at the
 *            end, at the last size
 *   dear     a change of 1.2 s: followed so that most of the
 *            time is left for the pictures, and at the end
 *   rebuild  an output rebuild of 40 ms: at most a quarter of the time
 *   steps    eight sizes half a second apart, each settled: one round each
 *   back     a drag that ends at the size it began at: no round
 *   one      a single size (maximised): one round, a quarter of a second on
 *   line     one line a series, with its counts */
#include <stdio.h>
#include <string.h>

#include "resize_settle.h"
#include "../../test/ico_check.h"

#define MS(x) ((uint64_t)(x) * 1000000ull)

typedef struct {
    ResizeSettle r;
    uint64_t now;
    double changeMs; /* what following the scene's size takes */
    double outMs;    /* and the output's rebuild */
    unsigned layouts, outputs, lines, pumps;
    double busyMs;   /* spent in either */
    double layoutMs; /* in the scene's alone */
    uint64_t lastLayoutAt;
    char line[200];
} Win;

static void open_at(Win *w, int width, int height, double changeMs, double outMs)
{
    memset(w, 0, sizeof(*w));
    resize_settle_reset(&w->r, width, height);
    w->now = MS(5000);
    w->changeMs = changeMs;
    w->outMs = outMs;
}

/* the window's pump (window_host.c window_size_pump), then the frame */
static void pump(Win *w, double lastChangeMs)
{
    char said[200];
    double flipMs = 0.0; /* the change is made at the game's flip, after the pump */

    if (resize_settle_output_due(&w->r, w->now)) {
        const uint64_t t0 = w->now;
        w->now += (uint64_t)(w->outMs * 1e6);
        w->busyMs += w->outMs;
        resize_settle_output_done(&w->r, t0, w->now);
        w->outputs++;
    }
    if (resize_settle_layout_due(&w->r, w->now, lastChangeMs)) {
        resize_settle_layout_done(&w->r, w->now);
        w->lastLayoutAt = w->now;
        flipMs = w->changeMs;
        w->layouts++;
    }
    if (resize_settle_over(&w->r, w->now, said, sizeof(said))) {
        snprintf(w->line, sizeof(w->line), "%s", said);
        w->lines++;
    }
    w->pumps++;
    w->busyMs += flipMs;
    w->layoutMs += flipMs;
    w->now += MS(16) + (uint64_t)(flipMs * 1e6);
}

/* a size a pump for ms, then quiet for quietMs */
static void drag(Win *w, unsigned ms, unsigned quietMs, int endW, int endH)
{
    const uint64_t to = w->now + MS(ms);
    int k = 0;

    while (w->now < to) {
        resize_settle_event(&w->r, 800 + 7 * (k % 60), 600 + 5 * (k % 50), w->now);
        k++;
        pump(w, w->layouts ? w->changeMs : -1.0);
    }
    resize_settle_event(&w->r, endW, endH, w->now);
    for (const uint64_t end = w->now + MS(quietMs); w->now < end;) {
        pump(w, w->layouts ? w->changeMs : -1.0);
    }
}

static void at_end(const Win *w, const char *what, int endW, int endH)
{
    CHECK(w->r.useW == endW && w->r.useH == endH && w->r.outW == endW && w->r.outH == endH,
          "%s: ended at %dx%d in an output of %dx%d, the window is %dx%d", what, w->r.useW,
          w->r.useH, w->r.outW, w->r.outH, endW, endH);
    CHECK(w->lines == 1, "%s: %u lines", what, w->lines);
}

int main(void)
{
    Win w;
    char want[64];

    open_at(&w, 800, 600, 60.0, 1.0);
    drag(&w, 3000, 600, 1111, 777);
    at_end(&w, "drag", 1111, 777);
    CHECK(w.layouts >= 2 && w.layouts <= 4, "drag: %u rounds in 3 s", w.layouts);
    CHECK(w.outputs > 120, "drag: the output followed %u times", w.outputs);
    CHECK(w.pumps > 180, "drag: %u pictures in 3.6 s", w.pumps);
    snprintf(want, sizeof(want), "the picture's own size %u times", w.layouts);
    CHECK(strstr(w.line, want) != NULL && strstr(w.line, "the last 1111x777") != NULL,
          "drag: the line says \"%s\"", w.line);

    open_at(&w, 800, 600, 1200.0, 1.0);
    drag(&w, 20000, 600, 1111, 777);
    at_end(&w, "dear", 1111, 777);
    /* one a sixth of the time, the first (no change measured yet) and the last */
    CHECK(w.layouts >= 3 && w.layouts <= 5, "dear: %u rounds, %.0f ms of 20.6 s", w.layouts,
          w.layoutMs);

    open_at(&w, 800, 600, 60.0, 40.0);
    drag(&w, 3000, 600, 1111, 777);
    at_end(&w, "rebuild", 1111, 777);
    CHECK(w.outputs >= 10 && w.outputs * 40u < 3600u * 3u / 10u, "rebuild: %u of 40 ms in 3.6 s",
          w.outputs);

    open_at(&w, 800, 600, 60.0, 1.0);
    for (int i = 0; i < 8; i++) {
        const unsigned was = w.layouts;
        resize_settle_event(&w.r, 900 + 50 * i, 700, w.now);
        for (const uint64_t end = w.now + MS(500); w.now < end;) {
            pump(&w, w.changeMs);
        }
        CHECK(w.layouts == was + 1u, "steps: size %d followed %u times", i, w.layouts - was);
    }

    open_at(&w, 800, 600, 60.0, 1.0);
    drag(&w, 700, 600, 800, 600);
    at_end(&w, "back", 800, 600);
    CHECK(w.layouts == 0, "back: %u rounds for the size it had", w.layouts);

    open_at(&w, 800, 600, 60.0, 1.0);
    const uint64_t t0 = w.now;
    resize_settle_event(&w.r, 1920, 1080, w.now);
    for (int i = 0; i < 40; i++) {
        pump(&w, -1.0);
    }
    at_end(&w, "one", 1920, 1080);
    CHECK(w.layouts == 1 && w.lastLayoutAt - t0 >= MS(RESIZE_QUIET_MS) &&
              w.lastLayoutAt - t0 < MS(RESIZE_QUIET_MS + 40),
          "one: %u rounds, %.0f ms after it", w.layouts, (double)(w.lastLayoutAt - t0) / 1e6);
    return ico_check_summary("resize_settle_test");
}
