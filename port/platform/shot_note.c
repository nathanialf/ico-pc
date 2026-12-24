/*
 * port/platform/shot_note.c
 *
 * scene.txt's own lines (window_shot_note.h).
 */
#include <stdio.h>

#include "window_shot_note.h"

size_t shot_note_text(const ShotNote *n, char *buf, size_t size)
{
    char made[256];
    int len;

    if (!n->present) {
        snprintf(made, sizeof made, "not known");
    } else if (n->alpha >= 1.0) {
        snprintf(made, sizeof made, "frame %u as the game's step made it", n->frame);
    } else {
        snprintf(made, sizeof made, "between the ticks, %.3f of the way to frame %u%s%s", n->alpha,
                 n->frame, n->firstOfTick ? ", the tick's first" : "",
                 n->snap ? ", not blended (a cut or a jump)" : "");
    }
    len =
        snprintf(buf, size,
                 "place: stage %d \"%s\", vsync %u, Main tick %u%s\n"
                 "zoom: %d %% (100: none), Zoom type %s\n"
                 "rates: %.1f pictures and %.1f of the game's frames a second (its vsyncs %.0f a "
                 "second at full speed), over the stats block so far\n"
                 "picture: %s%s\n"
                 "drawing: %s, the vertex pre-pass %s\n",
                 n->stage, n->stageName, n->vsync, n->tick, n->paused ? ", paused" : "", n->zoom,
                 n->zoomType, n->presents, n->game, n->gameFull, made,
                 n->present && n->keep ? ", a held screen" : "", n->api, n->prepass ? "on" : "off");
    return len < 0 ? 0u : (size_t)len < size ? (size_t)len : size - 1u;
}
