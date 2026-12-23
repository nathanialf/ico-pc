/* port/platform/window_patience.c: an OpenGL driver that is slow and alive,
   for the watchdog (window_patience.h). */
#include "window_patience.h"

#include <stdint.h>
#include <stdio.h>

#include "diag_host.h"
#include "gpu_hang.h"
#include "rhi.h"
#include "rhi_patience.h"

double window_patience_give(double hang_s)
{
    if (!(hang_s > 0.0) || !rhi_backend_is_gl(rhi_backend())) {
        return 0.0;
    }
    const uint64_t hang = (uint64_t)(hang_s * 1e9), ns = rhi_patience_ns(hang);
    return ns > hang ? (double)ns / 1e9 : 0.0;
}

static void came_back(double s)
{
    if (s > 0.0 && rhi_backend_is_gl(rhi_backend())) {
        rhi_patience_note((uint64_t)(s * 1e9));
    }
}

static unsigned long long call_now(void)
{
    return rhi_patience_call();
}

static unsigned long long returns_now(void)
{
    return rhi_patience_returns();
}

/* a flag the backend set: no call into the driver */
static int lost_now(void)
{
    return rhi_backend_is_gl(rhi_backend()) && rhi_device_lost();
}

static int late_now(void)
{
    return rhi_patience_late();
}

/* the renderer's note in force, for the thread that makes the pipelines */
static _Thread_local char s_note[720];

/* a pipeline's first draw begins (what: its two programs) or ends: the
   activity file names it while it lasts, whatever batch it is made in, and
   the renderer's own note comes back after it */
static void first_draw(const char *what)
{
    ico_diag_note_progress();
    if (what != NULL) {
        ico_diag_set_activity("%s%s%s", ICO_FIRST_DRAW_NOTE, ICO_FIRST_DRAW_PAIR, what);
    } else if (s_note[0] != '\0') {
        ico_diag_set_activity("%s", s_note);
    } else {
        ico_diag_clear_activity();
    }
}

void window_patience_start(void)
{
    static const IcoDiagPatience k = {window_patience_give, came_back, call_now,
                                      returns_now,          lost_now,  late_now};
    const double hang = ico_diag_gpu_hang_limit();

    ico_diag_set_driver_patience(&k);
    rhi_patience_on_call(first_draw);
    if (rhi_patience_late() && hang > 0.0) {
        fprintf(stderr,
                "window: GPU hang: this device compiles a program at its first draw, so a call, a "
                "fence or a picture counts as a hang only after %.0f s (%u times the GPU hang "
                "limit of %.1f s; longer for a while after a longer wait came back, at most %.0f "
                "s)\n",
                window_patience_give(hang), RHI_PATIENCE_LIMITS, hang,
                (double)RHI_PATIENCE_MOST_NS / 1e9);
        ico_diag_start_reporter();
    }
}

void window_patience_start_over(void)
{
    rhi_patience_forget();
}

const char *window_patience_note(const char *note)
{
    if (!rhi_patience_late()) {
        s_note[0] = '\0';
        return note;
    }
    ico_diag_note_progress();
    if (note == NULL) {
        s_note[0] = '\0';
        return NULL;
    }
    snprintf(s_note, sizeof s_note, "%s%s", ICO_FIRST_DRAW_NOTE, note);
    return s_note;
}
