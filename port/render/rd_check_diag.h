/* rd_check_diag.h: what a failed start-up comparison drew, said in its log
 * (port/render/rd_check_diag.c; docs/port/RENDER_PERF_2.md, "A failed
 * check's diagnosis").
 *
 * Why.  On the Pixel 4 XL the native draw's start-up check and the lean
 * entries' (rd_native_selftest.c, rd_vu_lean.c) failed together in two
 * release candidates (rc39, rc48), each time on the first start after the
 * install (the pipeline cache new); rc48's next start (the cache warm)
 * passed, and four other first starts at 3040 x 1440 (rc28, rc30, rc38,
 * rc47) passed.  Both failures are the reference's LERP-blended vu_np_ps pass
 * leaving its cell without depth (the depth probe's colour drawn over it),
 * the same counts in both runs (lerp 9514; 9581 texels, the first at texel
 * 2089929, 38966245 for 1EBBF07F).  The logs cannot tell whether that pass
 * was drawn with other words, through another pipeline, through a
 * pipeline the driver built wrong on that start, or not at all.  These
 * lines say it on the next failure:
 *
 *   the passes: every VU pass a recorded replay drew (rd__vl_pass sees each
 *   one: rd_replay_vu.c), its key's words, the pipeline bound (the RHI's
 *   id) and the DrawCB's mode words, for the replay with the entries and
 *   the one without (a key or a word apart, or one id for two keys, is the
 *   renderer's; all alike, it is not);
 *
 *   the frame again through pipelines made again (rd_bench_pipes.h: every
 *   bind of a cached pipeline turned to one made from the same description
 *   at its first bind): RD_BENCH_PIPES_FRESH without the driver's pipeline
 *   cache, RD_BENCH_PIPES_CACHED through it, each picture held to the
 *   other arm's.  The fresh one the same and the cached one not: the binary
 *   the driver kept on that start; both the same: the pipeline objects the
 *   check drew with; neither: not the pipelines.
 *
 * Nothing here runs unless a check failed; nothing in play. */
#ifndef PORT_RENDER_RD_CHECK_DIAG_H
#define PORT_RENDER_RD_CHECK_DIAG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

/* How a cached pipeline was made (rd_pipeline.c keeps one a cache entry;
 * rd__pipeline_origin reads it by the RHI id), for the passes' words: rc56
 * (the Pixel 4 XL's cold first start) failed the native draw's and the lean
 * entries' checks where the reference drawn again through pipelines made
 * again one at a time gave the other arm's picture, so the lines name how
 * every pipeline a failed replay bound was made:
 *   RD_PIPE_MADE_ALONE       at a draw's first use, on the drawing thread;
 *   RD_PIPE_MADE_BATCH       in a batch on the workers (a replay's gathered
 *                            keys, the start-up set): its size and threads;
 *   RD_PIPE_MADE_BACKGROUND  the stopped start-up set's background batches;
 *   RD_PIPE_MADE_QUEUE       the twins' queue (the lean and premultiplied
 *                            entries' pipelines, the discard-free twins);
 * ms the driver's own time for it (a few hundredths: the driver's cache or
 * another pipeline's binary; -1 not known). */
enum {
    RD_PIPE_MADE_UNKNOWN = 0,
    RD_PIPE_MADE_ALONE,
    RD_PIPE_MADE_BATCH,
    RD_PIPE_MADE_BACKGROUND,
    RD_PIPE_MADE_QUEUE
};

typedef struct RdPipeOrigin {
    uint8_t how;     /* RD_PIPE_MADE_* */
    uint8_t threads; /* the batch's workers (BATCH, BACKGROUND, QUEUE) */
    uint8_t batch;   /* the batch's pipelines */
    uint8_t pad;
    float ms; /* the driver's time for this one, -1 not known */
} RdPipeOrigin;

/* rd_pipeline.c: the origin of the cached pipeline whose RHI id is id
   (false, *out zero: not the cache's) */
bool rd__pipeline_origin(uint32_t id, RdPipeOrigin *out);
/* pure: "alone at its first use in 512.7 ms", "in a batch of 4 on 4 threads
   in 0.0 ms", "in the background set's batch of 8 on 4 threads", "in the
   twins' queue's batch of 7 on 4 threads", "how not known" */
void rd__cdiag_origin_text(const RdPipeOrigin *o, char *out, size_t cap);

/* the passes recorded: 0 the last replay's (filled while recording), 1 and
   2 kept copies (rd__cdiag_keep) */
#define RD_CDIAG_PASSES 64
#define RD_CDIAG_SLOTS 3

typedef struct RdCdiagPass {
    uint8_t vs, fs, fsOut; /* fsOut: the entry a turn bound (rd__vl_pass), else fs */
    uint8_t program, blend, atst, split, ztst, zwrite, mask, nodual, date, fba;
    /* the depth and blend words as the bound pipeline holds them (the
       dynamic state's normalised away, rd__key_dynamic_normalise): the
       count of pipelines bound for two keys compares these */
    uint8_t pzt, pzw, pblend, pmask, pnodual;
    uint32_t pipe, pipeOut; /* the RHI ids, as given and as bound */
    uint32_t mode[4];       /* the DrawCB's (shader_consts.h IcoDrawCB) */
    uint32_t alpha;         /* its ALPHA register word (blend[0]) */
    RdPipeOrigin made;      /* how pipeOut was made (rd__pipeline_origin) */
} RdCdiagPass;

/* recording on or off; on, every replay's passes from its begin */
void rd__cdiag_record(bool on);
bool rd__cdiag_recording(void);
/* rd_vu_lean.c rd__vl_replay_begin: the replay's passes from none */
void rd__cdiag_replay_begin(void);
/* rd_vu_lean.c rd__vl_pass: a pass as given (its index, -1 not recorded),
   then the key and pipeline bound after the pass's turn */
int rd__cdiag_pass(const RdPipeKeyInt *k, RhiPipeline p, const struct IcoDrawCB *cb);
void rd__cdiag_pass_bound(int i, const RdPipeKeyInt *k, RhiPipeline p);
/* the last replay's passes kept in slot (1 or 2) */
void rd__cdiag_keep(int slot);
uint32_t rd__cdiag_count(int slot);
const RdCdiagPass *rd__cdiag_get(int slot, uint32_t i);
/* pure: one pass's words ("vu_np_ps vs 9 blend 4 ... pipeline 0x00100023
   mode 00000005 0 0 0 alpha 0x44 made in a batch of 4 on 4 threads in 0.0
   ms") */
void rd__cdiag_pass_text(const RdCdiagPass *p, char *out, size_t cap);
/* pure: the passes of slot a against slot b: "N passes, M keys or words
   apart (the first: pass i ...), K pipelines bound for two keys" */
void rd__cdiag_compare_text(int a, int b, char *out, size_t cap);
/* the passes of a slot, "; "-joined, cut at cap */
void rd__cdiag_passes_text(int slot, char *out, size_t cap);

/* the frame drawn again by fn (its replay and readback into px) with every
   cached pipeline bound turned to one made again (mode RD_BENCH_PIPES_FRESH
   or _CACHED), its texels held to ref: *differ apart, *turned binds
   turned, *made pipelines made, *failed not made.  False where fn failed.
   The made pipelines are destroyed by rd__cdiag_remade_end. */
typedef bool (*RdCdiagReplayFn)(void *ctx, uint8_t *px, size_t size);
bool rd__cdiag_remade(int mode, RdCdiagReplayFn fn, void *ctx, uint8_t *px, const uint8_t *ref,
                      size_t size, uint64_t *differ, uint64_t *turned, uint32_t *made,
                      uint32_t *failed);
void rd__cdiag_remade_end(void);
/* pure: "without the driver's cache: N of M texels apart from WHAT (T binds
   turned to P pipelines made again, F failed)", "not run" where !ran */
void rd__cdiag_remade_text(bool fresh, bool ran, uint64_t differ, uint64_t texels, uint64_t turned,
                           uint32_t made, uint32_t failed, const char *what, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
