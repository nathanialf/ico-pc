/*
 * port/audio/out_sdl.c
 *
 * The SPU2's output on an SDL3 audio device (audio_host.h; window build
 * only).  One SDL_AudioStream at the SPU2's own format, 48 kHz stereo S16,
 * so SDL converts only if the device needs it, with a device period of
 * 480 frames asked for (SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, 10 ms; the
 * backends take it as a request).  It is fed one of two ways (audio_host.h,
 * the mode; audio_host.c ico_audio_host_init chooses):
 *
 * The pull path (the device's clock).  The stream has a get-callback,
 * pull_cb, which SDL's audio thread runs inside SDL's stream lock when the
 * device wants sound: a thread of SDL's, not the backend's real-time
 * callback, time-critical on every backend but PipeWire, whose thread loop
 * runs at the program's own priority (SDL_pipewire.c calls no thread
 * set-up).  It renders what SDL asks for plus a
 * lead of one device period (lead_frames, at least 480), so after each
 * take the lead stays queued, through the render audio_host.c hands to
 * ico_audio_sdl_open_begin (spu2_render and the mirror swap), under the audio
 * lock (audio_lock.h, an SDL mutex installed here).  The lock is tried for
 * at most a quarter of the device period: when the game's side holds it
 * longer the callback renders nothing and the SPU2's time stands still
 * (nothing is lost); the queued lead plays, and when the lead does not
 * cover the request the shortfall (at least 96 frames) is silence ramped
 * down from the last sample over 96 frames (2 ms), after which the next
 * sound ramps in over 96 frames.  The open, a move to another device and a
 * resume also ramp in and prime nothing.  The SPU2 never runs more than
 * 120 ms (LEAD_MAX_FRAMES) past the game's own frames (the frames of the
 * vsyncs the game stepped, ico_audio_sdl_game_step): the callback counts
 * how far its render is ahead of them (never below 0: a game ahead of the
 * device is level), renders at most up to the bound, and covers the rest
 * with silence ramped like a miss; once held back (latched only by a
 * callback that rendered or had nothing left to render, never by one that
 * missed the lock) it renders nothing until the lead is back to the steady
 * lead it runs at, two device periods (pull_release), so a stall of the
 * game is one gap of sound, as on the game's clock, after which the sound
 * is as far ahead of the picture as before it, and a film's or a stream's
 * read position can lead the game by the bound at most.  While a film's
 * PCM channels are open (ico_audio_sdl_film, from stream.c st_pcm_init and
 * st_pcm_quit under the audio lock) the bound is 60 ms
 * (LEAD_FILM_FRAMES).  Either bound is at least the steady lead and 20 ms
 * (pull_bound), so a device with long periods is not held back at every
 * callback.  A device clock
 * faster than the system's would creep up to the bound; past 64 ms ahead
 * (TRIM_ON_FRAMES) the stream plays ICO_AUDIO_TRIM slower until it is under
 * 32 ms (TRIM_OFF_FRAMES), which also brings a film's sound back to its
 * picture after a stall.  Each block is scaled by the output volume.  The
 * callback counts (callbacks, frames rendered, the longest lock wait, lock
 * misses, late callbacks, silence, the silence of the bound and how far
 * ahead of the game it was) for the 10 s line (ico_audio_sdl_log_summary)
 * and the close; it never logs.  Late callbacks lose device time: it keeps
 * how much (device_time), for the streams, which make it up
 * (stream_follow.h), and for a line of its own (lost_text) that says
 * whether the thread came late or a callback ran long.  Latency:
 * a driver write lands at the next callback (at most a period), then plays
 * after the lead and the device's own buffer: about 25-30 ms at 10 ms
 * periods, constant.  When the thread keeps coming late the device is
 * opened again with a longer period (the lead steps, below;
 * lead_follow.h), which adds delay.  It reports the lead as the queue and a cushion of 0
 * (ico_audio_sdl_queued_ms, ico_audio_sdl_cushion_ms).  A device that
 * stops asking leaves the SPU2's time standing; audio_host.c's watchdog
 * then falls back to the sync path (ico_audio_sdl_fall_back).
 *
 * The sync path (the game's clock: the WAV dump, [dev] audio_sync, or the
 * fall-back).  The simulation thread pushes one vsync of frames per vsync
 * (SDL_PutAudioStreamData is thread-safe; nothing else is shared with SDL's
 * audio thread).  Latency: the stream keeps a cushion of queued audio, plus
 * the device buffer.  The cushion
 * starts at two vsyncs (two of the pushed blocks: 33 ms at 59.94 Hz, 40 ms
 * at 50) and is what the open and every resume prime with silence.  The
 * window paces the simulation to real time, so production and consumption
 * match on average.  When the queue runs dry (a stall: the simulation fell
 * behind real time by more than the cushion) the cushion doubles, up to
 * 120 ms (CUSHION_MAX_FRAMES), and silence fills the queue to it before the
 * block, ramped down from the last pushed sample over 96 frames while
 * frames are still queued, plain once the queue ran empty; after 20 s
 * of pushed audio without a dry queue
 * (CUSHION_QUIET_FRAMES) it halves again, down to two vsyncs, and the trim
 * below plays the surplus out.  When more than the cushion plus four
 * vsyncs is queued (the simulation ran ahead; never more than 250 ms,
 * QUEUE_CEILING_FRAMES) the block is dropped.  Refills and drops are
 * counted and logged at the close with the cushion.
 *
 * Under the window's vsync lock the display is the simulation's clock, so
 * the simulation runs a little off 59.94 Hz (60.00 on a 60.00 Hz screen);
 * the window measures the rate every 10 s and the stream plays at that
 * ratio on both paths (ico_audio_set_rate_ratio,
 * SDL_SetAudioStreamFrequencyRatio).
 *
 * Volume: each block is scaled by audio_host.h's ico_audio_volume_q8()
 * (0..256 in 1/256 steps) just before it is queued, so a change from the
 * Settings menu is heard within the queued audio (the lead or the cushion,
 * and a vsync).
 *
 * The open (the start).  A device can take long to open, or not return
 * (WASAPI did not return for 30 s on a reporter's machine, twice, and the
 * boot watchdog ended the run before the game's first tick), so only SDL's
 * audio subsystem starts on the main thread (ico_audio_sdl_open_begin,
 * timed); a thread of its own (open_thread) opens the stream, without the
 * callback and paused, and publishes it (OpenJob).  audio_host.c waits at
 * most 2 s for it; past that the game starts on the game's clock with the
 * output discarded (no stream: the push does nothing), and every vsync
 * tries the adoption (ico_audio_sdl_open_adopt, main thread): the
 * callback set on the paused stream, the pull path's accounting or the
 * cushion, the resume, the start line.  Nothing renders before the
 * adoption but the vsync, and nothing on the vsync after it on the pull
 * path.  The Settings menu's move is refused while the open runs, and the
 * shutdown waits for it at most 2 s, then leaves the thread behind (it
 * closes what it opens itself) with SDL's audio up under it.
 *
 * Device ([audio] device): the stream
 * is opened on the playback device with that name, or on SDL's default
 * device (which follows the system's default) when the name is empty or no
 * device has it.  The Settings menu reopens it on another device; when the
 * named device goes away (SDL_EVENT_AUDIO_DEVICE_REMOVED) the stream moves
 * to the default device.
 */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* syscall */
#endif
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__linux__)
#include <sys/resource.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#endif

#include "audio_host.h"
#include "audio_lock.h"
#include "audio_sdl_hints.h"
#include "lead_follow.h"
#include "pause_hold.h"
#include "stream_follow.h"
#include "stream_watch.h"

#define CHANNELS 2
#define BYTES_PER_FRAME (CHANNELS * 2)
#define RATE 48000
/* the ramp into and out of inserted silence: 2 ms */
#define RAMP_FRAMES 96
/* the most the pull path renders in one callback: 170 ms */
#define PULL_MAX_FRAMES 8192
/* the pull path's lead: one device period, at least the hint's 480
   frames */
#define PULL_MIN_FRAMES 480
/* how often the callback tries the audio lock while the game holds it */
#define LOCK_POLL_NS 50000u
/* the pull path's bound on the SPU2's lead over the game's frames: 120 ms,
   the pacer's 100 ms of lag before it drops time (window_host.c
   RESYNC_NS) and about a period and a lead */
#define LEAD_MAX_FRAMES (RATE * 120 / 1000)
/* the bound while a film's PCM channels are open (ico_audio_sdl_film) */
#define LEAD_FILM_FRAMES (RATE * 60 / 1000)
/* a bound's least room over the steady lead (two device periods) */
#define LEAD_SLACK_MIN_FRAMES (RATE * 20 / 1000)
/* the lead over the game above which the stream plays ICO_AUDIO_TRIM
   slower, and below which it stops */
#define TRIM_ON_FRAMES (RATE * 64 / 1000)
#define TRIM_OFF_FRAMES (RATE * 32 / 1000)
/* the cushion's largest size: the stalls of a slow renderer's cinematics */
#define CUSHION_MAX_FRAMES (RATE * 120 / 1000)
/* pushed audio without a dry queue before the cushion halves: 20 s */
#define CUSHION_QUIET_FRAMES (RATE * 20)
/* the queue's limit above which a block is dropped, at most */
#define QUEUE_CEILING_FRAMES (RATE * 250 / 1000)
/* the block size until the first push: a 59.94 Hz vsync */
#define BLOCK_DEFAULT_FRAMES 800

static SDL_AudioStream *stream;
static int subsystem; /* the output is open: SDL_INIT_AUDIO up and the start's stream adopted */
static SDL_AudioDeviceID chosen; /* the named device the stream is on, 0: the default */
static int logged_unknown;
static unsigned long underruns;
static unsigned long drops;
static float rate_ratio = 1.0f;    /* ico_audio_set_rate_ratio */
static float applied_ratio = 1.0f; /* the stream's (ico_audio_play_ratio of rate_ratio) */
static Uint64 last_push_ns;
static int block_frames = BLOCK_DEFAULT_FRAMES; /* the last pushed block's size */
static int cushion_level; /* the cushion is two blocks doubled this often (capped) */
static int cushion_peak;  /* the largest cushion since the open, frames */
static long quiet_frames; /* pushed since the last dry queue or halving */
static int16_t silence[1024 * CHANNELS];
static int16_t scaled[1024 * CHANNELS];
static int16_t push_last[CHANNELS]; /* the last pushed frame (the dry refill's ramp) */

/* --- the pull path's state --------------------------------------------------- */

static IcoAudioRender pull_render; /* non-NULL: the pull path (set at the adoption) */
static const char *sync_why = "";  /* the sync path's reason, for the start line */
static SDL_Mutex *audio_mutex;     /* the audio lock (audio_lock.h) on the pull path */
static char stream_name[ICO_AUDIO_DEVICE_NAME_MAX]; /* the device the stream was asked for */
static int lead_frames = PULL_MIN_FRAMES;           /* left queued after each take: one period */
/* of the period, past the lead: 0 at the period the device came with, more
   when it was opened again with a longer one (the lead steps) */
static int longer_frames;
static int lead_keep;                  /* the lead while it is longer; 0: one period */
static Uint64 period_ns = 10000000u;   /* the device's period */
static Uint64 own_ns = 10000000u;      /* and the one it came with */
static int device_frames, device_rate; /* the device's period in its frames, its rate */

/* the callback's own (and the main thread's only while no callback can
   run: before the device starts, after the stream is destroyed, while it
   is paused) */
static int16_t pull_buf[PULL_MAX_FRAMES * CHANNELS];
static int16_t pull_last[CHANNELS]; /* the last frame put */
static Uint64 pull_prev_ns;         /* the last callback's start */
static uint64_t pull_game_seen;     /* game_frames at the last callback */
static int pull_ahead;              /* frames rendered past the game's (0..the bound) */
static int pull_holding;            /* held back at the bound (until pull_release) */
/* the device's time (device_time), ns: the wall time past what the calls
   served since the last quiet second, the frames the last call served, what
   the troubles before lost, and the callbacks since the last late one */
static int64_t pull_short, pull_served, pull_lost;
static double
    pull_unplayed;          /* frames: silence of ours and the trim's part, beside late callbacks */
static int64_t pull_low;    /* the least shortfall of the quiet second under way */
static int pull_quiet = -1; /* -1: none was late yet, or a quiet second since */
static Uint64 pull_ran;     /* how long the last callback ran */
/* a film's PCM channels are open (ico_audio_sdl_film: the game's side,
   under the audio lock; the callback reads it before taking the lock) */
static int pull_film;

/* the game's frames: the frames of every vsync it stepped
   (ico_audio_sdl_game_step, main thread; the callback reads it) */
static uint64_t game_frames;
/* the trim (main thread): playing ICO_AUDIO_TRIM slower, and the game's
   frames stepped while it did, in all */
static int trimming;
static uint64_t trim_frames;

/* Between the callback and the main thread, through __atomic: totals the
   callback adds to, the longest lock waits it raises (since the last 10 s
   line, and over the run), the time of its last call, the lead it left
   queued, and the main thread's flags (ramp_in: the next sound ramps in;
   fresh: the next callback follows an open or resume, so its gap is not
   late; paused: the device is stopped on purpose). */
static struct {
    uint64_t callbacks, frames, silence, held, misses, late;
    uint64_t wait_max_ns, wait_run_ns;
    /* the sound chip's emulation inside the callbacks (pull_render): its
       time in all, the renders, the longest since the last 10 s line */
    uint64_t render_ns, renders, render_max_ns;
    uint64_t last_ns, asked;
    int queued;
    int ahead, ahead_max; /* the lead over the game after a callback, its 10 s maximum */
    int ramp_in, fresh, paused;
    /* the device's lost time: frames in all; the late callbacks after one
       that itself ran past a period; the longest since the last 10 s line of
       the time between two callbacks and of a callback's run, with its
       thread's processor time, and who held the lock in the longest wait */
    int64_t lost, unplayed;
    uint64_t late_ran, gap_max_ns, run_max_ns, run_max_cpu;
    const char *wait_who;
    int gap;  /* the callback under way came late */
    int rest; /* and has rendered a part already */
    /* the callbacks more than each size of lead_follow.h after they were
       due, and the longest since the last look */
    uint64_t over[ICO_LEAD_SIZES], over_max_ns;
    /* callbacks in a row that asked for odd_take frames, far from the period;
       odd_known: such a size the device was already asked about */
    int odd, odd_take, odd_known;
    int seek;         /* a quiet moment is waited for */
    uint64_t loud_ns; /* the last sound heard since */
    int leave;        /* the device is about to be opened again: fade out */
    uint64_t left_ns; /* when it had faded, 0: not yet */
    int tid;          /* the audio thread's number (Linux) */
    unsigned busy;    /* ICO_AUDIO_BUSY_* since the last lead_step */
} P;

/* the totals at the last 10 s line (main thread) */
static struct {
    uint64_t callbacks, frames, silence, held, misses, late, ticks, long_gaps, trim;
    uint64_t render_ns, renders;
    /* lost_text's */
    int64_t lost;
    uint64_t lost_late, late_ran;
    IcoFollowNote follow;
    double cpu_wait_ms;
    int tid;
} P_at;

#define P_LOAD(x) __atomic_load_n(&(x), __ATOMIC_ACQUIRE)
#define P_STORE(x, v) __atomic_store_n(&(x), (v), __ATOMIC_RELEASE)
#define P_ADD(x, v) __atomic_fetch_add(&(x), (v), __ATOMIC_RELAXED)

/* the current cushion, frames: two blocks doubled cushion_level times,
   at most CUSHION_MAX_FRAMES */
static int cushion_frames(void)
{
    const long f = (2L * block_frames) << cushion_level;

    return f > CUSHION_MAX_FRAMES ? CUSHION_MAX_FRAMES : (int)f;
}

/* the queue above which a block is dropped: the cushion plus four
   blocks, at most QUEUE_CEILING_FRAMES */
static int queue_limit_frames(void)
{
    const long f = cushion_frames() + 4L * block_frames;

    return f > QUEUE_CEILING_FRAMES ? QUEUE_CEILING_FRAMES : (int)f;
}

/* Queue silence: the cushion at the open and a resume, or the rest of it
   after a dry queue; in pieces of the silence buffer's size. */
static void buffer_silence(int frames)
{
    while (frames > 0) {
        const int n = frames > 1024 ? 1024 : frames;
        if (!SDL_PutAudioStreamData(stream, silence, n * BYTES_PER_FRAME)) {
            break;
        }
        frames -= n;
    }
}

/* Queue `frames` of silence on `s` that starts as a ramp from `last` (the
   frame queued before it) down to 0 over RAMP_FRAMES: frame i of the ramp
   is last * (RAMP_FRAMES - 1 - i) / RAMP_FRAMES, so the 96th is 0. */
static void buffer_ramp_down(SDL_AudioStream *s, const int16_t last[CHANNELS], int frames)
{
    int16_t ramp[RAMP_FRAMES * CHANNELS];
    const int n = frames < RAMP_FRAMES ? frames : RAMP_FRAMES;
    int i;

    for (i = 0; i < n; i++) {
        ramp[2 * i] = (int16_t)(last[0] * (RAMP_FRAMES - 1 - i) / RAMP_FRAMES);
        ramp[2 * i + 1] = (int16_t)(last[1] * (RAMP_FRAMES - 1 - i) / RAMP_FRAMES);
    }
    if (n > 0 && !SDL_PutAudioStreamData(s, ramp, n * BYTES_PER_FRAME)) {
        return;
    }
    for (frames -= n; frames > 0;) {
        const int k = frames > 1024 ? 1024 : frames;

        if (!SDL_PutAudioStreamData(s, silence, k * BYTES_PER_FRAME)) {
            break;
        }
        frames -= k;
    }
}

/* The first RAMP_FRAMES of a block after silence ramped in: frame i times
   i / RAMP_FRAMES. */
static void ramp_up(int16_t *frames, int count)
{
    int i;

    for (i = 0; i < count && i < RAMP_FRAMES; i++) {
        frames[2 * i] = (int16_t)(frames[2 * i] * i / RAMP_FRAMES);
        frames[2 * i + 1] = (int16_t)(frames[2 * i + 1] * i / RAMP_FRAMES);
    }
}

/* --- the pull path ------------------------------------------------------------- */

static void lock_take(void *m)
{
    SDL_LockMutex((SDL_Mutex *)m);
}

static void lock_give(void *m)
{
    SDL_UnlockMutex((SDL_Mutex *)m);
}

/* The audio lock: an SDL mutex (recursive), installed for the game's side;
   0 on success. */
static int lock_create(void)
{
    audio_mutex = SDL_CreateMutex();
    if (audio_mutex == NULL) {
        return -1;
    }
    ico_audio_lock_install(lock_take, lock_give, audio_mutex);
    return 0;
}

/* Uninstalled and destroyed; only with no callback running (no stream). */
static void lock_destroy(void)
{
    if (audio_mutex != NULL) {
        ico_audio_lock_install(NULL, NULL, NULL);
        SDL_DestroyMutex(audio_mutex);
        audio_mutex = NULL;
    }
}

/* The SPU2 level with the game again (the open, a move, a resume): nothing
   rendered ahead of its frames, not held back.  Only while no callback
   runs. */
static void pull_level(void)
{
    pull_game_seen = P_LOAD(game_frames);
    pull_ahead = 0;
    pull_holding = 0;
    P_STORE(P.ahead, 0);
}

/* The device's time, at a callback that began at t0: the wall time since the
   one before past the frames that one served is time the device had nothing
   of ours to play.  Counted only around late callbacks, until a second
   passes without one, and against the last quiet callback, so calls that
   make up for a late one (a backend with room) take it off again, and a
   device clock a little off the system's never counts: with no late
   callback P.lost stays as it is.  P.unplayed is what the port itself kept
   from the SPU2 meanwhile, in the same seconds: silence at the bound or a
   miss (pull_silence) and the trim (unplayed_note).  `fresh`: after an open or a resume. */
static void device_time(Uint64 t0, int fresh, int late)
{
    const int64_t second = (int64_t)(1000000000u / (period_ns > 0 ? period_ns : 1u));

    if (fresh || pull_prev_ns == 0) {
        pull_lost = P_LOAD(P.lost) * 1000 / 48 * 1000;
        pull_short = 0;
        pull_quiet = -1;
        return;
    }
    pull_short += (int64_t)(t0 - pull_prev_ns) - pull_served;
    if (late) {
        pull_quiet = 0;
        pull_low = INT64_MAX;
    } else if (pull_quiet >= 0) {
        /* a device that asks in bursts swings between them; only what stays
           is lost */
        pull_low = pull_short < pull_low ? pull_short : pull_low;
        pull_quiet++;
    }
    if (pull_quiet > second) {
        pull_lost += pull_low > 0 ? pull_low : 0;
        pull_quiet = -1;
    }
    if (pull_quiet < 0) {
        pull_short = 0;
        return;
    }
    P_STORE(P.lost, (pull_lost + (pull_short > 0 ? pull_short : 0)) / 1000 * 48 / 1000);
}

static void unplayed_note(double frames)
{
    if (pull_quiet >= 0) {
        pull_unplayed += frames;
        P_STORE(P.unplayed, (int64_t)pull_unplayed);
    }
}

void ico_audio_sdl_clock(IcoAudioClock *out)
{
    out->game = P_LOAD(game_frames);
    out->lost = P_LOAD(P.lost) + P_LOAD(P.unplayed);
    out->gap = P_LOAD(P.gap);
    out->rest = P_LOAD(P.rest);
    out->period = pull_render != NULL ? (int)(period_ns * 48 / 1000000u) : 0;
}

/* This thread's processor time, 0 where it is not read */
static uint64_t thread_cpu_ns(void)
{
#if defined(__linux__)
    struct timespec ts;

    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0) {
        return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
    }
#endif
    return 0;
}

/* The lead and the lock's wait from a device period of `frames` (at 48
   kHz).  Only while no callback runs. */
static void pull_period(int frames)
{
    if (frames <= 0) {
        frames = PULL_MIN_FRAMES;
    }
    lead_frames = frames > PULL_MIN_FRAMES ? frames : PULL_MIN_FRAMES;
    period_ns = (Uint64)frames * 1000000000u / RATE;
    if (lead_keep > 0 && lead_keep < lead_frames) {
        lead_frames = lead_keep;
    } else {
        own_ns = period_ns;
    }
    P_STORE(longer_frames, frames > lead_frames ? frames - lead_frames : 0);
}

/* The same and a fresh start: the next sound ramps in, the next callback's
   gap is not late, the watchdog's clock starts now. */
static void pull_setup(int frames)
{
    pull_period(frames);
    P_STORE(P.odd, 0);
    P_STORE(P.odd_known, 0);
    pull_prev_ns = 0;
    pull_last[0] = pull_last[1] = 0;
    pull_level();
    P_STORE(P.queued, 0);
    P_STORE(P.ramp_in, 1);
    P_STORE(P.fresh, 1);
    P_STORE(P.asked, 0);
    P_STORE(P.last_ns, SDL_GetTicksNS());
}

/* The device's period, read back from SDL (the hint is a request), as
   frames at 48 kHz; the start line prints the device's own figures. */
static void pull_start(void)
{
    SDL_AudioSpec dev;
    int frames = 0;

    memset(&dev, 0, sizeof(dev));
    if (!SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(stream), &dev, &frames) || frames <= 0 ||
        dev.freq <= 0) {
        frames = PULL_MIN_FRAMES;
        dev.freq = RATE;
    }
    device_frames = frames;
    device_rate = dev.freq;
    pull_setup((int)((long long)frames * RATE / dev.freq));
}

/* The longest lock waits, raised (the main thread zeroes the 10 s one), and
   who held it at the first try. */
static void note_wait(Uint64 ns, const char *who)
{
    uint64_t cur = P_LOAD(P.wait_max_ns);

    if (ns > cur) {
        P_STORE(P.wait_who, who);
    }
    while (ns > cur && !__atomic_compare_exchange_n(&P.wait_max_ns, &cur, (uint64_t)ns, 1,
                                                    __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
    cur = P_LOAD(P.wait_run_ns);
    while (ns > cur && !__atomic_compare_exchange_n(&P.wait_run_ns, &cur, (uint64_t)ns, 1,
                                                    __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
}

/* The lead over the game after a callback, and its maximum since the last
   10 s line raised. */
static void note_ahead(int ahead)
{
    int cur = P_LOAD(P.ahead_max);

    P_STORE(P.ahead, ahead);
    while (ahead > cur && !__atomic_compare_exchange_n(&P.ahead_max, &cur, ahead, 1,
                                                       __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
}

/* The steady lead over the game, just after a callback: what it left queued
   and the period it rendered (two device periods; less with a longer
   period, whose lead stays what it was) */
static int pull_steady(void)
{
    return 2 * lead_frames + longer_frames;
}

/* The bound on the lead over the game: LEAD_MAX_FRAMES, LEAD_FILM_FRAMES
   while a film's PCM channels are open, each with what a longer period adds
   to the steady lead (100 ms for a film at the 50 ms that lead_follow.h
   allows it, and no more than that is read between two refills of its 123
   ms ring), and at least the steady lead and LEAD_SLACK_MIN_FRAMES */
static int pull_bound(void)
{
    const int base = (P_LOAD(pull_film) ? LEAD_FILM_FRAMES : LEAD_MAX_FRAMES) + longer_frames;
    const int least = pull_steady() + LEAD_SLACK_MIN_FRAMES;

    return base > least ? base : least;
}

/* The lead a hold releases at: the steady lead the callbacks run at
   (pull_steady), at most a period under the bound */
static int pull_release(int bound)
{
    const int steady = pull_steady();

    return steady < bound - lead_frames ? steady : bound - lead_frames;
}

/* How many of `want` frames the bound lets the callback render: the game's
   frames since the last callback taken off the lead (not below 0), then up
   to the bound (pull_bound) ahead, nothing while held back (released once
   the lead is back to pull_release).  *cut: the bound cut the request; the
   caller latches the hold once it rendered (or had nothing to render),
   never on a lock miss. */
static int pull_allow(int want, int *cut)
{
    const uint64_t g = P_LOAD(game_frames);
    const uint64_t moved = g - pull_game_seen;
    const int bound = pull_bound();
    int room;

    pull_game_seen = g;
    pull_ahead = moved >= (uint64_t)pull_ahead ? 0 : pull_ahead - (int)moved;
    if (pull_holding && pull_ahead <= pull_release(bound)) {
        pull_holding = 0;
    }
    room = pull_holding || pull_ahead >= bound ? 0 : bound - pull_ahead;
    *cut = want > room;
    return *cut ? room : want;
}

/* `frames` of silence ramped down from the last frame put, after a miss or
   at the bound: the next sound ramps in. */
static void pull_silence(SDL_AudioStream *s, int frames)
{
    buffer_ramp_down(s, pull_last, frames);
    pull_last[0] = pull_last[1] = 0;
    P_ADD(P.silence, (uint64_t)frames);
    unplayed_note(frames);
    P_STORE(P.ramp_in, 1);
}

/* The audio lock, tried every LOCK_POLL_NS for at most a quarter of the
   device period (and once more after a pause that overran it, so only a
   lock still held then is a miss); 1 when held.  *waited: the time it took
   or gave up after; *who: the function that held it. */
static int pull_lock(Uint64 limit, Uint64 *waited, const char **who)
{
    Uint64 start = 0;
    int tried = 0;

    *waited = 0;
    for (;;) {
        Uint64 now;

        if (SDL_TryLockMutex(audio_mutex)) {
            if (tried) {
                *waited = SDL_GetTicksNS() - start;
            }
            return 1;
        }
        now = SDL_GetTicksNS();
        if (!tried) {
            tried = 1;
            start = now;
            *who = ico_audio_lock_holder();
        } else if (now - start >= limit) {
            *waited = now - start;
            return 0;
        }
        SDL_DelayPrecise(LOCK_POLL_NS);
    }
}

/* The callback's render, the lock held.  A longer period's (longer_frames)
   goes in parts of a usual one, the lock given back between them, so the
   game's side never waits for all of it. */
static void pull_part(int16_t *to, int n)
{
    const Uint64 r0 = SDL_GetTicksNS();
    Uint64 rn;

    pull_render(to, n);
    rn = SDL_GetTicksNS() - r0;
    P_ADD(P.render_ns, rn);
    P_ADD(P.renders, 1);
    if (rn > P_LOAD(P.render_max_ns)) {
        P_STORE(P.render_max_ns, rn); /* this thread alone raises it */
    }
}

/* `n` frames; fewer when the lock did not come back within what is left of
   the callback's quarter period.  *waited: the longest wait, *held: whether
   the lock is held at the end. */
static int pull_parts(int n, Uint64 *waited, const char **who, int *held)
{
    Uint64 left = period_ns / 4;
    int at = 0;

    left -= *waited < left ? *waited : left;
    *held = 1;
    while (longer_frames > 0 && n - at > PULL_MIN_FRAMES) {
        const char *w = NULL;
        Uint64 t;

        pull_part(pull_buf + at * CHANNELS, PULL_MIN_FRAMES);
        at += PULL_MIN_FRAMES;
        SDL_UnlockMutex(audio_mutex);
        P_STORE(P.rest, 1);
        *held = pull_lock(left, &t, &w);
        if (t > *waited) {
            *waited = t;
            *who = w;
        }
        left -= t < left ? t : left;
        if (!*held) {
            P_STORE(P.rest, 0);
            return at;
        }
    }
    pull_part(pull_buf + at * CHANNELS, n - at);
    P_STORE(P.rest, 0);
    return n;
}

/* The device is about to be opened again: the sound fades out over
   RAMP_FRAMES, then silence, while the SPU2 goes on. */
static void pull_leave(int n)
{
    int from = 0, i;

    if (P_LOAD(P.left_ns) == 0) {
        for (; from < n && from < RAMP_FRAMES; from++) {
            for (i = 0; i < CHANNELS; i++) {
                int16_t *v = &pull_buf[from * CHANNELS + i];

                *v = (int16_t)(*v * (RAMP_FRAMES - 1 - from) / RAMP_FRAMES);
            }
        }
        P_STORE(P.left_ns, SDL_GetTicksNS());
    }
    memset(pull_buf + from * CHANNELS, 0, (size_t)(n - from) * BYTES_PER_FRAME);
}

/* A quiet moment is waited for (the lead steps): whether this render is
   heard, over 1/500 of full scale */
static void pull_listen(int n)
{
    int i;

    for (i = 0; i < n * CHANNELS; i++) {
        if (pull_buf[i] > 64 || pull_buf[i] < -64) {
            P_STORE(P.loud_ns, SDL_GetTicksNS());
            return;
        }
    }
}

/* Counts the callbacks in a row that ask for a size far from the period
   (lead_device). */
static void pull_odd(int take)
{
    const int period = (int)(period_ns * 48 / 1000000u);
    const int known = P_LOAD(P.odd_known);

    if (SDL_abs(take - period) <= period / 8 || SDL_abs(take - known) <= known / 8) {
        P_STORE(P.odd, 0);
        return;
    }
    if (SDL_abs(take - P.odd_take) > take / 8) {
        P_STORE(P.odd, 0);
    }
    P_STORE(P.odd_take, take);
    P_ADD(P.odd, 1);
}

/* pull_cb's body: SDL's audio thread, inside the stream's lock, when the
   device wants sound: `total` bytes (input format, the frequency ratio counted) are
   about to be taken, `additional` of them not queued yet.  Renders enough
   that the lead stays queued after the take; see the file comment. */
static void pull_fill(SDL_AudioStream *s, int additional, int total)
{
    const int queued = SDL_GetAudioStreamQueued(s) / BYTES_PER_FRAME;
    const int need = additional / BYTES_PER_FRAME;
    const int take = total / BYTES_PER_FRAME;
    int want = take + lead_frames - queued;
    int n, cut = 0, held = 1;
    Uint64 waited = 0;
    const char *who = NULL;

    if (want < need) {
        want = need;
    }
    if (want > PULL_MAX_FRAMES) {
        want = PULL_MAX_FRAMES;
    }
    if (want <= 0 || pull_render == NULL || audio_mutex == NULL) {
        P_STORE(P.queued, queued > take ? queued - take : 0);
        return;
    }
    /* the bound: at most pull_bound past the game's frames (the callback's
       own counts: before the lock, which a held-back callback does not
       take) */
    n = pull_allow(want, &cut);
    if (n > 0 && !pull_lock(period_ns / 4, &waited, &who)) {
        /* the game's side holds the SPU2: its time stands still; the lead
           plays, and silence ramped down from the last frame covers what
           it does not (`need`, SDL's count past what is queued; at least
           the ramp) */
        int put = 0;

        note_wait(waited, who);
        P_ADD(P.misses, 1);
        if (need > 0) {
            put = need > RAMP_FRAMES ? need : RAMP_FRAMES;
            pull_silence(s, put);
        }
        P_STORE(P.queued, queued + put > take ? queued + put - take : 0);
        return;
    }
    if (n > 0) {
        int q8;

        n = pull_parts(n, &waited, &who, &held);
        note_wait(waited, who);
        if (held) {
            SDL_UnlockMutex(audio_mutex);
        } else {
            P_ADD(P.misses, 1);
        }
        q8 = ico_audio_volume_q8(); /* one read: Settings may change it */
        if (q8 != 256) {
            ico_audio_scale(pull_buf, pull_buf, n * CHANNELS, q8);
        }
        if (__atomic_exchange_n(&P.ramp_in, 0, __ATOMIC_ACQ_REL) != 0) {
            ramp_up(pull_buf, n);
        }
        if (P_LOAD(P.leave)) {
            pull_leave(n);
        }
        if (P_LOAD(P.seek)) {
            pull_listen(n);
        }
        pull_last[0] = pull_buf[2 * (n - 1)];
        pull_last[1] = pull_buf[2 * (n - 1) + 1];
        SDL_PutAudioStreamData(s, pull_buf, n * BYTES_PER_FRAME);
        P_ADD(P.frames, (uint64_t)n);
        pull_ahead += n;
    }
    if (cut && held) {
        pull_holding = 1; /* after a render (or none left to make): not on a lock miss */
    }
    note_ahead(pull_ahead);
    if (n < want && need > n) {
        /* held back: SDL's shortfall is silence */
        const int put = need - n > RAMP_FRAMES ? need - n : RAMP_FRAMES;

        pull_silence(s, put);
        P_ADD(P.held, held ? (uint64_t)put : 0u);
        n += put;
    }
    P_STORE(P.queued, queued + n > take ? queued + n - take : 0);
}

/* The stream's get-callback: the counts and the device's time around
   pull_fill. */
static void SDLCALL pull_cb(void *user, SDL_AudioStream *s, int additional, int total)
{
    const uint64_t cpu0 = thread_cpu_ns();
    const Uint64 t0 = SDL_GetTicksNS();
    const int fresh = __atomic_exchange_n(&P.fresh, 0, __ATOMIC_ACQ_REL) != 0;
    const Uint64 gap = pull_prev_ns != 0 ? t0 - pull_prev_ns : 0;
    /* SDL's thread came late: the device may have run dry */
    const int late = !fresh && gap > 2 * period_ns;
    const double frames = total / BYTES_PER_FRAME;
    const double ratio = SDL_GetAudioStreamFrequencyRatio(s);
    float rate; /* without the trim */

    (void)user;
    __atomic_load(&rate_ratio, &rate, __ATOMIC_RELAXED);
    P_ADD(P.callbacks, 1);
    P_ADD(P.asked, 1);
    if (late) {
        P_ADD(P.late, 1);
        if (pull_ran > period_ns) {
            P_ADD(P.late_ran, 1);
        }
        if (gap > P_LOAD(P.gap_max_ns)) {
            P_STORE(P.gap_max_ns, gap);
        }
    }
#if defined(__linux__)
    if (fresh) {
        P_STORE(P.tid, (int)syscall(SYS_gettid));
    }
#endif
    if (!fresh && gap > period_ns) {
        const Uint64 by = gap - period_ns;
        int i;

        for (i = 0; i < ICO_LEAD_SIZES; i++) {
            if (by > (i == 0 ? own_ns : (Uint64)ico_lead_ms[i] * 1000000u)) {
                P_ADD(P.over[i], 1);
            }
        }
        if (by > P_LOAD(P.over_max_ns)) {
            P_STORE(P.over_max_ns, by);
        }
    }
    device_time(t0, fresh, late);
    P_STORE(P.gap, late);
    pull_prev_ns = t0;
    P_STORE(P.last_ns, t0);
    pull_served = (int64_t)(frames * 1e9 / (RATE * (ratio > 0.0 ? ratio : 1.0)));
    unplayed_note(ratio > 0.0 ? frames * ((double)rate / ratio - 1.0) : 0.0);
    pull_odd((int)(frames / (ratio > 0.0 ? ratio : 1.0)));
    pull_fill(s, additional, total);
    pull_ran = SDL_GetTicksNS() - t0;
    if (pull_ran > P_LOAD(P.run_max_ns)) {
        P_STORE(P.run_max_ns, pull_ran);
        P_STORE(P.run_max_cpu, thread_cpu_ns() - cpu0);
    }
}

/* the playback device called `name`, 0 when none is.  A name as long as
   the list's buffers hold (ico_audio_sdl_devices cuts at
   ICO_AUDIO_DEVICE_NAME_MAX - 1 bytes, and Settings saves what it listed)
   matches a device whose name starts with it, when no name is equal. */
static SDL_AudioDeviceID find_device(const char *name)
{
    SDL_AudioDeviceID found = 0, prefixed = 0;
    SDL_AudioDeviceID *ids;
    const size_t len = strlen(name);
    int n = 0;
    int i;

    ids = SDL_GetAudioPlaybackDevices(&n);
    for (i = 0; ids != NULL && i < n && found == 0; i++) {
        const char *s = SDL_GetAudioDeviceName(ids[i]);

        if (s == NULL) {
            continue;
        }
        if (strcmp(s, name) == 0) {
            found = ids[i];
        } else if (prefixed == 0 && len >= ICO_AUDIO_DEVICE_NAME_MAX - 1 &&
                   strncmp(s, name, len) == 0) {
            prefixed = ids[i];
        }
    }
    SDL_free(ids);
    return found != 0 ? found : prefixed;
}

/* The stream on `name`'s device, or the default, with the callback `cb`,
   in *out (NULL when none opens) and the named device it is on in
   *named (0: the default); paused, as SDL_OpenAudioDeviceStream leaves
   it.  No state of the output's is touched but the unknown name's
   once-a-run flag: the open's thread runs it (open_thread) while the main
   thread renders, and SDL's device and stream calls here are safe from
   any thread (SDL_audio.h). */
static void open_device(const char *name, SDL_AudioStreamCallback cb, SDL_AudioStream **out,
                        SDL_AudioDeviceID *named, int or_default)
{
    SDL_AudioSpec spec;
    SDL_AudioDeviceID id = 0;
    SDL_AudioStream *s = NULL;

    memset(&spec, 0, sizeof(spec));
    spec.format = SDL_AUDIO_S16LE;
    spec.channels = CHANNELS;
    spec.freq = 48000;
    *named = 0;
    if (name != NULL && name[0] != '\0') {
        id = find_device(name);
        if (id == 0 && !logged_unknown) {
            logged_unknown = 1;
            fprintf(stderr, "audio: no output device called \"%s\"; using the default\n", name);
        }
    }
    if (id == 0 && !or_default && name[0] != '\0') {
        *out = NULL;
        SDL_SetError("no output device called \"%s\"", name);
        return;
    }
    if (id != 0) {
        s = SDL_OpenAudioDeviceStream(id, &spec, cb, NULL);
        if (s != NULL) {
            *named = id;
        } else {
            fprintf(stderr, "audio: cannot open \"%s\" (%s)%s\n", name, SDL_GetError(),
                    or_default ? "; using the default" : "");
            if (!or_default) {
                *out = NULL;
                return;
            }
        }
    }
    if (s == NULL) {
        s = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, cb, NULL);
    }
    if (s == NULL) {
        fprintf(stderr, "audio: no audio device (%s); no sound\n", SDL_GetError());
    }
    *out = s;
}

/* The opened stream (`stream`, on `chosen`) started: the rate ratio, the
   pull path's accounting (pull_render set: the callback is on the stream)
   or the sync path's cushion of silence, then playing.  `ahead`: how far the
   SPU2 is ahead of the game already.  Main thread. */
static void start_stream(int ahead)
{
    applied_ratio = rate_ratio;
    if (rate_ratio != 1.0f) {
        SDL_SetAudioStreamFrequencyRatio(stream, rate_ratio);
    }
    if (pull_render != NULL) {
        pull_start(); /* before the device starts: no callback yet */
        pull_ahead = ahead;
    } else {
        buffer_silence(cushion_frames());
        push_last[0] = push_last[1] = 0;
    }
    SDL_ResumeAudioStreamDevice(stream);
    if (chosen != 0) {
        fprintf(stderr, "audio: output on \"%s\"\n", stream_name);
    }
}

/* the stream on `name`'s device, or the default; playing.  The pull path
   (pull_render set) opens it with the callback and primes nothing; the
   sync path primes the cushion with silence.  Main thread, at run time
   (the Settings menu's move, a removed device, the fall-back); the start's
   open runs on its own thread (ico_audio_sdl_open_begin). */
static int open_stream(const char *name)
{
    if (name != stream_name) {
        snprintf(stream_name, sizeof(stream_name), "%s", name != NULL ? name : "");
    }
    open_device(stream_name, pull_render != NULL ? pull_cb : NULL, &stream, &chosen, 1);
    if (stream == NULL) {
        return -1;
    }
    start_stream(0);
    return 0;
}

/* The one line that says which audio drivers this SDL has and which it chose (a build without the
 * PipeWire and PulseAudio backends plays through ALSA's default device only, which on a desktop
 * without the ALSA plugins of its sound server is not the sink the player listens on), right after
 * the audio subsystem starts, so a device open that then fails still names the driver it tried.
 * On Linux the plain line follows when ALSA was chosen: neither sound server answered, or the
 * player's SDL_AUDIO_DRIVER named it. Once a run: the open runs once at the start (the Settings
 * menu's reopen moves the stream, not the driver). */
static void log_drivers(void)
{
    char list[256];
    size_t used = 0;
    int n = SDL_GetNumAudioDrivers();
    const char *cur = SDL_GetCurrentAudioDriver();

    list[0] = '\0';
    for (int i = 0; i < n; i++) {
        const char *name = SDL_GetAudioDriver(i);
        int w;

        if (name == NULL)
            continue;
        w = snprintf(list + used, sizeof list - used, "%s%s", used != 0 ? " " : "", name);
        if (w < 0 || (size_t)w >= sizeof list - used)
            break;
        used += (size_t)w;
    }
    fprintf(stderr, "audio: SDL audio drivers built in: %s; using %s\n",
            used != 0 ? list : "(none)", cur != NULL ? cur : "?");
#if defined(__linux__) && !defined(__ANDROID__)
    if (cur != NULL && strcmp(cur, "alsa") == 0) {
        const char *hint = SDL_GetHint(SDL_HINT_AUDIO_DRIVER);

        if (hint != NULL && hint[0] != '\0')
            fprintf(stderr,
                    "audio: ALSA was chosen (SDL_AUDIO_DRIVER=%s); playing through ALSA's "
                    "default device\n",
                    hint);
        else
            fprintf(stderr, "audio: no sound server found (PipeWire or PulseAudio); playing "
                            "through ALSA's default device\n");
    }
#endif
}

/* --- the start's open ----------------------------------------------------------- */

/* The open's thread is waited for this long at the shutdown before it is
   left behind (ico_audio_sdl_close); a test may set it shorter. */
#ifndef OPEN_CLOSE_WAIT_MS
#define OPEN_CLOSE_WAIT_MS 2000
#endif

/* One open on its own thread: the result, and who frees the job.  The
   thread writes stream, named, done_ns and done under m; the main thread
   reads them once done is 1 (release/acquire).  abandoned (under m): the
   main thread gave up at the shutdown; the thread then closes what it
   opened and frees the job itself. */
typedef struct OpenJob {
    SDL_Mutex *m;
    SDL_Condition *cv;
    SDL_Thread *thread;
    char name[ICO_AUDIO_DEVICE_NAME_MAX]; /* the device asked for (a copy) */
    SDL_AudioStream *old;                 /* closed first (the lead steps), or NULL */
    SDL_AudioStream *stream;              /* NULL: no device opened */
    SDL_AudioDeviceID named;
    Uint64 begin_ns, done_ns;
    int done;
    int abandoned;
    int only_named; /* no default in the named device's place */
} OpenJob;

static OpenJob *open_job;        /* the open under way, until the adoption or the close */
static IcoAudioRender open_pull; /* the pull path's render, set at the adoption */
static int audio_up;             /* SDL_INIT_AUDIO up (from the begin to the close) */
/* the tests' stand-in for the device open (on the open's thread); NULL:
   open_device */
static SDL_AudioStream *(*open_hook)(SDL_AudioDeviceID *named);
/* open threads that returned (the tests wait for a thread left behind) */
static int open_threads_out;
static int open_threads_in; /* started (main thread) */
/* the app went to the background while the device opened (Android): the
   adoption pauses the device again (ico_audio_sdl_pause) */
static int open_paused;
/* who holds the output paused (pause_hold.h), and the pause itself */
static volatile unsigned pause_holders;
static void pause_raw(int paused);

static void open_job_free(OpenJob *j)
{
    if (j->cv != NULL) {
        SDL_DestroyCondition(j->cv);
    }
    if (j->m != NULL) {
        SDL_DestroyMutex(j->m);
    }
    SDL_free(j);
}

/* The open's thread: the device opened without the callback (push mode:
   nothing renders before the adoption sets the callback) and paused, the
   result published. */
static int SDLCALL open_thread(void *arg)
{
    OpenJob *j = (OpenJob *)arg;
    SDL_AudioStream *s = NULL;
    SDL_AudioDeviceID named = 0;
    int abandoned;

    if (j->old != NULL) {
        /* SDL keeps a device's period until its last stream has closed */
        SDL_DestroyAudioStream(j->old);
        j->old = NULL;
    }
    if (open_hook != NULL) {
        s = open_hook(&named);
        if (s == NULL) {
            fprintf(stderr, "audio: no audio device (%s); no sound\n", SDL_GetError());
        }
    } else {
        open_device(j->name, NULL, &s, &named, !j->only_named);
    }
    SDL_LockMutex(j->m);
    j->stream = s;
    j->named = named;
    j->done_ns = SDL_GetTicksNS();
    __atomic_store_n(&j->done, 1, __ATOMIC_RELEASE);
    abandoned = j->abandoned;
    SDL_BroadcastCondition(j->cv);
    SDL_UnlockMutex(j->m);
    if (abandoned) {
        /* the main thread left at the shutdown: this thread's to close */
        if (s != NULL) {
            SDL_DestroyAudioStream(s);
        }
        open_job_free(j);
    }
    __atomic_fetch_add(&open_threads_out, 1, __ATOMIC_RELEASE);
    return 0;
}

static void open_start(OpenJob *j)
{
    open_threads_in++;
    j->thread = SDL_CreateThread(open_thread, "ico-audio-open", j);
    if (j->thread == NULL) {
        /* no thread: the open here (the wait finds it done) */
        fprintf(stderr, "audio: no thread for the device's open (%s); opening it here\n",
                SDL_GetError());
        open_thread(j);
    }
}

int ico_audio_sdl_open_begin(IcoAudioRender pull, const char *why)
{
    const char *dev = getenv("ICO_AUDIO_DEVICE");
    const char *drv;
    OpenJob *j;
    Uint64 t0;

    if (audio_up) {
        return -1; /* once a run */
    }
    ico_audio_sdl_device_hints(); /* audio_sdl_hints.h: the music's opener sets the same */
    t0 = SDL_GetTicksNS();
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        fprintf(stderr, "audio: SDL audio unavailable (%s); no sound\n", SDL_GetError());
        return -1;
    }
    fprintf(stderr, "audio: SDL audio subsystem up in %.1f ms\n",
            (double)(SDL_GetTicksNS() - t0) / 1e6);
    audio_up = 1;
    log_drivers();
    cushion_level = 0; /* before the adoption primes it */
    open_pull = pull;
    sync_why = why != NULL ? why : "";
    if (open_pull != NULL && lock_create() != 0) {
        fprintf(stderr, "audio: no lock for the device's thread (%s); on the game's clock\n",
                SDL_GetError());
        open_pull = NULL;
        sync_why = "no lock";
    }
    snprintf(stream_name, sizeof(stream_name), "%s", dev != NULL ? dev : "");
    j = (OpenJob *)SDL_calloc(1, sizeof(*j));
    if (j != NULL) {
        j->m = SDL_CreateMutex();
        j->cv = SDL_CreateCondition();
        snprintf(j->name, sizeof(j->name), "%s", stream_name);
    }
    if (j == NULL || j->m == NULL || j->cv == NULL) {
        fprintf(stderr, "audio: no memory for the device's open (%s); no sound\n", SDL_GetError());
        if (j != NULL) {
            open_job_free(j);
        }
        lock_destroy();
        open_pull = NULL;
        audio_up = 0;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return -1;
    }
    drv = SDL_GetCurrentAudioDriver();
    fprintf(stderr, "audio: opening the output device (SDL %s)...\n", drv != NULL ? drv : "?");
    j->begin_ns = SDL_GetTicksNS();
    open_job = j;
    open_start(j);
    return 0;
}

int ico_audio_sdl_open_wait_ms(int ms)
{
    OpenJob *j = open_job;
    Uint64 deadline;
    int done;

    if (j == NULL) {
        return 1;
    }
    deadline = SDL_GetTicksNS() + (Uint64)(ms > 0 ? ms : 0) * 1000000u;
    SDL_LockMutex(j->m);
    while (!(done = __atomic_load_n(&j->done, __ATOMIC_ACQUIRE))) {
        const Uint64 now = SDL_GetTicksNS();

        if (now >= deadline) {
            break;
        }
        SDL_WaitConditionTimeout(j->cv, j->m, (Sint32)((deadline - now + 999999u) / 1000000u));
    }
    SDL_UnlockMutex(j->m);
    return done;
}

int ico_audio_sdl_open_pending(void)
{
    return open_job != NULL;
}

int ico_audio_sdl_open_elapsed_ms(void)
{
    return open_job != NULL ? (int)((SDL_GetTicksNS() - open_job->begin_ns) / 1000000u) : 0;
}

/* The finished job's thread joined (it has published: it returns at
   once), the job freed; its stream and the time it took handed back. */
static SDL_AudioStream *open_reap(SDL_AudioDeviceID *named, double *ms)
{
    OpenJob *j = open_job;
    SDL_AudioStream *s;

    if (j->thread != NULL) {
        SDL_WaitThread(j->thread, NULL);
    }
    s = j->stream;
    *named = j->named;
    *ms = (double)(j->done_ns - j->begin_ns) / 1e6;
    open_job = NULL;
    open_job_free(j);
    return s;
}

int ico_audio_sdl_open_adopt(void)
{
    SDL_AudioDeviceID named = 0;
    SDL_AudioStream *s;
    double ms = 0.0;

    if (open_job == NULL) {
        return stream != NULL ? 1 : -1;
    }
    if (!__atomic_load_n(&open_job->done, __ATOMIC_ACQUIRE)) {
        return 0;
    }
    s = open_reap(&named, &ms);
    if (s == NULL) {
        fprintf(stderr, "audio: the output device did not open (%.0f ms)\n", ms);
        lock_destroy();
        open_pull = NULL;
        audio_up = 0;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return -1;
    }
    stream = s;
    chosen = named;
    pull_render = open_pull;
    subsystem = 1;
    if (pull_render != NULL) {
        /* the device is paused: no callback runs before the resume in
           start_stream (SDL takes the stream's lock to set it) */
        SDL_SetAudioStreamGetCallback(stream, pull_cb, NULL);
    }
    start_stream(0);
    underruns = drops = 0;
    last_push_ns = 0;
    quiet_frames = 0;
    cushion_peak = cushion_frames();
    if (pull_render != NULL) {
        fprintf(stderr,
                "audio: SDL driver %s, 48 kHz stereo, played on the device's clock: %d frames a "
                "callback (%.1f ms at the device's %d Hz), %.1f ms kept ahead\n",
                SDL_GetCurrentAudioDriver() != NULL ? SDL_GetCurrentAudioDriver() : "?",
                device_frames, device_frames * 1000.0 / device_rate, device_rate,
                lead_frames * 1000.0 / RATE);
    } else {
        fprintf(stderr,
                "audio: SDL driver %s, 48 kHz stereo, %d ms buffered (up to %d ms after a dry "
                "queue); on the game's clock (%s)\n",
                SDL_GetCurrentAudioDriver() != NULL ? SDL_GetCurrentAudioDriver() : "?",
                cushion_frames() * 1000 / RATE, CUSHION_MAX_FRAMES * 1000 / RATE, sync_why);
    }
    fprintf(stderr, "audio: the device opened after %.0f ms\n", ms);
    if (open_paused) {
        open_paused = 0;
        pause_raw(1);
    }
    return 1;
}

/* an open's thread left running at the exit (open_abandon):
   ico_audio_sdl_open_left */
static int open_left;

/* The shutdown with the open still under way: waited for at most
   OPEN_CLOSE_WAIT_MS, then closed unused; 1 when its thread was left
   behind (SDL's audio must stay up under it). */
static int open_abandon(void)
{
    SDL_AudioDeviceID named = 0;
    SDL_AudioStream *s;
    SDL_Thread *t = NULL;
    double ms = 0.0;
    int elapsed = 0;
    int left = 0;

    ico_audio_sdl_open_wait_ms(OPEN_CLOSE_WAIT_MS);
    SDL_LockMutex(open_job->m);
    if (!__atomic_load_n(&open_job->done, __ATOMIC_ACQUIRE)) {
        /* the thread closes and frees from here: nothing of the job is
           read after the unlock */
        open_job->abandoned = 1;
        t = open_job->thread;
        elapsed = ico_audio_sdl_open_elapsed_ms();
        left = 1;
    }
    SDL_UnlockMutex(open_job->m);
    if (left) {
        open_job = NULL;
        fprintf(stderr,
                "audio: at the exit the output device had not opened after %d ms; its open is "
                "left running (SDL's audio stays up)\n",
                elapsed);
        if (t != NULL) {
            SDL_DetachThread(t);
        }
        open_left = 1;
        return 1;
    }
    s = open_reap(&named, &ms);
    if (s != NULL) {
        SDL_DestroyAudioStream(s);
    }
    fprintf(stderr, "audio: the output device opened after %.0f ms, at the exit; closed unused\n",
            ms);
    return 0;
}

int ico_audio_sdl_open_left(void)
{
    return open_left;
}

int ico_audio_sdl_devices(char names[][ICO_AUDIO_DEVICE_NAME_MAX], int max)
{
    SDL_AudioDeviceID *ids;
    int n = 0;
    int k = 0;
    int i;

    if (!subsystem || names == NULL || max <= 0) {
        return 0;
    }
    ids = SDL_GetAudioPlaybackDevices(&n);
    for (i = 0; ids != NULL && i < n && k < max; i++) {
        const char *s = SDL_GetAudioDeviceName(ids[i]);

        if (s != NULL && s[0] != '\0') {
            snprintf(names[k++], ICO_AUDIO_DEVICE_NAME_MAX, "%s", s);
        }
    }
    SDL_free(ids);
    return k;
}

/* --- the lead steps -------------------------------------------------------------- */

/* A device whose thread keeps coming late and loses sound by it is opened
   again with a longer period, and with a shorter one after a long punctual
   time (lead_follow.h decides).  In steps on the main thread, each a
   vsync's (ico_audio_sdl_game_step), so the game waits for nothing: a quiet
   moment is waited for (LEAD_SEEKS), at most a while; the callback fades
   out; once that has been played the stream loses its callback, and a
   thread closes it and opens the next (open_thread) while each vsync here
   renders and drops the game's frames, so the SPU2 stays with the game;
   then the new stream starts, ramped in.  An open that fails, or takes
   LEAD_OPEN_WAIT_MS, is followed by one with the device's own period, and
   that by more every LEAD_RETRY_MS; past LEAD_TRIES the watchdog's
   fall-back (audio_host.c pull_watch) has the last word. */
#ifndef LEAD_OPEN_WAIT_MS
#define LEAD_OPEN_WAIT_MS 2000
#endif
#ifndef LEAD_RETRY_MS
#define LEAD_RETRY_MS 1000
#endif
#define LEAD_TRIES 5
/* silence this long is a quiet moment: a load, a pause, a fade between
   rooms; on top of a period, as a callback stamps the sound once */
#define LEAD_SILENT_NS 100000000u
/* the longest it is waited for: a step up ends the crackle, a step down only
   takes delay away.  Past it the device is opened again with the sound still
   playing, faded out and in.  A film's start waits for none: its sound ring
   is short, and the fade is over before its first sounds are far in. */
#define LEAD_SEEK_UP_NS 10000000000u
#define LEAD_SEEK_DOWN_NS 300000000000u
/* callbacks in a row that ask for another size before the device's period is
   read again */
#define LEAD_ODD_CALLS 50

static struct {
    IcoLead l;

    enum { LEAD_IDLE, LEAD_SEEKS, LEAD_LEAVES, LEAD_OPENS, LEAD_RETRIES } phase;

    int want;         /* the size asked for */
    int tries;        /* opens of this step that failed */
    int film_from;    /* the size before a film took it down, 0: none */
    int slow_said;    /* the open's log lines */
    Uint64 from_ns;   /* the phase's start */
    Uint64 was_ns;    /* the period before */
    unsigned said;    /* the windows at the last look for the log */
    const char *told; /* the reason last logged at this period */
    int64_t lost_at;  /* P.lost as this period began, for the log */
    Uint64 open_ns;   /* and when it did, 0: not noted yet */
} lead;

/* the kinds of a window not counted that the log has named, this run */
static unsigned lead_busy_told;

void ico_audio_sdl_busy(unsigned what)
{
    (void)__atomic_fetch_or(&P.busy, what, __ATOMIC_ACQ_REL);
}

static const char *lead_driver(void)
{
    const char *d = SDL_GetCurrentAudioDriver();

    return d != NULL ? d : "?";
}

/* Whether another open can bring a longer period at all.  WASAPI cannot:
   SDL opens it in shared mode, where the engine's own period is the longest
   there is (IAudioClient3's maximum, 10 ms with the usual drivers), SDL has
   no way to ask for that, and its open is the one known not to return for
   half a minute (the open, below). */
static int lead_can(void)
{
    return strcmp(lead_driver(), "wasapi") != 0;
}

static void lead_hint(int size)
{
    char frames[16];

    if (size == 0) {
        ico_audio_sdl_device_hints();
        return;
    }
    snprintf(frames, sizeof(frames), "%d",
             ico_lead_ms[size] * (device_rate > 0 ? device_rate : RATE) / 1000);
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, frames);
}

/* The device's own period again and the measuring from the start: another
   device, or the end of the pull path.  No open under way. */
static void lead_reset(void)
{
    memset(&lead, 0, sizeof(lead));
    lead_keep = 0;
    lead_hint(0);
    P_STORE(P.leave, 0);
    P_STORE(P.left_ns, 0);
    P_STORE(P.seek, 0);
}

/* The game's frames of a vsync with no device to render them: rendered and
   dropped, so far as the SPU2 is not ahead of them already.  No callback
   runs. */
static void lead_render(void)
{
    const uint64_t g = P_LOAD(game_frames);
    uint64_t n = g - pull_game_seen;

    pull_game_seen = g;
    if (n <= (uint64_t)pull_ahead) {
        pull_ahead -= (int)n;
        return;
    }
    n -= (uint64_t)pull_ahead;
    pull_ahead = 0;
    ico_audio_lock();
    while (n > 0) {
        const int k = n > PULL_MIN_FRAMES ? PULL_MIN_FRAMES : (int)n;

        pull_render(pull_buf, k);
        n -= (uint64_t)k;
    }
    ico_audio_unlock();
}

/* The open of size lead.want on its own thread, `old` closed there first;
   0 without the memory for it (nothing changed). */
static int lead_begin(SDL_AudioStream *old)
{
    OpenJob *j = (OpenJob *)SDL_calloc(1, sizeof(*j));

    if (j != NULL) {
        j->m = SDL_CreateMutex();
        j->cv = SDL_CreateCondition();
    }
    if (j == NULL || j->m == NULL || j->cv == NULL) {
        if (j != NULL) {
            open_job_free(j);
        }
        return 0;
    }
    snprintf(j->name, sizeof(j->name), "%s", stream_name);
    /* the named device is tried again before the default takes its place */
    j->only_named = lead.tries < 3;
    if (old != NULL) {
        /* waits for a callback in progress; none runs after it */
        SDL_SetAudioStreamGetCallback(old, NULL, NULL);
    }
    j->old = old;
    lead_hint(lead.want);
    lead.phase = LEAD_OPENS;
    lead.slow_said = 0;
    lead.from_ns = j->begin_ns = SDL_GetTicksNS();
    open_job = j;
    open_start(j);
    return 1;
}

static void lead_open(void)
{
    SDL_AudioStream *const old = stream;

    if (lead.l.size == 0) {
        lead_keep = lead_frames;
    }
    lead.was_ns = period_ns;
    lead.tries = 0;
    if (!lead_begin(old)) {
        /* no memory: the device goes on as it is */
        lead.l.off = 1;
        lead.phase = LEAD_IDLE;
        P_STORE(P.leave, 0);
        P_STORE(P.left_ns, 0);
        return;
    }
    stream = NULL;
}

/* The open failed or hangs: the next with the device's own period. */
static void lead_failed(void)
{
    lead.tries++;
    lead.want = 0;
    lead.l.off = 1; /* no further try with this device */
    lead.film_from = 0;
    lead.phase = LEAD_RETRIES;
    lead.from_ns = SDL_GetTicksNS();
}

/* The open under way left to its thread, which closes what it opens; 0 when
   it finished meanwhile. */
static int lead_abandon(void)
{
    OpenJob *j = open_job;
    SDL_Thread *t = NULL;
    int left = 0;

    SDL_LockMutex(j->m);
    if (!__atomic_load_n(&j->done, __ATOMIC_ACQUIRE)) {
        j->abandoned = 1;
        t = j->thread;
        left = 1;
    }
    SDL_UnlockMutex(j->m);
    if (left) {
        open_job = NULL;
        if (t != NULL) {
            SDL_DetachThread(t);
        }
    }
    return left;
}

/* The finished open: the new stream started, or the next try. */
static void lead_adopt(void)
{
    double ms;
    const int ahead = pull_ahead;
    const int longer = lead.want > lead.l.size;

    stream = open_reap(&chosen, &ms);
    if (stream == NULL) {
        fprintf(stderr, "audio: the output did not open again (%.0f ms, try %d)%s\n", ms,
                lead.tries + 1, lead.want > 0 ? "; next with the device's own period" : "");
        lead_failed();
        return;
    }
    lead.phase = LEAD_IDLE;
    lead.told = NULL;
    lead.open_ns = 0;
    if (lead.want == 0) {
        lead_keep = 0;
    }
    ico_lead_took(&lead.l, lead.want);
    P_STORE(P.leave, 0);
    P_STORE(P.left_ns, 0);
    SDL_SetAudioStreamGetCallback(stream, pull_cb, NULL);
    start_stream(ahead);
    if (open_paused) {
        open_paused = 0;
        pause_raw(1);
    }
    fprintf(stderr,
            "audio: the output opened again in %.0f ms (SDL %s): %d frames a callback (%.1f ms at "
            "the device's %d Hz), %.1f ms kept ahead\n",
            ms, lead_driver(), device_frames, device_frames * 1000.0 / device_rate, device_rate,
            lead_frames * 1000.0 / RATE);
    if (longer && period_ns < lead.was_ns + lead.was_ns / 8) {
        /* a device that sets its own period */
        lead.l.off = 1;
        ico_lead_took(&lead.l, 0);
        lead_hint(0);
        fprintf(stderr, "audio: the device keeps its own period; it stays at this one\n");
    }
}

/* A vsync without a device. */
static void lead_waits(Uint64 now)
{
    const Uint64 ms = (now - lead.from_ns) / 1000000u;

    lead_render();
    if (lead.phase == LEAD_RETRIES) {
        if (lead.tries >= LEAD_TRIES) {
            lead.phase = LEAD_IDLE; /* no stream: the watchdog's fall-back */
        } else if ((lead.tries == 1 || ms >= LEAD_RETRY_MS) && !lead_begin(NULL)) {
            lead_failed();
        }
        return;
    }
    if (P_LOAD(open_job->done)) {
        lead_adopt();
    } else if (ms >= LEAD_OPEN_WAIT_MS && lead.want > 0) {
        if (lead_abandon()) {
            fprintf(stderr,
                    "audio: the output has not opened again in %d ms with %d ms a callback; trying "
                    "the device's own period\n",
                    (int)ms, ico_lead_ms[lead.want]);
            lead_failed();
        }
    } else if (ms / LEAD_OPEN_WAIT_MS > (Uint64)lead.slow_said) {
        lead.slow_said = (int)(ms / LEAD_OPEN_WAIT_MS) * 2; /* 2, 4, 8 s ... */
        fprintf(stderr, "audio: still waiting for the output to open again, %d ms\n", (int)ms);
    }
}

/* SDL moves a stream on the default device to the new default itself, and
   says nothing when only the period differs: the callbacks then ask for
   another size.  The period is read again, and the measuring starts again. */
static void lead_device(void)
{
    SDL_AudioSpec dev;
    int frames = 0;
    double was, is;

    if (P_LOAD(P.odd) < LEAD_ODD_CALLS) {
        return;
    }
    P_STORE(P.odd_known, P_LOAD(P.odd_take)); /* asked about once */
    P_STORE(P.odd, 0);
    memset(&dev, 0, sizeof(dev));
    if (!SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(stream), &dev, &frames) || frames <= 0 ||
        dev.freq <= 0) {
        return;
    }
    was = (double)period_ns / 1e6;
    is = frames * 1000.0 / dev.freq;
    if (is > was * 7 / 8 && is < was * 9 / 8) {
        return; /* it asks for parts of its period */
    }
    SDL_LockAudioStream(stream); /* no callback runs meanwhile */
    lead_reset();
    device_frames = frames;
    device_rate = dev.freq;
    pull_period((int)((long long)frames * RATE / dev.freq));
    P_STORE(P.fresh, 1);
    lead.l.busy = ICO_AUDIO_BUSY_DEVICE;
    SDL_UnlockAudioStream(stream);
    fprintf(stderr,
            "audio: the output moved to a device with another period: %d frames a callback (%.1f "
            "ms at its %d Hz) in place of %.1f ms, %.1f ms kept ahead\n",
            frames, is, dev.freq, was, lead_frames * 1000.0 / RATE);
}

/* The size to use now: what was measured, within a film's limit, and after
   the film what it was before */
static int lead_size(Uint64 now)
{
    const int film = P_LOAD(pull_film);
    const int most = film ? ICO_LEAD_FILM : ICO_LEAD_SIZES - 1;
    uint64_t over[ICO_LEAD_SIZES];
    unsigned windows = lead.l.windows;
    int i;

    for (i = 0; i < ICO_LEAD_SIZES; i++) {
        over[i] = P_LOAD(P.over[i]);
    }
    i = ico_lead_look(&lead.l, now, over, P_LOAD(P.lost), most);
    if (lead.l.windows != windows && lead.l.said == ICO_LEAD_FEW && lead.l.bad == 0 &&
        lead.l.up == 0) {
        P_STORE(P.over_max_ns, 0); /* a punctual window: nothing of it counts */
    }
    if (lead.l.dropped != 0) {
        if (lead_can() && !lead.l.off) {
            fprintf(stderr,
                    "audio: %d ms a callback is not needed now: no callback came more than a "
                    "period late for %d s\n",
                    ico_lead_ms[lead.l.dropped], (int)(ICO_LEAD_KEEP_NS / 1000000000u));
        }
        lead.l.dropped = 0;
    }
    if (!film && lead.film_from > lead.l.size) {
        /* or more, asked for before the film or in it: one open, not two */
        return i > lead.film_from ? i : lead.film_from;
    }
    /* a shorter one waits for a film's end, but for the film's own limit */
    return film && i < lead.l.size && lead.l.size <= most ? lead.l.size : i;
}

/* `waited` ns for a quiet moment, which came or did not */
static void lead_say(int to, Uint64 waited, int quiet)
{
    char after[80];

    const double own = (double)own_ns / 1e6, was = (double)period_ns / 1e6;
    const double is = to == 0 ? own : ico_lead_ms[to];

    snprintf(after, sizeof(after), "%s after %.1f s",
             quiet ? "in a quiet moment" : "with sound playing, as no quiet moment came",
             (double)waited / 1e9);
    if (to > lead.l.size && to == lead.film_from) {
        fprintf(stderr,
                "audio: the film is over: the output opens again with %d ms a callback, as before "
                "it; every sound comes about %.0f ms later (%s)\n",
                ico_lead_ms[to], (is - was) * 1.5, after);
    } else if (to > lead.l.size && lead.film_from != 0) {
        fprintf(stderr,
                "audio: the film is over: the output opens again with %d ms a callback, as asked "
                "for before it; every sound comes about %.0f ms later (%s)\n",
                ico_lead_ms[to], (is - was) * 1.5, after);
    } else if (to > lead.l.size) {
        fprintf(stderr,
                "audio: the device's thread keeps coming late (up to %.0f ms; its period is %.0f "
                "ms) and sound is lost: the output opens again with %d ms a callback; every sound "
                "comes about %.0f ms later (%s)\n",
                (double)P_LOAD(P.over_max_ns) / 1e6, was, ico_lead_ms[to], (is - was) * 1.5, after);
    } else {
        fprintf(stderr,
                "audio: %s: the output opens again with %.0f ms a callback; every sound comes "
                "about %.0f ms sooner (%s)\n",
                lead.l.no_help && lead.l.useless == 0
                    ? "the longer period did not help, one more try if sound goes on being lost"
                : lead.l.no_help
                    ? "the longer period did not help again, so no further try on this device"
                : P_LOAD(pull_film) && to != 0 ? "a film plays"
                                               : "the device's thread has long been punctual",
                is, (was - is) * 1.5, after);
    }
}

/* Whether `ns` passed since `then`, which a callback may have stamped after
   `now` was read */
static int lead_past(Uint64 now, Uint64 then, Uint64 ns)
{
    return now > then && now - then > ns;
}

static void lead_step(void)
{
    const Uint64 now = SDL_GetTicksNS();
    Uint64 limit;
    int want, quiet;
    const unsigned busy = __atomic_exchange_n(&P.busy, 0u, __ATOMIC_ACQ_REL);

    if (busy & ICO_AUDIO_BUSY_RESUME) {
        /* no step ran while the app was in the background: that time was
           neither late nor punctual */
        ico_lead_rest(&lead.l);
    }
    if (lead.phase >= LEAD_OPENS) {
        lead_waits(now);
        return;
    }
    if (stream == NULL || pull_render == NULL || P_LOAD(P.paused) != 0) {
        ico_lead_rest(&lead.l);
        return;
    }
    if (lead.phase == LEAD_LEAVES) {
        const Uint64 left = P_LOAD(P.left_ns);

        /* the fade played: what was queued before it and the device's own
           buffer; or no callback came to make one */
        if ((left != 0 && lead_past(now, left, 3 * period_ns)) ||
            now - lead.from_ns > 1000000000u) {
            lead_open();
        }
        return;
    }
    lead.l.busy |= busy;
    lead_device();
    if (lead.open_ns == 0) {
        lead.open_ns = now;
        lead.lost_at = P_LOAD(P.lost);
    }
    want = lead_size(now);
    if (want == lead.l.size || (want > lead.l.size && !lead_can())) {
        if (lead.phase == LEAD_SEEKS) {
            lead.phase = LEAD_IDLE;
            P_STORE(P.seek, 0);
        }
        return;
    }
    if (lead.phase == LEAD_IDLE) {
        lead.phase = LEAD_SEEKS;
        lead.from_ns = now;
        P_STORE(P.loud_ns, now);
        P_STORE(P.seek, 1); /* the callback notes when it was last heard */
        lead.want = 0;
    }
    if (want > lead.l.size && want != lead.want) {
        const Uint64 waited = now - lead.from_ns;

        /* raised by the window that ends as the limit is reached, or in the
           longer wait of a step down: none left */
        fprintf(stderr, "audio: %d ms a callback is asked for, at a quiet moment or in %d s\n",
                ico_lead_ms[want],
                waited < LEAD_SEEK_UP_NS ? (int)((LEAD_SEEK_UP_NS - waited) / 1000000000u) : 0);
    }
    lead.want = want;
    limit = want > lead.l.size ? LEAD_SEEK_UP_NS : P_LOAD(pull_film) ? 0 : LEAD_SEEK_DOWN_NS;
    quiet = lead_past(now, P_LOAD(P.loud_ns), LEAD_SILENT_NS + period_ns);
    if (!quiet && now - lead.from_ns < limit) {
        return;
    }
    P_STORE(P.seek, 0);
    lead_say(want, now - lead.from_ns, quiet);
    if (P_LOAD(pull_film) && want == ICO_LEAD_FILM && want < lead.l.size) {
        lead.film_from = lead.l.size;
    } else if (!P_LOAD(pull_film)) {
        lead.film_from = 0;
    }
    P_STORE(P.over_max_ns, 0);
    lead.phase = LEAD_LEAVES;
    lead.from_ns = now;
    P_STORE(P.leave, 1);
}

/* What a window that is not counted had in it, for the log */
static const char *lead_busy_word(unsigned what)
{
    return what & ICO_AUDIO_BUSY_START    ? "the game was starting"
           : what & ICO_AUDIO_BUSY_RESUME ? "the sound came back from a pause"
           : what & ICO_AUDIO_BUSY_STATE  ? "a save state was loaded"
           : what & ICO_AUDIO_BUSY_LOAD   ? "a stage was loaded"
           : what & ICO_AUDIO_BUSY_DEVICE ? "the sound moved to another device"
                                          : "graphics pipelines were made";
}

/* The 10 s line about the period, for a window with late callbacks or a step
   under way: what was measured and why the device is or is not opened again;
   0 with nothing to say, or the same reason as the last one logged. */
static int lead_text(char *out, size_t size)
{
    static const char *const found[] = {
        "too few to act on",
        "the device made up for them, so its period stays",
        "all in one half of the window, a bad stretch, so its period stays",
        NULL, /* what the program did, below */
        "a longer period needs a second such window within two minutes",
        "a longer period is asked for",
        "no longer period is allowed",
        "the longest period does not help",
    };
    const IcoLead *l = &lead.l;
    const char *then = found[l->said];
    char halves[24], busy[96];

    if (pull_render == NULL || (l->windows == lead.said && lead.phase == LEAD_IDLE)) {
        return 0;
    }
    lead.said = l->windows;
    if (l->said_late < ICO_LEAD_DRY && lead.phase == LEAD_IDLE) {
        return 0;
    }
    if (l->said >= ICO_LEAD_FIRST && !lead_can()) {
        then = "this sound system sets its own period, so the device is not opened again";
    } else if (l->said >= ICO_LEAD_FIRST && l->off) {
        then = "a longer period was tried on this device without use, so not again";
    } else if (lead.phase == LEAD_SEEKS) {
        then = "waiting for a quiet moment to open the device again";
    } else if (lead.phase != LEAD_IDLE) {
        then = "the device is being opened again";
    }
    if (then == NULL) {
        /* once for each kind */
        const unsigned kind = l->said_busy & ~lead_busy_told;

        if (kind == 0) {
            return 0;
        }
        lead_busy_told |= kind;
        snprintf(busy, sizeof(busy), "%s in it, so it does not count", lead_busy_word(kind));
        then = busy;
    } else if (then == lead.told) {
        return 0;
    } else {
        lead.told = then;
    }
    snprintf(halves, sizeof(halves), "in %d of 2 halves", l->said_halves);
    snprintf(out, size,
             "audio: the device's period: %.1f ms (%d frames at %d Hz, SDL %s; its own %.1f ms); "
             "in the last 10 s window %llu callbacks came more than a period late (%s) and %lld ms "
             "of sound were lost for good (%d callbacks and %d ms count): %s",
             (double)period_ns / 1e6, device_frames, device_rate, lead_driver(),
             (double)own_ns / 1e6, (unsigned long long)l->said_late, halves,
             (long long)(l->said_lost * 1000 / RATE), ICO_LEAD_DRY,
             ICO_LEAD_LOST_FRAMES * 1000 / RATE, then);
    return 1;
}

/* The end of every 10 s line: how the windows at this period went, and a
   device to be opened again that waits.  `thread`: what lost_text's line
   would say of the audio thread, in a block that has none. */
static void lead_tail(char *out, size_t size, const char *thread)
{
    const IcoLead *l = &lead.l;
    const Uint64 now = SDL_GetTicksNS();
    const unsigned bad = l->found[ICO_LEAD_FIRST] + l->found[ICO_LEAD_UP] +
                         l->found[ICO_LEAD_LONGEST] + l->found[ICO_LEAD_NO_HELP];
    int n;

    n = snprintf(
        out, size,
        "; windows of 10 s at this period: %u bad, %u not counted, %u late in one half only, %u "
        "late with little lost, %u clean; %lld ms lost since it began%s",
        bad, l->found[ICO_LEAD_BUSY], l->found[ICO_LEAD_STRETCH], l->found[ICO_LEAD_KEPT_UP],
        l->found[ICO_LEAD_FEW],
        (long long)(lead.open_ns != 0 ? (P_LOAD(P.lost) - lead.lost_at) * 1000 / RATE : 0), thread);
    if (n > 0 && (size_t)n < size && lead.phase == LEAD_SEEKS) {
        const int up = lead.want > l->size;

        snprintf(out + n, size - (size_t)n,
                 "; %d ms a callback has waited %.1f s for a quiet moment (%d s at most; the last "
                 "sound %.0f ms ago)",
                 lead.want == 0 ? (int)(own_ns / 1000000u) : ico_lead_ms[lead.want],
                 (double)(now - lead.from_ns) / 1e9,
                 (int)((up ? LEAD_SEEK_UP_NS : LEAD_SEEK_DOWN_NS) / 1000000000u),
                 lead_past(now, P_LOAD(P.loud_ns), 0) ? (double)(now - P_LOAD(P.loud_ns)) / 1e6
                                                      : 0.0);
    } else if (n > 0 && (size_t)n < size && l->bad != 0 && l->up == 0) {
        snprintf(out + n, size - (size_t)n, "; the last bad one ended %.0f s ago",
                 (double)(now - l->bad) / 1e9);
    }
}

/* An open left to its thread (lead_abandon) that has not returned; asked
   with no other open under way.  SDL holds the device's lock through an
   open, so one of the same device on this thread would wait for it. */
static int lead_stray(void)
{
    return __atomic_load_n(&open_threads_out, __ATOMIC_ACQUIRE) != open_threads_in;
}

int ico_audio_sdl_reopen(const char *name)
{
    if (lead.phase == LEAD_OPENS && ico_audio_sdl_open_wait_ms(OPEN_CLOSE_WAIT_MS)) {
        lead_adopt();
    }
    if (open_job == NULL && lead_stray()) {
        fprintf(stderr, "audio: an earlier open of the output has not returned; the output stays "
                        "as it is (a device chosen now is used from the next start)\n");
        return -1;
    }
    if (open_job != NULL) {
        fprintf(stderr, "audio: the output device is still opening; try again when it has\n");
        return -1;
    }
    if (!subsystem) {
        return -1;
    }
    lead_reset();
    ico_audio_sdl_busy(ICO_AUDIO_BUSY_DEVICE);
    if (stream != NULL) {
        SDL_DestroyAudioStream(stream);
        stream = NULL;
    }
    logged_unknown = 0; /* a new name: its own line */
    return open_stream(name);
}

void ico_audio_sdl_device_removed(uint32_t which)
{
    if (stream != NULL && chosen != 0 && which == chosen) {
        fprintf(stderr, "audio: the output device was removed; using the default\n");
        ico_audio_sdl_reopen("");
    }
}

void ico_audio_sdl_flush(void)
{
    if (stream == NULL) {
        return;
    }
    /* the queued sound is the game's before the load: dropped by the
       pause and resume the Android lifecycle uses (the resume empties the
       queue and starts the pull path's accounting again while no callback
       runs) */
    if (__atomic_load_n(&pause_holders, __ATOMIC_ACQUIRE) != 0u) {
        /* held paused (the app in the background, a change of graphics):
           it stays so, and the resume that ends the hold empties the queue */
        fprintf(stderr, "audio: the output is held paused: its queue is dropped at the resume\n");
        return;
    }
    pause_raw(1);
    pause_raw(0);
    ico_audio_sdl_busy(ICO_AUDIO_BUSY_STATE);
    fprintf(stderr, "audio: the output's queue dropped after a save state's load\n");
}

void ico_audio_sdl_pause_for(unsigned who, int paused)
{
    const int act = ico_pause_hold_apply(&pause_holders, who, paused);

    if (act == ICO_PAUSE_HOLD_KEPT) {
        fprintf(stderr,
                "audio: the output stays paused: %s gave its hold back, %s still holds it\n",
                ico_pause_hold_name(who),
                ico_pause_hold_name(__atomic_load_n(&pause_holders, __ATOMIC_ACQUIRE)));
        return;
    }
    pause_raw(act == ICO_PAUSE_HOLD_PAUSE);
    if (act != ICO_PAUSE_HOLD_PAUSE) {
        ico_audio_sdl_busy(ICO_AUDIO_BUSY_RESUME);
    }
}

void ico_audio_sdl_pause(int paused)
{
    ico_audio_sdl_pause_for(ICO_AUDIO_PAUSE_APP, paused);
}

static void pause_raw(int paused)
{
    if (stream == NULL) {
        /* the start's open still under way: the adoption pauses it */
        open_paused = open_job != NULL && paused;
        return;
    }
    if (paused) {
        P_STORE(P.paused, 1); /* the watchdog waits */
        if (!SDL_PauseAudioStreamDevice(stream)) {
            fprintf(stderr, "audio: pause: %s\n", SDL_GetError());
        }
        return;
    }
    /* what was queued before the pause would play late: from silence (the
       pull path's lead, at most a period, dropped; the next sound ramps
       in) */
    SDL_ClearAudioStream(stream);
    if (pull_render != NULL) {
        /* the device is paused: no callback runs; a miss right after the
           resume ramps down from silence, not from before the pause */
        pull_level();
        pull_last[0] = pull_last[1] = 0;
        P_STORE(P.ramp_in, 1);
        P_STORE(P.fresh, 1);
        P_STORE(P.asked, 0);
        P_STORE(P.last_ns, SDL_GetTicksNS());
        P_STORE(P.paused, 0);
    } else {
        buffer_silence(cushion_frames());
        push_last[0] = push_last[1] = 0;
    }
    if (!SDL_ResumeAudioStreamDevice(stream)) {
        fprintf(stderr, "audio: resume: %s\n", SDL_GetError());
    }
}

void ico_audio_set_rate_ratio(double ratio)
{
    /* SDL takes 0.01 .. 100; the window's ratios are within 2 % of 1 */
    float r = ratio > 0.5 && ratio < 2.0 ? (float)ratio : 1.0f;

    if (r == rate_ratio) {
        return;
    }
    __atomic_store(&rate_ratio, &r, __ATOMIC_RELAXED); /* pull_cb reads it */
    applied_ratio = r; /* the trim, if any, again at the next ico_audio_sdl_game_step */
    if (stream != NULL && !SDL_SetAudioStreamFrequencyRatio(stream, r)) {
        fprintf(stderr, "audio: rate ratio: %s\n", SDL_GetError());
    }
}

void ico_audio_sdl_film(int on)
{
    P_STORE(pull_film, on != 0);
}

void ico_audio_sdl_game_step(int frames)
{
    int ahead;
    float want;

    if (frames > 0) {
        __atomic_fetch_add(&game_frames, (uint64_t)frames, __ATOMIC_RELEASE);
        lead_step();
    }
    if (stream == NULL || pull_render == NULL) {
        trimming = 0;
        return;
    }
    /* the trim: past TRIM_ON_FRAMES ahead of the game the stream plays
       ICO_AUDIO_TRIM slower (the SPU2 renders that much less a second)
       until under TRIM_OFF_FRAMES */
    ahead = P_LOAD(P.ahead);
    if (!trimming && ahead > TRIM_ON_FRAMES + longer_frames) {
        trimming = 1;
    } else if (trimming && ahead < TRIM_OFF_FRAMES + longer_frames) {
        trimming = 0;
    }
    if (trimming && frames > 0) {
        trim_frames += (uint64_t)frames;
    }
    want = trimming ? (float)(rate_ratio / ICO_AUDIO_TRIM) : rate_ratio;
    if (want != applied_ratio && SDL_SetAudioStreamFrequencyRatio(stream, want)) {
        applied_ratio = want;
    }
}

void ico_audio_sdl_push(const int16_t *frames, int count)
{
    int queued;
    int vsync_bytes = count * BYTES_PER_FRAME;
    int q8 = ico_audio_volume_q8(); /* one read: the Settings menu may change it */

    if (stream == NULL || count <= 0) {
        return;
    }
    const Uint64 now = SDL_GetTicksNS();
    const double gap_ms = last_push_ns ? (double)(now - last_push_ns) / 1e6 : 0.0;
    last_push_ns = now;
    block_frames = count;
    /* a quiet stretch: the cushion one step back toward two vsyncs */
    quiet_frames += count;
    if (quiet_frames >= CUSHION_QUIET_FRAMES) {
        quiet_frames = 0;
        if (cushion_level > 0) {
            cushion_level--;
        }
    }
    queued = SDL_GetAudioStreamQueued(stream);
    {
        /* more than the cushion waiting: played out a little faster,
           never into the cushion itself */
        const float want =
            (float)ico_audio_play_ratio(rate_ratio, queued, cushion_frames() * BYTES_PER_FRAME);

        if (want != applied_ratio && SDL_SetAudioStreamFrequencyRatio(stream, want)) {
            applied_ratio = want;
        }
    }
    if (queued > queue_limit_frames() * BYTES_PER_FRAME) {
        drops++;
        return;
    }
    if (queued >= 0 && queued < vsync_bytes / 4) {
        /* dry: the cushion was too short for this stall; doubled (up to
           CUSHION_MAX_FRAMES) and filled with silence before the block */
        underruns++;
        quiet_frames = 0;
        if (cushion_frames() < CUSHION_MAX_FRAMES) {
            cushion_level++;
        }
        if (cushion_frames() > cushion_peak) {
            cushion_peak = cushion_frames();
        }
        if (underruns <= 8) {
            fprintf(stderr,
                    "audio: low queue %d frames, %.1f ms between pushes; refilled to a %d ms "
                    "cushion\n",
                    queued / BYTES_PER_FRAME, gap_ms, cushion_frames() * 1000 / RATE);
        }
        if (queued / BYTES_PER_FRAME > 0) {
            /* ramped down from what is still queued (2 ms) */
            buffer_ramp_down(stream, push_last, cushion_frames() - queued / BYTES_PER_FRAME);
        } else {
            /* nothing left: the device already played its own silence, so
               plain silence follows it */
            buffer_silence(cushion_frames());
        }
    }
    if (count <= 1024 && q8 != 256) {
        /* the volume (audio_host.h): scaled into a copy, the caller's block
           stays unscaled for the WAV dump */
        ico_audio_scale(scaled, frames, count * CHANNELS, q8);
        frames = scaled;
    }
    push_last[0] = frames[2 * (count - 1)];
    push_last[1] = frames[2 * (count - 1) + 1];
    SDL_PutAudioStreamData(stream, frames, vsync_bytes);
}

int ico_audio_sdl_active(void)
{
    return stream != NULL || lead.phase >= LEAD_OPENS;
}

int ico_audio_sdl_queued_ms(void)
{
    int queued;

    if (stream != NULL && pull_render != NULL) {
        /* the lead the last callback left (no call into SDL's stream lock,
           which a callback holds while it renders) */
        return (int)((long long)P_LOAD(P.queued) * 1000 / RATE);
    }
    queued = stream != NULL ? SDL_GetAudioStreamQueued(stream) : -1;
    return queued < 0 ? -1 : (int)((long long)queued / BYTES_PER_FRAME * 1000 / RATE);
}

int ico_audio_sdl_cushion_ms(void)
{
    /* the pull path keeps no cushion: 0 */
    return stream != NULL && pull_render == NULL ? cushion_frames() * 1000 / RATE : 0;
}

int ico_audio_sdl_pull_idle_ms(int *asked)
{
    const Uint64 last = P_LOAD(P.last_ns);
    const Uint64 now = SDL_GetTicksNS();

    if (asked != NULL) {
        *asked = P_LOAD(P.asked) != 0;
    }
    if (stream == NULL || pull_render == NULL || P_LOAD(P.paused) != 0) {
        return -1;
    }
    return now > last ? (int)((now - last) / 1000000u) : 0;
}

/* What SDL says at the pull path's fall-back (main thread, once a run): the
   last error SDL set on this thread (the device's own thread keeps its
   own) and whether the stream's device is still among the playback
   devices. */
static void fall_back_reason(void)
{
    const char *err = SDL_GetError();
    const SDL_AudioDeviceID dev = stream != NULL ? SDL_GetAudioStreamDevice(stream) : 0;
    const char *name = dev != 0 ? SDL_GetAudioDeviceName(dev) : NULL;
    char held[ICO_AUDIO_DEVICE_NAME_MAX];
    SDL_AudioDeviceID *ids;
    int n = 0;
    int listed = 0;
    int i;

    snprintf(held, sizeof(held), "%s", name != NULL ? name : "");
    ids = SDL_GetAudioPlaybackDevices(&n);
    for (i = 0; ids != NULL && i < n && held[0] != '\0'; i++) {
        const char *s = SDL_GetAudioDeviceName(ids[i]);

        listed |= s != NULL && strcmp(s, held) == 0;
    }
    SDL_free(ids);
    fprintf(stderr,
            "audio: at the fall-back SDL's last error on this thread is \"%s\"; the stream's "
            "device \"%s\" is %s (%d playback devices listed)\n",
            err != NULL && err[0] != '\0' ? err : "(none)", held[0] != '\0' ? held : "(unnamed)",
            held[0] == '\0' ? "unknown" : (listed ? "still listed" : "not listed"), n);
}

int ico_audio_sdl_fall_back(void)
{
    if (!subsystem || pull_render == NULL) {
        return stream != NULL ? 0 : -1;
    }
    if (lead.phase == LEAD_OPENS && !lead_abandon()) {
        lead_adopt();
    }
    lead_reset();
    fall_back_reason();
    if (stream != NULL) {
        SDL_DestroyAudioStream(stream); /* waits for a callback in progress */
        stream = NULL;
    }
    lock_destroy();
    P_STORE(longer_frames, 0);
    pull_render = NULL;
    sync_why = "the device stopped asking";
    cushion_level = 0;
    block_frames = BLOCK_DEFAULT_FRAMES;
    quiet_frames = 0;
    last_push_ns = 0;
    if (lead_stray()) {
        fprintf(stderr, "audio: an earlier open of the output has not returned; no other is tried "
                        "and there is no sound\n");
        return -1;
    }
    return open_stream(stream_name);
}

int ico_audio_sdl_summary_text(char *out, size_t size)
{
    IcoAudioTicks t;
    uint64_t callbacks, frames, silence, held, misses, late, wait;
    int ahead;

    if (stream == NULL || pull_render == NULL || out == NULL || size == 0) {
        return 0;
    }
    callbacks = P_LOAD(P.callbacks);
    frames = P_LOAD(P.frames);
    silence = P_LOAD(P.silence);
    held = P_LOAD(P.held);
    misses = P_LOAD(P.misses);
    late = P_LOAD(P.late);
    wait = __atomic_exchange_n(&P.wait_max_ns, 0, __ATOMIC_ACQ_REL);
    ahead = __atomic_exchange_n(&P.ahead_max, 0, __ATOMIC_ACQ_REL);
    const uint64_t renderNs = P_LOAD(P.render_ns), renders = P_LOAD(P.renders);
    const uint64_t renderMax = __atomic_exchange_n(&P.render_max_ns, 0, __ATOMIC_ACQ_REL);
    ico_audio_tick_take(&t);
    const int head = snprintf(
        out, size,
        "audio: %llu callbacks, %llu frames; waited %.2f ms at most for the driver (%llu "
        "gave up), %llu callbacks late, %llu ms of silence (%llu ms held back behind the "
        "game); ahead of the game by %d ms at most, slowed for %.1f s; the driver ticked "
        "%llu times, longest gap %llu ms (%llu over %llu ms)",
        (unsigned long long)(callbacks - P_at.callbacks),
        (unsigned long long)(frames - P_at.frames), wait / 1e6,
        (unsigned long long)(misses - P_at.misses), (unsigned long long)(late - P_at.late),
        (unsigned long long)((silence - P_at.silence) * 1000u / RATE),
        (unsigned long long)((held - P_at.held) * 1000u / RATE), ahead * 1000 / RATE,
        (double)(trim_frames - P_at.trim) / RATE, (unsigned long long)(t.ticks - P_at.ticks),
        (unsigned long long)(t.gap_max_ns / 1000000u),
        (unsigned long long)(t.long_gaps - P_at.long_gaps),
        (unsigned long long)(ICO_AUDIO_TICK_LONG_NS / 1000000u));
    if (head > 0 && (size_t)head < size) {
        /* the sound chip's emulation per callback against the device's
           period (issue 179: whether audio keeps up on a slow core) */
        const uint64_t rd = renders - P_at.renders;
        snprintf(out + head, size - (size_t)head,
                 "; the sound chip's emulation %.2f ms a callback on average (longest %.2f ms; "
                 "%llu renders) against the device's period of %.2f ms",
                 rd ? (double)(renderNs - P_at.render_ns) / (double)rd / 1e6 : 0.0,
                 (double)renderMax / 1e6, (unsigned long long)rd, (double)period_ns / 1e6);
    }
    P_at.render_ns = renderNs;
    P_at.renders = renders;
    P_at.callbacks = callbacks;
    P_at.frames = frames;
    P_at.silence = silence;
    P_at.held = held;
    P_at.trim = trim_frames;
    P_at.misses = misses;
    P_at.late = late;
    P_at.ticks = t.ticks;
    P_at.long_gaps = t.long_gaps;
    return 1;
}

unsigned long long ico_audio_sdl_held_ms(void)
{
    return pull_render != NULL ? (unsigned long long)(P_LOAD(P.held) * 1000u / RATE) : 0u;
}

/* The audio thread's nice value and the ms it has stood ready with no
   processor free, in all (/proc/self/task/N/schedstat); 0 where the system
   does not say.  Main thread. */
static int audio_thread_wait(int tid, int *nice_now, double *ms)
{
#if defined(__linux__)
    char path[64];
    unsigned long long ran, waited;
    FILE *f;
    int got = 0;

    snprintf(path, sizeof(path), "/proc/self/task/%d/schedstat", tid);
    f = tid > 0 ? fopen(path, "r") : NULL;
    if (f != NULL) {
        got = fscanf(f, "%llu %llu", &ran, &waited) == 2;
        fclose(f);
    }
    if (got) {
        *ms = (double)waited / 1e6;
        *nice_now = getpriority(PRIO_PROCESS, (id_t)tid);
    }
    return got;
#else
    (void)tid;
    (void)nice_now;
    (void)ms;
    return 0;
#endif
}

/* The 10 s line of the device's lost time and which part was late; 0 for a
   block that lost none and in which no stream made any up.  A thread that waited long
   for a processor was kept from it by the machine's other threads; one that
   did not, with a callback far longer than its processor time or with late
   calls that followed no long one, by something outside the program (the
   sound system, a virtual machine's host). */
static int lost_text(char *out, size_t size, uint64_t lock_wait_ns, char *thread, size_t room)
{
    const int64_t lost = P_LOAD(P.lost);
    const uint64_t late = P_LOAD(P.late), ran = P_LOAD(P.late_ran);
    const uint64_t gap = __atomic_exchange_n(&P.gap_max_ns, 0, __ATOMIC_ACQ_REL);
    const uint64_t run = __atomic_exchange_n(&P.run_max_ns, 0, __ATOMIC_ACQ_REL);
    const uint64_t cpu = P_LOAD(P.run_max_cpu);
    const char *who = __atomic_exchange_n(&P.wait_who, NULL, __ATOMIC_ACQ_REL);
    const int tid = P_LOAD(P.tid);
    const long long lost_ms = (long long)((lost - P_at.lost) * 1000 / RATE);
    IcoFollowNote f;
    double wait_ms = 0.0;
    int nice_now = 0, known, acted, n;
    char place[192] = "no stream playing";

    thread[0] = '\0';
    known = audio_thread_wait(tid, &nice_now, &wait_ms);
    if (known) {
        /* a new thread (a device opened again) counts from 0 */
        snprintf(thread, room, "; its thread (nice %d) stood ready %.0f ms with no processor free",
                 nice_now, wait_ms - (tid == P_at.tid ? P_at.cpu_wait_ms : 0.0));
    }
    ico_follow_note(&f);
    if (f.playing || f.cuts != P_at.follow.cuts || f.faster_ms != P_at.follow.faster_ms) {
        snprintf(place, sizeof(place),
                 "the streamed sound %d ms behind the game, moved on by %llu ms in %llu cuts and "
                 "by %llu ms playing 0.25 %% faster for %.1f s",
                 f.behind_ms, f.cut_ms - P_at.follow.cut_ms, f.cuts - P_at.follow.cuts,
                 f.made_ms - P_at.follow.made_ms,
                 (double)(f.faster_ms - P_at.follow.faster_ms) / 1000.0);
    }
    acted = f.cuts != P_at.follow.cuts || f.faster_ms != P_at.follow.faster_ms;
    n = snprintf(out, size,
                 "audio: the device went without sound for %lld ms in this block (%llu callbacks "
                 "late, the longest %.1f ms after the one before): %llu began late, %llu followed "
                 "a callback that ran past a period; the longest callback %.2f ms",
                 lost_ms, (unsigned long long)(late - P_at.lost_late), (double)gap / 1e6,
                 (unsigned long long)(late - P_at.lost_late - (ran - P_at.late_ran)),
                 (unsigned long long)(ran - P_at.late_ran), (double)run / 1e6);
    if (n > 0 && (size_t)n < size && cpu != 0) {
        n += snprintf(out + n, size - (size_t)n, " (%.2f ms of processor time)", (double)cpu / 1e6);
    }
    if (n > 0 && (size_t)n < size) {
        snprintf(out + n, size - (size_t)n, ", its longest wait for the lock %.2f ms (%s%s)%s; %s",
                 (double)lock_wait_ns / 1e6, lock_wait_ns != 0 ? "held by " : "not held",
                 lock_wait_ns == 0 ? "" : (who != NULL ? who : "a function done since"), thread,
                 place);
    }
    P_at.lost = lost;
    P_at.lost_late = late;
    P_at.late_ran = ran;
    P_at.follow = f;
    P_at.cpu_wait_ms = wait_ms;
    P_at.tid = tid;
    return lost_ms > 0 || acted;
}

void ico_audio_sdl_log_summary(void)
{
    char line[1024], lost[768], thread[96], tail[512], streams[192];
    const uint64_t wait = P_LOAD(P.wait_max_ns); /* the summary zeroes it */

    if (ico_audio_sdl_summary_text(line, sizeof(line))) {
        const int any = lost_text(lost, sizeof(lost), wait, thread, sizeof(thread));

        lead_tail(tail, sizeof(tail), any ? "" : thread);
        ico_audio_stream_block_text(streams, sizeof(streams));
        fprintf(stderr, "%s%s%s\n", line, tail, streams);
        if (any) {
            fprintf(stderr, "%s\n", lost);
        }
    }
    if (lead_text(line, sizeof(line))) {
        fprintf(stderr, "%s\n", line);
    }
}

void ico_audio_sdl_close(void)
{
    lead.phase = LEAD_IDLE;
    if (open_job != NULL && open_abandon()) {
        /* its thread may still be inside SDL's device open: SDL's audio
           stays up under it; the lock goes (no callback was ever set) */
        lock_destroy();
        open_pull = NULL;
        audio_up = 0;
        return;
    }
    if (stream == NULL && !subsystem) {
        if (audio_up) {
            /* opened at the exit and closed unused (open_abandon) */
            lock_destroy();
            open_pull = NULL;
            audio_up = 0;
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
        }
        return;
    }
    if (stream != NULL) {
        SDL_DestroyAudioStream(stream); /* waits for a callback in progress */
    }
    stream = NULL;
    lock_destroy();
    chosen = 0;
    subsystem = 0;
    audio_up = 0;
    open_pull = NULL;
    if (!open_left && __atomic_load_n(&open_threads_out, __ATOMIC_ACQUIRE) != open_threads_in) {
        /* a lead step's open that never returned (lead_abandon) */
        fprintf(stderr, "audio: an open of the output is left running (SDL's audio stays up)\n");
        open_left = 1;
    }
    if (!open_left) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
    if (pull_render != NULL) {
        fprintf(stderr,
                "audio: SDL output closed (on the device's clock: %llu callbacks, %llu frames, "
                "%llu callbacks late; the lock waited %.2f ms at most and gave up %llu times, "
                "%llu ms of silence, %llu ms of it held back behind the game; slowed for %.1f "
                "s)\n",
                (unsigned long long)P_LOAD(P.callbacks), (unsigned long long)P_LOAD(P.frames),
                (unsigned long long)P_LOAD(P.late), P_LOAD(P.wait_run_ns) / 1e6,
                (unsigned long long)P_LOAD(P.misses),
                (unsigned long long)(P_LOAD(P.silence) * 1000u / RATE),
                (unsigned long long)(P_LOAD(P.held) * 1000u / RATE), (double)trim_frames / RATE);
        pull_render = NULL;
        return;
    }
    fprintf(stderr,
            "audio: SDL output closed (cushion %d ms, largest %d ms; %lu refills after a dry "
            "queue, %lu blocks dropped)\n",
            cushion_frames() * 1000 / RATE, cushion_peak * 1000 / RATE, underruns, drops);
}
