/*
 * port/platform/window_text.c
 *
 * The window's text input for the RetroAchievements page's fields
 * (window_text.h).
 */
#include "window_text.h"

#include <stdio.h>
#include <string.h>

#include "settings_ra.h"
#include "ui_mouse.h"

static int s_field;   /* the field the text input was last set for (UI_RA_FIELD_*) */
static int s_started; /* SDL's text input is on for it */
static int s_failed;  /* it could not start: the grid until typing ends */
/* a phone's keyboard hidden while typing: pumps left before typing ends
   (a field change hides it and shows it again within them) */
static int s_hiddenWait;
/* the presses taken while the text input was on: their releases too */
static unsigned char s_taken[SDL_SCANCODE_COUNT];

#if defined(__ANDROID__) || defined(ICO_IOS)
#define PHONE 1
#else
#define PHONE 0
#endif

int window_text_query(void)
{
    if (s_failed) {
        return UI_RA_TEXT_GRID;
    }
    /* a phone or tablet: its on-screen keyboard (SDL reports it there) or
       an attached one; a computer: its keyboard, or an on-screen one SDL can
       show (Steam's in Big Picture and the Steam Deck's Gaming Mode) */
    return SDL_HasKeyboard() || SDL_HasScreenKeyboardSupport() ? UI_RA_TEXT_SYSTEM
                                                               : UI_RA_TEXT_GRID;
}

/* the field's box, in the window's coordinates, as the input area */
static void set_area(SDL_Window *window)
{
    float grid[4], unit[4];
    int ww = 0, wh = 0;

    if (!ui_settings_ra_text_area(grid) || !ui_mouse_grid_box_unit(grid, unit) ||
        !SDL_GetWindowSize(window, &ww, &wh)) {
        return;
    }
    const SDL_Rect r = {(int)(unit[0] * (float)ww), (int)(unit[1] * (float)wh),
                        (int)(unit[2] * (float)ww), (int)(unit[3] * (float)wh)};
    (void)SDL_SetTextInputArea(window, &r, 0);
}

static void start(SDL_Window *window, int field)
{
    SDL_PropertiesID p = SDL_CreateProperties();
    const char *name = field == UI_RA_FIELD_PASSWORD ? "password" : "user name";

    /* a phone or tablet: the system's keyboard every time, however typing
       began (the default, "auto", leaves it closed while a keyboard is
       attached, and Android can count a controller as one); a computer
       keeps SDL's default: an on-screen keyboard only with no keyboard */
    if (PHONE) {
        SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, "1");
    }
    /* a password field: hidden, no suggestions, nothing learned; a user
       name: no capitals, no corrections; one line (Enter is a phone
       keyboard's Done) */

    SDL_SetNumberProperty(p, SDL_PROP_TEXTINPUT_TYPE_NUMBER,
                          field == UI_RA_FIELD_PASSWORD ? SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN
                                                        : SDL_TEXTINPUT_TYPE_TEXT_USERNAME);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTINPUT_CAPITALIZATION_NUMBER, SDL_CAPITALIZE_NONE);
    SDL_SetBooleanProperty(p, SDL_PROP_TEXTINPUT_AUTOCORRECT_BOOLEAN, false);
    SDL_SetBooleanProperty(p, SDL_PROP_TEXTINPUT_MULTILINE_BOOLEAN, false);
    set_area(window);
    s_started = SDL_StartTextInputWithProperties(window, p) ? 1 : 0;
    if (p != 0) {
        SDL_DestroyProperties(p);
    }
    s_hiddenWait = 0;
    if (s_started) {
        fprintf(stderr,
                "window: text input on for the %s (%s; on-screen keyboard support %s, a "
                "keyboard %s)\n",
                name, PHONE ? "the system's keyboard asked for" : "keys go to the field",
                SDL_HasScreenKeyboardSupport() ? "yes" : "no",
                SDL_HasKeyboard() ? "attached" : "not attached");
    } else {
        s_failed = 1;
        fprintf(stderr, "window: text input could not start for the %s (%s): the character grid\n",
                name, SDL_GetError());
    }
}

void window_text_sync(SDL_Window *window)
{
    const int field = window != NULL ? ui_settings_ra_text_field() : UI_RA_FIELD_NONE;

    if (s_started && field != UI_RA_FIELD_NONE && field == s_field) {
        int ended = !SDL_TextInputActive(window);
        if (!ended && s_hiddenWait > 0 && --s_hiddenWait == 0) {
            ended = !SDL_ScreenKeyboardShown(window);
        }
        if (ended) {
            /* the system ended it (a phone's keyboard closed): typing ends */
            (void)SDL_StopTextInput(window);
            s_started = 0;
            ui_settings_ra_text_key(UI_RA_KEY_ESCAPE);
            fprintf(stderr, "window: the system's keyboard was closed; typing ended\n");
            return;
        }
    }
    if (field == s_field) {
        return;
    }
    if (s_started) {
        (void)SDL_StopTextInput(window);
        s_started = 0;
        if (field == UI_RA_FIELD_NONE) {
            fprintf(stderr, "window: text input off\n");
        }
    }
    s_field = field;
    if (field == UI_RA_FIELD_NONE) {
        s_failed = 0; /* the next typing tries again */
        return;
    }
    if (!s_failed) {
        start(window, field);
    }
}

/* the clipboard's text into the field; the copy wiped before it is freed
   (it may be a password) */
static void paste(void)
{
    char *t;

    if (!SDL_HasClipboardText()) {
        return;
    }
    t = SDL_GetClipboardText();
    if (t == NULL) {
        return;
    }
    ui_settings_ra_text_input(t);
    for (volatile char *v = t; *v != '\0'; v++) {
        *v = 0;
    }
    SDL_free(t);
    fprintf(stderr, "window: the clipboard's text pasted into the field\n");
}

int window_text_event(SDL_Window *window, const SDL_Event *e)
{
    (void)window;
    if (e->type == SDL_EVENT_KEY_UP) {
        const unsigned sc = (unsigned)e->key.scancode;
        if (sc < SDL_SCANCODE_COUNT && s_taken[sc]) {
            s_taken[sc] = 0;
            return 1;
        }
        return 0;
    }
    if (!s_started) {
        return 0;
    }
    switch (e->type) {
    case SDL_EVENT_TEXT_INPUT:
        /* typed, or pasted with the system's own paste on a phone */
        ui_settings_ra_text_input(e->text.text);
        return 1;
    case SDL_EVENT_SCREEN_KEYBOARD_HIDDEN:
        /* on a phone: typing ends unless it shows again within four pumps
           (a field change stops and starts the text input) */
        if (PHONE) {
            s_hiddenWait = 4;
        }
        return 0;
    case SDL_EVENT_SCREEN_KEYBOARD_SHOWN:
        s_hiddenWait = 0;
        return 0;
    case SDL_EVENT_TEXT_EDITING:
    case SDL_EVENT_TEXT_EDITING_CANDIDATES:
        return 1; /* an input method's composition: its text comes as TEXT_INPUT */
    case SDL_EVENT_KEY_DOWN: {
        const SDL_Keycode key = e->key.key;
        const SDL_Keymod mod = e->key.mod;
        const unsigned sc = (unsigned)e->key.scancode;

        if ((key >= SDLK_F1 && key <= SDLK_F12) ||
            ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && (mod & SDL_KMOD_ALT) != 0)) {
            /* the window's keys (F11, F12), the shortcuts' function keys
               (F5, F9, F6 by default: the bindings read them), the
               fullscreen switch */
            return 0;
        }
        if (sc < SDL_SCANCODE_COUNT) {
            s_taken[sc] = 1;
        }
        if (key == SDLK_BACKSPACE) {
            ui_settings_ra_text_key(UI_RA_KEY_BACKSPACE);
        } else if (e->key.repeat) {
            /* a held key's repeats: Backspace alone repeats */
        } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
            ui_settings_ra_text_key(UI_RA_KEY_ENTER); /* a phone keyboard's Done too */
        } else if (key == SDLK_ESCAPE || key == SDLK_AC_BACK) {
            ui_settings_ra_text_key(UI_RA_KEY_ESCAPE);
        } else if (key == SDLK_TAB) {
            ui_settings_ra_text_key(UI_RA_KEY_TAB);
        } else if ((key == SDLK_V && (mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0) ||
                   (key == SDLK_INSERT && (mod & SDL_KMOD_SHIFT) != 0)) {
            paste();
        }
        return 1;
    }
    default:
        return 0;
    }
}
