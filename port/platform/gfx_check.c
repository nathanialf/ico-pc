/*
 * port/platform/gfx_check.c: see gfx_check.h.
 */
#include "gfx_check.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "end_watch.h"
#include "gfx_fill.h"
#include "gles_library.h"
#include "rd.h"
#include "rd_ratecard.h"
#include "rhi.h"
#include "rhi_start_note.h"

#define DG_WIN_W 640
#define DG_WIN_H 480
#define DG_BARE_PICTURES ICO_GFX_CHECK_PICTURES
#define DG_RD_PICTURES 10

static double ms_since(Uint64 t0)
{
    return (double)(SDL_GetTicksNS() - t0) / 1e6;
}

/* the protocol's two lines (port/diagnose/dg_child.h) */
static void out_stage(const char *name, double limitS)
{
    printf("@@stage %s %.0f\n", name, limitS);
    fflush(stdout);
}

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
static void out_kv(const char *key, const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    /* one line: a newline in a value (a driver's message) becomes a space */
    for (char *p = buf; *p != '\0'; p++) {
        if (*p == '\n' || *p == '\r') {
            *p = ' ';
        }
    }
    printf("@@ %s %s\n", key, buf);
    fflush(stdout);
}

static int cmp_d(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static double median(double *v, int n)
{
    if (n <= 0) {
        return 0.0;
    }
    qsort(v, (size_t)n, sizeof v[0], cmp_d);
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

/* the window as the game makes it for the API (window_host.c window_create) */
static SDL_Window *make_window(const char *video, const char *api, const char *given, int hidden)
{
    SDL_WindowFlags flags =
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (hidden ? SDL_WINDOW_HIDDEN : 0);
    char title[96];
    if (strcmp(api, "vulkan") == 0) {
        flags |= SDL_WINDOW_VULKAN;
    } else {
        const bool es = strcmp(api, "opengles") == 0;
        flags |= SDL_WINDOW_OPENGL;
        SDL_GL_ResetAttributes();
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, es ? 3 : 4);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, es ? 2 : 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                            es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
        SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
        SDL_GL_SetAttribute(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, 0);
        if (es) {
            /* X11: EGL and the system's OpenGL ES library (window_gles.c),
               and the library SDL takes its entry points from where its
               own is not installed (gles_library.h) */
            const char *lib = ico_gles_library_system();
            SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, "1");
            if (ico_gles_library_needs_hint(lib)) {
                SDL_SetHint(SDL_HINT_OPENGL_LIBRARY, lib);
                out_kv("gles_library", "%s (SDL's own, libGLESv2.so.2, does not load)", lib);
            }
        } else {
            SDL_ResetHint(SDL_HINT_OPENGL_ES_DRIVER);
            SDL_ResetHint(SDL_HINT_OPENGL_LIBRARY);
        }
    }
    if (given != NULL) {
        snprintf(title, sizeof title, "%s", given);
    } else {
        snprintf(title, sizeof title, "ICO PC diagnostic: %s, %s", video, api);
    }
    return SDL_CreateWindow(title, DG_WIN_W, DG_WIN_H, flags);
}

static void pump(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {}
}

/* five pictures cleared and presented through the backend alone
   (rhi_vk_swapchain_test.c's frame, without the read-back) */
static int bare_pictures(SDL_Window *win, double *medMs, int black)
{
    double ms[DG_BARE_PICTURES];
    int shown = 0;
    for (int i = 0; i < DG_BARE_PICTURES; i++) {
        int pw = 0, ph = 0;
        const Uint64 t0 = SDL_GetTicksNS();
        pump();
        SDL_GetWindowSizeInPixels(win, &pw, &ph);
        rhi_wait_frame();
        RhiTexture bb = rhi_acquire_backbuffer();
        if (bb.id == 0) {
            out_kv("present_fail", "picture %d: no image from the swapchain", i);
            return -1;
        }
        RhiCommandList cl = rhi_begin_commands();
        RhiTextureBarrier b0 = {bb, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET};
        rhi_cmd_barrier(cl, &b0, 1);
        RhiRenderPassDesc rp;
        memset(&rp, 0, sizeof rp);
        rp.color[0].texture = bb;
        rp.color[0].load = RHI_LOAD_CLEAR;
        /* the diagnostic's pictures are tinted to tell them apart on screen;
           the game's check shows black, as its start does */
        rp.color[0].clear[0] = black ? 0.0f : 0.10f + 0.15f * (float)i;
        rp.color[0].clear[1] = black ? 0.0f : 0.20f;
        rp.color[0].clear[2] = black ? 0.0f : 0.35f;
        rp.color[0].clear[3] = 1.0f;
        rp.color[0].store = RHI_STORE_STORE;
        rp.colorCount = 1;
        rp.width = (uint32_t)(pw > 0 ? pw : DG_WIN_W);
        rp.height = (uint32_t)(ph > 0 ? ph : DG_WIN_H);
        rhi_cmd_begin_render_pass(cl, &rp);
        rhi_cmd_end_render_pass(cl);
        RhiTextureBarrier b1 = {bb, RHI_STATE_RENDER_TARGET, RHI_STATE_PRESENT};
        rhi_cmd_barrier(cl, &b1, 1);
        rhi_submit(cl);
        rhi_present();
        shown += rhi_present_shown() ? 1 : 0;
        if (rhi_device_lost()) {
            out_kv("present_fail", "picture %d: the device was lost", i);
            return -1;
        }
        ms[i] = ms_since(t0);
    }
    rhi_wait_idle();
    *medMs = median(ms, DG_BARE_PICTURES);
    out_kv("present_shown", "%d of %d", shown, DG_BARE_PICTURES);
    return 0;
}

static void say_adapters(void)
{
    RhiAdapterInfo ad[RHI_MAX_ADAPTERS];
    const uint32_t n = rhi_adapter_list(ad, RHI_MAX_ADAPTERS);
    for (uint32_t i = 0; i < n && i < RHI_MAX_ADAPTERS; i++) {
        out_kv("adapter", "%u: %s; %s%s%s%s; score %d%s%s", i, ad[i].name,
               ad[i].suitable ? "suitable" : "unsuitable", ad[i].software ? ", software" : "",
               ad[i].current ? ", in use" : "", ad[i].automatic ? ", the automatic pick" : "",
               ad[i].score, ad[i].why != NULL ? "; why: " : "", ad[i].why != NULL ? ad[i].why : "");
    }
    out_kv("adapters", "%u", n);
}

static void say_card(void)
{
    RdRateCard c;

    static const struct {
        int item;
        const char *key;
    } keys[] = {{RD_RC_SHADE, "rc_shade"},       {RD_RC_SHADE_TEXA, "rc_texa"},
                {RD_RC_HIDDEN, "rc_hidden"},     {RD_RC_VERTEX, "rc_vertex"},
                {RD_RC_TRIANGLE, "rc_triangle"}, {RD_RC_PASS, "rc_pass"},
                {RD_RC_BLEND, "rc_blend"}};

    if (!rd_rate_card_get(&c) || !c.have) {
        out_kv("rc", "none (its lines above say why)");
        return;
    }
    out_kv("rc", "SCENE %ux%u texels, %.1f ms in all", (unsigned)c.tw, (unsigned)c.th, c.totalMs);
    for (size_t k = 0; k < sizeof keys / sizeof keys[0]; k++) {
        const RdRcItem *it = &c.item[keys[k].item];
        if (it->u.ok) {
            out_kv(keys[k].key, "%.3f %s (%s)", it->u.med, it->unit, it->label);
        } else {
            out_kv(keys[k].key, "not measured (%s): %s", it->u.why, it->label);
        }
    }
    /* a full SCENE layer of each pixel kind: the unit times the texels */
    const double texels = (double)c.tw * (double)c.th;
    if (c.item[RD_RC_SHADE].u.ok) {
        out_kv("layer_shade_ms", "%.2f", c.item[RD_RC_SHADE].u.med * texels / 1e6);
    }
    if (c.item[RD_RC_SHADE_TEXA].u.ok) {
        out_kv("layer_texa_ms", "%.2f", c.item[RD_RC_SHADE_TEXA].u.med * texels / 1e6);
    }
}

int ico_gfx_check(const char *video, const char *api, const char *title, IcoGfxCheckMode mode)
{
    SDL_Window *win;
    Uint64 t0;
    double bareMs = 0.0;

    /* the game's own end words for a signal or an exit() from a library */
    end_watch_install(-1, NULL, NULL);
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    out_kv("combo", "%s %s", video, api);

    out_stage("video", 20);
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, video, SDL_HINT_OVERRIDE);
    t0 = SDL_GetTicksNS();
    end_watch_sdl_before();
    const bool up = SDL_InitSubSystem(SDL_INIT_VIDEO);
    end_watch_sdl_after();
    if (!up) {
        out_kv("fail", "video: SDL's %s video driver did not start: %s", video, SDL_GetError());
        return 2;
    }
    out_kv("video_ms", "%.1f", ms_since(t0));
    out_kv("video_driver", "%s", SDL_GetCurrentVideoDriver());
    out_kv("step", "video");
    if (mode == ICO_GFX_CHECK_VIDEO) {
        out_kv("step", "measured");
        SDL_Quit();
        return 0;
    }
    {
        const SDL_DisplayID d = SDL_GetPrimaryDisplay();
        const SDL_DisplayMode *m = d != 0 ? SDL_GetCurrentDisplayMode(d) : NULL;
        if (m != NULL) {
            out_kv("display", "%dx%d at %.2f Hz, scale %.2f (%s)", m->w, m->h,
                   (double)m->refresh_rate, (double)SDL_GetDisplayContentScale(d),
                   SDL_GetDisplayName(d) != NULL ? SDL_GetDisplayName(d) : "no name");
        }
    }

    if (!rhi_create_backend(api)) {
        out_kv("fail", "device: %s is not in this build", api);
        SDL_Quit();
        return 3;
    }
    out_stage("window", 20);
    t0 = SDL_GetTicksNS();
    win = make_window(video, api, title, mode == ICO_GFX_CHECK_FILL);
    if (win == NULL) {
        out_kv("fail", "window: %s", SDL_GetError());
        SDL_Quit();
        return 4;
    }
    pump();
    out_kv("window_ms", "%.1f", ms_since(t0));
    out_kv("step", "window");

    /* OpenGL and OpenGL ES: the fill test by the clock, in a context of its
       own before the backend's (gfx_fill.h); a test that cannot run is a
       line, not the check's end */
    if (strcmp(api, "vulkan") != 0) {
        IcoGfxFill fill;
        char why[320];
        out_stage("fill", 60);
        if (ico_gfx_fill(win, strcmp(api, "opengles") == 0, &fill, why, sizeof why) == 0) {
            out_kv("fill_ms", "%.2f", fill.fillMs);
            out_kv("fill_layers_ms", "%.2f", fill.layersMs);
            out_kv("fill_uploads_ms", "%.2f", fill.uploadsMs);
            out_kv("fill",
                   "%.2f ms by the clock for a test picture into %dx%d: %d texture uploads of "
                   "%dx%d texels with a draw after each (%.2f ms alone), %d textured, blended "
                   "layers (%.2f ms alone, %.2f ns a pixel) and one pixel read back (an empty "
                   "round %.2f ms); each the least of 3; its context's renderer: %s",
                   fill.fillMs, ICO_GFX_FILL_W, ICO_GFX_FILL_H, ICO_GFX_FILL_UPLOADS,
                   ICO_GFX_FILL_UPLOAD_SIDE, ICO_GFX_FILL_UPLOAD_SIDE, fill.uploadsMs,
                   ICO_GFX_FILL_LAYERS, fill.layersMs,
                   fill.layersMs * 1e6 /
                       ((double)ICO_GFX_FILL_LAYERS * ICO_GFX_FILL_W * ICO_GFX_FILL_H),
                   fill.withoutMs, fill.renderer);
        } else {
            out_kv("fill_fail", "%s", why);
        }
        pump();
        if (mode == ICO_GFX_CHECK_FILL) {
            out_kv("device", "%s", fill.renderer);
            out_kv("step", "measured");
            SDL_DestroyWindow(win);
            SDL_Quit();
            return 0;
        }
    }

    out_stage("device", 60);
    t0 = SDL_GetTicksNS();
    {
        RhiDeviceDesc desc;
        memset(&desc, 0, sizeof desc);
        desc.sdlWindow = win;
        desc.vsync = true;
        desc.appName = "ICO PC diagnostic";
        if (!rhi_init(&desc)) {
            say_adapters();
            out_kv("fail",
                   "device: %s did not start on the window (this row's own lines in the "
                   "report's detail say why)",
                   rhi_backend_kind_name(rhi_backend()));
            SDL_DestroyWindow(win);
            SDL_Quit();
            return 5;
        }
    }
    out_kv("device_ms", "%.1f", ms_since(t0));
    say_adapters();
    out_kv("device", "%s", rhi_adapter_name());
    out_kv("software", "%d", rhi_soft_device() ? 1 : 0);
    {
        uint32_t sw = 0, sh = 0;
        (void)rhi_swapchain_size(&sw, &sh);
        out_kv("swapchain", "%ux%u, present mode %s", sw, sh, rhi_present_mode_name());
        out_kv("timestamps", "%s", rhi_timestamps_supported() ? "yes" : "no");
    }
    out_kv("step", "device");

    out_stage("present", 30);
    if (bare_pictures(win, &bareMs, mode == ICO_GFX_CHECK_SHORT) != 0) {
        out_kv("fail", "present: the pictures were not presented (the lines above say why)");
        rhi_shutdown();
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 6;
    }
    out_kv("present_bare_ms", "%.2f", bareMs);
    out_kv("step", "presented");
    rhi_wait_idle();
    rhi_shutdown();
    SDL_DestroyWindow(win);
    if (mode == ICO_GFX_CHECK_SHORT) {
        out_kv("step", "measured");
        SDL_Quit();
        return 0;
    }

    /* the renderer on a new window, as the game's switch makes one */
    out_stage("renderer", 180);
    win = make_window(video, api, title, 0);
    if (win == NULL) {
        out_kv("fail", "renderer: the second window: %s", SDL_GetError());
        SDL_Quit();
        return 7;
    }
    pump();
    t0 = SDL_GetTicksNS();
    {
        RdSettings s;
        int pw = DG_WIN_W, ph = DG_WIN_H;
        SDL_GetWindowSizeInPixels(win, &pw, &ph);
        memset(&s, 0, sizeof s);
        s.preset = RD_PRESET_ORIGINAL;
        s.outputWidth = (uint32_t)pw;
        s.outputHeight = (uint32_t)ph;
        s.aspect = 4.0f / 3.0f;
        s.vsync = 1;
        /* the game's first frame: 512 wide, 448 lines (the PAL disc's and
           the NTSC discs' both start there) */
        if (!rd_init(512, 448, &s, win)) {
            out_kv("fail", "renderer: the game's renderer did not start (this row's own lines "
                           "in the report's detail say why)");
            SDL_DestroyWindow(win);
            SDL_Quit();
            return 8;
        }
    }
    out_kv("renderer_ms", "%.1f", ms_since(t0));
    out_kv("step", "renderer");

    out_stage("blend", 60);
    t0 = SDL_GetTicksNS();
    {
        const bool ok = rd_blend_selftest();
        out_kv("blend_ms", "%.1f", ms_since(t0));
        out_kv("blend", "%s", ok ? "passed" : "did not pass");
    }

    out_stage("ratecard", 60);
    t0 = SDL_GetTicksNS();
    SDL_setenv_unsafe("ICO_RD_RATECARD", "1", 1);
    rd_rate_card();
    out_kv("ratecard_ms", "%.1f", ms_since(t0));
    say_card();

    out_stage("pictures", 60);
    {
        double ms[DG_RD_PICTURES];
        for (int i = 0; i < DG_RD_PICTURES; i++) {
            t0 = SDL_GetTicksNS();
            pump();
            rd_begin_frame();
            rd_end_frame(0);
            ms[i] = ms_since(t0);
        }
        t0 = SDL_GetTicksNS();
        rhi_wait_idle();
        const double tail = ms_since(t0);
        out_kv("picture_ms",
               "%.2f (median of %d empty Original pictures; the first %.1f; the "
               "wait for the last %.1f)",
               median(ms + 1, DG_RD_PICTURES - 1), DG_RD_PICTURES - 1, ms[0], tail);
    }
    out_kv("step", "measured");
    if (rhi_device_lost()) {
        out_kv("fail", "the device was lost during the checks");
    }
    rd_shutdown();
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
