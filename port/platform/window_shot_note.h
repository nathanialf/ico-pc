/*
 * port/platform/window_shot_note.h
 *
 * scene.txt in F12's and the bug report picture's zip: the camera's zoom, the
 * rates, how the picture on the screen was made and the characters' draws
 * (port/render/rd_shot_draws.h), so a fault seen in the picture can be laid to
 * the game's side or the renderer's (docs/port/PLATFORM_DIAGNOSTICS.md,
 * "scene.txt in a capture").  Written when a picture is asked for; nothing in
 * the log or the frame.
 */
#ifndef ICO_PLATFORM_WINDOW_SHOT_NOTE_H
#define ICO_PLATFORM_WINDOW_SHOT_NOTE_H

#include <stddef.h>
#include <stdint.h>

typedef struct ShotNote {
    int stage;
    const char *stageName; /* the game's label, "" none */
    unsigned vsync, tick;
    int zoom;             /* the camera's, 100: none */
    const char *zoomType; /* Hold or Toggle */
    int paused;
    double presents, game,
        gameFull; /* pictures and the game's frames a second; its vsyncs a second at full speed */
    int prepass;
    const char *api;
    int present; /* what follows is known */
    uint32_t frame, snap, keep, firstOfTick;
    double alpha;
} ShotNote;

/* The text without the characters' rows; the length */
size_t shot_note_text(const ShotNote *n, char *buf, size_t size);
/* dump the .rddump's path (its stem names the file), zip the finished zip */
void window_shot_note(const char *dump, const char *zip);

#endif
