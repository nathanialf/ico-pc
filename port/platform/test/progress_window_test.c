/* progress_window_test.c: which window shows the first run's copy
 * (progress_window.h), with windows of the test's own: the plain window as
 * before; no plain window on a display without windows (a handheld whose
 * driver has no EGL configuration) and the Vulkan one at the display's size;
 * the plain window's renderer failing; neither, with both reasons said. */
#include <stdio.h>
#include <string.h>

#include "progress_window.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static struct {
    int plainWindow, plainRenderer, vulkan; /* what works */
    int displayOnly;
    int open, lastW, lastH, lastWhole;
    int restarts, restartFails;
} s;

static int s_win[2], s_ren;

static void *window(int vulkan, int whole, int w, int h)
{
    if (vulkan ? !s.vulkan : !s.plainWindow) {
        return NULL;
    }
    s.open++;
    s.lastW = w;
    s.lastH = h;
    s.lastWhole = whole;
    return &s_win[vulkan];
}

static void *renderer(void *win, int vulkan)
{
    CHECK(win == &s_win[vulkan]);
    return vulkan || s.plainRenderer ? &s_ren : NULL;
}

static void destroy(void *win)
{
    (void)win;
    s.open--;
}

static const char *error(void)
{
    return "Couldn't find matching EGL config";
}

static int restart(void)
{
    CHECK(s.open == 0); /* no window over the restart */
    s.restarts++;
    return !s.restartFails;
}

static int display_only(int *w, int *h)
{
    if (s.displayOnly) {
        *w = 640;
        *h = 480;
    }
    return s.displayOnly;
}

int main(void)
{
    static const ProgressWindowOps ops = {window, renderer, destroy, error, restart, display_only};
    void *win, *ren;
    char said[512];

    /* a desktop: the plain window, nothing else opened */
    memset(&s, 0, sizeof(s));
    s.plainWindow = s.plainRenderer = s.vulkan = 1;
    CHECK(ico_progress_window_open(&ops, 640, 360, &win, &ren, said, sizeof(said)) ==
          ICO_PROGRESS_WINDOW_PLAIN);
    CHECK(win == &s_win[0] && ren == &s_ren && s.open == 1 && s.lastH == 360 && !s.lastWhole);
    CHECK(s.restarts == 0);

    /* the handheld: the display is the window, no plain one: Vulkan at the
       display's size */
    memset(&s, 0, sizeof(s));
    s.vulkan = s.displayOnly = 1;
    CHECK(ico_progress_window_open(&ops, 640, 360, &win, &ren, said, sizeof(said)) ==
          ICO_PROGRESS_WINDOW_VULKAN);
    CHECK(win == &s_win[1] && ren == &s_ren && s.open == 1 && s.restarts == 1);
    CHECK(s.lastW == 640 && s.lastH == 480 && s.lastWhole);
    CHECK(strcmp(said, "the copy's progress is shown in a Vulkan window (a plain one: no window: "
                       "Couldn't find matching EGL config)") == 0);

    /* a plain window without a renderer: closed, then Vulkan; without
       Vulkan its title alone */
    memset(&s, 0, sizeof(s));
    s.plainWindow = s.vulkan = 1;
    CHECK(ico_progress_window_open(&ops, 640, 360, &win, &ren, said, sizeof(said)) ==
          ICO_PROGRESS_WINDOW_VULKAN);
    CHECK(s.open == 1 && s.lastH == 360 && !s.lastWhole);
    memset(&s, 0, sizeof(s));
    s.plainWindow = 1;
    CHECK(ico_progress_window_open(&ops, 640, 360, &win, &ren, said, sizeof(said)) ==
          ICO_PROGRESS_WINDOW_TITLE);
    CHECK(win == &s_win[0] && ren == NULL && s.open == 1);

    /* neither: said, with both reasons */
    memset(&s, 0, sizeof(s));
    s.displayOnly = 1;
    CHECK(ico_progress_window_open(&ops, 640, 360, &win, &ren, said, sizeof(said)) ==
          ICO_PROGRESS_WINDOW_NONE);
    CHECK(win == NULL && ren == NULL && s.open == 0);
    CHECK(strstr(said, "the copy runs with nothing on the screen (a plain window: no window: ") &&
          strstr(said, "; a Vulkan one: no window: "));

    /* the video driver not back: said, no window asked of it */
    memset(&s, 0, sizeof(s));
    s.vulkan = s.displayOnly = s.restartFails = 1;
    CHECK(ico_progress_window_open(&ops, 640, 360, &win, &ren, said, sizeof(said)) ==
          ICO_PROGRESS_WINDOW_NONE);
    CHECK(s.open == 0 && strstr(said, "did not start again"));

    if (failures) {
        printf("progress_window_test: %d failures\n", failures);
        return 1;
    }
    printf("progress_window_test: ok\n");
    return 0;
}
