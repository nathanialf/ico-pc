/*
 * port/platform/window_speed.h
 *
 * Game speed (port/game/game_speed.h) in the window build: when the chosen
 * speed applies, and the steps of a pace by speed_group.h.
 *
 * It applies in play only (mouse_look.h ico_start_opens_pause: Ico there, the
 * play layout, no pause, load, film, scene, credits, photo mode or model
 * viewer), and not while a Quick save goes through its short pause.  All the
 * rest has pictures timed against sound, or is a menu, and runs at 1x; the
 * chosen speed is back by itself with play.  Under ICO_FIXED_CLOCK (a
 * repeatable run) it never applies.
 *
 * The sound stays on real time: a group's further steps hand the audio no
 * vsync (audio_host.h ico_audio_host_skip_vsync), so the device's queue, its
 * lead bound and the streams' refills see one vsync a period as at 1x.  Music
 * and voices from the disc keep their own speed; what the game starts tick by
 * tick (steps, blows, its sequenced music) comes sooner, at its own pitch.
 *
 * Log: "speed: 2x in play" and "speed: 1x while not in play (2x chosen)",
 * the first 8 changes then every 100th, and with the 10 s lines
 * "window: speed 2x: 1198 of 1200 steps made, ...".
 */
#ifndef ICO_PLATFORM_WINDOW_SPEED_H
#define ICO_PLATFORM_WINDOW_SPEED_H

#include <stdbool.h>
#include <stdint.h>

/* once a pump: whether the game is in play */
void window_speed_play(int inPlay);
/* the speed the game runs at now, 1 to 4 (the mark on the screen) */
int window_speed_now(void);
/* after each step, before its pace: true when the next step runs at once */
bool window_speed_more(uint64_t nowNs, uint64_t dueNs, uint64_t periodNs);
/* 1 while the step that ran last is a group's further one (the pump leaves
   out what runs on real time) */
int window_speed_further(void);
/* the steps between the last two paces (1 at 1x) */
int window_speed_steps(void);
/* Frame rate Original's gate (speed_group.h) */
uint64_t window_speed_due(uint64_t dueNs, uint64_t periodNs);
bool window_speed_leave(int keep);
void window_speed_shown(void);
/* the 10 s line, when a faster group ran in the block */
void window_speed_block(void);

#endif /* ICO_PLATFORM_WINDOW_SPEED_H */
