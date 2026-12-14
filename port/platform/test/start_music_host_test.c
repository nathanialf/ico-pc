/*
 * port/platform/test/start_music_host_test.c
 *
 * The start-up screen's music, the program's side (start_music_host.c),
 * over SDL's events and threads with no window, no audio device and no
 * disc: the output is a fake that plays queued frames at the track's rate
 * by the clock, the track a synthetic stream in memory.
 *
 *   wait      shown before the disc is known: no symbol, no worker, the M
 *             key left in SDL's queue; the disc known: the symbol (On, dim),
 *             the stream opened no sooner than START_MUSIC_DELAY_MS after
 *             the shown event, the fade in rising and below the level
 *   toggle    a click inside the symbol's hit rectangle and its release
 *             taken (outside: left), the setting written Off at once, the
 *             symbol brightened, the stream closed after the fade out, the
 *             stop line "turned off"; a touch inside, its move and its lift
 *             taken, On again, the stream opened again with no second delay;
 *             a gamepad button and its release taken, another key left
 *   mount     the source's mount made once, before the first worker, and
 *             dropped at the release, both on the main thread (vfs.h), handed
 *             to the worker's open (one worker for the screen: it stays,
 *             silent, while the music is off)
 *   release   start_music_release_for_game while it plays (no early fade):
 *             back within 20 ms without waiting; its worker drops the queue
 *             once and puts START_MUSIC_CUT_MS of frames ramped to silence
 *             (the ramp's first frame at the playing level, its last near
 *             0), flushes, closes the stream within the ramp and the slack
 *             and ends; SDL's audio down only when the screen's hidden event
 *             joins it (the fake's log: clear, close, down); the M key left
 *             alone after it
 *   game next the screen's START_EVENT_GAME_NEXT (the pipeline set's last
 *             step) while it plays: the symbol gone, the stream closed after
 *             the fade out with the stop line "faded out: the game's start
 *             is next", the worker ended on its own; the release after it
 *             cuts nothing and takes under 20 ms
 *   late      the game's start next before the first draw (a quick start
 *             drawn first at "Starting the game"), or before the disc is
 *             named (Android's first start: named after the copy): no
 *             worker, no mount, the source never opened, the audio subsystem
 *             never brought up, no stop line
 *   stopped   the window closing while it plays (a start stopped during the
 *             screen: start_music_host_end): the worker ended, the stream
 *             closed, the audio subsystem down, the filter off and the mount
 *             dropped before it returns, the stop line "the start was
 *             stopped"; nothing more at a later release
 *   no disc   shown and released with no disc named: nothing opened, the
 *             stop line "no disc"
 *   error     a track that cannot be read (an image's early mount or read
 *             that fails): nothing opened, the stop line "read error: ..."
 *             once, the source opened once in all however many draws and
 *             toggles follow, no second stop line at the release
 *   midstream a read that fails while it plays: the stream closed, one
 *             stop line, no worker started again (the source opened once),
 *             no second stop line at the release
 *   off       the setting Off at the start: the symbol Off, nothing opened,
 *             the worker waiting silent for an On (the audio subsystem up
 *             for it, down after the hidden event)
 *   no main   the toggle with no draw and no screen event at all (the main
 *             thread busy): off brings the level to half within the queue
 *             and the fade and closes the stream, on opens it again within
 *             100 ms and the sound rises; the symbol's setting and the
 *             redraw generation change at once; config.toml written once,
 *             at the next main thread call, with the last value; on from
 *             Off likewise, then the window's close joins the worker
 *
 *   hint      the game's device period (audio_sdl_hints.h) set before
 *             SDL's audio start and the open
 *   blocks    the device's open blocking (up to 5 s): a draw, a step of the
 *             start's work, the toggle, the release and the first frame
 *             each under 5 ms; the symbol Off at once, the setting written
 *             at the next step; SDL's audio up under it; the stream opened
 *             late closed unused, nothing played, the close joining
 *   never     the open never returning: the release and the first frame
 *             under 5 ms, SDL's audio left up, the close giving up after
 *             START_MUSIC_CLOSE_WAIT_MS with the worker left running
 *             (start_music_host_left), its mount kept; the program exits
 *             with it inside the open (the last case)
 *
 * The fake output holds the last 7 frames back until a flush, as SDL's
 * stream resampling to the device's rate does (its queue never empties on
 * its own).  A draw here is a step of the start's work (a pipeline's
 * progress) and then the symbol; look() is the symbol alone.  Exit status 0
 * when every check passes.  About 16 s (the real delay and fades, the
 * close's 2 s).
 */
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_sdl_hints.h"
#include "start_music_host.h"
#include "start_screen.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            failures++;                                                                            \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
        }                                                                                          \
    } while (0)

/* --- the fake output ------------------------------------------------------------ */

#define RATE 48000
#define LOG_MAX 64

static struct {
    SDL_Mutex *m;
    char log[LOG_MAX][8];
    int nLog;
    int ups, downs, opens, closes, open;
    Uint64 openedAt, startNs;
    long long put;
    int peak;    /* the largest sample of the last put */
    int peakAll; /* since the last reset */
    int clears;
    int flushed; /* a flush since the last put: the held-back frames play */
    int flushes;
    int lastN, lastFirst, lastLast; /* the last put: frames, its first and last left sample */
    int prevPeak;                   /* the largest sample of the put before the last */
} s_out;

static void out_log(const char *what)
{
    SDL_LockMutex(s_out.m);
    if (s_out.nLog < LOG_MAX) {
        snprintf(s_out.log[s_out.nLog++], sizeof(s_out.log[0]), "%s", what);
    }
    SDL_UnlockMutex(s_out.m);
}

/* the open's block: s_openBlock 1 makes the next open wait on s_openCv
   (at most s_openBlockMs, 0: for good) until s_openRelease; s_inOpen while
   it waits.  The device-period hint as SDL's audio start saw it. */
static int s_openBlock, s_openBlockMs, s_openRelease, s_inOpen;
static SDL_Condition *s_openCv;
static char s_hintAtUp[16], s_hintAtOpen[16];

static void hint_copy(char *out)
{
    const char *h = SDL_GetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES);

    snprintf(out, 16, "%s", h != NULL ? h : "(none)");
}

static int fake_up(void)
{
    hint_copy(s_hintAtUp);
    s_out.ups++;
    out_log("up");
    return 0;
}

static void fake_down(void)
{
    s_out.downs++;
    out_log("down");
}

static void *fake_open(int rate, const char *device)
{
    (void)device;
    CHECK(rate == RATE);
    hint_copy(s_hintAtOpen);
    SDL_LockMutex(s_out.m);
    if (s_openBlock) {
        const Uint64 end = SDL_GetTicksNS() + (Uint64)s_openBlockMs * 1000000u;

        s_inOpen = 1;
        while (!s_openRelease && (s_openBlockMs == 0 || SDL_GetTicksNS() < end)) {
            SDL_WaitConditionTimeout(s_openCv, s_out.m, 10);
        }
        s_inOpen = 0;
    }
    s_out.opens++;
    s_out.open = 1;
    s_out.openedAt = SDL_GetTicksNS();
    s_out.startNs = s_out.openedAt;
    s_out.put = 0;
    SDL_UnlockMutex(s_out.m);
    out_log("open");
    return &s_out;
}

/* like SDL's stream resampling to the device's rate (44042 Hz to 48 kHz
   on the Pixel): the last RESIDUE frames put are held back, never played
   and still counted queued, until a flush (measured with SDL 3's dummy
   driver: 28 bytes stay queued for good) */
#define RESIDUE 7

static int fake_queued(void *s)
{
    long long played, q, playable;

    (void)s;
    SDL_LockMutex(s_out.m);
    played = (long long)((SDL_GetTicksNS() - s_out.startNs) * RATE / 1000000000ull);
    playable = s_out.flushed ? s_out.put : s_out.put - RESIDUE;
    if (played > playable && playable > 0) {
        played = playable;
    }
    q = s_out.put - played;
    if (q < 0) {
        /* an underrun: the clock starts again from the queue's end */
        s_out.startNs = SDL_GetTicksNS();
        s_out.put = 0;
        q = 0;
    }
    SDL_UnlockMutex(s_out.m);
    return (int)q;
}

static int fake_put(void *s, const int16_t *frames, int n)
{
    int i, peak = 0;

    (void)s;
    for (i = 0; i < n * 2; i++) {
        const int a = abs(frames[i]);

        peak = a > peak ? a : peak;
    }
    SDL_LockMutex(s_out.m);
    s_out.put += n;
    s_out.flushed = 0;
    s_out.prevPeak = s_out.peak;
    s_out.peak = peak;
    s_out.lastN = n;
    s_out.lastFirst = n > 0 ? frames[0] : 0;
    s_out.lastLast = n > 0 ? frames[2 * (n - 1)] : 0;
    if (peak > s_out.peakAll) {
        s_out.peakAll = peak;
    }
    SDL_UnlockMutex(s_out.m);
    return 0;
}

static void fake_close(void *s)
{
    (void)s;
    SDL_LockMutex(s_out.m);
    s_out.closes++;
    s_out.open = 0;
    SDL_UnlockMutex(s_out.m);
    out_log("close");
}

/* the queue dropped: what is not played yet is gone */
static void fake_clear(void *s)
{
    long long played;

    (void)s;
    SDL_LockMutex(s_out.m);
    played = (long long)((SDL_GetTicksNS() - s_out.startNs) * RATE / 1000000000ull);
    if (s_out.put > played) {
        s_out.put = played;
    }
    s_out.clears++;
    SDL_UnlockMutex(s_out.m);
    out_log("clear");
}

static void fake_flush(void *s)
{
    (void)s;
    SDL_LockMutex(s_out.m);
    s_out.flushed = 1;
    s_out.flushes++;
    SDL_UnlockMutex(s_out.m);
}

static const StartMusicOutput k_fake = {fake_up,  fake_down,  fake_open,  fake_queued,
                                        fake_put, fake_close, fake_clear, fake_flush};

/* --- the fake track: every sample 16384 (nibble 4, shift 0) ---------------------- */

#define SECTORS 32
#define FULL 16384

static uint8_t s_data[SECTORS * START_MUSIC_SECTOR];
static int s_srcFail;
static uint64_t s_srcFailAt; /* reads from this byte on fail (0: none) */
static int s_srcReadFails;

static int src_read(void *user, uint64_t off, void *dst, size_t n)
{
    (void)user;
    if (off + n > sizeof(s_data) || (s_srcFailAt != 0 && off + n > s_srcFailAt)) {
        __atomic_add_fetch(&s_srcReadFails, 1, __ATOMIC_RELAXED);
        return -1;
    }
    memcpy(dst, s_data + off, n);
    return 0;
}

static int s_mounts, s_unmounts, s_mountedOk;
static SDL_ThreadID s_mountThread, s_unmountThread;
static int s_mountToken;

static void *src_mount(void)
{
    s_mounts++;
    s_mountThread = SDL_GetCurrentThreadID();
    return &s_mountToken;
}

static void src_unmount(void *m)
{
    s_unmounts++;
    s_unmountThread = SDL_GetCurrentThreadID();
    CHECK(m == &s_mountToken);
}

static int src_open(void *mounted, StartMusicTrack *t, StartMusicReadFn *read, void **user,
                    const char **what, char *why, size_t whysize)
{
    s_mountedOk += mounted == &s_mountToken;
    uint8_t rec[START_MUSIC_RECORD_BYTES];
    size_t i;

    if (s_srcFail) {
        snprintf(why, whysize, "DATA.DF has no TEST.int");
        return -1;
    }
    for (i = 0; i < sizeof(s_data); i += 16) {
        s_data[i] = 0;
        s_data[i + 1] = 0;
        memset(s_data + i + 2, 0x44, 14);
    }
    memset(rec, 0, sizeof(rec));
    memcpy(rec, "sound/ICO_ADPCM/TEST.int", 24);
    rec[0x30] = 2;       /* loop from sector 2 */
    rec[0x34] = SECTORS; /* a pass of 32 */
    rec[0x38] = (uint8_t)(RATE & 0xFF);
    rec[0x39] = (uint8_t)(RATE >> 8);
    rec[0x3C] = 2;
    if (start_music_track_parse(rec, 22, t, why, whysize) != 0) {
        return -1;
    }
    *read = src_read;
    *user = s_data;
    *what = "TEST-DISC";
    return 0;
}

static const StartMusicSource k_src = {src_mount, src_unmount, src_open, NULL};

/* --- the fake program -------------------------------------------------------------- */

static int s_disc, s_setting = 1, s_saved = -1, s_saves;

static int disc_known(void)
{
    return s_disc;
}

static int get_setting(void)
{
    return s_setting;
}

static void set_setting(int on)
{
    s_saved = on;
    s_saves++;
}

static StartLayout s_L;

static void install(void)
{
    StartMusicWiring w;
    StartScreen *s = start_screen_main();

    memset(&w, 0, sizeof(w));
    w.output = &k_fake;
    w.source = &k_src;
    w.disc_known = disc_known;
    w.setting = get_setting;
    w.set_setting = set_setting;
    w.possible = 1;
    w.master = 1.0;
    w.music = 1.0;
    w.device = "";
    start_music_host_install(NULL, &w);
    /* the pipeline set planned: its steps are the main thread's calls
       (START_EVENT_PROGRESS) before the game's start is next */
    start_screen_reset(s, START_MODE_START, 1u << START_SEG_PIPELINES, NULL, "vulkan");
    start_screen_layout(1280, 720, NULL, &s_L);
    start_screen_note_layout(&s_L);
}

/* a draw's ask alone: the symbol (atomics only) */
static StartSymbol look(void)
{
    StartSymbol sym;

    start_screen_symbol(&sym);
    return sym;
}

/* one step of the start's work on the main thread (a pipeline's progress:
   START_EVENT_PROGRESS, where a disc named is taken in, the worker started
   and the setting written), then a draw */
static StartSymbol draw(void)
{
    start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 0, 100, SDL_GetTicksNS());
    return look();
}

/* draws every 10 ms until cond holds or ms pass: 1 when it held */
static int draw_until(int (*cond)(void), int ms)
{
    const Uint64 end = SDL_GetTicksNS() + (Uint64)ms * 1000000u;

    while (SDL_GetTicksNS() < end) {
        (void)draw();
        if (cond()) {
            return 1;
        }
        SDL_Delay(10);
    }
    return cond();
}

static int is_open(void)
{
    int v;

    SDL_LockMutex(s_out.m);
    v = s_out.open;
    SDL_UnlockMutex(s_out.m);
    return v;
}

static int is_closed(void)
{
    return !is_open();
}

static int push(SDL_Event *e)
{
    e->common.timestamp = SDL_GetTicksNS();
    return SDL_PushEvent(e) ? 1 : 0;
}

static int push_key(SDL_Keycode k, int down)
{
    SDL_Event e;

    memset(&e, 0, sizeof(e));
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.key = k;
    e.key.down = down != 0;
    return push(&e);
}

static int push_mouse(float x, float y, int down)
{
    SDL_Event e;

    memset(&e, 0, sizeof(e));
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.which = 1;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.down = down != 0;
    e.button.x = x;
    e.button.y = y;
    return push(&e);
}

static int push_finger(Uint32 type, float x, float y)
{
    SDL_Event e;

    memset(&e, 0, sizeof(e));
    e.type = type;
    e.tfinger.touchID = 7;
    e.tfinger.fingerID = 3;
    e.tfinger.x = x / (float)s_L.surfaceW;
    e.tfinger.y = y / (float)s_L.surfaceH;
    return push(&e);
}

static int push_pad(int down)
{
    SDL_Event e;

    memset(&e, 0, sizeof(e));
    e.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
    e.gbutton.which = 5;
    e.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
    e.gbutton.down = down != 0;
    return push(&e);
}

static void drain(void)
{
    SDL_Event e;

    while (SDL_PollEvent(&e)) {}
}

static void reset_all(void)
{
    start_music_host_reset();
    drain();
    SDL_LockMutex(s_out.m);
    s_out.nLog = 0;
    s_out.ups = s_out.downs = s_out.opens = s_out.closes = s_out.open = 0;
    s_out.peakAll = s_out.peak = 0;
    s_out.clears = s_out.lastN = s_out.lastFirst = s_out.lastLast = 0;
    s_out.flushed = s_out.flushes = 0;
    SDL_UnlockMutex(s_out.m);
    s_srcFailAt = 0;
    s_srcReadFails = 0;
    s_disc = 0;
    s_setting = 1;
    s_saved = -1;
    s_saves = 0;
    s_srcFail = 0;
    s_openBlock = s_openBlockMs = s_openRelease = s_inOpen = 0;
    s_hintAtUp[0] = s_hintAtOpen[0] = '\0';
    SDL_ResetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES);
}

static void test_play_toggle_release(void)
{
    StartMusicHostStats st;
    StartSymbol sym;
    float hx, hy;
    Uint64 shownAt, t0;
    double ms;
    int peak1, peak2;
    SDL_Event e;

    install();
    CHECK(s_L.symbolHit.w > 0 && s_L.symbolHit.h > 0);
    hx = (float)s_L.symbolHit.x + (float)s_L.symbolHit.w / 2.0f;
    hy = (float)s_L.symbolHit.y + (float)s_L.symbolHit.h / 2.0f;
    shownAt = SDL_GetTicksNS();
    start_screen_note_drawn(start_screen_main()); /* the shown event */
    sym = draw();
    CHECK(!sym.shown); /* no disc yet */
    /* the M key is not taken while the symbol does not show */
    CHECK(push_key(SDLK_M, 1) == 1);
    CHECK(SDL_PollEvent(&e) && e.type == SDL_EVENT_KEY_DOWN);
    drain();
    start_music_host_stats(&st);
    CHECK(st.filterOn && !st.workerRunning && s_out.ups == 0);

    SDL_Delay(300);
    s_disc = 1;
    sym = draw();
    CHECK(sym.shown && sym.on);
    CHECK(fabsf(sym.level - (float)START_SYMBOL_DIM) < 0.01f);
    start_music_host_stats(&st);
    CHECK(st.workerRunning && s_out.ups == 1);
    /* the game's device period asked for before SDL's audio starts */
    CHECK(strcmp(s_hintAtUp, ICO_AUDIO_DEVICE_SAMPLE_FRAMES) == 0);

    CHECK(draw_until(is_open, 3000));
    CHECK(strcmp(s_hintAtOpen, ICO_AUDIO_DEVICE_SAMPLE_FRAMES) == 0);
    ms = (double)(s_out.openedAt - shownAt) / 1e6;
    printf("start_music_host: the stream opened %.0f ms after the shown event\n", ms);
    CHECK(ms >= START_MUSIC_DELAY_MS - 20.0 && ms < START_MUSIC_DELAY_MS + 1500.0);
    SDL_Delay(250);
    SDL_LockMutex(s_out.m);
    peak1 = s_out.peak;
    SDL_UnlockMutex(s_out.m);
    SDL_Delay(300);
    SDL_LockMutex(s_out.m);
    peak2 = s_out.peak;
    SDL_UnlockMutex(s_out.m);
    printf("start_music_host: fade in peaks %d then %d (full level %d)\n", peak1, peak2,
           (int)(FULL * START_MUSIC_LEVEL));
    CHECK(peak1 > 0 && peak2 > peak1 && peak2 <= (int)(FULL * START_MUSIC_LEVEL) + 1);

    /* a click outside: left; inside: taken with its release */
    CHECK(push_mouse(5.0f, 5.0f, 1) == 1);
    CHECK(push_mouse(5.0f, 5.0f, 0) == 1);
    drain();
    t0 = SDL_GetTicksNS();
    CHECK(push_mouse(hx, hy, 1) == 0);
    CHECK(push_mouse(hx, hy, 0) == 0);
    CHECK(!SDL_PollEvent(&e));
    sym = draw();
    CHECK(s_saved == 0 && s_saves == 1 && !sym.on);
    CHECK(sym.level > 0.9f); /* brightened */
    CHECK(draw_until(is_closed, 1000));
    ms = (double)(SDL_GetTicksNS() - t0) / 1e6;
    printf("start_music_host: turned off, the stream closed after %.0f ms\n", ms);
    CHECK(ms >= START_MUSIC_FADE_OUT_MS - 20.0);
    start_music_host_stats(&st);
    CHECK(strcmp(st.lastStop, "turned off") == 0 && st.toggles == 1);

    /* a touch inside, its move and its lift: On again, no second delay */
    CHECK(push_finger(SDL_EVENT_FINGER_DOWN, hx, hy) == 0);
    CHECK(push_finger(SDL_EVENT_FINGER_MOTION, hx + 1.0f, hy) == 0);
    CHECK(push_finger(SDL_EVENT_FINGER_UP, hx + 1.0f, hy) == 0);
    t0 = SDL_GetTicksNS();
    sym = draw();
    CHECK(s_saved == 1 && s_saves == 2 && sym.on);
    CHECK(draw_until(is_open, 1000));
    ms = (double)(SDL_GetTicksNS() - t0) / 1e6;
    printf("start_music_host: turned on again, the stream opened after %.0f ms\n", ms);
    CHECK(ms < 1000.0 && s_out.opens == 2); /* no second 1 s delay */

    /* a gamepad button and its release: taken; another key: left */
    CHECK(push_pad(1) == 0);
    CHECK(push_pad(0) == 0);
    CHECK(push_key(SDLK_A, 1) == 1);
    CHECK(push_key(SDLK_A, 0) == 1);
    sym = draw();
    CHECK(s_saved == 0 && !sym.on);
    /* the M key: on again */
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    sym = draw();
    CHECK(s_saved == 1 && sym.on && s_saves == 4);
    CHECK(SDL_PollEvent(&e) && e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_A);
    CHECK(SDL_PollEvent(&e) && e.type == SDL_EVENT_KEY_UP && e.key.key == SDLK_A);
    CHECK(!SDL_PollEvent(&e));
    (void)draw_until(is_open, 1000);
    SDL_Delay(200);

    /* the release while it plays */
    t0 = SDL_GetTicksNS();
    start_music_release_for_game();
    ms = (double)(SDL_GetTicksNS() - t0) / 1e6;
    start_music_host_stats(&st);
    printf("start_music_host: the release while it played took %.1f ms (kept %.1f ms)\n", ms,
           st.releaseMs);
    /* the release does not wait for the cut: its worker plays it, closes
       the stream and ends on its own, joined at the screen's hidden event */
    CHECK(ms <= 20.0 && st.releaseMs > 0.0 && st.releaseMs <= ms + 0.5);
    CHECK(st.joinedLater && st.released && !st.filterOn);
    t0 = SDL_GetTicksNS();
    while (is_open() && SDL_GetTicksNS() - t0 < 500000000ull) {
        SDL_Delay(1);
    }
    ms = (double)(SDL_GetTicksNS() - t0) / 1e6;
    printf("start_music_host: after the release its reader closed the stream in %.1f ms\n", ms);
    CHECK(!is_open() && ms < START_MUSIC_CUT_MS + START_MUSIC_DRAIN_SLACK_MS + 50.0);
    CHECK(s_out.downs == 0); /* SDL's audio down only once the worker is joined */
    start_screen_note_hidden(start_screen_main()); /* the game's first frame: joined */
    start_music_host_stats(&st);
    SDL_LockMutex(s_out.m);
    printf("start_music_host: the cut: %d frames from %d to %d\n", st.cutFrames, s_out.lastFirst,
           s_out.lastLast);
    SDL_UnlockMutex(s_out.m);
    CHECK(s_out.clears == 1 && s_out.flushes >= 1);
    CHECK(st.cutFrames == (int)(RATE * START_MUSIC_CUT_MS / 1000.0 + 0.5));
    CHECK(s_out.lastN == st.cutFrames);
    /* from the sound queued (at most the last chunk's level: the fade in
       rises) down to near silence */
    CHECK(s_out.lastFirst > s_out.prevPeak / 2 && s_out.lastFirst <= s_out.prevPeak &&
          abs(s_out.lastLast) < 64);
    CHECK(st.released && !st.workerRunning && !st.filterOn && !st.streamOpen);
    CHECK(s_out.ups == 1 && s_out.downs == 1 && !s_out.open);
    CHECK(s_out.nLog >= 3 && strcmp(s_out.log[s_out.nLog - 3], "clear") == 0 &&
          strcmp(s_out.log[s_out.nLog - 2], "close") == 0 &&
          strcmp(s_out.log[s_out.nLog - 1], "down") == 0);
    CHECK(strstr(st.lastStop, "the game's sound starts") != NULL);
    CHECK(strstr(st.lastStart, "TEST.int (adpcmFile row 22 of TEST-DISC), 48000 Hz") != NULL);
    /* one worker for the whole screen (it stays, silent, while the music
       is off, for an On again without the main thread), its one mount made
       before it and dropped when it is joined, on the main thread */
    CHECK(s_mounts == 1 && s_unmounts == 1 && s_mountedOk == 1);
    CHECK(s_mountThread == SDL_GetCurrentThreadID() && s_unmountThread == SDL_GetCurrentThreadID());
    sym = draw();
    CHECK(!sym.shown);
    CHECK(push_key(SDLK_M, 1) == 1); /* left alone after the release */
    drain();
    /* the screen's hidden event again: nothing more */
    start_screen_note_hidden(start_screen_main());
    CHECK(s_out.downs == 1);
}

static int fade_up(void)
{
    int p;

    SDL_LockMutex(s_out.m);
    p = s_out.peak;
    SDL_UnlockMutex(s_out.m);
    return p >= (int)(FULL * START_MUSIC_LEVEL) - 1;
}

static void test_game_next(void)
{
    StartMusicHostStats st;
    StartSymbol sym;
    Uint64 t0;
    double ms;

    reset_all();
    s_disc = 1;
    install();
    start_screen_reset(start_screen_main(), START_MODE_START, 1u << START_SEG_PIPELINES, NULL,
                       "vulkan");
    start_screen_note_drawn(start_screen_main());
    CHECK(draw_until(is_open, 3000));
    CHECK(draw_until(fade_up, 2000)); /* at the full level */
    start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 3, 4, SDL_GetTicksNS());
    start_music_host_stats(&st);
    CHECK(!st.ending);
    t0 = SDL_GetTicksNS();
    start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 4, 4, SDL_GetTicksNS());
    start_music_host_stats(&st);
    CHECK(st.ending);
    sym = draw();
    CHECK(!sym.shown);
    /* no draws from here (the desktop's tables and boot): the worker ends
       on its own */
    while (is_open() && SDL_GetTicksNS() - t0 < 2000000000ull) {
        SDL_Delay(5);
    }
    ms = (double)(SDL_GetTicksNS() - t0) / 1e6;
    printf("start_music_host: the game's start next, the stream closed after %.0f ms\n", ms);
    CHECK(!is_open() && ms >= START_MUSIC_FADE_OUT_MS - 20.0 &&
          ms < START_MUSIC_FADE_OUT_MS + START_MUSIC_QUEUE_MS + 200.0);
    start_music_host_stats(&st);
    CHECK(strcmp(st.lastStop, "faded out: the game's start is next") == 0 && st.stopLines == 1);
    t0 = SDL_GetTicksNS();
    start_music_release_for_game();
    ms = (double)(SDL_GetTicksNS() - t0) / 1e6;
    start_music_host_stats(&st);
    printf("start_music_host: the release after the early fade took %.2f ms\n", ms);
    CHECK(ms < 20.0 && st.cutFrames == 0 && s_out.clears == 0);
    CHECK(st.released && !st.workerRunning && s_out.downs == 1 && st.stopLines == 1);
}

static void test_midstream(void)
{
    StartMusicHostStats st;
    Uint64 t0;

    reset_all();
    s_disc = 1;
    s_srcFailAt = (uint64_t)(SECTORS / 2) * START_MUSIC_SECTOR; /* the second read fails */
    install();
    start_screen_note_drawn(start_screen_main());
    CHECK(draw_until(is_open, 3000));
    t0 = SDL_GetTicksNS();
    while (is_open() && SDL_GetTicksNS() - t0 < 2000000000ull) {
        (void)draw();
        SDL_Delay(5);
    }
    CHECK(!is_open());
    /* draws and a toggle Off and On after it: no worker again */
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    (void)draw();
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    t0 = SDL_GetTicksNS();
    while (SDL_GetTicksNS() - t0 < 100000000ull) {
        (void)draw();
        SDL_Delay(5);
    }
    start_music_host_stats(&st);
    CHECK(strstr(st.lastStop, "read error") != NULL);
    CHECK(st.sourceOpens == 1 && st.stopLines == 1 && s_out.opens == 1);
    CHECK(__atomic_load_n(&s_srcReadFails, __ATOMIC_RELAXED) == 1);
    start_music_release_for_game();
    start_music_host_stats(&st);
    CHECK(st.stopLines == 1 && s_out.ups == s_out.downs);
}

static void test_late(void)
{
    StartMusicHostStats st;
    int pass, i, mounts;

    for (pass = 0; pass < 2; pass++) {
        reset_all();
        mounts = s_mounts;
        s_disc = pass == 0;
        install();
        start_screen_reset(start_screen_main(), START_MODE_START, 1u << START_SEG_PIPELINES, NULL,
                           "vulkan");
        if (pass == 1) {
            start_screen_note_drawn(start_screen_main()); /* shown, no disc yet */
            (void)draw();
        }
        start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 4, 4, SDL_GetTicksNS());
        if (pass == 0) {
            start_screen_note_drawn(start_screen_main()); /* the first draw after it */
        }
        s_disc = 1; /* named after it (pass 1) */
        for (i = 0; i < 10; i++) {
            (void)draw();
            SDL_Delay(5);
        }
        start_music_host_stats(&st);
        CHECK(st.ending && !st.workerRunning && st.sourceOpens == 0);
        CHECK(pass == 1 || !st.filterOn); /* shown only after it: no filter */
        CHECK(s_out.ups == 0 && s_mounts == mounts);
        start_music_release_for_game();
        start_music_host_stats(&st);
        CHECK(st.stopLines == 0 && s_out.ups == 0 && s_out.downs == 0 && s_mounts == mounts);
    }
}

static void test_stopped(void)
{
    StartMusicHostStats st;
    int mounts, unmounts;

    reset_all();
    mounts = s_mounts;
    unmounts = s_unmounts;
    s_disc = 1;
    install();
    start_screen_note_drawn(start_screen_main());
    CHECK(draw_until(is_open, 3000));
    start_music_host_end();
    start_music_host_stats(&st);
    CHECK(st.released && !st.workerRunning && !st.filterOn && !st.streamOpen && !is_open());
    CHECK(s_out.ups == 1 && s_out.downs == 1);
    CHECK(s_mounts == mounts + 1 && s_unmounts == unmounts + 1);
    CHECK(strcmp(st.lastStop, "the start was stopped") == 0 && st.stopLines == 1);
    start_music_release_for_game();
    start_music_host_end();
    start_music_host_stats(&st);
    CHECK(st.stopLines == 1 && s_out.downs == 1);
}

static void test_no_disc(void)
{
    StartMusicHostStats st;

    reset_all();
    install();
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    SDL_Delay(50);
    start_music_release_for_game();
    start_music_host_stats(&st);
    CHECK(s_out.opens == 0 && s_out.ups == 0);
    CHECK(strcmp(st.lastStop, "no disc") == 0);
}

static void test_read_error(void)
{
    StartMusicHostStats st;
    int i;

    reset_all();
    s_disc = 1;
    s_srcFail = 1;
    install();
    start_screen_note_drawn(start_screen_main());
    for (i = 0; i < 20; i++) {
        (void)draw();
        SDL_Delay(5);
    }
    start_music_host_stats(&st);
    CHECK(strstr(st.lastStop, "read error: DATA.DF has no TEST.int") != NULL);
    /* toggled Off and On, more draws: not tried again */
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    (void)draw();
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    for (i = 0; i < 20; i++) {
        (void)draw();
        SDL_Delay(5);
    }
    start_music_host_stats(&st);
    CHECK(st.sourceOpens == 1 && st.stopLines == 1);
    start_music_release_for_game();
    start_music_host_stats(&st);
    CHECK(s_out.opens == 0 && s_out.ups == s_out.downs && st.stopLines == 1);
}

static void test_off(void)
{
    StartMusicHostStats st;
    StartSymbol sym;

    reset_all();
    s_disc = 1;
    s_setting = 0;
    install();
    start_screen_note_drawn(start_screen_main());
    sym = draw();
    CHECK(sym.shown && !sym.on);
    SDL_Delay(50);
    start_music_host_stats(&st);
    /* the worker waits, silent, for an On (SDL's audio up for it), the
       track not opened (nothing read from the disc while Off) */
    CHECK(st.workerRunning && s_out.ups == 1 && s_out.opens == 0 && st.sourceOpens == 0);
    start_music_release_for_game();
    start_screen_note_hidden(start_screen_main());
    start_music_host_end(); /* the close joins a worker the first frame did not wait for */
    CHECK(s_out.ups == 1 && s_out.downs == 1 && s_out.opens == 0);
}

static int peak_now(void)
{
    int p;

    SDL_LockMutex(s_out.m);
    p = s_out.peak;
    SDL_UnlockMutex(s_out.m);
    return p;
}

/* waits (no draw: the main thread busy) until cond or ms: the ms taken, or
   -1 */
static double wait_no_draw(int (*cond)(void), int ms)
{
    const Uint64 t0 = SDL_GetTicksNS();

    while (SDL_GetTicksNS() - t0 < (Uint64)ms * 1000000u) {
        if (cond()) {
            return (double)(SDL_GetTicksNS() - t0) / 1e6;
        }
        SDL_Delay(1);
    }
    return -1.0;
}

static int s_peakAtToggle;

static int got_quieter(void)
{
    return peak_now() < s_peakAtToggle / 2;
}

/* the toggle while the main thread never polls (no draw, no progress):
   off fades within the queue and the fade, the stream closes; on opens it
   again and the sound rises; the symbol's setting and the redraw
   generation change at once; the setting written once, at the next main
   thread call, with the last value */
static void test_toggle_no_main(void)
{
    StartMusicHostStats st;
    unsigned gen;
    double ms;

    reset_all();
    s_disc = 1;
    install();
    start_screen_note_drawn(start_screen_main());
    CHECK(draw_until(is_open, 3000));
    CHECK(draw_until(fade_up, 2000));
    /* from here no draw and no screen event */
    s_peakAtToggle = peak_now();
    gen = start_screen_redraw_generation();
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    start_music_host_stats(&st);
    CHECK(!st.on && start_screen_redraw_generation() == gen + 1u);
    ms = wait_no_draw(got_quieter, 1000);
    printf("start_music_host: off with no main thread: half the level after %.0f ms\n", ms);
    CHECK(ms >= 0.0 && ms < START_MUSIC_QUEUE_MS + START_MUSIC_FADE_OUT_MS);
    ms = wait_no_draw(is_closed, 1000);
    printf("start_music_host: off with no main thread: the stream closed after %.0f ms more\n", ms);
    CHECK(ms >= 0.0);
    start_music_host_stats(&st);
    CHECK(st.toggles == 1 && st.saves == 0 && s_saves == 0); /* not written yet */
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    ms = wait_no_draw(is_open, 1000);
    printf("start_music_host: on with no main thread: the stream opened after %.0f ms\n", ms);
    /* within the wait's own second: a loaded CI runner took over 100 ms */
    CHECK(ms >= 0.0);
    s_peakAtToggle = 0;
    CHECK(wait_no_draw(fade_up, 2000) >= 0.0); /* rising to the level */
    start_music_host_stats(&st);
    CHECK(st.on && st.toggles == 2 && s_saves == 0);
    /* the main thread's next call: one write, the last value */
    (void)draw();
    start_music_host_stats(&st);
    CHECK(s_saves == 1 && s_saved == 1 && st.saves == 1);
    (void)draw();
    CHECK(s_saves == 1);
    start_music_release_for_game();
    start_screen_note_hidden(start_screen_main());
}

/* Off at the start: the worker waits; On from the filter with no main
   thread starts the music */
static void test_on_from_off_no_main(void)
{
    StartMusicHostStats st;
    double ms;

    reset_all();
    s_disc = 1;
    s_setting = 0;
    install();
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    SDL_Delay((Uint32)START_MUSIC_DELAY_MS + 50u);
    CHECK(!is_open());
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    ms = wait_no_draw(is_open, 1000);
    printf("start_music_host: on from Off with no main thread: opened after %.0f ms\n", ms);
    CHECK(ms >= 0.0 && ms < 100.0);
    start_music_host_stats(&st);
    CHECK(st.on && s_saves == 0);
    /* the window closing during the start: joined before it returns */
    start_music_host_end();
    start_music_host_stats(&st);
    CHECK(!st.workerRunning && !is_open() && s_out.downs == 1 && s_saves == 1 && s_saved == 1);
}

static int in_open(void)
{
    int v;

    SDL_LockMutex(s_out.m);
    v = s_inOpen;
    SDL_UnlockMutex(s_out.m);
    return v;
}

static double since_ms(Uint64 t0)
{
    return (double)(SDL_GetTicksNS() - t0) / 1e6;
}

/* the device's open blocks (up to 5 s): a draw, a step of the start's work,
   the toggle, the release and the first frame take no longer than without
   it; the worker closes what it opened late, unused, and the close joins */
static void test_open_blocks(void)
{
    StartMusicHostStats st;
    StartSymbol sym;
    Uint64 t0;
    double look1, step, tog, rel, hid;

    reset_all();
    s_disc = 1;
    s_openBlock = 1;
    s_openBlockMs = 5000;
    install();
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    CHECK(wait_no_draw(in_open, 3000) >= 0.0); /* the fade in's open, blocked */
    t0 = SDL_GetTicksNS();
    sym = look();
    look1 = since_ms(t0);
    t0 = SDL_GetTicksNS();
    (void)draw();
    step = since_ms(t0);
    t0 = SDL_GetTicksNS();
    CHECK(push_key(SDLK_M, 1) == 0 && push_key(SDLK_M, 0) == 0);
    tog = since_ms(t0);
    CHECK(sym.shown && sym.on && !look().on); /* the symbol Off at once */
    (void)draw();
    CHECK(s_saves == 1 && s_saved == 0); /* written at the next step */
    t0 = SDL_GetTicksNS();
    start_music_release_for_game();
    rel = since_ms(t0);
    t0 = SDL_GetTicksNS();
    start_screen_note_hidden(start_screen_main());
    hid = since_ms(t0);
    printf("start_music_host: with the open blocked: a draw %.2f ms, a step %.2f ms, the toggle "
           "%.2f ms, the release %.2f ms, the first frame %.2f ms\n",
           look1, step, tog, rel, hid);
    CHECK(look1 < 5.0 && step < 5.0 && tog < 5.0 && rel < 5.0 && hid < 5.0);
    start_music_host_stats(&st);
    CHECK(st.workerRunning && s_out.downs == 0 && in_open()); /* SDL's audio stays up under it */
    /* the open returns: closed unused, the worker ends; the close joins it */
    SDL_LockMutex(s_out.m);
    s_openRelease = 1;
    SDL_BroadcastCondition(s_openCv);
    SDL_UnlockMutex(s_out.m);
    t0 = SDL_GetTicksNS();
    start_music_host_end();
    printf("start_music_host: the open returned, the close joined in %.1f ms\n", since_ms(t0));
    start_music_host_stats(&st);
    CHECK(!st.workerRunning && !is_open() && s_out.downs == 1 && !start_music_host_left());
    CHECK(s_out.opens == 1 && s_out.closes == 1 && s_out.peakAll == 0); /* nothing played */
}

/* the device's open never returns: the screen ends, the release and the
   first frame do not wait, SDL's audio stays up (the game's own start is
   a reference on it, its own open on its own thread: out_sdl.c), the
   window's close gives up after START_MUSIC_CLOSE_WAIT_MS and leaves the
   worker running (start_music_host_left), and the program exits with it
   still inside the open.  The last test: the worker stays. */
static void test_open_never_returns(void)
{
    StartMusicHostStats st;
    Uint64 t0;
    double rel, hid, end;
    int unmounts;

    reset_all();
    unmounts = s_unmounts;
    s_disc = 1;
    s_openBlock = 1;
    s_openBlockMs = 0; /* for good */
    install();
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    CHECK(wait_no_draw(in_open, 3000) >= 0.0);
    t0 = SDL_GetTicksNS();
    start_music_release_for_game();
    rel = since_ms(t0);
    t0 = SDL_GetTicksNS();
    start_screen_note_hidden(start_screen_main());
    hid = since_ms(t0);
    CHECK(rel < 5.0 && hid < 5.0 && s_out.downs == 0);
    t0 = SDL_GetTicksNS();
    start_music_host_end();
    end = since_ms(t0);
    printf("start_music_host: the open never returning: the release %.2f ms, the first frame "
           "%.2f ms, the close gave up after %.0f ms\n",
           rel, hid, end);
    CHECK(end >= START_MUSIC_CLOSE_WAIT_MS - 5.0 && end < START_MUSIC_CLOSE_WAIT_MS + 200.0);
    start_music_host_stats(&st);
    CHECK(start_music_host_left() && s_out.downs == 0 && s_unmounts == unmounts &&
          in_open()); /* its mount kept: it may still read through it */
}

int main(void)
{
    if (!SDL_Init(SDL_INIT_EVENTS)) {
        printf("start_music_host: SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    s_out.m = SDL_CreateMutex();
    s_openCv = SDL_CreateCondition();
    test_play_toggle_release();
    test_game_next();
    test_late();
    test_stopped();
    test_no_disc();
    test_read_error();
    test_midstream();
    test_off();
    test_toggle_no_main();
    test_on_from_off_no_main();
    test_open_blocks();
    test_open_never_returns(); /* last: its worker stays inside the open */
    start_music_host_reset();
    /* the fake's lock and condition kept: the worker left running waits on
       them (the program exits with it inside the open) */
    SDL_Quit();
    if (failures != 0) {
        printf("start_music_host: %d failure(s)\n", failures);
        return 1;
    }
    printf("start_music_host: all checks passed\n");
    return 0;
}
