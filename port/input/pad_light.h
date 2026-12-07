/*
 * port/input/pad_light.h
 *
 * The light bar: the colour a controller's RGB light shows follows the
 * game (Yorda and a few events), the same colour on every pad that has such
 * a light.  Two parts, neither calls SDL, so the headless build and the
 * tests link them:
 *
 *   the colour   ico_pad_light_step: one Main tick of the game state
 *                (IcoPadLightIn) in, one RGB out, holding the cross-fades,
 *                the flash, the flicker, the swell, the pulse and the game
 *                over's fade; deterministic per tick.  host_loop.c feeds the
 *                program's copy (ico_pad_light_host_step) once per new Main
 *                tick from the game state's snapshot (ico_gamestate.h);
 *                while the game does not step (title, menus, movies, photo
 *                mode, the model viewer) or is paused nothing changes and
 *                the last colour stays, except that a game over's fade goes
 *                on through the game-over screen (which the game counts as
 *                paused).
 *   the sender   ico_pad_light_send: per pad slot, what to send and when
 *                (only a changed 8-bit colour, at most one send per
 *                ICO_PAD_LIGHT_SEND_MIN_MS, a new pad gets the colour at
 *                once, a failed send stops that pad until it reconnects,
 *                Off sends nothing); input_sdl.c calls it once a pump with
 *                SDL_SetGamepadLED behind the send function, for the slots
 *                whose capability record (pad_caps.h) says RGB light.
 *
 * The states, first match wins (the owner's table, docs/port/INPUT.md
 * "The light bar"):
 *   game over                 off: fades to black over GAME_OVER_FADE_MS
 *                             (on the game-over screen too), then off until
 *                             the next stage entry (Continue, a New Game,
 *                             the game's own load) or an exact state load
 *                             (ico_pad_light_rebase)
 *   taking a hit              RED, full, for HIT_MS, then the state under it
 *   idol doors opening        BLUE_WHITE flickering (FLICKER_PCT, a step
 *                             every FLICKER_STEP_MS) for the scene: until the
 *                             scene has held the boy and let him go, the
 *                             stage changes, an exact state load, or
 *                             IDOL_MAX_MS
 *   saving on a couch         WHITE swelling to full and back over SAVE_MS
 *   Yorda carried off         RED pulsing between PULSE_MIN_PCT and full,
 *                             one PULSE_MS period (a fixed pulse: the game
 *                             state has no sink depth)
 *   holding Yorda's hand      WHITE, full
 *   Yorda present, not held   WHITE at PRESENT_PCT
 *   Yorda not with the boy    AMBER at AWAY_PCT
 * The last four are states: a change between them cross-fades over
 * CROSSFADE_MS, as does the return from the idol doors and from the game
 * over; the hit's flash ends at once, the swell ends on the state under it.
 */
#ifndef ICO_PORT_INPUT_PAD_LIGHT_H
#define ICO_PORT_INPUT_PAD_LIGHT_H

#include <stddef.h>

#include "pad_caps.h" /* ICO_PAD_CAPS_SLOTS */

#ifdef __cplusplus
extern "C" {
#endif

/* --- the table (every figure; docs/port/INPUT.md lists them) ------------- */

/* the owner's colours, 0xRRGGBB */
#define ICO_PAD_LIGHT_RED 0xFF2010        /* taking a hit; Yorda carried off */
#define ICO_PAD_LIGHT_BLUE_WHITE 0xB0E0FF /* idol doors opening */
#define ICO_PAD_LIGHT_WHITE 0xFFF4E0      /* couch save; Yorda held; Yorda present */
#define ICO_PAD_LIGHT_AMBER 0xFF9A3C      /* Yorda not with the boy */
/* the owner's two levels, percent of the colour */
#define ICO_PAD_LIGHT_PRESENT_PCT 35 /* Yorda present, not held */
#define ICO_PAD_LIGHT_AWAY_PCT 30    /* Yorda not with the boy */
/* the owner's durations */
#define ICO_PAD_LIGHT_CROSSFADE_MS 1000      /* a change of state */
#define ICO_PAD_LIGHT_HIT_MS 300             /* the hit's flash */
#define ICO_PAD_LIGHT_SAVE_MS 2000           /* the couch save's swell, up and down */
#define ICO_PAD_LIGHT_GAME_OVER_FADE_MS 2000 /* the game over's fade to off */
/* the motions the owner named without a figure (the implementer's: the
   owner's rc check tunes them) */
#define ICO_PAD_LIGHT_PULSE_MS 2000       /* Yorda carried off: one slow pulse period */
#define ICO_PAD_LIGHT_PULSE_MIN_PCT 25    /* the pulse's low point */
#define ICO_PAD_LIGHT_FLICKER_STEP_MS 100 /* the idol doors' flicker: one level a step */
#define ICO_PAD_LIGHT_FLICKER_STEPS 8
#define ICO_PAD_LIGHT_FLICKER_PCT {100, 55, 90, 100, 35, 80, 100, 65}
#define ICO_PAD_LIGHT_IDOL_MAX_MS 30000 /* the idol doors' flicker at the longest */
/* the sender */
#define ICO_PAD_LIGHT_SEND_MIN_MS 100 /* at most 10 sends a second per pad */
/* a pad whose light is not reported at its open (a Bluetooth pad may
   report it later, and SDL raises no event for it): its properties read
   again this many times, this far apart, then given up (logged) */
#define ICO_PAD_LIGHT_CAPS_CHECKS 10
#define ICO_PAD_LIGHT_CAPS_EVERY_MS 1000
/* the light's summary line (ico_pad_light_summary): at most one this often,
   only when a colour was sent in it */
#define ICO_PAD_LIGHT_SUMMARY_MS 60000

/* What is sent when the port lets go of a pad's light (the option turned
   Off, the program quitting): ICO_PAD_LIGHT_LEAVE_AS_IS sends nothing, so
   the pad keeps the last colour sent until it is turned off (SDL resets
   nothing when a pad closes).  The owner's ruling decides it; a colour
   would be 0xRRGGBB here.  The one place it is set. */
#define ICO_PAD_LIGHT_LEAVE_AS_IS (-1)
#define ICO_PAD_LIGHT_RELEASE ICO_PAD_LIGHT_LEAVE_AS_IS

/* --- the colour ----------------------------------------------------------- */

typedef struct IcoPadLightRgb {
    unsigned char r, g, b;
} IcoPadLightRgb;

/* One Main tick of the game, as the light reads it */
typedef struct IcoPadLightIn {
    /* the game is in play this tick: its state valid, the boy there, not
       the title, not paused.  0: nothing changes (the last colour stays,
       no time passes); the counters below are still taken */
    int active;
    int tick_hz; /* Main ticks a second (ico_gs_tick_hz); <= 0 reads as 60 */
    int yorda_present, yorda_held, yorda_captured;
    int boy_held;      /* a scene holds the boy (the game reads none of his pad) */
    int stage_entered; /* a stage was entered this tick */
    /* the game over is under way in the game's memory (gameover_layout_flag:
       set at the switch to the game-over screen, cleared at the next
       scene); read by ico_pad_light_rebase only */
    int game_over_up;
    /* counters; an increase from the last tick is the event (the first
       tick only takes them) */
    unsigned int game_overs, hits, idol_doors, saves;
} IcoPadLightIn;

typedef struct IcoPadLight {
    int started; /* a tick has been taken */
    int has;     /* out holds a colour (the first active tick gives one) */
    IcoPadLightRgb out;
    unsigned int game_overs, hits, idol_doors, saves;
    int state;                /* the steady state now (ICO_PAD_LIGHT_STATE_*) */
    int state_ms;             /* in it, for the pulse */
    IcoPadLightRgb fade_from; /* the cross-fade's start */
    int fade_ms;              /* into the cross-fade; >= CROSSFADE_MS: done */
    int over;                 /* the game over: 1 fading, then off */
    int over_ms;
    IcoPadLightRgb over_from;
    int hit_ms; /* left of the hit's flash; 0 none */
    int idol;   /* the idol doors' flicker runs */
    int idol_ms;
    int idol_held; /* the scene has held the boy */
    int save;      /* the couch save's swell runs */
    int save_ms;
    /* the events begun (the summary line's): hit flashes, idol-door
       flickers, couch swells */
    unsigned int began_hits, began_idols, began_saves;
} IcoPadLight;

enum {
    ICO_PAD_LIGHT_STATE_AWAY = 0,
    ICO_PAD_LIGHT_STATE_PRESENT,
    ICO_PAD_LIGHT_STATE_HELD,
    ICO_PAD_LIGHT_STATE_CAPTURED,
    ICO_PAD_LIGHT_STATE_COUNT
};

void ico_pad_light_init(IcoPadLight *l);
/* One Main tick: the colour for it in *out; 1 when there is one, 0 before
   the first active tick (nothing to send yet).  Not active: the last colour
   stays and no time passes, except for a game over, whose fade to off goes
   on (the game-over screen is the game's pause, systemStatus[5]). */
int ico_pad_light_step(IcoPadLight *l, const IcoPadLightIn *in, IcoPadLightRgb *out);
/* A save state's exact load (state_host.c, after ico_gs_rebaseline), with
   the loaded game's tick in *in: the light's events follow the loaded
   game, not the one before.  The counters are taken as they are (no hit,
   save, idol doors or game over from the load itself), the hit's flash,
   the idol doors' flicker and the save's swell end, the game over ends, or
   for a state taken on the game-over screen (in->game_over_up) is off at
   once; the state's colour follows by a cross-fade from what is shown. */
void ico_pad_light_rebase(IcoPadLight *l, const IcoPadLightIn *in);
/* 0xRRGGBB at pct percent (0..100), each channel rounded */
IcoPadLightRgb ico_pad_light_scale(unsigned int rgb, int pct);

/* The program's copy: host_loop.c steps it once per new Main tick; the
   sender reads it (1 and *out once it has a colour) */
void ico_pad_light_host_step(const IcoPadLightIn *in);
int ico_pad_light_now(IcoPadLightRgb *out);
/* ico_pad_light_rebase on the program's copy (state_host.c, after an exact
   state load) */
void ico_pad_light_host_rebase(const IcoPadLightIn *in);
/* Tests: the program's copy back to its start */
void ico_pad_light_host_reset(void);
/* The program's copy's events begun since its start (0 before any step) */
void ico_pad_light_host_began(unsigned int *hits, unsigned int *idols, unsigned int *saves);

/* --- the sender ----------------------------------------------------------- */

/* Sends c to slot's light; first is 1 for the first colour sent to the pad
   since it opened (the caller's log line).  Returns 1 sent, 0 failed (and
   the reason in why, n bytes, for the failure's log line). */
typedef int (*IcoPadLightSendFn)(void *ctx, int slot, IcoPadLightRgb c, int first, char *why,
                                 size_t n);

typedef struct IcoPadLightSlot {
    int open; /* a pad is in the slot */
    int sent; /* a colour was sent to it since it opened (or since On) */
    int ever; /* sent at least once since it opened (the first-send log) */
    IcoPadLightRgb last;
    unsigned long long last_ms;
    int failed;                  /* a send failed: none until the pad reconnects */
    int checks;                  /* the light's capability checks made after the open */
    unsigned long long check_ms; /* when the next is due */
    /* the summary line's, since the last line: colours sent, the longest
       send call (ico_pad_light_sender_note_call), sends that failed */
    unsigned int sum_sends, sum_fails;
    unsigned long long sum_longest_ns;
} IcoPadLightSlot;

typedef struct IcoPadLightSender {
    IcoPadLightSlot slot[ICO_PAD_CAPS_SLOTS];
    int was_on;         /* the option at the last call */
    unsigned int fails; /* failed sends (the log's first 8, then every 100th) */
    /* the summary line: when the last was due, the events begun then */
    unsigned long long sum_ms;
    int sum_started;
    unsigned int sum_hits, sum_idols, sum_saves;
} IcoPadLightSender;

void ico_pad_light_sender_init(IcoPadLightSender *s);
/* A pad opened in slot at now_ms: it gets the current colour at the next
   ico_pad_light_send, whatever was sent before */
void ico_pad_light_sender_open(IcoPadLightSender *s, int slot, unsigned long long now_ms);
void ico_pad_light_sender_close(IcoPadLightSender *s, int slot);
/* Once a pump.  on: the option ([input] light_bar); has/c: the colour now
   (ico_pad_light_now); lights: bit n set when slot n's pad has an RGB
   light (its capability record).  Sends c to each such open slot whose
   last colour differs, at most once per ICO_PAD_LIGHT_SEND_MIN_MS, never
   after a failed send.  On turned Off: the release (ICO_PAD_LIGHT_RELEASE;
   leave as is sends nothing).  Returns the sends made. */
int ico_pad_light_send(IcoPadLightSender *s, unsigned long long now_ms, int on, int has,
                       IcoPadLightRgb c, unsigned int lights, IcoPadLightSendFn fn, void *ctx);
/* The program quits: the release to every open slot with a light that
   was driven (leave as is: nothing).  Returns the sends made. */
int ico_pad_light_release(IcoPadLightSender *s, unsigned int lights, IcoPadLightSendFn fn,
                          void *ctx);
/* A slot with no light reported: 1 when its properties should be read
   again now (ICO_PAD_LIGHT_CAPS_CHECKS times, ICO_PAD_LIGHT_CAPS_EVERY_MS
   apart, from its open), -1 once when the last check is spent (log it), 0
   otherwise; has_light stops the checks.  on: the option ([input]
   light_bar); Off makes no check and spends none, and the next comes
   ICO_PAD_LIGHT_CAPS_EVERY_MS after it turns On. */
int ico_pad_light_caps_check(IcoPadLightSender *s, int slot, unsigned long long now_ms,
                             int has_light, int on);
/* The send function's own time for one call to slot's pad (input_sdl.c:
   SDL_SetGamepadLED's), for the summary's longest call */
void ico_pad_light_sender_note_call(IcoPadLightSender *s, int slot, unsigned long long ns);
/* The summary line, at most once per ICO_PAD_LIGHT_SUMMARY_MS: 1 and the
   line's text (no newline) in buf when one is due and a pad was sent a
   colour or refused one since the last; the counts then start again.
   hits/idols/saves: the events begun so far (ico_pad_light_host_began).
   Example: "input: light bar: in the last 60 s gamepad slot 0 took 34
   colours (the longest call 0.04 ms, 0 refused); events begun: 2 hit
   flashes, 0 idol-door flickers, 0 couch swells" */
int ico_pad_light_summary(IcoPadLightSender *s, unsigned long long now_ms, unsigned int hits,
                          unsigned int idols, unsigned int saves, char *buf, size_t n);

#ifdef __cplusplus
}
#endif

#endif /* ICO_PORT_INPUT_PAD_LIGHT_H */
