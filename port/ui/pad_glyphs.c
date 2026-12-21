/*
 * port/ui/pad_glyphs.c
 *
 * The button pictures of other controllers (pad_glyphs.h): the
 * contributed SVG files of the sets (each set the files of the buttons its
 * controller has pictures for, pad_glyphs.cmake) and the two full-pull
 * pictures, read by a reader of what they use, rasterised at the size they
 * are drawn and kept as one RGBA atlas per set (or the full-pull pair) and
 * height.
 *
 * What a file may hold (anything else refuses the piece, and a set with a
 * refused piece can never be the style in force):
 *   <?xml ...?> and comments; one root <svg> (version, xmlns, width, height,
 *   id, and a viewBox, which is required, its sides 1 to 1000 units and
 *   at most six times each other: the Stadia Options picture is 142 x 24);
 *   <g> (id only: no transform);
 *   <style> (type) holding one to PG_MAX_RULES rules ".<class> { ... }"
 *   with fill (#rgb, #rrggbb, none or url(#<the gradient's id>)), stroke
 *   (#rgb, #rrggbb or none), stroke-width, stroke-miterlimit,
 *   stroke-linecap (butt, round or square), stroke-linejoin (miter, the
 *   join drawn and SVG's default) and paint-order; one to
 *   PG_MAX_LAYERS <path>s (id, class naming a rule, which several paths
 *   may name, d, fill-rule nonzero or evenodd) whose data uses M L H V Q C
 *   Z in absolute and relative forms with implicit repeats; a subpath may
 *   end without a close (SVG's rule: its fill is closed by a straight line
 *   back to its start, as a browser fills it, and its stroke is not: the
 *   stroke's two ends are drawn with its rule's line cap; the Fire game
 *   controller's Back arrow is such a fill); painted in file order, each
 *   over the ones before.  A fill url names the one gradient the file may
 *   have: <defs> (no attributes, a child of the root) holding one
 *   <radialGradient> (id, cx, cy, r over 0) or <linearGradient> (id, x1, y1,
 *   x2, y2 as plain numbers, x2 required: SVG's default for it is a
 *   percentage; x1, y1 and y2 default to 0; the vector from (x1, y1) to
 *   (x2, y2) of some length), each with gradientUnits="userSpaceOnUse",
 *   which is required, and an optional gradientTransform of one
 *   matrix(a,b,c,d,e,f) that can be inverted, holding 2 to 4 <stop>s
 *   (offset a number in 0 .. 1, never below the one before; stop-color #rgb
 *   or #rrggbb).  Refused with a named reason: objectBoundingBox units, a
 *   path or rule past the limits, a line cap or join other than those, a
 *   url no gradient answers, descending stops, attributes on <defs>, a
 *   linear gradient without its x2 or with a vector of no length, a rule or
 *   gradient nothing uses.
 *
 * How a piece is drawn, as a browser draws the file: the curves flattened
 * into segments at the output size; the fill by the file's rule; the stroke
 * (stroke-width wide, miter joins up to stroke-miterlimit and bevel joins
 * past it, SVG's stroke-linejoin default) built as outlines: a band along
 * every segment and a join piece at every vertex on the outer side of the
 * turn, and at an open subpath's two ends its cap (none for butt, a half
 * disc for round, a half-width square for square); paint-order "stroke"
 * first puts the fill over the stroke; all of it
 * clipped to the viewBox (the root's overflow).  Each layer's fill and
 * stroke go through
 * stb_truetype's scanline rasteriser (font.c ui__raster_polys), which sums
 * each polygon's signed area per pixel and takes its magnitude: so the
 * stroke's pieces are all given one orientation (they unite), and an
 * evenodd fill's contours are oriented by how deeply each is nested inside
 * the others (even depths one way, odd ones the other), which makes a hole
 * inside an outline cancel to zero, the even-odd result for outlines that
 * do not cross (the letters' holes: A, B, R, a, b ...).  A file of several
 * paths is that many layers, each drawn so, composited bottom to top in straight
 * colour; a gradient fill takes its colour at each texel's centre (the
 * point taken back through the gradient's transform, t its distance from
 * the centre over r for a radial gradient, its projection on the vector
 * from (x1, y1) to (x2, y2) over that vector's length for a linear one,
 * clamped to 0 .. 1, the stops' bytes interpolated).  A
 * file of one path is layer 0 alone, drawn with the arithmetic it always
 * had (pad_glyphs_test holds every set piece's texels to their hashes).
 *
 * What is drawn is the piece's ink, not its viewBox (pad_glyphs.h): the
 * files place their letters differently in boxes of several sizes, so each
 * piece's ink box is measured once from the outline (pgInk) and every
 * raster, cell and aspect is that box at the set's lettering height
 * (pgRefs).
 */
#include "pad_glyphs.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui_internal.h"

#ifdef ICO_RD
#include "rd.h"
#endif

/* the files, embedded at build time (pad_glyphs.cmake, embed_font.cmake):
   ui_pad_<set>_<button>_svg[], ui_pad_<set>_<button>_svg_size; each set
   the buttons of its list _ui_pad_glyph_set_<set> there */
#define PG_SVG(set, b)                                                                             \
    extern const unsigned char ui_pad_##set##_##b##_svg[];                                         \
    extern const unsigned int ui_pad_##set##_##b##_svg_size;
#define PG_FACES(set)                                                                              \
    PG_SVG(set, cross)                                                                             \
    PG_SVG(set, circle)                                                                            \
    PG_SVG(set, square)                                                                            \
    PG_SVG(set, triangle)
#define PG_SHOULDERS(set)                                                                          \
    PG_SVG(set, l1)                                                                                \
    PG_SVG(set, r1)                                                                                \
    PG_SVG(set, l2)                                                                                \
    PG_SVG(set, r2)
#define PG_STICKS(set)                                                                             \
    PG_SVG(set, l3)                                                                                \
    PG_SVG(set, r3)
PG_FACES(xbox)
PG_SHOULDERS(xbox)
PG_STICKS(xbox)
PG_SVG(xbox, select)
PG_FACES(nintendo)
PG_SHOULDERS(nintendo)
PG_STICKS(nintendo)
PG_SVG(nintendo, select)
PG_FACES(wii_classic)
PG_SHOULDERS(wii_classic)
PG_SVG(wii_classic, select)
PG_FACES(gamecube)
PG_SVG(gamecube, r1)
PG_SVG(gamecube, l2)
PG_SVG(gamecube, r2)
PG_FACES(joycon)
PG_SVG(joycon, l1)
PG_SVG(joycon, r1)
PG_SVG(joycon, l3)
PG_FACES(ouya)
PG_SHOULDERS(ouya)
PG_STICKS(ouya)
PG_FACES(dreamcast)
PG_SHOULDERS(dreamcast)
PG_SVG(dreamcast, select)
PG_FACES(first_xbox)
PG_SHOULDERS(first_xbox)
PG_STICKS(first_xbox)
PG_SVG(first_xbox, select)
PG_SVG(psp_vita, l1)
PG_SVG(psp_vita, r1)
PG_FACES(wii_remote)
PG_SVG(wii_remote, l1)
PG_SVG(wii_remote, l2)
PG_SVG(wii_remote, select)
PG_FACES(wii_classic_pro)
PG_SHOULDERS(wii_classic_pro)
PG_SVG(wii_classic_pro, select)
PG_FACES(n64)
PG_SHOULDERS(n64)
PG_SVG(n64, select)
PG_FACES(xbox_one)
PG_SHOULDERS(xbox_one)
PG_STICKS(xbox_one)
PG_SVG(xbox_one, select)
PG_FACES(stadia)
PG_SVG(stadia, select)
PG_FACES(luna)
PG_SHOULDERS(luna)
PG_STICKS(luna)
PG_SVG(luna, select)
PG_FACES(fire)
PG_SVG(fire, select)
PG_SVG(ps4, select)
PG_FACES(shield)
PG_SHOULDERS(shield)
PG_STICKS(shield)
PG_SVG(shield, select)

typedef struct PgSource {
    const unsigned char *data;
    const unsigned int *size;
} PgSource;

#define PG_REF(set, b) {ui_pad_##set##_##b##_svg, &ui_pad_##set##_##b##_svg_size}
/* a set's row: each piece it ships at its place (pad_glyphs.h's order); a
   piece it has no file for stays zero (missing, not refused) */
#define PG_AT_FACES(set)                                                                           \
    [0] = PG_REF(set, cross), [1] = PG_REF(set, circle), [2] = PG_REF(set, square),                \
    [3] = PG_REF(set, triangle)
#define PG_AT_SHOULDERS(set)                                                                       \
    [4] = PG_REF(set, l1), [5] = PG_REF(set, r1), [6] = PG_REF(set, l2), [7] = PG_REF(set, r2)
#define PG_AT_STICKS(set) [8] = PG_REF(set, l3), [9] = PG_REF(set, r3)
#define PG_AT_SELECT(set) [10] = PG_REF(set, select)

#define PG_SETS (ICO_PAD_GLYPHS_COUNT - 1) /* the styles with files: Xbox .. */

static const PgSource s_embedded[PG_SETS][PAD_GLYPHS_PIECES] = {
    /* Back on Select */
    [ICO_PAD_GLYPHS_XBOX - 1] = {PG_AT_FACES(xbox), PG_AT_SHOULDERS(xbox), PG_AT_STICKS(xbox),
                                 PG_AT_SELECT(xbox)},
    /* Minus on Select (the Nintendo and Wii sets' one file) */
    [ICO_PAD_GLYPHS_NINTENDO - 1] = {PG_AT_FACES(nintendo), PG_AT_SHOULDERS(nintendo),
                                     PG_AT_STICKS(nintendo), PG_AT_SELECT(nintendo)},
    /* L1 and R1 the pressed L and R: that controller's analog-digital
       triggers press its shoulder buttons at the end of their pull */
    [ICO_PAD_GLYPHS_WII_CLASSIC - 1] = {PG_AT_FACES(wii_classic), PG_AT_SHOULDERS(wii_classic),
                                        PG_AT_SELECT(wii_classic)},
    /* no left shoulder button, no stick buttons */
    [ICO_PAD_GLYPHS_GAMECUBE - 1] = {PG_AT_FACES(gamecube), [5] = PG_REF(gamecube, r1),
                                     [6] = PG_REF(gamecube, l2), [7] = PG_REF(gamecube, r2)},
    /* SL and SR, one stick; no triggers in SDL's sideways layout */
    [ICO_PAD_GLYPHS_JOYCON - 1] = {PG_AT_FACES(joycon), [4] = PG_REF(joycon, l1),
                                   [5] = PG_REF(joycon, r1), [8] = PG_REF(joycon, l3)},
    /* the shoulders and sticks the Xbox set's files (the same layout) */
    [ICO_PAD_GLYPHS_OUYA - 1] = {PG_AT_FACES(ouya), PG_AT_SHOULDERS(ouya), PG_AT_STICKS(ouya)},
    /* C and Z on L1 and R1, the L and R triggers on L2 and R2, D on Select;
       no stick buttons */
    [ICO_PAD_GLYPHS_DREAMCAST - 1] = {PG_AT_FACES(dreamcast), PG_AT_SHOULDERS(dreamcast),
                                      PG_AT_SELECT(dreamcast)},
    /* White and Black on L1 and R1, its own Back on Select */
    [ICO_PAD_GLYPHS_FIRST_XBOX - 1] = {PG_AT_FACES(first_xbox), PG_AT_SHOULDERS(first_xbox),
                                       PG_AT_STICKS(first_xbox), PG_AT_SELECT(first_xbox)},
    /* the shoulders alone: the faces are the disc's own pictures */
    [ICO_PAD_GLYPHS_PSP_VITA - 1] = {[4] = PG_REF(psp_vita, l1), [5] = PG_REF(psp_vita, r1)},
    /* A, B, 1, 2 and the Nunchuk's C and Z; Minus on Select */
    [ICO_PAD_GLYPHS_WII_REMOTE - 1] = {PG_AT_FACES(wii_remote), [4] = PG_REF(wii_remote, l1),
                                       [6] = PG_REF(wii_remote, l2), PG_AT_SELECT(wii_remote)},
    /* all-digital shoulders: the plain L and R on L1 and R1 */
    [ICO_PAD_GLYPHS_WII_CLASSIC_PRO - 1] = {PG_AT_FACES(wii_classic_pro),
                                            PG_AT_SHOULDERS(wii_classic_pro),
                                            PG_AT_SELECT(wii_classic_pro)},
    /* A, B, C-Down and C-Left on the faces, Z and R on L1 and R1, C-Up
       and C-Right on L2 and R2, L on Select (R and L the Nintendo set's
       files); no stick buttons */
    [ICO_PAD_GLYPHS_N64 - 1] = {PG_AT_FACES(n64), PG_AT_SHOULDERS(n64), PG_AT_SELECT(n64)},
    /* the Xbox set's files, View on Select */
    [ICO_PAD_GLYPHS_XBOX_ONE - 1] = {PG_AT_FACES(xbox_one), PG_AT_SHOULDERS(xbox_one),
                                     PG_AT_STICKS(xbox_one), PG_AT_SELECT(xbox_one)},
    /* the Nintendo set's white A, B, X and Y files at the Xbox places,
       Options on Select; the shoulders and sticks the disc's (the
       controller's are PlayStation's) */
    [ICO_PAD_GLYPHS_STADIA - 1] = {PG_AT_FACES(stadia), PG_AT_SELECT(stadia)},
    /* the Xbox set's files, the action button on Select */
    [ICO_PAD_GLYPHS_LUNA - 1] = {PG_AT_FACES(luna), PG_AT_SHOULDERS(luna), PG_AT_STICKS(luna),
                                 PG_AT_SELECT(luna)},
    /* the second model's coloured B, X and Y, the Nintendo set's white A,
       Back on Select; the shoulders and sticks the disc's */
    [ICO_PAD_GLYPHS_FIRE - 1] = {PG_AT_FACES(fire), PG_AT_SELECT(fire)},
    /* the touchpad on Select alone: the rest is the disc's */
    [ICO_PAD_GLYPHS_PS4 - 1] = {PG_AT_SELECT(ps4)},
    /* the Xbox set's files, the SHIELD controller's Back on Select */
    [ICO_PAD_GLYPHS_SHIELD - 1] = {PG_AT_FACES(shield), PG_AT_SHOULDERS(shield),
                                   PG_AT_STICKS(shield), PG_AT_SELECT(shield)},
};

/* each set's directory under port/assets/buttons (pad_glyphs.cmake
   _ui_pad_glyph_sets, the same order) and each style's name */
static const char *const kSetDir[PG_SETS] = {
    "xbox",       "nintendo", "wii_classic", "gamecube",        "joycon", "ouya",     "dreamcast",
    "first_xbox", "psp_vita", "wii_remote",  "wii_classic_pro", "n64",    "xbox_one", "stadia",
    "luna",       "fire",     "ps4",         "shield"};
static const char *const kPieceName[PAD_GLYPHS_PIECES] = {
    "cross", "circle", "square", "triangle", "l1", "r1", "l2", "r2", "l3", "r3", "select"};
static const char *const kStyleName[ICO_PAD_GLYPHS_COUNT] = {"PlayStation",
                                                             "Xbox",
                                                             "Nintendo",
                                                             "Wii Classic Controller",
                                                             "GameCube",
                                                             "Sideways Joy-Con",
                                                             "Ouya",
                                                             "Dreamcast",
                                                             "First Xbox",
                                                             "PSP/Vita",
                                                             "Wii Remote + Nunchuk",
                                                             "Wii Classic Controller Pro",
                                                             "Nintendo 64",
                                                             "Xbox One / Series",
                                                             "Stadia",
                                                             "Amazon Luna",
                                                             "Amazon Fire",
                                                             "PlayStation 4 / 5",
                                                             "NVIDIA SHIELD"};
_Static_assert(sizeof(kSetDir) / sizeof(kSetDir[0]) == PG_SETS &&
                   sizeof(kStyleName) / sizeof(kStyleName[0]) == ICO_PAD_GLYPHS_COUNT &&
                   sizeof(s_embedded) / sizeof(s_embedded[0]) == PG_SETS,
               "a set's directory, name and row for every style with files");

/* The reader's bounds: a file, its path commands, its nesting; a raster's
   flattened points and polygon points (the shipped files: under 900
   bytes, under 60 commands, a few hundred points at 256 rows) */
#define PG_MAX_SRC 8192
#define PG_MAX_OPS 512
#define PG_MAX_DEPTH 8
#define PG_MAX_FLAT 16384
#define PG_MAX_POLY (1 << 18)
#define PG_MAX_COORD 10000.0f
/* rows a CPU raster may ask for: the atlases' largest (pad_glyphs_bucket),
   which pad_glyphs_test's sweep covers at every height for the stick
   presses and at the nine atlas heights for the rest.  Past it the edge
   snap's fixed tolerance (PG_FLAT_EPS) is not checked: the Xbox RB's
   outline tripped the rasteriser's check at 981 rows */
#define PG_MAX_PX 256
/* a viewBox's sides at most this many times each other, and a raster's at
   most this many times PG_MAX_PX texels each way: the widest picture is
   the Stadia Options (a 142 x 24 viewBox, its ink 142 x 24 units, 1515
   texels wide at 256 rows) */
#define PG_MAX_ASPECT 6.0f

typedef struct PgOp {
    char op; /* 'M' 'L' 'Q' 'C' 'Z', absolute user units */
    float p[6];
} PgOp;

/* a file's paths (layers, painted in file order), its style rules and its
   gradient's stops: the contributed files use up to four paths (the
   sideways Joy-Con's faces, the PSP/Vita shoulders) and three rules (the
   PSP/Vita shoulders); the limits leave room for twice that */
#define PG_MAX_LAYERS 8
#define PG_MAX_RULES 6
#define PG_MIN_STOPS 2
#define PG_MAX_STOPS 4

/* stroke-linecap: what an open subpath's two ends get (SVG's initial value
   butt: nothing past the end) */
enum { PG_CAP_BUTT = 0, PG_CAP_ROUND, PG_CAP_SQUARE };

/* one path and the paint of the rule it names */
typedef struct PgLayer {
    uint8_t fill[3], stroke[3];
    int hasFill, hasStroke, evenodd, strokeFirst;
    int fillGrad; /* the fill is the piece's gradient (fill: url(#id)) */
    float strokeW, miter;
    int cap; /* PG_CAP_*: an open subpath's ends */
    int nops;
    PgOp *ops; /* malloc'd, nops */
} PgLayer;

/* the one gradient (userSpaceOnUse): a radialGradient's centre and radius
   or a linearGradient's vector (x1, y1) to (x2, y2), in its own space, m =
   matrix(a, b, c, d, e, f) into user space, inv the inverse of its 2 x 2
   part (a c / b d) */
typedef struct PgGrad {
    int on, linear;
    char id[32];
    float cx, cy, r;
    float x1, y1, x2, y2;
    float m[6], inv[4];
    int nstops;
    float off[PG_MAX_STOPS];
    uint8_t rgb[PG_MAX_STOPS][3];
} PgGrad;

typedef struct PgPiece {
    int valid;
    char why[160];
    float vbx, vby, vbw, vbh;
    int nlayers;
    PgLayer layer[PG_MAX_LAYERS];
    PgGrad grad;
    /* the ink box (user units from the viewBox's corner), the outline's
       own top and height (no stroke), whether the piece is a capital or
       ascender letter (tall) and its lettering height in user units (ref:
       pgRefs, per set) */
    float ix0, iy0, ix1, iy1;
    float oy0, oh;
    int tall;
    float ref;
} PgPiece;

static struct {
    int inited;
    PgPiece piece[PG_SETS][PAD_GLYPHS_PIECES];
    int complete[PG_SETS];
    int style;
    unsigned char refusedLogged[ICO_PAD_GLYPHS_COUNT];
    unsigned stale[ICO_PAD_GLYPHS_COUNT]; /* bumped when a set's pieces change */
} s_pg;

#ifdef ICO_RD
static void atlasSweep(void);
#endif

/* which pieces each set has a file for (or a test gave one), and the
   start-up line's appender: kept at the file's end */
#define PG_LOG_LINE 1024
static int pgPresent(int s, int g);
static void pgSetPresent(int s, int g, int on);
static int pgAbsent(int g); /* pad_glyphs_set_absent's (the file's end) */
#if defined(__GNUC__)
__attribute__((format(printf, 4, 5)))
#endif
static void pgAppend(char *line, size_t size, size_t *at, const char *fmt, ...);

/* the source pictures (the full-pull pair, PAD_GLYPHS_SRC_*): their pieces,
   the override of each set piece and their own atlases' key and staleness,
   kept at the file's end (srcInit .. srcStale) */
static void srcInit(void);
static const PgPiece *overrideOf(int glyph);
#ifdef ICO_RD
static unsigned srcStale(void);
static int srcAnyOverride(void);
#endif

/* the disc's button pictures held by the port (pad_glyphs_disc_store):
   their atlas key's staleness, whether any are held and their atlas's
   texels, kept at the file's end */
#ifdef ICO_RD
static unsigned discStale(void);
static int discHeld(void);
static int discAtlasCpu(PadGlyphsAtlasCpu *a, int *src);
#endif

/* ============================================================ the reader */

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
static int pgFail(PgPiece *pc, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(pc->why, sizeof(pc->why), fmt, ap);
    va_end(ap);
    pc->valid = 0;
    return 0;
}

static int isWs(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static int isDigit(char c)
{
    return c >= '0' && c <= '9';
}

static int isAlpha(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static int isNameCh(char c)
{
    return isAlpha(c) || isDigit(c) || c == '-' || c == '_' || c == ':' || c == '.';
}

static void skipWs(const char **p, const char *e)
{
    while (*p < e && isWs(**p)) {
        (*p)++;
    }
}

static int startsWith(const char *p, const char *e, const char *lit)
{
    const size_t n = strlen(lit);
    return (size_t)(e - p) >= n && memcmp(p, lit, n) == 0;
}

/* name [p, e) equals lit */
static int nameIs(const char *p, size_t n, const char *lit)
{
    return strlen(lit) == n && memcmp(p, lit, n) == 0;
}

/* an SVG number (sign, digits, fraction, exponent), after optional white
   space and commas; locale-free.  0 when there is none. */
static int pgNum(const char **pp, const char *e, float *out)
{
    const char *p = *pp;
    while (p < e && (isWs(*p) || *p == ',')) {
        p++;
    }
    double sign = 1.0, v = 0.0;
    int digits = 0;
    if (p < e && (*p == '+' || *p == '-')) {
        sign = *p == '-' ? -1.0 : 1.0;
        p++;
    }
    while (p < e && isDigit(*p)) {
        v = v * 10.0 + (double)(*p - '0');
        digits++;
        p++;
    }
    if (p < e && *p == '.') {
        double f = 0.1;
        p++;
        while (p < e && isDigit(*p)) {
            v += (double)(*p - '0') * f;
            f *= 0.1;
            digits++;
            p++;
        }
    }
    if (!digits) {
        return 0;
    }
    if (p < e && (*p == 'e' || *p == 'E')) {
        const char *q = p + 1;
        int es = 1, ex = 0;
        if (q < e && (*q == '+' || *q == '-')) {
            es = *q == '-' ? -1 : 1;
            q++;
        }
        if (q < e && isDigit(*q)) {
            while (q < e && isDigit(*q)) {
                if (ex < 100) {
                    ex = ex * 10 + (*q - '0');
                }
                q++;
            }
            v *= pow(10.0, (double)(es * ex));
            p = q;
        }
    }
    v *= sign;
    if (!(fabs(v) <= (double)PG_MAX_COORD)) {
        return 0;
    }
    *out = (float)v;
    *pp = p;
    return 1;
}

static int hexVal(char c)
{
    if (isDigit(c)) {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

/* #rgb, #rrggbb or none: 1 with *on and rgb, 0 for anything else */
static int pgColour(const char *v, size_t n, int *on, uint8_t rgb[3])
{
    if (nameIs(v, n, "none")) {
        *on = 0;
        return 1;
    }
    if ((n != 4 && n != 7) || v[0] != '#') {
        return 0;
    }
    for (size_t i = 1; i < n; i++) {
        if (hexVal(v[i]) < 0) {
            return 0;
        }
    }
    for (int k = 0; k < 3; k++) {
        rgb[k] = n == 7 ? (uint8_t)(hexVal(v[1 + 2 * k]) * 16 + hexVal(v[2 + 2 * k]))
                        : (uint8_t)(hexVal(v[1 + k]) * 17);
    }
    *on = 1;
    return 1;
}

/* a plain number filling the whole value (an optional "px" after it) */
static int pgValueNum(const char *v, size_t n, float *out)
{
    const char *p = v, *e = v + n;
    if (n >= 2 && v[n - 2] == 'p' && v[n - 1] == 'x') {
        e -= 2;
    }
    if (!pgNum(&p, e, out)) {
        return 0;
    }
    return p == e;
}

/* paint-order: the listed tokens first, the rest in the default order
   (fill, stroke, markers); strokeFirst when stroke comes before fill */
static int pgPaintOrder(const char *v, size_t n, int *strokeFirst)
{
    const char *p = v, *e = v + n;
    int posFill = -1, posStroke = -1, pos = 0, normal = 0;
    while (p < e) {
        skipWs(&p, e);
        if (p >= e) {
            break;
        }
        const char *t = p;
        while (p < e && !isWs(*p)) {
            p++;
        }
        const size_t tn = (size_t)(p - t);
        if (nameIs(t, tn, "normal")) {
            normal = 1;
        } else if (nameIs(t, tn, "fill")) {
            posFill = pos;
        } else if (nameIs(t, tn, "stroke")) {
            posStroke = pos;
        } else if (!nameIs(t, tn, "markers")) {
            return 0;
        }
        pos++;
    }
    if (normal && pos != 1) {
        return 0;
    }
    if (posStroke < 0) {
        *strokeFirst = 0;
    } else if (posFill < 0) {
        *strokeFirst = 1;
    } else {
        *strokeFirst = posStroke < posFill;
    }
    return 1;
}

static void trim(const char **v, size_t *n)
{
    while (*n && isWs(**v)) {
        (*v)++;
        (*n)--;
    }
    while (*n && isWs((*v)[*n - 1])) {
        (*n)--;
    }
}

/* a style rule: its class, the paint it gives a path (no ops) and the id
   its fill url names (resolved against the gradient at the end of the
   parse) */
typedef struct PgRule {
    char cls[32];
    PgLayer paint;
    char url[32];
} PgRule;

/* SVG's initial values: a black fill, no stroke, width 1, miter limit 4 */
static void pgPaintDefaults(PgLayer *ly)
{
    memset(ly, 0, sizeof(*ly));
    ly->hasFill = 1;
    ly->strokeW = 1.0f;
    ly->miter = 4.0f;
}

/* fill: url(#id): 1 with the id copied, 0 when v is not that form */
static int pgUrl(const char *v, size_t n, char *id, size_t idSize)
{
    if (n < 7 || memcmp(v, "url(#", 5) != 0 || v[n - 1] != ')') {
        return 0;
    }
    const size_t k = n - 6;
    if (k == 0 || k >= idSize) {
        return 0;
    }
    for (size_t i = 0; i < k; i++) {
        if (!isNameCh(v[5 + i])) {
            return 0;
        }
    }
    memcpy(id, v + 5, k);
    id[k] = '\0';
    return 1;
}

/* the <style> text: one to PG_MAX_RULES rules ".class { ... }" */
static int pgCss(PgPiece *pc, const char *p, const char *e, PgRule *rules, int *nrules)
{
    *nrules = 0;
    skipWs(&p, e);
    if (p >= e) {
        return pgFail(pc, "the style is not one class rule");
    }
    while (p < e) {
        if (*nrules >= PG_MAX_RULES) {
            return pgFail(pc, "more than %d style rules", PG_MAX_RULES);
        }
        PgRule *ru = &rules[*nrules];
        memset(ru, 0, sizeof(*ru));
        pgPaintDefaults(&ru->paint);
        if (*p != '.') {
            return pgFail(pc, "the style is not one class rule");
        }
        p++;
        const char *c0 = p;
        while (p < e && (isAlpha(*p) || isDigit(*p) || *p == '-' || *p == '_')) {
            p++;
        }
        const size_t cn = (size_t)(p - c0);
        if (cn == 0 || cn >= sizeof(ru->cls)) {
            return pgFail(pc, "the style's class name");
        }
        memcpy(ru->cls, c0, cn);
        ru->cls[cn] = '\0';
        for (int k = 0; k < *nrules; k++) {
            if (strcmp(rules[k].cls, ru->cls) == 0) {
                return pgFail(pc, "two style rules for the class %s", ru->cls);
            }
        }
        skipWs(&p, e);
        if (p >= e || *p != '{') {
            return pgFail(pc, "the style is not one class rule");
        }
        p++;
        PgLayer *ly = &ru->paint;
        for (;;) {
            skipWs(&p, e);
            if (p >= e) {
                return pgFail(pc, "the style rule is not closed");
            }
            if (*p == '}') {
                p++;
                break;
            }
            const char *n0 = p;
            while (p < e && (isAlpha(*p) || *p == '-')) {
                p++;
            }
            const size_t nn = (size_t)(p - n0);
            skipWs(&p, e);
            if (nn == 0 || p >= e || *p != ':') {
                return pgFail(pc, "a style declaration that cannot be read");
            }
            p++;
            const char *v = p;
            while (p < e && *p != ';' && *p != '}') {
                p++;
            }
            size_t vn = (size_t)(p - v);
            trim(&v, &vn);
            if (p < e && *p == ';') {
                p++;
            }
            float f = 0.0f;
            if (nameIs(n0, nn, "fill")) {
                if (pgUrl(v, vn, ru->url, sizeof(ru->url))) {
                    ly->hasFill = 1;
                    ly->fillGrad = 1;
                } else if (!pgColour(v, vn, &ly->hasFill, ly->fill)) {
                    return pgFail(pc, "the fill colour is not #rgb, #rrggbb, none or url(#id)");
                } else {
                    ly->fillGrad = 0;
                    ru->url[0] = '\0';
                }
            } else if (nameIs(n0, nn, "stroke")) {
                if (!pgColour(v, vn, &ly->hasStroke, ly->stroke)) {
                    return pgFail(pc, "the stroke colour is not #rgb, #rrggbb or none");
                }
            } else if (nameIs(n0, nn, "stroke-width")) {
                if (!pgValueNum(v, vn, &f) || f < 0.0f || f > 64.0f) {
                    return pgFail(pc, "the stroke width");
                }
                ly->strokeW = f;
            } else if (nameIs(n0, nn, "stroke-miterlimit")) {
                if (!pgValueNum(v, vn, &f) || f < 1.0f || f > 1000.0f) {
                    return pgFail(pc, "the stroke miter limit");
                }
                ly->miter = f;
            } else if (nameIs(n0, nn, "paint-order")) {
                if (!pgPaintOrder(v, vn, &ly->strokeFirst)) {
                    return pgFail(pc, "the paint order");
                }
            } else if (nameIs(n0, nn, "stroke-linecap")) {
                if (nameIs(v, vn, "butt")) {
                    ly->cap = PG_CAP_BUTT;
                } else if (nameIs(v, vn, "round")) {
                    ly->cap = PG_CAP_ROUND;
                } else if (nameIs(v, vn, "square")) {
                    ly->cap = PG_CAP_SQUARE;
                } else {
                    return pgFail(pc, "the line cap is not butt, round or square");
                }
            } else if (nameIs(n0, nn, "stroke-linejoin")) {
                /* the join drawn (pgStroke): miter up to the miter limit,
                   bevel past it, which is SVG's "miter" */
                if (!nameIs(v, vn, "miter")) {
                    return pgFail(pc, "the line join is not miter");
                }
            } else {
                return pgFail(pc, "the style property \"%.*s\"", (int)(nn > 40 ? 40 : nn), n0);
            }
        }
        (*nrules)++;
        skipWs(&p, e);
    }
    return 1;
}

static int pgEmit(PgPiece *pc, PgOp *ops, int *n, char op, const float *p, int np)
{
    if (*n >= PG_MAX_OPS) {
        return pgFail(pc, "more than %d path commands", PG_MAX_OPS);
    }
    PgOp *o = &ops[(*n)++];
    memset(o, 0, sizeof(*o));
    o->op = op;
    for (int i = 0; i < np; i++) {
        o->p[i] = p[i];
    }
    return 1;
}

/* the path data into absolute ops; a subpath may end without a close (its
   fill closed back to its start, its stroke's ends capped: flatten keeps
   which contours were closed) */
static int pgPath(PgPiece *pc, const char *d, size_t len, PgOp *ops, int *nops)
{
    const char *p = d, *e = d + len;
    float cx = 0.0f, cy = 0.0f, sx = 0.0f, sy = 0.0f;
    char cmd = 0;
    int haveSub = 0, closed = 0;

    *nops = 0;
    for (;;) {
        while (p < e && (isWs(*p) || *p == ',')) {
            p++;
        }
        if (p >= e) {
            break;
        }
        if (isAlpha(*p)) {
            const char c = *p++;
            if (!strchr("MmLlHhVvQqCcZz", c)) {
                return pgFail(pc, "the path command '%c'", c);
            }
            cmd = c;
            if (c == 'Z' || c == 'z') {
                if (!haveSub) {
                    return pgFail(pc, "a close before any subpath");
                }
                if (!pgEmit(pc, ops, nops, 'Z', NULL, 0)) {
                    return 0;
                }
                cx = sx;
                cy = sy;
                closed = 1;
                continue;
            }
        } else if (!cmd) {
            return pgFail(pc, "path data before a command");
        } else if (cmd == 'Z' || cmd == 'z') {
            return pgFail(pc, "numbers after a close");
        }
        const char lc = (char)(cmd | 0x20);
        const int rel = cmd == lc;
        const int argc = lc == 'h' || lc == 'v' ? 1 : lc == 'q' ? 4 : lc == 'c' ? 6 : 2;
        float a[6];
        for (int i = 0; i < argc; i++) {
            if (!pgNum(&p, e, &a[i])) {
                return pgFail(pc, "the path command '%c' lacks a number", cmd);
            }
        }
        if (lc == 'm') {
            cx = rel ? cx + a[0] : a[0];
            cy = rel ? cy + a[1] : a[1];
            sx = cx;
            sy = cy;
            const float pt[2] = {cx, cy};
            if (!pgEmit(pc, ops, nops, 'M', pt, 2)) {
                return 0;
            }
            haveSub = 1;
            closed = 0;
            cmd = rel ? 'l' : 'L'; /* the implicit repeats of a moveto are linetos */
            continue;
        }
        if (!haveSub) {
            return pgFail(pc, "a drawing command before the first moveto");
        }
        if (closed) {
            /* after a close the next subpath starts at the same point */
            const float pt[2] = {sx, sy};
            if (!pgEmit(pc, ops, nops, 'M', pt, 2)) {
                return 0;
            }
            closed = 0;
        }
        const float ox = rel ? cx : 0.0f, oy = rel ? cy : 0.0f;
        float q[6];
        char op;
        int np;
        switch (lc) {
        case 'l':
            q[0] = ox + a[0];
            q[1] = oy + a[1];
            op = 'L';
            np = 2;
            break;
        case 'h':
            q[0] = ox + a[0];
            q[1] = cy;
            op = 'L';
            np = 2;
            break;
        case 'v':
            q[0] = cx;
            q[1] = oy + a[0];
            op = 'L';
            np = 2;
            break;
        case 'q':
            for (int i = 0; i < 4; i++) {
                q[i] = (i & 1 ? oy : ox) + a[i];
            }
            op = 'Q';
            np = 4;
            break;
        default: /* 'c' */
            for (int i = 0; i < 6; i++) {
                q[i] = (i & 1 ? oy : ox) + a[i];
            }
            op = 'C';
            np = 6;
            break;
        }
        for (int i = 0; i < np; i++) {
            if (!(fabsf(q[i]) <= PG_MAX_COORD)) {
                return pgFail(pc, "a path point out of range");
            }
        }
        if (!pgEmit(pc, ops, nops, op, q, np)) {
            return 0;
        }
        cx = q[np - 2];
        cy = q[np - 1];
    }
    if (*nops == 0) {
        return pgFail(pc, "an empty path");
    }
    return 1;
}

/* one attribute: name, value (quotes off); 0 at the tag's end; -1 bad */
static int pgAttr(const char **pp, const char *e, const char **name, size_t *nameN,
                  const char **val, size_t *valN)
{
    const char *p = *pp;
    skipWs(&p, e);
    if (p >= e || *p == '>' || *p == '/') {
        *pp = p;
        return 0;
    }
    const char *n0 = p;
    while (p < e && isNameCh(*p)) {
        p++;
    }
    if (p == n0) {
        return -1;
    }
    *name = n0;
    *nameN = (size_t)(p - n0);
    skipWs(&p, e);
    if (p >= e || *p != '=') {
        return -1;
    }
    p++;
    skipWs(&p, e);
    if (p >= e || (*p != '"' && *p != '\'')) {
        return -1;
    }
    const char q = *p++;
    const char *v0 = p;
    while (p < e && *p != q) {
        if (*p == '&' || *p == '<') {
            return -1; /* no entities */
        }
        p++;
    }
    if (p >= e) {
        return -1;
    }
    *val = v0;
    *valN = (size_t)(p - v0);
    *pp = p + 1;
    return 1;
}

enum { EL_SVG = 1, EL_STYLE, EL_G, EL_PATH, EL_DEFS, EL_RADIAL, EL_LINEAR, EL_STOP };

/* the gradient attributes read (pgParse's gradC): a radial gradient's cx,
   cy and r, a linear one's x1, y1, x2 and y2 */
enum {
    PG_GA_CX = 1,
    PG_GA_CY = 2,
    PG_GA_R = 4,
    PG_GA_X1 = 8,
    PG_GA_Y1 = 16,
    PG_GA_X2 = 32,
    PG_GA_Y2 = 64
};

/* gradientTransform: exactly one matrix(a, b, c, d, e, f) */
static int pgMatrix(const char *v, size_t n, float m[6])
{
    const char *p = v, *e = v + n;
    skipWs(&p, e);
    if (!startsWith(p, e, "matrix")) {
        return 0;
    }
    p += 6;
    skipWs(&p, e);
    if (p >= e || *p != '(') {
        return 0;
    }
    p++;
    for (int i = 0; i < 6; i++) {
        if (!pgNum(&p, e, &m[i])) {
            return 0;
        }
    }
    skipWs(&p, e);
    if (p >= e || *p != ')') {
        return 0;
    }
    p++;
    skipWs(&p, e);
    return p == e;
}

/* the gradient read whole: its id, centre and radius (radial) or vector
   (linear), units and stops, and the inverse of its transform; 1, or 0
   with the refusal */
static int pgGradDone(PgPiece *pc, int haveC, int units)
{
    PgGrad *g = &pc->grad;
    if (!g->id[0]) {
        return pgFail(pc, "a gradient without an id");
    }
    if (g->linear) {
        /* SVG's x2 is 100 % when absent, a percentage this reader does not
           take; x1, y1 and y2 are 0 then in any units */
        if (!(haveC & PG_GA_X2)) {
            return pgFail(pc, "the linear gradient's x2 is required (its default is a "
                              "percentage)");
        }
        const float dx = g->x2 - g->x1, dy = g->y2 - g->y1;
        if (!(dx * dx + dy * dy > 1e-12f)) {
            return pgFail(pc, "the linear gradient's vector has no length");
        }
    } else if (haveC != (PG_GA_CX | PG_GA_CY | PG_GA_R) || !(g->r > 0.0f)) {
        return pgFail(pc, "the gradient's cx, cy and r (r over 0) are required");
    }
    if (units != 1) {
        return pgFail(pc, "the gradient's units are not userSpaceOnUse (objectBoundingBox, "
                          "SVG's default, is not drawn)");
    }
    if (g->nstops < PG_MIN_STOPS) {
        return pgFail(pc, "the gradient has %d stop%s (%d to %d)", g->nstops,
                      g->nstops == 1 ? "" : "s", PG_MIN_STOPS, PG_MAX_STOPS);
    }
    const double det = (double)g->m[0] * g->m[3] - (double)g->m[1] * g->m[2];
    if (!(fabs(det) > 1e-12)) {
        return pgFail(pc, "a gradient transform that cannot be inverted");
    }
    g->inv[0] = (float)(g->m[3] / det);
    g->inv[1] = (float)(-g->m[1] / det);
    g->inv[2] = (float)(-g->m[2] / det);
    g->inv[3] = (float)(g->m[0] / det);
    return 1;
}

static void pgFreeOps(PgPiece *pc)
{
    for (int i = 0; i < PG_MAX_LAYERS; i++) {
        free(pc->layer[i].ops);
        pc->layer[i].ops = NULL;
        pc->layer[i].nops = 0;
    }
}

/* one path's attributes as read */
typedef struct PgPathSrc {
    const char *d;
    size_t dn;
    char cls[32];
    int hasCls, evenodd;
} PgPathSrc;

/* the whole file into pc (its ops malloc'd); 1, or 0 with pc->why */
static int pgParse(PgPiece *pc, const char *src, size_t n)
{
    memset(pc, 0, sizeof(*pc));
    if (!src || n == 0) {
        return pgFail(pc, "an empty file");
    }
    if (n > PG_MAX_SRC) {
        return pgFail(pc, "larger than %d bytes", PG_MAX_SRC);
    }
    const char *p = src, *e = src + n;
    int stack[PG_MAX_DEPTH], depth = 0, sawSvg = 0, rootClosed = 0, paths = 0, styles = 0;
    int haveViewBox = 0, defs = 0, grads = 0, gradC = 0, gradUnits = 0;
    PgRule rules[PG_MAX_RULES];
    int nrules = 0;
    PgPathSrc ps[PG_MAX_LAYERS];
    memset(ps, 0, sizeof(ps));

    while (p < e) {
        if (*p != '<') {
            const char *t = p;
            while (p < e && *p != '<') {
                p++;
            }
            if (depth > 0 && stack[depth - 1] == EL_STYLE) {
                if (styles++) {
                    return pgFail(pc, "more than one style text");
                }
                if (!pgCss(pc, t, p, rules, &nrules)) {
                    return 0;
                }
            } else {
                for (const char *c = t; c < p; c++) {
                    if (!isWs(*c)) {
                        return pgFail(pc, "text outside the style");
                    }
                }
            }
            continue;
        }
        if (startsWith(p, e, "<?")) {
            if (sawSvg) {
                return pgFail(pc, "a processing instruction inside the picture");
            }
            const char *q = p + 2;
            while (q < e && !startsWith(q, e, "?>")) {
                q++;
            }
            if (q >= e) {
                return pgFail(pc, "an unclosed processing instruction");
            }
            p = q + 2;
            continue;
        }
        if (startsWith(p, e, "<!--")) {
            const char *q = p + 4;
            while (q < e && !startsWith(q, e, "-->")) {
                q++;
            }
            if (q >= e) {
                return pgFail(pc, "an unclosed comment");
            }
            p = q + 3;
            continue;
        }
        if (startsWith(p, e, "<!")) {
            return pgFail(pc, "a DOCTYPE or CDATA section");
        }
        const int closing = startsWith(p, e, "</");
        p += closing ? 2 : 1;
        const char *n0 = p;
        while (p < e && isNameCh(*p)) {
            p++;
        }
        const size_t nn = (size_t)(p - n0);
        int el = 0;
        if (nameIs(n0, nn, "svg")) {
            el = EL_SVG;
        } else if (nameIs(n0, nn, "style")) {
            el = EL_STYLE;
        } else if (nameIs(n0, nn, "g")) {
            el = EL_G;
        } else if (nameIs(n0, nn, "path")) {
            el = EL_PATH;
        } else if (nameIs(n0, nn, "defs")) {
            el = EL_DEFS;
        } else if (nameIs(n0, nn, "radialGradient")) {
            el = EL_RADIAL;
        } else if (nameIs(n0, nn, "linearGradient")) {
            el = EL_LINEAR;
        } else if (nameIs(n0, nn, "stop")) {
            el = EL_STOP;
        } else {
            return pgFail(pc, "the element <%.*s>", (int)(nn > 32 ? 32 : nn), n0);
        }
        if (closing) {
            skipWs(&p, e);
            if (p >= e || *p != '>' || depth == 0 || stack[depth - 1] != el) {
                return pgFail(pc, "a closing tag that does not match");
            }
            p++;
            depth--;
            if (depth == 0) {
                rootClosed = 1;
            }
            if ((el == EL_RADIAL || el == EL_LINEAR) && !pgGradDone(pc, gradC, gradUnits)) {
                return 0;
            }
            continue;
        }
        if (rootClosed) {
            return pgFail(pc, "content after the root");
        }
        if ((depth == 0) != (el == EL_SVG)) {
            return pgFail(pc, depth == 0 ? "the root is not <svg>" : "a nested <svg>");
        }
        if (depth > 0 && (stack[depth - 1] == EL_STYLE || stack[depth - 1] == EL_PATH)) {
            return pgFail(pc, "an element inside <style> or <path>");
        }
        /* the gradient's nesting: <defs> a child of the root, the gradient
           <defs>' only kind of child, <stop> the gradient's */
        const int parent = depth > 0 ? stack[depth - 1] : 0;
        const int isGrad = el == EL_RADIAL || el == EL_LINEAR;
        if (parent == EL_STOP) {
            return pgFail(pc, "an element inside <stop>");
        }
        if ((parent == EL_DEFS) != isGrad) {
            return pgFail(pc, isGrad ? "a gradient outside <defs>"
                                     : "an element other than a gradient in <defs>");
        }
        if ((parent == EL_RADIAL || parent == EL_LINEAR) != (el == EL_STOP)) {
            return pgFail(pc, el == EL_STOP ? "a <stop> outside the gradient"
                                            : "an element other than <stop> in the gradient");
        }
        if (el == EL_DEFS && (parent != EL_SVG || defs++)) {
            return pgFail(pc, "a <defs> that is not the root's one child <defs>");
        }
        if (isGrad && grads++) {
            return pgFail(pc, "more than one gradient");
        }
        if (isGrad) {
            pc->grad.on = 1;
            pc->grad.linear = el == EL_LINEAR;
            pc->grad.m[0] = pc->grad.m[3] = 1.0f; /* no transform: the identity */
        }
        if (el == EL_STOP && pc->grad.nstops >= PG_MAX_STOPS) {
            return pgFail(pc, "more than %d gradient stops", PG_MAX_STOPS);
        }
        if (el == EL_SVG) {
            sawSvg = 1;
        }
        if (el == EL_PATH && paths >= PG_MAX_LAYERS) {
            return pgFail(pc, "more than %d <path>s", PG_MAX_LAYERS);
        }
        PgPathSrc *path = el == EL_PATH ? &ps[paths++] : NULL;
        int stopOff = 0, stopCol = 0;
        for (;;) {
            const char *an = NULL, *av = NULL;
            size_t ann = 0, avn = 0;
            const int r = pgAttr(&p, e, &an, &ann, &av, &avn);
            if (r < 0) {
                return pgFail(pc, "an attribute that cannot be read");
            }
            if (r == 0) {
                break;
            }
            int ok = el != EL_DEFS && nameIs(an, ann, "id");
            if (el == EL_SVG) {
                if (nameIs(an, ann, "viewBox")) {
                    const char *vp = av, *ve = av + avn;
                    float v[4];
                    for (int i = 0; i < 4; i++) {
                        if (!pgNum(&vp, ve, &v[i])) {
                            return pgFail(pc, "the viewBox");
                        }
                    }
                    skipWs(&vp, ve);
                    if (vp != ve ||
                        !(v[2] >= 1.0f && v[3] >= 1.0f && v[2] <= 1000.0f && v[3] <= 1000.0f &&
                          v[2] <= PG_MAX_ASPECT * v[3] && v[3] <= PG_MAX_ASPECT * v[2] &&
                          fabsf(v[0]) <= 100000.0f && fabsf(v[1]) <= 100000.0f)) {
                        /* a size under 1 would scale the outline past what
                           the rasteriser's floats hold (a NaN there) */
                        return pgFail(pc,
                                      "the viewBox (four numbers, a size from 1 to 1000, "
                                      "an aspect within %g)",
                                      (double)PG_MAX_ASPECT);
                    }
                    pc->vbx = v[0];
                    pc->vby = v[1];
                    pc->vbw = v[2];
                    pc->vbh = v[3];
                    haveViewBox = 1;
                    ok = 1;
                } else {
                    ok = ok || nameIs(an, ann, "version") || nameIs(an, ann, "xmlns") ||
                         nameIs(an, ann, "width") || nameIs(an, ann, "height");
                }
            } else if (el == EL_STYLE) {
                ok = nameIs(an, ann, "type");
            } else if (el == EL_PATH) {
                if (nameIs(an, ann, "d")) {
                    path->d = av;
                    path->dn = avn;
                    ok = 1;
                } else if (nameIs(an, ann, "class")) {
                    const char *cv = av;
                    size_t cvn = avn;
                    trim(&cv, &cvn);
                    for (size_t i = 0; i < cvn; i++) {
                        if (isWs(cv[i])) {
                            return pgFail(pc, "more than one class on the path");
                        }
                    }
                    if (cvn == 0 || cvn >= sizeof(path->cls)) {
                        return pgFail(pc, "the path's class");
                    }
                    memcpy(path->cls, cv, cvn);
                    path->cls[cvn] = '\0';
                    path->hasCls = 1;
                    ok = 1;
                } else if (nameIs(an, ann, "fill-rule")) {
                    if (nameIs(av, avn, "evenodd")) {
                        path->evenodd = 1;
                    } else if (!nameIs(av, avn, "nonzero")) {
                        return pgFail(pc, "the fill rule");
                    }
                    ok = 1;
                }
            } else if (el == EL_RADIAL || el == EL_LINEAR) {
                PgGrad *g = &pc->grad;
                float f = 0.0f;

                /* the geometry's attributes of this kind of gradient */
                static const struct {
                    const char *name;
                    int bit, linear;
                } kGeom[] = {{"cx", PG_GA_CX, 0}, {"cy", PG_GA_CY, 0}, {"r", PG_GA_R, 0},
                             {"x1", PG_GA_X1, 1}, {"y1", PG_GA_Y1, 1}, {"x2", PG_GA_X2, 1},
                             {"y2", PG_GA_Y2, 1}};

                int geom = -1;
                for (int k = 0; k < (int)(sizeof(kGeom) / sizeof(kGeom[0])); k++) {
                    if (kGeom[k].linear == g->linear && nameIs(an, ann, kGeom[k].name)) {
                        geom = k;
                    }
                }
                if (nameIs(an, ann, "id")) {
                    if (avn == 0 || avn >= sizeof(g->id)) {
                        return pgFail(pc, "the gradient's id");
                    }
                    memcpy(g->id, av, avn);
                    g->id[avn] = '\0';
                } else if (geom >= 0) {
                    if (!pgValueNum(av, avn, &f) || !(fabsf(f) <= PG_MAX_COORD)) {
                        return pgFail(pc, "the gradient's %.*s is not a number", (int)ann, an);
                    }
                    float *const dst[] = {&g->cx, &g->cy, &g->r, &g->x1, &g->y1, &g->x2, &g->y2};
                    *dst[geom] = f;
                    gradC |= kGeom[geom].bit;
                    ok = 1;
                } else if (nameIs(an, ann, "gradientUnits")) {
                    if (nameIs(av, avn, "userSpaceOnUse")) {
                        gradUnits = 1;
                    } else if (nameIs(av, avn, "objectBoundingBox")) {
                        return pgFail(pc, "the gradient's units objectBoundingBox (userSpaceOnUse "
                                          "only)");
                    } else {
                        return pgFail(pc, "the gradient's units");
                    }
                    ok = 1;
                } else if (nameIs(an, ann, "gradientTransform")) {
                    if (!pgMatrix(av, avn, g->m)) {
                        return pgFail(pc,
                                      "the gradient's transform is not one matrix(a,b,c,d,e,f)");
                    }
                    ok = 1;
                }
            } else if (el == EL_STOP) {
                PgGrad *g = &pc->grad;
                const int k = g->nstops;
                if (nameIs(an, ann, "offset")) {
                    float f = 0.0f;
                    if (!pgValueNum(av, avn, &f) || f < 0.0f || f > 1.0f) {
                        return pgFail(pc, "a stop's offset (a number from 0 to 1)");
                    }
                    if (k > 0 && f < g->off[k - 1]) {
                        return pgFail(pc, "the gradient's stops descend");
                    }
                    g->off[k] = f;
                    stopOff = 1;
                    ok = 1;
                } else if (nameIs(an, ann, "stop-color")) {
                    int on = 0;
                    if (!pgColour(av, avn, &on, g->rgb[k]) || !on) {
                        return pgFail(pc, "a stop's colour is not #rgb or #rrggbb");
                    }
                    stopCol = 1;
                    ok = 1;
                }
            }
            if (!ok) {
                return pgFail(pc, "the attribute %.*s on <%.*s>", (int)(ann > 32 ? 32 : ann), an,
                              (int)nn, n0);
            }
        }
        if (el == EL_STOP) {
            if (!stopOff || !stopCol) {
                return pgFail(pc, "a stop without its offset and stop-color");
            }
            pc->grad.nstops++;
        }
        if (p >= e) {
            return pgFail(pc, "an unclosed tag");
        }
        if (*p == '/') {
            if (p + 1 >= e || p[1] != '>') {
                return pgFail(pc, "an unclosed tag");
            }
            p += 2;
            if (el == EL_SVG) {
                rootClosed = 1;
            }
            if ((el == EL_RADIAL || el == EL_LINEAR) && !pgGradDone(pc, gradC, gradUnits)) {
                return 0;
            }
            continue;
        }
        p++; /* '>' */
        if (depth >= PG_MAX_DEPTH) {
            return pgFail(pc, "nested deeper than %d", PG_MAX_DEPTH);
        }
        stack[depth++] = el;
    }
    if (!sawSvg || !rootClosed || depth != 0) {
        return pgFail(pc, "no closed <svg>");
    }
    if (!haveViewBox) {
        return pgFail(pc, "no viewBox");
    }
    if (paths < 1) {
        return pgFail(pc, "no <path> with data");
    }
    /* each path names its own rule (none when the file has no style); each
       rule is named by a path */
    int ruleOf[PG_MAX_LAYERS], named[PG_MAX_RULES] = {0};
    for (int i = 0; i < paths; i++) {
        if (!ps[i].d) {
            return pgFail(pc, "no <path> with data");
        }
        ruleOf[i] = -1;
        for (int k = 0; k < nrules && ps[i].hasCls; k++) {
            if (strcmp(rules[k].cls, ps[i].cls) == 0) {
                ruleOf[i] = k;
            }
        }
        if (ps[i].hasCls != (nrules > 0) || (ps[i].hasCls && ruleOf[i] < 0)) {
            return pgFail(pc, "the path's class is not the style's rule");
        }
        if (paths > 1 && ruleOf[i] < 0) {
            return pgFail(pc, "a path of several without a style rule");
        }
        if (ruleOf[i] >= 0) {
            named[ruleOf[i]] = 1;
        }
    }
    int urls = 0;
    for (int k = 0; k < nrules; k++) {
        if (!named[k]) {
            return pgFail(pc, "the style rule .%s that no path names", rules[k].cls);
        }
        if (rules[k].url[0]) {
            if (!pc->grad.on || strcmp(rules[k].url, pc->grad.id) != 0) {
                return pgFail(pc, "the fill url(#%s) names no gradient of the file", rules[k].url);
            }
            urls++;
        }
    }
    if (pc->grad.on && !urls) {
        return pgFail(pc, "a gradient that no style rule names");
    }
    PgOp *ops = malloc(sizeof(PgOp) * PG_MAX_OPS);
    if (!ops) {
        return pgFail(pc, "no memory");
    }
    for (int i = 0; i < paths; i++) {
        PgLayer *ly = &pc->layer[i];
        if (ruleOf[i] >= 0) {
            *ly = rules[ruleOf[i]].paint;
        } else {
            pgPaintDefaults(ly);
        }
        ly->evenodd = ps[i].evenodd;
        ly->ops = NULL;
        ly->nops = 0;
        int nops = 0;
        if (!pgPath(pc, ps[i].d, ps[i].dn, ops, &nops)) {
            free(ops);
            pgFreeOps(pc);
            return 0;
        }
        ly->ops = malloc(sizeof(PgOp) * (size_t)nops);
        if (!ly->ops) {
            free(ops);
            pgFreeOps(pc);
            return pgFail(pc, "no memory");
        }
        memcpy(ly->ops, ops, sizeof(PgOp) * (size_t)nops);
        ly->nops = nops;
    }
    free(ops);
    pc->nlayers = paths;
    pc->valid = 1;
    pc->why[0] = '\0';
    return 1;
}

/* ============================================================ geometry */

typedef struct PgPolys {
    float *xy; /* points, pairs */
    int *cnt;  /* each polygon's point count */
    int n, npts, capPts, capN;
} PgPolys;

/* A polygon edge whose ends lie less than this apart in x (or in y,
   pixels) is made exactly vertical (or horizontal) before the raster.
   stb_truetype's scanline rasteriser works an edge out from its slope: an
   edge a float's rounding off vertical or horizontal (a stroke band's
   sides clipped at the ink box, 2e-6 and 2e-7 pixel off: the RS's leg,
   xbox/r3.svg, at lettering heights 36, 72, 108, 144 and 156 .. 192, the
   atlas's 192 among them) gives a slope so steep or so flat that its
   branch for an edge crossing several pixels in one scanline fails its own
   check (stb_truetype.h `sy1 > y_final-0.01f`, an abort where asserts are
   on); an exactly vertical edge takes its own branch and an exactly
   horizontal one is skipped.  A point moves by less than this, so nothing
   visible changes: over the 24 pictures before the stick presses at every
   height from 1 to 400 rows, 10 texel bytes of 8 rasters moved by one step
   (measured before this was added); pad_glyphs_test rasterises every piece
   at every height up to 256 rows. */
#define PG_FLAT_EPS (1.0f / 65536.0f)

/* every edge of ps within PG_FLAT_EPS of vertical or horizontal made so:
   the later point takes the earlier one's x (or y); the closing edge: the
   last point takes the first one's */
static void levelAxis(float *xy, int n, int k)
{
    for (int i = 1; i < n; i++) {
        if (fabsf(xy[2 * i + k] - xy[2 * (i - 1) + k]) < PG_FLAT_EPS) {
            xy[2 * i + k] = xy[2 * (i - 1) + k];
        }
    }
    if (n > 1 && fabsf(xy[2 * (n - 1) + k] - xy[k]) < PG_FLAT_EPS) {
        xy[2 * (n - 1) + k] = xy[k];
    }
}

static void polysLevel(PgPolys *ps)
{
    int at = 0;
    for (int p = 0; p < ps->n; p++) {
        levelAxis(ps->xy + 2 * at, ps->cnt[p], 0);
        levelAxis(ps->xy + 2 * at, ps->cnt[p], 1);
        at += ps->cnt[p];
    }
}

static int polysReserve(PgPolys *ps, int morePts)
{
    if (ps->npts + morePts > PG_MAX_POLY) {
        return 0;
    }
    if (ps->npts + morePts > ps->capPts) {
        int cap = ps->capPts ? ps->capPts : 1024;
        while (cap < ps->npts + morePts) {
            cap *= 2;
        }
        if (cap > PG_MAX_POLY) {
            cap = PG_MAX_POLY;
        }
        float *xy = realloc(ps->xy, sizeof(float) * 2 * (size_t)cap);
        if (!xy) {
            return 0;
        }
        ps->xy = xy;
        ps->capPts = cap;
    }
    if (ps->n + 1 > ps->capN) {
        const int cap = ps->capN ? ps->capN * 2 : 256;
        int *c = realloc(ps->cnt, sizeof(int) * (size_t)cap);
        if (!c) {
            return 0;
        }
        ps->cnt = c;
        ps->capN = cap;
    }
    return 1;
}

static void polysFree(PgPolys *ps)
{
    free(ps->xy);
    free(ps->cnt);
    memset(ps, 0, sizeof(*ps));
}

static double signedArea(const float *xy, int n)
{
    double a = 0.0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        a += (double)xy[2 * j] * xy[2 * i + 1] - (double)xy[2 * i] * xy[2 * j + 1];
    }
    return a * 0.5;
}

static void reversePoly(float *xy, int n)
{
    for (int i = 0, j = n - 1; i < j; i++, j--) {
        const float x = xy[2 * i], y = xy[2 * i + 1];
        xy[2 * i] = xy[2 * j];
        xy[2 * i + 1] = xy[2 * j + 1];
        xy[2 * j] = x;
        xy[2 * j + 1] = y;
    }
}

/* Sutherland-Hodgman against one edge of the box (axis 0: x, 1: y; keep
   the side >= bound when ge, else <= bound); out holds up to 2 n points.
   On a polygon that is not convex the result keeps every winding number
   inside the box (the parts outside become segments along the edge). */
static int clipEdge(const float *in, int n, float *out, int axis, float bound, int ge)
{
    int m = 0;
    for (int i = 0; i < n; i++) {
        const float *c = &in[2 * i], *pv = &in[2 * ((i + n - 1) % n)];
        const int inC = ge ? c[axis] >= bound : c[axis] <= bound;
        const int inP = ge ? pv[axis] >= bound : pv[axis] <= bound;
        if (inC != inP) {
            const float t = (bound - pv[axis]) / (c[axis] - pv[axis]);
            float *o = &out[2 * m++];
            o[0] = pv[0] + (c[0] - pv[0]) * t;
            o[1] = pv[1] + (c[1] - pv[1]) * t;
            o[axis] = bound;
        }
        if (inC) {
            out[2 * m] = c[0];
            out[2 * m + 1] = c[1];
            m++;
        }
    }
    return m;
}

/* adds polygon xy (n points, pixels) to ps clipped to [0, W] x [0, H];
   orient: +1 / -1 forces that sign of area, 0 keeps it.  0 on overflow. */
static int polysAdd(PgPolys *ps, const float *xy, int n, float W, float H, int orient)
{
    if (n < 3) {
        return 1;
    }
    float x0 = xy[0], x1 = xy[0], y0 = xy[1], y1 = xy[1];
    for (int i = 1; i < n; i++) {
        x0 = fminf(x0, xy[2 * i]);
        x1 = fmaxf(x1, xy[2 * i]);
        y0 = fminf(y0, xy[2 * i + 1]);
        y1 = fmaxf(y1, xy[2 * i + 1]);
    }
    if (x1 <= 0.0f || y1 <= 0.0f || x0 >= W || y0 >= H) {
        return 1; /* wholly outside the viewBox: nothing of it shows */
    }
    const float *src = xy;
    int m = n;
    float *a = NULL, *b = NULL;
    if (x0 < 0.0f || y0 < 0.0f || x1 > W || y1 > H) {
        const size_t cap = (size_t)n * 16 + 16;
        a = malloc(sizeof(float) * 2 * cap);
        b = malloc(sizeof(float) * 2 * cap);
        if (!a || !b) {
            free(a);
            free(b);
            return 0;
        }
        m = clipEdge(xy, n, a, 0, 0.0f, 1);
        m = clipEdge(a, m, b, 0, W, 0);
        m = clipEdge(b, m, a, 1, 0.0f, 1);
        m = clipEdge(a, m, b, 1, H, 0);
        src = b;
    }
    int ok = 1;
    if (m >= 3) {
        if (!polysReserve(ps, m)) {
            ok = 0;
        } else {
            float *dst = &ps->xy[2 * ps->npts];
            memcpy(dst, src, sizeof(float) * 2 * (size_t)m);
            const double ar = signedArea(dst, m);
            if (orient && ar * orient < 0.0) {
                reversePoly(dst, m);
            }
            ps->cnt[ps->n++] = m;
            ps->npts += m;
        }
    }
    free(a);
    free(b);
    return ok;
}

typedef struct PgFlat {
    float *xy; /* user units, viewBox-relative */
    int *start, *len;
    unsigned char *closed; /* each contour: 1 when its subpath was closed (Z) */
    int ncont, npts;
} PgFlat;

static void flatFree(PgFlat *f)
{
    free(f->xy);
    free(f->start);
    free(f->len);
    free(f->closed);
    memset(f, 0, sizeof(*f));
}

static int flatPoint(PgFlat *f, float x, float y)
{
    const int c = f->ncont - 1;
    if (c < 0) {
        return 0;
    }
    if (f->len[c] > 0) {
        const float *l = &f->xy[2 * (f->npts - 1)];
        if (fabsf(l[0] - x) < 1e-6f && fabsf(l[1] - y) < 1e-6f) {
            return 1;
        }
    }
    if (f->npts >= PG_MAX_FLAT) {
        return 0;
    }
    f->xy[2 * f->npts] = x;
    f->xy[2 * f->npts + 1] = y;
    f->npts++;
    f->len[c]++;
    return 1;
}

/* the last contour's closing point dropped when it repeats the first (a
   closed contour's: an open one keeps its last point, its last segment
   reaches it) */
static void flatEnd(PgFlat *f)
{
    const int c = f->ncont - 1;
    if (c >= 0 && f->closed[c] && f->len[c] > 1) {
        const float *a = &f->xy[2 * f->start[c]], *l = &f->xy[2 * (f->npts - 1)];
        if (fabsf(l[0] - a[0]) < 1e-6f && fabsf(l[1] - a[1]) < 1e-6f) {
            f->npts--;
            f->len[c]--;
        }
    }
}

/* segments for a curve whose control polygon is L pixels long */
static int curveSegs(float L)
{
    if (!(L < 128.0f)) {
        return 64; /* long, or not a number: never cast */
    }
    int n = (int)ceilf(L / 2.0f);
    return n < 2 ? 2 : n;
}

/* layer ly's ops as closed contours of points (user units less the
   viewBox's origin); sx, sy: pixels per unit (the curves' segment counts) */
static int flatten(const PgPiece *pc, const PgLayer *ly, float sx, float sy, PgFlat *f)
{
    memset(f, 0, sizeof(*f));
    f->xy = malloc(sizeof(float) * 2 * PG_MAX_FLAT);
    f->start = malloc(sizeof(int) * (size_t)(ly->nops + 1));
    f->len = malloc(sizeof(int) * (size_t)(ly->nops + 1));
    f->closed = calloc((size_t)(ly->nops + 1), 1);
    if (!f->xy || !f->start || !f->len || !f->closed) {
        flatFree(f);
        return 0;
    }
    float cx = 0.0f, cy = 0.0f;
    for (int i = 0; i < ly->nops; i++) {
        const PgOp *o = &ly->ops[i];
        float q[6];
        for (int k = 0; k < 6; k++) {
            q[k] = o->p[k] - (k & 1 ? pc->vby : pc->vbx);
        }
        switch (o->op) {
        case 'M':
            flatEnd(f);
            f->start[f->ncont] = f->npts;
            f->len[f->ncont] = 0;
            f->ncont++;
            if (!flatPoint(f, q[0], q[1])) {
                flatFree(f);
                return 0;
            }
            cx = q[0];
            cy = q[1];
            break;
        case 'L':
            if (!flatPoint(f, q[0], q[1])) {
                flatFree(f);
                return 0;
            }
            cx = q[0];
            cy = q[1];
            break;
        case 'Q':
        case 'C': {
            const int cubic = o->op == 'C';
            const float ex = cubic ? q[4] : q[2], ey = cubic ? q[5] : q[3];
            float L = hypotf((q[0] - cx) * sx, (q[1] - cy) * sy);
            if (cubic) {
                L += hypotf((q[2] - q[0]) * sx, (q[3] - q[1]) * sy) +
                     hypotf((q[4] - q[2]) * sx, (q[5] - q[3]) * sy);
            } else {
                L += hypotf((q[2] - q[0]) * sx, (q[3] - q[1]) * sy);
            }
            const int n = curveSegs(L);
            for (int s = 1; s <= n; s++) {
                const float t = (float)s / (float)n, u = 1.0f - t;
                float x, y;
                if (cubic) {
                    x = u * u * u * cx + 3.0f * u * u * t * q[0] + 3.0f * u * t * t * q[2] +
                        t * t * t * q[4];
                    y = u * u * u * cy + 3.0f * u * u * t * q[1] + 3.0f * u * t * t * q[3] +
                        t * t * t * q[5];
                } else {
                    x = u * u * cx + 2.0f * u * t * q[0] + t * t * q[2];
                    y = u * u * cy + 2.0f * u * t * q[1] + t * t * q[3];
                }
                if (s == n) {
                    x = ex;
                    y = ey;
                }
                if (!flatPoint(f, x, y)) {
                    flatFree(f);
                    return 0;
                }
            }
            cx = ex;
            cy = ey;
            break;
        }
        default: /* 'Z' */
            if (f->ncont > 0) {
                f->closed[f->ncont - 1] = 1;
            }
            flatEnd(f);
            break;
        }
    }
    flatEnd(f);
    return 1;
}

/* crossing-number test of (x, y) against contour c */
static int insideContour(const PgFlat *f, int c, float x, float y)
{
    const float *p = &f->xy[2 * f->start[c]];
    const int n = f->len[c];
    int in = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        const float yi = p[2 * i + 1], yj = p[2 * j + 1];
        if ((yi > y) != (yj > y)) {
            const float xc = p[2 * j] + (y - yj) * (p[2 * i] - p[2 * j]) / (yi - yj);
            if (x < xc) {
                in = !in;
            }
        }
    }
    return in;
}

/* the fill's polygons in pixels: the file's orientation (non-zero), or for
   evenodd each contour turned by its nesting depth */
static int fillPolys(const PgLayer *ly, const PgFlat *f, float sx, float sy, float W, float H,
                     PgPolys *ps)
{
    float *buf = malloc(sizeof(float) * 2 * (size_t)(f->npts + 1));
    if (!buf) {
        return 0;
    }
    int ok = 1;
    for (int c = 0; c < f->ncont && ok; c++) {
        const int n = f->len[c];
        if (n < 3) {
            continue;
        }
        const float *p = &f->xy[2 * f->start[c]];
        for (int i = 0; i < n; i++) {
            buf[2 * i] = p[2 * i] * sx;
            buf[2 * i + 1] = p[2 * i + 1] * sy;
        }
        int orient = 0;
        if (ly->evenodd) {
            int depth = 0;
            for (int o = 0; o < f->ncont; o++) {
                if (o != c && f->len[o] >= 3 && insideContour(f, o, p[0], p[1])) {
                    depth++;
                }
            }
            orient = depth & 1 ? -1 : 1;
        }
        ok = polysAdd(ps, buf, n, W, H, orient);
    }
    free(buf);
    return ok;
}

/* the cap at an open contour's end point e (user units), u the unit
   direction out of the line there: square, hw past the end across the
   band's width; round, the half disc of radius hw beyond it in
   curveSegs(its arc in pixels at segScale) steps; butt, nothing.  The
   pieces given the stroke's one orientation. */
static int capPoly(const PgLayer *ly, const float e[2], float ux, float uy, float hw, float sx,
                   float sy, float segScale, float W, float H, PgPolys *ps)
{
    const float nx = -uy, ny = ux; /* across the band */
    if (ly->cap == PG_CAP_SQUARE) {
        const float q[8] = {(e[0] + nx * hw) * sx,           (e[1] + ny * hw) * sy,
                            (e[0] + nx * hw + ux * hw) * sx, (e[1] + ny * hw + uy * hw) * sy,
                            (e[0] - nx * hw + ux * hw) * sx, (e[1] - ny * hw + uy * hw) * sy,
                            (e[0] - nx * hw) * sx,           (e[1] - ny * hw) * sy};
        return polysAdd(ps, q, 4, W, H, 1);
    }
    if (ly->cap != PG_CAP_ROUND) {
        return 1;
    }
    const int k = curveSegs(3.14159265f * hw * segScale);
    float q[2 * (64 + 1)];
    for (int i = 0; i <= k; i++) {
        const float t = 3.14159265f * (float)i / (float)k;
        const float cs = cosf(t), sn = sinf(t);
        q[2 * i] = (e[0] + hw * (nx * cs + ux * sn)) * sx;
        q[2 * i + 1] = (e[1] + hw * (ny * cs + uy * sn)) * sy;
    }
    return polysAdd(ps, q, k + 1, W, H, 1);
}

/* the stroke's outline pieces in pixels, all of one orientation: a band of
   half-width hw along each segment, at each vertex the outer side's miter
   (or bevel past the miter limit); an open contour (a subpath without a
   close) has no segment back to its start and no join at its ends, its
   caps instead (capPoly; segScale: the pixels a unit its round caps are
   stepped at).  A contour of one point is not stroked: where SVG draws a
   dot for a zero-length open subpath with round or square caps, this
   draws nothing (no set or full-pull file has one: their ink boxes and
   hashes, pad_glyphs_test) */
static int strokePolys(const PgLayer *ly, const PgFlat *f, float sx, float sy, float segScale,
                       float W, float H, PgPolys *ps)
{
    const float hw = ly->strokeW * 0.5f;
    for (int c = 0; c < f->ncont; c++) {
        const int n = f->len[c];
        const float *p = &f->xy[2 * f->start[c]];
        if (n < 2) {
            continue;
        }
        const int open = !f->closed[c];
        if (open) {
            /* the caps: out of the first segment backwards, out of the last
               forwards (flatPoint keeps no two equal points in a row) */
            const float d0x = p[0] - p[2], d0y = p[1] - p[3], l0 = hypotf(d0x, d0y);
            const float *e1 = &p[2 * (n - 1)], *e0 = &p[2 * (n - 2)];
            const float d1x = e1[0] - e0[0], d1y = e1[1] - e0[1], l1 = hypotf(d1x, d1y);
            if (l0 > 1e-6f && !capPoly(ly, p, d0x / l0, d0y / l0, hw, sx, sy, segScale, W, H, ps)) {
                return 0;
            }
            if (l1 > 1e-6f &&
                !capPoly(ly, e1, d1x / l1, d1y / l1, hw, sx, sy, segScale, W, H, ps)) {
                return 0;
            }
        }
        for (int i = 0; i < n - open; i++) {
            const float *a = &p[2 * i], *b = &p[2 * ((i + 1) % n)];
            const float dx = b[0] - a[0], dy = b[1] - a[1], len = hypotf(dx, dy);
            if (len < 1e-6f) {
                continue;
            }
            const float nx = -dy / len * hw, ny = dx / len * hw;
            const float q[8] = {(a[0] + nx) * sx, (a[1] + ny) * sy, (b[0] + nx) * sx,
                                (b[1] + ny) * sy, (b[0] - nx) * sx, (b[1] - ny) * sy,
                                (a[0] - nx) * sx, (a[1] - ny) * sy};
            if (!polysAdd(ps, q, 4, W, H, 1)) {
                return 0;
            }
        }
        for (int i = open; i < n - open; i++) {
            const float *pv = &p[2 * ((i + n - 1) % n)], *cu = &p[2 * i],
                        *nv = &p[2 * ((i + 1) % n)];
            float d0x = cu[0] - pv[0], d0y = cu[1] - pv[1], d1x = nv[0] - cu[0],
                  d1y = nv[1] - cu[1];
            const float l0 = hypotf(d0x, d0y), l1 = hypotf(d1x, d1y);
            if (l0 < 1e-6f || l1 < 1e-6f) {
                continue;
            }
            d0x /= l0;
            d0y /= l0;
            d1x /= l1;
            d1y /= l1;
            const float cr = d0x * d1y - d0y * d1x, dt = d0x * d1x + d0y * d1y;
            if (fabsf(cr) < 1e-7f && dt > 0.0f) {
                continue; /* straight on: the bands meet */
            }
            /* the outer side: away from the turn (left normal (-dy, dx)) */
            const float sgn = cr > 0.0f ? -1.0f : 1.0f;
            const float o0x = -d0y * sgn, o0y = d0x * sgn, o1x = -d1y * sgn, o1y = d1x * sgn;
            const float ax = cu[0] + o0x * hw, ay = cu[1] + o0y * hw;
            const float bx = cu[0] + o1x * hw, by = cu[1] + o1y * hw;
            /* the miter's length over the stroke width is 1 / sin(theta / 2),
               theta the angle between the segments: 1 / cos(turn / 2) */
            const float half = sqrtf(fmaxf(0.0f, (1.0f + dt) * 0.5f));
            float q[8];
            int m = 0;
            q[m++] = cu[0] * sx;
            q[m++] = cu[1] * sy;
            q[m++] = ax * sx;
            q[m++] = ay * sy;
            if (half > 1e-6f && 1.0f / half <= ly->miter) {
                float mx = o0x + o1x, my = o0y + o1y;
                const float ml = hypotf(mx, my);
                if (ml > 1e-6f) {
                    mx /= ml;
                    my /= ml;
                    q[m++] = (cu[0] + mx * hw / half) * sx;
                    q[m++] = (cu[1] + my * hw / half) * sy;
                }
            }
            q[m++] = bx * sx;
            q[m++] = by * sy;
            if (!polysAdd(ps, q, m / 2, W, H, 1)) {
                return 0;
            }
        }
    }
    return 1;
}

/* points a user unit the curves are flattened at to measure the ink (a
   letter of 24 units at 384 rows: past every size the atlases are made at) */
#define PG_INK_SCALE 16.0f

/* The piece's ink box: the bounds of every polygon the raster draws (the
   fill, the stroke's bands and joins, all clipped to the viewBox), in user
   units from the viewBox's corner; and its outline's top and height (the
   flattened path itself, no stroke), which say whether it is a short
   letter (pgRefs).  1, or 0 with the refusal in pc->why. */
static int pgInk(PgPiece *pc)
{
    /* every layer's polygons in one list: the ink box is their union */
    float oy0 = PG_MAX_COORD * 4.0f, oy1 = -PG_MAX_COORD * 4.0f;
    PgPolys ps;
    memset(&ps, 0, sizeof(ps));
    int ok = 1;
    for (int l = 0; ok && l < pc->nlayers; l++) {
        const PgLayer *ly = &pc->layer[l];
        PgFlat f;
        if (!flatten(pc, ly, PG_INK_SCALE, PG_INK_SCALE, &f)) {
            polysFree(&ps);
            return pgFail(pc, "the outline is past the reader's bounds");
        }
        for (int i = 0; i < f.npts; i++) {
            oy0 = fminf(oy0, f.xy[2 * i + 1]);
            oy1 = fmaxf(oy1, f.xy[2 * i + 1]);
        }
        ok = !ly->hasFill || fillPolys(ly, &f, 1.0f, 1.0f, pc->vbw, pc->vbh, &ps);
        if (ok && ly->hasStroke && ly->strokeW > 0.0f) {
            ok = strokePolys(ly, &f, 1.0f, 1.0f, PG_INK_SCALE, pc->vbw, pc->vbh, &ps);
        }
        flatFree(&f);
    }
    float x0 = pc->vbw, y0 = pc->vbh, x1 = 0.0f, y1 = 0.0f;
    for (int i = 0; ok && i < ps.npts; i++) {
        x0 = fminf(x0, ps.xy[2 * i]);
        x1 = fmaxf(x1, ps.xy[2 * i]);
        y0 = fminf(y0, ps.xy[2 * i + 1]);
        y1 = fmaxf(y1, ps.xy[2 * i + 1]);
    }
    polysFree(&ps);
    if (!ok) {
        return pgFail(pc, "the outline is past the reader's bounds");
    }
    /* a hundredth of a unit: a sliver no raster size shows */
    if (!(x1 - x0 >= 0.01f && y1 - y0 >= 0.01f)) {
        return pgFail(pc, "nothing drawn inside the viewBox");
    }
    pc->ix0 = x0;
    pc->iy0 = y0;
    pc->ix1 = x1;
    pc->iy1 = y1;
    pc->oy0 = oy0;
    pc->oh = oy1 - oy0;
    return 1;
}

/* the ink's size in texels at a lettering height of pixelH: each side
   rounded up (a capital's height, pixelH exactly, is not rounded past it
   by the float's last bit) */
static int pgSize(const PgPiece *pc, int pixelH, int *w, int *h)
{
    const float s = (float)pixelH / pc->ref;
    const float fw = ceilf((pc->ix1 - pc->ix0) * s - 1e-3f);
    const float fh = ceilf((pc->iy1 - pc->iy0) * s - 1e-3f);
    /* a short letter of a test file may be far taller than its set's
       capitals: the reader's raster bound */
    if (!(fw <= PG_MAX_ASPECT * PG_MAX_PX && fh <= PG_MAX_ASPECT * PG_MAX_PX)) {
        return -1;
    }
    *w = fw < 1.0f ? 1 : (int)fw;
    *h = fh < 1.0f ? 1 : (int)fh;
    return 0;
}

/* layer ly's fill and stroke coverage at s pixels a unit into covF and
   covS (W x H), the ink box's corner at texel (0, 0); 0 past the bounds */
static int layerCover(const PgPiece *pc, const PgLayer *ly, float s, int W, int H, uint8_t *covF,
                      uint8_t *covS)
{
    PgFlat f;
    if (!flatten(pc, ly, s, s, &f)) {
        return 0;
    }
    /* the ink box's corner to the origin: clipping to the ink box is the
       viewBox's clip (the box is the bounds of what lies inside it) */
    for (int i = 0; i < f.npts; i++) {
        f.xy[2 * i] -= pc->ix0;
        f.xy[2 * i + 1] -= pc->iy0;
    }
    /* the ink's extent, within the bitmap (pgSize rounds a side a
       thousandth of a texel past a whole one down) */
    const float cw = fminf((pc->ix1 - pc->ix0) * s, (float)W);
    const float ch = fminf((pc->iy1 - pc->iy0) * s, (float)H);
    PgPolys ps;
    memset(&ps, 0, sizeof(ps));
    int ok = 1;
    if (ly->hasFill) {
        ok = fillPolys(ly, &f, s, s, cw, ch, &ps);
        if (ok) {
            polysLevel(&ps);
            ok = ui__raster_polys(covF, W, H, W, ps.xy, ps.cnt, ps.n) == 0;
        }
    }
    if (ok && ly->hasStroke && ly->strokeW > 0.0f) {
        ps.n = ps.npts = 0;
        ok = strokePolys(ly, &f, s, s, s, cw, ch, &ps);
        if (ok) {
            polysLevel(&ps);
            ok = ui__raster_polys(covS, W, H, W, ps.xy, ps.cnt, ps.n) == 0;
        }
    }
    polysFree(&ps);
    flatFree(&f);
    return ok;
}

/* the gradient's colour at user point (ux, uy): the point taken back
   through the transform, t its distance from the centre over r (radial) or
   its projection on the vector (x1, y1) to (x2, y2) over the vector's
   length (linear), clamped to 0 .. 1 (SVG's pad), the two stops around t
   interpolated in bytes */
static void gradAt(const PgGrad *g, float ux, float uy, uint8_t rgb[3])
{
    const float dx = ux - g->m[4], dy = uy - g->m[5];
    const float gx = g->inv[0] * dx + g->inv[2] * dy, gy = g->inv[1] * dx + g->inv[3] * dy;
    float t;
    if (g->linear) {
        const float vx = g->x2 - g->x1, vy = g->y2 - g->y1;
        t = ((gx - g->x1) * vx + (gy - g->y1) * vy) / (vx * vx + vy * vy);
    } else {
        t = hypotf(gx - g->cx, gy - g->cy) / g->r;
    }
    t = t > 0.0f ? (t < 1.0f ? t : 1.0f) : 0.0f;
    const int n = g->nstops;
    if (t <= g->off[0] || t >= g->off[n - 1]) {
        memcpy(rgb, t <= g->off[0] ? g->rgb[0] : g->rgb[n - 1], 3);
        return;
    }
    int k = 0;
    while (k + 2 < n && t >= g->off[k + 1]) {
        k++;
    }
    const float span = g->off[k + 1] - g->off[k];
    const float u = span > 0.0f ? (t - g->off[k]) / span : 1.0f;
    for (int c = 0; c < 3; c++) {
        const long v =
            lrintf((float)g->rgb[k][c] + ((float)g->rgb[k + 1][c] - (float)g->rgb[k][c]) * u);
        rgb[c] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
}

/* a piece of more than one layer: each transparent texel takes the colour
   of its most opaque neighbour (of eight), so bilinear filtering at an edge
   brings in that edge's colour (a piece of one layer gives its transparent
   texels its stroke's colour, or its fill's without a stroke) */
static void bleedEdges(uint8_t *rgba, int W, int H, int stride)
{
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint8_t *o = rgba + (size_t)y * (size_t)stride + 4 * (size_t)x;
            if (o[3]) {
                continue;
            }
            const uint8_t *best = NULL;
            for (int j = -1; j <= 1; j++) {
                for (int i = -1; i <= 1; i++) {
                    const int nx = x + i, ny = y + j;
                    if (nx < 0 || ny < 0 || nx >= W || ny >= H) {
                        continue;
                    }
                    const uint8_t *q = rgba + (size_t)ny * (size_t)stride + 4 * (size_t)nx;
                    if (q[3] && (!best || q[3] > best[3])) {
                        best = q;
                    }
                }
            }
            if (best) {
                memcpy(o, best, 3);
            }
        }
    }
}

/* the piece at a lettering height of pixelH into rgba (W x H texels of
   pgSize, stride bytes a row), the ink box's corner at texel (0, 0):
   straight colour, the alpha at GS scale.  Each layer's stroke and fill in
   its paint order, then the layers bottom to top (file order), over each
   other in straight colour; a piece of one layer is exactly that layer. */
static int pgRaster(const PgPiece *pc, int pixelH, int W, int H, uint8_t *rgba, int stride)
{
    const float s = (float)pixelH / pc->ref;
    const int nl = pc->nlayers;
    const size_t px = (size_t)W * (size_t)H;
    /* layer l's fill coverage at cov + 2 l px, its stroke's after it */
    uint8_t *cov = nl > 0 ? calloc(px, 2 * (size_t)nl) : NULL;
    int ok = cov != NULL;
    for (int l = 0; ok && l < nl; l++) {
        ok = layerCover(pc, &pc->layer[l], s, W, H, cov + 2 * (size_t)l * px,
                        cov + (2 * (size_t)l + 1) * px);
    }
    if (ok) {
        const PgLayer *l0 = &pc->layer[0];
        const int stroke0 = l0->hasStroke && l0->strokeW > 0.0f;
        const uint8_t *bare = stroke0 ? l0->stroke : l0->fill;
        for (int y = 0; y < H; y++) {
            uint8_t *row = rgba + (size_t)y * (size_t)stride;
            for (int x = 0; x < W; x++) {
                const size_t i = (size_t)y * (size_t)W + (size_t)x;
                float acc[3] = {0.0f, 0.0f, 0.0f}, accA = 0.0f;
                for (int l = 0; l < nl; l++) {
                    const PgLayer *ly = &pc->layer[l];
                    const int stroke = ly->hasStroke && ly->strokeW > 0.0f;
                    const uint8_t *covF = cov + 2 * (size_t)l * px, *covS = covF + px;
                    const float af = ly->hasFill ? (float)covF[i] / 255.0f : 0.0f;
                    const float as = stroke ? (float)covS[i] / 255.0f : 0.0f;
                    const float ab = ly->strokeFirst ? as : af, at = ly->strokeFirst ? af : as;
                    const float a = at + ab * (1.0f - at);
                    if (a <= 0.0f) {
                        continue;
                    }
                    uint8_t gradRgb[3];
                    const uint8_t *fill = ly->fill;
                    if (ly->fillGrad && af > 0.0f) {
                        gradAt(&pc->grad, pc->vbx + pc->ix0 + ((float)x + 0.5f) / s,
                               pc->vby + pc->iy0 + ((float)y + 0.5f) / s, gradRgb);
                        fill = gradRgb;
                    }
                    /* paint order: the bottom, then the top over it */
                    const uint8_t *bot = ly->strokeFirst ? ly->stroke : fill;
                    const uint8_t *top = ly->strokeFirst ? fill : ly->stroke;
                    float c[3];
                    for (int k = 0; k < 3; k++) {
                        c[k] = ((float)top[k] * at + (float)bot[k] * ab * (1.0f - at)) / a;
                    }
                    if (accA <= 0.0f) {
                        memcpy(acc, c, sizeof(acc));
                        accA = a;
                        continue;
                    }
                    /* this layer over the ones below */
                    const float A = a + accA * (1.0f - a);
                    for (int k = 0; k < 3; k++) {
                        acc[k] = (c[k] * a + acc[k] * accA * (1.0f - a)) / A;
                    }
                    accA = A;
                }
                uint8_t *o = row + 4 * x;
                if (accA <= 0.0f) {
                    o[0] = bare[0];
                    o[1] = bare[1];
                    o[2] = bare[2];
                    o[3] = 0;
                    continue;
                }
                for (int k = 0; k < 3; k++) {
                    const long v = lrintf(acc[k]);
                    o[k] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
                }
                const long a255 = lrintf(accA * 255.0f);
                const int ai = a255 < 0 ? 0 : a255 > 255 ? 255 : (int)a255;
                o[3] = (uint8_t)((ai * 128 + 127) / 255); /* GS alpha: 255 -> 0x80 */
            }
        }
        if (nl > 1) {
            bleedEdges(rgba, W, H, stride);
        }
    }
    free(cov);
    return ok ? 0 : -1;
}

/* ============================================================ the sets */

/* Each valid piece's lettering height in user units.  A capital or
   ascender letter (tall: its outline's top within a quarter of its own
   height of its viewBox's top) is its own: its ink fills the lettering
   height, so every capital of the set comes out the same height (the
   files' capitals are 19.10, 19.54 and 20.00 units tall: one scale for the
   set would leave them 4 % apart).  A short letter takes the lettering of
   the set's first tall piece drawn on a viewBox of its size (the Wii
   Classic Controller's a, x and y take its b's: same font, same grid), or
   failing one the tallest capital's, so it keeps its size against them. */
static void pgRefs(int s)
{
    PgPiece *p = s_pg.piece[s];
    float tallest = 0.0f;
    for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
        if (!p[g].valid) {
            continue;
        }
        p[g].tall = !(p[g].oy0 > 0.25f * p[g].oh);
        p[g].ref = p[g].iy1 - p[g].iy0;
        if (p[g].tall && p[g].ref > tallest) {
            tallest = p[g].ref;
        }
    }
    for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
        if (!p[g].valid || p[g].tall) {
            continue;
        }
        float ref = 0.0f;
        for (int t = 0; t < PAD_GLYPHS_PIECES && ref <= 0.0f; t++) {
            if (p[t].valid && p[t].tall && p[t].vbw == p[g].vbw && p[t].vbh == p[g].vbh) {
                ref = p[t].iy1 - p[t].iy0;
            }
        }
        if (ref <= 0.0f) {
            ref = tallest;
        }
        if (ref > 0.0f) {
            p[g].ref = ref;
        }
    }
}

/* the set has no file for the piece (the Wii Classic Controller's stick
   presses, the PSP/Vita set's faces): missing, which is not a refusal */
static int pgMissing(int s, int g)
{
    return !pgPresent(s, g);
}

/* complete: every piece of the eight (0 .. 7) the set has a file for read,
   and at least one piece; the stick presses and Select are optional */
static void pgCheckSet(int s)
{
    int bad = 0, any = 0;
    for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
        if (pgMissing(s, g)) {
            continue;
        }
        any++;
        bad += g < PAD_GLYPHS_REQUIRED && !s_pg.piece[s][g].valid;
    }
    s_pg.complete[s] = any > 0 && bad == 0;
    pgRefs(s);
}

static void pgLoad(int s, int g, const char *src, size_t n)
{
    PgPiece *pc = &s_pg.piece[s][g];
    pgFreeOps(pc);
    pgSetPresent(s, g, src != NULL);
    if (src == NULL) {
        memset(pc, 0, sizeof(*pc));
        snprintf(pc->why, sizeof(pc->why), "this set has no %s picture", kPieceName[g]);
        return;
    }
    if (pgParse(pc, src, n)) {
        pgInk(pc);
    }
}

void pad_glyphs_init(void)
{
    if (s_pg.inited) {
        return;
    }
    s_pg.inited = 1;
    char line[PG_LOG_LINE] = "";
    size_t at = 0;
    for (int s = 0; s < PG_SETS; s++) {
        for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
            const PgSource *e = &s_embedded[s][g];
            pgLoad(s, g, (const char *)e->data, e->data ? *e->size : 0u);
            const PgPiece *pc = &s_pg.piece[s][g];
            if (!pc->valid && !pgMissing(s, g)) {
                fprintf(stderr, "ui: button pictures: %s/%s.svg refused: %s\n", kSetDir[s],
                        kPieceName[g], pc->why);
            }
        }
        pgCheckSet(s);
        /* "GameCube complete without l1 l3 r3": the buttons the set has no
           file for; an incomplete set: its read pieces of the eight it has */
        int valid = 0, shipped = 0;
        for (int g = 0; g < PAD_GLYPHS_REQUIRED; g++) {
            valid += s_pg.piece[s][g].valid;
            shipped += !pgMissing(s, g);
        }
        pgAppend(line, sizeof(line), &at, "%s%s %s", s ? ", " : "", kStyleName[s + 1],
                 s_pg.complete[s] ? "complete" : "incomplete, cannot be chosen");
        for (int g = 0, first = 1; g < PAD_GLYPHS_PIECES; g++) {
            if (pgMissing(s, g)) {
                pgAppend(line, sizeof(line), &at, "%s%s", first ? " without " : " ", kPieceName[g]);
                first = 0;
            } else if (g >= PAD_GLYPHS_REQUIRED && !s_pg.piece[s][g].valid) {
                pgAppend(line, sizeof(line), &at, " (%s refused)", kPieceName[g]);
            }
        }
        if (!s_pg.complete[s]) {
            pgAppend(line, sizeof(line), &at, " (%d of %d)", valid, shipped);
        }
    }
    fprintf(stderr, "ui: button pictures: %s; PlayStation: the disc's own\n", line);
    srcInit();
}

int pad_glyphs_set_complete(int style)
{
    pad_glyphs_init();
    if (style == ICO_PAD_GLYPHS_PLAYSTATION) {
        return 1;
    }
    if (style <= 0 || style >= ICO_PAD_GLYPHS_COUNT) {
        return 0;
    }
    return s_pg.complete[style - 1];
}

void pad_glyphs_set_style(int style)
{
    pad_glyphs_init();
    if (style < 0 || style >= ICO_PAD_GLYPHS_COUNT || !pad_glyphs_set_complete(style)) {
        const int k = style >= 0 && style < ICO_PAD_GLYPHS_COUNT ? style : 0;
        if (!s_pg.refusedLogged[k]) {
            s_pg.refusedLogged[k] = 1;
            fprintf(stderr,
                    "ui: button pictures: %s (%d) asked for, not a complete set: PlayStation's "
                    "drawn\n",
                    pad_glyphs_style_name(style), style);
        }
        style = ICO_PAD_GLYPHS_PLAYSTATION;
    }
    s_pg.style = style;
#ifdef ICO_RD
    atlasSweep();
#endif
}

int pad_glyphs_style(void)
{
    pad_glyphs_init();
    return s_pg.style;
}

int pad_glyphs_active(void)
{
    pad_glyphs_init();
    return s_pg.style != ICO_PAD_GLYPHS_PLAYSTATION && pad_glyphs_set_complete(s_pg.style);
}

int pad_glyphs_has(int glyph)
{
    return glyph >= 0 && glyph < PAD_GLYPHS_PIECES && pad_glyphs_active() &&
           s_pg.piece[s_pg.style - 1][glyph].valid && !pgAbsent(glyph);
}

const char *pad_glyphs_style_name(int style)
{
    return style >= 0 && style < ICO_PAD_GLYPHS_COUNT ? kStyleName[style] : "?";
}

/* the piece of a style with files, or NULL */
static const PgPiece *pieceOf(int style, int glyph)
{
    pad_glyphs_init();
    if (style <= 0 || style >= ICO_PAD_GLYPHS_COUNT || glyph < 0 || glyph >= PAD_GLYPHS_PIECES) {
        return NULL;
    }
    return &s_pg.piece[style - 1][glyph];
}

static float pieceAspect(const PgPiece *pc)
{
    return pc && pc->valid ? (pc->ix1 - pc->ix0) / (pc->iy1 - pc->iy0) : 0.0f;
}

static float pieceHeight(const PgPiece *pc)
{
    return pc && pc->valid && pc->ref > 0.0f ? (pc->iy1 - pc->iy0) / pc->ref : 0.0f;
}

/* the piece glyph is drawn with: its override's source picture, else the
   style's piece (NULL for PlayStation or out of range) */
static const PgPiece *drawnPiece(int style, int glyph)
{
    const PgPiece *o = overrideOf(glyph);
    return o ? o : pieceOf(style, glyph);
}

float pad_glyphs_aspect(int style, int glyph)
{
    return pieceAspect(drawnPiece(style, glyph));
}

float pad_glyphs_height(int style, int glyph)
{
    return pieceHeight(drawnPiece(style, glyph));
}

/* the group's fit: for each piece the lettering height it may have (the
   box's or circle's limit over its ink at a lettering of 1), the least;
   a piece drawn as a source picture: that picture's alone */
static float groupFit(int style, int glyph, float w, float h, float d)
{
    const PgPiece *over = overrideOf(glyph);
    if (!over && !pieceOf(style, glyph)) {
        return 0.0f;
    }
    if (!over && pgMissing(style - 1, glyph)) {
        return 0.0f; /* a button the set has no file for */
    }
    /* the faces, the shoulders, the stick presses, Select alone (pad_glyphs.h) */
    const int first = over                        ? glyph
                      : glyph < 4                 ? 0
                      : glyph < 8                 ? 4
                      : glyph < PAD_GLYPHS_SELECT ? 8
                                                  : PAD_GLYPHS_SELECT;
    const int count = over || first == PAD_GLYPHS_SELECT ? 1 : first < 8 ? 4 : 2;
    float L = -1.0f;
    for (int g = first; g < first + count; g++) {
        if (!over && pgMissing(style - 1, g)) {
            continue; /* not in the set: not in its group */
        }
        const PgPiece *pc = over ? over : pieceOf(style, g);
        const float hk = pieceHeight(pc), a = pieceAspect(pc);
        if (!(hk > 0.0f) || !(a > 0.0f)) {
            return 0.0f;
        }
        /* the ink at lettering 1: hk tall, hk a wide */
        const float lim = d > 0.0f ? d / (hk * sqrtf(1.0f + a * a)) : fminf(h / hk, w / (hk * a));
        L = L < 0.0f || lim < L ? lim : L;
    }
    return L > 0.0f ? L : 0.0f;
}

float pad_glyphs_fit_box(int style, int glyph, float w, float h)
{
    return w > 0.0f && h > 0.0f ? groupFit(style, glyph, w, h, 0.0f) : 0.0f;
}

float pad_glyphs_fit_circle(int style, int glyph, float d)
{
    return d > 0.0f ? groupFit(style, glyph, 0.0f, 0.0f, d) : 0.0f;
}

int pad_glyphs_ink_box(int style, int glyph, float box[4])
{
    const PgPiece *pc = pieceOf(style, glyph);
    if (!pc || !pc->valid || !box) {
        return 0;
    }
    box[0] = pc->ix0;
    box[1] = pc->iy0;
    box[2] = pc->ix1;
    box[3] = pc->iy1;
    return 1;
}

int pad_glyphs_bucket(int pixelH)
{
    static const int kSteps[] = {16, 24, 32, 48, 64, 96, 128, 192, 256};
    for (size_t i = 0; i < sizeof(kSteps) / sizeof(kSteps[0]); i++) {
        if (pixelH <= kSteps[i]) {
            return kSteps[i];
        }
    }
    return 256;
}

int pad_glyphs_raster_size(int style, int glyph, int pixelH, int *w, int *h)
{
    const PgPiece *pc = pieceOf(style, glyph);
    if (!pc || !pc->valid || pixelH < 1 || pixelH > PG_MAX_PX || !w || !h) {
        return -1;
    }
    return pgSize(pc, pixelH, w, h);
}

int pad_glyphs_raster(int style, int glyph, int pixelH, uint8_t *rgba, int stride)
{
    int w = 0, h = 0;
    if (pad_glyphs_raster_size(style, glyph, pixelH, &w, &h) != 0 || !rgba || stride < 4 * w) {
        return -1;
    }
    return pgRaster(pieceOf(style, glyph), pixelH, w, h, rgba, stride);
}

int pad_glyphs_piece_valid(int style, int glyph)
{
    const PgPiece *pc = pieceOf(style, glyph);
    return pc && pc->valid;
}

const char *pad_glyphs_piece_error(int style, int glyph)
{
    const PgPiece *pc = pieceOf(style, glyph);
    if (!pc) {
        return "no such piece";
    }
    return pc->valid ? NULL : pc->why;
}

int pad_glyphs_test_source(int style, int glyph, const char *svg, size_t len)
{
    if (!pieceOf(style, glyph)) {
        return -1;
    }
    const int s = style - 1;
    if (svg) {
        pgLoad(s, glyph, svg, len);
    } else {
        const PgSource *e = &s_embedded[s][glyph];
        pgLoad(s, glyph, (const char *)e->data, e->data ? *e->size : 0u);
    }
    pgCheckSet(s);
    s_pg.stale[style]++;
    if (s_pg.style == style && !s_pg.complete[s]) {
        s_pg.style = ICO_PAD_GLYPHS_PLAYSTATION;
    }
    return s_pg.piece[s][glyph].valid;
}

/* ============================================================ the atlases */

#define PG_GUTTER 2

static int s_failRaster = -1; /* pad_glyphs__test_fail_raster */

void pad_glyphs__test_fail_raster(int glyph)
{
    s_failRaster = glyph;
}

int pad_glyphs_atlas_cpu(int style, int h, PadGlyphsAtlasCpu *a)
{
    int w[PAD_GLYPHS_PIECES], hh[PAD_GLYPHS_PIECES];
    int rowW[3] = {PG_GUTTER, PG_GUTTER, PG_GUTTER}, rowH[3] = {0, 0, 0};
    int has[PAD_GLYPHS_PIECES];
    memset(a, 0, sizeof(*a));
    if (!pieceOf(style, 0)) {
        return -1; /* PlayStation or out of range: no files */
    }
    for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
        const PgPiece *pc = pieceOf(style, g);
        has[g] = pc && ((g < PAD_GLYPHS_REQUIRED && !pgMissing(style - 1, g)) || pc->valid);
        if (!has[g]) {
            continue; /* a button the set lacks: no cell */
        }
        if (pad_glyphs_raster_size(style, g, h, &w[g], &hh[g]) != 0) {
            if (g >= PAD_GLYPHS_REQUIRED) {
                has[g] = 0; /* an optional piece: its word, the rest of the set kept */
                continue;
            }
            return -1;
        }
        const int r = g / 4 < 2 ? g / 4 : 2;
        const float s = (float)h / pc->ref;
        a->cellX[g] = rowW[r];
        a->inkW[g] = (pc->ix1 - pc->ix0) * s;
        a->inkH[g] = (pc->iy1 - pc->iy0) * s;
        rowW[r] += w[g] + PG_GUTTER;
        rowH[r] = hh[g] > rowH[r] ? hh[g] : rowH[r];
    }
    for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
        if (has[g]) {
            a->cellY[g] = g < 4   ? PG_GUTTER
                          : g < 8 ? 2 * PG_GUTTER + rowH[0]
                                  : 3 * PG_GUTTER + rowH[0] + rowH[1];
        }
    }
    int texW = rowW[0] > rowW[1] ? rowW[0] : rowW[1];
    texW = rowW[2] > texW ? rowW[2] : texW;
    int texH = rowH[0] + rowH[1] + 3 * PG_GUTTER + (rowH[2] > 0 ? rowH[2] + PG_GUTTER : 0);
    if ((texH & (texH - 1)) == 0) {
        texH++;
    }
    uint8_t *rgba = calloc((size_t)texW * (size_t)texH, 4);
    if (!rgba) {
        return -1;
    }
    a->texW = texW;
    a->texH = texH;
    a->rgba = rgba;
    int ok = 1;
    for (int g = 0; g < PAD_GLYPHS_PIECES && ok; g++) {
        if (!has[g]) {
            continue;
        }
        uint8_t *cell = rgba + ((size_t)a->cellY[g] * (size_t)texW + (size_t)a->cellX[g]) * 4;
        if (g != s_failRaster && pad_glyphs_raster(style, g, h, cell, texW * 4) == 0) {
            continue;
        }
        if (g < PAD_GLYPHS_REQUIRED) {
            ok = 0; /* one of the eight: the set's pictures fall back to the disc's */
            continue;
        }
        /* an optional piece (a stick press, Select) that did not rasterise: its
           word (pad_glyphs_texture finds no ink), its cell cleared, the
           eight kept (review L9 of v0.12.0) */
        for (int y = 0; y < hh[g]; y++) {
            memset(cell + (size_t)y * (size_t)texW * 4, 0, (size_t)w[g] * 4);
        }
        has[g] = 0;
        a->inkW[g] = a->inkH[g] = 0.0f;
        a->cellX[g] = a->cellY[g] = 0;
    }
    return ok;
}

#ifdef ICO_RD
/* the atlas cache's key for the source pictures (a set's is its style),
   and for the disc's pictures held by the port (pad_glyphs_disc_store) */
#define PG_SRC_KEY ICO_PAD_GLYPHS_COUNT
#define PG_DISC_KEY (ICO_PAD_GLYPHS_COUNT + 1)

/* the staleness counter of an atlas key */
static unsigned keyStale(int key)
{
    return key == PG_SRC_KEY ? srcStale() : key == PG_DISC_KEY ? discStale() : s_pg.stale[key];
}

/* six for the sets and the source pictures, one more for the disc's copy */
#define PG_ATLASES 7
#define PG_EVICT_FRAMES 4 /* as font.c's: a frame still replayed may name a texture */

typedef struct PgAtlas {
    int style, h;   /* h 0: free */
    unsigned stale; /* s_pg.stale[style] when made */
    int failed;     /* the upload failed: not tried again until forgotten */
    uint32_t tex;
    int cellX[PAD_GLYPHS_PIECES], cellY[PAD_GLYPHS_PIECES];
    float inkW[PAD_GLYPHS_PIECES], inkH[PAD_GLYPHS_PIECES]; /* texels, unrounded */
    uint32_t lastFrame, lastUse;
} PgAtlas;

static PgAtlas s_atlas[PG_ATLASES];
static uint32_t s_useClock;
static int s_hooked, s_uploadLogged;

static void atlasFree(PgAtlas *a, int destroy)
{
    if (destroy && a->tex) {
        rd_destroy_texture((RdTex){a->tex});
    }
    memset(a, 0, sizeof(*a));
}

/* ui_font_shutdown: the textures go */
static void pgShutdown(void)
{
    for (int i = 0; i < PG_ATLASES; i++) {
        atlasFree(&s_atlas[i], 1);
    }
}

/* ui_font_forget_textures: rd started again, the ids are stale; the atlases
   are made again at their next draw */
static void pgForget(void)
{
    for (int i = 0; i < PG_ATLASES; i++) {
        atlasFree(&s_atlas[i], 0);
    }
}

static int evictable(const PgAtlas *a, uint32_t now)
{
    return now - a->lastFrame >= PG_EVICT_FRAMES;
}

/* the pictures of style at lettering height h in one texture: the face
   buttons on the first row, the shoulders on the second, the stick presses
   and Select on a third where the set has them (a set without them: the two rows
   alone, the texture as before they existed), each cell its
   ink rounded up to whole texels, PG_GUTTER transparent texels around each
   (bilinear sampling inside a cell reaches one texel past it); the rows as
   tall as their tallest cell, one more row when the height would be a
   power of two, so no mip chain averages cells together (rd_upload.c
   texLevels) */
static int atlasMake(PgAtlas *a, int style, int h)
{
    PadGlyphsAtlasCpu c;
    const int src = style == PG_SRC_KEY, disc = style == PG_DISC_KEY;
    int texSrc = RD_TEXSRC_RGBA32;
    const int built = disc  ? discAtlasCpu(&c, &texSrc)
                      : src ? pad_glyphs_source_atlas_cpu(h, &c)
                            : pad_glyphs_atlas_cpu(style, h, &c);
    if (built < 0) {
        return 0;
    }
    memcpy(a->cellX, c.cellX, sizeof(a->cellX));
    memcpy(a->cellY, c.cellY, sizeof(a->cellY));
    memcpy(a->inkW, c.inkW, sizeof(a->inkW));
    memcpy(a->inkH, c.inkH, sizeof(a->inkH));
    const int texW = c.texW, texH = c.texH;
    uint8_t *rgba = c.rgba;
    /* the source pictures' atlas: the pictures that rasterised (one that
       did not is drawn as the set's piece: its cell is empty) */
    int ok = src || disc ? built >= 0 : built == 1;
    if (ok) {
        char name[48];
        snprintf(name, sizeof(name), "ui pad glyphs %s %dpx",
                 disc  ? "disc"
                 : src ? "stages"
                       : kSetDir[style - 1],
                 h);
        /* the disc's copy: sampled as the sheet it came from (its alpha's
           source format) */
        a->tex =
            disc ? rd_create_texture_src((uint32_t)texW, (uint32_t)texH, rgba, (RdTexSrc)texSrc,
                                         name)
                       .id
                 : rd_create_texture((uint32_t)texW, (uint32_t)texH, rgba, RD_TEXA_80_80, name).id;
        if (!a->tex) {
            ok = 0;
            if (!s_uploadLogged) {
                s_uploadLogged = 1;
                fprintf(stderr,
                        "ui: button pictures: a texture could not be uploaded (no texture slot or "
                        "memory: \"%s\"); the disc's pictures are drawn instead\n",
                        name);
            }
        }
    }
    free(rgba);
    /* a failed one keeps its slot, so it is not rasterised again at every
       draw (until ui_font_forget_textures or the cache drops it) */
    a->failed = !ok;
    a->style = style;
    a->h = h;
    a->stale = keyStale(style);
    if (!s_hooked) {
        s_hooked = 1;
        ui__set_pad_glyph_hooks(pgShutdown, pgForget);
    }
    return ok;
}

/* the atlases of another style than the one in force, or made before
   their set changed: gone once no frame can name them */
static void atlasSweep(void)
{
    const uint32_t now = rd_frame_number();
    for (int i = 0; i < PG_ATLASES; i++) {
        PgAtlas *a = &s_atlas[i];
        /* the source pictures' atlas: gone once no piece is overridden;
           the disc's copy's once it is dropped */
        const int wanted = a->style == PG_SRC_KEY    ? srcAnyOverride()
                           : a->style == PG_DISC_KEY ? discHeld()
                                                     : a->style == s_pg.style;
        if (a->h && (!wanted || a->stale != keyStale(a->style)) && evictable(a, now)) {
            atlasFree(a, 1);
        }
    }
}

static PgAtlas *atlasFor(int style, int h)
{
    const uint32_t now = rd_frame_number();
    PgAtlas *freeSlot = NULL, *oldest = NULL, *nearest = NULL;
    int bestDist = 1 << 30;
    s_useClock++;
    atlasSweep();
    for (int i = 0; i < PG_ATLASES; i++) {
        PgAtlas *a = &s_atlas[i];
        if (!a->h) {
            if (!freeSlot) {
                freeSlot = a;
            }
            continue;
        }
        const int current = a->style == style && a->stale == keyStale(style);
        if (current && a->h == h) {
            if (a->failed) {
                return NULL;
            }
            a->lastUse = s_useClock;
            a->lastFrame = now;
            return a;
        }
        if (current && !a->failed && abs(a->h - h) < bestDist) {
            bestDist = abs(a->h - h);
            nearest = a;
        }
        if (evictable(a, now) && (!oldest || a->lastUse < oldest->lastUse)) {
            oldest = a;
        }
    }
    if (!freeSlot && oldest) {
        atlasFree(oldest, 1);
        freeSlot = oldest;
    }
    if (!freeSlot) {
        if (nearest) {
            nearest->lastUse = s_useClock;
            nearest->lastFrame = now;
        }
        return nearest;
    }
    if (!atlasMake(freeSlot, style, h)) {
        freeSlot->lastUse = s_useClock;
        freeSlot->lastFrame = now;
        return NULL;
    }
    freeSlot->lastUse = s_useClock;
    freeSlot->lastFrame = now;
    return freeSlot;
}

int pad_glyphs_atlas_count(void)
{
    int n = 0;
    for (int i = 0; i < PG_ATLASES; i++) {
        n += s_atlas[i].h != 0 && s_atlas[i].tex != 0 && s_atlas[i].style != PG_DISC_KEY;
    }
    return n;
}
#else
int pad_glyphs_atlas_count(void)
{
    return 0;
}
#endif

int pad_glyphs_texture(int glyph, int pixelH, unsigned *tex, float uv[4], float *aspect)
{
    if (tex) {
        *tex = 0;
    }
    const int src = overrideOf(glyph) ? pad_glyphs_source_override(glyph) : PAD_GLYPHS_SRC_NONE;
    if (!tex || !uv || (!src && !pad_glyphs_has(glyph))) {
        return 0;
    }
#ifdef ICO_RD
    const int style = s_pg.style;
    /* an override: the source pictures' atlas, its cell src */
    const int cell = src ? src : glyph;
    const PgAtlas *a = atlasFor(src ? PG_SRC_KEY : style, pad_glyphs_bucket(pixelH));
    if (!a || !a->tex) {
        return 0;
    }
    if ((src || glyph >= PAD_GLYPHS_REQUIRED) && !(a->inkW[cell] > 0.0f)) {
        return 0; /* not in this atlas (atlasMake): the word */
    }
    *tex = a->tex;
    uv[0] = (float)a->cellX[cell];
    uv[1] = (float)a->cellY[cell];
    uv[2] = (float)a->cellX[cell] + a->inkW[cell];
    uv[3] = (float)a->cellY[cell] + a->inkH[cell];
    if (aspect) {
        *aspect = pad_glyphs_aspect(style, glyph);
    }
    return 1;
#else
    (void)pixelH;
    (void)aspect;
    return 0;
#endif
}

/* ============================================================ the source pictures */

/* The pictures of a controller source rather than of a set: a trigger
   pulled all the way (its full-pull stage), on any controller
   (pad_glyphs.cmake _ui_pad_glyph_source_pictures, one entry per
   PAD_GLYPHS_SRC_* after NONE).  Each is measured by itself: its ink is one
   lettering height tall. */
PG_SVG(stages, l_full)
PG_SVG(stages, r_full)

#define PG_SRCS (PAD_GLYPHS_SRC_COUNT - 1)

static const PgSource s_srcEmbedded[PG_SRCS] = {PG_REF(stages, l_full), PG_REF(stages, r_full)};
static const char *const kSrcName[PG_SRCS] = {"stages/l_full", "stages/r_full"};

static struct {
    int inited;
    PgPiece piece[PG_SRCS];
    unsigned char override[PAD_GLYPHS_PIECES]; /* PAD_GLYPHS_SRC_* */
    unsigned char refusedLogged[PG_SRCS];
    unsigned stale; /* bumped when a source picture changes (tests) */
} s_src;

static void srcLoad(int i, const char *svg, size_t n)
{
    PgPiece *pc = &s_src.piece[i];
    pgFreeOps(pc);
    if (pgParse(pc, svg, n) && pgInk(pc)) {
        pc->tall = 1;
        pc->ref = pc->iy1 - pc->iy0;
    }
    s_src.stale++;
}

/* pad_glyphs_init's: the two files read, one line saying what came of them */
static void srcInit(void)
{
    if (s_src.inited) {
        return;
    }
    s_src.inited = 1;
    char line[160];
    size_t at = 0;
    for (int i = 0; i < PG_SRCS; i++) {
        srcLoad(i, (const char *)s_srcEmbedded[i].data, *s_srcEmbedded[i].size);
        const PgPiece *pc = &s_src.piece[i];
        if (!pc->valid) {
            fprintf(stderr, "ui: button pictures: %s.svg refused: %s\n", kSrcName[i], pc->why);
        }
        const int k = snprintf(line + at, sizeof(line) - at, "%s%s %s", i ? ", " : "", kSrcName[i],
                               pc->valid ? "read" : "refused");
        if (k > 0 && (size_t)k < sizeof(line) - at) {
            at += (size_t)k;
        }
    }
    fprintf(stderr, "ui: button pictures: the full-pull pictures (any controller): %s\n", line);
}

/* the source picture src (1 .. PG_SRCS) when it parsed, else NULL */
static const PgPiece *srcPiece(int src)
{
    pad_glyphs_init();
    if (src <= PAD_GLYPHS_SRC_NONE || src >= PAD_GLYPHS_SRC_COUNT) {
        return NULL;
    }
    const PgPiece *pc = &s_src.piece[src - 1];
    return pc->valid ? pc : NULL;
}

static const PgPiece *overrideOf(int glyph)
{
    if (glyph < 0 || glyph >= PAD_GLYPHS_PIECES) {
        return NULL;
    }
    pad_glyphs_init();
    const int src = s_src.override[glyph];
    if (src == PAD_GLYPHS_SRC_NONE) {
        return NULL;
    }
    const PgPiece *pc = srcPiece(src);
    if (!pc && !s_src.refusedLogged[src - 1]) {
        s_src.refusedLogged[src - 1] = 1;
        fprintf(stderr,
                "ui: button pictures: %s.svg asked for but refused at start (%s): the button's "
                "own picture stays\n",
                kSrcName[src - 1], s_src.piece[src - 1].why);
    }
    return pc;
}

#ifdef ICO_RD
static unsigned srcStale(void)
{
    return s_src.stale;
}

static int srcAnyOverride(void)
{
    for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
        if (s_src.override[g] != PAD_GLYPHS_SRC_NONE) {
            return 1;
        }
    }
    return 0;
}
#endif

void pad_glyphs_set_source_override(int glyph, int src)
{
    if (glyph < 0 || glyph >= PAD_GLYPHS_PIECES) {
        return;
    }
    pad_glyphs_init();
    s_src.override[glyph] =
        (unsigned char)(src > PAD_GLYPHS_SRC_NONE && src < PAD_GLYPHS_SRC_COUNT ? src : 0);
#ifdef ICO_RD
    atlasSweep();
#endif
}

int pad_glyphs_source_override(int glyph)
{
    if (glyph < 0 || glyph >= PAD_GLYPHS_PIECES) {
        return PAD_GLYPHS_SRC_NONE;
    }
    pad_glyphs_init();
    return s_src.override[glyph];
}

int pad_glyphs_draws(int glyph)
{
    return overrideOf(glyph) != NULL || pad_glyphs_has(glyph);
}

int pad_glyphs_draw_key(int glyph)
{
    if (overrideOf(glyph)) {
        return (ICO_PAD_GLYPHS_COUNT + s_src.override[glyph]) * 16 + glyph;
    }
    return pad_glyphs_style() * 16 + glyph;
}

const char *pad_glyphs_source_name(int src)
{
    return src > PAD_GLYPHS_SRC_NONE && src < PAD_GLYPHS_SRC_COUNT ? kSrcName[src - 1] : "?";
}

int pad_glyphs_source_valid(int src)
{
    return srcPiece(src) != NULL;
}

const char *pad_glyphs_source_error(int src)
{
    pad_glyphs_init();
    if (src <= PAD_GLYPHS_SRC_NONE || src >= PAD_GLYPHS_SRC_COUNT) {
        return "no such source picture";
    }
    const PgPiece *pc = &s_src.piece[src - 1];
    return pc->valid ? NULL : pc->why;
}

int pad_glyphs_source_ink_box(int src, float box[4])
{
    const PgPiece *pc = srcPiece(src);
    if (!pc || !box) {
        return 0;
    }
    box[0] = pc->ix0;
    box[1] = pc->iy0;
    box[2] = pc->ix1;
    box[3] = pc->iy1;
    return 1;
}

int pad_glyphs_source_raster_size(int src, int pixelH, int *w, int *h)
{
    const PgPiece *pc = srcPiece(src);
    if (!pc || pixelH < 1 || pixelH > PG_MAX_PX || !w || !h) {
        return -1;
    }
    return pgSize(pc, pixelH, w, h);
}

int pad_glyphs_source_raster(int src, int pixelH, uint8_t *rgba, int stride)
{
    int w = 0, h = 0;
    if (pad_glyphs_source_raster_size(src, pixelH, &w, &h) != 0 || !rgba || stride < 4 * w) {
        return -1;
    }
    return pgRaster(srcPiece(src), pixelH, w, h, rgba, stride);
}

int pad_glyphs_source_atlas_cpu(int h, PadGlyphsAtlasCpu *a)
{
    int w[PAD_GLYPHS_SRC_COUNT] = {0}, hh[PAD_GLYPHS_SRC_COUNT] = {0};
    int has[PAD_GLYPHS_SRC_COUNT] = {0}, n = 0, texW = PG_GUTTER, rowH = 0;
    memset(a, 0, sizeof(*a));
    for (int src = 1; src < PAD_GLYPHS_SRC_COUNT; src++) {
        if (pad_glyphs_source_raster_size(src, h, &w[src], &hh[src]) != 0) {
            continue;
        }
        const PgPiece *pc = srcPiece(src);
        const float s = (float)h / pc->ref;
        has[src] = 1;
        n++;
        a->cellX[src] = texW;
        a->cellY[src] = PG_GUTTER;
        a->inkW[src] = (pc->ix1 - pc->ix0) * s;
        a->inkH[src] = (pc->iy1 - pc->iy0) * s;
        texW += w[src] + PG_GUTTER;
        rowH = hh[src] > rowH ? hh[src] : rowH;
    }
    if (!n) {
        return -1;
    }
    /* one row, PG_GUTTER around each cell; never a power of two tall (no
       mip chain averages the cells: atlasMake) */
    int texH = rowH + 2 * PG_GUTTER;
    if ((texH & (texH - 1)) == 0) {
        texH++;
    }
    uint8_t *rgba = calloc((size_t)texW * (size_t)texH, 4);
    if (!rgba) {
        memset(a, 0, sizeof(*a));
        return -1;
    }
    a->texW = texW;
    a->texH = texH;
    a->rgba = rgba;
    for (int src = 1; src < PAD_GLYPHS_SRC_COUNT; src++) {
        if (!has[src]) {
            continue;
        }
        uint8_t *cell = rgba + ((size_t)a->cellY[src] * (size_t)texW + (size_t)a->cellX[src]) * 4;
        if (pad_glyphs_source_raster(src, h, cell, texW * 4) == 0) {
            continue;
        }
        /* did not rasterise: left out, its cell cleared */
        for (int y = 0; y < hh[src]; y++) {
            memset(cell + (size_t)y * (size_t)texW * 4, 0, (size_t)w[src] * 4);
        }
        has[src] = 0;
        n--;
        a->inkW[src] = a->inkH[src] = 0.0f;
        a->cellX[src] = a->cellY[src] = 0;
    }
    return n == PG_SRCS ? 1 : 0;
}

int pad_glyphs_test_source_picture(int src, const char *svg, size_t len)
{
    pad_glyphs_init();
    if (src <= PAD_GLYPHS_SRC_NONE || src >= PAD_GLYPHS_SRC_COUNT) {
        return -1;
    }
    const PgSource *e = &s_srcEmbedded[src - 1];
    if (svg) {
        srcLoad(src - 1, svg, len);
    } else {
        srcLoad(src - 1, (const char *)e->data, *e->size);
    }
    s_src.refusedLogged[src - 1] = 0;
    return s_src.piece[src - 1].valid;
}

/* ============================================================ the sets' files */

/* 1 where set s (0 .. PG_SETS - 1) has a file for piece g: its embedded
   file, or the one pad_glyphs_test_source gave; 0 where it has none
   (missing, not refused) */
static unsigned char s_present[PG_SETS][PAD_GLYPHS_PIECES];

static int pgPresent(int s, int g)
{
    return s >= 0 && s < PG_SETS && g >= 0 && g < PAD_GLYPHS_PIECES && s_present[s][g];
}

static void pgSetPresent(int s, int g, int on)
{
    if (s >= 0 && s < PG_SETS && g >= 0 && g < PAD_GLYPHS_PIECES) {
        s_present[s][g] = (unsigned char)(on != 0);
    }
}

/* fmt appended to line at *at, when it fits whole (a line cut short keeps
   what it had) */
static void pgAppend(char *line, size_t size, size_t *at, const char *fmt, ...)
{
    if (*at >= size) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    const int k = vsnprintf(line + *at, size - *at, fmt, ap);
    va_end(ap);
    if (k > 0 && (size_t)k < size - *at) {
        *at += (size_t)k;
    } else {
        line[*at] = '\0';
    }
}

/* the buttons the controller in use lacks (pad_glyphs_set_absent) */
static unsigned s_absent;

void pad_glyphs_set_absent(unsigned mask)
{
    s_absent = mask & ((1u << PAD_GLYPHS_PIECES) - 1u);
}

unsigned pad_glyphs_absent(void)
{
    return s_absent;
}

static int pgAbsent(int g)
{
    return g >= 0 && g < PAD_GLYPHS_PIECES && (s_absent >> g) & 1u;
}

/* ============================================================ the disc's copy */

/* pad_glyphs_disc_store's pictures, packed as the atlas uploads them */
static struct {
    unsigned stale; /* bumped at each store and drop */
    int held;       /* pictures in the copy */
    int src;        /* RdTexSrc of the texels' alpha */
    PadGlyphsAtlasCpu cpu;
} s_disc;

void pad_glyphs_disc_drop(void)
{
    free(s_disc.cpu.rgba);
    memset(&s_disc.cpu, 0, sizeof(s_disc.cpu));
    s_disc.held = 0;
    s_disc.stale++;
}

int pad_glyphs_disc_held(void)
{
    return s_disc.held;
}

int pad_glyphs_disc_store(const uint8_t *const texels[PAD_GLYPHS_DISC],
                          const int w[PAD_GLYPHS_DISC], const int h[PAD_GLYPHS_DISC], int src)
{
    PadGlyphsAtlasCpu c;
    int x = PG_GUTTER, rowH = 0, n = 0;
    memset(&c, 0, sizeof(c));
    for (int g = 0; g < PAD_GLYPHS_DISC; g++) {
        if (!texels || !texels[g] || w[g] <= 0 || h[g] <= 0 || w[g] > 1024 || h[g] > 1024) {
            continue;
        }
        c.cellX[g] = x;
        c.cellY[g] = PG_GUTTER;
        c.inkW[g] = (float)w[g];
        c.inkH[g] = (float)h[g];
        x += w[g] + PG_GUTTER;
        rowH = h[g] > rowH ? h[g] : rowH;
        n++;
    }
    pad_glyphs_disc_drop();
    if (n == 0) {
        return 0;
    }
    c.texW = x;
    c.texH = rowH + 2 * PG_GUTTER;
    if ((c.texH & (c.texH - 1)) == 0) {
        c.texH++; /* no mip chain averages the cells (atlasMake) */
    }
    c.rgba = calloc((size_t)c.texW * (size_t)c.texH, 4);
    if (!c.rgba) {
        return -1;
    }
    for (int g = 0; g < PAD_GLYPHS_DISC; g++) {
        if (!(c.inkW[g] > 0.0f)) {
            continue;
        }
        for (int y = 0; y < h[g]; y++) {
            memcpy(c.rgba + ((size_t)(c.cellY[g] + y) * (size_t)c.texW + (size_t)c.cellX[g]) * 4,
                   texels[g] + (size_t)y * (size_t)w[g] * 4, (size_t)w[g] * 4);
        }
    }
    s_disc.cpu = c;
    s_disc.held = n;
    s_disc.src = src;
    return n;
}

#ifdef ICO_RD
static unsigned discStale(void)
{
    return s_disc.stale;
}

static int discHeld(void)
{
    return s_disc.held > 0;
}

/* the held copy's atlas for atlasMake (a copy of its texels: atlasMake
   frees them), -1 with none held */
static int discAtlasCpu(PadGlyphsAtlasCpu *a, int *src)
{
    memset(a, 0, sizeof(*a));
    if (!s_disc.held || !s_disc.cpu.rgba) {
        return -1;
    }
    const size_t bytes = (size_t)s_disc.cpu.texW * (size_t)s_disc.cpu.texH * 4;
    *a = s_disc.cpu;
    a->rgba = malloc(bytes);
    if (!a->rgba) {
        return -1;
    }
    memcpy(a->rgba, s_disc.cpu.rgba, bytes);
    *src = s_disc.src;
    return 1;
}

int pad_glyphs_disc_texture(int glyph, unsigned *tex, int uvwh[4])
{
    if (!tex || !uvwh || glyph < 0 || glyph >= PAD_GLYPHS_DISC || !s_disc.held ||
        !(s_disc.cpu.inkW[glyph] > 0.0f)) {
        return 0;
    }
    const PgAtlas *a = atlasFor(PG_DISC_KEY, 1);
    if (!a || !a->tex || !(a->inkW[glyph] > 0.0f)) {
        return 0;
    }
    *tex = a->tex;
    uvwh[0] = a->cellX[glyph];
    uvwh[1] = a->cellY[glyph];
    uvwh[2] = (int)a->inkW[glyph];
    uvwh[3] = (int)a->inkH[glyph];
    return 1;
}
#else
int pad_glyphs_disc_texture(int glyph, unsigned *tex, int uvwh[4])
{
    (void)glyph;
    (void)tex;
    (void)uvwh;
    return 0;
}
#endif
