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
 *   ICO_RD_TWEEN_SHADOW=hold  a tick's later pictures composite the
 *       shadow levels the tick's first picture drew instead of drawing list
 *       3's reset, volumes, count and levels again, where the camera is the
 *       first picture's to the bit (rd_tween_hold.c).  Behind its start-up
 *       self-test; the shadows of moving casters are the tick's (a picture
 *       change, for the gate and the blind test).  hold-any: on every later
 *       picture, the camera moving too (the measure of what a moving camera
 *       would show); hold-sabotage: the self-test's held levels taken as
 *       empty, so it must fail and the hold refuse itself
 *   ICO_RD_TWEEN_WARP=stub  a tick's later pictures replay no scene list:
 *       lists 0-10's actions NOPs, and the tick's first picture's SCENE,
 *       copied at list 11's start with its depth, drawn back by one
 *       full-size draw that re-projects it by the camera's change
 *       (tween_warp_ps), then lists 11-12, the reduction and the present as
 *       ever (rd_tween_warp.c).  No object moves, nothing disoccluded is
 *       filled: the picture is wrong, a price of a re-projected in-between
 *
 * The hold and the stub are in every build, dormant: a release candidate
 * reads their words from the environment, the replay tool sets them in any
 * build (rd__tween_tool_env, rd_tween_hold.c), every other program never.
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
enum {
    RD_TWEEN_OFF = 0,
    RD_TWEEN_SHADOW_SKIP,
    RD_TWEEN_WARP_STUB,
    RD_TWEEN_SHADOW_HOLD,     /* the still camera's later pictures */
    RD_TWEEN_SHADOW_HOLD_ANY, /* every later picture */
    RD_TWEEN_SHADOW_HOLD_SAB  /* hold, its self-test sabotaged */
};

/* RdPerfRecord.tweenPrice's bits: the picture took the switch's form */
#define RD_TWEEN_TOOK_SHADOW 1u
#define RD_TWEEN_TOOK_WARP 2u
#define RD_TWEEN_TOOK_HOLD 4u /* a later picture: the tick's shadow levels held */
#define RD_TWEEN_TOOK_TAKE 8u /* a tick's first picture: the stub's copy taken */

/* the words: ICO_RHI_GL_TEXTURES_FIRST "1" alone; ICO_RD_TWEEN_SHADOW
   "skip" (RD_TWEEN_SHADOW_SKIP), "hold", "hold-any" or "hold-sabotage"
   (RD_TWEEN_SHADOW_HOLD*), else RD_TWEEN_OFF; ICO_RD_TWEEN_WARP "stub"
   alone (RD_TWEEN_WARP_STUB, else RD_TWEEN_OFF) */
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
/* whether a mode is one of the hold's */
bool rd__price_tween_is_hold(int mode);
/* the replay tool's words in any build (rd__tween_tool_env): the hold's and
   the stub's mode set (the skip stays a release candidate's alone) */
void rd__price_tween_set(int shadow, int warp);
/* the replay tool's call (rd_tween_hold.c): the two words from its
   environment, and the hold's self-test where asked */
void rd__tween_tool_env(void);

#ifdef __cplusplus
}
#endif

#endif
