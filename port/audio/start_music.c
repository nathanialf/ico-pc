/*
 * port/audio/start_music.c
 *
 * The start-up screen's music: the track, the decoder, the level and the
 * state (start_music.h).  No SDL, no thread, no disc.
 */
#include "start_music.h"

#include <stdio.h>
#include <string.h>

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* the most sectors a pass may hold (a 2 GB file) */
#define TRACK_SECTORS_MAX 0x100000u
#define TRACK_RATE_MIN 8000
#define TRACK_RATE_MAX 96000

int start_music_track_parse(const uint8_t rec[START_MUSIC_RECORD_BYTES], int row,
                            StartMusicTrack *t, char *err, size_t errsz)
{
    const uint32_t loopSectors = le32(rec + 0x30), sectors = le32(rec + 0x34);
    const uint32_t pitch = le32(rec + 0x38), channels = le32(rec + 0x3C);
    const char *slash;
    size_t n;

    memset(t, 0, sizeof(*t));
    memcpy(t->path, rec, 48);
    t->path[48] = '\0';
    n = strlen(t->path);
    t->row = row;
    if (n < 5 || t->path[n - 4] != '.' || (t->path[n - 3] | 0x20) != 'i' ||
        (t->path[n - 2] | 0x20) != 'n' || (t->path[n - 1] | 0x20) != 't') {
        snprintf(err, errsz, "adpcmFile row %d names no .int stream (\"%s\")", row, t->path);
        return -1;
    }
    slash = strrchr(t->path, '/');
    t->name = slash != NULL ? slash + 1 : t->path;
    if (channels < 1 || channels > 2) {
        snprintf(err, errsz, "adpcmFile row %d (%s) has %u channels", row, t->path,
                 (unsigned)channels);
        return -1;
    }
    if (pitch < TRACK_RATE_MIN || pitch > TRACK_RATE_MAX) {
        snprintf(err, errsz, "adpcmFile row %d (%s) plays at %u Hz", row, t->path, (unsigned)pitch);
        return -1;
    }
    if (sectors == 0 || sectors > TRACK_SECTORS_MAX || loopSectors >= sectors) {
        snprintf(err, errsz, "adpcmFile row %d (%s): a pass of %u sectors looping from %u", row,
                 t->path, (unsigned)sectors, (unsigned)loopSectors);
        return -1;
    }
    t->loopStart = loopSectors * START_MUSIC_SECTOR;
    t->pass = sectors * START_MUSIC_SECTOR;
    t->pitch = (int)pitch;
    t->channels = (int)channels;
    return 0;
}

void start_music_decoder_init(StartMusicDecoder *d, const StartMusicTrack *t, StartMusicReadFn read,
                              void *user)
{
    memset(d, 0, sizeof(*d));
    d->t = *t;
    d->t.name = NULL; /* into the caller's copy: not used here */
    d->read = read;
    d->user = user;
}

/* buf holding the sector at off (a whole read of up to
   START_MUSIC_READ_SECTORS sectors, never past the pass) */
static int fill(StartMusicDecoder *d, uint64_t off)
{
    uint64_t n = (uint64_t)START_MUSIC_READ_SECTORS * START_MUSIC_SECTOR;

    if (d->bufLen > 0 && off >= d->bufAt && off + START_MUSIC_SECTOR <= d->bufAt + d->bufLen) {
        return 0;
    }
    if (off + n > d->t.pass) {
        n = d->t.pass - off;
    }
    d->bufLen = 0;
    if (n < START_MUSIC_SECTOR || d->read(d->user, off, d->buf, (size_t)n) != 0) {
        return -1;
    }
    d->bufAt = off;
    d->bufLen = (uint32_t)n;
    return 0;
}

/* whether any block of the sector has the loop-end flag (the SPU would stop
   or loop there: on the disc only a blank tail has one, gallery.h) */
static int has_end_block(const uint8_t *sec)
{
    uint32_t b;

    for (b = 0; b < START_MUSIC_SECTOR / ADPCM_BLOCK_BYTES; b++) {
        if (sec[b * ADPCM_BLOCK_BYTES + 1] & ADPCM_FLAG_LOOP_END) {
            return 1;
        }
    }
    return 0;
}

/* the next sector decoded into pcm: 0, or -1 (failed) */
static int next_sector(StartMusicDecoder *d)
{
    const int c = d->t.channels;
    const uint32_t per = START_MUSIC_SECTOR / (uint32_t)c;
    const uint32_t blocks = per / ADPCM_BLOCK_BYTES;
    int16_t one[ADPCM_BLOCK_SAMPLES];
    int tries;

    for (tries = 0; tries < 2; tries++) {
        const uint8_t *sec;
        uint32_t b;
        int ch, k;

        if (d->pos >= d->t.pass) {
            d->pos = d->t.loopStart;
            d->loops++;
        }
        if (fill(d, d->pos) != 0) {
            d->failed = 1;
            return -1;
        }
        sec = d->buf + (d->pos - d->bufAt);
        if (has_end_block(sec)) {
            /* the pass ends here: on at the loop start (a second one in a
               row is a loop start that is blank too: nothing to play) */
            d->blankSeen = 1;
            d->pos = d->t.pass;
            continue;
        }
        for (ch = 0; ch < c; ch++) {
            for (b = 0; b < blocks; b++) {
                adpcm_decode_block(sec + (uint32_t)ch * per + b * ADPCM_BLOCK_BYTES, one,
                                   &d->h[ch]);
                for (k = 0; k < ADPCM_BLOCK_SAMPLES; k++) {
                    const uint32_t f = b * ADPCM_BLOCK_SAMPLES + (uint32_t)k;

                    d->pcm[f * 2 + (uint32_t)ch] = one[k];
                    if (c == 1) {
                        d->pcm[f * 2 + 1] = one[k];
                    }
                }
            }
        }
        d->pcmFrames = (int)(blocks * ADPCM_BLOCK_SAMPLES);
        d->pcmAt = 0;
        d->pos += START_MUSIC_SECTOR;
        return 0;
    }
    d->failed = 1;
    return -1;
}

int start_music_decode(StartMusicDecoder *d, int16_t *out, int frames)
{
    int done = 0;

    if (d->failed) {
        return -1;
    }
    while (done < frames) {
        int n;

        if (d->pcmAt >= d->pcmFrames && next_sector(d) != 0) {
            return -1;
        }
        n = d->pcmFrames - d->pcmAt;
        if (n > frames - done) {
            n = frames - done;
        }
        memcpy(out + (size_t)done * 2, d->pcm + (size_t)d->pcmAt * 2,
               (size_t)n * 2 * sizeof(int16_t));
        d->pcmAt += n;
        done += n;
    }
    d->frames += (uint64_t)frames;
    return frames;
}

static double clamp01(double v)
{
    return v < 0.0 ? 0.0 : v > 1.0 ? 1.0 : v;
}

double start_music_level(double master, double music)
{
    return START_MUSIC_LEVEL * clamp01(master) * clamp01(music);
}

void start_music_apply_gain(int16_t *s, int frames, double g0, double g1)
{
    int i, k;

    for (i = 0; i < frames; i++) {
        const double g = frames > 1 ? g0 + (g1 - g0) * (double)i / (double)(frames - 1) : g0;

        for (k = 0; k < 2; k++) {
            double v = (double)s[i * 2 + k] * g;

            v += v < 0.0 ? -0.5 : 0.5;
            s[i * 2 + k] = (int16_t)(v > 32767.0 ? 32767 : v < -32768.0 ? -32768 : (int)v);
        }
    }
}

/* --- the state ---------------------------------------------------------------- */

static void end_fade(StartMusicState *s, double now, double ms); /* at the end */

static void ramp(StartMusicState *s, double now, double to, double ms)
{
    s->rampFrom = start_music_state_gain(s, now);
    s->rampTo = to;
    s->rampAt = now;
    s->rampMs = ms;
}

void start_music_state_init(StartMusicState *s, int setting, int possible)
{
    memset(s, 0, sizeof(*s));
    s->phase = SM_IDLE;
    s->setting = setting != 0;
    s->possible = possible != 0;
}

double start_music_state_gain(const StartMusicState *s, double now)
{
    double t;

    if (s->rampMs <= 0.0 || now >= s->rampAt + s->rampMs) {
        return s->rampTo;
    }
    t = now <= s->rampAt ? 0.0 : (now - s->rampAt) / s->rampMs;
    return s->rampFrom + (s->rampTo - s->rampFrom) * t;
}

/* whether the music may start now */
static int may_play(const StartMusicState *s, double now)
{
    return s->setting && s->possible && s->discKnown && s->shown && !s->hidden && !s->ending &&
           now >= s->shownAt + START_MUSIC_DELAY_MS;
}

void start_music_state_tick(StartMusicState *s, double now)
{
    switch (s->phase) {
    case SM_WAIT:
        if (may_play(s, now)) {
            s->phase = SM_FADE_IN;
            ramp(s, now, 1.0, START_MUSIC_FADE_IN_MS);
        }
        break;
    case SM_FADE_IN:
        if (now >= s->rampAt + s->rampMs) {
            s->phase = SM_PLAY;
        }
        break;
    case SM_FADE_OUT:
        if (now >= s->rampAt + s->rampMs) {
            s->phase = s->hidden || s->ending ? SM_DONE : SM_OFF;
            s->ended = s->hidden || s->ending;
        }
        break;
    default:
        break;
    }
}

void start_music_state_shown(StartMusicState *s, double now)
{
    if (s->shown) {
        return;
    }
    s->shown = 1;
    s->shownAt = now;
    if (s->phase == SM_IDLE && s->ending) {
        s->phase = SM_DONE;
        s->ended = 1;
    } else if (s->phase == SM_IDLE) {
        s->phase = s->setting ? SM_WAIT : SM_OFF;
    }
    start_music_state_tick(s, now);
}

void start_music_state_disc(StartMusicState *s, double now)
{
    s->discKnown = 1;
    start_music_state_tick(s, now);
}

void start_music_state_hidden(StartMusicState *s, double now)
{
    if (s->hidden) {
        return;
    }
    s->hidden = 1;
    end_fade(s, now, START_MUSIC_FADE_OUT_MS);
}

int start_music_state_toggle(StartMusicState *s, double now)
{
    start_music_state_tick(s, now);
    s->setting = !s->setting;
    if (s->hidden || s->ending || !s->shown) {
        return s->setting;
    }
    if (!s->setting) {
        if (start_music_state_gain(s, now) > 0.0) {
            s->phase = SM_FADE_OUT;
            ramp(s, now, 0.0, START_MUSIC_FADE_OUT_MS);
        } else {
            s->phase = SM_OFF;
            ramp(s, now, 0.0, 0.0);
        }
        return 0;
    }
    if (may_play(s, now)) {
        /* on again: up from wherever the gain is */
        s->phase = SM_FADE_IN;
        ramp(s, now, 1.0, START_MUSIC_FADE_IN_MS);
    } else {
        s->phase = SM_WAIT;
    }
    return 1;
}

int start_music_state_streaming(const StartMusicState *s)
{
    return s->phase == SM_FADE_IN || s->phase == SM_PLAY || s->phase == SM_FADE_OUT;
}

int start_music_state_symbol(const StartMusicState *s)
{
    return s->shown && !s->hidden && !s->ending && s->discKnown && s->possible;
}

/* --- the program's hook ------------------------------------------------------------ */

/* file statics at the end of the file's data */
static void (*s_releaseHook)(void);

void start_music_set_release_hook(void (*fn)(void))
{
    s_releaseHook = fn;
}

void start_music_release_for_game(void)
{
    if (s_releaseHook != NULL) {
        s_releaseHook();
    }
}

/* --- the end in two steps ---------------------------------------------------------- */

void start_music_state_ending(StartMusicState *s, double now)
{
    if (s->hidden || s->ending) {
        return;
    }
    s->ending = 1;
    if (s->phase != SM_IDLE) {
        start_music_state_tick(s, now);
        end_fade(s, now, START_MUSIC_FADE_OUT_MS);
    }
}

int start_music_state_cut(StartMusicState *s, double now)
{
    start_music_state_tick(s, now);
    s->hidden = 1;
    if (start_music_state_gain(s, now) <= 0.0 || !start_music_state_streaming(s)) {
        end_fade(s, now, 0.0);
        return 0;
    }
    s->cut = 1;
    end_fade(s, now, START_MUSIC_CUT_MS);
    return 1;
}

/* the gain to 0 over ms from wherever it is (FADE_OUT), or DONE at once
   when silent already */
static void end_fade(StartMusicState *s, double now, double ms)
{
    if (ms > 0.0 && start_music_state_gain(s, now) > 0.0) {
        s->phase = SM_FADE_OUT;
        ramp(s, now, 0.0, ms);
    } else {
        s->phase = SM_DONE;
        s->ended = 1;
        ramp(s, now, 0.0, 0.0);
    }
}

/* --- the sound chosen ---------------------------------------------------------------- */

static int same_word(const char *a, const char *b)
{
    for (; *a != '\0' && *b != '\0'; a++, b++) {
        const char ca = *a >= 'A' && *a <= 'Z' ? (char)(*a - 'A' + 'a') : *a;

        if (ca != *b) {
            return 0;
        }
    }
    return *a == '\0' && *b == '\0';
}

int start_sound_parse(const char *word)
{
    if (word == NULL || word[0] == '\0') {
        return START_SOUND_DEFAULT;
    }
    if (same_word(word, "heal")) {
        return START_SOUND_HEAL;
    }
    if (same_word(word, "ambience")) {
        return START_SOUND_AMBIENCE;
    }
    return -1;
}

const char *start_sound_word(int sound)
{
    return sound == START_SOUND_AMBIENCE ? "ambience" : "heal";
}

const char *start_sound_name(int sound)
{
    return sound == START_SOUND_AMBIENCE ? "Ambience" : "Heal";
}
