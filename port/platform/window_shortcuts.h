/*
 * port/platform/window_shortcuts.h
 *
 * What each shortcut press does (port/input/shortcuts.h: Save state, Quick
 * save, Load state, the Save states page, the Achievements page, Fast forward),
 * by where the game is.
 * window_host.c takes the presses once a pump and taps Start when asked; no
 * SDL here, so ctest window_shortcuts drives it over fakes.
 */
#ifndef ICO_PLATFORM_WINDOW_SHORTCUTS_H
#define ICO_PLATFORM_WINDOW_SHORTCUTS_H

#include "mouse_look.h" /* IcoCaptureState */

/* The game's state for the pointer's capture and Escape: a Quick save's own
   short pause is play, so the pointer stays taken through it */
void window_shortcuts_play(IcoCaptureState *c);
/* Once a pump, before the presses: a save in play under way goes on */
void window_shortcuts_tick(void);
/* The presses taken (ico_shortcuts_take's bits and positional bits); inPlay:
   mouse_look.h ico_start_opens_pause.  1 when Start is to be tapped (the
   pause menu first).

   Nothing acts while ui_settings_shortcut_blocked gives a reason (Remap
   controls taking a press, the touch layout editor, the game's Button
   configuration screen), and outside play a face button or a d-pad
   direction keeps its menu meaning.  One save or load at a time: while a
   save in play is under way (settings_states_key.h) or a request waits for
   its poll nothing else acts, and a save or a load of the same pump goes
   alone, the first in the rows' order.  Each dropped press: `shortcut: <name> ignored: <why>`,
   the first 8 then every 100th. */
int window_shortcuts_act(unsigned bits, unsigned positional, int inPlay);

#endif /* ICO_PLATFORM_WINDOW_SHORTCUTS_H */
