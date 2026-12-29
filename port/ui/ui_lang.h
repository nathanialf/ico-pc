/*
 * port/ui/ui_lang.h
 *
 * The language of the port's own text (strings.h UiLang) from the player's
 * choice and the running disc: [ui] language (port/game/options.h
 * ico_opt_ui_language), the Settings menu's Menu language row.
 */
#ifndef PORT_UI_UI_LANG_H
#define PORT_UI_UI_LANG_H

#include "strings.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The language the port's text is in now: the [ui] language the player
   chose ("en" .. "zh-cn", "ru-bobttz", "ru-cobra838", "pt-br"), else ("auto",
   the default) the community translation in force on any disc
   (ui_settings_text_language), else the disc's: its region row's
   ui_lang_default (port/core/region.h: Japanese on the Japanese disc),
   else the game's language (NonLinearCameraMove) on a disc whose game
   picks one (IcoRegionInfo.has_game_language: the European disc), else
   English.  The host's system language is not consulted: the disc and the
   Language row decide.  Reads the game's language word each call, so a
   change of the game's Language row is followed. */
UiLang ui_settings_resolve_language(void);

/* The same rule over its inputs (the tests' and the function's): choice
   ico_opt_ui_language's value (-1 auto, else a UiLang), discLang the
   region's ui_lang_default (a UiLang, or -1: the disc names none),
   hasGameLanguage the region's has_game_language, gameLanguage the game's
   language number (2..6). */
UiLang ui_lang_resolve(int choice, int discLang, int hasGameLanguage, int gameLanguage);

/* The community translation in force (strings.h UI_LANG_COMMUNITY_FIRST ..),
   or -1: [game] text_language (port/game/options.h ico_opt_text_language),
   one key for every disc.  On a disc whose game has no language of its own
   (has_game_language 0: the North American disc, the August 2001 preview,
   the June 2001 demo, the Japanese, Korean, Asian and mainland Chinese discs) it is in force
   whenever set, drawn over the disc's own data; on the European disc only
   while the game's language is English (NonLinearCameraMove 2: the
   translation is drawn over the English disc data, its subtitle files,
   menu sheets and saves), and -1 with French, German, Italian or Spanish,
   which keep the disc's pictures. */
int ui_settings_text_language(void);
/* The same rule over its inputs: textLang ico_opt_text_language's value,
   hasGameLanguage and gameLanguage as above. */
int ui_lang_text_resolve(int textLang, int hasGameLanguage, int gameLanguage);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_UI_LANG_H */
