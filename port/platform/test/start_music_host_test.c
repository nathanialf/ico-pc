/*
 * port/platform/test/start_music_host_test.c
 *
 * The start-up screen's music, the program's side (start_music_host.c),
 * over SDL's events and threads with no window, no audio device and no
 * disc: the output is a fake that plays queued frames at the track's rate
 * by the clock, the track a synthetic stream in memory, the finish sound a
 * bank made in memory (port/audio/test/gong_fixture.h).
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
 *             back without waiting (the stream still open, the cut's frames
 *             still queued, the clock not moved); its worker drops the queue
 *             once and puts START_MUSIC_CUT_MS of frames ramped to silence
 *             (the ramp's first frame at the playing level, its last near
 *             0), flushes, closes the stream once the ramp has played
 *             (START_MUSIC_CUT_MS of the clock) and ends; SDL's audio down
 *             only when the screen's hidden event
 *             joins it (the fake's log: clear, close, down); the M key left
 *             alone after it
 *   game next the screen's START_EVENT_GAME_NEXT (the pipeline set's last
 *             step) while it plays: the symbol gone, the stream closed after
 *             the fade out with the stop line "faded out: the game's start
 *             is next", the worker ended on its own; the release after it
 *             cuts nothing and joins it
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
 *             and the fade and closes the stream, on opens it again in the
 *             worker's next look (no time passed) and the sound rises; the
 *             symbol's setting and the
 *             redraw generation change at once; config.toml written once,
 *             at the next main thread call, with the last value; on from
 *             Off likewise, then the window's close joins the worker
 *
 *   gong, volume (the game's Master volume) and the change session: at
 *   their tests below
 *
 *   hint      the game's device period (audio_sdl_hints.h) set before
 *             SDL's audio start and the open
 *   blocks    the device's open blocking (until the test lets it go): a
 *             draw, a step of the start's work, the toggle, the release and
 *             the first frame each return with the worker still inside the
 *             open; the symbol Off at once, the setting written
 *             at the next step; SDL's audio up under it; the stream opened
 *             late closed unused, nothing played, the close joining
 *   never     the open never returning: the release and the first frame
 *             return with the worker inside it, SDL's audio left up, the
 *             close giving up after START_MUSIC_CLOSE_WAIT_MS of the clock
 *             (exactly) with the worker left running
 *             (start_music_host_left), its mount kept; the program exits
 *             with it inside the open (the last case)
 *
 * The fake output holds the last 7 frames back until a flush, as SDL's
 * stream resampling to the device's rate does (its queue never empties on
 * its own).  A draw here is a step of the start's work (a pipeline's
 * progress) and then the symbol; look() is the symbol alone.
 *
 * Time.  Every time the music reads comes from the test's clock
 * (StartMusicWiring.ticks_ns), which stands still until the test moves
 * it, and the fake output plays by the same clock.  The worker's waits
 * (StartMusicWiring.wait) tell the test when it has looked at the state
 * and gone to wait again: the test moves the clock only while the worker
 * waits and cannot leave its wait (clk_move: under the music's own lock),
 * and reads a result only after a whole look of the worker at that time
 * (sync_worker), so each look sees one time and every "after so many
 * ms" below is that clock's, the same on any machine: no bound here is
 * read from the machine's clock.  "Does not wait" is shown by the state
 * (the stream still open after the release returned, the worker still
 * inside the device's open after a draw returned), not by a stopwatch.
 * The one use of the machine's clock is the hang guard: a look of the
 * worker (microseconds of work) that has not come after HANG_S seconds
 * ends the test as failed.  ICO_TEST_SLOW_MS=n makes the fake device slow
 * by the machine's clock (its open n ms, each put 1 ms): the outcomes and
 * the printed times stay the same (ctest start_music_host_slow).
 *
 * Exit status 0 when every check passes.  Under a second.
 */
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../audio/test/gong_fixture.h"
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

/* --- the clock --------------------------------------------------------------------- */

#define HANG_S 120

/* The test's clock (ns; atomic) and the worker's looks: looks counts the
   worker's waits begun, parked says it is inside one (both under m; the
   music's own condition and lock as its last wait gave them, to wake it).
   mainLeaves: the main thread's wait (the close waiting for the worker)
   moves the clock on by the whole wait, the worker known never to end. */
static struct {
    Uint64 ns;
    SDL_Mutex *m;
    SDL_Condition *cv;
    unsigned looks;
    int parked;
    SDL_Condition *wcv;
    SDL_Mutex *wm;
    SDL_ThreadID mainId;
    int mainLeaves;
    int slowMs; /* ICO_TEST_SLOW_MS */
} s_clk;

static uint64_t clk_ns(void)
{
    return __atomic_load_n(&s_clk.ns, __ATOMIC_ACQUIRE);
}

static double clk_ms(void)
{
    return (double)clk_ns() / 1e6;
}

static double since_ms(double t0)
{
    return clk_ms() - t0;
}

/* the clock moved on, with no worker to look at it meanwhile (none
   started, one that has ended, one inside the device's open); with one,
   clk_move */
static void clk_add(int ms)
{
    __atomic_add_fetch(&s_clk.ns, (Uint64)ms * 1000000u, __ATOMIC_ACQ_REL);
}

static void hang(const char *what)
{
    printf("FAIL: start_music_host: %s after %d s of the machine's clock (a hang: the work "
           "waited for is microseconds)\n",
           what, HANG_S);
    fflush(stdout);
    _Exit(1);
}

static int no_worker(void);
static void sync_worker(int (*cond)(void));
static void clk_move(int ms, int (*cond)(void));

/* StartMusicWiring.wait.  The worker: its look is over, it waits (the
   machine's ms at most; the test wakes it sooner).  The main thread (the
   close's wait for the worker): the worker given a whole look at the clock
   as it stands, then the clock moved on 1 ms, so a worker that plays its
   last sound out ends by the clock; with mainLeaves the whole wait at once */
static void fake_wait(struct SDL_Condition *cv, struct SDL_Mutex *m, int ms)
{
    if (SDL_GetCurrentThreadID() == s_clk.mainId) {
        if (s_clk.mainLeaves) {
            clk_add(ms);
            return;
        }
        SDL_UnlockMutex(m);
        sync_worker(NULL);
        if (!no_worker()) {
            clk_move(1, NULL);
        }
        SDL_LockMutex(m);
        return;
    }
    SDL_LockMutex(s_clk.m);
    s_clk.looks++;
    s_clk.parked = 1;
    s_clk.wcv = cv;
    s_clk.wm = m;
    SDL_BroadcastCondition(s_clk.cv);
    SDL_UnlockMutex(s_clk.m);
    SDL_WaitConditionTimeout(cv, m, ms);
    SDL_LockMutex(s_clk.m);
    s_clk.parked = 0;
    SDL_UnlockMutex(s_clk.m);
}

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
   until s_openRelease (for good without it); s_inOpen while it waits.  The
   device-period hint as SDL's audio start saw it. */
static int s_openBlock, s_openRelease, s_inOpen;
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
    if (s_clk.slowMs > 0) {
        SDL_Delay((Uint32)s_clk.slowMs); /* a slow device, by the machine's clock */
    }
    SDL_LockMutex(s_out.m);
    if (s_openBlock) {
        s_inOpen = 1;
        while (!s_openRelease) {
            SDL_WaitConditionTimeout(s_openCv, s_out.m, 10);
        }
        s_inOpen = 0;
    }
    s_out.opens++;
    s_out.open = 1;
    s_out.openedAt = clk_ns();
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
    played = (long long)((clk_ns() - s_out.startNs) * RATE / 1000000000ull);
    playable = s_out.flushed ? s_out.put : s_out.put - RESIDUE;
    if (played > playable && playable > 0) {
        played = playable;
    }
    q = s_out.put - played;
    if (q < 0) {
        /* an underrun: the clock starts again from the queue's end */
        s_out.startNs = clk_ns();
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
    if (s_clk.slowMs > 0) {
        SDL_Delay(1);
    }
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
    played = (long long)((clk_ns() - s_out.startNs) * RATE / 1000000000ull);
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
    uint8_t rec[START_MUSIC_RECORD_BYTES];
    size_t i;

    s_mountedOk += mounted == &s_mountToken;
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

/* the fake disc's finish sound (gong_fixture.h): three notes of
   GONG_BLOCKS blocks, 0.76 s; s_gong 0: a disc without one (the source
   says why), -1: no gong wired at all, as the cases before it had */
#define GONG_BLOCKS 1200

static int s_gong = -1, s_gongAsks;

static int src_gong(void *mounted, StartGongBank *bank, char *why, size_t whysize)
{
    CHECK(mounted == &s_mountToken);
    __atomic_add_fetch(&s_gongAsks, 1, __ATOMIC_RELAXED);
    snprintf(bank->from, sizeof(bank->from), "seDef row 412 of TEST-DISC");
    if (s_gong <= 0) {
        snprintf(why, whysize, "the row is \"move\", not the menus' \"decide\"");
        return -1;
    }
    bank->hdSize = GONG_FX_HD_BYTES;
    bank->bdSize = gong_fx_bd_bytes(3, GONG_BLOCKS);
    bank->hd = malloc(bank->hdSize);
    bank->bd = malloc(bank->bdSize);
    CHECK(bank->hd != NULL && bank->bd != NULL);
    gong_fx_make(bank->hd, bank->bd, 3, GONG_BLOCKS, 0, 0);
    bank->prog = 0;
    bank->tone = 0;
    return 0;
}

/* the fake finish sound's frames at the track's rate, as the host renders it */
static int gong_frames(void)
{
    static uint8_t hd[GONG_FX_HD_BYTES], bd[3 * GONG_BLOCKS * 16];
    StartGongInfo info;
    StartGong g;
    char err[200];
    int n = 0;

    gong_fx_make(hd, bd, 3, GONG_BLOCKS, 0, 0);
    if (start_gong_parse(hd, sizeof(hd), bd, sizeof(bd), 0, 0, &info, err, sizeof(err)) == 0 &&
        start_gong_render(&info, bd, sizeof(bd), RATE, &g, err, sizeof(err)) == 0) {
        n = g.frames;
        start_gong_free(&g);
    }
    return n;
}

static const StartMusicSource k_src = {src_mount, src_unmount, src_open, NULL, NULL};
static const StartMusicSource k_src_gong = {src_mount, src_unmount, src_open, NULL, src_gong};

/* --- the fake program -------------------------------------------------------------- */

static int s_disc, s_setting = 1, s_saved = -1, s_saves;
static int s_pauses, s_resumes;
/* [audio] volume (the game's Master volume) and [audio] music as the fake
   program's config has them, and the Master volume's writes */
static double s_master = 1.0, s_music = 1.0, s_masterSaved = -1.0;
static int s_masterSaves;

static double get_master(void)
{
    return s_master;
}

static double get_music(void)
{
    return s_music;
}

static void set_master(double v)
{
    s_masterSaved = v;
    s_master = v;
    s_masterSaves++;
}

/* the game's output paused and resumed (StartMusicWiring.pause_game), in
   the fake output's log beside the music's own opens and closes */
static void pause_game(int paused)
{
    if (paused) {
        s_pauses++;
    } else {
        s_resumes++;
    }
    out_log(paused ? "pause" : "resume");
}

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
    w.source = s_gong >= 0 ? &k_src_gong : &k_src;
    w.disc_known = disc_known;
    w.setting = get_setting;
    w.set_setting = set_setting;
    w.master = get_master;
    w.music = get_music;
    w.set_master = set_master;
    w.pause_game = pause_game;
    w.possible = 1;
    w.device = "";
    w.ticks_ns = clk_ns;
    w.wait = fake_wait;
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
    start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 0, 100, clk_ns());
    return look();
}

/* no worker to wait for: none started, or it has ended on its own */
static int no_worker(void)
{
    StartMusicHostStats st;

    start_music_host_stats(&st);
    return !st.workerRunning || st.workerDone;
}

/* One whole look of the worker at the clock as it stands, begun after this
   call: it is waited for in its wait, woken, and waited for in its wait
   again.  Over at once when there is no worker or it has ended, or when
   cond (may be NULL) holds: a worker that will not wait again (inside the
   device's open).  The machine's clock only bounds a hang. */
static void sync_worker(int (*cond)(void))
{
    const Uint64 r0 = SDL_GetTicksNS();
    unsigned n0 = 0;
    int phase;

    for (phase = 0; phase < 2; phase++) {
        for (;;) {
            int ok;

            SDL_LockMutex(s_clk.m);
            ok = s_clk.parked && (phase == 0 || s_clk.looks > n0);
            if (!ok) {
                SDL_WaitConditionTimeout(s_clk.cv, s_clk.m, 1);
            }
            SDL_UnlockMutex(s_clk.m);
            if (ok) {
                break;
            }
            if (no_worker() || (cond != NULL && cond())) {
                return;
            }
            if (SDL_GetTicksNS() - r0 > (Uint64)HANG_S * 1000000000u) {
                hang("the music's worker has not looked at its state");
            }
        }
        if (phase == 0) {
            SDL_Condition *wcv;
            SDL_Mutex *wm;

            SDL_LockMutex(s_clk.m);
            n0 = s_clk.looks;
            wcv = s_clk.wcv;
            wm = s_clk.wm;
            SDL_UnlockMutex(s_clk.m);
            if (wcv != NULL && !no_worker()) {
                /* under the music's lock: the worker holds it from its look
                   to its wait, so the wake-up finds it waiting */
                SDL_LockMutex(wm);
                SDL_BroadcastCondition(wcv);
                SDL_UnlockMutex(wm);
            }
        }
    }
}

/* The clock moved on by ms between two looks of the worker, never inside
   one: with the music's lock held and the worker seen in its wait it cannot
   leave that wait (it needs the lock to), so the look it makes next reads
   the new time from its first read to its last; it is woken for it.  With
   no worker to look (none, ended, or cond: inside the device's open) the
   clock is just moved. */
static void clk_move(int ms, int (*cond)(void))
{
    const Uint64 r0 = SDL_GetTicksNS();

    for (;;) {
        SDL_Condition *wcv;
        SDL_Mutex *wm;

        SDL_LockMutex(s_clk.m);
        wcv = s_clk.wcv;
        wm = s_clk.wm;
        SDL_UnlockMutex(s_clk.m);
        if (wm != NULL && !no_worker()) {
            int parked;

            SDL_LockMutex(wm);
            SDL_LockMutex(s_clk.m);
            parked = s_clk.parked;
            SDL_UnlockMutex(s_clk.m);
            if (parked) {
                clk_add(ms);
                SDL_BroadcastCondition(wcv);
                SDL_UnlockMutex(wm);
                return;
            }
            SDL_UnlockMutex(wm);
        }
        if (no_worker() || (cond != NULL && cond())) {
            clk_add(ms);
            return;
        }
        SDL_LockMutex(s_clk.m);
        if (!s_clk.parked) {
            SDL_WaitConditionTimeout(s_clk.cv, s_clk.m, 1);
        }
        SDL_UnlockMutex(s_clk.m);
        if (SDL_GetTicksNS() - r0 > (Uint64)HANG_S * 1000000000u) {
            hang("the music's worker has not gone back to its wait");
        }
    }
}

#define STEP_MS 5

/* the clock moved on by ms in steps of STEP_MS at most (far inside the
   queue's START_MUSIC_QUEUE_MS: the fake device never runs dry between two
   looks), a whole look of the worker before the first and after each */
static void clk_step(int ms)
{
    sync_worker(NULL);
    while (ms > 0) {
        const int d = ms < STEP_MS ? ms : STEP_MS;

        clk_move(d, NULL);
        sync_worker(NULL);
        ms -= d;
    }
}

/* the clock moved on in steps of stepMs, the worker looking at each, until
   cond holds or maxMs of the clock have passed: the clock's ms it took (0:
   it held at the worker's look with no time passed), or -1 */
static double advance_until(int (*cond)(void), int stepMs, int maxMs)
{
    const double t0 = clk_ms();

    for (;;) {
        sync_worker(cond);
        if (cond()) {
            return since_ms(t0);
        }
        if (since_ms(t0) >= (double)maxMs) {
            return -1.0;
        }
        clk_move(stepMs, cond);
    }
}

/* one chunk's length at the fake track's rate, ms (rounded up) */
#define CHUNK_MS ((START_MUSIC_CHUNK_FRAMES * 1000 + RATE - 1) / RATE)
/* the most a fade out takes to its stream's close, by the clock in steps
   of 1 ms: the fade, then what was queued ahead (the queue's target and
   the chunk that passed it) played out, and the step that sees it */
#define FADE_CLOSE_MAX_MS (START_MUSIC_FADE_OUT_MS + START_MUSIC_QUEUE_MS + CHUNK_MS + 1.0)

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

static double opened_at_ms(void)
{
    double v;

    SDL_LockMutex(s_out.m);
    v = (double)s_out.openedAt / 1e6;
    SDL_UnlockMutex(s_out.m);
    return v;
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

static int push_pad_button(int button, int down)
{
    SDL_Event e;

    memset(&e, 0, sizeof(e));
    e.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
    e.gbutton.which = 5;
    e.gbutton.button = (Uint8)button;
    e.gbutton.down = down != 0;
    return push(&e);
}

static int push_pad(int down)
{
    return push_pad_button(SDL_GAMEPAD_BUTTON_SOUTH, down);
}

static int push_motion(float x, float y)
{
    SDL_Event e;

    memset(&e, 0, sizeof(e));
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.which = 1;
    e.motion.x = x;
    e.motion.y = y;
    return push(&e);
}

static int push_key_mod(SDL_Keycode k, SDL_Keymod mod, int down)
{
    SDL_Event e;

    memset(&e, 0, sizeof(e));
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.key = k;
    e.key.mod = mod;
    e.key.down = down != 0;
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
    SDL_LockMutex(s_clk.m);
    s_clk.wcv = NULL; /* the music's lock and condition are gone with the reset */
    s_clk.wm = NULL;
    s_clk.mainLeaves = 0;
    SDL_UnlockMutex(s_clk.m);
    SDL_LockMutex(s_out.m);
    s_out.nLog = 0;
    s_out.ups = s_out.downs = s_out.opens = s_out.closes = s_out.open = 0;
    s_out.peakAll = s_out.peak = 0;
    s_out.clears = s_out.lastN = s_out.lastFirst = s_out.lastLast = 0;
    s_out.flushed = s_out.flushes = 0;
    SDL_UnlockMutex(s_out.m);
    /* the worker is gone with the reset: the cases count mounts from 0 */
    s_mounts = s_unmounts = 0;
    s_srcFailAt = 0;
    s_srcReadFails = 0;
    s_disc = 0;
    s_setting = 1;
    s_saved = -1;
    s_saves = 0;
    s_srcFail = 0;
    s_pauses = s_resumes = 0;
    s_gong = -1;
    s_gongAsks = 0;
    s_master = s_music = 1.0;
    s_masterSaved = -1.0;
    s_masterSaves = 0;
    s_openBlock = s_openRelease = s_inOpen = 0;
    s_hintAtUp[0] = s_hintAtOpen[0] = '\0';
    SDL_ResetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES);
}

static int peak_now(void)
{
    int p;

    SDL_LockMutex(s_out.m);
    p = s_out.peak;
    SDL_UnlockMutex(s_out.m);
    return p;
}

static void test_play_toggle_release(void)
{
    StartMusicHostStats st;
    StartSymbol sym;
    float hx, hy;
    double shownAt, t0, ms;
    int peak1, peak2;
    SDL_Event e;

    install();
    CHECK(s_L.symbolHit.w > 0 && s_L.symbolHit.h > 0);
    hx = (float)s_L.symbolHit.x + (float)s_L.symbolHit.w / 2.0f;
    hy = (float)s_L.symbolHit.y + (float)s_L.symbolHit.h / 2.0f;
    shownAt = clk_ms();
    start_screen_note_drawn(start_screen_main()); /* the shown event */
    sym = draw();
    CHECK(!sym.shown); /* no disc yet */
    /* the M key is not taken while the symbol does not show */
    CHECK(push_key(SDLK_M, 1) == 1);
    CHECK(SDL_PollEvent(&e) && e.type == SDL_EVENT_KEY_DOWN);
    drain();
    start_music_host_stats(&st);
    CHECK(st.filterOn && !st.workerRunning && s_out.ups == 0);

    clk_add(300); /* no worker yet */
    s_disc = 1;
    sym = draw();
    CHECK(sym.shown && sym.on);
    CHECK(fabsf(sym.level - (float)START_SYMBOL_DIM) < 0.01f);
    start_music_host_stats(&st);
    CHECK(st.workerRunning && s_out.ups == 1);
    /* the game's device period asked for before SDL's audio starts */
    CHECK(strcmp(s_hintAtUp, ICO_AUDIO_DEVICE_SAMPLE_FRAMES) == 0);

    CHECK(advance_until(is_open, STEP_MS, 3000) >= 0.0);
    CHECK(strcmp(s_hintAtOpen, ICO_AUDIO_DEVICE_SAMPLE_FRAMES) == 0);
    ms = opened_at_ms() - shownAt;
    printf("start_music_host: the stream opened %.0f ms after the shown event\n", ms);
    /* at the delay's end, in the first look of the worker at or past it */
    CHECK(ms >= START_MUSIC_DELAY_MS && ms < START_MUSIC_DELAY_MS + STEP_MS);
    clk_step(250);
    peak1 = peak_now();
    clk_step(300);
    peak2 = peak_now();
    printf("start_music_host: fade in peaks %d then %d (full level %d)\n", peak1, peak2,
           (int)(FULL * START_MUSIC_LEVEL));
    CHECK(peak1 > 0 && peak2 > peak1 && peak2 <= (int)(FULL * START_MUSIC_LEVEL) + 1);

    /* a click outside: left; inside: taken with its release */
    CHECK(push_mouse(5.0f, 5.0f, 1) == 1);
    CHECK(push_mouse(5.0f, 5.0f, 0) == 1);
    drain();
    CHECK(push_mouse(hx, hy, 1) == 0);
    CHECK(push_mouse(hx, hy, 0) == 0);
    CHECK(!SDL_PollEvent(&e));
    sym = draw();
    CHECK(s_saved == 0 && s_saves == 1 && !sym.on);
    CHECK(sym.level > 0.9f); /* brightened */
    ms = advance_until(is_closed, 1, 1000);
    printf("start_music_host: turned off, the stream closed after %.0f ms\n", ms);
    CHECK(ms >= START_MUSIC_FADE_OUT_MS && ms <= FADE_CLOSE_MAX_MS);
    sync_worker(NULL); /* its stop line is written: it waits, silent */
    start_music_host_stats(&st);
    CHECK(strcmp(st.lastStop, "turned off") == 0 && st.toggles == 1);
    CHECK(st.workerRunning && !st.workerDone);

    /* a touch inside, its move and its lift: On again, no second delay */
    CHECK(push_finger(SDL_EVENT_FINGER_DOWN, hx, hy) == 0);
    CHECK(push_finger(SDL_EVENT_FINGER_MOTION, hx + 1.0f, hy) == 0);
    CHECK(push_finger(SDL_EVENT_FINGER_UP, hx + 1.0f, hy) == 0);
    t0 = clk_ms();
    sym = draw();
    CHECK(s_saved == 1 && s_saves == 2 && sym.on);
    ms = advance_until(is_open, 1, 1000);
    printf("start_music_host: turned on again, the stream opened after %.0f ms\n", ms);
    /* no second delay: opened in the worker's look at the toggle's time */
    CHECK(ms == 0.0 && opened_at_ms() == t0 && s_out.opens == 2);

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
    clk_step(200);
    CHECK(is_open() && s_out.opens == 2); /* off and on at one time: never closed */

    /* the release while it plays */
    start_music_release_for_game();
    start_music_host_stats(&st);
    printf("start_music_host: the release while it played took %.1f ms of the machine's clock\n",
           st.releaseMs);
    /* the release does not wait for the cut: back with the worker left to
       play it (joined later) and the stream still open (the cut's frames
       play by the clock, which has not moved) */
    CHECK(st.releaseMs >= 0.0 && st.joinedLater && st.released && !st.filterOn);
    CHECK(is_open() && st.workerRunning);
    ms = advance_until(is_closed, 1, 500);
    printf("start_music_host: after the release its reader closed the stream in %.1f ms\n", ms);
    /* once the ramp has played: START_MUSIC_CUT_MS, seen at the next ms */
    CHECK(ms >= START_MUSIC_CUT_MS && ms <= START_MUSIC_CUT_MS + 1.0);
    sync_worker(NULL); /* ended */
    start_music_host_stats(&st);
    CHECK(st.workerDone);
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
    /* Heal, at its level under Master and Music at 100 % */
    CHECK(strncmp(st.lastStart, "Heal: ", 6) == 0 &&
          strstr(st.lastStart, "level 25.0 % of full scale (25 % of it at Master 100 % and "
                               "Music 100 %)") != NULL);
    CHECK(st.volume == START_VOLUME_FULL && st.gongLoaded == -1 && st.gongPlays == 0 && !st.tail);
    CHECK(s_masterSaves == 0); /* the Master volume is written only when the player moves it */
    CHECK(s_pauses == 0 && s_resumes == 0); /* the start never touches the game's output */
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
    return peak_now() >= (int)(FULL * START_MUSIC_LEVEL) - 1;
}

static void test_game_next(void)
{
    StartMusicHostStats st;
    StartSymbol sym;
    double ms;

    reset_all();
    s_disc = 1;
    install();
    start_screen_reset(start_screen_main(), START_MODE_START, 1u << START_SEG_PIPELINES, NULL,
                       "vulkan");
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    CHECK(advance_until(is_open, STEP_MS, 3000) >= 0.0);
    CHECK(advance_until(fade_up, STEP_MS, 2000) >= 0.0); /* at the full level */
    start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 3, 4, clk_ns());
    start_music_host_stats(&st);
    CHECK(!st.ending);
    start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 4, 4, clk_ns());
    start_music_host_stats(&st);
    CHECK(st.ending);
    sym = draw();
    CHECK(!sym.shown);
    /* no draws from here (the desktop's tables and boot): the worker ends
       on its own */
    ms = advance_until(is_closed, 1, 2000);
    printf("start_music_host: the game's start next, the stream closed after %.0f ms\n", ms);
    CHECK(ms >= START_MUSIC_FADE_OUT_MS && ms <= FADE_CLOSE_MAX_MS);
    sync_worker(NULL); /* ended, its stop line written */
    start_music_host_stats(&st);
    CHECK(st.workerDone);
    CHECK(strcmp(st.lastStop, "faded out: the game's start is next") == 0 && st.stopLines == 1);
    start_music_release_for_game();
    start_music_host_stats(&st);
    printf("start_music_host: the release after the early fade took %.2f ms of the machine's "
           "clock\n",
           st.releaseMs);
    /* nothing to cut and nothing to wait for: the ended worker joined in it */
    CHECK(st.cutFrames == 0 && s_out.clears == 0 && !st.joinedLater);
    CHECK(st.released && !st.workerRunning && s_out.downs == 1 && st.stopLines == 1);
}

/* draws until the worker that has ended is joined (the draw's own join) */
static int joined_by_draw(void)
{
    StartMusicHostStats st;

    sync_worker(NULL);
    (void)draw();
    start_music_host_stats(&st);
    return !st.workerRunning;
}

static void test_midstream(void)
{
    StartMusicHostStats st;
    int i;

    reset_all();
    s_disc = 1;
    s_srcFailAt = (uint64_t)(SECTORS / 2) * START_MUSIC_SECTOR; /* the second read fails */
    install();
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    CHECK(advance_until(is_open, STEP_MS, 3000) >= 0.0);
    /* the first read's sound plays, then the read fails: closed */
    CHECK(advance_until(is_closed, STEP_MS, 5000) >= 0.0);
    CHECK(joined_by_draw()); /* the worker ended at the failure */
    /* draws and a toggle Off and On after it: no worker again */
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    (void)draw();
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    for (i = 0; i < 20; i++) {
        (void)draw();
        start_music_host_stats(&st);
        CHECK(!st.workerRunning);
        clk_add(STEP_MS);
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
        start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 4, 4, clk_ns());
        if (pass == 0) {
            start_screen_note_drawn(start_screen_main()); /* the first draw after it */
        }
        s_disc = 1; /* named after it (pass 1) */
        for (i = 0; i < 10; i++) {
            (void)draw();
            start_music_host_stats(&st);
            CHECK(!st.workerRunning); /* none started: nothing to wait for */
            clk_add(STEP_MS);
        }
        clk_add((int)START_MUSIC_DELAY_MS); /* past the delay too */
        (void)draw();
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
    double t0, ms;

    reset_all();
    mounts = s_mounts;
    unmounts = s_unmounts;
    s_disc = 1;
    install();
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    CHECK(advance_until(is_open, STEP_MS, 3000) >= 0.0);
    clk_step(200); /* sounding */
    /* the close waits for the worker by the clock: its cut plays out
       (START_MUSIC_CUT_MS), far inside START_MUSIC_CLOSE_WAIT_MS */
    t0 = clk_ms();
    start_music_host_end();
    ms = since_ms(t0);
    printf("start_music_host: the window's close while it played joined the worker after %.0f ms\n",
           ms);
    CHECK(ms >= START_MUSIC_CUT_MS && ms <= START_MUSIC_CUT_MS + 1.0);
    start_music_host_stats(&st);
    CHECK(st.released && !st.workerRunning && !st.filterOn && !st.streamOpen && !is_open());
    CHECK(s_out.ups == 1 && s_out.downs == 1 && !start_music_host_left());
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
    clk_add((int)START_MUSIC_DELAY_MS + 50);
    (void)draw();
    start_music_host_stats(&st);
    CHECK(!st.workerRunning);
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
    (void)draw();
    /* the worker (started at the shown event: the disc is known) ends at
       the track's open, whenever it runs: waited for, then joined by a draw */
    CHECK(joined_by_draw());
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
        start_music_host_stats(&st);
        CHECK(!st.workerRunning);
        clk_add(STEP_MS);
    }
    clk_add((int)START_MUSIC_DELAY_MS);
    (void)draw();
    start_music_host_stats(&st);
    CHECK(st.sourceOpens == 1 && st.stopLines == 1 && !st.workerRunning);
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
    clk_step((int)START_MUSIC_DELAY_MS + 50); /* past the delay, the worker looking */
    start_music_host_stats(&st);
    /* the worker waits, silent, for an On (SDL's audio up for it), the
       track not opened (nothing read from the disc while Off) */
    CHECK(st.workerRunning && !st.workerDone && s_out.ups == 1 && s_out.opens == 0 &&
          st.sourceOpens == 0);
    start_music_release_for_game();
    start_screen_note_hidden(start_screen_main());
    start_music_host_end(); /* the close joins a worker the first frame did not wait for */
    CHECK(s_out.ups == 1 && s_out.downs == 1 && s_out.opens == 0);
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
    double t0, ms;

    reset_all();
    s_disc = 1;
    install();
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    CHECK(advance_until(is_open, STEP_MS, 3000) >= 0.0);
    CHECK(advance_until(fade_up, STEP_MS, 2000) >= 0.0);
    /* from here no draw and no screen event */
    s_peakAtToggle = peak_now();
    gen = start_screen_redraw_generation();
    t0 = clk_ms();
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    start_music_host_stats(&st);
    CHECK(!st.on && start_screen_redraw_generation() == gen + 1u);
    ms = advance_until(got_quieter, 1, 1000);
    printf("start_music_host: off with no main thread: half the level after %.0f ms\n", ms);
    CHECK(ms >= 0.0 && ms < START_MUSIC_QUEUE_MS + START_MUSIC_FADE_OUT_MS);
    CHECK(advance_until(is_closed, 1, 1000) >= 0.0);
    ms = since_ms(t0);
    printf("start_music_host: off with no main thread: the stream closed %.0f ms after the "
           "toggle\n",
           ms);
    CHECK(ms >= START_MUSIC_FADE_OUT_MS && ms <= FADE_CLOSE_MAX_MS);
    sync_worker(NULL);
    start_music_host_stats(&st);
    CHECK(st.toggles == 1 && st.saves == 0 && s_saves == 0); /* not written yet */
    t0 = clk_ms();
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    ms = advance_until(is_open, 1, 1000);
    printf("start_music_host: on with no main thread: the stream opened after %.0f ms\n", ms);
    /* in the worker's own look at the toggle, no time passed */
    CHECK(ms == 0.0 && opened_at_ms() == t0);
    s_peakAtToggle = 0;
    CHECK(advance_until(fade_up, STEP_MS, 2000) >= 0.0); /* rising to the level */
    start_music_host_stats(&st);
    CHECK(st.on && st.toggles == 2 && s_saves == 0);
    /* the main thread's next call: one write, the last value */
    (void)draw();
    start_music_host_stats(&st);
    CHECK(s_saves == 1 && s_saved == 1 && st.saves == 1);
    (void)draw();
    CHECK(s_saves == 1);
    start_music_release_for_game();
    CHECK(advance_until(is_closed, 1, 500) >= 0.0);
    sync_worker(NULL);
    start_screen_note_hidden(start_screen_main());
    start_music_host_stats(&st);
    CHECK(!st.workerRunning && s_out.downs == 1);
}

/* Off at the start: the worker waits; On from the filter with no main
   thread starts the music */
static void test_on_from_off_no_main(void)
{
    StartMusicHostStats st;
    double t0, ms;

    reset_all();
    s_disc = 1;
    s_setting = 0;
    install();
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    clk_step((int)START_MUSIC_DELAY_MS + 50);
    CHECK(!is_open());
    t0 = clk_ms();
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    ms = advance_until(is_open, 1, 1000);
    printf("start_music_host: on from Off with no main thread: opened after %.0f ms\n", ms);
    /* the track and the stream opened in the worker's look at the toggle */
    CHECK(ms == 0.0 && opened_at_ms() == t0);
    start_music_host_stats(&st);
    CHECK(st.on && s_saves == 0 && st.sourceOpens == 1);
    /* the window closing during the start: joined before it returns */
    start_music_host_end();
    start_music_host_stats(&st);
    CHECK(!st.workerRunning && !is_open() && s_out.downs == 1 && s_saves == 1 && s_saved == 1);
    CHECK(!start_music_host_left());
}

static int in_open(void)
{
    int v;

    SDL_LockMutex(s_out.m);
    v = s_inOpen;
    SDL_UnlockMutex(s_out.m);
    return v;
}

/* the device's open blocks (until the test lets it go): a draw, a step of
   the start's work, the toggle, the release and the first frame each
   return while the worker is still inside it (one that waited for the open
   would never return: the hang is the failure, the test's time limit its
   bound); the worker closes what it opened late, unused, and the close
   joins */
static void test_open_blocks(void)
{
    StartMusicHostStats st;
    StartSymbol sym;

    reset_all();
    s_disc = 1;
    s_openBlock = 1;
    install();
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    CHECK(advance_until(in_open, STEP_MS, 3000) >= 0.0); /* the fade in's open, blocked */
    sym = look();
    CHECK(in_open());
    (void)draw();
    CHECK(in_open());
    CHECK(push_key(SDLK_M, 1) == 0 && push_key(SDLK_M, 0) == 0);
    CHECK(in_open());
    CHECK(sym.shown && sym.on && !look().on); /* the symbol Off at once */
    (void)draw();
    CHECK(s_saves == 1 && s_saved == 0); /* written at the next step */
    start_music_release_for_game();
    CHECK(in_open());
    start_screen_note_hidden(start_screen_main());
    CHECK(in_open());
    printf("start_music_host: with the open blocked: a draw, a step, the toggle, the release and "
           "the first frame returned with the worker inside it\n");
    start_music_host_stats(&st);
    CHECK(st.workerRunning && !st.workerDone && s_out.downs == 0); /* SDL's audio stays up */
    /* the open returns: closed unused, the worker ends; the close joins it */
    SDL_LockMutex(s_out.m);
    s_openRelease = 1;
    SDL_BroadcastCondition(s_openCv);
    SDL_UnlockMutex(s_out.m);
    start_music_host_end();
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
    double t0, end;
    int unmounts;

    reset_all();
    unmounts = s_unmounts;
    s_disc = 1;
    s_openBlock = 1; /* for good */
    install();
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    CHECK(advance_until(in_open, STEP_MS, 3000) >= 0.0);
    start_music_release_for_game();
    CHECK(in_open());
    start_screen_note_hidden(start_screen_main());
    CHECK(in_open() && s_out.downs == 0);
    /* the close's wait runs by the clock alone (the worker will not end) */
    SDL_LockMutex(s_clk.m);
    s_clk.mainLeaves = 1;
    SDL_UnlockMutex(s_clk.m);
    t0 = clk_ms();
    start_music_host_end();
    end = since_ms(t0);
    printf("start_music_host: the open never returning: the release and the first frame returned "
           "with the worker inside it, the close gave up after %.0f ms\n",
           end);
    CHECK(end == (double)START_MUSIC_CLOSE_WAIT_MS);
    start_music_host_stats(&st);
    CHECK(start_music_host_left() && s_out.downs == 0 && s_unmounts == unmounts &&
          in_open()); /* its mount kept: it may still read through it */
}

/* the index of the last line `what` in the fake output's log, -1 */
static int log_last(const char *what)
{
    int i, at = -1;

    SDL_LockMutex(s_out.m);
    for (i = 0; i < s_out.nLog; i++) {
        if (strcmp(s_out.log[i], what) == 0) {
            at = i;
        }
    }
    SDL_UnlockMutex(s_out.m);
    return at;
}

static int log_first(const char *what, int from)
{
    int i, at = -1;

    SDL_LockMutex(s_out.m);
    for (i = from; i < s_out.nLog && at < 0; i++) {
        if (strcmp(s_out.log[i], what) == 0) {
            at = i;
        }
    }
    SDL_UnlockMutex(s_out.m);
    return at;
}

/* a start with the disc known, released at once (the game's sound
   starts) before the delay: silent, its worker joined at the first frame */
static void start_and_release(void)
{
    install();
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    start_music_release_for_game();
    sync_worker(NULL);
    start_screen_note_hidden(start_screen_main());
}

/* a change's screen opened (window_start_change_open) and drawn: its shown
   event */
static StartScreen *change_screen(void)
{
    StartScreen *c = start_screen_change();

    start_screen_reset(c, START_MODE_CHANGE, 1u << START_SEG_PIPELINES, NULL, NULL);
    start_screen_set_change_open(1);
    start_screen_note_drawn(c);
    return c;
}

static void change_screen_close(StartScreen *c)
{
    start_screen_note_hidden(c);
    start_screen_set_change_open(0);
}

/*   display   "Changing the display" (a change's screen with no change
 *             session): no worker, no source opened, the game's output
 *             neither paused nor resumed, no SDL audio brought up
 *   change    "Changing the graphics" after the start's release: the
 *             game's output paused at the begin (before any
 *             open); no symbol and the M key left in SDL's queue; the
 *             stream opened START_MUSIC_DELAY_MS after the change's screen
 *             was first drawn; SDL's audio never brought up or down; the fade out at the change
 *             screen's GAME_NEXT; the end releases it and resumes the game's
 *             output after; a switch back's second screen goes on with the
 *             same session; the next begin joins the ended worker and gives
 *             its mount back
 *   short     a change that ends before the delay: nothing opened, the
 *             game's output paused and resumed all the same
 *   change off [audio] start_music Off: silent, paused and resumed */
static void test_change_display(void)
{
    StartMusicHostStats st;
    StartScreen *c;
    int opens, ups;

    reset_all();
    s_disc = 1;
    start_and_release();
    start_music_host_stats(&st);
    CHECK(st.released && !st.workerRunning && s_out.ups == s_out.downs);
    opens = st.sourceOpens;
    ups = s_out.ups;
    c = change_screen();
    start_screen_progress(c, START_SEG_PIPELINES, 0, 100, clk_ns());
    clk_add(3000);
    start_screen_progress(c, START_SEG_PIPELINES, 100, 100, clk_ns());
    change_screen_close(c);
    start_music_host_stats(&st);
    CHECK(!st.workerRunning && !st.inChange && st.changes == 0 && st.sourceOpens == opens);
    CHECK(s_pauses == 0 && s_resumes == 0 && s_out.ups == ups && !is_open());
}

static void test_change(void)
{
    StartMusicHostStats st;
    StartScreen *c;
    StartSymbol sym;
    double shownAt, ms;
    int ups, downs, mounts, unmounts, pauseAt, openAt;
    SDL_Event e;

    reset_all();
    s_disc = 1;
    start_and_release();
    ups = s_out.ups;
    downs = s_out.downs;
    mounts = s_mounts;
    unmounts = s_unmounts;
    start_music_host_change_begin();
    start_music_host_stats(&st);
    CHECK(st.inChange && st.changes == 1 && !st.released && s_pauses == 1 && s_resumes == 0);
    pauseAt = log_last("pause");
    CHECK(pauseAt >= 0);
    c = change_screen();
    shownAt = clk_ms();
    start_screen_progress(c, START_SEG_PIPELINES, 0, 100, clk_ns());
    start_music_host_stats(&st);
    CHECK(st.workerRunning && !st.filterOn && st.padsOpen == 0);
    sym = look();
    CHECK(!sym.shown);               /* no symbol on a change's screen */
    CHECK(push_key(SDLK_M, 1) == 1); /* not taken: no filter */
    CHECK(SDL_PollEvent(&e) && e.type == SDL_EVENT_KEY_DOWN);
    drain();
    CHECK(advance_until(is_open, STEP_MS, 3000) >= 0.0);
    ms = opened_at_ms() - shownAt;
    printf("start_music_host: a change's stream opened %.0f ms after its screen's first draw\n",
           ms);
    CHECK(ms >= START_MUSIC_DELAY_MS && ms < START_MUSIC_DELAY_MS + STEP_MS);
    openAt = log_first("open", pauseAt);
    CHECK(openAt > pauseAt); /* the game's output paused before the change's sound */
    CHECK(s_out.ups == ups && s_out.downs == downs); /* SDL's audio as the game keeps it */
    start_music_host_stats(&st);
    CHECK(strncmp(st.lastStart, "Heal: ", 6) == 0);
    CHECK(advance_until(fade_up, STEP_MS, 2000) >= 0.0);
    /* a switch back: a second change's screen in the same session goes on */
    change_screen_close(c);
    c = change_screen();
    clk_step(100);
    CHECK(is_open() && s_out.opens == 1);
    /* the pipeline set's last step: the fade out, then the stream closed */
    start_screen_progress(c, START_SEG_PIPELINES, 100, 100, clk_ns());
    ms = advance_until(is_closed, 1, 2000);
    printf("start_music_host: the change's pipeline set done, the stream closed after %.0f ms\n",
           ms);
    CHECK(ms >= START_MUSIC_FADE_OUT_MS && ms <= FADE_CLOSE_MAX_MS);
    sync_worker(NULL); /* its stop line written */
    start_music_host_stats(&st);
    CHECK(strcmp(st.lastStop, "faded out: the change of graphics is ending") == 0);
    change_screen_close(c);
    start_music_host_change_end();
    start_music_host_stats(&st);
    CHECK(!st.inChange && st.released && s_resumes == 1);
    CHECK(log_last("resume") > log_last("close")); /* silent before the game's sound is back */
    CHECK(s_out.ups == ups && s_out.downs == downs);
    /* the ended worker joined (at the end or the next begin), its mount
       given back */
    sync_worker(NULL);
    start_music_host_change_begin();
    CHECK(s_mounts == mounts + 1 && s_unmounts == unmounts + 1);
    start_music_host_stats(&st);
    CHECK(st.changes == 2 && !st.workerRunning && s_pauses == 2);
    /* short: ended before the delay, nothing opened */
    c = change_screen();
    start_screen_progress(c, START_SEG_PIPELINES, 0, 100, clk_ns());
    clk_step((int)START_MUSIC_DELAY_MS / 2);
    CHECK(!is_open() && s_out.opens == 1);
    change_screen_close(c);
    start_music_host_change_end();
    CHECK(s_resumes == 2 && s_out.opens == 1);
    sync_worker(NULL);
    /* Off: silent all through, the game's output paused and resumed */
    s_setting = 0;
    start_music_host_change_begin();
    c = change_screen();
    start_screen_progress(c, START_SEG_PIPELINES, 0, 100, clk_ns());
    clk_step((int)START_MUSIC_DELAY_MS + 500);
    CHECK(!is_open() && s_out.opens == 1);
    change_screen_close(c);
    start_music_host_change_end();
    CHECK(s_pauses == 3 && s_resumes == 3);
    sync_worker(NULL);
    start_music_host_end(); /* the window's close: the last worker joined */
    start_music_host_stats(&st);
    CHECK(!st.workerRunning && s_out.ups == ups && s_out.downs == downs);
}

/* --- the finish sound and the volume ---------------------------------------------- */

/* the last put's peak against a level asked (advance_until's conditions) */
static int s_peakWant;

static int peak_reached(void)
{
    return peak_now() >= s_peakWant;
}

static int peak_under(void)
{
    return peak_now() <= s_peakWant;
}

/* the music at its level under a Master volume, Music at 100 % (the fake
   track's every sample is FULL) */
static int level_peak(double master)
{
    return (int)(FULL * START_MUSIC_LEVEL * master);
}

/* the finish sound's peak under a Master volume: START_GONG_PEAK of full
   scale times the music's level */
static int gong_peak(double master)
{
    return (int)(32767.0 * START_GONG_PEAK * START_MUSIC_LEVEL * master);
}

#define GONG_LEVEL_PEAK gong_peak(1.0)

/* a start, playing at its full level */
static void start_playing(void)
{
    install();
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    CHECK(advance_until(is_open, STEP_MS, 3000) >= 0.0);
    s_peakWant = level_peak(s_master) - 1;
    CHECK(advance_until(peak_reached, STEP_MS, 2000) >= 0.0);
}

/*   gong      the bar's finish (START_EVENT_GAME_NEXT) while the music
 *             plays, the fake disc with a finish sound: begun at the
 *             worker's next look, heard over the music's fade out (the
 *             put's peak above the music's level: the music at half and the
 *             gong's half on top); the game's sound start next
 *             (start_music_release_for_game) and the first frame cut
 *             nothing and wait for nothing (the stream still open, no
 *             queue dropped): the worker plays it to its end, closes its
 *             stream and ends on its own, every frame of it mixed and none
 *             held to full scale; joined at a later call, its mount given
 *             back, SDL's audio down
 *   gong alone the bar's finish before the music's delay has passed: the
 *             stream opened for the finish sound alone, over silence, at
 *             the volume's level
 *   gong off  the setting Off: the bank never read, nothing opened at the
 *             bar's finish; turned Off while it plays: none either
 *   no gong   a disc without the sound: one reason, the music as ever, the
 *             release as before (the cut)
 *   gong cut  the window closing while the finish sound plays: cut over
 *             START_MUSIC_CUT_MS, joined before the close returns */
static void test_gong(void)
{
    StartMusicHostStats st;
    const int want = gong_frames();
    const double gongMs = (double)want * 1000.0 / RATE;
    double t0, ms;
    int peak;

    CHECK(want > RATE / 2 && want < RATE);
    reset_all();
    s_disc = 1;
    s_gong = 1;
    start_playing();
    start_music_host_stats(&st);
    CHECK(st.gongLoaded == 1 && st.gongPlays == 0 && s_gongAsks == 1);
    start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 4, 4, clk_ns());
    t0 = clk_ms();
    /* heard: above the music's own level */
    s_peakWant = level_peak(1.0) + level_peak(1.0) / 8;
    ms = advance_until(peak_reached, 1, 500);
    printf("start_music_host: the finish sound in the puts %.0f ms after the bar's finish\n", ms);
    CHECK(ms >= 0.0 && ms <= START_GONG_DUCK_MS + 2 * CHUNK_MS);
    start_music_host_stats(&st);
    CHECK(st.gongPlays == 1 && st.gongSkipped == 0);
    /* the game's sound starts: nothing cut, nothing waited for */
    start_music_release_for_game();
    start_music_host_stats(&st);
    CHECK(st.released && st.tail && st.cutFrames == 0 && s_out.clears == 0 && is_open());
    CHECK(st.workerRunning && !st.filterOn);
    /* the first frame: the same */
    start_screen_note_hidden(start_screen_main());
    start_music_host_stats(&st);
    CHECK(st.tail && s_out.clears == 0 && is_open() && s_out.downs == 0);
    /* the music brought to half and the gong's half of full scale on top,
       both at the volume's level: no more than that */
    clk_step(100);
    SDL_LockMutex(s_out.m);
    peak = s_out.peakAll;
    SDL_UnlockMutex(s_out.m);
    CHECK(peak >= GONG_LEVEL_PEAK + level_peak(1.0) / 4 &&
          peak <= GONG_LEVEL_PEAK + level_peak(1.0) / 2 + 1);
    CHECK(advance_until(is_closed, 1, 3000) >= 0.0);
    ms = since_ms(t0);
    printf("start_music_host: the finish sound (%.0f ms) played out, the stream closed %.0f ms "
           "after the bar's finish\n",
           gongMs, ms);
    CHECK(ms >= gongMs && ms <= gongMs + START_GONG_DUCK_MS + START_MUSIC_QUEUE_MS + 2 * CHUNK_MS +
                                    START_MUSIC_DRAIN_SLACK_MS + 2.0);
    sync_worker(NULL);
    start_music_host_stats(&st);
    CHECK(st.workerDone && st.gongFrames == want && st.gongClipped == 0);
    CHECK(strcmp(st.lastStop, "faded out: the game's start is next") == 0 && st.stopLines == 1);
    CHECK(s_out.clears == 0 && s_out.closes == 1 && s_unmounts == 0);
    /* joined at a later call */
    start_music_release_for_game();
    start_music_host_stats(&st);
    CHECK(!st.workerRunning && !st.tail && s_unmounts == 1 && s_out.downs == 1);

    /* alone: the bar's finish before the delay has passed */
    reset_all();
    s_disc = 1;
    s_gong = 1;
    install();
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    clk_step(100);
    start_music_host_stats(&st);
    CHECK(st.gongLoaded == 1 && !is_open());
    start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 4, 4, clk_ns());
    CHECK(advance_until(is_open, 1, 100) >= 0.0);
    start_music_host_stats(&st);
    CHECK(strstr(st.lastStart, "opened for the finish sound alone") != NULL && st.gongPlays == 1);
    s_peakWant = GONG_LEVEL_PEAK - 2;
    CHECK(advance_until(peak_reached, 1, 200) >= 0.0);
    start_music_release_for_game();
    CHECK(advance_until(is_closed, 1, 3000) >= 0.0);
    sync_worker(NULL);
    start_music_host_stats(&st);
    SDL_LockMutex(s_out.m);
    peak = s_out.peakAll;
    SDL_UnlockMutex(s_out.m);
    /* over silence: the gong's half of full scale at the volume's level,
       no more */
    CHECK(peak >= GONG_LEVEL_PEAK - 2 && peak <= GONG_LEVEL_PEAK + 1);
    CHECK(st.gongFrames == want && st.gongClipped == 0 && st.playedS == 0.0);
    start_music_host_end();
    start_music_host_stats(&st);
    CHECK(!st.workerRunning && s_unmounts == 1);

    /* Off: nothing read, nothing opened */
    reset_all();
    s_disc = 1;
    s_gong = 1;
    s_setting = 0;
    install();
    start_screen_note_drawn(start_screen_main());
    (void)draw();
    clk_step((int)START_MUSIC_DELAY_MS + 200);
    start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 4, 4, clk_ns());
    clk_step(400);
    start_music_host_stats(&st);
    CHECK(st.gongLoaded == 0 && st.gongPlays == 0 && s_gongAsks == 0 && s_out.opens == 0);
    start_music_release_for_game();
    start_music_host_stats(&st);
    CHECK(!st.tail);
    sync_worker(NULL);
    start_screen_note_hidden(start_screen_main());

    /* turned Off while it plays, then the bar's finish: none */
    reset_all();
    s_disc = 1;
    s_gong = 1;
    start_playing();
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    CHECK(advance_until(is_closed, 1, 2000) >= 0.0);
    start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 4, 4, clk_ns());
    clk_step(400);
    start_music_host_stats(&st);
    CHECK(st.gongLoaded == 1 && st.gongPlays == 0 && s_out.opens == 1 && !is_open());
    start_music_release_for_game();
    start_music_host_stats(&st);
    CHECK(!st.tail);
    sync_worker(NULL);
    start_screen_note_hidden(start_screen_main());

    /* a disc without the sound: the music as ever, the release's cut */
    reset_all();
    s_disc = 1;
    s_gong = 0;
    start_playing();
    start_music_host_stats(&st);
    CHECK(st.gongLoaded == -1 && s_gongAsks == 1);
    start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 4, 4, clk_ns());
    clk_step(50);
    start_music_release_for_game();
    start_music_host_stats(&st);
    CHECK(!st.tail && st.gongPlays == 0);
    CHECK(advance_until(is_closed, 1, 200) >= 0.0);
    sync_worker(NULL);
    start_screen_note_hidden(start_screen_main());
    start_music_host_stats(&st);
    CHECK(!st.workerRunning && s_out.clears == 1);

    /* the window closing while the finish sound plays: cut, joined */
    reset_all();
    s_disc = 1;
    s_gong = 1;
    start_playing();
    start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 4, 4, clk_ns());
    clk_step(200);
    start_music_release_for_game();
    start_music_host_stats(&st);
    CHECK(st.tail && is_open());
    start_music_host_end();
    start_music_host_stats(&st);
    CHECK(!st.workerRunning && !is_open() && s_out.clears == 1 && s_unmounts == 1);
    CHECK(st.gongFrames > 0 && st.gongFrames < want);
}

/*   gong change the same at the end of "Changing the graphics": the change's
 *             end comes while the finish sound plays: the game's output
 *             resumed at once (before the stream's close), the sound played
 *             out; the next begin joins its worker */
static void test_gong_change(void)
{
    StartMusicHostStats st;
    StartScreen *c;
    const int want = gong_frames();
    int unmounts;

    reset_all();
    s_disc = 1;
    s_gong = 1;
    start_and_release();
    unmounts = s_unmounts;
    start_music_host_change_begin();
    c = change_screen();
    start_screen_progress(c, START_SEG_PIPELINES, 0, 100, clk_ns());
    CHECK(advance_until(is_open, STEP_MS, 3000) >= 0.0);
    s_peakWant = level_peak(1.0) - 1;
    CHECK(advance_until(peak_reached, STEP_MS, 2000) >= 0.0);
    start_screen_progress(c, START_SEG_PIPELINES, 100, 100, clk_ns());
    clk_step(50);
    start_music_host_stats(&st);
    CHECK(st.gongPlays == 1);
    change_screen_close(c);
    start_music_host_change_end();
    start_music_host_stats(&st);
    CHECK(!st.inChange && st.released && st.tail && s_resumes == 1 && is_open());
    CHECK(s_out.clears == 0 && log_last("resume") > log_last("open") &&
          log_last("close") < log_last("open"));
    CHECK(advance_until(is_closed, 1, 3000) >= 0.0);
    sync_worker(NULL);
    start_music_host_stats(&st);
    CHECK(st.workerDone && st.gongFrames == want && st.gongClipped == 0 && s_out.clears == 0);
    CHECK(strcmp(st.lastStop, "faded out: the change of graphics is ending") == 0);
    CHECK(log_last("close") > log_last("resume"));
    /* the next change joins it and plays its own */
    start_music_host_change_begin();
    CHECK(s_unmounts == unmounts + 1 && s_pauses == 2);
    c = change_screen();
    start_screen_progress(c, START_SEG_PIPELINES, 0, 100, clk_ns());
    CHECK(advance_until(is_open, STEP_MS, 3000) >= 0.0);
    start_screen_progress(c, START_SEG_PIPELINES, 100, 100, clk_ns());
    clk_step(50);
    start_music_host_stats(&st);
    CHECK(st.gongPlays == 2);
    change_screen_close(c);
    start_music_host_change_end();
    CHECK(s_resumes == 2);
    start_music_host_end(); /* the window's close: cut and joined */
    start_music_host_stats(&st);
    CHECK(!st.workerRunning && !is_open());
}

/* x of the level bar's tenth k: its place along the bar's inside */
static float tenth_x(int k)
{
    const int t = start_volume_line_px(&s_L.volume);

    return (float)(s_L.volume.x + t) + (float)k * (float)(s_L.volume.w - 2 * t) / 10.0f;
}

/*   volume    the level bar is the game's Master volume: the config's value
 *             shown and played under (the level in the start line), Right
 *             and Left (the arrow keys, a gamepad's D-pad) a tenth each as
 *             the Options row steps, taken with their releases, stopping
 *             at 0 and 100 %; a click on the bar sets the tenth under it, a
 *             drag with the button held follows, the release taken and a
 *             move after it left; a finger likewise; the music's level
 *             follows within the queue, a quarter of full scale at 100 %
 *             and no further, silent at 0; the volume handed to the program
 *             (written and put in force for the game) once at the next main
 *             thread call, the music's setting never written by it; a
 *             change while Off leaves the music Off; a key with Ctrl held,
 *             a click left of the bar and anything after the release are
 *             left alone
 *   gong      under a Master volume of 50 %: the music and the finish
 *             sound at half, their sum within the music's level
 *   change    a change of graphics plays under the Master volume the
 *             config has then (Options moved it since the start), shows no
 *             level bar and takes no key */
static void test_volume(void)
{
    StartMusicHostStats st;
    StartSymbol sym;
    StartScreen *c;
    float y;
    int peak, i;
    SDL_Event e;

    reset_all();
    s_disc = 1;
    s_master = 0.6;
    start_playing();
    start_music_host_stats(&st);
    CHECK(st.volume == 600 &&
          strstr(st.lastStart, "level 15.0 % of full scale (25 % of it at Master 60 % and "
                               "Music 100 %)") != NULL);
    sym = look();
    CHECK(sym.shown && sym.hasVolume && sym.volume == 600);
    CHECK(s_L.volumeHit.w > 0 && s_L.volumeHit.x + s_L.volumeHit.w <= s_L.symbolHit.x);
    y = (float)s_L.volume.y + (float)s_L.volume.h / 2.0f;

    /* Right: taken with its release, shown at once, heard within the queue */
    CHECK(push_key(SDLK_RIGHT, 1) == 0);
    CHECK(push_key(SDLK_RIGHT, 0) == 0);
    CHECK(look().volume == 700);
    s_peakWant = level_peak(0.7) - 1;
    CHECK(advance_until(peak_reached, 1, START_MUSIC_QUEUE_MS + 2 * CHUNK_MS) >= 0.0);
    CHECK(s_masterSaves == 0); /* no main thread call yet */
    (void)draw();
    CHECK(s_masterSaves == 1 && s_masterSaved == 0.7);
    start_music_host_stats(&st);
    CHECK(st.volume == 700 && st.volumeChanges == 1 && st.volumeSaves == 1 && st.toggles == 0);
    /* a gamepad's Left, then its other buttons still toggle */
    CHECK(push_pad_button(SDL_GAMEPAD_BUTTON_DPAD_LEFT, 1) == 0);
    CHECK(push_pad_button(SDL_GAMEPAD_BUTTON_DPAD_LEFT, 0) == 0);
    CHECK(look().volume == 600 && look().on);
    CHECK(push_pad_button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 1) == 0);
    CHECK(push_pad_button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 0) == 0);
    CHECK(look().volume == 700);
    /* a click at the bar's right end: 100 %; a drag to its second tenth */
    CHECK(push_mouse(tenth_x(10), y, 1) == 0);
    CHECK(look().volume == 1000 && look().on);
    s_peakWant = level_peak(1.0) - 1;
    CHECK(advance_until(peak_reached, 1, START_MUSIC_QUEUE_MS + 2 * CHUNK_MS) >= 0.0);
    clk_step(100);
    SDL_LockMutex(s_out.m);
    peak = s_out.peakAll;
    SDL_UnlockMutex(s_out.m);
    /* a quarter of the track's full scale, no further: the level every
       release has played at */
    CHECK(peak == level_peak(1.0));
    CHECK(push_motion(tenth_x(2), y + 500.0f) ==
          0); /* the drag follows across, whatever its height */
    CHECK(look().volume == 200);
    CHECK(push_mouse(tenth_x(2), y, 0) == 0);
    CHECK(push_motion(tenth_x(6), y) == 1); /* no button held: left alone */
    CHECK(SDL_PollEvent(&e) && e.type == SDL_EVENT_MOUSE_MOTION);
    drain();
    CHECK(look().volume == 200);
    s_peakWant = level_peak(0.2) + 1;
    CHECK(advance_until(peak_under, 1, START_MUSIC_QUEUE_MS + 2 * CHUNK_MS) >= 0.0);
    /* a finger on the sixth tenth, moved to the third, lifted */
    CHECK(push_finger(SDL_EVENT_FINGER_DOWN, tenth_x(6), y) == 0);
    CHECK(look().volume == 600);
    CHECK(push_finger(SDL_EVENT_FINGER_MOTION, tenth_x(3), y) == 0);
    CHECK(look().volume == 300);
    CHECK(push_finger(SDL_EVENT_FINGER_UP, tenth_x(3), y) == 0);
    CHECK(push_finger(SDL_EVENT_FINGER_MOTION, tenth_x(10), y) == 1);
    drain();
    CHECK(look().volume == 300);
    /* Left stops at 0 (the music silent, the symbol still On), Right at
       100 %; the keys are taken all the same */
    for (i = 0; i < 5; i++) {
        CHECK(push_key(SDLK_LEFT, 1) == 0);
        CHECK(push_key(SDLK_LEFT, 0) == 0);
    }
    sym = look();
    CHECK(sym.volume == 0 && sym.hasVolume && sym.on);
    s_peakWant = 0;
    CHECK(advance_until(peak_under, 1, START_MUSIC_QUEUE_MS + 2 * CHUNK_MS) >= 0.0);
    (void)draw();
    CHECK(s_masterSaved == 0.0);
    for (i = 0; i < 13; i++) {
        CHECK(push_key(SDLK_RIGHT, 1) == 0);
        CHECK(push_key(SDLK_RIGHT, 0) == 0);
    }
    CHECK(look().volume == 1000);
    (void)draw();
    CHECK(s_masterSaved == 1.0 && s_saves == 0);
    /* left alone: Right with Ctrl held, a click left of the bar's place */
    CHECK(push_key_mod(SDLK_RIGHT, SDL_KMOD_LCTRL, 1) == 1);
    CHECK(push_mouse((float)s_L.volumeHit.x - 3.0f, y, 1) == 1);
    CHECK(push_mouse((float)s_L.volumeHit.x - 3.0f, y, 0) == 1);
    drain();
    /* Off, then a change of the volume: the game's volume moves, the music
       stays Off (its own setting is the symbol's alone) */
    CHECK(push_key(SDLK_M, 1) == 0);
    CHECK(push_key(SDLK_M, 0) == 0);
    sym = look();
    CHECK(!sym.on && sym.hasVolume && sym.volume == 1000);
    CHECK(advance_until(is_closed, 1, 2000) >= 0.0);
    CHECK(push_key(SDLK_LEFT, 1) == 0);
    CHECK(push_key(SDLK_LEFT, 0) == 0);
    sym = look();
    CHECK(!sym.on && sym.volume == 900);
    clk_step(200);
    CHECK(!is_open());
    (void)draw();
    CHECK(s_saved == 0 && s_saves == 1 && s_masterSaved == 0.9);
    start_music_host_stats(&st);
    CHECK(!st.on && st.volume == 900 && st.toggles == 1);
    /* after the release: left alone */
    start_music_release_for_game();
    CHECK(push_key(SDLK_RIGHT, 1) == 1);
    CHECK(push_mouse(tenth_x(10), y, 1) == 1);
    drain();
    CHECK(look().volume == 900 || !look().shown);
    CHECK(s_masterSaved == 0.9);
    sync_worker(NULL);
    start_screen_note_hidden(start_screen_main());
    start_music_host_stats(&st);
    CHECK(!st.workerRunning);

    /* the finish sound under a Master volume of 50 %: with the music, never
       past the music's level */
    reset_all();
    s_disc = 1;
    s_gong = 1;
    s_master = 0.5;
    start_playing();
    start_screen_progress(start_screen_main(), START_SEG_PIPELINES, 4, 4, clk_ns());
    start_music_release_for_game();
    CHECK(advance_until(is_closed, 1, 3000) >= 0.0);
    sync_worker(NULL);
    start_music_host_stats(&st);
    SDL_LockMutex(s_out.m);
    peak = s_out.peakAll;
    SDL_UnlockMutex(s_out.m);
    CHECK(st.gongPlays == 1 && st.gongClipped == 0 && st.volume == 500);
    /* the music's half and the gong's half of full scale, both at the
       music's level under that Master volume */
    CHECK(peak >= gong_peak(0.5) + level_peak(0.5) / 4 &&
          peak <= gong_peak(0.5) + level_peak(0.5) / 2 + 1);
    start_screen_note_hidden(start_screen_main());
    start_music_host_end();

    /* a change of graphics after Options moved the Master volume to 40 %:
       played under it, no level bar, the keys left to the game */
    reset_all();
    s_disc = 1;
    start_and_release();
    s_master = 0.4;
    start_music_host_change_begin();
    c = change_screen();
    start_screen_progress(c, START_SEG_PIPELINES, 0, 100, clk_ns());
    CHECK(advance_until(is_open, STEP_MS, 3000) >= 0.0);
    s_peakWant = level_peak(0.4) - 1;
    CHECK(advance_until(peak_reached, STEP_MS, 2000) >= 0.0);
    clk_step(100);
    CHECK(peak_now() >= level_peak(0.4) - 1 && peak_now() <= level_peak(0.4) + 1);
    start_music_host_stats(&st);
    CHECK(st.volume == 400 && st.inChange && s_master == 0.4 && s_masterSaves == 0);
    CHECK(strstr(st.lastStart, "at Master 40 % and Music 100 %") != NULL);
    CHECK(!look().shown && !look().hasVolume);
    CHECK(push_key(SDLK_RIGHT, 1) == 1);
    drain();
    start_music_host_stats(&st);
    CHECK(st.volume == 400 && st.volumeChanges == 0);
    start_screen_progress(c, START_SEG_PIPELINES, 100, 100, clk_ns());
    change_screen_close(c);
    start_music_host_change_end();
    CHECK(s_resumes == 1 && s_masterSaves == 0);
    start_music_host_end();
    start_music_host_stats(&st);
    CHECK(!st.workerRunning && !is_open());
}

int main(void)
{
    const char *slow = SDL_getenv("ICO_TEST_SLOW_MS");

    if (!SDL_Init(SDL_INIT_EVENTS)) {
        printf("start_music_host: SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    s_out.m = SDL_CreateMutex();
    s_openCv = SDL_CreateCondition();
    s_clk.m = SDL_CreateMutex();
    s_clk.cv = SDL_CreateCondition();
    s_clk.mainId = SDL_GetCurrentThreadID();
    s_clk.ns = 10000000000ull; /* not 0: the toggle's time 0 is "none" */
    s_clk.slowMs = slow != NULL ? atoi(slow) : 0;
    if (s_clk.slowMs > 0) {
        printf("start_music_host: the fake device slow by the machine's clock (its open %d ms, "
               "each put 1 ms): the same outcomes wanted\n",
               s_clk.slowMs);
    }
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
    test_change_display();
    test_change();
    test_gong();
    test_gong_change();
    test_volume();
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
