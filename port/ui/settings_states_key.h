/*
 * port/ui/settings_states_key.h
 *
 * The Quick save shortcut in play (Remap controls' Quick save row, F7 at
 * first): the pause menu opened as Start opens it, the state asked for on it
 * once it stands (the same paused point as a save by hand: the game's threads
 * wait where they wait in any pause), then back into the game as the pause
 * menu's Back goes.
 *
 * The player sees the game's picture stand still, not the menu: it opens and
 * closes without its fades (layout_texture.h lt_set_fade_mode) and is not
 * drawn (layout_ext.h lt_ext_set_hidden).  It takes no button, stick or
 * pointer and plays no sound.  With nothing to wait for the game stands for
 * four ticks: the layouts change at a tick's end and their first tick comes
 * after it, into the menu and out again, and the save is made between.  What
 * makes it longer is what a save needs: the disc and the memory card at rest,
 * the save before it written.  The state's picture is not waited for: it is
 * the frame before the menu, read and written while the game goes on.
 *
 * The host (main_host.c over port/game/state_host.c) knows the rules, makes
 * the state and shows the notices; without one the shortcut does nothing.
 * window_shortcuts.c calls it, once a pump; the pause menu's proc
 * (settings_pause_rows.c ui__ach_key_pause) is the step on the menu.
 */
#ifndef PORT_UI_SETTINGS_STATES_KEY_H
#define PORT_UI_SETTINGS_STATES_KEY_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct UiStateKeyHost {
    /* before the pause: 1 when no state can be made for a reason a pause
       does not end (its notice shown), so the game is not paused for it */
    int (*refused)(void);
    /* on the pause menu: NULL when a save asked for now is made at once, else
       what it waits for, a text that stays, for the log */
    const char *(*waits)(void);
    /* asks for the save; the result is the host's notice, a refusal's too */
    void (*save)(void);
    /* 1 until the save asked for was made or refused */
    int (*waiting)(void);
} UiStateKeyHost;

void ui_state_key_set_host(const UiStateKeyHost *host);

/* Ticks the pause menu has to come up after Start's tap (two steps long,
   mouse_look.h): past them the game did not take it */
#define UI_STATE_KEY_PAUSE_TICKS 10
/* Ticks the menu waits (the disc, the card, the last save), about a
   second, before the save is asked for all the same, its refusal then shown */
#define UI_STATE_KEY_WAIT_TICKS 30

/* The shortcut pressed; startOpensPause: play, where Start pauses
   (mouse_look.h ico_start_opens_pause).  1: the caller taps Start and the
   rest follows by itself.  0: nothing to tap (the save asked for as it is,
   on the pause menu or a page over it, or where the host's rules refuse
   it; or the press ignored). */
int ui_state_key_press(int startOpensPause);
/* 1 from a press in play until the game is back in play: no other shortcut
   acts then */
int ui_state_key_busy(void);
/* Once a pump: a pause menu that did not come up (the save is asked for
   all the same, for its notice), a menu left otherwise */
void ui_state_key_tick(void);
/* The pause menu's proc, its fade-in done, before the menu's own reads the
   pad */
void ui__state_key_pause(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_STATES_KEY_H */
