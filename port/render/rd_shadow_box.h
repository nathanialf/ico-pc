/* rd_shadow_box.h: the shadow count and composites drawn only over the
 * shadow volumes' box (rd_shadow_box.c; docs/port/WORK_BUFFERS.md "The
 * shadows over the volumes' box").
 *
 * The geometry (pure, the CPU test's): boxes are inclusive GS pixels of a
 * target, after XYOFFSET.  The count's box is the volumes' 12.4 vertices'
 * extent, RD_SB_COUNT_MARGIN GS pixels wider each side; a sprite that samples a source whose
 * texels outside its box are (0, 0, 0, 0) takes, at a destination pixel, a
 * texel of that box only where its UV comes within RD_SB_TEX_MARGIN texels
 * of it (the bilinear taps, the B-spline's, the above-1x snap), so the
 * destination's box is the inverse of the sprite's UV map over that range,
 * RD_SB_PIX_MARGIN pixels wider; a clamped axis whose box reaches an edge
 * takes every UV past it; a repeated axis that reaches an edge (or whose UVs
 * leave the texture) takes every copy of the box a whole number of sizes
 * away that its UVs reach, mapped as one, and their hull (up to
 * RD_SB_WRAP_COPIES copies, else the whole axis).  Before this the whole
 * axis: over the maintainer's dumps (244 frames with a shadow and the
 * three composites) every composite came out the whole picture, the first
 * level's 2:1 sprite reading the count's rows 0..512 of 448 under REPEAT;
 * the copies' hull leaves them 46 % of it on average, 32 % the median (the
 * count's own box, from the volumes' vertices, 25 % on average). */
#ifndef ICO_RD_SHADOW_BOX_H
#define ICO_RD_SHADOW_BOX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd.h"
#include "rhi.h"

struct RdStateBlock;
struct RdCmd;
struct RdFrame;
struct RdTargetRec;
struct RdPerfRecord;

#define RD_SB_TEX_MARGIN 3   /* source texels */
#define RD_SB_PIX_MARGIN 2   /* destination GS pixels */
#define RD_SB_COUNT_MARGIN 4 /* the count's GS pixels about the volumes' vertices */
#define RD_SB_WRAP_COPIES 8  /* a repeated axis's copies of the box mapped at most */

/* inclusive GS pixels; empty: nothing */
typedef struct RdSbBox {
    int32_t x0, y0, x1, y1;
    uint8_t empty;
} RdSbBox;

/* the extent of vertices relative to the origin, in 1/16 GS pixels */
typedef struct RdSbExtent {
    int32_t minX, minY, maxX, maxY;
    uint8_t any;
} RdSbExtent;

/* a vertex (12.4, clamped to 0..0xFFFF as rd_replay.c convVtx clamps it)
 * relative to the origin ox16, oy16 (12.4) into e */
void rd_sb_extent_add(RdSbExtent *e, int32_t x16, int32_t y16, int32_t ox16, int32_t oy16);
/* a triangle's three vertices (12.4, clamped as rd_sb_extent_add clamps
 * them) relative to the origin, clipped to the w x h target
 * RD_SB_COUNT_MARGIN GS pixels wider each side, its clipped polygon's
 * corners (outward to whole 1/16 pixels) into e; false when none of it is
 * inside (nothing added).  A triangle's pixels inside the target are inside
 * its polygon there, so the extent of the clipped triangles bounds the
 * stencil the volumes write inside the target as their vertices' extent
 * does, and is never larger (rd__shadow_box_clip_mode) */
bool rd_sb_extent_add_tri(RdSbExtent *e, const int32_t x16[3], const int32_t y16[3], int32_t ox16,
                          int32_t oy16, uint32_t w, uint32_t h);
/* the count's box of a w x h target: the extent's pixels, RD_SB_COUNT_MARGIN
 * wider each side, clipped to the target */
RdSbBox rd_sb_count_box(const RdSbExtent *e, uint32_t w, uint32_t h);
/* one axis of a sprite from xa to xb (destination GS pixels) with UVs ua to
 * ub (source texels) over a source of size texels whose box on the axis is
 * b0..b1: the destination pixels *d0..*d1 that may take a texel of it;
 * false when none */
bool rd_sb_map_axis(float xa, float xb, float ua, float ub, int32_t b0, int32_t b1, uint32_t size,
                    bool repeat, int32_t *d0, int32_t *d1);
/* a sprite's two vertices (12.4 positions, uvFixed 12.4 UVs) plus the UV
 * offset in texels, the origin, the source's box and size, its wrap: the
 * destination box (unclipped; empty when it takes none) */
RdSbBox rd_sb_map_sprite(const RdScreenVtx *a, const RdScreenVtx *b, float uOff, float vOff,
                         int32_t ox16, int32_t oy16, const RdSbBox *src, uint32_t sw, uint32_t sh,
                         bool repS, bool repT);
/* rd_sb_map_axis with each copy of a repeated axis its own interval
 * (rd_shadow_rects.c): the intervals iv[0..n) (inclusive destination
 * pixels), n returned (0: none); their hull is rd_sb_map_axis's interval;
 * more than max copies, or more than RD_SB_WRAP_COPIES: the hull alone */
unsigned rd_sb_map_axis_n(float xa, float xb, float ua, float ub, int32_t b0, int32_t b1,
                          uint32_t size, bool repeat, int32_t (*iv)[2], unsigned max);
/* rd_sb_map_sprite by rd_sb_map_axis_n: a box a pair of the axes' intervals
 * (unclipped), the count returned; more than max: rd_sb_map_sprite's hull
 * alone */
unsigned rd_sb_map_sprite_n(const RdScreenVtx *a, const RdScreenVtx *b, float uOff, float vOff,
                            int32_t ox16, int32_t oy16, const RdSbBox *src, uint32_t sw,
                            uint32_t sh, bool repS, bool repT, RdSbBox *out, unsigned max);
/* whether the sprite a..b covers every pixel of a w x h target (the GS's
 * rule: pixel p when ceil(x0) <= p < ceil(x1)) */
bool rd_sb_covers(const RdScreenVtx *a, const RdScreenVtx *b, int32_t ox16, int32_t oy16,
                  uint32_t w, uint32_t h);
RdSbBox rd_sb_union(RdSbBox a, RdSbBox b);
RdSbBox rd_sb_clip(RdSbBox a, uint32_t w, uint32_t h);

/* why a count or a composite was drawn whole (RdPerfRecord.shadowBoxWhy) */
enum {
    RD_SB_WHY_OFF = 0, /* ICO_RD_SHADOW_BOX=0 */
    RD_SB_WHY_SEVEN,   /* the count by the seven draws */
    RD_SB_WHY_MSAA,    /* the count in the MSAA epoch */
    RD_SB_WHY_WINDOW,  /* no reset this replay, or strips of another size or a scale under 1 */
    RD_SB_WHY_CHAIN,   /* the source holds no box (another write since, not drawn) */
    RD_SB_WHY_FORM,    /* the draw's form (alpha test, TCC, TFX, Z write, STQ, prim) */
    RD_SB_WHY_COUNT
};

_Static_assert(RD_SB_WHY_COUNT <= RD_SHADOW_BOX_WHYS, "rd.h RD_SHADOW_BOX_WHYS");

/* ------------------------------------------- the scan (rd_store_plan.c) */
bool rd__shadow_box_scan_begin(const struct RdFrame *f);
void rd__shadow_box_scan_cmd(const struct RdFrame *f, const struct RdCmd *c,
                             const struct RdStateBlock *st, bool state, uint32_t ord);
void rd__shadow_box_scan_end(void);
/* the role the scan gave ordinal ord (the tests): 0 none, 1 the count's
 * resolve, 2 a level, 3 a composite, 4 drawn whole; *src its source */
int rd__shadow_box_role(uint32_t ord, uint32_t *src);

/* --------------------------------------------- the replay (rd_replay.c) */
/* doShadowReset: a count begins on colour target color */
void rd__shadow_box_reset(uint32_t color);
/* doShadowStripIn: the strip's vertices before conversion (RD_SHADOW_TRIS:
 * n RdScreenVtx; the float strip: n XYZW floats), under the state st */
void rd__shadow_box_strip_v(const RdScreenVtx *v, uint32_t n, const struct RdStateBlock *st);
void rd__shadow_box_strip_f(const float (*fv)[4], uint32_t n, const struct RdStateBlock *st);
/* rd_shadow_one.c rd__shadow_one_draw, before its pass: true with *sc (the
 * count target's GS pixels; w 0 when the box is empty) when the count may
 * be drawn over its box with the colour cleared to 0 */
bool rd__shadow_box_count_area(const struct RdTargetRec *tc, RhiRect *sc);
/* shadowCountOne after the one draw (done) / doShadowResolve's seven draws
 * or MSAA (whole) for count target color */
void rd__shadow_box_count_done(uint32_t color);
void rd__shadow_box_count_whole(uint32_t color, bool msaa);
/* doScreen, after the DATE area: true with *rect (texels of the draw's
 * target; w 0: nothing to draw) for a composite over its box */
bool rd__shadow_box_screen(const struct RdStateBlock *st, const struct RdCmd *c,
                           const RdScreenVtx *v, uint32_t n, RhiRect *rect);
/* doScreen after bindDrawEx: the draw's scissor before the box, and after
 * it (NULL: not boxed); a level's box is kept here, once drawn */
void rd__shadow_box_drawn(const RhiRect *all, const RhiRect *boxed);

/* the shadow tiles (rd_shadow_tile.c): true with *src (the level target)
 * when the draw at the current ordinal is a composite over a box that is
 * not empty (rd__shadow_box_screen found it); and the levels the
 * composites at ordinals from fromOrd on read whose box their producer drew
 * this replay (at most max into out, the count returned) */
bool rd__shadow_box_composite(uint32_t *src);
/* the one-pass blend's shadow composites (rd_onepass_comp.c): true with
 * *hi, the largest As the composite at the current ordinal can write
 * (rd_date_one.h rd_date_one_alpha of its level's bound and its vertices'
 * largest; 255 once a level or composite of this replay came brighter than
 * the scan read), when rd__shadow_box_screen named that command a
 * composite, boxed or not */
bool rd__shadow_box_comp_alpha(uint32_t *hi);
unsigned rd__shadow_box_composite_sources(uint32_t fromOrd, uint32_t *out, unsigned max);

/* The empty composites (rd_no_volume.c rd__no_volume_skip, at the top of
 * doScreen): true, counted (RdPerfRecord.emptySkipped), when the command
 * being replayed is a composite whose level's box this replay is empty, so
 * that doScreen would draw nothing (its scissor empty): the caller skips it
 * whole, its DATE snapshot or stencil set-up with it.  The mode:
 * ICO_RD_EMPTY_SKIP=0|1 (the tests), 1 by default */
bool rd__shadow_box_empty_skip(const struct RdStateBlock *st);
int rd__shadow_box_empty_mode(void);
/* the tests: 0 off, 1 on, -1 the switch's own */
void rd__shadow_box_empty_force(int mode);

/* ------------------------------------------------------------ the lines */
void rd__shadow_box_pop(const struct RdPerfRecord *rec);
void rd__shadow_box_text(char *out, size_t size, size_t *at);
void rd__shadow_box_stats(const struct RdPerfRecord *rec, char *out, size_t size);
/* --stats: "shadow clip on|off|sabotage: the last count's box A GS pixels, the
 * volumes' vertices' B" */
void rd__shadow_box_clip_stats(char *out, size_t size);

/* The count's box from the volumes' triangles clipped to the picture
 * (rd_sb_extent_add_tri), not their vertices' extent: the same bytes (the
 * stencil outside every triangle's part inside the target is the reset's
 * 0, as outside the vertices' extent), a box no larger.  On the rc47
 * frames of the Pixel 4 XL (build-host's SHADOW5 model over the dumps): the
 * hall at stage 45 68.4 % of the picture to 28.5 %, the title's dark
 * picture 100 % to 80.8 %, the lamps picture with a volume 87.9 % to 79.8
 * %, the rest unchanged (a volume reaching past an edge is what it cuts).
 * Defaults: on in a release candidate (ICO_RC_TOOLS), off in a release;
 * ICO_RD_SHADOW_CLIP=0|1 (the tests' word, no config key); the rc bench's
 * row draws the other way (rd_bench.c RD_BENCH_S_SB_CLIP). */
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_SB_CLIP_DEFAULT 1
#else
#define RD_SB_CLIP_DEFAULT 0
#endif
/* 1 on, 0 off, 2 the sabotage (on, then the count's box cut at the target's
 * middle column: the A/B's twin must see the picture change): the bench's
 * force, else ICO_RD_SHADOW_CLIP, else the default; read at each shadow
 * reset */
int rd__shadow_box_clip_mode(void);
/* ICO_RD_SHADOW_CLIP: -1 unset, 0, 1, 2 (sabotage) */
int rd__shadow_box_clip_env(void);
/* the bench: 0 off, 1 on, -1 back */
void rd__shadow_box_clip_force(int on);

#endif
