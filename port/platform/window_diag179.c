/*
 * port/platform/window_diag179.c
 *
 * Issue 179's test build, the window's side (window_diag179.h).  Compiled
 * with ICO_DIAG179 alone.
 */
#include "window_diag179.h"

#if ICO_DIAG179
#include <SDL3/SDL.h>
#include <signal.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../core/region.h"
#include "../input/pad_script.h"
#include "../render/rd_png.h"
#include "attempt_ledger.h"
#include "rd_overlap.h" /* the gap in numbers, per picture */
#include "rd_passring.h"
#include "rd_read_site.h"         /* rd_read_display_here */
#include "rhi_native.h"           /* the breadcrumbs */
#include "android/host_android.h" /* ico_android_share_files */
#include "bench_plan.h"
#include "diag179_plan.h"
#include "diag_host.h"
#include "dump_zip.h"
#include "font.h" /* port/ui: the screens' words */
#include "host_config.h"
#include "host_fs.h"
#include "last_run.h"      /* last_run_boot_now: the phone's boot id */
#include "mem_breakdown.h" /* MemAvailable: the memory rule */
#include "miniz.h"         /* the share zip written as it goes */
#include "rd.h"
#include "rd_bench_run.h"
#include "ui_mouse.h"        /* ui_mouse_d179_menu: the title menu's cursor, read only */
#include "settings.h"        /* ui_new_game_screen_layout */
#include "../game/options.h" /* ico_opt_skip_opening: the results say why a frame is missing */
#include "video_options.h"   /* the live phase's settings, in memory */
#include "window_bench.h"
#include "window_thermal.h" /* Android's thermal status: the heat rule */

extern int stage_no;          /* common/src/main.c */
extern int current_layout_id; /* common/src/layout_texture.c */

/* the probe's name (diag_host.h ico_diag_set_probe): a loss inside the run
   counts on no loss step, and no setting is written for it */
#define D179_PROBE "issue 179's test build"
#define D179_INTRO_MS 15000.0      /* the first start's first screen */
#define D179_INTRO_LATER_MS 3000.0 /* a later start's (it says where it goes on) */
#define D179_REOPEN_MS 12000.0
#define D179_SKIP_ASK_MS 5000.0
#define D179_PROGRESS_CAP (256u * 1024u)

enum {
    PH_NONE = 0,
    PH_INTRO,
    PH_JOURNEY,
    PH_STEPS,
    PH_REOPEN,
    PH_END,
    PH_FATAL,
    PH_ASK,  /* the last start stopped unexpectedly: share, go on or stop */
    PH_GATE, /* stage 1 is finished: share its results before stage 2 */
    PH_WARN  /* the first screen's warning: the steps wait for its answer, 30 s at most */
};

static IcoD179Progress s_p;
static int s_envDone, s_started, s_group = -1, s_phase;
static int s_lostLast; /* steps the last start ended inside (the screen says so) */
static char s_dir[ICO_PATH_MAX];
static double s_phaseMs;
static IcoD179Dir s_dr;  /* the director (diag179_plan.h): what each pump does */
static int s_deviceGone; /* the device lost in this process: no step picked */
static int s_shareTried; /* the share zip made (or tried) once */
static double s_envMs;   /* the start's moment (its graphics preparation from here) */
static IcoD179Pick s_pick;
static IcoD179Layouts s_lay;
static int s_ready; /* ICO_D179_J_* kept bits */
static uint32_t s_hallChecked;
static RdBenchKept s_kept[ICO_D179_FRAMES];
static int s_nKept, s_keptLoaded;
static RdBenchKept *s_runKept = s_kept; /* the frames of the bench run in flight */
static int s_runN, s_picOnly;           /* their count; 1: the picture check alone */
static int s_curStep = -1;              /* the bench step running (the summary's) */
static int s_journeyStep = -1;          /* the journey running in this start */
static int s_journeyStage = INT_MIN;    /* no stage seen yet */
static int s_journeyPlay; /* that journey keeps nothing (the frames are kept already) */
/* the screen's words (two buffers, the present reads one) */
static char s_line[2][3][200];
static volatile int s_lineAt;
static RdOverlayFn s_prevOverlay;
static void *s_prevOverlayUser;
/* taps and the background (SDL's event watch: any thread) */
static volatile int s_taps, s_inBench, s_bgNow, s_benchTaps;
static double s_skipAskMs = -1e9;
static int s_tapsSeen;
static char s_reopenWords[200];
static char s_shareZip[ICO_PATH_MAX];
static int s_shareAsked;
/* the Share button: the lower half of the screen on the screens that stand
   still (the first screen, between parts, the stopped-unexpectedly screen,
   stage 1's end, the end); its taps counted apart (SDL's event watch) */
static volatile int s_shareShown, s_shareTaps;
static int s_shareTapsSeen;
static IcoD179Start s_st; /* this start's (the screens' asks) */
static int s_askTaps, s_askTimedOut, s_gateShared;
/* the first screen's check (M4-1): 0 not yet, 1 its read back asked, 2 done */
static int s_blankState;
static double s_startShownMs, s_blankAskedAt;
static IcoD179Blank s_blank;
static void warn_pump(double t);
static double s_firstTapMs = -1.0; /* the screens' first tap (-1 none) */

static double now_ms(void)
{
    return (double)SDL_GetTicksNS() / 1e6;
}

/* ------------------------------------------------------- the files */

static int dir_path(char *out, size_t cap, const char *name)
{
    return ico_path_join(out, cap, s_dir, name);
}

/* the progress file written at the last save (0: it could not be: the
   counts that bound the starts are then not on the disc, so the app never
   starts itself again and the screen says the test cannot run) */
static int s_saveOk = 1;
static char s_fatal[200]; /* why the test cannot run here ("" it can) */

static void write_results(void);

static void save(void)
{
    char path[ICO_PATH_MAX], tmp[ICO_PATH_MAX];
    char *buf = malloc(D179_PROGRESS_CAP);
    if (!buf || s_dir[0] == '\0' || dir_path(path, sizeof(path), "progress.txt") != 0 ||
        dir_path(tmp, sizeof(tmp), "progress.tmp") != 0) {
        free(buf);
        s_saveOk = 0;
        return;
    }
    const size_t n = ico_d179_write(&s_p, buf, D179_PROGRESS_CAP);
    FILE *f = ico_fopen(tmp, "wb");
    int ok = 0;
    if (f != NULL) {
        const size_t put = fwrite(buf, 1, n < D179_PROGRESS_CAP ? n : D179_PROGRESS_CAP - 1, f);
        fflush(f);
        (void)ico_fsync(f); /* on the disc before the step: a loss may end the process */
        ok = fclose(f) == 0 && put > 0;
        if (ok && ico_rename_replace(tmp, path) != 0) {
            fprintf(stderr, "window: diag179: the progress file could not be replaced\n");
            ok = 0;
        }
    }
    if (!ok && s_saveOk) {
        fprintf(stderr,
                "window: diag179: the progress file %s could not be written: the test "
                "cannot run here\n",
                path);
        snprintf(s_fatal, sizeof(s_fatal), "its progress file could not be written in %s",
                 s_dir[0] ? s_dir : "logs/diag179");
    }
    s_saveOk = ok;
    free(buf);
    write_results();
}

/* logs/diag179/diag179-results.txt: the answers so far, rewritten whole at
   each change of a step (its begin, its end, a stop) and on the disc at once
   (written beside, synced, then put in place: never half a file), so a run
   that ends at any moment, the phone with it, has lost only the step in
   flight, and that step is named in it ("about to run ...") */
static uint64_t s_resSig;

static void write_results(void)
{
    uint64_t h = 1469598103934665603ull;
#define D179_MIX(v)                                                                                \
    do {                                                                                           \
        h ^= (uint64_t)(v);                                                                        \
        h *= 1099511628211ull;                                                                     \
    } while (0)
    for (int i = 0; i < s_p.nSteps; i++) {
        D179_MIX(s_p.state[i]);
    }
    D179_MIX(s_p.inflight + 2);
    D179_MIX(s_p.nRes);
    D179_MIX(s_p.nLive);
    D179_MIX(s_p.stoppedAsk);
    D179_MIX(s_p.shared1);
    D179_MIX(s_p.coolPauses);
    D179_MIX(s_p.memShort);
    D179_MIX(s_p.nFrames);
#undef D179_MIX
    if (h == s_resSig || s_dir[0] == '\0') {
        return;
    }
    char path[ICO_PATH_MAX], tmp[ICO_PATH_MAX];
    char *res = malloc(D179_PROGRESS_CAP);
    if (!res || dir_path(path, sizeof(path), "diag179-results.txt") != 0 ||
        dir_path(tmp, sizeof(tmp), "diag179-results.tmp") != 0) {
        free(res);
        return;
    }
    const size_t n = ico_d179_summary(&s_p, res, D179_PROGRESS_CAP);
    FILE *f = ico_fopen(tmp, "wb");
    int ok = 0;
    if (f != NULL) {
        ok = fwrite(res, 1, n < D179_PROGRESS_CAP ? n : D179_PROGRESS_CAP - 1, f) > 0;
        fflush(f);
        (void)ico_fsync(f);
        ok = fclose(f) == 0 && ok && ico_rename_replace(tmp, path) == 0;
    }
    if (ok) {
        s_resSig = h;
    }
    free(res);
}

static void load(void)
{
    char logs[ICO_PATH_MAX], path[ICO_PATH_MAX];
    const char *build = ico_diag_version();
    s_dir[0] = '\0';
    /* the logs folder is logs/diag179 in this build (host_config.c) */
    if (ico_host_logs_dir(logs, sizeof(logs)) == 0) {
        snprintf(s_dir, sizeof(s_dir), "%s", logs);
        (void)ico_mkdir(s_dir);
    }
    ico_d179_new(&s_p, build);
    if (s_dir[0] == '\0' || dir_path(path, sizeof(path), "progress.txt") != 0) {
        return;
    }
    FILE *f = ico_fopen(path, "rb");
    if (f == NULL) {
        return;
    }
    char *buf = malloc(D179_PROGRESS_CAP);
    if (buf) {
        const size_t n = fread(buf, 1, D179_PROGRESS_CAP - 1, f);
        buf[n] = '\0';
        if (ico_d179_parse(&s_p, buf, build) != 0) {
            fprintf(stderr, "window: diag179: the progress file is another build's or not one: "
                            "a new run\n");
        }
        free(buf);
    }
    fclose(f);
}

/* src copied to dst (both read and written through the gate: dst inside
   logs/diag179); 0 copied */
static int copy_file(const char *src, const char *dst)
{
    FILE *in = ico_fopen(src, "rb");
    if (in == NULL) {
        return -1;
    }
    FILE *out = ico_fopen(dst, "wb");
    if (out == NULL) {
        fclose(in);
        return -1;
    }
    char buf[65536];
    size_t n;
    int bad = 0;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        bad |= fwrite(buf, 1, n, out) != n;
    }
    fclose(in);
    bad |= fclose(out) != 0;
    return bad ? -1 : 0;
}

void window_diag179_fs_root(void)
{
    char dir[ICO_PATH_MAX];
    if (ico_host_logs_dir(dir, sizeof(dir)) != 0) {
        return;
    }
    /* logs/diag179's parent first (a phone that never ran the game) */
    char parent[ICO_PATH_MAX];
    snprintf(parent, sizeof(parent), "%s", dir);
    char *slash = strrchr(parent, '/');
    if (slash != NULL) {
        *slash = '\0';
        (void)ico_mkdir(parent);
    }
    (void)ico_mkdir(dir);
    ico_fs_diag179_root(dir);
}

static void crumb_words(char *out, size_t cap);

/* ------------------------------------------------------ the restart */

#define D179_RESTART_AFTER_MS 3000.0
#define D179_RESTART_WAIT_MS 10000u
static int s_restartTried;
static void share_zip(void);

/* The app started again by itself (host_android.h ico_android_diag_restart),
   the log and the progress on the disc first; at most ICO_D179_RESTARTS
   starts after the first, by hand or by itself.  Returns only when the
   restart did not come (the reopen by hand is the fallback): 0 */
/* the restart asked of the Java side, not yet come (0 none): the pump's,
   so no wait holds the game thread on a working device */
static double s_restartAskedAt;

/* block: wait here for the restart (D179_RESTART_WAIT_MS at most, under the
   watchdog's 60 s): only where the device is lost, nothing more to present,
   and the window's loss path would end the process before it came */
static int self_restart(const char *why, int block)
{
    char no[160];
    if (!s_saveOk) {
        /* the counts are not on the disc: a restart could repeat for ever */
        fprintf(stderr,
                "window: diag179: not started again by itself (%s): the progress file "
                "is not written\n",
                why);
        return 0;
    }
    if (!ico_d179_may_restart(&s_p)) {
        fprintf(stderr,
                "window: diag179: not started again by itself (%s): %d starts already, "
                "the most\n",
                why, s_p.starts);
        if (ico_d179_may_reopen(&s_p)) {
            /* the app's own starts used up, starts by hand left: the
               player opens it again (the screen says so) */
            s_p.restartAsked = 0;
            save();
            snprintf(s_reopenWords, sizeof(s_reopenWords),
                     "The test cannot start the app again by itself any more. Open it again "
                     "from the home screen to go on.");
            return 0;
        }
        /* the last start the test may make: the run ends here, its answers
           written and zipped now (the loss box may follow; no further start
           is needed to show them) */
        if (!s_p.finished) {
            ico_d179_skip_rest(&s_p, "not run: the last start the test may make ended here");
            save();
            share_zip();
            s_phase = PH_END;
        }
        return 0;
    }
    s_p.restartAsked = 1;      /* the next start counts on the app's own bound */
    ico_d179_mark_ended(&s_p); /* this start's end: the next one goes on without asking */
    save();
    fprintf(stderr,
            "window: diag179: starting again by itself (%s): %d of at most %d such starts so far\n",
            why, s_p.selfStarts, ICO_D179_SELF_RESTARTS);
    /* the run's own end, before the restart's kill: the next start reads
       "clean" (or "clean, after: graphics device lost" when a loss came
       first) in place of an unexplained SIGKILL, and the attempts' marks
       read it as such (vu_zero_mark.c vu_zero_mark_end_kind); every such
       file is the test build's own, under logs/diag179 (host_config.c
       ico_host_logs_dir), never read by a normal build */
    last_run_end_clean();
    ico_host_log_flush();
    if (ico_android_diag_restart(no, sizeof(no)) != 0) {
        fprintf(stderr, "window: diag179: could not start again by itself: %s\n", no);
        s_p.restartAsked = 0; /* the next start is by hand */
        save();
        return 0;
    }
    /* the process ends from the Java side moments later */
    if (!block) {
        s_restartAskedAt = now_ms(); /* window_diag179_pump says so if it does not come */
        return 1;
    }
    for (unsigned waited = 0; waited < D179_RESTART_WAIT_MS; waited += 100u) {
        SDL_Delay(100);
    }
    fprintf(stderr, "window: diag179: the restart did not come: open the app again by hand\n");
    s_p.restartAsked = 0;
    save();
    return 0;
}

void window_diag179_device_lost(void)
{
    static SDL_AtomicInt s_once;
    if (!SDL_CompareAndSwapAtomicInt(&s_once, 0, 1)) {
        return;
    }
    /* the step in flight (a journey, a part's start, a live configuration,
       or a step the bench did not see end) is the loss's */
    const int step = s_p.inflight;
    if (step >= 0 && step < s_p.nSteps && s_p.state[step] == ICO_D179_RUNNING) {
        char note[ICO_D179_NOTE * 3], cw[ICO_D179_NOTE * 2];
        crumb_words(cw, sizeof(cw));
        snprintf(note, sizeof(note), "lost the device (the window's loss handler): %s; %s",
                 s_p.inflightWhat[0] ? s_p.inflightWhat : "nothing named", cw);
        ico_d179_end(&s_p, step, ICO_D179_LOST, note, 0.0, 0);
        fprintf(stderr, "window: diag179: step %s: %s: %s\n", ico_d179_steps(NULL)[step].id,
                ico_d179_state_word(ICO_D179_LOST), note);
    }
    ico_d179_mark_ended(&s_p); /* a loss is an answer: the next start goes on */
    save();
    (void)self_restart("the graphics device was lost", 1);
}

/* ------------------------------------------------------ the settings */

static void env_set(const char *k, const char *v)
{
    setenv(k, v, 1);
    fprintf(stderr, "window: diag179: %s=%s\n", k, v);
}

/* the group's start-time settings (each an environment word the tests
   use, read when the renderer starts):
     G1  the safe base B0, the second start of the phone's last release:
         the loss ladder's row 1 (no vertex pre-pass, no zero-area cull,
         twins, fast pixel build or one-pass blend, no submit ahead, no rate
         card), no in-play trial, no index compaction; robust access from
         main_android.c
     G2  the vertex pre-pass by the compute record (the ladder's row 0),
         the speed-ups' own start-up tests run, none of them drawn in play
         (the judge off: each one on in its own step alone), the one-pass
         blend's small form without its check, no compaction; lean (its
         start lost the device once): the speed-ups' tests not run either
     G2B as G2 with every corner read (the flat outputs off) and the
         one-pass blend's whole form
   the run's end screen: G1's (the safest) */
static int s_lean; /* this start's part runs without what its start tried */

/* The first screen's watch: a start whose first screen is not up after
   D179_FIRST_SCREEN_MS (the renderer still preparing or held in its
   driver, nothing presented) says so in a system message box with what it
   was doing and where its log is, so a black start is never silent */
#define D179_FIRST_SCREEN_MS 60000u

static int SDLCALL first_screen_watch(void *u)
{
    (void)u;
    for (unsigned waited = 0; waited < D179_FIRST_SCREEN_MS; waited += 500u) {
        if (s_started) {
            return 0;
        }
        SDL_Delay(500);
    }
    if (s_started) {
        return 0;
    }
    char text[700];
    const char *step = ico_diag_last_step();
    const char *log = ico_diag_log_path();
    snprintf(text, sizeof(text),
             "The test has not shown its first screen after %u seconds. It was: %s. If this "
             "stays, please close the app and send the folder %s (its file ico-pc.log).",
             D179_FIRST_SCREEN_MS / 1000u, step && step[0] ? step : "starting",
             s_dir[0] ? s_dir
                      : (log && log[0] ? log : "Android/data/com.defnf.icopc/files/logs/diag179"));
    fprintf(stderr, "window: diag179: no first screen after %u s (%s)\n",
            D179_FIRST_SCREEN_MS / 1000u, step && step[0] ? step : "starting");
    ico_host_log_flush();
    ico_android_message_box(text, 0);
    return 0;
}

/* what window_diag179_video set (the progress takes it at the env) */
static int s_vidScale = -2, s_vidWasScale, s_vidWasW, s_vidWasH, s_vidWasAA, s_vidWasUp;

void window_diag179_video(int w, int h)
{
    (void)w;
    IcoVideoOptions o;
    ico_video_get(&o);
    s_vidWasScale = o.resScale;
    s_vidWasW = o.resW;
    s_vidWasH = o.resH;
    s_vidWasAA = o.antiAlias;
    s_vidWasUp = o.upscale;
    const IcoVideoOptions was = o;
    if (!(o.resScale >= 1 && o.resW == 0 && o.resH == 0)) {
        /* a window-sized, pixel-sized or automatic scene: the whole-number
           scale at or below the window's (never above the player's load) */
        const double s = h > 0 ? (double)h / 448.0 : 1.0;
        o.resScale = s >= 1.0 ? (int)s : 1;
        o.resW = o.resH = 0;
    }
    o.antiAlias = ICO_AA_OFF;
    o.upscale = ICO_UPSCALE_OFF;
    s_vidScale = o.resScale;
    if (memcmp(&o, &was, sizeof(o)) != 0) {
        ico_video_set(&o); /* in memory: never written */
    }
    fprintf(stderr,
            "window: diag179: the run's settings: the scene at %dx (the player's: %s %d, %dx%d), "
            "anti-aliasing off (the player's %d), upscaling off (the player's %d); the player's "
            "other settings kept\n",
            o.resScale, was.resScale == ICO_RES_AUTO ? "auto" : "scale", was.resScale, was.resW,
            was.resH, was.antiAlias, was.upscale);
}

void window_diag179_env(void)
{
    if (s_envDone) {
        return;
    }
    s_envDone = 1;
    s_envMs = now_ms();
    {
        SDL_Thread *w = SDL_CreateThread(first_screen_watch, "d179-first-screen", NULL);
        if (w != NULL) {
            SDL_DetachThread(w);
        }
    }
    load();
    if (s_dir[0] == '\0') {
        snprintf(s_fatal, sizeof(s_fatal), "its logs folder could not be found or made");
    }
    uint8_t was[ICO_D179_STEPS_MAX];
    memcpy(was, s_p.state, sizeof(was));
    char boot[LAST_RUN_BOOT_MAX], bootWas[sizeof(s_p.boot)];
    snprintf(bootWas, sizeof(bootWas), "%s", s_p.boot);
    if (last_run_boot_now(boot, sizeof(boot)) != 0) {
        boot[0] = '\0';
    }
    (void)ico_d179_set_boot(&s_p, boot);
    if (s_vidScale != -2) {
        s_p.runScale = s_vidScale;
        s_p.playerScale = s_vidWasScale;
        s_p.playerResW = s_vidWasW;
        s_p.playerResH = s_vidWasH;
        s_p.playerAA = s_vidWasAA;
        s_p.playerUp = s_vidWasUp;
    }
    {
        IcoVideoOptions v;
        ico_video_get(&v);
        s_p.glowOn = v.effectGlow != 0;
        s_p.framerateUncapped = v.framerate == ICO_FRAMERATE_UNCAPPED;
    }
    IcoD179Start st;
    ico_d179_start(&s_p, &st);
    s_st = st;
    s_group = st.group;
    s_lean = st.lean;
    s_lostLast = st.lost;
    /* the first thing a start writes, before any graphics work past the
       title: that it was reached (the next start reads whether this one
       reached its end) */
    fprintf(stderr,
            "window: diag179: start reached: start %d of the run, the phone's boot %s%s%s%s\n",
            s_p.starts, boot[0] ? boot : "not read",
            s_p.rebooted ? " (the phone restarted since the last start, boot " : "",
            s_p.rebooted ? bootWas : "", s_p.rebooted ? ")" : "");
    if (st.unexpected) {
        fprintf(stderr,
                "window: diag179: the last start stopped unexpectedly (it did not reach its end) "
                "in %s%s: this start asks before going on\n",
                st.stopped >= 0 ? ico_d179_steps(NULL)[st.stopped].id : "no step",
                st.crashed >= 0 ? "; the phone restarted (or was switched off) during it" : "");
    }
    save();
    ico_host_log_flush();
    for (int i = 0; i < s_p.nSteps; i++) {
        if (was[i] == ICO_D179_RUNNING && s_p.state[i] != ICO_D179_RUNNING) {
            /* the step the last start ended inside, as the reader takes it */
            fprintf(stderr, "window: diag179: step %s: %s: %s\n", ico_d179_steps(NULL)[i].id,
                    ico_d179_state_word(s_p.state[i]), s_p.note[i]);
        }
    }
    fprintf(stderr,
            "window: diag179: issue 179's test build: start %d of the run, %s%s; %d step%s the "
            "last start ended inside%s\n",
            s_p.starts, s_group >= 0 ? ico_d179_group_words(s_group) : "every step ended",
            s_lean ? " (lean: without what its start lost the device in)" : "", s_lostLast,
            s_lostLast == 1 ? "" : "s",
            s_lostLast ? " (marked lost, or to run again with the breadcrumbs)" : "");
    /* the start before's log kept as its own (the logs folder keeps one
       previous log alone: the share zip holds every start's) */
    if (s_p.starts > 1) {
        char prev[ICO_PATH_MAX], keep[ICO_PATH_MAX], name[48];
        snprintf(name, sizeof(name), "start-%d.log", s_p.starts - 1);
        if (dir_path(prev, sizeof(prev), "ico-pc-previous.log") == 0 &&
            dir_path(keep, sizeof(keep), name) == 0 && copy_file(prev, keep) == 0) {
            fprintf(stderr, "window: diag179: the start before's log kept as %s\n", name);
        }
    }
    /* the variant's own pipeline cache, in logs/diag179 (read and written
       there alone; the game's own cache file is never written): the first
       start seeded from the game's (read only), each later start warm from
       the one before.  A start that ended inside a part's start (its
       graphics prepared there) drops it, as the release drops its cache
       after a driver crash while a pipeline was built (diag_host.c
       driver_crash_plan); after a device loss the release keeps its cache
       and writes no more of it (vk_pipeline.c vkr_cache_write: deviceLost),
       so the file a loss leaves is the release's own case */
    {
        char name[40], mine[ICO_PATH_MAX];
        int startLost = 0;
        for (int i = 0; i < s_p.nSteps; i++) {
            startLost |=
                was[i] == ICO_D179_RUNNING && ico_d179_steps(NULL)[i].kind == ICO_D179_K_START;
        }
        if (rd_pipeline_cache_file(name, sizeof(name)) == 0 &&
            dir_path(mine, sizeof(mine), name) == 0) {
            unsigned long long size = 0;
            if (startLost && ico_path_kind(mine, &size, NULL) == 0) {
                (void)remove(mine);
                fprintf(stderr, "window: diag179: the pipeline cache dropped (the start before "
                                "ended while it prepared the graphics)\n");
            } else if (ico_path_kind(mine, &size, NULL) != 0) {
                char pref[ICO_PATH_MAX], theirs[ICO_PATH_MAX + 48];
                if (ico_android_cache_dir(pref, sizeof(pref)) == 0) {
                    snprintf(theirs, sizeof(theirs), "%s/%s", pref, name);
                    if (copy_file(theirs, mine) == 0) {
                        fprintf(stderr, "window: diag179: the pipeline cache seeded from the "
                                        "game's (read only)\n");
                    }
                }
            }
            rhi_set_pipeline_cache_path(mine);
            ico_diag_set_pipeline_cache(0, mine);
            fprintf(stderr, "window: diag179: the pipeline cache is %s (written there alone)\n",
                    name);
        }
    }
    /* the part's start-time settings (diag179_plan.c ico_d179_group_env) */
    const char *kv[16][2];
    char ride[16], room[16];
    snprintf(ride, sizeof(ride), "%d", ico_region_stage(41)); /* the ride in, this disc's */
    snprintf(room, sizeof(room), "%d", ico_region_stage(3));  /* the first room */
    /* robust access set before the window's robust step reads it (it runs
       before the renderer: L5-1) from the last start's device (an Arm Mali:
       vk_device.c sets it again there); the lean pre-pass part's "0"
       below rules over it */
    if (s_p.robust == 1 && getenv("ICO_GPU_ROBUST") == NULL) {
        env_set("ICO_GPU_ROBUST", "1");
    }
    /* (a start that asks first, stopped unexpectedly or at stage 1's end:
       the safe settings, no start-up test, until it is answered) */
    const int n = ico_d179_group_env(&s_p, st.env, s_lean, ride, room, kv, 16);
    for (int i = 0; i < n; i++) {
        if (kv[i][1] != NULL) {
            env_set(kv[i][0], kv[i][1]);
        } else {
            unsetenv(kv[i][0]);
            fprintf(stderr, "window: diag179: %s unset\n", kv[i][0]);
        }
    }
    ico_diag_set_probe(D179_PROBE);
    save();
}

/* the part's start step ended: the start-up tests are over (the renderer
   is drawing at the title), their verdicts from the attempt ledger */
static void start_step_end(void)
{
    const int st = s_group >= 0 ? ico_d179_group_start(s_group) : -1;
    if (st < 0 || s_p.state[st] != ICO_D179_RUNNING) {
        return;
    }
    static const int rows[] = {ICO_ATT_AB_ZERO,      ICO_ATT_AB_NODISCARD, ICO_ATT_AB_FASTPS,
                               ICO_ATT_AB_ND_CAMERA, ICO_ATT_AB_ONEPASS,   ICO_ATT_FLAT0,
                               ICO_ATT_COMPACTION,   ICO_ATT_REC_NEED};
    char note[ICO_D179_NOTE * 2];
    size_t at = 0;
    note[0] = '\0';
    at += (size_t)snprintf(note + at, sizeof(note) - at, "started%s:", s_lean ? " lean" : "");
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]) && at < sizeof(note); i++) {
        at += (size_t)snprintf(note + at, sizeof(note) - at, "%s %s %s", i ? ";" : "",
                               ico_attempt_name(rows[i]),
                               ico_attempt_state_word(ico_attempt_state_of(rows[i])));
    }
    ico_d179_end(&s_p, st, ICO_D179_DONE, note, 0.0, 0);
    fprintf(stderr, "window: diag179: step %s: done: %s\n", ico_d179_steps(NULL)[st].id, note);
    save();
}

/* the breadcrumbs after a loss: the passes the GPU began and finished last,
   named from the pass ring, into the step's note (before the app ends) */
static void crumb_words(char *out, size_t cap)
{
    rd_bench_d179_crumbs(out, cap); /* rd_bench_run.h: the words, the pass ring's names */
}

/* ------------------------------------------------------- the screen */

static void say(const char *a, const char *b, const char *c)
{
    const int next = 1 - s_lineAt;
    snprintf(s_line[next][0], sizeof(s_line[next][0]), "%s", a ? a : "");
    snprintf(s_line[next][1], sizeof(s_line[next][1]), "%s", b ? b : "");
    snprintf(s_line[next][2], sizeof(s_line[next][2]), "%s", c ? c : "");
    s_lineAt = next;
}

static void draw_box(void)
{
    static const uint8_t title[4] = {0x80, 0x7C, 0x70, 0x80};
    static const uint8_t body[4] = {0x66, 0x64, 0x5E, 0x80};
    static const uint8_t back[4] = {0, 0, 0, 0x70};
    const int at = s_lineAt;
    ui_draw_rect(40.0f, 10.0f, 600.0f, 104.0f, back);
    ui_draw_text(UI_GRID_CX, 34.0f, 18.0f, title, s_line[at][0],
                 UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
    ui_draw_text(UI_GRID_CX, 60.0f, 14.0f, body, s_line[at][1],
                 UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
    ui_draw_text(UI_GRID_CX, 84.0f, 14.0f, body, s_line[at][2],
                 UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
    if (s_shareShown) {
        static const uint8_t button[4] = {0x20, 0x30, 0x48, 0x78};
        ui_draw_rect(200.0f, 300.0f, 440.0f, 380.0f, button);
        ui_draw_text(UI_GRID_CX, 336.0f, 22.0f, title, "Share",
                     UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
        ui_draw_text(UI_GRID_CX, 362.0f, 12.0f, body, "(tap anywhere in the lower half)",
                     UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
    }
}

/* the game's own overlay first, then the box (outside the bench) */
static void overlay(const RdOverlayCtx *ctx, void *user)
{
    (void)user;
    if (s_prevOverlay) {
        s_prevOverlay(ctx, s_prevOverlayUser);
    }
    ui_begin_overlay(ctx);
    draw_box();
    ui_end_overlay();
}

/* inside the bench: the box alone, its status in the third line */
static void bench_overlay(const RdOverlayCtx *ctx, void *user)
{
    (void)user;
    const int at = s_lineAt;
    snprintf(s_line[at][2], sizeof(s_line[at][2]), "%s (a tap skips this step)",
             window_bench_diag_status());
    ui_begin_overlay(ctx);
    draw_box();
    ui_end_overlay();
}

static bool SDLCALL watch(void *user, SDL_Event *e)
{
    (void)user;
    if (e->type == SDL_EVENT_FINGER_DOWN || e->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        float y = 0.0f;
        if (e->type == SDL_EVENT_FINGER_DOWN) {
            y = e->tfinger.y;
        } else {
            int w = 0, h = 0;
            SDL_Window *win = SDL_GetWindowFromID(e->button.windowID);
            if (win != NULL && SDL_GetWindowSize(win, &w, &h) && h > 0) {
                y = e->button.y / (float)h;
            }
        }
        if (!s_inBench && s_shareShown && y >= 0.5f) {
            s_shareTaps++; /* the Share button: the lower half */
        } else if (!s_inBench) {
            s_taps++;
        } else {
            s_benchTaps++; /* the first skips the step (the bench's), two end the test */
        }
    } else if (e->type == SDL_EVENT_WILL_ENTER_BACKGROUND ||
               e->type == SDL_EVENT_DID_ENTER_BACKGROUND) {
        s_bgNow = 1;
    } else if (e->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
        s_bgNow = 0;
    }
    return true;
}

/* ------------------------------------------------------- the start */

static int title_stage(void)
{
    return ico_region_cur()->stage_title;
}

void window_diag179_start(void)
{
    if (s_started) {
        return;
    }
    s_started = 1;
    if (!s_envDone) {
        window_diag179_env(); /* not reached before the renderer: the progress anyway */
    }
    const IcoRegionInfo *r = ico_region_cur();
    s_lay.stageTitle = r->stage_title;
    s_lay.layoutScene = r->layout_scene;
    s_lay.layoutTitleContinue = r->layout_title_continue;
    s_lay.layoutTitleNew = r->layout_title_new;
    s_lay.layoutVibe = r->layout_vibe;
    s_lay.layoutLoadFiles = r->layout_load_files;
    s_lay.layoutPause = r->layout_pause;
    s_lay.layoutMcFiles = r->layout_mc_files;
    s_lay.layoutLoad = r->layout_load;
    s_lay.layoutQuit = -1; /* read each pump, as the New Game screen's */
    s_lay.itemContinue = r->row_title_continue;
    s_lay.itemNew = r->row_title_new;
    s_lay.menuItem = s_lay.inputReady = -1;
    s_lay.layoutNewGame = -1; /* read each pump: the screen's layout once built */
    s_lay.padConfirm = r->pad_confirm;
    s_lay.padBack = r->pad_back;
    {
        static const int pal[ICO_D179_PICK_STAGES] = {1, 41, 42, 43, 45, 40, 3};
        int st[ICO_D179_PICK_STAGES];
        for (int i = 0; i < ICO_D179_PICK_STAGES; i++) {
            st[i] = ico_region_stage(pal[i]);
        }
        ico_d179_pick_init(&s_pick, st, r->stage_title);
        /* what the run kept already: kept no second time, and the ready
           bits the journey's presses read (the room's pause) */
        ico_d179_pick_mark_kept(&s_pick, &s_p);
        s_ready |= (ico_d179_slot_kept(&s_p, 0) ? ICO_D179_J_TITLE_KEPT : 0) |
                   (ico_d179_slot_kept(&s_p, ICO_D179_PICK_STAGES - 1) ? ICO_D179_J_ROOM_KEPT : 0);
    }
    ico_d179_dir_init(&s_dr, s_group);
    /* the game's pad is the build's own from here: a stray touch starts
       nothing (the touches reach the screens alone) */
    (void)ico_pad_script_parse("0 0\n", "diag179");
    (void)SDL_AddEventWatch(watch, NULL);
    s_prevOverlay = rd_get_present_overlay(&s_prevOverlayUser);
    rd_set_present_overlay(overlay, NULL);
    rd_png_prepare();
    /* this start's read of how the start before ended (Android's exit
       record) and the system log before it: rewritten at each start, so
       kept per start for the share zip */
    {
        static const char *const names[2][2] = {{"exit-info.txt", "exit-info"},
                                                {"system-log-previous.txt", "system-log"}};
        for (int i = 0; i < 2; i++) {
            char src[ICO_PATH_MAX], dst[ICO_PATH_MAX], name[64];
            snprintf(name, sizeof(name), "start-%d-%s.txt", s_p.starts, names[i][1]);
            if (dir_path(src, sizeof(src), names[i][0]) == 0 &&
                dir_path(dst, sizeof(dst), name) == 0) {
                (void)copy_file(src, dst);
            }
        }
    }
    /* robust access as the device was made (vk_device.c sets it on an Arm
       Mali from the Vulkan vendor id before the device; read nowhere before) */
    {
        const char *rb = getenv("ICO_GPU_ROBUST");
        s_p.robust = rb != NULL && strcmp(rb, "1") == 0;
        fprintf(stderr, "window: diag179: robust access %s\n",
                s_p.robust ? "on" : "as the release chooses");
    }
    s_startShownMs = now_ms();
    s_p.skipOpening = ico_opt_skip_opening() != 0;
    /* this start's graphics preparation (the next starts' estimate) */
    if (s_envMs > 0.0) {
        s_p.prepMs = now_ms() - s_envMs;
        fprintf(stderr, "window: diag179: this start's graphics preparation took %.0f s\n",
                s_p.prepMs / 1000.0);
        save();
    }
    int steps = 0;
    (void)ico_d179_steps(&steps);
    /* this start's preparation is over here: the starts still to come counted */
    const double est = ico_d179_estimate_ms(&s_p, ICO_D179_PICK_STAGES, 0.0, 0);
    fprintf(stderr,
            "window: diag179: on: %d steps in %d parts, at most %d reopens asked, the "
            "measuring held to %.0f minutes; about %.0f minutes from here; the settings and "
            "saves are not written (the settings in memory alone)\n",
            steps, ICO_D179_GROUPS, ICO_D179_RESTARTS, ICO_D179_BOUND_MS / 60000.0, est / 60000.0);
    s_phase = s_fatal[0]    ? PH_FATAL
              : s_st.ask    ? PH_ASK
              : s_st.gate   ? PH_GATE
              : s_group < 0 ? PH_END
                            : PH_INTRO;
    if (s_phase == PH_FATAL) {
        /* the last resort: words on the screen and the log to share */
        char a[260];
        snprintf(a, sizeof(a), "The test could not start: %s.", s_fatal);
        say(a, "Please send the log: Android/data/com.defnf.icopc/files/logs/diag179.",
            "Tap to share it.");
        fprintf(stderr, "window: diag179: the test cannot start: %s\n", s_fatal);
        return;
    }
    s_phaseMs = now_ms();
    if (s_phase == PH_INTRO) {
        char b[200], c[200];
        if (s_p.starts <= 1) {
            snprintf(b, sizeof(b),
                     "Part 1 plays the opening by itself and measures; it cannot close the app. "
                     "Then it asks you to share. About %.0f minutes in all.",
                     est / 60000.0);
            snprintf(c, sizeof(c),
                     "After that the screen may go black or the app may close: it starts again "
                     "by itself, or open it again (by hand at most %d times).",
                     ICO_D179_RESTARTS);
            say("A test build made for one bug report. It is not the game.", b, c);
        } else {
            snprintf(b, sizeof(b), "%s",
                     s_lostLast ? "The last step closed the app. That is "
                                  "an answer: it was written down."
                                : "Going on from where it stopped.");
            snprintf(c, sizeof(c), "About %.0f minutes left. Tap twice to end the test here.",
                     est / 60000.0);
            say("The test goes on.", b, c);
        }
    }
}

/* ------------------------------------------------- the frames kept */

static void keep_frame(int slot)
{
    void *buf = NULL;
    size_t len = 0;
    uint32_t dumped = 0;
    char name[48], path[ICO_PATH_MAX];
    if (s_p.nFrames >= ICO_D179_FRAMES ||
        !rd_dump_retained_frame_mem(s_pick.armedFrame, &buf, &len, &dumped) || buf == NULL) {
        ico_d179_pick_done(&s_pick, 0);
        return;
    }
    snprintf(name, sizeof(name), "frame-%d.rddump", slot);
    FILE *f = NULL;
    if (dir_path(path, sizeof(path), name) == 0) {
        f = ico_fopen(path, "wb");
    }
    const size_t put = f ? fwrite(buf, 1, len, f) : 0;
    if (f) {
        fclose(f);
    }
    free(buf);
    if (put != len) {
        fprintf(stderr, "window: diag179: %s (frame %u) could not be written\n",
                ico_d179_pick_words(slot), dumped);
        ico_d179_pick_done(&s_pick, 0);
        return;
    }
    IcoD179Frame *fr = &s_p.frame[s_p.nFrames++];
    memset(fr, 0, sizeof(*fr));
    fr->stage = stage_no;
    fr->kind = slot == 2   ? ICO_BENCH_BOAT
               : slot == 3 ? ICO_BENCH_HALL43
               : slot == 4 ? ICO_BENCH_HALL45
               : slot == 6 ? ICO_BENCH_ROOM3
                           : ICO_D179_KIND_OTHER + slot;
    fr->number = dumped;
    fr->bytes = len;
    snprintf(fr->file, sizeof(fr->file), "%s", name);
    ico_d179_pick_done(&s_pick, 1);
    if (slot == 0) {
        s_ready |= ICO_D179_J_TITLE_KEPT;
    }
    if (slot == ICO_D179_PICK_STAGES - 1) {
        s_ready |= ICO_D179_J_ROOM_KEPT;
    }
    fprintf(stderr, "window: diag179: kept %s: frame %u, stage %d, %zu bytes (%d of at most %d)\n",
            ico_d179_pick_words(slot), dumped, stage_no, len, s_p.nFrames, ICO_D179_FRAMES);
    save();
}

/* this start plays the opening (its next step, or the one running, is a
   journey) */
static int journey_wanted(void)
{
    if (s_journeyStep >= 0) {
        return 1;
    }
    const int next = ico_d179_next(&s_p, s_group);
    return next >= 0 && ico_d179_steps(NULL)[next].kind == ICO_D179_K_JOURNEY;
}

/* the live phase's configuration being measured (-1 none) and its sums */
static int s_liveStep = -1, s_liveMeasuring;
static char s_liveExtra[64];  /* the configuration's words (the resolution's) */
static uint64_t s_liveAhead0; /* the jobs submitted ahead before the configuration */
static IcoD179Live s_live;
static uint32_t s_roomPics; /* pictures in the first room this start */

void window_diag179_picture(const struct RdPerfRecord *r)
{
    if (stage_no == ico_region_stage(3) && current_layout_id != s_lay.layoutPause) {
        s_roomPics++;
    }
    if (s_liveStep >= 0 && s_liveMeasuring) {
        RdOverlapNow ov;
        const int fol = rd_overlap_now(r->replay, &ov) ? 1 : 0;
        uint32_t over = 0;
        for (int k = 0; fol && k < RD_OV_KINDS; k++) {
            over += ov.over[k];
        }
        ico_d179_live_add(&s_live, r->presented, r->presentEndMs, r->gpuValid, r->gpuMs,
                          r->interpolated, fol, fol && ov.beforeAtRecord == RD_OV_BEFORE_RUNNING,
                          fol && ov.beforeAtSubmit == RD_OV_BEFORE_RUNNING, over);
        return;
    }
    if ((s_phase != PH_JOURNEY && s_phase != PH_INTRO) || !journey_wanted() || s_journeyPlay ||
        (s_journeyStep < 0 && s_p.nFrames > 0)) {
        return; /* no journey keeping frames in this start: nothing kept */
    }
    const int opening = stage_no == title_stage() && current_layout_id == s_lay.layoutScene;
    (void)ico_d179_pick_picture(&s_pick, stage_no, opening, r->vuTris, r->frame);
}

static void pump_keep(void)
{
    const int slot = s_pick.armed;
    if (slot < 0 || !rd_frame_retained(s_pick.armedFrame)) {
        return;
    }
    if (s_pick.named[slot]) {
        uint32_t statue = 0, guards = 0;
        if (s_pick.armedFrame == s_hallChecked) {
            return;
        }
        s_hallChecked = s_pick.armedFrame;
        if (!rd_frame_retained_named(s_pick.armedFrame, &statue, &guards) ||
            (statue == 0 && guards == 0)) {
            ico_d179_pick_done(&s_pick, 0); /* the arm moves on */
            return;
        }
    }
    keep_frame(slot);
}

/* ------------------------------------------------------ the presses */

static void pad_press(int word)
{
    char text[64];
    const unsigned t = ico_pad_script_tick() + 1u;
    snprintf(text, sizeof(text), "%u %x\n%u 0\n", t, (unsigned)word, t + 3u);
    (void)ico_pad_script_parse(text, "diag179");
}

/* ------------------------------------------------------ the steps */

/* the kept frames listed (their kinds and numbers, no bytes): each is
   read from the disc for its own run alone and freed after it (the memory
   rule: one frame in memory at a time) */
static int s_keptFrame[ICO_D179_FRAMES]; /* s_kept[i]'s place in s_p.frame */

static void free_kept(void)
{
    for (int i = 0; i < s_nKept; i++) {
        free((void *)s_kept[i].bytes);
    }
    memset(s_kept, 0, sizeof(s_kept));
    s_nKept = 0;
    s_keptLoaded = 0;
}

static void load_kept(void)
{
    char path[ICO_PATH_MAX];
    if (s_keptLoaded) {
        return;
    }
    s_keptLoaded = 1;
    for (int i = 0; i < s_p.nFrames && s_nKept < ICO_D179_FRAMES; i++) {
        const IcoD179Frame *fr = &s_p.frame[i];
        unsigned long long size = 0;
        if (fr->file[0] == '\0' || dir_path(path, sizeof(path), fr->file) != 0 ||
            ico_path_kind(path, &size, NULL) != 0 || size == 0 || size > ICO_BENCH_FRAME_BYTES) {
            continue;
        }
        s_kept[s_nKept].bytes = NULL;
        s_kept[s_nKept].len = (size_t)size;
        s_kept[s_nKept].kind = fr->kind;
        s_kept[s_nKept].number = fr->number;
        s_keptFrame[s_nKept] = i;
        s_nKept++;
    }
    fprintf(stderr,
            "window: diag179: %d of %d kept pictures found for this start's steps (each read "
            "for its own run alone)\n",
            s_nKept, s_p.nFrames);
}

/* kept frame k's bytes read (0), -1 not */
static int read_kept(RdBenchKept *k, int place)
{
    char path[ICO_PATH_MAX];
    const IcoD179Frame *fr = &s_p.frame[s_keptFrame[place]];
    if (dir_path(path, sizeof(path), fr->file) != 0) {
        return -1;
    }
    FILE *f = ico_fopen(path, "rb");
    void *buf = f ? malloc(k->len) : NULL;
    const size_t got = buf ? fread(buf, 1, k->len, f) : 0;
    if (f) {
        fclose(f);
    }
    if (got != k->len) {
        free(buf);
        return -1;
    }
    k->bytes = buf;
    return 0;
}

/* the phone's free memory (MemAvailable, kB; 0 not read) */
static long avail_kb(void)
{
    MemBreakdown m;
    return mem_breakdown_read("", MEM_BD_PROC, &m, NULL) == 0 ? m.availKb : 0;
}

/* Android's thermal status now (-1 not read) */
static int thermal_now(void)
{
    ThermalSample t;
    return window_thermal_now(&t) ? t.status : -1;
}

/* the kept frame of a bench frame's place (1-based), -1 none */
static int frame_of(int place)
{
    if (place < 1 || place > s_runN) {
        return -1;
    }
    for (int i = 0; i < s_p.nFrames; i++) {
        if (s_p.frame[i].number == s_runKept[place - 1].number) {
            return i;
        }
    }
    return -1;
}

static int s_applies; /* the step's frames where its switch applies */
/* the next frame summary is the same frame's second round: merged */
static int s_mergeNext;
static IcoD179Res s_pend[ICO_D179_FRAMES * 2];
static int s_nPend;

/* the twins' subjects: each kept frame's passes through them or why none
   (rd_bench_d179_subject_frame), into the step's note */
static char s_subjFrames[ICO_D179_NOTE * 2];

static void summary(void *user, const RdBenchFrameSum *fs)
{
    (void)user;
    if (s_curStep < 0 || fs->nVariants < 1) {
        return;
    }
    const int fi = frame_of(fs->frame);
    const IcoD179Step *st = &ico_d179_steps(NULL)[s_curStep];
    {
        char w[400];
        if (rd_bench_d179_subject_frame(st->sw, w, sizeof(w)) >= 0) {
            const size_t l = strlen(s_subjFrames);
            snprintf(s_subjFrames + l, sizeof(s_subjFrames) - l, "; %s: %s",
                     fi >= 0 ? s_p.frame[fi].file : "a picture", w);
            fprintf(stderr, "window: diag179: step %s: %s: %s\n", st->id,
                    fi >= 0 ? s_p.frame[fi].file : "a picture", w);
        }
    }
    if (st->sw == ICO_D179_SW_NONE && fi >= 0 && s_group >= 0) {
        /* the group's baseline on this frame (the forms across starts) */
        s_p.frame[fi].baseHash[s_group] = fs->picRan ? fs->refHash : 0;
        if (!s_picOnly) {
            s_p.frame[fi].baseMs[s_group] = (float)fs->res[0].pic.median;
        }
    }
    s_applies += fs->nVariants > 1;
    if (s_picOnly) {
        return; /* the picture check alone: its differences count, no timing kept */
    }
    IcoD179Res r;
    rd_bench_d179_res(fs, s_curStep, fi, &r); /* rd_bench_run.h */
    if (s_mergeNext && s_nPend > 0) {
        /* the frame's second round (its first not decisive): one result */
        IcoD179Res m;
        ico_d179_res_merge(&s_pend[s_nPend - 1], &r, &m);
        s_pend[s_nPend - 1] = m;
        s_mergeNext = 0;
        return;
    }
    s_mergeNext = 0;
    if (s_nPend < (int)(sizeof(s_pend) / sizeof(s_pend[0]))) {
        s_pend[s_nPend++] = r; /* kept once the step is known to have taken effect */
    }
}

/* A bench step in flight across pumps (H4-1: no wait on the game thread):
   bench_begin sets it up, each pump the director allows runs one kept frame
   (bench_frame), the idle gap and any cooling between frames are the
   director's holds on a screen that keeps presenting, and bench_finish
   writes the outcome */
static struct {
    int active, step, cmp, dry, armedRun, crumbs;
    IcoD179CmpFilter f;
    WindowBenchDiag d;
    RdBenchRunOut out;
    int ran, stop, memLeft;
    int timedIx[ICO_D179_FRAMES], picIx[ICO_D179_FRAMES], nt, np, pass, k, againAt;
    double budget, busyMs, lastBusy, whyLeft;
    uint32_t outW, outH;
} s_bs;

static void bench_finish(void);
/* the step stopped between frames because the phone stayed warm (beside
   rd_bench_run.h's stops) */
#define RD_BENCH_D179_WARM 1001

static void run_bench_step(int step)
{
    const IcoD179Step *st = &ico_d179_steps(NULL)[step];
    char what[ICO_D179_NOTE], note[ICO_D179_NOTE * 3], a[200];
    int place = 0, total = 0;
    if (ico_d179_over_bound(&s_p, step)) {
        ico_d179_end(&s_p, step, ICO_D179_SKIPPED,
                     "not run: the measuring's time bound was "
                     "reached",
                     0.0, 0);
        save();
        return;
    }
    load_kept();
    if (s_nKept == 0) {
        ico_d179_end(&s_p, step, ICO_D179_NA, "not run: no kept picture could be loaded", 0.0, 0);
        save();
        return;
    }
    const int cmp = st->kind == ICO_D179_K_CMP;
    IcoD179CmpFilter f;
    if (cmp) {
        if (rd_bench_cmp_state() != 0) {
            ico_d179_end(&s_p, step, ICO_D179_NA,
                         rd_bench_cmp_state() == 1
                             ? "not run: the compaction turned itself off in this start"
                             : "not run: the compaction is not on in this start (its own start-up "
                               "test refused it, or the vertex pre-pass is off)",
                         0.0, 0);
            save();
            return;
        }
        f.kind = st->sw;
        f.lo = 0;
        f.hi = UINT32_MAX;
        if (s_p.cmpSet[step]) {
            f = s_p.cmp[step];
        }
        rd_bench_cmp_filter(&f);
    }
    {
        /* a judge's subject its own start-up test refused in this start:
           nothing to force; its verdict is the answer (the Mali-G52 passed
           the twins' clipper check in v0.11.15) */
        char verdict[512];
        if (!cmp && rd_bench_d179_not_here(st->sw, verdict, sizeof(verdict))) {
            ico_d179_end(&s_p, step, ICO_D179_NA, verdict, 0.0, 0);
            fprintf(stderr, "window: diag179: step %s: %s\n", st->id, verdict);
            save();
            return;
        }
        if (!cmp && rd_bench_d179_refused(st->sw, verdict, sizeof(verdict))) {
            snprintf(note, sizeof(note), "not run: refused by its start-up test: %s", verdict);
            ico_d179_end(&s_p, step, ICO_D179_NA, note, 0.0, 0);
            fprintf(stderr, "window: diag179: step %s: %s\n", st->id, note);
            save();
            return;
        }
    }
#if ICO_DIAG179_DRYLOSS
    const int dry = st->sw >= ICO_D179_SW_DRY_FAKE && st->sw <= ICO_D179_SW_DRY_KILL ? st->sw : 0;
#else
    const int dry = 0;
#endif
    if (rd_bench_one_set(dry   ? ICO_D179_SW_NONE
                         : cmp ? ICO_D179_SW_COMPACT
                               : st->sw,
                         st->exact, st->words) != 0) {
        ico_d179_end(&s_p, step, ICO_D179_NA, "not run: this build has no such switch", 0.0, 0);
        save();
        return;
    }
    ico_d179_place(&s_p, step, &place, &total);
    snprintf(a, sizeof(a), "Step %d of %d: %s", place, total, st->words);
    say(a, ico_d179_group_words(s_group), "");
    snprintf(what, sizeof(what), "the step's %d kept pictures, %s", s_nKept,
             st->exact ? "timed and their pictures compared" : "timed");
    ico_d179_begin(&s_p, step, what);
    save();
    const double budget = ico_d179_frame_budget(&s_p, s_group, s_nKept, 0.0);
    WindowBenchDiag d;
    memset(&d, 0, sizeof(d));
    d.where = st->id;
    /* sized by the samples, not by a budget to fill (diag179_plan.h, the
       sizing): K timed replays a block, the picture rounds of an exact
       step; the bound's share a frame is the ceiling alone */
    d.frameBudgetMs = 0.0;
    d.k = ICO_D179_BENCH_K;
    d.rounds = 1; /* a second round where the first is not decisive (bench_frame) */
    d.picBudgetMs = 1.0e12;
    d.picRounds = st->exact ? ICO_D179_PIC_ROUNDS : 0;
    d.capMs = budget * s_nKept * 2.0 + 30000.0;
    d.overlay = bench_overlay;
    /* the timed frames (the boat, the hall of 43, the first room) and, for
       an exact step, the others for their picture check alone */
    int kinds[ICO_D179_FRAMES], timedIx[ICO_D179_FRAMES], picIx[ICO_D179_FRAMES], nt = 0, np = 0;
    for (int i = 0; i < s_nKept; i++) {
        kinds[i] = s_kept[i].kind;
    }
    ico_d179_split_frames(kinds, s_nKept, st->exact, timedIx, &nt, picIx, &np);
    s_curStep = step;
    s_applies = 0;
    rd_bench_run_summary_set(summary, NULL);
    s_benchTaps = 0;
    s_inBench = 1;
    /* the breadcrumbs in a risky step's run with them alone (its first run
       without them: their barriers would hide a race; diag179_plan.h) */
    const int armedRun = (st->risky && s_p.armed[step]) || dry; /* the dry run's: armed */
    const int crumbs = armedRun ? rhi_vk_crumb_arm(1) : 0;
    const double t0 = now_ms();
    s_nPend = 0;
    rd_bench_d179_watch(cmp ? ICO_D179_SW_COMPACT : st->sw);
    s_subjFrames[0] = '\0';
    {
        char drop[400];
        (void)rd_bench_d179_subject_frame(st->sw, drop, sizeof(drop)); /* the step's start */
    }
    /* a differing picture's why: from the run's reserve (diag179_plan.h
       ICO_D179_WHY_RESERVE_MS), never past what the first screen said */
    const double whyLeft = ico_d179_why_left_ms(&s_p);
    rd_bench_d179_why_cap(whyLeft > 0.0 ? whyLeft : 1.0);
    (void)rd_bench_d179_why_spent();
#if ICO_DIAG179_DRYLOSS
    if (dry == ICO_D179_SW_DRY_FAKE) {
        rd_bench_d179_dry_fake(4); /* the 4th replay: real passes before it */
        fprintf(stderr, "window: diag179: dry run: dry_fake_loss: the loss fake fires at the "
                        "4th replay\n");
    } else if (dry == ICO_D179_SW_DRY_KILL) {
        fprintf(stderr, "window: diag179: dry run: dry_kill: the process ends itself now, no "
                        "handler (the next start finds the step running)\n");
        ico_host_log_flush();
        (void)raise(SIGKILL);
    }
#endif
    /* each kept frame alone, one a pump (bench_frame): the timed frames
       first, then the others for their picture check alone */
    memset(&s_bs, 0, sizeof(s_bs));
    s_bs.active = 1;
    s_bs.step = step;
    s_bs.cmp = cmp;
    s_bs.dry = dry;
    s_bs.armedRun = armedRun;
    s_bs.crumbs = crumbs;
    if (cmp) {
        s_bs.f = f;
    }
    s_bs.d = d;
    s_bs.stop = RD_BENCH_DONE;
    s_bs.againAt = -1;
    memcpy(s_bs.timedIx, timedIx, sizeof(timedIx));
    memcpy(s_bs.picIx, picIx, sizeof(picIx));
    s_bs.nt = nt;
    s_bs.np = np;
    s_bs.budget = budget;
    s_bs.whyLeft = whyLeft;
    (void)t0;
    (void)rd_read_display_here(NULL, &s_bs.outW, &s_bs.outH);
    ico_d179_dir_bench_begun(&s_dr, step);
}

/* the next kept frame of the step in flight: 1 one ran (or was left out),
   0 none left or the step stopped (then bench_finish) */
static int bench_frame(void)
{
    const IcoD179Step *st = &ico_d179_steps(NULL)[s_bs.step];
    if (s_benchTaps > 0 && s_bs.stop == RD_BENCH_DONE) {
        s_bs.stop = RD_BENCH_SKIPPED; /* a tap during a gap: the step skipped */
    }
    if (s_bgNow && s_bs.stop == RD_BENCH_DONE) {
        s_bs.stop = RD_BENCH_LEFT;
    }
    while (s_bs.pass < 2 && (s_bs.stop == RD_BENCH_DONE || s_bs.stop == RD_BENCH_CAPPED)) {
        const int *ix = s_bs.pass == 0 ? s_bs.timedIx : s_bs.picIx;
        const int nIx = s_bs.pass == 0 ? s_bs.nt : s_bs.np;
        if (s_bs.k >= nIx) {
            s_bs.pass++;
            s_bs.k = 0;
            continue;
        }
        const int at = ix[s_bs.k++];
        const int again = s_bs.againAt == at; /* this frame's second round */
        RdBenchKept one = s_kept[at];
        const long avail = avail_kb();
        if (!ico_d179_frame_fits(one.len, (int)s_bs.outW, (int)s_bs.outH, avail)) {
            s_bs.memLeft++;
            if (again) {
                s_mergeNext = 0;
                s_bs.againAt = -1;
            }
            fprintf(stderr,
                    "window: diag179: step %s: %s left out: %zu bytes and two pictures' "
                    "readbacks are more than a quarter of the free memory (%ld MB)\n",
                    st->id, s_p.frame[s_keptFrame[at]].file, one.len, avail >> 10);
            continue;
        }
        if (read_kept(&one, at) != 0) {
            if (again) {
                s_mergeNext = 0;
                s_bs.againAt = -1;
            }
            continue;
        }
        s_bs.d.picOnly = s_bs.pass;
        s_picOnly = s_bs.pass;
        RdBenchRunOut o1;
        int ran1 = 0;
        s_runKept = &one;
        s_runN = 1;
        s_bs.d.capMs = s_bs.budget * 2.0 + 30000.0;
        const double b0 = now_ms();
        WindowBenchDiag dd = s_bs.d;
        if (again) {
            dd.picRounds = 0; /* the second round times alone: its pictures were checked */
        }
        const int st1 = window_bench_diag_run(&one, 1, &dd, &o1, &ran1);
        s_bs.lastBusy = now_ms() - b0;
        s_bs.busyMs += s_bs.lastBusy;
        free((void *)one.bytes);
        s_runKept = s_kept;
        s_runN = s_nKept;
        s_bs.out.picCompared += o1.picCompared;
        s_bs.out.picDiffering += o1.picDiffering;
        s_bs.out.variants = s_bs.out.variants > o1.variants ? s_bs.out.variants : o1.variants;
        s_bs.ran += again ? 0 : ran1;
        s_bs.stop = st1 == RD_BENCH_DONE ? s_bs.stop : st1;
        /* a second round only where the first is not decisive (an effect
           not beyond twice its spread), on a timed frame of a switch */
        if (!again && s_bs.pass == 0 && st1 == RD_BENCH_DONE && st->sw != ICO_D179_SW_NONE &&
            s_nPend > 0 && !ico_d179_res_decisive(&s_pend[s_nPend - 1])) {
            s_bs.againAt = at;
            s_bs.k--; /* the same frame at the next pump, after its gap */
            s_mergeNext = 1;
        } else if (again) {
            s_bs.againAt = -1;
            s_mergeNext = 0;
        }
        if (s_bs.stop == RD_BENCH_DONE || s_bs.stop == RD_BENCH_CAPPED) {
            /* the idle gap after it: the director's hold (the game presents,
               input and the app's lifecycle are served, the watchdog fed) */
            ico_d179_dir_rested(&s_dr, s_bs.lastBusy);
            return 1;
        }
        break; /* lost, left, skipped: its outcome now (a loss's restart) */
    }
    bench_finish();
    return 0;
}

static void bench_finish(void)
{
    const int step = s_bs.step;
    const IcoD179Step *st = &ico_d179_steps(NULL)[step];
    const int cmp = s_bs.cmp, dry = s_bs.dry, armedRun = s_bs.armedRun, crumbs = s_bs.crumbs;
    const IcoD179CmpFilter f = s_bs.f;
    const RdBenchRunOut out = s_bs.out;
    const int ran = s_bs.ran, stop = s_bs.stop, memLeft = s_bs.memLeft;
    const double whyLeft = s_bs.whyLeft;
    char note[ICO_D179_NOTE * 3];
    (void)dry;
    s_bs.active = 0;
    ico_d179_dir_bench_over(&s_dr);
    s_picOnly = 0;
    if (memLeft > 0) {
        s_p.memShort += memLeft;
    }
    s_runKept = s_kept;
    s_runN = s_nKept;
    const double whyMs = rd_bench_d179_why_spent();
    rd_bench_d179_why_cap(0.0);
    s_p.whyMs += whyMs;
    RdBenchD179Watch watched;
    rd_bench_d179_watched(&watched);
    if (!cmp && st->sw >= ICO_D179_SW_AB_ZERO && st->sw <= ICO_D179_SW_AB_ONEPASS) {
        /* the subject's own counts after the step (its draws through it,
           its refusals): what "changed something" rests on */
        char sub[640];
        (void)rd_bench_d179_subject_text(st->sw, sub, sizeof(sub));
        fprintf(stderr, "window: diag179: step %s: its run line after the step: %s\n", st->id, sub);
    }
    const double ms = s_bs.busyMs; /* the measuring's: the frames' runs, no gap */
    if (crumbs > 0) {
        (void)rhi_vk_crumb_arm(0);
    }
    s_inBench = 0;
    rd_bench_run_summary_set(NULL, NULL);
    s_curStep = -1;
    int state = ICO_D179_DONE;
    switch (stop) {
    case RD_BENCH_LOST: {
        char cw[ICO_D179_NOTE * 2];
        state = ICO_D179_LOST;
        if (crumbs > 0) {
            crumb_words(cw, sizeof(cw));
        } else {
            snprintf(cw, sizeof(cw), "no breadcrumb (%s)",
                     armedRun    ? "not offered on this device"
                     : st->risky ? "the run without them: the true timing"
                                 : "a step not thought risky");
        }
        snprintf(note, sizeof(note), "lost the device on picture %d of %d; %s", ran + 1, s_nKept,
                 cw);
        break;
    }
    case RD_BENCH_LEFT:
        state = ICO_D179_PAUSED;
        snprintf(note, sizeof(note), "the app left the screen: run again");
        break;
    case RD_BENCH_SKIPPED:
        state = ICO_D179_SKIPPED;
        snprintf(note, sizeof(note), "skipped by a tap");
        s_skipAskMs = now_ms();
        break;
    case RD_BENCH_FAILED:
        state = ICO_D179_NA;
        snprintf(note, sizeof(note), "nothing to run on the kept pictures");
        break;
    case RD_BENCH_D179_WARM:
        state = ICO_D179_NA;
        snprintf(note, sizeof(note),
                 "not finished: the phone stayed warm (Android's thermal status) after %d "
                 "pictures; no numbers kept",
                 ran);
        break;
    default:
        snprintf(note, sizeof(note), "%d pictures, %d of %d compared pictures differ%s", ran,
                 out.picDiffering, out.picCompared,
                 stop == RD_BENCH_CAPPED ? " (cut by its time)" : "");
        break;
    }
    if (state == ICO_D179_DONE && st->sw != ICO_D179_SW_NONE && !cmp && s_applies == 0) {
        /* a dry run on another phone (or pictures without the switch's
           work): said, not refused */
        state = ICO_D179_NA;
        snprintf(note, sizeof(note),
                 "not applicable: the switch changes nothing on this "
                 "device or on these pictures (%d timed)",
                 ran);
    }
    if (cmp) {
        /* the draws it compacted (the halves' widths) and their meshes */
        char names[8][24], list[200];
        int nn = 0;
        size_t at = 0;
        /* the run with the breadcrumbs keeps the first run's (the halves) */
        ico_d179_cmp_keep_takes(&s_p, step, rd_bench_cmp_most(names, 8, &nn));
        list[0] = '\0';
        for (int i = 0; i < nn && at < sizeof(list); i++) {
            at += (size_t)snprintf(list + at, sizeof(list) - at, "%s%s", i ? ", " : "", names[i]);
        }
        const size_t len = strlen(note);
        snprintf(note + len, sizeof(note) - len,
                 "; %s, ordinals %u to %u: at most %u draws a "
                 "picture compacted (%s)",
                 ico_d179_cmp_words(f.kind), (unsigned)f.lo,
                 f.hi == UINT32_MAX ? 0xFFFFFFFFu : (unsigned)f.hi, (unsigned)s_p.takes[step],
                 nn ? list : "no mesh named");
        if (state == ICO_D179_DONE && rd_bench_cmp_state() == 1) {
            /* its health check turned it off: a picture whose stamps came
               back unwritten, the GPU stopped inside the work without the
               device being lost (a loss's sign for the halving) */
            state = ICO_D179_LOST;
            const size_t l2 = strlen(note);
            snprintf(note + l2, sizeof(note) - l2,
                     "; a picture's stamps came back unwritten and the compaction turned itself "
                     "off (the device was not lost)");
        }
        rd_bench_cmp_filter(NULL);
    }
    /* a switch that applies but never took effect measures nothing: said so,
       no numbers kept (rd_bench_run.h rd_bench_d179_took) */
    if (state == ICO_D179_DONE && st->sw != ICO_D179_SW_NONE) {
        const int none = cmp && f.kind == ICO_D179_CMP_NONE;
        const int took = none ? watched.inForce > 0
                              : rd_bench_d179_took(cmp ? ICO_D179_SW_COMPACT : st->sw, &watched,
                                                   cmp ? s_p.takes[step] : 0u);
        if (none && !took) {
            state = ICO_D179_NA;
            snprintf(note, sizeof(note),
                     "the switch did not take effect: the compaction's gate in force at 0 of %d "
                     "replays",
                     watched.polls);
        } else if (none) {
            /* its lists made, none drawn from them: the takes are 0 by design */
        } else if (cmp && s_p.takes[step] == 0u) {
            state = ICO_D179_NA;
            snprintf(note, sizeof(note),
                     "not applicable: no draw of the kind (%s) in these "
                     "pictures",
                     ico_d179_cmp_words(f.kind));
        } else if ((cmp || s_applies > 0) && took == 0) {
            state = ICO_D179_NA;
            snprintf(note, sizeof(note),
                     "the switch did not take effect: in force at %d of %d replays, the forced "
                     "subject changed something in %u (no numbers kept)",
                     watched.inForce, watched.polls, (unsigned)watched.used);
        }
    }
    if (!armedRun && (state == ICO_D179_DONE || state == ICO_D179_LOST)) {
        /* the numbers of a run without the breadcrumbs alone (theirs carry
           two waits and two fills a pass) */
        for (int i = 0; i < s_nPend; i++) {
            ico_d179_result(&s_p, &s_pend[i]);
        }
    }
    if (s_subjFrames[0] && state != ICO_D179_LOST) {
        /* each frame's passes through the twins, or why none: "the twins
           take no draw in the boat" is an answer itself */
        const size_t l = strlen(note);
        snprintf(note + l, sizeof(note) - l, "%s", s_subjFrames);
    }
    if (memLeft > 0) {
        const size_t l = strlen(note);
        snprintf(note + l, sizeof(note) - l,
                 "; %d kept picture%s left out: the phone's free memory was short", memLeft,
                 memLeft == 1 ? "" : "s");
    }
    if (whyMs > 0.0) {
        const size_t l = strlen(note);
        snprintf(note + l, sizeof(note) - l,
                 "; the why's steps took %.0f s of their %.0f s reserve%s", whyMs / 1000.0,
                 whyLeft / 1000.0,
                 whyMs + 1000.0 >= whyLeft ? " (the reserve spent: the why cut short)" : "");
    }
#if ICO_DIAG179_DRYLOSS
    if (dry) {
        fprintf(stderr, "window: diag179: dry run: %s: the bench ended %s: %s\n", st->id,
                ico_d179_state_word(state), note);
    }
#endif
    const int kept = ico_d179_end(&s_p, step, state, note, ms, 1);
    fprintf(stderr, "window: diag179: step %s: %s: %s (%.1f s)\n", st->id,
            ico_d179_state_word(kept), s_p.note[step], ms / 1000.0);
    save();
    if (s_benchTaps >= 2 && state != ICO_D179_LOST) {
        /* two taps during the step: the first stopped it, the second ends
           the test, as two taps do between steps */
        ico_d179_skip_rest(&s_p, "not run: the player ended the test");
        s_p.skipped = 1;
        save();
        s_phase = PH_END;
        s_phaseMs = now_ms();
        fprintf(stderr, "window: diag179: ended by the player (two taps during a step)\n");
    }
    s_benchTaps = 0;
    if (state == ICO_D179_LOST) {
        s_deviceGone = stop == RD_BENCH_LOST; /* no step is picked on a lost device */
        /* the process survived the loss: the answer is on the disc, the
           app starts again by itself (the window's loss box otherwise) */
        if (self_restart("a step lost the device", s_deviceGone) == 1) {
            /* asked, the device still here: the screen says so while the
               restart comes, no step more in this process */
            snprintf(s_reopenWords, sizeof(s_reopenWords),
                     "That step stopped the graphics work. That is an answer: it was written "
                     "down.");
            s_phase = PH_REOPEN;
            s_phaseMs = now_ms();
            s_restartTried = 1;
        }
    }
}

static void live_restore(void);

/* the end of this start's steps: the next part (a reopen) or the end */
static void group_end(void)
{
    live_restore();
    const int done = ico_d179_group_now(&s_p) < 0;
    const int was = s_group;
    const int next = ico_d179_part_end(&s_p, s_reopenWords, sizeof(s_reopenWords));
    if (was == ICO_D179_G1 && next >= 0) {
        /* the proven base's answers zipped now, before the pre-pass part:
           the between-parts screen's Share button hands them over (no tap
           asked) */
        share_zip();
    }
    s_phase = next < 0                          ? PH_END
              : !ico_d179_gate_open(&s_p, next) ? PH_GATE /* share stage 1's results first */
                                                : PH_REOPEN;
    s_phaseMs = now_ms();
    ico_d179_mark_ended(&s_p);
    save();
    if (done) {
        return;
    }
    fprintf(stderr, "window: diag179: %s\n", s_reopenWords);
}

/* ------------------------------------------------------ the live phase */

static IcoVideoOptions s_vidOrig;
static int s_vidSaved;

static void live_apply(int kind, char *extra, size_t cap)
{
    IcoVideoOptions o;
    if (!s_vidSaved) {
        ico_video_get(&s_vidOrig);
        s_vidSaved = 1;
    }
    o = s_vidOrig;
    extra[0] = '\0';
    const int uncapped = kind == ICO_D179_LIVE_FREE_ONE || kind == ICO_D179_LIVE_FREE_TWO;
    const int one = kind != ICO_D179_LIVE_ORIG_TWO && kind != ICO_D179_LIVE_FREE_TWO;
    o.framerate = uncapped ? ICO_FRAMERATE_UNCAPPED : ICO_FRAMERATE_ORIGINAL;
    if (kind == ICO_D179_LIVE_RES) {
        const int at1x = s_vidOrig.resScale == 1 && s_vidOrig.resW == 0;
        o.resW = o.resH = 0;
        o.resScale = at1x ? 0 : 1; /* the window's size, or 1x */
        snprintf(extra, cap, "%s",
                 at1x ? "the scene at the window's size, the player's 1x"
                      : "the scene at 1x, not the player's size");
    }
    ico_video_set(&o); /* in memory: applied at the next pump, never written */
    const int got = rd_bench_live_one(one);
    if (one && got == 0) {
        const size_t n = strlen(extra);
        snprintf(extra + n, cap - n, "%sone at a time not offered here", n ? "; " : "");
    }
}

static void live_restore(void)
{
    if (s_vidSaved) {
        ico_video_set(&s_vidOrig);
        s_vidSaved = 0;
    }
    (void)rd_bench_live_one(-1);
}

/* ------------------------------------------------------- the director */

/* the layouts the presses are decided from, as the game has them now */
static void layouts_now(void)
{
    s_lay.layoutNewGame = ui_new_game_screen_layout();
    s_lay.layoutQuit = ui_quit_screen_layout();
    s_lay.settingsOpen = ui_settings_covers_title();
    /* the menu's cursor and whether a press is taken now, read from the
       game's own state (as the pointer's layer reads it, ui_mouse.c): the
       layout's fade over and its procs' item select on */
    s_lay.inputReady = ui_mouse_d179_menu(&s_lay.menuItem);
}

static void say_step(const IcoD179Act *a)
{
    char b1[200], b2[200];
    int place = 0, total = 0;
    const double t = now_ms();
    const char *tap = s_skipAskMs > t - D179_SKIP_ASK_MS ? "Tap again to end the test here."
                                                         : "Tap twice to end the test here.";
    const int step = a->step >= 0 ? a->step : s_dr.step;
    if (step >= 0) {
        ico_d179_place(&s_p, step, &place, &total);
    }
    switch (a->screen) {
    case ICO_D179_SCR_KEEP:
        snprintf(b1, sizeof(b1), "Step %d of %d: playing the opening by itself", place, total);
        snprintf(b2, sizeof(b2), "%d of %d pictures kept. No input needed.", s_p.nFrames,
                 ICO_D179_PICK_STAGES);
        say(b1, b2, tap);
        break;
    case ICO_D179_SCR_PLAY:
        snprintf(b1, sizeof(b1), "Step %d of %d: playing the opening again to the first room",
                 place, total);
        say(b1, "No input needed.", tap);
        break;
    case ICO_D179_SCR_REST:
        snprintf(b1, sizeof(b1), "Step %d of %d: waiting for the game to hold still", place, total);
        snprintf(b2, sizeof(b2), "%s (at most %.0f s more)", ico_d179_group_words(s_group),
                 a->leftMs > 0.0 ? a->leftMs / 1000.0 : 0.0);
        say(b1, b2, tap);
        break;
    case ICO_D179_SCR_LOST:
        say("The graphics stopped. That is an answer: it was written down.",
            "Close the app and open it again: the test goes on.",
            "(If a message box shows, close it first.)");
        break;
    case ICO_D179_SCR_COOL:
        snprintf(b1, sizeof(b1), "Step %d of %d: a pause to let the phone %s", place, total,
                 s_dr.cooling ? "cool down" : "rest between steps");
        snprintf(b2, sizeof(b2), "%.0f s at most. No input needed.",
                 a->leftMs > 0.0 ? a->leftMs / 1000.0 : 0.0);
        say(b1, b2, tap);
        break;
    case ICO_D179_SCR_LIVE:
        snprintf(b1, sizeof(b1), "Step %d of %d: %s", place, total,
                 step >= 0 ? ico_d179_steps(NULL)[step].words : "");
        snprintf(b2, sizeof(b2), "%.0f s left of this one. No input needed.",
                 a->leftMs > 0.0 ? a->leftMs / 1000.0 : 0.0);
        say(b1, b2, tap);
        break;
    default:
        break;
    }
}

static void live_end(int step, int state, const char *why)
{
    const IcoD179Step *st = &ico_d179_steps(NULL)[step];
    if (state == ICO_D179_PAUSED) {
        (void)ico_d179_end(&s_p, step, ICO_D179_PAUSED, why, 0.0, 0);
        live_restore();
    } else {
        IcoD179LiveRes r;
        char line[ICO_D179_NOTE];
        memset(&r, 0, sizeof(r));
        r.step = (uint8_t)step;
        ico_d179_live_finish(&s_live, &r);
        snprintf(r.extra, sizeof(r.extra), "%s", s_liveExtra);
        ico_d179_live_keep(&s_p, &r);
        (void)ico_d179_live_text(&r, line, sizeof(line));
        {
            /* the ahead order as it stood (the two-at-a-time form's proof) */
            char ahead[200];
            uint64_t sub = 0;
            rd_bench_live_ahead_words(ahead, sizeof(ahead));
            const int verdict = rd_bench_live_ahead_verdict(&sub);
            const size_t l = strlen(line);
            const int two = st->sw == ICO_D179_LIVE_ORIG_TWO || st->sw == ICO_D179_LIVE_FREE_TWO;
            snprintf(line + l, sizeof(line) - l, "; %s; %llu pictures submitted ahead%s", ahead,
                     (unsigned long long)(sub - s_liveAhead0),
                     two && verdict == 0 ? " (its verdict did not come in the configuration's "
                                           "time: the ahead form not measured)"
                     : two && sub == s_liveAhead0 && verdict == 1
                         ? " (its verdict kept it off on this phone)"
                         : "");
        }
        (void)ico_d179_end(&s_p, step, ICO_D179_DONE, line,
                           ICO_D179_LIVE_MS + ICO_D179_LIVE_SETTLE_MS, 1);
        fprintf(stderr, "window: diag179: live: %s: %s ends: %s\n", st->id,
                ico_d179_live_words(st->sw), line);
        /* the next configuration (if any) applies its own; the last restores */
        const int next = ico_d179_next(&s_p, s_group);
        if (next < 0 || ico_d179_steps(NULL)[next].kind != ICO_D179_K_LIVE) {
            live_restore();
        }
    }
    s_liveStep = -1;
    s_liveMeasuring = 0;
    save();
}

/* the director's one pump: what the game shows in, what to do out
   (diag179_plan.h ico_d179_dir_tick), done here and nothing else decided */
static void director_pump(void)
{
    layouts_now();
    const IcoRegionInfo *r = ico_region_cur();
    static const int pal[ICO_D179_PICK_STAGES] = {1, 41, 42, 43, 45, 40, 3};
    IcoD179Obs o;
    memset(&o, 0, sizeof(o));
    o.nowMs = now_ms();
    o.stage = stage_no;
    o.layout = current_layout_id;
    o.lay = &s_lay;
    for (int i = 0; i < ICO_D179_PICK_STAGES; i++) {
        o.opening[i] = i == 0 ? r->stage_title : ico_region_stage(pal[i]);
    }
    o.ready = s_ready;
    o.roomPics = s_roomPics;
    o.nFrames = s_p.nFrames;
    o.scenesKept = ico_d179_scenes_kept(&s_p);
    o.background = s_bgNow;
    o.cmpOff = rd_bench_cmp_state() == 1;
    o.deviceGone = s_deviceGone || rhi_device_lost();
    o.thermal = thermal_now();
    {
        /* the load rule's: the player's settings, the safe base's time a
           picture in the first room (or the slowest kept), the game's own
           rate's time a picture */
        IcoVideoOptions v;
        if (s_vidSaved) {
            v = s_vidOrig; /* the player's own, before the live phase's */
        } else {
            ico_video_get(&v);
        }
        o.load.playerAt1x = v.resScale == 1 && v.resW == 0;
        o.load.playerUncapped = v.framerate == ICO_FRAMERATE_UNCAPPED;
        double base = 0.0;
        for (int i = 0; i < s_p.nFrames; i++) {
            const double b =
                s_p.frame[i]
                    .baseMs[s_p.frame[i].baseMs[ICO_D179_G2L] > 0.0f ? ICO_D179_G2L : ICO_D179_G1];
            base = s_p.frame[i].kind == ICO_BENCH_ROOM3 && b > 0.0 ? b : base > b ? base : b;
            if (s_p.frame[i].kind == ICO_BENCH_ROOM3 && b > 0.0) {
                break;
            }
        }
        o.load.baseMs = base;
        /* the game's own rate's time a picture: 30 a second, 25 on a disc
           that offers 50 Hz (the longer: the rule's stricter reading) */
        o.load.origMs = r->has_50hz_row ? 1000.0 / 25.0 : 1000.0 / 30.0;
    }
    /* a two-at-a-time configuration held longer while its ahead order has
       no verdict (the director bounds it) */
    if (s_liveStep >= 0) {
        const int k = ico_d179_steps(NULL)[s_liveStep].sw;
        o.liveWantMore = (k == ICO_D179_LIVE_ORIG_TWO || k == ICO_D179_LIVE_FREE_TWO) &&
                         rd_bench_live_ahead_verdict(NULL) == 0;
    }
    if (s_dr.mode == 1 && !s_dr.play) {
        pump_keep(); /* the keeping journey's frames */
        if (stage_no != s_journeyStage) {
            /* in flight: the stage (a loss in the journey names it) */
            char what[ICO_D179_NOTE];
            s_journeyStage = stage_no;
            snprintf(what, sizeof(what),
                     "the opening, played by itself, at stage %d with %d pictures kept", stage_no,
                     s_p.nFrames);
            ico_d179_inflight(&s_p, what);
            save();
        }
    }
    IcoD179Act a;
    const int kind = ico_d179_dir_tick(&s_dr, &s_p, &o, &a);
    switch (kind) {
    case ICO_D179_DO_PRESS:
        pad_press(a.word);
        fprintf(stderr, "window: diag179: pressed %04x: %s (stage %d, layout %d)\n",
                (unsigned)a.word, a.why, stage_no, current_layout_id);
        break;
    case ICO_D179_DO_JOURNEY_BEGIN:
        s_journeyStep = a.step;
        s_journeyPlay = s_dr.play;
        s_roomPics = 0;
        s_journeyStage = INT_MIN;
        s_phase = PH_JOURNEY;
        fprintf(stderr, "window: diag179: the journey begins (%s)\n",
                s_dr.play ? "the opening played again to the first room"
                          : "the opening played by itself, its pictures kept");
        break;
    case ICO_D179_DO_JOURNEY_END:
        fprintf(stderr, "window: diag179: the journey ends: %s\n", a.why);
        s_journeyStep = -1;
        s_phase = PH_STEPS;
        break;
    case ICO_D179_DO_START_END:
        if (a.why[0]) {
            fprintf(stderr, "window: diag179: %s\n", a.why);
        }
        start_step_end();
        break;
    case ICO_D179_DO_BENCH:
        run_bench_step(a.step);
        break;
    case ICO_D179_DO_BENCH_FRAME:
        if (s_bs.active) {
            if (a.word == 1) {
                s_bs.stop = RD_BENCH_D179_WARM; /* the phone stayed warm: no frame more */
                fprintf(stderr, "window: diag179: %s\n", a.why);
            }
            (void)bench_frame();
        } else {
            ico_d179_dir_bench_over(&s_dr);
        }
        break;
    case ICO_D179_DO_LIVE_BEGIN: {
        const IcoD179Step *st = &ico_d179_steps(NULL)[a.step];
        s_liveStep = a.step;
        s_liveMeasuring = 0;
        live_apply(st->sw, s_liveExtra, sizeof(s_liveExtra));
        (void)rd_bench_live_ahead_verdict(&s_liveAhead0);
        char ahead[200];
        rd_bench_live_ahead_words(ahead, sizeof(ahead));
        fprintf(stderr, "window: diag179: live: %s: %s begins%s%s; %s\n", st->id,
                ico_d179_live_words(st->sw), s_liveExtra[0] ? ", " : "", s_liveExtra, ahead);
        ico_host_log_flush();
        break;
    }
    case ICO_D179_DO_LIVE_MEASURE:
        ico_d179_live_reset(&s_live);
        s_liveMeasuring = 1;
        break;
    case ICO_D179_DO_LIVE_END:
        live_end(a.step, a.liveState, a.why);
        break;
    case ICO_D179_DO_CLOSED:
        fprintf(stderr, "window: diag179: %s\n", a.why);
        break;
    case ICO_D179_DO_PART_END:
        if (a.why[0]) {
            fprintf(stderr, "window: diag179: %s\n", a.why);
        }
        free_kept();
        group_end();
        return;
    default:
        break;
    }
    if (a.changed || kind == ICO_D179_DO_JOURNEY_BEGIN || kind == ICO_D179_DO_JOURNEY_END ||
        kind == ICO_D179_DO_LIVE_BEGIN || kind == ICO_D179_DO_CLOSED) {
        save();
    }
    say_step(&a);
}

/* ------------------------------------------------------- the end */

/* the share zip's files, in order, while they fit its bound (an issue's
   attachment is at most 25 MB): the answers, the progress, every start's
   log (deflated; never left out), every start's exit record and system log
   before it, then the newest loss and report captures, the bench's table,
   the differences' pictures, and last the kept pictures that differed (the
   first left out when the bound is short) */
#define D179_SHARE_BYTES (24ull << 20)
#define D179_SHARE_MAX 24
#define D179_SHARE_TEXT 64

typedef struct ShareList {
    char path[D179_SHARE_MAX][ICO_PATH_MAX];
    int n;
    char text[D179_SHARE_TEXT][ICO_PATH_MAX]; /* the starts' logs and records */
    char textName[D179_SHARE_TEXT][64];
    int nText;
    char csv[ICO_PATH_MAX], loss[ICO_PATH_MAX], report[ICO_PATH_MAX];
    long long csvTime, lossTime, reportTime;
} ShareList;

static int ends_with(const char *name, const char *tail)
{
    const size_t n = strlen(name), t = strlen(tail);
    return n >= t && strcmp(name + n - t, tail) == 0;
}

static void newest(const char *path, long long mt, char *keep, long long *keepTime)
{
    if (mt >= *keepTime) {
        *keepTime = mt;
        snprintf(keep, ICO_PATH_MAX, "%s", path);
    }
}

static int share_visit(const char *path, const char *name, void *user)
{
    ShareList *l = user;
    long long mt = 0;
    if (ico_path_kind(path, NULL, &mt) != 0) {
        return 0;
    }
    if (strncmp(name, "start-", 6) == 0 && (ends_with(name, ".log") || ends_with(name, ".txt")) &&
        l->nText < D179_SHARE_TEXT) {
        snprintf(l->text[l->nText], ICO_PATH_MAX, "%s", path);
        snprintf(l->textName[l->nText], sizeof(l->textName[0]), "%.63s", name);
        l->nText++;
    } else if (strncmp(name, "bench-pictures-", 15) == 0 && ends_with(name, ".zip") &&
               l->n < D179_SHARE_MAX) {
        snprintf(l->path[l->n++], ICO_PATH_MAX, "%s", path);
    } else if (strncmp(name, "bench-", 6) == 0 && ends_with(name, ".csv")) {
        newest(path, mt, l->csv, &l->csvTime);
    } else if (strncmp(name, "loss-", 5) == 0 && ends_with(name, ".zip")) {
        newest(path, mt, l->loss, &l->lossTime);
    } else if (strncmp(name, "report-", 7) == 0 && ends_with(name, ".zip")) {
        newest(path, mt, l->report, &l->reportTime);
    }
    return 0;
}

/* a file's bytes (NULL when it cannot be read), its size in *n */
/* The share zip, written to the disc as it goes (miniz's file writer: no
   file is held whole in memory, each read in pieces as it is deflated or
   stored): the answers and the progress first, every start's log and
   records, this start's log, then while they fit the newest loss and
   report captures, the bench's table, the differences' pictures, and last
   the kept pictures that differed */
static int zip_add(mz_zip_archive *z, const char *path, const char *name, int store)
{
    return mz_zip_writer_add_file(z, name, path, NULL, 0,
                                  store ? MZ_NO_COMPRESSION : MZ_DEFAULT_LEVEL) != 0;
}

static void share_zip(void)
{
    char logs[ICO_PATH_MAX], path[ICO_PATH_MAX], tmp[ICO_PATH_MAX + 8], name[64], stamp[32];
    s_shareTried = 1;
    const time_t now = time(NULL);
    const struct tm *tm = localtime(&now);
    if (tm == NULL || strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", tm) == 0) {
        snprintf(stamp, sizeof(stamp), "unknown");
    }
    snprintf(name, sizeof(name), "diag179-%s.zip", stamp);
    if (ico_host_logs_dir(logs, sizeof(logs)) != 0 ||
        ico_path_join(path, sizeof(path), logs, name) != 0) {
        return;
    }
    snprintf(tmp, sizeof(tmp), "%s.part", path);
    char *buf = malloc(D179_PROGRESS_CAP), *res = malloc(D179_PROGRESS_CAP);
    if (!buf || !res) {
        free(buf);
        free(res);
        return;
    }
    /* the answers (the file of its own is kept current by save()), and the
       log's lines */
    const size_t rn = ico_d179_summary(&s_p, res, D179_PROGRESS_CAP);
    {
        const char *l = res;
        while (*l) {
            const size_t len = strcspn(l, "\n");
            fprintf(stderr, "window: diag179: result: %.*s\n", (int)len, l);
            l += len;
            l += *l == '\n';
        }
    }
    const size_t n = ico_d179_write(&s_p, buf, D179_PROGRESS_CAP);
    static ShareList s_l;
    memset(&s_l, 0, sizeof(s_l));
    (void)ico_dir_walk(logs, 0, share_visit, &s_l);
    ico_host_log_flush();
    mz_zip_archive z;
    memset(&z, 0, sizeof(z));
    int ok = mz_zip_writer_init_file(&z, tmp, 0) != 0;
    ok = ok && mz_zip_writer_add_mem(&z, "diag179-results.txt", res,
                                     rn < D179_PROGRESS_CAP ? rn : D179_PROGRESS_CAP - 1,
                                     MZ_DEFAULT_LEVEL) != 0;
    ok = ok && mz_zip_writer_add_mem(&z, "diag179-progress.txt", buf,
                                     n < D179_PROGRESS_CAP ? n : D179_PROGRESS_CAP - 1,
                                     MZ_DEFAULT_LEVEL) != 0;
    free(buf);
    free(res);
    {
        /* the scene ledger and the last minutes' pictures, as the bug
           report's zip holds them beside the log */
        enum { LEDGER_BYTES = 64 * 1024 };

        char *t = malloc(LEDGER_BYTES);
        const size_t ln = t ? ico_dump_zip_ledger_text(t, LEDGER_BYTES) : 0;
        if (ok && ln > 0) {
            ok = mz_zip_writer_add_mem(&z, "scene-ledger.txt", t,
                                       ln < LEDGER_BYTES ? ln : LEDGER_BYTES - 1,
                                       MZ_DEFAULT_LEVEL) != 0;
        }
        free(t);
        size_t want = 0;
        (void)ico_dump_zip_pictures_text(NULL, 0, &want);
        t = want > 1 ? malloc(want) : NULL;
        const size_t pn = t ? ico_dump_zip_pictures_text(t, want, &want) : 0;
        if (ok && pn > 0) {
            ok = mz_zip_writer_add_mem(&z, "pictures.txt", t, pn < want ? pn : want - 1,
                                       MZ_DEFAULT_LEVEL) != 0;
        }
        free(t);
    }
    int texts = 0, more = 0, left = 0;
    for (int i = 0; ok && i < s_l.nText; i++) {
        texts += zip_add(&z, s_l.text[i], s_l.textName[i], 0); /* never left out */
    }
    {
        char logPath[ICO_PATH_MAX];
        if (ok && ico_path_join(logPath, sizeof(logPath), logs, "ico-pc.log") == 0 &&
            ico_path_kind(logPath, NULL, NULL) == 0) {
            texts += zip_add(&z, logPath, "ico-pc.log", 0);
        }
    }
    /* the rest while it fits, the archive's own size counted */
    unsigned long long size = 0;
    const char *order[3] = {s_l.loss, s_l.report, s_l.csv};
    for (int i = 0; ok && i < 3; i++) {
        if (order[i][0] && ico_path_kind(order[i], &size, NULL) == 0 &&
            z.m_archive_size + size < D179_SHARE_BYTES) {
            more += zip_add(&z, order[i],
                            strrchr(order[i], '/') ? strrchr(order[i], '/') + 1 : order[i], 1);
        }
    }
    for (int i = 0; ok && i < s_l.n; i++) {
        if (ico_path_kind(s_l.path[i], &size, NULL) == 0 &&
            z.m_archive_size + size < D179_SHARE_BYTES) {
            const char *b = strrchr(s_l.path[i], '/');
            more += zip_add(&z, s_l.path[i], b ? b + 1 : s_l.path[i], 1);
        }
    }
    for (int f = 0; ok && f < s_p.nFrames; f++) {
        char fp[ICO_PATH_MAX];
        int differs = 0;
        for (int k = 0; k < s_p.nRes; k++) {
            differs |= s_p.res[k].frame == f && s_p.res[k].differing > 0;
        }
        if (!differs || dir_path(fp, sizeof(fp), s_p.frame[f].file) != 0) {
            continue;
        }
        if (ico_path_kind(fp, &size, NULL) == 0 && z.m_archive_size + size < D179_SHARE_BYTES) {
            more += zip_add(&z, fp, s_p.frame[f].file, 1);
        } else {
            left++;
        }
    }
    const unsigned long long used = z.m_archive_size;
    ok = ok && mz_zip_writer_finalize_archive(&z) != 0;
    ok = mz_zip_writer_end(&z) != 0 && ok;
    if (!ok || ico_rename_replace(tmp, path) != 0) {
        (void)ico_remove(tmp);
        fprintf(stderr, "window: diag179: the share zip could not be made\n");
        return;
    }
    snprintf(s_shareZip, sizeof(s_shareZip), "%s", path);
    fprintf(stderr,
            "window: diag179: the results are in %s (%d logs and records of the starts, %d more "
            "files, about %llu KB; %d kept pictures with a difference left out for the 24 MB "
            "bound; they stay in logs/diag179)\n",
            name, texts, more, used >> 10, left);
}

/* the results as they are now zipped and the share menu opened (any
   screen that stands still); 0 the menu opened */
static int share_now(const char *title)
{
    char why[200];
    if (s_shareZip[0] != '\0') {
        (void)ico_remove(s_shareZip); /* one zip in the folder: the newest */
        s_shareZip[0] = '\0';
    }
    share_zip();
    if (s_shareZip[0] == '\0') {
        return -1;
    }
    const char *paths[1] = {s_shareZip};
    if (ico_android_share_files(title, paths, 1, why, sizeof(why)) != 0) {
        fprintf(stderr, "window: diag179: the share menu did not open: %s\n", why);
        return -1;
    }
    fprintf(stderr, "window: diag179: the share menu opened (%s)\n", title);
    return 0;
}

static void end_pump(void)
{
    if (s_p.startOpen) {
        ico_d179_mark_ended(&s_p); /* the end screen: the run's end reached */
        save();
    }
    if (s_shareZip[0] == '\0' && !s_shareAsked && !s_shareTried) {
        share_zip(); /* once: a zip that could not be made is said, not tried each pump */
        say("Finished. Tap Share and attach the file to the issue.",
            "Tap anywhere to share. The file is in the app's logs folder too.",
            s_shareZip[0] ? "Thank you." : "The file could not be made: send the log instead.");
    }
    if ((s_tapsSeen != s_taps || s_shareTapsSeen != s_shareTaps) && s_shareZip[0] != '\0') {
        const char *paths[1] = {s_shareZip};
        char why[200];
        s_tapsSeen = s_taps;
        s_shareTapsSeen = s_shareTaps;
        s_shareAsked = 1;
        if (ico_android_share_files("Share the test's results", paths, 1, why, sizeof(why)) != 0) {
            fprintf(stderr, "window: diag179: the share menu did not open: %s\n", why);
        }
    }
}

/* the app goes on after the stopped-unexpectedly screen or stage 1's end:
   in this process where the part has no start-up test of its own (its
   settings are the safe ones this start began with), else by starting
   again */
static void go_on(const char *why)
{
    const int st = s_group >= 0 ? ico_d179_group_start(s_group) : -1;
    if (s_group >= 0 && st < 0 && ico_d179_gate_open(&s_p, s_group)) {
        ico_d179_start_go(&s_p, &s_st);
        save();
        ico_d179_dir_init(&s_dr, s_group);
        s_phase = PH_STEPS;
        s_phaseMs = now_ms();
        fprintf(stderr, "window: diag179: going on in this start (%s)\n", why);
        return;
    }
    if (s_group >= 0 && !ico_d179_gate_open(&s_p, s_group)) {
        s_phase = PH_GATE;
        s_phaseMs = now_ms();
        return;
    }
    snprintf(s_reopenWords, sizeof(s_reopenWords), "Going on: %s.", why);
    ico_d179_mark_ended(&s_p);
    save();
    s_phase = PH_REOPEN;
    s_phaseMs = now_ms();
    s_restartTried = 0;
}

static void ask_pump(double t)
{
    const int step = s_p.stoppedStep;
    char a[260], c[200];
    snprintf(a, sizeof(a), "The last run stopped unexpectedly at: %s.",
             step >= 0 && step < s_p.nSteps ? ico_d179_steps(NULL)[step].words
                                            : "the start of a part");
    if (s_askTimedOut) {
        snprintf(c, sizeof(c), "Tap Share to send the log. The test waits here for you.");
    } else {
        snprintf(c, sizeof(c), "In %.0f s this becomes the share screen.",
                 (ICO_D179_STOPPED_MS - (t - s_phaseMs)) / 1000.0);
    }
    say(a, "Tap the top half once to go on, twice to stop the test.", c);
    if (s_shareTapsSeen != s_shareTaps) {
        s_shareTapsSeen = s_shareTaps;
        (void)share_now("Share the test's log");
    }
    if (s_tapsSeen != s_taps) {
        s_askTaps += s_taps - s_tapsSeen;
        s_tapsSeen = s_taps;
        if (s_firstTapMs < 0.0) {
            s_firstTapMs = t;
        }
    }
    const int choice = ico_d179_stopped_choice(
        s_askTaps, s_firstTapMs >= 0.0 ? t - s_firstTapMs : 0.0, t - s_phaseMs);
    if (choice == 3 && !s_askTimedOut) {
        /* the share screen: never on by itself into the step after it */
        s_askTimedOut = 1;
        fprintf(stderr, "window: diag179: no answer in %.0f s: the share screen\n",
                ICO_D179_STOPPED_MS / 1000.0);
        ico_d179_mark_ended(&s_p); /* this start ran nothing; the next asks again */
        save();
    } else if (choice == 1) {
        ico_d179_stopped_answer(&s_p, 1);
        save();
        fprintf(stderr, "window: diag179: the player chose to go on\n");
        go_on("the player chose to go on");
    } else if (choice == 2) {
        ico_d179_stopped_answer(&s_p, 2);
        save();
        fprintf(stderr, "window: diag179: the player stopped the test\n");
        s_phase = PH_END;
        s_phaseMs = t;
    }
}

static void gate_pump(double t)
{
    say("Part 1 is finished. Please tap Share now and attach the file.",
        "Then part 2 runs: the screen may go black or the app may close; it starts again by "
        "itself.",
        s_gateShared
            ? "Did the file go? If not, tap Share again. To begin part 2, tap the top half "
              "twice."
            : "To go on without sharing, tap the top half twice.");
    if (s_shareTapsSeen != s_shareTaps) {
        s_shareTapsSeen = s_shareTaps;
        if (share_now("Share part 1's results") == 0 && !s_gateShared) {
            s_gateShared = 1;
            ico_d179_gate_mark(&s_p, ICO_D179_GATE_SHARED);
            save();
            s_phaseMs = t;
        }
    }
    if (s_tapsSeen != s_taps) {
        s_askTaps += s_taps - s_tapsSeen;
        s_tapsSeen = s_taps;
        if (s_firstTapMs < 0.0) {
            s_firstTapMs = t;
        }
    }
    /* two taps on the top half begin part 2: after the share menu opened
       (the player says the file went: a cancelled menu is not taken for a
       share), or without sharing (said in the results) */
    if (s_askTaps >= 2) {
        if (!s_gateShared) {
            ico_d179_gate_mark(&s_p, ICO_D179_GATE_WITHOUT);
            save();
        }
        fprintf(stderr, "window: diag179: stage 2 begins (%s)\n",
                s_gateShared ? "the share menu opened, the player went on"
                             : "without stage 1's results shared");
        go_on("part 2 begins");
    } else if (s_askTaps == 1 && t - s_firstTapMs >= ICO_D179_TAP2_MS) {
        s_askTaps = 0; /* one tap alone answers nothing here */
        s_firstTapMs = -1.0;
    }
}

/* the first screen's check: a start whose screen shows nothing (a renderer
   that presents one colour, the box's words not in it) says so in a system
   message box (its own thread: the game thread is never held), writes it to
   the results and runs no step; the share of the log stays on the screen's
   taps */
/* the warning's answer (the box's thread): -1 none yet, 0 go on, 1 share */
static SDL_AtomicInt s_warnAnswer;
static double s_warnAt;
static int s_warnPrev;

static int SDLCALL blank_box(void *u)
{
    (void)u;
    static const SDL_MessageBoxButtonData buttons[2] = {
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 0, "Continue anyway"}, {0, 1, "Share the log"}};
    SDL_MessageBoxData d;
    SDL_zero(d);
    d.flags = SDL_MESSAGEBOX_WARNING;
    d.title = "ICO test build";
    d.message = "The screen seems to show nothing of what the test build draws. If you see only "
                "black, please share the log. The test goes on by itself in 30 seconds.";
    d.numbuttons = 2;
    d.buttons = buttons;
    int pressed = 0;
    if (!SDL_ShowMessageBox(&d, &pressed)) {
        pressed = 0;
    }
    SDL_SetAtomicInt(&s_warnAnswer, pressed == 1 ? 1 : 0);
    return 0;
}

static void blank_check(double t)
{
    /* the build's own marker (rd.h rd_d179_marker, in DISPLAY's corner)
       looked for in DISPLAY read back about once a second from the first
       screen on (rd_read_display: the read the bench's picture check makes
       on the phone); the game's own picture is never judged, a failed read
       is never a blank screen, and this check never ends a run */
    if (s_blankState == 2 || s_startShownMs <= 0.0 || s_bgNow || s_inBench ||
        t - s_blankAskedAt < ICO_D179_BLANK_EVERY_MS) {
        return;
    }
    if (s_blankState == 0) {
        rd_d179_marker(1); /* from the next present on */
        s_blankState = 1;
        s_blankAskedAt = t;
        return;
    }
    s_blankAskedAt = t;
    uint32_t w = 0, h = 0;
    uint8_t *px = NULL;
    int ok = rd_read_display_here(NULL, &w, &h) && w > 0 && h > 0 && w <= 8192 && h <= 8192;
    if (ok) {
        px = malloc((size_t)w * h * 4u);
        ok = px != NULL && rd_read_display_here(px, &w, &h);
    }
    const int v = ico_d179_blank_step(&s_blank, ok, px, w, h, t);
    free(px);
    if (v == ICO_D179_BLANK_PENDING) {
        return;
    }
    s_blankState = 2;
    rd_d179_marker(0);
    if (v == ICO_D179_BLANK_SEEN) {
        fprintf(stderr, "window: diag179: the first screen: the build's marker seen (%ux%u)\n",
                (unsigned)w, (unsigned)h);
        return;
    }
    if (v == ICO_D179_BLANK_UNCHECKED) {
        s_p.blankUnchecked++;
        save();
        fprintf(stderr,
                "window: diag179: could not check the first screen (%d reads failed, %d without "
                "the marker, in %.0f s): the run goes on\n",
                s_blank.failed, s_blank.read, (t - s_blank.firstMs) / 1000.0);
        return;
    }
    s_p.blankStarts++;
    save();
    fprintf(stderr,
            "window: diag179: the screen shows nothing of what the build draws (its marker in none "
            "of %d reads over %.0f s): a warning, the run goes on\n",
            s_blank.read, (t - s_blank.firstReadMs) / 1000.0);
    /* the warning: the steps wait for its answer, ICO_D179_WARN_MS at most */
    SDL_SetAtomicInt(&s_warnAnswer, -1);
    SDL_Thread *b = SDL_CreateThread(blank_box, "d179-blank-box", NULL);
    if (b != NULL) {
        SDL_DetachThread(b);
        s_warnPrev = s_phase;
        s_warnAt = t;
        s_phase = PH_WARN;
    }
}

/* the warning's wait: its answer, or on by itself after ICO_D179_WARN_MS */
static void warn_pump(double t)
{
    const int a = SDL_GetAtomicInt(&s_warnAnswer);
    if (a == 1) {
        (void)share_now("Share the test's log");
    }
    if (a >= 0 || t - s_warnAt >= ICO_D179_WARN_MS) {
        fprintf(stderr, "window: diag179: the warning: %s\n",
                a == 1   ? "the log shared, the run goes on"
                : a == 0 ? "the player went on"
                         : "no answer in 30 s, the run goes on");
        s_phase = s_warnPrev;
        s_phaseMs = t;
    }
}

/* ------------------------------------------------------- the pump */

void window_diag179_pump(void)
{
    const double t = now_ms();
    if (!s_started || s_phase == PH_NONE) {
        return;
    }
    if (s_phase != PH_FATAL) {
        blank_check(t);
    }
    if (s_restartAskedAt > 0.0 && t - s_restartAskedAt >= (double)D179_RESTART_WAIT_MS) {
        s_restartAskedAt = 0.0;
        fprintf(stderr, "window: diag179: the restart did not come: open the app again by hand\n");
        s_p.restartAsked = 0;
        save();
        snprintf(s_reopenWords, sizeof(s_reopenWords),
                 "The app could not start again by itself. Open it again from the home screen "
                 "to go on.");
    }
    /* the app leaving: the step in flight is marked so a start after the
       system ended the app in the background runs it again */
    if (s_bgNow && s_p.inflight >= 0 && !s_p.background) {
        s_p.background = 1;
        save();
    }
    /* the Share button on the screens that stand still */
    s_shareShown = s_phase == PH_INTRO || s_phase == PH_REOPEN || s_phase == PH_ASK ||
                   s_phase == PH_GATE || s_phase == PH_END;
    {
        /* the clocks of those screens stop while the app is away (the share
           menu in front) */
        static double s_lastPump = -1.0;
        if (s_bgNow && s_lastPump >= 0.0 && s_shareShown) {
            s_phaseMs += t - s_lastPump;
            if (s_firstTapMs >= 0.0) {
                s_firstTapMs += t - s_lastPump;
            }
        }
        s_lastPump = t;
    }
    if ((s_phase == PH_INTRO || s_phase == PH_REOPEN) && s_shareTapsSeen != s_shareTaps) {
        s_shareTapsSeen = s_shareTaps;
        (void)share_now("Share the test's results so far");
    }
    /* two taps: the test ends here */
    if (s_phase != PH_END && s_phase != PH_REOPEN && s_phase != PH_FATAL && s_phase != PH_ASK &&
        s_phase != PH_GATE && s_phase != PH_WARN && s_tapsSeen != s_taps) {
        s_tapsSeen = s_taps;
        if (t - s_skipAskMs < D179_SKIP_ASK_MS && s_phase != PH_INTRO) {
            ico_d179_skip_rest(&s_p, "not run: the player ended the test");
            s_p.skipped = 1;
            save();
            s_phase = PH_END;
            s_phaseMs = t;
            fprintf(stderr, "window: diag179: ended by the player\n");
            return;
        }
        s_skipAskMs = t;
        if (s_phase == PH_INTRO) {
            s_phase = PH_STEPS; /* the first screen read */
            s_skipAskMs = -1e9;
        }
    }
    switch (s_phase) {
    case PH_INTRO:
        if (t - s_phaseMs >= (s_p.starts <= 1 ? D179_INTRO_MS : D179_INTRO_LATER_MS)) {
            s_phase = PH_STEPS;
        }
        return;
    case PH_JOURNEY:
    case PH_STEPS:
        director_pump();
        return;
    case PH_REOPEN:
        say(s_reopenWords,
            ico_d179_may_restart(&s_p) ? "The app starts again by itself in a moment."
                                       : "Open it again by hand: it cannot start itself any more.",
            "If it only closes, open it again from the home screen.");
        if (!s_restartTried && t - s_phaseMs >= D179_RESTART_AFTER_MS) {
            s_restartTried = 1;
            (void)self_restart("the next part", 0);
        }
        if (t - s_phaseMs >= D179_REOPEN_MS) {
            SDL_Event e;
            SDL_zero(e);
            e.type = SDL_EVENT_QUIT;
            (void)SDL_PushEvent(&e);
            s_phase = PH_NONE;
        }
        return;
    case PH_END:
        end_pump();
        return;
    case PH_ASK:
        ask_pump(t);
        return;
    case PH_GATE:
        gate_pump(t);
        return;
    case PH_WARN:
        warn_pump(t);
        return;
    case PH_FATAL:
        if (s_tapsSeen != s_taps) {
            s_tapsSeen = s_taps;
            char logPath[ICO_PATH_MAX], why[200];
            const char *lp = ico_diag_log_path();
            snprintf(logPath, sizeof(logPath), "%s", lp ? lp : "");
            const char *paths[1] = {logPath};
            /* every answer on the disc first (the results zip), else the log */
            if (share_now("Share the test's results") == 0) {
                return;
            }
            if (logPath[0] == '\0' ||
                ico_android_share_files("Share the test's log", paths, 1, why, sizeof(why)) != 0) {
                fprintf(stderr, "window: diag179: the log could not be shared\n");
            }
        }
        return;
    default:
        return;
    }
}

void window_diag179_saved(const char *name, const char *variant, int frame)
{
    fprintf(stderr, "window: diag179: a difference of %s on picture %d %s%s\n",
            variant ? variant : "a step", frame, name ? "saved in " : "not saved",
            name ? name : "");
}
#endif
