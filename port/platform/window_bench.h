/*
 * port/platform/window_bench.h
 *
 * A release candidate's bench, the window's side (docs/port/
 * ANDROID_DIAGNOSTICS.md, "The bench"; bench_plan.h decides which pictures
 * are kept, port/render/rd_bench_run.h runs them).  ICO_RC_TOOLS on Android
 * alone: the source and every call are inside "#if ICO_RC_TOOLS &&
 * defined(__ANDROID__)", the root CMakeLists.txt adds window_bench.c,
 * bench_plan.c and rd_bench_run.c to the program under
 * "if(ICO_RC_TOOLS AND ANDROID)" alone, and tools/check_rc_text.py
 * --selftest (the rc_tools_gate ctest) checks both.  And off even there
 * unless the build's WINDOW_BENCH_DEFAULT is 1 (a variant's define, as
 * window_capture.c's WINDOW_CAPTURE_DEFAULT).  window_host.c calls
 *   window_bench_start    where the Share a bug report row is installed
 *   window_bench_picture  for each replay's record (perf_drain)
 *   window_bench_pump     in the pump, beside share_report_pump: keeps an
 *                         armed frame, and runs the bench at the title
 *                         (the opening's frames) or at a pause (the paused
 *                         picture), holding the pump until it ends
 * All on the window's thread (the host loop's).
 */
#ifndef ICO_PLATFORM_WINDOW_BENCH_H
#define ICO_PLATFORM_WINDOW_BENCH_H

#ifndef ICO_RC_TOOLS
#define ICO_RC_TOOLS 0
#endif

#if ICO_RC_TOOLS && defined(__ANDROID__)
struct RdPerfRecord;

/* the start line, once a process */
void window_bench_start(void);
/* one replay's record: its plan, volume and frame, the opening or not */
void window_bench_picture(const struct RdPerfRecord *r);
/* the pump's turn: keep, or run (the bench holds the pump while it runs) */
void window_bench_pump(void);
#if ICO_DIAG179
/* Issue 179's test build (window_diag179.h): the three calls above go to it
   in place of the bench, and it runs its steps through this: the kept
   frames (bytes in memory) measured with the baseline and one switch
   (rd_bench_run.h RD_BENCH_SET_ONE, rd_bench_one_set before the call), the
   pump held as the bench holds it, the screen drawn by overlay while it
   runs (the bench's status words through window_bench_diag_status), the
   bench's poll first (a tap: RD_BENCH_SKIPPED; leaving: RD_BENCH_LEFT).
   The stop (RD_BENCH_*), out and the frames run filled. */
struct RdBenchKept;
struct RdBenchRunOut;
struct RdOverlayCtx;

typedef struct WindowBenchDiag {
    const char *where;    /* the log's words for the run */
    double frameBudgetMs; /* the timed blocks' time a frame */
    double picBudgetMs;   /* the picture check's time a frame */
    int picRounds;        /* the picture check's rounds at most */
    int k;                /* the timed replays a block (0: the bench's own) */
    int picOnly;          /* the picture check alone, no timed blocks */
    int rounds;           /* the base and variant blocks' rounds (0: 1) */
    double capMs;         /* the run's cap */
    void (*overlay)(const struct RdOverlayCtx *ctx, void *user);
    void *user;
} WindowBenchDiag;

int window_bench_diag_run(const struct RdBenchKept *kept, int n, const WindowBenchDiag *d,
                          struct RdBenchRunOut *out, int *framesRun);
/* the bench's status words now (the frame, the round) */
const char *window_bench_diag_status(void);
#endif
#endif

#endif /* ICO_PLATFORM_WINDOW_BENCH_H */
