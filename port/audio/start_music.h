/*
 * port/audio/start_music.h
 *
 * The save couch's music ("Heal") during the start-up screen, softly, with
 * the speaker symbol at the screen's top right to turn it off and on
 * (docs/port/AUDIO.md, "Music while the game prepares").
 *
 * This file is the part with no SDL, thread or disc in it, so the tests
 * check it on the CPU (port/audio/test/start_music_test.c):
 *
 *  - the track: the disc's own adpcmFile record of the region's save music
 *    row (port/core/region.h save_music: layout_action.c's openLayoutVoice
 *    row), 0x40 EE bytes: the file's path (48 bytes), the loop start in
 *    sectors, the pass in sectors, the rate (pitch) and the channels;
 *  - the decoder: an .int file is `channels` channels of SPU ADPCM
 *    interleaved by 2048-byte sector (2048 / channels bytes of each),
 *    16 bytes for 28 samples a channel (adpcm.h), at `pitch` Hz.  It reads
 *    START_MUSIC_READ_SECTORS sectors at a time through a callback and
 *    decodes one sector at a time into stereo frames (mono doubled), so
 *    nothing is decoded ahead; at the pass's end (or at a sector holding a
 *    block with the loop-end flag: a blank tail, gallery.h) it goes on at
 *    the loop start, the decoder's history carried on, as the game's
 *    reader does (adpcm_init.c adpcmTickProc seeks to loopStart +
 *    the overrun at dataSize);
 *  - the level: START_MUSIC_LEVEL of full scale under the player's Master
 *    and Music volumes ([audio] volume, music);
 *  - the state: shown, hidden, the disc known, the setting, toggles, and
 *    the gain over time (a fade in of START_MUSIC_FADE_IN_MS after
 *    START_MUSIC_DELAY_MS of the screen, a fade out of
 *    START_MUSIC_FADE_OUT_MS from wherever the gain is).
 *
 * The program's side (port/platform/start_music_host.c): the worker that
 * reads and decodes, the SDL stream, the symbol's toggle, the log lines.
 * The music ends in two steps, so the game's start never waits on a fade:
 *
 *  - the fade out begins when the start-up screen says the game's own
 *    start is next (start_screen.h START_EVENT_GAME_NEXT: every planned
 *    segment before the game's is over; start_music_state_ending), and
 *    the worker closes the stream once the fade has played;
 *  - host_loop.c calls start_music_release_for_game right before the
 *    game's own audio starts (ico_audio_host_init): by then the stream is
 *    normally closed and the release only joins the ended worker and lets
 *    SDL's audio go.  A fade still playing is cut (start_music_state_cut):
 *    the worker drops what is queued and puts START_MUSIC_CUT_MS of the
 *    same sound ramped to silence, then closes the stream and ends; the
 *    release does not wait for it (the worker is joined at the screen's
 *    hidden event or the window's close).
 */
#ifndef ICO_PORT_AUDIO_START_MUSIC_H
#define ICO_PORT_AUDIO_START_MUSIC_H

#include <stddef.h>
#include <stdint.h>

#include "adpcm.h"

#ifdef __cplusplus
extern "C" {
#endif

/* config.toml's key, On by default: written when the player toggles the
   symbol or steps Options > Audio > Music while the game prepares */
#define START_MUSIC_KEY "audio.start_music"
#define START_MUSIC_DEFAULT 1

/* the sound chosen (Options > Audio > Start-up sound): config.toml's
   [audio] start_sound, "heal" (the save screen's music, the default) or
   "ambience" (the title screen's own sound); written only when the player
   steps the row.  The disc gives Heal in place of the ambience when it has
   none the start-up screen can play (start_music_wire.c says why in the
   log); [audio] start_music = false silences either. */
#define START_SOUND_KEY "audio.start_sound"

enum { START_SOUND_HEAL = 0, START_SOUND_AMBIENCE = 1 };

#define START_SOUND_DEFAULT START_SOUND_HEAL

/* the key's word: START_SOUND_HEAL or _AMBIENCE (any case), the default
   for NULL or "", -1 for another word (the caller logs it and uses the
   default) */
static inline int start_sound_parse(const char *word)
{
    static const char *const words[2] = {"heal", "ambience"};

    if (word == NULL || word[0] == '\0') {
        return START_SOUND_DEFAULT;
    }
    for (int s = 0; s < 2; s++) {
        const char *a = word, *b = words[s];

        for (; *a != '\0' && *b != '\0'; a++, b++) {
            const char ca = *a >= 'A' && *a <= 'Z' ? (char)(*a - 'A' + 'a') : *a;

            if (ca != *b) {
                break;
            }
        }
        if (*a == '\0' && *b == '\0') {
            return s;
        }
    }
    return -1;
}

/* "heal" or "ambience" (the key's word), and the name the log and the row
   give ("Heal", "Ambience") */
static inline const char *start_sound_word(int sound)
{
    return sound == START_SOUND_AMBIENCE ? "ambience" : "heal";
}

const char *start_sound_name(int sound);

/* the level at full Master and Music volume: a quarter of full scale */
#define START_MUSIC_LEVEL 0.25
/* the screen shown this long before the music fades in: a screen up for
   less than this stays silent (the screen itself appears only after the
   start's work has taken 250 ms, port/platform/window_host.c) */
#define START_MUSIC_DELAY_MS 1000.0
#define START_MUSIC_FADE_IN_MS 1000.0
#define START_MUSIC_FADE_OUT_MS 300.0
/* the ramp to silence of a fade cut short by the release */
#define START_MUSIC_CUT_MS 5.0

/* --- the track ------------------------------------------------------------- */
#define START_MUSIC_RECORD_BYTES 0x40
#define START_MUSIC_SECTOR 2048u

typedef struct StartMusicTrack {
    char path[49];      /* "sound/ICO_ADPCM/....int" */
    const char *name;   /* the file's name in DATA.DF's directory (into path) */
    uint32_t loopStart; /* bytes */
    uint32_t pass;      /* bytes */
    int pitch;          /* Hz */
    int channels;       /* 1 or 2 */
    int row;            /* the adpcmFile row */
} StartMusicTrack;

/* The record's EE bytes into t: 0, or -1 with the reason in err (a path
   with no ".int", no channels or more than two, a rate outside 8..96 kHz,
   no pass, a loop start at or past the pass's end). */
int start_music_track_parse(const uint8_t rec[START_MUSIC_RECORD_BYTES], int row,
                            StartMusicTrack *t, char *err, size_t errsz);

/* --- the decoder ------------------------------------------------------------- */
#define START_MUSIC_READ_SECTORS 16
/* stereo frames one sector gives: 2048 bytes of one channel, 128 blocks */
#define START_MUSIC_SECTOR_FRAMES_MAX (START_MUSIC_SECTOR / ADPCM_BLOCK_BYTES * ADPCM_BLOCK_SAMPLES)

/* n bytes of the file at off into dst: 0 when all were read, else -1 */
typedef int (*StartMusicReadFn)(void *user, uint64_t off, void *dst, size_t n);

typedef struct StartMusicDecoder {
    StartMusicTrack t;
    StartMusicReadFn read;
    void *user;
    uint64_t pos; /* the next sector to decode, bytes into the file */
    uint8_t buf[START_MUSIC_READ_SECTORS * START_MUSIC_SECTOR];
    uint64_t bufAt;  /* the file offset of buf[0] */
    uint32_t bufLen; /* bytes held */
    adpcm_hist h[2];
    int16_t pcm[START_MUSIC_SECTOR_FRAMES_MAX * 2]; /* one sector's stereo frames */
    int pcmFrames, pcmAt;
    uint32_t loops;  /* times it went back to the loop start */
    uint64_t frames; /* frames given */
    int failed;      /* a read failed: nothing more is given */
    int blankSeen;   /* a pass ended early at a loop-end block (a blank tail) */
} StartMusicDecoder;

void start_music_decoder_init(StartMusicDecoder *d, const StartMusicTrack *t, StartMusicReadFn read,
                              void *user);
/* `frames` stereo frames (S16, interleaved) into out at the track's rate:
   frames, or -1 when a read failed (d->failed) */
int start_music_decode(StartMusicDecoder *d, int16_t *out, int frames);

/* --- the level --------------------------------------------------------------- */
/* START_MUSIC_LEVEL times master and music (each clamped to 0..1) */
double start_music_level(double master, double music);
/* frames of stereo S16 scaled by a gain that moves from g0 at the first
   frame to g1 after the last (rounded, clamped) */
void start_music_apply_gain(int16_t *s, int frames, double g0, double g1);

/* --- the state --------------------------------------------------------------- */
typedef enum StartMusicPhase {
    SM_IDLE = 0, /* no screen yet */
    SM_WAIT,     /* shown, waiting for the delay, the disc or the setting */
    SM_FADE_IN,  /* the gain rising */
    SM_PLAY,     /* full gain */
    SM_FADE_OUT, /* the gain falling (turned off, or the screen ended) */
    SM_OFF,      /* turned off on the screen: silent, the stream closed */
    SM_DONE      /* the screen ended: silent for good */
} StartMusicPhase;

typedef struct StartMusicState {
    int phase;    /* StartMusicPhase */
    int setting;  /* the player's choice, 1 On */
    int possible; /* sound can play at all ([audio] enabled, a window build) */
    int shown, hidden, discKnown;
    double shownAt; /* ms */
    double rampFrom, rampTo, rampAt, rampMs;
    int ended;  /* the fade after hidden or ending is over (DONE) */
    int ending; /* the game's start is next: fading out or done, for good */
    int cut;    /* the release cut a fade short (START_MUSIC_CUT_MS) */
} StartMusicState;

void start_music_state_init(StartMusicState *s, int setting, int possible);
/* the events, at now (ms on one clock) */
void start_music_state_shown(StartMusicState *s, double now);
void start_music_state_disc(StartMusicState *s, double now);
void start_music_state_hidden(StartMusicState *s, double now);
/* the game's start is next (START_EVENT_GAME_NEXT): the fade out from
   wherever the gain is, then DONE; before the shown event, the screen will
   stay silent; the symbol no longer shows */
void start_music_state_ending(StartMusicState *s, double now);
/* the release (start_music_release_for_game): hidden, and a fade still
   sounding cut to START_MUSIC_CUT_MS (cut set); 1 when there was sound to
   cut, 0 when it was already silent (DONE) */
int start_music_state_cut(StartMusicState *s, double now);
/* the symbol: the setting flipped; returns the new setting */
int start_music_state_toggle(StartMusicState *s, double now);
/* the phase moved on by the time (WAIT to FADE_IN once the delay has
   passed and a disc is known, FADE_IN to PLAY, FADE_OUT to OFF or DONE) */
void start_music_state_tick(StartMusicState *s, double now);
/* the gain at now, 0..1 (of the level), without moving the phase */
double start_music_state_gain(const StartMusicState *s, double now);
/* whether the stream should be open (FADE_IN, PLAY, FADE_OUT) */
int start_music_state_streaming(const StartMusicState *s);
/* whether the symbol shows: shown, not hidden or ending, a disc known,
   sound possible */
int start_music_state_symbol(const StartMusicState *s);

/* --- the program's hook -------------------------------------------------------- */
/* Called by host_loop.c right before ico_audio_host_init: the music, if
   any, made silent (a fade still playing cut to START_MUSIC_CUT_MS by its
   worker) without waiting for anything; the time it took logged.  Nothing
   without the program's side (headless builds, tests). */
void start_music_release_for_game(void);
void start_music_set_release_hook(void (*fn)(void));

#ifdef __cplusplus
}
#endif

#endif /* ICO_PORT_AUDIO_START_MUSIC_H */
