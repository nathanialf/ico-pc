/* rd_rc_paths.h: the start-up state of each renderer path a release
 * candidate turns on behind a self-test (ICO_RC_TOOLS: the fog fill, the
 * early fog, the motion blur's pass and its local read, the softening's
 * fold, the aura's move, the AA0 pairs, the present turned in one pass) and
 * the native draw's mode, read for an rc build's remote
 * (port/platform/window_remote.c, docs/port/ANDROID_REMOTE.md).  Compiled
 * into the program only with ICO_RC_TOOLS on Android (the root
 * CMakeLists.txt's "if(ICO_RC_TOOLS AND ANDROID)" block;
 * tools/check_rc_text.py checks it).  Plain reads of each path's own
 * state; called on the window's thread. */
#ifndef PORT_RENDER_RD_RC_PATHS_H
#define PORT_RENDER_RD_RC_PATHS_H

#include <stddef.h>

#define RD_RC_PATHS 9

/* path i's name ("fog-fill", ...) into name and its state into state:
   "on", "off (...)", "failed: <its self-test's words>", "not applicable:
   <words>", "not run yet"; 0 .. RD_RC_PATHS - 1, -1 past the last */
int rd_rc_path(int i, char *name, size_t nameSize, char *state, size_t stateSize);

#endif
