/* rd_occ_pay.h: the occlusion test kept only where it pays (issue 230;
 * docs/port/RENDER.md, "Culling", and RENDER_PERF.md).
 *
 * The occlusion test (rd_vis_hiz.c, under the visibility test's default
 * mode full) is exact: a draw it hides would have written nothing, so the
 * picture is the same with it or without it (rd_cull_ab).  What it buys is
 * the GPU and render-thread time of the draws it hides; what it costs is
 * its own time on the render thread.  On the Steam Deck at the Waterfall's
 * bridge it took 3.0 ms a picture and hid 6 draws (issue 230's log), with
 * the render thread over its 16.7 ms period.  So the test is measured on
 * the device that runs it, while the game is played, and left out where it
 * costs more than it saves by a clear margin.  The frustum test is not
 * touched: it decides what is drawn; this rule only takes an exact
 * optimisation's cost away.
 *
 * The window: the 10 s performance block (window_host.c perf_log: the
 * records popped since the block before, rd_perf.c rd_perf_pop, closed at
 * rd_perf_backend_text).  A window is measured when every one of its
 * replays was under the rule (the mode full by default), in play (the
 * game's play layout at the replay's start: rd_occ_pay_play, from
 * window_perf_rank.c's step) and of the decision's stage, the test ran in at least
 * RD_OCC_PAY_MIN_TESTED of them and in three quarters of them, and some
 * replay had its GPU times with list 0 drawing.  Over the replays the test
 * ran in:
 *   cost   = the test's render-thread time a replay (RdPerfRecord.cullHizMs:
 *            the collect, the raster and the occludees' test; the decodes'
 *            settle before it is not counted, the upload waits for them
 *            anyway);
 *   hidden = the draws it hid a replay (cullOccluded; list 0's alone; one
 *            whose batches the test after it drops all the same is not among
 *            them, rd_vis.c visWalk);
 *   rate   = what a list-0 draw costs on this device in this window: the
 *            GPU's list 0 and VU pre-pass time over the timed replays
 *            (gpuListMs[0] + gpuPrepassMs) divided by their list-0 VU draws
 *            drawn (occList0Kept), plus the render thread's walk of list 0
 *            (walkListMs[0]) over every replay of the window divided by its
 *            list-0 VU draws drawn; the whole pre-pass and the whole list
 *            (its sprites and clears too) are put on list 0's draws, so the
 *            rate is if anything too high: the rule errs toward keeping the
 *            test;
 *   saving = hidden x rate.
 * On OpenGL and OpenGL ES a list runs while it is recorded, so the GPU's
 * time over list 0 also holds its waits for the walk, which the rate already
 * has: added up, a slow walk would count twice and the saving be too large.
 * There the GPU's part is taken from the replays with a busy time
 * (RdPerfRecord.gpuBusyValid: those timed pass by pass), and in a window
 * without one (Mesa's virgl has no such clock) list 0's GPU time is the part
 * of its span over the same replay's walk, 0 where the walk was the longer.
 * The walk is the most it can have waited, so the rate is then the larger of
 * the two times: never over what the draws took, and never under half of it,
 * well inside the margin below.  The pre-pass's span stays whole: the render
 * thread's time in it is counted nowhere else.
 * A device without GPU times is never measured: the test stays as it is, and
 * a line says so once (RD_OCC_PAY_UNTIMED).
 * A stage's first windows are its own (rd_occ_pay_run.c): while no measure
 * has kept the test there, they are as long as the block but begin
 * RD_OCC_PAY_SETTLE_MS into the stage's play (the fade in is not measured)
 * and not where the blocks happen to fall, so a costly test goes at 22 s of
 * play and not between 20 and 30.  They are of time, not of pictures: at any
 * rate the test is left out no sooner than two whole blocks could.  A test
 * left out by them is looked at again after one window, not
 * RD_OCC_PAY_RECHECK: a stage whose first view hid nothing has it back
 * within three windows of the view that pays.
 * A window costs when cost > RD_OCC_PAY_OFF_RATIO x saving, pays when cost
 * <= RD_OCC_PAY_KEEP_RATIO x saving, and is even between them (no
 * change either way).  No constant of a device or a table: the rate and
 * both times are the window's own.
 *
 * The decision, per stage (a stage not left out earlier in the run starts
 * with the test on, so a room where it hides many draws keeps it as soon as
 * it is entered):
 *   on:   RD_OCC_PAY_WINDOWS costly windows in a row: left out (the line);
 *         a window that pays or is even ends the row; a window not
 *         measured neither adds nor ends it;
 *   left out: after RD_OCC_PAY_RECHECK windows in play (one, where the
 *         stage's own first windows left it out) the test runs again
 *         for one window (a measure; no line); that window pays: back on
 *         (the line); costs or is even: left out again, the count from 0;
 *         not measured: the measure goes on into the next window;
 *   a window with a replay of another stage (in play or not): the stage
 *         left keeps its verdict for the run (RdOccPay.kept: left out, the
 *         windows of play towards its next measure and the measure it was
 *         made from) and the new stage takes its own: one left out earlier
 *         in the run is left out again at once (the line, with the numbers
 *         it was made from), its count towards the next measure going on
 *         from where it was (a measure that was due is taken in its first
 *         window of play); one never left out starts on with every count
 *         from 0 (the line when the stage before was left out); the window
 *         is then judged as the new stage's; a window over two stages that
 *         ends in the decision's stage (22, 23, 22) changes nothing; a
 *         window none of whose replays was under the rule changes nothing;
 *   a stage number outside the table (below 0 or RD_OCC_PAY_STAGES and
 *         over) keeps nothing: it is decided as before the table, its
 *         decision forgotten when the stage changes and put back on by a
 *         window over two stages;
 *   the measure's basis changed (rd__occ_pay_forget: the scene's
 *         resolution, the preset or the anti-aliasing, the scene's size, the
 *         renderer made again, the device lost or reset, a save state
 *         loaded): every stage's verdict forgotten (the line when one was
 *         left out), the decision on with every count from 0, the window
 *         that holds the change not measured.
 * The render thread leaves the test out in each stage whose verdict is left
 * out (rd__occ_pay_runs with the replay's stage: the decision's stage and
 * the table's, published at each window's end), so a stage change takes
 * the new stage's verdict at its first replay, before the window that sees
 * it.
 *
 * No oscillation (a kept verdict taken again is not a change, and its count
 * goes on over the stage's visits): while on, a change needs
 * RD_OCC_PAY_WINDOWS costly windows in a row, so windows that alternate
 * cost and pay never leave it out; while left out, the only way back on in a stage is a measure, at
 * most one every RD_OCC_PAY_RECHECK + 1 windows; so in one stage the
 * decision changes at most twice in RD_OCC_PAY_WINDOWS + RD_OCC_PAY_RECHECK
 * + 1 windows (rd_occ_pay_test).
 *
 * Tile-based phones keep the profile's own rule (rd_vis.c modeOf: the mode
 * frustum by default, the test never runs, so this rule never applies);
 * [dev] cull set by hand (ICO_RD_CULL) is the player's word and the rule
 * does not apply either.  Where the test is in force by default (every
 * other device) it decides. */
#ifndef PORT_RENDER_RD_OCC_PAY_H
#define PORT_RENDER_RD_OCC_PAY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The constants (the owner's to review; the hand-back says where each
   comes from) */
#define RD_OCC_PAY_OFF_RATIO 10.0   /* costs: over 10 times the saving */
#define RD_OCC_PAY_KEEP_RATIO 5.0   /* pays: within 5 times the saving */
#define RD_OCC_PAY_WINDOWS 2u       /* costly windows in a row before it is left out */
#define RD_OCC_PAY_RECHECK 18u      /* windows in play left out before it is measured again */
#define RD_OCC_PAY_MIN_TESTED 30u   /* replays of a window the test ran in, at least */
#define RD_OCC_PAY_EARLY 60u        /* the same, for a stage not decided yet (above) */
#define RD_OCC_PAY_SETTLE_MS 2000.0 /* of its play before its own windows (as RD_AB_START_MS) */
#define RD_OCC_PAY_BLOCK_MS 10000.0 /* its own windows: the performance block's length */
#define RD_OCC_PAY_LINE 1024        /* a line's bytes */
#define RD_OCC_PAY_UNTIMED 120u     /* replays of play in a row without a GPU time: none given */
/* stages 0 .. RD_OCC_PAY_STAGES - 1 keep their verdict for the run (the
   discs have 104 or 106 stages; another number is decided as before) */
#define RD_OCC_PAY_STAGES 128u

/* RdPerfRecord.occPay's bits */
enum {
    RD_OCC_PAY_REC_RAN = 1u,  /* the occlusion test ran in the replay */
    RD_OCC_PAY_REC_PLAY = 2u, /* the game was in play at its start */
    RD_OCC_PAY_REC_RULE = 4u  /* the replay was under the rule (mode full by default) */
};

/* a window's sums (the block's records) */
typedef struct RdOccPayWin {
    uint32_t replays; /* the window's replays */
    uint32_t ruled;   /* of them under the rule (0: the rule had no say) */
    bool play;        /* every one under the rule and in play */
    bool mixed;       /* more than one stage among them */
    bool own;         /* one of the stage's own first windows */
    int32_t stage;    /* the last one's stage (-1 not known) */
    uint32_t tested;  /* replays the test ran in */
    double testMs;    /* its time over them */
    double hidden;    /* draws it hid over them */
    uint32_t timed;   /* replays with GPU times and list-0 draws */
    double gpuMs;     /* list 0's and the pre-pass's GPU time over them */
    double gpuDraws;  /* their list-0 VU draws drawn */
    /* the same of the replays whose GPU times hold the waits for the walk
       (above), the walk taken out: used where timed is 0 */
    uint32_t waitTimed;
    double waitMs, waitDraws;
    double walkMs;    /* list 0's walk on the render thread over every replay */
    double walkDraws; /* list-0 VU draws drawn over every replay */
} RdOccPayWin;

/* a window's verdict */
enum { RD_OCC_PAY_V_NONE = 0, RD_OCC_PAY_V_COSTS, RD_OCC_PAY_V_EVEN, RD_OCC_PAY_V_PAYS };

/* a window's measure: the verdict, and cost, hidden, saving a replay */
typedef struct RdOccPayMeasure {
    int verdict;
    double cost, hidden, saving, gpuRate, walkRate;
    bool waits; /* gpuRate from the window's waitMs */
} RdOccPayMeasure;

/* what rd_occ_pay_window did (RESTORED: a stage's kept verdict, left out,
   taken again) */
enum { RD_OCC_PAY_SAME = 0, RD_OCC_PAY_LEFT_OUT, RD_OCC_PAY_BACK_ON, RD_OCC_PAY_RESTORED };

/* a stage's verdict kept for the run (RdOccPay.kept) */
typedef struct RdOccPayKept {
    bool leftOut;         /* left out (false: nothing kept, the test on) */
    bool due;             /* left out, its measure due: the test runs */
    bool look;            /* left out by the stage's own first windows, not looked at again yet */
    uint32_t since;       /* windows of play left out since its last measure */
    RdOccPayMeasure made; /* the measure it was made from (its last) */
} RdOccPayKept;

typedef struct RdOccPay {
    bool on;          /* the test runs (decided on, or a measure) */
    bool leftOut;     /* decided: left out in stage (on: a measure) */
    bool settled;     /* on: a window measured in stage kept it on */
    bool look;        /* left out by the stage's own first windows, not looked at again yet */
    int32_t stage;    /* the stage of the decision (-1 none yet) */
    uint32_t costly;  /* costly windows in a row (on) */
    uint32_t since;   /* windows in play left out since the last measure */
    uint32_t windows; /* windows seen, measured, the run */
    uint32_t measured;
    uint32_t leftOuts, backOns; /* changes the run */
    RdOccPayMeasure last;       /* the last measured window's */
    uint32_t restores;          /* kept verdicts taken again the run */
    uint32_t forgets;           /* rd_occ_pay_forget calls that forgot a verdict */
    /* each stage's verdict but the decision's (the decision's is the
       fields above; written to its row when the stage changes) */
    RdOccPayKept kept[RD_OCC_PAY_STAGES];
} RdOccPay;

/* the state at the run's start: on, no stage */
void rd_occ_pay_init(RdOccPay *p);
/* a window's measure (pure) */
RdOccPayMeasure rd_occ_pay_measure(const RdOccPayWin *w);
/* a window closed: the decision; on a change the line (without "rd: ")
   into line (cap bytes; may be NULL) */
int rd_occ_pay_window(RdOccPay *p, const RdOccPayWin *w, char *line, size_t cap);
/* the windows of a replay of stage are the stage's own: no measure has kept
   the test on there, or the first look after they left it out is due */
bool rd_occ_pay_first(const RdOccPay *p, int32_t stage);
/* the state for the 10 s line ("; occlusion test: ..."), the length */
size_t rd_occ_pay_state_text(const RdOccPay *p, char *out, size_t cap);
/* whether the test is left out in a replay of stage (the decision's stage
   or a kept verdict) */
bool rd_occ_pay_left_out_in(const RdOccPay *p, int32_t stage);
/* the measure's basis changed (why: what changed, a literal): every verdict
   forgotten, the decision on from 0; true (the line into line) when a stage
   was left out */
bool rd_occ_pay_forget(RdOccPay *p, const char *why, char *line, size_t cap);

/* ---------------------------------------------- the renderer's side
 * (rd_occ_pay_run.c) */
struct RdPerfRecord;
/* the game's step (window_perf_rank.c, the game's thread): play or not */
void rd_occ_pay_play(int play);
/* whether the game is in play now (any thread) */
bool rd__occ_pay_in_play(void);
/* whether the occlusion test runs in a replay of stage (the render
   thread, rd_vis.c hizCollect); rule: the replay is under the rule (else
   true) */
bool rd__occ_pay_runs(int32_t stage, bool rule);
/* a record popped into the block's window (rd_perf.c rd_perf_pop); the
   stage's own first windows are closed here */
void rd__occ_pay_add(const struct RdPerfRecord *r);
/* the block's end (rd_perf.c rd_perf_backend_text): the window closed, the
   decision taken (its line logged), the state's text at out + *at */
void rd__occ_pay_block(char *out, size_t cap, size_t *at);
/* the measure's basis changed (any thread; why a literal): every stage's
   verdict forgotten at the next block's end, that block's window not
   measured, the test run in every stage from the next replay.  Called
   where the scene's resolution (the targets' scale, the fallback when they
   do not fit), the preset or the anti-aliasing changes (rd_core.c
   rd_begin_frame), the scene's size (rd_reset_scene), a renderer is made
   (rd_core.c initCommon: rd_init at the start, a Graphics API switch, the
   device made again after a failed switch), the device is lost or the GPU
   reset after a hang (rd_ab_run.c) and an exact save state is loaded
   (rd_mesh.c rd_drop_vu_meshes) */
void rd__occ_pay_forget(const char *why);
/* the last decision line logged ("" none since the start or the last
   rd__occ_pay_set_forced(-1)): the tests' */
const char *rd__occ_pay_last_line(void);
/* a test's decision: 1 the test runs, 0 left out, -1 the rule's again
   (every count forgotten) */
void rd__occ_pay_set_forced(int runs);

#endif
