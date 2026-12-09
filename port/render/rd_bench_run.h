/*
 * port/render/rd_bench_run.h
 *
 * The rc-only bench's loop over one kept frame (rd_bench.h has the frame
 * and its variants, port/platform/bench_plan.h the schedule, the
 * statistics and the lines): the variants made once each untimed (their
 * pipelines, uploads and targets made before any timed replay), K chosen
 * from the baseline's picture time, then the schedule's blocks, each
 * variant set at the block's start with the threads idle, W warm-up and K
 * timed replays posted one a present as play posts them.  Each replay's
 * record (rd_perf_pop, in replay order, GPU times two replays later) gives
 * its sample: the picture time as the start of its replay less the start of
 * the replay before (both of the block), the GPU span, the render thread's
 * wait for the GPU, the passes, draws and triangles executed and the cuts
 * that fired.  Three baseline replays at the end bring the last records in;
 * every switch is restored and the frame's commands made whole again.
 *
 * With the candidates (RdBenchRunCfg.set RD_BENCH_SET_CANDIDATES, the
 * phone's bench) the timed blocks are followed by the picture check
 * (bench_pic.h): rounds of one warm-up and one read replay of the baseline
 * and of every exact candidate, each read picture's hash against the
 * baseline's first, each difference boxed and counted, the first of each
 * variant handed to RdBenchRunCb.picture with both pictures.  Never inside a
 * timed block.
 *
 * Not in ico_render: compiled into rd_replay_tool (its --bench) and, with
 * ICO_RC_TOOLS on Android alone, into the program (window_bench.c).
 */
#ifndef ICO_RD_BENCH_RUN_H
#define ICO_RD_BENCH_RUN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../platform/bench_pic.h"
#include "../platform/bench_plan.h"

struct RdBenchFrame;
struct RdFrame;

/* the bench's sets of variants (rd_bench.h rd_bench_variants_of): the parts
   (rd_replay_tool --bench) and the release's candidates (the phone's) */
enum { RD_BENCH_SET_PARTS = 0, RD_BENCH_SET_CANDIDATES = 1 };
#if ICO_DIAG179
/* issue 179's test build (port/platform/window_diag179.c): the baseline and
   one switch alone (rd_bench_one_set names it), with the picture check and
   the why as the candidates have them */
enum { RD_BENCH_SET_ONE = 2 };

/* the switch RD_BENCH_SET_ONE runs beside the baseline: a step's switch
   (diag179_plan.h ICO_D179_SW_*; NONE the baseline alone, its picture
   against itself), exact or priced, its name in the lines; 0, or -1 for a
   switch this build has not (the set then holds the baseline alone) */
int rd_bench_one_set(int d179sw, int exact, const char *name);
/* the step's switch set (RD_BENCH_S_*; NONE the baseline's own step) */
int rd_bench_one_switch(void);
/* the index compaction's sub-steps (port/render/rd_vu_compact.c): the filter
   on the planned draws the step's replays compact (NULL every draw), set
   before the step; the most draws a replay compacted since (and the meshes
   of that replay's first 8 into names, their count in *n); the compaction's
   state in this start: 0 runs, 1 turned itself off (its health check: a
   picture whose stamps came back unwritten), 2 not in this start */
struct IcoD179CmpFilter;
void rd_bench_cmp_filter(const struct IcoD179CmpFilter *f);
uint32_t rd_bench_cmp_most(char names[][24], int max, int *n);
int rd_bench_cmp_state(void);
/* the host test's count: the planned draws of the last whole replay under
   the gate (first index value, list 0, place in the list buffer; at most
   max), how many it compacted and the place that replay was halved at
   (the early and late draws); the count.  The gate open now (1) */
uint32_t rd_bench_cmp_last(uint32_t *fv, uint8_t *l0, uint32_t *place, uint32_t max,
                           uint32_t *takes, uint32_t *half);
int rd_bench_cmp_gate(void);
/* the live phase (port/render/rd_submit_thread.c): one picture on the GPU at
   a time on (1, where the start could have it: its fence read works), off
   (0: the release's own order with it off, the next picture submitted
   ahead where the start held that order off for one at a time alone, as
   the release decides it from its verdict), the start's own again (-1),
   the render and submit threads drained first; the order in force (1 one
   at a time, 0 not), -1 no submit thread */
int rd_bench_live_one(int mode);
/* the ahead order's state now, in words ("submitted ahead: in force",
   "held off: <why>", "not wanted on this device"): each live line's */
void rd_bench_live_ahead_words(char *out, size_t cap);
/* 1 when the ahead order may run now (not held off by anything but its
   verdict), 0 not, -1 no submit thread (the tests' proof) */
int rd_bench_live_ahead_open(void);
/* the GPU's end first's verdict, which decides the ahead order: 1 decided,
   0 not yet, -1 not wanted here (or no submit thread); *submitted (when not
   NULL) the jobs submitted in the ahead order ever (a count to take apart) */
int rd_bench_live_ahead_verdict(uint64_t *submitted);

/* a frame's numbers as the test build keeps them (step and frame its
   places in the run, frame < 0 not kept) and the breadcrumbs' words after a
   loss ("the graphics chip began pass #N (<its pass ring entry>) and
   finished pass #M (...) last"), shared by the window and the host test */
/* Whether a step's switch took effect (the window and the host test): the
   switch's own state read before every replay the bench posts, from
   rd_bench_d179_watch (before the run) to rd_bench_d179_watched (after it):
   the replays seen, those with the switch in force, and for the in-play
   judge's subjects the replays the forced subject changed something in */
typedef struct RdBenchD179Watch {
    int polls, inForce;
    uint32_t used;
    int observable; /* 0: a switch with no state to read (its effect not observed) */
} RdBenchD179Watch;

void rd_bench_d179_watch(int d179sw);
void rd_bench_d179_watched(RdBenchD179Watch *out);
/* 1 when it took effect: in force at some replay, a judge's subject that
   changed something, a compaction that compacted (takes > 0); 0 when not;
   -1 when the switch has no state to read */
int rd_bench_d179_took(int d179sw, const RdBenchD179Watch *w, uint32_t takes);
/* A judge's subject its own start-up test refused (not triable in this
   start: the twins, the camera rule's clipper check, the zero-area cull,
   the fast pixel build, the one-pass blend): 1, its verdict (the
   subject's own run line, as rd_replay_tool --stats prints it) into out;
   0 for any other switch or a subject that may be tried */
int rd_bench_d179_refused(int d179sw, char *out, size_t cap);
/* the why steps' ceiling for the next runs (ms; <= 0: RD_WHY_CEIL_MS), and
   the time they took since the last call (ms), the reserve's spent part */
/* the twins' passes since the last call (the step's start: a call to
   begin, its words dropped), for the subjects of the twins (ab_nodiscard,
   ab_nd_camera): 1 when none drew through them and some were refused, the
   words "not run on this frame: N passes refused for <reason> (<each
   reason's count>)"; 0 the passes through them in the words; -1 another
   switch (nothing written) */
int rd_bench_d179_subject_frame(int d179sw, char *out, size_t cap);
void rd_bench_d179_why_cap(double ms);
#if ICO_DIAG179_DRYLOSS
/* the dry run (the owner's build alone): the backend's loss fake fires at
   the bench's atPoll-th replay of the next run (0: none) */
void rd_bench_d179_dry_fake(int atPoll);
#endif
double rd_bench_d179_why_spent(void);
/* the subject's run line now (its draws through it, its refusals), "" for
   a switch that is no judge's subject: the step's evidence */
int rd_bench_d179_subject_text(int d179sw, char *out, size_t cap);
/* a switch that cannot apply on this device (its reason, "not applicable
   here: ...", into out): 1, else 0 */
int rd_bench_d179_not_here(int d179sw, char *out, size_t cap);
struct IcoD179Res;
struct RdBenchFrameSum;
/* the last frame's warm-up after its gap: its time (ms) and whether the
   baseline's picture time held within 5 % over three replays in it */
void rd_bench_d179_warm(double *ms, int *stable);
void rd_bench_d179_res(const struct RdBenchFrameSum *fs, int step, int frame,
                       struct IcoD179Res *out);
void rd_bench_d179_crumbs(char *out, size_t cap);
#endif

/* the frame's number in the bench's replays (the renderer's lines and the
   records): this plus the kept frame's own, so no record of the game's own
   replays is taken for one */
#define RD_BENCH_NUMBER_BASE 0x40000000u

enum {
    RD_BENCH_DONE,
    RD_BENCH_SKIPPED, /* the player tapped */
    RD_BENCH_LEFT,    /* the app is leaving the screen (background, quit) */
    RD_BENCH_LOST,    /* the device was lost or a replay could not be posted */
    RD_BENCH_CAPPED,  /* the whole bench's time cap */
    RD_BENCH_FAILED   /* nothing to run (no variant, no memory) */
};

/* a difference the picture check found first for a variant on a frame */
typedef struct RdBenchPicSave {
    int frame, frames, kind;
    uint32_t number;  /* the kept frame's number */
    int key;          /* the variant's switch (RD_BENCH_S_*; the baseline 0): one save each */
    const char *name; /* the variant's line name */
    int repeat;       /* the 1-based repeat it was seen at */
    const uint8_t *ref, *pic; /* the baseline's first picture and this one, w x h RGBA8 */
    uint32_t w, h;
    IcoBenchPicDiff diff;
    uint64_t refHash, picHash;
    const void *frameBytes; /* the kept frame's dump bytes (NULL: the tool's own dump) */
    size_t frameLen;
} RdBenchPicSave;

#if ICO_DIAG179
/* one frame's run as numbers (RdBenchRunCb.summary): every variant's
   result and picture tally, the reference picture's hash */
typedef struct RdBenchFrameSum {
    int frame, frames, kind;
    uint32_t number;
    int nVariants;
    const IcoBenchVariantInfo *info; /* nVariants each */
    const IcoBenchResult *res;
    const IcoBenchPicTally *tally;
    int picRan; /* the reference picture read */
    uint64_t refHash;
    uint32_t w, h;
    int stopped;
} RdBenchFrameSum;
#endif

typedef struct RdBenchRunCb {
    /* between replays: 0 go on, RD_BENCH_SKIPPED or RD_BENCH_LEFT to stop */
    int (*poll)(void *user);
    /* the on-screen words (at each block's start, the threads idle) */
    void (*status)(void *user, const char *text);
    /* a "bench: " line, and a CSV row */
    void (*line)(void *user, const char *text);
    void (*csv)(void *user, const char *text);
    void *user;
    /* the picture check's first difference of a variant (NULL: not saved) */
    void (*picture)(void *user, const RdBenchPicSave *s);
    /* the frame's baseline picture (DISPLAY, tightly packed RGBA8), read
       once a frame after its first untimed replay, before any other
       variant's (NULL: not read): the window shows it in place of every
       replay's picture while the bench runs, so a person never sees a
       candidate's picture (a priced row changes it by design) */
    void (*held)(void *user, const uint8_t *rgba, uint32_t w, uint32_t h);
} RdBenchRunCb;
#if ICO_DIAG179
/* a frame's numbers at the end of each rd_bench_run_frame (issue 179's
   test build; NULL: none), until set again */
void rd_bench_run_summary_set(void (*fn)(void *user, const RdBenchFrameSum *s), void *user);
#endif

typedef struct RdBenchRunCfg {
    int w, k, rounds, every;
    double frameBudgetMs; /* K cut to keep one frame's blocks inside it */
    double capMs;         /* the whole bench's cap, from startMs (rd__now_ms) */
    double startMs;
    const char *presentMode;
    bool csvHeader;     /* the CSV's header row first */
    int set;            /* RD_BENCH_SET_PARTS or RD_BENCH_SET_CANDIDATES (rd_bench.h) */
    int picRounds;      /* the picture check's rounds at most (0: no check; the candidates only) */
    double picBudgetMs; /* the check's time a frame, from which the rounds are cut */
#if ICO_DIAG179
    int d179PicOnly; /* issue 179's test build: the picture check alone (no timed blocks) */
#endif
    /* the paired schedule (bench_plan.h ico_bench_schedule_pairs): its
       alternations a row (w the replays passed over after each switch, k the
       timed ones a half); 0 the rounds' schedule (rounds, every) */
    int pairs;
    /* the rows the host chose (../platform/bench_rows.h; NULL every row): every
       kept frame runs the baseline and those alone */
    const struct IcoBenchRows *rows;
    /* the calibration pass at every replay's walk end (rd_gpuclock.h): the
       window's bench on (ICO_RD_BENCH_CAL=0 off), rd_bench_tool's off
       (ICO_RD_BENCH_CAL=1 on) */
    int cal;
} RdBenchRunCfg;

typedef struct RdBenchRunOut {
    int variants, ran;             /* planned, with a kept timed replay */
    int picCompared, picDiffering; /* the picture check's pictures, over the frames */
    int stopped;                   /* RD_BENCH_* */
    double ms;
    int begun; /* rd_bench_run_kept: the kept frames begun (run, cut by the stop, or passed
                  over unloaded); those after it were not reached */
    /* rd_bench_run_kept at the cap: the frames not begun, held for the next
       pause, and their variants (the baseline included), counted by loading
       each once more after the cap (waitMs; a frame that does not load
       counts none) */
    int waitFrames, waitVariants;
    double waitMs;
} RdBenchRunOut;

/* one frame (frame of frames, its bench_plan.h kind): returns out->stopped */
int rd_bench_run_frame(struct RdBenchFrame *b, int frame, int frames, int kind,
                       const RdBenchRunCfg *cfg, const RdBenchRunCb *cb, RdBenchRunOut *out);

/* The window's run (window_bench.c, which sees no renderer internals): each
   kept frame's dump bytes loaded (written to tmpPath, read back, removed),
   run, and freed again, in order, until one stops the bench; frames whose
   load fails are said so and passed over.  out sums the frames (variants,
   ran) and holds the first stop; the frames run in *framesRun. */
typedef struct RdBenchKept {
    const void *bytes;
    size_t len;
    int kind;
    uint32_t number;
} RdBenchKept;

int rd_bench_run_kept(const RdBenchKept *kept, int n, const char *tmpPath, const RdBenchRunCfg *cfg,
                      const RdBenchRunCb *cb, RdBenchRunOut *out, int *framesRun);
/* the bytes the live check holds while the bench runs (window_live.c, set
   before rd_bench_run_kept): the lamp frames' candidate "the live check's
   held bytes held once more" (rd_bench.h RD_BENCH_S_HELD_TWICE) is offered
   where they are not 0; with none set, the tests' ICO_RD_BENCH_HELD_MB (in
   MB, at most 256) */
void rd_bench_held_bytes(size_t bytes);
/* "done", "skipped by a tap", ... */
const char *rd_bench_stop_words(int stopped);

/* rd_replay_tool --bench K: the tool's loaded frame (no --interp) through
   the bench with W 1, K timed replays a block, 1 round, the lines on
   stdout; the presented picture of a baseline replay before it and after it
   compared byte for byte (when two baseline replays before it give the
   same bytes: a frame with a feedback effect differs replay to replay and
   is said so).  0 when every variant ran and the pictures are the same.
   picDir non-NULL (--bench-candidates DIR): the candidates with the picture
   check (ICO_BENCH_PIC_ROUNDS_LEAST rounds), each variant's first
   difference written as DIR/bench-f1-v<key>-ref.png and -pic.png with a
   line naming them and dump; a difference is not a failure (the tests read
   the lines) */
int rd_bench_tool(const struct RdFrame *f, int k, bool present, const char *picDir,
                  const char *dump);

#endif /* ICO_RD_BENCH_RUN_H */
