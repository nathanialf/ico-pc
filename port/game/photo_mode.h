/*
 * port/game/photo_mode.h
 *
 * Photo mode's state: a free camera over the paused picture.  The pause menu's "Photo mode" row
 * opens a port layout (port/ui/photo_ui.c) whose proc calls
 * ico_photo_enter, then ico_photo_update once a Main tick with the pad, and
 * ico_photo_exit on the way back.  Each paused tick port/game/photo_view.c
 * puts the camera (ico_photo_camera over the game camera it saved at
 * enter, ico_photo_set_game) into the game's matrices, so the game draws
 * the scene from it with all its passes, and puts the game camera back on
 * the way out; the window (port/platform/window_host.c) takes the
 * captures.
 *
 * Nothing here is game state: the game stays in its pause (the simulation
 * does not run) and its logic reads none of it.  No renderer dependency (RdCamera is rd.h's plain
 * struct): the headless build links it, and a headless run walks the same
 * menu and logs the same lines, without a picture.
 *
 *   [photo] stick_speed  1.0           every rate (moving, turning, roll, zoom) times this
 *   [photo] invert_y     false         the looking stick's up and down swapped (the
 *                                      right stick in the free camera, the left in orbit)
 *   [photo] hide_ui      false         the help panel hidden at enter (Square saves it)
 *   [photo] film_effect  0             the Film effect photo mode shows, 0 (off) .. 4, or 5
 *                                      (Deja vu; Right cycles it, saved); the game's own
 *                                      setting is not touched
 *   [photo] png_dir      "screenshots" the captures' folder, in the pref folder
 *
 * Two cameras: the free camera (ICO_PHOTO_CAM_FREE, the one at enter) and
 * the orbit camera (ICO_PHOTO_CAM_ORBIT); L3 switches between them, each
 * keeping its own state.  The controls (the game's logical pad word, as
 * layout procs read it):
 *   free camera
 *   left stick      forward and back along the view, left and right along
 *                   the camera's right (roll left out), at 400 cm a second
 *                   times the speed (R3: Slow x0.25, Normal x1, Fast x4)
 *   right stick     look: yaw about the world's vertical, pitch about the
 *                   camera's right (the view kept within 85 degrees of the
 *                   horizontal)
 *   Up, Down        rise and sink along the world's vertical
 *   orbit camera
 *   left stick      orbit: yaw about the world's vertical through the pivot,
 *                   pitch about the camera's right axis (the elevation kept
 *                   within 85 degrees of the horizontal)
 *   right stick     up and down dolly (the distance to the pivot), left and
 *                   right pan (the pivot slides along the camera's right)
 *   Up, Down        the field of view as R2 and L2
 *   both
 *   L1, R1          roll
 *   L2, R2          the field of view: R2 narrows (zooms in), L2 widens,
 *                   between 10 and 100 degrees vertically (shared by both)
 *   L3              the other camera
 *   R3              the free camera's speed: Slow, Normal, Fast, Slow ...
 *   Select          the current camera back to the game's view, and the
 *                   zoom (the other camera's state kept)
 *   Square          the help panel shown or hidden, saved as hide_ui
 *   Right (d-pad)   the Film effect: Off, 1, 2, 3, 4, Deja vu, Off ... (saved
 *                   as film_effect; shown whether or not the game is cleared)
 *   Cross           a capture (ico_photo_take_capture); Circle on the
 *                   Japanese disc, whose menus confirm with it
 *   Triangle, Circle, Start  leave (the proc goes back to the pause menu);
 *                   Cross for Circle on the Japanese disc
 * The pivot is the game camera's look-at point: the point of its forward
 * axis nearest the object the camera follows (ico_photo_set_subject; the
 * photo screen gives camera-root.c's default_cameratarget_gobj's root), or
 * ICO_PHOTO_FOCUS in front of the eye without one (or when that point is
 * nearer than 50 or further than 5000).
 */
#ifndef ICO_PORT_GAME_PHOTO_MODE_H
#define ICO_PORT_GAME_PHOTO_MODE_H

#include "rd.h" /* RdCamera (the struct only; nothing of rd is called) */

#ifdef __cplusplus
extern "C" {
#endif

/* the pivot's distance in front of the game camera without a subject, the
   game's centimetres */
#define ICO_PHOTO_FOCUS 400.0f
/* the picture's half height in GS pixels (the PAL scene's 512 lines), for
   the field of view the HUD shows */
#define ICO_PHOTO_HALF_H 256.0f

/* the game's logical pad bits photo mode reads (keyInput.c's word) */
#define ICO_PHOTO_L2 0x0001u
#define ICO_PHOTO_R2 0x0002u
#define ICO_PHOTO_L1 0x0004u
#define ICO_PHOTO_R1 0x0008u
#define ICO_PHOTO_TRIANGLE 0x0010u
#define ICO_PHOTO_CIRCLE 0x0020u
#define ICO_PHOTO_CROSS 0x0040u
#define ICO_PHOTO_SQUARE 0x0080u
#define ICO_PHOTO_SELECT 0x0100u
#define ICO_PHOTO_L3 0x0200u
#define ICO_PHOTO_R3 0x0400u
#define ICO_PHOTO_START 0x0800u
#define ICO_PHOTO_UP 0x1000u
#define ICO_PHOTO_RIGHT 0x2000u
#define ICO_PHOTO_DOWN 0x4000u

/* the cameras (IcoPhotoState.mode) */
#define ICO_PHOTO_CAM_FREE 0
#define ICO_PHOTO_CAM_ORBIT 1
/* the free camera's speeds (IcoPhotoState.speed): x0.25, x1, x4 of
   ICO_PHOTO_MOVE cm a second */
#define ICO_PHOTO_SPEED_SLOW 0
#define ICO_PHOTO_SPEED_NORMAL 1
#define ICO_PHOTO_SPEED_FAST 2
#define ICO_PHOTO_MOVE 400.0f

/* The object the game camera follows, in the world (its root position), at
   ico_photo_enter; NULL: none. */
void ico_photo_set_subject(const float *pos);

/* One Main tick's pad: PadState's now, flags and ana (ana[0], ana[1] the
   right stick's x and y, ana[2], ana[3] the left's; 128 centred, 0 left
   or up). */
typedef struct IcoPhotoPad {
    unsigned int held;
    unsigned int pressed;
    unsigned char ana[4];
} IcoPhotoPad;

typedef struct IcoPhotoState {
    int active, hud;
    int mode;  /* ICO_PHOTO_CAM_FREE or ICO_PHOTO_CAM_ORBIT */
    int speed; /* ICO_PHOTO_SPEED_SLOW, _NORMAL or _FAST */
    /* the orbit camera */
    float yaw, pitch, roll; /* radians, from the game camera */
    float dolly;            /* the eye's distance to the pivot over the game camera's */
    float pan;              /* the pivot's slide along the camera's right, over that distance */
    /* the free camera */
    float fyaw, fpitch, froll; /* radians, from the game camera (fpitch > 0 looks up) */
    float pos[3];              /* the eye's offset from the game camera's, world cm */
    /* both */
    float zoom;            /* magnification over the game's projection (1: the game's) */
    unsigned int captures; /* Cross presses since ico_photo_enter */
} IcoPhotoState;

/* Opens the mode at the game's camera (logs "photo: enter"); ico_photo_exit
   closes it ("photo: exit"). */
void ico_photo_enter(void);
void ico_photo_exit(void);
int ico_photo_active(void);
/* 1 for the Main tick that left photo mode (port/game/photo_view.c sets it
   on leave and clears it at the next tick): the game draws from its own
   camera again, and the aura's feedback area (staticBlur.c), which the
   pause does not refresh, takes that picture once instead of keeping the
   photo camera's */
int ico_photo_left(void);
void ico_photo_set_left(int left);
/* One Main tick (1 / ico_photo_tick_hz s) of pad input; returns 1 when
   the pad asks to leave (Triangle, Start or ico_photo_back_button: Circle,
   Cross on the Japanese disc), else 0.  Does
   nothing (0) while inactive. */
int ico_photo_update(const IcoPhotoPad *pad);
/* The button that saves a picture, the disc's confirm (ICO_PHOTO_CROSS;
   ICO_PHOTO_CIRCLE on the Japanese disc, port/core/region.h pad_confirm),
   and the other of the two, which leaves as Triangle and Start do. */
unsigned int ico_photo_save_button(void);
unsigned int ico_photo_back_button(void);
/* The mouse's look for this tick, degrees, signed as its
   stick pushed right and up: the free camera's fyaw and fpitch (turns
   right, looks up), the orbit camera's yaw and pitch (the eye goes right
   and rises), each with its stick's limit on the pitch, the
   step kept within ico_photo_update's per-tick turn. The photo screen
   (port/ui/photo_ui.c) calls it before ico_photo_update with the motion
   the window captured, mirror and [photo] invert_y (ico_photo_invert_y)
   already applied.
   Nothing while inactive. */
void ico_photo_mouse_look(float yawDeg, float pitchDeg);
/* The ticks a second ico_photo_update assumes (25: PAL's frame step 2). */
void ico_photo_set_tick_hz(int hz);
/* The camera override for the game camera game: its view orbited (orbit)
   or moved and turned (free), and its proj narrowed or widened about the
   picture's centre (zoom also scaled);
   the other fields game's.  With nothing moved, *out is *game exactly.
   ico_photo_update shortens each tick's step to 250 units of the eye and
   25 degrees of the view (under the renderer's camera cut thresholds, so
   the presenter blends it); Select and L3 jump.
   Returns 0 (out untouched) when game's view does not invert.  Also keeps
   game's basis (its axes, eye and the world's vertical) for the free
   camera's moves in ico_photo_update. */
int ico_photo_camera(RdCamera *out, const RdCamera *game);
/* The game camera the session's cameras are built from (its basis and
   field of view kept until ico_photo_exit or the next ico_photo_enter, so
   ico_photo_camera then builds from it whatever game it is given; NULL
   forgets it).  Returns 0 (nothing kept) when game's view does not invert. */
int ico_photo_set_game(const RdCamera *game);
/* The vertical field of view the camera shows now, degrees: the game
   camera's (ico_photo_set_game's, else the last ico_photo_camera's)
   narrowed by the zoom, 2 atan(tan(fov / 2) / zoom); 0 before any. */
float ico_photo_fov_now(void);
/* The vertical field of view out shows, degrees, from its proj. */
float ico_photo_fov_deg(const RdCamera *cam);
/* 1 once for each capture asked for (Cross) since the last call. */
int ico_photo_take_capture(void);
int ico_photo_hud(void);
void ico_photo_get(IcoPhotoState *out);
/* ICO_PHOTO_CAM_FREE or ICO_PHOTO_CAM_ORBIT; ICO_PHOTO_SPEED_* */
int ico_photo_mode(void);
int ico_photo_speed(void);
/* [photo]: stick_speed, invert_y, hide_ui, film_effect, png_dir (read at
   each enter; hide_ui also follows Square, film_effect Right) */
int ico_photo_hide_ui(void);
/* The Film effect photo mode shows, 0 (off) .. ICO_PHOTO_FILM_MODES - 1:
   1 .. 4 the modes Options > Gameplay > Film effect has, whose grain
   GsBase.c draws while photo mode is active, whatever the game's setting
   and whether or not the game is cleared (only on the discs with the Film
   effect, region has_film_effect: elsewhere Right steps from off to Deja
   vu and a saved 1 .. 4 reads as off); ICO_PHOTO_FILM_DEJA the deja
   vision's grain veil (stage 40's two layers of the "sandstorm" sheets)
   and its film reel (the animated noiseA..E specks and scratches), which
   photo_view.c ico_photo_view_veil draws through the game's own object
   path (no film grain with it). */
#define ICO_PHOTO_FILM_DEJA 5
#define ICO_PHOTO_FILM_MODES 6
int ico_photo_film(void);
/* [photo] invert_y as photo mode read it at enter (1 on): the looking
   stick's and the mouse's up and down swapped in photo mode. Invert camera
   up/down ([input] camera_invert_y) never reaches photo mode, so the two
   never stack (port/ui/photo_ui.c). */
int ico_photo_invert_y(void);
/* 1 while photo mode is active with ICO_PHOTO_FILM_DEJA, else 0 */
int ico_photo_deja(void);
float ico_photo_stick_speed(void);
const char *ico_photo_png_dir(void);
/* The capture's file name for a local time (ico-YYYYMMDD-HHMMSS.png, then
   -2, -3 ... when seq > 1), into buf. */
void ico_photo_file_name(char *buf, unsigned size, int year, int mon, int day, int hour, int min,
                         int sec, int seq);
/* Tests: back to the state at start-up. */
void ico_photo_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* ICO_PORT_GAME_PHOTO_MODE_H */
