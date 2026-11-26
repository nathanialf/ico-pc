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

#endif
