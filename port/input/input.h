/*
 * port/input/input.h
 *
 * The input layers:
 *
 *   device      SDL3 events: keyboard, mouse, gamepads (input_sdl.c)
 *   bindings    raw device state -> a virtual PS2 pad (bindings.c)
 *   virtual pad floats: sixteen buttons and two sticks (pad_host.c)
 *   libpad      the DualShock 2 read buffer the game reads (pad_host.c)
 *   key config  the game's own PadConf on top (fumi/ios/pad.c, untouched)
 *
 * Everything except input_sdl.c is plain C with no SDL, so the headless build
 * and the tests link it.
 */
#ifndef ICO_PORT_INPUT_INPUT_H
#define ICO_PORT_INPUT_INPUT_H

#include "pad_script.h" /* ICO_PAD_* button bits, IcoPadFrame */

/* --- the virtual pad ------------------------------------------------------ */

/* Buttons in the game's logical word (ICO_PAD_*, active high). Sticks run -1
   to +1: x grows to the right, y downwards (a stick pushed up is -1, as on
   the pad's byte 0 = up). */
typedef struct IcoVirtualPad {
    unsigned int buttons;
    /* The same frame as the menus see it: the gamepad's face buttons and
       d-pad by position whatever Remap controls says; every other gamepad
       button as in buttons, except that one bound to a face button or d-pad
       target means its own default target (a shoulder moved onto Cross still
       works as a shoulder); keyboard, mouse and touch as in buttons. */
    unsigned int menu_buttons;
    float lx, ly, rx, ry;
} IcoVirtualPad;

/* OR the buttons; per stick, the vector with the larger magnitude. */
void ico_vpad_merge(IcoVirtualPad *dst, const IcoVirtualPad *src);

/* A stick value (-1..+1) to the pad's byte: 0 -> 128 (the DualShock's
   idle), -1 -> 0, +1 -> 255; out of range clamps. */
unsigned char ico_input_quantise(float v);
/* A radial dead zone with rescaling: a vector shorter than dz becomes zero,
   the rest is stretched so the edge of the zone is the new zero. */
void ico_input_deadzone(float *x, float *y, float dz);
/* The stick fix: scale the vector by
   1 + 0.2 * d / 45, d the angle in degrees to the nearest axis (0..45), so
   iosPadNormalizeStick's divisor (fumi/ios/pad.c) cancels. Never shrinks;
   capped so neither component leaves -1..+1 (the direction is kept). */
void ico_input_stick_fix(float *x, float *y);
/* The scale ico_input_stick_fix applies to a vector of this direction (before
   the cap), for tables and tests. */
float ico_input_stick_fix_scale(float x, float y);
/* A virtual pad to the byte frame: optional stick fix and mirror (negated
   stick X), then ico_input_quantise. */
void ico_input_vpad_to_frame(const IcoVirtualPad *v, int stick_fix, int mirror, IcoPadFrame *out);

/* --- the pad as the game sees it (pad_host.c) ----------------------------- */

#define ICO_INPUT_PLAYERS 2

/* Live sources (keyboard, mouse, gamepads) plug a DualShock 2 into port 0.
   Off by default so the headless build keeps the scripted / empty pad; the
   window build turns it on. A script, when loaded, wins over live sources. */
void ico_input_set_live(int on);
/* The binding layer's output for this vsync. */
void ico_input_set_vpad(const IcoVirtualPad *v);
/* The independent virtual pad and physical connection for a player's port.
   The game opens ports 0 and 1, slot 0; keyboard/mouse remain on port 0. */
void ico_input_set_vpad_for_port(int port, const IcoVirtualPad *v);
void ico_input_set_gamepad_present(int port, int present);
/* The Debug menu's Free Camera and Camera Editor read only the second
   controller (pad 2 of the development kit). Each Main tick one runs it
   calls ico_input_debug_pad2_claim (debug.c debug_FreeCamera,
   camera-editor.c debug_CameraEditor); while a claim is that tick's or the
   one before, the run is live, no pad script plays and nothing is in port 1
   (no second controller, the keyboard for player 2 off), port 1 reads as a
   connected pad with the first player's frame and port 0 gives the game
   only Select. When the claims stop, port 0 is the first player's again and
   the buttons held at that moment stay up until let go. Logged at each start
   and end ("input: Free Camera or the Camera Editor reads the first
   controller as the second ...", the first 8 then every 100th).
   ico_input_debug_pad2_routed: 1 while it is so. */
void ico_input_debug_pad2_claim(void);
int ico_input_debug_pad2_routed(void);
/* [gameplay] stick_fix (off by default on every platform, options.h
   ico_opt_stick_fix_default) and the mirror mode: negate stick X, both
   sticks, of the live sources (a script is bytes and is left as
   written). */
void ico_input_set_stick_fix(int on);
int ico_input_stick_fix_enabled(void);
void ico_input_set_mirror(int on);
int ico_input_mirror(void);
/* Short presses kept for the game (the touch screen's buttons: a tap may be
   held for one vsync only): the bits of mask held in
   buttons now and not at the last call (once a vsync, after the touch
   step) stay on port's live frame until the game's next read of that port
   (scePadRead) has handed them out, so a press shorter than a tick still
   reaches exactly one read. A press held past that read is the live pad's
   from then on. ico_input_set_live(0) drops them; a script's frame never
   carries them, and while a pad script drives the port nothing is kept
   (the hold cleared). They are in the menus' word of that read too. A
   direction of the d-pad lets go of the opposite one kept (a finger sliding
   across). A press no read took within ICO_INPUT_TAP_MAX_CALLS calls, or
   ICO_INPUT_HOLD_NS and two calls, (the game stopped reading the pad: a long disc read, the app in
   the background) is dropped, as a real controller's press would be lost
   ("input: short press 0x200 dropped: no read of port 0 in time (1 so
   far)", the first 8 then every 100th). The first 8 presses the hold alone
   carried to a read, then every 100th, are logged ("input: short press
   0x200 kept for the game's next read (1 so far)"). */
#define ICO_INPUT_TAP_MAX_CALLS 30
/* the same bound in time, for the presses kept of every device (a key,
   key_hold.h; a controller, pad_hold.h; the touch screen, here): 30 vsyncs at
   full speed.  A pump may take 250 ms on a slow machine or block for seconds
   in a disc read, and a jump must not come seconds after its tap */
#define ICO_INPUT_HOLD_NS 500000000ull

/* 1: a press kept over `samples` samples after its own with no read, and ageNs
   old, is let go: past the count, or past the time with two samples gone (one
   alone would lose a tap to reads 0.5 s apart) */
static inline int ico_input_hold_over(unsigned samples, unsigned long long ageNs)
{
    return samples > ICO_INPUT_TAP_MAX_CALLS || (samples >= 2u && ageNs > ICO_INPUT_HOLD_NS);
}

/* now: the time, ns */
void ico_input_tap_hold(int port, unsigned int buttons, unsigned int mask, unsigned long long now);
/* A save state was loaded: no press made before it acts in it.  What
   ico_input_tap_hold keeps is let go, and the device layer's hook does the
   same for the keys and the controllers (input_sdl.c; NULL none) */
void ico_input_state_loaded(void);
void ico_input_set_state_loaded_hook(void (*hook)(void));
/* the presses kept for port now, and how many the hold alone carried to a
   read since the start (tests) */
unsigned int ico_input_tap_held(int port);
unsigned long ico_input_tap_kept(void);
/* the game's reads of port's frame so far (scePadRead while connected): a
   key let go before the next read is kept down until it (key_hold.h) */
unsigned long ico_input_pad_reads(int port);
/* For each of the sixteen buttons (bit order) the number of player 1's read
   (ico_input_pad_reads(0) after it) that last had it down, 0 none yet
   (press_count.h) */
const unsigned long *ico_input_pad_seen(void);
/* The frame scePadRead hands out now: the script's if one is loaded, else
   the live pad (with the presses ico_input_tap_hold keeps), else a
   centred, released frame. */
void ico_input_frame(IcoPadFrame *out);
void ico_input_frame_for_port(int port, IcoPadFrame *out);
/* The menus' button word (active high) out of a 32-byte libpad read buffer:
   bytes 20 and 21, active low. fumi/ios/pad.c reads the default table's
   buttons through it. */
unsigned int ico_pad_menu_word(const void *libpad_buf);
/* The menus' view of the left stick's x (the byte the game holds in
   pad[0].ana[2], 0 left, 255 right). Mirror mode negates the frame's stick
   x for the flipped 3D picture, but the menus are drawn unflipped
   (port/render/rd_replay.c mirrorUi), so with the option on this gives the
   reflection 255 - x back and the stick moves a menu's cursor the way it
   was pushed; with it off, x unchanged. It follows the option, not the
   frame's source, so a recording of a mirrored run (its frames as negated)
   replays as it ran. The game's lt_analog2Pad (common/src/layout_texture.c),
   the stick's d-pad emulation of every layout, reads the stick through it. */
unsigned char ico_pad_menu_stick_x(unsigned char x);
/* How many times ico_pad_menu_stick_x reflected x (the option on). */
unsigned int ico_pad_menu_stick_x_reflected(void);
/* The right stick as it was pushed, for a reader that is not the game's
   camera: ana is the right stick's two bytes as the game holds them
   (pad[0].ana[0], [1]). Invert camera X / Y (IcoBindings camera_invert_x)
   turn the merged camera stick (controller, touch, mouse and keys alike) in
   port 0's live frame for every reader of it; when the last frame port 0
   handed out had an axis turned and ana are that frame's bytes, they
   become the frame's bytes without the turn (stick fix and Mirror mode as
   the frame had them), and 1 is returned; else ana is left alone and 0
   returned (nothing inverted, a pad script's frame, bytes from another
   read). Photo mode
   reads its stick through it (its own Invert up/down, [photo] invert_y,
   applies alone); the menus read the left stick (ico_pad_menu_stick_x), so
   they never see the turn. The first undo is logged ("input: Invert camera
   X / Y: photo mode takes the right stick as pushed"). */
int ico_input_stick_as_pushed(unsigned char ana[2]);
/* How many reads ico_input_stick_as_pushed undid (tests). */
unsigned long ico_input_stick_as_pushed_count(void);
/* Developer > Free movement (port/game/ico_rows.h) moves Ico up and down by
   the right stick's y, so while it is on port 0's live frame takes y as
   pushed (Invert camera up/down set aside; x keeps Invert camera
   left/right, which only the camera reads). The frames it changed so far;
   the first logs "input: Invert camera up/down set aside while Developer >
   Free movement is on (the right stick's up and down move Ico)". */
unsigned long ico_input_free_move_unturned(void);

/* Port 0's camera stick as the game's last read of the pad (scePadRead) was
   given it, for a release candidate's remote status (the direction a touch
   drag or a stick gave, asserted without judging pictures) and the tests.
   from: 0 no frame (no read yet, or no pad in the port at the last read), 1
   the live pad, 2 a pad script. rx, ry: the frame's right stick bytes, Invert
   camera X / Y and Mirror mode applied (what the game's camera turns by);
   pushedRx, pushedRy: the same stick before both, as it was pushed (the
   merged pad's stick quantised with the frame's stick fix; a script's bytes
   as written, which neither touches). turned: the axes Invert turned (1 x,
   2 y); mirror: Mirror negated x; reads: port 0's reads so far. */
typedef struct IcoCameraGiven {
    int from;
    unsigned char rx, ry, pushedRx, pushedRy;
    unsigned int turned;
    int mirror;
    unsigned long reads;
} IcoCameraGiven;

void ico_input_camera_given(IcoCameraGiven *out);

/* Rumble. act = the 6 bytes scePadSetActDirect gets, align = the bytes
   scePadSetActAlign set (align[i] = the actuator data byte i drives: 0 the
   small motor, on/off; 1 the large motor, 0..255; 0xFF none). high_freq is
   the small motor and low_freq the large one, as SDL names them, 0..65535. */
void ico_pad_rumble_map(const unsigned char align[6], const unsigned char act[6],
                        unsigned short *high_freq, unsigned short *low_freq);
/* The motors the game asked for last (0 when no live pad is plugged). */
void ico_input_rumble_get(unsigned short *high_freq, unsigned short *low_freq);
void ico_input_rumble_get_for_port(int port, unsigned short *high_freq, unsigned short *low_freq);

/* --- bindings (bindings.c) ------------------------------------------------ */

/* Targets: the sixteen buttons in ICO_PAD_* bit order, then the eight stick
   directions, then the hint action, then the six shortcuts. */
enum {
    ICO_T_L2,
    ICO_T_R2,
    ICO_T_L1,
    ICO_T_R1,
    ICO_T_TRIANGLE,
    ICO_T_CIRCLE,
    ICO_T_CROSS,
    ICO_T_SQUARE,
    ICO_T_SELECT,
    ICO_T_L3,
    ICO_T_R3,
    ICO_T_START,
    ICO_T_UP,
    ICO_T_RIGHT,
    ICO_T_DOWN,
    ICO_T_LEFT,
    ICO_T_LSTICK_UP,
    ICO_T_LSTICK_DOWN,
    ICO_T_LSTICK_LEFT,
    ICO_T_LSTICK_RIGHT,
    ICO_T_RSTICK_UP,
    ICO_T_RSTICK_DOWN,
    ICO_T_RSTICK_LEFT,
    ICO_T_RSTICK_RIGHT,
    /* an action, not a pad button: Ask Yorda for a hint (port/game/ico_rows.h;
       unbound by default, off the pad frame, shown on the discs with hints) */
    ICO_T_HINT,
    /* the shortcuts, actions of the port and not pad buttons (shortcuts.h):
       save state (on the pause menu), quick save (in play too), load state,
       all three slot ICO_STATE_SHORTCUT_SLOT, the Save states page, the
       Achievements page and Fast forward (game_speed.h). Off the pad frame
       and off the menus' word; defaults F5, F7, F9, F6, none and F8 on the
       keyboard and nothing else; read from
       the keyboard whatever [input] keyboard says; Yorda's keys and player
       2's pad have none */
    ICO_T_STATE_SAVE,
    ICO_T_QUICK_SAVE,
    ICO_T_STATE_LOAD,
    ICO_T_STATES_PAGE,
    ICO_T_ACH_PAGE,
    ICO_T_FAST_FORWARD,
    ICO_T_COUNT
};

#define ICO_T_BUTTONS 16
/* the shortcuts: ICO_T_SHORTCUT_FIRST + n for n below ICO_T_SHORTCUTS, bit n
   of IcoBindings shortcut_down */
#define ICO_T_SHORTCUT_FIRST ICO_T_STATE_SAVE
#define ICO_T_SHORTCUTS 6

/* Keyboard keys (keys.def); 0 is none. */
enum {
    ICO_KEY_NONE = 0,

#define KEY(id, name, sdl) ICO_KEY_##id,
#include "keys.def"
#undef KEY
    ICO_KEY_COUNT
};

/* Gamepad sources by position (SDL's gamepad layout names). The first
   ICO_GP_BUTTONS carry a value 0..1 (triggers are analog); the stick
   directions are derived from the axes at half deflection. MISC1..MISC6
   are SDL's extra buttons (SDL_GAMEPAD_BUTTON_MISC1..6: a pad's share,
   capture or microphone button, a GameCube controller's trigger clicks as
   misc3 and misc4, ...), bindable like any button and bound to nothing by
   default. TOUCHPAD is the touchpad's click (SDL_GAMEPAD_BUTTON_TOUCHPAD:
   PlayStation 4 and 5 pads; SDL 3.2.31's Android mapping gives one to the
   first NVIDIA SHIELD controller too), Select's second source by default
   beside Back. The two full-pull sources come last: derived from the trigger's
   value like the stick directions from the axes (trigger_stages.h), they
   carry no value of their own. */
enum {
    ICO_GP_NONE = 0,
    ICO_GP_SOUTH,
    ICO_GP_EAST,
    ICO_GP_WEST,
    ICO_GP_NORTH,
    ICO_GP_BACK,
    ICO_GP_START,
    ICO_GP_LSTICK,
    ICO_GP_RSTICK,
    ICO_GP_LSHOULDER,
    ICO_GP_RSHOULDER,
    ICO_GP_DPUP,
    ICO_GP_DPDOWN,
    ICO_GP_DPLEFT,
    ICO_GP_DPRIGHT,
    ICO_GP_LTRIGGER,
    ICO_GP_RTRIGGER,
    ICO_GP_MISC1,
    ICO_GP_MISC2,
    ICO_GP_MISC3,
    ICO_GP_MISC4,
    ICO_GP_MISC5,
    ICO_GP_MISC6,
    ICO_GP_TOUCHPAD,
    ICO_GP_BUTTONS, /* count of the value sources, with NONE */
    ICO_GP_LX_NEG = ICO_GP_BUTTONS,
    ICO_GP_LX_POS,
    ICO_GP_LY_NEG,
    ICO_GP_LY_POS,
    ICO_GP_RX_NEG,
    ICO_GP_RX_POS,
    ICO_GP_RY_NEG,
    ICO_GP_RY_POS,
    /* the full pull of each trigger ("lefttrigger_full",
       "righttrigger_full"; trigger_stages.h): with [input] trigger_stages
       off they read as the plain trigger */
    ICO_GP_LTRIGGER_FULL,
    ICO_GP_RTRIGGER_FULL,
    ICO_GP_COUNT
};

/* the end of the stick half-axes: the sources from ICO_GP_BUTTONS up to
   here are derived from IcoInputRaw.axis */
#define ICO_GP_AXIS_END ICO_GP_LTRIGGER_FULL

/* Mouse buttons: 1 left, 2 right, 3 middle, 4 x1, 5 x2 (0 none). */
#define ICO_MOUSE_BUTTONS 6

/* One snapshot of the devices (input_sdl.c fills it once per vsync). */
typedef struct IcoInputRaw {
    unsigned char key[ICO_KEY_COUNT];       /* 1 down */
    unsigned char mouse[ICO_MOUSE_BUTTONS]; /* index 1..5 */
    float mouse_dx, mouse_dy;               /* relative motion since the last snapshot */
    float dt;                 /* seconds since the last snapshot (0: 1/60, at most 0.1 is used) */
    float gp[ICO_GP_BUTTONS]; /* 0..1; all gamepads merged (max) */
    float axis[4];            /* lx ly rx ry, -1..1, y down; merged (largest magnitude) */
    int gamepads;             /* how many are connected */
    /* each trigger's stages (left, right; ICO_STAGE_* bits,
       trigger_stages.h), from the pad's own hysteresis
       (ico_trigger_stages_sample; merged: OR of the pads'); 0 when nothing
       filled them (a test's snapshot, the headless build): the trigger then
       reads at half as without the option */
    unsigned char stage[2];
    /* the stick directions as buttons (bit ICO_GP_* - ICO_GP_LX_NEG), when
       dir_set: the device layer keeps a flick for a read (pad_hold.h); not
       set, axis past half */
    unsigned char dir, dir_set;
} IcoInputRaw;

#define ICO_BIND_MAX 4

typedef struct IcoBindings {
    unsigned char kb[ICO_T_COUNT][ICO_BIND_MAX];
    unsigned char mouse[ICO_T_COUNT][ICO_BIND_MAX];
    unsigned char gp[ICO_T_COUNT][ICO_BIND_MAX];
    unsigned char walk[ICO_BIND_MAX]; /* keys that scale the keyboard's left stick */
    int keyboard, mouse_on, gamepad;
    float deadzone;    /* gamepad radial dead zone, 0..0.9 */
    float walk_scale;  /* left stick magnitude while a walk key is down */
    float mouse_sens;  /* multiplier on the built-in per-count gain */
    float mouse_decay; /* the touch look pad's per vsync decay, 0..0.99 (touch.h) */
    /* Invert camera X / Y ([input] camera_invert_x, camera_invert_y,
       default off; Settings > Controls): the one inversion per axis for
       every camera input. Applied once, by the pad host to port 0's merged
       right stick as the game reads it (pad_host.c, ico_input_frame_for_port),
       so the controller's stick and its digital binds, touch's look pad,
       the mouse camera and the keyboard's camera keys all turn alike; the
       second port (player 2) is never turned. Mirror mode negates x after
       it, so Invert X turns the camera the same way on screen with Mirror
       on or off. Every reader of the pad's right stick gets the turned
       stick except photo mode, which takes it as pushed
       (ico_input_stick_as_pushed) and has its own [photo] invert_y, and
       Developer > Free movement's y (ico_input_free_move_unturned).
       [input] mouse_invert_y, the mouse's own row before v0.12.1, is
       superseded: read as camera_invert_y when the file has no
       camera_invert_y (ico_bindings_set reads it first, the new key after
       it wins), never written (ico_input_write_bindings). */
    int camera_invert_x, camera_invert_y;
    /* the mouse camera ([input] mouse_camera, default on;
       mouse_hold, seconds 0..10, default 0.75). The captured motion moves
       a held look offset (1/400 of the unit circle a count at sensitivity
       1); still for mouse_hold seconds, the offset relaxes to centre (time
       constant 0.25 s), so the camera swings back behind Ico. The game's
       camera is position control with a dead zone, so the stick is the
       offset's direction at 48.5/127.5 (just past the dead zone) plus the
       offset's length up to 120/127.5 (full). Off: no stick from the mouse
       ([input] mouse still drives the buttons). */
    int mouse_camera;
    float mouse_hold;
    /* Three more ways to tune the mouse camera ([input] mouse_camera_speed,
       0.5..10, default 1; mouse_full_range, default off; mouse_return,
       default on). Speed scales how fast the game's camera follows the
       mouse's stick (10 is at once); full range lets the mouse turn the
       camera past the area's own angle limits; with mouse_return off the
       held look offset stays where it is until the next motion instead of
       relaxing to centre. At the defaults the camera follows the mouse's
       stick at the game's own speed, inside the area's limits, the look
       offset relaxing to centre. */
    float mouse_camera_speed;
    int mouse_full_range;
    int mouse_return;
    /* set each step: the mouse's stick won the merge with the keys and the
       gamepad, so it is what moves the camera (mouse_camera.h) */
    int mouse_drives;
    int rumble;
    /* the light bar ([input] light_bar, default on; Settings > Controls >
       Light bar, shown while a pad with an RGB light is connected): on, the
       game's colour goes to every such pad (pad_light.h, input_sdl.c); off,
       the port never sets a pad's light */
    int light_bar;
    float mouse_x, mouse_y; /* the mouse's stick, state between steps */
    float look_x, look_y;   /* the held look offset, unit circle */
    float look_idle;        /* seconds since the last motion */
    /* the touch overlay (touch.h; [input] touch_mode, touch_size,
       touch_opacity): ICO_TOUCH_MODE_* (default Auto), ICO_TOUCH_SMALL..LARGE
       (default medium), percent 10..100 (default 75; the Settings row
       steps 25, 50, 75, 100) */
    int touch_mode, touch_size, touch_opacity;
    /* set by each ico_bindings_step: a source of ICO_T_HINT is held (the
       gamepad's when gamepad is on, the keyboard's and the mouse's) */
    int hint_down;
    /* the keyboard's second player (kb2.c): [input] keyboard_p2 (default
       off) and Yorda's keys, [input.kb2] (empty by default; walk2 is
       kb2.walk). While keyboard_p2 is on, kb2's keys feed port 1 (Yorda's
       pad) and are not read for port 0; off, they do nothing. ico_bindings_step
       never reads these fields. */
    int keyboard_p2;
    unsigned char kb2[ICO_T_COUNT][ICO_BIND_MAX];
    unsigned char walk2[ICO_BIND_MAX];
    /* [input] trigger_stages (default off; Settings > Controls, shown
       while a pad with an analog trigger is connected): each analog
       trigger is two sources, the half pull (lefttrigger / righttrigger,
       on from ICO_TRIGGER_HALF_ON and on through the full pull) and the
       full pull (lefttrigger_full / righttrigger_full, on from
       ICO_TRIGGER_FULL_ON), each with its own hysteresis per pad
       (trigger_stages.h). Off: every trigger name reads at half
       (BUTTON_ON), the _full ones as the plain trigger. The menus' word
       (gp_menu_word) reads the triggers through the same stages. */
    int trigger_stages;
    /* set by each ico_bindings_step, as hint_down: bit n, a source of
       target ICO_T_SHORTCUT_FIRST + n is held (the gamepad's when gamepad
       is on, the mouse's when mouse is on, the keyboard's always); in
       shortcut_pad_positional bit n also says every held source of it is a
       gamepad source whose default target is a face button or the d-pad
       (Cross, Circle, Square, Triangle, Up, Down, Left, Right), which the
       menus keep by position (gp_menu_word): outside play such a press is
       the menu's, not the shortcut's (window_host.c) */
    unsigned shortcut_down;
    unsigned shortcut_pad_positional;
} IcoBindings;

/* The defaults, the same on every platform. */
void ico_bindings_defaults(IcoBindings *b);
/* The default bindings as config text, for documentation and tests. */
const char *ico_bindings_default_text(void);
/* One [input] setting: key is relative to "input." ("kb.cross", "deadzone",
   ...). 0 applied; -1 unknown key or a name that did not resolve (logged to
   stderr; the rest of the value is still applied). */
int ico_bindings_set(IcoBindings *b, const char *key, const char *value);
/* Names. */
const char *ico_target_name(int target);
int ico_target_from_name(const char *name);
int ico_key_from_name(const char *name);
const char *ico_key_name(int key);
int ico_gp_from_name(const char *name);
const char *ico_gp_name(int src);
/* One snapshot to the virtual pad: advances the mouse stick by raw->dt. */
void ico_bindings_step(IcoBindings *b, const IcoInputRaw *raw, IcoVirtualPad *out);
/* The first held source of target t in raw as ico_bindings_step reads it
   (the gamepad's, then the keyboard's, then the mouse's), for the
   shortcuts' press lines: its kind (ICO_SRC_*) in *kind and its code
   returned; 0 when none is held. */
int ico_bindings_held_source(const IcoBindings *b, const IcoInputRaw *raw, int t, int *kind);
/* After another source was merged into ico_bindings_step's pad (the touch
   look pad, ico_touch_update): mouse_drives stays set only while the pad's
   right stick is still the mouse's own (mouse_x, mouse_y), so a stick that
   came from elsewhere never gets the mouse camera's speed and range. */
void ico_bindings_mouse_merged(IcoBindings *b, const IcoVirtualPad *v);
/* The mouse camera's state (the look offset, its idle time and the
   stick) back to centre: the device layer calls it when the capture mode
   changes. */
void ico_bindings_mouse_reset(IcoBindings *b);

/* config.toml's [input] and [gameplay] onto *b and the pad host, through
   host_config's TOML subset (input_config.c). Missing file: defaults. */
struct IcoToml;
int ico_input_apply_toml(IcoBindings *b, const struct IcoToml *t);

/* --- the remap screen (input_config.c) ------------------------------------- */

/* The bindings the live sources use: input_sdl.c steps this table, the
   Settings menu's remap screen edits it in place, so a change applies on the
   next vsync. Zeroed until ico_input_sdl_init (or a test) fills it. */
IcoBindings *ico_input_live_bindings(void);

/* Source kinds of one binding. */
enum { ICO_SRC_NONE = 0, ICO_SRC_KEY = 1, ICO_SRC_MOUSE = 2, ICO_SRC_PAD = 3 };

/* The device layer reports every new press here (input_sdl.c: a key down, a
   mouse button down, a gamepad button or trigger crossing half, a stick
   axis crossing half: ICO_GP_*_NEG/POS; with [input] trigger_stages on, a
   trigger when its pull is released instead: ICO_GP_*TRIGGER_FULL when the
   pull reached the full stage, the plain trigger otherwise,
   trigger_stages.h ico_trigger_capture_step); code is an ICO_KEY_*, a
   mouse button 1..5 or an ICO_GP_*. */
void ico_input_note_press(int kind, int code);
/* A press for the remap screen's capture only: ico_input_last_press reports
   it, ico_input_last_seen_press_kind does not (an extra button bound to
   nothing, ico_input_note_pad_press). */
void ico_input_note_capture_press(int kind, int code);
/* A gamepad source's new press from the device layer: through
   ico_input_note_press when ico_bindings_press_seen says the player's press
   shows (photo mode's prompts, the controller kind), else for the capture
   only (ico_input_note_capture_press). */
void ico_input_note_pad_press(const IcoBindings *b, int src);
/* The last press: returns a sequence number that changes with every press
   (0 before the first), kind and code when not NULL. The remap screen's
   capture compares the sequence with the one it saw when it started. */
unsigned int ico_input_last_press(int *kind, int *code);
/* The kind (ICO_SRC_*) of the last press that shows, capture-only presses
   left out: photo mode's prompts follow it (keys and mouse, or the pad's
   buttons). */
int ico_input_last_seen_press_kind(void);

/* --- the kind of controller pressed last (pad_kind.c) ----------------------- */

/* Whose button pictures fit the controller in use (port/ui/pad_glyphs.h, the
   Button pictures option's Auto). */
typedef enum IcoPadKind {
    ICO_PAD_KIND_PLAYSTATION = 0,
    ICO_PAD_KIND_XBOX,
    ICO_PAD_KIND_NINTENDO,
    ICO_PAD_KIND_GAMECUBE,
    ICO_PAD_KIND_JOYCON,
    /* a single Joy-Con whose SDL mapping gives SL and SR no shoulder
       buttons (Android's mapping puts them on paddles, which the game does
       not read): the Sideways Joy-Con set with no L1 or R1 picture
       (pad_kind.h ico_pad_kind_of_sdl) */
    ICO_PAD_KIND_JOYCON_NO_SHOULDERS,
    /* SDL's PS4 and PS5 types: the PlayStation 4 / 5 set (the disc's
       pictures, the touchpad on Select); PS3 and the rest stay PlayStation */
    ICO_PAD_KIND_PS45,
    /* by the pad's USB or Bluetooth ids (pad_kind.h ico_pad_kind_of_ids):
       the Stadia controller, the Amazon Luna controller and the NVIDIA
       SHIELD controller */
    ICO_PAD_KIND_STADIA,
    ICO_PAD_KIND_LUNA,
    ICO_PAD_KIND_SHIELD,
    ICO_PAD_KIND_COUNT
} IcoPadKind;

/* The kind of the gamepad whose button (or trigger, or stick past half) was
   pressed last: Xbox for SDL's Xbox 360, Xbox One and Steam types, Nintendo
   for the Switch Pro Controller and a pair of Joy-Cons, GameCube for SDL's
   GameCube type, Joy-Con for a single left or right Joy-Con (held
   sideways; Joy-Con without shoulders where its mapping has no left and
   right shoulder buttons), PlayStation 4 / 5 for SDL's PS4 and PS5 types,
   Stadia, Luna and NVIDIA SHIELD by the pad's ids, whatever its type (pad_kind.h
   ico_pad_kind_of_ids); PlayStation for every other type, and when the last press
   came from the keyboard, the mouse or the touch screen; PlayStation
   before any press and in the headless build (nothing reports there). */
int ico_input_last_pad_kind(void);
/* The device layer's report of a press (input_sdl.c): its kind (anything but
   an IcoPadKind counts as PlayStation) and what pressed, for the log
   line a change writes (first 8, then every 100th): "keyboard", "mouse",
   "touch", or the gamepad's SDL type (pad_kind.h ico_pad_sdl_type_name). */
void ico_input_note_pad_kind(int kind, const char *from);
/* 1 when the last press reported there came from a controller (anything
   but "keyboard", "mouse" and "touch"), 0 when it came from one of those
   three and before any press (the headless build: always 0). The button
   pictures' full-pull rule follows it (port/ui/settings_pads.h). */
int ico_input_last_press_from_pad(void);

/* Bind target to one source of its kind: that device's row for target is
   replaced by the source alone, and the source is taken off every other
   target of the same device (one key, one action). When the source was on
   another target, that target swaps in: it receives target's previous row
   on this device (appended to what it has left, at most ICO_BIND_MAX
   sources; an empty previous row leaves it empty). Assigning a source to
   the target that already holds it changes no other target, unless a
   hand-edited config also lists the source on another one. The other devices' rows
   are kept. 0, or -1 for a bad target, kind or code. */
int ico_bindings_assign(IcoBindings *b, int target, int kind, int code);
/* The target a gamepad source (ICO_GP_*) has in the shipped defaults, as an
   ICO_PAD_* bit; 0 for a stick half-axis. The menus' per-source rule uses it
   (IcoVirtualPad menu_buttons). */
unsigned int ico_bindings_gp_default_target(int src);
/* 1 when a gamepad row of b (any target) holds source src (ICO_GP_*). */
int ico_bindings_pad_source_bound(const IcoBindings *b, int src);
/* Whether a press of gamepad source src shows outside the remap screen's
   capture (the controller kind for Auto button pictures, photo mode's
   prompts): every source but the extra buttons (ICO_GP_MISC1..6), and
   those only while a gamepad row holds them. Unbound by default, so with
   the shipped table an extra button changes nothing a player sees. */
int ico_bindings_press_seen(const IcoBindings *b, int src);
/* The first gamepad source of target's row (ICO_GP_*): the one the Remap
   page lists first and photo mode's prompts stand for; ICO_GP_NONE for an
   empty row, a NULL table or a target out of range. The button pictures'
   full-pull rule reads it (port/ui/settings_pads.h). */
int ico_bindings_pad_first_source(const IcoBindings *b, int target);

/* Which sources hold Start in this snapshot (ICO_START_* bits), for the log
   line the movie player writes when Start skips a movie. */
#define ICO_START_GAMEPAD 1u
#define ICO_START_KEYBOARD 2u
#define ICO_START_MOUSE 4u
#define ICO_START_ESCAPE 8u
#define ICO_START_TOUCH 16u
unsigned int ico_bindings_start_sources(const IcoBindings *b, const IcoInputRaw *raw);
/* The sources of the last live snapshot (input_sdl.c sets it every vsync) and
   their names ("gamepad", "keyboard+touch", "none"; "pad script" while a
   script drives the pad). The name is valid until the next call. */
void ico_input_set_start_sources(unsigned int mask);
const char *ico_input_start_source(void);

/* Clear every device's sources of target. */
void ico_bindings_clear(IcoBindings *b, int target);

/* --- the keyboard's second player (kb2.c) ---------------------------------- */

/* Yorda's rows: the ICO_T_* targets, and walk (her walk keys, walk2) */
#define ICO_KB2_WALK ICO_T_COUNT
/* The rows the remap page lists for Yorda, in its order: the inputs the
   game reads from her pad (docs/port/INPUT.md, the keyboard for player 2):
   the left stick's four directions, walk, Cross, Circle, Triangle, Square
   and R1. */
#define ICO_KB2_ROWS 10
extern const int ico_kb2_rows[ICO_KB2_ROWS];
/* Yorda's keys of a row (ICO_T_* or ICO_KB2_WALK), NULL for another value. */
unsigned char *ico_kb2_row(IcoBindings *b, int row);
/* How many keys Yorda's table holds (walk keys among them). */
int ico_kb2_count(const IcoBindings *b);
/* Bind key code (kind ICO_SRC_KEY only) to Yorda's row: the row holds that
   key alone and the key leaves her other rows (Ico's table is not
   touched: while the switch is on his use of the key is masked instead).
   0, or -1 for another kind, a bad row or key. */
int ico_kb2_assign(IcoBindings *b, int row, int kind, int code);
/* 1 for a row Yorda's table reads from a config line ([input.kb2]): the
   rows her page lists (ico_kb2_rows) and the d-pad's four (the European
   disc reads her d-pad; a hand-written line only); 0 for every other
   target, whose line is ignored with a line (it would only take a key away
   from Ico). */
int ico_kb2_row_read(int row);
/* Ico's player took key code (his remap page, the switch on): the key
   leaves every one of Yorda's rows, so one key belongs to one player and
   the key Ico's row shows works for him.  The count of her keys removed. */
int ico_kb2_release(IcoBindings *b, int code);
/* Clear one of Yorda's rows; every row (her Reset). */
void ico_kb2_clear(IcoBindings *b, int row);
void ico_kb2_clear_all(IcoBindings *b);
/* Player 1's keys: with keyboard_p2 on, every key of Yorda's table is let
   go in key[] (ICO_KEY_COUNT entries) before Ico's step; off, key[] is not
   touched. */
void ico_kb2_mask(const IcoBindings *b, unsigned char *key);
/* One open controller's snapshot (pad) into the merged one (merged, which
   the remap capture and start sources read): gamepads counted, each button
   and trigger at the largest value, each stick axis at the largest
   magnitude, the triggers' stage bits OR'd (trigger_stages.h
   ico_trigger_stages_merge). input_sdl.c sample_pads calls it once per
   open slot. */
void ico_input_raw_merge_pad(IcoInputRaw *merged, const IcoInputRaw *pad);
/* Player 1's snapshot: merged's keyboard (Yorda's keys let go while
   keyboard_p2 is on, ico_kb2_mask), mouse, dt and pad count, with the first
   controller's (slot0: slot 0's own snapshot) buttons, triggers, sticks and
   trigger stages alone: another controller's never reach player 1. */
void ico_kb2_player1_raw(const IcoBindings *b, const IcoInputRaw *merged, const IcoInputRaw *slot0,
                         IcoInputRaw *out);
/* Player 2's pad: the second controller (pad: its gp, axis, gamepads; dt)
   through b's gamepad table with the keyboard and the mouse off, as
   before the switch existed; with keyboard_p2 on, merged (ico_vpad_merge)
   with Yorda's keys read from key[] (the shared keyboard). */
void ico_kb2_player2(const IcoBindings *b, const IcoInputRaw *pad, const unsigned char *key,
                     IcoVirtualPad *out);
/* Port 1's connection: a second controller, or the switch on with at least
   one key in Yorda's table. Logs a change of the switch, the keys' count
   being 0 or not, or the answer: "input: keyboard for player 2: on, 6 keys
   for Yorda, port 1 connected (keys)", "input: keyboard for player 2: off,
   port 1 connected (second controller)", "... on, no keys for Yorda, port
   1 not connected". */
int ico_kb2_port1_present(const IcoBindings *b, int second_pad);
/* The change lines ico_kb2_port1_present has written (tests). */
unsigned int ico_kb2_changes(void);
/* A device's row of target as config text: "Space", "Tab, Backquote",
   "none". kind ICO_SRC_KEY/MOUSE/PAD. */
const char *ico_bindings_row_text(const IcoBindings *b, int kind, int target, char *buf,
                                  unsigned size);
/* The config names of the touch overlay's settings by value ("off",
   "auto", "always", "always_scenes"; "small", "medium", "large";
   bindings.c). */
extern const char *const ico_touch_mode_names[4];
extern const char *const ico_touch_size_names[3];
/* A mouse button's config name ("left", "right", "middle", "x1", "x2"). */
const char *ico_mouse_name(int button);
/* The config names of the mouse buttons by number (0 is "none"), one table
   for the parser (bindings.c) and the writer (input_config.c). */
extern const char *const ico_mouse_names[ICO_MOUSE_BUTTONS];

/* The binding tables into config.toml through port/config (ico_config_set_*;
   the caller saves with ico_config_save): [input.kb], [input.mouse] and
   [input.pad] for each target whose row differs from the default or is
   already in the file, as a string ("Space", "Tab, Backquote", "none";
   bindings.c splits a comma list like an array), [input.kb2] (Yorda's
   keys, kb2.c) for each row that holds a key or is already in the file,
   keyboard_p2, trigger_stages, mouse_sensitivity,
   mouse_camera, camera_invert_x, camera_invert_y (camera_invert_y also
   when it differs from what the file gives, the superseded mouse_invert_y
   included, so a change of the row from an old mouse_invert_y is kept;
   mouse_invert_y itself is never written or changed), mouse_hold,
   mouse_camera_speed,
   mouse_full_range, mouse_return, and touch_mode, touch_size and
   touch_opacity, each when it differs from the default or is already in
   the file. Returns the number of keys set, or -1. */
int ico_input_write_bindings(const IcoBindings *b);
/* Rebuild *b from the defaults and the config's [input] keys as
   port/config reads them (ico_config_get_string): the reload after a
   write. [gameplay] stick_fix is not part of *b and is not reloaded here
   (ico_input_apply_toml applies it). */
void ico_input_reload_bindings(IcoBindings *b);

/* The touch overlay's layout edits (touch_edit.h IcoTouchEdits) in
   config.toml's [touch] tables (input_config.c).
   ico_input_live_touch_edits: the live edits, one static defaulted on first
   use (as the live bindings).
   ico_input_apply_touch_toml: the reader at start-up: touch.snap (true or
   false), touch.grid (2, 4 or 8, else logged and the current grid kept) and
   the string touch.<posture>.<control> ("full", "split", "tabletop"; the
   names of ico_touch_ctl_name): "default" or absent leaves the control
   unset, else the text (touch_edit.h grammar) is parsed in the file's
   touch.format (1 without the key: "hidden" and "o0" read as Off, logged
   as "touch: [touch] without format 2: ... (N controls)") and sanitized. A
   line that does not parse is logged once per key and run
   ("touch: ignoring full.l2 = "..." (why)") and leaves the control at its
   default. gen is bumped when anything was applied. Returns the number of
   keys applied, the format not counted (t may be NULL: 0).
   ico_input_reload_touch_edits: *e rebuilt from the defaults and the
   config's keys as port/config reads them (after a save); gen is bumped
   only when the result differs from what was live.
   ico_input_write_touch_edits: the writer, through ico_config_set_*:
   touch.format = ICO_TOUCH_EDIT_FORMAT whenever any [touch] line is
   written or already there, snap and grid when they differ from the
   default or are in the file, each set control as its text, and each
   unset control whose key is in the file as "default" (lines are never
   deleted); the format is set last, after every line succeeded. A config
   nothing was edited in gains no key. Returns the
   number of keys set (the format among them), or -1. The caller saves. */
struct IcoTouchEdits;
struct IcoToml;
struct IcoTouchEdits *ico_input_live_touch_edits(void);
int ico_input_apply_touch_toml(struct IcoTouchEdits *e, const struct IcoToml *t);
void ico_input_reload_touch_edits(struct IcoTouchEdits *e);
int ico_input_write_touch_edits(const struct IcoTouchEdits *e);

/* v clamped to 0..1, NaN to 0: a pointer or a finger's place on the
   screen (pointer.c, touch.c) */
static inline float ico_clamp01f(float v)
{
    return v > 1.0f ? 1.0f : v > 0.0f ? v : 0.0f;
}

#endif /* ICO_PORT_INPUT_INPUT_H */
