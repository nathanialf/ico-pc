/*
 * port/platform/window_diag.c
 *
 * The counting modules' lines (window_diag.h).
 */
#include "window_diag.h"

#include <stdbool.h>
#include <stdio.h>

#include "../audio/voice_note.h"
#include "../game/voice_bank.h"
#include "../ui/place_line.h"
#include "host_loop.h"
#include "ico_thread.h"
#include "input_sdl.h"
#include "window_long_call.h"

void window_diag_block(void)
{
    static const IcoVoiceNoteHost voices = {ico_thread_now_ms, ico_host_vsync_count,
                                            ico_host_vsync_hz, ico_sound_name};
    static bool s_voices;

    if (!s_voices) {
        s_voices = true; /* from the first block on: the title's */
        ico_voice_note_install(&voices);
    }
    window_long_call_block();
    ico_input_sdl_block_line();
    ico_voice_note_block();
}

void window_diag_place(int stage, const char *name)
{
    static UiPlaceLine s_place = UI_PLACE_LINE_INIT;
    char text[320];

    (void)ui_place_line(&s_place, ui_get_language(), stage, name, ico_thread_now_ms() / 1e3, text,
                        sizeof text);
    fprintf(stderr, "window: %s\n", text);
}
