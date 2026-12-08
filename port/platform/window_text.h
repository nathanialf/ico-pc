/*
 * port/platform/window_text.h
 *
 * The window's text input for the RetroAchievements sign-in page's fields
 * (port/ui/settings_ra.h): SDL's text input on while a field is typed
 * into, the typed text and the editing keys handed to the page, a paste
 * from the clipboard.  Window build only (SDL).
 *
 *   - On: SDL_StartTextInputWithProperties with the field's kind (a user
 *     name, or a hidden password: no suggestions, no capitals, no
 *     corrections, one line) and the field's box as the input area, while
 *     the page types a field, however typing began.  On a phone or tablet
 *     SDL_HINT_ENABLE_SCREEN_KEYBOARD is "1" first, so the system's
 *     keyboard opens every time (with its own paste); a computer keeps
 *     SDL's default ("auto": an on-screen keyboard only with no keyboard
 *     attached; Steam's sets its own hint in Big Picture).
 *   - window_text_query, the page's text query (settings_ra.h): the
 *     platform's keyboard where SDL reports a keyboard or on-screen keyboard
 *     support, else the character grid (a controller-only computer), and the
 *     grid after a start that failed.
 *   - While on, every key press but F1 .. F12 and Alt+Enter goes to the
 *     field, not to the game's controls (so typing "w" does not move the
 *     cursor): Backspace, Enter, Escape (and Android's Back), Tab and
 *     Ctrl+V, Cmd+V or Shift+Insert (the clipboard's text); a key whose
 *     press was taken has its release taken too.
 *   - The system ending the text input itself, or a phone's keyboard
 *     hidden and not shown again within four pumps (closed by the player),
 *     ends the typing as Escape does.
 */
#ifndef PORT_PLATFORM_WINDOW_TEXT_H
#define PORT_PLATFORM_WINDOW_TEXT_H

#include <SDL3/SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the page's text query (ui_settings_set_ra_text_query): UI_RA_TEXT_* */
int window_text_query(void);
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
