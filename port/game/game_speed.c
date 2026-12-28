/*
 * port/game/game_speed.c
 *
 * The Game speed setting and Fast forward's switch (game_speed.h).
 */
#include "game_speed.h"

#include <stdio.h>

#include "config.h"

static int s_gameSpeedNow;  /* 0: not read yet */
static int s_gameSpeedFast; /* 0: not read yet */

int ico_game_speed(void)
{
    if (s_gameSpeedNow == 0) {
        const long long v = ico_config_get_int("gameplay.game_speed", ICO_GAME_SPEED_MIN);

        s_gameSpeedNow =
            v >= ICO_GAME_SPEED_MIN && v <= ICO_GAME_SPEED_MAX ? (int)v : ICO_GAME_SPEED_MIN;
        if (s_gameSpeedNow != v) {
            fprintf(stderr, "speed: [gameplay] game_speed = %lld is not 1 to %d: 1x\n", v,
                    ICO_GAME_SPEED_MAX);
        } else if (s_gameSpeedNow > 1) {
            fprintf(stderr, "speed: %dx from the config\n", s_gameSpeedNow);
        }
    }
    return s_gameSpeedNow;
}

int ico_game_speed_fast(void)
{
    if (s_gameSpeedFast == 0) {
        const int now = ico_game_speed();
        const long long v =
            ico_config_get_int("gameplay.fast_forward_speed",
                               now > ICO_GAME_SPEED_MIN ? now : ICO_GAME_SPEED_FAST_DEFAULT);

        s_gameSpeedFast = v > ICO_GAME_SPEED_MIN && v <= ICO_GAME_SPEED_MAX
                              ? (int)v
                              : ICO_GAME_SPEED_FAST_DEFAULT;
    }
    return s_gameSpeedFast;
}

void ico_game_speed_set(int speed, int by)
{
    const int was = ico_game_speed();
    const int now = speed < ICO_GAME_SPEED_MIN   ? ICO_GAME_SPEED_MIN
                    : speed > ICO_GAME_SPEED_MAX ? ICO_GAME_SPEED_MAX
                                                 : speed;

    if (now == was) {
        return;
    }
    (void)ico_game_speed_fast(); /* read before the change: without a key it is the old speed */
    s_gameSpeedNow = now;
    (void)ico_config_set_int("gameplay.game_speed", now);
    fprintf(stderr, "speed: %dx to %dx (%s)\n", was, now,
            by == ICO_GAME_SPEED_BY_SHORTCUT ? "shortcut" : "menu");
}

void ico_game_speed_settle(void)
{
    const int now = ico_game_speed();
    const int fast = now > ICO_GAME_SPEED_MIN ? now : ico_game_speed_fast();

    s_gameSpeedFast = fast;
    if (ico_config_get_int("gameplay.fast_forward_speed", ICO_GAME_SPEED_FAST_DEFAULT) != fast) {
        (void)ico_config_set_int("gameplay.fast_forward_speed", fast);
    }
}

void ico_game_speed_step(int dir)
{
    const int n = ico_game_speed() + (dir < 0 ? -1 : 1);

    ico_game_speed_set(n > ICO_GAME_SPEED_MAX   ? ICO_GAME_SPEED_MIN
                       : n < ICO_GAME_SPEED_MIN ? ICO_GAME_SPEED_MAX
                                                : n,
                       ICO_GAME_SPEED_BY_MENU);
}

int ico_game_speed_toggle(void)
{
    ico_game_speed_settle(); /* a speed from the file alone, or a row never left */
    ico_game_speed_set(ico_game_speed() > ICO_GAME_SPEED_MIN ? ICO_GAME_SPEED_MIN
                                                             : ico_game_speed_fast(),
                       ICO_GAME_SPEED_BY_SHORTCUT);
    return ico_game_speed();
}

void ico_game_speed_reload(void)
{
    s_gameSpeedNow = s_gameSpeedFast = 0;
}
