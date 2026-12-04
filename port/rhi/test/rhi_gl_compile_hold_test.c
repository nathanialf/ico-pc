/* rhi_gl_compile_hold_test.c: OpenGL's compile thread under a held compile
 * (port/rhi/gl/gl_compile.c, issue 233), on a real window: the game's path
 * (a window, the wait hooks set, so the compiles go to the compile thread
 * on its own hidden window) without the game.
 *
 *   rhi_gl_compile_hold_test busy|blocked <log file>
 *
 * The OpenGL device starts on a 64x48 window with the wait hooks set (the
 * limit 3 s: the compile limit without progress) and
 * ICO_GL_COMPILE_TEST_HOLD holding the compile of rhi_gl_hold_vs:
 *  - busy: 7 s on the CPU (a slow compiler): past the limit in time, never
 *    without progress, so the shader is made: a "compiling for" line whose
 *    last progress is the compile thread's CPU, the hold's "compiled in"
 *    line, no "no progress" line, the stalled hook not called;
 *  - blocked: 8 s asleep (a driver that does not answer): given up on after
 *    3 s without progress: no shader, the stalled hook called with its name,
 *    the "no progress for" line; the device shut down while the compile is
 *    still inside; then, with the window's pump (rhi_release_leftovers), the
 *    abandoned compile's return with its link status and its thread's end
 *    (its context, its own window and the extra library load released);
 *    then OpenGL starts again on the same window with no hold and makes the
 *    shader.
 * The backend's lines go to the log file (stderr redirected), which the
 * test reads back. Run under xvfb-run with SDL's x11 driver (GLX: the
 * compile thread's hidden window is a real one), else SDL's offscreen
 * driver (EGL). Exits 0 passed, 1 failed, 77 skipped (no OpenGL window). */
#include "rhi.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LIMIT_NS 3000000000ull
#define HOLD_NAME "rhi_gl_hold_vs"

static const char kVs[] = "#version 430\n"
                          "layout(location = 0) in vec4 pos;\n"
                          "void main() { gl_Position = pos; }\n";

static int s_pumps;
static char s_stalled[96];

static void pump(void *ctx, const char *what, uint64_t heldNs)
{
    (void)ctx;
    (void)what;
    (void)heldNs;
    SDL_PumpEvents();
    s_pumps++;
}

static void stalled(void *ctx, const char *what, uint64_t heldNs)
{
    (void)ctx;
    (void)heldNs;
    snprintf(s_stalled, sizeof(s_stalled), "%s", what ? what : "?");
}

static void made(void *ctx)
{
    (void)ctx;
}

static void setHold(const char *v)
{
#if defined(_WIN32)
    _putenv_s("ICO_GL_COMPILE_TEST_HOLD", v ? v : "");
#else
    if (v) {
        setenv("ICO_GL_COMPILE_TEST_HOLD", v, 1);
    } else {
        unsetenv("ICO_GL_COMPILE_TEST_HOLD");
    }
#endif
}

/* the log so far */
static char *readLog(const char *path)
{
    fflush(stderr);
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *t = malloc((size_t)(n > 0 ? n : 0) + 1);
    if (t) {
        const size_t got = fread(t, 1, (size_t)(n > 0 ? n : 0), f);
        t[got] = '\0';
    }
    fclose(f);
    return t;
}

static int s_fail;

static void want(const char *log, const char *line, bool present)
{
    const bool has = log && strstr(log, line) != NULL;
    if (has != present) {
        printf("FAIL: %s \"%s\" line\n", present ? "no" : "a", line);
        s_fail++;
    }
}

static RhiShader makeVs(void)
{
    RhiShaderDesc d;
    memset(&d, 0, sizeof(d));
    d.stage = RHI_STAGE_VERTEX;
    d.bytecode = kVs;
    d.bytecodeSize = sizeof(kVs) - 1;
    d.debugName = HOLD_NAME;
    return rhi_create_shader(&d);
}

static bool start(SDL_Window *win)
{
    RhiDeviceDesc dd = {win, true, false, "rhi_gl_compile_hold_test", NULL};
    return rhi_create_backend("opengl") && rhi_init(&dd);
}

int main(int argc, char **argv)
{
    if (argc != 3 || (strcmp(argv[1], "busy") != 0 && strcmp(argv[1], "blocked") != 0)) {
        fprintf(stderr, "usage: rhi_gl_compile_hold_test busy|blocked <log file>\n");
        return 2;
    }
    const bool busy = strcmp(argv[1], "busy") == 0;
    const char *logPath = argv[2];
    if (!freopen(logPath, "w", stderr)) {
        printf("FAIL: cannot write %s\n", logPath);
        return 1;
    }
    setvbuf(stderr, NULL, _IONBF, 0);

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        printf("rhi_gl_compile_hold_test: skipped (SDL_Init: %s)\n", SDL_GetError());
        return 77;
    }
    SDL_Window *win = SDL_CreateWindow("rhi_gl_compile_hold_test", 64, 48, SDL_WINDOW_OPENGL);
    if (!win) {
        printf("rhi_gl_compile_hold_test: skipped (no OpenGL window: %s)\n", SDL_GetError());
        SDL_Quit();
        return 77;
    }
    printf("rhi_gl_compile_hold_test %s: video driver %s\n", argv[1], SDL_GetCurrentVideoDriver());
    const RhiWaitHooks hooks = {pump, stalled, made, NULL, LIMIT_NS};
    rhi_set_wait_hooks(&hooks);
    setHold(busy ? HOLD_NAME ":busy:7000" : HOLD_NAME ":blocked:8000");
    if (!start(win)) {
        printf("rhi_gl_compile_hold_test: skipped (no OpenGL device; the log: %s)\n", logPath);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 77;
    }
    const uint64_t t0 = SDL_GetTicksNS();
    RhiShader vs = makeVs();
    const double took = (double)(SDL_GetTicksNS() - t0) / 1e9;
    printf("the held compile: %s in %.1f s, %d pumps\n", vs.id ? "made" : "not made", took,
           s_pumps);
    char *log = readLog(logPath);
    want(log, "rhi_gl: shaders: compiled on a thread of their own", true);
    want(log, "rhi_gl: ICO_GL_COMPILE_TEST_HOLD: the compile of " HOLD_NAME " held", true);
    want(log, "rhi_gl: shader " HOLD_NAME ": compiling for ", true);
    if (s_pumps == 0) {
        printf("FAIL: the window was not pumped during the compile\n");
        s_fail++;
    }
    if (busy) {
        if (!vs.id || took < 7.0) {
            printf("FAIL: busy: the shader %s after %.1f s (made after 7 s wanted)\n",
                   vs.id ? "made" : "not made", took);
            s_fail++;
        }
        want(log, "the last progress: the compile thread used the CPU", true);
        want(log, "rhi_gl: shader " HOLD_NAME ": compiled in ", true);
        want(log, "rhi_gl: shader " HOLD_NAME ": no progress for", false);
        if (s_stalled[0]) {
            printf("FAIL: busy: the stalled hook called (%s)\n", s_stalled);
            s_fail++;
        }
        if (vs.id) {
            rhi_destroy_shader(vs);
        }
        rhi_shutdown();
    } else {
        if (vs.id || took > 6.0) {
            printf("FAIL: blocked: the shader %s after %.1f s (none after about 3 s wanted)\n",
                   vs.id ? "made" : "not made", took);
            s_fail++;
        }
        if (strstr(s_stalled, HOLD_NAME) == NULL) {
            printf("FAIL: blocked: the stalled hook named \"%s\"\n", s_stalled);
            s_fail++;
        }
        want(log, "rhi_gl: shader " HOLD_NAME ": no progress for ", true);
        rhi_shutdown();
        /* the window's pump until the compile returns and its thread is
           reaped (the hold ends 8 s after it began) */
        bool ended = false;
        for (int i = 0; i < 400 && !ended; i++) {
            SDL_PumpEvents();
            rhi_release_leftovers();
            free(log);
            log = readLog(logPath);
            ended = log && strstr(log, "has ended (") != NULL;
            if (!ended) {
                SDL_Delay(50);
            }
        }
        want(log, "rhi_gl: the abandoned compile of " HOLD_NAME " returned after ", true);
        want(log, "rhi_gl: the compile thread left in the compile of " HOLD_NAME " has ended",
             true);
        want(log, "the extra load of the OpenGL library released", true);
        /* OpenGL again on the same window, no hold */
        setHold(NULL);
        if (!start(win)) {
            printf("FAIL: OpenGL did not start again after the reap\n");
            s_fail++;
        } else {
            RhiShader again = makeVs();
            if (!again.id) {
                printf("FAIL: the shader not made on the second start\n");
                s_fail++;
            } else {
                rhi_destroy_shader(again);
            }
            rhi_shutdown();
        }
    }
    free(log);
    rhi_set_wait_hooks(NULL);
    SDL_DestroyWindow(win);
    SDL_Quit();
    if (s_fail) {
        printf("rhi_gl_compile_hold_test %s: %d failure(s) (the log: %s)\n", argv[1], s_fail,
               logPath);
        return 1;
    }
    printf("rhi_gl_compile_hold_test %s: ok\n", argv[1]);
    return 0;
}
