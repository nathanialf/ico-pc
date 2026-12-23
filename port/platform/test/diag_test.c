/*
 * port/platform/test/diag_test.c
 *
 * The diagnostics (diag_host.h), each case in a child process whose log is
 * then read back:
 *   - segv:     a game thread (fiber) dereferences NULL: exit 3, the log
 *               names the signal, the faulting address, the thread and its
 *               last kernel call, and lists stack candidates;
 *   - segvnote: the same with the activity note set (a pipeline build):
 *               "while: <note>" right after the CRASH line, and the
 *               graphics driver crash named, with no relaunch (the child
 *               never prepared one); segvcleared: a cleared note is not
 *               printed; segvworker: a batch of the start-up set's note
 *               and the fault on another OS thread (a worker compiling a
 *               pipeline, rhi_create_pipelines): the same report;
 *   - abort:    an assertion through ico_assert: exit 3 and the failure
 *               message in the report;
 *   - watchdog: a game thread spins without a kernel call, so the host loop
 *               never runs again: the watchdog (1 s) stops the run with
 *               exit 4, samples where the main thread is and dumps the
 *               threads, and the heartbeat reported "no progress" before;
 *   - progress: the Main tick stands still (a movie plays inside one) but
 *               the progress count moves for longer than the later limit:
 *               no fire; then both stop and the watchdog fires naming the
 *               movie, and the heartbeat printed the count and the
 *               start-up set's pipelines;
 *   - stall:    the tick stands still and nothing else moves: the later
 *               limit fires;
 *   - playchecks: in play the start-up checks run again inside one Main
 *               tick (a new SCENE size): each check begun, drawn in or
 *               ended is progress, 2.4 s of them pass a 1 s later limit;
 *               a silent check after them fires it;
 *   - present:  with an effects program set, a fake present of 4 s inside a
 *               2 s later limit (the tick stands still) does not fire (only
 *               the part above 1 s is excused); the stall after it does,
 *               2 s after the present ended; a long present before the first
 *               tick does not trip a 2 s first limit either; without the
 *               effects program a 2.5 s present fires inside it;
 *   - pump:     the main thread inside a wait the system holds (the
 *               window's event pump, ico_diag_os_wait_enter; issue 105) for
 *               3.5 s against a 1 s later limit (the player's 70 s against
 *               60 s, scaled): no fire; "has not returned for 1 s (the
 *               system is holding it: the game is not hung); waiting" once,
 *               then "returned after 3.5 s"; 0.4 s after it with the tick
 *               still standing (the next step has not run yet) no fire
 *               either; then the tick moves and the run ends with exit 0;
 *               pumphang: the same, then the game's own code stands still:
 *               the later limit fires 1 s after it, so the excuse does not
 *               leak into a game-side stall; pumpbound: a wait that never
 *               returns ends the run at the bound for one wait (3 s here,
 *               ico_diag_set_os_wait_limit; 600 s by default, which the
 *               watchdog's start line names) with the crash-style report;
 *               pumpearly, pumpoff: that bound (1 s) with no limit in
 *               force (the reporter before the limits, Android's start-up
 *               set; the watchdog off) does not end a 2.5 s wait;
 *   - lines:    milestones and logs reach the file at once;
 *   - activity: the start-up activity file (issue 93): written with each
 *               note while the start-up set is created (a batch's note,
 *               put back after the progress screen's own pipeline in the
 *               middle of it) and kept when the run just ends; the next start names it ("the previous run
 *               ended while"), deletes it and is lazy; a lazy run keeps its
 *               notes and a line between them, and keeps the file at a
 *               clean exit (the next start is lazy); a normal end of the
 *               set deletes it; the watchdog's mark (review 2 N5: a
 *               spinning child ended by the watchdog writes it, the next
 *               start reads it, says so and deletes it); the creation
 *               limit's stall mark (review
 *               finding 2) makes every start of its version take the plain
 *               VU entries, and a start of another version deletes it;
 *               a restart after a driver crash logs it but
 *               is not lazy; a file another version wrote is not lazy; a
 *               lazy run's clean exit is logged as such at the next start,
 *               not as an ended run; a file cut short after a write (the
 *               NUL padding) reads as the new note; the careful set: a full
 *               set's first end makes the next start careful for that start
 *               (its file "set: careful"), a careful set's lazy, the second
 *               end in a row writes pipeline_set = "lazy", a set stopped at
 *               its budget records as a lazy run for that start only, one
 *               stopped at the system's low-memory signal (onTrimMemory
 *               15, or 10 past the first batch) as a lazy run whose next
 *               start of the version is lazy, its own end inside a
 *               creation stepping from no set; the
 *               record path's vu_main_vs batch is the pre-pass's kind;
 *               Android's next start after a device loss: robust access for
 *               that start, the second loss in a row with it off (or in the
 *               robust start) writes gpu_robust = true, a start without a
 *               loss that did not run robust ends the row, the player's
 *               gpu_robust rules, a restart counts nothing;
 *   - loss:     the restart after a device loss (ico_diag_device_lost_restart)
 *               with the relaunch prepared and stubbed (no new process):
 *               lossstep, the first loss: the blend step, the restarted
 *               run's ICO_STARTUP_RETRY=blend:<backend> (which draws with
 *               the fixed-function blend, the value host_config.c exports
 *               ICO_RD_BLEND=fixed for), handed over at exit after the
 *               normal quit path's steps; lossbackend, the next loss on a
 *               build with D3D12: backend:d3d12; lossrobust, robust access
 *               off by the device's default: robust:<backend>; lossnone, no step left:
 *               0 (the window's box), nothing at exit; lossunprepared, no
 *               relaunch prepared: 0; lossfail, the relaunch fails: the box
 *               saying the game could not start itself again; losstrial,
 *               the renderer Options > Graphics > Apply switched to and not
 *               kept yet (ico_diag_set_backend_trial): 0, no relaunch;
 *               losskept, then kept (ico_diag_set_backend_choice): its step;
 *   - lossdump: the loss bisect's file steps (ico_diag_note_device_loss,
 *               ico_diag_loss_bisect) with the bisect stubbed: a loss
 *               noted on a run at the restart after a device loss (the
 *               relaunch stubbed) leaves "loss dump: <zip>" in the activity
 *               file through the run's end; the next start names it, runs
 *               the bisect once before the game and logs its line (a lost
 *               pass, a clean frame, a bisect that could not run) and
 *               deletes the file; a start ended inside the bisect leaves the
 *               bisect's note, and the start after names it, is not lazy and
 *               does not bisect again; a lazy run's loss keeps the lazy note
 *               beside the loss (the next start is lazy and bisects); a
 *               run killed after the loss still leaves it; a loss with no
 *               dump is named and not bisected; a loss from another version
 *               is named and not bisected;
 *   - bisect2:  the loss bisect's second level (ico_diag_loss_bisect2) with
 *               its step stubbed (actbisect2, ICO_TEST_BISECT2: a verdict a
 *               step, lost, clean, die (the run ends inside the step),
 *               noinit (its renderer did not start), notrun; past the list
 *               an oracle, draw ICO_TEST_BISECT2_D of 1,312 faults with
 *               every draw before it): the draw found and named with its
 *               verdict in 4 starts (at most 3 lost steps a start, then
 *               "step 5 waits for the next start"), the state file
 *               deleted; a start killed at step 3 continues at step 4 at the next (the step
 *               counted as killed); noinit stops the start and the step
 *               runs again at the next; the 16-step and 6-start bounds; draw 1 (every prefix step lost) found with its classes in 5 starts; the
 *               time budget; a state file that does not parse (garbage, a
 *               line too long, numbers out of range, a step out of order)
 *               or from another version is deleted;
 *   - hang:     the watchdog's GPU hang (ico_diag_set_gpu_hang) with the
 *               backend's progress faked as issue 123's run left it: the
 *               main thread inside a present, waiting for submission 263,
 *               the newest seen finished 262: the WATCHDOG block names the
 *               driver ("did not finish the picture (submission 263 has
 *               not finished after a 60 s wait)") and the wait, the
 *               heartbeat the wait, the dump stub runs before the report,
 *               the report says "the graphics driver stopped responding",
 *               the box is the device loss's (Linux), the activity file
 *               keeps the hang's own loss line ("loss dump (the driver
 *               hung): <zip>") and the next start counts the loss (ends
 *               file "loss 1"; Android's robust step) but does not bisect
 *               the dump; hangnodump: no dump, the hang's loss noted
 *               without one, still counted;
 *               hangnot: no wait in progress (the present call itself): a
 *               freeze as before, with the GPU's line and no loss;
 *   - slowdriver, slowlost, blockeddraw: issue 243, an OpenGL driver known to
 *               be slow and alive: the loss noted while a call stands goes
 *               into the activity file and out of it when the call comes
 *               back, and stays when the backend gave the device up; a first
 *               draw that never returns in the start ends the run as a
 *               graphics hang (the rule: diag_patience_test);
 *   - early:    the reporter started before the limits (Android's start):
 *               the first limit counts from ico_diag_start, not from the
 *               thread's start;
 *   - symbols:  the symbolizer (symmap.h) on a small GNU ld map of an ELF
 *               program (a wrapped function section, a static function in
 *               an object, an anchor that is not at the module's start), a
 *               Windows map excerpt (image base 0x140000000, a
 *               libX.a(obj.c.obj) object), an nm table, the same table
 *               gzip-compressed (larger than inflate's 32 KB window), and a
 *               map without the anchor; then the segv and watchdog cases'
 *               symbol lines from diag_test's own link map (diag_test.map,
 *               linked beside it): sched.c's functions named, the test's
 *               static functions as its object's;
 *   - report:   the segv and watchdog cases write logs/report-<stamp>.zip
 *               (report.h), read back with miniz: report.txt names the end,
 *               the summary line (longer than a log line, whole in the
 *               summary and in the log's lines), the report block with its
 *               symbol lines,
 *               and ico-pc.log is the log; the crash's report.txt is
 *               written to diag_test_report.txt (an example); the prune
 *               keeps the newest 5;
 *   - limited:  ico_log_limited: 250 calls write the first 8 and the 100th
 *               and 200th, the 8th saying so, and the end summary counts
 *               250 (10 written); ico_log_limited_n with SDL's error
 *               bounds (64, 1000) writes the first 64, the 64th saying so.
 * POSIX only (fork); elsewhere it reports skipped (77).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <eekernel.h>
#include "diag_host.h"
#include "gpu_hang.h"
#include "memory_floor.h"
#include "miniz.h"
#include "rd_bisect_plan.h"
#include "report.h"
#include "sched.h"
#include "set_size.h"
#include "startup_retry.h"
#include "symmap.h"

#if defined(_WIN32)
/* windows.h clashes with eekernel.h's thread calls: the one call needed */
__declspec(dllimport) void __stdcall RaiseException(unsigned long code, unsigned long flags,
                                                    unsigned long n,
                                                    const unsigned long long *args);
#else

#include <dirent.h>
#include <pthread.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#endif

void ico_assert(const char *file, int line, const char *failedexpr);

static int fails;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

static unsigned int fake_ticks;

static unsigned int fake_vsyncs;

static volatile int spin_forever = 1;

static unsigned int get_ticks(void)
{
    return fake_ticks;
}

static unsigned int get_vsyncs(void)
{
    return fake_vsyncs;
}

static void status(char *out, size_t size)
{
    snprintf(out, size, "vsync %u, tick %u", fake_vsyncs, fake_ticks);
}

static void exit_hook(const char *reason)
{
    ico_diag_log("test: exit hook (%s)", reason);
}

static int sema;

/* the store to NULL is the point: UBSan (the asan preset) must let it
   fault so the crash report is what is tested */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((no_sanitize("undefined")))
#endif
static void segv_thread(void *arg)
{
    volatile int *p = (volatile int *)arg;
    ico_diag_milestone("segv thread runs");
    PollSema(sema);
    *p = 1; /* NULL */
}

/* the start-up set's batch note (port/render/rd_pipeline.c
   rd_precreate_pipelines) */
#define BATCH_NOTE                                                                                 \
    "creating pipelines 1-4 of 9: program 5 blend 1 vs 4 fs 5 fmt 1/8 msaa 0 dst 0 to program 6 "  \
    "blend 1 vs 7 fs 19 fmt 1/8 msaa 0 dst 0"

/* an older version's batch of the VU vertex shaders' extended variants
   (issue 107; its keyWords " ext 1", batchModules): the retired kind, now
   an end of the pipelines' kind; and one of the plain ones */
#define VU_EXT_NOTE                                                                                \
    "creating pipelines 329-360 of 702: program 0 blend 12 vs 4 fs 5 fmt 1/8 msaa 0 dst 0 ext 1 "  \
    "to program 0 blend 4 vs 4 fs 19 fmt 1/8 msaa 0 dst 0 ext 1; vertex vu_prelit_vs 50325 "       \
    "words; largest fragment vu_texa_ps 21000 words"
/* a VU batch's compile-time lines (rd.h rd_set_batch_fn) */
#define VU_TIMES_1                                                                                 \
    "VU batch 300-331 of 702 (plain, compiler E031.41.03.47): 32 pipelines 0.20-0.90 s, mean "     \
    "0.41 s, 3.2 s on 4 threads; vu_prelit_plain_vs 22392 words 4100 instructions: 32 x "          \
    "0.20-0.90 s mean 0.41 s"
#define VU_TIMES_2                                                                                 \
    "VU batch 332-340 of 702 (plain, compiler E031.41.03.47): 9 pipelines 0.30-1.10 s, mean "      \
    "0.52 s, 1.4 s on 4 threads; vu_lit_plain_vs 23305 words 4300 instructions: 9 x 0.30-1.10 "    \
    "s mean 0.52 s"
/* a batch of the VU vertex pre-pass's entries and the triangle stage's
   plain variant (rd_pipeline.c keyWords " pre", batchModules) */
#define VU_PRE_NOTE                                                                                \
    "creating pipelines 297-328 of 702: program 0 blend 0 vs 31 fs 41 fmt 3/0 msaa 0 dst 0 pre "   \
    "to program 0 blend 4 vs 30 fs 19 fmt 1/8 msaa 0 dst 0 ext 0; vertex vu_prelit_pre_vs 1820 "   \
    "words, vu_tri_plain_vs 19519 words; largest fragment vu_texa_ps 21000 words"
/* a batch of the pre-pass's record stored by the vertex shaders
   (rd_pipeline.c keyVsName names the store builds): the pre-pass's kind,
   with the targets' rung first (startup_retry_note_has_vu_store) */
#define VU_STORE_NOTE                                                                              \
    "creating pipelines 297-310 of 730: program 0 blend 0 vs 31 fs 41 fmt 0/0 msaa 0 dst 0 pre "   \
    "to program 0 blend 0 vs 38 fs 41 fmt 0/0 msaa 0 dst 0 pre; vertex "                           \
    "vu_prelit_batch_store_pre_vs 2000 words; largest fragment vu_pre_ps 300 words"
/* a batch of the record path's drawing shaders (rd_pipeline.c
   batchModules: vu_main_vs, made only with the pre-pass): the pre-pass's
   kind */
#define VU_MAIN_NOTE                                                                               \
    "creating pipelines 201-208 of 220: program 0 blend 12 vs 41 fs 5 fmt 1/8 msaa 0 dst 0 to "    \
    "program 0 blend 4 vs 41 fs 19 fmt 1/8 msaa 0 dst 0; vertex vu_main_vs 20000 words (4000 "     \
    "instructions); largest fragment vu_texa_ps 11666 words; compiler E031.41.03.47"
/* the skin check's start-up probe compiling its pipelines
   (rd_vu_skin_selftest.c): neither the pre-pass's kind nor the set's */
#define SKIN_PROBE_NOTE                                                                            \
    "creating pipeline rd vu skin probe (the VU skin check's start-up probe: its three pipelines)"
#define VU_PLAIN_NOTE                                                                              \
    "creating pipelines 297-328 of 702: program 0 blend 12 vs 4 fs 5 fmt 1/8 msaa 0 dst 0 ext 0 "  \
    "to program 0 blend 4 vs 4 fs 19 fmt 1/8 msaa 0 dst 0 ext 0; vertex vu_prelit_plain_vs "       \
    "22392 words; largest fragment vu_texa_ps 21000 words"

/* issues 93 and 107: a batch of the set's 2D half (v0.7.7 ended inside one
   on both Adreno 740 devices) and a finished one's line with the memory and
   the pipeline cache's size (rd_pipeline.c batchTimes), and a lazy batch's
   line (rd_pipelines_lazy) */
#define NOTE_2D                                                                                    \
    "creating pipelines 193-224 of 527: program 3 blend 0 vs 1 fs 7 fmt 1/8 msaa 0 dst 0 to "      \
    "program 9 blend 2 vs 1 fs 7 fmt 1/0 msaa 0 dst 0; vertex sprite_vs 900 words (210 "           \
    "instructions); largest fragment font_sheet_ps 70444 words"
#define TIMES_2D                                                                                   \
    "2D batch 161-192 of 527 (compiler E031.41.03.47): 32 pipelines 0.02-0.21 s, mean 0.08 s, "    \
    "0.9 s on 8 threads; memory 185 MB (most 194 MB), pipeline cache 3104 KB; slowest 0.21 s "     \
    "program 3 blend 0 vs 1 fs 7 fmt 1/8 msaa 0 dst 0 (sprite_vs 900 words + font_sheet_ps "       \
    "70444 words)"
#define TIMES_LAZY                                                                                 \
    "lazy batch 3, pipelines 41-57 of this run (compiler E031.41.03.47): 17 pipelines "            \
    "0.02-0.61 s, mean 0.14 s, over 1.8 s; memory 210 MB (most 214 MB), pipeline cache 3104 "      \
    "KB; slowest 0.61 s program 3 blend 0 vs 1 fs 7 fmt 1/8 msaa 0 dst 0 (sprite_vs 900 words + "  \
    "font_sheet_ps 70444 words)"

#if !defined(_WIN32)
/* an OS thread that is not a game thread faults, as a worker inside the
   graphics driver's pipeline compile would */
static void *segv_worker(void *arg)
{
    volatile int *p = (volatile int *)arg;
    ico_diag_milestone("segv worker runs");
    *p = 1; /* an unmapped address */
    return NULL;
}
#endif

static void abort_thread(void *arg)
{
    (void)arg;
    ico_assert("diag_test.c", 42, "the test fails here");
}

static void spin_thread(void *arg)
{
    (void)arg;
    SleepThread(); /* a note, then woken */
    while (spin_forever) {}
}

/* the child's own pace, on its main thread (POSIX only runs the children).
   The watchdog's sample signals this thread and cuts a sleep short, so it
   sleeps again until the time has passed. */
static void pause_ms(unsigned int ms)
{
#if defined(_WIN32)
    (void)ms;
#else
    const double end = ico_diag_uptime() + ms / 1000.0;
    double now;
    while ((now = ico_diag_uptime()) < end) {
        usleep((useconds_t)((end - now) * 1e6) + 1u);
    }
#endif
}

/* A movie's shape (progress != 0): ticks stopped at 1, progress noted
   every 50 ms for 2.5 s against a 1 s later limit, then nothing until the
   watchdog ends the run (exit 4) or 5 s pass (exit 0: it never fired).
   Without progress, only the stopped tick. */
static void progress_child(int progress)
{
    int i;
    fake_ticks = 1;
    ico_diag_start(0, 1);
    if (progress) {
        ico_diag_set_movie(1);
        /* the start-up set's count in the heartbeat */
        ico_diag_set_pipelines(12, 527, 1310);
        /* the batch in flight, repeated by the heartbeat (issue 107) */
        ico_diag_set_activity(VU_EXT_NOTE);
    }
    for (i = 0; progress && i < 50; i++) {
        pause_ms(50);
        ico_diag_note_progress();
    }
    if (progress) {
        ico_diag_log("test: progress kept it alive (%u)", ico_diag_progress());
    }
    pause_ms(5000);
    exit(0);
}

/* In play (no switch), a new SCENE size's checks run again inside one
   Main tick (issue 243's question from issue 248): ticks stopped at 1, a
   1 s later limit, three checks for 2.4 s in all, each begun, a picture
   every 0.4 s inside and ended (ico_diag_switch_check): no fire; then a
   check that begins and stays silent: the later limit fires naming the
   tick, as for any stall */
static void play_checks_child(void)
{
    static const char *const names[] = {"shadow count", "mblur", "tail depth"};
    fake_ticks = 1;
    ico_diag_start(0, 1);
    for (int c = 0; c < 3; c++) {
        ico_diag_switch_check(ICO_DIAG_CHECK_BEGIN, names[c]);
        pause_ms(400);
        ico_diag_switch_check(ICO_DIAG_CHECK_PICTURE, names[c]);
        pause_ms(400);
        ico_diag_switch_check(ICO_DIAG_CHECK_END, names[c]);
    }
    ico_diag_log("test: the checks kept it alive (progress %u)", ico_diag_progress());
    ico_diag_switch_check(ICO_DIAG_CHECK_BEGIN, "fog");
    pause_ms(5000);
    exit(0);
}

/* The renderer's switch (Options > Graphics > Apply), with diag_test
   --switch (ctest diag_switch):
   "step": stderr as the window build has it on Windows (the log, fully
   buffered: host_config.c), a buffered line, the step (ico_diag_step), a
   second buffered line, then a stub step that never returns; the parent
   kills the child, and the log must hold the first line, then the step's,
   and not the second (the buffer a kill loses);
   "switchhang": the switch's watch (2 s) on, a step, then nothing moves:
   the watchdog ends the run naming the switch and the step, the main
   thread's stack sampled, and not by the game's own later limit (1 s);
   "switchok": the same watch while shaders and pipelines are made
   (ico_diag_switch_progress) for 4 s, past both limits: no end; the watch
   ended, the run exits 0.  The shaders as the start-up set the window's
   made hook reports (ico_diag_shader_set: 16 planned, a pipeline's call in
   between with the same count, the set's end with total 0) and then the
   pipeline set's step: the log holds the progress phases' lines in order,
   the set's first, its three quarters, its end, the pipeline set, and no
   line for the shaders between the quarters.
   "switchchecks" (issue 248): under one step line, three start-up checks
   (ico_diag_switch_check), 3.9 s in all against the watch's 2 s: the
   first and the last draw nothing for 1.2 s (their begin and end alone
   move the watch), the middle one begins a picture every 0.5 s; no end,
   and the line that the checks ran past half the limit, once;
   "switchcheckhang": the same step, a check that ends, then one that
   begins a picture and is then silent: the watch ends the run naming the
   step, and the line before the report counts the check ended and the
   picture since the step and names the silent check. */
static void switch_checks(int hang)
{
    int i;
    ico_diag_step("window: switch to opengl: the fog self-test");
    if (hang) {
        ico_diag_switch_check(ICO_DIAG_CHECK_BEGIN, "shadow count");
        pause_ms(300);
        ico_diag_switch_check(ICO_DIAG_CHECK_END, "shadow count");
        ico_diag_switch_check(ICO_DIAG_CHECK_BEGIN, "a1x forms");
        ico_diag_switch_check(ICO_DIAG_CHECK_PICTURE, "a1x forms");
        pause_ms(10000);
        exit(0);
    }
    ico_diag_switch_check(ICO_DIAG_CHECK_BEGIN, "shadow count");
    pause_ms(1200);
    ico_diag_switch_check(ICO_DIAG_CHECK_END, "shadow count");
    ico_diag_switch_check(ICO_DIAG_CHECK_BEGIN, "paste");
    for (i = 0; i < 3; i++) {
        pause_ms(500);
        ico_diag_switch_check(ICO_DIAG_CHECK_PICTURE, "paste");
    }
    ico_diag_switch_check(ICO_DIAG_CHECK_END, "paste");
    ico_diag_switch_check(ICO_DIAG_CHECK_BEGIN, "a1x forms");
    pause_ms(1200);
    ico_diag_switch_check(ICO_DIAG_CHECK_END, "a1x forms");
    ico_diag_step("window: switch to opengl: the rate card");
    ico_diag_watchdog_switch(0, NULL);
    ico_diag_log("test: switch done");
    pause_ms(300);
    exit(0);
}

static void switch_child(const char *mode, const char *log)
{
    int i;
    if (strcmp(mode, "step") == 0) {
        if (freopen(log, "a", stderr) == NULL) {
            exit(2);
        }
        setvbuf(stderr, NULL, _IOFBF, 64 * 1024);
        fprintf(stderr, "window: a buffered line before the step\n");
        ico_diag_step("window: switch to opengl: a stub step that never returns");
        fprintf(stderr, "window: a buffered line after the step\n");
        for (;;) {
            pause_ms(1000);
        }
    }
    fake_ticks = 1;
    ico_diag_start(0, 1);
    ico_diag_watchdog_switch(2, "switching the renderer from vulkan to opengl (test)");
    if (strcmp(mode, "switchhang") == 0) {
        ico_diag_step("window: switch to opengl: a stub step that never returns");
        pause_ms(10000);
        exit(0);
    }
    if (strcmp(mode, "switchchecks") == 0 || strcmp(mode, "switchcheckhang") == 0) {
        switch_checks(strcmp(mode, "switchcheckhang") == 0);
    }
    ico_diag_step("window: switch to opengl: starting the renderer (the device and its shaders)");
    for (i = 0; i < 16; i++) {
        pause_ms(250);
        ico_diag_switch_progress();
        ico_diag_shader_set((unsigned)i + 1u, 16u, 0.25 * (i + 1));
        /* a pipeline made: the same count again, no line */
        ico_diag_shader_set((unsigned)i + 1u, 16u, 0.25 * (i + 1));
    }
    ico_diag_shader_set(0u, 0u, 4.0);
    ico_diag_shader_set(0u, 0u, 4.1); /* after the end: nothing more */
    ico_diag_step("window: switch to opengl: the pipeline set");
    ico_diag_watchdog_switch(0, NULL);
    ico_diag_log("test: switch done");
    pause_ms(300);
    exit(0);
}

/* A present (ico_diag_present_enter/leave) against a limit.
   effects != 0: an effects program is set; a 4 s present against a 2 s limit
   (3 s of it excused). first != 0: the first limit, before any tick; the run
   must end with exit 0. Otherwise the later limit: it must not fire inside
   the present and must after it.
   effects == 0: a 2.5 s present against a 1 s later limit; nothing is
   excused, so the watchdog fires inside it. */
static void present_child(int first, int effects)
{
    const unsigned int lim = effects ? 2 : 1;
    fake_ticks = first ? 0 : 1;
    ico_diag_set_effects_program(effects);
    ico_diag_start(first ? lim : 0, first ? 0 : lim);
    ico_diag_present_enter();
    pause_ms(effects ? 4000 : 2500);
    ico_diag_present_leave();
    ico_diag_log("test: present done");
    if (first) {
        pause_ms(300);
        exit(0);
    }
    pause_ms(5000);
    exit(0);
}

/* The window's event pump held by the system (issue 105), scaled: 3.5 s
   inside ico_diag_os_wait_enter against a 1 s later limit, then 0.4 s
   with the tick still standing (the step after the pump has not run yet),
   then a tick. mode "pump": exit 0 after it; "pumphang": the game's code
   then stands still until the watchdog ends the run; "pumpbound": the
   bound for one wait is 3 s and the wait never returns (6 s). */
/* the window's description of the wait (pump_watch_describe there) */
static void pump_describe(char *out, size_t size)
{
    snprintf(out, size, "in the test's pump, handling WM_TEST(0x0400)");
}

static void pump_child(const char *mode)
{
    const int bound = strcmp(mode, "pumpbound") == 0;
    if (strcmp(mode, "pumpearly") == 0 || strcmp(mode, "pumpoff") == 0) {
        /* the bound (1 s here) with no limit in force: Android's reporter
           before the game (the start-up set's progress pump), or the
           watchdog off; a 2.5 s wait does not end the run */
        ico_diag_set_os_wait_limit(1);
        if (strcmp(mode, "pumpearly") == 0) {
            ico_diag_start_reporter();
        } else {
            ico_diag_start(0, 0);
        }
        ico_diag_os_wait_enter("the window's event pump");
        pause_ms(2500);
        ico_diag_os_wait_leave();
        ico_diag_log("test: pump returned");
        exit(0);
    }
    fake_ticks = 1;
    if (bound) {
        ico_diag_set_os_wait_limit(3);
    }
    ico_diag_set_os_wait_describe(pump_describe);
    ico_diag_start(0, 1);
    ico_diag_os_wait_enter("the window's event pump");
    pause_ms(bound ? 6000 : 3500);
    ico_diag_os_wait_leave();
    ico_diag_log("test: pump returned");
    pause_ms(400);
    fake_ticks++;
    pause_ms(500);
    fake_ticks++;
    ico_diag_log("test: game resumed");
    if (strcmp(mode, "pumphang") == 0) {
        pause_ms(5000);
    }
    exit(0);
}

/* a child's end without the clean-up, as a killed process ends */
#if defined(_WIN32)
#define child_quit(c) exit(c)
#else
#define child_quit(c) _exit(c)
#endif

/* the activity file beside the log */
static void act_path(char *out, size_t size, const char *log)
{
    snprintf(out, size, "%s.act", log);
}

/* the loss bisect, stubbed (ICO_TEST_BISECT: lost, clean, die, or a
   bisect that could not run) */
static int bisect_stub(const char *zip, char *line, size_t size, void *user)
{
    const char *how = getenv("ICO_TEST_BISECT");
    (void)user;
    ico_diag_log("test: bisect stub given %s", zip);
    if (how != NULL && strcmp(how, "die") == 0) {
        _exit(0); /* the device or the system ends the run inside it */
    }
    if (how != NULL && strcmp(how, "lost") == 0) {
        snprintf(line, size,
                 "pass 12 of 61, list 3, pipeline 409 (vs 7 fs 5 dst 0), pass colour "
                 "4 (640x448), 14 draws");
        return ICO_DIAG_BISECT_LOST;
    }
    if (how != NULL && strcmp(how, "clean") == 0) {
        snprintf(line, size, "the whole frame (61 passes) ran without losing the device");
        return ICO_DIAG_BISECT_CLEAN;
    }
    snprintf(line, size, "the renderer did not start");
    return ICO_DIAG_BISECT_NOT_RUN;
}

/* the second level's step, stubbed (diag_host.h IcoBisect2StepFn) */
static int bisect2_stub(const char *zip, uint32_t pass, uint32_t number, const RdBisectStep *st,
                        RdBisectKey *key, char *note, size_t size, double *ms, void *user)
{
    const char *list = getenv("ICO_TEST_BISECT2");
    const char *d = getenv("ICO_TEST_BISECT2_D");
    const char *msv = getenv("ICO_TEST_BISECT2_MS");
    const uint32_t D = d != NULL ? (uint32_t)atoi(d) : 731u;
    char how[16] = "";
    uint32_t k = 1;
    (void)user;
    (void)pass;
    /* the number-th word of the list */
    for (const char *p = list != NULL ? list : ""; *p != '\0'; k++) {
        size_t n = strcspn(p, ",");
        if (k == number && n < sizeof how) {
            memcpy(how, p, n);
            how[n] = '\0';
        }
        p += n;
        p += *p == ',';
    }
    ico_diag_log("test: bisect2 step %u given %s", (unsigned)number, zip);
    *ms = msv != NULL ? atof(msv) : 600.0;
    key->valid = 1;
    key->vu = 1;
    key->vs = 5;
    key->clip = 0;
    key->skinned = 0;
    key->tex = 65537;
    snprintf(note, size, "list 0 command %u, mesh st26a_p1, vs 5 fs 5", (unsigned)st->drawLast);
    if (strcmp(how, "die") == 0) {
        _exit(0); /* the device or the system ends the run inside the step */
    }
    if (strcmp(how, "noinit") == 0) {
        return ICO_DIAG_BISECT2_NOINIT;
    }
    if (strcmp(how, "notrun") == 0) {
        return ICO_DIAG_BISECT2_NOT_RUN;
    }
    if (strcmp(how, "lost") == 0) {
        return ICO_DIAG_BISECT2_LOST;
    }
    if (strcmp(how, "clean") == 0) {
        return ICO_DIAG_BISECT2_CLEAN;
    }
    /* the oracle: masked, alone and the classes lose too */
    if (st->kind == RD_BISECT_STEP_PREFIX || st->kind == RD_BISECT_STEP_AGAIN) {
        return st->drawLast >= D ? ICO_DIAG_BISECT2_LOST : ICO_DIAG_BISECT2_CLEAN;
    }
    return ICO_DIAG_BISECT2_LOST;
}

/* window_host.c pipeline_set_persist_lazy, stubbed: the config write
   logged; ICO_TEST_PERSIST_FAIL makes it fail */
static int persist_lazy_stub(void)
{
    ico_diag_log("test: config write dev.pipeline_set = lazy");
    return getenv("ICO_TEST_PERSIST_FAIL") != NULL ? -1 : 0;
}

/* window_host.c gpu_robust_persist, stubbed the same way */
static int persist_robust_stub(void)
{
    ico_diag_log("test: config write dev.gpu_robust = true");
    return getenv("ICO_TEST_PERSIST_FAIL") != NULL ? -1 : 0;
}

/* window_host.c vu_prepass_persist, stubbed the same way */
static int persist_pre_stub(void)
{
    ico_diag_log("test: config write dev.vu_prepass = false");
    return getenv("ICO_TEST_PERSIST_FAIL") != NULL ? -1 : 0;
}

/* window_host.c vu_record_persist, stubbed the same way */
static int persist_record_stub(void)
{
    ico_diag_log("test: config write dev.vu_record = targets");
    return getenv("ICO_TEST_PERSIST_FAIL") != NULL ? -1 : 0;
}

/* The run after the policy (ICO_TEST_THEN): "die" ends it without a word
   inside a pipeline, "between" between two creations of a lazy run
   ("betweenbg": there in the background), "clean" ends it cleanly (a lazy
   run's exit, or the set finished), "cleanvupre" the set finished after a
   batch of the vertex pre-pass, "budget" the careful set stopped at its
   memory budget and the run then ended inside a first-use pipeline
   ("budgetclean": exited cleanly), "lowmem" the set stopped at the
   system's low-memory signal (issue 128: onTrimMemory 15 past the first
   batch, the set's loop asking ico_diag_low_memory_stop as rd_pipeline.c
   does) and the run then ended between two first-use pipelines
   ("lowmemdie": inside one, "lowmemclean": exited cleanly); unset: no run
   (the file stays deleted).
   The set is the careful one when the policy says so or the device table
   would (ICO_TEST_TABLE_CAREFUL), as window_host.c makes it */
static void pipeset_then(int set)
{
    const char *then = getenv("ICO_TEST_THEN");
    const int lazy = (set >= ICO_DIAG_PIPESET_LAZY_FILE && set <= ICO_DIAG_PIPESET_LAZY_ONCE) ||
                     set == ICO_DIAG_PIPESET_LAZY_LOW_MEMORY;
    const int careful =
        !lazy && (set == ICO_DIAG_PIPESET_CAREFUL_ONCE || set == ICO_DIAG_PIPESET_CAREFUL_SETTING ||
                  getenv("ICO_TEST_TABLE_CAREFUL") != NULL);
    if (then == NULL) {
        return;
    }
    if (careful) {
        ico_diag_startup_activity_careful(1);
    }
    ico_diag_startup_activity_record(lazy ? ICO_DIAG_ACTIVITY_LAZY : ICO_DIAG_ACTIVITY_STARTUP);
    if (strcmp(then, "die") == 0) {
        ico_diag_set_activity(lazy ? "creating pipeline fog test" : NOTE_2D);
        _exit(0);
    } else if (strcmp(then, "between") == 0 || strcmp(then, "betweenbg") == 0) {
        ico_diag_set_activity("creating pipeline fog test");
        ico_diag_clear_activity();
        if (strcmp(then, "betweenbg") == 0) {
            ico_diag_startup_activity_background(1);
        }
        _exit(0);
    } else if (strcmp(then, "budget") == 0 || strcmp(then, "budgetclean") == 0) {
        /* rd_precreate_pipelines stopped the set (rd_pipelines_lazy), the
           window's budget_stop, then the frames' first-use pipelines */
        ico_diag_set_activity(NOTE_2D);
        ico_diag_startup_activity_budget_stop();
        /* the window's resume part (issue 123): not for a stop for this
           start only */
        ico_diag_log(
            "test: resume part %d",
            ico_diag_startup_set_resume_part(
                "; resume at pipeline 144 of 568, batches of 8, stop 1, 2026-11-09 20:45"));
        ico_diag_set_activity("creating pipeline fog test");
        if (strcmp(then, "budget") == 0) {
            _exit(0);
        }
        ico_diag_clear_activity();
        ico_diag_startup_activity_exit();
        return;
    } else if (strncmp(then, "lowmem", 6) == 0) {
        char why[48] = "";
        int stop;
        ico_diag_set_pipelines(144, 568, 70);
        ico_diag_set_activity(NOTE_2D);
        ico_diag_note_low_memory(15);
        ico_diag_startup_activity_poll();
        /* the set's loop after the batch (rd_pipeline.c createKeys) */
        stop = ico_diag_low_memory_stop(why, sizeof why);
        ico_diag_log("test: low memory stop %d (%s)", stop, why);
        ico_diag_set_pipelines(0, 0, 0);
        ico_diag_startup_activity_budget_stop();
        /* the window's resume part (issue 123, window_pipe_finish.c):
           where the set stopped, for the next start */
        ico_diag_log(
            "test: resume part %d",
            ico_diag_startup_set_resume_part(
                "; resume at pipeline 144 of 568, batches of 8, stop 1, 2026-11-09 20:45"));
        ico_diag_set_activity("creating pipeline fog test");
        if (strcmp(then, "lowmemdie") == 0) {
            _exit(0);
        }
        ico_diag_clear_activity();
        if (strcmp(then, "lowmem") == 0) {
            _exit(0);
        }
        ico_diag_startup_activity_exit();
        return;
    } else if (strcmp(then, "setsize") == 0) {
        /* issue 215: the set's size rule stopped the set (set_size.h: the
           issue 215 handheld's start, 15 MB a 2D pipeline from 7249 MB with
           the floor 1915 MB, as the window feeds it before each batch):
           not a low-memory stop, so for this start only; the window's
           budget_stop and resume part, then a clean exit */
        static SetSizeRun run;
        static const long freeMb[] = {7249, 7129, 7009, 6889};
        char line[SET_SIZE_LINE_MAX];
        unsigned m = 0, b;
        set_size_begin(&run, 7249, 1915);
        for (b = 0; b < 4u; b++) {
            SetSizeAsk a;
            memset(&a, 0, sizeof a);
            a.freeMb = freeMb[b];
            a.made[0] = b * 8u;
            a.left[0] = 442u - b * 8u;
            a.left[1] = 242u;
            a.needMb = 32;
            a.place = b * 8u;
            a.total = 684u;
            m = set_size_ask(&run, &a, line, sizeof line, NULL, 0);
        }
        ico_diag_log("test: set size stop %u at pipeline %u", m, run.placeAtStop[0] + 1u);
        ico_diag_set_activity(NOTE_2D);
        ico_diag_startup_activity_budget_stop();
        ico_diag_log("test: resume part %d",
                     ico_diag_startup_set_resume_part(
                         "; resume at pipeline 25 of 684, batches of 8, stop 1, 2026-11-16 20:55"));
        ico_diag_set_activity("creating pipeline fog test");
        ico_diag_clear_activity();
        ico_diag_startup_activity_exit();
        return;
    } else if (strcmp(then, "cleanvupre") == 0) {
        ico_diag_set_activity(VU_PRE_NOTE);
    } else if (lazy) {
        ico_diag_set_activity("creating pipeline fog test");
        ico_diag_clear_activity();
    }
    if (lazy) {
        ico_diag_startup_activity_exit();
    } else {
        ico_diag_startup_activity_record(0);
    }
}

/* The start-up activity file's steps, each ending as a killed process
   would (_exit: no clean-up) unless the step ends cleanly */
static void activity_child(const char *mode, const char *log)
{
    char path[300];
    int lazy, r2;
    act_path(path, sizeof path, log);
    ico_diag_set_version(getenv("ICO_TEST_ACT_VERSION") != NULL ? getenv("ICO_TEST_ACT_VERSION")
                                                                : "test 1");
    lazy = ico_diag_startup_activity_begin(path, strcmp(mode, "actrelaunch") == 0 ||
                                                     strcmp(mode, "actpipesetrelaunch") == 0);
    ico_diag_log("test: lazy %d", lazy);
    if (strcmp(mode, "actrecord") == 0) {
        ico_diag_startup_activity_record(ICO_DIAG_ACTIVITY_STARTUP);
        /* the set's own note before a batch is not written */
        ico_diag_set_activity("creating the start-up pipelines (1 of 9)");
        ico_diag_set_activity(BATCH_NOTE);
        /* the progress screen's own pipeline while the batch compiles,
           then the batch's note back */
        ico_diag_set_activity("creating pipeline program 7 blend 0 vs 1 fs 2 fmt 1/0 msaa 0 dst 0");
        ico_diag_set_activity(BATCH_NOTE);
        /* a frame between two batches clears the note: the file keeps the
           last one */
        ico_diag_clear_activity();
        child_quit(0);
    } else if (strcmp(mode, "actlazy") == 0) {
        ico_diag_startup_activity_record(lazy ? ICO_DIAG_ACTIVITY_LAZY : 0);
        ico_diag_set_activity("creating pipeline fog test");
        if (getenv("ICO_TEST_ACT_BETWEEN") != NULL) {
            ico_diag_clear_activity();
        }
        child_quit(0);
    } else if (strcmp(mode, "actlazyexit") == 0) {
        /* a lazy run's clean exit keeps the file */
        ico_diag_startup_activity_record(lazy ? ICO_DIAG_ACTIVITY_LAZY : 0);
        ico_diag_set_activity("creating pipeline fog test");
        ico_diag_clear_activity();
        ico_diag_startup_activity_exit();
        child_quit(0);
    } else if (strcmp(mode, "actloss") == 0) {
        /* a device loss on a run (lazy when the start is), its dump named
           by ICO_TEST_LOSS_ZIP (unset: none written); a clean exit, or a
           kill with ICO_TEST_LOSS_KILL */
        ico_diag_startup_activity_record(lazy ? ICO_DIAG_ACTIVITY_LAZY : 0);
        if (lazy) {
            ico_diag_set_activity("creating pipeline fog test");
            ico_diag_clear_activity();
        }
        ico_diag_note_device_loss(getenv("ICO_TEST_LOSS_ZIP"));
        if (getenv("ICO_TEST_LOSS_KILL") == NULL) {
            ico_diag_startup_activity_exit();
        }
        child_quit(0);
    } else if (strcmp(mode, "actbisect") == 0) {
        /* the next start: the bisect before the game, then the game's own
           record (the start-up set ended normally) */
        ico_diag_log("test: loss dump %s",
                     ico_diag_loss_dump() != NULL ? ico_diag_loss_dump() : "(none)");
        ico_diag_log("test: bisect %d", ico_diag_loss_bisect(bisect_stub, NULL));
        if (getenv("ICO_TEST_NO_RECORD") == NULL) {
            ico_diag_startup_activity_record(lazy ? ICO_DIAG_ACTIVITY_LAZY
                                                  : ICO_DIAG_ACTIVITY_STARTUP);
            if (!lazy) {
                ico_diag_startup_activity_record(0);
            }
        }
        child_quit(0);
    } else if (strcmp(mode, "actbisect2") == 0) {
        /* the second level: begun (ICO_TEST_BISECT2_BEGIN names the zip)
           after the first ended on pass 1 of 60 (1,312 draws), or the
           pending one continued */
        char st[300];
        const char *begin = getenv("ICO_TEST_BISECT2_BEGIN");
        const char *budget = getenv("ICO_TEST_BISECT2_BUDGET");
        const double b = budget != NULL ? atof(budget) : 90000.0;
        snprintf(st, sizeof st, "%s.bisect", log);
        ico_diag_loss_bisect2_path(st);
        if (begin != NULL) {
            r2 = ico_diag_loss_bisect2(begin, 1, 1312, 60, bisect2_stub, NULL, b);
        } else if (ico_diag_loss_bisect2_pending()) {
            r2 = ico_diag_loss_bisect2(NULL, 0, 0, 0, bisect2_stub, NULL, b);
        } else {
            r2 = -1;
        }
        ico_diag_log("test: bisect2 %d", r2);
        ico_diag_startup_activity_record(ICO_DIAG_ACTIVITY_STARTUP);
        ico_diag_startup_activity_record(0);
        child_quit(0);
    } else if (strcmp(mode, "actvuext") == 0 || strcmp(mode, "actvuplain") == 0 ||
               strcmp(mode, "actvupre") == 0 || strcmp(mode, "actvumain") == 0 ||
               strcmp(mode, "actskinprobe") == 0 || strcmp(mode, "actvustore") == 0 ||
               strcmp(mode, "actfirstdraw") == 0 || strcmp(mode, "actfirstdrawpre") == 0 ||
               strcmp(mode, "actfirstdrawa") == 0 || strcmp(mode, "actfirstdrawb") == 0) {
        /* the start-up set ended without a word inside a VU batch (the
           device froze): the batch's note is in the file */
        ico_diag_startup_activity_record(ICO_DIAG_ACTIVITY_STARTUP);
        ico_diag_set_activity(BATCH_NOTE);
        ico_diag_set_activity(strcmp(mode, "actfirstdraw") == 0 ? ICO_FIRST_DRAW_NOTE BATCH_NOTE
                              : strcmp(mode, "actfirstdrawa") == 0
                                  ? ICO_FIRST_DRAW_NOTE ICO_FIRST_DRAW_PAIR "a_vs, a_ps"
                              : strcmp(mode, "actfirstdrawb") == 0
                                  ? ICO_FIRST_DRAW_NOTE ICO_FIRST_DRAW_PAIR "b_vs, b_ps"
                              : strcmp(mode, "actfirstdrawpre") == 0
                                  ? ICO_FIRST_DRAW_NOTE VU_PRE_NOTE
                              : strcmp(mode, "actvuext") == 0     ? VU_EXT_NOTE
                              : strcmp(mode, "actvupre") == 0     ? VU_PRE_NOTE
                              : strcmp(mode, "actvumain") == 0    ? VU_MAIN_NOTE
                              : strcmp(mode, "actvustore") == 0   ? VU_STORE_NOTE
                              : strcmp(mode, "actskinprobe") == 0 ? SKIN_PROBE_NOTE
                                                                  : VU_PLAIN_NOTE);
        _exit(0);
    } else if (strcmp(mode, "actfirstdrawnext") == 0) {
        const char *skip = getenv("ICO_GL_FIRST_DRAW_SKIP");
        ico_diag_log("test: skip [%s]", skip != NULL ? skip : "");
        child_quit(0);
    } else if (strcmp(mode, "actvutimes") == 0) {
        /* the plain batches compiled (their times kept as the file's
           "compiled: " lines), then the device froze in an extended one */
        ico_diag_startup_activity_record(ICO_DIAG_ACTIVITY_STARTUP);
        ico_diag_set_activity(VU_PLAIN_NOTE);
        ico_diag_startup_activity_batch(VU_TIMES_1);
        ico_diag_startup_activity_batch(VU_TIMES_2);
        ico_diag_set_activity(VU_EXT_NOTE);
        _exit(0);
    } else if (strcmp(mode, "actvutimesdone") == 0) {
        /* the same set completed: no times are left for the next start */
        ico_diag_startup_activity_record(ICO_DIAG_ACTIVITY_STARTUP);
        ico_diag_set_activity(VU_PLAIN_NOTE);
        ico_diag_startup_activity_batch(VU_TIMES_1);
        ico_diag_startup_activity_record(0);
        child_quit(0);
    } else if (strcmp(mode, "act2dbatch") == 0) {
        /* issues 93 and 107: a 2D batch finished (its line with the
           memory), then the system ended the start in the next one; with
           ICO_TEST_LOW_MEMORY a low-memory signal came first (Android's
           onTrimMemory, level 15). The set is the careful one (the Adreno
           740's, RhiLimits.carefulPipelines: its file says "set: careful")
           unless ICO_TEST_FULL_SET (the full set of any other device) */
        /* "early": the app went to the background before the recording
           began (Home during the renderer's start) */
        if (getenv("ICO_TEST_BACKGROUND") != NULL &&
            strcmp(getenv("ICO_TEST_BACKGROUND"), "early") == 0) {
            ico_diag_startup_activity_background(1);
        }
        if (getenv("ICO_TEST_FULL_SET") == NULL) {
            ico_diag_startup_activity_careful(1);
        }
        ico_diag_startup_activity_record(ICO_DIAG_ACTIVITY_STARTUP);
        ico_diag_set_pipelines(192, 527, 210);
        ico_diag_startup_activity_batch(TIMES_2D);
        ico_diag_set_activity(NOTE_2D);
        ico_diag_set_pipelines(201, 527, 210);
        if (getenv("ICO_TEST_LOW_MEMORY") != NULL) {
            ico_diag_note_low_memory(15);
            ico_diag_startup_activity_poll();
        }
        /* the app went to the background there (Home, a swipe from the
           recent apps): "bg" the lifecycle's event, "trim20" Android's
           onTrimMemory(20) first (the line only in the mark: the held
           main thread did not poll), "back" to the background and back */
        if (getenv("ICO_TEST_BACKGROUND") != NULL &&
            strcmp(getenv("ICO_TEST_BACKGROUND"), "early") != 0) {
            const char *bg = getenv("ICO_TEST_BACKGROUND");
            if (strcmp(bg, "trim20") == 0) {
                ico_diag_note_low_memory(20);
            }
            ico_diag_startup_activity_background(1);
            if (strcmp(bg, "back") == 0) {
                ico_diag_startup_activity_background(0);
            }
        }
        _exit(0);
    } else if (strcmp(mode, "actlowstop") == 0) {
        /* issue 128: which signals ask the start-up set to stop: not 5,
           not 10 before the set's first batch (nor without a set), 10
           past it, 15 over 10; the memory text with the device's */
        char why[48] = "", mem[160];
        int stop;
        ico_diag_note_low_memory(5);
        stop = ico_diag_low_memory_stop(why, sizeof why);
        ico_diag_log("test: after 5: %d", stop);
        ico_diag_note_low_memory(10);
        ico_diag_set_pipelines(0, 568, 0);
        ico_diag_note_low_memory(10);
        stop = ico_diag_low_memory_stop(why, sizeof why);
        ico_diag_log("test: after 10 before the first batch: %d", stop);
        ico_diag_set_pipelines(8, 568, 70);
        ico_diag_note_low_memory(10);
        stop = ico_diag_low_memory_stop(why, sizeof why);
        ico_diag_log("test: after 10 past the first batch: %d (%s)", stop, why);
        ico_diag_note_low_memory(15);
        ico_diag_note_low_memory(10);
        stop = ico_diag_low_memory_stop(why, sizeof why);
        ico_diag_log("test: after 15: %d (%s)", stop, why);
        ico_diag_memory_text(mem, sizeof mem);
        ico_diag_log("test: memory text: %s", mem);
        child_quit(0);
    } else if (strcmp(mode, "actlowlazy") == 0) {
        /* a run without the set: a lazy batch closed, then the system's
           signal between two creations, then the end */
        ico_diag_startup_activity_record(ICO_DIAG_ACTIVITY_LAZY);
        ico_diag_set_pipelines_made(57);
        ico_diag_startup_activity_batch(TIMES_LAZY);
        ico_diag_note_low_memory(80);
        ico_diag_startup_activity_poll();
        _exit(0);
    } else if (strcmp(mode, "actpipeset") == 0 || strcmp(mode, "actpipesetrelaunch") == 0) {
        /* the next start's policy (window_host.c ico_window_open): the
           pre-pass's, the set's, then after the device is made the lines
           and settings of an end in a row (ICO_TEST_TABLE_LAZY: a rule that
           already holds for the pipelines, kept to test the rule's lines;
           the window passes none) */
        const int relaunch = strcmp(mode, "actpipesetrelaunch") == 0;
        const int pre = relaunch ? 0 : ico_diag_startup_vu_prepass();
        int set = ico_diag_startup_pipeline_set(relaunch, pre > 0 ? 0 : lazy,
                                                getenv("ICO_TEST_PIPESET"), "config.toml");
        if (set == ICO_DIAG_PIPESET_LAZY_ONCE || set == ICO_DIAG_PIPESET_LAZY_NOW ||
            set == ICO_DIAG_PIPESET_CAREFUL_ONCE) {
            (void)ico_diag_startup_end_persist(ICO_DIAG_END_PIPELINES,
                                               getenv("ICO_TEST_TABLE_LAZY"), persist_lazy_stub,
                                               "config.toml");
        }
        if (pre >= 1) {
            /* the window's choice: the record stores' rung first */
            (void)ico_diag_startup_end_persist(ICO_DIAG_END_VU_PRE, NULL,
                                               ico_diag_startup_vu_store() ? persist_record_stub
                                                                           : persist_pre_stub,
                                               "config.toml");
        }
        ico_diag_log("test: vu prepass %d", pre);
        ico_diag_log("test: vu store %d", ico_diag_startup_vu_store());
        ico_diag_log("test: pipeline set %d", set);
        ico_diag_log("test: prev floor stop %d", ico_diag_startup_prev_floor_stop());
        ico_diag_log("test: prev floor retried %d", ico_diag_startup_prev_floor_retried());
        ico_diag_log("test: prev low memory line [%s]", ico_diag_startup_prev_low_memory_line());
        if (set == ICO_DIAG_PIPESET_LAZY_LOW_MEMORY && getenv("ICO_TEST_RESUME") != NULL) {
            /* the window's resume (issue 123, window_pipe_floor_retry): the
               set made again from where it stopped */
            ico_diag_startup_resume();
            ico_diag_log("test: resumed");
            set = ICO_DIAG_PIPESET_FULL;
        }
        pipeset_then(set);
        child_quit(0);
    } else if (strcmp(mode, "actlossnext") == 0) {
        /* Android's next start after a device loss (window_host.c, before
           the renderer starts): the row's count, then robust access for
           this start or for good, or the player's gpu_robust
           (ICO_TEST_ROBUST_SAID) rules; then the run: a loss again
           (ICO_TEST_THEN=loss), or none (the set finished, a clean exit) */
        const int n = ico_diag_startup_end_count(ICO_DIAG_END_LOSS);
        int saved = 0;
        if (n > 0) {
            saved = ico_diag_startup_end_persist(ICO_DIAG_END_LOSS, getenv("ICO_TEST_ROBUST_SAID"),
                                                 persist_robust_stub, "config.toml");
        }
        ico_diag_log("test: losses %d, robust %s", n,
                     n == 0 || getenv("ICO_TEST_ROBUST_SAID") != NULL ? "as set"
                     : saved                                          ? "for good"
                                                                      : "this start");
        /* the loss ladder's count and the backend's variable (rhi_tile_rule.h) */
        ico_diag_log("test: loss row %u, ICO_LOSS_ROW %s", ico_diag_startup_loss_row(),
                     getenv("ICO_LOSS_ROW") != NULL ? getenv("ICO_LOSS_ROW") : "unset");
        /* the subpass read's probe as a phase (ico_diag_set_probe): the
           previous run's, and this run's with ICO_TEST_PROBE */
        ico_diag_log("test: prev probe %d", ico_diag_startup_prev_probe());
        ico_diag_startup_activity_record(ICO_DIAG_ACTIVITY_STARTUP);
        ico_diag_startup_activity_record(0);
        if (getenv("ICO_TEST_PROBE") != NULL) {
            ico_diag_set_probe("the subpass read's probe");
        }
        if (getenv("ICO_TEST_THEN") != NULL && strcmp(getenv("ICO_TEST_THEN"), "loss") == 0) {
            ico_diag_note_device_loss(NULL);
            _exit(0);
        }
        /* issue 179: the app to the background, the lifecycle's GPU wait
           finding the device lost (window_host.c lc_gpu_wait_idle), then the
           system ending the process there before the main loop's
           device_lost_quit ("bgloss"); or ending it there with no loss
           ("bgkill") */
        if (getenv("ICO_TEST_THEN") != NULL && strcmp(getenv("ICO_TEST_THEN"), "bgloss") == 0) {
            ico_diag_startup_activity_background(1);
            ico_diag_note_device_loss_at_wait("the GPU wait as the app went to the background");
            _exit(0);
        }
        if (getenv("ICO_TEST_THEN") != NULL && strcmp(getenv("ICO_TEST_THEN"), "bgkill") == 0) {
            ico_diag_startup_activity_background(1);
            _exit(0);
        }
        child_quit(0);
    } else if (strcmp(mode, "actstall") == 0) {
        /* review finding 2: the stall mark read at the start */
        ico_diag_log("test: stall end %d", ico_diag_startup_stall_end());
        child_quit(0);
    } else if (strcmp(mode, "actwd") == 0) {
        /* review 2 N5: the watchdog mark read at the start */
        ico_diag_log("test: watchdog end %d", ico_diag_startup_prev_watchdog());
        child_quit(0);
    } else if (strcmp(mode, "actclean") == 0) {
        ico_diag_startup_activity_record(ICO_DIAG_ACTIVITY_STARTUP);
        ico_diag_set_activity("creating the start-up pipelines (1 of 9)");
        ico_diag_startup_activity_record(0);
        child_quit(0);
    }
    child_quit(0); /* actrelaunch, actnext */
}

/* main's program path, for the loss children's relaunch */
static const char *self_path = "diag_test";

/* the normal quit path's steps (main_host.c and the window register them
   with atexit after ico_diag_prepare_relaunch) */
static void loss_quit_steps(void)
{
    ico_diag_log("test: the end-of-run steps");
}

/* the relaunch, stubbed: the value, its step and backend as the restarted
   run reads them, and whether that run draws with the fixed-function
   blend (host_config.c ico_ini_export: ICO_RD_BLEND=fixed) */
static int loss_relaunch_stub(const char *value)
{
    StartupRetry step = STARTUP_RETRY_NONE;
    char backend[16] = "";
    const int ok = startup_retry_parse(value, &step, backend, sizeof backend);
    ico_diag_log("test: relaunch %s=%s (parse %d, step %d, backend %s, blend %s)",
                 STARTUP_RETRY_ENV, value, ok, (int)step, backend,
                 startup_retry_value_draws_fixed(value) ? "fixed" : "not fixed");
    return getenv("ICO_TEST_LOSS_FAIL") != NULL ? -1 : 0;
}

static void loss_box(const char *text)
{
    ico_diag_log("test: box: %s", text);
}

/* A device loss on a run at step `step`: the decision, then a normal exit
   (atexit: the quit steps, then the relaunch) */
static void loss_child(const char *mode, const char *log)
{
    static char *argv[4];
    int r;
    argv[0] = (char *)self_path;
    argv[1] = (char *)mode;
    argv[2] = (char *)log;
    argv[3] = NULL;
    if (strcmp(mode, "lossunprepared") != 0) {
        ico_diag_prepare_relaunch(3, argv);
    }
    ico_diag_set_relaunch_stub(loss_relaunch_stub);
    ico_diag_set_fatal_ui(loss_box, NULL);
    atexit(loss_quit_steps);
    if (strcmp(mode, "lossbackend") == 0) {
        ico_diag_set_startup_retry(STARTUP_RETRY_LOSS_BLEND, 1, 0, 0, "vulkan");
    } else if (strcmp(mode, "lossnone") == 0) {
        ico_diag_set_startup_retry(STARTUP_RETRY_LOSS_BLEND, 0, 0, 0, "vulkan");
    } else if (strcmp(mode, "lossrobust") == 0) {
        /* the window's robustOffDefault: the device's robust access off by
           its default (desktop Vulkan) */
        ico_diag_set_startup_retry(STARTUP_RETRY_NONE, 0, 0, 0, "vulkan");
        ico_diag_set_robust_off_default(1);
    } else {
        ico_diag_set_startup_retry(STARTUP_RETRY_NONE, 0, 0, 0, "vulkan");
    }
    if (strcmp(mode, "losstrial") == 0 || strcmp(mode, "losskept") == 0) {
        /* Options > Graphics > Apply's renderer on trial (window_switch.c);
           losskept: then kept, the player's choice */
        ico_diag_set_backend_trial("opengl");
        if (strcmp(mode, "losskept") == 0) {
            ico_diag_set_backend_trial(NULL);
            ico_diag_set_backend_choice(1, "opengl");
        }
    }
    if (getenv("ICO_TEST_LOSS_ACT") != NULL) {
        /* the window's order: the activity file at the start, the loss dump
           noted before the restart decision */
        char path[300];
        act_path(path, sizeof path, log);
        ico_diag_set_version("test 1");
        ico_diag_startup_activity_begin(path, 0);
        ico_diag_note_device_loss(getenv("ICO_TEST_LOSS_ACT"));
    }
    /* a run at a loss step drew with the fixed-function blend */
    r = ico_diag_device_lost_restart(strcmp(mode, "lossbackend") == 0 ||
                                     strcmp(mode, "lossnone") == 0);
    ico_diag_log("test: restart %d", r);
    exit(0);
}

/* The watchdog's GPU hang, faked (ico_diag_set_gpu_hang): issue 123's
   run, the main thread inside a present and waiting for submission 263
   while the newest seen finished is 262, a minute after it was made;
   "hangnot": no wait in progress (the driver's present call) */
static int gpu_fake_waiting;

static int gpu_fake(IcoDiagGpu *out)
{
    out->submitted = 263;
    out->finished = 262;
    out->waiting_for = gpu_fake_waiting ? 263 : 0;
    out->waiting_s = gpu_fake_waiting ? 59.8 : 0.0;
    out->submitted_ago_s = 60.4;
    out->replay = 249;
    out->frame = 127;
    return 1;
}

/* the window's pass ring and loss dump (window_host.c window_gpu_hang) */
static void gpu_dump_stub(void)
{
    ico_diag_log("test: hang dump");
    ico_diag_note_device_loss("/logs/loss-hang.zip");
}

/* "hang": the dump noted; "hangnodump": no dump function; "hangnot": no
   wait for the GPU in progress. The later limit (1 s) ends the run.
   "hanglimit": the GPU hang limit (2 s) ends it before the later limit
   (60 s), the dump noted. */
static void hang_child(const char *mode, const char *log)
{
    char path[300];
    act_path(path, sizeof path, log);
    ico_diag_set_version("test 1");
    (void)ico_diag_startup_activity_begin(path, 0);
    gpu_fake_waiting = strcmp(mode, "hangnot") != 0;
    ico_diag_set_gpu_hang(gpu_fake, strcmp(mode, "hang") == 0 || strcmp(mode, "hanglimit") == 0
                                        ? gpu_dump_stub
                                        : NULL);
    ico_diag_set_fatal_ui(loss_box, NULL);
    fake_ticks = 1;
    /* the start's last step (window_host.c ico_window_open's end) */
    ico_diag_step("window: start: up in 1.0 s; the game runs");
    if (strcmp(mode, "hanglimit") == 0) {
        ico_diag_set_gpu_hang_limit(2.0);
        ico_diag_start(0, 60);
    } else {
        ico_diag_start(0, 1);
    }
    ico_diag_present_enter();
    pause_ms(5000);
    ico_diag_log("test: the watchdog did not fire");
    exit(0);
}

/* An OpenGL driver known to be slow and alive (issue 243; the rule itself is
   diag_patience_test's, on a clock of its own).  What needs the process:
   "slowdriver": a run that makes its pipelines as it goes stands inside one
   call past the hang limit of 1 s; the child waits for the loss noted in the
   activity file, then the call comes back, and the child waits for the note
   to be taken back out of the file, writing notes of its own all the while
   ("slowlost": the backend gave the device up instead, and the note stays);
   "blockeddraw": a pipeline's first draw never returns in the start, before
   any limit is set (ico_diag_start not called). */
static volatile int beat_open;
static volatile int driver_lost;
static double beat_give_s;
static volatile unsigned long long beat_call, beat_returns;

static int beat_fake(unsigned long long *seq, unsigned long long *done)
{
    *seq = beat_open ? 135 : 0;
    *done = beat_open ? 134 : 135;
    return 1;
}

static double patience_fake(double hang_s)
{
    (void)hang_s;
    return beat_give_s;
}

static void patience_back_fake(double s)
{
    (void)s;
}

static unsigned long long patience_call_fake(void)
{
    return beat_call;
}

static unsigned long long patience_returns_fake(void)
{
    return beat_returns;
}

static int patience_lost_fake(void)
{
    return driver_lost;
}

static char *read_file(const char *path);

/* waits up to a minute for the activity file to hold what (or not to) */
static int act_wait(const char *path, const char *what, int there, int notes)
{
    for (int i = 0; i < 600; i++) {
        if ((strstr(read_file(path), what) != NULL) == there) {
            return 1;
        }
        if (notes) {
            ico_diag_set_activity("creating pipeline %d", i);
            ico_diag_clear_activity();
        }
        pause_ms(100);
    }
    return 0;
}

static void driver_child(const char *mode, const char *log)
{
    static const IcoDiagPatience k = {patience_fake,         patience_back_fake, patience_call_fake,
                                      patience_returns_fake, patience_lost_fake, NULL};
    static const char noted[] = "graphics driver hung, no loss dump";
    char path[300];
    act_path(path, sizeof path, log);
    ico_diag_set_version("test 1");
    (void)ico_diag_startup_activity_begin(path, 0);
    ico_diag_set_fatal_ui(loss_box, NULL);
    ico_diag_set_render_heartbeat(beat_fake);
    ico_diag_set_gpu_hang(NULL, gpu_dump_stub);
    ico_diag_set_driver_patience(&k);
    ico_diag_set_gpu_hang_limit(1.0);
    if (strcmp(mode, "blockeddraw") == 0) {
        beat_give_s = 2.0;
        ico_diag_start_reporter();
        beat_call = 1;
        pause_ms(120000);
        exit(0);
    }
    beat_give_s = 600.0;
    fake_ticks = 1;
    ico_diag_startup_activity_record(ICO_DIAG_ACTIVITY_LAZY);
    ico_diag_start(0, 600);
    beat_open = 1;
    ico_diag_log("test: noted %d", act_wait(path, noted, 1, 0));
    driver_lost = strcmp(mode, "slowlost") == 0;
    beat_returns++;
    if (driver_lost) {
        pause_ms(1500);
        ico_diag_log("test: still noted %d", act_wait(path, noted, 1, 0));
    } else {
        ico_diag_log("test: taken back %d", act_wait(path, noted, 0, 1));
        ico_diag_log("test: lazy %d", act_wait(path, "running with the pipelines created", 1, 0));
    }
    _exit(0);
}

/* ico_diag_start_reporter first, the limits 1.5 s later: the first limit
   (1 s) has not fired 0.6 s after them, and fires after that */
static void early_child(void)
{
    ico_diag_start_reporter();
    pause_ms(1500);
    ico_diag_start(1, 0);
    pause_ms(600);
    ico_diag_log("test: not fired yet");
    pause_ms(5000);
    exit(0);
}

static void run_child(const char *mode, const char *log)
{
    int id;
    void (*fn)(void *) = NULL;

    ico_diag_init(log);
    ico_diag_set_sources(status, get_ticks, get_vsyncs);
    ico_diag_set_exit_hook(exit_hook);
    ico_diag_name_func((void *)segv_thread, "segv_thread");
    ico_diag_name_func((void *)spin_thread, "spin_thread");
    ico_diag_log("test: child %s", mode);
    if (getenv("ICO_TEST_REPORT_DIR") != NULL) {
        /* the report file (report.h) into the test's own folder */
        const char *dir = getenv("ICO_TEST_REPORT_DIR");

        ico_report_set_paths(dir, NULL, dir, NULL);
        ico_diag_set_version("test (commit 0)");
        /* longer than a log line (1024 bytes): the summary is written
           whole (diag_host.c SUMMARY_MAX_BYTES) */
        char pad[1201];

        memset(pad, 'x', sizeof pad - 1);
        pad[sizeof pad - 1] = '\0';
        ico_diag_set_summary("version test; platform the test; GPU none; %s; the summary's end",
                             pad);
    }
    if (strcmp(mode, "limited") == 0) {
        for (unsigned int i = 1; i <= 250; i++) {
            ico_log_limited("test: limited", "test: limited line %u", i);
            ico_log_limited_n("test: limited high", 64u, 1000u, "test: high line %u", i);
        }
        ico_log_limit_log_summary();
        exit(0);
    }
    ico_sched_reset();
    sema = ico_sched_create_sema(1, 1, 0, 0);
    if (strncmp(mode, "act", 3) == 0) {
        activity_child(mode, log);
    } else if (strncmp(mode, "loss", 4) == 0) {
        loss_child(mode, log);
    } else if (strncmp(mode, "hang", 4) == 0) {
        hang_child(mode, log);
    } else if (strcmp(mode, "slowdriver") == 0 || strcmp(mode, "slowlost") == 0 ||
               strcmp(mode, "blockeddraw") == 0) {
        driver_child(mode, log);
    } else if (strcmp(mode, "early") == 0) {
        early_child();
    } else if (strcmp(mode, "relaunchexe") == 0) {
        /* the program a restart starts (ico_diag_prepare_relaunch): the
           AppImage file when APPIMAGE is trusted, else /proc/self/exe */
        static char *rargv[4];
        const char *prog;
        rargv[0] = (char *)self_path;
        rargv[1] = (char *)mode;
        rargv[2] = (char *)log;
        rargv[3] = NULL;
        ico_diag_prepare_relaunch(3, rargv);
        prog = ico_diag_relaunch_program();
        ico_diag_log("test: relaunch program %s", prog != NULL ? prog : "(none)");
        child_quit(0);
    } else if (strncmp(mode, "pump", 4) == 0) {
        pump_child(mode);
    } else if (strcmp(mode, "segv") == 0) {
        /* the performance lines the report keeps by scene (report.c
           perf_line: the latest ranked and profile line of each) */
        ico_diag_log("window: perf ranked: stage 3 play: 16.8 of 25.0 fps, the older one");
        ico_diag_log("window: performance profile: stage 3 play: 3 blocks (30 s)");
        ico_diag_log("window: perf ranked: stage 4 scene: 12.0 of 25.0 fps");
        ico_diag_log("window: perf ranked: stage 3 play: 15.0 of 25.0 fps, the newer one");
        ico_diag_log("window: performance profile (the run's end, 2 scenes, profile 1):");
        /* 15 scenes more, keyed past 48 bytes (the stage's name on every
           kind): the table's 16 full, the scene seen longest ago (stage 4
           scene) gives its place to the last */
        for (int k = 0; k < 15; k++) {
            ico_diag_log("window: perf ranked: stage %d other (st%02da (THE LONG NAME OF A ROOM)) "
                         "(keep frames): 30.0 of 120.0 fps",
                         10 + k, 10 + k);
        }
        fn = segv_thread;
    } else if (strcmp(mode, "segvnote") == 0) {
        /* a crash inside the graphics driver's pipeline build; this child
           never called ico_diag_prepare_relaunch, so it cannot start again */
        ico_diag_set_activity("creating pipeline program %d blend 0", 3);
        fn = segv_thread;
    } else if (strcmp(mode, "segvworker") == 0) {
#if !defined(_WIN32)
        pthread_t t;
        ico_diag_set_activity(BATCH_NOTE);
        /* a low unmapped address, not NULL: the undefined-behaviour
           sanitizer would report a store through NULL before the fault */
        if (pthread_create(&t, NULL, segv_worker, (void *)16) == 0) {
            pthread_join(t, NULL);
        }
        ico_diag_log("test: the worker did not fault");
        exit(0);
#endif
    } else if (strcmp(mode, "segvcleared") == 0) {
        ico_diag_set_activity("creating pipeline program 3");
        ico_diag_clear_activity();
        fn = segv_thread;
    } else if (strcmp(mode, "abort") == 0) {
        fn = abort_thread;
    } else if (strcmp(mode, "step") == 0 || strcmp(mode, "switchhang") == 0 ||
               strcmp(mode, "switchok") == 0 || strcmp(mode, "switchchecks") == 0 ||
               strcmp(mode, "switchcheckhang") == 0) {
        switch_child(mode, log);
    } else if (strcmp(mode, "watchdog") == 0) {
        fn = spin_thread;
        ico_diag_start(1, 2);
    } else if (strcmp(mode, "wdmark") == 0) {
        /* review 2 N5: the watchdog's end with the activity file's path
           known writes its mark beside it */
        char path[300];
        act_path(path, sizeof path, log);
        ico_diag_set_version("test 1");
        (void)ico_diag_startup_activity_begin(path, 0);
        fn = spin_thread;
        ico_diag_start(1, 2);
    } else if (strcmp(mode, "progress") == 0 || strcmp(mode, "stall") == 0) {
        progress_child(strcmp(mode, "progress") == 0 ? 1 : 0);
    } else if (strcmp(mode, "playchecks") == 0) {
        play_checks_child();
    } else if (strcmp(mode, "present") == 0 || strcmp(mode, "presentfirst") == 0 ||
               strcmp(mode, "presentplain") == 0) {
        present_child(strcmp(mode, "presentfirst") == 0, strcmp(mode, "presentplain") != 0);
    } else {
        ico_diag_milestone("a milestone");
        exit(0);
    }
    id = ico_sched_boot(fn, NULL, 10);
    ico_host_thread_func(id, (void *)fn, 10);
    ico_sched_run();
    /* the spin thread slept: wake it as an interrupt would, then it spins
       inside ico_sched_run forever */
    ico_sched_interrupt_begin();
    ico_sched_wakeup(id, 1);
    ico_sched_interrupt_end();
    fake_vsyncs++;
    ico_sched_run();
    exit(0);
}

#if !defined(_WIN32)

static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    static char buf[1 << 16];
    size_t n;
    if (f == NULL) {
        buf[0] = '\0';
        return buf;
    }
    n = fread(buf, 1, sizeof buf - 1, f);
    buf[n] = '\0';
    fclose(f);
    return buf;
}

/* a child left running until its log holds `until` (at most 5 s), then
   killed (SIGKILL: no exit handler, no stdio flush, as Task Manager's end
   of a hung game) */
static int run_killed(const char *self, const char *mode, const char *log, const char *until)
{
    pid_t pid;
    int st, i;
    remove(log);
    pid = fork();
    if (pid == 0) {
        execl(self, self, mode, log, (char *)NULL);
        _exit(99);
    }
    if (pid < 0) {
        return -1;
    }
    for (i = 0; i < 100; i++) {
        FILE *f = fopen(log, "rb");
        char buf[4096];
        size_t n = 0;
        if (f != NULL) {
            n = fread(buf, 1, sizeof buf - 1, f);
            fclose(f);
        }
        buf[n] = '\0';
        if (strstr(buf, until) != NULL) {
            break;
        }
        usleep(50 * 1000);
    }
    usleep(200 * 1000);
    kill(pid, SIGKILL);
    if (waitpid(pid, &st, 0) != pid) {
        return -1;
    }
    return WIFSIGNALED(st) ? 128 + WTERMSIG(st) : WEXITSTATUS(st);
}

static int run(const char *self, const char *mode, const char *log)
{
    pid_t pid;
    int st;
    remove(log);
    {
        /* each child starts without logs/last-run.txt (last_run.h): the
           children share the log's folder, and one child's end words (a
           watchdog's reason, a GPU hang's) in the next one's "the previous
           run: ..." lines would meet its checks for their absence */
        const char *slash = strrchr(log, '/');
        const int dir = slash != NULL ? (int)(slash - log + 1) : 0;
        char p[600];
        snprintf(p, sizeof p, "%.*slast-run.txt", dir, log);
        remove(p);
        snprintf(p, sizeof p, "%.*slast-run-previous.txt", dir, log);
        remove(p);
    }
    pid = fork();
    if (pid == 0) {
        execl(self, self, mode, log, (char *)NULL);
        _exit(99);
    }
    if (pid < 0 || waitpid(pid, &st, 0) != pid) {
        return -1;
    }
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}

#endif

#if !defined(_WIN32)

/* --- The symbolizer on synthetic files --------------------------------------------- */

/* a GNU ld map of an ELF program: the anchor (ico_diag_init) at 0x2000 */
static const char elf_map[] =
    "Archive member included to satisfy reference by file (symbol)\n"
    "\n"
    "libico_game.a(main.c.o)       port/game/gamestate.c.o (pad)\n"
    "\n"
    "Discarded input sections\n"
    "\n"
    " .text          0x0000000000000000       0x10 dropped.c.o\n"
    "\n"
    "Linker script and memory map\n"
    "\n"
    "                0x0000000000000000                PROVIDE (__executable_start = "
    "SEGMENT_START (\"text-segment\", 0x0))\n"
    ".init           0x0000000000001000       0x17\n"
    " .init          0x0000000000001000        0x4 /usr/lib/crti.o\n"
    "                0x0000000000001000                _init\n"
    ".text           0x0000000000002000     0x1000\n"
    " *(.text .stub .text.* .gnu.linkonce.t.*)\n"
    " .text          0x0000000000002000      0x200 port/platform/CMakeFiles/p.dir/diag_host.c.o\n"
    "                0x0000000000002000                ico_diag_init\n"
    "                0x0000000000002100                ico_diag_log\n"
    " .text.a_static_function_whose_section_name_is_long_enough_to_wrap\n"
    "                0x0000000000002200       0x80 port/render/CMakeFiles/r.dir/rd_blur.c.o\n"
    " *fill*         0x0000000000002280        0x0 \n"
    " .text          0x0000000000002280      0x300 libico_game.a(vu0.c.o)\n"
    "                0x0000000000002300                _CopyVector\n"
    " .text          0x0000000000002580      0x100 statics.c.o\n"
    ".data           0x0000000000004000      0x100\n"
    " .data          0x0000000000004000      0x100 data.c.o\n"
    "                0x0000000000004010                some_data\n";

/* tools/package_win.sh's ico_pc_x64.map, cut down (the real lines' form) */
static const char win_map[] =
    "                0x0000000140000000                __image_base__ = 0x140000000\n"
    ".text           0x0000000140001000   0x2aa400\n"
    " *(SORT_NONE(.init))\n"
    " *(.text)\n"
    " .text          0x0000000140001000      0x430 /mingw/lib/crt2.o\n"
    "                0x00000001400013d0                WinMainCRTStartup\n"
    " .text          0x0000000140196000     0x21e0 libico_platform.a(diag_host.c.obj)\n"
    "                0x0000000140197930                ico_diag_set_movie\n"
    "                0x0000000140197940                ico_diag_set_exit_hook\n"
    "                0x0000000140197fc0                ico_diag_init\n"
    "                0x00000001401981b0                ico_diag_arm_vectored\n"
    " .text          0x00000001401981e0      0x190 libico_platform.a(hotkeys.c.obj)\n"
    "                0x0000000140198200                ico_hotkey_for\n"
    "                0x0000000140198220                ico_stats_period_ns\r\n";

/* lld's ELF map (the linux-x64-clang preset): the name's column tells an
   output section, an input section and a symbol apart; local functions are
   listed too */
static const char lld_map[] =
    "             VMA              LMA     Size Align Out     In      Symbol\n"
    "            1000             1000       1c     1 .init\n"
    "            1000             1000       1c     1         /usr/lib/crti.o:(.init)\n"
    "            1000             1000        0     1                 _init\n"
    "            2000             2000     1000    16 .text\n"
    "            2000             2000      200    16         libico_platform.a(diag_host.c.o):(.text)\n"
    "            2000             2000       40     1                 ico_diag_init\n"
    "            2100             2100       80     1                 ico_diag_log\n"
    "            2180             2180       40     1                 a_static_in_diag_host\n"
    "            2200             2200      200    16         libico_render.a(vu0.c.o):(.text)\n"
    "            2300             2300       20     1                 _CopyVector\n"
    "            3000             3000      100    16 .rodata\n"
    "            3000             3000      100    16         libico_platform.a(diag_host.c.o):(.rodata)\n"
    "            3000             3000       10     1                 some_data\n";

static const char nm_table[] = "0000000000001000 T _init\n"
                               "0000000000002000 T ico_diag_init\n"
                               "0000000000002100 t static_fn\n"
                               "0000000000002180 D some_data\n"
                               "0000000000002200 W weak_fn\n";

static int resolve_mem(const char *text, size_t n, const char *anchor, uint64_t anchor_off,
                       IcoSymHit *h, int count)
{
    IcoSymSource src;
    IcoSymMem m;

    ico_sym_mem_source(&src, &m, text, n);
    return ico_sym_resolve(&src, anchor, anchor_off, h, count);
}

static const char *hit_text(const IcoSymHit *h)
{
    static char d[256];

    ico_sym_describe(h, d, sizeof d);
    return d;
}

/* text as a gzip member (RFC 1952), in a malloc block */
static unsigned char *gzip_of(const char *text, size_t n, size_t *out_n)
{
    size_t dn = 0;
    void *d = tdefl_compress_mem_to_heap(text, n, &dn, 128);
    unsigned char *g;
    uint32_t crc = (uint32_t)mz_crc32(0, (const unsigned char *)text, n);
    static const unsigned char head[10] = {0x1f, 0x8b, 8, 8, 0, 0, 0, 0, 0, 3};

    if (d == NULL) {
        return NULL;
    }
    /* with an FNAME, as gzip without -n writes: the 10-byte header, the
       name with its NUL (13), the deflate stream, CRC-32 and the size */
    g = malloc(10 + 13 + dn + 8);
    memcpy(g, head, 10);
    memcpy(g + 10, "libmain.syms", 13);
    memcpy(g + 23, d, dn);
    for (int i = 0; i < 4; i++) {
        g[23 + dn + i] = (unsigned char)(crc >> (8 * i));
        g[23 + dn + 4 + i] = (unsigned char)((uint32_t)n >> (8 * i));
    }
    free(d);
    *out_n = 23 + dn + 8;
    return g;
}

static void symbol_cases(void)
{
    IcoSymHit h[8];
    int r;

    memset(h, 0, sizeof h);
    h[0].off = 0x2104;
    h[1].off = 0x2210;
    h[2].off = 0x2304;
    h[3].off = 0x2290;
    h[4].off = 0x2590;
    h[5].off = 0x1002;
    r = resolve_mem(elf_map, sizeof elf_map - 1, "ico_diag_init", 0x2000, h, 6);
    CHECK(r == 6);
    CHECK(strcmp(hit_text(&h[0]), "ico_diag_log+0x4 (diag_host.c.o)") == 0);
    CHECK(strcmp(hit_text(&h[1]),
                 "a_static_function_whose_section_name_is_long_enough_to_wrap+0x10 "
                 "(rd_blur.c.o)") == 0);
    CHECK(h[1].named_by_section == 1);
    CHECK(strcmp(hit_text(&h[2]), "_CopyVector+0x4 (vu0.c.o)") == 0);
    CHECK(strcmp(hit_text(&h[3]), "a static function in vu0.c.o, +0x10 into its code") == 0);
    CHECK(strcmp(hit_text(&h[4]), "a static function in statics.c.o, +0x10 into its code") == 0);
    CHECK(strcmp(hit_text(&h[5]), "_init+0x2 (crti.o)") == 0);
    for (int i = 0; i < 6; i++) {
        printf("symbols: elf +0x%llx %s\n", (unsigned long long)h[i].off, hit_text(&h[i]));
    }
    /* the anchor 0x1000 into the module: every offset 0x1000 less */
    memset(h, 0, sizeof h);
    h[0].off = 0x1304;
    r = resolve_mem(elf_map, sizeof elf_map - 1, "_ico_diag_init", 0x1000, h, 1);
    CHECK(r == 1 && strcmp(hit_text(&h[0]), "_CopyVector+0x4 (vu0.c.o)") == 0);
    /* no anchor: nothing */
    r = resolve_mem(elf_map, sizeof elf_map - 1, "not_there", 0, h, 1);
    CHECK(r == -1);

    /* Windows: offsets from the image base */
    memset(h, 0, sizeof h);
    h[0].off = 0x198210;
    h[1].off = 0x197945;
    h[2].off = 0x1003d8;
    r = resolve_mem(win_map, sizeof win_map - 1, "ico_diag_init", 0x197fc0, h, 3);
    CHECK(r == 2);
    CHECK(strcmp(hit_text(&h[0]), "ico_hotkey_for+0x10 (hotkeys.c.obj)") == 0);
    CHECK(strcmp(hit_text(&h[1]), "ico_diag_set_exit_hook+0x5 (diag_host.c.obj)") == 0);
    CHECK(hit_text(&h[2])[0] == '\0'); /* past the excerpt's sections: crt2's, unnamed */
    for (int i = 0; i < 2; i++) {
        printf("symbols: windows +0x%llx %s\n", (unsigned long long)h[i].off, hit_text(&h[i]));
    }

    /* lld's ELF map: the local function named, a symbol's size bounding
       it, an input section with no symbol at the offset as the object */
    memset(h, 0, sizeof h);
    h[0].off = 0x2104;
    h[1].off = 0x2190;
    h[2].off = 0x2210;
    h[3].off = 0x2304;
    h[4].off = 0x1002;
    h[5].off = 0x3004;
    r = resolve_mem(lld_map, sizeof lld_map - 1, "ico_diag_init", 0x2000, h, 6);
    CHECK(r == 5);
    CHECK(strcmp(hit_text(&h[0]), "ico_diag_log+0x4 (diag_host.c.o)") == 0);
    CHECK(strcmp(hit_text(&h[1]), "a_static_in_diag_host+0x10 (diag_host.c.o)") == 0);
    CHECK(strcmp(hit_text(&h[2]), "a static function in vu0.c.o, +0x10 into its code") == 0);
    CHECK(strcmp(hit_text(&h[3]), "_CopyVector+0x4 (vu0.c.o)") == 0);
    CHECK(strcmp(hit_text(&h[4]), "_init+0x2 (crti.o)") == 0);
    CHECK(hit_text(&h[5])[0] == '\0'); /* data: not code */
    for (int i = 0; i < 6; i++) {
        printf("symbols: lld +0x%llx %s\n", (unsigned long long)h[i].off, hit_text(&h[i]));
    }

    /* nm: static functions named, data left out */
    memset(h, 0, sizeof h);
    h[0].off = 0x2150;
    h[1].off = 0x21a0;
    h[2].off = 0x2204;
    r = resolve_mem(nm_table, sizeof nm_table - 1, "ico_diag_init", 0x2000, h, 3);
    CHECK(r == 3);
    CHECK(strcmp(hit_text(&h[0]), "static_fn+0x50") == 0);
    CHECK(strcmp(hit_text(&h[1]), "static_fn+0xa0") == 0);
    CHECK(strcmp(hit_text(&h[2]), "weak_fn+0x4") == 0);

    /* the same kind of table gzip-compressed, past inflate's window */
    {
        static char big[200000];
        size_t n = 0, gn = 0;
        unsigned char *gz;
        IcoSymSource raw, src;
        IcoSymMem m;

        n += (size_t)snprintf(big + n, sizeof big - n, "0000000000001000 T ico_diag_init\n");
        for (unsigned int i = 0; i < 4000; i++) {
            n += (size_t)snprintf(big + n, sizeof big - n, "%016x t function_number_%u\n",
                                  0x10000u + i * 0x40u, i);
        }
        gz = gzip_of(big, n, &gn);
        CHECK(gz != NULL && n > 100000);
        if (gz != NULL) {
            memset(h, 0, sizeof h);
            h[0].off = 0x10000u + 3999u * 0x40u + 0x8u;
            h[1].off = 0x10000u + 17u * 0x40u;
            ico_sym_mem_source(&raw, &m, gz, gn);
            ico_sym_gz_source(&src, &raw);
            r = ico_sym_resolve(&src, "ico_diag_init", 0x1000, h, 2);
            CHECK(r == 2);
            CHECK(strcmp(hit_text(&h[0]), "function_number_3999+0x8") == 0);
            CHECK(strcmp(hit_text(&h[1]), "function_number_17+0x0") == 0);
            /* a member cut short: the stream ends in an error, the lookup
               names nothing (and returns) */
            ico_sym_mem_source(&raw, &m, gz, gn / 2);
            ico_sym_gz_source(&src, &raw);
            r = ico_sym_resolve(&src, "ico_diag_init", 0x1000, h, 2);
            CHECK(r == -1);
            free(gz);
        }
    }
}

/* --- The report file ------------------------------------------------------------------ */

/* the newest report-*.zip in dir into out (1), or 0 */
static int newest_report(const char *dir, char *out, size_t size)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char best[256] = "";

    if (d == NULL) {
        return 0;
    }
    while ((e = readdir(d)) != NULL) {
        if (strncmp(e->d_name, "report-", 7) == 0 && strcmp(best, e->d_name) < 0) {
            snprintf(best, sizeof best, "%s", e->d_name);
        }
    }
    closedir(d);
    if (best[0] == '\0') {
        return 0;
    }
    snprintf(out, size, "%s/%s", dir, best);
    return 1;
}

/* one entry of zip as a NUL-terminated malloc block (NULL: none) */
static char *zip_entry(const char *zip, const char *name)
{
    mz_zip_archive z;
    size_t n = 0;
    char *data, *out;

    memset(&z, 0, sizeof z);
    if (!mz_zip_reader_init_file(&z, zip, 0)) {
        return NULL;
    }
    data = mz_zip_reader_extract_file_to_heap(&z, name, &n, 0);
    mz_zip_reader_end(&z);
    if (data == NULL) {
        return NULL;
    }
    out = malloc(n + 1);
    memcpy(out, data, n);
    out[n] = '\0';
    mz_free(data);
    return out;
}

static void clear_dir(const char *dir)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char p[512];

    if (d == NULL) {
        return;
    }
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] != '.') {
            snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
            remove(p);
        }
    }
    closedir(d);
}

#endif

/* The benign-code table: debugger messages are never crashes. */
static void benign_cases(void)
{
    CHECK(ico_diag_benign_exception(0x406D1388u));
    CHECK(ico_diag_benign_exception(0x40010006u));
    CHECK(ico_diag_benign_exception(0x4001000Au));
    CHECK(!ico_diag_benign_exception(0xC0000005u)); /* access violation */
    CHECK(!ico_diag_benign_exception(0xC0000409u)); /* fast fail */
    CHECK(!ico_diag_benign_exception(0xE06D7363u)); /* C++ throw: not ours to judge */
    CHECK(!ico_diag_benign_exception(0x40010005u)); /* Ctrl+C */
    CHECK(!ico_diag_benign_exception(0));
}

#if !defined(_WIN32)

/* how many times needle is in s */
static int count_of(const char *s, const char *needle)
{
    int n = 0;
    while (s != NULL && (s = strstr(s, needle)) != NULL) {
        n++;
        s += strlen(needle);
    }
    return n;
}

/* diag_test --switch (ctest diag_switch): the step lines and the switch's
   watch (switch_child) */
static int switch_cases(const char *self)
{
    char log[256];
    char *s;
    const char *a, *b;
    int r;

    snprintf(log, sizeof log, "diag_switch_%d.log", (int)getpid());
    r = run_killed(self, "step", log, "a stub step that never returns");
    s = read_file(log);
    CHECK(r == 128 + SIGKILL);
    a = strstr(s, "window: a buffered line before the step\n");
    b = strstr(s, "window: switch to opengl: a stub step that never returns\n");
    CHECK(a != NULL && b != NULL && a < b);
    /* the hazard the step's own write avoids: a buffered line is lost */
    CHECK(strstr(s, "a buffered line after the step") == NULL);

    r = run(self, "switchhang", log);
    s = read_file(log);
    CHECK(r == 4);
    CHECK(strstr(s, "ico_pc: diagnostics: watchdog: switching the renderer from vulkan to opengl "
                    "(test); its limit is 2 s") != NULL);
    CHECK(strstr(s, "WATCHDOG: switching the renderer from vulkan to opengl (test): nothing moved "
                    "for 2 s (the last step: window: switch to opengl: a stub step that never "
                    "returns)") != NULL);
    CHECK(strstr(s, "no new Main tick") == NULL);
    CHECK(strstr(s, "ico_pc: the main thread was at ") != NULL);
    CHECK(strstr(s, "ico_pc: the last step: window: switch to opengl: a stub step") != NULL);
    /* the heartbeat went on during the switch, naming it */
    CHECK(strstr(s, "| switching the renderer from vulkan to opengl (test) for ") != NULL);

    r = run(self, "switchok", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "test: switch done") != NULL);
    CHECK(strstr(s, "WATCHDOG") == NULL);
    CHECK(strstr(s, "watchdog: switching the renderer from vulkan to opengl (test) over after ") !=
          NULL);
    {
        /* the progress phases, in order */
        static const char *const phases[] = {
            "\nwindow: switch to opengl: starting the renderer (the device and its shaders)\n",
            ("\nwindow: shaders: the start-up set begins, 1 of 16 (the progress screen counts "
             "them)\n"),
            "\nwindow: shaders: 4 of 16 made in 1.0 s\n",
            "\nwindow: shaders: 8 of 16 made in 2.0 s\n",
            "\nwindow: shaders: 12 of 16 made in 3.0 s\n",
            "\nwindow: shaders: the start-up set is over, 16 made in 4.0 s\n",
            "\nwindow: switch to opengl: the pipeline set\n",
            "\ntest: switch done\n"};
        const char *at = s;
        size_t k;
        for (k = 0; k < sizeof(phases) / sizeof(phases[0]); k++) {
            const char *p = at != NULL ? strstr(at, phases[k]) : NULL;
            if (p == NULL) {
                printf("diag_test --switch: phase line %u missing or out of order: %s", (unsigned)k,
                       phases[k]);
            }
            CHECK(p != NULL);
            /* its own newline is the next line's start */
            at = p != NULL ? p + strlen(phases[k]) - 1 : NULL;
        }
        /* the first, three quarters and the end, nothing for the shaders
           between the quarters (a pipeline's call, the count again); each
           at a line's start (the heartbeat repeats the last step inside its
           own line) */
        CHECK(count_of(s, "\nwindow: shaders: ") == 5);
        CHECK(count_of(s, "\nwindow: shaders: the start-up set begins") == 1);
        CHECK(count_of(s, "\nwindow: shaders: the start-up set is over") == 1);
        CHECK(strstr(s, "\nwindow: shaders: 2 of 16") == NULL);
    }

    /* issue 248: the checks under one step line, 3.9 s in all against
       the 2 s watch, each moving it */
    r = run(self, "switchchecks", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "test: switch done") != NULL);
    CHECK(strstr(s, "WATCHDOG") == NULL);
    CHECK(count_of(s, "ico_pc: diagnostics: watchdog: switching the renderer from vulkan to "
                      "opengl (test): the start-up checks have run ") == 1);
    CHECK(strstr(s,
                 "past half the switch's limit of 2 s; each check begun or ended and each "
                 "picture drawn in one is progress, so only 2 s with none ends the run") != NULL);

    /* one check silent past the watch's limit still ends the run */
    r = run(self, "switchcheckhang", log);
    s = read_file(log);
    CHECK(r == 4);
    CHECK(strstr(s,
                 "WATCHDOG: switching the renderer from vulkan to opengl (test): nothing moved "
                 "for 2 s (the last step: window: switch to opengl: the fog self-test)") != NULL);
    CHECK(strstr(s, "ico_pc: watchdog: switching the renderer from vulkan to opengl (test): since "
                    "the last step line 1 start-up check ended and 1 picture began in them (1 "
                    "and 1 in the switch); inside the check \"a1x forms\" for ") != NULL);
    CHECK(strstr(s, "s, its last picture begun ") != NULL);
    CHECK(strstr(s, "no new Main tick") == NULL);
    remove(log);
    if (fails != 0) {
        printf("diag_test --switch: %d check(s) failed\n", fails);
        return 1;
    }
    printf("diag_test --switch: the step lines and the switch's watch passed\n");
    return 0;
}

#endif

int main(int argc, char **argv)
{
#if defined(_WIN32)
    if (argc == 2 && strcmp(argv[1], "--switch") == 0) {
        printf("diag_test --switch: skipped (POSIX only: fork)\n");
        return 77;
    }
    benign_cases();
    {
        /* the thread-name exception with the handlers installed returns and
           is not a crash (it used to park the thread 60 s and end the run) */
        unsigned long long info[3] = {0x1000, 0, 0};
        ico_diag_init("diag_test_benign.log");
        ico_diag_arm_vectored();
        RaiseException(0x406D1388u, 0, 3, info);
        RaiseException(0x40010006u, 0, 0, NULL);
        CHECK(!ico_diag_fatal_started());
    }
    /* the child modes compile here too; only the POSIX driver runs them */
    (void)run_child;
    if (fails != 0) {
        return 1;
    }
    printf("diag_test: the benign cases only (the rest is POSIX only)\n");
    return 0;
#else
    char log[256];
    char *s;
    int r;

    self_path = argv[0];
    if (argc == 3) {
        run_child(argv[1], argv[2]);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--switch") == 0) {
        return switch_cases(argv[0]);
    }
    benign_cases();
    snprintf(log, sizeof log, "diag_test_%d.log", (int)getpid());

    r = run(argv[0], "lines", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "test: child lines") != NULL);
    CHECK(strstr(s, "] a milestone") != NULL);

    symbol_cases();

    /* the crash's report file, in a folder of its own */
    char rdir[64];
    snprintf(rdir, sizeof rdir, "diag_test_reports_%d", (int)getpid());
    mkdir(rdir, 0755);
    clear_dir(rdir);
    setenv("ICO_TEST_REPORT_DIR", rdir, 1);
    r = run(argv[0], "segv", log);
    unsetenv("ICO_TEST_REPORT_DIR");
    s = read_file(log);
    CHECK(r == 3);
    CHECK(strstr(s, "ico_pc: summary: version test; platform the test; GPU none; xxx") != NULL &&
          strstr(s, "xxx; the summary's end\n") != NULL);
    /* the symbol lines from diag_test.map, after the raw ones */
    CHECK(strstr(s, "ico_pc: symbols from diag_test.map (each offset above in diag_test, in "
                    "order):\n") != NULL);
    /* the scheduler's frame: ico_sched_run (GNU ld's map), or, where clang
       inlined it, sched.c's static thread_main, which lld's map names */
    CHECK(strstr(s, " ico_sched_run+0x") != NULL || strstr(s, " ico_sched_") != NULL ||
          strstr(s, " (sched.c.o)") != NULL);
    /* GNU ld's map names global functions only (a static one shows as its
       object); lld's names the static function itself */
    CHECK(strstr(s, "a static function in diag_test.c.o") != NULL ||
          strstr(s, " (diag_test.c.o)") != NULL);
    CHECK(strstr(s, "ico_pc: symbols from") > strstr(s, "ico_pc: threads"));
    CHECK(strstr(s, "ico_pc: report: report-") != NULL);
    {
        char zip[512];
        char *txt = NULL, *zlog = NULL;

        CHECK(newest_report(rdir, zip, sizeof zip));
        if (newest_report(rdir, zip, sizeof zip)) {
            txt = zip_entry(zip, "report.txt");
            zlog = zip_entry(zip, "ico-pc.log");
        }
        CHECK(txt != NULL && zlog != NULL);
        if (txt != NULL) {
            FILE *ex = fopen("diag_test_report.txt", "wb");

            CHECK(strstr(txt, "what ended the run: SIGSEGV") != NULL);
            CHECK(strstr(txt, "summary: version test; platform the test; GPU none; xxx") != NULL);
            CHECK(strstr(txt, "xxx; the summary's end\n") != NULL);
            /* issue 128: the process's and the device's memory */
            CHECK(strstr(txt, "\nmemory: memory ") != NULL);
            CHECK(strstr(txt, "the last ico_pc:/window:/rd: lines before the report:\n") != NULL);
            CHECK(strstr(txt, "ico_pc: summary: version test") != NULL);
            /* the log's summary line whole, past 1024 bytes, in the ring too */
            CHECK(strstr(txt, "ico_pc: summary: version test; platform the test; GPU none; xxx") !=
                      NULL &&
                  strstr(strstr(txt, "ico_pc: summary: version test"), "; the summary's end\n") !=
                      NULL);
            CHECK(strstr(txt, "ico_pc: CRASH: SIGSEGV") != NULL);
            CHECK(strstr(txt, "ico_pc: symbols from diag_test.map") != NULL);
            CHECK(strstr(txt, "achievements.toml: (no stages line)") != NULL);
            /* the performance lines by scene: the newer ranking, the
               profile, the scenes in the order they came; no header line */
            CHECK(strstr(txt, "the performance lines by scene (the latest ranking and profile "
                              "of each):\n  window: perf ranked: stage 3 play: 15.0 of 25.0 "
                              "fps, the newer one\n  window: performance profile: stage 3 "
                              "play: 3 blocks (30 s)\n  window: perf ranked: stage 10 other "
                              "(st10a (THE LONG NAME OF A ROOM)) (keep frames): 30.0 of 120.0 "
                              "fps\n") != NULL);
            {
                /* the 16 kept: the latest scene in, the one seen longest ago out */
                const char *sec = strstr(txt, "the performance lines by scene");
                const char *end = sec != NULL ? strstr(sec, "the last ico_pc:/window:/rd:") : NULL;
                const char *last =
                    sec != NULL ? strstr(sec, "perf ranked: stage 24 other (st24a") : NULL;
                const char *gone = sec != NULL ? strstr(sec, "perf ranked: stage 4 scene") : NULL;
                CHECK(end != NULL && last != NULL && last < end);
                CHECK(gone == NULL || gone > end);
            }
            CHECK(strstr(txt, "the older one") == NULL ||
                  strstr(txt, "the older one") > strstr(txt, "the last ico_pc:/window:/rd:"));
            if (ex != NULL) {
                fputs(txt, ex);
                fclose(ex);
            }
        }
        if (zlog != NULL) {
            CHECK(strstr(zlog, "test: child segv") != NULL);
            CHECK(strstr(zlog, "ico_pc: CRASH: SIGSEGV") != NULL);
        }
        free(txt);
        free(zlog);
    }
    clear_dir(rdir);
    setenv("ICO_TEST_REPORT_DIR", rdir, 1);
    r = run(argv[0], "watchdog", log);
    unsetenv("ICO_TEST_REPORT_DIR");
    CHECK(r == 4);
    s = read_file(log);
    CHECK(strstr(s, "ico_pc: symbols from diag_test.map") != NULL);
    {
        char zip[512];
        char *txt = NULL;

        if (newest_report(rdir, zip, sizeof zip)) {
            txt = zip_entry(zip, "report.txt");
        }
        CHECK(txt != NULL && strstr(txt, "what ended the run: the watchdog: no Main tick 1 s "
                                         "after boot started") != NULL);
        free(txt);
    }
    /* the prune keeps the newest ICO_REPORT_KEEP */
    clear_dir(rdir);
    {
        static const char *names[] = {"report-20261001-000000.zip", "report-20261002-000000.zip",
                                      "report-20261003-000000.zip", "report-20261004-000000.zip",
                                      "report-20261005-000000.zip", "report-20261006-000000.zip",
                                      "report-20261007-000000.zip", "loss-20261001-000000.zip"};
        char p[256];

        for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
            FILE *f;

            snprintf(p, sizeof p, "%s/%s", rdir, names[i]);
            f = fopen(p, "wb");
            if (f != NULL) {
                fclose(f);
            }
        }
        ico_report_set_paths(rdir, NULL, NULL, NULL);
        CHECK(ico_report_prune(ICO_REPORT_KEEP) == 2);
        snprintf(p, sizeof p, "%s/report-20261002-000000.zip", rdir);
        CHECK(access(p, F_OK) != 0);
        snprintf(p, sizeof p, "%s/report-20261003-000000.zip", rdir);
        CHECK(access(p, F_OK) == 0);
        snprintf(p, sizeof p, "%s/loss-20261001-000000.zip", rdir);
        CHECK(access(p, F_OK) == 0);
    }
    /* the prune sorts by stamp then k, whatever order the folder lists */
    clear_dir(rdir);
    {
        static const char *names[] = {
            "report-20261002-000000-1.zip", "report-20261003-000000.zip",
            "report-20261002-000000.zip",   "report-20261003-000000-2.zip",
            "report-20261001-235959.zip",   "report-20261003-000000-10.zip",
            "report-20261003-000000-1.zip", "report-20261002-000000-2.zip"};
        static const int gone[] = {1, 0, 1, 0, 1, 0, 0, 0}; /* keep 5: the oldest 3 go */
        char p[256];

        for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
            FILE *f;

            snprintf(p, sizeof p, "%s/%s", rdir, names[i]);
            f = fopen(p, "wb");
            if (f != NULL) {
                fclose(f);
            }
        }
        ico_report_set_paths(rdir, NULL, NULL, NULL);
        CHECK(ico_report_prune(5) == 3);
        for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
            snprintf(p, sizeof p, "%s/%s", rdir, names[i]);
            CHECK((access(p, F_OK) != 0) == (gone[i] != 0));
        }
    }
    clear_dir(rdir);
    rmdir(rdir);

    /* one helper for the lines that repeat */
    r = run(argv[0], "limited", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "test: limited line 1\n") != NULL);
    CHECK(strstr(s, "test: limited line 8 (8 of these so far; from here every 100th is "
                    "written)\n") != NULL);
    CHECK(strstr(s, "test: limited line 9") == NULL);
    CHECK(strstr(s, "test: limited line 99") == NULL);
    CHECK(strstr(s, "test: limited line 100 (number 100 of these)\n") != NULL);
    CHECK(strstr(s, "test: limited line 200 (number 200 of these)\n") != NULL);
    CHECK(strstr(s, "test: limited 250 (10 written)") != NULL);
    CHECK(strstr(s, "ico_pc: limited lines (key, count, written): ") != NULL);
    /* a key's own bounds (SDL's error lines: the first 64, then every
       1000th) */
    CHECK(strstr(s, "test: high line 63\n") != NULL);
    CHECK(strstr(s, "test: high line 64 (64 of these so far; from here every 1000th is "
                    "written)\n") != NULL);
    CHECK(strstr(s, "test: high line 65") == NULL);
    CHECK(strstr(s, "test: high line 200") == NULL);
    CHECK(strstr(s, "test: limited high 250 (64 written)") != NULL);
    if (fails) {
        printf("--- limited log ---\n%s\n", s);
    }

    r = run(argv[0], "segv", log);
    s = read_file(log);
    CHECK(r == 3);
    CHECK(strstr(s, "CRASH: SIGSEGV") != NULL);
    CHECK(strstr(s, "reading address 0x0") != NULL);
    CHECK(strstr(s, "game thread then: #1 segv_thread") != NULL);
    CHECK(strstr(s, "last call PollSema(") != NULL);
    CHECK(strstr(s, "return-address candidates") != NULL);
    CHECK(strstr(s, "test: exit hook") != NULL);
    CHECK(strstr(s, "ico_pc: while:") == NULL);
    CHECK(strstr(s, "graphics driver") == NULL);
    {
        /* issue 251: the end in short as the log's last lines, for a
           reader that keeps only the end (a launcher's report) */
        const char *t = strstr(s, "ico_pc: ---- the end of this run in short");
        const char *c = t != NULL ? strstr(t, "ico_pc: CRASH: SIGSEGV") : NULL;
        const char *f = c != NULL ? strstr(c, "ico_pc: this run: ") : NULL;
        const char *w = f != NULL ? strstr(f, "ico_pc: the whole log: ") : NULL;
        const char *e = w != NULL ? strstr(w, "ico_pc: the run ended: ") : NULL;

        CHECK(t != NULL && c != NULL && f != NULL && w != NULL && e != NULL);
        CHECK(c != NULL &&
              strstr(c, "on game thread #1 segv_thread; reading address 0x0\n") != NULL);
        /* after the whole block (its stack scan's lines) */
        CHECK(t != NULL && t > strstr(s, "return-address candidates"));
    }
    if (fails) {
        printf("--- segv log ---\n%s\n", s);
    }

    /* the activity note: named right after the CRASH line, and a pipeline
       build makes it a graphics driver crash (no relaunch: not prepared) */
    r = run(argv[0], "segvnote", log);
    s = read_file(log);
    CHECK(r == 3);
    CHECK(strstr(s, "CRASH: SIGSEGV") != NULL);
    CHECK(strstr(s, "ico_pc: while: creating pipeline program 3 blend 0\n") != NULL);
    CHECK(strstr(s, "CRASH: SIGSEGV") != NULL && strstr(s, "ico_pc: while:") != NULL &&
          strstr(s, "CRASH: SIGSEGV") < strstr(s, "ico_pc: while:") &&
          strstr(s, "faulting access") > strstr(s, "ico_pc: while:"));
    CHECK(strstr(s, "the graphics driver crashed while preparing the shaders: the game cannot "
                    "start itself again on this system") != NULL);
    CHECK(strstr(s, "starts again with") == NULL);
    if (fails) {
        printf("--- segvnote log ---\n%s\n", s);
    }
    /* the same from a worker thread under a batch's note */
    r = run(argv[0], "segvworker", log);
    s = read_file(log);
    CHECK(r == 3);
    CHECK(strstr(s, "CRASH: SIGSEGV") != NULL);
    CHECK(strstr(s, "ico_pc: while: " BATCH_NOTE "\n") != NULL);
    CHECK(strstr(s, "the graphics driver crashed while preparing the shaders: the game cannot "
                    "start itself again on this system") != NULL);
    CHECK(strstr(s, "test: the worker did not fault") == NULL);
    if (fails) {
        printf("--- segvworker log ---\n%s\n", s);
    }
    r = run(argv[0], "segvcleared", log);
    s = read_file(log);
    CHECK(r == 3);
    CHECK(strstr(s, "ico_pc: while:") == NULL);
    CHECK(strstr(s, "graphics driver") == NULL);

    r = run(argv[0], "abort", log);
    s = read_file(log);
    CHECK(r == 3);
    CHECK(strstr(s, "CRASH: abort()") != NULL);
    CHECK(strstr(s, "the test fails here") != NULL);
    CHECK(strstr(s, "line 42") != NULL);

    r = run(argv[0], "watchdog", log);
    s = read_file(log);
    CHECK(r == 4);
    CHECK(strstr(s, "WATCHDOG: no Main tick 1 s after boot started") != NULL);
    /* issue 251: the end in short before the end line */
    CHECK(strstr(s, "ico_pc: the end: watchdog\nico_pc: this run: ") != NULL);
    CHECK(strstr(s, "the main thread was at") != NULL);
    CHECK(strstr(s, "#1 spin_thread") != NULL);
    CHECK(strstr(s, "test: exit hook (watchdog)") != NULL);
    /* the bound for one wait in the system, by default 10 minutes */
    CHECK(strstr(s, "time the system holds the window's event pump is not counted, up to 600 s "
                    "for one wait") != NULL);
    if (fails) {
        printf("--- watchdog log ---\n%s\n", s);
    }

    /* issue 105: the system holds the window's event pump for 3.5 s against
       a 1 s limit (70 s against 60 s, scaled): not a hang */
    r = run(argv[0], "pump", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "WATCHDOG:") == NULL);
    CHECK(strstr(s, "ico_pc: watchdog: the window's event pump has not returned for 1 s (the "
                    "system is holding it: the game is not hung); waiting\n") != NULL);
    CHECK(strstr(s, "ico_pc: watchdog: in the test's pump, handling WM_TEST(0x0400)\n") != NULL);
    {
        /* named once per stall */
        const char *w = strstr(s, "has not returned for");
        CHECK(w != NULL && strstr(w + 1, "has not returned for") == NULL);
    }
    CHECK(strstr(s, "ico_pc: watchdog: the window's event pump returned after 3.") != NULL);
    CHECK(strstr(s, "| in the window's event pump ") != NULL);
    CHECK(strstr(s, "test: game resumed") != NULL);
    if (fails) {
        printf("--- pump log ---\n%s\n", s);
    }
    /* ... and a stall in the game's own code after it still ends the run */
    r = run(argv[0], "pumphang", log);
    s = read_file(log);
    CHECK(r == 4);
    CHECK(strstr(s, "test: game resumed") != NULL);
    CHECK(strstr(s, "WATCHDOG: no new Main tick for 1 s (the last was tick 3, progress 0)") !=
          NULL);
    CHECK(strstr(s, "test: game resumed") != NULL && strstr(s, "WATCHDOG:") != NULL &&
          strstr(s, "test: game resumed") < strstr(s, "WATCHDOG:"));
    CHECK(strstr(s, "the main thread has been inside") == NULL);
    if (fails) {
        printf("--- pumphang log ---\n%s\n", s);
    }
    /* ... and a wait that never returns ends it at the bound for one wait */
    r = run(argv[0], "pumpbound", log);
    s = read_file(log);
    CHECK(r == 4);
    CHECK(strstr(s, "up to 3 s for one wait") != NULL);
    CHECK(strstr(s, "the window's event pump has not returned for 1 s (the system is holding "
                    "it: the game is not hung); waiting") != NULL);
    CHECK(strstr(s, "WATCHDOG: the window's event pump has not returned for 3 s (the system "
                    "holds it; the limit is [dev] watchdog_pump)") != NULL);
    CHECK(strstr(s, "the main thread has been inside the window's event pump for 3 s") != NULL);
    CHECK(strstr(s, "ico_pc: in the test's pump, handling WM_TEST(0x0400)\n") != NULL);
    CHECK(strstr(s, "the main thread was at") != NULL);
    CHECK(strstr(s, "test: pump returned") == NULL);
    if (fails) {
        printf("--- pumpbound log ---\n%s\n", s);
    }
    /* ... but only while a limit is in force: not before the limits
       (Android's start-up set), not with the watchdog off */
    r = run(argv[0], "pumpearly", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "WATCHDOG:") == NULL);
    CHECK(strstr(s, "test: pump returned") != NULL);
    if (fails) {
        printf("--- pumpearly log ---\n%s\n", s);
    }
    r = run(argv[0], "pumpoff", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "WATCHDOG:") == NULL);
    CHECK(strstr(s, "test: pump returned") != NULL);
    if (fails) {
        printf("--- pumpoff log ---\n%s\n", s);
    }

    /* the second sign of life: 2.5 s of progress without a tick against a
       1 s limit does not fire; the stop after it does, and says a movie was
       playing */
    r = run(argv[0], "progress", log);
    s = read_file(log);
    CHECK(r == 4);
    CHECK(strstr(s, "test: progress kept it alive (50)") != NULL);
    CHECK(strstr(s, "WATCHDOG: a movie was playing and showed no new picture for 1 s (the last "
                    "was tick 1, progress 50)") != NULL);
    CHECK(strstr(s, "WATCHDOG:") != NULL &&
          strstr(s, "test: progress kept it alive") < strstr(s, "WATCHDOG:"));
    CHECK(strstr(s, "| progress ") != NULL);
    CHECK(strstr(s, "(a movie is playing)") != NULL);
    CHECK(strstr(s, " | pipelines 12 of 527, longest 1.3 s | creating pipelines 329-360 of 702") !=
          NULL);
    CHECK(strstr(s, "vertex vu_prelit_vs 50325 words") != NULL);
    if (fails) {
        printf("--- progress log ---\n%s\n", s);
    }

    /* without progress the tick alone counts: it fires during
       the 2.5 s the progress case survived */
    r = run(argv[0], "stall", log);
    s = read_file(log);
    CHECK(r == 4);
    CHECK(strstr(s, "WATCHDOG: no new Main tick for 1 s (the last was tick 1, progress 0)") !=
          NULL);
    CHECK(strstr(s, "a movie was playing") == NULL);
    if (fails) {
        printf("--- stall log ---\n%s\n", s);
    }

    /* in play, the size checks run again inside one Main tick: each check
       begun, drawn in or ended is the second sign of life, so 2.4 s of them
       against a 1 s later limit do not fire; a silent check after them
       does, as a stall */
    r = run(argv[0], "playchecks", log);
    s = read_file(log);
    CHECK(r == 4);
    CHECK(strstr(s, "test: the checks kept it alive (progress 9)") != NULL);
    CHECK(strstr(s, "WATCHDOG: no new Main tick for 1 s (the last was tick 1, progress 10)") !=
          NULL);
    CHECK(strstr(s, "WATCHDOG:") != NULL &&
          strstr(s, "test: the checks kept it alive") < strstr(s, "WATCHDOG:"));
    if (fails) {
        printf("--- playchecks log ---\n%s\n", s);
    }

    /* with an effects program a long present is not a stall: the later limit
       fires only after it */
    r = run(argv[0], "present", log);
    s = read_file(log);
    CHECK(r == 4);
    CHECK(strstr(s, "test: present done") != NULL);
    CHECK(strstr(s, "WATCHDOG: no new Main tick for 2 s") != NULL);
    CHECK(strstr(s, "test: present done") < strstr(s, "WATCHDOG:"));
    CHECK(strstr(s, "for a picture to be shown") == NULL);
    if (fails) {
        printf("--- present log ---\n%s\n", s);
    }

    /* ... and the first limit does not count it either (exit 0: no fire) */
    r = run(argv[0], "presentfirst", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "test: present done") != NULL);
    CHECK(strstr(s, "WATCHDOG:") == NULL);
    if (fails) {
        printf("--- presentfirst log ---\n%s\n", s);
    }
    /* ... but without one nothing is excused: it fires inside the present */
    r = run(argv[0], "presentplain", log);
    s = read_file(log);
    CHECK(r == 4);
    CHECK(strstr(s, "test: present done") == NULL);
    CHECK(strstr(s, "WATCHDOG: no new Main tick for 1 s") != NULL);
    if (fails) {
        printf("--- presentplain log ---\n%s\n", s);
    }
    /* a GPU hang (issue 123): the main thread waits for work the GPU never
       finishes; the end is a device loss's */
    {
        char act[300], ends[320];
        act_path(act, sizeof act, log);
        snprintf(ends, sizeof ends, "%s-ends.txt", act);
        remove(act);
        remove(ends);
        /* the reports' folder was removed after the report tests above */
        mkdir(rdir, 0755);
        clear_dir(rdir);
        setenv("ICO_TEST_REPORT_DIR", rdir, 1);
        r = run(argv[0], "hang", log);
        unsetenv("ICO_TEST_REPORT_DIR");
        s = read_file(log);
        CHECK(r == 4);
        CHECK(strstr(s, "ico_pc: WATCHDOG: no new Main tick for 1 s (the last was tick 1, "
                        "progress 0)\nico_pc: the graphics driver did not finish the picture "
                        "(submission 263 has not finished after a 60 s wait)\n") != NULL);
        CHECK(strstr(s, "ico_pc: the GPU: the main thread has waited 60 s for submission 263; the "
                        "newest is 263 (replay 249, frame 127), the newest seen finished 262; this "
                        "end counts as a device loss (the loss dump; the next start counts the "
                        "loss and does not replay the frame)\n") != NULL);
        CHECK(strstr(s, "for a picture to be shown") == NULL);
        CHECK(strstr(s, " | waiting for the GPU 60 s (submission 263; the newest 263, the newest "
                        "seen finished 262)") != NULL);
        CHECK(strstr(s, "test: hang dump\n") != NULL);
        /* the step it repeats is the start's last, named as one (issue 123) */
        CHECK(strstr(s, "ico_pc: the last start-up step: window: start: up in 1.0 s; the game "
                        "runs\n") != NULL);
        CHECK(strstr(s, "ico_pc: report: report-") != NULL);
        CHECK(strstr(s, "test: hang dump\n") < strstr(s, "ico_pc: report: report-"));
        CHECK(strstr(s, "ico_pc: the run ended: the graphics driver stopped responding "
                        "(watchdog)\n") != NULL);
        CHECK(strstr(s, "test: the watchdog did not fire") == NULL);
#if defined(__linux__)
        CHECK(strstr(s, "test: box: The graphics card stopped responding while the game was "
                        "drawing, so the game has to close.") != NULL);
#endif
        {
            char zip[512];
            char *txt = NULL;

            if (newest_report(rdir, zip, sizeof zip)) {
                txt = zip_entry(zip, "report.txt");
            }
            CHECK(txt != NULL &&
                  strstr(txt, "what ended the run: the graphics driver stopped responding "
                              "(submission 263 has not finished after a 60 s wait)\n") != NULL);
            free(txt);
        }
        /* the hang's own loss line (counted, never bisected) */
        CHECK(strcmp(read_file(act),
                     "test 1\n\nloss dump (the driver hung): /logs/loss-hang.zip") == 0);
        if (fails) {
            /* read_file's one buffer held the activity file */
            printf("--- hang log ---\n%s\n", read_file(log));
        }
        /* the next start counts the loss and replays nothing: no loss dump
           for the bisect, so no bisect before the game (a replay of the
           frame the driver hung on could hang before the watchdog runs) */
        setenv("ICO_TEST_BISECT", "lost", 1);
        r = run(argv[0], "actbisect", log);
        unsetenv("ICO_TEST_BISECT");
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: starts in a row that lost the graphics device: 1\n") != NULL);
        CHECK(strstr(s, "ico_pc: the previous run ended because the graphics driver stopped "
                        "responding (a GPU hang, counted as a device loss); its loss dump "
                        "/logs/loss-hang.zip is not replayed (the replay could hang the same "
                        "way)\n") != NULL);
        CHECK(strstr(s, "test: loss dump (none)\n") != NULL);
        CHECK(strstr(s, "test: bisect -1\n") != NULL);
        CHECK(strstr(s, "loss bisect:") == NULL);
        /* a GPU hang is a loss, not the watchdog's mark (review 2 N5) */
        CHECK(strstr(s, "was ended by the watchdog") == NULL);
        CHECK(strstr(s, "test: bisect stub") == NULL);
        CHECK(strstr(read_file(ends), "loss 1\n") != NULL);
        if (fails) {
            printf("--- after the hang log ---\n%s\n", read_file(log));
        }
        remove(act);
        remove(ends);
        /* Android's next start after the hang: the loss path (robust
           access for this start) */
        {
            FILE *f = fopen(act, "wb");
            if (f != NULL) {
                fputs("test 1\n\nloss dump (the driver hung): /logs/loss-hang.zip", f);
                fclose(f);
            }
        }
        r = run(argv[0], "actlossnext", log);
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: starts in a row that lost the graphics device: 1\n") != NULL);
        CHECK(strstr(s, "test: losses 1, robust this start\n") != NULL);
        CHECK(strstr(read_file(ends), "loss 1\n") != NULL);
        remove(act);
        remove(ends);
        /* no dump function: the hang's loss is noted without a dump, and
           still counted */
        r = run(argv[0], "hangnodump", log);
        CHECK(r == 4);
        CHECK(strstr(read_file(log), "the graphics driver did not finish the picture") != NULL);
        CHECK(strcmp(read_file(act), "test 1\n\ngraphics driver hung, no loss dump") == 0);
        r = run(argv[0], "actlossnext", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run ended because the graphics driver stopped "
                        "responding (a GPU hang, counted as a device loss; no loss dump was "
                        "written)\n") != NULL);
        CHECK(strstr(s, "test: losses 1, robust this start\n") != NULL);
        remove(act);
        remove(ends);
        /* no wait for the GPU in progress: a freeze as before, the GPU's
           state named, no loss */
        r = run(argv[0], "hangnot", log);
        s = read_file(log);
        CHECK(r == 4);
        CHECK(strstr(s, "the graphics driver did not finish the picture") == NULL);
        CHECK(strstr(s, "ico_pc: the game has waited 1 s for a picture to be shown") != NULL);
        CHECK(strstr(s, "ico_pc: the GPU: no wait for it in progress; the newest submission is "
                        "263 (replay 249, frame 127, made 60 s ago), the newest seen finished "
                        "262\n") != NULL);
        CHECK(strstr(s, "ico_pc: the run ended: watchdog\n") != NULL);
#if defined(__linux__)
        CHECK(strstr(s, "test: box: ICO PC stopped responding, so it was closed.") != NULL);
#endif
        CHECK(read_file(act)[0] == '\0');
        {
            /* a freeze, not a hang: the watchdog's mark beside the file
               (review 2 N5); a GPU hang above wrote none (it is a loss) */
            char wdm[320];
            FILE *wf;
            snprintf(wdm, sizeof wdm, "%s-watchdog.txt", act);
            wf = fopen(wdm, "rb");
            CHECK(wf != NULL);
            if (wf != NULL) {
                fclose(wf);
            }
            remove(wdm);
        }
        if (fails) {
            printf("--- hangnot log ---\n%s\n", read_file(log));
        }
        remove(act);
        remove(ends);
        /* the GPU hang limit (issue 123: ico_diag_set_gpu_hang_limit, 2 s
           here): the GPU hang's end comes at the limit, not at the later
           limit (60 s), its WATCHDOG line naming the submission and the
           limit, the rest the hang's (the dump, the hang's loss line) */
        r = run(argv[0], "hanglimit", log);
        s = read_file(log);
        CHECK(r == 4);
        CHECK(strstr(s, "GPU hang limit 2.0 s for one wait for the GPU (0 = off)") != NULL);
        CHECK(strstr(s, "ico_pc: WATCHDOG: the GPU: submission 263 not finished after 60 s "
                        "(limit 2 s); the newest is 263, the newest seen finished 262\nico_pc: "
                        "the graphics driver did not finish the picture (submission 263 has not "
                        "finished after a 60 s wait)\n") != NULL);
        CHECK(strstr(s, "test: hang dump\n") != NULL);
        CHECK(strstr(s, "ico_pc: the run ended: the graphics driver stopped responding "
                        "(watchdog)\n") != NULL);
        CHECK(strstr(s, "test: the watchdog did not fire") == NULL);
        CHECK(strstr(s, "no new Main tick") == NULL);
        CHECK(strcmp(read_file(act),
                     "test 1\n\nloss dump (the driver hung): /logs/loss-hang.zip") == 0);
        if (fails) {
            printf("--- hanglimit log ---\n%s\n", read_file(log));
        }
        remove(act);
        remove(ends);
        /* issue 243: a driver known to be slow and alive (driver_child) */
        r = run(argv[0], "slowdriver", log);
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "test: noted 1\n") != NULL && strstr(s, "test: taken back 1\n") != NULL);
        CHECK(strstr(s, "test: lazy 1\n") != NULL);
        CHECK(strstr(s, "test: hang dump\n") == NULL && strstr(s, "WATCHDOG") == NULL);
        if (fails) {
            printf("--- slowdriver log ---\n%s\n", read_file(log));
        }
        remove(act);
        remove(ends);
        r = run(argv[0], "slowlost", log);
        s = read_file(log);
        CHECK(r == 0 && strstr(s, "test: still noted 1\n") != NULL);
        CHECK(strstr(s, "the loss noted stays") != NULL);
        CHECK(strstr(s, "taken back") == NULL && strstr(s, "the game goes on") == NULL);
        remove(act);
        remove(ends);
        r = run(argv[0], "blockeddraw", log);
        s = read_file(log);
        CHECK(r == 4);
        {
            static const char fired[] = "WATCHDOG: the graphics driver: a pipeline's first draw "
                                        "has not returned after ";
            const char *at = strstr(s, fired);
            const int secs = at != NULL ? atoi(at + sizeof fired - 1) : 0;
            CHECK(secs >= 5 && secs <= 60); /* 4 s and the hang limit, on a loaded machine too */
        }
        CHECK(strstr(s, "test: hang dump\n") != NULL);
        CHECK(strstr(s, "ico_pc: the run ended: the graphics driver stopped responding "
                        "(watchdog)\n") != NULL);
        CHECK(strstr(read_file(act), "loss dump (the driver hung): ") != NULL);
        if (fails) {
            printf("--- blockeddraw log ---\n%s\n", read_file(log));
        }
        remove(act);
        remove(ends);
        clear_dir(rdir);
        rmdir(rdir);
    }
#if defined(__linux__) && !defined(__ANDROID__)
    /* a restart inside an AppImage starts the AppImage file (its mount
       ends with the restart's execve), with APPIMAGE trusted as
       host_fs.h ico_appimage_file trusts it: APPDIR a folder the program
       lies under (here diag_test's own folder stands in for the mount);
       otherwise the program itself */
    {
        char self[512], dir[512], cwd[400], file[480], want[560];
        const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
        FILE *f;

        CHECK(n > 1 && getcwd(cwd, sizeof cwd) != NULL);
        if (n > 1 && getcwd(cwd, sizeof cwd) != NULL) {
            self[n] = '\0';
            snprintf(dir, sizeof dir, "%s", self);
            if (strrchr(dir, '/') != NULL) {
                *strrchr(dir, '/') = '\0';
            }
            snprintf(file, sizeof file, "%s/diag_test_%d.AppImage", cwd, (int)getpid());
            f = fopen(file, "wb");
            CHECK(f != NULL);
            if (f != NULL) {
                fputs("not an AppImage\n", f);
                fclose(f);
            }
            setenv("APPIMAGE", file, 1);
            setenv("APPDIR", dir, 1);
            r = run(argv[0], "relaunchexe", log);
            snprintf(want, sizeof want, "test: relaunch program %s\n", file);
            CHECK(r == 0 && strstr(read_file(log), want) != NULL);
            /* APPIMAGE not trusted (APPDIR missing): the program itself */
            setenv("APPDIR", "/diag_test_no_such_folder", 1);
            r = run(argv[0], "relaunchexe", log);
            snprintf(want, sizeof want, "test: relaunch program %s\n", self);
            CHECK(r == 0 && strstr(read_file(log), want) != NULL);
            /* no AppImage */
            unsetenv("APPIMAGE");
            unsetenv("APPDIR");
            r = run(argv[0], "relaunchexe", log);
            CHECK(r == 0 && strstr(read_file(log), want) != NULL);
            if (fails) {
                printf("--- relaunchexe log ---\n%s\n", read_file(log));
            }
            remove(file);
        }
    }
#endif
    /* the start-up activity file */
    {
        char act[300], ends[320], bgmark[320];
        act_path(act, sizeof act, log);
        /* the counts of ends in a row and the background mark, beside it */
        snprintf(ends, sizeof ends, "%s-ends.txt", act);
        snprintf(bgmark, sizeof bgmark, "%s-background.txt", act);
        remove(act);
        remove(ends);
        remove(bgmark);
        /* no file: not lazy; the start-up set's note stays after a
           cleared note and when the run just ends */
        r = run(argv[0], "actrecord", log);
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "test: lazy 0") != NULL);
        CHECK(strstr(s, "the previous run ended while") == NULL);
        s = read_file(act);
        CHECK(strcmp(s, "test 1\n" BATCH_NOTE) == 0);
        /* the next start names it, deletes it and is lazy; its own note
           replaces the file's */
        r = run(argv[0], "actlazy", log);
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: the previous run ended while: " BATCH_NOTE "\n") != NULL);
        CHECK(strstr(s, "test: lazy 1") != NULL);
        s = read_file(act);
        CHECK(strcmp(s, "test 1\ncreating pipeline fog test") == 0);
        /* a lazy run ended between two creations: the line between them,
           and the next start is lazy again (no further step) */
        setenv("ICO_TEST_ACT_BETWEEN", "1", 1);
        r = run(argv[0], "actlazy", log);
        unsetenv("ICO_TEST_ACT_BETWEEN");
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: the previous run ended while: creating pipeline fog test\n") !=
              NULL);
        CHECK(strstr(s, "test: lazy 1") != NULL);
        s = read_file(act);
        CHECK(strstr(s, "none was being created") != NULL);
        r = run(argv[0], "actnext", log);
        s = read_file(log);
        CHECK(strstr(s, "ended while: running with the pipelines created as the frames need "
                        "them") != NULL);
        CHECK(strstr(s, "test: lazy 1") != NULL);
        /* ... which deleted it: the start after is not lazy */
        r = run(argv[0], "actnext", log);
        s = read_file(log);
        CHECK(strstr(s, "test: lazy 0") != NULL);
        CHECK(strstr(s, "the previous run ended while") == NULL);
        /* a normal end of the set deletes the file */
        r = run(argv[0], "actclean", log);
        CHECK(r == 0);
        {
            FILE *f = fopen(act, "rb");
            CHECK(f == NULL);
            if (f != NULL) {
                fclose(f);
            }
        }
        /* review finding 2: the creation limit's mark (Android writes it;
           here by hand): every start of the version that wrote it takes
           the plain VU entries and keeps it; a start of another version
           deletes it and says so */
        {
            char stall[320];
            FILE *f;
            snprintf(stall, sizeof stall, "%s-stall.txt", act);
            f = fopen(stall, "wb");
            if (f != NULL) {
                fputs("test 1\ncreating pipeline vu_main_vs merge 7\n", f);
                fclose(f);
            }
            r = run(argv[0], "actstall", log);
            s = read_file(log);
            CHECK(r == 0);
            CHECK(strstr(s, "test: stall end 1\n") != NULL);
            CHECK(strstr(s, "ico_pc: a run of this version ended when the graphics driver did not "
                            "return from creating a pipeline (creating pipeline vu_main_vs merge "
                            "7): every start of this version takes the plain VU vertex shaders") !=
                  NULL);
            r = run(argv[0], "actstall", log);
            CHECK(strstr(read_file(log), "test: stall end 1\n") != NULL);
            setenv("ICO_TEST_ACT_VERSION", "test 2", 1);
            r = run(argv[0], "actstall", log);
            unsetenv("ICO_TEST_ACT_VERSION");
            s = read_file(log);
            CHECK(strstr(s, "test: stall end 0\n") != NULL);
            CHECK(strstr(s, "ico_pc: version test 1 ended a run when the graphics driver did not "
                            "return from creating a pipeline (creating pipeline vu_main_vs merge "
                            "7); this version tries the extended VU vertex shaders again") != NULL);
            f = fopen(stall, "rb");
            CHECK(f == NULL);
            if (f != NULL) {
                fclose(f);
            }
            r = run(argv[0], "actstall", log);
            CHECK(strstr(read_file(log), "test: stall end 0\n") != NULL);
            remove(act);
        }
        /* review 2 N5: a run the watchdog ended (the game stopped
           responding, no GPU wait) leaves its mark; the next start reads
           it (the robust step counts it as an unclean end), says so and
           deletes it */
        {
            char wd[320];
            FILE *f;
            snprintf(wd, sizeof wd, "%s-watchdog.txt", act);
            remove(wd);
            r = run(argv[0], "wdmark", log);
            CHECK(r == 4);
            f = fopen(wd, "rb");
            CHECK(f != NULL);
            if (f != NULL) {
                fclose(f);
            }
            r = run(argv[0], "actwd", log);
            s = read_file(log);
            CHECK(r == 0);
            CHECK(strstr(s, "test: watchdog end 1\n") != NULL);
            CHECK(strstr(s, "ico_pc: the previous run (version test 1) was ended by the "
                            "watchdog: no Main tick 1 s after boot started") != NULL);
            f = fopen(wd, "rb");
            CHECK(f == NULL);
            if (f != NULL) {
                fclose(f);
            }
            r = run(argv[0], "actwd", log);
            CHECK(strstr(read_file(log), "test: watchdog end 0\n") != NULL);
            remove(act);
        }
        /* a lazy run's clean exit keeps the file: the next start of the
           same version is lazy too */
        run(argv[0], "actrecord", log);
        r = run(argv[0], "actlazyexit", log);
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "test: lazy 1") != NULL);
        s = read_file(act);
        CHECK(strcmp(s, "test 1\nexited with the pipelines created as the frames needed them") ==
              0);
        r = run(argv[0], "actnext", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run created the pipelines as the frames needed "
                        "them; this one does too\n") != NULL);
        CHECK(strstr(s, "the previous run ended while") == NULL);
        CHECK(strstr(s, "test: lazy 1") != NULL);
        /* another version tries the start-up set again (and deletes the
           file); an end while making the pipelines counts whatever the
           version, so its line leaves the policy to the count's line */
        run(argv[0], "actrecord", log);
        setenv("ICO_TEST_ACT_VERSION", "test 2", 1);
        r = run(argv[0], "actnext", log);
        unsetenv("ICO_TEST_ACT_VERSION");
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: the previous run ended while: " BATCH_NOTE
                        " (version test 1); a Vulkan renderer keeps that version's graphics "
                        "cache when both have the same shaders\n") != NULL);
        CHECK(strstr(s, "trying the start-up set again") == NULL);
        CHECK(strstr(s, "test: lazy 0") != NULL);
        run(argv[0], "actrecord", log);
        run(argv[0], "actlazyexit", log);
        setenv("ICO_TEST_ACT_VERSION", "test 2", 1);
        r = run(argv[0], "actnext", log);
        unsetenv("ICO_TEST_ACT_VERSION");
        s = read_file(log);
        CHECK(
            strstr(s,
                   "ico_pc: the previous run (version test 1) created the pipelines as the "
                   "frames needed them; trying the start-up set again on test 2 (a Vulkan renderer "
                   "keeps that version's graphics cache when both have the same shaders, else "
                   "this start prepares the graphics from nothing)\n") != NULL);
        CHECK(strstr(s, "test: lazy 0") != NULL);
        {
            FILE *f = fopen(act, "rb");
            CHECK(f == NULL);
            if (f != NULL) {
                fclose(f);
            }
        }
        /* a restart after a driver crash: logged and deleted, its own step
           decides (not lazy) */
        run(argv[0], "actrecord", log);
        r = run(argv[0], "actrelaunch", log);
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: the previous run ended while: creating pipelines 1-4 of 9") !=
              NULL);
        CHECK(strstr(s, "test: lazy 0") != NULL);
        {
            FILE *f = fopen(act, "rb");
            CHECK(f == NULL);
            if (f != NULL) {
                fclose(f);
            }
        }
        /* a start that ended inside a batch of an older version's extended
           VU variants (the retired kind): the next start reads the note
           (any version, relaunch or not) and names it; another version's
           tries the set again, the same version's is lazy, as any
           pipeline's end (the counted kind, below) */
        r = run(argv[0], "actvuext", log);
        CHECK(r == 0);
        s = read_file(act);
        CHECK(strcmp(s, "test 1\n" VU_EXT_NOTE) == 0);
        r = run(argv[0], "actnext", log);
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: the previous run ended while: " VU_EXT_NOTE "\n") != NULL);
        CHECK(strstr(s, "test: lazy 1") != NULL);
        run(argv[0], "actvuext", log);
        setenv("ICO_TEST_ACT_VERSION", "test 2", 1);
        r = run(argv[0], "actnext", log);
        unsetenv("ICO_TEST_ACT_VERSION");
        s = read_file(log);
        CHECK(strstr(s, "test: lazy 0") != NULL);
        run(argv[0], "actvuplain", log);
        r = run(argv[0], "actnext", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run ended while: " VU_PLAIN_NOTE "\n") != NULL);
        CHECK(strstr(s, "test: lazy 1") != NULL);
        /* the next start found no file */
        r = run(argv[0], "actnext", log);
        s = read_file(log);
        CHECK(strstr(s, "test: lazy 0") != NULL);
        /* the plain batches' compile times survive the freeze in an
           extended one: the file holds them after the note, and the next
           start logs each with the version, then the note */
        r = run(argv[0], "actvutimes", log);
        CHECK(r == 0);
        s = read_file(act);
        CHECK(strcmp(s, "test 1\n" VU_EXT_NOTE "\ncompiled: " VU_TIMES_1
                        "\ncompiled: " VU_TIMES_2) == 0);
        r = run(argv[0], "actnext", log);
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: the previous run (version test 1) compiled: " VU_TIMES_1 "\n") !=
              NULL);
        CHECK(strstr(s, "ico_pc: the previous run (version test 1) compiled: " VU_TIMES_2 "\n") !=
              NULL);
        CHECK(strstr(s, "ico_pc: the previous run ended while: " VU_EXT_NOTE "\n") != NULL);
        /* a set that completed leaves no file and no times */
        run(argv[0], "actvutimesdone", log);
        r = run(argv[0], "actnext", log);
        s = read_file(log);
        CHECK(strstr(s, "compiled: ") == NULL);
        CHECK(strstr(s, "test: lazy 0") != NULL);
        /* issues 93 and 107: a start that ended inside a 2D batch of the
           set: the file keeps the note and the finished batch's line (its
           memory and pipeline cache); the next start logs both, the last
           batch again, and counts the end: the first in a row makes that
           start lazy for that start only, nothing written */
        remove(ends);
        r = run(argv[0], "act2dbatch", log);
        CHECK(r == 0);
        s = read_file(act);
        CHECK(strcmp(s, "test 1\n" NOTE_2D "\nset: careful\ncompiled: " TIMES_2D) == 0);
        setenv("ICO_TEST_THEN", "die", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: the previous run (version test 1) compiled: " TIMES_2D "\n") !=
              NULL);
        CHECK(strstr(s, "ico_pc: the previous run's last finished batch: " TIMES_2D "\n") != NULL);
        CHECK(strstr(s, "ico_pc: the previous run ended while: " NOTE_2D "\n") != NULL);
        CHECK(strstr(s, "ico_pc: starts in a row that ended while preparing the graphics (the "
                        "pipelines): 1\n") != NULL);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "ico_pc: the previous start ended while preparing the graphics (" NOTE_2D
                        "); this start only makes the pipelines as the game needs them, with no "
                        "start-up set (nothing is written to config.toml); if this start also "
                        "ends while preparing them, [dev] pipeline_set = \"lazy\" is written for "
                        "good\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 4\n") != NULL);
        /* ... and that lazy run also ended inside a pipeline: the second in
           a row writes [dev] pipeline_set = "lazy" for good and says so */
        s = read_file(act);
        CHECK(strcmp(s, "test 1\ncreating pipeline fog test") == 0);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: starts in a row that ended while preparing the graphics (the "
                        "pipelines): 2\n") != NULL);
        CHECK(strstr(s, "test: config write dev.pipeline_set = lazy\n") != NULL);
        CHECK(strstr(s, "ico_pc: the previous start ended while preparing the graphics (creating "
                        "pipeline fog test); this start and every start after it make the "
                        "pipelines as the game needs them, with no start-up set ([dev] "
                        "pipeline_set = \"lazy\" in config.toml); delete that line to try the "
                        "start-up set again\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 3\n") != NULL);
        /* any version's end counts (the setting outlives the version) */
        run(argv[0], "act2dbatch", log);
        setenv("ICO_TEST_ACT_VERSION", "test 2", 1);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: lazy 0\n") != NULL);
        CHECK(strstr(s, "ico_pc: the previous run ended while: " NOTE_2D
                        " (version test 1); a Vulkan renderer keeps that version's graphics "
                        "cache when both have the same shaders\n") != NULL);
        CHECK(strstr(s, "trying the start-up set again") == NULL);
        CHECK(strstr(s, "this start only makes the pipelines as the game needs them") != NULL);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "test: pipeline set 4\n") != NULL);
        run(argv[0], "act2dbatch", log);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_ACT_VERSION");
        s = read_file(log);
        CHECK(strstr(s, "test: config write dev.pipeline_set = lazy\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 3\n") != NULL);
        /* the setting could not be written: this start only, and the
           count stays, so the next end in a row is due again */
        remove(ends);
        run(argv[0], "act2dbatch", log);
        run(argv[0], "actpipeset", log);
        run(argv[0], "act2dbatch", log);
        setenv("ICO_TEST_PERSIST_FAIL", "1", 1);
        setenv("ICO_TEST_THEN", "die", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        unsetenv("ICO_TEST_PERSIST_FAIL");
        s = read_file(log);
        CHECK(strstr(s, "("
                        "[dev] pipeline_set = \"lazy\" in config.toml, which could not be "
                        "written: this start only)") != NULL);
        CHECK(strstr(s, "test: pipeline set 3\n") != NULL);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: starts in a row that ended while preparing the graphics (the "
                        "pipelines): 3\n") != NULL);
        CHECK(strstr(s, "test: config write dev.pipeline_set = lazy\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 3\n") != NULL);
        CHECK(read_file(ends)[0] == '\0');
        /* ... and that start's lazy run says "for this start only", so the
           start after a clean exit tries the set again */
        run(argv[0], "act2dbatch", log);
        run(argv[0], "actpipeset", log);
        run(argv[0], "act2dbatch", log);
        setenv("ICO_TEST_PERSIST_FAIL", "1", 1);
        setenv("ICO_TEST_THEN", "clean", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        unsetenv("ICO_TEST_PERSIST_FAIL");
        s = read_file(act);
        CHECK(strcmp(s, "test 1\nexited with the pipelines created as the frames needed them for "
                        "that start only") == 0);
        CHECK(read_file(ends)[0] == '\0');
        /* a count that cannot be written is said once */
        mkdir(ends, 0755);
        run(argv[0], "act2dbatch", log);
        r = run(argv[0], "actpipeset", log);
        rmdir(ends);
        s = read_file(log);
        {
            char want[512];
            snprintf(want, sizeof want,
                     "ico_pc: the count of starts that ended while preparing the graphics could "
                     "not be written to %s (pipelines 1, vertex pre-pass 0, device losses 0)\n",
                     ends);
            CHECK(strstr(s, want) != NULL);
        }
        CHECK(strstr(s, "test: pipeline set 4\n") != NULL);
        remove(ends);
        /* a lazy run for that start only that exited cleanly: its file says
           so, the next start tries the set again, and the row is cleared
           (the next end is the first again) */
        run(argv[0], "act2dbatch", log);
        setenv("ICO_TEST_THEN", "clean", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(log);
        CHECK(strstr(s, "test: pipeline set 4\n") != NULL);
        s = read_file(act);
        CHECK(strcmp(s, "test 1\nexited with the pipelines created as the frames needed them for "
                        "that start only") == 0);
        CHECK(read_file(ends)[0] == '\0');
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run made the pipelines as the frames needed them "
                        "for that start only; this one tries the start-up set again\n") != NULL);
        CHECK(strstr(s, "test: lazy 0\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
        run(argv[0], "act2dbatch", log);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "test: pipeline set 4\n") != NULL);
        /* ... one that ended between two creations: the same, and the row
           is broken (not an end while preparing the graphics) */
        remove(ends);
        run(argv[0], "act2dbatch", log);
        setenv("ICO_TEST_THEN", "between", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(act);
        CHECK(strcmp(s, "test 1\nrunning with the pipelines created as the frames need them for "
                        "this start only (none was being created)") == 0);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run ended while: running with the pipelines created "
                        "as the frames need them for this start only (none was being created); "
                        "that lazy run was for that start only, so this one tries the start-up "
                        "set again\n") != NULL);
        CHECK(strstr(s, "ico_pc: the previous run made the pipelines") == NULL);
        CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
        run(argv[0], "act2dbatch", log);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "test: pipeline set 4\n") != NULL);
        /* a restart after a crash report takes its own step: nothing
           counted or written */
        remove(ends);
        run(argv[0], "act2dbatch", log);
        r = run(argv[0], "actpipesetrelaunch", log);
        s = read_file(log);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "starts in a row") == NULL);
        CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
        /* an end while the app was in the background (the lifecycle's
           event): the mark names where, the next start says it is not
           counted and builds the set; the mark is deleted, and it breaks
           the row (the next end is the first again) */
        run(argv[0], "act2dbatch", log);
        run(argv[0], "actpipeset", log);
        setenv("ICO_TEST_BACKGROUND", "bg", 1);
        r = run(argv[0], "act2dbatch", log);
        unsetenv("ICO_TEST_BACKGROUND");
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the app went to the background at pipelines 201 of 527 of the "
                        "start-up set; an end there is not counted as one while preparing the "
                        "graphics\n") != NULL);
        s = read_file(bgmark);
        CHECK(strcmp(s, "test 1\nbackground: the app went to the background at pipelines 201 "
                        "of 527 of the start-up set\n") == 0);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run ended while: " NOTE_2D ", in the background "
                        "(the app went to the background at pipelines 201 of 527 of the "
                        "start-up set); the system ends apps there, so it is not counted as an "
                        "end while preparing the graphics: the start-up set as usual\n") != NULL);
        CHECK(strstr(s, "starts in a row") == NULL);
        CHECK(strstr(s, "test: lazy 0\n") != NULL);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
        CHECK(read_file(bgmark)[0] == '\0');
        run(argv[0], "act2dbatch", log);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: pipeline set 4\n") != NULL);
        /* ... Android's onTrimMemory(20) marks it too, from its own thread,
           and the line the activity file never got is logged from the
           mark */
        remove(ends);
        setenv("ICO_TEST_BACKGROUND", "trim20", 1);
        run(argv[0], "act2dbatch", log);
        unsetenv("ICO_TEST_BACKGROUND");
        /* the mark is set once: the lifecycle's event after it logs
           nothing, and the system's line stays in the mark */
        s = read_file(log);
        {
            const char *first = strstr(s, "ico_pc: the app went to the background ");
            CHECK(first != NULL);
            CHECK(first == NULL ||
                  strstr(first + 1, "ico_pc: the app went to the background ") == NULL);
        }
        CHECK(strstr(read_file(bgmark), "\nsystem: the app's screen was hidden (onTrimMemory "
                                        "level 20, ") != NULL);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run was told by the system in the background: the "
                        "app's screen was hidden (onTrimMemory level 20, ") != NULL);
        CHECK(strstr(s, ", in the background (the app went to the background at pipelines 201 "
                        "of 527 of the start-up set); the system ends apps there") != NULL);
        CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
        /* ... back in the foreground first: the mark is deleted and the
           end counts */
        setenv("ICO_TEST_BACKGROUND", "back", 1);
        run(argv[0], "act2dbatch", log);
        unsetenv("ICO_TEST_BACKGROUND");
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: back in the foreground; the background mark is deleted\n") !=
              NULL);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "in the background (") == NULL);
        CHECK(strstr(s, "test: pipeline set 4\n") != NULL);
        /* a rule that already holds for the pipelines (the persist call's
           table; the window passes none now that the device table's rule
           is the careful set, so this keeps the rule's lines tested): the
           second end in a row writes nothing and says why, and the row is
           cleared */
        run(argv[0], "act2dbatch", log);
        setenv("ICO_TEST_TABLE_LAZY", "Adreno 740, issues 93 and 107", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_TABLE_LAZY");
        s = read_file(log);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "ico_pc: the second start in a row ended while preparing the graphics "
                        "(" NOTE_2D "); [dev] pipeline_set = \"lazy\" is not written to "
                        "config.toml: the device table already makes the pipelines as the game "
                        "needs them on this device (Adreno 740, issues 93 and 107)\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 3\n") != NULL);
        CHECK(read_file(ends)[0] == '\0');
        /* ... and the first: no line promises a setting, and its lazy run
           follows the table, not "this start only" */
        run(argv[0], "act2dbatch", log);
        setenv("ICO_TEST_TABLE_LAZY", "Adreno 740, issues 93 and 107", 1);
        setenv("ICO_TEST_THEN", "between", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        unsetenv("ICO_TEST_TABLE_LAZY");
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous start ended while preparing the graphics (" NOTE_2D
                        "); nothing is counted or written to config.toml: the device table "
                        "already makes the pipelines as the game needs them on this device "
                        "(Adreno 740, issues 93 and 107)\n") != NULL);
        CHECK(strstr(s, "written for good") == NULL);
        CHECK(strstr(s, "makes the setting permanent") == NULL);
        CHECK(read_file(ends)[0] == '\0');
        s = read_file(act);
        CHECK(strcmp(s, "test 1\nrunning with the pipelines created as the frames need them "
                        "(none was being created)") == 0);
        /* a lazy run ended in the background between two creations: the
           next start says so */
        remove(ends);
        run(argv[0], "act2dbatch", log);
        setenv("ICO_TEST_THEN", "betweenbg", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run was in the background when it ended (the app "
                        "went to the background with 0 pipelines made)\n") != NULL);
        CHECK(strstr(s, "that lazy run was for that start only") != NULL);
        /* the app in the background before the recording began (Home while
           the renderer starts): marked when it begins */
        remove(ends);
        setenv("ICO_TEST_BACKGROUND", "early", 1);
        r = run(argv[0], "act2dbatch", log);
        unsetenv("ICO_TEST_BACKGROUND");
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the app was in the background before preparing the graphics "
                        "began (with 0 pipelines made); an end there is not counted as one while "
                        "preparing the graphics\n") != NULL);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, ", in the background (the app was in the background before preparing the "
                        "graphics began (with 0 pipelines made)); the system ends apps there") !=
              NULL);
        CHECK(strstr(s, "starts in a row") == NULL);
        CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
        /* the careful set (window_host.c): a full set's end makes the next
           start, and only it, make the set the careful way (nothing
           written); that careful start's file says so, and its end too is
           the second in a row: [dev] pipeline_set = "lazy" for good */
        remove(ends);
        setenv("ICO_TEST_FULL_SET", "1", 1);
        r = run(argv[0], "act2dbatch", log);
        unsetenv("ICO_TEST_FULL_SET");
        s = read_file(act);
        CHECK(strcmp(s, "test 1\n" NOTE_2D "\ncompiled: " TIMES_2D) == 0);
        setenv("ICO_TEST_THEN", "die", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: starts in a row that ended while preparing the graphics (the "
                        "pipelines): 1\n") != NULL);
        CHECK(strstr(s, "ico_pc: the previous start ended while preparing the graphics (" NOTE_2D
                        "); this start only makes the start-up set the careful way (small "
                        "batches on one thread, the pipeline cache written after each; nothing "
                        "is written to config.toml); if this start also ends while preparing "
                        "them, [dev] pipeline_set = \"lazy\" is written for good\n") != NULL);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "test: pipeline set 5\n") != NULL);
        s = read_file(act);
        CHECK(strcmp(s, "test 1\n" NOTE_2D "\nset: careful") == 0);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: starts in a row that ended while preparing the graphics (the "
                        "pipelines): 2\n") != NULL);
        CHECK(strstr(s, "test: config write dev.pipeline_set = lazy\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 3\n") != NULL);
        CHECK(read_file(ends)[0] == '\0');
        /* ... the careful start finished: the row is cleared, the file
           deleted, and the start after makes the full set again */
        setenv("ICO_TEST_FULL_SET", "1", 1);
        run(argv[0], "act2dbatch", log);
        unsetenv("ICO_TEST_FULL_SET");
        setenv("ICO_TEST_THEN", "clean", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(log);
        CHECK(strstr(s, "test: pipeline set 5\n") != NULL);
        CHECK(read_file(act)[0] == '\0');
        CHECK(read_file(ends)[0] == '\0');
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "starts in a row") == NULL);
        CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
        /* ... a careful set's first end (its file says "set: careful", the
           device table's or the setting's) makes the next start lazy, for
           that start only (above: pipeline set 4); with [dev] pipeline_set
           = "careful" and no end: the careful set */
        setenv("ICO_TEST_PIPESET", "careful", 1);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: pipeline set 6\n") != NULL);
        run(argv[0], "act2dbatch", log);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_PIPESET");
        s = read_file(log);
        CHECK(strstr(s, "test: pipeline set 4\n") != NULL);
        CHECK(strstr(s, "this start only makes the pipelines as the game needs them") != NULL);
        /* ... an older version's file without the line (an end inside its
           extended VU batch, the retired kind, counts as the pipelines'):
           the careful set for that start */
        remove(ends);
        run(argv[0], "actvuext", log);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: starts in a row that ended while preparing the graphics (the "
                        "pipelines): 1\n") != NULL);
        CHECK(strstr(s, "test: vu prepass 0\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 5\n") != NULL);
        /* ... the careful set stopped at its memory budget: the rest of
           the run records as a lazy run for that start only, the careful
           line kept; an end in a first-use pipeline is then the first in a
           row (the stop cleared it) and makes the next start lazy for that
           start only; a clean exit makes the next one try the set again */
        remove(ends);
        setenv("ICO_TEST_PIPESET", "careful", 1);
        setenv("ICO_TEST_THEN", "budget", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(act);
        CHECK(strcmp(s, "test 1\ncreating pipeline fog test\nset: careful") == 0);
        CHECK(read_file(ends)[0] == '\0');
        /* the careful set's own budget: for this start only, no resume
           part (issue 123) */
        CHECK(strstr(read_file(log), "test: resume part 0\n") != NULL);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: starts in a row that ended while preparing the graphics (the "
                        "pipelines): 1\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 4\n") != NULL);
        remove(ends);
        setenv("ICO_TEST_THEN", "budgetclean", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(act);
        CHECK(strcmp(s, "test 1\nexited with the pipelines created as the frames needed them for "
                        "that start only\nset: careful") == 0);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_PIPESET");
        s = read_file(log);
        CHECK(strstr(s, "this one tries the start-up set again") != NULL);
        CHECK(strstr(s, "test: pipeline set 6\n") != NULL);
        remove(act);
        /* issue 215: a set the size rule stopped (set_size.h) is not resumed
           by the next start: after a v0.11.7-style low-memory stop the next
           start resumes, its set is stopped by the rule (2D at pipeline 25:
           6270 MB of rest against 4942 MB), no resume part is kept, and the
           two starts after it make the whole set again and stop at the same
           place under the same measurement */
        remove(ends);
        setenv("ICO_TEST_THEN", "lowmemclean", 1);
        r = run(argv[0], "actpipeset", log);
        CHECK(strstr(read_file(log), "test: resume part 1\n") != NULL);
        setenv("ICO_TEST_THEN", "setsize", 1);
        setenv("ICO_TEST_RESUME", "1", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_RESUME");
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "test: pipeline set 7\n") != NULL && strstr(s, "test: resumed\n") != NULL);
        CHECK(strstr(s, "test: set size stop 1 at pipeline 25\n") != NULL);
        CHECK(strstr(s, "test: resume part 0\n") != NULL);
        s = read_file(act);
        CHECK(strstr(s, "set: stopped at the system's low-memory signal") == NULL);
        CHECK(strstr(s, "exited with the pipelines created as the frames needed them for that "
                        "start only") != NULL);
        for (int again = 0; again < 2; again++) {
            r = run(argv[0], "actpipeset", log);
            s = read_file(log);
            CHECK(r == 0);
            CHECK(strstr(s, "this one tries the start-up set again") != NULL);
            CHECK(strstr(s, "this start resumes them where it stopped") == NULL);
            CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
            CHECK(strstr(s, "test: set size stop 1 at pipeline 25\n") != NULL);
            CHECK(strstr(s, "test: resume part 0\n") != NULL);
        }
        unsetenv("ICO_TEST_THEN");
        CHECK(read_file(ends)[0] == '\0');
        remove(act);
        /* issue 128: the signals that stop the set */
        remove(ends);
        r = run(argv[0], "actlowstop", log);
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "test: after 5: 0\n") != NULL);
        CHECK(strstr(s, "test: after 10 before the first batch: 0\n") != NULL);
        CHECK(strstr(s, "test: after 10 past the first batch: 1 (running low)\n") != NULL);
        CHECK(strstr(s, "test: after 15: 1 (running critical)\n") != NULL);
        CHECK(strstr(s, "(onTrimMemory level 15, running critical; signal 5 of this run) at "
                        "pipelines 8 of 568 of the start-up set; memory ") != NULL);
        CHECK(strstr(s, "test: memory text: memory ") != NULL);
        CHECK(strstr(s, " MB); device ") != NULL);
        CHECK(strstr(s, " MB available of ") != NULL || strstr(s, "device memory unknown") != NULL);
        remove(act);
        /* ... the set stopped at the signal: the file keeps the line after
           the careful one through the lazy run's exit (not "for this start
           only"), the row is cleared; the next start of the version is
           lazy from it (pipeline set 7, nothing written), and its own file
           keeps the line */
        remove(ends);
        setenv("ICO_TEST_PIPESET", "careful", 1);
        setenv("ICO_TEST_THEN", "lowmemclean", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "test: low memory stop 1 (running critical)\n") != NULL);
        CHECK(strstr(s, "ico_pc: the start-up set stopped at the system's low-memory signal "
                        "(running critical); this start makes the rest as the game needs them, "
                        "and the next start resumes the set where this one stopped, in smaller "
                        "batches\n") != NULL);
        CHECK(strstr(s, "test: resume part 1\n") != NULL);
        s = read_file(act);
        CHECK(
            strncmp(
                s,
                "test 1\nexited with the pipelines created as the frames needed them\nset: "
                "careful\nset: stopped at the system's low-memory signal (running "
                "critical)"
                "; resume at pipeline 144 of 568, batches of 8, stop 1, 2026-11-09 20:45\nsystem: low memory (onTrimMemory level 15, "
                "running critical; signal 1 of this run) at pipelines 144 of 568 of the "
                "start-up set; memory ",
                strlen(
                    "test 1\nexited with the pipelines created as the frames needed "
                    "them\nset: careful\nset: stopped at the system's low-memory signal "
                    "(running critical)"
                    "; resume at pipeline 144 of 568, batches of 8, stop 1, 2026-11-09 20:45\nsystem: low memory (onTrimMemory level 15, "
                    "running critical; signal 1 of this run) at pipelines 144 of 568 of "
                    "the start-up set; memory ")) == 0);
        CHECK(read_file(ends)[0] == '\0');
        setenv("ICO_TEST_THEN", "clean", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous start stopped preparing the graphics when the system "
                        "ran low on memory (exited with the pipelines created as the frames "
                        "needed them); this start resumes them where it stopped\n") != NULL);
        CHECK(strstr(s, "test: lazy 1\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 7\n") != NULL);
        CHECK(
            strstr(s,
                   "test: prev low memory line [set: stopped at the system's low-memory "
                   "signal (running critical)"
                   "; resume at pipeline 144 of 568, batches of 8, stop 1, 2026-11-09 20:45]\n") !=
            NULL);
        CHECK(strstr(s, "test: config write") == NULL);
        s = read_file(act);
        CHECK(strcmp(s,
                     "test 1\nexited with the pipelines created as the frames needed "
                     "them\nset: stopped at the system's low-memory signal (running "
                     "critical)"
                     "; resume at pipeline 144 of 568, batches of 8, stop 1, 2026-11-09 20:45") ==
              0);
        /* ... that lazy start ended inside a first-use pipeline: the first
           end in a row, stepping from no set (lazy for that start only),
           not back to the careful set */
        setenv("ICO_TEST_THEN", "die", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(log);
        CHECK(strstr(s, "test: pipeline set 7\n") != NULL);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(
            strstr(s,
                   "ico_pc: the previous start had stopped preparing the graphics when the "
                   "system ran low on memory (set: stopped at the system's low-memory signal "
                   "(running critical)"
                   "; resume at pipeline 144 of 568, batches of 8, stop 1, 2026-11-09 20:45)\n") !=
            NULL);
        CHECK(strstr(s, "ico_pc: starts in a row that ended while preparing the graphics (the "
                        "pipelines): 1\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 4\n") != NULL);
        /* ... the stopped set's run ended between two first-use pipelines:
           lazy from the file as well; inside one: the count steps */
        remove(ends);
        setenv("ICO_TEST_THEN", "lowmem", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: pipeline set 7\n") != NULL);
        remove(ends);
        setenv("ICO_TEST_THEN", "lowmemdie", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: pipeline set 4\n") != NULL);
        /* issue 123: the signal's stop is not a floor stop; a stop at the
           free-memory floor (its figures in the line) is, and still no set
           for the start (7): the window's retry (memory_floor.h) decides on
           the driver and the cache file */
        s = read_file(log);
        CHECK(strstr(s, "test: prev floor stop 0\n") != NULL);
        remove(ends);
        {
            FILE *f = fopen(act, "wb");
            CHECK(f != NULL);
            if (f != NULL) {
                fputs("test 1\nexited with the pipelines created as the frames needed them\n"
                      "set: stopped at the system's low-memory signal (1940 MB available of 11453 "
                      "MB, floor 1947 MB)",
                      f);
                fclose(f);
            }
        }
        setenv("ICO_TEST_THEN", "clean", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(log);
        CHECK(strstr(s, "test: pipeline set 7\n") != NULL);
        CHECK(strstr(s, "test: prev floor stop 1\n") != NULL);
        CHECK(strstr(s, "test: prev floor retried 0\n") != NULL);
        remove(act);
        /* ... a start that was itself the retry and stopped at the floor
           again (its line's mark): a floor stop, and no second retry in a
           row (window_pipe_finish.c gives ico_memory_floor_retry the mark) */
        remove(ends);
        {
            FILE *f = fopen(act, "wb");
            CHECK(f != NULL);
            if (f != NULL) {
                fputs("test 1\nexited with the pipelines created as the frames needed them\n"
                      "set: stopped at the system's low-memory signal (1940 MB available of 11453 "
                      "MB, floor 1947 MB)" ICO_MEMORY_FLOOR_RETRIED_MARK,
                      f);
                fclose(f);
            }
        }
        setenv("ICO_TEST_THEN", "clean", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(log);
        CHECK(strstr(s, "test: pipeline set 7\n") != NULL);
        CHECK(strstr(s, "test: prev floor stop 1\n") != NULL);
        CHECK(strstr(s, "test: prev floor retried 1\n") != NULL);
        remove(act);
        /* issue 123: the window resumes the set of a start whose set
           stopped for memory (ICO_TEST_RESUME: window_pipe_floor_retry's
           ico_diag_startup_resume): that start records as a start-up set,
           its file without the stop line until it stops itself; a resumed
           set that finishes deletes the file (the next start makes the
           full set), one that stops again writes its own line */
        remove(ends);
        remove(act);
        setenv("ICO_TEST_THEN", "lowmemclean", 1);
        r = run(argv[0], "actpipeset", log);
        setenv("ICO_TEST_RESUME", "1", 1);
        setenv("ICO_TEST_THEN", "clean", 1);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: pipeline set 7\n") != NULL);
        CHECK(strstr(s, "test: resumed\n") != NULL);
        CHECK(read_file(act)[0] == '\0');
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: pipeline set 6\n") != NULL);
        CHECK(strstr(s, "test: prev low memory line []\n") != NULL);
        remove(act);
        setenv("ICO_TEST_THEN", "lowmemclean", 1);
        r = run(argv[0], "actpipeset", log);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: resumed\n") != NULL);
        CHECK(strstr(s, "test: resume part 1\n") != NULL);
        s = read_file(act);
        CHECK(strstr(s,
                     "\nset: stopped at the system's low-memory signal (running critical)"
                     "; resume at pipeline 144 of 568, batches of 8, stop 1, 2026-11-09 20:45\n") !=
              NULL);
        CHECK(strstr(s, ")" ICO_MEMORY_FLOOR_RETRIED_MARK) == NULL);
        unsetenv("ICO_TEST_RESUME");
        unsetenv("ICO_TEST_THEN");
        remove(act);
        /* ... another version tries the set again */
        remove(ends);
        setenv("ICO_TEST_THEN", "lowmemclean", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        setenv("ICO_TEST_ACT_VERSION", "test 2", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_ACT_VERSION");
        unsetenv("ICO_TEST_PIPESET");
        s = read_file(log);
        CHECK(strstr(s, "test: pipeline set 6\n") != NULL);
        remove(act);
        remove(ends);
        /* the record path's drawing shaders (vu_main_vs): the pre-pass's
           kind (the retired extended VU kind folds into it) */
        remove(ends);
        run(argv[0], "actvumain", log);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: starts in a row that ended while preparing the graphics (the "
                        "vertex pre-pass): 1\n") != NULL);
        CHECK(strstr(s, "test: vu prepass 1\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
        remove(ends);
        /* an end inside the skin check's start-up probe (issue 163): not
           an end while making the pipelines nor the pre-pass's (the window
           turns the check off, window_host.c), the set as usual */
        remove(act);
        run(argv[0], "actskinprobe", log);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run ended while: " SKIN_PROBE_NOTE) != NULL);
        CHECK(strstr(s, "starts in a row that ended while preparing the graphics") == NULL);
        CHECK(strstr(s, "test: vu prepass 0\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
        CHECK(startup_retry_note_has_skin_probe(SKIN_PROBE_NOTE));
        remove(act);
        remove(ends);
        /* issue 179: the loss at the lifecycle's GPU wait as the app went
           to the background, the process then ended there by the system
           (the reporter's 5-minute v0.11.6 run: "no lost start" at the
           next): counted at the wait, so the next start takes the loss
           steps; the system ending the app in the background without a
           loss counts nothing */
        remove(act);
        remove(ends);
        setenv("ICO_TEST_THEN", "bgkill", 1);
        run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_THEN");
        CHECK(read_file(act)[0] == '\0'); /* the set's end removed it, nothing wrote it again */
        run(argv[0], "actlossnext", log);
        s = read_file(log);
        CHECK(strstr(s, "test: losses 0, robust as set\n") != NULL);
        CHECK(strstr(s, "lost the graphics device: ") == NULL);
        setenv("ICO_TEST_THEN", "bgloss", 1);
        run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_THEN");
        CHECK(strstr(read_file(log),
                     "ico_pc: the graphics device was lost at the GPU wait as the app went to the "
                     "background; counted now as a start that lost it (the system may end the "
                     "app there before the game notices; the next start takes the loss "
                     "steps)\n") != NULL);
        CHECK(strcmp(read_file(act), "test 1\n\ngraphics device lost, no loss dump") == 0);
        r = run(argv[0], "actlossnext", log);
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: starts in a row that lost the graphics device: 1\n") != NULL);
        CHECK(strstr(s, "test: losses 1, robust this start\n") != NULL);
        CHECK(strstr(s, "test: loss row 1, ICO_LOSS_ROW 1\n") != NULL);
        if (fails) {
            printf("--- background loss log ---\n%s\n", read_file(log));
        }
        remove(act);
        remove(ends);
        /* Android's next start after a device loss: robust access for that
           start only; its end without a loss leaves the row, the start
           after (robust access off again) losing it is the second in a
           row: [dev] gpu_robust = true for good, the row cleared */
        remove(act);
        run(argv[0], "actlossnext", log);
        s = read_file(log);
        CHECK(strstr(s, "test: losses 0, robust as set\n") != NULL);
        CHECK(strstr(s, "lost the graphics device: ") == NULL);
        setenv("ICO_TEST_THEN", "loss", 1);
        run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_THEN");
        CHECK(strcmp(read_file(act), "test 1\n\ngraphics device lost, no loss dump") == 0);
        r = run(argv[0], "actlossnext", log);
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: starts in a row that lost the graphics device: 1\n") != NULL);
        CHECK(strstr(s, "ico_pc: the previous start lost the graphics device; this start only "
                        "checks the bounds of every buffer and image read (robust access; "
                        "nothing is written to config.toml); if a start loses it again before "
                        "one runs without a loss, [dev] gpu_robust = true is written for "
                        "good\n") != NULL);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "test: losses 1, robust this start\n") != NULL);
        CHECK(strstr(read_file(ends), "loss 1\n") != NULL);
        CHECK(strstr(read_file(ends), "loss_robust 1\n") != NULL);
        setenv("ICO_TEST_THEN", "loss", 1);
        r = run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(log);
        CHECK(strstr(s, "test: losses 0, robust as set\n") != NULL);
        CHECK(strstr(read_file(ends), "loss 1\n") != NULL);
        CHECK(strstr(read_file(ends), "loss_robust 0\n") != NULL);
        r = run(argv[0], "actlossnext", log);
        s = read_file(log);
        /* the start between ran robust without a loss: for the loss ladder
           the losses are not in a row (1), for robust access the second (2) */
        CHECK(strstr(s, "ico_pc: starts in a row that lost the graphics device: 1 (2 counted for "
                        "robust access)\n") != NULL);
        CHECK(strstr(s, "test: loss row 1, ICO_LOSS_ROW 1\n") != NULL);
        CHECK(strstr(s, "test: config write dev.gpu_robust = true\n") != NULL);
        CHECK(strstr(s, "ico_pc: the graphics device was lost in two starts in a row; this start "
                        "and every start after it check the bounds of every buffer and image "
                        "read ([dev] gpu_robust = true in config.toml); delete that line to turn "
                        "it off again\n") != NULL);
        CHECK(strstr(s, "test: losses 2, robust for good\n") != NULL);
        /* the row stays at the start that wrote the setting (review M5:
           before v0.11.4 it went back to 0 there) */
        CHECK(strstr(read_file(ends), "loss 2\n") != NULL);
        CHECK(strstr(read_file(ends), "loss_row 1\n") != NULL);
        /* ... the robust start itself losing it is the second too */
        setenv("ICO_TEST_THEN", "loss", 1);
        run(argv[0], "actlossnext", log);
        r = run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_THEN");
        CHECK(strstr(read_file(log), "test: losses 1, robust this start\n") != NULL);
        r = run(argv[0], "actlossnext", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: starts in a row that lost the graphics device: 2\n") != NULL);
        CHECK(strstr(s, "test: losses 2, robust for good\n") != NULL);
        CHECK(strstr(s, "test: loss row 2, ICO_LOSS_ROW 2\n") != NULL);
        /* ... a start without a loss that did not run robust breaks the
           row: the start after the robust one keeps it (that one ran with
           robust access), the start after that one clears it */
        setenv("ICO_TEST_THEN", "loss", 1);
        run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_THEN");
        run(argv[0], "actlossnext", log); /* robust for this start, no loss */
        run(argv[0], "actlossnext", log); /* robust off, no loss */
        s = read_file(log);
        CHECK(strstr(s, "test: losses 0, robust as set\n") != NULL);
        CHECK(strstr(read_file(ends), "loss 1\n") != NULL);
        run(argv[0], "actlossnext", log);
        CHECK(read_file(ends)[0] == '\0');
        /* ... the write fails: robust access for this start only, the
           count stays */
        setenv("ICO_TEST_THEN", "loss", 1);
        run(argv[0], "actlossnext", log);
        run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_THEN");
        setenv("ICO_TEST_PERSIST_FAIL", "1", 1);
        r = run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_PERSIST_FAIL");
        s = read_file(log);
        CHECK(strstr(s, "([dev] gpu_robust = true in config.toml, which could not be written: "
                        "this start only)") != NULL);
        CHECK(strstr(s, "test: losses 2, robust this start\n") != NULL);
        CHECK(strstr(read_file(ends), "loss 2\n") != NULL);
        remove(ends);
        /* ... the player set gpu_robust: nothing written, robust access as
           set, but the row counts on (since v0.11.4: before it the row went
           back to 0 every start, so the loss ladder could never pass one)
           and the ladder's count reaches the backend, 1 then 2 */
        setenv("ICO_TEST_THEN", "loss", 1);
        run(argv[0], "actlossnext", log);
        s = read_file(log);
        CHECK(strstr(s, "test: loss row 0, ICO_LOSS_ROW unset\n") != NULL);
        CHECK(strstr(s, "loss ladder") == NULL);
        setenv("ICO_TEST_ROBUST_SAID", "[dev] gpu_robust", 1);
        r = run(argv[0], "actlossnext", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: starts in a row that lost the graphics device: 1\n") != NULL);
        CHECK(strstr(s, "ico_pc: the previous start lost the graphics device (1 in a row); nothing "
                        "is written to config.toml: robust access is as the settings say ([dev] "
                        "gpu_robust)\n") != NULL);
        CHECK(strstr(s, "ico_pc: loss ladder: 1 start in a row lost the graphics device before "
                        "this one: on Vulkan this start runs the wide barrier scopes (the graphics "
                        "backend's barriers line says what ran; Direct3D and OpenGL change "
                        "nothing); nothing is written to the settings\n") != NULL);
        CHECK(strstr(s, "test: loss row 1, ICO_LOSS_ROW 1\n") != NULL);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(read_file(ends), "loss 1\n") != NULL);
        unsetenv("ICO_TEST_THEN"); /* the next one sees the loss and ends without one */
        r = run(argv[0], "actlossnext", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: starts in a row that lost the graphics device: 2\n") != NULL);
        CHECK(strstr(s, "ico_pc: the previous start lost the graphics device (2 in a row); nothing "
                        "is written to config.toml") != NULL);
        CHECK(strstr(s, "ico_pc: loss ladder: 2 starts in a row lost the graphics device before "
                        "this one: on Vulkan this start runs the wide barrier scopes and the "
                        "single submission wait (the graphics backend's barriers and submission "
                        "wait line says what ran; Direct3D and OpenGL change nothing); nothing is "
                        "written to the settings\n") != NULL);
        CHECK(strstr(s, "test: loss row 2, ICO_LOSS_ROW 2\n") != NULL);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(read_file(ends), "loss 2\n") != NULL);
        /* ... a start without a loss ends the row: the ladder's count 0 */
        r = run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_ROBUST_SAID");
        s = read_file(log);
        CHECK(strstr(s, "test: losses 0, robust as set\n") != NULL);
        CHECK(strstr(s, "test: loss row 0, ICO_LOSS_ROW unset\n") != NULL);
        CHECK(read_file(ends)[0] == '\0');
        /* ... a loss inside a first-start probe (ico_diag_set_probe: the
           subpass read's) counts on no loss step: the next start says the
           probe was running, its loss row and robust count stay 0 (the
           graphics backend's verdict file refuses the read, port/rhi
           rhi_vk_subpass_verdict); the same loss without the probe counts
           as before (row 1) */
        setenv("ICO_TEST_ROBUST_SAID", "[dev] gpu_robust", 1);
        setenv("ICO_TEST_THEN", "loss", 1);
        setenv("ICO_TEST_PROBE", "1", 1);
        run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_PROBE");
        unsetenv("ICO_TEST_THEN");
        CHECK(strstr(read_file(log), "ico_pc: the subpass read's probe runs at this start: a "
                                     "device loss, GPU hang or end before its verdict counts on "
                                     "no loss step\n") != NULL);
        r = run(argv[0], "actlossnext", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run (version test 1) ended while the subpass "
                        "read's probe was running: its end is not counted on the loss ladder, "
                        "the robust step or the watchdog's mark") != NULL);
        CHECK(strstr(s, "test: prev probe 1\n") != NULL);
        CHECK(strstr(s, "test: losses 0, robust as set\n") != NULL);
        CHECK(strstr(s, "test: loss row 0, ICO_LOSS_ROW unset\n") != NULL);
        CHECK(strstr(s, "lost the graphics device: ") == NULL);
        CHECK(read_file(ends)[0] == '\0');
        setenv("ICO_TEST_THEN", "loss", 1);
        run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_THEN");
        r = run(argv[0], "actlossnext", log);
        s = read_file(log);
        CHECK(strstr(s, "test: prev probe 0\n") != NULL);
        CHECK(strstr(s, "ico_pc: starts in a row that lost the graphics device: 1\n") != NULL);
        CHECK(strstr(s, "test: loss row 1, ICO_LOSS_ROW 1\n") != NULL);
        /* ... and a start without a loss ends that row again */
        r = run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_ROBUST_SAID");
        s = read_file(log);
        CHECK(strstr(s, "test: loss row 0, ICO_LOSS_ROW unset\n") != NULL);
        CHECK(read_file(ends)[0] == '\0');
        /* ... a restart after a loss (the desktop's loss order) counts
           nothing in the loss row, but the ladder's chain counts it: 1,
           then 2 for a restart after the restart lost it too, 0 again after
           a fresh start */
        setenv("ICO_TEST_THEN", "loss", 1);
        run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_THEN");
        r = run(argv[0], "actrelaunch", log);
        s = read_file(log);
        CHECK(strstr(s, "lost the graphics device: ") == NULL);
        CHECK(strstr(s, "ico_pc: loss ladder: 1 start in a row lost the graphics device before "
                        "this one (this game's restarts after a loss): ") != NULL);
        CHECK(strstr(read_file(ends), "loss 0\n") != NULL);
        CHECK(strstr(read_file(ends), "loss_chain 1\n") != NULL);
        {
            /* the restart lost it too (its file's loss line, as
               ico_diag_note_device_loss writes it) */
            FILE *af = fopen(act, "wb");
            CHECK(af != NULL);
            if (af != NULL) {
                fputs("test 1\n\ngraphics device lost, no loss dump", af);
                fclose(af);
            }
        }
        r = run(argv[0], "actrelaunch", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: loss ladder: 2 starts in a row lost the graphics device before "
                        "this one (this game's restarts after a loss): ") != NULL);
        CHECK(strstr(read_file(ends), "loss_chain 2\n") != NULL);
        r = run(argv[0], "actlossnext", log);
        s = read_file(log);
        CHECK(strstr(s, "test: loss row 0, ICO_LOSS_ROW unset\n") != NULL);
        CHECK(read_file(ends)[0] == '\0');
        /* ... the loss order ran out (review M5): a fresh start after a
           start and its two restarts all lost it is the third in a row,
           not the first: the chain's losses count in the row */
        setenv("ICO_TEST_THEN", "loss", 1);
        run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_THEN");
        for (int k = 0; k < 2; k++) {
            run(argv[0], "actrelaunch", log);
            FILE *af = fopen(act, "wb");
            CHECK(af != NULL);
            if (af != NULL) {
                fputs("test 1\n\ngraphics device lost, no loss dump", af);
                fclose(af);
            }
        }
        CHECK(strstr(read_file(ends), "loss_chain 2\n") != NULL);
        r = run(argv[0], "actlossnext", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: starts in a row that lost the graphics device: 3 (1 counted for "
                        "robust access)\n") != NULL);
        CHECK(strstr(s, "ico_pc: loss ladder: 3 starts in a row lost the graphics device before "
                        "this one: ") != NULL);
        CHECK(strstr(s, "test: loss row 3, ICO_LOSS_ROW 3\n") != NULL);
        CHECK(strstr(read_file(ends), "loss_row 3\n") != NULL);
        /* ... a restart of that start counts on from the row */
        {
            FILE *af = fopen(act, "wb");
            CHECK(af != NULL);
            if (af != NULL) {
                fputs("test 1\n\ngraphics device lost, no loss dump", af);
                fclose(af);
            }
        }
        r = run(argv[0], "actrelaunch", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: loss ladder: 4 starts in a row lost the graphics device before "
                        "this one (this game's restarts after a loss): ") != NULL);
        remove(act);
        remove(ends);
        /* ... the setting written at the second loss (review M5): the start
           that wrote it losing it too is the third in a row for the ladder,
           with gpu_robust then set (ICO_TEST_ROBUST_SAID) */
        run(argv[0], "actlossnext", log);
        remove(ends);
        setenv("ICO_TEST_THEN", "loss", 1);
        run(argv[0], "actlossnext", log);
        run(argv[0], "actlossnext", log);
        r = run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_THEN");
        CHECK(strstr(read_file(log), "test: losses 2, robust for good\n") != NULL);
        setenv("ICO_TEST_ROBUST_SAID", "[dev] gpu_robust", 1);
        r = run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_ROBUST_SAID");
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous start lost the graphics device (3 in a row); nothing "
                        "is written to config.toml") != NULL);
        CHECK(strstr(s, "test: loss row 3, ICO_LOSS_ROW 3\n") != NULL);
        /* ... the ladder's words on a phone (Android, iOS; faked here): the
           rung is the VU pre-pass */
        remove(ends);
        setenv("ICO_TEST_THEN", "loss", 1);
        run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_THEN");
        setenv("ICO_TEST_LADDER_PHONE", "1", 1);
        r = run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_LADDER_PHONE");
        s = read_file(log);
        /* one lost start: every attempt off, the pre-pass kept (issue 179's
           v0.11.16: the loss was in the twins' self-test with the compaction
           on; the start after it keeps the pre-pass) */
        CHECK(strstr(s, "ico_pc: loss ladder: 1 start in a row lost the graphics device before "
                        "this one: on Vulkan every attempt is off this start, the VU pre-pass "
                        "kept (a tile-based phone GPU; the backend's VU pre-pass line says what "
                        "ran; OpenGL ES changes nothing); nothing is written to the "
                        "settings\n") != NULL);
        CHECK(strstr(s, "test: loss row 1, ICO_LOSS_ROW 1\n") != NULL);
        CHECK(strstr(s, "wide barrier scopes (the graphics") == NULL);
        /* a start after one loss that lost the device as well: the next
           draws without the pre-pass too */
        remove(act);
        remove(ends);
        setenv("ICO_TEST_THEN", "loss", 1);
        run(argv[0], "actlossnext", log);
        run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_THEN");
        setenv("ICO_TEST_LADDER_PHONE", "1", 1);
        r = run(argv[0], "actlossnext", log);
        unsetenv("ICO_TEST_LADDER_PHONE");
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: loss ladder: 2 starts in a row lost the graphics device before "
                        "this one: on Vulkan every attempt is off this start, the VU pre-pass "
                        "too (a tile-based phone GPU; the backend's VU pre-pass line says what "
                        "ran; OpenGL ES changes nothing); nothing is written to the "
                        "settings\n") != NULL);
        run(argv[0], "actlossnext", log);
        remove(act);
        remove(ends);
        /* a batch of the vertex pre-pass's: this
           start draws without it (nothing written, the set as usual); the
           second end in a row writes [dev] vu_prepass = false; a run that
           built the pre-pass's pipelines and finished clears the row */
        remove(ends);
        run(argv[0], "actvupre", log);
        setenv("ICO_TEST_THEN", "clean", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: starts in a row that ended while preparing the graphics (the "
                        "vertex pre-pass): 1\n") != NULL);
        CHECK(strstr(s, "ico_pc: the previous start ended while the graphics driver compiled the "
                        "3D vertex pre-pass's shaders (" VU_PRE_NOTE "); this start only draws "
                        "without it (nothing is written to config.toml); if a start that compiles "
                        "them ends there again, [dev] vu_prepass = false is written for good\n") !=
              NULL);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "test: vu prepass 1\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
        run(argv[0], "actvupre", log);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: config write dev.vu_prepass = false\n") != NULL);
        CHECK(strstr(s, "ico_pc: the previous start ended while the graphics driver compiled the "
                        "3D vertex pre-pass's shaders (" VU_PRE_NOTE "); this start and every "
                        "start after it draw without it ([dev] vu_prepass = false in "
                        "config.toml); delete that line to try it again\n") != NULL);
        CHECK(strstr(s, "test: vu prepass 2\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
        run(argv[0], "actvupre", log);
        setenv("ICO_TEST_THEN", "cleanvupre", 1);
        run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        run(argv[0], "actvupre", log);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "test: vu prepass 1\n") != NULL);
        CHECK(strstr(s, "test: vu store 0\n") != NULL);
        remove(ends);
        /* issue 243: ends inside a pipeline of a device that compiles at the
           first draw, three in a row, in the set and in the pre-pass's
           self-test: no step, the full set and the pre-pass every time */
        for (int k = 0; k < 3; k++) {
            run(argv[0], k == 1 ? "actfirstdrawpre" : "actfirstdraw", log);
            r = run(argv[0], "actpipeset", log);
            s = read_file(log);
            CHECK(strstr(s, "so an end there is not counted against the graphics") != NULL);
            CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
            CHECK(strstr(s, "test: vu prepass 0\n") != NULL);
            CHECK(strstr(s, "test: config write") == NULL);
        }
        remove(ends);
        /* ... inside the first draw of one pipeline, the pair named: another
           pipeline is progress, the third in a row on the same one is left
           out, as long as the version lasts, until then only while they come
           in a row */
        {
            /* a start's mode (where it ends), and what it says at its
               beginning of the starts before it */
            static const struct {
                const char *mode;
                char of;
                int n; /* 0: no count said */
                int skip;
            } step[] = {
                {"actfirstdrawb", 0, 0, 0},    {"actfirstdrawa", 'b', 1, 0},
                {"actfirstdrawa", 'a', 1, 0},  {"actfirstdrawnext", 'a', 2, 0},
                {"actfirstdrawa", 0, 0, 0},    {"actfirstdrawa", 'a', 1, 0},
                {"actfirstdrawa", 'a', 2, 0},  {"actfirstdrawnext", 'a', 3, 1},
                {"actfirstdrawnext", 0, 0, 1},
            };

            remove(act);
            for (size_t k = 0; k < sizeof step / sizeof step[0]; k++) {
                char want[160];
                run(argv[0], step[k].mode, log);
                s = read_file(log);
                snprintf(want, sizeof want,
                         "inside the first draw of the pipeline %c_vs, %c_ps: %d\n", step[k].of,
                         step[k].of, step[k].n);
                CHECK((step[k].n != 0 ? strstr(s, want) : strstr(s, "inside the first draw of")) ==
                              NULL
                          ? step[k].n == 0
                          : step[k].n != 0);
                CHECK((strstr(s, "a_vs, a_ps is not drawn with when it is made") != NULL) ==
                      step[k].skip);
                if (strcmp(step[k].mode, "actfirstdrawnext") == 0) {
                    CHECK(strstr(s, step[k].skip ? "test: skip [a_vs, a_ps]\n"
                                                 : "test: skip []\n") != NULL);
                }
                if (fails) {
                    printf("--- first draw step %d ---\n%s\n", (int)k, s);
                }
            }
        }
        remove(ends);
        {
            char fd[320];
            snprintf(fd, sizeof fd, "%s-first-draw.txt", act);
            CHECK(remove(fd) == 0);
        }
        /* inside a build of the record stored by the vertex shaders: the
           rung before (the window draws the record into render targets, the
           pre-pass kept); the second such end writes [dev] vu_record =
           "targets", which clears the row, so a later end in the targets'
           own pre-pass pipelines starts its count again */
        run(argv[0], "actvustore", log);
        setenv("ICO_TEST_THEN", "clean", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_THEN");
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: starts in a row that ended while preparing the graphics (the "
                        "vertex pre-pass): 1\n") != NULL);
        CHECK(strstr(s, "ico_pc: the previous start ended while the graphics driver compiled the "
                        "3D vertex pre-pass's record stores (" VU_STORE_NOTE "); this start only "
                        "draws the record into render targets instead, the pre-pass kept "
                        "(ICO_RD_VU_RECORD=targets; nothing is written to config.toml); if a "
                        "start that compiles them ends there again, [dev] vu_record = "
                        "\"targets\" is written for good\n") != NULL);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "test: vu prepass 1\n") != NULL);
        CHECK(strstr(s, "test: vu store 1\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
        run(argv[0], "actvustore", log);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: config write dev.vu_record = targets\n") != NULL);
        CHECK(strstr(s, "test: config write dev.vu_prepass") == NULL);
        CHECK(strstr(s, "ico_pc: the previous start ended while the graphics driver compiled the "
                        "3D vertex pre-pass's record stores (" VU_STORE_NOTE "); this start and "
                        "every start after it draw the record into render targets, the pre-pass "
                        "kept ([dev] vu_record = \"targets\" in config.toml); delete that line "
                        "to try the stores again\n") != NULL);
        CHECK(strstr(s, "test: vu prepass 2\n") != NULL);
        CHECK(strstr(s, "test: vu store 1\n") != NULL);
        run(argv[0], "actvupre", log);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "test: vu prepass 1\n") != NULL);
        CHECK(strstr(s, "test: vu store 0\n") != NULL);
        remove(ends);
        /* no file: the set; the setting "lazy": none, nothing written */
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "test: pipeline set 0\n") != NULL);
        setenv("ICO_TEST_PIPESET", "lazy", 1);
        r = run(argv[0], "actpipeset", log);
        unsetenv("ICO_TEST_PIPESET");
        s = read_file(log);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "test: pipeline set 2\n") != NULL);
        /* issue 93: a low-memory signal before the end: logged at once with
           the set's count and the memory, kept in the file after the
           batch's line, logged by the next start */
        remove(ends);
        setenv("ICO_TEST_LOW_MEMORY", "1", 1);
        r = run(argv[0], "act2dbatch", log);
        unsetenv("ICO_TEST_LOW_MEMORY");
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: the system asked the app to free memory: low memory "
                        "(onTrimMemory level 15, running critical; signal 1 of this run) at "
                        "pipelines 201 of 527 of the start-up set; memory ") != NULL);
        s = read_file(act);
        CHECK(strncmp(s,
                      "test 1\n" NOTE_2D "\nset: careful\ncompiled: " TIMES_2D
                      "\nsystem: low memory (onTrimMemory level 15, running critical; signal 1 "
                      "of this run) at pipelines 201 of 527 of the start-up set; memory ",
                      strlen("test 1\n" NOTE_2D "\nset: careful\ncompiled: " TIMES_2D
                             "\nsystem: low memory (onTrimMemory level 15, running critical; "
                             "signal 1 of this run) at pipelines 201 of 527 of the start-up set; "
                             "memory ")) == 0);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run (version test 1) was told by the system: low "
                        "memory (onTrimMemory level 15, running critical; signal 1 of this run) "
                        "at pipelines 201 of 527 of the start-up set; memory ") != NULL);
        CHECK(strstr(s, "ico_pc: the previous run's last finished batch: " TIMES_2D "\n") != NULL);
        CHECK(strstr(s, "test: pipeline set 4\n") != NULL);
        /* a run without the set ended between two creations, after its
           lazy batch and a signal: the batch and the signal are logged,
           the next start of the version is lazy from the file, and nothing
           is written (no pipeline was being made) */
        r = run(argv[0], "actlowlazy", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the system asked the app to free memory: the app is in the "
                        "background (onTrimMemory level 80, complete, among the next to be "
                        "ended; signal 1 of this run) with 57 pipelines made; memory ") != NULL);
        CHECK(strstr(s, "ico_pc: the app went to the background with 57 pipelines made; an end "
                        "there is not counted as one while preparing the graphics\n") != NULL);
        r = run(argv[0], "actpipeset", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run (version test 1) compiled: " TIMES_LAZY "\n") !=
              NULL);
        CHECK(strstr(s, "ico_pc: the previous run (version test 1) was told by the system: the "
                        "app is in the background (onTrimMemory level 80, complete, among the "
                        "next to be ended; signal 1 of this run) with 57 pipelines made") != NULL);
        CHECK(strstr(s, "test: lazy 1\n") != NULL);
        CHECK(strstr(s, "test: config write") == NULL);
        CHECK(strstr(s, "test: pipeline set 1\n") != NULL);
        remove(act);
        /* a run ended between a shorter note's write and the cut: the
           padding's NUL ends the note (diag_host.c act_write) */
        {
            static const char cut[] = "test 1\ncreating pipeline a\0\0\0\0 (start-up set)";
            FILE *f = fopen(act, "wb");
            CHECK(f != NULL);
            if (f != NULL) {
                fwrite(cut, 1, sizeof cut - 1, f);
                fclose(f);
            }
        }
        r = run(argv[0], "actnext", log);
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: the previous run ended while: creating pipeline a\n") != NULL);
        CHECK(strstr(s, "test: lazy 1") != NULL);
        remove(act);
        remove(ends);
        remove(bgmark);
        if (fails) {
            printf("--- activity log ---\n%s\n", read_file(log));
        }
    }

    /* the restart after a device loss, the relaunch stubbed */
    r = run(argv[0], "lossstep", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "the game starts again at the title when this run has closed, with "
                    "ICO_STARTUP_RETRY=blend:vulkan: ") != NULL);
    CHECK(strstr(s, "test: restart 1\n") != NULL);
    CHECK(strstr(s, "test: relaunch ICO_STARTUP_RETRY=blend:vulkan (parse 0, step 10, backend "
                    "vulkan, blend fixed)\n") != NULL);
    /* the normal quit path first, then the relaunch */
    CHECK(strstr(s, "test: restart 1") != NULL && strstr(s, "test: the end-of-run steps") != NULL &&
          strstr(s, "ico_pc: starting the game again") != NULL &&
          strstr(s, "test: relaunch ") != NULL &&
          strstr(s, "ico_pc: started the game again") != NULL &&
          strstr(s, "test: restart 1") < strstr(s, "test: the end-of-run steps") &&
          strstr(s, "test: the end-of-run steps") < strstr(s, "ico_pc: starting the game again") &&
          strstr(s, "ico_pc: starting the game again") < strstr(s, "test: relaunch ") &&
          strstr(s, "test: relaunch ") < strstr(s, "ico_pc: started the game again"));
    CHECK(strstr(s, "test: box:") == NULL);
    if (fails) {
        printf("--- lossstep log ---\n%s\n", s);
    }
    /* the next loss, on a build with D3D12: the other backend */
    r = run(argv[0], "lossbackend", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "test: restart 1\n") != NULL);
    CHECK(strstr(s, "test: relaunch ICO_STARTUP_RETRY=backend:d3d12 (parse 0, step 11, backend "
                    "d3d12, blend fixed)\n") != NULL);
    CHECK(strstr(s, "ico_pc: started the game again") != NULL);
    if (fails) {
        printf("--- lossbackend log ---\n%s\n", s);
    }
    /* robust access off by the device's default (the window's
       ico_diag_set_robust_off_default on desktop Vulkan): the robust step
       first, its run with robust access on (host_config.c ICO_GPU_ROBUST=1)
       and the blend as before */
    r = run(argv[0], "lossrobust", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "test: restart 1\n") != NULL);
    CHECK(strstr(s, "test: relaunch ICO_STARTUP_RETRY=robust:vulkan (parse 0, step 9, backend "
                    "vulkan, blend not fixed)\n") != NULL);
    if (fails) {
        printf("--- lossrobust log ---\n%s\n", s);
    }
    /* no step left: 0 (the window shows its box), nothing at exit */
    r = run(argv[0], "lossnone", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "ico_pc: the graphics card stopped responding; the game does not start "
                    "again: ") != NULL);
    CHECK(strstr(s, "test: restart 0\n") != NULL);
    CHECK(strstr(s, "test: the end-of-run steps") != NULL);
    CHECK(strstr(s, "starting the game again") == NULL);
    CHECK(strstr(s, "test: relaunch ") == NULL);
    CHECK(strstr(s, "test: box:") == NULL);
    if (fails) {
        printf("--- lossnone log ---\n%s\n", s);
    }
    /* a loss on the renderer Apply switched to, not kept yet: the report
       only, no restart (the file names the renderer before); once kept,
       the loss step on the kept one */
    r = run(argv[0], "losstrial", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "ico_pc: the graphics card stopped responding on the opengl renderer applied "
                    "from the menu and not kept yet: the game does not start again") != NULL);
    CHECK(strstr(s, "test: restart 0\n") != NULL);
    CHECK(strstr(s, "test: relaunch ") == NULL);
    if (fails) {
        printf("--- losstrial log ---\n%s\n", s);
    }
    r = run(argv[0], "losskept", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "test: restart 1\n") != NULL);
    CHECK(strstr(s, "test: relaunch ICO_STARTUP_RETRY=blend:opengl") != NULL);
    if (fails) {
        printf("--- losskept log ---\n%s\n", s);
    }
    /* no relaunch prepared: 0 as well */
    r = run(argv[0], "lossunprepared", log);
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "the game does not start again: the game cannot start itself again on this "
                    "system") != NULL);
    CHECK(strstr(s, "test: restart 0\n") != NULL);
    CHECK(strstr(s, "test: relaunch ") == NULL);
    if (fails) {
        printf("--- lossunprepared log ---\n%s\n", s);
    }
    /* the relaunch fails: the box, after the attempt */
    setenv("ICO_TEST_LOSS_FAIL", "1", 1);
    r = run(argv[0], "lossstep", log);
    unsetenv("ICO_TEST_LOSS_FAIL");
    s = read_file(log);
    CHECK(r == 0);
    CHECK(strstr(s, "test: relaunch ICO_STARTUP_RETRY=blend:vulkan") != NULL);
    CHECK(strstr(s, "ico_pc: could not start the game again") != NULL);
    CHECK(strstr(s, "ico_pc: started the game again") == NULL);
    CHECK(strstr(s, "test: box: The graphics card stopped responding, and the game could not "
                    "start itself again.") != NULL);
    CHECK(strstr(s, "test: relaunch ") != NULL && strstr(s, "test: box:") != NULL &&
          strstr(s, "test: relaunch ") < strstr(s, "test: box:"));
    if (fails) {
        printf("--- lossfail log ---\n%s\n", s);
    }

    /* the loss dump and the loss bisect's file steps, the bisect stubbed */
    {
        char act[300];
        act_path(act, sizeof act, log);
        remove(act);
        /* a loss on a run at the restart after a loss (the relaunch
           stubbed): the file keeps it through the run's end */
        setenv("ICO_TEST_LOSS_ACT", "/logs/loss-20261015-101500.zip", 1);
        r = run(argv[0], "lossstep", log);
        unsetenv("ICO_TEST_LOSS_ACT");
        CHECK(r == 0);
        CHECK(strstr(read_file(log), "test: relaunch ICO_STARTUP_RETRY=blend:vulkan") != NULL);
        s = read_file(act);
        CHECK(strcmp(s, "test 1\n\nloss dump: /logs/loss-20261015-101500.zip") == 0);
        /* the next start names it, bisects once before the game, logs the
           pass and deletes the file; the start-up set then ends normally */
        setenv("ICO_TEST_BISECT", "lost", 1);
        r = run(argv[0], "actbisect", log);
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: the previous run lost the graphics device; its loss dump is "
                        "/logs/loss-20261015-101500.zip\n") != NULL);
        CHECK(strstr(s, "test: lazy 0") != NULL);
        CHECK(strstr(s, "test: loss dump /logs/loss-20261015-101500.zip\n") != NULL);
        CHECK(strstr(s, "test: bisect stub given /logs/loss-20261015-101500.zip\n") != NULL);
        CHECK(strstr(s, "ico_pc: loss bisect: pass 12 of 61, list 3, pipeline 409 (vs 7 fs 5 dst "
                        "0), pass colour 4 (640x448), 14 draws\n") != NULL);
        CHECK(strstr(s, "ico_pc: loss bisect: done; the game starts\n") != NULL);
        CHECK(strstr(s, "test: bisect 1\n") != NULL);
        CHECK(read_file(act)[0] == '\0');
        /* ... once: the start after has nothing to bisect */
        r = run(argv[0], "actbisect", log);
        s = read_file(log);
        CHECK(strstr(s, "test: loss dump (none)") != NULL);
        CHECK(strstr(s, "test: bisect -1\n") != NULL);
        CHECK(strstr(s, "loss bisect:") == NULL);
        CHECK(strstr(s, "test: bisect stub") == NULL);
        /* a clean frame, and a bisect that could not run, are logged too;
           the run killed after its loss still leaves the loss */
        setenv("ICO_TEST_LOSS_ZIP", "/logs/loss-a.zip", 1);
        setenv("ICO_TEST_LOSS_KILL", "1", 1);
        run(argv[0], "actloss", log);
        unsetenv("ICO_TEST_LOSS_KILL");
        CHECK(strcmp(read_file(act), "test 1\n\nloss dump: /logs/loss-a.zip") == 0);
        setenv("ICO_TEST_BISECT", "clean", 1);
        r = run(argv[0], "actbisect", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: loss bisect: the whole frame (61 passes) ran without losing the "
                        "device\n") != NULL);
        CHECK(strstr(s, "test: bisect 2\n") != NULL);
        run(argv[0], "actloss", log);
        setenv("ICO_TEST_BISECT", "none", 1);
        r = run(argv[0], "actbisect", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: loss bisect: not run: the renderer did not start\n") != NULL);
        CHECK(strstr(s, "ico_pc: loss bisect: done; the game starts\n") != NULL);
        CHECK(strstr(s, "test: bisect 0\n") != NULL);
        /* a start ended inside the bisect: the bisect's note; the start
           after names it, is not lazy and does not bisect again */
        run(argv[0], "actloss", log);
        setenv("ICO_TEST_BISECT", "die", 1);
        r = run(argv[0], "actbisect", log);
        CHECK(r == 0);
        CHECK(strstr(read_file(log), "test: bisect stub given /logs/loss-a.zip") != NULL);
        CHECK(strstr(read_file(log), "test: bisect ") != NULL &&
              strstr(read_file(log), "loss bisect: done") == NULL);
        CHECK(strcmp(read_file(act), "test 1\nreplaying the lost frame pass by pass (the loss "
                                     "bisect)") == 0);
        setenv("ICO_TEST_NO_RECORD", "1", 1);
        r = run(argv[0], "actbisect", log);
        unsetenv("ICO_TEST_NO_RECORD");
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run ended while: replaying the lost frame pass by "
                        "pass (the loss bisect); it is not run again\n") != NULL);
        CHECK(strstr(s, "test: lazy 0") != NULL);
        CHECK(strstr(s, "test: bisect -1\n") != NULL);
        CHECK(read_file(act)[0] == '\0');
        /* a lazy run's loss: the lazy note beside the loss; the next start
           is lazy and bisects */
        run(argv[0], "actrecord", log);
        setenv("ICO_TEST_BISECT", "lost", 1);
        r = run(argv[0], "actloss", log);
        CHECK(strstr(read_file(log), "test: lazy 1") != NULL);
        CHECK(strcmp(read_file(act), "test 1\nexited with the pipelines created as the frames "
                                     "needed them\nloss dump: /logs/loss-a.zip") == 0);
        setenv("ICO_TEST_NO_RECORD", "1", 1);
        r = run(argv[0], "actbisect", log);
        unsetenv("ICO_TEST_NO_RECORD");
        s = read_file(log);
        CHECK(strstr(s, "this one does too") != NULL);
        CHECK(strstr(s, "test: lazy 1") != NULL);
        CHECK(strstr(s, "test: bisect 1\n") != NULL);
        unsetenv("ICO_TEST_LOSS_ZIP");
        /* a loss with no dump: named, not bisected */
        run(argv[0], "actloss", log);
        CHECK(strcmp(read_file(act), "test 1\n\ngraphics device lost, no loss dump") == 0);
        r = run(argv[0], "actbisect", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run lost the graphics device (no loss dump was "
                        "written)\n") != NULL);
        CHECK(strstr(s, "test: bisect -1\n") != NULL);
        /* a loss from another version: named, not bisected */
        setenv("ICO_TEST_LOSS_ZIP", "/logs/loss-b.zip", 1);
        run(argv[0], "actloss", log);
        unsetenv("ICO_TEST_LOSS_ZIP");
        setenv("ICO_TEST_ACT_VERSION", "test 2", 1);
        r = run(argv[0], "actbisect", log);
        unsetenv("ICO_TEST_ACT_VERSION");
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run (version test 1) lost the graphics device; its "
                        "loss dump /logs/loss-b.zip is not replayed on test 2\n") != NULL);
        CHECK(strstr(s, "test: bisect -1\n") != NULL);
        unsetenv("ICO_TEST_BISECT");
        remove(act);
        if (fails) {
            printf("--- loss bisect log ---\n%s\n", read_file(log));
        }
    }

    /* the loss bisect's second level, its step stubbed */
    {
        char act[300], st[300];
        FILE *f;
        act_path(act, sizeof act, log);
        snprintf(st, sizeof st, "%s.bisect", log);
        remove(act);
        remove(st);
        /* draw 731 of 1312 found, alone, its classes, in 4 starts: at
           most 3 lost steps a start (Windows' 5 resets in 60 s) */
        setenv("ICO_TEST_BISECT2_BEGIN", "/logs/loss-c.zip", 1);
        r = run(argv[0], "actbisect2", log);
        unsetenv("ICO_TEST_BISECT2_BEGIN");
        s = read_file(log);
        CHECK(r == 0);
        CHECK(strstr(s, "ico_pc: loss bisect: narrowing pass 1 (1312 draws) draw by draw") != NULL);
        CHECK(strstr(s, "ico_pc: loss bisect: step 1 of 16: pass 1, draws 1..1312 of 1312, marks "
                        "masked: lost in 0.6 s\n") != NULL);
        CHECK(strstr(s, "ico_pc: loss bisect: step 2 of 16: pass 1, draws 1..656 of 1312: clean "
                        "in 0.6 s\n") != NULL);
        CHECK(strstr(s, "ico_pc: loss bisect: 3 lost steps in this start; step 5 waits for the "
                        "next start\n") != NULL);
        CHECK(strstr(s, "ico_pc: loss bisect: step 5 of 16") == NULL);
        CHECK(strstr(s, "test: bisect2 1\n") != NULL);
        r = run(argv[0], "actbisect2", log);
        s = read_file(log);
        CHECK(strstr(s, "continuing at step 5 (start 2 of 6)\n") != NULL);
        CHECK(strstr(s, "ico_pc: loss bisect: 3 lost steps in this start; step 13 waits for the "
                        "next start\n") != NULL);
        r = run(argv[0], "actbisect2", log);
        CHECK(strstr(read_file(log), "; step 16 waits for the next start\n") != NULL);
        r = run(argv[0], "actbisect2", log);
        s = read_file(log);
        CHECK(strstr(s, "continuing at step 16 (start 4 of 6)\n") != NULL);
        CHECK(strstr(s,
                     "ico_pc: loss bisect: pass 1, draw 731 of 1312 (list 0 command 731, mesh "
                     "st26a_p1, vs 5 fs 5): faults alone; lost with the marks masked\n") != NULL);
        CHECK(read_file(st)[0] == '\0');
        CHECK(read_file(act)[0] == '\0');
        if (fails) {
            printf("--- bisect2 log ---\n%s\n", s);
        }
        /* killed at step 3: the next start continues at step 4 */
        setenv("ICO_TEST_BISECT2", "lost,clean,die", 1);
        setenv("ICO_TEST_BISECT2_BEGIN", "/logs/loss-c.zip", 1);
        r = run(argv[0], "actbisect2", log);
        unsetenv("ICO_TEST_BISECT2_BEGIN");
        s = read_file(log);
        CHECK(strstr(s, "test: bisect2 step 3 given /logs/loss-c.zip") != NULL);
        CHECK(strstr(s, "test: bisect2 ") != NULL &&
              strstr(s, "loss bisect: step 3 of 16") == NULL);
        CHECK(strstr(read_file(st), "\nstep 3 prefix 1 984 all 0 - 0 key 0 0 0 0 0 0 note \n") !=
              NULL);
        CHECK(strcmp(read_file(act), "test 1\nreplaying the lost frame draw by draw (the loss "
                                     "bisect)") == 0);
        unsetenv("ICO_TEST_BISECT2");
        r = run(argv[0], "actbisect2", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: the previous run ended while: replaying the lost frame draw by "
                        "draw (the loss bisect); it continues\n") != NULL);
        CHECK(strstr(s, "test: lazy 0") != NULL);
        CHECK(strstr(s, "ico_pc: loss bisect: continuing at step 4 (start 2 of 6; step 3 ended "
                        "the run)\n") != NULL);
        CHECK(strstr(s, "test: bisect2 step 3 given") == NULL);
        CHECK(strstr(s, "test: bisect2 step 4 given") != NULL);
        /* step 3 (1..984) killed counts as lost: step 4 asks 1..820 */
        CHECK(strstr(s, "ico_pc: loss bisect: step 4 of 16: pass 1, draws 1..820 of 1312:") !=
              NULL);
        CHECK(strstr(s, "; step 10 waits for the next start\n") != NULL);
        run(argv[0], "actbisect2", log);
        r = run(argv[0], "actbisect2", log);
        CHECK(strstr(read_file(log), "ico_pc: loss bisect: pass 1, draw 731 of 1312") != NULL);
        CHECK(read_file(st)[0] == '\0');
        if (fails) {
            printf("--- bisect2 killed log ---\n%s\n", s);
        }
        /* noinit: the start stops, the step runs again at the next */
        setenv("ICO_TEST_BISECT2", "lost,noinit", 1);
        setenv("ICO_TEST_BISECT2_BEGIN", "/logs/loss-c.zip", 1);
        r = run(argv[0], "actbisect2", log);
        unsetenv("ICO_TEST_BISECT2_BEGIN");
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: loss bisect: step 2 of 16: pass 1, draws 1..656 of 1312: the "
                        "renderer did not start; the step runs again at the next start\n") != NULL);
        CHECK(strstr(s, "test: bisect2 3\n") != NULL);
        CHECK(strstr(read_file(st), "\nstep 1 mask 1 1312 mask_marks 0 lost 600 ") != NULL &&
              strstr(read_file(st), "\nstep 2 ") == NULL);
        /* the 6-start bound: noinit at the first step of starts 2 to 6 */
        setenv("ICO_TEST_BISECT2", "lost,noinit", 1);
        for (unsigned int k = 2; k <= 6; k++) {
            char want[64];
            snprintf(want, sizeof want, "continuing at step 2 (start %u of 6)\n", k);
            r = run(argv[0], "actbisect2", log);
            CHECK(strstr(read_file(log), want) != NULL);
        }
        r = run(argv[0], "actbisect2", log);
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: loss bisect: pass 1 of 1312 draws: not finished; lost with the "
                        "marks masked (6 starts)\n") != NULL);
        CHECK(strstr(s, "test: bisect2 0\n") != NULL);
        CHECK(read_file(st)[0] == '\0');
        unsetenv("ICO_TEST_BISECT2");
        /* draw 1, the earliest: the mask step and the ten prefix steps
           all lose (1312 down to 1), then the draw alone and its three
           classes (vertex shader, clip, texture): 15 lost steps, 3 a
           start, so the classes run in the fifth start */
        setenv("ICO_TEST_BISECT2_D", "1", 1);
        setenv("ICO_TEST_BISECT2_BEGIN", "/logs/loss-c.zip", 1);
        r = run(argv[0], "actbisect2", log);
        unsetenv("ICO_TEST_BISECT2_BEGIN");
        CHECK(strstr(read_file(log), "; step 4 waits for the next start\n") != NULL);
        run(argv[0], "actbisect2", log);
        run(argv[0], "actbisect2", log);
        r = run(argv[0], "actbisect2", log);
        CHECK(strstr(read_file(log), "; step 13 waits for the next start\n") != NULL);
        r = run(argv[0], "actbisect2", log);
        unsetenv("ICO_TEST_BISECT2_D");
        s = read_file(log);
        CHECK(strstr(s, "continuing at step 13 (start 5 of 6)\n") != NULL);
        CHECK(strstr(s, "ico_pc: loss bisect: step 15 of 16: pass 1, draw 1 of 1312 alone, "
                        "texture 65537 only: lost") != NULL);
        CHECK(strstr(s,
                     "ico_pc: loss bisect: pass 1, draw 1 of 1312 (list 0 command 1, mesh "
                     "st26a_p1, vs 5 fs 5): faults alone; lost with the marks masked\n") != NULL);
        CHECK(read_file(st)[0] == '\0');
        /* the 16-step bound: draw 1312 (the classes fill the steps before
           the whole pass is asked again) */
        setenv("ICO_TEST_BISECT2_D", "1312", 1);
        setenv("ICO_TEST_BISECT2_BEGIN", "/logs/loss-c.zip", 1);
        r = run(argv[0], "actbisect2", log);
        unsetenv("ICO_TEST_BISECT2_BEGIN");
        CHECK(strstr(read_file(log), "; step 15 waits for the next start\n") != NULL);
        r = run(argv[0], "actbisect2", log);
        unsetenv("ICO_TEST_BISECT2_D");
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: loss bisect: step 16 of 16:") != NULL);
        CHECK(strstr(s, "ico_pc: loss bisect: pass 1, draw 1312 of 1312 (list 0 command 1312, "
                        "mesh st26a_p1, vs 5 fs 5): faults alone; lost with the marks masked (16 "
                        "steps)\n") != NULL);
        CHECK(read_file(st)[0] == '\0');
        /* the time budget: two steps of 0.6 s in 1 s, the rest next start */
        setenv("ICO_TEST_BISECT2_BUDGET", "1000", 1);
        setenv("ICO_TEST_BISECT2_BEGIN", "/logs/loss-c.zip", 1);
        r = run(argv[0], "actbisect2", log);
        unsetenv("ICO_TEST_BISECT2_BEGIN");
        unsetenv("ICO_TEST_BISECT2_BUDGET");
        s = read_file(log);
        CHECK(strstr(s, "ico_pc: loss bisect: 1 s spent; step 3 waits for the next start\n") !=
              NULL);
        r = run(argv[0], "actbisect2", log);
        CHECK(strstr(read_file(log), "continuing at step 3 (start 2 of 6)\n") != NULL);
        run(argv[0], "actbisect2", log);
        r = run(argv[0], "actbisect2", log);
        CHECK(strstr(read_file(log), "ico_pc: loss bisect: pass 1, draw 731 of 1312") != NULL);
        CHECK(read_file(st)[0] == '\0');
        /* state files that do not parse, or another version's: deleted */
        {
            static const char *const bad[] = {
                "garbage\n",
                "ico-pc loss bisect 1\nversion test 1\nzip /z.zip\npass 99999 draws 4 passes "
                "60\nstarts 1\n",
                "ico-pc loss bisect 1\nversion test 1\nzip /z.zip\npass 1 draws 4 passes "
                "60\nstarts 1\nstep 2 prefix 1 2 all 0 lost 1 key 0 0 0 0 0 0 note \n",
                "ico-pc loss bisect 1\nversion test 1\nzip /z.zip\npass 1 draws 4 passes "
                "60\nstarts 1\nstep 1 sideways 1 2 all 0 lost 1 key 0 0 0 0 0 0 note \n",
                "ico-pc loss bisect 1\nversion test 1\nzip /z.zip\npass 1 draws 4 passes "
                "60\nstarts 9\n",
                "ico-pc loss bisect 2\nversion test 1\nzip /z.zip\npass 1 draws 4 passes "
                "60\nstarts 1\n",
            };
            for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
                f = fopen(st, "wb");
                if (f != NULL) {
                    fputs(bad[i], f);
                    fclose(f);
                }
                r = run(argv[0], "actbisect2", log);
                s = read_file(log);
                CHECK(strstr(s, "does not read as one; deleted") != NULL);
                CHECK(strstr(s, "test: bisect2 -1\n") != NULL);
                CHECK(read_file(st)[0] == '\0');
            }
            /* a line past the bound */
            f = fopen(st, "wb");
            if (f != NULL) {
                fputs("ico-pc loss bisect 1\nversion test 1\nzip /", f);
                for (int i = 0; i < 2000; i++) {
                    fputc('z', f);
                }
                fputs("\npass 1 draws 4 passes 60\nstarts 1\n", f);
                fclose(f);
            }
            r = run(argv[0], "actbisect2", log);
            CHECK(strstr(read_file(log), "does not read as one; deleted") != NULL);
            CHECK(read_file(st)[0] == '\0');
            /* another version's: deleted, named */
            f = fopen(st, "wb");
            if (f != NULL) {
                fputs("ico-pc loss bisect 1\nversion test 0\nzip /z.zip\npass 1 draws 4 passes "
                      "60\nstarts 1\nan unknown line\n",
                      f);
                fclose(f);
            }
            r = run(argv[0], "actbisect2", log);
            CHECK(strstr(read_file(log), "ico_pc: loss bisect: the state file is from version "
                                         "test 0; deleted (this is test 1)\n") != NULL);
            CHECK(read_file(st)[0] == '\0');
            /* a good one with an unknown line: continued */
            f = fopen(st, "wb");
            if (f != NULL) {
                fputs("ico-pc loss bisect 1\nversion test 1\nzip /z.zip\npass 1 draws 4 passes "
                      "60\nstarts 1\nan unknown line\n",
                      f);
                fclose(f);
            }
            setenv("ICO_TEST_BISECT2_D", "2", 1);
            r = run(argv[0], "actbisect2", log);
            CHECK(strstr(read_file(log), "continuing at step 1 (start 2 of 6)\n") != NULL);
            r = run(argv[0], "actbisect2", log);
            unsetenv("ICO_TEST_BISECT2_D");
            CHECK(strstr(read_file(log), "ico_pc: loss bisect: pass 1, draw 2 of 4") != NULL);
        }
        remove(act);
        remove(st);
        if (fails) {
            printf("--- bisect2 log ---\n%s\n", read_file(log));
        }
    }

    /* the reporter before the limits: they count from ico_diag_start */
    r = run(argv[0], "early", log);
    s = read_file(log);
    CHECK(r == 4);
    CHECK(strstr(s, "the watchdog starts with the game") != NULL);
    CHECK(strstr(s, "test: not fired yet") != NULL);
    CHECK(strstr(s, "WATCHDOG: no Main tick 1 s after boot started") != NULL);
    CHECK(strstr(s, "test: not fired yet") != NULL && strstr(s, "WATCHDOG:") != NULL &&
          strstr(s, "test: not fired yet") < strstr(s, "WATCHDOG:"));
    if (fails) {
        printf("--- early log ---\n%s\n", s);
    }

    remove(log);
    if (fails) {
        printf("diag_test: %d failures\n", fails);
        return 1;
    }
    printf("diag_test: ok\n");
    return 0;
#endif
}
