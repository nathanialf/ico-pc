/* rd_vfetch_rows.h: the rc bench's vertex fetch rows (port/render/rd_vfetch_rows.c,
 * port/shaders/vfetch_probe.hlsl; docs/port/ANDROID_DIAGNOSTICS_BENCH.md, "The vertex fetch
 * rows").
 *
 * Why.  On the Pixel 4 XL the title's late phase (34k triangles, about 290 draws a picture) costs
 * 38.1 ms of GPU time a picture on OpenGL ES against 31.2 on Vulkan, and Vulkan reads the same
 * record by the same gather from the same HLSL (vu_main_vs's StructuredBuffer reads), fast with
 * the VU pre-pass on.  So the gather is not slow on the GPU as such; something in OpenGL ES's
 * form of it may be.  These rows separate the candidates on the device: one synthetic scene a
 * row, the same in every row (RD_VF_TRIS triangles in RD_VF_DRAWS draws of RD_VF_TRIS_DRAW,
 * each draw a run of a 145 x 118 grid of quads over the target, depth 0.5 under GEQUAL with Z
 * write), drawn in a pass of its own after the walk on a scratch target of SCENE's size with a
 * depth of its own (colour and depth cleared and stored, so a tiler bins and draws it as SCENE's
 * pass), its words read a different way in each row:
 *   a  ATTR    the three planes as plain vertex attributes: no buffer or texture read in the
 *              vertex stage (the floor)
 *   b  GATHER  vu_main_vs's reads from two storage blocks by the vertex index (kick * 4 + corner):
 *              the verdict word and the corner's three planes, the six flat words on corner 0
 *   c  BTEX    the same reads with the second block read through a buffer texture (texelFetch on
 *              usamplerBuffer): offered on OpenGL ES where the start took ICO_RHI_GL_RECORD_TEX=1
 *              (gl_es_fall.c: the block of type vu_rec_buf in the draws that read it; the game's
 *              own record is then read that way too, in the baseline as well)
 *   d  INST    every word of the triangle as 16 per-instance attributes (3 vertices an instance,
 *              divisor 1), the draw's range by the vertex buffer's offset rebound before each
 *              draw (glBindVertexBuffer: OpenGL ES 3.2 has no base instance)
 *   e  DEAD    ATTR's attributes with GATHER's two storage blocks declared and bound, their reads
 *              behind a word of the uniform block that is 0 at run time: "a vertex stage that has
 *              a storage block" apart from "the reads"
 *   f  WIDE    GATHER with vu_main_vs's ten outputs (three noperspective, seven flat, all highp)
 *              in place of one colour
 * So b less a is what the gather costs over plain attributes, e less a what a storage block's
 * presence costs, b less e the reads, c and d against b the other two forms, f less b the
 * outputs.  The attribute forms carry the words as 32-bit float attributes (RHI_VTX_F32x4, the
 * bits read back with asuint: every word is a finite float's, so no conversion changes it).
 *
 * The rows are exact: the frame's picture is the baseline's (the scratch target is never shown;
 * the bench's picture check holds it).  Each row's scratch picture is read back once (a copy at
 * one replay, read when its frame slot comes round) and hashed: every row's must be row a's (the
 * same triangles and colours by construction), said on the row's line and on the ranking line.
 * Pipeline statistics are not read (the RHI has no such query; OpenGL ES 3.2 has none): the
 * vertices each row submits are said by construction (RD_VF_TRIS x 3).
 *
 * The family: vfetch, their own (port/platform/bench_rows.h ICO_BENCH_FAM_VFETCH): run only
 * where ROWS names them (ROWS=vfetch takes them all; not under adreno or all); exact, nothing
 * left out.
 * Every hook first tests the row in force: nothing runs in play.  Each row's line, once a frame:
 * `rd: vfetch: <row>: <what> (the rc bench's row; replay R; reported once a frame)`; the bench's
 * ranking line after the frame's rows (rd_bench_run.c): `bench: frame F | vfetch: ...`.
 * The modules, buffers and targets are made at a row's first draw and kept to the shutdown
 * (rd__adreno_shutdown calls rd__vf_shutdown). */
#ifndef PORT_RENDER_RD_VFETCH_ROWS_H
#define PORT_RENDER_RD_VFETCH_ROWS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct Replay;
struct IcoBenchRun;
struct IcoBenchResult;

enum { RD_VF_ATTR = 0, RD_VF_GATHER, RD_VF_BTEX, RD_VF_INST, RD_VF_DEAD, RD_VF_WIDE, RD_VF_ROWS };

/* the scene: a grid of RD_VF_COLS x RD_VF_GRID_ROWS quads, two triangles each, in RD_VF_DRAWS
   draws of RD_VF_TRIS_DRAW triangles (the title's late phase: about 34k triangles, 290 draws) */
#define RD_VF_COLS 145u
#define RD_VF_GRID_ROWS 118u
#define RD_VF_TRIS (RD_VF_COLS * RD_VF_GRID_ROWS * 2u)
#define RD_VF_DRAWS 290u
#define RD_VF_TRIS_DRAW (RD_VF_TRIS / RD_VF_DRAWS)
/* a triangle's words (uint4 each): the verdict word, corner 0's, 1's and 2's three planes, the
   six flat words */
#define RD_VF_WORDS 16u

/* the rows the host's ROWS takes (bit k; rd_bench_run.c, around the variants' listing; 0 after
   it): a row not taken is never offered, so a run without ROWS lists none of them and the
   bench's cap of variants (ICO_BENCH_VARIANTS) keeps its slots for the others */
void rd__vf_listed(uint32_t rows);

/* row k's name ("" past them; under 96 bytes, each begins "vfetch <letter>: ") */
const char *rd__vf_name(int k);
/* whether row k is offered (a device, SCENE, the row's modules in the table; BTEX on OpenGL ES
   with ICO_RHI_GL_RECORD_TEX=1 alone); never on a start after a lost one */
bool rd__vf_offer(int k);
/* a frame's rows planned: each row's lines said anew, the picture hashes cleared */
void rd__vf_plan(void);
/* the row in force for the next replays (-1 none) */
void rd__vf_force(int k);
int rd__vf_forced(void);
/* the walk's end (rd_adreno_rows.c rd__adreno_probe_due with l < 0): the row in force draws its
   pass there once a replay */
bool rd__vf_due(int l);
void rd__vf_draw(struct Replay *r);
/* the modules, buffers, targets and layouts destroyed */
void rd__vf_shutdown(void);
/* the ranking line of a frame's run, after the bench's own "bench: frame F | " (rd_bench_run.c
   writes that lead and says the line after the frame's rows; the lead is not in this file, which
   a build that is not a release candidate's links too: tools/check_rc_text.py): the vfetch rows
   by GPU time a picture; 0 with out "" where the run has none */
int rd__vf_rank_line(char *out, size_t size, const struct IcoBenchRun *run,
                     const struct IcoBenchResult *res);

/* pure, for the tests: triangle t's words (w[i][0..3] word i), and the float bits behind one */
void rd__vf_tri_words(uint32_t t, uint32_t w[RD_VF_WORDS][4]);
/* row k's picture hash after the readback (false: not read yet) */
bool rd__vf_hash_of(int k, uint64_t *hash);
/* the tests' picture hash of n 32-bit words */
uint64_t rd__vf_hash_words(const uint32_t *words, size_t n);

#ifdef __cplusplus
}
#endif

#endif
