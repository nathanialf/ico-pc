/*
 * port/platform/window_made.c
 *
 * A window the game just made, and where its mode came from (window_made.h).
 */
#include "window_made.h"

#if defined(__ANDROID__) || defined(ICO_IOS)
void window_made(SDL_Window *w)
{
    (void)w;
}
#else
#include <stdio.h>

#include "config.h"
#include "gpu_access_linux.h"
#include "window_place.h"
#include "window_video.h"

/* the setting the start read the mode from (video_options.c) */
static void setting_words(char *out, size_t size)
{
    const char *key = "video.window_mode", *file = ico_config_source(key);

    if (file == NULL || ico_config_get_string(key, "")[0] == '\0') {
        key = "video.fullscreen"; /* read without the other */
        file = ico_config_source(key);
    }
    if (file != NULL) {
        snprintf(out, size, "%s (%s = %.24s)", file, key, ico_config_get_string(key, ""));
    } else {
        snprintf(out, size, "the default (no setting in the files)");
    }
}

void window_made(SDL_Window *w)
{
    const IcoGpuAccessFacts *gf = ico_gpu_access_current();
    char set[96], from[224] = "the window before the change of the Graphics API";
    int mode, cw = ICO_WINDOWVIDEO_W, ch = ICO_WINDOWVIDEO_H;
    IcoWindowPlace p;

    if (w == NULL) {
        return;
    }
    if (window_place_take(&p)) {
        mode = p.mode;
        setting_words(set, sizeof(set));
        if (p.displayOnly) {
            snprintf(from, sizeof(from),
                     "the video driver (no window manager: the window is the display), whatever "
                     "the setting says: %s",
                     set);
        } else {
            snprintf(from, sizeof(from), "%s", set);
        }
    } else {
        mode = ico_window_video_mode_now(w);
        if (mode == ICO_WINDOWVIDEO_WINDOWED) {
            SDL_GetWindowSize(w, &cw, &ch);
        }
    }
    ico_window_video_made(w, mode, cw, ch, gf != NULL && gf->cros, from);
}
#endif
