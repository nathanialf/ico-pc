/*
 * port/audio/test/start_music_test.c
 *
 * The start-up screen's music without SDL, a thread or a disc
 * (start_music.h), on synthetic .int streams made here:
 *
 *   track     an adpcmFile record read (path, loop start, pass, rate,
 *             channels) and the records refused (not .int, 3 channels, a
 *             rate out of range, a loop start past the pass)
 *   decode    stereo and mono streams decoded sector by sector into stereo
 *             frames (1792 a stereo sector, 3584 a mono one), each channel
 *             its own; reads 16 sectors at a time, never past the pass
 *   seam      at the pass's end on at the loop start, frame for frame (the
 *             sector after the last is the loop start's), several times
 *   blank     a sector with a loop-end block ends the pass there (a blank
 *             tail), and a read error stops it for good (-1)
 *   level     25 % of full scale times Master times Music, each held to
 *             0..1: the music has no volume of its own; the Master
 *             volume's steps (start_master_step: a tenth from the nearest
 *             tenth, held at 0 and 1, the key [audio] volume); the gain
 *             ramp over a chunk from its first to its last frame
 *   state     shown before the disc is known (waits, then the delay from
 *             the shown time), hidden during the fade in (fade out from
 *             where the gain is, then done), toggled Off during the fade in
 *             and On again mid-screen (no second delay), Off before it shows
 *             (nothing plays, the symbol shows), no sound possible (no
 *             symbol), hidden at gain 0 (done at once)
 *   ending    the game's start next (start_music_state_ending) while it
 *             plays: the fade out from where the gain is, then done for
 *             good (a toggle On does not start it again, no symbol); before
 *             the shown event: the screen stays silent; the release after
 *             it (start_music_state_cut) has nothing to cut
 *   cut       the release while it plays or fades: hidden, the gain to 0
 *             over START_MUSIC_CUT_MS (not the fade's length), cut set;
 *             while silent: done at once, nothing cut
 *   order     host_loop.c releases the music (start_music_release_for_game)
 *             before the game's ico_audio_host_init, and the release hook
 *             runs once set
 *   gong      the finish sound from a bank made here (gong_fixture.h):
 *             the pitch words, the key-ons at the effect's start read with
 *             their samples (a note after a wait counted and left out), the
 *             headers and effects refused; rendered at the stream's rate
 *             with each note's pan, its peak half of full scale, a looping
 *             sample's pass faded at its end; mixed over full-scale music
 *             at level 1 with no sample clipped (the rule holds for any
 *             level), the music brought down over 10 ms first; at the
 *             level in force with Master and Music at 100 % the sum stays
 *             within 25 % of full scale; nothing added at level 0
 *   switch    window_switch.c opens the change session before the
 *             renderer's switch (switchReopen, a switch back inside it) and
 *             ends it after, before a box shows; window_host.c (its
 *             "Changing the display") opens none
 *
 * Exit status 0 when every check passes.  Under 0.1 s.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../start_music.h"
#include "gong_fixture.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            failures++;                                                                            \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
        }                                                                                          \
    } while (0)

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void record(uint8_t rec[START_MUSIC_RECORD_BYTES], const char *path, uint32_t loopSectors,
                   uint32_t sectors, uint32_t pitch, uint32_t channels)
{
    memset(rec, 0, START_MUSIC_RECORD_BYTES);
    memcpy(rec, path, strlen(path));
    put32(rec + 0x30, loopSectors);
    put32(rec + 0x34, sectors);
    put32(rec + 0x38, pitch);
    put32(rec + 0x3C, channels);
}

/* --- synthetic streams ---------------------------------------------------------
 * Every block filter 0, shift 0, all nibbles v: each sample v << 12 (signed
 * nibble).  Sector s, channel 0: v = 1 + s % 6 (4096 .. 24576); channel 1:
 * v = 9 + s % 6 (negative, -28672 .. -8192).  A sector marked blank has a
 * loop-end flag in its first block. */

#define MAX_SECTORS 64

typedef struct Stream {
    uint8_t data[MAX_SECTORS * START_MUSIC_SECTOR];
    uint32_t sectors;
    int channels;
    int reads, failAt; /* failAt: the read of this sector fails (-1 none) */
    uint64_t lastOff;
    size_t lastN, maxN;
} Stream;

static int16_t value_of(uint32_t sector, int ch)
{
    const int v = ch == 0 ? 1 + (int)(sector % 6) : 9 + (int)(sector % 6);

    return (int16_t)(uint16_t)(v << 12);
}

static void make_stream(Stream *s, uint32_t sectors, int channels, int blankFrom)
{
    uint32_t sec;

    memset(s, 0, sizeof(*s));
    s->sectors = sectors;
    s->channels = channels;
    s->failAt = -1;
    for (sec = 0; sec < sectors; sec++) {
        const uint32_t per = START_MUSIC_SECTOR / (uint32_t)channels;
        int ch;

        for (ch = 0; ch < channels; ch++) {
            const int v = ch == 0 ? 1 + (int)(sec % 6) : 9 + (int)(sec % 6);
            uint32_t b;

            for (b = 0; b < per / ADPCM_BLOCK_BYTES; b++) {
                uint8_t *blk =
                    s->data + sec * START_MUSIC_SECTOR + (uint32_t)ch * per + b * ADPCM_BLOCK_BYTES;

                blk[0] = 0x00;
                blk[1] = (blankFrom >= 0 && sec >= (uint32_t)blankFrom && b == 0)
                             ? ADPCM_FLAG_LOOP_END
                             : 0;
                memset(blk + 2, v | v << 4, ADPCM_BLOCK_BYTES - 2);
            }
        }
    }
}

static int stream_read(void *user, uint64_t off, void *dst, size_t n)
{
    Stream *s = user;

    s->reads++;
    s->lastOff = off;
    s->lastN = n;
    if (n > s->maxN) {
        s->maxN = n;
    }
    if (s->failAt >= 0 && off <= (uint64_t)s->failAt * START_MUSIC_SECTOR &&
        off + n > (uint64_t)s->failAt * START_MUSIC_SECTOR) {
        return -1;
    }
    if (off + n > (uint64_t)s->sectors * START_MUSIC_SECTOR) {
        return -1;
    }
    memcpy(dst, s->data + off, n);
    return 0;
}

static void track_of(StartMusicTrack *t, const Stream *s, uint32_t loopSectors, uint32_t pass)
{
    uint8_t rec[START_MUSIC_RECORD_BYTES];
    char err[160];

    record(rec, "sound/ICO_ADPCM/TEST.int", loopSectors, pass, 48000, (uint32_t)s->channels);
    CHECK(start_music_track_parse(rec, 22, t, err, sizeof(err)) == 0);
}

/* --- the checks ---------------------------------------------------------------- */

static void test_track(void)
{
    uint8_t rec[START_MUSIC_RECORD_BYTES];
    StartMusicTrack t;
    char err[160];

    record(rec, "sound/ICO_ADPCM/BGM_SAVE.int", 3, 40, 48000, 2);
    CHECK(start_music_track_parse(rec, 22, &t, err, sizeof(err)) == 0);
    CHECK(strcmp(t.path, "sound/ICO_ADPCM/BGM_SAVE.int") == 0);
    CHECK(strcmp(t.name, "BGM_SAVE.int") == 0);
    CHECK(t.loopStart == 3 * START_MUSIC_SECTOR && t.pass == 40 * START_MUSIC_SECTOR);
    CHECK(t.pitch == 48000 && t.channels == 2 && t.row == 22);

    record(rec, "sound/ICO_ADPCM/BGM_SAVE.vb", 0, 40, 48000, 2);
    CHECK(start_music_track_parse(rec, 22, &t, err, sizeof(err)) != 0);
    CHECK(strstr(err, "no .int") != NULL);
    record(rec, "A.int", 0, 40, 48000, 3);
    CHECK(start_music_track_parse(rec, 22, &t, err, sizeof(err)) != 0);
    record(rec, "A.int", 0, 40, 4000, 1);
    CHECK(start_music_track_parse(rec, 22, &t, err, sizeof(err)) != 0);
    record(rec, "A.int", 40, 40, 48000, 1);
    CHECK(start_music_track_parse(rec, 22, &t, err, sizeof(err)) != 0);
    record(rec, "A.int", 0, 0, 48000, 1);
    CHECK(start_music_track_parse(rec, 22, &t, err, sizeof(err)) != 0);
    /* a full 48-byte path, no terminator in the record */
    memset(rec, 'a', 48);
    memcpy(rec + 44, ".int", 4);
    put32(rec + 0x30, 0);
    put32(rec + 0x34, 4);
    put32(rec + 0x38, 44100);
    put32(rec + 0x3C, 1);
    CHECK(start_music_track_parse(rec, 21, &t, err, sizeof(err)) == 0);
    CHECK(strlen(t.path) == 48 && t.name == t.path);
}

/* frames of sector sec: every frame (left, right) of its values */
static int sector_frames_are(const int16_t *f, int n, uint32_t sec, int channels)
{
    const int16_t l = value_of(sec, 0), r = channels == 2 ? value_of(sec, 1) : l;
    int i;

    for (i = 0; i < n; i++) {
        if (f[i * 2] != l || f[i * 2 + 1] != r) {
            return 0;
        }
    }
    return 1;
}

static void test_decode_and_seam(int channels)
{
    static Stream s;
    static StartMusicDecoder d;
    StartMusicTrack t;
    const int per = (int)(START_MUSIC_SECTOR / (16u * (unsigned)channels) * 28u);
    static int16_t out[3584 * 2 * 40];
    uint32_t want[40];
    int i, k;

    CHECK(per == (channels == 2 ? 1792 : 3584));
    make_stream(&s, 20, channels, -1);
    track_of(&t, &s, 5, 20);
    start_music_decoder_init(&d, &t, stream_read, &s);
    /* 40 sectors: 0..19, then 5..19 and 5..14 */
    for (i = 0; i < 40; i++) {
        want[i] = i < 20 ? (uint32_t)i : 5u + (uint32_t)((i - 20) % 15);
    }
    /* in chunks that do not divide a sector */
    for (k = 0; k < 40 * per;) {
        const int n = 40 * per - k < 700 ? 40 * per - k : 700;

        CHECK(start_music_decode(&d, out + (size_t)k * 2, n) == n);
        k += n;
    }
    for (i = 0; i < 40; i++) {
        if (!sector_frames_are(out + (size_t)i * per * 2, per, want[i], channels)) {
            printf("FAIL: %d channel(s): sector %d of the output is not stream sector %u\n",
                   channels, i, (unsigned)want[i]);
            failures++;
            break;
        }
    }
    CHECK(d.loops == 2);
    CHECK(d.frames == (uint64_t)40 * (uint64_t)per);
    CHECK(s.maxN == 16u * START_MUSIC_SECTOR); /* 16 sectors a read */
    CHECK(!d.blankSeen && !d.failed);
}

static void test_blank_and_error(void)
{
    static Stream s;
    static StartMusicDecoder d;
    StartMusicTrack t;
    static int16_t out[1792 * 2 * 12];
    int i;

    /* sectors 8.. blank: the pass is 0..7, then 2..7 */
    make_stream(&s, 12, 2, 8);
    track_of(&t, &s, 2, 12);
    start_music_decoder_init(&d, &t, stream_read, &s);
    CHECK(start_music_decode(&d, out, 1792 * 12) == 1792 * 12);
    for (i = 0; i < 12; i++) {
        const uint32_t want = i < 8 ? (uint32_t)i : 2u + (uint32_t)(i - 8);

        CHECK(sector_frames_are(out + (size_t)i * 1792 * 2, 1792, want, 2));
    }
    CHECK(d.blankSeen && d.loops >= 1);

    /* a loop start that is blank too: nothing to play */
    make_stream(&s, 6, 2, 0);
    track_of(&t, &s, 0, 6);
    start_music_decoder_init(&d, &t, stream_read, &s);
    CHECK(start_music_decode(&d, out, 100) == -1 && d.failed);

    /* a read error: -1, and -1 from then on */
    make_stream(&s, 40, 2, -1);
    s.failAt = 20;
    track_of(&t, &s, 0, 40);
    start_music_decoder_init(&d, &t, stream_read, &s);
    CHECK(start_music_decode(&d, out, 1792 * 12) == 1792 * 12); /* sectors 0..15 read */
    CHECK(start_music_decode(&d, out, 1792 * 12) == -1);
    CHECK(d.failed);
    i = s.reads;
    CHECK(start_music_decode(&d, out, 10) == -1 && s.reads == i);
}

static void test_level(void)
{
    int16_t f[8] = {10000, -10000, 10000, -10000, 10000, -10000, 32767, -32768};

    int i;

    /* the level every release has played at, under Master and Music */
    CHECK(START_MUSIC_LEVEL == 0.25);
    CHECK(fabs(start_music_level(1.0, 1.0) - 0.25) < 1e-12);
    CHECK(fabs(start_music_level(0.5, 0.5) - 0.0625) < 1e-12);
    CHECK(fabs(start_music_level(0.5, 1.0) - 0.125) < 1e-12);
    CHECK(start_music_level(0.0, 1.0) == 0.0);
    CHECK(start_music_level(1.0, 0.0) == 0.0);
    CHECK(fabs(start_music_level(3.0, -1.0)) < 1e-12);
    CHECK(fabs(start_music_level(2.0, 1.0) - 0.25) < 1e-12);
    CHECK(start_music_level(2.0, 2.0) <= START_MUSIC_LEVEL);
    /* the Master volume: the game's own key, a tenth a step */
    CHECK(strcmp(START_MASTER_KEY, "audio.volume") == 0 && START_MASTER_STEPS == 10);
    CHECK(start_master_unit(-1.0) == 0.0 && start_master_unit((double)NAN) == 0.0);
    CHECK(start_master_unit(0.3) == 0.3 && start_master_unit(7.0) == 1.0);
    CHECK(start_master_tenth(0.0) == 0 && start_master_tenth(1.0) == 10);
    CHECK(start_master_tenth(0.549) == 5 && start_master_tenth(0.55) == 6);
    for (i = 0; i <= START_MASTER_STEPS; i++) {
        const double v = (double)i / 10.0;

        CHECK(start_master_tenth(v) == i);
        CHECK(start_master_step(v, 0) == v);
        CHECK(start_master_step(v, 1) == (double)(i < 10 ? i + 1 : 10) / 10.0);
        CHECK(start_master_step(v, -1) == (double)(i > 0 ? i - 1 : 0) / 10.0);
        /* the music follows it in proportion */
        CHECK(fabs(start_music_level(v, 1.0) - 0.25 * v) < 1e-12);
    }
    /* a value between two tenths (a file edited by hand) steps from its
       nearest tenth, as the Options row always has */
    CHECK(start_master_step(0.55, 1) == 0.7 && start_master_step(0.55, -1) == 0.5);
    CHECK(start_master_step(0.54, 1) == 0.6 && start_master_step(0.54, -1) == 0.4);
    CHECK(start_master_step(9.0, 1) == 1.0 && start_master_step(-9.0, -1) == 0.0);
    start_music_apply_gain(f, 4, 0.0, 0.5);
    CHECK(f[0] == 0 && f[1] == 0);
    CHECK(f[6] == 16384 && f[7] == -16384);
    CHECK(f[2] > 0 && f[2] < f[4]);
}

static void test_state(void)
{
    StartMusicState s;
    double g;

    /* shown before the disc is known: waiting; the disc at 400 ms; the
       delay counts from the shown time */
    start_music_state_init(&s, 1, 1);
    start_music_state_shown(&s, 0.0);
    CHECK(s.phase == SM_WAIT && !start_music_state_streaming(&s));
    CHECK(!start_music_state_symbol(&s)); /* no disc: no symbol */
    start_music_state_disc(&s, 400.0);
    CHECK(s.phase == SM_WAIT && start_music_state_symbol(&s));
    start_music_state_tick(&s, START_MUSIC_DELAY_MS - 1.0);
    CHECK(s.phase == SM_WAIT);
    start_music_state_tick(&s, START_MUSIC_DELAY_MS);
    CHECK(s.phase == SM_FADE_IN && start_music_state_streaming(&s));
    CHECK(start_music_state_gain(&s, START_MUSIC_DELAY_MS) == 0.0);
    g = start_music_state_gain(&s, START_MUSIC_DELAY_MS + START_MUSIC_FADE_IN_MS / 2);
    CHECK(fabs(g - 0.5) < 1e-9);
    /* hidden during the fade in: fades out from where it is */
    start_music_state_hidden(&s, START_MUSIC_DELAY_MS + START_MUSIC_FADE_IN_MS / 2);
    CHECK(s.phase == SM_FADE_OUT);
    g = start_music_state_gain(&s, START_MUSIC_DELAY_MS + START_MUSIC_FADE_IN_MS / 2 + 1.0);
    CHECK(g < 0.5 && g > 0.4);
    start_music_state_tick(&s, START_MUSIC_DELAY_MS + START_MUSIC_FADE_IN_MS / 2 +
                                   START_MUSIC_FADE_OUT_MS);
    CHECK(s.phase == SM_DONE && s.ended && !start_music_state_streaming(&s));
    CHECK(!start_music_state_symbol(&s));

    /* disc known first: the delay from the shown time */
    start_music_state_init(&s, 1, 1);
    start_music_state_disc(&s, 0.0);
    start_music_state_shown(&s, 100.0);
    start_music_state_tick(&s, 100.0 + START_MUSIC_DELAY_MS - 1.0);
    CHECK(s.phase == SM_WAIT);
    start_music_state_tick(&s, 100.0 + START_MUSIC_DELAY_MS);
    CHECK(s.phase == SM_FADE_IN);
    /* toggled Off during the fade in: fades out, then off (not done) */
    CHECK(start_music_state_toggle(&s, 100.0 + START_MUSIC_DELAY_MS + 200.0) == 0);
    CHECK(s.phase == SM_FADE_OUT && !s.setting);
    start_music_state_tick(&s, 100.0 + START_MUSIC_DELAY_MS + 200.0 + START_MUSIC_FADE_OUT_MS);
    CHECK(s.phase == SM_OFF && !s.ended && !start_music_state_streaming(&s));
    CHECK(start_music_state_symbol(&s)); /* the symbol stays, Off */
    /* On again mid-screen: no second delay */
    CHECK(start_music_state_toggle(&s, 5000.0) == 1);
    CHECK(s.phase == SM_FADE_IN && start_music_state_gain(&s, 5000.0) == 0.0);
    start_music_state_tick(&s, 5000.0 + START_MUSIC_FADE_IN_MS);
    CHECK(s.phase == SM_PLAY && start_music_state_gain(&s, 6500.0) == 1.0);
    /* Off then On within the fade out: up again from where it was */
    CHECK(start_music_state_toggle(&s, 7000.0) == 0);
    CHECK(start_music_state_toggle(&s, 7000.0 + START_MUSIC_FADE_OUT_MS / 2) == 1);
    g = start_music_state_gain(&s, 7000.0 + START_MUSIC_FADE_OUT_MS / 2);
    CHECK(s.phase == SM_FADE_IN && g > 0.4 && g < 0.6);

    /* toggled On before the delay ends: waits for it */
    start_music_state_init(&s, 0, 1);
    start_music_state_disc(&s, 0.0);
    start_music_state_shown(&s, 0.0);
    CHECK(s.phase == SM_OFF && start_music_state_symbol(&s));
    start_music_state_tick(&s, 5000.0);
    CHECK(s.phase == SM_OFF && start_music_state_gain(&s, 5000.0) == 0.0);
    start_music_state_init(&s, 0, 1);
    start_music_state_disc(&s, 0.0);
    start_music_state_shown(&s, 0.0);
    CHECK(start_music_state_toggle(&s, 300.0) == 1 && s.phase == SM_WAIT);
    start_music_state_tick(&s, START_MUSIC_DELAY_MS);
    CHECK(s.phase == SM_FADE_IN);

    /* no sound possible: never streams, no symbol */
    start_music_state_init(&s, 1, 0);
    start_music_state_disc(&s, 0.0);
    start_music_state_shown(&s, 0.0);
    start_music_state_tick(&s, 9000.0);
    CHECK(!start_music_state_streaming(&s) && !start_music_state_symbol(&s));

    /* hidden while waiting (gain 0): done at once */
    start_music_state_init(&s, 1, 1);
    start_music_state_shown(&s, 0.0);
    start_music_state_hidden(&s, 10.0);
    CHECK(s.phase == SM_DONE && s.ended);
    start_music_state_disc(&s, 20.0);
    start_music_state_tick(&s, 9000.0);
    CHECK(s.phase == SM_DONE && !start_music_state_streaming(&s));
}

static void test_ending_and_cut(void)
{
    StartMusicState s;
    const double play = START_MUSIC_DELAY_MS + START_MUSIC_FADE_IN_MS; /* full gain from here */
    double g;

    /* the game's start next while it plays: a fade out of the full length */
    start_music_state_init(&s, 1, 1);
    start_music_state_disc(&s, 0.0);
    start_music_state_shown(&s, 0.0);
    start_music_state_tick(&s, START_MUSIC_DELAY_MS);
    start_music_state_tick(&s, play + 100.0);
    CHECK(s.phase == SM_PLAY);
    start_music_state_ending(&s, play + 100.0);
    CHECK(s.phase == SM_FADE_OUT && s.ending && !start_music_state_symbol(&s));
    g = start_music_state_gain(&s, play + 100.0 + START_MUSIC_FADE_OUT_MS / 2);
    CHECK(fabs(g - 0.5) < 1e-9);
    start_music_state_tick(&s, play + 100.0 + START_MUSIC_FADE_OUT_MS);
    CHECK(s.phase == SM_DONE && s.ended && !start_music_state_streaming(&s));
    /* a toggle after it: the setting flips, nothing plays again */
    CHECK(start_music_state_toggle(&s, play + 1000.0) == 0);
    CHECK(start_music_state_toggle(&s, play + 1100.0) == 1);
    start_music_state_tick(&s, play + 9000.0);
    CHECK(s.phase == SM_DONE && !start_music_state_streaming(&s));
    /* the release after it: nothing to cut */
    CHECK(start_music_state_cut(&s, play + 9500.0) == 0);
    CHECK(s.phase == SM_DONE && !s.cut && s.hidden);

    /* the game's start next before the shown event: silent for good */
    start_music_state_init(&s, 1, 1);
    start_music_state_disc(&s, 0.0);
    start_music_state_ending(&s, 0.0);
    CHECK(s.phase == SM_IDLE && s.ending);
    start_music_state_shown(&s, 10.0);
    start_music_state_tick(&s, 10.0 + START_MUSIC_DELAY_MS + 10.0);
    CHECK(s.phase == SM_DONE && !start_music_state_streaming(&s) && !start_music_state_symbol(&s));

    /* the release while it plays: cut over START_MUSIC_CUT_MS */
    start_music_state_init(&s, 1, 1);
    start_music_state_disc(&s, 0.0);
    start_music_state_shown(&s, 0.0);
    start_music_state_tick(&s, START_MUSIC_DELAY_MS);
    start_music_state_tick(&s, play + 50.0);
    CHECK(start_music_state_cut(&s, play + 50.0) == 1);
    CHECK(s.cut && s.hidden && s.phase == SM_FADE_OUT);
    g = start_music_state_gain(&s, play + 50.0 + START_MUSIC_CUT_MS / 2);
    CHECK(fabs(g - 0.5) < 1e-9);
    start_music_state_tick(&s, play + 50.0 + START_MUSIC_CUT_MS);
    CHECK(s.phase == SM_DONE &&
          start_music_state_gain(&s, play + 50.0 + START_MUSIC_CUT_MS) == 0.0);

    /* the release during the early fade out: cut from where the gain is */
    start_music_state_init(&s, 1, 1);
    start_music_state_disc(&s, 0.0);
    start_music_state_shown(&s, 0.0);
    start_music_state_tick(&s, START_MUSIC_DELAY_MS);
    start_music_state_tick(&s, play);
    start_music_state_ending(&s, play);
    CHECK(start_music_state_cut(&s, play + START_MUSIC_FADE_OUT_MS / 2) == 1);
    g = start_music_state_gain(&s, play + START_MUSIC_FADE_OUT_MS / 2);
    CHECK(fabs(g - 0.5) < 1e-9);
    start_music_state_tick(&s, play + START_MUSIC_FADE_OUT_MS / 2 + START_MUSIC_CUT_MS);
    CHECK(s.phase == SM_DONE);

    /* the release while waiting (silent): done at once */
    start_music_state_init(&s, 1, 1);
    start_music_state_shown(&s, 0.0);
    CHECK(start_music_state_cut(&s, 10.0) == 0 && s.phase == SM_DONE && !s.cut);
}

static int s_hooked;

static void hook(void)
{
    s_hooked++;
}

/* host_loop.c: the release before the game's audio opens */
static void test_order(const char *host_loop)
{
    FILE *f = fopen(host_loop, "rb");
    static char text[1 << 20];
    size_t n;
    const char *rel, *init;

    start_music_release_for_game(); /* no hook: nothing */
    start_music_set_release_hook(hook);
    start_music_release_for_game();
    CHECK(s_hooked == 1);
    start_music_set_release_hook(NULL);
    start_music_release_for_game();
    CHECK(s_hooked == 1);

    CHECK(f != NULL);
    if (f == NULL) {
        return;
    }
    n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = '\0';
    rel = strstr(text, "start_music_release_for_game();");
    init = strstr(text, "ico_audio_host_init();");
    CHECK(rel != NULL && init != NULL && rel < init);
    CHECK(rel != NULL && strstr(rel + 1, "start_music_release_for_game();") == NULL);
}

/* the finish sound, from a bank made here */
static void test_gong(void)
{
    enum { BLOCKS = 40, SAMPLES = BLOCKS * ADPCM_BLOCK_SAMPLES };

    static uint8_t hd[GONG_FX_HD_BYTES], bd[GONG_FX_NOTES_MAX * BLOCKS * 16];
    static int16_t chunk[2 * 4096];
    StartGongInfo info;
    StartGong g;
    StartGongPlay pl;
    char err[200];
    int i, k, peak, left, right, duck, n, most;

    /* the pitch words: a note at its centre plays at 44100 Hz of the SPU's
       48000, an octave up twice that, an octave down half, a semitone up
       2^(1/12) */
    CHECK(start_gong_pitch(60, 0, 60) == 3763);
    CHECK(start_gong_pitch(60, 0, 72) == 7526);
    CHECK(start_gong_pitch(60, 0, 48) == 1881);
    CHECK(abs((int)start_gong_pitch(60, 0, 61) - 3987) <= 1);
    CHECK(abs((int)start_gong_pitch(60, 0, 59) - 3552) <= 1);
    CHECK(start_gong_pitch(60, 16, 60) == start_gong_pitch(60, 0, 61));

    /* three notes at the start, each with its sample */
    gong_fx_make(hd, bd, 3, BLOCKS, 0, 0);
    err[0] = '\0';
    CHECK(start_gong_parse(hd, sizeof(hd), bd, sizeof(bd), 0, 0, &info, err, sizeof(err)) == 0);
    CHECK(info.notes == 3 && info.later == 0);
    for (i = 0; i < 3 && i < info.notes; i++) {
        CHECK(info.note[i].note == GONG_FX_BASE + i && info.note[i].velocity == GONG_FX_VELOCITY);
        CHECK(info.note[i].centre == GONG_FX_BASE + i && info.note[i].fine == 0);
        CHECK(info.note[i].vag == (uint32_t)(i * BLOCKS * 16) && info.note[i].blocks == BLOCKS);
        CHECK(info.note[i].volume == 127 && !info.note[i].looping);
        CHECK(info.note[i].pitch == 3763 && info.note[i].rate == GONG_FX_RATE);
    }
    CHECK(info.note[0].pan == 0 && info.note[1].pan == 127 && info.note[2].pan == 64);

    /* rendered at its own rate: every frame the three samples' sum, scaled
       so the peak is half of full scale; the same left and right (one note
       hard left, one hard right, one in the middle) */
    CHECK(start_gong_render(&info, bd, sizeof(bd), GONG_FX_RATE, &g, err, sizeof(err)) == 0);
    CHECK(g.rate == GONG_FX_RATE && !g.cut);
    CHECK(g.frames >= SAMPLES && g.frames <= SAMPLES + 1);
    peak = left = right = 0;
    for (i = 0; i < g.frames; i++) {
        left = abs(g.pcm[2 * i]) > left ? abs(g.pcm[2 * i]) : left;
        right = abs(g.pcm[2 * i + 1]) > right ? abs(g.pcm[2 * i + 1]) : right;
    }
    peak = left > right ? left : right;
    CHECK(peak >= 16382 && peak <= 16383);
    CHECK(abs(left - right) <= 1);
    CHECK(g.pcm[2 * 100] > 16000 && g.pcm[2 * 100 + 1] > 16000);
    CHECK(fabs(START_GONG_PEAK - 0.5) < 1e-12);
    /* the sum before the scale: (127 + 0 + 120) / 127 of the sample's
       value on the left (hard left, hard right, the middle's 120) */
    CHECK(abs(g.peak - GONG_FX_VALUE * 247 / 127) <= 2);

    /* mixed over music at full scale at level 1 (no level in force is that
       high: the rule's own limit): the music brought to half over the duck,
       then the gong added: no sample over full scale */
    duck = (int)(GONG_FX_RATE * START_GONG_DUCK_MS / 1000.0 + 0.5);
    start_gong_play_begin(&pl, &g);
    CHECK(pl.duck == duck && !start_gong_play_done(&pl));
    most = 0;
    for (n = 0; n < 4; n++) {
        for (i = 0; i < 2 * 4096; i++) {
            chunk[i] = 32767;
        }
        start_gong_mix(&pl, chunk, 4096, 1.0);
        if (n == 0) {
            /* the duck: from the music's level down to half, no step */
            CHECK(chunk[0] == 32767);
            CHECK(chunk[2 * (duck / 2)] < 32767 && chunk[2 * (duck / 2)] > 16384);
            for (i = 1; i < duck; i++) {
                CHECK(chunk[2 * i] <= chunk[2 * (i - 1)]);
                CHECK(chunk[2 * (i - 1)] - chunk[2 * i] < 64);
            }
            /* then the gong's first frames on top of the music's half */
            CHECK(chunk[2 * (duck + 100)] > 32000);
        }
        for (i = 0; i < 2 * 4096; i++) {
            most = chunk[i] > most ? chunk[i] : most;
        }
    }
    CHECK(pl.clipped == 0);
    CHECK(most <= 32767 && most >= 32700);
    CHECK(start_gong_play_done(&pl) && pl.at == g.frames);
    /* after its last frame the music stays at its half */
    CHECK(chunk[2 * 4095] == 16384 || chunk[2 * 4095] == 16383);
    /* the same with the music's opposite sign */
    start_gong_play_begin(&pl, &g);
    for (n = 0; n < 4; n++) {
        for (i = 0; i < 2 * 4096; i++) {
            chunk[i] = -32768;
        }
        start_gong_mix(&pl, chunk, 4096, 1.0);
    }
    CHECK(pl.clipped == 0);
    /* the level in force (Master and Music at 100 %): a quarter of the
       gong over silence */
    start_gong_play_begin(&pl, &g);
    memset(chunk, 0, sizeof(chunk));
    start_gong_mix(&pl, chunk, 4096, start_music_level(1.0, 1.0));
    CHECK(chunk[0] == 0 && chunk[2 * (duck - 1)] == 0);
    CHECK(abs(chunk[2 * (duck + 100)] - g.pcm[2 * 100] / 4) <= 1);
    /* and over the music at that level's own peak (a full-scale stream
       times the level), at each Master step: the sum never passes the
       music's level, so never 25 % of full scale, and nothing is held */
    for (k = 0; k <= START_MASTER_STEPS; k++) {
        const double lv = start_music_level((double)k / 10.0, 1.0);
        const int top = (int)(32767.0 * lv + 0.5);

        start_gong_play_begin(&pl, &g);
        most = 0;
        for (n = 0; n < 4; n++) {
            for (i = 0; i < 2 * 4096; i++) {
                chunk[i] = (int16_t)top;
            }
            start_gong_mix(&pl, chunk, 4096, lv);
            for (i = 0; i < 2 * 4096; i++) {
                most = abs(chunk[i]) > most ? abs(chunk[i]) : most;
            }
        }
        CHECK(pl.clipped == 0 && start_gong_play_done(&pl));
        CHECK(most <= top + 1);
        CHECK(most <= (int)(32767.0 * START_MUSIC_LEVEL + 0.5) + 1);
    }
    /* level 0 (Master or Music at 0): nothing added */
    start_gong_play_begin(&pl, &g);
    memset(chunk, 0, sizeof(chunk));
    start_gong_mix(&pl, chunk, 4096, 0.0);
    for (i = 0, most = 0; i < 2 * 4096; i++) {
        most = abs(chunk[i]) > most ? abs(chunk[i]) : most;
    }
    CHECK(most == 0 && pl.clipped == 0);
    /* no gong: the chunk untouched, done at once */
    start_gong_play_begin(&pl, NULL);
    chunk[0] = 1234;
    start_gong_mix(&pl, chunk, 4096, 1.0);
    CHECK(chunk[0] == 1234 && start_gong_play_done(&pl));
    start_gong_free(&g);
    CHECK(g.pcm == NULL && g.frames == 0);

    /* at another rate: as long in time */
    CHECK(start_gong_render(&info, bd, sizeof(bd), 22050, &g, err, sizeof(err)) == 0);
    CHECK(abs(g.frames - SAMPLES / 2) <= 2 && g.rate == 22050);
    start_gong_free(&g);
    CHECK(start_gong_render(&info, bd, sizeof(bd), 100, &g, err, sizeof(err)) == -1);
    CHECK(g.pcm == NULL);

    /* a note after a wait is counted and left out; a looping sample plays
       one pass, its end faded */
    gong_fx_make(hd, bd, 2, BLOCKS, 1, 1);
    CHECK(start_gong_parse(hd, sizeof(hd), bd, sizeof(bd), 0, 0, &info, err, sizeof(err)) == 0);
    CHECK(info.notes == 2 && info.later == 1 && info.note[0].looping && !info.note[1].looping);
    CHECK(start_gong_render(&info, bd, sizeof(bd), GONG_FX_RATE, &g, err, sizeof(err)) == 0);
    CHECK(g.cut && g.frames >= SAMPLES && g.frames <= SAMPLES + 1);
    /* (this pass is shorter than the fade: the whole of it slopes down) */
    CHECK(g.pcm[0] >= 16382 && g.pcm[2 * 100] < g.pcm[0] && g.pcm[2 * 100] > 0);
    CHECK(abs(g.pcm[2 * (g.frames - 1)]) < 200);
    start_gong_free(&g);

    /* refused, each with its reason: not a bank header, no such program or
       tone, a sample with no end, an effect with no note, a short file */
    gong_fx_make(hd, bd, 3, BLOCKS, 0, 0);
    err[0] = '\0';
    CHECK(start_gong_parse(hd, sizeof(hd), bd, sizeof(bd), 1, 0, &info, err, sizeof(err)) == -1);
    CHECK(err[0] != '\0' && info.notes == 0);
    CHECK(start_gong_parse(hd, 0x40, bd, sizeof(bd), 0, 0, &info, err, sizeof(err)) == -1);
    CHECK(start_gong_parse(NULL, 0, bd, sizeof(bd), 0, 0, &info, err, sizeof(err)) == -1);
    CHECK(start_gong_parse(hd, sizeof(hd), bd, sizeof(bd), 0, -1, &info, err, sizeof(err)) == -1);
    hd[0x0C] ^= 0xFF;
    CHECK(start_gong_parse(hd, sizeof(hd), bd, sizeof(bd), 0, 0, &info, err, sizeof(err)) == -1);
    hd[0x0C] ^= 0xFF;
    bd[(3 * BLOCKS - 1) * 16 + 1] = 0; /* the last sample's end flag gone */
    err[0] = '\0';
    CHECK(start_gong_parse(hd, sizeof(hd), bd, sizeof(bd), 0, 0, &info, err, sizeof(err)) == -1);
    CHECK(strstr(err, "no end") != NULL);
    gong_fx_make(hd, bd, 0, BLOCKS, 0, 0);
    err[0] = '\0';
    CHECK(start_gong_parse(hd, sizeof(hd), bd, sizeof(bd), 0, 0, &info, err, sizeof(err)) == -1);
    CHECK(strstr(err, "keys no note") != NULL);
    /* an event the reader does not know */
    gong_fx_make(hd, bd, 1, BLOCKS, 0, 0);
    hd[0x80 + 8] = 0xF3;
    CHECK(start_gong_parse(hd, sizeof(hd), bd, sizeof(bd), 0, 0, &info, err, sizeof(err)) == -1);
    CHECK(strstr(err, "does not know") != NULL);
}

static char *slurp(const char *path)
{
    static char text[2][1 << 21];
    static int k;
    FILE *f = fopen(path, "rb");
    char *t = text[k++ & 1];
    size_t n;

    CHECK(f != NULL);
    if (f == NULL) {
        return NULL;
    }
    n = fread(t, 1, sizeof(text[0]) - 1, f);
    fclose(f);
    t[n] = '\0';
    return t;
}

/* window_switch.c: the change session around the switch, window_host.c none */
static void test_switch(void)
{
    const char *sw = slurp(ICO_WINDOW_SWITCH_SRC);
    const char *host = slurp(ICO_WINDOW_HOST_SRC);
    const char *fn = sw != NULL ? strstr(sw, "\nint ico_window_switch_backend(") : NULL;
    const char *begin = fn != NULL ? strstr(fn, "start_music_host_change_begin();") : NULL;
    const char *call = begin != NULL ? strstr(begin, "switchReopen(") : NULL;
    const char *end = call != NULL ? strstr(call, "start_music_host_change_end();") : NULL;
    const char *box = end != NULL ? strstr(end, "SDL_ShowSimpleMessageBox(") : NULL;
    const char *body = sw != NULL ? strstr(sw, "\nstatic int switchReopen(") : NULL;

    CHECK(fn != NULL && begin != NULL && call != NULL && end != NULL && box != NULL);
    /* the switch and its switch back inside the session */
    CHECK(body != NULL && strstr(body, "ico_window_reopen(name") != NULL &&
          strstr(body, "ico_window_reopen(old") != NULL);
    CHECK(sw != NULL && body != NULL && strstr(sw, "ico_window_reopen(") > body);
    CHECK(host != NULL && strstr(host, "start_music_host_change_begin") == NULL);
}

int main(int argc, char **argv)
{
    test_track();
    test_decode_and_seam(2);
    test_decode_and_seam(1);
    test_blank_and_error();
    test_level();
    test_state();
    test_ending_and_cut();
    test_order(argc > 1 ? argv[1] : ICO_HOST_LOOP_SRC);
    test_gong();
    test_switch();
    if (failures != 0) {
        printf("start_music: %d failure(s)\n", failures);
        return 1;
    }
    printf("start_music: all checks passed\n");
    return 0;
}
