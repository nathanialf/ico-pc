/*
 * port/platform/window_shot_note.c
 *
 * scene.txt into a capture's zip (window_shot_note.h).
 */
#include "window_shot_note.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../game/options.h" /* Zoom type */
#include "dump_zip.h"
#include "host_config.h"
#include "host_fs.h"
#include "host_loop.h"
#include "trace_host.h"
#include "ico_gamestate.h"
#include "rd.h"
#include "rhi.h"
#include "window_present.h"

extern int debug_zoom_per; /* ico2/common/include/debug.h: the camera's zoom, 100 none */

#define NOTE_BYTES (24u * 1024u)

void window_shot_note(const char *dump, const char *zip)
{
    const size_t n = strlen(dump), stem = n > 7 ? n - 7 : 0;
    const Uint64 now = SDL_GetTicksNS();
    const double sec = g_windowPres.statAt != 0 && now > g_windowPres.statAt
                           ? (double)(now - g_windowPres.statAt) / 1e9
                           : 0.0;
    char path[ICO_PATH_MAX + 16], why[160] = "";
    const char *name = ico_gs_stage_name();
    RdPresentInfo pi;
    ShotNote s;
    char *text = malloc(NOTE_BYTES);
    FILE *f;
    int ok = 0;

    if (text == NULL) {
        return;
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
    const size_t len = at + rd_shot_draws_text(text + at, NOTE_BYTES - at);

    snprintf(path, sizeof path, "%.*s-scene.txt", (int)stem, dump);
    f = ico_fopen(path, "wb");
    if (f != NULL) {
        ok = fwrite(text, 1, len, f) == len;
        ok = fclose(f) == 0 && ok;
        ok = ok && ico_zip_add_file(zip, path, "scene.txt", why, sizeof why, NULL) == 0;
        ico_remove(path);
    }
    if (!ok) {
        fprintf(stderr, "window: F12: scene.txt is not in the zip: %s\n",
                why[0] != '\0' ? why : "not written");
    }
    free(text);
}
