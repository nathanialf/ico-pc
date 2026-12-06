/*
 * port/render/rd_hold_diff.c
 *
 * The paused scene's hold: what its self-test's two pictures differ in
 * (rd_hold.h "the self-test's difference"; docs/port/RENDER.md "The paused
 * scene's hold").  Read only when the first held picture and the same
 * picture in full are not the same bytes, so an equal self-test costs
 * nothing more than its compare.
 *
 *   rd__hold_diff        the two RGBA8 pictures: bytes and pixels apart, per
 *                        channel the bytes apart and the largest difference,
 *                        the box around them, the pixels apart inside the
 *                        4:3 centre (where the pause menu and the original
 *                        picture are) and beside it (the extended sides), and
 *                        the first differing pixels with both values (pure)
 *   rd__hold_diff_text   those as the failure line's words
 *   rd__hold_diff_write  three small PNGs beside the log: the held picture,
 *                        the full one (each a 4x box downscale, RGB) and the
 *                        difference (white where a 4x4 block's largest
 *                        channel difference is, scaled up so one step shows)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_hold.h"

void rd__hold_diff(const uint8_t *a, const uint8_t *b, uint32_t w, uint32_t h, RdHoldDiff *d)
{
    memset(d, 0, sizeof(*d));
    d->x0 = w;
    d->y0 = h;
    /* the 4:3 centre of a wider picture (all of it when not wider) */
    const uint32_t cw = (uint32_t)(((uint64_t)h * 4u) / 3u);
    const uint32_t cx0 = cw < w ? (w - cw) / 2u : 0u, cx1 = cw < w ? cx0 + cw : w;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *pa = a + (size_t)y * w * 4u, *pb = b + (size_t)y * w * 4u;
        if (memcmp(pa, pb, (size_t)w * 4u) == 0) {
            continue;
        }
        for (uint32_t x = 0; x < w; x++) {
            const uint8_t *qa = pa + (size_t)x * 4u, *qb = pb + (size_t)x * 4u;
            if (memcmp(qa, qb, 4) == 0) {
                continue;
            }
            for (int c = 0; c < 4; c++) {
                const int dd = qa[c] > qb[c] ? qa[c] - qb[c] : qb[c] - qa[c];
                if (dd) {
                    d->chan[c]++;
                    d->bytes++;
                    if ((uint8_t)dd > d->maxd[c]) {
                        d->maxd[c] = (uint8_t)dd;
                    }
                }
            }
            d->pixels++;
            if (x >= cx0 && x < cx1) {
                d->centre++;
            } else {
                d->sides++;
            }
            d->x0 = x < d->x0 ? x : d->x0;
            d->y0 = y < d->y0 ? y : d->y0;
            d->x1 = x > d->x1 ? x : d->x1;
            d->y1 = y > d->y1 ? y : d->y1;
            if (d->firstN < RD_HOLD_DIFF_FIRST) {
                d->first[d->firstN].x = x;
                d->first[d->firstN].y = y;
                memcpy(d->first[d->firstN].a, qa, 4);
                memcpy(d->first[d->firstN].b, qb, 4);
                d->firstN++;
            }
        }
    }
    if (d->pixels == 0) {
        d->x0 = d->y0 = 0;
    }
}

size_t rd__hold_diff_text(const RdHoldDiff *d, char *out, size_t cap)
{
    if (!cap) {
        return 0;
    }
    size_t n = 0;
    int k = snprintf(out, cap,
                     "%llu pixels apart; bytes apart R %llu, G %llu, B %llu, A %llu; the largest "
                     "difference R %u, G %u, B %u, A %u; the box %u,%u to %u,%u; %llu of them in "
                     "the 4:3 centre, %llu beside it; the first:",
                     (unsigned long long)d->pixels, (unsigned long long)d->chan[0],
                     (unsigned long long)d->chan[1], (unsigned long long)d->chan[2],
                     (unsigned long long)d->chan[3], d->maxd[0], d->maxd[1], d->maxd[2], d->maxd[3],
                     d->x0, d->y0, d->x1, d->y1, (unsigned long long)d->centre,
                     (unsigned long long)d->sides);
    n = k < 0 ? 0u : (size_t)k < cap ? (size_t)k : cap - 1u;
    for (uint32_t i = 0; i < d->firstN && n + 1u < cap; i++) {
        const uint8_t *qa = d->first[i].a, *qb = d->first[i].b;
        k = snprintf(out + n, cap - n, "%s %u,%u held %02x%02x%02x%02x full %02x%02x%02x%02x",
                     i ? ";" : "", d->first[i].x, d->first[i].y, qa[0], qa[1], qa[2], qa[3], qb[0],
                     qb[1], qb[2], qb[3]);
        n = k < 0 ? n : n + (size_t)k < cap ? n + (size_t)k : cap - 1u;
    }
    return n;
}

/* a 4x box downscale of an RGBA8 picture (dw x dh), or of the difference */
static void down4(const uint8_t *a, const uint8_t *b, uint32_t w, uint32_t h, uint8_t *o,
                  uint32_t dw, uint32_t dh)
{
    for (uint32_t y = 0; y < dh; y++) {
        for (uint32_t x = 0; x < dw; x++) {
            uint32_t sum[4] = {0, 0, 0, 0}, most = 0, cnt = 0;
            for (uint32_t j = 0; j < 4u && y * 4u + j < h; j++) {
                for (uint32_t i = 0; i < 4u && x * 4u + i < w; i++) {
                    const size_t at = ((size_t)(y * 4u + j) * w + x * 4u + i) * 4u;
                    for (int c = 0; c < 4; c++) {
                        sum[c] += a[at + c];
                        if (b) {
                            const uint32_t dd = a[at + c] > b[at + c] ? a[at + c] - b[at + c]
                                                                      : b[at + c] - a[at + c];
                            most = dd > most ? dd : most;
                        }
                    }
                    cnt++;
                }
            }
            uint8_t *q = o + ((size_t)y * dw + x) * 4u;
            if (b) {
                /* one step shows: 0 black, 1 a grey of 64, 4 and more white */
                const uint32_t v = most == 0 ? 0u : most >= 4u ? 255u : 64u * most;
                q[0] = q[1] = q[2] = (uint8_t)v;
            } else {
                for (int c = 0; c < 3; c++) {
                    q[c] = (uint8_t)(cnt ? sum[c] / cnt : 0u);
                }
            }
            q[3] = 255;
        }
    }
}

bool rd__hold_diff_write(const char *dir, const char *name, const uint8_t *a, const uint8_t *b,
                         uint32_t w, uint32_t h, char *files, size_t cap)
{
    if (cap) {
        files[0] = 0;
    }
    if (!dir || !dir[0] || !w || !h) {
        return false;
    }
    const uint32_t dw = (w + 3u) / 4u, dh = (h + 3u) / 4u;
    uint8_t *o = malloc((size_t)dw * dh * 4u);
    if (!o) {
        return false;
    }
    static const char *const kWhat[3] = {"held", "full", "diff"};
    bool ok = true;
    size_t n = 0;
    for (int k = 0; k < 3 && ok; k++) {
        down4(k == 1 ? b : a, k == 2 ? b : NULL, w, h, o, dw, dh);
        char path[1200];
        const int pn =
            snprintf(path, sizeof(path), "%s/hold-selftest-%s-%s.png", dir, name, kWhat[k]);
        ok = pn > 0 && (size_t)pn < sizeof(path) && rd_write_png(path, o, dw, dh, dw * 4u, 0);
        if (ok && n + 1u < cap) {
            const int fn = snprintf(files + n, cap - n, "%shold-selftest-%s-%s.png", k ? ", " : "",
                                    name, kWhat[k]);
            n = fn < 0 ? n : n + (size_t)fn < cap ? n + (size_t)fn : cap - 1u;
        }
    }
    free(o);
    return ok;
}
