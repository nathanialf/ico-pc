/*
 * port/audio/voice_note.h
 *
 * The sound effects that did not play to their end, and the characters'
 * voices called for again soon after (docs/port/PLATFORM_DIAGNOSTICS.md, "A
 * voice cut short or said twice"), written from the window's 10 s block:
 *
 *   audio: voice: "yorda_call" (bank 5, program 3, tone 0) stopped by the game
 *     0.41 s into its 1.32 s, 0.44 s after its start (13 of the game's
 *     vsyncs: 49 % speed)
 *   audio: voice: "yorda_call" (bank 5, program 3, tone 0) called again 0.92 s
 *     after the time before (27 of the game's vsyncs: 49 % speed)
 *   audio: voice: the loop "rope" (bank 2, program 1, tone 4) lost its voice
 *     to "step" (bank 1, program 0, tone 2) 3.10 s after its start (...)
 *   audio: voices: 3 cut short, 1 loops lost, 2 called again within 5 s; 2 not
 *     written
 *
 * The names are the game's own table's, where the program gave a resolver,
 * asked as the voice ends (a bank's number is soon another bank's).
 * What is noted: a one-shot sample of the characters' voice bank ended by a
 * key-off or another sound before its end; a looping sample of any bank whose
 * voice another sound took; the voice bank's same sound begun again within
 * VOICE_NOTE_AGAIN_MS.  Effects outside the voice bank restart and replace
 * each other by design and are not noted.
 *
 * Everything runs on the game's thread, where the sequencer
 * (sce/libsndn2/sound.c) keys the voices; nothing on the audio thread.  The
 * audio lock is held for the read of four registers of a voice that is ending.
 * No allocation.  Nothing is noted until ico_voice_note_install (a program
 * without a window writes none).
 */
#ifndef ICO_PORT_AUDIO_VOICE_NOTE_H
#define ICO_PORT_AUDIO_VOICE_NOTE_H

#include <stddef.h>

#define VOICE_NOTE_AGAIN_MS 5000.0
#define VOICE_NOTE_LINES 4 /* a block */

typedef struct IcoVoiceNoteHost {
    double (*nowMs)(void);    /* a clock that goes on */
    unsigned (*vsyncs)(void); /* the game's vsyncs so far */
    int (*hz)(void);          /* the game's vsyncs a second at full speed */
    /* a sound's name in the game's tables; false: none (may be NULL) */
    int (*name)(int vab, int prog, int tone, char *buf, size_t size);
} IcoVoiceNoteHost;

void ico_voice_note_install(const IcoVoiceNoteHost *host);

/* --- the sequencer's calls (sound.c) */
/* SgSePlay took a sound */
void ico_voice_note_play(int vab, int prog, int tone);
/* a sound is given `slot`, before its registers are written; sounding: the
   slot's voice was another's, still sounding */
void ico_voice_note_start(int slot, int sounding, int vab, int prog, int tone);
/* a sound effect's voice is keyed off by `path` (the sequencer's function) */
void ico_voice_note_keyoff(int slot, const char *path);

/* a save state was loaded: the sounds begun before it are forgotten (its vsync
   count and voices are another moment's); what was noted stays */
void ico_voice_note_state_loaded(void);

/* the 10 s block's lines, to stderr; none when nothing was noted */
void ico_voice_note_block(void);
/* the same into buf, a line a '\n' (the tests); the length */
size_t ico_voice_note_text(char *buf, size_t size);

#endif
