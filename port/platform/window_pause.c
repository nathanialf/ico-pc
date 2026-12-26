/*
 * port/platform/window_pause.c
 *
 * The game's pause and play for the renderer (window_pause.h).
 */
#include "window_pause.h"

#include "photo_mode.h"
#include "rd.h"
#include "rd_present_parts.h" /* rd_set_play_source */
#include "region.h"

extern int systemStatus[12];  /* ico2/common/src/main.c, .data */
extern int current_layout_id; /* common/src/layout_texture.c: the menu screen */
extern int mpegPlay;          /* a movie playing */

int window_paused(void)
{
    return systemStatus[5] != 0 && !ico_photo_active();
}

int window_in_play(void)
{
    return current_layout_id == ico_region_cur()->layout_play && mpegPlay == 0;
}

void window_pause_hook(void)
{
    rd_set_paused_source(window_paused);
    rd_set_play_source(window_in_play);
}
