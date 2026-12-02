/* rd_interp_pair.h: what an in-between picture keeps from its tick pair
 * (rd_interp_pair.c), for rd_interp.c alone; include rd_internal.h first.
 *
 * The pairing.  rd__interp_frame pairs every keyed draw of the tick (cur)
 * with its match in the tick before (prev): a table of prev's keyed draws
 * by key, type and list, cur's occurrences of the keys prev drew two or
 * more times, then one answer a draw in list order (rd__pair_match; the
 * pairing by place, placeSlot, on a slot's first draw).  None of it reads
 * the blend weight: the keys, the lists' order and the recorded blocks'
 * model origins decide it.  So the answers of a pair's first blended
 * picture are kept and every later picture of that pair replays them
 * (rd__pair_begin says which), the nodes' marks (RdPairNode.out) as the
 * full pairing leaves them.  The pair is named by both frames' RdFrame.serial
 * (a new one at every close, rd_core.c rd_end_frame) and numbers; a frame
 * with serial 0 (a dump's, a hand-built one) is paired at every picture.
 *
 * The skinned bones' turns.  A moving bone blends as a rotation
 * (rd_interp.c rotateBone, rd_camera_blend.h rdcb_blend_affine_turn): two
 * polar decompositions, both quaternions, both stretches, the pivot's two
 * images, the short and long turn vectors, and the poses the rotation memory
 * reads (turnPose, made when it first asks) are functions of the two ticks' recorded bones and the
 * mesh's pivot alone.  rd__turn_prep keeps them per bone, a hit only when
 * the bone's 32 floats and its pivot are those it was made from (byte for
 * byte), and rd__turn_apply does the rest at t: the way (short, kept or
 * long, from the memory's turn), the slerp, the stretch's lerp, the pivot's
 * line, in rdcb_blend_affine_turn's own arithmetic (rd_interp_pair_test
 * compares the two bit for bit).
 *
 * ICO_RD_PAIR_EVERY=1 (a test word, never a setting) pairs and turns at
 * every picture as the code did before any of this was kept; the frame is
 * the same bytes either way (rd_interp_pair_test). */
#ifndef ICO_RD_INTERP_PAIR_H
#define ICO_RD_INTERP_PAIR_H

#include <stdbool.h>
#include <stdint.h>

/* a keyed draw of prev in the pairing's table */
typedef struct RdPairNode {
    uint32_t list, index;
    int32_t next;
    int32_t out;  /* the index of its match in the built frame's list, -1: unmatched */
    int32_t org;  /* placeSlot: 1 the draw's origin is in at, -1 it has none, 0 not known */
    float at[3];  /* its model origin in the world (vuWorldOrigin) */
    uint32_t ord; /* its ordinal among prev's draws of its slot */
} RdPairNode;

/* a draw the interpolation pairs (a key, and a type that blends) */
static inline bool rd__pair_keyed(const RdCmd *c)
{
    if (c->keyLo == 0 && c->keyHi == 0) {
        return false;
    }
    switch (c->type) {
    case RDC_SCREEN:
    case RDC_MESH:
    case RDC_SKINNED:
    case RDC_GRID:
    case RDC_PARTICLES:
    case RDC_SHADOW_STRIP:
    case RDC_OVERLAY_TEXT: /* deferred text */
        return true;
    default:
        return false;
    }
}

/* rd__pair_match's answer beside the draw it returns: why it found none
 * (RD_UNMATCHED_*), whether the match is a draw of another place, and the
 * two ordinals rotation continuity names a draw by */
typedef struct RdPairAnswer {
    int unWhy;
    bool apart;
    uint32_t curOrd, ord;
} RdPairAnswer;

/* The pairing of prev and cur for the picture being built (out: its copy
 * of cur's lists and payload, keyed its keyed draws' count): kept from the
 * pair's first blended picture, or made (prev's table, cur's occurrences).
 * False on out of memory: no pairing, the picture is cur's. */
bool rd__pair_begin(const RdFrame *prev, const RdFrame *cur, const RdFrame *out, uint32_t keyed);
/* the match of out's keyed draw c (index i of list l) in prev, NULL for
 * none; asked once a keyed draw, in list order */
const RdCmd *rd__pair_match(const RdFrame *prev, const RdCmd *c, int l, uint32_t i,
                            RdPairAnswer *a);
/* the last draw asked for: the answers are kept for the pair's later pictures */
void rd__pair_end(void);
/* the draws paired by their place this picture (RdInterpStats.placed) */
uint32_t rd__pair_placed(void);
/* prev's keyed draws, in list order, with their marks */
const RdPairNode *rd__pair_nodes(uint32_t *count);
/* the pairing's hash of a key, type and list (the flap detector's too) */
uint32_t rd__pair_slot_hash(uint32_t lo, uint32_t hi, uint8_t type, uint8_t list);
/* nothing kept (rd__interp_shutdown) */
void rd__pair_shutdown(void);
/* ICO_RD_PAIR_EVERY, or the test's own (every: 1 at every picture, 0 kept,
 * -1 the word again) */
bool rd__pair_every(void);
void rd__pair_set_every(int every);
/* since the start: pairings made, pictures that replayed a kept one */
void rd__pair_counts(uint64_t *made, uint64_t *kept);
/* rd_interp_pair_test's mutation: a kept pairing replayed for any pair with
 * as many keyed draws (the key not compared), which its frames must catch */
void rd__pair_test_stale(bool on);

/* rd_interp.c's, for the pairing: a VU block's model origin in the world */
bool rd__interp_world_origin(const float (*m)[4], float out[3]);

/* --------------------------------------------------- the bones' turns */

typedef struct RdTurnPrep {
    int ok; /* both affine, both decompositions converged, no mirror between */
    /* the poses (turnPose) of prev's and cur's bones, made by rd_interp.c
     * when its rotation memory first asks for one (Done), then kept */
    int posePDone, posePOk;
    int poseCDone, poseCOk;
    double qp[4], qc[4];       /* the rotations, sign folded in */
    double sp[3][3], sc[3][3]; /* the stretches */
    double yp[3], yc[3];       /* the pivot's images */
    double x0[3];              /* the pivot */
    double turnDeg;            /* the short turn, degrees */
    double vs[3], vl[3];       /* the short and long turn vectors */
    double as, al;             /* their angles */
    double poseP[4], poseC[4];
} RdTurnPrep;

/* the picture's first bone: the keep's cursor back to its start */
void rd__turn_present(void);
/* the bone p -> c (4 qwords each, as recorded) about pivot (x, y, z; NULL
 * the origin), kept from an earlier picture when the same bytes made it;
 * valid to the next call.  NULL with ICO_RD_PAIR_EVERY (turn at every
 * picture) or out of memory */
RdTurnPrep *rd__turn_prep(const float (*p)[4], const float (*c)[4], const double *pivot);
/* rdcb_blend_affine_turn(p, c, t, pivot, prefer, keepDeg, mostDeg, o,
 * turnDeg, turnVec, way) from k, bit for bit */
int rd__turn_apply(const RdTurnPrep *k, double t, const double *prefer, double keepDeg,
                   double mostDeg, double *o, double *turnDeg, double *turnVec, int *way);
/* the rotation of an affine 4 x 4 as rdcb_blend_affine_turn takes it, a
 * quaternion with w last (rd_interp.c's rotation memory) */
bool rd__turn_pose(const double *m, double q[4]);
/* since the start: bones made, bones kept */
void rd__turn_counts(uint64_t *made, uint64_t *kept);
/* since the start: rigid meshes' centroids made, kept (rd_interp_mesh.c
 * rd__interp_mesh_centroid, kept per stream serial) */
void rd__interp_centroid_counts(uint64_t *made, uint64_t *kept);
/* since the start: skinned meshes' bone pivots made, kept (rd_interp_mesh.c
 * rd__interp_skin_pivots, kept per stream serial) */
void rd__interp_pivot_counts(uint64_t *made, uint64_t *kept);
/* since the start: the bones' polar decompositions (the rotation of a 3 x 3,
 * rdcb_polar_rotation) asked by rd__turn_prep and rd__turn_pose, and those
 * answered from an earlier ask of the same nine doubles */
void rd__polar_counts(uint64_t *asked, uint64_t *kept);

#endif /* ICO_RD_INTERP_PAIR_H */
