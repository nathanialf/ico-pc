/* rd_check_apart.c: how far apart a failed self-test's two pictures are
 * (rd_check_apart.h). */
#include "rd_check_apart.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void rd_check_apart(const uint8_t *got, const uint8_t *want, uint32_t w, uint32_t h,
                    RdCheckApart *out)
{
    memset(out, 0, sizeof(*out));
    const size_t n = (size_t)w * h;
    for (size_t i = 0; i < n; i++) {
        const uint8_t *x = got + i * 4u, *y = want + i * 4u;
        if (memcmp(x, y, 4) == 0) {
            continue;
        }
        out->texels++;
        for (int c = 0; c < 4; c++) {
            const uint32_t d = x[c] > y[c] ? (uint32_t)(x[c] - y[c]) : (uint32_t)(y[c] - x[c]);
            if (d == 0u) {
                continue;
            }
            out->channel[c]++;
            out->level[d == 1u ? 0 : d == 2u ? 1 : d <= 8u ? 2 : 3]++;
            out->largest = d > out->largest ? d : out->largest;
        }
    }
}

double rd_check_lerp(uint8_t cs, uint8_t as, uint8_t cd, double *fromTie)
{
    const double v = ((double)cs - (double)cd) * (double)as / 128.0 + (double)cd;
    if (fromTie) {
        *fromTie = fabs(v - floor(v) - 0.5);
    }
    return v;
}

static void put(char *out, size_t cap, size_t *at, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    const int n = *at < cap ? vsnprintf(out + *at, cap - *at, fmt, ap) : -1;
    va_end(ap);
    if (n > 0) {
        *at = *at + (size_t)n < cap ? *at + (size_t)n : cap - 1u;
    }
}

size_t rd_check_apart_text(const uint8_t *got, const uint8_t *want, const uint8_t *src,
                           const uint8_t dst[4], uint32_t w, uint32_t h, uint32_t x0, uint32_t x1,
                           RdCheckApart *a, char *out, size_t cap)
{
    if (cap == 0u) {
        return 0;
    }
    out[0] = '\0';
    rd_check_apart(got, want, w, h, a);
    size_t at = 0;
    put(out, cap, &at,
        "%llu texels, at most %u level%s; channels R %llu G %llu B %llu A %llu; by 1 level %llu, "
        "by 2 %llu, by 3 to 8 %llu, by more %llu",
        (unsigned long long)a->texels, a->largest, a->largest == 1u ? "" : "s",
        (unsigned long long)a->channel[0], (unsigned long long)a->channel[1],
        (unsigned long long)a->channel[2], (unsigned long long)a->channel[3],
        (unsigned long long)a->level[0], (unsigned long long)a->level[1],
        (unsigned long long)a->level[2], (unsigned long long)a->level[3]);
    int shown = 0;
    for (size_t i = 0; a->texels != 0u && i < (size_t)w * h; i++) {
        const uint8_t *x = got + i * 4u, *y = want + i * 4u;
        if (memcmp(x, y, 4) == 0) {
            continue;
        }
        const uint32_t px = (uint32_t)(i % w);
        const uint8_t *s = src && px >= x0 && px < x1 ? src + i * 4u : NULL;
        double v[3] = {0}, tie[3] = {0};
        for (int c = 0; s && c < 3; c++) {
            v[c] = rd_check_lerp(s[c], s[3], dst[c], &tie[c]);
            if (x[c] != y[c]) {
                a->known++;
                a->tie64 += tie[c] <= 1.0 / 64.0 ? 1u : 0u;
                a->tie8 += tie[c] <= 1.0 / 8.0 ? 1u : 0u;
            }
        }
        if (shown++ >= RD_CAP_SHOWN) {
            continue;
        }
        put(out, cap, &at, "%s (%u, %u) %02X%02X%02X%02X for %02X%02X%02X%02X",
            shown == 1 ? "; the first:" : ",", px, (uint32_t)(i / w), x[0], x[1], x[2], x[3], y[0],
            y[1], y[2], y[3]);
        if (s) {
            put(out, cap, &at, " [source %02X%02X%02X%02X, exact %.3f %.3f %.3f]", s[0], s[1], s[2],
                s[3], v[0], v[1], v[2]);
        }
    }
    if (a->known != 0u) {
        put(out, cap, &at,
            "; of the %llu colour channels apart %llu lie within 1/64 level of the middle between "
            "two levels, %llu within 1/8",
            (unsigned long long)a->known, (unsigned long long)a->tie64,
            (unsigned long long)a->tie8);
    }
    return at;
}
