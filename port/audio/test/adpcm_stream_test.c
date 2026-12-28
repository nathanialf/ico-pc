/*
 * port/audio/test/adpcm_stream_test.c
 *
 * The game's ADPCM streams through the real driver: the game's own
 * adpcm_init.c (open, the ring refills, the tick's pitch, fade and loop
 * count, the close) on the real Sg sequencer (sce/libsndn2/sound.c), the
 * SNDN2DRV host (sndn2_host.c, stream.c) and the software SPU2, with only
 * the game's sound-data table, its SPU channel allocator and the disc
 * reader stood in for.  The disc reader serves synthesized ADPCM: every
 * stream is a square wave (filter 0, 14 samples at +7 then 14 at -7 a
 * block) at a shift of its own, so each stream's level in the mix is
 * known and a stream that plays silently shows.
 *
 * One simulated vsync (50 Hz) is, in the game's order: the SPU2 renders
 * 960 frames, the disc reader runs each background request once
 * (iosCdvdBackGroundMgr), soundVBlank runs adpcmTickProc2 for each open
 * stream, and the sound thread's SgCalledTickProc sends the packet page.
 *
 *   1. reopen after a fade (issue 101): a stream faded out to its close,
 *      then a new stream on the same two voices: its VOL is 0x3FFF, its
 *      ENVX rises, and it is heard at its own level;
 *   2. the ending's shape: six streams, each opened while the one before
 *      plays and that one closed at once, slots and voice pairs
 *      alternating; each stream's level, alone, against its amplitude;
 *      the log watch's lines for every stream;
 *   3. a stream of about a minute: stream 43's length (ed1, the first of
 *      the silent four: 57.8 s, 1423 sectors) at 1x pitch with loopNum 1:
 *      7 wraps of the 0x5C000 IOP ring, no 10 ms of silence from the key-on
 *      to the close, the close at the file's length, the half-way line.
 *      About 2,900 vsyncs.  The SPU2 renders 48 voices whatever their
 *      envelope, about 0.8 ms a vsync here, so this part takes about 2.4 s
 *      (the sea song's 265.6 s ran 13,254 vsyncs in 10.8 s with the same
 *      result: 35 wraps, no silence, the close 0.5 s before the file's
 *      end); the test prints its wall time.
 *   4. the save screen's music against the start-up screen's player
 *      (issue 252): one file, a sine near full scale, opened as the save
 *      screen opens Heal (a stereo stream, layout_action.c
 *      openLayoutVoice) and played through the game's mix with the Music
 *      volume on the voices (mix_gain.h) and the Master volume on the
 *      output (ico_audio_scale, as out_sdl.c applies it), and the same
 *      bytes through the start-up screen's decoder at its level
 *      (start_music.h start_music_level): the RMS and the peak of the two,
 *      each channel, within LEVEL_TOLERANCE of each other at Master and
 *      Music 100 %, 50 % and 60 %, and 30 % and 100 %; neither clips.
 *   5. a start and the refills when several driver ticks fall between two
 *      renders: output devices of 10 to 170 ms a call, and a game that steps
 *      two to six vsyncs at once, also at its full speed in uneven bursts as
 *      slow pictures make it.  The file's blocks are numbered (each 28
 *      samples of one value, a sequence without a period), so what is heard
 *      is held against the file block by block, and every start against the
 *      plain run sample by sample.  The voices have played before and stand
 *      anywhere in their ring; one stream, or two at once.  Then the close
 *      at the file's length, a save state made at each tick of a start and
 *      loaded later, and the log's words and counts of all this.
 *   6. a render, or a gap between two ticks, longer than a half of the ring:
 *      the refill cannot be there in time, and the stream waits in silence
 *      and goes on: every block of the file once and in order, both channels
 *      together, the silence as long as the log says; also from a save state
 *      made while it waits.
 *   7. the stream watches after a save state's load (Game speed's voice rule
 *      reads them): a stream that ended after the save plays again and is
 *      watched again, under a new open; one saved before its key-on once it is
 *      keyed on; without the game's list (stream_watch.h) none is.
 *
 * Exit status 0 when every check passes.
 */
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../../../ico2/fumi/sound/adpcm_init.c"

#include "audio_host.h"
#include "iop_ram.h"
#include "mix_gain.h"
#include "sif_host.h"
#include "sndn2_host.h"
#include "spu2.h"
#include "spu2_internal.h"
#include "spu2_sd.h"
#include "start_music.h"
#include "state_port.h"
#include "state_registry.h"
#include "stream_watch.h"

static int failures;
static int checks;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        checks++;                                                                                  \
        if (!(cond)) {                                                                             \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* --- the stream files --------------------------------------------------------- */

/* the level case's file (4.): a sine, not a square */
#define LEVEL_FILE 49
/* the numbered blocks (5.), silence, and the numbered blocks cut short */
#define BLOCK_FILE 50
#define SILENT_FILE 51
#define SHORT_FILE 52

/* the ending's streams, their lengths in sectors as on the disc (ed1..ed4,
   the sea song) and two more for the shape; pitch 44100 is 1x */
const AdpcmDataRec adpcmFile[64] = {
    [43] = {.sectors = 1423, .pitch = 44100, .channels = 2},
    [44] = {.sectors = 1324, .pitch = 44100, .channels = 2},
    [45] = {.sectors = 379, .pitch = 44100, .channels = 2},
    [46] = {.sectors = 1056, .pitch = 44100, .channels = 2},
    [47] = {.sectors = 6536, .pitch = 44100, .channels = 2},
    [48] = {.sectors = 600, .pitch = 44100, .channels = 2},
    [LEVEL_FILE] = {.sectors = 600, .pitch = 44100, .channels = 2},
    [BLOCK_FILE] = {.sectors = 600, .pitch = 48000, .channels = 2},
    [SILENT_FILE] = {.sectors = 600, .pitch = 48000, .channels = 2},
    [SHORT_FILE] = {.sectors = 40, .pitch = 48000, .channels = 2},
};

/* the stream's square: amplitude (7 << 12) >> shift */
static int stream_shift(int no)
{
    return 2 + (no % 3); /* 43: 3, 44: 4, 45: 2, ... */
}

/* The level case's file: filter 0 at shift 0, so a sample is its nibble
   times 4096; a sine of 56 samples (two blocks, 787.5 Hz at 44.1 kHz) with
   its peak at nibble 7, 28672 or 87.5 % of full scale.  A channel's bytes
   come 1024 at a time (64 blocks), so the wave runs on across the sectors
   and both channels carry it. */
static uint8_t level_file_byte(uint32_t off)
{
    const uint32_t b = off & 15;
    const uint32_t k = ((off >> 4) & 1) * 28 + (b - 2) * 2;
    int lo, hi;

    if (b < 2) {
        return 0; /* shift 0, filter 0; no flags */
    }
    lo = (int)__builtin_lround(7.0 * __builtin_sin(2.0 * 3.14159265358979323846 * k / 56.0));
    hi = (int)__builtin_lround(7.0 * __builtin_sin(2.0 * 3.14159265358979323846 * (k + 1) / 56.0));
    return (uint8_t)((lo & 15) | ((hi & 15) << 4));
}

/* The numbered blocks: block `k` of channel `ch` is 28 samples of one value,
   512 times this (-7..7), a sequence without a period in the lengths heard. */
static int block_value(int ch, uint32_t k)
{
    uint32_t h = (k * 2u + (uint32_t)ch + 1u) * 2654435761u;

    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return (int)(h % 15u) - 7;
}

/* two channels, 0x400 bytes (64 blocks) of each in turn */
static uint8_t block_file_byte(uint32_t off)
{
    const uint32_t b = off & 15;
    const uint32_t k = (off >> 11) * 64 + ((off & 0x3FF) >> 4);

    if (b < 2) {
        return b == 0 ? 3 : 0; /* shift 3, filter 0; no flags */
    }
    return (uint8_t)((block_value((int)(off >> 10 & 1), k) & 15) * 0x11);
}

/* byte `off` of stream `no`'s file: 16-byte blocks of shift, flags 0 and
   14 bytes of nibbles (+7 in the first seven bytes, -7 = 9 in the rest) */
static uint8_t file_byte(int no, uint32_t off)
{
    uint32_t b = off & 15;

    if (no == LEVEL_FILE) {
        return level_file_byte(off);
    }
    if (no == BLOCK_FILE || no == SHORT_FILE) {
        return block_file_byte(off);
    }
    if (no == SILENT_FILE) {
        return 0;
    }
    if (b == 0) {
        return (uint8_t)stream_shift(no);
    }
    if (b == 1) {
        return 0;
    }
    return b < 9 ? 0x77 : 0x99;
}

/* --- the game's sound-data table and SPU channels (s_init.c's rules) ------------ */

static SqEntry sqTbl[16];
static long long chMask;

SqEntry *soundDataAreaGet(int no, int bank, int mode, int seg)
{
    int i;

    for (i = 0; i < 16; i++) {
        if (*(int *)&sqTbl[i] == 0) {
            memset(&sqTbl[i], 0, sizeof sqTbl[i]);
            sqTbl[i].num = (unsigned short)no;
            sqTbl[i].bank = (unsigned short)bank;
            sqTbl[i].mode = (unsigned short)mode;
            sqTbl[i].seg = (unsigned short)seg;
            return &sqTbl[i];
        }
    }
    return 0;
}

SqEntry *soundDataAreaSearch(int *pk)
{
    int i;

    for (i = 0; i < 16; i++) {
        if (*(int *)&sqTbl[i] == *pk) {
            return &sqTbl[i];
        }
    }
    return 0;
}

void soundDataClose(SqEntry *self)
{
    if (self->mode == 2) {
        AdpcmClose(self);
    }
    *(int *)self = 0;
}

int soundBufAdpcmChAlloc(SqEntry *self, int *chp)
{
    int ch;

    for (ch = 0; ch < 4 && (chMask >> ch & 1) != 0; ch++) {}
    CHECK(ch < 4);
    self->spu.chMask |= 1LL << ch;
    chMask |= 1LL << ch;
    *chp = ch;
    return 0x1E0000 + (ch << 14);
}

void soundBufAdpcmFree(SqEntry *self)
{
    chMask &= ~self->spu.chMask;
    self->spu.chMask = 0;
}

int soundOutputModeGet(void)
{
    return 0; /* stereo */
}

int Ee2Iop(ICO_WORD ee, int iop, int size)
{
    (void)ee;
    (void)iop;
    (void)size;
    return 0;
}

int iosSifAllocIopHeapDebug(int size, const char *file, int line)
{
    (void)file;
    (void)line;
    return (int)ico_iop_heap_alloc((uint32_t)size);
}

void __assert(const char *f, int l, const char *e)
{
    printf("FAIL: assert %s:%d %s\n", f, l, e);
    failures++;
}

void debug_assert(const char *f, int l)
{
    (void)f;
    (void)l;
}

void debug_StdPrintfDummy(const char *fmt, ...)
{
    (void)fmt;
}

/* --- the disc reader (fumi/ios/cdvd.c's background manager) ---------------------- */

static CdvdBgReq bgTbl[7];

int iosCdvdDiskStatusGet(void)
{
    return 0;
}

static int file_of(const char *name)
{
    return (int)((const AdpcmDataRec *)(const void *)name - adpcmFile);
}

CdvdBgReq *iosCdvdBackGroundMgrAdd(const char *name, void *readFunc, void *readArg, void *readyFunc,
                                   void *resumeFunc, void *cbArg, void *closeFunc, void *closeArg)
{
    int i;

    for (i = 0; i < 7; i++) {
        CdvdBgReq *bg = &bgTbl[i];

        if (bg->name[0] == 0) {
            int no = file_of(name);

            memset(bg, 0, sizeof *bg);
            snprintf(bg->name, sizeof bg->name, "stream%d", no);
            bg->readFunc = (int (*)(CdvdBgReq *, void *))readFunc;
            bg->readArg = readArg;
            bg->readyFunc = (void (*)(CdvdBgReq *, void *, int))readyFunc;
            bg->resumeFunc = (void (*)(CdvdBgReq *, void *))resumeFunc;
            bg->cbArg = cbArg;
            bg->closeFunc = (int (*)(CdvdBgReq *, void *))closeFunc;
            bg->closeArg = closeArg;
            bg->size = adpcmFile[no].sectors << 11;
            bg->lsn = no; /* the file's number: file_byte's key */
            return bg;
        }
    }
    CHECK(0);
    return &bgTbl[0];
}

void iosCdvdBackGroundMgrDelete(CdvdBgReq *self)
{
    self->name[0] = 0;
}

void iosCdvdBackGroundMgrSeek(CdvdBgReq *self, int val)
{
    self->pos = val;
}

/* the file's bytes from pos into IOP RAM at `buf` (an IOP address) */
int iosCdvdBackGroundReadIOPm(CdvdBgReq *self, void *buf, int size)
{
    uint32_t iop = (uint32_t)(uintptr_t)buf;
    uint8_t *dst;
    int k;

    CHECK(ico_iop_range_ok(iop, (uint32_t)size));
    dst = ico_iop_ptr(iop);
    for (k = 0; k < size; k++) {
        dst[k] = file_byte(self->lsn, (uint32_t)(self->pos + k));
    }
    self->pos += size;
    return !(self->pos < self->size);
}

static void bg_run(void)
{
    int i;

    for (i = 6; i >= 0; i--) {
        CdvdBgReq *bg = &bgTbl[i];

        if (bg->name[0] != 0 && bg->readFunc != 0 && bg->readFunc(bg, bg->readArg) > 0) {
            bg->readFunc = 0;
        }
    }
}

/* --- the vsync and the output --------------------------------------------------- */

static unsigned long vsyncs;

/* the mix of the vsync just rendered */
static int16_t mixbuf[960 * 2];

/* the game's part of a vsync */
static void game_vsync(void)
{
    int i;

    vsyncs++;
    bg_run();
    for (i = 0; i < 16; i++) {
        if (sqTbl[i].bank == 0x11 && sqTbl[i].mode == 2 && sqTbl[i].stream != NULL) {
            adpcmTickProc2(&sqTbl[i]);
        }
    }
    SgCalledTickProc();
}

static void vsync(void)
{
    spu2_render(mixbuf, 960);
    game_vsync();
}

/* RMS of the louder channel over frames [a, b) of the vsync's mix */
static double rms(int a, int b)
{
    double s[2] = {0, 0};
    int i;

    for (i = a; i < b; i++) {
        s[0] += (double)mixbuf[2 * i] * mixbuf[2 * i];
        s[1] += (double)mixbuf[2 * i + 1] * mixbuf[2 * i + 1];
    }
    return __builtin_sqrt((s[0] > s[1] ? s[0] : s[1]) / (b - a));
}

/* `n` vsyncs; the RMS over them */
static double run(int n)
{
    double sum = 0;
    int i;

    for (i = 0; i < n; i++) {
        double r;

        vsync();
        r = rms(0, 960);
        sum += r * r;
    }
    return n > 0 ? __builtin_sqrt(sum / n) : 0;
}

/* the request daemon's open: AdpcmOpen, the ring's first fill, then
   AdpcmOpenSync and AdpcmPlay */
static SqEntry *open_stream_by(int no, int loopNum, void (*step)(void))
{
    AdpcmOpenReq req;
    SqEntry *e;
    int t;

    memset(&req, 0, sizeof req);
    AdpcmOpen(&req, no, 0, loopNum);
    CHECK(req.bg != 0);
    for (t = 0; t < 10; t++) {
        e = AdpcmOpenSync(&req);
        if (e != (SqEntry *)-1) {
            break;
        }
        step();
    }
    CHECK(e != NULL && e != (SqEntry *)-1);
    AdpcmPlay(e->stream);
    return e;
}

static SqEntry *open_stream(int no, int loopNum)
{
    return open_stream_by(no, loopNum, vsync);
}

static int vol(int v, int right)
{
    return spu2_sd_get_param(
        (uint16_t)((right ? SPU2_SD_VPARAM_VOLR : SPU2_SD_VPARAM_VOLL) | SPU2_SD_VOICE(0, v)));
}

static int envx(int v)
{
    return spu2_sd_get_param((uint16_t)(SPU2_SD_VPARAM_ENVX | SPU2_SD_VOICE(0, v))) & 0x7FFF;
}

/* --- the log watch's lines ------------------------------------------------------- */

static char lines[64][200];
static int nlines;
static int quiet_lines; /* kept, not printed */

static void catch_line(const char *line)
{
    if (nlines < 64) {
        snprintf(lines[nlines], sizeof lines[0], "%s", line);
    }
    nlines++;
    if (!quiet_lines) {
        printf("  log: %s\n", line);
    }
}

static int has_line(const char *prefix)
{
    int i;

    for (i = 0; i < nlines && i < 64; i++) {
        if (strncmp(lines[i], prefix, strlen(prefix)) == 0) {
            return 1;
        }
    }
    return 0;
}

static void power_on(void)
{
    ico_sif_host_reset();
    ico_sndn2_host_reset();
    ico_audio_stream_log_sink(catch_line);
    nlines = 0;
    memset(sqTbl, 0, sizeof sqTbl);
    memset(bgTbl, 0, sizeof bgTbl);
    chMask = 0;
    vsyncs = 0;
    CHECK(SgSndn2RemoteInit() == 0);
    SgInit();
    /* s_init.c's sound init: the master volumes the game sets once the
       sound is up */
    SgSetMasterVol(0, 0x3FFF, 0x3FFF);
    SgSetMasterVol(1, 0x3FFF, 0x3FFF);
    AdpcmStreamInit();
    CHECK(adpcmSpuSlot[0] == 0 && adpcmSpuSlot[1] == 1 && adpcmSpuSlot[2] == 2 &&
          adpcmSpuSlot[3] == 3);
    SgCalledTickProc();
}

/* --- 1. reopen after a fade --------------------------------------------------- */

static void test_reopen_after_fade(void)
{
    SqEntry *a;
    SqEntry *b;
    double ra;
    double rb;
    int t;
    int rose = 0;

    printf("1. reopen after a fade\n");
    power_on();
    a = open_stream(43, 0);
    ra = run(100);
    CHECK(ra > 300);
    /* the fade the request daemon starts (AdpcmFadeCloseAll), 0x200 a tick:
       32 ticks from 0x3FFF to the close */
    AdpcmFadeCloseAll(0x200);
    for (t = 0; t < 60 && adpcmStream[0].used != 0; t++) {
        vsync();
    }
    CHECK(adpcmStream[0].used == 0);
    CHECK(a->num == 0); /* closed */
    run(2);
    CHECK(vol(0, 0) < 0x400); /* the fade's last step stays in the register */
    b = open_stream(44, 0);
    CHECK(b->stream->ch[0] == 0 && b->stream->ch[1] == 1); /* the faded voices */
    vsync();
    spu2_apply_pending();
    CHECK(vol(0, 0) == 0x3FFF && vol(0, 1) == 0);
    CHECK(vol(1, 0) == 0 && vol(1, 1) == 0x3FFF);
    for (t = 0; t < 10; t++) {
        vsync();
        if (envx(0) > 0x4000 && envx(1) > 0x4000) {
            rose = 1;
            break;
        }
    }
    CHECK(rose);
    rb = run(100);
    /* 44's square is half 43's (shift 4 against 3) */
    printf("   43 rms %.0f, 44 after the fade rms %.0f\n", ra, rb);
    CHECK(rb > 0.35 * ra && rb < 0.65 * ra);
    CHECK(has_line("adpcm: 43 voices 0,1 vol 3fff/3fff env "));
    CHECK(has_line("adpcm: 43 at close: voices 0,1 vol "));
    CHECK(has_line("adpcm: 44 voices 0,1 vol 3fff/3fff env "));
    soundDataClose(b);
    run(3);
}

/* --- 2. the ending's shape ------------------------------------------------------ */

static void test_ending_shape(void)
{
    static const int order[] = {43, 44, 45, 46, 47, 48};
    double ratio[6];
    SqEntry *prev = NULL;
    char want[64];
    int k;

    printf("2. the ending's shape\n");
    power_on();
    for (k = 0; k < 6; k++) {
        int no = order[k];
        SqEntry *e = open_stream(no, 1);
        int amp = (7 << 12) >> stream_shift(no);
        double r;

        CHECK(adpcmNo[k & 1] == no);
        CHECK(e->stream->ch[0] == (k & 1) * 2);
        run(5);
        if (prev != NULL) {
            soundDataClose(prev); /* the scene cut: "now" */
        }
        run(10); /* the closed stream's release */
        r = run(75);
        ratio[k] = r / amp;
        printf("   stream %d alone: rms %.0f (square %d, ratio %.3f)\n", no, r, amp, ratio[k]);
        CHECK(r > 100);
        if (k == 0 || k == 1) {
            char hb[160];

            /* the heartbeat's part: the slot just opened, the other closed */
            ico_audio_stream_status(hb, sizeof hb);
            printf("   heartbeat: %s\n", hb);
            CHECK(strcmp(hb, k == 0 ? "adpcm: 43@0 vol 3fff/3fff env 7fff/7fff, -"
                                    : "adpcm: -, 44@2 vol 3fff/3fff env 7fff/7fff") == 0);
            /* the same for Game speed: the stream playing, by its open */
            {
                static unsigned int before;
                int at = 0;
                const unsigned int open = ico_audio_stream_keyed(k & 1, &at);

                CHECK(open > before && at == no);
                CHECK(ico_audio_stream_keyed((k & 1) ^ 1, &at) == 0);
                before = open;
            }
        }
        prev = e;
    }
    for (k = 1; k < 6; k++) {
        CHECK(ratio[k] > 0.8 * ratio[0] && ratio[k] < 1.2 * ratio[0]);
    }
    for (k = 0; k < 6; k++) {
        int v = (k & 1) * 2;

        snprintf(want, sizeof want, "adpcm: %d voices %d,%d vol 3fff/3fff env ", order[k], v,
                 v + 1);
        CHECK(has_line(want));
        if (k < 5) {
            snprintf(want, sizeof want, "adpcm: %d at close: voices %d,%d vol 3fff/3fff env ",
                     order[k], v, v + 1);
            CHECK(has_line(want));
        }
    }
    soundDataClose(prev);
    run(3);
}

/* --- 3. a stream of minutes ------------------------------------------------------ */

static void test_long_stream(void)
{
    const int no = 43;
    const double bytes = (double)(adpcmFile[no].sectors << 11);
    /* 28 samples in 16 bytes a channel, two channels, at 44.1 kHz */
    const double secs = bytes / (44100.0 / 28 * 16 * 2);
    SqEntry *e;
    uint32_t last = 0;
    int wraps = 0;
    long keyon = -1;
    long closed = -1;
    int quiet = 0;
    long t;
    clock_t c0 = clock();

    printf("3. a stream of %.1f s\n", secs);
    power_on();
    e = open_stream(no, 1);
    for (t = 0; t < (long)(secs * 50) + 200; t++) {
        uint32_t at;
        int w;

        vsync();
        if (adpcmStream[0].used == 0) {
            closed = (long)vsyncs;
            break;
        }
        at = (uint32_t)SgStAdpcmIopReadAddr(e->stream->ch[0]);
        if (at < last) {
            wraps++;
        }
        last = at;
        if (keyon < 0 && envx(0) > 0) {
            keyon = (long)vsyncs;
        }
        /* every 10 ms after the first vsync of sound */
        for (w = 0; keyon >= 0 && (long)vsyncs > keyon && w < 960; w += 480) {
            if (rms(w, w + 480) < 100) {
                quiet++;
            }
        }
    }
    printf("   key-on at vsync %ld, closed at vsync %ld (%.2f s; the file %.2f s), %d ring wraps, "
           "%d quiet 10 ms windows, %.2f s wall\n",
           keyon, closed, closed / 50.0, secs, wraps, quiet,
           (double)(clock() - c0) / CLOCKS_PER_SEC);
    CHECK(keyon >= 0 && keyon < 10);
    CHECK(closed > 0);
    /* the close lands at the file's length: the read address the loop count
       follows leads the voice by at most the ring's prefill */
    CHECK(closed / 50.0 > secs - 2.0 && closed / 50.0 < secs + 1.0);
    CHECK(wraps >= (int)(bytes / 0x5C000) - 1);
    CHECK(quiet == 0);
    CHECK(has_line("adpcm: 43 voices 0,1 vol 3fff/3fff env "));
    CHECK(has_line("adpcm: 43 at half: voices 0,1 vol 3fff/3fff env "));
    CHECK(has_line("adpcm: 43 at close: voices 0,1 vol 3fff/3fff env "));
}

/* --- 4. the save screen's music against the start-up screen's player ------------- */

/* how far apart the two paths' RMS and peak may be, of the start-up
   player's.  The game's mix is the lower by its three fixed gains just
   under one (the envelope 0x7FFF, the voice volume 0x7FFE and the master
   volume 0x7FFE of 0x8000), the SPU2's interpolation from 44.1 to 48 kHz,
   and the rounding of the Music volume to 1/4096 and the Master volume to
   1/256 */
#define LEVEL_TOLERANCE 0.01

typedef struct Loud {
    double rms[2];
    int peak[2];
    int clipped;
} Loud;

static void loud_add(Loud *l, double sum[2], const int16_t *frames, int n)
{
    int i, ch;

    for (i = 0; i < n; i++) {
        for (ch = 0; ch < 2; ch++) {
            const int v = frames[2 * i + ch];
            const int a = v < 0 ? -v : v;

            sum[ch] += (double)v * v;
            l->peak[ch] = a > l->peak[ch] ? a : l->peak[ch];
            l->clipped += a >= 32767;
        }
    }
}

static int level_read(void *user, uint64_t off, void *dst, size_t n)
{
    size_t i;

    (void)user;
    for (i = 0; i < n; i++) {
        ((uint8_t *)dst)[i] = file_byte(LEVEL_FILE, (uint32_t)(off + i));
    }
    return 0;
}

/* one second of the file through the game's mix under the two volumes */
static Loud level_game(double master, double music)
{
    static int16_t out[960 * 2];
    double sum[2] = {0, 0};
    Loud l;
    SqEntry *e;
    int t;

    memset(&l, 0, sizeof l);
    power_on();
    ico_audio_set_gain(ICO_AUDIO_CAT_MUSIC, music); /* Options > Audio > Music volume */
    ico_audio_set_volume(master);                   /* Options > Audio > Volume */
    e = open_stream(LEVEL_FILE, 0);
    run(25); /* the key-on and the envelope's rise */
    CHECK(envx(0) == 0x7FFF && envx(1) == 0x7FFF);
    for (t = 0; t < 50; t++) {
        vsync();
        ico_audio_scale(out, mixbuf, 960 * 2, ico_audio_volume_q8());
        loud_add(&l, sum, out, 960);
    }
    l.rms[0] = __builtin_sqrt(sum[0] / (50 * 960));
    l.rms[1] = __builtin_sqrt(sum[1] / (50 * 960));
    soundDataClose(e);
    run(3);
    ico_audio_set_gain(ICO_AUDIO_CAT_MUSIC, 1.0);
    ico_audio_set_volume(1.0);
    return l;
}

/* one second of the same file through the start-up screen's player */
static Loud level_start(double master, double music)
{
    static StartMusicDecoder d;
    static int16_t chunk[1024 * 2];
    const double lv = start_music_level(master, music);
    double sum[2] = {0, 0};
    StartMusicTrack t;
    int frames = 0;
    Loud l;

    memset(&l, 0, sizeof l);
    memset(&t, 0, sizeof t);
    snprintf(t.path, sizeof t.path, "level.int");
    t.name = t.path;
    t.pass = (uint32_t)adpcmFile[LEVEL_FILE].sectors << 11;
    t.pitch = adpcmFile[LEVEL_FILE].pitch;
    t.channels = adpcmFile[LEVEL_FILE].channels;
    start_music_decoder_init(&d, &t, level_read, NULL);
    while (frames < 44100) {
        const int n = 44100 - frames < 1024 ? 44100 - frames : 1024;

        CHECK(start_music_decode(&d, chunk, n) == n);
        start_music_apply_gain(chunk, n, lv, lv);
        loud_add(&l, sum, chunk, n);
        frames += n;
    }
    l.rms[0] = __builtin_sqrt(sum[0] / frames);
    l.rms[1] = __builtin_sqrt(sum[1] / frames);
    return l;
}

static void test_level_against_start_music(void)
{
    static const double k_set[][2] = {{1.0, 1.0}, {0.5, 0.6}, {0.3, 1.0}};
    size_t i;
    int ch;

    printf("4. the save screen's music against the start-up screen's player\n");
    for (i = 0; i < sizeof k_set / sizeof k_set[0]; i++) {
        const double master = k_set[i][0], music = k_set[i][1];
        const Loud g = level_game(master, music);
        const Loud s = level_start(master, music);

        printf("   Master %.0f %% Music %.0f %%: the game's mix rms %.1f / %.1f peak %d / %d, "
               "the start-up player rms %.1f / %.1f peak %d / %d (rms ratio %.4f, peak ratio "
               "%.4f)\n",
               master * 100, music * 100, g.rms[0], g.rms[1], g.peak[0], g.peak[1], s.rms[0],
               s.rms[1], s.peak[0], s.peak[1], g.rms[0] / s.rms[0], (double)g.peak[0] / s.peak[0]);
        for (ch = 0; ch < 2; ch++) {
            CHECK(s.rms[ch] > 1000.0 * master * music);
            CHECK(__builtin_fabs(g.rms[ch] / s.rms[ch] - 1.0) <= LEVEL_TOLERANCE);
            CHECK(__builtin_fabs((double)g.peak[ch] / s.peak[ch] - 1.0) <= LEVEL_TOLERANCE);
        }
        CHECK(g.clipped == 0 && s.clipped == 0);
        if (i == 0) {
            /* at 100 % and 100 % the start-up player's samples are the
               file's: the sine's peak, 7 * 4096 */
            CHECK(START_MUSIC_LEVEL == 1.0 && s.peak[0] == 28672 && s.peak[1] == 28672);
        }
    }
}

/* --- 5. a start and the refills against the device's period ----------------------- */

/* half a voice's ring at 48 kHz, frames: 0x2000 bytes */
#define HALF_FRAMES (0x2000 / 16 * 28)

/* An output device that asks for `period` frames at a time, and a game that
   steps `burst` vsyncs at once: the sound chip renders only at the device's
   calls, so several driver ticks can fall between two renders. */
static struct {
    int period, burst;
    int left, bursts; /* vsyncs still to come of this burst, bursts so far */
    long now;         /* this burst's time, frames */
    long tick;        /* vsyncs since dev_begin */
    long next;        /* the next call's time, frames */
    int frames;       /* captured since dev_begin */
    int begun[4];     /* the captured frame a voice's last key-on sounds from, -1 */
    int old_half[4];  /* where the sound before stood then */
    int stood[3];     /* the starts that found it in half 1, 2 */
    int16_t cap[2 * 48000 * 4];
} D;

/* `burst` of a game whose pictures are slow and uneven: it runs its full 60
   vsyncs, 30 steps, a second, in bursts of 2 to 6 vsyncs, one a picture */
#define SLOW_PICTURES 0
/* a game that steps every vsync alone and stands still for 30 of them after
   every 24th, never caught up */
#define STALLS (-1)

static int half_of(int v)
{
    const uint32_t nax =
        spu2_sd_get_addr((uint16_t)(SPU2_SD_VADDR_NAX | SPU2_SD_VOICE(0, v) | 0x40));

    return nax < 0x1E0000u + ((uint32_t)v << 14) + 0x2000u ? 1 : 2;
}

static void dev_begin(int period, int burst, int phase)
{
    D.period = period;
    D.burst = burst;
    D.tick = 0;
    D.left = D.bursts = 0;
    D.now = 0;
    D.next = phase;
    D.frames = 0;
    memset(D.begun, 0xFF, sizeof D.begun);
}

static void dev_vsync(void)
{
    static const int k_slow[] = {4, 2, 6, 3, 5, 4, 6, 2};
    int v;

    if (D.left == 0 && D.burst == STALLS) {
        D.left = 1;
        D.now += ++D.bursts % 24 == 0 ? 31 * 960 : 960;
    } else if (D.left == 0) {
        D.left = D.burst != SLOW_PICTURES ? D.burst : k_slow[D.bursts % 8];
        D.bursts++;
        /* stepped once the picture before has taken that long */
        D.now += D.left * (D.burst != SLOW_PICTURES ? 960 : 800);
    }
    D.left--;
    for (; D.next <= D.now; D.next += D.period) {
        for (v = 0; v < 4; v++) {
            if ((spu2_voices_starting(0) >> v & 1u) != 0) {
                D.begun[v] = D.frames;
                D.old_half[v] = half_of(v);
            }
        }
        if ((size_t)(D.frames + D.period) * 2 > sizeof D.cap / sizeof D.cap[0]) {
            CHECK(!"the capture is long enough");
            D.frames = 0;
        }
        spu2_render(D.cap + 2 * D.frames, D.period);
        D.frames += D.period;
    }
    D.tick++;
    game_vsync();
}

/* The frames compared: a start and the refills of two halves after it. */
#define HEARD (HALF_FRAMES * 2 + 2400)

static int16_t plain[2 * HEARD]; /* what is heard with a tick to a render */
static int have_plain;

/* The first block of `cap` that is not the file's of that number, on either
   channel, from block `from` on; -1 when every block comes once and in
   order. */
static int block_wrong(const int16_t *cap, int from)
{
    int k, ch;

    for (k = from; k < HEARD / 28 - 1; k++) {
        for (ch = 0; ch < 2; ch++) {
            /* past the interpolation from the block before */
            const double v = cap[2 * (28 * k + 16) + ch] / 512.0;

            if (__builtin_fabs(v - block_value(ch, (uint32_t)k)) > 0.1) {
                return k;
            }
        }
    }
    return -1;
}

enum { ALONE, FIRST, SECOND }; /* the numbered stream among two */

/* One start `wait` vsyncs after the sound before on the same voices was
   closed (a silent voice goes on round its ring): 1 when every block is heard
   as in the plain run. */
static int start_case(int period, int burst, int phase, int role, int wait)
{
    SqEntry *e[2] = {NULL, NULL};
    const int v = role == SECOND ? 2 : 0;
    int t, ok = 0, from;

    run(wait);
    dev_begin(period, burst, phase);
    e[0] = open_stream_by(role == SECOND ? SILENT_FILE : BLOCK_FILE, 0, dev_vsync);
    if (role != ALONE) {
        for (t = 0; t < 7; t++) {
            dev_vsync();
        }
        e[1] = open_stream_by(role == SECOND ? BLOCK_FILE : SILENT_FILE, 0, dev_vsync);
    }
    CHECK(e[role == SECOND]->stream->ch[0] == v);
    for (t = 0; t < 200 && (D.begun[v] < 0 || D.frames < D.begun[v] + HEARD); t++) {
        dev_vsync();
    }
    D.stood[D.old_half[v]]++;
    from = D.begun[v];
    CHECK(from >= 0 && from == D.begun[v + 1] && D.frames >= from + HEARD);
    if (from >= 0 && D.frames >= from + HEARD) {
        if (!have_plain) {
            memcpy(plain, D.cap + 2 * from, sizeof plain);
            have_plain = 1;
        }
        ok = memcmp(plain, D.cap + 2 * from, sizeof plain) == 0;
    }
    for (t = 0; t < 2; t++) {
        if (e[t] != NULL) {
            soundDataClose(e[t]);
        }
    }
    run(6);
    return ok;
}

/* A stream of one pass closes when its fifth fill is done, that is once the
   voice has come through three halves: seen by the next tick, filled within
   the two after it (two voices), the device's calls between them and the
   game's step on top. */
static void close_case(int period, int burst)
{
    const int least = HALF_FRAMES * 3;
    const int most = least + 2 * period + (burst + 3) * 960;
    int t, heard;

    dev_begin(period, burst, 1);
    open_stream_by(SHORT_FILE, 1, dev_vsync);
    for (t = 0; t < 200 && adpcmStream[0].used != 0; t++) {
        dev_vsync();
    }
    CHECK(t < 200 && D.begun[0] >= 0);
    heard = D.frames - D.begun[0];
    printf("   a device of %d frames, %d vsyncs at once: closed after %d frames (%d to %d)\n",
           period, burst, heard, least, most);
    CHECK(heard >= least && heard <= most);
    CHECK(memcmp(plain, D.cap + 2 * D.begun[0], sizeof plain) == 0);
    run(6);
}

/* --- a save state made while a stream starts */

/* the game's side of the streams, saved beside the registered blocks */
static const struct {
    void *p;
    size_t n;
} k_game[] = {{sqTbl, sizeof sqTbl},
              {&chMask, sizeof chMask},
              {bgTbl, sizeof bgTbl},
              {adpcmStream, sizeof adpcmStream},
              {adpcmIopBuffUsed, sizeof adpcmIopBuffUsed},
              {adpcmObj, sizeof adpcmObj},
              {&D, offsetof(__typeof__(D), cap)}};

static uint8_t *state_copy(uint8_t *copy, int load)
{
    size_t at = 0;
    int i;

    for (i = 0; i < ico_state_registry_count() + (int)(sizeof k_game / sizeof k_game[0]); i++) {
        const int g = i - ico_state_registry_count();
        void *p = g < 0 ? ico_state_registry_entry(i)->p : k_game[g].p;
        const size_t n = g < 0 ? ico_state_registry_entry(i)->n : k_game[g].n;

        if (!load) {
            copy = realloc(copy, at + n);
        }
        memcpy(load ? (uint8_t *)p : copy + at, load ? copy + at : (uint8_t *)p, n);
        at += n;
    }
    return copy;
}

/* Saved `at` ticks after the play, loaded once the stream has gone on well
   past its start; then heard as in the plain run. */
static int saved_case(int period, int at)
{
    uint8_t *copy;
    int t, ok;

    /* the sound before just into the second half: it stands there still at
       the key-on (checked below) */
    for (t = 0; t < 40 && half_of(0) == 2; t++) {
        vsync();
    }
    for (t = 0; t < 40 && half_of(0) == 1; t++) {
        vsync();
    }
    dev_begin(period, 1, 1);
    open_stream_by(BLOCK_FILE, 0, dev_vsync);
    for (t = 0; t < at; t++) {
        dev_vsync();
    }
    copy = state_copy(NULL, 0);
    for (t = 0; t < 45; t++) {
        dev_vsync();
    }
    state_copy(copy, 1);
    free(copy);
    ico_sndn2_host_loaded();
    for (t = 0; t < 200 && (D.begun[0] < 0 || D.frames < D.begun[0] + HEARD); t++) {
        dev_vsync();
    }
    ok = D.begun[0] >= 0 && t < 200 && memcmp(plain, D.cap + 2 * D.begun[0], sizeof plain) == 0;
    CHECK(D.old_half[0] == 2);
    soundDataClose(adpcmObj[0]);
    run(6);
    return ok;
}

/* A line of the log and the counts: what a run must show of the two. */
static void test_start_log(void)
{
    static int16_t out[HALF_FRAMES * 2];
    IcoAudioStreamStats a, b;
    char text[192];
    int i;

    (void)ico_audio_stream_block_text(text, sizeof text);
    CHECK(ico_audio_stream_block_text(text, sizeof text) == 0 && text[0] == '\0');
    nlines = 0;
    CHECK(start_case(480, 1, 1, ALONE, 0));
    CHECK(strstr(lines[0], "; started by driver tick 1 after its key-on)") != NULL);
    CHECK(ico_audio_stream_block_text(text, sizeof text) == 1);
    CHECK(strcmp(text,
                 "; streamed sounds: 1 started, 0 of them held for the device's render (0 "
                 "driver ticks at most); a refill ran short 0 times, 0 ms of silence for it") == 0);
    nlines = 0;
    CHECK(start_case(480, 6, 1, ALONE, 0));
    printf("   log: %s\n", lines[0]);
    CHECK(strstr(lines[0], "; started by driver tick 1 after") == NULL);
    CHECK(ico_audio_stream_block_text(text, sizeof text) == 1);
    printf("   10 s line: %s\n", text);
    CHECK(strstr(text, " 1 started, 1 of them held") != NULL);
    CHECK(strstr(text, "ran short 0 times") != NULL);

    /* a half of the ring and one tick at a time, two streams: the refills
       cannot keep up, and the count says so */
    open_stream(BLOCK_FILE, 0);
    open_stream(SILENT_FILE, 0);
    run(8);
    ico_audio_stream_stats(&a);
    for (i = 0; i < 3; i++) {
        spu2_render(out, HALF_FRAMES);
        game_vsync();
    }
    ico_audio_stream_stats(&b);
    CHECK(b.refills_short > a.refills_short);
    CHECK(ico_audio_stream_block_text(text, sizeof text) == 1);
    CHECK(strstr(text, "ran short 0 times") == NULL);
    soundDataClose(adpcmObj[0]);
    soundDataClose(adpcmObj[1]);
    run(6);
}

static void test_start_against_period(void)
{
    static const struct {
        int period, burst;
        const char *what;
    } k_dev[] = {
        {480, 1, "10 ms"},
        {2205, 1, "46 ms"},
        {2400, 1, "50 ms"},
        {4410, 1, "92 ms"},
        {8160, 1, "170 ms"}, /* the most a callback renders */
        {480, 2, "10 ms, two vsyncs at once"},
        {480, 3, "10 ms, three vsyncs at once"},
        {480, 6, "10 ms, six vsyncs at once"},
        {4410, 2, "92 ms, two vsyncs at once"},
        {480, SLOW_PICTURES, "10 ms, 30 steps a second in bursts of 2 to 6 vsyncs"},
        {2205, SLOW_PICTURES, "46 ms, 30 steps a second in bursts of 2 to 6 vsyncs"},
    };

    static const char *const k_role[] = {"alone", "with a second one opened after",
                                         "opened beside one that plays"};
    size_t i;
    int role, k;

    printf("5. a start and the refills against the device's period\n");
    power_on();
    quiet_lines = 1;
    /* the plain run against the file itself, from where the envelope is up */
    CHECK(start_case(480, 1, 0, ALONE, 0));
    CHECK(block_wrong(plain, 64) == -1);
    for (i = 0; i < sizeof k_dev / sizeof k_dev[0]; i++) {
        memset(D.stood, 0, sizeof D.stood);
        for (role = ALONE; role <= SECOND; role++) {
            const int n = role == ALONE ? 4 : 2;
            int wrong = 0;

            for (k = 0; k < n; k++) {
                /* waits spread over the 30 vsyncs of a ring */
                wrong += !start_case(k_dev[i].period, k_dev[i].burst,
                                     k_dev[i].period * (k % 3) / 3 + 1, role, k * 30 / n);
            }
            printf("   a device of %s, a stream %s: %d of %d starts wrong\n", k_dev[i].what,
                   k_role[role], wrong, n);
            CHECK(wrong == 0);
        }
        printf("   (the sound before stood in the first half %d times, in the second %d)\n",
               D.stood[1], D.stood[2]);
        CHECK(D.stood[1] > 0 && D.stood[2] > 0);
    }
    close_case(480, 1);
    close_case(4410, 1);
    close_case(480, 6);
    ico_state_registry_reset();
    CHECK(ico_audio_state_register() == 0 && ico_sound_state_register() == 0);
    for (k = 0; k < 9; k++) {
        const int ok = saved_case(4410, k);

        printf("   saved %d ticks after the play, a device of 92 ms: %s\n", k, ok ? "ok" : "wrong");
        CHECK(ok);
    }
    CHECK(saved_case(480, 30));
    test_start_log();
    quiet_lines = 0;
}

/* --- 6. a refill that cannot be there in time ------------------------------------- */

/* What was heard from `from` on: the file's blocks once each and in order,
   with blocks of silence between.  Returns those, -1 for a wrong block. */
static int waits_heard(int from)
{
    int at, ch, silent = 0;
    uint32_t k = 0;

    for (at = from; at + 28 <= D.frames; at += 28) {
        int file = 1, none = 1;

        for (ch = 0; ch < 2; ch++) {
            /* past the interpolation from the block before */
            const double v = D.cap[2 * (at + 16) + ch] / 512.0;

            /* the envelope is up from block 64 on */
            file &= k < 64 || __builtin_fabs(v - block_value(ch, k)) <= 0.1;
            none &= __builtin_fabs(v) <= 0.1;
        }
        if (file) {
            k++;
        } else if (none) {
            silent++;
        } else {
            printf("   block %u is wrong, after %d of silence\n", k, silent);
            return -1;
        }
    }
    return silent;
}

/* A stream over five halves; `save`: a state made after so many ticks and
   loaded 45 later, 0 for none. */
static int waits_case(int period, int burst, int role, int save)
{
    const int v = role == SECOND ? 2 : 0;
    uint8_t *copy = NULL;
    IcoAudioStreamStats a, b;
    int t, silent = -1;

    ico_audio_stream_stats(&a);
    dev_begin(period, burst, 1);
    if (role == SECOND) {
        open_stream_by(SILENT_FILE, 0, dev_vsync);
    }
    open_stream_by(BLOCK_FILE, 0, dev_vsync);
    for (t = 1;
         t < 400 && (D.begun[v] < 0 || D.frames < D.begun[v] + 5 * HALF_FRAMES || copy != NULL);
         t++) {
        dev_vsync();
        if (t == save) {
            copy = state_copy(NULL, 0);
        }
        if (copy != NULL && t == save + 45) {
            state_copy(copy, 1);
            free(copy);
            copy = NULL;
            ico_sndn2_host_loaded();
        }
    }
    CHECK(copy == NULL && t < 400);
    game_vsync(); /* counts the last render's */
    ico_audio_stream_stats(&b);
    if (D.begun[v] >= 0) {
        silent = waits_heard(D.begun[v]);
    }
    if (save == 0) {
        const int ms = (int)(b.waited_ms - a.waited_ms);
        const int n = (int)(b.refills_short - a.refills_short);

        printf("   %d frames a call, %d vsyncs at once%s: %d waits, %d ms; this stream %d ms\n",
               period, burst, role == SECOND ? ", beside another" : "", n, ms, silent * 28 / 48);
        CHECK(n > 0);
        /* the log's time is the silence heard; beside another it has both */
        CHECK(role == SECOND || (ms <= silent * 28 / 48 && ms + n >= silent * 28 / 48));
    }
    for (t = 0; t < 2; t++) {
        if (adpcmStream[t].used != 0) {
            soundDataClose(adpcmObj[t]);
        }
    }
    run(6);
    return silent;
}

static void test_waits(void)
{
    static const int k_save[] = {21, 22, 23, 41, 42, 43, 61, 62};
    char text[192];
    size_t i;
    int role, heard;

    printf("6. a half of the ring and more between two ticks\n");
    quiet_lines = 1;
    (void)ico_audio_stream_block_text(text, sizeof text);
    for (role = ALONE; role <= SECOND; role += SECOND - ALONE) {
        CHECK(waits_case(8160, 16, role, 0) > 0);
        CHECK(waits_case(8160, 20, role, 0) > 0);
        CHECK(waits_case(480, 30, role, 0) > 0);
        CHECK(waits_case(480, STALLS, role, 0) > 0);
    }
    /* the reference renderer waits the same */
    heard = waits_case(8160, 20, ALONE, 0);
    spu2_set_exact(1);
    CHECK(waits_case(8160, 20, ALONE, 0) == heard);
    spu2_set_exact(0);
    CHECK(ico_audio_stream_block_text(text, sizeof text) == 1);
    CHECK(strstr(text, "ran short 0 times") == NULL && strstr(text, ", 0 ms") == NULL);
    printf("   10 s line: %s\n", text);
    for (i = 0; i < sizeof k_save / sizeof k_save[0]; i++) {
        CHECK(waits_case(8160, 20, ALONE, k_save[i]) > 0);
    }
    quiet_lines = 0;
}

/* --- 7. the watches after a load ---------------------------------------------------- */

/* voice_bank_live.c's list, over this test's sound-data table */
static int open_list(IcoAudioStreamOpen *out, int max)
{
    int i, n = 0;

    for (i = 0; i < 16 && n < max; i++) {
        if (sqTbl[i].bank == 0x11 && sqTbl[i].mode == 2 && sqTbl[i].stream != NULL &&
            sqTbl[i].stream->used != 0) {
            memset(&out[n], 0, sizeof out[n]);
            out[n].no = sqTbl[i].num;
            out[n].n = 2;
            out[n].voices[0] = sqTbl[i].stream->ch[0];
            out[n].voices[1] = sqTbl[i].stream->ch[1];
            n++;
        }
    }
    return n;
}

/* stream `no` as Game speed finds it: the number of its open, 0 not playing */
static unsigned int watched(int no)
{
    unsigned int found = 0;
    int slot, at = 0;

    for (slot = 0; slot < ICO_AUDIO_STREAM_SLOTS; slot++) {
        const unsigned int open = ico_audio_stream_keyed(slot, &at);

        if (open != 0 && at == no) {
            CHECK(found == 0);
            found = open;
        }
    }
    return found;
}

static void test_load_watches(void)
{
    unsigned int before, after;
    uint8_t *copy;
    char hb[160];
    int listed;

    printf("7. the watches after a load\n");
    power_on();
    quiet_lines = 1;
    for (listed = 1; listed >= 0; listed--) {
        ico_audio_stream_open_source(listed ? open_list : NULL);
        open_stream(BLOCK_FILE, 1);
        run(20);
        before = watched(BLOCK_FILE);
        CHECK(before != 0);
        copy = state_copy(NULL, 0);
        soundDataClose(adpcmObj[0]);
        run(10);
        CHECK(watched(BLOCK_FILE) == 0);
        state_copy(copy, 1);
        free(copy);
        ico_sndn2_host_loaded();
        after = watched(BLOCK_FILE);
        CHECK(listed ? after > before : after == 0);
        run(1);
        ico_audio_stream_status(hb, sizeof hb);
        printf("   heartbeat: %s\n", hb);
        CHECK(strncmp(hb, listed ? "adpcm: -, -, 50@0 vol " : "adpcm: -, -", listed ? 22 : 12) ==
              0);
        if (listed) {
            /* the next open hides it in neither slot, and its close ends it alone */
            open_stream(SILENT_FILE, 1);
            run(10);
            CHECK(watched(SILENT_FILE) > after && watched(BLOCK_FILE) == after);
            soundDataClose(adpcmObj[0]);
            run(10);
            CHECK(watched(SILENT_FILE) != 0 && watched(BLOCK_FILE) == 0);
            soundDataClose(adpcmObj[1]);
        } else {
            soundDataClose(adpcmObj[0]);
        }
        run(10);
    }
    /* saved before the driver has keyed it on */
    ico_audio_stream_open_source(open_list);
    open_stream(BLOCK_FILE, 1);
    copy = state_copy(NULL, 0);
    run(20);
    state_copy(copy, 1);
    free(copy);
    ico_sndn2_host_loaded();
    CHECK(watched(BLOCK_FILE) == 0);
    run(10);
    CHECK(watched(BLOCK_FILE) != 0);
    soundDataClose(adpcmObj[0]);
    run(10);
    CHECK(watched(BLOCK_FILE) == 0);
    ico_audio_stream_open_source(NULL);
    quiet_lines = 0;
}

int main(void)
{
    clock_t c0 = clock();
    char hb[160];

    test_reopen_after_fade();
    test_ending_shape();
    test_long_stream();
    test_level_against_start_music();
    test_start_against_period();
    test_waits();
    test_load_watches();
    ico_audio_stream_status(hb, sizeof hb);
    printf("heartbeat part after the close: %s\n", hb);
    printf("adpcm_stream_test: %d checks, %s, %.2f s\n", checks, failures ? "FAILED" : "ok",
           (double)(clock() - c0) / CLOCKS_PER_SEC);
    return failures != 0;
}
