/*
 * port/ui/place_line.h
 *
 * The place's name in the log at each stage change, as the save screen
 * shows it, so a player's "at the windmill" is found in it
 * (docs/port/PLATFORM_DIAGNOSTICS.md, "Which place a stage is"):
 *
 *   window: place: stage 8 "windmill": Windmill, 412 s after the last change
 *   window: place: stage 9 "st09a": no name on the save screen (the last
 *     named: Windmill, stage 8), 63 s after the last change
 *
 * The name is the English one; the player's own language's word follows in
 * quotes where it differs.  The save screen names the stages with a couch.
 */
#ifndef ICO_PORT_UI_PLACE_LINE_H
#define ICO_PORT_UI_PLACE_LINE_H

#include <stddef.h>

#include "strings.h"

/* The save screen's name for a stage in a language, NULL where it has none */
const char *ui_place_name(UiLang lang, int stage);

typedef struct UiPlaceLine {
    int named; /* the last stage with a name, 0 none yet */
    double at; /* the last change, s; under 0 none yet */
} UiPlaceLine;

#define UI_PLACE_LINE_INIT {0, -1.0}

/* The line without "window: "; dev the game's own label (NULL none), now in
   seconds.  Returns the length */
int ui_place_line(UiPlaceLine *p, UiLang lang, int stage, const char *dev, double now, char *buf,
                  size_t size);

#endif
