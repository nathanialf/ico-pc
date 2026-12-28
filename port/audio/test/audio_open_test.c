/*
 * port/audio/test/audio_open_test.c
 *
 * The start's device open (out_sdl.c, "the open"; audio_host.c
 * ico_audio_host_init, open_adopt, open_step) with the device open replaced
 * by a fake on the open's own thread (out_sdl.c open_hook): a device-less
 * SDL stream, handed back when the test opens its gate, or NULL (a device
 * that fails).  SDL's audio subsystem runs on the dummy driver, so no
 * device is touched.  The waits are shortened (the start's 2 s to 200 ms,
 * the shutdown's 2 s to 300 ms) so the test runs in about a second.
 *
 *   - opens at once: adopted inside the init, on the device's clock; the
 *     next vsync renders nothing (the SPU2's time stands), a device's take
 *     renders through the callback;
 *   - opens after five vsyncs: the init returns after the wait on the
 *     game's clock ("the device is opening", no stream, no callback, the
 *     Settings menu's move refused), each vsync renders its frames; once
 *     the fake returns, the next vsync adopts it before it renders: the
 *     device's clock, the watchdog's vsync reset to that vsync, nothing
 *     rendered on it;
 *   - opened again with a longer period (out_sdl.c, the lead steps) on the
 *     dummy driver itself, not the fake: the callback fades out, each vsync
 *     renders while the device closes and opens on its thread and none
 *     after; the device's period is the longer one, the lead the same; a
 *     move from Settings gives it its own period again; an open that fails
 *     twice, or does not return in its time, ends with the device's own
 *     period and its callbacks, never on the game's clock;
 *   - the fall-back to the game's clock ends a stream's faster pitch;
 *   - fails at once and fails late: the game's clock, "no device", SDL's
 *     audio closed again;
 *   - never opens: 1201 vsyncs at 60 Hz on the game's clock write the
 *     still-waiting line twice (every 10 s of vsyncs); the shutdown returns
 *     after its bound, the thread left behind (ico_audio_sdl_open_left, so
 *     the window's exit leaves SDL's audio up; 0 after an open that
 *     returned), which closes and frees what it opens once the gate
 *     opens.
 *
 * Every check is a state, a count or the SPU2's time, except the
 * shutdown's bound (between 300 ms and 300 ms plus 2 s).
 */
#define OPEN_WAIT_MS 200
#define OPEN_CLOSE_WAIT_MS 300
#define LEAD_OPEN_WAIT_MS 200
#define LEAD_RETRY_MS 20

#include "../out_sdl.c"

#include "../audio_host.c"

#include "../../test/ico_check.h"
#include "../spu2.h"
#include "../spu2_sd.h"

#define HZ 60

static int gate;      /* 1: the fake open returns */
static int fake_fail; /* 1: it returns no stream */
static int hook_calls;
static int16_t take[PULL_MIN_FRAMES * CHANNELS];

static SDL_AudioStream *fake_open(SDL_AudioDeviceID *named)
{
    const SDL_AudioSpec spec = {SDL_AUDIO_S16LE, CHANNELS, RATE};

    __atomic_fetch_add(&hook_calls, 1, __ATOMIC_RELAXED);
    while (!__atomic_load_n(&gate, __ATOMIC_ACQUIRE)) {
        SDL_Delay(1);
    }
    *named = 0;
    if (__atomic_load_n(&fake_fail, __ATOMIC_ACQUIRE)) {
        SDL_SetError("the fake device refused");
        return NULL;
    }
    return SDL_CreateAudioStream(&spec, &spec);
}

/* a fresh start of the audio host with the fake's gate and outcome */
static void start(int open_now, int fail)
{
    __atomic_store_n(&fake_fail, fail, __ATOMIC_RELEASE);
    __atomic_store_n(&gate, open_now, __ATOMIC_RELEASE);
    started = 0; /* audio_host.c: once a run */
    ico_audio_host_init();
}

static void open_gate(void)
{
    __atomic_store_n(&gate, 1, __ATOMIC_RELEASE);
}

/* one vsync; the SPU2's frames it rendered */
static uint64_t vsync(void)
{
    const uint64_t t0 = spu2_time();

    ico_audio_host_vsync(HZ);
    return spu2_time() - t0;
}

/* a device's take of one period through the callback; the SPU2's frames
   it rendered */
static uint64_t device_take(void)
{
    const uint64_t t0 = spu2_time();
    const int got = SDL_GetAudioStreamData(stream, take, (int)sizeof(take));

    CHECK(got == (int)sizeof(take), "the take got %d bytes", got);
    return spu2_time() - t0;
}

static void check_closed(const char *what)
{
    CHECK(stream == NULL && pull_render == NULL && !subsystem && !audio_up &&
              !ico_audio_sdl_open_pending() && !sdl_open && !open_pending,
          "%s: still open (stream %p, render %d, subsystem %d, up %d, job %d, sdl_open %d, "
          "pending %d)",
          what, (void *)stream, pull_render != NULL, subsystem, audio_up,
          ico_audio_sdl_open_pending(), sdl_open, open_pending);
}

static void test_opens_at_once(void)
{
    const int calls0 = hook_calls;
    uint64_t n;

    start(1, 0);
    CHECK(hook_calls - calls0 == 1, "the open ran %d times", hook_calls - calls0);
    CHECK(open_mode == ICO_AUDIO_MODE_PULL,
          "the init picked mode %d (\"%s\"): the environment asks for the game's clock", open_mode,
          open_why);
    CHECK(!open_pending && sdl_open && mode == ICO_AUDIO_MODE_PULL,
          "at once: pending %d, open %d, mode %d (\"%s\")", open_pending, sdl_open, mode, mode_why);
    CHECK(stream != NULL && pull_render == device_render && subsystem,
          "at once: the stream or its callback missing");
    CHECK_STR(ico_audio_mode_text(), "audio on the device's clock");
    n = vsync();
    CHECK(n == 0, "the vsync rendered %llu frames on the device's clock", (unsigned long long)n);
    CHECK(pull_seen_vsync == vsync_index - 1, "the watchdog's vsync %u at vsync %u",
          pull_seen_vsync, vsync_index - 1);
    n = device_take();
    CHECK(n >= PULL_MIN_FRAMES, "the device's take rendered %llu frames", (unsigned long long)n);
    ico_audio_host_shutdown();
    check_closed("at once");
    CHECK(!ico_audio_sdl_open_left(), "at once: an open's thread reported left at the exit");
}

static void test_opens_late(void)
{
    unsigned int v;
    uint64_t n;
    int i;

    start(0, 0);
    CHECK(open_pending && !sdl_open && mode == ICO_AUDIO_MODE_SYNC &&
              strcmp(mode_why, "the device is opening") == 0,
          "late: pending %d, open %d, mode %d (\"%s\")", open_pending, sdl_open, mode, mode_why);
    CHECK(stream == NULL && pull_render == NULL && !subsystem,
          "late: a stream or a callback before the adoption");
    CHECK(ico_audio_sdl_open_pending(), "late: no open under way");
    CHECK_STR(ico_audio_mode_text(), "audio on the game's clock (the device is opening)");
    CHECK(ico_audio_sdl_reopen("") == -1, "the move was not refused while opening");
    {
        char names[2][ICO_AUDIO_DEVICE_NAME_MAX];

        CHECK(ico_audio_sdl_devices(names, 2) == 0, "devices listed while opening");
    }
    for (i = 0; i < 5; i++) {
        const int want = ico_audio_host_frames(HZ, vsync_index);

        n = vsync();
        CHECK(n == (uint64_t)want, "vsync %d while opening rendered %llu frames, want %d", i,
              (unsigned long long)n, want);
        CHECK(open_pending && mode == ICO_AUDIO_MODE_SYNC, "vsync %d: adopted early", i);
        /* a faster game's further steps (ico_audio_host_skip_vsync): no
           frame, and the next vsync's count goes on where it was */
        {
            const unsigned at = vsync_index;

            ico_audio_host_skip_vsync(1);
            CHECK(vsync() == 0 && vsync() == 0 && vsync_index == at,
                  "vsync %d: a further step gave the audio a vsync", i);
            ico_audio_host_skip_vsync(0);
        }
    }
    open_gate();
    CHECK(ico_audio_sdl_open_wait_ms(5000), "the fake open did not return");
    CHECK(open_pending && stream == NULL, "adopted before a vsync");
    v = vsync_index;
    n = vsync();
    CHECK(!open_pending && sdl_open && mode == ICO_AUDIO_MODE_PULL,
          "after the adoption: pending %d, open %d, mode %d (\"%s\")", open_pending, sdl_open, mode,
          mode_why);
    CHECK(pull_seen_vsync == v, "the watchdog's vsync %u, want %u", pull_seen_vsync, v);
    CHECK(n == 0, "the adopting vsync rendered %llu frames", (unsigned long long)n);
    CHECK(stream != NULL && pull_render == device_render, "no callback after the adoption");
    n = device_take();
    CHECK(n >= PULL_MIN_FRAMES, "the take after the adoption rendered %llu frames",
          (unsigned long long)n);
    ico_audio_host_shutdown();
    check_closed("late");
}

/* the lead steps' opens on the dummy driver: the first `bad` fail, or the
   first does not return until the gate opens */
static int bad, hangs;

static SDL_AudioStream *lead_fake(SDL_AudioDeviceID *named)
{
    const SDL_AudioSpec spec = {SDL_AUDIO_S16LE, CHANNELS, RATE};

    *named = 0;
    if (__atomic_exchange_n(&hangs, 0, __ATOMIC_ACQ_REL)) {
        while (!__atomic_load_n(&gate, __ATOMIC_ACQUIRE)) {
            SDL_Delay(1);
        }
        return NULL;
    }
    if (__atomic_load_n(&bad, __ATOMIC_ACQUIRE) > 0) {
        __atomic_fetch_sub(&bad, 1, __ATOMIC_ACQ_REL);
        SDL_SetError("the device went");
        return NULL;
    }
    return SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
}

/* The device opened, then a step to 50 ms begun whose open is lead_fake's;
   run until it is over; `film`: the step a film's start makes from 100 ms */
static void lead_run(const char *what, int film)
{
    const Uint64 limit = SDL_GetTicks() + 20000;
    unsigned long before;

    open_hook = NULL; /* the start's own open: SDL's */
    start(0, 0);
    open_hook = lead_fake;
    ico_audio_sdl_film(film);
    lead.l.size = lead.film_from = film ? ICO_LEAD_SIZES - 1 : 0;
    lead.want = 3;
    lead.phase = LEAD_LEAVES;
    lead.from_ns = SDL_GetTicksNS();
    P_STORE(P.leave, 1);
    while (lead.phase != LEAD_IDLE && SDL_GetTicks() < limit) {
        vsync();
        CHECK(mode == ICO_AUDIO_MODE_PULL, "%s: fell back while it still tried", what);
        SDL_Delay(5);
    }
    CHECK(stream != NULL && period_ns == 10000000u && longer_frames == 0,
          "%s: no sound at the device's own period (%.1f ms)", what, (double)period_ns / 1e6);
    CHECK(lead.l.size == 0 && lead.l.off, "%s: it would try again", what);
    /* and it plays: the device asks */
    before = (unsigned long)P_LOAD(P.callbacks);
    while (P_LOAD(P.callbacks) < before + 3 && SDL_GetTicks() < limit) {
        vsync();
        SDL_Delay(5);
    }
    CHECK(P_LOAD(P.callbacks) >= before + 3, "%s: the device does not ask", what);
}

/* the open left behind has returned */
static void stray_returns(void)
{
    int i;

    open_gate();
    for (i = 0; i < 5000 && __atomic_load_n(&open_threads_out, __ATOMIC_ACQUIRE) != open_threads_in;
         i++) {
        SDL_Delay(1);
    }
}

/* A move from Settings while a step's open hangs: refused, then and once the
   device plays again; done when that open has returned. */
static void test_move_while_hung(void)
{
    const Uint64 limit = SDL_GetTicks() + 20000;
    SDL_AudioStream *was;
    int got;

    open_hook = NULL;
    start(0, 0);
    open_hook = lead_fake;
    __atomic_store_n(&hangs, 1, __ATOMIC_RELEASE);
    lead.want = 3;
    lead.phase = LEAD_LEAVES;
    lead.from_ns = SDL_GetTicksNS();
    P_STORE(P.leave, 1);
    while (lead.phase == LEAD_LEAVES && SDL_GetTicks() < limit) {
        vsync();
        SDL_Delay(5);
    }
    got = ico_audio_sdl_reopen("");
    CHECK(got == -1 && lead.phase == LEAD_OPENS && ico_audio_sdl_active(),
          "a move beside the hung open: %d, phase %d", got, lead.phase);
    while (lead.phase != LEAD_IDLE && SDL_GetTicks() < limit) {
        vsync();
        SDL_Delay(5);
    }
    was = stream;
    got = ico_audio_sdl_reopen("");
    CHECK(got == -1 && stream == was && was != NULL,
          "a move with the hung open left behind: %d, the stream %s", got,
          stream == was ? "kept" : "changed");
    stray_returns();
    got = ico_audio_sdl_reopen("");
    CHECK(got == 0 && stream != NULL, "no move after the open returned: %d", got);
    ico_audio_host_shutdown();
    open_hook = fake_open;
}

static void test_longer_fails(void)
{
    const int out0 = __atomic_load_n(&open_threads_out, __ATOMIC_ACQUIRE);
    int i;

    __atomic_store_n(&bad, 2, __ATOMIC_RELEASE);
    lead_run("fails twice", 0);
    ico_audio_host_shutdown();
    check_closed("fails twice");
    CHECK(!ico_audio_sdl_open_left(), "fails twice: a thread reported left");

    /* at a film's start: the long period is not tried after the film */
    __atomic_store_n(&bad, 1, __ATOMIC_RELEASE);
    lead_run("fails in a film", 1);
    ico_audio_sdl_film(0);
    for (i = 0; i < 5; i++) {
        vsync();
        CHECK(lead.phase == LEAD_IDLE, "after the film: phase %d, size %d asked", lead.phase,
              lead.want);
    }
    ico_audio_host_shutdown();

    __atomic_store_n(&hangs, 1, __ATOMIC_RELEASE);
    lead_run("hangs", 0);
    /* the fall-back opens nothing beside it */
    CHECK(ico_audio_sdl_fall_back() == -1 && stream == NULL, "the fall-back opened a device");
    /* the thread left behind returns before the close: SDL's audio may end */
    stray_returns();
    CHECK(__atomic_load_n(&open_threads_out, __ATOMIC_ACQUIRE) > out0, "no thread returned");
    ico_audio_host_shutdown();
    CHECK(!ico_audio_sdl_open_left(), "hangs: a thread reported left after it returned");
    open_hook = fake_open;
}

/* The fall-back to the game's clock with a stream's voice playing faster:
   its own pitch from there. */
static void test_fall_back_pitch(void)
{
    static int16_t out2[2 * 2800];
    uint8_t *b = spu2_ram() + 0x40000;
    uint32_t at;
    int i;

    open_hook = NULL;
    start(1, 0);
    ico_audio_lock();
    memset(b, 0, 512 * 16);
    b[1] = 4;
    spu2_sd_set_param(SPU2_SD_VPARAM_PITCH | SPU2_SD_VOICE(0, 3), 0x1000);
    spu2_sd_set_param(SPU2_SD_VPARAM_ADSR1 | SPU2_SD_VOICE(0, 3), 0x00FF);
    spu2_sd_set_param(SPU2_SD_VPARAM_ADSR2 | SPU2_SD_VOICE(0, 3), 0x1FC0);
    spu2_sd_set_addr(SPU2_SD_VADDR_SSA | SPU2_SD_VOICE(0, 3), 0x40000);
    spu2_sd_set_switch(SPU2_SD_SWITCH_KON | 0, 1u << 3);
    spu2_voice_faster(0, 3, 255);
    ico_audio_unlock();
    pull_fall_back(NULL, 400);
    CHECK(mode == ICO_AUDIO_MODE_SYNC && longer_frames == 0, "no fall-back");
    spu2_render(out2, 280);
    at = spu2_sd_get_addr(SPU2_SD_VADDR_NAX | SPU2_SD_VOICE(0, 3));
    spu2_render(out2, 2800);
    i = (int)(spu2_sd_get_addr(SPU2_SD_VADDR_NAX | SPU2_SD_VOICE(0, 3)) - at) / 16;
    CHECK(i == 100, "%d blocks played in the time of 100", i);
    spu2_sd_set_switch(SPU2_SD_SWITCH_KOFF | 0, 1u << 3);
    ico_audio_host_shutdown();
    open_hook = fake_open;
}

static void test_longer_period(void)
{
    const Uint64 limit = SDL_GetTicks() + 20000;
    uint64_t t0, game0;
    int lead0, i;

    open_hook = NULL;
    start(1, 0);
    CHECK(mode == ICO_AUDIO_MODE_PULL && period_ns == 10000000u, "the dummy device: %.1f ms",
          (double)period_ns / 1e6);
    lead0 = lead_frames;
    lead.want = 3; /* as ico_lead_look asks for it */
    lead.phase = LEAD_LEAVES;
    lead.from_ns = SDL_GetTicksNS();
    P_STORE(P.leave, 1);
    while (lead.phase == LEAD_LEAVES && SDL_GetTicks() < limit) {
        vsync();
        SDL_Delay(5);
    }
    CHECK(P_LOAD(P.left_ns) != 0, "no callback faded out");
    CHECK(ico_audio_sdl_active(), "the output counts as gone while it opens again");
    /* the SPU2 goes on with the game (this thread alone, no callback) */
    if (lead.phase == LEAD_OPENS) {
        t0 = spu2_time();
        game0 = pull_game_seen;
        i = pull_ahead;
        ico_audio_sdl_game_step(4800);
        CHECK(lead.phase != LEAD_OPENS || spu2_time() - t0 == game_frames - game0 - (uint64_t)i,
              "%llu frames rendered for the game's %llu, %d ahead",
              (unsigned long long)(spu2_time() - t0), (unsigned long long)(game_frames - game0), i);
    }
    while (lead.phase != LEAD_IDLE && SDL_GetTicks() < limit) {
        vsync();
        SDL_Delay(5);
    }
    CHECK(mode == ICO_AUDIO_MODE_PULL && stream != NULL && lead.l.size == 3 && !lead.l.off,
          "not open again: mode %d, size %d", mode, lead.l.size);
    CHECK(period_ns == 50000000u && lead_frames == lead0 && longer_frames == 2400 - lead0,
          "%.1f ms a callback, %d frames kept ahead, %d longer", (double)period_ns / 1e6,
          lead_frames, longer_frames);
    CHECK(ico_audio_sdl_reopen("") == 0 && period_ns == 10000000u && longer_frames == 0,
          "after a move %.1f ms a callback", (double)period_ns / 1e6);
    ico_audio_host_shutdown();
    check_closed("a longer period");
    open_hook = fake_open;
}

static void test_fails(void)
{
    uint64_t n;

    start(1, 1);
    CHECK(!open_pending && !sdl_open && mode == ICO_AUDIO_MODE_SYNC &&
              strcmp(mode_why, "no device") == 0,
          "fails: pending %d, open %d, mode %d (\"%s\")", open_pending, sdl_open, mode, mode_why);
    CHECK_STR(ico_audio_mode_text(), "audio on the game's clock (no device)");
    check_closed("fails");
    n = vsync();
    CHECK(n > 0, "no render on the game's clock after a failed open");
    ico_audio_host_shutdown();

    /* failing after the wait: the game's clock all along */
    start(0, 1);
    CHECK(open_pending && mode == ICO_AUDIO_MODE_SYNC, "fails late: not pending");
    vsync();
    open_gate();
    CHECK(ico_audio_sdl_open_wait_ms(5000), "the failing open did not return");
    n = vsync();
    CHECK(!open_pending && !sdl_open && mode == ICO_AUDIO_MODE_SYNC &&
              strcmp(mode_why, "no device") == 0 && n > 0,
          "fails late: pending %d, open %d, mode %d (\"%s\"), %llu frames", open_pending, sdl_open,
          mode, mode_why, (unsigned long long)n);
    check_closed("fails late");
    ico_audio_host_shutdown();
}

static void test_never_opens(void)
{
    const int out0 = __atomic_load_n(&open_threads_out, __ATOMIC_ACQUIRE);
    uint64_t rendered = 0, want = 0;
    Uint64 t0, ms;
    int i;

    start(0, 0);
    for (i = 0; i < 20 * HZ + 1; i++) {
        want += (uint64_t)ico_audio_host_frames(HZ, vsync_index);
        rendered += vsync();
    }
    CHECK(open_lines == 2, "%u still-waiting lines in 20 s of vsyncs, want 2", open_lines);
    CHECK(rendered == want, "%llu frames rendered while waiting, want %llu",
          (unsigned long long)rendered, (unsigned long long)want);
    CHECK(open_pending && mode == ICO_AUDIO_MODE_SYNC && stream == NULL, "never: adopted");
    t0 = SDL_GetTicks();
    ico_audio_host_shutdown();
    ms = SDL_GetTicks() - t0;
    CHECK(ms + 10 >= OPEN_CLOSE_WAIT_MS && ms < OPEN_CLOSE_WAIT_MS + 2000,
          "the shutdown took %llu ms (bound %d ms)", (unsigned long long)ms, OPEN_CLOSE_WAIT_MS);
    check_closed("never");
    /* the window's exit then keeps SDL's audio up (window_host.c
       ico_window_close: no SDL_Quit under the thread) */
    CHECK(ico_audio_sdl_open_left(), "never: the thread left behind not reported");
    /* the thread left behind closes what it opens and frees its job */
    open_gate();
    for (i = 0; i < 5000 && __atomic_load_n(&open_threads_out, __ATOMIC_ACQUIRE) == out0; i++) {
        SDL_Delay(1);
    }
    CHECK(__atomic_load_n(&open_threads_out, __ATOMIC_ACQUIRE) == out0 + 1,
          "the thread left behind did not return");
}

int main(void)
{
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    if (!SDL_Init(0)) {
        fprintf(stderr, "audio_open_test: SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    open_hook = fake_open;
    ico_audio_set_volume(1.0);

    test_opens_at_once();
    test_opens_late();
    test_longer_period();
    test_longer_fails();
    test_move_while_hung();
    test_fall_back_pitch();
    test_fails();
    test_never_opens();

    SDL_Quit();
    return ico_check_summary("audio_open_test");
}
