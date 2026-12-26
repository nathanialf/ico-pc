/* rd_perf_more.h: the cost counters' block sums and the window's two lines
 * that rank pixel and vertex costs per device (issue 179;
 * docs/port/ANDROID_DIAGNOSTICS.md, "The cost counters" and "Comparing two
 * logs").
 *
 * The renderer counts per replay into its record (rd.h RdPerfRecord:
 * noDual*, breakN, breakKB, listBox*, vuListTris; rd_perf_hooks.c and the
 * one-line calls in rd_fx_plan.c, rd_replay_vu.c and rd_vis.c); the window
 * adds every record into a block (rd_perf_more_add, window_perf_rank.c)
 * and prints at each 10 s block ("window: " before each):
 *   costs a picture: two-pass blend 3.0 draws drawn twice (2.1k triangles'
 *     vertex work twice), 1.0 drawn once by the colour pass; SCENE's pass
 *     ended mid-picture 3.0 times (DATE 2.0, 9.2 MB [after: a DATE snapshot
 *     2.0; begun again: the same state 2.0; under: the lists 2.0]; again
 *     1.0, 4.5 MB [begun again: another depth 1.0; under: fog 1.0]);
 *     DATE snapshots 3.0 (the first 1.0, an alpha write since 2.0), 0.0
 *     reused, 0.0 composites with an empty box; boxes against triangles:
 *     list 0 52.1k triangles in 1.85 Mpx of boxes (3.9 times its target's
 *     0.47 Mpx GS; 112 draws, 6 without a box), list 3 ...
 *   compare: stage 42 scene (24a4demo): 91 pictures (0 keep frames); a
 *     picture 52.1k triangles, 351 draws, 21.2 passes, 3.0 breaks; GPU ms
 *     a picture: span 109.9, before list 0 4.3, list 0 76.5, list 3 10.1,
 *     aura 5.5, reduction 4.3, glow 0.0, crack fill 0.0, present 2.9,
 *     pre-pass 6.2; vertex invocations a picture: the pre-pass's 85k, the
 *     draws' 156k (3 a triangle; never summed); glow plans: none 91; robust
 *     access on, buffers (gpu_robust)
 * The first is the costs a device's next change would cut; the second the
 * fields two logs of the same scene (v0.11.5 against v0.11.6, two devices)
 * are compared by.  Where some of the block's pictures were drawn at the
 * in-play judge's off arm (rd_ab.h) the count says so: "(0 keep frames;
 * 31 without an attempt, timed)".  Pure (port/render/test/rd_perf_more_test.c). */
#ifndef RD_PERF_MORE_H
#define RD_PERF_MORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd.h"

/* The break's reason from the first piece of GPU work after SCENE's pass
 * (rd.h RdPerfPass's kind, target code and effect: RD_BREAK_*) */
int rd_perf_break_of(int kind, int target, int post);
/* "DATE", "shadow", "aura", "reduction", "crack fill", "glow", "lamps",
 * "copies", "present", "again", "other" */
const char *rd_perf_break_word(int why);
/* The first piece's name (rd.h RD_BREAK_PIECE_*) from its kind, target
 * code and effect, and the words for it and for a RD_BREAK_SUB_* */
int rd_perf_break_piece(int kind, int target, int post);
const char *rd_perf_break_piece_word(int piece);
const char *rd_perf_break_sub_word(int sub);

/* A render pass as rd_replay.c beginPass begins it (rd_perf_hooks.h
 * rd__perf_hooks_scene) */
typedef struct RdPerfSceneDesc {
    uint32_t color; /* the colour texture's id */
    uint32_t depth; /* the depth target's id, 0 none */
    bool storage, ms, depthRead;
    bool clears; /* its colour or depth loaded by a clear */
} RdPerfSceneDesc;

/* What SCENE's pass begun again (next: NULL when a unit began its own)
 * changed against SCENE's last pass of beginPass's (last: NULL none), in
 * that order: a clear, the colour texture, the storage read, the MSAA
 * epoch, the depth, its read; with the same state the note of who ended
 * it (endNote, RD_BREAK_SUB_*, -1 none) where nothing came between
 * (again), else after a unit's own pass (lastUnit), else the same state */
int rd_perf_break_restart(const RdPerfSceneDesc *next, const RdPerfSceneDesc *last, bool again,
                          int endNote, bool lastUnit);

/* The screen box of a VU draw: the box (lo, hi: x, y, z, w lanes) under
 * the clip position h = m[0] x + m[1] y + m[2] z + m[3] w (VU memory
 * 16..19, columns; w = 1, or for the scissor mode the box's w range: 16
 * corners), projected (x / w, y / w) and clipped to the rectangle x0..x1,
 * y0..y1 (GS pixels, rd_vis.h RdVisRect): its area in GS pixels; the whole
 * rectangle when a corner is at or behind the eye or not finite */
double rd_perf_box_area(const float (*m)[4], const float *lo, const float *hi, bool scissor,
                        double x0, double y0, double x1, double y1);

/* A block's sums (the window's; rd_perf_more_reset empties it) */
typedef struct RdPerfMore {
    uint32_t n, keep, gpuN;
    uint32_t abOff;    /* the records drawn with an attempt at its off arm (rd_ab.h) */
    uint32_t prepassN; /* the records added with the pre-pass on */
    double tris, draws, passes;
    double noDualPairs, noDualColour, noDualTris;
    double breakN[RD_BREAK_COUNT], breakKB[RD_BREAK_COUNT];
    double breakPiece[RD_BREAK_COUNT][RD_BREAK_PIECE_COUNT];
    double breakSub[RD_BREAK_COUNT][RD_BREAK_SUB_COUNT];
    double breakPost[RD_BREAK_COUNT][RD_BREAK_POSTS];
    double dateSnaps, dateWhy[RD_DATE_RETAKE_COUNT], dateReused, boxEmpty;
    double listBoxPx[RD_LIST_COUNT], listBoxDraws[RD_LIST_COUNT], listBoxNone[RD_LIST_COUNT];
    double listTris[RD_LIST_COUNT];
    uint32_t listTargetPx[RD_LIST_COUNT]; /* the last seen */
    double preVerts, drawInv;
    double nativeTris, nativeInv; /* the native draw's, in pictures without the pre-pass */
    double leftOut;               /* RdPerfRecord.vuTrisLeftOut summed */
    double shareSaved;            /* RdPerfRecord.vuShareSaved summed (rd_vu_share.h) */
    /* GPU ms over the gpuN records with GPU times */
    double gpuMs, uploadMs, prepassMs, presentMs, listMs[RD_LIST_COUNT];
    double postMs[RD_PERF_POST_COUNT];
    uint32_t glowPlan[RD_GLOW_LIGHT_OFF + 1]; /* records by RdPerfRecord.glowLight */
} RdPerfMore;

void rd_perf_more_reset(RdPerfMore *b);
/* one record in; prepass: the VU pre-pass on (the draws then run
   vu_main_vs three times a triangle, else the programs' own nine) */
void rd_perf_more_add(RdPerfMore *b, const RdPerfRecord *r, bool prepass);
/* the draws' vertex shader invocations of a record: 3 a triangle with the
   pre-pass (vu_main_vs, no vertex reuse: index kick * 4 + corner), 9
   without (window_scene.h) */
uint64_t rd_perf_more_draw_invocations(uint64_t tris, bool prepass);
/* the same after the index compaction (rd_vu_compact.h): leftOut of the
   tris a filler of one invocation (the GPU reusing an index within a
   triangle), the others 3: 3 tris - 2 leftOut with the pre-pass (leftOut
   at most tris), 9 a triangle without */
uint64_t rd_perf_more_draw_invocations_left(uint64_t tris, uint64_t leftOut, bool prepass);
/* a replay's vertex work: the pre-pass's vertices where it ran; without it
   the native draw's own (at most) and 9 a triangle of the draws left on the
   reference path */
uint64_t rd_perf_more_vu_invocations(const RdPerfRecord *r, bool prepass);
/* rd_perf_more_draw_invocations_left less the invocations the shared vertices' lists saved
 * (RdPerfRecord.vuShareSaved, rd_vu_share.h; with the pre-pass alone, at
 * least 0) */
uint64_t rd_perf_more_draw_invocations_shared(uint64_t tris, uint64_t leftOut, uint64_t saved,
                                              bool prepass);

/* The two lines' texts (after "window: "); the length written, as
   snprintf's but cut at cap - 1.  The costs line is "" with no record;
   scene: the block's scene key (window_scene_key), tiler: a tile-based GPU
   ("before list 0" as the uploads' name), robust: robust access's words
   (rhi.h RhiLimits.robustText: "on, buffers (gpu_robust)"; NULL left out:
   issue 179's question whether a slow block ran with it) */
size_t rd_perf_more_cost_text(const RdPerfMore *b, char *out, size_t cap);
size_t rd_perf_more_compare_text(const RdPerfMore *b, const char *scene, bool tiler,
                                 const char *robust, char *out, size_t cap);

#endif
