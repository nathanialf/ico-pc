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
 *    and Music volumes ([audio] volume, music), as the game's own sound is
 *    under them: there is one volume, the game's, and the control beside
 *    the symbol sets it (start_master_step);
 *  - the finish sound: the menus' "decide" effect, the low gong the save
 *    screen plays when a choice is confirmed, read from the disc's own
 *    sound bank and rendered once (start_gong_parse, _render), mixed over
 *    the music's fade out when the bar finishes (start_gong_mix);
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
 *    segment before the game's is over; start_music_state_ending), the
 *    finish sound is mixed over it, and the worker closes the stream once
 *    both have played;
 *  - host_loop.c calls start_music_release_for_game right before the
 *    game's own audio starts (ico_audio_host_init): it waits for nothing.
 *    With the finish sound playing (or due) the worker is left to play it
 *    and the fade to their end on its own stream, then closes it and ends.
 *    Without one (a disc with no such effect, the gong over already) a
 *    fade still playing is cut (start_music_state_cut): the worker drops
 *    what is queued and puts START_MUSIC_CUT_MS of the same sound ramped
 *    to silence, then closes the stream and ends.  Either way the worker
 *    is joined later (the screen's hidden event, the next change of
 *    graphics or the window's close).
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

/* The level at full Master and Music volume: a quarter of full scale, as
   every release has played it.  The music has no volume of its own. */
#define START_MUSIC_LEVEL 0.25

/* The game's Master volume (the row Options > Audio > Volume): config.toml's
   [audio] volume, 0 to 1, moved a tenth at a press and shown in per cent.
   The level display beside the symbol shows it and sets it, in the same
   steps, so the two screens always agree: the Options row steps with
   start_master_step too (port/ui/settings.c).  The music and the finish
   sound follow it as the game's sound does. */
#define START_MASTER_KEY "audio.volume"
#define START_MASTER_STEPS 10

/* a volume as the output applies it: held to 0..1, NaN as 0 */
static inline double start_master_unit(double v)
{
    if (!(v > 0.0)) {
        return 0.0;
    }
    return v < 1.0 ? v : 1.0;
}

/* the nearest tenth of a 0..1 volume: 0..START_MASTER_STEPS */
static inline int start_master_tenth(double v)
{
    const int t = (int)(start_master_unit(v) * (double)START_MASTER_STEPS + 0.5);

    return t < 0 ? 0 : t > START_MASTER_STEPS ? START_MASTER_STEPS : t;
}

/* a 0..1 volume moved a tenth down (dir < 0) or up from its nearest tenth,
   held at 0 and 1 */
static inline double start_master_step(double v, int dir)
{
    const int t = start_master_tenth(v) + (dir < 0 ? -1 : dir > 0 ? 1 : 0);

    return (double)(t < 0                    ? 0
                    : t > START_MASTER_STEPS ? START_MASTER_STEPS
                                             : t) /
           (double)START_MASTER_STEPS;
}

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
/* START_MUSIC_LEVEL times master and music (each held to 0..1) */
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

/* --- the finish sound ------------------------------------------------------------
 * When the bar finishes (the music's fade out begins), the menus' "decide"
 * effect plays once: the low gong of the save screen, the sound the game
 * plays when a choice there is confirmed (ico2/common/src/layout_action.c
 * POSITIVE_SE; port/core/region.h menu_decide_se).  It is an effect of a
 * sound bank, not a stream: the bank's header (.hd, "SShd") lists the
 * effect's events, each key-on naming a tone record with its sample's
 * place in the bank's body (.bd, SPU ADPCM), its centre note and fine
 * tune, its volume and its pan (sce/libsndn2/sound.c _SgSeMain reads the
 * same bytes).  start_gong_parse takes the key-ons at the effect's start
 * (three on five discs: a stereo pair and the first sample again lower;
 * four on the August 2001 preview, one on the June 2001 demo);
 * start_gong_render decodes each sample (adpcm.h), plays it at its own
 * pitch (the driver's rule: port/audio/sndn2_host.c
 * ico_sndn2_pitch_compute with its formula table) and its own velocity,
 * volume and pan into stereo frames at the stream's rate, and scales the
 * sum so its peak is START_GONG_PEAK of full scale.  Not applied: the
 * SPU's envelope (an attack of a few ms on some of the notes, then held to
 * the sample's end) and the game's reverb.
 *
 * The mix (start_gong_mix) cannot clip: over the first START_GONG_DUCK_MS
 * the music, already fading, is brought to 1 - START_GONG_PEAK of its
 * level, then the gong is added at START_GONG_PEAK of the same level
 * (start_music_level: START_MUSIC_LEVEL under Master and Music), so the two
 * never sum past that level: at most START_MUSIC_LEVEL of full scale with
 * Master and Music at 100 %, the gong's own peak half of that.  The rule
 * holds for any level up to full scale. */
#define START_GONG_NOTES_MAX 8
#define START_GONG_PEAK 0.5
#define START_GONG_DUCK_MS 10.0
/* a longer effect (or one whose sample loops) is ended here, faded over
   its last START_GONG_END_FADE_MS */
#define START_GONG_MAX_MS 3000.0
#define START_GONG_END_FADE_MS 50.0
/* the gong starts only within this long of the bar's finish (a reader
   still busy with the disc or the device then leaves it out, logged) */
#define START_GONG_LATE_MS 250.0

typedef struct StartGongNote {
    uint8_t note, velocity; /* the key-on's */
    uint8_t centre;         /* the tone's centre note */
    int8_t fine;            /* and fine tune, 1/16 of a semitone */
    uint8_t volume, pan;    /* the tone's (0..127; pan 64 the middle) */
    uint32_t vag;           /* the sample's byte offset in the .bd */
    uint32_t blocks;        /* its 16-byte blocks, the end block included */
    int looping;            /* its end block repeats (one pass is played) */
    uint16_t pitch;         /* the SPU's pitch word (0x1000: 48000 Hz) */
    int rate;               /* Hz */
} StartGongNote;

typedef struct StartGongInfo {
    int notes;
    StartGongNote note[START_GONG_NOTES_MAX];
    int later; /* key-ons after the effect's first wait: not played */
} StartGongInfo;

/* The SPU pitch word of a key-on of `note` on a tone centred on `centre`
   with fine tune `fine`, no bend (ico_sndn2_pitch_compute with the formula
   table floor(4096 * 2^((i - 208) / 192))); 0x1000 is 48000 Hz, and a note
   at its centre plays at 44100 Hz. */
uint16_t start_gong_pitch(int centre, int fine, int note);

/* The effect `tone` of program `prog` in the bank header hd, its samples
   checked against the body bd: 0 with the key-ons at its start in info, or
   -1 with the reason in err (not a bank header, no such program or tone, an
   event the reader does not know, a record or a sample outside the files,
   a sample with no end, no key-on at all). */
int start_gong_parse(const uint8_t *hd, size_t hdSize, const uint8_t *bd, size_t bdSize, int prog,
                     int tone, StartGongInfo *info, char *err, size_t errsz);

typedef struct StartGong {
    int16_t *pcm; /* stereo S16 frames at rate, peak START_GONG_PEAK of full scale */
    int frames, rate;
    int peak; /* the sum's peak before the scale (of 32767 a voice at full volume) */
    int cut;  /* ended at START_GONG_MAX_MS, or a sample loops: the end faded */
} StartGong;

/* info's notes rendered at `rate` Hz into out (its pcm made with malloc:
   start_gong_free): 0, or -1 with the reason in err (no memory, a silent
   effect, a rate outside 8..96 kHz). */
int start_gong_render(const StartGongInfo *info, const uint8_t *bd, size_t bdSize, int rate,
                      StartGong *out, char *err, size_t errsz);
void start_gong_free(StartGong *g);

typedef struct StartGongPlay {
    const StartGong *g;
    int duck;    /* the duck's length, frames */
    int passed;  /* frames of the duck passed */
    int at;      /* the gong's frames mixed */
    int clipped; /* samples that had to be held to full scale (0 by the rule above) */
} StartGongPlay;

/* the gong armed: the next frames mixed start the duck */
void start_gong_play_begin(StartGongPlay *p, const StartGong *g);
/* n stereo frames about to be queued, the music in them at its level and
   fade (silence when it has none): the duck, then the gong added at `level`
   (start_music_level: 0..1) */
void start_gong_mix(StartGongPlay *p, int16_t *chunk, int n, double level);
/* whether every frame of the gong has been mixed */
int start_gong_play_done(const StartGongPlay *p);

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
