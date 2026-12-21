/*
 * port/input/pad_kind.h
 *
 * Which kind of controller a gamepad is, for the button pictures
 * (port/ui/pad_glyphs.h): SDL's gamepad type mapped to IcoPadKind
 * (input.h) by pad_kind.c, a plain function so its test needs no SDL.
 * IcoSdlPadType mirrors SDL_GamepadType of the vendored SDL 3.4.18
 * (SDL_gamepad.h); input_sdl.c checks every value with _Static_assert.
 */
#ifndef ICO_PORT_INPUT_PAD_KIND_H
#define ICO_PORT_INPUT_PAD_KIND_H

typedef enum IcoSdlPadType {
    ICO_SDLPAD_UNKNOWN = 0,
    ICO_SDLPAD_STANDARD,
    ICO_SDLPAD_XBOX360,
    ICO_SDLPAD_XBOXONE,
    ICO_SDLPAD_PS3,
    ICO_SDLPAD_PS4,
    ICO_SDLPAD_PS5,
    ICO_SDLPAD_NINTENDO_SWITCH_PRO,
    ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_LEFT,
    ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_RIGHT,
    ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_PAIR,
    ICO_SDLPAD_GAMECUBE,
    ICO_SDLPAD_STEAM,
    ICO_SDLPAD_COUNT
} IcoSdlPadType;

/* The kind (IcoPadKind) of a gamepad of SDL type t: Xbox 360, Xbox One and
   Steam (A B X Y in the Xbox places) are Xbox; the Switch Pro Controller
   and a pair of Joy-Cons are Nintendo; GameCube is GameCube; a single
   left or right Joy-Con is Joy-Con; PS4 and PS5 are PlayStation 4 / 5;
   everything else (PS3, STANDARD, UNKNOWN, a value out of range) is
   PlayStation. */
int ico_pad_kind_of_sdl_type(int t);
/* The kind a pad's USB or Bluetooth vendor and product ids name
   (SDL_GetGamepadVendor / SDL_GetGamepadProduct), or -1 when the table has
   no row for them.  The ids are SDL's own (read in SDL 3.2.31's
   src/joystick/usb_ids.h and controller_list.h; the port pins SDL 3.4.18,
   whose headers alone are vendored): the Stadia controller 18d1:9400
   (USB_VENDOR_GOOGLE, USB_PRODUCT_GOOGLE_STADIA_CONTROLLER); the Amazon
   Luna controller 1949:0419 over USB (USB_VENDOR_AMAZON,
   USB_PRODUCT_AMAZON_LUNA_CONTROLLER), 0171:0419 over Bluetooth
   (BLUETOOTH_VENDOR_AMAZON, BLUETOOTH_PRODUCT_LUNA_CONTROLLER) and
   1949:041a (controller_list.h's "Amazon Luna Controller", an Xbox 360
   type); the NVIDIA SHIELD controller 0955:7210 and 0955:7214
   (USB_VENDOR_NVIDIA, USB_PRODUCT_NVIDIA_SHIELD_CONTROLLER_V103 and _V104,
   the two SDL_IsJoystickNVIDIASHIELDController names) and 0955:b400
   (controller_list.h's "NVIDIA Shield streaming controller").  No id is
   known for the Amazon Fire game controller: its set is
   chosen by hand, and the log line of a pad's connection names its ids. */
int ico_pad_kind_of_ids(int vendor, int product);
/* The same for an open gamepad: shoulders 1 when its mapping has both the
   left and the right shoulder button (SDL_GamepadHasButton); vendor and
   product its ids (0 when SDL has none), whose row in
   ico_pad_kind_of_ids goes before the type.  A single
   Joy-Con without them is ICO_PAD_KIND_JOYCON_NO_SHOULDERS: SDL's mapping
   for a single Joy-Con without HIDAPI (Android's libSDL3 3.4.18: "Nintendo
   Switch Joy-Con (L),...,paddle2:b9,paddle4:b15," and "(R),...,paddle1:b10,
   paddle3:b16,", no leftshoulder or rightshoulder) puts SL and SR on
   paddles, which the game does not read, so no button of the pad does L1
   or R1; with HIDAPI (its "mini gamepad" mapping: leftshoulder:b9,
   rightshoulder:b10) and Linux's hid-nintendo mapping
   (leftshoulder:b2 ... rightshoulder:b4) they are L1 and R1. */
int ico_pad_kind_of_sdl(int t, int shoulders, int vendor, int product);
/* "unknown", "standard", "xbox360", ... "steam" (log lines); "?" out of
   range */
const char *ico_pad_sdl_type_name(int t);
/* "PlayStation", "Xbox", "Nintendo", "GameCube", "Joy-Con", "Joy-Con
   without shoulders", "PlayStation 4 / 5", "Stadia", "Luna", "NVIDIA
   SHIELD"; "?" out of
   range */
const char *ico_pad_kind_name(int kind);
/* The button pictures Auto shows for a pad of this kind (Options >
   Controls > Button pictures, port/ui/settings_pads.c): "PlayStation",
   "Xbox", "Nintendo", "GameCube", "Sideways Joy-Con" (both Joy-Con kinds:
   without shoulders its L1 and R1 pictures are left out), "PlayStation 4
   / 5", "Stadia", "Amazon Luna", "NVIDIA SHIELD"; "PlayStation" out of range.  The log line of a pad's connection names it (input_sdl.c). */
const char *ico_pad_kind_pictures_name(int kind);
/* Tests: the kind changes ico_input_note_pad_kind has seen (logged as the
   first 8, then every 100th), and a fresh start (PlayStation, no change,
   no press: ico_input_last_press_from_pad 0) */
unsigned int ico_pad_kind_changes(void);
void ico_pad_kind_reset(void);

#endif /* ICO_PORT_INPUT_PAD_KIND_H */
