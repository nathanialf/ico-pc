/* window_size_test.c: the windowed size as the game asks for it and as the
 * window system gives it (window_video.c, issue 243), over a made-up SDL.
 *
 * The ChromeOS shell is Chromium's rule as its source reads: a window first
 * shown in full screen comes out of it at the work area's size
 * (components/exo/shell_surface_base.cc, restore_bounds), a size the window
 * had when it went into full screen comes back (ash/wm/default_state.cc),
 * and a windowed window takes the size its program gives it.  Everywhere
 * else the made size comes back, and the window calls the game makes there
 * are compared with a fixed list: no other desktop is asked for anything
 * new. */
#include "../window_video.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int s_failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s: ", s_case);                                                           \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_failures++;                                                                          \
        }                                                                                          \
    } while (0)

static const char *s_case = "";

/* ---- the window system ---- */
enum { WORK_W = 1669, WORK_H = 890, FULL_W = 1669, FULL_H = 939 };

static struct {
    const char *driver;
    int refuses; /* sets its own size again whatever is asked */
    int workW, workH;
    SDL_WindowFlags flags;
    int w, h;         /* the window */
    int backW, backH; /* its size out of full screen or maximised */
    int asks;         /* SDL_SetWindowSize calls */
    char calls[1024]; /* the calls that change the window */
} s_sys;

static SDL_Window *const WIN = (SDL_Window *)&s_sys;
static SDL_DisplayMode s_mode = {.w = FULL_W, .h = FULL_H, .refresh_rate = 60.0f};

static void call(const char *fmt, ...)
{
    const size_t at = strlen(s_sys.calls);
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(s_sys.calls + at, sizeof(s_sys.calls) - at, fmt, ap);
    va_end(ap);
}

static void size_to(int w, int h)
{
    s_sys.w = w;
    s_sys.h = h;
}

/* into and out of full screen: the game's request or the system's own key */
static void sys_full(int on)
{
    const int is = (s_sys.flags & SDL_WINDOW_FULLSCREEN) != 0;

    if (on == is) {
        return;
    }
    if (on) {
        if (!(s_sys.flags & SDL_WINDOW_MAXIMIZED)) {
            s_sys.backW = s_sys.w;
            s_sys.backH = s_sys.h;
        }
        s_sys.flags = (s_sys.flags | SDL_WINDOW_FULLSCREEN) & ~SDL_WINDOW_MAXIMIZED;
        size_to(FULL_W, FULL_H);
    } else {
        s_sys.flags &= ~SDL_WINDOW_FULLSCREEN;
        size_to(s_sys.backW, s_sys.backH);
    }
}

bool SDL_SetWindowFullscreen(SDL_Window *w, bool on)
{
    (void)w;
    call("full %d;", on);
    sys_full(on);
    return true;
}

bool SDL_SetWindowSize(SDL_Window *w, int cw, int ch)
{
    (void)w;
    call("size %dx%d;", cw, ch);
    s_sys.asks++;
    if (!(s_sys.flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED)) && !s_sys.refuses) {
        size_to(cw, ch);
    }
    return true;
}

bool SDL_MaximizeWindow(SDL_Window *w)
{
    (void)w;
    call("max;");
    s_sys.backW = s_sys.w;
    s_sys.backH = s_sys.h;
    s_sys.flags |= SDL_WINDOW_MAXIMIZED;
    size_to(s_sys.workW, s_sys.workH);
    return true;
}

bool SDL_RestoreWindow(SDL_Window *w)
{
    (void)w;
    call("restore;");
    if (s_sys.flags & SDL_WINDOW_MAXIMIZED) {
        s_sys.flags &= ~SDL_WINDOW_MAXIMIZED;
        size_to(s_sys.backW, s_sys.backH);
    }
    return true;
}

bool SDL_SetWindowBordered(SDL_Window *w, bool on)
{
    (void)w;
    call("border %d;", on);
    s_sys.flags = on ? s_sys.flags & ~SDL_WINDOW_BORDERLESS : s_sys.flags | SDL_WINDOW_BORDERLESS;
    return true;
}

bool SDL_SetWindowPosition(SDL_Window *w, int x, int y)
{
    (void)w;
    (void)x;
    (void)y;
    call("place;");
    return true;
}

bool SDL_SetWindowFullscreenMode(SDL_Window *w, const SDL_DisplayMode *m)
{
    (void)w;
    call("mode %d;", m != NULL);
    return true;
}

const SDL_DisplayMode *SDL_GetWindowFullscreenMode(SDL_Window *w)
{
    (void)w;
    return &s_mode;
}

bool SDL_SyncWindow(SDL_Window *w)
{
    (void)w;
    return true;
}

SDL_WindowFlags SDL_GetWindowFlags(SDL_Window *w)
{
    (void)w;
    return s_sys.flags;
}

bool SDL_GetWindowSize(SDL_Window *w, int *cw, int *ch)
{
    (void)w;
    *cw = s_sys.w;
    *ch = s_sys.h;
    return true;
}

bool SDL_GetWindowSizeInPixels(SDL_Window *w, int *cw, int *ch)
{
    return SDL_GetWindowSize(w, cw, ch);
}

bool SDL_GetWindowPosition(SDL_Window *w, int *x, int *y)
{
    (void)w;
    *x = *y = 0;
    return true;
}

float SDL_GetWindowDisplayScale(SDL_Window *w)
{
    (void)w;
    return 1.15f;
}

SDL_DisplayID SDL_GetDisplayForWindow(SDL_Window *w)
{
    (void)w;
    return 1;
}

const SDL_DisplayMode *SDL_GetDesktopDisplayMode(SDL_DisplayID d)
{
    (void)d;
    return &s_mode;
}

bool SDL_GetDisplayBounds(SDL_DisplayID d, SDL_Rect *r)
{
    (void)d;
    *r = (SDL_Rect){0, 0, FULL_W, FULL_H};
    return true;
}

const char *SDL_GetCurrentVideoDriver(void)
{
    return s_sys.driver;
}

const char *SDL_GetError(void)
{
    return "";
}

/* ---- the game's side ---- */
static Uint64 s_now;

/* ms of pumps, one every 16 ms */
static void run(unsigned ms)
{
    for (unsigned t = 0; t < ms; t += 16) {
        s_now += 16000000ull;
        ico_window_video_tick(WIN, s_now);
    }
}

/* the window made in mode, as the start does (window_host.c) */
static void made(const char *driver, int chromeos, int mode)
{
    memset(&s_sys, 0, sizeof(s_sys));
    s_sys.driver = driver;
    s_sys.workW = WORK_W;
    s_sys.workH = WORK_H;
    size_to(960, 720);
    if (mode == ICO_WINDOWVIDEO_FULLSCREEN) {
        sys_full(1);
        if (chromeos && strcmp(driver, "wayland") == 0) {
            s_sys.backW = WORK_W; /* shown first in full screen: the work area */
            s_sys.backH = WORK_H;
        }
    }
    ico_window_video_made(WIN, mode, 960, 720, chromeos, "a test");
}

static void is_size(int w, int h, const char *when)
{
    CHECK(s_sys.w == w && s_sys.h == h, "%s: the window is %dx%d, want %dx%d", when, s_sys.w,
          s_sys.h, w, h);
}

static void log_open(FILE **f, int *kept)
{
    fflush(stderr);
    *kept = dup(2);
    *f = tmpfile();
    if (*f != NULL) {
        dup2(fileno(*f), 2);
    }
}

static void log_close(FILE *f, int kept, char *out, size_t size)
{
    size_t n = 0;

    fflush(stderr);
    dup2(kept, 2);
    close(kept);
    if (f != NULL) {
        rewind(f);
        n = fread(out, 1, size - 1, f);
        fclose(f);
    }
    out[n] = '\0';
}

static int count(const char *s, const char *what)
{
    int n = 0;

    for (; (s = strstr(s, what)) != NULL; s += strlen(what)) {
        n++;
    }
    return n;
}

/* Everything the options and the system's key do, on a desktop that gives
   the made size back.  The remembered size lives as long as the program, so
   this runs first. */
static void others(const char *driver, int chromeos, const char *want)
{
    s_case = driver;
    made(driver, chromeos, ICO_WINDOWVIDEO_FULLSCREEN);
    run(2000);
    sys_full(0); /* the system's own key */
    run(2000);
    is_size(960, 720, "out of full screen by the system");
    CHECK(s_sys.calls[0] == '\0', "the system's key made the game call \"%s\"", s_sys.calls);
    sys_full(1);
    run(2000);
    ico_window_video_mode(WIN, ICO_WINDOWVIDEO_WINDOWED, NULL, NULL);
    run(2000);
    is_size(960, 720, "Windowed chosen");
    ico_window_video_mode(WIN, ICO_WINDOWVIDEO_BORDERLESS, NULL, NULL);
    run(2000);
    ico_window_video_mode(WIN, ICO_WINDOWVIDEO_FULLSCREEN, NULL, NULL);
    run(2000);
    ico_window_video_mode(WIN, ICO_WINDOWVIDEO_WINDOWED, NULL, NULL);
    run(2000);
    is_size(960, 720, "Windowed again");
    CHECK(strcmp(s_sys.calls, want) == 0, "the calls\n  %s\nwant\n  %s", s_sys.calls, want);
}

#define PLACED                                                                                     \
    "full 0;border 1;size 960x720;place;"                                                          \
    "border 0;place;size 1669x939;"                                                                \
    "border 1;mode 1;full 1;"                                                                      \
    "full 0;border 1;size 960x720;place;"
#define WAYLAND                                                                                    \
    "full 0;border 1;size 960x720;place;"                                                          \
    "border 0;max;"                                                                                \
    "restore;border 1;mode 1;full 1;"                                                              \
    "full 0;border 1;size 960x720;place;"

int main(void)
{
    char log[8192];
    FILE *f;
    int kept;

    others("windows", 0, PLACED);
    others("cocoa", 0, PLACED);
    others("x11", 0, PLACED);
    others("wayland", 0, WAYLAND);
    others("x11", 1, PLACED); /* ChromeOS's X server: its bridge is the window manager */

    s_case = "chromeos, the key";
    made("wayland", 1, ICO_WINDOWVIDEO_FULLSCREEN);
    log_open(&f, &kept);
    run(2000);
    sys_full(0);
    run(300);
    sys_full(1); /* back before it settled: nothing is asked in full screen */
    run(2000);
    const int early = s_sys.asks;
    sys_full(0);
    run(2000);
    log_close(f, kept, log, sizeof(log));
    CHECK(early == 0, "%d sizes asked for before full screen was left for good", early);
    is_size(960, 720, "out of full screen by the system's key");
    CHECK(strstr(log, "window: size: out of full screen for the first time: the system gave "
                      "1669x890, the Windowed size 960x720 asked\n") != NULL,
          "no line for the request in\n%s", log);
    CHECK(strstr(log,
                 "window: size: windowed 960x720 in use (960x720 pixels, scale 1.15); the "
                 "game last asked for windowed 960x720; the last size not the game's "
                 "1669x890: SDL holds the size asked for; Wayland does not confirm it\n") != NULL,
          "no line for the settled size in\n%s", log);
    CHECK(count(log, "\n") == 4, "%d lines, want 4 (full screen twice, the request, the size)\n%s",
          count(log, "\n"), log);

    /* the player's own size, by a key of the system's: left alone, and what
       comes back */
    size_to(834, 890);
    run(2000);
    sys_full(1);
    run(2000);
    sys_full(0);
    run(2000);
    is_size(834, 890, "the player's size after full screen");
    CHECK(s_sys.asks == 1, "%d sizes asked for, want 1", s_sys.asks);

    s_case = "chromeos, Options after the key";
    made("wayland", 1, ICO_WINDOWVIDEO_FULLSCREEN);
    run(1000);
    sys_full(0);
    run(100); /* the size is still the system's when Fullscreen is chosen */
    ico_window_video_mode(WIN, ICO_WINDOWVIDEO_FULLSCREEN, NULL, NULL);
    run(1000);
    ico_window_video_mode(WIN, ICO_WINDOWVIDEO_WINDOWED, NULL, NULL);
    run(1000);
    is_size(960, 720, "Windowed chosen: the system's size was not remembered");

    s_case = "chromeos, the size refused";
    made("wayland", 1, ICO_WINDOWVIDEO_FULLSCREEN);
    s_sys.refuses = 1;
    run(1000);
    log_open(&f, &kept);
    sys_full(0);
    run(10000);
    log_close(f, kept, log, sizeof(log));
    CHECK(s_sys.asks == 1, "%d sizes asked for, want 1: not fought over", s_sys.asks);
    CHECK(strstr(log, "the size is the system's or the player's, not the one asked for\n") != NULL,
          "the refusal is not in\n%s", log);

    s_case = "chromeos, a small screen";
    made("wayland", 1, ICO_WINDOWVIDEO_FULLSCREEN);
    size_to(1200, 690); /* its full screen */
    s_sys.backW = 1200;
    s_sys.backH = 640;
    run(1000);
    sys_full(0);
    run(2000);
    is_size(960, 640, "never more than the system gave");

    s_case = "chromeos, snapped out of full screen";
    made("wayland", 1, ICO_WINDOWVIDEO_FULLSCREEN);
    run(1000);
    s_sys.backW = 834; /* half the screen, by the system's snap key */
    sys_full(0);
    run(2000);
    is_size(834, 890, "the snap is the player's");
    CHECK(s_sys.asks == 0, "%d sizes asked for, want 0", s_sys.asks);
    sys_full(1); /* and stays so: the whole work area later is the player's too */
    s_sys.backW = WORK_W;
    run(1000);
    sys_full(0);
    run(2000);
    CHECK(s_sys.asks == 0, "%d sizes asked for after the snap, want 0", s_sys.asks);

    s_case = "chromeos, snapped to two thirds";
    made("wayland", 1, ICO_WINDOWVIDEO_FULLSCREEN);
    s_sys.backW = 1113;
    run(1000);
    sys_full(0);
    run(2000);
    is_size(1113, 890, "the snap is the player's");

    s_case = "chromeos, maximised out of full screen";
    made("wayland", 1, ICO_WINDOWVIDEO_FULLSCREEN);
    run(1000);
    sys_full(0);
    s_sys.flags |= SDL_WINDOW_MAXIMIZED;
    run(2000);
    is_size(WORK_W, WORK_H, "maximised by the player");
    CHECK(s_sys.asks == 0, "%d sizes asked for while maximised, want 0", s_sys.asks);
    s_sys.flags &= ~SDL_WINDOW_MAXIMIZED;
    size_to(WORK_W - 20, WORK_H - 20); /* the work area, a little inset */
    run(2000);
    is_size(960, 720, "the maximised window restored");

    s_case = "chromeos, not in full screen yet";
    made("wayland", 1, ICO_WINDOWVIDEO_WINDOWED);
    ico_window_video_made(WIN, ICO_WINDOWVIDEO_FULLSCREEN, 960, 720, 1, "a test");
    run(1000); /* asked for, not given yet */
    sys_full(1);
    s_sys.backW = WORK_W;
    s_sys.backH = WORK_H;
    run(1000);
    sys_full(0);
    run(2000);
    is_size(960, 720, "full screen came late");

    s_case = "the player's border";
    made("windows", 0, ICO_WINDOWVIDEO_WINDOWED);
    run(1000);
    log_open(&f, &kept);
    size_to(1200, 800);
    run(1000);
    log_close(f, kept, log, sizeof(log));
    CHECK(strstr(log, "windowed 1200x800 in use (1200x800 pixels, scale 1.15); the game last "
                      "asked for windowed 960x720; the last size not the game's 1200x800: the "
                      "size is the system's or the player's, not the one asked for\n") != NULL,
          "the player's size is not in\n%s", log);
    CHECK(s_sys.calls[0] == '\0', "the game called \"%s\"", s_sys.calls);

    s_case = "chromeos, windowed from the start";
    made("wayland", 1, ICO_WINDOWVIDEO_WINDOWED);
    run(1000);
    size_to(WORK_W, WORK_H); /* the player's */
    run(1000);
    CHECK(s_sys.asks == 0, "%d sizes asked for, want 0", s_sys.asks);

    if (s_failures) {
        printf("window_size_test: %d failures\n", s_failures);
        return 1;
    }
    printf("window_size_test: ok\n");
    return 0;
}
