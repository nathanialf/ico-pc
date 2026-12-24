/* play_note.h: two figures of the 10 s block that a slow handheld's log
 * lacked (issue 253).
 *
 * The frames not presented in a row under Frame rate Original, and the
 * longest time between two that were: "longest run of frames not presented
 * 26 (900 ms between two pictures)".  256 frames left out of 299 say nothing
 * of whether the picture stood for a tenth of a second or for one.
 *
 * On Linux, the kernel's memory events in the block (vmstat_read.h, read
 * once a block) with this process's own part: "...; the game: major page
 * faults 12, 37 MB swapped out".
 *
 * Pure but for play_memory_events (test/play_note_test.c). */
#ifndef ICO_PLATFORM_PLAY_NOTE_H
#define ICO_PLATFORM_PLAY_NOTE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct PlaySkips {
    unsigned run, longest; /* frames not presented in a row: now, the block's most */
    uint64_t shownNs;      /* the last frame presented, 0 none yet */
    uint64_t lastNs;       /* the last frame's answer */
    uint64_t gapNs;        /* the block's longest time between two presented */
} PlaySkips;

/* a frame's answer at nowNs: presented, or left out */
void play_skips_note(PlaySkips *s, bool shown, uint64_t nowNs);
/* "; longest run of ..." into out ("" when no frame was left out), and the
   block's figures begin again (a run that goes on is counted on) */
void play_skips_take(PlaySkips *s, char *out, size_t cap);

/* field 12 (majflt) of /proc/self/stat's text; false when it is not there */
bool play_majflt_parse(const char *stat, unsigned long long *out);
/* "; the game: major page faults 12, 37 MB swapped out" (swapKb: VmSwap of
   /proc/self/status; under 0, not there: the clause left out) */
void play_game_memory_text(unsigned long long faults, long swapKb, char *out, size_t cap);
/* the block's line after "window: ", 0 when there is nothing to say (the
   first block, another system, no /proc/vmstat) */
size_t play_memory_events(char *out, size_t cap);

#endif /* ICO_PLATFORM_PLAY_NOTE_H */
