/*
 * port/platform/test/window_switch_fakes.c
 *
 * What window_switch.c calls, for window_soft_test: that file itself is in
 * the test, so a renderer changed there goes through Options > Graphics >
 * Apply's own path (the page's host table, the pump, the switch), with no
 * SDL, no renderer and no window.  window_soft_test.c has the renderer's
 * names and what the processor draws.
 */
#include <SDL3/SDL.h>
#include <stddef.h>
#include <string.h>

#include "../diag_host.h"
#include "../start_guard.h"
#include "../start_music_host.h"
#include "../window_gfx_restart.h"
#include "../window_switch.h"
#include "font.h"
#include "input_sdl.h"
#include "photo_mode.h"
#include "rd.h"
#include "rhi.h"
#include "settings.h"
#include "window_switch_fakes.h"

int mpegPlay;
int ico_mv_active;

static UiGraphicsHost s_host;
static const char *s_running = "vulkan";
static int s_noGles, s_fails;
static Uint64 s_ns;

void switch_fake_world(const char *running, int noGles)
{
    s_running = running;
    s_noGles = noGles;
    ico_window_switch_install();
}

void switch_fake_fails(int fails)
{
    s_fails = fails;
}

const char *switch_fake_running(void)
{
    return s_running;
}

int switch_fake(const char *api, int why)
{
    const int r = s_host.switchBegin(api, "", why);
    if (r != UI_GFX_SWITCH_PENDING) {
        return r;
    }
    (void)ico_window_switch_pump();
    return s_host.switchPoll();
}

void switch_fake_keep(void)
{
    s_host.kept();
}

/* the renderer made again: this test's window_host.c */
int ico_window_reopen(const char *backend, bool backendExplicit)
{
    (void)backendExplicit;
    if (s_fails > 0) {
        s_fails--;
        return 0;
    }
    s_running = rhi_backend_name(strcmp(backend, "vulkan") == 0   ? 0
                                 : strcmp(backend, "opengl") == 0 ? 1
                                                                  : 2);
    switch_fake_reopened(s_running);
    return 1;
}

RhiBackendKind rhi_backend(void)
{
    return strcmp(s_running, "opengl") == 0     ? RHI_BACKEND_OPENGL
           : strcmp(s_running, "opengles") == 0 ? RHI_BACKEND_OPENGL_ES
                                                : RHI_BACKEND_VULKAN;
}

const char *rhi_backend_name(uint32_t index)
{
    static const char *const k[] = {"vulkan", "opengl", "opengles"};
    return index < (s_noGles ? 2u : 3u) ? k[index] : NULL;
}

void ui_settings_set_graphics_host(const UiGraphicsHost *host)
{
    s_host = *host;
}

/* --- nothing of these matters to the notice -------------------------------- */

void gif_HostForgetTextures(void);

void gif_HostForgetTextures(void) {}

void ui_font_forget_textures(void) {}

void rd_resume_frame(void) {}

Uint64 SDL_GetTicksNS(void)
{
    return s_ns += 1000000u;
}

bool SDL_IsMainThread(void)
{
    return true;
}

void SDL_PumpEvents(void) {}

double ico_diag_gpu_hang_limit(void)
{
    return 15.0;
}

void ico_diag_last_handler_again(const char *when)
{
    (void)when;
}

void ico_diag_set_backend_choice(int backend_explicit, const char *backend)
{
    (void)backend_explicit;
    (void)backend;
}

void ico_diag_set_backend_trial(const char *backend)
{
    (void)backend;
}

void ico_diag_shader_set(unsigned made, unsigned total, double secs)
{
    (void)made;
    (void)total;
    (void)secs;
}

void ico_diag_switch_check(int what, const char *name)
{
    (void)what;
    (void)name;
}

void ico_diag_switch_progress(void) {}

void ico_diag_watchdog_switch(unsigned int seconds, const char *what)
{
    (void)seconds;
    (void)what;
}

IcoTouchEditor *ico_input_sdl_touch_editor(void)
{
    return NULL;
}

void ico_input_sdl_covered(void) {}

int ico_photo_active(void)
{
    return 0;
}

void rd_set_check_progress_fn(void (*fn)(int what, const char *name))
{
    (void)fn;
}

void start_guard_forget_renderer(void) {}

void start_music_host_change_begin(void) {}

void start_music_host_change_end(void) {}

void window_gfx_restart_pump(void) {}

void window_gfx_trial_kept(void) {}

int window_gfx_restart_active(void)
{
    return 0;
}

int window_gfx_restart_begin(const char *name, int why)
{
    (void)name;
    (void)why;
    return UI_GFX_SWITCH_REFUSED;
}

int window_gfx_restart_poll(void)
{
    return UI_GFX_SWITCH_REFUSED;
}

int window_gles_probe_pump(void)
{
    return 0;
}

int window_gles_probe_verdict(void)
{
    return 0;
}

void ui_settings_set_adapter_names(const char *const *names, int count, const char *current,
                                   const char *automatic)
{
    (void)names;
    (void)count;
    (void)current;
    (void)automatic;
}

void ui_settings_set_backend_names(const char *const *names, int count)
{
    (void)names;
    (void)count;
}

uint32_t rhi_adapter_list(RhiAdapterInfo *out, uint32_t max)
{
    (void)out;
    (void)max;
    return 0;
}

void rhi_set_adapter_wanted(const char *name)
{
    (void)name;
}

const char *rhi_adapter_wanted(void)
{
    return "";
}

uint32_t rhi_left_in_driver(const void *window, bool *holdsWindow)
{
    (void)window;
    (void)holdsWindow;
    return 0;
}

void rhi_plan_progress(uint32_t *made, uint32_t *total)
{
    *made = *total = 0;
}

void rhi_release_leftovers(void) {}

void rhi_set_wait_hooks(const RhiWaitHooks *hooks)
{
    (void)hooks;
}

bool SDL_ShowSimpleMessageBox(uint32_t flags, const char *title, const char *message,
                              SDL_Window *window)
{
    (void)flags;
    (void)title;
    (void)message;
    (void)window;
    return true;
}
