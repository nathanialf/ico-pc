/*
 * port/diagnose/dg_probe_gfx.c
 *
 * The probes with SDL and the game's renderer (dg_probe.h), each in a child
 * of its own.
 *
 * "gfx": one window system and one graphics API, as the game makes them:
 * port/platform/gfx_check.h (its stages are listed there).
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
#include "gfx_check.h"
#include "start_guard.h"
#include "video_start.h"

static double ms_since(Uint64 t0)
{
    return (double)(SDL_GetTicksNS() - t0) / 1e6;
}

/* the game's own check of a window system and a graphics API
   (port/platform/gfx_check.h): the same code the game runs as a child for
   its way to the graphics chip on ChromeOS's Linux */
int dg_probe_gfx(const char *video, const char *api)
{
    return ico_gfx_check(video, api, NULL, ICO_GFX_CHECK_FULL);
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
