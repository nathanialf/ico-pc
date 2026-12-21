/* start_box.h: the text of the box shown when no graphics backend started
 * (port/platform/main_host.c, after ico_window_open fails).
 *
 * The backends' own reasons (port/rhi/rhi_start_note.h, one line each:
 * "OpenGL: the graphics driver offers OpenGL 4.0; the game needs ...")
 * between the box's first line and its advice; with none, a line that
 * claims nothing about a version.  docs/port/BACKENDS.md, "When no backend
 * starts". */
#ifndef PORT_PLATFORM_START_BOX_H
#define PORT_PLATFORM_START_BOX_H

#include <stdbool.h>
#include <stddef.h>

/* Into out (NUL-terminated, cut at cap): the box's text for a phone or
 * tablet (phone) or a computer, with notes (rhi_start_note_text's lines,
 * "" or NULL for none) and more (the report file's sentence, "" or NULL);
 * returns the length written. */
size_t ico_start_box_text(char *out, size_t cap, bool phone, const char *notes, const char *more);

/* The box when no display opened at all (video_start.h: SDL's video system
 * did not start, so no graphics backend was tried and "update your graphics
 * driver" would be wrong advice): the first line, why (the sentence of
 * ico_video_start_failure, a full stop added), what to check, and more.
 * step (start_guard.h's start_guard_no_display_step; NULL or "" none): what
 * the player can try when the session's window system does not answer, in
 * place of "found no desktop" (issue 243: a Chromebook's Linux whose
 * window system had stopped answering). */
size_t ico_start_box_display_text(char *out, size_t cap, const char *why, const char *step,
                                  const char *more);

#endif /* PORT_PLATFORM_START_BOX_H */
