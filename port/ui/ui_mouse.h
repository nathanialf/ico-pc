/*
 * port/ui/ui_mouse.h
 *
 * The mouse pointer in the menus (INPUT.md): the port's pages
 * and lists, Extras, the title's and the pause menu's rows, the memory card
 * and save screens, any layout the game's layout code runs with a cursor.
 *
 *   - pointing at a row moves the cursor onto it (as the pad's move does,
 *     with its sound);
 *   - a click on a row is Cross on it; on a value's small arrows Left or
 *     Right; on a stepped value Right (Cross does nothing there); a click
 *     off every row does nothing (the device layer keeps the left button
 *     off Cross while a menu is up: port/input/pointer.h);
 *   - the wheel is Up or Down, a notch a move (up to three notches wait);
 *   - a key or pad press hides the pointer until the mouse is used again.
 *
 * Nothing happens while the layout fades, while the layouts' procs have
 * the item select off (the title's memory card check, a list's wrap: the
 * game's own lt_item_select_disable, as the last tick left it,
 * layout_texture.c lt_host_select_disabled) or while the remap screen waits
 * for a press.  Play (layout 54) and its scenes (55) are not menus.  The
 * pointer is the system's; nothing is drawn.
 */
#ifndef PORT_UI_UI_MOUSE_H
#define PORT_UI_UI_MOUSE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Where the 2D layer is: the output's size and the 2D layer's 4:3 box
   (output pixels; RdOverlayCtx's outW and outH, and rd_ui_box_of of its
   box: the whole box at 4:3, the pillar of a wider one), from the
   presentation's top layer (ui_host.c),
   which is laid out on the output with or without the CRT filter.  Until
   the first call the pointer hits nothing. */
void ui_mouse_set_view(int outW, int outH, int boxX, int boxY, int boxW, int boxH);
/* Once a Main tick, after the pad is read and before the layouts run
   (common/src/main.c): takes the pointer's tick (pointer.h) and acts on
   it, adding the click's and the wheel's buttons to pad[0].flags. */
void ui_mouse_tick(void);
/* Whether a menu the pointer works in is up and the pointer is not hidden
   by a key or pad press: the window shows the system pointer then. */
int ui_mouse_menu_active(void);
/* Back to the start: no view, nothing hidden or queued (tests). */
void ui_mouse_reset(void);
/* A box in the layouts' grid (x, y, w, h: x 0..640, y 2..450,
   ui_mouse_geom.h) as fractions of the output (0..1 across and down), the
   inverse of ui_mouse_to_grid over the view: where the window's text input
   puts the system keyboard's field (window_text.c).  0 before a view. */
int ui_mouse_grid_box_unit(const float grid[4], float unit[4]);

#if ICO_DIAG179 || (defined(ICO_RC_TOOLS) && ICO_RC_TOOLS && defined(__ANDROID__))
/* issue 179's test build (port/platform/window_diag179.c) and an rc build's
   remote (port/platform/window_remote.c): the item under
   the cursor of the layout in play (-1 none) into *item, and 1 when the
   layout takes a press now (its fade over, its procs' item select on) */
int ui_mouse_d179_menu(int *item);
#endif

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_UI_MOUSE_H */
