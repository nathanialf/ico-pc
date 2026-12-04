/*
 * port/input/remote_touch.c
 *
 * A release candidate's remote: its fingers' places on the touch layout
 * (remote_touch.h).  Pure C.
 */
#include "remote_touch.h"

#include <stdio.h>
#include <string.h>

/* remote_cmd.c's control names follow the touch buttons' order, and finger's
   moves are the mapper's event kinds */
_Static_assert(ICO_TOUCH_B_UP == 0 && ICO_TOUCH_B_RIGHT == 3 && ICO_TOUCH_B_CROSS == 4 &&
                   ICO_TOUCH_B_TRIANGLE == 7 && ICO_TOUCH_B_L1 == 8 && ICO_TOUCH_B_R2 == 11 &&
                   ICO_TOUCH_B_START == 13 && ICO_TOUCH_B_R3 == 15 && ICO_TOUCH_BUTTONS == 16 &&
                   ICO_RSPOT_STICK == ICO_TOUCH_BUTTONS && ICO_RSPOT_LOOK == ICO_TOUCH_BUTTONS + 1,
               "a SPOT's controls are the touch buttons in order, then the stick and the look pad");
_Static_assert((int)ICO_RF_DOWN == (int)ICO_TOUCH_DOWN && (int)ICO_RF_MOVE == (int)ICO_TOUCH_MOVE &&
                   (int)ICO_RF_UP == (int)ICO_TOUCH_UP,
               "finger's moves are the mapper's event kinds");
_Static_assert(ICO_REMOTE_FINGERS + 1 <= ICO_TOUCH_FINGERS, "the remote's fingers fit the mapper");

#define SCAN 24 /* the grid a covered control is searched over, each way */

int ico_remote_touch_role(const IcoTouchLayout *l, float px, float py, unsigned int *pad)
{
    IcoTouchState t;
    IcoVirtualPad v;

    if (pad != NULL) {
        *pad = 0;
    }
    if (l->outW == 0 || l->outH == 0) {
        return ICO_RT_NOTHING;
    }
    memset(&t, 0, sizeof(t));
    ico_touch_event(&t, 1, px / (float)l->outW, py / (float)l->outH, ICO_TOUCH_DOWN, 1);
    ico_touch_step(&t, l, &v);
    if (t.pressed != 0) {
        if (pad != NULL) {
            *pad = v.buttons;
        }
        return ICO_RT_BUTTON;
    }
    return t.stickActive ? ICO_RT_STICK : t.lookActive ? ICO_RT_LOOK : ICO_RT_NOTHING;
}

/* the mapper gives (px, py) to control ctl */
static int gives(const IcoTouchLayout *l, int ctl, float px, float py)
{
    unsigned int pad = 0;
    const int role = ico_remote_touch_role(l, px, py, &pad);

    if (ctl == ICO_RSPOT_STICK) {
        return role == ICO_RT_STICK;
    }
    if (ctl == ICO_RSPOT_LOOK) {
        return role == ICO_RT_LOOK;
    }
    return role == ICO_RT_BUTTON && pad == l->button[ctl].pad;
}

/* the point of box b nearest (cx, cy) the mapper gives to ctl: 1 and *x, *y */
static int nearest(const IcoTouchLayout *l, int ctl, IcoTouchRect b, float cx, float cy, float *x,
                   float *y)
{
    float best = -1.0f;

    for (int j = 0; j <= SCAN; j++) {
        for (int i = 0; i <= SCAN; i++) {
            const float px = b.x + b.w * ((float)i + 0.5f) / (float)(SCAN + 1);
            const float py = b.y + b.h * ((float)j + 0.5f) / (float)(SCAN + 1);
            const float d = (px - cx) * (px - cx) + (py - cy) * (py - cy);

            if ((best < 0.0f || d < best) && gives(l, ctl, px, py)) {
                best = d;
                *x = px;
                *y = py;
            }
        }
    }
    return best >= 0.0f;
}

static float clamp01(float v)
{
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

int ico_remote_spot_place(const IcoTouchLayout *l, const IcoRemoteSpot *s, float *nx, float *ny,
                          char *why, size_t n)
{
    const float W = (float)l->outW, H = (float)l->outH;
    IcoTouchRect box;
    float cx, cy, rx, ry, x, y;
    int on;

    if (s->kind == ICO_RSPOT_FRAC) {
        *nx = clamp01(s->x);
        *ny = clamp01(s->y);
        return 0;
    }
    if (l->outW == 0 || l->outH == 0) {
        snprintf(why, n, "no touch layout yet (the window's size not known)");
        return -1;
    }
    if (s->kind == ICO_RSPOT_PX) {
        if (s->x >= W || s->y >= H) {
            snprintf(why, n, "%.0f,%.0f is past the window (%u x %u pixels)", (double)s->x,
                     (double)s->y, l->outW, l->outH);
            return -1;
        }
        /* a pixel's middle */
        *nx = (s->x + 0.5f) / W;
        *ny = (s->y + 0.5f) / H;
        return 0;
    }
    if (s->kind != ICO_RSPOT_CTL || s->ctl < 0 || s->ctl >= ICO_RSPOT_CTLS) {
        snprintf(why, n, "no SPOT");
        return -1;
    }
    if (s->ctl == ICO_RSPOT_STICK) {
        on = l->stickActive;
        box = l->stickArea;
        cx = l->stickHomeX;
        cy = l->stickHomeY;
        rx = ry = l->stickR;
    } else if (s->ctl == ICO_RSPOT_LOOK) {
        on = l->lookActive;
        box = l->lookArea;
        cx = box.x + 0.5f * box.w;
        cy = box.y + 0.5f * box.h;
        rx = ry = l->lookR;
    } else {
        on = l->button[s->ctl].active && !ico_touch_zone_absent(l, s->ctl);
        box = l->button[s->ctl].rect;
        cx = box.x + 0.5f * box.w;
        cy = box.y + 0.5f * box.h;
        rx = 0.5f * box.w;
        ry = 0.5f * box.h;
    }
    if (!on) {
        snprintf(why, n,
                 "%s is Off in the touch layout in use (or left out: L3 and R3 are there only "
                 "while their settings are on)",
                 ico_remote_spot_ctl_name(s->ctl));
        return -1;
    }
    x = cx;
    y = cy;
    if (!gives(l, s->ctl, cx, cy) && !nearest(l, s->ctl, box, cx, cy, &x, &y)) {
        snprintf(why, n, "no point of %s is taken by it (another control covers it)",
                 ico_remote_spot_ctl_name(s->ctl));
        return -1;
    }
    *nx = clamp01((x + s->x * rx) / W);
    *ny = clamp01((y + s->y * ry) / H);
    return 0;
}

void ico_remote_drag_at(const float from[2], const float to[2], unsigned ticks, unsigned elapsed,
                        float out[2])
{
    if (ticks == 0 || elapsed >= ticks) {
        out[0] = to[0];
        out[1] = to[1];
        return;
    }
    {
        const float k = (float)elapsed / (float)ticks;

        out[0] = from[0] + (to[0] - from[0]) * k;
        out[1] = from[1] + (to[1] - from[1]) * k;
    }
}
