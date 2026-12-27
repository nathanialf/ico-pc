/*
 * port/platform/view_block.h
 *
 * What was in view in a slow 10 s block of play (issue 243: places that run
 * slow by their scene's own cost, where the log named the stage and no
 * more): the camera's place, direction and zoom, the models that drew the
 * most triangles, and what is known of the main scene list's GPU time.  One
 * line, by the rule the "perf ranked" line prints by (port/render/
 * rd_perf_rank.h RdPerfRankVerdict.below: the presents or the game under
 * 95 % of their rate, which is what the player asked for and the display can
 * show: slow_judge.h slow_judge_block_hz; no threshold of its own), at most VIEW_BLOCK_LINES a
 * run, the last of which says so.
 *
 * Every figure says what it is:
 *   counted   the renderer's own counts (the scene ledger's draws and
 *             triangles, the lists' triangles and screen boxes)
 *   measured  the lists' GPU time stamps, which the perf lines read already
 *   a fit     least squares of the measured list 0 time over this stage's
 *             blocks of play under one set of settings against its triangles
 *             and against its boxes: which of the two it follows.  Not a
 *             measurement, and given only where the blocks can show it
 *             (view_fit_of)
 * The boxes and the target are the game's own pixels (rd.h listBoxPx), the
 * same at every resolution.
 * No GPU time is measured a model, nor list 0's vertices apart from its
 * pixels: the port has no such query in use, and this line adds none.
 *
 * Pure (port/platform/test/view_block_test.c); window_view_block.c feeds it.
 */
#ifndef ICO_PLATFORM_VIEW_BLOCK_H
#define ICO_PLATFORM_VIEW_BLOCK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_ledger_block.h"

#define VIEW_BLOCK_LINES 720u /* two hours of slow blocks, some 700 KB */
#define VIEW_BLOCK_FIT_MIN 6u /* blocks of a stage before a fit is given */

/* The camera over the block, a sample about once a second */
typedef struct ViewCam {
    uint32_t n;
    float eye0[3], dir0[3]; /* the first sample's */
    float eye[3], dir[3];   /* the last's */
    double moved;           /* the way between the samples, the game's units */
    double turned;          /* the angles between them, degrees */
} ViewCam;

void view_cam_add(ViewCam *c, const float eye[3], const float dir[3]);

/* y against x, least squares */
typedef struct ViewFit {
    uint32_t n;
    double xMin, xMax;
    double x, y, xx, xy, yy;
} ViewFit;

/* list 0 over the blocks of play of one stage under one set of settings */
typedef struct ViewStage {
    bool open;
    int stage;
    uint64_t settings; /* what list 0's time depends on beside the scene: the
                          resolution, the preset and its rows, the API */
    ViewFit tris;      /* ms against thousands of triangles */
    ViewFit boxes;     /* ms against Mpx of screen boxes */
} ViewStage;

/* What the points can say.  VIEW_FIT_SPREAD: x hardly varied (its standard
   deviation under VIEW_FIT_MIN_SPREAD of its mean, or the base's standard
   error over the mean y, rd_perf_rank.h rd_perf_rank_fit_spread).  A time
   wholly proportional to x would then move by less than the pictures' own
   times wander from block to block (some 4 %), so a player standing still
   gave a slope made of that wander; the older rule alone lets a 2 % spread
   through in half of such runs.  VIEW_FIT_CHANCE: R^2 no higher than points
   with no relation give in one of twenty runs (*chance: 0.66 at 6 points,
   0.20 at 20; Student's t), or the time falls as x grows, which no cost
   does */
#define VIEW_FIT_MIN_SPREAD 0.05

enum { VIEW_FIT_FEW = 0, VIEW_FIT_SPREAD, VIEW_FIT_CHANCE, VIEW_FIT_GOOD };

int view_fit_of(const ViewFit *f, double *base, double *slope, double *r2, double *chance);

typedef struct ViewList0 {
    bool timed;           /* the block's pictures have GPU times */
    double ms, pictureMs; /* a picture, measured */
    double draws, tris;   /* a picture, counted */
    double boxMpx;        /* the kept draws' screen boxes, summed */
    double noBox;         /* draws without one */
    double targetMpx;     /* 0 not known */
    bool spanWaits;       /* OpenGL: the span also counts the GPU waiting for
                               commands (gl_device.c "GPU timestamps") */
} ViewList0;

/* one block of play into its stage's fits.  Another stage or other settings
   than the block before's empty them, and that block, part of it under the
   ones before, is left out */
void view_stage_add(ViewStage *s, int stage, uint64_t settings, const ViewList0 *l);

typedef struct ViewBlock {
    const char *scene; /* the perf lines' name of the scene */
    const ViewCam *cam;
    int zoomPercent; /* 100 none */
    const RdLedgerBlock *models;
    const ViewList0 *list0;
    const ViewStage *stage;
} ViewBlock;

/* the line (without "window: "); lines the run's count before this one:
   VIEW_BLOCK_LINES gives nothing, one less the sentence that it is the last */
size_t view_block_text(const ViewBlock *v, uint32_t lines, char *out, size_t cap);

#endif /* ICO_PLATFORM_VIEW_BLOCK_H */
