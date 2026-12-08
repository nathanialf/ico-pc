/*
 * port/platform/gfx_trial.h
 *
 * Android's renderer switch by a restart of the app (window_gfx_restart.c),
 * its decisions free of SDL, the game and the files, so a unit test checks
 * each (gfx_trial_test).
 *
 * SDL's Android driver has one window, on the activity's surface: once it
 * is destroyed, SDL_CreateWindow finds no native window ("Could not fetch
 * native window"), and a second try ended in an abort inside the system's
 * Java runtime.  A window made for Vulkan cannot take an OpenGL ES context
 * (SDL_WINDOW_OPENGL is a creation flag; SDL refuses both flags on one
 * window).  So on Android a switch between Vulkan and OpenGL ES restarts
 * the app on the new renderer:
 *
 *   1. Apply: the game's moment saved to the switch's own state file
 *      (state.h ICO_STATE_SLOT_SWITCH; the player's slots untouched), a
 *      marker written (this file's text: GFX_TRIAL_SWITCHING, from, to),
 *      the app started again (the player's settings are not written with
 *      the trial: the config holds the renderer before until Keep);
 *   2. the next start reads the marker (gfx_trial_start): it starts on the
 *      new renderer, writes GFX_TRIAL_STARTING before the renderer starts
 *      and GFX_TRIAL_ON_TRIAL once it is up, loads the switch's state at the
 *      title and puts the Graphics page in its "Keep these settings?"
 *      countdown (settings.h ui_settings_graphics_trial_resume);
 *   3. Keep: the marker and the state deleted, the setting written by the
 *      page; Revert or the countdown's end: the moment saved again, the
 *      marker GFX_TRIAL_REVERTING, one more restart onto the renderer
 *      before, which loads the state with no question;
 *   4. a trial start that never came up (GFX_TRIAL_STARTING read again: the
 *      process ended during it), a renderer that did not start
 *      (GFX_TRIAL_BACK, written by that start before its restart) or a run
 *      that ended during the countdown (GFX_TRIAL_ON_TRIAL read again):
 *      the next start is on the renderer before, with the failed box, the
 *      moment loaded; the setting is untouched.
 *
 * A start under one marker counts in `starts`; past GFX_TRIAL_MAX_STARTS
 * the marker is dropped as stale (a restart loop cannot outlive it).
 */
#ifndef ICO_PLATFORM_GFX_TRIAL_H
#define ICO_PLATFORM_GFX_TRIAL_H

#include <stddef.h>

/* the marker's phases (its text's `phase` word) */
typedef enum GfxTrialPhase {
    GFX_TRIAL_NONE = 0,  /* no marker */
    GFX_TRIAL_SWITCHING, /* asked: the next start is on `to` */
    GFX_TRIAL_STARTING,  /* the start on `to` is under way */
    GFX_TRIAL_ON_TRIAL,  /* `to` is up, the countdown runs */
    GFX_TRIAL_REVERTING, /* Revert or the countdown's end: the next start is on `from` */
    GFX_TRIAL_BACK,      /* `to` did not start: the next start is on `from`, with the box */
    GFX_TRIAL_PHASES
} GfxTrialPhase;

/* where the player was when Apply was chosen */
typedef enum GfxTrialOrigin {
    GFX_TRIAL_PLAY = 0, /* in the game, on the pause menu's pages: the switch's state holds it */
    GFX_TRIAL_TITLE     /* the title's Options: nothing to save, Options opens again */
} GfxTrialOrigin;

/* the most starts one marker may make (the trial's, one back) */
#define GFX_TRIAL_MAX_STARTS 3u
/* the marker's file, in the logs folder beside startup-activity.txt */
#define GFX_TRIAL_FILE "renderer-trial.txt"
/* the marker's text's version */
#define GFX_TRIAL_VERSION 1
#define GFX_TRIAL_NAME 16
#define GFX_TRIAL_VALUE 32
#define GFX_TRIAL_TEXT 512

typedef struct GfxTrial {
    int phase;                 /* GfxTrialPhase */
    char from[GFX_TRIAL_NAME]; /* the renderer before ("vulkan") */
    char to[GFX_TRIAL_NAME];   /* the renderer on trial ("opengles") */
    char value
        [GFX_TRIAL_VALUE]; /* the Graphics API row's value on trial ([video] backend at Keep) */
    char entry[GFX_TRIAL_VALUE]; /* the row's value the page found ([video] backend until Keep) */
    int origin;                  /* GfxTrialOrigin */
    int haveState;               /* the switch's state file holds the moment */
    unsigned starts;             /* the starts made under this marker */
    double askedAt;              /* when the restart was asked (seconds since the epoch) */
} GfxTrial;

/* What a start does with the marker it read. */
typedef struct GfxTrialStart {
    const char *backend; /* the renderer this start takes; NULL: the config's */
    int write;           /* 1: write `next` before the renderer starts; 0: delete the marker */
    GfxTrial next;       /* the marker to write */
    int loadState;       /* load the switch's state once the title is up */
    int prompt;          /* the countdown once back where the player was */
    int box;             /* the failed popup (UI_STR_GRAPHICS_FAILED: `failed`, `kept`) */
    const char *failed;  /* the renderer that did not start (box) */
    const char *kept;    /* the renderer this start runs (box) */
    const char *line;    /* why, for the log line */
} GfxTrialStart;

/* The phase's word in the text ("switching"), NULL out of range. */
const char *gfx_trial_phase_name(int phase);

/* The marker's text into out (n bytes): 0, or -1 when it does not fit. */
int gfx_trial_format(const GfxTrial *t, char *out, size_t n);
/* The marker from its text: 0, or -1 for a text that is not one (another
   version, a phase or name missing); *t is then GFX_TRIAL_NONE. */
int gfx_trial_parse(const char *text, GfxTrial *t);

/* The start's decision for the marker t (NULL or GFX_TRIAL_NONE: none). */
void gfx_trial_start(const GfxTrial *t, GfxTrialStart *out);

/* The renderer the start took came up: STARTING becomes ON_TRIAL (1: the
   marker changed, to be written), else nothing (0). */
int gfx_trial_up(GfxTrial *t);
/* The renderer the trial start took did not start: STARTING becomes BACK
   (1, to be written and the app started again), else 0. */
int gfx_trial_failed(GfxTrial *t);
/* Revert or the countdown's end on the trial: ON_TRIAL becomes REVERTING
   with haveState as the new save gave it (1), else 0. */
int gfx_trial_revert(GfxTrial *t, int haveState);

#endif /* ICO_PLATFORM_GFX_TRIAL_H */
