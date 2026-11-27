/*
 * port/platform/window_clock_trap.h
 *
 * The window's side of the worst second (clock_trap.h) and of the pins let
 * go at one picture a tick (pin_release.h): every call on the game thread
 * (the records' drain, the step rule's asks, the 10 s block), no lock.  The
 * pins are moved by the keeper on the log thread (render_thread.c, an
 * atomic wish); off Android the seconds, the trace and the worst-second
 * line are kept, nothing is let go and no clock is sampled.
 *
 * The lines:
 *   window: pins let go: ... / window: pins taken again: ... (the first 8,
 *     then every 100th)
 *   window: pin trace (let go, second 3): ... (each stuck second, each
 *     second let go and 5 after; at most 300 a run)
 *   window: worst second of the block: ...; the render thread's cores: ...
 *     (every 10 s block)
 *   "; the CPU clocks under their level: ..." at the end of the ranked line
 *     (window_perf_rank.c) when a cluster's clock dipped
 */
#ifndef ICO_PLATFORM_WINDOW_CLOCK_TRAP_H
#define ICO_PLATFORM_WINDOW_CLOCK_TRAP_H

#include <stdbool.h>
#include <stddef.h>

struct RdPerfRecord;

/* one drained record (window_perf_hint.c window_perf_hint_picture): a
   presented picture into its second */
void window_clock_trap_picture(const struct RdPerfRecord *r);
/* one ask of the step rule (render_thread.c ico_render_thread_note_ask):
   held by it, on the as-made path */
void window_clock_trap_ask(bool held, bool asMade);
/* the ranked line's clause appended to line (cap its whole size) */
void window_clock_trap_ranked(char *line, size_t cap);
/* the 10 s block's line (window_perf_hint.c window_perf_hint_block) */
void window_clock_trap_block(void);
/* the render thread's core at the block's last picture (-1 not known) and
   its average clock in the block (0 not sampled: off Android, or no
   sample), as the last window_clock_trap_block worked them out (the
   render CPU line, rd_vis_cost.h) */
void window_clock_trap_render_clock(int *core, double *mhz);

#endif /* ICO_PLATFORM_WINDOW_CLOCK_TRAP_H */
