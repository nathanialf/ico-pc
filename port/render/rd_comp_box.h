/* rd_comp_box.h: the shadow composites drawn only over the last measured
 * shadow box plus a margin (port/render/rd_comp_box.c; a release
 * candidate's pricing unit, docs/port/RENDER_PERF_4.md "The shadow
 * composites over the last shadow box").
 *
 * Today the count and its composites are drawn over the volumes' box
 * (rd_shadow_box.h): the volumes' triangles' extent, the whole picture on
 * the lamps frames.  Here the count itself is still drawn over that box;
 * after its pass it is copied into a readback buffer of the frame slot
 * (its GS size, RGBA8), and when the slot comes round again (one or more
 * pictures later: RHI_FRAMES_IN_FLIGHT) the box of its non-zero texels is
 * read.  The count's box the levels and composites are mapped from
 * (rd_shadow_box.c rd__shadow_box_count_done) is then cut to that box grown
 * by RD_CB_MARGIN GS pixels each side, so the levels' and composites'
 * rectangles shrink to where the shadow was.
 *
 * NOT exact: a picture differs where its shadow lies outside the box it
 * was cut to (it moved past the margin, or appeared, since the picture
 * read).  The next read counts those pictures: its own measured box (the
 * count is drawn whole) against the box it was drawn under.
 *
 * Off by default everywhere; a release candidate's ICO_RD_COMP_BOX=prev
 * turns it on in play (a release reads no switch), and the rc bench's row
 * (rd_try_rows.h RD_TR_V124_COMP_BOX, or the tests' ICO_RD_TRY_ROW) in any
 * build.  Only where the count is drawn by the one draw at its box
 * (rd_shadow_one.c).
 *
 * The lines:
 *   shadow composites over the last shadow box: on (...) (once, the first
 *     cut)
 *   window: composites over the last shadow box: B of P counts cut to the
 *     last box (A % of the volumes' box's GS pixels), D with the shadow
 *     outside the box they were cut to (those pictures differ), M read
 *     (each 10 s, where it is on) */
#ifndef PORT_RENDER_RD_COMP_BOX_H
#define PORT_RENDER_RD_COMP_BOX_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"
#include "rd_shadow_box.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RD_CB_MARGIN 8 /* GS pixels about the last measured box, each side */

/* ICO_RD_COMP_BOX's word (pure: the tests): 1 for "prev", else 0 */
int rd__comp_box_parse(const char *env);
/* the switch: the word in a release candidate's build, 0 in a release */
int rd__comp_box_env(void);
/* on: the bench's row (or ICO_RD_TRY_ROW), else the switch */
bool rd__comp_box_on(void);

/* rd_shadow_one.c after the count's pass: the slot's last copy read (its
 * box), this count copied (dst at w x h, its state tracked by *dstState) */
void rd__comp_box_count(RhiCommandList cl, RhiTexture dst, RhiState *dstState, uint32_t w,
                        uint32_t h);
/* rd_shadow_box.c rd__shadow_box_count_done: the count's box b (GS pixels
 * of the w x h count) cut to the last box plus the margin; false: as it was */
bool rd__comp_box_cut(RdSbBox *b, uint32_t w, uint32_t h);

/* pure (the tests): the box of the texels of a w x h RGBA8 image (pitch
 * bytes a row) with any byte not 0; empty when none */
RdSbBox rd__comp_box_scan(const uint8_t *px, uint32_t w, uint32_t h, uint32_t pitch);
/* pure: whether a lies inside b (an empty a always) */
bool rd__comp_box_inside(RdSbBox a, RdSbBox b);

/* the 10 s line (rd_lamps.c) */
void rd__comp_box_line(void);

#ifdef __cplusplus
}
#endif

#endif
