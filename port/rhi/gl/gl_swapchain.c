/* gl_swapchain.c: the OpenGL backend's swapchain (gl_internal.h).
 *
 * The renderer draws its picture into the backbuffer, an RGBA8 texture at
 * the window's pixel size (rows from the top, as every texture of the
 * backend); rhi_present blits it to the window's framebuffer 0 upside down
 * (GL's default framebuffer has row 0 at the bottom) and swaps.  The swap
 * interval is the vsync: 1 (FIFO) or 0 (immediate); on Wayland 0 with vsync
 * on too, the port keeping to the display's rate (gl_swap_watch.h
 * gl_swap_whole_pictures).  Absent when the device is headless. */
#include "gl_internal.h"
#include "../rhi_patience.h"
#include "gl_swap_watch.h"
#include "gl_price.h" /* a release candidate's swap interval 0 with vsync on */
#include <stdlib.h>
#include <string.h>

static uint32_t s_resizeLines;
static void gl_swap_peek(int ww, int wh);
static void gl_swap_peek_end(void);
static void gl_swap_interval_note(int asked, bool took, bool always);
static void gl_swap_interval_watch(uint64_t now); /* at the file's end */
static void gl_swap_watch_begin(void);            /* at the file's end */

static void gl_swap_price_note(bool vsync, int asked); /* at the file's end */
static int gl_swap_asked(bool vsync);                  /* at the file's end */
static void gl_swap_whole_find(void);                  /* at the file's end */
static void gl_swap_whole_note(bool vsync);            /* at the file's end */

static void gl_swap_interval(bool vsync)
{
    /* a release candidate's price (gl_price.h ICO_RHI_GL_SWAP=0): interval 0
       with vsync on, the port's own pacing (rhi_present_mailbox) */
    const int asked = gl_swap_asked(vsync);
    const bool took = SDL_GL_SetSwapInterval(asked);
    if (!took) {
        static uint32_t s_failed;
        if (gl_log_rate(&s_failed)) {
            GL_LOG("swap interval %d not taken (%s)", asked, SDL_GetError());
        }
    }
    gl_swap_interval_note(asked, took, g_gl.swapchains <= 1u); /* a device's first: said */
    gl_swap_whole_note(vsync);
    gl_swap_price_note(vsync, asked);
}

bool gl_swapchain_create(uint32_t w, uint32_t h, bool vsync)
{
    if (!g_gl.window || w == 0 || h == 0) {
        return false;
    }
    gl_swapchain_destroy();
    g_gl.backbuffer = gl_register_backbuffer(w, h);
    if (!g_gl.backbuffer) {
        GL_LOG("no %ux%u backbuffer", w, h);
        return false;
    }
    g_gl.swapWidth = w;
    g_gl.swapHeight = h;
    g_gl.vsync = vsync;
    g_gl.surface = true;
    g_gl.hadSurface = true;
    g_gl.acquired = false;
    g_gl.swapchains++;
    gl_swap_whole_find(); /* before the interval asked */
    if (g_gl.swapchains == 1u) {
        gl_swap_watch_begin();
    }
    gl_swap_interval(vsync);
    if (gl_log_rate(&s_resizeLines)) {
        /* the interval asked, not the vsync setting: on Wayland and under the
           price's switch (ICO_RHI_GL_SWAP=0) it is 0 with vsync on */
        GL_LOG("swapchain %ux%u: an RGBA8 texture blitted to the window, swap interval %d", w, h,
               gl_swap_asked(vsync));
    }
    return true;
}

void gl_swapchain_destroy(void)
{
    gl_swap_peek_end(); /* the reads in flight logged */
    if (g_gl.backbuffer) {
        gl_release_backbuffer(g_gl.backbuffer);
    }
    g_gl.backbuffer = 0;
    g_gl.swapWidth = g_gl.swapHeight = 0;
    g_gl.surface = false;
    g_gl.acquired = false;
}

bool rhi_resize_swapchain(uint32_t width, uint32_t height, bool vsync)
{
    if (!g_gl.initialised || !g_gl.window || !g_gl.context) {
        return false;
    }
    if (width == 0 || height == 0) {
        return false; /* minimised: the caller retries on the next resize */
    }
    if (g_gl.surface && g_gl.backbuffer && width == g_gl.swapWidth && height == g_gl.swapHeight) {
        if (vsync != g_gl.vsync) {
            g_gl.vsync = vsync;
            gl_swap_interval(vsync);
        }
        return true;
    }
    rhi_wait_idle();
    return gl_swapchain_create(width, height, vsync);
}

RhiFormat rhi_swapchain_format(void)
{
    /* RGBA8: the backbuffer texture's format (and still after a release) */
    return g_gl.hadSurface ? RHI_FMT_RGBA8_UNORM : RHI_FMT_UNKNOWN;
}

bool rhi_swapchain_size(uint32_t *w, uint32_t *h)
{
    if (!g_gl.surface || !g_gl.backbuffer || !g_gl.swapWidth || !g_gl.swapHeight) {
        return false;
    }
    *w = g_gl.swapWidth;
    *h = g_gl.swapHeight;
    return true;
}

void rhi_surface_poll_restart(void)
{
    /* the present follows the window's size itself; nothing to poll */
}

/* rhi.h: the images are never turned here (the desktop's surfaces are not) */
uint32_t rhi_swapchain_rotation(void)
{
    return 0;
}

bool rhi_present_shown(void)
{
    return g_gl.presentShown;
}

/* the last rhi_present's SDL_GL_SwapWindow, timed apart from the blit before
   it (the one thread that holds the context presents) */
static uint64_t s_swapCallNs, s_swapBeforeNs;
static bool s_swapCalled;

/* rhi.h: the swap apart; no swapchain lock and no surface poll here */
bool rhi_present_split(RhiPresentSplit *out)
{
    memset(out, 0, sizeof(*out));
    out->callNs = s_swapCallNs;
    out->beforeNs = s_swapBeforeNs;
    out->called = s_swapCalled;
    out->logOnly = true;
    return s_swapCalled;
}

/* rhi.h: the acquire does not wait (FIFO's full queue is waited for in the
 * swap or in the next frame slot's fence, gl_device.c gl_wait_sync, by the
 * driver; on Wayland there is no such wait) */
bool rhi_wait_present_room(void)
{
    return false;
}

/* rhi.h: no wait before the present (this backend takes every call on one
 * thread: no submit thread, port/render/rd_submit_thread.h) */
bool rhi_wait_submitted(void)
{
    return false;
}

/* rhi.h: not known here (the GPU's end first stays off) */
int rhi_submitted_finished(uint64_t *value)
{
    (void)value;
    return -1;
}

/* rhi.h: no submission numbers here */
uint64_t rhi_last_submitted(void)
{
    return 0;
}

/* rhi.h: no such wait here (the GPU's end first stays off) */
int32_t rhi_wait_value_ns(uint64_t value, uint64_t *ns)
{
    (void)value;
    *ns = 0;
    return RHI_WAIT_NONE;
}

RhiTexture rhi_acquire_backbuffer(void)
{
    RhiTexture out = {0};
    g_gl.presentShown = false; /* until this frame's present shows it */
    if (!g_gl.surface || !g_gl.backbuffer) {
        return out;
    }
    g_gl.acquired = true;
    out.id = g_gl.backbuffer;
    return out;
}

const char *rhi_present_mode_name(void)
{
    if (!g_gl.surface) {
        return "none";
    }
    if (g_gl.vsync && g_gl.wholePictures) {
        return "mailbox"; /* interval 0 on purpose: whole pictures, the newest shown */
    }
    return gl_swap_asked(g_gl.vsync) ? "fifo" : "immediate"; /* the interval asked */
}

bool rhi_present_statistics(uint64_t *presentCount, uint64_t *presentRefresh, uint64_t *syncRefresh,
                            uint64_t *syncNs)
{
    (void)presentCount;
    (void)presentRefresh;
    (void)syncRefresh;
    (void)syncNs;
    return false; /* OpenGL has no count of the pictures shown */
}

/* The backbuffer into framebuffer 0, y flipped (and stretched to the
 * window's size if it has changed since the last resize), with the scissor
 * test off (a blit honours it); the scissor test is put back for the
 * command code.  Framebuffer 0 is left bound for read and draw, its read
 * buffer GL_BACK, through SDL_GL_SwapWindow: PC port: a capture hook (OBS's
 * game capture) reads the bound read framebuffer's GL_BACK at the swap, and
 * with the last pass's framebuffer still bound it captured that pass's
 * top-down texture (upside down).  Every pass begin and every copy binds the
 * framebuffer it uses (gl_cmd.c gl_fbo_get, gl_cmd_activate), so
 * nothing relies on the binding surviving the present. */
static void gl_blit_backbuffer(const GlTexture *t, int ww, int wh)
{
    const GLboolean scissor = glf.IsEnabled(GL_SCISSOR_TEST);
    glf.BindFramebuffer(GL_READ_FRAMEBUFFER, g_gl.scratchRead);
    glf.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->name, 0);
    glf.ReadBuffer(GL_COLOR_ATTACHMENT0);
    glf.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    gl_draw_back();
    if (scissor) {
        glf.Disable(GL_SCISSOR_TEST);
    }
    const bool same = (uint32_t)ww == t->width && (uint32_t)wh == t->height;
    glf.BlitFramebuffer(0, 0, (GLint)t->width, (GLint)t->height, 0, wh, ww, 0, GL_COLOR_BUFFER_BIT,
                        same ? GL_NEAREST : GL_LINEAR);
    if (scissor) {
        glf.Enable(GL_SCISSOR_TEST);
    }
    glf.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
    glf.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glf.ReadBuffer(GL_BACK);
}

void rhi_present(void)
{
    g_gl.presentShown = false;
    s_swapCalled = false;
    s_swapCallNs = s_swapBeforeNs = 0;
    if (!g_gl.surface || !g_gl.acquired || !g_gl.backbuffer || !g_gl.window) {
        return;
    }
    g_gl.acquired = false;
    RhiTexture h = {g_gl.backbuffer};
    const GlTexture *t = gl_get_texture(h);
    if (!t) {
        return;
    }
    int ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(g_gl.window, &ww, &wh);
    const uint64_t t0 = gl_now_ns();
    if (ww > 0 && wh > 0) {
        gl_blit_backbuffer(t, ww, wh);
        gl_swap_peek(ww, wh); /* a release candidate's switch: what goes to the swap */
    }
    gl_swap_note_begin();
    const uint64_t swap0 = gl_now_ns();
    s_swapBeforeNs = swap0 - t0;
    const bool swapped = SDL_GL_SwapWindow(g_gl.window);
    {
        const uint64_t now = gl_now_ns();
        s_swapCallNs = now - swap0;
        gl_swap_note_end(s_swapCallNs);
        s_swapCalled = true;
        rhi_patience_picture(now - g_gl.presentAtNs); /* the first: a long one */
        g_gl.presentAtNs = now;
    }
    g_gl.presentNs += gl_now_ns() - t0; /* RhiStats */
    g_gl.presents++;
    gl_upload_picture_end(); /* the uploads by form and texture, every 10 s */
    gl_calls_picture();      /* OpenGL ES's GL calls by class, every 10 s */
    if (gl_profile_es() && (g_gl.presents == 1u || g_gl.presents == 600u)) {
        gl_es_storage_read_test((uint32_t)g_gl.presents); /* gl_es_read.c */
        gl_es_record_copy_test((uint32_t)g_gl.presents);
    }
    if (swapped) {
        gl_swap_interval_watch(g_gl.presentAtNs);
    } else {
        static uint32_t s_failed;
        if (gl_log_rate(&s_failed)) {
            GL_LOG("SDL_GL_SwapWindow failed (%s; %u so far)", SDL_GetError(), s_failed);
        }
    }
    const SDL_WindowFlags flags = SDL_GetWindowFlags(g_gl.window);
    g_gl.presentShown =
        swapped && ww > 0 && wh > 0 && !(flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN));
    gl_check("rhi_present");
    /* GL has no out-of-date result: follow the window's size here, as the
     * Vulkan backend does on VK_ERROR_OUT_OF_DATE_KHR */
    if (ww > 0 && wh > 0 && ((uint32_t)ww != g_gl.swapWidth || (uint32_t)wh != g_gl.swapHeight)) {
        rhi_resize_swapchain((uint32_t)ww, (uint32_t)wh, g_gl.vsync);
    }
}

/* rhi.h's window-loss protocol.  Release: the GPU idle, the backbuffer
 * gone, presents do nothing; the context and every object stay.
 * Recreate: the same context made current on the window (the one given, or
 * the one rhi_init had), so nothing made on it is lost, and a backbuffer
 * at the window's size with the last vsync. */
void rhi_release_surface(void)
{
    if (!g_gl.initialised || !g_gl.surface) {
        return;
    }
    rhi_wait_idle();
    gl_swapchain_destroy();
    GL_LOG("surface released");
}

bool rhi_recreate_surface(void *window)
{
    if (!g_gl.initialised || !g_gl.context) {
        return false;
    }
    SDL_Window *w = window ? (SDL_Window *)window : g_gl.window;
    if (!w) {
        return false; /* headless */
    }
    if (g_gl.surface) {
        rhi_release_surface();
    }
    if (!(SDL_GetWindowFlags(w) & SDL_WINDOW_OPENGL)) {
        GL_LOG("recreate: the window was made without SDL_WINDOW_OPENGL");
        return false;
    }
    /* current again on every recreate, the same window too: on Android the
       window's surface was destroyed under the context (the app in the
       background) and EGL binds the new one only at this call */
    if (!SDL_GL_MakeCurrent(w, g_gl.context)) {
        const char *err = SDL_GetError();
        /* EGL's answer for a context the system took while the app was in
           the background (SDL's error names the EGL error): the device is
           lost and the window's loss path takes it (nothing brings it
           back); any other refusal is the surface's, tried again later */
        if (err != NULL && strstr(err, "EGL_CONTEXT_LOST") != NULL) {
            GL_LOG_DIRECT("recreate: the OpenGL%s context was lost while the window had no "
                          "surface (%s): the device is lost",
                          gl_profile_es() ? " ES" : "", err);
            g_gl.lost = true;
            return false;
        }
        GL_LOG("recreate: the context is not current on the window (%s)", err != NULL ? err : "");
        return false;
    }
    if (!glf.GetString(GL_VERSION)) {
        /* a context that answers nothing is gone (EGL_CONTEXT_LOST): the
           device is lost, as a GL_CONTEXT_LOST error would say */
        GL_LOG_DIRECT("recreate: the OpenGL%s context answers no glGetString (0x%04x): the device "
                      "is lost",
                      gl_profile_es() ? " ES" : "", (unsigned)glf.GetError());
        g_gl.lost = true;
        return false;
    }
    g_gl.window = w;
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(w, &pw, &ph);
    if (pw <= 0 || ph <= 0) {
        return false; /* no size yet: the caller tries again later */
    }
    return gl_swapchain_create((uint32_t)pw, (uint32_t)ph, g_gl.vsync);
}

/* gl_internal.h gl_draw_back */
void gl_draw_back(void)
{
    if (gl_profile_es()) {
        const GLenum back = GL_BACK; /* OpenGL ES has glDrawBuffers only */
        glf.DrawBuffers(1, &back);
    } else {
        glf.DrawBuffer(GL_BACK);
    }
}

/* ------------------------------------------------------------ the swap peek
 * ICO_RHI_GL_SWAP_PEEK=N[,P] (a release candidate's switch; no config key):
 * windows of N consecutive presents (1 to 300), the first P seconds after
 * the backend's first present and every P seconds after it (5 to 600,
 * 30 when not given; 0: one window from the first present).  Each present of a window reads what goes to the
 * swap: framebuffer 0 after the backbuffer's blit, just before
 * SDL_GL_SwapWindow, scaled by a quarter on each axis into a texture
 * (glBlitFramebuffer, linear) and read into a pixel buffer behind a fence;
 * a later present maps it once its fence has passed (no wait) and logs
 * the picture as 64 x 36 cells, each the mean of its pixels, top row
 * first: "rhi_gl: swap peek: present 1234 (window 2, 5 of 60, 33.4 ms
 * after the present before): mean 82,75,61; luma from the present before
 * 3.2, from the one before it 6.1 (the mean over the cells); the same
 * picture as the present before: no; 64x36 luma: 4a4b.../..." (two hex
 * digits a cell, rows apart by "/").  Two pictures shown in turn read as a
 * step from the present before well above the step from two before; a
 * steady pan the other way round.  At most 4 reads in flight; a present
 * with none free is not read and counted. */
#define GL_PEEK_RING 4
#define GL_PEEK_GX 64
#define GL_PEEK_GY 36

typedef struct GlPeekRead {
    GLuint pbo;
    GLsync sync;
    bool busy;
    uint64_t present;
    uint32_t window, index;
    double ms;
    uint32_t w, h;
} GlPeekRead;

static struct {
    int parsed;
    uint32_t n, period;
    uint64_t start, next;
    uint32_t left, window, index, missed;
    RhiTexture tex;
    uint32_t tw, th;
    GlPeekRead ring[GL_PEEK_RING];
    uint32_t head, tail;
    uint64_t lastNs;
    uint8_t prev[2][GL_PEEK_GX * GL_PEEK_GY];
    int have;
} s_pk;

static void gl_peek_parse(void)
{
    s_pk.parsed = 1;
    const char *e = getenv("ICO_RHI_GL_SWAP_PEEK");
    if (!e || !e[0]) {
        return;
    }
    char *end = NULL;
    const long n = strtol(e, &end, 10);
    long per = 30;
    if (end && *end == ',') {
        per = strtol(end + 1, &end, 10);
    }
    if (n < 1 || n > 300 || (per != 0 && (per < 5 || per > 600)) || (end && *end)) {
        GL_LOG("swap peek: ICO_RHI_GL_SWAP_PEEK=%s not taken (N[,P]: N 1 to 300 presents, P 5 "
               "to 600 seconds or 0)",
               e);
        return;
    }
    s_pk.n = (uint32_t)n;
    s_pk.period = (uint32_t)per;
    s_pk.parsed = 2;
    if (s_pk.period) {
        GL_LOG("swap peek: on (ICO_RHI_GL_SWAP_PEEK=%s): %u consecutive presents read from "
               "framebuffer 0 just before the swap, every %u s from %u s after the first present, "
               "each logged as 64x36 cells",
               e, s_pk.n, s_pk.period, s_pk.period);
    } else {
        GL_LOG("swap peek: on (ICO_RHI_GL_SWAP_PEEK=%s): the first %u presents read from "
               "framebuffer 0 just before the swap, each logged as 64x36 cells",
               e, s_pk.n);
    }
}

/* the read's pixels (rows from the bottom, tw x th RGBA) as 64 x 36 cells
   top row first, logged */
static void gl_peek_say(const GlPeekRead *r, const uint8_t *px)
{
    /* each cell the mean of the pixels under it (at least one: a read
       smaller than the cells repeats pixels) */
    static uint32_t sum[GL_PEEK_GX * GL_PEEK_GY][4];
    memset(sum, 0, sizeof(sum));
    for (uint32_t cy = 0; cy < GL_PEEK_GY; cy++) {
        uint32_t y0 = cy * r->h / GL_PEEK_GY, y1 = (cy + 1u) * r->h / GL_PEEK_GY;
        y1 = y1 > y0 ? y1 : y0 + 1u;
        for (uint32_t cx = 0; cx < GL_PEEK_GX; cx++) {
            uint32_t x0 = cx * r->w / GL_PEEK_GX, x1 = (cx + 1u) * r->w / GL_PEEK_GX;
            x1 = x1 > x0 ? x1 : x0 + 1u;
            uint32_t *c = sum[cy * GL_PEEK_GX + cx];
            for (uint32_t y = y0; y < y1 && y < r->h; y++) {
                const uint8_t *row =
                    px + (size_t)(r->h - 1u - y) * r->w * 4u; /* row 0 at the bottom */
                for (uint32_t x = x0; x < x1 && x < r->w; x++) {
                    c[0] += row[x * 4u];
                    c[1] += row[x * 4u + 1u];
                    c[2] += row[x * 4u + 2u];
                    c[3]++;
                }
            }
        }
    }
    uint8_t luma[GL_PEEK_GX * GL_PEEK_GY];
    double mean[3] = {0.0, 0.0, 0.0}, d1 = 0.0, d2 = 0.0;
    int same = 1;
    static char hex[GL_PEEK_GX * GL_PEEK_GY * 2 + GL_PEEK_GY + 1];
    size_t o = 0;
    for (int i = 0; i < GL_PEEK_GX * GL_PEEK_GY; i++) {
        const uint32_t k = sum[i][3] ? sum[i][3] : 1u;
        const uint32_t rr = sum[i][0] / k, gg = sum[i][1] / k, bb = sum[i][2] / k;
        mean[0] += rr;
        mean[1] += gg;
        mean[2] += bb;
        luma[i] = (uint8_t)((rr * 77u + gg * 150u + bb * 29u) >> 8);
        if (s_pk.have >= 1) {
            d1 += abs((int)luma[i] - (int)s_pk.prev[0][i]);
            same &= luma[i] == s_pk.prev[0][i];
        }
        if (s_pk.have >= 2) {
            d2 += abs((int)luma[i] - (int)s_pk.prev[1][i]);
        }
        if (i > 0 && i % GL_PEEK_GX == 0) {
            hex[o++] = '/';
        }
        static const char kHex[] = "0123456789abcdef";
        hex[o++] = kHex[luma[i] >> 4];
        hex[o++] = kHex[luma[i] & 15u];
    }
    hex[o] = '\0';
    const double cells = GL_PEEK_GX * GL_PEEK_GY;
    char steps[160];
    if (s_pk.have >= 2) {
        snprintf(steps, sizeof(steps), "from the present before %.1f, from the one before it %.1f",
                 d1 / cells, d2 / cells);
    } else if (s_pk.have == 1) {
        snprintf(steps, sizeof(steps), "from the present before %.1f, from the one before it -",
                 d1 / cells);
    } else {
        snprintf(steps, sizeof(steps), "from the present before -, from the one before it -");
    }
    GL_LOG("swap peek: present %llu (window %u, %u of %u, %.1f ms after the present before): mean "
           "%.0f,%.0f,%.0f; luma %s (the mean over the cells); the same picture as the present "
           "before: %s; 64x36 luma: %s",
           (unsigned long long)r->present, r->window, r->index, s_pk.n, r->ms, mean[0] / cells,
           mean[1] / cells, mean[2] / cells, steps, s_pk.have >= 1 ? (same ? "yes" : "no") : "-",
           hex);
    memcpy(s_pk.prev[1], s_pk.prev[0], sizeof(s_pk.prev[0]));
    memcpy(s_pk.prev[0], luma, sizeof(luma));
    s_pk.have = s_pk.have < 2 ? s_pk.have + 1 : 2;
}

/* the reads whose fences have passed, oldest first (no wait) */
static void gl_peek_poll(void)
{
    while (s_pk.head != s_pk.tail) {
        GlPeekRead *r = &s_pk.ring[s_pk.head % GL_PEEK_RING];
        const GLenum st = glf.ClientWaitSync(r->sync, 0, 0);
        if (st != GL_ALREADY_SIGNALED && st != GL_CONDITION_SATISFIED) {
            return;
        }
        glf.DeleteSync(r->sync);
        r->sync = 0;
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, r->pbo);
        const void *m = glf.MapBufferRange(GL_PIXEL_PACK_BUFFER, 0,
                                           (GLsizeiptr)((size_t)r->w * r->h * 4u), GL_MAP_READ_BIT);
        if (m) {
            gl_peek_say(r, (const uint8_t *)m);
            glf.UnmapBuffer(GL_PIXEL_PACK_BUFFER);
        } else {
            GL_LOG("swap peek: present %llu: its pixel buffer was not mapped",
                   (unsigned long long)r->present);
            s_pk.have = 0;
        }
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        r->busy = false;
        s_pk.head++;
    }
}

static void gl_swap_peek(int ww, int wh)
{
    if (s_pk.parsed == 0) {
        gl_peek_parse();
    }
    if (s_pk.parsed != 2) {
        return;
    }
    const uint64_t now = gl_now_ns();
    const double ms = s_pk.lastNs ? (double)(now - s_pk.lastNs) / 1e6 : 0.0;
    s_pk.lastNs = now;
    if (!s_pk.start) {
        s_pk.start = now;
        s_pk.next = now + (uint64_t)s_pk.period * 1000000000ull;
    }
    gl_peek_poll();
    if (s_pk.left == 0 && now >= s_pk.next) {
        s_pk.left = s_pk.n;
        s_pk.window++;
        s_pk.index = 0;
        s_pk.next = s_pk.period ? s_pk.next + (uint64_t)s_pk.period * 1000000000ull : UINT64_MAX;
        s_pk.have = 0;
        if (s_pk.missed) {
            GL_LOG("swap peek: %u presents of the window before not read (the reads in flight "
                   "full)",
                   s_pk.missed);
            s_pk.missed = 0;
        }
    }
    if (s_pk.left == 0) {
        return;
    }
    s_pk.left--;
    s_pk.index++;
    if (s_pk.tail - s_pk.head >= GL_PEEK_RING) {
        s_pk.missed++;
        s_pk.have = 0; /* the steps would skip a present */
        return;
    }
    const uint32_t tw = ((uint32_t)ww + 3u) / 4u, th = ((uint32_t)wh + 3u) / 4u;
    if (!s_pk.tex.id || s_pk.tw != tw || s_pk.th != th) {
        if (s_pk.tex.id) {
            rhi_destroy_texture(s_pk.tex);
        }
        s_pk.tex = rhi_create_texture(&(RhiTextureDesc){tw, th, 1, RHI_FMT_RGBA8_UNORM,
                                                        RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC,
                                                        "gl swap peek", 1});
        s_pk.tw = tw;
        s_pk.th = th;
    }
    const GlTexture *t = gl_get_texture(s_pk.tex);
    GlPeekRead *r = &s_pk.ring[s_pk.tail % GL_PEEK_RING];
    if (!t) {
        return;
    }
    if (!r->pbo || r->w != tw || r->h != th) {
        if (!r->pbo) {
            glf.GenBuffers(1, &r->pbo);
        }
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, r->pbo);
        glf.BufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr)((size_t)tw * th * 4u), NULL,
                       GL_STREAM_READ);
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    }
    const GLboolean scissor = glf.IsEnabled(GL_SCISSOR_TEST);
    if (scissor) {
        glf.Disable(GL_SCISSOR_TEST);
    }
    /* framebuffer 0 (bound for read, its read buffer GL_BACK) into the texture */
    glf.BindFramebuffer(GL_DRAW_FRAMEBUFFER, g_gl.scratchDraw);
    glf.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->name, 0);
    glf.BlitFramebuffer(0, 0, ww, wh, 0, 0, (GLint)tw, (GLint)th, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glf.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
    /* the texture into the pixel buffer */
    glf.BindFramebuffer(GL_READ_FRAMEBUFFER, g_gl.scratchRead);
    glf.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->name, 0);
    glf.ReadBuffer(GL_COLOR_ATTACHMENT0);
    glf.BindBuffer(GL_PIXEL_PACK_BUFFER, r->pbo);
    glf.ReadPixels(0, 0, (GLsizei)tw, (GLsizei)th, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glf.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glf.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
    r->sync = glf.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    r->busy = r->sync != 0;
    r->present = g_gl.presents + 1u;
    r->window = s_pk.window;
    r->index = s_pk.index;
    r->ms = ms;
    r->w = tw;
    r->h = th;
    if (r->busy) {
        s_pk.tail++;
    }
    /* framebuffer 0 bound for read and draw again, as the swap wants it */
    glf.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glf.ReadBuffer(GL_BACK);
    glf.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    gl_draw_back();
    if (scissor) {
        glf.Enable(GL_SCISSOR_TEST);
    }
    gl_check("the swap peek (ICO_RHI_GL_SWAP_PEEK)");
}

/* the reads still in flight at the surface's end: waited for (at most
   100 ms each) and logged */
static void gl_swap_peek_end(void)
{
    while (s_pk.head != s_pk.tail) {
        GlPeekRead *r = &s_pk.ring[s_pk.head % GL_PEEK_RING];
        (void)glf.ClientWaitSync(r->sync, GL_SYNC_FLUSH_COMMANDS_BIT, 100000000ull);
        gl_peek_poll();
        if (s_pk.head != s_pk.tail && &s_pk.ring[s_pk.head % GL_PEEK_RING] == r && r->busy) {
            break; /* not done in 100 ms: left */
        }
    }
    for (int i = 0; i < GL_PEEK_RING; i++) {
        GlPeekRead *r = &s_pk.ring[i];
        if (r->sync) {
            glf.DeleteSync(r->sync);
            r->sync = 0;
        }
        if (r->pbo) {
            glf.DeleteBuffers(1, &r->pbo);
            r->pbo = 0;
        }
        r->busy = false;
        r->w = r->h = 0;
    }
    s_pk.head = s_pk.tail = 0;
    if (s_pk.tex.id) {
        rhi_destroy_texture(s_pk.tex);
        s_pk.tex.id = 0;
    }
}

/* the interval SDL reports for the current context's window, GL_SWAP_UNREAD
   where it cannot say (SDL's -1 is adaptive vsync).  GLX and WGL ask the
   driver; EGL has no such question and SDL answers with the last interval
   set, its own 0 at every context it makes included */
static int gl_swap_interval_read(void)
{
    int now = 0;
    return SDL_GL_GetSwapInterval(&now) ? now : GL_SWAP_UNREAD;
}

/* an interval read, for a line */
static const char *gl_swap_interval_words(int read, char *out, size_t size)
{
    if (read == GL_SWAP_UNREAD) {
        snprintf(out, size, "not read (%s)", SDL_GetError());
    } else {
        snprintf(out, size, "%d", read);
    }
    return out;
}

/* The swap interval in force after each change asked (SDL_GL_GetSwapInterval
   after SDL_GL_SetSwapInterval): a line at a device's first swapchain
   (always), then when the interval asked, SDL's answer or the interval read
   differ from the last line's, so a swapchain made again at the same
   interval says nothing more (the EGL config's range is the window's start
   line, window_gles.c) */
static struct {
    bool logged, took;
    int asked, inForce;
} s_swapNote;

static void gl_swap_interval_note(int asked, bool took, bool always)
{
    const int now = gl_swap_interval_read();
    if (!always && s_swapNote.logged && s_swapNote.asked == asked && s_swapNote.took == took &&
        s_swapNote.inForce == now) {
        return;
    }
    s_swapNote.logged = true;
    s_swapNote.asked = asked;
    s_swapNote.took = took;
    s_swapNote.inForce = now;
    char words[160];
    GL_LOG("swap interval %d asked: %s; the interval in force %s", asked,
           took ? "taken" : "not taken", gl_swap_interval_words(now, words, sizeof(words)));
}

/* gl_internal.h: PC port, issue 243: vsync was on and the game ran above the
   display's rate.  SDL 3.4 sets the swap interval to 0 with every context it
   makes through EGL (SDL_egl.c SDL_EGL_CreateContext), one interval for all
   its contexts and windows, and the compile thread's context comes after the
   swapchain; on Wayland SDL waits for the display itself by that number.
   SDL's GLX and WGL code sets none with a context: the same one is asked
   for again there.  On Wayland the interval asked is 0 since then
   (gl_swap_whole_pictures) and this finds SDL's own 0 in place */
void gl_swap_interval_again(const char *after)
{
    if (!g_gl.surface || SDL_GL_GetCurrentContext() != g_gl.context) {
        return; /* no swapchain yet: its creation asks */
    }
    const int asked = gl_swap_asked(g_gl.vsync);
    char was[160], now[160];
    gl_swap_interval_words(gl_swap_interval_read(), was, sizeof(was));
    const bool took = SDL_GL_SetSwapInterval(asked);
    gl_swap_interval_words(gl_swap_interval_read(), now, sizeof(now));
    GL_LOG("swap interval %d asked again after %s (it read %s): %s; the interval in force %s",
           asked, after, was, took ? "taken" : "not taken", now);
}

/* on the thread that presents, after a swap that succeeded: the interval's
   check in play (gl_swap_watch.h).  The period: 10 s, or the tests'
   ICO_GL_FAKE_CALLS_MS, as the GL calls' line */
static GlSwapWatch s_swapWatch;

static bool gl_swap_watch_set(int interval)
{
    return SDL_GL_SetSwapInterval(interval);
}

static void gl_swap_interval_watch(uint64_t now)
{
    static const GlSwapWatchOps kOps = {gl_swap_interval_read, gl_swap_watch_set};
    char line[256];
    if (gl_swap_watch(&s_swapWatch, now, gl_swap_asked(g_gl.vsync), &kOps, line, sizeof(line))) {
        GL_LOG("%s", line);
    }
}

static bool s_wholeSaid; /* gl_swap_whole_note's line, once a device */

/* a device's first swapchain: its check in play starts over */
static void gl_swap_watch_begin(void)
{
    s_wholeSaid = false;
    const char *e = getenv("ICO_GL_FAKE_CALLS_MS");
    memset(&s_swapWatch, 0, sizeof(s_swapWatch));
    s_swapWatch.everyNs =
        e && e[0] && atoi(e) >= 0 ? (uint64_t)atoi(e) * 1000000ull : GL_SWAP_WATCH_NS;
}

/* ICO_RHI_GL_SWAP=0 (gl_price.h): once, with the interval the driver took
   (SDL_GL_GetSwapInterval after the ask) */
static void gl_swap_price_note(bool vsync, int asked)
{
#if !(defined(ICO_RC_TOOLS) && ICO_RC_TOOLS)
    (void)vsync;
    (void)asked; /* a release candidate's price alone (gl_price.h) */
#else
    static bool s_said;
    if (s_said || !vsync || !gl_price_swap_zero()) {
        return;
    }
    s_said = true;
    int now = 0;
    if (SDL_GL_GetSwapInterval(&now)) {
        GL_LOG("ICO_RHI_GL_SWAP=0: swap interval %d asked with vsync on in the settings, the "
               "port's own pacing (presents reported as mailbox, the fence waits not the "
               "display's); the interval the driver took %d",
               asked, now);
    } else {
        GL_LOG("ICO_RHI_GL_SWAP=0: swap interval %d asked with vsync on in the settings, the "
               "port's own pacing (presents reported as mailbox, the fence waits not the "
               "display's); the interval the driver took not read (%s)",
               asked, SDL_GetError());
    }
#endif
}

/* the window system's own rule, by SDL's video driver (the tests'
   ICO_GL_FAKE_VIDEO_DRIVER names another: no Wayland desktop there) */
static void gl_swap_whole_find(void)
{
    const char *fake = getenv("ICO_GL_FAKE_VIDEO_DRIVER");
    g_gl.wholePictures =
        gl_swap_whole_pictures(fake && fake[0] ? fake : SDL_GetCurrentVideoDriver());
}

/* why vsync on asks 0 there: once a device, at its first swapchain with vsync on */
static void gl_swap_whole_note(bool vsync)
{
    if (s_wholeSaid || !vsync || !g_gl.wholePictures) {
        return;
    }
    s_wholeSaid = true;
    GL_LOG("vsync on under Wayland: swap interval 0 asked on purpose: the desktop shows whole "
           "pictures at any interval (no tearing), and with 1 SDL holds every swap until the "
           "desktop asks for the next picture; the game keeps to the display's rate itself "
           "(present mode mailbox)");
}

bool gl_swap_unwaited(void)
{
    return g_gl.vsync && (g_gl.wholePictures || gl_price_swap_zero());
}

/* the interval asked: vsync, or 0 on Wayland and under the price's switch
   (gl_price.h) */
static int gl_swap_asked(bool vsync)
{
    return vsync && !g_gl.wholePictures && !gl_price_swap_zero() ? 1 : 0;
}
