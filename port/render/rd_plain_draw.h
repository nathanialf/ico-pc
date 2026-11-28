/* rd_plain_draw.h: the plain path's draw (docs/port/PIPELINES.md, "The
 * plain path"), behind the tests' env word ICO_RD_PLAIN_DRAW.
 *
 * With ICO_RD_PLAIN_DRAW=1 a draw of a prelit mesh command the vertex
 * pre-pass recorded (rd_replay_vu.c vuDraw: RD_VS_VU_MAIN, a CPU index
 * list, not the index compaction's, not the skin check's or the loss
 * bisect's) is drawn from corners the CPU evaluated:
 *   - the command's vertices and triangles once a replay (rd_plain_eval.h,
 *     rd_plain_tri.h: the record's words, which rd_plain_eval_ab holds to
 *     the GPU's byte for byte), from the same VuCB, FrameCB, card bits,
 *     stream and marks the record stages read;
 *   - each index value of the draw (kick * 4 + corner) its corner as
 *     vu_main_vs outputs it (rd_plain_corner.h), under the draw's own
 *     flags, written once into the upload ring (plain_corner.hlsl's form:
 *     four qwords, eleven at a provoking corner with planes);
 *   - a CPU-written index list of those corners' places in t5, in the
 *     draw's order, a triangle whose three corners are all VU_CULLED left
 *     out (no fragment either way; a draw left with none keeps its first);
 *   - the same passes, pipelines but for the vertex shader
 *     (RD_VS_VU_PLAIN, plain_corner_vs), DrawCBs and bind groups; the draw
 *     is drawn alone (not held in the merge's run).
 * A draw whose pipeline cannot be had yet (the start-up set's gathering),
 * whose values fall outside its command, or whose ring room is missing
 * keeps the record path, counted.  ICO_RD_PLAIN_DRAW=count draws every
 * draw through the record path and counts the same draws (the A side of
 * rd_plain_draw_ab).  ICO_RD_PLAIN_DRAW_MAX=N takes only the process's
 * first N such draws to the plain path and logs the Nth's place (the test's
 * bisect to the first draw whose picture differs).  The replay tool's
 * --stats prints rd_plain_draw_stats_text. */
#ifndef PORT_RENDER_RD_PLAIN_DRAW_H
#define PORT_RENDER_RD_PLAIN_DRAW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct IcoVuCB;
struct IcoFrameCB;

/* the env word: 0 off, 1 count, 2 on (read once) */
enum { RD_PLAIN_DRAW_OFF = 0, RD_PLAIN_DRAW_COUNT = 1, RD_PLAIN_DRAW_ON = 2 };

int rd_plain_draw_mode(void);
/* ICO_RD_PLAIN_DRAW=1 */
bool rd_plain_draw_on(void);

/* the run's line ("" and 0 when the word is unset) */
int rd_plain_draw_stats_text(char *out, size_t cap);

/* VuVSOut's varyings a vertex, the position left out (both paths) */
#define RD_PLAIN_VARYING_BYTES 148u
/* a corner's qwords in the ring: four, eleven with the planes */
#define RD_PLAIN_CORNER_QW 4u
#define RD_PLAIN_CORNER_PLANES_QW 11u

#ifdef PORT_RENDER_RD_INTERNAL_H
/* The command a draw is of: what its record stages read (rd_plain_ab.h's
   entry: the VuCB as its pre-pass draws have it, draw[0] 0 and the stream
   from its first qword with its mark bytes after it), its vertices
   [first, first + count) */
typedef struct RdPlainCmd {
    const void *key; /* the replay's entry (its pointer: one evaluation a replay) */
    const struct IcoVuCB *cb;
    const struct IcoFrameCB *fr;
    const uint32_t (*bones)[4];
    const uint32_t (*stream)[4];
    uint32_t streamQw;
    uint32_t zeroWord;
    uint32_t first, count;
    const char *mesh;
} RdPlainCmd;

/* whether the command is evaluated for this replay (key and replay the
   same); else false, and the caller builds its RdPlainCmd */
bool rd__plain_cmd_ready(const void *key);
/* the command evaluated now (its vertices and triangles, its stream and
   VuCB copied); false when it cannot be held */
bool rd__plain_cmd_set(const RdPlainCmd *c);

/* the place of the draw being decided: 1 when it goes to the plain path
   (ICO_RD_PLAIN_DRAW_MAX), counted */
bool rd__plain_draw_take(uint32_t pass, int list);

/* One draw of the command set last: its index values values[0 .. count),
   its flags drawZ (vu_draw.z as drawn), merge 1 where its pipelines are the
   merge builds (vu_fused_out).  The corners and the list written into the
   ring: *ibOff, *outCount the list; false (nothing to draw from it: the
   record path draws it, counted under why) */
bool rd__plain_draw_build(const uint32_t *values, uint32_t count, uint32_t drawZ, bool merge,
                          uint64_t *ibOff, uint32_t *outCount);
/* a draw that went back to the record path after it was built or taken
   (its pipeline) */
void rd__plain_draw_fallback(const char *why);
/* ICO_RD_PLAIN_DRAW=count: a draw the plain path would take, its count
   index values */
void rd__plain_draw_count(uint32_t count);
/* the ring bytes a mesh draw of count index values can take */
uint64_t rd__plain_ring_bytes(uint32_t indexCount);
/* the buffers freed (rd__vu_prepass_shutdown) */
void rd__plain_draw_shutdown(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* PORT_RENDER_RD_PLAIN_DRAW_H */
