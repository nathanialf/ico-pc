/*
 * port/platform/onepass_mark.h
 *
 * The one-pass blend's mark on the install (issue 179; port/render/
 * rd_onepass.h): logs/onepass-mark.txt beside the activity file, one
 * stage word and the version that was running when the renderer wrote it
 * ("trying v0.11.16"), read at the next start.  The stages, the end kinds
 * and the table are the zero-area cull's (vu_zero_mark.h, whose pure
 * functions this one calls):
 *
 *   trying <v>    written and synced before its device check, until the
 *                 check has put a class in use
 *   counting <v>  written and synced when the check put a class in use,
 *                 its first RD_OP_PROBATION pictures not yet drawn
 *   on <v>        RD_OP_PROBATION pictures drawn with it (not synced)
 *   failed <v>    its device check put nothing in use (an arm's pictures
 *                 differed, nothing checked, the device failed) (synced;
 *                 a pipeline not made in play only turns it off for the
 *                 run, nothing written)
 *   blocked <v>   a stage earlier rules meant to write here; read, never
 *                 written, never a reason to leave it off
 *
 * The next start (onepass_mark_begin, diag_host.c) classes the
 * previous run's end as the cull's mark does (vu_zero_mark_end_kind) for
 * the line's words, logs one line when a mark was found ("the previous
 * run: ...: <what it was doing> (<its version>): a record of that run, not
 * a gate: tried again") and removes onepass-mark.txt.  A mark is a record,
 * never a gate: the attempt is tried again whatever its stage, version or
 * the end (vu_zero_mark.h says why); the "blocked" stage is only read, no
 * release writes it.  ICO_ONEPASS_MARK (the file's path) and
 * ICO_ONEPASS_VERSION (the version to write) go to the environment for the
 * renderer.  Nothing here is a setting; the file is never in a config.
 */
#ifndef ICO_PLATFORM_ONEPASS_MARK_H
#define ICO_PLATFORM_ONEPASS_MARK_H

#include <stddef.h>

/* The decision (pure): the mark's text (NULL none), the end's kind
   (VU_ZERO_END_*) and its words, this version: the new mark's text into
   out ("" removes the file), the line's words into line, *block always 0
   (a mark is a record, vu_zero_mark.h) */
void onepass_mark_decide(const char *mark, int endKind, const char *endWords, const char *version,
                         char *out, size_t outSize, char *line, size_t lineSize, int *block);
/* the same with another attempt's stage at that end (vu_zero_mark_blocks_beside:
   an end while another attempt was trying is that attempt's) */
void onepass_mark_decide_beside(const char *mark, int endKind, const char *endWords,
                                const char *version, int cullStage, char *out, size_t outSize,
                                char *line, size_t lineSize, int *block);

/* The start's step on files with Android's record given (the tests): reads
   the mark beside activityPath and the previous run's last-run-previous.txt,
   writes the decision (synced), exports the environment, logs one line
   through log (without "ico_pc: ") when a mark was found.  Returns 0 (a mark is
   a record). */
int onepass_mark_step(const char *activityPath, const char *version, int exitReason, int exitStatus,
                      void (*log)(const char *line));
/* onepass_mark_step with exit_info_last_reason (exit_info_begin ran
   before it, window_host.c) */
int onepass_mark_begin(const char *activityPath, const char *version,
                       void (*log)(const char *line));

#endif
