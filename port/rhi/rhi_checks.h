/* rhi_checks.h: whether the renderer's start-up checks are drawing.
 *
 * The checks draw small scenes of their own while the driver compiles and
 * its queue is full: what a call costs then says nothing about the pictures
 * of the game.  The renderer says when one is open (port/render/
 * rd_start_checks.c, the outermost one, at the start and after a display
 * change); a backend that measures its calls in play leaves those out
 * (gl/gl_upload.c). */
#ifndef PORT_RHI_RHI_CHECKS_H
#define PORT_RHI_RHI_CHECKS_H

#include <stdint.h>

void rhi_checks_begin(void);
void rhi_checks_end(void);
/* odd while a check is open; another number after each.  Any thread */
uint32_t rhi_checks_state(void);

#endif /* PORT_RHI_RHI_CHECKS_H */
