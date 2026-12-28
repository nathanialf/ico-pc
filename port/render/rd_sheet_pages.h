/* rd_sheet_pages.h: the menu text's pages of strip scale 3 baked on the
 * tile-based classes, within a share of the memory free at the time
 * (rd_sheet_pages.c; docs/port/SHADERS.md, "The 3x bake").
 *
 * A strip of scale 3 (a phone's menus at the window's own resolution) was
 * drawn by font_sheet_ps's own entry (menu_sheet3_ps), which rebuilds four
 * sheet texels a pixel; a baked page is read by four loads, the same bytes
 * (rd_tex.c rd__sheet_bake_scaled_rect).  A baked page is about 19 MB where
 * its coverage is 4.5, so each asks for its room when it is made: all of them,
 * with what the upload rings grow by where one picture uploads them all
 * (rd_ring.h rd__ring_growth), at most an eighth of the memory available
 * without them, as the textures' kept states (rd_tex_phases.c).  Refused, or
 * where the system does not say, the page is drawn by the shader as before.
 *
 * The figure is the system's, not a promise of the driver's: a page (of any
 * scale) whose baked texture, upload or bake then finds no room is drawn by
 * the shader from its coverage from the same picture on, for its life
 * (rd__sheet_page_refused); only an upload ring refused before the picture
 * begins costs that picture (rd__sheet_pages_ring_refused). */
#ifndef PORT_RENDER_RD_SHEET_PAGES_H
#define PORT_RENDER_RD_SHEET_PAGES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct RdTexRec;

/* a sheet texture got its style and scale: whether a page of scale 3 may be
 * baked (RdTexRec.sheetFits), said in the log */
void rd__sheet_page_ask(struct RdTexRec *t);

/* the rule, pure: a page of `bytes` beside `held` bytes of such pages, the
 * upload rings to grow by `rings`, with `avail` bytes available now; *most
 * what they may take together */
bool rd__sheet_page_fits(uint64_t bytes, uint64_t held, uint64_t rings, uint64_t avail,
                         uint64_t *most);

/* t's baked form could not be had (why): said with its size, and t is drawn by
 * the sheet shader from here on.  False: t is no baked page */
bool rd__sheet_page_refused(struct RdTexRec *t, const char *why);
/* the picture's upload ring was refused: the baked pages it would have
 * uploaded take the smaller form.  How many */
uint32_t rd__sheet_pages_ring_refused(void);

/* a textured draw's constants written (rd_pixel_plan.c): a sheet's counted by
 * its scale and by whether its page is baked */
void rd__sheet_pages_drawn(const struct RdTexRec *t);

/* the 10 s line's text, "" (0) where no menu text was drawn since the last */
int rd__sheet_pages_block(char *out, size_t size);
void rd__sheet_pages_line(void);

#endif
