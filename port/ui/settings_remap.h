/*
 * port/ui/settings_remap.h
 *
 * Remap controls' capture (settings.h ui_remap_capture_start / _step, here)
 * and the texts of its rows, for settings.c's list (settings_remap.c).
 */
#ifndef PORT_UI_SETTINGS_REMAP_H
#define PORT_UI_SETTINGS_REMAP_H

#include <stddef.h>

#include "input.h"
#include "settings.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Target t's name on the remap page ("Cross", "L2", "Left stick Up"). */
void ui__remap_target_name(int t, char *buf, unsigned size);
/* One column of the remap page: the keyboard's keys and mouse buttons
   (gamepad 0), or the gamepad's sources (gamepad 1), of target t; "-" for
   none. */
void ui__remap_sources_text(const IcoBindings *b, int t, int gamepad, char *buf, size_t size);
/* A gamepad source's name in the port's text (ICO_GP_*: "South", "L2",
   "Extra 3", "L2 (full)"); the plain triggers "L2 (half)" / "R2 (half)"
   while b's trigger_stages is on (b NULL: as off).  The remap page and
   Yorda's rows (settings_kb2.c) name the sources with it. */
const char *ui__pad_source_name(const IcoBindings *b, int src);

/* Remap controls' items for Ico's rows (after settings_kb2.c took the
   Player row and Yorda's view): the 24 pad rows (the face buttons first,
   as a pad is read), the "Shortcuts" heading, Save state, Load state, Save
   states page, Achievements page, Ask Yorda for a hint last on the discs
   with hints (hints 1; the other discs end with the Achievements page),
   then Reset to defaults and Back.  ui__remap_item: item d's target
   (>= 0) or one of these; ui__remap_items: how many. */
#define UI__REMAP_HEADING (-1)
#define UI__REMAP_RESET (-2)
#define UI__REMAP_BACK (-3)
#define UI__REMAP_NONE (-4)
#define UI__REMAP_PAD_ROWS 24
int ui__remap_items(int hints);
int ui__remap_item(int d, int hints);
/* The list's heading test (ui_list.h UiListDef.heading) for the page's
   item d as the list counts it (the Player row and Yorda's view first,
   settings_kb2.h): 1 on the "Shortcuts" heading of Ico's rows. */
int ui__remap_heading(const IcoBindings *b, int d, int hints);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_REMAP_H */
