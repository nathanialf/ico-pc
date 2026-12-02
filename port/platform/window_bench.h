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
#include <stddef.h>
#include <stdint.h>
struct RdPerfRecord;

/* the start line, once a process */
void window_bench_start(void);
/* one replay's record: its plan, volume and frame, the opening or not */
void window_bench_picture(const struct RdPerfRecord *r);
/* the pump's turn: keep, or run (the bench holds the pump while it runs) */
void window_bench_pump(void);

/* The remote's side (window_remote.h, docs/port/ANDROID_REMOTE.md): what
   the bench is doing and did, and the commands that keep a frame, run the
   bench and stop it.  A run started here is the bench's own run (its lines,
   its CSV, its cap). */
#define WINDOW_BENCH_ZIPS 8

typedef struct WindowBenchReport {
    int on;         /* the bench keeps and runs frames in this build */
    int running;    /* a run holds the pump now */
    char text[192]; /* the screen's words of the run now */
    int kept, held; /* frames kept this process, of them not run yet */
    int runs;       /* runs ended this process */
    /* the last run that ended */
    char where[48], ended[192], csv[96];
    int frames, framesRun, rows, variants, ran, picCompared, picDiffering;
    char rowsChosen[160]; /* the rows the run was given (bench-run ROWS), "all" for every row */
    double seconds;
    int zips;
    char zip[WINDOW_BENCH_ZIPS][64]; /* its pictures' zips, in the logs folder */
    /* every frame kept this process, in the order kept: its kind
       (bench_plan.h), the stage it was kept in, its number, and whether it
       is still held for the next run (0: run, or let go) */
    int nList;

    struct {
        int kind, stage, held;
        uint32_t number;
    } list[16];
} WindowBenchReport;

void window_bench_report(WindowBenchReport *out);
/* a run holds the pump now (1), the runs ended this process into *runs (the
   held frames' worst mode leaves out the pictures around a run) */
int window_bench_busy(int *runs);
/* the newest frame the renderer holds kept as kind (bench_plan.h): 1 kept,
   0 not (why says it) */
int window_bench_keep_now(int kind, char *why, size_t n);
/* a frame's bytes (an .rddump read from a file, malloc'd: the bench owns
   them from here, kept or not) kept as kind, its number the dump's own (its
   header's): 1 kept, 0 not */
int window_bench_keep_bytes(int kind, void *bytes, size_t len, char *why, size_t n);
/* bench-save: every frame held now and every frame kept from here (by
   itself or by a command, not one read from a file) also written to dir as
   <kind>-<frame>.rddump (the remote's kind names), through a temporary name
   and a rename, for the rest of the process.  The frames written now, or -1
   (why says it); later writes are said in the log */
int window_bench_save_to(const char *dir, char *why, size_t n);
/* the held frames run now ("by a command"): 1 run, 0 nothing held */
int window_bench_run_now(void);
/* the same with the rows the remote's bench-run chose (bench_rows.h; NULL or
   "all" every row): every kept frame runs the baseline and those rows alone,
   this run alone */
struct IcoBenchRows;
int window_bench_run_rows(const struct IcoBenchRows *rows);
/* a run in progress stops at its next poll, said with why */
void window_bench_stop(const char *why);
/* the remote drives the pad (1) or let go of it (0): while it drives, the
   bench runs nothing at the title or the pause by itself.  Once the remote
   keeps a frame (window_bench_keep_now, _bytes) the frames the bench kept by
   itself and had not run are let go, and it keeps and runs none by itself
   for the rest of the process: a remote run times the remote's frames
   alone */
void window_bench_remote_drives(int on);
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
