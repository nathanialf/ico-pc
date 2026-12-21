/*
 * port/input/test/pad_kind_test.c
 *
 * ctest pad_kind: the kind of controller pressed last (pad_kind.c), the
 * button pictures' Auto input.  Every value of SDL 3.4.18's
 * SDL_GamepadType (mirrored in pad_kind.h, checked against SDL by
 * input_sdl.c's _Static_asserts) to its kind (GameCube and a single
 * Joy-Con their own, for the sets Auto chooses for them; PS4 and PS5 the
 * PlayStation 4 / 5 kind, PS3 PlayStation) and the pictures
 * Auto names for each kind; the id table (the Stadia controller and the
 * Amazon Luna controller over USB and Bluetooth, before the type; ids it
 * has no row for, the Fire game controller's among them, left to the
 * type); values out of range, and the
 * kind the reported presses leave (keyboard, mouse and touch give
 * PlayStation), with the changes counted once per change; whether the
 * last press came from a controller (ico_input_last_press_from_pad: not
 * before any, not after a key, a mouse button or a touch).
 */
#include <stdio.h>
#include <string.h>

#include "input.h"
#include "pad_kind.h"

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            s_fail++;                                                                              \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                   \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fputc('\n', stderr);                                                                   \
        }                                                                                          \
    } while (0)

int main(void)
{
    static const struct {
        int type, kind;
        const char *name;
    } kTable[] = {
        {ICO_SDLPAD_UNKNOWN, ICO_PAD_KIND_PLAYSTATION, "unknown"},
        {ICO_SDLPAD_STANDARD, ICO_PAD_KIND_PLAYSTATION, "standard"},
        {ICO_SDLPAD_XBOX360, ICO_PAD_KIND_XBOX, "xbox360"},
        {ICO_SDLPAD_XBOXONE, ICO_PAD_KIND_XBOX, "xboxone"},
        {ICO_SDLPAD_PS3, ICO_PAD_KIND_PLAYSTATION, "ps3"},
        {ICO_SDLPAD_PS4, ICO_PAD_KIND_PS45, "ps4"},
        {ICO_SDLPAD_PS5, ICO_PAD_KIND_PS45, "ps5"},
        {ICO_SDLPAD_NINTENDO_SWITCH_PRO, ICO_PAD_KIND_NINTENDO, "switch_pro"},
        {ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_LEFT, ICO_PAD_KIND_JOYCON, "joycon_left"},
        {ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_RIGHT, ICO_PAD_KIND_JOYCON, "joycon_right"},
        {ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_PAIR, ICO_PAD_KIND_NINTENDO, "joycon_pair"},
        {ICO_SDLPAD_GAMECUBE, ICO_PAD_KIND_GAMECUBE, "gamecube"},
        {ICO_SDLPAD_STEAM, ICO_PAD_KIND_XBOX, "steam"},
    };

    const int n = (int)(sizeof(kTable) / sizeof(kTable[0]));

    /* SDL_GAMEPAD_TYPE_COUNT values (UNKNOWN .. STEAM), each once, in order */
    CHECK(n == ICO_SDLPAD_COUNT, "%d rows for %d types", n, ICO_SDLPAD_COUNT);
    for (int i = 0; i < n; i++) {
        CHECK(kTable[i].type == i, "row %d is type %d", i, kTable[i].type);
        CHECK(ico_pad_kind_of_sdl_type(kTable[i].type) == kTable[i].kind, "type %s: kind %s",
              kTable[i].name, ico_pad_kind_name(ico_pad_kind_of_sdl_type(kTable[i].type)));
        const char *nm = ico_pad_sdl_type_name(kTable[i].type);
        CHECK(nm[0] == kTable[i].name[0] && nm[1] == kTable[i].name[1], "type %d named %s", i, nm);
    }
    static const int kOut[] = {-1, ICO_SDLPAD_COUNT, 99};
    for (int i = 0; i < 3; i++) {
        CHECK(ico_pad_kind_of_sdl_type(kOut[i]) == ICO_PAD_KIND_PLAYSTATION,
              "type %d out of range: PlayStation", kOut[i]);
        CHECK(ico_pad_sdl_type_name(kOut[i])[0] == '?', "type %d out of range: ?", kOut[i]);
    }
    CHECK(ico_pad_kind_name(ICO_PAD_KIND_XBOX)[0] == 'X' &&
              ico_pad_kind_name(ICO_PAD_KIND_COUNT)[0] == '?' && ico_pad_kind_name(-1)[0] == '?',
          "the kind names");
    /* the pictures Auto names (pad_glyphs.c kStyleName's words) */
    static const char *const kPictures[ICO_PAD_KIND_COUNT] = {
        "PlayStation",       "Xbox",
        "Nintendo",          "GameCube",
        "Sideways Joy-Con",  "Sideways Joy-Con",
        "PlayStation 4 / 5", "Stadia",
        "Amazon Luna",       "NVIDIA SHIELD"};
    /* an open pad's mapping: a single Joy-Con without shoulder buttons
       (Android's SDL puts SL and SR on paddles) is the kind of its own,
       every other type as by its type alone, shoulders or not */
    for (int t = -1; t <= ICO_SDLPAD_COUNT; t++) {
        const int joy = t == ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_LEFT ||
                        t == ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_RIGHT;
        CHECK(ico_pad_kind_of_sdl(t, 1, 0, 0) == ico_pad_kind_of_sdl_type(t),
              "type %d with shoulders: its type's kind", t);
        CHECK(ico_pad_kind_of_sdl(t, 0, 0, 0) ==
                  (joy ? ICO_PAD_KIND_JOYCON_NO_SHOULDERS : ico_pad_kind_of_sdl_type(t)),
              "type %d without shoulders: kind %d", t, ico_pad_kind_of_sdl(t, 0, 0, 0));
    }

    /* the id table: the Stadia controller (18d1:9400), the Amazon Luna
       controller (1949:0419 over USB, 0171:0419 over Bluetooth, 1949:041a
       SDL's Xbox 360 type) and the NVIDIA SHIELD controller (0955:7210,
       0955:7214, the streaming controller 0955:b400; another NVIDIA
       product is no row) whatever SDL's type says (with shoulders or
       not); the ids of a pad the table has no row for leave the type's
       kind (an Xbox 360 pad of Amazon's vendor, a PS4 pad, Google's vendor
       with another product, the products swapped) */
    static const struct {
        int vendor, product, kind;
    } kIds[] = {
        {0x18d1, 0x9400, ICO_PAD_KIND_STADIA},
        {0x1949, 0x0419, ICO_PAD_KIND_LUNA},
        {0x0171, 0x0419, ICO_PAD_KIND_LUNA},
        {0x1949, 0x041a, ICO_PAD_KIND_LUNA},
        {0x0955, 0x7210, ICO_PAD_KIND_SHIELD},
        {0x0955, 0x7214, ICO_PAD_KIND_SHIELD},
        {0x0955, 0xb400, ICO_PAD_KIND_SHIELD},
        {0x0955, 0x7212, -1},
        {0x1949, 0x0402, -1},
        {0x054c, 0x09cc, -1},
        {0x18d1, 0x9401, -1},
        {0x9400, 0x18d1, -1},
        {0, 0, -1},
    };

    for (int i = 0; i < (int)(sizeof(kIds) / sizeof(kIds[0])); i++) {
        const int v = kIds[i].vendor, p = kIds[i].product;
        CHECK(ico_pad_kind_of_ids(v, p) == kIds[i].kind, "ids %04x:%04x: kind %d, not %d", v, p,
              ico_pad_kind_of_ids(v, p), kIds[i].kind);
        for (int t = 0; t < ICO_SDLPAD_COUNT; t++) {
            const int want = kIds[i].kind >= 0 ? kIds[i].kind : ico_pad_kind_of_sdl(t, 1, 0, 0);
            CHECK(ico_pad_kind_of_sdl(t, 1, v, p) == want &&
                      ico_pad_kind_of_sdl(t, 0, v, p) ==
                          (kIds[i].kind >= 0 ? kIds[i].kind : ico_pad_kind_of_sdl(t, 0, 0, 0)),
                  "ids %04x:%04x, type %d: kind %d", v, p, t, ico_pad_kind_of_sdl(t, 1, v, p));
        }
    }
    CHECK(strcmp(ico_pad_kind_name(ICO_PAD_KIND_PS45), "PlayStation 4 / 5") == 0 &&
              strcmp(ico_pad_kind_name(ICO_PAD_KIND_STADIA), "Stadia") == 0 &&
              strcmp(ico_pad_kind_name(ICO_PAD_KIND_LUNA), "Luna") == 0 &&
              strcmp(ico_pad_kind_name(ICO_PAD_KIND_SHIELD), "NVIDIA SHIELD") == 0,
          "the new kinds named: %s, %s, %s", ico_pad_kind_name(ICO_PAD_KIND_PS45),
          ico_pad_kind_name(ICO_PAD_KIND_STADIA), ico_pad_kind_name(ICO_PAD_KIND_LUNA));
    CHECK(ico_pad_kind_name(ICO_PAD_KIND_JOYCON_NO_SHOULDERS)[8] == 'w',
          "the kind without shoulders named: %s",
          ico_pad_kind_name(ICO_PAD_KIND_JOYCON_NO_SHOULDERS));
    for (int k = -1; k <= ICO_PAD_KIND_COUNT; k++) {
        const char *want = k >= 0 && k < ICO_PAD_KIND_COUNT ? kPictures[k] : "PlayStation";
        const char *got = ico_pad_kind_pictures_name(k);
        int same = 1;
        for (int c = 0; same && (want[c] || got[c]); c++) {
            same = want[c] == got[c];
        }
        CHECK(same, "kind %d: Auto's pictures %s, not %s", k, got, want);
    }

    /* the presses: before any, PlayStation */
    ico_pad_kind_reset();
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_PLAYSTATION && ico_pad_kind_changes() == 0,
          "PlayStation before any press");
    CHECK(!ico_input_last_press_from_pad(), "no controller press before any press");
    ico_input_note_pad_kind(ICO_PAD_KIND_PLAYSTATION, "keyboard");
    CHECK(ico_pad_kind_changes() == 0, "the keyboard first: no change");
    CHECK(!ico_input_last_press_from_pad(), "the keyboard: not a controller");
    ico_input_note_pad_kind(ICO_PAD_KIND_PLAYSTATION, "ps3");
    CHECK(ico_pad_kind_changes() == 0 && ico_input_last_press_from_pad(),
          "a PS3 pad's press: a controller, the kind unchanged");
    ico_input_note_pad_kind(ICO_PAD_KIND_PLAYSTATION, "keyboard");
    CHECK(!ico_input_last_press_from_pad(), "the keyboard again: not a controller");
    ico_input_note_pad_kind(ico_pad_kind_of_sdl_type(ICO_SDLPAD_XBOXONE), "xboxone");
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_XBOX && ico_pad_kind_changes() == 1,
          "an Xbox One pad's press: Xbox");
    CHECK(ico_input_last_press_from_pad(), "an Xbox One pad's press: a controller");
    ico_input_note_pad_kind(ico_pad_kind_of_sdl_type(ICO_SDLPAD_STEAM), "steam");
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_XBOX && ico_pad_kind_changes() == 1,
          "a Steam pad after it: Xbox still, no change");
    ico_input_note_pad_kind(ICO_PAD_KIND_PLAYSTATION, "touch");
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_PLAYSTATION && ico_pad_kind_changes() == 2,
          "a touch: PlayStation");
    CHECK(!ico_input_last_press_from_pad(), "a touch: not a controller");
    ico_input_note_pad_kind(ico_pad_kind_of_sdl_type(ICO_SDLPAD_NINTENDO_SWITCH_PRO), "switch_pro");
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_NINTENDO && ico_pad_kind_changes() == 3,
          "a Switch Pro Controller: Nintendo");
    ico_input_note_pad_kind(ICO_PAD_KIND_PLAYSTATION, "mouse");
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_PLAYSTATION, "a mouse button: PlayStation");
    CHECK(!ico_input_last_press_from_pad(), "a mouse button: not a controller");
    ico_input_note_pad_kind(ico_pad_kind_of_sdl_type(ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_LEFT),
                            "joycon_left");
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_JOYCON && ico_pad_kind_changes() == 5,
          "a single Joy-Con: Joy-Con");
    ico_input_note_pad_kind(ico_pad_kind_of_sdl(ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_LEFT, 0, 0, 0),
                            "joycon_left");
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_JOYCON_NO_SHOULDERS &&
              ico_pad_kind_changes() == 6,
          "a single Joy-Con whose SL and SR are paddles: Joy-Con without shoulders");
    ico_input_note_pad_kind(ico_pad_kind_of_sdl_type(ICO_SDLPAD_GAMECUBE), "gamecube");
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_GAMECUBE && ico_pad_kind_changes() == 7,
          "a GameCube controller: GameCube");
    ico_input_note_pad_kind(ico_pad_kind_of_sdl_type(ICO_SDLPAD_PS5), "ps5");
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_PS45 && ico_pad_kind_changes() == 8,
          "a PS5 pad: PlayStation 4 / 5");
    ico_input_note_pad_kind(ico_pad_kind_of_sdl(ICO_SDLPAD_XBOX360, 1, 0x1949, 0x0419), "xbox360");
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_LUNA && ico_pad_kind_changes() == 9,
          "a Luna pad (SDL's Xbox 360 type): Luna");
    ico_input_note_pad_kind(ico_pad_kind_of_sdl(ICO_SDLPAD_XBOX360, 1, 0x0955, 0x7214), "xbox360");
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_SHIELD && ico_pad_kind_changes() == 10,
          "an NVIDIA SHIELD controller (SDL's Xbox 360 type): NVIDIA SHIELD");
    ico_input_note_pad_kind(ICO_PAD_KIND_COUNT, NULL);
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_PLAYSTATION, "a kind out of range");
    /* 250 changes: the counter counts each (the log writes 8, then every 100th) */
    ico_pad_kind_reset();
    for (int i = 0; i < 250; i++) {
        ico_input_note_pad_kind(i % 2 ? ICO_PAD_KIND_PLAYSTATION : ICO_PAD_KIND_XBOX, "test");
    }
    CHECK(ico_pad_kind_changes() == 250, "%u changes", ico_pad_kind_changes());
    ico_pad_kind_reset();
    CHECK(!ico_input_last_press_from_pad(), "a fresh start: no controller press");

    if (s_fail) {
        fprintf(stderr, "pad_kind_test: %d failures\n", s_fail);
        return 1;
    }
    printf("pad_kind_test: ok\n");
    return 0;
}
