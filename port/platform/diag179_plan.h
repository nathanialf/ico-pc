/*
 * port/platform/diag179_plan.h
 *
 * Issue 179's test build (docs/port/ANDROID_DIAGNOSTICS_TEST_BUILD.md, "The test build
 * for one report"), its pure parts: the steps, the progress file, the
 * resume after a start that ended inside a step, the reopen cap, the time
 * bound and the sizing, the frames' picks, the journey's presses, and the
 * results.  No SDL, no renderer, no file: the window's side
 * (window_diag179.c, compiled with ICO_DIAG179 alone) feeds it and writes
 * what it gives; tested on every host (port/platform/test/diag179_plan_test.c).
 *
 * The sequence.  The steps run one at a time, in the table's order, in
 * start groups: a group is one process start with its own start-time
 * settings (environment words set before the renderer starts).  Before a
 * step the window writes the progress file with the step "running" and
 * what is in flight (ico_d179_begin); after it the step's outcome
 * (ico_d179_end).  A start that finds a step still "running" (the device
 * was lost, the GPU hung, the app was killed) marks it lost with what was
 * in flight and never runs it again (ico_d179_resume); one the app left
 * for the background is run again (at most twice).  When a group is done
 * and the next needs other start-time settings the player is asked to open
 * the app again, at most ICO_D179_RESTARTS times in all; past the cap
 * every step left is skipped and the end screen shows.
 */
#ifndef ICO_PLATFORM_DIAG179_PLAN_H
#define ICO_PLATFORM_DIAG179_PLAN_H

#include <stddef.h>
#include <stdint.h>

/* the starts by hand at most after the first (the player opening the app
   again: a process the system ended outright, a restart that did not come) */
#define ICO_D179_RESTARTS 8
/* the starts the app makes itself at most (a part's end, a loss the process
   survived): they cost the player nothing, so they have their own bound,
   sized for a phone that loses the device at every risky step and survives
   it (docs/port/ANDROID_DIAGNOSTICS_TEST_BUILD.md, "The starts"): the part ends 4, the
   losses G1 2 (scopes_narrow and its run with the breadcrumbs), G2 5 (each
   judge's subject), G2b 1, G4 2 (its start and its run with them), G3 17
   (base_self4 1; c_aligned and c_unaligned 2 each with their runs with
   them; six halves, 2 each: the bisection's deepest path, c_none and
   c_one clean); 31, and one more for a start the app asked that came by
   hand.  A part's own start lost closes its risky steps (fewer).  The
   bound test runs that path (diag179_plan_test testRunBound) */
#define ICO_D179_SELF_RESTARTS 32
/* the measuring's bound (the bench steps and the live phase; the journeys,
   the graphics preparation and the reopens are not in it) */
#define ICO_D179_BOUND_MS (15.0 * 60.0 * 1000.0)
/* a step's frames at most (one from each of the reporter's stages) */
#define ICO_D179_FRAMES 9
#define ICO_D179_STEPS_MAX 72
#define ICO_D179_NOTE 480
#define ICO_D179_RES_MAX 720
#define ICO_D179_LIVE_MAX 12 /* the live phase's results kept */
/* a bench step's frame: the budget's least and most (ms) */
#define ICO_D179_FRAME_LEAST_MS 1500.0
#define ICO_D179_FRAME_MOST_MS 6000.0
/* the journey's and the start's time, for the estimate (not in the bound) */
#define ICO_D179_JOURNEY_MS (3.0 * 60.0 * 1000.0)
#define ICO_D179_PREPARE_MS (4.0 * 60.0 * 1000.0)
/* The why's reserve inside the bound: a step whose picture differs runs
   the why's steps (rd_bench_why.h, up to RD_WHY_CEIL_MS, 120 s, a
   difference); their time comes from this reserve, counted in the first
   screen's estimate and kept out of the steps' frame budgets, so a
   difference never takes the run past what the screen said.  A why past
   the reserve's end is cut, and its line says so */
#define ICO_D179_WHY_RESERVE_MS (120.0 * 1000.0)
/* the picture check's differences saved a run at most (window_bench.c) */
#define ICO_D179_PIC_SAVES 8

/* the start groups (each a process start), in the run's order (the
   table's): stage 1 is G1 and G2L; stage 2 begins once its results were
   shared, or the player chose to go on without (ico_d179_gate) */
enum {
    ICO_D179_G1 = 0, /* stage 1: the safe base B0, v0.11.16's second start (every attempt
                        off): the costs, the picture checks, the live pacing */
    ICO_D179_G2L,    /* stage 1: the pre-pass by the compute record, every speed-up off,
                        no start-up test (v0.11.7's form on this phone): its baseline and
                        the live phase */
    ICO_D179_GDRY,   /* the owner's dry-run build alone: the loss recovery (none elsewhere) */
    ICO_D179_G4,     /* the start of the release that lost the device: the twins' start-up
                        test with the compaction on (the one start that lost the device in
                        v0.11.16) */
    ICO_D179_G3,     /* the index compaction (its own start-up test, the bisection) */
    ICO_D179_G1R,    /* the safe base again for its one risky step (narrower waits) */
    ICO_D179_G2,     /* the pre-pass by the compute record (v0.11.7 to v0.11.15) */
    ICO_D179_G2B,    /* the start-time forms (flat outputs every corner, one-pass full) */
    ICO_D179_GROUPS
};

/* a step's kind */
enum {
    ICO_D179_K_JOURNEY = 0, /* the opening played by itself, frames kept */
    ICO_D179_K_START,       /* the group's start-up self-tests (risky) */
    ICO_D179_K_BENCH,       /* a switch against the group's base on the kept frames */
    ICO_D179_K_LIVE,        /* a pacing configuration held in the first room */
    ICO_D179_K_CMP          /* a compaction sub-step (the bisection) */
};

/* the bench steps' switches (the window maps each onto the renderer's
   RD_BENCH_S_*; NONE: the baseline against itself) */
enum {
    ICO_D179_SW_NONE = 0,
    ICO_D179_SW_PASSES,        /* the per-pass stamps the other way */
    ICO_D179_SW_OCCLUSION,     /* the occlusion test the other way */
    ICO_D179_SW_DATE_ONE,      /* DATE's shared set-up the other way */
    ICO_D179_SW_DATE_SETUP,    /* DATE's stencil set-ups not drawn (priced) */
    ICO_D179_SW_VOLUME_FS,     /* the volumes' stencil-only entry the other way */
    ICO_D179_SW_OWN_PASS,      /* the volumes in their own pass */
    ICO_D179_SW_SHADOW_BOX,    /* the shadow box off: every composite drawn */
    ICO_D179_SW_PASTE_SPEC,    /* the glow's paste entry the other way */
    ICO_D179_SW_LAMPS_1X,      /* the lamps at 1 sample (priced) */
    ICO_D179_SW_LAMPS_FULL,    /* the lamps' target at full size (priced) */
    ICO_D179_SW_CLEAR_DUE,     /* the AURA_WORK clear cut */
    ICO_D179_SW_CRACK_OFF,     /* the crack fill off (priced) */
    ICO_D179_SW_SCENE_PRESENT, /* the present from SCENE (priced) */
    ICO_D179_SW_CUT_CARRY,     /* the clear carry the other way */
    ICO_D179_SW_CUT_SKIP,      /* the clear skip the other way */
    ICO_D179_SW_CUT_LAST,      /* the last store the other way */
    ICO_D179_SW_SCOPES_NARROW, /* the barrier scopes narrow (v0.11.3's loss) */
    ICO_D179_SW_AB_ZERO,       /* the zero-area cull's on arm */
    ICO_D179_SW_AB_NODISCARD,  /* the discard-free twins' on arm */
    ICO_D179_SW_AB_ND_CAMERA,  /* the twins' camera rule class's on arm */
    ICO_D179_SW_AB_FASTPS,     /* the fast pixel build's on arm */
    ICO_D179_SW_AB_ONEPASS,    /* the one-pass blend's on arm (the group's form) */
    ICO_D179_SW_COMPACT,       /* the index compaction under a K_CMP step's filter */
    ICO_D179_SW_WHY_FAKE,      /* the host test's planted picture fault (ICO_RD_WHY_FAKE) */
    ICO_D179_SW_DRY_FAKE,      /* the dry run (ICO_DIAG179_DRYLOSS): the backend's loss fake
                                  mid-replay (rhi__test_lost_fake) */
    ICO_D179_SW_DRY_KILL,      /* the dry run: the process ends itself outright mid-step */
    ICO_D179_SW_COUNT
};

/* the index compaction's sub-steps' filters (K_CMP's sw): which compacted
   draws of a replay are compacted, the others reading their own lists */
enum {
    ICO_D179_CMP_ONE = 0,   /* the replay's first draw whose first value is a multiple of 4,
                               alone: the shape that passed on the phone */
    ICO_D179_CMP_ALIGNED,   /* every draw whose first value is a multiple of 4 */
    ICO_D179_CMP_UNALIGNED, /* every draw whose first value is not */
    ICO_D179_CMP_LIST0,     /* list 0's draws */
    ICO_D179_CMP_OTHER,     /* the other lists' draws */
    ICO_D179_CMP_LOW,       /* the draws placed in the first half of the replay's lists (the
                               replay before's total, IcoD179CmpState.half) */
    ICO_D179_CMP_HIGH,      /* the draws placed from there on */
    ICO_D179_CMP_ALL,       /* every draw (as the release that lost the device) */
    ICO_D179_CMP_NONE,      /* no draw: every call planned and its keep stage run, none
                               drawn from the compacted lists (the plan's work alone) */
    ICO_D179_CMP_KINDS
};

#define ICO_D179_CMP_HALVES 6 /* the halving's sub-steps at most */

/* a filter: its kind and the range of ordinals (among the replay's draws
   of that kind, 0-based) it compacts: [lo, hi) */
typedef struct IcoD179CmpFilter {
    uint8_t kind;
    uint32_t lo, hi;
} IcoD179CmpFilter;

/* a replay's count (reset at each replay's plan) */
typedef struct IcoD179CmpState {
    uint32_t ordinal; /* the draws of the filter's kind so far */
    uint32_t takes;   /* of them compacted */
    uint32_t half;    /* the place halving the replay's lists (half the replay before's
                         values; 0 not known: every draw early) */
} IcoD179CmpState;

/* 1 when the replay's next planned draw (its first index value, list 0 or
   not, its place in the plane) is compacted under f */
int ico_d179_cmp_take(const IcoD179CmpFilter *f, IcoD179CmpState *s, uint32_t firstValue, int list0,
                      uint32_t place);
/* the kind's words ("draws whose first value is not a multiple of 4") */
const char *ico_d179_cmp_words(int kind);

/* a step's state */
enum {
    ICO_D179_TODO = 0,
    ICO_D179_RUNNING, /* begun, its end not written: a start finding it so lost it */
    ICO_D179_DONE,
    ICO_D179_LOST,    /* the device lost, the GPU hung or the app ended inside it */
    ICO_D179_NA,      /* nothing to run here (its switch does not apply, its start was lost) */
    ICO_D179_SKIPPED, /* the player's skip, the reopen cap or the time bound */
    ICO_D179_PAUSED,  /* the app went to the background inside it: run again */
    ICO_D179_STATES
};

typedef struct IcoD179Step {
    const char *id;    /* "passes" (the progress file's and the result's key) */
    uint8_t group;     /* ICO_D179_G* */
    uint8_t kind;      /* ICO_D179_K_* */
    uint8_t sw;        /* K_BENCH: ICO_D179_SW_*; K_LIVE: its configuration; K_CMP: its filter */
    uint8_t exact;     /* K_BENCH: its picture must be the base's (the picture check) */
    uint8_t risky;     /* run after the group's safe steps; first without the breadcrumbs
                          (the true timing), again with them after a loss (ico_d179_end) */
    const char *words; /* plain words for the screen and the result */
} IcoD179Step;

/* the table (in order) and its length */
const IcoD179Step *ico_d179_steps(int *n);
/* the index of a step by id, -1 none */
int ico_d179_step_index(const char *id);
/* a state's word ("to do", "running", "done", "lost the device", ...) */
const char *ico_d179_state_word(int state);
/* a group's words ("the safe base: every attempt off", ...) */
const char *ico_d179_group_words(int group);

/* The attempt ledger's row (attempt_ledger.h ICO_ATT_*): the step that
   runs it here (its id), or NULL with why none does on this phone; rowAt
   (when not NULL) the row the table holds at that place (the order's
   check).  NULL with *why NULL: row out of range */
const char *ico_d179_cover(int row, int *rowAt, const char **why);

/* ------------------------------------------------------- the progress */

/* one frame kept (G1's journey), in the file by its stage */
typedef struct IcoD179Frame {
    int stage;                          /* the disc's stage (the European disc's number in words) */
    int kind;                           /* bench_plan.h's kind, or ICO_D179_KIND_OTHER */
    uint32_t number;                    /* the frame's number */
    uint64_t bytes;                     /* the file's */
    char file[48];                      /* "frame-42.rddump" under logs/diag179 */
    uint64_t baseHash[ICO_D179_GROUPS]; /* each group's baseline picture (0 not read) */
    float baseMs[ICO_D179_GROUPS];      /* each group's baseline picture time (0 not timed) */
} IcoD179Frame;

#define ICO_D179_KIND_OTHER 100

/* one bench step's numbers on one frame */
typedef struct IcoD179Res {
    uint8_t step, frame;
    float baseMs, varMs, lo, hi; /* picture medians; the delta's rounds (lo..hi) */
    float gpuBase, gpuVar;       /* GPU medians, 0 not timed */
    float spread;                /* the base's picture times' quartile range (q3 - q1), ms */
    float gpuSpread;             /* the wider of base's and variant's GPU quartile ranges, ms (0:
                                    the stamps not valid) */
    uint8_t outside;             /* the variant's median outside the base's quartiles, one sign */
    uint8_t priced;              /* timed only */
    uint16_t compared, differing;
    uint32_t pixels; /* the largest differing count */
} IcoD179Res;

/* a live configuration's numbers (the live phase, below) */
typedef struct IcoD179LiveRes {
    uint8_t step;
    float seconds, rate;        /* the presents' span, pictures a second */
    float gpuMed, gpuQ1, gpuQ3; /* the GPU's time a picture */
    float ivMed, ivP95, ivMax;  /* the presents' intervals */
    float stutter;              /* the share of intervals over 1.5 times their median */
    uint8_t drift;              /* its two halves disagree (the interval's median by more than
                                   15 %, or the stutter's share by more than 10 points): the
                                   second round runs for it */
    uint32_t pictures, interpolated;
    uint32_t followed, recRunning, subRunning, overWrites;
    char extra[64]; /* the resolution step's words, "" none */
} IcoD179LiveRes;

typedef struct IcoD179Progress {
    int started; /* a run exists (the file was read or made) */
    char build[64];
    int starts;                 /* process starts that ran a step */
    int handStarts, selfStarts; /* of the starts after the first: by hand, by the app */
    int restartAsked;           /* the app is starting itself again (the next start's own) */
    int viaRide;                /* the menu could not start the new game: the parts that play
                                   start in the ride in (ICO_START_STAGE) */
    int menuFails;              /* the journeys whose menu did not start the new game */
    char boot[16];              /* the phone's boot id at the last start (last_run_boot_now) */
    int startOpen;              /* the last start reached, its end not written (a crash, a
                                   kill, the phone stopping: the next start asks) */
    int rebooted;               /* this start: the phone restarted since the last (not kept) */
    int crashedStep;            /* this start: the step in flight when it did, -1 none */
    int stoppedAsk;             /* the screen asks at each start until answered */
    int stoppedStep;            /* the step in flight when the start before stopped */
    int shared1;                /* the stage 1 results: 0 not shared yet, ICO_D179_GATE_* */
    int coolPauses;             /* the waits for the phone to cool (the thermal status) */
    double coolMs;              /* their time in all */
    int memShort;               /* kept pictures left out of a step: the free memory short */
    int thermalRead;            /* the thermal status was read at least once */
    int resDropped;             /* step results not kept (the store full) */
    int robust;                 /* robust access in this run's last start: 1 on, 0 off, -1 not
                                   known (ICO_GPU_ROBUST once the device was made) */
    int blankStarts;            /* starts whose reads never held the build's marker */
    int blankUnchecked;         /* starts whose first screen could not be checked (the reads
                                   failed): the run went on */
    int skipOpening;            /* the player's Options > Gameplay > Skip the opening is on */
    int runScale;               /* the scene's scale this run forced (0 not known) */
    int playerScale, playerResW, playerResH, playerAA, playerUp; /* the player's own */
    int glowOn, framerateUncapped;                               /* the player's own */
    int asked;     /* reopens asked (counted at the start after the ask) */
    int finished;  /* the end screen reached */
    int ends;      /* the run's end made (ico_d179_finish): exactly once */
    int skipped;   /* the player's skip */
    double usedMs; /* the measuring so far (the bound's) */
    double whyMs;  /* of it, the why's steps' (their reserve's spent part) */
    double prepMs; /* the last start's graphics preparation (ms, 0 not measured) */
    int nSteps;
    uint8_t state[ICO_D179_STEPS_MAX];
    /* the breadcrumbs' run: 1 the step runs (or ran) again with them after
       a loss without them; its note holds the first run's loss */
    uint8_t armed[ICO_D179_STEPS_MAX];
    uint8_t tries[ICO_D179_STEPS_MAX];
    float ms[ICO_D179_STEPS_MAX];
    char note[ICO_D179_STEPS_MAX][ICO_D179_NOTE];
    /* before a step: what is in flight; cleared at its end */
    int inflight; /* the step, -1 none */
    char inflightWhat[ICO_D179_NOTE];
    int background; /* the app went to the background inside inflight */
    /* the frames */
    int nFrames;
    IcoD179Frame frame[ICO_D179_FRAMES];
    /* the results */
    int nRes;
    IcoD179Res res[ICO_D179_RES_MAX];
    /* the compaction's sub-steps: each one's filter (the fixed ones from
       the table, the halves planned) and the most draws it compacted in a
       replay (0 not known: the app ended before it was read) */
    IcoD179CmpFilter cmp[ICO_D179_STEPS_MAX];
    uint8_t cmpSet[ICO_D179_STEPS_MAX];
    uint32_t takes[ICO_D179_STEPS_MAX];
    /* the live phase's configurations */
    int nLive;
    IcoD179LiveRes live[ICO_D179_LIVE_MAX];
} IcoD179Progress;

/* a new run (every step to do, its own order) */
void ico_d179_new(IcoD179Progress *p, const char *build);
/* The file's text (one line a fact) and back; parse returns 0, or -1 for a
   text that is not a progress file or another build's (p a new run then) */
size_t ico_d179_write(const IcoD179Progress *p, char *out, size_t cap);
int ico_d179_parse(IcoD179Progress *p, const char *text, const char *build);

/* At a start: a step still running ends here.  Background 1 (the app went
   to the background inside it and was ended there): to do again, at most
   twice; else lost, with what was in flight in its note.  The number of
   steps marked lost (0 or 1). */
int ico_d179_resume(IcoD179Progress *p);

/* The group this start runs (the first group with a step to do; -1 none
   left).  A group's start-time settings are the window's (it sets them
   before the renderer starts) */
int ico_d179_group_now(const IcoD179Progress *p);
/* group g's start step (K_START), -1 none */
int ico_d179_group_start(int g);
/* At a start of group g whose start step was lost (marked by
   ico_d179_resume): the group's steps that need what its start tried (in
   G2 its risky ones; in the other groups every one) not applicable, the
   rest left to run with the lean start.  The count closed. */
int ico_d179_start_settle(IcoD179Progress *p, int g);

/* A process start of the run (the window before the renderer starts; the
   host test's diag179_seq_env): the resume (ico_d179_resume), a part whose
   start was lost settled (ico_d179_start_settle), the part this start runs,
   whether it runs lean (its start step lost: without what that start
   tried), and its start step begun when it is still to do */
typedef struct IcoD179Start {
    int group; /* -1 every step ended */
    int lean;
    int lost;       /* steps the last start ended inside */
    int unexpected; /* the last start did not reach its end */
    int crashed;    /* the step in flight when the phone itself stopped (-1 none) */
    int ask;        /* the stopped-unexpectedly screen first (nothing begun) */
    int gate;       /* stage 2 is next and the stage 1 results are not shared yet (nothing
                       begun): the share screen */
    int stopped;    /* the step in flight when the start before stopped (-1 none named) */
    int env;        /* the group whose settings this process starts with (-1: the safe
                       settings, no start-up test; ico_d179_group_env) */
} IcoD179Start;

/* The first screen's check (M5-1): it judges the build's own drawing,
   never the game's picture.  While it runs, the renderer draws a marker
   into DISPLAY's top-left corner (rd.h rd_d179_marker: two
   ICO_D179_MARK-pixel blocks, magenta then green); the window reads DISPLAY
   back about once a second (rd_read_display, the bench picture check's
   read on the phone) and ico_d179_marker_seen looks for the two blocks
   (each block's centre within ICO_D179_MARK_TOL of its colour), whatever
   the game shows around them.  ico_d179_blank_step decides:
     SEEN       one read holds the marker: the run goes on
     MISSING    ICO_D179_BLANK_READS reads that succeeded, over at least
                ICO_D179_BLANK_SPAN_MS, none with the marker: "the screen
                shows nothing of what the build draws" in the results and
                the log, a system box ("Continue anyway" / "Share the
                log"), and after ICO_D179_WARN_MS without a tap the run
                goes on (this check alone never ends a run)
     UNCHECKED  ICO_D179_BLANK_READS failed reads, or ICO_D179_BLANK_MOST_MS
                without a verdict: "could not check the first screen", the
                run goes on (a failed read is never taken for a blank one)
     PENDING    read again */
#define ICO_D179_MARK 8u
#define ICO_D179_MARK_TOL 48
#define ICO_D179_BLANK_READS 10
#define ICO_D179_BLANK_SPAN_MS 9000.0
#define ICO_D179_BLANK_MOST_MS 60000.0
#define ICO_D179_BLANK_EVERY_MS 1000.0
#define ICO_D179_WARN_MS 30000.0

enum {
    ICO_D179_BLANK_PENDING = 0,
    ICO_D179_BLANK_SEEN,
    ICO_D179_BLANK_MISSING,
    ICO_D179_BLANK_UNCHECKED
};

typedef struct IcoD179Blank {
    double firstMs, firstReadMs;
    int read, failed, verdict;
} IcoD179Blank;

/* 1 when the picture (RGBA8, w x h, top-left first) holds the marker */
int ico_d179_marker_seen(const uint8_t *rgba, uint32_t w, uint32_t h);
/* one read: readOk 0 when it failed (rgba ignored); the verdict (kept once
   decided) */
int ico_d179_blank_step(IcoD179Blank *b, int readOk, const uint8_t *rgba, uint32_t w, uint32_t h,
                        double nowMs);
/* stage 1 (1) or 2 (2) of a group */
int ico_d179_stage(int g);
/* 1 when group g may begin: stage 1, or the stage 1 results shared (or the
   player chose to go on without) */
int ico_d179_gate_open(const IcoD179Progress *p, int g);
#define ICO_D179_GATE_SHARED 1
#define ICO_D179_GATE_WITHOUT 2
void ico_d179_gate_mark(IcoD179Progress *p, int how);
/* the stopped-unexpectedly screen's answer (ico_d179_stopped_choice's 1 go
   on, 2 stop; the share alone answers nothing) */
void ico_d179_stopped_answer(IcoD179Progress *p, int answer);
/* the rest of a start once its screen is answered in the same process (the
   part's start step begun; out->env the group's): only where the group has
   no start step (its start-up tests ran at the renderer's start under the
   safe settings), else the app starts again */
void ico_d179_start_go(IcoD179Progress *p, IcoD179Start *out);
/* a group's part number in the run's order (1-based; 0: the group has no
   step in this build), *total the parts (when not NULL) */
int ico_d179_part_of(int g, int *total);
/* this start's boot id (last_run_boot_now: "" not read): the phone
   restarted since the last start when it differs from the one kept; call
   before ico_d179_start.  1 rebooted */
int ico_d179_set_boot(IcoD179Progress *p, const char *bootNow);
/* the start's end written (a part's end, the app starting itself, the end
   screen, the player's end): the next start goes on without asking */
void ico_d179_mark_ended(IcoD179Progress *p);
/* The stopped-unexpectedly screen's answer: taps so far, the time since the
   first tap and since the screen showed (ms): 1 one tap and no second within
   ICO_D179_TAP2_MS: go on; 2 two taps: stop here (the end screen); 3 no tap
   in ICO_D179_STOPPED_MS: the share screen (the run not ended: never on by
   itself); 0 wait */
#define ICO_D179_TAP2_MS 1500.0
#define ICO_D179_STOPPED_MS 30000.0
int ico_d179_stopped_choice(int taps, double sinceTapMs, double shownMs);

/* ------------------------------------------------------ the gentle rules

   The GPU's busy share while measuring at most ICO_D179_DUTY: after each
   kept frame's replays an idle gap as long as ico_d179_gap_ms gives (held
   between frames on the game thread, after a step on a still screen:
   ico_d179_dir_rested), and the next frame begins with its untimed
   replays and each timed block with its warm-up, so the timing is that of
   a GPU back from the same pause for base and variant.  Memory: a kept
   frame is read for its own run alone, and only when ico_d179_frame_fits
   (its bytes three times over and two pictures' readbacks within
   ICO_D179_MEM_SHARE of the system's MemAvailable); the readbacks are
   freed with each frame and the share zip is written as it goes.  Heat:
   no step begins with Android's thermal status at ICO_D179_THERMAL_PAUSE
   (moderate) or above; it waits for ICO_D179_THERMAL_RESUME (light) or
   less, ICO_D179_COOL_MOST_MS at most a wait, then the part's steps left
   are not run (ico_d179_hold).  Load: no step above the game's own at the
   player's settings (ico_d179_step_load_ok).  Worst cases: every step's is
   the app's own (ico_d179_step_worst); none makes the GPU hang */
#define ICO_D179_DUTY 0.5
#define ICO_D179_GAP_MOST_MS 30000.0
#define ICO_D179_MEM_SHARE 0.25
#define ICO_D179_THERMAL_PAUSE 2  /* Android's THERMAL_STATUS_MODERATE */
#define ICO_D179_THERMAL_RESUME 1 /* THERMAL_STATUS_LIGHT */
#define ICO_D179_COOL_MOST_MS 180000.0
double ico_d179_gap_ms(double busyMs);
int ico_d179_frame_fits(uint64_t frameBytes, int outW, int outH, long availKb);
/* a step's worst case in words, and whether it reaches outside the app (0
   for every step in the table: the test's rule) */
const char *ico_d179_step_worst(int step);
int ico_d179_step_outside(int step);

/* what the load rule compares with: the player's own settings and the
   graphics chip's time a picture on the safe settings (ms, 0 not timed)
   against the game's own rate's time a picture */
typedef struct IcoD179Load {
    int playerAt1x, playerUncapped;
    double baseMs, origMs;
} IcoD179Load;

/* 1 when step's load is at most the game's own at the phone's settings
   (l NULL: the rules that need no setting, the estimate's); *why the
   reason when not: the lamps' target at full size never, the other picture
   size only where it is the smaller, as fast as it goes only where the
   player plays so or the chip is busy all the time at the game's rate */
int ico_d179_step_load_ok(int step, const IcoD179Load *l, const char **why);
/* the wait after a step or a kept picture's replays: 1 hold on (waitedMs
   under gapMs, or the thermal status reached ICO_D179_THERMAL_PAUSE and not
   yet back to ICO_D179_THERMAL_RESUME, ICO_D179_COOL_MOST_MS at most past
   the gap); cooling the hysteresis' state (thermal < 0: not read) */
int ico_d179_hold(int thermal, int *cooling, double waitedMs, double gapMs);
/* a part's still screen before its end (the cool-off between parts) */
#define ICO_D179_PART_COOL_MS 5000.0

void ico_d179_start(IcoD179Progress *p, IcoD179Start *out);
/* The part's start-time settings, environment words the tests use, as
   (name, value) pairs (value NULL: unset) into kv, at most max; the count.
   G1 (and the end screen, g -1): the safe base; G2 the vertex pre-pass
   by the compute record with the speed-ups' own start-up tests (none in
   play); G2B as G2 with every corner read and the one-pass blend's whole
   form; G3 as G2 without a speed-up's test, the compaction's Mali-G52
   form; lean: the speed-ups' tests off too */
/* ride, room: this disc's numbers of the ride in and the first room (NULL:
   none set, the host test).  ICO_START_STAGE: the first room for every part
   but G4 once the opening's scenes are kept (the part then needs no opening:
   its still screen is the room's pause, its live phase the room in play; a
   boot that did not take shows the title, and the journey runs as before),
   the ride in where the menu failed and the scenes are still to keep, none
   for G4 (as the release started: the title) unless the menu failed, none
   for the end screen's start */
int ico_d179_group_env(const IcoD179Progress *p, int g, int lean, const char *ride,
                       const char *room, const char *kv[][2], int max);
/* the next step to run in group g (to do or paused), -1 none */
int ico_d179_next(const IcoD179Progress *p, int g);
/* a step begun: running, in flight what (written before the step) */
void ico_d179_begin(IcoD179Progress *p, int step, const char *what);
/* in flight now (a frame, a repeat: rewritten during the step) */
void ico_d179_inflight(IcoD179Progress *p, const char *what);
/* a step's end: state, note (NULL none), ms spent (the bound's when the
   step measures) */
int ico_d179_end(IcoD179Progress *p, int step, int state, const char *note, double ms,
                 int measured);
/* The breadcrumbs' two runs (docs/port/ANDROID_DIAGNOSTICS_TEST_BUILD.md, "The
   breadcrumbs' two runs"): their barriers at every pass's begin and end
   order every later copy after all the GPU's work before it, so a race
   between passes or with the uploads cannot happen with them on.  A risky
   step (a bench step, or G4's start) runs first without them; a loss there
   (ico_d179_end with LOST, or a start finding it running) sets it to do
   again with them (armed), its note the first run's loss, when a reopen is
   left for it (G4's kept); that run's end joins its outcome to the note
   and the step stays lost (the first run's answer), "ran clean" saying
   their waits hide the cause.  The compaction's sub-steps run without them
   alone (the bisection names the draws; G4's run names the pass).  The
   end returns the state kept (TODO for a run with them to come) */
int ico_d179_crumb_rerun(const IcoD179Progress *p, int step);
/* a compaction sub-step's most draws compacted in a picture (the halves'
   widths), kept: the run with the breadcrumbs leaves the first run's
   (a different timing; a loss may cut it short), so the bisection's state
   is the first run's alone */
void ico_d179_cmp_keep_takes(IcoD179Progress *p, int step, uint32_t takes);
/* the starts by hand left after this one under the cap */
int ico_d179_reopens_after(const IcoD179Progress *p);
/* The starts by hand kept for what answers first (a loss that ends the
   process outright needs one): G4's start (1 while it is to run) and G3's
   least (1 to start it and 1 for each of c_none, c_one, c_aligned and
   c_unaligned still to run), so with the hand starts alone, after G1's
   base (always the first start's) G4 and those four answer before the
   rest.  A part before G4 starts only with more than these left */
int ico_d179_hand_reserve(const IcoD179Progress *p);
#define ICO_D179_G4_RESERVE 1
/* 1 when group g's start is the run with the breadcrumbs */
int ico_d179_group_armed(const IcoD179Progress *p, int g);
/* every step of group g still to do set to state with the note */
void ico_d179_close_group(IcoD179Progress *p, int g, int state, const char *note);
/* every step left (to do, paused) skipped with the note; finished set */
void ico_d179_skip_rest(IcoD179Progress *p, const char *note);
/* The ask between groups: 1 the player must open the app again for group
   next (the reopen counted), 0 the cap is reached (every step left
   skipped).  The words for the screen into out. */
int ico_d179_ask_reopen(IcoD179Progress *p, int next, char *out, size_t cap);
/* The next step of group g a start runs (ico_d179_next, a compaction
   sub-step through the bisection, ico_d179_cmp_next, the sub-steps it no
   longer needs closed), -1 the part is over.  The caller writes the
   progress after it whenever it returns -1 (the closes are in p). */
int ico_d179_step_pick(IcoD179Progress *p, int g);
/* A part's end: the next part's group when a new start is asked for (the
   reopen counted, ico_d179_ask_reopen), -1 when the run ends here (every
   step ended, or the cap reached: the rest skipped; finished set).  The
   screen's words into out.  The caller writes the progress after it. */
int ico_d179_part_end(IcoD179Progress *p, char *out, size_t cap);
/* 1 while the app may start itself again (its own bound,
   ICO_D179_SELF_RESTARTS); the caller sets restartAsked and writes the
   file before it does.  A start past either bound ends the run at once
   (ico_d179_start) */
int ico_d179_may_restart(const IcoD179Progress *p);
/* 1 while another start may be asked for at all (by the app or by hand) */
int ico_d179_may_reopen(const IcoD179Progress *p);
/* The run's one end: finished set and counted (ends), every open step left
   as it is.  Every way a run ends comes here (ico_d179_start with nothing
   left, ico_d179_part_end, ico_d179_skip_rest: the cap, the player's two
   taps); the caller, seeing p->finished, writes the results and shows the
   end screen (the window's share_zip, the host tool's results file) */
void ico_d179_finish(IcoD179Progress *p);
/* The group a start runs: the part whose start step is in flight (begun
   by ico_d179_start before the renderer), else ico_d179_group_now */
int ico_d179_group_running(const IcoD179Progress *p);
/* the steps counted for the progress line ("step 14 of 51"): place is the
   1-based place of step in the run, of the total */
void ico_d179_place(const IcoD179Progress *p, int step, int *place, int *total);

/* The bisection (G3): the next compaction sub-step to run (its filter in
   p->cmp[step]), the sub-steps no longer needed set not applicable, -1 when
   the bisection is over.  The order: the passing shape alone; the aligned
   draws, then the unaligned; when both ran clean, by list, by place, then
   every draw; then the halves (by ordinal) of the sub-step that lost the
   device, the first half first, its other half where the first ran clean,
   deeper where a half lost it, up to ICO_D179_CMP_HALVES. */
int ico_d179_cmp_next(IcoD179Progress *p);
/* the bisection's answer in words (what loses the device, its draws) into
   out; 0 none yet (nothing lost, or not run) */
int ico_d179_cmp_answer(const IcoD179Progress *p, char *out, size_t cap);

/* ------------------------------------------------------ time and size */

/* The bench steps left (to do or paused) in groups from g on, their frames
   counted (frames each) */
int ico_d179_bench_left(const IcoD179Progress *p, int g);
/* A bench step's budget a frame: the bound less the used, less the live
   phase's reserve when it is still to run, over the bench frames left;
   kept to [ICO_D179_FRAME_LEAST_MS, ICO_D179_FRAME_MOST_MS].  Past the
   bound: the least (the compaction's steps still run; the others are
   skipped by ico_d179_over_bound) */
double ico_d179_frame_budget(const IcoD179Progress *p, int g, int frames, double liveLeftMs);
/* 1 when the bound is passed and step is one the bound skips (not a
   compaction sub-step, not a group's start) */
int ico_d179_over_bound(const IcoD179Progress *p, int step);
/* the live phase's time left (its configurations to do, each held and
   settled) */
double ico_d179_live_left_ms(const IcoD179Progress *p);
/* The run's estimate from here (ms): the steps left at a frame's budget,
   the live phase left, the journeys and the preparation left (first 1:
   the first start, the graphics prepared) */
double ico_d179_estimate_ms(const IcoD179Progress *p, int frames, double liveLeftMs, int first);

/* ------------------------------------------------------ the sizing

   A step on a frame is the fewest replays that give its answer, not a time
   budget to fill (the bound is a ceiling only).  Timed frames (the boat,
   the hall of stage 43, the first room: the scenes that matter): each
   variant once untimed, the twins' redraw, the base's picture time (3),
   then base, variant, base, each 1 warm-up and ICO_D179_BENCH_K timed;
   an exact step adds ICO_D179_PIC_ROUNDS picture rounds (2 pictures
   each).  The other kept frames of an exact step: the picture rounds
   alone.  A frame whose switch does not apply costs its detection only;
   a priced step is timed on the timed frames alone */
#define ICO_D179_BENCH_K 3
#define ICO_D179_PIC_ROUNDS 4
/* base and variant interleaved (B V B), after the time-based warm-up that
   follows the gap (rd_bench_run.c: the baseline until three picture times
   hold within 5 %, 0.5 s at least, 2 s at most); a second round of the
   frame, merged, only where the first is not decisive (ico_d179_res_decisive:
   an effect within twice its spread); the estimate takes
   ICO_D179_AGAIN_SHARE of the timed frames as needing it */
#define ICO_D179_BENCH_ROUNDS 1
#define ICO_D179_WARM_LEAST_MS 500.0
#define ICO_D179_AGAIN_SHARE 0.5
#define ICO_D179_REPLAYS_TIMED(exact)                                                              \
    (2 + 1 + 3 + 3 * ICO_D179_BENCH_ROUNDS * (1 + ICO_D179_BENCH_K) +                              \
     ((exact) ? 2 * ICO_D179_PIC_ROUNDS : 0))
#define ICO_D179_REPLAYS_PIC (2 + 1 + 3 + 2 * ICO_D179_PIC_ROUNDS)
/* a step's start and end around its replays (the bench's set-up, the
   frames loaded), ms */
#define ICO_D179_STEP_OVERHEAD_MS 800.0
/* a start's boot to its first still screen (the boot signs, the title, or
   a stage booted), ms */
#define ICO_D179_BOOT_MS 20000.0
/* a part booted at the first room in place of the opening (journey2) */
#define ICO_D179_ROOM_BOOT_MS 20000.0
/* 1 when a frame of kind is one of the timed frames */
int ico_d179_timed_kind(int kind);
/* the kept frames' kinds (n of them) split: timed (into timed, *nt) and,
   for an exact step, picture-only (into pic, *np); where none is of a timed
   kind the first three are timed */
void ico_d179_split_frames(const int *kinds, int n, int exact, int *timed, int *nt, int *pic,
                           int *np);
/* the picture time of a kept frame (ms): its G1 baseline where measured,
   else def[slot] (a phone's table: the reporter's Mali-G52 by default) */
double ico_d179_frame_pic_ms(const IcoD179Progress *p, int f, const double def[7]);
/* a bench or compaction step's modelled time on the run's kept frames */
double ico_d179_step_ms(const IcoD179Progress *p, int step, const double def[7]);
/* The run's modelled time from here (ms), no loss: the open bench and
   compaction steps (the bisection's clean path: its splits, no halves),
   the live configurations (one round), the journeys (the opening once, a
   room boot for the rest), each start's boot and graphics preparation
   (prepMs, else ICO_D179_PREPARE_MS), the why's reserve left */
double ico_d179_model_ms(const IcoD179Progress *p, const double def[7], double prepMs);
/* the Mali-G52's picture times by slot (the reporter's v0.11.15 log, the
   GPU's work a picture per stage: the title 36, 41 28, the boat 88, 43 36,
   45 34, 40 41, the first room 37 ms) */
extern const double ico_d179_mali_pic_ms[7];
/* a second-round live configuration ("_b"): 1 to run (its first round's
   halves disagree, or it has no first round), 0 not */
int ico_d179_live_second(const IcoD179Progress *p, int step);
/* the why's reserve left (ms, 0 spent): the next step's why ceiling */
double ico_d179_why_left_ms(const IcoD179Progress *p);

/* ------------------------------------------------------ the results */

/* 1 when a result's effect (the variant's median less the base's) is beyond
   its spread (the larger of the base's quartile range and the rounds'
   deltas' range) with every round the same sign; else the answers say "not
   resolved: spread X ms against an effect of Y ms" */
int ico_d179_resolved(const IcoD179Res *r, double *spread, double *effect);
/* 1 when the result is judged by the GPU's time (its stamps valid: the
   GPU medians and their spread read), which on a phone is about ten times
   steadier than the picture's (the owner's Pixel: the base's GPU quartile
   range 0.03-0.15 ms against the picture's 0.4-3.2 ms) */
int ico_d179_res_by_gpu(const IcoD179Res *r);
/* a first round decisive: its effect beyond twice its spread, every round
   the same sign (else the frame runs a second round, bench_frame) */
int ico_d179_res_decisive(const IcoD179Res *r);
/* two rounds of one frame as one result: the medians' means, the rounds'
   range and the spread the wider, outside only when both were the same
   way */
void ico_d179_res_merge(const IcoD179Res *a, const IcoD179Res *b, IcoD179Res *out);
/* a bench step's frame result kept (the first ICO_D179_RES_MAX; later ones
   counted in resDropped) */
void ico_d179_result(IcoD179Progress *p, const IcoD179Res *r);

/* ------------------------------------------------------ the live phase */

/* The pacing configurations (K_LIVE's sw), each held ICO_D179_LIVE_MS in
   the first room, in two rounds */
enum {
    ICO_D179_LIVE_ORIG_ONE = 1, /* Frame rate Original, one picture on the GPU at a time */
    ICO_D179_LIVE_ORIG_TWO,     /* Original, two on the GPU (the order before one at a time) */
    ICO_D179_LIVE_FREE_ONE,     /* uncapped (in-between pictures), one at a time */
    ICO_D179_LIVE_FREE_TWO,     /* uncapped, two on the GPU */
    ICO_D179_LIVE_RES,          /* Original, one at a time, the other resolution step (1x or
                                   the window's: the vertex against the pixel cost) */
    ICO_D179_LIVE_KINDS
};

#define ICO_D179_LIVE_MS 10000.0
#define ICO_D179_LIVE_SETTLE_MS 2000.0
#define ICO_D179_LIVE_SAMPLES 2048 /* 15 s at 120 a second fit */
/* the configuration's words ("Frame rate Original, one picture on the
   graphics chip at a time") */
const char *ico_d179_live_words(int kind);

/* one configuration's pictures as they come (window_diag179.c from each
   record) */
typedef struct IcoD179Live {
    uint32_t pictures, interpolated;
    double firstMs, lastMs; /* the first and last present's end */
    float iv[ICO_D179_LIVE_SAMPLES];
    uint32_t nIv;
    float gpu[ICO_D179_LIVE_SAMPLES];
    uint32_t nGpu;
    uint32_t followed, recRunning, subRunning, overWrites;
} IcoD179Live;

void ico_d179_live_reset(IcoD179Live *l);
/* a record: presented, its present's end (ms), its GPU time (gpuValid),
   an in-between picture; the gap in numbers where it was still followed
   (followed: the picture before running at its record's start and at its
   hand-over, its writes over an unfinished reader) */
void ico_d179_live_add(IcoD179Live *l, int presented, double presentEndMs, int gpuValid,
                       double gpuMs, int interpolated, int followed, int recRunning, int subRunning,
                       uint32_t overWrites);
void ico_d179_live_finish(const IcoD179Live *l, IcoD179LiveRes *out);
/* the result's line ("23.9 pictures a second, intervals 40.0 ms median, 95 %
   under 44.1, longest 120.3, 2.1 % over 1.5 times the median; GPU 31.2 ms
   (29.9-33.0); the gap: ...") into out */
size_t ico_d179_live_text(const IcoD179LiveRes *r, char *out, size_t cap);
/* kept in the progress (the last ICO_D179_LIVE_MAX) */
void ico_d179_live_keep(IcoD179Progress *p, const IcoD179LiveRes *r);

/* --------------------------------------------------------- the answers */

/* The run's results as answers, plain lines (each ending in "\n"), the
   first "diag179 results: ...":
     (a) what loses the device and where (every lost step with its note:
         what was in flight, the breadcrumbs' passes; the compaction's
         bisection's answer)
     (b) what changes the picture and why (each exact step that differed,
         on how many pictures and how much; the start-time forms' baseline
         against the part before's; a baseline that does not reproduce
         itself)
     (c) what each switch costs or saves on this phone, per scene (its
         picture time against the base's, the delta's rounds and whether it
         is outside the base's spread, the GPU's)
     (d) pacing: each live configuration's rate and evenness
     (e) the vertex against the pixel cost (the resolution step; the vertex
         pre-pass on against off on the same pictures)
     and the steps not run with why.  The length written (as snprintf) */
size_t ico_d179_summary(const IcoD179Progress *p, char *out, size_t cap);

/* --------------------------------------------------------- the picks */

/* The frames kept in the journey: one a stage of the reporter's (the
   title's opening, 41 the ride in, 42 the boat, 43 and 45 the halls, 40
   the cage, 3 the first room), the European disc's numbers */
#define ICO_D179_PICK_STAGES 7

typedef struct IcoD179Pick {
    int stage[ICO_D179_PICK_STAGES]; /* the disc's own numbers (the window maps them) */
    uint32_t settle[ICO_D179_PICK_STAGES];
    uint8_t named[ICO_D179_PICK_STAGES]; /* the hall's: the statue or a guard drawn */
    uint8_t most[ICO_D179_PICK_STAGES];  /* the boat's: the most triangles so far */
    uint8_t done[ICO_D179_PICK_STAGES];
    int cur; /* the slot of the stage in play, -1 none */
    int curStage;
    uint32_t pics; /* its pictures so far */
    uint64_t stageMost;
    int armed; /* the slot armed, -1 none */
    uint32_t armedFrame;
} IcoD179Pick;

/* stages[ICO_D179_PICK_STAGES]: the disc's stages in the slots' order
   (title, 41, 42, 43, 45, 40, 3); -1 for a stage the disc has not */
void ico_d179_pick_init(IcoD179Pick *p, const int stages[ICO_D179_PICK_STAGES], int title);
/* one picture of stage (opening: the title's opening layout) with its VU
   triangles and frame: the slot armed (>= 0) when this frame is the
   stage's pick, -1 none */
int ico_d179_pick_picture(IcoD179Pick *p, int stage, int opening, uint64_t vuTris, uint32_t frame);
/* the armed frame kept (1) or not (0: the arm moves on with the next
   pictures; a hall's frame that draws neither model is a 0) */
void ico_d179_pick_done(IcoD179Pick *p, int kept);
/* the slot's words ("the boat (stage 42)") */
const char *ico_d179_pick_words(int slot);
/* 1 when every slot is kept or its stage was passed */
int ico_d179_pick_complete(const IcoD179Pick *p);
/* a kept frame's slot (its kind: keep_frame's), -1 none */
int ico_d179_frame_slot(const IcoD179Frame *f);
/* 1 when the run's frames hold slot's */
int ico_d179_slot_kept(const IcoD179Progress *p, int slot);
/* 1 when the opening's scenes (slots 1..6: the ride in to the first room)
   are all kept: a journey then plays alone, else it keeps what is missing */
int ico_d179_scenes_kept(const IcoD179Progress *p);
/* the slots the run kept already marked done (a later start keeps only
   what is missing) */
void ico_d179_pick_mark_kept(IcoD179Pick *k, const IcoD179Progress *p);

/* --------------------------------------------------------- the journey */

/* The presses that start a new game from the title with no input, read
   each pump from the layout in play (the region's layouts given) */
typedef struct IcoD179Layouts {
    int stageTitle, layoutScene, layoutTitleContinue, layoutTitleNew, layoutVibe;
    int layoutLoadFiles, layoutPause, layoutNewGame; /* the New Game screen (-1 none) */
    int layoutMcFiles, layoutLoad; /* the card's file list and the load (Continue's way) */
    int layoutQuit;                /* the port's quit question (ui_quit_screen_layout, -1 none) */
    int padConfirm, padBack;
    int settingsOpen; /* the port's Settings over the title now (ui_settings_covers_title) */
    /* the title menu as the game has it now (read only, each pump): the
       item under the cursor (-1 not known), whether the layout takes a press
       (its fade over and the card check decided: 1, 0 not, -1 not known),
       and the menu's own items (the region's rows) */
    int menuItem, inputReady;
    int itemContinue, itemNew;
} IcoD179Layouts;

typedef struct IcoD179Journey {
    int phase;              /* ICO_D179_J_* */
    double lastMs;          /* the last press's moment */
    int menuTry;            /* the title menu's way to New Game: as it is, Down, Up, round again */
    int moved;              /* this try's move pressed */
    int bootTurn;           /* the boot signs' presses: LEFT, confirm, START in turn */
    int pausedAsked;        /* START pressed in the first room */
    double sceneSince;      /* the title's opening seen since (after its frame was kept), -1 not */
    int menuSeen;           /* the title menu was seen: from here a screen not known at the title
                          gets Back alone (the card check, a file list: never a confirm) */
    int menuMoves;          /* the cursor's moves pressed towards New Game this try */
    int lastMove, lastItem; /* the last move pressed and the item it was pressed on */
    int confirmNew;         /* confirm pressed on New Game: the next screen is checked */
    int wrongConfirms;      /* confirms that led to the Continue path all the same */
    int menuFailed;         /* the menu could not be brought to New Game (the moves or the wrong
                          confirms used up): the journey's fallback (ICO_START_STAGE) */
} IcoD179Journey;

/* the moves towards New Game and the wrong confirms a journey tries */
#define ICO_D179_J_MENU_MOVES 12
#define ICO_D179_J_WRONG_CONFIRMS 3

enum { ICO_D179_J_TITLE = 0, ICO_D179_J_PLAY, ICO_D179_J_ROOM, ICO_D179_J_PAUSED };

/* the game's buttons (pad_script.h's word) */
#define ICO_D179_PAD_START 0x0800
#define ICO_D179_PAD_UP 0x1000
#define ICO_D179_PAD_DOWN 0x4000
#define ICO_D179_PAD_LEFT 0x8000
void ico_d179_journey_init(IcoD179Journey *j);
/* ready's bits: the title's opening frame is kept (START then moves on
   from the opening, after ICO_D179_J_OPENING_MS more of it), the first
   room's frame is kept (START then opens the pause, where the steps run) */
#define ICO_D179_J_TITLE_KEPT 1
#define ICO_D179_J_ROOM_KEPT 2
#define ICO_D179_J_OPENING_MS 20000.0
/* The button word to press now (0 none) for the layout and stage in play;
   nowMs a monotonic clock; words (when not NULL) the press's reason for
   the log.  A press is decided from the layout alone: confirm and START
   only on the title menu, the vibration choice, the New Game screen, the
   title's opening and the boot signs before the menu was first seen; Back
   on the Continue path (the card check, its file lists, the load), the
   port's Settings and its quit question, and any other screen at the title
   once the menu was seen: no save can be loaded by a press */
int ico_d179_journey_press(IcoD179Journey *j, const IcoD179Layouts *l, int stage, int layout,
                           int roomStage, int ready, double nowMs, const char **words);

/* ------------------------------------------------------- the director

   What the window does at each pump, decided here from what the game
   shows (window_diag179.c only does what it is told): the presses, the
   journeys and their ends, the wait for a still screen before a step, the
   live phase's configurations, a part's end.  Every wait is bounded: a
   journey by ICO_D179_J41_MS and ICO_D179_JOURNEY_MOST_MS, the wait for a
   still screen by ICO_D179_REST_MS (and a part's time away from one in
   all by ICO_D179_REST_PART_MS), the first room for the live phase by
   ICO_D179_JOURNEY2_TRIES plays of the opening; a bound that runs out
   ends that step or the part's steps left with the reason, and the part
   ends.  The clocks count the app's time on the screen alone (a pump step
   longer than ICO_D179_TICK_MOST_MS, or one in the background, counts no
   more than that) */
#define ICO_D179_REST_MS (90.0 * 1000.0)
#define ICO_D179_REST_PART_MS (180.0 * 1000.0)
#define ICO_D179_HOLD_MS 2500.0  /* a still screen held this long before a step */
#define ICO_D179_STABLE_MS 400.0 /* a screen held this long before a press */
#define ICO_D179_J41_MS (5.0 * 60.0 * 1000.0)
#define ICO_D179_JOURNEY_MOST_MS (10.0 * 60.0 * 1000.0)
#define ICO_D179_ROOM_PICS 150u
#define ICO_D179_JOURNEY2_TRIES 2
#define ICO_D179_PAUSE_GAP_MS 4000.0
#define ICO_D179_TICK_MOST_MS 1000.0

/* what the game shows at a pump */
typedef struct IcoD179Obs {
    double nowMs;
    int stage, layout;
    const IcoD179Layouts *lay;
    int opening[ICO_D179_PICK_STAGES]; /* the opening's stages in order (title, 41, 42, 43, 45,
                                          40, 3: ico_region_stage of each) */
    int ready;                         /* ICO_D179_J_* kept bits */
    uint32_t roomPics;                 /* pictures in the first room in play */
    int nFrames;                       /* the frames kept (the run's) */
    int scenesKept;                    /* ico_d179_scenes_kept: a journey plays alone */
    int background;                    /* the app is not on the screen */
    int cmpOff;                        /* the compaction turned itself off in this start */
    int deviceGone;                    /* the graphics device is lost (the loss path runs) */
    int thermal;                       /* Android's thermal status now (0..6, -1 not read) */
    IcoD179Load load;                  /* the load rule's (the player's settings, the base's
                                          time a picture) */
    int liveWantMore;                  /* a two-at-a-time configuration whose ahead order has
                                          no verdict yet: held longer (at most
                                          ICO_D179_LIVE_MORE_MS) */
} IcoD179Obs;

#define ICO_D179_LIVE_MORE_MS 8000.0

/* what to do */
enum {
    ICO_D179_DO_NONE = 0,      /* wait (the screen's words: screen, why) */
    ICO_D179_DO_PRESS,         /* press word */
    ICO_D179_DO_JOURNEY_BEGIN, /* a journey began (step; begun in p when its own step) */
    ICO_D179_DO_JOURNEY_END,   /* it ended (ended in p when its own step; why) */
    ICO_D179_DO_START_END,     /* the part's start step ends (the ledger's verdicts) */
    ICO_D179_DO_BENCH,         /* run bench or compaction step */
    ICO_D179_DO_LIVE_BEGIN,    /* a live configuration applies (step, begun in p) */
    ICO_D179_DO_LIVE_MEASURE,  /* its settle is over: the sums from here */
    ICO_D179_DO_LIVE_END,      /* its end (liveState DONE, or PAUSED: the app left) */
    ICO_D179_DO_CLOSED,        /* steps closed here (why) */
    ICO_D179_DO_PART_END,      /* the part is over (why when a bound ended it) */
    ICO_D179_DO_BENCH_FRAME    /* the bench step in flight: its next kept frame (word 1: stop it
                                  instead, the phone stayed warm; why says so) */
};

enum {
    ICO_D179_SCR_NONE = 0,
    ICO_D179_SCR_KEEP, /* the opening played, frames kept */
    ICO_D179_SCR_PLAY, /* the opening played again to the first room */
    ICO_D179_SCR_REST, /* waiting for a still screen */
    ICO_D179_SCR_LIVE, /* a live configuration held */
    ICO_D179_SCR_LOST, /* the graphics device is lost: close the app and open it again */
    ICO_D179_SCR_COOL  /* a rest between steps, or the phone cooling down (the thermal
                          status): the gentle rules' holds */
};

typedef struct IcoD179Act {
    int kind, step, word, screen;
    int changed;   /* p changed (the progress file is written) */
    int liveState; /* LIVE_END's */
    double leftMs; /* the screen's: the bound's or the configuration's time left */
    char why[ICO_D179_NOTE];
} IcoD179Act;

typedef struct IcoD179Dir {
    int group;
    int mode; /* 0 the steps, 1 a journey, 2 a live configuration, 3 a bench step in flight */
    int step, play, tracked, reached41, journey2Tries, openingAt;
    double active, last; /* the app's time on the screen; the last pump's clock */
    int haveLast;
    double modeAt, restAt, waitAt, waited, lastNudge, layoutAt, liveAt, dt;
    double gapAt, gapMs; /* a hold in progress (gapAt < 0 none): its start, its gap */
    int cooling, partCooled;
    int lastStage, lastLayout, liveMeasuring;
    IcoD179Journey j;
} IcoD179Dir;

void ico_d179_dir_init(IcoD179Dir *d, int group);
/* a step's replays ended: the idle gap after them (ico_d179_gap_ms of their
   busy time) held on a still screen before the next */
void ico_d179_dir_rested(IcoD179Dir *d, double busyMs);
/* a bench step began (its frames one a pump: ICO_D179_DO_BENCH_FRAME after
   each hold), and it ended (the steps again) */
void ico_d179_dir_bench_begun(IcoD179Dir *d, int step);
void ico_d179_dir_bench_over(IcoD179Dir *d);
/* one pump: *a what to do (its kind returned) */
int ico_d179_dir_tick(IcoD179Dir *d, IcoD179Progress *p, const IcoD179Obs *o, IcoD179Act *a);

#endif /* ICO_PLATFORM_DIAG179_PLAN_H */
