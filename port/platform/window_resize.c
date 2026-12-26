/*
 * port/platform/window_resize.c
 *
 * The window's pixel size on its way to the renderer (window_resize.h).
 */
#include "window_resize.h"

#include <stdio.h>

#include "config.h"
#include "gpu_access_linux.h"
#include "rd.h"
#include "resize_settle.h"
#include "window_present.h"
#include "window_video.h"

/* a change that follows a new size starts at the game's next flip: later
   than this after it was handed over it is another one */
#define CAUSED_NS 1000000000ull

/* the window's size as the output and as the scene have it */
static ResizeSettle s_resize;
static int s_pumped;  /* the game's loop pumped the window once */
static int s_polling; /* inside ico_window_pump's event loop */
static Uint64 s_causedNs;

void window_resize_made(int w, int h)
{
    resize_settle_reset(&s_resize, w, h);
}

void window_resize_in_use(int w, int h, int *useW, int *useH)
{
    if (s_resize.useW <= 0 || s_resize.useH <= 0) {
        resize_settle_reset(&s_resize, w, h); /* the first renderer's */
    }
    *useW = s_resize.useW;
    *useH = s_resize.useH;
}

/* the renderer's output and swapchain and the touch zones */
static void output_pump(int now)
{
    const Uint64 t0 = SDL_GetTicksNS();

    if (resize_settle_output_due(&s_resize, t0) ||
        (now && (s_resize.outW != s_resize.wantW || s_resize.outH != s_resize.wantH))) {
        rd_resize_output((uint32_t)s_resize.wantW, (uint32_t)s_resize.wantH);
        resize_settle_output_done(&s_resize, t0, SDL_GetTicksNS());
        /* the swapchain at the new size: a pause of the host (video_apply) */
        g_windowPres.pausePendingNs += SDL_GetTicksNS() - t0;
        window_resize_touch();
    }
}

#if defined(__ANDROID__) || defined(ICO_IOS)
/* the window is always the whole screen: no mode and no size to ask for */
void window_resize_window_made(SDL_Window *win, int mode, int w, int h, int start)
{
    (void)win;
    (void)mode;
    (void)w;
    (void)h;
    (void)start;
}

void window_resize_start_picture(void) {}
#else
void window_resize_window_made(SDL_Window *win, int mode, int w, int h, int start)
{
    const IcoGpuAccessFacts *gf = ico_gpu_access_current();
    const char *key = "video.window_mode", *file = ico_config_source(key);
    char from[128] = "the window before the change of the Graphics API";

    if (win == NULL) {
        return; /* the next try makes one */
    }
    if (start) {
        if (file == NULL || ico_config_get_string(key, "")[0] == '\0') {
            key = "video.fullscreen"; /* read without the other (video_options.c) */
            file = ico_config_source(key);
        }
        if (file != NULL) {
            snprintf(from, sizeof(from), "%s (%s = %.24s)", file, key,
                     ico_config_get_string(key, ""));
        } else {
            snprintf(from, sizeof(from), "the default (no setting in the files)");
        }
    }
    ico_window_video_made(win, mode, w, h, gf != NULL && gf->cros, from);
}

void window_resize_start_picture(void)
{
    ico_window_video_tick(window_sdl(), SDL_GetTicksNS());
}
#endif

void window_resize_pump(int now)
{
    char said[200];

    window_resize_start_picture();
    output_pump(now);
    if (now || resize_settle_layout_due(&s_resize, SDL_GetTicksNS())) {
        resize_settle_layout_done(&s_resize);
        window_resize_apply();
        s_causedNs = SDL_GetTicksNS();
    }
    if (resize_settle_over(&s_resize, SDL_GetTicksNS(), said, sizeof(said))) {
        fprintf(stderr, "window: resized: %s\n", said);
    }
}

int window_resize_caused(void)
{
    return s_causedNs != 0 && SDL_GetTicksNS() - s_causedNs < CAUSED_NS;
}

void window_resize_chosen(void)
{
    s_causedNs = 0;
}

void window_resize_followed(void)
{
    uint32_t w = 0, h = 0;

    if (rd_output_followed(&w, &h) && w > 0 && h > 0) {
        if ((int)w != s_resize.wantW || (int)h != s_resize.wantH) {
            resize_settle_event(&s_resize, (int)w, (int)h, SDL_GetTicksNS());
        }
        s_resize.outW = (int)w; /* it is there already */
        s_resize.outH = (int)h;
    }
    s_pumped = 1;
}

void window_resize_polling(int on)
{
    s_polling = on && s_pumped;
}

/* The border or the title bar held with the mouse: Windows and macOS keep the
   event call, and with it the game, until it is let go, and SDL asks for the
   picture from in there (SDL_EVENT_WINDOW_EXPOSED, data1 1).  The last one is
   shown again at each size. */
bool SDLCALL window_resize_watch(void *userdata, SDL_Event *event)
{
    int w = 0, h = 0;

    (void)userdata;
    if (event->type == SDL_EVENT_WINDOW_EXPOSED && event->window.data1 == 1 && s_polling &&
        SDL_GetWindowSizeInPixels(window_sdl(), &w, &h) && w > 0 && h > 0) {
        if (w != s_resize.wantW || h != s_resize.wantH) {
            resize_settle_event(&s_resize, w, h, SDL_GetTicksNS());
        }
        output_pump(0);
        s_resize.held += rd_present_again() ? 1u : 0u;
    }
    return true;
}

void window_resize_event(int w, int h)
{
    resize_settle_event(&s_resize, w, h, SDL_GetTicksNS());
    if (!s_pumped) {
        window_resize_pump(1);
    } else if (w == s_resize.outW && h == s_resize.outH) {
        window_resize_touch(); /* the same size: the safe area may be another */
    }
}
