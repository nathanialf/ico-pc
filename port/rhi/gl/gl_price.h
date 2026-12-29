/* gl_price.h: the OpenGL backends' pricing switches for a release candidate
 * (docs/port/ANDROID_DIAGNOSTICS_BENCH.md, "Platform switches for one
 * start").  Each prices one change on the phone against a run without it;
 * none is a default, none is read outside a release candidate's build
 * (ICO_RC_TOOLS: gl_price_swap_zero and gl_price_ds_invalidate are false in
 * every other build, whatever the environment says), and no config key
 * names them.
 *
 *   ICO_RHI_GL_SWAP=0  the swaps at interval 0 while vsync stays On in the
 *       settings, and the port's own pacing: rhi_present_mailbox() true (the
 *       window's paced path, as Vulkan's mailbox: pace_policy.c
 *       pace_budget_paced_mode) and the fence waits not counted as the
 *       display's (RhiStats.fenceWaitsHoldDisplay false).  Prices the pacing
 *       cap OpenGL's FIFO puts on the pictures between ticks.  The picture
 *       may tear where the driver takes the 0 (the EGL config's range line
 *       says whether it can).  Nothing to price on Wayland: vsync on is that
 *       already (gl_swap_watch.h gl_swap_whole_pictures)
 *   ICO_RHI_GL_L3_DEPTH=invalidate  at a render pass's end, the depth and
 *       the stencil aspects the pass loaded and no draw of it wrote (the
 *       depth test and write on, or the stencil test with a write mask)
 *       invalidated, so a tile-based GPU does not store them back; every
 *       pass, not list 3's alone (the backend does not know the lists; list
 *       3's pass is the one the switch is for: 33.9 MB of depth-stencil
 *       stored there on the Pixel 4 XL under OpenGL ES against Vulkan's
 *       17.2).  GL's glInvalidateFramebuffer leaves the aspect's contents
 *       undefined: a later pass that loads it, or a draw that samples it,
 *       may read other bytes on a driver that drops them, so the picture may
 *       change (a price, never a default)
 *
 * Pure (gl_price.c reads the environment only under ICO_RC_TOOLS): the
 * words' parsing is rhi_gl_price_test's, CPU only. */
#ifndef PORT_RHI_GL_GL_PRICE_H
#define PORT_RHI_GL_GL_PRICE_H

#include <stdbool.h>

/* ICO_RHI_GL_SWAP's word: true for "0" alone (NULL, "", "1" or anything
   else false) */
bool gl_price_swap_zero_of(const char *word);
/* ICO_RHI_GL_L3_DEPTH's word: true for "invalidate" alone */
bool gl_price_ds_invalidate_of(const char *word);
/* the switches in force: read once from the environment in a release
   candidate's build, false in any other */
bool gl_price_swap_zero(void);
bool gl_price_ds_invalidate(void);
/* the depth (bit 0) and stencil (bit 1) aspects a pass end invalidates under
   ICO_RHI_GL_L3_DEPTH=invalidate: those loaded (loaded, same bits) and not
   written (written, same bits); 0 with the switch off (on false) */
unsigned gl_price_ds_gone(bool on, unsigned loaded, unsigned written);

#endif
