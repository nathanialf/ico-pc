/*
 * port/platform/window_blind.h
 *
 * A release candidate's blind test, the window's side (docs/port/
 * PICTURE_GATE.md, "The blind test"; its decisions blind_ab.h, its rows
 * blind_rows.h): the remote's `blind-ab NAME [SECONDS]` flips the row NAME
 * between its two arms at random gaps while the game plays and logs the
 * owner's "I saw it change" inputs, a tap on the screen's top quarter or
 * the F8 key (a key no hotkey or default binding takes: hotkeys.h has F11 and
 * F12).  Nothing on screen says which arm is live.  Compiled only with
 * ICO_RC_TOOLS on Android, with the remote (window_remote.c calls it); all
 * on the window's thread but the input watch (SDL's event watch, which may
 * run where the event is raised: it counts into an atomic the pump takes).
 *
 * Its lines (the remote's mark, tools/check_rc_text.py):
 *   window: remote: blind: begins: row R (arm A: ..., arm B: ...), seed S,
 *     arm A first, a flip every 4.0 to 8.0 s, its own end after N s; seen:
 *     a tap on the top quarter of the screen or F8
 *   window: remote: blind: flip 7 at present 12345: arm B (Main tick 6789,
 *     41.234 s in)
 *   window: remote: blind: seen at present 12400 (Main tick 6800, 42.500 s
 *     in, 1.266 s after flip 7): a hit
 *   window: remote: blind: summary: row R, 240.0 s, 40 flips, ...; ended by
 *     the stop command
 */
#ifndef ICO_PLATFORM_WINDOW_BLIND_H
#define ICO_PLATFORM_WINDOW_BLIND_H

#include <stddef.h>

#ifndef ICO_RC_TOOLS
#define ICO_RC_TOOLS 0
#endif

#if ICO_RC_TOOLS && defined(__ANDROID__)
struct IcoRemoteCmd;

/* blind-ab NAME [SECONDS] or blind-ab stop: 0 done, -1 refused or failed;
   the result's words in out */
int window_blind_command(const struct IcoRemoteCmd *c, char *out, size_t n);
/* each pump: a flip due made, the inputs taken, the run's own end */
void window_blind_pump(void);
/* each picture the window took (presented: it was shown) */
void window_blind_picture(int presented);
#endif

#endif /* ICO_PLATFORM_WINDOW_BLIND_H */
