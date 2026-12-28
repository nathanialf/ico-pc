/*
 * port/platform/window_speed.c
 *
 * Game speed in the window build (window_speed.h).
 */
#include "window_speed.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../audio/audio_host.h"      /* ico_audio_host_skip_vsync */
#include "../audio/stream_watch.h"    /* the disc streams playing */
#include "../game/voice_bank.h"       /* ico_voice_plays_once */
#include "../include/ico_gamestate.h" /* ico_gs_dying */
#include "game_speed.h"
#include "shortcuts.h" /* ico_shortcuts_line_due: the first 8, then every 100th */
#include "ui_fps.h"    /* the mark */

extern int enable_game_pause;        /* layout_action.c: 0 where Start does not pause */
extern int scpBoyControlReadDisable; /* script.c: a script holds Ico's controls */

static SpeedGroup s_speedGroup;
static int s_speedPlay;     /* the player has the controls, as the last pump said */
static int s_speedVoice;    /* the stream a script started in play, playing; 0 none */
static int s_speedQuiet;    /* the step under way, or the last, is one more in its period */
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

/* the disc stream that began in play, ends by itself and still plays, 0 none.
   held: the pause menu, a Quick save's too, which is no answer yet */
static int voice_in_play(int inPlay, int held)
{
    /* a slot's stream, by its open (stream_watch.h) */
    static unsigned int s_voiceOpen[ICO_AUDIO_STREAM_SLOTS];
    /* and whether it began in play; -1 not known yet */
    static int s_voiceCounts[ICO_AUDIO_STREAM_SLOTS];
    int voice = 0;

    for (int slot = 0; slot < ICO_AUDIO_STREAM_SLOTS; slot++) {
        int no = 0;
        const unsigned int open = ico_audio_stream_keyed(slot, &no);

        if (open != s_voiceOpen[slot]) {
            s_voiceOpen[slot] = open;
            s_voiceCounts[slot] = -1;
        }
        if (s_voiceCounts[slot] < 0 && !held) {
            s_voiceCounts[slot] = inPlay;
        }
        if (open != 0 && s_voiceCounts[slot] > 0 && ico_voice_plays_once(no)) {
            voice = no;
        }
    }
    return voice;
}

int window_speed_now(void)
{
    return s_speedPlay && s_speedVoice == 0 && !fixed_run() ? ico_game_speed() : 1;
}

void window_speed_play(const IcoCaptureState *cs, int busy)
{
    static unsigned long s_speedChanges;

    s_speedPlay = ico_start_opens_pause(cs) && !busy && enable_game_pause != 0 &&
                  scpBoyControlReadDisable == 0 && !ico_gs_dying();
    s_speedVoice = voice_in_play(s_speedPlay, busy || cs->paused ||
                                                  cs->layout == ico_region_cur()->layout_pause);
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
    } else if (ico_game_speed() > 1 && s_speedPlay && s_speedVoice != 0) {
        fprintf(stderr, "speed: 1x while voice %d plays (%dx chosen)\n", s_speedVoice,
                ico_game_speed());
    } else if (ico_game_speed() > 1) {
        fprintf(stderr, "speed: 1x while not in play (%dx chosen)\n", ico_game_speed());
    } else {
        fprintf(stderr, "speed: 1x\n");
    }
}

void window_speed_start(uint64_t nowNs, uint64_t waitedNs)
{
    speed_group_start(&s_speedGroup, nowNs, waitedNs);
}

bool window_speed_more(uint64_t nowNs, uint64_t dueNs, uint64_t periodNs, uint64_t pictureNs,
                       uint64_t waitedNs)
{
    const bool more = speed_group_more(&s_speedGroup, window_speed_now(), nowNs, dueNs, periodNs,
                                       pictureNs, waitedNs);

    if (s_speedGroup.quiet != (s_speedQuiet != 0)) {
        s_speedQuiet = s_speedGroup.quiet;
        ico_audio_host_skip_vsync(s_speedQuiet);
    }
    return more;
}

bool window_speed_pause(uint64_t ns)
{
    speed_group_pause(&s_speedGroup, ns);
    return s_speedGroup.factor != 0 || window_speed_now() > 1;
}

bool window_speed_grouped(void)
{
    return window_speed_steps() > 1 || window_speed_periods() > 1u;
}

int window_speed_quiet(void)
{
    return s_speedQuiet;
}

int window_speed_steps(void)
{
    return s_speedGroup.last > 1 ? s_speedGroup.last : 1;
}

unsigned window_speed_periods(void)
{
    return s_speedGroup.periods > 1u ? s_speedGroup.periods : 1u;
}

uint64_t window_speed_step_ns(void)
{
    return speed_group_step_ns(&s_speedGroup);
}

uint64_t window_speed_wait_ns(void)
{
    return s_speedGroup.waitNs;
}

uint64_t window_speed_due(uint64_t dueNs, uint64_t periodNs)
{
    return speed_group_due(&s_speedGroup, dueNs, periodNs);
}

bool window_speed_leave(int keep, bool busy)
{
    return speed_group_leave(&s_speedGroup, keep != 0, busy && window_speed_now() > 1);
}

void window_speed_shown(void)
{
    speed_group_shown(&s_speedGroup);
}

void window_speed_block(void)
{
    char text[224];

    if (speed_group_block(&s_speedGroup, text, sizeof(text)) != 0) {
        fprintf(stderr, "window: speed %s\n", text);
    }
}
