/*
 * port/platform/pic_log.h
 *
 * Every picture of the last minutes (docs/port/REPORT_READING.md, "The
 * per-picture table").  The 10 s lines give a block's means; a report
 * could not say which pictures were slow, or why one was: its GPU time,
 * its wait before the GPU began it, a part of its CPU time, or a pacing
 * rule that held the picture after it.  A fixed ring of PIC_LOG_ROWS rows
 * keeps one row per picture drained from the renderer's records (its
 * hand-over, the pictures on the GPU then, its queued time, its CPU time
 * by the parts the replays line already measures, its GPU time, VU
 * triangles, draws and present interval) and one row per picture a pacing
 * rule held or left out (the rule named).  Every report (report.h
 * pictures.txt) and every capture zip with a log (dump_zip.h) takes the
 * ring as one table: a header naming the columns and their units, then
 * one line a row, oldest first.  tools/report_read.py reads it.
 *
 * The cost: the ring is static (PIC_LOG_ROWS rows of sizeof(PicRow): 768
 * KiB), a row is a few stores and one atomic store, no allocation, no lock
 * and no system call.  One thread writes (the game thread: the records'
 * drain and the pace); a reader on another thread (the dump worker, a
 * crash handler) takes each row by its sequence number and skips one the
 * writer was changing (pic_log_read).
 *
 * At 60 pictures a second the ring holds about 2 minutes 15 s; at 110
 * (uncapped) about 74 s, with the held rows taking their share.
 *
 * Pure (port/platform/test/pic_log_test.c); the window's instance and its
 * hooks are pic_log_live.c (pic_log_live.h).
 */
#ifndef ICO_PLATFORM_PIC_LOG_H
#define ICO_PLATFORM_PIC_LOG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PIC_LOG_ROWS 8192u /* a power of two */
/* a line of the table at most (the header's longest is under it) */
#define PIC_LOG_LINE_MAX 2048u

/* a row's kind (PicRow.kind, the table's letter) */
#define PIC_KIND_PRESENTED 'P' /* a picture presented */
#define PIC_KIND_KEEP 'K'      /* a keep frame's picture presented */
#define PIC_KIND_REPLAYED 'R'  /* replayed, not presented */
#define PIC_KIND_HELD 'H'      /* a further picture held: its frame already shown */
#define PIC_KIND_LEFT 'L'      /* a new frame not presented in its step */

/* the CPU columns (PicRow.cpuMs): the replay's whole CPU time, then its
   parts as the replays line has them (rd.h RdPerfRecord: totalMs,
   interpMs, waitMs, acquireMs, uploadMs, walkMs, bindMs, submitMs,
   presentMs, readbackMs, fenceWaitMs) */
enum {
    PIC_CPU_TOTAL = 0,
    PIC_CPU_INTERP,
    PIC_CPU_WAIT,
    PIC_CPU_ACQUIRE,
    PIC_CPU_UPLOAD,
    PIC_CPU_WALK,
    PIC_CPU_BIND,
    PIC_CPU_SUBMIT,
    PIC_CPU_PRESENT,
    PIC_CPU_READBACK,
    PIC_CPU_FENCE,
    PIC_CPU_PARTS
};

/* The pacing rule that held or left out a picture (PicRow.rule; the
   table's word, pic_rule_name).  The timer path's (window_present.c
   window_present_pace), each where its step ended without a present:
   LATE_SKIP and SLOW_SKIP pace_late_skip's (the step a whole period late,
   or the presents slow), FIFO_HOLD pace_fifo_hold's, NOT_IDLE the idle
   ask's (pace_rt_fill: the render thread not idle by the deadline),
   NEW_NOT_IDLE a new frame's wait for the render thread past the
   deadline, DEADLINE/SLOW/OFF_SCREEN/COST the guard's (the step's time
   gone, the presents slow, the window off the screen, the last present's
   cost past the deadline), STEP_* the step rule's (pace_policy.h
   PaceRtHold), ALLOWANCE the present allowance's (PaceBudget), GAP the
   frame rate cap's gap past the deadline, EVEN the even cadence's hold.
   Frame rate Original's gate (window_lines.c window_orig_gate,
   pace_original_gate): ORIG_LATE the step late, ORIG_BUSY_RENDER /
   _SLOT / _SUBMIT what was busy (rd.h rd_original_busy_by), ORIG_BUSY not
   known.  The vsync lock's (pace_policy.c pace_lock_vsync), per
   slot without a present: LOCK_LATE_SKIP, LOCK_ALLOWANCE, LOCK_BEHIND,
   LOCK_OFF_SCREEN, and LOCK_NOT_IDLE / LOCK_NEW_NOT_IDLE a further
   present and a new frame's left out with the render thread still on the
   picture before (rd_submit.h rd_present_left_out) */
enum {
    PIC_RULE_NONE = 0,
    PIC_RULE_LATE_SKIP,
    PIC_RULE_SLOW_SKIP,
    PIC_RULE_FIFO_HOLD,
    PIC_RULE_NOT_IDLE,
    PIC_RULE_NEW_NOT_IDLE,
    PIC_RULE_DEADLINE,
    PIC_RULE_SLOW,
    PIC_RULE_OFF_SCREEN,
    PIC_RULE_COST,
    PIC_RULE_STEP_LATE,
    PIC_RULE_STEP_OVERRUN,
    PIC_RULE_STEP_BEHIND,
    PIC_RULE_STEP_MISS,
    PIC_RULE_ALLOWANCE,
    PIC_RULE_GAP,
    PIC_RULE_EVEN,
    PIC_RULE_ORIG_LATE,
    PIC_RULE_ORIG_BUSY,
    PIC_RULE_LOCK_LATE_SKIP,
    PIC_RULE_LOCK_ALLOWANCE,
    PIC_RULE_LOCK_BEHIND,
    PIC_RULE_LOCK_OFF_SCREEN,
    PIC_RULE_ORIG_BUSY_RENDER,
    PIC_RULE_ORIG_BUSY_SLOT,
    PIC_RULE_ORIG_BUSY_SUBMIT,
    PIC_RULE_LOCK_NOT_IDLE,
    PIC_RULE_LOCK_NEW_NOT_IDLE,
    PIC_RULE_COUNT
};

/* A step that presented a picture and then ended by rule: a row only for
   the rules that held a picture the step had the time to make (the step
   rule's STEP_*, the present allowance), the case the table exists for
   (the Steam Deck's 60 to 30 a second: each step's new frame shown, every
   further picture held); not for the step's natural end (the deadline,
   the gap, the render thread busy to the deadline) */
bool pic_rule_after_present(int rule);

/* Frame rate Original's busy gate by what was busy (rd.h RD_BUSY_*, the
   same numbers: 1 the render thread's walk, 2 its slot ahead, 3 the submit
   thread; else not known): ORIG_BUSY_RENDER, _SLOT, _SUBMIT, ORIG_BUSY */
enum { PIC_BUSY_RENDER = 1, PIC_BUSY_SLOT = 2, PIC_BUSY_SUBMIT = 3 };

int pic_rule_orig_busy(int busyBy);

/* the scene column's words (window_scene.h SceneKind's order, one token
   each); PIC_SCENE_UNKNOWN '?' */
#define PIC_SCENE_KINDS 11
#define PIC_SCENE_UNKNOWN 255u
/* the stage column's value when no step has said it */
#define PIC_STAGE_UNKNOWN (-1)

typedef struct PicRow {
    double tMs;             /* the hand-over or the decision, ico_thread_now_ms's clock */
    uint32_t replay, frame; /* 0: none (H and L rows) */
    uint32_t tris, draws;   /* the VU triangles and the draws */
    float queuedMs;         /* first submit to the GPU's first stamp; queuedHow 0: not known */
    float cpuMs[PIC_CPU_PARTS];
    float gpuMs;       /* first stamp to last; < 0 not timed */
    float intervalMs;  /* the present return before to this one's; < 0 none */
    int16_t stage;     /* the game's stage number, -1 not known */
    uint8_t kind;      /* PIC_KIND_* */
    uint8_t scene;     /* SceneKind, PIC_SCENE_UNKNOWN */
    uint8_t rule;      /* PIC_RULE_* */
    uint8_t onGpu;     /* the pictures on the GPU at its hand-over to it, + 1; 0 not known */
    uint8_t queuedHow; /* 0 not known, 1 the calibrated clocks, 2 from the slot wait's end */
    uint8_t picture;   /* 1: a picture row (P, K, R), its CPU and draw columns known */
    uint32_t seq;      /* the row's number + 1 once written, 0 while it is written */
} PicRow;

typedef struct PicLog {
    PicRow rows[PIC_LOG_ROWS];
    uint32_t next;   /* the rows written (atomic) */
    double originMs; /* t_s = (tMs - originMs) / 1000 */
} PicLog;

/* Empty, t_s counted from originMs (the heartbeat's zero) */
void pic_log_reset(PicLog *L, double originMs);
/* A row (its seq set here); the writer's thread only */
void pic_log_add(PicLog *L, const PicRow *r);
/* The rows written so far (all the run's, not only those held) */
uint32_t pic_log_written(const PicLog *L);

const char *pic_rule_name(int rule);
const char *pic_scene_word(int scene);

/* One row's line (with its '\n'); the length, 0 when cap is too small */
size_t pic_log_row_text(const PicLog *L, const PicRow *r, char *out, size_t cap);

/* The table, read in parts (a zip entry's reads, report.c; a crash
   handler's: static data and snprintf only): the header's lines, then
   the rows held, oldest first.  Each call writes whole lines into buf
   (n at least PIC_LOG_LINE_MAX) and returns the length, 0 at the end.  A
   row the writer changed while it was read, or overwritten since the
   read began, is left out and counted in the last line. */
typedef struct PicLogCursor {
    uint32_t first, at, end; /* the rows' numbers: [first, end) */
    uint32_t header;         /* the header's next line */
    uint32_t skipped;        /* rows left out */
    bool done;
} PicLogCursor;

void pic_log_cursor_begin(const PicLog *L, PicLogCursor *c);
size_t pic_log_read(const PicLog *L, PicLogCursor *c, char *buf, size_t n);
/* The whole table into out (the dump worker's buffer); the length, cut at
   a whole line when cap is short */
size_t pic_log_text(const PicLog *L, char *out, size_t cap);

/* The 10 s line's rate clause (window_perf_rank.c, after the perf scene
   line's figures): the block's shown rate against the rate its pictures'
   times allow, and against the rate in force when one is known:
     "; rate: shown 47.3 a second, the pictures' times allow 68.0 (1000 /
      max(G 14.7 ms, C 13.9 ms)), the rate in force 60.0: 79 % of the
      lower <0.9"
   G the GPU's work a picture (< 0: no GPU times, "G not timed"), C the
   render thread's own CPU a picture, inForce 0 when not known.  With
   pictures between the game's frames (frameMs: the game frame's two step
   periods, 0 at Frame rate Original or not known) the CPU's part is the
   rate a pacing can reach: the step that closes a frame waits for the
   further picture's reads, so the game's steps (S, stepsMs: the frame's
   steps' CPU) and the pictures' reads run one after another, (frame - S) /
   C pictures a frame (docs/port/evidence/perf/PERF.md), not 1000 /
   C:
     "... allow 44.7 (the lower of 1000 / G 14.7 ms and the game's steps and
      the pictures' reads one after another, (33.4 - S 5.4 ms) / C 19.0 ms a
      frame of 33.4 ms), the rate in force 60.0: 99 % of the lower"
   Marked "<0.9" when the shown rate is under 0.9 of the lower of the rate
   in force and that (pic_rate_marked).  The length; "" when C and G are
   both unknown or 0 */
bool pic_rate_marked(double shownFps, double gpuMs, double cpuMs, double inForceFps, double frameMs,
                     double stepsMs);
/* What that compares the shown rate to: the lower of what the pictures'
   times allow and the rate in force (0: no times) */
double pic_rate_expected(double gpuMs, double cpuMs, double inForceFps, double frameMs,
                         double stepsMs);
size_t pic_rate_clause(double shownFps, double gpuMs, double cpuMs, double inForceFps,
                       double frameMs, double stepsMs, char *out, size_t cap);

/* The keep frames' clause after the rate clause, for a block with timed keep
   frames (a held picture: in a stage load the game presents the same picture
   at the rate asked, a few ms of GPU each, so the rate clause's G mixes them
   with the pictures drawn anew):
     "; keep frames: 99 of the 397 timed pictures, their GPU work 5.7 ms a
      picture; the pictures drawn anew 25.1 ms a picture (median 24.5 ms)"
   keepN of timedN timed pictures, keepMs their mean GPU work, drawnMs and
   drawnMedianMs the other pictures' mean and median (1 ms bins); "no
   picture drawn anew timed" when all were keep frames.  The length; ""
   without a timed keep frame (tools/phone_report.py rate reads it) */
size_t pic_keep_clause(unsigned keepN, unsigned timedN, double keepMs, double drawnMs,
                       double drawnMedianMs, char *out, size_t cap);

#endif /* ICO_PLATFORM_PIC_LOG_H */
