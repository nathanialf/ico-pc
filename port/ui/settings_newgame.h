/*
 * port/ui/settings_newgame.h
 *
 * The New Game screen (settings_newgame.c; its public side is settings.h's
 * ui_new_game_screen_*), built and reset by settings.c with the menus, and
 * the few calls of settings.c's it builds with.  Kept in its own file so
 * settings.c stays under the repository's 256 KiB file cap.
 */
#ifndef PORT_UI_SETTINGS_NEWGAME_H
#define PORT_UI_SETTINGS_NEWGAME_H

#ifdef __cplusplus
extern "C" {
#endif

/* the notes' text size (settings.c NOTE_SIZE) */
#define UI__NOTE_SIZE 19.0f

/* settings.c's: a port layout over rows first .. last - 1 run by proc with
   the cursor on def (its fades and shade as every Settings page's), and a
   note row's text from a string id, wrapped as the pages' notes are */
int ui__settings_add_layout(int first, int last, float colA, int (*proc)(int, int), int def);
void ui__settings_set_note(int row, int strId);
/* settings.c's: the Customize page's layout, it and its three pages on
   their first rows (the New Game screen's Customize row opens it) */
int ui__settings_open_customize(void);

/* the screen's rows and layout, built after the pages (ui_settings_install) */
void ui__newgame_build(void);
/* forgets them (ui_settings_reset) */
void ui__newgame_reset(void);
/* Customize's Back: the screen's layout, its cursor on Customize */
int ui__newgame_customize_back(void);

/* Customize's Mirror mode and New Game+ rows (UI_OPT_NEWGAME_MIRROR,
   UI_OPT_NEWGAME_PLUS), for every difficulty.  Their choices live here, not
   in the draft: reset by ui_new_game_screen_enter (Mirror mode Off, New
   Game+ On from a finished save), applied at Start.  ui__newgame_opt: one
   of the two; ui__newgame_value: Off (0) or On (1), the screen's choice, or
   with journey the game's own (the run's mirror value, gFlagGameClear) for
   the pause menu's read-only view; ui__newgame_step: toggles the choice
   (logged "newgame: Customize: Mirror mode on (Difficulty stays normal)",
   the first 8 then every 100th), the draft and its mode untouched. */
int ui__newgame_opt(int opt);
int ui__newgame_value(int opt, int journey);
void ui__newgame_step(int opt);
/* the title belongs to no journey (ui_settings_title_mask, each title
   tick): on the North American disc, the August 2001 preview and the June
   2001 demo, whose game never sets gFlagGameClear and keeps it in no save
   (New Game+ there is this screen's, kept per save slot by
   port/game/options.h ico_new_game_plus_slot_*), a journey's flag is
   cleared, so the screen starts Off and a Continue takes the save's own;
   logged "newgame: the title: New Game+ off (<disc id>)".  The other discs
   keep the game's own rule (op.c, layout_action.c): nothing here. */
void ui__newgame_title(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_NEWGAME_H */
