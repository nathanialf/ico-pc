/*
 * port/platform/window_events.h
 *
 * The window system's events that had no line of their own: the light or
 * dark theme, the language and keyboard layout, the window's scale, HDR
 * state and colour profile, maximised, fullscreen entered or left by the
 * desktop, sound devices, low memory (docs/port/PLATFORM_DIAGNOSTICS.md,
 * "The window system's events").  One line an event:
 *
 *   window: system event: system theme changed (now dark) at vsync 5120
 */
#ifndef ICO_PLATFORM_WINDOW_EVENTS_H
#define ICO_PLATFORM_WINDOW_EVENTS_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stddef.h>

/* True for an event with such a line; buf is what follows its name ("" or
   " (...)") */
bool window_events_text(const SDL_Event *e, char *buf, size_t size);

#endif
