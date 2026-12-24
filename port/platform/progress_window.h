/* progress_window.h: which window shows the first run's copy (main_host.c
 * progress_ui_open).
 *
 * The copy's progress is drawn by SDL's 2D renderer in a window of its own,
 * before the game's window opens.  A plain window's first choice is OpenGL
 * or OpenGL ES.  On a handheld whose games own the display (SDL's kmsdrm
 * driver) and whose graphics driver has no EGL configuration for it, that
 * window cannot be made, although the game's own Vulkan window can: the copy
 * then ran for minutes with nothing on the screen.  So where the plain
 * window or its renderer fails, a Vulkan window with SDL's Vulkan renderer is
 * tried, at the display's own size where the display is the window. */
#ifndef ICO_PLATFORM_PROGRESS_WINDOW_H
#define ICO_PLATFORM_PROGRESS_WINDOW_H

#include <stddef.h>

enum {
    ICO_PROGRESS_WINDOW_NONE, /* nothing on the screen */
    ICO_PROGRESS_WINDOW_PLAIN,
    ICO_PROGRESS_WINDOW_VULKAN,
    ICO_PROGRESS_WINDOW_TITLE /* a plain window without a renderer: its title alone */
};

/* The windows and renderers (SDL's; the test's are its own) */
typedef struct ProgressWindowOps {
    /* a window for the renderer kind; whole: over the whole display */
    void *(*window)(int vulkan, int whole, int w, int h);
    void *(*renderer)(void *window, int vulkan);
    void (*destroy)(void *window);
    const char *(*error)(void);
    /* the video driver ended and started again (kmsdrm keeps the display
       it opened for a plain window, which a Vulkan one must take itself);
       0 when it does not start */
    int (*restart)(void);
    /* the display's own size where the display is the window (kmsdrm), else 0 */
    int (*display_only)(int *w, int *h);
} ProgressWindowOps;

/* Opens the window and its renderer, w x h where the system has windows;
 * the kind opened, and in said the log's words: how, and why each try before
 * it failed. */
int ico_progress_window_open(const ProgressWindowOps *ops, int w, int h, void **window,
                             void **renderer, char *said, size_t cap);

#endif /* ICO_PLATFORM_PROGRESS_WINDOW_H */
