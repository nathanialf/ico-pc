/* rd_perf_split.h: three of the 10 s block's lines that split a figure the
 * other lines give whole (docs/port/RENDER_PERF.md, "The split lines"):
 *
 *   VU pre-pass: the record of K of M replays ended before the one before
 *     ended (its end stamped at the compute stage, by 1.20 ms on average
 *     where it did; a driver that writes that stamp at the pipeline's end
 *     reads 0 of M)
 *   shadow levels a picture (510 timed replays, 509 with the levels; GPU ms,
 *     each pass timed apart): SHADOW0 step 1.20 ms, tent 2.24 ms; SHADOW1
 *     step 0.31 ms, tent 0.35 ms; SHADOW2 step 0.08 ms, tent 0.09 ms; all
 *     4.27 ms in 6.0 passes
 *   stores a picture by target (510 timed replays; MB of colour/depth each
 *     piece's render passes stored, by its class and colour target, the
 *     largest first): list 0 SCENE 9.7/12.2, uploads 15.5/0.0, ... (8 of
 *     14; all 86.9/22.2 MB)
 *
 * The first reads each record's RdPerfRecord.gpuStageValid / gpuStageLeadNs
 * (the pre-pass's end at the compute stage against the replay before's last
 * stamp, rd_perf.c), whether a picture's VU record ran beside the picture
 * before's fragment work (the barrier scopes, rhi_tile_rule.h); the other
 * two read the timed replays' pieces (rd_perf_passes_of): the shadow
 * levels' passes by RdPerfPass.sub (rd_shadowres.c: each level's step and
 * tent), and the stores (RdPerfPass.colorStoreKB, depthStoreKB) by the
 * piece's label (the classes line's names: "list 0", an effect, a kind) and
 * colour target.  The window adds
 * every record and every timed replay's pieces (window_perf_rank.c) and
 * prints the lines with the block's others.  Pure apart from the label and
 * name callbacks (port/render/test/rd_perf_split_test.c). */
#ifndef RD_PERF_SPLIT_H
#define RD_PERF_SPLIT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd.h"

/* the shadow levels (RD_TARGET_SHADOW0 ..) */
#define RD_PERF_SPLIT_LEVELS 3
/* the store entries a block keeps (class and target pairs; more are summed
   into the line's whole) */
#define RD_PERF_SPLIT_STORES 64
/* the entries the store line names */
#define RD_PERF_SPLIT_STORE_TOP 8

typedef struct RdPerfSplitStore {
    char label[40]; /* the piece's label (RdPerfSplitLabel) */
    uint8_t target; /* RdPerfPass.target */
    double colorKB, depthKB;
} RdPerfSplitStore;

typedef struct RdPerfSplit {
    /* the pre-pass's compute-stage stamp: the records that had it read
       against the replay before, those that ended before that one ended, and
       those ones' lead summed, ms */
    uint32_t stageN, stageBefore;
    double stageLeadMs;
    /* the timed replays added, and those with a shadow level's pass */
    uint32_t timed, srTimed;
    double srMs[RD_PERF_SPLIT_LEVELS][2]; /* [level][0 step, 1 tent] */
    double srPasses;
    /* the stores */
    uint32_t storeN;
    RdPerfSplitStore store[RD_PERF_SPLIT_STORES];
    double colorKB, depthKB; /* every piece's, the entries' and the rest */
} RdPerfSplit;

/* a piece's label (rd_perf_pass_label: "list 0", "aura", "upload") and a
   target's name (rd_perf_target_name: "SCENE", "none") */
typedef int (*RdPerfSplitLabel)(const RdPerfPass *p, char *buf, size_t n);
typedef const char *(*RdPerfSplitName)(int code);

void rd_perf_split_reset(RdPerfSplit *s);
/* one record (every one the window takes) */
void rd_perf_split_record(RdPerfSplit *s, const RdPerfRecord *r);
/* one timed replay's pieces (rd_perf_passes_of); label names the stores'
   entries (NULL: "piece") */
void rd_perf_split_pieces(RdPerfSplit *s, const RdPerfPass *p, uint32_t n, RdPerfSplitLabel label);

/* The lines without "window: " (the length written, as snprintf; 0 and an
   empty buf when the block has nothing for the line: no record with the
   stamp, no timed shadow level's pass, no timed replay) */
int rd_perf_split_stage_text(const RdPerfSplit *s, char *buf, size_t n);
int rd_perf_split_shadow_text(const RdPerfSplit *s, char *buf, size_t n);
int rd_perf_split_store_text(const RdPerfSplit *s, RdPerfSplitName name, char *buf, size_t n);

#endif
