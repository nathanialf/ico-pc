/*
 * port/ui/touch_disc_cache.h
 *
 * The touch buttons' copy of the disc's button pictures (touch_ui.c
 * discCopyRefresh, pad_glyphs.h pad_glyphs_disc_store) kept in a file
 * between starts, so the buttons show the pictures from their first draw
 * and not their words until the game first loads its button sheet (the
 * opening logo screens, every start).  The file is in the user folder
 * beside the application icon and the start-up screen's title letters:
 * <user>/icon/touch-<disc id>.bin, one per disc, written by touch_ui.c
 * each time the copy held changes and read once at the first draw of a
 * start.
 *
 * The key: the disc's id, UI_TOUCH_DISC_CACHE_VERSION (this file's format
 * and the copy's own: the texels as rd_texture_texels gives them, the
 * alpha's rd.h RdTexSrc beside them), whether the texture pack option was
 * on when it was written (with it on the copy held leaves out the pictures
 * a pack replaces, so the two are not each other's), and each picture's
 * rectangle on its sheet, which must be the running disc's own
 * (region.h IcoGlyphRow) at the read.  The texels are under an XXH3-64.
 * A file that is missing, damaged or of another key is not used: the
 * buttons show their words until the sheet loads, as on the first start,
 * and the file is written again at the next copy.  The sheet's content
 * itself is checked where it can be: when the game loads the sheet its
 * texels are compared with the copy held (discCopyRefresh), and a copy
 * that differs is replaced and the file written again.
 *
 * This file is the bytes alone (no device, no game table): the tests
 * build and damage them.
 */
#ifndef PORT_UI_TOUCH_DISC_CACHE_H
#define PORT_UI_TOUCH_DISC_CACHE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UI_TOUCH_DISC_CACHE_VERSION 1u
#define UI_TOUCH_DISC_PICTURES 8   /* pad_glyphs.h PAD_GLYPHS_DISC */
#define UI_TOUCH_DISC_NAME 32      /* a sheet's name with its end */
#define UI_TOUCH_DISC_MAX_SIDE 256 /* a rectangle larger than this is no button's */
#define UI_TOUCH_DISC_CACHE_ID 24  /* the disc id's bytes in the file */

/* "ICOTBTN1", u32 version, u32 flags (bit 0: the texture pack option on),
   char discId[24], u32 src (RdTexSrc), u32 pictures (8), u64 XXH3-64 of
   every byte after the header; then per picture i32 u, v, w, h (w = h = 0:
   none held) and char sheet[32]; then the held pictures' texels in order,
   w x h x 4 bytes each.  Little-endian. */
#define UI_TOUCH_DISC_CACHE_MAGIC "ICOTBTN1"
#define UI_TOUCH_DISC_CACHE_HEAD 56u
#define UI_TOUCH_DISC_CACHE_RECORD 48u
/* no file is larger (every picture at the largest side) */
#define UI_TOUCH_DISC_CACHE_MAX                                                                    \
    (UI_TOUCH_DISC_CACHE_HEAD + UI_TOUCH_DISC_PICTURES * (size_t)UI_TOUCH_DISC_CACHE_RECORD +      \
     UI_TOUCH_DISC_PICTURES * (size_t)UI_TOUCH_DISC_MAX_SIDE * UI_TOUCH_DISC_MAX_SIDE * 4u)

typedef struct UiTouchDiscCache {
    int pack;                          /* the texture pack option on */
    int src;                           /* the texels' rd.h RdTexSrc */
    int uv[UI_TOUCH_DISC_PICTURES][4]; /* u, v, w, h on the sheet; w = h = 0: none */
    char sheet[UI_TOUCH_DISC_PICTURES][UI_TOUCH_DISC_NAME];
    const uint8_t *px[UI_TOUCH_DISC_PICTURES]; /* w x h x 4 bytes (NULL: none) */
} UiTouchDiscCache;

/* the file's bytes for a copy (malloc'd, *n its size); NULL on no memory,
   no disc id or a picture out of range.  A copy of no picture is a file
   too (the pictures all a pack's). */
uint8_t *ui_touch_disc_cache_encode(const UiTouchDiscCache *c, const char *discId, size_t *n);

/* A file's bytes checked: 0 and *out (its px pointing into buf) when it is
   a copy of this disc, this version and this texture pack option whose
   every held picture has the rectangle rows gives it (rows[g] = u, v, w, h
   of the running disc's picture g; NULL: not compared); else -1 with why
   (a sentence part for the log: "damaged (...)", "another disc's (...)",
   "another version's (...)", "written with the texture pack option on/off",
   "another layout's (...)").  held (not NULL): the pictures in it. */
int ui_touch_disc_cache_decode(const uint8_t *buf, size_t n, const char *discId, int pack,
                               const int (*rows)[4], UiTouchDiscCache *out, int *held, char *why,
                               size_t whySize);

/* <dir>/icon/touch-<discId>.bin into out: 0, or -1 when it does not fit or
   dir or discId is empty */
int ui_touch_disc_cache_path(char *out, size_t size, const char *dir, const char *discId);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_TOUCH_DISC_CACHE_H */
