/*
 * port/platform/window_diag.h
 *
 * The 10 s block's lines of the modules that only count until then: the long
 * calls and the window not selected (window_long_call.h), the presses
 * (port/input/press_count.h), the voices (port/audio/voice_note.h); and the
 * place's name at a stage change (port/ui/place_line.h).  Its own file
 * because window_host.c is at its size gate.
 */
#ifndef ICO_PLATFORM_WINDOW_DIAG_H
#define ICO_PLATFORM_WINDOW_DIAG_H

void window_diag_block(void);
/* a stage change (window_perf_rank.c); name the game's label, or NULL */
void window_diag_place(int stage, const char *name);

#endif
