/* rd_plain_ab.h: the plain path's evaluator against the GPU's record, a
 * check run only under the tests' ICO_RD_PLAIN_AB=1 (rd_plain_ab.c;
 * docs/port/PIPELINES.md, "The plain path").
 *
 * For every prelit command the vertex pre-pass recorded (rd_replay_vu.c
 * vuPrepassRun, after pass T), the CPU evaluates the command's vertices
 * with rd_plain_eval (the words vu_prelit_pre_vs writes, from the same
 * VuCB and stream bytes) and its triangles with rd_plain_tri (the words
 * the rule and planes stages write into slots A and B, from the same VuCB,
 * FrameCB, card bits and marks; under the tick cameras slot C's lanes, the
 * tick stage's), and the record's planes of those vertices and slots are
 * copied for a readback.  When the frame slot comes round (its fence
 * passed) or at the replay tool's --stats (after a full wait), the GPU's
 * words are compared with the CPU's, word for word (rd_plain_compare).
 * The run's line, rd_plain_ab_stats_text: the vertices and words compared,
 * the words that differ by field, the vertices within the bound and past
 * it, and the gate's verdict under RD_PLAIN_EXACT (rd_plain_eval.h).
 * Nothing the GPU draws changes: the check only reads.  The in-play
 * record check (below) runs the same comparison on a small sample of a few
 * pictures in a release candidate. */
#ifndef PORT_RENDER_RD_PLAIN_AB_H
#define PORT_RENDER_RD_PLAIN_AB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* shader_consts.h's VuCB (port/shaders: not on every includer's path) */
struct IcoVuCB;
struct IcoFrameCB;

/* ICO_RD_PLAIN_AB=1 (read once) */
bool rd_plain_ab_on(void);

/* the run's line (every copy read first, after a full wait); the text's
   length.  "plain path A/B: not run" when the check is off */
int rd_plain_ab_stats_text(char *out, size_t cap);

/* the in-play record check's pictures not judged yet judged now, after a
   full wait (rd_replay_tool's --stats; below) */
void rd_plain_check_flush(void);

#ifdef PORT_RENDER_RD_INTERNAL_H
/* the frame slot's earlier replay read back and judged (its fence passed:
   the slot came round), then room for this replay's vertices (at most
   vertices) */
void rd__plain_ab_slot_begin(uint32_t slot, uint32_t vertices);

/* One prelit entry of this replay: its vertices [base, base + count) of
   the record and its kicks' slots A and B (slotA + j, slotB + j for kick
   first + 2 + j) and, when slotC is not ~0u, slot C's plane 0 (slotC + j)
   copied for the readback; the CPU's words computed now
   from cb (the entry's VuCB as its pre-pass draws have it), fr (its
   FrameCB's bytes), bones (its VuBoneCB's 240 qwords, the card bits) and
   the stream stream[0 .. streamQw) with its mark bytes after it
   (cb->draw[0] counting from it); zeroWord the rule stage's vu_tri.w in a
   zero-area build (else 0); mesh names it in the line */
typedef struct RdPlainAbEntry {
    uint32_t base, count, slotA, slotB, slotC;
    const struct IcoVuCB *cb;
    const struct IcoFrameCB *fr;
    const uint32_t (*bones)[4];
    const uint32_t (*stream)[4];
    uint32_t streamQw;
    uint32_t zeroWord;
    const char *mesh;
    /* a window of the entry (the in-play check's sample): vertices
       [first, first + take) and their kicks' slots; take 0: every vertex */
    uint32_t first, take;
} RdPlainAbEntry;

void rd__plain_ab_copy(RhiCommandList cl, uint32_t slot, RhiBuffer rec, uint64_t plane,
                       const RdPlainAbEntry *e);
/* the readback buffers freed (rd__vu_prepass_shutdown) */
void rd__plain_ab_shutdown(void);

/* The in-play record check (rd_plain_ab.c, the end): on by default in a
 * release candidate (ICO_RC_TOOLS) and under ICO_RD_RECORD_CHECK=<n> (n
 * pictures apart from the first; 0: off) in any build.  A few pictures
 * (RD_REC_CHECK_PICTURES, RD_REC_CHECK_EVERY replays apart from
 * RD_REC_CHECK_FROM), each a small sample of the prelit commands' record
 * (at most RD_REC_CHECK_DRAWS windows of RD_REC_CHECK_TAKE vertices and
 * their triangles): read back right after the record passes and evaluated
 * on the CPU as the plain path A/B does, and read again at the replay's
 * end, after every draw that reads it; when the frame slot comes round, a
 * line a picture: the words that differ from the CPU's, the words that
 * changed between the two reads, the first of each.
 *
 * rd__plain_check_take: once a replay with a pass T (vuPlainAb), the slot's
 * earlier check judged (its fence passed), true when this replay is a
 * checked one.  rd__plain_check_again: the replay's end, outside every
 * pass: the same words copied again. */
#define RD_REC_CHECK_PICTURES 24u
#define RD_REC_CHECK_EVERY 45u
#define RD_REC_CHECK_FROM 30u
#define RD_REC_CHECK_DRAWS 4u
#define RD_REC_CHECK_TAKE 96u
bool rd__plain_check_take(uint32_t slot);
void rd__plain_check_again(RhiCommandList cl);
#endif

#endif /* PORT_RENDER_RD_PLAIN_AB_H */
