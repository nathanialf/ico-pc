/*
 * port/audio/stream_follow.h
 *
 * The ADPCM streams (a scene's sound, the music) kept with the game when
 * the output device is served late.  A device that is not served plays
 * nothing and the SPU2's time stands still (out_sdl.c pull_cb), so
 * everything after the hole sounds that much later.  A short effect starts
 * when the game starts it and is over soon; a stream runs for minutes, so
 * the holes add up in it, seconds in one scene.  Here each stream has the
 * game's time and the SPU2's at its key-on; when it is behind the game and
 * the device lost time meanwhile, the stream is moved on by the part it is
 * behind (spu2.h spu2_voice_skip, a short cross-fade), right after a hole
 * once 15 ms are due, else once 60 ms are.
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
} IcoAudioClock;

/* due at once below this only after a hole, and at any time from the next */
#define ICO_FOLLOW_GAP_FRAMES (48000 * 15 / 1000)
#define ICO_FOLLOW_ANY_FRAMES (48000 * 60 / 1000)

/* The stream whose first voice is slot `slot` (0..47) begins now, at the
   SPU2's time `time`. */
void ico_follow_start(int slot, const IcoAudioClock *c, uint64_t time);
/* Once a callback for a playing stream: the frames it is due to move on, 0
   for none.  `paused` (its pitch is 0): its time stands, and what the game
   steps meanwhile is not owed. */
int ico_follow_due(int slot, const IcoAudioClock *c, uint64_t time, int paused);
/* It moved on by `frames`. */
void ico_follow_moved(int slot, int frames);
/* After the streams of a callback: the note below is this callback's. */
void ico_follow_publish(void);
void ico_follow_reset(void);

/* For the 10 s line, any thread: how far the stream furthest from the game
   is behind it in ms (negative: ahead; 0 and *playing 0 without a stream),
   and the ms and the times streams moved on since the start. */
int ico_follow_note(int *playing, unsigned long long *moved_ms, unsigned long long *moves);

#endif
