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
 *    then at most every GL_SCREEN_EVERY_NS (start_screen.h's
 *    START_DRAW_AFTER_MS and START_DRAW_EVERY_MS, the renderer's screen's
 *    pace), sooner when a redraw was asked (start_screen_request_redraw:
 *    the music's toggle); the bar moves with the shaders' time between
 *    two counts (start_screen_tick);
 *  - only with the window's wait hooks (the game; never the tests and
 *    tools), a surface, and before the device's first command list or
 *    pipeline (gl_start_screen_end: the renderer's own screen takes over
 *    from the pipeline set on);
 *  - a draw during a compile that takes over GL_SCREEN_SLOW_NS (a driver
 *    that holds a lock its compile thread has, so the clear waits for the
 *    compile: the Pixel 4 XL's Adreno 640 held one 0.91 s, to the end of a
 *    1.19 s compile) turns the draws during compiles off: the window must
 *    keep taking its events there (the pump runs between the slices), so
 *    the screen then moves between compiles.  A compile held past
 *    GL_SCREEN_RETRY_NS tries one draw again (at most one a compile), up to
 *    GL_SCREEN_SLOW_TRIES slow ones in all: one that goes through quickly
 *    turns the draws during compiles back on (a driver that held only its
 *    first compiles), a slow one costs the window's events to that
 *    compile's end, no more than the screen would have waited for;
 *  - ICO_GL_START_SCREEN=0 turns it off (the window stays black as before).
 *
 * Its lines: the first draw's, the slow draw's, and the set's end (the
 * shaders, the time, the screens drawn and the slowest draw), each direct
 * (GL_LOG_DIRECT). */
#include "gl_internal.h"
#include "../../platform/start_screen.h" /* the layout both drawers share */
#include <stdlib.h>
#include <string.h>

#define GL_SCREEN_AFTER_NS ((uint64_t)(START_DRAW_AFTER_MS * 1e6))
#define GL_SCREEN_EVERY_NS ((uint64_t)(START_DRAW_EVERY_MS * 1e6))
#define GL_SCREEN_SLOW_NS 250000000ull
/* a compile this long gets the second line; without progress this long it
   says so */
#define GL_SCREEN_SLOW_LINE_NS 2000000000ull
/* a compile held this long tries a draw again after the draws during
   compiles went off; this many slow draws in all end the tries */
#define GL_SCREEN_RETRY_NS 1000000000ull
#define GL_SCREEN_SLOW_TRIES 3u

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

/* The title letters' picture (its program, texture and fade at the file's
 * end).  pictureWeight: the picture's weight at this draw (0: none, the
 * block letters' "ICO" whole; a program that did not build: 0 for good);
 * pictureDraw: the picture added over the screen at that weight, false
 * when it could not be. */
static double pictureWeight(uint64_t nowNs);
static bool pictureDraw(const StartLayout *L, int wh, double weight);
static void pictureFree(void);

/* list's rectangles at k times their colours (the fade: over black, the
 * word's share) */
static void fillListScaled(const StartRect *list, int n, int wh, double k)
{
    for (int i = 0; i < n; i++) {
        const uint8_t *rgb = start_screen_rgb[list[i].colour];
        const GLfloat c[4] = {(GLfloat)(rgb[0] * k / 255.0), (GLfloat)(rgb[1] * k / 255.0),
                              (GLfloat)(rgb[2] * k / 255.0), 1.0f};
        fillRect(&list[i].r, wh, c);
    }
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
    int n = start_symbol_rects(&L->symbol, sym.on, list, max);
    if (sym.volume > 0) {
        /* the volume bars, the same grey */
        n += start_volume_rects(&L->volume, sym.volume, sym.on, list + n, max - n);
    }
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
    start_screen_tick(ss, gl_now_ns()); /* the bar moves with the step's time */
    int n = start_screen_rects(&L, start_screen_drawn_fraction(ss), list, 2);
    fillList(list, n, wh);
    const int px = start_screen_block_px(L.linePx);
    if (ss->mode == START_MODE_CHANGE) {
        /* a change's title (the window's, start_screen_draw.h) */
        const int tpx = start_screen_block_px(L.title.h);
        n = start_screen_block_rects(ss->title[0] ? ss->title : "Changing the graphics",
                                     L.title.x + L.title.w / 2, L.title.y + L.title.h - 2 * tpx,
                                     tpx, START_COL_TEXT, list, 400);
        fillList(list, n, wh);
    } else {
        /* the word dimmed by the picture's weight, then the letters added
           over it at that weight (over black: the fade) */
        const double w = pictureWeight(gl_now_ns());
        if (w < 1.0) {
            n = start_screen_word_rects(&L, list, 400);
            fillListScaled(list, n, wh, 1.0 - w);
        }
        if (w > 0.0 && !pictureDraw(&L, wh, w) && w >= 1.0) {
            n = start_screen_word_rects(&L, list, 400); /* the word after all */
            fillList(list, n, wh);
        }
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
    start_screen_note_drawn_at(ss, gl_now_ns()); /* the first draw's time, the pace */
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
    /* the draws during compiles off: one try in a compile held long, while
       the slow ones are few */
    const bool retry = waiting && s->noWaitDraws && s->slowDraws < GL_SCREEN_SLOW_TRIES &&
                       s->heldNs >= GL_SCREEN_RETRY_NS && s->index != s->slowIndex;
    if (now - s->startNs < GL_SCREEN_AFTER_NS ||
        (s->drawn && now - s->lastNs < GL_SCREEN_EVERY_NS && !start_screen_redraw_asked()) ||
        (waiting && s->noWaitDraws && !retry)) {
        return;
    }
    int ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(g_gl.window, &ww, &wh);
    if (ww <= 0 || wh <= 0 ||
        (SDL_GetWindowFlags(g_gl.window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN))) {
        return;
    }
    (void)start_screen_take_redraw();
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
    if (retry) {
        s->tries++;
    }
    if (waiting && took >= GL_SCREEN_SLOW_NS) {
        s->noWaitDraws = true;
        s->slowDraws++;
        s->slowIndex = s->index;
        GL_LOG_DIRECT("start screen: a draw during the compile of shader %u took %.2f s (the "
                      "driver held it for the compile; slow draw %u of at most %u): drawn "
                      "between compiles%s",
                      s->index, (double)took / 1e9, s->slowDraws, GL_SCREEN_SLOW_TRIES,
                      s->slowDraws < GL_SCREEN_SLOW_TRIES
                          ? ", and tried once in a compile held over 1 s"
                          : " only for the rest of the set");
    } else if (retry) {
        s->noWaitDraws = false;
        GL_LOG_DIRECT("start screen: a draw tried during the compile of shader %u (held %.1f s) "
                      "took %.0f ms: drawn during compiles again",
                      s->index, (double)s->heldNs / 1e9, (double)took / 1e6);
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
        /* the shaders' weight on the screen: a compile start's own time when
           the program cache had nothing (dropped, absent, another driver) */
        start_screen_set_cold(start_screen_active(), START_SEG_SHADERS, !gl_binprog_loaded());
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
    pictureFree(); /* the renderer's screen draws the letters from here on */
    if (s->total) {
        /* the segment's time, for the next start's weights */
        start_screen_end(start_screen_active(), START_SEG_SHADERS, gl_now_ns());
    }
    if (s->drawn) {
        GL_LOG_DIRECT("start screen: over at shader %u of %u after %.1f s, %u screens drawn "
                      "(the slowest %.0f ms%s, %u slow during a compile, %u tried again); the "
                      "renderer's own screen from here on",
                      s->index, s->total, (double)(gl_now_ns() - s->startNs) / 1e9, s->drawn,
                      (double)s->slowestNs / 1e6,
                      s->noWaitDraws ? ", between compiles only after a slow one" : "",
                      s->slowDraws, s->tries);
    } else if (s->total && !s->off && g_gl.hasWaits) {
        GL_LOG("start screen: not drawn (%u shaders in %.2f s: under %.2f s, or no window to "
               "draw in)",
               s->index, (double)(gl_now_ns() - s->startNs) / 1e9,
               (double)GL_SCREEN_AFTER_NS / 1e9);
    }
}

/* --- the title letters' picture ----------------------------------------------- */
/* One textured quad, the picture's straight alpha added over black at the
 * fade's weight (blend: constant colour times source, plus the screen),
 * placed by the viewport at start_screen_picture_rect.  Its own two
 * programs (CreateShaderProgramv), not of the renderer's set: the set's
 * count and the screen's progress do not include them.  Built at the first
 * picture; a failure is logged once and leaves the word for good. */
static const char s_picVsEs[] =
    "#version 310 es\n"
    "layout(location = 0) out highp vec2 uv;\n"
    "void main()\n"
    "{\n"
    "    vec2 p = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));\n"
    "    uv = vec2(p.x, 1.0 - p.y);\n"
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";
static const char s_picFsEs[] = "#version 310 es\n"
                                "precision mediump float;\n"
                                "layout(location = 0) in highp vec2 uv;\n"
                                "layout(binding = 0) uniform mediump sampler2D pic;\n"
                                "layout(location = 0) out mediump vec4 o;\n"
                                "void main()\n"
                                "{\n"
                                "    vec4 t = texture(pic, uv);\n"
                                "    o = vec4(t.rgb * t.a, 1.0);\n"
                                "}\n";
static const char s_picVs[] =
    "#version 420 core\n"
    "out gl_PerVertex\n{\n    vec4 gl_Position;\n};\n"
    "layout(location = 0) out vec2 uv;\n"
    "void main()\n"
    "{\n"
    "    vec2 p = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));\n"
    "    uv = vec2(p.x, 1.0 - p.y);\n"
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";
static const char s_picFs[] = "#version 420 core\n"
                              "layout(location = 0) in vec2 uv;\n"
                              "layout(binding = 0) uniform sampler2D pic;\n"
                              "layout(location = 0) out vec4 o;\n"
                              "void main()\n"
                              "{\n"
                              "    vec4 t = texture(pic, uv);\n"
                              "    o = vec4(t.rgb * t.a, 1.0);\n"
                              "}\n";

static struct {
    GLuint vs, fs, ppo, vao, tex;
    uint32_t w, h, gen;
    bool have, failed, said;
    StartFade fade;
} s_pic;

static GLuint picProgram(GLenum type, const char *text, const char *name)
{
    const GLuint p = glf.CreateShaderProgramv(type, 1, &text);
    GLint linked = GL_FALSE;
    if (p) {
        glf.GetProgramiv(p, GL_LINK_STATUS, &linked);
    }
    if (!p || linked != GL_TRUE) {
        char log[512] = "";
        if (p) {
            glf.GetProgramInfoLog(p, (GLsizei)sizeof log, NULL, log);
            glf.DeleteProgram(p);
        }
        GL_LOG_DIRECT("start screen: the title letters' %s program did not build (%s); the "
                      "word ICO stays on this screen",
                      name, log[0] ? log : "no log");
        return 0;
    }
    return p;
}

static bool picBuild(void)
{
    if (s_pic.ppo || s_pic.failed) {
        return !s_pic.failed;
    }
    const bool es = gl_profile_es();
    s_pic.vs = picProgram(GL_VERTEX_SHADER, es ? s_picVsEs : s_picVs, "vertex");
    s_pic.fs = s_pic.vs ? picProgram(GL_FRAGMENT_SHADER, es ? s_picFsEs : s_picFs, "fragment") : 0u;
    if (!s_pic.vs || !s_pic.fs || !glf.BlendFuncSeparatei || !glf.Enablei) {
        if (s_pic.vs && s_pic.fs) {
            GL_LOG_DIRECT("start screen: no indexed blend on this context; the word ICO stays "
                          "on this screen");
        }
        pictureFree();
        s_pic.failed = true;
        return false;
    }
    glf.GenProgramPipelines(1, &s_pic.ppo);
    glf.UseProgramStages(s_pic.ppo, GL_VERTEX_SHADER_BIT, s_pic.vs);
    glf.UseProgramStages(s_pic.ppo, GL_FRAGMENT_SHADER_BIT, s_pic.fs);
    glf.GenVertexArrays(1, &s_pic.vao);
    return true;
}

/* the picture in force into the texture, at a new generation */
static bool picUpload(void)
{
    uint32_t gen = 0;
    const StartPicture *p = start_screen_picture(&gen);
    if (!p || !p->rgba || p->w == 0 || p->h == 0) {
        s_pic.have = false;
        return false;
    }
    if (s_pic.have && gen == s_pic.gen) {
        return true;
    }
    if (!picBuild()) {
        return false;
    }
    if (s_pic.tex) {
        glf.DeleteTextures(1, &s_pic.tex);
        s_pic.tex = 0;
    }
    glf.ActiveTexture(GL_TEXTURE0);
    glf.GenTextures(1, &s_pic.tex);
    glf.BindTexture(GL_TEXTURE_2D, s_pic.tex);
    glf.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, (GLsizei)p->w, (GLsizei)p->h);
    glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glf.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glf.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)p->w, (GLsizei)p->h, GL_RGBA,
                      GL_UNSIGNED_BYTE, p->rgba);
    glf.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glf.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glf.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glf.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glf.BindTexture(GL_TEXTURE_2D, 0);
    s_pic.w = p->w;
    s_pic.h = p->h;
    s_pic.gen = gen;
    s_pic.have = true;
    return true;
}

static double pictureWeight(uint64_t nowNs)
{
    const bool have = picUpload();
    return start_screen_fade(&s_pic.fade, have, s_pic.gen, nowNs);
}

static bool pictureDraw(const StartLayout *L, int wh, double weight)
{
    if (!s_pic.have || !s_pic.ppo) {
        return false;
    }
    const StartRectI r = start_screen_picture_rect(L, s_pic.w, s_pic.h);
    if (r.w <= 0 || r.h <= 0) {
        return false;
    }
    gl_cmd_backend_draw(); /* the shadowed raster state: OpenGL's defaults after this */
    glf.Disable(GL_SCISSOR_TEST);
    glf.Viewport(r.x, wh - r.y - r.h, r.w, r.h);
    glf.Enablei(GL_BLEND, 0);
    glf.BlendColor((GLfloat)weight, (GLfloat)weight, (GLfloat)weight, (GLfloat)weight);
    glf.BlendFuncSeparatei(0, GL_CONSTANT_COLOR, GL_ONE, GL_ZERO, GL_ONE);
    glf.ActiveTexture(GL_TEXTURE0);
    glf.BindTexture(GL_TEXTURE_2D, s_pic.tex);
    glf.BindSampler(0, 0);
    glf.BindProgramPipeline(s_pic.ppo);
    glf.BindVertexArray(s_pic.vao);
    glf.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glf.BindVertexArray(0);
    glf.BindProgramPipeline(0);
    glf.BindTexture(GL_TEXTURE_2D, 0);
    /* back to the defaults gl_cmd_backend_draw told the command code */
    glf.BlendFuncSeparatei(0, GL_ONE, GL_ZERO, GL_ONE, GL_ZERO);
    glf.BlendColor(0.0f, 0.0f, 0.0f, 0.0f);
    glf.Disablei(GL_BLEND, 0);
    glf.Enable(GL_SCISSOR_TEST); /* the device's state (gl_defaults) */
    if (!s_pic.said) {
        s_pic.said = true;
        GL_LOG_DIRECT("start screen: the title letters drawn (%ux%u at %dx%d, one textured quad "
                      "of its own two programs, not of the set)",
                      s_pic.w, s_pic.h, r.w, r.h);
    }
    return true;
}

static void pictureFree(void)
{
    if (s_pic.tex) {
        glf.DeleteTextures(1, &s_pic.tex);
    }
    if (s_pic.vao) {
        glf.DeleteVertexArrays(1, &s_pic.vao);
    }
    if (s_pic.ppo) {
        glf.DeleteProgramPipelines(1, &s_pic.ppo);
    }
    if (s_pic.vs) {
        glf.DeleteProgram(s_pic.vs);
    }
    if (s_pic.fs) {
        glf.DeleteProgram(s_pic.fs);
    }
    s_pic.tex = s_pic.vao = s_pic.ppo = s_pic.vs = s_pic.fs = 0;
    s_pic.have = false;
}
