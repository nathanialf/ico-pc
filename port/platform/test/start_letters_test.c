/* start_letters_test: the title letters' picture (port/platform/start_letters.h)
 * on inputs the test builds itself: a model file and a placement file
 * parsed (bounds, the strip's triangles, the texture scale, the default
 * colour, the strip order callback, a truncated file refused; a placement
 * composed through its parent), the CPU drawing (the picture's size from the
 * start-up screen's centre box, the letters centred in it, full alpha inside,
 * partial at an edge, clear outside, the additive look as straight alpha, a
 * texture modulated by the vertex colour), and the cache file's rules (the
 * round trip; another disc, version, size rule or size, a damaged header,
 * pixels or length refused; the path).  No disc.
 *
 * With --disc <image> <slug> [--require]: the whole read of that disc (the
 * title's pack from the boot ELF's stage table, the models, places,
 * textures and picture) without the game's strip order (Packet.c is the
 * game's; rd_mesh_test's letters_disc case draws with it): a picture, or a
 * failure that names its step and reason (the start-up screen keeps the
 * word); --require: the picture must be made.  77 without the image.
 * With --title-pack <image> <slug>: prints the title's pack name only. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../core/region.h"
#include "../start_letters.h"
#include "../start_screen.h"
#include "vfs.h"

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)
/* --- a synthetic model file (DisplayP2O.h's layout, as the parser reads it) */
#define M_REC 0x20u
#define M_V (M_REC + 0x180u)
#define M_U (M_V + 4u * 16u)
#define M_C (M_U + 4u * 16u)
#define M_T (M_C + 4u * 4u)
#define M_S (M_T + 0x90u)
#define M_L (M_S + 16u)
#define M_SIZE (M_L + 16u + 4u * 16u + 16u)

static void put32(uint8_t *f, uint32_t at, uint32_t v)
{
    f[at] = (uint8_t)v;
    f[at + 1] = (uint8_t)(v >> 8);
    f[at + 2] = (uint8_t)(v >> 16);
    f[at + 3] = (uint8_t)(v >> 24);
}

static void putf(uint8_t *f, uint32_t at, float v)
{
    uint32_t u;

    memcpy(&u, &v, 4);
    put32(f, at, u);
}

static void put16(uint8_t *f, uint32_t at, int v)
{
    f[at] = (uint8_t)v;
    f[at + 1] = (uint8_t)((unsigned)v >> 8);
}

/* a 10 x 10 square as one strip of four (positions 0..3: (0,0) (10,0) (0,10)
   (10,10)), texture coordinates 0..1 at scale (su, sv), colours col (NULL:
   no colour table), one texture "TEX" */
static uint8_t *square_p2o(float su, float sv, const uint8_t (*col)[3])
{
    uint8_t *f = calloc(1, M_SIZE);
    static const float xy[4][2] = {{0, 0}, {10, 0}, {0, 10}, {10, 10}};
    int i;

    memcpy(f, "PS2O", 4);
    put32(f, 4, 0x10);
    put32(f, 8, 1);
    put32(f, 0x10, M_REC);
    memcpy(f + M_REC + 0x80, "OBJH", 4);
    put32(f, M_REC + 0x90, M_V);
    put32(f, M_REC + 0x94, 4);
    put32(f, M_REC + 0xB0, M_U);
    put32(f, M_REC + 0xC0, col ? M_C : 0u);
    put32(f, M_REC + 0xE0, M_T);
    put32(f, M_REC + 0xE4, 1);
    put32(f, M_REC + 0x100, M_S);
    put32(f, M_REC + 0x104, 1);
    for (i = 0; i < 4; i++) {
        putf(f, M_V + (uint32_t)i * 16u, xy[i][0]);
        putf(f, M_V + (uint32_t)i * 16u + 4u, xy[i][1]);
        putf(f, M_V + (uint32_t)i * 16u + 12u, 1.0f);
        putf(f, M_U + (uint32_t)i * 16u, xy[i][0] / 10.0f);
        putf(f, M_U + (uint32_t)i * 16u + 4u, xy[i][1] / 10.0f);
        if (col) {
            memcpy(f + M_C + (uint32_t)i * 4u, col[i], 3);
        }
    }
    memcpy(f + M_T, "TEX", 3);
    putf(f, M_T + 0x84, su);
    putf(f, M_T + 0x88, sv);
    put32(f, M_S, M_L);
    put16(f, M_L, 4); /* the strip's head: four records */
    for (i = 0; i < 4; i++) {
        const uint32_t r = M_L + 16u + (uint32_t)i * 16u;

        put16(f, r + 2u * 2u, i); /* position */
        put16(f, r + 4u * 2u, i); /* texture coordinate */
        put16(f, r + 5u * 2u, i); /* colour */
        put16(f, r + 7u * 2u, 0); /* texture slot */
    }
    /* the list's end: a head of count 0 (calloc) */
    return f;
}

static int s_orderCalls;

static char s_orderModel[8];

/* the strip read backwards */
static int reverse_order(const char *model, const short *index, int stride, int num, int i)
{
    (void)index;
    (void)stride;
    s_orderCalls++;
    snprintf(s_orderModel, sizeof(s_orderModel), "%s", model);
    return num - 1 - i;
}

static void test_parse(void)
{
    static const uint8_t col[4][3] = {{10, 20, 30}, {40, 50, 60}, {70, 80, 90}, {100, 110, 120}};
    uint8_t *f = square_p2o(2.0f, 0.5f, col);
    LettersMesh m;
    char why[200] = "";

    CHECK(start_letters_parse_p2o(f, M_SIZE, "I", NULL, &m, why, sizeof(why)) == 0,
          "parse: the square (%s)", why);
    CHECK(m.nTris == 2, "parse: %u triangles of a strip of four", (unsigned)m.nTris);
    CHECK(m.nTex == 1 && strcmp(m.texName[0], "TEX") == 0, "parse: the texture name (%d)", m.nTex);
    if (m.nTris == 2) {
        const LettersVert *v = m.verts;

        CHECK(v[0].x == 0 && v[1].x == 10 && v[2].y == 10 && v[5].x == 10 && v[5].y == 10,
              "parse: the strip's triangles (0 1 2) (1 2 3)");
        CHECK(v[1].u == 2.0f && v[2].v == 0.5f, "parse: the texture scale (%g, %g)", (double)v[1].u,
              (double)v[2].v);
        CHECK(v[3].rgb[0] == 40 && v[3].rgb[2] == 60 && v[0].tex == 0,
              "parse: the colour and slot of a vertex");
    }
    start_letters_mesh_free(&m);
    free(f);

    /* no colour table: 128 (Packet.c pac_makeNormalStrip) */
    f = square_p2o(1.0f, 1.0f, NULL);
    CHECK(start_letters_parse_p2o(f, M_SIZE, "I", NULL, &m, why, sizeof(why)) == 0 &&
              m.verts[0].rgb[0] == 128 && m.verts[4].rgb[1] == 128,
          "parse: the default colour");
    start_letters_mesh_free(&m);

    /* the order callback: every vertex, the letter's name */
    s_orderCalls = 0;
    CHECK(start_letters_parse_p2o(f, M_SIZE, "O", reverse_order, &m, why, sizeof(why)) == 0 &&
              s_orderCalls == 4 && strcmp(s_orderModel, "O") == 0 && m.verts[0].x == 10 &&
              m.verts[0].y == 10,
          "parse: the order callback (%d calls)", s_orderCalls);
    start_letters_mesh_free(&m);

    /* refused: a cut file, a wrong tag, a position past the table */
    why[0] = '\0';
    CHECK(start_letters_parse_p2o(f, M_L + 20u, "I", NULL, &m, why, sizeof(why)) != 0 &&
              why[0] != '\0' && m.verts == NULL,
          "parse: a cut file refused (%s)", why);
    f[0] = 'X';
    CHECK(start_letters_parse_p2o(f, M_SIZE, "I", NULL, &m, why, sizeof(why)) != 0,
          "parse: no PS2O tag refused");
    f[0] = 'P';
    put16(f, M_L + 16u + 2u * 2u, 9);
    CHECK(start_letters_parse_p2o(f, M_SIZE, "I", NULL, &m, why, sizeof(why)) != 0 &&
              strstr(why, "position") != NULL,
          "parse: a position past the table refused (%s)", why);
    free(f);
}

/* --- a synthetic placement file (BgAnimation.h's layout) */
static void bga_node(uint8_t *b, uint32_t at, int type, int num, const char *name, uint32_t next,
                     uint32_t key, int keys, int parent)
{
    put16(b, at, type);
    put16(b, at + 2, num);
    memcpy(b + at + 4, name, strlen(name));
    put32(b, at + 0x24, next);
    put32(b, at + 0x34, key);
    put32(b, at + 0x38, (uint32_t)keys);
    put16(b, at + 0x44, parent);
}

static void bga_key(uint8_t *b, uint32_t at, const float pos[3], const float rot[3],
                    const float scale[3])
{
    int i;

    for (i = 0; i < 3; i++) {
        putf(b, at + (uint32_t)i * 4u, pos[i]);
        putf(b, at + 0x0C + (uint32_t)i * 4u, rot[i]);
        putf(b, at + 0x18 + (uint32_t)i * 4u, scale[i]);
    }
}

static void test_bga(void)
{
    uint8_t b[0x200];
    LettersPlace p[START_LETTERS_COUNT];
    static const float zero[3] = {0, 0, 0}, two[3] = {2, 2, 2}, one[3] = {1, 1, 1};
    static const float rootPos[3] = {100, 0, 0}, firstPos[3] = {-50, -50, -50},
                       lastPos[3] = {5, 1, 0}, lastRot[3] = {0, 10, 0};

    memset(b, 0, sizeof(b));
    memset(p, 0, sizeof(p));
    memcpy(b, "BGA", 3);
    put32(b, 0x0C, 0x40);
    bga_node(b, 0x40, 1, 1, "root", 0x88, 0x100, 1, -1);
    bga_node(b, 0x88, 0, 2, "I", 0, 0x140, 2, 1);
    bga_key(b, 0x100, rootPos, zero, two);
    bga_key(b, 0x140, firstPos, zero, one);
    bga_key(b, 0x174, lastPos, lastRot, one);
    CHECK(start_letters_parse_bga(b, sizeof(b), start_letters_names, START_LETTERS_COUNT, p) == 1,
          "placement: one of the three named");
    CHECK(p[0].found && !p[1].found && !p[2].found, "placement: I found, C and O not");
    CHECK(fabsf(p[0].pos[0] - 110.0f) < 1e-4f && fabsf(p[0].pos[1] - 2.0f) < 1e-4f &&
              fabsf(p[0].scale[0] - 2.0f) < 1e-4f && fabsf(p[0].rot[1] - 10.0f) < 1e-4f,
          "placement: the last key through the parent (%g, %g) x %g, turn %g", (double)p[0].pos[0],
          (double)p[0].pos[1], (double)p[0].scale[0], (double)p[0].rot[1]);
    b[0] = 'X';
    CHECK(start_letters_parse_bga(b, sizeof(b), start_letters_names, START_LETTERS_COUNT, p) < 0,
          "placement: no BGA tag refused");
}

/* --- the drawing */
static void test_draw(void)
{
    static const uint8_t orange[4][3] = {
        {255, 128, 0}, {255, 128, 0}, {255, 128, 0}, {255, 128, 0}};
    static const uint8_t dim[4][3] = {{64, 32, 0}, {64, 32, 0}, {64, 32, 0}, {64, 32, 0}};
    uint8_t *f = square_p2o(1.0f, 1.0f, orange);
    LettersMesh m;
    LettersPlace place;
    StartLayout L;
    uint32_t w = 0, h = 0, ew, eh, cov = 0, x, y;
    uint32_t minX = UINT32_MAX, maxX = 0, minY = UINT32_MAX, maxY = 0, partial = 0;
    char why[200] = "";
    uint8_t *pic;

    memset(&place, 0, sizeof(place));
    CHECK(start_letters_parse_p2o(f, M_SIZE, "I", NULL, &m, why, sizeof(why)) == 0, "draw: parse");
    /* untextured: the vertex colour (no image given for its slot) */
    pic = start_letters_draw(&m, &place, NULL, 1, &w, &h, &cov, why, sizeof(why));
    CHECK(pic != NULL, "draw: a picture (%s)", why);
    start_letters_size(10.0, 10.0, &ew, &eh);
    start_screen_layout(START_LETTERS_REF_W, START_LETTERS_REF_H, NULL, &L);
    CHECK(w == ew && h == eh && w <= START_LETTERS_MAX_W && h <= START_LETTERS_MAX_H,
          "draw: %ux%u, the size rule's %ux%u", (unsigned)w, (unsigned)h, (unsigned)ew,
          (unsigned)eh);
    /* a square in a wide box: as high as the box (within the cap) */
    CHECK((int)h ==
                  (L.centre.h < (int)START_LETTERS_MAX_H ? L.centre.h : (int)START_LETTERS_MAX_H) &&
              w == h,
          "draw: the square fills the centre box's height (%u of %d)", (unsigned)h, L.centre.h);
    if (pic != NULL) {
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                const uint8_t a = pic[((size_t)y * w + x) * 4u + 3u];

                if (a != 0) {
                    minX = x < minX ? x : minX;
                    maxX = x > maxX ? x : maxX;
                    minY = y < minY ? y : minY;
                    maxY = y > maxY ? y : maxY;
                }
                if (a != 0 && a != 255) {
                    partial++;
                }
            }
        }
        {
            const uint8_t *c = &pic[((size_t)(h / 2) * w + w / 2) * 4u];

            CHECK(c[0] == 255 && c[1] == 128 && c[2] == 0 && c[3] == 255,
                  "draw: the centre %u %u %u %u", c[0], c[1], c[2], c[3]);
        }
        CHECK(pic[3] == 0 && pic[((size_t)h * w - 1u) * 4u + 3u] == 0, "draw: the corners clear");
        CHECK(minX > 0 && maxX < w - 1 && (int)minX - (int)(w - 1 - maxX) <= 1 &&
                  (int)(w - 1 - maxX) - (int)minX <= 1 && (int)minY - (int)(h - 1 - maxY) <= 1 &&
                  (int)(h - 1 - maxY) - (int)minY <= 1,
              "draw: centred (x %u..%u, y %u..%u of %ux%u)", (unsigned)minX, (unsigned)maxX,
              (unsigned)minY, (unsigned)maxY, (unsigned)w, (unsigned)h);
        CHECK(partial > 0, "draw: antialiased edges (%u partial pixels)", (unsigned)partial);
        CHECK(cov > 0 && cov <= w * h, "draw: %u pixels lit", (unsigned)cov);
    }
    free(pic);
    start_letters_mesh_free(&m);
    free(f);

    /* the additive look: a dim colour becomes the bright one at part alpha */
    f = square_p2o(1.0f, 1.0f, dim);
    CHECK(start_letters_parse_p2o(f, M_SIZE, "I", NULL, &m, why, sizeof(why)) == 0, "draw: parse");
    pic = start_letters_draw(&m, &place, NULL, 1, &w, &h, &cov, why, sizeof(why));
    if (pic != NULL) {
        const uint8_t *c = &pic[((size_t)(h / 2) * w + w / 2) * 4u];

        CHECK(c[0] == 255 && c[1] == 128 && c[2] == 0 && c[3] == 64,
              "draw: additive as straight alpha %u %u %u %u", c[0], c[1], c[2], c[3]);
    }
    free(pic);
    start_letters_mesh_free(&m);
    free(f);

    /* a 2 x 2 texture modulated by the colour 128 (the texel), the front
       view's y up: texture row 0 at the picture's bottom */
    {
        static const uint8_t grey[4][3] = {
            {128, 128, 128}, {128, 128, 128}, {128, 128, 128}, {128, 128, 128}};
        static uint8_t texel[2 * 2 * 4] = {255, 0, 0,   255, 0,   255, 0, 255,
                                           0,   0, 255, 255, 255, 255, 0, 255};
        LettersImage im[1][START_LETTERS_MAX_TEX];

        memset(im, 0, sizeof(im));
        im[0][0].w = 2;
        im[0][0].h = 2;
        im[0][0].rgba = texel;
        f = square_p2o(1.0f, 1.0f, grey);
        CHECK(start_letters_parse_p2o(f, M_SIZE, "I", NULL, &m, why, sizeof(why)) == 0,
              "draw: parse");
        pic = start_letters_draw(&m, &place, (const LettersImage(*)[START_LETTERS_MAX_TEX])im, 1,
                                 &w, &h, &cov, why, sizeof(why));
        CHECK(pic != NULL, "draw: textured (%s)", why);
        if (pic != NULL) {
            /* the square's quarter points (inside the padding): x 1/4 ->
               u 0.25 (texel column 0's centre), y 1/4 from the top -> v 0.75
               (row 1's) */
            uint32_t x0 = w, x1 = 0, y0 = h, y1 = 0, xx, yy;

            for (yy = 0; yy < h; yy++) {
                for (xx = 0; xx < w; xx++) {
                    if (pic[((size_t)yy * w + xx) * 4u + 3u] != 0) {
                        x0 = xx < x0 ? xx : x0;
                        x1 = xx > x1 ? xx : x1;
                        y0 = yy < y0 ? yy : y0;
                        y1 = yy > y1 ? yy : y1;
                    }
                }
            }
            const uint32_t qx = x0 + (x1 + 1u - x0) / 4u, qy = y0 + (y1 + 1u - y0) / 4u;
            const uint32_t rx = x0 + 3u * (x1 + 1u - x0) / 4u, ry = y0 + 3u * (y1 + 1u - y0) / 4u;
            const uint8_t *tl = &pic[((size_t)qy * w + qx) * 4u];
            const uint8_t *br = &pic[((size_t)ry * w + rx) * 4u];

            CHECK(tl[0] < 8 && tl[1] < 8 && tl[2] > 247 && tl[3] > 247,
                  "draw: texel (0, 1) blue at the top left: %u %u %u %u", tl[0], tl[1], tl[2],
                  tl[3]);
            CHECK(br[0] < 8 && br[1] > 247 && br[2] < 8 && br[3] > 247,
                  "draw: texel (1, 0) green at the bottom right: %u %u %u %u", br[0], br[1], br[2],
                  br[3]);
        }
        free(pic);
        start_letters_mesh_free(&m);
        free(f);
    }

    /* nothing to draw: refused with a reason */
    memset(&m, 0, sizeof(m));
    why[0] = '\0';
    CHECK(start_letters_draw(&m, &place, NULL, 1, &w, &h, &cov, why, sizeof(why)) == NULL &&
              why[0] != '\0',
          "draw: an empty mesh refused (%s)", why);
}

/* --- the cache */
static void test_cache(void)
{
    enum { W = 8, H = 4 };

    uint8_t px[W * H * 4];
    const uint8_t *got = NULL;
    uint32_t w = 0, h = 0;
    size_t n = 0;
    char why[160], path[64];
    uint8_t *b;
    int i;

    for (i = 0; i < W * H * 4; i++) {
        px[i] = (uint8_t)(i * 7);
    }
    b = start_letters_cache_encode("SCES-50760", W, H, px, &n);
    CHECK(b != NULL && n == START_LETTERS_CACHE_HEAD + sizeof(px), "cache: encoded (%zu bytes)", n);
    if (b == NULL) {
        return;
    }
    CHECK(start_letters_cache_decode(b, n, "SCES-50760", W, H, &w, &h, &got, why, sizeof(why)) ==
                  0 &&
              w == W && h == H && memcmp(got, px, sizeof(px)) == 0,
          "cache: the round trip");
    CHECK(start_letters_cache_decode(b, n, "SCES-50760", 0, 0, &w, &h, &got, why, sizeof(why)) == 0,
          "cache: any size the rule allows");
    CHECK(start_letters_cache_decode(b, n, "SCUS-97113", W, H, &w, &h, &got, why, sizeof(why)) !=
                  0 &&
              strstr(why, "another disc") != NULL,
          "cache: another disc's refused (%s)", why);
    CHECK(start_letters_cache_decode(b, n, "SCES-50760", W + 1, H, &w, &h, &got, why,
                                     sizeof(why)) != 0 &&
              strstr(why, "another size") != NULL,
          "cache: another size refused (%s)", why);
    b[8] ^= 0x40; /* the version */
    CHECK(start_letters_cache_decode(b, n, "SCES-50760", W, H, &w, &h, &got, why, sizeof(why)) !=
                  0 &&
              strstr(why, "another version") != NULL,
          "cache: another version's refused (%s)", why);
    b[8] ^= 0x40;
    b[12] ^= 1; /* the size rule */
    CHECK(start_letters_cache_decode(b, n, "SCES-50760", W, H, &w, &h, &got, why, sizeof(why)) !=
                  0 &&
              strstr(why, "another size") != NULL,
          "cache: another size rule's refused (%s)", why);
    b[12] ^= 1;
    b[n - 1] ^= 1; /* a pixel */
    CHECK(start_letters_cache_decode(b, n, "SCES-50760", W, H, &w, &h, &got, why, sizeof(why)) !=
                  0 &&
              strstr(why, "damaged") != NULL,
          "cache: damaged pixels refused (%s)", why);
    b[n - 1] ^= 1;
    CHECK(start_letters_cache_decode(b, n - 3, "SCES-50760", W, H, &w, &h, &got, why,
                                     sizeof(why)) != 0 &&
              strstr(why, "damaged") != NULL,
          "cache: a cut file refused (%s)", why);
    b[0] = 'X';
    CHECK(start_letters_cache_decode(b, n, "SCES-50760", W, H, &w, &h, &got, why, sizeof(why)) !=
                  0 &&
              strstr(why, "damaged") != NULL,
          "cache: no header refused (%s)", why);
    free(b);
    CHECK(start_letters_cache_encode("SCES-50760", START_LETTERS_MAX_W + 1u, 1, px, &n) == NULL,
          "cache: a picture past the cap not encoded");
    CHECK(start_letters_cache_path(path, sizeof(path), "u", "SCES-50760") == 0, "cache: the path");
#ifdef _WIN32
    CHECK(strcmp(path, "u\\icon\\letters-SCES-50760.bin") == 0, "cache: the path %s", path);
#else
    CHECK(strcmp(path, "u/icon/letters-SCES-50760.bin") == 0, "cache: the path %s", path);
#endif
    CHECK(start_letters_cache_path(path, 8, "u", "SCES-50760") != 0, "cache: a short buffer");
    CHECK(start_letters_cache_path(path, sizeof(path), "", "SCES-50760") != 0,
          "cache: no user folder");
}

/* --- the disc */
static int region_of(const char *slug)
{
    int r;

    for (r = 0; r < ICO_REGION_COUNT; r++) {
        if (strcmp(ico_region_info[r]->slug, slug) == 0) {
            return r;
        }
    }
    return -1;
}

static int disc_run(const char *image, const char *slug, int packOnly, int require)
{
    const int region = region_of(slug);
    IcoVfs *vfs;
    LettersReport rep;
    char pack[48];
    uint32_t w = 0, h = 0;
    uint8_t *pic;

    if (region < 0) {
        printf("FAIL no disc row '%s'\n", slug);
        return 1;
    }
    vfs = image != NULL && image[0] != '\0' ? ico_vfs_mount(&ico_vfs_iso9660, image) : NULL;
    if (vfs == NULL) {
        printf("start_letters_test: SKIP (no %s disc image)\n", slug);
        return 77;
    }
    memset(&rep, 0, sizeof(rep));
    if (start_letters_title_pack(vfs, region, pack, sizeof(pack), &rep) != 0) {
        if (packOnly) {
            fprintf(stderr, "start_letters_test: step %s: %s\n", rep.step, rep.why);
            ico_vfs_unmount(vfs);
            return 1;
        }
        printf("  %s: the title's pack not named (step %s: %s); the screen keeps the word\n", slug,
               rep.step, rep.why);
        pack[0] = '\0';
    }
    if (packOnly) {
        printf("%s\n", pack);
        ico_vfs_unmount(vfs);
        return 0;
    }
    pic = start_letters_read_disc(vfs, pack[0] ? pack : NULL, NULL, NULL, &w, &h, &rep);
    ico_vfs_unmount(vfs);
    if (pic == NULL) {
        CHECK(rep.step[0] != '\0' && rep.why[0] != '\0', "%s: a failure names its step", slug);
        CHECK(!require, "%s: step %s: %s", slug, rep.step, rep.why);
        printf("  %s: no letters (step %s: %s); the screen keeps the word\n", slug, rep.step,
               rep.why);
    } else {
        printf("  %s: %ux%u, %u pixels lit; models in %s (the %s); %d of 3 placed, settled turn "
               "up to %.1f degrees (without the game's strip order)\n",
               slug, (unsigned)w, (unsigned)h, (unsigned)rep.coverage, rep.pack, rep.where,
               rep.placed, (double)rep.maxRot);
        CHECK(w <= START_LETTERS_MAX_W && h <= START_LETTERS_MAX_H && rep.coverage > 0,
              "%s: within the cap, lit", slug);
        free(pic);
    }
    printf("start_letters_test %s: %s\n", slug, failures ? "FAIL" : "ok");
    return failures ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "--disc") == 0) {
        return disc_run(argv[2], argv[3], 0, argc >= 5 && strcmp(argv[4], "--require") == 0);
    }
    if (argc >= 4 && strcmp(argv[1], "--title-pack") == 0) {
        return disc_run(argv[2], argv[3], 1, 0);
    }
    test_parse();
    test_bga();
    test_draw();
    test_cache();
    if (failures) {
        printf("start_letters_test: %d failures\n", failures);
        return 1;
    }
    printf("start_letters_test: ok (the model and placement parsed, the picture drawn, the "
           "cache's rules)\n");
    return 0;
}
