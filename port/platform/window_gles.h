/*
 * port/platform/window_gles.h
 *
 * The window's side of the OpenGL ES renderer (Linux and Android; the
 * Graphics API row's "OpenGL ES", a manual choice only).  Its own file
 * because window_host.c is near its file size gate.
 *
 *  - The window: SDL_WINDOW_OPENGL (window_host.c window_flags) with the
 *    attributes set before SDL makes it, since SDL picks the window's
 *    visual or EGL configuration then: the ES profile, 3.2 (the backend
 *    asks again for 3.2, then 3.1: port/rhi/gl/gl_device.c), double
 *    buffered, no depth, stencil or sRGB.  On Linux SDL_HINT_OPENGL_ES_DRIVER
 *    is "1" first, so SDL's X11 driver takes EGL and the system's OpenGL ES
 *    library (libGLESv2) rather than an ES profile of GLX (SDL's Wayland
 *    driver is EGL already); the desktop OpenGL window puts the hint back.
 *    Android is EGL and OpenGL ES always.
 *  - The note once the renderer is up on OpenGL ES: whether the context
 *    came through EGL, and on Android the window's ANativeWindow and EGL
 *    surface; and the pacing: the swap interval alone, or on Wayland with
 *    vsync on the game's own timer (no present timing,
 *    no FIFO from the start or mailbox switch: those are Vulkan's; no
 *    pre-rotation: the system's composer turns an EGL surface).
 *  - A start on OpenGL ES that does not come up goes on with Vulkan, with
 *    a box (gl_switch_rule.h): OpenGL ES is a choice the player made in a
 *    run that worked, and a driver update or another phone must not leave
 *    a game that never starts (Android has no config file to edit by hand).
 *  - The in-play switch on Android (window_host.c ico_window_reopen): the
 *    one SDL window is destroyed and made again on the activity's surface;
 *    each step is logged, and a new window without the surface fails the
 *    switch (it goes back to the renderer before, with the box).
 */
#ifndef ICO_PLATFORM_WINDOW_GLES_H
#define ICO_PLATFORM_WINDOW_GLES_H

#include <SDL3/SDL.h>

/* Before SDL_CreateWindow of an OpenGL ES window (window_host.c
   window_create): the attributes and, on Linux, the EGL hint; a line. */
void window_gles_attributes(void);
/* Before SDL_CreateWindow of a desktop OpenGL window: the EGL hint as the
   environment has it (Linux; nothing elsewhere). */
void window_gles_desktop(void);
/* The renderer up on OpenGL ES on window (the start, a switch): the
   context's and the pacing's line, on the thread the context is current
   on (before the render thread starts). */
void window_gles_up(SDL_Window *window);
/* Android, a switch: a step of it on window (NULL: none) with its surface
   in the line; returns 0 when the window is there without its
   ANativeWindow (the switch then fails), 1 otherwise (and elsewhere). */
int window_gles_android_step(const char *backend, const char *step, SDL_Window *window);

/* A start on OpenGL ES that did not come up (no window, or rd_init
   failed; gl_switch_rule.h ico_gles_start_fallback): a line and a box, and
   *backend becomes "vulkan" (made the backend); the setting is not
   written, so Options > Graphics still names OpenGL ES and Apply tries it
   again. */
void window_gles_start_back(const char **backend);

#endif /* ICO_PLATFORM_WINDOW_GLES_H */
