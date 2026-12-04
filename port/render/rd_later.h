/* rd_later.h: the VU program entries compiled after the start on OpenGL
 * (rhi.h RhiShaderDesc.later; issue 233).
 *
 * Issue 233's Intel HD Graphics 2500 (Mesa 25.0.7) took 49 to 54 s to
 * compile vu_prelit_vs, the fifth of the start-up set's 116 shaders; the ten
 * mesh and grid program entries and their seven merge builds are each 262
 * to 319 KB of GLSL.  OpenGL compiles at module creation (gl_compile.c), so
 * every one of them was in the start.  Under the vertex pre-pass the
 * renderer draws through the record's shaders (vu_main_vs, vu_merge_main_vs,
 * vu_particle_main_vs) and takes a program entry only for a draw the
 * pre-pass did not record, a frame past the record's rows, a run whose
 * record could not be made, and the pre-pass's own start-up self-test (its
 * references).  So on OpenGL, where the pre-pass is asked for at this start
 * (no setting, host or device-table row turns it off before rd_init), the
 * entries the self-test does not draw are made with RhiShaderDesc.later:
 * the backend returns their handles at once and compiles them on a thread
 * of their own while the start goes on; the first pipeline that names one
 * waits for its compile (gl_compile.c gl_compile_later_take), as Direct3D
 * 11's modules wait for FXC at their first pipeline.  What the player sees:
 * the start's "Preparing graphics" shows the rest of the set; a draw the
 * pre-pass did not record before that module is ready holds the picture
 * until it is (a wait, not a missing draw: skipping the draw could leave the
 * picture without that mesh for as long as the compile takes, a minute on
 * that card).
 *
 * Made at the start as before (the self-test draws its references with
 * them): vu_skin_vs, vu_particle_vs, and the prelit and lit programs' merge
 * builds (vu_prelit_merge_vs, vu_lit_merge_vs), or, with the draw merge off
 * by the settings (ICO_RD_VU_MERGE=0), vu_prelit_vs and vu_lit_vs.  After
 * the start: the other nine entries (vu_prelit_vs and vu_lit_vs where the
 * merge builds stand in for them, vu_lit_spec_vs, vu_reflect_vs,
 * vu_skin_spec_vs, vu_skin_debug_vs, vu_grid_vs, vu_grid_lit_vs,
 * vu_grid_spec_vs) and five merge builds (vu_lit_spec_merge_vs,
 * vu_reflect_merge_vs, vu_grid_merge_vs, vu_grid_lit_merge_vs,
 * vu_grid_spec_merge_vs).  A pre-pass that ends up off for the run (its
 * self-test, a record that cannot be made) takes them where it needs them,
 * waiting for each as above; the start-up pipeline set then waits for them
 * in turn.
 *
 * rd__later_start at rd__gpu_init (the decision and its line, once a
 * start); rd__later_begin(the vertex shader's name, merge) and rd__later_end
 * around one rd__make_shader; rd__make_shader reads rd__later_now.  By name
 * (rd_replay.c s_vsNames), so the rule needs none of the renderer's tables
 * (rd_later_test builds rd_later.c alone). */
#ifndef RD_LATER_H
#define RD_LATER_H

#include <stdbool.h>
#include <stdint.h>

#include "rhi.h"

void rd__later_start(const RhiLimits *lim);
/* the vertex shader named vs (its own name, "vu_lit_vs") about to be made:
 * its own module (merge false) or its merge build (true) */
void rd__later_begin(const char *vs, bool merge);
void rd__later_end(void);
/* RhiShaderDesc.later for the module rd__make_shader makes now */
bool rd__later_now(void);
/* the modules made with it this start */
uint32_t rd__later_count(void);

/* the pure rule, for the tests: whether vs's module (or merge build) goes
 * after the start when it applies at all (OpenGL, the pre-pass asked for),
 * with the draw merge asked for or not */
bool rd__later_rule(const char *vs, bool merge, bool mergeAsked);

/* rd_replay_vu.c: the pre-pass asked for at this start as far as is known
 * before the device's shaders (no setting, host or device-table row turns
 * it off) */
bool rd__vu_prepass_maybe(const RhiLimits *lim);

#endif /* RD_LATER_H */
