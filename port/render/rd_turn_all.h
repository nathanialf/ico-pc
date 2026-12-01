/* rd_turn_all.h: the present drawn turned in one pass, the scaled box blit
 * and the overlay too (port/render/rd_turn_all.c; docs/port/RENDER_PERF.md,
 * "The present drawn turned in one pass").
 *
 * On a turned swapchain (rd_prerotate.c: every Android phone held sideways)
 * the present draws its picture upright into a texture of the window's size
 * and one more full-window pass turns it into the swapchain image (on the
 * Pixel 4 XL 3040 x 1440: 17.5 MB written and read again a picture).
 * rd_turn_fold.c draws the box blit turned into the image itself, but only
 * where it is exact: it refuses (rd__turn_fold_why) a box blit that is not
 * one texel a pixel (RD_TF_SCALED: every Enhanced window whose scene is not
 * the window's size, every 1x present) and any present that draws the
 * port's overlay or the deferred text (RD_TF_OVERLAY: the touch controls,
 * drawn in every picture of play on a phone), so on a phone it never folds.
 * This takes both away, held to a measured "looks the same" gate:
 *
 *   - the box blit scaled: blit_vs turns its source position by aux1.w (the
 *     turn fold's mechanism); a linear tap's weight comes from a position
 *     the GPU interpolates over other vertices once turned, so a byte may
 *     move by one level where the position lies within the interpolator's
 *     rounding of a 1/256 step (PIXPASS R2.3);
 *   - the overlay and the deferred text: each batch's vertices, expanded as
 *     before (rd_replay.c rd__overlay_draw), turned in 12.4 by the picture's
 *     size (a quarter turn maps the pixel (x, y) to the image's
 *     (h - 1 - y, x), rd__turn_rect's table), the viewport, the scissors and
 *     FrameCB the image's.  A rotation keeps every triangle's colours and
 *     texture coordinates; what can move: the interpolator's last bit (one
 *     level), and a pixel centre exactly on an edge (a 12.4 coordinate at a
 *     half pixel), which the top-left fill rule gives to the other side
 *     once turned: a line one pixel wide along that edge.  For a sprite's
 *     edges (axis-aligned) that is undone by the measured rule's nudge
 *     (rd__turn_all_frame, below), the texture coordinates taken back by it
 *     (rd__turn_all_shift_attrs); a slanted edge's tie can still move.
 *
 * The gate (rd__turn_all_gate, pure; the same numbers as the A/B test's
 * tools/png_dirs_diff.py --gate): a pixel's difference is its largest
 * channel difference; at most RD_TA_GATE_LEVELS; beyond it ("wide": the
 * fill rule's lines) at most RD_TA_GATE_WIDE_PPM of the picture or
 * RD_TA_GATE_WIDE_MIN pixels, never a 2 x 2 block; every differing pixel at
 * most RD_TA_GATE_ANY_PPM or RD_TA_GATE_ANY_MIN pixels.  The start-up self-test draws a scaled pattern
 * (linear and nearest, mirrored, two ratios) and overlay sprites at whole
 * and fractional 12.4 corners both ways for each quarter turn and holds
 * them to it.
 *
 * Refused (the turn pass kept, counted by reason): the CRT filter, the
 * effects depth, the box blit from SCENE, a capture, a shot or the icon
 * hold, the overlay laid out on the CRT filter's grid, a vertex the turn
 * would put outside the 12.4 range, the image's format not the self-test's.
 *
 * Where: on by default in a release candidate (ICO_RC_TOOLS) on every
 * device with a turned swapchain, behind its self-test; in a release where
 * the device table's TURN_ALL says so (no row sets it); off for a start
 * after a lost one (ICO_LOSS_ROW).  ICO_RD_TURN_ALL=0|1|sabotage is the
 * tests' switch (sabotage turns the self-test's overlay one quarter too far,
 * so it must refuse). */
#ifndef PORT_RENDER_RD_TURN_ALL_H
#define PORT_RENDER_RD_TURN_ALL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"
#include "rd_turn_fold.h"
#include "../shaders/shader_consts.h" /* IcoSpriteVertex (port/shaders: not on every includer's path) */

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_TURN_ALL_RC_DEFAULT 1
#else
#define RD_TURN_ALL_RC_DEFAULT 0
#endif

/* the gate */
#define RD_TA_GATE_LEVELS 1u
#define RD_TA_GATE_WIDE_PPM 500u
#define RD_TA_GATE_WIDE_MIN 64u
#define RD_TA_GATE_ANY_PPM 2000u
/* the self-test's small pictures: at least this many may differ (a fill-rule
 * line across its 48 x 30 picture is 2 % of it; at a window's size the share
 * bounds it) */
#define RD_TA_GATE_ANY_MIN 128u

/* why a present keeps the turn pass under this path */
enum {
    RD_TA_FOLD = 0, /* drawn turned in one pass */
    RD_TA_OFF,      /* off (the switch, the default, the self-test, the loss ladder) */
    RD_TA_CRT,      /* the CRT filter draws the picture */
    RD_TA_DEPTH,    /* the effects depth's blit */
    RD_TA_SCENE,    /* the box blit from SCENE */
    RD_TA_CAPTURE,  /* a capture, a shot or the icon hold */
    RD_TA_FORMAT,   /* the image's format not the self-test's */
    RD_TA_GRID,     /* the overlay laid out on the CRT filter's grid */
    RD_TA_RANGE,    /* an overlay vertex the turn would put outside 12.4's range */
    RD_TA_COUNT
};

/* the reason (RD_TA_*) for a present with these facts (pure): fp the turn
 * fold's facts (oneToOne and batches are not reasons here), grid the
 * overlay on the CRT filter's grid, rangeOk every overlay vertex turnable */
int rd__turn_all_why(const RdTurnFoldPresent *fp, bool grid, bool rangeOk);
const char *rd__turn_all_words(int why);

/* a 12.4 point (x, y) of a picture w x h pixels turned turns quarter turns
 * clockwise into the image (pure): false where the result leaves 0..65535 */
bool rd__turn_xy16(uint32_t turns, uint32_t w, uint32_t h, int32_t x, int32_t y, int32_t *ox,
                   int32_t *oy);
/* every point of v[0..n) turnable (pure) */
bool rd__turn_all_range_ok(const RdScreenVtx *v, uint32_t n, uint32_t turns, uint32_t w,
                           uint32_t h);

/* The fill rule's ties.  A pixel centre exactly on a sprite's edge (a 12.4
 * corner at a half pixel under the overlay's FrameCB) is covered on one
 * side of each axis only: the device's rule decides which, in framebuffer
 * axes.  A turn reverses one axis (90, 270) or both (180), so the turned
 * sprite's tie went to the other side: one pixel line lost and one gained
 * a tied axis, for every overlay sprite on half pixels (the self-test's
 * sprite at four half-pixel edges: 72 pixels at 180 degrees, the one at
 * one: 13; 85 of its 1440 pixels, past RD_TA_GATE_WIDE_MIN).  The turned
 * overlay's FrameCB therefore moves the drawing by RD_TA_NUDGE (in pixels,
 * under the 1/16 grid's step so no other edge crosses a centre) along an
 * image axis whose rule would give the tie the other side, toward the side
 * the upright picture gave it: every sprite edge then covers the pixels the
 * turn pass shows.  lx, ly: the device covers a tie at the left (top) edge
 * and not at the right (bottom), measured by the self-test (rd__turn_all_selftest:
 * an opaque sprite at half-pixel corners into a small target).  Needs the
 * device's sub-pixel snap finer than 1/16 (RD_TA_NUDGE is 1/32: 5 bits;
 * Vulkan's limit is at least 4, every device the port knows reports 8):
 * where it is not, the self-test fails and the path stays off. */
#define RD_TA_NUDGE (1.0f / 32.0f)
/* the nudge (pixels, image axes) for turns quarter turns under the rule
 * (lx, ly) (pure): 0, +RD_TA_NUDGE or -RD_TA_NUDGE each */
void rd__turn_all_nudge(uint32_t turns, bool lx, bool ly, float *nx, float *ny);
/* the overlay's FrameCB for an image iw x ih drawn turns quarter turns:
 * rd__frame_group(iw, ih, 0.5, 0.5), the origin less the measured rule's
 * nudge where turns is not 0 */
RdUniform rd__turn_all_frame(uint32_t turns, uint32_t iw, uint32_t ih);

/* the overlay's turn for rd_replay.c rd__overlay_draw: set by the present
 * around the batches it draws into the turned image, 0 turns otherwise */
void rd__turn_all_overlay_set(uint32_t turns, uint32_t w, uint32_t h);
/* rd__overlay_draw: the expanded vertices (topo RD_PRIM_TRIANGLES or
 * RD_PRIM_LINES, expand's) turned in place when set, their texture
 * coordinates taken back by the nudge (rd__turn_all_shift_attrs) */
void rd__turn_all_overlay_apply(IcoSpriteVertex *v, uint32_t n, uint8_t topo);
/* The nudge moves a primitive's vertices by (nx, ny) pixels, and with them
 * the place its interpolated texture coordinates take at each pixel centre:
 * a linear tap 1/32 texel off, which on a sharp textured edge (the overlay's
 * buttons, the deferred text) is several levels.  Each triangle's (each
 * line's, along it) u and v are moved by their plane's change over
 * (nx, ny), so at every pixel centre they read what the unmoved primitive
 * gave (pure; colours, 8 bits a vertex, are not moved: a gouraud overlay
 * changes by its gradient over 1/32 pixel, under a level for any gradient
 * under 32 levels a pixel) */
void rd__turn_all_shift_attrs(IcoSpriteVertex *v, uint32_t n, uint8_t topo, float nx, float ny);

typedef struct RdTurnAllGate {
    uint32_t pixels, differ, wide, largest;
    bool block; /* a 2 x 2 block of wide pixels */
    bool holds;
} RdTurnAllGate;

/* the gate over two w x h RGBA8 images, rows pitchA and pitchB bytes (pure) */
void rd__turn_all_gate(const uint8_t *a, size_t pitchA, const uint8_t *b, size_t pitchB, uint32_t w,
                       uint32_t h, RdTurnAllGate *g);

/* mode */
int rd__turn_all_env(void); /* ICO_RD_TURN_ALL: -1 unset, 0, 1, 2 sabotage */
bool rd__turn_all_asked(void);
bool rd__turn_all_on(void);     /* asked and the self-test passed (or the bench's force) */
void rd__turn_all_force(int v); /* the rc bench: 0 off, 1 on, -1 back */
int rd__turn_all_test_state(const char **words); /* -1 not run, 0 failed, 1 passed */
RhiFormat rd__turn_all_format(void);
/* the start-up self-test (rd_fog_path.c rd_fog_selftest's first run; the
 * tool where ICO_RD_TURN_ALL is set) */
bool rd__turn_all_selftest(void);

/* a present on a turned image: why (RD_TA_*), scaled the box blit not one
 * texel a pixel, overlay batches drawn; its line once a reason, the counts */
void rd__turn_all_note(int why, bool scaled, uint32_t batches, uint32_t w, uint32_t h);
/* this run's counts (the tool's --stats) */
void rd__turn_all_counts(uint64_t *folded, uint64_t *kept, int *lastWhy);
/* the 10 s line (rd_lamps.c rd_lamps_line) and its text (pure) */
void rd__turn_all_line(void);
int rd__turn_all_line_text(char *buf, size_t n, uint64_t folded, uint64_t scaled, uint64_t overlay,
                           const uint64_t why[RD_TA_COUNT], uint32_t w, uint32_t h);

#endif
