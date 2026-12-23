/* start_order_test.c: which window systems a start asks, in which order, when
 * the way to the graphics chip falls away under it (start_guard_host.c
 * start_guard_video_start, issue 243).
 *
 * That file itself is in this program, with SDL's video start, the way to
 * the chip (card_route_host.c), the session's sockets and the log faked: a
 * start is a row of what each would answer, and what is held is the list of
 * orders SDL was given and the driver the start ended on.  No display. */
#define SDL_GetCurrentVideoDriver fake_current_driver
#define SDL_QuitSubSystem fake_quit_subsystem
#define win_frame_read_globals fake_read_globals
#define win_frame_libdecor fake_libdecor
#define win_bridge_probe_x fake_probe_x
#define win_bridge_probe_wayland fake_probe_wayland
#include "../start_guard_host.c"
#undef SDL_GetCurrentVideoDriver
#undef SDL_QuitSubSystem

#include <stdarg.h>

#include "../../test/ico_check.h"

/* --- one start's world ----------------------------------------------------- */

static struct {
    int route[3];    /* what card_route_before_video gives: 2 the X11 form, 1 Wayland, 0 none */
    int inUse;       /* card_route_in_use before it */
    int xUp;         /* SDL comes up on the way's X server */
    int wUp;         /* SDL comes up on the way's Wayland connection */
    int sessionX;    /* the session's X server answers */
    int nodeOpens;   /* the render node opens */
    int at;          /* card_route_before_video's calls */
    int quits;       /* SDL's video ended again */
    char driver[12]; /* SDL's now */
    char tried[200]; /* the orders, "|" between */
    char log[8000];
} w;

const char *fake_current_driver(void);

const char *fake_current_driver(void)
{
    return w.driver[0] != '\0' ? w.driver : NULL;
}

void fake_quit_subsystem(SDL_InitFlags flags);

void fake_quit_subsystem(SDL_InitFlags flags)
{
    (void)flags;
    w.quits++;
    w.driver[0] = '\0';
}

void fake_read_globals(const char *path, int limitMs, WinFrameFacts *f)
{
    (void)path;
    (void)limitMs;
    f->wayland = WB_SOCK_ANSWERS;
    f->globals = 15;
    f->whole = 1;
}

WinFrameLibdecor fake_libdecor(const char *name)
{
    (void)name;
    return WIN_FRAME_LIBDECOR_NONE;
}

WbSock fake_probe_x(const char *path, int limitMs, double *secs)
{
    (void)path;
    (void)limitMs;
    (void)secs;
    return w.sessionX ? WB_SOCK_ANSWERS : WB_SOCK_SILENT;
}

WbSock fake_probe_wayland(const char *path, int limitMs, double *secs)
{
    (void)path;
    (void)limitMs;
    (void)secs;
    return WB_SOCK_ANSWERS;
}

int card_route_in_use(void)
{
    return w.inUse;
}

int card_route_before_video(void)
{
    return w.route[w.at < 2 ? w.at++ : 2];
}

int card_route_after_video(const char *driver)
{
    const int form = w.route[w.at - 1];
    /* as card_route_host.c: another try only after the X11 form failed and
       the Wayland form's bridge is up */
    return form == 2 && (driver == NULL || strcmp(driver, "x11") != 0) && w.route[w.at] == 1;
}

const char *card_route_begin(const char *backend, bool (*have)(const char *name))
{
    (void)have;
    return backend;
}

bool ico_video_start_orders(const char *who, const char *first, const char *second)
{
    const int named = first != NULL && strchr(first, ',') == NULL; /* the way's, not an order */
    const int form = named && w.at > 0 ? w.route[w.at - 1] : 0;
    const size_t at = strlen(w.tried);
    (void)who;
    (void)second;
    snprintf(w.tried + at, sizeof w.tried - at, "%s%s", at ? "|" : "",
             first != NULL ? first : "own");
    const int up = form == 2 ? w.xUp : form == 1 ? w.wUp : 1;
    snprintf(w.driver, sizeof w.driver, "%.*s", up && first != NULL ? (int)strcspn(first, ",") : 0,
             first != NULL ? first : "");
    return up != 0;
}

const char *ico_video_start_default_order(void)
{
    return NULL;
}

void ico_diag_log(const char *fmt, ...)
{
    const size_t at = strlen(w.log);
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(w.log + at, sizeof w.log - at, fmt, ap);
    va_end(ap);
    snprintf(w.log + strlen(w.log), sizeof w.log - strlen(w.log), "\n");
}

/* --- the rest of the game, not asked here ---------------------------------- */

void ico_diag_step(const char *fmt, ...)
{
    (void)fmt;
}

void ico_diag_exit_known(const char *why)
{
    (void)why;
}

const char *ico_diag_version(void)
{
    return "test";
}

FILE *ico_fopen(const char *path, const char *mode)
{
    return fopen(path, mode);
}

const IcoGpuAccessFacts *ico_gpu_access_current(void)
{
    static IcoGpuAccessFacts f;
    f.cros = 1;
    f.opened = w.nodeOpens;
    return &f;
}

void ico_host_console_text(const char *text)
{
    (void)text;
}

int ico_host_logs_dir(char *out, size_t size)
{
    (void)out;
    (void)size;
    return -1;
}

int ico_path_join(char *out, size_t size, const char *dir, const char *name)
{
    return snprintf(out, size, "%s/%s", dir, name) < (int)size ? 0 : -1;
}

const LastRunFacts *exit_info_last_facts(void)
{
    return NULL;
}

int last_run_boot_now(char *out, size_t size)
{
    snprintf(out, size, "boot");
    return 0;
}

void last_run_end_async(const char *words)
{
    (void)words;
}

void end_watch_sdl_before(void) {}

void end_watch_sdl_after(void) {}

int ui_popup_push_held(const char *title, const char *body, int seconds)
{
    (void)title;
    (void)body;
    (void)seconds;
    return 0;
}

const char *ui_str(UiStrId id)
{
    (void)id;
    return "";
}

/* --- the starts ------------------------------------------------------------ */

static void start(const char *what, int form, int then, const char *tried, const char *driver)
{
    w.route[0] = form;
    w.route[1] = then;
    w.route[2] = 0;
    w.at = w.quits = 0;
    w.driver[0] = w.tried[0] = w.log[0] = '\0';
    CHECK(start_guard_video_start(), "%s: no display", what);
    CHECK(strcmp(w.tried, tried) == 0 && strcmp(w.driver, driver) == 0,
          "%s: SDL was given \"%s\" (wanted \"%s\"), up on %s (wanted %s)\n%s", what, w.tried,
          tried, w.driver, driver, w.log);
}

int main(void)
{
    if (getenv(START_GUARD_PROBE_ENV) != NULL) {
        return 1; /* a display probe's child: neither driver opens */
    }
    (void)setenv("DISPLAY", ":0", 1);
    (void)setenv("WAYLAND_DISPLAY", "wayland-0", 1);
    (void)setenv("XDG_RUNTIME_DIR", "/nonexistent", 1);
    (void)unsetenv("SDL_VIDEODRIVER");
    (void)unsetenv("SDL_VIDEO_DRIVER");
    start_guard_begin(NULL, 1, "test");

    /* no way to the chip: the processor draws, X11 first for the title bar */
    w.inUse = 0;
    w.sessionX = 1;
    start("the processor", 0, 0, "x11,wayland", "x11");
    w.sessionX = 0;
    start("the processor, no X server", 0, 0, "wayland,x11", "wayland");
    /* the render node opens: the chip is Wayland's there */
    w.sessionX = w.nodeOpens = 1;
    start("an openable node", 0, 0, "wayland,x11", "wayland");
    w.nodeOpens = 0;
    /* on the way */
    w.inUse = w.wUp = 1;
    start("the way in a Wayland window", 1, 0, "wayland", "wayland");
    w.inUse = 2;
    w.xUp = 1;
    start("the way in an X11 window", 2, 0, "x11", "x11");
    /* the X11 form does not come up: the same start goes on through the
       Wayland form */
    w.xUp = 0;
    start("X11 fails, the way's Wayland", 2, 1, "x11|wayland", "wayland");
    CHECK(strstr(w.log, "the chip is kept, the window has no title bar") != NULL,
          "the frame's line again: %s", w.log);
    /* both fail: the usual order, by what the session has and not by what
       the way's own X server had */
    w.wUp = 0;
    w.sessionX = 0;
    start("both fail, no X server", 2, 1, "x11|wayland|wayland,x11", "wayland");
    w.sessionX = 1;
    start("both fail, an X server", 2, 1, "x11|wayland|x11,wayland", "x11");
    /* the way falls away before SDL's video start */
    w.sessionX = 0;
    start("the bridge program gone, no X server", 0, 0, "wayland,x11", "wayland");
    /* what the starts before had to say stands: X11 ended two in a row */
    w.sessionX = 1;
    snprintf(s_state.displayName, sizeof s_state.displayName, "x11");
    s_state.displayCount = 2;
    start("the bridge program gone, X11 ended two starts", 0, 0, "wayland,x11", "wayland");
    return ico_check_summary("start_order");
}
