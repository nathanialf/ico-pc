/* rd_batch_cull.h: a mesh command's batches that draw nothing, left out of
 * its draws (docs/port/CULLING.md, "The batches of a kept command").
 *
 * The visibility test (rd_vis.h) skips a command whole.  A room is a few
 * meshes of many batches round the camera, so its commands are kept and most
 * of their triangles lie behind the eye or beside the picture; code 36's go
 * through the dearest vertex shader (rd_native.h, the marks form: three
 * invocations a triangle, each reading two neighbours).  Here each batch's
 * box (rd_vis.h rd__vis_mesh_batches_box's, kept per stream version) is
 * tested under the command's own matrices, the ones its shaders read, so the
 * camera between two ticks, a wide frame and any scale are the picture's own.
 *
 * What is left out draws no pixel (rd_vis.c's header holds the sides'
 * argument), all with RD_VIS_TOL of the products' absolute sum to spare:
 *
 *   RD_BC_CLIP    code 36: every vertex is past the same one of the clip
 *     window's six planes, x > |w| as the two linear x - w > 0 and x + w > 0
 *     (so behind the eye too).  The program rejects each triangle itself
 *     (vu_common.hlsli, the six fcor tests; vu_native_cut_fate; the rule
 *     stage).  Not for a command with a velocity record (RD_VU_PREV): its
 *     native draw does not read the neighbours' flags;
 *   RD_BC_BESIDE  every vertex is beyond the same side of the target, by the
 *     two planes rd__vis_test tests.  Code 36 draws an unflagged triangle at
 *     its GS positions whatever w is, so there each vertex must be in front
 *     of the eye, or every vertex that is not must have a clip flag: then a
 *     triangle with such a corner is cut or rejected, and a cut triangle's
 *     corners are what code 32's are (vu_corner_cut_position: the GS
 *     position where w > 0, else the homogeneous form the GPU clips), for
 *     which the sides hold at any w.  The flag is proved over the command's
 *     whole box: a plane's two linear forms g, plus a multiple l >= 0 of the
 *     eye's w, stay above the tolerance, so g > 0 wherever w <= 0;
 *   RD_BC_BEHIND  code 32: every vertex behind the eye.
 *
 * Of code 32 only the commands the native draw's region proof refuses are
 * tested (the slow path: the pre-pass's records and vu_main_vs); what is
 * left of them stays on that path, whose pixels are its own.  Code 34 (X and Y wrap), a mesh with a sheet's appended tiles, a stream
 * written again for every picture (its boxes would cost more than they
 * save) and a draw that may close the MSAA epoch are drawn as they were.
 *
 * How the rest is drawn.  A command with no batch left is skipped as the
 * visibility test skips one (RDC_NOP).  Where the batches left follow one
 * another the command's range is narrowed, the pre-pass's with it.  Where
 * one between them is left out, the index lists of the batches left are
 * copied by the CPU one after the other into the upload ring and drawn from
 * there: the same number of draws as before, so no gap is ever drawn
 * through to save one.  Only when the ring has no room is the whole narrowed
 * range drawn, the gaps with it, and counted.  The vertices, their marks and
 * the triangles' order do not change.
 *
 * The verdicts are kept from picture to picture: the n-th command tested
 * takes the n-th's of the picture before when the mesh, its stream version,
 * the batch range, the target and VU memory 16..23 are the same words.
 *
 * The render thread's alone, but for the 10 s line's sums. */
#ifndef PORT_RENDER_RD_BATCH_CULL_H
#define PORT_RENDER_RD_BATCH_CULL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"
#include "rd_vis.h"

enum { RD_BC_KEEP = 0, RD_BC_CLIP, RD_BC_BESIDE, RD_BC_BEHIND, RD_BC_VERDICTS };

/* ------------------------------------------------ the test, pure */

/* A plane over the box's four lanes (x, y, z, w): beyond it where
 * n . v < -(t . |v|) at every vertex, t the tolerance's share a lane */
typedef struct RdBcPlane {
    double n[4], t[4];
} RdBcPlane;

/* one way a batch can lie outside: beyond both planes */
typedef struct RdBcPair {
    RdBcPlane p[2];
    int verdict;
    bool front; /* only with every vertex in front of the eye */
} RdBcPair;

/* A command's test: the pairs some batch of it can be beyond */
typedef struct RdBcRule {
    RdBcPair pair[10];
    uint32_t n;
    RdBcPlane eye; /* beyond it: in front of the eye (code 36) */
    bool wRange;   /* code 36: the box's w lane and 1, else 1 */
} RdBcRule;

/* The rule of a command under VU memory mem, clip RD_VU_CLIP_REGION or
 * _SCISSOR, target rectangle r; flags: its program tests the clip window
 * (prelit and lit under code 36); rejects: and leaves out a triangle whose
 * corners share a flag in every form it is drawn in; whole: the box of every
 * vertex it draws.  False (nothing may be left out) when a value is not
 * finite or no batch can be outside */
bool rd__bc_rule(RdBcRule *out, const float (*mem)[4], uint8_t clip, bool flags, bool rejects,
                 const RdVisRect *r, const RdVisBox *whole);
/* a batch's verdict from its box */
int rd__bc_box(const RdBcRule *r, const RdVisBox *b);

/* ------------------------------------------------ the renderer's side */

/* A new walk (rd_vis.c rd__vis_frame, always): the last picture's lists
 * forgotten, its verdicts kept to compare with */
void rd__bc_begin(void);
/* The walk kept mesh command c, which draws batches first .. last - 1 of m
 * (whole: a box of them all, bb the mesh's batches' boxes); true: no batch of it draws anything */
bool rd__bc_command(const RdCmd *c, const RdMeshRec *m, const RdVuPayload *p, const float (*mem)[4],
                    uint32_t first, uint32_t last, const RdVisBox *whole, const RdVisBox *bb,
                    const RdVisRect *r);
/* The same question of a command another test has already skipped: nothing
 * kept, counted or written, and the first batch that draws ends it */
bool rd__bc_nothing_left(const RdCmd *c, const RdMeshRec *m, const RdVuPayload *p,
                         const float (*mem)[4], uint32_t first, uint32_t last,
                         const RdVisBox *whole, const RdVisBox *bb, const RdVisRect *r);
/* the walk's end: its counts to the 10 s line */
void rd__bc_end(void);

/* Command c's batch range narrowed to its first and last batch left */
void rd__bc_range(const RdCmd *c, RdVuPayload *p);
/* the ring bytes its list takes, 0 where the range is enough */
uint64_t rd__bc_ring_bytes(const RdCmd *c);
/* The mesh record command c draws where a batch inside its range is left
 * out: m with the batches left alone, their lists one after the other in the
 * ring (*buf at *off, the shared list after it where shared; the same words
 * on the CPU in the record), valid until the next call; NULL: draw m's
 * range (may false: the caller draws from another list, the gaps with it).
 * n: the batches of it */
RdMeshRec *rd__bc_view(const RdCmd *c, RdMeshRec *m, bool may, bool shared, RhiBuffer *buf,
                       uint64_t *off, uint32_t *n);
/* batch *b of *m where *m is rd__bc_view's record: the mesh's own */
void rd__bc_orig(const RdMeshRec **m, uint32_t *b);

/* one code's commands in a walk */
typedef struct RdBcCode {
    uint32_t cmds, out;               /* tested, and with no batch left */
    uint32_t batches[RD_BC_VERDICTS]; /* by verdict */
    uint32_t tris[RD_BC_VERDICTS];    /* their triangles */
    uint32_t gapBatches, gapTris;     /* left out by the test, drawn (no room in the ring) */
} RdBcCode;

typedef struct RdBcCounts {
    RdBcCode code[2]; /* code 36, and code 32's refused commands */
    uint32_t boxes;   /* worked out, */
    uint32_t kept;    /* and commands answered by the picture before's */
    uint32_t lists;   /* index lists written */
    double ms;        /* the tests' time in the walk */
} RdBcCounts;

/* the last walk's (gap and lists: its draws' so far) */
void rd__bc_counts(RdBcCounts *out);
/* The 10 s line after "window: " (the sums since the last call, then
 * zeroed; any thread); the length snprintf gives:
 *
 *   batch cull: 0.06 ms a picture over 41 pictures (52 boxes worked out, 9
 *   of 17 commands as the picture before); code 36 a picture: 14 commands, 5
 *   of them whole, 61.0 of 212.0 batches and 1204 of 4110 triangles drawn,
 *   2102 past a clip plane, 804 beside the picture; code 32 on the slow
 *   path: ...; 3.0 lists written, 0 triangles drawn through a gap */
size_t rd__bc_text(char *out, size_t cap);

/* The tests': 0 off, 1 on, -1 ICO_RD_CULL_BATCH's (0 or off: a comparison)
 * again; and a wrong test (1: each box half its size; 2: a batch across the
 * near plane left out), 0 none */
void rd__bc_force(int on);
void rd__bc_sabotage(int how);

#endif /* PORT_RENDER_RD_BATCH_CULL_H */
