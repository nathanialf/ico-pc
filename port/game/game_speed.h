/*
 * port/game/game_speed.h
 *
 * Options > Gameplay > Game speed (issue 274): how many times faster than
 * the disc's own rate the game runs, 1 to 4, and the Fast forward shortcut's
 * switch between 1 and the speed chosen last.  A speed the row only passes
 * on its way (2x to 1x by 3x and 4x) is in force while it shows and is no
 * choice: the choice is taken when the row, the page or the program is left
 * (ico_game_speed_settle).
 *
 *   [gameplay] game_speed          1  the speed in force
 *   [gameplay] fast_forward_speed  2  what Fast forward turns on: the last
 *                                     speed above 1 the row was left at
 *
 * A setting of the program and no part of the game: a game tick is the same
 * tick at every speed (no game code asks), so neither key is in a save state
 * or a pad recording (port/platform/sim_keys.c lists what is).  When it
 * applies is the window's rule (port/platform/window_speed.h: in play only),
 * how, port/platform/speed_group.h's.
 *
 * Log: "speed: 1x to 2x (menu)" or "(shortcut)" at each change.
 */
#ifndef PORT_GAME_GAME_SPEED_H
#define PORT_GAME_GAME_SPEED_H

#ifdef __cplusplus
extern "C" {
#endif

#define ICO_GAME_SPEED_MIN 1
#define ICO_GAME_SPEED_MAX 4
/* Fast forward's speed until the row was left above 1 */
#define ICO_GAME_SPEED_FAST_DEFAULT 2

enum { ICO_GAME_SPEED_BY_MENU = 0, ICO_GAME_SPEED_BY_SHORTCUT = 1 };

/* the speed in force, 1 to 4 (a value outside, or none: 1) */
int ico_game_speed(void);
/* what Fast forward turns on, 2 to 4 */
int ico_game_speed_fast(void);
/* sets it, in the config's copy in memory too (written with the next save or
   at the end of the run), and logs the change with who made it.  A value
   outside 1 to 4 is the nearest one. */
void ico_game_speed_set(int speed, int by);
/* the row is left (settings_step.c ui__video_row, ui_settings_save), or Fast
   forward pressed: a speed in force above 1 is the one Fast forward turns on */
void ico_game_speed_settle(void);
/* the row's step: dir above 0 one faster, below 0 one slower, around */
void ico_game_speed_step(int dir);
/* Fast forward pressed: above 1 to 1, else to ico_game_speed_fast; the new speed */
int ico_game_speed_toggle(void);
/* both keys read again (ico_opt_reload) */
void ico_game_speed_reload(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_GAME_GAME_SPEED_H */
