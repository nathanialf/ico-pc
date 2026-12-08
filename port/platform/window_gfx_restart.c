/*
 * port/platform/window_gfx_restart.c
 *
 * Android's renderer switch by a restart of the app: the marker file, the
 * switch's state, the restart, and the trial start's return to the moment
 * with the "Keep these settings?" countdown (window_gfx_restart.h,
 * gfx_trial.h).  Compiled on every window build; the restart itself is
 * Android's alone (a desktop switches in the process: window_switch.c).
 */
#include "window_gfx_restart.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../core/region.h"
#include "../game/options.h"     /* ico_opt_set_skip_opening: in memory alone */
#include "../game/state_rules.h" /* ico_state_can_save_here, ico_state_result_text */
#include "config.h"
#include "diag_host.h"
#include "gfx_trial.h"
#include "gl_switch_rule.h"
#include "host_config.h" /* ico_host_logs_dir, ico_path_join, ICO_PATH_MAX */
#include "host_fs.h"
#include "last_run.h"
#include "popup.h"
#include "settings.h"
#include "state.h"
#include "strings.h"
#include "trace_host.h"    /* ico_host_main_ticks */
#include "window_switch.h" /* ico_window_switch_running */
#ifdef __ANDROID__
#include "android/host_android.h"
#endif

extern int stage_no;
extern int current_layout_id;
extern int mpegPlay;
extern int data_loading;

/* the restart's own time to come (the Java side ends the process moments
   after it is asked) before the switch is given up as failed */
#define GFX_RESTART_WAIT_MS 10000u
/* the start's wait for the restart, polled (no window to pump yet) */
#define GFX_RESTART_POLL_MS 100u
/* the trial start's load of the moment at the title: tried again after a
   refusal that passes (the disc busy) every this many ms, at most so many */
#define GFX_LOAD_RETRY_MS 1000u
#define GFX_LOAD_TRIES 30

/* the switch under way (Apply, Revert or the countdown's end) */
enum { RS_IDLE = 0, RS_SAVING, RS_RESTART, RS_WAITING, RS_DONE };

static struct {
    int step;   /* RS_* */
    int result; /* UI_GFX_SWITCH_* for the page */
    GfxTrial t; /* the marker this switch writes */
    Uint64 t0;  /* RS_WAITING: when the restart was asked */
    int owned;  /* the page's switch is this one's until its answer is taken */
    int hooked; /* the state's completion callback chained */
    IcoStateDoneFn prevDone;
    void *prevUser;
} s_rs;

/* the trial this start runs under (the marker read at the start) */
static struct {
    GfxTrial t;      /* as written now (STARTING, ON_TRIAL), NONE when deleted */
    GfxTrial read;   /* as read at the start: the decision's names point here */
    GfxTrialStart d; /* the start's decision */
    char failed[16], kept[16];
    int boxDue;  /* the failed popup, at the first pump */
    int loadDue; /* the moment to load at the title */
    int loadAsked, loadTries, loaded;
    Uint64 loadAt; /* the next try */
    Uint64 loadedAt;
    int promptDue;  /* the countdown once the page is up */
    int loadGo;     /* the way to the countdown asked for the load (GFX_RESUME_LOAD) */
    int loadFailed; /* the load ended otherwise: the title's Options instead */
    GfxResume rs;   /* the way to the countdown (gfx_trial.h) */
} s_tr;

static void hook_state_done(void);

/* --- files --------------------------------------------------------------- */

static int marker_path(char *out, size_t n)
{
    char logs[ICO_PATH_MAX];

    return ico_host_logs_dir(logs, sizeof(logs)) == 0 &&
                   ico_path_join(out, n, logs, GFX_TRIAL_FILE) == 0
               ? 0
               : -1;
}

#ifdef __ANDROID__ /* the marker is read on Android alone (desktops switch in the process) */
static int marker_read(GfxTrial *t)
{
    char path[ICO_PATH_MAX + 32], text[GFX_TRIAL_TEXT];
    FILE *f;
    size_t got;

    memset(t, 0, sizeof(*t));
    if (marker_path(path, sizeof(path)) != 0 || (f = ico_fopen(path, "rb")) == NULL) {
        return -1;
    }
    got = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[got] = '\0';
    if (gfx_trial_parse(text, t) != 0) {
        fprintf(stderr,
                "window: renderer trial: %s is not a marker this version reads; "
                "removed\n",
                path);
        (void)ico_remove(path);
        return -1;
    }
    return 0;
}
#endif

/* written whole and moved over the old one, onto the disk before the
   restart (the process ends without its exit handlers) */
static int marker_write(const GfxTrial *t)
{
    char path[ICO_PATH_MAX + 32], tmp[ICO_PATH_MAX + 40], text[GFX_TRIAL_TEXT];
    FILE *f;
    int ok;

    if (marker_path(path, sizeof(path)) != 0 || gfx_trial_format(t, text, sizeof(text)) != 0) {
        return -1;
    }
    snprintf(tmp, sizeof(tmp), "%s.new", path);
    if ((f = ico_fopen(tmp, "wb")) == NULL) {
        return -1;
    }
    ok = fwrite(text, 1, strlen(text), f) == strlen(text);
    ok = ico_fsync(f) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    if (!ok || ico_rename_replace(tmp, path) != 0) {
        (void)ico_remove(tmp);
        return -1;
    }
    fprintf(stderr, "window: renderer trial: marker %s (from %s to %s, the moment %s, start %u)\n",
            gfx_trial_phase_name(t->phase), t->from, t->to, t->haveState ? "saved" : "not saved",
            t->starts);
    return 0;
}

static void marker_delete(const char *why)
{
    char path[ICO_PATH_MAX + 32];

    if (marker_path(path, sizeof(path)) == 0 && ico_remove(path) == 0) {
        fprintf(stderr, "window: renderer trial: marker removed (%s)\n", why);
    }
}

/* the switch's state and its picture */
static void state_delete(void)
{
    static const char *const exts[2] = {".ics", ".png"};
    char path[ICO_PATH_MAX + 32];
    const char *dir = ico_state_dir();

    for (int i = 0; i < 2 && dir != NULL && dir[0] != '\0'; i++) {
        if (ico_state_slot_path(path, sizeof(path), dir, ICO_STATE_SLOT_SWITCH, exts[i]) == 0) {
            (void)ico_remove(path);
        }
    }
}

/* --- the restart ---------------------------------------------------------- */

/* the app asked to start again: 0, -1 with why (never on a desktop) */
static int ask_restart(char *why, size_t n)
{
#ifdef __ANDROID__
    last_run_end_clean(); /* the next start reads "clean", not an unexplained kill */
    ico_host_log_flush_all();
    return ico_android_restart(why, n);
#else
    snprintf(why, n, "the app restarts itself on Android alone");
    return -1;
#endif
}

/* --- the start ------------------------------------------------------------ */

const char *window_gfx_trial_start(const char *backend, int *explicitOut)
{
    char line[512];

    memset(&s_tr, 0, sizeof(s_tr));
#ifdef __ANDROID__
    const GfxTrial *const t = &s_tr.read;
    if (marker_read(&s_tr.read) == 0) {
        gfx_trial_start(t, &s_tr.d);
        fprintf(stderr,
                "window: renderer trial: marker %s (from %s to %s, the moment %s, %s, start %u): "
                "%s; this start on %s\n",
                gfx_trial_phase_name(t->phase), t->from, t->to,
                t->haveState ? "saved" : "not saved",
                t->origin == GFX_TRIAL_TITLE ? "from the title" : "from the game", t->starts,
                s_tr.d.line != NULL ? s_tr.d.line : "nothing to do",
                s_tr.d.backend != NULL ? s_tr.d.backend : backend);
        if (s_tr.d.write) {
            s_tr.t = s_tr.d.next;
            if (marker_write(&s_tr.t) != 0) {
                /* no marker on the disc: a crash in this start must not
                   come back to the trial; this start is the settings' own */
                fprintf(stderr, "window: renderer trial: the marker could not be written: this "
                                "start keeps the settings' renderer\n");
                marker_delete("not writable");
                memset(&s_tr, 0, sizeof(s_tr));
                return backend;
            }
        } else {
            marker_delete("read by this start");
        }
        if (s_tr.d.failed != NULL) {
            snprintf(s_tr.failed, sizeof(s_tr.failed), "%s", s_tr.d.failed);
            snprintf(s_tr.kept, sizeof(s_tr.kept), "%s", s_tr.d.kept);
        }
        s_tr.boxDue = s_tr.d.box;
        s_tr.loadDue = s_tr.d.loadState;
        s_tr.promptDue = s_tr.d.prompt;
        if (!s_tr.d.loadState && !s_tr.d.prompt) {
            state_delete(); /* nothing will load it */
        }
        if (s_tr.loadDue || s_tr.promptDue) {
            /* straight to the title, where the moment loads */
            ico_opt_set_skip_opening(1);
            fprintf(stderr, "window: renderer trial: the opening skipped for this start (in "
                            "memory; the setting untouched)\n");
        }
        if (s_tr.d.backend != NULL) {
            *explicitOut = 1;
            if (s_tr.d.prompt) {
                ico_diag_set_backend_trial(s_tr.d.backend);
            }
            return s_tr.d.backend;
        }
    }
#endif
    /* [video] backend names OpenGL ES, and this driver was found not to run
       it: the automatic renderer, the setting untouched, the popup */
    if (backend != NULL && strcmp(backend, "opengles") == 0) {
        const int v = window_gles_probe_cached(line, sizeof(line));
        if (v == ICO_GLES_PROBE_CANNOT) { /* NONE (no context) may pass: the renderer tries */
            fprintf(stderr,
                    "window: Graphics API opengles is set, but this device's OpenGL ES was found "
                    "not to run the game (%s): this start on vulkan, the setting kept\n",
                    line);
            snprintf(s_tr.failed, sizeof(s_tr.failed), "opengles");
            snprintf(s_tr.kept, sizeof(s_tr.kept), "vulkan");
            s_tr.boxDue = 1;
            *explicitOut = 0;
            return "vulkan";
        }
    }
    return backend;
}

/* a start that did not come up goes back by a restart: the marker BACK */
static int start_back(GfxTrial *t)
{
    char why[200];

    if (marker_write(t) != 0) {
        fprintf(stderr, "window: renderer trial: the way back could not be written; no "
                        "restart\n");
        return 0;
    }
    if (ask_restart(why, sizeof(why)) != 0) {
        fprintf(stderr, "window: renderer trial: the app could not start again (%s)\n", why);
        marker_delete("the restart was not taken");
        return 0;
    }
    fprintf(stderr, "window: renderer trial: %s did not start: the app starts again on %s\n", t->to,
            t->from);
    for (unsigned waited = 0; waited < GFX_RESTART_WAIT_MS; waited += GFX_RESTART_POLL_MS) {
        SDL_PumpEvents();
        SDL_Delay(GFX_RESTART_POLL_MS);
    }
    fprintf(stderr, "window: renderer trial: the restart did not come in %u ms\n",
            GFX_RESTART_WAIT_MS);
    marker_delete("the restart did not come");
    return 0;
}

int window_gfx_start_result(int up, const char *backend)
{
    if (s_tr.t.phase == GFX_TRIAL_STARTING) {
        if (up) {
            (void)gfx_trial_up(&s_tr.t);
            if (marker_write(&s_tr.t) != 0) {
                fprintf(stderr, "window: renderer trial: the marker could not be written\n");
            }
            return 0;
        }
        (void)gfx_trial_failed(&s_tr.t);
        return start_back(&s_tr.t);
    }
#ifdef __ANDROID__
    if (!up && backend != NULL && strcmp(backend, "opengles") == 0) {
        /* the player's OpenGL ES that does not start (a driver update): the
           next start on Vulkan with the popup, the setting kept; SDL's one
           window is not made again in this process */
        GfxTrial t;

        memset(&t, 0, sizeof(t));
        t.phase = GFX_TRIAL_BACK;
        snprintf(t.from, sizeof(t.from), "vulkan");
        snprintf(t.to, sizeof(t.to), "opengles");
        snprintf(t.value, sizeof(t.value), "opengles");
        t.origin = GFX_TRIAL_TITLE;
        t.askedAt = (double)time(NULL);
        return start_back(&t);
    }
#else
    (void)backend;
#endif
    return 0;
}

/* --- the switch ----------------------------------------------------------- */

static void state_done(int action, int slot, IcoStateResult r, const char *detail, void *user)
{
    (void)user;
    if (slot != ICO_STATE_SLOT_SWITCH) {
        if (s_rs.prevDone != NULL) {
            s_rs.prevDone(action, slot, r, detail, s_rs.prevUser);
        }
        return;
    }
    if (action == 0 && s_rs.step == RS_SAVING) {
        if (r == ICO_STATE_OK) {
            s_rs.t.haveState = 1;
            s_rs.step = RS_RESTART;
            fprintf(stderr, "window: renderer switch: the moment saved for the restart\n");
        } else if (s_rs.t.phase == GFX_TRIAL_SWITCHING) {
            fprintf(stderr,
                    "window: renderer switch: %s refused: the moment could not be saved (%s%s%s); "
                    "the switch restarts the app, so it is made from the title\n",
                    s_rs.t.to, ico_state_result_text(r), detail && detail[0] ? ": " : "",
                    detail ? detail : "");
            ui_popup_push(ui_str(UI_STR_GRAPHICS_RESTART_REFUSED), "");
            s_rs.result = UI_GFX_SWITCH_REFUSED;
            s_rs.step = RS_IDLE;
        } else {
            /* Revert or the countdown's end must happen: back by the title */
            fprintf(stderr,
                    "window: renderer switch: the moment could not be saved for the way back "
                    "(%s): the app starts again at the title on %s\n",
                    ico_state_result_text(r), s_rs.t.from);
            s_rs.t.haveState = 0;
            s_rs.t.origin = GFX_TRIAL_TITLE;
            s_rs.step = RS_RESTART;
        }
        return;
    }
    if (action == 1 && s_tr.loadAsked && !s_tr.loaded) {
        s_tr.loadAsked = 0;
        if (r == ICO_STATE_OK) {
            s_tr.loaded = 1;
            s_tr.loadedAt = SDL_GetTicks();
            fprintf(stderr, "window: renderer trial: back at the moment before the switch\n");
            if (!s_tr.promptDue) {
                state_delete();
            }
        } else if (r == ICO_STATE_DISC_BUSY || r == ICO_STATE_CARD_BUSY ||
                   r == ICO_STATE_STAGE_SWITCH || r == ICO_STATE_MOVIE || r == ICO_STATE_BUSY) {
            s_tr.loadAt = SDL_GetTicks() + GFX_LOAD_RETRY_MS; /* passes: again */
        } else {
            fprintf(stderr,
                    "window: renderer trial: the moment before the switch did not load (%s): "
                    "the game stays at the title\n",
                    ico_state_result_text(r));
            s_tr.loadDue = 0;
            s_tr.loadFailed = 1;
        }
    }
}

static void hook_state_done(void)
{
    if (s_rs.hooked) {
        return;
    }
    s_rs.hooked = 1;
    s_rs.prevDone = ico_state_get_done_callback(&s_rs.prevUser);
    ico_state_set_done_callback(state_done, NULL);
}

static int on_title(void)
{
    return stage_no == ico_region_cur()->stage_title;
}

int window_gfx_restart_begin(const char *name, int why)
{
    char value[GFX_TRIAL_VALUE] = "", entry[GFX_TRIAL_VALUE] = "";

    if (s_rs.owned) {
        return UI_GFX_SWITCH_REFUSED;
    }
    memset(&s_rs.t, 0, sizeof(s_rs.t));
    s_rs.result = UI_GFX_SWITCH_PENDING;
    if (why != UI_GFX_WHY_APPLY && s_tr.t.phase == GFX_TRIAL_ON_TRIAL) {
        s_rs.t = s_tr.t;
        (void)gfx_trial_revert(&s_rs.t, 0);
    } else {
        (void)ui_settings_graphics_trial_values(value, entry, (unsigned)sizeof(value));
        s_rs.t.phase = why == UI_GFX_WHY_APPLY ? GFX_TRIAL_SWITCHING : GFX_TRIAL_REVERTING;
        snprintf(s_rs.t.value, sizeof(s_rs.t.value), "%s", value);
        snprintf(s_rs.t.entry, sizeof(s_rs.t.entry), "%s", entry);
    }
    if (s_rs.t.phase == GFX_TRIAL_SWITCHING) {
        snprintf(s_rs.t.from, sizeof(s_rs.t.from), "%s", ico_window_switch_running());
        snprintf(s_rs.t.to, sizeof(s_rs.t.to), "%s", name);
    } else if (s_tr.t.phase != GFX_TRIAL_ON_TRIAL) {
        /* a way back with no trial of this kind: from is where it goes */
        snprintf(s_rs.t.from, sizeof(s_rs.t.from), "%s", name);
        snprintf(s_rs.t.to, sizeof(s_rs.t.to), "%s", ico_window_switch_running());
    }
    s_rs.t.origin = on_title() ? GFX_TRIAL_TITLE : GFX_TRIAL_PLAY;
    s_rs.t.askedAt = (double)time(NULL);
    fprintf(stderr,
            "window: renderer switch: %s -> %s on Android restarts the app (SDL's window is "
            "not made again in the process); %s\n",
            ico_window_switch_running(), name,
            s_rs.t.origin == GFX_TRIAL_TITLE ? "from the title: nothing to save"
                                             : "the moment saved first");
    if (s_rs.t.origin == GFX_TRIAL_TITLE) {
        s_rs.step = RS_RESTART;
        s_rs.owned = 1;
        return UI_GFX_SWITCH_PENDING;
    }
    if (s_rs.t.phase == GFX_TRIAL_SWITCHING && !ico_state_can_save_here()) {
        fprintf(stderr,
                "window: renderer switch: %s refused: the moment cannot be saved here (%s); "
                "the switch restarts the app, so it is made from the title\n",
                name, ico_state_available() ? "not on the pause menu" : ico_state_off_reason());
        ui_popup_push(ui_str(UI_STR_GRAPHICS_RESTART_REFUSED), "");
        s_rs.result = UI_GFX_SWITCH_REFUSED;
        s_rs.step = RS_IDLE;
        return UI_GFX_SWITCH_REFUSED;
    }
    hook_state_done();
    s_rs.step = RS_SAVING;
    s_rs.owned = 1;
    ico_state_request_save(ICO_STATE_SLOT_SWITCH);
    return UI_GFX_SWITCH_PENDING;
}

int window_gfx_restart_poll(void)
{
    const int r = s_rs.result;

    if (r != UI_GFX_SWITCH_PENDING) {
        s_rs.owned = 0; /* answered: the page's next switch is its own again */
    }
    return r;
}

int window_gfx_restart_active(void)
{
    return s_rs.owned;
}

void window_gfx_trial_kept(void)
{
    if (s_tr.t.phase != GFX_TRIAL_ON_TRIAL) {
        return;
    }
    marker_delete("kept");
    state_delete();
    fprintf(stderr, "window: renderer trial: %s kept after the restart; the settings written: %s\n",
            s_tr.t.to, ico_config_save() == 0 ? "yes" : "no (the log says why)");
    memset(&s_tr.t, 0, sizeof(s_tr.t));
}

/* the switch's restart step: the marker on the disc, then the app asked to
   start again */
static void restart_step(void)
{
    char why[200];

    /* the settings changed elsewhere written now (the page's values found:
       the trial is never written before Keep) */
    (void)ui_settings_save_on_quit();
    if (marker_write(&s_rs.t) != 0) {
        fprintf(stderr, "window: renderer switch: the marker could not be written: no restart\n");
        state_delete();
        s_rs.result = UI_GFX_SWITCH_FAILED;
        s_rs.step = RS_DONE;
        return;
    }
    if (ask_restart(why, sizeof(why)) != 0) {
        fprintf(stderr, "window: renderer switch: the app could not start again (%s)\n", why);
        marker_delete("the restart was not taken");
        state_delete();
        s_rs.result = UI_GFX_SWITCH_FAILED;
        s_rs.step = RS_DONE;
        return;
    }
    fprintf(stderr, "window: renderer switch: the app starts again on %s\n",
            s_rs.t.phase == GFX_TRIAL_SWITCHING ? s_rs.t.to : s_rs.t.from);
    s_rs.t0 = SDL_GetTicks();
    s_rs.step = RS_WAITING;
}

/* the trial start: the moment loaded at the title, then the countdown
   (gfx_trial.h's way: the page opens only once the title's menu is up) */
static void trial_pump(void)
{
    const Uint64 now = SDL_GetTicks();
    const int menuUp = ui_settings_graphics_title_menu_up();

    if (s_tr.boxDue) {
        char body[UI_POPUP_TEXT];

        s_tr.boxDue = 0;
        snprintf(body, sizeof(body), ui_str(UI_STR_GRAPHICS_FAILED),
                 strcmp(s_tr.failed, "opengles") == 0 ? "OpenGL ES" : "Vulkan",
                 strcmp(s_tr.kept, "opengles") == 0 ? "OpenGL ES" : "Vulkan");
        ui_popup_push(body, "");
        fprintf(stderr, "window: renderer trial: the popup says %s did not start, %s kept\n",
                s_tr.failed, s_tr.kept);
    }
    /* the moment's load: at the title's menu (never in the boot), asked by
       the way to the countdown when there is one */
    if (s_tr.loadDue && !s_tr.loaded && !s_tr.loadAsked && now >= s_tr.loadAt &&
        (!s_tr.promptDue || s_tr.loadGo) && menuUp && mpegPlay == 0 && data_loading == 0) {
        if (s_tr.loadTries++ >= GFX_LOAD_TRIES) {
            fprintf(stderr,
                    "window: renderer trial: the moment did not load in %d tries: the "
                    "game stays at the title\n",
                    GFX_LOAD_TRIES);
            s_tr.loadDue = 0;
            s_tr.loadFailed = 1;
        } else {
            hook_state_done();
            s_tr.loadAsked = 1;
            ico_state_request_load(ICO_STATE_SLOT_SWITCH);
            fprintf(stderr,
                    "window: renderer trial: the moment before the switch asked to load "
                    "(try %d)\n",
                    s_tr.loadTries);
        }
    }
    if (!s_tr.promptDue) {
        return;
    }
    if (s_tr.rs.step == GFX_RESUME_OFF) {
        gfx_trial_resume_begin(&s_tr.rs, s_tr.loadDue);
    }
    const int page = ui_settings_page_layout(UI_PAGE_GRAPHICS);
    GfxResumeView v;
    v.tick = ico_host_main_ticks();
    v.titleMenuUp = menuUp;
    v.pageShown = page >= 0 && current_layout_id == page;
    v.loaded = s_tr.loaded;
    v.loadFailed = s_tr.loadFailed;
    const int before = s_tr.rs.step;
    switch (gfx_trial_resume_next(&s_tr.rs, &v)) {
    case GFX_RESUME_ARM:
        ui_settings_title_return(UI_PAGE_GRAPHICS);
        fprintf(stderr,
                "window: renderer trial: the title's menu masked at Main tick %u; "
                "Options > Graphics opens once it is up\n",
                v.tick);
        break;
    case GFX_RESUME_LOAD:
        s_tr.loadGo = 1;
        fprintf(stderr,
                "window: renderer trial: the title's menu is up at Main tick %u: the "
                "moment loads\n",
                v.tick);
        break;
    case GFX_RESUME_OPEN:
        fprintf(stderr, "window: renderer trial: the title's menu is up at Main tick %u\n", v.tick);
        (void)ui_settings_graphics_open_page();
        break;
    case GFX_RESUME_START:
    case GFX_RESUME_START_LATE:
        s_tr.promptDue = 0;
        if (s_tr.rs.step == GFX_RESUME_COUNTDOWN && !v.pageShown) {
            fprintf(stderr,
                    "window: renderer trial: the countdown starts with the Graphics page not "
                    "shown (layout %d, %s at Main tick %u)\n",
                    current_layout_id, gfx_trial_resume_word(before), v.tick);
        }
        ui_settings_graphics_trial_resume(s_tr.t.from, s_tr.t.to, s_tr.t.value, s_tr.t.entry,
                                          (double)time(NULL) - s_tr.t.askedAt);
        break;
    default:
        break;
    }
    if (s_tr.rs.step != before) {
        fprintf(stderr, "window: renderer trial: %s -> %s (Main tick %u)\n",
                gfx_trial_resume_word(before), gfx_trial_resume_word(s_tr.rs.step), v.tick);
    }
}

const char *window_gfx_trial_word(void)
{
    if (s_tr.promptDue) {
        return gfx_trial_resume_word(s_tr.rs.step == GFX_RESUME_OFF ? GFX_RESUME_WAIT_TITLE
                                                                    : s_tr.rs.step);
    }
    switch (ui_settings_graphics_countdown_waiting()) {
    case 1:
        return "waiting-button";
    case 2:
        return "counting";
    default:
        return "none";
    }
}

int window_gfx_trial_pending(void)
{
    return s_tr.promptDue;
}

void window_gfx_restart_pump(void)
{
#ifdef __ANDROID__
    /* here, between two steps of the game on the host's own stack: an
       exception a fiber's Java call left on this thread named and cleared
       (before the restart's own calls, and before the thread's end) */
    (void)ico_android_jni_clear_pending("at the window's pump");
#endif
    switch (s_rs.step) {
    case RS_RESTART:
        restart_step();
        break;
    case RS_WAITING:
        if (SDL_GetTicks() - s_rs.t0 > GFX_RESTART_WAIT_MS) {
            fprintf(stderr,
                    "window: renderer switch: the restart did not come in %u ms: the "
                    "switch is given up\n",
                    GFX_RESTART_WAIT_MS);
            marker_delete("the restart did not come");
            state_delete();
            s_rs.result = UI_GFX_SWITCH_FAILED;
            s_rs.step = RS_DONE;
        }
        break;
    default:
        break;
    }
    trial_pump();
}
