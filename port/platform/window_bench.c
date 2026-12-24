/*
 * port/platform/window_bench.c
 *
 * A release candidate's bench, the window's side (window_bench.h).
 * Nothing here is compiled unless ICO_RC_TOOLS is on and the target is
 * Android.
 */
#include "window_bench.h"

#if ICO_RC_TOOLS && defined(__ANDROID__)
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../core/region.h"   /* the disc's layouts: the opening, the title, the pause */
#include "../render/rd_png.h" /* the picture check's pictures */
#include "audio_host.h"
#include "bench_pic.h"
#include "bench_plan.h"
#include "bench_rows.h" /* the rows the remote's bench-run chose */
#include "diag_host.h"
#include "dump_zip.h"
#include "font.h" /* port/ui: the line on the screen */
#include "host_config.h"
#include "host_fs.h"
#include "rd.h"
#include "rd_bench.h"    /* RD_BENCH_BIT, RD_BENCH_C_LAMPS: the opening lamps frame's check */
#include "rd_bench_fx.h" /* the classes of the frame the effects' pick keeps */
#include "rd_bench_run.h"
#include "rd_gpuclock.h" /* the GPU clock's files: what the app may read, once */
#include "rd_try_rows.h" /* the frame rate counter's rows (RD_TR_V125_FPS_*) */
#include "rhi.h"
#include "ui_fps.h"        /* the frame rate counter's rows: the counter drawn */
#include "video_options.h" /* the effect switches: what a play picture can hold */
#include "window_held.h"   /* the remote's held frames (bench_held.h) */
#include "window_live.h"   /* the live picture check (run with the bench) */
#include "remote_cmd.h"    /* bench-save's file names: the remote's kind names */
#include "remote_status.h" /* bench-save's writes: ico_remote_write_atomic */
#include "window_remote.h" /* the remote's status and stop while a run holds the pump */
#if ICO_DIAG179
#include "diag179_plan.h"   /* ICO_D179_PIC_SAVES */
#include "window_diag179.h" /* issue 179's test build, in place of the bench */
#endif
#include "window_present.h"

#define s_pres g_windowPres
/* issue 179's test build runs its steps in place of the bench: the
   remote's bench commands are refused there */
#if ICO_DIAG179
#define BENCH_D179 1
#else
#define BENCH_D179 0
#endif

extern int stage_no;          /* common/src/main.c: 1 the boot, the opening and the title */
extern int current_layout_id; /* common/src/layout_texture.c: the menu screen */
extern int mpegPlay;          /* a movie playing (window_host.c reads it too) */

/* 1: an rc build keeps frames of the opening, of the new game's scenes and
   of a pause and measures them at the title and at the pause (on in every
   rc build since the candidates' bench: docs/port/ANDROID_DIAGNOSTICS.md
   "The bench"); 0: compiled in, nothing kept */
#ifndef WINDOW_BENCH_DEFAULT
#define WINDOW_BENCH_DEFAULT 1
#endif

#define BENCH_TITLE_HOLD_NS 2000000000ull /* the title menu on the screen this long first */
#define BENCH_PAUSE_HOLD_NS 1000000000ull /* the pause menu likewise */
/* the frames' bytes held at most */
#define BENCH_BYTES_HELD ((size_t)ICO_BENCH_HELD_BYTES)

static int s_started;
static IcoBenchPick s_pick;
static RdBenchKept s_kept[ICO_BENCH_FRAMES];
static int s_nKept;     /* kept this run, whether run yet or not */
static int s_firstHeld; /* the first kept frame not yet run */
static size_t s_bytesHeld;
static Uint64 s_titleSince, s_pauseSince;
static int s_pauseDone;
static FILE *s_csv;
static char s_csvName[96];
static int s_csvHead; /* the header written */
static char s_text[2][192];
static volatile int s_textAt;
static const char *s_stopWhy;
static int s_background; /* the stop was the app going to the background (its lifecycle's) */
/* the skip's rule (bench_plan.h ico_bench_input_verdict): the run's start,
   the inputs passed over and the first of them, the press that skipped */
static Uint64 s_benchStart;
static int s_passedOver;
static char s_passedFirst[128];
static char s_skipWhy[128];
/* the scenes' stages on the disc in play (bench_plan.h ICO_BENCH_STAGE_*) */
static int s_stage[5];
/* the picture check's saves this run: their count, the variants saved */
static int s_saves;
static unsigned long long s_savedKeys;
static uint32_t s_hallChecked;  /* the last held frame the hall's models were looked for in */
static uint32_t s_dejaChecked;  /* the last held frame the deja vu scene's aura objects were
                                   looked for in */
static unsigned s_lampsRefused; /* bit per opening kind: a frame without the lamps said */
static uint32_t s_fxChecked;    /* the last held frame the effects were looked for in */
static unsigned s_followSaid;   /* bit per kind: its arm's follow said */
static unsigned s_fxNeedSaid;   /* the need last said (0: not yet) */
static uint32_t s_play3Checked; /* the last held frame the first room's play pick looked in */
/* the remote's report (window_bench_report) and its stop (window_bench_stop) */
static WindowBenchReport s_rep;
static volatile int s_remoteStop;
static char s_remoteWhy[128];
/* the rows the remote's bench-run chose for the run it starts (bench_rows.h),
   none: every row */
static IcoBenchRows s_rows;
static int s_rowsSet;
/* the remote drives the pad: no run at the title or the pause by itself;
   the remote kept a frame: no frame kept by itself from then on */
static int s_remoteDrives, s_remoteKeeps;
static int s_keptStage[ICO_BENCH_FRAMES]; /* the stage each kept frame came from */
/* bench-save (window_bench_save_to): the folder each kept frame is also
   written to, "" none; the frames written this process */
static char s_saveDir[ICO_PATH_MAX];
static int s_saved;

_Static_assert(ICO_BENCH_FRAMES <= (int)(sizeof(((WindowBenchReport *)0)->list) /
                                         sizeof(((WindowBenchReport *)0)->list[0])),
               "the remote's list holds every kept frame");
_Static_assert(RD_BENCH_FX_MBLUR == ICO_BENCH_FX_MBLUR &&
                   RD_BENCH_FX_SOFTEN == ICO_BENCH_FX_SOFTEN &&
                   RD_BENCH_FX_AURA == ICO_BENCH_FX_AURA,
               "the effects' bits of rd_bench_fx.h and bench_plan.h");

/* the effects the play picture must hold under the switches now, said at
   the start and at each change: with the motion blur off the game draws
   none, so its rows cannot run and the owner is told what to change */
static void fx_need_update(void)
{
    const int mblur = ico_video_effect_motion_blur() != 0;
    const int soften = ico_video_effect_softening() != 0;
    const unsigned need = ico_bench_fx_need(mblur, soften);
    char words[96];

    s_pick.fxNeed = need;
    if (need == s_fxNeedSaid) {
        return;
    }
    s_fxNeedSaid = need;
    fprintf(stderr,
            "window: bench: the play picture with the effects: the first after %u of play "
            "holding %s, kept and run first at the next pause%s%s\n",
            ICO_BENCH_EFFECTS_SETTLE, ico_bench_fx_words(need, words, sizeof(words)),
            mblur ? ""
                  : "; the motion blur left out: Motion blur is Off in Options > Effects, so "
                    "the game draws none and the bench's motion blur rows cannot run (set it "
                    "to Original, play a moment and pause for them)",
            soften ? ""
                   : "; the softening left out: Screen softening is Off in Options > Effects "
                     "(set it On for the softening's rows)");
}

static int in_opening(void)
{
    const IcoRegionInfo *r = ico_region_cur();
    return stage_no == r->stage_title && current_layout_id == r->layout_scene;
}

static int in_title(void)
{
    const IcoRegionInfo *r = ico_region_cur();
    return stage_no == r->stage_title && (current_layout_id == r->layout_title_continue ||
                                          current_layout_id == r->layout_title_new);
}

static int in_pause(void)
{
    return current_layout_id == ico_region_cur()->layout_pause;
}

/* real play, the player in control: the play layout (la_game_loop) and no
   movie, what the pause menu and the touch controls' scene fade key on
   (window_scene.c window_scene_kind's SCENE_PLAY); a scene's letterboxed
   camera shot is the scene layout */
static int in_play(void)
{
    return current_layout_id == ico_region_cur()->layout_play && mpegPlay == 0;
}

static int plan_of(uint32_t glowLight)
{
    switch (glowLight) {
    case RD_GLOW_LIGHT_DARK:
        return ICO_BENCH_PLAN_DARK;
    case RD_GLOW_LIGHT_LAMPS:
        return ICO_BENCH_PLAN_LAMPS;
    case RD_GLOW_LIGHT_WHOLE:
        return ICO_BENCH_PLAN_WHOLE;
    default:
        return ICO_BENCH_PLAN_NONE;
    }
}

static int benchOff(void);

void window_bench_start(void)
{
    if (s_started) {
        return; /* once a process */
    }
    s_started = 1;
#if ICO_DIAG179
    /* issue 179's test build runs its own sequence in place of the bench */
    window_diag179_start();
    return;
#endif
    ico_bench_pick_init(&s_pick);
    s_stage[0] = ico_region_stage(ICO_BENCH_STAGE_BOAT);
    s_stage[1] = ico_region_stage(ICO_BENCH_STAGE_HALL43);
    s_stage[2] = ico_region_stage(ICO_BENCH_STAGE_HALL45);
    s_stage[3] = ico_region_stage(ICO_BENCH_STAGE_ROOM3);
    s_stage[4] = ico_region_stage(ICO_BENCH_STAGE_DEJA);
    if (!WINDOW_BENCH_DEFAULT) {
        fprintf(stderr, "window: bench: off (WINDOW_BENCH_DEFAULT 0: no frame is kept or "
                        "measured in this build)\n");
        return;
    }
    (void)benchOff(); /* ICO_RD_BENCH_OFF's line, before the bench's own */
    rd_png_prepare(); /* the picture check's PNGs are written on this thread */
    {
        /* the kgsl clock files opened from the app's own process, once: what
           each answered (rd_gpuclock.h; the shell's reads are refused) */
        char line[1600];
        (void)rd_gpuclock_probe_line(line, sizeof(line));
        fprintf(stderr, "%s\n", line);
    }
    fprintf(stderr,
            "window: bench: on (a release candidate): the candidates' bench. Frames kept: four of "
            "the opening (a lamps picture with a shadow volume and one without, a dark picture, a "
            "sun picture), run at the title; five of the new game's scenes (the boat, stage %d: "
            "the first picture after %u of the stage with the most VU triangles so far; the hall "
            "cutscenes, stages %d and %d: the first held picture after %u that draws the statue or "
            "a guard; the first room, stage %d: the first after %u; the deja vu scene, stage %d: "
            "the first held picture after %u that draws an aura object), the first room in play "
            "(stage %d, the play layout with no movie, the player in control: the first after %u "
            "of it in a row holding the motion blur where its switch is on; run first), a play "
            "picture with the "
            "motion blur, the softening and the aura (the first after %u of play) and the paused "
            "picture, run at the next pause; at most %d frames a run, %u MB held. Each frame is "
            "drawn again and again with each candidate and timed against the baseline, then the "
            "picture check: "
            "rounds of the baseline and every exact candidate, each picture read back and "
            "compared with the baseline's (at most %d rounds, about %.0f s a frame); the title or "
            "pause held meanwhile with a line on the screen (a tap skips the rest, at most %.0f "
            "s); bench-*.csv and the first differences' bench-pictures-*.zip beside the log go "
            "with \"Share a bug report\"\n",
            s_stage[0], ICO_BENCH_BOAT_SETTLE, s_stage[1], s_stage[2], ICO_BENCH_HALL_SETTLE,
            s_stage[3], ICO_BENCH_ROOM_SETTLE, s_stage[4], ICO_BENCH_HALL_SETTLE, s_stage[3],
            ICO_BENCH_PLAY_SETTLE, ICO_BENCH_EFFECTS_SETTLE, ICO_BENCH_FRAMES,
            ICO_BENCH_HELD_BYTES >> 20, ICO_BENCH_PIC_ROUNDS_MAX, ICO_BENCH_PIC_BUDGET_MS / 1000.0,
            ICO_BENCH_TOTAL_CAP_MS / 1000.0);
    fx_need_update();
    window_live_start();
}

void window_bench_picture(const struct RdPerfRecord *r)
{
#if ICO_DIAG179
    window_diag179_picture(r);
    return;
#endif
    window_held_picture(r); /* the remote's held frames: the worst mode's records */
    if (!WINDOW_BENCH_DEFAULT || s_nKept >= ICO_BENCH_FRAMES || s_remoteKeeps || benchOff()) {
        return;
    }
    const int opening = in_opening();
    (void)ico_bench_pick_picture(&s_pick, opening, plan_of(r->glowLight), r->noVolumeWith > 0,
                                 r->frame);
    if (!opening) {
        const int kind = ico_bench_stage_kind(stage_no, s_stage[0], s_stage[1], s_stage[2],
                                              s_stage[3], s_stage[4]);
        (void)ico_bench_pick_stage(&s_pick, kind, r->vuTris, r->frame);
        /* the effects' play picture: passes begun under the motion blur, the
           softening and the aura (RdPerfRecord.passEffects), so every row the
           bench offers for them applies to a frame it is timed on */
        const unsigned fx = (r->passEffects[RD_PERF_POST_MOTION_BLUR] ? ICO_BENCH_FX_MBLUR : 0u) |
                            (r->passEffects[RD_PERF_POST_SOFTEN] ? ICO_BENCH_FX_SOFTEN : 0u) |
                            (r->passEffects[RD_PERF_POST_AURA] ? ICO_BENCH_FX_AURA : 0u);
        fx_need_update(); /* the switches as they are now */
        (void)ico_bench_pick_effects(&s_pick, opening, fx, r->frame);
        /* the first room in play (bench_plan.h ICO_BENCH_PLAY3) */
        (void)ico_bench_pick_play(&s_pick, in_play(), stage_no == s_stage[3], fx, r->frame);
    } else {
        (void)ico_bench_pick_play(&s_pick, 0, 0, 0u, r->frame);
    }
}

/* bench-save: kept frame i written to the save folder as
   <kind>-<frame>.rddump (a temporary name, then a rename: a reader never
   sees part of one); 1 written */
static int save_kept(int i)
{
    char name[96], why[160];
    const Uint64 t0 = SDL_GetTicksNS();

    if (s_saveDir[0] == '\0' || s_kept[i].bytes == NULL || s_kept[i].len == 0) {
        return 0;
    }
    snprintf(name, sizeof(name), "%s-%u.rddump", ico_remote_kind_name(s_kept[i].kind),
             s_kept[i].number);
    if (ico_remote_write_atomic(s_saveDir, name, (const char *)s_kept[i].bytes, s_kept[i].len, why,
                                sizeof(why)) != 0) {
        fprintf(stderr, "window: bench: %s (frame %u) NOT written to %s: %s\n",
                ico_bench_kind_name(s_kept[i].kind), s_kept[i].number, name, why);
        return 0;
    }
    s_saved++;
    fprintf(stderr,
            "window: bench: %s (frame %u, stage %d, %zu bytes) written to remote/frames/%s for "
            "bench-file, %.1f ms on the game thread (%d written this process)\n",
            ico_bench_kind_name(s_kept[i].kind), s_kept[i].number, s_keptStage[i], s_kept[i].len,
            name, (double)(SDL_GetTicksNS() - t0) / 1e6, s_saved);
    return 1;
}

/* the frame's dump bytes kept (the game thread's copy, as the slow-scene
   dump's memory copy); 1 when kept */
static int keep(int kind, uint32_t number)
{
    void *buf = NULL;
    size_t len = 0;
    uint32_t dumped = 0;
    const Uint64 t0 = SDL_GetTicksNS();

    if (s_nKept >= ICO_BENCH_FRAMES) {
        return 0;
    }
    if (!rd_dump_retained_frame_mem(number, &buf, &len, &dumped) || buf == NULL) {
        fprintf(stderr,
                "window: bench: %s (frame %u) not kept: the renderer no longer holds it "
                "or could not copy it\n",
                ico_bench_kind_name(kind), number);
        return 0;
    }
    if (len > ICO_BENCH_FRAME_BYTES || s_bytesHeld + len > BENCH_BYTES_HELD) {
        fprintf(stderr,
                "window: bench: %s (frame %u) not kept: %zu bytes, over the bench's bound "
                "of %u a frame or %zu held\n",
                ico_bench_kind_name(kind), dumped, len, ICO_BENCH_FRAME_BYTES, BENCH_BYTES_HELD);
        free(buf);
        return 0;
    }
    s_kept[s_nKept].bytes = buf;
    s_kept[s_nKept].len = len;
    s_kept[s_nKept].kind = kind;
    s_kept[s_nKept].number = dumped;
    s_keptStage[s_nKept] = stage_no; /* the remote's list (window_bench_report) */
    s_nKept++;
    s_bytesHeld += len;
    fprintf(stderr,
            "window: bench: kept %s: frame %u, stage %d, %zu bytes, %.1f ms on the game thread "
            "(frame %d of at most %d this run)\n",
            ico_bench_kind_name(kind), dumped, stage_no, len, (double)(SDL_GetTicksNS() - t0) / 1e6,
            s_nKept, ICO_BENCH_FRAMES);
    (void)save_kept(s_nKept - 1); /* bench-save */
    return 1;
}

/* ------------------------------------------------------------ the run */

static void heldDraw(const RdOverlayCtx *ctx);
static void bench_held(void *user, const uint8_t *rgba, uint32_t w, uint32_t h);
static void heldFree(void);
static void bench_top(const RdOverlayCtx *ctx, void *user); /* at the file's end */

static void bench_overlay(const RdOverlayCtx *ctx, void *user)
{
    static const uint8_t title[4] = {0x80, 0x7C, 0x70, 0x80};
    static const uint8_t body[4] = {0x66, 0x64, 0x5E, 0x80};
    static const uint8_t back[4] = {0, 0, 0, 0x60};

    (void)user;
    heldDraw(ctx); /* the baseline's picture over every replay's */
    ui_begin_overlay(ctx);
    ui_draw_rect(96.0f, 14.0f, 544.0f, 92.0f, back);
    ui_draw_text(UI_GRID_CX, 38.0f, 20.0f, title, "Measuring the picture (a test build's bench)",
                 UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
    ui_draw_text(UI_GRID_CX, 62.0f, 16.0f, body, s_text[s_textAt],
                 UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
    ui_draw_text(UI_GRID_CX, 84.0f, 16.0f, body, "Tap to skip it; the game goes on after it",
                 UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
    ui_end_overlay();
}

static void bench_status(void *user, const char *text)
{
    const int next = 1 - s_textAt;

    (void)user;
    snprintf(s_text[next], sizeof(s_text[next]), "%s", text);
    s_textAt = next;
    snprintf(s_rep.text, sizeof(s_rep.text), "%s", text);
}

static void bench_line(void *user, const char *text)
{
    (void)user;
    fprintf(stderr, "window: %s\n", text);
}

static void bench_csv(void *user, const char *text)
{
    (void)user;
    if (s_csv != NULL) {
        fprintf(s_csv, "%s\n", text);
    }
    if (strncmp(text, "frame,kind,", 11) != 0) {
        s_rep.rows++; /* a row (the header, written before each frame's rows, is not) */
    }
}

static const char *input_name(Uint32 type)
{
    switch (type) {
    case SDL_EVENT_FINGER_DOWN:
        return "a finger down";
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        return "a mouse button";
    case SDL_EVENT_KEY_DOWN:
        return "a key";
    default:
        return "a pad button";
    }
}

/* the input's moment against the run's start, in seconds (negative: before) */
static double input_age(Uint64 ts)
{
    return ts >= s_benchStart ? (double)(ts - s_benchStart) / 1e9
                              : -(double)(s_benchStart - ts) / 1e9;
}

/* between replays: the app leaving stops the bench with its events left
   queued for the pump; a new tap, key or button press (taken) skips the
   rest, one from before the bench or inside its first half second (the
   touch that opened the pause, its key's repeat) is taken and passed over
   (bench_plan.h ico_bench_input_verdict); the moves are dropped so the
   queue does not fill */
static int bench_poll(void *user)
{
    static const Uint32 k_leave[] = {SDL_EVENT_QUIT,
                                     SDL_EVENT_TERMINATING,
                                     SDL_EVENT_WILL_ENTER_BACKGROUND,
                                     SDL_EVENT_DID_ENTER_BACKGROUND,
                                     SDL_EVENT_WINDOW_CLOSE_REQUESTED,
                                     SDL_EVENT_WINDOW_HIDDEN,
                                     SDL_EVENT_WINDOW_MINIMIZED};
    static const Uint32 k_down[] = {SDL_EVENT_FINGER_DOWN, SDL_EVENT_MOUSE_BUTTON_DOWN,
                                    SDL_EVENT_KEY_DOWN, SDL_EVENT_GAMEPAD_BUTTON_DOWN};
    SDL_Event e;
    int tap = 0;

    (void)user;
    /* the remote's status and commands while the run holds the pump
       (window_remote.h), and its stop */
    window_remote_bench_tick();
    if (s_remoteStop) {
        s_remoteStop = 0;
        s_stopWhy = s_remoteWhy;
        return RD_BENCH_SKIPPED;
    }
    SDL_PumpEvents();
    for (size_t i = 0; i < sizeof(k_leave) / sizeof(k_leave[0]); i++) {
        if (SDL_PeepEvents(&e, 1, SDL_PEEKEVENT, k_leave[i], k_leave[i]) == 1) {
            s_stopWhy = "the game left the screen";
            s_background = k_leave[i] == SDL_EVENT_TERMINATING ||
                           k_leave[i] == SDL_EVENT_WILL_ENTER_BACKGROUND ||
                           k_leave[i] == SDL_EVENT_DID_ENTER_BACKGROUND;
            return RD_BENCH_LEFT;
        }
    }
    if (SDL_PeepEvents(&e, 1, SDL_PEEKEVENT, SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED,
                       SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) == 1) {
        s_stopWhy = "the window changed size";
        return RD_BENCH_SKIPPED;
    }
    for (size_t i = 0; i < sizeof(k_down) / sizeof(k_down[0]); i++) {
        while (SDL_PeepEvents(&e, 1, SDL_GETEVENT, k_down[i], k_down[i]) == 1) {
            const int repeat = k_down[i] == SDL_EVENT_KEY_DOWN && e.key.repeat;
            const int v = ico_bench_input_verdict(e.common.timestamp, s_benchStart, repeat);

            if (v == ICO_BENCH_INPUT_SKIPS) {
                if (!tap) {
                    snprintf(s_skipWhy, sizeof(s_skipWhy), "a tap: %s %.2f s after the start",
                             input_name(k_down[i]), input_age(e.common.timestamp));
                }
                tap = 1;
            } else {
                if (s_passedOver++ == 0) {
                    snprintf(s_passedFirst, sizeof(s_passedFirst), "%s %s, %.2f s from the start",
                             input_name(k_down[i]), ico_bench_input_words(v),
                             input_age(e.common.timestamp));
                }
            }
        }
    }
    SDL_FlushEvent(SDL_EVENT_FINGER_MOTION);
    SDL_FlushEvent(SDL_EVENT_MOUSE_MOTION);
    SDL_FlushEvent(SDL_EVENT_GAMEPAD_AXIS_MOTION);
    SDL_FlushEvent(SDL_EVENT_JOYSTICK_AXIS_MOTION);
    if (tap) {
        s_stopWhy = s_skipWhy;
        return RD_BENCH_SKIPPED;
    }
    return 0;
}

#if !ICO_DIAG179
/* the earlier runs' difference zips removed (once a process, before the
   first save: the share report takes this run's) */
static int old_zip_visit(const char *path, const char *name, void *user)
{
    (void)user;
    if (strncmp(name, "bench-pictures-", 15) == 0 && strlen(name) > 4 &&
        strcmp(name + strlen(name) - 4, ".zip") == 0) {
        (void)ico_remove(path);
    }
    return 0;
}
#endif

/* The picture check's first difference of a variant (rd_bench_run.h
   RdBenchPicSave): logs/bench-pictures-<date>-<n>.zip holding the frame's
   dump, the baseline's picture and this one (PNG) and a note; the first of
   each variant a run, ICO_BENCH_PIC_SAVES at most */
static void bench_picture(void *user, const RdBenchPicSave *s)
{
    char logs[ICO_PATH_MAX], path[ICO_PATH_MAX], name[96], stamp[32], note[768], why[160];
    const unsigned long long bit = 1ull << ((unsigned)s->key & 63u);
    uint8_t *ref = NULL, *pic = NULL;
    size_t refN = 0, picN = 0;
    const time_t now = time(NULL);
    const struct tm *tm = localtime(&now);

    (void)user;
    if ((s_savedKeys & bit) != 0) {
        return;
    }
#if ICO_DIAG179
    /* the test build: a run is several starts (no earlier zip removed),
       more saves, the frames left out (they are beside the progress file,
       window_diag179.c, and the share zip takes them while it has room) */
    if (s_saves >= ICO_D179_PIC_SAVES) {
#else
    if (s_saves >= ICO_BENCH_PIC_SAVES) {
#endif
        fprintf(stderr,
                "window: bench: frame %d | %s | the first difference not saved: %d saved this "
                "run already (the bound)\n",
                s->frame, s->name, s_saves);
        return;
    }
    if (ico_host_logs_dir(logs, sizeof(logs)) != 0) {
        return;
    }
#if !ICO_DIAG179
    if (s_saves == 0 && s_savedKeys == 0) {
        (void)ico_dir_walk(logs, 0, old_zip_visit, NULL);
    }
#endif
    s_savedKeys |= bit;
    if (tm == NULL || strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", tm) == 0) {
        snprintf(stamp, sizeof(stamp), "unknown");
    }
    snprintf(name, sizeof(name), "bench-pictures-%s-%d.zip", stamp, s_saves + 1);
    if (ico_path_join(path, sizeof(path), logs, name) != 0 ||
        !rd_write_png_mem(s->ref, s->w, s->h, s->w * 4u, 0, &ref, &refN) ||
        !rd_write_png_mem(s->pic, s->w, s->h, s->w * 4u, 0, &pic, &picN)) {
        fprintf(stderr,
                "window: bench: frame %d | %s | the first difference not saved: no "
                "path or no memory for its pictures\n",
                s->frame, s->name);
        free(ref);
        free(pic);
        return;
    }
    snprintf(note, sizeof(note),
             "frame %d of %d: %s, frame %u\nvariant: %s\nrepeat %d\nbox %u,%u-%u,%u, %llu "
             "pixels differ\nreference hash %016llx, this picture's %016llx\n"
             "baseline.png is the baseline's first picture, variant.png this one; frame.rddump "
             "replays in rd_replay_tool\n",
             s->frame, s->frames, ico_bench_kind_name(s->kind), s->number, s->name, s->repeat,
             s->diff.x0, s->diff.y0, s->diff.x1, s->diff.y1, (unsigned long long)s->diff.pixels,
             (unsigned long long)s->refHash, (unsigned long long)s->picHash);
    {
        IcoZipMem e[4];
        int n = 0;

#if ICO_DIAG179
        if (0) {
#else
        if (s->frameBytes != NULL && s->frameLen > 0) {
#endif
            e[n].name = "frame.rddump";
            e[n].data = s->frameBytes;
            e[n].size = s->frameLen;
            n++;
        }
        e[n].name = "baseline.png";
        e[n].data = ref;
        e[n].size = refN;
        n++;
        e[n].name = "variant.png";
        e[n].data = pic;
        e[n].size = picN;
        n++;
        e[n].name = "note.txt";
        e[n].data = note;
        e[n].size = strlen(note);
        n++;
        const int rc = ico_zip_mem_files(path, e, n, NULL, 0, why, sizeof(why));
#if ICO_DIAG179
        window_diag179_saved(rc >= 0 ? name : NULL, s->name, s->frame);
#endif
        fprintf(stderr,
                "window: bench: frame %d | %s | the first difference %s %s (the frame %s, both "
                "pictures %ux%u, repeat %d, box %u,%u-%u,%u, %llu pixels)\n",
                s->frame, s->name, rc >= 0 ? "saved in" : "NOT saved:", rc >= 0 ? name : why,
                s->frameBytes != NULL ? "with it" : "not held", s->w, s->h, s->repeat, s->diff.x0,
                s->diff.y0, s->diff.x1, s->diff.y1, (unsigned long long)s->diff.pixels);
        if (rc >= 0) {
            s_saves++;
            if (s_rep.zips < WINDOW_BENCH_ZIPS) {
                snprintf(s_rep.zip[s_rep.zips++], sizeof(s_rep.zip[0]), "%s", name);
            }
        }
    }
    free(ref);
    free(pic);
}

static void csv_open(void)
{
    char logs[ICO_PATH_MAX], path[ICO_PATH_MAX], stamp[32];
    const time_t now = time(NULL);
    const struct tm *tm = localtime(&now);

    if (s_csv != NULL) {
        return;
    }
    if (tm == NULL || strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", tm) == 0) {
        snprintf(stamp, sizeof(stamp), "unknown");
    }
    snprintf(s_csvName, sizeof(s_csvName), "bench-%s.csv", stamp);
    if (ico_host_logs_dir(logs, sizeof(logs)) != 0 ||
        ico_path_join(path, sizeof(path), logs, s_csvName) != 0 ||
        (s_csv = ico_fopen(path, "w")) == NULL) {
        fprintf(stderr, "window: bench: the CSV %s could not be made: the lines alone\n",
                s_csvName);
        s_csvName[0] = '\0';
    }
}

/* the kept frames first .. s_nKept - 1, run now: the pump held until the
   bench ends; the pacer moved past the time, as for a swapchain rebuilt */
static void window_bench_kept(const char *where)
{
    char pref[ICO_PATH_MAX], tmp[ICO_PATH_MAX];
    const int first = s_firstHeld, count = s_nKept - s_firstHeld;
    void *prevUser = NULL, *prevTopUser = NULL;
    RdOverlayFn prev, prevTop;
    RdBenchRunCfg cfg;
    RdBenchRunCb cb = {bench_poll, bench_status,  bench_line, bench_csv,
                       NULL,       bench_picture, bench_held};
    RdBenchRunOut out;
    int framesRun = 0;
    const Uint64 t0 = SDL_GetTicksNS();

    if (count <= 0 && window_live_held() == 0) {
        return;
    }
    window_live_cancel(); /* the bench's replays are not play's (rd_live_pic.h) */
    if (count > 1) {
        /* the effects' play picture first (bench_plan.h ico_bench_run_order) */
        int kinds[ICO_BENCH_FRAMES], order[ICO_BENCH_FRAMES];
        RdBenchKept was[ICO_BENCH_FRAMES];
        int wasStage[ICO_BENCH_FRAMES];
        for (int i = 0; i < count; i++) {
            kinds[i] = s_kept[first + i].kind;
            was[i] = s_kept[first + i];
            wasStage[i] = s_keptStage[first + i];
        }
        ico_bench_run_order(kinds, count, order);
        for (int i = 0; i < count; i++) {
            s_kept[first + i] = was[order[i]];
            s_keptStage[first + i] = wasStage[order[i]];
        }
    }
    s_firstHeld = s_nKept;
    s_rep.running = 1;
    s_rep.rows = 0;
    s_rep.zips = 0;
    s_remoteStop = 0;
    ico_host_pref_dir(pref, sizeof(pref));
    if (ico_path_join(tmp, sizeof(tmp), pref, "bench-frame.rddump") != 0) {
        fprintf(stderr, "window: bench: no path for the frames' file: not run\n");
        s_rep.running = 0;
        return;
    }
    csv_open();
    fprintf(stderr,
            "window: bench: starts %s: %d frame%s, present mode %s; the screen held at most %.0f "
            "s (a tap skips the rest)\n",
            where, count, count == 1 ? "" : "s", rhi_present_mode_name(),
            ICO_BENCH_TOTAL_CAP_MS / 1000.0);
    ico_host_log_flush();
    /* a device loss or a hang in it is the bench's, not the game's: no loss
       step (diag_host.h ico_diag_set_probe) */
    ico_diag_set_probe("the bench (a release candidate's measurement)");
    ico_diag_watchdog_pause(1);
    ico_audio_sdl_pause(1);
    s_stopWhy = NULL;
    s_background = 0;
    s_benchStart = SDL_GetTicksNS(); /* a press after this and the guard skips the rest */
    s_passedOver = 0;
    s_passedFirst[0] = '\0';
    snprintf(s_skipWhy, sizeof(s_skipWhy), "a tap");
    bench_status(NULL, "getting ready");
    prev = rd_get_present_overlay(&prevUser);
    prevTop = rd_get_present_overlay_top(&prevTopUser);
    rd_set_present_overlay(bench_overlay, NULL);
    /* the top layer: the frame rate counter's rows alone draw on it */
    rd_set_present_overlay_top(bench_top, NULL);
    rd__tr_fps_drawer(true);
    memset(&cfg, 0, sizeof(cfg));
    /* the paired schedule: each row beside its own baseline halves, ABBA
       (bench_plan.h ico_bench_schedule_pairs) */
    cfg.pairs = ICO_BENCH_PAIRS;
    cfg.w = ICO_BENCH_PAIR_W;
    cfg.k = ICO_BENCH_PAIR_K;
    cfg.rounds = ICO_BENCH_R;
    cfg.every = ICO_BENCH_EVERY;
    cfg.frameBudgetMs = ICO_BENCH_FRAME_BUDGET_MS;
    cfg.rows = s_rowsSet ? &s_rows : NULL; /* the remote's choice, this run alone */
    cfg.capMs = ICO_BENCH_TOTAL_CAP_MS;
    cfg.presentMode = rhi_present_mode_name();
    cfg.csvHeader = !s_csvHead;
    s_csvHead = 1;
    cfg.set = RD_BENCH_SET_CANDIDATES; /* the release's candidates and the picture check */
    cfg.picRounds = ICO_BENCH_PIC_ROUNDS_MAX;
    cfg.picBudgetMs = ICO_BENCH_PIC_BUDGET_MS;
    cfg.cal = 1; /* the calibration pass at every replay (rd_gpuclock.h; ICO_RD_BENCH_CAL=0 off) */
    cfg.startMs = 0.0; /* the cap from the run's start (rd_bench_run_kept) */
    memset(&out, 0, sizeof(out));
    /* the bytes the live check holds through the bench (its pictures run
       after it): the lamp frames' held-twice candidate holds as many again */
    rd_bench_held_bytes(window_live_held_bytes());
    if (count > 0) {
        (void)rd_bench_run_kept(&s_kept[first], count, tmp, &cfg, &cb, &out, &framesRun);
    }
    /* the live picture check's pictures held, drawn again quietly
       (window_live.h), inside the same cap */
    if (out.stopped != RD_BENCH_LEFT && out.stopped != RD_BENCH_LOST &&
        out.stopped != RD_BENCH_SKIPPED && out.stopped != RD_BENCH_CAPPED) {
        const double used = (double)(SDL_GetTicksNS() - t0) / 1e6;
        cfg.capMs = used < ICO_BENCH_TOTAL_CAP_MS ? ICO_BENCH_TOTAL_CAP_MS - used : 1.0;
        cfg.startMs = 0.0; /* the rest of the cap from the check's start */
        window_live_run(tmp, &cfg, &cb);
    } else {
        window_live_run(NULL, NULL, NULL); /* freed, not run */
    }
    rd_set_present_overlay(prev, prevUser);
    rd_set_present_overlay_top(prevTop, prevTopUser);
    rd__tr_fps_drawer(false);
    heldFree(); /* after the overlay's last present (the set drains the threads) */
    if (!(out.stopped == RD_BENCH_LEFT && s_background)) {
        /* where the app went to the background, its own lifecycle holds
           the sound and the watchdog and gives them back */
        ico_audio_sdl_pause(0);
        ico_diag_watchdog_pause(0);
    }
    if (out.stopped != RD_BENCH_LOST) {
        ico_diag_set_probe(NULL);
    }
    {
        const Uint64 dt = SDL_GetTicksNS() - t0;

        window_pace_paused(dt);
        s_pres.paceEnd = 0;
        s_pres.paceEndCpuNs = 0;
        memset(&s_pres.paceHist, 0, sizeof(s_pres.paceHist));
        s_pres.paceSlow = false;
        s_pres.skipRun.open = false;
        s_pres.cost = 0;
        s_pres.lastReturn = 0;
        window_timer_budget_reset();
        if (s_csv != NULL) {
            fflush(s_csv);
        }
        char wait[160] = "";
        if (out.waitFrames > 0) {
            snprintf(wait, sizeof(wait),
                     "; %d frame%s and %d variants (their baselines included) wait for the next "
                     "pause (counted by loading each, %.1f s)",
                     out.waitFrames, out.waitFrames == 1 ? "" : "s", out.waitVariants,
                     out.waitMs / 1000.0);
        }
        fprintf(stderr,
                "window: bench: ended (%s%s%s) after %.1f s: %d of %d frames, %d of %d variants "
                "with a timed replay, %d pictures compared and %d differing, %d differences "
                "saved this run%s; %s%s; every switch put back, the game goes on\n",
                rd_bench_stop_words(out.stopped), s_stopWhy != NULL ? ": " : "",
                s_stopWhy != NULL ? s_stopWhy : "", (double)dt / 1e9, framesRun, count, out.ran,
                out.variants, out.picCompared, out.picDiffering, s_saves, wait,
                s_csvName[0] ? "the tables in " : "no CSV", s_csvName[0] ? s_csvName : "");
        if (s_passedOver > 0) {
            fprintf(stderr,
                    "window: bench: %d press%s passed over, not taken as a skip (the first: %s; "
                    "a skip is a new press %.1f s or more after the start)\n",
                    s_passedOver, s_passedOver == 1 ? "" : "es", s_passedFirst,
                    (double)ICO_BENCH_SKIP_GUARD_NS / 1e9);
        }
        /* the remote's report of this run (window_bench_report) */
        snprintf(s_rep.where, sizeof(s_rep.where), "%s", where);
        snprintf(s_rep.ended, sizeof(s_rep.ended), "%s%s%s", rd_bench_stop_words(out.stopped),
                 s_stopWhy != NULL ? ": " : "", s_stopWhy != NULL ? s_stopWhy : "");
        snprintf(s_rep.csv, sizeof(s_rep.csv), "%s", s_csvName);
        s_rep.frames = count;
        s_rep.framesRun = framesRun;
        s_rep.variants = out.variants;
        s_rep.ran = out.ran;
        s_rep.picCompared = out.picCompared;
        s_rep.picDiffering = out.picDiffering;
        s_rep.seconds = (double)dt / 1e9;
    }
    /* the frames the cap left unbegun: held for the next pause (a slow
       device times one frame in the cap: the Pixel 4 XL's 41 rows took
       145 s); a skip, a loss or the app leaving lets them go */
    const int begun = out.stopped == RD_BENCH_CAPPED && out.begun < count ? out.begun : count;
    for (int i = first; i < first + begun; i++) {
        free((void *)s_kept[i].bytes);
        s_bytesHeld -= s_kept[i].len;
        s_kept[i].bytes = NULL;
        s_kept[i].len = 0;
    }
    if (begun < count) {
        s_firstHeld = first + begun;
        fprintf(stderr,
                "window: bench: %d frame%s not begun before the cap (the first: %s, frame %u): "
                "held for the next pause; to time %s, resume, play a moment and pause again\n",
                count - begun, count - begun == 1 ? "" : "s",
                ico_bench_kind_name(s_kept[s_firstHeld].kind), s_kept[s_firstHeld].number,
                count - begun == 1 ? "it" : "them");
    }
    s_rep.running = 0;
    s_rep.runs++;
    ico_host_log_flush();
}

#if ICO_DIAG179
const char *window_bench_diag_status(void)
{
    return s_text[s_textAt];
}

int window_bench_diag_run(const RdBenchKept *kept, int n, const WindowBenchDiag *d,
                          RdBenchRunOut *out, int *framesRun)
{
    char pref[ICO_PATH_MAX], tmp[ICO_PATH_MAX];
    void *prevUser = NULL, *prevTopUser = NULL;
    RdOverlayFn prev, prevTop;
    RdBenchRunCfg cfg;
    RdBenchRunCb cb = {bench_poll, bench_status, bench_line, bench_csv, NULL, bench_picture, NULL};
    const Uint64 t0 = SDL_GetTicksNS();

    memset(out, 0, sizeof(*out));
    *framesRun = 0;
    /* the frames' file in the test build's own folder (the only one it writes) */
    if (ico_host_logs_dir(pref, sizeof(pref)) != 0) {
        pref[0] = '\0';
    }
    if (n <= 0 || ico_path_join(tmp, sizeof(tmp), pref, "bench-frame.rddump") != 0) {
        out->stopped = RD_BENCH_FAILED;
        return out->stopped;
    }
    csv_open();
    fprintf(stderr,
            "window: bench: starts %s: %d frame%s, present mode %s (issue 179's test "
            "build)\n",
            d->where, n, n == 1 ? "" : "s", rhi_present_mode_name());
    ico_host_log_flush();
    ico_diag_watchdog_pause(1);
    ico_audio_sdl_pause(1);
    s_stopWhy = NULL;
    s_background = 0;
    s_benchStart = SDL_GetTicksNS();
    s_passedOver = 0;
    s_passedFirst[0] = '\0';
    snprintf(s_skipWhy, sizeof(s_skipWhy), "a tap");
    bench_status(NULL, "getting ready");
    prev = rd_get_present_overlay(&prevUser);
    prevTop = rd_get_present_overlay_top(&prevTopUser);
    rd_set_present_overlay(d->overlay, d->user);
    rd_set_present_overlay_top(NULL, NULL);
    memset(&cfg, 0, sizeof(cfg));
    cfg.w = 1;
    cfg.k = ICO_BENCH_K;
    cfg.rounds = d->rounds > 0 && d->rounds <= ICO_BENCH_ROUNDS ? d->rounds : 1;
    cfg.every = ICO_BENCH_EVERY;
    cfg.frameBudgetMs = d->frameBudgetMs;
    cfg.capMs = d->capMs;
    cfg.presentMode = rhi_present_mode_name();
    cfg.csvHeader = !s_csvHead;
    s_csvHead = 1;
    cfg.set = RD_BENCH_SET_ONE;
    cfg.picRounds = d->picRounds;
    cfg.picBudgetMs = d->picBudgetMs;
    cfg.k = d->k > 0 ? d->k : cfg.k; /* sized by the samples (diag179_plan.h) */
    cfg.d179PicOnly = d->picOnly;
    (void)rd_bench_run_kept(kept, n, tmp, &cfg, &cb, out, framesRun);
    rd_set_present_overlay(prev, prevUser);
    rd_set_present_overlay_top(prevTop, prevTopUser);
    if (!(out->stopped == RD_BENCH_LEFT && s_background)) {
        ico_audio_sdl_pause(0);
        ico_diag_watchdog_pause(0);
    }
    {
        const Uint64 dt = SDL_GetTicksNS() - t0;
        window_pace_paused(dt);
        s_pres.paceEnd = 0;
        s_pres.paceEndCpuNs = 0;
        memset(&s_pres.paceHist, 0, sizeof(s_pres.paceHist));
        s_pres.paceSlow = false;
        s_pres.skipRun.open = false;
        s_pres.cost = 0;
        s_pres.lastReturn = 0;
        window_timer_budget_reset();
        if (s_csv != NULL) {
            fflush(s_csv);
        }
        fprintf(stderr,
                "window: bench: ended (%s%s%s) after %.1f s: %d of %d frames, %d of %d variants "
                "with a timed replay, %d pictures compared and %d differing, %d differences "
                "saved this run; %s%s; every switch put back\n",
                rd_bench_stop_words(out->stopped), s_stopWhy != NULL ? ": " : "",
                s_stopWhy != NULL ? s_stopWhy : "", (double)dt / 1e9, *framesRun, n, out->ran,
                out->variants, out->picCompared, out->picDiffering, s_saves,
                s_csvName[0] ? "the tables in " : "no CSV", s_csvName[0] ? s_csvName : "");
    }
    ico_host_log_flush();
    return out->stopped;
}
#endif

void window_bench_pump(void)
{
#if ICO_DIAG179
    window_diag179_pump();
    return;
#endif
    const Uint64 now = SDL_GetTicksNS();

    window_held_pump(); /* the remote's held frames: their copies */

    if (!WINDOW_BENCH_DEFAULT) {
        return;
    }
    /* the live picture check: a picture of play armed and kept (window_live.h) */
    /* under ICO_RD_BENCH_OFF (the flicker hunt) the title's pictures are
       watched as play's: no bench runs there to hold them */
    window_live_pump(stage_no, (in_title() && !benchOff()) || in_pause(),
                     current_layout_id == ico_region_cur()->layout_scene);
    /* an armed frame the ring let go before its record came (a GPU-bound
       device: the record arrives several frames after its frame closed):
       the newest frame the ring holds in its place, said once a kind */
    if (s_pick.armed >= 0 && s_pick.armed != ICO_BENCH_PAUSE &&
        (s_pick.armed != ICO_BENCH_PLAY3 || in_play()) && !rd_frame_retained(s_pick.armedFrame)) {
        const uint32_t was = s_pick.armedFrame, newest = rd_frame_number();
        const int kind = s_pick.armed;
        if (ico_bench_pick_follow(&s_pick, newest, rd_frame_retained(newest)) &&
            (s_followSaid & (1u << kind)) == 0) {
            s_followSaid |= 1u << kind;
            fprintf(stderr,
                    "window: bench: %s: frame %u had left the renderer's ring (the last two "
                    "frames) before its record reached the bench (%u frames later): frame %u, "
                    "the newest it holds, taken in its place (said once a kind; %u moved so "
                    "far)\n",
                    ico_bench_kind_name(kind), was, newest - was, newest, s_pick.followed);
        }
    }
    /* an armed moment of the opening: kept while the renderer holds it; a
       lamps kind only when the frame's own commands draw the lamps' meshes
       into the glow's WORK2 (the frame may be the newest in place of the
       record's: a follow, the plan of another moment), so the glow's rows
       run on it; else the next lamps picture arms it again */
    if (s_pick.armed >= 0 && s_pick.armed < ICO_BENCH_PAUSE && in_opening() &&
        rd_frame_retained(s_pick.armedFrame)) {
        const int kind = s_pick.armed;
        uint32_t cls = 0;
        const int lamps = kind == ICO_BENCH_LAMPS_PLAIN || kind == ICO_BENCH_LAMPS_VOLUME;
        if (lamps && (!rd_frame_retained_classes(s_pick.armedFrame, &cls) ||
                      (cls & RD_BENCH_BIT(RD_BENCH_C_LAMPS)) == 0)) {
            if ((s_lampsRefused & (1u << kind)) == 0) {
                s_lampsRefused |= 1u << kind;
                fprintf(stderr,
                        "window: bench: %s: frame %u draws no lamps into the glow's WORK2 (its "
                        "commands' classes): not kept, the next lamps picture armed in its place "
                        "(said once a kind)\n",
                        ico_bench_kind_name(kind), s_pick.armedFrame);
            }
            s_pick.armed = -1;
        } else {
            ico_bench_pick_done(&s_pick, keep(kind, s_pick.armedFrame));
        }
    }
    /* an armed scene's frame: kept while the renderer holds it (the hall's
       only when it draws the statue or a guard; the arm moves on with the
       later pictures until one does) */
    if (ico_bench_kind_is_scene(s_pick.armed) && rd_frame_retained(s_pick.armedFrame)) {
        const int hall = s_pick.armed == ICO_BENCH_HALL43 || s_pick.armed == ICO_BENCH_HALL45;
        uint32_t statue = 0, guards = 0, aura = 0;

        if (s_pick.armed == ICO_BENCH_DEJA) {
            /* the deja vu scene: kept where an aura object is drawn (a
               Shadow into AURA_WORK: the aura's paste drawn whole), the arm
               moving on with the later pictures until one does */
            if (s_pick.armedFrame != s_dejaChecked) {
                s_dejaChecked = s_pick.armedFrame;
                if (rd_frame_retained_aura_objects(s_pick.armedFrame, &aura) && aura > 0) {
                    fprintf(stderr,
                            "window: bench: frame %u of stage %d draws %u aura objects (VU draws "
                            "into AURA_WORK): kept for the bench\n",
                            s_pick.armedFrame, stage_no, aura);
                    ico_bench_pick_done(&s_pick, keep(s_pick.armed, s_pick.armedFrame));
                }
            }
        } else if (!hall) {
            ico_bench_pick_done(&s_pick, keep(s_pick.armed, s_pick.armedFrame));
        } else if (s_pick.armedFrame != s_hallChecked) {
            s_hallChecked = s_pick.armedFrame;
            if (rd_frame_retained_named(s_pick.armedFrame, &statue, &guards) &&
                (statue > 0 || guards > 0)) {
                fprintf(stderr,
                        "window: bench: frame %u of stage %d draws the statue %u times and the "
                        "guards %u times: kept for the bench\n",
                        s_pick.armedFrame, stage_no, statue, guards);
                ico_bench_pick_done(&s_pick, keep(s_pick.armed, s_pick.armedFrame));
            }
        }
    }
    /* the armed play picture with the effects: kept while the renderer
       holds it and its own commands hold the effects needed (the frame may
       be the newest in place of the record's: read from the frame) */
    if (s_pick.armed == ICO_BENCH_EFFECTS && rd_frame_retained(s_pick.armedFrame)) {
        unsigned held = 0;
        char fx[96], need[96];
        if (s_pick.armedFrame != s_fxChecked) {
            s_fxChecked = s_pick.armedFrame;
            (void)rd_frame_retained_effects(s_pick.armedFrame, &held);
            if ((held & s_pick.fxNeed) == s_pick.fxNeed) {
                fprintf(stderr,
                        "window: bench: frame %u of stage %d holds %s (its commands' classes; "
                        "needed: %s): kept for the bench's rows of those effects\n",
                        s_pick.armedFrame, stage_no, ico_bench_fx_words(held, fx, sizeof(fx)),
                        ico_bench_fx_words(s_pick.fxNeed, need, sizeof(need)));
                s_pick.fxKept = held;
                ico_bench_pick_done(&s_pick, keep(s_pick.armed, s_pick.armedFrame));
            } else {
                s_pick.armed = -1; /* not this one: the next record arms it again */
            }
        }
    } else if (s_pick.armed == ICO_BENCH_EFFECTS) {
        s_pick.armed = -1; /* let go by the renderer: the next such picture arms it again */
    }
    /* the armed first room in play: kept while the renderer holds it, the
       game still in play, and its own commands hold the motion blur where
       its switch is on */
    if (s_pick.armed == ICO_BENCH_PLAY3 && in_play() && rd_frame_retained(s_pick.armedFrame)) {
        if (s_pick.armedFrame != s_play3Checked) {
            unsigned held = 0;
            const unsigned need = s_pick.fxNeed & ICO_BENCH_FX_MBLUR;
            char fx[96];
            s_play3Checked = s_pick.armedFrame;
            (void)rd_frame_retained_effects(s_pick.armedFrame, &held);
            if ((held & need) == need) {
                fprintf(stderr,
                        "window: bench: frame %u of stage %d is play in the first room (the play "
                        "layout, %u pictures of it in a row; it holds %s): kept, run first at the "
                        "next pause\n",
                        s_pick.armedFrame, stage_no, s_pick.play3Pics,
                        ico_bench_fx_words(held, fx, sizeof(fx)));
                ico_bench_pick_done(&s_pick, keep(s_pick.armed, s_pick.armedFrame));
            } else {
                s_pick.armed = -1; /* not this one: the next record arms it again */
            }
        }
    } else if (s_pick.armed == ICO_BENCH_PLAY3 && !in_play()) {
        s_pick.armed = -1; /* out of play: its next run of play arms it again */
    } else if (s_pick.armed == ICO_BENCH_PLAY3 && !rd_frame_retained(s_pick.armedFrame)) {
        s_pick.armed = -1; /* let go by the renderer: the next such picture arms it again */
    }
    /* the title after the opening: the opening's frames */
    if (in_title()) {
        s_titleSince = s_titleSince ? s_titleSince : now;
    } else {
        s_titleSince = 0;
    }
    if (s_titleSince && now - s_titleSince >= BENCH_TITLE_HOLD_NS && !s_remoteDrives &&
        !s_remoteKeeps && (s_firstHeld < s_nKept || window_live_held() > 0) && !benchOff()) {
        window_bench_kept("at the title");
        s_titleSince = 0;
        return;
    }
    /* a pause: the paused picture (and any frame still held) */
    if (in_pause()) {
        s_pauseSince = s_pauseSince ? s_pauseSince : now;
    } else {
        s_pauseSince = 0;
        s_pauseDone = 0;
    }
    if (s_pauseSince && !s_pauseDone && !s_remoteDrives && !s_remoteKeeps && !benchOff() &&
        now - s_pauseSince >= BENCH_PAUSE_HOLD_NS) {
        s_pauseDone = 1;
        /* the paused picture once a run; the scenes' frames held since */
        if (s_nKept < ICO_BENCH_FRAMES && (s_pick.used & (1u << ICO_BENCH_PAUSE)) == 0) {
            s_pick.used |= 1u << ICO_BENCH_PAUSE;
            (void)keep(ICO_BENCH_PAUSE, rd_frame_number());
        }
        window_bench_kept("at the pause");
    }
}

/* ------------------------------------------------------ the remote's side */

int window_bench_busy(int *runs)
{
    *runs = s_rep.runs;
    return s_rep.running;
}

void window_bench_report(WindowBenchReport *out)
{
    *out = s_rep;
    out->on = WINDOW_BENCH_DEFAULT && !BENCH_D179;
    out->kept = s_nKept;
    out->held = s_nKept - s_firstHeld;
    out->nList = 0;
    for (int i = 0; i < s_nKept && out->nList < (int)(sizeof(out->list) / sizeof(out->list[0]));
         i++) {
        out->list[out->nList].kind = s_kept[i].kind;
        out->list[out->nList].stage = s_keptStage[i];
        out->list[out->nList].number = s_kept[i].number;
        out->list[out->nList].held = i >= s_firstHeld;
        out->nList++;
    }
}

/* a frame's bytes into the kept list: 1 kept (the bench owns them), 0 not
   (freed) */
static int keep_given(int kind, void *buf, size_t len, uint32_t number, const char *from, int save,
                      char *why, size_t n)
{
    if (!WINDOW_BENCH_DEFAULT || BENCH_D179) {
        snprintf(why, n, "the bench is off in this build");
        free(buf);
        return 0;
    }
    if (s_rep.running) {
        snprintf(why, n, "a bench run is in progress");
        free(buf);
        return 0;
    }
    if (s_nKept >= ICO_BENCH_FRAMES) {
        snprintf(why, n,
                 "%d frames kept this run already (the bench's bound; a new start begins "
                 "again)",
                 ICO_BENCH_FRAMES);
        free(buf);
        return 0;
    }
    if (len == 0 || len > ICO_BENCH_FRAME_BYTES || s_bytesHeld + len > BENCH_BYTES_HELD) {
        snprintf(why, n, "%zu bytes, over the bench's bound of %u a frame or %zu held", len,
                 ICO_BENCH_FRAME_BYTES, BENCH_BYTES_HELD);
        free(buf);
        return 0;
    }
    if (!s_remoteKeeps) {
        /* the remote's frames run alone: the frames the bench kept by
           itself and has not run are let go, and it keeps none from here */
        const int let = s_nKept - s_firstHeld;
        for (int i = s_firstHeld; i < s_nKept; i++) {
            free((void *)s_kept[i].bytes);
            s_bytesHeld -= s_kept[i].len;
            s_kept[i].bytes = NULL;
            s_kept[i].len = 0;
        }
        s_nKept = s_firstHeld;
        s_pick.armed = -1;
        s_remoteKeeps = 1;
        fprintf(stderr,
                "window: bench: the remote keeps frames from here: %d frame%s the bench kept by "
                "itself and had not run let go; none kept by itself and no run at the title or "
                "the pause by itself for the rest of this process\n",
                let, let == 1 ? "" : "s");
    }
    s_kept[s_nKept].bytes = buf;
    s_kept[s_nKept].len = len;
    s_kept[s_nKept].kind = kind;
    s_kept[s_nKept].number = number;
    s_keptStage[s_nKept] = stage_no;
    s_nKept++;
    s_bytesHeld += len;
    if (kind >= 0 && kind < ICO_BENCH_KINDS) {
        s_pick.used |= 1u << kind; /* the bench's own pick takes no second one */
    }
    fprintf(stderr,
            "window: bench: kept %s: frame %u, stage %d, %zu bytes, %s (frame %d of at most %d "
            "this run)\n",
            ico_bench_kind_name(kind), number, stage_no, len, from, s_nKept, ICO_BENCH_FRAMES);
    snprintf(why, n, "kept as frame %d of at most %d", s_nKept, ICO_BENCH_FRAMES);
    if (save) {
        (void)save_kept(s_nKept - 1); /* bench-save */
    }
    return 1;
}

int window_bench_keep_now(int kind, char *why, size_t n)
{
    void *buf = NULL;
    size_t len = 0;
    uint32_t dumped = 0;
    const uint32_t newest = rd_frame_number();

    if (!rd_frame_retained(newest) || !rd_dump_retained_frame_mem(newest, &buf, &len, &dumped) ||
        buf == NULL) {
        snprintf(why, n, "the renderer no longer holds frame %u or could not copy it", newest);
        free(buf);
        return 0;
    }
    return keep_given(kind, buf, len, dumped, "taken by a command", 1, why, n);
}

/* an .rddump's own frame number (rd_dump.c's header: the magic, four words,
   gsW and gsH; version 10 on three words more, version 12 on the region's 8
   bytes; then the number), 0 where the bytes are too few or not a dump */
static uint32_t dump_number(const void *bytes, size_t len)
{
    const uint8_t *b = bytes;
    uint32_t ver, at, v;

    if (len < 12 || memcmp(b, "ICORDMP", 8) != 0) {
        return 0;
    }
    memcpy(&ver, b + 8, 4);
    at = 32u + (ver >= 10u ? 12u : 0u) + (ver >= 12u ? 8u : 0u);
    if (len < (size_t)at + 4u) {
        return 0;
    }
    memcpy(&v, b + at, 4);
    return v;
}

int window_bench_keep_bytes(int kind, void *bytes, size_t len, char *why, size_t n)
{
    return keep_given(kind, bytes, len, dump_number(bytes, len),
                      "read from a file by a command (the number its own)", 0, why, n);
}

int window_bench_save_to(const char *dir, char *why, size_t n)
{
    int wrote = 0, held = 0;

    if (!WINDOW_BENCH_DEFAULT || BENCH_D179) {
        snprintf(why, n, "the bench is off in this build");
        return -1;
    }
    if (dir == NULL || dir[0] == '\0' || strlen(dir) >= sizeof(s_saveDir)) {
        snprintf(why, n, "no folder for the frames");
        return -1;
    }
    snprintf(s_saveDir, sizeof(s_saveDir), "%s", dir);
    for (int i = s_firstHeld; i < s_nKept; i++) {
        held++;
        wrote += save_kept(i);
    }
    fprintf(stderr,
            "window: bench: bench-save: every frame kept from here also written to "
            "remote/frames/<kind>-<frame>.rddump for the rest of this process; %d of the %d held "
            "now written\n",
            wrote, held);
    snprintf(why, n,
             "every frame kept from here written to frames/<kind>-<frame>.rddump; %d of the %d "
             "held now written",
             wrote, held);
    return wrote;
}

int window_bench_run_now(void)
{
    return window_bench_run_rows(NULL);
}

int window_bench_run_rows(const IcoBenchRows *rows)
{
    if (!WINDOW_BENCH_DEFAULT || BENCH_D179 || s_rep.running ||
        (s_firstHeld >= s_nKept && window_live_held() == 0)) {
        return 0;
    }
    s_rowsSet = rows != NULL && rows->any;
    if (s_rowsSet) {
        char words[256];
        s_rows = *rows;
        fprintf(stderr,
                "window: bench: the rows chosen by the remote (bench-run %s): %s, the baseline "
                "with them on every kept frame\n",
                rows->text, ico_bench_rows_words(rows, words, sizeof(words)));
    }
    snprintf(s_rep.rowsChosen, sizeof(s_rep.rowsChosen), "%s", s_rowsSet ? rows->text : "all");
    window_bench_kept("by a command");
    s_rowsSet = 0;
    return 1;
}

void window_bench_remote_drives(int on)
{
    if ((on != 0) != s_remoteDrives) {
        s_remoteDrives = on != 0;
        fprintf(stderr, "window: bench: %s\n",
                s_remoteDrives ? "the remote drives the pad: no run at the title or the pause by "
                                 "itself while it does (bench-run runs the frames held)"
                               : "the remote let go of the pad: the runs at the title and the "
                                 "pause as before");
    }
}

void window_bench_stop(const char *why)
{
    snprintf(s_remoteWhy, sizeof(s_remoteWhy), "%s", why != NULL ? why : "a command");
    s_remoteStop = s_rep.running;
}

/* ------------------------------------------------ the picture on the screen
 * Every replay of the bench is presented as play presents one, and a priced
 * row changes the picture by design (a knock-out leaves the fog, the
 * softening or the aura out): shown, a person sees the picture flicker
 * between the rows.  So while the bench's overlay is up, the output is
 * covered first (opaque black) and the frame's baseline picture (DISPLAY
 * after its first untimed replay, rd_bench_run.c heldOut) drawn over the
 * presentation box, the same draw at every replay whatever the row: the
 * rows' pictures are drawn and timed as before (the picture check reads
 * DISPLAY, not the output), and the screen holds one picture a frame. */
static struct {
    RdTex tex;
    uint32_t w, h;
    int said;
} s_held;

static void bench_held(void *user, const uint8_t *rgba, uint32_t w, uint32_t h)
{
    (void)user;
    if (rgba == NULL || w == 0 || h == 0 || w > 4096u || h > 4096u) {
        return;
    }
    uint8_t *px = malloc((size_t)w * h * 4u);
    if (px == NULL) {
        return;
    }
    memcpy(px, rgba, (size_t)w * h * 4u);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        px[i * 4u + 3u] = 0x80; /* GS 1.0: the picture opaque (MODULATE, TCC RGBA) */
    }
    if (s_held.tex.id != 0 && s_held.w == w && s_held.h == h) {
        rd_update_texture(s_held.tex, px);
    } else {
        heldFree();
        s_held.tex = rd_create_texture(w, h, px, RD_TEXA_80_80, "bench held picture");
        s_held.w = s_held.tex.id != 0 ? w : 0;
        s_held.h = s_held.tex.id != 0 ? h : 0;
    }
    free(px);
    if (!s_held.said) {
        s_held.said = 1;
        fprintf(stderr,
                "window: bench: the screen holds each frame's baseline picture (%ux%u) while the "
                "bench runs, over an opaque cover: no row's picture is shown%s\n",
                w, h, s_held.tex.id != 0 ? "" : " (its texture not made: the cover alone)");
    }
}

static void heldFree(void)
{
    if (s_held.tex.id != 0) {
        rd_destroy_texture(s_held.tex);
    }
    s_held.tex = (RdTex){0};
    s_held.w = s_held.h = 0;
}

static void heldDraw(const RdOverlayCtx *ctx)
{
    if (ctx == NULL || ctx->outW == 0 || ctx->outH == 0) {
        return;
    }
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[1].x = (int32_t)ctx->outW * 16;
    v[1].y = (int32_t)ctx->outH * 16;
    v[0].q = v[1].q = 1.0f;
    v[0].rgba[3] = v[1].rgba[3] = 0x80; /* black, opaque */
    rd_overlay_prims(RD_PRIM_SPRITES, v, 2, (RdTex){0}, RD_BLEND_LERP_AS);
    if (s_held.tex.id == 0 || ctx->box.w == 0 || ctx->box.h == 0) {
        return;
    }
    memset(v, 0, sizeof(v));
    v[0].x = ctx->box.x * 16;
    v[0].y = ctx->box.y * 16;
    v[1].x = (ctx->box.x + (int32_t)ctx->box.w) * 16;
    v[1].y = (ctx->box.y + (int32_t)ctx->box.h) * 16;
    v[0].s = ctx->mirror ? (float)s_held.w * 16.0f : 0.0f;
    v[1].s = ctx->mirror ? 0.0f : (float)s_held.w * 16.0f;
    v[1].t = (float)s_held.h * 16.0f;
    v[0].q = v[1].q = 1.0f;
    for (int i = 0; i < 2; i++) {
        v[i].rgba[0] = v[i].rgba[1] = v[i].rgba[2] = v[i].rgba[3] = 0x80;
    }
    rd_overlay_prims(RD_PRIM_SPRITES, v, 2, s_held.tex, RD_BLEND_LERP_AS);
}

/* ICO_RD_BENCH_OFF=1 (a release candidate's run switch, no config key;
 * bench_plan.h ico_bench_off_word): the bench keeps no frame of its own
 * picks and never starts by itself (at the title, at a pause), so a run
 * that watches the presented pictures (tools/phone_shots.py flicker, the
 * flicker watch) sees the game's pictures alone: no held picture, no
 * banner; and the flicker watch looks at the title's pictures as at
 * play's (the opening and play are watched in every rc).  The live
 * check's pictures are still armed and the remote's bench-run still runs
 * what it is given.  Read once, its line once. */
static int benchOff(void)
{
    static int s_off = -1;
    if (s_off < 0) {
        const char *e = getenv("ICO_RD_BENCH_OFF");
        const int w = ico_bench_off_word(e);
        s_off = w == 1;
        if (w == 1) {
            fprintf(stderr,
                    "window: bench: ICO_RD_BENCH_OFF=%s: no frame kept by the bench's "
                    "picks and no run by itself (at the title or a pause) this run; the "
                    "flicker watch looks at the title's pictures as at play's\n",
                    e);
        } else if (w < 0) {
            fprintf(stderr,
                    "window: bench: ICO_RD_BENCH_OFF=%s is none of 0, 1, on, off: "
                    "the bench as the build has it\n",
                    e);
        }
    }
    return s_off;
}

/* The bench's top layer (rd_try_rows.h RD_TR_V125_FPS_PLAIN, _OUTLINE): while
 * one of the frame rate counter's rows is in force, the counter over the
 * bench's picture where play draws it (ui_host.c's top layer, ui_fps.h
 * ui_fps_draw_counter), plain or with the menu outline, its number stepping
 * once a second through 40 .. 59 as play's changes (a new strip each time in
 * the outlined form); nothing otherwise, so every other row and the
 * baseline draw no counter.  Counted as the row's (rd__tr_fps_note). */
#define BENCH_FPS_LOW 40
#define BENCH_FPS_SPAN 20

static void bench_top(const RdOverlayCtx *ctx, void *user)
{
    const int form = rd__tr_fps_row();

    (void)user;
    if (form < 0) {
        return;
    }
    const int n = BENCH_FPS_LOW + (int)((SDL_GetTicksNS() / 1000000000u) % BENCH_FPS_SPAN);
    ui_fps_draw_counter(ctx, n, form);
    rd__tr_fps_note();
}

#endif
