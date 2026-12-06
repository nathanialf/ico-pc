/* rd_png_diff.c: three pictures of one frame compared pixel by pixel (a host
 * tool: no device), for an A/B of a crack fill's form.  Its first reader,
 * the crack fill inside the reduction's A/B, was removed with that unit
 * (docs/port/RENDER_PERF_2.md, "The crack fill inside the reduction").
 *
 *   rd_png_diff TODAY.png NEW.png NONE.png
 *
 * TODAY the frame with today's crack fill, NEW with the form under test,
 * NONE with no fill.  One line:
 *   png diff: W x H, today against none T pixels (the cracks today's fill
 *   changed), new against none N, left L (today's changed, the new one's
 *   not: crack pixels left), new against today D pixels at most M levels,
 *   E of them where today's fill changed nothing (new artifacts' bound)
 * Exit 0, or 1 (unreadable, sizes differ). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h" /* RD_TEXEL_RGBA8 */
#include "texpack.h"

static unsigned char *readAll(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    unsigned char *b = NULL;
    size_t n = 0, cap = 0;
    for (;;) {
        if (n == cap) {
            cap = cap ? cap * 2u : 1u << 20;
            unsigned char *nb = (unsigned char *)realloc(b, cap);
            if (!nb) {
                free(b);
                fclose(f);
                return NULL;
            }
            b = nb;
        }
        const size_t r = fread(b + n, 1, cap - n, f);
        if (r == 0) {
            break;
        }
        n += r;
    }
    fclose(f);
    *size = n;
    return b;
}

static int load(const char *path, TexpackImage *img)
{
    size_t n = 0;
    unsigned char *b = readAll(path, &n);
    if (!b) {
        fprintf(stderr, "rd_png_diff: cannot read %s\n", path);
        return 0;
    }
    const int rc = texpack_load_png(b, n, path, img);
    free(b);
    if (rc != 0 || img->fmt != RD_TEXEL_RGBA8) {
        fprintf(stderr, "rd_png_diff: %s is not a picture it reads\n", path);
        return 0;
    }
    return 1;
}

static int same(const uint8_t *a, const uint8_t *b)
{
    return memcmp(a, b, 4) == 0;
}

int main(int argc, char **argv)
{
    if (argc != 4) {
        fprintf(stderr, "usage: rd_png_diff TODAY.png NEW.png NONE.png\n");
        return 1;
    }
    TexpackImage im[3];
    memset(im, 0, sizeof(im));
    for (int k = 0; k < 3; k++) {
        if (!load(argv[1 + k], &im[k])) {
            return 1;
        }
    }
    const uint32_t w = im[0].w, h = im[0].h;
    if (im[1].w != w || im[1].h != h || im[2].w != w || im[2].h != h) {
        fprintf(stderr, "rd_png_diff: the sizes differ\n");
        return 1;
    }
    unsigned long long t = 0, n = 0, left = 0, d = 0, e = 0;
    int maxd = 0;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *a = im[0].lv[0].data + (size_t)y * im[0].lv[0].pitch;
        const uint8_t *b = im[1].lv[0].data + (size_t)y * im[1].lv[0].pitch;
        const uint8_t *c = im[2].lv[0].data + (size_t)y * im[2].lv[0].pitch;
        for (uint32_t x = 0; x < w; x++, a += 4, b += 4, c += 4) {
            const int tc = !same(a, c), nc = !same(b, c);
            t += (unsigned long long)tc;
            n += (unsigned long long)nc;
            left += (unsigned long long)(tc && !nc);
            if (!same(a, b)) {
                d++;
                e += (unsigned long long)!tc;
                for (int ch = 0; ch < 4; ch++) {
                    const int v = abs((int)a[ch] - (int)b[ch]);
                    maxd = v > maxd ? v : maxd;
                }
            }
        }
    }
    printf("png diff: %u x %u, today against none %llu pixels, new against none %llu, left %llu, "
           "new against today %llu pixels at most %d levels, %llu of them where today's fill "
           "changed nothing\n",
           w, h, t, n, left, d, maxd, e);
    for (int k = 0; k < 3; k++) {
        texpack_free_image(&im[k]);
    }
    return 0;
}
