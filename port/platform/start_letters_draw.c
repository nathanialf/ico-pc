/* start_letters_draw.c: the title letters drawn on the CPU into the
 * start-up screen's picture (start_letters.h, step 6), and the picture's
 * cache file's bytes.  No disc, no device: the tests draw synthetic
 * letters. */
#include "start_letters.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "start_screen.h" /* start_screen_layout: the centre box's shape */
#include "ui_internal.h"  /* ui__raster_polys: port/ui's coverage rasteriser */
#include "xxh3.h"         /* the cache's pixel hash */

/* a pixel with coverage but whose centre no triangle holds (an edge pixel)
   takes the colour of a triangle this near, in pixels */
#define DRAW_EDGE_REACH 1.5f
/* a placed vertex nearer the camera than this is not divided by its depth */
#define DRAW_NEAR 1e-3

static void say(char *why, size_t size, const char *fmt, ...)
{
    va_list ap;

    if (why == NULL || size == 0) {
        return;
    }
    va_start(ap, fmt);
    vsnprintf(why, size, fmt, ap);
    va_end(ap);
}

void start_letters_size(double spanW, double spanH, uint32_t *w, uint32_t *h)
{
    StartLayout L;
    double k, pw, ph;

    if (!(spanW > 0.0)) {
        spanW = 1.0;
    }
    if (!(spanH > 0.0)) {
        spanH = 1.0;
    }
    pw = spanW * (1.0 + 2.0 * START_LETTERS_PAD);
    ph = spanH * (1.0 + 2.0 * START_LETTERS_PAD);
    start_screen_layout(START_LETTERS_REF_W, START_LETTERS_REF_H, NULL, &L);
    k = (double)L.centre.w / pw;
    if ((double)L.centre.h / ph < k) {
        k = (double)L.centre.h / ph;
    }
    if (pw * k > START_LETTERS_MAX_W) {
        k = START_LETTERS_MAX_W / pw;
    }
    if (ph * k > START_LETTERS_MAX_H) {
        k = START_LETTERS_MAX_H / ph;
    }
    *w = (uint32_t)fmax(1.0, floor(pw * k + 0.5));
    *h = (uint32_t)fmax(1.0, floor(ph * k + 0.5));
}

/* the title's view of a placed vertex (start_letters.h, the view): the
   projection x / z, y / z of its view-space position; an unplaced model
   (the tests) its own x and y */
static void view(const LettersVert *v, const LettersPlace *p, double *x, double *y)
{
    double wx = v->x, wy = v->y, wz;

    if (p != NULL && p->found) {
        wx = p->pos[0] + p->scale[0] * v->x;
        wy = p->pos[1] + p->scale[1] * v->y;
        wz = p->pos[2] + p->scale[2] * v->z;
        if (wz > DRAW_NEAR) {
            wx /= wz;
            wy /= wz;
        }
    }
    *x = wx;
    *y = wy;
}

/* the image's texel at (u, v), bilinear, the GS's repeat; rgb out */
static void sample(const LettersImage *im, float u, float v, float out[3])
{
    const float fx = u * (float)im->w - 0.5f, fy = v * (float)im->h - 0.5f;
    const float x0f = floorf(fx), y0f = floorf(fy);
    const float ax = fx - x0f, ay = fy - y0f;
    long x0 = (long)x0f % (long)im->w, y0 = (long)y0f % (long)im->h;
    long x1, y1;
    int c;

    if (x0 < 0) {
        x0 += (long)im->w;
    }
    if (y0 < 0) {
        y0 += (long)im->h;
    }
    x1 = (x0 + 1) % (long)im->w;
    y1 = (y0 + 1) % (long)im->h;
    for (c = 0; c < 3; c++) {
        const float a = im->rgba[((size_t)y0 * im->w + (size_t)x0) * 4 + (size_t)c];
        const float b = im->rgba[((size_t)y0 * im->w + (size_t)x1) * 4 + (size_t)c];
        const float d = im->rgba[((size_t)y1 * im->w + (size_t)x0) * 4 + (size_t)c];
        const float e = im->rgba[((size_t)y1 * im->w + (size_t)x1) * 4 + (size_t)c];

        out[c] = (a * (1 - ax) + b * ax) * (1 - ay) + (d * (1 - ax) + e * ax) * ay;
    }
}

typedef struct Tri {
    float x[3], y[3];
    const LettersVert *v[3];
    const LettersImage *im; /* NULL: untextured */
} Tri;

/* the colour at barycentric weights w of t (the GS's modulate: the texel
   times the vertex colour over 128; untextured: the vertex colour) */
static void shade(const Tri *t, const float w[3], float out[3])
{
    float rgb[3], tex[3];
    int c;

    for (c = 0; c < 3; c++) {
        rgb[c] = w[0] * t->v[0]->rgb[c] + w[1] * t->v[1]->rgb[c] + w[2] * t->v[2]->rgb[c];
    }
    if (t->im != NULL) {
        const float u = w[0] * t->v[0]->u + w[1] * t->v[1]->u + w[2] * t->v[2]->u;
        const float v = w[0] * t->v[0]->v + w[1] * t->v[1]->v + w[2] * t->v[2]->v;

        sample(t->im, u, v, tex);
        for (c = 0; c < 3; c++) {
            out[c] = fminf(255.0f, tex[c] * rgb[c] / 128.0f);
        }
    } else {
        for (c = 0; c < 3; c++) {
            out[c] = fminf(255.0f, rgb[c]);
        }
    }
}

/* the barycentric weights of (px, py) in t; clamp: onto the triangle */
static int bary(const Tri *t, float px, float py, int clamp, float w[3])
{
    const float d =
        (t->y[1] - t->y[2]) * (t->x[0] - t->x[2]) + (t->x[2] - t->x[1]) * (t->y[0] - t->y[2]);
    float s;

    if (fabsf(d) < 1e-12f) {
        return 0;
    }
    w[0] = ((t->y[1] - t->y[2]) * (px - t->x[2]) + (t->x[2] - t->x[1]) * (py - t->y[2])) / d;
    w[1] = ((t->y[2] - t->y[0]) * (px - t->x[2]) + (t->x[0] - t->x[2]) * (py - t->y[2])) / d;
    w[2] = 1.0f - w[0] - w[1];
    if (!clamp) {
        return w[0] >= 0.0f && w[1] >= 0.0f && w[2] >= 0.0f;
    }
    w[0] = fmaxf(w[0], 0.0f);
    w[1] = fmaxf(w[1], 0.0f);
    w[2] = fmaxf(w[2], 0.0f);
    s = w[0] + w[1] + w[2];
    if (!(s > 0.0f)) {
        return 0;
    }
    w[0] /= s;
    w[1] /= s;
    w[2] /= s;
    return 1;
}

/* each pixel of t's box (grown by reach) that has no colour yet and is
   inside t (or, with clamp, has coverage) gets t's colour there */
static void fill(const Tri *t, uint32_t W, uint32_t H, float reach, int clamp, const uint8_t *cov,
                 float *col, uint8_t *has)
{
    float x0 = fminf(t->x[0], fminf(t->x[1], t->x[2])) - reach;
    float x1 = fmaxf(t->x[0], fmaxf(t->x[1], t->x[2])) + reach;
    float y0 = fminf(t->y[0], fminf(t->y[1], t->y[2])) - reach;
    float y1 = fmaxf(t->y[0], fmaxf(t->y[1], t->y[2])) + reach;
    long ix0 = (long)floorf(x0), ix1 = (long)ceilf(x1), iy0 = (long)floorf(y0),
         iy1 = (long)ceilf(y1);
    long x, y;

    ix0 = ix0 < 0 ? 0 : ix0;
    iy0 = iy0 < 0 ? 0 : iy0;
    ix1 = ix1 >= (long)W ? (long)W - 1 : ix1;
    iy1 = iy1 >= (long)H ? (long)H - 1 : iy1;
    for (y = iy0; y <= iy1; y++) {
        for (x = ix0; x <= ix1; x++) {
            const size_t i = (size_t)y * W + (size_t)x;
            float w[3];

            if (clamp && (has[i] || cov[i] == 0)) {
                continue;
            }
            if (!bary(t, (float)x + 0.5f, (float)y + 0.5f, clamp, w)) {
                continue;
            }
            shade(t, w, &col[i * 3]);
            has[i] = 1;
        }
    }
}

uint8_t *start_letters_draw(const LettersMesh *meshes, const LettersPlace *places,
                            const LettersImage (*images)[START_LETTERS_MAX_TEX], int n, uint32_t *w,
                            uint32_t *h, uint32_t *coverage, char *why, size_t whySize)
{
    double minX = 1e300, minY = 1e300, maxX = -1e300, maxY = -1e300, k, ox, oy;
    uint32_t W, H, tris = 0, i, covered = 0;
    Tri *t = NULL;
    float *xy = NULL, *col = NULL;
    int *counts = NULL;
    uint8_t *cov = NULL, *has = NULL, *out = NULL;
    int m, np = 0;

    for (m = 0; m < n; m++) {
        for (i = 0; i < meshes[m].nTris * 3u; i++) {
            double x, y;

            view(&meshes[m].verts[i], &places[m], &x, &y);
            minX = fmin(minX, x);
            maxX = fmax(maxX, x);
            minY = fmin(minY, y);
            maxY = fmax(maxY, y);
        }
        tris += meshes[m].nTris;
    }
    if (tris == 0 || !(maxX > minX) || !(maxY > minY)) {
        say(why, whySize, "no triangle in view");
        return NULL;
    }
    start_letters_size(maxX - minX, maxY - minY, &W, &H);
    /* the span padded on each side, scaled to the picture */
    k = fmin((double)W / ((maxX - minX) * (1.0 + 2.0 * START_LETTERS_PAD)),
             (double)H / ((maxY - minY) * (1.0 + 2.0 * START_LETTERS_PAD)));
    ox = ((double)W - (maxX - minX) * k) * 0.5 - minX * k;
    oy = ((double)H - (maxY - minY) * k) * 0.5 - minY * k;
    t = malloc(sizeof(*t) * tris);
    xy = malloc(sizeof(*xy) * tris * 6u);
    counts = malloc(sizeof(*counts) * tris);
    cov = malloc((size_t)W * H);
    has = calloc((size_t)W * H, 1);
    col = calloc((size_t)W * H * 3u, sizeof(*col));
    out = malloc((size_t)W * H * 4u);
    if (t == NULL || xy == NULL || counts == NULL || cov == NULL || has == NULL || col == NULL ||
        out == NULL) {
        say(why, whySize, "no memory for a %ux%u picture", (unsigned)W, (unsigned)H);
        free(out);
        out = NULL;
        goto done;
    }
    for (m = 0; m < n; m++) {
        for (i = 0; i < meshes[m].nTris; i++) {
            Tri *d = &t[np];
            double area;
            int c;

            for (c = 0; c < 3; c++) {
                double x, y;

                d->v[c] = &meshes[m].verts[i * 3u + (uint32_t)c];
                view(d->v[c], &places[m], &x, &y);
                d->x[c] = (float)fmin(fmax(x * k + ox, 0.0), (double)W);
                d->y[c] = (float)fmin(fmax(y * k + oy, 0.0), (double)H);
            }
            area = ((double)d->x[1] - d->x[0]) * ((double)d->y[2] - d->y[0]) -
                   ((double)d->x[2] - d->x[0]) * ((double)d->y[1] - d->y[0]);
            if (fabs(area) < 1e-9) {
                continue; /* a degenerate triangle draws nothing */
            }
            d->im = NULL;
            if (images != NULL && d->v[0]->tex >= 0 && d->v[0]->tex < START_LETTERS_MAX_TEX &&
                images[m][d->v[0]->tex].rgba != NULL && images[m][d->v[0]->tex].w > 0 &&
                images[m][d->v[0]->tex].h > 0) {
                d->im = &images[m][d->v[0]->tex];
            }
            /* one winding for every triangle, so overlaps unite under the
               rasteriser's summed signed area */
            for (c = 0; c < 3; c++) {
                const int s = area < 0 ? 2 - c : c;

                xy[np * 6 + c * 2] = d->x[s];
                xy[np * 6 + c * 2 + 1] = d->y[s];
            }
            counts[np] = 3;
            np++;
        }
    }
    if (np == 0 || ui__raster_polys(cov, (int)W, (int)H, (int)W, xy, counts, np) != 0) {
        say(why, whySize, np == 0 ? "every triangle is degenerate" : "the rasteriser refused");
        free(out);
        out = NULL;
        goto done;
    }
    /* the colours: later triangles over earlier ones at the pixels' centres,
       then the edge pixels from the nearest triangle */
    for (i = 0; i < (uint32_t)np; i++) {
        fill(&t[i], W, H, 0.0f, 0, cov, col, has);
    }
    for (i = 0; i < (uint32_t)np; i++) {
        fill(&t[i], W, H, DRAW_EDGE_REACH, 1, cov, col, has);
    }
    for (i = 0; i < W * H; i++) {
        const float *c = &col[i * 3u];
        const float peak = fmaxf(c[0], fmaxf(c[1], c[2]));
        uint8_t *o = &out[i * 4u];

        if (cov[i] == 0 || !has[i] || peak < 0.5f) {
            memset(o, 0, 4);
            continue;
        }
        covered++;
        /* additive on black: the colour c times the coverage; as straight
           alpha, alpha = coverage * peak, colour = c / peak */
        o[0] = (uint8_t)fminf(255.0f, c[0] * 255.0f / peak + 0.5f);
        o[1] = (uint8_t)fminf(255.0f, c[1] * 255.0f / peak + 0.5f);
        o[2] = (uint8_t)fminf(255.0f, c[2] * 255.0f / peak + 0.5f);
        o[3] = (uint8_t)fminf(255.0f, (float)cov[i] * peak / 255.0f + 0.5f);
    }
    if (covered == 0) {
        say(why, whySize, "the letters drew no pixel");
        free(out);
        out = NULL;
        goto done;
    }
    *w = W;
    *h = H;
    if (coverage != NULL) {
        *coverage = covered;
    }
done:
    free(t);
    free(xy);
    free(counts);
    free(cov);
    free(has);
    free(col);
    if (out == NULL && why != NULL && why[0] == '\0') {
        say(why, whySize, "not drawn");
    }
    return out;
}

/* --- the cache file ----------------------------------------------------------- */

#define CACHE_ID_BYTES 24u
#define CACHE_AT_VERSION 8
#define CACHE_AT_RULE 12
#define CACHE_AT_ID 16
#define CACHE_AT_W 40
#define CACHE_AT_H 44
#define CACHE_AT_HASH 48

uint32_t start_letters_size_rule(void)
{
    /* the size rule's constants, so a picture sized by another rule is
       another key */
    const uint32_t k[4] = {START_LETTERS_REF_W, START_LETTERS_REF_H, START_LETTERS_MAX_W,
                           START_LETTERS_MAX_H};
    const double pad = START_LETTERS_PAD;
    uint8_t b[sizeof(k) + sizeof(pad)];

    memcpy(b, k, sizeof(k));
    memcpy(b + sizeof(k), &pad, sizeof(pad));
    return (uint32_t)xxh3_64(b, sizeof(b));
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

uint8_t *start_letters_cache_encode(const char *discId, uint32_t w, uint32_t h, const uint8_t *rgba,
                                    size_t *n)
{
    const size_t px = (size_t)w * h * 4u;
    uint8_t *b;
    uint64_t hash;

    if (discId == NULL || rgba == NULL || w == 0 || h == 0 || w > START_LETTERS_MAX_W ||
        h > START_LETTERS_MAX_H) {
        return NULL;
    }
    b = calloc(START_LETTERS_CACHE_HEAD + px, 1);
    if (b == NULL) {
        return NULL;
    }
    memcpy(b, START_LETTERS_CACHE_MAGIC, 8);
    put32(b + CACHE_AT_VERSION, START_LETTERS_VERSION);
    put32(b + CACHE_AT_RULE, start_letters_size_rule());
    snprintf((char *)b + CACHE_AT_ID, CACHE_ID_BYTES, "%s", discId);
    put32(b + CACHE_AT_W, w);
    put32(b + CACHE_AT_H, h);
    hash = xxh3_64(rgba, px);
    put32(b + CACHE_AT_HASH, (uint32_t)hash);
    put32(b + CACHE_AT_HASH + 4, (uint32_t)(hash >> 32));
    memcpy(b + START_LETTERS_CACHE_HEAD, rgba, px);
    *n = START_LETTERS_CACHE_HEAD + px;
    return b;
}

int start_letters_cache_decode(const uint8_t *buf, size_t n, const char *discId, uint32_t wantW,
                               uint32_t wantH, uint32_t *w, uint32_t *h, const uint8_t **rgba,
                               char *why, size_t whySize)
{
    char id[CACHE_ID_BYTES + 1];
    uint32_t fw, fh;
    uint64_t hash;

    if (buf == NULL || n < START_LETTERS_CACHE_HEAD || memcmp(buf, START_LETTERS_CACHE_MAGIC, 8)) {
        say(why, whySize, "damaged (no header)");
        return -1;
    }
    if (get32(buf + CACHE_AT_VERSION) != START_LETTERS_VERSION) {
        say(why, whySize, "another version's picture (%u, this one draws %u)",
            (unsigned)get32(buf + CACHE_AT_VERSION), (unsigned)START_LETTERS_VERSION);
        return -1;
    }
    if (get32(buf + CACHE_AT_RULE) != start_letters_size_rule()) {
        say(why, whySize, "another size (made by another size rule)");
        return -1;
    }
    memcpy(id, buf + CACHE_AT_ID, CACHE_ID_BYTES);
    id[CACHE_ID_BYTES] = '\0';
    if (discId == NULL || strcmp(id, discId) != 0) {
        say(why, whySize, "another disc's picture (%s)", id);
        return -1;
    }
    fw = get32(buf + CACHE_AT_W);
    fh = get32(buf + CACHE_AT_H);
    if (fw == 0 || fh == 0 || fw > START_LETTERS_MAX_W || fh > START_LETTERS_MAX_H ||
        n != START_LETTERS_CACHE_HEAD + (size_t)fw * fh * 4u) {
        say(why, whySize, "damaged (%ux%u in %zu bytes)", (unsigned)fw, (unsigned)fh, n);
        return -1;
    }
    if ((wantW != 0 && fw != wantW) || (wantH != 0 && fh != wantH)) {
        say(why, whySize, "another size (%ux%u)", (unsigned)fw, (unsigned)fh);
        return -1;
    }
    hash = xxh3_64(buf + START_LETTERS_CACHE_HEAD, (size_t)fw * fh * 4u);
    if (get32(buf + CACHE_AT_HASH) != (uint32_t)hash ||
        get32(buf + CACHE_AT_HASH + 4) != (uint32_t)(hash >> 32)) {
        say(why, whySize, "damaged (its pixels do not match their hash)");
        return -1;
    }
    *w = fw;
    *h = fh;
    *rgba = buf + START_LETTERS_CACHE_HEAD;
    return 0;
}

int start_letters_cache_path(char *out, size_t size, const char *dir, const char *discId)
{
    int r;

    if (out == NULL || size == 0 || dir == NULL || dir[0] == '\0' || discId == NULL) {
        return -1;
    }
#ifdef _WIN32
    r = snprintf(out, size, "%s\\icon\\letters-%s.bin", dir, discId);
#else
    r = snprintf(out, size, "%s/icon/letters-%s.bin", dir, discId);
#endif
    return r < 0 || (size_t)r >= size ? -1 : 0;
}
