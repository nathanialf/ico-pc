/* rd_shot_thread_test.c: the state picture (rd.h rd_capture_shot) read by
 * OpenGL's compile thread while the renderer draws (rd_shot_late.h), on a
 * window with the wait hooks set, as the game has it.
 *
 *   rd_shot_thread_test opengl|opengles <log file>
 *
 * ICO_GL_COMPILE_TEST_HOLD holds each such read until the test removes a
 * file, so no clock decides (a frame that waits for the read would have it
 * told before that):
 *  - the presents go on while it is held, and the bytes are those of a read
 *    with a wait (ICO_RD_SHOT_LATE=0);
 *  - cancelled while held: never told; replaced while held: the first told
 *    "none", the second gets the picture; the renderer ended while held:
 *    told "none".
 * The lines (rd_present_parts.h): the text on made-up figures; a read with a
 * wait that ICO_RD_FAKE_READ_MS makes 60 ms long names itself and the
 * present it was in; without a compile thread (ICO_GL_COMPILE_THREAD=0) the
 * copy into a buffer, as long, does.  Under xvfb-run (GLX) for OpenGL, on
 * SDL's offscreen driver (EGL) for OpenGL ES.  0 passed, 1 failed, 77 no
 * such window. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_present_parts.h"

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

enum { OUT_W = 320, OUT_H = 240, DW = 512, DH = 256 };

typedef struct Seen {
    int calls;
    uint8_t *px;
    uint32_t w, h;
} Seen;

static char s_holdFile[1024]; /* the reads are held while it is there */
static bool s_endInAnswer;    /* the hold ends in the next answer */

static Seen s_ref, s_a, s_b;

static void setVar(const char *name, const char *v)
{
#ifdef _WIN32
    _putenv_s(name, v ? v : "");
#else
    if (v) {
        setenv(name, v, 1);
    } else {
        unsetenv(name);
    }
#endif
}

static void shotFn(uint8_t *rgba, uint32_t w, uint32_t h, void *user)
{
    Seen *s = user;
    s->calls++;
    free(s->px);
    s->px = rgba;
    s->w = w;
    s->h = h;
    if (s_endInAnswer) {
        s_endInAnswer = false;
        (void)remove(s_holdFile);
    }
}

static void hold(void)
{
    FILE *f = fopen(s_holdFile, "wb");
    CHECK(f && fclose(f) == 0, "%s written", s_holdFile);
}

static void forget(Seen *s)
{
    free(s->px);
    memset(s, 0, sizeof(*s));
}

static bool same(const Seen *s)
{
    return s->px && s_ref.px && s->w == s_ref.w && s->h == s_ref.h &&
           memcmp(s->px, s_ref.px, (size_t)s->w * s->h * 4) == 0;
}

static RdScreenVtx vtx(int32_t x, int32_t y, const uint8_t c[4])
{
    RdScreenVtx v;
    memset(&v, 0, sizeof(v));
    v.x = (2048 - DW / 2 + x) * 16;
    v.y = (2048 - DH / 2 + y) * 16;
    v.q = 1.0f;
    memcpy(v.rgba, c, 4);
    return v;
}

/* one frame, presented: shapes with no symmetry; the picture asked for in it
   into s */
static void frame(Seen *s)
{
    static const uint8_t grey[4] = {0x50, 0x48, 0x40, 0x80};
    static const uint8_t c[3][4] = {{220, 30, 10, 0x80}, {10, 40, 230, 0x80}, {20, 200, 60, 0x80}};
    static const int box[3][4] = {{20, 30, 120, 90}, {300, 100, 380, 180}, {150, 200, 420, 240}};
    SDL_PumpEvents();
    rd_begin_frame();
    if (s) {
        CHECK(rd_capture_shot(shotFn, s), "the picture asked for in the open frame");
    }
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_DISPLAY), (RdTarget){0}, DW, DH, 0);
    rd_clear_target(rd_target(RD_TARGET_DISPLAY), grey, 0, 0);
    rd_test_gs(RD_TEST_Z_ALWAYS);
    rd_z_write(0);
    rd_blend(RD_BLEND_LERP_AS, 0x80, 0);
    rd_pabe(0);
    rd_fba(0);
    rd_texture_off();
    for (int i = 0; i < 3; i++) {
        RdScreenVtx v[2] = {vtx(box[i][0], box[i][1], c[i]), vtx(box[i][2], box[i][3], c[i])};
        rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_WORLD, 1, 0);
    }
    rd_end_frame(0);
}

/* n frames */
static void frames(int n)
{
    for (int i = 0; i < n; i++) {
        frame(NULL);
    }
}

/* frames until s is told, a minute at most */
static void framesUntil(Seen *s)
{
    const uint64_t t0 = SDL_GetTicksNS();
    while (s->calls == 0 && SDL_GetTicksNS() - t0 < 60000000000ull) {
        frame(NULL);
        SDL_Delay(5);
    }
}

static bool start(SDL_Window *win, const char *backend)
{
    RdSettings s;
    memset(&s, 0, sizeof(s));
    s.preset = RD_PRESET_ORIGINAL;
    s.outputWidth = OUT_W;
    s.outputHeight = OUT_H;
    s.aspect = 4.0f / 3.0f;
    return rhi_create_backend(backend) && rd_init(512, 512, &s, win);
}

/* how many times the log so far has line */
static int inLog(const char *path, const char *line)
{
    int n = 0;
    fflush(stderr);
    FILE *f = fopen(path, "rb");
    if (!f) {
        return -1;
    }
    char text[2048];
    while (fgets(text, sizeof(text), f)) {
        n += strstr(text, line) != NULL;
    }
    fclose(f);
    return n;
}

/* the figure after the last such words in the log, -1 none */
static double figure(const char *path, const char *words)
{
    double v = -1.0;
    fflush(stderr);
    FILE *f = fopen(path, "rb");
    char text[2048];
    while (f && fgets(text, sizeof(text), f)) {
        const char *at = strstr(text, words);
        v = at ? atof(at + strlen(words)) : v;
    }
    if (f) {
        fclose(f);
    }
    return v;
}

static void testText(void)
{
    char t[400];
    const RdPresentParts a = {0.5, true, 0.2, 0.1, 899.5, 880.0};
    (void)rd_present_parts_text(&a, 1, t, sizeof(t));
    CHECK(strcmp(t, "a present held the thread that draws 900.0 ms (number 1 this run): the copy "
                    "to the window 0.2, the swap 0.1, the calls after it 0.2; the pictures kept or "
                    "written after it 899.5, 880.0 of them reads of the GPU's memory") == 0,
          "\"%s\"", t);
    const RdPresentParts b = {300.6, true, 0.2, 300.3, 0.0, 0.0};
    (void)rd_present_parts_text(&b, 2, t, sizeof(t));
    CHECK(strcmp(t, "a present held the thread that draws 300.6 ms (number 2 this run): the copy "
                    "to the window 0.2, the swap 300.3, the calls after it 0.1; the pictures kept "
                    "or written after it 0.0") == 0,
          "\"%s\"", t);
    unsigned n = 0;
    int lines = 0;
    CHECK(!rd_long_wait_due(50.0, &n) && n == 0, "50 ms is not over it");
    for (int i = 0; i < 200; i++) {
        lines += rd_long_wait_due(51.0, &n);
    }
    CHECK(n == 200 && lines == 10, "the first 8, then every 100th: %d of %u", lines, n);
}

static void drainPresents(void)
{
    for (int i = 0; i < 40; i++) {
        rd__present_parts(60.0, 0.0, 0.0);
    }
}

/* One stage's reads leave the next its lines, one place's leave another's
   its own, and a renderer's leave those of the renderer started after it
   theirs; the number in a line is the run's.  No device needed. */
static void testReadsKept(const char *log)
{
    static const char kRead[] = "a read of the GPU's memory held the thread that draws 91";
    for (int start = 0; start < 2; start++) {
        for (uint32_t stage = RD_WAIT_START; stage < RD_WAIT_STAGES; stage++) {
            rd__wait_stage(stage);
            for (int i = 0; i < 40; i++) {
                rd__long_read(i ? 60.0 : 911.0, RD_READ_SITE_OF("a shared place"), 256, 1);
            }
            const int want = start * RD_WAIT_STAGES + (int)stage + 1;
            CHECK(inLog(log, kRead) == want,
                  "start %d, stage %u: its first read has a line (%d lines)", start, stage,
                  inLog(log, kRead));
        }
        rd__wait_stage_start(); /* the renderer shut down */
    }
    CHECK(inLog(log, "256x1 (number 121 this run)") == 1, "the number goes on over a restart");
    CHECK(inLog(log, "a shared place (") == 2 * 8 * RD_WAIT_STAGES, "a place's first 8 a stage: %d",
          inLog(log, "a shared place ("));
    rd__wait_stage(RD_WAIT_PLAY);
    for (int i = 0; i < 40; i++) {
        rd__long_read(60.0, RD_READ_SITE_OF("another place"), 256, 1);
    }
    rd__wait_stage(RD_WAIT_SHOWN); /* a frame closed in a menu over play */
    rd__long_read(912.0, RD_READ_SITE_OF("the pause menu's read"), 640, 448);
    CHECK(inLog(log, "the pause menu's read (rd_shot_thread_test.c:") == 1,
          "a place's first read after 40 of another's");
    rd__wait_stage_start();
}

/* The same of the presents */
static void testPresentsRestart(const char *log)
{
    static const char kMade[] = "a present held the thread that draws 94";
    for (uint32_t stage = RD_WAIT_START; stage < RD_WAIT_STAGES; stage++) {
        rd__wait_stage(stage);
        drainPresents();
    }
    rd__wait_stage_start();
    for (uint32_t stage = RD_WAIT_START; stage < RD_WAIT_STAGES; stage++) {
        rd__wait_stage(stage);
        rd__present_parts(941.0, 0.0, 0.0);
        CHECK(inLog(log, kMade) == (int)stage + 1,
              "stage %u: the first present after a restart has a line (%d lines)", stage,
              inLog(log, kMade));
    }
    CHECK(inLog(log, "941.0 ms (number 121 this run)") == 1, "the number goes on over a restart");
    rd__wait_stage_start();
}

static int s_play;

static int playNow(void)
{
    return s_play;
}

/* a frame whose present reads its picture with a wait of 60 ms: how many
   lines of such a present it adds */
static int longPresent(const char *log)
{
    static const char kPresent[] = " of them reads of the GPU's memory";
    const int before = inLog(log, kPresent);
    forget(&s_a);
    frame(&s_a);
    CHECK(s_a.calls == 1, "the picture read inside the frame's present");
    return inLog(log, kPresent) - before;
}

/* The stage goes on with a frame of its kind, that frame's own present
   already in it: at Frame rate Original it is made inside rd_end_frame.
   No present counted yet since the last start. */
static void testStageFrames(const char *log)
{
    static const char kMade[] = "a present held the thread that draws 93";
    setVar("ICO_RD_SHOT_LATE", "0");
    setVar("ICO_RD_FAKE_READ_MS", "60");
    rd_set_play_source(playNow);
    drainPresents();
    CHECK(rd_present_blank(), "a start-up screen's picture");
    rd__present_parts(931.0, 0.0, 0.0);
    CHECK(inLog(log, kMade) == 0, "after it the start's count goes on");
    CHECK(longPresent(log) == 1, "the present of the game's first frame after 41 at the start");
    drainPresents();
    s_play = 1;
    CHECK(longPresent(log) == 1, "the present of play's first frame after 40 before play");
    s_play = 0;
    CHECK(longPresent(log) == 1, "a menu's over play");
    forget(&s_a);
    rd_set_play_source(NULL);
    setVar("ICO_RD_FAKE_READ_MS", NULL);
    setVar("ICO_RD_SHOT_LATE", NULL);
}

/* two calls of one read in one function: a place each */
static void testCallsApart(const char *log)
{
    static uint8_t px[4 * 1024 * 1024];
    const RdTarget t = rd_target(RD_TARGET_DISPLAY);
    uint32_t w = 0, h = 0;
    setVar("ICO_RD_FAKE_READ_MS", "60");
    for (int i = 0; i < 9; i++) {
        CHECK(rd__read_target(t, px, sizeof(px), &w, &h), "DISPLAY read");
    }
    const int before = inLog(log, "ms: testCallsApart (rd_shot_thread_test.c:");
    CHECK(rd__read_target(t, px, sizeof(px), &w, &h), "DISPLAY read");
    const int after = inLog(log, "ms: testCallsApart (rd_shot_thread_test.c:");
    CHECK(before == 8 && after == 9, "a call after 9 of another: %d lines, then %d", before, after);
    setVar("ICO_RD_FAKE_READ_MS", NULL);
}

static void testHeld(void)
{
    setVar("ICO_RD_SHOT_LATE", "0");
    frames(4); /* what a first picture makes */
    frame(&s_ref);
    CHECK(s_ref.calls == 1 && s_ref.px && s_ref.w > 100 && s_ref.h > 100,
          "the read with a wait: %d calls, %ux%u", s_ref.calls, s_ref.w, s_ref.h);
    setVar("ICO_RD_SHOT_LATE", NULL);
    CHECK(rhi_read_later_ok(), "a compile thread that reads");

    hold();
    frame(&s_a);
    frames(10); /* past every frame slot's reuse */
    CHECK(s_a.calls == 0, "eleven presents while it is held, not told");
    (void)remove(s_holdFile);
    framesUntil(&s_a);
    CHECK(s_a.calls == 1 && same(&s_a), "the same bytes as the read with a wait (%d calls, %ux%u)",
          s_a.calls, s_a.w, s_a.h);

    /* cancelled while held */
    forget(&s_a);
    hold();
    frame(&s_a);
    rd_capture_shot_cancel();
    frames(5);
    CHECK(s_a.calls == 0, "cancelled: not told");

    /* replaced while held (the cancelled one still on the thread) */
    frame(&s_a);
    CHECK(s_a.calls == 0, "not told yet");
    frame(&s_b);
    CHECK(s_a.calls == 1 && !s_a.px && s_b.calls == 0, "replaced: the first told none (%d, %d)",
          s_a.calls, s_b.calls);
    (void)remove(s_holdFile);
    framesUntil(&s_b);
    CHECK(s_a.calls == 1 && s_b.calls == 1 && same(&s_b), "the second has the picture (%d calls)",
          s_b.calls);

    /* the renderer ended while held: told, and the hold ends, before the
       device waits for its thread */
    forget(&s_a);
    hold();
    frame(&s_a);
    CHECK(s_a.calls == 0, "not told yet");
    s_endInAnswer = true;
    rd_shutdown();
    CHECK(s_a.calls == 1 && !s_a.px && !s_endInAnswer, "ended while held: told none (%d calls)",
          s_a.calls);
    (void)remove(s_holdFile);
}

/* the lines of a read with a wait, and of the copy without a compile thread */
static void testLines(SDL_Window *win, const char *backend, const char *log)
{
    static const char kRead[] = "rd: a read of the GPU's memory held the thread that draws ";
    static const char kPresent[] = " of them reads of the GPU's memory";
    static const char kCopy[] = "ms: the state picture's copy into a buffer (";
    setVar("ICO_GL_COMPILE_THREAD", "0");
    if (!start(win, backend)) {
        CHECK(false, "the renderer again without a compile thread");
        return;
    }
    CHECK(!rhi_read_later_ok(), "no compile thread");
    frame(NULL);
    setVar("ICO_RD_FAKE_READ_MS", "60");
    CHECK(inLog(log, kCopy) == 0, "no copy yet");
    forget(&s_a);
    frame(&s_a);
    framesUntil(&s_a);
    CHECK(s_a.calls == 1 && same(&s_a), "through the buffer: the same bytes (%d calls)", s_a.calls);
    CHECK(inLog(log, kCopy) == 1, "the copy into the buffer names itself");
    const double copy = figure(log, "on the replaying thread the copy into the buffer ");
    CHECK(copy >= 60.0, "the picture's line has the copy's time (%.1f ms)", copy);

    /* on a busy machine the first 8 lines may have gone to other presents:
       every 100th is then the next */
    const int reads = inLog(log, kRead), presents = inLog(log, kPresent);
    setVar("ICO_RD_SHOT_LATE", "0");
    for (int i = 0; i < 101 && (inLog(log, kRead) == reads || inLog(log, kPresent) == presents);
         i++) {
        forget(&s_a);
        frame(&s_a);
        CHECK(s_a.calls == 1 && same(&s_a), "a read of 60 ms");
    }
    CHECK(inLog(log, kRead) > reads && inLog(log, "ms: rd__capture_finish (rd_present.c:") >= 1,
          "it names itself (%d lines)", inLog(log, kRead) - reads);
    CHECK(inLog(log, kPresent) > presents, "its present names it");
    rd_shutdown();
}

int main(int argc, char **argv)
{
    if (argc != 3 || !freopen(argv[2], "w", stderr)) {
        printf("usage: rd_shot_thread_test opengl|opengles <log file>\n");
        return 2;
    }
    setvbuf(stderr, NULL, _IONBF, 0);
    testText();
    testReadsKept(argv[2]);
    testPresentsRestart(argv[2]);
    SDL_Window *win = SDL_Init(SDL_INIT_VIDEO)
                          ? SDL_CreateWindow("rd_shot_thread_test", OUT_W, OUT_H, SDL_WINDOW_OPENGL)
                          : NULL;
    if (!win) {
        printf("rd_shot_thread_test: skipped (no OpenGL window: %s)\n", SDL_GetError());
        return failures ? 1 : 77;
    }
    const RhiWaitHooks hooks = {NULL, NULL, NULL, NULL, 30000000000ull, NULL};
    rhi_set_wait_hooks(&hooks);
    snprintf(s_holdFile, sizeof(s_holdFile), "%s.held", argv[2]);
    (void)remove(s_holdFile);
    setVar("ICO_GL_COMPILE_TEST_HOLD_FILE", s_holdFile);
    setVar("ICO_GL_COMPILE_TEST_HOLD", "the state picture's read:file:20000");
    if (!start(win, argv[1])) {
        printf("rd_shot_thread_test: skipped (no %s device; the log: %s)\n", argv[1], argv[2]);
        return failures ? 1 : 77;
    }
    testStageFrames(argv[2]);
    testCallsApart(argv[2]);
    testHeld();
    testLines(win, argv[1], argv[2]);
    rhi_set_wait_hooks(NULL);
    forget(&s_ref);
    forget(&s_a);
    forget(&s_b);
    SDL_DestroyWindow(win);
    SDL_Quit();
    if (failures) {
        printf("rd_shot_thread_test %s: %d failure(s) (the log: %s)\n", argv[1], failures, argv[2]);
        return 1;
    }
    printf("rd_shot_thread_test %s: ok\n", argv[1]);
    return 0;
}
