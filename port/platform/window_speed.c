/*
 * port/platform/window_speed.c
 *
 * Game speed in the window build (window_speed.h).
 */
#include "window_speed.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../audio/audio_host.h" /* ico_audio_host_skip_vsync */
#include "game_speed.h"
#include "shortcuts.h" /* ico_shortcuts_line_due: the first 8, then every 100th */
#include "speed_group.h"
#include "ui_fps.h" /* the mark */

static SpeedGroup s_speedGroup;
static int s_speedPlay;     /* in play, as the last pump said */
static int s_speedFurther;  /* the step under way, or the last, is a further one */
static int s_speedSaid = 1; /* the speed the log last said */

static int fixed_run(void)
{
    static int s_fixedRun = -1;

    if (s_fixedRun < 0) {
        const char *e = getenv("ICO_FIXED_CLOCK");

        s_fixedRun = e != NULL && strcmp(e, "0") != 0; /* clock.c's reading of the word */
    }
    return s_fixedRun;
}

int window_speed_now(void)
{
    return s_speedPlay && !fixed_run() ? ico_game_speed() : 1;
}

void window_speed_play(int inPlay)
{
    static unsigned long s_speedChanges;

    s_speedPlay = inPlay != 0;
    const int now = window_speed_now();

    if (now == s_speedSaid) {
        return;
    }
    s_speedSaid = now;
    ui_fps_set_speed(now);
    if (!ico_shortcuts_line_due(++s_speedChanges)) {
        return;
    }
    if (now > 1) {
        fprintf(stderr, "speed: %dx in play\n", now);
    } else if (ico_game_speed() > 1) {
        fprintf(stderr, "speed: 1x while not in play (%dx chosen)\n", ico_game_speed());
    } else {
        fprintf(stderr, "speed: 1x\n");
    }
}

bool window_speed_more(uint64_t nowNs, uint64_t dueNs, uint64_t periodNs)
{
    const bool more = speed_group_more(&s_speedGroup, window_speed_now(), nowNs, dueNs, periodNs);

    if (more != (s_speedFurther != 0)) {
        s_speedFurther = more;
        ico_audio_host_skip_vsync(more);
    }
    return more;
}

int window_speed_further(void)
{
    return s_speedFurther;
}

int window_speed_steps(void)
{
    return s_speedGroup.last > 1 ? s_speedGroup.last : 1;
}

uint64_t window_speed_due(uint64_t dueNs, uint64_t periodNs)
{
    return speed_group_due(&s_speedGroup, dueNs, periodNs);
}

bool window_speed_leave(int keep)
{
    return speed_group_leave(&s_speedGroup, keep != 0);
}

void window_speed_shown(void)
{
    speed_group_shown(&s_speedGroup);
}

void window_speed_block(void)
{
    char text[160];

    if (speed_group_block(&s_speedGroup, text, sizeof(text)) != 0) {
        fprintf(stderr, "window: speed %s\n", text);
    }
}
