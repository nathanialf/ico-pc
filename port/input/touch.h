/*
 * port/input/touch.h
 *
 * The touch overlay's input mapper (Android, and any touch screen): fingers
 * on the output become a virtual pad, the same IcoVirtualPad the bindings
 * produce, merged with it by ico_vpad_merge. Plain C, no SDL: the device
 * layer feeds it events, the overlay drawing (port/ui) reads its zones and
 * its state.
 *
 * The layout. Everything is a fixed multiple of one unit q, output pixels
 * per layout millimetre, measured from an edge of the layout's region (the
 * safe area, or the part of it a fold leaves), so whether two controls
 * overlap never depends on the screen's shape; q is clamped so the whole
 * layout fits (ICO_TOUCH_BUDGET_*). A PlayStation pad's arrangement, with
 * the often used controls where the thumbs rest (the lower corners) and the
 * rare ones in the upper corners:
 *
 *   [L2]    up     [Select][Start]    [R2]   shoulders L2 over L1 in the
 *   [L1] left right   . . . . . . . . . .    upper left, the D-pad beside
 *          down       .   look pad      .    them (menus); Select/Start at
 *   . . . . . . . .   .            (R1) .    the top centre, R2 top right;
 *   .  left stick  .  .              /\      R1 (hold Yorda's hand) a disc
 *   .  (floats,    .           (R3)[]  ()    on the right edge above Circle;
 *   .   home ( ) ) .                 X       the face diamond bottom right;
 *   (L3) . . . . . .                         L3 in the stick's lower left
 *                                            corner, R3 above Square (each
 * only while the setting that uses it is on: ico_touch_gate_absent)
 *
 * q is the screen's density (IcoTouchEnv.pxPerMm) when known, else the
 * short side over ICO_TOUCH_FALLBACK_MM (a phone-sized guess), at least
 * the short side over 160, times the size setting's scale (0.85 small, 1.0
 * medium, 1.2 large), then clamped to fit. A fold (IcoTouchEnv.fold) picks
 * the rule: a vertical hinge splits the layout into a left and a right
 * cluster beside it (SPLIT); a horizontal hinge half opened (or two
 * screens) puts the layout below it (TABLETOP); a flat horizontal fold
 * keeps the full layout unless a button would sit on the crease.
 *
 * Left stick: the first finger down in its area (not on a button) is the
 * stick's centre for as long as it stays down; its offset from there is the
 * deflection, magnitude clamp(distance / R), R = ICO_TOUCH_STICK_MM * q.
 * Under ICO_TOUCH_STICK_DEADZONE * R it is centred (finger jitter);
 * past that the vector is not rescaled, so the game's own reading decides
 * walk and run like a real stick (fumi/ios/pad.c iosPadNormalizeStick: a
 * centred dead zone of 48 of 127.5, full at 120 after the off-axis divisor;
 * enemy_act.c:445 runs at a normalised magnitude of 0.99, which is a
 * deflection of about 0.94 along an axis, and needs the stick fix between
 * the eight directions, as on a gamepad). The run ring is drawn at
 * ICO_TOUCH_RUN_RING * R, 0.94: where a push along an axis starts the run.
 *
 * Look pad: a finger's offset from where it went down, over R, is the right
 * stick (clamped to the unit circle); after it lifts the stick decays to
 * centre by look_decay per step, the mouse look's mouse_decay (bindings.c,
 * default 0.80 per vsync).
 *
 * Buttons: a finger down on a button holds it; sliding onto another button
 * holds that one instead, sliding off every button releases it (the finger
 * stays a button finger until it lifts). A tap that goes down and up
 * between two steps is held for one step. Any number of fingers at once
 * (ICO_TOUCH_FINGERS), so the stick, the look pad and buttons combine.
 *
 * Visibility: hidden while a gamepad is connected, and 5 s after the last
 * finger event with no finger down; a finger down shows it again. Opacity
 * fades over 300 ms both ways; draw while ico_touch_opacity() > 0. The
 * mapper keeps mapping while hidden (a finger down shows it anyway, unless
 * a gamepad is connected: then touches still act, unseen).
 *
 * The wiring is input_sdl.c's (input_sdl.h): it feeds the finger events of
 * a direct touch screen, cancels every finger when the window loses focus
 * or the app goes to the background, steps the mapper once per vsync
 * (ico_touch_update) and merges its pad before the stick fix, the mirror
 * and the quantisation, so touch is treated like every other source;
 * window_host.c hands it the output's size, safe area, density and fold
 * (ico_input_sdl_set_touch_layout, ico_input_sdl_set_touch_env), and the overlay
 * (port/ui/touch_ui.c) draws from the copy input_sdl.c takes at the step.
 */
#ifndef ICO_PORT_INPUT_TOUCH_H
#define ICO_PORT_INPUT_TOUCH_H

#include <stdint.h>
#include "input.h"

/* event kinds */
enum { ICO_TOUCH_DOWN = 0, ICO_TOUCH_MOVE = 1, ICO_TOUCH_UP = 2, ICO_TOUCH_CANCEL = 3 };

/* the size setting */
enum { ICO_TOUCH_SMALL = 0, ICO_TOUCH_MEDIUM = 1, ICO_TOUCH_LARGE = 2 };

/* the Touch controls setting ([input] touch_mode): Off never maps or
   draws; Auto draws with the fades and drops the touches while a gamepad
   is connected; Always draws at full opacity and maps with a gamepad too;
   Always, Start only in scenes is Always, but while a scene or a movie plays
   only the controls that press Start stay drawn (ico_touch_scene_alpha) */
enum {
    ICO_TOUCH_MODE_OFF = 0,
    ICO_TOUCH_MODE_AUTO = 1,
    ICO_TOUCH_MODE_ALWAYS = 2,
    ICO_TOUCH_MODE_ALWAYS_SCENES = 3,
    ICO_TOUCH_MODE_COUNT
};

/* the button zones; IcoTouchLayout.button[] and the
   pressed mask (bit 1 << zone) use these */
enum {
    ICO_TOUCH_B_UP,
    ICO_TOUCH_B_DOWN,
    ICO_TOUCH_B_LEFT,
    ICO_TOUCH_B_RIGHT,
    ICO_TOUCH_B_CROSS,
    ICO_TOUCH_B_CIRCLE,
    ICO_TOUCH_B_SQUARE,
    ICO_TOUCH_B_TRIANGLE,
    ICO_TOUCH_B_L1,
    ICO_TOUCH_B_R1,
    ICO_TOUCH_B_L2,
    ICO_TOUCH_B_R2,
    ICO_TOUCH_B_SELECT,
    ICO_TOUCH_B_START,
    ICO_TOUCH_B_L3, /* only while Look at Yorda is not Off (ico_touch_gate_absent) */
    ICO_TOUCH_B_R3, /* only while Camera reset is On */
    ICO_TOUCH_BUTTONS
};

#define ICO_TOUCH_FINGERS 10
#define ICO_TOUCH_STICK_MM 11.0f       /* the stick's radius R, in q */
#define ICO_TOUCH_RUN_RING 0.94f       /* of the stick radius, drawn: where the game runs */
#define ICO_TOUCH_STICK_DEADZONE 0.05f /* of the stick radius */
#define ICO_TOUCH_LOOK_DECAY 0.80f     /* bindings.c's default mouse_decay */
#define ICO_TOUCH_HIDE_NS 5000000000ull
#define ICO_TOUCH_FADE_NS 300000000ull

/* the hinge band: the fold's bounds grown by this on each side, mm */
#define ICO_TOUCH_FOLD_PAD_MM 2.0f
/* an unknown screen's short side, mm: treated as a phone's */
#define ICO_TOUCH_FALLBACK_MM 68.0f
/* the layout's extent in q, the fit clamp: a region at least BUDGET_H high
   and BUDGET_W wide (SPLIT: BUDGET_WL left of the hinge band and BUDGET_WR
   right of it) holds every control with its margins and gaps */
#define ICO_TOUCH_BUDGET_H 64
#define ICO_TOUCH_BUDGET_W 114
#define ICO_TOUCH_BUDGET_WL 58
#define ICO_TOUCH_BUDGET_WR 40

/* IcoTouchFold.orientation: the hinge's line (VERTICAL: top to bottom,
   the screen's halves left and right) */
enum { ICO_TOUCH_FOLD_NONE = 0, ICO_TOUCH_FOLD_VERTICAL = 1, ICO_TOUCH_FOLD_HORIZONTAL = 2 };

/* IcoTouchLayout.rule: FULL the whole region; SPLIT a cluster each side of
   a vertical hinge band; TABLETOP everything below a horizontal band (the
   region is the part below it, fingers above do nothing) */
enum { ICO_TOUCH_RULE_FULL = 0, ICO_TOUCH_RULE_SPLIT = 1, ICO_TOUCH_RULE_TABLETOP = 2 };

/* the safe area's insets from each edge of the output, pixels */
typedef struct IcoTouchInsets {
    float left, top, right, bottom;
} IcoTouchInsets;

/* x, y the top-left corner; output pixels */
typedef struct IcoTouchRect {
    float x, y, w, h;
} IcoTouchRect;

/* a folding screen's hinge, as the platform reports it (Android's
   FoldingFeature); bounds in output pixels, possibly zero wide */
typedef struct IcoTouchFold {
    int orientation; /* ICO_TOUCH_FOLD_* */
    int halfOpened;  /* bent, not flat */
    int separating;  /* the hinge splits the content (two screens, or bent) */
    IcoTouchRect bounds;
} IcoTouchFold;

/* what the layout knows of the screen besides its pixels */
typedef struct IcoTouchEnv {
    float pxPerMm; /* output pixels per millimetre; 0 unknown */
    IcoTouchFold fold;
} IcoTouchEnv;

typedef struct IcoTouchButton {
    IcoTouchRect rect; /* the hit box; a round button's bounding square */
    int round;         /* 1: a disc of radius rect.w / 2 (the faces, R1) */
    unsigned int pad;  /* its ICO_PAD_* bit */
    float alpha;       /* the edits' opacity multiplier, 1 at the default;
                          0: drawn nowhere (Hidden or Off, by active) */
    int active;        /* 1: it takes touches (shown or Hidden); 0 Off: skipped by
                          the hit test */
} IcoTouchButton;

/* The editable controls (touch_edit.h): the four D-pad keys are one
   control, the stick and the look pad are controls too. */
enum {
    ICO_TOUCH_CTL_DPAD = 0,
    ICO_TOUCH_CTL_CROSS,
    ICO_TOUCH_CTL_CIRCLE,
    ICO_TOUCH_CTL_SQUARE,
    ICO_TOUCH_CTL_TRIANGLE,
    ICO_TOUCH_CTL_R1,
    ICO_TOUCH_CTL_L1,
    ICO_TOUCH_CTL_L2,
    ICO_TOUCH_CTL_R2,
    ICO_TOUCH_CTL_SELECT,
    ICO_TOUCH_CTL_START,
    ICO_TOUCH_CTL_L3, /* before the stick and the look pad: the look pad stays last */
    ICO_TOUCH_CTL_R3,
    ICO_TOUCH_CTL_STICK,
    ICO_TOUCH_CTL_LOOK,
    ICO_TOUCH_CTL_COUNT
};

typedef struct IcoTouchLayout {
    uint32_t outW, outH;
    IcoTouchInsets safe;
    int size;               /* ICO_TOUCH_SMALL..LARGE */
    float unit;             /* q: output pixels per layout millimetre */
    float pxPerMm;          /* the density used (the env's, else the guess) */
    int rule;               /* ICO_TOUCH_RULE_* */
    IcoTouchRect safeRect;  /* the output less the insets */
    IcoTouchRect region;    /* where the controls are: safeRect, or below the band */
    IcoTouchRect bounds;    /* where the editor may put a control: the whole output, or its
                               part below a TABLETOP band (the default layout stays in region) */
    IcoTouchRect band;      /* the hinge band (SPLIT, TABLETOP); zero for FULL */
    IcoTouchRect stickArea; /* where a finger down starts the stick */
    float stickR;           /* R: full deflection */
    float runR;             /* the run ring, ICO_TOUCH_RUN_RING * R */
    float stickHomeX;       /* the idle stick's centre, for drawing */
    float stickHomeY;
    IcoTouchRect lookArea; /* the right stick's pad */
    float lookR;           /* full right-stick deflection, pixels */
    float faceX, faceY;    /* the face-button diamond's centre */
    float dpadX, dpadY;    /* the D-pad cluster's centre */
    IcoTouchButton button[ICO_TOUCH_BUTTONS];
    float stickAlpha, lookAlpha; /* the edits' opacity multipliers (1 default; 0: not
                                    drawn) */
    int stickActive, lookActive; /* 1: the area starts the stick or the look pad (shown
                                    or Hidden); 0 Off: it starts nothing. Not
                                    IcoTouchState's stickActive (a finger holds it) */
    unsigned int editGen;        /* IcoTouchEdits.gen the layout was built with (0 none) */
    unsigned int fitted;         /* 1 << ICO_TOUCH_CTL_*: an edited control drawn smaller
                                    than its size to fit the region or its side of the
                                    hinge band (0 for the default layout) */
    unsigned int absent;         /* 1 << ICO_TOUCH_CTL_*: a control the layout leaves
                                    out because the setting that uses it is Off
                                    (ico_touch_gate_absent, at the build): at its
                                    default rect with alpha 0 and active 0, never drawn,
                                    pressed or counted, its edits not applied (kept in
                                    the edits), and outside the editor */
} IcoTouchLayout;

/* one finger slot (internal; the drawing reads IcoTouchDrawInfo) */
typedef struct IcoTouchFinger {
    uint64_t id;
    float x0, y0;       /* where it went down, normalised 0..1 */
    float x, y;         /* where it is now, normalised */
    unsigned char used; /* the slot holds a finger */
    unsigned char role; /* touch.c's ROLE_* */
    unsigned char up;   /* lifted before a step classified it: one step */
    signed char zone;   /* ICO_TOUCH_B_* under a button finger, -1 none */
} IcoTouchFinger;

/* Zero-initialised is a valid state (hidden until the first finger, the
   look pad centring at once on release); ico_touch_reset shows it from now
   and sets look_decay to ICO_TOUCH_LOOK_DECAY. */
typedef struct IcoTouchState {
    IcoTouchFinger finger[ICO_TOUCH_FINGERS];
    float look_decay;   /* 0..0.99: how much of the right stick stays per step */
    float lookX, lookY; /* the right stick, kept between steps for the decay */
    /* the last step's result, for the drawing */
    unsigned int pressed; /* 1 << ICO_TOUCH_B_* */
    int stickActive;
    float stickCX, stickCY; /* the stick's centre, output pixels */
    float stickFX, stickFY; /* the knob (the finger, clamped to R), pixels */
    float lx, ly;           /* the left stick it gave */
    int lookActive;
    float lookCX, lookCY, lookFX, lookFY; /* the look finger's anchor and position */
    /* visibility */
    int seen;            /* a finger (or a reset) has shown it once */
    uint64_t lastNs;     /* the last finger event */
    uint64_t shownNs;    /* the fade-in's start */
    int gamepads;        /* as of ico_touch_set_gamepads */
    uint64_t gamepadsNs; /* when that count last changed; 0 never */
} IcoTouchState;

/* What the overlay drawing needs from the last step, in output pixels. */
typedef struct IcoTouchDrawInfo {
    unsigned int pressed; /* 1 << ICO_TOUCH_B_* held */
    int stickActive;      /* a finger holds the stick: centre and knob below;
                             else both are the layout's home */
    float stickCX, stickCY, stickR, runR;
    float knobX, knobY;   /* the knob, at most R from the centre */
    float stickMag;       /* 0..1, the left stick's magnitude */
    int lookActive;       /* a finger on the look pad */
    float lookCX, lookCY; /* where it went down */
    float lookFX, lookFY; /* where it is */
    float rx, ry;         /* the right stick (decaying after release) */
} IcoTouchDrawInfo;

/* What the drawing needs of the layout editor (touch_edit.h) while the
   Edit layout page is open; active 0 otherwise and the rest unread. */
typedef struct IcoTouchEditView {
    int active;
    int rule;             /* the posture edited, ICO_TOUCH_RULE_* */
    int state;            /* ICO_TOUCH_ED_* */
    int selected;         /* ICO_TOUCH_CTL_*, -1 none */
    int all;              /* the All key lit */
    int snap;             /* the grid drawn */
    float grid;           /* its pitch, q */
    unsigned int overlap; /* 1 << ctl: drawn amber */
    unsigned int hidden;  /* 1 << ctl: Hidden (alpha 0, still takes touches): drawn
                             dashed with the word Hidden */
    unsigned int off;     /* 1 << ctl: Off (alpha 0, takes no touch): drawn dashed and
                             dimmer with the word Off */
    int refused;          /* > 0: the "cannot cover another's middle" note shows */
    float selScale;       /* the selected control's scale and alpha, for the keys' values */
    float selAlpha;
    int selActive;           /* the selected control takes touches (selAlpha 0: Hidden, else
                             Off) */
    IcoTouchRect tb[10];     /* the toolbar strip's cells (ICO_TOUCH_ED_TB_*: eight keys and
                                the two readouts, display only) */
    IcoTouchRect confirm[3]; /* the confirm strip (ICO_TOUCH_ED_CF_*), state CONFIRM_RESET */
    IcoTouchRect ctl[ICO_TOUCH_CTL_COUNT]; /* each control's bounding box (selection outline) */
    int confirmSel;                        /* the confirm strip's key under the gamepad's cursor */
    int undos;                             /* steps Undo can take (0: the key dims) */
    int changed;                           /* the work differs from the saved edits */
    IcoTouchRect hint; /* the hint line's box (and the refused and overlap notes'), along
                          the region's bottom edge */
} IcoTouchEditView;

/* What the overlay drawing reads, copied once per vsync by the device layer
   (input_sdl.c) after its step: the zones, the step's state, and the
   opacity to draw at (the fades and the mode times the opacity setting). */
typedef struct IcoTouchOverlay {
    IcoTouchLayout layout;
    IcoTouchDrawInfo info;
    float opacity;         /* 0..1; nothing is drawn at 0 */
    IcoTouchEditView edit; /* the editor while its page is open (active) */
} IcoTouchOverlay;

/* Output pixels per millimetre for a screen's dots per inch: dpi / 25.4;
   0 unless dpi > 0. */
float ico_touch_px_per_mm(float dpi);

/* The zones for an output of outW x outH pixels with the safe area's insets,
   a size (ICO_TOUCH_SMALL..LARGE; out of range is medium) and what is known
   of the screen (NULL: unknown density, no fold). Insets that leave nothing
   are ignored; so is a fold outside the safe area or leaving a side under a
   quarter of it. */
IcoTouchLayout ico_touch_layout_env(uint32_t outW, uint32_t outH, IcoTouchInsets safe, int size,
                                    const IcoTouchEnv *env);

/* ico_touch_layout_env(outW, outH, safe, size, NULL) */
IcoTouchLayout ico_touch_layout(uint32_t outW, uint32_t outH, IcoTouchInsets safe, int size);

struct IcoTouchEdits;
/* The zones with the player's edits (touch_edit.h) applied after the
   default placement: for each set control of the layout's posture, its
   centre from its anchor edges, its size scaled, clamped inside the region
   and out of the hinge band (a control with an offset past the safe area:
   inside the bounds and out of the band carried to them,
   touch_edit.h ico_touch_edit_outside); Hidden and Off controls get alpha 0,
   Off ones active 0 too. NULL edits, or none set, give ico_touch_layout_env's
   layout exactly (alpha and active 1 everywhere, editGen e->gen or 0). */
IcoTouchLayout ico_touch_layout_edits(uint32_t outW, uint32_t outH, IcoTouchInsets safe, int size,
                                      const IcoTouchEnv *env, const struct IcoTouchEdits *edits);

/* The hinge band carried along the hinge out to the layout's bounds (zero
   for no band). The editor's clamp and grid keep clear of this. */
IcoTouchRect ico_touch_clamp_band(const struct IcoTouchLayout *l);

/* The controls a setting brings onto the touch screen: L3 while Look at
   Yorda ([gameplay] yorda_look) is not Off, R3 while Camera reset
   ([gameplay] camera_reset) is On, the two features that read those buttons.
   ICO_TOUCH_GATED is every such control, ico_touch_gate_absent the ones left
   out now (1 << ICO_TOUCH_CTL_*; both by default, so a default layout is
   the one before the two buttons existed). The one place that decides it
   (touch_gate.c), from the two settings' values the device layer pushes
   with ico_touch_gate_set (yordaLook: ico_opt_yorda_look's value, Off
   ICO_YORDA_LOOK_OFF; cameraReset: ico_opt_camera_reset's, non-zero on;
   input_sdl.c, before each layout build and once a vsync), so the touch
   code itself reads no options; nothing pushed is both Off. The layout
   builder reads it, and the device layer builds the layout again when it
   changes. */
#define ICO_TOUCH_GATED ((1u << ICO_TOUCH_CTL_L3) | (1u << ICO_TOUCH_CTL_R3))

void ico_touch_gate_set(int yordaLook, int cameraReset);
unsigned int ico_touch_gate_absent(void);

/* 1 when button zone z belongs to a control l leaves out (IcoTouchLayout
   .absent): the drawing skips it, the editor too */
static inline int ico_touch_zone_absent(const IcoTouchLayout *l, int z)
{
    return (z == ICO_TOUCH_B_L3 && (l->absent & (1u << ICO_TOUCH_CTL_L3)) != 0) ||
           (z == ICO_TOUCH_B_R3 && (l->absent & (1u << ICO_TOUCH_CTL_R3)) != 0);
}

/* The button zone the overlay draws i-th (port/ui/touch_ui.c): the hit
   test's order reversed.  A touch where two zones overlap presses the
   lowest zone (touch.c hit), so that zone is drawn last, on top: an edited
   layout's overlap, or L3/R3 brought back by their setting onto a control
   the player moved there, looks like what a touch there does.  Zones that
   do not overlap give the same picture in any order. */
static inline int ico_touch_draw_zone(int i)
{
    return ICO_TOUCH_BUTTONS - 1 - i;
}

/* The taps that lifted before a step took them, let go (made while a progress
   screen covered the game) */
void ico_touch_drop_taps(IcoTouchState *t);

/* The ICO_PAD_* bits the last step's fingers hold on buttons (the touch
   screen's part of the pad alone, before any merge). */
unsigned int ico_touch_pressed_pad(const IcoTouchState *t, const IcoTouchLayout *l);

/* What a control (ICO_TOUCH_CTL_*) is on the layout: SHOWN (drawn, takes
   touches), HIDDEN (not drawn, takes touches), OFF (neither; also a control
   the layout leaves out, IcoTouchLayout.absent); the D-pad by its Up key.
   SHOWN for a control out of range. */
enum { ICO_TOUCH_SHOWN = 0, ICO_TOUCH_HIDDEN = 1, ICO_TOUCH_OFF = 2 };

int ico_touch_ctl_state(const IcoTouchLayout *l, int ctl);

/* 1 when a finger going down at (x, y), output pixels, would be taken by a
   working control (a button that is not Off, the stick's or the look pad's
   area unless that is Off): what ico_touch_step would classify it as. */
int ico_touch_takes(const IcoTouchLayout *l, float x, float y);

/* 1 when the layout leaves the menus without what they are used with by
   touch: the D-pad, Cross or Circle is Off. The device layer then lets a tap
   that no control blocks (ico_touch_blocks_menu_tap) click the menu row
   under it (the mouse's
   click, port/input/pointer.h), so with every control Off, Back (the pause
   menu) and taps still reach Options > Controls > Touch screen > Reset. */
int ico_touch_menu_taps(const IcoTouchLayout *l);

/* 1 when a finger going down at (x, y), output pixels, over a menu is not
   the menus' tap click (ico_touch_menu_taps) but a control's: a button that
   is not Off, or the stick's area while the stick is not Off and the disc's
   confirm control confirmCtl (ICO_TOUCH_CTL_CROSS, ICO_TOUCH_CTL_CIRCLE on
   the Japanese and Korean discs) is not Off either. In a menu the look pad
   does nothing and the stick only moves the cursor, so neither keeps a tap
   from a row the player has no other way to confirm. */
int ico_touch_blocks_menu_tap(const IcoTouchLayout *l, float x, float y, int confirmCtl);

/* The box of control ctl on the layout in output pixels (the D-pad's four
   keys together, the stick's circle at home, the look pad's area, a button's
   rect): 1 with *out filled, 0 for a control out of range. Off controls have
   their box too. */
int ico_touch_ctl_box(const IcoTouchLayout *l, int ctl, IcoTouchRect *out);

/* What lies under a finger going down at (x, y) over a menu, as
   ico_touch_blocks_menu_tap decides it but told apart by what the player
   sees: ICO_TOUCH_COVER_SHOWN (a drawn control, alpha above 0: it wins
   over a menu row), ICO_TOUCH_COVER_HIDDEN (only controls that are not drawn,
   Hidden: a menu row under the finger wins over them) or
   ICO_TOUCH_COVER_NONE. *ctl (if not NULL) gets that control
   (ICO_TOUCH_CTL_*, the D-pad for its keys), -1 for none. */
enum { ICO_TOUCH_COVER_NONE = 0, ICO_TOUCH_COVER_HIDDEN = 1, ICO_TOUCH_COVER_SHOWN = 2 };

int ico_touch_menu_tap_cover(const IcoTouchLayout *l, float x, float y, int confirmCtl, int *ctl);

/* Clear every finger and output, look_decay to ICO_TOUCH_LOOK_DECAY (set
   the bindings' mouse_decay after), and show the overlay from nowNs with
   its fade in. */
void ico_touch_reset(IcoTouchState *t, uint64_t nowNs);

/* One finger event: finger an id unique while it is down, nx/ny 0..1 over
   the output, kind ICO_TOUCH_DOWN/MOVE/UP/CANCEL (CANCEL releases every
   finger and centres both sticks at once; the finger is ignored). */
void ico_touch_event(IcoTouchState *t, uint64_t finger, float nx, float ny, int kind,
                     uint64_t nowNs);

/* Once per vsync: classify new fingers against the layout, then the pad
   they hold now into *out (zeroed first: buttons, lx/ly, rx/ry), and the
   drawing's state into *t. */
void ico_touch_step(IcoTouchState *t, const IcoTouchLayout *l, IcoVirtualPad *out);

/* The connected gamepads' count, for the fade when it changes (the device
   layer calls it on hotplug). */
void ico_touch_set_gamepads(IcoTouchState *t, int gamepads, uint64_t nowNs);

/* 1 while the overlay shows: no gamepad, and a finger down or one lifted
   less than ICO_TOUCH_HIDE_NS ago (tests; touch.c uses its own
   touch_visible). */
int ico_touch_visible(const IcoTouchState *t, int gamepads, uint64_t nowNs);

/* 0..1: the overlay's opacity with its ICO_TOUCH_FADE_NS fades in and out
   (before the user's opacity setting). 0 when hidden and faded. */
float ico_touch_opacity(const IcoTouchState *t, int gamepads, uint64_t nowNs);

/* The last step's state for drawing. */
IcoTouchDrawInfo ico_touch_draw_info(const IcoTouchState *t, const IcoTouchLayout *l);

/* Whether the touches act: the mode is not Off, and in Auto no gamepad is
   connected (the overlay is hidden then, so a touch would press unseen). */
int ico_touch_accepts(int mode, int gamepads);

/* The mode in force: on a phone (phone != 0) Off with no gamepad connected
   acts as Auto, because nothing else could turn the buttons back on (the
   row does not offer Off there either, settings.c); else the mode itself. */
int ico_touch_effective_mode(int mode, int gamepads, int phone);

/* The device layer's vsync: ico_touch_step every time (so a tap made while
   the touches are dropped is not replayed later), its pad merged into *v
   (ico_vpad_merge) only while ico_touch_accepts. Returns 1 when merged. */
int ico_touch_update(IcoTouchState *t, const IcoTouchLayout *l, int mode, int gamepads,
                     IcoVirtualPad *v, uint64_t nowNs);

/* The overlay's opacity for a mode, before the user's opacity setting: 0
   for Off, 1 for Always, ico_touch_opacity for Auto. */
float ico_touch_mode_opacity(const IcoTouchState *t, int mode, int gamepads, uint64_t nowNs);

/* The Always, Start only in scenes fade: hide is how far the controls other
   than Start have faded (0 shown, 1 gone; zero-initialised is shown), moved
   toward its target over ICO_TOUCH_FADE_NS like the Auto fades. */
typedef struct IcoTouchSceneFade {
    float hide;
    uint64_t lastNs;
    int started; /* the first call has set hide with no fade */
} IcoTouchSceneFade;

/* Applied to the overlay's copy of the layout (never the mapper's): in mode
   ICO_TOUCH_MODE_ALWAYS_SCENES with scene set, every control whose pad bits
   lack ICO_PAD_START (the D-pad, the faces, the shoulders, Select, L3 and
   R3, the stick and the look pad) has its alpha scaled by the fade, so it ends at 0 (not
   drawn, still mapped); the controls with the Start bit keep their alpha, a
   Hidden one included (alpha 0 stays 0). Any other mode or scene 0 fades
   back in. The first call starts at the target without a fade. Returns the
   fade's hide value after the step. */
float ico_touch_scene_alpha(IcoTouchLayout *l, IcoTouchSceneFade *f, int mode, int scene,
                            uint64_t nowNs);

#endif /* ICO_PORT_INPUT_TOUCH_H */
