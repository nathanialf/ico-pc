/* rd_why_fake.h: the "why" steps' planted faults and the upload note they
 * read (docs/port/ANDROID_DIAGNOSTICS.md, "Why: the pass, the draw and its
 * inputs"; port/render/rd_bench_why.h runs the steps).
 *
 * The planted faults (the tests' ICO_RD_WHY_FAKE, read once; nothing set:
 * every call below is one load and a return).  Each acts on the target
 * mesh: a static VU mesh drawn once, on the picture, that the draws after
 * it cover least (rd_bench.c whyFakeTarget names it at every
 * rd_bench_apply), whose range is uploaded at every replay while a
 * fault is planted, so the two runs a step compares upload it alike; the
 * fault is on in one of them alone (the bench's RD_BENCH_S_WHY_FAKE,
 * rd__why_fake_on):
 *   upload   its vertex positions in the upload ring four times as far from
 *            the model's origin (a corrupted upload range: the mesh drawn
 *            larger);
 *   state    its first draw of a replay is made with its blend subtractive
 *            (one draw's pipeline state changed: rd_replay_vu.c vuDraw);
 *   overlap  as upload, but only when the picture before is unfinished:
 *            planted, not timed (the driver may finish every picture before
 *            the next records): every replay after the first since the
 *            last rd__why_fake_drained counts as posted behind an
 *            unfinished picture (a difference only when two pictures are
 *            submitted back to back).
 *
 * The upload note (every build, while the replay's pass window is set,
 * g_rdWin.first: the loss bisect's and the why steps' replays alone): each
 * mesh range uploaded in the replay, its frame slot's ring offset and size,
 * so the inputs step can hash the bytes the arena's copy read. */
#ifndef RD_WHY_FAKE_H
#define RD_WHY_FAKE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rhi.h"

struct RdMeshRec;
struct RdPipeKeyInt;

enum { RD_WHY_FAKE_NONE = 0, RD_WHY_FAKE_UPLOAD, RD_WHY_FAKE_STATE, RD_WHY_FAKE_OVERLAP };

/* the planted fault (ICO_RD_WHY_FAKE) and its words ("upload", ...) */
int rd__why_fake_mode(void);
const char *rd__why_fake_words(int mode);
/* on in the run the fault is planted in (the bench's switch), off again */
void rd__why_fake_on(int on);
/* the target mesh (its id, RdMeshRec), named once in the log when it
   changes */
void rd__why_fake_target(uint32_t meshId);
/* rd_upload.c rd__upload_meshes: m uploaded again in every replay while a
   fault is planted; its stream's bytes in the ring (n of them) corrupted
   while it is on */
bool rd__why_fake_reupload(const struct RdMeshRec *m);
void rd__why_fake_corrupt(const struct RdMeshRec *m, uint8_t *bytes, uint64_t n);
/* rd_replay_vu.c vuDraw: the draw's pass key k changed for the state fault
   (true: its pipeline is to be looked up again) */
bool rd__why_fake_key(struct RdPipeKeyInt *k, RhiBuffer streamBuf, uint64_t streamOff);

/* the overlap fault's drain mark: called where the bench waits for the GPU
   to go idle before a replay (rd_bench_why.c probe, rd_bench_live.c idle) */
void rd__why_fake_drained(void);

/* the upload note: rd__upload_meshes notes each range (while the window is
   set); rd__why_upload_of finds a mesh's in the replay just made (false:
   not uploaded in it) */
void rd__why_note_upload(uint32_t meshId, uint32_t slot, uint64_t off, uint64_t size);
bool rd__why_upload_of(uint32_t meshId, uint32_t *slot, uint64_t *off, uint64_t *size);

#endif /* RD_WHY_FAKE_H */
