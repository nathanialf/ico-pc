/* rd_tex_zoom.h: the view's zoom in the level a mipmapped texture is drawn
 * at (docs/port/DIVERGENCES.md VD-40, docs/port/RENDER.md "Textures").
 *
 * The GS picks a texture's level from Q = 1 / w, the distance to the
 * camera's plane, and TEX1's K; the zoom scales X and Y alone, so a wall
 * seen through a 296 % zoom is drawn at the level of its distance, enlarged.
 * The North American disc and the August 2001 preview answer that in the
 * game: at every camera they set (gsb_SetVSMatrix) each texture's K becomes
 * K * lv / 80, lv 80 times the stage's view scale times the zoom
 * (ico2/seki/src/Texture.c tex_UpdateMipMapLevel).  The other discs leave K
 * as the texture's record has it.
 *
 * For those the port scales K itself, by less than that code does:
 *   - by the zoom alone: gsb_SetZoom's times the camera's R2 and scripted
 *     zoom, for every camera (play, cutscene, reflections), without the
 *     stage's view scale (110 to 128 % in seven stage records), so a view
 *     that is not zoomed keeps every bit of TEX1 in every stage.  A
 *     camera's own field of view and photo mode's zoom are in the
 *     projection's distance, in neither product;
 *   - not for a texture whose levels are pictures of their own
 *     (RdTexRec.gsLevels above 1 without gsReduced: the mist, the light
 *     shafts): their base is dark and the smaller levels bright, so a finer
 *     level would take them out of the picture, which those discs draw
 *     zoomed as unzoomed;
 *   - in the Original preset alone (its four rows the PS2's): the others
 *     take no level from TEX1 but for those same textures.
 * TEX1 is recorded before its texture is bound, so the command holds the
 * disc's K and the zoom until the frame closes, where a pass in the
 * replay's order knows each draw's texture (rd__tex_zoom_close).
 *
 * A picture between two ticks is drawn through a projection between
 * theirs, so a K that follows the zoom is the one of the zoom between
 * theirs, on every disc. */
#ifndef PORT_RENDER_RD_TEX_ZOOM_H
#define PORT_RENDER_RD_TEX_ZOOM_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "rd_state.h"

struct RdFrame;
struct RdCamera;
struct RdCmd;
struct RdStateBlock;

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
 * gives vs0 = percent / 100 * d * 512 / 640.  *percent: the whole product,
 * which the North American code scales K by; *alone: without the stage's
 * view scale, the camera's and gsb_SetZoom's, which the port scales by.
 * That rest is a whole percent, so a value within the float division's
 * error of one is that one (true returned): an unzoomed view is 100
 * exactly under any view scale.  100 for a camera without a distance. */
static inline bool rd_tex_zoom_percent(float vs0, float d, int scale, float *percent, float *alone)
{
    *percent = *alone = 100.0f;
    if (!(vs0 > 0.0f) || !(d > 0.0f) || !isfinite(vs0) || !isfinite(d)) {
        return false;
    }
    const double p = (double)vs0 * 125.0 / (double)d;
    const double s = scale > 0 ? (double)scale : 100.0;
    const double per = p * 100.0 / s, r = floor(per + 0.5);
    const bool whole = fabs(per - r) <= per * 1.0e-6;
    *percent = (float)(whole ? r * s / 100.0 : p);
    *alone = (float)(whole ? r : per);
    return whole;
}

/* the zoom the K recorded now carries (percent), which a frame starts with */
float rd__tex_zoom_now(void);
/* rd_set_camera: asks the game's side (rd_set_tex_zoom_fn); then the same */
float rd__tex_zoom_camera(const struct RdCamera *cam);
/* rd_sampler_tex1's command, K as the disc gives it: marked as following
 * the zoom (b[2]), and where the port scales K, with the zoom in force
 * (f[0]) for rd__tex_zoom_close */
void rd__tex_zoom_record(struct RdCmd *c);
/* rd_end_frame, before anything reads f's commands: in the order a replay
 * applies them, the K of each such command times the zoom it was recorded
 * under, unless the texture drawn with it has levels that are pictures of
 * their own: that one keeps the disc's K and loses the mark.  Under a zoom,
 * or in the tick after one, the decodes in flight are settled first: a
 * texture has its levels only then.  The recorder's thread, after
 * rd__texlock_wait */
void rd__tex_zoom_close(struct RdFrame *f);
/* the fields recorded under a zoom of from percent, in a picture drawn
 * under to percent */
uint32_t rd__tex_zoom_between(uint32_t tex1Lod, float from, float to);
/* the same for a state's fields, by its texture: kept where the port
 * leaves that texture's K alone */
uint32_t rd__tex_zoom_state(const struct RdStateBlock *st, float from, float to);
/* out, a copy of cur's commands, drawn t of the way from prev to cur: its
 * TEX1 fields at the zoom between the two, which it returns; nothing
 * touched while the two are the same */
float rd__tex_zoom_blend(struct RdFrame *out, const struct RdFrame *prev, const struct RdFrame *cur,
                         float t);

/* rd__tex_zoom_close asks which textures have levels of their own (the hook
 * set, on a disc whose game leaves K alone) */
bool rd__tex_zoom_asks(void);

#endif
