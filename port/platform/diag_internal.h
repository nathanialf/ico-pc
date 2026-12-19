/*
 * port/platform/diag_internal.h
 *
 * What diag_host.c shares with the files moved out of it at its file size
 * gate (diag_bisect.c, diag_os.c, diag_log_limit.c).  Not for the rest of
 * the program: diag_host.h is the diagnostics' interface.
 */
#ifndef ICO_PLATFORM_DIAG_INTERNAL_H
#define ICO_PLATFORM_DIAG_INTERNAL_H

#include <stddef.h>
#include <stdint.h>
#include "diag_host.h" /* ICO_DIAG_PRINTF */
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

/* a log line's buffer (ico_diag_log); the rate-limited lines keep room
   under it for their own words (diag_log_limit.c) */
#define LINE_MAX_BYTES 1024

/* diag_host.c's start-up activity file, for the loss bisect's second level
   (diag_bisect.c): the program's version as the file names it ("" before
   ico_diag_set_version), the file's note "replaying the lost frame draw by
   draw (the loss bisect)" written to the disc, and the file removed */
const char *diag_act_version(void);
void diag_act_write_bisect2(void);
void diag_act_remove(void);

/* diag_host.c's lockless fatal-path writer (one log line, at once) and a
   code address as module+offset */
void diag_flog(const char *fmt, ...) ICO_DIAG_PRINTF(1, 2);
void diag_describe(uintptr_t a, char *out, size_t size);

#ifdef _WIN32
/* diag_os.c, for the crash handlers and the watchdog's pump sample
   (diag_host.c): an exception code's name in the crash report, whether it
   ends the run, and a code module's name from its own export table (0 with
   out set, -1 when the image has none or a read failed) */
const char *exception_name(DWORD code);
int fatal_code(DWORD code);
int image_export_name(uintptr_t base, char *out, size_t size);
/* the thread that started the diagnostics */
DWORD diag_main_tid(void);
/* diag_os.c, for the vectored handler (diag_host.c): one line a raising
   module for a benign exception, one a library for its own fault, one a
   pool slot for another game thread's guard page touched (issue 251) */
void diag_benign_note(DWORD code, const char *suffix);
void diag_foreign_note(const EXCEPTION_RECORD *r);
void diag_guard_touch_note(const EXCEPTION_POINTERS *ep, int slot);
#endif

#endif /* ICO_PLATFORM_DIAG_INTERNAL_H */
