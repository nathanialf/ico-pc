/* rd_layout_epoch.h: no picture of the layout before a display change is
 * shown after it.
 *
 * A frame is recorded for one layout: the GS size, the preset and the aspect
 * the game built its lists for.  A change of any of them comes into force at
 * the flip (rd_core.c rd_reset_scene) or at the next frame's start
 * (rd_begin_frame), and the frame closed around it was recorded before.  Shown
 * after the change it is the old layout cut or stretched into the new frame,
 * for one picture.  So each frame keeps the layout's number from its start
 * (RdFrame.layout), a change moves the number on, and the presents leave a
 * frame of another number out: the picture before, or the change's progress
 * screen, stays up until the first frame recorded for the new layout. */
#ifndef RD_LAYOUT_EPOCH_H
#define RD_LAYOUT_EPOCH_H

#include <stdbool.h>
#include <stdint.h>

struct RdFrame;

/* the settings or the GS size in force may have changed: a new number when
 * the layout did, and true */
bool rd__layout_note(void);
/* the number a frame begun now is given; never 0 */
uint32_t rd__layout_now(void);
/* f was recorded for a layout no longer in force.  A frame that no
 * rd_begin_frame began (a dump's, a check's) never is.  Says so once a
 * change. */
bool rd__layout_stale(const struct RdFrame *f);

/* The output size the scene is made for (rd.h rd_set_layout_size): into force
 * with the settings; false: the output's own (*w, *h left as they are) */
void rd__layout_size_take(void);
bool rd__layout_size(uint32_t *w, uint32_t *h);

#endif
