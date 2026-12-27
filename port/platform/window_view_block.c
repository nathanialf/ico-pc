/*
 * port/platform/window_view_block.c
 *
 * The view line of a slow block of play, live (window_view_block.h).
 */
#include "window_view_block.h"

#include <stdio.h>
#include <string.h>

#include "../game/video_options.h"
#include "rd.h"
#include "rd_ledger_block.h"
#include "rd_view_dir.h"
#include "rhi.h"
#include "view_block.h"

extern int debug_zoom_per; /* ico2/common/include/debug.h: the camera's zoom, 100 none */

static ViewCam s_cam;
static ViewStage s_fits;
static uint32_t s_lines;

/* what changes list 0's time in the same scene: the scene's scale (the
   window's size too), the preset and the rows of the Graphics page that
   reach the scene pass, the graphics API; a number that differs when any
   does */
static uint64_t view_settings_now(void)
{
    IcoVideoOptions o;
    float sx = 0.0f, sy = 0.0f;
    uint64_t h = 14695981039346656037ull;

    ico_video_get(&o);
    rd_get_scene_scale(&sx, &sy);
    const int v[] = {(int)rhi_backend(),
                     ico_video_preset(&o),
                     (int)(sx * 1000.0f),
                     (int)(sy * 1000.0f),
                     o.resW,
                     o.resH,
                     o.resScale,
                     o.aspect,
                     o.filter,
                     o.fullHeight,
                     o.fullPixel,
                     o.antiAlias,
                     o.upscale,
                     o.upscaleQuality,
                     o.texturePack,
                     o.modelPack};

    for (size_t i = 0; i < sizeof v / sizeof v[0]; i++) {
        h = (h ^ (uint32_t)v[i]) * 1099511628211ull;
    }
    return h;
}

void window_view_block_step(bool play, uint64_t nowNs)
{
    static uint64_t s_at;
    float eye[3], dir[3], zoom;

    if (!play || (s_at != 0 && nowNs - s_at < 1000000000ull)) {
        return;
    }
    s_at = nowNs;
    if (rd_view_dir_last(eye, dir, &zoom)) {
        view_cam_add(&s_cam, eye, dir);
    }
}

void window_view_block_end(bool play, bool below, int stage, const char *scene,
                           const RdPerfMore *more)
{
    static RdLedgerBlock models;
    static char line[2048];

    rd_ledger_block_take(&models);
    if (play && more->n > 0) {
        const double n = (double)more->n, g = more->gpuN > 0 ? (double)more->gpuN : 1.0;
        const ViewList0 l = {more->gpuN > 0,
                             more->listMs[0] / g,
                             more->gpuMs / g,
                             (more->listBoxDraws[0] + more->listBoxNone[0]) / n,
                             more->listTris[0] / n,
                             more->listBoxPx[0] / n / 1e6,
                             more->listBoxNone[0] / n,
                             (double)more->listTargetPx[0] / 1e6,
                             rhi_backend_is_gl(rhi_backend())};
        const ViewBlock v = {scene, &s_cam, debug_zoom_per, &models, &l, &s_fits};

        if (models.valid) {
            /* a block all of one stage: not the one that entered it */
            view_stage_add(&s_fits, stage, view_settings_now(), &l);
        }
        if (below && view_block_text(&v, s_lines, line, sizeof line) > 0) {
            fprintf(stderr, "window: %s\n", line);
            s_lines++;
        }
    }
    memset(&s_cam, 0, sizeof s_cam);
}
