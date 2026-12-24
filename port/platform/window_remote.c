/*
 * port/platform/window_remote.c
 *
 * A release candidate's remote, the window's side (window_remote.h).
 * Nothing here is compiled unless ICO_RC_TOOLS is on and the target is
 * Android.
 */
#include "window_remote.h"

#if ICO_RC_TOOLS && defined(__ANDROID__)
#include <SDL3/SDL.h>
#include <android/log.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../core/region.h"
#include "../game/options.h"       /* ico_opt_set_skip_opening: in memory alone */
#include "../game/state_rules.h"   /* ico_state_can_save_here, ico_state_result_text */
#include "../input/input.h"        /* ico_input_camera_given: the camera stick given */
#include "../input/input_sdl.h"    /* the remote's fingers, the touch screen now */
#include "../input/pad_script.h"   /* the presses: a pad script the game reads at its ticks */
#include "../input/remote_touch.h" /* the fingers' places and ids */
#include "android/host_android.h"
#include "bench_plan.h"   /* the first room's stage, the kept frames' kinds */
#include "config.h"       /* graphics-api keep: the settings written */
#include "diag179_plan.h" /* the title's presses towards New Game (ico_d179_journey_press) */
#include "diag_host.h"    /* ico_diag_uptime */
#include "host_config.h"  /* ico_host_logs_dir, ICO_PATH_MAX */
#include "host_fs.h"
#include "host_loop.h" /* ico_host_vsync_count */
#include "ico_build_commit.h"
#include "ico_version.h"
#include "rd.h"
#include "rhi.h" /* graphics-api: the renderer running */
#include "rd_rc_paths.h"
#include "remote_cmd.h"
#include "remote_status.h"
#include "settings.h" /* the New Game screen, the quit question, Settings over the title */
#include "state.h"
#include "trace_host.h" /* ico_host_main_ticks */
#include "ui_mouse.h"   /* the title menu's cursor (ui_mouse_d179_menu) */
#include "window_bench.h"
#include "window_blind.h"       /* blind-ab: the blind test */
#include "window_gfx_restart.h" /* the trial start's way to the countdown */
#include "window_held.h"        /* held-at, held-worst, held-save (bench_held.h) */
#include "window_pictures.h"    /* report_picture_arm: snap */
#include "window_thermal.h"

/* the AddressSanitizer test build (docs/port/ANDROID_DIAGNOSTICS_ASAN.md, "The
   AddressSanitizer build"): asan-check runs there alone */
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define WR_ASAN 1
#include <sanitizer/asan_interface.h>
#endif
#endif
#ifndef WR_ASAN
#define WR_ASAN 0
#endif

extern void *boyGObj;
extern int data_loading;
extern int stage_no;
extern int current_layout_id;
extern int systemStatus[12];
extern int mpegPlay;
extern int mpegPlayReturnStage; /* StageManager.c: the stage a movie returns to */

#define QUEUE_MAX 32
#define FILES_MAX 32
#define FILE_BYTES 8192
#define POLL_MS 100.0
#define INCOMPLETE_MS 5000.0 /* a command file without its last newline this long: refused */
#define STILL_MS 60000.0     /* the Main tick standing still this long fails a command */
#define STATE_WAIT_MS 120000.0
#define HELPER_WALL_MS 600000.0 /* a helper's bound in time, beside its ticks */

#if WR_ASAN
/* asan-check heap: one byte written past a 16-byte block (through a volatile
   index, so the compiler keeps the write); the sanitizer reports it as a
   heap-buffer-overflow, and with its default options ends the run there.
   1 when the byte past the block was poisoned before the write */
__attribute__((noinline)) static int asan_check_heap(void)
{
    char *volatile p = (char *)malloc(16);
    volatile size_t at = 16;
    int poisoned;

    if (p == NULL) {
        return 0;
    }
    poisoned = __asan_address_is_poisoned(p + 16) != 0;
    p[at] = 1;
    free(p);
    return poisoned;
}

struct IosMemPart;
extern struct IosMemPart *ios_partition_seki;
extern void *iosMallocDebugNoAssert(struct IosMemPart *part, int size, const char *file, int line);
extern void *iosFree(void *p);

/* asan-check arena: the game's own allocator's marking in this build
   (ico2/fumi/ios/memory.c ICO_HEAP_ASAN). A 24-byte block (the allocator
   rounds it up to 32) read one byte past the 24, then its first byte read
   after the block is freed; both reads are reports (use-after-poison), the
   second only where freed blocks are marked (ICO_HEAP_ASAN_FREE=1, the wrap
   script's). Bit 0: the byte past the block was poisoned; bit 1: the freed
   block's first byte was; -1 no block */
__attribute__((noinline)) static int asan_check_arena(void)
{
    char *volatile p;
    volatile size_t at = 24;
    volatile char seen;
    int marks;

    if (ios_partition_seki == NULL) {
        return -1;
    }
    p = (char *)iosMallocDebugNoAssert(ios_partition_seki, 24, "asan-check", 1);
    if (p == NULL) {
        return -1;
    }
    marks = __asan_address_is_poisoned(p + 24) != 0 ? 1 : 0;
    seen = p[at];
    iosFree(p);
    marks |= __asan_address_is_poisoned(p) != 0 ? 2 : 0;
    at = 0;
    seen = p[at];
    (void)seen;
    return marks;
}
#endif
/* graphics-api: the renderer switch's bound (its own watch ends a hung one
   sooner: gl_switch_rule.h) */
#define GRAPHICS_WAIT_MS 600000.0
#define PRESS_TICKS 3u

static int s_started, s_off; /* s_off: issue 179's test build drives the game */
static char s_dir[ICO_PATH_MAX], s_files[ICO_PATH_MAX];
static char s_run[32];

/* the commands */
static IcoRemoteCmd s_queue[QUEUE_MAX];
static int s_qHead, s_qN;
static uint32_t s_seen;

typedef struct Run {
    IcoRemoteCmd c;
    int active;
    unsigned endTick; /* a press's rest begins (done once the tick passed it) */
    double startMs;
    unsigned startTick;
    unsigned lastTick; /* the Main tick last seen moving, at lastMoveMs */
    double lastMoveMs;
    /* the helpers */
    unsigned pressEnd; /* the helper's last press's rest tick (0 none) */
    int pressStage, pressLayout;
    IcoD179Journey j;
    /* state-load, state-save: waiting for the result */
    int stateWait;
    /* graphics-api: waiting for the switch (or the switch back) */
    int gfxWait;
    /* finger, drag, idle with the remote's fingers down: the places (0 .. 1
       of the window: drag's from, to and last sent), drag's start */
    float from[2], to[2], at[2];
    int idleWait;
    /* graphics-api keep or revert after a restart: held until the trial
       start's countdown exists (window_gfx_trial_pending) */
    int gfxHold;
} Run;

static Run s_cur;
/* the last finished */
static uint32_t s_lastId;
static char s_lastVerb[16], s_lastState[12], s_lastResult[320];
/* the pad: the remote's script loaded; hold's buttons */
static int s_padRemote;
static unsigned s_hold;

/* the remote's fingers (remote_touch.h): 0 drag's, 1 .. 9 finger's; down
   and where (0 .. 1 of the window), as the remote sent them */
static struct {
    int down;
    float x, y;
} s_fing[ICO_REMOTE_FINGERS + 1];

/* the state loads */
static IcoStateDoneFn s_prevDone;
static void *s_prevDoneUser;
static int s_doneHooked;
static char s_load[96];
static uint32_t s_loadTick;
/* the pictures: the last second's rate and GPU time */
static uint64_t s_pictures;
static double s_secStart, s_fps, s_gpuMs = -1.0;
static unsigned s_secPresented, s_secGpuN;
static double s_secGpuSum;
/* the status */
static IcoRemoteStatus s_last;
static uint64_t s_seq;
static double s_lastWriteMs, s_lastPollMs, s_lastBatteryMs;
static double s_batteryC = -1000.0;
static char s_batteryWhy[48] = "not read yet";
static int s_writeFailSaid;
static int s_benchRunsSeen;
/* incomplete command files: their id and first sight */
static uint32_t s_partId[FILES_MAX];
static double s_partMs[FILES_MAX];

static double now_ms(void)
{
    return (double)SDL_GetTicksNS() / 1e6;
}

static void logcat(const char *line)
{
    __android_log_write(ANDROID_LOG_INFO, ICO_REMOTE_LOG_TAG, line);
}

/* ------------------------------------------------------------ the game */

static int title_menu(const IcoRegionInfo *r)
{
    return current_layout_id == r->layout_title_continue ||
           current_layout_id == r->layout_title_new;
}

static void seen_now(IcoRemoteSeen *s)
{
    const IcoRegionInfo *r = ico_region_cur();

    memset(s, 0, sizeof(*s));
    s->titleStage = stage_no == r->stage_title;
    s->sceneLayout = current_layout_id == r->layout_scene;
    s->playLayout = current_layout_id == r->layout_play;
    s->pauseLayout = current_layout_id == r->layout_pause;
    s->titleMenu = s->titleStage && title_menu(r);
    s->movie = mpegPlay != 0;
    s->attract = !s->titleStage && mpegPlayReturnStage == r->stage_title;
    s->boot = stage_no == 0; /* main.c's start: no stage entered yet */
    s->loading = data_loading != 0;
    s->control = ico_remote_control(s->titleStage, s->playLayout, s->movie, s->loading,
                                    systemStatus[5] != 0, boyGObj != NULL);
}

static const char *stage_word(const IcoRemoteSeen *s)
{
    if (s->movie) {
        return "movie";
    }
    if (s->loading) {
        return "loading";
    }
    if (s->titleStage) {
        return s->sceneLayout ? "opening" : s->titleMenu ? "title" : "menu";
    }
    return s->pauseLayout ? "pause" : s->control ? "play" : s->sceneLayout ? "scene" : "other";
}

/* ------------------------------------------------------------ the pad */

static int pad_script(unsigned buttons, const unsigned char sticks[4], unsigned ticks,
                      unsigned *end)
{
    char text[160];
    const unsigned from = ico_host_main_ticks() + 1u;

    (void)ico_remote_press_script(text, sizeof(text), from, buttons | s_hold, sticks, ticks, s_hold,
                                  end);
    if (ico_pad_script_parse(text, "remote") != 0) {
        return -1;
    }
    s_padRemote = 1;
    window_bench_remote_drives(1);
    return 0;
}

static int press(unsigned buttons, unsigned ticks, unsigned *end)
{
    static const unsigned char centre[4] = {128, 128, 128, 128};
    return pad_script(buttons, centre, ticks, end);
}

/* ------------------------------------------------------------ the results */

static void remote_finish(const char *state, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(s_lastResult, sizeof(s_lastResult), fmt, ap);
    va_end(ap);
    s_lastId = s_cur.c.id;
    snprintf(s_lastVerb, sizeof(s_lastVerb), "%s", ico_remote_verb_name(s_cur.c.verb));
    snprintf(s_lastState, sizeof(s_lastState), "%s", state);
    fprintf(stderr, "window: remote: command %u (%s): %s at Main tick %u: %s\n", s_cur.c.id,
            s_cur.c.text, state, ico_host_main_ticks(), s_lastResult);
    s_cur.active = 0;
}

/* a line refused before it ran (its id may be 0: no id read) */
static void refuse(uint32_t id, const char *text, const char *why)
{
    s_lastId = id;
    snprintf(s_lastVerb, sizeof(s_lastVerb), "?");
    snprintf(s_lastState, sizeof(s_lastState), "refused");
    snprintf(s_lastResult, sizeof(s_lastResult), "%s", why);
    fprintf(stderr, "window: remote: command %u (%s): refused: %s\n", id, text, why);
}

/* ------------------------------------------------------------ the fingers */

static int fingers_down(void)
{
    int n = 0;

    for (int i = 0; i <= ICO_REMOTE_FINGERS; i++) {
        n += s_fing[i].down != 0;
    }
    return n;
}

static void finger_send(int i, float x, float y, int kind)
{
    ico_input_sdl_remote_finger(ico_remote_finger_id(i), x, y, kind);
    s_fing[i].down = kind != ICO_TOUCH_UP;
    s_fing[i].x = x;
    s_fing[i].y = y;
}

/* release: every finger of the remote lifted where it is; how many */
static int fingers_lift(void)
{
    int n = 0;

    for (int i = 0; i <= ICO_REMOTE_FINGERS; i++) {
        if (s_fing[i].down) {
            finger_send(i, s_fing[i].x, s_fing[i].y, ICO_TOUCH_UP);
            n++;
        }
    }
    return n;
}

/* what the touch screen's fingers hold now: "stick+look+r2", "none" */
static const char *touch_holds(const IcoRemoteTouchNow *t, char *buf, size_t n)
{
    size_t at = 0;

    buf[0] = '\0';
    for (int i = -2; i < ICO_TOUCH_BUTTONS && at + 1 < n; i++) {
        const int on = i == -2 ? t->stick : i == -1 ? t->look : (t->pressed >> i) & 1u;
        const char *name = ico_remote_spot_ctl_name(i == -2   ? ICO_RSPOT_STICK
                                                    : i == -1 ? ICO_RSPOT_LOOK
                                                              : i);
        if (on) {
            const int w = snprintf(buf + at, n - at, "%s%s", at ? "+" : "", name);
            at = w > 0 && (size_t)w < n - at ? at + (size_t)w : n - 1;
        }
    }
    if (buf[0] == '\0') {
        snprintf(buf, n, "none");
    }
    return buf;
}

/* the camera stick the game's last read was given, and what the touch
   screen holds, for a finger's or a drag's result */
static void stick_words(char *buf, size_t n)
{
    IcoCameraGiven g;
    IcoRemoteTouchNow t;
    char holds[96];

    ico_input_camera_given(&g);
    ico_input_sdl_remote_touch_now(&t);
    snprintf(buf, n,
             "camera stick %u,%u (pushed %u,%u, %s, Invert %s, Mirror %s, read %lu); "
             "touch holds %s",
             g.rx, g.ry, g.pushedRx, g.pushedRy,
             g.from == 1   ? "live"
             : g.from == 2 ? "script"
                           : "no frame",
             (g.turned & 3u) == 3u ? "x+y"
             : g.turned & 1u       ? "x"
             : g.turned & 2u       ? "y"
                                   : "none",
             g.mirror ? "on" : "off", g.reads, touch_holds(&t, holds, sizeof(holds)));
}

/* a spot's place in words: "look (2468,869 px)" */
static void place_words(const IcoRemoteSpot *sp, const float at[2], char *buf, size_t n)
{
    const IcoTouchLayout *l = ico_input_sdl_touch_layout();
    char w[48];

    snprintf(buf, n, "%s (%.0f,%.0f px)", ico_remote_spot_words(sp, w, sizeof(w)),
             (double)(at[0] * (float)l->outW), (double)(at[1] * (float)l->outH));
}

/* before a finger goes down: the remote's pad script ended (the fingers
   reach the game through the live pad); refused (0) while hold keeps
   buttons, which the end would let go */
static int pad_to_live(void)
{
    char why[96];

    if (s_hold != 0) {
        remote_finish("refused",
                      "%s held by hold: release first (a finger cannot reach the game while the "
                      "remote's pad script holds the pad; press a button with a finger instead)",
                      ico_remote_buttons_words(s_hold, why, sizeof(why)));
        return 0;
    }
    if (s_padRemote) {
        ico_pad_script_clear();
        s_padRemote = 0;
        fprintf(stderr,
                "window: remote: command %u (%s): the remote's pad script ended: the "
                "pad is the live controls' for the fingers\n",
                s_cur.c.id, s_cur.c.text);
    }
    window_bench_remote_drives(1);
    return 1;
}

static void finger_begin(const IcoRemoteCmd *c)
{
    char why[200];
    const int i = c->finger;
    IcoRemoteTouchNow t;
    float at[2];

    ico_input_sdl_remote_touch_now(&t);
    if (c->touch == ICO_RF_DOWN && s_fing[i].down) {
        remote_finish("refused", "finger %d is down already (move it or lift it: finger %d up)", i,
                      i);
        return;
    }
    if (c->touch != ICO_RF_DOWN && !s_fing[i].down) {
        remote_finish("refused", "finger %d is not down (finger %d down SPOT first)", i, i);
        return;
    }
    if (c->touch == ICO_RF_UP) {
        at[0] = s_fing[i].x;
        at[1] = s_fing[i].y;
    } else if (ico_remote_spot_place(ico_input_sdl_touch_layout(), &c->spot[0], &at[0], &at[1], why,
                                     sizeof(why)) != 0) {
        remote_finish("failed", "%s", why);
        return;
    }
    if (c->touch == ICO_RF_DOWN) {
        if (!t.acts && !t.editing) {
            remote_finish("failed",
                          "the touch controls take no touch now (Touch controls Off, or a "
                          "gamepad connected with Touch controls on Auto)");
            return;
        }
        if (!pad_to_live()) {
            return;
        }
    }
    finger_send(i, at[0], at[1], c->touch);
    s_cur.at[0] = at[0];
    s_cur.at[1] = at[1];
    s_cur.endTick = ico_host_main_ticks() + 2u;
}

static void drag_begin(const IcoRemoteCmd *c)
{
    char why[200];
    IcoRemoteTouchNow t;

    ico_input_sdl_remote_touch_now(&t);
    if (s_fing[0].down) {
        remote_finish("refused", "drag's finger is down already (release first)");
        return;
    }
    if (ico_remote_spot_place(ico_input_sdl_touch_layout(), &c->spot[0], &s_cur.from[0],
                              &s_cur.from[1], why, sizeof(why)) != 0 ||
        ico_remote_spot_place(ico_input_sdl_touch_layout(), &c->spot[1], &s_cur.to[0], &s_cur.to[1],
                              why, sizeof(why)) != 0) {
        remote_finish("failed", "%s", why);
        return;
    }
    if (!t.acts && !t.editing) {
        remote_finish("failed",
                      "the touch controls take no touch now (Touch controls Off, or a gamepad "
                      "connected with Touch controls on Auto)");
        return;
    }
    if (!pad_to_live()) {
        return;
    }
    finger_send(0, s_cur.from[0], s_cur.from[1], ICO_TOUCH_DOWN);
    s_cur.at[0] = s_cur.from[0];
    s_cur.at[1] = s_cur.from[1];
    s_cur.endTick = s_cur.startTick + c->ticks + c->hold;
}

/* finger: done two Main ticks after its event (the game read the pad after
   the touch step that took it) */
static void finger_step(unsigned tick)
{
    static const char *const moves[3] = {"down", "moved", "lifted"};
    char where[96], stick[256];

    if (tick < s_cur.endTick) {
        return;
    }
    if (s_cur.c.touch == ICO_RF_UP) {
        const IcoTouchLayout *l = ico_input_sdl_touch_layout();
        snprintf(where, sizeof(where), "its last place (%.0f,%.0f px)",
                 (double)(s_cur.at[0] * (float)l->outW), (double)(s_cur.at[1] * (float)l->outH));
    } else {
        place_words(&s_cur.c.spot[0], s_cur.at, where, sizeof(where));
    }
    stick_words(stick, sizeof(stick));
    remote_finish("done", "%s; finger %d %s at %s", stick, s_cur.c.finger, moves[s_cur.c.touch],
                  where);
}

/* drag: the finger moved to its place for this Main tick; at the end of
   the hold the stick read, then the finger lifted */
static void drag_step(unsigned tick)
{
    char a[96], b[96], stick[256];
    float at[2];

    if (tick < s_cur.endTick) {
        ico_remote_drag_at(s_cur.from, s_cur.to, s_cur.c.ticks, tick - s_cur.startTick, at);
        if (at[0] != s_cur.at[0] || at[1] != s_cur.at[1]) {
            finger_send(0, at[0], at[1], ICO_TOUCH_MOVE);
            s_cur.at[0] = at[0];
            s_cur.at[1] = at[1];
        }
        return;
    }
    stick_words(stick, sizeof(stick));
    finger_send(0, s_cur.to[0], s_cur.to[1], ICO_TOUCH_UP);
    place_words(&s_cur.c.spot[0], s_cur.from, a, sizeof(a));
    place_words(&s_cur.c.spot[1], s_cur.to, b, sizeof(b));
    remote_finish("done",
                  "before the lift %s; dragged %s to %s over %u ticks, held %u, lifted at %u",
                  stick, a, b, s_cur.c.ticks, s_cur.c.hold, tick);
}

/* the verbs that load a pad script, refused while the remote's fingers are
   down (the script would take the pad from them) */
static int pad_verb(int verb)
{
    return verb == ICO_RV_PRESS || verb == ICO_RV_HOLD || verb == ICO_RV_STICK ||
           verb == ICO_RV_TITLE || verb == ICO_RV_PLAY || verb == ICO_RV_NEW_GAME ||
           verb == ICO_RV_SKIP || verb == ICO_RV_PAUSE || verb == ICO_RV_UNPAUSE;
}

/* ------------------------------------------------------- the state's result */

static void remote_state_done(int action, int slot, IcoStateResult r, const char *detail,
                              void *user)
{
    (void)user;
    if (s_prevDone != NULL) {
        s_prevDone(action, slot, r, detail, s_prevDoneUser);
    }
    if (!s_cur.active || !s_cur.stateWait || s_cur.c.slot != slot ||
        action != (s_cur.c.verb == ICO_RV_STATE_LOAD ? 1 : 0)) {
        return;
    }
    s_cur.stateWait = 0;
    if (r != ICO_STATE_OK) {
        remote_finish("failed", "%s%s%s", ico_state_result_text(r), detail && detail[0] ? ": " : "",
                      detail ? detail : "");
        return;
    }
    if (action == 1) {
        char ver[48];
        const int via = ico_state_last_load_checkpoint(ver, sizeof(ver));
        unsigned end = 0;
        s_loadTick = ico_host_main_ticks();
        if (s_padRemote) {
            /* the load moved the Main tick back: the script's lines from the
               ticks before it would press again, so the rest alone from the
               next tick */
            (void)press(0u, 0u, &end);
        }
        if (via) {
            snprintf(s_load, sizeof(s_load), "checkpoint slot %d (a state of %s)", slot, ver);
            remote_finish("done",
                          "slot %d could not resume where it was saved: it continues from its "
                          "checkpoint (a state of %s; not the same start as an exact resume)",
                          slot, ver);
        } else {
            snprintf(s_load, sizeof(s_load), "exact slot %d", slot);
            remote_finish("done", "slot %d resumed exactly at Main tick %u", slot, s_loadTick);
        }
        return;
    }
    remote_finish("done", "slot %d saved", slot);
}

static void hook_state_done(void)
{
    if (s_doneHooked) {
        return;
    }
    s_doneHooked = 1;
    s_prevDone = ico_state_get_done_callback(&s_prevDoneUser);
    ico_state_set_done_callback(remote_state_done, NULL);
}

/* ------------------------------------------------------------ the commands */

static void quit_now(void)
{
    SDL_Event e;

    memset(&e, 0, sizeof(e));
    e.type = SDL_EVENT_QUIT;
    (void)SDL_PushEvent(&e);
}

/* bench-stop and quit: taken at once, even while another command runs or
   the bench holds the pump; 1 when c was one of them */
static int at_once(const IcoRemoteCmd *c)
{
    char why[96];
    WindowBenchReport rep;

    if (c->verb != ICO_RV_BENCH_STOP && c->verb != ICO_RV_QUIT) {
        return 0;
    }
    window_bench_report(&rep);
    snprintf(why, sizeof(why), "command %u", c->id);
    if (rep.running) {
        window_bench_stop(why);
    }
    s_lastId = c->id;
    snprintf(s_lastVerb, sizeof(s_lastVerb), "%s", ico_remote_verb_name(c->verb));
    if (c->verb == ICO_RV_BENCH_STOP) {
        snprintf(s_lastState, sizeof(s_lastState), "%s", rep.running ? "done" : "failed");
        snprintf(s_lastResult, sizeof(s_lastResult), "%s",
                 rep.running ? "the bench stops at its next poll" : "no bench run in progress");
    } else {
        snprintf(s_lastState, sizeof(s_lastState), "done");
        snprintf(s_lastResult, sizeof(s_lastResult), "the app closes (a quit event%s)",
                 rep.running ? ", the bench stopped first" : "");
        quit_now();
    }
    fprintf(stderr, "window: remote: command %u (%s): %s: %s\n", c->id, c->text, s_lastState,
            s_lastResult);
    return 1;
}

static void queue_add(const IcoRemoteCmd *c)
{
    if (s_off && c->verb != ICO_RV_PING && c->verb != ICO_RV_QUIT) {
        refuse(c->id, c->text, "issue 179's test build drives the game: only ping and quit");
        return;
    }
    if (at_once(c)) {
        return;
    }
    if (s_qN >= QUEUE_MAX) {
        refuse(c->id, c->text, "the queue is full (32 commands waiting)");
        return;
    }
    s_queue[(s_qHead + s_qN) % QUEUE_MAX] = *c;
    s_qN++;
}

/* a command file's text: each line queued or refused */
static void take_text(char *text)
{
    char *line = text;

    while (line != NULL && *line != '\0') {
        char *nl = strchr(line, '\n');
        IcoRemoteCmd c;
        char why[200];
        int r;

        if (nl != NULL) {
            *nl = '\0';
        }
        r = ico_remote_parse_line(line, &c, why, sizeof(why));
        if (r < 0) {
            refuse(c.id, line, why);
        } else if (r > 0) {
            if (c.id > s_seen) {
                s_seen = c.id;
            }
            queue_add(&c);
        }
        line = nl != NULL ? nl + 1 : NULL;
    }
}

typedef struct CmdFile {
    uint32_t id;
    char name[64];
} CmdFile;

static int id_cmp(const void *a, const void *b)
{
    const uint32_t x = ((const CmdFile *)a)->id, y = ((const CmdFile *)b)->id;
    return x < y ? -1 : x > y;
}

static double part_since(uint32_t id, double now)
{
    int slot = -1;

    for (int i = 0; i < FILES_MAX; i++) {
        if (s_partId[i] == id) {
            return now - s_partMs[i];
        }
        if (s_partId[i] == 0 && slot < 0) {
            slot = i;
        }
    }
    if (slot >= 0) {
        s_partId[slot] = id;
        s_partMs[slot] = now;
    }
    return 0.0;
}

static void part_drop(uint32_t id)
{
    for (int i = 0; i < FILES_MAX; i++) {
        if (s_partId[i] == id) {
            s_partId[i] = 0;
        }
    }
}

/* the folder's command files, oldest id first */
static void poll_files(void)
{
    CmdFile files[FILES_MAX];
    uint32_t ids[FILES_MAX];
    int n = 0;
    DIR *d;
    struct dirent *e;
    const double now = now_ms();

    if (s_dir[0] == '\0' || (d = opendir(s_dir)) == NULL) {
        return;
    }
    while ((e = readdir(d)) != NULL && n < FILES_MAX) {
        const uint32_t id = ico_remote_file_id(e->d_name);
        if (id != 0 && strlen(e->d_name) < sizeof(files[0].name)) {
            files[n].id = id;
            snprintf(files[n].name, sizeof(files[n].name), "%s", e->d_name);
            n++;
        }
    }
    closedir(d);
    qsort(files, (size_t)n, sizeof(files[0]), id_cmp);
    for (int i = 0; i < n; i++) {
        ids[i] = files[i].id;
    }
    for (int i = 0; i < n; i++) {
        char path[ICO_PATH_MAX];
        const char *name = files[i].name;
        char *text;
        size_t len = 0;
        FILE *f;

        if (ico_path_join(path, sizeof(path), s_dir, name) != 0) {
            continue;
        }
        if (ids[i] <= s_seen) {
            /* taken already (its removal failed before): removed again */
            (void)ico_remove(path);
            continue;
        }
        if ((f = ico_fopen(path, "rb")) == NULL || (text = malloc(FILE_BYTES + 1)) == NULL) {
            if (f != NULL) {
                fclose(f);
            }
            continue;
        }
        len = fread(text, 1, FILE_BYTES, f);
        fclose(f);
        text[len] = '\0';
        if (!ico_remote_file_complete(text, len) && len < FILE_BYTES) {
            if (part_since(ids[i], now) < INCOMPLETE_MS) {
                free(text);
                continue; /* the host's write may not be done */
            }
            refuse(ids[i], name, "the file did not end in a newline within 5 s");
            if (ids[i] > s_seen) {
                s_seen = ids[i];
            }
            part_drop(ids[i]);
            (void)ico_remove(path);
            free(text);
            continue;
        }
        part_drop(ids[i]);
        if (ico_remove(path) != 0) {
            fprintf(stderr,
                    "window: remote: %s could not be removed (errno %d): taken once all "
                    "the same\n",
                    name, errno);
        }
        if (ids[i] > s_seen) {
            s_seen = ids[i];
        }
        take_text(text);
        free(text);
    }
}

/* the frame file of bench-file, read whole */
static void *read_frame(const char *name, size_t *len, char *why, size_t n)
{
    char path[ICO_PATH_MAX];
    unsigned long long size = 0;
    void *buf;
    FILE *f;

    if (ico_path_join(path, sizeof(path), s_dir, name) != 0 ||
        ico_path_kind(path, &size, NULL) != 0) {
        snprintf(why, n, "no file %s in the remote folder", name);
        return NULL;
    }
    if (size == 0 || size > (64ull << 20)) {
        snprintf(why, n, "%s is %llu bytes (1 .. 64 MB)", name, size);
        return NULL;
    }
    if ((buf = malloc((size_t)size)) == NULL || (f = ico_fopen(path, "rb")) == NULL) {
        snprintf(why, n, "%s could not be read (errno %d)", name, errno);
        free(buf);
        return NULL;
    }
    *len = fread(buf, 1, (size_t)size, f);
    fclose(f);
    if (*len != (size_t)size) {
        snprintf(why, n, "%s: %zu of %llu bytes read", name, *len, size);
        free(buf);
        return NULL;
    }
    return buf;
}

static void begin(const IcoRemoteCmd *c)
{
    char why[200];
    const unsigned tick = ico_host_main_ticks();

    memset(&s_cur, 0, sizeof(s_cur));
    s_cur.c = *c;
    s_cur.active = 1;
    s_cur.startMs = s_cur.lastMoveMs = now_ms();
    s_cur.startTick = s_cur.lastTick = tick;
    s_cur.pressStage = INT_MIN; /* no press yet: no screen seen at one */
    s_cur.pressLayout = INT_MIN;
    ico_d179_journey_init(&s_cur.j);
    fprintf(stderr, "window: remote: command %u (%s): begins at Main tick %u\n", c->id, c->text,
            tick);
    if (pad_verb(c->verb) && fingers_down() > 0) {
        remote_finish(
            "refused",
            "the remote's fingers are down (%d): a pad script would take the pad from them; "
            "lift them first (finger ID up, or release)",
            fingers_down());
        return;
    }
    switch (c->verb) {
    case ICO_RV_PING:
        remote_finish("done", "the remote is here (run %s)", s_run);
        break;
    case ICO_RV_IDLE:
        if (fingers_down() > 0) {
            /* the fingers keep the pad: a wait alone, no script */
            s_cur.idleWait = 1;
            s_cur.endTick = tick + 1u + c->ticks;
            break;
        }
        /* fall through */
    case ICO_RV_PRESS:
        if (press(c->verb == ICO_RV_PRESS ? c->buttons : 0u, c->ticks, &s_cur.endTick) != 0) {
            remote_finish("failed", "the pad script was refused");
        }
        break;
    case ICO_RV_HOLD:
        s_hold |= c->buttons;
        if (press(0u, 0u, &s_cur.endTick) != 0) {
            remote_finish("failed", "the pad script was refused");
        } else {
            remote_finish("done", "%s held from Main tick %u until release",
                          ico_remote_buttons_words(s_hold, why, sizeof(why)), s_cur.endTick);
        }
        break;
    case ICO_RV_STICK: {
        unsigned char st[4] = {128, 128, 128, 128};
        st[c->stick ? 2 : 0] = c->x;
        st[c->stick ? 3 : 1] = c->y;
        if (pad_script(0u, st, c->ticks, &s_cur.endTick) != 0) {
            remote_finish("failed", "the pad script was refused");
        }
        break;
    }
    case ICO_RV_RELEASE: {
        const int lifted = fingers_lift();
        s_hold = 0;
        ico_pad_script_clear();
        s_padRemote = 0;
        window_bench_remote_drives(0);
        if (lifted > 0) {
            remote_finish("done",
                          "the pad is the live controls' again (%d of the remote's fingers "
                          "lifted)",
                          lifted);
        } else {
            remote_finish("done", "the pad is the live controls' again");
        }
        break;
    }
    case ICO_RV_FINGER:
        finger_begin(c);
        break;
    case ICO_RV_DRAG:
        drag_begin(c);
        break;
    case ICO_RV_SKIP_OPENING:
        ico_opt_set_skip_opening(1);
        remote_finish(
            "done", "Skip the opening on for this process alone (not written to the settings): the "
                    "boot reads it at its start, so it applied only if its file was in the folder "
                    "before the start");
        break;
    case ICO_RV_STATE_LOAD:
    case ICO_RV_STATE_SAVE:
        if (!ico_state_available()) {
            remote_finish("failed", "save states are off: %s", ico_state_off_reason());
            break;
        }
        if (c->verb == ICO_RV_STATE_SAVE && !ico_state_can_save_here()) {
            remote_finish("refused", "a state is saved on the pause menu alone (pause first)");
            break;
        }
        hook_state_done();
        s_cur.stateWait = 1;
        (c->verb == ICO_RV_STATE_LOAD ? ico_state_request_load : ico_state_request_save)(c->slot);
        break;
    case ICO_RV_BENCH_KEEP:
        if (window_bench_keep_now(c->kind, why, sizeof(why))) {
            remote_finish("done", "frame %u as %s: %s", rd_frame_number(),
                          ico_remote_kind_name(c->kind), why);
        } else {
            remote_finish("failed", "%s", why);
        }
        break;
    case ICO_RV_BENCH_FILE: {
        size_t len = 0;
        void *buf = read_frame(c->name, &len, why, sizeof(why));
        if (buf == NULL) {
            remote_finish("failed", "%s", why);
        } else if (window_bench_keep_bytes(c->kind, buf, len, why, sizeof(why))) {
            remote_finish("done", "%s (%zu bytes) as %s: %s", c->name, len,
                          ico_remote_kind_name(c->kind), why);
        } else {
            remote_finish("failed", "%s", why);
        }
        break;
    }
    case ICO_RV_BENCH_RUN: {
        WindowBenchReport rep;
        if (!window_bench_run_rows(c->rows[0] ? &c->rowSel : NULL)) {
            remote_finish("failed",
                          "no frame held for the bench (bench-keep or bench-file first), or "
                          "the bench is off or running");
            break;
        }
        window_bench_report(&rep);
        remote_finish("done",
                      "the bench ended (%s): %d of %d frames, %d rows (rows chosen: %s); "
                      "manifest.txt written",
                      rep.ended, rep.framesRun, rep.frames, rep.rows, rep.rowsChosen);
        break;
    }
    case ICO_RV_BENCH_SAVE:
    case ICO_RV_FRAME_SAVE: {
        /* the frames a later bench-file times: <files>/remote/frames/ */
        char dir[ICO_PATH_MAX];
        if (ico_path_join(dir, sizeof(dir), s_dir, "frames") != 0 || ico_make_dir(dir) != 0) {
            remote_finish("failed", "no frames folder under %s (errno %d)", s_dir, errno);
            break;
        }
        if (c->verb == ICO_RV_BENCH_SAVE) {
            if (window_bench_save_to(dir, why, sizeof(why)) < 0) {
                remote_finish("failed", "%s", why);
            } else {
                remote_finish("done", "%s", why);
            }
            break;
        }
        void *buf = NULL;
        size_t len = 0;
        uint32_t dumped = 0;
        const uint32_t newest = rd_frame_number();
        if (!rd_frame_retained(newest) ||
            !rd_dump_retained_frame_mem(newest, &buf, &len, &dumped) || buf == NULL) {
            free(buf);
            remote_finish("failed", "the renderer no longer holds frame %u or could not copy it",
                          newest);
            break;
        }
        if (ico_remote_write_atomic(dir, c->name, (const char *)buf, len, why, sizeof(why)) != 0) {
            remote_finish("failed", "%s", why);
        } else {
            remote_finish("done", "frame %u (stage %d, screen %d, %zu bytes) written to frames/%s",
                          dumped, stage_no, current_layout_id, len, c->name);
        }
        free(buf);
        break;
    }
    case ICO_RV_HELD_AT:
        if (window_held_at(c->list, why, sizeof(why))) {
            remote_finish("done", "%s", why);
        } else {
            remote_finish("failed", "%s", why);
        }
        break;
    case ICO_RV_HELD_WORST:
        (void)window_held_worst(why, sizeof(why));
        remote_finish("done", "%s", why);
        break;
    case ICO_RV_HELD_SAVE: {
        char dir[ICO_PATH_MAX];
        if (ico_path_join(dir, sizeof(dir), s_dir, "frames") != 0 || ico_make_dir(dir) != 0) {
            remote_finish("failed", "no frames folder under %s (errno %d)", s_dir, errno);
        } else if (window_held_save(dir, why, sizeof(why)) < 0) {
            remote_finish("failed", "%s", why);
        } else {
            remote_finish("done", "%s", why);
        }
        break;
    }
    case ICO_RV_GRAPHICS_API:
        /* the Graphics page's own path: the row's value, then Apply (or
           its Keep, its Revert), so the countdown, the trial and the box
           are the player's (settings.h ui_settings_graphics_remote) */
        if ((strcmp(c->name, "keep") == 0 || strcmp(c->name, "revert") == 0) &&
            window_gfx_trial_pending()) {
            /* after a restart, before the countdown exists: held (step) */
            fprintf(stderr,
                    "window: remote: command %u (%s): held until the trial's countdown "
                    "exists (now %s)\n",
                    c->id, c->text, window_gfx_trial_word());
            s_cur.gfxHold = 1;
        } else if (ui_settings_graphics_remote(c->name, why, (unsigned)sizeof(why)) != 0) {
            remote_finish("refused", "%s", why);
        } else if (strcmp(c->name, "keep") == 0) {
            remote_finish("done", "%s; the settings written: %s", why,
                          ico_config_save() == 0 ? "yes" : "no (the log says why)");
        } else {
            fprintf(stderr, "window: remote: command %u (%s): %s\n", c->id, c->text, why);
            s_cur.gfxWait = 1;
        }
        break;
    case ICO_RV_BLIND_AB: {
        /* the blind test (window_blind.h): runs on from the pump */
        char res[300];
        const int r = window_blind_command(c, res, sizeof(res));
        remote_finish(r == 0 ? "done" : "failed", "%s", res);
        break;
    }
    case ICO_RV_ASAN_CHECK:
#if WR_ASAN
        if (strcmp(c->name, "arena") == 0) {
            int marks;
            fprintf(stderr,
                    "window: remote: command %u (%s): a 24-byte block of the game's allocator "
                    "read one byte past its end and again after its release; the sanitizer's "
                    "reports go to files/asan/asan.<pid>\n",
                    c->id, c->text);
            fflush(stderr);
            marks = asan_check_arena();
            if (marks < 0) {
                remote_finish("failed", "no block from the game's allocator (the game's memory is "
                                        "not set up yet)");
            } else if ((marks & 1) == 0) {
                remote_finish("failed", "the byte past the block was not poisoned: the game's "
                                        "blocks are not marked in this build");
            } else {
                /* only with halt_on_error=0 */
                remote_finish("done",
                              "read past the block and the run went on (halt_on_error=0); "
                              "the released block was %s",
                              (marks & 2) ? "poisoned too"
                                          : "not poisoned (ICO_HEAP_ASAN_FREE is "
                                            "not 1)");
            }
            break;
        }
        fprintf(stderr,
                "window: remote: command %u (%s): a 16-byte block written one byte past its "
                "end; the sanitizer's report goes to files/asan/asan.<pid>\n",
                c->id, c->text);
        fflush(stderr);
        if (!asan_check_heap()) {
            remote_finish("failed", "the byte past the block was not poisoned: the heap is not the "
                                    "sanitizer's");
        } else {
            /* only with halt_on_error=0 (the wrap script's options file) */
            remote_finish("done",
                          "written past the block and the run went on (halt_on_error=0): the "
                          "report is in files/asan/asan.<pid>");
        }
#else
        remote_finish("refused", "asan-check runs in the AddressSanitizer build alone");
#endif
        break;
    case ICO_RV_SNAP:
        report_picture_arm();
        remote_finish("done",
                      "the bug report's picture armed: its dump follows in about 3 s (logs)");
        break;
    default:
        break; /* the helpers run from the pump */
    }
}

/* the title's own presses (the journey of issue 179's test build, decided
   from the layout in play): the button word, 0 none */
static int menu_press(int goal, const char **words)
{
    const IcoRegionInfo *r = ico_region_cur();
    IcoD179Layouts l;

    memset(&l, 0, sizeof(l));
    l.stageTitle = r->stage_title;
    l.layoutScene = r->layout_scene;
    l.layoutTitleContinue = r->layout_title_continue;
    l.layoutTitleNew = r->layout_title_new;
    l.layoutVibe = r->layout_vibe;
    l.layoutLoadFiles = r->layout_load_files;
    l.layoutPause = r->layout_pause;
    l.layoutMcFiles = r->layout_mc_files;
    l.layoutLoad = r->layout_load;
    l.layoutNewGame = ui_new_game_screen_layout();
    l.layoutQuit = ui_quit_screen_layout();
    l.settingsOpen = ui_settings_covers_title();
    l.itemContinue = r->row_title_continue;
    l.itemNew = r->row_title_new;
    l.padConfirm = r->pad_confirm;
    l.padBack = r->pad_back;
    l.inputReady = ui_mouse_d179_menu(&l.menuItem);
    if (goal == ICO_RV_TITLE &&
        (current_layout_id == l.layoutVibe ||
         (l.layoutNewGame >= 0 && current_layout_id == l.layoutNewGame) ||
         current_layout_id == l.layoutLoadFiles || current_layout_id == l.layoutMcFiles ||
         current_layout_id == l.layoutLoad || l.settingsOpen ||
         (l.layoutQuit >= 0 && current_layout_id == l.layoutQuit))) {
        *words = "a screen past the title menu: back";
        return l.inputReady == 0 ? 0 : l.padBack;
    }
    return ico_d179_journey_press(&s_cur.j, &l, stage_no, current_layout_id, -1,
                                  ICO_D179_J_TITLE_KEPT, now_ms(), words);
}

static void helper_step(void)
{
    IcoRemoteSeen s;
    const char *why = NULL;
    const unsigned tick = ico_host_main_ticks();
    int r, word = 0;

    seen_now(&s);
    r = ico_remote_go(s_cur.c.verb, &s, &why);
    if (r == ICO_RG_DONE && s_cur.pressEnd != 0 && tick <= s_cur.pressEnd) {
        return; /* done once the last press is off the pad */
    }
    if (r == ICO_RG_DONE) {
        remote_finish("done", "%s (stage %d, screen %d)", why, stage_no, current_layout_id);
        return;
    }
    if (r == ICO_RG_FAILED) {
        remote_finish("failed", "%s (stage %d, screen %d)", why, stage_no, current_layout_id);
        return;
    }
    if (tick - s_cur.startTick > s_cur.c.ticks || now_ms() - s_cur.startMs > HELPER_WALL_MS) {
        remote_finish("failed", "not reached in %u Main ticks (%.0f s): %s (stage %d, screen %d)",
                      tick - s_cur.startTick, (now_ms() - s_cur.startMs) / 1000.0, why, stage_no,
                      current_layout_id);
        return;
    }
    if (s_cur.pressEnd != 0) {
        /* the last press still on the pad, then its screen's change or the
           gap before the next */
        if (tick <= s_cur.pressEnd) {
            return;
        }
        if (stage_no == s_cur.pressStage && current_layout_id == s_cur.pressLayout &&
            tick < s_cur.pressEnd + ICO_REMOTE_PRESS_GAP) {
            return;
        }
    }
    if (r == ICO_RG_START) {
        word = 0x0800;
    } else if (r == ICO_RG_MENU) {
        word = menu_press(s_cur.c.verb, &why);
    }
    if (word == 0) {
        return;
    }
    if (press((unsigned)word, PRESS_TICKS, &s_cur.pressEnd) != 0) {
        remote_finish("failed", "the pad script was refused");
        return;
    }
    s_cur.pressStage = stage_no;
    s_cur.pressLayout = current_layout_id;
    fprintf(stderr,
            "window: remote: command %u (%s): pressed %#x at Main tick %u (stage %d, "
            "screen %d): %s\n",
            s_cur.c.id, s_cur.c.text, (unsigned)word, tick, stage_no, current_layout_id,
            why != NULL ? why : "");
}

static void step(void)
{
    const unsigned tick = ico_host_main_ticks();
    const double now = now_ms();

    if (!s_cur.active) {
        if (s_qN == 0) {
            return;
        }
        {
            const IcoRemoteCmd c = s_queue[s_qHead];
            s_qHead = (s_qHead + 1) % QUEUE_MAX;
            s_qN--;
            begin(&c);
        }
        if (!s_cur.active) {
            return;
        }
    }
    if (tick != s_cur.lastTick) {
        s_cur.lastTick = tick;
        s_cur.lastMoveMs = now;
    }
    switch (s_cur.c.verb) {
    case ICO_RV_FINGER:
        finger_step(tick);
        if (!s_cur.active) {
            return;
        }
        break;
    case ICO_RV_DRAG:
        drag_step(tick);
        if (!s_cur.active) {
            return;
        }
        break;
    case ICO_RV_IDLE:
        if (s_cur.idleWait) {
            if (tick >= s_cur.endTick) {
                char stick[256];
                stick_words(stick, sizeof(stick));
                remote_finish("done", "%s; %u Main ticks waited with the remote's fingers down",
                              stick, s_cur.c.ticks);
                return;
            }
            break;
        }
        /* fall through */
    case ICO_RV_PRESS:
    case ICO_RV_STICK:
        if (tick > s_cur.endTick) {
            remote_finish("done", "Main ticks %u to %u", s_cur.endTick - s_cur.c.ticks,
                          s_cur.endTick - 1u);
            return;
        }
        break;
    case ICO_RV_TITLE:
    case ICO_RV_PLAY:
    case ICO_RV_NEW_GAME:
    case ICO_RV_SKIP:
    case ICO_RV_PAUSE:
    case ICO_RV_UNPAUSE:
        helper_step();
        if (!s_cur.active) {
            return;
        }
        break;
    case ICO_RV_GRAPHICS_API:
        if (s_cur.gfxHold) {
            if (window_gfx_trial_pending()) {
                if (now - s_cur.startMs > GRAPHICS_WAIT_MS) {
                    remote_finish("failed", "no keep countdown in %.0f s (the trial at %s)",
                                  GRAPHICS_WAIT_MS / 1000.0, window_gfx_trial_word());
                }
                return;
            }
            char why[200];
            s_cur.gfxHold = 0;
            if (ui_settings_graphics_remote(s_cur.c.name, why, (unsigned)sizeof(why)) != 0) {
                remote_finish("refused", "%s", why);
            } else if (strcmp(s_cur.c.name, "keep") == 0) {
                remote_finish("done", "%s after %.1f s held; the settings written: %s", why,
                              (now - s_cur.startMs) / 1000.0,
                              ico_config_save() == 0 ? "yes" : "no (the log says why)");
            } else {
                s_cur.gfxWait = 1;
            }
            return;
        }
        if (s_cur.gfxWait) {
            const int st = ui_settings_graphics_remote_state();
            if (st == UI_GFX_SWITCH_DONE && strcmp(s_cur.c.name, "revert") != 0) {
                remote_finish(
                    "done",
                    "on trial on %s after %.1f s: graphics-api keep or graphics-api revert "
                    "(the 10 s countdown, or a tap or button first after a switch over 10 s)",
                    rhi_backend_kind_name(rhi_backend()), (now - s_cur.startMs) / 1000.0);
            } else if (st == UI_GFX_SWITCH_FAILED) {
                remote_finish(strcmp(s_cur.c.name, "revert") == 0 ? "done" : "failed",
                              "running %s after %.1f s (the window's lines say how)",
                              rhi_backend_kind_name(rhi_backend()), (now - s_cur.startMs) / 1000.0);
            } else if (now - s_cur.startMs > GRAPHICS_WAIT_MS) {
                remote_finish("failed", "the switch had no result in %.0f s",
                              GRAPHICS_WAIT_MS / 1000.0);
            }
        }
        return; /* the switch holds the Main tick: not a standstill */
    case ICO_RV_STATE_LOAD:
    case ICO_RV_STATE_SAVE:
        if (s_cur.stateWait && now - s_cur.startMs > STATE_WAIT_MS) {
            remote_finish("failed", "no result from the save states in %.0f s",
                          STATE_WAIT_MS / 1000.0);
        }
        return; /* a load moves the tick back: not a standstill */
    default:
        break;
    }
    if (now - s_cur.lastMoveMs > STILL_MS) {
        remote_finish("failed", "the Main tick stood still at %u for %.0f s", tick,
                      (now - s_cur.lastMoveMs) / 1000.0);
    }
}

/* ------------------------------------------------------------ the status */

static void battery_read(double now)
{
    FILE *f;
    long tenths;

    if (now - s_lastBatteryMs < ICO_REMOTE_EVERY_MS && s_lastBatteryMs > 0.0) {
        return;
    }
    s_lastBatteryMs = now;
    f = fopen("/sys/class/power_supply/battery/temp", "r");
    if (f == NULL) {
        snprintf(s_batteryWhy, sizeof(s_batteryWhy), "the battery's temp not readable (errno %d)",
                 errno);
        s_batteryC = -1000.0;
        return;
    }
    if (fscanf(f, "%ld", &tenths) == 1) {
        s_batteryC = (double)tenths / 10.0;
    } else {
        snprintf(s_batteryWhy, sizeof(s_batteryWhy), "the battery's temp held no number");
        s_batteryC = -1000.0;
    }
    fclose(f);
}

/* a path under the files folder as the host names it ("logs/x"), else whole */
static void files_rel(char *out, size_t n, const char *dir, const char *name)
{
    const size_t fl = strlen(s_files);
    if (fl > 0 && strncmp(dir, s_files, fl) == 0 && (dir[fl] == '/' || dir[fl] == '\0')) {
        snprintf(out, n, "%s%s%s", dir[fl] == '/' ? dir + fl + 1 : "", dir[fl] == '/' ? "/" : "",
                 name);
    } else {
        snprintf(out, n, "%s/%s", dir, name);
    }
}

/* the kept frames: "<kind>@<stage>#<frame>:<held|run>" joined by ',' */
static void bench_list(const WindowBenchReport *rep, char *out, size_t n)
{
    size_t at = 0;

    out[0] = '\0';
    for (int i = 0; i < rep->nList && at + 1 < n; i++) {
        const int w = snprintf(out + at, n - at, "%s%s@%d#%u:%s", i ? "," : "",
                               ico_remote_kind_name(rep->list[i].kind), rep->list[i].stage,
                               rep->list[i].number, rep->list[i].held ? "held" : "run");
        if (w < 0 || (size_t)w >= n - at) {
            break;
        }
        at += (size_t)w;
    }
}

static void manifest_write(const WindowBenchReport *rep)
{
    IcoRemoteManifest m;
    char logs[ICO_PATH_MAX], text[4096], why[160];
    size_t len;

    memset(&m, 0, sizeof(m));
    snprintf(m.run, sizeof(m.run), "%s", s_run);
    m.benchRun = rep->runs;
    snprintf(m.where, sizeof(m.where), "%s", rep->where);
    snprintf(m.ended, sizeof(m.ended), "%s", rep->ended);
    m.frames = rep->frames;
    m.framesRun = rep->framesRun;
    m.rows = rep->rows;
    m.variants = rep->variants;
    m.ran = rep->ran;
    m.picCompared = rep->picCompared;
    m.picDiffering = rep->picDiffering;
    m.seconds = rep->seconds;
    m.held = rep->held;
    bench_list(rep, m.list, sizeof(m.list));
    if (ico_host_logs_dir(logs, sizeof(logs)) == 0) {
        files_rel(m.file[m.nFiles++], sizeof(m.file[0]), logs, "ico-pc.log");
        if (rep->csv[0] != '\0') {
            files_rel(m.file[m.nFiles++], sizeof(m.file[0]), logs, rep->csv);
        }
        for (int i = 0; i < rep->zips && m.nFiles < ICO_REMOTE_FILES; i++) {
            files_rel(m.file[m.nFiles++], sizeof(m.file[0]), logs, rep->zip[i]);
        }
    }
    len = ico_remote_manifest_text(&m, text, sizeof(text));
    if (ico_remote_write_atomic(s_dir, ICO_REMOTE_MANIFEST_FILE, text, len, why, sizeof(why)) !=
        0) {
        fprintf(stderr, "window: remote: the manifest could not be written: %s\n", why);
        return;
    }
    fprintf(stderr,
            "window: remote: manifest.txt written for bench run %d (%s): %d files, %d rows, %d "
            "of %d frames timed\n",
            m.benchRun, m.ended, m.nFiles, m.rows, m.framesRun, m.frames);
    {
        char line[256];
        snprintf(line, sizeof(line), "manifest bench_run=%d rows=%d frames_timed=%d files=%d",
                 m.benchRun, m.rows, m.framesRun, m.nFiles);
        logcat(line);
    }
}

static void status_fill(IcoRemoteStatus *s)
{
    IcoRemoteSeen g;
    WindowBenchReport rep;
    ThermalSample ts;

    memset(s, 0, sizeof(*s));
    snprintf(s->version, sizeof(s->version), "%s",
             ICO_VERSION_LABEL[0] ? ICO_VERSION_LABEL : "development build");
    snprintf(s->commit, sizeof(s->commit), "%s", ICO_BUILD_COMMIT);
    snprintf(s->run, sizeof(s->run), "%s", s_run);
    s->uptime = ico_diag_uptime();
    seen_now(&g);
    snprintf(s->stage, sizeof(s->stage), "%s", stage_word(&g));
    snprintf(s->trial, sizeof(s->trial), "%s", window_gfx_trial_word());
    s->stageNo = stage_no;
    s->layout = current_layout_id;
    s->control = g.control;
    s->firstRoom = stage_no == ico_region_stage(ICO_BENCH_STAGE_ROOM3);
    s->pauseMenu = g.pauseLayout;
    s->scene = g.sceneLayout || g.movie;
    s->movie = g.movie;
    s->mainTick = ico_host_main_ticks();
    s->vsync = ico_host_vsync_count();
    s->pictures = s_pictures;
    s->fps = s_fps;
    s->gpuMs = s_gpuMs;
    s->thermal = -1;
    s->headroom = -1.0;
    if (window_thermal_now(&ts)) {
        s->thermal = ts.status >= 0 && ts.status <= 6 ? ts.status : -1;
        s->headroom = ts.headroom;
    }
    s->batteryC = s_batteryC;
    snprintf(s->batteryWhy, sizeof(s->batteryWhy), "%s", s_batteryWhy);
    {
        /* the remote and the bench first, then the renderer's rc paths */
        window_bench_report(&rep);
        snprintf(s->path[0].name, sizeof(s->path[0].name), "remote");
        snprintf(s->path[0].state, sizeof(s->path[0].state), "%s",
                 s_off ? "off (issue 179's test build drives the game)" : "on");
        snprintf(s->path[1].name, sizeof(s->path[1].name), "bench");
        snprintf(s->path[1].state, sizeof(s->path[1].state), "%s", rep.on ? "on" : "off");
        s->nPaths = 2;
        for (int i = 0; i < RD_RC_PATHS && s->nPaths < ICO_REMOTE_PATHS; i++) {
            IcoRemotePath *p = &s->path[s->nPaths];
            if (rd_rc_path(i, p->name, sizeof(p->name), p->state, sizeof(p->state)) == 0) {
                s->nPaths++;
            }
        }
    }
    snprintf(s->bench, sizeof(s->bench), "%s",
             !rep.on        ? "off"
             : rep.running  ? "running"
             : rep.runs > 0 ? "ended"
                            : "idle");
    s->benchKept = rep.kept;
    s->benchHeld = rep.held;
    s->benchRuns = rep.runs;
    bench_list(&rep, s->benchList, sizeof(s->benchList));
    snprintf(s->benchEnded, sizeof(s->benchEnded), "%s", rep.ended);
    if (rep.running) {
        snprintf(s->benchText, sizeof(s->benchText), "%s", rep.text);
        (void)ico_remote_bench_words(rep.text, s);
    }
    s->padRemote = s_padRemote;
    {
        IcoRemoteTouchNow t;
        IcoCameraGiven g;

        ico_input_sdl_remote_touch_now(&t);
        s->touchDevice = t.device;
        s->touchFingers = t.fingers;
        s->touchRemote = t.remote;
        s->touchShown = t.shown;
        s->touchActs = t.acts;
        s->touchEditor = t.editing;
        (void)touch_holds(&t, s->touchHolds, sizeof(s->touchHolds));
        ico_input_camera_given(&g);
        s->camFrom = g.from;
        s->camRx = g.rx;
        s->camRy = g.ry;
        s->camPushedRx = g.pushedRx;
        s->camPushedRy = g.pushedRy;
        s->camTurned = g.turned;
        s->camMirror = g.mirror;
        s->camReads = g.reads;
    }
    s->cmdSeen = s_seen;
    s->cmdQueued = s_qN;
    s->cmdRun = s_cur.active ? s_cur.c.id : 0u;
    snprintf(s->cmdRunVerb, sizeof(s->cmdRunVerb), "%s",
             s_cur.active ? ico_remote_verb_name(s_cur.c.verb) : "");
    s->cmdLast = s_lastId;
    snprintf(s->cmdLastVerb, sizeof(s->cmdLastVerb), "%s", s_lastVerb);
    snprintf(s->cmdLastState, sizeof(s->cmdLastState), "%s", s_lastState);
    snprintf(s->cmdLastResult, sizeof(s->cmdLastResult), "%s", s_lastResult);
    s->ready = !s_cur.active && s_qN == 0 && !rep.running;
    snprintf(s->load, sizeof(s->load), "%s", s_load);
    s->loadTick = s_loadTick;
    window_held_status(s->heldMode, sizeof(s->heldMode), s->heldWorst, sizeof(s->heldWorst),
                       s->heldAt, sizeof(s->heldAt), &s->heldFrames, &s->heldMb);
}

static void status_tick(int force)
{
    IcoRemoteStatus s;
    char text[ICO_REMOTE_STATUS_MAX], why[160];
    const double now = now_ms();
    size_t len;
    int changed;

    battery_read(now);
    status_fill(&s);
    changed = s_seq == 0 || ico_remote_status_changed(&s, &s_last);
    if (!force && !changed && now - s_lastWriteMs < ICO_REMOTE_EVERY_MS) {
        return;
    }
    s.seq = ++s_seq;
    len = ico_remote_status_text(&s, text, sizeof(text));
    if (ico_remote_write_atomic(s_dir, ICO_REMOTE_STATUS_FILE, text, len, why, sizeof(why)) != 0) {
        if (s_writeFailSaid++ < 8) {
            fprintf(stderr, "window: remote: the status could not be written: %s\n", why);
        }
    }
    s_lastWriteMs = now;
    if (changed) {
        char line[512];
        (void)ico_remote_status_line(&s, line, sizeof(line));
        logcat(line);
    }
    s_last = s;
}

/* ------------------------------------------------------------ the calls */

void window_remote_env_early(void)
{
    char files[ICO_PATH_MAX], dir[ICO_PATH_MAX], path[ICO_PATH_MAX], text[2048];
    if (ico_android_files_dir(files, sizeof(files)) != 0 ||
        ico_path_join(dir, sizeof(dir), files, "remote") != 0 ||
        ico_path_join(path, sizeof(path), dir, "env.txt") != 0) {
        return;
    }
    FILE *f = ico_fopen(path, "rb");
    if (f == NULL) {
        return; /* the usual start: no switch asked */
    }
    const size_t k = fread(text, 1, sizeof(text) - 1, f);
    text[k] = '\0';
    fclose(f);
    /* removed before anything is applied: a start that ends inside the
       renderer's set-up does not take the switches again */
    const int removed = remove(path) == 0;
    int taken = 0, refused = 0;
    for (char *line = text; *line != '\0';) {
        char *end = line + strcspn(line, "\n");
        const char keep = *end;
        *end = '\0';
        char name[ICO_REMOTE_ENV_MAX], value[ICO_REMOTE_ENV_MAX], why[160];
        const int r = ico_remote_env_line(line, name, value, why, sizeof(why));
        if (r > 0) {
            const char *before = getenv(name);
            fprintf(stderr,
                    "window: remote: switch %s=%s for this start, from remote/env.txt (a release "
                    "candidate's measurement; %s)\n",
                    name, value,
                    before != NULL ? "over the value the start had" : "not set before");
            (void)setenv(name, value, 1);
            taken++;
        } else if (r < 0) {
            fprintf(stderr, "window: remote: remote/env.txt: a line refused: %s\n", why);
            refused++;
        }
        line = keep != '\0' ? end + 1 : end;
    }
    fprintf(stderr,
            "window: remote: remote/env.txt: %d switch%s taken, %d refused; the file %s (the "
            "next start is without them)\n",
            taken, taken == 1 ? "" : "es", refused, removed ? "removed" : "NOT removed");
}

void window_remote_start(void)
{
    const time_t t = time(NULL);
    const struct tm *tm = localtime(&t);
    char stamp[24];

    if (s_started) {
        return;
    }
    s_started = 1;
#if ICO_DIAG179
    s_off = 1;
#endif
    if (tm == NULL || strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", tm) == 0) {
        snprintf(stamp, sizeof(stamp), "unknown");
    }
    snprintf(s_run, sizeof(s_run), "%s-%d", stamp, (int)getpid());
    if (ico_android_files_dir(s_files, sizeof(s_files)) != 0 ||
        ico_path_join(s_dir, sizeof(s_dir), s_files, "remote") != 0) {
        s_dir[0] = '\0';
        fprintf(stderr, "window: remote: off: no files folder\n");
        return;
    }
    if (ico_mkdir(s_dir) != 0 && errno != EEXIST) {
        fprintf(stderr, "window: remote: off: %s could not be made (errno %d)\n", s_dir, errno);
        s_dir[0] = '\0';
        return;
    }
    fprintf(stderr,
            "window: remote: on (a release candidate): run %s; commands from %s/cmd-<id>.txt "
            "(adb alone writes there), the status in status.txt (rewritten at each change and "
            "every second), a bench's files in manifest.txt, the changes in the system log "
            "under %s%s\n",
            s_run, s_dir, ICO_REMOTE_LOG_TAG,
            s_off ? "; commands refused but ping and quit: issue 179's test build drives the game"
                  : "");
    /* the commands left before the start (skip-opening must come before
       the boot reads it): taken now, run from the first pump */
    poll_files();
    for (int i = 0; i < s_qN; i++) {
        IcoRemoteCmd *c = &s_queue[(s_qHead + i) % QUEUE_MAX];
        if (c->verb == ICO_RV_SKIP_OPENING) {
            ico_opt_set_skip_opening(1);
            fprintf(stderr, "window: remote: command %u (skip-opening): taken before the boot\n",
                    c->id);
        }
    }
    s_secStart = now_ms();
    status_tick(1);
}

void window_remote_picture(const struct RdPerfRecord *r)
{
    const double now = now_ms();

    if (s_dir[0] == '\0') {
        return;
    }
    s_pictures++;
    window_blind_picture(r->presented);
    if (r->presented) {
        s_secPresented++;
        if (r->gpuValid) {
            s_secGpuSum += r->gpuMs;
            s_secGpuN++;
        }
    }
    if (now - s_secStart >= 1000.0) {
        s_fps = (double)s_secPresented * 1000.0 / (now - s_secStart);
        s_gpuMs = s_secGpuN > 0 ? s_secGpuSum / (double)s_secGpuN : -1.0;
        s_secStart = now;
        s_secPresented = s_secGpuN = 0;
        s_secGpuSum = 0.0;
    }
}

void window_remote_pump(void)
{
    const double now = now_ms();
    WindowBenchReport rep;

    if (s_dir[0] == '\0') {
        return;
    }
    if (now - s_lastPollMs >= POLL_MS) {
        s_lastPollMs = now;
        poll_files();
    }
    step();
    window_blind_pump();
    /* a bench run that ended: its manifest */
    window_bench_report(&rep);
    if (rep.runs != s_benchRunsSeen) {
        s_benchRunsSeen = rep.runs;
        manifest_write(&rep);
    }
    status_tick(0);
}

void window_remote_bench_tick(void)
{
    const double now = now_ms();

    if (s_dir[0] == '\0') {
        return;
    }
    if (now - s_lastPollMs >= POLL_MS * 5.0) {
        /* bench-stop and quit are taken at once (at_once); the rest wait
           in the queue for the pump */
        s_lastPollMs = now;
        poll_files();
    }
    status_tick(0);
}
#endif
