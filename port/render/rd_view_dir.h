/* rd_view_dir.h: where the last closed frame's camera stands and which way
 * it looks (issue 243: a log could not say which side of a gate the player
 * faced), for the window's 10 s lines.  The game's units and axes. */
#ifndef ICO_RD_VIEW_DIR_H
#define ICO_RD_VIEW_DIR_H

#include <stdbool.h>

/* From a view matrix and a projection (rd.h RdCamera: 16 floats, columns):
   the eye, and the unit direction into the picture (the view's depth axis,
   turned by the sign the projection takes w from it with).  False for a
   matrix with no inverse */
bool rd_view_dir_of(const float view[16], const float proj[16], float eye[3], float dir[3]);
/* the last closed frame's camera (the game's thread; rd_view_dir.c); false
   with no frame.  *zoom the camera's (RdCamera.zoom) */
bool rd_view_dir_last(float eye[3], float dir[3], float *zoom);

#endif
