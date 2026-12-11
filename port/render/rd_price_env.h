/* rd_price_env.h: the renderer's pricing switches for a release candidate
 * (docs/port/ANDROID_DIAGNOSTICS_BENCH.md, "Platform switches for one
 * start"): each read once from the environment, in a release candidate's
 * build alone (ICO_RC_TOOLS; rd_price_env.c), logged once, never a default,
 * no config key.
 *
 *   ICO_RHI_GL_TEXTURES_FIRST=1  OpenGL and OpenGL ES record the texture
 *       uploads and the fog's table before the meshes and the VU pre-pass,
 *       the wide scopes' order Vulkan takes on a tile-based phone
 *       (rd_upload.c rd__upload_late_reserve).  Exact: the pre-pass reads no
 *       texture.  The replay tool sets it from the same word in every build
 *       (rd__upload_tex_first_set), for the OpenGL ES A/B
 *   ICO_RD_TWEEN_SHADOW=skip  a tick's later pictures (not the tick's first,
 *       RdPerfRecord.firstOfTick 0) draw no shadow window: list 3's shadow
 *       reset, volumes, count, levels and composites made NOPs in the
 *       picture's frame (rd_tween_price.c).  The upper bound of keeping the
 *       shadow between ticks; the picture is wrong (no shadows on those
 *       pictures)
 *   ICO_RD_TWEEN_WARP=stub  a tick's later pictures replay no scene list:
 *       lists 0-10's actions NOPs, and the tick's first picture's SCENE,
 *       taken at list 11's start with its depth, drawn back by one
 *       full-size draw (blit_depth_ps: the colour and the depth sampled)
 *       there, then lists 11-12, the 2D, the reduction and the present as
 *       ever (rd_tween_price.c).  The picture is the tick's again (a frozen
 *       in-between: wrong, a price of a re-projected in-between's floor)
 *
 * Pure parsing here (rd_price_env_test); each picture's word in the perf
 * record's tweenPrice (rd.h) for the 10 s `perf ticks` line. */
#ifndef PORT_RENDER_RD_PRICE_ENV_H
#define PORT_RENDER_RD_PRICE_ENV_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ICO_RD_TWEEN_SHADOW's and ICO_RD_TWEEN_WARP's modes */
enum { RD_TWEEN_OFF = 0, RD_TWEEN_SHADOW_SKIP, RD_TWEEN_WARP_STUB };

/* RdPerfRecord.tweenPrice's bits: the picture took the switch's form */
#define RD_TWEEN_TOOK_SHADOW 1u
#define RD_TWEEN_TOOK_WARP 2u

/* the words: ICO_RHI_GL_TEXTURES_FIRST "1" alone; ICO_RD_TWEEN_SHADOW
   "skip" alone (RD_TWEEN_SHADOW_SKIP, else RD_TWEEN_OFF); ICO_RD_TWEEN_WARP
   "stub" alone (RD_TWEEN_WARP_STUB, else RD_TWEEN_OFF) */
bool rd__price_tex_first_of(const char *word);
int rd__price_tween_shadow_of(const char *word);
int rd__price_tween_warp_of(const char *word);
/* whether a picture takes a tween switch's form: mode on, a later picture
   of its tick (firstOfTick 0), not a keep frame (keep 0) and a present */
bool rd__price_tween_takes(int mode, int firstOfTick, int keep, bool present);

/* the switches in force: read once in a release candidate's build, off in
   every other (rd__upload_tex_first_set wins for the tex word) */
bool rd__price_tex_first(void);
int rd__price_tween_shadow(void);
int rd__price_tween_warp(void);

#ifdef __cplusplus
}
#endif

#endif
