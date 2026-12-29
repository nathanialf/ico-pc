/* rhi_gl_swap_interval_test.c: the swap interval the settings ask for is the
 * one in force on the window (gl/gl_swapchain.c), read back with
 * SDL_GL_GetSwapInterval on a window, with the wait hooks the game sets (so
 * the compile threads' contexts are made):
 *   - after the start with vsync on, the compile thread's context made after
 *     the swapchain: 1 (SDL's EGL code sets 0 at every context it makes,
 *     SDL_egl.c SDL_EGL_CreateContext);
 *   - after the second compile thread's context and after a texture read by
 *     the compile thread's;
 *   - after a present once something else set it (0 under vsync on, 1 under
 *     vsync off), with the log's line;
 *   - after vsync off and on, the surface released and made again, and a
 *     second device in the process.
 * Before that a device whose first swap fails (the context current on another
 * window): the first present that succeeds has its line, and the check keeps
 * to its period.
 * A driver that takes no swap interval of 1 (Mesa's software GLX in Xvfb): one
 * line in the log after three tries; and a second compile thread's context
 * refused there is named by its own error, not the swap interval's.
 * With "wayland" the backend is told SDL's video driver is Wayland
 * (ICO_GL_FAKE_VIDEO_DRIVER; no Wayland desktop here), where vsync on is
 * interval 0 on purpose: 0 in force after both compile threads' contexts and
 * put back when something else sets 1, the present mode mailbox whatever the
 * window prefers, no display wait in the fences, the reason in the log once a
 * device; vsync off immediate; and a device on another driver 1 and fifo.
 * rhi_gl_swap_interval_test <opengl|opengles> <log file> [wayland], on SDL's
 * offscreen driver (EGL) or an X server of its own (GLX, or EGL for OpenGL ES).
 * Exits 0 passed, 1 failed, 77 skipped (no OpenGL window). */
#include "rhi.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *s_backend;
static const char *s_logPath;
static SDL_Window *s_win;
static int s_fail;

static void pump(void *ctx, const char *what, uint64_t heldNs)
{
    (void)ctx;
    (void)what;
    (void)heldNs;
}

static void made(void *ctx)
{
    (void)ctx;
}

static void setVar(const char *name, const char *value)
{
#if defined(_WIN32)
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

static void setPeriod(const char *ms)
{
    setVar("ICO_GL_FAKE_CALLS_MS", ms);
}

static void wantInterval(int want, const char *when)
{
    int got = -2;
    if (!SDL_GL_GetSwapInterval(&got)) {
        got = -2;
    }
    printf("%s: swap interval %d\n", when, got);
    if (got != want) {
        printf("FAIL: %s: swap interval %d, want %d\n", when, got, want);
        s_fail++;
    }
}

static int logCount(const char *line)
{
    static char text[1 << 18];
    fflush(stderr);
    FILE *f = fopen(s_logPath, "rb");
    if (!f) {
        return 0;
    }
    text[fread(text, 1, sizeof(text) - 1, f)] = '\0';
    fclose(f);
    int n = 0;
    for (const char *p = strstr(text, line); p; p = strstr(p + 1, line)) {
        n++;
    }
    return n;
}

static void wantLog(const char *line, int want)
{
    const int n = logCount(line);
    if (n != want) {
        printf("FAIL: %d \"%s\" lines in the log, want %d\n", n, line, want);
        s_fail++;
    }
}

static bool start(bool vsync)
{
    RhiDeviceDesc dd = {s_win, vsync, false, "rhi_gl_swap_interval_test", NULL};
    return rhi_create_backend(s_backend) && rhi_init(&dd);
}

static void present(void)
{
    rhi_wait_frame();
    const RhiTexture bb = rhi_acquire_backbuffer();
    RhiCommandList cl = rhi_begin_commands();
    const RhiTextureBarrier toPresent = {bb, RHI_STATE_UNDEFINED, RHI_STATE_PRESENT};
    rhi_cmd_barrier(cl, &toPresent, 1);
    rhi_end_commands(cl);
    rhi_submit(cl);
    rhi_present();
}

/* the driver takes and reports an interval of 1 on this window */
static bool driverTakesOne(void)
{
    int got = 0;
    return SDL_GL_SetSwapInterval(1) && SDL_GL_GetSwapInterval(&got) && got == 1;
}

static void secondThread(int want)
{
    static const char kVs[] = "#version 430\n"
                              "layout(location = 0) in vec4 pos;\n"
                              "void main() { gl_Position = pos; }\n";
    static const char kVsEs[] = "#version 310 es\n"
                                "layout(location = 0) in vec4 pos;\n"
                                "void main() { gl_Position = pos; }\n";
    const bool es = strcmp(s_backend, "opengles") == 0;
    RhiShaderDesc d;
    memset(&d, 0, sizeof(d));
    d.stage = RHI_STAGE_VERTEX;
    d.bytecode = es ? kVsEs : kVs;
    d.bytecodeSize = es ? sizeof(kVsEs) - 1 : sizeof(kVs) - 1;
    d.debugName = "rhi_gl_swap_interval_vs";
    d.later = true;
    const RhiShader s = rhi_create_shader(&d);
    wantLog("shaders after the start: a second compile thread", 1);
    wantInterval(want, "after the second compile thread's context");
    if (s.id) {
        rhi_destroy_shader(s);
    }
}

static void readByTheThread(void)
{
    const RhiTexture t = rhi_create_texture(&(RhiTextureDesc){
        8, 4, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST,
        "rhi_gl_swap_interval", 0});
    uint8_t *px = NULL;
    double ms = 0.0;
    int r = t.id && rhi_read_later_ok() && rhi_read_later(t, 8, 4) ? 0 : -1;
    for (int i = 0; i < 3000 && r == 0; i++) {
        r = rhi_read_later_take(&px, &ms);
        if (r == 0) {
            SDL_Delay(2);
        }
    }
    if (r != 1) {
        printf("FAIL: the texture was not read by the compile thread (%d)\n", r);
        s_fail++;
    }
    free(px);
    wantInterval(1, "after a texture read by the compile thread");
    rhi_destroy_texture(t);
}

#define FIRST_LINE "the interval read back at the first present:"

/* the process's first device, the check at its own period */
static void failedFirstSwap(bool takesOne)
{
    SDL_Window *other = SDL_CreateWindow("rhi_gl_swap_interval_other", 64, 48, SDL_WINDOW_OPENGL);
    const SDL_GLContext ctx = SDL_GL_GetCurrentContext();
    if (!other || !SDL_GL_MakeCurrent(other, ctx)) {
        printf("FAIL: no other window to be current on (%s)\n", SDL_GetError());
        s_fail++;
        return;
    }
    present();
    wantLog("SDL_GL_SwapWindow failed", 1);
    wantLog(FIRST_LINE, 0);
    (void)SDL_GL_MakeCurrent(s_win, ctx);
    SDL_DestroyWindow(other);
    present();
    wantLog(FIRST_LINE, 1);
    if (takesOne) {
        (void)SDL_GL_SetSwapInterval(0);
        present();
        wantInterval(0, "undone from outside, the first swap failed, before the check's period");
    }
}

/* the second compile thread's context refused where the driver refuses the
   swap interval too: the line names the context's own error */
static void refusedContext(void)
{
    static const char kVs[] = "#version 430\nvoid main() { gl_Position = vec4(0.0); }\n";
    static const char kVsEs[] = "#version 310 es\nvoid main() { gl_Position = vec4(0.0); }\n";
    const bool es = strcmp(s_backend, "opengles") == 0;
    int major = 0;
    (void)SDL_GL_GetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, &major);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 9); /* no driver has it */
    RhiShaderDesc d;
    memset(&d, 0, sizeof(d));
    d.stage = RHI_STAGE_VERTEX;
    d.bytecode = es ? kVsEs : kVs;
    d.bytecodeSize = es ? sizeof(kVsEs) - 1 : sizeof(kVs) - 1;
    d.debugName = "rhi_gl_swap_interval_refused";
    d.later = true;
    const RhiShader s = rhi_create_shader(&d);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, major);
    wantLog("shaders after the start: no thread of their own", 1);
    wantLog("shaders after the start: no thread of their own (That operation is not supported)", 0);
    if (s.id) {
        rhi_destroy_shader(s);
    }
}

static void firstDevice(void)
{
    wantLog("shaders: compiled on a thread of their own", 2);
    wantInterval(1, "after the start, vsync on");
    secondThread(1);
    readByTheThread();
    present();
    wantInterval(1, "after the first present");
    /* something that is not the backend changes it */
    (void)SDL_GL_SetSwapInterval(0);
    wantInterval(0, "undone from outside");
    present();
    wantInterval(1, "after the next present");
    wantLog("swap interval read 0 in play with 1 asked", 1);
    present();
    wantLog("swap interval read 0 in play with 1 asked", 1);
    uint32_t w = 0, h = 0;
    if (!rhi_swapchain_size(&w, &h) || !rhi_resize_swapchain(w, h, false)) {
        printf("FAIL: vsync not turned off\n");
        s_fail++;
    }
    wantInterval(0, "vsync off");
    present();
    wantInterval(0, "vsync off, after a present");
    (void)SDL_GL_SetSwapInterval(1);
    present();
    wantInterval(0, "vsync off, a 1 from outside, after a present");
    (void)rhi_resize_swapchain(w, h, true);
    wantInterval(1, "vsync on again");
    rhi_release_surface();
    (void)SDL_GL_SetSwapInterval(0);
    if (!rhi_recreate_surface(s_win)) {
        printf("FAIL: the surface not made again\n");
        s_fail++;
    }
    wantInterval(1, "the surface made again");
}

static void wantMode(const char *name, bool mailbox, const char *when)
{
    RhiStats st;
    memset(&st, 0, sizeof(st));
    rhi_get_stats(&st);
    const char *got = rhi_present_mode_name();
    printf("%s: present mode %s, mailbox %d, the fences hold the display's wait %d\n", when, got,
           rhi_present_mailbox(), st.fenceWaitsHoldDisplay);
    if (strcmp(got, name) != 0 || rhi_present_mailbox() != mailbox ||
        st.fenceWaitsHoldDisplay != !mailbox) {
        printf("FAIL: %s: want present mode %s, mailbox %d, the fences %d\n", when, name, mailbox,
               !mailbox);
        s_fail++;
    }
}

#define WAYLAND_LINE "vsync on under Wayland: swap interval 0 asked on purpose"

/* SDL's video driver named Wayland, the check in play at every present */
static bool wayland(void)
{
    setVar("ICO_GL_FAKE_VIDEO_DRIVER", "wayland");
    setPeriod("0");
    if (!start(true)) {
        return false;
    }
    wantInterval(0, "Wayland, after the start, vsync on");
    wantMode("mailbox", true, "Wayland, vsync on");
    wantLog(WAYLAND_LINE, 1);
    secondThread(0);
    present();
    wantLog(FIRST_LINE " 0 with 0 asked", 1);
    (void)SDL_GL_SetSwapInterval(1);
    present();
    wantInterval(0, "Wayland, a 1 from outside, after a present");
    wantLog("swap interval read 1 in play with 0 asked", 1);
    uint32_t w = 0, h = 0;
    if (!rhi_swapchain_size(&w, &h) || !rhi_resize_swapchain(w, h, false)) {
        printf("FAIL: vsync not turned off\n");
        s_fail++;
    }
    wantInterval(0, "Wayland, vsync off");
    wantMode("immediate", false, "Wayland, vsync off");
    rhi_prefer_mailbox(false); /* a cap equal to the refresh: nothing waits there either */
    (void)rhi_resize_swapchain(w, h, true);
    wantInterval(0, "Wayland, vsync on again");
    wantMode("mailbox", true, "Wayland, vsync on again, mailbox not preferred");
    rhi_release_surface();
    if (!rhi_recreate_surface(s_win)) {
        printf("FAIL: the surface not made again\n");
        s_fail++;
    }
    present();
    wantInterval(0, "Wayland, the surface made again");
    wantMode("mailbox", true, "Wayland, the surface made again");
    wantLog(WAYLAND_LINE, 1);
    wantLog("the driver keeps its own swap interval", 0);
    rhi_shutdown();

    setVar("ICO_GL_FAKE_VIDEO_DRIVER", "x11");
    if (!start(true)) {
        printf("FAIL: no second device\n");
        s_fail++;
        return true;
    }
    wantInterval(1, "another driver, vsync on");
    wantMode("fifo", false, "another driver, vsync on");
    wantLog(WAYLAND_LINE, 1);
    rhi_shutdown();
    return true;
}

static int finish(void)
{
    rhi_set_wait_hooks(NULL);
    SDL_DestroyWindow(s_win);
    SDL_Quit();
    printf("rhi_gl_swap_interval_test %s: %s (the log: %s)\n", s_backend, s_fail ? "FAILED" : "ok",
           s_logPath);
    return s_fail ? 1 : 0;
}

int main(int argc, char **argv)
{
    const bool onWayland = argc == 4 && strcmp(argv[3], "wayland") == 0;
    if ((argc != 3 && !onWayland) ||
        (strcmp(argv[1], "opengl") != 0 && strcmp(argv[1], "opengles") != 0)) {
        fprintf(stderr, "usage: rhi_gl_swap_interval_test opengl|opengles <log file> [wayland]\n");
        return 2;
    }
    s_backend = argv[1];
    s_logPath = argv[2];
    if (!freopen(s_logPath, "w", stderr)) {
        printf("FAIL: cannot write %s\n", s_logPath);
        return 1;
    }
    setvbuf(stderr, NULL, _IONBF, 0);
    if (strcmp(s_backend, "opengles") == 0) {
        SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, "1"); /* EGL on X11 too, as the game's window */
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        printf("skipped (SDL_Init: %s)\n", SDL_GetError());
        return 77;
    }
    if (strcmp(s_backend, "opengles") == 0) {
        /* after SDL_Init, which sets the defaults */
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
    }
    s_win = SDL_CreateWindow("rhi_gl_swap_interval_test", 64, 48, SDL_WINDOW_OPENGL);
    if (!s_win) {
        printf("skipped (no OpenGL window: %s)\n", SDL_GetError());
        SDL_Quit();
        return 77;
    }
    const RhiWaitHooks hooks = {pump, NULL, made, NULL, 30000000000ull, made};
    rhi_set_wait_hooks(&hooks);
    setPeriod("10000");
    if (onWayland ? !wayland() : !start(true)) {
        printf("skipped (no %s device; the log: %s)\n", s_backend, s_logPath);
        SDL_DestroyWindow(s_win);
        SDL_Quit();
        return 77;
    }
    if (onWayland) {
        return finish();
    }
    printf("%s on SDL's %s driver, the context %s\n", s_backend, SDL_GetCurrentVideoDriver(),
           SDL_EGL_GetCurrentDisplay() ? "through EGL" : "not through EGL");
    int atStart = -2;
    (void)SDL_GL_GetSwapInterval(&atStart);
    const bool takesOne = driverTakesOne();
    (void)SDL_GL_SetSwapInterval(atStart); /* as the start left it */
    failedFirstSwap(takesOne);
    rhi_shutdown();
    setPeriod("0"); /* the check in play at every present */
    if (!start(true)) {
        printf("FAIL: no device after the first\n");
        return 1;
    }
    if (!takesOne) {
        printf("the driver takes no swap interval of 1\n");
        for (int i = 0; i < 8; i++) {
            present();
        }
        wantLog("the driver keeps its own swap interval: 1 asked, 0 reported after 3 tries", 1);
        refusedContext();
        rhi_shutdown();
        return finish();
    }
    firstDevice();
    rhi_shutdown();

    /* a second device: the start's lines again, the check in play at its own
       period (10 s), not at every present */
    setPeriod("10000");
    if (!start(true)) {
        printf("FAIL: no second device\n");
        s_fail++;
    } else {
        wantInterval(1, "a second device, vsync on");
        present();
        wantLog("the interval read back at the first present: 1 with 1 asked", 3);
        (void)SDL_GL_SetSwapInterval(0);
        present();
        wantInterval(0, "undone from outside, before the check's period");
        rhi_shutdown();
    }
    return finish();
}
