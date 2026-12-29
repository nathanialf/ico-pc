/*
 * port/ui/settings_language.c
 *
 * The Language row's entries, value and step on every disc, and the
 * language names (settings_language.h).
 */
#include "settings_language.h"

#include <stdio.h>

#include "config.h"         /* ico_config_set_string */
#include "options.h"        /* [game] text_language, the config names */
#include "strings.h"        /* UiLang, UI_STR_LANG_* */
#include "sysconf.h"        /* ICO_GAME_LANGUAGE_ENGLISH, the system language */
#include "ui_lang.h"        /* ui_settings_text_language */
#include "../core/region.h" /* has_game_language, ui_lang_default */

extern int NonLinearCameraMove; /* the game's language, 2..6 (European disc) */

int ui__game_language(void)
{
    return ico_region_cur()->has_game_language ? NonLinearCameraMove : -1;
}

void ui__set_game_language(int game)
{
    if (ico_region_cur()->has_game_language) {
        NonLinearCameraMove = game;
    }
}

const char *ui__menu_language_name(int lang)
{
    static const int ids[UI_LANG_TABLES] = {
        UI_STR_LANG_EN,    UI_STR_LANG_FR,        UI_STR_LANG_DE,          UI_STR_LANG_IT,
        UI_STR_LANG_ES,    UI_STR_LANG_JA,        UI_STR_LANG_KO,          UI_STR_LANG_ZH,
        UI_STR_LANG_ZH_CN, UI_STR_LANG_RU_BOBTTZ, UI_STR_LANG_RU_COBRA838, UI_STR_LANG_PT_BR};
    return ui_str((UiStrId)ids[lang >= 0 && lang < UI_LANG_TABLES ? lang : 0]);
}

/* the entries before the community translations: the game's five
   (NonLinearCameraMove 2..6 as the boot's step 102 stores it) on the
   European disc, else the disc's own language alone */
static int ownEntries(void)
{
    return ico_region_cur()->has_game_language ? 5 : 1;
}

/* the UiLang an own entry names: the game's language (en..es, UiLang 0..4)
   on the European disc, else the disc's (ui_lang_default: English, Japanese,
   Korean, Traditional Chinese or Simplified Chinese) */
static int ownLang(int entry)
{
    const int disc = ico_region_cur()->ui_lang_default;
    return ico_region_cur()->has_game_language ? entry
                                               : (disc >= 0 && disc < UI_LANG_COUNT ? disc : 0);
}

static int languageEntry(void)
{
    const int text = ui_settings_text_language();
    if (text >= 0) {
        return ownEntries() + text - UI_LANG_COMMUNITY_FIRST;
    }
    const int i = ui__game_language() - ICO_GAME_LANGUAGE_ENGLISH;
    return i < 0 || i > 4 ? 0 : i;
}

static const char *languageEntryName(int entry)
{
    const int own = ownEntries();
    return ui__menu_language_name(entry >= own ? UI_LANG_COMMUNITY_FIRST + entry - own
                                               : ownLang(entry));
}

const char *ui__language_value(void)
{
    return languageEntryName(languageEntry());
}

/* the game's language (European disc) and [game] text_language for entry (a
   community entry keeps the English disc data there: the subtitle files,
   the menu sheets, the saves' language byte; on the other discs the disc's
   own data, which the row never changes) */
static void setLanguageEntry(int entry)
{
    const int own = ownEntries();
    const int text = entry >= own ? UI_LANG_COMMUNITY_FIRST + entry - own : -1;
    ui__set_game_language(ICO_GAME_LANGUAGE_ENGLISH + (entry >= own ? 0 : entry));
    ico_opt_set_text_language(text);
    ico_config_set_string("game.text_language", ico_opt_text_language_name(text));
    fprintf(stderr, "settings: Language %s (game language %d, [game] text_language \"%s\")\n",
            ico_opt_ui_language_name(entry >= own ? text : ownLang(entry)), ui__game_language(),
            ico_opt_text_language_name(text));
}

void ui__language_step(int dir)
{
    /* as kanbanBoot.c step 102 stores it; the game's text and subtitles
       follow at their next load, the port's strings at once while the menu
       language is Auto; a community entry's menu words and subtitles at once
       (it draws them over the disc's data) */
    const int n = ownEntries() + UI_LANG_COMMUNITY_COUNT;
    const int i = ui__game_language() - ICO_GAME_LANGUAGE_ENGLISH;
    const int own = ico_region_cur()->has_game_language;
    /* a game language outside the five (a state's) starts again at English */
    setLanguageEntry(own && ui_settings_text_language() < 0 && (i < 0 || i > 4)
                         ? 0
                         : ((languageEntry() + dir) % n + n) % n);
    if (own) {
        ico_sysconf_set_language(ico_game_to_scf_language(ui__game_language()));
    }
}
