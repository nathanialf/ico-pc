/* rd_plain_corner.h: the plain path's CPU evaluation of a triangle's corner
 * as the main vertex shader outputs it (docs/port/PIPELINES.md, "The plain
 * path"): vu_tri.hlsl vu_main_vs for a prelit kick in its shipped build
 * (ICO_VU_EARLY 1, ICO_VU_FLAT0 1), from the corner's vertex and the
 * triangle's slots A, B and C as rd_plain_eval and rd_plain_tri compute
 * them, statement for statement in the shader's order (-ffp-contract=off):
 *   - the verdict (rd_plain_verdict); a culled triangle's corner is
 *     vu_out_init's (VU_CULLED, colour 0, STQ (0, 0, 1), plane (1, 0));
 *   - the corner's colour and STQ; its position by the code
 *     (vu_corner_position: vu_vtx_position, vu_corner_cut_position with the
 *     VU_F_EXTENDED snap, clip mode none's wrapped vu_gs_position);
 *   - plane.y 1 on a side band's triangle; under the chain, plane.x the
 *     corner's plane distance and the later bias (vu_later_bias);
 *   - at corner 0 where the planes hold (exact, the exact viewport) the
 *     flat planes from slots A and B (vu_rec_planes);
 *   - in the merge builds the fused scissor pair's r.w and plane.x
 *     (vu_fused_out).
 * The output is VuVSOut's lanes in its order (pos, col, stq, plane, a0, a1,
 * x0, x1, y0, y1, r: 41 floats, 164 bytes), what the plain path's vertex
 * shader fetches and passes on.  Pure C (rd_plain_eval_test t10; the
 * pictures of the two paths compared: the plain path's check). */
#ifndef PORT_RENDER_RD_PLAIN_CORNER_H
#define PORT_RENDER_RD_PLAIN_CORNER_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_plain_eval.h"
#include "rd_plain_tri.h"

#ifdef __cplusplus
extern "C" {
#endif

/* VuVSOut, lane for lane */
typedef struct RdPlainOut {
    float pos[4];
    float col[4];
    float stq[3];
    float plane[2];
    float a0[4], a1[4], x0[4], x1[4], y0[4], y1[4], r[4];
} RdPlainOut;

#define RD_PLAIN_OUT_FLOATS 41u

/* vu_out_init */
void rd_plain_out_init(RdPlainOut *o);

/* vu_gs_position (wrap: X and Y keep their low 16 bits) */
void rd_plain_gs_position(const IcoFrameCB *fr, int32_t gx, int32_t gy, int32_t gz, bool wrap,
                          float out[4]);
/* vu_corner_cut_position (vtx: the corner's vu_vtx_position; drawZ the
   draw's flags, vu_draw.z) */
void rd_plain_corner_cut_position(const IcoFrameCB *fr, const RdPlainVtx *v, const float vtx[4],
                                  uint32_t drawZ, float out[4]);
/* vu_corner_position: by the code at (0 VU_CULLED, 1, 2, 3) */
void rd_plain_corner_position(const IcoFrameCB *fr, const RdPlainVtx *me, uint32_t mode,
                              uint32_t at, uint32_t drawZ, float out[4]);
/* vu_later_bias */
float rd_plain_later_bias(const RdPlainVtx *a, const RdPlainVtx *b, const RdPlainVtx *c);

/* corner (0, 1, 2) of the triangle of kick (its vertices v[0..2], kick - 2
   .. kick; its words t) as vu_main_vs outputs it under the draw's flags
   drawZ (vu_draw.z with the pass's flags); merge 1 for the merge builds
   (vu_fused_out applies) */
void rd_plain_corner(const RdPlainTriIn *in, uint32_t kick, uint32_t corner, const RdPlainVtx v[3],
                     const RdPlainTri *t, uint32_t drawZ, bool merge, RdPlainOut *o);

/* The plain draw's ring forms of a corner (plain_corner.hlsl): the form a
   corner takes, RD_PLAIN_REC_NONE where none fits */
enum {
    RD_PLAIN_REC_NONE = 0,
    RD_PLAIN_REC_DENSE = 1,  /* its vertex's dense GS record */
    RD_PLAIN_REC_GS = 2,     /* a GS record of its own (the wrap, the side band, a plane x) */
    RD_PLAIN_REC_CLIP = 3,   /* raw: the homogeneous position the GPU clips */
    RD_PLAIN_REC_CULLED = 4, /* raw: vu_out_init */
    RD_PLAIN_REC_LATER = 5   /* raw: the later bias in pos.z */
};

/* vertex v's dense GS record (absolute vertex `vertex` for the chain
   plane's distance, chainPlane whether the draw has one): GS X, Y, Z, flags
   (bit 2 the distance qword), STQ, the colour's bytes, the distance; its
   qwords (2 or 3) */
uint32_t rd_plain_dense_record(const RdPlainTriIn *in, const RdPlainVtx *v, uint32_t vertex,
                               bool chainPlane, uint32_t w[12]);
/* corner `corner` of the triangle of kick (vertices v[0..2], words t, its
   verdict ver: at | exact << 2 | beside << 3 | culled << 4 under drawZ) as
   a record: its words in w (a GS record's flags without the anchor bits),
   *qw its qwords, the form; every lane but the flat planes the same as
   rd_plain_corner's (rd_plain_record_decode reads them back) */
int rd_plain_corner_record(const RdPlainTriIn *in, uint32_t kick, uint32_t corner,
                           const RdPlainVtx v[3], const RdPlainTri *t, uint32_t ver, uint32_t drawZ,
                           bool merge, uint32_t w[12], uint32_t *qw);
/* a record's lanes as plain_corner_vs reads them (form 0 a GS record, 1 a
   raw one), the flat planes left at vu_out_init's */
void rd_plain_record_decode(const IcoFrameCB *fr, const uint32_t w[12], uint32_t form,
                            RdPlainOut *o);

#ifdef __cplusplus
}
#endif

#endif /* PORT_RENDER_RD_PLAIN_CORNER_H */
