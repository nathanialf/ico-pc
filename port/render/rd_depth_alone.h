/* rd_depth_alone.h: SCENE's depth copied without its stencil
 * (port/render/rd_depth_alone.c; docs/port/WORK_BUFFERS.md, "The depth
 * copied without its stencil").
 *
 * Why.  rd_core.c rd__depth_copy_take copies a target's whole depth
 * texture, both aspects, into a texture that is only ever sampled: the
 * fog's copy taken where SCENE's pass is ended anyway (rd_fog_early.c, the
 * pass begun after the shadow break) or at the fog on the copy path, the
 * lamps' copy where the depth cannot be sampled in place, the upscaler's
 * capture.  Every reader samples or reads back the copy's depth
 * (RHI_ASPECT_DEPTH: rd_fog_path.c rd__fog_source, rd_lamps.c fillGroup,
 * rd_upscale_capture.c readDepth); none reads its stencil.  On the Pixel 4
 * XL (D32_SFLOAT_S8_UINT, SCENE 3042 x 1440) the stencil is 4.4 MB read and
 * 4.4 MB written of the copy's 21.9 MB each way.  The rc50 bench's floor D
 * row (every draw left out, every pass and copy kept) took 2.1 to 2.5 ms
 * more GPU time than floor C on every frame with a shadow window, and
 * 0.03 to 0.07 ms more on the three without one (lamps, effects, deja vu):
 * the shadow break is where the fog's copy is taken (the inference this
 * unit and the floor row "the fog's depth copy not taken" are built on).
 *
 * The cut.  The copy's texture is made with RHI_TEX_DEPTH_ALONE (rhi.h):
 * the Vulkan backend copies the depth aspect alone (VkImageCopy's aspect
 * mask DEPTH on both sides) and leaves the copy's stencil undefined.  The
 * depth's bytes are the same by the copy's definition; the stencil is read
 * by nothing.  So every picture is the same bytes.
 *
 * Exactness is still checked on the device: a start-up self-test
 * (rd__depth_alone_selftest, rd_start_checks.c RD_CHECK_DEPTH_ALONE, after
 * the count's window) fills a small D32F_S8 texture with sixteen depth
 * values and stencil values in render areas of their own (CLEAR loads),
 * copies it whole into a twin with both aspects and into one made
 * RHI_TEX_DEPTH_ALONE, reads the three depths back and compares them float
 * for float, and the source against the values it cleared.  Any difference
 * keeps both aspects for the run.  Sabotage (ICO_RD_DEPTH_ALONE=sabotage):
 * the depth-alone copy's source one column to the right, so it must refuse.
 *
 * Defaults: on in a release and a release candidate alike behind its
 * self-test (the owner's ruling for lamps of 2026-12-12); under Vulkan alone
 * (the other backends copy both aspects whatever the bit says); never on a
 * start after a lost one (ICO_LOSS_ROW above 0).  No config key:
 * ICO_RD_DEPTH_ALONE=0|1|sabotage is the tests' word.  The rc bench's exact
 * row "the depth copies with their stencil (both aspects, not the depth
 * alone)" draws the other way where the self-test passed.
 *
 * Lines:
 *   rd: depth alone: asked, held until its start-up self-test passes (the
 *       build's default, on in a release): ...            (the first ask)
 *   rd: depth alone: on (self-test passed: ...)      (the self-test)
 *   rd: depth alone: off for the run (self-test failed at texel ...)
 *   rd: depth alone: SCENE's depth copied without its stencil for the
 *       fog, frame F (rd fog depth; reported once)
 *   window: depth alone: N of M depth copies without their stencil (K with
 *       both aspects: ...)                             (the 10 s line)
 *   stats: depth alone on (self-test passed: ...): N of M depth copies
 *       without their stencil                          (--stats) */
#ifndef PORT_RENDER_RD_DEPTH_ALONE_H
#define PORT_RENDER_RD_DEPTH_ALONE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RD_DEPTH_ALONE_DEFAULT 1 /* on in a release too, behind its start-up self-test */

/* why a depth copy kept both aspects (the 10 s line, --stats) */
enum {
    RD_DA_WHY_NONE = 0, /* the depth alone */
    RD_DA_WHY_OFF,      /* off: the switch, the build's default, the loss ladder, the bench */
    RD_DA_WHY_BACKEND,  /* not Vulkan, or no device */
    RD_DA_WHY_TEST,     /* its self-test failed or has not run */
    RD_DA_WHY_COUNT
};

const char *rd__depth_alone_why_text(int why);

/* the gate, pure: asked (the switch, the default, the bench), vulkan (a
   Vulkan device), test (0 not run, 1 passed, 2 failed); NONE when a copy
   may take the depth alone */
int rd__depth_alone_why(int asked, int vulkan, int test);

/* ICO_RD_DEPTH_ALONE: -1 unset, 0, 1, 2 sabotage (env NULL: the
   environment's, read once; else env parsed) */
int rd__depth_alone_env(const char *env);
/* asked: the switch or the build's default, not on a start after a lost
   one (said once) */
bool rd__depth_alone_asked(void);
/* in force: asked (or the bench's variant), Vulkan, the self-test passed */
bool rd__depth_alone_on(void);
/* the bench (rd_bench.c): 0 both aspects, 1 the depth alone (behind the
   self-test), -1 back */
void rd__depth_alone_force(int v);
/* 0 not run, 1 passed, 2 failed or not run with a reason; words its line's */
int rd__depth_alone_test_state(const char **words);

/* rd_core.c rd__depth_copy_take, at each copy: whether this copy takes the
   depth alone (the copy's texture made with RHI_TEX_DEPTH_ALONE), counted
   either way under name (the copy's, "rd fog depth": its once line) */
bool rd__depth_alone_pick(const char *name);

/* rd_lamps.c: this renderer's state (nothing made) */
void rd__depth_alone_init(void);
/* rd_start_checks.c RD_CHECK_DEPTH_ALONE: true when passed or not asked */
bool rd__depth_alone_selftest(void);

/* the 10 s line (rd_lamps.c rd_lamps_line) */
void rd__depth_alone_line(void);
/* --stats (rd_replay_tool.c) */
void rd__depth_alone_text(char *out, size_t size);
/* the run's counts since rd_init: copies without their stencil, with both
   aspects */
void rd__depth_alone_counts(uint64_t *taken, uint64_t *kept);

#ifdef __cplusplus
}
#endif

#endif
