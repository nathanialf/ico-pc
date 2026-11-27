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
#include "rhi_native.h"           /* the breadcrumbs */
#include "android/host_android.h" /* ico_android_share_files */
#include "bench_plan.h"
#include "diag179_plan.h"
#include "diag_host.h"
#include "dump_zip.h"
#include "font.h"     /* port/ui: the screens' words */
#include "gpu_hang.h" /* ICO_GPU_HANG_MIN_S: the hang watch's least limit */
#include "host_config.h"
#include "host_fs.h"
#include "rd.h"
#include "rd_bench_run.h"
#include "ui_mouse.h"      /* ui_mouse_d179_menu: the title menu's cursor, read only */
#include "settings.h"      /* ui_new_game_screen_layout */
#include "video_options.h" /* the live phase's settings, in memory */
#include "window_bench.h"

extern int stage_no;          /* common/src/main.c */
extern int current_layout_id; /* common/src/layout_texture.c */

/* the probe's name (diag_host.h ico_diag_set_probe): a loss inside the run
   counts on no loss step, and no setting is written for it */
#define D179_PROBE "issue 179's test build"
#define D179_INTRO_MS 15000.0
#define D179_REOPEN_MS 12000.0
#define D179_SKIP_ASK_MS 5000.0
#define D179_PROGRESS_CAP (256u * 1024u)

enum { PH_NONE = 0, PH_INTRO, PH_JOURNEY, PH_STEPS, PH_REOPEN, PH_END, PH_FATAL };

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
#if ICO_DIAG179_DRYLOSS
static double s_dryHangMs; /* the dry run's hang armed at */
#endif
static void share_zip(void);

/* The app started again by itself (host_android.h ico_android_diag_restart),
   the log and the progress on the disc first; at most ICO_D179_RESTARTS
   starts after the first, by hand or by itself.  Returns only when the
   restart did not come (the reopen by hand is the fallback): 0 */
static int self_restart(const char *why)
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
    s_p.restartAsked = 1; /* the next start counts on the app's own bound */
    save();
    fprintf(stderr,
            "window: diag179: starting again by itself (%s): %d of at most %d such starts so far\n",
            why, s_p.selfStarts, ICO_D179_SELF_RESTARTS);
    ico_host_log_flush();
    if (ico_android_diag_restart(no, sizeof(no)) != 0) {
        fprintf(stderr, "window: diag179: could not start again by itself: %s\n", no);
        s_p.restartAsked = 0; /* the next start is by hand */
        save();
        return 0;
    }
    /* the process ends from the Java side moments later */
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
#if ICO_DIAG179_DRYLOSS
    if (step >= 0 && step < s_p.nSteps && ico_d179_steps(NULL)[step].sw == ICO_D179_SW_DRY_HANG) {
        uint64_t began = 0, ended = 0;
        const int read = rhi_vk_crumb_read(&began, &ended);
        fprintf(stderr,
                "window: diag179: dry run: dry_real_loss: the loss came %.1f s after the arm, %s; "
                "the breadcrumbs' words %s began #%llu ended #%llu; the shader %s\n",
                (now_ms() - s_dryHangMs) / 1000.0,
                rhi_device_lost() ? "reported by the driver (the device lost)"
                                  : "ended by the game's hang watch (the driver did not report it)",
                read == 0 ? "readable after it:" : "not readable:", (unsigned long long)began,
                (unsigned long long)ended, rhi_vk_dry_hang_fired() ? "recorded" : "never recorded");
    }
#endif
    if (step >= 0 && step < s_p.nSteps && s_p.state[step] == ICO_D179_RUNNING) {
        char note[ICO_D179_NOTE * 3], cw[ICO_D179_NOTE * 2];
        crumb_words(cw, sizeof(cw));
        snprintf(note, sizeof(note), "lost the device (the window's loss handler): %s; %s",
                 s_p.inflightWhat[0] ? s_p.inflightWhat : "nothing named", cw);
        ico_d179_end(&s_p, step, ICO_D179_LOST, note, 0.0, 0);
        fprintf(stderr, "window: diag179: step %s: %s: %s\n", ico_d179_steps(NULL)[step].id,
                ico_d179_state_word(ICO_D179_LOST), note);
    }
    save();
    (void)self_restart("the graphics device was lost");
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
    IcoD179Start st;
    ico_d179_start(&s_p, &st);
    s_group = st.group;
    s_lean = st.lean;
    s_lostLast = st.lost;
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
    const int n = ico_d179_group_env(&s_p, s_group, s_lean, ride, room, kv, 16);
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
        if (!s_inBench) {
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
    s_phase = s_fatal[0] ? PH_FATAL : s_group < 0 ? PH_END : PH_INTRO;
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
                     "It plays the opening by itself, then measures. About %.0f minutes.",
                     est / 60000.0);
            snprintf(c, sizeof(c),
                     "The screen may go black or the app may close: it starts again by itself, "
                     "or open it again and it goes on (by hand at most %d times, and once more "
                     "for the last screen).",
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
        FILE *f = ico_fopen(path, "rb");
        void *buf = f ? malloc((size_t)size) : NULL;
        const size_t got = buf ? fread(buf, 1, (size_t)size, f) : 0;
        if (f) {
            fclose(f);
        }
        if (got != size) {
            free(buf);
            continue;
        }
        s_kept[s_nKept].bytes = buf;
        s_kept[s_nKept].len = (size_t)size;
        s_kept[s_nKept].kind = fr->kind;
        s_kept[s_nKept].number = fr->number;
        s_nKept++;
    }
    fprintf(stderr, "window: diag179: %d of %d kept pictures loaded for this start's steps\n",
            s_nKept, s_p.nFrames);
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
    if (s_nPend < (int)(sizeof(s_pend) / sizeof(s_pend[0]))) {
        s_pend[s_nPend++] = r; /* kept once the step is known to have taken effect */
    }
}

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
    RdBenchKept timedK[ICO_D179_FRAMES], picK[ICO_D179_FRAMES];
    for (int i = 0; i < nt; i++) {
        timedK[i] = s_kept[timedIx[i]];
    }
    for (int i = 0; i < np; i++) {
        picK[i] = s_kept[picIx[i]];
    }
    RdBenchRunOut out;
    int ran = 0;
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
    } else if (dry == ICO_D179_SW_DRY_HANG) {
        const int armedHang = rhi_vk_dry_hang_arm();
        s_dryHangMs = now_ms();
        fprintf(stderr,
                "window: diag179: dry run: dry_real_loss: the graphics program that never ends "
                "%s; the GPU's watchdog or the game's hang watch (%.0f s at least) ends it\n",
                armedHang > 0 ? "armed for the next pass" : "not offered here",
                (double)ICO_GPU_HANG_MIN_S);
    } else if (dry == ICO_D179_SW_DRY_KILL) {
        fprintf(stderr, "window: diag179: dry run: dry_kill: the process ends itself now, no "
                        "handler (the next start finds the step running)\n");
        ico_host_log_flush();
        (void)raise(SIGKILL);
    }
#endif
    s_runKept = timedK;
    s_runN = nt;
    s_picOnly = 0;
    int stop = window_bench_diag_run(timedK, nt, &d, &out, &ran);
    if (np > 0 && (stop == RD_BENCH_DONE || stop == RD_BENCH_CAPPED)) {
        /* the other frames' picture check, no timing (their numbers not kept) */
        RdBenchRunOut more;
        int moreRan = 0;
        d.picOnly = 1;
        s_runKept = picK;
        s_runN = np;
        s_picOnly = 1;
        const int stop2 = window_bench_diag_run(picK, np, &d, &more, &moreRan);
        s_picOnly = 0;
        out.picCompared += more.picCompared;
        out.picDiffering += more.picDiffering;
        out.variants = out.variants > more.variants ? out.variants : more.variants;
        ran += moreRan;
        stop = stop2 == RD_BENCH_DONE ? stop : stop2;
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
    const double ms = now_ms() - t0;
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
        (void)self_restart("a step lost the device");
    }
}

static void live_restore(void);

/* the end of this start's steps: the next part (a reopen) or the end */
static void group_end(void)
{
    live_restore();
    const int done = ico_d179_group_now(&s_p) < 0;
    s_phase =
        ico_d179_part_end(&s_p, s_reopenWords, sizeof(s_reopenWords)) >= 0 ? PH_REOPEN : PH_END;
    s_phaseMs = now_ms();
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
static char *slurp(const char *path, size_t *n)
{
    *n = 0;
    FILE *f = ico_fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    size_t cap = 1u << 20, len = 0;
    char *b = malloc(cap);
    while (b != NULL) {
        if (len == cap) {
            char *g = realloc(b, cap * 2u);
            if (g == NULL) {
                break;
            }
            b = g;
            cap *= 2u;
        }
        const size_t got = fread(b + len, 1, cap - len, f);
        if (got == 0) {
            break;
        }
        len += got;
    }
    fclose(f);
    *n = len;
    return b;
}

static void share_zip(void)
{
    char logs[ICO_PATH_MAX], path[ICO_PATH_MAX], name[64], stamp[32], why[200];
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
    char *buf = malloc(D179_PROGRESS_CAP), *res = malloc(D179_PROGRESS_CAP);
    if (!buf || !res) {
        free(buf);
        free(res);
        return;
    }
    /* the answers: a file of their own, and the log's (each line) */
    const size_t rn = ico_d179_summary(&s_p, res, D179_PROGRESS_CAP);
    {
        char rp[ICO_PATH_MAX];
        if (ico_path_join(rp, sizeof(rp), logs, "diag179-results.txt") == 0) {
            FILE *f = ico_fopen(rp, "wb");
            if (f) {
                fwrite(res, 1, rn < D179_PROGRESS_CAP ? rn : D179_PROGRESS_CAP - 1, f);
                fclose(f);
            }
        }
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
    /* the texts deflated in the first write: the answers, the progress,
       every start's log and records (this start's log after them) */
    IcoZipMem e[2 + D179_SHARE_TEXT];
    char *texts[D179_SHARE_TEXT];
    int ne = 0;
    e[ne].name = "diag179-results.txt";
    e[ne].data = res;
    e[ne].size = rn < D179_PROGRESS_CAP ? rn : D179_PROGRESS_CAP - 1;
    ne++;
    e[ne].name = "diag179-progress.txt";
    e[ne].data = buf;
    e[ne].size = n < D179_PROGRESS_CAP ? n : D179_PROGRESS_CAP - 1;
    ne++;
    for (int i = 0; i < s_l.nText; i++) {
        size_t len = 0;
        texts[i] = slurp(s_l.text[i], &len);
        if (texts[i] != NULL) {
            e[ne].name = s_l.textName[i];
            e[ne].data = texts[i];
            e[ne].size = len;
            ne++;
        }
    }
    ico_host_log_flush();
    char logPath[ICO_PATH_MAX];
    const int haveLog = ico_path_join(logPath, sizeof(logPath), logs, "ico-pc.log") == 0;
    const int rc = ico_zip_mem_files(path, e, ne, haveLog ? logPath : NULL, 0, why, sizeof(why));
    for (int i = 0; i < s_l.nText; i++) {
        free(texts[i]);
    }
    free(buf);
    free(res);
    if (rc < 0) {
        fprintf(stderr, "window: diag179: the share zip could not be made: %s\n", why);
        return;
    }
    /* the rest while it fits, the zip's own size counted (the texts are in) */
    const char *add[D179_SHARE_MAX + 3 + ICO_D179_FRAMES];
    static char framePath[ICO_D179_FRAMES][ICO_PATH_MAX];
    int na = 0, left = 0;
    unsigned long long used = 0, size = 0;
    (void)ico_path_kind(path, &used, NULL);
    const char *order[3] = {s_l.loss, s_l.report, s_l.csv};
    for (int i = 0; i < 3; i++) {
        if (order[i][0] && ico_path_kind(order[i], &size, NULL) == 0 &&
            used + size < D179_SHARE_BYTES) {
            add[na++] = order[i];
            used += size;
        }
    }
    for (int i = 0; i < s_l.n; i++) {
        if (ico_path_kind(s_l.path[i], &size, NULL) == 0 && used + size < D179_SHARE_BYTES) {
            add[na++] = s_l.path[i];
            used += size;
        }
    }
    for (int f = 0; f < s_p.nFrames; f++) {
        int differs = 0;
        for (int k = 0; k < s_p.nRes; k++) {
            differs |= s_p.res[k].frame == f && s_p.res[k].differing > 0;
        }
        if (!differs || dir_path(framePath[f], sizeof(framePath[f]), s_p.frame[f].file) != 0) {
            continue;
        }
        if (ico_path_kind(framePath[f], &size, NULL) == 0 && used + size < D179_SHARE_BYTES) {
            add[na++] = framePath[f];
            used += size;
        } else {
            left++;
        }
    }
    int gone = 0;
    if (na > 0 && ico_zip_add_bundle(path, add, na, NULL, NULL, &gone, why, sizeof(why)) != 0) {
        fprintf(stderr, "window: diag179: the share zip's other files could not be added: %s\n",
                why);
    }
    snprintf(s_shareZip, sizeof(s_shareZip), "%s", path);
    fprintf(stderr,
            "window: diag179: the results are in %s (%d logs and records of the starts, %d more "
            "files, about %llu KB; %d kept pictures with a difference left out for the 24 MB "
            "bound; they stay in logs/diag179)\n",
            name, s_l.nText, na - gone, used >> 10, left);
}

static void end_pump(void)
{
    if (s_shareZip[0] == '\0' && !s_shareAsked && !s_shareTried) {
        share_zip(); /* once: a zip that could not be made is said, not tried each pump */
        say("Finished. Tap Share and attach the file to the issue.",
            "Tap anywhere to share. The file is in the app's logs folder too.",
            s_shareZip[0] ? "Thank you." : "The file could not be made: send the log instead.");
    }
    if (s_tapsSeen != s_taps && s_shareZip[0] != '\0') {
        const char *paths[1] = {s_shareZip};
        char why[200];
        s_tapsSeen = s_taps;
        s_shareAsked = 1;
        if (ico_android_share_files("Share the test's results", paths, 1, why, sizeof(why)) != 0) {
            fprintf(stderr, "window: diag179: the share menu did not open: %s\n", why);
        }
    }
}

/* ------------------------------------------------------- the pump */

void window_diag179_pump(void)
{
    const double t = now_ms();
    if (!s_started || s_phase == PH_NONE) {
        return;
    }
    /* the app leaving: the step in flight is marked so a start after the
       system ended the app in the background runs it again */
    if (s_bgNow && s_p.inflight >= 0 && !s_p.background) {
        s_p.background = 1;
        save();
    }
    /* two taps: the test ends here */
    if (s_phase != PH_END && s_phase != PH_REOPEN && s_phase != PH_FATAL && s_tapsSeen != s_taps) {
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
        if (t - s_phaseMs >= D179_INTRO_MS) {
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
            (void)self_restart("the next part");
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
    case PH_FATAL:
        if (s_tapsSeen != s_taps) {
            s_tapsSeen = s_taps;
            char logPath[ICO_PATH_MAX], why[200];
            const char *lp = ico_diag_log_path();
            snprintf(logPath, sizeof(logPath), "%s", lp ? lp : "");
            const char *paths[1] = {logPath};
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
