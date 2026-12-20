/*
 * port/platform/window_loss.h
 *
 * The window's loss dump (the frame of the submission that failed and the
 * one before it, as a zip in the logs folder) and the loss bisect's overlap
 * step.  Their own file because window_host.c is at its file size gate.
 */
#ifndef ICO_PLATFORM_WINDOW_LOSS_H
#define ICO_PLATFORM_WINDOW_LOSS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "rd.h"
#include "rd_bisect_plan.h" /* RdBisectStep, RdBisectKey */

/* The loss dump (docs/port/RENDER.md, "The loss dump"): the frame the lost
   submission drew and the one replayed before it, with a copy of the log, as
   logs/loss-<date>-<time>.zip; the log names which replay and frame each
   file is and, when the lost frame is no longer held, that it is not and
   which was written instead.  The file name alone into name, "" when none
   was written; the activity file notes the loss either way.  Main thread
   (the render thread drained), or the watchdog's while it is blocked. */
void window_loss_dump(char *name, size_t name_size);

/* The loss bisect's frame number `nth` (0 the lost frame, 1 the one before)
   taken out of the zip to the file zip + suffix with its size and aspect;
   false with line saying why: the zip cannot be opened (with the errno), is
   not a zip, holds no frame, or the frame cannot be written or read by this
   version (dump_zip.h ico_dump_zip_extract_why). */
bool window_bisect_dump_nth(const char *zip, int nth, const char *suffix, char *dump,
                            size_t dumpSize, uint32_t *gw, uint32_t *gh, float *aspect, char *line,
                            size_t size);

/* The bisect's overlap step (rd.h rd_loss_overlap) after the pass-by-pass
   replay b of the lost frame (the file dump, size gw x gh) clean, with the
   bisect's renderer still up: the frame before the lost one is taken out of
   the zip and both are replayed back to back with no wait between them.
   Logs the step and its outcome (or why it did not run); true when it ran
   (ov->result LOST or CLEAN). */
bool window_bisect_overlap(const char *zip, const char *dump, const RdLossBisect *b, uint32_t gw,
                           uint32_t gh, RdLossOverlap *ov);

/* The loss bisect's two levels (docs/port/RENDER.md, "The loss bisect"),
   diag_host.h's IcoBisectFn and IcoBisect2StepFn, on the game's window with a
   renderer of their own; user is the game's RdSettings.  What the first level
   found, for the second: window_bisect_first. */
typedef struct WindowBisectFirst {
    uint32_t pass, draws, passes;
} WindowBisectFirst;

int window_loss_bisect(const char *zip, char *line, size_t size, void *user);
int window_bisect_step(const char *zip, uint32_t pass, uint32_t number, const RdBisectStep *step,
                       RdBisectKey *key, char *note, size_t noteSize, double *ms, void *user);
const WindowBisectFirst *window_bisect_first(void);
/* At the window's start (ico_window_open), the previous run having lost the
   device and left its loss dump: the bisect's first level, then its second
   (or a second level a start before left unfinished first), on a start with
   the player's own blending and backend only (retryNone); ICO_LOSS_ROW for
   the bisect's renderers through setenv_fn, this start's row back after.
   True when a bisect lost the device. */
bool window_loss_bisect_start(bool retryNone, RdSettings *rs,
                              void (*setenv_fn)(const char *name, const char *value));
/* the second level's wall bound a start (diag_host.h ico_diag_loss_bisect2) */
#define WINDOW_BISECT2_BUDGET_MS 90000.0

/* window_host.c's start-up screen, which the bisect shows while it makes
   the lost frame's pipelines */
typedef struct PipeScreen {
    uint64_t startNs, lastNs;
    int drawn;
} PipeScreen;

int window_pipeline_progress(void *ctx, uint32_t done, uint32_t total);
int window_progress_present_notes(const char *title, const char *phase, int pct, int allowCancel,
                                  const char *note0, const char *note1);
/* rd's note of the pipeline it asks the driver for, into the crash report's
   activity note */
void window_activity(const char *note);

#endif
