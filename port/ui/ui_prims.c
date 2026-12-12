/*
 * port/ui/ui_prims.c
 *
 * Flat shapes on the presentation overlay (ui_prims.h), moved out of the
 * touch overlay's drawing (touch_ui.c) so the start-up screen draws its
 * symbol with the same ones.
 */
#include "ui_prims.h"

#include <math.h>

void ui_prims_tables(UiPrims *p)
{
    if (!p->tables) {
        for (int i = 0; i <= UI_PRIMS_SEGMENTS; i++) {
            const float a = 6.28318531f * (float)i / (float)UI_PRIMS_SEGMENTS;
            p->cosT[i] = cosf(a);
            p->sinT[i] = sinf(a);
        }
        p->tables = 1;
    }
}

void ui_prims_begin(UiPrims *p, float kx, float ky, float maxX16, float maxY16)
{
    ui_prims_tables(p);
    p->n = 0;
    p->kx = kx;
    p->ky = ky;
    p->maxX = maxX16;
    p->maxY = maxY16;
    p->opacity = 1.0f;
    p->alpha = 1.0f;
}

void ui_prims_flush(UiPrims *p)
{
    if (p->n > 0) {
        rd_overlay_prims(RD_PRIM_TRIANGLES, p->v, p->n, (RdTex){0}, RD_BLEND_LERP_AS);
        p->n = 0;
    }
}

int32_t ui_prims_fix16(float px, float max16)
{
    float f = px * 16.0f;

    f = f < 0.0f ? 0.0f : f > max16 ? max16 : f;
    return (int32_t)lrintf(f);
}

/* one vertex at (x, y); rgba in GS units, the alpha before the opacity */
static void vtx(UiPrims *p, float x, float y, const uint8_t rgba[4])
{
    RdScreenVtx *v = &p->v[p->n++];
    float a = (float)rgba[3] * p->opacity * p->alpha;

    v->x = ui_prims_fix16(x * p->kx, p->maxX);
    v->y = ui_prims_fix16(y * p->ky, p->maxY);
    v->z = 0;
    v->s = v->t = 0.0f;
    v->q = 1.0f;
    v->rgba[0] = rgba[0];
    v->rgba[1] = rgba[1];
    v->rgba[2] = rgba[2];
    v->rgba[3] = (uint8_t)(a < 0.0f ? 0.0f : a > 128.0f ? 128.0f : a + 0.5f);
}

void ui_prims_tri(UiPrims *p, float x0, float y0, float x1, float y1, float x2, float y2,
                  const uint8_t c[4])
{
    if (p->n + 3 > UI_PRIMS_BATCH) {
        ui_prims_flush(p);
    }
    vtx(p, x0, y0, c);
    vtx(p, x1, y1, c);
    vtx(p, x2, y2, c);
}

void ui_prims_quad(UiPrims *p, float x0, float y0, float x1, float y1, float x2, float y2, float x3,
                   float y3, const uint8_t c[4])
{
    ui_prims_tri(p, x0, y0, x1, y1, x2, y2, c);
    ui_prims_tri(p, x0, y0, x2, y2, x3, y3, c);
}

void ui_prims_rect(UiPrims *p, float x0, float y0, float x1, float y1, const uint8_t c[4])
{
    ui_prims_quad(p, x0, y0, x1, y0, x1, y1, x0, y1, c);
}

void ui_prims_frame(UiPrims *p, float x0, float y0, float x1, float y1, float th,
                    const uint8_t c[4])
{
    ui_prims_rect(p, x0, y0, x1, y0 + th, c);
    ui_prims_rect(p, x0, y1 - th, x1, y1, c);
    ui_prims_rect(p, x0, y0 + th, x0 + th, y1 - th, c);
    ui_prims_rect(p, x1 - th, y0 + th, x1, y1 - th, c);
}

void ui_prims_disc(UiPrims *p, float cx, float cy, float r, const uint8_t c[4])
{
    for (int i = 0; i < UI_PRIMS_SEGMENTS; i++) {
        ui_prims_tri(p, cx, cy, cx + r * p->cosT[i], cy + r * p->sinT[i], cx + r * p->cosT[i + 1],
                     cy + r * p->sinT[i + 1], c);
    }
}

void ui_prims_ring(UiPrims *p, float cx, float cy, float r, float th, const uint8_t c[4])
{
    const float r0 = r - th * 0.5f > 0.0f ? r - th * 0.5f : 0.0f, r1 = r + th * 0.5f;

    for (int i = 0; i < UI_PRIMS_SEGMENTS; i++) {
        ui_prims_quad(p, cx + r0 * p->cosT[i], cy + r0 * p->sinT[i], cx + r1 * p->cosT[i],
                      cy + r1 * p->sinT[i], cx + r1 * p->cosT[i + 1], cy + r1 * p->sinT[i + 1],
                      cx + r0 * p->cosT[i + 1], cy + r0 * p->sinT[i + 1], c);
    }
}

void ui_prims_arc(UiPrims *p, float cx, float cy, float r, float th, float a0, float a1,
                  const uint8_t c[4])
{
    const float r0 = r - th * 0.5f > 0.0f ? r - th * 0.5f : 0.0f, r1 = r + th * 0.5f;
    const float step = 6.28318531f / (float)UI_PRIMS_SEGMENTS;
    int n = (int)ceilf((a1 - a0) / step);

    if (!(a1 > a0)) {
        return;
    }
    n = n < 1 ? 1 : n;
    for (int i = 0; i < n; i++) {
        const float t0 = a0 + (a1 - a0) * (float)i / (float)n;
        const float t1 = a0 + (a1 - a0) * (float)(i + 1) / (float)n;
        const float c0 = cosf(t0), s0 = sinf(t0), c1 = cosf(t1), s1 = sinf(t1);

        ui_prims_quad(p, cx + r0 * c0, cy + r0 * s0, cx + r1 * c0, cy + r1 * s0, cx + r1 * c1,
                      cy + r1 * s1, cx + r0 * c1, cy + r0 * s1, c);
    }
}

void ui_prims_line(UiPrims *p, float x0, float y0, float x1, float y1, float th, const uint8_t c[4])
{
    const float dx = x1 - x0, dy = y1 - y0;
    const float len = sqrtf(dx * dx + dy * dy);
    float nx, ny;

    if (!(len > 0.0f)) {
        return;
    }
    nx = -dy / len * th * 0.5f;
    ny = dx / len * th * 0.5f;
    ui_prims_quad(p, x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
}
