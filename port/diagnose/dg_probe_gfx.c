/*
 * port/diagnose/dg_probe_gfx.c
 *
 * The probes with SDL and the game's renderer (dg_probe.h), each in a child
 * of its own.
 *
 * "gfx": one window system and one graphics API, as the game makes them:
 *   video     SDL's video start-up on that driver alone (the hint at
 *             override priority, as the game's display probe asks it,
 *             start_guard_host.c start_guard_probe_child_main)
 *   window    a 640x480 window with the API's flags and, for OpenGL and
 *             OpenGL ES, the game's own pixel format and profile
 *             (window_host.c window_gl_attributes, window_gles.c
 *             window_gles_attributes)
 *   device    the port's backend on the window (rhi_init): the devices it
 *             lists, the one it took, whether the processor draws
 *   present   five pictures cleared and presented through the backend alone
 *   renderer  the window made again and the game's renderer on it at the
 *             Original preset (rd_init: its start-up shader set)
 *   blend     the renderer's first start-up check (rd_blend_selftest)
 *   ratecard  the rate card's synthetic frames (rd_ratecard_run.c: shaded,
 *             textured, hidden and blended pixels, corners, triangles, an
 *             empty pass; its own 1.5 s budget), so a device that draws with
 *             the processor draws a few small pictures only
 *   pictures  ten empty Original pictures through the renderer's whole
 *             present (the reduction and the window's passes)
 * Each stage names its limit first; the parent ends a stage that does not
 * end in it.  The port's own log lines go to the standard error, which the
 * parent keeps for the report.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* pipe2, CPU_COUNT, dladdr, nftw's FTW_DEPTH, setenv */
#endif
#include "dg_probe.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "end_watch.h"
#include "rd.h"
#include "rd_ratecard.h"
#include "rhi.h"
#include "rhi_start_note.h"
#include "start_guard.h"
#include "video_start.h"

#define DG_WIN_W 640
#define DG_WIN_H 480
#define DG_BARE_PICTURES 5
#define DG_RD_PICTURES 10

static double ms_since(Uint64 t0)
{
    return (double)(SDL_GetTicksNS() - t0) / 1e6;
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
static SDL_Window *make_window(const char *video, const char *api)
{
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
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
            /* X11: EGL and the system's OpenGL ES library (window_gles.c) */
            SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, "1");
        } else {
            SDL_ResetHint(SDL_HINT_OPENGL_ES_DRIVER);
        }
    }
    snprintf(title, sizeof title, "ICO PC diagnostic: %s, %s", video, api);
    return SDL_CreateWindow(title, DG_WIN_W, DG_WIN_H, flags);
}

static void pump(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {}
}

/* five pictures cleared and presented through the backend alone
   (rhi_vk_swapchain_test.c's frame, without the read-back) */
static int bare_pictures(SDL_Window *win, double *medMs)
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
            dg_out_kv("present_fail", "picture %d: no image from the swapchain", i);
            return -1;
        }
        RhiCommandList cl = rhi_begin_commands();
        RhiTextureBarrier b0 = {bb, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET};
        rhi_cmd_barrier(cl, &b0, 1);
        RhiRenderPassDesc rp;
        memset(&rp, 0, sizeof rp);
        rp.color[0].texture = bb;
        rp.color[0].load = RHI_LOAD_CLEAR;
        rp.color[0].clear[0] = 0.10f + 0.15f * (float)i;
        rp.color[0].clear[1] = 0.20f;
        rp.color[0].clear[2] = 0.35f;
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
            dg_out_kv("present_fail", "picture %d: the device was lost", i);
            return -1;
        }
        ms[i] = ms_since(t0);
    }
    rhi_wait_idle();
    *medMs = median(ms, DG_BARE_PICTURES);
    dg_out_kv("present_shown", "%d of %d", shown, DG_BARE_PICTURES);
    return 0;
}

static void say_adapters(void)
{
    RhiAdapterInfo ad[RHI_MAX_ADAPTERS];
    const uint32_t n = rhi_adapter_list(ad, RHI_MAX_ADAPTERS);
    for (uint32_t i = 0; i < n && i < RHI_MAX_ADAPTERS; i++) {
        dg_out_kv("adapter", "%u: %s; %s%s%s%s; score %d%s%s", i, ad[i].name,
                  ad[i].suitable ? "suitable" : "unsuitable", ad[i].software ? ", software" : "",
                  ad[i].current ? ", in use" : "", ad[i].automatic ? ", the automatic pick" : "",
                  ad[i].score, ad[i].why != NULL ? "; why: " : "",
                  ad[i].why != NULL ? ad[i].why : "");
    }
    dg_out_kv("adapters", "%u", n);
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
        dg_out_kv("rc", "none (its lines above say why)");
        return;
    }
    dg_out_kv("rc", "SCENE %ux%u texels, %.1f ms in all", (unsigned)c.tw, (unsigned)c.th,
              c.totalMs);
    for (size_t k = 0; k < sizeof keys / sizeof keys[0]; k++) {
        const RdRcItem *it = &c.item[keys[k].item];
        if (it->u.ok) {
            dg_out_kv(keys[k].key, "%.3f %s (%s)", it->u.med, it->unit, it->label);
        } else {
            dg_out_kv(keys[k].key, "not measured (%s): %s", it->u.why, it->label);
        }
    }
    /* a full SCENE layer of each pixel kind: the unit times the texels */
    const double texels = (double)c.tw * (double)c.th;
    if (c.item[RD_RC_SHADE].u.ok) {
        dg_out_kv("layer_shade_ms", "%.2f", c.item[RD_RC_SHADE].u.med * texels / 1e6);
    }
    if (c.item[RD_RC_SHADE_TEXA].u.ok) {
        dg_out_kv("layer_texa_ms", "%.2f", c.item[RD_RC_SHADE_TEXA].u.med * texels / 1e6);
    }
}

int dg_probe_gfx(const char *video, const char *api)
{
    SDL_Window *win;
    Uint64 t0;
    double bareMs = 0.0;

    /* the game's own end words for a signal or an exit() from a library */
    end_watch_install(-1, NULL, NULL);
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    dg_out_kv("combo", "%s %s", video, api);

    dg_out_stage("video", 20);
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, video, SDL_HINT_OVERRIDE);
    t0 = SDL_GetTicksNS();
    end_watch_sdl_before();
    const bool up = SDL_InitSubSystem(SDL_INIT_VIDEO);
    end_watch_sdl_after();
    if (!up) {
        dg_out_kv("fail", "video: SDL's %s video driver did not start: %s", video, SDL_GetError());
        return 2;
    }
    dg_out_kv("video_ms", "%.1f", ms_since(t0));
    dg_out_kv("video_driver", "%s", SDL_GetCurrentVideoDriver());
    dg_out_kv("step", "video");
    {
        const SDL_DisplayID d = SDL_GetPrimaryDisplay();
        const SDL_DisplayMode *m = d != 0 ? SDL_GetCurrentDisplayMode(d) : NULL;
        if (m != NULL) {
            dg_out_kv("display", "%dx%d at %.2f Hz, scale %.2f (%s)", m->w, m->h,
                      (double)m->refresh_rate, (double)SDL_GetDisplayContentScale(d),
                      SDL_GetDisplayName(d) != NULL ? SDL_GetDisplayName(d) : "no name");
        }
    }

    if (!rhi_create_backend(api)) {
        dg_out_kv("fail", "device: %s is not in this build", api);
        SDL_Quit();
        return 3;
    }
    dg_out_stage("window", 20);
    t0 = SDL_GetTicksNS();
    win = make_window(video, api);
    if (win == NULL) {
        dg_out_kv("fail", "window: %s", SDL_GetError());
        SDL_Quit();
        return 4;
    }
    pump();
    dg_out_kv("window_ms", "%.1f", ms_since(t0));
    dg_out_kv("step", "window");

    dg_out_stage("device", 60);
    t0 = SDL_GetTicksNS();
    {
        RhiDeviceDesc desc;
        memset(&desc, 0, sizeof desc);
        desc.sdlWindow = win;
        desc.vsync = true;
        desc.appName = "ICO PC diagnostic";
        if (!rhi_init(&desc)) {
            say_adapters();
            dg_out_kv("fail",
                      "device: %s did not start on the window (this row's own lines in the "
                      "report's detail say why)",
                      rhi_backend_kind_name(rhi_backend()));
            SDL_DestroyWindow(win);
            SDL_Quit();
            return 5;
        }
    }
    dg_out_kv("device_ms", "%.1f", ms_since(t0));
    say_adapters();
    dg_out_kv("device", "%s", rhi_adapter_name());
    dg_out_kv("software", "%d", rhi_soft_device() ? 1 : 0);
    {
        uint32_t sw = 0, sh = 0;
        (void)rhi_swapchain_size(&sw, &sh);
        dg_out_kv("swapchain", "%ux%u, present mode %s", sw, sh, rhi_present_mode_name());
        dg_out_kv("timestamps", "%s", rhi_timestamps_supported() ? "yes" : "no");
    }
    dg_out_kv("step", "device");

    dg_out_stage("present", 30);
    if (bare_pictures(win, &bareMs) != 0) {
        dg_out_kv("fail", "present: the pictures were not presented (the lines above say why)");
        rhi_shutdown();
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 6;
    }
    dg_out_kv("present_bare_ms", "%.2f", bareMs);
    dg_out_kv("step", "presented");
    rhi_wait_idle();
    rhi_shutdown();
    SDL_DestroyWindow(win);

    /* the renderer on a new window, as the game's switch makes one */
    dg_out_stage("renderer", 180);
    win = make_window(video, api);
    if (win == NULL) {
        dg_out_kv("fail", "renderer: the second window: %s", SDL_GetError());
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
            dg_out_kv("fail", "renderer: the game's renderer did not start (this row's own lines "
                              "in the report's detail say why)");
            SDL_DestroyWindow(win);
            SDL_Quit();
            return 8;
        }
    }
    dg_out_kv("renderer_ms", "%.1f", ms_since(t0));
    dg_out_kv("step", "renderer");

    dg_out_stage("blend", 60);
    t0 = SDL_GetTicksNS();
    {
        const bool ok = rd_blend_selftest();
        dg_out_kv("blend_ms", "%.1f", ms_since(t0));
        dg_out_kv("blend", "%s", ok ? "passed" : "did not pass");
    }

    dg_out_stage("ratecard", 60);
    t0 = SDL_GetTicksNS();
    SDL_setenv_unsafe("ICO_RD_RATECARD", "1", 1);
    rd_rate_card();
    dg_out_kv("ratecard_ms", "%.1f", ms_since(t0));
    say_card();

    dg_out_stage("pictures", 60);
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
        dg_out_kv("picture_ms",
                  "%.2f (median of %d empty Original pictures; the first %.1f; the "
                  "wait for the last %.1f)",
                  median(ms + 1, DG_RD_PICTURES - 1), DG_RD_PICTURES - 1, ms[0], tail);
    }
    dg_out_kv("step", "measured");
    if (rhi_device_lost()) {
        dg_out_kv("fail", "the device was lost during the checks");
    }
    rd_shutdown();
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}

/* The game's own video start: its order (wayland first on ChromeOS's Linux,
   x11 first elsewhere, start_guard.c) through video_start.c, as a start of
   the game makes it */
int dg_probe_video(void)
{
    const char *cros = getenv(DG_VIDEO_ENV);
    const char *order = start_guard_base_order(cros != NULL && strcmp(cros, "cros") == 0);
    end_watch_install(-1, NULL, NULL);
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    dg_out_stage("video", 20);
    dg_out_kv("order", "%s", order);
    end_watch_sdl_before();
    const bool up = ico_video_start_orders("diagnose", order, NULL);
    end_watch_sdl_after();
    if (!up) {
        dg_out_kv("fail", "%s", ico_video_start_failure());
        return 2;
    }
    dg_out_kv("video_driver", "%s", SDL_GetCurrentVideoDriver());
    {
        char list[256];
        size_t at = 0;
        list[0] = '\0';
        for (int i = 0; i < SDL_GetNumVideoDrivers(); i++) {
            const int w = snprintf(list + at, sizeof list - at, "%s%s", at ? ", " : "",
                                   SDL_GetVideoDriver(i));
            if (w < 0 || (size_t)w >= sizeof list - at) {
                break;
            }
            at += (size_t)w;
        }
        dg_out_kv("video_drivers", "%s", list);
    }
    SDL_Quit();
    return 0;
}

/* The sound: SDL's audio drivers, the default playback device opened and
   closed again with nothing played (driver NULL: SDL's own choice) */
int dg_probe_audio(const char *driver)
{
    SDL_AudioSpec spec;
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    dg_out_stage("audio", 15);
    if (driver != NULL && driver[0] != '\0') {
        SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, driver, SDL_HINT_OVERRIDE);
    }
    {
        char list[256];
        size_t at = 0;
        list[0] = '\0';
        for (int i = 0; i < SDL_GetNumAudioDrivers(); i++) {
            const int w = snprintf(list + at, sizeof list - at, "%s%s", at ? ", " : "",
                                   SDL_GetAudioDriver(i));
            if (w < 0 || (size_t)w >= sizeof list - at) {
                break;
            }
            at += (size_t)w;
        }
        dg_out_kv("audio_drivers", "%s", list);
    }
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        dg_out_kv("fail", "SDL's audio did not start%s%s: %s", driver != NULL ? " on " : "",
                  driver != NULL ? driver : "", SDL_GetError());
        return 2;
    }
    dg_out_kv("audio_driver", "%s", SDL_GetCurrentAudioDriver());
    {
        int n = 0;
        SDL_AudioDeviceID *ids = SDL_GetAudioPlaybackDevices(&n);
        dg_out_kv("playback_devices", "%d", n);
        for (int i = 0; ids != NULL && i < n && i < 8; i++) {
            dg_out_kv("playback_device", "%s", SDL_GetAudioDeviceName(ids[i]));
        }
        SDL_free(ids);
    }
    /* the game's format: 48000 Hz, two channels, 16-bit (port/audio) */
    memset(&spec, 0, sizeof spec);
    spec.format = SDL_AUDIO_S16;
    spec.channels = 2;
    spec.freq = 48000;
    const Uint64 t0 = SDL_GetTicksNS();
    const SDL_AudioDeviceID dev = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
    if (dev == 0) {
        dg_out_kv("fail", "the default playback device did not open: %s", SDL_GetError());
        SDL_Quit();
        return 3;
    }
    {
        SDL_AudioSpec got;
        int frames = 0;
        if (SDL_GetAudioDeviceFormat(dev, &got, &frames)) {
            dg_out_kv("opened", "in %.1f ms: %d Hz, %d channels, %d frames a buffer (%s)",
                      ms_since(t0), got.freq, got.channels, frames, SDL_GetAudioDeviceName(dev));
        } else {
            dg_out_kv("opened", "in %.1f ms", ms_since(t0));
        }
    }
    SDL_CloseAudioDevice(dev);
    SDL_Quit();
    return 0;
}

/* --- the progress window ------------------------------------------------- */

static int read_text(const char *path, char *buf, size_t size)
{
    FILE *f = fopen(path, "rb");
    size_t n;
    if (f == NULL) {
        return -1;
    }
    n = fread(buf, 1, size - 1, f);
    fclose(f);
    buf[n] = '\0';
    return 0;
}

/* A small window with the parent's progress text (a file it rewrites),
   drawn by SDL's own processor renderer and its built-in font: no graphics
   API, no fonts of the system.  It ends when closed, when the file says
   "@@end" and DG_WINDOW_HOLD_S passed, or after DG_WINDOW_MAX_S. */
#define DG_WINDOW_HOLD_S 120
#define DG_WINDOW_MAX_S 1200
#define DG_WINDOW_LINES 22

/* one more line in the window's marks file (dg_probe.h) */
static void window_mark(const char *progressFile, const char *word, const char *more)
{
    char path[4096 + 16];
    FILE *f;
    if (progressFile == NULL || progressFile[0] == '\0' ||
        strlen(progressFile) + sizeof DG_WINDOW_MARKS_SUFFIX > sizeof path) {
        return;
    }
    snprintf(path, sizeof path, "%s" DG_WINDOW_MARKS_SUFFIX, progressFile);
    f = fopen(path, "a");
    if (f == NULL) {
        return;
    }
    fprintf(f, "%s%s%s\n", word, more != NULL ? " " : "", more != NULL ? more : "");
    fclose(f);
}

int dg_probe_window(const char *progressFile)
{
    static char text[8192], shown[8192];
    SDL_Window *win;
    SDL_Renderer *ren;
    Uint64 endSeen = 0, missingSince = 0;
    const Uint64 start = SDL_GetTicksNS();
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    if (!ico_video_start_orders("diagnose", ico_video_start_default_order(), NULL)) {
        return 2;
    }
    window_mark(progressFile, "video", SDL_GetCurrentVideoDriver());
    win = SDL_CreateWindow("ICO PC diagnostic", 760, 420, 0);
    if (win == NULL) {
        SDL_Quit();
        return 3;
    }
    ren = SDL_CreateRenderer(win, SDL_SOFTWARE_RENDERER);
    if (ren == NULL) {
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 4;
    }
    window_mark(progressFile, "window", NULL);
    bool shownMarked = false;
    snprintf(shown, sizeof shown, "ICO PC diagnostic\n");
    bool first = true;
    for (;;) {
        SDL_Event e;
        bool redraw = first;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                SDL_DestroyRenderer(ren);
                SDL_DestroyWindow(win);
                SDL_Quit();
                return 0;
            }
            if (e.type == SDL_EVENT_WINDOW_EXPOSED || e.type == SDL_EVENT_WINDOW_RESIZED) {
                redraw = true;
            }
        }
        if (read_text(progressFile, text, sizeof text) != 0) {
            /* gone: the check removed its work folder after its end, or
               ended without one; what is shown stays */
            if (missingSince == 0) {
                missingSince = SDL_GetTicksNS();
            }
            if (endSeen == 0 && SDL_GetTicksNS() - missingSince > 5 * SDL_NS_PER_SECOND) {
                endSeen = SDL_GetTicksNS();
            }
            snprintf(text, sizeof text, "%s", shown);
        } else {
            missingSince = 0;
        }
        if (strstr(text, "@@end") != NULL && endSeen == 0) {
            endSeen = SDL_GetTicksNS();
        }
        if (redraw || strcmp(text, shown) != 0) {
            const char *lines[DG_WINDOW_LINES * 4];
            int n = 0, first;
            char *p;
            first = false;
            snprintf(shown, sizeof shown, "%s", text);
            p = text;
            while (p != NULL && *p != '\0' && n < (int)(sizeof lines / sizeof lines[0])) {
                char *nl = strchr(p, '\n');
                if (nl != NULL) {
                    *nl = '\0';
                }
                if (strncmp(p, "@@", 2) != 0) {
                    lines[n++] = p;
                }
                p = nl != NULL ? nl + 1 : NULL;
            }
            /* the title line, then the newest lines that fit */
            first = n > DG_WINDOW_LINES ? n - (DG_WINDOW_LINES - 1) : 1;
            SDL_SetRenderDrawColor(ren, 16, 18, 24, 255);
            SDL_RenderClear(ren);
            SDL_SetRenderScale(ren, 1.5f, 1.5f);
            SDL_SetRenderDrawColor(ren, 235, 225, 200, 255);
            if (n > 0) {
                SDL_RenderDebugText(ren, 8.0f, 8.0f, lines[0]);
            }
            SDL_SetRenderDrawColor(ren, 200, 205, 215, 255);
            for (int i = first, row = 0; i < n; i++, row++) {
                SDL_RenderDebugText(ren, 8.0f, 24.0f + 11.0f * (float)row, lines[i]);
            }
            SDL_SetRenderScale(ren, 1.0f, 1.0f);
            if (SDL_RenderPresent(ren) && !shownMarked) {
                shownMarked = true;
                window_mark(progressFile, "shown", NULL);
            }
        }
        if ((endSeen != 0 &&
             SDL_GetTicksNS() - endSeen > (Uint64)DG_WINDOW_HOLD_S * SDL_NS_PER_SECOND) ||
            SDL_GetTicksNS() - start > (Uint64)DG_WINDOW_MAX_S * SDL_NS_PER_SECOND) {
            break;
        }
        SDL_Delay(200);
    }
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
