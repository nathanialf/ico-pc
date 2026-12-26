/* menu_text_test.c: the game's menu words and the port's rows drawn as text
 * in the sheets' look.
 *
 * Without a device:
 *   - the table (menu_text.h): every row a
 *     texProperty index with a non-empty texel rectangle, every item used,
 *     the anchors inside their rectangles;
 *   - with the user's disc (argv[1], the PAL image; skipped when absent):
 *     every table row is the texProperty row of the boot ELF with that
 *     rectangle, on a text sheet;
 *   - every string id exists in all five languages and is drawable;
 *   - the hook through the real layout_texture.c (GifPacket.c,
 *     DisplayList.c, DmaPacket.c as the window build has them, the rest of
 *     the game stubbed, rows shaped like the PAL title's): every table row
 *     draws a sheet strip (menu_font.h) and no
 *     texture sprite, a row outside the table (the copyright line) or with
 *     another rectangle keeps its sprite, every row's texture is still
 *     transferred; the port rows are strips too; the save screens' figures
 *     are strips on the plain pages in their inks' colours;
 *   - a port row on a game row's box puts its capitals where the sheet's
 *     lettering has them;
 *   - the pause menu's port rows lettered as Options (lt_ext_set_rim_of):
 *     with the game's Options, Back and End Game, every row's strip on the
 *     game's page set in English (faint) and French (full), the rows off
 *     the cursor one colour, the row under it the same on either kind;
 *   - no deferral: under the Enhanced preset the layout records no
 *     RDC_OVERLAY_TEXT item or op and no tagged glyph quads, everything in
 *     the scene list at 1x.
 *   - a string that changes every frame (the Models viewer's "Frame N / M",
 *     issue 136) beside eight steady rows, 600 frames at 3x and at 1x: the
 *     stale shelves are reclaimed, no word falls back to the plain font, the
 *     steady rows keep their cells, no second page opens and the strips stay
 *     bounded; rows that leave for 100 frames and come back fall back to
 *     nothing either;
 *   - the same counter drawn as one (font.h UI_COUNTER), to 120 and to 1000:
 *     on each sheet's geometry (ctest menu_text_warm_<sheet>: --warm 0 .. 4),
 *     at the callers' sizes down to the smallest a row is shrunk to and at
 *     every strip scale, once its numbers have come round no strip is made
 *     and no page's texture is written; two counters
 *     take idle rows' room before a page; a piece's page is not emptied for
 *     the next piece of its line; the 10 s log line names no other text's
 *     words; and the pieces show the whole strip's finished texels
 *     (sheet_ref.h), for every three digits, at the callers' sizes and every
 *     strip scale, and for the callers' own texts;
 *   - the start-up screen's white lettering (UI_RIM_WHITE): its own page
 *     set beside the light one's, styled white, freed once idle.
 * Then on a Vulkan device (exit 77 without one; lavapipe here): a port row
 * "New Game" in the title's place through exec_layout_texture into SCENE:
 * the text covers pixels only inside the row's rectangle (with the rim's
 * margin), none elsewhere; and counters drawn in pieces, the pixels of the
 * same texts drawn whole (a rounding of 1 in 255 on under one in 1000).  Writes menu_text_scene.png beside itself.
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
#include "sheet_ref.h"
#include "../../core/region.h" /* ico_region_select, ico_region_info */
/* port/ui */
#include "font.h"
#include "layout_ext.h"
#include "menu_font.h"
#include "menu_text.h"
#include "strings.h"
#include "ui_internal.h"

#include "menu_text_marks.h"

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

/* the game's tables: rows shaped like the PAL title's, no disc data */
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

void ui_settings_install(void) {}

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

/* ---------------------------------------------------------------- table */

static const UiMenuTextItem *itemOfRow(int row)
{
    for (int i = 0; i < ui_menu_text_row_count; i++) {
        if (ui_menu_text_rows[i].row == row) {
            return &ui_menu_text_items[ui_menu_text_rows[i].item];
        }
    }
    return NULL;
}

static void testTable(void)
{
    CHECK(ui_menu_text_item_count > 0 && ui_menu_text_row_count >= ui_menu_text_item_count,
          "%d items, %d rows", ui_menu_text_item_count, ui_menu_text_row_count);
    int *used = calloc((size_t)ui_menu_text_item_count, sizeof(int));
    for (int i = 0; i < ui_menu_text_row_count; i++) {
        const UiMenuTextRow *r = &ui_menu_text_rows[i];
        CHECK(r->row >= 0 && r->row < LT_GAME_PROPERTY_COUNT, "row %d is a texProperty index",
              r->row);
        CHECK(i == 0 || r->row > ui_menu_text_rows[i - 1].row, "rows sorted, once each (%d)",
              r->row);
        CHECK(r->item >= 0 && r->item < ui_menu_text_item_count, "row %d item %d", r->row, r->item);
        if (r->item >= 0 && r->item < ui_menu_text_item_count && used) {
            used[r->item]++;
        }
    }
    for (int i = 0; i < ui_menu_text_item_count; i++) {
        const UiMenuTextItem *it = &ui_menu_text_items[i];
        CHECK(used && used[i] > 0, "item %d is drawn by a row", i);
        CHECK(it->w > 0 && it->h > 0 && it->u + it->w <= 512 && it->v + it->h <= 256,
              "item %d: a non-empty rectangle on a sheet (%d,%d %dx%d)", i, it->u, it->v, it->w,
              it->h);
        /* a digit tile's figure fills it (capitals 13 of 15
           texels: an em of 18) */
        for (int l = 0; l < UI_LANG_PAL_COUNT; l++) {
            CHECK(it->x[l] >= 0.0f && it->x[l] <= (float)it->w && it->em[l] > 0.0f &&
                      it->em[l] <= (float)it->h * 1.25f && it->wx[l] > 0.7f && it->wx[l] < 1.4f,
                  "item %d language %d: anchor %g, em %g, width %g inside %dx%d", i, l, it->x[l],
                  it->em[l], it->wx[l], it->w, it->h);
        }
        CHECK(it->ink <= UI_INK_GREY, "item %d: ink %u", i, it->ink);
        CHECK(it->align == UI_ALIGN_LEFT || it->align == UI_ALIGN_CENTER ||
                  it->align == UI_ALIGN_RIGHT,
              "item %d: alignment %u", i, it->align);
        for (int l = 0; l < UI_LANG_PAL_COUNT; l++) {
            const char *s = ui_str_in((UiLang)l, (UiStrId)it->str);
            int lines = 1;
            for (const char *p = s; *p; p++) {
                lines += *p == '\n';
            }
            const float last = it->y[l] + (float)(lines - 1) * it->pitch;
            CHECK(it->y[l] > 0.0f && last < (float)it->h + 0.5f,
                  "item %d language %d: %d lines from %g by %g inside %d texels", i, l, lines,
                  it->y[l], it->pitch, it->h);
        }
    }
    free(used);
    printf("menu_text_test: %d rows from %d texel rectangles\n", ui_menu_text_row_count,
           ui_menu_text_item_count);
}

/* the European items another disc's table leaves out, by its string: the
   screens and values those discs do not have (menu_text_discs.c); the
   USA disc's and the 2001 discs' */
static const int kAbsentEnglish[] = {
    UI_STR_MT_LANG_ENGLISH,  UI_STR_MT_LANG_FRANCAIS, UI_STR_MT_LANG_DEUTSCH,
    UI_STR_MT_LANG_ITALIANO, UI_STR_MT_LANG_ESPANOL,  UI_STR_MT_HZ50,
    UI_STR_MT_HZ60,          UI_STR_MT_FILM_EFFECT,   UI_STR_MT_DIGIT_0,
    UI_STR_MT_DIGIT_1,       UI_STR_MT_DIGIT_2,       UI_STR_MT_DIGIT_3,
    UI_STR_MT_DIGIT_4,       UI_STR_MT_HOLD_TYPE,     UI_STR_MT_VAL_A,
    UI_STR_MT_VAL_B,         UI_STR_MT_PLAYERS,       UI_STR_MT_PLAYERS_1,
    UI_STR_MT_PLAYERS_2,     UI_STR_MT_SLOT_1,        UI_STR_MT_SLOT_2};
/* and the June 2001 demo's too: its sheets ask for 400KB */
static const int kAbsentJun26[] = {UI_STR_MT_NEED_START, UI_STR_MT_NO_SPACE_START,
                                   UI_STR_MT_NEED_360};
/* the Japanese, Korean and Asian discs': the language and 50 / 60 Hz
   screens alone (their Options are the European ones) */
static const int kAbsentAsia[] = {UI_STR_MT_LANG_ENGLISH, UI_STR_MT_LANG_FRANCAIS,
                                  UI_STR_MT_LANG_DEUTSCH, UI_STR_MT_LANG_ITALIANO,
                                  UI_STR_MT_LANG_ESPANOL, UI_STR_MT_HZ50,
                                  UI_STR_MT_HZ60};

static int inList(const int *list, size_t n, int str)
{
    for (size_t i = 0; i < n; i++) {
        if (list[i] == str) {
            return 1;
        }
    }
    return 0;
}

static int absentOn(int region, int str)
{
    if (region == ICO_REGION_JPN || region == ICO_REGION_KOR || region == ICO_REGION_CN) {
        /* the Asian disc calls the noise level "natural sound effects" */
        return inList(kAbsentAsia, sizeof(kAbsentAsia) / sizeof(int), str) ||
               (region == ICO_REGION_CN && str == UI_STR_MT_FILM_EFFECT);
    }
    return inList(kAbsentEnglish, sizeof(kAbsentEnglish) / sizeof(int), str) ||
           (region == ICO_REGION_JUN26 &&
            inList(kAbsentJun26, sizeof(kAbsentJun26) / sizeof(int), str));
}

/* The other discs' tables (menu_text_discs.c), without a disc: the USA
   disc's, the 2001 discs' and the Japanese, Korean and Asian discs', each
   row inside the disc's texProperty, once, its lettering's anchor inside
   its rectangle,
   sorted, its rectangle on a sheet and its strip holding it, every European
   item reached or on the disc's absent list; then with each disc selected
   and its rows given the table's rectangles: no row drawn without a
   community translation in force, with one each row its item in the
   English lettering moved by dx, dy (set k times smaller where k < 1), the
   same over the disc's own sheet language, a rectangle not the table's its
   texture, a strip number of its own; the European disc's rows unchanged */
static void testDiscTables(void)
{
    static const int kWant[] = {ICO_REGION_NTSC, ICO_REGION_AUG6, ICO_REGION_JUN26,
                                ICO_REGION_JPN,  ICO_REGION_KOR,  ICO_REGION_CN};

    enum { kWantCount = (int)(sizeof(kWant) / sizeof(kWant[0])) };

    CHECK(ui_menu_text_disc_count == kWantCount,
          "%d other discs' tables (every disc but the European)", ui_menu_text_disc_count);
    int *used = calloc((size_t)ui_menu_text_item_count, sizeof(int));
    for (int n = 0; n < ui_menu_text_disc_count && used; n++) {
        const UiMenuTextDisc *d = &ui_menu_text_discs[n];
        CHECK(n < kWantCount && d->region == kWant[n], "table %d: region %d", n, d->region);
        CHECK(d->region >= 0 && d->region < ICO_REGION_COUNT && d->region != ICO_REGION_PAL,
              "table %d: region %d, not the European disc", n, d->region);
        if (d->region < 0 || d->region >= ICO_REGION_COUNT) {
            continue;
        }
        const IcoRegionInfo *ri = ico_region_info[d->region];
        CHECK(d->lettering == UI_LANG_EN, "%s: lettered as %d (English)", ri->slug, d->lettering);
        CHECK(d->count > 0 && d->count <= 256, "%s: %d rows", ri->slug, d->count);
        memset(used, 0, sizeof(int) * (size_t)ui_menu_text_item_count);
        for (int k = 0; k < d->count; k++) {
            const UiMenuTextDiscRow *r = &d->rows[k];
            CHECK(r->row >= 0 && r->row < ri->property_count && r->row < LT_GAME_PROPERTY_COUNT_MAX,
                  "%s row %d inside its %d rows", ri->slug, r->row, ri->property_count);
            CHECK(k == 0 || r->row > d->rows[k - 1].row, "%s: rows sorted, once each (%d)",
                  ri->slug, r->row);
            CHECK(r->item >= 0 && r->item < ui_menu_text_item_count, "%s row %d: item %d", ri->slug,
                  r->row, r->item);
            CHECK(r->w > 0 && r->h > 0 && r->u >= 0 && r->v >= 0 && r->u + r->w <= 512 &&
                      r->v + r->h <= 512,
                  "%s row %d: a rectangle on a sheet (%d,%d %dx%d)", ri->slug, r->row, r->u, r->v,
                  r->w, r->h);
            CHECK(r->sw == 0 ? (r->sx == 0 && r->sy == 0 && r->sh == 0)
                             : (r->sx >= 0 && r->sy >= 0 && r->sx + r->w <= r->sw &&
                                r->sy + r->h <= r->sh),
                  "%s row %d: the sprite inside its strip (%d,%d in %dx%d)", ri->slug, r->row,
                  r->sx, r->sy, r->sw, r->sh);
            CHECK(r->k >= 0.45f && r->k <= 1.0f, "%s row %d: the lettering set %g times its size",
                  ri->slug, r->row, r->k);
            CHECK(r->al >= -1 && r->al <= UI_ALIGN_RIGHT && (r->sw == 0 || r->al == -1),
                  "%s row %d: alignment %d", ri->slug, r->row, r->al);
            CHECK(r->lay >= 0 && r->px >= 0 && r->px + r->w <= 640 && r->py >= 0 &&
                      r->py + r->h <= 256,
                  "%s row %d: layout %d, on the screen at %d, %d", ri->slug, r->row, r->lay, r->px,
                  r->py);
            CHECK((r->x0 == 0 && r->x1 == 0) ||
                      (r->sw == 0 && r->x0 >= 0 && r->x1 <= 640 && r->x1 > r->x0),
                  "%s row %d: the room %d..%d", ri->slug, r->row, r->x0, r->x1);
            /* the room's rows: the sprite's and at most its height more
               above and below, on the picture's 224 lines */
            CHECK((r->y0 == 0 && r->y1 == 0 && r->x1 == r->x0) ||
                      (r->x1 > r->x0 && r->y0 >= 0 && r->y1 <= 224 && r->y0 <= r->py &&
                       r->y1 >= r->py + r->h && r->y0 >= r->py - r->h && r->y1 <= r->py + 2 * r->h),
                  "%s row %d: the room's rows %d..%d (the sprite's %d..%d)", ri->slug, r->row,
                  r->y0, r->y1, r->py, r->py + r->h);
            if (r->item >= 0 && r->item < ui_menu_text_item_count) {
                /* the moved lettering's anchor (its left edge, centre or
                   right edge by the alignment, within the 2 texels a side
                   bearing reaches past an edge; the first line's middle,
                   k times as far down) inside the rectangle or strip: dx, dy bring a word from
                   anywhere in the wider European rectangle */
                const UiMenuTextItem *eu = &ui_menu_text_items[r->item];
                const float ax = eu->x[UI_LANG_EN] + r->dx, ay = eu->y[UI_LANG_EN] * r->k + r->dy;
                CHECK(ax >= -2.0f && ax <= (float)(r->sw ? r->sw : r->w) + 2.0f && ay >= 0.0f &&
                          ay <= (float)(r->sw ? r->sh : r->h),
                      "%s row %d: the lettering moved by %g, %g to %g, %g, outside", ri->slug,
                      r->row, r->dx, r->dy, ax, ay);
                used[r->item]++;
            }
        }
        /* a word can be on several European items (one a sheet): the absent
           list names the words with an item no row of this disc reaches, and
           every item not reached has its word on it */
        for (int i = 0; i < ui_menu_text_item_count; i++) {
            CHECK(used[i] > 0 || absentOn(d->region, ui_menu_text_items[i].str),
                  "%s: European item %d (string %d) neither reached nor on the absent list",
                  ri->slug, i, ui_menu_text_items[i].str);
        }
        for (int str = 0; str < UI_STR_COUNT; str++) {
            if (!absentOn(d->region, str)) {
                continue;
            }
            int missing = 0;
            for (int i = 0; i < ui_menu_text_item_count; i++) {
                missing += ui_menu_text_items[i].str == str && used[i] == 0;
            }
            CHECK(missing > 0,
                  "%s: string %d is on the absent list and every item of it is reached", ri->slug,
                  str);
        }

        /* the lookup with the disc selected, over its rows' rectangles */
        CHECK(ico_region_select(ri->slug) == 0, "the %s disc", ri->slug);
        CHECK(ui_menu_text_disc() == d, "%s: its table", ri->slug);
        for (int k = 0; k < d->count; k++) {
            const UiMenuTextDiscRow *r = &d->rows[k];
            if (r->row < 0 || r->row >= LT_GAME_PROPERTY_COUNT_MAX) {
                continue;
            }
            LtProperty *e = &texProperty[r->row];
            e->texU = r->u;
            e->texV = r->v;
            e->texW = r->w;
            e->texH = r->h;
        }
        ui_set_menu_words_language(-1);
        int drawn = 0;
        for (int k = 0; k < d->count; k++) {
            drawn += ui_menu_text_item_of(&texProperty[d->rows[k].row]) != NULL;
        }
        CHECK(!ui_menu_text_applies() && drawn == 0,
              "%s, no translation: %d rows drawn from the table (none)", ri->slug, drawn);
        ui_set_menu_words_language(UI_LANG_RU_BOBTTZ);
        CHECK(ui_menu_text_applies(), "%s, a translation in force: the table applies", ri->slug);
        int lastIndex = -1;
        for (int k = 0; k < d->count; k++) {
            const UiMenuTextDiscRow *r = &d->rows[k];
            const UiMenuTextItem *eu = &ui_menu_text_items[r->item];
            const UiMenuTextItem *it = ui_menu_text_item_of(&texProperty[r->row]);
            CHECK(it != NULL, "%s row %d: drawn from the table", ri->slug, r->row);
            if (it == NULL) {
                continue;
            }
            /* a strip several sprites share: its own, the lettering k
               times its size; a single sprite: the European rectangle
               moved by dx joined with the sprite's (whole texels), the
               lettering at the European size, its capital middle where
               the disc's words sit */
            const int single = r->sw == 0, roomed = single && r->x1 > r->x0;
            /* the European rectangle moved by dx, or from the anchor's
               edge where the words are set from another than the item's */
            const float anchor = eu->x[UI_LANG_EN] + r->dx;
            const float e0 = r->al == UI_ALIGN_LEFT     ? anchor
                             : r->al == UI_ALIGN_CENTER ? anchor - 0.5f * (float)eu->w
                             : r->al == UI_ALIGN_RIGHT  ? anchor - (float)eu->w
                                                        : r->dx;
            int left = single ? (int)floorf(e0 < 0.0f ? e0 : 0.0f) : -r->sx;
            const float wide = e0 + (float)eu->w > (float)r->w ? e0 + (float)eu->w : (float)r->w;
            int right = single ? (int)ceilf(wide) : left + r->sw;
            if (roomed) {
                /* cut to the row's room on the disc's screen */
                left = left < r->x0 - r->px ? r->x0 - r->px : left;
                right = right > r->x1 - r->px ? r->x1 - r->px : right;
            }
            const int sw = right - left;
            /* the room's rows above the sprite's, and the strip's */
            const int top = roomed ? r->py - r->y0 : 0;
            const int sh = roomed ? r->y1 - r->y0 : single ? r->h : r->sh;
            int bandTop = -1, bandRows = -1;
            CHECK(ui_menu_text_band(it, &bandTop, &bandRows) == single &&
                      (!single || (bandTop == top && bandRows == r->h)),
                  "%s row %d: one line's rows %d + %d of the strip (%d + %d)", ri->slug, r->row,
                  bandTop, bandRows, top, r->h);
            const float size = single ? 1.0f : r->k;
            const int align = r->al >= 0 ? r->al : eu->align;
            CHECK(it->str == eu->str && it->ink == eu->ink && it->align == align &&
                      it->u == r->u + left && it->v == r->v - (single ? top : r->sy) &&
                      it->w == sw && it->h == sh && ui_menu_text_spills(it) == single,
                  "%s row %d: item %d's words in %d,%d %dx%d (spills %d)", ri->slug, r->row,
                  r->item, it->u, it->v, it->w, it->h, ui_menu_text_spills(it));
            CHECK(!single || roomed || (left <= 0 && left + sw >= r->w && sw >= eu->w),
                  "%s row %d: the strip %d..%d holds the sprite 0..%d and the European width %d",
                  ri->slug, r->row, left, left + sw, r->w, eu->w);
            /* a room holds the lettering's anchor (2 texels of side
               bearing either way) and a part of the sprite, which the
               quad is drawn from */
            CHECK(!roomed || (it->x[UI_LANG_EN] >= -2.0f && it->x[UI_LANG_EN] <= (float)sw + 2.0f &&
                              sw >= 8 && left < r->w && right > 0),
                  "%s row %d: the room %d..%d (the sprite 0..%d) and the anchor at %g", ri->slug,
                  r->row, left, right, r->w, it->x[UI_LANG_EN] + (float)left);
            for (int l = 0; l < UI_LANG_PAL_COUNT; l++) {
                CHECK(it->x[l] == eu->x[UI_LANG_EN] + r->dx - (float)(single ? left : 0) &&
                          it->y[l] == eu->y[UI_LANG_EN] * r->k + r->dy &&
                          it->em[l] == eu->em[UI_LANG_EN] * size &&
                          it->track[l] == eu->track[UI_LANG_EN] * size &&
                          it->wx[l] == eu->wx[UI_LANG_EN] && it->pitch == eu->pitch * size,
                      "%s row %d language %d: the English lettering moved by %g, %g, set %g "
                      "times its size",
                      ri->slug, r->row, l, r->dx, r->dy, size);
            }
            const int idx = ui_menu_text_index(it);
            CHECK(idx >= ui_menu_text_item_count && idx > lastIndex,
                  "%s row %d: strip number %d of its own", ri->slug, r->row, idx);
            lastIndex = idx;
        }
        /* a rectangle not the table's: the row draws its texture */
        const UiMenuTextDiscRow *r0 = &d->rows[0];
        texProperty[r0->row].texW = r0->w - 1;
        CHECK(ui_menu_text_item_of(&texProperty[r0->row]) == NULL,
              "%s row %d: another rectangle, its texture", ri->slug, r0->row);
        ui_set_menu_words_language(-1);
        printf("menu_text_test: %s: %d rows from the table\n", ri->slug, d->count);
    }
    free(used);
    memset(texProperty, 0, sizeof(LtProperty) * LT_GAME_PROPERTY_COUNT_MAX);
    CHECK(ico_region_select("pal") == 0, "the European disc again");
    CHECK(ui_menu_text_disc() == NULL && ui_menu_text_applies(),
          "the European disc: its own table, applying");
}

/* the translation's words in item it's strip (lettering column lang):
   whole (no stroke past any edge of the strip, the area the row draws: at
   the left or right, or at the top or bottom, as a descender under a row
   moved down; rasterItem measures it on a strip padded on every side) and
   no smaller than the 60 % of the item's em rasterItem allows, nor than
   60 % of refEm (the European item's: a disc's row is not set smaller than
   the European disc's); 1 if so.  A word that is the sheet's own (digits,
   names the translation keeps) is lettered as the disc letters it, not
   measured: 1 */
static float s_leastEm = 1.0f;
static char s_leastWord[256];
static float s_leastTexels = 1000.0f; /* the smallest em of a translated word, texels */
static int s_broken, s_narrow;        /* words set in two lines, with narrower letters */

static int wordFits(const UiMenuTextItem *it, int lang, const char *where, int tr, float refEm)
{
    const size_t n = (size_t)it->w * (size_t)it->h;
    uint8_t *cov = malloc(n);
    if (!cov) {
        CHECK(0, "%s: no memory", where);
        return 0;
    }
    const int r = ui__menu_strip_raster(it, lang, cov, it->w, it->h);
    const float em = ui__menu_strip_em();
    const int cut = ui__menu_strip_cut();
    int ink = 0;
    for (size_t i = 0; i < n; i++) {
        ink += cov[i] != 0;
    }
    free(cov);
    const char *word = ui_str_in((UiLang)tr, (UiStrId)it->str);
    if (strcmp(word, ui_str_in((UiLang)lang, (UiStrId)it->str)) == 0) {
        CHECK(cut == -1, "%s: \"%s\", the sheet's own word, measured (%d)", where, word, cut);
        return 1;
    }
    CHECK(r == 0 && ink > 0, "%s: \"%s\" not lettered", where, word);
    CHECK(cut == 0, "%s: \"%s\" cut at the strip's edges (%d rows and columns, the strip %d x %d)",
          where, word, cut, it->w, it->h);
    /* no smaller than the readable floor (menu_text.h UI_MENU_FIT_FLOOR)
       of the European size, on every disc; the letters no narrower than
       UI_MENU_FIT_NARROW, and a word broken in two lines only in another
       disc's single sprite's room */
    const float fitFloor = UI_MENU_FIT_FLOOR;
    const float floorEm = fitFloor * (it->em[lang] > refEm ? it->em[lang] : refEm) - 1e-3f;
    CHECK(em >= floorEm, "%s: \"%s\" at %.2f of the European size (em %.2f of %.2f), under %.2f",
          where, word, em / refEm, em, refEm, fitFloor);
    const float wx = ui__menu_strip_wx();
    const int lines = ui__menu_strip_lines();
    int own = 1;
    for (const char *c = word; *c; c++) {
        own += *c == '\n';
    }
    CHECK(wx >= UI_MENU_FIT_NARROW - 1e-3f && wx <= 1.0f && (wx == 1.0f || ui_menu_text_spills(it)),
          "%s: \"%s\" with its letters %.2f as wide", where, word, wx);
    CHECK(lines == own || (lines == 2 && own == 1 && ui_menu_text_spills(it)),
          "%s: \"%s\" in %d lines for its %d", where, word, lines, own);
    s_broken += lines != own;
    s_narrow += wx < 1.0f;
    if (lines != own || wx < 1.0f) {
        printf("fitted: %s: \"%s\" in %d line%s at %.2f of the European size, the letters %.2f "
               "as wide\n",
               where, word, lines, lines == 1 ? "" : "s", em / refEm, wx);
    }
    if (em < s_leastTexels) {
        s_leastTexels = em;
    }
    if (em < s_leastEm * refEm) {
        s_leastEm = em / refEm;
        snprintf(s_leastWord, sizeof(s_leastWord), "%s: \"%s\"", where, word);
    }
    return r == 0 && ink > 0 && cut == 0 && em >= floorEm && wx >= UI_MENU_FIT_NARROW - 1e-3f;
}

/* Every community translation's menu words in every row of every disc's
   table (the European disc's in its five lettering columns): whole and at
   a readable size in the room the screen gives them (the strip: a single
   sprite's is the European rectangle around it, at the European size), the
   phone checks of v0.12.6-rc1 having found Активировать cut and
   Деактивировать tiny on the Vibration screen and Стандартные cut on the
   Japanese disc's Button Configuration. */
static void testTranslationsFit(void)
{
    char where[160];
    int words = 0, bad = 0;
    CHECK(ico_region_select("pal") == 0, "the European disc");
    for (int tr = UI_LANG_COMMUNITY_FIRST; tr < UI_LANG_TABLES; tr++) {
        ui_set_menu_words_language(tr);
        for (int i = 0; i < ui_menu_text_item_count; i++) {
            const UiMenuTextItem *it = &ui_menu_text_items[i];
            CHECK(!ui_menu_text_spills(it), "European item %d: its own rectangle", i);
            for (int l = 0; l < UI_LANG_PAL_COUNT; l++) {
                snprintf(where, sizeof(where), "pal item %d sheet %d translation %d", i, l, tr);
                words++;
                bad += !wordFits(it, l, where, tr, it->em[l]);
            }
        }
    }
    for (int n = 0; n < ui_menu_text_disc_count; n++) {
        const UiMenuTextDisc *d = &ui_menu_text_discs[n];
        const IcoRegionInfo *ri = ico_region_info[d->region];
        CHECK(ico_region_select(ri->slug) == 0, "the %s disc", ri->slug);
        for (int k = 0; k < d->count; k++) {
            LtProperty *e = &texProperty[d->rows[k].row];
            e->texU = d->rows[k].u;
            e->texV = d->rows[k].v;
            e->texW = d->rows[k].w;
            e->texH = d->rows[k].h;
        }
        for (int tr = UI_LANG_COMMUNITY_FIRST; tr < UI_LANG_TABLES; tr++) {
            ui_set_menu_words_language(tr);
            for (int k = 0; k < d->count; k++) {
                const UiMenuTextItem *it = ui_menu_text_item_of(&texProperty[d->rows[k].row]);
                CHECK(it != NULL, "%s row %d: drawn from the table", ri->slug, d->rows[k].row);
                if (!it) {
                    continue;
                }
                snprintf(where, sizeof(where), "%s row %d translation %d", ri->slug, d->rows[k].row,
                         tr);
                words++;
                /* the European item's size in the disc's lettering
                   column (its English sheet's, as buildDisc letters it) */
                const UiMenuTextItem *eu = &ui_menu_text_items[d->rows[k].item];
                const int col = d->lettering >= 0 && d->lettering < UI_LANG_PAL_COUNT ? d->lettering
                                                                                      : UI_LANG_EN;
                bad += !wordFits(it, UI_LANG_EN, where, tr, eu->em[col]);
            }
        }
        memset(texProperty, 0, sizeof(LtProperty) * LT_GAME_PROPERTY_COUNT_MAX);
    }
    ui_set_menu_words_language(-1);
    CHECK(ico_region_select("pal") == 0, "the European disc again");
    printf("menu_text_test: %d translated words in their rows' strips, %d cut or too small; the "
           "smallest %.2f of the European size (%s), the smallest em %.2f texels; %d set in two "
           "lines, %d with narrower letters\n",
           words, bad, s_leastEm, s_leastWord, s_leastTexels, s_broken, s_narrow);
}

/* a table row's strip on the screen (pixels of the 640-pixel line): a
   single sprite's from the item's rectangle against the sprite's, a shared
   strip's from the sprite's place in it */
static void stripOnScreen(const UiMenuTextDiscRow *r, const UiMenuTextItem *it, int *x0, int *x1,
                          int *y0, int *y1)
{
    *x0 = r->sw == 0 ? r->px + (it->u - r->u) : r->px - r->sx;
    *x1 = *x0 + it->w;
    *y0 = r->sw == 0 ? r->py + (it->v - r->v) : r->py - r->sy;
    *y1 = *y0 + it->h;
}

/* the columns of item it's strip with a stroke of the words in force
   (coverage at least UI_MENU_EDGE_INK), as screen pixels from sx: 0 for no
   ink */
static int inkOnScreen(const UiMenuTextItem *it, int sx, int sy, int *x0, int *x1, int *y0, int *y1)
{
    const size_t n = (size_t)it->w * (size_t)it->h;
    uint8_t *cov = malloc(n);
    int lo = it->w, hi = -1, top = it->h, bottom = -1;
    if (cov && ui__menu_strip_raster(it, UI_LANG_EN, cov, it->w, it->h) == 0) {
        for (int y = 0; y < it->h; y++) {
            for (int x = 0; x < it->w; x++) {
                if (cov[(size_t)y * (size_t)it->w + (size_t)x] >= UI_MENU_EDGE_INK) {
                    lo = x < lo ? x : lo;
                    hi = x > hi ? x : hi;
                    top = y < top ? y : top;
                    bottom = y;
                }
            }
        }
    }
    free(cov);
    *x0 = sx + lo;
    *x1 = sx + hi + 1;
    *y0 = sy + top;
    *y1 = sy + bottom + 1;
    return hi >= 0;
}

static const struct {
    int region;
    const MtMark *marks;
    int count;
} kMarks[] = {

#define MT_MARKS(R, a) {R, a, (int)(sizeof(a) / sizeof((a)[0]))}
    MT_MARKS(ICO_REGION_NTSC, kMarks_ntsc),   MT_MARKS(ICO_REGION_AUG6, kMarks_aug6),
    MT_MARKS(ICO_REGION_JUN26, kMarks_jun26), MT_MARKS(ICO_REGION_JPN, kMarks_jpn),
    MT_MARKS(ICO_REGION_KOR, kMarks_kor),     MT_MARKS(ICO_REGION_CN, kMarks_cn),
#undef MT_MARKS
};

/* Every table row's words in its room on the disc's own screen, on the six
   discs in the three translations, the phone check of v0.12.6-rc4 having
   found, on the Japanese, Korean, Asian and USA discs' memory card screens
   in ru-bobttz: the save preview's place name drawn over the panel's stg
   label, the saved screen's two choices one inside the other, the
   overwrite question from edge to edge of its panel and a button picture
   touching its word.  From the tables' numbers and the marks (the boxes
   the rooms were measured against, menu_text_marks.h), without a disc:
     - a mark beside a row (a button picture, an arrow, the stg label): the
       row's strip and its words' ink stay its clearance away from the box;
     - a mark around a row (the panel): the strip and the ink stay its
       clearance (the European panel's margin) inside the box's sides;
     - two rows of one layout on the same lines, each a place of its own
       (their sprites apart), whose words a translation changes: their
       strips do not overlap, nor their words' ink. */
static void testRooms(void)
{
    enum { kMaxRows = 256 };

    static int sx0[kMaxRows], sx1[kMaxRows], ix0[kMaxRows], ix1[kMaxRows], has[kMaxRows];
    static int sy0[kMaxRows], sy1[kMaxRows], iy0[kMaxRows], iy1[kMaxRows];
    int checks = 0, bad = 0;
    for (int n = 0; n < ui_menu_text_disc_count; n++) {
        const UiMenuTextDisc *d = &ui_menu_text_discs[n];
        const IcoRegionInfo *ri = ico_region_info[d->region];
        const MtMark *marks = NULL;
        int markCount = 0;
        for (size_t m = 0; m < sizeof(kMarks) / sizeof(kMarks[0]); m++) {
            if (kMarks[m].region == d->region) {
                marks = kMarks[m].marks;
                markCount = kMarks[m].count;
            }
        }
        CHECK(marks != NULL && markCount > 0 && d->count <= kMaxRows, "%s: its marks (%d)",
              ri->slug, markCount);
        CHECK(ico_region_select(ri->slug) == 0, "the %s disc", ri->slug);
        for (int k = 0; k < d->count; k++) {
            LtProperty *e = &texProperty[d->rows[k].row];
            e->texU = d->rows[k].u;
            e->texV = d->rows[k].v;
            e->texW = d->rows[k].w;
            e->texH = d->rows[k].h;
        }
        /* every mark names a row of the table with a room */
        for (int m = 0; m < markCount; m++) {
            int k = 0;
            while (k < d->count && d->rows[k].row != marks[m].row) {
                k++;
            }
            CHECK(k < d->count && d->rows[k].x1 > d->rows[k].x0 && marks[m].x1 > marks[m].x0 &&
                      marks[m].y1 > marks[m].y0 && marks[m].c >= 0 && marks[m].kind >= 0 &&
                      marks[m].kind <= MT_MARK_OVER,
                  "%s: mark %d of row %d: a row with a room", ri->slug, m, marks[m].row);
        }
        for (int tr = UI_LANG_COMMUNITY_FIRST; tr < UI_LANG_TABLES; tr++) {
            ui_set_menu_words_language(tr);
            for (int k = 0; k < d->count && k < kMaxRows; k++) {
                const UiMenuTextDiscRow *r = &d->rows[k];
                const UiMenuTextItem *it = ui_menu_text_item_of(&texProperty[r->row]);
                has[k] = 0;
                if (!it) {
                    continue;
                }
                stripOnScreen(r, it, &sx0[k], &sx1[k], &sy0[k], &sy1[k]);
                has[k] = 1 + inkOnScreen(it, sx0[k], sy0[k], &ix0[k], &ix1[k], &iy0[k], &iy1[k]);
                CHECK(sx0[k] >= 0 && sx1[k] <= 640 &&
                          (r->x1 == r->x0 || (sx0[k] >= r->x0 && sx1[k] <= r->x1)),
                      "%s row %d: the strip %d..%d on the screen, in its room %d..%d", ri->slug,
                      r->row, sx0[k], sx1[k], r->x0, r->x1);
                CHECK(sy0[k] >= 0 && sy1[k] <= 224 &&
                          (r->x1 == r->x0 || (sy0[k] == r->y0 && sy1[k] == r->y1)),
                      "%s row %d: the strip's rows %d..%d on the screen, its room's %d..%d",
                      ri->slug, r->row, sy0[k], sy1[k], r->y0, r->y1);
            }
            for (int m = 0; m < markCount; m++) {
                const MtMark *mk = &marks[m];
                int k = 0;
                while (k < d->count && d->rows[k].row != mk->row) {
                    k++;
                }
                if (k >= d->count || !has[k]) {
                    continue;
                }
                const char *word =
                    ui_str_in((UiLang)tr, (UiStrId)ui_menu_text_items[d->rows[k].item].str);
                checks++;
                const UiMenuTextDiscRow *r = &d->rows[k];
                if (mk->kind == MT_MARK_OVER) {
                    /* a picture above or below the sprite in the strip's
                       columns: the strip's rows its clearance from it */
                    const int cols = mk->x0 < sx1[k] && mk->x1 > sx0[k];
                    const int ok = !cols || (mk->y1 <= r->py          ? sy0[k] >= mk->y1 + mk->c
                                             : mk->y0 >= r->py + r->h ? sy1[k] <= mk->y0 - mk->c
                                                                      : 0);
                    bad += !ok;
                    CHECK(ok,
                          "%s row %d translation %d: \"%s\" in the rows %d..%d (ink %d..%d), "
                          "not %d clear of the picture at %d..%d, %d..%d",
                          ri->slug, mk->row, tr, word, sy0[k], sy1[k], iy0[k], iy1[k], mk->c,
                          mk->x0, mk->x1, mk->y0, mk->y1);
                } else if (mk->kind == MT_MARK_INSIDE) {
                    /* the rows: the sprite's own, or the panel's less the
                       clearance (pixels of the screen: two a field line) */
                    const int yTop = mk->y0 + (mk->c + 1) / 2, yEnd = mk->y1 - (mk->c + 1) / 2;
                    const int ok =
                        sx0[k] >= mk->x0 + mk->c && sx1[k] <= mk->x1 - mk->c &&
                        (has[k] < 2 || (ix0[k] >= mk->x0 + mk->c && ix1[k] <= mk->x1 - mk->c)) &&
                        (sy0[k] >= r->py || sy0[k] >= yTop) &&
                        (sy1[k] <= r->py + r->h || sy1[k] <= yEnd);
                    bad += !ok;
                    CHECK(ok,
                          "%s row %d translation %d: \"%s\" in the strip %d..%d (ink %d..%d), "
                          "rows %d..%d, not %d inside its panel %d..%d, %d..%d",
                          ri->slug, mk->row, tr, word, sx0[k], sx1[k], ix0[k], ix1[k], sy0[k],
                          sy1[k], mk->c, mk->x0, mk->x1, mk->y0, mk->y1);
                } else {
                    const int clear = sx1[k] <= mk->x0 - mk->c || sx0[k] >= mk->x1 + mk->c;
                    const int inkClear =
                        has[k] < 2 || ix1[k] <= mk->x0 - mk->c || ix0[k] >= mk->x1 + mk->c;
                    bad += !(clear && inkClear);
                    CHECK(clear && inkClear,
                          "%s row %d translation %d: \"%s\" in the strip %d..%d (ink %d..%d), "
                          "not %d clear of the picture at %d..%d",
                          ri->slug, mk->row, tr, word, sx0[k], sx1[k], ix0[k], ix1[k], mk->c,
                          mk->x0, mk->x1);
                }
            }
            for (int a = 0; a < d->count && a < kMaxRows; a++) {
                const UiMenuTextDiscRow *ra = &d->rows[a];
                const int changesA = ra->sw > 0 || ra->x1 > ra->x0;
                for (int b = a + 1; has[a] && changesA && b < d->count && b < kMaxRows; b++) {
                    const UiMenuTextDiscRow *rb = &d->rows[b];
                    if (!has[b] || !(rb->sw > 0 || rb->x1 > rb->x0) || ra->lay != rb->lay) {
                        continue;
                    }
                    /* the same place (the rows that take turns there, the
                       sprites of one shared strip): not side by side nor
                       one over the other */
                    if (ra->px < rb->px + rb->w && rb->px < ra->px + ra->w &&
                        ra->py < rb->py + rb->h && rb->py < ra->py + ra->h) {
                        continue;
                    }
                    if (ra->sw > 0 && rb->sw > 0 && ra->item == rb->item) {
                        continue;
                    }
                    checks++;
                    /* side by side, or one over the other: the strips and
                       the words' ink apart */
                    const int apart = sx1[a] <= sx0[b] || sx1[b] <= sx0[a] || sy1[a] <= sy0[b] ||
                                      sy1[b] <= sy0[a];
                    const int inkApart = has[a] < 2 || has[b] < 2 || ix1[a] <= ix0[b] ||
                                         ix1[b] <= ix0[a] || iy1[a] <= iy0[b] || iy1[b] <= iy0[a];
                    bad += !(apart && inkApart);
                    CHECK(apart && inkApart,
                          "%s rows %d and %d (layout %d) translation %d: \"%s\" in %d..%d (ink "
                          "%d..%d), rows %d..%d, over \"%s\" in %d..%d (ink %d..%d), rows %d..%d",
                          ri->slug, ra->row, rb->row, ra->lay, tr,
                          ui_str_in((UiLang)tr, (UiStrId)ui_menu_text_items[ra->item].str), sx0[a],
                          sx1[a], ix0[a], ix1[a], sy0[a], sy1[a],
                          ui_str_in((UiLang)tr, (UiStrId)ui_menu_text_items[rb->item].str), sx0[b],
                          sx1[b], ix0[b], ix1[b], sy0[b], sy1[b]);
                }
            }
        }
        memset(texProperty, 0, sizeof(LtProperty) * LT_GAME_PROPERTY_COUNT_MAX);
    }
    ui_set_menu_words_language(-1);
    CHECK(ico_region_select("pal") == 0, "the European disc again");
    CHECK(checks > 1000, "%d room checks", checks);
    printf("menu_text_test: %d checks of the rows' rooms on the six discs' screens, %d words "
           "over a neighbour or past a panel's margin\n",
           checks, bad);
}

static void testStrings(void)
{
    for (int i = 0; i < ui_menu_text_item_count; i++) {
        const int id = ui_menu_text_items[i].str;
        CHECK(id > UI_STR_NONE && id < UI_STR_COUNT, "item %d: string id %d", i, id);
        for (int l = 0; l < UI_LANG_COUNT; l++) {
            /* each language's own table, no fallback to English (the
               Japanese table's menu words are the Japanese disc's) */
            const char *const *tables[UI_LANG_COUNT] = {ui_strings_en, ui_strings_fr, ui_strings_de,
                                                        ui_strings_it, ui_strings_es, ui_strings_ja,
                                                        ui_strings_ko, ui_strings_zh};
            const char *s = tables[l][id];
            CHECK(s != NULL && s[0] != '\0', "item %d: string %d missing in language %d", i, id, l);
            uint32_t cp;
            while (s && (cp = ui_utf8_next(&s)) != 0) {
                CHECK(cp == '\n' || (cp != 0xFFFD && ui_font_has_glyph(cp)),
                      "string %d language %d: U+%04X not drawable", id, l, cp);
            }
        }
    }
    CHECK(strcmp(ui_str_in(UI_LANG_EN, UI_STR_MT_NEW_GAME), "New Game") == 0 &&
              strcmp(ui_str_in(UI_LANG_DE, UI_STR_MT_NEW_GAME), "Neues Spiel") == 0,
          "New Game / Neues Spiel");
}

/* ------------------------------------------------------- the disc's rows */

/* texProperty in the PAL boot ELF (port/data/gen/table_desc.c,
   "tex-property": 436 rows of 0x70 bytes); texFileNo, texU, texH, texW and
   texV at 0x58..0x68 (layout_texture.h) */
#define EE_TEX_PROPERTY 0x0030CFF8u
#define EE_ROW_SIZE 0x70u

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* SCES_507.60 from the image's root directory (ISO9660), malloc'd */
static uint8_t *readBootElf(const char *iso, size_t *size)
{
    FILE *f = fopen(iso, "rb");
    if (!f) {
        return NULL;
    }
    uint8_t pvd[2048];
    uint8_t *elf = NULL;
    if (fseek(f, 16L * 2048, SEEK_SET) == 0 && fread(pvd, 1, 2048, f) == 2048 && pvd[0] == 1 &&
        memcmp(pvd + 1, "CD001", 5) == 0) {
        const uint8_t *root = pvd + 156;
        uint32_t lsn = le32(root + 2), len = le32(root + 10);
        uint8_t *dir = malloc(len);
        if (dir && fseek(f, (long)lsn * 2048, SEEK_SET) == 0 && fread(dir, 1, len, f) == len) {
            for (uint32_t o = 0; o < len;) {
                const uint8_t *e = dir + o;
                if (e[0] == 0) {
                    o = (o / 2048 + 1) * 2048;
                    continue;
                }
                if (e[32] >= 11 && memcmp(e + 33, "SCES_507.60", 11) == 0) {
                    uint32_t flsn = le32(e + 2), fsz = le32(e + 10);
                    elf = malloc(fsz);
                    if (elf && (fseek(f, (long)flsn * 2048, SEEK_SET) != 0 ||
                                fread(elf, 1, fsz, f) != fsz)) {
                        free(elf);
                        elf = NULL;
                    }
                    *size = fsz;
                    break;
                }
                o += e[0];
            }
        }
        free(dir);
    }
    fclose(f);
    return elf;
}

/* the file offset of an EE address (the PT_LOAD segment holding it), 0 if none */
static size_t elfOffset(const uint8_t *elf, size_t size, uint32_t addr, uint32_t len)
{
    if (size < 52 || memcmp(elf,
                            "\x7f"
                            "ELF",
                            4) != 0) {
        return 0;
    }
    uint32_t phoff = le32(elf + 28);
    uint32_t phentsize = elf[42] | elf[43] << 8, phnum = elf[44] | elf[45] << 8;
    for (uint32_t i = 0; i < phnum; i++) {
        const uint8_t *ph = elf + phoff + i * phentsize;
        if ((size_t)(ph - elf) + 32 > size || le32(ph) != 1) {
            continue;
        }
        uint32_t off = le32(ph + 4), vaddr = le32(ph + 8), filesz = le32(ph + 16);
        if (addr >= vaddr && addr + len <= vaddr + filesz && off + (addr - vaddr) + len <= size) {
            return off + (addr - vaddr);
        }
    }
    return 0;
}

static void testDiscRows(const char *iso)
{
    size_t size = 0;
    uint8_t *elf = iso ? readBootElf(iso, &size) : NULL;
    if (!elf) {
        printf("menu_text_test: SKIP the disc check: no disc image at %s\n", iso ? iso : "(none)");
        return;
    }
    size_t base = elfOffset(elf, size, EE_TEX_PROPERTY, LT_GAME_PROPERTY_COUNT * EE_ROW_SIZE);
    CHECK(base != 0, "texProperty in the boot ELF");
    if (base) {
        for (int i = 0; i < ui_menu_text_row_count; i++) {
            const UiMenuTextRow *r = &ui_menu_text_rows[i];
            const UiMenuTextItem *it = &ui_menu_text_items[r->item];
            const uint8_t *p = elf + base + (size_t)r->row * EE_ROW_SIZE;
            uint32_t file = le32(p + 0x58), u = le32(p + 0x5C), h = le32(p + 0x60),
                     w = le32(p + 0x64), v = le32(p + 0x68);
            CHECK(u == (uint32_t)it->u && v == (uint32_t)it->v && w == (uint32_t)it->w &&
                      h == (uint32_t)it->h && w > 0 && h > 0,
                  "row %d: the disc's rectangle %u,%u %ux%u, the table's %d,%d %dx%d", r->row, u, v,
                  w, h, it->u, it->v, it->w, it->h);
            /* a text sheet: scei, title, menu_PAL_01..04 (texture-path's 0..5,
               10..29), not buttons (8), exp (9) or a TEX/ sign */
            CHECK(file <= 5 || (file >= 10 && file <= 29), "row %d: texFile %u is a text sheet",
                  r->row, file);
        }
        printf("menu_text_test: %d rows match the disc's texProperty\n", ui_menu_text_row_count);
    }
    free(elf);
}

/* ------------------------------------------------------------- the hook */

typedef struct Walk {
    int n;
    const RdCmd *cmd[256];
    RdStateBlock st[256];
} Walk;

static void collect(void *user, int list, uint32_t index, const RdCmd *c, const RdStateBlock *s)
{
    Walk *w = user;
    (void)index;
    if (list == 11 && c->type == RDC_SCREEN && c->b[0] == RD_PRIM_SPRITES && w->n < 256) {
        w->cmd[w->n] = c;
        w->st[w->n] = *s;
        w->n++;
    }
}

/* a game row from the table's item for row, placed as the PAL row is */
static void setRow(int row, int dispX, int dispY, int dispH, int centerX)
{
    LtProperty *e = &texProperty[row];
    memset(e, 0, sizeof(*e));
    e->word0 = -1;
    e->ownerItem = -1;
    e->up = e->down = e->left = e->right = -1;
    e->rightItem = e->leftItem = e->upItem = e->downItem = -1;
    e->dispX = dispX;
    e->dispY = dispY;
    e->dispH = dispH;
    e->centerX = centerX;
    e->selectable = 1;
    const UiMenuTextItem *it = itemOfRow(row);
    if (it) {
        e->texU = it->u;
        e->texV = it->v;
        e->texW = it->w;
        e->texH = it->h;
    }
}

#define TITLE_LAYOUT 13

/* the title as the PAL tables have it: the copyright line (48, not in the
   table), Continue (49) and New Game (50) */
static void buildTitle(int withCopyright)
{
    memset(texLayout, 0, sizeof(texLayout));
    setRow(48, 0, 195, 40, 1);
    texProperty[48].texU = 0;
    texProperty[48].texV = 205;
    texProperty[48].texW = 512;
    texProperty[48].texH = 20;
    setRow(49, 0, 135, 40, 1);
    setRow(50, 0, 165, 40, 1);
    texProperty[49].downItem = 50;
    texProperty[50].upItem = 49;
    LtProp *l = &texLayout[TITLE_LAYOUT];
    l->first = withCopyright ? 48 : 50;
    l->last = 51;
    l->defaultItem = l->curItem = 50;
    l->link = -1;
    current_layout_id = TITLE_LAYOUT;
}

static void layoutFrame(void)
{
    dl_SetDLPriority(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
    exec_layout_texture();
    dl_Swap();
}

/* a port row (layout_ext.c) with label text at (dispX, dispY) in a dispW x
   dispH box (centred when centerX), selectable */
static int addPortRow(const char *text, int dispX, int dispY, int dispW, int dispH, int centerX,
                      int align)
{
    LtProperty pr;
    memset(&pr, 0, sizeof(pr));
    pr.word0 = -1;
    pr.ownerItem = -1;
    pr.up = pr.down = pr.left = pr.right = -1;
    pr.rightItem = pr.leftItem = pr.upItem = pr.downItem = -1;
    pr.dispX = dispX;
    pr.dispY = dispY;
    pr.dispW = dispW;
    pr.dispH = dispH;
    pr.centerX = centerX;
    pr.selectable = 1;
    LtExtText t = {0, text, UI_MENU_TEXT_SIZE, align};
    return lt_ext_add_property(&pr, &t);
}

/* rows first..last (port indices) as a layout without a cursor, linked
   after the title layout so the title draws them */
static void linkPortRows(int first, int last)
{
    LtProp pl;
    memset(&pl, 0, sizeof(pl));
    pl.first = first;
    pl.last = last + 1;
    pl.defaultItem = pl.curItem = -1;
    pl.link = -1;
    texLayout[TITLE_LAYOUT].link = lt_ext_add_layout(&pl);
}

/* the title's game rows and, below New Game, two port rows on the title's
   pitch (as settings.c placeTitle adds Settings and Quit to desktop) */
static void buildTitleWithPortRows(int withCopyright)
{
    lt_ext_reset();
    buildTitle(withCopyright);
    const int a = addPortRow("Settings", 0, 185, 0, 40, 1, UI_ALIGN_CENTER);
    const int b = addPortRow("Quit to desktop", 0, 205, 0, 40, 1, UI_ALIGN_CENTER);
    linkPortRows(a, b);
}

/* the sheet strips and the texture sprites of list 11, the backdrop left
   out: a strip is a sprite batch from a menu text page (menu_font.h), a
   texture row one sprite (two vertices) from anything else.  (The stubbed
   tex_TransTexture sends no TEX0, so a texture sprite may record whatever
   texture came before it.)  cols: the strips' vertex colours, in order */
static void countSprites(int *strips, int *texture, uint8_t cols[][4], int maxCols)
{
    const RdFrame *f = rd__last_frame();
    Walk *w = calloc(1, sizeof(Walk));
    RdStateBlock s = f->startState;
    rd__walk(f, 0, &s, collect, w);
    *strips = *texture = 0;
    for (int i = 0; i < w->n; i++) {
        const int page = w->st[i].ds.texEnabled && ui_menu_font_is_page(w->st[i].tex);
        if (page && w->cmd[i]->u[1] == 2) {
            if (cols && *strips < maxCols) {
                const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + w->cmd[i]->u[0]);
                memcpy(cols[*strips], v[1].rgba, 4);
            }
            (*strips)++;
        } else if (!page && w->cmd[i]->u[1] == 2 && w->cmd[i]->b[1] != RD_SPACE_FULLFRAME) {
            (*texture)++;
        }
    }
    free(w);
}

/* ------------------------------------------------------ scaled strips */

typedef struct StripQuad {
    int32_t x0, y0, x1, y1; /* GS 12.4 */
    float du, dv;           /* the UV's span, texels */
} StripQuad;

/* the last frame's strip sprites, in order */
static int stripQuads(StripQuad *q, int max)
{
    const RdFrame *f = rd__last_frame();
    Walk *w = calloc(1, sizeof(Walk));
    RdStateBlock st = f->startState;
    rd__walk(f, 0, &st, collect, w);
    int n = 0;
    for (int i = 0; i < w->n && n < max; i++) {
        if (w->st[i].ds.texEnabled && ui_menu_font_is_page(w->st[i].tex) && w->cmd[i]->u[1] == 2) {
            const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + w->cmd[i]->u[0]);
            q[n].x0 = v[0].x;
            q[n].y0 = v[0].y;
            q[n].x1 = v[1].x;
            q[n].y1 = v[1].y;
            q[n].du = (v[1].s - v[0].s) / 16.0f;
            q[n].dv = (v[1].t - v[0].t) / 16.0f;
            n++;
        }
    }
    free(w);
    return n;
}

/* The strips at the scene's scale: forced to 2, the title's game rows and
   port rows are strips of twice the texels across and down, drawn with the
   same quads, their UVs spanning twice the texels; back at the scene's own
   scale (1 here) the strips are the 1x ones again */
static void testScaledStrips(void)
{
    enum { MAXQ = 16 };

    StripQuad a[MAXQ], b[MAXQ];
    buildTitleWithPortRows(1);
    ui__menu_force_scale(1);
    layoutFrame();
    const int na = stripQuads(a, MAXQ);
    UiMenuStrip one;
    const int drawn1 = ui_menu_font_last_strip(&one);
    ui__menu_force_scale(2);
    layoutFrame();
    const int nb = stripQuads(b, MAXQ);
    UiMenuStrip last;
    const int drawn = ui_menu_font_last_strip(&last);
    int same = 0, doubled = 0;
    for (int i = 0; i < na && i < nb; i++) {
        same +=
            a[i].x0 == b[i].x0 && a[i].y0 == b[i].y0 && a[i].x1 == b[i].x1 && a[i].y1 == b[i].y1;
        doubled +=
            fabsf(b[i].du - 2.0f * a[i].du) < 1e-3f && fabsf(b[i].dv - 2.0f * a[i].dv) < 1e-3f;
    }
    printf("menu_text_test: scale 2: %d strips (%d at 1x), %d with the 1x quad, %d with twice the "
           "texels; the last %d x %d at scale %d\n",
           nb, na, same, doubled, last.w, last.h, last.scale);
    CHECK(na == 4 && nb == na && same == na && doubled == na,
          "scale 2: %d strips (%d at 1x), %d quads the 1x ones, %d UVs twice the 1x ones", nb, na,
          same, doubled);
    CHECK(drawn && drawn1 && one.scale == 1 && last.scale == 2 && last.w == 2 * one.w &&
              last.h == 2 * one.h,
          "scale 2: the last strip %d x %d at scale %d (%d x %d at 1)", last.w, last.h, last.scale,
          one.w, one.h);
    ui__menu_force_scale(0);
    layoutFrame();
    CHECK(ui_menu_font_last_strip(&last) && last.scale == 1 && last.w == one.w && last.h == one.h,
          "back at 1x: %d x %d at scale %d", last.w, last.h, last.scale);
    lt_ext_reset();
}

/* -------------------------------------------------------- no deferral */

typedef struct TextWalk {
    int items, ops, tagged, atlas;
} TextWalk;

static void textWalk(void *user, int list, uint32_t index, const RdCmd *c, const RdStateBlock *s)
{
    TextWalk *w = user;
    (void)index;
    if (list != 11) {
        return;
    }
    if (c->type == RDC_OVERLAY_TEXT && c->b[0] == RD_OTEXT_ITEM) {
        w->items++;
    } else if (c->type == RDC_OVERLAY_TEXT && c->b[0] == RD_OTEXT_OP) {
        w->ops++;
    } else if (c->type == RDC_SCREEN) {
        w->tagged += c->b[3] == RD_SCREEN_TEXT_QUADS;
        for (int px = 1; px < 64; px++) {
            for (int pg = 0; pg < 4; pg++) {
                const uint32_t t = ui_font_page_tex(px, pg);
                w->atlas += s->ds.texEnabled && t != 0 && t == s->tex;
            }
        }
    }
}

static void walkText(TextWalk *w)
{
    memset(w, 0, sizeof(*w));
    const RdFrame *f = rd__last_frame();
    RdStateBlock s = f->startState;
    rd__walk(f, f->keep, &s, textWalk, w);
}

/* the layout frame with a fade after it in list 11, as gsb_PostEffect
   appends it */
static void layoutFrameWithFade(int fade)
{
    dl_SetDLPriority(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
    exec_layout_texture();
    dl_SetDLPriority(11);
    RdPostParams pp;
    memset(&pp, 0, sizeof(pp));
    pp.rgba[3] = (uint8_t)fade;
    rd_post(RD_POST_FADE, &pp);
    dl_Swap();
}

/* Everything the layout draws is in the scene list at 1x in every preset:
   under the Enhanced preset at 1920 x 1080 the title with its port rows
   records no RDC_OVERLAY_TEXT item or op, no glyph quads tagged for a
   present to skip and no Arimo atlas draw: the port rows and the game's
   menu words are sheet strips (four), the copyright line its texture */
static void testNoDeferral(void)
{
    const RdSettings saved = g_rd.settings;
    g_rd.settings.preset = RD_PRESET_ENHANCED;
    g_rd.settings.outputWidth = 1920;
    g_rd.settings.outputHeight = 1080;
    ui_set_scale(ui_scale_for(1, 1080));
    buildTitleWithPortRows(1);
    layoutFrameWithFade(0x40);
    TextWalk w;
    walkText(&w);
    int strips = 0, texture = 0;
    countSprites(&strips, &texture, NULL, 0);
    CHECK(w.items == 0 && w.ops == 0 && w.tagged == 0 && w.atlas == 0,
          "Enhanced: %d text items, %d ops, %d tagged batches, %d atlas draws (0, 0, 0, 0)",
          w.items, w.ops, w.tagged, w.atlas);
    CHECK(strips == 4 && texture == 1,
          "Enhanced: %d strips, %d texture sprites (4: two port rows, Continue, New Game; 1: the "
          "copyright line)",
          strips, texture);
    printf("menu_text_test: no deferral: Enhanced 1080p records %d strips, %d texture sprite, "
           "%d text items\n",
           strips, texture, w.items);
    ui_set_scale(1.0f);
    g_rd.settings = saved;
}

/* ------------------------------------------------- the save figures */

/* the strings visitor reaches the menu words; the subtitles are not port
   strings (the game draws them as its pictures) */
static int s_visits, s_visitSub;

static void visit(UiLang lang, const char *s, void *user)
{
    (void)user;
    s_visits++;
    s_visitSub += lang == UI_LANG_IT && strcmp(s, "Prendi la spada") == 0;
}

/* the save screens' values: a play-time digit (row 76, plain ink), an
   empty file's slot number (52, grey) and a used file's (62, dark), all in
   the menu text table, are sheet strips on the plain pages (no rim), in
   their inks' colours (the row's 0x7F: grey 151 / 255 of it, dark black,
   plain as it is), their textures still transferred */
static void testDigits(void)
{
    lt_ext_reset();
    memset(texLayout, 0, sizeof(texLayout));
    setRow(52, 210, 70, 30, 0);
    setRow(62, 210, 90, 30, 0);
    setRow(76, 240, 160, 30, 0);
    for (int r = 52; r <= 76; r += 1) {
        texProperty[r].selectable = 0;
    }
    LtProp *l = &texLayout[TITLE_LAYOUT];
    l->first = 52;
    l->last = 77;
    l->defaultItem = l->curItem = -1;
    l->link = -1;
    for (int r = 53; r < 76; r++) {
        if (r != 62) {
            texProperty[r].masked = 1;
        }
    }
    for (int r = 52; r < 77; r++) {
        texProperty[r].defaultMask = texProperty[r].masked; /* kept by a layout switch */
    }
    current_layout_id = TITLE_LAYOUT;
    s_texTransfers = 0;
    layoutFrame();
    int strips = 0, texture = 0;
    uint8_t cols[3][4];
    memset(cols, 0, sizeof(cols));
    countSprites(&strips, &texture, cols, 3);
    UiMenuStrip last;
    CHECK(itemOfRow(52) && itemOfRow(62) && itemOfRow(76), "the three rows are in the table");
    CHECK(strips == 3 && texture == 0 && s_texTransfers == 3,
          "three digit rows: %d strips, %d texture sprites, %d transfers (3, 0, 3)", strips,
          texture, s_texTransfers);
    CHECK(ui_menu_font_last_strip(&last) && last.cls == 2 && last.w == 20 && last.h == 15,
          "the digits on the plain pages, a strip the tile's 20 x 15 (%d, %d x %d)", last.cls,
          last.w, last.h);
    CHECK(cols[0][0] == 75 && cols[1][0] == 0 && cols[2][0] == 0x7F,
          "the inks' colours: grey %u, dark %u, plain %u (75, 0, 127)", cols[0][0], cols[1][0],
          cols[2][0]);
    for (int r = 52; r < 77; r++) {
        texProperty[r].masked = texProperty[r].defaultMask = 0;
    }
    printf("menu_text_test: digits: %d strips, %d texture sprites\n", strips, texture);
}

/* ------------------------------------------- a string that changes every tick */

/* the Models viewer's list (port/game/model_viewer.c): eight names, the
   animation row and the frame counter, a new string every frame */
static const char *const kListRows[8] = {
    "GIRL STAND",
    "GIRL WALK",
    "GIRL RUN",
    "GIRL YORO_F",
    "GIRL HINT_POINT",
    "GIRL NO_WALK",
    "Animation: GIRL STAND",
    "Model: Yorda",
};
static const char *const kScrolledRows[4] = {
    "GIRL JUMP",
    "GIRL SIT",
    "GIRL CALL",
    "GIRL FALL",
};

/* the counter's and the first row's strips in the last streamFrame (zero
   when it drew none) */
static UiMenuStrip s_counterStrip, s_firstRowStrip;
/* the size of rows 0 to 3 in streamFrame (testStaleRowReturns sets another,
   so they make shelves of their own) */
static float s_upperRowSize = UI_MENU_TEXT_SIZE;

/* one rd frame (rd_frame_number advances at its end): the counter, then
   the rows in order; *last the strip of the last row drawn */
static void streamFrame(int frame, int frames, const char *const rows[8], UiMenuStrip *last)
{
    static const uint8_t col[4] = {0x80, 0x80, 0x80, 0x80};
    char counter[32];
    snprintf(counter, sizeof(counter), "Frame %d / %d", frame, frames);
    rd_discard_frame(); /* the one dl_Clear opened (layoutFrame) */
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
    rd_select_list(11);
    ui_draw_menu_text(380.0f, 400.0f, UI_MENU_TEXT_SIZE, col, counter, UI_ALIGN_LEFT, UI_INK_LIGHT,
                      NULL);
    if (!ui_menu_font_last_strip(&s_counterStrip)) {
        memset(&s_counterStrip, 0, sizeof(s_counterStrip));
    }
    for (int r = 0; r < 8; r++) {
        ui_draw_menu_text(60.0f, 40.0f + 36.0f * (float)r,
                          r < 4 ? s_upperRowSize : UI_MENU_TEXT_SIZE, col, rows[r], UI_ALIGN_LEFT,
                          UI_INK_LIGHT, NULL);
        if (r == 0 && !ui_menu_font_last_strip(&s_firstRowStrip)) {
            memset(&s_firstRowStrip, 0, sizeof(s_firstRowStrip));
        }
    }
    if (last && !ui_menu_font_last_strip(last)) {
        memset(last, 0, sizeof(*last));
    }
    rd_end_frame(0);
}

/* the light pages of a scale's size (menu_font.c pageW / pageH) */
static int lightPagesOf(int sc)
{
    const int pw = sc > 1 ? 1024 * sc : 1024, ph = sc > 1 ? 1024 * sc / 4 : 1024;
    int n = 0;
    for (int p = 0; p < 8; p++) {
        int w = 0, h = 0;
        n += ui_menu_font_page(0, p, &w, &h) != NULL && w == pw && h == ph;
    }
    return n;
}

static int sameCell(const UiMenuStrip *a, const UiMenuStrip *b)
{
    return a->cls == b->cls && a->page == b->page && a->x == b->x && a->y == b->y &&
           a->tex == b->tex && a->w == b->w && a->h == b->h && a->scale == b->scale;
}

/* Above 1x: whether the texture's texels (rd's copy, what the next replay
   uploads) equal the page's coverage and rim over strip s and the sheet
   texel round it, the texels its quad's bilinear read takes (a reclaimed
   band is cleared on the CPU side only; placeCoverage uploads that
   border with a new strip) */
static int stripTexelsMatch(const UiMenuStrip *s)
{
    int pw = 0, ph = 0;
    const uint8_t *cov = ui_menu_font_page(s->cls, s->page, &pw, &ph);
    const RdTexRec *t = rd__tex_rec(s->tex);
    if (!cov || !t || !t->pixels || t->w != (uint32_t)pw || t->h != (uint32_t)(2 * ph)) {
        return 0;
    }
    const int sc = s->scale, x0 = s->x - sc, y0 = s->y - sc, w = s->w + 2 * sc;
    for (int plane = 0; plane < 2; plane++) {
        for (int r = y0; r < s->y + s->h + sc; r++) {
            const size_t at = (size_t)(plane * ph + r) * (size_t)pw + (size_t)x0;
            if (memcmp(t->pixels + at, cov + at, (size_t)w) != 0) {
                return 0;
            }
        }
    }
    return 1;
}

/* Issue 136: the viewer's "Frame N / M" is a new strip every frame.  Over
   600 frames at scale sc the stale counter shelves are emptied and their
   bands reused: no word is drawn with the plain font, the steady rows keep
   their cells (the last row's the same in frame 0 and 599), no second page
   of the scale is opened and the strips cached grow by fewer than maxStrips
   over the run (one page's worth: about 35 counters at 3x, 180 at 1x; 600
   without the reclaim) */
static void testCounterStream(int sc, int maxStrips)
{
    enum { FRAMES = 600 };

    ui__menu_force_scale(sc);
    const int pagesBefore = lightPagesOf(sc);
    const int fb0 = ui_menu_font_fallbacks(), rc0 = ui_menu_font_shelf_reclaims();
    const int strips0 = ui_menu_font_strip_count();
    UiMenuStrip first, last;
    memset(&first, 0, sizeof(first));
    memset(&last, 0, sizeof(last));
    int most = 0, badTexels = 0, reclaimFrames = 0;
    uint64_t mostReclaimUpload = 0, pageTexels = 0;
    for (int f = 0; f < FRAMES; f++) {
        /* above 1x, the rectangle rd would upload for the frame: the
           page's texture marked clean before it (record-only rd uploads
           nothing itself) */
        RdTexRec *t = sc > 1 && s_counterStrip.tex ? rd__tex_rec(s_counterStrip.tex) : NULL;
        const int rcBefore = ui_menu_font_shelf_reclaims();
        if (t) {
            t->dirty = 0;
        }
        streamFrame(f, FRAMES, kListRows, f == 0 ? &first : f == FRAMES - 1 ? &last : NULL);
        const int n = ui_menu_font_strip_count();
        most = n > most ? n : most;
        if (sc > 1 && s_counterStrip.tex) {
            badTexels += !stripTexelsMatch(&s_counterStrip);
            if (t && t == rd__tex_rec(s_counterStrip.tex) &&
                ui_menu_font_shelf_reclaims() > rcBefore) {
                const uint64_t a = t->dirty ? (uint64_t)(t->dirtyX1 - t->dirtyX0) *
                                                  (uint64_t)(t->dirtyY1 - t->dirtyY0)
                                            : 0;
                mostReclaimUpload = a > mostReclaimUpload ? a : mostReclaimUpload;
                pageTexels = (uint64_t)t->w * (uint64_t)t->h;
                reclaimFrames++;
            }
        }
    }
    if (sc > 1) {
        /* the counter's strip reaches the texture with its border on every
           frame, and a frame that empties shelves uploads no more than the
           new strips' rectangles: well under half the texture (the band's
           whole rows, coverage and rim, were most of it) */
        CHECK(badTexels == 0,
              "counter stream at %dx: %d frames whose counter's texels differ "
              "from the coverage",
              sc, badTexels);
        CHECK(reclaimFrames > 0 && mostReclaimUpload * 4 < pageTexels,
              "counter stream at %dx: %d reclaim frames, the largest upload %llu of %llu texels",
              sc, reclaimFrames, (unsigned long long)mostReclaimUpload,
              (unsigned long long)pageTexels);
        printf("menu_text_test: counter stream at %dx: the largest upload on a reclaim frame %llu "
               "of the texture's %llu texels\n",
               sc, (unsigned long long)mostReclaimUpload, (unsigned long long)pageTexels);
    }
    const int fallbacks = ui_menu_font_fallbacks() - fb0;
    const int reclaims = ui_menu_font_shelf_reclaims() - rc0;
    const int pages = lightPagesOf(sc);
    printf("menu_text_test: counter stream at %dx: %d frames, %d shelves reclaimed, %d words "
           "plain, %d light pages (%d before), at most %d strips (%d before, %d at the end)\n",
           sc, FRAMES, reclaims, fallbacks, pages, pagesBefore, most, strips0,
           ui_menu_font_strip_count());
    CHECK(fallbacks == 0, "counter stream at %dx: %d words drawn with the plain font", sc,
          fallbacks);
    CHECK(reclaims > 0, "counter stream at %dx: no shelf reclaimed", sc);
    CHECK(pages <= (pagesBefore > 0 ? pagesBefore : 1),
          "counter stream at %dx: %d light pages of the scale (%d before)", sc, pages, pagesBefore);
    CHECK(first.scale == sc && sameCell(&first, &last),
          "counter stream at %dx: the steady row moved: page %d (%d, %d) tex %u in frame 0, "
          "page %d (%d, %d) tex %u in frame %d",
          sc, first.page, first.x, first.y, first.tex, last.page, last.x, last.y, last.tex,
          FRAMES - 1);
    CHECK(most - strips0 < maxStrips,
          "counter stream at %dx: %d strips cached, %d before (fewer than %d more)", sc, most,
          strips0, maxStrips);
    ui__menu_force_scale(0);
}

/* --------------------------------------------------- a counter in pieces */

/* the last frame's menu text sprites, in order: their corners (GS 12.4),
   texels and texture */
typedef struct TextQuad {
    int32_t x0, y0, x1, y1;
    float u0, v0, u1, v1;
    uint32_t tex;
} TextQuad;

static int textQuads(TextQuad *q, int max)
{
    const RdFrame *f = rd__last_frame();
    Walk *w = calloc(1, sizeof(Walk));
    RdStateBlock st = f->startState;
    rd__walk(f, 0, &st, collect, w);
    int n = 0;
    for (int i = 0; i < w->n; i++) {
        if (!w->st[i].ds.texEnabled || !ui_menu_font_is_page(w->st[i].tex)) {
            continue;
        }
        const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + w->cmd[i]->u[0]);
        for (uint32_t k = 0; k + 1 < w->cmd[i]->u[1] && n < max; k += 2) {
            q[n++] =
                (TextQuad){v[k].x,         v[k].y,         v[k + 1].x,         v[k + 1].y,
                           v[k].s / 16.0f, v[k].t / 16.0f, v[k + 1].s / 16.0f, v[k + 1].t / 16.0f,
                           w->st[i].tex};
        }
    }
    free(w);
    return n;
}

/* one rd frame with text at (x, 200): whole, as a counter, or both */
enum { DRAW_WHOLE = 1, DRAW_COUNTER = 2 };

static void counterFrame(const char *text, float x, float size, unsigned flags, int rim, int what)
{
    static const uint8_t col[4] = {0x80, 0x80, 0x80, 0x80};
    rd_discard_frame();
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
    rd_select_list(11);
    if (what & DRAW_WHOLE) {
        ui_draw_menu_text_rim(x, 200.0f, size, col, text, flags, UI_INK_LIGHT, NULL, rim);
    }
    if (what & DRAW_COUNTER) {
        ui_draw_menu_text_rim(x, 200.0f, size, col, text, flags | UI_COUNTER, UI_INK_LIGHT, NULL,
                              rim);
    }
    rd_end_frame(0);
}

enum { RIM_BYTES = 1024 * 1024 }; /* a 1x page's */

/* the texture's rim over columns x0 .. x1 and rows y0 .. y1, sheet texels:
   its lower half above 1x, made from the coverage at 1x (into rim) */
static const uint8_t *rimPlane(const RdTexRec *t, int sc, int x0, int y0, int x1, int y1,
                               uint8_t *rim)
{
    if (sc > 1) {
        return t->pixels + (size_t)t->w * (size_t)(t->h / 2);
    }
    if (t->w * t->h > RIM_BYTES) {
        return NULL;
    }
    rd_sheet_rim(t->pixels, t->w, t->h, 1, x0, y0, x1 - x0, y1 - y0, rim);
    return rim;
}

/* The finished texels (what the sheet shader makes of the page: grey and
   alpha) that a pixel of slice q can read, against those of the whole
   strip w (first: its rim is made, for the slices after it too); how many
   differ, all of them when the two do not line up */
static int sliceDiffers(const TextQuad *w, const TextQuad *q, int sc, int first)
{
    const RdTexRec *tw = rd__tex_rec(w->tex), *tq = rd__tex_rec(q->tex);
    const int cols = (int)(w->u1 - w->u0), rows = (int)(w->v1 - w->v0);
    if (!tw || !tq || !tw->pixels || !tq->pixels || q->y0 != w->y0 || q->y1 != w->y1 ||
        (int)(q->v1 - q->v0) != rows) {
        return cols * rows;
    }
    /* the slice's page column of the whole strip's column 0 */
    const double per = (double)cols / (double)(w->x1 - w->x0);
    const double at = (double)q->u0 - (double)(q->x0 - w->x0) * per;
    const int base = (int)lround(at);
    if (fabs(at - (double)base) > 0.01 ||
        fabs((double)q->u1 - (double)(q->x1 - w->x0) * per - at) > 0.01) {
        return cols * rows;
    }
    /* a bilinear read takes the texels half a texel round the sample */
    int c0 = (int)floor((double)(q->x0 - w->x0) * per - 0.5);
    int c1 = (int)floor((double)(q->x1 - w->x0) * per - 0.5) + 2;
    c0 = c0 < 0 ? 0 : c0;
    c1 = c1 > cols ? cols : c1;
    const int wx = (int)w->u0, wy = (int)w->v0, qy = (int)q->v0;
    static uint8_t rimQ[RIM_BYTES], rimW[RIM_BYTES];
    const uint8_t *rq = rimPlane(tq, sc, base + c0, qy, base + c1, qy + rows, rimQ);
    const uint8_t *rw =
        sc > 1 || first ? rimPlane(tw, sc, wx, wy, wx + cols, wy + rows, rimW) : rimW;
    if (!rq || !rw) {
        return cols * rows;
    }
    const RdSheetStyle st = {tw->sheet[0] != 0, tw->sheet[1], tw->sheet[2], 1, tw->sheet[0], 1};
    int bad = 0;
    for (int y = 0; y < rows; y++) {
        const size_t lw = (size_t)(wy + y) * tw->w + (size_t)wx;
        const size_t lq = (size_t)(qy + y) * tq->w + (size_t)base;
        for (int c = c0; c < c1; c++) {
            const uint8_t cw = tw->pixels[lw + (size_t)c], cq = tq->pixels[lq + (size_t)c];
            const uint8_t mw = rw[lw + (size_t)c], mq = rq[lq + (size_t)c];
            const int sameGrain = (((wx + c) / sc) & 3) == (((base + c) / sc) & 3) &&
                                  (((wy + y) / sc) & 3) == (((qy + y) / sc) & 3);
            if (!sameGrain) {
                bad++;
                continue;
            }
            if (cw == cq && mw == mq) {
                continue;
            }
            /* 1x: the texel from both; above it the rim counts by its own
               level and the letters by their own coverage */
            const int X = (wx + c) / sc, Y = (wy + y) / sc;
            uint8_t gw, aw, gq, aq;
            sheetref_texel_cr(sc == 1 ? cw : 0, mw, X, Y, &st, NULL, &gw, &aw);
            sheetref_texel_cr(sc == 1 ? cq : 0, mq, X, Y, &st, NULL, &gq, &aq);
            bad += (sc > 1 && cw != cq) || gw != gq || aw != aq;
        }
    }
    return bad;
}

/* text whole and as a counter in one frame: the counter's slices cover the
   whole quad without a gap or an overlap and show its texels; 1 when so */
static int samePicture(const char *text, float x, float size, unsigned flags, int rim, int sc,
                       int minSlices)
{
    TextQuad q[128];
    ui__menu_force_scale(sc);
    counterFrame(text, x, size, flags, rim, DRAW_WHOLE | DRAW_COUNTER);
    ui__menu_force_scale(0);
    const int n = textQuads(q, 128);
    int bad = 0;
    int64_t covered = 0;
    for (int i = 1; i < n; i++) {
        covered += q[i].x1 - q[i].x0;
        bad += sliceDiffers(&q[0], &q[i], sc, i == 1);
        for (int k = 1; k < i; k++) {
            bad += q[k].x0 < q[i].x1 && q[i].x0 < q[k].x1;
        }
    }
    const int ok = n - 1 >= minSlices && covered == q[0].x1 - q[0].x0 && bad == 0;
    CHECK(ok,
          "a counter in pieces: \"%s\" at size %.1f, %dx: %d slices (%d at least) over %d of %d, "
          "%d texels not the whole strip's",
          text, (double)size, sc, n - 1, minSlices, (int)covered, n ? q[0].x1 - q[0].x0 : 0, bad);
    return ok;
}

/* the frames after which no page of another scale is still named */
static void idleFrames(void)
{
    for (int f = 0; f < 4; f++) {
        counterFrame("", 0.0f, 19.0f, 0, UI_RIM_FULL, 0);
    }
}

/* every three digits side by side: a sequence of 1002 that holds each
   three once (the greedy de Bruijn one); how many it holds */
static int digitThrees(char seq[1003])
{
    uint8_t used[1000] = {0};
    int threes = 0;
    memset(seq, 0, 1003);
    seq[0] = seq[1] = '0';
    for (int n = 2; n < 1002; n++) {
        const int pre = ((seq[n - 2] - '0') * 10 + seq[n - 1] - '0') * 10;
        int d = 9;
        while (d > 0 && used[pre + d]) {
            d--;
        }
        used[pre + d] = 1;
        seq[n] = (char)('0' + d);
    }
    for (int v = 0; v < 1000; v++) {
        threes += used[v];
    }
    return threes;
}

static void testCounterPicture(void)
{
    static const float kSizes[] = {UI_MENU_TEXT_SIZE, 19.0f, 18.0f, 15.7f};
    int drawn = 0, wrong = 0;
    char seq[1003];
    const int threes = digitThrees(seq);
    CHECK(threes == 1000, "the sequence of digits holds %d of 1000 threes", threes);
    for (int sc = 1; sc <= ICO_SHEET_SCALE_MAX; sc++) {
        idleFrames();
        /* above 1x the menus' and the viewer's sizes, for the time */
        for (unsigned z = 0; z < (sc > 1 ? 2 : sizeof(kSizes) / sizeof(kSizes[0])) && wrong < 8;
             z++) {
            for (int at = 0; at + 2 < 1002 && wrong < 8; at += 38) {
                char text[41];
                snprintf(text, sizeof(text), "%.40s", seq + at);
                wrong += !samePicture(text, 10.0f, kSizes[z], UI_ALIGN_LEFT | UI_VALIGN_MIDDLE,
                                      UI_RIM_FULL, sc, 3);
                drawn++;
            }
            for (int v = 0; v < 1000 && wrong < 8; v += 37) {
                char text[32];
                snprintf(text, sizeof(text), "Frame %d / 1000", v);
                wrong += !samePicture(text, 100.0f, kSizes[z], UI_ALIGN_LEFT | UI_VALIGN_MIDDLE,
                                      UI_RIM_FULL, sc, 3);
                drawn++;
            }
        }
    }
    /* the callers' texts, their alignments, the sheets' geometries, the
       start-up screen's lettering */
    static const char *const kText[] = {
        "Frame 0 / 7",
        "Frame 11 / 119",
        "01:23:45",
        "9:59",
        "144 fps",
        "Exporting textures: 1041 of 4567",
        "Backing up: 9 of 11 files",
        "Field of view 45\xC2\xB0",
        "7",
        "\xD0\x9A\xD0\xB0\xD0\xB4\xD1\x80 12 / 80",
        "\xE3\x83\x95\xE3\x83\xAC\xE3\x83\xBC\xE3\x83\xA0 12 / 80",
    };
    static const unsigned kAlign[] = {UI_ALIGN_LEFT, UI_ALIGN_CENTER, UI_ALIGN_RIGHT};
    static const int kSheet[] = {UI_LANG_EN, UI_SHEET_JA, UI_SHEET_KO, UI_SHEET_ZH};
    for (int sc = 1; sc <= ICO_SHEET_SCALE_MAX; sc++) {
        idleFrames();
        for (unsigned l = 0; l < sizeof(kSheet) / sizeof(kSheet[0]); l++) {
            ui_set_sheet_language(kSheet[l]);
            for (unsigned i = 0; i < sizeof(kText) / sizeof(kText[0]) && wrong < 8; i++) {
                /* each alignment in turn */
                wrong += !samePicture(kText[i], 300.3f, 18.0f,
                                      kAlign[(i + l + (unsigned)sc) % 3] | UI_VALIGN_TOP,
                                      sc & 1 ? UI_RIM_FULL : UI_RIM_WHITE, sc, 1);
                drawn++;
            }
        }
    }
    ui_set_sheet_language(UI_LANG_EN);
    printf("menu_text_test: a counter in pieces: %d texts, %d not the whole strip's picture\n",
           drawn, wrong);
}

/* Pieces that share a hash are told apart by their letters and texels: with
   every hash the same the pictures are still the whole strips' */
static void testCounterHashShared(void)
{
    static const char *const kText[] = {"Frame 12 / 345", "Frame 67 / 890", "01:23:45",
                                        "Frame 12 / 345", "\xD0\x9A 12 / 80"};
    int wrong = 0;
    for (int sc = 1; sc <= 2; sc++) {
        idleFrames();
        ui__menu_font_piece_hash_bits(0);
        for (unsigned i = 0; i < sizeof(kText) / sizeof(kText[0]); i++) {
            wrong += !samePicture(kText[i], 100.0f, 19.0f, UI_ALIGN_LEFT | UI_VALIGN_MIDDLE,
                                  UI_RIM_FULL, sc, 3);
        }
    }
    ui__menu_font_piece_hash_bits(64);
    printf("menu_text_test: pieces that share a hash: %d pictures wrong\n", wrong);
}

/* the coverage of strip u's cell on its page now (w x h bytes into out,
   at most cap); 0 when the page is gone or the cell does not fit */
static int cellCoverage(const UiMenuStrip *u, uint8_t *out, size_t cap)
{
    int pw = 0, ph = 0;
    const uint8_t *cov = ui_menu_font_page(u->cls, u->page, &pw, &ph);
    if (!cov || u->w <= 0 || u->h <= 0 || u->x + u->w > pw || u->y + u->h > ph ||
        (size_t)u->w * (size_t)u->h > cap) {
        return 0;
    }
    for (int r = 0; r < u->h; r++) {
        memcpy(out + (size_t)r * (size_t)u->w, cov + (size_t)(u->y + r) * (size_t)pw + (size_t)u->x,
               (size_t)u->w);
    }
    return 1;
}

/* the sheets' geometries: the menus' words of the five, and the Japanese
   sheet's title rows */
static const struct {
    const char *name;
    int sheet, title;
} kGeometry[] = {
    {"European", UI_LANG_EN, 0}, {"Japanese", UI_SHEET_JA, 0}, {"Japanese title", UI_SHEET_JA, 1},
    {"Korean", UI_SHEET_KO, 0},  {"Chinese", UI_SHEET_ZH, 0},
};

enum { GEOMETRIES = sizeof(kGeometry) / sizeof(kGeometry[0]) };

/* the textures of the menu text pages now; none marked changed */
static int cleanPages(uint32_t *id, int max)
{
    int n = 0;
    for (uint32_t i = 0; i < RD_MAX_TEXTURES; i++) {
        RdTexRec *r = &g_rd.textures[i];
        const uint32_t t = r->gen << 16 | (i + 1); /* rd__tex_rec's id */
        if (r->live && ui_menu_font_is_page(t)) {
            r->dirty = 0;
            if (n < max) {
                id[n] = t;
            }
            n++;
        }
    }
    return n;
}

static int s_warmRasters; /* the most a second round made */

/* one rd frame of the viewer's line at n numbers from first on */
static void countFrame(int first, int n, int loop, float size)
{
    static const uint8_t col[4] = {0x80, 0x80, 0x80, 0x80};
    rd_discard_frame();
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
    rd_select_list(11);
    for (int i = first; i < first + n; i++) {
        char text[32];
        snprintf(text, sizeof(text), "Frame %d / %d", i % loop, loop);
        ui_draw_menu_text(24.0f, 200.0f, size, col, text,
                          UI_ALIGN_LEFT | UI_VALIGN_MIDDLE | UI_COUNTER, UI_INK_LIGHT, NULL);
    }
    rd_end_frame(0);
}

/* The viewer's frame line counting to loop, over and over: once every
   number has come round no strip is made, no shelf emptied, no page
   written and no page's texture changed; the first round's writes into
   *first.  1 when so */
static int warmCell(int geometry, float size, int sc, int loop, int *first)
{
    enum { MAX = 16 };

    uint32_t page[MAX];
    int strips = 0, uploads = ui_menu_font_uploads(), reclaims = 0, dirty = 0, ticks = 0;
    int pages = 0, most = 0, rasters = 0;
    const int before = uploads;
    ui_set_sheet_language(kGeometry[geometry].sheet);
    ui_menu_text_set_title(kGeometry[geometry].title);
    ui__menu_force_scale(sc);
    /* some numbers a frame, for the time; a round is 24 frames or more */
    const int per = loop / 24;
    for (int f = 0; f < 2 * loop + per; f += per) {
        if (f / per == (loop + per - 1) / per) {
            strips = ui_menu_font_strip_count();
            uploads = ui_menu_font_uploads();
            reclaims = ui_menu_font_shelf_reclaims();
            rasters = ui__menu_font_piece_rasters();
            pages = cleanPages(page, MAX);
        }
        const int was = ui_menu_font_uploads();
        countFrame(f, per, loop, size);
        if (pages == 0) {
            continue;
        }
        ticks += ui_menu_font_uploads() != was;
        int changed = 0;
        for (int i = 0; i < pages && i < MAX; i++) {
            RdTexRec *t = rd__tex_rec(page[i]);
            changed |= !t || t->dirty;
            if (t) {
                t->dirty = 0;
            }
        }
        dirty += changed;
    }
    most = cleanPages(page, MAX);
    /* a few sets of letters may have been pushed out of their bucket */
    rasters = ui__menu_font_piece_rasters() - rasters;
    ui__menu_force_scale(0);
    ui_menu_text_set_title(0);
    ui_set_sheet_language(UI_LANG_EN);
    *first = uploads - before;
    s_warmRasters = rasters > s_warmRasters ? rasters : s_warmRasters;
    const int ok = ui_menu_font_strip_count() == strips && ui_menu_font_uploads() == uploads &&
                   ui_menu_font_shelf_reclaims() == reclaims && dirty == 0 && ticks == 0 &&
                   rasters <= loop / 10 && pages > 0 && pages <= MAX && most == pages;
    CHECK(
        ok,
        "a warm counter, %s sheet, size %.1f, %dx, loop %d: %d new strips, %d page writes on %d "
        "frames, %d shelves emptied, a texture changed on %d frames (0), %d rasters (a tenth of the loop at most), %d pages (%d before)",
        kGeometry[geometry].name, (double)size, sc, loop, ui_menu_font_strip_count() - strips,
        ui_menu_font_uploads() - uploads, ticks, ui_menu_font_shelf_reclaims() - reclaims, dirty,
        rasters, most, pages);
    return ok;
}

/* ctest menu_text_warm_<sheet>: one sheet's geometry at the callers' sizes
   and what a row is shrunk to (layout_ext.c: to 0.6 of 19 and of 18; the
   frame rate counter's to 12 lines, 10.3), every scale: loops of 120 and of
   1000, and the picture of every three digits at the sizes whose cells are
   narrow, cut in their middles or at their sides */
static void testCounterWarm(int g)
{
    static const float kSize[] = {19.0f, 18.0f, 15.7f, 13.0f, 11.4f, 10.3f};
    static const int kLoop[] = {120, 1000};

    enum { SIZES = sizeof(kSize) / sizeof(kSize[0]) };

    int cells = 0, bad = 0, most = 0, drawn = 0, wrong = 0;
    for (int z = 0; z < SIZES; z++) {
        for (int sc = 1; sc <= ICO_SHEET_SCALE_MAX; sc++) {
            for (int l = 0; l < 2; l++) {
                int first = 0;
                idleFrames();
                bad += !warmCell(g, kSize[z], sc, kLoop[l], &first);
                most = first > most ? first : most;
                cells++;
            }
        }
    }
    printf("menu_text_test: a warm counter, %s sheet: %d of %d sizes, scales and loops written to "
           "or rasterised for once warm; the most pieces a first round makes %d, the most "
           "rasters a second %d\n",
           kGeometry[g].name, bad, cells, most, s_warmRasters);
    char seq[1003];
    CHECK(digitThrees(seq) == 1000, "the sequence of digits does not hold every three");
    ui_set_sheet_language(kGeometry[g].sheet);
    ui_menu_text_set_title(kGeometry[g].title);
    for (int sc = 1; sc <= ICO_SHEET_SCALE_MAX; sc++) {
        idleFrames();
        /* a size a scale above 1x's, for the time */
        for (int z = 0; z < SIZES && wrong < 8; z++) {
            if (sc > 1 && z % 3 != sc % 3) {
                continue;
            }
            for (int at = 0; at + 2 < 1002 && wrong < 8; at += 38) {
                char text[41];
                snprintf(text, sizeof(text), "%.40s", seq + at);
                wrong += !samePicture(text, 10.0f, kSize[z], UI_ALIGN_LEFT | UI_VALIGN_MIDDLE,
                                      UI_RIM_FULL, sc, 3);
                drawn++;
            }
        }
    }
    ui_menu_text_set_title(0);
    ui_set_sheet_language(UI_LANG_EN);
    printf("menu_text_test: narrow digits in pieces, %s sheet: %d texts, %d not the whole strip's "
           "picture\n",
           kGeometry[g].name, drawn, wrong);
}

/* Pieces come before a page: a page full of rows nobody draws any more
   gives them its room, and the viewer's line to 1000 beside the frame rate
   counter ends on one page */
static void testCounterPages(void)
{
    for (int sc = 2; sc <= ICO_SHEET_SCALE_MAX; sc++) {
        ui__menu_force_scale(sc);
        idleFrames();
        const int had = lightPagesOf(sc), rows = 60;
        for (int i = 0; i < rows; i++) { /* more than a page of them, each gone after its frame */
            char text[48];
            snprintf(text, sizeof(text), "a row of %d words gone since %dx", i, sc);
            counterFrame(text, 24.0f, 21.0f, UI_ALIGN_LEFT | UI_VALIGN_MIDDLE, UI_RIM_FULL,
                         DRAW_WHOLE);
        }
        idleFrames();
        const int before = lightPagesOf(sc);
        for (int f = 0; f < 1000; f++) {
            char text[32];
            snprintf(text, sizeof(text), f & 1 ? "%d fps" : "Frame %d / 1000", f & 1 ? f % 145 : f);
            counterFrame(text, 24.0f, f & 1 ? 15.7f : 19.0f, UI_ALIGN_LEFT | UI_VALIGN_MIDDLE,
                         UI_RIM_FULL, DRAW_COUNTER);
        }
        const int after = lightPagesOf(sc);
        ui__menu_force_scale(0);
        printf("menu_text_test: pages at %dx: %d, after %d rows %d, after two counters %d\n", sc,
               had, rows, before, after);
        CHECK(after <= before, "two counters opened %d pages at %dx over the room of idle rows",
              after - before, sc);
    }
}

/* one rd frame: the live rows, then text (a counter or not; NULL none) */
typedef struct LiveRows {
    char text[600][28];
    float size[600];
    int n;
} LiveRows;

static void liveFrame(const LiveRows *l, const char *text, float size, unsigned flags)
{
    static const uint8_t col[4] = {0x80, 0x80, 0x80, 0x80};
    rd_discard_frame();
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
    rd_select_list(11);
    for (int i = 0; i < l->n; i++) {
        ui_draw_menu_text(4.0f, 100.0f, l->size[i], col, l->text[i], UI_ALIGN_LEFT, UI_INK_LIGHT,
                          NULL);
    }
    if (text) {
        ui_draw_menu_text(24.0f, 200.0f, size, col, text, UI_ALIGN_LEFT | flags, UI_INK_LIGHT,
                          NULL);
    }
    rd_end_frame(0);
}

/* A kept piece stays while the next piece of the same line looks for room:
   three pages full of rows drawn every frame, the fourth idle for the
   frames after which it may be emptied, holding the line's first piece and
   no room for its new one.  The line needs both: the first one's cell on
   the fourth page still holds it after the frame */
static void testPieceKeepsItsPage(void)
{
    enum { SC = 4, LAST = 3, CELL = 1 << 18 };

    static LiveRows live;
    static const float kFill[] = {19.0f, 19.0f, 10.0f, 10.0f};
    const char *const kWide = "wwwwwwwwwwwwwwwwww";
    UiMenuStrip u;
    memset(&u, 0, sizeof(u));
    live.n = 0;
    ui__menu_force_scale(SC);
    idleFrames();
    /* the first three pages: wide rows, narrow ones beside them, then low
       ones below, until each kind lands on the fourth */
    for (int k = 0; k < 4; k++) {
        for (int i = 0; live.n < 600; i++) {
            char *t = live.text[live.n];
            snprintf(t, sizeof(live.text[0]), "%c%c%c%s", 'a' + i % 26, 'a' + i / 26 % 26, 'a' + k,
                     k & 1 ? "" : kWide);
            live.size[live.n] = kFill[k];
            liveFrame(&live, t, kFill[k], 0);
            if (!ui_menu_font_last_strip(&u) || u.page >= LAST) {
                break;
            }
            live.n++;
        }
    }
    CHECK(u.page == LAST && live.n < 600, "a piece's page: %d rows did not fill three pages",
          live.n);
    /* the fourth: low rows until it is full, then, those gone, again until
       one shelf of the line's height is left */
    const int reclaims = ui_menu_font_shelf_reclaims();
    char row[96];
    int low = 0;
    for (; low < 200 && ui_menu_font_shelf_reclaims() == reclaims; low++) {
        for (int f = 0; f < 4; f++) {
            liveFrame(&live, NULL, 0.0f, 0);
        }
        snprintf(row, sizeof(row), "%d%s%s%s%s", low, kWide, kWide, kWide, kWide);
        liveFrame(&live, row, 10.0f, 0);
    }
    int pw = 0, ph = 0;
    ui_menu_font_last_strip(&u);
    ui_menu_font_page(0, LAST, &pw, &ph);
    /* a shelf of the line: 26 rows and a gap of 5, on multiples of 4 */
    while (u.page == LAST && u.y / SC + 24 + 32 + 31 <= ph / SC && low < 200) {
        snprintf(row, sizeof(row), "%d%s%s%s%s", low++, kWide, kWide, kWide, kWide);
        liveFrame(&live, row, 10.0f, 0);
        ui_menu_font_last_strip(&u);
    }
    /* the line's pieces until no more fit */
    static uint8_t was[CELL], now[CELL];
    UiMenuStrip first;
    memset(&first, 0, sizeof(first));
    const int plain = ui_menu_font_fallbacks();
    int v = 100, have = 0;
    for (; v < 1000 && ui_menu_font_fallbacks() == plain; v++) {
        snprintf(row, sizeof(row), "Frame %d", v);
        liveFrame(&live, row, 19.0f, UI_COUNTER);
        if (v == 100) {
            have = ui_menu_font_last_strip(&first) && first.page == LAST &&
                   cellCoverage(&first, was, CELL);
        }
    }
    CHECK(have && v > 101 && v < 1000,
          "a piece's page: the first piece on page %d, the page full at Frame %d", first.page, v);
    for (int f = 0; f < 4; f++) {
        liveFrame(&live, NULL, 0.0f, 0);
    }
    snprintf(row, sizeof(row), "Frame %d", v - 1);
    liveFrame(&live, row, 19.0f, UI_COUNTER);
    const int same = have && cellCoverage(&first, now, CELL) &&
                     memcmp(was, now, (size_t)first.w * (size_t)first.h) == 0;
    idleFrames(); /* the rows' pages may be emptied by the tests after this */
    ui__menu_force_scale(0);
    printf("menu_text_test: a piece's page: %d live rows, the page full at \"%s\", the first "
           "piece's cell %s\n",
           live.n, row, same ? "kept" : "gone");
    CHECK(same, "a piece's page was emptied for the next piece of the same line");
}

/* The 10 s line names a counter's words and no other text's: a player's
   account name is one of those */
static void testLogWords(void)
{
    char line[256];
    uint64_t t = 1;
    ui_menu_font_log_tick(t += 20000000000ull);                                 /* a new block */
    counterFrame("warm", 24.0f, 17.3f, UI_ALIGN_LEFT, UI_RIM_FULL, DRAW_WHOLE); /* its texture */
    for (int i = 0; i < 3; i++) {
        char text[48];
        snprintf(text, sizeof(text), "Signed in as Somebody%d", 7 * i);
        counterFrame(text, 24.0f, 17.3f, UI_ALIGN_LEFT, UI_RIM_FULL, DRAW_WHOLE);
    }
    const int one = ui__menu_font_log_line(10.0, line, sizeof(line));
    CHECK(one && !strstr(line, "Signed") && !strstr(line, "Somebody") &&
              strstr(line, "\"words that do not count\": "),
          "the log line after a text that does not count: \"%s\"", line);
    ui_menu_font_log_tick(t += 20000000000ull);
    CHECK(!ui__menu_font_log_line(10.0, line, sizeof(line)) && !line[0],
          "a line for a block without writes: \"%s\"", line);
    for (int i = 0; i < 30; i++) {
        char text[48];
        snprintf(text, sizeof(text), "Frame %d / 30", i);
        counterFrame(text, 24.0f, 17.3f, UI_ALIGN_LEFT, UI_RIM_FULL, DRAW_COUNTER);
    }
    CHECK(ui__menu_font_log_line(10.0, line, sizeof(line)) && strstr(line, "\"Frame # / #\": "),
          "the log line after a counter: \"%s\"", line);
    printf("menu_text_test: the log line: %s\n", line);
}

/* Rows that leave and come back while the counter runs (the list scrolled
   down and up again): the four upper names, drawn at another size so they
   are not on the steady rows' shelves, replaced for 100 frames, far past
   MF_EVICT_FRAMES (4).  Their shelf is emptied meanwhile (the first row's
   cell no longer holds its letters just before they return), then they
   are drawn again: the first row's letters the same as before, no word
   drawn with the plain font, the strips cached growing by fewer than 64 */
static void testStaleRowReturns(void)
{
    enum { PHASE = 100, CELL = 1 << 18 };

    ui__menu_force_scale(3);
    s_upperRowSize = 1.25f * UI_MENU_TEXT_SIZE;
    const int fb0 = ui_menu_font_fallbacks(), strips0 = ui_menu_font_strip_count();
    const char *scrolled[8];
    for (int r = 0; r < 8; r++) {
        scrolled[r] = r < 4 ? kScrolledRows[r] : kListRows[r];
    }
    int most = 0, gone = 0, same = 0;
    UiMenuStrip last, before;
    memset(&last, 0, sizeof(last));
    memset(&before, 0, sizeof(before));
    uint8_t *was = calloc(CELL, 1), *now = calloc(CELL, 1);
    int haveWas = 0;
    for (int f = 0; f < 3 * PHASE && was && now; f++) {
        streamFrame(f, 3 * PHASE, f >= PHASE && f < 2 * PHASE ? scrolled : kListRows,
                    f == 3 * PHASE - 1 ? &last : NULL);
        const int n = ui_menu_font_strip_count();
        most = n > most ? n : most;
        if (f == PHASE - 1) {
            before = s_firstRowStrip;
            haveWas = before.scale == 3 && cellCoverage(&before, was, CELL);
        } else if (f == 2 * PHASE - 1 && haveWas) {
            /* the scrolled-in name's strip, not the first row's: its old
               cell emptied or reused */
            gone = !cellCoverage(&before, now, CELL) ||
                   memcmp(was, now, (size_t)before.w * (size_t)before.h) != 0;
        } else if (f == 3 * PHASE - 1 && haveWas) {
            const UiMenuStrip *back = &s_firstRowStrip;
            same = back->scale == 3 && back->w == before.w && back->h == before.h &&
                   cellCoverage(back, now, CELL) &&
                   memcmp(was, now, (size_t)before.w * (size_t)before.h) == 0;
        }
    }
    const int fallbacks = ui_menu_font_fallbacks() - fb0;
    printf("menu_text_test: rows back after %d frames: %d words plain, at most %d strips, the "
           "first row's cell %s meanwhile, back at page %d (%d, %d), was (%d, %d); the last row "
           "on page %d at scale %d\n",
           PHASE, fallbacks, most, gone ? "emptied" : "kept", s_firstRowStrip.page,
           s_firstRowStrip.x, s_firstRowStrip.y, before.x, before.y, last.page, last.scale);
    CHECK(was && now && haveWas, "rows back: no first-row strip at 3x before it left");
    CHECK(gone, "rows back: the first row's shelf was never emptied while it was away");
    CHECK(same, "rows back: the first row did not come back with the same letters");
    CHECK(fallbacks == 0, "rows back: %d words drawn with the plain font", fallbacks);
    CHECK(most - strips0 < 64 && last.scale == 3,
          "rows back: %d strips cached, %d before (fewer than 64 more), scale %d", most, strips0,
          last.scale);
    free(was);
    free(now);
    s_upperRowSize = UI_MENU_TEXT_SIZE;
    ui__menu_force_scale(0);
}

/* one rd frame of the start-up screen's white lettering beside a menu row:
   the light row, then (withWhite) the same words in UI_RIM_WHITE and the
   light row again; *light the light row's last strip, *white the white
   one's (zero when not drawn) */
static void whiteFrame(int withWhite, UiMenuStrip *light, UiMenuStrip *white)
{
    static const uint8_t col[4] = {0x80, 0x80, 0x80, 0x80};
    static const char *const kWords = "Choose your ICO disc image";
    rd_discard_frame();
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
    rd_select_list(11);
    memset(white, 0, sizeof(*white));
    ui_draw_menu_text(60.0f, 60.0f, UI_MENU_TEXT_SIZE, col, kWords, UI_ALIGN_LEFT, UI_INK_LIGHT,
                      NULL);
    if (withWhite) {
        ui_draw_menu_text_rim(60.0f, 120.0f, UI_MENU_TEXT_SIZE, col, kWords, UI_ALIGN_LEFT,
                              UI_INK_LIGHT, NULL, UI_RIM_WHITE);
        if (!ui_menu_font_last_strip(white)) {
            memset(white, 0, sizeof(*white));
        }
        ui_draw_menu_text(60.0f, 60.0f, UI_MENU_TEXT_SIZE, col, kWords, UI_ALIGN_LEFT, UI_INK_LIGHT,
                          NULL);
    }
    if (!ui_menu_font_last_strip(light)) {
        memset(light, 0, sizeof(*light));
    }
    rd_end_frame(0);
}

/* The start-up screen's white lettering (UI_RIM_WHITE) beside the menus'
   (recording only, 1x): the same words in the light ink and in the white
   one are two strips on two page sets (classes 0 and 3, each page its
   class's: ui_menu_font_page_class), the white page's texture styled
   white (rd's sheet style: the band and the letters UI_MENU_WHITE_LEVEL,
   the band's weight UI_MENU_WHITE_WEIGHT; the light one's 100 and 255 at
   full weight), the light row's cell the same with the white draws
   between; then frames of the light row alone, past MF_EVICT_FRAMES (4),
   free the white page (ui_menu_font_white_pages 0) and leave the light
   row's cell as it was; no word falls back to the plain font */
static void testWhitePages(void)
{
    UiMenuStrip light0, light1, white, light2, none;
    const int fb0 = ui_menu_font_fallbacks();
    ui__menu_force_scale(1);
    whiteFrame(0, &light0, &none);
    whiteFrame(1, &light1, &white);
    const RdTexRec *wt = white.tex ? rd__tex_rec(white.tex) : NULL;
    const RdTexRec *lt = light1.tex ? rd__tex_rec(light1.tex) : NULL;
    const int pagesWith = ui_menu_font_white_pages();
    printf("menu_text_test: white lettering: light strip class %d page %d, white class %d page "
           "%d (%d x %d), white pages %d, styles light %u/%u/%u white %u/%u/%u\n",
           light1.cls, light1.page, white.cls, white.page, white.w, white.h, pagesWith,
           lt ? lt->sheet[0] : 0, lt ? lt->sheet[1] : 0, lt ? lt->sheet[2] : 0,
           wt ? wt->sheet[0] : 0, wt ? wt->sheet[1] : 0, wt ? wt->sheet[2] : 0);
    CHECK(light0.cls == 0 && white.cls == 3 && white.tex != 0 && white.tex != light1.tex &&
              ui_menu_font_page_class(white.tex) == 3 && ui_menu_font_page_class(light1.tex) == 0,
          "white lettering: the white strip on its own pages (class %d, tex %u; light %u)",
          white.cls, white.tex, light1.tex);
    CHECK(sameCell(&light0, &light1), "white lettering: the light row moved beside it");
    CHECK(white.w == light1.w && white.h == light1.h,
          "white lettering: the same words' strip of another size (%d x %d, %d x %d)", white.w,
          white.h, light1.w, light1.h);
    CHECK(pagesWith == 1, "white lettering: %d white pages after one line (1)", pagesWith);
    /* rd keeps the weight as 1..64 (0 and 64 up: the full rim, 64) */
    const int wantW =
        UI_MENU_WHITE_WEIGHT > 0 && UI_MENU_WHITE_WEIGHT < 64 ? UI_MENU_WHITE_WEIGHT : 64;
    CHECK(wt && wt->sheet[0] == wantW && wt->sheet[1] == UI_MENU_WHITE_LEVEL &&
              wt->sheet[2] == UI_MENU_WHITE_LEVEL,
          "white lettering: the page's style %u/%u/%u, not %d/%d/%d", wt ? wt->sheet[0] : 0,
          wt ? wt->sheet[1] : 0, wt ? wt->sheet[2] : 0, wantW, UI_MENU_WHITE_LEVEL,
          UI_MENU_WHITE_LEVEL);
    CHECK(lt && lt->sheet[1] == ui_menu_sheet_ink(UI_LANG_EN)->rimLevel,
          "white lettering: the light page restyled (rim %u)", lt ? lt->sheet[1] : 0);
    for (int f = 0; f < 8; f++) {
        whiteFrame(0, &light2, &none);
    }
    CHECK(ui_menu_font_white_pages() == 0, "white lettering: %d white pages kept after 8 frames",
          ui_menu_font_white_pages());
    CHECK(sameCell(&light0, &light2), "white lettering: the light row moved after the free");
    CHECK(ui_menu_font_fallbacks() == fb0, "white lettering: %d words drawn with the plain font",
          ui_menu_font_fallbacks() - fb0);
    ui__menu_force_scale(0);
}

/* A port row placed on a game menu row's box, with the same label and
   size, puts its capitals where the sheet's lettering has them: OK (181, a
   20-texel row whose capitals sit at texel 9.0) and a port row "OK" at size
   27 in the same 20-field-line box.  The sheet's capital middle is mapped
   through the sprite's box and texels as display_texture draws them; the
   port row's anchor is snapped to whole texels (two y units), so within a
   y unit.  OK itself, a table row, is a strip of its item's rectangle drawn
   with the sprite's box */
static void testPortRowAnchor(void)
{
    memset(texLayout, 0, sizeof(texLayout));
    lt_ext_reset();
    setRow(181, 270, 100, 40, 0);
    LtProp *l = &texLayout[TITLE_LAYOUT];
    l->first = 181;
    l->last = 182;
    l->defaultItem = l->curItem = 181;
    l->link = -1;
    current_layout_id = TITLE_LAYOUT;
    const int port = addPortRow("OK", 270, 100, 100, 40, 0, UI_ALIGN_LEFT);
    linkPortRows(port, port);
    layoutFrame();
    const UiMenuTextItem *it = itemOfRow(181);
    UiMenuStrip last;
    const int drawn = ui_menu_font_last_strip(&last);
    CHECK(drawn && it, "the port row drawn last as a strip (%d)", drawn);
    if (!drawn || !it) {
        lt_ext_reset();
        return;
    }
    /* display_texture's sprite: box y (dispY - 113) * 16 + 4, h dispH * 8 - 16
       (1/16 field line); texels v * 16 + 8, h * 16 - 16 (1/16 texel) */
    const LtProperty *e = &texProperty[181];
    const float by = (float)((e->dispY - 113) * 16 + 4) / 8.0f + UI_GRID_CY;
    const float bh = (float)(e->dispH * 8 - 16) / 8.0f;
    const float sy = bh * 16.0f / (float)(e->texH * 16 - 16);
    const float oy = by - 8.0f / 16.0f * sy;
    const float gameY = oy + it->y[UI_LANG_EN] * sy;
    CHECK(fabsf(last.anchorY - gameY) <= 1.0f && last.cls == 0,
          "the port row's capitals at y %.3f, the sheet's at %.3f (light ink)", last.anchorY,
          gameY);
    printf("menu_text_test: port row vs the sheet: capitals at %.3f and %.3f\n", last.anchorY,
           gameY);
    lt_ext_reset();
}

/* ----------------------------------------------- the pause menu's look */

#define PAUSE_LAYOUT 57
static uint8_t s_gameSel[4], s_portSel[4];

enum { PAUSE_ROWS = 6 };

typedef struct RowDraw {
    int cls;         /* the strip's page set (0 light, 1 faint rim, 2 plain), -1 none */
    uint8_t rgba[4]; /* its vertex colour */
} RowDraw;

/* the label strips of the last frame's list 11, in draw order */
static int rowDraws(RowDraw *d, int max)
{
    const RdFrame *f = rd__last_frame();
    Walk *w = calloc(1, sizeof(Walk));
    RdStateBlock st = f->startState;
    rd__walk(f, 0, &st, collect, w);
    int n = 0;
    for (int i = 0; i < w->n && n < max; i++) {
        if (w->st[i].ds.texEnabled && ui_menu_font_is_page(w->st[i].tex) && w->cmd[i]->u[1] == 2) {
            const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + w->cmd[i]->u[0]);
            d[n].cls = ui_menu_font_page_class(w->st[i].tex);
            memcpy(d[n].rgba, v[1].rgba, 4);
            n++;
        }
    }
    free(w);
    return n;
}

/* The PAL pause menu (Options 294, Back 295, End Game 296) with the port's
   three rows between Options and Back as settings.c placePause chains and
   letters them (lt_ext_set_rim_of Options): drawn through the real
   layout_texture.c with the cursor on a port row and on a game row, in
   English (the sheet's pause words have a faint halo) and French (full):
   every row a strip of the same page set as the game's rows, the rows not
   under the cursor one colour, the row under it the same colour whether it
   is the game's or the port's */
static void testPauseRowsLook(void)
{
    static const char *const kName[PAUSE_ROWS] = {"Options",    "Back",        "End Game",
                                                  "Photo mode", "Save states", "Achievements"};
    static const UiLang kLang[2] = {UI_LANG_EN, UI_LANG_FR};
    const UiMenuTextItem *opt = itemOfRow(294);
    CHECK(opt && itemOfRow(295) && itemOfRow(296), "the pause rows 294..296 in the table");
    if (!opt) {
        return;
    }
    for (int l = 0; l < 2; l++) {
        ui_set_sheet_language(kLang[l]);
        const int want = opt->rim[kLang[l]] == UI_RIM_FAINT  ? 1
                         : opt->rim[kLang[l]] == UI_RIM_NONE ? 2
                                                             : 0;
        for (int cursor = 0; cursor < 2; cursor++) {
            memset(texLayout, 0, sizeof(texLayout));
            lt_ext_reset();
            setRow(294, 40, 50, 40, 0);
            setRow(295, 40, 114, 40, 0);
            setRow(296, 40, 136, 40, 0);
            const int p[3] = {addPortRow("Photo mode", 46, 66, 250, 40, 0, UI_ALIGN_LEFT),
                              addPortRow("Save states", 46, 82, 250, 40, 0, UI_ALIGN_LEFT),
                              addPortRow("Achievements", 46, 98, 250, 40, 0, UI_ALIGN_LEFT)};
            const int order[PAUSE_ROWS] = {294, p[0], p[1], p[2], 295, 296};
            for (int i = 0; i < PAUSE_ROWS; i++) {
                LtProperty *e = lt_ext_prop(order[i]);
                e->upItem = i > 0 ? order[i - 1] : -1;
                e->downItem = i + 1 < PAUSE_ROWS ? order[i + 1] : -1;
            }
            for (int i = 0; i < 3; i++) {
                CHECK(lt_ext_set_rim_of(p[i], 294) == 0 && lt_ext_rim_of(p[i]) == 294,
                      "%s lettered as Options", kName[3 + i]);
            }
            LtProp *pl = &texLayout[PAUSE_LAYOUT];
            pl->first = 294;
            pl->last = 297;
            pl->defaultItem = pl->curItem = cursor == 0 ? p[1] : 294;
            /* the port rows in a layout without a cursor chained after
               the pause layout, as addEntryLayout's */
            LtProp port;
            memset(&port, 0, sizeof(port));
            port.first = p[0];
            port.last = p[2] + 1;
            port.defaultItem = port.curItem = -1;
            port.link = -1;
            pl->link = lt_ext_add_layout(&port);
            current_layout_id = PAUSE_LAYOUT;
            layoutFrame();
            RowDraw d[16];
            const int n = rowDraws(d, 16);
            /* draw order: the game layout's rows, then the linked port rows */
            const int sel = cursor == 0 ? 4 : 0;
            int sameCls = n == PAUSE_ROWS, sameDim = n == PAUSE_ROWS;
            for (int i = 0; i < n && i < PAUSE_ROWS; i++) {
                printf("menu_text_test: pause, %s, cursor on %s: %-12s page set %d, colour %d %d "
                       "%d %d\n",
                       kLang[l] == UI_LANG_EN ? "English" : "French", kName[sel], kName[i],
                       d[i].cls, d[i].rgba[0], d[i].rgba[1], d[i].rgba[2], d[i].rgba[3]);
                sameCls &= d[i].cls == want;
                if (i != sel) {
                    const int ref = sel == 0 ? 1 : 0;
                    sameDim &= memcmp(d[i].rgba, d[ref].rgba, 4) == 0;
                }
            }
            CHECK(sameCls, "%s, cursor on %s: %d rows, every one on page set %d (the game's)",
                  kLang[l] == UI_LANG_EN ? "English" : "French", kName[sel], n, want);
            CHECK(sameDim && n == PAUSE_ROWS && memcmp(d[sel].rgba, d[sel == 0 ? 1 : 0].rgba, 4),
                  "%s, cursor on %s: the rows not under the cursor one colour, the one under it "
                  "another",
                  kLang[l] == UI_LANG_EN ? "English" : "French", kName[sel]);
            if (cursor == 1 && n == PAUSE_ROWS && l == 0) {
                memcpy(s_gameSel, d[0].rgba, 4);
            } else if (cursor == 0 && n == PAUSE_ROWS && l == 0) {
                memcpy(s_portSel, d[4].rgba, 4);
            }
        }
    }
    CHECK(memcmp(s_gameSel, s_portSel, 4) == 0,
          "the row under the cursor: Options %d %d %d %d, Save states %d %d %d %d", s_gameSel[0],
          s_gameSel[1], s_gameSel[2], s_gameSel[3], s_portSel[0], s_portSel[1], s_portSel[2],
          s_portSel[3]);
    /* the full rim again with -1, and without a row the port rows keep it */
    lt_ext_reset();
    const int q = addPortRow("Photo mode", 46, 66, 250, 40, 0, UI_ALIGN_LEFT);
    CHECK(lt_ext_rim_of(q) == -1 && lt_ext_set_rim_of(q, 294) == 0 &&
              lt_ext_set_rim_of(q, -1) == 0 && lt_ext_rim_of(q) == -1 &&
              lt_ext_set_rim_of(294, 294) == -1,
          "lt_ext_set_rim_of: cleared by -1, refused on a game row");
    ui_set_sheet_language(UI_LANG_EN);
    lt_ext_reset();
    memset(texLayout, 0, sizeof(texLayout));
}

static void testHook(void)
{
    CHECK(itemOfRow(50) && itemOfRow(49) && !itemOfRow(48),
          "New Game and Continue in the table, the copyright line not");
    if (!rd__init_record_only(512, 512)) {
        CHECK(0, "rd__init_record_only");
        return;
    }
    ui_font_forget_textures();
    ui__set_record_hook(gif_HostFlush);
    dl_Init();
    lt_ext_reset();
    GlobalStageSetting.reductionCol[0] = GlobalStageSetting.reductionCol[1] =
        GlobalStageSetting.reductionCol[2] = 0x80;
    pad[0].ana[2] = pad[0].ana[3] = 128;
    pad[0].flags = 0;

    /* every table row is a sheet strip and no texture
       sprite; the copyright line (not in the table) keeps its sprite; every
       row's texture is still transferred */
    buildTitle(1);
    CHECK(lt_ext_is_text_row(&texProperty[50]) && lt_ext_is_text_row(&texProperty[49]) &&
              !lt_ext_is_text_row(&texProperty[48]),
          "New Game and Continue are text rows, the copyright line not");
    CHECK(ui_menu_text_item_of(&texProperty[50]) == itemOfRow(50) &&
              ui_menu_text_item_of(&texProperty[48]) == NULL,
          "ui_menu_text_item_of: New Game's item, none for the copyright line");
    s_texTransfers = 0;
    layoutFrame();
    int strips = 0, texture = 0;
    countSprites(&strips, &texture, NULL, 0);
    CHECK(s_texTransfers == 3, "every row's texture transferred (%d of 3)", s_texTransfers);
    CHECK(strips == 2 && texture == 1, "game rows: %d strips, %d texture sprites (2, 1)", strips,
          texture);
    UiMenuStrip last;
    CHECK(ui_menu_font_last_strip(&last) && last.cls == 0 && last.w == 172 && last.h == 20,
          "New Game: a strip of its item's 172 x 20 texels on the light pages (%d x %d, %d)",
          last.w, last.h, last.cls);
    printf("menu_text_test: game rows: %d strips, %d texture sprites, %d transfers\n", strips,
           texture, s_texTransfers);

    /* not the PAL rectangle: the row is its texture again */
    texProperty[50].texW = 171;
    CHECK(!lt_ext_is_text_row(&texProperty[50]), "a rectangle not the table's: the texture");
    texProperty[50].texW = 172;

    /* with two port rows linked: those are strips too */
    buildTitleWithPortRows(1);
    s_texTransfers = 0;
    layoutFrame();
    countSprites(&strips, &texture, NULL, 0);
    CHECK(s_texTransfers == 3 && strips == 4 && texture == 1,
          "with port rows: %d transfers, %d strips, %d texture sprites (3, 4, 1)", s_texTransfers,
          strips, texture);
    testNoDeferral();
    testScaledStrips();
    testPortRowAnchor();
    testPauseRowsLook();
    testDigits();
    testCounterStream(3, 64);
    testStaleRowReturns();
    testCounterStream(1, 256);
    testLogWords();
    testCounterPages();
    testPieceKeepsItsPage();
    testWhitePages();
    testCounterPicture();
    testCounterHashShared();
    CHECK(gif_HostUndecodedTotal() == 0, "%u undecoded writes", gif_HostUndecodedTotal());
    ui__set_record_hook(NULL);
    rd_shutdown();
    ui_font_forget_textures();
}

/* ctest menu_text_warm_<sheet>: testCounterWarm on its own; the exit code */
static int warmMain(const char *sheet)
{
    const int g = atoi(sheet);
    if (g < 0 || g >= GEOMETRIES || !rd__init_record_only(512, 512)) {
        printf("menu_text_test: no sheet %s, or no record-only rd\n", sheet);
        return 1;
    }
    ui_font_forget_textures();
    dl_Init();
    testCounterWarm(g);
    rd_shutdown();
    printf("menu_text_test: %d failures\n", failures);
    return failures != 0;
}

/* --------------------------------------------------------------- pixels */

static const uint8_t kBg[4] = {20, 40, 60, 0x80};

static int toPixX(float gx)
{
    return (int)floorf((2048.0f * 16.0f + (gx - UI_GRID_CX) * 16.0f * 512.0f / 640.0f) / 16.0f) -
           1792;
}

static int toPixY(float gy)
{
    return (int)floorf((2048.0f * 16.0f + (gy - UI_GRID_CY) * 8.0f * 512.0f / 224.0f) / 16.0f) -
           1792;
}

static void testPixels(void)
{
    ui__set_record_hook(gif_HostFlush);
    dl_Init();
    /* a port row "New Game" in the title's New Game box (row 50 itself is a
       texture, which the stubbed tex_TransTexture leaves unbound) */
    lt_ext_reset();
    buildTitle(0);
    texProperty[50].masked = texProperty[50].defaultMask = 1;
    {
        const int r = addPortRow("New Game", 0, texProperty[50].dispY, texProperty[50].texW,
                                 texProperty[50].dispH, 1, UI_ALIGN_CENTER);
        linkPortRows(r, r);
    }
    /* the frame: SCENE cleared in list 0, the layout in list 11 */
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
    rd_clear_target(rd_target(RD_TARGET_SCENE), kBg, 1, 0);
    layoutFrame();
    uint32_t w = 0, h = 0;
    uint8_t *px = malloc(512 * 512 * 4);
    if (!px || !rd__read_target(rd_target(RD_TARGET_SCENE), px, 512 * 512 * 4, &w, &h) ||
        w != 512) {
        CHECK(0, "SCENE readback");
        free(px);
        ui__set_record_hook(NULL);
        return;
    }
    rd_write_png("menu_text_scene.png", px, 512, 512, 512 * 4, 0);
    /* the row's box (display_texture: centred, New Game's 172 texels
       wide, 20 field lines from dispY 165), plus the reach of the sheet
       strip's rim and its bilinear read: a texel each, 2 x units and 4 y
       units, and a unit for the anchor's snap */
    const LtProperty *e = &texProperty[50];
    const float gx0 = UI_GRID_CX - (float)e->texW * 0.5f, gx1 = UI_GRID_CX + (float)e->texW * 0.5f;
    const float gy0 = (float)e->dispY * 2.0f, gy1 = gy0 + (float)e->dispH;
    const float mx = 3.0f, my = 5.0f;
    const int x0 = toPixX(gx0 - mx), x1 = toPixX(gx1 + mx);
    const int y0 = toPixY(gy0 - my), y1 = toPixY(gy1 + my);
    int inside = 0, outside = 0, bright = 0;
    for (int y = 0; y < 512; y++) {
        for (int x = 0; x < 512; x++) {
            const uint8_t *p = &px[(y * 512 + x) * 4];
            if (p[0] == kBg[0] && p[1] == kBg[1] && p[2] == kBg[2]) {
                continue;
            }
            if (x >= x0 && x <= x1 && y >= y0 && y <= y1) {
                inside++;
                bright += p[0] > 200 && p[1] > 200 && p[2] > 200;
            } else {
                outside++;
            }
        }
    }
    CHECK(inside > 300, "New Game covers %d pixels in its rectangle", inside);
    CHECK(bright > 50, "light letters: %d near-white pixels", bright);
    CHECK(outside == 0, "%d pixels drawn outside the row's rectangle", outside);
    printf("menu_text_test: New Game in %d,%d-%d,%d: %d pixels (%d near white), %d outside\n", x0,
           y0, x1, y1, inside, bright, outside);
    free(px);
    texProperty[50].masked = texProperty[50].defaultMask = 0;
    lt_ext_reset();
    ui__set_record_hook(NULL);
}

/* Counters drawn whole and in pieces, on their own and as a glow (stretched,
   additive), at each strip scale: the same pixels.  The GPU interpolates a
   texel position over each quad, so a blended texel may round the other way
   by one level of 255; the same words drawn whole from another place on the
   page do too (form 2, the strips made in another order), and the pieces'
   differences stay as small and as few */
static void testCounterPixels(void)
{
    static const char *const kText[] = {"Frame 11 / 119", "Frame 47 / 80", "01:23:45", "144 fps"};

    enum { SIDE = 512, BYTES = SIDE * SIDE * 4 };

    uint8_t *px[3] = {malloc(BYTES), malloc(BYTES), malloc(BYTES)};
    int inked = 0, differ[3] = {0}, most[3] = {0};
    for (int sc = 1; px[0] && px[1] && px[2] && sc <= ICO_SHEET_SCALE_MAX; sc++) {
        for (int form = 0; form < 3; form++) {
            static const uint8_t col[4] = {0x80, 0x80, 0x80, 0x80};
            if (form == 2) {
                ui_font_shutdown(); /* every strip made again, elsewhere */
            }
            const UiXform xf = {40.0f, 40.0f, 1.07f, 1.13f, -3.3f, -2.6f};
            uint32_t w = 0, h = 0;
            ui__menu_force_scale(sc);
            rd_discard_frame();
            rd_begin_frame();
            rd_select_list(0);
            rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), SIDE, SIDE, 1);
            rd_clear_target(rd_target(RD_TARGET_SCENE), kBg, 1, 0);
            rd_select_list(11);
            if (form == 2) {
                ui_draw_menu_text(200.0f, 600.0f, 23.0f, col, "Elsewhere", 0, UI_INK_LIGHT, NULL);
            }
            for (int i = 0; i < 4; i++) {
                const unsigned f =
                    (unsigned)i % 3u | UI_VALIGN_MIDDLE | (form == 1 ? UI_COUNTER : 0u);
                ui_draw_menu_text(200.4f, 60.0f + 40.0f * (float)i, i & 1 ? 27.0f : 19.0f, col,
                                  kText[i], f, UI_INK_LIGHT, NULL);
                ui_draw_menu_text(200.4f, 240.0f + 40.0f * (float)i, 19.0f, col, kText[i],
                                  f | UI_ADDITIVE, UI_INK_LIGHT, &xf);
            }
            rd_end_frame(0);
            ui__menu_force_scale(0);
            if (!rd__read_target(rd_target(RD_TARGET_SCENE), px[form], BYTES, &w, &h) ||
                w != SIDE || h != SIDE) {
                CHECK(0, "a counter's pixels: SCENE readback");
                memset(px[form], 0, BYTES);
            }
        }
        for (int i = 0; i < BYTES; i++) {
            for (int form = 1; form < 3; form++) {
                const int d = abs(px[0][i] - px[form][i]);
                differ[form] += d != 0;
                most[form] = d > most[form] ? d : most[form];
            }
            inked += px[0][i] != kBg[i & 3];
        }
    }
    printf("menu_text_test: a counter's pixels: %d bytes of ink; in pieces %d differ (by %d at "
           "most), whole from another place on the page %d (by %d)\n",
           inked, differ[1], most[1], differ[2], most[2]);
    CHECK(inked > 10000 && most[1] <= 1 && differ[1] < inked / 1000,
          "a counter's pixels: %d of %d bytes differ, by %d at most (under one in 1000, by 1)",
          differ[1], inked, most[1]);
    free(px[0]);
    free(px[1]);
    free(px[2]);
}

/* The Japanese, Korean and Asian sheets' gap between two letters (menu_font.c
   sheetGeo) goes with the text's size: at the menus' size
   (UI_MENU_TEXT_SIZE, the size the geometries were fitted at) each letter
   adds the fitted number of texels, as before the gap followed the size,
   so a word of that size is as wide as it was; at half the size half of
   it, and the whole word is half as wide.  (A fixed gap made the Asian
   disc's notes, at size 19, run to a third line under the screen's edge.) */
static void testGapFollowsSize(void)
{
    static const struct {
        int sheet, glyphs;
        const char *name, *word;
    } k[] = {
        {UI_SHEET_JA, 5, "ja", "\xE3\x82\xAA\xE3\x83\x97\xE3\x82\xB7\xE3\x83\xA7\xE3\x83\xB3"},
        {UI_SHEET_KO, 4, "ko", "\xEA\xB2\x8C\xEC\x9E\x84\xEC\x9C\xBC\xEB\xA1\x9C"},
        {UI_SHEET_ZH, 2, "zh", "\xE9\x81\xB8\xE9\xA0\x85"},
    };

    for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
        float em, wx, gap, bx, by;
        ui_set_sheet_language(k[i].sheet);
        ui__menu_ja_geometry(k[i].sheet, &em, &wx, &gap, &bx, &by);
        const float w = ui_measure_menu_text(UI_MENU_TEXT_SIZE, k[i].word);
        const float h = ui_measure_menu_text(UI_MENU_TEXT_SIZE * 0.5f, k[i].word);
        ui__menu_set_ja_geometry(k[i].sheet, em, wx, 0.0f, bx, by);
        const float w0 = ui_measure_menu_text(UI_MENU_TEXT_SIZE, k[i].word);
        const float h0 = ui_measure_menu_text(UI_MENU_TEXT_SIZE * 0.5f, k[i].word);
        ui__menu_set_ja_geometry(k[i].sheet, em, wx, gap, bx, by);
        CHECK(gap > 0.0f && fabsf((w - w0) - (float)k[i].glyphs * gap) < 0.01f,
              "%s: at the menus' size the gap is the fitted %.1f texels a letter (%.3f over %d)",
              k[i].name, (double)gap, (double)(w - w0), k[i].glyphs);
        CHECK(fabsf((h - h0) - (float)k[i].glyphs * gap * 0.5f) < 0.01f,
              "%s: at half the size half the gap (%.3f over %d)", k[i].name, (double)(h - h0),
              k[i].glyphs);
        CHECK(fabsf(h - w * 0.5f) < 0.02f,
              "%s: the word half as wide at half the size (%.3f, %.3f)", k[i].name, (double)h,
              (double)w);
    }
    ui_set_sheet_language(UI_LANG_EN);
}

int main(int argc, char **argv)
{
    /* the frames here hold golden bytes (or read SCENE back) with list
       11's last sprites drawn into SCENE; the fades fold, how the game
       draws them, is ctest rd_fades_fold's and rd_fades_fold_ab's
       (rd_fades_fold.c): drawn here as before */
#ifdef _WIN32
    _putenv_s("ICO_RD_FADES_FOLD", "0");
#else
    setenv("ICO_RD_FADES_FOLD", "0", 1);
#endif
    ui_set_language(UI_LANG_EN);
    if (argc > 2 && strcmp(argv[1], "--warm") == 0) {
        return warmMain(argv[2]);
    }
    testTable();
    testDiscTables();
    testTranslationsFit();
    testRooms();
    testStrings();
    testGapFollowsSize();
    ui_strings_for_each(visit, NULL);
    CHECK(s_visits > 5 * 300 && s_visitSub == 0,
          "ui_strings_for_each: %d strings, the subtitles not among them (%d)", s_visits,
          s_visitSub);
    testDiscRows(argc > 1 ? argv[1] : NULL);
    testHook();
    if (failures) {
        printf("menu_text_test: %d failures\n", failures);
        return 1;
    }

    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ORIGINAL;
    if (!rd_init(512, 512, &st, NULL)) {
        printf("menu_text_test: CPU checks ok; SKIP the pixel check: no usable Vulkan device\n");
        return 77;
    }
    ui_font_forget_textures();
    UiGsFrame fr = {512, 512, 2048.0f, 2048.0f, UI_LAYOUT_Z};
    ui_set_gs_frame(&fr);
    ui_set_scale(1.0f);
    testPixels();
    testCounterPixels();
    CHECK(rhi_vk_validation_error_count() == 0, "%u validation errors",
          rhi_vk_validation_error_count());
    ui_font_shutdown();
    rd_shutdown();
    if (failures) {
        printf("menu_text_test: %d failures\n", failures);
        return 1;
    }
    printf("menu_text_test: ok\n");
    return 0;
}
