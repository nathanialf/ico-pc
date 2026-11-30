/* rd_mblur_local.h: the motion blur on the local read by its own entry,
 * fx_local_mblur_ps (port/render/rd_mblur_local.c; docs/port/RENDER_PERF.md,
 * "The motion blur by its own entry on the local read").
 *
 * Why.  Where the pass can read its own colour (the local read: the owner's
 * PowerVR phone, "fx local read on"), rd_fx_plan.c draws staticBlur.c's
 * MotionBlur (DISPLAY's LERP FIX over the whole of SCENE, every picture of
 * play) inside SCENE's open pass through fx_local_ps: the general local
 * twin of fx_sprite_ps, with the above-1x kernel's loops, the fades fold,
 * DATE and the alpha test in the module, chosen at run time by DrawCB
 * words.  fx_mblur_ps (rd_mblur_spec.c), the motion blur's lean entry, is
 * reached only on the snapshot path (no local read), so every device with
 * the local read drew the motion blur through the general module.
 *
 * What.  fx_local_mblur_ps is fx_sprite.hlsl built with ICO_FX_MBLUR and
 * ICO_FX_DST_LOCAL: fx_mblur_ps's constants (TEXTURED, ABE and DST set;
 * ABOVE1X, DATE, DATM, FOLD clear; no alpha test) on fx_local_ps's bindings
 * (t1 the input attachment, t2 the texture: rd's layoutLocal).  rd_fx_plan.c
 * fxDraw, for the local form's draw (FX_LOCAL), asks rd__mblur_local_pipe
 * for the pipeline: the motion blur's sprite whose DrawCB holds the
 * constants' values (rd__mblur_local_why, pure: rd_mblur_spec.h's FIXED
 * and FREE words, no alpha test) on fx_local_ps's key is drawn through the
 * twin's key (the same key with RD_FS_FX_LOCAL_MBLUR: the same pipeline
 * state, another module).  One draw, the same pass, the same bindings: no
 * new kind of GPU work, no blend state, no dual-source blending.
 *
 * Exact.  Each value the module computes is the one fx_local_ps computes
 * from the same words, in the same functions in the same order (the
 * constants are the words' values where the gate takes the draw).  A
 * driver could still lower the two modules apart, so a start-up self-test
 * (rd__mblur_local_selftest) replays a frame of its own (rd_mblur_pass.c's:
 * cells into DISPLAY and into SCENE, list 7's motion blur at FIX 36 over
 * SCENE) with the twin off and on and compares every byte of SCENE; both
 * replays must have drawn the motion blur by the local read, the second
 * through the twin.  Any difference keeps fx_local_ps for the run.
 * ICO_RD_MBLUR_LOCAL=sabotage gives the twin's draw in the self-test FIX + 1
 * (a level on the cells): it must refuse.
 *
 * Defaults: the pattern of rd_fog_early.h: on in release candidates
 * (ICO_RC_TOOLS) on every device with the local read, held until the
 * self-test passes; a release reads the device table's MBLUR_LOCAL choice,
 * which no row sets (off until the owner rules); off for a start after a
 * lost one (ICO_LOSS_ROW).  ICO_RD_MBLUR_LOCAL=0|1|sabotage (the tests'
 * word, no config key) over all of them.  Not applicable (test state 2)
 * where the device has no local read: there the motion blur takes
 * fx_mblur_ps or rd_mblur_pass.c's constant blend. */
#ifndef PORT_RENDER_RD_MBLUR_LOCAL_H
#define PORT_RENDER_RD_MBLUR_LOCAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_MBLUR_LOCAL_RC_DEFAULT 1
#else
#define RD_MBLUR_LOCAL_RC_DEFAULT 0
#endif

#define RD_MBLUR_LOCAL_NAME "fx_local_mblur_ps"

/* why a motion blur on the local read kept fx_local_ps (the 10 s line,
   --stats) */
enum {
    RD_ML_WHY_TAKEN = 0, /* drawn by fx_local_mblur_ps */
    RD_ML_WHY_OFF,       /* off: the word, the default, the loss ladder, the bench */
    RD_ML_WHY_TEST,      /* its self-test has not passed */
    RD_ML_WHY_MODULE,    /* no module (not in the shader table, not this backend) */
    RD_ML_WHY_KEY,       /* not fx_local_ps's key, or a multisampled pass */
    RD_ML_WHY_FLAGS,     /* a flag the twin holds otherwise (above 1x, the fades fold, DATE, no
                            blend or destination read, untextured) or an alpha test */
    RD_ML_WHY_PIPE,      /* its pipeline not made */
    RD_ML_WHY_COUNT
};

const char *rd__mblur_local_why_text(int why);

/* The motion blur's DrawCB and key against the twin's constants, pure:
   RD_ML_WHY_TAKEN when fx_local_mblur_ps computes from them what
   fx_local_ps computes (key->fs RD_FS_FX_LOCAL) */
int rd__mblur_local_why(const struct IcoDrawCB *cb, const RdPipeKeyInt *key);

/* ICO_RD_MBLUR_LOCAL: -1 unset, 0, 1, 2 sabotage */
int rd__mblur_local_env(void);
bool rd__mblur_local_asked(void);
bool rd__mblur_local_on(void);
void rd__mblur_local_force(int v); /* the bench: 0 off, 1 on (behind the self-test), -1 back */
/* -1 not run, 0 failed, 1 passed, 2 not applicable; words its line's */
int rd__mblur_local_test_state(const char **words);

/* rd_fx_plan.c fxDraw's local form (FX_LOCAL): for the motion blur (post
   RD_POST_MOTION_BLUR) the pipeline and key to draw with (the twin's where
   taken, else general and key), counted; any other sprite: general and
   key, uncounted.  The self-test's sabotage changes cb's FIX here */
RhiPipeline rd__mblur_local_pipe(struct IcoDrawCB *cb, uint8_t post, const RdPipeKeyInt *key,
                                 RhiPipeline general, RdPipeKeyInt *spec, const RdPipeKeyInt **use);

/* the start-up set (rd_fx_plan.c rd__fx_enumerate's local keys): the twin's
   key of the motion blur's (Z ALWAYS, no Z write) where asked and made */
uint32_t rd__mblur_local_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);

/* rd_lamps.c: the module made (after rd__gpu_init) and destroyed */
void rd__mblur_local_init(void);
void rd__mblur_local_shutdown(void);

/* rd_fog_path.c rd_fog_selftest, and the tool where ICO_RD_MBLUR_LOCAL is
   set: true when passed or not asked here */
bool rd__mblur_local_selftest(void);

/* the last replay's and the run's counts (the tool's --stats) */
void rd__mblur_local_replay(uint32_t *taken, uint32_t *seen, int *why);
void rd__mblur_local_counts(uint64_t *taken, uint64_t *seen);
/* the 10 s line and its text (the unit test) */
int rd__mblur_local_line_text(char *buf, size_t n, uint64_t taken,
                              const uint64_t why[RD_ML_WHY_COUNT]);
void rd__mblur_local_line(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_RENDER_RD_MBLUR_LOCAL_H */
