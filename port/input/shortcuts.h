/*
 * port/input/shortcuts.h
 *
 * The six shortcuts of Options > Controls > Remap controls (input.h
 * ICO_T_SHORTCUT_FIRST: Save state, Quick save, Load state, Save states
 * page, Achievements page, Fast forward) between the binding step and the window's dispatch:
 * the device layer (input_sdl.c) notes IcoBindings shortcut_down and
 * shortcut_pad_positional after each step of player 1's sources (the
 * keyboard, the mouse and the first controller; player 2's pad never), a
 * press edge is latched here, and the window (window_host.c
 * shortcut_dispatch) takes the latched presses once per pump and acts on
 * them. Plain C, no SDL, so the tests link it.
 */
#ifndef PORT_INPUT_SHORTCUTS_H
#define PORT_INPUT_SHORTCUTS_H

#include <stddef.h>

#include "input.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The press lines and the ignored lines: the first ICO_SHORTCUT_LINES_FIRST
   of each, then every ICO_SHORTCUT_LINES_EVERY-th */
#define ICO_SHORTCUT_LINES_FIRST 8
#define ICO_SHORTCUT_LINES_EVERY 100

/* One snapshot's held bits (bit n: shortcut n): the bits that went down
   since the last snapshot are latched (with their positional bits) until
   ico_shortcuts_take and returned; a held bit gives nothing more. */
unsigned ico_shortcuts_note(unsigned down, unsigned positional);
/* The latched presses, cleared; *positional (may be NULL) gets their
   positional bits. */
unsigned ico_shortcuts_take(unsigned *positional);
/* Presses of shortcut n this run (counted by ico_shortcuts_note). */
unsigned long ico_shortcuts_presses(int n);
/* 1 when a line counted as the count-th is written: the first 8, then every
   100th */
int ico_shortcuts_line_due(unsigned long count);
/* The shortcut's name in the log: "save state" (lower case, the input
   lines) or "Save state" (title, the shortcut: lines); "?" past the six */
const char *ico_shortcut_log_name(int n);
const char *ico_shortcut_title(int n);
/* The shortcuts' sources as one text: "save state F5, quick save F7, load state F9, save
   states page F6, achievements page none, fast forward F8" (keys by name, "mouse <button>",
   "pad <source>", joined by " / " within one shortcut) */
void ico_shortcuts_text(const IcoBindings *b, char *buf, size_t size);
/* The `input: shortcuts: ...` line when the text differs from the last one
   written (the first call writes it): at start and after a remap is saved.
   1 when written. */
int ico_shortcuts_log(const IcoBindings *b);
/* Everything back to the start of a run (tests). */
void ico_shortcuts_reset(void);
/* Why shortcut n's press is dropped, or NULL to act on it: outside play
   (the pause menu, the title, other menus) a face button or a d-pad
   direction (positional 1) keeps its menu meaning.  Save state saves only
   from the pause menu (game/state_rules.c, as F5 always has), so its
   reason says to give it another button; in play it is passed on, and the
   save's own refusal names the pause menu. */
const char *ico_shortcut_menu_reason(int n, int inPlay, int positional);

#ifdef __cplusplus
}
#endif

#endif /* PORT_INPUT_SHORTCUTS_H */
