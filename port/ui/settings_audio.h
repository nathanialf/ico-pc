/*
 * port/ui/settings_audio.h
 *
 * The Audio page's gain rows, Music volume, Effects volume and Voice
 * volume: each row's [audio] key and its category in the gains
 * (port/audio/mix_gain.h).  settings.c formats and steps the three rows
 * alike through these.
 */
#ifndef PORT_UI_SETTINGS_AUDIO_H
#define PORT_UI_SETTINGS_AUDIO_H

/* "audio.music", "audio.effects" or "audio.voice"; NULL for another row */
const char *ui__gain_key(int opt);
/* ICO_AUDIO_CAT_MUSIC, _EFFECTS or _VOICE; -1 for another row */
int ui__gain_cat(int opt);
/* the key a row shows and steps from: Voice volume's is audio.effects while
   the config has no audio.voice (a file from before the row) */
const char *ui__gain_read_key(int opt);
/* the row's gain set live to v; an Effects step also sets the voice gain
   while the config has no audio.voice */
void ui__gain_set_live(int opt, double v);
/* Music while the game prepares ([audio] start_music, On when missing;
   port/audio/start_music.h): whether it is On, and the key turned over
   (written only when the player steps the row) */
int ui__start_music_on(void);
void ui__start_music_toggle(void);
/* Start-up music volume ([audio] start_music_volume, the default step when
   missing, a value outside the steps held to the nearest;
   port/audio/start_music.h): the step, 1..START_MUSIC_VOLUME_STEPS, and the
   key moved one step down (dir < 0) or up, stopping at the ends: 1 when it
   moved (written only then) */
int ui__start_volume(void);
int ui__start_volume_step(int dir);

#endif
