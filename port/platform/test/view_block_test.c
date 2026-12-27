/*
 * port/platform/test/view_block_test.c
 *
 * What was in view in a slow block of play (view_block.h), word for word.
 */
#include "rd_perf_rank.h"
#include "slow_judge.h"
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

static double unit(uint32_t *r) /* -1 to 1 */
{
    *r = *r * 1664525u + 1013904223u;
    return (double)(*r >> 8) / 8388608.0 - 1.0;
}

/* 2000 runs of n blocks whose GPU time (24 +-1 ms) has nothing to do with
   their triangles (40k, +-spread): how many of them the fit takes for a
   finding */
static int found(uint32_t n, double spread)
{
    uint32_t r = 12345;
    int good = 0;

    for (int run = 0; run < 2000; run++) {
        ViewStage s;
        ViewList0 b;
        double base, slope, r2, chance;

        memset(&s, 0, sizeof s);
        memset(&b, 0, sizeof b);
        b.timed = true;
        view_stage_add(&s, 1, 1, &b);
        for (uint32_t i = 0; i < n; i++) {
            b.tris = 40000.0 * (1.0 + spread * unit(&r));
            b.ms = 24.0 + unit(&r);
            view_stage_add(&s, 1, 1, &b);
        }
        good += view_fit_of(&s.tris, &base, &slope, &r2, &chance) == VIEW_FIT_GOOD ? 1 : 0;
    }
    return good;
}

static void noise(void)
{
    ok(found(6, 0.002) == 0 && found(6, 0.02) == 0 && found(60, 0.05) == 0,
       "a player standing still gives no fit, ever");
    /* one in forty by the rule: the half of one in twenty that rises */
    ok(found(6, 0.5) < 80 && found(30, 0.5) < 80, "nor do unrelated triangles that vary");
    {
        ViewStage s;
        ViewList0 b;
        RdLedgerBlock none;
        ViewBlock v = {"play", NULL, 100, &none, &b, &s};
        static const double t[6] = {30000, 50000, 32000, 52000, 34000, 54000};
        static const double ms[6] = {24, 23, 25, 24, 23, 25};
        char out[1024];

        memset(&none, 0, sizeof none);
        memset(&s, 0, sizeof s);
        memset(&b, 0, sizeof b);
        b.timed = true;
        view_stage_add(&s, 1, 1, &b);
        for (int i = 0; i < 6; i++) {
            b.tris = t[i];
            b.ms = ms[i];
            view_stage_add(&s, 1, 1, &b);
        }
        (void)view_block_text(&v, 0, out, sizeof out);
        ok(strstr(out, "triangles no relation shown (R^2 0.00; chance alone reaches 0.66), boxes "
                       "varied too little to tell (0.00 to 0.00 Mpx)") != NULL,
           "and the line says so");
        if (s_fails != 0) {
            fprintf(stderr, "  %s\n", out);
        }
    }
}

/* a 10 s block of play judged as window_perf_rank.c judges it: whether its
   view line prints (and the ranked line, by the same word) */
static bool prints(bool original, double displayHz, double capHz, double game, double shown)
{
    static RdPerfRankBlock b;
    static RdPerfRankVerdict r;
    RdPerfRankInfo in;
    const uint64_t refresh = displayHz > 0.0 ? (uint64_t)(1e9 / displayHz) : 0u;
    const uint64_t picture = capHz > 0.0 ? (uint64_t)(1e9 / capHz) : 0u;

    memset(&b, 0, sizeof b);
    memset(&in, 0, sizeof in);
    in.scene = "play";
    in.presentedFps = shown;
    in.gameFps = in.gameRateFps = game;
    in.targetFps = slow_judge_block_hz(original, game, slow_judge_target_hz(refresh, picture));
    rd_perf_rank_verdict(&b, &in, &r);
    return r.below;
}

/* the block's line has its rate from there (window_perf_rank.c, which needs a
   window: read as text) */
static void used(void)
{
    static char t[1 << 17];
    FILE *f = fopen(ICO_PERF_RANK_SRC, "rb");
    const size_t n = f != NULL ? fread(t, 1, sizeof t - 1, f) : 0;

    if (f != NULL) {
        fclose(f);
    }
    t[n] = '\0';
    const char *p = strstr(t, "info.targetFps = ");
    ok(p != NULL &&
           strncmp(p,
                   "info.targetFps = slow_judge_block_hz(in->original, gameRate, "
                   "window_slow_target_hz());",
                   strlen("info.targetFps = slow_judge_block_hz(in->original, gameRate, "
                          "window_slow_target_hz());")) == 0 &&
           strstr(p + 1, "info.targetFps = ") == NULL,
       "the ranked line's rate is the rate in force");
}

static void judged(void)
{
    ok(!prints(false, 90.0, 60.0, 30.0, 60.0), "Frame rate 60 on 90 Hz at 60.0: nothing");
    ok(!prints(false, 90.0, 60.0, 30.0, 57.5), "and at 57.5, within 5 %");
    ok(prints(false, 90.0, 60.0, 30.0, 56.5), "at 56.5 it prints");
    ok(prints(false, 90.0, 60.0, 30.0, 45.0), "at 45 it prints");
    ok(prints(false, 90.0, 0.0, 30.0, 60.0), "Uncapped on 90 Hz at 60: prints");
    ok(!prints(false, 90.0, 0.0, 30.0, 90.0), "Uncapped on 90 Hz at 90: nothing");
    ok(!prints(false, 60.0, 144.0, 30.0, 60.0), "a cap above the display's rate: the display's");
    ok(!prints(true, 90.0, 30.0, 30.0, 30.0), "Original at 30: nothing");
    ok(!prints(true, 90.0, 25.0, 25.0, 25.0), "Original at 25 (50 Hz): nothing");
    ok(prints(true, 90.0, 15.0, 30.0, 15.0), "Original at 15, two ticks a picture: prints");
    ok(prints(true, 0.0, 0.0, 30.0, 25.0), "no display rate known: the game's own");
    ok(!prints(false, 0.0, 0.0, 30.0, 30.0), "and with pictures between frames");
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
    view_stage_add(&st, 22, 1, &l); /* the block that opens the stage */
    same(&v, 0,
         "perf view: play, stage 22, camera at (100, -20, 0) looking along (0.00, 0.00, 1.00), "
         "zoom 100 %; counted: 38 models drew 40.0k triangles a picture, the most fall_a 20.0k "
         "(50 %) in 12.0 draws, wall 10.0k (25 %) in 4.0 draws and 1.5 left out unseen (no GPU "
         "time is measured a model); list 0 (the main scene): measured 24.5 of the picture's 33.0 "
         "ms GPU, counted 96 draws, 40.0k triangles, 5.25 Mpx of draws' boxes on a target of 0.75 "
         "Mpx (the game's own 1x pixels, whatever the resolution); vertices against pixels: not "
         "measured, no fit under 6 blocks of this stage and these settings",
         "a stage's first slow block, standing still");

    /* six blocks whose ms are 2 + 0.5 a thousand triangles exactly, their
       boxes always the same */
    for (int i = 0; i < 6; i++) {
        ViewList0 b = l;

        b.tris = 10000.0 * (i + 1);
        b.ms = 2.0 + 0.5 * 10.0 * (i + 1);
        view_stage_add(&st, 22, 1, &b);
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
         "Mpx (the game's own 1x pixels, whatever the resolution); vertices against pixels: not "
         "measured, a fit over 6 blocks of this stage and these settings: triangles R^2 1.00 "
         "(2.00 ms + 0.500 ms a thousand), boxes varied too little to tell (5.25 to 5.25 Mpx); "
         "the last of this run's 720 view lines",
         "moving, with the fits, the run's last line");
    {
        char buf[64];

        ok(view_block_text(&v, VIEW_BLOCK_LINES, buf, sizeof buf) == 0 && buf[0] == '\0',
           "past the cap nothing");
        ok(view_block_text(&v, 0, buf, sizeof buf) == sizeof buf - 1 && buf[63] == '\0',
           "a short buffer is ended and not passed");
    }
    {
        double base, slope, r2, chance;
        ViewList0 b = l;

        ok(view_fit_of(&st.tris, &base, &slope, &r2, &chance) == VIEW_FIT_GOOD &&
               fabs(base - 2.0) < 1e-6 && fabs(slope - 0.5) < 1e-6 && fabs(r2 - 1.0) < 1e-6 &&
               fabs(chance - 0.658) < 0.003,
           "an exact line is read back");
        b.timed = false;
        view_stage_add(&st, 22, 1, &b);
        ok(st.tris.n == 6, "a block without GPU times is no point");
        view_stage_add(&st, 22, 2, &l);
        ok(st.tris.n == 0, "other settings empty the fits, the block that changed them left out");
        view_stage_add(&st, 22, 2, &l);
        ok(st.tris.n == 1, "the next one counts");
        view_stage_add(&st, 23, 2, &l);
        ok(st.stage == 23 && st.tris.n == 0, "another stage's fits are its own");
    }
    noise();
    judged();
    used();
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
