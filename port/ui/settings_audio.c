/*
 * port/ui/settings_audio.c
 *
 * The Audio page's gain rows (settings_audio.h).  A row's key is read with
 * 1.0 when it is missing and written only when the player steps the row
 * (settings.c ui_settings_step), so a config without audio.voice keeps
 * Voice volume at 100 % and is not rewritten for it.
 */
#include "settings_audio.h"

#include <stddef.h>

#include "mix_gain.h"
#include "settings.h"

const char *ui__gain_key(int opt)
{
    switch (opt) {
    case UI_OPT_MUSIC:
        return "audio.music";
    case UI_OPT_EFFECTS:
        return "audio.effects";
    case UI_OPT_VOICE:
        return "audio.voice";
    default:
        return NULL;
    }
}

int ui__gain_cat(int opt)
{
    switch (opt) {
    case UI_OPT_MUSIC:
        return ICO_AUDIO_CAT_MUSIC;
    case UI_OPT_EFFECTS:
        return ICO_AUDIO_CAT_EFFECTS;
    case UI_OPT_VOICE:
        return ICO_AUDIO_CAT_VOICE;
    default:
        return -1;
    }
}
