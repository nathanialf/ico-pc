/* rd_overlap.h: the gap in numbers, one of the 10 s block's lines
 * (docs/port/RENDER_PERF.md, "The gap in numbers"): how often a picture is
 * recorded and handed to the GPU while the picture before it is still
 * unfinished there, how often an upload writes a buffer an earlier,
 * unfinished picture can still read, and how long before that picture's end
 * such a write was submitted.
 *
 * Why not the GPU's stamps: every stamp is written at the bottom of the
 * pipe, so a picture's first stamp waits for every earlier command and the
 * "GPU between replays" line's "0 begun before the one before ended" is 0
 * by construction (RENDER_PERF.md; Vulkan's vkCmdWriteTimestamp).  This
 * line uses the CPU's monotonic clock (rd__now_ms: CLOCK_MONOTONIC, the
 * performance counter on Windows) on both sides:
 *
 *   a submission  the time of the picture's first submit call (the submit
 *                 thread's hand-over, rd_submit_thread.c gpuHandOver, or
 *                 rd_submit.c where the render thread submits itself);
 *   an end        the time the CPU saw the picture's last submission done:
 *                 the frame slot's wait (rhi_wait_frame) that blocked until
 *                 it (RD_OV_END_WAIT: the end plus the wait's wake-up), or
 *                 the first read of the submission counter
 *                 (rhi_submitted_finished, no wait) that found it done
 *                 (RD_OV_END_READ: at most the time since the read before
 *                 late, a bound).
 *
 * The rule (pure, rd_overlap_test):
 *   - each picture is followed from its hand-over (rd_overlap_hand) to the
 *     end of the pictures it can overlap; the counter is read (the caller's
 *     RdOverlapReadFn: 1 done, 0 running, -1 not known) at every hand-over
 *     and after every frame slot's wait (rd_overlap_observe), oldest first,
 *     until the first one still running (one queue: the later ones run too);
 *   - "recorded while the picture before was unfinished": at the record's
 *     start (rd_overlap_note_record) the picture before not yet handed over
 *     (queued) or read running;
 *   - "submitted while it was unfinished": the hand-over's read found the
 *     picture before running;
 *   - the writes: a mesh range the arena already held written again (the
 *     arena is one buffer every picture's VU draws read), a texture written
 *     in place (an image earlier pictures sample), the VU record (one buffer
 *     a frame slot): a picture's writes of a kind are "over an unfinished
 *     reader" when, at its hand-over, the newest earlier picture that reads
 *     that buffer (the arena: one with VU draws; a texture: any; the record:
 *     one of the same frame slot that wrote its record) was read running;
 *     the time from the write's submission (the picture's first submit) to
 *     that reader's end is one sample;
 *   - the shortest and the median of the samples, and how many of them have
 *     an end seen by a blocked wait.
 *
 * The line (one a 10 s block, the window's: window_perf_rank.c):
 *   the gap in numbers (600 pictures; the CPU's monotonic clock: each
 *   picture's first submit call against the end of the picture before as
 *   the CPU saw it, by the frame slot's wait that blocked until it in 590,
 *   by the first counter read that found it done in 8 (a bound: at most that
 *   read late), not seen in 2): recorded while the picture before was
 *   unfinished 598 (of them 10 not yet handed to the GPU), submitted while
 *   it was unfinished 560; written while an earlier picture that reads the
 *   same buffer was unfinished: mesh ranges again 12 of 30 pictures (480 of
 *   1200 KB), textures in place 3 of 4 (64 of 96 KB), the VU record 0 of 600;
 *   from such a write's submission to that picture's end: shortest 0.42 ms,
 *   median 3.10 ms (15 writes, 14 of them against an end seen by a blocked
 *   wait); mesh ranges written again in place while an earlier picture that
 *   may read them through the vertex stage was unfinished 0 of 0 pictures
 *   (0 of 0 KB)
 * (the mesh writes go to a fresh range of the same buffer since
 * rd_arena_guard.h, so "mesh ranges again" counts writes into that buffer
 * while an earlier picture reads it, and the last part the writes into a
 * range such a picture may read: 0 of 0 but under the tests'
 * ICO_RD_ARENA_IN_PLACE=1)
 * and, where the backend cannot read a submission's end without a wait
 * (the fence ring, OpenGL, Direct3D: rhi_submitted_finished -1), "the gap in
 * numbers: not known (N pictures; the backend cannot read a submission's
 * end without waiting for it)". */
#ifndef RD_OVERLAP_H
#define RD_OVERLAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* the pictures followed at once (a hand-over's earlier pictures: at most
   two frame slots' and the queue's) */
#define RD_OV_OPEN 8
/* the samples a block keeps for its median (more are counted, the shortest
   still taken) */
#define RD_OV_GAPS 512
/* a frame slot's wait of this long or more blocked (a wait that finds its
   number done returns in microseconds) */
#define RD_OV_BLOCKED_MS 0.2

/* how a picture's end was seen */
enum { RD_OV_END_NONE = 0, RD_OV_END_WAIT, RD_OV_END_READ };

/* the picture before at a record's start or a hand-over */
enum {
    RD_OV_BEFORE_NONE = 0, /* no picture before (the first) */
    RD_OV_BEFORE_DONE,
    RD_OV_BEFORE_RUNNING, /* handed over, its end not read */
    RD_OV_BEFORE_QUEUED,  /* recorded, not yet handed over */
    RD_OV_BEFORE_UNKNOWN  /* the read could not answer */
};

/* the writes' kinds */
enum { RD_OV_MESH = 0, RD_OV_TEX, RD_OV_REC, RD_OV_KINDS };

/* what a picture's record noted (the render thread, rd_overlap_live.c),
   carried with it to its hand-over (RdSubmitJob.ov) */
typedef struct RdOverlapNote {
    double recordMs;              /* its record's start, 0 not noted */
    uint32_t replay;              /* its replay (RdPerfRecord.replay) */
    uint8_t beforeAtRecord;       /* RD_OV_BEFORE_* */
    uint8_t slot;                 /* its frame slot */
    uint8_t arenaReads;           /* it has VU draws (reads the mesh arena) */
    uint8_t record;               /* the VU pre-pass wrote its frame slot's record */
    uint32_t writes[RD_OV_KINDS]; /* the writes of each kind (RD_OV_REC: 0 or 1) */
    uint64_t bytes[RD_OV_KINDS];
    /* of the mesh writes, those in place over a range a replay not yet past
       its frame slot's fence drew from (rd_arena_guard.h: 0 but under the
       tests' ICO_RD_ARENA_IN_PLACE=1) */
    uint32_t inPlace;
    uint64_t inPlaceBytes;
} RdOverlapNote;

typedef struct RdOverlapPic {
    RdOverlapNote n;
    uint64_t seq;    /* 1, 2, ...: its hand-over's number (0: an empty place) */
    uint64_t value;  /* its last submission's number (0: not yet kept, or none) */
    bool unnumbered; /* kept with 0: the backend numbers no submission (OpenGL, Direct3D) */
    double submitMs;
    double endMs; /* as seen, 0 not yet */
    uint8_t endHow;
    uint8_t beforeAtSubmit;
    int8_t state;                 /* at the last read: 1 done, 0 running, -1 not known */
    uint64_t reader[RD_OV_KINDS]; /* the reader of each kind's writes (a seq), 0 none */
    bool done;                    /* counted into the block */
} RdOverlapPic;

typedef struct RdOverlapBlock {
    unsigned pictures;
    unsigned recRunning, recQueued, recUnknown;    /* the picture before at the record's start */
    unsigned subRunning, subUnknown;               /* ... at the hand-over */
    unsigned pics[RD_OV_KINDS], over[RD_OV_KINDS]; /* pictures with writes of a kind; of them
                                                      over an unfinished reader */
    uint64_t bytes[RD_OV_KINDS], overBytes[RD_OV_KINDS];
    /* pictures with mesh writes in place over a range a picture not yet past
       its fence drew; of them with that reader unfinished (the mesh kind's
       reader running at the hand-over) */
    unsigned inPlacePics, inPlaceOver;
    uint64_t inPlaceBytes, inPlaceOverBytes;
    unsigned endsWait, endsRead, endsUnseen; /* the pictures before's ends */
    float gap[RD_OV_GAPS];
    uint8_t gapHow[RD_OV_GAPS];
    unsigned gapN, gapAll, gapWait; /* kept, in all, of all against a blocked wait's end */
    double gapMinMs;
} RdOverlapBlock;

typedef struct RdOverlap {
    RdOverlapPic pic[RD_OV_OPEN]; /* by seq % RD_OV_OPEN */
    uint64_t seq;                 /* the newest hand-over's */
    RdOverlapBlock b;
} RdOverlap;

/* a submission number's end: 1 done, 0 running, -1 not known */
typedef int (*RdOverlapReadFn)(uint64_t value, void *user);

void rd_overlap_reset(RdOverlap *o);
/* the block's counts emptied (the pictures followed kept) */
void rd_overlap_block_reset(RdOverlap *o);
/* the counter read at nowMs (blocked: right after a frame slot's wait of
   RD_OV_BLOCKED_MS or more; that wait's number is the newest one it finds
   done), oldest first until one still runs */
void rd_overlap_observe(RdOverlap *o, double nowMs, bool blocked, RdOverlapReadFn read, void *user);
/* the picture before's state now (the newest picture handed over, or
   RD_OV_BEFORE_QUEUED when queued is true: one recorded and not yet handed
   over), read as rd_overlap_observe reads */
uint8_t rd_overlap_before(RdOverlap *o, double nowMs, bool queued, RdOverlapReadFn read,
                          void *user);
/* a picture handed over at nowMs, just before its first submit (the
   counter read first, rd_overlap_observe) */
void rd_overlap_hand(RdOverlap *o, const RdOverlapNote *n, double nowMs, RdOverlapReadFn read,
                     void *user);
/* its submits made: their last number */
void rd_overlap_kept(RdOverlap *o, uint64_t value);
/* the newest picture handed over's figures: whether the one before was
   running at its hand-over, and its writes' samples so far (the live
   picture check's "what was in flight"): 0 none */
const RdOverlapPic *rd_overlap_newest(const RdOverlap *o);

/* the line (rd_overlap.h's head comment) without an end of line, into out;
   the length written, as snprintf; 0 when the block has no picture */
int rd_overlap_text(const RdOverlapBlock *b, char *out, size_t size);
/* the shortest and the median sample of b, ms (false: none) */
bool rd_overlap_gap_stats(const RdOverlapBlock *b, double *minMs, double *medianMs);

/* ------------------------------------------------ the renderer's own
 * (rd_overlap_live.c, in ico_render: every build, every backend; the reads
 * are rhi_submitted_finished's, no wait, the hand-over count's own kind of
 * read, rd_submit_thread.c gpuOnCount).  One RdOverlap under a lock: the
 * render thread notes a record and its frame slot's waits, the submit
 * thread (or the render thread, submitting itself) the hand-overs, the
 * window's thread takes the block. */
/* the render thread, a replay's record begins (rd_replay.c rd__wait_frame,
   after the frame slot's wait): the picture before read */
void rd__overlap_recording(void);
/* the render thread: the picture before as the replay being recorded found
   it at its start (RD_OV_BEFORE_*; rd_why_fake.c's overlap fault) */
uint8_t rd__overlap_before_now(void);
/* a frame slot's wait (rhi_wait_frame) begun at t0Ms has returned
   (rd_replay.c rd__wait_frame, rd_thread.c slotAhead) */
void rd__overlap_waited(double t0Ms);
/* the replay being recorded writes an upload of kind (RD_OV_MESH: a mesh
   the arena held, written again: into a fresh range, rd_arena_guard.h;
   RD_OV_TEX: a texture in place) */
void rd__overlap_write(int kind, uint64_t bytes);
/* of its mesh writes, one in place over a range a replay not yet past its
   frame slot's fence drew (rd_arena_guard.c; the tests' in-place word) */
void rd__overlap_in_place(uint64_t bytes);
/* the replay's record ends (its job made: rd_submit_thread.c
   rd__submit_defer, or rd_submit.c submitting itself): its note, the VU
   draws and the record from g_rdPerf */
void rd__overlap_take(RdOverlapNote *out);
/* the job's hand-over to the GPU, just before its first submit; its
   submits made (their last number, rhi_last_submitted) */
void rd__overlap_hand(const RdOverlapNote *n);
void rd__overlap_kept(uint64_t value);
/* everything followed forgotten (tests: a run of their own) */
void rd__overlap_reset(void);
/* the window's thread: the block's line (rd_overlap_text) into out and the
   block emptied; 0 when it had no picture */
int rd_overlap_block_take(char *out, size_t size);

/* replay's figures while it is followed (the live picture check, at its
   picture's collect): whether the picture before was running at its
   record's start and at its hand-over, its writes and those over an
   unfinished reader (bytes), the gap to that reader's end where seen (ms,
   < 0 not seen); false: not followed any more */
typedef struct RdOverlapNow {
    uint8_t beforeAtRecord, beforeAtSubmit;
    uint32_t writes[RD_OV_KINDS], over[RD_OV_KINDS];
    uint64_t bytes[RD_OV_KINDS];
    double gapMs[RD_OV_KINDS];
    uint32_t inPlace, inPlaceOver; /* its mesh writes in place, of them over a running reader */
} RdOverlapNow;

bool rd_overlap_now(uint32_t replay, RdOverlapNow *out);
/* the words of an RD_OV_BEFORE_* state ("running", "queued", ...) */
const char *rd_overlap_before_words(uint8_t before);

#endif /* RD_OVERLAP_H */
