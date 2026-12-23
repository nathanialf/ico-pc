/*
 * port/platform/win_frame.c: see win_frame.h.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "win_frame.h"

#include <stdio.h>
#include <string.h>

int win_frame_on_wayland(const WinFrameFacts *f)
{
    return f->wayland != WB_SOCK_ANSWERS || !f->whole || f->decoration ||
           f->libdecor == WIN_FRAME_LIBDECOR_DRAWS;
}

int win_frame_x11_first(const WinFrameFacts *f)
{
    if (f->chipRoute == 2) {
        return 1;
    }
    if (!f->cros || f->asked || f->chipRoute || f->nodeOpens || win_frame_on_wayland(f)) {
        return 0;
    }
    if (f->x == WB_SOCK_NOT_SET) {
        return -1;
    }
    return f->x == WB_SOCK_ANSWERS;
}

size_t win_frame_line(const WinFrameFacts *f, int x11First, char *out, size_t size)
{
    char list[160];
    const char *lib = f->libdecor == WIN_FRAME_LIBDECOR_DRAWS ? "libdecor loads, with a plugin"
                      : f->libdecor == WIN_FRAME_LIBDECOR_NO_PLUGIN
                          ? "libdecor loads and has no plugin (it draws none)"
                          : "libdecor is not on this system";
    const char *end;
    int n;

    if (f->wayland == WB_SOCK_ANSWERS) {
        snprintf(list, sizeof list, "the Wayland session names %d globals%s, xdg-decoration %s",
                 f->globals, f->whole ? "" : " (its list was not read to the end)",
                 f->decoration ? "among them"
                 : f->whole    ? "not among them"
                               : "not seen");
    } else {
        snprintf(list, sizeof list, "the session's Wayland socket %s",
                 win_bridge_sock_words(f->wayland));
    }
    if (f->chipRoute == 2) {
        end = "the window on the way to the graphics chip is an X11 one: the system draws it";
    } else if (f->asked) {
        end = "the video driver is asked for by name: left as it is";
    } else if (x11First > 0) {
        end = "Wayland would give the window no title bar, on X11 the system draws it: X11 first";
    } else if (win_frame_on_wayland(f)) {
        end = f->wayland != WB_SOCK_ANSWERS ? "no change to the order"
              : f->decoration               ? "the system draws it on Wayland"
              : f->libdecor == WIN_FRAME_LIBDECOR_DRAWS
                  ? "libdecor draws it on Wayland"
                  : "not known for Wayland: no change to the order";
    } else if (f->chipRoute) {
        end = "none for a window on the way to the graphics chip, which is a Wayland "
              "connection: the chip is kept, the window has no title bar";
    } else if (f->cros && f->nodeOpens) {
        end = "none on Wayland, which the graphics chip is reached through here: the chip is kept, "
              "the window has no title bar";
    } else if (f->cros) {
        end = "none on Wayland, and the X display does not answer: the window has no title bar";
    } else {
        end = "none for a Wayland window; on X11 the system draws it";
    }
    n = snprintf(out, size, "window: frame: %s; %s; %s", list, lib, end);
    return n < 0 ? 0 : (size_t)n < size ? (size_t)n : size - 1;
}

#if defined(__linux__) && !defined(__ANDROID__)

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

static double now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1e6;
}

/* the whole messages in buf (len bytes) taken into f; the bytes used.  A
   message is its object, then its size in the high and its opcode in the low
   16 bits, in the machine's byte order */
static size_t take(const unsigned char *buf, size_t len, WinFrameFacts *f)
{
    size_t at = 0;
    while (len - at >= 8 && !f->whole) {
        uint32_t w[4];
        memcpy(w, buf + at, 8);
        const size_t size = w[1] >> 16;
        const uint32_t op = w[1] & 0xffffu;
        if (size < 8 || (size & 3u) != 0) {
            return len; /* not Wayland: nothing more is read of it */
        }
        if (len - at < size) {
            break;
        }
        if (w[0] == 2u && op == 0 &&
            size >= 20) { /* wl_registry.global: name, interface, version */
            static const char kDecoration[] = "zxdg_decoration_manager_v1";
            uint32_t slen;
            memcpy(&slen, buf + at + 12, 4); /* with its NUL */
            f->globals++;
            if (slen == sizeof kDecoration && slen <= size - 16 &&
                memcmp(buf + at + 16, kDecoration, slen) == 0) {
                f->decoration = 1;
            }
        } else if (w[0] == 3u && op == 0) { /* wl_callback.done: every global was named */
            f->whole = 1;
        }
        at += size;
    }
    return at;
}

void win_frame_read_globals(const char *path, int limitMs, WinFrameFacts *f)
{
    /* wl_display.get_registry making object 2, then .sync making object 3
       (win_bridge.c win_bridge_probe_wayland) */
    const uint32_t ask[6] = {1u, (12u << 16) | 1u, 2u, 1u, (12u << 16) | 0u, 3u};
    unsigned char buf[8192];
    size_t have = 0;
    struct sockaddr_un a;
    struct stat st;
    const double t0 = now_ms();
    const size_t len = path != NULL ? strlen(path) : 0;

    f->globals = f->decoration = f->whole = 0;
    f->wayland = WB_SOCK_MISSING;
    if (len == 0 || len >= sizeof a.sun_path || stat(path, &st) != 0 || !S_ISSOCK(st.st_mode)) {
        return;
    }
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    memcpy(a.sun_path, path, len);
    f->wayland = WB_SOCK_REFUSES;
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) {
        return;
    }
    if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0) {
        f->wayland = errno == EAGAIN ? WB_SOCK_SILENT : WB_SOCK_REFUSES;
        close(fd);
        return;
    }
    f->wayland = WB_SOCK_SILENT;
    if (send(fd, ask, sizeof ask, MSG_NOSIGNAL) != (ssize_t)sizeof ask) {
        f->wayland = WB_SOCK_ENDS;
        close(fd);
        return;
    }
    while (!f->whole && have < sizeof buf) {
        struct pollfd p = {fd, POLLIN, 0};
        const int left = limitMs - (int)(now_ms() - t0);
        if (left <= 0) {
            break;
        }
        const int n = poll(&p, 1, left);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            break;
        }
        const ssize_t got = recv(fd, buf + have, sizeof buf - have, 0);
        if (got < 0 && (errno == EINTR || errno == EAGAIN)) {
            continue;
        }
        if (got <= 0) {
            f->wayland = f->wayland == WB_SOCK_ANSWERS ? WB_SOCK_ANSWERS : WB_SOCK_ENDS;
            break;
        }
        have += (size_t)got;
        if (have >= 8) {
            f->wayland = WB_SOCK_ANSWERS;
        }
        const size_t used = take(buf, have, f);
        have -= used;
        memmove(buf, buf + used, have);
    }
    close(fd);
}

WinFrameLibdecor win_frame_libdecor(const char *name)
{
    char dir[PATH_MAX];
    int plugin = 0;
    Dl_info at;
    void *h = dlopen(name != NULL ? name : "libdecor-0.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (h == NULL) {
        return WIN_FRAME_LIBDECOR_NONE;
    }
    void *sym = dlsym(h, "libdecor_new");
    dir[0] = '\0';
    if (sym != NULL && dladdr(sym, &at) != 0 && at.dli_fname != NULL &&
        realpath(at.dli_fname, dir) != NULL) {
        /* its plugins: libdecor/plugins-<API version> beside the library
           (libdecor's meson.build: libdir / libdecor / plugins-1) */
        char *slash = strrchr(dir, '/');
        static const char kPlugins[] = "/libdecor/plugins-1";
        const size_t head = slash != NULL ? (size_t)(slash - dir) : sizeof dir;
        if (head + sizeof kPlugins <= sizeof dir) {
            memcpy(dir + head, kPlugins, sizeof kPlugins);
            DIR *d = opendir(dir);
            struct dirent *e;
            while (d != NULL && !plugin && (e = readdir(d)) != NULL) {
                const size_t n = strlen(e->d_name);
                plugin = n > 3 && strcmp(e->d_name + n - 3, ".so") == 0;
            }
            if (d != NULL) {
                closedir(d);
            }
        }
    }
    dlclose(h);
    return plugin ? WIN_FRAME_LIBDECOR_DRAWS : WIN_FRAME_LIBDECOR_NO_PLUGIN;
}

#else /* not a Linux desktop */

void win_frame_read_globals(const char *path, int limitMs, WinFrameFacts *f)
{
    (void)path;
    (void)limitMs;
    f->wayland = WB_SOCK_NOT_SET;
    f->globals = f->decoration = f->whole = 0;
}

WinFrameLibdecor win_frame_libdecor(const char *name)
{
    (void)name;
    return WIN_FRAME_LIBDECOR_NONE;
}

#endif
