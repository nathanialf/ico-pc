/* rd_plain_eval.h: the plain path's CPU evaluation of the VU programs'
 * vertices (docs/port/PIPELINES.md, "The plain path").
 *
 * The plain path draws a VU command from vertices the CPU has evaluated:
 * clip-space position, colour and texture coordinates a vertex, fetched
 * and passed on by a small vertex shader, with no pre-pass and no record
 * read a corner.  Its evaluator is a mirror of the shaders, statement for
 * statement, not of the PS2's VU: vu1_ref (port/render/vu1_ref/) stays the
 * PS2 oracle, with the PS2's own divider (ps2_div); this file computes
 * what vu_prelit.hlsl vu_prelit_vertex and vu_common.hlsli vu_divide
 * compute on a GPU:
 *   - every product and sum rounded on its own in the shader's order
 *     (vu_mat: c0 * x, + c1 * y, + c2 * z, + c3 * w), built with
 *     -ffp-contract=off (cmake/IcoFlags.cmake ICO_SEMANTIC_OPTIONS) as the
 *     shader's `precise` asks;
 *   - the divide as IEEE single precision 1 / w (vu_rcp), with the
 *     shader's rule for a zero or denormal w (+-Fmax by w's sign);
 *   - ftoi as the shader's vu_ftoi: truncation, +2^31 and above to
 *     0x7FFFFFFF, below -2^31 and NaN to 0x80000000;
 *   - round to nearest (rd_plain_prelit_records sets it for its range and
 *     puts the caller's mode back: the simulation thread runs round toward
 *     zero, port/platform/fpenv.c).
 * Where a GPU's own arithmetic is IEEE (lavapipe), the two agree bit for
 * bit; elsewhere they can differ only by the driver's 1 / w (Vulkan allows
 * 2.5 ULP) and its flushing of denormals.  rd_plain_compare classes each
 * difference: RD_PLAIN_EXACT says whether the gate takes only identical
 * words or the bound below.
 *
 * The record words (vu_common.hlsli vu_pre_out, docs/port/PIPELINES.md
 * "The vertex pre-pass"): twelve a vertex, three texels of four:
 *   word 0..3   h (the floats' bits)
 *   word 4..7   p.x, p.y, GS Z (gz), RGBA a byte a channel (R lowest)
 *   word 8..11  S, T, Q, the flags (bit 0 inside, bit 1 gsOk, bits 2..7
 *               clipf)
 * Pure C: no renderer state, no GPU (rd_plain_eval_test; the GPU's record
 * against it: rd_plain_ab.c). */
#ifndef PORT_RENDER_RD_PLAIN_EVAL_H
#define PORT_RENDER_RD_PLAIN_EVAL_H

#include <stdbool.h>
#include <stdint.h>

#include "shader_consts.h" /* IcoVuCB, ICO_VU_CLIP_* */

#ifdef __cplusplus
extern "C" {
#endif

/* The gate between the CPU's and the GPU's evaluation: 1 every record word
 * the same (any difference fails), 0 the bound (rd_plain_compare: at most
 * one level in a colour channel, GS X and Y at most 1/16 px apart, the
 * floats within 2^-20 of each other, the flags the same) */
#define RD_PLAIN_EXACT 1

/* The record words a vertex */
#define RD_PLAIN_REC_WORDS 12u

/* One vertex as the shaders' VuVtx holds it (vu_common.hlsli) */
typedef struct RdPlainVtx {
    float h[4];         /* the screen matrix times pos, before the divide (w: the clip w) */
    float p[2];         /* x and y divided by w */
    int32_t gx, gy, gz; /* vu_ftoi4 of p.x, p.y and p.z */
    uint32_t rgba[4];   /* 0..255 */
    float stq[3];
    uint32_t inside; /* the region test: 1 inside (or no test) */
    uint32_t clipf;  /* the scissor mode's clip flags (0 for the others) */
    uint32_t gsOk;   /* vu_gs_ok */
} RdPlainVtx;

/* vu_common.hlsli vu_ftoi, vu_ftoi4 and vu_rcp */
int32_t rd_plain_ftoi(float x);
int32_t rd_plain_ftoi4(float x);
float rd_plain_rcp(float x);

/* vu_vertex_qw: vertex v's first qword in the bound stream (32-bit
 * wrapping); vu_stream_f / vu_stream_u: qword qw of stream[0 .. streamQw)
 * (past it: zeros) */
uint32_t rd_plain_vertex_qw(const IcoVuCB *cb, uint32_t v);
void rd_plain_stream_u(const uint32_t (*stream)[4], uint32_t streamQw, uint32_t qw,
                       uint32_t out[4]);
void rd_plain_stream_f(const uint32_t (*stream)[4], uint32_t streamQw, uint32_t qw, float out[4]);

/* vertex v of a prelit draw (vu_prelit_vertex) in clip mode mode (VuCB
 * draw[2] & ICO_VU_CLIP_MASK): its qwords at vu_vertex_qw(v) of the bound
 * stream (stream[0 .. streamQw), cb->draw[0] its first qword); a qword past
 * the stream reads as zeros, as a robust GPU read past the binding does.
 * The caller's rounding mode (round to nearest for the shader's bits) */
void rd_plain_prelit_vertex(const IcoVuCB *cb, const uint32_t (*stream)[4], uint32_t streamQw,
                            uint32_t v, uint32_t mode, RdPlainVtx *o);

/* The vertices of a command as structure of arrays (the plain draw's
 * workers): each RdPlainVtx field its own array, element i vertex v + i of
 * rd_plain_prelit_soa's range.  vf packs the flags: bit 0 inside, bit 1
 * gsOk, bits 2..7 clipf (the record's flags word, rd_plain_record_words),
 * bit 8 the 16-bit wrap (GS X or Y past 16 bits), bit 9 the code 36 snap
 * but for VU_F_EXTENDED (w > 0, GS Z saturated, no clip flag, GS X and Y
 * not saturated: rd_plain_corner.c's snaps); rgba the colour a byte a
 * channel, R lowest; dist the chain plane's distance (vu_plane_distance of
 * the vertex) or NULL where not wanted.  Each array holds at least
 * RD_PLAIN_SOA_CAP(count) elements */
typedef struct RdPlainSoa {
    float *hx, *hy, *hz, *hw, *px, *py, *s, *t, *q, *dist;
    int32_t *gx, *gy, *gz;
    uint32_t *rgba, *vf;
} RdPlainSoa;

#define RD_PLAIN_VF_INSIDE 1u
#define RD_PLAIN_VF_GSOK 2u
#define RD_PLAIN_VF_CLIP_SHIFT 2u
#define RD_PLAIN_VF_WRAP 256u
#define RD_PLAIN_VF_SNAP 512u
/* the elements an array of the structure needs for count vertices (four
   lanes a step, and room for the triangles' loads a vertex and two on) */
#define RD_PLAIN_SOA_CAP(count) ((((count) + 3u) & ~3u) + 8u)
/* the arrays a structure has (15) */
#define RD_PLAIN_SOA_ARRAYS 15u

/* rd_plain_prelit_vertex over vertices v .. v + count - 1 into o's
 * elements 0 .. count - 1, four lanes at a time (rd_plain_lane.h: SSE2,
 * NEON or C), every word the same bit for bit; lanes count .. its multiple
 * of four are evaluated too (vertices past the range, read with the same
 * bounds: their elements are not the caller's).  o->dist (when not NULL)
 * the chain plane's distance of each vertex (VuCB batch.zw, as
 * rd_plain_tri.h rd_plain_plane_distance) */
void rd_plain_prelit_soa(const IcoVuCB *cb, const uint32_t (*stream)[4], uint32_t streamQw,
                         uint32_t v, uint32_t count, uint32_t mode, const RdPlainSoa *o);
/* element i of the structure as an RdPlainVtx */
void rd_plain_soa_get(const RdPlainSoa *s, uint32_t i, RdPlainVtx *o);
/* the lanes' implementation ("SSE2", "NEON" or "C") */
const char *rd_plain_lane_name(void);

/* vu_divide on o->h: p, gx, gy, gz and gsOk; returns q (vu_rcp(h.w)) */
float rd_plain_divide(RdPlainVtx *o);
/* vu_inside: lo.x < p.x, lo.y < p.y, lo.w < w, p.x < hi.x, p.y < hi.y,
   w < hi.w; 1 or 0 */
uint32_t rd_plain_inside(const float p[2], float w, const float lo[4], const float hi[4]);

/* the vertex's twelve record words (vu_pre_out) */
void rd_plain_record_words(const RdPlainVtx *v, uint32_t out[RD_PLAIN_REC_WORDS]);

/* the record words of a prelit pre-pass entry's vertices cb->rec[2] + id
 * for id in [0, count) (vu_prelit_pre_vs), in round to nearest (the
 * caller's mode put back): out[id] */
void rd_plain_prelit_records(const IcoVuCB *cb, const uint32_t (*stream)[4], uint32_t streamQw,
                             uint32_t count, uint32_t (*out)[RD_PLAIN_REC_WORDS]);

/* The comparison of two vertices' record words (the CPU's and a GPU's) */
enum {
    RD_PLAIN_SAME = 0,   /* every word the same */
    RD_PLAIN_WITHIN = 1, /* words differ, within the bound */
    RD_PLAIN_PAST = 2    /* past the bound */
};

/* the fields the differing words are counted by */
enum {
    RD_PLAIN_F_H = 0,
    RD_PLAIN_F_P,
    RD_PLAIN_F_Z,
    RD_PLAIN_F_RGBA,
    RD_PLAIN_F_STQ,
    RD_PLAIN_F_FLAGS,
    RD_PLAIN_FIELDS
};

typedef struct RdPlainDiff {
    uint64_t vertices;               /* compared */
    uint64_t words;                  /* compared (12 a vertex) */
    uint64_t differ;                 /* words that differ */
    uint64_t field[RD_PLAIN_FIELDS]; /* of them, by field */
    uint64_t within, past;           /* vertices within the bound, past it */
    uint32_t xyMax;                  /* the largest GS X or Y difference (1/16 px) */
    uint32_t rgbaMax;                /* the largest colour channel difference */
    char first[200];                 /* the first differing vertex, in words */
} RdPlainDiff;

/* the field of record word w (0 .. 11) */
int rd_plain_word_field(uint32_t w);
const char *rd_plain_field_name(int field);

/* cpu against gpu: RD_PLAIN_SAME, _WITHIN or _PAST, counted into d (d may
 * be NULL); what names the vertex in d->first */
int rd_plain_compare(const uint32_t cpu[RD_PLAIN_REC_WORDS], const uint32_t gpu[RD_PLAIN_REC_WORDS],
                     const char *what, RdPlainDiff *d);

/* the gate's verdict on d: under RD_PLAIN_EXACT no word differs, else no
 * vertex is past the bound */
bool rd_plain_gate_pass(const RdPlainDiff *d);

#ifdef __cplusplus
}
#endif

#endif /* PORT_RENDER_RD_PLAIN_EVAL_H */
