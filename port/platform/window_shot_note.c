/*
 * port/platform/window_shot_note.c
 *
 * scene.txt's text for a capture (window_shot_note.h).
 */
#include "window_shot_note.h"

#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>

#include "../game/options.h" /* Zoom type */
#include "host_loop.h"
#include "trace_host.h"
#include "ico_gamestate.h"
#include "rd.h"
#include "rhi.h"
#include "window_present.h"

extern int debug_zoom_per; /* ico2/common/include/debug.h: the camera's zoom, 100 none */

#define NOTE_BYTES (24u * 1024u)

char *window_shot_note_take(size_t *len)
{
    const Uint64 now = SDL_GetTicksNS();
    const double sec = g_windowPres.statAt != 0 && now > g_windowPres.statAt
                           ? (double)(now - g_windowPres.statAt) / 1e9
                           : 0.0;
    const char *name = ico_gs_stage_name_of(ico_host_stage_no());
    RdPresentInfo pi;
    ShotNote s;
    char *text = malloc(NOTE_BYTES);

    *len = 0;
    if (text == NULL) {
        return NULL;
    }
    memset(&pi, 0, sizeof pi);
    memset(&s, 0, sizeof s);
    s.present = rd_last_present_info(&pi);
    s.frame = pi.frame;
    s.snap = pi.snap;
    s.keep = pi.keep;
    s.firstOfTick = pi.firstOfTick;
    s.alpha = (double)pi.alpha;
    s.stage = ico_host_stage_no();
    s.stageName = name != NULL ? name : "";
    s.vsync = ico_host_vsync_count();
    s.tick = ico_host_main_ticks();
    s.zoom = debug_zoom_per;
    s.zoomType = ico_opt_zoom_type_name(ico_opt_zoom_type());
    s.paused = ico_gs_paused() != 0;
    s.presents = sec > 0.0 ? g_windowPres.statPresents / sec : 0.0;
    s.game = sec > 0.0 ? g_windowPres.statFrames / sec : 0.0;
    s.gameFull = ico_host_vsync_hz();
    s.prepass = rd_vu_prepass_on();
    s.api = rhi_backend_kind_name(rhi_backend());
    const size_t at = shot_note_text(&s, text, NOTE_BYTES);
    *len = at + rd_shot_draws_text(text + at, NOTE_BYTES - at);
    return text;
}
