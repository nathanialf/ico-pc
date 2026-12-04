/* rd_present_fold.h: the present fold (port/render/rd_present_fold.c;
 * docs/port/RENDER_POST.md "The present fold").
 *
 * The present from SCENE (rd_present_scene.h) at one DISPLAY texel a
 * presented pixel, exact: where DISPLAY is owed to no reader but the
 * present, the reduction's pass on DISPLAY is not begun and the present's
 * own pass draws DISPLAY's texels from SCENE (blit_straight.hlsl
 * blit_fold_ps): the middle columns SCENE's texel at the whole offset by
 * Load through the reduction's g (its fades fold's steps, its texture
 * function with any flat tint), the open border's strips (rd_blur_border.c
 * drawStrips: the frame at its exact width) SCENE sampled with the
 * reduction's LINEAR CLAMP sampler at the one U the strip sprite samples.
 * That U (rd__present_fold_strips) is computed on the CPU once from the
 * reduction's own inputs (the strip's vertices after rd__blur_border_verts
 * and rd__blur_snap_verts, then gs_uv_norm's arithmetic) and handed to both
 * the present and DISPLAY's draw on demand as the same 32-bit constant.
 *
 * Gate: a self-test with the device's real sizes and real U (run once
 * before a replay, rd__present_fold_due) draws a synthetic SCENE both ways
 * into a target of the swapchain's format with the present's transform:
 * the reduction (its sprites through the replay's own vertex arithmetic)
 * then the present's copy, against the fold.  Every byte compared; any
 * difference turns the fold off for the session with the first differing
 * pixel in the log.
 *
 * Switch: ICO_RD_PRESENT_FOLD=0|1|sabotage (tests and the bench only; no
 * config key): the default on in a release candidate (ICO_RC_TOOLS), off
 * in a release.  sabotage moves the left strip's U (without strips, the
 * offset) by one SCENE texel in the fold's arm of the self-test, which must
 * then refuse. */
#ifndef PORT_RENDER_RD_PRESENT_FOLD_H
#define PORT_RENDER_RD_PRESENT_FOLD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

struct IcoDrawCB;       /* shader_consts.h */
struct IcoSpriteVertex; /* shader_consts.h */

/* the open border's strips at the reduction's exact width: the normalised
 * U each samples (u[0] left, u[1] right) and DISPLAY's columns under them
 * (below lcols, from rfirst); none (lcols 0, rfirst 0xFFFF) without strips */
typedef struct RdFoldStrips {
    float u[2];
    uint32_t lcols, rfirst;
} RdFoldStrips;

/* the parameters of the fold's self-test: the real targets' sizes, the
 * real strips and the reduction's real vertices (the plain or mirrored
 * pair of the textured sprite and of each strip, after the snap) */
typedef struct RdFoldTestIn {
    uint32_t dispW, dispH, dispGsW, dispGsH; /* DISPLAY's texels, the frame's GS size */
    float dispSx, dispSy, dispOx;
    uint32_t sceneW, sceneH, sceneGsW, sceneGsH;
    float sceneSx, sceneOx;
    int32_t dx, dy;
    bool strips;
    RdFoldStrips st;
    RdScreenVtx tex[2], strip[2][2];
} RdFoldTestIn;

/* 0 off, 1 on, 2 sabotage (ICO_RD_PRESENT_FOLD, else the build's default) */
int rd__present_fold_mode(void);
/* the bench's force (rd_bench.c RD_BENCH_S_FOLD_ON/OFF): 1 on (sabotage
 * where the switch says so), 0 off, -1 the switch's own mode again */
void rd__present_fold_force(int mode);
/* the switch on and the self-test not refused (it may not have run yet) */
bool rd__present_fold_wanted(void);
/* the self-test passed for these sizes: the fold may be taken */
bool rd__present_fold_ready(const RdFoldTestIn *in);
/* the plan asks for the self-test with its parameters (run by
 * rd__present_fold_due before the next replay records anything) */
void rd__present_fold_ask(const RdFoldTestIn *in);
/* replayFrame's start, before anything is recorded: the asked self-test */
void rd__present_fold_due(void);
const char *rd__present_fold_test_text(void);
/* the self-test's state: 0 not run, 1 passed, 2 refused (--stats) */
int rd__present_fold_test_state(void);
/* rd_present_fold_test.c: the self-test of in (sabotage: the fold's left
 * strip one SCENE texel off); true when every byte matched, else why in out */
bool rd__present_fold_selftest(const RdFoldTestIn *in, bool sabotage, char *out, size_t size);

/* the strips of the reduction's textured sprite tc (its record in f's
 * payload) under st, DISPLAY d and SCENE sc; false when the strips are not
 * the form (no hardware sprite, not over the whole width, U not constant) */
bool rd__present_fold_strips(const RdStateBlock *st, const RdFrame *f, const RdCmd *tc,
                             const RdTargetRec *d, const RdTargetRec *sc, RdFoldStrips *out,
                             RdScreenVtx strip[2][2]);
/* gs_uv_norm's x for SCENE: U (GS texels) in SCENE's normalised texels, as
 * fillDrawCB fills g_tex.z and g_scale.z for it */
float rd__present_fold_norm_u(float u, const RdTargetRec *sc);

/* blit_fold_ps's DrawCB words for the strips (g_scale.zw, g_aux1.z) */
void rd__present_fold_cb(struct IcoDrawCB *cb, const RdFoldStrips *s);

/* the present's count: one a present while the switch is on (taken, or the
 * first refusal's reason), the 10 s line's clause and --stats */
void rd__present_fold_note(bool taken, const char *why);
/* "present fold: N of M presents read SCENE through g; first refusal: R" into
 * out, the window's counts then cleared */
void rd__present_fold_line(char *out, size_t size);

/* rd_replay_fold.inc: the replay's exact viewport and FrameCB for target tc
 * in cl; a hardware sprite's pair expanded as doScreen does on a target of
 * scale (sx, sy) */
void rd__replay_fold_frame(RhiCommandList cl, const RdTargetRec *tc, float ox, float oy);
uint32_t rd__replay_fold_sprite(const RdScreenVtx v[2], float sx, float sy,
                                struct IcoSpriteVertex *o);

/* rd_present.c: the self-test's two present blits with the present's
 * transform (its box, crop, mirror, turns, tone) into dst (the output's
 * format, *w x *h): src read as DISPLAY (sw x sh) by the box blit, or with
 * fold set src read as SCENE by blit_fold_ps with those words; false when
 * no output is known yet */
bool rd__present_fold_test_blit(RhiCommandList cl, RhiTexture src, uint32_t sw, uint32_t sh,
                                RhiTexture dst, const struct IcoDrawCB *fold);
bool rd__present_fold_test_out(RhiFormat *fmt, uint32_t *w, uint32_t *h);

/* rd_present.c: the present's box at one DISPLAY texel a pixel for DISPLAY
 * of tw x th (the plan's prediction; the present checks its own box) */
bool rd__present_fold_box(uint32_t tw, uint32_t th);

#endif /* PORT_RENDER_RD_PRESENT_FOLD_H */
