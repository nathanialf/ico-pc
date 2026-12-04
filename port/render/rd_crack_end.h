/* rd_crack_end.h: the crack fill at the end (port/render/rd_crack_end.c;
 * docs/port/RENDER_PERF_2.md "The crack fill at the end").
 *
 * The crack fill above 1x (rd_crack_fill.c) is a full-size pass of its own on
 * SCENE after lists 4-6: SCENE's colour copied, then crack_fill_ps reads the
 * copy and SCENE's depth and writes each crack its nearer end's colour.  A
 * crack is marked by the depth alone (a texel no draw covered, depth 0, or a
 * texel behind both ends of a short run by a step: crack_test.hlsli), and the
 * depth stays in SCENE to the frame's end, so the same test can be made at
 * the frame's last read of SCENE (on the depth as the frame ends: a later
 * draw that wrote it is seen as that draw's surface).
 * Where the present fold (rd_present_fold.h) takes DISPLAY from SCENE, that
 * read is blit_fold_ps (the present's own draw, or DISPLAY drawn on demand):
 * with the end fill it runs the fill's test at each middle texel and reads
 * the crack's nearer end instead, and the fill's own pass is not drawn.
 *
 * What changes in the picture: a crack takes its neighbour's colour as the
 * frame ends instead of as lists 4-6 left it, so where a later draw (the
 * glow's add, the aura's paste, list 11's 2D) covered a crack or its
 * neighbour differently, the crack shows the neighbour's finished texel; the
 * glow's and the aura's reads of SCENE see the cracks unfilled.
 *
 * The decision is made at the fog (the fill's arming): the end fill is
 * owed when the switch is on, its self-test passed, the present fold wanted
 * and the replay before folded its reduction without strips.  At the
 * reduction (rd_present_scene.c rd__present_scene_skip) a fold debt without
 * strips takes it (the debt carries the fill's words); anything else draws
 * the owed fill there, in its own pass before the reduction, counted by
 * reason (and at the walk's end where no reduction came).  The store plan
 * keeps SCENE's depth stored to the replay's end while the fill is owed.
 *
 * Switch: ICO_RD_CRACK_END=0|1|sabotage (tests and the bench only; no config
 * key): on by default in a release candidate (ICO_RC_TOOLS), off in a
 * release.  sabotage gives the self-test's end arms a reach of 0, which
 * must then refuse. */
#ifndef PORT_RENDER_RD_CRACK_END_H
#define PORT_RENDER_RD_CRACK_END_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

struct Replay;
struct RdFoldStrips; /* rd_present_fold.h */

/* blit_fold_ps's g_blend.w: the end fill on (bit 16), EARLY (bit 2) */
#define RD_CRACK_END_ON 0x10000u

/* why a replay with a fill did not take the end fill (the 10 s line's first
 * refusal, rd__crack_end_why_text) */
enum {
    RD_CE_WHY_NONE = 0,
    RD_CE_WHY_OFF,    /* the switch off */
    RD_CE_WHY_TEST,   /* its self-test not passed */
    RD_CE_WHY_FOLD,   /* the present fold not wanted (off, or its self-test refused) */
    RD_CE_WHY_PREV,   /* the replay before did not fold its reduction without strips */
    RD_CE_WHY_STRIPS, /* the open border's strips (their columns are not tested) */
    RD_CE_WHY_KEPT,   /* the reduction drawn (the present fold's plan kept it) */
    RD_CE_WHY_NOFOLD, /* the reduction not drawn, but read through blit_scene_ps */
    RD_CE_WHY_END,    /* no reduction before the walk's end */
    RD_CE_WHY_COUNT
};

const char *rd__crack_end_why_text(int why);

/* 0 off, 1 on, 2 sabotage: the default or ICO_RD_CRACK_END (said once) */
int rd__crack_end_mode(void);
/* the bench: -1 the default again, 0 off, 1 on (a sabotage stays) */
void rd__crack_end_force(int mode);

/* the store plan's scan, before the walk: this replay will owe the end fill
 * if its fog arms the fill (no counting) */
bool rd__crack_end_expected(void);
/* rd_crack_fill.c rd__crack_fill, the fill past its gates: true when it is
 * owed at the end (not armed); resolved the MSAA epoch closed before the fog */
bool rd__crack_end_owe(bool resolved);
/* the fill owed at the end in this replay and not yet taken or drawn */
bool rd__crack_end_owed(bool *resolved);
/* rd_present_scene.c at the reduction: a fold debt of SCENE sc with strips
 * st takes the owed fill (true, words the debt's g_blend); else, or without
 * a debt (rd__crack_end_settle), the owed fill drawn here */
bool rd__crack_end_take(struct Replay *r, const RdTargetRec *sc, const struct RdFoldStrips *st,
                        uint32_t words[4]);
void rd__crack_end_settle(struct Replay *r, int why);
/* the predictor's input: this replay's reduction folded without strips */
void rd__crack_end_fold_seen(bool clean);

/* rd_crack_fill.c: the words for SCENE tc (the reach, the share, EARLY) */
void rd__crack_fill_end_words(const RdTargetRec *tc, uint32_t words[4]);
/* rd_crack_fill.c: the owed fill drawn now in its own pass (armed as at the
 * fog, drawn as at the walk's end) */
void rd__crack_fill_mopup(struct Replay *r, bool resolved);

/* the self-test (once, before a replay: rd_present_fold.c
 * rd__present_fold_due); 0 not run, 1 passed, 2 refused */
void rd__crack_end_due(void);
int rd__crack_end_test_state(void);
/* the bench's and --stats' counts since start */
void rd__crack_end_counts(uint64_t *fills, uint64_t *late);
/* the 10 s line (rd_present_scene.c tenSeconds) */
void rd__crack_end_line(char *out, size_t size);

/* the depth bound with SCENE's colour where the debt took the end fill:
 * the group for blit_fold_ps (t1 colour, s1 sampler, t2 SCENE's depth) */
RhiBindGroup rd__crack_end_group(RhiTexture color, RhiSampler s, RhiTexture depth);

#endif
