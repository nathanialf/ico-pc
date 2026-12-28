/*
 * port/platform/window_speed.h
 *
 * Game speed (port/game/game_speed.h) in the window build: when the chosen
 * speed applies, and the steps of a pace by speed_group.h.
 *
 * It applies only while the player has the controls:
 *   - in play (mouse_look.h ico_start_opens_pause: Ico there, the play
 *     layout, no pause, load, film, scene, credits, photo mode or model
 *     viewer), and not while a Quick save goes through its short pause;
 *   - no script has taken the controls on the play layout, as the queen's
 *     scene does for its spoken lines: the game's enable_game_pause is 0
 *     there, or scpBoyControlReadDisable is set (the 2001 previews set the
 *     second alone), on every disc;
 *   - no game over is on its way (ico_gamestate.h ico_gs_dying): the game
 *     counts ticks beside the death's picture and sound, and most deaths
 *     leave both switches alone;
 *   - no voice plays that a script started in play and that ends by itself
 *     (ico_audio_stream_keyed, voice_bank.h ico_voice_plays_once): the
 *     script goes on by counting ticks beside it.  Only one that began in
 *     play counts, so the end of a scene's line does not hold play back.
 *     After a save state's load a voice counts by where the loaded game
 *     stands, past its pause menu.
 *     Music that loops, Yorda's hint voices, and her calls, which are sound
 *     effects, change nothing.
 * All the rest has pictures timed against sound, or is a menu, and runs at
 * 1x; the chosen speed is back by itself.  Under ICO_FIXED_CLOCK (a repeatable
 * run) it never applies.
 *
 * The sound stays on real time: of a group's steps one in each of its periods
 * hands the audio its vsync, the others none (audio_host.h
 * ico_audio_host_skip_vsync), so the device's queue, its lead bound and the
 * streams' refills see one vsync a period as at 1x.  Music
 * and voices from the disc keep their own speed; what the game starts tick by
 * tick (steps, blows, its sequenced music) comes sooner, at its own pitch.
 *
 * Log: "speed: 2x in play", "speed: 1x while not in play (2x chosen)" and
 * "speed: 1x while voice 36 plays (2x chosen)",
 * the first 8 changes then every 100th, and with the 10 s lines
 * "window: speed 2x: 1198 of 1200 steps made, ...".
 */
#ifndef ICO_PLATFORM_WINDOW_SPEED_H
#define ICO_PLATFORM_WINDOW_SPEED_H

#include <stdbool.h>
#include <stdint.h>

#include "mouse_look.h" /* IcoCaptureState */
#include "speed_group.h"

/* once a pump: the game's state as the window reads it (the rest of the rule
   above is read here), and whether a Quick save is under way */
void window_speed_play(const IcoCaptureState *cs, int busy);
/* the speed the game runs at now, 1 to 4 (the mark on the screen) */
int window_speed_now(void);
/* the first step after a pace begins; waitedNs: rd_thread_read_wait_ns.  nowNs
   less the host's pause still to be handed over, which window_speed_pause adds */
void window_speed_start(uint64_t nowNs, uint64_t waitedNs);
/* after each step, before its pace: true when the next step runs at once.
   pictureNs: what a picture costs this thread (window_present.h
   window_speed_picture_ns); waitedNs as above (speed_group.h) */
bool window_speed_more(uint64_t nowNs, uint64_t dueNs, uint64_t periodNs, uint64_t pictureNs,
                       uint64_t waitedNs);
/* The host's pause ns (a swapchain made again) is handed over before
   window_speed_more: it is no step's time.  True where the deadline has to move
   by it now, a faster group being open or about to begin, so the group does not
   count it as periods; false at 1x, whose pace moves it later */
bool window_speed_pause(uint64_t ns);
/* 1 while the step under way is one more in its period (the pump leaves out
   what runs on real time) */
int window_speed_quiet(void);
/* the steps between the last two paces (1 at 1x) */
int window_speed_steps(void);
/* the periods those steps stand for (1 at 1x), and what one of them took
   itself, without its waits for the pictures' reads */
unsigned window_speed_periods(void);
uint64_t window_speed_step_ns(void);
/* the last pace came after a group of more than one step or period: its frame is
   shown whatever the rules that hold a frame back once say (false at 1x) */
bool window_speed_grouped(void);
/* what that group waited for the pictures' reads */
uint64_t window_speed_wait_ns(void);
/* Frame rate Original's gate (speed_group.h) */
uint64_t window_speed_due(uint64_t dueNs, uint64_t periodNs);
bool window_speed_leave(int keep, bool busy);
void window_speed_shown(void);
/* the 10 s line, when a faster group ran in the block */
void window_speed_block(void);

#endif /* ICO_PLATFORM_WINDOW_SPEED_H */
