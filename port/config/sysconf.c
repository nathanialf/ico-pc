/*
 * port/config/sysconf.c
 *
 * sceScfGetLanguage and friends (sysconf.h). The language is [game] language
 * when it is not "auto", else the host's locale. The PS2's console language
 * only preselects the boot menu's cursor (common/src/kanbanBoot.c, step 101:
 * the language screen still shows); the port skips that screen and uses
 * this value directly.
 */
#include "sysconf.h"
#include "clock.h"
#include "config.h"
#include "../core/region.h" /* the disc's region (fixed_60hz, has_game_language) */
#include <ctype.h>
#include <libscf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ICO_CONFIG_SDL
#include <SDL3/SDL_locale.h>
#endif

/* the host's answers asked once on the host's own stack (the file's end) */
static int host_primed(int set, int *lang, int *ja);

static const struct {
    const char *name;
    int code;
} languages[] = {
    {"en", ICO_SCF_LANGUAGE_ENGLISH}, {"fr", ICO_SCF_LANGUAGE_FRENCH},
    {"de", ICO_SCF_LANGUAGE_GERMAN},  {"it", ICO_SCF_LANGUAGE_ITALIAN},
    {"es", ICO_SCF_LANGUAGE_SPANISH},
};

int ico_scf_language_from_name(const char *name)
{
    size_t i;

    if (name == NULL) {
        return -1;
    }
    for (i = 0; i < sizeof(languages) / sizeof(languages[0]); i++) {
        const char *a = name;
        const char *b = languages[i].name;

        while (*a != '\0' && tolower((unsigned char)*a) == *b) {
            a++;
            b++;
        }
        if (*a == '\0' && *b == '\0') {
            return languages[i].code;
        }
    }
    return -1;
}

int ico_scf_language_from_locale(const char *locale)
{
    char lang[4];
    size_t n = 0;
    int code;

    if (locale == NULL) {
        return ICO_SCF_LANGUAGE_ENGLISH;
    }
    while (n < 3 && isalpha((unsigned char)locale[n])) {
        lang[n] = locale[n];
        n++;
    }
    lang[n] = '\0';
    if (n != 2 || isalpha((unsigned char)locale[n])) { /* "eng" is not "en" */
        return ICO_SCF_LANGUAGE_ENGLISH;
    }
    code = ico_scf_language_from_name(lang);
    return code >= 0 ? code : ICO_SCF_LANGUAGE_ENGLISH;
}

static const char *env_locale(void)
{
    static const char *const vars[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
    size_t i;

    for (i = 0; i < sizeof(vars) / sizeof(vars[0]); i++) {
        const char *v = getenv(vars[i]);

        if (v != NULL && v[0] != '\0' && strcmp(v, "C") != 0 && strcmp(v, "POSIX") != 0) {
            return v;
        }
    }
    return NULL;
}

int ico_sysconf_host_language(void)
{
#ifdef ICO_CONFIG_SDL
    int primedLang = -1, primedJa = 0;
    if (host_primed(0, &primedLang, &primedJa)) {
        return primedLang; /* asked before the boot: never SDL from a game fiber */
    }
    int n = 0;
    SDL_Locale **loc = SDL_GetPreferredLocales(&n);

    if (loc != NULL) {
        int i;
        int code = -1;

        /* the first preferred locale the game has a language for */
        for (i = 0; i < n && code < 0; i++) {
            code = ico_scf_language_from_name(loc[i]->language);
        }
        SDL_free(loc);
        if (code >= 0) {
            return code;
        }
    }
#endif
    return ico_scf_language_from_locale(env_locale());
}

int ico_sysconf_locale_is_japanese(const char *locale)
{
    return locale != NULL && (locale[0] == 'j' || locale[0] == 'J') &&
           (locale[1] == 'a' || locale[1] == 'A') && !isalpha((unsigned char)locale[2]);
}

int ico_sysconf_host_japanese(void)
{
#ifdef ICO_CONFIG_SDL
    int primedLang = -1, primedJa = 0;
    if (host_primed(0, &primedLang, &primedJa)) {
        return primedJa;
    }
    int n = 0;
    SDL_Locale **loc = SDL_GetPreferredLocales(&n);

    if (loc != NULL) {
        /* the first preferred locale: the system's own language */
        const int ja = n > 0 && loc[0] != NULL && ico_sysconf_locale_is_japanese(loc[0]->language);

        SDL_free(loc);
        if (n > 0) {
            return ja;
        }
    }
#endif
    return ico_sysconf_locale_is_japanese(env_locale());
}

static int cached = -1;

void ico_sysconf_reset(void)
{
    cached = -1;
}

int sceScfGetLanguage(void)
{
    ico_clock_timers_attach(); /* the first libscf call of the boot */
    if (cached < 0) {
        const char *cfg = ico_config_get_string("game.language", "auto");
        int code = ico_scf_language_from_name(cfg);

        if (code >= 0) {
            fprintf(stderr, "scf: language %d from [game] language = \"%s\"\n", code, cfg);
        } else {
            code = ico_sysconf_host_language();
            if (strcmp(cfg, "auto") != 0) {
                fprintf(stderr,
                        "scf: [game] language = \"%s\" is not one of auto, en, fr, de, "
                        "it, es\n",
                        cfg);
            }
            fprintf(stderr, "scf: language %d from the system locale\n", code);
        }
        cached = code;
    }
    return cached;
}

/* --- the boot screens' choices --------------------------------------------- */

int ico_scf_to_game_language(int scf)
{
    switch (scf) {
    case ICO_SCF_LANGUAGE_FRENCH:
        return ICO_GAME_LANGUAGE_FRENCH;
    case ICO_SCF_LANGUAGE_SPANISH:
        return ICO_GAME_LANGUAGE_SPANISH;
    case ICO_SCF_LANGUAGE_GERMAN:
        return ICO_GAME_LANGUAGE_GERMAN;
    case ICO_SCF_LANGUAGE_ITALIAN:
        return ICO_GAME_LANGUAGE_ITALIAN;
    default:
        return ICO_GAME_LANGUAGE_ENGLISH;
    }
}

int ico_game_to_scf_language(int game)
{
    switch (game) {
    case ICO_GAME_LANGUAGE_FRENCH:
        return ICO_SCF_LANGUAGE_FRENCH;
    case ICO_GAME_LANGUAGE_GERMAN:
        return ICO_SCF_LANGUAGE_GERMAN;
    case ICO_GAME_LANGUAGE_ITALIAN:
        return ICO_SCF_LANGUAGE_ITALIAN;
    case ICO_GAME_LANGUAGE_SPANISH:
        return ICO_SCF_LANGUAGE_SPANISH;
    default:
        return ICO_SCF_LANGUAGE_ENGLISH;
    }
}

void ico_sysconf_set_language(int scf)
{
    size_t i;

    for (i = 0; i < sizeof(languages) / sizeof(languages[0]); i++) {
        if (languages[i].code == scf) {
            ico_config_set_string("game.language", languages[i].name);
            cached = scf;
            return;
        }
    }
}

int ico_sysconf_video_mode(void)
{
    const char *v = ico_config_get_string("video.video_mode", NULL);

    if (v == NULL) {
        return -1;
    }
    if (strcmp(v, "pal50") == 0) {
        return 1;
    }
    if (strcmp(v, "60hz") == 0) {
        return 0;
    }
    fprintf(stderr, "scf: [video] video_mode = \"%s\" is not \"pal50\" or \"60hz\"\n", v);
    return -1;
}

void ico_sysconf_set_video_mode(int pal)
{
    ico_config_set_string("video.video_mode", pal ? "pal50" : "60hz");
}

int ico_boot_language(void)
{
    /* the Japanese game has no language word and no reader: its
       NonLinearCameraMove stays 0 (region.h has_game_language) */
    if (!ico_region_cur()->has_game_language) {
        return 0;
    }
    return ico_scf_to_game_language(sceScfGetLanguage());
}

int ico_boot_video_mode(void)
{
    static int said;
    int v;

    if (ico_region_cur()->fixed_60hz) {
        /* the disc has no 50 Hz mode (the Japanese one): 60 Hz whatever
           the setting says */
        if (!said && ico_sysconf_video_mode() == 1) {
            said = 1;
            fprintf(stderr, "scf: [video] video_mode = \"pal50\" is ignored on %s (%s): 60 Hz\n",
                    ico_region_cur()->disc_id, ico_region_cur()->slug);
        }
        return 0;
    }
    v = ico_sysconf_video_mode();
    return v >= 0 ? v : 0;
}

/* minutes east of GMT; the clock sceCdReadClock reports is already local */
int sceScfGetTimeZone(void)
{
    return 0;
}

int sceScfGetSummerTime(void)
{
    return 0;
}

/* --- the host's locale asked before the boot ------------------------------- */

/* set 1: keep *lang and *ja; 0: give them back when kept (1), else 0 */
static int host_primed(int set, int *lang, int *ja)
{
    static int s_primed, s_lang, s_ja;

    if (set) {
        s_lang = *lang;
        s_ja = *ja;
        s_primed = 1;
        return 1;
    }
    if (s_primed) {
        *lang = s_lang;
        *ja = s_ja;
    }
    return s_primed;
}

void ico_sysconf_host_prime(void)
{
    int lang = ico_sysconf_host_language();
    int ja = ico_sysconf_host_japanese();

    (void)host_primed(1, &lang, &ja);
    fprintf(stderr,
            "scf: the system's locale asked before the boot, on the host's own stack (the "
            "game's sceScfGetLanguage runs on a fiber, where Android refuses Java calls): "
            "language %d, Japanese %s\n",
            lang, ja ? "yes" : "no");
}

int ico_start_frame_height(const struct IcoRegionInfo *disc)
{
    if (disc != NULL && disc->fixed_60hz) {
        return 448;
    }
    return ico_sysconf_video_mode() == 1 ? 512 : 448;
}
