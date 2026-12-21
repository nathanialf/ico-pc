/*
 * port/ui/test/pad_glyphs_test.c
 *
 * ctest pad_glyphs: the button pictures' core (pad_glyphs.c) over the
 * embedded files, CPU only (no texture).  Every sample point below is
 * worked out from the file's own path data (the comments give the
 * arithmetic), not from a reference picture.  A raster is the piece's ink
 * box (its outline, the stroke's half width and miter joins, clipped to the
 * viewBox) at a lettering height of `rows` pixels:
 *   - every set: the pieces it ships (kShips: Xbox, Nintendo and Xbox One /
 *     Series eleven; the others fewer, by their controllers) valid and
 *     complete, the rest missing, not refused; for the first three sets in
 *     detail (Xbox, Nintendo, the Wii Classic Controller), each ink box
 *     inside its viewBox, the aspect the box's, the capitals one lettering
 *     height tall and the Wii Classic Controller's a, x and y their sizes
 *     against its b, the fill colour and the stroke colour (black; the
 *     Minus's grey) present in each at 96 rows, the alpha never past the
 *     GS's 0x80;
 *   - the group fits: every face (or shoulder, or stick press) piece of a
 *     set inside a box or circle at the group's one scale, one touching,
 *     twice the button twice the scale; Select a group of its own;
 *   - every piece at 24, 48 and 96 rows: its ink reaching all four sides of
 *     its raster within a pixel (no bearing left), every capital of a set
 *     the same height within a pixel, and the Wii Classic b as tall as the
 *     Nintendo B (one lettering size across the sets);
 *   - the Xbox B (xbox/circle.svg, the Nintendo cross's letter too) at 24
 *     and 96 rows: its ink box, the fill inside the stem, the stroke just
 *     left of it, the stem's square stroke corners in the raster's left
 *     corners and the right corners (the bowls') transparent, the upper
 *     hole's middle transparent at 96 rows (evenodd);
 *   - the Xbox A (xbox/cross.svg): the fill in its left leg, no fill in its
 *     hole (the stroke's black there, not the blue);
 *   - a synthetic evenodd square ring whose two contours turn the same way:
 *     its middle empty with fill-rule evenodd, filled without it;
 *   - the 40 x 24 Xbox LB and the 24 x 32 Wii Classic b: their ink boxes,
 *     their sizes at 24 and 96 rows and the fill in both letters of LB and
 *     in b's stem;
 *   - the absolute path forms (M L H V Q C Z, an implicit lineto repeat)
 *     drawing as the relative ones;
 *   - broken files through the test entry refused, their set incomplete
 *     and refused as the style in force, the embedded file back after; a
 *     broken stick press leaving its set complete but without that picture;
 *   - every valid piece rasterised at the atlases' nine heights, and the
 *     stick presses at every height from 1 to 256 rows (the atlas's
 *     largest, and the CPU raster's range: 257 refused): none trips the
 *     rasteriser's checks (pad_glyphs.c
 *     PG_FLAT_EPS: the RS's leg did at 36, 72 .. 192 rows before; the
 *     other 24 never did from 1 to 400), each raster's alpha within 0x80;
 *   - pad_glyphs_has: with each set in force exactly the pieces it ships,
 *     nothing with PlayStation; the Xbox and Nintendo LS and RS the same
 *     files (one ink box);
 *   - every piece of the first three sets (and of the Wii Classic
 *     Controller Pro, the Wii Classic Controller's files before the
 *     pressed L and R): its texels as before the reader
 *     took gradients, more paths and open subpaths: their hashes at 24 and
 *     96 rows (kOldHash), before and after the tests that load other files
 *     in their place (the Wii Classic Controller's l2 and r2 the
 *     contributor's lowercase Zl and Zr since they replaced the ZL and ZR);
 *   - the contributor's corrections of 12 December 2026 (testCorrections):
 *     the Wii Classic Controller's L1 and R1 the full-pull pictures' texels
 *     (the pressed L and R), the Wii Classic Controller Pro's the plain L
 *     and R, the Dreamcast's L2 and R2 the L and R files, its C and Z on
 *     L1 and R1 and its D on Select, the Ouya's shoulders and sticks the
 *     Xbox files;
 *   - the contributor's pictures of 14 and 17 December 2026 (testSelects):
 *     Select in each set that ships it and in no other, the Minus one file
 *     in the Nintendo and Wii sets, the Xbox Back and the Xbox One View,
 *     the Xbox One / Series set the Xbox files elsewhere, the Nintendo 64's
 *     R and L the Nintendo set's R1 and L1 files and its four C buttons
 *     told apart by their triangles' tips, the stick presses' fit not
 *     changed by a wide Select picture;
 *   - the sets added after them (GameCube, Sideways Joy-Con, Ouya,
 *     Dreamcast, First Xbox, PSP/Vita, Wii Remote + Nunchuk, Wii Classic
 *     Controller Pro, Nintendo 64, Xbox One / Series): the atlas the
 *     menus upload at 24 and 96 rows holds an inked cell for every piece the
 *     set ships and none for the rest, with the colour of the file each
 *     place takes (the GameCube's green A on Cross, the sideways Joy-Con's
 *     white top dot on Triangle, the Ouya's green O ring on Cross, ...);
 *   - the reader's forms the added sets need: more than two paths, paths
 *     sharing a rule, three rules, open subpaths on a stroke without a fill
 *     with butt, round and square line caps (their ink boxes and corners);
 *     an open subpath on a filled path filled as if closed (SVG's rule) and
 *     its stroke left open; stroke-linejoin miter read (the same texels as
 *     without it); a path, a rule past the limits, an unknown line cap and
 *     a line join other than miter refused;
 *   - the full-pull pictures (stages/l_full.svg, r_full.svg: a letter and a
 *     burst with a radial gradient, two paths) at 24 and 96 rows: their ink
 *     boxes, the letter's grey in its stem and its black stroke beside it,
 *     the burst's gradient worked out at a texel near its centre (nearer
 *     #ffa300) and at its tip (nearer #ff5800), the burst painted over the
 *     letter's foot, the corner clear;
 *   - the contributor's pictures of 18 and 19 December 2026 (testDecember18):
 *     the Stadia set the Nintendo set's white A, B, X and Y files at the
 *     Xbox places with Options on Select, the Amazon Luna set the Xbox
 *     files with its action button, the Amazon Fire set the Dreamcast
 *     letters' outlines in the second model's colours with the Nintendo
 *     white A and Back on Select, the PlayStation 4 / 5 set the touchpad
 *     alone; the touchpad's linear gradient worked out at two texels, the
 *     Back arrow's open subpaths filled, the 142-unit-wide Options drawn at
 *     256 rows;
 *   - the contributor's pictures of 20 December 2026 (testDecember20): the
 *     NVIDIA SHIELD set the Xbox files with its own Back on Select, the
 *     first Xbox's own Back on Select (its disc's radial gradient worked
 *     out at one texel);
 *   - the reader's gradient forms: two paths, two rules, a gradient with and
 *     without its matrix (the same texels), four stops, a linear gradient
 *     (its vector through a matrix, the identity's texels the same); and
 *     each refusal with its named reason (a linear gradient without x2 or
 *     with no length, a percentage, objectBoundingBox or missing
 *     units, a path or rule past the limits, a url no gradient answers, descending,
 *     too many or too few stops, offsets past 0 .. 1, a transform not one
 *     invertible matrix, attributes on <defs>, a rule or gradient nothing
 *     uses, a gradient stroke, the gradient's nesting, one class twice);
 *   - the source override: a piece drawn as a full-pull picture with
 *     PlayStation and with Xbox in force (pad_glyphs_draws, its aspect,
 *     height, own fit and draw key), the group's other pieces untouched,
 *     cleared, out of range, a refused picture never drawn, and the source
 *     atlas the menus upload (both cells inked, one row, not a power of two
 *     tall; without a refused picture).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pad_glyphs.h"

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            s_fail++;                                                                              \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                   \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fputc('\n', stderr);                                                                   \
        }                                                                                          \
    } while (0)

enum { CROSS = 0, CIRCLE, SQUARE, TRIANGLE, L1, R1, L2, R2, L3, R3, SELECT };

/* the pieces each set ships (pad_glyphs.cmake _ui_pad_glyph_set_<set>), a
   bit per piece: the faces F, the shoulders S, the stick presses K */
#define B(g) (1u << (g))
#define F (B(CROSS) | B(CIRCLE) | B(SQUARE) | B(TRIANGLE))
#define S (B(L1) | B(R1) | B(L2) | B(R2))
#define K (B(L3) | B(R3))
static const unsigned kShips[ICO_PAD_GLYPHS_COUNT] = {
    [ICO_PAD_GLYPHS_XBOX] = F | S | K | B(SELECT),
    [ICO_PAD_GLYPHS_NINTENDO] = F | S | K | B(SELECT),
    [ICO_PAD_GLYPHS_WII_CLASSIC] = F | S | B(SELECT),
    [ICO_PAD_GLYPHS_GAMECUBE] = F | B(R1) | B(L2) | B(R2),
    [ICO_PAD_GLYPHS_JOYCON] = F | B(L1) | B(R1) | B(L3),
    [ICO_PAD_GLYPHS_OUYA] = F | S | K,
    [ICO_PAD_GLYPHS_DREAMCAST] = F | S | B(SELECT),
    [ICO_PAD_GLYPHS_FIRST_XBOX] = F | S | K | B(SELECT),
    [ICO_PAD_GLYPHS_PSP_VITA] = B(L1) | B(R1),
    [ICO_PAD_GLYPHS_WII_REMOTE] = F | B(L1) | B(L2) | B(SELECT),
    [ICO_PAD_GLYPHS_WII_CLASSIC_PRO] = F | S | B(SELECT),
    [ICO_PAD_GLYPHS_N64] = F | S | B(SELECT),
    [ICO_PAD_GLYPHS_XBOX_ONE] = F | S | K | B(SELECT),
    [ICO_PAD_GLYPHS_STADIA] = F | B(SELECT),
    [ICO_PAD_GLYPHS_LUNA] = F | S | K | B(SELECT),
    [ICO_PAD_GLYPHS_FIRE] = F | B(SELECT),
    [ICO_PAD_GLYPHS_PS4] = B(SELECT),
    [ICO_PAD_GLYPHS_SHIELD] = F | S | K | B(SELECT),
};
#undef F
#undef S
#undef K

static int ships(int style, int g)
{
    return style > 0 && style < ICO_PAD_GLYPHS_COUNT && g >= 0 && g < PAD_GLYPHS_PIECES &&
           (kShips[style] >> g & 1u);
}

/* the first three sets, which kFill, kVb and kTall describe file by file */
#define DETAILED_LAST ICO_PAD_GLYPHS_WII_CLASSIC

typedef struct Img {
    int w, h;
    float x0, y0, s; /* the ink box's corner (user units) and pixels a unit */
    uint8_t *p;
} Img;

static Img raster(int style, int glyph, int rows)
{
    Img im = {0, 0, 0.0f, 0.0f, 1.0f, NULL};
    float box[4];
    if (!pad_glyphs_ink_box(style, glyph, box) ||
        pad_glyphs_raster_size(style, glyph, rows, &im.w, &im.h) != 0) {
        CHECK(0, "raster_size(%d, %d, %d) refused", style, glyph, rows);
        return im;
    }
    /* a lettering height of rows pixels: the ink's height is
       pad_glyphs_height of it */
    im.x0 = box[0];
    im.y0 = box[1];
    im.s = (float)rows * pad_glyphs_height(style, glyph) / (box[3] - box[1]);
    im.p = malloc((size_t)im.w * (size_t)im.h * 4);
    if (!im.p || pad_glyphs_raster(style, glyph, rows, im.p, im.w * 4) != 0) {
        CHECK(0, "raster(%d, %d, %d) failed", style, glyph, rows);
        free(im.p);
        im.p = NULL;
    }
    return im;
}

/* the texel holding user point (ux, uy) */
static const uint8_t *at(const Img *im, float ux, float uy)
{
    static const uint8_t none[4] = {1, 2, 3, 4};
    if (!im->p) {
        return none;
    }
    int x = (int)floorf((ux - im->x0) * im->s), y = (int)floorf((uy - im->y0) * im->s);
    x = x < 0 ? 0 : x >= im->w ? im->w - 1 : x;
    y = y < 0 ? 0 : y >= im->h ? im->h - 1 : y;
    return im->p + ((size_t)y * (size_t)im->w + (size_t)x) * 4;
}

static const uint8_t *px(const Img *im, int x, int y)
{
    return im->p + ((size_t)y * (size_t)im->w + (size_t)x) * 4;
}

static int isColour(const uint8_t *t, unsigned rgb, int a)
{
    return t[0] == (rgb >> 16 & 0xff) && t[1] == (rgb >> 8 & 0xff) && t[2] == (rgb & 0xff) &&
           (a < 0 || t[3] == a);
}

#define OPAQUE 0x80

/* differences beyond rounding between two rasters of the same size */
static int differences(const Img *a, const Img *b)
{
    if (!a->p || !b->p || a->w != b->w || a->h != b->h) {
        return -1;
    }
    int n = 0;
    for (int i = 0; i < a->w * a->h; i++) {
        const uint8_t *s = a->p + 4 * i, *t = b->p + 4 * i;
        int bad = abs(s[3] - t[3]) > 1;
        for (int k = 0; k < 3 && s[3] > 8; k++) {
            bad |= abs(s[k] - t[k]) > 2;
        }
        n += bad;
    }
    return n;
}

static void freeImg(Img *im)
{
    free(im->p);
    im->p = NULL;
}

/* the files' fill colours (port/assets/buttons/<set>/<button>.svg, .s0
   fill; Select: the Back's letters, .s2 (its .s0 is a gradient), and the
   Minus's white disc) and their stroke colours (black; the Minus's
   #808080) */
static const unsigned kFill[3][PAD_GLYPHS_PIECES] = {
    {0x0078ff, 0xff0000, 0x00ff01, 0xffed00, 0xe1e1e1, 0xe1e1e1, 0xe1e1e1, 0xe1e1e1, 0xe1e1e1,
     0xe1e1e1, 0xf0f0f0},
    {0xffffff, 0xffffff, 0xffffff, 0xffffff, 0xe1e1e1, 0xe1e1e1, 0xe1e1e1, 0xe1e1e1, 0xe1e1e1,
     0xe1e1e1, 0xffffff},
    {0xffffff, 0xffffff, 0xffffff, 0xffffff, 0xe1e1e1, 0xe1e1e1, 0xe1e1e1, 0xe1e1e1, 0, 0,
     0xffffff}};
static const unsigned kStroke[3][PAD_GLYPHS_PIECES] = {[1] = {[SELECT] = 0x808080},
                                                       [2] = {[SELECT] = 0x808080}};
/* their viewBox sizes (the Wii Classic Controller's L1 and R1 the pressed L
   and R, stages/l_full.svg and r_full.svg's 32 x 24); the capitals and
   ascender letters (the Wii Classic
   Controller's a, x and y are not: their outlines start 7.63 and 7.98 units
   down, over a quarter of their heights 16.35, 15.68 and 22.02) */
static const float kVb[3][PAD_GLYPHS_PIECES][2] = {{{24, 24},
                                                    {24, 24},
                                                    {24, 24},
                                                    {24, 24},
                                                    {40, 24},
                                                    {40, 24},
                                                    {40, 24},
                                                    {40, 24},
                                                    {40, 24},
                                                    {40, 24},
                                                    {96, 24}},
                                                   {{24, 24},
                                                    {24, 24},
                                                    {24, 24},
                                                    {24, 24},
                                                    {24, 24},
                                                    {24, 24},
                                                    {40, 24},
                                                    {40, 24},
                                                    {40, 24},
                                                    {40, 24},
                                                    {24, 24}},
                                                   {{24, 32},
                                                    {24, 32},
                                                    {24, 32},
                                                    {24, 32},
                                                    {32, 24},
                                                    {32, 24},
                                                    {40, 24},
                                                    {40, 24},
                                                    {0, 0},
                                                    {0, 0},
                                                    {24, 24}}};
/* the LS and RS are capitals; so are the Back and the Minus (their
   outlines' tops 2 and 0.5 units down, under a quarter of 20 and 23) */
static const int kTall[3][PAD_GLYPHS_PIECES] = {{1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
                                                {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
                                                {1, 0, 0, 0, 1, 1, 1, 1, 0, 0, 1}};

static void testSets(void)
{
    CHECK(pad_glyphs_set_complete(ICO_PAD_GLYPHS_PLAYSTATION) == 1, "PlayStation is the disc's");
    CHECK(pad_glyphs_aspect(ICO_PAD_GLYPHS_PLAYSTATION, CROSS) == 0.0f &&
              pad_glyphs_height(ICO_PAD_GLYPHS_PLAYSTATION, CROSS) == 0.0f,
          "no PlayStation art");
    CHECK(pad_glyphs_set_complete(ICO_PAD_GLYPHS_COUNT) == 0, "a style out of range");
    for (int s = ICO_PAD_GLYPHS_XBOX; s < ICO_PAD_GLYPHS_COUNT; s++) {
        CHECK(pad_glyphs_set_complete(s) == 1, "%s complete", pad_glyphs_style_name(s));
        for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
            if (!ships(s, g)) {
                /* no file: missing, with its reason, no ink, no fit */
                const char *why = pad_glyphs_piece_error(s, g);
                float none[4];
                CHECK(!pad_glyphs_piece_valid(s, g) && why && strstr(why, "no ") != NULL &&
                          !pad_glyphs_ink_box(s, g, none) && pad_glyphs_aspect(s, g) == 0.0f &&
                          pad_glyphs_height(s, g) == 0.0f &&
                          pad_glyphs_fit_box(s, g, 40, 30) == 0.0f,
                      "%s piece %d: missing (%s)", pad_glyphs_style_name(s), g, why ? why : "");
                continue;
            }
            CHECK(pad_glyphs_piece_valid(s, g), "%s piece %d valid (%s)", pad_glyphs_style_name(s),
                  g, pad_glyphs_piece_error(s, g) ? pad_glyphs_piece_error(s, g) : "");
            if (s > DETAILED_LAST) {
                continue; /* testNewSets */
            }
            const float *vb = kVb[s - 1][g];
            float box[4] = {0, 0, 0, 0};
            CHECK(pad_glyphs_ink_box(s, g, box) && box[0] >= 0.0f && box[1] >= 0.0f &&
                      box[2] <= vb[0] && box[3] <= vb[1] && box[2] > box[0] && box[3] > box[1],
                  "%s piece %d: the ink box %.2f,%.2f-%.2f,%.2f inside the %gx%g viewBox",
                  pad_glyphs_style_name(s), g, (double)box[0], (double)box[1], (double)box[2],
                  (double)box[3], (double)vb[0], (double)vb[1]);
            const float a = (box[2] - box[0]) / (box[3] - box[1]);
            CHECK(fabsf(pad_glyphs_aspect(s, g) - a) < 1e-5f, "%s piece %d aspect %g (%g)",
                  pad_glyphs_style_name(s), g, (double)pad_glyphs_aspect(s, g), (double)a);
            /* a capital's ink is one lettering height exactly */
            if (kTall[s - 1][g]) {
                CHECK(pad_glyphs_height(s, g) == 1.0f, "%s piece %d: a capital, height %g",
                      pad_glyphs_style_name(s), g, (double)pad_glyphs_height(s, g));
            }
            Img im = raster(s, g, 96);
            int fill = 0, stroke = 0, over = 0;
            for (int i = 0; im.p && i < im.w * im.h; i++) {
                const uint8_t *t = im.p + 4 * i;
                fill += isColour(t, kFill[s - 1][g], OPAQUE);
                stroke += isColour(t, kStroke[s - 1][g], OPAQUE);
                over += t[3] > OPAQUE;
            }
            CHECK(fill > 0 && stroke > 0 && over == 0,
                  "%s piece %d at 96 rows: %d fill texels, %d stroke texels, %d past 0x80",
                  pad_glyphs_style_name(s), g, fill, stroke, over);
            freeImg(&im);
        }
    }
    /* the Wii Classic Controller's short letters against its b (the ink
       0 .. 25.98: the stem's top 2 less the half stroke, the bowl's bottom
       23.98 plus it): the a's 5.63 .. 25.98 (its top curve 7.63), 20.35 of
       25.98 = 0.783; the x's 5.98 .. 25.66 (its top bars 7.98, its feet
       23.66), 0.758; the y's 5.98 .. 32 (its tail at 30 plus 2 passes the
       viewBox's 32), 26.02 of 25.98 = 1.0015 */
    const int W = ICO_PAD_GLYPHS_WII_CLASSIC;
    CHECK(fabsf(pad_glyphs_height(W, CIRCLE) - 0.783f) < 0.01f &&
              fabsf(pad_glyphs_height(W, TRIANGLE) - 0.758f) < 0.01f &&
              fabsf(pad_glyphs_height(W, SQUARE) - 1.0015f) < 0.01f,
          "the Wii Classic a, x, y: %.4f %.4f %.4f of the b", (double)pad_glyphs_height(W, CIRCLE),
          (double)pad_glyphs_height(W, TRIANGLE), (double)pad_glyphs_height(W, SQUARE));
    CHECK(pad_glyphs_bucket(0) == 16 && pad_glyphs_bucket(16) == 16 &&
              pad_glyphs_bucket(17) == 24 && pad_glyphs_bucket(100) == 128 &&
              pad_glyphs_bucket(256) == 256 && pad_glyphs_bucket(4000) == 256,
          "the atlas heights");
    unsigned tex = 7;
    float uv[4];
    CHECK(pad_glyphs_texture(CROSS, 24, &tex, uv, NULL) == 0 && tex == 0,
          "no texture without ICO_RD (or with no style in force)");
}

/* xbox/circle.svg, the B: d="m12.85 21.55h-8.77v-19.1h9.27c3.43 0 ..." so
   the stem's left edge is x 4.08 (12.85 - 8.77) from y 2.45 to 21.55; the
   upper hole "m-0.46-7.68h-5.45v5.27h5.45c..." starts at (12.87, 5.18) (the
   lower hole's start (13.33, 12.86) less 0.46, 7.68), so it spans x 7.42 ..
   12.87 and beyond along its curve to 15.68, y 5.18 .. 10.45; the outline
   reaches x 19.88 at most (the lower bowl's "c2.33 0.51 3.59 2.33 3.59
   4.92" ends at (19.88, 16.22) going straight down, and the next curve
   leaves it so).  The ink box: the stem's square corners' miters at (2.08,
   0.45) and (2.08, 23.55), the bowl's x 21.88: 19.8 x 23.1 units */
static void testB(int rows)
{
    float box[4] = {0, 0, 0, 0};
    CHECK(pad_glyphs_ink_box(ICO_PAD_GLYPHS_XBOX, CIRCLE, box) && fabsf(box[0] - 2.08f) < 0.02f &&
              fabsf(box[1] - 0.45f) < 0.02f && fabsf(box[2] - 21.88f) < 0.05f &&
              fabsf(box[3] - 23.55f) < 0.02f,
          "B: the ink box %.3f,%.3f-%.3f,%.3f", (double)box[0], (double)box[1], (double)box[2],
          (double)box[3]);
    Img im = raster(ICO_PAD_GLYPHS_XBOX, CIRCLE, rows);
    if (!im.p) {
        return;
    }
    /* pad_glyphs.c pgSize's own arithmetic: the ink's width at rows over
       its height, rounded up */
    const int wantW = (int)ceilf((box[2] - box[0]) * ((float)rows / (box[3] - box[1])) - 1e-3f);
    CHECK(im.w == wantW && im.h == rows, "B at %d rows: %d x %d (%d x %d)", rows, im.w, im.h, wantW,
          rows);
    /* the stem, x 4.08 .. 7.42: (5.75, 8) is 1.67 inside both edges */
    CHECK(isColour(at(&im, 5.75f, 8.0f), 0xff0000, OPAQUE), "B %d: the fill in the stem", rows);
    /* 1 unit left of the stem: inside the 2-unit half stroke, outside the fill */
    CHECK(isColour(at(&im, 3.08f, 12.0f), 0x000000, OPAQUE), "B %d: the stroke left of the stem",
          rows);
    /* the left corners are the stem's square stroke corners (x 2.08 ..
       4.08 by y 0.45 .. 2.45 and 21.55 .. 23.55: a texel, under 1 unit at
       24 rows, lies inside them); the right ones are the bowls' side, over
       3 units from the outline (the upper bowl near (18.5, 4), the lower
       near (19.3, 19.9)): transparent */
    CHECK(isColour(px(&im, 0, 0), 0x000000, OPAQUE) &&
              isColour(px(&im, 0, im.h - 1), 0x000000, OPAQUE),
          "B %d: the left corners the stroke's (a %d, %d)", rows, px(&im, 0, 0)[3],
          px(&im, 0, im.h - 1)[3]);
    CHECK(px(&im, im.w - 1, 0)[3] == 0 && px(&im, im.w - 1, im.h - 1)[3] == 0,
          "B %d: the right corners transparent (a %d, %d)", rows, px(&im, im.w - 1, 0)[3],
          px(&im, im.w - 1, im.h - 1)[3]);
    if (rows >= 96) {
        /* the upper hole's middle (10.5, 7.815): 2.64 from its top and
           bottom edges, 3.08 from its left: past the half stroke, and no
           fill (evenodd) */
        CHECK(at(&im, 10.5f, 7.815f)[3] == 0, "B %d: the upper hole's middle transparent (a %d)",
              rows, at(&im, 10.5f, 7.815f)[3]);
    }
    freeImg(&im);
}

/* xbox/cross.svg, the A: "m6.15 21.55h-3.44l7.32-19.1 ... h-7.62z" then the
   hole "m5.66-15.8h-0.08l-2.88 8.21h5.83z": from the first point (6.15,
   21.55) to (11.81, 5.75), (11.73, 5.75), (8.85, 13.96), (14.68, 13.96).  At
   y 11.5 the hole spans x 9.71 .. 13.82 (its legs), so the texel at (11.5,
   11.5) is inside it; its middle is about 2.07 from the three sides, so the
   stroke covers nearly all of it: black there, not the blue fill.  The left
   leg at y 19 spans x 3.69 (2.71 + 7.32 * 2.55 / 19.1) .. 7.06 (6.15 + 1.8 *
   2.55 / 5.06). */
static void testA(int rows)
{
    Img im = raster(ICO_PAD_GLYPHS_XBOX, CROSS, rows);
    if (!im.p) {
        return;
    }
    CHECK(isColour(at(&im, 5.37f, 19.0f), 0x0078ff, OPAQUE), "A %d: the fill in the left leg",
          rows);
    const uint8_t *h = at(&im, rows >= 96 ? 11.8f : 11.5f, rows >= 96 ? 11.8f : 11.5f);
    CHECK(isColour(h, 0x000000, -1) && h[3] > 0,
          "A %d: the hole holds the stroke, no fill "
          "(%02x %02x %02x %02x)",
          rows, h[0], h[1], h[2], h[3]);
    freeImg(&im);
}

#define HEAD24                                                                                     \
    "<?xml version=\"1.0\"?>\n<svg version=\"1.2\" xmlns=\"http://www.w3.org/2000/svg\" "          \
    "viewBox=\"0 0 24 24\" width=\"24\" height=\"24\">\n<!-- a test file -->\n"                    \
    "<style>.s0 { fill: #0078ff;stroke: #000000;paint-order:stroke fill markers;"                  \
    "stroke-miterlimit:100;stroke-width: 4 } </style>\n"
#define HEAD40                                                                                      \
    "<svg version=\"1.2\" xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 40 24\" width=\"40\" " \
    "height=\"24\">\n<style>\n.s0 { fill: #e1e1e1;stroke: #000000;paint-order:stroke fill "         \
    "markers;stroke-miterlimit:100;stroke-width: 4 }\n</style>\n"
#define A_D                                                                                        \
    "m6.15 21.55h-3.44l7.32-19.1h3.56l7.35 19.1h-3.58l-1.79-5.06h-7.62zm5.66-15.8h-0.08l-2.88 "    \
    "8.21h5.83z"

static int load(int style, int glyph, const char *svg)
{
    return pad_glyphs_test_source(style, glyph, svg, svg ? strlen(svg) : 0);
}

/* two squares turning the same way, x 2 .. 22 and 8 .. 16: with evenodd
   the inner one is a hole whose middle (12, 12) is 4 from its sides,
   past the half stroke; non-zero fills it.  Its ink box is the whole
   viewBox (the outer square's stroke and miters reach 0 and 24). */
static void testRing(void)
{
    static const char *kRule[2] = {" fill-rule=\"evenodd\"", ""};
    for (int r = 0; r < 2; r++) {
        char svg[600];
        snprintf(svg, sizeof(svg),
                 HEAD24 "<path class=\"s0\"%s d=\"M2 2H22V22H2ZM8 8H16V16H8Z\"/>"
                        "</svg>",
                 kRule[r]);
        CHECK(load(ICO_PAD_GLYPHS_XBOX, SQUARE, svg) == 1, "the ring (%s) read: %s",
              r ? "non-zero" : "evenodd", pad_glyphs_piece_error(ICO_PAD_GLYPHS_XBOX, SQUARE));
        Img im = raster(ICO_PAD_GLYPHS_XBOX, SQUARE, 96);
        if (im.p) {
            const uint8_t *m = at(&im, 12.0f, 12.0f), *band = at(&im, 4.5f, 12.0f);
            if (r == 0) {
                CHECK(m[3] == 0, "evenodd: the ring's middle empty (a %d)", m[3]);
            } else {
                CHECK(isColour(m, 0x0078ff, OPAQUE), "non-zero: the ring's middle filled");
            }
            /* x 4.5 is 2.5 inside the outer edge, 3.5 from the inner one */
            CHECK(isColour(band, 0x0078ff, OPAQUE), "the ring's band filled (%s)",
                  r ? "non-zero" : "evenodd");
            /* the outer square's corner miter: the stroke's corner at (0, 0)
               .. (2, 2), the texel at (0.1, 0.1) inside it */
            CHECK(isColour(at(&im, 0.1f, 0.1f), 0x000000, OPAQUE), "the corner's miter");
        }
        freeImg(&im);
    }
    CHECK(load(ICO_PAD_GLYPHS_XBOX, SQUARE, NULL) == 1, "xbox/square.svg back");
}

/* 40 x 24 (xbox/l1.svg, LB) and 24 x 32 (wii_classic/cross.svg, b): their
   ink boxes and sizes.  LB "m3.24 21.77v-19.54h3.23 ...": the L's stem from
   x 3.24 (its square corners' miters at x 1.24, y 0.23 and 23.77); the B's
   lower bowl "q3.69 1.09 3.69 4.76" ends at x 36.75 going straight down:
   1.24 .. 38.75 by 0.23 .. 23.77, 37.51 x 23.54.  b "m7.37 23.66h-3.13
   v-21.66h3.35 ...": the stem x 4.24 .. 7.59 from y 2 (its corners' miters
   at x 2.24, y 0); the bowl's lowest point 23.98, so the ink is 0 ..
   25.98 down */
static void testSizes(int rows)
{
    float lbBox[4] = {0, 0, 0, 0}, bBox[4] = {0, 0, 0, 0};
    CHECK(pad_glyphs_ink_box(ICO_PAD_GLYPHS_XBOX, L1, lbBox) && fabsf(lbBox[0] - 1.24f) < 0.02f &&
              fabsf(lbBox[1] - 0.23f) < 0.02f && fabsf(lbBox[2] - 38.75f) < 0.05f &&
              fabsf(lbBox[3] - 23.77f) < 0.02f,
          "LB: the ink box %.3f,%.3f-%.3f,%.3f", (double)lbBox[0], (double)lbBox[1],
          (double)lbBox[2], (double)lbBox[3]);
    CHECK(pad_glyphs_ink_box(ICO_PAD_GLYPHS_WII_CLASSIC, CROSS, bBox) &&
              fabsf(bBox[0] - 2.24f) < 0.02f && fabsf(bBox[1]) < 0.02f &&
              fabsf(bBox[3] - 25.98f) < 0.05f,
          "b: the ink box %.3f,%.3f-%.3f,%.3f", (double)bBox[0], (double)bBox[1], (double)bBox[2],
          (double)bBox[3]);
    Img lb = raster(ICO_PAD_GLYPHS_XBOX, L1, rows);
    const int lbW =
        (int)ceilf((lbBox[2] - lbBox[0]) * ((float)rows / (lbBox[3] - lbBox[1])) - 1e-3f);
    CHECK(lb.w == lbW && lb.h == rows, "LB at %d rows: %d x %d (%d x %d)", rows, lb.w, lb.h, lbW,
          rows);
    if (lb.p) {
        /* the L's stem x 3.24 .. 6.47 (its stroke from 1.24); the B's stem
           from x 21.24 ("zm18 0v-19.54h7.56..."), its hole from 24.46 */
        CHECK(isColour(at(&lb, 4.855f, 12.0f), 0xe1e1e1, OPAQUE), "LB %d: the L's fill", rows);
        CHECK(isColour(at(&lb, 22.85f, 12.0f), 0xe1e1e1, OPAQUE), "LB %d: the B's fill", rows);
        CHECK(isColour(at(&lb, 2.5f, 12.0f), 0x000000, OPAQUE), "LB %d: the stroke left of L",
              rows);
    }
    freeImg(&lb);
    Img b = raster(ICO_PAD_GLYPHS_WII_CLASSIC, CROSS, rows);
    const int bW = (int)ceilf((bBox[2] - bBox[0]) * ((float)rows / (bBox[3] - bBox[1])) - 1e-3f);
    CHECK(b.w == bW && b.h == rows, "b at %d rows: %d x %d (%d x %d)", rows, b.w, b.h, bW, rows);
    if (b.p) {
        /* the stem x 4.24 .. 7.59 from y 2 to 9.74 at least ("v7.74") */
        CHECK(isColour(at(&b, 5.9f, 6.0f), 0xffffff, OPAQUE), "b %d: the stem's fill", rows);
    }
    freeImg(&b);
}

/* Every piece of every set at a lettering height of rows pixels: the ink
   reaches all four sides of the raster within a pixel (the cell is the ink
   box, rounded up to whole texels: no bearing left); every capital of a set
   is the same height within a pixel (each fills the lettering height); the
   Wii Classic Controller's b is as tall as the Nintendo set's B. */
static void testInk(int rows)
{
    int bH[2] = {-1, -1};
    for (int s = ICO_PAD_GLYPHS_XBOX; s < ICO_PAD_GLYPHS_COUNT; s++) {
        int lo = 1 << 30, hi = -1;
        for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
            if (!pad_glyphs_piece_valid(s, g)) {
                CHECK(!ships(s, g), "%s piece %d invalid", pad_glyphs_style_name(s), g);
                continue; /* a button the set has no file for */
            }
            Img im = raster(s, g, rows);
            if (!im.p) {
                continue;
            }
            int x0 = im.w, y0 = im.h, x1 = -1, y1 = -1;
            for (int y = 0; y < im.h; y++) {
                for (int x = 0; x < im.w; x++) {
                    if (px(&im, x, y)[3] > 0) {
                        x0 = x < x0 ? x : x0;
                        x1 = x > x1 ? x : x1;
                        y0 = y < y0 ? y : y0;
                        y1 = y > y1 ? y : y1;
                    }
                }
            }
            CHECK(x1 >= 0 && x0 <= 1 && y0 <= 1 && x1 >= im.w - 2 && y1 >= im.h - 2,
                  "%s piece %d at %d rows: the ink %d,%d-%d,%d in the %dx%d cell",
                  pad_glyphs_style_name(s), g, rows, x0, y0, x1, y1, im.w, im.h);
            const int h = y1 - y0 + 1;
            if (s <= DETAILED_LAST && kTall[s - 1][g]) {
                CHECK(abs(h - rows) <= 1, "%s piece %d at %d rows: a capital %d rows tall",
                      pad_glyphs_style_name(s), g, rows, h);
                lo = h < lo ? h : lo;
                hi = h > hi ? h : hi;
            }
            if (g == CROSS && (s == ICO_PAD_GLYPHS_NINTENDO || s == ICO_PAD_GLYPHS_WII_CLASSIC)) {
                bH[s == ICO_PAD_GLYPHS_WII_CLASSIC] = h;
            }
            freeImg(&im);
        }
        CHECK(s > DETAILED_LAST || (hi >= 0 && hi - lo <= 1),
              "%s at %d rows: the capitals %d .. %d rows tall", pad_glyphs_style_name(s), rows, lo,
              hi);
    }
    CHECK(bH[0] > 0 && abs(bH[0] - bH[1]) <= 1,
          "at %d rows: the Nintendo B %d rows tall, the Wii Classic b %d", rows, bH[0], bH[1]);
}

/* The group fits (pad_glyphs_fit_box / _circle): for every set and every
   group (the faces 0 .. 3, the shoulders 4 .. 7, the stick presses 8 and
   9, Select 10 alone), in boxes of the discs'
   sizes (32 x 30, 40 x 30, 64 x 40 y units, here square) and a 10 x 10,
   and circles of 10 and 80: every piece of the group inside at that one
   scale, one of them touching (as large as fits), the same for every
   piece of the group, and twice the button twice the scale */
static void testFit(void)
{
    static const float kBox[4][2] = {{32, 30}, {40, 30}, {64, 40}, {10, 10}};
    static const float kD[2] = {10, 80};
    CHECK(pad_glyphs_fit_box(ICO_PAD_GLYPHS_PLAYSTATION, CROSS, 32, 30) == 0.0f &&
              pad_glyphs_fit_circle(ICO_PAD_GLYPHS_PLAYSTATION, CROSS, 10) == 0.0f &&
              pad_glyphs_fit_box(ICO_PAD_GLYPHS_XBOX, PAD_GLYPHS_PIECES, 32, 30) == 0.0f &&
              pad_glyphs_fit_box(ICO_PAD_GLYPHS_WII_CLASSIC, L3, 40, 30) == 0.0f &&
              pad_glyphs_fit_box(ICO_PAD_GLYPHS_XBOX, CROSS, 0, 30) == 0.0f,
          "no fit for PlayStation, a piece out of range, a missing stick press or an empty box");
    for (int s = ICO_PAD_GLYPHS_XBOX; s < ICO_PAD_GLYPHS_COUNT; s++) {
        /* the faces, the shoulders, the stick presses (a group of two) and
           Select (alone), each over the pieces the set ships; a button it
           lacks has no fit */
        static const int kGroup[4][2] = {{CROSS, 4}, {L1, 4}, {L3, 2}, {SELECT, 1}};
        for (int gi = 0; gi < 4; gi++) {
            const int first = kGroup[gi][0], count = kGroup[gi][1];
            int one = -1;
            for (int g = first; g < first + count; g++) {
                if (!ships(s, g)) {
                    CHECK(pad_glyphs_fit_box(s, g, 32, 30) == 0.0f &&
                              pad_glyphs_fit_circle(s, g, 10) == 0.0f,
                          "%s piece %d: not shipped, no fit", pad_glyphs_style_name(s), g);
                } else if (one < 0) {
                    one = g;
                }
            }
            if (one < 0) {
                continue;
            }
            for (int k = 0; k < 6; k++) {
                const int circle = k >= 4;
                const float w = circle ? 0.0f : kBox[k][0], h = circle ? 0.0f : kBox[k][1];
                const float d = circle ? kD[k - 4] : 0.0f;
                const float L =
                    circle ? pad_glyphs_fit_circle(s, one, d) : pad_glyphs_fit_box(s, one, w, h);
                const float L2 = circle ? pad_glyphs_fit_circle(s, one, 2.0f * d)
                                        : pad_glyphs_fit_box(s, one, 2.0f * w, 2.0f * h);
                int inside = 1, touching = 0, same = 1;
                for (int g = first; g < first + count; g++) {
                    if (!ships(s, g)) {
                        continue;
                    }
                    const float ph = L * pad_glyphs_height(s, g), pw = ph * pad_glyphs_aspect(s, g);
                    const float Lg =
                        circle ? pad_glyphs_fit_circle(s, g, d) : pad_glyphs_fit_box(s, g, w, h);
                    same &= Lg == L;
                    if (circle) {
                        const float half = 0.5f * hypotf(pw, ph);
                        inside &= half <= 0.5f * d * 1.0001f;
                        touching |= fabsf(half - 0.5f * d) <= 1e-3f * d;
                    } else {
                        inside &= pw <= w * 1.0001f && ph <= h * 1.0001f;
                        touching |= fabsf(pw - w) <= 1e-3f * w || fabsf(ph - h) <= 1e-3f * h;
                    }
                }
                CHECK(L > 0.0f && inside && touching && same && fabsf(L2 - 2.0f * L) <= 1e-4f * L,
                      "%s pieces %d..%d, button %d: the fit %g (twice the button %g): inside %d, "
                      "touching %d, one scale %d",
                      pad_glyphs_style_name(s), first, first + count - 1, k, (double)L, (double)L2,
                      inside, touching, same);
            }
        }
    }
}

/* the absolute forms against the embedded relative files */
static void testAbsolute(void)
{
    /* xbox/l2.svg (LT) "m4.74 21.77v-19.54h3.23v16.78h9.74v2.76zm21.13 0
       v-16.78h-6.13v-2.76h15.51v2.76h-6.13v16.78z" point by point */
    static const char kLT[] = HEAD40 "<path id=\"LT\" class=\"s0\" d=\"M4.74 21.77V2.23H7.97V19.01"
                                     "H17.71V21.77ZM25.87 21.77V4.99H19.74V2.23H35.25V4.99H29.12"
                                     "V21.77Z\"/></svg>";
    /* nintendo/l2.svg (ZL) "m3.89 21.77v-2.94l10.15-12.61q0.44-0.59
       1.06-1.23h-10.06v-2.76h14.13v2.64l-10.82 13.41-0.62 0.7h11.83v2.79z
       m19.25 0v-19.54h3.22v16.78h9.74v2.76z" point by point, the second
       lineto by an implicit repeat */
    static const char kZL[] = HEAD40 "<path id=\"ZL\" class=\"s0\" d=\"M3.89 21.77V18.83L14.04 6.22"
                                     "Q14.48 5.63 15.1 4.99H5.04V2.23H19.17V4.87L8.35 18.28 7.73 "
                                     "18.98H19.56V21.77ZM23.14 21.77V2.23H26.36V19.01H36.1V21.77Z"
                                     "\"/></svg>";

    static const struct {
        int style, glyph;
        const char *svg;
    } kCase[2] = {{ICO_PAD_GLYPHS_XBOX, L2, kLT}, {ICO_PAD_GLYPHS_NINTENDO, L2, kZL}};

    for (int c = 0; c < 2; c++) {
        for (int rows = 24; rows <= 96; rows += 72) {
            Img rel = raster(kCase[c].style, kCase[c].glyph, rows);
            CHECK(load(kCase[c].style, kCase[c].glyph, kCase[c].svg) == 1, "absolute case %d: %s",
                  c, pad_glyphs_piece_error(kCase[c].style, kCase[c].glyph));
            Img abs_ = raster(kCase[c].style, kCase[c].glyph, rows);
            CHECK(differences(&rel, &abs_) == 0, "absolute case %d at %d rows: %d texels differ", c,
                  rows, differences(&rel, &abs_));
            CHECK(load(kCase[c].style, kCase[c].glyph, NULL) == 1, "case %d's file back", c);
            freeImg(&rel);
            freeImg(&abs_);
        }
    }
    /* C and c: "m4 6h12c2.2 0 4 1.8 4 4v4c0 2.2-1.8 4-4 4h-12z", absolute:
       (4, 6), (16, 6), the curve over (18.2, 6) (20, 7.8) to (20, 10),
       (20, 14), over (20, 16.2) (18.2, 18) to (16, 18), (4, 18) */
    static const char kRel[] = HEAD24 "<path class=\"s0\" d=\"m4 6h12c2.2 0 4 1.8 4 4v4c0 2.2-1.8 "
                                      "4-4 4h-12z\"/></svg>";
    static const char kAbs[] = HEAD24 "<path class=\"s0\" d=\"M4 6H16C18.2 6 20 7.8 20 10V14C20 "
                                      "16.2 18.2 18 16 18H4Z\"/></svg>";
    CHECK(load(ICO_PAD_GLYPHS_XBOX, TRIANGLE, kRel) == 1, "the relative curve read");
    Img a = raster(ICO_PAD_GLYPHS_XBOX, TRIANGLE, 96);
    CHECK(load(ICO_PAD_GLYPHS_XBOX, TRIANGLE, kAbs) == 1, "the absolute curve read");
    Img b = raster(ICO_PAD_GLYPHS_XBOX, TRIANGLE, 96);
    CHECK(differences(&a, &b) == 0, "C and c: %d texels differ", differences(&a, &b));
    /* the shape's middle (12, 12) is 6 from its long sides: the fill */
    CHECK(isColour(at(&b, 12.0f, 12.0f), 0x0078ff, OPAQUE), "the curve shape's fill");
    freeImg(&a);
    freeImg(&b);
    CHECK(load(ICO_PAD_GLYPHS_XBOX, TRIANGLE, NULL) == 1, "xbox/triangle.svg back");
}

/* a file that reads exactly as xbox/cross.svg draws exactly as it */
static void testSameFile(void)
{
    static const char kA[] =
        HEAD24 "\t<g id=\"(og) xbox\">\n\t\t<path id=\"A\" fill-rule=\"evenodd\" "
               "class=\"s0\" d=\"" A_D "\"/>\n\t</g>\n</svg>\n";
    Img e = raster(ICO_PAD_GLYPHS_XBOX, CROSS, 48);
    CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, kA) == 1, "the A through the test entry: %s",
          pad_glyphs_piece_error(ICO_PAD_GLYPHS_XBOX, CROSS));
    Img t = raster(ICO_PAD_GLYPHS_XBOX, CROSS, 48);
    CHECK(e.p && t.p && memcmp(e.p, t.p, (size_t)e.w * (size_t)e.h * 4) == 0,
          "the same file, the same texels");
    freeImg(&e);
    freeImg(&t);
    CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, NULL) == 1, "xbox/cross.svg back");
}

#define ONE_PATH "<path class=\"s0\" d=\"" A_D "\"/>"
#define NINE_PATHS ONE_PATH ONE_PATH ONE_PATH ONE_PATH ONE_PATH ONE_PATH ONE_PATH ONE_PATH ONE_PATH

static void testBroken(void)
{
    static char big[9000];
    static char many[4200];
    memset(big, ' ', sizeof(big) - 1);
    memcpy(big, HEAD24 "<path class=\"s0\" d=\"" A_D "\"/>",
           strlen(HEAD24 "<path class=\"s0\" d=\"" A_D "\"/>"));
    memcpy(big + sizeof(big) - 8, "</svg>\n", 8);
    /* 600 path commands, past the reader's 512 */
    size_t n = (size_t)snprintf(many, sizeof(many), "%s", HEAD24 "<path class=\"s0\" d=\"m2 2");
    for (int i = 0; i < 600 && n + 8 < sizeof(many); i++) {
        n += (size_t)snprintf(many + n, sizeof(many) - n, "h0.01");
    }
    snprintf(many + n, sizeof(many) - n, "z\"/></svg>");
    const char *kBad[] = {
        /* an element that draws */
        HEAD24 "<circle cx=\"12\" cy=\"12\" r=\"4\"/><path class=\"s0\" d=\"" A_D "\"/></svg>",
        /* a transform */
        HEAD24 "<g transform=\"rotate(45)\"><path class=\"s0\" d=\"" A_D "\"/></g></svg>",
        /* an unknown command (an arc) */
        HEAD24 "<path class=\"s0\" d=\"m2 2h20v20a10 10 0 0 1-20 0z\"/></svg>",
        /* no viewBox */
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\"><path d=\"" A_D
        "\"/></svg>",
        /* nine paths, past the reader's eight */
        HEAD24 NINE_PATHS "</svg>",
        /* a style property the reader does not draw */
        "<svg viewBox=\"0 0 24 24\"><style>.s0 { fill: #fff; opacity: 0.5 }</style><path "
        "class=\"s0\" d=\"" A_D "\"/></svg>",
        /* a fill attribute on the path */
        HEAD24 "<path class=\"s0\" fill=\"#fff\" d=\"" A_D "\"/></svg>",
        /* not closed */
        HEAD24 "<path class=\"s0\" d=\"" A_D "\"/>",
        /* a viewBox too small to scale (its outline would leave the
           rasteriser's floats) */
        "<svg viewBox=\"0 0 1e-36 1e-36\"><style>.s0 { fill: #fff }</style><path class=\"s0\" "
        "d=\"" A_D "\"/></svg>",
        big,
        many,
    };
    const int nBad = (int)(sizeof(kBad) / sizeof(kBad[0]));
    for (int i = 0; i < nBad; i++) {
        CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, kBad[i]) == 0, "broken file %d refused", i);
        const char *why = pad_glyphs_piece_error(ICO_PAD_GLYPHS_XBOX, CROSS);
        CHECK(why && why[0], "broken file %d: a reason", i);
        fprintf(stderr, "pad_glyphs_test: broken file %d: %s\n", i, why ? why : "(none)");
        CHECK(!pad_glyphs_piece_valid(ICO_PAD_GLYPHS_XBOX, CROSS), "broken file %d: invalid", i);
        CHECK(pad_glyphs_set_complete(ICO_PAD_GLYPHS_XBOX) == 0, "broken file %d: Xbox incomplete",
              i);
        CHECK(pad_glyphs_set_complete(ICO_PAD_GLYPHS_NINTENDO) == 1, "the other sets stay");
        int w = 0, h = 0;
        CHECK(pad_glyphs_raster_size(ICO_PAD_GLYPHS_XBOX, CROSS, 24, &w, &h) == -1,
              "an invalid piece is not drawn");
        pad_glyphs_set_style(ICO_PAD_GLYPHS_XBOX);
        CHECK(pad_glyphs_style() == ICO_PAD_GLYPHS_PLAYSTATION && !pad_glyphs_active(),
              "broken file %d: the incomplete set cannot be in force", i);
    }
    CHECK(big[0] == '<' && strlen(big) > 8192, "the big file is past the bound");
    /* the embedded file back: complete, and the style can be set */
    CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, NULL) == 1, "xbox/cross.svg back");
    CHECK(pad_glyphs_set_complete(ICO_PAD_GLYPHS_XBOX) == 1, "Xbox complete again");
    pad_glyphs_set_style(ICO_PAD_GLYPHS_XBOX);
    CHECK(pad_glyphs_style() == ICO_PAD_GLYPHS_XBOX && pad_glyphs_active(), "Xbox in force");
    /* a set made incomplete while in force stops at once */
    CHECK(load(ICO_PAD_GLYPHS_XBOX, R2, kBad[0]) == 0, "R2 broken");
    CHECK(pad_glyphs_style() == ICO_PAD_GLYPHS_PLAYSTATION && !pad_glyphs_active(),
          "the style in force falls back to PlayStation");
    CHECK(load(ICO_PAD_GLYPHS_XBOX, R2, NULL) == 1, "xbox/r2.svg back");
    pad_glyphs_set_style(ICO_PAD_GLYPHS_NINTENDO);
    CHECK(pad_glyphs_style() == ICO_PAD_GLYPHS_NINTENDO && pad_glyphs_active(), "Nintendo");
    pad_glyphs_set_style(ICO_PAD_GLYPHS_COUNT);
    CHECK(pad_glyphs_style() == ICO_PAD_GLYPHS_PLAYSTATION, "a style out of range");
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
    CHECK(!pad_glyphs_active(), "PlayStation draws no art of its own");
    /* a broken stick press: the set stays complete and in force, without
       that picture (its word instead) */
    CHECK(load(ICO_PAD_GLYPHS_XBOX, L3, kBad[0]) == 0, "xbox/l3.svg broken");
    CHECK(pad_glyphs_set_complete(ICO_PAD_GLYPHS_XBOX) == 1, "Xbox complete without its L3");
    pad_glyphs_set_style(ICO_PAD_GLYPHS_XBOX);
    CHECK(pad_glyphs_active() && !pad_glyphs_has(L3) && pad_glyphs_has(R3) && pad_glyphs_has(CROSS),
          "Xbox in force, R3 but no L3 picture");
    CHECK(load(ICO_PAD_GLYPHS_XBOX, L3, NULL) == 1 && pad_glyphs_has(L3), "xbox/l3.svg back");
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
}

/* every valid piece at the atlases' heights, the stick presses at every
   height up to the largest (an abort in the rasteriser ends the program:
   the failure is the ctest's) */
/* The atlas the menus upload (pad_glyphs_atlas_cpu): with Xbox's set at
   48 rows all ten pieces it ships have ink and pixels (no Select); an L3 raster that fails
   leaves L3 out alone (no ink, its cell's texels clear) and keeps the eight
   and R3; a Cross raster that fails drops the atlas. */
static void testAtlasCpu(void)
{
    PadGlyphsAtlasCpu a;
    int x, y, inked = 0;

    CHECK(pad_glyphs_atlas_cpu(ICO_PAD_GLYPHS_XBOX, 48, &a) == 1 && a.rgba != NULL, "atlas 48");
    for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
        CHECK(ships(ICO_PAD_GLYPHS_XBOX, g) == (a.inkW[g] > 0.0f && a.inkH[g] > 0.0f),
              "atlas 48: piece %d has ink where the set ships it", g);
    }
    const int lx = a.cellX[L3], ly = a.cellY[L3], lw = (int)a.inkW[L3], lh = (int)a.inkH[L3];
    for (y = 0; y < lh; y++) {
        for (x = 0; x < lw; x++) {
            inked += a.rgba[((size_t)(ly + y) * (size_t)a.texW + (size_t)(lx + x)) * 4 + 3] != 0;
        }
    }
    CHECK(inked > 0, "atlas 48: L3's cell drawn");
    free(a.rgba);
    pad_glyphs__test_fail_raster(L3);
    CHECK(pad_glyphs_atlas_cpu(ICO_PAD_GLYPHS_XBOX, 48, &a) == 1, "L3 failed: the atlas kept");
    CHECK(a.inkW[L3] == 0.0f && a.inkH[L3] == 0.0f, "L3 failed: no ink, its word");
    CHECK(a.inkW[CROSS] > 0.0f && a.inkW[R2] > 0.0f && a.inkW[R3] > 0.0f, "the others kept");
    inked = 0;
    for (y = 0; y < lh; y++) {
        for (x = 0; x < lw; x++) {
            inked += a.rgba[((size_t)(ly + y) * (size_t)a.texW + (size_t)(lx + x)) * 4 + 3] != 0;
        }
    }
    CHECK(inked == 0, "L3 failed: its cell clear");
    free(a.rgba);
    pad_glyphs__test_fail_raster(CROSS);
    CHECK(pad_glyphs_atlas_cpu(ICO_PAD_GLYPHS_XBOX, 48, &a) == 0, "Cross failed: no atlas");
    free(a.rgba);
    pad_glyphs__test_fail_raster(-1);
}

static void testEveryHeight(void)
{
    static const int kBuckets[9] = {16, 24, 32, 48, 64, 96, 128, 192, 256};
    int n = 0, bad = 0;
    /* the CPU raster's range is the atlases' (1 .. 256), the heights this
       sweep checks; past it a raster is refused, not attempted (the Xbox
       RB tripped the rasteriser's check at 981 rows) */
    {
        int w = 0, h = 0;
        CHECK(pad_glyphs_raster_size(ICO_PAD_GLYPHS_XBOX, R1, 256, &w, &h) == 0 && h > 0,
              "256 rows: in range");
        CHECK(pad_glyphs_raster_size(ICO_PAD_GLYPHS_XBOX, R1, 257, &w, &h) == -1 &&
                  pad_glyphs_raster_size(ICO_PAD_GLYPHS_XBOX, R1, 981, &w, &h) == -1,
              "257 and 981 rows: refused");
        CHECK(pad_glyphs_bucket(100000) == 256, "the largest atlas is 256 rows");
    }
    int want = 0;
    for (int s = ICO_PAD_GLYPHS_XBOX; s < ICO_PAD_GLYPHS_COUNT; s++) {
        for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
            /* every height for each stick press and Select but the
               copies: the first Xbox's, the Ouya's, the Xbox One / Series
               set's, the Amazon Luna set's and the NVIDIA SHIELD set's
               stick presses (the Xbox set's two files again,
               testSticks: the same ink) and the Wii sets' Minus (the
               Nintendo set's file, testSelects) */
            const int copyK =
                g < SELECT && (s == ICO_PAD_GLYPHS_FIRST_XBOX || s == ICO_PAD_GLYPHS_OUYA ||
                               s == ICO_PAD_GLYPHS_XBOX_ONE || s == ICO_PAD_GLYPHS_LUNA ||
                               s == ICO_PAD_GLYPHS_SHIELD);
            const int copyS =
                g == SELECT && (s == ICO_PAD_GLYPHS_WII_CLASSIC || s == ICO_PAD_GLYPHS_WII_REMOTE ||
                                s == ICO_PAD_GLYPHS_WII_CLASSIC_PRO);
            const int every = g >= PAD_GLYPHS_REQUIRED && !copyK && !copyS;
            want += ships(s, g) ? (every ? 256 : 9) : 0;
            if (!pad_glyphs_piece_valid(s, g)) {
                continue;
            }
            for (int k = 0; k < (every ? 256 : 9); k++) {
                const int rows = every ? k + 1 : kBuckets[k];
                int w = 0, h = 0;
                if (pad_glyphs_raster_size(s, g, rows, &w, &h) != 0) {
                    bad++;
                    continue;
                }
                uint8_t *p = calloc((size_t)w * (size_t)h, 4);
                if (!p || pad_glyphs_raster(s, g, rows, p, w * 4) != 0) {
                    bad++;
                } else {
                    for (int i = 0; i < w * h; i++) {
                        bad += p[4 * i + 3] > OPAQUE;
                    }
                }
                free(p);
                n++;
            }
        }
    }
    CHECK(bad == 0 && n == want && n > 8 * 3 * 9 + 2 * 2 * 256, "%d rasters (%d), %d bad", n, want,
          bad);
}

/* pad_glyphs_has with each style in force; the Xbox, Nintendo, first
   Xbox, Ouya, Xbox One / Series, Amazon Luna and NVIDIA SHIELD LS and RS
   are the same two files */
static void testSticks(void)
{
    for (int s = 0; s < ICO_PAD_GLYPHS_COUNT; s++) {
        pad_glyphs_set_style(s);
        CHECK(pad_glyphs_style() == s, "%s in force", pad_glyphs_style_name(s));
        for (int g = -1; g <= PAD_GLYPHS_PIECES; g++) {
            const int want = ships(s, g);
            CHECK(pad_glyphs_has(g) == want, "%s: has(%d) %d, not %d", pad_glyphs_style_name(s), g,
                  pad_glyphs_has(g), want);
        }
    }
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
    CHECK(PAD_GLYPHS_L3 == L3 && PAD_GLYPHS_R3 == R3 && PAD_GLYPHS_SELECT == SELECT &&
              PAD_GLYPHS_PIECES == 11 && PAD_GLYPHS_REQUIRED == 8,
          "the stick presses are pieces 8 and 9, Select 10");
    for (int g = L3; g <= R3; g++) {
        float a[4], b[4];
        CHECK(pad_glyphs_ink_box(ICO_PAD_GLYPHS_XBOX, g, a) &&
                  pad_glyphs_ink_box(ICO_PAD_GLYPHS_NINTENDO, g, b) && memcmp(a, b, sizeof(a)) == 0,
              "piece %d: the same file in both sets", g);
        CHECK(pad_glyphs_ink_box(ICO_PAD_GLYPHS_FIRST_XBOX, g, b) && memcmp(a, b, sizeof(a)) == 0,
              "piece %d: the first Xbox's the Xbox file", g);
        CHECK(pad_glyphs_ink_box(ICO_PAD_GLYPHS_OUYA, g, b) && memcmp(a, b, sizeof(a)) == 0,
              "piece %d: the Ouya's the Xbox file", g);
        CHECK(pad_glyphs_ink_box(ICO_PAD_GLYPHS_XBOX_ONE, g, b) && memcmp(a, b, sizeof(a)) == 0,
              "piece %d: the Xbox One / Series set's the Xbox file", g);
        CHECK(pad_glyphs_ink_box(ICO_PAD_GLYPHS_LUNA, g, b) && memcmp(a, b, sizeof(a)) == 0,
              "piece %d: the Amazon Luna set's the Xbox file", g);
        CHECK(pad_glyphs_ink_box(ICO_PAD_GLYPHS_SHIELD, g, b) && memcmp(a, b, sizeof(a)) == 0,
              "piece %d: the NVIDIA SHIELD set's the Xbox file", g);
        CHECK(pad_glyphs_height(ICO_PAD_GLYPHS_XBOX, g) == 1.0f, "piece %d: a capital", g);
    }
}

/* ---- every piece of the first three sets as it always was (their Select
   pictures, added on 17 December 2026, apart): the FNV-1a of
   its raster's width, height and texels at 24 and 96 rows (style, glyph, at
   24, at 96), taken by this function from the reader before it read
   gradients and two paths (the files of one path are drawn by the same
   arithmetic since; more paths, shared rules and open subpaths changed
   none of them).  The Wii Classic Controller's l2 and r2 (3, 6 and 3, 7)
   are the contributor's lowercase Zl and Zr files, which replaced the ZL
   and ZR there: their values were taken from them with the reader as it
   is now (the ZL and ZR's, still the Nintendo set's 2, 6 and 2, 7, were
   0x712e3ba5 0x1d3f3d92 and 0x2825fa70 0x350867e5 there).  Its l1 and r1
   (3, 4 and 3, 5) are the pressed L and R since the contributor's
   correction of 12 December 2026 (testClassicShoulders checks them against
   the full-pull pictures); their old values, the plain L and R, are the
   Wii Classic Controller Pro's (11, 4 and 11, 5) and the Nintendo set's
   (2, 4 and 2, 5). */
static const struct {
    int style, glyph;
    unsigned at24, at96;
} kOldHash[] = {
    {1, 0, 0xdd350f29u, 0x073ada5cu},
    {1, 1, 0x101ecbc8u, 0xe8dab0d4u},
    {1, 2, 0x5e31de52u, 0xf2ea3d38u},
    {1, 3, 0x946e33c2u, 0xec4186c6u},
    {1, 4, 0x377fe1adu, 0xf07986b5u},
    {1, 5, 0x6976a3a2u, 0x8263fb08u},
    {1, 6, 0xc82463cau, 0x4b24c4ecu},
    {1, 7, 0xe9b5e565u, 0x0109176fu},
    {1, 8, 0x6638f78eu, 0x71195700u},
    {1, 9, 0xe1b30fbfu, 0x5db0abceu},
    {2, 0, 0x179bccb4u, 0x9f12ba34u},
    {2, 1, 0x78963de6u, 0x3691eaceu},
    {2, 2, 0xf524c65cu, 0xfcd2190cu},
    {2, 3, 0x9ecb3053u, 0x821376f0u},
    {2, 4, 0x4820729du, 0x75e6eac6u},
    {2, 5, 0x8020a372u, 0x65fc9b1fu},
    {2, 6, 0x712e3ba5u, 0x1d3f3d92u},
    {2, 7, 0x2825fa70u, 0x350867e5u},
    {2, 8, 0x6638f78eu, 0x71195700u},
    {2, 9, 0xe1b30fbfu, 0x5db0abceu},
    {3, 0, 0xdfc44d48u, 0xe713eb7eu},
    {3, 1, 0xea6e3442u, 0xdb95917bu},
    {3, 2, 0xa549bf0bu, 0xd4842a8cu},
    {3, 3, 0x31d69309u, 0x9ca9af1cu},
    {3, 6, 0x2f84f3c4u, 0x63764975u},
    {3, 7, 0x8744d521u, 0xd16e9a0fu},
    /* the Wii Classic Controller Pro (11): the Wii Classic Controller's
       files as they were before its L1 and R1 became the pressed L and R
       (testClassicShoulders), the same texels */
    {11, 0, 0xdfc44d48u, 0xe713eb7eu},
    {11, 1, 0xea6e3442u, 0xdb95917bu},
    {11, 2, 0xa549bf0bu, 0xd4842a8cu},
    {11, 3, 0x31d69309u, 0x9ca9af1cu},
    {11, 4, 0x4820729du, 0x75e6eac6u},
    {11, 5, 0x8020a372u, 0x65fc9b1fu},
    {11, 6, 0x2f84f3c4u, 0x63764975u},
    {11, 7, 0x8744d521u, 0xd16e9a0fu},
};

static unsigned fnv(const uint8_t *p, size_t n, unsigned h)
{
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static unsigned rasterHash(int style, int glyph, int rows)
{
    int w = 0, h = 0;
    if (pad_glyphs_raster_size(style, glyph, rows, &w, &h) != 0) {
        return 0;
    }
    uint8_t *p = calloc((size_t)w * (size_t)h, 4);
    unsigned x = 0;
    if (p && pad_glyphs_raster(style, glyph, rows, p, w * 4) == 0) {
        x = 2166136261u;
        x = fnv((const uint8_t *)&w, sizeof(w), x);
        x = fnv((const uint8_t *)&h, sizeof(h), x);
        x = fnv(p, (size_t)w * (size_t)h * 4, x);
    }
    free(p);
    return x;
}

static void testOldPieces(void)
{
    const int n = (int)(sizeof(kOldHash) / sizeof(kOldHash[0]));
    int same = 0;
    for (int i = 0; i < n; i++) {
        const unsigned a = rasterHash(kOldHash[i].style, kOldHash[i].glyph, 24);
        const unsigned b = rasterHash(kOldHash[i].style, kOldHash[i].glyph, 96);
        CHECK(
            a == kOldHash[i].at24 && b == kOldHash[i].at96,
            "%s piece %d: texels changed (24 rows 0x%08x, not 0x%08x; 96 rows 0x%08x, not 0x%08x)",
            pad_glyphs_style_name(kOldHash[i].style), kOldHash[i].glyph, a, kOldHash[i].at24, b,
            kOldHash[i].at96);
        same += a == kOldHash[i].at24 && b == kOldHash[i].at96;
    }
    CHECK(n == 34 && same == n, "%d of %d set pieces as before", same, n);
    CHECK(ICO_PAD_GLYPHS_WII_CLASSIC_PRO == 11 && ICO_PAD_GLYPHS_N64 == 12 &&
              ICO_PAD_GLYPHS_XBOX_ONE == 13 && ICO_PAD_GLYPHS_STADIA == 14 &&
              ICO_PAD_GLYPHS_LUNA == 15 && ICO_PAD_GLYPHS_FIRE == 16 && ICO_PAD_GLYPHS_PS4 == 17 &&
              ICO_PAD_GLYPHS_SHIELD == 18 && ICO_PAD_GLYPHS_COUNT == 19,
          "the styles' numbers (the Pro's in the table; appended, none renumbered)");
}

/* ---- the full-pull pictures (port/assets/buttons/stages/, by MesaBlack):
   a letter (.s0: fill #e1e1e1, a black stroke 4 wide under it) and a burst
   (.s1: fill url(#g1), evenodd) over its foot, on a 32 x 24 viewBox.  The
   gradient: radialGradient cx 0 cy 0 r 1, userSpaceOnUse, matrix(0, 20,
   -20, 0, 16, 28): its unit circle is the circle of radius 20 about (16,
   28) in user units, so t = |p - (16, 28)| / 20, #ffa300 at 0 to #ff5800
   at 1 (green 163 to 88).  The burst "m32 19l-4 5h-24l-4-5 7 2-1-4 7 4 3-5
   3 5 7-4-1 4z": the points (32, 19) (28, 24) (4, 24) (0, 19) (7, 21) (6,
   17) (13, 21) (16, 16) (19, 21) (26, 17) (25, 21), its band y 21 .. 24
   whole, its tips at (0, 19) and (32, 19).  The L "m8 22v-18h4.23v15.46
   h12.77v2.54z": the stem x 8 .. 12.23 from y 4, the foot y 19.46 .. 22 to
   x 25; its stroke 2 out (square corners: miters to (6, 2)).  The R: the
   stem x 6.5 .. 10.02 (its bowl's hole from x 10.02).  Both inks: the
   burst's 0 .. 32 across, the stroke's top y 2 to the viewBox's foot 24. */
#define FP_SVG "<svg version=\"1.2\" xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 32 24\">"
#define FP_UNITS "gradientUnits=\"userSpaceOnUse\""
#define FP_XF "gradientTransform=\"matrix(0,20,-20,0,16,28)\""
#define FP_STOPS                                                                                   \
    "<stop offset=\"0\" stop-color=\"#ffa300\"/><stop offset=\"1\" stop-color=\"#ff5800\"/>"
#define FP_GRAD(units, xf, stops)                                                                  \
    "<radialGradient id=\"g1\" cx=\"0\" cy=\"0\" r=\"1\" " units " " xf ">" stops                  \
    "</radialGradient>"
#define FP_DEFS "<defs>" FP_GRAD(FP_UNITS, FP_XF, FP_STOPS) "</defs>"
/* a linear gradient from (0, 0) to (1, 0) through the matrix xf (the
   touchpad's form: ps4/select.svg) */
#define FP_LIN(xf)                                                                                 \
    "<linearGradient id=\"g1\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"0\" " FP_UNITS                      \
    " gradientTransform=\"" xf "\">" FP_STOPS "</linearGradient>"
#define FP_STYLE                                                                                   \
    "<style>.s0 { fill: #e1e1e1;stroke: #000000;paint-order:stroke fill markers;"                  \
    "stroke-miterlimit:100;stroke-width: 4 } .s1 { fill: url(#g1) }</style>"
#define FP_L "<path class=\"s0\" d=\"m8 22v-18h4.23v15.46h12.77v2.54z\"/>"
#define FP_BURST                                                                                   \
    "<path fill-rule=\"evenodd\" class=\"s1\" d=\"m32 19l-4 5h-24l-4-5 7 2-1-4 7 4 3-5 3 5 7-4-1 " \
    "4z\"/>"
#define FP_END "</svg>"

enum { SRC_L = PAD_GLYPHS_SRC_L_FULL, SRC_R = PAD_GLYPHS_SRC_R_FULL };

static Img rasterSrc(int src, int rows)
{
    Img im = {0, 0, 0.0f, 0.0f, 1.0f, NULL};
    float box[4];
    if (!pad_glyphs_source_ink_box(src, box) ||
        pad_glyphs_source_raster_size(src, rows, &im.w, &im.h) != 0) {
        CHECK(0, "source %d: raster_size at %d refused", src, rows);
        return im;
    }
    im.x0 = box[0];
    im.y0 = box[1];
    im.s = (float)rows / (box[3] - box[1]); /* its ink is one lettering height */
    im.p = malloc((size_t)im.w * (size_t)im.h * 4);
    if (!im.p || pad_glyphs_source_raster(src, rows, im.p, im.w * 4) != 0) {
        CHECK(0, "source %d: raster at %d failed", src, rows);
        free(im.p);
        im.p = NULL;
    }
    return im;
}

/* the gradient at the centre of the texel holding user point (ux, uy) */
static void gradExpect(const Img *im, float ux, float uy, int rgb[3])
{
    const int x = (int)floorf((ux - im->x0) * im->s), y = (int)floorf((uy - im->y0) * im->s);
    const double cx = im->x0 + (x + 0.5) / im->s, cy = im->y0 + (y + 0.5) / im->s;
    double t = hypot(cx - 16.0, cy - 28.0) / 20.0;
    t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
    rgb[0] = 255;
    rgb[1] = (int)lround(163.0 + (88.0 - 163.0) * t);
    rgb[2] = 0;
}

/* within one step of rgb in every channel */
static int near(const uint8_t *t, const int rgb[3])
{
    return abs(t[0] - rgb[0]) <= 1 && abs(t[1] - rgb[1]) <= 1 && abs(t[2] - rgb[2]) <= 1;
}

/* green's distance to #ffa300 (163) is below its distance to #ff5800 (88) */
static int nearerCentre(const uint8_t *t)
{
    return abs(t[1] - 163) < abs(t[1] - 88);
}

static void testFullPull(int rows)
{
    for (int src = SRC_L; src <= SRC_R; src++) {
        CHECK(pad_glyphs_source_valid(src), "%s: read (%s)", pad_glyphs_source_name(src),
              pad_glyphs_source_error(src) ? pad_glyphs_source_error(src) : "");
        float box[4] = {0, 0, 0, 0};
        CHECK(pad_glyphs_source_ink_box(src, box) && fabsf(box[0]) < 0.02f &&
                  fabsf(box[1] - 2.0f) < 0.02f && fabsf(box[2] - 32.0f) < 0.02f &&
                  fabsf(box[3] - 24.0f) < 0.02f,
              "%s: the ink box %.3f,%.3f-%.3f,%.3f (0,2-32,24)", pad_glyphs_source_name(src),
              (double)box[0], (double)box[1], (double)box[2], (double)box[3]);
        Img im = rasterSrc(src, rows);
        CHECK(im.h == rows && im.w == (int)ceilf(32.0f * (float)rows / 22.0f - 1e-3f),
              "%s at %d rows: %d x %d", pad_glyphs_source_name(src), rows, im.w, im.h);
        if (!im.p) {
            continue;
        }
        /* the letter's grey inside its stem, its black stroke just left */
        const float stemX = src == SRC_L ? 10.0f : 8.0f, strokeX = src == SRC_L ? 7.0f : 5.5f;
        CHECK(isColour(at(&im, stemX, 10.0f), 0xe1e1e1, OPAQUE), "%s %d: the stem's grey",
              pad_glyphs_source_name(src), rows);
        CHECK(isColour(at(&im, strokeX, 10.0f), 0x000000, OPAQUE), "%s %d: the stroke's black",
              pad_glyphs_source_name(src), rows);
        /* the burst under the letter's foot, near the gradient's centre
           (t 0.25 at (16, 23)): the gradient's colour there, nearer
           #ffa300 than #ff5800 */
        int want[3];
        const uint8_t *t = at(&im, 16.0f, 23.0f);
        gradExpect(&im, 16.0f, 23.0f, want);
        CHECK(t[3] == OPAQUE && near(t, want) && nearerCentre(t),
              "%s %d: the burst at (16, 23) %02x%02x%02x a %d, not %02x%02x%02x",
              pad_glyphs_source_name(src), rows, t[0], t[1], t[2], t[3], want[0], want[1], want[2]);
        /* near the rim (the left tip, t 0.88): nearer #ff5800, partly
           covered (straight colour: its colour the gradient's all the same) */
        t = at(&im, 0.6f, 19.45f);
        gradExpect(&im, 0.6f, 19.45f, want);
        CHECK(t[3] > 0 && near(t, want) && !nearerCentre(t),
              "%s %d: the burst's tip %02x%02x%02x a %d, not %02x%02x%02x",
              pad_glyphs_source_name(src), rows, t[0], t[1], t[2], t[3], want[0], want[1], want[2]);
        /* over the letter's foot (inside both): the burst, painted second */
        const float footX = src == SRC_L ? 10.0f : 8.0f;
        t = at(&im, footX, 21.5f);
        gradExpect(&im, footX, 21.5f, want);
        CHECK(t[3] == OPAQUE && near(t, want) && !isColour(t, 0xe1e1e1, -1),
              "%s %d: the burst over the letter's foot %02x%02x%02x", pad_glyphs_source_name(src),
              rows, t[0], t[1], t[2]);
        /* nothing at the top right corner; no alpha past 0x80 */
        CHECK(px(&im, im.w - 1, 0)[3] == 0, "%s %d: the top right corner clear",
              pad_glyphs_source_name(src), rows);
        int over = 0;
        for (int i = 0; i < im.w * im.h; i++) {
            over += im.p[4 * i + 3] > OPAQUE;
        }
        CHECK(over == 0, "%s %d: alpha within 0x80", pad_glyphs_source_name(src), rows);
        freeImg(&im);
    }
}

/* the reader's new forms through a set piece's test entry: what it takes
   and, with a named reason, what it refuses */
static void testLayersRead(void)
{
    static const char *kGood[] = {
        FP_SVG FP_DEFS FP_STYLE FP_L FP_BURST FP_END,
        /* no transform (the identity), the centre and radius in user units */
        FP_SVG "<defs><radialGradient id=\"g1\" cx=\"16\" cy=\"28\" r=\"20\" " FP_UNITS ">" FP_STOPS
               "</radialGradient></defs>" FP_STYLE FP_L FP_BURST FP_END,
        /* four stops, two at one offset */
        FP_SVG "<defs>" FP_GRAD(
            FP_UNITS, FP_XF,
            "<stop offset=\"0\" stop-color=\"#ffa300\"/><stop offset=\"0.5\" "
            "stop-color=\"#ff0000\"/><stop offset=\"0.5\" stop-color=\"#0f0\"/>"
            "<stop offset=\"1\" stop-color=\"#ff5800\"/>") "</defs>" FP_STYLE FP_L FP_BURST FP_END,
        /* three paths, two of them on one rule (the gradient's) */
        FP_SVG FP_DEFS FP_STYLE FP_L FP_BURST FP_BURST FP_END,
        /* a linear gradient up the burst, the foot (16, 24) to (16, 4):
           with its vector in user units (the identity), then the unit
           vector through matrix(0,-20,20,0,16,24) (the same line) */
        FP_SVG "<defs><linearGradient id=\"g1\" x1=\"16\" y1=\"24\" x2=\"16\" y2=\"4\" " FP_UNITS
               ">" FP_STOPS "</linearGradient></defs>" FP_STYLE FP_L FP_BURST FP_END,
        FP_SVG "<defs>" FP_LIN("matrix(0,-20,20,0,16,24)") "</defs>" FP_STYLE FP_L FP_BURST FP_END,
    };
    for (int i = 0; i < (int)(sizeof(kGood) / sizeof(kGood[0])); i++) {
        CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, kGood[i]) == 1, "good file %d read: %s", i,
              pad_glyphs_piece_error(ICO_PAD_GLYPHS_XBOX, CROSS));
    }
    /* the matrix and the identity forms: the same texels */
    load(ICO_PAD_GLYPHS_XBOX, CROSS, kGood[0]);
    Img a = raster(ICO_PAD_GLYPHS_XBOX, CROSS, 48);
    load(ICO_PAD_GLYPHS_XBOX, CROSS, kGood[1]);
    Img b = raster(ICO_PAD_GLYPHS_XBOX, CROSS, 48);
    CHECK(a.p && b.p && differences(&a, &b) == 0, "matrix and identity gradients alike (%d)",
          differences(&a, &b));
    freeImg(&a);
    freeImg(&b);
    /* the linear forms: the same texels, and the colour along the vector
       (t = (24 - y) / 20: #ffa300 at the foot to #ff5800 at y 4; the
       burst's band at y 23 near the foot's green 163, its middle tip at y
       17.6 a third of the way, green 139) */
    load(ICO_PAD_GLYPHS_XBOX, CROSS, kGood[4]);
    a = raster(ICO_PAD_GLYPHS_XBOX, CROSS, 48);
    load(ICO_PAD_GLYPHS_XBOX, CROSS, kGood[5]);
    b = raster(ICO_PAD_GLYPHS_XBOX, CROSS, 48);
    CHECK(a.p && b.p && differences(&a, &b) == 0, "matrix and identity linear gradients alike (%d)",
          differences(&a, &b));
    {
        const uint8_t *lo = at(&a, 16.0f, 23.0f), *hi = at(&a, 16.0f, 17.6f);
        CHECK(lo[0] == 255 && lo[2] == 0 && abs(lo[1] - 159) <= 3 && hi[0] == 255 && hi[2] == 0 &&
                  abs(hi[1] - 139) <= 3,
              "the linear gradient along its vector: green %d at y 23 (159), %d at y 17.6 (139)",
              lo[1], hi[1]);
    }
    freeImg(&a);
    freeImg(&b);

    static const struct {
        const char *svg, *why;
    } kBad[] = {
        {FP_SVG "<defs><linearGradient id=\"g1\" " FP_UNITS ">" FP_STOPS
                "</linearGradient></defs>" FP_STYLE FP_L FP_BURST FP_END,
         "x2 is required"},
        {FP_SVG "<defs><linearGradient id=\"g1\" x1=\"3\" x2=\"3\" " FP_UNITS ">" FP_STOPS
                "</linearGradient></defs>" FP_STYLE FP_L FP_BURST FP_END,
         "vector has no length"},
        {FP_SVG "<defs><linearGradient id=\"g1\" x2=\"100%\" " FP_UNITS ">" FP_STOPS
                "</linearGradient></defs>" FP_STYLE FP_L FP_BURST FP_END,
         "the gradient's x2 is not a number"},
        {FP_SVG "<defs><linearGradient id=\"g1\" x2=\"1\" r=\"4\" " FP_UNITS ">" FP_STOPS
                "</linearGradient></defs>" FP_STYLE FP_L FP_BURST FP_END,
         "the attribute r on <linearGradient>"},
        {FP_SVG "<defs><radialGradient id=\"g1\" cx=\"0\" cy=\"0\" r=\"1\" x2=\"1\" " FP_UNITS
                ">" FP_STOPS "</radialGradient></defs>" FP_STYLE FP_L FP_BURST FP_END,
         "the attribute x2 on <radialGradient>"},
        {FP_SVG "<defs>" FP_GRAD("gradientUnits=\"objectBoundingBox\"", FP_XF,
                                 FP_STOPS) "</defs>" FP_STYLE FP_L FP_BURST FP_END,
         "objectBoundingBox"},
        {FP_SVG "<defs>" FP_GRAD("", FP_XF, FP_STOPS) "</defs>" FP_STYLE FP_L FP_BURST FP_END,
         "not userSpaceOnUse"},
        {FP_SVG FP_DEFS FP_STYLE FP_L FP_L FP_L FP_L FP_L FP_L FP_L FP_L FP_BURST FP_END,
         "more than 8 <path>s"},
        {FP_SVG FP_DEFS
         "<style>.s0 { fill: #e1e1e1 } .s1 { fill: url(#g2) }</style>" FP_L FP_BURST FP_END,
         "url(#g2) names no gradient"},
        {FP_SVG
         "<defs>" FP_GRAD(FP_UNITS, FP_XF,
                          "<stop offset=\"0.6\" stop-color=\"#ffa300\"/><stop offset=\"0.4\" "
                          "stop-color=\"#ff5800\"/>") "</defs>" FP_STYLE FP_L FP_BURST FP_END,
         "stops descend"},
        {FP_SVG "<defs id=\"d\">" FP_GRAD(FP_UNITS, FP_XF,
                                          FP_STOPS) "</defs>" FP_STYLE FP_L FP_BURST FP_END,
         "the attribute id on <defs>"},
        {FP_SVG "<defs>" FP_GRAD(FP_UNITS, FP_XF,
                                 "<stop offset=\"0\" stop-color=\"#fff\"/><stop offset=\"0.25\" "
                                 "stop-color=\"#fff\"/><stop offset=\"0.5\" stop-color=\"#fff\"/>"
                                 "<stop offset=\"0.75\" stop-color=\"#fff\"/><stop offset=\"1\" "
                                 "stop-color=\"#fff\"/>") "</defs>" FP_STYLE FP_L FP_BURST FP_END,
         "more than 4 gradient stops"},
        {FP_SVG "<defs>" FP_GRAD(
             FP_UNITS, FP_XF,
             "<stop offset=\"0\" stop-color=\"#fff\"/>") "</defs>" FP_STYLE FP_L FP_BURST FP_END,
         "has 1 stop "},
        {FP_SVG "<defs>" FP_GRAD(FP_UNITS, "gradientTransform=\"rotate(90)\"",
                                 FP_STOPS) "</defs>" FP_STYLE FP_L FP_BURST FP_END,
         "matrix(a,b,c,d,e,f)"},
        {FP_SVG "<defs>" FP_GRAD(FP_UNITS, "gradientTransform=\"matrix(0,0,0,0,16,28)\"",
                                 FP_STOPS) "</defs>" FP_STYLE FP_L FP_BURST FP_END,
         "cannot be inverted"},
        {FP_SVG "<defs>" FP_GRAD(FP_UNITS, FP_XF,
                                 "<stop offset=\"0\" stop-color=\"#fff\"/><stop offset=\"50%\" "
                                 "stop-color=\"#000\"/>") "</defs>" FP_STYLE FP_L FP_BURST FP_END,
         "a stop's offset"},
        {FP_SVG "<defs>" FP_GRAD(FP_UNITS, FP_XF,
                                 "<stop offset=\"0\" stop-color=\"#fff\"/><stop offset=\"1.5\" "
                                 "stop-color=\"#000\"/>") "</defs>" FP_STYLE FP_L FP_BURST FP_END,
         "a stop's offset"},
        {FP_SVG "<defs>" FP_GRAD(FP_UNITS, FP_XF,
                                 "<stop offset=\"0\" stop-color=\"#fff\"/><stop offset=\"1\" "
                                 "stop-color=\"none\"/>") "</defs>" FP_STYLE FP_L FP_BURST FP_END,
         "a stop's colour"},
        {FP_SVG FP_DEFS
         "<style>.s0 { fill: #e1e1e1 } .s1 { fill: url(#g1) } .s2 { fill: #000 } .s3 { fill: #000 "
         "} .s4 { fill: #000 } .s5 { fill: #000 } .s6 { fill: #000 }</style>" FP_L FP_BURST FP_END,
         "more than 6 style rules"},
        {FP_SVG FP_DEFS FP_STYLE FP_L FP_END, "the style rule .s1 that no path names"},
        {FP_SVG FP_DEFS "<style>.s0 { fill: #e1e1e1 }</style>" FP_L FP_END,
         "a gradient that no style rule names"},
        {FP_SVG FP_DEFS
         "<style>.s0 { fill: #e1e1e1 } .s1 { fill: #fff; stroke: url(#g1) }</style>" FP_L FP_BURST
             FP_END,
         "the stroke colour"},
        {FP_SVG
         "<defs><stop offset=\"0\" stop-color=\"#fff\"/></defs>" FP_STYLE FP_L FP_BURST FP_END,
         "other than a gradient in <defs>"},
        {FP_SVG FP_GRAD(FP_UNITS, FP_XF, FP_STOPS) FP_STYLE FP_L FP_BURST FP_END,
         "a gradient outside <defs>"},
        {FP_SVG "<defs>" FP_GRAD(FP_UNITS, FP_XF, FP_STOPS)
             FP_LIN("matrix(0,-20,32,0,16,24)") "</defs>" FP_STYLE FP_L FP_BURST FP_END,
         "more than one gradient"},
        {FP_SVG "<defs>" FP_GRAD(FP_UNITS, FP_XF, FP_STOPS)
             FP_GRAD(FP_UNITS, FP_XF, FP_STOPS) "</defs>" FP_STYLE FP_L FP_BURST FP_END,
         "more than one gradient"},
        {FP_SVG "<g>" FP_DEFS "</g>" FP_STYLE FP_L FP_BURST FP_END, "the root's one child <defs>"},
        {FP_SVG FP_DEFS
         "<style>.s0 { fill: #e1e1e1 } .s0 { fill: url(#g1) }</style>" FP_L FP_BURST FP_END,
         "two style rules for the class s0"},
    };

    for (int i = 0; i < (int)(sizeof(kBad) / sizeof(kBad[0])); i++) {
        CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, kBad[i].svg) == 0, "layered file %d refused", i);
        const char *why = pad_glyphs_piece_error(ICO_PAD_GLYPHS_XBOX, CROSS);
        fprintf(stderr, "pad_glyphs_test: layered file %d: %s\n", i, why ? why : "(none)");
        CHECK(why && strstr(why, kBad[i].why), "layered file %d: the reason \"%s\", not \"%s\"", i,
              why ? why : "(none)", kBad[i].why);
    }
    CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, NULL) == 1, "xbox/cross.svg back");
}

/* the override: a set piece drawn as a full-pull picture whatever the
   style (PlayStation too), sized by that picture alone */
static void testOverride(void)
{
    float box[4];
    CHECK(pad_glyphs_source_ink_box(SRC_L, box), "the L picture's ink");
    const float aL = (box[2] - box[0]) / (box[3] - box[1]);
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
    CHECK(!pad_glyphs_draws(L2) && pad_glyphs_aspect(ICO_PAD_GLYPHS_PLAYSTATION, L2) == 0.0f &&
              pad_glyphs_draw_key(L2) == L2,
          "PlayStation, no override: nothing drawn here");
    pad_glyphs_set_source_override(L2, SRC_L);
    CHECK(pad_glyphs_source_override(L2) == SRC_L && pad_glyphs_draws(L2) && !pad_glyphs_draws(R2),
          "PlayStation, L2 overridden: L2 drawn, R2 not");
    CHECK(fabsf(pad_glyphs_aspect(ICO_PAD_GLYPHS_PLAYSTATION, L2) - aL) < 1e-6f &&
              pad_glyphs_height(ICO_PAD_GLYPHS_PLAYSTATION, L2) == 1.0f,
          "the override's aspect %.4f (%.4f) and height %.4f",
          (double)pad_glyphs_aspect(ICO_PAD_GLYPHS_PLAYSTATION, L2), (double)aL,
          (double)pad_glyphs_height(ICO_PAD_GLYPHS_PLAYSTATION, L2));
    /* its own fit: a 20 x 20 box holds it at min(20, 20 / a) (its width
       binds: a 32 / 22) */
    const float fit = pad_glyphs_fit_box(ICO_PAD_GLYPHS_PLAYSTATION, L2, 20.0f, 20.0f);
    CHECK(fabsf(fit - fminf(20.0f, 20.0f / aL)) < 1e-4f, "the override's own fit %.4f",
          (double)fit);
    CHECK(fabsf(pad_glyphs_fit_circle(ICO_PAD_GLYPHS_PLAYSTATION, L2, 10.0f) -
                10.0f / sqrtf(1.0f + aL * aL)) < 1e-4f,
          "the override's circle fit");
    CHECK(pad_glyphs_draw_key(L2) == (ICO_PAD_GLYPHS_COUNT + SRC_L) * 16 + L2,
          "the override's draw key %d", pad_glyphs_draw_key(L2));
    /* with a set in force: still the override, the fit its own (the set's
       shoulder group fits the LB, RB, LT and RT together) */
    pad_glyphs_set_style(ICO_PAD_GLYPHS_XBOX);
    pad_glyphs_set_source_override(R2, SRC_R);
    CHECK(pad_glyphs_draws(R1) && pad_glyphs_draws(R2) && pad_glyphs_source_override(R1) == 0,
          "Xbox: R1 its own, R2 overridden");
    CHECK(fabsf(pad_glyphs_aspect(ICO_PAD_GLYPHS_XBOX, L2) - aL) < 1e-6f,
          "Xbox: L2's aspect the override's");
    CHECK(fabsf(pad_glyphs_fit_box(ICO_PAD_GLYPHS_XBOX, L2, 20.0f, 20.0f) - fit) < 1e-4f,
          "Xbox: L2's fit the override's own");
    CHECK(pad_glyphs_draw_key(R1) == ICO_PAD_GLYPHS_XBOX * 16 + R1 &&
              pad_glyphs_draw_key(R2) == (ICO_PAD_GLYPHS_COUNT + SRC_R) * 16 + R2,
          "Xbox: the keys %d %d", pad_glyphs_draw_key(R1), pad_glyphs_draw_key(R2));
    /* the shoulder group's fit for R1 is the set's alone (not the
       override's L2 / R2) */
    pad_glyphs_set_source_override(L2, PAD_GLYPHS_SRC_NONE);
    pad_glyphs_set_source_override(R2, PAD_GLYPHS_SRC_NONE);
    const float r1Plain = pad_glyphs_fit_box(ICO_PAD_GLYPHS_XBOX, R1, 20.0f, 20.0f);
    const float l2Plain = pad_glyphs_fit_box(ICO_PAD_GLYPHS_XBOX, L2, 20.0f, 20.0f);
    pad_glyphs_set_source_override(L2, SRC_L);
    CHECK(pad_glyphs_fit_box(ICO_PAD_GLYPHS_XBOX, R1, 20.0f, 20.0f) == r1Plain,
          "R1's group fit untouched by L2's override");
    CHECK(fabsf(l2Plain - fit) > 1e-3f, "the override's fit is not the group's (%.4f, %.4f)",
          (double)l2Plain, (double)fit);
    /* cleared: the set's own again; under PlayStation nothing */
    pad_glyphs_set_source_override(L2, PAD_GLYPHS_SRC_NONE);
    CHECK(pad_glyphs_source_override(L2) == 0 &&
              fabsf(pad_glyphs_fit_box(ICO_PAD_GLYPHS_XBOX, L2, 20.0f, 20.0f) - l2Plain) < 1e-6f &&
              fabsf(pad_glyphs_aspect(ICO_PAD_GLYPHS_XBOX, L2) - aL) > 1e-3f,
          "Xbox: L2 its own again");
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
    CHECK(!pad_glyphs_draws(L2) && pad_glyphs_aspect(ICO_PAD_GLYPHS_PLAYSTATION, L2) == 0.0f,
          "PlayStation, cleared: L2 not drawn");
    /* out of range: a src is NONE, a glyph ignored */
    pad_glyphs_set_source_override(L2, PAD_GLYPHS_SRC_COUNT);
    pad_glyphs_set_source_override(PAD_GLYPHS_PIECES, SRC_L);
    pad_glyphs_set_source_override(-1, SRC_L);
    CHECK(pad_glyphs_source_override(L2) == 0 && !pad_glyphs_draws(L2) &&
              pad_glyphs_source_override(PAD_GLYPHS_PIECES) == 0,
          "out of range: nothing");
    /* a refused source picture is never drawn: the piece keeps its own */
    CHECK(pad_glyphs_test_source_picture(SRC_L, FP_SVG "<circle/>" FP_END,
                                         strlen(FP_SVG "<circle/>" FP_END)) == 0 &&
              !pad_glyphs_source_valid(SRC_L) && pad_glyphs_source_error(SRC_L) != NULL,
          "a broken L picture refused");
    pad_glyphs_set_source_override(L2, SRC_L);
    CHECK(!pad_glyphs_draws(L2) && pad_glyphs_draw_key(L2) == L2,
          "PlayStation, a refused override: not drawn");
    PadGlyphsAtlasCpu at;
    CHECK(pad_glyphs_source_atlas_cpu(48, &at) == 0 && at.inkW[SRC_L] == 0.0f &&
              at.inkW[SRC_R] > 0.0f,
          "the atlas without the refused L");
    free(at.rgba);
    CHECK(pad_glyphs_test_source_picture(SRC_L, NULL, 0) == 1 && pad_glyphs_draws(L2),
          "the L picture back, drawn");
    pad_glyphs_set_source_override(L2, PAD_GLYPHS_SRC_NONE);
    /* both in the atlas the menus upload, their cells inked */
    CHECK(pad_glyphs_source_atlas_cpu(48, &at) == 1 && at.rgba, "the source atlas at 48");
    for (int src = SRC_L; src <= SRC_R && at.rgba; src++) {
        int inked = 0;
        for (int y = 0; y < (int)at.inkH[src]; y++) {
            for (int x = 0; x < (int)at.inkW[src]; x++) {
                inked += at.rgba[((size_t)(at.cellY[src] + y) * (size_t)at.texW +
                                  (size_t)(at.cellX[src] + x)) *
                                     4 +
                                 3] != 0;
            }
        }
        CHECK(at.inkH[src] > 47.9f && inked > 0, "source %d: its cell drawn (%d)", src, inked);
    }
    CHECK(at.texH > 0 && (at.texH & (at.texH - 1)) != 0, "the source atlas: no power of two tall");
    free(at.rgba);
}

/* ---- the sets added after the first three: the atlas the menus upload
   (pad_glyphs_atlas_cpu) at 24 and 96 rows holds an inked cell for every
   piece a set ships, within the GS's alpha, and no cell for the rest; each
   piece below has its file's colour opaque somewhere at 96 rows, which
   says which file took which place (port/assets/buttons/CREDIT.txt) */
static int count(const Img *im, unsigned rgb)
{
    int n = 0;
    for (int i = 0; im->p && i < im->w * im->h; i++) {
        n += isColour(im->p + 4 * i, rgb, OPAQUE);
    }
    return n;
}

static void testNewSets(void)
{
    static const int kRows[2] = {24, 96};
    for (int s = DETAILED_LAST + 1; s < ICO_PAD_GLYPHS_COUNT; s++) {
        CHECK(pad_glyphs_set_complete(s), "%s complete", pad_glyphs_style_name(s));
        for (int r = 0; r < 2; r++) {
            PadGlyphsAtlasCpu a;
            CHECK(pad_glyphs_atlas_cpu(s, kRows[r], &a) == 1 && a.rgba, "%s: the atlas at %d",
                  pad_glyphs_style_name(s), kRows[r]);
            for (int g = 0; a.rgba && g < PAD_GLYPHS_PIECES; g++) {
                int inked = 0, over = 0;
                for (int y = 0; y < (int)a.inkH[g]; y++) {
                    for (int x = 0; x < (int)a.inkW[g]; x++) {
                        const uint8_t al = a.rgba[((size_t)(a.cellY[g] + y) * (size_t)a.texW +
                                                   (size_t)(a.cellX[g] + x)) *
                                                      4 +
                                                  3];
                        inked += al != 0;
                        over += al > OPAQUE;
                    }
                }
                if (ships(s, g)) {
                    CHECK(a.inkW[g] > 0.0f && a.inkH[g] > 0.0f && inked > 0 && over == 0,
                          "%s piece %d at %d rows: %d inked texels, %d past 0x80",
                          pad_glyphs_style_name(s), g, kRows[r], inked, over);
                } else {
                    CHECK(a.inkW[g] == 0.0f && a.inkH[g] == 0.0f && a.cellX[g] == 0,
                          "%s piece %d at %d rows: not shipped, no cell", pad_glyphs_style_name(s),
                          g, kRows[r]);
                }
            }
            free(a.rgba);
        }
    }

    static const struct {
        int style, glyph;
        unsigned rgb;
    } kColour[] = {
        {ICO_PAD_GLYPHS_GAMECUBE, CROSS, 0x00ff59},     /* the green A */
        {ICO_PAD_GLYPHS_GAMECUBE, SQUARE, 0xff2929},    /* the red B */
        {ICO_PAD_GLYPHS_GAMECUBE, R1, 0x3800bf},        /* the Z's purple stroke */
        {ICO_PAD_GLYPHS_GAMECUBE, L2, 0xe1e1e1},        /* the L */
        {ICO_PAD_GLYPHS_JOYCON, L1, 0xe1e1e1},          /* SL */
        {ICO_PAD_GLYPHS_JOYCON, L3, 0xe1e1e1},          /* the stick button */
        {ICO_PAD_GLYPHS_OUYA, CROSS, 0x3bff54},         /* the O's ring */
        {ICO_PAD_GLYPHS_OUYA, CIRCLE, 0xff4f4f},        /* the A (open, round caps) */
        {ICO_PAD_GLYPHS_OUYA, SQUARE, 0x0086ff},        /* the U */
        {ICO_PAD_GLYPHS_OUYA, TRIANGLE, 0xffca1d},      /* the Y */
        {ICO_PAD_GLYPHS_DREAMCAST, CROSS, 0xff3030},    /* the red A */
        {ICO_PAD_GLYPHS_DREAMCAST, CIRCLE, 0x0079ff},   /* the blue B */
        {ICO_PAD_GLYPHS_DREAMCAST, SQUARE, 0xffbd00},   /* the yellow X */
        {ICO_PAD_GLYPHS_DREAMCAST, TRIANGLE, 0x00e048}, /* the green Y */
        {ICO_PAD_GLYPHS_FIRST_XBOX, CROSS, 0x0078ff},   /* the Xbox A */
        {ICO_PAD_GLYPHS_FIRST_XBOX, L1, 0xffffff},      /* White */
        {ICO_PAD_GLYPHS_FIRST_XBOX, R1, 0x000000},      /* Black, a white ring */
        {ICO_PAD_GLYPHS_FIRST_XBOX, R1, 0xffffff},
        {ICO_PAD_GLYPHS_PSP_VITA, L1, 0x5289c6},            /* the frame */
        {ICO_PAD_GLYPHS_PSP_VITA, R1, 0x0a163f},            /* the letter */
        {ICO_PAD_GLYPHS_PSP_VITA, R1, 0xbbc6e1},            /* the face */
        {ICO_PAD_GLYPHS_WII_REMOTE, CROSS, 0x4e4e4e},       /* the A */
        {ICO_PAD_GLYPHS_WII_REMOTE, L1, 0x808080},          /* the C */
        {ICO_PAD_GLYPHS_DREAMCAST, L1, 0xffffff},           /* the white C */
        {ICO_PAD_GLYPHS_DREAMCAST, R1, 0xffffff},           /* the white Z */
        {ICO_PAD_GLYPHS_DREAMCAST, L2, 0xe1e1e1},           /* the L */
        {ICO_PAD_GLYPHS_DREAMCAST, SELECT, 0xff00ff},       /* the D */
        {ICO_PAD_GLYPHS_OUYA, L1, 0xe1e1e1},                /* LB */
        {ICO_PAD_GLYPHS_OUYA, L3, 0xe1e1e1},                /* LS */
        {ICO_PAD_GLYPHS_WII_CLASSIC_PRO, L1, 0xe1e1e1},     /* the plain L */
        {ICO_PAD_GLYPHS_WII_CLASSIC_PRO, SELECT, 0x808080}, /* the Minus's bar */
        {ICO_PAD_GLYPHS_WII_REMOTE, SELECT, 0x808080},      /* the Minus's bar */
        {ICO_PAD_GLYPHS_N64, CROSS, 0xb8b8ff},              /* the A */
        {ICO_PAD_GLYPHS_N64, SQUARE, 0x00d900},             /* the green B */
        {ICO_PAD_GLYPHS_N64, CIRCLE, 0xffdd00},             /* a C button's disc */
        {ICO_PAD_GLYPHS_N64, TRIANGLE, 0xffdd00},
        {ICO_PAD_GLYPHS_N64, L2, 0xffdd00},
        {ICO_PAD_GLYPHS_N64, R2, 0xffdd00},
        {ICO_PAD_GLYPHS_N64, L1, 0xe1e1e1},          /* the Z */
        {ICO_PAD_GLYPHS_N64, R1, 0xe1e1e1},          /* the R */
        {ICO_PAD_GLYPHS_N64, SELECT, 0xe1e1e1},      /* the L */
        {ICO_PAD_GLYPHS_XBOX_ONE, CROSS, 0x0078ff},  /* the Xbox A */
        {ICO_PAD_GLYPHS_XBOX_ONE, SELECT, 0xcdcdcd}, /* the View's two windows */
        {ICO_PAD_GLYPHS_XBOX_ONE, SELECT, 0xf0f0f0}, /* its letters */
    };

    for (int i = 0; i < (int)(sizeof(kColour) / sizeof(kColour[0])); i++) {
        Img im = raster(kColour[i].style, kColour[i].glyph, 96);
        CHECK(count(&im, kColour[i].rgb) > 0, "%s piece %d: #%06x drawn",
              pad_glyphs_style_name(kColour[i].style), kColour[i].glyph, kColour[i].rgb);
        freeImg(&im);
    }
    /* the sideways Joy-Con's faces: four dots, the one of the place white
       (the top dot's centre (12, 4.67), the bottom's (12, 19.33)) */
    Img top = raster(ICO_PAD_GLYPHS_JOYCON, TRIANGLE, 96);
    Img bottom = raster(ICO_PAD_GLYPHS_JOYCON, CROSS, 96);
    CHECK(isColour(at(&top, 12.0f, 4.67f), 0xffffff, OPAQUE) &&
              isColour(at(&top, 12.0f, 19.33f), 0x6b6b6b, OPAQUE) &&
              isColour(at(&bottom, 12.0f, 19.33f), 0xffffff, OPAQUE) &&
              isColour(at(&bottom, 12.0f, 4.67f), 0x6b6b6b, OPAQUE),
          "the Joy-Con's Triangle the top dot, Cross the bottom one");
    freeImg(&top);
    freeImg(&bottom);
    /* PSP/Vita in force: L and R its own, the faces the disc's */
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PSP_VITA);
    CHECK(pad_glyphs_active() && pad_glyphs_has(L1) && pad_glyphs_has(R1) &&
              !pad_glyphs_has(CROSS) && !pad_glyphs_draws(TRIANGLE) && !pad_glyphs_has(L2),
          "PSP/Vita: L1 and R1 drawn here, the faces and L2 the disc's");
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
}

/* ---- the contributor's corrections of 12 December 2026 (issue 187), each
   place by the file it takes, from the files themselves:
   - the Wii Classic Controller's L1 and R1 the pressed L and R (its L and R
     are analog triggers whose end click is the shoulder button, as the
     GameCube's): the same texels as the full-pull pictures
     (stages/l_full.svg, r_full.svg) at 24 and 96 rows; the Wii Classic
     Controller Pro (all-digital shoulders) the plain L and R, the Nintendo
     set's L1 and R1 texels;
   - the Dreamcast: L1 and R1 C and Z, L2 and R2 its L and R (the Nintendo
     set's L1 and R1 files: the same texels), Select its D, no stick
     buttons;
   - the Ouya: the Xbox set's shoulder and stick files on L1 .. R3 (the
     same layout): the same texels. */
static int sameRaster(int s0, int g0, int s1, int g1, int src, int rows)
{
    int w0 = 0, h0 = 0, w1 = 0, h1 = 0;
    if (pad_glyphs_raster_size(s0, g0, rows, &w0, &h0) != 0) {
        return 0;
    }
    const int sz = src ? pad_glyphs_source_raster_size(src, rows, &w1, &h1)
                       : pad_glyphs_raster_size(s1, g1, rows, &w1, &h1);
    if (sz != 0 || w0 != w1 || h0 != h1) {
        return 0;
    }
    uint8_t *a = calloc((size_t)w0 * (size_t)h0, 4), *b = calloc((size_t)w1 * (size_t)h1, 4);
    int same = a && b && pad_glyphs_raster(s0, g0, rows, a, w0 * 4) == 0 &&
               (src ? pad_glyphs_source_raster(src, rows, b, w1 * 4)
                    : pad_glyphs_raster(s1, g1, rows, b, w1 * 4)) == 0 &&
               memcmp(a, b, (size_t)w0 * (size_t)h0 * 4) == 0;
    free(a);
    free(b);
    return same;
}

static void testCorrections(void)
{
    const int W = ICO_PAD_GLYPHS_WII_CLASSIC, P = ICO_PAD_GLYPHS_WII_CLASSIC_PRO;
    const int N = ICO_PAD_GLYPHS_NINTENDO, X = ICO_PAD_GLYPHS_XBOX;
    const int D = ICO_PAD_GLYPHS_DREAMCAST, O = ICO_PAD_GLYPHS_OUYA;
    static const int kRows[2] = {24, 96};

    for (int r = 0; r < 2; r++) {
        const int rows = kRows[r];
        CHECK(sameRaster(W, L1, 0, 0, PAD_GLYPHS_SRC_L_FULL, rows) &&
                  sameRaster(W, R1, 0, 0, PAD_GLYPHS_SRC_R_FULL, rows),
              "%d rows: the Wii Classic Controller's L1 and R1 the pressed L and R", rows);
        CHECK(!sameRaster(W, L1, N, L1, 0, rows) && sameRaster(P, L1, N, L1, 0, rows) &&
                  sameRaster(P, R1, N, R1, 0, rows),
              "%d rows: the Pro's L1 and R1 the plain L and R (the Classic's not)", rows);
        for (int g = CROSS; g <= R2; g++) {
            if (g == L1 || g == R1) {
                continue;
            }
            CHECK(sameRaster(P, g, W, g, 0, rows), "%d rows: the Pro's piece %d the Classic's",
                  rows, g);
        }
        CHECK(sameRaster(D, L2, N, L1, 0, rows) && sameRaster(D, R2, N, R1, 0, rows),
              "%d rows: the Dreamcast's L2 and R2 its L and R (the Nintendo L1 and R1 files)",
              rows);
        CHECK(!sameRaster(D, L1, N, L1, 0, rows) && !sameRaster(D, R1, N, R1, 0, rows),
              "%d rows: the Dreamcast's L1 and R1 not the L and R (its C and Z)", rows);
        for (int g = L1; g <= R3; g++) {
            CHECK(sameRaster(O, g, X, g, 0, rows), "%d rows: the Ouya's piece %d the Xbox's", rows,
                  g);
        }
    }
    /* the Dreamcast's D on Select: a capital with a fit of its own (Select
       is a group alone); this set has no stick presses */
    CHECK(pad_glyphs_height(D, SELECT) == 1.0f && pad_glyphs_fit_box(D, SELECT, 40, 30) > 0.0f &&
              pad_glyphs_fit_box(D, L3, 40, 30) == 0.0f,
          "the Dreamcast's D a capital with a fit of its own, no L3");
    pad_glyphs_set_style(D);
    CHECK(pad_glyphs_has(SELECT) && pad_glyphs_draws(SELECT) && !pad_glyphs_has(L3) &&
              pad_glyphs_has(L1) && pad_glyphs_has(R2),
          "Dreamcast in force: Select, L1 .. R2, no stick presses");
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
}

/* ---- the contributor's pictures of 14 and 17 December 2026 (issue 187),
   each place by the file it takes:
   - Select: the sets whose controller has a button there ship it (the
     Dreamcast's D, the Nintendo 64's L, the Minus of the Nintendo, Wii
     Classic Controller (Pro) and Wii Remote sets, the Xbox Back, the Xbox
     One View), the others show the word (the sideways Joy-Con set serves
     the right Joy-Con too, which has no Minus; the Ouya has no such button;
     the first Xbox's Back came on 20 December 2026, testDecember20);
   - the Minus one file in the four Nintendo and Wii sets: the same texels;
   - the Xbox One / Series set: the Xbox set's files on the ten, its own
     View on Select (not the Back);
   - the Nintendo 64: R1 and Select the Nintendo set's R1 and L1 files (its
     R and L), the Z on L1 not the Nintendo L, and its four C buttons told
     apart by their triangles' tips: C-Down's (18, 8) (12, 18) (6, 8) on
     Circle reaches (12, 16.5), which the other three leave yellow (C-Up's
     base is y 16 with a stroke 0.2 out; C-Left's and C-Right's sides cross
     x 12 at y 15.6), and so on round: C-Up (12, 7.5) on L2, C-Left (7.5,
     12) on Triangle, C-Right (16.5, 12) on R2;
   - the fit: the Back and View (about four times as wide as tall) leave
     the stick presses' fit as it is without them (the Ouya's, the same LS
     and RS files and no Select). */
static void testSelects(void)
{
    const int X = ICO_PAD_GLYPHS_XBOX, N = ICO_PAD_GLYPHS_NINTENDO;
    const int X1 = ICO_PAD_GLYPHS_XBOX_ONE, N64 = ICO_PAD_GLYPHS_N64;
    const int FX = ICO_PAD_GLYPHS_FIRST_XBOX, OU = ICO_PAD_GLYPHS_OUYA;
    static const int kSelect[] = {
        ICO_PAD_GLYPHS_XBOX,       ICO_PAD_GLYPHS_NINTENDO,   ICO_PAD_GLYPHS_WII_CLASSIC,
        ICO_PAD_GLYPHS_DREAMCAST,  ICO_PAD_GLYPHS_WII_REMOTE, ICO_PAD_GLYPHS_WII_CLASSIC_PRO,
        ICO_PAD_GLYPHS_N64,        ICO_PAD_GLYPHS_XBOX_ONE,   ICO_PAD_GLYPHS_STADIA,
        ICO_PAD_GLYPHS_LUNA,       ICO_PAD_GLYPHS_FIRE,       ICO_PAD_GLYPHS_PS4,
        ICO_PAD_GLYPHS_FIRST_XBOX, ICO_PAD_GLYPHS_SHIELD};
    static const int kMinus[] = {ICO_PAD_GLYPHS_WII_CLASSIC, ICO_PAD_GLYPHS_WII_REMOTE,
                                 ICO_PAD_GLYPHS_WII_CLASSIC_PRO};
    static const int kRows[2] = {24, 96};

    for (int s = ICO_PAD_GLYPHS_XBOX; s < ICO_PAD_GLYPHS_COUNT; s++) {
        int want = 0;
        for (int i = 0; i < (int)(sizeof(kSelect) / sizeof(kSelect[0])); i++) {
            want |= kSelect[i] == s;
        }
        CHECK(pad_glyphs_piece_valid(s, SELECT) == want && ships(s, SELECT) == want,
              "%s: a Select picture %d (want %d)", pad_glyphs_style_name(s),
              pad_glyphs_piece_valid(s, SELECT), want);
        if (want) {
            CHECK(pad_glyphs_height(s, SELECT) == 1.0f, "%s: Select a capital",
                  pad_glyphs_style_name(s));
        }
    }
    for (int r = 0; r < 2; r++) {
        const int rows = kRows[r];
        for (int i = 0; i < (int)(sizeof(kMinus) / sizeof(kMinus[0])); i++) {
            CHECK(sameRaster(kMinus[i], SELECT, N, SELECT, 0, rows), "%d rows: %s's Minus", rows,
                  pad_glyphs_style_name(kMinus[i]));
        }
        for (int g = CROSS; g <= R3; g++) {
            CHECK(sameRaster(X1, g, X, g, 0, rows), "%d rows: the Xbox One's piece %d the Xbox's",
                  rows, g);
        }
        CHECK(!sameRaster(X1, SELECT, X, SELECT, 0, rows),
              "%d rows: the Xbox One's View not the Xbox Back", rows);
        CHECK(sameRaster(N64, R1, N, R1, 0, rows) && sameRaster(N64, SELECT, N, L1, 0, rows) &&
                  !sameRaster(N64, L1, N, L1, 0, rows),
              "%d rows: the Nintendo 64's R and L the Nintendo R1 and L1, its Z not the L", rows);
    }

    static const struct {
        int glyph;
        float x, y;
    } kTip[4] = {
        {CIRCLE, 12.0f, 16.5f}, {L2, 12.0f, 7.5f}, {TRIANGLE, 7.5f, 12.0f}, {R2, 16.5f, 12.0f}};

    for (int i = 0; i < 4; i++) {
        Img im = raster(N64, kTip[i].glyph, 96);
        for (int k = 0; k < 4; k++) {
            const unsigned want = k == i ? 0x752600 : 0xffdd00;
            CHECK(isColour(at(&im, kTip[k].x, kTip[k].y), want, OPAQUE),
                  "Nintendo 64 piece %d at (%g, %g): #%06x", kTip[i].glyph, (double)kTip[k].x,
                  (double)kTip[k].y, want);
        }
        freeImg(&im);
    }
    for (int k = 0; k < 6; k++) {
        const float d = 10.0f * (float)(k + 1);
        CHECK(pad_glyphs_fit_circle(X, L3, d) == pad_glyphs_fit_circle(OU, L3, d) &&
                  pad_glyphs_fit_box(X1, R3, d, d) == pad_glyphs_fit_box(OU, R3, d, d) &&
                  pad_glyphs_fit_box(FX, R3, d, d) == pad_glyphs_fit_box(OU, R3, d, d) &&
                  pad_glyphs_fit_box(X, SELECT, d, d) > 0.0f &&
                  pad_glyphs_fit_box(X, SELECT, d, d) < pad_glyphs_fit_box(X, L3, d, d),
              "button %g: the Xbox LS and RS fitted as without the Back, the Back alone",
              (double)d);
    }
    pad_glyphs_set_style(X);
    CHECK(pad_glyphs_has(SELECT) && pad_glyphs_draws(SELECT), "Xbox in force: the Back drawn");
    pad_glyphs_set_style(OU);
    CHECK(!pad_glyphs_has(SELECT) && !pad_glyphs_draws(SELECT), "Ouya in force: no Select picture");
    pad_glyphs_set_style(N64);
    CHECK(pad_glyphs_active() && pad_glyphs_has(SELECT) && !pad_glyphs_has(L3) &&
              !pad_glyphs_has(R3),
          "Nintendo 64 in force: its L on Select, no stick presses");
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
}

/* ---- the reader's forms for the added sets, from synthetic files: four
   paths on three rules (a rule two paths name), each painted over the ones
   before; open subpaths on a stroke without a fill with each line cap; and
   the refusals.  Squares x 2 .. 8 (.a red), 8 .. 14 (.b green), 14 .. 20
   (.c blue), then 16 .. 22 (.a again) over the blue, y 4 .. 20. */
#define LY_SVG "<svg viewBox=\"0 0 24 24\">"
#define LY_STYLE "<style>.a { fill: #ff0000 } .b { fill: #00ff00 } .c { fill: #0000ff }</style>"
#define LY_SQ(cls, x0, x1) "<path class=\"" cls "\" d=\"M" x0 " 4H" x1 "V20H" x0 "Z\"/>"
/* a stroke 4 wide along y 12 from x 6 to 18, no fill, with the cap given */
#define CAP_SVG(cap)                                                                               \
    LY_SVG "<style>.s0 { fill: none; stroke: #ff0000; stroke-width: 4" cap " }</style>"            \
           "<path class=\"s0\" d=\"M6 12H18\"/></svg>"

/* ---- the contributor's pictures of 18 and 19 December 2026 (issue 187),
   each place by the file it takes:
   - Stadia: A, B, X and Y the Nintendo set's white letters at the Xbox
     places (A on Cross: nintendo/circle.svg; B on Circle: nintendo/cross.svg;
     X on Square: nintendo/triangle.svg; Y on Triangle: nintendo/square.svg),
     its Options on Select (a dark pill #363636, white dots, letters
     #f0f0f0, 142 x 24: drawn whole at 256 rows, about 1515 texels wide);
   - Amazon Luna: the Xbox set's ten files, its action button on Select
     (letters #f0f0f0 beside a ring #939393);
   - Amazon Fire: the white A on Cross (nintendo/circle.svg), Y, B and X
     green #54ff8b, blue #3fb2ff and red #ff5555 (the Dreamcast letters'
     outlines: the same ink boxes), Back on Select (its arrow #e5e5e5 open
     subpaths, filled; letters #f0f0f0);
   - PlayStation 4 / 5: the touchpad on Select alone, a linear gradient
     #dfdfdf at the foot to #ffffff at the top (y 23.5 to 0.5): #efefef
     half way. */
static void testDecember18(void)
{
    const int N = ICO_PAD_GLYPHS_NINTENDO, X = ICO_PAD_GLYPHS_XBOX;
    const int ST = ICO_PAD_GLYPHS_STADIA, LU = ICO_PAD_GLYPHS_LUNA;
    const int FI = ICO_PAD_GLYPHS_FIRE, P45 = ICO_PAD_GLYPHS_PS4, D = ICO_PAD_GLYPHS_DREAMCAST;
    static const int kRows[2] = {24, 96};

    CHECK(strcmp(pad_glyphs_style_name(ST), "Stadia") == 0 &&
              strcmp(pad_glyphs_style_name(LU), "Amazon Luna") == 0 &&
              strcmp(pad_glyphs_style_name(FI), "Amazon Fire") == 0 &&
              strcmp(pad_glyphs_style_name(P45), "PlayStation 4 / 5") == 0,
          "the four sets' names");
    for (int s = ST; s <= P45; s++) {
        CHECK(pad_glyphs_set_complete(s), "%s complete", pad_glyphs_style_name(s));
    }
    for (int r = 0; r < 2; r++) {
        const int rows = kRows[r];
        CHECK(sameRaster(ST, CROSS, N, CIRCLE, 0, rows) &&
                  sameRaster(ST, CIRCLE, N, CROSS, 0, rows) &&
                  sameRaster(ST, SQUARE, N, TRIANGLE, 0, rows) &&
                  sameRaster(ST, TRIANGLE, N, SQUARE, 0, rows),
              "%d rows: Stadia's A, B, X, Y the Nintendo letters at the Xbox places", rows);
        for (int g = CROSS; g <= R3; g++) {
            CHECK(sameRaster(LU, g, X, g, 0, rows), "%d rows: Luna's piece %d the Xbox's", rows, g);
        }
        CHECK(!sameRaster(LU, SELECT, X, SELECT, 0, rows) &&
                  sameRaster(FI, CROSS, N, CIRCLE, 0, rows),
              "%d rows: Luna's action not the Xbox Back; Fire's A the Nintendo A", rows);
    }
    for (int g = CIRCLE; g <= TRIANGLE; g++) {
        float a[4], b[4];
        CHECK(pad_glyphs_ink_box(FI, g, a) && pad_glyphs_ink_box(D, g, b) &&
                  memcmp(a, b, sizeof(a)) == 0,
              "Fire's piece %d: the Dreamcast letter's outline", g);
    }

    static const struct {
        int style, glyph;
        unsigned rgb;
    } kColour[] = {
        {ICO_PAD_GLYPHS_STADIA, CROSS, 0xffffff},  {ICO_PAD_GLYPHS_STADIA, SELECT, 0x363636},
        {ICO_PAD_GLYPHS_STADIA, SELECT, 0xffffff}, {ICO_PAD_GLYPHS_STADIA, SELECT, 0xf0f0f0},
        {ICO_PAD_GLYPHS_LUNA, CROSS, 0x0078ff},    {ICO_PAD_GLYPHS_LUNA, SELECT, 0xf0f0f0},
        {ICO_PAD_GLYPHS_LUNA, SELECT, 0x939393},   {ICO_PAD_GLYPHS_FIRE, CROSS, 0xffffff},
        {ICO_PAD_GLYPHS_FIRE, CIRCLE, 0x3fb2ff},   {ICO_PAD_GLYPHS_FIRE, SQUARE, 0xff5555},
        {ICO_PAD_GLYPHS_FIRE, TRIANGLE, 0x54ff8b}, {ICO_PAD_GLYPHS_FIRE, SELECT, 0xe5e5e5},
        {ICO_PAD_GLYPHS_FIRE, SELECT, 0xf0f0f0},   {ICO_PAD_GLYPHS_PS4, SELECT, 0x808080},
    };

    for (int i = 0; i < (int)(sizeof(kColour) / sizeof(kColour[0])); i++) {
        Img im = raster(kColour[i].style, kColour[i].glyph, 96);
        CHECK(count(&im, kColour[i].rgb) > 0, "%s piece %d: #%06x drawn",
              pad_glyphs_style_name(kColour[i].style), kColour[i].glyph, kColour[i].rgb);
        freeImg(&im);
    }
    {
        Img im = raster(P45, SELECT, 96);
        const uint8_t *t = at(&im, 24.0f, 12.0f);
        CHECK(abs(t[0] - 0xef) <= 2 && t[0] == t[1] && t[1] == t[2] && t[3] == OPAQUE,
              "the touchpad's gradient half way: #%02x%02x%02x (#efefef)", t[0], t[1], t[2]);
        freeImg(&im);
    }
    {
        int w = 0, h = 0;
        CHECK(pad_glyphs_raster_size(ST, SELECT, 256, &w, &h) == 0 && w > 1400 && w <= 1600 &&
                  h >= 256,
              "Stadia's Options at 256 rows: %d x %d", w, h);
        Img im = raster(ST, SELECT, 256);
        CHECK(im.p != NULL && count(&im, 0xf0f0f0) > 0, "Stadia's Options drawn at 256 rows");
        freeImg(&im);
    }
    pad_glyphs_set_style(P45);
    CHECK(pad_glyphs_active() && pad_glyphs_has(SELECT) && pad_glyphs_draws(SELECT) &&
              !pad_glyphs_has(CROSS) && !pad_glyphs_has(L1) && !pad_glyphs_has(L3),
          "PlayStation 4 / 5 in force: the touchpad on Select, the rest the disc's");
    pad_glyphs_set_style(FI);
    CHECK(pad_glyphs_has(CROSS) && pad_glyphs_has(SELECT) && !pad_glyphs_has(L1) &&
              !pad_glyphs_has(R3),
          "Amazon Fire in force: the faces and Back, the shoulders and sticks the disc's");
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
}

/* ---- the contributor's pictures of 20 December 2026 (issue 187), each
   place by the file it takes:
   - NVIDIA SHIELD: the Xbox set's ten files, its Back on Select (a white
     return arrow, .s1 #ffffff, a filled outline of straight runs and
     quarter turns from (15.05, 19.42) round to the tip at (2.07, 8.76), and
     the letters BACK, .s0 #f0f0f0 over a black stroke 4 wide; 102 x 24);
   - the first Xbox: its own Back on Select (a disc of radius 11 at (12, 12)
     with a radial gradient, #4c4c4c to 0.432 of the radius and on to
     #6b6b6b at the rim, a dark triangle #262626 (5, 12) (17.25, 5)
     (17.25, 19) on it, and the same letters; 92 x 24), the other ten as
     before.  At (12, 3), 9 of 11 units from the centre and above the
     triangle, the gradient is (9 / 11 - 0.432) / 0.568 = 0.68 of the way:
     #616161. */
static void testDecember20(void)
{
    const int X = ICO_PAD_GLYPHS_XBOX, FX = ICO_PAD_GLYPHS_FIRST_XBOX;
    const int SH = ICO_PAD_GLYPHS_SHIELD;
    static const int kRows[2] = {24, 96};

    CHECK(strcmp(pad_glyphs_style_name(SH), "NVIDIA SHIELD") == 0 && pad_glyphs_set_complete(SH) &&
              pad_glyphs_set_complete(FX),
          "the NVIDIA SHIELD set's name; it and the first Xbox's complete");
    for (int r = 0; r < 2; r++) {
        const int rows = kRows[r];
        for (int g = CROSS; g <= R3; g++) {
            CHECK(sameRaster(SH, g, X, g, 0, rows), "%d rows: the SHIELD's piece %d the Xbox's",
                  rows, g);
        }
        CHECK(!sameRaster(SH, SELECT, X, SELECT, 0, rows) &&
                  !sameRaster(FX, SELECT, X, SELECT, 0, rows) &&
                  !sameRaster(SH, SELECT, FX, SELECT, 0, rows),
              "%d rows: the SHIELD's and the first Xbox's Back each its own file", rows);
    }
    float box[4] = {0};
    CHECK(pad_glyphs_ink_box(SH, SELECT, box) && box[0] >= 0.0f && box[0] < 2.5f &&
              box[2] > 97.0f && box[2] <= 102.0f && box[1] >= 0.0f && box[3] <= 24.0f,
          "the SHIELD's Back: its ink %g .. %g of 102 units (the arrow's tip to the K)",
          (double)box[0], (double)box[2]);
    CHECK(pad_glyphs_ink_box(FX, SELECT, box) && box[0] >= 0.0f && box[0] <= 1.0f &&
              box[2] > 87.0f && box[2] <= 92.0f,
          "the first Xbox's Back: its ink %g .. %g of 92 units (the disc to the K)", (double)box[0],
          (double)box[2]);
    {
        Img im = raster(SH, SELECT, 96);
        CHECK(count(&im, 0xf0f0f0) > 0 && count(&im, 0xffffff) > 0 && count(&im, 0x000000) > 0,
              "the SHIELD's Back: its letters, their stroke and the arrow drawn");
        /* the arrow's lower run (y 9.02 .. 10.51 from x 2.9 to 27.4) and
           the hollow of its turn */
        CHECK(isColour(at(&im, 20.0f, 9.75f), 0xffffff, OPAQUE) && at(&im, 20.0f, 14.5f)[3] == 0,
              "the SHIELD's Back: the arrow's run white, clear under it");
        freeImg(&im);
    }
    {
        Img im = raster(FX, SELECT, 96);
        const uint8_t *t = at(&im, 12.0f, 3.0f);
        CHECK(count(&im, 0xf0f0f0) > 0 && isColour(at(&im, 12.0f, 12.0f), 0x262626, OPAQUE),
              "the first Xbox's Back: its letters drawn, the triangle on the disc's centre");
        CHECK(abs(t[0] - 0x61) <= 3 && t[0] == t[1] && t[1] == t[2] && t[3] == OPAQUE,
              "the first Xbox's Back: the disc's gradient at (12, 3) #%02x%02x%02x (#616161)", t[0],
              t[1], t[2]);
        freeImg(&im);
    }
    pad_glyphs_set_style(SH);
    CHECK(pad_glyphs_active() && pad_glyphs_has(CROSS) && pad_glyphs_has(L3) &&
              pad_glyphs_has(SELECT) && pad_glyphs_draws(SELECT),
          "NVIDIA SHIELD in force: all eleven drawn");
    pad_glyphs_set_style(FX);
    CHECK(pad_glyphs_has(SELECT) && pad_glyphs_draws(SELECT) && pad_glyphs_has(R3),
          "First Xbox in force: its Back on Select");
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
}

static void testLayersMore(void)
{
    static const char kFour[] = LY_SVG LY_STYLE LY_SQ("a", "2", "8") LY_SQ("b", "8", "14")
        LY_SQ("c", "14", "20") LY_SQ("a", "16", "22") "</svg>";
    CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, kFour) == 1, "four paths, three rules: %s",
          pad_glyphs_piece_error(ICO_PAD_GLYPHS_XBOX, CROSS));
    Img im = raster(ICO_PAD_GLYPHS_XBOX, CROSS, 96);
    CHECK(isColour(at(&im, 5.0f, 12.0f), 0xff0000, OPAQUE) &&
              isColour(at(&im, 11.0f, 12.0f), 0x00ff00, OPAQUE) &&
              isColour(at(&im, 15.0f, 12.0f), 0x0000ff, OPAQUE) &&
              isColour(at(&im, 18.0f, 12.0f), 0xff0000, OPAQUE) &&
              isColour(at(&im, 21.0f, 12.0f), 0xff0000, OPAQUE),
          "the four squares in file order, the last red over the blue");
    freeImg(&im);

    /* the caps: butt ends at the line's ends, square and round 2 past
       them; the round cap's corner clear, the square's filled */
    static const struct {
        const char *svg;
        float x0, x1;
        int corner; /* the alpha at (4.15, 10.15) */
    } kCap[3] = {{CAP_SVG(""), 6.0f, 18.0f, -1},
                 {CAP_SVG("; stroke-linecap: square"), 4.0f, 20.0f, OPAQUE},
                 {CAP_SVG("; stroke-linecap: round"), 4.0f, 20.0f, 0}};

    for (int c = 0; c < 3; c++) {
        float box[4] = {0, 0, 0, 0};
        CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, kCap[c].svg) == 1 &&
                  pad_glyphs_ink_box(ICO_PAD_GLYPHS_XBOX, CROSS, box),
              "cap %d read: %s", c, pad_glyphs_piece_error(ICO_PAD_GLYPHS_XBOX, CROSS));
        CHECK(fabsf(box[0] - kCap[c].x0) < 0.02f && fabsf(box[2] - kCap[c].x1) < 0.02f &&
                  fabsf(box[1] - 10.0f) < 0.02f && fabsf(box[3] - 14.0f) < 0.02f,
              "cap %d: the ink box %.3f,%.3f-%.3f,%.3f", c, (double)box[0], (double)box[1],
              (double)box[2], (double)box[3]);
        Img ci = raster(ICO_PAD_GLYPHS_XBOX, CROSS, 96);
        CHECK(isColour(at(&ci, 12.0f, 12.0f), 0xff0000, OPAQUE), "cap %d: the line drawn", c);
        if (kCap[c].corner >= 0) {
            CHECK(at(&ci, 4.15f, 10.15f)[3] == kCap[c].corner &&
                      isColour(at(&ci, 4.6f, 12.0f), 0xff0000, OPAQUE),
                  "cap %d: the corner's alpha %d (%d), the cap's middle drawn", c,
                  at(&ci, 4.15f, 10.15f)[3], kCap[c].corner);
        }
        freeImg(&ci);
    }
    /* two open subpaths in one path (the Ouya A's crossbar) */
    CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS,
               LY_SVG "<style>.s0 { fill: none; stroke: #fff; stroke-width: 2; stroke-linecap: "
                      "round }</style><path class=\"s0\" d=\"M6 18V8M6 13h10\"/></svg>") == 1,
          "two open subpaths read");
    /* stroke-linejoin: miter, the join drawn, read: the same texels as
       without it (SVG's default) on a stroke with a corner */
    {
#define JOIN_SVG(join)                                                                             \
    LY_SVG "<style>.s0 { fill: none; stroke: #ff0000; stroke-width: 4" join " }</style>"           \
           "<path class=\"s0\" d=\"M6 8H16V18\"/></svg>"
        CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, JOIN_SVG("")) == 1, "a corner, no join named, read");
        Img a = raster(ICO_PAD_GLYPHS_XBOX, CROSS, 48);
        CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, JOIN_SVG("; stroke-linejoin: miter")) == 1,
              "stroke-linejoin: miter read: %s",
              pad_glyphs_piece_error(ICO_PAD_GLYPHS_XBOX, CROSS));
        Img b = raster(ICO_PAD_GLYPHS_XBOX, CROSS, 48);
        CHECK(a.w == b.w && a.h == b.h && a.p && b.p &&
                  memcmp(a.p, b.p, (size_t)a.w * (size_t)a.h * 4u) == 0,
              "stroke-linejoin: miter: the same texels as SVG's default");
        freeImg(&a);
        freeImg(&b);
#undef JOIN_SVG
    }

    /* an open subpath on a filled path (the Amazon Fire Back's arrow): its
       fill closed back to its start, as SVG fills it, its stroke left open
       (no line along the closing edge, from (18, 16) to (6, 8)); closed
       with z, the stroke runs along that edge too */
    {
#define OPEN_SVG(z)                                                                                \
    LY_SVG "<style>.s0 { fill: #ffffff; stroke: #000000; stroke-width: 2 }</style>"                \
           "<path class=\"s0\" d=\"M6 8H18V16" z "\"/></svg>"
        CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, OPEN_SVG("")) == 1,
              "an open subpath on a filled path read: %s",
              pad_glyphs_piece_error(ICO_PAD_GLYPHS_XBOX, CROSS));
        Img o = raster(ICO_PAD_GLYPHS_XBOX, CROSS, 96);
        CHECK(isColour(at(&o, 15.0f, 10.0f), 0xffffff, OPAQUE) &&
                  isColour(at(&o, 12.0f, 7.5f), 0x000000, OPAQUE) && at(&o, 11.5f, 12.6f)[3] == 0,
              "open: the fill closed, the stroke on two sides only (alpha %d past the third)",
              at(&o, 11.5f, 12.6f)[3]);
        CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, OPEN_SVG("Z")) == 1, "the closed form read");
        Img c = raster(ICO_PAD_GLYPHS_XBOX, CROSS, 96);
        CHECK(isColour(at(&c, 15.0f, 10.0f), 0xffffff, OPAQUE) &&
                  isColour(at(&c, 11.5f, 12.6f), 0x000000, OPAQUE),
              "closed: the stroke along the third side too");
        freeImg(&o);
        freeImg(&c);
#undef OPEN_SVG
    }

    static const struct {
        const char *svg, *why;
    } kBad[] = {
        {CAP_SVG("; stroke-linecap: inherit"), "the line cap"},
        {CAP_SVG("; stroke-linejoin: round"), "the line join is not miter"},
        {CAP_SVG("; stroke-linejoin: bevel"), "the line join is not miter"},
        {LY_SVG "<style>.s0 { fill: none; stroke: #000 }</style><path class=\"s0\" d=\"M6 12H18"
                "\"/><path d=\"M2 2H4V4Z\"/></svg>",
         "the path's class"},
    };

    for (int i = 0; i < (int)(sizeof(kBad) / sizeof(kBad[0])); i++) {
        CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, kBad[i].svg) == 0, "cap file %d refused", i);
        const char *why = pad_glyphs_piece_error(ICO_PAD_GLYPHS_XBOX, CROSS);
        CHECK(why && strstr(why, kBad[i].why), "cap file %d: the reason \"%s\", not \"%s\"", i,
              why ? why : "(none)", kBad[i].why);
    }
    CHECK(load(ICO_PAD_GLYPHS_XBOX, CROSS, NULL) == 1, "xbox/cross.svg back");
}

int main(void)
{
    pad_glyphs_init();
    testSets();
    testNewSets();
    testCorrections();
    testSelects();
    testDecember18();
    testDecember20();
    testB(24);
    testB(96);
    testA(24);
    testA(96);
    testRing();
    testSizes(24);
    testSizes(96);
    testInk(24);
    testInk(48);
    testInk(96);
    testFit();
    testAbsolute();
    testSameFile();
    testBroken();
    testSticks();
    testEveryHeight();
    testAtlasCpu();
    testOldPieces();
    testFullPull(24);
    testFullPull(96);
    testLayersRead();
    testLayersMore();
    testOverride();
    testOldPieces();
    for (int s = ICO_PAD_GLYPHS_XBOX; s < ICO_PAD_GLYPHS_COUNT; s++) {
        CHECK(pad_glyphs_set_complete(s) == 1, "%s complete at the end", pad_glyphs_style_name(s));
    }
    if (s_fail) {
        fprintf(stderr, "pad_glyphs_test: %d failures\n", s_fail);
        return 1;
    }
    printf("pad_glyphs_test: ok\n");
    return 0;
}
