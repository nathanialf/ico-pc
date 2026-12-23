/*
 * port/platform/card_bridge.h
 *
 * The bridge process of the game's way to the graphics chip on ChromeOS's
 * Linux (card_route.h): ChromeOS's window bridge program for one client,
 *     <program> --client-fd=<fd> --force-drm-device=<card> \
 *               --enable-linux-dmabuf --stable-scaling
 * started with one end of a socket pair; the other end is the client's
 * Wayland connection (WAYLAND_SOCKET).  The program's own lines go to a
 * file.  It runs with the user's rights and touches no service.
 *
 * Its life: the kernel ends it when the game ends without collecting it
 * (PR_SET_PDEATHSIG); it leaves no socket file (a socket pair has none)
 * and no core file (its core limit is 0: built from ChromeOS's sources it
 * ended with SIGSEGV whenever an SDL client left, with and without the node
 * named: SDL releases its outputs with wl_output.release when its video
 * ends, and the program's wl_output has no handler for a request, so
 * libwayland-server calls through a null table; docs/port/PLATFORM.md);
 * card_bridge_stop collects it however it ended and says how.
 *
 * Linux only; elsewhere card_bridge_start fails with words.  The C library
 * only; tested with fake bridge programs (card_route_test).
 */
#ifndef ICO_PLATFORM_CARD_BRIDGE_H
#define ICO_PLATFORM_CARD_BRIDGE_H

#include <stddef.h>

typedef struct CardBridge {
    long pid;     /* the bridge process (-1 none) */
    int clientFd; /* the client's end of the pair (-1 none, or handed on) */
    long xPid;    /* card_bridge_x.h: the X server's process (0 none known) */
} CardBridge;

/* Starts it: 0 with b filled, -1 with why.  logPath: the file its standard
   output and error go to (truncated; NULL: /dev/null).  The client's end
   is close-on-exec; card_bridge_client_inherit lifts that for a child that
   is to take it. */
int card_bridge_start(const char *program, const char *card, const char *logPath, CardBridge *b,
                      char *why, size_t size);
int card_bridge_client_inherit(const CardBridge *b, int on);
/* The start itself, for this form and card_bridge_x.h's: program with argv,
   this process's environment with set's NAME=value entries (NULL-ended; NULL
   none) in place of its own of those names, keepFd open across the exec;
   b->pid set, or -1 with why.  Linux only. */
int card_bridge_spawn(const char *program, char *const argv[], const char *const *set,
                      const char *logPath, int keepFd, CardBridge *b, char *why, size_t size);
/* Whether process pid runs (one that ended and was not collected yet does
   not); nothing is collected */
int card_bridge_running(long pid);
/* Whether it is still running; when not, it is collected, b->pid is -1 and
   how says how it ended. */
int card_bridge_alive(CardBridge *b, char *how, size_t size);
/* Asks the program for an answer on the client's end before a client is
   given it (SDL's Wayland start reads freed memory when its connection is
   already closed): one wl_display.sync, whose two events (the callback's
   done, the display's delete_id) leave the connection as new, the id free
   again for the client that takes it.  1: answered.  0: it ended instead
   (a program that does not know the options, cannot open the node or
   cannot reach ChromeOS; collected, how says how it ended) or gave no
   answer within limitMs (how says so; it is still to be stopped). */
int card_bridge_ready(CardBridge *b, int limitMs, char *how, size_t size);
/* Closes the client's end when this process still holds it, waits waitMs
   for the program to end by itself (it does when its client leaves), then
   ends it (SIGTERM, after a second SIGKILL) and collects it.  how: "" when
   it ended by itself with status 0, else its end's words ("by SIGSEGV",
   "with status 1", "at the game's SIGTERM", "at the game's SIGKILL"). */
void card_bridge_stop(CardBridge *b, int waitMs, char *how, size_t size);

#endif /* ICO_PLATFORM_CARD_BRIDGE_H */
