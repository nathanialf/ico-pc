/*
 * port/ui/settings_audio.c
 *
 * The Audio page's gain rows (settings_audio.h).  A row's key is read with
 * 1.0 when it is missing and written only when the player steps the row
 * (settings.c ui_settings_step).  A config without audio.voice (one from
 * before the row) gives Voice volume its Effects volume, which those sounds
 * followed until then, and is not rewritten for it: until the player steps
 * Voice volume, an Effects step moves the voice gain too
 * (host_config.c exports the same at start).
 */
#include "settings_audio.h"

#include <stddef.h>

#include "config.h"
#include "mix_gain.h"
#include "settings.h"
#include "start_music.h"

/* whether the config has no audio.voice, so Voice volume reads Effects' */
static int voice_follows_effects(void)
{
    return ico_config_get_string("audio.voice", NULL) == NULL;
}

const char *ui__gain_read_key(int opt)
{
    if (opt == UI_OPT_VOICE && voice_follows_effects()) {
        return "audio.effects";
    }
    return ui__gain_key(opt);
}

void ui__gain_set_live(int opt, double v)
{
    ico_audio_set_gain(ui__gain_cat(opt), v);
    if (opt == UI_OPT_EFFECTS && voice_follows_effects()) {
        ico_audio_set_gain(ICO_AUDIO_CAT_VOICE, v);
    }
}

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

int ui__start_music_on(void)
{
    return ico_config_get_bool(START_MUSIC_KEY, START_MUSIC_DEFAULT) != 0;
}

void ui__start_music_toggle(void)
{
    ico_config_set_bool(START_MUSIC_KEY, !ui__start_music_on());
}

int ui__start_volume(void)
{
    return start_music_volume_clamp(
        ico_config_get_int(START_MUSIC_VOLUME_KEY, START_MUSIC_VOLUME_DEFAULT));
}

int ui__start_volume_step(int dir)
{
    const int now = ui__start_volume();
    const int next = start_music_volume_clamp((long long)now + (dir < 0 ? -1 : 1));

    if (next == now) {
        return 0;
    }
    ico_config_set_int(START_MUSIC_VOLUME_KEY, next);
    return 1;
}
