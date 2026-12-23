/* port/platform/window_patience.c: an OpenGL driver's time for one call,
   for the watchdog (window_patience.h). */
#include "window_patience.h"

#include <stdint.h>
#include <stdio.h>

#include "diag_host.h"
#include "rhi.h"
#include "rhi_patience.h"

double window_patience_give(double hang_s)
{
    if (!(hang_s > 0.0) || !rhi_backend_is_gl(rhi_backend())) {
        return 0.0;
    }
    return (double)rhi_patience_ns((uint64_t)(hang_s * 1e9)) / 1e9;
}

static void came_back(double s)
{
    if (s > 0.0 && rhi_backend_is_gl(rhi_backend())) {
        rhi_patience_note((uint64_t)(s * 1e9));
    }
}

void window_patience_start(void)
{
    ico_diag_set_driver_patience(window_patience_give, came_back);
}

const char *window_patience_words(double hang_s)
{
    static char text[400];
    const double s = window_patience_give(hang_s);

    text[0] = '\0';
    if (s > 0.0) {
        snprintf(text, sizeof text,
                 "window: GPU hang: an OpenGL driver may compile a program inside a draw or behind "
                 "it, so a call or a fence counts as a hang only after %.0f s (%u times the GPU "
                 "hang limit of %.1f s, or %u times this run's longest wait that came back; at "
                 "most %.0f s), or when the driver reports a loss\n",
                 s, RHI_PATIENCE_LIMITS, hang_s, RHI_PATIENCE_LIMITS,
                 (double)RHI_PATIENCE_MOST_NS / 1e9);
    }
    return text;
}
