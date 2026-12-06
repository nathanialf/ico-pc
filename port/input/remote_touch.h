/*
 * port/input/remote_touch.h
 *
 * A release candidate's remote (docs/port/ANDROID_REMOTE.md): the remote's
 * own fingers on the touch screen, the commands finger and drag
 * (port/platform/remote_cmd.h).  adb's injected touches come from a virtual
 * device, which input_sdl.c leaves out (the overlay takes a direct touch
 * screen's fingers alone), and the phone's touch screen node is closed to
 * adb's shell; so the remote puts its fingers into the port's touch
 * handling where the screen's own go in (input_sdl.c, past that device
 * test: the layout editor, the menus' taps and the mapper, touch.h), in
 * the same 0 .. 1 window coordinates.  Pure C over touch.h (no SDL):
 *   - a SPOT (remote_cmd.h IcoRemoteSpot) placed on the layout in use: a
 *     control's middle checked against the mapper's own classification (a
 *     point that presses that button, starts the stick or the look pad;
 *     searched for inside the control when its middle is covered), its
 *     offset in the control's radius, or the window's fractions and pixels;
 *   - drag's straight line over its ticks;
 *   - the remote's finger ids, apart from every real finger's.
 * Compiled into the program with ICO_RC_TOOLS on Android alone (the root
 * CMakeLists.txt's rc block); tested by remote_touch_test on the host.
 */
#ifndef ICO_PORT_INPUT_REMOTE_TOUCH_H
#define ICO_PORT_INPUT_REMOTE_TOUCH_H

#include <stddef.h>
#include <stdint.h>
#include "remote_cmd.h"
#include "touch.h"

/* the remote's finger n (0 drag's, 1 .. ICO_REMOTE_FINGERS finger's): the
   high word "REMO", which no screen's finger id has (Android's pointer ids
   are small numbers) */
#define ICO_REMOTE_FINGER_TAG 0x52454D4Full

static inline uint64_t ico_remote_finger_id(int n)
{
    return (ICO_REMOTE_FINGER_TAG << 32) | (uint64_t)(uint32_t)n;
}

static inline int ico_remote_finger_is(uint64_t id)
{
    return (id >> 32) == ICO_REMOTE_FINGER_TAG;
}

/* what a finger going down at (px, py), output pixels, is to the mapper
   (ico_touch_step's own classification on a scratch state): a button (its
   ICO_PAD_* bits in *pad, may be NULL), the stick, the look pad, nothing */
enum { ICO_RT_NOTHING = 0, ICO_RT_BUTTON, ICO_RT_STICK, ICO_RT_LOOK };

int ico_remote_touch_role(const IcoTouchLayout *l, float px, float py, unsigned int *pad);

/* The place of spot s on layout l: *nx, *ny 0 .. 1 of the window (what SDL's
   finger events carry) and 0; -1 with the reason in why: no layout yet
   (outW 0), pixels past the window, a control that is Off or left out of the
   layout, or no point of a control that the mapper gives to it.  A control's
   base is its middle (the stick's home, the look pad's area's middle) when
   the mapper gives that point to the control, else the point of the control
   nearest its middle that it does; the offset is DX x its radius across, DY
   down (the stick's stickR, the look pad's lookR, a button's half width and
   half height); the place is clamped to the window. */
int ico_remote_spot_place(const IcoTouchLayout *l, const IcoRemoteSpot *s, float *nx, float *ny,
                          char *why, size_t n);

/* drag's place after `elapsed` of its `ticks` Main ticks: from + (to -
   from) x elapsed / ticks, `to` from `ticks` on */
void ico_remote_drag_at(const float from[2], const float to[2], unsigned ticks, unsigned elapsed,
                        float out[2]);

#endif /* ICO_PORT_INPUT_REMOTE_TOUCH_H */
