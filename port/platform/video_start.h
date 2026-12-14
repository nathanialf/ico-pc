/* video_start.h: starting SDL's video system (issue 244).
 *
 * SDL takes a video driver by name from the SDL_VIDEO_DRIVER hint, which
 * the environment sets (SDL_VIDEO_DRIVER, or SDL 2's SDL_VIDEODRIVER, which
 * many Wayland desktops export as "wayland").  When a name is asked for and
 * no driver of that name starts, SDL's video init fails with "<name> not
 * available" and tries nothing else (SDL_video.c SDL_VideoInit), so the game
 * opened no window on a desktop whose environment asked for a driver the
 * library did not hold or could not start.
 *
 * ico_video_start is the one place the window build starts SDL's video (the
 * game's window, the disc picker's dialog and the data progress window):
 *   1. with what was asked for by name, as asked; with nothing asked, on
 *      Linux x86-64 in this build's order "x11,wayland" (X11, which on a
 *      Wayland desktop is XWayland, then Wayland when X11 cannot open a
 *      display), elsewhere SDL's own choice;
 *   2. when that fails and a name was in force (the player's or this
 *      build's order), once more with SDL's own choice: the request is
 *      dropped for the process (the hint reset, both variables unset), and
 *      the log names what was asked, its error and the driver that opened.
 * When both fail, ico_video_start_failure holds the sentence the failed
 * start's box shows (start_box.h ico_start_box_display_text).
 * docs/port/BACKENDS.md, "The video driver". */
#ifndef PORT_PLATFORM_VIDEO_START_H
#define PORT_PLATFORM_VIDEO_START_H

#include <stdbool.h>
#include <stddef.h>

/* Starts SDL's video (SDL_InitSubSystem(SDL_INIT_VIDEO)) as above; who
 * starts the log lines ("window", "ico_pc").  true: video is up (one
 * SDL_QuitSubSystem(SDL_INIT_VIDEO) or SDL_Quit ends it, as after
 * SDL_InitSubSystem).  false: SDL_GetError is the last try's error. */
bool ico_video_start(const char *who);

/* The same with the orders given: first is the order used when nothing was
 * asked for by name (NULL or "": SDL's own choice), second the one the
 * retry uses (NULL: SDL's own choice).  ico_video_start passes this build's
 * order and NULL; the tests name SDL's dummy and offscreen drivers, which
 * SDL never chooses by itself. */
bool ico_video_start_orders(const char *who, const char *first, const char *second);

/* This build's order for a start with nothing asked for: "x11,wayland" on
 * Linux x86-64, NULL (SDL's own choice) everywhere else. */
const char *ico_video_start_default_order(void);

/* "" after a start that opened a display (or before any); after one that
 * opened none, the sentence for the box and the report: "No display could
 * be opened (asked for: wayland: wayland not available; then tried: x11,
 * wayland: No available video device)". */
const char *ico_video_start_failure(void);

/* That sentence (pure; NUL-terminated, cut at cap; returns its length):
 * asked and askedErr the named request and its error (asked NULL or "":
 * nothing was asked for by name, and the sentence is "No display could be
 * opened (tried: <tried>: <triedErr>)", or "(<triedErr>)" without tried),
 * tried and triedErr the last try's drivers and its error. */
size_t ico_video_start_failure_text(char *out, size_t cap, const char *asked, const char *askedErr,
                                    const char *tried, const char *triedErr);

#endif /* PORT_PLATFORM_VIDEO_START_H */
