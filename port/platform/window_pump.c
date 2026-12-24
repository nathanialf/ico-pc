/*
 * port/platform/window_pump.c
 *
 * The event pump's long calls (window_pump.h, issue 105): SDL_PollEvent and
 * (Windows) SDL_UpdateJoysticks timed and marked as waits the system holds,
 * the slow-pump lines and the system events' lines.  Moved out of
 * window_host.c as they were (window_host.c is at its file size gate).
 */
#include "window_pump.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include "diag_host.h"
#include "host_loop.h"
#include "pump_watch.h"
#include "render_thread.h"
#include "trace_host.h"
#include "window_own.h"
#include "window_long_call.h"
#include "window_events.h"
#include "window_present.h"

/* --- the event pump's long calls (issue 105) ------------------------------ */

/* the watchdog's description of a pump the system holds (diag_host.h
   ico_diag_set_os_wait_describe; the watchdog's thread: reads only) */
void pump_describe(char *out, size_t size)
{
    pump_watch_describe(out, size, SDL_GetTicksNS());
}

/* A part of the pump that began at t0 (SDL_GetTicksNS): over 1 s, a line
   naming it with the window messages and SDL events before it */
void pump_slow(const char *part, Uint64 t0)
{
    const Uint64 now = SDL_GetTicksNS();
    char recent[1024];

    if (now - t0 <= PUMP_WATCH_SLOW_NS) {
        return;
    }
    pump_watch_recent(recent, sizeof(recent), now);
    fprintf(stderr, "window: the event pump's %s took %.1f ms at vsync %u (Main tick %u); %s\n",
            part, (double)(now - t0) / 1e6, ico_host_vsync_count(), ico_host_main_ticks(), recent);
}

/* After a slow pump's line: SDL's own log lines from 120 s before the
   part began to now (pump_watch.h; the joystick drivers' add, remove and
   warning lines), or that there were none */
static void pump_slow_sdl_log(Uint64 t0)
{
    static char text[PUMP_WATCH_SDL_LINES * (PUMP_WATCH_SDL_TEXT + 96)];
    const Uint64 now = SDL_GetTicksNS();
    const Uint64 since = t0 > 120000000000ull ? t0 - 120000000000ull : 1;
    const int n = pump_watch_sdl_text(text, sizeof(text), "window:   ", since, now);

    if (n == 0) {
        fprintf(stderr,
                "window: SDL's own log: no line from 120 s before it to its end (%u "
                "lines this run)\n",
                (unsigned)pump_watch_sdl_count());
        return;
    }
    fprintf(stderr,
            "window: SDL's own log from 120 s before it to its end (%d lines, oldest "
            "first):\n%s",
            n, text);
}

/* SDL_PollEvent without the other windows' events (window_own.h), marked
   as a wait the system holds (the watchdog does not
   count it, diag_host.h ico_diag_os_wait_enter) and timed */
bool pump_poll(SDL_Event *e, SDL_Window *game)
{
    const Uint64 t0 = SDL_GetTicksNS();

    pump_watch_part(PART_POLL);
    ico_diag_os_wait_enter("the window's event pump");
    const bool got = ico_window_poll(e, game);
    ico_diag_os_wait_leave();
    pump_watch_part(NULL);
    if (SDL_GetTicksNS() - t0 > PUMP_WATCH_SLOW_NS) {
        pump_slow(PART_POLL, t0);
        pump_slow_sdl_log(t0);
    }
    return got;
}

#ifdef _WIN32
/* SDL_UpdateJoysticks, out of SDL_PollEvent on Windows
   (SDL_HINT_AUTO_UPDATE_JOYSTICKS, ico_window_open): the same */
void pump_joysticks(void)
{
    /* the HID device list's change count before and after (SDL_hidapi.h:
       on this thread a read of SDL's counter) */
    const Uint32 hid0 = SDL_hid_device_change_count();
    const Uint64 t0 = SDL_GetTicksNS();

    pump_watch_part(PART_JOYSTICKS);
    ico_diag_os_wait_enter("the window's event pump");
    SDL_UpdateJoysticks();
    ico_diag_os_wait_leave();
    pump_watch_part(NULL);
    const Uint64 now = SDL_GetTicksNS();
    if (now - t0 <= PUMP_WATCH_SLOW_NS) {
        return;
    }
    pump_slow(PART_JOYSTICKS, t0);
    {
        /* what the scan found and what changed around it (issue 105): a
           stall the DirectInput scan makes follows a HID change, and
           [dev] joystick_directinput = false is the test */
        int n = 0;
        SDL_JoystickID *ids = SDL_GetJoysticks(&n);
        const Uint32 hid1 = SDL_hid_device_change_count();
        const Uint64 last = pump_watch_pad_last_ns();
        char ago[48];

        SDL_free(ids);
        if (last != 0) {
            snprintf(ago, sizeof(ago), "%.1f s before it ended", (double)(now - last) / 1e9);
        } else {
            snprintf(ago, sizeof(ago), "never this run");
        }
        fprintf(stderr,
                "window: the controllers' scan: %d controllers after it; the HID device list "
                "changed %u times during it (SDL_hid_device_change_count %u -> %u); the last "
                "controller arrived or left %s; the DirectInput scan is %s\n",
                n, (unsigned)(hid1 - hid0), (unsigned)hid0, (unsigned)hid1, ago,
                window_joy_directinput() ? "on (to test it: [dev] joystick_directinput = false)"
                                         : "off ([dev] joystick_directinput = false)");
    }
    pump_slow_sdl_log(t0);
}
#endif

/* The SDL events the slow-pump line lists (NULL: not listed: the ones that
   come by the hundred) */
const char *pump_event_name(Uint32 type)
{
    switch (type) {
    case SDL_EVENT_QUIT:
        return "quit";
    case SDL_EVENT_TERMINATING:
        return "terminating";
    case SDL_EVENT_LOW_MEMORY:
        return "low memory";
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        return "app to the background";
    case SDL_EVENT_WILL_ENTER_FOREGROUND:
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        return "app to the foreground";
    case SDL_EVENT_SYSTEM_THEME_CHANGED:
        return "system theme changed";
    case SDL_EVENT_LOCALE_CHANGED:
        return "language changed";
    case SDL_EVENT_KEYMAP_CHANGED:
        return "keyboard layout changed";
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        return "window scale changed";
    case SDL_EVENT_WINDOW_HDR_STATE_CHANGED:
        return "window HDR state changed";
    case SDL_EVENT_WINDOW_ICCPROF_CHANGED:
        return "window colour profile changed";
    case SDL_EVENT_DISPLAY_ORIENTATION:
        return "display orientation";
    case SDL_EVENT_DISPLAY_ADDED:
        return "display added";
    case SDL_EVENT_DISPLAY_REMOVED:
        return "display removed";
    case SDL_EVENT_DISPLAY_MOVED:
        return "display moved";
    case SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED:
        return "display desktop mode changed";
    case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
        return "display mode changed";
    case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED:
        return "display scale changed";
    case SDL_EVENT_WINDOW_SHOWN:
        return "window shown";
    case SDL_EVENT_WINDOW_HIDDEN:
        return "window hidden";
    case SDL_EVENT_WINDOW_EXPOSED:
        return "window exposed";
    case SDL_EVENT_WINDOW_MOVED:
        return "window moved";
    case SDL_EVENT_WINDOW_RESIZED:
        return "window resized";
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        return "window pixel size changed";
    case SDL_EVENT_WINDOW_MINIMIZED:
        return "window minimized";
    case SDL_EVENT_WINDOW_MAXIMIZED:
        return "window maximized";
    case SDL_EVENT_WINDOW_RESTORED:
        return "window restored";
    case SDL_EVENT_WINDOW_MOUSE_ENTER:
        return "mouse entered";
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        return "mouse left";
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        return "focus gained";
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        return "focus lost";
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        return "close requested";
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        return "window display changed";
    case SDL_EVENT_WINDOW_OCCLUDED:
        return "window occluded";
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
        return "entered fullscreen";
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
        return "left fullscreen";
    case SDL_EVENT_KEY_DOWN:
        return "key down";
    case SDL_EVENT_KEY_UP:
        return "key up";
    case SDL_EVENT_KEYBOARD_ADDED:
        return "keyboard added";
    case SDL_EVENT_KEYBOARD_REMOVED:
        return "keyboard removed";
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return "mouse button";
    case SDL_EVENT_MOUSE_ADDED:
        return "mouse added";
    case SDL_EVENT_MOUSE_REMOVED:
        return "mouse removed";
    case SDL_EVENT_JOYSTICK_ADDED:
        return "joystick added";
    case SDL_EVENT_JOYSTICK_REMOVED:
        return "joystick removed";
    case SDL_EVENT_JOYSTICK_BATTERY_UPDATED:
        return "joystick battery";
    case SDL_EVENT_GAMEPAD_ADDED:
        return "gamepad added";
    case SDL_EVENT_GAMEPAD_REMOVED:
        return "gamepad removed";
    case SDL_EVENT_GAMEPAD_REMAPPED:
        return "gamepad remapped";
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        return "gamepad button";
    case SDL_EVENT_AUDIO_DEVICE_ADDED:
        return "audio device added";
    case SDL_EVENT_AUDIO_DEVICE_REMOVED:
        return "audio device removed";
    case SDL_EVENT_AUDIO_DEVICE_FORMAT_CHANGED:
        return "audio device format changed";
    case SDL_EVENT_RENDER_DEVICE_RESET:
    case SDL_EVENT_RENDER_DEVICE_LOST:
        return "render device reset";
    default:
        return NULL;
    }
}

/* A controller arrived or left: recorded with its name, GUID and SDL
   driver for the slow-pump lines (pump_watch_pad; a removal is named
   from its arrival), and a line */
static void pump_pad_event(const SDL_Event *e, const char *name)
{
    const SDL_JoystickID id = e->jdevice.which;
    const Uint64 now = SDL_GetTicksNS();
    char line[256];

    if (e->type == SDL_EVENT_JOYSTICK_ADDED) {
        const SDL_GUID g = SDL_GetJoystickGUIDForID(id);
        const char *pad = SDL_GetJoystickNameForID(id);
        char gs[40];
#ifdef _WIN32
        const int windows = 1;
#else
        const int windows = 0;
#endif

        SDL_GUIDToString(g, gs, sizeof(gs));
        pump_watch_pad(1, (uint32_t)id, pad != NULL ? pad : "(unnamed)", gs,
                       pump_watch_guid_driver(g.data, windows), now);
    } else {
        pump_watch_pad(0, (uint32_t)id, NULL, NULL, NULL, now);
    }
    pump_watch_pad_newest(line, sizeof(line));
    fprintf(stderr, "window: system event: %s at vsync %u: %s\n", name, ico_host_vsync_count(),
            line);
}

/* The system's events worth a line of their own as they come: the
   window's focus and visibility, the displays, the joysticks (the
   gamepads have input_sdl.c's line) */
void pump_event_line(const SDL_Event *e, const char *name)
{
    char text[192];

    if (e->type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
        ico_render_thread_place_focus(); /* the threads' cores asked again (render_thread.h) */
    }
    switch (e->type) {
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_WINDOW_MINIMIZED:
    case SDL_EVENT_WINDOW_RESTORED:
    case SDL_EVENT_WINDOW_HIDDEN:
    case SDL_EVENT_WINDOW_SHOWN:
    case SDL_EVENT_WINDOW_OCCLUDED:
        fprintf(stderr, "window: system event: %s at vsync %u (the window: %s)\n", name,
                ico_host_vsync_count(),
                window_state_text(SDL_GetWindowFromID(e->window.windowID), text, sizeof text));
        window_long_call_event(SDL_GetWindowFromID(e->window.windowID), name);
        break;
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
    case SDL_EVENT_DISPLAY_ORIENTATION:
    case SDL_EVENT_DISPLAY_ADDED:
    case SDL_EVENT_DISPLAY_REMOVED:
    case SDL_EVENT_DISPLAY_MOVED:
    case SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED:
    case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
    case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED:
        fprintf(stderr, "window: system event: %s at vsync %u\n", name, ico_host_vsync_count());
        break;
    case SDL_EVENT_JOYSTICK_ADDED:
    case SDL_EVENT_JOYSTICK_REMOVED:
        pump_pad_event(e, name);
        break;
    default:
        if (window_events_text(e, text, sizeof text)) {
            /* the ones that used to come without a line (window_events.h) */
            ico_log_limited_n("window: other event", 64u, 100u,
                              "window: system event: %s%s at vsync %u", name, text,
                              ico_host_vsync_count());
            window_long_call_event(window_sdl(), name);
        }
        break;
    }
}
