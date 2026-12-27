/*
 * port/audio/stream_follow.h
 *
 * The ADPCM streams (a scene's sound, the music) kept with the game when
 * the output device is served late.  A device that is not served plays
 * nothing and the SPU2's time stands still (out_sdl.c pull_cb), so
 * everything after the hole sounds that much later.  A short effect starts
 * when the game starts it and is over soon; a stream runs for minutes, so
 * the holes add up in it, seconds in one scene.  Here each stream has the
 * game's time and the SPU2's at its key-on.  What it is behind the game, as
 * far as the device lost that time since, is its debt:
 *
 *   - up to ICO_FOLLOW_ON_FRAMES (40 ms) nothing is done: late callbacks
 *     now and then on a machine that keeps up change no sample;
 *   - from there it plays 0.25 % faster (spu2.h spu2_voice_faster, the size
 *     of ICO_AUDIO_TRIM, 4 cents, which is not heard) until 10 ms are left:
 *     2.5 ms made up a second;
 *   - from ICO_FOLLOW_CUT_FRAMES (80 ms) all of it is moved over at once,
 *     with a 10 ms cross-fade (spu2_voice_skip).  With the 30 ms or so the
 *     output takes anyway, sound any later is noticeably behind its
 *     picture (ITU-R BT.1359 puts that at 125 ms), and 0.25 % needs over
 *     half a minute for it while new holes add to it.
 *
 * Only the device's lost time is made up: with no late callback the lost
 * time is 0 and nothing moves, so the output is what it always was.  How
 * far behind is the mean over the last 16 callbacks, because the game steps
 * several vsyncs at once when its pictures are slow; right after a hole, the
 * hole on top of the mean, but no more than the game has stepped by then.
 *
 * The accounting only (no driver state, no SPU2): stream.c st_adpcm_follow
 * finds the streams and how far each may move.  Every call but the note is
 * under the audio lock.  Not in a save state: a load begins it again
 * (sndn2_host.c ico_sndn2_host_loaded).
 */
#ifndef ICO_PORT_AUDIO_STREAM_FOLLOW_H
#define ICO_PORT_AUDIO_STREAM_FOLLOW_H

#include <stddef.h>
#include <stdint.h>

/* The output's clock (audio_host.h ico_audio_sdl_clock), frames at 48 kHz. */
typedef struct IcoAudioClock {
    uint64_t game; /* the game's, every vsync it stepped */
    int64_t lost;  /* the time the SPU2 was not played: the device not served, and in the
                      seconds around that the silence at the output's bound and its trim;
                      in all, 0 with no late callback */
    int gap;       /* this callback came late: the device just played a hole */
    int rest;      /* this render goes on with a callback that has rendered already */
    int period;    /* the device's period; 0: the game's clock renders */
} IcoAudioClock;

#define ICO_FOLLOW_OFF_FRAMES (48000 * 10 / 1000)
#define ICO_FOLLOW_ON_FRAMES (48000 * 40 / 1000)
#define ICO_FOLLOW_CUT_FRAMES (48000 * 80 / 1000)
/* a cut that finds too little of the ring filled is made in parts of at
   least this */
#define ICO_FOLLOW_PART_FRAMES (48000 * 60 / 1000)
/* the pitch register's 1/N is added while a stream plays faster: 0.25 % */
#define ICO_FOLLOW_FASTER 400

/* The stream whose first voice is slot `slot` (0..47) begins now, at the
   SPU2's time `time`. */
void ico_follow_start(int slot, const IcoAudioClock *c, uint64_t time);
/* Once a callback for a playing stream of pitch `pitch`: the frames it is
   due to be cut on by, 0 for none.  *add: what its pitch gets from here
   until the next call (0: none).  `pitch` 0 (paused): its time stands, and
   what the game steps meanwhile is not owed. */
int ico_follow_due(int slot, const IcoAudioClock *c, uint64_t time, unsigned pitch, unsigned *add);
/* It moved on by `frames`. */
void ico_follow_moved(int slot, int frames);
/* It waited `frames` in silence for a refill (stream.c stops): that much
   later than the game, and made up like the device's lost time. */
void ico_follow_waited(int slot, int frames);
/* After the streams of a callback: the note below is this callback's. */
void ico_follow_publish(void);
void ico_follow_reset(void);

/* For the 10 s line, any thread. */
typedef struct IcoFollowNote {
    int playing;   /* a stream plays */
    int behind_ms; /* the one furthest from the game (negative: ahead) */
    /* since the start: moved over in cuts, how many, made up by playing
       faster, and the time some stream did */
    unsigned long long cut_ms, cuts, made_ms, faster_ms;
} IcoFollowNote;

void ico_follow_note(IcoFollowNote *out);

#endif
