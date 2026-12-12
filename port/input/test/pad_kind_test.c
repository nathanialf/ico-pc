/*
 * port/input/test/pad_kind_test.c
 *
 * ctest pad_kind: the kind of controller pressed last (pad_kind.c), the
 * button pictures' Auto input.  Every value of SDL 3.4.18's
 * SDL_GamepadType (mirrored in pad_kind.h, checked against SDL by
 * input_sdl.c's _Static_asserts) to its kind (GameCube and a single
 * Joy-Con their own, for the sets Auto chooses for them) and the pictures
 * Auto names for each kind, values out of range, and the
 * kind the reported presses leave (keyboard, mouse and touch give
 * PlayStation), with the changes counted once per change; whether the
 * last press came from a controller (ico_input_last_press_from_pad: not
 * before any, not after a key, a mouse button or a touch).
 */
#include <stdio.h>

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
        {ICO_SDLPAD_PS4, ICO_PAD_KIND_PLAYSTATION, "ps4"},
        {ICO_SDLPAD_PS5, ICO_PAD_KIND_PLAYSTATION, "ps5"},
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
        "PlayStation", "Xbox", "Nintendo", "GameCube", "Sideways Joy-Con", "Sideways Joy-Con"};
    /* an open pad's mapping: a single Joy-Con without shoulder buttons
       (Android's SDL puts SL and SR on paddles) is the kind of its own,
       every other type as by its type alone, shoulders or not */
    for (int t = -1; t <= ICO_SDLPAD_COUNT; t++) {
        const int joy = t == ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_LEFT ||
                        t == ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_RIGHT;
        CHECK(ico_pad_kind_of_sdl(t, 1) == ico_pad_kind_of_sdl_type(t),
              "type %d with shoulders: its type's kind", t);
        CHECK(ico_pad_kind_of_sdl(t, 0) ==
                  (joy ? ICO_PAD_KIND_JOYCON_NO_SHOULDERS : ico_pad_kind_of_sdl_type(t)),
              "type %d without shoulders: kind %d", t, ico_pad_kind_of_sdl(t, 0));
    }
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
    ico_input_note_pad_kind(ICO_PAD_KIND_PLAYSTATION, "ps5");
    CHECK(ico_pad_kind_changes() == 0 && ico_input_last_press_from_pad(),
          "a PS5 pad's press: a controller, the kind unchanged");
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
    ico_input_note_pad_kind(ico_pad_kind_of_sdl(ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_LEFT, 0),
                            "joycon_left");
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_JOYCON_NO_SHOULDERS &&
              ico_pad_kind_changes() == 6,
          "a single Joy-Con whose SL and SR are paddles: Joy-Con without shoulders");
    ico_input_note_pad_kind(ico_pad_kind_of_sdl_type(ICO_SDLPAD_GAMECUBE), "gamecube");
    CHECK(ico_input_last_pad_kind() == ICO_PAD_KIND_GAMECUBE && ico_pad_kind_changes() == 7,
          "a GameCube controller: GameCube");
    ico_input_note_pad_kind(7, NULL);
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
