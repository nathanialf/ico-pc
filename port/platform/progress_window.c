/* progress_window.c: see progress_window.h. */
#include "progress_window.h"

#include <stdio.h>
#include <string.h>

int ico_progress_window_open(const ProgressWindowOps *ops, int w, int h, void **window,
                             void **renderer, char *said, size_t cap)
{
    char why[2][160] = {"", ""};

    *window = *renderer = NULL;
    for (int vulkan = 0; vulkan < 2; vulkan++) {
        if (vulkan && !ops->restart()) {
            snprintf(why[1], sizeof(why[1]), "the video driver did not start again: %s",
                     ops->error());
            break;
        }
        int dw = w, dh = h;
        const int whole = vulkan && ops->display_only(&dw, &dh);
        void *win = ops->window(vulkan, whole, whole ? dw : w, whole ? dh : h);
        void *ren = win != NULL ? ops->renderer(win, vulkan) : NULL;

        if (ren != NULL) {
            *window = win;
            *renderer = ren;
            if (vulkan) {
                snprintf(said, cap,
                         "the copy's progress is shown in a Vulkan window (a plain one: %s)",
                         why[0]);
            } else {
                snprintf(said, cap, "the copy's progress is shown in a window");
            }
            return vulkan ? ICO_PROGRESS_WINDOW_VULKAN : ICO_PROGRESS_WINDOW_PLAIN;
        }
        snprintf(why[vulkan], sizeof(why[vulkan]), "%s: %s",
                 win != NULL ? "no renderer" : "no window", ops->error());
        if (win != NULL) {
            ops->destroy(win);
        }
    }
    int dw = w, dh = h;
    if (strncmp(why[0], "no renderer", 11) == 0 && !ops->display_only(&dw, &dh) &&
        (*window = ops->window(0, 0, w, h)) != NULL) {
        snprintf(said, cap,
                 "the copy's progress is shown in a window's title alone (a plain window: %s; a "
                 "Vulkan one: %s)",
                 why[0], why[1]);
        return ICO_PROGRESS_WINDOW_TITLE;
    }
    snprintf(said, cap,
             "no progress window: the copy runs with nothing on the screen (a plain window: %s; a "
             "Vulkan one: %s)",
             why[0], why[1]);
    return ICO_PROGRESS_WINDOW_NONE;
}
