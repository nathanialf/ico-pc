/* rd_fog_ztest.h: the fog's Z test by the depth test (port/render/rd_fog_ztest.c;
 * port/shaders/fog_straight.hlsl FOG_ZTEST; docs/port/RENDER_PERF_4.md, "The fog by the depth
 * test").
 *
 * Why.  Inside SCENE's open pass (rd_fog_early.h: held or here) the fog is
 * drawn with SCENE's depth bound read-only, its test ALWAYS and no write,
 * and fog_straight_ps tests Z itself: it reads the depth texel under the
 * pixel and discards where the stored depth is nearer than the sprite's
 * (ZFog.c's GEQUAL).  Every pixel of the frame is rasterised and shaded
 * before that discard: on lamps 1151 the fog and its tint rasterise 2.00
 * layers and write 1.05, the tint 1.00 of them (rd_replay_tool --layers;
 * RENDER_PERF_4.md "Full-screen layers, counted").
 *
 * What.  The same draw with the pipeline's depth test GEQUAL on the depth
 * already bound (no write) and fog_straight_zt_ps, fog_straight_ps without
 * the discard: a pixel the depth test rejects is not shaded, and with no
 * discard and no depth written the test may run before the shader (early
 * Z, and LRZ on an Adreno).  The compare is the same one: the sprite's
 * depth is gs_z_to_depth of its Z from the sprite vertex shader (the
 * FrameCB's Z scale is the fog's depth target's, the target of the pass,
 * rd_replay.c frameGroupOf), the shader's ds is gs_z_to_depth of the same Z
 * and scale, and both are compared GEQUAL against the stored depth that
 * the shader reads (the copy taken after the last write, or the same depth
 * in place: rd_fog_early.h).  The texel the shader reads is the fragment's
 * own (the fog's depth is its colour target's at the same size, as the
 * local read takes it).  z = min(z, zs) stays in the shader.
 *
 * Where (the gate, rd__fog_zt_why): a fog fog_straight_ps draws
 * (rd_fog_straight.h: above 1x, a float depth, Z GEQUAL, one sample), drawn
 * held or here (rd__fog_early_now), its key the early form's (D32F_S8 bound,
 * test ALWAYS, no write, no stencil, one sample).  Kept as today:
 *   - fog_lut_ps's fogs (1x, a 24-bit depth, another test or form): its Z
 *     test is a run-time word over several forms (the 24-bit steps' rounding
 *     of both sides, GREATER's bound, the sabotage of the reads), no entry
 *     of this form is built for it;
 *   - the fog in its own pass (no depth bound: the fog inside SCENE's pass
 *     off, the in-place path without a copy, the MSAA epoch, the exact blend);
 *   - the local read (fog_lut_local_ps: the depth is its input attachment);
 *   - the buffer path (fog_lut_buffer_ps: R32_UINT words, no depth bound);
 *   - fog_crack_ps (the fill in the fog's pass: its own pass, no depth bound).
 *
 * Exact.  A start-up self-test (rd__fog_zt_selftest, the table's last
 * check: after the fog inside SCENE's pass and the fog's own entry) makes
 * the module, then replays a frame of its own on SCENE at its real size and
 * scale twice, fog_straight_ps with its discard and then the depth test:
 * cells at depths in front of the fog's Z, at it (0xFFFFFF: equal, kept),
 * one step behind it (0x1000000), one step in front (0xFFFFFE), in the
 * float depth's top band and as ramps across the table, with gaps of the
 * clear's depth between them; a band of SCENE across them read back after
 * each and compared byte for byte; the second replay must draw the form
 * (the path ran).
 *
 * Off by default in every build (RD_FOG_ZTEST_DEFAULT 0): a test switch.  It
 * priced inside the noise on the Pixel 4 XL on Vulkan and OpenGL ES and is
 * untried elsewhere, so the fog is drawn by fog_straight_ps's discard as
 * before.  Not asked: its self-test does not run, nothing of it is made, no
 * key of it joins the start-up set, and rd__fog_zt_turn returns the draw as
 * it came, uncounted.  ICO_RD_FOG_ZTEST=1|sabotage (the tests' and the
 * bench's word, no config key, read in every build as the other units'
 * test words; in rd_replay_tool the self-test runs only where it is set)
 * turns it on behind the self-test, off for a start after a lost one
 * (ICO_LOSS_ROW): sabotage draws the second replay's test GREATER, so the
 * cell at the fog's Z is not fogged and the test must refuse. */
#ifndef PORT_RENDER_RD_FOG_ZTEST_H
#define PORT_RENDER_RD_FOG_ZTEST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#ifndef RD_FOG_ZTEST_DEFAULT
#define RD_FOG_ZTEST_DEFAULT 0 /* a test switch: off unless ICO_RD_FOG_ZTEST asks */
#endif

#define RD_FOG_ZTEST_NAME "fog_straight_zt_ps"

/* why a fog fog_straight_ps drew was not drawn by the depth test */
enum {
    RD_FZT_WHY_NONE = 0, /* drawn by the depth test (fog_straight_zt_ps) */
    RD_FZT_WHY_OFF,      /* ICO_RD_FOG_ZTEST=0, the default 0, the bench's row, the ladder */
    RD_FZT_WHY_TEST,     /* its self-test has not passed (or its module is not made) */
    RD_FZT_WHY_BOUND,    /* not drawn with SCENE's depth bound in its pass (rd_fog_early.h) */
    RD_FZT_WHY_KEY,      /* the key not the early form's (a depth format, test, write, stencil
                            or sample count of another draw) or the test not GEQUAL */
    RD_FZT_WHY_PIPE,     /* its pipeline not made */
    RD_FZT_WHY_COUNT
};

const char *rd__fog_zt_why_text(int why);

/* ICO_RD_FOG_ZTEST: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__fog_zt_env(const char *env);

/* the gate, pure: k fog_straight_ps's key as the draw holds it, cb its
 * DrawCB, how the fog's form (rd_fog_early.h RD_FE_*) */
int rd__fog_zt_why(const RdPipeKeyInt *k, const struct IcoDrawCB *cb, int how);
/* the twin of a key the gate takes (pure): fog_straight_zt_ps's slot, the
 * test GEQUAL (GREATER where sabotaged) */
RdPipeKeyInt rd__fog_zt_twin(const RdPipeKeyInt *k, bool sabotage);

/* rd_fog_straight.c rd__fog_straight_pipe, after fog_straight_ps took the
 * draw (k its twin's key, pipe its pipeline): where the gate takes it, *k
 * becomes this twin and its pipeline is returned; else pipe, k unchanged */
RhiPipeline rd__fog_zt_turn(RdPipeKeyInt *k, const struct IcoDrawCB *cb, RhiPipeline pipe);

/* the twins of the start-up set's fog_straight_ps keys in the early form,
 * out[0, n0), where on (rd_fog_straight.c rd__fog_straight_keys) */
uint32_t rd__fog_zt_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* rd_pipeline.c: the module name of fragment slot fs, NULL for another slot */
const char *rd__fog_zt_fs_name(uint8_t fs);

/* its self-test's replays running (rd_fog_straight.c counts none of them) */
bool rd__fog_zt_testing(void);
/* in force: asked, its module made, its self-test passed */
bool rd__fog_zt_on(void);
/* asked: ICO_RD_FOG_ZTEST, the bench's row or RD_FOG_ZTEST_DEFAULT, whatever
 * the loss ladder and the self-test say */
bool rd__fog_zt_asked(void);
/* the bench's switch: 0 off, 1 on (behind the self-test), -1 back to the
 * environment's and the default */
void rd__fog_zt_force(int v);

void rd__fog_zt_init(void);
bool rd__fog_zt_selftest(void);
void rd__fog_zt_line(void);
void rd__fog_zt_shutdown(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; the words */
int rd__fog_zt_test_state(const char **words);

/* the run's: fogs drawn by the depth test, seen (fog_straight_ps's), the last reason */
void rd__fog_zt_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);
/* the tool's --stats line: "fog ztest on|off (self-test WORDS): T of S fogs by
 * fog_straight_zt_ps[; last kept: WHY]" */
void rd__fog_zt_text(char *out, size_t size);
/* the 10 s line's text (pure, for the tests): "fog ztest: T of S fogs by the
 * depth test, K kept[ (N why, ...)]"; n written or needed */
int rd__fog_zt_line_text(char *buf, size_t n, uint64_t taken, uint64_t seen,
                         const uint64_t why[RD_FZT_WHY_COUNT]);

#ifdef __cplusplus
}
#endif

#endif
