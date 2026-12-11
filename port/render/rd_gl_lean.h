/* rd_gl_lean.h: which of the lean fragment entries made under Vulkan the
 * OpenGL library's backends (OpenGL and OpenGL ES) make too
 * (port/render/rd_gl_lean.c; docs/port/RENDER_PERF_4.md, "The lean entries on
 * OpenGL and OpenGL ES").
 *
 * Three units of the renderer made their module on Vulkan alone, each
 * behind a start-up self-test that compares it with the general entry byte
 * for byte on the device (backend-neutral RHI calls), each with ES text in
 * every build's shader table:
 *
 *   RD_GL_LEAN_PASTE       the glow's paste by fx_paste_ps in place of
 *                          fx_frame_ps (rd_paste_spec.c).  The Pixel 4 XL's
 *                          OpenGL ES draw clock put 32 to 38 ms on the
 *                          paste's pass by fx_frame_ps, against 2.6 to 5.3
 *                          ms by fx_paste_ps under Vulkan on the same phone
 *                          (the pass alone between two passes of under
 *                          0.4 ms, so not the late stamps of another pass's
 *                          work)
 *   RD_GL_LEAN_VOLUMES     the shadow volumes by date_clear_ps in place of
 *                          sprite_ps (rd_volume_fs.c)
 *   RD_GL_LEAN_COMPOSITES  the shadow composites and levels by
 *                          sprite_comp_ps in place of sprite_ps
 *                          (rd_comp_spec.c)
 *
 * All three are the default on OpenGL and OpenGL ES.  The phone under
 * OpenGL ES with all three, against the paste alone, its whole play-through
 * on one build: the lamp-lit opening 22.1 to 27.6 pictures a second (its
 * GPU work 49.4 to 36.4 ms a picture, medians), the first room in play
 * 33.6 to 37.7 (24.6 to 21.9 ms); every unit's self-test passed on its
 * Adreno 640 (the volumes' count the same under Z ALWAYS and Z GEQUAL, the
 * composites' SCENE the same at 4377600 texels), and the draws took them:
 * every volume draw of a block after the start-up by date_clear_ps, every
 * composite and level sprite_comp_ps holds (the untextured ones stay
 * sprite_ps's by its gate).  Each unit's own self-test still decides, and
 * each refuses itself and logs it where the device's bytes differ; each
 * unit's own switch still turns it off in any build (ICO_RD_PASTE_SPEC=0,
 * ICO_RD_VOLUME_FS=0, ICO_RD_COMP_SPEC=0).  Vulkan takes every unit, as
 * before; Direct3D none.
 *
 * ICO_RD_GL_LEAN (a release candidate's, read only under ICO_RC_TOOLS, no
 * config key): the units OpenGL and OpenGL ES make, comma-separated
 * "paste", "volumes", "composites" or "all" (the named units alone, in
 * place of the default); "0", "off" or "none" takes every one away; a word
 * naming no unit leaves the default. */
#ifndef PORT_RENDER_RD_GL_LEAN_H
#define PORT_RENDER_RD_GL_LEAN_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RD_GL_LEAN_PASTE 1u
#define RD_GL_LEAN_VOLUMES 2u
#define RD_GL_LEAN_COMPOSITES 4u
#define RD_GL_LEAN_ALL (RD_GL_LEAN_PASTE | RD_GL_LEAN_VOLUMES | RD_GL_LEAN_COMPOSITES)
/* the OpenGL library's default: every unit, each behind its own self-test */
#define RD_GL_LEAN_DEFAULT RD_GL_LEAN_ALL

/* ICO_RD_GL_LEAN's word: the units it names (comma-separated "paste",
   "volumes", "composites", "all"); *none set for "none", "off" or "0"; 0
   for NULL, "" or a word it does not know (a word it does not know is
   ignored, the others kept) */
unsigned rd__gl_lean_of(const char *word, bool *none);

/* the units a backend kind (RhiBackendKind) makes, pure: Vulkan every one;
   OpenGL and OpenGL ES the default, or in a release candidate's build (rc)
   the units its word names, none for "none", "off" or "0", the default for
   a word naming none; any other kind none */
unsigned rd__gl_lean_units(int kind, const char *word, bool rc);

/* the device's: whether this renderer's backend makes the unit's module
   (rhi_backend(), the word read once in a release candidate's build); the
   first ask on OpenGL or OpenGL ES logs the units taken, once */
bool rd__gl_lean_backend(unsigned unit);

#ifdef __cplusplus
}
#endif

#endif
