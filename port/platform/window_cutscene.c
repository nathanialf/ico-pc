/*
 * port/platform/window_cutscene.c
 *
 * Which cutscene the block was in (window_cutscene.h).
 */
#include "window_cutscene.h"

#include <stdio.h>
#include <string.h>

void window_cutscene_step(CutsceneNote *n, SceneKind kind, int stage, int subtitle)
{
    if (!n->entered || stage != n->stage) {
        memset(n, 0, sizeof *n);
        n->entered = 1;
        n->stage = stage;
        n->subFirst = n->subLast = -1;
    }
    if (kind == SCENE_SCENE && !n->in) {
        n->in = 1;
        n->count++;
        n->from = n->steps;
        n->subFirst = n->subLast = -1;
    } else if (kind == SCENE_PLAY) {
        n->in = 0; /* a pause or a menu leaves it on */
    }
    if (n->in) {
        n->inBlock = n->count;
        if (subtitle >= 0) {
            n->subFirst = n->subFirst < 0 ? subtitle : n->subFirst;
            n->subLast = subtitle;
        }
    }
    n->steps++;
}

size_t window_cutscene_text(CutsceneNote *n, char *out, size_t cap)
{
    char subs[48] = "";

    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    if (n->inBlock == 0) {
        return 0;
    }
    n->inBlock = 0;
    if (n->subFirst >= 0 && n->subLast != n->subFirst) {
        snprintf(subs, sizeof subs, ", subtitles %d to %d", n->subFirst, n->subLast);
    } else if (n->subFirst >= 0) {
        snprintf(subs, sizeof subs, ", subtitle %d", n->subFirst);
    }
    const int c = snprintf(out, cap, "; the scene: the stage's cutscene %u, from its tick %u%s",
                           n->count, n->from / 2u, subs);
    return c < 0 ? 0 : ((size_t)c < cap ? (size_t)c : cap - 1);
}
