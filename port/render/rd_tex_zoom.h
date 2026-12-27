/* rd_tex_zoom.h: the view's zoom in the level a mipmapped texture is drawn
 * at (docs/port/DIVERGENCES.md VD-40, docs/port/RENDER.md "Textures").
 *
 * The GS picks a texture's level from Q = 1 / w, the distance to the
 * camera's plane, and TEX1's K; the zoom scales X and Y alone, so a wall
 * seen through a 296 % zoom is drawn at the level of its distance, enlarged.
 * The North American disc and the August 2001 preview answer that in the
 * game: at every camera they set (gsb_SetVSMatrix) each texture's K becomes
 * K * lv / 80, lv 80 times the zoom (ico2/seki/src/Texture.c
 * tex_UpdateMipMapLevel).  The other discs leave K as the texture's record
 * has it.  Here the same rule is applied for them where the renderer
 * records TEX1, so the level is the one those two games pick.
 *
 * In the Original preset alone (its four rows the PS2's): the others take
 * no level from TEX1 but for the textures whose levels are pictures of
 * their own (rdtex_store_levels), and keep those as the disc has them.
 *
 * The zoom is what those games pass: the stage's view scale times
 * gsb_SetZoom's zoom times the camera's R2 and scripted zoom, for every
 * camera (play, cutscene, reflections); a camera's own field of view and
 * photo mode's zoom are in the projection's distance, not in it.
 *
 * A picture between two ticks is drawn through a projection between
 * theirs, so its K is the one of the zoom between theirs, on every disc. */
#ifndef PORT_RENDER_RD_TEX_ZOOM_H
#define PORT_RENDER_RD_TEX_ZOOM_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "rd_state.h"

struct RdFrame;
struct RdCamera;

/* K under a zoom of percent: the games' own arithmetic (gsb_SetVSMatrix's
 * argument from the whole product of its percents, tex_UpdateMipMapLevel's
 * k * lv / 80, cut to a whole sixteenth); held inside TEX1's 12-bit field */
static inline int32_t rd_tex_zoom_k(int32_t k, float percent)
{
    const float lv = percent * 100.0f * 512.0f / 640.0f / 100.0f;
    const float z = (float)k * lv / 80.0f;
    return z <= -2048.0f ? -2048 : z >= 2047.0f ? 2047 : (int32_t)z;
}

/* the packed TEX1 fields (rd_tex1_lod) with K k */
static inline uint32_t rd_tex1_with_k(uint32_t p, int32_t k)
{
    return (p & ~(0xFFFu << 16)) | (((uint32_t)k & 0xFFFu) << 16);
}

/* The zoom in percent of the camera whose vsParam[0] is vs0 at projection
 * distance d under a stage's view scale of scale percent: gsb_SetVSMatrix
 * gives vs0 = percent / 100 * d * 512 / 640.  The rest of the zoom, the
 * camera's and gsb_SetZoom's, is a whole percent, so a value within the
 * float division's error of one is that one (true returned): 100 % is 100
 * exactly.  100 for a camera without a distance. */
static inline bool rd_tex_zoom_percent(float vs0, float d, int scale, float *percent)
{
    *percent = 100.0f;
    if (!(vs0 > 0.0f) || !(d > 0.0f) || !isfinite(vs0) || !isfinite(d)) {
        return false;
    }
    const double p = (double)vs0 * 125.0 / (double)d;
    const double s = scale > 0 ? (double)scale : 100.0;
    const double per = p * 100.0 / s, r = floor(per + 0.5);
    const bool whole = fabs(per - r) <= per * 1.0e-6;
    *percent = (float)(whole ? r * s / 100.0 : p);
    return whole;
}

/* the zoom the K recorded now carries (percent), which a frame starts with */
float rd__tex_zoom_now(void);
/* rd_set_camera: asks the game's side (rd_set_tex_zoom_fn); then the same */
float rd__tex_zoom_camera(const struct RdCamera *cam);
/* the packed TEX1 fields as a draw records them: K scaled by the zoom in
 * force, unless the disc's own code has done it */
uint32_t rd__tex_zoom_record(uint32_t tex1Lod);
/* the fields recorded under a zoom of from percent, in a picture drawn
 * under to percent */
uint32_t rd__tex_zoom_between(uint32_t tex1Lod, float from, float to);
/* out, a copy of cur's commands, drawn t of the way from prev to cur: its
 * TEX1 fields at the zoom between the two, which it returns; nothing
 * touched while the two are the same */
float rd__tex_zoom_blend(struct RdFrame *out, const struct RdFrame *prev, const struct RdFrame *cur,
                         float t);

#endif
