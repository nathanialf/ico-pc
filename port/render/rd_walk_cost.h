/*
 * port/render/rd_walk_cost.h
 *
 * The render thread's walk, its CPU work counted where a cut leaves the
 * commands the GPU gets unchanged (docs/port/RENDER_PERF.md "The walk's
 * CPU"), and the clauses it adds to the 10 s render CPU line
 * (rd_vis_cost.h):
 *
 * - the VU pre-pass's recording (rd_replay_vu.c vuPrepassRun) by part: its
 *   entries (every mesh, grid and particle command's source, rows and
 *   record), its pipelines (each entry's record stages looked up), its
 *   items (each stage's VuCB into the ring and its group), the batches'
 *   sort and their draws; and the stages' look-ups made against those the
 *   memo below answered:
 *
 *     ; the pre-pass 1.85 ms a picture over 172 pictures: entries 0.60,
 *     pipelines 0.05 (120 looked up, 2145 from the memo), items 0.70, sort
 *     0.10, batch draws 0.40
 *
 * - the VU commands' blocks written outside the ring: each source's VuCB
 *   built where the source holds it (rd_replay_vu.c vuSource), a VuBoneCB
 *   built where the ring holds it, a draw the merge holds built in its
 *   run's slot (vuRunTake), against the form through the stack (a VuCB
 *   zeroed and copied a source, a VuBoneCB zeroed, filled and copied, a
 *   held draw built and copied a take); the ring's bytes, their order and
 *   offsets the same:
 *
 *     ; the VU blocks' copies outside the ring 760 KB a picture of the
 *     stack form's 3270 KB (962 sources, 54 with a VuBoneCB, 860 merge
 *     takes)
 *
 * - the VU draws' plans (rd_cmd_skip.h): those asked a picture and those
 *   taken from the memo, kept under every input word the same; and the
 *   code 36 cut rule's bound looked up a picture (rd_native.h
 *   rd__native_lerp_worst) with the loop steps its loop form took for
 *   those look-ups, now left out:
 *
 *     ; the VU plans 1240 a picture, 1105 of them kept from an equal key;
 *     the cut rule's bound 60 looked up a picture (1.20 M loop steps left
 *     out)
 *
 * - the pipeline look-ups a picture and those the calling thread's last
 *   hit answered: its cache entry, which never moves, compared with the key
 *   before any hash (rd_pipeline.c rd__get_pipeline; the same entry the
 *   probe finds, keys being unique in the cache):
 *
 *     ; the pipeline look-ups 2416 a picture, 1300 of them answered by the
 *     last hit's entry (no hash)
 *
 * - the VuCB copies the walk makes between a command's source and its
 *   draws' blocks (rd_replay_vu.c: doVuDraw's under the pre-pass's record
 *   words, vuDraw's a draw, which adds the draw's own flags), against the
 *   copying form's (a copy of the command's VuCB a command and one more for
 *   each of its once, fused, cut and kick draws, before vuDraw's); the
 *   bytes the draws read the same:
 *
 *     ; the commands' VuCB copies 1100 a picture of the copying form's 3900
 *
 * - the VU passes' DrawCBs (rd_walk_keep.h): those asked a picture, those
 *   in the memo's reach (a VU pixel shader's pass over no texture or an
 *   image) and those taken from the memo, kept under every input word the
 *   same:
 *
 *     ; the VU DrawCBs 1900 a picture, 1850 in the memo's reach, 1700 of
 *     them kept from an equal key
 *
 * The pre-pass's memo.  An entry's record stages' pipeline keys are a pure
 * function of its pre-pass entry, its rule stage and whether it has ticks
 * (rd_replay_vu.c vuPreKeys: every other field of the keys is the
 * renderer's state, which no look-up in the loop changes), so within one
 * pre-pass the first entry of each such tuple looks its keys up and every
 * later one takes that answer: whether all of them were made, and the
 * pipeline the last found one names, which a look-up's hit hands the pass
 * ring (rd__pipeline_hit_note; outside the lists that is all a hit does
 * besides its count).  No pipeline is made, bound or left out that the
 * look-ups would not have made, bound or left out.
 */
#ifndef ICO_RENDER_RD_WALK_COST_H
#define ICO_RENDER_RD_WALK_COST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    RD_WALK_PRE_ENTRIES = 0, /* step 1 and 2: the entries, their rows, the record */
    RD_WALK_PRE_PIPES,       /* step 3: the slots and the stages' pipelines */
    RD_WALK_PRE_ITEMS,       /* passes V and T less their sorts and batch draws */
    RD_WALK_PRE_SORT,        /* preBatchesDraw's sort */
    RD_WALK_PRE_DRAWS,       /* preBatchesDraw's batch draws */
    RD_WALK_PRE_PARTS
};

typedef struct RdWalkCost {
    uint64_t prePictures;            /* pre-passes recorded */
    double preMs[RD_WALK_PRE_PARTS]; /* their parts' time in all */
    uint64_t preLooked, preMemo;     /* the stages' look-ups made, and answered by the memo */
    /* the VU commands' blocks (rd_replay_vu.c vuSource, vuRunTake): the
     * replays counted, their sources, VuBoneCBs built and merge takes, and
     * the bytes those wrote outside the ring against the stack form's */
    uint64_t vuPictures, vuSources, vuBoneBlocks, vuTakes, vuBytes, vuBytesStack;
    /* the VU draws' plans (rd_cmd_skip.h): the replays counted, the plans
     * asked and kept; the cut rule's look-ups and the loop form's steps */
    uint64_t planPictures, planAsked, planKept, cutAsks, cutSteps;
    /* the pipeline look-ups (rd_pipeline.c rd__get_pipeline, every thread's,
     * folded a picture by rd_cpu_picture): the pictures, the look-ups, and
     * those the thread's last hit's entry answered without the hash */
    uint64_t pipePictures, pipeLookups, pipeLast;
    /* the VU passes' DrawCBs (rd_walk_keep.h): the replays counted, the
     * DrawCBs asked, in the memo's reach and kept */
    uint64_t cbPictures, cbAsked, cbReach, cbKept;
    /* the commands' VuCB copies (rd_replay_vu.c): the replays counted, the
     * copies made and the copying form's */
    uint64_t copyPictures, copies, copiesStack;
} RdWalkCost;

/* one pre-pass's parts (ms) and its stages' look-ups (render thread) */
void rd_walk_cost_prepass(const double ms[RD_WALK_PRE_PARTS], uint32_t looked, uint32_t memo);
/* one replay's VU blocks (render thread) */
void rd_walk_cost_vu(uint32_t sources, uint32_t boneBlocks, uint32_t takes, uint64_t bytes,
                     uint64_t bytesStack);
/* one replay's VU plans and cut rule look-ups (render thread; pictures 0:
   look-ups outside a replay's plans) */
void rd_walk_cost_plans(uint32_t pictures, uint64_t asked, uint64_t kept, uint64_t cutAsks,
                        uint64_t cutSteps);
/* the VU blocks' replays and bytes outside the ring since the start (never
   zeroed: rd_replay_tool --stats; any thread) */
void rd_walk_cost_vu_totals(uint64_t *pictures, uint64_t *bytes, uint64_t *bytesStack);
/* one picture's pipeline look-ups and those answered by the last hit */
void rd_walk_cost_pipes(uint32_t lookups, uint32_t last);
/* one replay's VuCB copies in the walk and the copying form's (render
   thread) */
void rd_walk_cost_vu_copies(uint32_t copies, uint32_t copiesStack);
/* those since the start (never zeroed: rd_replay_tool --stats; any
   thread) */
void rd_walk_cost_vu_copy_totals(uint64_t *pictures, uint64_t *copies, uint64_t *copiesStack);
/* one replay's VU DrawCBs asked, in the memo's reach and kept (render
   thread) */
void rd_walk_cost_cbs(uint32_t pictures, uint64_t asked, uint64_t reach, uint64_t kept);
/* the sums since the last take, then zeroed (any thread) */
void rd_walk_cost_take(RdWalkCost *out);
/* the clauses after the render CPU line's own ("; the pre-pass ..."),
 * appended at out + at; the new length (cut at cap - 1) */
size_t rd_walk_cost_text(const RdWalkCost *c, char *out, size_t cap, size_t at);

/* ------------------------------------------------- the pre-pass's memo */
#define RD_PRE_MEMO_TUPLES 1024u /* (pre-pass entry << 2 | ticks << 1 | particle) */

typedef struct RdPreMemoSlot {
    uint32_t stamp;  /* the pre-pass it was filled in */
    uint32_t lastId; /* the last found pipeline's id, 0 none */
    uint8_t tag;     /* the rule stage's vertex shader */
    uint8_t made;    /* every look-up made (or gathered) */
    uint8_t lastAt;  /* its key's index, 0xFF none */
    uint8_t looked;  /* the look-ups the loop made */
} RdPreMemoSlot;

typedef struct RdPreMemo {
    uint32_t stamp;
    uint32_t looked, memo; /* this pre-pass's look-ups made and answered */
    RdPreMemoSlot slot[RD_PRE_MEMO_TUPLES];
} RdPreMemo;

/* key k of the entry's n: its pipeline's id (0 none) and *made (the id, or
 * the start-up set gathering) */
typedef uint32_t (*RdPreLook)(void *ctx, uint32_t k, bool *made);
/* what a hit of key k naming pipeline id does besides its count */
typedef void (*RdPreNote)(void *ctx, uint32_t k, uint32_t id);

/* a pre-pass begins: every slot forgotten, the counts zeroed */
void rd_pre_memo_begin(RdPreMemo *m);
/* whether the entry's n keys (n <= 8) are all made: the loop of look-ups
 * stopping at the first not made, or the answer of the tuple's first entry
 * this pre-pass (tag the same), its last found pipeline noted again;
 * *failedAt the key not made when the loop ran and stopped, else n */
bool rd_pre_memo_made(RdPreMemo *m, uint32_t tuple, uint8_t tag, uint32_t n, RdPreLook look,
                      RdPreNote note, void *ctx, uint32_t *failedAt);

#endif /* ICO_RENDER_RD_WALK_COST_H */
