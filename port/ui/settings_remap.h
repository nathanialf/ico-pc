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

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_REMAP_H */
