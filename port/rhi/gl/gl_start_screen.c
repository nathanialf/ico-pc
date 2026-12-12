/* gl_start_screen.c: OpenGL's own progress screen while the device's
 * start-up shaders compile (gl_internal.h gl_start_screen_*).
 *
 * The rc3 report: Options > Graphics > Apply to OpenGL on an RTX 3090
 * finished after a long while (NVIDIA's GLSL compiler is slow on the set,
 * not stuck), but the window stayed black for the whole compile, which
 * reads as a hang.  The renderer's start-up screen cannot be
 * drawn there: it is drawn with the renderer's own shaders and pipelines
 * (sprite_ui_vs, sprite_ps, font_ps), which are among the shaders being
 * made, and a frame of the renderer needs the rest of rd_init (the
 * profile, the targets) too.  So this screen needs no shader at all: every
 * shape is a scissored clear of the window's framebuffer 0 (glScissor and
 * glClearBufferfv), then SDL_GL_SwapWindow:
 *
 *  - the start-up screen's look (port/platform/start_screen.h, the layout
 *    and rectangles the renderer's screen draws too): black, the word
 *    "ICO" in block letters of its own (5 x 7 cells) in the centre box
 *    (the title letters' picture is a hook, drawPicture), and the thin bar
 *    at the bottom at the start's fraction: this is the start's first
 *    segment (each shader counted in it whether drawn or not, its time
 *    taken at gl_start_screen_end), so the renderer's screen goes on from
 *    where this one stops.  During a change (Options > Graphics > Apply to
 *    OpenGL) the change's title in place of the word and a bar of its own.
 *    No other text, but once a compile has taken 2 s one line under the
 *    centre: "Shader N for T s: the graphics driver is working", or, after
 *    2 s without progress (the compile thread's CPU clock, gl_cpu_clock.h),
 *    "Shader N for T s: no answer from the driver for I s" (issue 233: 49 s
 *    on one shader read as a hang);
 *  - drawn when a shader of the set (RhiShaderDesc.planIndex, numbered by
 *    the dispatcher against the renderer's count, rhi.h rhi_plan_shaders)
 *    begins, and between the compile's 50 ms wait slices
 *    (gl_compile.c), first once the set has taken GL_SCREEN_AFTER_NS,
 *    then at most every GL_SCREEN_EVERY_NS (the renderer's screen's
 *    250 ms and 100 ms, port/platform/window_host.c);
 *  - only with the window's wait hooks (the game; never the tests and
 *    tools), a surface, and before the device's first command list or
 *    pipeline (gl_start_screen_end: the renderer's own screen takes over
 *    from the pipeline set on);
 *  - a draw during a compile that takes over GL_SCREEN_SLOW_NS (a driver
 *    that holds a lock its compile thread has, so the clear waits for the
 *    compile) turns the draws during compiles off for the rest of the set:
 *    the window must keep taking its events there (the pump runs between
 *    the slices), so the screen then moves between compiles only;
 *  - ICO_GL_START_SCREEN=0 turns it off (the window stays black as before).
 *
 * Its lines: the first draw's, the slow draw's, and the set's end (the
 * shaders, the time, the screens drawn and the slowest draw), each direct
 * (GL_LOG_DIRECT). */
#include "gl_internal.h"
#include "../../platform/start_screen.h" /* the layout both drawers share */
#include <stdlib.h>
#include <string.h>

#define GL_SCREEN_AFTER_NS 250000000ull
#define GL_SCREEN_EVERY_NS 100000000ull
#define GL_SCREEN_SLOW_NS 250000000ull
/* a compile this long gets the second line; without progress this long it
   says so */
#define GL_SCREEN_SLOW_LINE_NS 2000000000ull

/* the colours of the start-up screen (start_screen.h start_screen_rgb) */
static const GLfloat s_black[4] = {0.0f, 0.0f, 0.0f, 1.0f};

/* a rectangle of the window, rows from the top (framebuffer 0 has row 0 at
 * the bottom), filled through the scissor */
static void fillRect(const StartRectI *r, int wh, const GLfloat c[4])
{
    if (r->w <= 0 || r->h <= 0) {
        return;
    }
    glf.Scissor(r->x, wh - r->y - r->h, r->w, r->h);
    glf.ClearBufferfv(GL_COLOR, 0, c);
}

static void fillList(const StartRect *list, int n, int wh)
{
    for (int i = 0; i < n; i++) {
        const uint8_t *rgb = start_screen_rgb[list[i].colour];
        const GLfloat c[4] = {rgb[0] / 255.0f, rgb[1] / 255.0f, rgb[2] / 255.0f, 1.0f};
        fillRect(&list[i].r, wh, c);
    }
}

/* the window's safe area as insets in pixels (none reported: none) */
static void safeInsets(int ww, int wh, StartInsets *in)
{
    SDL_Rect r;
    int pw = 0, ph = 0;
    memset(in, 0, sizeof(*in));
    if (!SDL_GetWindowSize(g_gl.window, &pw, &ph) || pw <= 0 || ph <= 0 ||
        !SDL_GetWindowSafeArea(g_gl.window, &r) || r.w <= 0 || r.h <= 0) {
        return;
    }
    const double kx = (double)ww / pw, ky = (double)wh / ph;
    in->left = (int)(r.x * kx + 0.5);
    in->top = (int)(r.y * ky + 0.5);
    in->right = ww - (int)((r.x + r.w) * kx + 0.5);
    in->bottom = wh - (int)((r.y + r.h) * ky + 0.5);
}

/* The title letters' picture on this screen: package LETTERS' hook (one
 * tiny textured-quad program compiled first; start_screen.h
 * start_screen_picture gives the picture and start_screen_picture_rect its
 * place).  Until then there is none: the block letters' "ICO". */
static bool drawPicture(const StartLayout *L, int wh)
{
    (void)L;
    (void)wh;
    return false;
}

/* the music's symbol (start_screen.h start_symbol_rects) at its level, and
 * the layout noted for its taps and clicks */
static void paintSymbol(const StartLayout *L, int wh, StartRect *list, int max)
{
    StartSymbol sym;
    start_screen_note_layout(L);
    start_screen_symbol(&sym);
    if (!sym.shown) {
        return;
    }
    const int n = start_symbol_rects(&L->symbol, sym.on, list, max);
    for (int i = 0; i < n; i++) {
        const uint8_t *rgb = start_screen_rgb[list[i].colour];
        const GLfloat c[4] = {rgb[0] / 255.0f * sym.level, rgb[1] / 255.0f * sym.level,
                              rgb[2] / 255.0f * sym.level, 1.0f};
        fillRect(&list[i].r, wh, c);
    }
}

/* the screen into framebuffer 0 at ww x wh, then swapped: the start's
 * (the letters or "ICO", the bar) or a change's (its title, its bar), the
 * one in force (start_screen.h start_screen_active), from the layout both
 * drawers share */
static void paint(int ww, int wh, uint32_t index, uint64_t heldNs, uint64_t idleNs)
{
    StartScreen *ss = start_screen_active();
    StartInsets in;
    StartLayout L;
    StartRect list[400];
    GLint keep[4] = {0, 0, 0, 0};
    glf.GetIntegerv(GL_SCISSOR_BOX, keep);
    glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
    gl_draw_back();
    gl_cmd_open_colour_mask();   /* the colour write mask open, as the cache knows it */
    glf.Enable(GL_SCISSOR_TEST); /* the device's state (gl_defaults) */
    const StartRectI all = {0, 0, ww, wh};
    fillRect(&all, wh, s_black);
    safeInsets(ww, wh, &in);
    start_screen_layout(ww, wh, &in, &L);
    int n = start_screen_rects(&L, start_screen_fraction(ss), list, 2);
    fillList(list, n, wh);
    const int px = start_screen_block_px(L.linePx);
    if (ss->mode == START_MODE_CHANGE) {
        /* a change's title (the window's, start_screen_draw.h) */
        const int tpx = start_screen_block_px(L.title.h);
        n = start_screen_block_rects(ss->title[0] ? ss->title : "Changing the graphics",
                                     L.title.x + L.title.w / 2, L.title.y + L.title.h - 2 * tpx,
                                     tpx, START_COL_TEXT, list, 400);
        fillList(list, n, wh);
    } else if (!drawPicture(&L, wh)) {
        n = start_screen_word_rects(&L, list, 400);
        fillList(list, n, wh);
    }
    if (ss->mode == START_MODE_START) {
        paintSymbol(&L, wh, list, 400);
    }
    if (heldNs >= GL_SCREEN_SLOW_LINE_NS) {
        /* a long compile (issue 233: 49 s on one shader): which one, for how
           long, and whether the driver is still working on it (the compile
           thread's progress, gl_cpu_clock.h), the only line under the
           centre: a wait that long must not read as a hang */
        char line[96];
        const unsigned held = (unsigned)(heldNs / 1000000000ull);
        if (idleNs < GL_SCREEN_SLOW_LINE_NS) {
            snprintf(line, sizeof(line), "Shader %u for %u s: the graphics driver is working",
                     index, held);
        } else {
            snprintf(line, sizeof(line), "Shader %u for %u s: no answer from the driver for %u s",
                     index, held, (unsigned)(idleNs / 1000000000ull));
        }
        const StartRectI lb = start_screen_line_box(&L, 0);
        n = start_screen_block_rects(line, lb.x + lb.w / 2, lb.y + lb.h - 2 * px, px,
                                     START_COL_TEXT, list, 400);
        fillList(list, n, wh);
    }
    glf.Scissor(keep[0], keep[1], keep[2], keep[3]);
    if (!SDL_GL_SwapWindow(g_gl.window)) {
        static uint32_t s_failed;
        if (gl_log_rate(&s_failed)) {
            GL_LOG("start screen: SDL_GL_SwapWindow failed (%s; %u so far)", SDL_GetError(),
                   s_failed);
        }
    }
    start_screen_note_drawn(ss);
}

static bool screenOn(void)
{
    GlStartScreen *s = &g_gl.screen;
    if (s->ended || !g_gl.hasWaits || !g_gl.window || !g_gl.surface || g_gl.compileStalled) {
        return false;
    }
    if (!s->envRead) {
        const char *env = getenv("ICO_GL_START_SCREEN");
        s->envRead = true;
        s->off = env && env[0] == '0';
        if (s->off) {
            GL_LOG_DIRECT("start screen: off (ICO_GL_START_SCREEN=0): the window stays black "
                          "while the shaders compile");
        }
    }
    return !s->off && s->total > 0;
}

static void maybeDraw(bool waiting)
{
    GlStartScreen *s = &g_gl.screen;
    if (!screenOn()) {
        return;
    }
    const uint64_t now = gl_now_ns();
    if (now - s->startNs < GL_SCREEN_AFTER_NS ||
        (s->drawn && now - s->lastNs < GL_SCREEN_EVERY_NS) || (waiting && s->noWaitDraws)) {
        return;
    }
    int ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(g_gl.window, &ww, &wh);
    if (ww <= 0 || wh <= 0 ||
        (SDL_GetWindowFlags(g_gl.window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN))) {
        return;
    }
    paint(ww, wh, s->index, waiting ? s->heldNs : 0u, s->idleNs);
    const uint64_t end = gl_now_ns();
    const uint64_t took = end - now;
    s->lastNs = end;
    s->drawn++;
    if (took > s->slowestNs) {
        s->slowestNs = took;
    }
    if (s->drawn == 1) {
        GL_LOG_DIRECT("start screen: drawn after %.1f s at shader %u of %u (%dx%d; scissored "
                      "clears, no shader: the renderer's own screen needs the shaders being "
                      "made); then every %.1f s at most, %s",
                      (double)(now - s->startNs) / 1e9, s->index, s->total, ww, wh,
                      (double)GL_SCREEN_EVERY_NS / 1e9,
                      g_gl.compiler || g_gl.parallelKhr
                          ? "between compiles and during one"
                          : "between compiles only (each compile blocks the window)");
    }
    if (waiting && took >= GL_SCREEN_SLOW_NS) {
        s->noWaitDraws = true;
        GL_LOG_DIRECT("start screen: a draw during the compile of shader %u took %.2f s (the "
                      "driver held it for the compile): drawn between compiles only for the "
                      "rest of the set",
                      s->index, (double)took / 1e9);
    }
}

void gl_start_screen_shader(uint32_t index, uint32_t total)
{
    GlStartScreen *s = &g_gl.screen;
    if (index == 0 || s->ended) {
        return;
    }
    if (s->total == 0) {
        s->startNs = gl_now_ns();
    }
    s->index = index;
    s->total = total;
    s->heldNs = s->idleNs = 0;
    /* the start-up screen's first segment (start_screen.h): the shaders
       made, the one in hand not yet; counted whether drawn or not, so the
       renderer's screen goes on from here */
    start_screen_progress(start_screen_active(), START_SEG_SHADERS, index - 1u, total, gl_now_ns());
    maybeDraw(false);
}

void gl_start_screen_wait(uint64_t heldNs, uint64_t idleNs)
{
    GlStartScreen *s = &g_gl.screen;
    s->heldNs = heldNs;
    s->idleNs = idleNs;
    maybeDraw(true);
}

void gl_start_screen_end(void)
{
    GlStartScreen *s = &g_gl.screen;
    if (s->ended) {
        return;
    }
    s->ended = true;
    if (s->total) {
        /* the segment's time, for the next start's weights */
        start_screen_end(start_screen_active(), START_SEG_SHADERS, gl_now_ns());
    }
    if (s->drawn) {
        GL_LOG_DIRECT("start screen: over at shader %u of %u after %.1f s, %u screens drawn "
                      "(the slowest %.0f ms%s); the renderer's own screen from here on",
                      s->index, s->total, (double)(gl_now_ns() - s->startNs) / 1e9, s->drawn,
                      (double)s->slowestNs / 1e6,
                      s->noWaitDraws ? ", between compiles only after a slow one" : "");
    } else if (s->total && !s->off && g_gl.hasWaits) {
        GL_LOG("start screen: not drawn (%u shaders in %.2f s: under %.2f s, or no window to "
               "draw in)",
               s->index, (double)(gl_now_ns() - s->startNs) / 1e9,
               (double)GL_SCREEN_AFTER_NS / 1e9);
    }
}
