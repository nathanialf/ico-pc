/* rd_shape.h: the draw shape audit of the optional GPU paths (rd_shape.c,
 * the pure part; rd_shape_live.c, the renderer's hooks; docs/port/
 * CRASH_LOGS.md; issue 179).
 *
 * Why.  On issue 179's Mali-G52 (v0.11.16) the index compaction's own
 * start-up test passed and the next start-up test's first replay with it on
 * lost the device.  The test had drawn one compacted draw a pass whose
 * smallest index value was 0; play draws several a pass, three in four with
 * a smallest value that is not a multiple of 4, and draws made of fillers
 * alone (build-host/tmp/v01117/handbacks/ROOT179.md).  Nothing in the log
 * said that the test drew another shape than play.
 *
 * What.  Every draw of an optional GPU path is noted on the CPU, from what
 * the renderer already holds (no GPU work, no read of a GPU buffer the
 * renderer did not read before, nothing drawn differently):
 *   compacted   an indexed draw that reads the index compaction's list in
 *               the record's fourth plane (rd_vu_compact.h): its first index,
 *               its index count and its values' least and greatest (the
 *               plan's raised range: no list is scanned); a merged run is
 *               the one draw the GPU gets
 *   twin        a draw pass that took its discard-free twin (rd_nodiscard.h)
 *   zero        a VU draw of an entry the zero-area cull marks (rd_vu_zero.h)
 *   fillers     the compaction's planned draws whose every triangle the keep
 *               stage left out (all fillers), from the counts the
 *               compaction already reads back two frame slots later (a
 *               replay whose slot never came round, the one that lost the
 *               device among them, has none: "not read back")
 * per render pass (the pass ring's sequence number): draws by path, the
 * compacted draws whose first index or whose smallest value is not a
 * multiple of 4, the least first index, the least and greatest value, the
 * lists the draws came from.  Kept:
 *   - a ring of the last RD_SHAPE_RING render passes that had such a draw,
 *     printed at a device loss (rd_shape_print);
 *   - a tally per start-up test (the attempts' tests by name, the VU
 *     pre-pass record's test with the compaction's own) and one for play
 *     (replays of the game's frames); replays of other frames the renderer
 *     builds (its other checks) are in neither;
 *   - the shape classes each drew (RD_SHAPE_K_*).
 * Lines:
 *   rd: shape coverage: <test>: drew <tally>; play so far: <tally>[; play
 *     has drawn what this test did not: <classes>]
 *       once when a start-up test's replays end (play or another test
 *       begins): "the test passed" can no longer hide that it drew
 *       another shape than play;
 *   window: optional paths' draw shapes in the block: <tally>; play has
 *     drawn what no start-up test drew: <classes or "nothing">
 *       in the 10 s block, when the block had such a draw;
 *   rd: shapes at the loss: ... and one "rd: shape pass: ..." line a ring
 *     entry, at a loss (window_loss.c).
 * Cost: a few integer stores a noted draw (no allocation; the ring and
 * tallies are static, about 3 KB); the fillers' sum is one pass over the
 * counts texels the compaction already maps, plus one uint32 a planned
 * draw copied at its readback copy. */
#ifndef PORT_RENDER_RD_SHAPE_H
#define PORT_RENDER_RD_SHAPE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

enum { RD_SHAPE_CMP = 0, RD_SHAPE_TWIN, RD_SHAPE_ZERO, RD_SHAPE_PATHS };

/* the shape classes a tally holds (bits) */
enum {
    RD_SHAPE_K_CMP = 1u << 0,    /* a compacted draw */
    RD_SHAPE_K_MULTI = 1u << 1,  /* two or more compacted draws in one render pass */
    RD_SHAPE_K_FIRST = 1u << 2,  /* a compacted draw's first index not a multiple of 4 */
    RD_SHAPE_K_LOW = 1u << 3,    /* a compacted draw's smallest value not a multiple of 4 */
    RD_SHAPE_K_FILLER = 1u << 4, /* a planned compacted draw of fillers alone */
    RD_SHAPE_K_TWIN = 1u << 5,   /* a draw pass through a discard-free twin */
    RD_SHAPE_K_ZERO = 1u << 6,   /* a draw of an entry the zero-area cull marks */
    RD_SHAPE_K_COUNT = 7
};

typedef struct RdShapeTally {
    uint64_t passes; /* render passes with a noted draw */
    uint64_t draws[RD_SHAPE_PATHS];
    uint64_t multi;         /* render passes with two or more compacted draws */
    uint64_t first;         /* compacted draws whose first index is not a multiple of 4 */
    uint64_t low;           /* compacted draws whose smallest value is not a multiple of 4 */
    uint64_t read, fillers; /* planned compacted draws read back; of them all fillers */
} RdShapeTally;

/* one render pass with a noted draw */
typedef struct RdShapePass {
    uint32_t replay, frame;
    uint64_t seq;     /* the pass ring's sequence number of the render pass */
    const char *test; /* the start-up test replaying (NULL: play or another check) */
    uint32_t lists;   /* bit l: a draw while list l was walked (bit 31: no list) */
    uint32_t draws[RD_SHAPE_PATHS];
    uint32_t first, low;   /* as the tally's */
    uint32_t firstMin;     /* the least first index of a compacted draw */
    uint32_t loMin, hiMax; /* the compacted draws' least and greatest value */
} RdShapePass;

#define RD_SHAPE_RING 32
/* the start-up tests told apart (more are counted in the last) */
#define RD_SHAPE_TESTS 8
/* the replays whose test is remembered for the fillers' readback */
#define RD_SHAPE_REPLAYS 8

/* the context of a replay */
enum { RD_SHAPE_CTX_PLAY = 0, RD_SHAPE_CTX_TEST, RD_SHAPE_CTX_OTHER };

typedef struct RdShape {
    RdShapePass ring[RD_SHAPE_RING];
    uint64_t ringN; /* passes ever pushed; the open one is ring[(ringN - 1) % RING] */
    int ctx;        /* RD_SHAPE_CTX_* of the replays now */
    int test;       /* the tally index of the test now (-1 none) */
    int open;       /* the test whose coverage line is owed (-1 none): replays of
                       other checks between its replays do not end it */
    const char *testName[RD_SHAPE_TESTS];
    RdShapeTally tests[RD_SHAPE_TESTS];
    int nTests;
    RdShapeTally play, block;
    unsigned testKinds; /* the classes any start-up test drew */
    /* the replays' tallies for the fillers (replay, its ctx and test) */
    uint32_t repReplay[RD_SHAPE_REPLAYS];
    int8_t repCtx[RD_SHAPE_REPLAYS], repTest[RD_SHAPE_REPLAYS];
    uint32_t repN;
} RdShape;

void rd_shape_reset(RdShape *s);
/* a replay of frame `frame` begins under test `test` (NULL: none; frame 0
   and no test: a frame the renderer built for another check, which ends no
   test).  When the replays of a test end here (play, or another test,
   begins) its coverage line is written into line (cap bytes) and true
   returned */
bool rd_shape_begin(RdShape *s, uint32_t frame, const char *test, char *line, size_t cap);
/* a draw of path in replay `replay` (frame), render pass seq, list (-1
   none); for RD_SHAPE_CMP its first index, count and values lo..hi */
void rd_shape_draw(RdShape *s, int path, uint32_t replay, uint32_t frame, uint64_t seq, int list,
                   uint32_t first, uint32_t count, uint32_t lo, uint32_t hi);
/* replay's compaction readback: `read` planned draws read back, `fillers`
   of them all fillers */
void rd_shape_fillers(RdShape *s, uint32_t replay, uint32_t read, uint32_t fillers);
/* the classes a tally holds */
unsigned rd_shape_kinds(const RdShapeTally *t);

/* pure: of `calls` planned draws, whose workgroups' counts texels lie one
   after the other from texels[0] (groups[i] texels each; four uints a
   texel: x drop, y outside, z kept, w list 0), those whose texels keep no
   triangle (z 0 in each); *read the calls whose texels all lie within the
   n texels given */
uint32_t rd_shape_cmp_fillers(const uint32_t *texels, uint32_t n, const uint32_t *groups,
                              uint32_t calls, uint32_t *read);

/* the words (no newline), the length written as snprintf (cut at cap - 1):
 *   tally:  P render passes; compacted D draws (M passes with 2 or more,
 *           F with a first index and L with a smallest value not a multiple
 *           of 4, A of R planned draws read back all fillers); twins T draw
 *           passes; zero-area cull Z draws
 *   classes: the class words joined by ", " ("nothing" for none)
 *   pass:   replay R, frame F[, in <test>], pass S, lists l,m: compacted D
 *           (first index from A, values X..Y, F first and L smallest not a
 *           multiple of 4), twins T, zero-area cull Z */
size_t rd_shape_tally_text(const RdShapeTally *t, char *out, size_t cap);
size_t rd_shape_kinds_text(unsigned kinds, char *out, size_t cap);
size_t rd_shape_pass_text(const RdShapePass *p, char *out, size_t cap);
/* the 10 s line (no newline) from the block's tally, emptied; 0 (nothing
   written) when the block had no noted draw */
size_t rd_shape_block_text(RdShape *s, char *out, size_t cap);

/* ---- the renderer's (rd_shape_live.c) ---- */

/* the window's 10 s line (window_lines.c): false when the block had none */
bool rd_shape_block_line(char *out, size_t cap);
/* the loss's lines: the ring oldest first, the test now, play's tally */
void rd_shape_print(FILE *fp);

#ifdef PORT_RENDER_RD_INTERNAL_H
/* a replay of f begins (rd_thread.c rd__replay_frame, the caller's thread) */
void rd__shape_begin(uint32_t frame);
/* the start-up test whose replays run now (NULL: none) */
const char *rd__shape_test_now(void);
/* a compacted draw (rd_replay_vu.c), a twin's or a marked entry's */
void rd__shape_cmp_draw(uint32_t first, uint32_t count, uint32_t lo, uint32_t hi);
void rd__shape_note(int path);
/* the compaction's readback of replay (rd_vu_compact.c) */
void rd__shape_cmp_fillers(uint32_t replay, uint32_t read, uint32_t fillers);
/* every tally and the ring emptied (rd_shutdown) */
void rd__shape_shutdown(void);
#endif

#endif /* PORT_RENDER_RD_SHAPE_H */
