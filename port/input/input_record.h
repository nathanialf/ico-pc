/*
 * port/input/input_record.h
 *
 * The pad recording: what the game read from the pad, written as a pad script
 * (pad_script.h), so the headless build replays a player's session with
 * pad_script=<the file>.
 *
 * The sample is taken where the game reads the pad (scePadRead,
 * pad_host.c), keyed by the Main tick the read belongs to, which is the
 * script's own key: Main reads the pad once per tick (sugipon/src/
 * keyInput.c ExecKeyInput -> iosPadDevRead), so the script then returns, at
 * every tick, the value that tick read. A vsync sampler would also write
 * values no tick read, which a tick-keyed script cannot place.
 *
 * The recording carries the play word only (the buttons the boy and the
 * camera read). The menus' word, which keeps the gamepad's face buttons and
 * d-pad by position, is the same as the play word in a script and is not
 * recorded.
 *
 * File: the caller's header lines (each starting with '#'), then
 *
 *     <tick> <buttons-hex> lx ly rx ry
 *
 * one line per tick whose value differs from the one before (the first
 * against the script's default: released, sticks centred), buttons as four
 * hex digits and the sticks in decimal, and a closing comment
 * "# end at tick T: N lines, C ticks read twice with different values"
 * (C is 0 unless something other than Main reads the pad: the debug
 * motion viewer). Lines are written by ico_input_record_poll after the
 * step that read them and reach the disc at most a second later.
 */
#ifndef ICO_PORT_INPUT_INPUT_RECORD_H
#define ICO_PORT_INPUT_INPUT_RECORD_H

#include <stddef.h>
#include "pad_script.h"

/* One script line with its newline; the length, as snprintf returns it. */
int ico_input_record_format(char *out, size_t size, unsigned int tick, const IcoPadFrame *f);

/* Creates path (replacing it) and writes header (NULL or lines each ending
   in a newline). 0, or -1 with a message on stderr. */
int ico_input_record_open(const char *path, const char *header);
/* 1 while a recording is open (tests). */
int ico_input_record_active(void);
/* The game's read at `tick` (scePadRead); does nothing without a
   recording. No I/O. */
void ico_input_record_sample(unsigned int tick, const IcoPadFrame *f);
/* Once per vsync after the step (main_host.c): writes the samples of the
   ticks before current_tick, and flushes the file once a second. */
void ico_input_record_poll(unsigned int current_tick);
/* Puts the lines written so far on the disc (F12, window_host.c). */
void ico_input_record_flush(void);
/* Writes the last sample and the closing comment and closes the file
   (idempotent; atexit-safe). */
void ico_input_record_close(void);
/* The header's two frame lines for a native frame width and display aspect:
   "# effective gs_width = W" and "# effective aspect = A" (A with four
   decimals), each with its newline; the length, as snprintf returns it. */
int ico_input_record_frame_lines(char *out, size_t size, int gs_width, float aspect);
/* A recording header line against this run's frame: 1 and a message
   ("gs_width = 688; this run has 512") in msg when line is a gs_width or
   aspect line that differs, else 0. */
int ico_input_record_frame_diff(const char *line, int gs_width, float aspect, char *msg,
                                size_t size);
/* The native frame width in force at `tick` (once per vsync, main_host.c):
   the first call only remembers it (the header carries it); a change writes
   the comment "# tick N gs_width W". Does nothing without a recording. */
void ico_input_record_note_width(unsigned int tick, int gs_width);
/* Lines written so far, not counting comments (tests). */
unsigned int ico_input_record_lines(void);
/* A save state's load (port/game/state_host.c) put the Main tick back to
   `tick`: the read held is written, then the comment "# state loaded slot
   N (Main tick T)"; the ticks after it count from T again, so a recording
   with a load in it replays only up to that line.  Nothing without a
   recording. */
void ico_input_record_state_loaded(int slot, unsigned int tick);

/* The replay capsule's inputs (docs/port/REPLAY_CAPSULE.md): from Main tick
   `tick` (a save state's anchor, port/game/state_host.c) on, the same lines
   into their own file at path (replacing it, and ending the one before),
   only while the recording is on (ico_input_record_active: `[dev]
   input_record` turns both off; on by default in the window build): the
   recording's header, a comment
   naming the anchor, the anchor tick's own line (the value the pad holds
   there), then a line per tick whose value changes.  Flushed as the
   recording is; a save state's load (ico_input_record_state_loaded) ends
   it, as the program's end does, with a closing comment.  At most 8 MB of
   lines (then a comment says where they stop).  0, or -1 with a line.
   With the recording off: the file at path is removed (an earlier run's
   inputs are not this anchor's), the status says `off`, one line the
   first time, -1. */
int ico_input_record_anchor_begin(const char *path, unsigned int tick);

typedef struct IcoInputAnchorStatus {
    int open;            /* lines still being added */
    unsigned int first;  /* the anchor's tick */
    unsigned int last;   /* the last line's tick */
    unsigned int lines;  /* script lines written */
    unsigned long bytes; /* their bytes */
    int full;            /* the size bound was reached */
    int off;             /* no inputs for this anchor: the recording was off */
} IcoInputAnchorStatus;

void ico_input_record_anchor_status(IcoInputAnchorStatus *out);
/* The second port, into the anchor's file only (the recording's own format
   is port 0's): present 0 when port 1 is not connected at the tick (f
   NULL), else its read (f) or, from port 0's read, only that it is there
   (f NULL).  Lines "p1 <tick> <buttons-hex> lx ly rx ry" when the value or
   the connection changes, "p1 <tick> off" when it goes, the first at the
   anchor's tick or the first tick read after it (pad_script.h reads them
   back as port 1).  No I/O until the tick ends. */
void ico_input_record_sample_port1(unsigned int tick, int present, const IcoPadFrame *f);
/* The recording's header as ico_input_record_open was given it ("" none). */
const char *ico_input_record_header(void);

#endif /* ICO_PORT_INPUT_INPUT_RECORD_H */
