/*
 * port/input/input_sdl.h
 *
 * The device layer on SDL3 (window build only): keyboard, mouse and gamepad
 * events into a raw snapshot, the binding step once per vsync, and the pad's
 * rumble back out to the gamepads. window_host.c drives it.
 *
 *   ico_input_sdl_init(path)    load the config.toml at path (may be missing
 *                               or NULL: defaults), open the gamepads that
 *                               are plugged in, and plug the live pad into
 *                               the libpad port. SDL_INIT_GAMEPAD must be on.
 *   ico_input_sdl_event(e)      one SDL event (keys, mouse, gamepad hotplug,
 *                               focus loss clears everything held)
 *   ico_input_sdl_set_capture(mode)  ICO_CAPTURE_* (mouse_look.h): the
 *                               window has the pointer captured (relative
 *                               mode) in STICK (play: the motion is the
 *                               right stick) and DELTA (photo mode: the
 *                               motion goes to ico_mouse_look_add); OFF
 *                               drops it. A change starts the look from
 *                               centre.
 *   ico_input_escape(down, s)   Escape or Android's Back went down (1, not
 *                               a repeat) or up (0); s is the game's state
 *                               at that moment (mouse_look.h): the button
 *                               it presses (Start in play, else Triangle)
 *                               is chosen at the press and held until the
 *                               release. Neither key is bindable
 *                               (keys.def).
 *   ico_input_sdl_update()      once per vsync: snapshot -> bindings ->
 *                               virtual pad; rumble to the gamepads
 *   ico_input_sdl_shutdown()
 *
 * The touch overlay (touch.h): a direct touch screen's fingers drive a
 * virtual pad merged with the bindings' (dropped while a gamepad is
 * connected unless [input] touch_mode is "always").
 *   ico_input_sdl_set_touch_layout(w, h, sx, sy, sw, sh)  the output's size
 *                               and its safe area, window pixels (sw 0:
 *                               the whole output); window_host.c calls it
 *                               on open and when the size or safe area
 *                               changes (the Touch size row is followed
 *                               here)
 *   ico_input_sdl_set_touch_env(env)  the screen's density and fold
 *                               (touch.h IcoTouchEnv, output pixels; NULL:
 *                               unknown density, no fold); rebuilds the
 *                               zones. window_host.c calls it before the
 *                               layout and whenever density or posture
 *                               changes
 *   ico_input_sdl_touch_present()  1 once a direct touch screen is known
 *                               (at start, or its first touch): the
 *                               Settings rows show
 *
 * What the connected controllers can do (pad_caps.h, read once as each pad
 * opens), for the Settings rows that show only with a capable pad:
 *   ico_input_sdl_light_present()   1 while a pad with an RGB light is
 *                               connected
 *   ico_input_sdl_axis_trigger_present()  1 while a pad with a trigger on
 *                               an axis (an analog pull) is connected
 *   ico_input_sdl_ps5_slots()   bit n: slot n holds a DualSense (SDL's
 *                               real type PS5, not a Steam virtual pad
 *                               reporting PS5)
 *   ico_input_sdl_pad_caps_refresh(slot)  the slot's light, trigger
 *                               rumble and connection read again (SDL has
 *                               no event for a property set after open;
 *                               the remap event calls it too); 1 and a
 *                               line "input: gamepad slot N now (...)"
 *                               when one changed. For a caller that needs
 *                               the light after open (a Bluetooth pad):
 *                               call it a bounded number of times
 *   ico_input_sdl_pad_caps_text(id, out, n)  the open pad id's record as
 *                               the log writes it (pad_caps.h
 *                               ico_pad_caps_text); 0 and "" for a pad
 *                               without a slot
 *   ico_input_sdl_open_pads()   open the pads SDL has connected now into
 *                               their slots (ico_input_sdl_init does it
 *                               too; window_host.c calls it before the
 *                               start's summary line)
 *   ico_input_sdl_touch_overlay(out)  the copy the overlay draws from,
 *                               taken at the last update; 0 when there is
 *                               nothing to draw
 *   ico_input_sdl_touch_safe_layout(out)  that copy's layout whatever the
 *                               controls' opacity (the safe area)
 */
#ifndef ICO_PORT_INPUT_INPUT_SDL_H
#define ICO_PORT_INPUT_INPUT_SDL_H

#include <SDL3/SDL.h>
#include "mouse_look.h"
#include "touch.h"
#include "touch_edit.h"

void ico_input_sdl_init(const char *config_path);
void ico_input_sdl_event(const SDL_Event *e);
/* The 10 s block's line on the presses that arrived and what the game's
   reads took of them (press_count.h); none for a block without one */
void ico_input_sdl_block_line(void);
void ico_input_sdl_set_capture(int mode);
/* a scene (la_game_demo) or a movie plays now: Touch controls "Always, Start
   only in scenes" hides every control but Start while it is set; called once a
   pump by window_host.c */
void ico_input_sdl_set_touch_scene(int scene);
void ico_input_escape(int down, const IcoCaptureState *s);
void ico_input_sdl_update(void);
/* A progress screen covers the game, or a renderer switch ended: what was
   pressed since the last update does not reach the game at the next one, nor
   does a button pressed meanwhile and still down until it is let go. Each
   screen drawn calls it (window_host.c), and the switch as it ends
   (window_switch.c) */
void ico_input_sdl_covered(void);
void ico_input_sdl_shutdown(void);
void ico_input_sdl_set_touch_layout(int w, int h, int sx, int sy, int sw, int sh);
void ico_input_sdl_set_touch_env(const IcoTouchEnv *env);
int ico_input_sdl_touch_present(void);
int ico_input_sdl_light_present(void);
int ico_input_sdl_axis_trigger_present(void);
unsigned int ico_input_sdl_ps5_slots(void);
int ico_input_sdl_pad_caps_text(SDL_JoystickID id, char *out, size_t n);
void ico_input_sdl_open_pads(void);
int ico_input_sdl_pad_caps_refresh(int slot);
int ico_input_sdl_touch_overlay(IcoTouchOverlay *out);
/* The touch layout of the last update whatever the controls' opacity (its
   safe area: the Frame rate counter's corner with the controls Hidden or
   Off, touch_ui.h ui_touch_safe_corner); 0 before the first update of a
   touch screen */
int ico_input_sdl_touch_safe_layout(IcoTouchLayout *out);
/* The layout editor behind the Edit layout page (settings.h UiTouchEditHost,
   touch_edit.h): its state, begin on the live layout's posture (the mapper's
   fingers cancelled, the layout rebuilt from the working copy), end (keep: the
   work becomes the live edits; the layout rebuilt), the posture the phone is
   in, and the layout the editor ticks against (the preview, rebuilt on every
   change). */
IcoTouchEditor *ico_input_sdl_touch_editor(void);
void ico_input_sdl_touch_edit_begin(void);
void ico_input_sdl_touch_edit_end(int keep);
int ico_input_sdl_touch_rule(void);
const IcoTouchLayout *ico_input_sdl_touch_layout(void);

/* Trigger stages (trigger_stages.h): 1 while slot (0 or 1, a player's pad)
   holds a pad whose trigger (ICO_PAD_CAPS_LEFT / RIGHT) is an axis,
   [input] trigger_stages is on and a gamepad row of the live table holds
   that trigger's full-pull source (ico_trigger_stages_full_bound); 0
   otherwise, and for slots 2..7 (they drive no port). The seam for a
   resistance step on the trigger: what kind of pad it is (a DualSense by
   its real SDL type) is the caller's to judge from the slot's pad_caps.h
   record. */
int ico_input_sdl_full_stage_active(int slot, int trigger);

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS && defined(__ANDROID__)
/* A release candidate's remote (remote_touch.h, docs/port/ANDROID_REMOTE.md):
   one of its fingers (id ico_remote_finger_id) down, moved or lifted
   (ICO_TOUCH_DOWN / MOVE / UP) at x, y 0..1 of the window, taken where a
   direct touch screen's finger is (past the device test: the layout
   editor, the menus' taps, the mapper), at SDL's time now */
void ico_input_sdl_remote_finger(uint64_t id, float x, float y, int kind);

/* the touch screen now, for the remote's status: a touch screen known, the
   mapper's fingers down and the remote's of them (remoteMask: bit n for its
   finger n), the touch controls shown (drawn at an opacity above 0) and
   acting (the mode takes touches: not Off, no gamepad in Auto), the layout
   editor open (the fingers are its), the buttons held (1 << ICO_TOUCH_B_*),
   the stick and the look pad held */
typedef struct IcoRemoteTouchNow {
    int device, fingers, remote, shown, acts, editing, stick, look;
    unsigned int remoteMask, pressed;
} IcoRemoteTouchNow;

void ico_input_sdl_remote_touch_now(IcoRemoteTouchNow *out);
#endif

#endif /* ICO_PORT_INPUT_INPUT_SDL_H */
