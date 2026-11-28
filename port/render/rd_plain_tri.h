/* rd_plain_tri.h: the plain path's CPU evaluation of a triangle's record
 * words (docs/port/PIPELINES.md, "The plain path"): what the vertex
 * pre-pass's rule stage (vu_tri.hlsl vu_tri_rule_pre_vs: slot A) and
 * planes stage (vu_tri_planes_pre_vs: slot B) write for the triangle of
 * kick k (corners k-2, k-1, k), from the three vertices rd_plain_eval
 * evaluated, mirroring the shaders statement for statement as
 * rd_plain_eval.h says (the shader's order, every product and sum on its
 * own, IEEE division):
 *   - the flags word (VU_TF_*): every corner's GS position, the content
 *     table's mark, the clip mode's verdict (region: EXACT when every corner
 *     is inside, CLIP under the photo camera; none: the 16-bit wrap;
 *     scissor: the corner code, EXACT and CUT), the card bit, the
 *     zero-area test (rd_vu_zero_test, the rule stage's zero builds), the
 *     anchor, the chain plane's PAST and the later bias's LATER;
 *   - the attribute planes (vu_plane_tri, vu_attr_planes, vu_plane_out):
 *     the anchor's colour and place, the colour and STQ changes across and
 *     down, the plane distance's;
 *   - for a region-mode triangle not wholly inside, the rule's cut path
 *     (rd_plain_rule.h: vu_region_rule_cut, the drop's fate as VU_TF_CAMERA
 *     or VU_TF_BESIDE) and, under the tick cameras, slot C's two lanes
 *     (vu_tri_tick_pre_vs).
 * The anchor's distance uses sqrtf where the shader's length() is the
 * driver's (only for a first corner without a GS position); the scissor's
 * and the card test's least w use fminf where the shader's min is
 * undefined for a NaN.
 *
 * Slot A's twelve words: r0 (flags, the anchor's RGBA a byte a channel, r.x,
 * r.y), x1 (S, T, Q and the plane distance's change across), y1 (down).
 * Slot B's: a1 (S, T, Q at the anchor, the plane distance there), x0, y0
 * (the colour's changes).  Pure C (rd_plain_eval_test; the GPU's slots
 * against it: rd_plain_ab.c). */
#ifndef PORT_RENDER_RD_PLAIN_TRI_H
#define PORT_RENDER_RD_PLAIN_TRI_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_plain_eval.h"

#ifdef __cplusplus
extern "C" {
#endif

/* vu_common.hlsli VU_TF_* and VU_RULE_* (the flags word of slot A) */
#define RD_PLAIN_TF_RULE_MASK 3u
#define RD_PLAIN_TF_AT_SHIFT 2u
#define RD_PLAIN_TF_EXACT 16u
#define RD_PLAIN_TF_CUT 32u
#define RD_PLAIN_TF_CARD 64u
#define RD_PLAIN_TF_PAST 128u
#define RD_PLAIN_TF_LATER 256u
#define RD_PLAIN_TF_HIDDEN 512u
#define RD_PLAIN_TF_ANCHOR_SHIFT 10u
#define RD_PLAIN_TF_GSPOS 4096u
#define RD_PLAIN_TF_WRAP 8192u
#define RD_PLAIN_TF_BESIDE 32768u
#define RD_PLAIN_TF_CAMERA 65536u
#define RD_PLAIN_TF_ZERO 131072u
#define RD_PLAIN_RULE_EXACT 0u
#define RD_PLAIN_RULE_CLIP 1u

/* What the record stages read besides the vertices */
typedef struct RdPlainTriIn {
    const IcoVuCB *cb;          /* the entry's VuCB as its record stages have it (rec.w the rule) */
    const IcoFrameCB *fr;       /* the command's FrameCB */
    const uint32_t (*bones)[4]; /* VuBoneCB's 240 qwords (the card bits); NULL: zeros */
    const uint32_t (*stream)[4]; /* the bound stream, its mark bytes after it */
    uint32_t streamQw;
    uint32_t zeroWord; /* the rule stage's vu_tri.w in a zero-area build, else 0 */
    /* the mark bytes apart (NULL: after the stream, as above): the bound
       stream is stream[0 .. streamQw) and then markQw qwords whose first
       markBytes bytes are marks[], the rest 0 (rd_mesh.c rd__mesh_write_marks) */
    const uint8_t *marks;
    uint32_t markBytes, markQw;
} RdPlainTriIn;

typedef struct RdPlainTri {
    uint32_t a[RD_PLAIN_REC_WORDS]; /* slot A */
    uint32_t b[RD_PLAIN_REC_WORDS]; /* slot B */
    uint32_t c[2];                  /* slot C's lanes x, y: ticks 0 and 1 (0 without them) */
    bool ticks;                     /* the entry has slot C (cb->tri[2] != ~0u) */
    bool cut;                       /* the region rule's cut path decided it (a corner
                                       outside, not the photo camera) */
} RdPlainTri;

/* vu_kick_marks: the triangle's marks (the draw's and its byte) */
uint32_t rd_plain_kick_marks(const RdPlainTriIn *in, uint32_t kick);
/* vu_strip_card */
bool rd_plain_strip_card(const RdPlainTriIn *in, uint32_t kick);
/* vu_plane_distance of vertex v (the chain plane, VuCB batch.zw) */
float rd_plain_plane_distance(const RdPlainTriIn *in, uint32_t v);

/* the triangle of kick (corners a, b, c: vertices kick - 2, kick - 1,
 * kick) into out; the caller's rounding mode (round to nearest for the
 * shader's bits) */
void rd_plain_tri(const RdPlainTriIn *in, uint32_t kick, const RdPlainVtx *a, const RdPlainVtx *b,
                  const RdPlainVtx *c, RdPlainTri *out);
/* the triangle's flags word alone (slot A word 0, its anchor in it): slot
 * C's lanes into *lanes (tick 0 in bits 0..7, tick 1 in 8..15; 0 without
 * the tick slots), whether the region rule's cut path decided it into *cut
 * (either may be NULL) */
uint32_t rd_plain_tri_word(const RdPlainTriIn *in, uint32_t kick, const RdPlainVtx *a,
                           const RdPlainVtx *b, const RdPlainVtx *c, uint32_t *lanes, bool *cut);
/* rd_plain_tri_word for the triangles of kicks kick0 + j, j in [0, n),
 * from a command's vertices as structure of arrays (corners v's elements
 * j, j + 1, j + 2; rd_plain_eval.h rd_plain_prelit_soa, v->dist set under a
 * chain plane): tf[j] its flags word, tl[j] slot C's lanes, every word the
 * same bit for bit.  Four triangles a step (rd_plain_lane.h); a lane that
 * needs the region rule's cut path, a first corner without its GS position
 * (the anchor's distances), the scissor's corner code past the trivial
 * cases or the chain plane's distance without v->dist goes through
 * rd_plain_tri_word, as do the last n % 4 triangles.  *scalar (may be
 * NULL) gains the triangles that went through rd_plain_tri_word */
void rd_plain_tri_words_soa(const RdPlainTriIn *in, const RdPlainSoa *v, uint32_t kick0, uint32_t n,
                            uint32_t *tf, uint32_t *tl, uint64_t *scalar);
/* the same but for the planes: out's slot A word 0 (the flags with the
 * anchor) and slot C, every other word 0 (the plain draw's verdicts; its
 * vertex shader makes the planes) */
void rd_plain_tri_flags(const RdPlainTriIn *in, uint32_t kick, const RdPlainVtx *a,
                        const RdPlainVtx *b, const RdPlainVtx *c, RdPlainTri *out);

/* The comparison of a triangle's slots (the CPU's and a GPU's) */
enum {
    RD_PLAIN_T_FLAGS = 0, /* slot A word 0 */
    RD_PLAIN_T_RGBA,      /* A1 */
    RD_PLAIN_T_R,         /* A2, A3 */
    RD_PLAIN_T_X1,        /* A4 .. A7 */
    RD_PLAIN_T_Y1,        /* A8 .. A11 */
    RD_PLAIN_T_A1,        /* B0 .. B3 */
    RD_PLAIN_T_X0,        /* B4 .. B7 */
    RD_PLAIN_T_Y0,        /* B8 .. B11 */
    RD_PLAIN_T_C,         /* slot C's lanes x, y */
    RD_PLAIN_T_FIELDS
};

typedef struct RdPlainTriDiff {
    uint64_t triangles, words, differ;
    uint64_t ticked; /* of them, with slot C compared */
    uint64_t cut;    /* of them, decided by the region rule's cut path */
    uint64_t field[RD_PLAIN_T_FIELDS];
    uint64_t within, past;
    char first[200];
} RdPlainTriDiff;

const char *rd_plain_tri_field_name(int field);

/* cpu against gpu (slots A and B; slot C's lanes x and y, gpuC, when
 * cpu->ticks): RD_PLAIN_SAME, _WITHIN (the floats within 2^-16 of each
 * other or both under 2^-20, the colour within a level) or _PAST (a flag or
 * a lane of slot C, or more), counted into d (may be NULL) */
int rd_plain_tri_compare(const RdPlainTri *cpu, const uint32_t gpuA[RD_PLAIN_REC_WORDS],
                         const uint32_t gpuB[RD_PLAIN_REC_WORDS], const uint32_t gpuC[2],
                         const char *what, RdPlainTriDiff *d);

/* the gate on d under RD_PLAIN_EXACT (rd_plain_eval.h) */
bool rd_plain_tri_gate_pass(const RdPlainTriDiff *d);

#ifdef __cplusplus
}
#endif

#endif /* PORT_RENDER_RD_PLAIN_TRI_H */
