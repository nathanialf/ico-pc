/*
 * port/audio/mix_gain.h
 *
 * The music, effects and voice gains: the SPU2 renders one stereo mix, so the port scales the
 * voices' own volume registers by the category of sound each voice is playing.
 *
 *   - Each of the 48 voice slots carries a category tag, set where the game
 *     decides what plays on it: the sequencer's volume packet
 *     (_SgSeqSeVolume, sce/libsndn2/sound.c) tags a BGM sequence's voice
 *     music and an SE sequence's voice effects, or voice when the SE plays
 *     from the characters' voice bank (com_v.hd, the test the game build
 *     installs: port/game/voice_bank_live.c); an ADPCM stream's open
 *     (adpcmDataSet, ico2/fumi/sound/adpcm_init.c) tags its voices music,
 *     or voice for Yorda's hint voice (streams 101 to 104).
 *   - The driver's two voice volume writes, packet 0x01 (sndn2_host.c) and
 *     packet 0x40 (stream.c), go through ico_audio_gain_voice, which keeps
 *     the raw VOLL/VOLR and writes them scaled by the slot's gain.  At
 *     100 % the written word is the raw word, bit for bit.
 *   - A volume word in sweep mode (bit 15) is written unscaled (logged once
 *     when a gain is below 100 %); the game's voice volumes are all fixed
 *     levels.
 *   - The film category scales the PCM mixer's channel volumes
 *     (stream.c pcm_mix), not a slot; no Settings row sets it, so films
 *     follow the master volume alone.
 *   - A gain change re-issues the cached volumes of the slots it covers,
 *     so it is heard at once.
 *
 * The driver calls ico_audio_gain_voice under the audio lock its serve
 * holds (audio_lock.h); ico_audio_set_gain and ico_audio_gain_reapply,
 * the Settings menu's calls, take the lock themselves, since on the audio
 * device's clock the render runs on SDL's audio thread (audio_host.h).
 */
#ifndef ICO_PORT_AUDIO_MIX_GAIN_H
#define ICO_PORT_AUDIO_MIX_GAIN_H

#include <stddef.h>
#include <stdint.h>

enum {
    ICO_AUDIO_CAT_NONE = -1, /* untagged: unscaled */
    ICO_AUDIO_CAT_MUSIC = 0,
    ICO_AUDIO_CAT_EFFECTS,
    ICO_AUDIO_CAT_FILM,
    ICO_AUDIO_CAT_VOICE, /* never stored in a save state's tags: see the state blocks below */
    ICO_AUDIO_CAT_COUNT
};

#define ICO_AUDIO_GAIN_SLOTS 48
#define ICO_AUDIO_GAIN_ONE 4096 /* q12 */

/* The category of what slot (0..47) plays; out of range is ignored.  The
   tag read back is the category the slot plays at: a stored value outside
   the categories (a later build's save state) reads as effects. */
void ico_audio_tag_slot(int slot, int cat);
int ico_audio_slot_tag(int slot);
/* The ADPCM stream hook: stream number `no` (adpcmFile's index) on slot:
   101..104 (event2/hint*.int, Yorda's hint voice) voice, the rest music.
   Those rows are the hint voices on every disc that has them (the
   region tables' stream_voice_first..last); the North American disc and
   the 2001 previews have fewer rows (96, 96, 90) and no hint voice. */
void ico_audio_tag_stream(int slot, int no);

/* The sequencer's SE hook (_SgSeqSeVolume): the category of an SE
   sequence's voice playing from vab `vabid`: voice when the installed
   test says that vab is the characters' voice bank, else effects. */
int ico_audio_se_category(int vabid);
/* The test the game build installs (port/game/voice_bank_live.c,
   host_loop.c); NULL, the default, makes every SE effects. */
void ico_audio_set_voice_vab_test(int (*is_voice_vab)(int vabid));

/* `gain` 0.0 .. 1.0 (clamped, NaN as 0), stored in 1/4096 steps.  A change
   re-issues the cached volumes of that category's slots. */
void ico_audio_set_gain(int cat, double gain);
int ico_audio_gain_q12(int cat);

/* A voice volume word scaled by q12 (pure): bit 15 clear, the low 15 bits
   are a signed level (the SPU2's fixed mode), scaled with rounding; bit 15
   set (sweep mode) is returned unchanged.  q12 = 4096 is the identity. */
uint16_t ico_audio_gain_scale(uint16_t vol, int q12);
/* vol scaled by the gain of slot's category (unscaled when untagged). */
uint16_t ico_audio_gain_apply(int slot, uint16_t vol);

/* The driver's voice volume write: cache voll/volr as the raw values of
   slot and write VOLL/VOLR scaled (spu2_sd_set_param). */
void ico_audio_gain_voice(int slot, uint16_t voll, uint16_t volr);
/* Re-issue every cached volume; returns how many slots were written (tests;
   a gain change re-issues its own category's). */
int ico_audio_gain_reapply(void);
/* Forget the cached volumes (the driver's init, 0x1E, and its reset). */
void ico_audio_gain_forget(void);

/* A PCM channel volume (the film mixer's 32-bit word) scaled by the film
   gain; the identity at 100 %. */
uint32_t ico_audio_gain_pcm(uint32_t vol);

/* Power-on state: no tags, every gain 100 %, nothing cached (tests). */
void ico_audio_gain_reset(void);

/* Save states (audio_host.c ico_audio_state_register): what the game set,
   three blocks (which 0 the slots' tags, 1 the cached volumes, 2 whether
   the tags are set up), else NULL.  The gains are the player's settings,
   not saved.
     - Block 0 holds NONE, MUSIC, EFFECTS or FILM only: a voice slot is
       stored as EFFECTS, as an earlier version tagged it, so an earlier
       version that loads the state indexes its three gains in range (the
       voices play at its Effects volume there).
     - The voice mark rides in block 1: bit 1 of a cached slot's flag word,
       which an earlier version reads only as zero or not zero.
   After a load, ico_audio_gain_loaded. */
void *ico_audio_gain_state_block(int which, size_t *bytes);
/* After a save state's blocks are put back: the voice slots re-marked from
   block 1 (an earlier version's state has none: its voices play at the
   Effects volume until the game next sets their volume), a stored tag
   outside the categories made effects, then every cached volume re-issued
   under the gains now.  Returns the slots written. */
int ico_audio_gain_loaded(void);

#endif
