/*
 * port/ui/settings_language.h
 *
 * The Main page's Language row on every disc (settings_language.c) and the
 * language names the Menu language row shares.  settings.c builds the page
 * and draws the value; these are its helpers, kept in their own file so
 * settings.c stays under the repository's 256 KiB file cap.
 *
 * The row's entries: on the European disc (port/core/region.h
 * has_game_language) the game's five languages (NonLinearCameraMove 2..6)
 * then the community translations; on every other disc the disc's own
 * language (its region row's ui_lang_default, named in that language) then
 * the community translations.  A community entry writes [game] text_language
 * (port/game/options.h ico_opt_text_language), the one key every disc reads;
 * the disc's own entry writes "".  Off the European disc the row never
 * touches the game's language word.
 */
#ifndef PORT_UI_SETTINGS_LANGUAGE_H
#define PORT_UI_SETTINGS_LANGUAGE_H

#ifdef __cplusplus
extern "C" {
#endif

/* The game's own language (NonLinearCameraMove, 2..6), -1 on a disc that
   has none (port/core/region.h has_game_language 0: every disc but the
   European one) */
int ui__game_language(void);
/* NonLinearCameraMove = game on a disc that has a language of its own;
   nothing on the others */
void ui__set_game_language(int game);
/* a UiLang's own name (port/ui/strings.h UI_STR_LANG_*: the Menu language
   row, the Language row's community entries and a disc's own language) */
const char *ui__menu_language_name(int lang);
/* the Language row's value: the name of the entry in force */
const char *ui__language_value(void);
/* the Language row's Left/Right (dir -1 or 1): the next entry, wrapping,
   written to [game] text_language (and on the European disc to the game's
   language and the system configuration's language).  settings.c applies
   the language and marks the config dirty */
void ui__language_step(int dir);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_LANGUAGE_H */
