/* ui_test.c: the port's runtime text.
 *
 * Without a device:
 *   - the embedded font parses; glyph bitmaps land in the atlas with the
 *     typeface's metrics (cap height, advance, kerning through GPOS);
 *   - UTF-8 decoding of the five languages' accented letters, and of
 *     malformed input; every one has a glyph;
 *   - ui_measure_text against the glyph advances and kerning;
 *   - the string tables: every id in every language, valid UTF-8, drawable;
 *   - the layout extension through the real layout_texture.c (with
 *     GifPacket.c, DisplayList.c, DmaPacket.c as the window build has them):
 *     the fall-through lookups, a port layout with two port rows run by
 *     exec_layout_texture, its labels recorded as one sheet strip each
 *     (menu_font.h) in list 11 with the colours the texture path
 *     would have used, no texture lookup for a port row, the glow
 *     (additive) after a cursor move and the sparkle on an unselectable
 *     selected row;
 *   - the popup queue's timing and panel;
 *   - overlay mode (ui_begin_overlay): the grid mapped onto the
 *     4:3 picture of a 1080p and a 4K output (and of a 16:9 box), glyph
 *     quads on whole output pixels at the bitmap's size, rasterised at
 *     round(size * box.h / 448), rects snapped, the scale restored; a
 *     popup drawn on the overlay (its text one magnified strip a line)
 *     records nothing into the open frame's lists (list 12 included), sits
 *     at the 4:3 picture's right, and is the same with the mirror on;
 *   - the size sets: 40 sizes of "IHL" measured (no
 *     set made) and then drawn over five frames: each draw has its own
 *     set, the least recently drawn sets go, "the nearest" is never reused.
 * Then on a Vulkan device (exit 77 without one; lavapipe here): "ICO" and
 * "Éléphant" drawn as sheet strips through rd into SCENE: coverage only
 * inside the bounds the measure gives (with the rim), the acute above the
 * capitals, and the blend of a known colour over a known background (exact
 * at alpha 0x80, the GS formula within one step at 0x40); the menu rows at
 * an Enhanced 4x scene against font_sheet_ps's CPU reference (sheet_ref.c),
 * plain and light ink.
 *
 * Last: a popup on the presentation overlay of a 1920 x 1080
 * Original present: at the 4:3 picture's right, text pixels in the panel,
 * nothing changed outside it (ui_test_popup.png, the panel's crop); and the
 * Frame rate counter's text on a 2560 x 1440 one over light grey, in each
 * form (ui_fps.h): light letters in both, pixels darker than the grey
 * around them with the menu outline and none plain (ui_test_fps_plain.png,
 * ui_test_fps_outline.png).
 *
 * Exit 0, 1 on a mismatch, 77 when there is no device (after the CPU checks).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "vk/rhi_vk.h"
/* the game's side */
#include "typedef.h"
#include "main.h"
#include "layout_texture.h"
#include "layout_action.h"
#include "charFileManager.h"
#include "StageManager.h"
#include "DisplayList.h"
#include "DmaPacket.h"
#include "GifHost.h"
#include "GifPacket.h"
/* port/ui */
#include "font.h"
#include "layout_ext.h"
#include "../../core/region.h"
#include "menu_font.h"
#include "pad_glyphs.h"
#include "sheet_ref.h"
#include "popup.h"
#include "soft_notice.h"
#include "strings.h"
#include "ui_fps.h" /* the frame rate counter's text in its two forms */
#include "ui_internal.h"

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

/* ------------------------------------- what the game files import (stubs) */
int ScreenWidth = 512, ScreenHeight = 512;
float center_X = 2048.0f, center_Y = 2048.0f;
int screenOffsetX, screenOffsetY;
int fbKeep;
void *ios_partition_common;
void *dmaVif;

/* the game's tables: fake rows, no disc data */
LtProp texLayout[LT_GAME_LAYOUT_COUNT_MAX];
LtProperty texProperty[LT_GAME_PROPERTY_COUNT_MAX];
TexRec texFile[1];
const StgPre stageData[1];
PadState pad[16];
StageSetting GlobalStageSetting;
int gFlagGameClear;
int systemStatus[12] = {1, 1};
int frame_count = 100;
int layout_boot_flag;
int title_demo_mode;
unsigned int stage_after_skipping_demo;
int mpegPlayReturnStage;

/* port/input's view of the stick for the menus (pad_host.c, not linked
   here): Mirror mode is off in this program, so the byte as it is */
unsigned char ico_pad_menu_stick_x(unsigned char x)
{
    return x;
}

static int s_texTransfers;

void tex_TransTexture(int no, int pri)
{
    (void)no;
    (void)pri;
    s_texTransfers++;
}

int tex_GetTextureNo(char *name)
{
    (void)name;
    return 0;
}

void *tex_GetTextureData(int no)
{
    (void)no;
    return NULL;
}

void tex_SetSamplingType(void *t, int mag, int min)
{
    (void)t;
    (void)mag;
    (void)min;
}

/* sugipon's frameDependSequence.c; layout_texture.c's June 2001 demo arm plays its select sound
   through it */
void ExecuteSEPackage(struct GObj *gobj, int id)
{
    (void)gobj;
    (void)id;
}

void soundSeDefPlay(int no, unsigned int a, int b, int c)
{
    (void)no;
    (void)a;
    (void)b;
    (void)c;
}

void gflagInit(void) {}

void *iosMallocDebug(void *part, int size, const char *file, int line)
{
    (void)part;
    (void)file;
    (void)line;
    return calloc(1, (size_t)size);
}

void iosFree(void *p)
{
    free(p);
}

void debug_StdPrintfDummy(const char *fmt, ...)
{
    (void)fmt;
}

void debug_assert(const char *file, int line)
{
    printf("debug_assert %s:%d\n", file, line);
    abort();
}

void ico_assert(const char *file, int line, const char *e)
{
    printf("assert %s:%d %s\n", file, line, e);
    abort();
}

void __assert(const char *file, int line, const char *e)
{
    printf("__assert %s:%d %s\n", file, line, e);
    abort();
}

void mc_Reset(void) {}

/* init_layout_texture's Settings hook (settings_test covers it) */
void ui_settings_install(void) {}

/* lt_glow_sprite's pulse: sin(pi t) as the game's table gives it */
float GetTableSin(short angle)
{
    return sinf((float)angle * 3.14159265f / 32768.0f);
}

float GetTableCos(short angle)
{
    return cosf((float)angle * 3.14159265f / 32768.0f);
}

void FlushCache(int op)
{
    (void)op;
}

void sceDmaSend(void *ch, void *addr)
{
    (void)ch;
    (void)addr;
}

/* --------------------------------------------------------------- font */

static void testGlyphs(void)
{
    CHECK(ui_font_init(), "the embedded font parses");
    UiGlyph g;
    CHECK(ui_font_glyph('H', 40, &g), "glyph H at 40 px");
    /* Arimo: units per em 2048, capital height 1409 (0.688 em, 27.5 px) */
    CHECK(g.h >= 27 && g.h <= 29, "H at 40 px is %d px tall (cap height 0.688 em)", g.h);
    CHECK(g.yoff <= -27.0f && g.yoff >= -29.0f, "H sits on the baseline (top %g)", g.yoff);
    CHECK(g.advance > 20.0f && g.advance < 40.0f, "H advance %g", g.advance);
    int w, h;
    const uint8_t *cov = ui_font_page(40, g.page, &w, &h);
    /* 512 wide, not a power of two high (no Enhanced mip chain) */
    CHECK(cov != NULL && w == 512 && h > 256 && h < 512 && (h & (h - 1)) != 0,
          "the 40 px atlas page (%d x %d)", w, h);
    if (cov) {
        int full = 0, sum = 0;
        for (int y = g.y; y < g.y + g.h; y++) {
            for (int x = g.x; x < g.x + g.w; x++) {
                full += cov[y * w + x] == 255;
                sum += cov[y * w + x] != 0;
            }
        }
        CHECK(full > 50 && sum > full, "H has solid stems (%d full, %d covered texels)", full, sum);
        /* the gutter, two texels on every side of the cell, is empty */
        int gut = 0;
        for (int y = g.y - 2; y < g.y + g.h + 2; y++) {
            for (int x = g.x - 2; x < g.x + g.w + 2; x++) {
                const int edge = y < g.y || y >= g.y + g.h || x < g.x || x >= g.x + g.w;
                gut += edge && (x < 0 || y < 0 || cov[y * w + x] != 0);
            }
        }
        CHECK(gut == 0, "a clear two-texel gutter (%d texels)", gut);
    }
    UiGlyph s;
    CHECK(ui_font_glyph(' ', 40, &s) && s.w == 0 && s.advance > 0.0f, "space: no bitmap, advance");
    /* the same glyph twice is one atlas cell */
    UiGlyph g2;
    CHECK(ui_font_glyph('H', 40, &g2) && g2.x == g.x && g2.y == g.y, "the glyph is cached");
    /* kerning comes from GPOS pair adjustment */
    float kAV = ui_font_kern('A', 'V', 40), kTo = ui_font_kern('T', 'o', 40);
    CHECK(kAV < 0.0f || kTo < 0.0f, "kerning: AV %g, To %g", kAV, kTo);
    printf("ui_test: H at 40 px %dx%d, advance %.2f; kern AV %.2f To %.2f px\n", g.w, g.h,
           g.advance, kAV, kTo);
}

static const char kAccents[] = "ÀÂÄÆÇÈÉÊËÎÏÔÖŒÙÛÜŸàâäæçèéêëîïôöœùûüÿßÁÍÑÓÚáíñóú¿¡ÌÒìò«»€’";
static const uint32_t kAccentCps[] = {
    0xC0, 0xC2,  0xC4,  0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xCB, 0xCE, 0xCF,   0xD4,  0xD6, 0x152, 0xD9,
    0xDB, 0xDC,  0x178, 0xE0, 0xE2, 0xE4, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA,   0xEB,  0xEE, 0xEF,  0xF4,
    0xF6, 0x153, 0xF9,  0xFB, 0xFC, 0xFF, 0xDF, 0xC1, 0xCD, 0xD1, 0xD3,   0xDA,  0xE1, 0xED,  0xF1,
    0xF3, 0xFA,  0xBF,  0xA1, 0xCC, 0xD2, 0xEC, 0xF2, 0xAB, 0xBB, 0x20AC, 0x2019};

static void testUtf8(void)
{
    const char *s = kAccents;
    size_t n = 0, want = sizeof(kAccentCps) / sizeof(kAccentCps[0]);
    uint32_t cp;
    while ((cp = ui_utf8_next(&s)) != 0) {
        if (n < want) {
            CHECK(cp == kAccentCps[n], "code point %zu: U+%04X, expected U+%04X", n, cp,
                  kAccentCps[n]);
        }
        CHECK(ui_font_has_glyph(cp), "the font has U+%04X", cp);
        n++;
    }
    CHECK(n == want, "%zu code points decoded, expected %zu", n, want);

    /* malformed input: one byte consumed, U+FFFD */
    static const struct {
        const char *in;
        uint32_t first;
        int used;
    } bad[] = {
        {"\xC3", 0xFFFD, 1},             /* truncated */
        {"\xC0\xAF", 0xFFFD, 1},         /* overlong '/' */
        {"\xED\xA0\x80", 0xFFFD, 1},     /* a surrogate */
        {"\xF4\x90\x80\x80", 0xFFFD, 1}, /* above U+10FFFF */
        {"\x80", 0xFFFD, 1},             /* a lone continuation byte */
        {"\xE2\x82\xAC", 0x20AC, 3},     /* the euro, well formed */
    };

    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        const char *p = bad[i].in;
        uint32_t c = ui_utf8_next(&p);
        CHECK(c == bad[i].first && p - bad[i].in == bad[i].used, "case %zu: U+%04X, %d bytes", i, c,
              (int)(p - bad[i].in));
    }
    const char *empty = "";
    CHECK(ui_utf8_next(&empty) == 0 && *empty == '\0', "the terminator");
}

static void testMeasure(void)
{
    ui_set_scale(1.0f);
    const float size = 40.0f;
    UiGlyph i, c, o;
    ui_font_glyph('I', 40, &i);
    ui_font_glyph('C', 40, &c);
    ui_font_glyph('O', 40, &o);
    float expect = (i.advance + c.advance + o.advance + ui_font_kern('I', 'C', 40) +
                    ui_font_kern('C', 'O', 40)) *
                   UI_X_PER_Y;
    float got = ui_measure_text(size, "ICO");
    CHECK(fabsf(got - expect) < 0.01f, "ICO measures %g, expected %g", got, expect);
    float av = ui_measure_text(size, "AV"), a = ui_measure_text(size, "A"),
          v = ui_measure_text(size, "V");
    CHECK(av < a + v, "AV is kerned (%g < %g)", av, a + v);
    float twice = ui_measure_text(80.0f, "ICO");
    CHECK(fabsf(twice - 2.0f * got) < 2.0f, "twice the size, twice the width (%g, %g)", twice, got);
    CHECK(ui_measure_text(size, "") == 0.0f, "the empty string");
    float two = ui_measure_text(size, "ICO\nI");
    CHECK(fabsf(two - got) < 0.01f, "the widest line (%g)", two);
    /* scale 2 (Enhanced at 896 lines): the same width in grid units */
    ui_set_scale(2.0f);
    float scaled = ui_measure_text(size, "ICO");
    CHECK(fabsf(scaled - got) < 1.5f, "scale 2: %g grid units (scale 1: %g)", scaled, got);
    ui_set_scale(1.0f);
    CHECK(ui_scale_for(0, 2160) == 1.0f && ui_scale_for(1, 896) == 2.0f &&
              ui_scale_for(1, 300) == 1.0f,
          "ui_scale_for");
    printf("ui_test: \"ICO\" at %g: %.2f grid units\n", size, got);
}

static void testStrings(void)
{
    for (int l = 0; l < UI_LANG_COUNT; l++) {
        for (int id = 1; id < UI_STR_COUNT; id++) {
            const char *s = ui_str_in((UiLang)l, (UiStrId)id);
            CHECK(s != NULL && s[0] != '\0', "language %d string %d is empty", l, id);
            uint32_t cp;
            while (s && (cp = ui_utf8_next(&s)) != 0) {
                if (cp == '\n') {
                    continue; /* a line break (the menu text's prompts) */
                }
                CHECK(cp != 0xFFFD && ui_font_has_glyph(cp),
                      "language %d string %d: U+%04X not drawable", l, id, cp);
            }
        }
    }
    CHECK(ui_lang_from_game(2) == UI_LANG_EN && ui_lang_from_game(3) == UI_LANG_FR &&
              ui_lang_from_game(4) == UI_LANG_DE && ui_lang_from_game(5) == UI_LANG_IT &&
              ui_lang_from_game(6) == UI_LANG_ES && ui_lang_from_game(0) == UI_LANG_EN,
          "the game's language numbers");
    /* photo mode's Deja vu: each language's own table has it (ui_str_in
       would give the English to a language without), the loanword as each
       language writes it */
    {
        const char *const *tables[UI_LANG_COUNT] = {ui_strings_en, ui_strings_fr, ui_strings_de,
                                                    ui_strings_it, ui_strings_es, ui_strings_ja,
                                                    ui_strings_ko, ui_strings_zh};
        static const char *const deja[UI_LANG_COUNT] = {
            "Deja vu",
            "D\xc3\xa9j\xc3\xa0 vu",
            "D\xc3\xa9j\xc3\xa0-vu",
            "D\xc3\xa9j\xc3\xa0 vu",
            "D\xc3\xa9j\xc3\xa0 vu",
            "\xe3\x83\x87\xe3\x82\xb8\xe3\x83\xa3\xe3\x83\xb4",
            "\xeb\x8d\xb0\xec\x9e\x90\xeb\xb7\x94",
            "\xE6\x97\xA2\xE8\xA6\x96\xE6\x84\x9F"};
        for (int l = 0; l < UI_LANG_COUNT; l++) {
            const char *t = tables[l][UI_STR_PHOTO_FILM_DEJA];
            CHECK(t != NULL && strcmp(t, deja[l]) == 0, "language %d: Deja vu is \"%s\"", l,
                  t ? t : "(none)");
        }
    }
    ui_set_language(UI_LANG_DE);
    CHECK(strcmp(ui_str(UI_STR_BACK), "Zurück") == 0, "German Back: %s", ui_str(UI_STR_BACK));
    ui_set_language(UI_LANG_EN);
    CHECK(strcmp(ui_str(UI_STR_COUNT), "") == 0, "an unknown id");
    {
        /* the frame rate counter's words with a faster game's mark (ui_fps.h) */
        char w[40], n60[24];

        snprintf(n60, sizeof(n60), "60 %s", ui_str(UI_STR_FPS_UNIT));
        ui_fps_words(w, sizeof(w), 60, 1);
        CHECK(strcmp(w, n60) == 0, "the counter alone (%s)", w);
        ui_fps_words(w, sizeof(w), 0, 3);
        CHECK(strcmp(w, "3x") == 0, "the mark alone (%s)", w);
        ui_fps_words(w, sizeof(w), 60, 2);
        CHECK(strncmp(w, n60, strlen(n60)) == 0 && strcmp(w + strlen(n60), "  2x") == 0,
              "both (%s)", w);
        ui_fps_words(w, sizeof(w), 0, 1);
        CHECK(w[0] == '\0', "neither (%s)", w);
        CHECK(ui_fps_speed() == 1, "no mark until the window sets one");
        ui_fps_set_speed(4);
        CHECK(ui_fps_speed() == 4, "set");
        ui_fps_set_speed(1);
    }
}

/* ------------------------------------------------- the layout extension */

typedef struct Walk {
    int n;
    const RdCmd *cmd[64];
    RdStateBlock st[64];
} Walk;

static void collect(void *user, int list, uint32_t index, const RdCmd *c, const RdStateBlock *s)
{
    Walk *w = user;
    (void)index;
    if (list == 11 && c->type == RDC_SCREEN && w->n < 64) {
        w->cmd[w->n] = c;
        w->st[w->n] = *s;
        w->n++;
    }
}

static int s_rowA, s_rowB, s_layout;

static void buildPortLayout(int selectable)
{
    lt_ext_reset();
    LtProperty row;
    memset(&row, 0, sizeof(row));
    row.word0 = -1;
    row.ownerItem = -1;
    row.up = row.down = row.left = row.right = -1;
    row.rightItem = row.leftItem = row.upItem = row.downItem = -1;
    row.dispX = 200;
    row.dispY = 60;
    row.dispW = 240;
    row.dispH = 40;
    row.selectable = selectable;
    LtExtText t = {UI_STR_SECTION_DISPLAY, NULL, 0.0f, UI_ALIGN_LEFT};
    s_rowA = lt_ext_add_property(&row, &t);
    row.dispY = 80;
    t.strId = 0;
    t.text = "Éléphant";
    s_rowB = lt_ext_add_property(&row, &t);
    lt_ext_prop(s_rowA)->downItem = s_rowB;
    lt_ext_prop(s_rowB)->upItem = s_rowA;
    LtProp lay;
    memset(&lay, 0, sizeof(lay));
    lay.first = s_rowA;
    lay.last = s_rowB + 1;
    lay.colA = 0.5f;
    lay.defaultItem = s_rowA;
    lay.curItem = s_rowA;
    lay.link = -1;
    s_layout = lt_ext_add_layout(&lay);
}

static void layoutFrame(void)
{
    dl_SetDLPriority(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
    exec_layout_texture();
    dl_Swap();
}

static void testLayoutExtension(void)
{
    /* the plain lookups */
    lt_ext_reset();
    CHECK(lt_ext_prop(5) == &texProperty[5] && lt_ext_layout(7) == &texLayout[7],
          "game rows fall through to the game's tables");
    buildPortLayout(1);
    CHECK(s_rowA == LT_GAME_PROPERTY_COUNT && s_rowB == LT_GAME_PROPERTY_COUNT + 1,
          "port rows after the game's (%d, %d)", s_rowA, s_rowB);
    CHECK(s_layout == LT_GAME_LAYOUT_COUNT, "the port layout after the game's (%d)", s_layout);
    CHECK(lt_ext_is_port_prop(lt_ext_prop(s_rowB)) && !lt_ext_is_port_prop(&texProperty[3]),
          "isPortRow");
    CHECK(lt_ext_prop_index(lt_ext_prop(s_rowB)) == s_rowB &&
              lt_ext_prop_index(&texProperty[9]) == 9,
          "row indices");
    CHECK(strcmp(lt_ext_row_text(s_rowA), "Display") == 0 &&
              strcmp(lt_ext_row_text(s_rowB), "Éléphant") == 0,
          "row labels");
    LtProperty bare;
    memset(&bare, 0, sizeof(bare));
    int r = lt_ext_add_property(&bare, NULL);
    CHECK(lt_ext_prop(r)->dispW == 400 && lt_ext_prop(r)->dispH == 40, "default row box");

    /* exec_layout_texture on the port layout, recording only */
    if (!rd__init_record_only(512, 512)) {
        CHECK(0, "rd__init_record_only");
        return;
    }
    ui_font_forget_textures();
    ui__set_record_hook(gif_HostFlush);
    dl_Init();
    buildPortLayout(1);
    GlobalStageSetting.reductionCol[0] = GlobalStageSetting.reductionCol[1] =
        GlobalStageSetting.reductionCol[2] = 0x80;
    current_layout_id = s_layout;
    s_texTransfers = 0;
    pad[0].ana[2] = pad[0].ana[3] = 128;
    pad[0].flags = 0x4000; /* down: the cursor moves to row B after drawing */
    layoutFrame();
    const RdFrame *f = rd__last_frame();
    CHECK(s_texTransfers == 0, "no texture transfer for a port row (%d)", s_texTransfers);
    CHECK(lt_ext_layout(s_layout)->curItem == s_rowB, "the cursor moved to row B");
    Walk w;
    memset(&w, 0, sizeof(w));
    RdStateBlock s = f->startState;
    rd__walk(f, 0, &s, collect, &w);
    /* the backdrop sprite, then per row its label: one sheet strip in the
       menus' look (no halo copies) */
    CHECK(w.n == 1 + 2, "list 11 holds %d screen batches, expected 3", w.n);
    UiMenuStrip strip;
    CHECK(ui_menu_font_last_strip(&strip) && strip.tex != 0 && strip.cls == 0,
          "the labels are strips of the light pages (class %d)", strip.cls);
    const RdTexRec *page = rd__tex_rec(strip.tex);
    CHECK(page && page->format == RD_TEXEL_SHEET && page->sheet[0] == 64,
          "the page is a sheet texture with the rim on");
    int labels = 0;
    for (int i = 1; i < w.n; i++) {
        const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + w.cmd[i]->u[0]);
        const RdStateBlock *st = &w.st[i];
        CHECK(w.cmd[i]->b[0] == RD_PRIM_SPRITES && w.cmd[i]->b[1] == RD_SPACE_UI &&
                  w.cmd[i]->b[2] == RD_UV_FIXED_CONTINUOUS && w.cmd[i]->u[1] == 2,
              "batch %d: one UI sprite with texel UVs, continuous (T1)", i);
        CHECK(st->ds.texEnabled && ui_menu_font_is_page(st->tex) &&
                  st->ds.texFn == RD_TEXFN_MODULATE && st->ds.tcc == RD_TCC_RGBA,
              "batch %d: a menu text page, MODULATE, TCC RGBA", i);
        CHECK(st->ds.abe == 1 && st->ds.blend == RD_BLEND_LERP_AS, "batch %d: ALPHA 0x44", i);
        CHECK(st->ds.zwrite == RD_ZWRITE_OFF, "batch %d: Z write off (the game's packet)", i);
        CHECK(v[1].z == UI_LAYOUT_Z, "batch %d: the layout's Z", i);
        /* display_texture's colour: ~reductionCol = 0x7F, the fade at 127;
           row A is selected, row B dimmed by half */
        uint8_t want = labels == 0 ? 0x7F : 0x3F;
        CHECK(v[1].rgba[0] == want && v[1].rgba[3] == 127, "row %d colour %u alpha %u", labels,
              v[1].rgba[0], v[1].rgba[3]);
        /* the label starts at the row's dispX: x = (dispX - 320) * 16 + 4 in 1/16 px, through
           gif_SpriteSensitiveOffset's 512 / 640; the strip starts its margin
           (the glyphs' overhang and the rim, UI_MENU_RIM_X 7: the rim's
           tables' reach, ICO_SHEET_RX 6 texels, and one: 11 texels at this
           size, 145 measured; 119 with the hard 4-texel rim) before */
        int x0 = 0x8000 + ((200 - 320) * 16 + 4) * 512 / 640;
        CHECK(v[0].x < x0 && x0 - v[0].x < 16 * 10, "row %d starts at x %d (box %d)", labels,
              v[0].x, x0);
        labels++;
    }
    CHECK(labels == 2, "%d labels", labels);
    /* the next frame: row B glows (Cs * As + Cd) */
    pad[0].flags = 0;
    layoutFrame();
    f = rd__last_frame();
    memset(&w, 0, sizeof(w));
    s = f->startState;
    rd__walk(f, 0, &s, collect, &w);
    int glow = 0;
    for (int i = 0; i < w.n; i++) {
        glow += w.st[i].ds.blend == RD_BLEND_CS_AS_ADD_CD && ui_menu_font_is_page(w.st[i].tex);
    }
    CHECK(glow == 1, "the glow is the label, additive (%d batches)", glow);
    /* unselectable rows: the cursor sparkle on the selected one */
    buildPortLayout(0);
    current_layout_id = s_layout;
    layoutFrame();
    f = rd__last_frame();
    int points = 0;
    for (uint32_t i = 0; i < f->lists[11].count; i++) {
        const RdCmd *c = &f->lists[11].cmds[i];
        points += c->type == RDC_SCREEN && c->b[0] == RD_PRIM_POINTS;
    }
    CHECK(points > 0, "the sparkle around the selected row (%d point batches)", points);
    CHECK(gif_HostUndecodedTotal() == 0, "%u undecoded writes", gif_HostUndecodedTotal());
    ui__set_record_hook(NULL);
    rd_shutdown();
    ui_font_forget_textures();
    lt_ext_reset();
}

/* --------------------------------------------------------------- popups */

/* the held popups' clock in the tests (ui_popup_set_clock) */
static uint64_t s_popupNow;

static uint64_t popupNow(void)
{
    return s_popupNow;
}

static void testPopups(void)
{
    ui_popup_reset();
    float r[4];
    CHECK(!ui_popup_active() && !ui_popup_panel(r), "empty");
    ui_popup_set_dev_test(1);
    ui_popup_dev_tick(99);
    CHECK(!ui_popup_active(), "not before tick 100");
    ui_popup_dev_tick(100);
    CHECK(ui_popup_active(), "the test popup at tick 100");
    ui_popup_dev_tick(101);
    CHECK(ui_popup_push("A", "B") == 0, "a second one queues");
    CHECK(ui_popup_has_title("A") == 1 && ui_popup_has_title("No such title") == 0 &&
              ui_popup_has_title(NULL) == 0,
          "a waiting popup is found by its title");
    ui_popup_dev_tick(249);
    CHECK(ui_popup_panel(r) && r[0] >= UI_GRID_W, "starts off the right edge (%g)", r[0]);
    for (int i = 0; i < ui_popup_slide_vsyncs(); i++) {
        ui_popup_vsync();
    }
    CHECK(ui_popup_panel(r) && r[2] <= UI_GRID_W && r[0] > 0.0f && r[1] > 0.0f && r[3] < 120.0f,
          "slid in: %g,%g %g,%g", r[0], r[1], r[2], r[3]);
    for (int i = 0; i < ui_popup_hold_vsyncs() + ui_popup_slide_vsyncs(); i++) {
        ui_popup_vsync();
    }
    CHECK(ui_popup_active() && ui_popup_panel(r) && r[0] >= UI_GRID_W,
          "the second waits off screen");
    for (int i = 0; i < 2 * ui_popup_slide_vsyncs() + ui_popup_hold_vsyncs(); i++) {
        ui_popup_vsync();
    }
    CHECK(!ui_popup_active(), "both shown once");
    ui_popup_dev_tick(250);
    CHECK(ui_popup_active(), "the test popup again 150 ticks later");
    ui_popup_reset();
    for (int i = 0; i < UI_POPUP_QUEUE; i++) {
        ui_popup_push("x", "y");
    }
    CHECK(ui_popup_push("x", "y") == -1, "the queue is bounded");
    ui_popup_reset();
    /* a popup withdrawn by its kind (ui_popup_withdraw): showing, it is gone
       at once and the next one starts from its slide; waiting, it never
       shows; a second of a kind takes the first one's place */
    ui_popup_push_tagged("kind", "1", 7, 0);
    ui_popup_push("other", "z");
    for (int i = 0; i < ui_popup_slide_vsyncs() + 5; i++) {
        ui_popup_vsync();
    }
    CHECK(ui_popup_withdraw(8) == 0 && strcmp(ui_popup_title(), "kind") == 0, "another kind stays");
    CHECK(ui_popup_withdraw(7) == 1 && !ui_popup_panel(r) && !ui_popup_has_title("kind") &&
              ui_popup_active(),
          "the one showing: gone at once");
    ui_popup_vsync();
    CHECK(strcmp(ui_popup_title(), "other") == 0 && ui_popup_panel(r) && r[0] > 600.0f,
          "the next one starts from its slide (%g)", r[0]);
    ui_popup_push_tagged("kind", "2", 7, 0);
    ui_popup_push("last", "z");
    ui_popup_push_tagged("kind", "3", 7, 0);
    {
        int shows = 0, was = 0;
        for (int i = 0; i < 4 * (2 * ui_popup_slide_vsyncs() + ui_popup_hold_vsyncs()); i++) {
            const int kind = strcmp(ui_popup_title(), "kind") == 0;
            CHECK(!kind || strcmp(ui_popup_body(), "3") == 0, "the older one never shows");
            shows += kind && !was;
            was = kind;
            ui_popup_vsync();
        }
        CHECK(shows == 1 && !ui_popup_active(), "one of a kind shows (%d)", shows);
    }
    ui_popup_push_tagged("kind", "4", 7, 0);
    CHECK(ui_popup_withdraw(7) == 1 && !ui_popup_active(), "alone: none is left");
    ui_popup_reset();
    /* a popup held for a time of its own (ui_popup_push_held, issue 243's
       20 s notice), then a plain one after it held for the usual 4 s; 0
       seconds holds for the usual time */
    CHECK(ui_popup_push_held("long", "z", 10) == 0 && ui_popup_push("short", "z") == 0,
          "held and plain queue");
    for (int i = 0; i < 2 * ui_popup_slide_vsyncs() + ui_popup_hold_vsyncs(); i++) {
        ui_popup_vsync();
    }
    CHECK(ui_popup_active() && strcmp(ui_popup_title(), "long") == 0,
          "the held one still shows after the usual time (%s)", ui_popup_title());
    for (int i = 0;
         i < ui_popup_hold_vsyncs() * 10 / UI_POPUP_HOLD_SECONDS - ui_popup_hold_vsyncs() - 1;
         i++) {
        ui_popup_vsync();
    }
    CHECK(ui_popup_active() && strcmp(ui_popup_title(), "long") == 0,
          "held one vsync short of 10 s");
    ui_popup_vsync();
    CHECK(ui_popup_active() && strcmp(ui_popup_title(), "short") == 0, "then the plain one (%s)",
          ui_popup_title());
    for (int i = 0; i < 2 * ui_popup_slide_vsyncs() + ui_popup_hold_vsyncs(); i++) {
        ui_popup_vsync();
    }
    CHECK(!ui_popup_active(), "the plain one for the usual time");
    CHECK(ui_popup_push_held("zero", "z", 0) == 0, "0 seconds queues");
    for (int i = 0; i < 2 * ui_popup_slide_vsyncs() + ui_popup_hold_vsyncs(); i++) {
        ui_popup_vsync();
    }
    CHECK(!ui_popup_active(), "0 seconds: the usual time");
    ui_popup_reset();
    /* with a clock (the window's: ui_popup_set_clock) a held popup is timed
       in real time, whatever the rate of the vsync calls: at 3 calls a
       second (the device issue 243's 20 s notice is for) it is in after
       0.3 s, still up one call before 20.6 s and gone at 20.6 s, where 20 s
       of counted vsyncs would be 1030 calls (5.7 minutes); the time starts
       at the first call that shows it, not at the push; a plain popup
       after it counts vsyncs as before */
    {
        const uint64_t third = 1000000000ull / 3u;
        const int slide = ui_popup_slide_vsyncs(), hz = ui_popup_vsync_hz();
        float in[4] = {0}, held[4] = {0};
        int calls = 0;

        s_popupNow = 5000000000ull;
        ui_popup_set_clock(popupNow);
        CHECK(ui_popup_push_held("clock", "z", 20) == 0 && ui_popup_push("after", "z") == 0,
              "held and plain queue with a clock");
        s_popupNow += 60000000000ull; /* a minute between the push and its first vsync */
        ui_popup_vsync();
        CHECK(ui_popup_active() && strcmp(ui_popup_title(), "clock") == 0,
              "the time starts at the first vsync (%s)", ui_popup_title());
        s_popupNow += third;
        ui_popup_vsync();
        calls = 1;
        CHECK(ui_popup_panel(in), "a panel after a third of a second");
        s_popupNow += third;
        ui_popup_vsync();
        calls++;
        CHECK(ui_popup_panel(held) && in[2] == held[2] && held[2] <= UI_GRID_W,
              "slid in after 0.33 s of real time, 1 call (%g, %g)", in[2], held[2]);
        while ((uint64_t)(calls + 1) * third < 20600000000ull) {
            s_popupNow += third;
            ui_popup_vsync();
            calls++;
        }
        CHECK(ui_popup_active() && strcmp(ui_popup_title(), "clock") == 0 &&
                  calls < 2 * slide + 20 * hz,
              "still up after %d calls, %.2f s (%s)", calls, (double)calls / 3.0, ui_popup_title());
        s_popupNow += third;
        ui_popup_vsync();
        calls++;
        CHECK(ui_popup_active() && strcmp(ui_popup_title(), "after") == 0 && calls == 62,
              "gone at 20.6 s of real time, %d calls at 3 a second (%s)", calls, ui_popup_title());
        /* calls faster than the rate do not end a held one early */
        ui_popup_reset();
        CHECK(ui_popup_push_held("fast", "z", 20) == 0, "held queues");
        for (int i = 0; i < 4 * (2 * slide + 20 * hz); i++) {
            s_popupNow += 1000000000ull / (uint64_t)(8 * hz);
            ui_popup_vsync();
        }
        CHECK(ui_popup_active(), "held for its seconds at 8 times the rate (10.3 s so far)");
        s_popupNow += 11000000000ull;
        ui_popup_vsync();
        CHECK(!ui_popup_active(), "and gone past 20.6 s");
        /* the plain one: counted vsyncs, the clock not read */
        ui_popup_push("plain", "z");
        for (int i = 0; i < 2 * slide + ui_popup_hold_vsyncs() - 1; i++) {
            ui_popup_vsync();
        }
        CHECK(ui_popup_active(), "a plain popup counts vsyncs with a clock set");
        ui_popup_vsync();
        CHECK(!ui_popup_active(), "and ends at its count");
        ui_popup_set_clock(NULL);
        ui_popup_reset();
    }
    ui_popup_set_dev_test(0);

    /* the shortened messages (the owner, 2026-11-23: less wordy) in every
       language: each line of each fits the widest panel at the body's size
       (the Latin texts keep their lines as written), the version numbers
       put in as the host does; the driver's unreadable answer, a title, at
       the title's size */
    {
        static const UiStrId kBodies[] = {
            UI_STR_STATES_CKPT_LOADED,   UI_STR_STATES_CKPT_NONE,     UI_STR_STATES_XB_OLD,
            UI_STR_STATES_XB_CODE,       UI_STR_STATES_XB_DATA,       UI_STR_STATES_XB_PINNED,
            UI_STR_STATES_REFUSED_CHECK, UI_STR_RESTORE_DONE_RESTART, UI_STR_RESTORE_DONE_CLOSE,
            UI_STR_RESTORE_CONFIRM_BODY, UI_STR_BACKUP_WHY_WRITE,     UI_STR_BACKUP_WHY_BUSY,
            UI_STR_BACKUP_WHY_NEWER,     UI_STR_BACKUP_WHY_UNSAFE,    UI_STR_STEAM_FAILED_BODY};
        const UiLang langWas = ui_get_language();
        for (int l = 0; l < UI_LANG_COUNT; l++) {
            ui_set_language((UiLang)l);
            for (unsigned k = 0; k < sizeof(kBodies) / sizeof(kBodies[0]); k++) {
                char text[UI_POPUP_TEXT];
                snprintf(text, sizeof(text), ui_str(kBodies[k]), "0.11.15", "0.11.16");
                ui_popup_reset();
                CHECK(ui_popup_push("Save states", text) == 0, "pushed");
                char body[UI_POPUP_TEXT];
                snprintf(body, sizeof(body), "%s", ui_popup_body());
                for (char *ln = strtok(body, "\n"); ln != NULL; ln = strtok(NULL, "\n")) {
                    const float w = ui_measure_menu_text(UI_POPUP_BODY_SIZE, ln);
                    CHECK(w <= UI_POPUP_BODY_WIDTH,
                          "language %d, string %d: the line \"%s\" is %g units wide", l,
                          (int)kBodies[k], ln, w);
                }
            }
            const float tw =
                ui_measure_menu_text(UI_POPUP_TITLE_SIZE, ui_str(UI_STR_GPU_DRIVER_UNREADABLE));
            CHECK(tw <= UI_POPUP_BODY_WIDTH, "language %d: the unreadable title is %g wide", l, tw);
        }
        ui_popup_reset();
        ui_set_language(langWas);
    }

    /* issue 243's start notice (soft_notice.h), every cause in every
       language with the usual group name: each line within the widest
       panel at the body's size, the title at the title's */
    {
        const UiLang langWas = ui_get_language();
        for (int l = 0; l < UI_LANG_COUNT; l++) {
            ui_set_language((UiLang)l);
            for (int c = 0; c < UI_SOFT_CASES; c++) {
                char text[UI_POPUP_TEXT];
                ui_soft_notice_body((UiSoftCase)c, text, sizeof text);
                ui_popup_reset();
                CHECK(ui_popup_push_held(ui_soft_notice_title(), text, UI_SOFT_NOTICE_SECONDS) == 0,
                      "pushed");
                CHECK(strlen(ui_popup_body()) >= strlen(text), "language %d, cause %d: whole", l,
                      c);
                char body[UI_POPUP_TEXT];
                snprintf(body, sizeof(body), "%s", ui_popup_body());
                for (char *ln = strtok(body, "\n"); ln != NULL; ln = strtok(NULL, "\n")) {
                    const float w = ui_measure_menu_text(UI_POPUP_BODY_SIZE, ln);
                    CHECK(w <= UI_POPUP_BODY_WIDTH,
                          "language %d, cause %d: the line \"%s\" is %g units wide", l, c, ln, w);
                }
            }
            const float tw = ui_measure_menu_text(UI_POPUP_TITLE_SIZE, ui_soft_notice_title());
            CHECK(tw <= UI_POPUP_BODY_WIDTH, "language %d: the notice's title is %g wide", l, tw);
        }
        ui_popup_reset();
        ui_set_language(langWas);
    }

    /* the timing in seconds: 0.3 s in, 4 s held, 0.3 s out at the default
       50 Hz and at 60 Hz (the Japanese disc, and the European one's 60 Hz
       mode) */
    CHECK(ui_popup_slide_vsyncs() == 15 && ui_popup_hold_vsyncs() == 200,
          "50 Hz: 15 + 200 + 15 vsyncs (%d, %d)", ui_popup_slide_vsyncs(), ui_popup_hold_vsyncs());
    ui_popup_set_vsync_hz(60);
    CHECK(ui_popup_slide_vsyncs() == 18 && ui_popup_hold_vsyncs() == 240,
          "60 Hz: 18 + 240 + 18 vsyncs (%d, %d)", ui_popup_slide_vsyncs(), ui_popup_hold_vsyncs());
    ui_popup_push("A", "B");
    for (int i = 0; i < 15; i++) {
        ui_popup_vsync();
    }
    float at15[4] = {0}, at18[4] = {0}, at19[4] = {0};
    CHECK(ui_popup_panel(at15), "60 Hz: a panel at 15 vsyncs");
    for (int i = 15; i < 18; i++) {
        ui_popup_vsync();
    }
    CHECK(ui_popup_panel(at18), "60 Hz: a panel at 18 vsyncs");
    ui_popup_vsync();
    CHECK(ui_popup_panel(at19), "60 Hz: a panel at 19 vsyncs");
    CHECK(at15[2] > at18[2] && at18[2] == at19[2] && at18[2] <= UI_GRID_W,
          "60 Hz: still sliding at 15 vsyncs, in from 18 (%g, %g, %g)", at15[2], at18[2], at19[2]);
    for (int i = 19; i < 2 * 18 + 240 - 1; i++) {
        ui_popup_vsync();
    }
    CHECK(ui_popup_active(), "60 Hz: shown for 275 vsyncs");
    ui_popup_vsync();
    CHECK(!ui_popup_active(), "60 Hz: gone after 276 vsyncs (4.6 s)");
    ui_popup_set_vsync_hz(0);
    CHECK(ui_popup_slide_vsyncs() == 15, "0 restores the default 50 Hz");
    ui_popup_reset();

    /* a Japanese body wider than the panel breaks between its characters
       (strings.h ui_break_before) and the panel takes the second line; a
       Latin body keeps its one line; a Korean body breaks at a space
       (its lines no wider than the panel), and a Korean word alone wider
       than the panel between two of its syllables (ui_hangul_char).  The
       wide inputs are sized for the body's UI_POPUP_BODY_SIZE (18), where
       the Japanese achievement line and a 40-syllable word fit one line:
       that line twice over, and a 60-syllable word */
    {
        char longWord[60 * 3 + 1];
        for (int i = 0; i < 60; i++) {
            memcpy(longWord + 3 * i, "\xEA\xB0\x80", 3); /* U+AC00, 180 bytes of UI_POPUP_TEXT */
        }
        longWord[60 * 3] = '\0';
        char jaTwice[UI_POPUP_TEXT];
        /* a Japanese line of an achievement's length (the port's own list's,
           before the achievements became RetroAchievements' English) */
        static const char kJa[] =
            "はじめから始めたゲームを、ヨルダを一度も影にさらわれずにクリアする。";
        snprintf(jaTwice, sizeof(jaTwice), "%s%s", kJa, kJa);
        CHECK(strlen(jaTwice) + 8u < sizeof(jaTwice), "the Japanese body has room for its breaks");
        float h[5], w[5];
        const char *bodies[5] = {"B", ui_str_in(UI_LANG_EN, UI_STR_ACH_MOONLIT_GIRL_DESC), jaTwice,
                                 /* the Korean achievement line fits one line; a note
                                    long enough to wrap at its spaces */
                                 ui_str_in(UI_LANG_KO, UI_STR_OPT_AA_NOTE), longWord};
        for (int k = 0; k < 5; k++) {
            ui_popup_reset();
            ui_popup_push("A", bodies[k]);
            for (int i = 0; i < ui_popup_slide_vsyncs(); i++) {
                ui_popup_vsync();
            }
            CHECK(ui_popup_panel(r), "body %d: a panel", k);
            h[k] = r[3] - r[1];
            w[k] = r[2] - r[0];
        }
        CHECK(h[1] == h[0] && h[2] > h[0] && w[2] <= UI_GRID_W - 36.0f + 0.01f,
              "the panels: one line %g, English %g, Japanese %g high and %g wide", (double)h[0],
              (double)h[1], (double)h[2], (double)w[2]);
        CHECK(h[3] > h[0] && w[3] <= UI_GRID_W - 36.0f + 0.01f && h[4] > h[0] &&
                  w[4] <= UI_GRID_W - 36.0f + 0.01f,
              "the Korean panels: %g high and %g wide, the long word %g high and %g wide",
              (double)h[3], (double)w[3], (double)h[4], (double)w[4]);
        ui_popup_reset();
    }
}

/* ---------------------------------------------------------- the overlay */

typedef struct OvCap {
    int n;
    RdPrim type[64];
    uint32_t count[64], tex[64];
    RdBlend blend[64];
    RdScreenVtx v[64][2];
} OvCap;

static OvCap s_cap;

static void capSink(RdPrim type, const RdScreenVtx *v, uint32_t n, RdTex tex, RdBlend blend)
{
    if (s_cap.n == 64) {
        return;
    }
    const int i = s_cap.n++;
    s_cap.type[i] = type;
    s_cap.count[i] = n;
    s_cap.tex[i] = tex.id;
    s_cap.blend[i] = blend;
    memcpy(s_cap.v[i], v, sizeof(RdScreenVtx) * (n < 2 ? n : 2));
}

static RdOverlayCtx ovCtx(uint32_t w, uint32_t h, float aspect)
{
    RhiRect b;
    rd__present_box(w, h, aspect, &b);
    RdOverlayCtx c;
    memset(&c, 0, sizeof(c));
    c.outW = w;
    c.outH = h;
    c.box = (RdRect){b.x, b.y, b.w, b.h};
    c.boxScale = (float)b.h / 448.0f;
    return c;
}

static void checkOverlayMap(uint32_t w, uint32_t h, float aspect)
{
    const RdOverlayCtx c = ovCtx(w, h, aspect);
    /* the 4:3 picture the game's UI is in */
    const float pw = (float)c.box.h * 4.0f / 3.0f;
    const float left = (float)c.box.x + ((float)c.box.w - pw) * 0.5f;
    const float before = ui_get_scale();
    ui_begin_overlay(&c);
    CHECK(ui_overlay_active() && ui_get_scale() == c.boxScale, "%ux%u: overlay scale %g", w, h,
          (double)ui_get_scale());
    float x16, y16, x16b, y16b;
    ui_overlay_map(0.0f, UI_GRID_CY - 224.0f, &x16, &y16);
    ui_overlay_map(UI_GRID_W, UI_GRID_CY + 224.0f, &x16b, &y16b);
    CHECK(fabsf(x16 - left * 16.0f) < 0.5f && fabsf(y16 - (float)c.box.y * 16.0f) < 0.5f &&
              fabsf(x16b - (left + pw) * 16.0f) < 0.5f &&
              fabsf(y16b - (float)(c.box.y + (int32_t)c.box.h) * 16.0f) < 0.5f,
          "%ux%u: the frame's 640 x 448 grid onto the 4:3 picture (%g,%g .. %g,%g)", w, h,
          (double)x16 / 16, (double)y16 / 16, (double)x16b / 16, (double)y16b / 16);
    /* a glyph: on whole pixels, the bitmap's size, a texel a pixel */
    memset(&s_cap, 0, sizeof(s_cap));
    ui__set_overlay_sink(capSink);
    static const uint8_t white[4] = {0x80, 0x80, 0x80, 0x80};
    ui_draw_text(100.3f, 100.7f, 26.0f, white, "H", UI_VALIGN_BASELINE);
    const int px = (int)lrintf(26.0f * c.boxScale);
    UiGlyph g;
    const bool have = ui_font_glyph('H', px, &g);
    CHECK(have && s_cap.n == 1 && s_cap.type[0] == RD_PRIM_SPRITES && s_cap.count[0] == 2 &&
              s_cap.tex[0] == ui_font_page_tex(px, g.page) && s_cap.tex[0] != 0 &&
              s_cap.blend[0] == RD_BLEND_LERP_AS,
          "%ux%u: one sprite of the %d px atlas, ALPHA 0x44 (%d batches)", w, h, px, s_cap.n);
    if (have && s_cap.n == 1) {
        const RdScreenVtx *a = &s_cap.v[0][0], *b = &s_cap.v[0][1];
        CHECK(a->x % 16 == 0 && a->y % 16 == 0 && b->x % 16 == 0 && b->y % 16 == 0,
              "%ux%u: glyph corners on whole pixels (%d,%d %d,%d)", w, h, a->x, a->y, b->x, b->y);
        CHECK((b->x - a->x) / 16 == g.w && (b->y - a->y) / 16 == g.h &&
                  (int)(b->s - a->s) / 16 == g.w && (int)(b->t - a->t) / 16 == g.h,
              "%ux%u: the quad is the %dx%d bitmap, a texel a pixel", w, h, g.w, g.h);
        /* where the grid puts it: the pen at 100.3, the baseline at 100.7 */
        const float xs = UI_X_PER_Y / c.boxScale, ys = 1.0f / c.boxScale;
        float ex, ey;
        ui_overlay_map(100.3f + g.xoff * xs, 100.7f + g.yoff * ys, &ex, &ey);
        CHECK(fabsf((float)a->x - ex) <= 8.0f && fabsf((float)a->y - ey) <= 8.0f,
              "%ux%u: the glyph at %d,%d (12.4), the grid says %g,%g", w, h, a->x, a->y, (double)ex,
              (double)ey);
    }
    /* a rect: both corners rounded */
    memset(&s_cap, 0, sizeof(s_cap));
    ui_draw_rect(10.2f, 20.6f, 50.5f, 30.1f, white);
    float rx0, ry0, rx1, ry1;
    ui_overlay_map(10.2f, 20.6f, &rx0, &ry0);
    ui_overlay_map(50.5f, 30.1f, &rx1, &ry1);
    CHECK(s_cap.n == 1 && s_cap.tex[0] == 0 && s_cap.v[0][0].x == lrintf(rx0 / 16.0f) * 16 &&
              s_cap.v[0][0].y == lrintf(ry0 / 16.0f) * 16 &&
              s_cap.v[0][1].x == lrintf(rx1 / 16.0f) * 16 &&
              s_cap.v[0][1].y == lrintf(ry1 / 16.0f) * 16,
          "%ux%u: the rect on whole pixels", w, h);
    /* a sync while drawing changes the scale after, not now */
    ui_set_scale(3.0f);
    CHECK(ui_get_scale() == c.boxScale, "%ux%u: ui_set_scale defers in overlay mode", w, h);
    ui__set_overlay_sink(NULL);
    ui_end_overlay();
    CHECK(!ui_overlay_active() && ui_get_scale() == 3.0f, "%ux%u: the deferred scale", w, h);
    ui_set_scale(before);
}

/* the popup on the overlay: nothing recorded into the game's frame */
static void checkOverlayPopup(void)
{
    if (!rd__init_record_only(512, 512)) {
        CHECK(0, "rd__init_record_only");
        return;
    }
    ui_font_forget_textures();
    ui_popup_reset();
    ui_popup_push("Title", "Body line");
    for (int i = 0; i < ui_popup_slide_vsyncs(); i++) {
        ui_popup_vsync();
    }
    /* a frame without the popup, then the same with it drawn */
    rd_begin_frame();
    rd_select_list(5);
    rd_end_frame(0);
    uint32_t before[RD_LIST_COUNT];
    const RdFrame *f = rd__last_frame();
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        before[l] = f ? f->lists[l].count : 0;
    }
    rd_begin_frame();
    rd_select_list(5);
    static OvCap plain;
    for (int mirror = 0; mirror < 2; mirror++) {
        RdOverlayCtx c = ovCtx(1920, 1080, 4.0f / 3.0f);
        c.mirror = mirror;
        memset(&s_cap, 0, sizeof(s_cap));
        ui__set_overlay_sink(capSink);
        ui_popup_draw_overlay(&c);
        ui__set_overlay_sink(NULL);
        CHECK(!ui_overlay_active(), "the popup ends overlay mode");
        /* the panel, its hairline, the title and the body (one 1x sheet
           strip each, magnified) */
        CHECK(s_cap.n == 4 && s_cap.tex[0] == 0 && s_cap.count[0] == 2 &&
                  ui_menu_font_is_page(s_cap.tex[2]) && ui_menu_font_is_page(s_cap.tex[3]) &&
                  s_cap.count[2] == 2 && s_cap.count[3] == 2,
              "the popup on the overlay: %d batches, the text on menu pages", s_cap.n);
        if (s_cap.n >= 1) {
            /* the panel at the 4:3 picture's right, 18 x units in */
            const int32_t right = (c.box.x + (int32_t)c.box.w) * 16;
            const int32_t mid = (c.box.x + (int32_t)c.box.w / 2) * 16;
            const RdScreenVtx *a = &s_cap.v[0][0], *b = &s_cap.v[0][1];
            CHECK(b->x < right && b->x > right - 30 * 16 * 3 && a->x > mid,
                  "mirror %d: the panel %d..%d at the picture's right (%d)", mirror, a->x, b->x,
                  right);
        }
        if (mirror == 0) {
            memcpy(&plain, &s_cap, sizeof(plain));
        } else {
            CHECK(memcmp(&plain, &s_cap, sizeof(plain)) == 0,
                  "the popup is drawn the same with the mirror on");
        }
    }
    CHECK(rd_current_list() == 5, "the current list untouched (%d)", rd_current_list());
    rd_end_frame(0);
    f = rd__last_frame();
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        CHECK(f && f->lists[l].count == before[l], "list %d: %u commands, %u without the popup", l,
              f ? f->lists[l].count : 0, before[l]);
    }
    rd_shutdown();
    ui_font_forget_textures();
    ui_popup_reset();
}

/* the atlas pages are R8 (one-channel) coverage; a page is created whole
   when first drawn, then each new glyph is one rectangle update and no page
   is uploaded whole again, in the frame and on the overlay */
static void checkAtlasPage(const char *what, int px, int page)
{
    int w = 0, h = 0;
    const uint8_t *cov = ui_font_page(px, page, &w, &h);
    const RdTexRec *t = rd__tex_rec(ui_font_page_tex(px, page));
    int bad = !cov || !t || t->format != RD_TEXEL_R8 || (int)t->w != w || (int)t->h != h;
    for (size_t i = 0; !bad && i < (size_t)w * (size_t)h; i++) {
        bad = t->pixels[i] != (cov[i] * 128 + 127) / 255;
    }
    CHECK(!bad, "%s: the %d px page %d is R8, the coverage in GS units", what, px, page);
}

static void checkAtlasUploads(const char *what, float size, int px)
{
    static const uint8_t white[4] = {0x80, 0x80, 0x80, 0x80};
    ui_draw_text(100.0f, 100.0f, size, white, "AB", 0);
    CHECK(ui_font_page_tex(px, 0) != 0, "%s: the %d px page drawn", what, px);
    const uint32_t rect0 = g_rd.texRectUpdates, full0 = g_rd.texFullUpdates;
    ui_draw_text(100.0f, 140.0f, size, white, "CDEFG", 0);
    CHECK(g_rd.texRectUpdates - rect0 == 5 && g_rd.texFullUpdates == full0,
          "%s: 5 new glyphs, %u rectangle updates, %u whole-page updates", what,
          g_rd.texRectUpdates - rect0, g_rd.texFullUpdates - full0);
    ui_draw_text(100.0f, 180.0f, size, white, "GFEDCBA", 0);
    CHECK(g_rd.texRectUpdates - rect0 == 5 && g_rd.texFullUpdates == full0,
          "%s: no new glyph, no update (%u)", what, g_rd.texRectUpdates - rect0);
    checkAtlasPage(what, px, 0);
}

static void testAtlasUploads(void)
{
    if (!rd__init_record_only(512, 512)) {
        CHECK(0, "rd__init_record_only");
        return;
    }
    ui_font_forget_textures();
    const float before = ui_get_scale();
    ui_set_scale(1.0f);
    rd_begin_frame();
    rd_select_list(11);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
    checkAtlasUploads("in the frame", 33.0f, 33);
    rd_end_frame(0);
    const RdOverlayCtx c = ovCtx(1280, 720, 4.0f / 3.0f);
    memset(&s_cap, 0, sizeof(s_cap));
    ui__set_overlay_sink(capSink);
    ui_begin_overlay(&c);
    const int px = (int)lrintf(31.0f * c.boxScale);
    checkAtlasUploads("on the overlay", 31.0f, px);
    CHECK(s_cap.n == 3 && s_cap.tex[0] == ui_font_page_tex(px, 0), "on the overlay: %d batches",
          s_cap.n);
    ui_end_overlay();
    ui__set_overlay_sink(NULL);
    ui_set_scale(before);
    rd_shutdown();
    ui_font_forget_textures();
}

/* An image row (lt_ext_add_image): its bounds are the box it was added with,
   texture 0 emits no quad, a texture emits one sprite with the texels
   (0, 0)..(texW, texH) at the picture's own shape inside the box's grid
   rectangle (lt_ext_image_fit: centred, not stretched), and a non-image
   index is refused. */
static void checkImageRow(void)
{
    lt_ext_reset();
    const int row = lt_ext_add_image(40, 50, 160, 90);
    CHECK(row >= LT_GAME_PROPERTY_COUNT, "image row added (%d)", row);
    const LtProperty *p = lt_ext_prop(row);
    CHECK(p->dispX == 40 && p->dispY == 50 && p->dispW == 160 && p->dispH == 90,
          "image row bounds %d,%d %dx%d", p->dispX, p->dispY, p->dispW, p->dispH);
    const int text = lt_ext_add_property(&(LtProperty){0}, NULL);
    CHECK(lt_ext_set_image(text, 5, 8, 8) == -1 && lt_ext_set_image(-1, 5, 8, 8) == -1,
          "set_image refuses a row that is not an image");
    int tw = -1, th = -1;
    CHECK(lt_ext_row_image(row, &tw, &th) == 0 && lt_ext_row_image(text, NULL, NULL) == 0,
          "a new image row has texture 0");

    const RdOverlayCtx c = ovCtx(1920, 1080, 4.0f / 3.0f);
    static const unsigned char full[4] = {0x80, 0x80, 0x80, 0x80};
    /* the box display_texture hands lt_ext_draw_row: the sheet-less path's
       dispX.. inset by half a texel (lt_ext_draw_row's rect conversion) */
    const int box[4] = {40 * 16 + 4, 50 * 8 + 4, 160 * 16 - 16 + 0, 90 * 8 - 16 + 0};
    ui_begin_overlay(&c);
    memset(&s_cap, 0, sizeof(s_cap));
    ui__set_overlay_sink(capSink);
    lt_ext_draw_row(p, box, full, 0);
    CHECK(s_cap.n == 0, "texture 0: no quad (%d batches)", s_cap.n);

    CHECK(lt_ext_set_image(row, 77, 128, 72) == 0 && lt_ext_row_image(row, &tw, &th) == 77 &&
              tw == 128 && th == 72,
          "set_image stores the texture and size");
    memset(&s_cap, 0, sizeof(s_cap));
    lt_ext_draw_row(p, box, full, 1);
    CHECK(s_cap.n == 0, "the glow pass draws nothing");
    lt_ext_draw_row(p, box, full, 0);
    /* the box's grid rectangle, 160 x 90; the 128 x 72 picture (16:9) is
       wider than the box (a y unit is UI_X_PER_Y of an x unit): as wide as
       the box, 160 / (128 / 72) / UI_X_PER_Y = 84 tall, centred down (3 from
       the box's top and bottom) */
    const float bx0 = (float)(box[0] - 4) / 16.0f + UI_GRID_CX;
    const float by0 = (float)(box[1] - 4) / 8.0f + UI_GRID_CY;
    const float bw = (float)(box[2] + 16) / 16.0f, bh = (float)(box[3] + 16) / 8.0f;
    const float fh = bw / (128.0f / 72.0f) / UI_X_PER_Y;
    const float fy0 = by0 + (bh - fh) * 0.5f;
    CHECK(bw == 160.0f && bh == 90.0f && fabsf(fh - 84.0f) < 1e-3f,
          "the image row's box %.2f x %.2f, the picture %.3f tall", (double)bw, (double)bh,
          (double)fh);
    float x0, y0, x1, y1;
    ui_overlay_map(bx0, fy0, &x0, &y0);
    ui_overlay_map(bx0 + bw, fy0 + fh, &x1, &y1);
    CHECK(s_cap.n == 1 && s_cap.tex[0] == 77 && s_cap.count[0] == 2 &&
              s_cap.v[0][0].x == lrintf(x0) && s_cap.v[0][0].y == lrintf(y0) &&
              s_cap.v[0][1].x == lrintf(x1) && s_cap.v[0][1].y == lrintf(y1),
          "the image row: one sprite at the picture's shape inside its box (%d batches; "
          "%d,%d..%d,%d, want %ld,%ld..%ld,%ld)",
          s_cap.n, s_cap.n ? s_cap.v[0][0].x : 0, s_cap.n ? s_cap.v[0][0].y : 0,
          s_cap.n ? s_cap.v[0][1].x : 0, s_cap.n ? s_cap.v[0][1].y : 0, lrintf(x0), lrintf(y0),
          lrintf(x1), lrintf(y1));
    CHECK(s_cap.n == 1 && s_cap.v[0][0].s == 0.0f && s_cap.v[0][0].t == 0.0f &&
              s_cap.v[0][1].s == 128.0f * 16.0f && s_cap.v[0][1].t == 72.0f * 16.0f,
          "the image row: texels 0,0 .. 128,72");

    memset(&s_cap, 0, sizeof(s_cap));
    CHECK(lt_ext_set_image(row, 0, 128, 72) == 0, "texture back to 0");
    lt_ext_draw_row(p, box, full, 0);
    CHECK(s_cap.n == 0, "texture 0 again: no quad");
    ui__set_overlay_sink(NULL);
    ui_end_overlay();
    lt_ext_reset();
}

static void testOverlay(void)
{
    if (!rd__init_record_only(512, 512)) {
        CHECK(0, "rd__init_record_only");
        return;
    }
    ui_font_forget_textures();
    checkOverlayMap(1920, 1080, 4.0f / 3.0f);
    checkOverlayMap(3840, 2160, 4.0f / 3.0f);
    checkOverlayMap(1920, 1080, 16.0f / 9.0f);
    checkOverlayMap(2560, 1080, 64.0f / 27.0f);
    checkImageRow();
    rd_shutdown();
    ui_font_forget_textures();
    checkOverlayPopup();
}

/* The popup on the device: a 1920 x 1080 Original present
   with and without the popup, the overlay registered as ui_host.c does. */
static void popupOverlay(const RdOverlayCtx *ctx, void *user)
{
    (void)user;
    ui_popup_draw_overlay(ctx);
}

static bool popupPresent(int popup, uint8_t *dst)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ORIGINAL;
    st.outputWidth = 1920;
    st.outputHeight = 1080;
    if (!rd_init(512, 512, &st, NULL)) {
        return false;
    }
    ui_font_forget_textures();
    rd_set_present_overlay(popupOverlay, NULL);
    ui_popup_reset();
    if (popup) {
        ui_popup_push("Achievement unlocked", "Éléphant, Größe, señor");
        for (int i = 0; i < ui_popup_slide_vsyncs(); i++) {
            ui_popup_vsync();
        }
    }
    static const uint8_t grey[4] = {90, 100, 110, 0x80};
    rd_begin_frame();
    rd_select_list(0);
    rd_clear_target(rd_target(RD_TARGET_DISPLAY), grey, 0, 0);
    rd_end_frame(0);
    uint32_t w = 0, h = 0;
    const bool ok = rd_read_presented(dst, &w, &h) && w == 1920 && h == 1080;
    CHECK(ok, "popup: the presented output");
    rd_set_present_overlay(NULL, NULL);
    CHECK(rhi_vk_validation_error_count() == 0, "popup: %u validation errors",
          rhi_vk_validation_error_count());
    ui_font_shutdown();
    rd_shutdown();
    return ok;
}

static void testPopupPixels(void)
{
    const size_t n = (size_t)1920 * 1080 * 4;
    uint8_t *plain = malloc(n), *pop = malloc(n);
    float r[4];
    if (!plain || !pop || !popupPresent(0, plain) || !popupPresent(1, pop) || !ui_popup_panel(r)) {
        CHECK(0, "popup: the presents");
        free(plain);
        free(pop);
        ui_popup_reset();
        return;
    }
    /* the panel's grid rectangle on the output (the overlay's mapping) */
    const RdOverlayCtx c = ovCtx(1920, 1080, 4.0f / 3.0f);
    ui_begin_overlay(&c);
    float x0, y0, x1, y1;
    ui_font_init();
    ui_popup_panel(r); /* measured at the overlay's scale */
    ui_overlay_map(r[0], r[1], &x0, &y0);
    ui_overlay_map(r[2], r[3], &x1, &y1);
    ui_end_overlay();
    const int px0 = (int)lrintf(x0 / 16.0f), py0 = (int)lrintf(y0 / 16.0f);
    const int px1 = (int)lrintf(x1 / 16.0f), py1 = (int)lrintf(y1 / 16.0f);
    int outside = 0, panelPx = 0, bright = 0;
    for (int y = 0; y < 1080; y++) {
        for (int x = 0; x < 1920; x++) {
            const size_t i = ((size_t)y * 1920 + (size_t)x) * 4;
            const int in = x >= px0 && x < px1 && y >= py0 && y < py1;
            if (!in) {
                outside += memcmp(&pop[i], &plain[i], 3) != 0;
                continue;
            }
            panelPx++;
            bright += pop[i] > 200 && pop[i + 1] > 200;
        }
    }
    printf("ui_test: popup panel %d,%d .. %d,%d on 1920 x 1080 (box %d..%d), %d bright text "
           "pixels\n",
           px0, py0, px1, py1, c.box.x, c.box.x + (int)c.box.w, bright);
    /* 18 x units (40 pixels here) in from the 4:3 picture's right edge */
    const int right = c.box.x + (int)c.box.w;
    CHECK(px1 <= right && px1 >= right - 41 && px0 > c.box.x + (int)c.box.w / 4,
          "popup: the panel at the picture's right");
    CHECK(outside == 0, "popup: %d pixels changed outside the panel", outside);
    CHECK(bright > 200, "popup: %d bright text pixels", bright);
    /* for the eye: the panel and a margin */
    const int cx0 = px0 - 8 < 0 ? 0 : px0 - 8, cy0 = py0 - 8 < 0 ? 0 : py0 - 8;
    const int cx1 = px1 + 8 > 1920 ? 1920 : px1 + 8, cy1 = py1 + 8 > 1080 ? 1080 : py1 + 8;
    rd_write_png("ui_test_popup.png", pop + ((size_t)cy0 * 1920 + (size_t)cx0) * 4,
                 (uint32_t)(cx1 - cx0), (uint32_t)(cy1 - cy0), 1920 * 4, 0);
    free(plain);
    free(pop);
    ui_popup_reset();
}

/* The Frame rate counter's text on the device (ui_fps.h ui_fps_text_draw):
   "59 fps" alone on the presentation overlay of a 2560 x 1440 Original
   present (the Pixel 4 XL's height: the menus' strip at 3x, drawn by
   font_sheet_ps, not baked) over a light grey picture, once in each form */
static int s_fpsForm;

static void fpsOverlay(const RdOverlayCtx *ctx, void *user)
{
    (void)user;
    ui_begin_overlay(ctx);
    ui_fps_text_draw(40.0f, 40.0f, 24.0f, "59 fps", s_fpsForm);
    ui_end_overlay();
}

static bool fpsPresent(int outlined, uint8_t *dst)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ORIGINAL;
    st.outputWidth = 2560;
    st.outputHeight = 1440;
    if (!rd_init(512, 512, &st, NULL)) {
        return false;
    }
    ui_font_forget_textures();
    s_fpsForm = outlined;
    rd_set_present_overlay(fpsOverlay, NULL);
    static const uint8_t grey[4] = {150, 150, 150, 0x80};
    rd_begin_frame();
    rd_select_list(0);
    rd_clear_target(rd_target(RD_TARGET_DISPLAY), grey, 0, 0);
    rd_end_frame(0);
    uint32_t w = 0, h = 0;
    const bool ok = rd_read_presented(dst, &w, &h) && w == 2560 && h == 1440;
    CHECK(ok, "fps counter: the presented output (%s)", outlined ? "outlined" : "plain");
    rd_set_present_overlay(NULL, NULL);
    CHECK(rhi_vk_validation_error_count() == 0, "fps counter: %u validation errors",
          rhi_vk_validation_error_count());
    ui_font_shutdown();
    rd_shutdown();
    return ok;
}

/* in the 4:3 picture (the grey's box), the pixels darker and lighter than
   the grey by more than 24 levels on every channel */
static void fpsCount(const uint8_t *px, const RdOverlayCtx *c, int *dark, int *light)
{
    const uint8_t *bg = &px[((size_t)(c->box.y + (int)c->box.h - 4) * 2560 +
                             (size_t)(c->box.x + (int)c->box.w / 2)) *
                            4];
    *dark = *light = 0;
    for (int y = c->box.y; y < c->box.y + (int)c->box.h; y++) {
        for (int x = c->box.x; x < c->box.x + (int)c->box.w; x++) {
            const uint8_t *p = &px[((size_t)y * 2560 + (size_t)x) * 4];
            *dark += p[0] + 24 < bg[0] && p[1] + 24 < bg[1] && p[2] + 24 < bg[2];
            *light += p[0] > bg[0] + 24 && p[1] > bg[1] + 24 && p[2] > bg[2] + 24;
        }
    }
}

static void testFpsCounterPixels(void)
{
    const size_t n = (size_t)2560 * 1440 * 4;
    uint8_t *plain = malloc(n), *outl = malloc(n);
    if (!plain || !outl || !fpsPresent(0, plain) || !fpsPresent(1, outl)) {
        CHECK(0, "fps counter: the presents");
        free(plain);
        free(outl);
        return;
    }
    const RdOverlayCtx c = ovCtx(2560, 1440, 4.0f / 3.0f);
    int pd = 0, pl = 0, od = 0, ol = 0;
    fpsCount(plain, &c, &pd, &pl);
    fpsCount(outl, &c, &od, &ol);
    printf("ui_test: fps counter at 2560 x 1440: plain %d light, %d dark pixels; with the menu "
           "outline %d light, %d dark\n",
           pl, pd, ol, od);
    CHECK(pl > 300 && pd == 0, "fps counter, plain: %d light pixels, %d dark (want none)", pl, pd);
    CHECK(ol > 300 && od > 300,
          "fps counter, outlined: %d light pixels, %d dark around them (want both)", ol, od);
    /* for the eye: the counter's corner of each */
    const size_t at = ((size_t)c.box.y * 2560 + (size_t)c.box.x) * 4;
    rd_write_png("ui_test_fps_plain.png", plain + at, 480, 200, 2560 * 4, 0);
    rd_write_png("ui_test_fps_outline.png", outl + at, 480, 200, 2560 * 4, 0);
    free(plain);
    free(outl);
}

/* --------------------------------------------------------------- pixels */

static const uint8_t kBg[4] = {20, 40, 60, 0x80};

static int toPixX(float gx)
{
    /* GS 12.4 x to SCENE pixels: XYOFFSET is 2048 - 256 */
    return (int)floorf((2048.0f * 16.0f + (gx - UI_GRID_CX) * 16.0f * 512.0f / 640.0f) / 16.0f) -
           1792;
}

static int toPixY(float gy)
{
    return (int)floorf((2048.0f * 16.0f + (gy - UI_GRID_CY) * 8.0f * 512.0f / 224.0f) / 16.0f) -
           1792;
}

/* the drawn word's bounds: x from the measure, y from the line metrics
   (the menus' text, menu_font.h), plus the strip's margin (UI_MENU_RIM_X
   and UI_MENU_RIM_Y texels, the rim's tables' reach and one: a texel is an
   x unit and 2 y units) and the anchor's snap to whole texels (an x unit,
   a y unit).  Written for a rim of 1 x 1 texels (3 and 5 units); the
   sheets' survey set 4 x 3, and 44 pixels of rim fell outside the old
   bounds; the tables reach 6 x 4 (the outline picked in v0.11.1 lights at
   most 4 x 4 of it). */
typedef struct Box {
    int x0, y0, x1, y1;
} Box;

static Box wordBox(float x, float y, float size, const char *s)
{
    float asc, desc;
    ui_menu_font_metrics(size, &asc, &desc, NULL);
    Box b;
    float w = ui_measure_menu_text(size, s);
    const float mx = (float)UI_MENU_RIM_X + 1.0f, my = 2.0f * (float)UI_MENU_RIM_Y + 1.0f;
    b.x0 = toPixX(x - w * 0.5f - mx) - 1;
    b.x1 = toPixX(x + w * 0.5f + mx) + 1;
    b.y0 = toPixY(y - my) - 1;
    b.y1 = toPixY(y + asc + desc + my) + 1;
    return b;
}

static int differs(const uint8_t *p)
{
    return p[0] != kBg[0] || p[1] != kBg[1] || p[2] != kBg[2];
}

static void drawFrame(const uint8_t col[4], const uint8_t colI[4])
{
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
    rd_clear_target(rd_target(RD_TARGET_SCENE), kBg, 1, 0);
    rd_select_list(11);
    /* the menus' text, sheet strips in the light ink */
    ui_draw_menu_text(160.0f, 60.0f, 60.0f, col, "ICO", UI_ALIGN_CENTER, UI_INK_LIGHT, NULL);
    ui_draw_menu_text(320.0f, 200.0f, 60.0f, col, "Éléphant", UI_ALIGN_CENTER, UI_INK_LIGHT, NULL);
    /* a big I for the blend: alpha 0x80 left, 0x40 right */
    ui_draw_menu_text(480.0f, 40.0f, 150.0f, col, "I", UI_ALIGN_CENTER, UI_INK_LIGHT, NULL);
    ui_draw_menu_text(560.0f, 40.0f, 150.0f, colI, "I", UI_ALIGN_CENTER, UI_INK_LIGHT, NULL);
    rd_end_frame(0);
}

static void testPixels(void)
{
    const uint8_t col[4] = {100, 50, 25, 0x80};
    const uint8_t colI[4] = {100, 50, 25, 0x40};
    drawFrame(col, colI);
    uint32_t w = 0, h = 0;
    uint8_t *px = malloc(512 * 512 * 4);
    if (!px || !rd__read_target(rd_target(RD_TARGET_SCENE), px, 512 * 512 * 4, &w, &h) ||
        w != 512) {
        CHECK(0, "SCENE readback");
        free(px);
        return;
    }
    /* the frame as a PNG beside the test, for a look */
    rd_write_png("ui_test_scene.png", px, 512, 512, 512 * 4, 0);
    Box ico = wordBox(160.0f, 60.0f, 60.0f, "ICO");
    Box ele = wordBox(320.0f, 200.0f, 60.0f, "Éléphant");
    int inIco = 0, inEle = 0, outside = 0, above = 0;
    float asc, cap;
    ui_menu_font_metrics(60.0f, &asc, NULL, &cap);
    const int capTop = toPixY(200.0f + asc - cap);
    /* the first letter's columns: only its acute rises above the capitals
       (the capitals' top less the snap and the rim, a few lines) */
    const int eAcuteX1 = ele.x0 + 4 + (toPixX(ui_measure_menu_text(60.0f, "É")) - toPixX(0.0f));
    Box iL = wordBox(480.0f, 40.0f, 150.0f, "I"), iR = wordBox(560.0f, 40.0f, 150.0f, "I");
    for (int y = 0; y < 512; y++) {
        for (int x = 0; x < 512; x++) {
            const uint8_t *p = &px[(y * 512 + x) * 4];
            if (!differs(p)) {
                continue;
            }
            int a = x >= ico.x0 && x <= ico.x1 && y >= ico.y0 && y <= ico.y1;
            int b = x >= ele.x0 && x <= ele.x1 && y >= ele.y0 && y <= ele.y1;
            int c = (x >= iL.x0 && x <= iL.x1 && y >= iL.y0 && y <= iL.y1) ||
                    (x >= iR.x0 && x <= iR.x1 && y >= iR.y0 && y <= iR.y1);
            inIco += a;
            inEle += b;
            above += b && x < eAcuteX1 && y < capTop - 6;
            outside += !a && !b && !c;
        }
    }
    CHECK(inIco > 300, "ICO covers %d pixels", inIco);
    CHECK(inEle > 600, "Éléphant covers %d pixels", inEle);
    CHECK(above > 10, "the acute above the capital E (%d pixels)", above);
    CHECK(outside == 0, "%d pixels drawn outside the words' bounds", outside);
    printf("ui_test: ICO box %d,%d-%d,%d %d px; Éléphant box %d,%d-%d,%d %d px, %d of the acute "
           "above the capitals\n",
           ico.x0, ico.y0, ico.x1, ico.y1, inIco, ele.x0, ele.y0, ele.x1, ele.y1, inEle, above);

    /* the blend in the stems of the two I: the sheet texel is the fill
       (white) at full coverage (alpha 0x80), MODULATE gives (255 * c) >> 7 */
    int fullHits = 0, halfHits = 0, worst = 0;
    /* the stems' rows only: the capitals' top to the baseline, 3 lines in
       (the rim's band under the stem is a flat run of the rim grey too) */
    float iAsc, iCap;
    ui_menu_font_metrics(150.0f, &iAsc, NULL, &iCap);
    const int stemY0 = toPixY(40.0f + iAsc - iCap) + 3, stemY1 = toPixY(40.0f + iAsc) - 3;
    for (int side = 0; side < 2; side++) {
        const Box *bx = side ? &iR : &iL;
        const int cx = (bx->x0 + bx->x1) / 2;
        for (int y = stemY0; y <= stemY1; y++) {
            const uint8_t *p = &px[(y * 512 + cx) * 4];
            const uint8_t *l = &px[(y * 512 + cx - 2) * 4];
            const uint8_t *r = &px[(y * 512 + cx + 2) * 4];
            const uint8_t *u = &px[((y - 2) * 512 + cx) * 4];
            const uint8_t *d = &px[((y + 2) * 512 + cx) * 4];
            /* inside the stem (full coverage): the four neighbours two
               pixels away are painted the same */
            if (!differs(p) || memcmp(p, l, 3) != 0 || memcmp(p, r, 3) != 0 ||
                memcmp(p, u, 3) != 0 || memcmp(p, d, 3) != 0) {
                continue;
            }
            for (int ch = 0; ch < 3; ch++) {
                int cs = (255 * col[ch]) >> 7;
                int want = side ? (((cs - kBg[ch]) * 0x40) >> 7) + kBg[ch] : cs;
                int d = abs((int)p[ch] - want);
                if (d > worst) {
                    worst = d;
                }
                if (side == 0) {
                    CHECK(d == 0, "alpha 0x80 at %d,%d ch %d: %u, expected %d", cx, y, ch, p[ch],
                          want);
                } else {
                    CHECK(d <= 1, "alpha 0x40 at %d,%d ch %d: %u, expected %d", cx, y, ch, p[ch],
                          want);
                }
            }
            if (side) {
                halfHits++;
            } else {
                fullHits++;
            }
        }
    }
    CHECK(fullHits > 20 && halfHits > 20, "stem pixels: %d at 0x80, %d at 0x40", fullHits,
          halfHits);
    printf("ui_test: blend over %d + %d stem pixels, worst difference %d\n", fullHits, halfHits,
           worst);
    free(px);
}

/* ------------------------------------------------------- pixels at 4x
 *
 * The Enhanced preset at 4x (SCENE 2048 x 2048 for the 512 x 512 GS frame),
 * full height: the menu rows as the title and the vibration screen draw
 * them (size 27 and 22) as sheet strips, the same 1x
 * coverage whatever the output (menu_font.h).  Checked against the CPU
 * reference of font_sheet_ps (port/render/test/sheet_ref.c): each SCENE
 * texel whose centre lies in a strip's quad samples the page at its own
 * position (the texel-centre convention), MODULATE with the vertex colour,
 * blended as the GS does.  A bleed line (a neighbouring strip sampled
 * through a too-thin gap) and a clipped edge (a quad moved or cut to whole
 * GS pixels) both show as texels that differ from the reference; painted
 * texels outside every quad are the bleed's lines past the strip. */

#define S4 4
#define W4 (512 * S4)

typedef struct Q4 {
    float x0, y0, x1, y1; /* SCENE texels */
    float u0, v0, u1, v1; /* page texels */
    uint32_t tex;
    uint8_t rgba[4]; /* vertex colour, GS */
} Q4;

static void collectAll(void *user, int list, uint32_t index, const RdCmd *c, const RdStateBlock *s)
{
    Walk *w = user;
    (void)index;
    if (list == 11 && c->type == RDC_SCREEN && w->n < 64) {
        w->cmd[w->n] = c;
        w->st[w->n] = *s;
        w->n++;
    }
}

static const char *const kRows4[] = {"New Game",  "Settings", "Quit to desktop",
                                     "Vibration", "Activate", "Deactivate"};
static const float kRowY4[] = {165.0f * 2.0f, 175.0f * 2.0f, 185.0f * 2.0f,
                               60.0f * 2.0f,  80.0f * 2.0f,  100.0f * 2.0f};
static const float kRowSize4[] = {27.0f, 22.0f, 22.0f, 27.0f, 27.0f, 27.0f};

static void drawRows4(const uint8_t bg[4], const uint8_t col[4], int ink)
{
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
    rd_clear_target(rd_target(RD_TARGET_SCENE), bg, 1, 0);
    rd_select_list(11);
    for (unsigned i = 0; i < sizeof(kRows4) / sizeof(kRows4[0]); i++) {
        ui_draw_menu_text(320.0f, kRowY4[i], kRowSize4[i], col, kRows4[i],
                          UI_ALIGN_CENTER | UI_VALIGN_MIDDLE, ink, NULL);
    }
    rd_end_frame(0);
}

/* the frame's strip quads in SCENE texels (XYOFFSET 2048 - 256) */
static int textQuads4(Q4 *q, int max)
{
    const RdFrame *f = rd__last_frame();
    Walk w;
    memset(&w, 0, sizeof(w));
    RdStateBlock s = f->startState;
    rd__walk(f, 0, &s, collectAll, &w);
    int n = 0;
    for (int i = 0; i < w.n; i++) {
        const RdCmd *c = w.cmd[i];
        const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + c->u[0]);
        for (uint32_t k = 0; k + 1 < c->u[1] && n < max; k += 2) {
            Q4 *o = &q[n++];
            o->x0 = ((float)v[k].x / 16.0f - 1792.0f) * S4;
            o->y0 = ((float)v[k].y / 16.0f - 1792.0f) * S4;
            o->x1 = ((float)v[k + 1].x / 16.0f - 1792.0f) * S4;
            o->y1 = ((float)v[k + 1].y / 16.0f - 1792.0f) * S4;
            o->u0 = v[k].s / 16.0f;
            o->v0 = v[k].t / 16.0f;
            o->u1 = v[k + 1].s / 16.0f;
            o->v1 = v[k + 1].t / 16.0f;
            o->tex = w.st[i].tex;
            memcpy(o->rgba, v[k + 1].rgba, 4);
        }
    }
    return n;
}

/* the rows' part of SCENE as a PNG beside the test */
static void writeCrop4(const char *name, const uint8_t *px)
{
    const int cx0 = 160 * S4, cy0 = 120 * S4, cw = 192 * S4, ch = 310 * S4;
    uint8_t *crop = malloc((size_t)cw * ch * 4);
    if (!crop) {
        return;
    }
    for (int y = 0; y < ch; y++) {
        memcpy(&crop[(size_t)y * cw * 4], &px[((size_t)(cy0 + y) * W4 + cx0) * 4], (size_t)cw * 4);
    }
    rd_write_png(name, crop, (uint32_t)cw, (uint32_t)ch, (uint32_t)cw * 4, 0);
    free(crop);
}

/* the reference of the frame drawRows4 drew over bg: per channel, each
   quad's texels through sheetref_sample with the page's style, MODULATE
   ((texel * vertex) >> 7) and the 0x44 blend; in: inside some quad */
static int reference4(const uint8_t bg[4], float *ref, uint8_t *in, Q4 *q, int max)
{
    const int nq = textQuads4(q, max);
    for (size_t i = 0; i < (size_t)W4 * W4; i++) {
        for (int ch = 0; ch < 3; ch++) {
            ref[i * 3 + (size_t)ch] = (float)bg[ch];
        }
        in[i] = 0;
    }
    for (int i = 0; i < nq; i++) {
        const Q4 *g = &q[i];
        const RdTexRec *t = rd__tex_rec(g->tex);
        if (!t || !t->pixels || t->format != RD_TEXEL_SHEET) {
            CHECK(0, "4x: quad %d's sheet page", i);
            continue;
        }
        const RdSheetStyle st = {t->sheet[0] != 0, t->sheet[1], t->sheet[2],
                                 t->sheet[3],      t->sheet[0], t->sheetScale};
        /* a scaled page's coverage is its top half; its texels under
           the quad made once (sheetref_texel dilates four sheet texels a texel)
           and blended as sheetref_sample blends them */
        const uint32_t th = t->sheetScale > 1 ? t->h / 2 : t->h;
        const int tx0 = (int)floorf(g->u0) - 2, ty0 = (int)floorf(g->v0) - 2;
        const int tcw = (int)ceilf(g->u1) + 2 - tx0, tch = (int)ceilf(g->v1) + 2 - ty0;
        uint8_t *tg = malloc((size_t)tcw * (size_t)tch * 2);
        if (!tg) {
            CHECK(0, "4x: memory");
            continue;
        }
        for (int ty = 0; ty < tch; ty++) {
            for (int tx = 0; tx < tcw; tx++) {
                uint8_t *e = &tg[((size_t)ty * (size_t)tcw + (size_t)tx) * 2];
                sheetref_texel(t->pixels, t->w, th, tx0 + tx, ty0 + ty, &st, &e[0], &e[1]);
            }
        }
        for (int y = (int)floorf(g->y0); y <= (int)ceilf(g->y1); y++) {
            for (int x = (int)floorf(g->x0); x <= (int)ceilf(g->x1); x++) {
                /* rd's convention on a scaled target:
                 * texel i of a GS pixel's block samples at GS
                   p + (i mod s) / s, as the GS samples pixel p at p */
                const float cx = (float)x, cy = (float)y;
                if (x < 0 || y < 0 || x >= W4 || y >= W4 || cx < g->x0 || cx >= g->x1 ||
                    cy < g->y0 || cy >= g->y1) {
                    continue;
                }
                const float u = g->u0 + (cx - g->x0) / (g->x1 - g->x0) * (g->u1 - g->u0);
                const float v = g->v0 + (cy - g->y0) / (g->y1 - g->y0) * (g->v1 - g->v0);
                uint8_t texel[4];
                {
                    /* sheetref_sample on the texels made above */
                    const float px = (u / (float)t->w) * (float)t->w - 0.5f;
                    const float py = (v / (float)th) * (float)th - 0.5f;
                    const float bx = floorf(px), by = floorf(py), fx = px - bx, fy = py - by;
                    const int ix = (int)bx - tx0, iy = (int)by - ty0;
                    float gg[2][2], al[2][2];
                    for (int k = 0; k < 4; k++) {
                        const uint8_t *e =
                            &tg[((size_t)(iy + (k >> 1)) * (size_t)tcw + (size_t)(ix + (k & 1))) *
                                2];
                        gg[k >> 1][k & 1] = (float)e[0];
                        al[k >> 1][k & 1] = (float)e[1];
                    }
                    const float g0 = gg[0][0] + (gg[0][1] - gg[0][0]) * fx,
                                g1 = gg[1][0] + (gg[1][1] - gg[1][0]) * fx;
                    const float a0 = al[0][0] + (al[0][1] - al[0][0]) * fx,
                                a1 = al[1][0] + (al[1][1] - al[1][0]) * fx;
                    texel[0] = texel[1] = texel[2] = (uint8_t)floorf(g0 + (g1 - g0) * fy + 0.5f);
                    texel[3] = (uint8_t)floorf(a0 + (a1 - a0) * fy + 0.5f);
                }
                const int as = (texel[3] * g->rgba[3]) >> 7;
                float *d = &ref[((size_t)y * W4 + (size_t)x) * 3];
                for (int ch = 0; ch < 3; ch++) {
                    int cs = (texel[ch] * g->rgba[ch]) >> 7;
                    cs = cs > 255 ? 255 : cs;
                    d[ch] += ((float)cs - d[ch]) * (float)as / 128.0f;
                }
                in[(size_t)y * W4 + (size_t)x] = 1;
            }
        }
        free(tg);
    }
    return nq;
}

/* the median width of the letters' edges across, in SCENE
   texels: on every row, the texels strictly between one at most 10 % of
   the full white (255) and the next at least 90 %, or back (a stem's left
   and right edge), the run in between neither */
static int edgeWidth4(const uint8_t *px)
{
    enum { LO = 25, HI = 230, MAXW = 32 };

    int hist[MAXW + 1];
    memset(hist, 0, sizeof(hist));
    int n = 0;
    for (int y = 0; y < W4; y++) {
        int last = -1, lastHi = 0;
        for (int x = 0; x < W4; x++) {
            const int v = px[((size_t)y * W4 + (size_t)x) * 4];
            if (v <= LO || v >= HI) {
                const int hi = v >= HI;
                if (last >= 0 && hi != lastHi) {
                    const int k = x - last - 1;
                    hist[k < MAXW ? k : MAXW]++;
                    n++;
                }
                last = x;
                lastHi = hi;
            }
        }
    }
    for (int k = 0, acc = 0; k <= MAXW; k++) {
        acc += hist[k];
        if (2 * acc >= n) {
            return n ? k : -1;
        }
    }
    return -1;
}

static void testPixels4x(RdFilterUpgrade filter, uint32_t outputHeight, int pngs)
{
    RdSettings e = *rd_get_settings();
    e.preset = RD_PRESET_ENHANCED;
    e.sceneScale = (float)S4;
    e.aspect = 4.0f / 3.0f;
    e.fullHeightScene = 1;
    e.filterUpgrade = (uint8_t)filter;
    e.outputWidth = outputHeight * 4 / 3;
    e.outputHeight = outputHeight;
    rd_set_settings(&e);
    ui_set_scale(ui_scale_for(1, e.outputHeight));

    uint8_t *px = malloc((size_t)W4 * W4 * 4);
    float *ref = calloc((size_t)W4 * W4 * 3, sizeof(float));
    uint8_t *in = calloc((size_t)W4 * W4, 1);
    Q4 *q = malloc(sizeof(Q4) * 1024);
    if (!px || !ref || !in || !q) {
        CHECK(0, "4x: memory");
        goto done;
    }
    /* 1: white letters without the rim (the plain ink) over black, then
       2: the menu look (the light ink: its rim) over a mid grey, each
       against the reference */
    static const uint8_t black[4] = {0, 0, 0, 0x80}, white[4] = {0x80, 0x80, 0x80, 0x80};
    static const uint8_t mid[4] = {96, 88, 76, 0x80}, light[4] = {0x70, 0x70, 0x70, 0x80};
    for (int pass = 0; pass < 2; pass++) {
        const uint8_t *bg = pass ? mid : black;
        drawRows4(bg, pass ? light : white, pass ? UI_INK_LIGHT : UI_INK_PLAIN);
        uint32_t w = 0, h = 0;
        if (!rd__read_target(rd_target(RD_TARGET_SCENE), px, (size_t)W4 * W4 * 4, &w, &h) ||
            w != W4 || h != W4) {
            CHECK(0, "4x SCENE readback (%ux%u)", w, h);
            goto done;
        }
        const int nq = reference4(bg, ref, in, q, 1024);
        CHECK(nq == 6, "4x: %d strips (a row each: 6)", nq);
        int bad = 0, bleed = 0, worst = 0, inked = 0;
        for (int y = 0; y < W4; y++) {
            for (int x = 0; x < W4; x++) {
                const size_t i = (size_t)y * W4 + (size_t)x;
                const uint8_t *p = &px[i * 4];
                int d = 0;
                for (int ch = 0; ch < 3; ch++) {
                    const int want = (int)lrintf(ref[i * 3 + (size_t)ch]);
                    const int dc = abs((int)p[ch] - want);
                    d = dc > d ? dc : d;
                }
                inked += abs((int)p[0] - (int)bg[0]) > 64;
                if (!in[i]) {
                    bleed += p[0] != bg[0] || p[1] != bg[1] || p[2] != bg[2];
                } else if (d > 6) {
                    bad++;
                }
                if (d > worst) {
                    worst = d;
                }
            }
        }
        printf("ui_test: 4x %s (filter %d, output %u lines): %d strips, %d inked texels, %d off "
               "the reference by more than 6 (worst %d), %d painted outside the quads\n",
               pass ? "light ink" : "plain ink", (int)filter, outputHeight, nq, inked, bad, worst,
               bleed);
        if (pngs) {
            writeCrop4(pass ? "ui_test_scene4x.png" : "ui_test_scene4x_plain.png", px);
        }
        CHECK(inked > 20000, "4x: %d inked texels", inked);
        CHECK(bleed == 0, "4x: %d texels painted outside the strips' quads (bleed)", bleed);
        CHECK(bad == 0, "4x: %d texels differ from the reference (clipped or shifted strips)", bad);
        if (pass == 0) {
            /* the strips are rasterised at the scene's scale
               (4), so a stem's edge is a texel or two wide, where the 1x
               strip magnified (forced) spreads it over its magnified texel */
            const int crisp = edgeWidth4(px);
            ui__menu_force_scale(1);
            drawRows4(bg, white, UI_INK_PLAIN);
            int soft = -1;
            if (rd__read_target(rd_target(RD_TARGET_SCENE), px, (size_t)W4 * W4 * 4, &w, &h)) {
                soft = edgeWidth4(px);
            }
            ui__menu_force_scale(0);
            printf("ui_test: 4x edges across (filter %d): median %d texels with the strips at 4x, "
                   "%d with the 1x strips magnified\n",
                   (int)filter, crisp, soft);
            CHECK(crisp >= 0 && crisp <= 2, "4x: the letters' edges are %d texels wide (2 allowed)",
                  crisp);
            CHECK(soft > crisp, "4x: the 1x strips' edges (%d) wider than the 4x strips' (%d)",
                  soft, crisp);
        }
        if (pass == 1 && pngs) {
            /* the menu look with the 1x strips magnified,
               beside ui_test_scene4x.png: the rims alike, the letters
               crisper at 4x */
            ui__menu_force_scale(1);
            drawRows4(bg, light, UI_INK_LIGHT);
            if (rd__read_target(rd_target(RD_TARGET_SCENE), px, (size_t)W4 * W4 * 4, &w, &h)) {
                writeCrop4("ui_test_scene4x_1x.png", px);
            }
            ui__menu_force_scale(0);
        }
    }
done:
    free(px);
    free(ref);
    free(in);
    free(q);
}

/* The size sets: 40 sizes of "IHL" measured (no Arimo
   set made) and then drawn over five frames: each draw has its own set at
   its exact pixel size, the least recently drawn sets go and "the nearest"
   is never reused (the plain glyph path alone). */
static void testSizeSets(void)
{
    enum { N = 40, PER_FRAME = 8 };

    static const uint8_t white[4] = {0x80, 0x80, 0x80, 0x80};
    if (!rd__init_record_only(512, 512)) {
        CHECK(0, "rd__init_record_only");
        return;
    }
    ui_font_shutdown();
    const float before = ui_get_scale();
    ui_set_scale(1.0f);
    CHECK(ui_font_init() && ui__font_size_sets(NULL, 0) == 0, "no size set to start");
    float sizes[N];
    int pxs[N];
    for (int i = 0; i < N; i++) {
        sizes[i] = 8.0f + 2.0f * (float)i;
        pxs[i] = (int)lrintf(sizes[i]);
        CHECK(ui_measure_text(sizes[i], "IHL") > 0.0f, "size %.0f measured", (double)sizes[i]);
    }
    CHECK(ui__font_size_sets(NULL, 0) == 0, "measuring made %d size sets (none)",
          ui__font_size_sets(NULL, 0));
    for (int f = 0; f < N / PER_FRAME; f++) {
        rd_begin_frame();
        rd_select_list(11);
        rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
        for (int k = 0; k < PER_FRAME; k++) {
            const int i = f * PER_FRAME + k;
            const float w = ui_measure_text(sizes[i], "IHL");
            ui_draw_text(100.0f, 100.0f, sizes[i], white, "IHL", 0);
            int w0 = 0, h0 = 0;
            CHECK(ui_font_page(pxs[i], 0, &w0, &h0) != NULL && ui_font_page_tex(pxs[i], 0) != 0,
                  "size %.0f: drawn from its own %d px set", (double)sizes[i], pxs[i]);
            CHECK(ui_measure_text(sizes[i], "IHL") == w, "size %.0f: the measure unchanged",
                  (double)sizes[i]);
        }
        rd_end_frame(0);
    }
    const int live = ui__font_size_sets(NULL, 0);
    CHECK(!ui__font_reused_nearest(), "no draw reused the nearest size (%d sets alive)", live);
    ui_set_scale(before);
    rd_shutdown();
    ui_font_forget_textures();
}

/* ------------------------------------------------ the button pictures
 *
 * testGlyphArt (ctests ui, ui_jpn, ui_kor, ui_cn): the button pictures of
 * another controller (pad_glyphs.h) where the disc's glyphs are, on the
 * running disc's own glyph table (port/core/region_<slug>.c), recording only.
 * The fake tables give each glyph's source row its rectangle and a texture
 * file, and two more game rows the rectangles of Button Configuration's
 * second block (the L1 and Square sources' row + 8: the key config's
 * i * 8 + first + slot rows on every disc); three rows that are not buttons
 * (a word's rectangle, Cross's rectangle on another file, an arrow's copy).
 * lt_ext_glyph_of_row finds the buttons and nothing else.  Drawn by the
 * real layout_texture.c: eight port glyph rows and the two game rows.  With
 * PlayStation the glyph rows take the texture path (a texture transfer
 * each, not text rows), and the frame's list is the same after a set was in
 * force as before; with Xbox, Nintendo and Wii Classic each row is one
 * sprite from a button pictures' atlas (the texture's name), its cell
 * inside the atlas with the art in it, the art's aspect on screen, its ink
 * wholly inside the disc glyph's box (no overhang anywhere, Button
 * Configuration's copies included) and centred on it (within a tenth of a
 * unit: under half an output pixel), at its group's fit for that box
 * (pad_glyphs_fit_box: the four faces, or the four shoulders, one scale,
 * one of them touching the box), the sprite's colour and the packet's
 * blend.  Then a full-pull picture on R1 (artFullPull). */

#define ART_ROWS 10

typedef struct ArtSnap {
    int n;
    uint32_t tex[64];
    int texOn[64];
    uint32_t nv[64];
    RdScreenVtx v[64][2];
    RdStateBlock st[64];
    uint64_t key[64]; /* the draw's key (RdCmd keyLo, keyHi) */
} ArtSnap;

static void artCollect(void *user, int list, uint32_t index, const RdCmd *c, const RdStateBlock *s)
{
    ArtSnap *a = user;
    (void)index;
    if (list != 11 || c->type != RDC_SCREEN || a->n >= 64) {
        return;
    }
    const RdFrame *f = rd__last_frame();
    const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + c->u[0]);
    a->tex[a->n] = s->ds.texEnabled ? s->tex : 0u;
    a->texOn[a->n] = s->ds.texEnabled;
    a->nv[a->n] = c->u[1];
    memset(a->v[a->n], 0, sizeof(a->v[a->n]));
    memcpy(a->v[a->n], v, sizeof(RdScreenVtx) * (c->u[1] < 2 ? c->u[1] : 2));
    a->st[a->n] = *s;
    a->key[a->n] = (uint64_t)c->keyHi << 32 | c->keyLo;
    a->n++;
}

static void artFrame(ArtSnap *a)
{
    layoutFrame();
    memset(a, 0, sizeof(*a));
    const RdFrame *f = rd__last_frame();
    RdStateBlock s = f->startState;
    rd__walk(f, 0, &s, artCollect, a);
}

static int isArtTex(uint32_t tex)
{
    const RdTexRec *t = tex ? rd__tex_rec(tex) : NULL;
    return t != NULL && strncmp(t->name, "ui pad glyphs", 13) == 0;
}

/* GS 12.4 back to the grid (font.c gsX, gsY at the 512 x 512 frame) */
static float gridX(int32_t x16)
{
    return UI_GRID_CX + ((float)x16 - 32768.0f) * 640.0f / (16.0f * 512.0f);
}

static float gridY(int32_t y16)
{
    return UI_GRID_CY + ((float)y16 - 32768.0f) * 224.0f / (8.0f * 512.0f);
}

static void artRow(LtProperty *e, int x, int y, int w, int h)
{
    e->word0 = e->word4 = e->word8 = e->wordC = -1;
    e->ownerItem = -1;
    e->up = e->down = e->left = e->right = -1;
    e->rightItem = e->leftItem = e->downItem = e->upItem = -1;
    e->dispX = x;
    e->dispY = y;
    e->dispW = w;
    e->dispH = h;
    e->selectable = 0;
    e->masked = e->defaultMask = 0;
}

/* the batch of snap from an atlas whose centre is in row e's disc box, -1
   for none (and *count the atlas batches there) */
static int artBatchIn(const ArtSnap *snap, const LtProperty *e, int *count)
{
    int at = -1;
    *count = 0;
    for (int i = 0; i < snap->n; i++) {
        if (!isArtTex(snap->tex[i])) {
            continue;
        }
        const float cx = (gridX(snap->v[i][0].x) + gridX(snap->v[i][1].x)) * 0.5f;
        const float cy = (gridY(snap->v[i][0].y) + gridY(snap->v[i][1].y)) * 0.5f;
        const float bx = (float)e->dispX + 0.25f, by = 2.0f * (float)e->dispY + 0.5f;
        if (cx > bx && cx < bx + (float)(e->dispW - 1) && cy > by &&
            cy < by + (float)(e->dispH - 2)) {
            at = i;
            ++*count;
        }
    }
    return at;
}

/* A full-pull picture (pad_glyphs_set_source_override, which
   settings_pads.c sets by its rule; set here directly) on R1: under
   PlayStation R1's row alone becomes a text row and draws one sprite from
   the source pictures' atlas ("ui pad glyphs stages"), inside R1's disc box
   and centred, at that picture's own fit, the other nine rows keeping the
   disc's texture path; under Xbox R1's sprite comes from that atlas too and
   its draw key differs from the Xbox picture's (pad_glyphs_draw_key) */
static void artFullPull(const char *slug, const LtProperty *const drawnRow[ART_ROWS])
{
    static ArtSnap snap;
    const LtProperty *e = drawnRow[LT_GLYPH_R1];
    const int ps = ICO_PAD_GLYPHS_PLAYSTATION;

    pad_glyphs_set_style(ps);
    pad_glyphs_set_source_override(LT_GLYPH_R1, PAD_GLYPHS_SRC_R_FULL);
    CHECK(pad_glyphs_draws(LT_GLYPH_R1) && !pad_glyphs_active() &&
              lt_ext_glyph_available(LT_GLYPH_R1),
          "%s: R1's full-pull picture drawn under PlayStation", slug);
    for (int i = 0; i < 2; i++) {
        s_texTransfers = 0;
        artFrame(&snap);
    }
    int textRows = 0;
    for (int r = 0; r < ART_ROWS; r++) {
        textRows += lt_ext_is_text_row(drawnRow[r]);
    }
    int arts = 0, inR1 = 0;
    for (int i = 0; i < snap.n; i++) {
        arts += isArtTex(snap.tex[i]);
    }
    const int at = artBatchIn(&snap, e, &inR1);
    CHECK(textRows == 1 && lt_ext_is_text_row(e) && s_texTransfers == ART_ROWS - 1 && arts == 1 &&
              inR1 == 1,
          "%s: PlayStation, R1 full pull: %d text row (1), %d texture transfers (%d), %d atlas "
          "sprites, %d in R1's box (1)",
          slug, textRows, s_texTransfers, ART_ROWS - 1, arts, inR1);
    uint64_t keyFull = 0;
    if (at >= 0) {
        const RdTexRec *tr = rd__tex_rec(snap.tex[at]);
        const RdScreenVtx *v = snap.v[at];
        CHECK(tr && strncmp(tr->name, "ui pad glyphs stages", 20) == 0,
              "%s: R1's sprite from the source pictures' atlas (%s)", slug, tr ? tr->name : "");
        const float gx0 = gridX(v[0].x), gx1 = gridX(v[1].x);
        const float gy0 = gridY(v[0].y), gy1 = gridY(v[1].y);
        const float bx = (float)e->dispX + 0.25f, by = 2.0f * (float)e->dispY + 0.5f;
        const float bw = (float)(e->dispW - 1), bh = (float)(e->dispH - 2);
        const float a = pad_glyphs_aspect(ps, LT_GLYPH_R1);
        const float L = pad_glyphs_fit_box(ps, LT_GLYPH_R1, bw / UI_X_PER_Y, bh);
        const float wantH = L * pad_glyphs_height(ps, LT_GLYPH_R1), wantW = wantH * UI_X_PER_Y * a;
        CHECK(a > 0.0f && L > 0.0f && gx0 >= bx - 0.1f && gx1 <= bx + bw + 0.1f &&
                  gy0 >= by - 0.1f && gy1 <= by + bh + 0.1f &&
                  fabsf((gx0 + gx1) * 0.5f - (bx + bw * 0.5f)) < 0.1f &&
                  fabsf((gy0 + gy1) * 0.5f - (by + bh * 0.5f)) < 0.1f &&
                  fabsf(gx1 - gx0 - wantW) < 0.15f && fabsf(gy1 - gy0 - wantH) < 0.15f,
              "%s: R1's full-pull picture %.2f,%.2f-%.2f,%.2f inside its box, centred, %.2f x "
              "%.2f (%.2f x %.2f)",
              slug, (double)gx0, (double)gy0, (double)gx1, (double)gy1, (double)(gx1 - gx0),
              (double)(gy1 - gy0), (double)wantW, (double)wantH);
        keyFull = snap.key[at];
    }
    /* Xbox: the override's sprite, then the set's own with another key */
    pad_glyphs_set_style(ICO_PAD_GLYPHS_XBOX);
    for (int i = 0; i < 2; i++) {
        artFrame(&snap);
    }
    int n = 0;
    int k = artBatchIn(&snap, e, &n);
    const RdTexRec *tr = k >= 0 ? rd__tex_rec(snap.tex[k]) : NULL;
    CHECK(n == 1 && tr && strncmp(tr->name, "ui pad glyphs stages", 20) == 0 &&
              snap.key[k] == keyFull,
          "%s: Xbox, R1 full pull: the source pictures' sprite, the same key", slug);
    pad_glyphs_set_source_override(LT_GLYPH_R1, PAD_GLYPHS_SRC_NONE);
    for (int i = 0; i < 2; i++) {
        artFrame(&snap);
    }
    k = artBatchIn(&snap, e, &n);
    tr = k >= 0 ? rd__tex_rec(snap.tex[k]) : NULL;
    CHECK(n == 1 && tr && strncmp(tr->name, "ui pad glyphs xbox", 18) == 0 &&
              snap.key[k] != keyFull,
          "%s: Xbox, no override: R1's Xbox picture under another draw key (%s)", slug,
          tr ? tr->name : "");
    pad_glyphs_set_style(ps);
}

static void testGlyphArt(const char *slug)
{
    enum { FILE_FACE = 7, FILE_SHOULDER = 8, FILE_ARROW = 9 };

    CHECK(ico_region_select(slug) == 0, "the %s disc selected", slug);
    const IcoRegionInfo *ri = ico_region_cur();
    memset(texProperty, 0, sizeof(texProperty));
    memset(texLayout, 0, sizeof(texLayout));
    lt_ext_reset();
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
    for (int g = 0; g < LT_GLYPH_COUNT; g++) {
        const IcoGlyphRow *k = &ri->glyph[g];
        LtProperty *e = &texProperty[k->row];
        e->texU = k->u;
        e->texV = k->v;
        e->texW = k->w;
        e->texH = k->h;
        e->texFileNo = g <= LT_GLYPH_TRIANGLE ? FILE_FACE
                       : g <= LT_GLYPH_R2     ? FILE_SHOULDER
                                              : FILE_ARROW;
        e->texNo = 1;
    }
    /* Button Configuration's second block: L1's and Square's rows + 8 */
    const int copyRow[2] = {ri->glyph[LT_GLYPH_L1].row + 8, ri->glyph[LT_GLYPH_SQUARE].row + 8};
    const int copyGlyph[2] = {LT_GLYPH_L1, LT_GLYPH_SQUARE};
    for (int i = 0; i < 2; i++) {
        const IcoGlyphRow *k = &ri->glyph[copyGlyph[i]];
        LtProperty *e = &texProperty[copyRow[i]];
        *e = texProperty[k->row];
        artRow(e, 120 + 180 * i, 150, k->w, k->disp_h);
    }
    /* not buttons: a word's rectangle, Cross's on another file, an arrow */
    const IcoGlyphRow *cross = &ri->glyph[LT_GLYPH_CROSS], *left = &ri->glyph[LT_GLYPH_LEFT];
    texProperty[3].texU = 0;
    texProperty[3].texV = 80;
    texProperty[3].texW = 384;
    texProperty[3].texH = 20;
    texProperty[3].texFileNo = FILE_FACE;
    texProperty[4] = texProperty[cross->row];
    texProperty[4].texFileNo = FILE_FACE + 50;
    texProperty[5] = texProperty[left->row];

    /* the lookup */
    for (int g = 0; g < LT_GLYPH_COUNT; g++) {
        const int want = g < LT_GLYPH_LEFT ? g : -1;
        CHECK(lt_ext_glyph_of_row(ri->glyph[g].row) == want, "%s: source row %d is button %d (%d)",
              slug, ri->glyph[g].row, want, lt_ext_glyph_of_row(ri->glyph[g].row));
    }
    for (int i = 0; i < 2; i++) {
        CHECK(lt_ext_glyph_of_row(copyRow[i]) == copyGlyph[i],
              "%s: Button Configuration's row %d is button %d (%d)", slug, copyRow[i], copyGlyph[i],
              lt_ext_glyph_of_row(copyRow[i]));
    }
    CHECK(lt_ext_glyph_of_row(3) == -1 && lt_ext_glyph_of_row(4) == -1 &&
              lt_ext_glyph_of_row(5) == -1 && lt_ext_glyph_of_row(6) == -1,
          "%s: a word, another file's rectangle, an arrow's copy, an empty row: no button", slug);
    CHECK(lt_ext_glyph_of_row(-1) == -1 && lt_ext_glyph_of_row(LT_GAME_PROPERTY_COUNT) == -1,
          "%s: indices outside the tables: no button", slug);

    /* the port's rows: eight glyph rows (a prompt line), an arrow, a word */
    int rows[LT_GLYPH_COUNT];
    for (int g = 0; g < LT_GLYPH_LEFT; g++) {
        rows[g] = lt_ext_add_glyph(g, 40 + 64 * g, 60, UI_MENU_TEXT_SIZE);
    }
    const int arrow = lt_ext_add_glyph(LT_GLYPH_LEFT, 40, 100, UI_MENU_TEXT_SIZE);
    LtExtText t = {UI_STR_SECTION_DISPLAY, NULL, 0.0f, UI_ALIGN_LEFT};
    LtProperty word;
    memset(&word, 0, sizeof(word));
    artRow(&word, 40, 120, 200, 40);
    const int wordRow = lt_ext_add_property(&word, &t);
    for (int g = 0; g < LT_GLYPH_LEFT; g++) {
        CHECK(lt_ext_glyph_of_row(rows[g]) == g, "%s: port glyph row %d is button %d", slug,
              rows[g], g);
    }
    CHECK(lt_ext_glyph_of_row(arrow) == -1 && lt_ext_glyph_of_row(wordRow) == -1,
          "%s: a port arrow and a port word: no button", slug);

    /* available: the disc's texture, or a set in force (never an arrow's) */
    texProperty[cross->row].texNo = -1;
    texProperty[left->row].texNo = -1;
    CHECK(!lt_ext_glyph_available(LT_GLYPH_CROSS) && lt_ext_glyph_available(LT_GLYPH_CIRCLE) &&
              !lt_ext_glyph_available(LT_GLYPH_LEFT),
          "%s: PlayStation: available where the disc's texture is", slug);
    pad_glyphs_set_style(ICO_PAD_GLYPHS_XBOX);
    CHECK(pad_glyphs_active() && lt_ext_glyph_available(LT_GLYPH_CROSS) &&
              !lt_ext_glyph_available(LT_GLYPH_LEFT),
          "%s: Xbox: Cross available without the disc's texture, the arrow not", slug);
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
    texProperty[cross->row].texNo = 1;
    texProperty[left->row].texNo = 1;

    /* drawn: the port layout (the eight glyph rows, no cursor) chained to
       game layouts 2 and 3 (the two Button Configuration rows) */
    lt_ext_reset();
    for (int g = 0; g < LT_GLYPH_LEFT; g++) {
        rows[g] = lt_ext_add_glyph(g, 40 + 64 * g, 60, UI_MENU_TEXT_SIZE);
    }
    LtProp lay;
    memset(&lay, 0, sizeof(lay));
    lay.first = rows[0];
    lay.last = rows[LT_GLYPH_LEFT - 1] + 1;
    lay.defaultItem = lay.curItem = -1;
    lay.link = 2;
    const int portL = lt_ext_add_layout(&lay);
    for (int i = 0; i < 2; i++) {
        memset(&texLayout[2 + i], 0, sizeof(texLayout[0]));
        texLayout[2 + i].first = copyRow[i];
        texLayout[2 + i].last = copyRow[i] + 1;
        texLayout[2 + i].defaultItem = texLayout[2 + i].curItem = -1;
        texLayout[2 + i].link = i == 0 ? 3 : -1;
    }
    const LtProperty *drawnRow[ART_ROWS];
    int drawnGlyph[ART_ROWS];
    for (int g = 0; g < LT_GLYPH_LEFT; g++) {
        drawnRow[g] = lt_ext_prop(rows[g]);
        drawnGlyph[g] = g;
    }
    for (int i = 0; i < 2; i++) {
        drawnRow[8 + i] = &texProperty[copyRow[i]];
        drawnGlyph[8 + i] = copyGlyph[i];
    }

    if (!rd__init_record_only(512, 512)) {
        CHECK(0, "rd__init_record_only");
        return;
    }
    ui_font_forget_textures();
    ui__set_record_hook(gif_HostFlush);
    dl_Init();
    GlobalStageSetting.reductionCol[0] = GlobalStageSetting.reductionCol[1] =
        GlobalStageSetting.reductionCol[2] = 0x80;
    current_layout_id = portL;
    memset(pad, 0, sizeof(pad));
    pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;

    static ArtSnap before, snap;
    /* the fade settled (a layout with no fade-in time is at once) */
    for (int i = 0; i < 60 && lt_fade_status() != 2; i++) {
        layoutFrame();
    }
    CHECK(lt_fade_status() == 2, "%s: the layout settled", slug);
    for (int i = 0; i < 3; i++) {
        s_texTransfers = 0;
        artFrame(&before);
    }
    int artBatches = 0;
    for (int i = 0; i < before.n; i++) {
        artBatches += isArtTex(before.tex[i]);
    }
    int textRows = 0;
    for (int r = 0; r < ART_ROWS; r++) {
        textRows += lt_ext_is_text_row(drawnRow[r]);
    }
    CHECK(s_texTransfers == ART_ROWS && artBatches == 0 && textRows == 0,
          "%s: PlayStation: %d texture transfers (%d), %d sprites from an atlas, %d text rows "
          "(none)",
          slug, s_texTransfers, ART_ROWS, artBatches, textRows);
    CHECK(pad_glyphs_atlas_count() == 0, "%s: PlayStation made no atlas (%d)", slug,
          pad_glyphs_atlas_count());

    static const int kStyles[] = {ICO_PAD_GLYPHS_XBOX, ICO_PAD_GLYPHS_NINTENDO,
                                  ICO_PAD_GLYPHS_WII_CLASSIC};
    for (size_t si = 0; si < sizeof(kStyles) / sizeof(kStyles[0]); si++) {
        const int style = kStyles[si];
        const char *name = pad_glyphs_style_name(style);
        pad_glyphs_set_style(style);
        CHECK(pad_glyphs_style() == style && pad_glyphs_active(), "%s: %s in force", slug, name);
        for (int i = 0; i < 2; i++) {
            s_texTransfers = 0;
            artFrame(&snap);
        }
        textRows = 0;
        for (int r = 0; r < ART_ROWS; r++) {
            textRows += lt_ext_is_text_row(drawnRow[r]);
        }
        /* the game rows' textures are still transferred (display_texture),
           the port rows' are not */
        CHECK(textRows == ART_ROWS && s_texTransfers == 2,
              "%s %s: %d text rows (%d), %d texture transfers (2)", slug, name, textRows, ART_ROWS,
              s_texTransfers);
        int found[ART_ROWS] = {0};
        artBatches = 0;
        for (int i = 0; i < snap.n; i++) {
            if (!isArtTex(snap.tex[i])) {
                continue;
            }
            artBatches++;
            const RdScreenVtx *v = snap.v[i];
            const RdStateBlock *st = &snap.st[i];
            const RdTexRec *tr = rd__tex_rec(snap.tex[i]);
            CHECK(snap.nv[i] == 2 && st->ds.texFn == RD_TEXFN_MODULATE &&
                      st->ds.tcc == RD_TCC_RGBA && st->ds.abe == 1 &&
                      st->ds.blend == RD_BLEND_LERP_AS && st->ds.zwrite == RD_ZWRITE_OFF &&
                      v[1].z == UI_LAYOUT_Z,
                  "%s %s: batch %d one sprite, MODULATE, the packet's blend and Z", slug, name, i);
            CHECK(v[0].rgba[0] == 0x7F && v[0].rgba[1] == 0x7F && v[0].rgba[2] == 0x7F &&
                      v[0].rgba[3] > 0 && memcmp(v[0].rgba, v[1].rgba, 4) == 0,
                  "%s %s: batch %d the sprite's colour (%u %u %u %u)", slug, name, i, v[0].rgba[0],
                  v[0].rgba[1], v[0].rgba[2], v[0].rgba[3]);
            const float gx0 = gridX(v[0].x), gx1 = gridX(v[1].x);
            const float gy0 = gridY(v[0].y), gy1 = gridY(v[1].y);
            /* the row whose disc box (display_texture's: dispX + 1/4, w
               dispW - 1; 2 dispY + 1/2, h dispH - 2) holds the centre */
            int r = -1;
            for (int k = 0; k < ART_ROWS; k++) {
                const LtProperty *e = drawnRow[k];
                const float bx = (float)e->dispX + 0.25f, by = 2.0f * (float)e->dispY + 0.5f;
                const float cx = (gx0 + gx1) * 0.5f, cy = (gy0 + gy1) * 0.5f;
                if (cx > bx && cx < bx + (float)(e->dispW - 1) && cy > by &&
                    cy < by + (float)(e->dispH - 2)) {
                    r = k;
                }
            }
            if (r < 0) {
                CHECK(0, "%s %s: batch %d at %.1f,%.1f is in no row's box", slug, name, i,
                      (double)gx0, (double)gy0);
                continue;
            }
            found[r]++;
            const LtProperty *e = drawnRow[r];
            const int g = drawnGlyph[r];
            const float a = pad_glyphs_aspect(style, g);
            const float bx = (float)e->dispX + 0.25f, by = 2.0f * (float)e->dispY + 0.5f;
            const float bw = (float)(e->dispW - 1), bh = (float)(e->dispH - 2);
            const float shown = (gx1 - gx0) / ((gy1 - gy0) * UI_X_PER_Y);
            /* the size: the group's fit for this box (in y units both
               ways), the piece's height and aspect; the tightest piece of
               the group touches the box, so this one cannot pass it */
            const float L = pad_glyphs_fit_box(style, g, bw / UI_X_PER_Y, bh);
            const float wantH = L * pad_glyphs_height(style, g);
            const float wantW = wantH * UI_X_PER_Y * a;
            /* in 1/16 units the corners are rounded: a tenth of a unit */
            CHECK(L > 0.0f && gx0 >= bx - 0.1f && gx1 <= bx + bw + 0.1f && gy0 >= by - 0.1f &&
                      gy1 <= by + bh + 0.1f,
                  "%s %s: row %d's art %.2f,%.2f-%.2f,%.2f inside the disc box %.2f,%.2f %.2fx%.2f",
                  slug, name, r, (double)gx0, (double)gy0, (double)gx1, (double)gy1, (double)bx,
                  (double)by, (double)bw, (double)bh);
            CHECK(fabsf((gx0 + gx1) * 0.5f - (bx + bw * 0.5f)) < 0.1f &&
                      fabsf((gy0 + gy1) * 0.5f - (by + bh * 0.5f)) < 0.1f,
                  "%s %s: row %d's art centred in its box", slug, name, r);
            CHECK(fabsf(gx1 - gx0 - wantW) < 0.15f && fabsf(gy1 - gy0 - wantH) < 0.15f,
                  "%s %s: row %d's art %.2f x %.2f (%.2f x %.2f: the group's fit %.2f)", slug, name,
                  r, (double)(gx1 - gx0), (double)(gy1 - gy0), (double)wantW, (double)wantH,
                  (double)L);
            CHECK(fabsf(shown / a - 1.0f) < 0.02f, "%s %s: row %d's art at aspect %.3f (%.3f)",
                  slug, name, r, (double)shown, (double)a);
            /* the cell: inside the texture, the art's shape (its width
               rounded to a texel), the art in it */
            const float u0 = v[0].s / 16.0f, t0 = v[0].t / 16.0f;
            const float u1 = v[1].s / 16.0f, t1 = v[1].t / 16.0f;
            CHECK(tr && u0 >= 0.0f && t0 >= 0.0f && u1 <= (float)tr->w && t1 <= (float)tr->h &&
                      u1 > u0 && t1 > t0 && fabsf((u1 - u0) - (t1 - t0) * a) <= 0.51f,
                  "%s %s: row %d's cell %.1f,%.1f-%.1f,%.1f in the %ux%u atlas, aspect %.3f", slug,
                  name, r, (double)u0, (double)t0, (double)u1, (double)t1, tr ? tr->w : 0u,
                  tr ? tr->h : 0u, (double)a);
            int ink = 0;
            if (tr && tr->pixels && tr->format == RD_TEXEL_RGBA8) {
                for (int y = (int)t0; y < (int)t1 && y < (int)tr->h; y++) {
                    for (int x = (int)u0; x < (int)u1 && x < (int)tr->w; x++) {
                        ink += tr->pixels[((size_t)y * tr->w + (size_t)x) * 4 + 3] == 0x80;
                    }
                }
            }
            CHECK(ink > (int)((u1 - u0) * (t1 - t0) / 16.0f),
                  "%s %s: row %d's cell holds the art (%d opaque texels)", slug, name, r, ink);
        }
        int once = 1;
        for (int r = 0; r < ART_ROWS; r++) {
            once &= found[r] == 1;
        }
        CHECK(artBatches == ART_ROWS && once,
              "%s %s: each of the %d rows one sprite from the atlas (%d sprites)", slug, name,
              ART_ROWS, artBatches);
    }

    artFullPull(slug, drawnRow);

    /* PlayStation again: the frame is the one before any set was in force
       (and after a full-pull picture was shown: artFullPull) */
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
    for (int i = 0; i < 2; i++) {
        artFrame(&snap);
    }
    int same = snap.n == before.n;
    for (int i = 0; same && i < snap.n; i++) {
        same = snap.tex[i] == before.tex[i] && snap.texOn[i] == before.texOn[i] &&
               snap.nv[i] == before.nv[i] && memcmp(snap.v[i], before.v[i], sizeof(snap.v[i])) == 0;
    }
    CHECK(same, "%s: PlayStation after the sets: the same %d batches as before (%d)", slug,
          before.n, snap.n);
    ui__set_record_hook(NULL);
    rd_shutdown();
    ui_font_forget_textures();
    lt_ext_reset();
    memset(texProperty, 0, sizeof(texProperty));
    memset(texLayout, 0, sizeof(texLayout));
    CHECK(ico_region_select("pal") == 0, "the European disc again");
}

/* ui_test SLUG (ctests ui_jpn, ui_kor): the layout extension's glyphs and pad
   convention on the Japanese or Korean disc (port/core/region_<slug>.c): each glyph row
   and rectangle the region's (Tex_menu01/option.tm2), its height the row's
   own dispH, the confirm Circle and its picture, the back buttons */
static void testOtherDisc(const char *slug)
{
    CHECK(ico_region_select(slug) == 0, "the %s disc selected", slug);
    for (int g = 0; g < LT_GLYPH_COUNT; g++) {
        int uv[4], w, h;
        const IcoGlyphRow *k = &ico_region_cur()->glyph[g];
        CHECK(lt_ext_glyph_source(g, uv) == k->row && uv[0] == k->u && uv[1] == k->v &&
                  uv[2] == k->w && uv[3] == k->h,
              "glyph %d: row %d %d,%d %dx%d", g, k->row, uv[0], uv[1], uv[2], uv[3]);
        lt_ext_glyph_box(g, UI_MENU_TEXT_SIZE, &w, &h);
        CHECK(w > 0 && h > 0, "glyph %d: a box (%d x %d)", g, w, h);
    }
    /* Circle 321 and Cross 155 on the Japanese disc; the glyph rows are the row's whatever
       the numbers (the Korean disc's property ids come from its own table) */
    CHECK(lt_ext_glyph_source(LT_GLYPH_CIRCLE, NULL) ==
                  ico_region_cur()->glyph[ICO_GLYPH_CIRCLE].row &&
              lt_ext_glyph_source(LT_GLYPH_CROSS, NULL) ==
                  ico_region_cur()->glyph[ICO_GLYPH_CROSS].row,
          "Circle %d, Cross %d", ico_region_cur()->glyph[ICO_GLYPH_CIRCLE].row,
          ico_region_cur()->glyph[ICO_GLYPH_CROSS].row);
    CHECK(lt_ext_confirm_button() == LT_PAD_CIRCLE && lt_ext_confirm_glyph() == LT_GLYPH_CIRCLE,
          "Circle confirms");
    CHECK(lt_ext_port_back_buttons() == (LT_PAD_TRIANGLE | LT_PAD_CROSS) &&
              lt_ext_back_buttons() == LT_PAD_CROSS && !lt_ext_has_circle_back(),
          "the port's pages back with Triangle and Cross, the game's menus with Cross");
    lt_ext_set_circle_back(1);
    CHECK(lt_ext_back_buttons() == LT_PAD_CROSS, "[game] circle_back does not apply");
    CHECK(lt_ext_game_layout_count() == ico_region_cur()->layout_count &&
              lt_ext_game_property_count() == ico_region_cur()->property_count,
          "the tables' sizes %d and %d (JPN 76 and 412, KOR 76 and 406)",
          ico_region_cur()->layout_count, ico_region_cur()->property_count);
    CHECK(ico_region_select("pal") == 0 && lt_ext_game_property_count() == 436 &&
              lt_ext_confirm_button() == LT_PAD_CROSS,
          "the European disc again");
}

/* the menus' outline: the user's pick of 2026-11-08 (rc3, grey from rc5).
   kSheetInk's five European rows carry rim grey 100 and full white fill
   with the rim on and the dither on (the falloff, levels, solid rule and
   Bayer matrix are pinned by sheet_ref.c's static asserts) */
static void testPickedOutline(void)
{
    static const int kEuropean[] = {UI_LANG_EN, UI_LANG_FR, UI_LANG_DE, UI_LANG_IT, UI_LANG_ES};
    for (size_t i = 0; i < sizeof(kEuropean) / sizeof(kEuropean[0]); i++) {
        const UiSheetInk *ink = ui_menu_sheet_ink(kEuropean[i]);
        CHECK(ink != NULL && ink->rimOn == 1 && ink->rimLevel == 100 && ink->fillLevel == 255 &&
                  ink->dither == 1 && ink->rimWeight == 0,
              "kSheetInk row %d: the picked rim grey 100 (%d)", kEuropean[i],
              ink != NULL ? ink->rimLevel : -1);
    }
}

int main(int argc, char **argv)
{
    if (argc > 1) {
        testOtherDisc(argv[1]);
        testGlyphArt(argv[1]);
        printf("ui_test %s: %s\n", argv[1], failures ? "failed" : "ok");
        return failures ? 1 : 0;
    }
    testGlyphs();
    testUtf8();
    testMeasure();
    testStrings();
    testLayoutExtension();
    testPopups();
    testOverlay();
    testAtlasUploads();
    testSizeSets();
    testGlyphArt("pal");
    testPickedOutline();
    if (failures) {
        printf("ui_test: %d failures\n", failures);
        return 1;
    }

    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ORIGINAL;
    if (!rd_init(512, 512, &st, NULL)) {
        printf("ui_test: CPU checks ok; SKIP the pixel checks: no usable Vulkan device\n");
        return 77;
    }
    ui_font_forget_textures();
    UiGsFrame fr = {512, 512, 2048.0f, 2048.0f, UI_LAYOUT_Z};
    ui_set_gs_frame(&fr);
    ui_set_scale(1.0f);
    testPixels();
    /* 4x at a 960-line output (the atlas magnified into SCENE), and
       trilinear at 2160 lines (the atlas minified: no mip chain may blur
       neighbouring glyphs in) */
    testPixels4x(RD_FILTER_UPGRADE_OFF, 960, 1);
    testPixels4x(RD_FILTER_UPGRADE_TRILINEAR, 2160, 0);
    CHECK(rhi_vk_validation_error_count() == 0, "%u validation errors",
          rhi_vk_validation_error_count());
    ui_font_shutdown();
    rd_shutdown();
    testPopupPixels();
    testFpsCounterPixels();
    if (failures) {
        printf("ui_test: %d failures\n", failures);
        return 1;
    }
    printf("ui_test: ok\n");
    return 0;
}
