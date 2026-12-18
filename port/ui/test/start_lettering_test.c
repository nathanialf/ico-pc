/*
 * port/ui/test/start_lettering_test.c
 *
 * ctest start_lettering: the start-up screen's lines in the white menu
 * lettering (start_lettering.h, menu_font.h UI_RIM_WHITE), on the CPU:
 *   look     "Choose your ICO disc image" rasterised as the strips are
 *            (ui__menu_text_raster) and made into sheet texels by the
 *            shader's CPU reference (sheet_ref.c) in the white style
 *            (ui_menu_item_ink(UI_INK_LIGHT, UI_RIM_WHITE, lang)): every
 *            texel with any alpha is white (grey >= WHITE_MIN), the alpha
 *            of every texel the faint-rim menu style's (the menus' band
 *            geometry, strength and dither), the lit part wider than the
 *            plain letters' (no band) by at least BAND_MIN_X texels on each
 *            side and taller by BAND_MIN_Y rows; the same style in every
 *            language, levels UI_MENU_WHITE_LEVEL; the light ink's own
 *            style still per language (its rim not white)
 *   fit      every line the first start shows (the picker's two, the copy's
 *            two, the check, the preparation, "Press Back to stop") in every
 *            language table the port ships (the community ones' empty rows
 *            in English, as at run time), at 16:9 (1920 x 1080), 20:9
 *            (2400 x 1080 with a camera-cut inset) and 4:3 (1024 x 768): its
 *            box from the start-up screen's layout (start_screen.h), the
 *            overlay grid's mapping (font.c ui_begin_overlay: a 4:3 width
 *            of 640 x units, 448 y units down the height), the size the
 *            layout gives (its capitals 0.7 of StartLayout.textPx, as
 *            start_screen_draw.c sizes a line) fitted by ui_start_line_size
 *            with the menu text measurer: never below UI_START_MIN_SCALE of
 *            it, its height inside its box
 *   drawer   ui_start_line_draw, called as the screen calls its line
 *            drawer, counts the line
 *
 * No device, no files.  Run time well under a second (the strips rasterised
 * once each, about 80 measurements).
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <assert.h>

#include "menu_font.h"
#include "menu_text.h"
#include "sheet_ref.h"
#include "start_lettering.h"
#include "start_screen.h"
#include "strings.h"
#include "ui_internal.h"

static int failures;
#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("start_lettering: FAIL %s:%d: ", __FILE__, __LINE__);                           \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* a texel with any alpha in the white style is at least this grey */
#define WHITE_MIN 250
/* the band past the plain letters, sheet texels across and rows down (the
   menus' band, shader_consts.h ICO_SHEET_WX / WY: full to 3 across and 1
   down) */
#define BAND_MIN_X 2
#define BAND_MIN_Y 1

/* the game's assert (port/compat/assert.h, stb_truetype's through the game's
   include path); the program has no port/platform library */
void ico_assert(const char *file, int line, const char *failedexpr)
{
    printf("start_lettering: assert %s:%d: %s\n", file, line, failedexpr);
    abort();
}

/* menu_font.c's item lettering asks the menu text tables for another
   disc's row (menu_text.h); the program letters port texts only and has no
   tables: every item the European kind */
int ui_menu_text_spills(const UiMenuTextItem *it)
{
    (void)it;
    return 0;
}

float ui_menu_text_fit_floor(const UiMenuTextItem *it)
{
    (void)it;
    return UI_MENU_FIT_FLOOR;
}

int ui_menu_text_band(const UiMenuTextItem *it, int *top, int *rows)
{
    (void)it;
    (void)top;
    (void)rows;
    return 0;
}

/* the lit texels' box: columns [x0, x1], rows [y0, y1]; 0 when none */
typedef struct Lit {
    int x0, x1, y0, y1;
} Lit;

static int litBox(const uint8_t *cov, int w, int h, const RdSheetStyle *st, Lit *b)
{
    int any = 0;
    for (int y = -ICO_SHEET_RY - 1; y < h + ICO_SHEET_RY + 1; y++) {
        for (int x = -ICO_SHEET_RX - 1; x < w + ICO_SHEET_RX + 1; x++) {
            uint8_t g, a;
            sheetref_texel(cov, (uint32_t)w, (uint32_t)h, x, y, st, &g, &a);
            if (a == 0) {
                continue;
            }
            if (!any) {
                *b = (Lit){x, x, y, y};
                any = 1;
            }
            b->x0 = x < b->x0 ? x : b->x0;
            b->x1 = x > b->x1 ? x : b->x1;
            b->y0 = y < b->y0 ? y : b->y0;
            b->y1 = y > b->y1 ? y : b->y1;
        }
    }
    return any;
}

static RdSheetStyle styleOf(const UiSheetInk *k)
{
    const RdSheetStyle st = {k->rimOn, k->rimLevel, k->fillLevel, k->dither, k->rimWeight, 1};
    return st;
}

static void testLook(void)
{
    uint8_t *cov = NULL;
    int w = 0, h = 0, notWhite = 0, alphaDiff = 0, lit = 0;
    const UiSheetInk *white = ui_menu_item_ink(UI_INK_LIGHT, UI_RIM_WHITE, UI_LANG_EN);
    const UiSheetInk *faint = ui_menu_item_ink(UI_INK_LIGHT, UI_RIM_FAINT, UI_LANG_EN);
    const UiSheetInk *plain = ui_menu_item_ink(UI_INK_LIGHT, UI_RIM_NONE, UI_LANG_EN);
    const RdSheetStyle sw = styleOf(white), sf = styleOf(faint), sp = styleOf(plain);
    Lit bw = {0, 0, 0, 0}, bp = {0, 0, 0, 0};

    CHECK(white->rimOn && white->rimLevel == UI_MENU_WHITE_LEVEL &&
              white->fillLevel == UI_MENU_WHITE_LEVEL && white->rimWeight == UI_MENU_WHITE_WEIGHT &&
              white->dither == faint->dither,
          "the white style %u/%u/%u weight %u dither %u", white->rimOn, white->rimLevel,
          white->fillLevel, white->rimWeight, white->dither);
    for (int l = 0; l < UI_LANG_SHEET_COUNT; l++) {
        const UiSheetInk *k = ui_menu_item_ink(UI_INK_LIGHT, UI_RIM_WHITE, l);
        const UiSheetInk *light = ui_menu_item_ink(UI_INK_LIGHT, UI_RIM_FULL, l);
        CHECK(memcmp(k, white, sizeof(*k)) == 0, "sheet language %d: another white style", l);
        CHECK(light == ui_menu_sheet_ink(l) && light->rimLevel < 128,
              "sheet language %d: the light ink's style changed (rim %u)", l, light->rimLevel);
    }
    CHECK(ui__menu_text_raster("Choose your ICO disc image", UI_MENU_TEXT_SIZE,
                               UI_ALIGN_LEFT | UI_VALIGN_BASELINE, &cov, &w, &h) == 0,
          "no strip");
    if (cov == NULL) {
        return;
    }
    for (int y = -ICO_SHEET_RY - 1; y < h + ICO_SHEET_RY + 1; y++) {
        for (int x = -ICO_SHEET_RX - 1; x < w + ICO_SHEET_RX + 1; x++) {
            uint8_t g, a, gf, af;
            sheetref_texel(cov, (uint32_t)w, (uint32_t)h, x, y, &sw, &g, &a);
            sheetref_texel(cov, (uint32_t)w, (uint32_t)h, x, y, &sf, &gf, &af);
            lit += a != 0;
            notWhite += a != 0 && g < WHITE_MIN;
            alphaDiff += a != af;
        }
    }
    CHECK(litBox(cov, w, h, &sw, &bw) && litBox(cov, w, h, &sp, &bp), "nothing lit");
    printf("start_lettering: look: strip %d x %d, %d texels lit, %d not white, %d alphas off the "
           "faint style's; lit columns %d..%d (plain %d..%d), rows %d..%d (plain %d..%d)\n",
           w, h, lit, notWhite, alphaDiff, bw.x0, bw.x1, bp.x0, bp.x1, bw.y0, bw.y1, bp.y0, bp.y1);
    CHECK(lit > 0 && notWhite == 0, "%d of %d lit texels not white", notWhite, lit);
    CHECK(alphaDiff == 0, "%d texels' alpha off the menus' faint band", alphaDiff);
    CHECK(bw.x0 <= bp.x0 - BAND_MIN_X && bw.x1 >= bp.x1 + BAND_MIN_X,
          "the band across: columns %d..%d, the letters %d..%d", bw.x0, bw.x1, bp.x0, bp.x1);
    CHECK(bw.y0 <= bp.y0 - BAND_MIN_Y && bw.y1 >= bp.y1 + BAND_MIN_Y,
          "the band down: rows %d..%d, the letters %d..%d", bw.y0, bw.y1, bp.y0, bp.y1);
    free(cov);
}

typedef struct Screen {
    const char *name;
    int w, h;
    StartInsets in;
} Screen;

static void testFit(void)
{
    static const Screen kScreens[] = {
        {"16:9", 1920, 1080, {0, 0, 0, 0}},
        {"20:9", 2400, 1080, {110, 0, 0, 0}},
        {"4:3", 1024, 768, {0, 0, 0, 0}},
    };
    static const UiStrId kLines[] = {
        UI_STR_START_PICK,     UI_STR_START_PICK_FILES, UI_STR_ISO_COPYING, UI_STR_ISO_COPYING_LONG,
        UI_STR_START_CHECKING, UI_STR_START_PREPARING,  UI_STR_START_BACK};
    float worst = 2.0f;
    const char *worstText = "", *worstScreen = "";
    int worstLang = -1, n = 0;

    for (size_t s = 0; s < sizeof(kScreens) / sizeof(kScreens[0]); s++) {
        const Screen *sc = &kScreens[s];
        StartLayout L;
        start_screen_layout(sc->w, sc->h, &sc->in, &L);
        /* the overlay's grid on an output box of the whole surface (font.c
           ui_begin_overlay): x units over the box's 4:3 width, y units over
           448 of its height */
        const float sx = fminf((float)sc->w, (float)sc->h * 4.0f / 3.0f) / 640.0f;
        const float sy = (float)sc->h / 448.0f;
        const StartRectI box = start_screen_line_box(&L, 0);
        const float maxW = (float)box.w / sx, boxH = (float)box.h / sy;
        const float capY = 0.7f * (float)L.textPx / sy;
        for (int l = 0; l < UI_LANG_TABLES; l++) {
            for (size_t i = 0; i < sizeof(kLines) / sizeof(kLines[0]); i++) {
                const char *t = ui_str_in((UiLang)l, kLines[i]);
                float k = 0.0f, asc = 0.0f, desc = 0.0f;
                const float size = ui_start_line_size(t, capY, maxW, &k);
                ui_menu_font_metrics(size, &asc, &desc, NULL);
                n++;
                if (k < worst) {
                    worst = k;
                    worstText = t;
                    worstScreen = sc->name;
                    worstLang = l;
                }
                CHECK(t != NULL && t[0] != '\0' && k >= UI_START_MIN_SCALE,
                      "%s, language %d: \"%s\" shrunk to %.2f (box %.0f x units)", sc->name, l,
                      t ? t : "(null)", k, maxW);
                CHECK(asc + desc <= boxH, "%s, language %d: \"%s\" %.1f y units tall in a %.1f box",
                      sc->name, l, t ? t : "(null)", asc + desc, boxH);
            }
        }
        printf("start_lettering: fit at %s (%d x %d): line box %d x %d px = %.0f x %.1f units, "
               "capitals %.1f y units\n",
               sc->name, sc->w, sc->h, box.w, box.h, maxW, boxH, capY);
    }
    printf("start_lettering: fit: %d lines, the tightest at %.2f of its size (%s, language %d: "
           "\"%s\")\n",
           n, worst, worstScreen, worstLang, worstText);
}

static void testDrawer(void)
{
    const int before = ui_start_lines_drawn();
    ui_start_line_draw(ui_str_in(UI_LANG_EN, UI_STR_START_PICK), 320.0f, 300.0f, 16.0f, 640.0f, 0,
                       NULL);
    CHECK(ui_start_lines_drawn() == before + 1, "a line drawn: %d",
          ui_start_lines_drawn() - before);
}

int main(void)
{
    ui_set_language(UI_LANG_EN);
    testLook();
    testFit();
    testDrawer();
    if (failures) {
        printf("start_lettering: %d failures\n", failures);
        return 1;
    }
    printf("start_lettering: ok\n");
    return 0;
}
