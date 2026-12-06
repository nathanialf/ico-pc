/* rd_present_scene.h: the present from SCENE (port/render/rd_present_scene.c;
 * docs/port/RENDER_POST.md "The present from SCENE (off by default until
 * measured)").
 *
 * Where nothing but the present's box blit reads DISPLAY before DISPLAY is
 * written again, the reduction (list 12's black and textured sprites into
 * DISPLAY) is not drawn: DISPLAY is owed, its texels g(SCENE(x + dx,
 * y + dy)), g the reduction's own per-texel arithmetic (the fades fold's
 * steps, its texture function with the tint), (dx, dy) the whole SCENE
 * texels the reduction's sample lies from its DISPLAY texel.  The present
 * samples SCENE through g instead of DISPLAY (blit.hlsl blit_scene_ps), and
 * any other reader gets DISPLAY drawn on demand from the same SCENE first
 * (the same arithmetic, one texel a pixel by Load): a later replay that
 * reads DISPLAY or draws on SCENE before DISPLAY is drawn again
 * (rd__present_scene_begin), a read of DISPLAY outside a replay
 * (rd__present_scene_readback: the F12 dump, a save state's picture, the
 * tool's PNGs), a present that cannot read SCENE (rd__present_scene_draw).
 *
 * Off by default in v0.11.5 (the picture is not byte for byte the
 * reduction's: the rounding of g comes before the present's filter, not
 * after); the owner decides after the measurement.  ICO_RD_PRESENT_SCENE=0|1
 * (tests and the measurement only: docs/port/TESTING.md) overrides the
 * default; no config key. */
#ifndef PORT_RENDER_RD_PRESENT_SCENE_H
#define PORT_RENDER_RD_PRESENT_SCENE_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

struct Replay;
struct IcoDrawCB; /* shader_consts.h */

/* Why the reduction was drawn (kept), or why DISPLAY was drawn on demand:
 * RdPerfRecord.presentSceneWhy and presentSceneDrawWhy, the 10 s line and
 * rd_replay_tool --stats (rd__present_scene_why_text) */
enum {
    RD_PS_WHY_NONE = 0,   /* taken (not drawn; the present reads SCENE) */
    RD_PS_WHY_OFF,        /* the switch off */
    RD_PS_WHY_DEVICE,     /* no device, or no blit_scene_ps in the shader table */
    RD_PS_WHY_WINDOW,     /* a pass window (the tool's bisect reads targets mid-frame) */
    RD_PS_WHY_SCALE1,     /* the reduction's GS sprite model (scale 1: Original, 1x) */
    RD_PS_WHY_MSAA,       /* the MSAA epoch */
    RD_PS_WHY_UBER,       /* GS state as shader data (the attachment read's twin, no fold) */
    RD_PS_WHY_UPSCALER,   /* an upscaler set (FSR 1.0 at the present, a temporal one) */
    RD_PS_WHY_LAYER,      /* the display layer */
    RD_PS_WHY_CRT,        /* the CRT filter (reads DISPLAY's own lines) */
    RD_PS_WHY_DOWNSAMPLE, /* Downsampling (DISPLAY box-averaged first) */
    RD_PS_WHY_LINES,      /* the present doubles DISPLAY's lines (not full height) */
    RD_PS_WHY_DEPTH,      /* the effects depth (its own blit) */
    RD_PS_WHY_CAPTURE,    /* a capture armed or pending */
    RD_PS_WHY_REDUCE,     /* the present box-averages DISPLAY first (more texels than pixels) */
    RD_PS_WHY_BORDER,     /* the border closed (the reduction's scissor crops DISPLAY) */
    RD_PS_WHY_STRIPS, /* the open border's repeated outer columns (the frame at its exact width) */
    RD_PS_WHY_FORM,   /* the reduction's sprites not in the form g takes */
    RD_PS_WHY_RESAMPLE, /* not one SCENE texel a DISPLAY texel at a whole offset */
    RD_PS_WHY_BARS,     /* the fades fold's bars (their rows' split filter) */
    RD_PS_WHY_AFTER,    /* DISPLAY or SCENE touched after the reduction in the frame */
    /* the exact form's own (rd_reduce_window.h) */
    RD_PS_WHY_SOFT,  /* the softening folded into this replay's reduction (rd_soft_fold.c) */
    RD_PS_WHY_HOLD,  /* a paused scene's take or held replay (rd_hold.c) */
    RD_PS_WHY_FLOAT, /* the reduction's float form not on (rd_reduce_float.c's self-test) */
    RD_PS_WHY_TONE,  /* the colour adjustment (the present's box blit applies it) */
    /* drawn on demand (presentSceneDrawWhy) */
    RD_PS_WHY_READ, /* a later replay reads DISPLAY first (a keep frame, the motion blur's held copy) */
    RD_PS_WHY_SCENE,    /* a later replay draws on SCENE and not DISPLAY again */
    RD_PS_WHY_READBACK, /* a read of DISPLAY outside a replay (F12, a state's picture, the tool) */
    RD_PS_WHY_WINFORM,  /* the present cannot draw the reduction into the window (rd_reduce_window.h
                           RD_RWIN_P_*) */
    RD_PS_WHY_COUNT
};

const char *rd__present_scene_why_text(int why);

/* The switch: the default (the one constant rd_present_scene.c holds) or
 * ICO_RD_PRESENT_SCENE=0|1; its line once ("rd: present from SCENE: off
 * ..." or "on ..."). */
bool rd__present_scene_on(void);
/* Tests: -1 the default and the environment again, 0 off, 1 on. */
void rd__present_scene_force(int mode);
/* rd_core.c, a context's start: no DISPLAY owed from another context (its
 * targets are new) */
void rd__present_scene_init(void);

/* The predicate's inputs (rd__present_scene_plan gathers them from the
 * replay; the tests set them), each true where it keeps the reduction but
 * mapOk, borderOpen and formOk, which are true where they allow it. */
typedef struct RdPresentSceneIn {
    bool on, device, window, scaled, msaa, uber, upscaler, layer;
    bool borderOpen, strips, formOk, mapOk, bars, after;
    bool soft, hold, floatOff, tone; /* the exact form's (rd_reduce_window.h) */
    int presentWhy;                  /* rd__present_scene_present_why (rd_present.c): 0 none */
} RdPresentSceneIn;

/* RD_PS_WHY_NONE when the reduction may go undrawn, else the first reason
 * in the order of the enum. */
int rd__present_scene_why(const RdPresentSceneIn *in);

/* One axis of the reduction's hardware sprite (rd_blur.c
 * rd__blur_screen_fallback's pair after rd__blur_snap_verts, as rd_replay.c
 * convVtx, snapAxis and the exact viewport draw it): corners pa, pb (12.4
 * window coordinates), their texture coordinates ua, ub (12.4 GS texels:
 * uvFixed), the target's pixel 0 at origin16 (12.4), DISPLAY's texels per
 * GS pixel sd and left-out texels od (Full pixel), SCENE's sx and ox, n
 * DISPLAY texels on the axis.  True when every DISPLAY texel's centre is
 * covered and samples the centre of SCENE texel X + *shift (one SCENE texel
 * a DISPLAY texel, a whole offset); false otherwise. */
bool rd__present_scene_axis(int32_t pa, int32_t pb, double ua, double ub, int32_t origin16,
                            double sd, double od, double ss, double os, uint32_t n, int32_t *shift);

/* The reduction one texel a pixel (rd_present_scene.c).
 * rd__reduce_one_texel  the map on both axes (rd__present_scene_axis) of the
 *                      textured sprite v (snapped, rd__blur_snap_verts) from
 *                      sc into d, XYOFFSET centred on a gsW x gsH frame: true
 *                      and the whole offset (*dx, *dy, either may be NULL)
 *                      when every d texel reads one sc texel's centre.  The
 *                      plan (planPair) and the replay's sampler both ask
 *                      this one test
 * rd__reduce_nearest_begin, _end  rd_replay.c doBlurSpriteDraw, around the
 *                      reduction's hardware sprite (gs: no above-1x kernel):
 *                      where rd__reduce_one_texel holds, the sprite's sampler
 *                      is NEAREST, not the GS's LINEAR
 *                      (rd__reduce_nearest_filter, rd_replay.c texSampler).
 *                      Linear at a texel's centre is the texel only where the
 *                      device rounds the neighbour's weight to 0; the Pixel 4
 *                      XL's Adreno 640 gave it 1/256.
 *                      The open border's strips (one U a strip) keep LINEAR
 * rd__reduce_nearest_on  the switch: ICO_RD_REDUCE_NEAREST=0 keeps LINEAR
 *                      (tests only, no config key); on otherwise
 * rd__reduce_nearest_window  inside the window: whether the sprite is read by
 *                      nearest at one texel a pixel, and its whole offset
 *                      (rd_reduce_rows.c, the reduction's DrawCB) */
bool rd__reduce_one_texel(const RdScreenVtx v[2], uint32_t gsW, uint32_t gsH, const RdTargetRec *d,
                          const RdTargetRec *sc, int32_t *dx, int32_t *dy);
bool rd__reduce_nearest_on(void);
void rd__reduce_nearest_begin(const RdStateBlock *st, const RdScreenVtx v[2], bool gs);
void rd__reduce_nearest_end(void);
bool rd__reduce_nearest_window(int32_t *dx, int32_t *dy);
void rd__reduce_nearest_filter(int *mag, int *min);

/* The verdict of a replay's frame on an owed DISPLAY (rd__present_scene_begin):
 * RD_PS_SETTLE_KEEP nothing in it touches DISPLAY or SCENE (the still
 * re-present's empty keep frame: the present reads SCENE again),
 * RD_PS_SETTLE_DROP DISPLAY written whole (the reduction's black sprite
 * over the whole target, a clear of it) before anything reads it,
 * RD_PS_SETTLE_DRAW DISPLAY drawn now (*why RD_PS_WHY_READ: a command
 * reads it first; RD_PS_WHY_SCENE: SCENE drawn and DISPLAY not written
 * again).  disp and scene are the targets' ids. */
enum { RD_PS_SETTLE_KEEP = 0, RD_PS_SETTLE_DROP, RD_PS_SETTLE_DRAW };

int rd__present_scene_settle(const RdFrame *f, int keep, uint32_t disp, uint32_t scene, int *why);

/* The replay's hooks.
 * rd__present_scene_begin  rd_replay.c replayFrame, after the store plan's
 *                      scan, before the new targets' clears: an owed
 *                      DISPLAY settled for this frame (drawn on demand in
 *                      the replay's list when the verdict says so)
 * rd__present_scene_skip   rd_blur_border.c blurPostSprite, after SCENE's
 *                      border repeat: true when the command (the
 *                      reduction's black sprite, then its textured one) is
 *                      not drawn; strips: the open border's columns would
 *                      be drawn after the textured sprite
 * rd__present_scene_readback  rd_replay.c rd__read_target, rd_present.c
 *                      rd_display_probe: DISPLAY (id) drawn on demand
 *                      before it is read */
void rd__present_scene_begin(const RdFrame *f, int keep);
bool rd__present_scene_skip(struct Replay *r, const RdFrame *f, const RdCmd *c, bool strips);
void rd__present_scene_readback(uint32_t id);

/* rd_perf.c rd__perf_pass: a render pass begun on target id.  A pass on
 * the owed DISPLAY in the replay whose reduction was not drawn (a clear of
 * DISPLAY flushed as a pass of its own, any draw into it) keeps the pass
 * the skip was to remove: counted for the 10 s line ("N DISPLAY passes
 * begun after the reduction was not drawn") and its first command logged
 * once */
void rd__present_scene_pass_note(uint32_t id);

/* The present's side (rd_present.c rd__present_record).
 * rd__present_scene_owed      DISPLAY not drawn since the last reduction
 *                             was skipped, its SCENE unchanged
 * rd__present_scene_present_why  rd_present.c: the present's reasons to
 *                             read DISPLAY itself (the CRT filter,
 *                             Downsampling, the doubled lines, the effects
 *                             depth, a capture, the window's reduce); 0 none
 * rd__present_scene_ready     the box blit's pipeline for the output format
 * rd__present_scene_texture   SCENE's texture, made readable in cl
 * rd__present_scene_cb        the box blit's DrawCB fields for
 *                             blit_scene_ps (cb filled as blit() fills it)
 * rd__present_scene_shown     the present drew from SCENE (counted; the
 *                             10 s line)
 * rd__present_scene_draw      DISPLAY drawn from SCENE in cl (why
 *                             RD_PS_WHY_*: the present's reason, or a
 *                             reader's); nothing when not owed.  True when
 *                             it drew; false when nothing was owed or the
 *                             debt was lost (DISPLAY holds an older picture)
 * rd__present_scene_watch_cb  the flicker watch (rd_live_flick.c): true
 *                             when DISPLAY disp is owed from an unchanged
 *                             SCENE, with flick_tiles_ps's DrawCB fields for
 *                             reading SCENE as the present does (blit.hlsl:
 *                             g in col, mode.x, aux0, aux1.yz, the whole
 *                             offset in scale.zw); SCENE then made
 *                             readable by rd__present_scene_texture */
bool rd__present_scene_owed(void);
int rd__present_scene_present_why(void);
bool rd__present_scene_ready(RhiFormat outFmt);
RhiTexture rd__present_scene_texture(RhiCommandList cl);
/* the present's bind group for SCENE's colour (rd__present_scene_texture's)
 * under sampler s (rd__tex_group's) */
RhiBindGroup rd__present_scene_group(RhiTexture color, RhiSampler s);
void rd__present_scene_cb(struct IcoDrawCB *cb, bool tone);
void rd__present_scene_shown(void);
bool rd__present_scene_draw(RhiCommandList cl, int why);
bool rd__present_scene_watch_cb(uint32_t disp, struct IcoDrawCB *cb);
/* the present's shader slot for the debt (RD_FS_BLIT_SCENE) */
int rd__present_scene_fs(void);

/* The exact form (rd_reduce_window.h): the debt planned with the
 * reduction's own arithmetic at one texel a pixel, the present drawing it
 * into the window by reduce_window_ps.
 * rd__present_scene_exact      the form in force: the reduction into the
 *                              window on and the filtered present from
 *                              SCENE (ICO_RD_PRESENT_SCENE) off
 * rd__present_scene_present_fs the present's slot (RD_FS_RWIN in the exact
 *                              form, else RD_FS_BLIT_SCENE)
 * rd__present_scene_window_cb  reduce_window_ps's DrawCB for the present's
 *                              box blit (rd_present.c blit): the debt's g,
 *                              the map of the image's pixel to SCENE's
 *                              texel (rd__rwin_map) from the turn, the
 *                              picture's size, the box, its first source
 *                              column and the mirror */
bool rd__present_scene_exact(void);
int rd__present_scene_present_fs(void);
void rd__present_scene_window_cb(struct IcoDrawCB *cb, uint32_t turns, uint32_t picW, uint32_t picH,
                                 RhiRect box, int32_t u0, bool mirror);

/* rd_present.c: a present of one texel a pixel reads its source nearest
 * (each pixel centre on a texel centre: the texel itself, where a linear
 * filter returns it only when the device rounds the coordinate's float
 * error to a weight of 0).  on 1: the filter left as the settings give it
 * there (the linear read before; the replay tool's --present-linear, for
 * the A/B that holds the two the same bytes), 0: nearest again, -1: no
 * change; returns the presents read linear at one texel a pixel since the
 * start */
uint32_t rd__present_one_linear(int on);

#endif /* PORT_RENDER_RD_PRESENT_SCENE_H */
