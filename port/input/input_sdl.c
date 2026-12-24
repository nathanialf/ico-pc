/*
 * port/input/input_sdl.c
 *
 * The device layer (input_sdl.h), the touch overlay's SDL side included
 * (touch.h's wiring notes): a direct touch screen's fingers into the
 * mapper, its pad merged with the bindings' once per vsync, the layout
 * from the window's size and safe area, and a copy of what the overlay
 * drawing reads.
 *
 * Gamepads sit in slots (open_pad, pad_slot): slot 0 is the first player's
 * pad and feeds libpad port 0 with the keyboard, the mouse and the touch
 * overlay; slot 1 is the second player's and feeds port 1 alone (Yorda,
 * when the game's two-player control is on); slots 2..7 drive no port,
 * only the remap screen's capture. A pad keeps its slot across a
 * reconnection by serial, path or (when unique) GUID; a different pad
 * plugged in while a player's slot stands empty takes that slot. With
 * Settings > Controls > Keyboard for player 2 on, Yorda's keys (kb2.c)
 * feed port 1 as well and leave port 0.
 */
#include <stdio.h>
#include <string.h>
#include "../core/region.h" /* ico_region_cur: the disc's confirm */
#include "ico_rows.h"       /* port/game: ico_hint_ask_note */
#include "shortcuts.h"      /* the shortcuts' press latch */
#include "diag_host.h"      /* ico_log_limited */
#include "host_config.h"
#include "input.h"
#include "input_sdl.h"
#include "key_hold.h" /* a key let go before the game read the pad */
#include "mouse_look.h"
#include "options.h" /* port/game: Look at Yorda and Camera reset, for the touch gate */
#include "pad_caps.h"
#include "pad_hold.h" /* a controller's press let go before the game read it */
#include "pad_kind.h"
#include "pad_light.h" /* the light bar */
#include "pointer.h"
#include "press_count.h" /* the presses against the game's reads */
#include "touch.h"
#include "touch_eaten.h"
#include "touch_edit.h"
#include "trigger_feel.h" /* the resistance step on a DualSense */
#include "trigger_stages.h"
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS && defined(__ANDROID__)
#include "remote_touch.h" /* the remote's fingers (ico_remote_finger_is) */
#endif
#ifdef __ANDROID__
#include "android/host_android.h" /* port/platform/android: the phone vibrator */
#else
/* no phone vibrator here: a controller is the only rumble */
static void ico_host_vibrate(int amplitude, int ms)
{
    (void)amplitude;
    (void)ms;
}
#endif

/* the mouse rows of Cross and Circle exchanged (ico_pointer_swap_face) */
static void swap_mouse_face(IcoBindings *b)
{
    unsigned char t[ICO_BIND_MAX];

    memcpy(t, b->mouse[ICO_T_CROSS], sizeof(t));
    memcpy(b->mouse[ICO_T_CROSS], b->mouse[ICO_T_CIRCLE], sizeof(t));
    memcpy(b->mouse[ICO_T_CIRCLE], t, sizeof(t));
}

#define MAX_PADS 8
_Static_assert(MAX_PADS == ICO_PAD_CAPS_SLOTS, "pad_caps.h has a record per slot");
#define PAD_ID_TEXT 256
#define RUMBLE_MS 250
#define RUMBLE_REFRESH 8 /* vsyncs between re-issues of a running rumble */

/* the live table (input_config.c), which the Settings menu's remap screen
   edits in place */
#define s_bind (*ico_input_live_bindings())
static IcoInputRaw s_raw;
/* a key pressed and let go inside one pump: kept down until the game's next
   read of the pad (key_hold.h) */
static IcoKeyHold s_keyHold;
_Static_assert(ICO_KEY_COUNT <= ICO_KEY_HOLD_KEYS, "key_hold.h holds every key");
/* SDL's open-pad slots are assigned once per connection and stay attached to
    their joystick IDs until removal; slot 0 is Ico, slot 1 is Yorda. */
static IcoInputRaw s_pad_raw[MAX_PADS];
/* the last snapshot's gamepad sources, for the press edges the remap
   screen's capture reads (ico_input_note_press) */
static unsigned char s_gp_down[ICO_GP_COUNT];
/* the same per slot, for the kind of the pad pressed last (pad_kind.h) */
static unsigned char s_slot_gp_down[MAX_PADS][ICO_GP_COUNT];
static SDL_JoystickID s_pad_id[MAX_PADS];
static SDL_Gamepad *s_pad[MAX_PADS];
/* each slot's presses kept for the game's next read of its port, its trigger
   stages among them (pad_hold.h), and the stages' capture on release
   (trigger_stages.h), reset when a pad opens or closes in the slot */
static IcoPadHold s_padHold[MAX_PADS];
static IcoTriggerCapture s_stage_cap[MAX_PADS];

typedef struct PadIdentity {
    SDL_GUID guid;
    char serial[PAD_ID_TEXT];
    char path[PAD_ID_TEXT];
    int valid;
} PadIdentity;

static PadIdentity s_pad_identity[MAX_PADS];
static unsigned char s_sdl_to_key[SDL_SCANCODE_COUNT];
static int s_capture; /* ICO_CAPTURE_* (mouse_look.h) */
/* Escape or Android's Back, and the button it holds (ico_input_escape) */
static IcoEscapeLatch s_escape;
static float s_acc_dx, s_acc_dy;
static unsigned short s_last_high[MAX_PADS], s_last_low[MAX_PADS];
static int s_rumble_age[MAX_PADS];
static unsigned char s_rumble_took[MAX_PADS];
static int s_phone_vibrating; /* the phone, not a controller, was last sent a rumble */
/* the light bar's sender (pad_light.h): what each slot was sent and when */
static IcoPadLightSender s_light;
static void phone_vibrate_stop(void);
static void state_loaded(void);
static int s_ready;
/* what was pressed before s_cutAt (SDL's time) does not reach the game: a
   save state was loaded, or a progress screen covered the game (s_cutCover:
   then not even what is still down, until it is let go) */
static Uint64 s_cutAt;
static int s_cutCover;
static int s_covered;                           /* covered since the last update */
static unsigned char s_keyCover[ICO_KEY_COUNT]; /* a key up as the screen ended: its repeats are of
                                                   a press under it */
static Uint64 s_last_update;                    /* the snapshot's time, for its dt */
/* the left button went down over a menu the pointer uses, so it stays
   off Cross until it is released (a click there is the pointer's) */
static int s_left_menu;
/* when the menus' pointer was last freed: SDL puts it back where it was
   held as relative mode ends, a motion the player did not make, so the
   motion of the first moment after is not a hover */
static Uint64 s_free_since;
#define POINTER_SETTLE_NS 100000000ull

/* the touch overlay: the mapper's state and zones, whether a direct touch
   screen exists, the output, safe area, density and fold the zones were
   built for, and the copy the presenter's overlay draws from (taken at the
   vsync step; the presenter runs on this thread, between pumps, but never
   reads the mapper while events write it) */
static IcoTouchState s_touch;
static IcoTouchLayout s_touchLayout;
static int s_touchDevice;
static int s_touchW, s_touchH;
static int s_safeX, s_safeY, s_safeW, s_safeH; /* s_safeW 0: the whole output */
static IcoTouchEnv s_touchEnv;                 /* zero: unknown density, no fold */
static IcoTouchOverlay s_touchSnap;
static IcoTouchSceneFade s_sceneFade; /* Always, Start only in scenes */
static int s_touchScene;              /* a scene or a movie plays (window_host.c, once a pump) */
/* the layout editor (touch_edit.h) while the Edit layout page is open: the
   fingers go to it, not to s_touch.  Everything here runs on the window
   thread: the events (ico_window_pump -> ico_input_sdl_event), the vsync
   step (ico_input_sdl_update, the same pump) and the page's tick (the
   game's Main step, between pumps), so the editor's queue needs no lock */
static IcoTouchEditor s_touchEdit;

static void pad_identity_read(PadIdentity *identity, SDL_JoystickID id, SDL_Gamepad *pad)
{
    const char *serial = SDL_GetGamepadSerial(pad);
    const char *path = SDL_GetGamepadPath(pad);

    memset(identity, 0, sizeof(*identity));
    identity->guid = SDL_GetGamepadGUIDForID(id);
    if (serial != NULL) {
        SDL_strlcpy(identity->serial, serial, sizeof(identity->serial));
    }
    if (path != NULL) {
        SDL_strlcpy(identity->path, path, sizeof(identity->path));
    }
    identity->valid = 1;
}

static int identity_slot(const PadIdentity *identity, int first, int end)
{
    int guid_slot = -1;
    int guid_matches = 0;
    int i;

    for (i = first; i < end; i++) {
        const PadIdentity *known = &s_pad_identity[i];

        if (s_pad[i] != NULL || !known->valid) {
            continue;
        }
        if (identity->serial[0] != '\0' && known->serial[0] != '\0') {
            if (strcmp(identity->serial, known->serial) == 0) {
                return i;
            }
            continue;
        }
        if (identity->path[0] != '\0' && known->path[0] != '\0') {
            if (strcmp(identity->path, known->path) == 0) {
                return i;
            }
            continue;
        }
        if (memcmp(&identity->guid, &known->guid, sizeof(identity->guid)) == 0) {
            guid_slot = i;
            guid_matches++;
        }
    }
    return guid_matches == 1 ? guid_slot : -1;
}

static int pad_slot(const PadIdentity *identity)
{
    int slot, i;

    slot = identity_slot(identity, 0, ICO_INPUT_PLAYERS);
    if (slot >= 0) {
        return slot;
    }
    for (i = 0; i < ICO_INPUT_PLAYERS; i++) {
        if (s_pad[i] == NULL && !s_pad_identity[i].valid) {
            return i;
        }
    }
    /* a new pad while a player's slot stands empty (its pad unplugged, a
       different one plugged in): that slot, so the swap keeps a player
       in control; the slot's old identity goes */
    for (i = 0; i < ICO_INPUT_PLAYERS; i++) {
        if (s_pad[i] == NULL) {
            return i;
        }
    }
    slot = identity_slot(identity, ICO_INPUT_PLAYERS, MAX_PADS);
    if (slot >= 0) {
        return slot;
    }
    for (i = ICO_INPUT_PLAYERS; i < MAX_PADS; i++) {
        if (s_pad[i] == NULL && !s_pad_identity[i].valid) {
            return i;
        }
    }
    for (i = ICO_INPUT_PLAYERS; i < MAX_PADS; i++) {
        if (s_pad[i] == NULL) {
            return i;
        }
    }
    return -1;
}

/* what the pad's lefttrigger or righttrigger output is bound to on the
   device: an axis input wins over a button or hat (both on or off) */
static int trigger_kind(SDL_GamepadBinding *const *b, int n, SDL_GamepadAxis axis)
{
    int kind = ICO_PAD_TRIGGER_NONE;

    for (int i = 0; b != NULL && i < n && b[i] != NULL; i++) {
        int k;

        if (b[i]->output_type != SDL_GAMEPAD_BINDTYPE_AXIS || b[i]->output.axis.axis != axis) {
            continue;
        }
        k = b[i]->input_type == SDL_GAMEPAD_BINDTYPE_AXIS ? ICO_PAD_TRIGGER_AXIS
            : b[i]->input_type == SDL_GAMEPAD_BINDTYPE_BUTTON ||
                    b[i]->input_type == SDL_GAMEPAD_BINDTYPE_HAT
                ? ICO_PAD_TRIGGER_BUTTON
                : ICO_PAD_TRIGGER_NONE;
        kind = k > kind ? k : kind;
    }
    return kind;
}

/* the pad's properties (pad_caps.h): its RGB light and trigger rumble
   and its connection, cheap enough to read again (ico_pad_caps_refresh) */
static void pad_props_read(SDL_Gamepad *pad, IcoPadCaps *c)
{
    const SDL_PropertiesID props = SDL_GetGamepadProperties(pad);
    const SDL_JoystickConnectionState conn = SDL_GetGamepadConnectionState(pad);

    c->rgbLight =
        props != 0 && SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN, false);
    c->triggerRumble = props != 0 && SDL_GetBooleanProperty(
                                         props, SDL_PROP_GAMEPAD_CAP_TRIGGER_RUMBLE_BOOLEAN, false);
    c->connection = conn == SDL_JOYSTICK_CONNECTION_WIRED      ? ICO_PAD_CONN_WIRED
                    : conn == SDL_JOYSTICK_CONNECTION_WIRELESS ? ICO_PAD_CONN_WIRELESS
                                                               : ICO_PAD_CONN_UNKNOWN;
}

/* the pad's capabilities (pad_caps.h), read at its open: SDL's type and
   the real type (its GUID's: a Steam virtual pad can report the type Steam
   wrote for it), its properties, and its triggers' bindings */
static void pad_caps_read(SDL_Gamepad *pad, IcoPadCaps *c)
{
    int n = 0;
    SDL_GamepadBinding **b = SDL_GetGamepadBindings(pad, &n);

    memset(c, 0, sizeof(*c));
    c->type = (int)SDL_GetGamepadType(pad);
    c->realType = (int)SDL_GetRealGamepadType(pad);
    pad_props_read(pad, c);
    c->trigger[ICO_PAD_CAPS_LEFT] = trigger_kind(b, n, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    c->trigger[ICO_PAD_CAPS_RIGHT] = trigger_kind(b, n, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    SDL_free(b);
}

int ico_input_sdl_pad_caps_refresh(int slot)
{
    IcoPadCaps now;
    char text[128];

    if (slot < 0 || slot >= MAX_PADS || s_pad[slot] == NULL) {
        return 0;
    }
    memset(&now, 0, sizeof(now));
    pad_props_read(s_pad[slot], &now);
    if (!ico_pad_caps_refresh(slot, &now)) {
        return 0;
    }
    ico_pad_caps_get(slot, &now);
    ico_pad_caps_text(&now, text, sizeof(text));
    fprintf(stderr, "input: gamepad slot %d now (%s)\n", slot, text);
    return 1;
}

static void open_pad(SDL_JoystickID id)
{
    IcoPadCaps caps;
    char capsText[128];
    SDL_Gamepad *pad;
    PadIdentity identity;
    int slot, i;

    for (i = 0; i < MAX_PADS; i++) {
        if (s_pad[i] != NULL && s_pad_id[i] == id) {
            return;
        }
    }
    pad = SDL_OpenGamepad(id);
    if (pad == NULL) {
        return;
    }
    pad_identity_read(&identity, id, pad);
    slot = pad_slot(&identity);
    if (slot < 0) {
        SDL_CloseGamepad(pad);
        return;
    }
    s_pad[slot] = pad;
    s_pad_id[slot] = id;
    s_pad_identity[slot] = identity;
    s_last_high[slot] = s_last_low[slot] = 0;
    s_rumble_age[slot] = 0;
    s_rumble_took[slot] = 0;
    memset(s_slot_gp_down[slot], 0, sizeof(s_slot_gp_down[slot]));
    ico_pad_hold_reset(&s_padHold[slot]);
    memset(&s_stage_cap[slot], 0, sizeof(s_stage_cap[slot]));
    pad_caps_read(pad, &caps);
    ico_pad_caps_set(slot, &caps);
    ico_pad_light_sender_open(&s_light, slot, SDL_GetTicks()); /* the colour at the next pump */
    ico_pad_caps_text(&caps, capsText, sizeof(capsText));
    fprintf(stderr, "input: gamepad slot %d \"%s\" (%s)\n", slot, SDL_GetGamepadName(s_pad[slot]),
            capsText);
    {
        const int type = (int)SDL_GetGamepadType(pad);
        const int vendor = (int)SDL_GetGamepadVendor(pad),
                  product = (int)SDL_GetGamepadProduct(pad);
        /* a single Joy-Con's SL and SR are L1 and R1 only where its mapping
           has the shoulders; the Stadia, Luna and NVIDIA SHIELD pads by their ids
           (pad_kind.h ico_pad_kind_of_sdl) */
        const int kind =
            ico_pad_kind_of_sdl(type,
                                SDL_GamepadHasButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) &&
                                    SDL_GamepadHasButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER),
                                vendor, product);
        /* once a pad: the pictures Auto shows when it is pressed, and why;
           its vendor:product ids name a pad no rule knows in a reporter's
           log */
        fprintf(stderr,
                "input: gamepad slot %d: Auto button pictures %s (SDL gamepad type %s, ids "
                "%04x:%04x, kind %s%s)\n",
                slot, ico_pad_kind_pictures_name(kind), ico_pad_sdl_type_name(type),
                (unsigned)vendor, (unsigned)product, ico_pad_kind_name(kind),
                ico_pad_kind_of_ids(vendor, product) >= 0 ? ", by its ids" : "");
    }
}

void ico_input_sdl_open_pads(void)
{
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);

    for (int i = 0; ids != NULL && i < n; i++) {
        open_pad(ids[i]);
    }
    SDL_free(ids);
}

static int open_pads(void)
{
    int i, n = 0;

    for (i = 0; i < MAX_PADS; i++) {
        n += s_pad[i] != NULL;
    }
    return n;
}

/* the layout in play: one line naming its Hidden and Off controls when that
   list changes (a load, Done, a fold, a size change), "touch: hidden: start,
   dpad; off: select, l2"; one line when it is empty again; nothing for a
   layout with none */
static void touch_states_log(const IcoTouchLayout *l)
{
    static char s_last[256];
    char hidden[128] = "", off[128] = "", line[256];
    int c;

    for (c = 0; c < ICO_TOUCH_CTL_COUNT; c++) {
        const int st = ico_touch_ctl_state(l, c);
        char *list = st == ICO_TOUCH_HIDDEN ? hidden : st == ICO_TOUCH_OFF ? off : NULL;
        size_t used;

        if (list == NULL || (l->absent & (1u << c)) != 0) {
            /* one left out by its setting is not the player's Off
               (touch_gate_log names it) */
            continue;
        }
        used = strlen(list);
        snprintf(list + used, sizeof(hidden) - used, "%s%s", used > 0 ? ", " : "",
                 ico_touch_ctl_name(c));
    }
    if (hidden[0] == '\0' && off[0] == '\0') {
        line[0] = '\0';
    } else {
        snprintf(line, sizeof(line), "hidden: %s; off: %s", hidden[0] ? hidden : "none",
                 off[0] ? off : "none");
    }
    if (strcmp(line, s_last) == 0) {
        return;
    }
    if (line[0] != '\0') {
        fprintf(stderr, "touch: %s\n", line);
    } else {
        fprintf(stderr, "touch: every control shown again\n");
    }
    snprintf(s_last, sizeof(s_last), "%s", line);
}

/* the edited controls drawn smaller than their size (a 300 % D-pad on a
   phone, or beside a fold): one line when that list changes, "touch: drawn
   smaller than set to fit the screen: dpad, stick", one when it empties */
static void touch_fitted_log(const IcoTouchLayout *l)
{
    static unsigned int s_last;
    char list[128] = "";
    int c;

    if (l->fitted == s_last) {
        return;
    }
    s_last = l->fitted;
    for (c = 0; c < ICO_TOUCH_CTL_COUNT; c++) {
        if (l->fitted & (1u << c)) {
            const size_t used = strlen(list);

            snprintf(list + used, sizeof(list) - used, "%s%s", used > 0 ? ", " : "",
                     ico_touch_ctl_name(c));
        }
    }
    if (list[0] != '\0') {
        fprintf(stderr, "touch: drawn smaller than set to fit the screen: %s\n", list);
    } else {
        fprintf(stderr, "touch: every control drawn at its set size again\n");
    }
}

/* after the start-up "layout edits" line: one line per EDITED control of the
   layout in play, "touch: start: hidden at 12,98 150 x 70 px (size medium)",
   in window pixels after the safe-area placement and the clamps, so a layout
   can be read from the log alone. Again only when the lines change (a new
   window size, a fold, Done in the editor). */
static void touch_boxes_log(const IcoTouchLayout *l)
{
    static const char *const kState[3] = {"shown", "hidden", "off"};
    static char s_last[1536];
    char text[1536] = "";
    const IcoTouchEdits *e = ico_input_live_touch_edits();
    int c;

    if (l->rule < 0 || l->rule >= ICO_TOUCH_POSTURES) {
        return;
    }
    for (c = 0; c < ICO_TOUCH_CTL_COUNT; c++) {
        IcoTouchRect b;
        const int st = ico_touch_ctl_state(l, c);
        const size_t used = strlen(text);

        if (!e->ctl[l->rule][c].set || (l->absent & (1u << c)) != 0 ||
            !ico_touch_ctl_box(l, c, &b) || st < 0 || st > 2) {
            continue; /* unedited, or left out by its setting (its edit kept) */
        }
        snprintf(
            text + used, sizeof(text) - used, "touch: %s: %s at %d,%d %d x %d px (size %s)\n",
            ico_touch_ctl_name(c), kState[st], (int)b.x, (int)b.y, (int)b.w, (int)b.h,
            ico_touch_size_names[s_bind.touch_size >= 0 && s_bind.touch_size < 3 ? s_bind.touch_size
                                                                                 : 1]);
    }
    if (strcmp(text, s_last) != 0) {
        fputs(text, stderr);
        snprintf(s_last, sizeof(s_last), "%s", text);
    }
}

/* the buttons a setting brings (touch.h ico_touch_gate_absent): one line
   when that changes from the last layout's, "touch: L3 button shown (Look
   at Yorda is on), R3 button left out (Camera reset is off)"; nothing while
   both stay out (the default) */
static void touch_gate_log(unsigned int absent)
{
    static unsigned int s_last = ICO_TOUCH_GATED;

    if (absent == s_last) {
        return;
    }
    s_last = absent;
    fprintf(stderr,
            "touch: L3 button %s (Look at Yorda is %s), R3 button %s (Camera reset is %s)\n",
            (absent & (1u << ICO_TOUCH_CTL_L3)) ? "left out" : "shown",
            (absent & (1u << ICO_TOUCH_CTL_L3)) ? "off" : "on",
            (absent & (1u << ICO_TOUCH_CTL_R3)) ? "left out" : "shown",
            (absent & (1u << ICO_TOUCH_CTL_R3)) ? "off" : "on");
}

/* the two settings that bring L3 and R3 onto the touch screen, pushed to
   the touch code (touch.h ico_touch_gate_set), which reads no options */
static void touch_gate_push(void)
{
    ico_touch_gate_set(ico_opt_yorda_look(), ico_opt_camera_reset());
}

static void touch_rebuild(void)
{
    IcoTouchInsets in = {0.0f, 0.0f, 0.0f, 0.0f};

    touch_gate_push();

    if (s_touchW <= 0 || s_touchH <= 0) {
        return;
    }
    if (s_safeW > 0 && s_safeH > 0) {
        in.left = (float)s_safeX;
        in.top = (float)s_safeY;
        in.right = (float)(s_touchW - s_safeX - s_safeW);
        in.bottom = (float)(s_touchH - s_safeY - s_safeH);
        in.left = in.left > 0.0f ? in.left : 0.0f;
        in.top = in.top > 0.0f ? in.top : 0.0f;
        in.right = in.right > 0.0f ? in.right : 0.0f;
        in.bottom = in.bottom > 0.0f ? in.bottom : 0.0f;
    }
    s_touchLayout = ico_touch_layout_edits(
        (uint32_t)s_touchW, (uint32_t)s_touchH, in, s_bind.touch_size, &s_touchEnv,
        s_touchEdit.active ? &s_touchEdit.work : ico_input_live_touch_edits());
    touch_gate_log(s_touchLayout.absent);
    if (!s_touchEdit.active) {
        touch_states_log(&s_touchLayout);
        touch_fitted_log(&s_touchLayout);
        touch_boxes_log(&s_touchLayout);
    }
}

/* the edits the layout should carry now: the editor's working copy while
   it is open, else the live ones */
static const IcoTouchEdits *touch_edits_now(void)
{
    return s_touchEdit.active ? &s_touchEdit.work : ico_input_live_touch_edits();
}

/* start-up: one line when the file had edits (none for an untouched config);
   how many of them lie past the safe area (a negative offset: clamped to the
   window, touch_edit.h ico_touch_edit_outside), the rest clamped inside it as
   v0.8.4 clamped every edit */
static void touch_edits_log(void)
{
    const IcoTouchEdits *e = ico_input_live_touch_edits();
    char list[64] = "";
    int total = 0, outside = 0, r, c;

    for (r = 0; r < ICO_TOUCH_POSTURES; r++) {
        int n = 0;

        for (c = 0; c < ICO_TOUCH_CTL_COUNT; c++) {
            n += e->ctl[r][c].set != 0;
            outside += ico_touch_edit_outside(&e->ctl[r][c]);
        }
        if (n > 0) {
            const size_t used = strlen(list);

            snprintf(list + used, sizeof(list) - used, "%s%s", used > 0 ? ", " : "",
                     ico_touch_posture_name(r));
            total += n;
        }
    }
    if (total > 0) {
        fprintf(stderr,
                "touch: layout edits: %d controls in %s (%d past the safe area, the rest kept "
                "inside it)\n",
                total, list, outside);
    }
}

/* a direct touch screen is there: the overlay shows for 5 s from now */
static void touch_found(const char *how)
{
    if (s_touchDevice) {
        return;
    }
    s_touchDevice = 1;
    ico_touch_reset(&s_touch, SDL_GetTicksNS());
    s_touch.look_decay = s_bind.mouse_decay;
    ico_touch_set_gamepads(&s_touch, open_pads(), SDL_GetTicksNS());
    fprintf(stderr, "input: touch screen (%s); touch controls %s\n", how,
            ico_touch_mode_names[s_bind.touch_mode >= 0 && s_bind.touch_mode <= 3
                                     ? s_bind.touch_mode
                                     : ICO_TOUCH_MODE_AUTO]);
}

/* The resistance step on a DualSense's staged trigger (trigger_feel.h):
   each slot's wanted effect from Trigger stages and its bindings, a packet
   only on a change, cleared before the pad closes and at quit, the rumble
   re-sent after a packet (send_rumble).  Android never sends one: its SDL
   reads the pad through the system's input devices, which take no effects. */
static IcoTriggerFeel s_feel;

#if !defined(__ANDROID__)
static int feel_send(void *ctx, int slot, const IcoDsEffects *e, char *why, size_t n)
{
    (void)ctx;
    if (s_pad[slot] == NULL) {
        snprintf(why, n, "no pad");
        return 0;
    }
    if (!SDL_SendGamepadEffect(s_pad[slot], e, (int)sizeof(*e))) {
        snprintf(why, n, "%s", SDL_GetError());
        return 0;
    }
    return 1;
}
#endif

/* once a pump, before send_rumble */
static void trigger_feel_update(void)
{
#if !defined(__ANDROID__)
    for (int i = 0; i < ICO_INPUT_PLAYERS && i < MAX_PADS; i++) {
        IcoTriggerFeelPad p;
        IcoPadCaps caps;

        memset(&p, 0, sizeof(p));
        p.open = s_pad[i] != NULL && ico_pad_caps_get(i, &caps);
        if (p.open) {
            p.type = caps.type;
            p.realType = caps.realType;
            p.connection = caps.connection;
            p.full[0] = ico_input_sdl_full_stage_active(i, ICO_PAD_CAPS_LEFT);
            p.full[1] = ico_input_sdl_full_stage_active(i, ICO_PAD_CAPS_RIGHT);
            p.vendor = p.full[0] || p.full[1] ? SDL_GetGamepadVendor(s_pad[i]) : 0u;
        }
        (void)ico_trigger_feel_step(&s_feel, i, &p, feel_send, NULL);
    }
#endif
}

/* the slot's pad is about to close (or the game to quit): its steps cleared */
static void trigger_feel_release(int slot)
{
#if !defined(__ANDROID__)
    (void)ico_trigger_feel_release(&s_feel, slot, feel_send, NULL);
#else
    (void)slot;
#endif
}

static void close_pad(SDL_JoystickID id)
{
    int i;

    for (i = 0; i < MAX_PADS; i++) {
        if (s_pad[i] != NULL && s_pad_id[i] == id) {
            fprintf(stderr, "input: gamepad slot %d \"%s\" removed\n", i,
                    SDL_GetGamepadName(s_pad[i]));
            trigger_feel_release(i);
            SDL_CloseGamepad(s_pad[i]);
            s_pad[i] = NULL;
            ico_pad_caps_clear(i);
            ico_pad_light_sender_close(&s_light, i);
            ico_pad_hold_reset(&s_padHold[i]);
            memset(&s_stage_cap[i], 0, sizeof(s_stage_cap[i]));
            s_last_high[i] = s_last_low[i] = 0;
            s_rumble_age[i] = 0;
            s_rumble_took[i] = 0;
        }
    }
}

void ico_input_sdl_init(const char *config_path)
{
    IcoToml *t;
    int n = 0, i;

    memset(s_sdl_to_key, 0, sizeof(s_sdl_to_key));
#define KEY(id, name, sdl) s_sdl_to_key[sdl] = ICO_KEY_##id;
#include "keys.def"
#undef KEY
    ico_bindings_defaults(&s_bind);
    if (config_path != NULL) {
        t = ico_toml_load(config_path);
        if (t != NULL) {
            if (ico_input_apply_toml(&s_bind, t) != 0) {
                fprintf(stderr, "input: %s: some settings were ignored\n", config_path);
            }
            /* the layout edits ([touch]); before touch_rebuild below, so the
               first layout carries them */
            ico_input_apply_touch_toml(ico_input_live_touch_edits(), t);
            touch_edits_log();
            ico_toml_free(t);
        } else {
            fprintf(stderr, "input: no %s, default bindings\n", config_path);
        }
    }
    (void)ico_shortcuts_log(&s_bind); /* the shortcuts' sources (shortcuts.h) */
    /* the pads plugged in (window_host.c opened them already for the
       start's summary line: open_pad skips a pad in a slot) */
    ico_input_sdl_open_pads();
    memset(&s_raw, 0, sizeof(s_raw));
    ico_input_set_state_loaded_hook(state_loaded);
    /* the touch overlay: a direct touch screen known at start shows it */
    memset(&s_touch, 0, sizeof(s_touch));
    memset(&s_touchSnap, 0, sizeof(s_touchSnap));
    s_touchDevice = 0;
    ico_touch_set_gamepads(&s_touch, open_pads(), SDL_GetTicksNS());
    {
        SDL_TouchID *touch = SDL_GetTouchDevices(&n);

        for (i = 0; touch != NULL && i < n; i++) {
            if (SDL_GetTouchDeviceType(touch[i]) == SDL_TOUCH_DEVICE_DIRECT) {
                touch_found("at start");
                break;
            }
        }
        SDL_free(touch);
    }
    touch_rebuild();
    ico_input_set_live(1);
    ico_key_hold_init(&s_keyHold);
    s_ready = 1;
}

void ico_input_sdl_set_touch_layout(int w, int h, int sx, int sy, int sw, int sh)
{
    s_touchW = w;
    s_touchH = h;
    s_safeX = sx;
    s_safeY = sy;
    s_safeW = sw;
    s_safeH = sh;
    touch_rebuild();
}

void ico_input_sdl_set_touch_env(const IcoTouchEnv *env)
{
    if (env != NULL) {
        s_touchEnv = *env;
    } else {
        memset(&s_touchEnv, 0, sizeof(s_touchEnv));
    }
    touch_rebuild();
}

int ico_input_sdl_touch_present(void)
{
    return s_touchDevice;
}

int ico_input_sdl_light_present(void)
{
    return ico_pad_caps_any_rgb_light();
}

int ico_input_sdl_axis_trigger_present(void)
{
    return ico_pad_caps_any_axis_trigger();
}

unsigned int ico_input_sdl_ps5_slots(void)
{
    return ico_pad_caps_ps5_slots();
}

int ico_input_sdl_full_stage_active(int slot, int trigger)
{
    IcoPadCaps caps;

    if (slot < 0 || slot >= ICO_INPUT_PLAYERS || s_pad[slot] == NULL ||
        !ico_pad_caps_get(slot, &caps) || trigger < 0 || trigger > 1 ||
        caps.trigger[trigger] != ICO_PAD_TRIGGER_AXIS) {
        return 0;
    }
    return ico_trigger_stages_full_bound(&s_bind, trigger);
}

int ico_input_sdl_pad_caps_text(SDL_JoystickID id, char *out, size_t n)
{
    IcoPadCaps caps;

    for (int i = 0; i < MAX_PADS; i++) {
        if (s_pad[i] != NULL && s_pad_id[i] == id && ico_pad_caps_get(i, &caps)) {
            ico_pad_caps_text(&caps, out, n);
            return 1;
        }
    }
    if (out != NULL && n > 0) {
        out[0] = '\0';
    }
    return 0;
}

int ico_input_sdl_touch_overlay(IcoTouchOverlay *out)
{
    if (out == NULL || !s_touchDevice || !(s_touchSnap.opacity > 0.0f)) {
        return 0;
    }
    *out = s_touchSnap;
    return 1;
}

int ico_input_sdl_touch_safe_layout(IcoTouchLayout *out)
{
    if (out == NULL || !s_touchDevice || s_touchSnap.layout.outW == 0 ||
        s_touchSnap.layout.outH == 0) {
        return 0;
    }
    *out = s_touchSnap.layout;
    return 1;
}

/* The menus by taps while the layout has the D-pad, Cross or Circle Off
   (ico_touch_menu_taps): a finger that goes down over a menu (the pointer's
   ico_pointer_menu) on no working control (ico_touch_blocks_menu_tap: a
   button, or the stick while the disc's confirm works; never the look pad,
   which does nothing in a menu) is the mouse's click there, so a
   player who switched every control off still gets from Back's pause menu
   to Options > Controls > Touch screen > Reset. One finger at a time: a
   new finger that goes down while the click is held (its lift went to the
   editor, or its id was never seen again) lets the old click go and takes
   its own, so the click never stays stuck; touch_tap_drop lets it go
   wherever fingers are dropped (focus lost, the editor opened or closed).
   The first such click of a run is logged, and the first few stale clicks
   a new finger replaced. */
static uint64_t s_tapFinger;
static int s_tapDown;
/* the finger a row tap took from a Hidden control: the controls never see
   it, down to its lift (touch_eaten.h; dropped with the click, review
   finding 4) */
static IcoTouchEaten s_eat;

static void touch_tap_drop(void)
{
    if (s_tapDown) {
        s_tapDown = 0;
        ico_pointer_button(0);
    }
    ico_touch_eaten_drop(&s_eat);
}

/* the disc's confirm control: Cross, Circle on the Japanese and Korean
   discs (port/core/region.h pad_confirm, the pad word's Circle bit 0x20) */
static int confirm_ctl(void)
{
    return ico_region_cur()->pad_confirm == 0x20 ? ICO_TOUCH_CTL_CIRCLE : ICO_TOUCH_CTL_CROSS;
}

/* Returns 1 when this event is a finger the row tap took from a Hidden
   control (touch_finger then keeps it from the controls). */
static int touch_menu_tap(uint64_t id, float fx, float fy, int kind)
{
#if defined(__ANDROID__) || defined(ICO_IOS)
    const int phone = 1;
#else
    const int phone = 0;
#endif
    static int s_tapLogged;
    const int mode = ico_touch_effective_mode(s_bind.touch_mode, s_raw.gamepads, phone);
    /* the row's finger (its lift or cancel lets it go); a DOWN of its id
       is a new finger */
    const int eaten = ico_touch_eaten_event(&s_eat, id, kind);

    if (kind == ICO_TOUCH_DOWN) {
        if (s_tapDown) {
            static int s_staleLogged;
            /* the held click's lift never came: let it go first */
            touch_tap_drop();
            if (++s_staleLogged <= 3) {
                fprintf(stderr,
                        "touch: a menu tap's lift was lost: released it for the next "
                        "tap (%d)\n",
                        s_staleLogged);
            }
        }
        if (!ico_pointer_menu() || !ico_touch_menu_taps(&s_touchLayout) ||
            !ico_touch_accepts(mode, s_raw.gamepads)) {
            return 0;
        }
        {
            static int s_coverLogged;
            const float px = fx * (float)s_touchLayout.outW;
            const float py = fy * (float)s_touchLayout.outH;
            int ctl = -1, layout = -1, row = -1;
            const int cover = ico_touch_menu_tap_cover(&s_touchLayout, px, py, confirm_ctl(), &ctl);

            if (cover != ICO_TOUCH_COVER_NONE) {
                /* a control lies under the finger: a drawn one wins; a
                   Hidden one (not drawn) gives way to a menu row under the
                   finger, and then the finger is the row's alone */
                const int onRow = ico_pointer_row_at(fx, fy, &layout, &row);

                if (onRow && (++s_coverLogged <= 8 || s_coverLogged % 100 == 0)) {
                    fprintf(stderr,
                            "touch: tap at %d,%d on menu row %d (layout %d) over %s %s: the "
                            "%s (%d)\n",
                            (int)px, (int)py, row, layout,
                            cover == ICO_TOUCH_COVER_HIDDEN ? "hidden" : "shown",
                            ico_touch_ctl_name(ctl),
                            cover == ICO_TOUCH_COVER_HIDDEN ? "row" : "control", s_coverLogged);
                }
                if (cover == ICO_TOUCH_COVER_SHOWN || !onRow) {
                    return 0;
                }
                ico_touch_eaten_take(&s_eat, id);
            }
        }
        if (!s_tapLogged) {
            s_tapLogged = 1;
            fprintf(stderr, "touch: the d-pad, cross or circle is off: a tap on a menu row "
                            "clicks it\n");
        }
        s_tapFinger = id;
        s_tapDown = 1;
        ico_pointer_move(fx, fy);
        ico_pointer_button(1);
    } else if (s_tapDown &&
               (kind == ICO_TOUCH_CANCEL || (kind == ICO_TOUCH_UP && id == s_tapFinger))) {
        /* the place stays: a tap shorter than a Main tick is still taken
           there (ico_pointer_take reads the click with its place) */
        s_tapDown = 0;
        ico_pointer_button(0);
    }
    return kind == ICO_TOUCH_DOWN ? s_eat.on && s_eat.finger == id : eaten;
}

/* a direct touch screen's finger (and an rc build's remote's,
   ico_input_sdl_remote_finger): the layout editor, the menus' taps, the
   mapper; x, y 0..1 of the window, ns SDL's time */
static void touch_finger_at(uint64_t id, float x, float y, int kind, uint64_t ns)
{
    touch_found("first touch");
    if (kind == ICO_TOUCH_DOWN) {
        ico_input_note_pad_kind(ICO_PAD_KIND_PLAYSTATION, "touch");
        ico_pointer_touch_down(); /* "any button" counts a tap anywhere (pointer.h) */
    }
    if (s_touchEdit.active) {
        ico_touch_edit_event(&s_touchEdit, id, x, y, kind, ns);
        return;
    }
    if (touch_menu_tap(id, x, y, kind)) {
        return;
    }
    ico_touch_event(&s_touch, id, x, y, kind, ns);
}

static void touch_finger(const SDL_Event *e, int kind)
{
    if (SDL_GetTouchDeviceType(e->tfinger.touchID) != SDL_TOUCH_DEVICE_DIRECT) {
        return; /* a trackpad's fingers (macOS) are not the overlay's */
    }
    touch_finger_at((uint64_t)e->tfinger.fingerID, e->tfinger.x, e->tfinger.y, kind,
                    e->tfinger.timestamp);
}

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS && defined(__ANDROID__)
void ico_input_sdl_remote_finger(uint64_t id, float x, float y, int kind)
{
    if (s_ready) {
        touch_finger_at(id, x, y, kind, SDL_GetTicksNS());
    }
}

void ico_input_sdl_remote_touch_now(IcoRemoteTouchNow *out)
{
    const int mode = ico_touch_effective_mode(s_bind.touch_mode, s_raw.gamepads, 1);

    memset(out, 0, sizeof(*out));
    out->device = s_touchDevice;
    out->editing = s_touchEdit.active;
    out->acts = ico_touch_accepts(mode, s_raw.gamepads);
    out->shown = s_touchDevice && s_touchSnap.opacity > 0.0f;
    out->pressed = s_touch.pressed;
    out->look = s_touch.lookActive;
    out->stick = s_touch.stickActive;
    for (int i = 0; i < ICO_TOUCH_FINGERS; i++) {
        if (s_touch.finger[i].used) {
            out->fingers++;
            if (ico_remote_finger_is(s_touch.finger[i].id)) {
                out->remote++;
                out->remoteMask |= 1u << (unsigned)(s_touch.finger[i].id & 0xFFu);
            }
        }
    }
}
#endif

/* an event's own time, now where the system gives none */
static Uint64 event_at(const SDL_Event *e)
{
    const Uint64 now = SDL_GetTicksNS();

    return e->common.timestamp != 0 && e->common.timestamp < now ? e->common.timestamp : now;
}

/* the short presses kept: let go */
static void drop_kept(void)
{
    ico_key_hold_drop(&s_keyHold, s_raw.key, ICO_KEY_COUNT);
    for (int i = 0; i < MAX_PADS; i++) {
        ico_pad_hold_clear(&s_padHold[i]);
    }
}

/* ico_input_state_loaded's */
static void state_loaded(void)
{
    if (!s_ready) {
        return;
    }
    drop_kept();
    s_cutAt = SDL_GetTicksNS();
    s_cutCover = 0;
}

void ico_input_sdl_covered(void)
{
    s_covered = 1;
}

/* the first update after a screen that covered the game */
static void uncover(void)
{
    static unsigned long s_said;

    s_covered = 0;
    SDL_UpdateJoysticks(); /* what SDL has not raised yet is of before, too */
    for (int i = 0; i < MAX_PADS; i++) {
        ico_pad_hold_cover(&s_padHold[i]);
    }
    ico_input_state_loaded(); /* the kept ones as at a state's load, the touch screen's too */
    for (int k = 0; k < ICO_KEY_COUNT; k++) {
        s_keyCover[k] = !s_raw.key[k];
    }
    ico_touch_drop_taps(&s_touch);
    ico_pointer_drop_clicks();
    s_cutAt = SDL_GetTicksNS();
    s_cutCover = 1;
    if (++s_said <= 8 || s_said % 100 == 0) {
        fprintf(stderr,
                "input: a screen covered the game: what was pressed under it does not reach the "
                "game (%lu so far)\n",
                s_said);
    }
}

static void touch_cancel(void)
{
    touch_tap_drop(); /* and the row's finger */
    if (s_touchEdit.active) {
        /* focus lost: the editor drops a drag and keeps its edits */
        ico_touch_edit_event(&s_touchEdit, 0, 0.0f, 0.0f, ICO_TOUCH_CANCEL, SDL_GetTicksNS());
    }
    if (s_touchDevice) {
        ico_touch_event(&s_touch, 0, 0.0f, 0.0f, ICO_TOUCH_CANCEL, SDL_GetTicksNS());
    }
}

static void clear_held(void)
{
    memset(s_raw.key, 0, sizeof(s_raw.key));
    ico_key_hold_clear(&s_keyHold);
    for (int i = 0; i < MAX_PADS; i++) {
        ico_pad_hold_clear(&s_padHold[i]);
    }
    memset(s_raw.mouse, 0, sizeof(s_raw.mouse));
    s_acc_dx = s_acc_dy = 0.0f;
    s_left_menu = 0;
    ico_escape_latch(&s_escape, 0, NULL);
}

/* whether the pointer is the menus' (free, not the camera's; with
   [input] mouse = false the mouse does nothing, in the menus too) */
static int pointer_free(void)
{
    return s_capture == ICO_CAPTURE_OFF && s_bind.mouse_on;
}

/* the pointer's place from a window position (points), as 0..1 of
   the window's size */
static void pointer_at(SDL_WindowID id, float x, float y)
{
    SDL_Window *w = SDL_GetWindowFromID(id);
    int ww = 0, wh = 0;

    if (w == NULL || !SDL_GetWindowSize(w, &ww, &wh) || ww <= 0 || wh <= 0) {
        return;
    }
    ico_pointer_move(x / (float)ww, y / (float)wh);
}

/* SDL synthesizes mouse events from touches (SDL_TOUCH_MOUSEID); with the
   overlay active the fingers are already handled as touches, so those
   mouse events are dropped (else a tap is a click and a drag a look too) */
static int touch_synth_mouse(SDL_MouseID which)
{
    return which == SDL_TOUCH_MOUSEID && s_touchDevice && s_bind.touch_mode != ICO_TOUCH_MODE_OFF;
}

static IcoPressCount s_presses;

/* a controller button's event code as the bindings name it (0: one they do
   not know) */
static int pad_event_code(unsigned button)
{
    static const unsigned char code[SDL_GAMEPAD_BUTTON_COUNT] = {
        [SDL_GAMEPAD_BUTTON_SOUTH] = ICO_GP_SOUTH,
        [SDL_GAMEPAD_BUTTON_EAST] = ICO_GP_EAST,
        [SDL_GAMEPAD_BUTTON_WEST] = ICO_GP_WEST,
        [SDL_GAMEPAD_BUTTON_NORTH] = ICO_GP_NORTH,
        [SDL_GAMEPAD_BUTTON_BACK] = ICO_GP_BACK,
        [SDL_GAMEPAD_BUTTON_START] = ICO_GP_START,
        [SDL_GAMEPAD_BUTTON_LEFT_STICK] = ICO_GP_LSTICK,
        [SDL_GAMEPAD_BUTTON_RIGHT_STICK] = ICO_GP_RSTICK,
        [SDL_GAMEPAD_BUTTON_LEFT_SHOULDER] = ICO_GP_LSHOULDER,
        [SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER] = ICO_GP_RSHOULDER,
        [SDL_GAMEPAD_BUTTON_DPAD_UP] = ICO_GP_DPUP,
        [SDL_GAMEPAD_BUTTON_DPAD_DOWN] = ICO_GP_DPDOWN,
        [SDL_GAMEPAD_BUTTON_DPAD_LEFT] = ICO_GP_DPLEFT,
        [SDL_GAMEPAD_BUTTON_DPAD_RIGHT] = ICO_GP_DPRIGHT,
        [SDL_GAMEPAD_BUTTON_MISC1] = ICO_GP_MISC1,
        [SDL_GAMEPAD_BUTTON_MISC2] = ICO_GP_MISC2,
        [SDL_GAMEPAD_BUTTON_MISC3] = ICO_GP_MISC3,
        [SDL_GAMEPAD_BUTTON_MISC4] = ICO_GP_MISC4,
        [SDL_GAMEPAD_BUTTON_MISC5] = ICO_GP_MISC5,
        [SDL_GAMEPAD_BUTTON_MISC6] = ICO_GP_MISC6,
        [SDL_GAMEPAD_BUTTON_TOUCHPAD] = ICO_GP_TOUCHPAD,
    };

    return button < SDL_GAMEPAD_BUTTON_COUNT ? code[button] : 0;
}

/* a key's or a controller button's event into the presses' count */
static void press_count(const SDL_Event *e)
{
    const Uint64 now = SDL_GetTicksNS();
    IcoPressEvent p = {0};
    Uint64 at;

    if (e->type == SDL_EVENT_KEY_DOWN || e->type == SDL_EVENT_KEY_UP) {
        if (e->key.repeat || (unsigned)e->key.scancode >= SDL_SCANCODE_COUNT ||
            s_sdl_to_key[e->key.scancode] == 0) {
            return;
        }
        p.code = (unsigned)e->key.scancode;
        p.down = e->key.down;
        p.buttons = ico_press_count_buttons(&s_bind, 0, s_sdl_to_key[e->key.scancode]);
        at = e->key.timestamp;
    } else if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e->type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        p.pad = 1;
        p.dev = e->gbutton.which;
        p.code = e->gbutton.button;
        p.down = e->gbutton.down;
        /* player 1's controller alone: another's presses are not the game's
           first pad's */
        if (s_pad[0] != NULL && SDL_GetGamepadID(s_pad[0]) == e->gbutton.which) {
            p.buttons = ico_press_count_buttons(&s_bind, 1, pad_event_code(e->gbutton.button));
        }
        at = e->gbutton.timestamp;
    } else {
        return;
    }
    p.waitMs = now > at ? (double)(now - at) / 1e6 : -1.0;
    ico_press_count_event(&s_presses, &p, ico_input_pad_reads(0), ico_input_pad_seen());
}

static float axis_v(Sint16 value)
{
    const float v = (float)value / 32767.0f;

    return v < -1.0f ? -1.0f : v;
}

/* whether each trigger of the slot's pad is an axis on it (pad_caps.h) */
static void trigger_axes(int slot, int axis[2])
{
    IcoPadCaps caps;

    ico_pad_caps_get(slot, &caps);
    axis[0] = caps.trigger[ICO_PAD_CAPS_LEFT] == ICO_PAD_TRIGGER_AXIS;
    axis[1] = caps.trigger[ICO_PAD_CAPS_RIGHT] == ICO_PAD_TRIGGER_AXIS;
}

/* a controller's button or axis event to its slot: a press let go before the
   next sample is kept for the game's next read (pad_hold.h) */
static void pad_event(const SDL_Event *e)
{
    const int button = e->type != SDL_EVENT_GAMEPAD_AXIS_MOTION;
    const SDL_JoystickID which = button ? e->gbutton.which : e->gaxis.which;
    const Uint64 at = event_at(e);
    const int old = at < s_cutAt; /* before a state's load or a screen's end */
    int slot = 0;

    while (slot < MAX_PADS && (s_pad[slot] == NULL || s_pad_id[slot] != which)) {
        slot++;
    }
    if (slot == MAX_PADS) {
        return;
    }
    if (button) {
        const int src = pad_event_code(e->gbutton.button);

        if (!old || !e->gbutton.down) {
            ico_pad_hold_button(&s_padHold[slot], src, e->gbutton.down, at);
        } else if (s_cutCover) {
            ico_pad_hold_cover_press(&s_padHold[slot], src);
        }
        return;
    }
    if (old) {
        return; /* the next sample polls where it is */
    }
    switch (e->gaxis.axis) {
    case SDL_GAMEPAD_AXIS_LEFT_TRIGGER:
    case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: {
        const int k = e->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
        int axis[2];

        trigger_axes(slot, axis);
        ico_pad_hold_trigger(&s_padHold[slot], k, axis_v(e->gaxis.value), axis[k], at);
        break;
    }
    case SDL_GAMEPAD_AXIS_LEFTX:
    case SDL_GAMEPAD_AXIS_LEFTY:
    case SDL_GAMEPAD_AXIS_RIGHTX:
    case SDL_GAMEPAD_AXIS_RIGHTY:
        ico_pad_hold_stick(&s_padHold[slot], e->gaxis.axis - SDL_GAMEPAD_AXIS_LEFTX,
                           axis_v(e->gaxis.value), at);
        break;
    default:
        break;
    }
}

void ico_input_sdl_block_line(void)
{
    char text[640];

    if (ico_press_count_block(&s_presses, ico_input_pad_reads(0), ico_input_pad_seen(), text,
                              sizeof(text)) > 0) {
        fprintf(stderr, "input: %s\n", text);
    }
}

void ico_input_sdl_event(const SDL_Event *e)
{
    if (!s_ready) {
        return;
    }
    press_count(e);
    switch (e->type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if ((unsigned)e->key.scancode < SDL_SCANCODE_COUNT && s_sdl_to_key[e->key.scancode] != 0) {
            /* a release before the game read the press keeps the key down
               for that read (key_hold.h); one from before a state's load
               or a screen's end does not */
            const int key = s_sdl_to_key[e->key.scancode], down = e->type == SDL_EVENT_KEY_DOWN;
            const Uint64 at = event_at(e);
            const int old = down && at < s_cutAt;

            if (down && s_keyCover[key] && (e->key.repeat || (old && s_cutCover))) {
                break; /* pressed under the screen */
            }
            s_keyCover[key] = 0;
            s_raw.key[key] = (unsigned char)ico_key_hold_event(
                &s_keyHold, key, down, ico_input_pad_reads(0) - (old ? 1ul : 0ul), at);
            if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) {
                ico_input_note_press(ICO_SRC_KEY, s_sdl_to_key[e->key.scancode]);
                ico_input_note_pad_kind(ICO_PAD_KIND_PLAYSTATION, "keyboard");
            }
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        pad_event(e);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        /* SDL: 1 left, 2 middle, 3 right, 4 x1, 5 x2; ours: 1 left, 2 right, 3 middle */
        static const unsigned char map[6] = {0, 1, 3, 2, 4, 5};

        if (touch_synth_mouse(e->button.which)) {
            break;
        }
        if (e->button.button >= 1 && e->button.button <= 5) {
            const int down = e->type == SDL_EVENT_MOUSE_BUTTON_DOWN;

            s_raw.mouse[map[e->button.button]] = (unsigned char)down;
            if (down) {
                ico_input_note_press(ICO_SRC_MOUSE, map[e->button.button]);
                ico_input_note_pad_kind(ICO_PAD_KIND_PLAYSTATION, "mouse");
            }
            /* the menus' pointer, while it is free: the left button
               clicks (and, pressed over a menu, is not Cross until it is
               released); the others only show the pointer is in use */
            if (e->button.button == SDL_BUTTON_LEFT) {
                if (down) {
                    s_left_menu = pointer_free() && ico_pointer_menu();
                } else {
                    s_left_menu = 0;
                }
            }
            if (pointer_free()) {
                if (e->button.button == SDL_BUTTON_LEFT) {
                    if (down) {
                        pointer_at(e->button.windowID, e->button.x, e->button.y);
                    }
                    ico_pointer_button(down);
                } else if (down) {
                    ico_pointer_other_button();
                }
            }
        }
        break;
    }
    case SDL_EVENT_MOUSE_MOTION:
        if (touch_synth_mouse(e->motion.which)) {
            break;
        }
        if (s_capture == ICO_CAPTURE_STICK) {
            /* play: the right stick (bindings.c's held look offset) */
            s_acc_dx += e->motion.xrel;
            s_acc_dy += e->motion.yrel;
        } else if (s_capture == ICO_CAPTURE_DELTA) {
            /* photo mode: its screen takes the motion each Main tick */
            ico_mouse_look_add(e->motion.xrel, e->motion.yrel);
        } else if (pointer_free() && e->motion.timestamp >= s_free_since + POINTER_SETTLE_NS) {
            /* free, the menus' pointer */
            pointer_at(e->motion.windowID, e->motion.x, e->motion.y);
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        /* the menus' wheel, up (away from the player) positive; a
           flipped direction (natural scrolling) is turned back */
        if (touch_synth_mouse(e->wheel.which) || !pointer_free()) {
            break;
        }
        ico_pointer_wheel(e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e->wheel.y : e->wheel.y);
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        ico_pointer_leave();
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        clear_held();
        touch_cancel();
        phone_vibrate_stop();
        ico_pointer_leave();
        break;
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        /* nothing stays held while the app is away (Android) */
        touch_cancel();
        phone_vibrate_stop();
        break;
    case SDL_EVENT_FINGER_DOWN:
        touch_finger(e, ICO_TOUCH_DOWN);
        break;
    case SDL_EVENT_FINGER_MOTION:
        touch_finger(e, ICO_TOUCH_MOVE);
        break;
    case SDL_EVENT_FINGER_UP:
        touch_finger(e, ICO_TOUCH_UP);
        break;
    case SDL_EVENT_FINGER_CANCELED:
        touch_finger(e, ICO_TOUCH_CANCEL);
        break;
    case SDL_EVENT_GAMEPAD_ADDED:
        open_pad(e->gdevice.which);
        ico_touch_set_gamepads(&s_touch, open_pads(), SDL_GetTicksNS());
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        close_pad(e->gdevice.which);
        ico_touch_set_gamepads(&s_touch, open_pads(), SDL_GetTicksNS());
        break;
    case SDL_EVENT_GAMEPAD_REMAPPED:
        /* the only event SDL 3.4.18 raises for an open pad's description
           changing (SDL_events.h): its properties read again */
        for (int i = 0; i < MAX_PADS; i++) {
            if (s_pad[i] != NULL && s_pad_id[i] == e->gdevice.which) {
                (void)ico_input_sdl_pad_caps_refresh(i);
            }
        }
        break;
    default:
        break;
    }
}

void ico_input_sdl_set_touch_scene(int scene)
{
    scene = scene != 0;
    if (scene != s_touchScene) {
        /* the first 8, then every 100th; counted in the end-of-run summary */
        ico_log_limited("touch: scene", "touch: scene %s (touch controls %s)",
                        scene ? "begins" : "ends",
                        ico_touch_mode_names[s_bind.touch_mode >= 0 && s_bind.touch_mode <= 3
                                                 ? s_bind.touch_mode
                                                 : ICO_TOUCH_MODE_AUTO]);
    }
    s_touchScene = scene;
}

void ico_input_sdl_set_capture(int mode)
{
    if (mode == s_capture) {
        return;
    }
    /* any change starts the look from centre, so play does not keep
       a turn from before a menu and photo mode not a move from play */
    s_capture = mode;
    s_acc_dx = s_acc_dy = 0.0f;
    /* a held pointer has no place in the menus; the next move after
       it is freed gives it one */
    ico_pointer_leave();
    s_free_since = mode == ICO_CAPTURE_OFF ? SDL_GetTicksNS() : 0;
    ico_bindings_mouse_reset(&s_bind);
    ico_mouse_look_reset();
}

static float axis_f(SDL_Gamepad *g, SDL_GamepadAxis a)
{
    return axis_v(SDL_GetGamepadAxis(g, a));
}

/* the presses the hold carried to a read, folded and dropped, over every
   slot: a line for the first 8 of each, then every 100th */
static void pad_hold_lines(void)
{
    static const char *const what[3] = {
        " let go between two reads of the pad kept for the game's next read",
        " behind others, faster than the game reads the pad, left out",
        (" dropped: the game did not read the pad in time, or a screen or a loaded state came "
         "between")};
    static unsigned long s_said[3];
    unsigned long now[3] = {0, 0, 0};

    for (int i = 0; i < MAX_PADS; i++) {
        now[0] += s_padHold[i].kept;
        now[1] += s_padHold[i].leftOut;
        now[2] += s_padHold[i].dropped;
    }
    ico_press_count_hold(&s_presses, (unsigned)(now[1] - s_said[1]),
                         (unsigned)(now[2] - s_said[2]));
    for (int i = 0; i < 3; i++) {
        if (now[i] != s_said[i] && (now[i] <= 8 || now[i] / 100 != s_said[i] / 100)) {
            fprintf(
                stderr,
                "input: a controller's press (a button, a trigger or a stick push)%s (%lu so far)\n",
                what[i], now[i]);
        }
        s_said[i] = now[i];
    }
}

static void sample_pads(void)
{
    static const SDL_GamepadButton btn[ICO_GP_BUTTONS] = {
        SDL_GAMEPAD_BUTTON_INVALID,        SDL_GAMEPAD_BUTTON_SOUTH,
        SDL_GAMEPAD_BUTTON_EAST,           SDL_GAMEPAD_BUTTON_WEST,
        SDL_GAMEPAD_BUTTON_NORTH,          SDL_GAMEPAD_BUTTON_BACK,
        SDL_GAMEPAD_BUTTON_START,          SDL_GAMEPAD_BUTTON_LEFT_STICK,
        SDL_GAMEPAD_BUTTON_RIGHT_STICK,    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
        SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_DPAD_UP,
        SDL_GAMEPAD_BUTTON_DPAD_DOWN,      SDL_GAMEPAD_BUTTON_DPAD_LEFT,
        SDL_GAMEPAD_BUTTON_DPAD_RIGHT,     SDL_GAMEPAD_BUTTON_INVALID,
        SDL_GAMEPAD_BUTTON_INVALID,        SDL_GAMEPAD_BUTTON_MISC1,
        SDL_GAMEPAD_BUTTON_MISC2,          SDL_GAMEPAD_BUTTON_MISC3,
        SDL_GAMEPAD_BUTTON_MISC4,          SDL_GAMEPAD_BUTTON_MISC5,
        SDL_GAMEPAD_BUTTON_MISC6,          SDL_GAMEPAD_BUTTON_TOUCHPAD};
    static const SDL_GamepadAxis ax[4] = {SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY,
                                          SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY};
    int i, j;

    memset(s_raw.gp, 0, sizeof(s_raw.gp));
    memset(s_raw.axis, 0, sizeof(s_raw.axis));
    memset(s_raw.stage, 0, sizeof(s_raw.stage));
    s_raw.dir = s_raw.dir_set = 0;
    memset(s_pad_raw, 0, sizeof(s_pad_raw));
    s_raw.gamepads = 0;
    for (i = 0; i < MAX_PADS; i++) {
        SDL_Gamepad *g = s_pad[i];
        IcoInputRaw *raw = &s_pad_raw[i];

        if (g == NULL) {
            continue;
        }
        raw->gamepads = 1;
        for (j = 1; j < ICO_GP_BUTTONS; j++) {
            if (btn[j] != SDL_GAMEPAD_BUTTON_INVALID && SDL_GetGamepadButton(g, btn[j])) {
                raw->gp[j] = 1.0f;
            }
        }
        raw->gp[ICO_GP_LTRIGGER] = axis_f(g, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
        raw->gp[ICO_GP_RTRIGGER] = axis_f(g, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
        for (j = 0; j < 4; j++) {
            raw->axis[j] = axis_f(g, ax[j]);
        }
        {
            /* a press that came and went, kept for the game's next read of
               the player's port (a slot past the players': port 0's), and
               the triggers' stages through this pad's own hysteresis (an
               axis trigger staged, a button one at half); the merged
               snapshot takes the OR of the pads' bits, never a stage of
               the merged value (pad_hold.h, trigger_stages.h) */
            int axis[2];

            trigger_axes(i, axis);
            ico_pad_hold_sample(&s_padHold[i], raw, axis,
                                ico_input_pad_reads(i < ICO_INPUT_PLAYERS ? i : 0),
                                SDL_GetTicksNS());
        }
        /* the merged snapshot (the remap capture's, the start sources');
           each player steps with its own slot's (ico_kb2_player1_raw,
           ico_kb2_player2) */
        ico_input_raw_merge_pad(&s_raw, raw);
    }
    pad_hold_lines();
}

/* source j (a button, a trigger, a stick direction) of a sampled pad, for the
   press edges below: a direction kept for a read counts as pushed, one whose
   release is given as let go */
static float source_value(const IcoInputRaw *raw, int j)
{
    const int d = j - ICO_GP_LX_NEG;
    float v;

    if (j < ICO_GP_BUTTONS) {
        return raw->gp[j];
    }
    v = d % 2 == 0 ? -raw->axis[d / 2] : raw->axis[d / 2]; /* lx ly rx ry */
    if (raw->dir_set && (raw->dir >> d & 1) != (v >= 0.5f)) {
        v = (raw->dir >> d & 1) != 0 ? 1.0f : 0.0f;
    }
    return v;
}

/* stops the phone's vibration if it was started */
static void phone_vibrate_stop(void)
{
    if (s_phone_vibrating) {
        s_phone_vibrating = 0;
        ico_host_vibrate(0, 0);
    }
}

static void send_rumble(void)
{
    unsigned short phone_high = 0, phone_low = 0;
    int i, phone_taken = 0;

    for (i = 0; i < MAX_PADS; i++) {
        const int port = i < ICO_INPUT_PLAYERS ? i : 0;
        unsigned short high, low;
        int changed;

        if (s_bind.rumble) {
            ico_input_rumble_get_for_port(port, &high, &low);
        } else {
            high = low = 0;
        }
        s_rumble_age[i]++;
        /* a trigger packet went out: the running rumble again at once,
           handed so SDL does not skip it (trigger_feel.h) */
        unsigned short sendHigh = high, sendLow = low;
        const int owed = ico_trigger_feel_rumble_take(&s_feel, i, &sendHigh, &sendLow);

        changed = owed || high != s_last_high[i] || low != s_last_low[i] ||
                  ((high != 0 || low != 0) && s_rumble_age[i] >= RUMBLE_REFRESH);
        if (changed) {
            s_rumble_age[i] = 0;
            s_last_high[i] = high;
            s_last_low[i] = low;
            s_rumble_took[i] =
                s_pad[i] != NULL && SDL_RumbleGamepad(s_pad[i], sendLow, sendHigh,
                                                      high != 0 || low != 0 ? RUMBLE_MS : 0);
        } else if (s_pad[i] == NULL) {
            s_rumble_took[i] = 0;
        }
        if (port == 0 && s_rumble_took[i]) {
            phone_taken = 1;
        }
        if (i == 0) {
            phone_high = high;
            phone_low = low;
        }
    }
    /* no controller took it: the phone's own vibrator does (the same values
       the game's vibration setting and [input] rumble already produced, so
       Off in either gives zero here). Called on SDL's main thread, which
       is where the host loop runs this. */
    if ((phone_high != 0 || phone_low != 0) && !phone_taken) {
        /* one vibrator for two motors: the stronger of the two, the small
           motor (on or off, pad_host.c) counting as full strength and the
           large one by its level; at least 1 so a weak large motor alone
           still vibrates */
        const int small_amp = phone_high != 0 ? 255 : 0;
        const int large_amp = phone_low / 257;
        int amp = small_amp > large_amp ? small_amp : large_amp;

        if (amp < 1) {
            amp = 1;
        }

        ico_host_vibrate(amp, RUMBLE_MS);
        s_phone_vibrating = 1;
    } else {
        phone_vibrate_stop();
    }
}

/* the light bar (pad_light.h): SDL_SetGamepadLED for one slot; the first
   colour a pad takes since its open gets one line (Bluetooth: a DualSense
   shows it once its connection light has finished, SDL holds it back until
   then) */
static int light_send(void *ctx, int slot, IcoPadLightRgb c, int first, char *why, size_t n)
{
    IcoPadCaps caps;

    (void)ctx;
    if (s_pad[slot] == NULL) {
        snprintf(why, n, "no pad");
        return 0;
    }
    {
        /* the call's own time, for the summary line (pad_light.h
           ico_pad_light_summary) */
        const Uint64 t0 = SDL_GetTicksNS();
        const bool ok = SDL_SetGamepadLED(s_pad[slot], c.r, c.g, c.b);

        ico_pad_light_sender_note_call(&s_light, slot, SDL_GetTicksNS() - t0);
        if (!ok) {
            snprintf(why, n, "%s", SDL_GetError());
            return 0;
        }
    }
    if (first) {
        (void)ico_pad_caps_get(slot, &caps);
        fprintf(stderr,
                "input: light bar: gamepad slot %d \"%s\" (%s) driven, first colour %02X%02X%02X\n",
                slot, SDL_GetGamepadName(s_pad[slot]),
                ico_pad_caps_connection_name(caps.connection), c.r, c.g, c.b);
    }
    return 1;
}

/* the slots whose pad has an RGB light (their capability records); a pad
   that reported none at its open is read again a few times while the
   option is on (ico_pad_light_caps_check: a Bluetooth pad may report it
   later, and SDL raises no event for it), silently, then one line */
static unsigned int light_slots(Uint64 now, int on)
{
    unsigned int lights = 0;
    IcoPadCaps caps;

    for (int i = 0; i < MAX_PADS; i++) {
        int lit;

        if (s_pad[i] == NULL) {
            continue;
        }
        lit = ico_pad_caps_get(i, &caps) && caps.rgbLight;
        switch (ico_pad_light_caps_check(&s_light, i, now, lit, on)) {
        case 1:
            (void)ico_input_sdl_pad_caps_refresh(i); /* logs a change */
            lit = ico_pad_caps_get(i, &caps) && caps.rgbLight;
            break;
        case -1:
            fprintf(stderr,
                    "input: light bar: gamepad slot %d \"%s\" reports no RGB light (SDL's RGB "
                    "LED property false at its connection and in %d re-reads %d ms apart); the "
                    "light bar leaves it alone\n",
                    i, SDL_GetGamepadName(s_pad[i]), ICO_PAD_LIGHT_CAPS_CHECKS,
                    ICO_PAD_LIGHT_CAPS_EVERY_MS);
            break;
        default:
            break;
        }
        lights |= lit ? 1u << i : 0u;
    }
    return lights;
}

/* once a pump: the game's colour (pad_light.h) to each pad with a light,
   only when it changed; nothing with [input] light_bar off */
static void send_light(void)
{
    const Uint64 now = SDL_GetTicks();
    IcoPadLightRgb c;
    const int has = ico_pad_light_now(&c);

    if (!has) {
        memset(&c, 0, sizeof(c));
    }
    const int on = s_bind.light_bar != 0;

    (void)ico_pad_light_send(&s_light, now, on, has, c, light_slots(now, on), light_send, NULL);
    {
        /* once a minute at most, while colours went out: how many, the
           longest call, the events begun */
        char line[512];
        unsigned int hits, idols, saves;

        ico_pad_light_host_began(&hits, &idols, &saves);
        if (ico_pad_light_summary(&s_light, now, hits, idols, saves, line, sizeof(line))) {
            fprintf(stderr, "%s\n", line);
        }
    }
}

/* SDL_GamepadType's values as pad_kind.h mirrors them (SDL 3.4.18) */
_Static_assert(ICO_SDLPAD_UNKNOWN == (int)SDL_GAMEPAD_TYPE_UNKNOWN, "pad_kind.h");
_Static_assert(ICO_SDLPAD_STANDARD == (int)SDL_GAMEPAD_TYPE_STANDARD, "pad_kind.h");
_Static_assert(ICO_SDLPAD_XBOX360 == (int)SDL_GAMEPAD_TYPE_XBOX360, "pad_kind.h");
_Static_assert(ICO_SDLPAD_XBOXONE == (int)SDL_GAMEPAD_TYPE_XBOXONE, "pad_kind.h");
_Static_assert(ICO_SDLPAD_PS3 == (int)SDL_GAMEPAD_TYPE_PS3, "pad_kind.h");
_Static_assert(ICO_SDLPAD_PS4 == (int)SDL_GAMEPAD_TYPE_PS4, "pad_kind.h");
_Static_assert(ICO_SDLPAD_PS5 == (int)SDL_GAMEPAD_TYPE_PS5, "pad_kind.h");
_Static_assert(ICO_SDLPAD_NINTENDO_SWITCH_PRO == (int)SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO,
               "pad_kind.h");
_Static_assert(ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_LEFT ==
                   (int)SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT,
               "pad_kind.h");
_Static_assert(ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_RIGHT ==
                   (int)SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT,
               "pad_kind.h");
_Static_assert(ICO_SDLPAD_NINTENDO_SWITCH_JOYCON_PAIR ==
                   (int)SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR,
               "pad_kind.h");
_Static_assert(ICO_SDLPAD_GAMECUBE == (int)SDL_GAMEPAD_TYPE_GAMECUBE, "pad_kind.h");
_Static_assert(ICO_SDLPAD_STEAM == (int)SDL_GAMEPAD_TYPE_STEAM, "pad_kind.h");
_Static_assert(ICO_SDLPAD_COUNT == (int)SDL_GAMEPAD_TYPE_COUNT, "pad_kind.h");

/* Each slot's new presses (the edges note_pad_presses finds on the merged
   pad, per pad): the kind of the pad that pressed, for the button pictures
   (ico_input_note_pad_kind); the slots in order, so of two pads pressed in
   the same vsync the later slot's kind stands. */
static void note_pad_kind_presses(void)
{
    int i, j;

    for (i = 0; i < MAX_PADS; i++) {
        const IcoInputRaw *raw = &s_pad_raw[i];
        int pressed = 0;

        if (s_pad[i] == NULL) {
            continue;
        }
        for (j = 1; j < ICO_GP_AXIS_END; j++) {
            const float v = source_value(raw, j);
            const int down = s_slot_gp_down[i][j] ? v > 0.25f : v >= 0.5f;
            /* an extra button bound to nothing is no press of this pad's
               (ico_bindings_press_seen) */
            pressed |= down && !s_slot_gp_down[i][j] && ico_bindings_press_seen(&s_bind, j);
            s_slot_gp_down[i][j] = (unsigned char)down;
        }
        if (pressed) {
            const int type = (int)SDL_GetGamepadType(s_pad[i]);

            const int shoulders =
                SDL_GamepadHasButton(s_pad[i], SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) &&
                SDL_GamepadHasButton(s_pad[i], SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);

            ico_input_note_pad_kind(ico_pad_kind_of_sdl(type, shoulders,
                                                        (int)SDL_GetGamepadVendor(s_pad[i]),
                                                        (int)SDL_GetGamepadProduct(s_pad[i])),
                                    ico_pad_sdl_type_name(type));
        }
    }
}

/* The gamepad's new presses for the remap screen's capture:
   a button, a trigger past half, a stick axis past half (as a direction
   source); release below a quarter re-arms it. With [input]
   trigger_stages on, a trigger is captured when its pull is released
   instead, per pad: its full pull's source if the pull reached the full
   stage, else the plain trigger (trigger_stages.h
   ico_trigger_capture_step); the full-pull sources are never pressed as
   such. */
static void note_pad_presses(void)
{
    const int stages = s_bind.trigger_stages != 0;
    int i, j;

    for (i = 0; i < MAX_PADS; i++) {
        for (j = 0; j < 2 && s_pad[i] != NULL; j++) {
            const int src = ico_trigger_capture_step(&s_stage_cap[i], &s_pad_raw[i], j);

            if (src != 0 && stages) {
                ico_input_note_pad_press(&s_bind, src);
            }
        }
    }
    for (j = 1; j < ICO_GP_AXIS_END; j++) {
        const float v = source_value(&s_raw, j);
        const int down = s_gp_down[j] ? v > 0.25f : v >= 0.5f;
        if (down && !s_gp_down[j] && !(stages && (j == ICO_GP_LTRIGGER || j == ICO_GP_RTRIGGER))) {
            /* an extra button bound to nothing: the capture's only */
            ico_input_note_pad_press(&s_bind, j);
        }
        s_gp_down[j] = (unsigned char)down;
    }
    note_pad_kind_presses();
}

/* the touch overlay's vsync: the Touch size row's change, the look pad's
   decay from the bindings (a reload may change it), the step and the merge
   (dropped with a gamepad in Auto: ico_touch_update), then the copy the
   presenter draws */
static void touch_step(IcoVirtualPad *v)
{
    const uint64_t now = SDL_GetTicksNS();
#if defined(__ANDROID__) || defined(ICO_IOS)
    const int phone = 1;
#else
    const int phone = 0;
#endif
    const int mode = ico_touch_effective_mode(s_bind.touch_mode, s_raw.gamepads, phone);
    static int s_offKept; /* the rail's line, once per run */
    int pct = s_bind.touch_opacity;

    if (mode != s_bind.touch_mode && !s_offKept) {
        s_offKept = 1;
        fprintf(stderr, "touch: Touch controls is Off but no gamepad is connected: the "
                        "on-screen buttons stay (Auto), nothing else could turn them on\n");
    }

    const int editing = s_touchEdit.active;

    /* a Look at Yorda or Camera reset change brings its button or takes it
       away (touch.h ico_touch_gate_absent) */
    touch_gate_push();
    if (s_touchLayout.size != s_bind.touch_size ||
        s_touchLayout.editGen != touch_edits_now()->gen ||
        s_touchLayout.absent != (ico_touch_gate_absent() & ICO_TOUCH_GATED)) {
        touch_rebuild();
    }
    s_touch.look_decay = s_bind.mouse_decay;
    /* editing: the mapper steps (a tap made earlier is not replayed) but
       merges nothing, so a drag never presses a button.  A tap stays
       on the pad until the game's next read has seen it (input.h
       ico_input_tap_hold): the mapper holds it for this vsync only, and the
       next read may be two away */
    {
        const int merged = ico_touch_update(
            &s_touch, &s_touchLayout, editing ? ICO_TOUCH_MODE_OFF : mode, s_raw.gamepads, v, now);

        ico_input_tap_hold(0, merged ? ico_touch_pressed_pad(&s_touch, &s_touchLayout) : 0u,
                           0xFFFFu, now);
    }
    pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
    s_touchSnap.layout = s_touchLayout;
    if (!editing) {
        /* the overlay's copy only: the mapper and the menu-tap failsafe read
           s_touchLayout, so a faded control still works */
        const float was = s_sceneFade.hide;
        const float after =
            ico_touch_scene_alpha(&s_touchSnap.layout, &s_sceneFade, mode, s_touchScene, now);

        if ((was == 0.0f) != (after == 0.0f) || (was == 1.0f) != (after == 1.0f)) {
            ico_log_limited("touch: Start-only fade", "touch: Start-only fade %s (%.2f)",
                            after > was ? "out" : "in", (double)after);
        }
    }
    if (editing) {
        /* every control at full strength, nothing pressed or lit */
        memset(&s_touchSnap.info, 0, sizeof(s_touchSnap.info));
        s_touchSnap.opacity = 1.0f;
        ico_touch_edit_view(&s_touchEdit, &s_touchLayout, &s_touchSnap.edit);
        return;
    }
    memset(&s_touchSnap.edit, 0, sizeof(s_touchSnap.edit));
    s_touchSnap.info = ico_touch_draw_info(&s_touch, &s_touchLayout);
    s_touchSnap.opacity =
        ico_touch_mode_opacity(&s_touch, mode, s_raw.gamepads, now) * (float)pct / 100.0f;
}

IcoTouchEditor *ico_input_sdl_touch_editor(void)
{
    return &s_touchEdit;
}

void ico_input_sdl_touch_edit_begin(void)
{
    /* the mapper lets go of every finger first: none stays pressed under
       the editor, nor the menus' tap click (its lift goes to the editor),
       nor the row's mark on that finger (review finding 4) */
    touch_tap_drop();
    ico_touch_eaten_drop(&s_eat);
    ico_touch_event(&s_touch, 0, 0.0f, 0.0f, ICO_TOUCH_CANCEL, SDL_GetTicksNS());
    ico_touch_edit_begin(&s_touchEdit, ico_input_live_touch_edits(), s_touchLayout.rule);
    touch_rebuild();
}

void ico_input_sdl_touch_edit_end(int keep)
{
    ico_touch_edit_end(&s_touchEdit, keep);
    /* a finger still down (the one that tapped Done) is not the mapper's,
       nor a menu tap's, nor the row's mark */
    touch_tap_drop();
    ico_touch_eaten_drop(&s_eat);
    ico_touch_event(&s_touch, 0, 0.0f, 0.0f, ICO_TOUCH_CANCEL, SDL_GetTicksNS());
    touch_rebuild();
}

int ico_input_sdl_touch_rule(void)
{
    return s_touchLayout.rule;
}

const IcoTouchLayout *ico_input_sdl_touch_layout(void)
{
    return &s_touchLayout;
}

void ico_input_escape(int down, const IcoCaptureState *s)
{
    if (!s_ready) {
        return;
    }
    ico_escape_latch(&s_escape, down, s);
    /* the layout editor: the Japanese and Korean discs' back is Cross, the
       editor's Opacity + (touch_edit.c handle_pad); Back leaves it as Done
       does, so it presses Triangle there (touch_edit_ui.c) */
    if (down && s_touchEdit.active && s_escape.target == ICO_T_CROSS) {
        s_escape.target = ICO_T_TRIANGLE;
    }
}

static void shortcuts_pressed(unsigned edge, const IcoInputRaw *raw);

void ico_input_sdl_update(void)
{
    IcoVirtualPad v, v2;
    IcoInputRaw player_raw;
    unsigned int start_src = 0;

    if (!s_ready) {
        return;
    }
    if (s_covered) {
        uncover();
    }
    ico_press_count_sample(&s_presses, ico_input_pad_reads(0), ico_input_pad_seen());
    sample_pads();
    {
        /* Trigger stages switched on, or read as on at start: the
           thresholds, once each time it goes on */
        static int s_stagesSaid;

        if (s_bind.trigger_stages && !s_stagesSaid) {
            char text[160];

            ico_trigger_stages_text(text, sizeof(text));
            fprintf(stderr, "input: %s\n", text);
        }
        s_stagesSaid = s_bind.trigger_stages != 0;
    }
    {
        /* keys kept down for a read they missed (key_hold.h): let go once
           the game's read after their press came */
        const unsigned long dropped = s_keyHold.dropped;
        const int released = ico_key_hold_sample(&s_keyHold, s_raw.key, ICO_KEY_COUNT,
                                                 ico_input_pad_reads(0), SDL_GetTicksNS());
        static unsigned long s_keyKeptSaid;

        if (released > 0 && (++s_keyKeptSaid <= 8 || s_keyKeptSaid % 100 == 0)) {
            fprintf(stderr,
                    "input: a key pressed and let go between two reads of the pad kept down for "
                    "the game's next read (%lu so far)\n",
                    s_keyHold.kept);
        }
        if (s_keyHold.dropped != dropped &&
            (s_keyHold.dropped <= 8 || s_keyHold.dropped % 100 == 0)) {
            fprintf(stderr,
                    "input: a short key press dropped: no read of the pad in time (%lu so far)\n",
                    s_keyHold.dropped);
        }
    }
    /* port 1: a second controller, or Yorda's keys with Keyboard for
       player 2 on (kb2.c) */
    ico_input_set_gamepad_present(1, ico_kb2_port1_present(&s_bind, s_pad[1] != NULL));
    note_pad_presses();
    s_raw.mouse_dx = s_acc_dx;
    s_raw.mouse_dy = s_acc_dy;
    s_acc_dx = s_acc_dy = 0.0f;
    {
        /* the time the mouse camera's hold and relax run on */
        const Uint64 now = SDL_GetTicksNS();

        s_raw.dt = s_last_update != 0 ? (float)((double)(now - s_last_update) / 1e9) : 0.0f;
        s_last_update = now;
    }
    {
        /* over a menu the pointer uses, the left button is the
           pointer's click (port/ui/ui_mouse.c), not Cross, so a click off
           every row never confirms the row the cursor is on; right (Circle)
           and middle (R1) stay, and the remap screen's capture still saw
           the press (ico_input_note_press, at the event) */
        const unsigned char left = s_raw.mouse[1];

        if (s_left_menu || (pointer_free() && ico_pointer_menu())) {
            s_raw.mouse[1] = 0;
        }
        /* the keyboard and mouse (Yorda's keys hers while the switch is
           on) with slot 0's pad alone, its trigger stages too (kb2.c) */
        ico_kb2_player1_raw(&s_bind, &s_raw, &s_pad_raw[0], &player_raw);
        /* the Japanese disc's menus and photo mode: the mouse's Cross and
           Circle trade places for the step (pointer.h), so the right
           button goes back there as on the European disc */
        const int swap = ico_pointer_swap_face();
        if (swap) {
            swap_mouse_face(&s_bind);
        }
        ico_bindings_step(&s_bind, &player_raw, &v);
        if (swap) {
            swap_mouse_face(&s_bind);
        }
        ico_hint_ask_note(s_bind.hint_down); /* Ask Yorda for a hint (ico_rows.h) */
        /* the shortcuts (shortcuts.h): player 1's sources only, as the step
           read them; the window acts on the presses (window_host.c) */
        shortcuts_pressed(ico_shortcuts_note(s_bind.shortcut_down, s_bind.shortcut_pad_positional),
                          &player_raw);
        start_src = ico_bindings_start_sources(&s_bind, &s_raw);
        s_raw.mouse[1] = left;
    }
    /* player 2: the second controller through Ico's gamepad table, and
       Yorda's keys from the shared keyboard with the switch on (kb2.c) */
    s_pad_raw[1].dt = s_raw.dt;
    ico_kb2_player2(&s_bind, &s_pad_raw[1], s_raw.key, &v2);
    /* Escape (Back on Android): Start or Triangle, outside the bindings */
    {
        const unsigned int esc = ico_escape_take(&s_escape);

        v.buttons |= esc;
        v.menu_buttons |= esc;
        start_src |= (esc & ICO_PAD_START) != 0 ? ICO_START_ESCAPE : 0;
    }
    if (s_touchDevice) {
        touch_step(&v);
        /* a touch look pad stick that won the merge is not the mouse's */
        ico_bindings_mouse_merged(&s_bind, &v);
        start_src |= (v.menu_buttons & ICO_PAD_START) != 0 && start_src == 0 ? ICO_START_TOUCH : 0;
    }
    trigger_feel_update(); /* before send_rumble: its re-send follows a packet */
    ico_input_set_start_sources(start_src);
    ico_input_set_vpad(&v);
    ico_input_set_vpad_for_port(1, &v2);
    send_rumble();
    send_light();
}

void ico_input_sdl_shutdown(void)
{
    int i;

    if (!s_ready) {
        return;
    }
    /* the light bar let go: ICO_PAD_LIGHT_RELEASE (leave as is: nothing
       sent, the pad keeps its last colour until it is turned off) */
    if (s_bind.light_bar) {
        unsigned int lights = 0;
        IcoPadCaps caps;

        for (i = 0; i < MAX_PADS; i++) {
            lights |=
                s_pad[i] != NULL && ico_pad_caps_get(i, &caps) && caps.rgbLight ? 1u << i : 0u;
        }
        (void)ico_pad_light_release(&s_light, lights, light_send, NULL);
    }
    for (i = 0; i < MAX_PADS; i++) {
        if (s_pad[i] != NULL) {
            trigger_feel_release(i);
            SDL_RumbleGamepad(s_pad[i], 0, 0, 0);
            SDL_CloseGamepad(s_pad[i]);
            s_pad[i] = NULL;
            ico_pad_caps_clear(i);
            ico_pad_light_sender_close(&s_light, i);
        }
    }
    phone_vibrate_stop();
    s_touchEdit.active = 0;
    s_touchSnap.opacity = 0.0f;
    s_touchDevice = 0;
    s_ready = 0;
}

/* A shortcut's press, with the source that made it: `input: shortcut save
   state pressed (keyboard F5) (1 this run)`, the first 8 then every 100th */
static void shortcuts_pressed(unsigned edge, const IcoInputRaw *raw)
{
    for (int n = 0; n < ICO_T_SHORTCUTS; n++) {
        const unsigned long count = ico_shortcuts_presses(n);
        int kind = 0, code;

        if (!(edge & (1u << n)) || !ico_shortcuts_line_due(count)) {
            continue;
        }
        code = ico_bindings_held_source(&s_bind, raw, ICO_T_SHORTCUT_FIRST + n, &kind);
        fprintf(stderr, "input: shortcut %s pressed (%s %s) (%lu this run)\n",
                ico_shortcut_log_name(n),
                kind == ICO_SRC_KEY     ? "keyboard"
                : kind == ICO_SRC_MOUSE ? "mouse"
                                        : "pad",
                kind == ICO_SRC_KEY     ? ico_key_name(code)
                : kind == ICO_SRC_MOUSE ? ico_mouse_name(code)
                                        : ico_gp_name(code),
                count);
    }
}
