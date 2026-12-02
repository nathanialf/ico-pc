/* rd_vtx_pos.h: the native draw's position-only stream and its grids'
 * shared vertices (docs/port/NATIVE_DRAW.md, "The position-only stream and
 * the grids' shared vertices").
 *
 * Why.  On a tile-based GPU (the Mali-G52 the owner's goal is set on) a
 * vertex shader runs first for its position alone, every vertex of every
 * draw, to bin the triangles; the rest of the shader runs later for the
 * vertices of triangles that are seen.  The native draw (rd_native.h) reads
 * a mesh's stream as the VIF unpacked it: one vertex's qwords together
 * (prelit 48 bytes: position, ST, colour; lit 64: position, normal, ST,
 * colour; skinned 80: position, normal, weights, ST, colour), so the
 * position part's reads of the position qword alone touch the cache lines
 * of every other qword between them.  And a grid's native draw (the mesh
 * program: cloth, flags, the barrier) shades each corner by its own index
 * value, three invocations a triangle, where its vertex alone decides the
 * output.
 *
 * What.
 *   - The position-only stream: at a mesh's first upload where this is
 *     asked for, a copy of its position qwords (and of a skinned vertex's
 *     weight qword after each: the cluster program's position reads both)
 *     is written once by the CPU after the mesh's index lists in the same
 *     arena range (rd_vu_share.c rd__mesh_index_bytes and
 *     rd__mesh_write_indices), the same words as the stream's: 16 bytes a
 *     prelit or lit vertex, 32 a skinned one.  A native draw of the mesh
 *     from the arena names it in its VuCB (vu_rec.y the qwords a vertex,
 *     vu_rec.z its first qword in the bound range; vu_rec.x..z are read by
 *     nothing else in a native draw), and the native vertex shaders read the
 *     position (and the weights) there (vu_common.hlsli VU_POS_QW,
 *     VU_WT_QW), every other qword from the stream.  vu_rec.y 0: the
 *     stream's own qwords, as before.
 *   - The grids' shared vertices: a grid the native draw takes is drawn
 *     through a second list in the ring, written by the CPU for the draw as
 *     the grid's own list is, whose every value is its vertex's canonical
 *     one (vertex k: (k + 2) * 4, corner 0 of the triangle it would kick),
 *     so the GPU shades a vertex once where it reuses it.
 *
 * Why the same bytes.  The position stream holds the stream's own words, so
 * the shader computes the same floats from them.  vu_native_grid_vs's
 * output at a value depends on its vertex alone (vu_grid_vertex(v), no
 * mark, no triangle, no flat output), so one invocation a vertex writes
 * what each corner's own did; the triangles and their order are the
 * list's.
 *
 * The shapes the index compaction drew and the phone did not survive
 * (build-host ROOT179: S1 a draw's smallest value off a multiple of 4, S2 a
 * draw of fillers alone) are not drawn: every grid value is a multiple of
 * 4, the smallest 8 as the own list's, no filler; the position stream adds
 * no list, no descriptor and no pipeline (the same storage range the
 * stream is read through), and is never written by the GPU or again a
 * picture (a mesh written again, a morph, takes its lists with it into a
 * fresh range, rd_upload.c).
 *
 * Contained.  Asked for where the native draw is on and the device table's
 * NATIVE_VTXPOS says so (no row sets it), by the build's default (on in a
 * release and a release candidate alike: the owner's ruling of 2026-12-02),
 * or by the tests' ICO_RD_NATIVE_DRAW; off with the tests' ICO_RD_VTX_POS=0 and on a start
 * after a lost one (the loss ladder: the native draw is off then too).  A
 * draw whose mesh has no copy in the arena (the ring's meshes, a mesh
 * written again this replay) or whose copy lies past the bound storage
 * range reads the stream as before.  The native draw's start-up check
 * (rd_native_selftest.c) draws its frame natively once more with these
 * off and holds the two pictures to the same bytes; where they differ (or
 * no draw took them) they are off for the run and the native draw stays
 * on.  The rc bench's exact candidate prices them on the player's frame. */
#ifndef PORT_RENDER_RD_VTX_POS_H
#define PORT_RENDER_RD_VTX_POS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct RdMeshRec;
struct IcoVuCB;

/* ------------------------------------------------------------- pure
 * (rd_vtx_pos_lay.c: no device, no log; rd_vtx_pos_test links it alone) */

/* the qwords a vertex of the position stream of a mesh of qwPerVertex
   qwords (rd_mesh.h RD_VU_QW_*): 1 prelit or lit (the position), 2 skinned
   (the position and the weights), 0 any other layout (no stream) */
uint32_t rd_vtx_pos_qw_of(uint32_t qwPerVertex);
/* its byte offset from the lists' first byte (listBytes of index lists
   before it, at a qword) and its bytes */
uint64_t rd_vtx_pos_at(uint64_t listBytes);
uint64_t rd_vtx_pos_bytes(uint32_t vertexCount, uint32_t posQw);
/* the stream's position qwords (and a skinned vertex's weight qword, its
   qword 2) into out, posQw a vertex; sabotage: vertex v's position taken
   from vertex v + 1 (the last from vertex 0), the tests' fault */
void rd_vtx_pos_fill(const float (*stream)[4], uint32_t vertexCount, uint32_t qwPerVertex,
                     uint32_t posQw, bool sabotage, float (*out)[4]);
/* a grid's shared list (batches strips of vpb vertices, vpb >= 3): the
   value of corner c of the triangle kicked at vertex v (2 .. vpb - 1) of
   strip b, its vertex b vpb + v - 2 + c's canonical value ICO_VU_INDEX(b
   vpb + v + c, 0); sabotage: the vertex's neighbour (k ^ 1 in its strip
   where that is one) */
uint32_t rd_vtx_pos_grid_value(uint32_t b, uint32_t vpb, uint32_t v, uint32_t c, bool sabotage);
/* the whole list, batches (vpb - 2) 3 values, in the own list's order;
   its largest value */
void rd_vtx_pos_grid_list(uint32_t batches, uint32_t vpb, bool sabotage, uint32_t *out);
uint32_t rd_vtx_pos_grid_hi(uint32_t batches, uint32_t vpb);
/* Whether the position stream at posOff (posBytes) of a buffer of bufSize
   bytes is read through the storage range the stream at streamOff
   (streamSize) is bound by (rd_replay_vu.c vuGroup: the buffer from 0 to
   bufSize, cut to maxRange where that is set, the stream inside it at a
   qword): *qw its first qword there */
bool rd_vtx_pos_place(uint64_t bufSize, uint64_t maxRange, uint64_t streamOff, uint64_t streamSize,
                      uint64_t posOff, uint64_t posBytes, uint32_t *qw);

/* ------------------------------------------------------------- the run
 * (rd_vtx_pos.c; the replay's thread) */

/* asked for this run (read once, after the native draw's mode) */
bool rd__vtx_pos_asked(void);
/* asked, not refused by the start-up check, not forced off (the bench, the
   check's second replay) */
bool rd__vtx_pos_on(void);
/* the start line (rd_native.c rd_native_draw_mode's first read):
   nativeAsked the native draw asked for before the loss ladder */
void rd__vtx_pos_start(bool nativeAsked);
/* -1 as decided, 0 off; returns the force before */
int rd__vtx_pos_force(int v);
/* the tests' sabotage (ICO_RD_VTX_POS=sabotage, or the start-up check's
   ICO_RD_NATIVE_SELFTEST_SABOTAGE=vtxpos): the streams written with each
   position one vertex on, the grids' values a neighbour's */
bool rd__vtx_pos_sabotaged(void);
/* the start-up check's verdict: same (its two pictures byte for byte),
   differ of pixels, the draws through the position stream and the grid
   draws through shared values in the check's native replay */
void rd__vtx_pos_verdict(bool same, uint64_t differ, uint64_t pixels, uint64_t posDraws,
                         uint64_t gridDraws);
void rd__vtx_pos_totals(uint64_t *posDraws, uint64_t *gridDraws);

/* A mesh's stream at its first upload (rd_upload.c, before the uploads):
   made where asked, for a prelit, lit or skinned layout, not a transient
   mesh; its device copy marked for the upload with it */
void rd__vtx_pos_consider(struct RdMeshRec *m);
/* the bytes after the index lists of listBytes (0: none) and their write
   (rd_vu_share.c rd__mesh_index_bytes, rd__mesh_write_indices) */
uint64_t rd__vtx_pos_tail_bytes(const struct RdMeshRec *m, uint64_t listBytes);
void rd__vtx_pos_write(const struct RdMeshRec *m, uint64_t listBytes, uint8_t *lists);
/* the ring's estimate of m's stream (rd__mesh_ring_bytes): its bytes where
   it is made or may be by the upload */
uint64_t rd__vtx_pos_ring_bytes(const struct RdMeshRec *m);
/* a grid command's shared list in the ring's estimate (rd_upload.c) */
uint64_t rd__vtx_pos_grid_ring_bytes(uint32_t batches, uint32_t vpb);

/* A native draw's words (rd_replay_vu.c vuDraw, once it is taken): vu_rec.x
   to z of vcb, its mesh m (NULL: a grid) drawn from the stream at
   streamOff of streamBuf (bufSize bytes), inv vertex invocations at most;
   counted */
void rd__vtx_pos_draw(const struct RdMeshRec *m, uint32_t streamBuf, uint64_t bufSize,
                      uint64_t streamOff, uint64_t streamSize, uint32_t inv, struct IcoVuCB *vcb);
/* a grid drawn natively through shared values: values index values, inv
   vertex invocations at most */
void rd__vtx_pos_grid_drawn(uint32_t values, uint32_t inv);
void rd__vtx_pos_reset(void);
/* the native draw's line's part: "the position-only stream and the grids'
   shared vertices: on: ..." (rd_native.c rd_native_draw_stats_text, the
   10 s line and --stats); replays the line's replays; snprintf's count */
int rd__vtx_pos_text(char *out, size_t cap, uint32_t replays);

#ifdef __cplusplus
}
#endif

#endif
