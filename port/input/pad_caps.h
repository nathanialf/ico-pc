/*
 * port/input/pad_caps.h
 *
 * What each connected controller can do, one record per gamepad slot
 * (input_sdl.c's slots, MAX_PADS): its SDL gamepad type (pad_kind.h's
 * IcoSdlPadType mirror), whether it has a light SDL can colour, how it is
 * connected, what its two triggers are (an axis, a button or nothing) and
 * whether it has trigger rumble.  input_sdl.c reads them when it opens a
 * pad (ico_pad_caps_set), re-reads the properties (light, trigger rumble,
 * connection) when asked or when SDL remaps the pad (ico_pad_caps_refresh)
 * and clears the slot when it closes it; nothing here calls SDL, so the
 * headless build and the tests link it.
 *
 * Two types: type is SDL_GetGamepadType, which under Steam Input can be
 * the type Steam wrote for its virtual pad (a "ps5" that is an Xbox-style
 * virtual pad with no light and no effects); realType is
 * SDL_GetRealGamepadType, from the device's own GUID.  Whatever reaches
 * the pad's hardware (the PS5 slots) answers from realType.
 *
 * Test fake: ICO_PAD_FAKE names pads that appear connected without SDL,
 * in the pattern of the renderer's ICO_VK_FAKE_* device fakes (read from
 * the environment at first use, an unknown word logged and ignored).  Pads
 * are separated by ',', a pad's words by '+': a type name of
 * ico_pad_sdl_type_name ("ps5", "ps4", "xboxone", ...), "light" (an RGB
 * light), "axis" or "button" (both triggers), "wired" or "wireless",
 * "rumble" (trigger rumble), "real_" and a type name (the real type where
 * it differs; without one the real type is the type).  The pads fill slots 0, 1, ... in order; a pad
 * input_sdl.c opens later in a slot replaces the fake one there.
 * Example: ICO_PAD_FAKE=ps5+light+axis+wireless,ps5+real_xbox360+axis
 */
#ifndef ICO_PORT_INPUT_PAD_CAPS_H
#define ICO_PORT_INPUT_PAD_CAPS_H

#include <stddef.h>

/* the slots: input_sdl.c's MAX_PADS (checked there with _Static_assert) */
#define ICO_PAD_CAPS_SLOTS 8
/* the test fake's environment variable */
#define ICO_PAD_CAPS_FAKE_ENV "ICO_PAD_FAKE"

/* SDL_JoystickConnectionState's UNKNOWN, WIRED, WIRELESS (input_sdl.c maps
   INVALID to UNKNOWN) */
typedef enum IcoPadConnection {
    ICO_PAD_CONN_UNKNOWN = 0,
    ICO_PAD_CONN_WIRED,
    ICO_PAD_CONN_WIRELESS,
    ICO_PAD_CONN_COUNT
} IcoPadConnection;

/* what the gamepad's lefttrigger / righttrigger output is bound to on the
   device (SDL_GetGamepadBindings' input_type): nothing, a button (a hat
   counts as one: both are on or off), an axis (an analog pull) */
typedef enum IcoPadTrigger {
    ICO_PAD_TRIGGER_NONE = 0,
    ICO_PAD_TRIGGER_BUTTON,
    ICO_PAD_TRIGGER_AXIS,
    ICO_PAD_TRIGGER_COUNT
} IcoPadTrigger;

enum { ICO_PAD_CAPS_LEFT = 0, ICO_PAD_CAPS_RIGHT = 1 };

typedef struct IcoPadCaps {
    int type;          /* IcoSdlPadType: SDL_GetGamepadType */
    int realType;      /* IcoSdlPadType: SDL_GetRealGamepadType */
    int rgbLight;      /* SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN */
    int connection;    /* IcoPadConnection */
    int trigger[2];    /* IcoPadTrigger, ICO_PAD_CAPS_LEFT / RIGHT */
    int triggerRumble; /* SDL_PROP_GAMEPAD_CAP_TRIGGER_RUMBLE_BOOLEAN */
} IcoPadCaps;

/* A pad opened in slot (0 .. ICO_PAD_CAPS_SLOTS - 1) with these
   capabilities; a slot out of range or caps NULL does nothing */
void ico_pad_caps_set(int slot, const IcoPadCaps *caps);
/* The slot's pad closed (a slot out of range does nothing) */
void ico_pad_caps_clear(int slot);
/* 1 and *out the slot's record while a pad is in it; 0 and *out zeroed
   (type unknown, no light, unknown connection, no triggers) otherwise,
   and for a slot out of range.  out may be NULL. */
int ico_pad_caps_get(int slot, IcoPadCaps *out);
/* Any connected pad with an RGB light / with at least one trigger on an
   axis */
int ico_pad_caps_any_rgb_light(void);
int ico_pad_caps_any_axis_trigger(void);
/* Bit n set: slot n holds a pad whose real type is PS5 (a DualSense;
   not a Steam virtual pad that only reports PS5) */
unsigned int ico_pad_caps_ps5_slots(void);

/* "wired", "wireless", "unknown"; "?" out of range */
const char *ico_pad_caps_connection_name(int connection);
/* "axis", "button", "none"; "?" out of range */
const char *ico_pad_caps_trigger_name(int trigger);
/* One record for the log, at most n bytes with its NUL (n 0: nothing
   written): "type ps5, wireless, light rgb, triggers axis/axis, trigger
   rumble no" (light none without one; "type ps5 (real xbox360), ..." when
   the real type differs); the length snprintf gives */
int ico_pad_caps_text(const IcoPadCaps *caps, char *out, size_t n);

/* The start summary's controller field (port/platform/window_host.c
   log_summary): records ("<name> (<capabilities>)", one per pad, in slot
   order) joined by ", " into out (n bytes with its NUL), each record whole
   or not at all.  When a record does not fit, it and every later one are
   left out and counted: " (and 2 more: their input: gamepad slot lines)",
   or "4 controllers (their input: gamepad slot lines)" when none fits.  The
   note always fits when n >= ICO_PAD_CAPS_JOIN_MIN; below that out is "".
   Returns the records written. */
#define ICO_PAD_CAPS_JOIN_MIN 64
int ico_pad_caps_join(char *out, size_t n, const char *const *rec, int count);
/* The room the controller field may take in a summary of at most
   summary_max bytes with its NUL whose other text is rest bytes and may
   still grow by grow bytes (the disc's name put in later): at most cap
   (the field's own buffer), at least ICO_PAD_CAPS_JOIN_MIN */
size_t ico_pad_caps_summary_room(size_t summary_max, size_t rest, size_t grow, size_t cap);

/* The slot's properties read again after its open: rgbLight,
   triggerRumble and connection taken from props (the types and triggers
   kept); 1 when one of them changed, 0 when none did, the slot is empty or
   out of range, or props is NULL */
int ico_pad_caps_refresh(int slot, const IcoPadCaps *props);

/* Tests: every slot cleared, and the fake (ICO_PAD_FAKE) read again at the
   next call */
void ico_pad_caps_reset(void);
/* Every slot cleared, then the fake's text into slots 0, 1, ...; the pads
   it named (at most ICO_PAD_CAPS_SLOTS; a pad with an unknown word is
   still a pad, the word logged and ignored).  NULL or "" names none. */
int ico_pad_caps_apply_fake(const char *spec);

#endif /* ICO_PORT_INPUT_PAD_CAPS_H */
