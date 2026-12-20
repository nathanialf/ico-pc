/* start_symbol_draw.c: the start-up screen's speaker symbol drawn by the
 * renderer (start_symbol_draw.h). */
#include "start_symbol_draw.h"

#include "ui_prims.h"

/* the sound arcs' half angle, radians (about 45 degrees) */
#define ARC_HALF 0.78f

/* file statics at the end of the file's data */
static UiPrims s_p;

void start_symbol_draw(const StartRectI *box, int on, float level, uint32_t outW, uint32_t outH)
{
    const float s = (float)(box->w < box->h ? box->w : box->h);
    const float x = (float)box->x, y = (float)box->y;
    const float l = level < 0.0f ? 0.0f : level > 1.0f ? 1.0f : level;
    const uint8_t g = (uint8_t)(l * 128.0f + 0.5f);
    const uint8_t c[4] = {g, g, g, 0x80};
    static const uint8_t k_black[4] = {0, 0, 0, 0x80};

    if (!(s > 0.0f)) {
        return;
    }
    ui_prims_begin(&s_p, 1.0f, 1.0f, (float)outW * 16.0f, (float)outH * 16.0f);
    /* the body and the cone */
    ui_prims_rect(&s_p, x + 0.10f * s, y + 0.36f * s, x + 0.30f * s, y + 0.64f * s, c);
    ui_prims_quad(&s_p, x + 0.30f * s, y + 0.36f * s, x + 0.52f * s, y + 0.14f * s, x + 0.52f * s,
                  y + 0.86f * s, x + 0.30f * s, y + 0.64f * s, c);
    if (on) {
        ui_prims_arc(&s_p, x + 0.52f * s, y + 0.50f * s, 0.17f * s, 0.07f * s, -ARC_HALF, ARC_HALF,
                     c);
        ui_prims_arc(&s_p, x + 0.52f * s, y + 0.50f * s, 0.32f * s, 0.07f * s, -ARC_HALF, ARC_HALF,
                     c);
    } else {
        ui_prims_line(&s_p, x + 0.12f * s, y + 0.12f * s, x + 0.88f * s, y + 0.88f * s, 0.20f * s,
                      k_black);
        ui_prims_line(&s_p, x + 0.12f * s, y + 0.12f * s, x + 0.88f * s, y + 0.88f * s, 0.08f * s,
                      c);
    }
    ui_prims_flush(&s_p);
}

void start_volume_draw(const StartRectI *box, int level, float brightness, uint32_t outW,
                       uint32_t outH)
{
    const float l = brightness < 0.0f ? 0.0f : brightness > 1.0f ? 1.0f : brightness;
    const uint8_t g = (uint8_t)(l * 128.0f + 0.5f);
    const uint8_t c[4] = {g, g, g, 0x80};
    StartRect list[START_VOLUME_RECTS_MAX];
    int i, n;

    n = start_volume_rects(box, level, list, START_VOLUME_RECTS_MAX);
    if (n <= 0) {
        return;
    }
    ui_prims_begin(&s_p, 1.0f, 1.0f, (float)outW * 16.0f, (float)outH * 16.0f);
    for (i = 0; i < n; i++) {
        const StartRectI r = list[i].r;

        ui_prims_rect(&s_p, (float)r.x, (float)r.y, (float)(r.x + r.w), (float)(r.y + r.h), c);
    }
    ui_prims_flush(&s_p);
}
