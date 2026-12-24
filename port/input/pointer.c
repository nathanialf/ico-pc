/*
 * port/input/pointer.c
 *
 * The mouse pointer in the menus (pointer.h).
 */
#include "input.h"
#include "pointer.h"

#include <string.h>

static struct {
    int valid;
    float x, y;
    int moved;
    int clicks;
    float wheel;
    int activity;
    int menu;
    int swapFace;
} s_p;

void ico_pointer_move(float nx, float ny)
{
    s_p.valid = 1;
    s_p.x = ico_clamp01f(nx);
    s_p.y = ico_clamp01f(ny);
    s_p.moved = 1;
    s_p.activity = 1;
}

void ico_pointer_leave(void)
{
    s_p.valid = 0;
    s_p.moved = 0;
}

void ico_pointer_button(int down)
{
    if (down) {
        s_p.clicks++;
    }
    s_p.activity = 1;
}

void ico_pointer_drop_clicks(void)
{
    s_p.clicks = 0;
}

void ico_pointer_other_button(void)
{
    s_p.activity = 1;
}

void ico_pointer_wheel(float steps)
{
    s_p.wheel += steps;
    if (steps != 0.0f) {
        s_p.activity = 1;
    }
}

int ico_pointer_take(IcoPointerTick *t)
{
    IcoPointerTick out;
    /* whole notches toward zero; the fraction stays for the next take */
    const int notches = (int)s_p.wheel;

    out.valid = s_p.valid;
    out.x = s_p.x;
    out.y = s_p.y;
    out.moved = s_p.valid && s_p.moved;
    out.clicks = s_p.clicks;
    out.wheel = notches;
    out.activity = s_p.activity;
    s_p.wheel -= (float)notches;
    s_p.moved = 0;
    s_p.clicks = 0;
    s_p.activity = 0;
    if (t) {
        *t = out;
    }
    return out.activity;
}

void ico_pointer_set_menu(int on)
{
    s_p.menu = on != 0;
}

static IcoPointerRowProbe s_rowProbe;

void ico_pointer_set_row_probe(IcoPointerRowProbe probe)
{
    s_rowProbe = probe;
}

int ico_pointer_row_at(float nx, float ny, int *layout, int *row)
{
    int l = -1, r = -1;

    if (s_rowProbe == NULL || !s_rowProbe(nx, ny, &l, &r)) {
        return 0;
    }
    if (layout != NULL) {
        *layout = l;
    }
    if (row != NULL) {
        *row = r;
    }
    return 1;
}

int ico_pointer_menu(void)
{
    return s_p.menu;
}

void ico_pointer_set_swap_face(int on)
{
    s_p.swapFace = on != 0;
}

int ico_pointer_swap_face(void)
{
    return s_p.swapFace;
}

void ico_pointer_reset(void)
{
    memset(&s_p, 0, sizeof(s_p));
}

/* the touch screen's fingers that went down (pointer.h
   ico_pointer_touch_down); never reset, so a reader compares counts */
static unsigned s_touchDowns;

void ico_pointer_touch_down(void)
{
    s_touchDowns++;
}

unsigned ico_pointer_touch_downs(void)
{
    return s_touchDowns;
}
