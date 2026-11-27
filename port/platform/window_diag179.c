/*
 * port/platform/window_diag179.c
 *
 * Issue 179's test build, the window's side (window_diag179.h).  Compiled
 * with ICO_DIAG179 alone.
 */
#include "window_diag179.h"

#if ICO_DIAG179
#include <SDL3/SDL.h>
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
#include "font.h" /* port/ui: the screens' words */
#include "host_config.h"
#include "host_fs.h"
#include "rd.h"
#include "rd_bench_run.h"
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
#define D179_JOURNEY_MOST_MS (10.0 * 60.0 * 1000.0)
#define D179_TITLE_HOLD_MS 2500.0
#define D179_PROGRESS_CAP (256u * 1024u)

enum { PH_NONE = 0, PH_INTRO, PH_JOURNEY, PH_STEPS, PH_REOPEN, PH_END };

static IcoD179Progress s_p;
static int s_envDone, s_started, s_group = -1, s_phase;
static int s_lostLast; /* steps the last start ended inside (the screen says so) */
static char s_dir[ICO_PATH_MAX];
static double s_phaseMs, s_titleSince, s_journeyMs;
static IcoD179Pick s_pick;
static IcoD179Journey s_j;
static IcoD179Layouts s_lay;
static int s_ready; /* ICO_D179_J_* kept bits */
static uint32_t s_hallChecked;
static RdBenchKept s_kept[ICO_D179_FRAMES];
static int s_nKept, s_keptLoaded;
static int s_curStep = -1;           /* the bench step running (the summary's) */
static int s_journeyStep = -1;       /* the journey running in this start */
static int s_journeyStage = INT_MIN; /* no stage seen yet */
static int s_journeyPlay;            /* that journey keeps nothing (the frames are kept already) */
static int s_journeyTracked;         /* its step's state is its own (not the opening again) */
static int s_reached41;              /* the ride in (stage 41) seen in this start */
#define D179_JOURNEY_41_MS (5.0 * 60.0 * 1000.0)
/* the screen's words (two buffers, the present reads one) */
static char s_line[2][3][200];
static volatile int s_lineAt;
static RdOverlayFn s_prevOverlay;
static void *s_prevOverlayUser;
/* taps and the background (SDL's event watch: any thread) */
static volatile int s_taps, s_inBench, s_bgNow;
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

static void save(void)
{
    char path[ICO_PATH_MAX], tmp[ICO_PATH_MAX];
    char *buf = malloc(D179_PROGRESS_CAP);
    if (!buf || s_dir[0] == '\0' || dir_path(path, sizeof(path), "progress.txt") != 0 ||
        dir_path(tmp, sizeof(tmp), "progress.tmp") != 0) {
        free(buf);
        return;
    }
    const size_t n = ico_d179_write(&s_p, buf, D179_PROGRESS_CAP);
    FILE *f = ico_fopen(tmp, "wb");
    if (f != NULL) {
        const size_t put = fwrite(buf, 1, n < D179_PROGRESS_CAP ? n : D179_PROGRESS_CAP - 1, f);
        fflush(f);
        (void)ico_fsync(f); /* on the disc before the step: a loss may end the process */
        fclose(f);
        if (put > 0 && ico_rename_replace(tmp, path) != 0) {
            fprintf(stderr, "window: diag179: the progress file could not be replaced\n");
        }
    }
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

/* The app started again by itself (host_android.h ico_android_diag_restart),
   the log and the progress on the disc first; at most ICO_D179_RESTARTS
   starts after the first, by hand or by itself.  Returns only when the
   restart did not come (the reopen by hand is the fallback): 0 */
static int self_restart(const char *why)
{
    char no[160];
    if (!ico_d179_may_restart(&s_p)) {
        fprintf(stderr,
                "window: diag179: not started again by itself (%s): %d starts already, "
                "the most\n",
                why, s_p.starts);
        return 0;
    }
    save();
    fprintf(stderr, "window: diag179: starting again by itself (%s), start %d of at most %d\n", why,
            s_p.starts + 1, ICO_D179_RESTARTS + 1);
    ico_host_log_flush();
    if (ico_android_diag_restart(no, sizeof(no)) != 0) {
        fprintf(stderr, "window: diag179: could not start again by itself: %s\n", no);
        return 0;
    }
    /* the process ends from the Java side moments later */
    for (unsigned waited = 0; waited < D179_RESTART_WAIT_MS; waited += 100u) {
        SDL_Delay(100);
    }
    fprintf(stderr, "window: diag179: the restart did not come: open the app again by hand\n");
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

void window_diag179_env(void)
{
    if (s_envDone) {
        return;
    }
    s_envDone = 1;
    load();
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
            s_lostLast == 1 ? "" : "s", s_lostLast ? " (marked, never run again)" : "");
    /* the part's start-time settings (diag179_plan.c ico_d179_group_env) */
    const char *kv[16][2];
    const int n = ico_d179_group_env(s_group, s_lean, kv, 16);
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
    }
    ico_d179_journey_init(&s_j);
    /* the game's pad is the build's own from here: a stray touch starts
       nothing (the touches reach the screens alone) */
    (void)ico_pad_script_parse("0 0\n", "diag179");
    (void)SDL_AddEventWatch(watch, NULL);
    s_prevOverlay = rd_get_present_overlay(&s_prevOverlayUser);
    rd_set_present_overlay(overlay, NULL);
    rd_png_prepare();
    int steps = 0;
    (void)ico_d179_steps(&steps);
    const double est = ico_d179_estimate_ms(&s_p, ICO_D179_PICK_STAGES, 0.0, s_p.starts == 1);
    fprintf(stderr,
            "window: diag179: on: %d steps in %d parts, at most %d reopens asked, the "
            "measuring held to %.0f minutes; about %.0f minutes from here; the settings and "
            "saves are not written (the settings in memory alone)\n",
            steps, ICO_D179_GROUPS, ICO_D179_RESTARTS, ICO_D179_BOUND_MS / 60000.0, est / 60000.0);
    s_phase = s_group < 0 ? PH_END : PH_INTRO;
    s_phaseMs = now_ms();
    if (s_phase == PH_INTRO) {
        char b[200], c[200];
        if (s_p.starts <= 1) {
            snprintf(b, sizeof(b),
                     "It plays the opening by itself, then measures. About %.0f minutes.",
                     est / 60000.0);
            snprintf(c, sizeof(c),
                     "The screen may go black or the app may close: it starts again by itself, "
                     "or open it again and it goes on (at most %d times).",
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
static double s_liveSince;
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

/* a journey that keeps no frame (the live phase's): it ends in the first
   room in play, held ICO_D179_ROOM_PICS pictures */
#define D179_ROOM_PICS 150u

static void journey_pump(int step)
{
    const double t = now_ms();
    const char *why = NULL;
    s_lay.layoutNewGame = ui_new_game_screen_layout();
    s_lay.settingsOpen = ui_settings_covers_title();
    if (stage_no == ico_region_stage(41)) {
        s_reached41 = 1;
    }
    if (!s_reached41 && t - s_journeyMs > D179_JOURNEY_41_MS) {
        /* the presses did not start the game: the steps run on what the
           title gave (the results say so) */
        char note[ICO_D179_NOTE];
        snprintf(note, sizeof(note),
                 "did not reach the ride in (stage 41) in %.0f minutes (held at stage %d, layout "
                 "%d): the steps run on the %d pictures kept from the title",
                 D179_JOURNEY_41_MS / 60000.0, stage_no, current_layout_id, s_p.nFrames);
        if (s_journeyTracked) {
            ico_d179_end(&s_p, step, s_p.nFrames > 0 ? ICO_D179_DONE : ICO_D179_NA, note,
                         t - s_journeyMs, 0);
        }
        fprintf(stderr, "window: diag179: the journey %s\n", note);
        s_journeyStep = -1;
        save();
        s_phase = PH_STEPS;
        return;
    }
    if (s_journeyPlay) {
        /* nothing to keep: the title's opening may move on at once, the
           first room is never paused */
        const int room = ico_region_stage(3);
        const int w =
            ico_d179_journey_press(&s_j, &s_lay, stage_no, current_layout_id, room,
                                   ICO_D179_J_TITLE_KEPT, t + ICO_D179_J_OPENING_MS, &why);
        if (w) {
            pad_press(w);
            fprintf(stderr, "window: diag179: pressed %04x: %s (stage %d, layout %d)\n",
                    (unsigned)w, why ? why : "", stage_no, current_layout_id);
        }
        char a[200];
        int place = 0, total = 0;
        ico_d179_place(&s_p, step, &place, &total);
        snprintf(a, sizeof(a), "Step %d of %d: playing the opening again to the first room", place,
                 total);
        say(a, "No input needed.", "Tap twice to end the test here.");
        const int there = stage_no == room && s_roomPics >= D179_ROOM_PICS;
        if (there || t - s_journeyMs > D179_JOURNEY_MOST_MS) {
            if (s_journeyTracked) {
                ico_d179_end(&s_p, step, there ? ICO_D179_DONE : ICO_D179_NA,
                             there ? "the first room reached"
                                   : "the first room not reached in the journey's time",
                             t - s_journeyMs, 0);
            }
            s_journeyStep = -1;
            save();
            s_phase = PH_STEPS;
        }
        return;
    }
    pump_keep();
    if (stage_no != s_journeyStage) {
        /* in flight: the stage (a loss in the journey names it) */
        char what[ICO_D179_NOTE];
        s_journeyStage = stage_no;
        snprintf(what, sizeof(what),
                 "the opening, played by itself, at stage %d with %d pictures "
                 "kept",
                 stage_no, s_p.nFrames);
        ico_d179_inflight(&s_p, what);
        save();
    }
    const int room = ico_region_stage(3);
    const int w =
        ico_d179_journey_press(&s_j, &s_lay, stage_no, current_layout_id, room, s_ready, t, &why);
    if (w) {
        pad_press(w);
        fprintf(stderr, "window: diag179: pressed %04x: %s (stage %d, layout %d)\n", (unsigned)w,
                why ? why : "", stage_no, current_layout_id);
    }
    char a[200], b[200];
    int place = 0, total = 0;
    ico_d179_place(&s_p, step, &place, &total);
    snprintf(a, sizeof(a), "Step %d of %d: playing the opening by itself", place, total);
    snprintf(b, sizeof(b), "%d of %d pictures kept. No input needed.", s_p.nFrames,
             ICO_D179_PICK_STAGES);
    say(a, b,
        s_skipAskMs > t - D179_SKIP_ASK_MS ? "Tap again to end the test here."
                                           : "Tap twice to end the test here.");
    const int paused = current_layout_id == s_lay.layoutPause;
    if ((paused && (s_ready & ICO_D179_J_ROOM_KEPT)) || t - s_journeyMs > D179_JOURNEY_MOST_MS) {
        char note[ICO_D179_NOTE];
        snprintf(note, sizeof(note), "%d pictures kept%s", s_p.nFrames,
                 paused ? "" : " (the journey's time ran out before the first room's pause)");
        ico_d179_end(&s_p, step, s_p.nFrames > 0 ? ICO_D179_DONE : ICO_D179_NA, note,
                     t - s_journeyMs, 0);
        s_journeyStep = -1;
        save();
        s_phase = PH_STEPS;
        s_titleSince = 0.0;
    }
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
    if (place < 1 || place > s_nKept) {
        return -1;
    }
    for (int i = 0; i < s_p.nFrames; i++) {
        if (s_p.frame[i].number == s_kept[place - 1].number) {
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
        s_p.frame[fi].baseMs[s_group] = (float)fs->res[0].pic.median;
    }
    s_applies += fs->nVariants > 1;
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
    if (rd_bench_one_set(cmp ? ICO_D179_SW_COMPACT : st->sw, st->exact, st->words) != 0) {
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
    d.frameBudgetMs = budget * 0.55;
    d.picBudgetMs = budget * 0.45;
    d.picRounds = st->exact ? 24 : 0;
    d.capMs = budget * s_nKept * 2.0 + 30000.0;
    d.overlay = bench_overlay;
    RdBenchRunOut out;
    int ran = 0;
    s_curStep = step;
    s_applies = 0;
    rd_bench_run_summary_set(summary, NULL);
    s_inBench = 1;
    const int crumbs = st->risky ? rhi_vk_crumb_arm(1) : 0;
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
    const int stop = window_bench_diag_run(s_kept, s_nKept, &d, &out, &ran);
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
                     st->risky ? "not offered on this device" : "a step not thought risky");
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
        s_p.takes[step] = rd_bench_cmp_most(names, 8, &nn);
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
        const int took = rd_bench_d179_took(cmp ? ICO_D179_SW_COMPACT : st->sw, &watched,
                                            cmp ? s_p.takes[step] : 0u);
        if (cmp && s_p.takes[step] == 0u) {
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
    if (state == ICO_D179_DONE || state == ICO_D179_LOST) {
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
    ico_d179_end(&s_p, step, state, note, ms, 1);
    fprintf(stderr, "window: diag179: step %s: %s: %s (%.1f s)\n", st->id,
            ico_d179_state_word(state), note, ms / 1000.0);
    save();
    if (state == ICO_D179_LOST) {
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

static int at_rest(void)
{
    /* the steps run where the game holds still: the pause (after the
       journey) or the title menu, held a moment */
    const IcoRegionInfo *r = ico_region_cur();
    const int title =
        stage_no == r->stage_title &&
        (current_layout_id == r->layout_title_continue || current_layout_id == r->layout_title_new);
    const int rest = title || current_layout_id == r->layout_pause;
    if (!rest) {
        s_titleSince = 0.0;
        return 0;
    }
    if (s_titleSince <= 0.0) {
        s_titleSince = now_ms();
    }
    return now_ms() - s_titleSince >= D179_TITLE_HOLD_MS;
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

static void live_pump(int step)
{
    const IcoD179Step *st = &ico_d179_steps(NULL)[step];
    const double t = now_ms();
    const int room = ico_region_stage(3);
    char a[200], b[200];
    int place = 0, total = 0;
    static char s_extra[64];
    if (ico_d179_over_bound(&s_p, step)) {
        ico_d179_end(&s_p, step, ICO_D179_SKIPPED,
                     "not run: the measuring's time bound was reached", 0.0, 0);
        save();
        return;
    }
    if (s_liveStep < 0 && (stage_no != room || current_layout_id == s_lay.layoutPause)) {
        /* not in the first room in play (a start after a loss is at the
           title): the opening again, its step's state left as it is */
        if (stage_no == title_stage()) {
            const int j = ico_d179_step_index("journey2");
            s_journeyMs = t;
            s_journeyStep = j >= 0 ? j : step;
            s_journeyPlay = 1;
            s_journeyTracked = 0;
            s_roomPics = 0;
            ico_d179_journey_init(&s_j);
            s_phase = PH_JOURNEY;
        }
        return;
    }
    if (s_liveStep != step) {
        s_liveStep = step;
        s_liveMeasuring = 0;
        s_liveSince = t;
        live_apply(st->sw, s_extra, sizeof(s_extra));
        ico_d179_begin(&s_p, step, ico_d179_live_words(st->sw));
        save();
        fprintf(stderr, "window: diag179: live: %s: %s begins%s%s\n", st->id,
                ico_d179_live_words(st->sw), s_extra[0] ? ", " : "", s_extra);
        ico_host_log_flush();
    }
    if (s_bgNow) {
        ico_d179_end(&s_p, step, ICO_D179_PAUSED, "the app left the screen: run again", 0.0, 0);
        s_liveStep = -1;
        live_restore();
        save();
        return;
    }
    if (!s_liveMeasuring && t - s_liveSince >= ICO_D179_LIVE_SETTLE_MS) {
        ico_d179_live_reset(&s_live);
        s_liveMeasuring = 1;
        s_liveSince = t;
    }
    ico_d179_place(&s_p, step, &place, &total);
    snprintf(a, sizeof(a), "Step %d of %d: %s", place, total, st->words);
    snprintf(
        b, sizeof(b), "%.0f s left of this one. No input needed.",
        (ICO_D179_LIVE_MS + (s_liveMeasuring ? 0.0 : ICO_D179_LIVE_SETTLE_MS) - (t - s_liveSince)) /
            1000.0);
    say(a, b, "Tap twice to end the test here.");
    if (!s_liveMeasuring || t - s_liveSince < ICO_D179_LIVE_MS) {
        return;
    }
    IcoD179LiveRes r;
    char line[ICO_D179_NOTE];
    memset(&r, 0, sizeof(r));
    r.step = (uint8_t)step;
    ico_d179_live_finish(&s_live, &r);
    snprintf(r.extra, sizeof(r.extra), "%s", s_extra);
    ico_d179_live_keep(&s_p, &r);
    (void)ico_d179_live_text(&r, line, sizeof(line));
    ico_d179_end(&s_p, step, ICO_D179_DONE, line, ICO_D179_LIVE_MS + ICO_D179_LIVE_SETTLE_MS, 1);
    fprintf(stderr, "window: diag179: live: %s: %s ends: %s\n", st->id, ico_d179_live_words(st->sw),
            line);
    s_liveStep = -1;
    s_liveMeasuring = 0;
    /* the next configuration (if any) applies its own; the last restores */
    const int next = ico_d179_next(&s_p, s_group);
    if (next < 0 || ico_d179_steps(NULL)[next].kind != ICO_D179_K_LIVE) {
        live_restore();
    }
    save();
}

/* no journey in this start: the title's opening moved on to the menu
   (START), nothing else pressed */
static void title_nudge(void)
{
    const IcoRegionInfo *r = ico_region_cur();
    static double s_lastStart;
    if (stage_no == r->stage_title && current_layout_id != r->layout_title_continue &&
        current_layout_id != r->layout_title_new && now_ms() - s_lastStart > 2500.0) {
        s_lastStart = now_ms();
        pad_press(ICO_D179_PAD_START);
    }
}

static void steps_pump(void)
{
    /* the bisection picks its own next sub-step (the rest set not
       applicable as it goes, written at once) */
    const int step = ico_d179_step_pick(&s_p, s_group);
    if (step >= 0 && ico_d179_steps(NULL)[step].kind == ICO_D179_K_CMP) {
        save();
        if (rd_bench_cmp_state() == 1) {
            /* turned itself off in this start: the next sub-step needs a new
               start (its own start-up test again) */
            free_kept();
            group_end();
            return;
        }
    }
    if (step < 0) {
        /* a part whose only step is its start (G4): its start-up tests are
           over once the game holds still at the title */
        const int st0 = s_group >= 0 ? ico_d179_group_start(s_group) : -1;
        if (st0 >= 0 && s_p.state[st0] == ICO_D179_RUNNING) {
            if (!at_rest()) {
                title_nudge();
                return;
            }
            start_step_end();
        }
        free_kept();
        group_end();
        return;
    }
    const IcoD179Step *st = &ico_d179_steps(NULL)[step];
    if (st->kind == ICO_D179_K_JOURNEY) {
        s_journeyMs = now_ms();
        s_journeyStep = step;
        s_journeyPlay = s_p.nFrames > 0; /* the frames are kept already: play alone */
        s_journeyTracked = 1;
        s_roomPics = 0;
        ico_d179_journey_init(&s_j);
        ico_d179_begin(&s_p, step,
                       s_journeyPlay ? "the opening played again"
                                     : "the opening, played by itself");
        save();
        s_phase = PH_JOURNEY;
        return;
    }
    if (st->kind == ICO_D179_K_LIVE) {
        live_pump(step);
        return;
    }
    if (!at_rest()) {
        /* no journey in this start: the title's opening moved on to the
           menu (START), nothing else pressed */
        title_nudge();
        char a[200];
        int place = 0, total = 0;
        ico_d179_place(&s_p, step, &place, &total);
        snprintf(a, sizeof(a), "Step %d of %d: waiting for the game to hold still", place, total);
        say(a, ico_d179_group_words(s_group), "Tap twice to end the test here.");
        return;
    }
    start_step_end();
    if (st->kind == ICO_D179_K_BENCH || st->kind == ICO_D179_K_CMP) {
        run_bench_step(step);
    } else {
        ico_d179_end(&s_p, step, ICO_D179_NA, "not in this build", 0.0, 0);
        save();
    }
}

/* ------------------------------------------------------- the end */

/* the share zip's other files, in order, while they fit its bound (an
   issue's attachment is at most 25 MB) */
#define D179_SHARE_BYTES (24ull << 20)
#define D179_SHARE_MAX 24

typedef struct ShareList {
    char path[D179_SHARE_MAX][ICO_PATH_MAX];
    int n;
    char csv[ICO_PATH_MAX];
    long long csvTime;
} ShareList;

static int share_visit(const char *path, const char *name, void *user)
{
    ShareList *l = user;
    const size_t len = strlen(name);
    long long mt = 0;
    if (strncmp(name, "bench-pictures-", 15) == 0 && len > 4 &&
        strcmp(name + len - 4, ".zip") == 0 && l->n < D179_SHARE_MAX) {
        snprintf(l->path[l->n++], ICO_PATH_MAX, "%s", path);
    } else if (strncmp(name, "bench-", 6) == 0 && len > 4 && strcmp(name + len - 4, ".csv") == 0 &&
               ico_path_kind(path, NULL, &mt) == 0 && mt >= l->csvTime) {
        l->csvTime = mt;
        snprintf(l->csv, sizeof(l->csv), "%s", path);
    }
    return 0;
}

static void share_zip(void)
{
    char logs[ICO_PATH_MAX], path[ICO_PATH_MAX], name[64], stamp[32], why[200];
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
    IcoZipMem e[2];
    e[0].name = "diag179-results.txt";
    e[0].data = res;
    e[0].size = rn < D179_PROGRESS_CAP ? rn : D179_PROGRESS_CAP - 1;
    e[1].name = "diag179-progress.txt";
    e[1].data = buf;
    e[1].size = n < D179_PROGRESS_CAP ? n : D179_PROGRESS_CAP - 1;
    ico_host_log_flush();
    char logPath[ICO_PATH_MAX];
    const int haveLog = ico_path_join(logPath, sizeof(logPath), logs, "ico-pc.log") == 0;
    const int rc = ico_zip_mem_files(path, e, 2, haveLog ? logPath : NULL, 0, why, sizeof(why));
    free(buf);
    free(res);
    if (rc < 0) {
        fprintf(stderr, "window: diag179: the share zip could not be made: %s\n", why);
        return;
    }
    /* the rest while it fits: the run before's log, the bench's tables, the
       differences' pictures, then the kept pictures that differed */
    static ShareList s_l;
    memset(&s_l, 0, sizeof(s_l));
    (void)ico_dir_walk(logs, 0, share_visit, &s_l);
    const char *add[D179_SHARE_MAX + 2 + ICO_D179_FRAMES];
    static char framePath[ICO_D179_FRAMES][ICO_PATH_MAX];
    static char prev[ICO_PATH_MAX];
    int na = 0;
    unsigned long long used = 0, size = 0;
    (void)ico_path_kind(path, &used, NULL);
    if (ico_path_join(prev, sizeof(prev), logs, "ico-pc-previous.log") == 0 &&
        ico_path_kind(prev, &size, NULL) == 0 && used + size < D179_SHARE_BYTES) {
        add[na++] = prev;
        used += size;
    }
    if (s_l.csv[0] && ico_path_kind(s_l.csv, &size, NULL) == 0 && used + size < D179_SHARE_BYTES) {
        add[na++] = s_l.csv;
        used += size;
    }
    for (int i = 0; i < s_l.n; i++) {
        if (ico_path_kind(s_l.path[i], &size, NULL) == 0 && used + size < D179_SHARE_BYTES) {
            add[na++] = s_l.path[i];
            used += size;
        }
    }
    int left = 0;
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
            "window: diag179: the results are in %s (%d more files, about %llu KB; %d kept "
            "pictures with a difference left out for the 24 MB bound; they stay in "
            "logs/diag179)\n",
            name, na - gone, used >> 10, left);
}

static void end_pump(void)
{
    if (s_shareZip[0] == '\0' && !s_shareAsked) {
        share_zip();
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
    if (s_phase != PH_END && s_phase != PH_REOPEN && s_tapsSeen != s_taps) {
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
        if (s_journeyStep >= 0) {
            journey_pump(s_journeyStep);
        } else {
            s_phase = PH_STEPS;
        }
        return;
    case PH_STEPS:
        steps_pump();
        return;
    case PH_REOPEN:
        say(s_reopenWords, "The app starts again by itself in a moment.",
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
