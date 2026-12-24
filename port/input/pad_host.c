/*
 * port/input/pad_host.c
 *
 * libpad for the host build: independent DualShock 2s in ports 0 and 1,
 * slot 0. Port 0 also accepts keyboard and mouse input.
 *
 * Feeds, in priority order: the pad script (port/input/pad_script.h, the
 * headless and test source), then the live virtual pad the binding layer
 * fills each vsync (gamepad, keyboard and mouse, already merged there). With
 * neither, no controller is in either port: fumi/ios/pad.c's
 * controler_stable_check sees scePadGetState return 0, keeps the port's
 * error flag set and never calls scePadRead, and the game runs as a console
 * with no pad plugged in (the headless default).
 *
 * The pad powers up in digital mode, as the real one did, and walks
 * pad.c's state machine (controler_stable_check) once per
 * Main tick while the port is in error. The answers are fixed, so the
 * headless traces are the same from run to run:
 *
 *   tick 0  phase 0/1: state 6 (stable); InfoMode(CURID) 4 (digital),
 *           InfoMode(CUREXID) 0, so mode 4 = orig: phase 40, flag 0x40000
 *   tick 1  phase 40: InfoMode(IDTABLE, -1) 2 modes; 41: SetMainMode(1, 3)
 *           (analog, locked) accepted: phase 42
 *   tick 2  phase 42: GetReqState 0 (complete): phase 1
 *   tick 3  phase 1: InfoMode(CURID) 7 (analog): phase 70
 *   tick 4  phase 70: InfoPressMode 0: phase 75
 *   tick 5  phase 75: InfoAct(-1) 2 motors; SetActAlign accepted: phase 76
 *   tick 6  phase 76: state 6, not 5 (executing): phase 99
 *   tick 7  iosPadDevReadFunc clears the error at phase 99
 *           and reads: id 0x73 (analog, (word >> 12) & 0xF == 7, so the
 *           sticks are kept, iosPadDevReadFunc)
 *
 * The first buttons reach the game on Main tick 7; there pad.c compares
 * against the other, never-filled buffer (all zero, which reads as every
 * button held), so tick 7 triggers nothing and releases every button not
 * held, as the PS2 did on the first read after a pad came up. Script
 * presses should start at tick 8 or later.
 *
 * InfoPressMode answers 0: the game never reads the pressure bytes
 * (fumi/include/pad.h's IosPadBuf stops at the sticks), so the pad is not
 * walked into pressure mode. scePadEnterPressMode still works for a caller
 * that asks (the buffer then has id 0x79 and the 12 pressure bytes).
 */
#include <libpad.h>
#include <stdio.h>
#include <string.h>
#include "input.h"
#include "ico_rows.h" /* ico_free_movement */
#include "input_record.h"
#include "options.h"

#define PAD_STATE_DISCONNECTED 0 /* scePadStateDiscon */
#define PAD_STATE_STABLE 6       /* scePadStateStable (pad.c's "STABLE") */
#define PAD_REQ_COMPLETE 0       /* scePadReqStateComplete */
/* scePadInfoMode's term argument */
#define PAD_INFO_CURID 1
#define PAD_INFO_CUREXID 2
#define PAD_INFO_CUREXOFFS 3
#define PAD_INFO_IDTABLE 4
/* terminal ids: the upper nibble of scePadRead's byte 1 */
#define PAD_ID_DIGITAL 4 /* 0x41 */
#define PAD_ID_ANALOG 7  /* 0x73, DualShock */
#define PAD_READ_SIZE 32 /* bytes scePadRead fills */

static int s_live;
static IcoVirtualPad s_vpad[ICO_INPUT_PLAYERS];
static unsigned int s_gamepad_mask;
/* the pad's mode: digital until scePadSetMainMode(1) */
static int s_analog[ICO_INPUT_PLAYERS];
static int s_press[ICO_INPUT_PLAYERS];
static unsigned char s_align[ICO_INPUT_PLAYERS][6] = {{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF},
                                                      {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}};
static unsigned short s_rumble_high[ICO_INPUT_PLAYERS], s_rumble_low[ICO_INPUT_PLAYERS];
/* ico_input_tap_hold: the masked buttons at the last call, the presses kept
   for the next read, and how many the hold alone carried to one */
static unsigned int s_tap_prev[ICO_INPUT_PLAYERS], s_tap_held[ICO_INPUT_PLAYERS];
static unsigned int s_tap_age[ICO_INPUT_PLAYERS];      /* calls since the held press, no read */
static unsigned long long s_tap_at[ICO_INPUT_PLAYERS]; /* and its time */
static void (*s_stateLoadedHook)(void);
static unsigned long s_tap_kept, s_tap_dropped;
/* the game's reads of each connected port (ico_input_pad_reads) */
static unsigned long s_reads[ICO_INPUT_PLAYERS];
/* the last of player 1's reads that had each button down (ico_input_pad_seen) */
static unsigned long s_seen[16];

/* the axes Invert camera X / Y turn (camera_turn) */
#define TURN_X 1u
#define TURN_Y 2u

/* ico_input_stick_as_pushed: port 0's last frame's right stick bytes, the
   axes Invert camera X / Y turned in it (0 for a script's frame) and the
   same bytes without the turn; the reads undone */
static struct {
    unsigned int turned;
    unsigned char rx, ry, pushedRx, pushedRy;
} s_asPushed;

static unsigned long s_asPushedUndone;
static unsigned long s_freeMoveUnturned; /* frames whose y Free movement took back */

/* the debug camera tools' second controller (below, at
   ico_input_debug_pad2_claim): port 0's last read was routed; port 0's
   buttons held at the hand-back */
static int s_pad2On;
static unsigned int s_pad2Held;

/* ico_input_camera_given: port 0's camera stick of the frame being made
   (frame_for_port) and of the last one the game's read took (scePadRead) */
static IcoCameraGiven s_camNext, s_camGiven;

void ico_input_set_live(int on)
{
    s_live = on != 0;
    if (!s_live) {
        memset(s_tap_prev, 0, sizeof(s_tap_prev));
        memset(s_tap_held, 0, sizeof(s_tap_held));
        memset(s_tap_age, 0, sizeof(s_tap_age));
        memset(s_vpad, 0, sizeof(s_vpad));
        s_gamepad_mask = 0;
        s_pad2On = 0;
        s_pad2Held = 0;
        memset(s_rumble_high, 0, sizeof(s_rumble_high));
        memset(s_rumble_low, 0, sizeof(s_rumble_low));
    }
}

void ico_input_set_vpad(const IcoVirtualPad *v)
{
    ico_input_set_vpad_for_port(0, v);
}

void ico_input_set_vpad_for_port(int port, const IcoVirtualPad *v)
{
    if ((unsigned int)port < ICO_INPUT_PLAYERS && v != NULL) {
        s_vpad[port] = *v;
    }
}

void ico_input_set_state_loaded_hook(void (*hook)(void))
{
    s_stateLoadedHook = hook;
}

void ico_input_state_loaded(void)
{
    memset(s_tap_held, 0, sizeof(s_tap_held));
    memset(s_tap_age, 0, sizeof(s_tap_age));
    if (s_stateLoadedHook != NULL) {
        s_stateLoadedHook();
    }
}

/* the d-pad's directions opposite to the ones in b */
static unsigned int opposite(unsigned int b)
{
    return ((b & ICO_PAD_UP) != 0 ? ICO_PAD_DOWN : 0u) |
           ((b & ICO_PAD_DOWN) != 0 ? ICO_PAD_UP : 0u) |
           ((b & ICO_PAD_LEFT) != 0 ? ICO_PAD_RIGHT : 0u) |
           ((b & ICO_PAD_RIGHT) != 0 ? ICO_PAD_LEFT : 0u);
}

void ico_input_tap_hold(int port, unsigned int buttons, unsigned int mask, unsigned long long now)
{
    unsigned int pressed;

    if ((unsigned int)port >= ICO_INPUT_PLAYERS) {
        return;
    }
    if ((port == 0 && ico_pad_script_active()) || (port == 1 && ico_pad_script_port1())) {
        /* the script's frame is read, not the live pad's: nothing to keep
           for a read after the script ends */
        s_tap_held[port] = s_tap_prev[port] = 0;
        s_tap_age[port] = 0;
        return;
    }
    if (s_tap_held[port] != 0 && ico_input_hold_over(++s_tap_age[port], now - s_tap_at[port])) {
        s_tap_dropped++;
        if (s_tap_dropped <= 8 || s_tap_dropped % 100 == 0) {
            fprintf(stderr,
                    "input: short press %#x dropped: no read of port %d in time (%lu so far)\n",
                    s_tap_held[port], port, s_tap_dropped);
        }
        s_tap_held[port] = 0;
    }
    if (s_tap_held[port] == 0) {
        s_tap_age[port] = 0;
        s_tap_at[port] = now;
    }
    pressed = buttons & mask & ~s_tap_prev[port];
    s_tap_held[port] = (s_tap_held[port] & ~opposite(pressed)) | pressed;
    s_tap_prev[port] = buttons & mask;
}

unsigned int ico_input_tap_held(int port)
{
    return (unsigned int)port < ICO_INPUT_PLAYERS ? s_tap_held[port] : 0u;
}

unsigned long ico_input_tap_kept(void)
{
    return s_tap_kept;
}

unsigned long ico_input_pad_reads(int port)
{
    return (unsigned int)port < ICO_INPUT_PLAYERS ? s_reads[port] : 0ul;
}

const unsigned long *ico_input_pad_seen(void)
{
    return s_seen;
}

/* the game has read port's frame: the kept presses are handed out; the
   ones the live pad no longer held reached the read through the hold */
static void tap_read(int port)
{
    const unsigned int alone = s_tap_held[port] & ~s_vpad[port].buttons;

    s_tap_held[port] = 0;
    s_tap_age[port] = 0;
    if (alone != 0) {
        s_tap_kept++;
        if (s_tap_kept <= 8 || s_tap_kept % 100 == 0) {
            fprintf(stderr, "input: short press %#x kept for the game's next read (%lu so far)\n",
                    alone, s_tap_kept);
        }
    }
}

void ico_input_set_gamepad_present(int port, int present)
{
    if ((unsigned int)port < ICO_INPUT_PLAYERS) {
        if (present) {
            s_gamepad_mask |= 1u << port;
        } else {
            s_gamepad_mask &= ~(1u << port);
        }
    }
}

/* --- the debug camera tools' second controller ---------------------------
 * Free Camera and the Camera Editor read only the second controller (the
 * development kit's pad 2: camera-root.c CameraEditManual, camera-editor.c's
 * menus). With nothing in port 1 (no second controller, the keyboard for
 * player 2 off, no replay capsule's second port) and a live run or a pad
 * script (the Android remote's press, stick and idle verbs), a tool's claim
 * (ico_input_debug_pad2_claim, each Main tick it runs) routes the first
 * player's pad there: port 1 reads as connected with player 1's frame (the
 * script's frame while one is loaded; the game's own pad code walks it up,
 * as for a controller plugged in), and port 0 hands the game only Select
 * (Ico stands, the Debug menu's Select still closes the tool). A script
 * loaded or ending while a tool is open does not end the routing, so the
 * game does not walk port 1 up again between a remote's taps. The claim holds for the Main tick after it; when it
 * lapses, port 0 is player 1's again, with the buttons still held then kept
 * up until let go (a Triangle that left the Camera Editor makes no press for
 * Ico or the menu). Logged at each start and end. */
static int s_pad2Claimed;       /* a claim was made */
static unsigned int s_pad2Tick; /* the Main tick of the last claim */
static unsigned long s_pad2Starts;

void ico_input_debug_pad2_claim(void)
{
    s_pad2Claimed = 1;
    s_pad2Tick = ico_pad_script_tick();
}

int ico_input_debug_pad2_routed(void)
{
    return s_pad2Claimed && (s_live || ico_pad_script_active()) && !ico_pad_script_port1() &&
           (s_gamepad_mask & 2u) == 0 && ico_pad_script_tick() - s_pad2Tick <= 1u;
}

/* port 0's frame and menu word while a tool has the pad, and at the
   hand-back */
static void pad2_port0(IcoPadFrame *f, unsigned int *menu)
{
    if (ico_input_debug_pad2_routed()) {
        if (!s_pad2On) {
            s_pad2On = 1;
            s_pad2Starts++;
            if (s_pad2Starts <= 8 || s_pad2Starts % 100 == 0) {
                fprintf(stderr,
                        "input: Free Camera or the Camera Editor reads the first controller as "
                        "the second (none connected); Ico gets only Select until it closes "
                        "(%lu so far)\n",
                        s_pad2Starts);
            }
        }
        f->buttons &= ICO_PAD_SELECT;
        *menu &= ICO_PAD_SELECT;
        f->lx = f->ly = f->rx = f->ry = ICO_PAD_STICK_CENTRE;
        s_pad2Held = 0;
        return;
    }
    if (s_pad2On) {
        s_pad2On = 0;
        s_pad2Held = (f->buttons | *menu) & ~(unsigned int)ICO_PAD_SELECT;
        if (s_pad2Starts <= 8 || s_pad2Starts % 100 == 0) {
            fprintf(stderr,
                    "input: the first controller is the first player's again (the debug camera "
                    "tool closed); buttons held then (%#x) stay up until let go\n",
                    s_pad2Held);
        }
    }
    s_pad2Held &= f->buttons | *menu;
    f->buttons &= ~s_pad2Held;
    *menu &= ~s_pad2Held;
}

static unsigned int s_start_sources;

void ico_input_set_start_sources(unsigned int mask)
{
    s_start_sources = mask;
}

const char *ico_input_start_source(void)
{
    static const char *const names[] = {"gamepad", "keyboard", "mouse", "escape", "touch"};
    static char buf[48];
    size_t n = 0;
    unsigned int i;

    if (ico_pad_script_active()) {
        return "pad script";
    }
    buf[0] = '\0';
    for (i = 0; i < 5; i++) {
        if (s_start_sources & (1u << i)) {
            n += (size_t)snprintf(buf + n, sizeof(buf) - n, "%s%s", n != 0 ? "+" : "", names[i]);
        }
    }
    return n != 0 ? buf : "none";
}

/* stick fix and mirror live in port/game/options.c */
void ico_input_set_stick_fix(int on)
{
    ico_opt_set_stick_fix(on);
}

int ico_input_stick_fix_enabled(void)
{
    return ico_opt_stick_fix();
}

void ico_input_set_mirror(int on)
{
    ico_opt_set_mirror(on);
}

int ico_input_mirror(void)
{
    return ico_opt_mirror();
}

void ico_input_frame(IcoPadFrame *out)
{
    ico_input_frame_for_port(0, out);
}

/* port 0's frame f from the live pad v turned on the axes in turned: its
   right stick bytes, and the same from v without the turn (the stick fix and
   Mirror mode as f) */
static void note_as_pushed(const IcoVirtualPad *v, unsigned int turned, const IcoPadFrame *f)
{
    s_asPushed.turned = turned;
    s_asPushed.rx = s_asPushed.pushedRx = f->rx;
    s_asPushed.ry = s_asPushed.pushedRy = f->ry;
    if (turned != 0) {
        IcoPadFrame pf;

        ico_input_vpad_to_frame(v, ico_opt_stick_fix(), ico_opt_mirror(), &pf);
        s_asPushed.pushedRx = pf.rx;
        s_asPushed.pushedRy = pf.ry;
    }
}

int ico_input_stick_as_pushed(unsigned char ana[2])
{
    if (s_asPushed.turned == 0 || ana[0] != s_asPushed.rx || ana[1] != s_asPushed.ry) {
        return 0;
    }
    ana[0] = s_asPushed.pushedRx;
    ana[1] = s_asPushed.pushedRy;
    if (s_asPushedUndone++ == 0) {
        fprintf(stderr, "input: Invert camera X / Y: photo mode takes the right stick as "
                        "pushed\n");
    }
    return 1;
}

unsigned long ico_input_stick_as_pushed_count(void)
{
    return s_asPushedUndone;
}

/* Invert camera X / Y (input.h IcoBindings camera_invert_x): the one place
   they apply, port 0's merged right stick, whichever source it came from
   (the controller, touch's look pad, the mouse camera, the camera keys),
   before vpad_to_frame's Mirror negation. Developer > Free movement moves
   Ico up and down by the right stick's y (act.c ACTDebugMove: the stick's
   dz), so while it is on y is left as pushed. Returns the axes turned. */
static unsigned int camera_turn(IcoVirtualPad *v)
{
    const IcoBindings *b = ico_input_live_bindings();
    const int now = (b->camera_invert_x ? 1 : 0) | (b->camera_invert_y ? 2 : 0);
    static int s_logged = -1;
    unsigned int turned = 0;

    if (now != s_logged) {
        s_logged = now;
        fprintf(stderr,
                "input: Invert camera left/right %s, up/down %s (port 0's camera stick, every "
                "source)\n",
                b->camera_invert_x ? "on" : "off", b->camera_invert_y ? "on" : "off");
    }

    if (b->camera_invert_x) {
        v->rx = v->rx != 0.0f ? -v->rx : 0.0f;
        turned |= TURN_X;
    }
    if (b->camera_invert_y) {
        if (ico_free_movement()) {
            if (s_freeMoveUnturned++ == 0) {
                fprintf(stderr, "input: Invert camera up/down set aside while Developer > Free "
                                "movement is on (the right stick's up and down move Ico)\n");
            }
        } else {
            v->ry = v->ry != 0.0f ? -v->ry : 0.0f;
            turned |= TURN_Y;
        }
    }
    return turned;
}

unsigned long ico_input_free_move_unturned(void)
{
    return s_freeMoveUnturned;
}

void ico_input_camera_given(IcoCameraGiven *out)
{
    *out = s_camGiven;
}

/* port 0's camera stick of frame f: from (1 live, 2 a script), the axes
   turned, and the stick before the turn and Mirror (v NULL: as in f) */
static void camera_next(int from, const IcoVirtualPad *v, unsigned int turned, const IcoPadFrame *f)
{
    s_camNext.from = from;
    s_camNext.rx = s_camNext.pushedRx = f->rx;
    s_camNext.ry = s_camNext.pushedRy = f->ry;
    s_camNext.turned = turned;
    s_camNext.mirror = v != NULL && ico_opt_mirror();
    if (v != NULL && (turned != 0 || s_camNext.mirror)) {
        IcoPadFrame pf;

        ico_input_vpad_to_frame(v, ico_opt_stick_fix(), 0, &pf);
        s_camNext.pushedRx = pf.rx;
        s_camNext.pushedRy = pf.ry;
    }
}

void ico_input_frame_for_port(int port, IcoPadFrame *out)
{
    if (port == 0) {
        s_asPushed.turned = 0; /* a script's or a centred frame: nothing turned */
    }
    if (port == 0 && ico_pad_script_active()) {
        ico_pad_script_frame(out);
        camera_next(2, NULL, 0u, out);
    } else if (port == 1 && ico_pad_script_port1()) {
        /* a replay capsule's second port (pad_script.h) */
        (void)ico_pad_script_port1_at(ico_pad_script_tick(), out);
    } else if (port == 1 && ico_input_debug_pad2_routed() && ico_pad_script_active()) {
        /* a debug camera tool's, under a pad script: the script's frame */
        ico_pad_script_frame(out);
    } else if (port == 1 && ico_input_debug_pad2_routed()) {
        /* a debug camera tool's: the first player's pad (above) */
        IcoVirtualPad v = s_vpad[0];

        ico_input_vpad_to_frame(&v, ico_opt_stick_fix(), ico_opt_mirror(), out);
        out->buttons |= s_tap_held[0];
    } else if (s_live && (unsigned int)port < ICO_INPUT_PLAYERS) {
        IcoVirtualPad v = s_vpad[port];
        const unsigned int turned = port == 0 ? camera_turn(&v) : 0u;

        ico_input_vpad_to_frame(&v, ico_opt_stick_fix(), ico_opt_mirror(), out);
        out->buttons |= s_tap_held[port];
        if (port == 0) {
            note_as_pushed(&s_vpad[0], turned, out);
            camera_next(1, &s_vpad[0], turned, out);
        }
    } else {
        memset(out, 0, sizeof(*out));
        out->lx = out->ly = out->rx = out->ry = ICO_PAD_STICK_CENTRE;
        if (port == 0) {
            camera_next(0, NULL, 0u, out);
        }
    }
}

void ico_pad_rumble_map(const unsigned char align[6], const unsigned char act[6],
                        unsigned short *high_freq, unsigned short *low_freq)
{
    int i;

    *high_freq = 0;
    *low_freq = 0;
    for (i = 0; i < 6; i++) {
        if (align[i] == 0) {
            *high_freq = act[i] != 0 ? 0xFFFFu : 0;
        } else if (align[i] == 1) {
            *low_freq = (unsigned short)(act[i] * 257u);
        }
    }
}

void ico_input_rumble_get(unsigned short *high_freq, unsigned short *low_freq)
{
    ico_input_rumble_get_for_port(0, high_freq, low_freq);
}

void ico_input_rumble_get_for_port(int port, unsigned short *high_freq, unsigned short *low_freq)
{
    if ((unsigned int)port < ICO_INPUT_PLAYERS) {
        *high_freq = s_rumble_high[port];
        *low_freq = s_rumble_low[port];
    } else {
        *high_freq = *low_freq = 0;
    }
}

static int connected(int port, int slot)
{
    if (slot != 0 || (unsigned int)port >= ICO_INPUT_PLAYERS) {
        return 0;
    }
    if (port == 1 && ico_pad_script_port1()) {
        IcoPadFrame f;

        return ico_pad_script_port1_at(ico_pad_script_tick(), &f);
    }
    if (port == 1 && ico_input_debug_pad2_routed()) {
        return 1;
    }
    return (port == 0 && ico_pad_script_active()) ||
           (s_live && (port == 0 || (s_gamepad_mask & (1u << port)) != 0));
}

int scePadInit(int a0)
{
    (void)a0;
    memset(s_analog, 0, sizeof(s_analog));
    memset(s_press, 0, sizeof(s_press));
    memset(s_align, 0xFF, sizeof(s_align));
    memset(s_rumble_high, 0, sizeof(s_rumble_high));
    memset(s_rumble_low, 0, sizeof(s_rumble_low));
    return 1;
}

int scePadInit2(int a0)
{
    (void)a0;
    return 1;
}

int scePadGetModVersion(void)
{
    return 0;
}

int scePadPortOpen(int port, int slot, void *addr)
{
    (void)port;
    (void)slot;
    (void)addr;
    return 1;
}

/* A port seen disconnected: its pad starts over in digital mode, as a
   DualShock does when it is unplugged.  The game's walk for a pad that
   connects (pad.c controler_stable_check) clears its "seen digital" flag and
   switches only a digital pad to analog; a pad that reported analog at its
   first look stayed in that walk for good and was never read (the debug
   camera tools' second controller after its first claim had lapsed: the
   Camera Editor's cursor never moved after Free Camera).  Logged once a
   disconnection of a pad that was analog. */
static void port_unplugged(int port)
{
    if ((unsigned int)port >= ICO_INPUT_PLAYERS) {
        return;
    }
    if (s_analog[port] || s_press[port]) {
        fprintf(stderr,
                "input: port %d disconnected: its pad starts over in digital mode, as a "
                "controller unplugged\n",
                port + 1);
    }
    s_analog[port] = 0;
    s_press[port] = 0;
    memset(s_align[port], 0xFF, sizeof(s_align[port]));
    s_rumble_high[port] = s_rumble_low[port] = 0;
}

int scePadGetState(int port, int slot)
{
    if (!connected(port, slot)) {
        if (slot == 0) {
            port_unplugged(port);
        }
        return PAD_STATE_DISCONNECTED;
    }
    return PAD_STATE_STABLE;
}

int scePadGetReqState(int port, int slot)
{
    (void)port;
    (void)slot;
    return PAD_REQ_COMPLETE;
}

/* Disconnected: returns 0 and leaves a released, centred frame in the
   buffer for callers that read it anyway (motionViewer.c ignores the
   result): status 0xFF (no data), digital id 0x41, every button up (active
   low), sticks centred.  Connected, SCE libpad's layout:
     0     status, 0 = ok
     1     terminal id: 0x41 digital, 0x73 analog, 0x79 analog + pressure
     2,3   buttons, active low: byte 2 the high byte, byte 3 the low byte of
           the logical word (fumi/include/pad.h IosPadBuf)
     4-7   right x, right y, left x, left y (analog ids only; digital mode
           leaves them centred)
     8-19  pressure, 0x79 only: right left up down triangle circle cross
           square L1 R1 L2 R2, 0 or 255 (the sources are digital)
     20,21 the menus' view of the buttons, active low like 2,3 (high byte
           first): the gamepad's face buttons and d-pad by position whatever
           Remap controls says. Equal to 2,3 for a script. 0xFF 0xFF when
           disconnected. Read with ico_pad_menu_word; the port's own bytes,
           the SCE layout has nothing here.
   The rest of the 32 bytes is zero. */
int scePadRead(int port, int slot, void *data)
{
    unsigned char *d = data;
    IcoPadFrame f;

    if (port == 0) {
        /* the second port's presence at this tick, for the replay
           capsule's inputs (input_record.h) */
        ico_input_record_sample_port1(ico_pad_script_tick(), connected(1, 0), NULL);
    }
    if (!connected(port, slot)) {
        if (slot == 0) {
            port_unplugged(port);
        }
        if (port == 0) {
            s_asPushed.turned = 0; /* no frame handed out: nothing turned */
            s_camGiven.from = 0;
        }
        if (d != NULL) {
            memset(d, 0, PAD_READ_SIZE);
            d[0] = 0xFF;
            d[1] = 0x41;
            d[2] = 0xFF;
            d[3] = 0xFF;
            d[4] = d[5] = d[6] = d[7] = 0x80;
            d[20] = d[21] = 0xFF;
        }
        return 0;
    }
    ico_input_frame_for_port(port, &f);
    /* the menus' word (bytes 20, 21): a script's frame, else the live pad's;
       a debug camera tool's second port reads the first player's */
    const int pad2 = port == 1 && ico_input_debug_pad2_routed();
    const int script = ico_pad_script_active();
    unsigned int menu = (port == 0 || pad2) && script ? f.buttons
                        : pad2                        ? s_vpad[0].menu_buttons
                                                      : s_vpad[port].menu_buttons;
    if (s_live && (unsigned int)port < ICO_INPUT_PLAYERS && !(script && (port == 0 || pad2)) &&
        !(port == 1 && ico_pad_script_port1())) {
        menu |= pad2 ? s_tap_held[0] : s_tap_held[port]; /* a short press kept, as in f */
    }
    if (port == 0) {
        pad2_port0(&f, &menu);
    }
    if ((unsigned int)port < ICO_INPUT_PLAYERS) {
        s_reads[port]++;
    }
    if (port == 0) {
        for (unsigned int b = 0; b < 16u && f.buttons != 0; b++) {
            s_seen[b] = (f.buttons >> b & 1u) != 0 ? s_reads[0] : s_seen[b];
        }
        s_camGiven = s_camNext;
        s_camGiven.reads = s_reads[0];
    }
    if (s_live && !(port == 0 && ico_pad_script_active()) &&
        !(port == 1 && ico_pad_script_port1())) {
        /* while routed, the first player's kept presses go to port 1's read */
        if (pad2) {
            tap_read(0);
        } else if (!(port == 0 && s_pad2On)) {
            tap_read(port);
        }
    }
    /* what this tick read, for the pad recording (input_record.h); the
       second port for the replay capsule's inputs alone */
    if (port == 0) {
        ico_input_record_sample(ico_pad_script_tick(), &f);
    } else if (port == 1) {
        ico_input_record_sample_port1(ico_pad_script_tick(), 1, &f);
    }
    if (d != NULL) {
        unsigned int raw = ~f.buttons & 0xFFFFu;

        memset(d, 0, PAD_READ_SIZE);
        d[0] = 0x00;
        d[1] = s_analog[port] ? (s_press[port] ? 0x79 : 0x73) : 0x41;
        d[2] = (unsigned char)(raw >> 8);
        d[3] = (unsigned char)raw;
        {
            const unsigned int mraw = ~menu & 0xFFFFu;

            d[20] = (unsigned char)(mraw >> 8);
            d[21] = (unsigned char)mraw;
        }
        d[4] = d[5] = d[6] = d[7] = ICO_PAD_STICK_CENTRE;
        if (s_analog[port]) {
            static const unsigned int order[12] = {ICO_PAD_RIGHT, ICO_PAD_LEFT,     ICO_PAD_UP,
                                                   ICO_PAD_DOWN,  ICO_PAD_TRIANGLE, ICO_PAD_CIRCLE,
                                                   ICO_PAD_CROSS, ICO_PAD_SQUARE,   ICO_PAD_L1,
                                                   ICO_PAD_R1,    ICO_PAD_L2,       ICO_PAD_R2};
            int i;

            d[4] = f.rx;
            d[5] = f.ry;
            d[6] = f.lx;
            d[7] = f.ly;
            if (s_press[port]) {
                for (i = 0; i < 12; i++) {
                    d[8 + i] = (f.buttons & order[i]) != 0 ? 0xFF : 0;
                }
            }
        }
    }
    return PAD_READ_SIZE;
}

unsigned int ico_pad_menu_word(const void *libpad_buf)
{
    const unsigned char *d = libpad_buf;

    return ((((unsigned int)d[20] << 8) | d[21]) ^ 0xFFFFu) & 0xFFFFu;
}

static unsigned int s_menu_x_reflected; /* ico_pad_menu_stick_x's reflections */

unsigned char ico_pad_menu_stick_x(unsigned char x)
{
    if (!ico_opt_mirror()) {
        return x;
    }
    if (s_menu_x_reflected++ == 0) {
        fprintf(stderr, "input: Mirror mode: the menus take the stick's left and right as "
                        "pushed (they are drawn unflipped)\n");
    }
    /* the frame's bytes are symmetric about 127.5 (vpad.c
       ico_input_quantise), so 255 - x is the stick as pushed (within one
       step at an exact half), and lt_analog2Pad's thresholds, below 20 and
       from 236, are each other's reflection */
    return (unsigned char)(255u - x);
}

unsigned int ico_pad_menu_stick_x_reflected(void)
{
    return s_menu_x_reflected;
}

int scePadInfoMode(int port, int slot, int term, int index)
{
    if (!connected(port, slot)) {
        return 0;
    }
    switch (term) {
    case PAD_INFO_CURID:
        return s_analog[port] ? PAD_ID_ANALOG : PAD_ID_DIGITAL;
    case PAD_INFO_CUREXID:
    case PAD_INFO_CUREXOFFS:
        return 0; /* no extended mode */
    case PAD_INFO_IDTABLE:
        if (index == -1) {
            return 2;
        }
        return index == 0 ? PAD_ID_DIGITAL : index == 1 ? PAD_ID_ANALOG : 0;
    default:
        return 0;
    }
}

/* act -1 asks for the number of actuators: two motors.  The per-motor
   queries are not made by the game. */
int scePadInfoAct(int port, int slot, int act, int term)
{
    (void)term;
    if (!connected(port, slot)) {
        return 0;
    }
    return act == -1 ? 2 : 0;
}

int scePadInfoPressMode(int port, int slot)
{
    (void)port;
    (void)slot;
    return 0;
}

int scePadEnterPressMode(int port, int slot)
{
    if (!connected(port, slot)) {
        return 0;
    }
    s_press[port] = 1;
    return 1;
}

int scePadGetButtonMask(int port, int slot)
{
    (void)port;
    (void)slot;
    return 0;
}

/* mode 1 is analog, 0 digital; the request completes at once
   (scePadGetReqState always reports complete). */
int scePadSetMainMode(int port, int slot, int mode, int option)
{
    (void)option;
    if (!connected(port, slot)) {
        return 0;
    }
    s_analog[port] = mode == 1;
    return 1;
}

int scePadSetActAlign(int port, int slot, char *act)
{
    if (!connected(port, slot)) {
        return 0;
    }
    if (act != NULL) {
        memcpy(s_align[port], act, sizeof(s_align[port]));
    }
    return 1;
}

int scePadSetActDirect(int port, int slot, unsigned char *act)
{
    if (!connected(port, slot)) {
        return 0;
    }
    if (act != NULL && !ico_pad_script_active()) {
        ico_pad_rumble_map(s_align[port], act, &s_rumble_high[port], &s_rumble_low[port]);
    }
    return 1;
}
