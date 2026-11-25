/*
 * port/ui/settings_kb2.h
 *
 * Options > Controls > Remap controls with Keyboard for player 2 on
 * ([input] keyboard_p2, port/input/kb2.c): a Player row first (Ico or
 * Yorda; Left, Right or Cross changes it), and in Yorda's view her rows
 * (port/input/input.h ico_kb2_rows: the left stick's directions, Walk,
 * Cross, Circle, Triangle, Square, R1) with her keys in the Keyboard
 * column and the gamepad's buttons in the Gamepad column (her controller
 * reads Ico's gamepad table), then Reset (her keys only) and Back.  With
 * the switch off the page is Ico's alone, as before.  settings.c's remap
 * page calls these first; they live here so settings.c stays under the
 * repository's 256 KiB file cap.
 */
#ifndef PORT_UI_SETTINGS_KB2_H
#define PORT_UI_SETTINGS_KB2_H

#include "input.h"
#include "settings.h"
#include "ui_list.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A remap capture's target that is one of Yorda's rows (ICO_T_* or
   ICO_KB2_WALK): ui__kb2_assign binds it in her table. */
#define UI__KB2_TARGET(row) (0x100 | (row))

/* ui__kb2_input's answers beside a list proc's result (-1, UI_LIST_PASS):
   not Yorda's (the item is Ico's, *d his index), or leave the page */
enum { UI__KB2_PASS = 1, UI__KB2_LEAVE = 2 };

/* The page's items: icoItems with the switch off; else the Player row and
   Ico's items or Yorda's (ICO_KB2_ROWS, Reset, Back). */
int ui__kb2_count(const IcoBindings *b, int icoItems);
/* Fills item *d when it is the Player row or one of Yorda's view and
   returns 1; else returns 0 with *d made Ico's item index. */
int ui__kb2_fill(const IcoBindings *b, int *d, UiListSlot *out, const UiRemapCapture *cap);
/* A press on item *d (the list's input): the Player row flips the view;
   Yorda's rows start a capture (Cross), clear (Square), Reset clears her
   table; *dirty is set when b changed.  UI__KB2_PASS (Ico's item, *d his
   index), UI__KB2_LEAVE (her Back), or the list's result. */
int ui__kb2_input(IcoBindings *b, int *d, int flags, int ok, UiRemapCapture *cap, int *dirty);
/* The status line's string while Yorda's capture waits or the cursor is on
   the Player row, -1 for the page's own. */
int ui__kb2_status(const IcoBindings *b, int d, const UiRemapCapture *cap);
/* The capture's bind: a UI__KB2_TARGET in Yorda's table (keys only), any
   other target as ico_bindings_assign. */
int ui__kb2_assign(IcoBindings *b, int target, int kind, int code);
/* The view: 1 while Yorda's rows are shown (tests set it). */
int ui__kb2_yorda(void);
void ui__kb2_set_yorda(int on);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_KB2_H */
