/*
 * port/platform/window_held.h
 *
 * A release candidate's held frames, the window's side (bench_held.h has
 * the rules; docs/port/ANDROID_REMOTE.md "Held frames"): the moments and
 * the worst mode the remote asks for, the copies, and held-save's files in
 * <files>/remote/frames/ with their index held.tsv.
 *
 * ICO_RC_TOOLS on Android alone: the source and every call are inside
 * "#if ICO_RC_TOOLS && defined(__ANDROID__)", the root CMakeLists.txt adds
 * window_held.c and bench_held.c under "if(ICO_RC_TOOLS AND ANDROID)" alone
 * and tools/check_rc_text.py --selftest (the rc_tools_gate ctest) checks
 * both.  window_bench.c calls
 *   window_held_picture  for each replay's record (window_bench_picture)
 *   window_held_pump     in the pump (window_bench_pump): the copies
 * and window_remote.c the commands and the status's words.  All on the
 * window's thread.
 */
#ifndef ICO_PLATFORM_WINDOW_HELD_H
#define ICO_PLATFORM_WINDOW_HELD_H

#ifndef ICO_RC_TOOLS
#define ICO_RC_TOOLS 0
#endif

#if ICO_RC_TOOLS && defined(__ANDROID__)
#include <stddef.h>
struct RdPerfRecord;

void window_held_picture(const struct RdPerfRecord *r);
void window_held_pump(void);
/* held-at LIST: the moments added; 1 taken, 0 refused (why) */
int window_held_at(const char *list, char *why, size_t n);
/* held-worst: the worst mode on for the process; 1 */
int window_held_worst(char *why, size_t n);
/* held-save: every frame held written to dir (a temporary name, then a
   rename) and dir/held.tsv rewritten; the frames written, -1 (why) */
int window_held_save(const char *dir, char *why, size_t n);
/* the status's words: the mode ("off", "worst"), the worst frames, the
   moments, the frames held and their MB */
void window_held_status(char *mode, size_t nm, char *worst, size_t nw, char *at, size_t na,
                        int *frames, unsigned *mb);
#endif

#endif /* ICO_PLATFORM_WINDOW_HELD_H */
