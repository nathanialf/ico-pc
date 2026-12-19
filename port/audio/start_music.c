/*
 * port/audio/start_music.c
 *
 * The start-up screen's music: the track, the decoder, the level and the
 * state (start_music.h).  No SDL, no thread, no disc.
 */
#include "start_music.h"

#include <stdio.h>
#include <stdlib.h>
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

double start_music_level(double master, double music, int step)
{
    return start_music_volume_gain(step) * clamp01(master) * clamp01(music);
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

/* --- the finish sound (start_music.h) ------------------------------------------------ */

static uint32_t le16(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

/* floor(4096 * 2^((i - 208) / 192)), the driver's pitch table by its
   formula (sndn2_host.c ico_sndn2_pitch_formula), without the maths
   library: the whole octaves exactly, the rest by 2^(1/192) multiplied up */
static uint32_t pitch_table(int i)
{
    const int e = i - 208;
    const int oct = e >= 0 ? e / 192 : -((-e + 191) / 192);
    int rem = e - oct * 192, k;
    double v = 4096.0;

    for (k = 0; k < rem; k++) {
        v *= 1.0036166659754628; /* 2^(1/192) */
    }
    for (k = 0; k < oct; k++) {
        v *= 2.0;
    }
    for (k = 0; k > oct; k--) {
        v *= 0.5;
    }
    return (uint32_t)v;
}

#define PITCH_ENTRIES 608

uint16_t start_gong_pitch(int centre, int fine, int note)
{
    const int up = note >= centre;
    const int d = up ? note - centre : centre - note;
    int idx = (up ? d % 12 : 12 - d % 12) * 16 + 208 + fine;
    uint32_t p;

    idx = idx < 0 ? 0 : idx >= PITCH_ENTRIES ? PITCH_ENTRIES - 1 : idx;
    p = up ? pitch_table(idx) << (d / 12) : pitch_table(idx) >> (d / 12 + 1);
    p = p * 441u / 480u;
    return (uint16_t)(p & 0xFFFFu);
}

/* the sample at bd + vag: its blocks to the end flag (the end block
   included) and whether that block repeats; 0 when it has no end inside bd */
static uint32_t vag_blocks(const uint8_t *bd, size_t bdSize, uint32_t vag, int *looping)
{
    size_t at = vag;
    uint32_t n = 0;

    while (at + ADPCM_BLOCK_BYTES <= bdSize) {
        const uint8_t flags = bd[at + 1];

        n++;
        if (flags & ADPCM_FLAG_LOOP_END) {
            *looping = (flags & ADPCM_FLAG_LOOP_REPEAT) != 0;
            return n;
        }
        at += ADPCM_BLOCK_BYTES;
    }
    return 0;
}

/* the most events read of one effect */
#define GONG_EVENTS_MAX 64

int start_gong_parse(const uint8_t *hd, size_t hdSize, const uint8_t *bd, size_t bdSize, int prog,
                     int tone, StartGongInfo *info, char *err, size_t errsz)
{
    uint32_t seTbl, toneTbl, progs, pe, h, seq, shift;
    size_t at;
    int status = 0, waited = 0, n;

    memset(info, 0, sizeof(*info));
    if (hd == NULL || bd == NULL || hdSize < 0x80 || le32(hd + 0x0C) != 0x64685353u) {
        snprintf(err, errsz, "the bank's header is not a sound bank header (%u bytes)",
                 (unsigned)hdSize);
        return -1;
    }
    seTbl = le32(hd + 0x1C);
    toneTbl = le32(hd + 0x24);
    /* SgVabOpenFakeBody: a sample's word counts 8 bytes when the header's
       word 0x7C is all ones, else 16 */
    shift = le32(hd + 0x7C) == 0xFFFFFFFFu ? 3u : 4u;
    if (prog < 0 || tone < 0 || prog > 0x3FFF || tone > 0x3FFF || seTbl >= hdSize ||
        toneTbl >= hdSize || (uint64_t)seTbl + 2u * ((uint32_t)prog + 2u) > hdSize) {
        snprintf(err, errsz, "the bank's header has no effect table for program %d", prog);
        return -1;
    }
    progs = le16(hd + seTbl) + 1u;
    if ((uint32_t)prog >= progs) {
        snprintf(err, errsz, "the bank has %u programs, not program %d", (unsigned)progs, prog);
        return -1;
    }
    pe = le16(hd + seTbl + 2u * ((uint32_t)prog + 1u));
    h = seTbl + (pe / 2u) * 2u;
    if ((uint64_t)h + 2u * ((uint32_t)tone + 2u) > hdSize) {
        snprintf(err, errsz, "program %d has no tone %d in the bank's header", prog, tone);
        return -1;
    }
    seq = seTbl + le16(hd + h + 2u * ((uint32_t)tone + 1u));
    at = seq;
    for (n = 0; n < GONG_EVENTS_MAX; n++) {
        const uint8_t *e;
        size_t ev;
        uint32_t len, delta = 0;
        int hi;
        uint8_t b;

        if (at >= hdSize) {
            break;
        }
        if (hd[at] & 0x80) {
            status = hd[at];
            ev = at;
        } else if (status != 0 && at > 0) {
            ev = at - 1; /* running status: the data starts here */
        } else {
            break;
        }
        if (ev + 6 > hdSize) {
            break;
        }
        e = hd + ev;
        hi = status & 0xF0;
        if (status == 0xFF && e[1] == 0x2F) {
            if (info->notes == 0) {
                snprintf(err, errsz, "the effect (program %d tone %d) keys no note at its start",
                         prog, tone);
                return -1;
            }
            return 0; /* the effect's end */
        }
        if (hi == 0xA0) {
            len = 4;
        } else if (hi == 0x80) {
            len = 3;
        } else if (hi == 0xB0) {
            /* the controllers sound.c handles, by the bytes each takes */
            static const uint8_t k_known[] = {1, 2, 6, 7, 10, 64, 65, 96, 98, 99};
            size_t k;

            for (k = 0; k < sizeof(k_known) && k_known[k] != e[1]; k++) {}
            if (k == sizeof(k_known)) {
                break;
            }
            len = e[1] == 1 || e[1] == 2 || e[1] == 96    ? 5u
                  : e[1] == 7 || e[1] == 10 || e[1] == 65 ? 6u
                                                          : 3u;
        } else if (hi == 0xC0 || hi == 0xE0) {
            len = 2;
        } else if (status == 0xFF && e[1] == 0x51) {
            len = 4;
        } else {
            break;
        }
        if (hi == 0xA0 && e[2] != 0) {
            /* a key-on: note e[1], velocity e[2], tone record e[3] */
            if (waited) {
                info->later++;
            } else if (info->notes < START_GONG_NOTES_MAX) {
                StartGongNote *g = &info->note[info->notes];
                const uint32_t recAt = toneTbl + 2u * (uint32_t)e[3] + 2u;
                uint32_t rec0, rec;
                const uint8_t *k;

                if ((uint64_t)recAt + 2u > hdSize ||
                    (rec0 = toneTbl + le16(hd + recAt)) + 8u > hdSize) {
                    snprintf(err, errsz, "tone record %u is outside the bank's header",
                             (unsigned)e[3]);
                    return -1;
                }
                if (e[1] >= hd[rec0 + 6]) { /* a note under the record's first plays nothing */
                    rec = rec0 + 8u + (uint32_t)(e[1] - hd[rec0 + 6]) * 16u;
                    if ((uint64_t)rec + 16u > hdSize) {
                        snprintf(err, errsz,
                                 "note %u of tone record %u is outside the bank's header",
                                 (unsigned)e[1], (unsigned)e[3]);
                        return -1;
                    }
                    k = hd + rec;
                    g->note = e[1];
                    g->velocity = e[2];
                    g->centre = k[2];
                    g->fine = (int8_t)k[3];
                    g->volume = k[11];
                    g->pan = k[12];
                    g->vag = le16(k + 4) << shift;
                    g->blocks = vag_blocks(bd, bdSize, g->vag, &g->looping);
                    if (g->blocks == 0) {
                        snprintf(err, errsz,
                                 "note %u's sample at byte %u has no end in the bank's %u bytes",
                                 (unsigned)e[1], (unsigned)g->vag, (unsigned)bdSize);
                        return -1;
                    }
                    g->pitch = start_gong_pitch(g->centre, g->fine, g->note);
                    g->rate = (int)(((uint64_t)g->pitch * 48000u + 2048u) / 4096u);
                    if (g->rate < 1) {
                        snprintf(err, errsz, "note %u plays at no pitch", (unsigned)e[1]);
                        return -1;
                    }
                    info->notes++;
                }
            } else {
                info->later++;
            }
        }
        at = ev + len;
        /* the wait to the next event: seven bits a byte, the top bit set
           on all but the last */
        do {
            if (at >= hdSize) {
                snprintf(err, errsz, "the effect's events run past the bank's header");
                return -1;
            }
            b = hd[at++];
            delta = delta << 7 | (b & 0x7Fu);
        } while (b & 0x80);
        if (delta != 0) {
            waited = 1;
        }
    }
    snprintf(err, errsz, "the effect (program %d tone %d) has an event this reader does not know",
             prog, tone);
    return -1;
}

/* the pan's two levels of 127 (sound.c panTable: 32 steps, hard left to
   hard right) */
static void pan_levels(int pan, int *l, int *r)
{
    const int i = (pan & 0x7F) >> 2;

    if (i < 15) {
        *l = 0x7F;
        *r = 8 * i;
    } else if (i <= 16) {
        *l = *r = 0x78;
    } else {
        *l = 8 * (31 - i);
        *r = 0x7F;
    }
}

int start_gong_render(const StartGongInfo *info, const uint8_t *bd, size_t bdSize, int rate,
                      StartGong *out, char *err, size_t errsz)
{
    const int maxFrames = (int)((double)rate * START_GONG_MAX_MS / 1000.0);
    float *sum = NULL;
    int16_t *mono = NULL;
    uint32_t most = 0;
    int frames = 0, i, n;
    float peak = 0.0f;

    memset(out, 0, sizeof(*out));
    if (rate < TRACK_RATE_MIN || rate > TRACK_RATE_MAX) {
        snprintf(err, errsz, "the stream plays at %d Hz", rate);
        return -1;
    }
    for (n = 0; n < info->notes; n++) {
        const StartGongNote *g = &info->note[n];
        const double len = (double)g->blocks * ADPCM_BLOCK_SAMPLES * (double)rate / (double)g->rate;
        int f = len >= (double)maxFrames ? maxFrames : (int)len + 1;

        if ((uint64_t)g->vag + (uint64_t)g->blocks * ADPCM_BLOCK_BYTES > bdSize || g->rate < 1) {
            snprintf(err, errsz, "a sample is outside the bank's %u bytes", (unsigned)bdSize);
            return -1;
        }
        if (f > maxFrames) {
            f = maxFrames;
        }
        if (len > (double)maxFrames || g->looping) {
            out->cut = 1; /* ended by the limit or at a looping sample's one pass */
        }
        frames = f > frames ? f : frames;
        most = g->blocks > most ? g->blocks : most;
    }
    if (frames <= 0 || most == 0) {
        snprintf(err, errsz, "the effect has no sound");
        return -1;
    }
    sum = calloc((size_t)frames * 2u, sizeof(*sum));
    mono = malloc((size_t)most * ADPCM_BLOCK_SAMPLES * sizeof(*mono));
    out->pcm = malloc((size_t)frames * 2u * sizeof(int16_t));
    if (sum == NULL || mono == NULL || out->pcm == NULL) {
        free(sum);
        free(mono);
        free(out->pcm);
        out->pcm = NULL;
        snprintf(err, errsz, "out of memory");
        return -1;
    }
    for (n = 0; n < info->notes; n++) {
        const StartGongNote *g = &info->note[n];
        const int samples = (int)g->blocks * ADPCM_BLOCK_SAMPLES;
        const double step = (double)g->rate / (double)rate;
        adpcm_hist hist;
        float gl, gr;
        int l, r;

        memset(&hist, 0, sizeof(hist));
        (void)adpcm_decode(bd + g->vag, (int)g->blocks, mono, &hist);
        pan_levels(g->pan, &l, &r);
        gl = (float)g->velocity / 127.0f * (float)g->volume / 127.0f * (float)l / 127.0f;
        gr = (float)g->velocity / 127.0f * (float)g->volume / 127.0f * (float)r / 127.0f;
        for (i = 0; i < frames; i++) {
            const double pos = (double)i * step;
            const int a = (int)pos;
            float v;

            if (a >= samples) {
                break;
            }
            /* between two samples: a straight line (past the last: silence) */
            v = (float)mono[a] +
                ((float)(a + 1 < samples ? mono[a + 1] : 0) - (float)mono[a]) * (float)(pos - a);
            sum[2 * i] += v * gl;
            sum[2 * i + 1] += v * gr;
        }
    }
    free(mono);
    if (out->cut) {
        /* ended at the limit (or after a looping sample's one pass): its
           last START_GONG_END_FADE_MS to silence */
        const int fade = (int)((double)rate * START_GONG_END_FADE_MS / 1000.0);

        for (i = 0; i < fade && i < frames; i++) {
            const float k = (float)i / (float)fade;

            sum[2 * (frames - 1 - i)] *= k;
            sum[2 * (frames - 1 - i) + 1] *= k;
        }
    }
    for (i = 0; i < frames * 2; i++) {
        const float v = sum[i] < 0.0f ? -sum[i] : sum[i];

        peak = v > peak ? v : peak;
    }
    if (peak < 1.0f) {
        free(sum);
        free(out->pcm);
        out->pcm = NULL;
        snprintf(err, errsz, "the effect is silent");
        return -1;
    }
    {
        /* the peak at START_GONG_PEAK of full scale, never above it */
        const float top = (float)(int)(START_GONG_PEAK * 32767.0);
        const float k = top / peak;

        for (i = 0; i < frames * 2; i++) {
            float v = sum[i] * k;

            v = v > top ? top : v < -top ? -top : v;
            out->pcm[i] = (int16_t)(v < 0.0f ? v - 0.5f : v + 0.5f);
        }
    }
    free(sum);
    out->frames = frames;
    out->rate = rate;
    out->peak = (int)peak;
    return 0;
}

void start_gong_free(StartGong *g)
{
    if (g != NULL) {
        free(g->pcm);
        memset(g, 0, sizeof(*g));
    }
}

void start_gong_play_begin(StartGongPlay *p, const StartGong *g)
{
    memset(p, 0, sizeof(*p));
    p->g = g;
    p->duck = g != NULL ? (int)((double)g->rate * START_GONG_DUCK_MS / 1000.0 + 0.5) : 0;
}

int start_gong_play_done(const StartGongPlay *p)
{
    return p->g == NULL || p->at >= p->g->frames;
}

void start_gong_mix(StartGongPlay *p, int16_t *chunk, int n, double level)
{
    const double lv = clamp01(level);
    int i, k;

    if (p->g == NULL) {
        return;
    }
    for (i = 0; i < n; i++) {
        /* the music's share: 1 down to 1 - START_GONG_PEAK across the duck */
        const double duck = p->passed >= p->duck
                                ? 1.0 - START_GONG_PEAK
                                : 1.0 - START_GONG_PEAK * (double)p->passed / (double)p->duck;
        const int sounding = p->passed >= p->duck && p->at < p->g->frames;

        for (k = 0; k < 2; k++) {
            double v = (double)chunk[2 * i + k] * duck;
            int r;

            if (sounding) {
                v += (double)p->g->pcm[2 * p->at + k] * lv;
            }
            /* to the nearest value; one past full scale is counted and
               held (none is, by the rule in start_music.h) */
            r = (int)(v + (v < 0.0 ? -0.5 : 0.5));
            if (r > 32767 || r < -32768) {
                p->clipped++;
                r = r > 0 ? 32767 : -32768;
            }
            chunk[2 * i + k] = (int16_t)r;
        }
        if (sounding) {
            p->at++;
        } else if (p->passed < p->duck) {
            p->passed++;
        }
    }
}
