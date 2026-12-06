/* rd_reduce_window.h: the reduction drawn straight into the window's image,
 * one full-size pass fewer a picture (port/render/rd_reduce_window.c;
 * docs/port/RENDER_PERF_4.md "The reduction into the window").
 *
 * Today a picture ends with two full-size passes: the reduction (list 12's
 * black and textured sprites, SCENE into DISPLAY: 16.7 MB stored at the
 * Pixel 4 XL's 3042 x 1440) and the present (DISPLAY drawn into the window's
 * image with the port's overlay, one texel a pixel, turned into a
 * pre-rotated swapchain in the same pass).  Where only the present reads
 * DISPLAY before DISPLAY is written again, the reduction's pass is not
 * begun and the present's box blit is replaced, in the present's own pass,
 * by one draw that stores at each pixel what the reduction would have
 * stored at the DISPLAY texel the box blit reads there
 * (port/shaders/reduce_window.hlsl reduce_window_ps: the reduction's float
 * arithmetic on SCENE's texel at a whole offset, by Load).  The same number
 * of draws as today's present, the overlay and the deferred text after it
 * in the same pass; DISPLAY is not produced on that picture.
 *
 * DISPLAY's other readers are served by rd_present_scene.c's owed DISPLAY,
 * which this unit drives (its "exact form"): a replay that reads DISPLAY
 * first or draws on SCENE first (a keep frame's KEEP sprite, the motion
 * blur's DISPLAY, the interpolation's held copy, the water's block, any
 * replay that draws on SCENE), a read of DISPLAY outside a replay (the F12
 * dump, a save state's picture, the bench's picture check, the tools'
 * PNGs), a present that cannot take this form (below) get DISPLAY drawn
 * first from the same SCENE by blit_scene_ps's Load form (the reduction's
 * bytes); an in-between present of the same picture (no replay since)
 * draws from SCENE again.  Only on those pictures is a reduction's pass
 * drawn, as today.
 *
 * Exact: the box blit is one texel a pixel, nearest, so the texel under a
 * pixel is an integer map of the pixel (rd__rwin_map: the turn undone, the
 * box's place, the source crop and the mirror; held against the box blit's
 * own interpolated position by rd_reduce_window_test), and the reduction's
 * texel there is g(SCENE(q)) with q a whole offset from it, g the
 * reduction's float form (reduce_float.hlsli, held to sprite_ps on the
 * device by rd_reduce_float.c's start-up self-test, which this unit
 * requires).  So every presented byte is the one the two passes give.
 *
 * Where (the replay's side, rd_present_scene.c planPair in the exact form,
 * each refusal counted in the present from SCENE's 10 s line): the present
 * from SCENE's own conditions but for the tint (any flat tint; MODULATE
 * with TCC, or DECAL with TCC), and the reduction's float form on, the
 * softening not folded into this replay's reduction (rd_soft_fold.c), not a
 * paused scene's held replay (rd_hold.c), no colour adjustment.  The
 * present's side (rd__rwin_present_why, counted in this unit's 10 s line):
 * nothing but the box blit reads DISPLAY (the CRT filter, Downsampling, the
 * doubled lines, the effects depth, FSR 1.0, a capture, the box average),
 * the box blit one texel a pixel at whole texels and rows, no colour
 * adjustment, the pipeline made.
 *
 * Switch: RD_REDUCE_WINDOW_DEFAULT (on: exact); ICO_RD_REDUCE_WINDOW=0|1|
 * sabotage (the tests only, no config key; sabotage moves the map one
 * SCENE texel to the right, so the A/B must see the picture move); off for
 * a start after a lost one (ICO_LOSS_ROW); the rc bench's rows force it
 * either way.  ICO_RD_PRESENT_SCENE=1 (the filtered present from SCENE)
 * takes precedence over it. */
#ifndef PORT_RENDER_RD_REDUCE_WINDOW_H
#define PORT_RENDER_RD_REDUCE_WINDOW_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB; /* shader_consts.h */

#ifndef RD_REDUCE_WINDOW_DEFAULT
#define RD_REDUCE_WINDOW_DEFAULT 1
#endif

#define RD_RWIN_MODULE "reduce_window_ps"

/* why a present with an owed DISPLAY drew DISPLAY first (from SCENE, the
 * reduction's bytes) and then its box blit as today (rd__rwin_present_why) */
enum {
    RD_RWIN_P_TAKEN = 0, /* the reduction drawn into the window */
    RD_RWIN_P_PRESENT,   /* the present reads DISPLAY itself (the CRT filter, Downsampling, the
                            doubled lines, the effects depth, FSR 1.0, a capture, the box average) */
    RD_RWIN_P_SCALED,    /* the box blit not one texel a pixel */
    RD_RWIN_P_WHOLE,     /* the box blit's source window not at whole texels and rows */
    RD_RWIN_P_TONE,      /* the colour adjustment */
    RD_RWIN_P_PIPE,      /* reduce_window_ps's pipeline not made for the image's format */
    RD_RWIN_P_COUNT
};

/* one present's facts (rd_present.c) */
typedef struct RdRwinPresent {
    int presentWhy; /* rd__present_scene_present_why: 0 none */
    bool oneTexel;  /* every output pixel one source texel, read nearest */
    bool whole;     /* the source window at whole texels (u0) and every row (sh = box.h) */
    bool tone;      /* the colour adjustment in the box blit */
    bool pipe;      /* reduce_window_ps's pipeline for the output format */
} RdRwinPresent;

/* the reason (RD_RWIN_P_*) this present keeps DISPLAY, or RD_RWIN_P_TAKEN
 * (pure; the order of the enum) */
int rd__rwin_present_why(const RdRwinPresent *p);
const char *rd__rwin_present_text(int why);

/* The map (pure): the box blit's texel under each pixel of the image, then
 * the reduction's SCENE texel.  turns the quarter turns of the image
 * (rd_prerotate.c's table; 0 upright), picW x picH the picture before the
 * turn, box the box blit's box in the picture, u0 its first source column
 * (a whole texel: snapWindow), the source rows 0 .. box.h - 1 one a row,
 * mirror its columns right to left (u0 + box.w - 1 first), (dx, dy) the
 * reduction's whole offset.  SCENE texel q of image pixel (X, Y):
 *   q.x = ax X + bx Y + cx,  q.y = ay X + by Y + cy
 * (every coefficient -1, 0 or 1 but the constants), before the clamp to
 * SCENE.  False for turns above 3 or an empty box. */
typedef struct RdRwinMap {
    int32_t ax, bx, cx, ay, by, cy;
} RdRwinMap;

bool rd__rwin_map(uint32_t turns, uint32_t picW, uint32_t picH, RhiRect box, int32_t u0,
                  bool mirror, int32_t dx, int32_t dy, RdRwinMap *out);
/* the map's DrawCB words for reduce_window_ps: param = (ax, bx, ay, by),
 * scale.xy = (cx, cy) */
void rd__rwin_map_cb(const RdRwinMap *m, struct IcoDrawCB *cb);

/* ICO_RD_REDUCE_WINDOW's words: -1 unset, 0, 1, 2 sabotage (env NULL: the
 * process's) */
int rd__rwin_env(const char *env);
/* the switch: the bench's force, the env, else the default; never on a
 * start after a lost one unless the env asks; its line once */
bool rd__rwin_on(void);
/* the sabotage word (the map moved one SCENE texel right) */
bool rd__rwin_sabotage(void);
/* the rc bench's rows: -1 none, 0 off, 1 on */
void rd__rwin_force(int v);
int rd__rwin_forced(void);
/* the module made (rd_lamps.c's init beside the reduction's float form) */
void rd__rwin_init(void);
void rd__rwin_shutdown(void);
/* the module's slot (RD_FS_RWIN) when made, -1 otherwise */
int rd__rwin_fs(void);
/* the start-up set: its pipelines on both outputs where it is on */
uint32_t rd__rwin_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);

/* counts: a present that drew the reduction into the window, or kept
 * DISPLAY (why), and a reduction the replay left undrawn under the exact
 * form; the bench's off row counts the reductions it would have left
 * (rd__rwin_would) */
void rd__rwin_present_note(int why, uint32_t w, uint32_t h, uint32_t turns);
void rd__rwin_skip_note(void);
void rd__rwin_would(void);
/* the 10 s line (rd_lamps.c) */
void rd__rwin_line(void);
/* --stats: the run's counts ("reduce window on|off: ...") into out */
void rd__rwin_stats(char *out, unsigned cap);

#ifdef __cplusplus
}
#endif

#endif /* PORT_RENDER_RD_REDUCE_WINDOW_H */
