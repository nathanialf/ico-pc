/* start_screen_draw.c: the start-up screen drawn by the renderer
 * (start_screen_draw.h). */
#include "start_screen_draw.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "font.h" /* port/ui: the word, the title and the lines */
#include "rd.h"
#include "start_symbol_draw.h" /* the music's symbol */

#define DRAW_RECTS_MAX 8

static int32_t fix16(int px)
{
    return (int32_t)px * 16;
}

/* the grid point of an output pixel, through the overlay's own mapping
   (font.h ui_overlay_map), and its scale: pixels per grid unit */
typedef struct GridMap {
    float ax, ay, sx, sy; /* pixels of grid (0, 0); pixels per grid unit */
} GridMap;

static void grid_map(GridMap *m)
{
    float x0, y0, x1, y1;

    ui_overlay_map(0.0f, 0.0f, &x0, &y0);
    ui_overlay_map(1.0f, 1.0f, &x1, &y1);
    m->ax = x0 / 16.0f;
    m->ay = y0 / 16.0f;
    m->sx = (x1 - x0) / 16.0f;
    m->sy = (y1 - y0) / 16.0f;
    if (!(m->sx > 0.0f)) {
        m->sx = 1.0f;
    }
    if (!(m->sy > 0.0f)) {
        m->sy = 1.0f;
    }
}

static float gx_of(const GridMap *m, float px)
{
    return (px - m->ax) / m->sx;
}

static float gy_of(const GridMap *m, float py)
{
    return (py - m->ay) / m->sy;
}

/* text colour: the screen's 8-bit colour at GS scale (0x80 full) */
static void text_rgba(int colour, uint8_t out[4])
{
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = (uint8_t)((start_screen_rgb[colour][i] * 128 + 127) / 255);
    }
    out[3] = 0x80;
}

/* the picture's weight against the word at this draw (start_screen_fade,
   keyed on the picture's generation); its state at the file's end */
static double fade_weight(const StartView *v);

/* one line of text centred in box at about px pixels high (the size whose
   capitals are capFrac of px), through the line drawer when one is set */
static void draw_line(const GridMap *m, const StartRectI *box, int px, const char *text, int colour,
                      int index);

/* --- the picture ----------------------------------------------------------- */

/* file statics at the end of the file's data */
static struct {
    RdTex tex;
    uint32_t w, h, generation;
    int have;
} s_pic;

static StartLineDrawFn s_lineFn;
static void *s_lineUser;
static StartRect s_last[DRAW_RECTS_MAX];
static int s_lastN, s_lastPicture;

void start_screen_draw_prepare(void)
{
    uint32_t gen = 0;
    const StartPicture *p = start_screen_picture(&gen);
    uint8_t *gs;
    size_t i, n;

    if (p == NULL) {
        if (s_pic.have) {
            start_screen_draw_forget();
        }
        s_pic.generation = gen;
        return;
    }
    if (s_pic.have && s_pic.generation == gen) {
        return;
    }
    start_screen_draw_forget();
    s_pic.generation = gen;
    /* straight alpha 0..255 to the GS scale's 0..0x80 */
    n = (size_t)p->w * p->h;
    gs = malloc(n * 4);
    if (gs == NULL) {
        return;
    }
    for (i = 0; i < n; i++) {
        gs[i * 4 + 0] = p->rgba[i * 4 + 0];
        gs[i * 4 + 1] = p->rgba[i * 4 + 1];
        gs[i * 4 + 2] = p->rgba[i * 4 + 2];
        gs[i * 4 + 3] = (uint8_t)((p->rgba[i * 4 + 3] * 128 + 127) / 255);
    }
    s_pic.tex = rd_create_texture(p->w, p->h, gs, RD_TEXA_80_80, "start-up screen letters");
    free(gs);
    s_pic.w = p->w;
    s_pic.h = p->h;
    s_pic.have = s_pic.tex.id != 0;
}

void start_screen_draw_forget(void)
{
    if (s_pic.have && s_pic.tex.id != 0) {
        rd_destroy_texture(s_pic.tex);
    }
    s_pic.tex.id = 0;
    s_pic.have = 0;
}

void start_screen_set_line_drawer(StartLineDrawFn fn, void *user)
{
    s_lineFn = fn;
    s_lineUser = user;
}

int start_screen_draw_last_rects(StartRect *out, int max)
{
    int i;

    for (i = 0; i < s_lastN && i < max; i++) {
        out[i] = s_last[i];
    }
    return i;
}

int start_screen_draw_last_picture(void)
{
    return s_lastPicture;
}

/* --- the overlay ------------------------------------------------------------- */

static void emit_rect(const StartRect *r)
{
    RdScreenVtx v[2];
    const uint8_t *rgb = start_screen_rgb[r->colour];

    if (r->r.w <= 0 || r->r.h <= 0) {
        return;
    }
    memset(v, 0, sizeof(v));
    v[0].x = fix16(r->r.x);
    v[0].y = fix16(r->r.y);
    v[1].x = fix16(r->r.x + r->r.w);
    v[1].y = fix16(r->r.y + r->r.h);
    v[0].q = v[1].q = 1.0f;
    memcpy(v[0].rgba, rgb, 3);
    memcpy(v[1].rgba, rgb, 3);
    v[0].rgba[3] = v[1].rgba[3] = 0x80;
    rd_overlay_prims(RD_PRIM_SPRITES, v, 2, (RdTex){0}, RD_BLEND_LERP_AS);
}

static void emit_picture(const StartLayout *L, double weight)
{
    const uint8_t alpha = (uint8_t)(0x80 * weight + 0.5);
    const StartRectI r = start_screen_picture_rect(L, s_pic.w, s_pic.h);
    RdScreenVtx v[2];

    memset(v, 0, sizeof(v));
    v[0].x = fix16(r.x);
    v[0].y = fix16(r.y);
    v[1].x = fix16(r.x + r.w);
    v[1].y = fix16(r.y + r.h);
    /* the texel rectangle half a texel in on each side, 12.4 texels */
    v[0].s = 0.5f * 16.0f;
    v[0].t = 0.5f * 16.0f;
    v[1].s = ((float)s_pic.w - 0.5f) * 16.0f;
    v[1].t = ((float)s_pic.h - 0.5f) * 16.0f;
    v[0].q = v[1].q = 1.0f;
    v[0].rgba[0] = v[0].rgba[1] = v[0].rgba[2] = 0x80;
    v[1].rgba[0] = v[1].rgba[1] = v[1].rgba[2] = 0x80;
    v[0].rgba[3] = v[1].rgba[3] = alpha; /* the fade: the texel's alpha times it */
    rd_overlay_prims(RD_PRIM_SPRITES, v, 2, s_pic.tex, RD_BLEND_LERP_AS);
}

/* the grid size whose capitals are capPx pixels high */
static float size_for_caps(const GridMap *m, float capPx)
{
    float asc = 0.0f, desc = 0.0f, cap = 0.0f;

    ui_font_metrics(100.0f, &asc, &desc, &cap);
    if (!(cap > 0.0f)) {
        cap = 70.0f;
    }
    return capPx / m->sy * 100.0f / cap;
}

static void draw_line(const GridMap *m, const StartRectI *box, int px, const char *text, int colour,
                      int index)
{
    uint8_t rgba[4];
    float size = size_for_caps(m, (float)px * 0.7f);
    const float maxW = (float)box->w / m->sx;
    float w, gx, gy, asc = 0.0f, desc = 0.0f, cap = 0.0f;

    if (s_lineFn != NULL && index >= 0) {
        /* the drawer fits its own lettering: the box's middle, the size
           before any fit and the box's width */
        s_lineFn(text, gx_of(m, (float)box->x + (float)box->w * 0.5f),
                 gy_of(m, (float)box->y + (float)box->h * 0.5f), size, maxW, index, s_lineUser);
        return;
    }
    w = ui_measure_text(size, text);
    if (w > maxW && w > 0.0f) {
        size *= maxW / w; /* a long line fits the box */
    }
    ui_font_metrics(size, &asc, &desc, &cap);
    gx = gx_of(m, (float)box->x + (float)box->w * 0.5f);
    /* the capitals centred in the box */
    gy = gy_of(m, (float)box->y + (float)box->h * 0.5f) + cap * 0.5f;
    text_rgba(colour, rgba);
    ui_draw_text(gx, gy, size, rgba, text, UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
}

static void draw_word(const GridMap *m, const StartLayout *L, double weight)
{
    uint8_t rgba[4];
    float size = size_for_caps(m, (float)L->centre.h * (float)START_WORD_CAP_FRAC);
    const float maxW = (float)L->centre.w / m->sx;
    const float w = ui_measure_text(size, "ICO");
    float asc = 0.0f, desc = 0.0f, cap = 0.0f;

    if (w > maxW && w > 0.0f) {
        size *= maxW / w;
    }
    ui_font_metrics(size, &asc, &desc, &cap);
    text_rgba(START_COL_WORD, rgba);
    rgba[3] = (uint8_t)(0x80 * weight + 0.5); /* the fade to the picture */
    ui_draw_text(gx_of(m, (float)L->centre.x + (float)L->centre.w * 0.5f),
                 gy_of(m, (float)L->centre.y + (float)L->centre.h * 0.5f) + cap * 0.5f, size, rgba,
                 "ICO", UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
}

void start_screen_overlay(const struct RdOverlayCtx *ctx, void *user)
{
    const StartView *v = user;
    StartLayout L;
    GridMap m;
    int i, line = 0;
    const double weight = fade_weight(v);

    start_screen_layout((int)ctx->outW, (int)ctx->outH, &v->insets, &L);
    s_lastN = start_screen_rects(&L, v->fraction, s_last, DRAW_RECTS_MAX);
    for (i = 0; i < s_lastN; i++) {
        emit_rect(&s_last[i]);
    }
    if (v->mode == START_MODE_START && v->symbolShown) {
        start_symbol_draw(&L.symbol, v->symbolOn, v->symbolLevel, ctx->outW, ctx->outH);
        if (v->symbolVolume > 0) {
            start_volume_draw(&L.volume, v->symbolVolume, v->symbolOn, v->symbolLevel, ctx->outW,
                              ctx->outH);
        }
    }
    s_lastPicture = 0;
    if (v->mode == START_MODE_START && s_pic.have && weight > 0.0) {
        emit_picture(&L, weight);
        s_lastPicture = 1;
    }
    ui_begin_overlay(ctx);
    grid_map(&m);
    if (v->mode == START_MODE_CHANGE) {
        if (v->title != NULL && v->title[0] != '\0') {
            draw_line(&m, &L.title, L.titlePx, v->title, START_COL_TEXT, -1);
        }
    } else if (weight < 1.0) {
        draw_word(&m, &L, 1.0 - weight);
    }
    for (i = 0; i < v->nLines && i < START_SCREEN_LINES_MAX; i++) {
        StartRectI box;

        if (v->lines[i] == NULL || v->lines[i][0] == '\0') {
            continue;
        }
        box = start_screen_line_box(&L, line);
        if (box.h <= 0) {
            break; /* no room left above the bar */
        }
        draw_line(&m, &box, L.textPx, v->lines[i], START_COL_TEXT, line);
        line++;
    }
    ui_end_overlay();
}

/* --- the fade's state ----------------------------------------------------------- */
static StartFade s_fade;
static double s_lastWeight;

static double fade_weight(const StartView *v)
{
    if (v->mode != START_MODE_START) {
        return 0.0; /* a change: no picture, and the start's fade kept */
    }
    s_lastWeight = start_screen_fade(&s_fade, s_pic.have, s_pic.generation, v->nowNs);
    return s_lastWeight;
}

double start_screen_draw_last_weight(void)
{
    return s_lastWeight;
}
