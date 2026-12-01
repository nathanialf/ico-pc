/*
 * port/render/rd_perf_rare.h
 *
 * A stalled replay's list 0 named by its pipelines (issue 123).
 *
 * Issue 123's Adreno 740 hangs inside list 0's pass about every 16 s of
 * stage 12 (the kernel driver resets the GPU in about 350 ms; the clock
 * line's "the first: list 0's end", rd_perf_clock.h), and the Adreno 710 of
 * issue 211 hung three times at one place in list 0.  Which draw is running
 * at the hang is not in the log: the GPU's stamps cannot be read while it
 * runs (the single submission wait reads nothing in flight, rhi_tile_rule.h).
 * What the CPU knows is every pipeline list 0 asked for (rd_pipeline.c
 * rd__get_pipeline, through the pass ring's note, rd_passring.h
 * rd__passring_pipeline): so each replay keeps list 0's distinct pipelines
 * with their lookups (a draw or a merged run of draws each), the block (the
 * window's 10 s) counts in how many replays each pipeline was seen, and a
 * stalled replay's line lists its list 0 pipelines seen in under
 * RD_PERF_RARE_PCT % of the block's replays, then its most used ones: a
 * draw that is drawn rarely and hangs the GPU when it is shows as the rare
 * pipeline common to every stall line.  CPU-side only: nothing is asked of
 * the GPU, a few stores a lookup.  The words: "vs" the vertex entry (for a
 * VU draw the VU program's entry, its family), "fs" the fragment entry,
 * "dst" the destination read.  Vertex counts are not kept (they are the
 * draw code's, rd_replay_vu.c, not the lookup's).
 *
 * Pure C, no globals: the unit test is port/render/test/rd_perf_rare_test.c;
 * the renderer's part (the replay's table, the slots, the block) is in
 * rd_perf.c.
 */
#ifndef RD_PERF_RARE_H
#define RD_PERF_RARE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RD_PERF_RARE_KEYS 64u   /* list 0's distinct pipelines a replay keeps */
#define RD_PERF_RARE_SLOTS 128u /* its index (a power of two above KEYS) */
#define RD_PERF_RARE_BLOCK 512u /* the block's distinct pipelines counted */
#define RD_PERF_RARE_BSLOTS 1024u
#define RD_PERF_RARE_PCT 5.0   /* rare: seen in under this share of the block's replays */
#define RD_PERF_RARE_SHOW 8u   /* the rare pipelines a line lists */
#define RD_PERF_RARE_COMMON 3u /* then the most used */

typedef struct RdPerfRareKey {
    uint32_t id; /* the RHI pipeline (never 0) */
    uint16_t lookups;
    uint8_t vs, fs, dst;
} RdPerfRareKey;

typedef struct RdPerfRareReplay {
    uint32_t replay;
    uint32_t n;       /* keys held */
    uint32_t lookups; /* every lookup, the dropped included */
    uint32_t dropped; /* lookups of pipelines past RD_PERF_RARE_KEYS */
    RdPerfRareKey k[RD_PERF_RARE_KEYS];
    uint8_t at[RD_PERF_RARE_SLOTS]; /* index + 1, 0 empty */
} RdPerfRareReplay;

typedef struct RdPerfRareBlock {
    uint32_t replays; /* replays added */
    uint32_t n, dropped;
    uint32_t id[RD_PERF_RARE_BLOCK];
    uint32_t seen[RD_PERF_RARE_BLOCK]; /* the replays it was seen in */
    uint16_t at[RD_PERF_RARE_BSLOTS];  /* index + 1, 0 empty */
} RdPerfRareBlock;

/* a replay's table emptied for replay */
void rd_perf_rare_replay_reset(RdPerfRareReplay *r, uint32_t replay);
/* one lookup in list 0 */
void rd_perf_rare_replay_add(RdPerfRareReplay *r, uint32_t id, uint8_t vs, uint8_t fs, uint8_t dst);

void rd_perf_rare_block_reset(RdPerfRareBlock *b);
/* a finished replay's pipelines into the block's counts */
void rd_perf_rare_block_add(RdPerfRareBlock *b, const RdPerfRareReplay *r);
/* the replays of the block that saw pipeline id (0: none, or not counted) */
uint32_t rd_perf_rare_seen(const RdPerfRareBlock *b, uint32_t id);

/* a shader's name (NULL: numbers) */
typedef const char *(*RdPerfRareName)(uint8_t code);

/* "replay R's list 0 (stalled): ..." into buf (without "rd: "); returns
   snprintf's count */
int rd_perf_rare_text(const RdPerfRareBlock *b, const RdPerfRareReplay *r, double pct,
                      RdPerfRareName vsName, RdPerfRareName fsName, char *buf, size_t n);

/* ------------------------------------------- the pipelines new to a hang
 * The Pixel 4 XL's GPU hangs (v0.11.17's rc50, rc57 and rc58 lost the
 * device; rc42 and rc47 recovered; build-host/tmp/v01117/handbacks/LOSS3.md)
 * came at the first draws of pipelines made just before, in list 0 or past
 * it (rc58's hung in the pass holding lists 3 to 6, where list 0's line
 * above names nothing new).  So every pipeline a replay BINDS (rd_pipeline.c
 * rd__set_pipeline, after its turns: the object the GPU runs, every list,
 * the pre-passes too) is kept a second time with the list it was first
 * bound in (in RdPerfRareKey.dst, 255 outside the lists), and the run keeps
 * the replay each pipeline was first bound in.  A stalled replay's second
 * line names its pipelines first bound in it or the RD_PERF_NEW_WITHIN
 * replays before, each with how it was made (the caller's words:
 * rd_pipeline.c rd__pipeline_origin's "in a batch of 14 on 7 threads",
 * "alone at its first use", ...).  CPU-side only, a few stores a bind. */
#define RD_PERF_FIRST_SLOTS 8192u /* the run's distinct pipelines (a power of two) */
#define RD_PERF_NEW_WITHIN 2u     /* "new": first bound at most this many replays before */
#define RD_PERF_NEW_SHOW 10u      /* the new pipelines a line lists */

typedef struct RdPerfFirstMap {
    uint32_t id[RD_PERF_FIRST_SLOTS];    /* 0 empty */
    uint32_t first[RD_PERF_FIRST_SLOTS]; /* the replay it was first bound in */
    uint32_t n, dropped;                 /* held; not held (the table full) */
} RdPerfFirstMap;

/* the run's table emptied */
void rd_perf_first_reset(RdPerfFirstMap *m);
/* pipeline id bound in replay: its first replay (this one when new, and
   when the table is full: not held, counted in dropped) */
uint32_t rd_perf_first_note(RdPerfFirstMap *m, uint32_t id, uint32_t replay);
/* the replay id was first bound in, UINT32_MAX when not held */
uint32_t rd_perf_first_get(const RdPerfFirstMap *m, uint32_t id);

/* how a pipeline was made, in words, into out (the renderer's:
   rd_check_diag.h rd__cdiag_origin_text over rd__pipeline_origin); NULL:
   not said */
typedef void (*RdPerfRareOrigin)(uint32_t id, char *out, size_t cap);

/* "GPU clock: replay R's pipelines new to it (every list): K of the N it
   bound in B binds first bound in it or the 2 replays before: pipeline 238
   (vs/fs) first bound in replay R, here first in list 3, 8 binds, made
   ...; ..." into
   buf (without "rd: "); b the replay's binds (dst: the list), m the run's
   first replays; returns snprintf's count */
int rd_perf_rare_new_text(const RdPerfRareReplay *b, const RdPerfFirstMap *m, RdPerfRareName vsName,
                          RdPerfRareName fsName, RdPerfRareOrigin origin, char *buf, size_t n);

/* The renderer's part (rd_perf.c): a pipeline bound (rd_pipeline.c
   rd__set_pipeline, the recording thread): the object bound and its key's
   shaders (255 where the bind has no key) */
void rd__perf_bind_note(uint32_t id, uint8_t vs, uint8_t fs);

/* The renderer's part (rd_perf.c): a pipeline looked up (rd_passring.c
   rd__passring_pipeline, the render thread), kept while the replay is in
   list 0; the stalled replay's line from its slot, written when the clock
   line's limiter let it (k its line number, 0 none: rd_perf_clock_due) */
void rd__perf_rare_pipeline(uint32_t id, uint8_t vs, uint8_t fs, uint8_t dst);
void rd__perf_rare_stall(uint32_t slot, uint32_t replay, uint32_t k);
/* the window's 10 s block ended (any thread): the next replay starts a new
   block's counts */
void rd_perf_rare_block_end(void);

#endif /* RD_PERF_RARE_H */
