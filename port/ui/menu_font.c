/*
 * port/ui/menu_font.c
 *
 * The menus' text in the sheets' look (menu_font.h): the strip cache, the
 * inks and the draws.  font.c rasterises (ui__sheet_raster_line, the only
 * stb compile unit) and emits the sprites (ui__draw_tex_quads).
 */
#include "menu_font.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ICO_RD
#include "rd.h"
#endif

#include "../shaders/shader_consts.h"
#include "strings.h"
#include "ui_internal.h"

#define MF_PAGE 1024 /* a 1x page's side, texels */
/* Texels between strips: font_sheet_ps builds a texel's rim from the page's
   coverage up to ICO_SHEET_RX across and ICO_SHEET_RY down and cannot see
   where a strip ends, and the bilinear read takes one texel past a strip's
   edge, so a neighbour's ink must sit at least the rim's reach plus one
   texel away or its rim smears onto this strip's edge.  Strip origins sit
   on multiples of MF_ALIGN (the dither's Bayer cell, font.hlsl
   sheet_threshold indexes it by page texel), so a word's grain is the same
   wherever it lands and the gaps come out at 8 either way. */
#define MF_GAP_X 7
#define MF_GAP_Y 5
#define MF_ALIGN 4
#define MF_ORIGIN 8 /* the first strip's corner: the gaps rounded up to MF_ALIGN */
_Static_assert(MF_GAP_X >= ICO_SHEET_RX + 1, "strips must be a rim's reach apart across");
_Static_assert(MF_GAP_Y >= ICO_SHEET_RY + 1, "strips must be a rim's reach apart down");
_Static_assert(MF_ORIGIN >= MF_GAP_X && MF_ORIGIN >= MF_GAP_Y && MF_ORIGIN % MF_ALIGN == 0,
               "the first strip's corner keeps the gaps and the alignment");
/* the largest strip a 1x page holds, sheet texels (a port text's is cut to
   it at every scale, so its quad is the same) */
#define MF_MAX_W (MF_PAGE - MF_ORIGIN - MF_GAP_X)
#define MF_MAX_H (MF_PAGE - MF_ORIGIN - MF_GAP_Y)
/* The strips are rasterised at s strip texels a sheet texel (mfScale: the
   scene's scale, or the output's in overlay mode, 1 .. ICO_SHEET_SCALE_MAX),
   so the letters are as crisp as the picture; the gaps, the alignment and the
   first corner above are in sheet texels (s times as many strip texels).  A
   page holds strips of one scale: 1024 x 1024 at 1x; above it 1024 s x 256 s
   of coverage, at most 4096 wide, and below it as many texels of rim (rd.h
   rd_sheet_rim: the 1x rim of the sheet texels, one value over each sheet
   texel's texels, which the shader magnifies), so the texture is 2048 x 1024
   at 2x, 3072 x 1536 at 3x, 4096 x 2048 at 4x (2, 4.5 and 8 MB, kept on the
   CPU and in the texture; at most MF_PAGES of a style, four styles: 128 MB of
   textures at 4x if every page of every style were in use, two pages, 16 MB,
   for a menu; the white style's only while the start-up screen shows).  A page is 1009 sheet texels wide at every scale (the longest
   notes fit) and 243 tall (the 1x page 1011: a menu's rows are 15 to 30
   texels). Pages of another scale than a draw's are emptied once no frame can
   name them (MF_EVICT_FRAMES), so a resolution change re-rasterises the words
   it shows within a few frames and a popup on the output (a scale of its own)
   can share a style's pages with the scene's words.
   A page is filled in shelves, bands of rows packed left to right, each
   marked with the frame one of its strips was last drawn.  When a strip
   finds no room, the shelves no frame can still name (MF_EVICT_FRAMES
   frames undrawn) are emptied and their bands take new strips no taller
   than they are, before another page is opened: a screen with a string
   that changes every tick (the Models viewer's "Frame N / M") keeps its
   steady rows where they are and recycles the counter's bands, where a
   whole-page rule alone finds every page drawn each frame and draws new
   words with the plain font once the pages are full.  Only when every
   shelf of every page of the scale holds a strip drawn in the last
   MF_EVICT_FRAMES frames does a word fall back to the plain font
   (ui_menu_font_fallbacks counts those, ui_menu_font_shelf_reclaims the
   emptied shelves; both logged).
   A caller that knows its string counts (font.h UI_COUNTER) has it drawn
   from kept pieces instead (counterPieces), so nothing changes in the pages
   once its numbers have come round; its pieces take the shelves of idle words
   first, then up to MF_PIECE_PAGES pages (allocCell). */
#define MF_PAGE_MAX 4096
#define MF_PAGES 4           /* pages per style */
#define MF_STRIPS 1024       /* strips cached at once */
#define MF_EVICT_FRAMES 4    /* rd frames a page or a shelf must go undrawn before it is emptied */
#define MF_PIECE (-2)        /* MfStrip.item of a block of a counter's pieces */
#define MF_PIECE_FRAMES 3600 /* rd frames a counter's pieces are kept for its numbers to return */
#define MF_PIECE_PAGES 3     /* pages of a style opened to keep them; the rest are other words' */
#define MF_LINES 16          /* lines of one text */
#define MF_SHELVES 128       /* shelves of one page (a 1x page holds about 50 of a menu's rows) */
/* texels of margin round a port text's ink: the rim's tables (rd's
   ICO_SHEET_RX and ICO_SHEET_RY, 6 and 4; ctest menu_look checks the pair)
   and one texel past them */
#define MF_RIM_X UI_MENU_RIM_X
#define MF_RIM_Y UI_MENU_RIM_Y

/* the page sets: the light ink with its full rim, with a faint one, the
   plain style (no rim) and the start-up screen's white lettering (a white
   band round white letters: kWhiteInk) */
enum { MF_LIGHT = 0, MF_FAINT = 1, MF_PLAIN = 2, MF_WHITE = 3, MF_CLASSES };

/* the classes whose pages s_mf holds (its size and layout are v0.12.4's,
   which the Android save states point into); the white class's pages are
   s_mfWhite's, at the end of the file (mfPage) */
enum { MF_OLD_CLASSES = MF_WHITE };

/* The light ink per language (UiLang order: EN FR DE IT ES): rimOn,
   rimLevel, fillLevel, dither.  The one table to retune.

   The pick (v0.11.1): the European rows take one rim grey, 100, with the
   outline the user picked on the Menu Outline Lab (the menus' words in
   candidate looks beside the title screen's lettering; shader_consts.h
   ICO_SHEET_WX / WY, ICO_SHEET_SOLID_ABOVE): a solid dark-grey band that
   fades out quickly, like the lettering at the foot of the title screen,
   instead of the sheets' soft halo below.  ctest menu_look pins the grey,
   the tables and the levels; the survey below is the record it keeps
   measuring.

   The survey (v0.10 to v0.11.0, the table's values then: rim 24 61 56 61
   62), measured on the game's sheets (the PAL sheets menu_PAL_01..04, scei and
   title, the 79 light-ink items of the menu text table, texels as (grey,
   alpha) with the GS alpha 0x80 = 1; ctest menu_look testSurvey re-measures
   them):
     fill   the letters are white: palette entries ffffff at alpha 0x80 on
            every sheet; the fill texels (grey >= 200, alpha >= 0.7) average
            251 (EN) and 249 (FR DE IT ES), so the fill level is 255.
     rim    the dark ink around the letters, alpha-weighted mean grey of the
            texels with alpha >= 0.5 and grey <= 100 two or more texels from the
            letters: EN 24 (black on sheet 01, graded 0..100 on 03 and 04),
            FR 61, DE 56, IT 61, ES 62.  German's rim is grey like the
            Romance languages', not black.
     width  not a hard edge: the alpha falls off over several texels (outside
            the letters, left and right, texel 1..6: EN .76 .61 .54 .50 .39 .33,
            FR .88 .78 .72 .59 .44 .37, DE .93 .84 .74 .65 .50 .41, above and
            below 1..4: EN .77 .44 .36 .27, FR .89 .67 .49 .30, DE .91 .70 .51
            .36).  The mass of the first six texels is 3.1 (EN) to 4.1 (DE) across
            and 2.0 (EN) to 3.1 (DE) down, 3.7 and 2.7 averaged over the five.
            The rim was the coverage dilated with the English falloff
            (until v0.11.1 shader_consts.h: ICO_SHEET_RX 6, ICO_SHEET_RY 4,
            ICO_SHEET_WX 1 .76 .61 .54 .50 .39 .33, ICO_SHEET_WY 1 .77 .44
            .36 .27), one shape for every language; the stronger French and German halo is
            not modelled (the style has a rim grey, not a rim strength).  A
            hard rim of the same mass (4 x 3) filled the gaps between the
            letters and drew each word in a dark box.
     steps  the white texels' alpha takes three steps between none and full
            (sheet 01 EN: 0x20 0x43 0x61 then 0x80; sheet 04 EN: 0x1D 0x3D
            0x5E then 0x7E): five levels; ICO_SHEET_LEVELS is 8, which
            matches the sheets better with the fitted geometry
            (shader_consts.h).
   ctest menu_look's survey re-measures these numbers within 0.1 (the
   survey's record; the table's European rims are the pick's). */
static const UiSheetInk kSheetInk[UI_LANG_SHEET_COUNT] = {
    {1, 100, 255, 1, 0}, /* English */
    {1, 100, 255, 1, 0}, /* French */
    {1, 100, 255, 1, 0}, /* German */
    {1, 100, 255, 1, 0}, /* Italian */
    {1, 100, 255, 1, 0}, /* Spanish */
    /* the Japanese disc's sheets (UI_SHEET_JA), measured by ctest
       menu_look_jpn (menu_region_test.c) on Tex_menu01's option, mc04, title
       and scei sheets: fill 251.5 (the letters' palette white is fcfcfc,
       252), rim 34.3, one antialiasing step */
    {1, 34, 252, 1, 0},
    /* the Korean disc's sheets (UI_SHEET_KO), measured off line on SCPS-56001's
       Tex_menu01 title (새로 시작하기, 불러오기), mc04 (게임으로 돌아감, 게임을 종료함)
       and option (옵션, 게임으로) words with menu_region_test.c's rule (inkAdd:
       the fill texels grey >= 240 and alpha >= 0.9, the rim texels alpha
       >= 0.5, grey <= 100, not next to a fill texel), the same rule giving
       250.5 and 33.6 on the Japanese disc's same words where menu_look_jpn
       measures 251.5 and 34.3: fill 249.7 + 1.0, rim 42.2 + 0.7 (each
       sheet's own: title 254 / 45.6, mc04 245 / 40.2, option 252.7 / 41.1),
       one antialiasing step (alpha 232 on the title, 252 on mc04) as the
       Japanese sheets'.  ctest menu_look_kor (menu_region_test.c) measured the
       disc at fill 252.8, rim 41.8 (kInkExpect there): the values here. */
    {1, 42, 253, 1, 0},
    /* the Asian disc's sheets (UI_SHEET_ZH, Traditional Chinese), measured
       by ctest menu_look_cn (menu_region_test.c) on SCPS-55001's Tex_menu01
       option, mc04, title and scei sheets: fill 250.7 (palette white fbfbfb,
       251), rim 39.4, one antialiasing step */
    {1, 39, 251, 1, 0},
};
/* the dark, plain and grey inks and the light words without a halo: no
   rim, a white fill (the vertex colour makes them black, white or grey) */
static const UiSheetInk kPlainInk = {0, 0, 255, 1, 0};
/* The start-up screen's lettering (UI_RIM_WHITE, the owner's pick for the
   first start's lines on the black screen: "white letters with a white
   menu text shader instead of the dark gray"): the menus' band, its
   geometry (shader_consts.h ICO_SHEET_WX / WY) and dither as kSheetInk's,
   its level and the letters' UI_MENU_WHITE_LEVEL, at the strength of the
   menus' faint halo (UI_MENU_WHITE_WEIGHT).  At the full strength the
   white band fills the letters' counters and the gaps between them, and a
   line at the start-up screen's size reads as a white bar (the CPU
   reference, sheet_ref.c, on "Choose your ICO disc image" at a 2400 x 1080
   screen's scale); at the faint strength it is a white glow round legible
   letters.  One row for every language: the European rows differ from the
   Asian discs' only in their measured levels, which this style replaces; a
   language's letter shapes and spacing come from its sheet geometry as
   every style's do. */
static const UiSheetInk kWhiteInk = {1, UI_MENU_WHITE_LEVEL, UI_MENU_WHITE_LEVEL, 1,
                                     UI_MENU_WHITE_WEIGHT};

/* a band of a page's rows that strips fill left to right (shelfFit) */
typedef struct MfShelf {
    int y, h;           /* its rows: [y, y + h), strip texels */
    int x;              /* the next strip's column; the page's width once closed */
    int strips;         /* the strips on it */
    uint32_t lastFrame; /* rd_frame_number when one of them was last drawn or placed */
} MfShelf;

typedef struct MfPage {
    uint8_t *cov;                /* w x h coverage, NULL while unused; above 1x the rim
                     below it (w x h more) */
    int scale;                   /* strip texels a sheet texel */
    int w, h;                    /* the coverage's texels (pageW, pageH); the texture is
                     twice as tall above 1x */
    uint32_t tex;                /* the rd sheet texture, 0 until first drawn */
    MfShelf shelves[MF_SHELVES]; /* top to bottom; the last is the open one */
    int nShelves;
    uint32_t lastFrame; /* rd_frame_number at its last draw */
} MfPage;

/* a port text's geometry (sheetGeo, below) */
typedef struct MfGeo {
    float em, wx, gap, boldX, boldY;
} MfGeo;

typedef struct MfStrip {
    int used;
    uint64_t hash;
    char *text;          /* a port text's string; NULL for an item's */
    int item, lang;      /* an item's index and sheet language; -1 for a port text (item
                     MF_PIECE for a counter's piece) */
    int textLang;        /* an item's string language (ui_menu_words_language); -1 a port text */
    float em;            /* texel rows */
    MfGeo geo;           /* a port text's geometry */
    unsigned layout;     /* a port text's alignment flags */
    int scale;           /* strip texels a sheet texel */
    int cls, page, x, y; /* the page's texels */
    int shelf;           /* its shelf on the page */
    int w, h;            /* sheet texels (w * scale x h * scale on the page) */
    int ox, oy;          /* a port text's top-left from its snapped anchor: texels, rows; a
                     piece's: the bits of its first glyph's pen, its first column */
} MfStrip;

static struct {
    MfPage pages[MF_OLD_CLASSES][MF_PAGES]; /* the white class's: s_mfWhite (mfPage) */
    MfStrip strips[MF_STRIPS];
    int lightLang; /* the language the light pages are styled for; -1 none */
    int warnedFull;
    int reclaims;  /* shelves emptied for new strips (reclaimShelf), this run */
    int fallbacks; /* words drawn with the plain font for want of room, this run */
    int hasLast;
    UiMenuStrip last;
} s_mf = {.lightLang = -1};

/* class cls's page (s_mf's, or s_mfWhite's for the white class) */
static MfPage *mfPage(int cls, int page);
#ifdef ICO_RD
/* a new strip of text (NULL: a game row's word), bytes of it written to a
   page's texture (0: into the page's coverage alone), for the 10 s line */
static void noteStrip(const char *text, size_t bytes);
#endif

const UiSheetInk *ui_menu_sheet_ink(int lang)
{
    return &kSheetInk[lang >= 0 && lang < UI_LANG_SHEET_COUNT ? lang : UI_LANG_EN];
}

/* the class of an item's words: its ink and its rim on the sheet */
static int classOf(int ink, int rim)
{
    if (ink != UI_INK_LIGHT || rim == UI_RIM_NONE) {
        return MF_PLAIN;
    }
    if (rim == UI_RIM_WHITE) {
        return MF_WHITE;
    }
    return rim == UI_RIM_FAINT ? MF_FAINT : MF_LIGHT;
}

static const UiSheetInk *classInk(int cls, int lang)
{
    static UiSheetInk faint[UI_LANG_SHEET_COUNT];
    if (cls == MF_PLAIN) {
        return &kPlainInk;
    }
    if (cls == MF_WHITE) {
        return &kWhiteInk;
    }
    const UiSheetInk *k = ui_menu_sheet_ink(lang);
    if (cls == MF_LIGHT) {
        return k;
    }
    const int l = (int)(k - kSheetInk);
    faint[l] = *k;
    faint[l].rimWeight = UI_MENU_FAINT_WEIGHT;
    return &faint[l];
}

const UiSheetInk *ui_menu_item_ink(int ink, int rim, int lang)
{
    return classInk(classOf(ink, rim), lang);
}

/* ------------------------------------------------------------- measuring */

static MfGeo sheetGeo(void);

/* the lines of utf8: starts and lengths; returns the count */
static int splitLines(const char *utf8, const char **start, size_t *len)
{
    int n = 0;
    const char *s = utf8;
    while (n < MF_LINES) {
        const char *nl = strchr(s, '\n');
        start[n] = s;
        len[n] = nl ? (size_t)(nl - s) : strlen(s);
        n++;
        if (!nl) {
            break;
        }
        s = nl + 1;
    }
    return n;
}

/* The gap of a sheet's geometry for a text asked at em rows (half its size):
   the geometries were fitted with the port's strips at the menus' size
   (UI_MENU_TEXT_SIZE: menu_region_test.c testGeometry and renderPort
   against the disc's own menu words), where the gap is the fitted number of
   texels; a text of another size has it in proportion, as it has its
   letters, so the letters stand as far apart for their size at every size.
   As a fixed number of texels it was a third of a note's letter on the
   Asian disc (10 texels at size 19, fitted at 27), and the notes there ran
   to a third line, under the screen's edge.  Below 0 (the European
   sheets): off, as it is. */
static float geoGap(MfGeo g, float em)
{
    return g.gap < 0.0f ? g.gap : g.gap * (em / (UI_MENU_TEXT_SIZE * 0.5f));
}

float ui_measure_menu_text(float size, const char *utf8)
{
    if (!utf8) {
        return 0.0f;
    }
    const char *start[MF_LINES];
    size_t len[MF_LINES];
    const int n = splitLines(utf8, start, len);
    const MfGeo g = sheetGeo();
    const float gap = ui__sheet_set_kana_gap(geoGap(g, size * 0.5f));
    float widest = 0.0f;
    for (int i = 0; i < n; i++) {
        const float w = ui__sheet_line_width(size * 0.5f * g.em, g.wx, 0.0f, start[i], len[i]);
        widest = w > widest ? w : widest;
    }
    ui__sheet_set_kana_gap(gap);
    return widest;
}

void ui_menu_font_metrics(float size, float *ascent, float *descent, float *capHeight)
{
    float a = 0.0f, d = 0.0f, c = 0.0f;
    ui__sheet_v_metrics(size * 0.5f * sheetGeo().em, &a, &d, NULL, &c);
    if (ascent) {
        *ascent = 2.0f * a;
    }
    if (descent) {
        *descent = 2.0f * d;
    }
    if (capHeight) {
        *capHeight = 2.0f * c;
    }
}

/* ------------------------------------------------------------ the weight */

static float s_boldX = UI_MENU_BOLD_X, s_boldY = UI_MENU_BOLD_Y;

void ui__menu_set_bold(float bx, float by)
{
    s_boldX = bx;
    s_boldY = by;
}

/* ------------------------------------------------------- the geometry */

/* A port text's geometry per sheet: the em over the one asked for, the
   width (wx, over UI_SHEET_WIDTH), the Japanese and Korean glyphs' gap (font.c
   ui__sheet_set_kana_gap: below 0 their own advances) and the weight
   across and down.  The European sheets' is the font's as it is (em 1,
   width 1, the weight UI_MENU_BOLD_X / Y, which ctest menu_look fitted;
   their words' own fit is per item, menu_text.c).  The Japanese disc's
   lettering is thinner than Noto Sans JP at the menus' em and set
   proportionally, and its sheets space their words apart: the title's
   (title.tm2: つづきから, はじめから) loosely, the pause menu's and the
   Options screens' (option.tm2, mc04.tm2: オプション, もどる, ゲーム終了,
   ズーム, キーコンフィグ) tightly.  So the Japanese sheets have two
   geometries: UI_SHEET_JA_TITLE for the port's rows on the title screen
   (layout_ext.c, the rows settings.c marks, ui_menu_text_set_title), and
   UI_SHEET_JA everywhere else (the pause menu, the Settings pages, the
   popups).  Each is fitted to its sheet's words by ctest menu_look_jpn
   (menu_region_test.c testGeometry, ICO_MENU_LOOK_JPN_FIT=1 for the search),
   which holds every word's ink to the disc's row: the height within a
   texel, the width within 10 % on the title sheet and 17 % on the others,
   whose words are spaced unevenly (もどる and ズーム tighter than
   オプション): their geometry keeps the disc's letter widths and close
   setting, and the tight words come out up to 15 % wide.
   The Korean disc's sheets (UI_SHEET_KO) letter Hangul thinner and
   narrower than Noto Sans KR at the menus' em, set proportionally with a
   wide gap, the title's words (title.tm2) as the other screens' (option.tm2,
   mc04.tm2): one geometry, no title variant.  Measured off line on the
   decoded sheets (the fill box of menu_region_test.c geoBoxOf, grey >= 200
   and alpha >= 0.7) against an emulation of this rasteriser, embolden and
   sheet_ref.c's 1x texel (which gives the Japanese geometry's words within
   the gate as menu_look_jpn does: オプション -11 %, もどる +14 %, ズーム
   +13 %, はじめから +3 %, つづきから -3 %), searched over em 1.04 .. 1.20,
   wx 0.50 .. 0.70, gap 5 .. 10, weight 0 / 0.15 with the score of
   testGeometry for the held words of both sheets together: em 1.12, wx
   0.62, gap 7.5, no extra weight.  The disc's boxes and the port's
   (width x height): 옵션 32 x 14 / 32 x 13, 게임으로 71 x 14 / 72 x 13,
   조작 설정 81 x 13 / 78 x 13, 줌 12 x 13 / 12 x 13, 게임을 종료함 106 x 12
   / 116 x 13 (+9.4 %, mc04's condensed lettering), 새로 시작하기 116 x 13 /
   118 x 14, 불러오기 72 x 14 / 71 x 14: every height within a texel, every
   width within 10 % (the title's gate on every sheet).  Syllable ink is
   12 to 14 texels high (a final consonant reaching 14), 11 to 15 wide, 5
   to 7 apart, a space 11 to 15. */
#define JA_GEO_EM 0.98f
#define JA_GEO_WX 0.86f
#define JA_GEO_GAP 1.5f
#define JA_GEO_BOLD 0.15f
#define JA_TITLE_GEO_EM 1.06f
#define JA_TITLE_GEO_WX 0.70f
#define JA_TITLE_GEO_GAP 6.0f
#define JA_TITLE_GEO_BOLD 0.0f
#define KO_GEO_EM 1.12f
#define KO_GEO_WX 0.62f
#define KO_GEO_GAP 7.5f
#define KO_GEO_BOLD 0.0f
/* the Asian disc's (UI_SHEET_ZH): one geometry for every screen (the title
   sheet letters its words as the others do), the fit ctest menu_look_cn
   found on SCPS-55001's Tex_menu01 (ICO_MENU_LOOK_JPN_FIT=1: em 1.02, wx
   0.92, gap 10.0 at the search's upper bound, no bold; score 11.14) */
#define ZH_GEO_EM 1.02f
#define ZH_GEO_WX 0.92f
#define ZH_GEO_GAP 10.0f
#define ZH_GEO_BOLD 0.0f
static MfGeo s_cjkGeo[4] = {
    {JA_GEO_EM, JA_GEO_WX, JA_GEO_GAP, JA_GEO_BOLD, JA_GEO_BOLD},
    {JA_TITLE_GEO_EM, JA_TITLE_GEO_WX, JA_TITLE_GEO_GAP, JA_TITLE_GEO_BOLD, JA_TITLE_GEO_BOLD},
    {KO_GEO_EM, KO_GEO_WX, KO_GEO_GAP, KO_GEO_BOLD, KO_GEO_BOLD},
    {ZH_GEO_EM, ZH_GEO_WX, ZH_GEO_GAP, ZH_GEO_BOLD, ZH_GEO_BOLD},
};
static int s_titleSheet; /* ui_menu_text_set_title */

/* UI_SHEET_JA_TITLE's, UI_SHEET_KO's, UI_SHEET_ZH's, else UI_SHEET_JA's */
static MfGeo *jaGeo(int sheet)
{
    return &s_cjkGeo[sheet == UI_SHEET_JA_TITLE ? 1
                     : sheet == UI_SHEET_KO     ? 2
                     : sheet == UI_SHEET_ZH     ? 3
                                                : 0];
}

void ui__menu_set_ja_geometry(int sheet, float em, float wx, float gap, float bx, float by)
{
    MfGeo *g = jaGeo(sheet);
    g->em = em;
    g->wx = wx;
    g->gap = gap;
    g->boldX = bx;
    g->boldY = by;
}

void ui__menu_ja_geometry(int sheet, float *em, float *wx, float *gap, float *bx, float *by)
{
    const MfGeo *g = jaGeo(sheet);
    *em = g->em;
    *wx = g->wx;
    *gap = g->gap;
    *bx = g->boldX;
    *by = g->boldY;
}

int ui_menu_text_set_title(int on)
{
    const int old = s_titleSheet;
    s_titleSheet = on != 0;
    return old;
}

/* the current sheet's (ui_sheet_language, and on the Japanese disc the
   title's or the other screens'; the Korean and Asian discs' one) */
static MfGeo sheetGeo(void)
{
    if (ui_sheet_language() == UI_SHEET_JA) {
        return *jaGeo(s_titleSheet ? UI_SHEET_JA_TITLE : UI_SHEET_JA);
    }
    if (ui_sheet_language() == UI_SHEET_KO) {
        return *jaGeo(UI_SHEET_KO);
    }
    if (ui_sheet_language() == UI_SHEET_ZH) {
        return *jaGeo(UI_SHEET_ZH);
    }
    return (MfGeo){1.0f, 1.0f, -1.0f, s_boldX, s_boldY};
}

/* the strip's letters made heavier (ui_internal.h UI_MENU_BOLD_X / Y): each
   texel gains half the strength of its two neighbours' coverage across (bx)
   and down (by), clamped; a stem or a bar grows by about the strength in
   texels, centred.  At scale s the growth is the same in sheet texels, s times
   as many strip texels: half the strength times s a side, its whole part n as
   n neighbours a side added whole (the texels within n of a letter fill) and
   its fraction as at 1x from the neighbours n + 1 away, so the edge stays one
   strip texel wide (1x: n = 0, the sum above)
 */
static void embolden(uint8_t *cov, int w, int h, int scale, float bx, float by)
{
    const float k[2] = {bx * 0.5f * (float)scale, by * 0.5f * (float)scale};
    const int n[2] = {w, h};
    uint8_t *t = malloc((size_t)(w > h ? w : h));
    if (!t) {
        return;
    }
    for (int pass = 0; pass < 2; pass++) {
        if (!(k[pass] > 0.0f)) {
            continue;
        }
        const int lines = pass ? w : h, len = n[pass];
        const size_t step = pass ? (size_t)w : 1u;
        for (int l = 0; l < lines; l++) {
            uint8_t *base = pass ? cov + l : cov + (size_t)l * (size_t)w;
            for (int i = 0; i < len; i++) {
                t[i] = base[(size_t)i * step];
            }
            const int n = (int)k[pass];
            const float f = k[pass] - (float)n;
            for (int i = 0; i < len; i++) {
                const int a = i > n ? t[i - n - 1] : 0, b = i + n + 1 < len ? t[i + n + 1] : 0;
                int whole = 0;
                for (int d = 1; d <= n; d++) {
                    whole += (i >= d ? t[i - d] : 0) + (i + d < len ? t[i + d] : 0);
                }
                const float v = n ? (float)(t[i] + whole) + f * (float)(a + b)
                                  : (float)t[i] + f * (float)(a + b);
                base[(size_t)i * step] = (uint8_t)(v >= 255.0f ? 255 : (int)(v + 0.5f));
            }
        }
    }
    free(t);
}

/* ---------------------------------------------------------------- items */

/* An item's words rasterised into cov (it->w x it->h bytes, zeroed by the
   caller): lang sets its sheet geometry; textLang selects its string (the
   game's language's, or the Menu language's over the English sheet while a
   community translation is in force: strings.h ui_menu_words_language).
   The strip itemStrip caches, also the comparison test's reference
   (ui__menu_strip_raster). */
/* A padded strip (pw x ph, the strip's own texels from pad on every
   side): the strokes (coverage at least UI_MENU_EDGE_INK) outside the
   strip, a letter the strip's edge cuts (a fainter texel there is the
   smoothing's fringe or the weight's).  Returns the rows with a stroke
   left or right of the strip plus the columns with one above or below it;
   *top and *bottom are the first and last rows with a stroke anywhere (-1
   for none). */
static int inkPast(const uint8_t *pcov, int pw, int ph, int pad, int *top, int *bottom)
{
    int lines = 0;
    *top = *bottom = -1;
    for (int y = 0; y < ph; y++) {
        const uint8_t *r = pcov + (size_t)y * (size_t)pw;
        int past = 0, any = 0;
        for (int x = 0; x < pw; x++) {
            if (r[x] >= UI_MENU_EDGE_INK) {
                any = 1;
                past |= x < pad || x >= pw - pad;
            }
        }
        lines += past && y >= pad && y < ph - pad;
        if (any) {
            *top = *top < 0 ? y : *top;
            *bottom = y;
        }
    }
    for (int x = pad; x < pw - pad; x++) {
        int past = 0;
        for (int y = 0; y < ph && !past; y++) {
            past = (y < pad || y >= ph - pad) &&
                   pcov[(size_t)y * (size_t)pw + (size_t)x] >= UI_MENU_EDGE_INK;
        }
        lines += past;
    }
    return lines;
}

/* the em of the last item rasterItem set and the lines (rows and columns)
   its ink crossed the strip's edges in (-1: not measured, a disc's own
   word) */
static float s_lastItemEm;
static int s_lastItemCut = -1;

/* the width of the last item's lettering against the item's (1, or less
   where rasterItem set a word narrower) and its lines */
static float s_lastItemWx = 1.0f;
static int s_lastItemLines;

/* n lines of item it's words into rows top .. top + rows of its strip
   (cov: it->w x it->h texels times scale; the lines' ink kept inside those
   rows), fitted no smaller than fitFloor of the item's em; the lettering
   wxK times the item's width; pitchK 0: the item's first line and pitch,
   else the lines pitchK times their em apart about the item's line.
   line: the strip's row the item's y is measured from (0; the sprite's
   first row in another disc's single sprite's higher strip, so that one
   line in the sprite's rows is lettered with the item's own numbers).
   measure: a community translation's word, measured (s_lastItemCut). */
static void rasterLines(const UiMenuTextItem *it, int lang, const char *const *start,
                        const size_t *len, int n, int measure, float fitFloor, float wxK,
                        float pitchK, int top, int rows, int line, uint8_t *cov, int scale)
{
    const int w = it->w * scale, hgt = rows * scale;
    cov += (size_t)top * (size_t)scale * (size_t)w;
    const float em0 = it->em[lang], minEm = fitFloor * em0;
    const float wx = it->wx[lang] * wxK, ax = it->x[lang], track = it->track[lang];
    float em = em0;
    /* a line longer than the rectangle is set smaller to fit, down to 60 %
       (fitFloor), as the port's rows are; one that fits but would cross an
       edge from its anchor is moved inside (the sheets' long words fill
       their rectangles, the anchor is the fit's centre).  The advances'
       side bearings at the line's ends are not ink.  A community
       translation's word that is not the sheet's own (the sheet's digits
       and names are drawn as they were) is lettered into a strip padded on
       every side: where a stroke lands above or below the strip (a
       descender under a low row) the lines move up or down into the
       strip's free rows; where one is still past an edge, which would cut
       it, the lines are set 3 % smaller again, down to the same 60 % */
    const int pad = measure ? ((int)ceilf(0.3f * em0) + 2) * scale : 0;
    const int pw = w + 2 * pad, ph = hgt + 2 * pad;
    uint8_t *pcov = measure ? calloc((size_t)pw * (size_t)ph, 1) : NULL;
    float lift = 0.0f; /* the lines moved down (y units, negative up) */
    s_lastItemCut = -1;
    s_lastItemWx = wxK;
    s_lastItemLines = n;
    for (int tries = 0;; tries++) {
        float e = em, widths[MF_LINES], widest = 0.0f;
        for (int i = 0; i < n; i++) {
            widths[i] = ui__sheet_line_width(e, wx, track, start[i], len[i]);
            widest = widths[i] > widest ? widths[i] : widest;
        }
        const float bearings = 0.2f * e, room = (float)it->w;
        if (widest - bearings > room) {
            float k = room / (widest - bearings);
            const float kMin = tries == 0 ? fitFloor : minEm / e;
            k = k < kMin ? kMin : k;
            e *= k;
            for (int i = 0; i < n; i++) {
                widths[i] *= k;
            }
        }
        float cap = 0.0f;
        ui__sheet_v_metrics(e, NULL, NULL, NULL, &cap);
        uint8_t *dst = pcov ? pcov : cov;
        const int dw = pcov ? pw : w, dh = pcov ? ph : hgt;
        const float off = (float)(pad / (scale > 0 ? scale : 1));
        if (pcov && tries > 0) {
            memset(pcov, 0, (size_t)pw * (size_t)ph);
        }
        const float pitch = pitchK > 0.0f ? pitchK * e : it->pitch;
        const float first = it->y[lang] + (float)(line - top) -
                            (pitchK > 0.0f ? 0.5f * (float)(n - 1) * pitch : 0.0f);
        for (int i = 0; i < n; i++) {
            float pen = ax;
            if (it->align == UI_ALIGN_CENTER) {
                pen -= widths[i] * 0.5f;
            } else if (it->align == UI_ALIGN_RIGHT) {
                pen -= widths[i];
            }
            /* a measured word in another disc's room (cut to its
               neighbours, the anchor near an edge): moved inside whole,
               without the bearings' allowance, which a smaller setting
               would keep past the same edge */
            const float slack = pcov && ui_menu_text_spills(it) ? 0.0f : 0.5f * bearings;
            const float lo = -slack, hi = room - widths[i] + slack;
            pen = pen > hi ? hi : pen;
            pen = pen < lo ? lo : pen;
            const float base = first + (float)i * pitch + cap * 0.5f;
            ui__sheet_raster_line(dst, dw, dh, dw, e, wx, track, pen + off, base + off + lift,
                                  start[i], len[i], scale);
        }
        embolden(dst, dw, dh, scale, s_boldX, s_boldY);
        s_lastItemEm = e;
        if (!pcov) {
            return;
        }
        int inkTop = -1, bottom = -1;
        s_lastItemCut = inkPast(pcov, pw, ph, pad, &inkTop, &bottom);
        /* a stroke under the strip with free rows above the ink (or over
           it with free rows below): the lines move by the overrun, at most
           by the free rows, then are measured again at the same size */
        const int under = bottom - (pad + hgt - 1), over = pad - inkTop;
        int move = 0;
        if (inkTop >= 0 && under > 0 && inkTop > pad) {
            move = -(under < inkTop - pad ? under : inkTop - pad);
        } else if (inkTop >= 0 && over > 0 && bottom < pad + hgt - 1) {
            move = over < pad + hgt - 1 - bottom ? over : pad + hgt - 1 - bottom;
        }
        if (s_lastItemCut > 0 && move != 0 && tries < 16) {
            lift += (float)move / (float)scale;
            continue;
        }
        if (s_lastItemCut == 0 || !(e > minEm) || tries >= 16) {
            for (int y = 0; y < hgt; y++) {
                memcpy(cov + (size_t)y * (size_t)w, pcov + (size_t)(y + pad) * (size_t)pw + pad,
                       (size_t)w);
            }
            free(pcov);
            return;
        }
        em = e * 0.97f > minEm ? e * 0.97f : minEm;
    }
}

/* whether the last rasterLines set its words whole at fitFloor or more */
static int linesFit(const UiMenuTextItem *it, int lang, float fitFloor)
{
    return s_lastItemCut == 0 && s_lastItemEm >= fitFloor * it->em[lang] - 1e-3f;
}

static void rasterItem(const UiMenuTextItem *it, int lang, int textLang, uint8_t *cov, int scale)
{
    const char *str = ui_str_in((UiLang)textLang, (UiStrId)it->str);
    const char *start[MF_LINES];
    size_t len[MF_LINES];
    const int n = splitLines(str, start, len);
    const int own =
        (UiLang)lang < UI_LANG_COUNT && strcmp(str, ui_str_in((UiLang)lang, (UiStrId)it->str)) == 0;
    const int measure = textLang >= UI_LANG_COMMUNITY_FIRST && !own;
    int top = 0, rows = it->h;
    if (!ui_menu_text_band(it, &top, &rows) || !measure) {
        /* a European item, a strip several sprites share, a word that is
           the sheet's own: in its rows (all of the strip but another
           disc's single sprite's, whose room may be higher) */
        rasterLines(it, lang, start, len, n, measure, UI_MENU_FIT_FLOOR, 1.0f, 0.0f, top, rows, top,
                    cov, scale);
        return;
    }
    /* a translation's word in another disc's single sprite's room, which
       may be narrower than the European rectangle (menu_text.h): no smaller
       than the European floor while the room has a way to hold it.  In
       turn, the first that sets it whole at the floor or more:
         1. as it is, in the sprite's rows;
         2. one line broken in two at the space that leaves the shorter
            longest line, the two about the sprite's line in the room's
            rows (the free rows above and below the sprite);
         3. as it is with the letters narrower, down to
            UI_MENU_FIT_NARROW of their width;
         4. broken and narrower;
       and where none does, as it is at the size that fits (the room's
       share of the European rectangle's 60 %), smaller than the floor. */
    const size_t strip = (size_t)it->w * (size_t)scale * (size_t)it->h * (size_t)scale;
    const char *bs[2] = {start[0], NULL};
    size_t bl[2] = {0, 0};
    if (n == 1) {
        float best = 0.0f;
        for (size_t i = 1; i + 1 < len[0]; i++) {
            if (start[0][i] != ' ') {
                continue;
            }
            const float a =
                ui__sheet_line_width(it->em[lang], it->wx[lang], it->track[lang], start[0], i);
            const float b = ui__sheet_line_width(it->em[lang], it->wx[lang], it->track[lang],
                                                 start[0] + i + 1, len[0] - i - 1);
            const float widest = a > b ? a : b;
            if (!bs[1] || widest < best) {
                best = widest;
                bs[1] = start[0] + i + 1;
                bl[0] = i;
                bl[1] = len[0] - i - 1;
            }
        }
    }
    const float pitchK = it->pitch > 0.0f && it->em[lang] > 0.0f ? it->pitch / it->em[lang] : 1.15f;
    for (int pass = 0; pass < 2; pass++) {
        for (float wxK = 1.0f; wxK >= UI_MENU_FIT_NARROW - 1e-3f; wxK -= 0.03f) {
            if (pass == 0 && wxK < 1.0f) {
                break; /* the letters' own width first, on one line and broken */
            }
            if (pass == 1 && wxK == 1.0f) {
                continue;
            }
            memset(cov, 0, strip);
            rasterLines(it, lang, start, len, n, 1, UI_MENU_FIT_FLOOR, wxK, 0.0f, top, rows, top,
                        cov, scale);
            if (linesFit(it, lang, UI_MENU_FIT_FLOOR)) {
                return;
            }
            if (bs[1]) {
                memset(cov, 0, strip);
                rasterLines(it, lang, bs, bl, 2, 1, UI_MENU_FIT_FLOOR, wxK, pitchK, 0, it->h, top,
                            cov, scale);
                if (linesFit(it, lang, UI_MENU_FIT_FLOOR)) {
                    return;
                }
            }
        }
    }
    memset(cov, 0, strip);
    rasterLines(it, lang, start, len, n, 1, ui_menu_text_fit_floor(it), 1.0f, 0.0f, top, rows, top,
                cov, scale);
}

float ui__menu_strip_em(void)
{
    return s_lastItemEm;
}

int ui__menu_strip_cut(void)
{
    return s_lastItemCut;
}

float ui__menu_strip_wx(void)
{
    return s_lastItemWx;
}

int ui__menu_strip_lines(void)
{
    return s_lastItemLines;
}

int ui__menu_strip_raster(const UiMenuTextItem *it, int lang, uint8_t *out, int w, int h)
{
    /* an item's geometry is per European sheet language (menu_text.h) */
    if (!it || !out || w != it->w || h != it->h || lang < 0 || lang >= UI_LANG_PAL_COUNT) {
        return -1;
    }
    memset(out, 0, (size_t)w * (size_t)h);
    rasterItem(it, lang, (int)ui_menu_words_language(lang), out, 1);
    return 0;
}

/* ---------------------------------------------- a port text's layout */

/* A port text's strip laid out (textStrip's, and the tests' through
   ui__menu_text_raster): its lines, their pens and the first baseline,
   the strip's corner and size, sheet texels. */
typedef struct MfText {
    const char *start[MF_LINES];
    size_t len[MF_LINES];
    int n;
    float em, wx, gap, boldX, boldY, b0, step, pen[MF_LINES];
    int ox, oy, w, h;
} MfText;

/* 0 when the strip has no size; em is the one asked for, g the sheet
   language's geometry */
static int textLayout(const char *utf8, float em, MfGeo g, unsigned layout, MfText *t)
{
    g.gap = geoGap(g, em);
    em *= g.em;
    const char *start[MF_LINES];
    size_t len[MF_LINES];
    const int n = splitLines(utf8, start, len);
    float asc = 0.0f, desc = 0.0f, step = 0.0f, cap = 0.0f;
    ui__sheet_v_metrics(em, &asc, &desc, &step, &cap);
    float b0;
    switch (layout & UI_VALIGN_MASK) {
    case UI_VALIGN_MIDDLE:
        b0 = cap * 0.5f;
        break;
    case UI_VALIGN_BASELINE:
        b0 = 0.0f;
        break;
    default:
        b0 = asc;
        break;
    }
    float pen[MF_LINES], minX = 0.0f, maxX = 0.0f;
    const float gap = ui__sheet_set_kana_gap(g.gap);
    for (int i = 0; i < n; i++) {
        const float w = ui__sheet_line_width(em, g.wx, 0.0f, start[i], len[i]);
        switch (layout & UI_ALIGN_MASK) {
        case UI_ALIGN_CENTER:
            pen[i] = -w * 0.5f;
            break;
        case UI_ALIGN_RIGHT:
            pen[i] = -w;
            break;
        default:
            pen[i] = 0.0f;
            break;
        }
        if (i == 0 || pen[i] < minX) {
            minX = pen[i];
        }
        if (i == 0 || pen[i] + w > maxX) {
            maxX = pen[i] + w;
        }
    }
    ui__sheet_set_kana_gap(gap);
    /* the glyphs' overhang past their advances (italic-free Arimo: a
       fraction of the em) and the rim */
    const float padX = ceilf(em * 2.0f * UI_X_PER_Y * 0.12f) + (float)MF_RIM_X;
    const float padY = ceilf(em * 0.12f) + (float)MF_RIM_Y;
    const int ox = (int)floorf(minX - padX), oy = (int)floorf(b0 - asc - padY);
    int w = (int)ceilf(maxX + padX) - ox;
    int hgt = (int)ceilf(b0 + (float)(n - 1) * step + desc + padY) - oy;
    w = w > MF_MAX_W ? MF_MAX_W : w;
    hgt = hgt > MF_MAX_H ? MF_MAX_H : hgt;
    for (int i = 0; i < n; i++) {
        t->start[i] = start[i];
        t->len[i] = len[i];
        t->pen[i] = pen[i];
    }
    t->n = n;
    t->em = em;
    t->wx = g.wx;
    t->gap = g.gap;
    t->boldX = g.boldX;
    t->boldY = g.boldY;
    t->b0 = b0;
    t->step = step;
    t->ox = ox;
    t->oy = oy;
    t->w = w;
    t->h = hgt;
    return w > 0 && hgt > 0;
}

int ui_menu_text_span(float size, const char *utf8, unsigned flags, float *capTop, float *bottom)
{
    MfText t;
    float desc = 0.0f, cap = 0.0f;
    if (capTop) {
        *capTop = 0.0f;
    }
    if (bottom) {
        *bottom = 0.0f;
    }
    if (!utf8 || !*utf8 || !(size > 0.0f) ||
        !textLayout(utf8, size * 0.5f, sheetGeo(), flags & UI_VALIGN_MASK, &t)) {
        return 0;
    }
    ui__sheet_v_metrics(t.em, NULL, &desc, NULL, &cap);
    /* sheet texels down the strip are field lines: two y units each */
    if (capTop) {
        *capTop = 2.0f * (t.b0 - cap);
    }
    if (bottom) {
        *bottom = 2.0f * (t.b0 + (float)(t.n - 1) * t.step + desc);
    }
    return t.n;
}

/* the laid-out text rasterised at sc strip texels a sheet texel into cov
   (t->w * sc x t->h * sc bytes, zeroed) and made heavier */
static void textRaster(const MfText *t, uint8_t *cov, int sc)
{
    const int n = t->n, w = t->w, hgt = t->h, ox = t->ox, oy = t->oy;
    const float em = t->em, b0 = t->b0, step = t->step;
    const char *const *start = t->start;
    const size_t *len = t->len;
    const float *pen = t->pen;
    const float gap = ui__sheet_set_kana_gap(t->gap);
    for (int i = 0; i < n; i++) {
        ui__sheet_raster_line(cov, w * sc, hgt * sc, w * sc, em, t->wx, 0.0f, pen[i] - (float)ox,
                              b0 + (float)i * step - (float)oy, start[i], len[i], sc);
    }
    ui__sheet_set_kana_gap(gap);
    embolden(cov, w * sc, hgt * sc, sc, t->boldX, t->boldY);
}

#ifdef ICO_RD
/* glyphs from .. to - 1 of a one-line text as textRaster sets them, before
   they are made heavier (cov NULL: none), and the first max glyphs' places
   into out; the line's glyph count */
static int textGlyphs(const MfText *t, uint8_t *cov, int sc, int from, int to, UiSheetGlyph *out,
                      int max)
{
    const float gap = ui__sheet_set_kana_gap(t->gap);
    const int n = ui__sheet_line_glyphs(cov, t->w * sc, t->h * sc, t->w * sc, t->em, t->wx, 0.0f,
                                        t->pen[0] - (float)t->ox, t->b0 - (float)t->oy, t->start[0],
                                        t->len[0], sc, from, to, out, max);
    ui__sheet_set_kana_gap(gap);
    return n;
}
#endif

int ui__menu_text_raster(const char *utf8, float size, unsigned layout, uint8_t **out, int *w,
                         int *h)
{
    MfText t;
    if (!out || !w || !h || !utf8 || !*utf8 || !(size > 0.0f) ||
        !textLayout(utf8, size * 0.5f, sheetGeo(), layout & (UI_ALIGN_MASK | UI_VALIGN_MASK), &t)) {
        return -1;
    }
    uint8_t *cov = calloc((size_t)t.w * (size_t)t.h, 1);
    if (!cov) {
        return -1;
    }
    textRaster(&t, cov, 1);
    *out = cov;
    *w = t.w;
    *h = t.h;
    return 0;
}

/* ---------------------------------------------------------------- inks */

#ifdef ICO_RD
/* the class of an ink and the colour it draws with; 0 when it draws
   nothing (a dark ink's glow) */
static int inkColour(int ink, int rim, const uint8_t rgba[4], int glow, int *cls, uint8_t col[4])
{
    memcpy(col, rgba, 4);
    *cls = classOf(ink, rim);
    if (ink == UI_INK_DARK) {
        if (glow) {
            return 0; /* black letters add nothing to the additive glow */
        }
        col[0] = col[1] = col[2] = 0;
    } else if (ink == UI_INK_GREY) {
        for (int c = 0; c < 3; c++) {
            col[c] = (uint8_t)((col[c] * 151 + 127) / 255);
        }
    }
    return 1;
}
#endif

int ui_menu_font_last_strip(UiMenuStrip *out)
{
    if (out && s_mf.hasLast) {
        *out = s_mf.last;
    }
    return s_mf.hasLast;
}

int ui_menu_font_is_page(uint32_t tex)
{
    for (int c = 0; tex && c < MF_CLASSES; c++) {
        for (int p = 0; p < MF_PAGES; p++) {
            if (mfPage(c, p)->tex == tex) {
                return 1;
            }
        }
    }
    return 0;
}

const uint8_t *ui_menu_font_page(int cls, int page, int *w, int *h)
{
    if (cls < 0 || cls >= MF_CLASSES || page < 0 || page >= MF_PAGES || !mfPage(cls, page)->cov) {
        return NULL;
    }
    if (w) {
        *w = mfPage(cls, page)->w;
    }
    if (h) {
        *h = mfPage(cls, page)->h;
    }
    return mfPage(cls, page)->cov;
}

int ui_menu_font_strip_count(void)
{
    int n = 0;
    for (int i = 0; i < MF_STRIPS; i++) {
        n += s_mf.strips[i].used;
    }
    return n;
}

int ui_menu_font_fallbacks(void)
{
    return s_mf.fallbacks;
}

int ui_menu_font_shelf_reclaims(void)
{
    return s_mf.reclaims;
}

/* the counts logged at 1, 10, 100, ... (a total, not a line a frame) */
#ifdef ICO_RD
static int logCount(int n)
{
    while (n >= 10 && n % 10 == 0) {
        n /= 10;
    }
    return n == 1;
}

/* a word drawn with the plain font: counted and logged */
static void noteFallback(void)
{
    s_mf.fallbacks++;
    if (logCount(s_mf.fallbacks)) {
        fprintf(stderr,
                "ui: menu text: %d words drawn with the plain font so far (%d strips cached, "
                "%d shelves reclaimed)\n",
                s_mf.fallbacks, ui_menu_font_strip_count(), s_mf.reclaims);
    }
}
#endif

/* tests: the strips' scale set (0: mfScale's own); only the drawn path reads it */
#ifdef ICO_RD
static int s_forceScale;
#endif

void ui__menu_force_scale(int scale)
{
#ifdef ICO_RD
    s_forceScale = scale;
#else
    (void)scale;
#endif
}

#ifdef ICO_RD

/* ------------------------------------------------------------ the pages */

/* a page's size at scale sc (MF_PAGE_MAX above) */
static int pageW(int sc)
{
    return sc <= 1 ? MF_PAGE : (MF_PAGE * sc > MF_PAGE_MAX ? MF_PAGE_MAX : MF_PAGE * sc);
}

static int pageH(int sc)
{
    return sc <= 1 ? MF_PAGE : MF_PAGE * sc / 4;
}

/* the page's bytes, and its texture's rows: the rim's below the coverage
   above 1x */
static size_t pageBytes(const MfPage *p)
{
    return (size_t)p->w * (size_t)p->h * (p->scale > 1 ? 2u : 1u);
}

/* the scale the strips drawn now are rasterised at: the output's pixels a
   y unit in overlay mode (the box's height / 448), else the scene's
   texels a GS line (rd_get_scene_scale: 1 at 1x and under the CRT filter),
   to whole strip texels a sheet texel: rounded up from a quarter past
   (2.11 for 1080 lines in the "window" resolution is 2, 2.41 is 3), 1 ..
   ICO_SHEET_SCALE_MAX (4K's 4.8 is 4).  The texels per GS pixel across are
   the same at every aspect (the GS frame is as wide as the aspect asks,
   rd_get_scene_scale) and equal to those down but under the Window
   resolution, whose box keeps the PS2's pixel shape, so the vertical scale
   serves both axes. */
static int mfScale(void)
{
    if (s_forceScale > 0) {
        return s_forceScale > ICO_SHEET_SCALE_MAX ? ICO_SHEET_SCALE_MAX : s_forceScale;
    }
    float k = 1.0f;
    if (ui_overlay_active()) {
        float y0 = 0.0f, y1 = 0.0f;
        ui_overlay_map(0.0f, 0.0f, NULL, &y0);
        ui_overlay_map(0.0f, 1.0f, NULL, &y1);
        k = (y1 - y0) / 16.0f;
    } else {
        rd_get_scene_scale(NULL, &k);
    }
    const int sc = (int)ceilf(k - 0.25f);
    return sc < 1 ? 1 : (sc > ICO_SHEET_SCALE_MAX ? ICO_SHEET_SCALE_MAX : sc);
}

static void freeStrip(MfStrip *s)
{
    free(s->text);
    memset(s, 0, sizeof(*s));
}

static void destroyTex(MfPage *p)
{
    if (p->tex) {
        rd_destroy_texture((RdTex){p->tex});
        p->tex = 0;
    }
}

/* the index of a counter's pieces freed (at the file's end) */
static void dropPieces(void);

/* ui_font_shutdown: the pages, their textures and the strips go */
static void mfShutdown(void)
{
    for (int c = 0; c < MF_CLASSES; c++) {
        for (int p = 0; p < MF_PAGES; p++) {
            destroyTex(mfPage(c, p));
            free(mfPage(c, p)->cov);
            memset(mfPage(c, p), 0, sizeof(MfPage));
        }
    }
    for (int i = 0; i < MF_STRIPS; i++) {
        freeStrip(&s_mf.strips[i]);
    }
    dropPieces();
    s_mf.lightLang = -1;
    s_mf.warnedFull = 0;
    s_mf.hasLast = 0;
}

/* ui_font_forget_textures: rd started again, the ids are stale; the
   coverage stays and is uploaded whole at the next draw */
static void mfForget(void)
{
    for (int c = 0; c < MF_CLASSES; c++) {
        for (int p = 0; p < MF_PAGES; p++) {
            mfPage(c, p)->tex = 0;
        }
    }
    s_mf.lightLang = -1;
    s_mf.hasLast = 0;
}

/* a page no recorded or replayed frame can still name */
static int evictable(const MfPage *p, uint32_t now)
{
    return now - p->lastFrame >= MF_EVICT_FRAMES;
}

/* empties a page: its strips forgotten, its coverage cleared, its texture
   destroyed (made again, whole, at its next draw) */
static void resetPage(int cls, int page)
{
    MfPage *p = mfPage(cls, page);
    for (int i = 0; i < MF_STRIPS; i++) {
        MfStrip *s = &s_mf.strips[i];
        if (s->used && s->cls == cls && s->page == page) {
            freeStrip(s);
        }
    }
    destroyTex(p);
    if (p->cov) {
        memset(p->cov, 0, pageBytes(p));
    }
    p->nShelves = 0;
}

/* a page's coverage gone too: the slot free for a page of any scale */
static void dropPage(int cls, int page)
{
    MfPage *p = mfPage(cls, page);
    resetPage(cls, page);
    free(p->cov);
    memset(p, 0, sizeof(*p));
}

/* an empty page of scale sc in a free slot; 0 without the memory */
static int newPage(MfPage *p, int sc)
{
    p->cov = calloc((size_t)pageW(sc) * (size_t)pageH(sc) * (sc > 1 ? 2u : 1u), 1);
    if (!p->cov) {
        return 0;
    }
    p->scale = sc;
    p->w = pageW(sc);
    p->h = pageH(sc);
    p->nShelves = 0;
    p->tex = 0;
    return 1;
}

static int alignUp(int v, int sc)
{
    const int a = MF_ALIGN * sc;
    return (v + a - 1) / a * a;
}

/* a w x h cell (strip texels) on page p's shelves, its corner on MF_ALIGN
   sheet texels and MF_GAP_X / MF_GAP_Y sheet texels clear of every other
   strip; *shelf its shelf.  In order: the open shelf (the last, which grows
   down to the tallest strip on it), a band an emptied shelf left
   (reclaimShelf: a strip no taller than the band, beside the strips placed
   on it since), a new shelf below the last.  A strip too wide for the open
   shelf closes it, as the single shelf cursor did, so a page whose shelves
   are never emptied is packed as before. */
static int shelfFit(MfPage *p, int w, int h, int *x, int *y, int *shelf)
{
    const int sc = p->scale, gx = MF_GAP_X * sc, gy = MF_GAP_Y * sc;
    const int n = p->nShelves;
    MfShelf *last = n > 0 ? &p->shelves[n - 1] : NULL;
    int i = -1, across = 0;
    if (last) {
        across = last->x + w + gx > p->w;
        if (!across && last->y + h + gy <= p->h) {
            i = n - 1;
        }
    }
    for (int j = 0; i < 0 && j < n - 1; j++) {
        const MfShelf *b = &p->shelves[j];
        if (h <= b->h && b->x + w + gx <= p->w) {
            i = j;
        }
    }
    if (i < 0) {
        if (across) {
            last->x = p->w; /* closed: nothing more goes beside its strips */
        }
        const int ny = last ? alignUp(last->y + last->h + gy, sc) : MF_ORIGIN * sc;
        if (n >= MF_SHELVES || ny + h + gy > p->h) {
            return 0;
        }
        i = p->nShelves++;
        p->shelves[i] = (MfShelf){ny, 0, MF_ORIGIN * sc, 0, 0};
    }
    MfShelf *s = &p->shelves[i];
    *x = s->x;
    *y = s->y;
    *shelf = i;
    s->x = alignUp(s->x + w + gx, sc);
    if (h > s->h) {
        s->h = h; /* the last shelf only: a band's strips are no taller than it */
    }
    s->strips++;
    s->lastFrame = rd_frame_number();
    return 1;
}

/* Empties shelf i of a style's page: its strips forgotten, its rows of
   coverage cleared across the page and, above 1x, the rim's rows of the
   strips' sheet texels and the one round them that placeCoverage wrote
   ([y - scale, y + h + scale): the shelves' MF_GAP_Y of 5 sheet texels
   keeps those clear of a neighbour's, which reach a sheet texel past its
   strips).  At 1x the same rows of the texture are replaced (whole rows of
   the page are contiguous, about 30 KB; the 1x rim is drawn from the
   coverage 6 and 4 texels round a strip, so the band must read empty).
   Above 1x the texture is left as it was: rd keeps one rectangle per
   texture to upload, and the coverage band and the rim band, p->h rows
   apart, would make it most of the page (2.6 MB at 3x); no quad samples a
   reclaimed band (no frame rd keeps names its strips), and placeCoverage
   uploads a new strip with the sheet texel round it, the one its bilinear
   read takes.  The texture stays.  The band keeps its rows for strips no
   taller (shelfFit); empty shelves at the bottom are dropped, so the open
   shelf is the last one with strips. */
static void reclaimShelf(int cls, int page, int i)
{
    MfPage *p = mfPage(cls, page);
    MfShelf *b = &p->shelves[i];
    const int sc = p->scale;
    for (int k = 0; k < MF_STRIPS; k++) {
        MfStrip *s = &s_mf.strips[k];
        if (s->used && s->cls == cls && s->page == page && s->shelf == i) {
            freeStrip(s);
        }
    }
    if (b->h > 0) {
        uint8_t *rows = p->cov + (size_t)b->y * (size_t)p->w;
        memset(rows, 0, (size_t)b->h * (size_t)p->w);
        if (sc == 1 && p->tex) {
            rd_update_texture_rect((RdTex){p->tex}, 0, (uint32_t)b->y, (uint32_t)p->w,
                                   (uint32_t)b->h, rows);
        }
        if (sc > 1) {
            /* CPU side only: placeCoverage uploads what a new strip needs */
            const int ry = b->y - sc, rh = b->h + 2 * sc;
            uint8_t *rim = p->cov + (size_t)p->w * (size_t)p->h + (size_t)ry * (size_t)p->w;
            memset(rim, 0, (size_t)rh * (size_t)p->w);
        }
    }
    b->x = MF_ORIGIN * sc;
    b->strips = 0;
    while (p->nShelves > 0 && p->shelves[p->nShelves - 1].strips == 0) {
        p->nShelves--;
    }
    s_mf.reclaims++;
    if (logCount(s_mf.reclaims)) {
        fprintf(stderr,
                "ui: menu text: %d shelves reclaimed so far (%d strips cached, %d words drawn "
                "with the plain font)\n",
                s_mf.reclaims, ui_menu_font_strip_count(), s_mf.fallbacks);
    }
}

/* a shelf with a block of a counter's pieces on it */
static int holdsPieces(int cls, int page, int shelf)
{
    for (int k = 0; k < MF_STRIPS; k++) {
        const MfStrip *s = &s_mf.strips[k];
        if (s->used && s->item == MF_PIECE && s->cls == cls && s->page == page &&
            s->shelf == shelf) {
            return 1;
        }
    }
    return 0;
}

/* Every shelf with strips that no recorded or replayed frame can still
   name (none drawn for MF_EVICT_FRAMES frames: evictable's rule at a
   shelf's grain) on a style's pages of scale sc (0 any) emptied; returns
   how many.  A page whose words change every tick (a counter beside the
   rows that stay) so keeps its live rows where they are and takes the new
   strips in the bands the old ones left.  sparePieces: not the shelves
   with a counter's pieces (MF_PIECE), wanted again when its numbers come
   round, while they were drawn in the last MF_PIECE_FRAMES frames. */
static int reclaimStale(int cls, int sc, uint32_t now, int sparePieces)
{
    int n = 0;
    for (int pg = 0; pg < MF_PAGES; pg++) {
        MfPage *p = mfPage(cls, pg);
        if (!p->cov || (sc && p->scale != sc)) {
            continue;
        }
        for (int i = p->nShelves - 1; i >= 0; i--) {
            const MfShelf *b = &p->shelves[i];
            if (i < p->nShelves && b->strips > 0 && now - b->lastFrame >= MF_EVICT_FRAMES &&
                !(sparePieces && now - b->lastFrame < MF_PIECE_FRAMES && holdsPieces(cls, pg, i))) {
                reclaimShelf(cls, pg, i);
                n++;
            }
        }
    }
    return n;
}

/* the one shelf drawn longest ago of a style's pages of scale sc that no
   frame can still name, emptied; 0 when there is none */
static int reclaimOldest(int cls, int sc, uint32_t now)
{
    int page = -1, shelf = 0;
    uint32_t age = 0;
    for (int pg = 0; pg < MF_PAGES; pg++) {
        const MfPage *p = mfPage(cls, pg);
        for (int i = 0; p->cov && p->scale == sc && i < p->nShelves; i++) {
            const uint32_t idle = now - p->shelves[i].lastFrame;
            if (p->shelves[i].strips > 0 && idle >= MF_EVICT_FRAMES && idle > age) {
                page = pg;
                shelf = i;
                age = idle;
            }
        }
    }
    if (page < 0) {
        return 0;
    }
    reclaimShelf(cls, page, shelf);
    return 1;
}

/* the page drawn least recently of a style (of scale sc; 0 any) that no
   frame can still name: reset and returned; -1 when every page is in use */
static int evictOne(int cls, int sc, uint32_t now)
{
    int best = -1;
    for (int pg = 0; pg < MF_PAGES; pg++) {
        const MfPage *p = mfPage(cls, pg);
        if (p->cov && (!sc || p->scale == sc) && evictable(p, now) &&
            (best < 0 || p->lastFrame < mfPage(cls, best)->lastFrame)) {
            best = pg;
        }
    }
    if (best >= 0) {
        resetPage(cls, best);
    }
    return best;
}

/* the pages of a style in use at scale sc */
static int pagesOf(int cls, int sc)
{
    int n = 0;
    for (int pg = 0; pg < MF_PAGES; pg++) {
        n += mfPage(cls, pg)->cov != NULL && mfPage(cls, pg)->scale == sc;
    }
    return n;
}

static const char *className(int cls)
{
    /* v0.12.4's three (its size is in the save-state gate's table) */
    static const char *const kName[MF_OLD_CLASSES] = {"light", "faint", "plain"};
    return cls == MF_WHITE ? "white" : kName[cls];
}

/* a w x h cell on a new page of scale sc, in a free slot or one of another
   scale that no frame can still name; 0 when there is none */
static int openPage(int cls, int sc, uint32_t now, int w, int h, int *page, int *x, int *y,
                    int *shelf)
{
    for (int pg = 0; pg < MF_PAGES; pg++) {
        MfPage *p = mfPage(cls, pg);
        if (p->cov && p->scale != sc && evictable(p, now)) {
            dropPage(cls, pg);
        }
        if (!p->cov) {
            if (!newPage(p, sc)) {
                return 0;
            }
            fprintf(stderr,
                    "ui: menu text: page %d of the %s style opened at %dx: %d x %d texels, %zu KB "
                    "(%d in use)\n",
                    pg, className(cls), sc, p->w, p->h, pageBytes(p) / 1024u, pagesOf(cls, sc));
            if (shelfFit(p, w, h, x, y, shelf)) {
                *page = pg;
                return 1;
            }
        }
    }
    return 0;
}

/* a w x h cell on a page of scale sc in use */
static int fitCell(int cls, int sc, int w, int h, int *page, int *x, int *y, int *shelf)
{
    for (int pg = 0; pg < MF_PAGES; pg++) {
        MfPage *p = mfPage(cls, pg);
        if (p->cov && p->scale == sc && shelfFit(p, w, h, x, y, shelf)) {
            *page = pg;
            return 1;
        }
    }
    return 0;
}

/* room for a w x h strip (strip texels) of scale sc in a style's pages, in
   order: a shelf of a page of that scale in use; the same after the stale
   shelves of those pages without a counter's pieces are emptied, then after
   every stale one is (reclaimStale); a new page (in a free slot or one of
   another scale that no frame can still name); the least recently drawn
   page of the scale reset.  Only when every shelf of every page holds a
   strip some frame still draws is nothing found.  keep: the strip is a
   block of a counter's pieces, so a new page (MF_PIECE_PAGES at most) comes
   before a shelf of such pieces is emptied, and those go one by one, the
   one drawn longest ago first, so a counter keeps its own. */
static int allocCell(int cls, int sc, int w, int h, int keep, int *page, int *x, int *y, int *shelf)
{
    if (w > pageW(sc) - (MF_ORIGIN + MF_GAP_X) * sc ||
        h > pageH(sc) - (MF_ORIGIN + MF_GAP_Y) * sc) {
        return 0;
    }
    const uint32_t now = rd_frame_number();
    if (fitCell(cls, sc, w, h, page, x, y, shelf) ||
        (reclaimStale(cls, sc, now, 1) > 0 && fitCell(cls, sc, w, h, page, x, y, shelf)) ||
        (keep && pagesOf(cls, sc) < MF_PIECE_PAGES &&
         openPage(cls, sc, now, w, h, page, x, y, shelf))) {
        return 1;
    }
    while (keep ? reclaimOldest(cls, sc, now) : reclaimStale(cls, sc, now, 0) > 0) {
        if (fitCell(cls, sc, w, h, page, x, y, shelf)) {
            return 1;
        }
    }
    if (openPage(cls, sc, now, w, h, page, x, y, shelf)) {
        return 1;
    }
    const int pg = evictOne(cls, sc, now);
    if (pg >= 0 && shelfFit(mfPage(cls, pg), w, h, x, y, shelf)) {
        *page = pg;
        return 1;
    }
    if (!s_mf.warnedFull) {
        s_mf.warnedFull = 1;
        fprintf(stderr, "ui: the menu text pages are full; words that do not fit are drawn "
                        "with the plain font until a page is free\n");
    }
    return 0;
}

/* a free strip slot; when every slot is taken, the shelves of every style
   and scale that no frame can still name are emptied (their strips with
   them), else a page that no frame can still name is reset */
static MfStrip *newStrip(void)
{
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < MF_STRIPS; i++) {
            if (!s_mf.strips[i].used) {
                return &s_mf.strips[i];
            }
        }
        if (pass > 0) {
            break;
        }
        const uint32_t now = rd_frame_number();
        int freed = 0;
        for (int c = 0; c < MF_CLASSES; c++) {
            freed += reclaimStale(c, 0, now, 0);
        }
        for (int c = 0; c < MF_CLASSES && !freed; c++) {
            freed = evictOne(c, 0, now) >= 0;
        }
        if (!freed) {
            break;
        }
    }
    if (!s_mf.warnedFull) {
        s_mf.warnedFull = 1;
        fprintf(stderr, "ui: the menu text strips are full; words that do not fit are drawn "
                        "with the plain font until a strip is free\n");
    }
    return NULL;
}

/* the strip's coverage (w x h bytes) into its page, and onto the page's
   texture when it has one.  Above 1x the coverage goes up over the strip
   and the sheet texel round it ([x - scale, x + w + scale) x [y - scale,
   y + h + scale), from the page's coverage), as the rim does: a reclaimed
   band is cleared on the CPU side only (reclaimShelf), so the border the
   bilinear read takes round a new strip reaches the texture here. */
static void placeCoverage(const MfStrip *s, const uint8_t *cov)
{
    MfPage *p = mfPage(s->cls, s->page);
    const int w = s->w * s->scale, h = s->h * s->scale;
    for (int r = 0; r < h; r++) {
        memcpy(p->cov + (size_t)(s->y + r) * (size_t)p->w + (size_t)s->x,
               cov + (size_t)r * (size_t)w, (size_t)w);
    }
    if (p->scale == 1) {
        if (p->tex) {
            rd_update_texture_rect((RdTex){p->tex}, (uint32_t)s->x, (uint32_t)s->y, (uint32_t)w,
                                   (uint32_t)h, cov);
        }
        return;
    }
    /* the rim below, over the strip and the sheet texel round it that
       the magnified rim's bilinear read takes (one value a
       sheet texel; the gaps keep other strips' rims out) */
    uint8_t *rim = p->cov + (size_t)p->w * (size_t)p->h;
    const int sc = p->scale;
    const int rx = s->x - sc, ry = s->y - sc, rw = w + 2 * sc, rh = h + 2 * sc;
    rd_sheet_rim(p->cov, (uint32_t)p->w, (uint32_t)p->h, (uint32_t)p->scale, rx, ry, rw, rh, rim);
    if (!p->tex) {
        return;
    }
    uint8_t *px = malloc((size_t)rw * (size_t)rh);
    if (!px) {
        /* the strip itself at least, as before the border was uploaded */
        rd_update_texture_rect((RdTex){p->tex}, (uint32_t)s->x, (uint32_t)s->y, (uint32_t)w,
                               (uint32_t)h, cov);
        return;
    }
    for (int r = 0; r < rh; r++) {
        memcpy(px + (size_t)r * (size_t)rw, p->cov + (size_t)(ry + r) * (size_t)p->w + (size_t)rx,
               (size_t)rw);
    }
    rd_update_texture_rect((RdTex){p->tex}, (uint32_t)rx, (uint32_t)ry, (uint32_t)rw, (uint32_t)rh,
                           px);
    for (int r = 0; r < rh; r++) {
        memcpy(px + (size_t)r * (size_t)rw, rim + (size_t)(ry + r) * (size_t)p->w + (size_t)rx,
               (size_t)rw);
    }
    rd_update_texture_rect((RdTex){p->tex}, (uint32_t)rx, (uint32_t)(p->h + ry), (uint32_t)rw,
                           (uint32_t)rh, px);
    free(px);
}

/* the bytes placeCoverage writes to the page's texture for s (0 before it
   has one) */
static size_t stripBytes(const MfStrip *s)
{
    const MfPage *p = mfPage(s->cls, s->page);
    const size_t w = (size_t)s->w * (size_t)s->scale, h = (size_t)s->h * (size_t)s->scale;
    const size_t b = 2u * (size_t)s->scale;
    return !p->tex ? 0 : s->scale > 1 ? 2u * (w + b) * (h + b) : w * h;
}

/* the page's texture, made whole from the coverage at its first draw, in
   its style's current ink */
static uint32_t pageTex(int cls, int page, int lang)
{
    MfPage *p = mfPage(cls, page);
    if (!p->tex && p->cov) {
        const UiSheetInk *k = classInk(cls, lang);
        const RdSheetStyle st = {k->rimOn,  k->rimLevel,  k->fillLevel,
                                 k->dither, k->rimWeight, (uint8_t)p->scale};
        const char *const clsName = className(cls);
        char name[48];
        if (p->scale > 1) {
            snprintf(name, sizeof(name), "ui menu text %s p%d %dx", clsName, page, p->scale);
        } else {
            snprintf(name, sizeof(name), "ui menu text %s p%d", clsName, page);
        }
        p->tex = rd_create_texture_sheet((uint32_t)p->w, (uint32_t)(p->scale > 1 ? 2 * p->h : p->h),
                                         p->cov, &st, name)
                     .id;
        ui__set_menu_font_hooks(mfShutdown, mfForget);
    }
    p->lastFrame = rd_frame_number();
    return p->tex;
}

/* a strip drawn now: its shelf too (reclaimShelf leaves a shelf that some
   frame still draws), and its page before pageTex marks it: the next piece
   of the same counter may look for a page to empty */
static void touchStrip(const MfStrip *s)
{
    MfPage *p = mfPage(s->cls, s->page);
    p->lastFrame = rd_frame_number();
    if (s->shelf >= 0 && s->shelf < p->nShelves) {
        p->shelves[s->shelf].lastFrame = rd_frame_number();
    }
}

/* the light and faint pages restyled for lang (its rim and fill levels):
   read at the replay, so nothing is rasterised again */
static void styleLight(int lang)
{
    if (lang == s_mf.lightLang) {
        return;
    }
    for (int c = MF_LIGHT; c <= MF_FAINT; c++) {
        const UiSheetInk *k = classInk(c, lang);
        for (int p = 0; p < MF_PAGES; p++) {
            if (mfPage(c, p)->tex) {
                const RdSheetStyle st = {k->rimOn,  k->rimLevel,  k->fillLevel,
                                         k->dither, k->rimWeight, (uint8_t)mfPage(c, p)->scale};
                rd_set_texture_sheet_style((RdTex){mfPage(c, p)->tex}, &st);
            }
        }
    }
    s_mf.lightLang = lang;
}

static uint64_t hashBytes(uint64_t h, const void *data, size_t n)
{
    const uint8_t *b = data;
    for (size_t i = 0; i < n; i++) {
        h = (h ^ b[i]) * 0x100000001B3ull;
    }
    return h;
}

/* ------------------------------------------------------- an item's strip */

static MfStrip *itemStrip(const UiMenuTextItem *it, int item, int lang, int textLang, int cls,
                          int sc)
{
    uint64_t h = 0xCBF29CE484222325ull;
    h = hashBytes(h, &item, sizeof(item));
    h = hashBytes(h, &lang, sizeof(lang));
    h = hashBytes(h, &cls, sizeof(cls));
    if (sc > 1) {
        h = hashBytes(h, &sc, sizeof(sc));
    }
    /* words in another language than the sheet's: another strip (the
       sheet's own words hash as they always have) */
    if (textLang != lang) {
        h = hashBytes(h, &textLang, sizeof(textLang));
    }
    for (int i = 0; i < MF_STRIPS; i++) {
        MfStrip *s = &s_mf.strips[i];
        if (s->used && s->hash == h && !s->text && s->item == item && s->lang == lang &&
            s->textLang == textLang && s->cls == cls && s->scale == sc) {
            touchStrip(s);
            return s;
        }
    }
    const int w = it->w, hgt = it->h;
    MfStrip *s = newStrip();
    int page, x, y, shelf;
    if (!s || !allocCell(cls, sc, w * sc, hgt * sc, 0, &page, &x, &y, &shelf)) {
        return NULL;
    }
    uint8_t *cov = calloc((size_t)(w * sc) * (size_t)(hgt * sc), 1);
    if (!cov) {
        return NULL;
    }
    rasterItem(it, lang, textLang, cov, sc);
    memset(s, 0, sizeof(*s));
    s->used = 1;
    s->hash = h;
    s->item = item;
    s->lang = lang;
    s->textLang = textLang;
    s->em = it->em[lang];
    s->scale = sc;
    s->cls = cls;
    s->page = page;
    s->x = x;
    s->y = y;
    s->shelf = shelf;
    s->w = w;
    s->h = hgt;
    placeCoverage(s, cov);
    noteStrip(NULL, stripBytes(s));
    touchStrip(s);
    free(cov);
    return s;
}

/* ---------------------------------------------------- a port text's strip */

static MfStrip *textStrip(const char *utf8, float em, unsigned layout, int cls, int sc, int counter)
{
    /* the sheet language's geometry is part of the strip (a language
       change draws its words anew) */
    const MfGeo g = sheetGeo();
    uint64_t h = 0xCBF29CE484222325ull;
    h = hashBytes(h, utf8, strlen(utf8));
    h = hashBytes(h, &em, sizeof(em));
    h = hashBytes(h, &g, sizeof(g));
    h = hashBytes(h, &layout, sizeof(layout));
    h = hashBytes(h, &cls, sizeof(cls));
    if (sc > 1) {
        h = hashBytes(h, &sc, sizeof(sc));
    }
    /* Chinese text draws its ideographs from the Chinese font first
       (font.c ui__font_prefer_chinese), the Japanese text's from the
       Japanese one: the same words, another face */
    if (ui__font_chinese_first()) {
        h = hashBytes(h, "zh", 2);
    }
    for (int i = 0; i < MF_STRIPS; i++) {
        MfStrip *s = &s_mf.strips[i];
        if (s->used && s->hash == h && s->text && s->item == -1 && s->cls == cls &&
            s->scale == sc && s->em == em && memcmp(&s->geo, &g, sizeof(g)) == 0 &&
            s->layout == layout && strcmp(s->text, utf8) == 0) {
            touchStrip(s);
            return s;
        }
    }
    MfText t;
    if (!textLayout(utf8, em, g, layout, &t)) {
        return NULL;
    }
    const int w = t.w, hgt = t.h, ox = t.ox, oy = t.oy;
    MfStrip *s = newStrip();
    int page, x, y, shelf;
    if (!s || !allocCell(cls, sc, w * sc, hgt * sc, 0, &page, &x, &y, &shelf)) {
        return NULL;
    }
    uint8_t *cov = calloc((size_t)(w * sc) * (size_t)(hgt * sc), 1);
    char *copy = malloc(strlen(utf8) + 1);
    if (!cov || !copy) {
        free(cov);
        free(copy);
        return NULL;
    }
    strcpy(copy, utf8);
    textRaster(&t, cov, sc);
    memset(s, 0, sizeof(*s));
    s->used = 1;
    s->hash = h;
    s->text = copy;
    s->item = -1;
    s->lang = -1;
    s->textLang = -1;
    s->em = em;
    s->geo = g;
    s->layout = layout;
    s->scale = sc;
    s->cls = cls;
    s->page = page;
    s->x = x;
    s->y = y;
    s->shelf = shelf;
    s->w = w;
    s->h = hgt;
    s->ox = ox;
    s->oy = oy;
    placeCoverage(s, cov);
    noteStrip(counter ? utf8 : NULL, stripBytes(s));
    touchStrip(s);
    free(cov);
    return s;
}

/* ------------------------------------------------------ a counter's pieces */

/* A text whose numbers change while it shows (font.h UI_COUNTER) as a whole
   strip is a new strip, and an upload into its page, for every number: the
   Models viewer's "Frame N / M" made one a tick.  Its strip is instead put
   together from pieces that are kept: the whole strip cut into columns down
   the middle of each digit, and of the fixed letters beside a number, each
   piece two half digits and the gap between them, or a run of fixed letters.

   The picture is the whole strip's, texel for texel, because a piece is cut
   out of it: every letter that reaches a piece's columns is rasterised at
   the whole line's pen, the outline is made from all of them, and the
   piece's first column stays a multiple of MF_ALIGN from the strip's, so
   the dither is the same.

   A piece is found twice over:
   - by its letters (MfKey): every letter with ink near enough to change a
     texel of its columns (MF_REACH_ALL), at its pen.  The same letters make
     the same texels, so a piece whose letters are known is not rasterised;
   - by its texels (MfCell): other letters often make the same ones, because
     the outline of the digit a cut goes through covers what a digit further
     off would add.  In a narrow cell (the Korean sheets' digits, a row
     shrunk to fit) the letters within reach are four or five digits, a
     thousand sets of them and more a place, but the pictures they make are
     few: 273 for a count to 1000 at the Korean rows' size.  Letters that
     are new but make a kept picture cost a raster and no upload.
   Both are looked up by a hash and then compared whole, the letters with
   the ones kept beside the hash and the texels with the page's: two that
   share a hash stay two pieces.
   Under MF_NARROW texels a cell, half a digit's outline no longer covers
   its neighbours', and a piece of two halves shows what four digits make;
   there the cuts go between the digits, and a piece is one digit as its two
   neighbours leave it (ctest menu_text_warm_*'s sheets and sizes: at most about a
   page of pieces for a count to 1000, where cuts down the middles take up
   to 1.6).
   So what a page holds is bounded by the different pictures of a counter's
   columns at any pitch, and once its numbers have come round nothing is
   written.  ctest menu_text_warm_* holds both: the picture over every three
   digits, and no write once warm, over the sheets' geometries, the sizes
   down to the smallest a row is shrunk to, and every scale.

   The pieces lie side by side in blocks: a block is one strip of the pages
   (MfStrip.item MF_PIECE, hash its number, ox its next free column), and
   each piece in it holds only the columns it shows and those the draw reads
   beside them (a sheet texel above 1x, where the outline is on the page;
   the outline's reach at 1x, where the shader makes it).  A block whose
   shelf is emptied takes its pieces with it: a cell names its block's
   number, which is never given again.

   A cut beside a number goes only through a letter whose middle is
   MF_REACH_ALL from the digit's cell ("e" in "Frame 12", not ":" in "1:23",
   which stays in the piece of its two digits). */
#define MF_REACH 4        /* columns: ICO_SHEET_WX's last weight above 0 */
#define MF_REACH_ALL 6    /* the same with the bilinear and the emboldened column */
#define MF_NARROW 5.5f    /* sheet texels: a digit's cell under it is cut at its sides */
#define MF_LINE_GLYPHS 96 /* glyphs of a counter's line; a longer one is drawn whole */
#define MF_BLOCK_W 496    /* a block's columns (two side by side on a page), sheet texels */
#define MF_CELLS 4096     /* pieces kept at once */
#define MF_KEYS 16384     /* sets of letters known at once, MF_WAYS to a bucket */
#define MF_WAYS 8
#define MF_PAD (2 * MF_ALIGN) /* sheet texels beside a piece's raster */
_Static_assert(ICO_SHEET_RX == 6 && ICO_SHEET_WX_5 == 0 && ICO_SHEET_WX_6 == 0,
               "the outline reaches MF_REACH columns");

/* a kept piece: where its texels are */
typedef struct MfCell {
    uint64_t texels; /* the hash of what it shows, its style, scale and size */
    uint32_t serial; /* its number, never given again; 0: none */
    uint32_t block;  /* its block's (MfStrip.hash) */
    uint16_t strip;  /* the block in s_mf.strips */
    uint16_t x;      /* its first column in the block, sheet texels */
    uint16_t w;      /* its columns there */
    uint16_t lead;   /* those before the ones it shows */
    uint16_t shown;
} MfCell;

/* what the letters' hash is made of, to be compared: a counter's style and
   place, then the letters themselves */
typedef struct MfLook {
    float em;
    MfGeo geo;
    unsigned layout;
    int cls, sc, zh;
    int c0, c1, line; /* the slice's columns, the whole strip's */
    float pen;        /* the first letter's */
} MfLook;

typedef struct MfLetters {
    MfLook look;
    size_t n;
    char text[]; /* n bytes */
} MfLetters;

/* a set of letters and the piece they make */
typedef struct MfKey {
    uint64_t letters;
    uint32_t serial; /* the cell's; another there: forgotten */
    uint16_t cell;
    uint16_t frame; /* the low bits of rd_frame_number at its last draw */
    MfLetters *of;  /* the letters */
} MfKey;

typedef struct MfPieces {
    MfCell cells[MF_CELLS];
    MfKey keys[MF_KEYS];
    uint32_t cellSerial, blockSerial;
} MfPieces;

/* the pieces' index, made at the first counter (at the file's end) */
static MfPieces **piecesAt(void);
/* a piece's hash, as a test may shorten it (at the file's end) */
static uint64_t pieceHash(uint64_t h);
/* a piece rasterised: counted (at the file's end) */
static void noteRaster(void);

typedef struct MfSlice {
    const MfStrip *s; /* the block */
    int c0, c1;       /* the whole strip's columns it shows, sheet texels */
    int at;           /* the whole strip's column its first one is */
    int x, w;         /* the piece's columns in the block */
} MfSlice;

/* a piece's raster: its columns of the whole strip with MF_PAD round them,
   its rows with a sheet texel above and below */
typedef struct MfRaster {
    int sc, at, rows;   /* at: the whole strip's column of the first one, sheet texels */
    int w, h;           /* strip texels */
    uint8_t *cov, *rim; /* the coverage and the outline of it */
} MfRaster;

static int isDigit(const UiSheetGlyph *g)
{
    return g->cp >= '0' && g->cp <= '9';
}

/* the glyph beside i in direction d that is not a space; -1 none */
static int inkBeside(const UiSheetGlyph *g, int n, int i, int d)
{
    do {
        i += d;
    } while (i >= 0 && i < n && g[i].x1 <= g[i].x0);
    return i >= 0 && i < n ? i : -1;
}

/* a digit whose cell is cut at its sides */
static int isNarrow(const UiSheetGlyph *g, int sc)
{
    return isDigit(g) && g->adv < MF_NARROW * (float)sc;
}

/* the column a cut goes down at glyph i, sheet texels; -1 for none.  A
   digit's is the middle of its cell, or a narrow one's side (and the side
   of what follows it), the same for all ten */
static int cutAt(const UiSheetGlyph *g, int n, int i, int sc)
{
    if (isNarrow(&g[i], sc) || (i > 0 && isNarrow(&g[i - 1], sc))) {
        return (int)lroundf(g[i].pen / (float)sc);
    }
    if (isDigit(&g[i])) {
        return (int)lroundf((g[i].pen + g[i].adv * 0.5f) / (float)sc);
    }
    if (g[i].x1 <= g[i].x0) {
        return -1;
    }
    const int l = inkBeside(g, n, i, -1), r = inkBeside(g, n, i, 1);
    const int dl = l >= 0 && isDigit(&g[l]), dr = r >= 0 && isDigit(&g[r]);
    if (!dl && !dr) {
        return -1;
    }
    const int c = (int)lroundf((float)(g[i].x0 + g[i].x1) * 0.5f / (float)sc);
    if ((dl && g[l].pen + g[l].adv > (float)((c - MF_REACH_ALL) * sc)) ||
        (dr && g[r].pen < (float)((c + MF_REACH_ALL) * sc))) {
        return -1;
    }
    return c;
}

/* t's glyphs from .. to - 1 round a slice's columns, and their outline
   there; 0 without the memory */
static int pieceRaster(MfRaster *l, const MfText *t, int sc, int from, int to, const MfSlice *sl)
{
    const int line = t->w * sc, h = t->h * sc;
    l->sc = sc;
    l->at = sl->at - MF_PAD;
    l->rows = t->h;
    l->w = (sl->w + 2 * MF_PAD) * sc;
    l->h = h + 2 * sc;
    const size_t size = (size_t)l->w * (size_t)l->h;
    uint8_t *own = calloc((size_t)line * (size_t)h, 1);
    l->cov = calloc(2 * size, 1);
    if (!own || !l->cov) {
        free(own);
        free(l->cov);
        return 0;
    }
    l->rim = l->cov + size;
    if (to > from) {
        textGlyphs(t, own, sc, from, to, NULL, 0);
        const int a = l->at * sc, x0 = a > 0 ? a : 0, x1 = a + l->w < line ? a + l->w : line;
        for (int r = 0; r < h && x1 > x0; r++) {
            memcpy(l->cov + (size_t)(sc + r) * (size_t)l->w + (size_t)(x0 - a),
                   own + (size_t)r * (size_t)line + (size_t)x0, (size_t)(x1 - x0));
        }
        embolden(l->cov, l->w, l->h, sc, t->boldX, t->boldY);
        rd_sheet_rim(l->cov, (uint32_t)l->w, (uint32_t)l->h, (uint32_t)sc, MF_PAD * sc, 0,
                     sl->w * sc, l->h, l->rim);
    }
    free(own);
    return 1;
}

/* the hash of what a slice shows: the coverage and the outline of its
   columns and of the texel beside them that a bilinear read takes */
static uint64_t sliceTexels(const MfRaster *l, const MfSlice *sl, int cls)
{
    const int of[] = {cls, l->sc, l->rows, sl->w, sl->c0 - sl->at, sl->c1 - sl->c0};
    uint64_t h = hashBytes(0xCBF29CE484222325ull, of, sizeof(of));
    const size_t x = (size_t)((sl->c0 - l->at) * l->sc - 1);
    const size_t n = (size_t)((sl->c1 - sl->c0) * l->sc + 2);
    for (int r = 0; r < l->h; r++) {
        h = hashBytes(h, l->cov + (size_t)r * (size_t)l->w + x, n);
        h = hashBytes(h, l->rim + (size_t)r * (size_t)l->w + x, n);
    }
    return pieceHash(h);
}

static int cellLives(const MfCell *c)
{
    const MfStrip *s = &s_mf.strips[c->strip];
    return c->serial != 0 && s->used && s->item == MF_PIECE && s->hash == c->block;
}

/* a block of style cls and scale sc for pieces of h rows with w columns
   free, one in use or a new one; NULL without room */
static MfStrip *blockFor(MfPieces *pc, int cls, int sc, int w, int h)
{
    for (int i = 0; i < MF_STRIPS; i++) {
        MfStrip *s = &s_mf.strips[i];
        if (s->used && s->item == MF_PIECE && s->cls == cls && s->scale == sc && s->h == h &&
            s->ox + w <= s->w) {
            return s;
        }
    }
    const int bw = w > MF_BLOCK_W ? w : MF_BLOCK_W;
    MfStrip *s = newStrip();
    int page, x, y, shelf;
    if (!s || !allocCell(cls, sc, bw * sc, h * sc, 1, &page, &x, &y, &shelf)) {
        return NULL;
    }
    memset(s, 0, sizeof(*s));
    s->used = 1;
    s->hash = ++pc->blockSerial;
    s->item = MF_PIECE;
    s->lang = -1;
    s->textLang = -1;
    s->scale = sc;
    s->cls = cls;
    s->page = page;
    s->x = x;
    s->y = y;
    s->shelf = shelf;
    s->w = bw;
    s->h = h;
    return s;
}

/* a cell for a new piece: one never used or whose block is gone; when all
   are taken the shelves no frame can still name are emptied; -1 none */
static int freeCell(const MfPieces *pc)
{
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < MF_CELLS; i++) {
            if (!cellLives(&pc->cells[i])) {
                return i;
            }
        }
        for (int c = 0; c < MF_CLASSES && pass == 0; c++) {
            reclaimStale(c, 0, rd_frame_number(), 0);
        }
    }
    return -1;
}

/* a slice's raster into its block's place on the page, and
   onto the page's texture when it has one; the bytes that writes.  Above 1x
   both planes with the sheet texel above and below, which the bilinear read
   takes (placeCoverage) */
static size_t placePiece(const MfRaster *l, const MfSlice *sl)
{
    const MfStrip *s = sl->s;
    MfPage *p = mfPage(s->cls, s->page);
    const int sc = l->sc, planes = sc > 1 ? 2 : 1, over = sc > 1 ? sc : 0;
    const int w = sl->w * sc, h = s->h * sc + 2 * over;
    const int x = s->x + sl->x * sc, y = s->y - over;
    size_t bytes = 0;
    uint8_t *px = p->tex ? malloc((size_t)w * (size_t)h) : NULL;
    for (int k = 0; k < planes; k++) {
        const uint8_t *from =
            (k ? l->rim : l->cov) + (size_t)(sc - over) * (size_t)l->w + (size_t)(MF_PAD * sc);
        uint8_t *to = p->cov + ((size_t)(k * p->h) + (size_t)y) * (size_t)p->w + (size_t)x;
        for (int r = 0; r < h; r++) {
            memcpy(to + (size_t)r * (size_t)p->w, from + (size_t)r * (size_t)l->w, (size_t)w);
            if (px) {
                memcpy(px + (size_t)r * (size_t)w, from + (size_t)r * (size_t)l->w, (size_t)w);
            }
        }
        if (px) {
            rd_update_texture_rect((RdTex){p->tex}, (uint32_t)x, (uint32_t)(k * p->h + y),
                                   (uint32_t)w, (uint32_t)h, px);
            bytes += (size_t)w * (size_t)h;
        }
    }
    if (p->tex && !px) {
        destroyTex(p); /* made again, whole, at its next draw */
    }
    free(px);
    return bytes;
}

/* a kept piece shows what slice sl's raster l does (sliceTexels' bytes): its
   columns on the page, and the outline there, which at 1x is made from them
   as the shader makes it */
static int cellShows(const MfCell *c, const MfRaster *l, const MfSlice *sl, int cls)
{
    const MfStrip *s = &s_mf.strips[c->strip];
    const int sc = l->sc;
    if (s->cls != cls || s->scale != sc || s->h != l->rows || c->w != sl->w ||
        c->lead != sl->c0 - sl->at || c->shown != sl->c1 - sl->c0) {
        return 0;
    }
    const MfPage *p = mfPage(cls, s->page);
    if (!p->cov) {
        return 0;
    }
    /* above 1x the page has the texel rows above and below; at 1x they are
       the raster's own, empty */
    const int over = sc > 1 ? sc : 0;
    const size_t skip = (size_t)(c->lead * sc - 1), n = (size_t)(c->shown * sc + 2);
    const size_t at = (size_t)(MF_PAD * sc) + skip;
    const uint8_t *page =
        p->cov + (size_t)(s->y - over) * (size_t)p->w + (size_t)(s->x + c->x * sc);
    for (int r = 0; r < s->h * sc + 2 * over; r++) {
        const size_t row = (size_t)(sc - over + r) * (size_t)l->w + at;
        const uint8_t *q = page + (size_t)r * (size_t)p->w + skip;
        if (memcmp(l->cov + row, q, n) != 0 ||
            (sc > 1 && memcmp(l->rim + row, q + (size_t)p->h * (size_t)p->w, n) != 0)) {
            return 0;
        }
    }
    if (sc > 1) {
        return 1;
    }
    const size_t size = (size_t)l->w * (size_t)l->h;
    uint8_t *own = calloc(2 * size, 1);
    if (!own) {
        return 0;
    }
    for (int r = 0; r < s->h; r++) {
        memcpy(own + (size_t)(1 + r) * (size_t)l->w + MF_PAD, page + (size_t)r * (size_t)p->w,
               c->w);
    }
    rd_sheet_rim(own, (uint32_t)l->w, (uint32_t)l->h, 1, MF_PAD, 0, sl->w, l->h, own + size);
    int same = 1;
    for (int r = 0; r < l->h && same; r++) {
        const size_t row = (size_t)r * (size_t)l->w + at;
        same = memcmp(l->rim + row, own + size + row, n) == 0;
    }
    free(own);
    return same;
}

static int sameLetters(const MfLetters *k, const MfLook *look, const char *text, size_t n)
{
    return k != NULL && k->n == n && memcmp(&k->look, look, sizeof(*look)) == 0 &&
           memcmp(k->text, text, n) == 0;
}

/* The piece that shows a slice's columns, into its s and x: known by its
   letters, or by its texels, or new; 0 without room */
static int findPiece(MfPieces *pc, const MfText *t, const char *utf8, MfLook look,
                     const UiSheetGlyph *gl, int n, MfSlice *sl)
{
    const int sc = look.sc, cls = look.cls;
    /* the columns kept: those shown and what the draw reads beside them */
    const int beside = sc > 1 ? 1 : MF_REACH + 1;
    const int a = sl->c0 - beside;
    sl->at = a >= 0 ? a / MF_ALIGN * MF_ALIGN : -((-a + MF_ALIGN - 1) / MF_ALIGN) * MF_ALIGN;
    sl->w = (sl->c1 + beside - sl->at + MF_ALIGN - 1) / MF_ALIGN * MF_ALIGN;

    /* every letter whose ink reaches the columns, and where */
    int from = n, to = 0;
    for (int i = 0; i < n; i++) {
        if (gl[i].x1 > gl[i].x0 && gl[i].x0 < (sl->c1 + MF_REACH_ALL) * sc &&
            gl[i].x1 > (sl->c0 - MF_REACH_ALL) * sc) {
            from = i < from ? i : from;
            to = i + 1;
        }
    }
    const char *letters = utf8;
    size_t len = 0;
    look.c0 = sl->c0;
    look.c1 = sl->c1;
    look.line = t->w; /* the raster's edge */
    if (to > from) {
        letters = utf8 + gl[from].at;
        len = (to < n ? (size_t)gl[to].at : strlen(utf8)) - (size_t)gl[from].at;
        look.pen = gl[from].pen;
    }
    const uint64_t h =
        pieceHash(hashBytes(hashBytes(0xCBF29CE484222325ull, &look, sizeof(look)), letters, len));
    const uint16_t now = (uint16_t)rd_frame_number();
    /* FNV's last bytes hardly reach its high bits: spread before the bucket,
       or a counter's numbers share a few and push each other out */
    const uint32_t bucket = (uint32_t)(h * 0x9E3779B97F4A7C15ull >> 32) % (MF_KEYS / MF_WAYS);
    MfKey *const way = &pc->keys[bucket * MF_WAYS];
    MfKey *key = NULL;
    for (int i = 0; i < MF_WAYS && !key; i++) {
        key = way[i].serial && way[i].letters == h && sameLetters(way[i].of, &look, letters, len)
                  ? &way[i]
                  : NULL;
    }
    int at = -1;
    if (key && pc->cells[key->cell].serial == key->serial && cellLives(&pc->cells[key->cell])) {
        at = key->cell;
    }
    if (at < 0) {
        MfRaster l;
        if (!pieceRaster(&l, t, sc, from, to, sl)) {
            return 0;
        }
        noteRaster();
        const uint64_t texels = sliceTexels(&l, sl, cls);
        for (int i = 0; i < MF_CELLS && at < 0; i++) {
            at = pc->cells[i].texels == texels && cellLives(&pc->cells[i]) &&
                         cellShows(&pc->cells[i], &l, sl, cls)
                     ? i
                     : -1;
        }
        if (at < 0) {
            MfStrip *s = blockFor(pc, cls, sc, sl->w, t->h);
            at = s ? freeCell(pc) : -1;
            /* emptying shelves for the cell may have taken the block */
            if (at < 0 || !s->used) {
                free(l.cov);
                return 0;
            }
            pc->cells[at] = (MfCell){texels,
                                     ++pc->cellSerial,
                                     (uint32_t)s->hash,
                                     (uint16_t)(s - s_mf.strips),
                                     (uint16_t)s->ox,
                                     (uint16_t)sl->w,
                                     (uint16_t)(sl->c0 - sl->at),
                                     (uint16_t)(sl->c1 - sl->c0)};
            sl->s = s;
            sl->x = s->ox;
            s->ox += (sl->w + MF_ALIGN - 1) / MF_ALIGN * MF_ALIGN;
            noteStrip(utf8, placePiece(&l, sl));
        }
        free(l.cov);
        /* the letters known from now on: over the ones drawn longest ago */
        for (int i = 0; i < MF_WAYS && !key; i++) {
            key = !way[i].serial ? &way[i] : NULL;
        }
        if (!key) {
            key = way;
            for (int i = 1; i < MF_WAYS; i++) {
                key = (uint16_t)(now - way[i].frame) > (uint16_t)(now - key->frame) ? &way[i] : key;
            }
        }
        if (!sameLetters(key->of, &look, letters, len)) {
            free(key->of);
            key->of = malloc(sizeof(*key->of) + len); /* without it: not known next time */
            if (key->of) {
                key->of->look = look;
                key->of->n = len;
                memcpy(key->of->text, letters, len);
            }
        }
        key->letters = h;
        key->serial = pc->cells[at].serial;
        key->cell = (uint16_t)at;
    }
    key->frame = now;
    sl->s = &s_mf.strips[pc->cells[at].strip];
    sl->x = pc->cells[at].x;
    touchStrip(sl->s);
    return 1;
}

/* utf8's strip as pieces into sl (at most MF_LINE_GLYPHS + 1), its layout
   into t; how many, 0 when it is to be drawn whole: no digit, more than one
   line, too long, or no room for a piece */
static int counterPieces(const char *utf8, float em, unsigned layout, int cls, int sc, MfText *t,
                         MfSlice *sl)
{
    const MfGeo g = sheetGeo();
    UiSheetGlyph gl[MF_LINE_GLYPHS];
    if (!strpbrk(utf8, "0123456789") || !textLayout(utf8, em, g, layout, t) || t->n != 1) {
        return 0;
    }
    const int n = textGlyphs(t, NULL, sc, 0, 0, gl, MF_LINE_GLYPHS);
    if (n <= 0 || n > MF_LINE_GLYPHS) {
        return 0;
    }
    MfPieces **const pc = piecesAt();
    if (!*pc) {
        *pc = calloc(1, sizeof(**pc));
        ui__set_menu_font_hooks(mfShutdown, mfForget);
    }
    if (!*pc) {
        return 0;
    }
    MfLook look; /* compared as bytes: no field left out */
    memset(&look, 0, sizeof(look));
    look.em = em;
    look.geo = g;
    look.layout = layout;
    look.cls = cls;
    look.sc = sc;
    look.zh = ui__font_chinese_first() != 0;
    int k = 0, c0 = 0;
    for (int i = 0; i <= n; i++) {
        const int c = i < n ? cutAt(gl, n, i, sc) : t->w;
        if (c <= c0 || (i < n && c >= t->w)) {
            continue;
        }
        sl[k] = (MfSlice){NULL, c0, c, 0, 0, 0};
        if (!findPiece(*pc, t, utf8, look, gl, n, &sl[k])) {
            k = 0;
            break;
        }
        k++;
        c0 = c;
    }
    return k;
}

static void noteLast(const MfStrip *s, uint32_t tex, float ax, float ay)
{
    s_mf.last.anchorX = ax;
    s_mf.last.anchorY = ay;
    s_mf.last.cls = s->cls;
    s_mf.last.page = s->page;
    s_mf.last.x = s->x;
    s_mf.last.y = s->y;
    s_mf.last.w = s->w * s->scale;
    s_mf.last.h = s->h * s->scale;
    s_mf.last.scale = s->scale;
    s_mf.last.tex = tex;
    s_mf.hasLast = 1;
}

/* the white lettering's pages freed once idle (at the file's end) */
static void freeIdleWhite(void);

/* A counter's text (font.h UI_COUNTER) from its pieces, where
   ui_draw_menu_text_rim puts the whole strip; em texel rows.  0 when it is
   to be drawn whole. */
static int drawCounter(float x, float y, float em, const uint8_t col[4], const char *utf8,
                       unsigned flags, unsigned layout, int cls, int lang, const UiXform *xf)
{
    MfText t;
    MfSlice sl[MF_LINE_GLYPHS + 1];
    const int sc = mfScale();
    const int n = counterPieces(utf8, em, layout, cls, sc, &t, sl);
    if (n <= 0) {
        return 0;
    }
    const float ax = roundf(x), ay = 2.0f * roundf(y * 0.5f);
    UiTexQuad q;
    q.x0 = ax + (float)t.ox;
    q.y0 = ay + 2.0f * (float)t.oy;
    q.x1 = q.x0 + (float)t.w;
    q.y1 = q.y0 + 2.0f * (float)t.h;
    q.u0 = q.v0 = 0.0f;
    q.u1 = (float)(t.w * sc);
    q.v1 = (float)(t.h * sc);
    /* one draw a page (they do not overlap: any order) */
    for (int pg = 0; pg < MF_PAGES; pg++) {
        UiTexSlice ts[MF_LINE_GLYPHS + 1];
        int m = 0;
        for (int i = 0; i < n; i++) {
            const MfStrip *s = sl[i].s;
            if (s->page == pg) {
                ts[m++] = (UiTexSlice){sl[i].c0 * sc, sl[i].c1 * sc,
                                       s->x + (sl[i].x + sl[i].c0 - sl[i].at) * sc, s->y};
            }
        }
        const uint32_t tex = m > 0 ? pageTex(cls, pg, lang) : 0;
        if (tex) {
            if (sl[0].s->page == pg) {
                MfStrip first = *sl[0].s; /* the piece's place in its block */
                first.x += sl[0].x * sc;
                first.w = sl[0].w;
                noteLast(&first, tex, ax, ay);
            }
            ui__draw_tex_slices(tex, ts, m, &q, col, flags, xf, ui__text_key(utf8, flags, pg));
        }
    }
    return 1;
}

#endif /* ICO_RD */

/* ---------------------------------------------------------------- draws */

void ui_draw_menu_text_rim(float x, float y, float size, const uint8_t rgba[4], const char *utf8,
                           unsigned flags, int ink, const UiXform *xf, int rim)
{
#ifdef ICO_RD
    int cls;
    uint8_t col[4];
    if (!utf8 || !*utf8 || !(size > 0.0f) || !ui_font_init() ||
        !inkColour(ink, rim, rgba, (flags & UI_ADDITIVE) != 0, &cls, col)) {
        return;
    }
    int lang = ui_sheet_language();
    lang = lang >= 0 && lang < UI_LANG_SHEET_COUNT ? lang : UI_LANG_EN;
    if (cls != MF_PLAIN) {
        styleLight((int)lang);
    }
    if (cls != MF_WHITE) {
        freeIdleWhite();
    }
    const unsigned layout = flags & (UI_ALIGN_MASK | UI_VALIGN_MASK);
    if ((flags & UI_COUNTER) &&
        drawCounter(x, y, size * 0.5f, col, utf8, flags, layout, cls, lang, xf)) {
        return;
    }
    const MfStrip *s =
        textStrip(utf8, size * 0.5f, layout, cls, mfScale(), (flags & UI_COUNTER) != 0);
    if (!s) {
        /* every shelf of every page of the style holds words a recorded
           frame still draws: the plain glyphs rather than nothing, so a
           screen whose strings change every tick never goes blank */
        noteFallback();
        ui_draw_text_xf(x, y, size, col, utf8, flags & ~(unsigned)UI_KEEP_STATE, xf);
        return;
    }
    const uint32_t tex = pageTex(s->cls, s->page, (int)lang);
    if (!tex) {
        return;
    }
    /* the anchor on whole texels: a column an x unit, a row two y units */
    const float ax = roundf(x), ay = 2.0f * roundf(y * 0.5f);
    UiTexQuad q;
    q.x0 = ax + (float)s->ox;
    q.y0 = ay + 2.0f * (float)s->oy;
    q.x1 = q.x0 + (float)s->w;
    q.y1 = q.y0 + 2.0f * (float)s->h;
    /* the whole strip, scale times the quad's texels */
    q.u0 = (float)s->x;
    q.v0 = (float)s->y;
    q.u1 = (float)(s->x + s->w * s->scale);
    q.v1 = (float)(s->y + s->h * s->scale);
    noteLast(s, tex, ax, ay);
    ui__draw_tex_quads(tex, &q, 1, col, flags, xf, ui__text_key(utf8, flags, s->page));
#else
    (void)x;
    (void)y;
    (void)size;
    (void)rgba;
    (void)utf8;
    (void)flags;
    (void)ink;
    (void)xf;
    (void)rim;
#endif
}

#ifdef ICO_RD
/* ui_menu_word_draw with no room in the pages: the item's lines in the plain
   glyphs at the item's anchor, em and pitch, mapped through the sprite's
   box (the glow pass draws nothing) */
static void itemFallback(const UiMenuTextItem *it, int lang, int textLang, const int box[4],
                         const int uv[4], const uint8_t col[4], int glow)
{
    const char *text = ui_str_in((UiLang)textLang, (UiStrId)it->str);
    if (glow || !text || !*text) {
        return;
    }
    /* grid units per item texel, and the item's corner on the grid */
    const float sx = ((float)box[2] / 16.0f) / ((float)uv[2] / 16.0f);
    const float sy = ((float)box[3] / 8.0f) / ((float)uv[3] / 16.0f);
    const float x0 =
        (float)box[0] / 16.0f + UI_GRID_CX - ((float)uv[0] / 16.0f - (float)it->u) * sx;
    const float y0 = (float)box[1] / 8.0f + UI_GRID_CY - ((float)uv[1] / 16.0f - (float)it->v) * sy;
    const char *start[MF_LINES];
    size_t len[MF_LINES];
    const int n = splitLines(text, start, len);
    /* another disc's single sprite: its y from the sprite's first row */
    int bandTop = 0, bandRows = 0;
    if (!ui_menu_text_band(it, &bandTop, &bandRows)) {
        bandTop = 0;
    }
    for (int i = 0; i < n; i++) {
        char line[256];
        const size_t k = len[i] < sizeof(line) - 1 ? len[i] : sizeof(line) - 1;
        memcpy(line, start[i], k);
        line[k] = 0;
        ui_draw_text(x0 + it->x[lang] * sx,
                     y0 + (it->y[lang] + (float)bandTop + (float)i * it->pitch) * sy,
                     it->em[lang] * sy, col, line, (unsigned)it->align | UI_VALIGN_MIDDLE);
    }
}
#endif

void ui_menu_word_draw(const UiMenuTextItem *it, int lang, const int box[4], const int uv[4],
                       const unsigned char rgba[4], int glow)
{
#ifdef ICO_RD
    int cls;
    uint8_t col[4];
    if (!it || !box || !uv || uv[2] <= 0 || uv[3] <= 0 || !ui_font_init() ||
        !inkColour(it->ink, it->rim[lang >= 0 && lang < UI_LANG_PAL_COUNT ? lang : UI_LANG_EN],
                   rgba, glow, &cls, col)) {
        return;
    }
    /* the ink is the sheet language's (the Japanese, Korean and Chinese
       sheets' too, as the port's rows over them: one style for the light
       pages); an item is a European sheet's word: its geometry per those
       languages (another disc's item holds its table's lettering in all
       five) */
    const int inkLang = lang >= 0 && lang < UI_LANG_SHEET_COUNT ? lang : UI_LANG_EN;
    lang = lang >= 0 && lang < UI_LANG_PAL_COUNT ? lang : UI_LANG_EN;
    const int textLang = (int)ui_menu_words_language(lang);
    if (cls != MF_PLAIN) {
        styleLight(inkLang);
    }
    freeIdleWhite(); /* no game row has the white lettering */
    /* the European table's index, or another disc's item's number past
       them (menu_text.h ui_menu_text_index) */
    const int item = ui_menu_text_index(it);
    const MfStrip *s = itemStrip(it, item, lang, textLang, cls, mfScale());
    if (!s) {
        if (!glow) {
            noteFallback(); /* the glow pass of the same word draws nothing */
        }
        itemFallback(it, lang, textLang, box, uv, col, glow);
        return;
    }
    const uint32_t tex = pageTex(s->cls, s->page, inkLang);
    if (!tex) {
        return;
    }
    /* the sprite's box on the grid (x 1/16 pixel, y 1/16 field line from
       the centre: two y units a field line) and its texels moved from the
       item's rectangle on the sheet to the strip's on the page */
    UiTexQuad q;
    q.x0 = (float)box[0] / 16.0f + UI_GRID_CX;
    q.y0 = (float)box[1] / 8.0f + UI_GRID_CY;
    q.x1 = q.x0 + (float)box[2] / 16.0f;
    q.y1 = q.y0 + (float)box[3] / 8.0f;
    if (s->scale > 1) {
        /* the strip's texels scale times the item's */
        const float k = (float)s->scale;
        q.u0 = (float)s->x + ((float)uv[0] / 16.0f - (float)it->u) * k;
        q.v0 = (float)s->y + ((float)uv[1] / 16.0f - (float)it->v) * k;
        q.u1 = q.u0 + (float)uv[2] / 16.0f * k;
        q.v1 = q.v0 + (float)uv[3] / 16.0f * k;
    } else {
        q.u0 = (float)s->x + (float)uv[0] / 16.0f - (float)it->u;
        q.v0 = (float)s->y + (float)uv[1] / 16.0f - (float)it->v;
        q.u1 = q.u0 + (float)uv[2] / 16.0f;
        q.v1 = q.v0 + (float)uv[3] / 16.0f;
    }
    if (ui_menu_text_spills(it)) {
        /* another disc's single sprite: its quad widened over the whole
           strip (the row's room around it, menu_text.h), at the sprite's
           grid units per texel */
        const float per = (float)box[2] / (float)uv[2];
        const float left = (float)uv[0] / 16.0f - (float)it->u;
        const float right = (float)(it->u + it->w) - (float)(uv[0] + uv[2]) / 16.0f;
        const float k = s->scale > 1 ? (float)s->scale : 1.0f;
        q.x0 -= left * per;
        q.x1 += right * per;
        q.u0 -= left * k;
        q.u1 += right * k;
        /* and over the room's rows above and below the sprite's (a word
           broken in two lines there) */
        const float perY = ((float)box[3] / 8.0f) / ((float)uv[3] / 16.0f);
        const float above = (float)uv[1] / 16.0f - (float)it->v;
        const float below = (float)(it->v + it->h) - (float)(uv[1] + uv[3]) / 16.0f;
        q.y0 -= above * perY;
        q.y1 += below * perY;
        q.v0 -= above * k;
        q.v1 += below * k;
    }
    /* the packet's state (the row's blend, the glow's additive one) */
    const unsigned flags = UI_KEEP_STATE | (glow ? UI_ADDITIVE : 0u);
    noteLast(s, tex, q.x0, q.y0);
    ui__draw_tex_quads(tex, &q, 1, col, flags, NULL,
                       ui__text_key(ui_str_in((UiLang)textLang, (UiStrId)it->str), flags, s->page));
#else
    (void)it;
    (void)lang;
    (void)box;
    (void)uv;
    (void)rgba;
    (void)glow;
#endif
}

void ui_draw_menu_text(float x, float y, float size, const uint8_t rgba[4], const char *utf8,
                       unsigned flags, int ink, const UiXform *xf)
{
    ui_draw_menu_text_rim(x, y, size, rgba, utf8, flags, ink, xf, UI_RIM_FULL);
}

int ui_menu_font_page_class(uint32_t tex)
{
    for (int c = 0; tex && c < MF_CLASSES; c++) {
        for (int p = 0; p < MF_PAGES; p++) {
            if (mfPage(c, p)->tex == tex) {
                return c;
            }
        }
    }
    return -1;
}

int ui_menu_font_white_pages(void)
{
    int n = 0;
    for (int p = 0; p < MF_PAGES; p++) {
        n += mfPage(MF_WHITE, p)->cov != NULL;
    }
    return n;
}

#ifdef ICO_RD
/* The start-up screen's white pages (UI_RIM_WHITE) are drawn only there:
   the first draw of another style after it (the title's rows) empties
   those no recorded or replayed frame can still name (evictable), so their
   coverage and textures are not kept for the rest of the run; logged once
   a run. */
static void freeIdleWhite(void)
{
    static int said;
    const uint32_t now = rd_frame_number();
    int freed = 0;
    for (int p = 0; p < MF_PAGES; p++) {
        const MfPage *pg = mfPage(MF_WHITE, p);
        if (pg->cov && evictable(pg, now)) {
            dropPage(MF_WHITE, p);
            freed++;
        }
    }
    if (freed && !said) {
        said = 1;
        fprintf(stderr,
                "ui: menu text: the start-up screen's white lettering freed (%d page%s, %d left)\n",
                freed, freed == 1 ? "" : "s", ui_menu_font_white_pages());
    }
}
#endif

/* file statics at the end of the file's data: the white class's pages, out
   of s_mf so that it keeps v0.12.4's size and layout (a v0.12.4 save state
   holding a pointer into it resumes exactly; the Android package's
   state-legacy gate compares the sizes) */
static struct {
    MfPage pages[MF_PAGES];
} s_mfWhite;

static MfPage *mfPage(int cls, int page)
{
    return cls == MF_WHITE ? &s_mfWhite.pages[page] : &s_mf.pages[cls][page];
}

#ifdef ICO_RD
static MfPieces *s_mfPieces;

static MfPieces **piecesAt(void)
{
    return &s_mfPieces;
}

static uint64_t s_mfHashOff; /* ui__menu_font_piece_hash_bits: the bits left out */

static uint64_t pieceHash(uint64_t h)
{
    return h & ~s_mfHashOff;
}

static void dropPieces(void)
{
    for (int i = 0; s_mfPieces && i < MF_KEYS; i++) {
        free(s_mfPieces->keys[i].of);
    }
    free(s_mfPieces);
    s_mfPieces = NULL;
}

/* the 10 s line's counts (ui_menu_font_log_tick): the strips made and the
   ones written into a page's texture, by their text with each number as
   one '#' */
#define MF_LOG_NS 10000000000ull
#define MF_SHAPES 8

static struct {
    uint64_t at; /* the block's start; 0 before the first tick */
    int made, uploads;
    uint64_t bytes;

    struct {
        char text[40];
        int uploads;
    } shape[MF_SHAPES];

    int allUploads; /* this run */
    int allRasters; /* a counter's pieces rasterised this run */
} s_mfLog;

static void noteRaster(void)
{
    s_mfLog.allRasters++;
}

/* text: a counter's (UI_COUNTER); NULL for any other, whose words are not
   for the log (a player's account name is one of them) */
static void noteStrip(const char *text, size_t bytes)
{
    s_mfLog.made++;
    if (bytes == 0) {
        return;
    }
    s_mfLog.uploads++;
    s_mfLog.allUploads++;
    s_mfLog.bytes += bytes;
    char shape[sizeof(s_mfLog.shape[0].text)];
    size_t n = 0;
    for (const char *c = text ? text : "words that do not count"; *c && n + 1 < sizeof(shape);
         c++) {
        const int digit = *c >= '0' && *c <= '9';
        if (!digit || n == 0 || shape[n - 1] != '#') {
            shape[n++] = (char)(digit ? '#' : (unsigned char)*c < 0x20 ? ' ' : *c);
        }
    }
    /* a cut never splits a UTF-8 character */
    if (n + 1 == sizeof(shape)) {
        while (n > 0 && ((unsigned char)shape[n - 1] & 0xC0) == 0x80) {
            n--;
        }
        n -= n > 0 && (unsigned char)shape[n - 1] >= 0xC0;
    }
    shape[n] = '\0';
    for (int i = 0; i < MF_SHAPES; i++) {
        if (s_mfLog.shape[i].uploads == 0) {
            memcpy(s_mfLog.shape[i].text, shape, sizeof(shape));
        }
        if (strcmp(s_mfLog.shape[i].text, shape) == 0) {
            s_mfLog.shape[i].uploads++;
            return;
        }
    }
}
#endif

int ui_menu_font_uploads(void)
{
#ifdef ICO_RD
    return s_mfLog.allUploads;
#else
    return 0;
#endif
}

int ui__menu_font_piece_rasters(void)
{
#ifdef ICO_RD
    return s_mfLog.allRasters;
#else
    return 0;
#endif
}

void ui__menu_font_piece_hash_bits(int bits)
{
#ifdef ICO_RD
    dropPieces();
    s_mfHashOff = bits >= 64 ? 0u : ~0ull << bits;
#else
    (void)bits;
#endif
}

int ui__menu_font_log_line(double seconds, char *out, size_t size)
{
#ifdef ICO_RD
    if (s_mfLog.uploads > 0) {
        int best = 0;
        for (int i = 1; i < MF_SHAPES; i++) {
            best = s_mfLog.shape[i].uploads > s_mfLog.shape[best].uploads ? i : best;
        }
        snprintf(out, size,
                 "%d new strips in %.1f s, %d written to the text pages (%llu KB); the most by "
                 "\"%s\": %d",
                 s_mfLog.made, seconds, s_mfLog.uploads,
                 (unsigned long long)(s_mfLog.bytes + 1023u) / 1024u, s_mfLog.shape[best].text,
                 s_mfLog.shape[best].uploads);
        return 1;
    }
#endif
    (void)seconds;
    snprintf(out, size, "%s", "");
    return 0;
}

void ui_menu_font_log_tick(uint64_t nowNs)
{
#ifdef ICO_RD
    if (s_mfLog.at != 0 && nowNs - s_mfLog.at < MF_LOG_NS) {
        return;
    }
    char line[256];
    if (s_mfLog.at != 0 &&
        ui__menu_font_log_line((double)(nowNs - s_mfLog.at) / 1e9, line, sizeof(line))) {
        fprintf(stderr, "ui: menu text: %s\n", line);
    }
    const int all = s_mfLog.allUploads, rasters = s_mfLog.allRasters;
    memset(&s_mfLog, 0, sizeof(s_mfLog));
    s_mfLog.at = nowNs;
    s_mfLog.allUploads = all;
    s_mfLog.allRasters = rasters;
#else
    (void)nowNs;
#endif
}
