/*
 * port/platform/shot_write.h
 *
 * The files of one press of F12 (or Settings' picture for a bug report),
 * written from what the press copied: the PNG of the DISPLAY frame, the zip
 * of the frame's .rddump, the tick before's and the log with its texts,
 * scene.txt, and a report's automatic zips; and what comes into that zip
 * later (the presented picture, the upscaler's).  Every function here is
 * handed to shot_work.h.  The frames, the PNG and scene.txt are of the press;
 * the log and the zip's texts beside it (scene-ledger.txt, pictures.txt) are
 * read as the zip is made, a moment later (docs/port/DISPLAY.md, F12).
 */
#ifndef ICO_PLATFORM_SHOT_WRITE_H
#define ICO_PLATFORM_SHOT_WRITE_H

#include <stddef.h>
#include <stdint.h>

#include "host_config.h"

typedef struct ShotWrite {
    int forReport; /* window_pictures.h frame_dump's */
    char png[ICO_PATH_MAX], zip[ICO_PATH_MAX];
    char dump[ICO_PATH_MAX];     /* the .rddump's path: its entry's name, and the
                                    loose file when the zip fails */
    char prev[ICO_PATH_MAX + 8]; /* the tick before's */
    char log[ICO_PATH_MAX];      /* "" none */
    /* malloc blocks, freed here.  frame NULL with frameFile: not copied (too
       large, no memory), written to dump by the press; before NULL with
       beforeFile: the same to prev */
    void *frame, *before;
    size_t frameLen, beforeLen;
    int frameFile, beforeFile;
    uint8_t *px; /* the DISPLAY frame, w x h RGBA; NULL not read */
    uint32_t w, h;
    char *scene; /* scene.txt's text; NULL none */
    size_t sceneLen;
    char head[96]; /* "F12 at vsync ..., Main tick ..., frame ..." */
    char tail[96]; /* the line's end: the blended present's clause */
} ShotWrite;

/* writes them, says so in one line with its own time, frees s (malloc) */
void shot_write_run(void *s);
/* the last run wrote every file (read while shot_work_busy() is 0) */
int shot_write_ok(void);

/* The presented picture of a press, written by the renderer to png (result
   its rd_capture_result): the upscaler's pictures beside it named, and with
   zip not "" added to that zip, then the picture itself under its own name */
typedef struct ShotPresent {
    char png[ICO_PATH_MAX], zip[ICO_PATH_MAX];
    int result;
    int outcome; /* ico_upscale_pictures_outcome when the picture came */
} ShotPresent;

void shot_present_run(void *p);

#endif /* ICO_PLATFORM_SHOT_WRITE_H */
