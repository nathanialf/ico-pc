/*
 * port/platform/test/fake_sdl/SDL3/SDL.h: what window_switch.c takes of SDL,
 * for window_soft_test, which compiles that file in builds without SDL.  Not
 * SDL's header; the functions are window_switch_fakes.c's.
 */
#ifndef ICO_TEST_FAKE_SDL_H
#define ICO_TEST_FAKE_SDL_H

#include <stdbool.h>
#include <stdint.h>

typedef uint64_t Uint64;
typedef uint32_t SDL_JoystickID;
typedef union SDL_Event SDL_Event;
typedef struct SDL_Window SDL_Window;

#define SDL_MESSAGEBOX_WARNING 0x20u

Uint64 SDL_GetTicksNS(void);
bool SDL_IsMainThread(void);
void SDL_PumpEvents(void);
bool SDL_ShowSimpleMessageBox(uint32_t flags, const char *title, const char *message,
                              SDL_Window *window);

#endif /* ICO_TEST_FAKE_SDL_H */
