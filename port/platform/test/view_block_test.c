/*
 * port/platform/test/view_block_test.c
 *
 * What was in view in a slow block of play (view_block.h), word for word.
 */
#include "view_block.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int s_fails;

static void ok(bool cond, const char *what)
{
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", what);
        s_fails++;
    }
}

static void same(const ViewBlock *v, uint32_t lines, const char *want, const char *what)
{
    static char got[2048];
    const size_t n = view_block_text(v, lines, got, sizeof got);

    if (strcmp(got, want) != 0 || n != strlen(want)) {
        fprintf(stderr, "FAIL: %s\n  got  %s\n  want %s\n", what, got, want);
        s_fails++;
    }
}

int main(void)
{
    ViewCam cam;
    RdLedgerBlock m;
    ViewStage st;
    ViewList0 l = {true, 24.5, 33.0, 96.0, 40000.0, 5.25, 0.0, 0.75, false};
    ViewBlock v = {"play, stage 22", &cam, 100, &m, &l, &st};
    const float e0[3] = {100.0f, -20.0f, 0.0f}, e1[3] = {130.0f, -20.0f, 40.0f};
    const float d0[3] = {0.0f, 0.0f, 1.0f}, d1[3] = {1.0f, 0.0f, 0.0f};

    memset(&cam, 0, sizeof cam);
    memset(&m, 0, sizeof m);
    memset(&st, 0, sizeof st);
    st.stage = -1;
    view_cam_add(&cam, e0, d0);
    m.valid = true;
    m.models = 38;
    m.tris = 40000.0;
    m.n = 2;
    snprintf(m.top[0].name, sizeof m.top[0].name, "fall_a");
    m.top[0].tris = 20000.0;
    m.top[0].draws = 12.0;
    snprintf(m.top[1].name, sizeof m.top[1].name, "wall");
    m.top[1].tris = 10000.0;
    m.top[1].draws = 4.0;
    m.top[1].outDraws = 1.5;
    view_stage_add(&st, 22, &l);
    same(&v, 0,
         "perf view: play, stage 22, camera at (100, -20, 0) looking along (0.00, 0.00, 1.00), "
         "zoom 100 %; counted: 38 models drew 40.0k triangles a picture, the most fall_a 20.0k "
         "(50 %) in 12.0 draws, wall 10.0k (25 %) in 4.0 draws and 1.5 left out unseen (no GPU "
         "time is measured a model); list 0 (the main scene): measured 24.5 of the picture's 33.0 "
         "ms GPU, counted 96 draws, 40.0k triangles, 5.25 Mpx of draws' boxes on a target of 0.75 "
         "Mpx; vertices against pixels: not measured, no fit under 6 blocks of this stage",
         "a stage's first slow block, standing still");

    /* six blocks whose ms are 2 + 0.5 a thousand triangles exactly, their
       boxes always the same */
    memset(&st, 0, sizeof st);
    for (int i = 0; i < 6; i++) {
        ViewList0 b = l;

        b.tris = 10000.0 * (i + 1);
        b.ms = 2.0 + 0.5 * 10.0 * (i + 1);
        view_stage_add(&st, 22, &b);
    }
    view_cam_add(&cam, e1, d1);
    l.spanWaits = true;
    l.noBox = 3.0;
    same(&v, VIEW_BLOCK_LINES - 1u,
         "perf view: play, stage 22, camera at (130, -20, 40) looking along (1.00, 0.00, 0.00), "
         "zoom 100 % at the block's end, from (100, -20, 0) along (0.00, 0.00, 1.00), 50 units and "
         "90 degrees on the way; counted: 38 models drew 40.0k triangles a picture, the most "
         "fall_a 20.0k (50 %) in 12.0 draws, wall 10.0k (25 %) in 4.0 draws and 1.5 left out "
         "unseen (no GPU time is measured a model); list 0 (the main scene): measured 24.5 of the "
         "picture's 33.0 ms GPU (spans, the GPU's waits for commands inside), counted 96 draws, "
         "40.0k triangles, 5.25 Mpx of draws' boxes (3 draws without one) on a target of 0.75 "
         "Mpx; vertices against pixels: not measured, a fit over this stage's 6 blocks: triangles "
         "R^2 1.00 (2.00 ms + 0.500 ms a thousand), boxes no spread; the last of this run's 720 "
         "view lines",
         "moving, with the fits, the run's last line");
    {
        char buf[64];

        ok(view_block_text(&v, VIEW_BLOCK_LINES, buf, sizeof buf) == 0 && buf[0] == '\0',
           "past the cap nothing");
        ok(view_block_text(&v, 0, buf, sizeof buf) == sizeof buf - 1 && buf[63] == '\0',
           "a short buffer is ended and not passed");
    }
    {
        double base, slope, r2;
        ViewList0 b = l;

        ok(view_fit_of(&st.tris, &base, &slope, &r2) && fabs(base - 2.0) < 1e-6 &&
               fabs(slope - 0.5) < 1e-6 && fabs(r2 - 1.0) < 1e-6,
           "an exact line is read back");
        b.timed = false;
        view_stage_add(&st, 22, &b);
        ok(st.tris.n == 6, "a block without GPU times is no point");
        view_stage_add(&st, 23, &l);
        ok(st.stage == 23 && st.tris.n == 1, "another stage's fits are its own");
    }
    memset(&cam, 0, sizeof cam);
    m.valid = false;
    l.timed = false;
    l.targetMpx = 0.0;
    same(&v, 0,
         "perf view: play, stage 22, the camera not known; models: none counted (the stage's "
         "first block); list 0 (the main scene): no GPU time on this device, counted 96 draws, "
         "40.0k triangles, 5.25 Mpx of draws' boxes (3 draws without one)",
         "nothing known but the counts");
    fprintf(stderr, "view_block_test: %s\n", s_fails == 0 ? "passed" : "FAILED");
    return s_fails == 0 ? 0 : 1;
}
