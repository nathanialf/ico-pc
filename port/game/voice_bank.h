/*
 * port/game/voice_bank.h
 *
 * Voice volume's sound effects: the characters' voice bank among the
 * sequencer's vabs (voice_bank_live.c, header comment; the gains are
 * port/audio/mix_gain.h's).
 */
#ifndef ICO_PORT_GAME_VOICE_BANK_H
#define ICO_PORT_GAME_VOICE_BANK_H

#include <stddef.h>

/* Whether path (a seFile header path, at most n bytes) names the voice
   bank's file, com_v.hd, as its last part (case-insensitive). */
int ico_voice_bank_file(const char *path, size_t n);
/* The running disc's seFile rows that name it, up to max into rows; the
   count (0: none, logged once a disc). */
int ico_voice_bank_rows(int *rows, int max);
/* Whether vab id `vabid` is open for one of those rows (the sound data
   area's effect bank entry for the row, resident with that vab). */
int ico_voice_bank_is_vab(int vabid);
/* The label the game's tables give the effect a vab's program and tone is
   (sound_name_live.c); 0 where they name none */
int ico_sound_name(int vab, int prog, int tone, char *buf, size_t size);
/* Whether the game has disc stream `no` open to be played to its end once: a
   scene's or a script's voice, a one-time cue; 0 for one that loops (music,
   thunder, the sea) and for Yorda's hint voices, which nothing waits on.
   Game speed asks (port/platform/window_speed.h). */
int ico_voice_plays_once(int no);
/* The disc streams the game has open, for the watches a save state's load
   makes again (port/audio/stream_watch.h ico_audio_stream_open_source): at
   most max into out; the count. */
struct IcoAudioStreamOpen;
int ico_voice_streams_open(struct IcoAudioStreamOpen *out, int max);
/* Installs ico_voice_bank_is_vab as the gains' voice test and
   ico_voice_streams_open as the watches' source (host_loop.c). */
void ico_voice_bank_install(void);

#endif
