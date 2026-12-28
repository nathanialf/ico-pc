/*
 * port/game/test/game_speed_test.c
 *
 * Game speed and Fast forward's switch (port/game/game_speed.h) over a config
 * file of the test's: 1x and 2x without keys, each value, values outside
 * read as the default; the row's step around both ways, and what it only
 * passed not taken as the choice; the switch between
 * 1x and the speed chosen last, the choice kept over a save and a reload,
 * also where only the speed in force was in the file; ico_opt_reload reads
 * both again; neither key in ICO_SIM_KEYS (a text scan of sim_keys.c), so no
 * state and no pad recording depends on them.  CPU only.
 */
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "game_speed.h"
#include "options.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static const char kFile[] = "game_speed_test.toml";

static void use(const char *text)
{
    FILE *f = fopen(kFile, "wb");

    CHECK(f != NULL);
    if (f != NULL) {
        fputs(text, f);
        fclose(f);
    }
    ico_config_reset(kFile, "");
    ico_opt_reload();
}

static void again(void)
{
    CHECK(ico_config_save() == 0);
    ico_config_reset(kFile, "");
    ico_opt_reload();
}

int main(void)
{
    use("version = 1\n");
    CHECK(ico_game_speed() == 1 && ico_game_speed_fast() == 2);
    /* the switch, before anything was chosen */
    CHECK(ico_game_speed_toggle() == 2 && ico_game_speed() == 2);
    CHECK(ico_config_get_int("gameplay.game_speed", 0) == 2);
    CHECK(ico_game_speed_toggle() == 1);
    /* the row, around both ways */
    for (int want = 2; want <= 4; want++) {
        ico_game_speed_step(1);
        CHECK(ico_game_speed() == want && ico_game_speed_fast() == 2);
    }
    ico_game_speed_step(1);
    /* left at 1x: 3x and 4x were only passed */
    ico_game_speed_settle();
    CHECK(ico_game_speed() == 1 && ico_game_speed_fast() == 2);
    ico_game_speed_step(-1);
    CHECK(ico_game_speed() == 4);
    /* left at 4x, then to 1x and left again */
    ico_game_speed_settle();
    CHECK(ico_game_speed_fast() == 4);
    ico_game_speed_step(1);
    ico_game_speed_settle();
    CHECK(ico_game_speed() == 1 && ico_game_speed_fast() == 4);
    ico_game_speed_step(-1);
    ico_game_speed_step(-1);
    CHECK(ico_game_speed() == 3);
    ico_game_speed_settle();
    /* the choice outlives the switch and the run */
    CHECK(ico_game_speed_toggle() == 1);
    again();
    CHECK(ico_game_speed() == 1 && ico_game_speed_fast() == 3);
    CHECK(ico_game_speed_toggle() == 3);
    /* set: the nearest value */
    ico_game_speed_set(9, ICO_GAME_SPEED_BY_MENU);
    CHECK(ico_game_speed() == 4);
    ico_game_speed_set(-2, ICO_GAME_SPEED_BY_MENU);
    CHECK(ico_game_speed() == 1);

    /* a file with the speed in force alone */
    use("version = 1\n[gameplay]\ngame_speed = 3\n");
    CHECK(ico_game_speed() == 3 && ico_game_speed_fast() == 3);
    use("version = 1\n[gameplay]\ngame_speed = 3\n");
    CHECK(ico_game_speed_toggle() == 1);
    again();
    CHECK(ico_game_speed() == 1 && ico_game_speed_toggle() == 3);
    /* values outside */
    use("version = 1\n[gameplay]\ngame_speed = 0\nfast_forward_speed = 1\n");
    CHECK(ico_game_speed() == 1 && ico_game_speed_fast() == 2);
    use("version = 1\n[gameplay]\ngame_speed = 40\nfast_forward_speed = 5\n");
    CHECK(ico_game_speed() == 1 && ico_game_speed_fast() == 2);

    {
        static char src[262144];
        FILE *f = fopen(ICO_SIM_KEYS_SRC, "rb");

        CHECK(f != NULL);
        if (f != NULL) {
            src[fread(src, 1, sizeof(src) - 1, f)] = '\0';
            fclose(f);
        }
        CHECK(strstr(src, "gameplay.zoom_type") != NULL);
        CHECK(strstr(src, "gameplay.game_speed") == NULL &&
              strstr(src, "gameplay.fast_forward_speed") == NULL);
    }
    ico_config_reset(NULL, NULL);
    remove(kFile);
    if (failures) {
        fprintf(stderr, "game_speed_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("game_speed_test: ok\n");
    return 0;
}
