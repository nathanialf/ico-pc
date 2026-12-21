/*
 * port/input/pad_kind.c
 *
 * The kind of the controller pressed last (input.h ico_input_last_pad_kind,
 * pad_kind.h): the mapping of SDL's gamepad types, and the kind the device
 * layer reports at every press.  No SDL: the headless build and the tests
 * link it, and nothing reports there, so the kind stays PlayStation.
 */
#include "pad_kind.h"

#include <stdio.h>
#include <string.h>

#include "input.h"

int ico_pad_kind_of_sdl_type(int t)
{
    switch (t) {
    case ICO_SDLPAD_XBOX360:
    case ICO_SDLPAD_XBOXONE:
    case ICO_SDLPAD_STEAM:
        return ICO_PAD_KIND_XBOX;
    case ICO_SDLPAD_NINTENDO_SWITCH_PRO:
    case ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_PAIR:
        return ICO_PAD_KIND_NINTENDO;
    case ICO_SDLPAD_GAMECUBE:
        return ICO_PAD_KIND_GAMECUBE;
    case ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_LEFT:
    case ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_RIGHT:
        return ICO_PAD_KIND_JOYCON;
    case ICO_SDLPAD_PS4:
    case ICO_SDLPAD_PS5:
        return ICO_PAD_KIND_PS45;
    default:
        return ICO_PAD_KIND_PLAYSTATION;
    }
}

/* the pads told apart by their ids (pad_kind.h ico_pad_kind_of_ids: the
   ids SDL's sources name for them) */
static const struct {
    int vendor, product, kind;
} kIds[] = {
    {0x18d1, 0x9400, ICO_PAD_KIND_STADIA}, /* Google Stadia controller, USB */
    {0x1949, 0x0419, ICO_PAD_KIND_LUNA},   /* Amazon Luna controller, USB */
    {0x0171, 0x0419, ICO_PAD_KIND_LUNA},   /* Amazon Luna controller, Bluetooth */
    {0x1949, 0x041a, ICO_PAD_KIND_LUNA},   /* Amazon Luna controller (Xbox 360 type) */
    {0x0955, 0x7210, ICO_PAD_KIND_SHIELD}, /* NVIDIA SHIELD controller (V103) */
    {0x0955, 0x7214, ICO_PAD_KIND_SHIELD}, /* NVIDIA SHIELD controller (V104) */
    {0x0955, 0xb400, ICO_PAD_KIND_SHIELD}, /* NVIDIA SHIELD streaming controller */
};

int ico_pad_kind_of_ids(int vendor, int product)
{
    for (size_t i = 0; i < sizeof(kIds) / sizeof(kIds[0]); i++) {
        if (kIds[i].vendor == vendor && kIds[i].product == product) {
            return kIds[i].kind;
        }
    }
    return -1;
}

int ico_pad_kind_of_sdl(int t, int shoulders, int vendor, int product)
{
    const int byIds = ico_pad_kind_of_ids(vendor, product);
    if (byIds >= 0) {
        return byIds;
    }
    const int kind = ico_pad_kind_of_sdl_type(t);
    return kind == ICO_PAD_KIND_JOYCON && !shoulders ? ICO_PAD_KIND_JOYCON_NO_SHOULDERS : kind;
}

const char *ico_pad_sdl_type_name(int t)
{
    static const char *const kName[ICO_SDLPAD_COUNT] = {
        "unknown",    "standard",    "xbox360",      "xboxone",     "ps3",      "ps4",  "ps5",
        "switch_pro", "joycon_left", "joycon_right", "joycon_pair", "gamecube", "steam"};
    return t >= 0 && t < ICO_SDLPAD_COUNT ? kName[t] : "?";
}

const char *ico_pad_kind_name(int kind)
{
    static const char *const kName[ICO_PAD_KIND_COUNT] = {
        "PlayStation",       "Xbox",    "Nintendo",
        "GameCube",          "Joy-Con", "Joy-Con without shoulders",
        "PlayStation 4 / 5", "Stadia",  "Luna",
        "NVIDIA SHIELD"};
    return kind >= 0 && kind < ICO_PAD_KIND_COUNT ? kName[kind] : "?";
}

const char *ico_pad_kind_pictures_name(int kind)
{
    /* pad_glyphs.c kStyleName's words for the sets these kinds choose */
    static const char *const kName[ICO_PAD_KIND_COUNT] = {"PlayStation",       "Xbox",
                                                          "Nintendo",          "GameCube",
                                                          "Sideways Joy-Con",  "Sideways Joy-Con",
                                                          "PlayStation 4 / 5", "Stadia",
                                                          "Amazon Luna",       "NVIDIA SHIELD"};
    return kind >= 0 && kind < ICO_PAD_KIND_COUNT ? kName[kind] : "PlayStation";
}

/* written by the device layer's event and vsync handling, read by the
   menus' drawing: the same thread in the window build (SDL's main thread
   runs the host loop) */
static int s_kind;
static unsigned int s_changes;

/* kept at the file's end (the last press's device) */
static void noteFromPad(const char *from);
static void resetFromPad(void);

void ico_input_note_pad_kind(int kind, const char *from)
{
    noteFromPad(from);
    if (kind <= ICO_PAD_KIND_PLAYSTATION || kind >= ICO_PAD_KIND_COUNT) {
        kind = ICO_PAD_KIND_PLAYSTATION;
    }
    if (kind == s_kind) {
        return;
    }
    const int was = s_kind;
    s_kind = kind;
    s_changes++;
    if (s_changes <= 8 || s_changes % 100 == 0) {
        fprintf(stderr, "input: last pad kind %s (was %s; the press: %s), change %u\n",
                ico_pad_kind_name(kind), ico_pad_kind_name(was), from ? from : "?", s_changes);
    }
}

int ico_input_last_pad_kind(void)
{
    return s_kind;
}

unsigned int ico_pad_kind_changes(void)
{
    return s_changes;
}

void ico_pad_kind_reset(void)
{
    s_kind = ICO_PAD_KIND_PLAYSTATION;
    s_changes = 0;
    resetFromPad();
}

/* whether the last press came from a controller: every report but the
   keyboard's, the mouse's and the touch screen's ("keyboard", "mouse",
   "touch", input.h ico_input_note_pad_kind); 0 before the first */
static int s_fromPad;

static void noteFromPad(const char *from)
{
    s_fromPad = from == NULL || (strcmp(from, "keyboard") != 0 && strcmp(from, "mouse") != 0 &&
                                 strcmp(from, "touch") != 0);
}

int ico_input_last_press_from_pad(void)
{
    return s_fromPad;
}

static void resetFromPad(void)
{
    s_fromPad = 0;
}
