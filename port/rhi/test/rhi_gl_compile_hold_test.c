/* rhi_gl_compile_hold_test.c: OpenGL's compile thread under a held compile
 * (port/rhi/gl/gl_compile.c, issue 233), on a real window: the game's path
 * (a window, the wait hooks set, so the compiles go to the compile thread
 * on its own hidden window) without the game.
 *
 *   rhi_gl_compile_hold_test busy|blocked|later|others|order|read|reades
 *                            <log file>
 *
 * The OpenGL device starts on a 64x48 window with the wait hooks set (the
 * limit 3 s: the compile limit without progress) and
 * ICO_GL_COMPILE_TEST_HOLD holding the compile of rhi_gl_hold_vs:
 *  - busy: 7 s on the CPU (a slow compiler): past the limit in time, never
 *    without progress, so the shader is made: a "compiling for" line whose
 *    last progress is the compile thread's CPU, the hold's "compiled in"
 *    line, no "no progress" line, the stalled hook not called, the moved
 *    hook (the switch's watch) called 4 times or more;
 *  - blocked: 8 s asleep (a driver that does not answer): given up on after
 *    3 s without progress: no shader, the moved hook never called, the
 *    stalled hook called with its name,
 *    the "no progress for" line; the device shut down while the compile is
 *    still inside; then, with the window's pump (rhi_release_leftovers), the
 *    abandoned compile's return with its link status and its thread's end
 *    (its context, its own window and the extra library load released);
 *    then OpenGL starts again on the same window with no hold and makes the
 *    shader.
 *  - later: the after-the-start queue (RhiShaderDesc.later): three modules
 *    queued, rhi_gl_hold_ok (no hold), rhi_gl_hold_b (asleep 7 s, so the
 *    thread is left inside it) and rhi_gl_hold_a behind it.  A pipeline
 *    with ok is made (the take path); one with a is given up on after 3 s
 *    (the abandon path); one with b then fails with the "left inside the
 *    driver" line: the job is the left thread's (before, the take freed it
 *    and the thread wrote into the freed job when the driver returned: a
 *    heap-use-after-free in an address-sanitizer build, the line missing
 *    in any).  While b is still held, rhi_left_in_driver counts 1 thread,
 *    not current on the test's window; after the return and the reap, 0.
 *    Then OpenGL again, and a pipeline with rhi_gl_hold_c (asleep 6 s)
 *    waits while a thread of the test spins on a core (the game's threads
 *    in play): given up on after 3 s, not made (the rule before counted the
 *    spinner as progress and made it after 6 s);
 *  - others: rhi_gl_hold_l (later, 9 s on the CPU) keeps the after-the-start
 *    thread on a core while the start-up shader rhi_gl_hold_vs is held
 *    asleep 8 s on the start-up thread: given up on after 3 s (not made, the
 *    stalled hook), since the other compile thread's work is not this
 *    compile's progress (the rule before made it after 8 s).
 *  - order (OpenGL ES): the start-up shader rhi_gl_hold_vs on the CPU 2 s;
 *    from the wait's pump, rhi_gl_hold_l queued after the start (on the
 *    CPU 0.5 s): its compile begins only after the start-up shader's
 *    (gl_compile.c gl_compile_later_held: Qualcomm's driver runs one
 *    compile at a time, so the start-up set waited behind the later VU
 *    modules on the Pixel 4 XL), with the held line; then a pipeline takes
 *    l.
 *  - read: a texture's read by the compile thread's context (rhi.h
 *    rhi_read_later), held until the test removes a file: the calling thread
 *    goes on and is told "not done", then the bytes are the texture's; a
 *    second one dropped while it is held, and the device shut down.  No
 *    clock decides: what is done before the file goes was done meanwhile.  While the first is
 *    held a shader wanted at once is made by the calling thread, not behind
 *    it.  reades: the same on OpenGL ES, and a module queued after the start
 *    meanwhile is not held behind it either (no "held while" line).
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

/* the order mode's text (OpenGL ES) */
static const char kVsEs[] = "#version 310 es\n"
                            "layout(location = 0) in vec4 pos;\n"
                            "void main() { gl_Position = pos; }\n";

static int s_pumps;
static char s_stalled[96];

static const char *s_backend = "opengl"; /* order: "opengles" */
static bool s_orderPost;                 /* order: the pump queues l once */
static RhiShader s_orderL;
static RhiShader makeNamed(const char *name, bool later);
static char s_holdFile[1024]; /* read: the hold lasts while it is there */
static bool s_holdEnd;        /* read: the next pump ends it */

static void pump(void *ctx, const char *what, uint64_t heldNs)
{
    (void)ctx;
    (void)what;
    (void)heldNs;
    if (SDL_IsMainThread()) {
        SDL_PumpEvents();
        if (s_holdEnd) {
            s_holdEnd = false;
            (void)remove(s_holdFile);
        }
        if (s_orderPost) {
            s_orderPost = false;
            s_orderL = makeNamed("rhi_gl_hold_l", true);
        }
    }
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

/* RhiWaitHooks.moved: the compile made progress (the switch's watch) */
static int s_moved;

static void moved(void *ctx)
{
    (void)ctx;
    s_moved++;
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

static void setHoldFile(const char *path)
{
#if defined(_WIN32)
    _putenv_s("ICO_GL_COMPILE_TEST_HOLD_FILE", path);
#else
    setenv("ICO_GL_COMPILE_TEST_HOLD_FILE", path, 1);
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

static RhiShader makeNamed(const char *name, bool later)
{
    RhiShaderDesc d;
    memset(&d, 0, sizeof(d));
    d.stage = RHI_STAGE_VERTEX;
    const bool es = strcmp(s_backend, "opengles") == 0;
    d.bytecode = es ? kVsEs : kVs;
    d.bytecodeSize = es ? sizeof(kVsEs) - 1 : sizeof(kVs) - 1;
    d.debugName = name;
    d.later = later;
    return rhi_create_shader(&d);
}

static RhiShader makeVs(void)
{
    return makeNamed(HOLD_NAME, false);
}

/* a pipeline that names vs (a module after the start taken) */
static RhiPipeline pipeWith(RhiShader vs, const char *name)
{
    RhiPipelineDesc d;
    memset(&d, 0, sizeof(d));
    d.vertex = vs;
    d.noRaster = true;
    d.cullNone = true;
    d.debugName = name;
    return rhi_create_pipeline(&d);
}

/* a thread on a core while it runs (the game's threads in play) */
static SDL_AtomicInt s_spinStop;

static int SDLCALL spinMain(void *arg)
{
    (void)arg;
    volatile uint32_t x = 1;
    while (!SDL_GetAtomicInt(&s_spinStop)) {
        for (int i = 0; i < 100000; i++) {
            x = x * 1664525u + 1013904223u;
        }
    }
    return 0;
}

/* the window's pump until the log has line (the reap), at most ms */
static char *pumpUntil(const char *logPath, const char *line, int ms)
{
    char *log = NULL;
    for (int i = 0; i < ms / 50; i++) {
        SDL_PumpEvents();
        rhi_release_leftovers();
        free(log);
        log = readLog(logPath);
        if (log && strstr(log, line) != NULL) {
            break;
        }
        SDL_Delay(50);
    }
    return log;
}

static SDL_Window *s_win;

static bool start(SDL_Window *win)
{
    RhiDeviceDesc dd = {win, true, false, "rhi_gl_compile_hold_test", NULL};
    return rhi_create_backend(s_backend) && rhi_init(&dd);
}

#define READ_NAME "the state picture's read"

enum { READ_W = 24, READ_H = 10 };

/* a texture with a colour of its own in every texel */
static RhiTexture readTexture(uint8_t *px)
{
    const uint32_t size = READ_W * READ_H * 4u;
    for (uint32_t i = 0; i < size; i++) {
        px[i] = (uint8_t)(i * 7u + 3u);
    }
    RhiTexture t = rhi_create_texture(&(RhiTextureDesc){READ_W, READ_H, 1, RHI_FMT_RGBA8_UNORM,
                                                        RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST,
                                                        "rhi_gl_read_later", 0});
    RhiBuffer b = rhi_create_buffer(
        &(RhiBufferDesc){size, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rhi_gl_read_later"});
    void *map = b.id ? rhi_map_buffer(b) : NULL;
    if (!t.id || !map) {
        return (RhiTexture){0};
    }
    memcpy(map, px, size);
    rhi_unmap_buffer(b);
    RhiCommandList cl = rhi_begin_commands();
    rhi_cmd_copy_buffer_to_texture(cl, b, 0, READ_W * 4u, t, 0, (RhiRect){0, 0, READ_W, READ_H});
    rhi_end_commands(cl);
    rhi_submit(cl);
    rhi_destroy_buffer(b);
    return t;
}

static void holdFile(void)
{
    FILE *f = fopen(s_holdFile, "wb");
    if (!f || fclose(f) != 0) {
        printf("FAIL: read: %s not written\n", s_holdFile);
        s_fail++;
    }
}

static void modeRead(const char *logPath)
{
    uint8_t texels[READ_W * READ_H * 4], *got = NULL;
    double ms = 0.0;
    const RhiTexture t = readTexture(texels);
    holdFile();
    const bool asked = t.id && rhi_read_later_ok() && rhi_read_later(t, READ_W, READ_H);
    const int first = rhi_read_later_take(&got, &ms);
    RhiShader l = makeNamed("rhi_gl_hold_l", true);
    RhiShader vs = makeVs();
    RhiPipeline pl = pipeWith(l, "rhi_gl_hold_read_l");
    int r = rhi_read_later_take(&got, &ms);
    printf("while the read is held: asked %d, answers %d and %d, a shader wanted at once %s, one "
           "queued %s\n",
           asked, first, r, vs.id ? "made" : "not made", pl.id ? "made" : "not made");
    if (!asked || first != 0 || r != 0) {
        printf("FAIL: read: the calling thread waited for it\n");
        s_fail++;
    }
    if (!vs.id || !pl.id) {
        printf("FAIL: read: a shader waited behind it\n");
        s_fail++;
    }
    char *log = readLog(logPath);
    want(log, "rhi_gl: shaders after the start: a second compile thread", true);
    want(log, "rhi_gl: shaders after the start: held while the start-up shaders compile", false);
    free(log);
    (void)remove(s_holdFile);
    for (int i = 0; i < 6000 && r == 0; i++) {
        SDL_Delay(10);
        r = rhi_read_later_take(&got, &ms);
    }
    if (r != 1 || !got || memcmp(got, texels, sizeof(texels)) != 0) {
        printf("FAIL: read: answer %d, the bytes %s\n", r, got ? "differ" : "missing");
        s_fail++;
    }
    free(got);
    if (pl.id) {
        rhi_destroy_pipeline(pl);
    }
    if (l.id) {
        rhi_destroy_shader(l);
    }
    if (vs.id) {
        rhi_destroy_shader(vs);
    }
    holdFile();
    if (rhi_read_later_take(&got, &ms) != -1 || !rhi_read_later(t, READ_W, READ_H) ||
        rhi_read_later_ok()) {
        printf("FAIL: read: one answer, then one read at a time\n");
        s_fail++;
    }
    SDL_Delay(200); /* the thread is most likely inside it */
    rhi_read_later_drop();
    rhi_destroy_texture(t);
    if (rhi_read_later_take(&got, &ms) != -1) {
        printf("FAIL: read: a dropped one answered\n");
        s_fail++;
    }
    s_holdEnd = true; /* in the shutdown's wait */
}

static void modeLater(const char *logPath)
{
    RhiShader ok = makeNamed("rhi_gl_hold_ok", true);
    RhiShader b = makeNamed("rhi_gl_hold_b", true);
    RhiShader a = makeNamed("rhi_gl_hold_a", true);
    if (!ok.id || !b.id || !a.id) {
        printf("FAIL: later: a module's handle not returned (ok %u, b %u, a %u)\n", (unsigned)ok.id,
               (unsigned)b.id, (unsigned)a.id);
        s_fail++;
        return;
    }
    RhiPipeline pOk = pipeWith(ok, "rhi_gl_hold_pipe_ok");
    if (!pOk.id) {
        printf("FAIL: later: the pipeline with the module not held was not made\n");
        s_fail++;
    }
    /* a: queued behind b, which the thread is inside (asleep) */
    RhiPipeline pA = pipeWith(a, "rhi_gl_hold_pipe_a");
    if (pA.id) {
        printf("FAIL: later: the module queued behind the stalled one was made\n");
        s_fail++;
    }
    /* b: the module the thread was left inside */
    RhiPipeline pB = pipeWith(b, "rhi_gl_hold_pipe_b");
    if (pB.id) {
        printf("FAIL: later: the pipeline with the module left inside the driver was made\n");
        s_fail++;
    }
    bool holds = true;
    const uint32_t left = rhi_left_in_driver(s_win, &holds);
    if (left != 1 || holds) {
        printf("FAIL: later: rhi_left_in_driver %u, on the test's window %d (1 and 0 wanted "
               "while b is held)\n",
               (unsigned)left, (int)holds);
        s_fail++;
    }
    char *log = readLog(logPath);
    want(log, "rhi_gl: shaders after the start: a second compile thread", true);
    want(log, "rhi_gl: shader rhi_gl_hold_a: no progress for ", true);
    want(log, "the compile is abandoned on the after-the-start thread", true);
    want(log,
         "rhi_gl: shader rhi_gl_hold_b: not made (its compile was left inside the driver on the "
         "after-the-start thread",
         true);
    free(log);
    if (pOk.id) {
        rhi_destroy_pipeline(pOk);
    }
    rhi_destroy_shader(ok);
    rhi_destroy_shader(a);
    rhi_destroy_shader(b);
    rhi_shutdown();
    /* b's hold ends 7 s after it began: the thread returns, writes its job
       (the one the take dropped; freed by the take before: the
       use-after-free) and ends; then the reap */
    log = pumpUntil(logPath, "after-the-start compile thread left in the compile of rhi_gl_hold_b",
                    20000);
    want(log, "rhi_gl: the abandoned compile of rhi_gl_hold_b returned after ", true);
    want(log,
         "rhi_gl: the after-the-start compile thread left in the compile of rhi_gl_hold_b has "
         "ended",
         true);
    free(log);
    if (rhi_left_in_driver(s_win, NULL) != 0) {
        printf("FAIL: later: a thread still counted inside the driver after the reap\n");
        s_fail++;
    }

    /* in play: a pipeline waits for c (asleep 6 s) while a thread of the
       test keeps a core busy (the game's threads): given up on after 3 s
       without the compile thread's progress */
    setHold("rhi_gl_hold_c:blocked:6000");
    if (!start(s_win)) {
        printf("FAIL: later: OpenGL did not start again after the reap\n");
        s_fail++;
        return;
    }
    RhiShader c = makeNamed("rhi_gl_hold_c", true);
    SDL_SetAtomicInt(&s_spinStop, 0);
    SDL_Thread *spin = SDL_CreateThread(spinMain, "hold_spin", NULL);
    const uint64_t t0 = SDL_GetTicksNS();
    RhiPipeline pC = c.id ? pipeWith(c, "rhi_gl_hold_pipe_c") : (RhiPipeline){0};
    const double took = (double)(SDL_GetTicksNS() - t0) / 1e9;
    SDL_SetAtomicInt(&s_spinStop, 1);
    if (spin) {
        SDL_WaitThread(spin, NULL);
    }
    printf("the pipeline with rhi_gl_hold_c: %s in %.1f s (a core busy meanwhile)\n",
           pC.id ? "made" : "not made", took);
    if (!c.id || !spin || pC.id) {
        printf("FAIL: later: c %s, the spinner %s, the pipeline %s (given up on wanted: the busy "
               "core is not the compile's progress)\n",
               c.id ? "queued" : "not queued", spin ? "ran" : "not made",
               pC.id ? "made" : "not made");
        s_fail++;
    }
    log = readLog(logPath);
    want(log, "rhi_gl: shader rhi_gl_hold_c: no progress for ", true);
    free(log);
    if (c.id) {
        rhi_destroy_shader(c);
    }
    rhi_shutdown();
    log = pumpUntil(logPath, "after-the-start compile thread left in the compile of rhi_gl_hold_c",
                    20000);
    want(log,
         "rhi_gl: the after-the-start compile thread left in the compile of rhi_gl_hold_c has "
         "ended",
         true);
    free(log);
}

static void modeOthers(const char *logPath)
{
    /* the after-the-start thread on the CPU with l, then the start-up
       shader held asleep on the start-up thread */
    RhiShader l = makeNamed("rhi_gl_hold_l", true);
    SDL_Delay(200); /* the thread inside l's hold */
    const uint64_t t0 = SDL_GetTicksNS();
    RhiShader vs = makeVs();
    const double took = (double)(SDL_GetTicksNS() - t0) / 1e9;
    printf("the start-up shader: %s in %.1f s (the other compile thread on a core)\n",
           vs.id ? "made" : "not made", took);
    if (!l.id || vs.id || strstr(s_stalled, HOLD_NAME) == NULL) {
        printf("FAIL: others: l %s, the start-up shader %s, the stalled hook \"%s\" (given up on "
               "wanted: the other compile thread's CPU is not its progress)\n",
               l.id ? "queued" : "not queued", vs.id ? "made" : "not made", s_stalled);
        s_fail++;
    }
    char *log = readLog(logPath);
    want(log, "rhi_gl: shader " HOLD_NAME ": no progress for ", true);
    free(log);
    if (vs.id) {
        rhi_destroy_shader(vs);
    }
    if (l.id) {
        rhi_destroy_shader(l);
    }
    rhi_shutdown(); /* waits for l's compile (on the CPU: progress) */
    log = pumpUntil(logPath,
                    "rhi_gl: the compile thread left in the compile of " HOLD_NAME " has ended",
                    20000);
    want(log, "rhi_gl: the compile thread left in the compile of " HOLD_NAME " has ended", true);
    free(log);
}

static void modeOrder(const char *logPath)
{
    s_orderPost = true;
    RhiShader vs = makeVs();
    const uint64_t t0 = SDL_GetTicksNS();
    RhiPipeline pl = {0};
    if (s_orderL.id) {
        pl = pipeWith(s_orderL, "rhi_gl_hold_order");
    }
    const double tookL = (double)(SDL_GetTicksNS() - t0) / 1e9;
    printf("order: the start-up shader %s, l %s, its pipeline %s %.2f s after the start-up "
           "shader (0.5 s of l's compile left wanted: it began after the start-up one)\n",
           vs.id ? "made" : "not made", s_orderL.id ? "queued" : "not queued",
           pl.id ? "made" : "not made", tookL);
    if (!vs.id || !s_orderL.id || !pl.id || tookL < 0.4) {
        printf("FAIL: order: the after-the-start compile not held behind the start-up one\n");
        s_fail++;
    }
    char *log = readLog(logPath);
    want(log, "rhi_gl: shaders after the start: held while the start-up shaders compile", true);
    free(log);
    if (pl.id) {
        rhi_destroy_pipeline(pl);
    }
    if (s_orderL.id) {
        rhi_destroy_shader(s_orderL);
    }
    if (vs.id) {
        rhi_destroy_shader(vs);
    }
    rhi_shutdown();
}

int main(int argc, char **argv)
{
    const char *mode = argc == 3 ? argv[1] : "";
    const bool busy = strcmp(mode, "busy") == 0;
    const bool later = strcmp(mode, "later") == 0;
    const bool others = strcmp(mode, "others") == 0;
    const bool order = strcmp(mode, "order") == 0;
    const bool read = strcmp(mode, "read") == 0 || strcmp(mode, "reades") == 0;
    if (!busy && !later && !others && !order && !read && strcmp(mode, "blocked") != 0) {
        fprintf(
            stderr,
            "usage: rhi_gl_compile_hold_test busy|blocked|later|others|order|read|reades <log file>\n");
        return 2;
    }
    const char *logPath = argv[2];
    if (order || strcmp(mode, "reades") == 0) {
        s_backend = "opengles";
    }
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
    s_win = win;
    printf("rhi_gl_compile_hold_test %s: video driver %s\n", argv[1], SDL_GetCurrentVideoDriver());
    const RhiWaitHooks hooks = {pump, stalled, made, NULL, LIMIT_NS, moved};
    rhi_set_wait_hooks(&hooks);
    snprintf(s_holdFile, sizeof(s_holdFile), "%s.held", logPath);
    setHoldFile(s_holdFile);
    setHold(busy     ? HOLD_NAME ":busy:7000"
            : later  ? "rhi_gl_hold_b:blocked:7000"
            : others ? "rhi_gl_hold_l:busy:9000," HOLD_NAME ":blocked:8000"
            : read   ? READ_NAME ":file:60000"
            : order  ? HOLD_NAME ":busy:2000,rhi_gl_hold_l:busy:500"
                     : HOLD_NAME ":blocked:8000");
    if (!start(win)) {
        printf("rhi_gl_compile_hold_test: skipped (no OpenGL device; the log: %s)\n", logPath);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 77;
    }
    if (later || others || order || read) {
        if (read) {
            modeRead(logPath);
            rhi_shutdown();
            (void)remove(s_holdFile);
        } else if (later) {
            modeLater(logPath);
        } else if (others) {
            modeOthers(logPath);
        } else {
            modeOrder(logPath);
        }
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
    s_moved = 0;
    const uint64_t t0 = SDL_GetTicksNS();
    RhiShader vs = makeVs();
    const double took = (double)(SDL_GetTicksNS() - t0) / 1e9;
    printf("the held compile: %s in %.1f s, %d pumps, %d moved\n", vs.id ? "made" : "not made",
           took, s_pumps, s_moved);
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
        /* the 7 s on the CPU move the switch's watch about once a second
           (gl_cpu_clock.h's 1 s windows; issue 233: a 60 s compile ended
           the run without it) */
        if (s_moved < 4) {
            printf("FAIL: busy: the moved hook called %d times in 7 s on the CPU (4 or more "
                   "wanted)\n",
                   s_moved);
            s_fail++;
        }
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
        if (s_moved != 0) {
            printf("FAIL: blocked: the moved hook called %d times by a compile asleep\n", s_moved);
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
