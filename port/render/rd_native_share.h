/* rd_native_share.h: shared vertices for the native draw's skinned meshes
 * and for its marks form on a batch with a later mark (docs/port/
 * NATIVE_DRAW.md, "Shared vertices of the skinned and later-marked
 * meshes").
 *
 * Why.  The native draw (rd_native.h) runs its vertex shader once an index
 * value the GPU does not reuse.  A prelit or lit mesh's plain batches take
 * the shared list (rd_vu_share.h: one value a vertex, so about 1.25
 * invocations a triangle against 3), but two forms still named every corner
 * by its own value: a skinned mesh (no shared list was made for one) and a
 * batch with a later mark (the marks form's vertex shader reads the marks of
 * the triangle its value names, so it took the mesh's own list).  A skinned
 * vertex is the dearest the native draw shades (two bones, their normals,
 * the lights: vu_native_skin_vs about 4,200 SPIR-V words).
 *
 * What.  At a mesh's first upload (rd_vu_share.c rd__vu_share_build) where
 * this is asked for: a skinned mesh's shared list, its values chosen as the
 * prelit meshes' (rd_vu_share.h) with no filler (the cluster program reads
 * no mark); in a batch with a later mark, the values made for the marks
 * form: a plain triangle's corner (no hide, no later mark) takes a value of
 * a plain triangle that has the same vertex, a later triangle keeps its own
 * three values, a hidden one its own corner 0's three times.  A native draw
 * of a skinned command (rd_replay_vu.c vuNativeVerdict) and of a range with
 * a later batch outside code 36's cut and kick forms (rd_native.c
 * rd__native_command, RD_NATIVE_FORM_SHARE_NEW on the form; only through
 * the command's own VuCB, no cut or kick flag) draws from that list.
 *
 * Why the same bytes.  vu_native_skin_vs's output at a value depends on its
 * vertex alone (vu_skin_vertex(v): no mark, no triangle, no flat output),
 * so one invocation a vertex writes what each corner's own did.  The marks
 * form's (vu_native_prelit_marks_vs, vu_native_lit_marks_vs) depends on the
 * vertex and, through the value's kick, on that triangle's marks: hidden
 * culls, later adds vu_later_bias of its three vertices, and in code 36's
 * cut and kick draws the triangle's own clip verdict.  Without the cut and
 * kick flags a value of a plain triangle writes the vertex's plain output,
 * whichever plain triangle it names, so every corner of a plain triangle is
 * what its own value gave; a later triangle's corners are its own values; a
 * hidden triangle draws nothing either way.  The same triangles in the same
 * order from the same per-vertex outputs: the same pixels.
 *
 * The shapes the index compaction drew and the phone did not survive
 * (build-host ROOT179: S1 a draw's smallest value not a multiple of 4, S2 a
 * draw of fillers alone) are avoided by construction: these lists are
 * written once by the CPU at the mesh's first upload, like the mesh's own
 * list, never by the GPU and never a picture; a run of batches' smallest
 * value is 4 k for its first kick k (rd_vu_share.h); a skinned list holds no
 * filler, and a range of batches that are hidden whole (RD_VU_SHARE_EMPTY)
 * is never drawn from the shared list (rd__vu_share_fillers_only: drawn
 * nothing where the native draw takes it, else by the marks form on the
 * mesh's own list).  rd_vu_share_native_test asserts both over random
 * meshes.
 *
 * Contained.  Asked for where the native draw is on and the device table's
 * NATIVE_SHARE says so (the row mali), by the build's default (on in a
 * release and a release candidate alike), or by the tests' ICO_RD_NATIVE_DRAW; off with the tests' ICO_RD_NATIVE_SHARE=0
 * and on a start after a lost one (the loss ladder: the native draw is off
 * then too).  The native draw's start-up check (rd_native_selftest.c) draws
 * its frame natively a second time with these lists off and holds the two
 * pictures to the same bytes; where they differ (or no draw took them) they
 * are off for the run and the native draw stays on.  The bench's candidate
 * "the native draw's shared vertices of the skinned and later-marked meshes
 * off" (rd_bench.c, exact) prices them on the player's frame. */
#ifndef PORT_RENDER_RD_NATIVE_SHARE_H
#define PORT_RENDER_RD_NATIVE_SHARE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct RdMeshRec;

/* a bit on a command's native form (rd_native.h RD_NATIVE_FORM_*): its draw
   takes the shared list's skinned or later form */
#define RD_NATIVE_FORM_SHARE_NEW 32u

/* Asked for this run (read once, after the native draw's mode: the device
   table's row is read through the live limits) */
bool rd__native_share_asked(void);
/* asked, not refused by the start-up check, not forced off (the bench, the
   check's second replay) */
bool rd__native_share_on(void);
/* the start line (rd_native.c rd_native_draw_mode's first read): nativeAsked
   the native draw asked for before the loss ladder */
void rd__native_share_start(bool nativeAsked);
/* -1 as decided, 0 off (the bench's candidate, the start-up check's second
   replay); returns the force before */
int rd__native_share_force(int v);

/* the start-up check's verdict: same (the two pictures byte for byte),
   differ of pixels, the draws through these lists in the check's native
   replay and their index values and vertex invocations */
void rd__native_share_verdict(bool same, uint64_t differ, uint64_t pixels, uint64_t draws,
                              uint64_t values, uint64_t invocations);
/* the tests' ICO_RD_NATIVE_SELFTEST_SABOTAGE=share: the check's second
   picture changed by a byte (the way back taken) */
bool rd__native_share_sabotaged(void);

/* Whether a native draw of mesh m's batches first .. last - 1 over
   [firstIndex, end) takes these lists: on, a shared list, the range the
   batches', not hidden whole; skin: m a skinned mesh.  *saved the vertex
   invocations its values save. */
bool rd__native_share_skin(const struct RdMeshRec *m, uint32_t first, uint32_t last,
                           uint32_t firstIndex, uint32_t end, uint32_t *saved);
bool rd__native_share_later(const struct RdMeshRec *m, uint32_t first, uint32_t last,
                            uint32_t firstIndex, uint32_t end, uint32_t *saved);

/* the counts (the replay's thread): a draw through these lists (skin: a
   skinned one, else the marks form's), its triangles, index values and
   vertex invocations; a draw of a range hidden whole drawn as nothing */
void rd__native_share_drawn(bool skin, uint32_t tris, uint32_t values, uint32_t invocations);
void rd__native_share_skipped(uint32_t tris);
void rd__native_share_totals(uint64_t *draws, uint64_t *values, uint64_t *invocations);
void rd__native_share_reset(void);
/* the native draw's line's part: "shared vertices of the skinned and
   later-marked meshes: on: D draws (S skinned, L in the marks form), T
   triangles, I vertex invocations of V index values, F draws of hidden
   batches alone drawn as nothing"; snprintf's count */
int rd__native_share_text(char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
