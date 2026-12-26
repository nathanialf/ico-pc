/*
 * port/platform/window_cutscene.h
 *
 * Which cutscene the `perf scene` line's block was in.  The game's cutscenes
 * have no number or name of their own: the opening's are stages (their names
 * are in the line), and those inside a stage are its scripts under the scene
 * layout.  Told apart by what is the same in every run: which one of the
 * stage's it is since it was entered, the game tick of the stage it began
 * at, and the numbers of the subtitle records it showed (the disc's own,
 * port/ui/subtitle_text.h).
 *
 *   ; the scene: the stage's cutscene 2, from its tick 1840, subtitles 14 to 19
 *
 * Pure: port/platform/test/window_cutscene_test.c.
 */
#ifndef ICO_PLATFORM_WINDOW_CUTSCENE_H
#define ICO_PLATFORM_WINDOW_CUTSCENE_H

#include <stddef.h>

#include "window_scene.h"

typedef struct CutsceneNote {
    int stage;             /* the stage the counts are of */
    int entered;           /* a step has been seen */
    unsigned steps;        /* its steps so far (two a game tick) */
    unsigned count;        /* its cutscenes begun */
    unsigned from;         /* the step the last one began at */
    int in;                /* it is on, a pause in it too */
    int subFirst, subLast; /* its subtitle records, -1 none */
    unsigned inBlock;      /* the cutscene number last on in this block; 0 none */
} CutsceneNote;

/* a step: its layout kind, the stage, the subtitle record shown in it (-1
   none) */
void window_cutscene_step(CutsceneNote *n, SceneKind kind, int stage, int subtitle);
/* the block's clause ("" and 0 without a cutscene in it), the block's mark
   cleared */
size_t window_cutscene_text(CutsceneNote *n, char *out, size_t cap);

#endif
