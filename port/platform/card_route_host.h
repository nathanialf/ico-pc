/*
 * port/platform/card_route_host.h
 *
 * The game's side of its way to the graphics chip on ChromeOS's Linux
 * (card_route.h): the facts read, the check children run, the bridge
 * process started for SDL's connection, the lines logged, the verdict kept.
 * Linux desktop window builds; elsewhere every call does nothing.
 *
 *   card_route_begin         before the Graphics API is settled
 *                            (start_guard_host.c start_guard_window_begin):
 *                            plans, takes the kept verdict or runs the
 *                            checks; returns the API to start with (the
 *                            route's when the setting is Automatic and the
 *                            route is in use, else backend as given)
 *   card_route_before_video  right before SDL's video start: with the route
 *                            in use, starts the bridge and names its
 *                            connection to SDL (WAYLAND_SOCKET, or DISPLAY
 *                            for its X server); 1 when the video order must
 *                            be Wayland alone first, 2 when X11
 *   card_route_after_video   after it, with the driver that came up (NULL:
 *                            none): the route stands only on Wayland
 *   card_route_renderer_up   once a renderer is up (window_soft.c): the
 *                            line with its name
 *   card_route_start_over    the renderer on the route's API is up with its
 *                            checks and set done, at the start or after a
 *                            switch to it: the kept mark "up"
 *   card_route_pipeline_made a pipeline finished: how far this start got
 *   card_route_start_lost    this start lost the device or hung the driver
 *                            (the watchdog's thread too).  A start that ends
 *                            before it is over counts against the route when
 *                            it was lost or got no further than the ones
 *                            before (card_route_kept_counts); two that count
 *                            in a row and the route is left alone
 *   card_route_words         ", route: OpenGL ES through the game's own
 *                            window bridge on /dev/dri/card0" for the
 *                            summary line; "" off the route
 *   card_route_by_hand       the step the player has while the processor
 *                            draws (CardRouteHand), for the notice's case
 *                            (window_soft.c, once a renderer is up)
 *   card_route_check_child_main  the check child's whole run (main_host.c)
 */
#ifndef ICO_PLATFORM_CARD_ROUTE_HOST_H
#define ICO_PLATFORM_CARD_ROUTE_HOST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

const char *card_route_begin(const char *backend, bool (*have)(const char *name));
/* 1 when this start's window goes on the route, as far as is known before
   SDL's video start; 2 when it does as an X11 one (card_bridge_x.h) */
int card_route_in_use(void);
int card_route_before_video(void);
/* 1: SDL did not come up on the route's X11 form and the Wayland form's
   bridge is up in its place: SDL's video ended if it is up on another
   driver, then card_route_before_video and the start once more */
int card_route_after_video(const char *driver);
/* window_x_lost.h: the words for the log's line, and the X11 form left alone
   from the next start on */
void card_route_x11_ended(char *out, size_t size);
void card_route_renderer_up(const char *backend, const char *renderer);
void card_route_start_over(void);
/* every step: what the bridge program wrote since the last look, with the
   time (now, the heartbeat's seconds) and the replay finished last
   (card_bridge_echo.h; a look at the file's size every 0.1 s); nothing off
   the route */
void card_route_poll(double now, uint32_t replay);
/* the 10 s block: how many of its lines were counted instead of written */
void card_route_block(void);
void card_route_start_lost(void);
void card_route_pipeline_made(void);
const char *card_route_words(char *buf, size_t n);

/* Asked when the renderer up draws with the processor: the step the player
   has, by the setting as it is now, the renderer up now and what is known
   of the ways to the chip: this start's, and on ChromeOS's Linux with the
   render node closed the kept file's (elsewhere nothing is kept between
   runs).  Neither step is a promise. */
typedef enum CardRouteHand {
    CARD_ROUTE_HAND_NO = 0, /* no step known: Automatic has nothing (more) to
                               look at */
    CARD_ROUTE_HAND_AUTO,   /* a Graphics API is set by hand; Automatic would
                               look for the chip at a start */
    CARD_ROUTE_HAND_NEXT,   /* the next start, with the setting as it is now,
                               may use the chip: it takes a setting that is
                               not up yet, or looks where this one could not */
    /* the same two where this start looked for no way to the chip because
       the Graphics API it began with, Vulkan, has none on ChromeOS's Linux
       with the render node closed (issue 243): the words then say so */
    CARD_ROUTE_HAND_AUTO_UNTRIED, /* and Vulkan is still the setting */
    CARD_ROUTE_HAND_NEXT_UNTRIED, /* and the setting now is one a start looks
                                     with: OpenGL, OpenGL ES or Automatic, in
                                     use by now or not */
} CardRouteHand;

CardRouteHand card_route_by_hand(void);

/* 1 on ChromeOS's Linux while a graphics chip draws, by whichever way (the
   Graphics API row's note says it there: whether the chip was reached is
   the question every start on such a system answers) */
int card_route_chip_draws(void);

int card_route_check_child_main(void);

#endif /* ICO_PLATFORM_CARD_ROUTE_HOST_H */
