/*
 * port/audio/test/audio_follow_test.c
 *
 * The streamed sound (the ADPCM streams of the scenes and the music) stays
 * with the game when the output device is served late (stream_follow.h), on
 * out_sdl.c's pull path over the real render (audio_host.c device_render),
 * sequencer, driver and SPU2, in simulated time: one thread, SDL's clock
 * replaced by a counter, a device that asks for 480 frames every 10 ms
 * except where a script says it was not served, and a game that steps its
 * vsyncs in fours, 15 pictures a second.
 *
 * The stream is made here.  Every ADPCM block carries its own number, so
 * the block a voice plays, read back from the SPU2's RAM at the voice's
 * address, is the stream's position, and a block played from a half of the
 * ring that was not filled yet shows as a wrong number.
 *
 *   - late, on a device that takes no longer period: 80 s with a 30 ms hole every 400 ms (about 6 s in all), one
 *     hole of 200 ms and one stall of the game of 150 ms: the stream is
 *     never more than 150 ms from the game's time (180 ms in the second
 *     after the stall, wherever it falls), both channels play the
 *     same block, no block comes twice or out of order, and a looping
 *     effect beside it moves by exactly the frames rendered;
 *   - late, two streams at once, the second begun half way: both follow,
 *     within 200 ms: the refills of four voices take a tick each, which
 *     leaves less of the ring to move in;
 *   - punctual: the same game with no hole renders the frames it always
 *     has (their checksum, from the first that sounds) and skips nothing, a
 *     stall of the game included;
 *   - late now and then: eight callbacks 5 to 20 ms late in 8 s change no
 *     frame (the same checksum from before streams followed the game); one
 *     of 20 ms every 6 s for a minute is made up by playing 0.25 % faster
 *     alone, no cut;
 *   - more than a half of the ring between two ticks (170 ms a callback, 3
 *     pictures a second): the stream waits for its refills under a second in
 *     all, every block in order, no cut;
 *   - the device's period (lead_follow.h), on a device with one buffer
 *     that asks for the next when it begins to play the last, and a thread
 *     that is kept away for 20 to 100 ms three times a second: opened again
 *     with a period that covers it, after which it never runs dry, two
 *     streams at once unbroken; back to its own period after two punctual
 *     minutes; opened again once only when it takes no longer period;
 *   - when it is not opened again: for a device that asks in bursts and
 *     loses nothing (an hour), after SDL moved the stream to a device with
 *     a longer period of its own, for one bad stretch of up to 9.8 s at any
 *     phase of the windows; and at once, in silence, for one that keeps
 *     losing sound;
 *   - bad windows that come singly, a minute or more apart, and a request
 *     followed by a better window: the longer period within 10 s of the
 *     second bad window, nothing lost after it; one unlucky window, or two
 *     further apart than two minutes: the device is left alone; the request
 *     stands through a third window, two minutes in the background and a
 *     film; a bad window with a load, a resume or the like in it does not
 *     count; the longest period given up only when it is no use;
 *   - a film: 50 ms at most, less rendered between two refills than its
 *     ring holds, the longer period again after it;
 *   - the lock lost between two parts of a long render: a bounded wait;
 *   - the join: a slow triangle wave in the stream's place, no step between
 *     two samples much larger than the wave's own;
 *   - the log: the 10 s line of lost device time with the part that was
 *     late (the thread, or the callback's own run), the lock's holder, and
 *     none after a punctual block.
 *
 * Nothing depends on the machine's clock or speed.
 */
#include <SDL3/SDL.h>
#include <stdint.h>

static uint64_t sim_now(void);
#define SDL_GetTicksNS() sim_now()
static bool sim_format(SDL_AudioSpec *spec, int *frames);
static bool sim_try(SDL_Mutex *m);
#define SDL_TryLockMutex(m) sim_try(m)
static const char *sim_driver = "sim";
#define SDL_GetCurrentAudioDriver() sim_driver
#define SDL_GetAudioDeviceFormat(dev, spec, frames) sim_format(spec, frames)

#include "../out_sdl.c"

#include "../audio_host.c"

#include "../../test/ico_check.h"
#include "iop_ram.h"
#include "sif_host.h"
#include "sound.h"
#include "../../platform/busy_note.h"

#define TAKE 480
#define DEV_US 10000
#define VSYNC_US 16683
#define SECONDS 80
#define LIMIT_MS 150
#define LIMIT_TWO_MS 200
/* in the second after a stall of the game: the 80 ms a stream may be behind
   before it is cut over, and what the stall and the vsyncs caught up add */
#define LIMIT_STALL_MS 180
#define RING 0x5C000 /* the IOP ring, adpcm_init.c */
#define STREAM_RATE 44100
#define FX_VOICE 10
#define FX_AT 0x100000u
#define FX_BLOCKS 256

static uint64_t sim_ns = 1000000000u;
static uint64_t sim_creep; /* added at every look, for the lock's wait */

static uint64_t sim_now(void)
{
    return sim_ns += sim_creep;
}

/* --- the streams ---------------------------------------------------------------- */

/* the open's request as the sequencer reads it (ico2/fumi/include/adpcm_init.h) */
typedef struct {
    int ch, attr, iopAddr, iopSize, spuAddr, vol;
} AdpcmChReq;

typedef struct Stream {
    int voice; /* and voice + 1 */
    uint32_t iop;
    uint32_t written; /* file bytes in the ring so far */
    uint32_t read;    /* file bytes the driver took */
    uint32_t last_off;
    int triangle;
    int begun;
    uint64_t game0; /* the game's frames at its key-on */
    long last_block;
} Stream;

/* 16 bytes of channel `ch`'s block `n` */
static void make_block(uint8_t *b, long n, int ch, int triangle)
{
    int i;

    b[1] = 0;
    if (triangle) {
        /* one level of 512 a block, 28 blocks a period */
        const int k = (int)(n % 28);
        const int v = k < 14 ? k - 7 : 21 - k;

        b[0] = 3;
        for (i = 2; i < 16; i++) {
            b[i] = (uint8_t)((v & 15) | (v & 15) << 4);
        }
        return;
    }
    b[0] = 8;
    b[2] = (uint8_t)n;
    b[3] = (uint8_t)(n >> 8);
    b[4] = (uint8_t)(n >> 16);
    b[5] = (uint8_t)(0xA0 + ch);
    for (i = 6; i < 16; i++) {
        b[i] = (uint8_t)(n * 7 + i * 13 + ch);
    }
}

/* the disc reader: the ring filled to one half fill behind the driver */
static void stream_read(Stream *s)
{
    const uint32_t off = (uint32_t)SgStAdpcmIopReadAddr(s->voice);

    s->read += (off + RING - s->last_off) % RING;
    s->last_off = off;
    while (s->written + 0x800 <= s->read + RING - 0x4000) {
        uint8_t *dst = ico_iop_ptr(s->iop + s->written % RING);
        const long first = (long)(s->written / 0x800) * 64;
        int ch, k;

        for (ch = 0; ch < 2; ch++) {
            for (k = 0; k < 64; k++) {
                make_block(dst + ch * 0x400 + k * 16, first + k, ch, s->triangle);
            }
        }
        s->written += 0x800;
    }
}

static void stream_open(Stream *s, int voice, int triangle)
{
    int ch;

    memset(s, 0, sizeof *s);
    s->voice = voice;
    s->triangle = triangle;
    s->iop = 0x20000u + (uint32_t)(voice / 2) * RING;
    for (ch = 0; ch < 2; ch++) {
        AdpcmChReq r;

        memset(&r, 0, sizeof r);
        r.ch = voice + ch;
        r.attr = 0x20002;
        r.iopAddr = (int)s->iop + 0x400 * ch;
        r.iopSize = RING;
        r.spuAddr = 0x1E0000 + ((voice + ch) << 14);
        r.vol = 0x4000;
        SgStAdpcmOpen(&r);
        SgStAdpcmChannelVolume(1ull << r.ch, ch == 0 ? 0x3FFF : 0, ch == 0 ? 0 : 0x3FFF);
        SgStAdpcmChannelPitch(1ull << r.ch, STREAM_RATE);
    }
    stream_read(s);
}

static void stream_play(Stream *s)
{
    SgStAdpcmPlay(3ull << s->voice);
    s->last_block = -1;
}

/* after each tick: the driver keys the voices on once their first half is
   filled, and the game's scenes start by that */
static void stream_begin(Stream *s)
{
    if (!s->begun && (spu2_voices_starting(0) >> s->voice & 1u) != 0) {
        s->begun = 1;
        s->game0 = game_frames;
    }
}

/* the block `voice` plays, -1 before its start; *ch: its channel mark */
static long block_at(int voice, int *ch)
{
    const uint32_t a =
        spu2_sd_get_addr((uint16_t)(SPU2_SD_VADDR_NAX | SPU2_SD_VOICE(0, voice))) & ~15u;
    const uint8_t *b = spu2_ram() + a;

    *ch = b[5] - 0xA0;
    return (long)b[2] | (long)b[3] << 8 | (long)b[4] << 16;
}

/* --- the run ---------------------------------------------------------------------- */

/* The checksum of `left` frames from the first one that sounds: when a
   stream begins is the refills' timing, what it plays from there is not */
typedef struct Heard {
    uint32_t sum;
    int left;
    int begun;
} Heard;

static void heard_add(Heard *h, const int16_t *frames, int count)
{
    int i;

    for (i = 0; i < count && h->left > 0; i++) {
        const int16_t *f = frames + i * CHANNELS;

        if (!h->begun && f[0] == 0 && f[1] == 0) {
            continue;
        }
        if (!h->begun) {
            h->begun = 1;
            h->sum = 2166136261u;
        }
        h->sum = (h->sum ^ (uint16_t)f[0]) * 16777619u;
        h->sum = (h->sum ^ (uint16_t)f[1]) * 16777619u;
        h->left--;
    }
}

typedef struct Run {
    double worst;       /* ms the stream was from the game, at most */
    double worst_stall; /* and in the second after the game's stall */
    Heard heard;
    double end;        /* and at the end: positive behind */
    double lost_ms;    /* the device's time not served */
    int wrong;         /* blocks out of order or of the other channel */
    int apart;         /* callbacks the channels were on other blocks */
    long jumps;        /* blocks passed over */
    double fx_off;     /* the effect's samples less the frames rendered */
    int step;          /* the largest step between two samples */
    uint32_t sum;      /* of every frame the device took */
    unsigned long out; /* frames the device took */
} Run;

static Stream st_a, st_b;
static int burst_n = 4; /* the game's vsyncs a picture */
static int stall_ms;    /* where the game's stall is; 0: a third into the run */
static int heard_n;     /* the frames of a run's Heard */
static int in_stall;    /* the second after it */
static int16_t dev[TAKE * CHANNELS];

static int try_from; /* from this try of the lock on it is held elsewhere; 0: never */
static int tries;

static bool sim_try(SDL_Mutex *m)
{
    if (try_from > 0 && ++tries >= try_from) {
        return false;
    }
    return (SDL_TryLockMutex)(m);
}

static int dev_period = TAKE; /* the device's own */
static int own_only;          /* the device takes no longer period than its own */
static int opens;             /* its opens */

/* the device's own format, the period as the hint asks */
static bool sim_format(SDL_AudioSpec *spec, int *frames)
{
    const char *hint = SDL_GetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES);

    spec->freq = RATE;
    *frames = own_only || hint == NULL || SDL_atoi(hint) < dev_period ? dev_period : SDL_atoi(hint);
    return true;
}

static SDL_AudioStream *sim_open(SDL_AudioDeviceID *named)
{
    const SDL_AudioSpec spec = {SDL_AUDIO_S16LE, CHANNELS, RATE};

    *named = 0;
    opens++;
    return SDL_CreateAudioStream(&spec, &spec);
}

/* the device's open thread done, so nothing depends on its speed */
static void sim_opened(void)
{
    while (open_job != NULL && !__atomic_load_n(&open_job->done, __ATOMIC_ACQUIRE)) {
        SDL_Delay(1);
    }
}

/* `follows`: the device's period may change */
static void restart(int follows)
{
    lead_reset();
    lead.l.off = !follows;
    SDL_ClearAudioStream(stream);
    pull_setup(dev_period);
}

static uint32_t reg_nax(int voice)
{
    return spu2_sd_get_addr((uint16_t)(SPU2_SD_VADDR_NAX | SPU2_SD_VOICE(0, voice)));
}

static void effect_start(void)
{
    uint8_t *b = spu2_ram() + FX_AT;
    int i;

    memset(b, 0, FX_BLOCKS * 16);
    for (i = 0; i < FX_BLOCKS; i++) {
        b[i * 16] = 12;
        b[i * 16 + 1] = i == 0 ? 4 : i == FX_BLOCKS - 1 ? 3 : 0;
    }
    spu2_sd_set_param(SPU2_SD_VPARAM_PITCH | SPU2_SD_VOICE(0, FX_VOICE), 0x1000);
    spu2_sd_set_param(SPU2_SD_VPARAM_ADSR1 | SPU2_SD_VOICE(0, FX_VOICE), 0x00FF);
    spu2_sd_set_param(SPU2_SD_VPARAM_ADSR2 | SPU2_SD_VOICE(0, FX_VOICE), 0x1FC0);
    spu2_sd_set_addr(SPU2_SD_VADDR_SSA | SPU2_SD_VOICE(0, FX_VOICE), FX_AT);
    spu2_sd_set_switch(SPU2_SD_SWITCH_KON | 0, 1u << FX_VOICE);
}

static void check_stream(Stream *s, Run *r)
{
    const double game_ms = (double)(game_frames - s->game0) / 48.0;
    int c0, c1;
    long b0, b1;
    double off;

    if (!s->begun ||
        spu2_sd_get_param((uint16_t)(SPU2_SD_VPARAM_ENVX | SPU2_SD_VOICE(0, s->voice))) == 0) {
        return;
    }
    b0 = block_at(s->voice, &c0);
    b1 = block_at(s->voice + 1, &c1);
    if (c0 != 0 || c1 != 1 || b0 < s->last_block || b1 < s->last_block) {
        r->wrong++;
    }
    r->apart += b0 != b1;
    /* a render of 960 frames at most between two looks: 32 blocks */
    if (s->last_block >= 0 && b0 > s->last_block + 33) {
        r->jumps += b0 - s->last_block;
    }
    s->last_block = b0;
    off = game_ms - (double)b0 * 28.0 * 1000.0 / STREAM_RATE;
    if (in_stall) {
        r->worst_stall = SDL_max(r->worst_stall, off < 0 ? -off : off);
    } else {
        r->worst = SDL_max(r->worst, off < 0 ? -off : off);
    }
    r->end = off;
}

/* `ms` of a run: holes in the device's calls when `late`, one stall of the
   game when `stall`; `second`: the second stream half way */
static Run run(int ms, int late, int stall, int second, int triangle)
{
    long dev_at = 0, due = 0, now = 0, end = (long)ms * 1000;
    const int stall_at = stall_ms > 0 ? stall_ms : ms / 3;
    uint64_t t0, fx0;
    uint32_t fx_last;
    double fx_moved = 0;
    int burst, prev[2] = {0, 0};
    Run r;

    memset(&r, 0, sizeof r);
    r.sum = 2166136261u;
    r.heard.left = heard_n;
    ico_sif_host_reset();
    ico_sndn2_host_reset();
    CHECK(SgSndn2RemoteInit() == 0, "the driver's bind");
    SgInit();
    SgSetMasterVol(0, 0x3FFF, 0x3FFF);
    SgSetMasterVol(1, 0x3FFF, 0x3FFF);
    SgStAdpcmInit();
    restart(0);
    SgCalledTickProc();
    stream_open(&st_a, 0, triangle);
    SgCalledTickProc();
    effect_start();
    stream_play(&st_a);
    memset(&st_b, 0, sizeof st_b);
    t0 = sim_ns;
    fx0 = spu2_time();
    fx_last = 0;
    while (now < end) {
        now = due > now ? due : now;
        in_stall = stall && due / 1000 >= stall_at && due / 1000 < stall_at + 1000;
        if (stall && due / 1000 >= stall_at && (due - burst_n * VSYNC_US) / 1000 < stall_at) {
            now += 150000; /* the game's stall, which it catches up */
        }
        for (; dev_at <= now; dev_at += DEV_US) {
            const long slot = dev_at / DEV_US;
            int i;

            if (late && slot > 40 && (slot % 40 < 3 || (slot >= 3000 && slot < 3020))) {
                r.lost_ms += DEV_US / 1000.0;
                continue; /* not served: the device plays nothing */
            }
            sim_ns = t0 + (uint64_t)dev_at * 1000u;
            CHECK(SDL_GetAudioStreamData(stream, dev, (int)sizeof dev) == (int)sizeof dev,
                  "a take was not full");
            heard_add(&r.heard, dev, TAKE);
            for (i = 0; i < TAKE * CHANNELS; i++) {
                int d = dev[i] - prev[i & 1];

                d = d < 0 ? -d : d;
                /* the start and the stall ramp on their own */
                if (slot > 60 && d > r.step) {
                    r.step = d;
                }
                prev[i & 1] = dev[i];
                r.sum = (r.sum ^ (uint16_t)dev[i]) * 16777619u;
            }
            r.out += TAKE;
            if (spu2_time() > fx0) {
                const uint32_t at = ((reg_nax(FX_VOICE) & ~15u) - FX_AT) / 16;

                fx_moved += (at + FX_BLOCKS - fx_last) % FX_BLOCKS;
                fx_last = at;
            }
            if (!triangle) {
                check_stream(&st_a, &r);
                if (st_b.voice != 0) {
                    check_stream(&st_b, &r);
                }
            }
        }
        for (burst = 0; burst < burst_n; burst++) {
            ico_audio_sdl_game_step(ico_audio_host_frames(60, (unsigned)(due / VSYNC_US)));
            if (second && st_b.voice == 0 && due / 1000 > ms / 2) {
                stream_open(&st_b, 2, 0);
                SgCalledTickProc();
                stream_play(&st_b);
            }
            stream_read(&st_a);
            if (st_b.voice != 0) {
                stream_read(&st_b);
            }
            SgCalledTickProc();
            stream_begin(&st_a);
            stream_begin(&st_b);
            due += VSYNC_US;
        }
    }
    in_stall = 0;
    sim_ns = t0 + (uint64_t)dev_at * 1000u;
    r.fx_off = fx_moved * 28.0 - (double)(spu2_time() - fx0);
    ico_audio_sdl_game_step(RATE); /* level again, the trim off */
    SDL_GetAudioStreamData(stream, dev, (int)sizeof dev);
    ico_audio_sdl_game_step(0);
    return r;
}

/* --- a device with a buffer --------------------------------------------------------- */

enum { AT_TIMES, EVERY_6S, OFTEN };

typedef struct DevRun {
    int dry;          /* callbacks that came after the buffer had played out */
    int dry_after;    /* those after the last open */
    int late_calls;   /* callbacks that came late at all */
    double period_ms; /* at the end */
    double behind;    /* ms a stream was behind the game, at most */
    int wrong, apart;
    uint32_t sum;
    Heard heard;
    double film_worst;  /* ms rendered between two refills of a film's ring, at most */
    double film_period; /* the longest period used in the film */
    IcoFollowNote f;    /* of this run */
} DevRun;

/* The time a wake of the device's thread at `t` us is served: later while
   the thread is kept away */
static long served(int script, long t, long until)
{
    static const int often[5] = {20, 60, 100, 40, 80};
    long at, len;

    if (t >= until) {
        return t;
    }
    if (script == OFTEN) {
        at = t / 333000 * 333000 + 100000;
        len = often[t / 333000 % 5] * 1000L;
    } else if (script == EVERY_6S) {
        at = t / 6000000 * 6000000 + 3000000;
        len = 20000;
    } else {
        /* one a second, 5 to 20 ms */
        at = t / 1000000 * 1000000 + 700000;
        len = 5000 + t / 1000000 % 4 * 5000;
    }
    return t >= at && t < at + len ? at + len : t;
}

static void quiet_render(int16_t *frames, int count)
{
    memset(frames, 0, (size_t)count * BYTES_PER_FRAME);
}

/* `ms` of a run whose thread is kept away as `script` says until `until`
   ms; from there on the streams' render is left out when `cheap` */
static int film_from, film_to; /* ms: a film's sound is open; 0, 0: none */

static DevRun device_run(int ms, int script, int until, int second, int follows, int cheap)
{
    static int16_t took[(PULL_MAX_FRAMES + TAKE) * CHANNELS];
    long wake = 0, due = 0, end = (long)ms * 1000, plays = -1;
    const uint64_t t0 = sim_ns;
    const IcoAudioRender render = pull_render;
    int b, i, opened, filming = 0;
    uint64_t refill = spu2_time();
    DevRun r;
    Run s;
    IcoFollowNote f0;

    memset(&r, 0, sizeof r);
    memset(&s, 0, sizeof s);
    r.sum = 2166136261u;
    r.heard.left = heard_n;
    ico_sif_host_reset();
    ico_sndn2_host_reset();
    CHECK(SgSndn2RemoteInit() == 0, "the driver's bind");
    SgInit();
    SgSetMasterVol(0, 0x3FFF, 0x3FFF);
    SgSetMasterVol(1, 0x3FFF, 0x3FFF);
    SgStAdpcmInit();
    restart(follows);
    opened = opens = 0;
    ico_follow_note(&f0);
    SgCalledTickProc();
    stream_open(&st_a, 0, 0);
    SgCalledTickProc();
    stream_play(&st_a);
    memset(&st_b, 0, sizeof st_b);
    while (due < end) {
        for (;;) {
            const long at = served(script, wake, (long)until * 1000);
            const int n = (int)(period_ns * 48 / 1000000u);

            if (at > due || stream == NULL) {
                break;
            }
            if (opens != opened) {
                opened = opens;
                r.dry_after = 0;
                plays = -1;
            }
            sim_ns = t0 + (uint64_t)at * 1000u;
            CHECK(SDL_GetAudioStreamData(stream, took, n * BYTES_PER_FRAME) == n * BYTES_PER_FRAME,
                  "a take was not full");
            heard_add(&r.heard, took, n);
            for (i = 0; i < n * CHANNELS; i++) {
                r.sum = (r.sum ^ (uint16_t)took[i]) * 16777619u;
            }
            r.late_calls += at > wake;
            if (plays >= 0 && at > plays) {
                r.dry++;
                r.dry_after++;
            }
            /* this buffer plays after the last, or at once in a hole; the
               thread is woken for the next when it begins to */
            wake = plays > at ? plays : at;
            plays = wake + n * 1000L / 48;
            if (pull_render == render) {
                Run at_call = s;

                at_call.end = 0;
                check_stream(&st_a, &at_call);
                r.behind = at_call.end > r.behind ? at_call.end : r.behind;
                if (st_b.voice != 0) {
                    at_call.end = 0;
                    check_stream(&st_b, &at_call);
                    r.behind = at_call.end > r.behind ? at_call.end : r.behind;
                }
                s = at_call;
            }
        }
        if (cheap && due >= (long)until * 1000) {
            pull_render = quiet_render;
        }
        for (b = 0; b < burst_n; b++) {
            sim_ns = t0 + (uint64_t)due * 1000u;
            if (film_to > 0) {
                const int on = due / 1000 >= film_from && due / 1000 < film_to;
                const double ran = (double)(spu2_time() - refill) / 48.0;

                refill = spu2_time();
                /* from its start, but for the step to its limit, which is silent */
                if (on && filming && lead.phase < LEAD_LEAVES) {
                    r.film_worst = ran > r.film_worst ? ran : r.film_worst;
                    r.film_period = SDL_max(r.film_period, (double)period_ns / 1e6);
                }
                ico_audio_sdl_film(on);
                filming = on;
            }
            ico_audio_sdl_game_step(ico_audio_host_frames(60, (unsigned)(due / VSYNC_US)));
            sim_opened();
            if (stream == NULL) {
                wake = due + VSYNC_US; /* the next device begins when it is open */
            }
            if (second && st_b.voice == 0 && due / 1000 > ms / 2) {
                stream_open(&st_b, 2, 0);
                SgCalledTickProc();
                stream_play(&st_b);
            }
            stream_read(&st_a);
            if (st_b.voice != 0) {
                stream_read(&st_b);
            }
            SgCalledTickProc();
            stream_begin(&st_a);
            stream_begin(&st_b);
            due += VSYNC_US;
        }
    }
    ico_audio_sdl_film(0);
    pull_render = render;
    r.period_ms = (double)period_ns / 1e6;
    r.wrong = s.wrong;
    r.apart = s.apart;
    ico_follow_note(&r.f);
    r.f.cut_ms -= f0.cut_ms;
    r.f.cuts -= f0.cuts;
    r.f.made_ms -= f0.made_ms;
    r.f.faster_ms -= f0.faster_ms;
    ico_audio_sdl_game_step(RATE);
    sim_opened();
    ico_audio_sdl_game_step(1);
    SDL_GetAudioStreamData(stream, dev, (int)sizeof dev);
    ico_audio_sdl_game_step(0);
    return r;
}

static void show_device(const char *what, const DevRun *r)
{
    printf("%s: dry %d times, %d since the last of %d opens; %.0f ms a callback at the end; a "
           "stream %.0f ms behind at most, %llu ms cut in %llu, %llu ms made up in %llu ms; %d "
           "wrong, %d apart; sum %08x\n",
           what, r->dry, r->dry_after, opens, r->period_ms, r->behind, r->f.cut_ms, r->f.cuts,
           r->f.made_ms, r->f.faster_ms, r->wrong, r->apart, (unsigned)r->sum);
}

static void show(const char *what, const Run *r)
{
    printf("%s: %.0f ms of the device's time lost; the stream %.0f ms from the game at most, "
           "%.0f at the end; %ld blocks passed over, %d wrong, %d apart; the effect off by %.0f "
           "samples; largest step %d; sum %08x\n",
           what, r->lost_ms, r->worst, r->end, r->jumps, r->wrong, r->apart, r->fx_off, r->step,
           (unsigned)r->sum);
}

static void test_late(void)
{
    double after = 0;
    Run r = run(SECONDS * 1000, 1, 1, 0, 0);

    show("late", &r);
    CHECK(r.lost_ms > 5000.0, "the script lost only %.0f ms", r.lost_ms);
    CHECK(r.worst <= LIMIT_MS, "the stream was %.0f ms from the game (at most %d)", r.worst,
          LIMIT_MS);
    CHECK(r.worst_stall <= LIMIT_STALL_MS, "it was %.0f ms from it after the stall (at most %d)",
          r.worst_stall, LIMIT_STALL_MS);
    CHECK(r.wrong == 0 && r.apart == 0, "%d wrong blocks, %d callbacks with the channels apart",
          r.wrong, r.apart);
    CHECK(r.fx_off > -60 && r.fx_off < 60, "the effect moved %.0f samples more than rendered",
          r.fx_off);

    /* how far behind the stream is when the stall comes is the phase's */
    for (stall_ms = 4000; stall_ms < 5100; stall_ms += 137) {
        r = run(7000, 1, 1, 0, 0);
        after = SDL_max(after, r.worst_stall);
        CHECK(r.worst <= LIMIT_MS && r.worst_stall <= LIMIT_STALL_MS,
              "the stall at %d ms: %.0f ms from the game, %.0f after it", stall_ms, r.worst,
              r.worst_stall);
        CHECK(r.wrong == 0 && r.apart == 0, "%d wrong blocks, %d apart", r.wrong, r.apart);
    }
    stall_ms = 0;
    printf("late, the stall at 9 other moments: %.0f ms after it at most\n", after);

    r = run(12000, 1, 0, 1, 0);
    show("late, two streams", &r);
    CHECK(r.worst <= LIMIT_TWO_MS, "a stream was %.0f ms from the game (at most %d)", r.worst,
          LIMIT_TWO_MS);
    CHECK(r.wrong == 0 && r.apart == 0, "%d wrong blocks, %d callbacks with the channels apart",
          r.wrong, r.apart);
}

/* the punctual run's frames, up to where the second stream begins: SDL
   passes them through at ratio 1, so they are the SPU2's, integers on every
   platform */
#define PUNCTUAL_HEARD 190000
#define PUNCTUAL_SUM 0xC6EEBF08u
/* and all of it, two streams in the mix; this one moves with their starts */
#define PUNCTUAL_TWO_SUM 0xA93B36CDu

static void test_punctual(void)
{
    Run r;

    /* 30 pictures a second: the output's trim, which resamples, stays off */
    burst_n = 2;
    heard_n = PUNCTUAL_HEARD;
    r = run(8000, 0, 0, 1, 0);
    heard_n = 0;
    burst_n = 4;
    show("punctual", &r);
    CHECK(r.heard.left == 0 && r.heard.sum == PUNCTUAL_SUM, "the frames changed: sum %08x",
          (unsigned)r.heard.sum);
    CHECK(r.sum == PUNCTUAL_TWO_SUM, "the two streams' frames changed: sum %08x", (unsigned)r.sum);
    CHECK(r.jumps == 0 && r.wrong == 0, "%ld blocks passed over, %d wrong", r.jumps, r.wrong);
    /* a stall of the game alone moves no stream either */
    r = run(8000, 0, 1, 0, 0);
    show("punctual, the game stalled", &r);
    CHECK(r.jumps == 0 && r.wrong == 0, "%ld blocks passed over, %d wrong", r.jumps, r.wrong);
}

/* the same run's frames before a stream was ever moved */
#define AT_TIMES_HEARD 370000
#define AT_TIMES_SUM 0x46B9F1FAu

static void test_now_and_then(void)
{
    DevRun r;

    burst_n = 2;
    heard_n = AT_TIMES_HEARD;
    r = device_run(8000, AT_TIMES, 8000, 0, 1, 0);
    heard_n = 0;
    show_device("late now and then", &r);
    CHECK(r.late_calls == 8, "%d callbacks were late", r.late_calls);
    CHECK(r.heard.left == 0 && r.heard.sum == AT_TIMES_SUM, "the frames changed: sum %08x",
          (unsigned)r.heard.sum);
    CHECK(r.f.cuts == 0 && r.f.faster_ms == 0 && opens == 0, "%llu cuts, faster for %llu ms",
          r.f.cuts, r.f.faster_ms);

    r = device_run(60000, EVERY_6S, 60000, 0, 1, 0);
    burst_n = 4;
    show_device("20 ms late every 6 s", &r);
    CHECK(r.f.cuts == 0 && opens == 0, "%llu cuts, %d opens", r.f.cuts, opens);
    CHECK(r.f.made_ms > 20, "%llu ms made up", r.f.made_ms);
    /* 0.25 %, and no more */
    CHECK(r.f.made_ms * 400 <= r.f.faster_ms + 400, "%llu ms made up in %llu ms", r.f.made_ms,
          r.f.faster_ms);
    CHECK(r.behind <= 80, "the stream was %.0f ms behind", r.behind);
    CHECK(r.wrong == 0 && r.apart == 0, "%d wrong blocks, %d apart", r.wrong, r.apart);
}

/* A device of its own 170 ms and 3 pictures a second: more than a half of
   the ring plays between two ticks.  The stream waits for its refills,
   which soon leaves it late enough for them, and loses no sound. */
static void test_waits(void)
{
    IcoAudioStreamStats b; /* of this run: the driver's reset clears them */
    DevRun r;

    dev_period = 8160;
    own_only = 1;
    burst_n = 20;
    r = device_run(40000, AT_TIMES, 0, 0, 1, 0);
    burst_n = 4;
    own_only = 0;
    dev_period = TAKE;
    ico_audio_stream_stats(&b);
    show_device("170 ms a callback, 3 pictures a second", &r);
    printf("  it waited %u ms\n", b.waited_ms);
    CHECK(b.waited_ms > 0 && b.waited_ms < 1000, "the streams waited %u ms", b.waited_ms);
    CHECK(r.wrong == 0 && r.apart == 0, "%d wrong blocks, %d apart", r.wrong, r.apart);
    CHECK(r.f.cuts == 0, "%llu cuts", r.f.cuts);
}

/* --- the log's lines, stderr in a file ------------------------------------------------- */

#define LOG_FILE "audio_follow_test.log"

static char logged[8192];

static void log_block(void)
{
    static long from;
    FILE *f;
    size_t n = 0;

    ico_audio_sdl_log_summary();
    fflush(stderr);
    f = fopen(LOG_FILE, "rb");
    if (f != NULL) {
        /* the last of it, when more was written */
        fseek(f, 0, SEEK_END);
        from = SDL_max(from, ftell(f) - (long)sizeof logged + 1);
        fseek(f, from, SEEK_SET);
        n = fread(logged, 1, sizeof logged - 1, f);
        from = ftell(f);
        fclose(f);
    }
    logged[n] = '\0';
}

/* --- the device alone: when it is opened again -------------------------------------- */

typedef struct Plan {
    int seconds;
    int block;     /* frames the device takes at once, its callbacks of TAKE one after the other */
    int jitter_us; /* added to every other block's time */
    int from, to;  /* ms of a stretch with a hole of 30 ms five times a second */
    int new_block; /* half way SDL moves the stream to a device of this period; 0: no */
} Plan;

static int plan_first;        /* ms into the run of the first open */
static int plan_hole = 30000; /* us of a hole */
static int plan_logs;         /* the log's 10 s lines are written */
static IcoAudioRender plan_render = quiet_render;

static void loud_render(int16_t *frames, int count)
{
    int i;

    for (i = 0; i < count * CHANNELS; i++) {
        frames[i] = 1000;
    }
}

/* The callbacks of a run of plan_render's sound in simulated time; the opens */
static int plan_run(const Plan *p)
{
    const IcoAudioRender render = pull_render;
    const uint64_t t0 = sim_ns;
    const long end = p->seconds * 1000000L;
    long due = 0, hole = 0, block = 0;
    double dev = 0; /* us */
    int ready = 0;  /* frames the device has room for */
    int size = p->block;

    static int16_t took[PULL_MAX_FRAMES * CHANNELS];

    restart(1);
    opens = 0;
    plan_first = -1;
    pull_render = plan_render;
    while (due < end) {
        /* a block's callbacks at their own time: none ahead of this vsync */
        while (dev + (block & 1 ? p->jitter_us : 0) <= (double)due) {
            const int n =
                size > TAKE && p->new_block == 0 ? TAKE : (int)(period_ns * 48 / 1000000u);
            const int asks = p->new_block != 0 && due > end / 2 ? p->new_block : n;
            const long at = (long)dev + (block++ & 1 ? p->jitter_us : 0);

            if (stream == NULL) {
                break;
            }
            sim_ns = t0 + (uint64_t)at * 1000u;
            for (ready += SDL_max(size, asks); ready >= asks; ready -= asks) {
                SDL_GetAudioStreamData(stream, took, asks * BYTES_PER_FRAME);
            }
            /* the frames not asked for yet come with the next block */
            dev += SDL_max(size, asks) * 1000.0 / 48.0;
            if (dev >= p->from * 1000.0 && dev < p->to * 1000.0 && (long)(dev / 200000) != hole) {
                hole = (long)(dev / 200000);
                dev += plan_hole; /* the device played nothing */
            }
        }
        sim_ns = t0 + (uint64_t)due * 1000u;
        ico_audio_sdl_game_step(ico_audio_host_frames(60, (unsigned)(due / VSYNC_US)));
        sim_opened();
        if (opens > 0 && plan_first < 0) {
            plan_first = (int)(due / 1000);
        }
        if (stream == NULL) {
            dev = (double)due + VSYNC_US;
        }
        if (p->new_block != 0 && due > end / 2) {
            dev_period = p->new_block;
        }
        if (plan_logs && (due + VSYNC_US) / 10000000 != due / 10000000) {
            ico_audio_sdl_log_summary();
        }
        due += VSYNC_US;
    }
    pull_render = render;
    dev_period = TAKE;
    return opens;
}

/* the 10 s line's reason after a run */
static void check_reason(const char *has)
{
    log_block();
    CHECK(strstr(logged, has) != NULL, "the log does not say \"%s\"", has);
}

/* how often the log since the last look says it */
static int log_count(const char *what)
{
    const char *p = logged;
    int n = 0;

    log_block();
    while ((p = strstr(p, what)) != NULL) {
        n++;
        p++;
    }
    return n;
}

static void test_when(void)
{
    static const int longs[3] = {1000, 5000, 9800};
    Plan p = {3600, 1024, 0, 0, 0, 0};
    int i, k, n;

    n = plan_run(&p);
    printf("bursts of 1024 frames for an hour, nothing lost: %d opens\n", n);
    CHECK(n == 0, "a device that asks in bursts was opened again %d times", n);
    check_reason("the device made up for them");
    p.seconds = 900;
    p.jitter_us = 6000;
    n = plan_run(&p);
    printf("the same with every other burst 6 ms late, 15 minutes: %d opens\n", n);
    CHECK(n == 0, "opened again %d times", n);
    p.block = 1920;
    n = plan_run(&p);
    printf("bursts of 1920 frames: %d opens\n", n);
    CHECK(n == 0, "opened again %d times", n);

    /* headphones: the new default device has a period of 21.3 ms */
    p = (Plan){120, TAKE, 0, 0, 0, 1024};
    n = plan_run(&p);
    printf("moved to a device of 1024 frames: %d opens, %.1f ms a callback\n", n,
           (double)period_ns / 1e6);
    CHECK(n == 0 && period_ns / 1000000u == 21, "%d opens, %.1f ms a callback", n,
          (double)period_ns / 1e6);

    /* one bad stretch, at every phase of the 10 s windows */
    for (k = 0, n = 0; k < 3; k++) {
        for (i = 0; i < 40; i++) {
            p = (Plan){36, TAKE, 0, 5000 + i * 250, 5000 + i * 250 + longs[k], 0};
            n += plan_run(&p);
        }
        printf("a bad stretch of %d ms at 40 phases: %d opens\n", longs[k], n);
        CHECK(n == 0, "a stretch of %d ms opened the device again (%d)", longs[k], n);
    }
    /* and one that does not end: at once, as nothing is heard */
    p = (Plan){40, TAKE, 0, 0, 40000, 0};
    n = plan_run(&p);
    printf("a device that keeps losing sound, silent: opened again after %d ms\n", plan_first);
    CHECK(n >= 1 && plan_first >= 20000 && plan_first < 21000, "%d opens, the first after %d ms", n,
          plan_first);
    /* the same where no open can bring a longer period */
    sim_driver = "wasapi";
    n = plan_run(&p);
    printf("the same on WASAPI: %d opens\n", n);
    CHECK(n == 0, "opened again %d times on WASAPI", n);
    check_reason("this sound system sets its own period");
    CHECK(strstr(logged, "SDL wasapi") != NULL, "the log does not name the sound system");
    /* a reason that stays is logged once */
    plan_logs = 1;
    plan_run(&p);
    n = log_count("this sound system sets its own period");
    printf("its reason in 40 s of the log: %d times\n", n);
    CHECK(n == 1, "WASAPI's reason was logged %d times", n);
    sim_driver = "sim";
    p = (Plan){40, 1024, 0, 0, 0, 0};
    plan_run(&p);
    n = log_count("the device made up for them");
    CHECK(n == 1, "the bursts' reason was logged %d times", n);
    plan_logs = 0;

    /* late for 40 s, then punctual, with sound all along: the step down waits
       for a quiet moment, and a callback every 100 ms is none */
    plan_hole = 90000;
    plan_render = loud_render;
    p = (Plan){200, TAKE, 6000, 0, 40000, 0};
    n = plan_run(&p);
    printf("100 ms a callback with sound playing, punctual for 160 s: %d opens, %.0f ms\n", n,
           (double)period_ns / 1e6);
    CHECK(n == 1 && period_ns / 1000000u == 100 && lead.phase == LEAD_SEEKS,
          "%d opens, %.0f ms a callback, phase %d", n, (double)period_ns / 1e6, lead.phase);
    plan_render = quiet_render;
    plan_hole = 30000;
    /* a callback's stamp may be newer than the vsync's clock */
    CHECK(!lead_past(1000, 1001, 100) && !lead_past(1000, 900, 100) && lead_past(1000, 899, 100),
          "a stamp from after the look counts as old");
}

/* A longer period's render goes in parts; the lock taken by the game's side
   between two of them is waited for a quarter period in all. */
static void test_parts(void)
{
    const IcoAudioRender render = pull_render;
    uint64_t t0, misses, held;
    int ms, got;

    restart(0);
    pull_render = quiet_render;
    lead_keep = TAKE;
    pull_setup(4800);
    misses = P.misses;
    held = P.held;
    ico_audio_sdl_game_step(4800);
    tries = 0;
    try_from = 2; /* the lead and the take: two parts */
    sim_creep = 100000;
    t0 = sim_ns;
    got = SDL_GetAudioStreamData(stream, dev, TAKE * BYTES_PER_FRAME);
    ms = (int)((sim_ns - t0) / 1000000u);
    sim_creep = 0;
    try_from = 0;
    CHECK(got == TAKE * BYTES_PER_FRAME, "the take was not full");
    printf("the lock lost between two parts: %d ms, %d misses\n", ms, (int)(P.misses - misses));
    CHECK(P.misses == misses + 1 && P.held == held && !pull_holding,
          "%d misses, %d frames counted as held", (int)(P.misses - misses), (int)(P.held - held));
    CHECK(ms <= 30, "the callback took %d ms", ms);
    pull_render = render;
    restart(0);
}

/* --- windows of a thread kept from the processor now and then ------------------------ */

/* The thread is kept away `n` times for `ms`, spread over the `span` s from
   `at` s on; again every `every` s until `to` s (0: once). */
typedef struct Away {
    double at, span;
    int n, ms;
    int every, to;
} Away;

typedef struct AwayRun {
    int opens, first;  /* the times it was opened again, the first after so many ms */
    double period_ms;  /* at the end */
    double lost;       /* ms the device had nothing to play, in all */
    double lost_after; /* and since the first open */
} AwayRun;

static int away_pause;             /* the s at which the app goes to the background, 0: never */
static int away_pause_s;           /* for so long; the game does not step there */
static int away_quiet;             /* nothing is heard after it */
static int away_film, away_film_s; /* a film's sound is open from this s on, for so long */
static void (*away_event)(void);   /* called once, at 1 s */

/* when a wake at `t` us is served */
static long away_served(const Away *a, int count, long t)
{
    int i, k;

    for (i = 0; i < count; i++) {
        long t0 = (long)(a[i].at * 1e6);

        if (a[i].every > 0 && t >= t0) {
            const long round = (t - t0) / (a[i].every * 1000000L);

            if (t0 + round * a[i].every * 1000000L < a[i].to * 1000000L) {
                t0 += round * a[i].every * 1000000L;
            }
        }
        for (k = 0; k < a[i].n; k++) {
            const long from = t0 + (long)(a[i].span * 1e6 * k / a[i].n);

            if (t >= from && t < from + a[i].ms * 1000L) {
                return from + a[i].ms * 1000L;
            }
        }
    }
    return t;
}

/* `seconds` with sound playing all along, on a device with one buffer that
   asks for the next as it begins to play the last */
static AwayRun away_run(const char *what, const Away *a, int count, int seconds)
{
    static int16_t took[PULL_MAX_FRAMES * CHANNELS];
    const IcoAudioRender render = pull_render;
    const uint64_t t0 = sim_ns;
    const long end = seconds * 1000000L;
    long wake = 0, due = 0, plays = -1;
    int paused = 0, called = 0;
    AwayRun r = {0, -1, 0, 0, 0};

    restart(1);
    opens = 0;
    pull_render = loud_render;
    for (; due < end; due += VSYNC_US) {
        long at;

        if (away_pause > 0 && !paused && due / 1000000 >= away_pause) {
            paused = 1;
            ico_audio_sdl_pause(1);
            due += away_pause_s * 1000000L;
            sim_ns = t0 + (uint64_t)due * 1000u;
            ico_audio_sdl_pause(0);
            pull_render = away_quiet ? quiet_render : loud_render;
            wake = due;
            plays = -1;
        }
        if (away_event != NULL && !called && due >= 1000000) {
            called = 1;
            away_event();
        }
        ico_audio_sdl_film(due / 1000000 >= away_film && due / 1000000 < away_film + away_film_s);
        while (stream != NULL && (at = away_served(a, count, wake)) <= due) {
            const int n = (int)(period_ns * 48 / 1000000u);

            sim_ns = t0 + (uint64_t)at * 1000u;
            SDL_GetAudioStreamData(stream, took, n * BYTES_PER_FRAME);
            if (plays >= 0 && at > plays) {
                r.lost += (double)(at - plays) / 1000.0;
                r.lost_after += opens > 0 ? (double)(at - plays) / 1000.0 : 0.0;
            }
            wake = plays > at ? plays : at;
            plays = wake + n * 1000L / 48;
        }
        sim_ns = t0 + (uint64_t)due * 1000u;
        ico_audio_sdl_game_step(ico_audio_host_frames(60, (unsigned)(due / VSYNC_US)));
        sim_opened();
        if (opens > 0 && r.first < 0) {
            r.first = (int)(due / 1000);
        }
        if (stream == NULL) {
            wake = due + VSYNC_US;
            plays = -1;
        }
        if (plan_logs && (due + VSYNC_US) / 10000000 != due / 10000000) {
            ico_audio_sdl_log_summary();
        }
    }
    ico_audio_sdl_film(0);
    pull_render = render;
    r.opens = opens;
    r.period_ms = (double)period_ns / 1e6;
    printf("%s: %d opens, the first after %d ms; %.0f ms a callback at %d s; %.0f ms lost, %.0f "
           "of it after the first open\n",
           what, r.opens, r.first, r.period_ms, seconds, r.lost, r.lost_after);
    return r;
}

/* Each bad window has 5 or more callbacks over 40 ms late at a period of 10
   ms, in both its halves, and loses 200 ms or more. */
static void test_single_windows(void)
{
    /* two bad windows, then the request's wait with fewer late ones, as a
       short machine's windows went: 5, 5, 1, 1, 3 late */
    static const Away wait[] = {{1, 9, 5, 60, 0, 0},
                                {11, 9, 5, 56, 0, 0},
                                {24, 1, 1, 50, 0, 0},
                                {34, 1, 1, 54, 0, 0},
                                {41, 8, 3, 73, 0, 0}};
    /* singly, every 80 s, for as long as it runs */
    static const Away single[] = {{1, 9, 5, 60, 80, 1000}};
    static const Away once[] = {{101, 9, 6, 100, 0, 0}};
    static const Away rare[] = {{1, 9, 5, 60, 140, 1000}};
    /* the longest that counts as within two minutes, with one late callback
       a window between */
    static const Away far[] = {{1, 9, 5, 60, 110, 1000}, {15, 1, 1, 30, 10, 1000}};
    static const Away twice[] = {{1, 9, 5, 60, 80, 90}};
    const uint64_t zero[ICO_LEAD_SIZES] = {0};
    IcoLead l = {0};
    AwayRun r;
    int i;

    log_block();
    plan_logs = 1;
    r = away_run("two bad windows, then better ones", wait, 5, 60);
    plan_logs = 0;
    CHECK(r.opens == 1 && r.first >= 20000 && r.first <= 31000,
          "%d opens, the first after %d ms (the request was made at 20 s)", r.opens, r.first);
    CHECK(r.lost_after == 0.0, "%.0f ms lost after it", r.lost_after);
    log_block();
    CHECK(strstr(logged, "with sound playing, as no quiet moment came after 10") != NULL,
          "the log does not say how long a quiet moment was waited for");
    CHECK(strstr(logged, "audio: 70 ms a callback is asked for, at a quiet moment or in 10 s") !=
              NULL,
          "the log does not name the size at the request");
    CHECK(strstr(logged, "period: 2 bad, 0 not counted, 0 late in one half only, 0 late with "
                         "little lost, 0 "
                         "clean; ") != NULL &&
              strstr(logged, "; windows of 10 s at this period: 0 bad, ") != NULL,
          "the 10 s line does not count the windows");

    r = away_run("a bad window every 80 s", single, 1, 400);
    CHECK(r.opens == 1 && r.first <= 101000, "%d opens, the first after %d ms", r.opens, r.first);
    CHECK(r.period_ms > 69 && r.period_ms < 71 && r.lost_after == 0.0,
          "%.0f ms a callback, %.0f ms lost after the step", r.period_ms, r.lost_after);

    r = away_run("a bad window every 110 s", far, 2, 400);
    CHECK(r.opens == 1 && r.first <= 131000, "%d opens, the first after %d ms", r.opens, r.first);

    /* neither pays more delay */
    r = away_run("one unlucky window in 10 minutes", once, 1, 600);
    CHECK(r.opens == 0 && r.period_ms < 11, "%d opens, %.0f ms a callback", r.opens, r.period_ms);
    r = away_run("one every 140 s", rare, 1, 600);
    CHECK(r.opens == 0 && r.period_ms < 11, "%d opens, %.0f ms a callback", r.opens, r.period_ms);

    /* the delay is given back: punctual for two minutes, then at most the
       five that a quiet moment is waited for */
    r = away_run("two bad windows, then a punctual thread", twice, 1, 560);
    CHECK(r.opens == 2 && r.period_ms < 11, "%d opens, %.0f ms a callback", r.opens, r.period_ms);

    /* a request that cannot be met (a film's limit) ends once no callback was
       late for two minutes, not before */
    l.size = ICO_LEAD_FILM;
    l.up = ICO_LEAD_SIZES - 1;
    for (i = 1; i <= 1190; i++) {
        ico_lead_look(&l, (uint64_t)i * 100000000u, zero, 0, ICO_LEAD_FILM);
    }
    CHECK(l.up == ICO_LEAD_SIZES - 1, "the request went after %d punctual s", i / 10);
    for (; i <= 1220; i++) {
        ico_lead_look(&l, (uint64_t)i * 100000000u, zero, 0, ICO_LEAD_FILM);
    }
    CHECK(l.up == 0, "the request stands after %d punctual s", i / 10);
}

/* A request stands, whole: what comes while it waits only makes it longer. */
static void test_request_stands(void)
{
    static const Away third[] = {{1, 9, 5, 100, 0, 0}, {11, 9, 8, 25, 0, 0}, {21, 9, 8, 25, 0, 0}};
    static const Away two[] = {{1, 9, 5, 100, 0, 0}, {11, 9, 5, 100, 0, 0}};
    static const Away always[] = {{1, 1, 1, 60, 1, 1000}};
    static const Away worse[] = {{1, 9, 8, 25, 0, 0}, {11, 9, 8, 25, 0, 0}, {21, 9, 5, 90, 0, 0}};
    static const Away more[] = {
        {1, 9, 5, 60, 0, 0}, {11, 9, 5, 60, 0, 0}, {41, 8, 5, 150, 0, 0}, {51, 8, 5, 150, 0, 0}};
    AwayRun r;

    /* raised by the window that ends as the wait's limit is reached */
    log_block();
    r = away_run("two windows of 25 ms, then one of 90", worse, 3, 60);
    log_block();
    CHECK(r.opens == 1 && r.period_ms > 99, "%d opens, %.0f ms a callback", r.opens, r.period_ms);
    CHECK(strstr(logged, "audio: 30 ms a callback is asked for, at a quiet moment or in 10 s") &&
              strstr(logged, "audio: 100 ms a callback is asked for, at a quiet moment or in 0 s"),
          "the wait left at a request is not the log's");

    r = away_run("a window of 100 ms, then two of 25", third, 3, 60);
    CHECK(r.opens == 1 && r.period_ms > 99, "%d opens, %.0f ms a callback", r.opens, r.period_ms);

    /* the app in the background, no step meanwhile */
    away_pause = 22;
    away_pause_s = 130;
    r = away_run("two bad windows, then 130 s in the background", two, 2, 180);
    CHECK(r.opens == 1 && r.period_ms > 99 && r.first >= 152000 && r.first <= 163000,
          "%d opens, %.0f ms a callback, the first after %d ms", r.opens, r.period_ms, r.first);
    /* a longer period in use is not taken for one long punctual, in the
       silence that would let the device be opened again at once */
    away_pause = 60;
    away_quiet = 1;
    r = away_run("late every second, 130 s in the background", always, 1, 260);
    CHECK(r.opens == 1 && r.period_ms > 69, "%d opens, %.0f ms a callback", r.opens, r.period_ms);
    away_pause = away_quiet = 0;

    /* a film limits the step, not the request */
    away_film = 22;
    away_film_s = 18;
    r = away_run("two bad windows, then a film of 18 s", two, 2, 60);
    CHECK(r.opens == 2 && r.period_ms > 99, "%d opens, %.0f ms a callback", r.opens, r.period_ms);

    /* 70 ms in use and 100 asked for: one step after the film, not two */
    away_film = 65;
    away_film_s = 15;
    log_block();
    r = away_run("100 ms asked for at 70, then a film of 15 s", more, 4, 120);
    log_block();
    away_film = away_film_s = 0;
    CHECK(r.opens == 3 && r.period_ms > 99, "%d opens, %.0f ms a callback", r.opens, r.period_ms);
    CHECK(strstr(logged,
                 "the film is over: the output opens again with 100 ms a callback, as asked "
                 "for before it") != NULL,
          "the log does not say why");
}

/* `l` at one window more, `lost` ms lost in it with ten callbacks later than
   any size; the size it asks for */
static int lead_window(IcoLead *l, uint64_t *t, uint64_t over[ICO_LEAD_SIZES], int64_t *total,
                       int lost)
{
    int size = l->size, i, k;

    for (i = 0; i < 100; i++) {
        if (i % 10 == 5) {
            *total += lost * 48 / 10;
            for (k = 0; k < ICO_LEAD_SIZES; k++) {
                over[k]++;
            }
        }
        *t += 100000000u;
        size = ico_lead_look(l, *t, over, *total, ICO_LEAD_SIZES - 1);
    }
    return size;
}

/* When the longest size is given up for good. */
static void test_given_up(void)
{
    static const Away hopeless[] = {{1, 1, 1, 400, 1, 1000}};
    AwayRun r;
    uint64_t over[ICO_LEAD_SIZES], t;
    IcoLead l;
    int64_t total;
    int i, n;

#define LEAD_FRESH()                                                                               \
    (memset(&l, 0, sizeof l), memset(over, 0, sizeof over), total = 0, t = 100000000u,             \
     (void)ico_lead_look(&l, t, over, total, ICO_LEAD_SIZES - 1))

    /* a freak window behind the request: windows that lose what the usual
       one did still end it */
    LEAD_FRESH();
    lead_window(&l, &t, over, &total, 1440);
    CHECK(lead_window(&l, &t, over, &total, 700) == ICO_LEAD_SIZES - 1, "no request");
    ico_lead_took(&l, ICO_LEAD_SIZES - 1);
    (void)ico_lead_look(&l, t, over, total, ICO_LEAD_SIZES - 1);
    for (n = 1; n <= 30 && lead_window(&l, &t, over, &total, 700) != 0; n++) {}
    printf("a freak, then the longest without use: given up after %d windows\n", n);
    CHECK(n <= 3, "given up after %d windows", n);

    /* a freak long before the request has no part in it */
    LEAD_FRESH();
    lead_window(&l, &t, over, &total, 1440);
    for (i = 0; i < 14; i++) {
        t += 10000000000u;
        ico_lead_look(&l, t, over, total, ICO_LEAD_SIZES - 1);
    }
    lead_window(&l, &t, over, &total, 700);
    lead_window(&l, &t, over, &total, 700);
    ico_lead_took(&l, ICO_LEAD_SIZES - 1);
    (void)ico_lead_look(&l, t, over, total, ICO_LEAD_SIZES - 1);
    for (n = 1; n <= 30 && lead_window(&l, &t, over, &total, 700) != 0; n++) {}
    CHECK(n == 2, "given up after %d windows", n);

    /* a small loss at the device's own, a large one at the next size: the
       longest, which loses a third of that, is kept */
    LEAD_FRESH();
    lead_window(&l, &t, over, &total, 100);
    lead_window(&l, &t, over, &total, 100);
    ico_lead_took(&l, 1);
    (void)ico_lead_look(&l, t, over, total, ICO_LEAD_SIZES - 1);
    lead_window(&l, &t, over, &total, 600);
    lead_window(&l, &t, over, &total, 600);
    ico_lead_took(&l, ICO_LEAD_SIZES - 1);
    (void)ico_lead_look(&l, t, over, total, ICO_LEAD_SIZES - 1);
    for (n = 1; n <= 30 && lead_window(&l, &t, over, &total, 200) != 0; n++) {}
    CHECK(n == 31, "given up after %d windows", n);

    /* a stretch that loses far more than the two behind the request: back to
       the device's own, and the rule goes on; the second time for good */
    LEAD_FRESH();
    for (i = 0; i < 2; i++) {
        lead_window(&l, &t, over, &total, 304);
        CHECK(lead_window(&l, &t, over, &total, 318) == ICO_LEAD_SIZES - 1, "round %d: no request",
              i + 1);
        ico_lead_took(&l, ICO_LEAD_SIZES - 1);
        (void)ico_lead_look(&l, t, over, total, ICO_LEAD_SIZES - 1);
        lead_window(&l, &t, over, &total, 1762);
        CHECK(lead_window(&l, &t, over, &total, 1762) == 0, "round %d: not given up", i + 1);
        ico_lead_took(&l, 0);
        CHECK(l.off == i, "round %d: off %d", i + 1, l.off);
        (void)ico_lead_look(&l, t, over, total, ICO_LEAD_SIZES - 1);
    }
    for (i = 0; i < 4; i++) {
        CHECK(lead_window(&l, &t, over, &total, 318) == 0, "asked for again after the second time");
    }

    /* 400 ms late every second with sound playing: there and back twice */
    log_block();
    r = away_run("a thread no period helps", hopeless, 1, 950);
    log_block();
    CHECK(r.opens == 4 && r.period_ms < 11, "%d opens, %.0f ms a callback", r.opens, r.period_ms);
    CHECK(strstr(logged, "did not help, one more try if sound goes on being lost: the") != NULL &&
              strstr(logged, "did not help again, so no further try on this device: the") != NULL,
          "the log does not tell the first time from the second");
#undef LEAD_FRESH
}

static void busy_start(void)
{
    ico_audio_host_set_busy(ICO_AUDIO_BUSY_START);
}

static void busy_load(void)
{
    ico_audio_host_set_busy(ICO_AUDIO_BUSY_LOAD);
}

static void busy_pipelines(void)
{
    ico_audio_host_set_busy(ICO_AUDIO_BUSY_PIPELINES);
}

static void busy_resume(void)
{
    ico_audio_sdl_pause(1);
    ico_audio_sdl_pause(0);
}

static void busy_device(void)
{
    ico_audio_sdl_busy(ICO_AUDIO_BUSY_DEVICE);
}

/* A bad window with something of the program's own in it is not one of the
   two; those without are, as ever. */
static void test_busy(void)
{
    static const struct {
        void (*event)(void);
        const char *says;
    } kinds[] = {
        {busy_start, "the game was starting in it, so it does not count"},
        {busy_load, "a stage was loaded in it, so it does not count"},
        {busy_pipelines, "graphics pipelines were made in it, so it does not count"},
        {busy_resume, "the sound came back from a pause in it, so it does not count"},
        {ico_audio_sdl_flush, "a save state was loaded in it, so it does not count"},
        {busy_device, "the sound moved to another device in it, so it does not count"},
    };

    static const Away two[] = {{1.5, 8, 5, 60, 80, 90}};
    static const Away on[] = {{1.5, 8, 5, 60, 80, 1000}};
    IcoBusyNote b = {0};
    AwayRun r;
    int i, k;

    log_block();
    plan_logs = 1;
    for (k = 0; k < 2; k++) {
        for (i = 0; i < 6; i++) {
            away_event = kinds[i].event;
            r = away_run(kinds[i].says, two, 1, 120);
            CHECK(r.opens == 0, "%s: %d opens", kinds[i].says, r.opens);
            log_block();
            CHECK((strstr(logged, kinds[i].says) != NULL) == (k == 0), "\"%s\" in round %d",
                  kinds[i].says, k + 1);
            CHECK(strstr(logged, "0 bad, 1 not counted, ") != NULL, "%s: not in the count",
                  kinds[i].says);
        }
    }
    plan_logs = 0;
    /* the starved machine: its next two windows act */
    r = away_run("a load in the first window, bad ones every 80 s", on, 1, 400);
    away_event = NULL;
    CHECK(r.opens == 1 && r.first >= 170000 && r.first <= 181000 && r.lost_after == 0.0,
          "%d opens, the first after %d ms, %.0f ms lost after it", r.opens, r.first, r.lost_after);

    /* what the host loop sees */
    CHECK(ico_busy_note(&b, 0, 0, 0) == ICO_AUDIO_BUSY_START, "before any stage");
    CHECK(ico_busy_note(&b, 1, 1, 0) == ICO_AUDIO_BUSY_START, "the first stage loads");
    CHECK(ico_busy_note(&b, 1, 0, 5) == ICO_AUDIO_BUSY_PIPELINES, "the first stage is up");
    CHECK(ico_busy_note(&b, 1, 0, 5) == 0, "the title");
    CHECK(ico_busy_note(&b, 1, 1, 5) == ICO_AUDIO_BUSY_LOAD, "it is left");
    CHECK(ico_busy_note(&b, 17, 1, 5) == ICO_AUDIO_BUSY_LOAD, "the next loads");
    CHECK(ico_busy_note(&b, 17, 0, 5) == 0, "the next is up");
    CHECK(ico_busy_note(&b, 18, 0, 5) == ICO_AUDIO_BUSY_LOAD, "a change between two looks");
    CHECK(ico_busy_note(&b, 18, 0, 0) == ICO_AUDIO_BUSY_PIPELINES, "a new renderer");
}

static void test_film(void)
{
    DevRun r;

    film_from = 45000;
    film_to = 60000;
    r = device_run(85000, OFTEN, 85000, 0, 1, 0);
    show_device("a film with a late thread", &r);
    printf("the film: %.0f ms a callback, %.0f ms rendered between two refills at most; %.0f ms "
           "after it\n",
           r.film_period, r.film_worst, r.period_ms);
    /* its ring holds 123 ms after a refill */
    CHECK(r.film_period > 49 && r.film_period < 51, "%.0f ms a callback in the film",
          r.film_period);
    CHECK(r.film_worst < 122, "%.0f ms rendered between two refills", r.film_worst);
    CHECK(r.period_ms > 99, "%.0f ms a callback after the film", r.period_ms);
    check_reason("the film is over: the output opens again with 100 ms");
    film_from = film_to = 0;
}

static void test_period(void)
{
    IcoLead l = {0};
    uint64_t over[ICO_LEAD_SIZES] = {0};
    DevRun r;
    int i;

    r = device_run(46000, OFTEN, 46000, 1, 1, 0);
    show_device("a late thread", &r);
    CHECK(r.dry > 20, "the script made the device dry %d times only", r.dry);
    CHECK(r.dry_after == 0, "dry %d times with the longer period", r.dry_after);
    CHECK(opens >= 1 && opens <= 3 && r.period_ms > 99.0 && r.period_ms < 101.0,
          "%d opens, %.1f ms a callback", opens, r.period_ms);
    CHECK(r.wrong == 0 && r.apart == 0, "%d wrong blocks, %d callbacks with the channels apart",
          r.wrong, r.apart);
    CHECK(r.behind <= LIMIT_TWO_MS, "a stream was %.0f ms behind the game", r.behind);

    r = device_run(165000, OFTEN, 34000, 0, 1, 1);
    show_device("a thread late for 34 s", &r);
    CHECK(opens == 2 && r.period_ms < 11.0, "%d opens, %.1f ms a callback after two minutes", opens,
          r.period_ms);

    own_only = 1;
    r = device_run(40000, OFTEN, 40000, 0, 1, 0);
    own_only = 0;
    show_device("a late thread, no longer period to be had", &r);
    CHECK(opens == 1 && r.period_ms < 11.0, "%d opens, %.1f ms a callback", opens, r.period_ms);
    /* the cut's 80 ms and the longest hole's 100 on top, at most */
    CHECK(r.wrong == 0 && r.behind <= 180, "%d wrong, a stream %.0f ms behind", r.wrong, r.behind);

    /* no help at the longest size, the second time: asked for until it is done */
    l.useless = 1;
    l.size = ICO_LEAD_SIZES - 1;
    l.up_most = l.up_least = 48000;
    for (i = 1; i <= 250; i++) {
        over[l.size] += i % 5 == 0;
        ico_lead_look(&l, (uint64_t)i * 100000000u, over, (int64_t)i * 480, l.size);
    }
    CHECK(ico_lead_look(&l, 25100000000u, over, 250 * 480, l.size) == 0 &&
              ico_lead_look(&l, 25200000000u, over, 250 * 480, l.size) == 0,
          "the way back was asked for once only");
    ico_lead_took(&l, 0);
    CHECK(l.off && l.size == 0, "off %d, size %d", l.off, l.size);
}

static void test_join(void)
{
    const Run a = run(5000, 0, 0, 0, 1);
    const Run b = run(5000, 1, 0, 0, 1);

    show("the join, punctual", &a);
    show("the join, late", &b);
    CHECK(a.step > 0 && b.step <= a.step + a.step / 2,
          "the largest step is %d with skips, %d without", b.step, a.step);
}

/* --- the log ------------------------------------------------------------------------ */

/* the number before `word` of the lost line, -1 without the line */
static double lost_number(const char *before)
{
    const char *line = strstr(logged, "audio: the device went without sound for ");
    const char *p = line != NULL ? strstr(line, before) : NULL;

    return p != NULL ? strtod(p + strlen(before), NULL) : -1.0;
}

static int slow_render; /* the renders that take 45 ms */

static void test_render(int16_t *frames, int count)
{
    device_render(frames, count);
    if (slow_render > 0) {
        slow_render--;
        sim_ns += 45000000u;
    }
}

static int hold_state;

static int SDLCALL lock_holder(void *user)
{
    (void)user;
    ico_audio_lock();
    __atomic_store_n(&hold_state, 1, __ATOMIC_RELEASE);
    while (__atomic_load_n(&hold_state, __ATOMIC_ACQUIRE) != 2) {
        SDL_Delay(1);
    }
    ico_audio_unlock();
    return 0;
}

static int test_log(void)
{
    SDL_Thread *t;
    Run r;
    double ms;
    int i;

    log_block();
    r = run(5000, 1, 0, 0, 0);
    log_block();
    printf("%s", logged);
    ms = lost_number("audio: the device went without sound for ");
    CHECK(ms > r.lost_ms * 0.95 && ms < r.lost_ms * 1.05, "%.0f ms logged, %.0f lost", ms,
          r.lost_ms);
    CHECK(strstr(logged, " 0 followed a callback") != NULL, "a callback called long");
    CHECK(strstr(logged, "ms behind the game") != NULL, "no place of the stream");

    r = run(5000, 0, 0, 0, 0);
    log_block();
    CHECK(strstr(logged, "audio: ") != NULL && lost_number("audio: ") < 0,
          "a lost line after a punctual block");

    /* the callback's own run */
    restart(0);
    for (i = 0; i < 100; i++) {
        const uint64_t at = sim_ns;

        slow_render = i == 50;
        ico_audio_sdl_game_step(TAKE);
        SDL_GetAudioStreamData(stream, dev, (int)sizeof dev);
        sim_ns = sim_ns > at + 10000000u ? sim_ns : at + 10000000u;
    }
    log_block();
    printf("%s", logged);
    CHECK(strstr(logged, " 1 followed a callback") != NULL, "the long callback is not named");

    /* the lock held elsewhere while a callback comes late */
    t = SDL_CreateThread(lock_holder, "holder", NULL);
    while (__atomic_load_n(&hold_state, __ATOMIC_ACQUIRE) != 1) {
        SDL_Delay(1);
    }
    sim_ns += 40000000u;
    sim_creep = 200000;
    ico_audio_sdl_game_step(TAKE);
    SDL_GetAudioStreamData(stream, dev, (int)sizeof dev);
    sim_creep = 0;
    __atomic_store_n(&hold_state, 2, __ATOMIC_RELEASE);
    SDL_WaitThread(t, NULL);
    log_block();
    printf("%s", logged);
    CHECK(strstr(logged, "held by lock_holder") != NULL, "the lock's holder is not named");

    /* the failures above, where they can be read */
    if (ico_check_failures != 0) {
        FILE *f = fopen(LOG_FILE, "rb");

        while (f != NULL && fgets(logged, (int)sizeof logged, f) != NULL) {
            if (strncmp(logged, "FAIL", 4) == 0) {
                printf("%s", logged);
            }
        }
        if (f != NULL) {
            fclose(f);
        }
    }
    return 0;
}

int main(void)
{
    const SDL_AudioSpec spec = {SDL_AUDIO_S16LE, CHANNELS, RATE};

    if (!SDL_Init(0)) {
        fprintf(stderr, "audio_follow_test: SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    if (freopen(LOG_FILE, "w", stderr) == NULL) {
        printf("cannot write " LOG_FILE "\n");
        return 1;
    }
    open_hook = sim_open;
    stream = SDL_CreateAudioStream(&spec, &spec);
    if (stream == NULL || lock_create() != 0) {
        fprintf(stderr, "audio_follow_test: SDL stream or mutex: %s\n", SDL_GetError());
        return 1;
    }
    pull_render = test_render;
    SDL_SetAudioStreamGetCallback(stream, pull_cb, NULL);
    ico_audio_set_volume(1.0);

    test_late();
    test_punctual();
    test_now_and_then();
    test_waits();
    test_when();
    test_single_windows();
    test_request_stands();
    test_given_up();
    test_busy();
    test_parts();
    test_period();
    test_film();
    test_join();
    if (test_log() != 0) {
        ico_check_failures++;
    }

    SDL_DestroyAudioStream(stream);
    stream = NULL;
    lock_destroy();
    pull_render = NULL;
    SDL_Quit();
    printf("audio_follow_test: %d failure(s)\n", ico_check_failures);
    return ico_check_summary("audio_follow_test");
}
