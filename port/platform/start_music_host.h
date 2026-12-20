/*
 * port/platform/start_music_host.h
 *
 * The start-up screen's music, the program's side (port/audio/start_music.h
 * for the track, the decoder and the state; docs/port/AUDIO.md, "Music
 * while the game prepares").
 *
 * The window installs it before its start-up screen can show
 * (start_music_wire_install).  From the screen's first draw in the start's
 * mode (start_screen.h START_EVENT_SHOWN; a change's screen only inside a
 * change session, start_music_host_change_begin below) with a disc known
 * (port/data/early_disc.h) and sound possible:
 *
 *  - a worker thread opens the track (Heal: the disc's adpcmFile record
 *    of the region's save music row, the file in DATA.DF) through the one
 *    mount the start-up screen's readers share (early_disc.h: the game's
 *    own when it is of the same disc, else the early mount the title
 *    letters share; taken on the main thread before the first worker and
 *    given back after the last has ended), then the finish sound (the
 *    menus' "decide" effect from the disc's sound bank, rendered once at
 *    the track's rate: start_music.h start_gong_parse, _render; a disc
 *    without it plays none, one line), then decodes one sector at a time
 *    into a stream of its own on the audio device (SDL_OpenAudioDeviceStream
 *    at the track's rate, on [audio] device's device or the default),
 *    START_MUSIC_QUEUE_MS ahead, the gain applied as it is queued; the
 *    stream opens only when the state's fade in starts (or for the finish
 *    sound alone, when the bar finishes before the music has begun) and
 *    closes after its fade out and the finish sound have played;
 *  - the symbol (start_screen.h start_screen_set_symbol_source) shows the
 *    setting; a tap or click inside its hit rectangle, a gamepad button
 *    other than the D-pad's Left and Right or the M key toggles it, the
 *    choice written to config.toml at once;
 *  - the level bar to the symbol's left shows the game's Master volume
 *    ([audio] volume, the Options > Audio > Volume row;
 *    start_music.h START_MASTER_KEY) and sets it: Left and Right (the
 *    D-pad's or the keyboard's arrows) lower and raise it a tenth as the
 *    Options row does (start_master_step), a tap or click on the bar sets
 *    the tenth under it and a drag follows the finger or the held mouse
 *    button; the music's own setting is not touched (Off stays Off); the
 *    music and the finish sound follow at once (the worker reads the
 *    volume for each chunk it queues, ramped across the chunk); on the
 *    main thread, as the setting is, the wiring writes it to config.toml
 *    and sets the game's output to it (set_master), so the game's sound
 *    starts at it and Options shows it.  There is no volume of the music's
 *    own;
 *  - SDL's audio subsystem is up from the first open to the release.
 *
 * The events: an SDL event filter (SDL_SetEventFilter) from the shown
 * event to the release takes, while the symbol shows, exactly these and
 * nothing else: a mouse button press inside the hit rectangle (not one SDL
 * made from a touch) and its release; a finger's touch inside it (not one
 * SDL made from the mouse), that finger's moves and its lift; the same
 * inside the level bar's hit rectangle, with the mouse's moves while that
 * button is held; any gamepad button press and its release; the M key's
 * press (no modifier, not a repeat) and its release; the Left and Right
 * arrow keys' presses (no modifier; repeats too) and their releases.  Everything else stays in SDL's queue in its
 * order for whoever reads it (the start-up screens take only quit, close
 * and key presses before the window loop opens; the game's first pump
 * gets the rest).  Gamepads: before the port's own pad layer opens them
 * (window_host.c, after the pipeline set) this opens each connected one
 * with SDL_OpenGamepad, for the button presses alone, and drops every
 * other event of those pads (their axes, sensors, touchpads, button
 * releases), which SDL makes only because of this open; at the pad
 * layer's open (start_music_host_pads_to_game) they are closed and their
 * events left alone from then on.
 *
 * The end in two steps (start_music.h).  The screen's
 * START_EVENT_GAME_NEXT (the bar finishes): the state fades out
 * (START_MUSIC_FADE_OUT_MS), the symbol goes, and with the music On the
 * finish sound is mixed in from the next chunk queued (start_gong_mix:
 * the music ducked over START_GONG_DUCK_MS, then the gong at
 * START_GONG_PEAK of the level; only within START_GONG_LATE_MS of the
 * event, else left out with a line); the worker closes its stream once
 * both have played and ends.  The release (start_music_release_for_game,
 * host_loop.c right before the game's ico_audio_host_init; the screen's
 * hidden event; a change's end) waits for nothing.  While the finish sound
 * is due or playing the worker is left to play it and the fade out to
 * their end (SDL3 opens each stream as a logical device of its own, so the
 * game's open does not clash with it and the game's sound starts or goes
 * on under the gong's tail: at most the effect's length, START_GONG_MAX_MS
 * at the very most).  Otherwise a stream still sounding is cut by its
 * worker (its queue dropped, START_MUSIC_CUT_MS of the same frames put
 * back ramped to silence, then closed); the window's close and a new
 * change cut a gong still playing the same way.  The filter removed, the
 * setting and the Master volume written; an ended worker joined at the release,
 * at the screen's hidden event (the game's first frame) or at the game's
 * sound start, none waiting; one still running joined at the next change
 * of graphics or the window's close
 * (start_music_host_end, at most START_MUSIC_CLOSE_WAIT_MS, then left
 * running: start_music_host_left), and SDL's audio quit only after a join.
 * The time it took logged.  Nothing that can wait (SDL's audio start, the
 * device's open, a disc read) runs under a lock a draw or the filter takes;
 * a draw reads atomics only.
 *
 * The toggle does not wait for the main thread: the filter flips an atomic
 * setting and wakes the worker (which stays for the whole screen, silent
 * while off), the config is written on the main thread at its next call.
 */
#ifndef PORT_PLATFORM_START_MUSIC_HOST_H
#define PORT_PLATFORM_START_MUSIC_HOST_H

#include <stddef.h>
#include <stdint.h>

#include "start_music.h"

#ifdef __cplusplus
extern "C" {
#endif

struct SDL_Window;
struct SDL_Condition;
struct SDL_Mutex;

/* how far ahead the worker queues, and the frames it decodes at a time */
#define START_MUSIC_QUEUE_MS 60
#define START_MUSIC_CHUNK_FRAMES 512
/* the frames put last kept for a cut's ramp: more than the queue holds at
   96 kHz (START_MUSIC_QUEUE_MS plus a chunk) */
#define START_MUSIC_RING_FRAMES 8192
/* after the last sound is put (a fade's end, a cut's ramp): the stream is
   closed once its queue is empty or this long after the queue's length has
   played, whichever comes first */
#define START_MUSIC_DRAIN_SLACK_MS 30.0
/* the window's close waits this long at most for the worker (its device's
   open, a disc read); past it the worker is left running with SDL's audio
   up under it, as out_sdl.c's OPEN_CLOSE_WAIT_MS for the game's own open
   (a test may set it shorter) */
#ifndef START_MUSIC_CLOSE_WAIT_MS
#define START_MUSIC_CLOSE_WAIT_MS 2000
#endif
/* the most gamepads opened for the toggle, and touches tracked */
#define START_MUSIC_PADS_MAX 8
#define START_MUSIC_FINGERS_MAX 8

/* The audio output (SDL's by default; a test's fake). */
typedef struct StartMusicOutput {
    int (*up)(void);    /* the audio subsystem up: 0, or -1 */
    void (*down)(void); /* and down again */
    /* a stream of stereo S16 at rate, playing, on the named device or the
       default ("" or NULL); NULL when none opens */
    void *(*open)(int rate, const char *device);
    int (*queued)(void *s); /* frames queued, not yet played */
    int (*put)(void *s, const int16_t *frames, int n);
    void (*close)(void *s);
    /* what is queued dropped (a cut, START_MUSIC_CUT_MS; NULL: the queue
       plays out instead) */
    void (*clear)(void *s);
    /* what is queued made playable to its end (SDL_FlushAudioStream: a
       stream resampling to the device's rate holds its last few frames back
       until more come or it is flushed, so its queue never reaches 0 on its
       own; NULL: nothing to do) */
    void (*flush)(void *s);
} StartMusicOutput;

/* The finish sound's bank as the source gives it: the bank's header and
   body (made with malloc; the host frees them) and the effect's program
   and tone in it. */
typedef struct StartGongBank {
    uint8_t *hd, *bd;
    size_t hdSize, bdSize;
    int prog, tone;
    char from[160]; /* where it was found, for the log */
} StartGongBank;

/* Where the track comes from (the disc by default; a test's own). */
typedef struct StartMusicSource {
    /* on the main thread before the first worker starts, once a start
       (NULL: none): what the workers read from (the disc's mount: vfs.h,
       mounting is not thread-safe); unmount on the main thread at the
       release, after the last worker has ended (never under a worker left
       behind) */
    void *(*mount)(void);
    void (*unmount)(void *mounted);
    /* the track and its reader ready (on the worker) from mounted: 0, or
       -1 with the reason in why; *what names the disc for the log */
    int (*open)(void *mounted, StartMusicTrack *t, StartMusicReadFn *read, void **user,
                const char **what, char *why, size_t whysize);
    void (*close)(void *user); /* the reader's own state (on the worker) */
    /* the finish sound's bank from mounted (on the worker, after open): 0
       with *bank filled, or -1 with the reason in why (the disc has no such
       effect: none plays); NULL: no finish sound */
    int (*gong)(void *mounted, StartGongBank *bank, char *why, size_t whysize);
} StartMusicSource;

/* What the program wires in. */
typedef struct StartMusicWiring {
    const StartMusicOutput *output; /* NULL: SDL's */
    const StartMusicSource *source;
    int (*disc_known)(void);     /* a disc named (early_disc.h) */
    int (*setting)(void);        /* [audio] start_music */
    void (*set_setting)(int on); /* written at once */
    /* the game's volumes as the config has them now, 0..1: [audio] volume
       (Master) and [audio] music, read on the main thread at each
       session's begin (NULL: 100 %); and the Master volume the player set
       on the screen (a tenth) written at once and put in force for the
       game's own output (main thread; NULL: not kept) */
    double (*master)(void);
    double (*music)(void);
    void (*set_master)(double volume);
    /* the game's own output paused (1) for a change of graphics and
       resumed (0) after it (start_music_host_change_begin, _end; the
       program's: ico_audio_sdl_pause_for with the change's own hold, so
       the Android lifecycle's pause and this one count: pause_hold.h);
       NULL: none */
    void (*pause_game)(int paused);
    int possible;       /* sound can play at all */
    const char *device; /* [audio] device ("" the default) */
    /* A test's clock and wait (NULL: SDL's, the program's).  ticks_ns: the
       time in ns, as SDL_GetTicksNS, for every time the music reads (the
       state's and the queue's, the toggle's, the close's deadline; not the
       release's own length for the log, which is the machine's).  wait:
       in place of SDL_WaitConditionTimeout(cv, m, ms), on the worker
       between two looks and on the main thread waiting for the worker's
       end: called with m held, back with it held, at a signal on cv or once
       ms have passed by the test's clock. */
    uint64_t (*ticks_ns)(void);
    void (*wait)(struct SDL_Condition *cv, struct SDL_Mutex *m, int ms);
} StartMusicWiring;

/* Installs the music on window w (its pixel scale for taps and clicks;
   NULL: 1:1): the start-up screen's listener and symbol source, the
   release hook.  Main thread, once. */
void start_music_host_install(struct SDL_Window *w, const StartMusicWiring *wiring);
/* The program's wiring (start_music_wire.c): the disc, the config, the
   environment's volumes and device, then start_music_host_install. */
void start_music_wire_install(struct SDL_Window *w);

/* Right before the port's pad layer opens the gamepads (window_host.c):
   the ones opened for the toggle closed, their events left alone. */
void start_music_host_pads_to_game(void);

/* "Changing the graphics" (window_switch.c ico_window_switch_backend: a
   Graphics API or card applied from Options, a switch back after one that
   did not start, the renderer made again in place): begin before the
   first window is made again, end after the last, on the main thread.
   The begin pauses the game's own output (wiring.pause_game) and opens a
   change session: the same music and finish sound as the start's, under
   the game's Master and Music volumes as the config has them then, silent
   when [audio] start_music is Off, through its own mount (the
   game's: early_disc.h), on SDL's audio as the game left it up (not
   brought up or down here), with no symbol, no event filter and no
   gamepads.  The change's screen (START_MODE_CHANGE) drives it as the
   start's screen drives the start's: its first draw starts the delay
   (START_MUSIC_DELAY_MS), its START_EVENT_GAME_NEXT the fade out and the
   finish sound; a second change screen in the same session (the switch
   back) goes on with the same session (its finish sound has played).  The
   end releases it as start_music_release_for_game does (the finish sound
   left to play out on its own stream, else a fade still sounding cut to
   START_MUSIC_CUT_MS by its worker; nothing waited for; the worker joined
   at the next begin or the window's close) and then resumes the game's
   output, which goes on where it stopped, under the gong's tail if it is
   still playing.  A change's screen outside a session ("Changing the display")
   does nothing here.  Each logged. */
void start_music_host_change_begin(void);
void start_music_host_change_end(void);

/* Tests: what happened.  The stream's state and the counts. */
typedef struct StartMusicHostStats {
    int installed, released, workerRunning, streamOpen, filterOn, padsOpen;
    int toggles;         /* toggles applied */
    int setting;         /* the setting now */
    double playedS;      /* seconds of music queued in all */
    char lastStop[96];   /* the last stop line's reason */
    char lastStart[512]; /* the last start line */
    int stopLines;       /* stop lines written (a session's, a failure's, no disc) */
    int sourceOpens;     /* the source's open called (one a worker) */
    double releaseMs;    /* how long start_music_release_for_game took */
    int cutFrames;       /* frames of the cut's ramp put (0: no cut) */
    int ending;          /* START_EVENT_GAME_NEXT seen */
    int saves;           /* the setting written (main thread, deferred from the toggles) */
    int joinedLater;     /* the release left the worker to end and joined it later */
    int on;              /* the setting as the symbol shows it (the filter's) */
    int workerDone;      /* the worker has ended on its own (joined at a later call) */
    int changes;         /* change sessions begun */
    int inChange;        /* a change session is open */
    int volume;          /* the Master volume now, thousandths (as the level bar shows it) */
    int volumeChanges;   /* changes of it applied (a line each batch) */
    int volumeSaves;     /* times it was written (main thread) */
    int gongLoaded; /* the session's finish sound: 1 rendered, -1 none (the reason logged), 0 not tried */
    int gongPlays;   /* finish sounds begun */
    int gongSkipped; /* finish sounds left out as too late */
    int gongFrames;  /* frames of the last one mixed */
    int gongClipped; /* samples of it held to full scale (0 by the mix's rule) */
    int tail;        /* the release left the reader to play the finish sound out */
} StartMusicHostStats;

void start_music_host_stats(StartMusicHostStats *out);
/* Tests: back to before the install (the filter removed, the worker
   ended). */
void start_music_host_reset(void);

/* The window closing (window_host.c ico_window_close, before SDL quits):
   when the start ended before the game's sound (a stop or a close during
   the start-up screen), the music released as for the game (silent, the
   worker joined, its stream closed, SDL's audio down, the filter off, the
   mount given back), with the stop line "the start was stopped"; nothing
   after a release.  Main thread. */
void start_music_host_end(void);
/* 1 when start_music_host_end left the worker running (its device's open
   or a read had not returned): the window's exit then quits every SDL
   subsystem but the audio and leaves that to the process's end, as for
   ico_audio_sdl_open_left (window_host.c ico_window_close). */
int start_music_host_left(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_PLATFORM_START_MUSIC_HOST_H */
