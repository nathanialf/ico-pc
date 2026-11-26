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
   pace_original_gate): ORIG_LATE the step late, ORIG_BUSY the render
   thread busy.  The vsync lock's (pace_policy.c pace_lock_vsync), per
   slot without a present: LOCK_LATE_SKIP, LOCK_ALLOWANCE, LOCK_BEHIND,
   LOCK_OFF_SCREEN */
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
    PIC_RULE_COUNT
};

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
   line's figures): the block's shown rate against what its pictures' CPU
   and GPU times allow, 1000 / max(G, C), and against the rate in force
   when one is known:
     "; rate: shown 47.3 a second, the pictures' times allow 68.0 (1000 /
      max(G 14.7 ms, C 13.9 ms)), the rate in force 60.0: 79 % of the
      lower <0.9"
   G the GPU's work a picture (< 0: no GPU times, "G not timed": the
   allowed rate is then 1000 / C), C the render thread's own CPU a
   picture, inForce 0 when not known.  Marked "<0.9" when the shown rate
   is under 0.9 of min(inForce, 1000 / max(G, C)) (pic_rate_marked).  The
   length; "" when C and G are both unknown or 0 */
bool pic_rate_marked(double shownFps, double gpuMs, double cpuMs, double inForceFps);
size_t pic_rate_clause(double shownFps, double gpuMs, double cpuMs, double inForceFps, char *out,
                       size_t cap);

#endif /* ICO_PLATFORM_PIC_LOG_H */
