/*
 * port/platform/start_music_host.c
 *
 * The start-up screen's music, the program's side (start_music_host.h).
 */
#include "start_music_host.h"

#include <SDL3/SDL.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_sdl_hints.h"
#include "start_screen.h"

/* the level bar's places are the Master volume's tenths */
_Static_assert(START_VOLUME_STEPS == START_MASTER_STEPS,
               "the level bar and the Master volume's steps");

/* --- SDL's output --------------------------------------------------------------- */

static int sdl_up(void)
{
    return SDL_InitSubSystem(SDL_INIT_AUDIO) ? 0 : -1;
}

static void sdl_down(void)
{
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

static SDL_AudioDeviceID sdl_find(const char *name)
{
    SDL_AudioDeviceID found = 0;
    SDL_AudioDeviceID *ids;
    int i, n = 0;

    ids = SDL_GetAudioPlaybackDevices(&n);
    for (i = 0; ids != NULL && i < n && found == 0; i++) {
        const char *s = SDL_GetAudioDeviceName(ids[i]);

        if (s != NULL && strcmp(s, name) == 0) {
            found = ids[i];
        }
    }
    SDL_free(ids);
    return found;
}

static void *sdl_open(int rate, const char *device)
{
    SDL_AudioSpec spec;
    SDL_AudioDeviceID id = 0;
    SDL_AudioStream *s = NULL;

    memset(&spec, 0, sizeof(spec));
    spec.format = SDL_AUDIO_S16LE;
    spec.channels = 2;
    spec.freq = rate;
    if (device != NULL && device[0] != '\0') {
        id = sdl_find(device);
    }
    if (id != 0) {
        s = SDL_OpenAudioDeviceStream(id, &spec, NULL, NULL);
    }
    if (s == NULL) {
        s = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    }
    if (s != NULL) {
        SDL_ResumeAudioStreamDevice(s);
    }
    return s;
}

static int sdl_queued(void *s)
{
    const int b = SDL_GetAudioStreamQueued((SDL_AudioStream *)s);

    return b > 0 ? b / 4 : 0;
}

static int sdl_put(void *s, const int16_t *frames, int n)
{
    return SDL_PutAudioStreamData((SDL_AudioStream *)s, frames, n * 4) ? 0 : -1;
}

static void sdl_close(void *s)
{
    SDL_DestroyAudioStream((SDL_AudioStream *)s);
}

static void sdl_clear(void *s); /* at the end */
static void sdl_flush(void *s); /* at the end */

static const StartMusicOutput k_sdl_output = {sdl_up,  sdl_down,  sdl_open,  sdl_queued,
                                              sdl_put, sdl_close, sdl_clear, sdl_flush};

/* --- the state ------------------------------------------------------------------- */

/* what made a toggle, for its line */
enum { TOG_KEY = 1, TOG_CLICK, TOG_TAP, TOG_PAD };

static const char *const k_tog_words[] = {"", "the M key", "a click on the symbol",
                                          "a tap on the symbol", "a gamepad button"};

/* what changed the volume, for its line */
enum { VOL_KEY = 1, VOL_PAD, VOL_CLICK, VOL_TAP };

static const char *const k_vol_words[] = {"", "the arrow keys", "a gamepad's Left or Right",
                                          "the mouse on the level bar",
                                          "a finger on the level bar"};

/* the keys held that the filter took (their releases are taken too) */
enum { KEY_M = 1, KEY_LEFT = 2, KEY_RIGHT = 4 };

#define HELD_MAX 16

static struct {
    int installed, released, stateInited;
    SDL_Window *win;
    StartMusicWiring w;
    const StartMusicOutput *out;
    SDL_Mutex *m;
    SDL_Condition *cv;
    /* under m: the state, the worker's flags, what the worker reports */
    StartMusicState st;
    int workerDone, workerQuit, streamOpen;
    double playedS;
    int stopLogged; /* the session's stop line is out */
    int failed;     /* a read error or no device: not tried again this start */
    int sessions;   /* streams opened */
    /* the start line: its fixed words and numbers are about 250
       characters, the track's path is cut at 96 and the disc's name at 48
       (StartMusicHostStats.lastStart has the same room) */
    char lastStop[96], lastStart[512];
    /* main thread */
    SDL_Thread *worker;
    void *mounted; /* the source's mount for the worker (main thread's) */
    int audioUp;
    int noDiscLogged;
    /* the filter's, under lock (it runs on whichever thread SDL adds an
       event on) */
    SDL_SpinLock lock;
    int filterOn;
    int active; /* the symbol shows: the toggle's events are taken */
    StartRectI hit;
    StartLayout lay; /* the layout last drawn (the level bar's place) */
    int layValid;
    float sx, sy; /* pixels per window point (mouse) */
    float pw, ph; /* the surface in pixels (touch) */
    SDL_FingerID fingers[START_MUSIC_FINGERS_MAX];
    int nFingers;
    unsigned mouseHeld;
    int keyHeld; /* KEY_* */
    /* the volume's drag: the mouse button holding it (0: none), the finger
       (volFingerOn) */
    unsigned volMouse;
    SDL_FingerID volFinger;
    int volFingerOn;

    struct {
        SDL_JoystickID id;
        Uint8 button;
    } held[HELD_MAX];

    int nHeld;
    SDL_JoystickID padIds[START_MUSIC_PADS_MAX];
    int nPads;
    int ownPads; /* the pads are this file's: their other events dropped */
    /* main thread: the gamepads opened for the toggle */
    SDL_Gamepad *pads[START_MUSIC_PADS_MAX];
    int padsHanded;
    /* atomics: toggles the filter took, and the kind of the last */
    int pending, pendingKind;
    /* the end in two steps (start_music.h): the game's start next seen
       (main thread), and under m what the stats report */
    int endingSeen;
    int stopLines, sourceOpens, cutFrames;
    double releaseMs;
    /* the toggle without the main thread (the filter runs on the thread
       that adds the event: Android's UI thread for a tap, a key or a pad
       button).  Atomics: wantOn the setting as the player sees it (the
       filter flips it), toggledAtNs the last toggle's time, toggleCount the
       toggles applied (the worker or the main thread), saveWant the setting
       to write (0 none, 1 off, 2 on: the main thread writes it) */
    int wantOn, toggleCount, saveWant;
    uint64_t toggledAtNs;
    /* main thread */
    SDL_ThreadID mainThread;
    int saves;
    int joinLater;       /* the release left the worker to end on its own */
    char releaseWhy[96]; /* under m: the stop line's reason a closing worker writes */
    /* atomics: the worker inside its device's open (no lock held); the
       symbol shown, for the drawers */
    int opening, symShown;
    /* main thread: the worker left running at the window's close */
    int left;
    /* a change session (start_music_host_change_begin .. _end): open, how
       many began, the game's output paused by it and since when */
    int change, changes, gamePaused;
    Uint64 pausedAtNs;
    /* the game's Master volume ([audio] volume).  Under the filter's lock:
       master, the value itself (the config's as read at the session's
       begin, a tenth once the player has moved it here).  Atomics: wantVol
       the same in thousandths, as the level bar shows it and the worker
       plays at; musicQ [audio] music in thousandths (read at the session's
       begin); volPending the changes not yet logged and volKind what made
       the last; saveVol the tenth to write plus 1 (0 none: the main thread
       writes it).  Main thread: the writes; under m: the batches logged */
    double master;
    int wantVol, musicQ, volPending, volKind, saveVol;
    int volSaves, volChanges;
    /* the finish sound.  Under m: endingAtMs the bar's finish (the music's
       clock), gongLoaded the session's (1 rendered, -1 none, 0 not tried),
       gongOver (played out, left out or none: nothing more will sound),
       gongPlays, gongSkipped, gongFrames, gongClipped for the stats; tail:
       the release left the worker to play it out (no quit asked); cutNow:
       whatever sounds is cut over START_MUSIC_CUT_MS (the window's close) */
    double endingAtMs;
    int gongLoaded, gongOver, gongPlays, gongSkipped, gongFrames, gongClipped;
    int tail, cutNow;
} s_m;

/* the clock and the wait (the wiring's for a test, else SDL's; at the end) */
static Uint64 ticks_ns(void);
static void cv_wait(int ms);

static double now_ms(void)
{
    return (double)ticks_ns() / 1e6;
}

/* a stop line, once a session */
static void stop_line(const char *why)
{
    char text[96];
    double played;

    SDL_LockMutex(s_m.m);
    if (s_m.stopLogged || s_m.sessions == 0) {
        SDL_UnlockMutex(s_m.m);
        return;
    }
    s_m.stopLogged = 1;
    s_m.stopLines++;
    played = s_m.playedS;
    snprintf(text, sizeof(text), "%s", why);
    snprintf(s_m.lastStop, sizeof(s_m.lastStop), "%s", why);
    SDL_UnlockMutex(s_m.m);
    fprintf(stderr, "audio: start-up music stopped (%s); played %.1f s\n", text, played);
}

/* a session's failure before or without a stream (a read error, no device) */
static void fail_line(const char *why)
{
    SDL_LockMutex(s_m.m);
    s_m.failed = 1;
    s_m.stopLines++;
    snprintf(s_m.lastStop, sizeof(s_m.lastStop), "%s", why);
    SDL_UnlockMutex(s_m.m);
    fprintf(stderr, "audio: start-up music stopped (%s); played 0.0 s\n", why);
}

/* --- the worker ------------------------------------------------------------------- */

/* the seconds one sector of the track plays */
static double sector_s(const StartMusicTrack *t)
{
    return (double)(START_MUSIC_SECTOR / (ADPCM_BLOCK_BYTES * (unsigned)t->channels)) *
           ADPCM_BLOCK_SAMPLES / (double)t->pitch;
}

/* the toggles without the main thread, and the setting's deferred write
   (at the end) */
static void apply_toggles(double now);
static void save_pending(void);
static int on_main(void);
static void finish_worker(int waitMs);
static void publish_symbol(void);
static void session_line(const char *when);
static int load_gong(const StartMusicTrack *t, StartGong *gong);
static double vol_master(void);
static double vol_music(void);
static void vol_read(void);

/* the cut's helpers (at the end) */
static void ring_keep(int16_t *ring, uint64_t *ringPut, const int16_t *frames, int n);
static int cut_ramp(void *stream, const int16_t *ring, uint64_t ringPut, int pitch, int16_t *chunk);

static int SDLCALL worker_main(void *arg)
{
    StartMusicTrack t;
    StartMusicReadFn read = NULL;
    void *user = NULL, *stream = NULL;
    const char *what = "";
    char why[200];
    StartMusicDecoder *d = NULL;
    int16_t chunk[START_MUSIC_CHUNK_FRAMES * 2];
    double drainEnd = 0.0;
    uint64_t frames = 0;
    /* the frames put last, as put (the gain in them), for a cut's ramp from
       the sound the device is about to take */
    int16_t *ring = NULL;
    uint64_t ringPut = 0;
    int cutDone = 0, draining = 0;
    double level = -1.0; /* the level of the chunk put last (under 0: none yet) */
    /* the finish sound: rendered (1), none (-1) or not tried; its play */
    StartGong gong;
    StartGongPlay play;
    int gongState = 0, gongBegun = 0, gongSkipped = 0, gongOn = 0, gongReported = 0;
    double gongAtMs = 0.0;
    int inChange;

    (void)arg;
    memset(&gong, 0, sizeof(gong));
    memset(&play, 0, sizeof(play));
    SDL_LockMutex(s_m.m);
    inChange = s_m.change; /* this worker's session, for its lines */
    SDL_UnlockMutex(s_m.m);
    /* normal priority: a few hundred microseconds a 60 ms queue, and the
       toggle's and the stop's effect waits for this thread, not for the
       main one (a low priority starves behind the start's busy threads) */
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_NORMAL);
    why[0] = '\0';
    for (;;) {
        double now = now_ms();
        int streaming, phase, quit, cut, ending, setting, sounding;
        double endingAt;

        apply_toggles(now); /* the filter's toggles, without the main thread */
        SDL_LockMutex(s_m.m);
        start_music_state_tick(&s_m.st, now);
        streaming = start_music_state_streaming(&s_m.st);
        phase = s_m.st.phase;
        quit = s_m.workerQuit;
        cut = s_m.st.cut || s_m.cutNow;
        ending = s_m.st.ending;
        setting = s_m.st.setting;
        endingAt = s_m.endingAtMs;
        publish_symbol();
        SDL_UnlockMutex(s_m.m);
        if (quit && stream == NULL) {
            break;
        }
        if (ending && setting && gongState == 1 && !gongBegun && !gongSkipped && !quit && !cut) {
            /* the bar has finished: the finish sound from the next chunk
               queued, unless this reader comes to it too late (it was busy
               with the disc or the device's open) */
            if (now - endingAt <= START_GONG_LATE_MS) {
                start_gong_play_begin(&play, &gong);
                gongBegun = 1;
                gongAtMs = now;
                SDL_LockMutex(s_m.m);
                s_m.gongPlays++;
                SDL_UnlockMutex(s_m.m);
            } else {
                gongSkipped = 1;
                SDL_LockMutex(s_m.m);
                s_m.gongSkipped++;
                s_m.gongOver = 1;
                SDL_UnlockMutex(s_m.m);
                fprintf(stderr,
                        "audio: start-up finish sound: left out (its reader was ready %.0f ms "
                        "after the bar finished, past the %.0f ms allowed)\n",
                        now - endingAt, START_GONG_LATE_MS);
            }
        }
        gongOn = gongBegun && !start_gong_play_done(&play) && !cutDone;
        sounding = streaming || gongOn;
        if (gongBegun && !gongOn && !gongReported) {
            /* the finish sound has been queued to its end (or cut) */
            gongReported = 1;
            SDL_LockMutex(s_m.m);
            s_m.gongOver = 1;
            s_m.gongFrames = play.at;
            s_m.gongClipped = play.clipped;
            SDL_UnlockMutex(s_m.m);
            fprintf(stderr,
                    "audio: start-up finish sound: played %.2f s of %.2f s%s, begun %.0f ms "
                    "after the bar finished%s\n",
                    (double)play.at / t.pitch, (double)gong.frames / t.pitch,
                    play.at < gong.frames ? " (cut)" : "", gongAtMs - endingAt,
                    play.clipped != 0 ? "; some samples were held to full scale" : "");
        }
        if (d == NULL && (setting || streaming)) {
            /* the track opened (DATA.DF's directory, the record) once the
               music is wanted: nothing read while the setting stays Off.
               No lock held: the disc's reads may wait */
            SDL_LockMutex(s_m.m);
            s_m.sourceOpens++;
            SDL_UnlockMutex(s_m.m);
            if (s_m.w.source == NULL ||
                s_m.w.source->open(s_m.mounted, &t, &read, &user, &what, why, sizeof(why)) != 0) {
                char line[240];

                snprintf(line, sizeof(line), "read error: %s", why[0] != '\0' ? why : "no source");
                fail_line(line);
                goto end;
            }
            d = malloc(sizeof(*d));
            ring = malloc(sizeof(int16_t) * 2u * START_MUSIC_RING_FRAMES);
            if (d == NULL || ring == NULL) {
                fail_line("read error: out of memory");
                goto end;
            }
            start_music_decoder_init(d, &t, read, user);
            /* the finish sound, rendered at the track's rate (its bank read
               here, before the stream opens: nothing is read at the bar's
               finish); a disc without it plays none */
            gongState = load_gong(&t, &gong);
            SDL_LockMutex(s_m.m);
            s_m.gongLoaded = gongState;
            s_m.gongOver = gongState != 1;
            SDL_UnlockMutex(s_m.m);
            continue; /* the state again: time passed in the reads */
        }
        if (d != NULL && stream == NULL && ((streaming && phase != SM_FADE_OUT) || gongOn) &&
            !quit) {
            /* opened with no lock held (a device's open may take seconds,
               or not return: a draw, the filter and the release never wait
               for it); a release meanwhile is seen after it, and what was
               opened is closed unused */
            __atomic_store_n(&s_m.opening, 1, __ATOMIC_RELEASE);
            stream = s_m.out->open(t.pitch, s_m.w.device);
            __atomic_store_n(&s_m.opening, 0, __ATOMIC_RELEASE);
            SDL_LockMutex(s_m.m);
            quit = s_m.workerQuit;
            SDL_UnlockMutex(s_m.m);
            if (quit) {
                if (stream != NULL) {
                    s_m.out->close(stream);
                    stream = NULL;
                }
                break;
            }
            if (stream == NULL) {
                fail_line("no audio device");
                break;
            }
            frames = 0;
            draining = 0;
            level = -1.0;
            SDL_LockMutex(s_m.m);
            s_m.streamOpen = 1;
            s_m.sessions++;
            s_m.stopLogged = 0;
            s_m.playedS = 0.0;
            snprintf(s_m.lastStart, sizeof(s_m.lastStart),
                     "Heal: %.96s (adpcmFile row %d of %.48s), %d Hz, %d "
                     "channel%s, looping from %.1f s to %.1f s (sectors %u to %u), level %.1f %% "
                     "of full scale (%.0f %% of it at Master %.0f %% and Music %.0f %%)%s",
                     t.path, t.row, what, t.pitch, t.channels, t.channels == 1 ? "" : "s",
                     (double)(t.loopStart / START_MUSIC_SECTOR) * sector_s(&t),
                     (double)(t.pass / START_MUSIC_SECTOR) * sector_s(&t),
                     (unsigned)(t.loopStart / START_MUSIC_SECTOR),
                     (unsigned)(t.pass / START_MUSIC_SECTOR),
                     start_music_level(vol_master(), vol_music()) * 100.0,
                     START_MUSIC_LEVEL * 100.0, vol_master() * 100.0, vol_music() * 100.0,
                     streaming ? "" : "; opened for the finish sound alone");
            SDL_UnlockMutex(s_m.m);
            fprintf(stderr, "audio: start-up music: %s\n", s_m.lastStart);
        }
        if (stream != NULL && cut && !cutDone) {
            /* the release cut a fade short: the queue replaced by its first
               START_MUSIC_CUT_MS ramped to silence */
            const int n = cut_ramp(stream, ring, ringPut, t.pitch, chunk);

            cutDone = 1;
            SDL_LockMutex(s_m.m);
            s_m.cutFrames = n;
            SDL_UnlockMutex(s_m.m);
        }
        if (stream != NULL) {
            const int target = t.pitch * START_MUSIC_QUEUE_MS / 1000;
            int q = s_m.out->queued(stream);

            if (sounding && !cutDone) {
                draining = 0; /* on again during a fade out: no close */
            }
            while (sounding && !cutDone && q < target) {
                const double t0 = now + (double)q * 1000.0 / t.pitch;
                const double t1 = t0 + (double)START_MUSIC_CHUNK_FRAMES * 1000.0 / t.pitch;
                /* the level at the Master volume now, reached across this
                   chunk from the last chunk's (the level bar moved) */
                const double lv = start_music_level(vol_master(), vol_music());
                double g0, g1;

                SDL_LockMutex(s_m.m);
                g0 = start_music_state_gain(&s_m.st, t0);
                g1 = start_music_state_gain(&s_m.st, t1);
                quit = s_m.workerQuit && !(s_m.st.cut || s_m.cutNow);
                SDL_UnlockMutex(s_m.m);
                if (quit) {
                    break;
                }
                if (!streaming) {
                    /* the finish sound alone: over silence */
                    memset(chunk, 0, sizeof(chunk));
                } else if (start_music_decode(d, chunk, START_MUSIC_CHUNK_FRAMES) < 0) {
                    stop_line("read error: the stream could not be read on");
                    SDL_LockMutex(s_m.m);
                    s_m.failed = 1;
                    SDL_UnlockMutex(s_m.m);
                    goto end;
                } else {
                    start_music_apply_gain(chunk, START_MUSIC_CHUNK_FRAMES,
                                           (level >= 0.0 ? level : lv) * g0, lv * g1);
                }
                level = lv;
                if (gongOn) {
                    start_gong_mix(&play, chunk, START_MUSIC_CHUNK_FRAMES, lv);
                    gongOn = !start_gong_play_done(&play);
                    sounding = streaming || gongOn;
                }
                ring_keep(ring, &ringPut, chunk, START_MUSIC_CHUNK_FRAMES);
                if (s_m.out->put(stream, chunk, START_MUSIC_CHUNK_FRAMES) != 0) {
                    stop_line("no audio device: the stream refused the music");
                    SDL_LockMutex(s_m.m);
                    s_m.failed = 1;
                    SDL_UnlockMutex(s_m.m);
                    goto end;
                }
                q += START_MUSIC_CHUNK_FRAMES;
                if (streaming) {
                    frames += START_MUSIC_CHUNK_FRAMES;
                }
                SDL_LockMutex(s_m.m);
                s_m.playedS = (double)frames / t.pitch;
                SDL_UnlockMutex(s_m.m);
            }
            if ((!sounding || cutDone || quit) && !draining) {
                /* the last sound is put: flushed so the stream can play it
                   to its end (a resampling stream holds its last frames
                   back otherwise, and its queue never empties), closed once
                   it has played */
                if (s_m.out->flush != NULL) {
                    s_m.out->flush(stream);
                }
                q = s_m.out->queued(stream);
                draining = 1;
                drainEnd = now + (double)q * 1000.0 / t.pitch + START_MUSIC_DRAIN_SLACK_MS;
            }
            if (draining && (q <= 0 || now_ms() >= drainEnd)) {
                char reason[96];

                s_m.out->close(stream);
                stream = NULL;
                draining = 0;
                SDL_LockMutex(s_m.m);
                s_m.streamOpen = 0;
                snprintf(reason, sizeof(reason), "%s", s_m.releaseWhy);
                SDL_UnlockMutex(s_m.m);
                if (cutDone || quit) {
                    stop_line(reason[0] != '\0' ? reason : "the screen ended");
                } else if (phase == SM_OFF) {
                    stop_line("turned off");
                } else if (ending) {
                    stop_line(inChange ? "faded out: the change of graphics is ending"
                                       : "faded out: the game's start is next");
                }
                if (cutDone || quit || phase == SM_DONE) {
                    break;
                }
                /* turned off: this worker stays, silent, for an On again */
            }
        } else if (!sounding && phase == SM_DONE) {
            break;
        }
        SDL_LockMutex(s_m.m);
        if (!s_m.workerQuit || stream != NULL) {
            /* a drain is looked at each 1 ms, a stream or a delay each
               10 ms, the music off each 100 ms; at once when the filter,
               the screen or the release signals */
            const int idle = stream == NULL && (phase == SM_OFF || !s_m.st.setting);

            cv_wait(draining ? 1 : idle ? 100 : 10);
        }
        SDL_UnlockMutex(s_m.m);
    }
end:
    if (stream != NULL) {
        s_m.out->close(stream);
        SDL_LockMutex(s_m.m);
        s_m.streamOpen = 0;
        SDL_UnlockMutex(s_m.m);
    }
    if (user != NULL && s_m.w.source != NULL && s_m.w.source->close != NULL) {
        s_m.w.source->close(user);
    }
    free(d);
    free(ring);
    if (gongBegun && !gongReported) {
        fprintf(stderr,
                "audio: start-up finish sound: played %.2f s of %.2f s (cut: its reader was "
                "stopped)\n",
                (double)play.at / t.pitch, (double)gong.frames / t.pitch);
    }
    start_gong_free(&gong);
    SDL_LockMutex(s_m.m);
    s_m.gongOver = 1;
    if (gongBegun) {
        s_m.gongFrames = play.at;
        s_m.gongClipped = play.clipped;
    }
    s_m.workerDone = 1;
    SDL_BroadcastCondition(s_m.cv);
    SDL_UnlockMutex(s_m.m);
    return 0;
}

/* the disc's mount for the workers, taken once a start (the first worker)
   and given back at the release, both on the main thread (vfs.h: mounting
   and unmounting are not thread-safe; early_disc.h: the one mount the
   start-up screen's readers share), so a toggle off and on again reads
   through the same mount */
static void unmount_disc(void)
{
    if (s_m.mounted != NULL && s_m.w.source != NULL && s_m.w.source->unmount != NULL) {
        s_m.w.source->unmount(s_m.mounted);
    }
    s_m.mounted = NULL;
}

/* the worker joined once it has ended (main thread) */
static void reap_worker(void)
{
    int done;

    if (s_m.worker == NULL) {
        return;
    }
    SDL_LockMutex(s_m.m);
    done = s_m.workerDone;
    SDL_UnlockMutex(s_m.m);
    if (done) {
        SDL_WaitThread(s_m.worker, NULL);
        s_m.worker = NULL;
        s_m.tail = 0;
    }
}

/* the worker started when the music may play (main thread) */
static void start_worker(void)
{
    int want;

    reap_worker();
    if (s_m.worker != NULL || s_m.released) {
        return;
    }
    SDL_LockMutex(s_m.m);
    /* not once the game's start is next: a disc named or a first draw only
       then (Android's first start, a quick start's first draw at "Starting
       the game") would bring SDL's audio up and read the disc for nothing */
    /* with the setting Off too: the worker then waits, silent, so an On
       from the filter starts the music without the main thread */
    want = s_m.st.discKnown && s_m.st.possible && s_m.st.shown && !s_m.st.hidden &&
           !s_m.st.ending && !s_m.failed;
    SDL_UnlockMutex(s_m.m);
    if (!want) {
        return;
    }
    if (!s_m.audioUp && !s_m.change) {
        /* the game's own device hints before SDL's audio starts and the
           first open: the physical device keeps the period of its first
           open, which may be this one (audio_sdl_hints.h); a change
           session plays on SDL's audio as the game keeps it up */
        ico_audio_sdl_device_hints();
        if (s_m.out->up() != 0) {
            fprintf(stderr, "audio: start-up music: no sound (%s)\n", SDL_GetError());
            SDL_LockMutex(s_m.m);
            s_m.st.possible = 0;
            SDL_UnlockMutex(s_m.m);
            return;
        }
        s_m.audioUp = 1;
    }
    if (s_m.mounted == NULL && s_m.w.source != NULL && s_m.w.source->mount != NULL) {
        s_m.mounted = s_m.w.source->mount();
    }
    SDL_LockMutex(s_m.m);
    s_m.workerDone = 0;
    s_m.workerQuit = 0;
    s_m.cutNow = 0;
    s_m.tail = 0;
    s_m.gongLoaded = 0;
    s_m.gongOver = 0;
    SDL_UnlockMutex(s_m.m);
    s_m.worker = SDL_CreateThread(worker_main, "ico-start-music", NULL);
    if (s_m.worker == NULL) {
        /* not tried again this start (one line) */
        SDL_LockMutex(s_m.m);
        s_m.failed = 1;
        SDL_UnlockMutex(s_m.m);
        fprintf(stderr, "audio: start-up music: no thread (%s)\n", SDL_GetError());
    }
}

/* --- the events -------------------------------------------------------------------- */

static int hit_px(float x, float y)
{
    const StartRectI *r = &s_m.hit;

    return r->w > 0 && r->h > 0 && x >= (float)r->x && y >= (float)r->y &&
           x < (float)(r->x + r->w) && y < (float)(r->y + r->h);
}

static int own_pad(SDL_JoystickID id)
{
    int i;

    for (i = 0; s_m.ownPads && i < s_m.nPads; i++) {
        if (s_m.padIds[i] == id) {
            return 1;
        }
    }
    return 0;
}

static int held_take(SDL_JoystickID id, Uint8 button)
{
    int i;

    for (i = 0; i < s_m.nHeld; i++) {
        if (s_m.held[i].id == id && s_m.held[i].button == button) {
            s_m.held[i] = s_m.held[--s_m.nHeld];
            return 1;
        }
    }
    return 0;
}

static int finger_index(SDL_FingerID f)
{
    int i;

    for (i = 0; i < s_m.nFingers; i++) {
        if (s_m.fingers[i] == f) {
            return i;
        }
    }
    return -1;
}

/* under the filter's lock: the Master volume set to v by what `how` names;
   1 when it changed.  The thousandths the level bar shows are the atomic
   the worker and the drawers read */
static int vol_set_locked(double v, int how, int *changedKind)
{
    if (v == s_m.master) {
        return 0;
    }
    s_m.master = v;
    __atomic_store_n(&s_m.wantVol, (int)(v * (double)START_VOLUME_FULL + 0.5), __ATOMIC_RELEASE);
    __atomic_store_n(&s_m.saveVol, start_master_tenth(v) + 1, __ATOMIC_RELEASE);
    *changedKind = how;
    return 1;
}

/* under the filter's lock: a tenth down or up, as the row Options > Audio >
   Volume steps (start_master_step) */
static int vol_step_locked(int dir, int how, int *changedKind)
{
    return vol_set_locked(start_master_step(s_m.master, dir), how, changedKind);
}

/* under the filter's lock: the tenth at a point of the level bar (pixels
   of the layout last drawn), -1 outside its hit rectangle (any: a drag,
   which goes on outside it) */
static int vol_at_locked(float x, float y, int any)
{
    if (!s_m.layValid || (!any && !start_screen_volume_hit(&s_m.lay, x, y))) {
        return -1;
    }
    return start_screen_volume_tenth_at(&s_m.lay, x);
}

/* under the filter's lock: the Master volume set to a tenth */
static int vol_tenth_locked(int tenth, int how, int *changedKind)
{
    return vol_set_locked((double)tenth / (double)START_MASTER_STEPS, how, changedKind);
}

/* SDL's filter: false takes the event out (start_music_host.h, the
   events); any thread */
static bool SDLCALL filter(void *user, SDL_Event *e)
{
    bool keep = true;
    int kind = 0, vol = 0, i, step;

    (void)user;
    SDL_LockSpinlock(&s_m.lock);
    switch (e->type) {
    case SDL_EVENT_KEY_DOWN:
        if (!s_m.active ||
            (e->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI | SDL_KMOD_SHIFT)) != 0) {
            break;
        }
        if (e->key.key == SDLK_M && !e->key.repeat) {
            s_m.keyHeld |= KEY_M;
            kind = TOG_KEY;
            keep = false;
        } else if (e->key.key == SDLK_LEFT || e->key.key == SDLK_RIGHT) {
            /* a step down or up (a held key's repeats too) */
            const int dir = e->key.key == SDLK_LEFT ? -1 : 1;

            s_m.keyHeld |= dir < 0 ? KEY_LEFT : KEY_RIGHT;
            (void)vol_step_locked(dir, VOL_KEY, &vol);
            keep = false;
        }
        break;
    case SDL_EVENT_KEY_UP:
        i = e->key.key == SDLK_M       ? KEY_M
            : e->key.key == SDLK_LEFT  ? KEY_LEFT
            : e->key.key == SDLK_RIGHT ? KEY_RIGHT
                                       : 0;
        if (i != 0 && (s_m.keyHeld & i)) {
            s_m.keyHeld &= ~i;
            keep = false;
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (!s_m.active || e->button.which == SDL_TOUCH_MOUSEID || e->button.button >= 32) {
            break;
        }
        if (hit_px(e->button.x * s_m.sx, e->button.y * s_m.sy)) {
            s_m.mouseHeld |= 1u << e->button.button;
            kind = TOG_CLICK;
            keep = false;
        } else if ((step = vol_at_locked(e->button.x * s_m.sx, e->button.y * s_m.sy, 0)) >= 0) {
            /* the level bar: the tenth under the click, and a drag while held */
            s_m.mouseHeld |= 1u << e->button.button;
            if (s_m.volMouse == 0) {
                s_m.volMouse = 1u << e->button.button;
            }
            (void)vol_tenth_locked(step, VOL_CLICK, &vol);
            keep = false;
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (s_m.volMouse != 0 && e->motion.which != SDL_TOUCH_MOUSEID) {
            step = vol_at_locked(e->motion.x * s_m.sx, e->motion.y * s_m.sy, 1);
            if (step >= 0) {
                (void)vol_tenth_locked(step, VOL_CLICK, &vol);
            }
            keep = false;
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e->button.button < 32 && (s_m.mouseHeld & (1u << e->button.button)) &&
            e->button.which != SDL_TOUCH_MOUSEID) {
            s_m.mouseHeld &= ~(1u << e->button.button);
            if (s_m.volMouse == 1u << e->button.button) {
                s_m.volMouse = 0;
            }
            keep = false;
        }
        break;
    case SDL_EVENT_FINGER_DOWN:
        if (!s_m.active || e->tfinger.touchID == SDL_MOUSE_TOUCHID ||
            s_m.nFingers >= START_MUSIC_FINGERS_MAX) {
            break;
        }
        if (hit_px(e->tfinger.x * s_m.pw, e->tfinger.y * s_m.ph)) {
            s_m.fingers[s_m.nFingers++] = e->tfinger.fingerID;
            kind = TOG_TAP;
            keep = false;
        } else if ((step = vol_at_locked(e->tfinger.x * s_m.pw, e->tfinger.y * s_m.ph, 0)) >= 0) {
            /* the level bar: the tenth under the finger, and its drag */
            s_m.fingers[s_m.nFingers++] = e->tfinger.fingerID;
            if (!s_m.volFingerOn) {
                s_m.volFingerOn = 1;
                s_m.volFinger = e->tfinger.fingerID;
            }
            (void)vol_tenth_locked(step, VOL_TAP, &vol);
            keep = false;
        }
        break;
    case SDL_EVENT_FINGER_MOTION:
        if (finger_index(e->tfinger.fingerID) >= 0) {
            if (s_m.volFingerOn && s_m.volFinger == e->tfinger.fingerID &&
                (step = vol_at_locked(e->tfinger.x * s_m.pw, e->tfinger.y * s_m.ph, 1)) >= 0) {
                (void)vol_tenth_locked(step, VOL_TAP, &vol);
            }
            keep = false;
        }
        break;
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        i = finger_index(e->tfinger.fingerID);
        if (i >= 0) {
            s_m.fingers[i] = s_m.fingers[--s_m.nFingers];
            if (s_m.volFingerOn && s_m.volFinger == e->tfinger.fingerID) {
                s_m.volFingerOn = 0;
            }
            keep = false;
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (s_m.active && s_m.nHeld < HELD_MAX) {
            s_m.held[s_m.nHeld].id = e->gbutton.which;
            s_m.held[s_m.nHeld].button = e->gbutton.button;
            s_m.nHeld++;
            if (e->gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT ||
                e->gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                /* Left and Right: a tenth down or up */
                (void)vol_step_locked(e->gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT ? -1 : 1,
                                      VOL_PAD, &vol);
            } else {
                kind = TOG_PAD;
            }
            keep = false;
        } else if (own_pad(e->gbutton.which)) {
            keep = false;
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        if (held_take(e->gbutton.which, e->gbutton.button) || own_pad(e->gbutton.which)) {
            keep = false;
        }
        break;
    /* the rest of a pad opened here only for the toggle: SDL sends it only
       because of that open */
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        keep = !own_pad(e->gaxis.which);
        break;
    case SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_UP:
        keep = !own_pad(e->gtouchpad.which);
        break;
    case SDL_EVENT_GAMEPAD_SENSOR_UPDATE:
        keep = !own_pad(e->gsensor.which);
        break;
    case SDL_EVENT_GAMEPAD_UPDATE_COMPLETE:
        keep = !own_pad(e->gdevice.which);
        break;
    case SDL_EVENT_JOYSTICK_AXIS_MOTION:
        keep = !own_pad(e->jaxis.which);
        break;
    case SDL_EVENT_JOYSTICK_BALL_MOTION:
        keep = !own_pad(e->jball.which);
        break;
    case SDL_EVENT_JOYSTICK_HAT_MOTION:
        keep = !own_pad(e->jhat.which);
        break;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
    case SDL_EVENT_JOYSTICK_BUTTON_UP:
        keep = !own_pad(e->jbutton.which);
        break;
    case SDL_EVENT_JOYSTICK_UPDATE_COMPLETE:
        keep = !own_pad(e->jdevice.which);
        break;
    default:
        break;
    }
    SDL_UnlockSpinlock(&s_m.lock);
    if (vol != 0) {
        /* the Master volume moved: the worker reads it at its next chunk,
           the drawers at their next picture; the write and the line are
           left to the main thread and the worker, as a toggle's.  The
           music's own setting is not touched: Off stays Off */
        __atomic_store_n(&s_m.volKind, vol, __ATOMIC_RELAXED);
        __atomic_fetch_add(&s_m.volPending, 1, __ATOMIC_ACQ_REL);
        __atomic_store_n(&s_m.toggledAtNs, ticks_ns(), __ATOMIC_RELEASE);
        SDL_SignalCondition(s_m.cv);
        start_screen_request_redraw();
    }
    if (kind != 0) {
        /* the toggle takes effect from this thread: the setting the symbol
           shows flipped, the worker woken to apply it (its fade starts within
           its queue's 60 ms), the drawers asked for a picture; nothing here
           waits for the main thread or writes a file */
        const int on = __atomic_xor_fetch(&s_m.wantOn, 1, __ATOMIC_ACQ_REL);

        /* the value to write, as the player sees it (the main thread
           writes it at its next call) */
        __atomic_store_n(&s_m.saveWant, on ? 2 : 1, __ATOMIC_RELEASE);
        __atomic_store_n(&s_m.toggledAtNs, ticks_ns(), __ATOMIC_RELEASE);
        __atomic_store_n(&s_m.pendingKind, kind, __ATOMIC_RELAXED);
        __atomic_fetch_add(&s_m.pending, 1, __ATOMIC_ACQ_REL);
        SDL_SignalCondition(s_m.cv);
        start_screen_request_redraw();
    }
    return keep;
}

static void filter_on(void)
{
    if (!s_m.filterOn) {
        s_m.filterOn = 1;
        SDL_SetEventFilter(filter, NULL);
    }
}

static void filter_off(void)
{
    if (s_m.filterOn) {
        s_m.filterOn = 0;
        SDL_SetEventFilter(NULL, NULL);
    }
}

static void pads_open(void)
{
    SDL_JoystickID *ids;
    int i, n = 0, k = 0;

    if (s_m.padsHanded || s_m.nPads > 0) {
        return;
    }
    ids = SDL_GetGamepads(&n);
    for (i = 0; ids != NULL && i < n && k < START_MUSIC_PADS_MAX; i++) {
        SDL_Gamepad *g = SDL_OpenGamepad(ids[i]);

        if (g != NULL) {
            s_m.pads[k] = g;
            SDL_LockSpinlock(&s_m.lock);
            s_m.padIds[k] = ids[i];
            SDL_UnlockSpinlock(&s_m.lock);
            k++;
        }
    }
    SDL_free(ids);
    SDL_LockSpinlock(&s_m.lock);
    s_m.nPads = k;
    s_m.ownPads = k > 0;
    SDL_UnlockSpinlock(&s_m.lock);
}

static void pads_close(void)
{
    int i, n;

    SDL_LockSpinlock(&s_m.lock);
    n = s_m.nPads;
    s_m.ownPads = 0;
    s_m.nPads = 0;
    SDL_UnlockSpinlock(&s_m.lock);
    for (i = 0; i < n; i++) {
        if (s_m.pads[i] != NULL) {
            SDL_CloseGamepad(s_m.pads[i]);
            s_m.pads[i] = NULL;
        }
    }
}

void start_music_host_pads_to_game(void)
{
    s_m.padsHanded = 1;
    pads_close();
}

/* --- the screen's side (main thread) ----------------------------------------------- */

/* the hit rectangle and the scales from the layout the drawers noted */
static void update_hit(int active)
{
    StartLayout L;
    float sx = 1.0f, sy = 1.0f, pw, ph;
    int have = start_screen_noted_layout(&L);

    pw = have ? (float)L.surfaceW : 0.0f;
    ph = have ? (float)L.surfaceH : 0.0f;
    if (s_m.win != NULL) {
        int w = 0, h = 0, ww = 0, wh = 0;

        if (SDL_GetWindowSizeInPixels(s_m.win, &w, &h) && SDL_GetWindowSize(s_m.win, &ww, &wh) &&
            w > 0 && h > 0 && ww > 0 && wh > 0) {
            sx = (float)w / (float)ww;
            sy = (float)h / (float)wh;
            if (!have) {
                pw = (float)w;
                ph = (float)h;
            }
        }
        /* a touch (0..1 of the window) scaled by the surface of the layout
           last drawn, the one the hit rectangle belongs to: a rotation
           counts from the first picture drawn in it */
    }
    SDL_LockSpinlock(&s_m.lock);
    if (have) {
        s_m.hit = L.symbolHit;
        s_m.lay = L;
        s_m.layValid = 1;
    }
    s_m.sx = sx;
    s_m.sy = sy;
    s_m.pw = pw;
    s_m.ph = ph;
    s_m.active = active && have;
    SDL_UnlockSpinlock(&s_m.lock);
}

/* main thread: a disc named meanwhile taken in, the toggles not yet
   applied (no worker yet), the setting written, the worker started, the hit
   rectangle from the layout last drawn */
static void poll(void)
{
    const double now = now_ms();
    int symbol;

    reap_worker();
    save_pending();
    if (s_m.released || !s_m.stateInited) {
        return;
    }
    if (s_m.w.disc_known != NULL && s_m.w.disc_known()) {
        SDL_LockMutex(s_m.m);
        if (!s_m.st.discKnown) {
            start_music_state_disc(&s_m.st, now);
        }
        SDL_UnlockMutex(s_m.m);
    }
    apply_toggles(now);
    save_pending();
    start_worker();
    SDL_LockMutex(s_m.m);
    symbol = start_music_state_symbol(&s_m.st);
    publish_symbol();
    SDL_UnlockMutex(s_m.m);
    update_hit(symbol);
}

/* any thread, at each draw: atomics only (the symbol shown, the setting,
   the toggle's time), so a draw never waits for the worker, the disc or
   the device; on the main thread the hit rectangle from the layout last
   drawn too (the filter's spinlock, held only for the copy) */
static void symbol_source(StartSymbol *out, void *user)
{
    uint64_t at;
    int shownNow = __atomic_load_n(&s_m.symShown, __ATOMIC_ACQUIRE);

    (void)user;
    if (on_main()) {
        update_hit(shownNow);
    }
    if (!shownNow) {
        return;
    }
    out->shown = 1;
    out->on = __atomic_load_n(&s_m.wantOn, __ATOMIC_ACQUIRE);
    out->hasVolume = 1;
    out->volume = __atomic_load_n(&s_m.wantVol, __ATOMIC_ACQUIRE);
    at = __atomic_load_n(&s_m.toggledAtNs, __ATOMIC_ACQUIRE);
    out->level = start_screen_symbol_level(at != 0 ? (double)(ticks_ns() - at) / 1e6 : -1.0);
}

static void shown(void)
{
    const double now = now_ms();

    SDL_LockMutex(s_m.m);
    if (!s_m.stateInited) {
        start_music_state_init(&s_m.st, s_m.w.setting != NULL ? s_m.w.setting() : 1,
                               s_m.w.possible);
        s_m.stateInited = 1;
        vol_read();
        session_line(s_m.change ? "the change of graphics" : "the start");
        __atomic_store_n(&s_m.wantOn, s_m.st.setting, __ATOMIC_RELEASE);
        if (s_m.endingSeen) {
            start_music_state_ending(&s_m.st, now); /* the screen stays silent */
        }
    }
    start_music_state_shown(&s_m.st, now);
    if (s_m.w.disc_known != NULL && s_m.w.disc_known()) {
        start_music_state_disc(&s_m.st, now);
    }
    publish_symbol();
    SDL_UnlockMutex(s_m.m);
    if (!s_m.w.possible || s_m.endingSeen) {
        return; /* no symbol, no toggle and no music from here (game next) */
    }
    if (!s_m.change) {
        /* the symbol's toggle: the start's screen only */
        filter_on();
        pads_open();
    }
    poll();
}

/* the music ended for good, without waiting: the filter off, the pads
   closed, the setting and the Master volume written.  With keepTail and the
   finish sound due or playing (the bar finished, the music On, the gong
   rendered and not over), the worker is left to play it and the fade out
   to their end, then closes its stream and ends on its own.  Otherwise
   silent: a stream still sounding cut to START_MUSIC_CUT_MS by its worker,
   which then closes it and ends.  A worker that has ended joined now (its
   mount given back, SDL's audio down), one still ending joined later
   (finish_worker: the screen's hidden event, the game's sound start, the
   next change, the window's close); the time it took logged (main thread) */
static void release_with(const char *why, int keepTail)
{
    const Uint64 t0 = SDL_GetTicksNS();
    int done = 1, setting = 0, shownBefore = 0, disc = 0, cut = 0, wasOpen, tail = 0;
    double ms;

    if (!s_m.installed || s_m.released) {
        return;
    }
    apply_toggles(now_ms());
    SDL_LockMutex(s_m.m);
    s_m.released = 1; /* under m: the worker's publish_symbol reads it */
    wasOpen = s_m.streamOpen;
    snprintf(s_m.releaseWhy, sizeof(s_m.releaseWhy), "%s", why);
    done = s_m.worker == NULL || s_m.workerDone;
    tail = keepTail && !done && s_m.stateInited && s_m.st.ending && s_m.st.setting &&
           s_m.gongLoaded == 1 && !s_m.gongOver && !s_m.workerQuit;
    if (s_m.stateInited) {
        if (!tail) {
            cut = start_music_state_cut(&s_m.st, now_ms());
        }
        setting = s_m.st.setting;
        shownBefore = s_m.st.shown;
        disc = s_m.st.discKnown;
    }
    if (!tail) {
        s_m.workerQuit = 1;
    }
    __atomic_store_n(&s_m.symShown, 0, __ATOMIC_RELEASE);
    SDL_BroadcastCondition(s_m.cv);
    SDL_UnlockMutex(s_m.m);
    s_m.tail = tail;
    if (done) {
        finish_worker(0);
    } else {
        s_m.joinLater = 1;
    }
    filter_off();
    pads_close();
    save_pending();
    if (done) {
        stop_line(why);
    }
    if (shownBefore && setting && !disc && s_m.w.possible && !s_m.noDiscLogged) {
        s_m.noDiscLogged = 1;
        fprintf(stderr, "audio: start-up music stopped (no disc: none was known before the "
                        "game started); played 0.0 s\n");
        SDL_LockMutex(s_m.m);
        s_m.stopLines++;
        snprintf(s_m.lastStop, sizeof(s_m.lastStop), "no disc");
        SDL_UnlockMutex(s_m.m);
    }
    ms = (double)(SDL_GetTicksNS() - t0) / 1e6;
    SDL_LockMutex(s_m.m);
    s_m.releaseMs = ms;
    SDL_UnlockMutex(s_m.m);
    fprintf(stderr, "audio: start-up music: released in %.1f ms (%s%s)\n", ms,
            done             ? "silent already, its reader joined"
            : tail           ? "the finish sound still playing: its reader plays it out, closes "
                               "its stream and is joined "
            : wasOpen && cut ? "the music still sounding: cut over 5 ms by its reader, which "
                               "closes its stream and is joined "
            : wasOpen        ? "silent, its reader closing its stream; joined "
                             : "silent, its reader ending; joined ",
            done         ? ""
            : s_m.change ? "at the next change or the exit"
            : tail       ? "later"
                         : "at the first frame");
}

static void release_for_game(void)
{
    if (s_m.installed && s_m.released) {
        /* released already (the screen's hidden event came first): a
           reader that has ended since is joined here, none waited for */
        finish_worker(0);
        return;
    }
    release_with("the screen ended: the game's sound starts", 1);
}

static void game_next(void); /* at the end */

static void on_screen(int event, int mode, void *user)
{
    (void)user;
    if (mode == START_MODE_CHANGE) {
        /* a change's screen: only inside a change session ("Changing the
           graphics"); its end is start_music_host_change_end, so its hidden
           event (a switch back opens another) ends nothing */
        if (!s_m.change || s_m.released || event == START_EVENT_HIDDEN) {
            return;
        }
    } else if (mode != START_MODE_START || s_m.change) {
        return;
    }
    if (event == START_EVENT_HIDDEN) {
        /* the game's first frame: anything left of the music ends here */
        release_with("the screen ended", 1);
        finish_worker(0); /* not waited for at the first frame: the close joins one still ending */
        return;
    }
    if (s_m.released) {
        return;
    }
    if (event == START_EVENT_SHOWN) {
        shown();
    } else if (event == START_EVENT_GAME_NEXT) {
        game_next();
    } else if (event == START_EVENT_PROGRESS && on_main()) {
        poll(); /* the setting written, a disc named, between the draws */
    }
}

void start_music_host_install(SDL_Window *w, const StartMusicWiring *wiring)
{
    if (s_m.installed || wiring == NULL) {
        return;
    }
    s_m.m = SDL_CreateMutex();
    s_m.cv = SDL_CreateCondition();
    if (s_m.m == NULL || s_m.cv == NULL) {
        fprintf(stderr, "audio: start-up music: off (no lock: %s)\n", SDL_GetError());
        return;
    }
    s_m.installed = 1;
    s_m.win = w;
    s_m.w = *wiring;
    s_m.out = wiring->output != NULL ? wiring->output : &k_sdl_output;
    s_m.sx = s_m.sy = 1.0f;
    s_m.mainThread = SDL_GetCurrentThreadID();
    start_screen_set_listener(on_screen, NULL);
    start_screen_set_symbol_source(symbol_source, NULL);
    start_music_set_release_hook(release_for_game);
}

void start_music_host_stats(StartMusicHostStats *out)
{
    memset(out, 0, sizeof(*out));
    out->installed = s_m.installed;
    out->released = s_m.released;
    out->workerRunning = s_m.worker != NULL;
    out->filterOn = s_m.filterOn;
    out->padsOpen = s_m.nPads;
    out->toggles = __atomic_load_n(&s_m.toggleCount, __ATOMIC_ACQUIRE);
    out->on = __atomic_load_n(&s_m.wantOn, __ATOMIC_ACQUIRE);
    out->saves = s_m.saves;
    out->joinedLater = s_m.joinLater;
    out->changes = s_m.changes;
    out->inChange = s_m.change;
    out->volume = __atomic_load_n(&s_m.wantVol, __ATOMIC_ACQUIRE);
    out->volumeSaves = s_m.volSaves;
    out->tail = s_m.tail;
    if (s_m.m != NULL) {
        SDL_LockMutex(s_m.m);
        out->streamOpen = s_m.streamOpen;
        out->setting = s_m.st.setting;
        out->playedS = s_m.playedS;
        out->stopLines = s_m.stopLines;
        out->sourceOpens = s_m.sourceOpens;
        out->releaseMs = s_m.releaseMs;
        out->cutFrames = s_m.cutFrames;
        out->ending = s_m.endingSeen;
        out->workerDone = s_m.worker != NULL && s_m.workerDone;
        out->volumeChanges = s_m.volChanges;
        out->gongLoaded = s_m.gongLoaded;
        out->gongPlays = s_m.gongPlays;
        out->gongSkipped = s_m.gongSkipped;
        out->gongFrames = s_m.gongFrames;
        out->gongClipped = s_m.gongClipped;
        snprintf(out->lastStop, sizeof(out->lastStop), "%s", s_m.lastStop);
        snprintf(out->lastStart, sizeof(out->lastStart), "%s", s_m.lastStart);
        SDL_UnlockMutex(s_m.m);
    }
}

void start_music_host_reset(void)
{
    if (s_m.installed && !s_m.released) {
        release_with("reset", 0);
    }
    if (s_m.installed) {
        finish_worker(START_MUSIC_CLOSE_WAIT_MS);
    }
    start_screen_set_listener(NULL, NULL);
    start_screen_set_symbol_source(NULL, NULL);
    start_music_set_release_hook(NULL);
    if (s_m.left) {
        return; /* a worker left running still uses the lock and the state */
    }
    if (s_m.cv != NULL) {
        SDL_DestroyCondition(s_m.cv);
    }
    if (s_m.m != NULL) {
        SDL_DestroyMutex(s_m.m);
    }
    memset(&s_m, 0, sizeof(s_m));
}

/* --- the end in two steps (start_music.h) ------------------------------------------- */

static void sdl_clear(void *s)
{
    SDL_ClearAudioStream((SDL_AudioStream *)s);
}

/* the game's start is next (START_EVENT_GAME_NEXT): the fade out begins
   now, the worker closes the stream once it has played; the symbol and its
   toggle gone (main thread) */
static void game_next(void)
{
    int sounding;

    apply_toggles(now_ms());
    SDL_LockMutex(s_m.m);
    if (!s_m.endingSeen) {
        s_m.endingAtMs = now_ms(); /* the bar's finish: the finish sound is due */
    }
    s_m.endingSeen = 1;
    sounding = s_m.streamOpen && start_music_state_gain(&s_m.st, now_ms()) > 0.0;
    if (s_m.stateInited) {
        start_music_state_ending(&s_m.st, now_ms());
    }
    publish_symbol();
    SDL_BroadcastCondition(s_m.cv);
    SDL_UnlockMutex(s_m.m);
    update_hit(0);
    save_pending();
    if (sounding) {
        fprintf(stderr,
                "audio: start-up music: fading out over %.0f ms (the game's start is "
                "next)\n",
                START_MUSIC_FADE_OUT_MS);
    }
}

/* n frames just put kept in the ring (oldest overwritten) */
static void ring_keep(int16_t *ring, uint64_t *ringPut, const int16_t *frames, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        const size_t at = (size_t)((*ringPut + (uint64_t)i) % START_MUSIC_RING_FRAMES) * 2u;

        ring[at] = frames[2 * i];
        ring[at + 1] = frames[2 * i + 1];
    }
    *ringPut += (uint64_t)n;
}

/* The queue dropped and its first START_MUSIC_CUT_MS (the frames the
   device takes next, from the ring) put again ramped from their gain to
   silence, so the sound goes on from where the device is and fades in a few
   ms.  The frames put (0: nothing was queued, or the output cannot drop its
   queue: then it plays out). */
static int cut_ramp(void *stream, const int16_t *ring, uint64_t ringPut, int pitch, int16_t *chunk)
{
    int q, n, i;

    if (s_m.out->clear == NULL) {
        return 0;
    }
    q = s_m.out->queued(stream);
    if ((uint64_t)q > ringPut) {
        q = (int)ringPut;
    }
    if (q > START_MUSIC_RING_FRAMES) {
        q = START_MUSIC_RING_FRAMES;
    }
    n = (int)((double)pitch * START_MUSIC_CUT_MS / 1000.0 + 0.5);
    if (n > q) {
        n = q;
    }
    if (n > START_MUSIC_CHUNK_FRAMES) {
        n = START_MUSIC_CHUNK_FRAMES;
    }
    s_m.out->clear(stream);
    if (n <= 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        const size_t at =
            (size_t)((ringPut - (uint64_t)q + (uint64_t)i) % START_MUSIC_RING_FRAMES) * 2u;

        chunk[2 * i] = ring[at];
        chunk[2 * i + 1] = ring[at + 1];
    }
    start_music_apply_gain(chunk, n, 1.0, 0.0);
    return s_m.out->put(stream, chunk, n) == 0 ? n : 0;
}

/* the window closing before the game's sound (start_music_host.h) */
void start_music_host_end(void)
{
    if (s_m.installed && !s_m.released) {
        release_with(s_m.change ? "the game was closed during the change of graphics"
                                : "the start was stopped",
                     0);
    }
    if (s_m.installed) {
        /* SDL quits after this: the worker may still hold its stream, so it
           is joined here, waited for at most START_MUSIC_CLOSE_WAIT_MS (it
           looks at its stop between chunks and after its device's open);
           past that it is left running, SDL's audio left up under it
           (start_music_host_left), as out_sdl.c's open_abandon does */
        finish_worker(START_MUSIC_CLOSE_WAIT_MS);
    }
}

/* --- the toggle without the main thread --------------------------------------------- */

static void sdl_flush(void *s)
{
    SDL_FlushAudioStream((SDL_AudioStream *)s);
}

static int on_main(void)
{
    return s_m.installed && SDL_GetCurrentThreadID() == s_m.mainThread;
}

/* the toggles the filter took, applied to the state (the worker's loop,
   or the main thread when no worker runs): the fade starts, a line each,
   the setting to write noted for the main thread */
static void apply_toggles(double now)
{
    int n = __atomic_exchange_n(&s_m.pending, 0, __ATOMIC_ACQ_REL);
    const int kind = __atomic_load_n(&s_m.pendingKind, __ATOMIC_RELAXED);

    while (n-- > 0) {
        int on;

        SDL_LockMutex(s_m.m);
        on = start_music_state_toggle(&s_m.st, now);
        publish_symbol();
        SDL_BroadcastCondition(s_m.cv);
        SDL_UnlockMutex(s_m.m);
        __atomic_fetch_add(&s_m.toggleCount, 1, __ATOMIC_ACQ_REL);
        fprintf(stderr, "audio: start-up music turned %s (%s); kept in config.toml\n",
                on ? "on" : "off", kind > 0 && kind <= TOG_PAD ? k_tog_words[kind] : "?");
    }
    if (__atomic_exchange_n(&s_m.volPending, 0, __ATOMIC_ACQ_REL) > 0) {
        /* the Master volume's changes since the last look (a drag's are
           one line) */
        const int how = __atomic_load_n(&s_m.volKind, __ATOMIC_RELAXED);

        SDL_LockMutex(s_m.m);
        s_m.volChanges++;
        SDL_BroadcastCondition(s_m.cv);
        SDL_UnlockMutex(s_m.m);
        fprintf(stderr,
                "audio: Master volume %.0f %% set on the start-up screen (%s): the game's volume, "
                "[audio] volume, kept in config.toml; the start-up music at %.1f %% of full scale "
                "(Music %.0f %%)\n",
                vol_master() * 100.0, how > 0 && how <= VOL_TAP ? k_vol_words[how] : "?",
                start_music_level(vol_master(), vol_music()) * 100.0, vol_music() * 100.0);
    }
}

/* main thread: the last toggle's setting written to config.toml (the
   config is not thread-safe, and a write may wait for the storage: never on
   the filter's thread or the worker); called at each draw, each segment's
   progress, the game's start next, the release and the window's close */
static void save_pending(void)
{
    const int v = __atomic_exchange_n(&s_m.saveWant, 0, __ATOMIC_ACQ_REL);
    const int vol = __atomic_exchange_n(&s_m.saveVol, 0, __ATOMIC_ACQ_REL);

    if (v != 0 && s_m.w.set_setting != NULL) {
        s_m.w.set_setting(v == 2);
        s_m.saves++;
    }
    if (vol != 0 && s_m.w.set_master != NULL) {
        /* [audio] volume written and the game's output set to it (the
           wiring's): the game's sound starts, or goes on, at this volume */
        s_m.w.set_master((double)(vol - 1) / (double)START_MASTER_STEPS);
        s_m.volSaves++;
    }
}

/* main thread: the worker asked to end and joined when it ends within
   waitMs (0: only one that has ended), then its mount given back and SDL's
   audio down; one still running past a waitMs above 0 (the window's close)
   is left running: detached, its mount and SDL's audio left to the
   process's end (start_music_host_left), as out_sdl.c open_abandon leaves
   the game's own open.  A worker the release left to play the finish sound
   out (tail) is not asked to end by a call that does not wait; one that
   waits (the window's close, a test's reset) cuts whatever still sounds
   over START_MUSIC_CUT_MS */
static void finish_worker(int waitMs)
{
    if (s_m.worker != NULL) {
        const Uint64 end = ticks_ns() + (Uint64)waitMs * 1000000u;
        int done;

        SDL_LockMutex(s_m.m);
        if (waitMs > 0 || !s_m.tail) {
            s_m.workerQuit = 1;
            if (waitMs > 0) {
                s_m.cutNow = 1;
            }
        }
        SDL_BroadcastCondition(s_m.cv);
        while (!s_m.workerDone) {
            /* the clock read once a turn: a second read past the end made
               the difference wrap, and a negative wait is one with no limit */
            const Uint64 now = ticks_ns();
            Uint64 left;

            if (now >= end) {
                break;
            }
            left = (end - now) / 1000000u;
            if (left < 1u) {
                left = 1u;
            } else if (left > (Uint64)waitMs) {
                left = (Uint64)waitMs;
            }
            cv_wait((Sint32)left);
        }
        done = s_m.workerDone;
        SDL_UnlockMutex(s_m.m);
        if (!done) {
            if (waitMs > 0) {
                fprintf(stderr,
                        "audio: start-up music: at the exit its reader had not ended after %d ms "
                        "(%s); it is left running (SDL's audio stays up)\n",
                        waitMs,
                        __atomic_load_n(&s_m.opening, __ATOMIC_ACQUIRE)
                            ? "the device's open has not returned"
                            : "a disc read or the device has not returned");
                SDL_DetachThread(s_m.worker);
                s_m.worker = NULL;
                s_m.left = 1;
            }
            save_pending();
            return; /* its mount and SDL's audio stay under it */
        }
        SDL_WaitThread(s_m.worker, NULL);
        s_m.worker = NULL;
        s_m.tail = 0;
    }
    if (s_m.left) {
        return;
    }
    unmount_disc();
    if (s_m.audioUp) {
        s_m.out->down();
        s_m.audioUp = 0;
    }
    save_pending();
}

/* under m: the symbol's shown state for the drawers (an atomic, read
   without the lock) */
static void publish_symbol(void)
{
    const int v =
        s_m.stateInited && !s_m.released && !s_m.change ? start_music_state_symbol(&s_m.st) : 0;

    __atomic_store_n(&s_m.symShown, v, __ATOMIC_RELEASE);
}

int start_music_host_left(void)
{
    return s_m.left;
}

/* --- a change of graphics (start_music_host_change_begin, _end) --------------------- */

/* the session's line: the level and whether it may sound (main thread,
   under m) */
static void session_line(const char *when)
{
    fprintf(stderr,
            "audio: start-up music for %s: Heal and the finish sound at %.1f %% of full scale "
            "(%.0f %% of it under the game's Master volume %.0f %% and Music volume %.0f %%)%s\n",
            when, start_music_level(vol_master(), vol_music()) * 100.0, START_MUSIC_LEVEL * 100.0,
            vol_master() * 100.0, vol_music() * 100.0,
            !s_m.st.possible  ? ", silent (no sound output)"
            : !s_m.st.setting ? ", silent ([audio] start_music is Off)"
                              : "");
}

/* the Master and Music volumes the music plays under now, 0..1 (any
   thread) */
static double vol_master(void)
{
    return (double)__atomic_load_n(&s_m.wantVol, __ATOMIC_ACQUIRE) / (double)START_VOLUME_FULL;
}

static double vol_music(void)
{
    return (double)__atomic_load_n(&s_m.musicQ, __ATOMIC_ACQUIRE) / (double)START_VOLUME_FULL;
}

/* main thread, at a session's begin: [audio] volume and music as the
   config has them now (the wiring's; 100 % without one), so a change of
   graphics plays under the volumes Options has set since the start */
static void vol_read(void)
{
    const double master = start_master_unit(s_m.w.master != NULL ? s_m.w.master() : 1.0);
    const double music = start_master_unit(s_m.w.music != NULL ? s_m.w.music() : 1.0);

    SDL_LockSpinlock(&s_m.lock);
    s_m.master = master;
    __atomic_store_n(&s_m.wantVol, (int)(master * (double)START_VOLUME_FULL + 0.5),
                     __ATOMIC_RELEASE);
    SDL_UnlockSpinlock(&s_m.lock);
    __atomic_store_n(&s_m.musicQ, (int)(music * (double)START_VOLUME_FULL + 0.5), __ATOMIC_RELEASE);
}

/* on the worker: the finish sound from the source's bank, rendered at the
   track's rate into gong: 1, or -1 with one line saying why none plays */
static int load_gong(const StartMusicTrack *t, StartGong *gong)
{
    StartGongBank bank;
    StartGongInfo info;
    char why[200];
    int ok = 0;

    if (s_m.w.source == NULL || s_m.w.source->gong == NULL) {
        return -1; /* none wired: nothing to say */
    }
    memset(&bank, 0, sizeof(bank));
    why[0] = '\0';
    if (s_m.w.source->gong(s_m.mounted, &bank, why, sizeof(why)) == 0 &&
        start_gong_parse(bank.hd, bank.hdSize, bank.bd, bank.bdSize, bank.prog, bank.tone, &info,
                         why, sizeof(why)) == 0 &&
        start_gong_render(&info, bank.bd, bank.bdSize, t->pitch, gong, why, sizeof(why)) == 0) {
        ok = 1;
        fprintf(stderr,
                "audio: start-up finish sound: %s: %d note%s, %.2f s at %d Hz%s, its peak %.0f %% "
                "of the music's level\n",
                bank.from[0] != '\0' ? bank.from : "the source's bank", info.notes,
                info.notes == 1 ? "" : "s", (double)gong->frames / gong->rate, gong->rate,
                info.later > 0 ? " (its later notes left out)"
                : gong->cut    ? " (ended early)"
                               : "",
                START_GONG_PEAK * 100.0);
    } else {
        fprintf(stderr, "audio: start-up finish sound: none (%s%s%s)\n",
                bank.from[0] != '\0' ? bank.from : "", bank.from[0] != '\0' ? ": " : "",
                why[0] != '\0' ? why : "the disc has none");
    }
    free(bank.hd);
    free(bank.bd);
    return ok ? 1 : -1;
}

void start_music_host_change_begin(void)
{
    int free_;

    if (!s_m.installed) {
        return;
    }
    if (s_m.change) {
        start_music_host_change_end(); /* never two at once */
    }
    if (!s_m.released) {
        /* the start's screen still up: not a change during play */
        release_with("a change of graphics began", 0);
    }
    /* the last session's reader (the start's or a change's) joined when it
       has ended, its mount given back and the start's SDL audio down; one
       still ending keeps this change silent (one reader at a time) */
    finish_worker(0);
    free_ = s_m.worker == NULL && !s_m.left;
    if (s_m.w.pause_game != NULL) {
        s_m.w.pause_game(1);
        s_m.gamePaused = 1;
        s_m.pausedAtNs = SDL_GetTicksNS();
        fprintf(stderr, "audio: the game's sound paused for the change of graphics\n");
    }
    SDL_LockMutex(s_m.m);
    s_m.change = 1;
    s_m.changes++;
    s_m.released = 0;
    s_m.endingSeen = 0;
    s_m.failed = 0;
    s_m.stopLogged = 0;
    s_m.joinLater = 0;
    s_m.cutFrames = 0;
    s_m.playedS = 0.0;
    s_m.releaseWhy[0] = '\0';
    if (free_) {
        s_m.gongLoaded = 0;
        s_m.gongOver = 0;
    }
    start_music_state_init(&s_m.st, s_m.w.setting != NULL ? s_m.w.setting() : 1,
                           s_m.w.possible && free_);
    s_m.stateInited = 1;
    vol_read();
    __atomic_store_n(&s_m.wantOn, s_m.st.setting, __ATOMIC_RELEASE);
    publish_symbol();
    session_line("the change of graphics");
    SDL_UnlockMutex(s_m.m);
    if (!free_ && s_m.w.possible) {
        fprintf(stderr, "audio: start-up music: silent for this change (%s)\n",
                s_m.left ? "the start's reader was left running" : "the last reader is ending");
    }
}

void start_music_host_change_end(void)
{
    if (!s_m.installed || !s_m.change) {
        return;
    }
    release_with("the change of graphics ended", 1);
    SDL_LockMutex(s_m.m);
    s_m.change = 0; /* under m: the worker reads it */
    SDL_UnlockMutex(s_m.m);
    if (s_m.gamePaused) {
        s_m.gamePaused = 0;
        s_m.w.pause_game(0);
        fprintf(stderr,
                "audio: the game's sound resumed after the change of graphics (paused %.1f s)\n",
                (double)(SDL_GetTicksNS() - s_m.pausedAtNs) / 1e9);
    }
}

/* --- the clock and the wait ---------------------------------------------------------- */

static Uint64 ticks_ns(void)
{
    return s_m.w.ticks_ns != NULL ? s_m.w.ticks_ns() : SDL_GetTicksNS();
}

/* under m: until a signal on cv or ms have passed */
static void cv_wait(int ms)
{
    if (s_m.w.wait != NULL) {
        s_m.w.wait(s_m.cv, s_m.m, ms);
    } else {
        SDL_WaitConditionTimeout(s_m.cv, s_m.m, ms);
    }
}
