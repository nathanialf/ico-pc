/*
 * port/platform/window_view_block.c
 *
 * The view line of a slow block of play, live (window_view_block.h).
 */
#include "window_view_block.h"

#include <stdio.h>
#include <string.h>

#include "rd_ledger_block.h"
#include "rd_view_dir.h"
#include "rhi.h"
#include "view_block.h"

extern int debug_zoom_per; /* ico2/common/include/debug.h: the camera's zoom, 100 none */

static ViewCam s_cam;
static ViewStage s_fits;
static uint32_t s_lines;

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
            view_stage_add(&s_fits, stage, &l);
        }
        if (below && view_block_text(&v, s_lines, line, sizeof line) > 0) {
            fprintf(stderr, "window: %s\n", line);
            s_lines++;
        }
    }
    memset(&s_cam, 0, sizeof s_cam);
}
