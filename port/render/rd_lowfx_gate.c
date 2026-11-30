/* rd_lowfx_gate.c: the low effects' gate and the mode's decision, pure
 * (rd_lowfx.h says what each bound is and why; port/render/test/lowfx_gate.py
 * is the same rule over the fixtures' PNGs, and both run the same cases:
 * rd_lowfx and rd_lowfx_gate_py).  No renderer state: the CPU test links it. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_lowfx.h"

static uint32_t reachOf(float s)
{
    const float t = (float)RD_LOWFX_SHADOW_REACH_GS * (s > 1.0f ? s : 1.0f);
    const float c = ceilf(t - 1.0e-4f);
    return c < 1.0f ? 1u : (uint32_t)c;
}

/* floor(RD_LOWFX_SHADOW_MOVED_GS2 x sx x sy) texels, each scale at least 1
 * (lowfx_gate.py header_rule's area, the same guard against a scale printed
 * to four digits) */
static uint32_t movedOf(float sx, float sy)
{
    const float a =
        (float)RD_LOWFX_SHADOW_MOVED_GS2 * (sx > 1.0f ? sx : 1.0f) * (sy > 1.0f ? sy : 1.0f);
    const float f = floorf(a + 1.0e-4f);
    return f < 0.0f ? 0u : (uint32_t)f;
}

RdLowfxRule rd_lowfx_shadow_rule(float sx, float sy)
{
    RdLowfxRule r;
    memset(&r, 0, sizeof(r));
    r.reachX = reachOf(sx);
    r.reachY = reachOf(sy);
    r.nearLevels = RD_LOWFX_SHADOW_NEAR;
    r.relPct = RD_LOWFX_SHADOW_REL_PCT;
    r.darkPct = RD_LOWFX_SHADOW_DARK_PCT;
    r.levels = RD_LOWFX_SHADOW_LEVELS;
    r.anyPpm = RD_LOWFX_SHADOW_ANY_PPM;
    r.movedMax = movedOf(sx, sy);
    return r;
}

/* the pictures and how a pixel's change is read */
typedef struct Pics {
    const uint8_t *ref, *low, *base, *flat;
    uint32_t w, h, stride;
} Pics;

/* pixel (x, y) of pic's change: the base less the picture (a flat base's
 * colour, or none: the picture itself), RGB */
static void change(const Pics *p, const uint8_t *pic, uint32_t x, uint32_t y, int out[3])
{
    const uint8_t *q = pic + (size_t)y * p->stride + (size_t)x * 4u;
    if (p->base) {
        const uint8_t *b = p->base + (size_t)y * p->stride + (size_t)x * 4u;
        for (int c = 0; c < 3; c++) {
            out[c] = (int)b[c] - (int)q[c];
        }
    } else if (p->flat) {
        for (int c = 0; c < 3; c++) {
            out[c] = (int)p->flat[c] - (int)q[c];
        }
    } else {
        for (int c = 0; c < 3; c++) {
            out[c] = (int)q[c];
        }
    }
}

static int magOf(const int v[3])
{
    int m = 0;
    for (int c = 0; c < 3; c++) {
        const int a = v[c] < 0 ? -v[c] : v[c];
        m = a > m ? a : m;
    }
    return m;
}

static bool near3(const int a[3], const int b[3], int tol)
{
    for (int c = 0; c < 3; c++) {
        const int d = a[c] - b[c];
        if (d > tol || d < -tol) {
            return false;
        }
    }
    return true;
}

/* a pixel of pic within (rx, ry) of (x, y), the pixel itself excluded,
 * whose change is within tol of want: ring by ring outwards (Chebyshev),
 * so a match close by ends the search early */
static bool found(const Pics *p, const uint8_t *pic, uint32_t x, uint32_t y, uint32_t rx,
                  uint32_t ry, const int want[3], int tol)
{
    const uint32_t k1 = rx > ry ? rx : ry;
    int v[3];
    for (uint32_t k = 1; k <= k1; k++) {
        const int kk = (int)k;
        for (int dy = -kk; dy <= kk; dy++) {
            if ((uint32_t)(dy < 0 ? -dy : dy) > ry) {
                continue;
            }
            const int64_t yy = (int64_t)y + dy;
            if (yy < 0 || yy >= (int64_t)p->h) {
                continue;
            }
            const bool edgeRow = dy == -kk || dy == kk;
            const int lim = kk < (int)rx ? kk : (int)rx;
            for (int dx = -lim; dx <= lim; dx++) {
                /* inside the ring: its first and last columns alone */
                if (!edgeRow && dx != -kk && dx != kk) {
                    continue;
                }
                const int64_t xx = (int64_t)x + dx;
                if (xx < 0 || xx >= (int64_t)p->w) {
                    continue;
                }
                change(p, pic, (uint32_t)xx, (uint32_t)yy, v);
                if (near3(v, want, tol)) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool rd_lowfx_gate(const uint8_t *ref, const uint8_t *low, const uint8_t *base,
                   const uint8_t flat[3], uint32_t w, uint32_t h, uint32_t stride,
                   const RdLowfxRule *rule, RdLowfxGate *out)
{
    memset(out, 0, sizeof(*out));
    out->pixels = (uint64_t)w * h;
    if (!ref || !low || !rule || w == 0 || h == 0 || stride < w * 4u) {
        return false;
    }
    const Pics p = {ref, low, base, base ? NULL : flat, w, h, stride};
    out->based = base != NULL || flat != NULL;
    double dr = 0.0, dl = 0.0;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *ra = ref + (size_t)y * stride, *la = low + (size_t)y * stride;
        const uint8_t *ba = base ? base + (size_t)y * stride : NULL;
        if (out->based) {
            /* the darkness: the base less the picture, RGB, summed */
            for (uint32_t x = 0; x < w; x++) {
                for (int c = 0; c < 3; c++) {
                    const int b = ba ? ba[x * 4u + c] : flat[c];
                    dr += (double)(b - (int)ra[x * 4u + c]);
                    dl += (double)(b - (int)la[x * 4u + c]);
                }
            }
        }
        if (memcmp(ra, la, (size_t)w * 4u) == 0) {
            continue;
        }
        for (uint32_t x = 0; x < w; x++) {
            uint32_t d = 0;
            for (int c = 0; c < 3; c++) {
                const int u = ra[x * 4u + c], v = la[x * 4u + c];
                const uint32_t k = (uint32_t)(u > v ? u - v : v - u);
                d = k > d ? k : d;
            }
            if (d == 0u) {
                continue; /* RGB alike (SCENE's alpha is not seen: not judged) */
            }
            out->differ++;
            out->largest = d > out->largest ? d : out->largest;
            int cr[3], cl[3];
            change(&p, ref, x, y, cr);
            change(&p, low, x, y, cl);
            int big = magOf(cr);
            const int ml = magOf(cl);
            big = ml > big ? ml : big;
            const int tol =
                (int)rule->nearLevels + (out->based ? big * (int)rule->relPct / 100 : 0);
            if ((int)d <= tol) {
                continue;
            }
            out->searched++;
            /* the reference's change found near it in the low picture, and
               the low picture's in the reference */
            const bool a = found(&p, low, x, y, rule->reachX, rule->reachY, cr, tol);
            const bool b = a && found(&p, ref, x, y, rule->reachX, rule->reachY, cl, tol);
            if (!a || !b) {
                if (!out->moved) {
                    out->movedX = x;
                    out->movedY = y;
                }
                out->moved++;
            }
        }
    }
    out->darkRef = dr;
    out->darkLow = dl;
    bool darkOk = true;
    if (out->based) {
        const double ref1 = fabs(dr) > 1.0 ? fabs(dr) : 1.0;
        darkOk = fabs(dl - dr) <= (double)rule->darkPct / 100.0 * ref1;
    }
    out->holds = out->moved <= (uint64_t)rule->movedMax && out->largest <= rule->levels &&
                 out->differ * 1000000u <= (uint64_t)rule->anyPpm * out->pixels && darkOk;
    return true;
}

void rd_lowfx_gate_words(const RdLowfxGate *g, const RdLowfxRule *rule, char *out, size_t size)
{
    const double ppm = g->pixels ? (double)g->differ * 1.0e6 / (double)g->pixels : 0.0;
    char first[64] = "";
    if (g->moved) {
        snprintf(first, sizeof(first), ", the first at (%u,%u)", g->movedX, g->movedY);
    }
    char dark[96] = "";
    if (g->based) {
        snprintf(dark, sizeof(dark), ", darkness %.4f (%.0f against %.0f levels)",
                 g->darkRef != 0.0 ? g->darkLow / g->darkRef : 0.0, g->darkLow, g->darkRef);
    }
    snprintf(out, size,
             "%llu of %llu pixels differ (%.0f ppm), the largest by %u levels, %llu beyond their "
             "tolerance, %llu moved beyond the reach (%u x %u texels, at most %u)%s%s",
             (unsigned long long)g->differ, (unsigned long long)g->pixels, ppm, g->largest,
             (unsigned long long)g->searched, (unsigned long long)g->moved, rule->reachX,
             rule->reachY, rule->movedMax, first, dark);
}

int rd_lowfx_mode_of(const char *env, bool row, bool rc, long lost, int *by, bool *forced,
                     bool *held, bool *sabotage)
{
    *forced = *held = *sabotage = false;
    bool on = false;
    if (env != NULL && env[0] != '\0') {
        *by = RD_LOWFX_BY_ENV;
        if (strcmp(env, "1") == 0) {
            on = true;
            *forced = true;
        } else if (strcmp(env, "held") == 0) {
            on = true;
            *held = true;
        } else if (strcmp(env, "sabotage") == 0) {
            on = true;
            *held = true;
            *sabotage = true;
        }
    } else if (row) {
        *by = RD_LOWFX_BY_ROW;
        on = true;
        *held = true;
    } else if (rc) {
        *by = RD_LOWFX_BY_RC;
        on = true;
        *held = true;
    } else {
        *by = RD_LOWFX_BY_NONE;
    }
    if (on && lost > 0) {
        *by = RD_LOWFX_BY_LOST;
        on = false;
        *forced = *held = *sabotage = false;
    }
    return on ? RD_LOWFX_ON : RD_LOWFX_OFF;
}
