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
 *   - the verdict of every triangle of the draw first (rd_plain_verdict
 *     under the draw's own flags); a triangle whose three corners are all
 *     VU_CULLED is left out (no fragment either way; a draw left with none
 *     keeps its first) and none of its corners is evaluated;
 *   - each index value of a kept triangle (kick * 4 + corner) its corner
 *     as vu_main_vs outputs it (rd_plain_corner.h) but for the flat
 *     planes, as a record in the upload ring (plain_corner.hlsl's forms):
 *     the vertex's dense GS record (GS X, Y, Z, STQ, colour: two qwords,
 *     three under a chain plane) where the corner is the vertex at its GS
 *     position, else a GS record or a raw one of its own; a corner whose
 *     lanes depend on its vertex, position code and side band alone (every
 *     corner but one with the later bias) written once a draw and shared;
 *   - the flat planes of a triangle whose planes hold made by the vertex
 *     shader at its provoking corner from its three vertices' dense records
 *     (the record stages' own statements: vu_attr_planes, the anchor the
 *     CPU's, under a chain plane vu_plane_out's), so no per-triangle plane
 *     words are written; a provoking corner that is not its vertex's dense
 *     record takes one qword (its record and the dense one's place);
 *   - a CPU-written index list: each record's first qword in t5 times four
 *     plus its form, in the draw's order;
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

/* The evaluation's workers: at most this many threads */
#define RD_PLAIN_WORKERS_MAX 4
/* the workers for cpus hardware threads: every one but the two the game
   and the render thread hold, 1 to RD_PLAIN_WORKERS_MAX (0 on one core:
   the render thread evaluates); word the tests' ICO_RD_PLAIN_WORKERS (a
   count, 0 the render thread) when it is one */
int rd_plain_workers_for(int cpus, const char *word);

/* The cost test (rd_plain_cost): a capture's commands (ICO_RD_PLAIN_CAPTURE,
   the first replay's) put through the workers' job on one thread repeats
   times: the vertices, triangles, commands and draws, the kept triangles
   and the list values a picture, the draws that failed, the ms a picture
   in all and by stage (the vertices, the triangles' flags, the verdicts,
   the records and lists) */
typedef struct RdPlainCostResult {
    uint64_t vertices, triangles, commands, draws, kept, values, failed, bytes, found;
    double totalMs, ms[4];
    double bestMs; /* the quickest repeat (the mean is totalMs) */
    /* the render thread's parts a picture: the commands added (their
       inputs, their draws' reserves, the list block), the lists placed
       (between the phases: the last worker's), the draws found */
    double addMs, assignMs, findMs;
    /* a picture: the vertices through the four-lane loop and the lanes it
       ran past the commands' ends; the triangles' flags made four at a
       time and by rd_plain_tri_word (lanes that need the cut path, the
       anchor's distances or the scissor's corner code; each command's last
       n % 4) */
    uint64_t vecVertices, padLanes, tri4, tri1;
    /* the lanes' implementation (rd_plain_eval.h rd_plain_lane_name) */
    const char *lanes;
} RdPlainCostResult;

bool rd_plain_cost_file(const char *path, uint32_t repeats, RdPlainCostResult *out, char *why,
                        size_t cap);

/* the bytes a vertex's arrays hold (rd_plain_eval.h RdPlainSoa: 15 words;
   the cost test's count of bytes touched) */
#define RD_PLAIN_SOA_BYTES 60.0

/* VuVSOut's varyings a vertex, the position left out (both paths) */
#define RD_PLAIN_VARYING_BYTES 148u
/* the ring qwords an index value can take at most (the ring's estimate:
   its own record, three, and its share of the dense records and the
   triangles' qwords) */
#define RD_PLAIN_CORNER_MAX_QW 9u

#ifdef PORT_RENDER_RD_INTERNAL_H
/* The command a draw is of: what its record stages read (rd_plain_ab.h's
   entry: the VuCB as its pre-pass draws have it, draw[0] 0 and the stream
   from its first qword with its mark bytes after it), its vertices
   [first, first + count) */
/* a draw of a command the workers build ahead: its range of the command's
   list and its flags (vu_draw.z as drawn) */
typedef struct RdPlainVarSpec {
    uint32_t first, count, drawZ;
} RdPlainVarSpec;

#define RD_PLAIN_VARS_MAX 32u

typedef struct RdPlainCmd {
    const void *key; /* the replay's entry (its pointer: one evaluation a replay) */
    const struct IcoVuCB *cb;
    const struct IcoFrameCB *fr;
    const uint32_t (*bones)[4];
    const uint32_t (*stream)[4]; /* the mesh's own stream (not copied: fixed in a replay) */
    uint32_t streamQw;
    const uint8_t *marks; /* its mark bytes (rd_plain_tri.h RdPlainTriIn) */
    uint32_t markBytes, markQw;
    uint32_t zeroWord;
    uint32_t first, count;
    const char *mesh;
    const uint32_t *values;     /* the mesh's index list (ICO_VU_INDEX values) */
    bool merge;                 /* the main shader's pipelines are the merge builds */
    const RdPlainVarSpec *vars; /* its draws, built by the workers */
    uint32_t nVar;
} RdPlainCmd;

/* Why a plain draw, or a command before its evaluation, is refused (the
   draw keeps the record path; the command is not handed to the workers),
   each counted on the line under its name (rd__plain_refusal_name) */
enum {
    RD_PLAIN_NO_COMPACT = 0, /* its draws take the index compaction's lists */
    RD_PLAIN_NO_WINDOW,      /* the loss bisect's window */
    RD_PLAIN_NO_GATHER,      /* the start-up set's pipelines still being gathered */
    RD_PLAIN_NO_MAX,         /* past ICO_RD_PLAIN_DRAW_MAX (the tests) */
    RD_PLAIN_NO_SKIN,        /* the skin check's draw */
    RD_PLAIN_NO_OWN,         /* the programs' own vertex shaders (the main one not made) */
    RD_PLAIN_NO_LIST,        /* not indexed, or no CPU list */
    RD_PLAIN_NO_FUSED,       /* a fused scissor pair (the merge's run) */
    RD_PLAIN_NO_PIPE,        /* a pipeline of plain_corner_vs not had */
    RD_PLAIN_NO_EVAL,        /* its command could not be evaluated */
    RD_PLAIN_NO_BUILD,       /* its records or list could not be built */
    RD_PLAIN_NO_SELFTEST,    /* a start-up self-test's replay (each tests its own attempt
                                against the record path, never the plain draw's corners) */
    RD_PLAIN_NO_N
};

const char *rd__plain_refusal_name(int reason);

/* the replay's commands: begun after the pre-pass (the last replay's run
   joined; its commands none of whose draws were taken counted with their
   vertices), each added (its inputs copied), then handed to the workers;
   the draws' first need of a command joins them.  rd__plain_cmd_refuse:
   a command the replay's start does not hand to the workers (its draws
   would not take the plain path: reason), its draws counted */
void rd__plain_replay_begin(void);
/* a new ring took over (rd_ring.h): the list block reserved is the old one's */
void rd__plain_ring_moved(void);
bool rd__plain_cmd_add(const RdPlainCmd *c);
void rd__plain_cmd_refuse(int reason, uint32_t draws);
/* whether the next command's draws can be taken at all (not past
   ICO_RD_PLAIN_DRAW_MAX) */
bool rd__plain_cmd_takes(void);
void rd__plain_eval_start(void);

/* the draw the workers built of the command key: its range [first, first +
   count) of the command's list under drawZ; the list in the ring at *lOff (the workers wrote it there), *outCount
   values; false when none matches (the caller builds it) */
bool rd__plain_draw_find(const void *key, uint32_t first, uint32_t count, uint32_t drawZ,
                         uint64_t *lOff, uint32_t *outCount);
/* the render thread's ms holding and drawing the plain draws' runs
   (rd_replay_vu.c), for the line */
void rd__plain_note_ms(double ms);

/* whether the command is evaluated for this replay (the workers joined
   first: the draw needs its words); else false, and the caller builds its
   RdPlainCmd */
bool rd__plain_cmd_ready(const void *key);
/* a command the replay's start did not add, evaluated now on the render
   thread (its vertices and triangles, its inputs copied); false when it
   cannot be held */
bool rd__plain_cmd_set(const RdPlainCmd *c);

/* the place of the draw being decided: 1 when it goes to the plain path
   (ICO_RD_PLAIN_DRAW_MAX), counted */
bool rd__plain_draw_take(uint32_t pass, int list);

/* One draw of the command set last: its index values values[0 .. count),
   its flags drawZ (vu_draw.z as drawn), merge 1 where its pipelines are the
   merge builds (vu_fused_out).  The corners and the list written into the
   ring, the list at ring offset *lOff, *outCount; false (nothing to draw from it: the
   record path draws it, counted under why) */
bool rd__plain_draw_build(const uint32_t *values, uint32_t count, uint32_t drawZ, bool merge,
                          uint64_t *lOff, uint32_t *outCount);
/* a draw that went back to the record path after it was built or taken
   (its pipeline) */
void rd__plain_draw_fallback(int reason, const char *why);
/* a draw of an armed command that the plain path does not take before any
   try (its list is the compaction's, the loss window, the skin check, the
   programs' own shaders, no CPU list), counted under reason */
void rd__plain_draw_refuse(int reason);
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
