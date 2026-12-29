/*
 * port/platform/window_long_call.c
 *
 * The long calls' and the not selected window's lines (window_long_call.h,
 * long_call.h).
 */
#include "window_long_call.h"

#include <stdio.h>
#include <string.h>

#include "host_loop.h"
#include "ico_thread.h"
#include "long_call.h"
#include "rhi.h"
#include "window_present.h"

static LongCalls s_calls;

static unsigned state_of(SDL_Window *w)
{
    const SDL_WindowFlags f = w != NULL ? SDL_GetWindowFlags(w) : 0;

    return ((f & SDL_WINDOW_INPUT_FOCUS) ? LONG_CALL_SELECTED : 0u) |
           ((f & SDL_WINDOW_OCCLUDED) ? LONG_CALL_COVERED : 0u) |
           ((f & SDL_WINDOW_MINIMIZED) ? LONG_CALL_MINIMISED : 0u) |
           ((f & SDL_WINDOW_HIDDEN) ? LONG_CALL_HIDDEN : 0u);
}

const char *window_state_text(SDL_Window *w, char *buf, size_t size)
{
    const unsigned s = state_of(w);

    snprintf(buf, size, "%s%s%s%s", (s & LONG_CALL_SELECTED) ? "selected" : "not selected",
             (s & LONG_CALL_COVERED) ? ", covered" : "",
             (s & LONG_CALL_MINIMISED) ? ", minimised" : "",
             (s & LONG_CALL_HIDDEN) ? ", hidden" : "");
    return buf;
}

void window_long_call_state(SDL_Window *w)
{
    static unsigned s_was;
    const unsigned s = state_of(w);

    if ((s_was & ~s & LONG_CALL_COVERED) != 0) {
        char t[64];

        fprintf(stderr, "window: uncovered at vsync %u (the window: %s)\n", ico_host_vsync_count(),
                window_state_text(w, t, sizeof t));
    }
    s_was = s;
    long_call_event(&s_calls, ico_thread_now_ms(), s, NULL);
}

void window_long_call_event(SDL_Window *w, const char *name)
{
    long_call_event(&s_calls, ico_thread_now_ms(), state_of(w), name);
}

void window_long_call_step(double ms)
{
    const double now = ico_thread_now_ms();

    long_call_span(&s_calls, LONG_CALL_STEP, now - ms, now);
}

void window_long_call_pump(double ms)
{
    const double now = ico_thread_now_ms();

    long_call_span(&s_calls, LONG_CALL_EVENTS_PUMP, now - ms, now);
}

void window_long_call_record(const RdPerfRecord *r)
{
    /* the replay's parts in its order; the parts' own ends are not kept, so
       each is taken to end where the ones before it leave it */
    const struct {
        LongCallKind kind;
        double ms;
    } part[] = {
        {LONG_CALL_FENCE, r->waitMs},    {LONG_CALL_ACQUIRE, r->acquireMs},
        {LONG_CALL_UPLOAD, r->uploadMs}, {LONG_CALL_WALK, r->walkMs},
        {LONG_CALL_SUBMIT, r->submitMs},
    };

    const double refreshMs = (double)window_refresh_ns(1000000000ull / 60u) / 1e6;
    const size_t parts = sizeof part / sizeof part[0];
    LongCallKind pk[2];
    double pms[2], after[2], end = r->startMs;
    const int presents = r->presented ? long_call_present(r->presentSplit, r->presentMs,
                                                          r->presentCallMs, pk, pms, after)
                                      : 0;
    char text[768];
    LongCall l;
    bool line;

    /* the reads of the GPU's memory come before the replay's start */
    for (size_t i = 0; i < parts + 1u + (size_t)presents; i++) {
        LongCallKind kind;
        double ms, at;

        if (i < parts) {
            kind = part[i].kind;
            ms = part[i].ms;
            at = end += ms;
        } else if (i == parts) {
            kind = LONG_CALL_READBACK;
            ms = r->readbackMs;
            at = r->startMs;
        } else {
            kind = pk[i - parts - 1u];
            ms = pms[i - parts - 1u];
            at = (r->presentEndMs > 0.0 ? r->presentEndMs : r->startMs + r->totalMs) -
                 after[i - parts - 1u];
        }
        if (!long_call_add(&s_calls, kind, ms, at, refreshMs, &l, &line) || !line) {
            continue;
        }
        (void)long_call_text(&s_calls, &l, r->replay, text, sizeof text);
        fprintf(stderr,
                "window: %s; the replay's own work: %u textures and %.0f KB uploaded, %u "
                "pipelines created\n",
                text, r->textureUploads, (double)r->uploadBytes / 1024.0, r->pipelineCreates);
    }
}

void window_long_call_block(void)
{
    const double now = ico_thread_now_ms();
    char text[768];

    /* SDL's wait for the desktop is a swap interval's on Wayland, and the game
       asks none there (gl_swapchain.c): a 50 ms swap is something else's */
    const char *d = SDL_GetCurrentVideoDriver();
    const bool sdlWaits = rhi_backend_is_gl(rhi_backend()) && d != NULL &&
                          strcmp(d, "wayland") == 0 && strcmp(rhi_present_mode_name(), "fifo") == 0;

    if (long_call_block_text(&s_calls, text, sizeof text) > 0) {
        fprintf(stderr, "window: %s\n", text);
    }
    if (long_call_focus_text(&s_calls, now, sdlWaits, text, sizeof text) > 0) {
        fprintf(stderr, "window: %s\n", text);
    }
    long_call_block_end(&s_calls, now);
}
