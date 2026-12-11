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
 *                          fx_frame_ps (rd_paste_spec.c).  Taken on OpenGL
 *                          and OpenGL ES by default: the Pixel 4 XL's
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
 * The last two are a release candidate's price (ICO_RD_GL_LEAN, read only
 * under ICO_RC_TOOLS, no config key): not measured on OpenGL ES yet, so not
 * a default there.  Each unit's own self-test and switch still decide
 * (ICO_RD_PASTE_SPEC, ICO_RD_VOLUME_FS, ICO_RD_COMP_SPEC).  Vulkan takes
 * every unit, as before; Direct3D none.
 *
 * ICO_RD_GL_LEAN=volumes|composites|all (comma-separated; a release
 * candidate's): the units added on OpenGL and OpenGL ES to the default's;
 * "none" takes the paste away too (the paste's own A/B is
 * ICO_RD_PASTE_SPEC=0 in any build). */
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
/* the OpenGL library's default: the paste alone (the one measured) */
#define RD_GL_LEAN_DEFAULT RD_GL_LEAN_PASTE

/* ICO_RD_GL_LEAN's word: the units it names (comma-separated "paste",
   "volumes", "composites", "all"); *none set for "none"; 0 for NULL, ""
   or a word it does not know (a word it does not know is ignored, the
   others kept) */
unsigned rd__gl_lean_of(const char *word, bool *none);

/* the units a backend kind (RhiBackendKind) makes, pure: Vulkan every one;
   OpenGL and OpenGL ES the default, with the release candidate's word's
   units added (rc: a release candidate's build) or every one taken away by
   "none"; any other kind none */
unsigned rd__gl_lean_units(int kind, const char *word, bool rc);

/* the device's: whether this renderer's backend makes the unit's module
   (rhi_backend(), the word read once in a release candidate's build); the
   first ask on OpenGL or OpenGL ES logs the units taken, once */
bool rd__gl_lean_backend(unsigned unit);

#ifdef __cplusplus
}
#endif

#endif
