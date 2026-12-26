/* window_made_test.c: where the window's mode came from, in the words of the
 * start's line (window_made.c), over a made-up configuration, start place and
 * window: the file's window_mode, the older fullscreen key, neither, a video
 * driver without a window manager, and a change of the Graphics API. */
#include "../window_made.h"

#include <stdio.h>
#include <string.h>

#include "../gpu_access_linux.h"
#include "../window_place.h"
#include "../window_video.h"

static const char *s_mode, *s_full; /* the two keys' values, NULL: not in the files */
static IcoWindowPlace s_place;
static int s_fresh;
static int s_gotMode, s_gotW, s_gotH, s_calls;
static char s_from[256];

const char *ico_config_source(const char *path)
{
    return (strcmp(path, "video.window_mode") == 0 ? s_mode : s_full) != NULL ? "config.toml"
                                                                              : NULL;
}

const char *ico_config_get_string(const char *path, const char *def)
{
    const char *v = strcmp(path, "video.window_mode") == 0 ? s_mode : s_full;

    return v != NULL ? v : def;
}
#if defined(__linux__) && !defined(__ANDROID__)
const IcoGpuAccessFacts *ico_gpu_access_current(void)
{
    return NULL;
}
#endif
int window_place_take(IcoWindowPlace *p)
{
    const int f = s_fresh;

    *p = s_place;
    s_fresh = 0;
    return f;
}

int ico_window_video_mode_now(SDL_Window *w)
{
    (void)w;
    return ICO_WINDOWVIDEO_WINDOWED;
}

bool SDL_GetWindowSize(SDL_Window *w, int *cw, int *ch)
{
    (void)w;
    *cw = 1200;
    *ch = 800;
    return true;
}

void ico_window_video_made(SDL_Window *w, int mode, int width, int height, int chromeos,
                           const char *from)
{
    (void)w;
    (void)chromeos;
    s_gotMode = mode;
    s_gotW = width;
    s_gotH = height;
    s_calls++;
    snprintf(s_from, sizeof(s_from), "%s", from);
}

static int s_failures;

static void is(int mode, int w, int h, const char *from)
{
    static char win;

    s_calls = 0;
    window_made((SDL_Window *)(void *)&win);
    if (s_calls != 1 || s_gotMode != mode || s_gotW != w || s_gotH != h ||
        strcmp(s_from, from) != 0) {
        printf("FAIL: %d calls, mode %d at %dx%d from [%s]\nwant mode %d at %dx%d from [%s]\n",
               s_calls, s_gotMode, s_gotW, s_gotH, s_from, mode, w, h, from);
        s_failures++;
    }
}

int main(void)
{
    s_place = (IcoWindowPlace){ICO_WINDOWVIDEO_FULLSCREEN, 960, 720, 0, 0};
    s_mode = "fullscreen";
    s_fresh = 1;
    is(ICO_WINDOWVIDEO_FULLSCREEN, 960, 720, "config.toml (video.window_mode = fullscreen)");
    /* the same run's next window: the change of the Graphics API's */
    is(ICO_WINDOWVIDEO_WINDOWED, 1200, 800, "the window before the change of the Graphics API");

    s_mode = NULL;
    s_full = "true";
    s_fresh = 1;
    is(ICO_WINDOWVIDEO_FULLSCREEN, 960, 720, "config.toml (video.fullscreen = true)");

    s_full = NULL;
    s_fresh = 1;
    s_place.mode = ICO_WINDOWVIDEO_WINDOWED;
    is(ICO_WINDOWVIDEO_WINDOWED, 960, 720, "the default (no setting in the files)");

    /* no window manager: the display's mode, not the setting's */
    s_mode = "windowed";
    s_fresh = 1;
    s_place = (IcoWindowPlace){ICO_WINDOWVIDEO_FULLSCREEN, 640, 480, 1, 1};
    is(ICO_WINDOWVIDEO_FULLSCREEN, 960, 720,
       "the video driver (no window manager: the window is the display), whatever the setting "
       "says: config.toml (video.window_mode = windowed)");

    s_calls = 0;
    window_made(NULL);
    if (s_calls != 0) {
        printf("FAIL: no window, yet noted\n");
        s_failures++;
    }
    printf("window_made_test: %s\n", s_failures ? "failures" : "ok");
    return s_failures != 0;
}
