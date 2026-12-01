/* rd_log_repeat.h: a renderer line the bench's variants repeat, written once
 * (rd_log_repeat.c; docs/port/RENDER_PERF_2.md "The start-up checks' order").
 *
 * The bench's variants (rd_bench.c switchSet, rd_bench_switches_restore)
 * switch a unit off and back at every row, and each switch wrote the unit's
 * state line again ("a1x: ...: off (the bench's variant: off)" and back to
 * "on (the build's default; self-test passed ...)", about twenty times each
 * on a phone's run; the self-test itself ran once).  While on, a renderer
 * line already written once since the first switch is not written again;
 * the first dropped line is said once.  rd__log asks rd__log_repeat_drop
 * with its format and arguments (formatted only while the bench switches:
 * one atomic load a line otherwise). */
#ifndef RD_LOG_REPEAT_H
#define RD_LOG_REPEAT_H

#include <stdarg.h>
#include <stdbool.h>

void rd__log_repeat_quiet(bool on);
bool rd__log_repeat_drop(const char *fmt, va_list ap);

#endif
