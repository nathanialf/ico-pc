/* rd_zc_fast.h: the zero cut's sprite test (rd_zero_cut.h rd_zc_sprite_cut)
 * from a table of the image's footprints (rd_zc_fast.c; docs/port/
 * RENDER_PERF_3.md, "The zero cut's sprite test from a footprint table").
 *
 * Why.  rd_zc_sprite_cut reads every 2 x 2 footprint a sprite reaches: four
 * texels, sixteen compares and four wrap divisions a footprint; a sprite
 * drawn smaller than its texels (a texture with generated levels) reads the
 * whole image, 65 536 footprints of a 256 x 256 puff, for each of a
 * command's up to 256 sprites.  On the Pixel 4 XL the walk of list 6 took
 * 15 to 22 ms a picture in the shots where particle commands were cut.
 *
 * What.  The same answers from two things worked out once:
 *   - the image's footprint table: for every footprint origin class of the
 *     image under its wrap (origins -1 .. w - 1 by -1 .. h - 1: CLAMP's
 *     origins left of 0 read column 0 twice, right of w - 1 column w - 1
 *     twice; REPEAT's are the origin modulo the size) the largest R, G or B
 *     (fc) and the largest A (fa) of its four texels, and over the whole
 *     image's origins (0 .. w - 1 by 0 .. h - 1) the largest fa of the
 *     footprints of each fc;
 *   - the rule's thresholds at a sprite's grey and alpha: thr[c] the least
 *     fa whose footprint of fc = c adds a level (256: none).  rd_zc_live is
 *     non-decreasing in mtc and in mta (min((a b) >> 7, 255) is, in both),
 *     so a footprint (fc, fa) is live exactly when fa >= thr[fc].
 * A live box is then a scan of two bytes a footprint, the whole image's
 * test 256 compares.  The table is kept with a copy of the texels it was
 * made from and used again only while the image's bytes, size and wrap are
 * those (a 64-bit hash of the bytes first, then the bytes compared byte for
 * byte where the hash matches): exact by construction.  At most
 * ZC_FOOT_KEPT tables are kept, and at most ZC_FOOT_KEPT_BYTES of tables
 * and copies together (two of the largest image kept, 1024 x 1024: 4 MiB of
 * copy and 2 MiB of table each), the least recently used put out first; all
 * are freed at rd_shutdown (the end, a device rebuild, a loss).
 * rd_zc_sprite_cut stays the reference (rd_zc_fast_test compares the two on
 * random images, sprites and rules; ICO_RD_ZC_FAST=sabotage, a test word,
 * halves every footprint's maxima in the table, which the tests must see). */
#ifndef PORT_RENDER_RD_ZC_FAST_H
#define PORT_RENDER_RD_ZC_FAST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_zero_cut.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RdZcFoot {
    uint32_t w, h;
    uint32_t serial; /* the build's number (0: none), the kept answers' key */
    uint8_t wrapS, wrapT;
    uint8_t *ff; /* (w + 1) (h + 1) pairs (fc, fa): origin (i, j) at 2 ((j + 1) (w + 1) + i + 1) */
    int16_t wholeFa[256]; /* the whole image's origins: the largest fa of fc = c, -1 none */
} RdZcFoot;

/* f's table of image t (false: out of memory; f left empty) */
bool rd_zc_foot_build(RdZcFoot *f, const RdZcImage *t);
void rd_zc_foot_free(RdZcFoot *f);

/* thr[c]: the least mta in 0 .. 255 that rd_zc_live(r, c, mta, grey, alpha)
   makes live, 256 where none does */
void rd_zc_thresholds(const RdZcRule *r, uint32_t grey, uint32_t alpha, uint16_t thr[256]);

/* rd_zc_live_box's answer from the table */
bool rd_zc_live_box_fast(const RdZcFoot *f, const uint16_t thr[256], int32_t i0, int32_t j0,
                         int32_t i1, int32_t j1, int32_t out[4]);

/* rd_zc_sprite_cut's answer (the same return, rect and box) from the table;
   thr: rd_zc_thresholds at s's grey and alpha */
int rd_zc_sprite_cut_fast(const RdZcFoot *f, const uint16_t thr[256], const RdZcSprite *s,
                          bool minified, int32_t ox, int32_t oy, int32_t pad, int32_t rect[4],
                          int32_t box[4]);

/* the same answer from the kept cells: a footprint box of a table under a
   rule and grey has its live box at every alpha worked out in one pass, at
   its second asking (rd_zc_fast.c ZcCell), so a command's sprites, which
   differ in alpha alone over a few cells of the image, and the pictures
   after read no footprint */
int rd_zc_sprite_cut_kept(const RdZcFoot *f, const RdZcRule *r, const RdZcSprite *s, bool minified,
                          int32_t ox, int32_t oy, int32_t pad, int32_t rect[4], int32_t box[4]);
/* the least alpha at which rd_zc_live(r, mtc, mta, grey, alpha) holds, 256
   none (the cells' arithmetic) */
uint32_t rd_zc_least_alpha(const RdZcRule *r, uint32_t grey, uint32_t mtc, uint32_t mta);
/* since the start: the sprites answered from a kept cell, those that were not
   (a scan, or the cell worked out), the footprints read */
void rd__zc_box_work(uint64_t *found, uint64_t *made, uint64_t *read);

#define ZC_FOOT_KEPT 8
#define ZC_FOOT_KEPT_BYTES (16u * 1024u * 1024u)

/* the kept tables (the render thread's): image t's, made or found (its
   texels' hash, then its texels, size and wrap compared with those it was
   made from); NULL where it cannot be kept (the caller takes
   rd_zc_sprite_cut) */
const RdZcFoot *rd__zc_foot_of(const RdZcImage *t);
/* the same for a texture whose texels carry a stamp (RdTexRec.texels, given
   once and moved by every change; 0 none): the hash and the compare only at a
   stamp not seen */
const RdZcFoot *rd__zc_foot_of_texels(const RdZcImage *t, uint64_t texels);
/* the bytes of texels hashed for a table since the start */
uint64_t rd__zc_foot_hashed(void);
/* every kept table and copy freed (rd_shutdown: the end, a device rebuild,
   a loss), and the cells */
void rd__zc_foot_drop_all(void);
/* the kept cells' bytes, 0 before the first */
size_t rd__zc_cells_bytes(void);
/* the tables kept now and their bytes (tables and copies) */
void rd__zc_foot_kept(uint32_t *count, size_t *bytes);

/* the tables made, found and put out (the bound) since the last take (the
   10 s figure) */
void rd__zc_foot_take(uint32_t *made, uint32_t *found, uint32_t *out);
/* the same counts, not emptied */
void rd__zc_foot_peek(uint32_t *made, uint32_t *found);

/* ICO_RD_ZC_FAST's words (the tests only, no config key): 1 the table
   (unset too), 0 the reference at every sprite, 2 sabotage */
int rd_zc_fast_env(const char *env);

#ifdef __cplusplus
}
#endif

#endif
