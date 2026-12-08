/*
 * port/platform/window_text.h
 *
 * The window's text input for Options > RetroAchievements' fields
 * (port/ui/settings_ra.h): SDL's text input on while a field is typed
 * into, the typed text and the editing keys handed to the page, a paste
 * from the clipboard.  Window build only (SDL).
 *
 *   - On: SDL_StartTextInputWithProperties with the field's kind (a user
 *     name, or a hidden password: no suggestions, no capitals, one line)
 *     and the field's box as the input area, so a phone's keyboard shows
 *     it.  On a phone or tablet the system's keyboard is asked for only
 *     when typing began with a tap or a keyboard is attached
 *     (SDL_HasKeyboard); with a controller alone the page's character grid
 *     is the way to type and nothing covers it.
 *   - While on, every key press but F1 .. F12 and Alt+Enter goes to the
 *     field, not to the game's controls (so typing "w" does not move the
 *     cursor): Backspace, Enter, Escape (and Android's Back), Tab and
 *     Ctrl+V, Cmd+V or Shift+Insert (the clipboard's text); a key whose
 *     press was taken has its release taken too.
 *   - The system ending the text input itself (a phone's keyboard closed)
 *     ends the typing as Escape does.
 */
#ifndef PORT_PLATFORM_WINDOW_TEXT_H
#define PORT_PLATFORM_WINDOW_TEXT_H

#include <SDL3/SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

/* once a pump, before its events: the text input on or off as the page
   asks (NULL: off) */
void window_text_sync(SDL_Window *window);
/* an event of the pump: 1 when the text input took it (the pump passes it
   on to nothing else) */
int window_text_event(SDL_Window *window, const SDL_Event *e);

#ifdef __cplusplus
}
#endif

#endif /* PORT_PLATFORM_WINDOW_TEXT_H */
