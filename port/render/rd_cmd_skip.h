/*
 * port/render/rd_cmd_skip.h
 *
 * A VU draw's plan kept by its every input word (docs/port/RENDER_PERF.md
 * "The walk's CPU", "A VU draw's plan kept by its inputs").
 *
 * rd_replay_vu.c plans a VU draw's passes (vuPlan: the screen planner, the
 * alpha plan under the command's As range, the VU keys and the pixel side at
 * a fractional scale, the exact blend's and the two-pass blend's expansion)
 * for every draw it makes, a code 36 batch's cut draw and kick draw each,
 * and again in the fuse verdicts of each code 36 command (its cut's and
 * kick's plans, compared and discarded): about five plans a command in the
 * Mali fixtures, of 72-102 distinct states, programs and clip planes in a
 * picture.  The plan is a pure function of the words below (read from the
 * code of every function it calls), so a call whose words equal those of a
 * plan kept in the memo takes that plan's passes, and the counts its
 * planner would have added; any other call plans and is kept.  The key is
 * the words themselves, compared whole: no counter, epoch or serial stands
 * for any of them, so a write the memo did not see cannot make it answer
 * for other words.
 *
 * The plan's every input word (RdPlanKey):
 *   - the state block's draw state (RdDrawState, its pad byte cleared) and,
 *     under TME, its texture's id; the rest of the block (UV offset,
 *     targets, GS size, offset, scissor, IIP, AA1, TEX1's mipmap fields) the
 *     plan does not read;
 *   - the program, the vertex shader, whether VuCB has a clip plane
 *     (batch[2]), the command's As range;
 *   - the colour target's format and scale (its sx, sy bits) and the depth
 *     format;
 *   - under TME the texture's record: whether it exists, its kind, format,
 *     source format, pack replacement flag and GS levels (an R8 or sheet
 *     texture, whose pixel shader reads more of its record, is planned
 *     every time, never kept);
 *   - the renderer's: the profile's alpha plan and fractional-scale planes,
 *     the preset, the blend's exact mode, GS state as shader data and its
 *     premultiplied and DATE words, whether a device exists, whether
 *     vu_np_ps and the attachment read twins of vu_np_ps and vu_texa_np_ps
 *     are made, no dual-source blending, the storage pass merge, the pass's
 *     sample count, dynamic blend state, the alpha test's merge
 *     (rd__set_alpha_merge);
 *   - the replay's: the pass open, readable, a storage pass, DATE through
 *     the stencil bit and the shadow tiles' test for the draw, and the open
 *     pass's colour target (whether it exists, its format, its usage).
 * The planner's counts (RdPerfRecord alphaOnePass, alphaOpaque) are kept
 * with the plan and added again where it is taken; its once-a-run lines
 * were said when the plan was made.
 *
 * Under the tests' ICO_RD_CMDSKIP: unset or 1 the memo; 0 every call
 * planned (still counted); check: a kept plan is planned again too, the two
 * compared (pass count, every field of every pass, the counts), a
 * difference counted, said once with its key, and the planned one used.
 * ICO_RD_CMDSKIP_DROP=N (the tests' mutation): key word N cleared before
 * the look-up, as a key without that word would have it; under check a
 * word the plan reads then shows as differences.
 *
 * The counts: each replay's plans asked and kept, and (rd_native.h
 * rd__native_lerp_take) the code 36 cut rule's look-ups and the loop steps
 * its loop form took for them, handed over at the next replay's first plan
 * into the 10 s render CPU line's clause (rd_walk_cost.h) and the run's
 * totals (rd_cmd_skip_totals: rd_replay_tool --stats).  Render thread.
 */
#ifndef ICO_RENDER_RD_CMD_SKIP_H
#define ICO_RENDER_RD_CMD_SKIP_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

struct Replay;    /* rd_replay.h */
struct DrawSetup; /* rd_replay.h */

/* the passes a kept plan holds (a plan of more is planned every time) */
#define RD_CMDSKIP_PASSES 4
/* the memo's slots (direct-mapped by a few of the key's words) */
#define RD_CMDSKIP_SLOTS 256u

typedef struct RdPlanKey {
    uint32_t ds[7];     /* RdDrawState, test._pad 0 */
    uint32_t tex;       /* RdStateBlock.tex under TME, else 0 */
    uint32_t draw;      /* prog | vs << 8 | plane << 16 */
    uint32_t alpha;     /* the As range: lo | hi << 8 */
    uint32_t colorFmt;  /* the colour target's RhiFormat */
    uint32_t depthFmt;  /* RhiFormat */
    uint32_t sx, sy;    /* the colour target's scale, its float's bits */
    uint32_t texRec;    /* under TME: 1 a record | kind << 8 | format << 16 | src << 24 */
    uint32_t texRec2;   /* under TME: replacement | gsLevels << 8 | gsReduced << 16 */
    uint32_t flags;     /* the renderer's and the replay's booleans (rd_cmd_skip.c) */
    uint32_t modes;     /* dstMode | passSamples << 8 */
    uint32_t preset;    /* RdPreset */
    uint32_t passFmt;   /* the open pass's colour target: 1 a record | RhiFormat << 8 */
    uint32_t passUsage; /* its dstUsage */
} RdPlanKey;

#define RD_CMDSKIP_KEY_WORDS ((uint32_t)(sizeof(RdPlanKey) / sizeof(uint32_t)))

/* vuPlan: the passes of a VU draw under state s, through the memo */
int rd__cmdskip_plan(const struct Replay *r, const RdStateBlock *s, const struct DrawSetup *ds,
                     uint8_t prog, uint8_t vs, bool plane, RdAlphaRange as, RdDrawPass dp[8]);
/* the same planned every time, never kept (the memo's own miss path) */
int rd__cmdskip_plan_compute(const struct Replay *r, const RdStateBlock *s,
                             const struct DrawSetup *ds, uint8_t prog, uint8_t vs, bool plane,
                             RdAlphaRange as, RdDrawPass dp[8]);
/* the key of a call (false: one the memo never keeps) */
bool rd__cmdskip_key(const struct Replay *r, const RdStateBlock *s, const struct DrawSetup *ds,
                     uint8_t prog, uint8_t vs, bool plane, RdAlphaRange as, RdPlanKey *k);

enum { RD_CMDSKIP_ON = 0, RD_CMDSKIP_OFF = 1, RD_CMDSKIP_CHECK = 2 };

/* the mode (ICO_RD_CMDSKIP, read once) and the tests' hooks: a mode set
   (-1 back to the env word's), key word drop (-1 none), every slot
   forgotten */
int rd__cmdskip_mode(void);
void rd__cmdskip_set_mode(int mode);
void rd__cmdskip_set_drop(int word);
void rd__cmdskip_forget(void);

typedef struct RdCmdSkipTotals {
    uint64_t replays;           /* replays with a plan asked */
    uint64_t asked, kept;       /* plans asked, and taken from the memo */
    uint64_t checked, differ;   /* under check: kept plans planned again, and differing */
    uint64_t cutAsks, cutSteps; /* the cut rule's look-ups, the loop form's steps */
} RdCmdSkipTotals;

/* the run's totals, the replay being counted handed over first */
void rd_cmd_skip_totals(RdCmdSkipTotals *out);

/* rd_pipeline.c: the alpha test's merge (rd__set_alpha_merge), a plan's
   input word */
bool rd__alpha_merge_on(void);

#endif /* ICO_RENDER_RD_CMD_SKIP_H */
