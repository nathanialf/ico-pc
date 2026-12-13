/*
 * port/ui/test/touch_disc_cache_test.c
 *
 * The touch buttons' kept pictures as a file's bytes (touch_disc_cache.h),
 * on pictures built here (no disc, no device): the round trip (every
 * rectangle, sheet name and texel back, a copy with pictures left out, a
 * copy of none), the file's size for a disc's eight pictures, and every
 * refusal with its reason: another disc's, another version's, the texture
 * pack option's other state, a rectangle the running disc does not give
 * the picture, and damage (a byte of the texels, of a rectangle, of the
 * header's hash; cut short; bytes added; empty; no header).
 */
#include "touch_disc_cache.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        checks++;                                                                                  \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* the European disc's eight (region_pal.c: the faces 32 x 30 on the button
   sheet, the shoulders 40 x 15 on the menu sheet) */
static const int kRows[UI_TOUCH_DISC_PICTURES][4] = {
    {32, 30, 32, 30},   {0, 30, 32, 30},    {32, 0, 32, 30},    {0, 0, 32, 30},
    {420, 240, 40, 15}, {340, 240, 40, 15}, {460, 240, 40, 15}, {380, 240, 40, 15}};

static uint8_t *s_px[UI_TOUCH_DISC_PICTURES];

static void makeCopy(UiTouchDiscCache *c, unsigned leftOut)
{
    memset(c, 0, sizeof(*c));
    c->src = 3;
    for (int g = 0; g < UI_TOUCH_DISC_PICTURES; g++) {
        const size_t n = (size_t)kRows[g][2] * (size_t)kRows[g][3] * 4;
        free(s_px[g]);
        s_px[g] = malloc(n);
        for (size_t i = 0; s_px[g] && i < n; i++) {
            s_px[g][i] = (uint8_t)(i * 31u + (unsigned)g * 17u + (i >> 8));
        }
        if ((leftOut >> g) & 1u) {
            continue;
        }
        memcpy(c->uv[g], kRows[g], sizeof(c->uv[g]));
        snprintf(c->sheet[g], sizeof(c->sheet[g]), "%s", g < 4 ? "buttons" : "menu_PAL_02");
        c->px[g] = s_px[g];
    }
}

static int same(const UiTouchDiscCache *a, const UiTouchDiscCache *b)
{
    if (a->src != b->src || a->pack != b->pack) {
        return 0;
    }
    for (int g = 0; g < UI_TOUCH_DISC_PICTURES; g++) {
        if ((a->px[g] != NULL) != (b->px[g] != NULL) ||
            memcmp(a->uv[g], b->uv[g], sizeof(a->uv[g])) != 0 ||
            strcmp(a->sheet[g], b->sheet[g]) != 0) {
            return 0;
        }
        if (a->px[g] &&
            memcmp(a->px[g], b->px[g], (size_t)a->uv[g][2] * (size_t)a->uv[g][3] * 4) != 0) {
            return 0;
        }
    }
    return 1;
}

/* a refusal whose reason starts with want */
static void refused(const char *what, const uint8_t *buf, size_t n, const char *id, int pack,
                    const int (*rows)[4], const char *want)
{
    UiTouchDiscCache out;
    char why[200] = "";
    int held = -1;
    const int r = ui_touch_disc_cache_decode(buf, n, id, pack, rows, &out, &held, why, sizeof(why));
    CHECK(r == -1 && held == 0 && strncmp(why, want, strlen(want)) == 0,
          "%s: refused as \"%s...\" (%d, %d held, \"%s\")", what, want, r, held, why);
}

int main(void)
{
    UiTouchDiscCache c, out;
    char why[200] = "", path[64];
    size_t n = 0;
    int held = 0;

    /* the round trip */
    makeCopy(&c, 0);
    uint8_t *f = ui_touch_disc_cache_encode(&c, "SCES-50760", &n);
    const size_t want = UI_TOUCH_DISC_CACHE_HEAD + 8 * UI_TOUCH_DISC_CACHE_RECORD +
                        4 * 32 * 30 * 4 + 4 * 40 * 15 * 4;
    CHECK(f != NULL && n == want && n == 25400 && n <= UI_TOUCH_DISC_CACHE_MAX,
          "the European disc's eight in %zu bytes (%zu)", n, want);
    if (!f) {
        return 1;
    }
    CHECK(ui_touch_disc_cache_decode(f, n, "SCES-50760", 0, kRows, &out, &held, why, sizeof(why)) ==
                  0 &&
              held == 8 && same(&c, &out),
          "the round trip: %d held (%s)", held, why);
    CHECK(ui_touch_disc_cache_decode(f, n, "SCES-50760", 0, NULL, &out, &held, NULL, 0) == 0 &&
              held == 8,
          "the round trip with no rows to compare");

    /* stale */
    refused("another disc", f, n, "SLUS-20228", 0, kRows, "another disc's (SCES-50760)");
    refused("no disc", f, n, NULL, 0, kRows, "another disc's");
    refused("the pack option on", f, n, "SCES-50760", 1, kRows,
            "written with the texture pack option off");
    {
        int rows[UI_TOUCH_DISC_PICTURES][4];
        memcpy(rows, kRows, sizeof(rows));
        rows[5][0] += 8;
        refused("another rectangle", f, n, "SCES-50760", 0, (const int (*)[4])rows,
                "another layout's (picture 5");
        memcpy(rows, kRows, sizeof(rows));
        memset(rows[2], 0, sizeof(rows[2])); /* the disc has no such picture */
        refused("a picture the disc has not", f, n, "SCES-50760", 0, (const int (*)[4])rows,
                "another layout's (picture 2");
    }
    {
        uint8_t *v = malloc(n);
        memcpy(v, f, n);
        v[8]++; /* the version */
        refused("another version", v, n, "SCES-50760", 0, kRows, "another version's (2");
        free(v);
    }

    /* damaged */
    {
        static const size_t at[] = {48, 56, 56 + 8, 56 + 16, 56 + 8 * 48, 25399};
        static const char *const what[] = {"the hash",       "a rectangle's u", "a rectangle's w",
                                           "a sheet's name", "the first texel", "the last texel"};
        for (unsigned i = 0; i < sizeof(at) / sizeof(at[0]); i++) {
            uint8_t *v = malloc(n);
            memcpy(v, f, n);
            v[at[i]] ^= 0x40;
            refused(what[i], v, n, "SCES-50760", 0, kRows, "damaged (its");
            free(v);
        }
        refused("cut short", f, n - 1, "SCES-50760", 0, kRows, "damaged");
        refused("cut to the header", f, UI_TOUCH_DISC_CACHE_HEAD, "SCES-50760", 0, kRows,
                "damaged (8 pictures in 56 bytes)");
        refused("cut inside the header", f, 20, "SCES-50760", 0, kRows, "damaged (no header");
        refused("empty", f, 0, "SCES-50760", 0, kRows, "damaged (no header");
        refused("no file", NULL, 0, "SCES-50760", 0, kRows, "damaged (no header");
        uint8_t *v = malloc(n + 4);
        memcpy(v, f, n);
        memset(v + n, 0, 4);
        refused("bytes added", v, n + 4, "SCES-50760", 0, kRows, "damaged");
        v[0] = 'X';
        refused("no header", v, n, "SCES-50760", 0, kRows, "damaged (no header");
        free(v);
    }
    free(f);

    /* a copy with the faces left out (a pack's pictures), the pack option
       on; a copy of none */
    makeCopy(&c, 0x0Fu);
    c.pack = 1;
    f = ui_touch_disc_cache_encode(&c, "SCES-50760", &n);
    CHECK(f && n == UI_TOUCH_DISC_CACHE_HEAD + 8 * UI_TOUCH_DISC_CACHE_RECORD + 4 * 40 * 15 * 4 &&
              ui_touch_disc_cache_decode(f, n, "SCES-50760", 1, kRows, &out, &held, why,
                                         sizeof(why)) == 0 &&
              held == 4 && same(&c, &out) && out.px[0] == NULL && out.px[4] != NULL,
          "the shoulders alone, the pack option on: %d held in %zu bytes (%s)", held, n, why);
    if (f) {
        refused("the pack option off", f, n, "SCES-50760", 0, kRows,
                "written with the texture pack option on");
    }
    free(f);
    makeCopy(&c, 0xFFu);
    f = ui_touch_disc_cache_encode(&c, "SCES-50760", &n);
    held = -1;
    CHECK(f && n == UI_TOUCH_DISC_CACHE_HEAD + 8 * UI_TOUCH_DISC_CACHE_RECORD &&
              ui_touch_disc_cache_decode(f, n, "SCES-50760", 0, kRows, &out, &held, why,
                                         sizeof(why)) == 0 &&
              held == 0,
          "a copy of none: %d held in %zu bytes", held, n);
    free(f);

    /* what is no copy is no file */
    makeCopy(&c, 0);
    c.uv[3][2] = UI_TOUCH_DISC_MAX_SIDE + 1;
    CHECK(ui_touch_disc_cache_encode(&c, "SCES-50760", &n) == NULL, "a picture too large: no file");
    makeCopy(&c, 0);
    c.px[1] = NULL;
    CHECK(ui_touch_disc_cache_encode(&c, "SCES-50760", &n) == NULL, "a picture with no texels");
    makeCopy(&c, 0);
    CHECK(ui_touch_disc_cache_encode(&c, NULL, &n) == NULL &&
              ui_touch_disc_cache_encode(&c, "", &n) == NULL &&
              ui_touch_disc_cache_encode(&c, "a-disc-id-of-twenty-four", &n) == NULL,
          "no disc id, or one too long: no file");

    /* the path */
    CHECK(ui_touch_disc_cache_path(path, sizeof(path), "/u", "SCES-50760") == 0 &&
#ifdef _WIN32
              strcmp(path, "/u\\icon\\touch-SCES-50760.bin") == 0,
#else
              strcmp(path, "/u/icon/touch-SCES-50760.bin") == 0,
#endif
          "the path (%s)", path);
    CHECK(ui_touch_disc_cache_path(path, sizeof(path), "", "SCES-50760") == -1 &&
              ui_touch_disc_cache_path(path, sizeof(path), NULL, "SCES-50760") == -1 &&
              ui_touch_disc_cache_path(path, sizeof(path), "/u", NULL) == -1 &&
              ui_touch_disc_cache_path(path, 12, "/u", "SCES-50760") == -1,
          "no folder, no disc, no room: no path");

    for (int g = 0; g < UI_TOUCH_DISC_PICTURES; g++) {
        free(s_px[g]);
    }
    printf("touch_disc_cache: %s (%d checks)\n", failures ? "failed" : "ok", checks);
    return failures ? 1 : 0;
}
