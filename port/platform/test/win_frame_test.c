/* win_frame_test.c: who draws the frame of the game's window (win_frame.h,
 * issue 243), over made-up sessions.
 *
 * A Wayland server of the test's own takes one connection on a socket in
 * argv[1], answers wl_display.get_registry with a list of globals and
 * wl_display.sync with its done, in pieces of a size that splits messages:
 * the reporter's session (what ChromeOS's sommelier hands a client), a
 * desktop with xdg-decoration, one that stops before its list's end, one
 * that says nothing, one that closes.  Then the decision and the log's line
 * for each.  No display. */
#include "../win_frame.h"

#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

static int s_failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %d: ", __LINE__);                                                         \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_failures++;                                                                          \
        }                                                                                          \
    } while (0)

/* what sommelier's sl_registry_handler makes for a Wayland client */
static const char *const kSommelier[] = {"wl_compositor",
                                         "wl_subcompositor",
                                         "wl_shm",
                                         "wl_shell",
                                         "wl_output",
                                         "wl_seat",
                                         "zwp_relative_pointer_manager_v1",
                                         "zwp_pointer_constraints_v1",
                                         "wl_data_device_manager",
                                         "xdg_wm_base",
                                         "gtk_shell1",
                                         "wp_viewporter",
                                         "wl_drm",
                                         "zwp_linux_dmabuf_v1",
                                         "zwp_text_input_manager_v1",
                                         NULL};
static const char *const kDesktop[] = {
    "wl_compositor", "wl_shm", "xdg_wm_base", "zxdg_decoration_manager_v1", "wl_seat", NULL};
/* near misses of the name */
static const char *const kNear[] = {"wl_compositor", "zxdg_decoration_manager_v2",
                                    "zxdg_decoration_manager_v1x", "org_kde_kwin_server_decoration",
                                    NULL};

enum { WHOLE, CUT, SILENT, CLOSES };

static size_t put(unsigned char *at, uint32_t object, uint32_t op, const void *body, size_t n)
{
    const uint32_t head[2] = {object, (uint32_t)((n + 8) << 16) | op};
    memcpy(at, head, 8);
    memcpy(at + 8, body, n);
    return n + 8;
}

/* the server: a child of its own, one connection */
static pid_t serve(const char *path, const char *const *globals, int how)
{
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
    (void)unlink(path);
    const int l = socket(AF_UNIX, SOCK_STREAM, 0);
    if (l < 0 || bind(l, (struct sockaddr *)&a, sizeof a) != 0 || listen(l, 1) != 0) {
        CHECK(0, "the test's own server");
        return -1;
    }
    const pid_t pid = fork();
    if (pid == 0) {
        unsigned char ask[64], out[4096];
        size_t n = 0;
        const int c = accept(l, NULL, NULL);
        if (c < 0 || recv(c, ask, sizeof ask, 0) != 24) {
            _exit(1);
        }
        if (how == CLOSES) {
            _exit(0);
        }
        if (how == SILENT) {
            (void)pause();
        }
        for (uint32_t i = 0; globals[i] != NULL; i++) {
            unsigned char body[128];
            const uint32_t len = (uint32_t)strlen(globals[i]) + 1, version = 1, name = i + 1;
            const size_t pad = (len + 3u) & ~3u;
            memset(body, 0, sizeof body);
            memcpy(body, &name, 4);
            memcpy(body + 4, &len, 4);
            memcpy(body + 8, globals[i], len);
            memcpy(body + 8 + pad, &version, 4);
            n += put(out + n, 2, 0, body, 12 + pad);
        }
        if (how == WHOLE) {
            const uint32_t serial = 7;
            n += put(out + n, 3, 0, &serial, 4);
        }
        for (size_t at = 0; at < n; at += 13) {
            (void)send(c, out + at, n - at < 13 ? n - at : 13, MSG_NOSIGNAL);
        }
        if (how == CUT) {
            _exit(0); /* gone before its list's end */
        }
        (void)pause(); /* a compositor stays */
        _exit(0);
    }
    close(l);
    return pid;
}

static WinFrameFacts session(const char *path, const char *const *globals, int how, int cros)
{
    WinFrameFacts f;
    memset(&f, 0, sizeof f);
    f.cros = cros;
    const pid_t pid = serve(path, globals, how);
    win_frame_read_globals(path, how == SILENT ? 300 : 20000, &f);
    if (pid > 0) {
        (void)kill(pid, SIGKILL);
        (void)waitpid(pid, NULL, 0);
    }
    (void)unlink(path);
    return f;
}

static const char *line(const WinFrameFacts *f)
{
    static char l[700];
    (void)win_frame_line(f, win_frame_x11_first(f), l, sizeof l);
    return l;
}

#define SAYS(f, part)                                                                              \
    CHECK(strstr(line(f), (part)) != NULL, "\"%s\" is not in: %s", (part), line(f))

int main(int argc, char **argv)
{
    char path[108];
    snprintf(path, sizeof path, "%.90s/wf%ld", argc > 1 ? argv[1] : ".", (long)getpid());
    if (strlen(path) > 100) { /* a unix socket's name is short */
        CHECK(chdir(argv[1]) == 0, "chdir");
        snprintf(path, sizeof path, "wf%ld", (long)getpid());
    }

    /* the reporter's: sommelier's list, no libdecor, the X server there */
    WinFrameFacts f = session(path, kSommelier, WHOLE, 1);
    CHECK(f.wayland == WB_SOCK_ANSWERS && f.whole && f.globals == 15 && !f.decoration,
          "sommelier's list: %d, whole %d, %d globals, decoration %d", (int)f.wayland, f.whole,
          f.globals, f.decoration);
    CHECK(win_frame_x11_first(&f) == -1, "the X display must be asked");
    f.x = WB_SOCK_ANSWERS;
    CHECK(win_frame_x11_first(&f) == 1, "X11 first for the title bar");
    SAYS(&f, "xdg-decoration not among them");
    SAYS(&f, "libdecor is not on this system");
    SAYS(&f, "X11 first");
    for (int x = WB_SOCK_MISSING; x < WB_SOCK_ANSWERS; x++) {
        f.x = (WbSock)x;
        CHECK(win_frame_x11_first(&f) == 0, "an X display that %s is not asked first",
              win_bridge_sock_words(f.x));
    }
    SAYS(&f, "the X display does not answer");
    f.x = WB_SOCK_ANSWERS;
    /* the graphics device opens the usual way: the chip is on Wayland there */
    f.nodeOpens = 1;
    CHECK(win_frame_x11_first(&f) == 0, "an openable node keeps Wayland");
    SAYS(&f, "the chip is kept, the window has no title bar");
    f.nodeOpens = 0;
    /* on the way to the chip the chip is kept, and the line says what that costs */
    f.chipRoute = 1;
    CHECK(win_frame_x11_first(&f) == 0, "the way to the chip is Wayland's");
    SAYS(&f, "the chip is kept, the window has no title bar");
    f.chipRoute = 2;
    f.x = WB_SOCK_MISSING; /* the session's own X server has no part in it */
    CHECK(win_frame_x11_first(&f) == 1, "the way to the chip in an X11 window");
    SAYS(&f, "is an X11 one: the system draws it");
    f.x = WB_SOCK_ANSWERS;
    f.chipRoute = 0;
    CHECK(win_frame_x11_first(&f) == 1, "the way fell away: X11 first");
    f.asked = 1;
    CHECK(win_frame_x11_first(&f) == 0, "a driver asked for by name stays");
    SAYS(&f, "asked for by name");
    f.asked = 0;
    f.libdecor = WIN_FRAME_LIBDECOR_NO_PLUGIN;
    CHECK(win_frame_x11_first(&f) == 1, "libdecor without a plugin draws nothing");
    f.libdecor = WIN_FRAME_LIBDECOR_DRAWS;
    CHECK(win_frame_x11_first(&f) == 0, "libdecor draws it");
    SAYS(&f, "libdecor draws it on Wayland");
    /* the same session off ChromeOS: the order there is X11 first already */
    f.libdecor = WIN_FRAME_LIBDECOR_NONE;
    f.cros = 0;
    CHECK(win_frame_x11_first(&f) == 0, "off ChromeOS nothing changes");

    /* a bridge that offers xdg-decoration one day: Wayland stays */
    f = session(path, kDesktop, WHOLE, 1);
    CHECK(f.whole && f.globals == 5 && f.decoration, "xdg-decoration found");
    CHECK(win_frame_x11_first(&f) == 0, "Wayland stays");
    SAYS(&f, "the system draws it on Wayland");
    f = session(path, kNear, WHOLE, 1);
    CHECK(f.whole && f.globals == 4 && !f.decoration, "a name like it is not it");

    /* a list that was not read to its end names no lack */
    f = session(path, kSommelier, CUT, 1);
    CHECK(f.wayland == WB_SOCK_ANSWERS && !f.whole && f.globals == 15, "cut: %d globals",
          f.globals);
    CHECK(win_frame_x11_first(&f) == 0, "nothing decided on half a list");
    SAYS(&f, "not read to the end");
    f = session(path, kSommelier, SILENT, 1);
    CHECK(f.wayland == WB_SOCK_SILENT && win_frame_x11_first(&f) == 0, "silent");
    f = session(path, kSommelier, CLOSES, 1);
    CHECK(f.wayland == WB_SOCK_ENDS && win_frame_x11_first(&f) == 0, "closes");
    win_frame_read_globals(path, 300, &f);
    CHECK(f.wayland == WB_SOCK_MISSING, "no socket");

    CHECK(win_frame_libdecor("libdecor-not-there.so.0") == WIN_FRAME_LIBDECOR_NONE, "no library");
    CHECK(win_frame_libdecor("libc.so.6") == WIN_FRAME_LIBDECOR_NO_PLUGIN,
          "a library with no plugins beside it");
    if (s_failures == 0) {
        printf("win_frame_test: ok\n");
    }
    return s_failures != 0;
}
