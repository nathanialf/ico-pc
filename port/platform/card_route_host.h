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
 *                            connection to SDL (WAYLAND_SOCKET); 1 when
 *                            the video order must be Wayland alone first
 *   card_route_after_video   after it, with the driver that came up (NULL:
 *                            none): the route stands only on Wayland
 *   card_route_renderer_up   once a renderer is up (window_soft.c): the
 *                            line with its name, the kept mark "up"
 *   card_route_words         ", route: OpenGL ES through the game's own
 *                            window bridge on /dev/dri/card0" for the
 *                            summary line; "" off the route
 *   card_route_by_hand       what the Graphics API chosen by hand kept this
 *                            start from (CardRouteHand), for the notice's
 *                            case (window_soft.c, once a renderer is up)
 *   card_route_check_child_main  the check child's whole run (main_host.c)
 */
#ifndef ICO_PLATFORM_CARD_ROUTE_HOST_H
#define ICO_PLATFORM_CARD_ROUTE_HOST_H

#include <stdbool.h>
#include <stddef.h>

const char *card_route_begin(const char *backend, bool (*have)(const char *name));
int card_route_before_video(void);
void card_route_after_video(const char *driver);
void card_route_renderer_up(const char *backend, const char *renderer);
const char *card_route_words(char *buf, size_t n);

/* Asked when the renderer up draws with the processor: what the player's
   Graphics API has to do with it.  By the setting as it is now, the
   renderer up now, and what a start on Automatic would do (the route's kept
   verdicts on ChromeOS's Linux with the render node closed; elsewhere on a
   Linux desktop Automatic passes over an API the processor draws,
   gl_switch_rule.h ico_auto_walk_next). */
typedef enum CardRouteHand {
    CARD_ROUTE_HAND_NO = 0,   /* nothing: Automatic would do no better, or
                                 looked in this run and found no chip */
    CARD_ROUTE_HAND_ALONE,    /* the route not tried, for the choice alone */
    CARD_ROUTE_HAND_OTHER,    /* tried with the API chosen and it did not serve;
                                 Automatic would try the other one too */
    CARD_ROUTE_HAND_SOFT,     /* the processor draws with the API chosen;
                                 Automatic looks for one with the chip */
    CARD_ROUTE_HAND_NOW_AUTO, /* Automatic is set now and the next start on it
                                 has more to look at (the renderer up is an
                                 earlier choice's, or an API failed in use
                                 with the other not yet tried) */
} CardRouteHand;

CardRouteHand card_route_by_hand(void);

int card_route_check_child_main(void);

#endif /* ICO_PLATFORM_CARD_ROUTE_HOST_H */
