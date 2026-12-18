/*
 * port/ui/menu_text.h
 *
 * The tables of the game's menu words.
 *
 * The PS2 game draws every menu word as a sprite from a pre-rendered sheet
 * (text/menu_PAL_{EG,FR,GR,IT,SP}/menu_PAL_0N.tm2, scei.tm2, title.tm2): a
 * texProperty row names the sheet and the texel rectangle, the layout code
 * (layout_texture.c, kanban.c) places it.  This table knows, for each row
 * whose rectangle holds text, the string (strings.h, UI_STR_MT_*, the five
 * sheets transcribed) and where the lettering sits in the rectangle (the
 * capitals' size, the anchor, the line pitch), measured from the sheets.
 * The draw hooks (layout_ext.h lt_ext_draw_text_row) draw such a row's words
 * with Arimo in the sheets' look in place of the sprite (menu_font.h
 * ui_menu_word_draw), with the colour, fade, dimming and glow the game
 * computed for the row; the texture is still transferred, so VRAM and the
 * packets are the texture path's.  Rows the table leaves out (artwork,
 * logos, the copyright, button glyphs, arrows, L1..R2, the subtitles) keep
 * their texels.
 *
 * Other discs (menu_text_discs.c, UiMenuTextDisc): the USA disc, the
 * August 2001 preview, the June 2001 demo and the Japanese, Korean and
 * Asian discs draw the same screens from sheets of their own (the
 * Tex_menu01 ones: English, Japanese, Korean, Chinese), other rows and
 * other rectangles.  A table per disc names, for each such row, the
 * European item it shows (its words), the disc's rectangle and where the
 * item's English lettering moves to in it.  These rows are lettered only
 * while a community translation is in force (strings.h
 * ui_menu_words_in_force): the translation's words with the European
 * English sheet's geometry (the table's lettering column, not the kana or
 * hangul sheets' menu_font.c sheetGeo), in the running sheet language's
 * ink as the port's own rows over the disc's sheets are
 * (ui_sheet_language: kSheetInk[UI_SHEET_JA] on the Japanese disc, the
 * English one on the USA disc); with none they keep the disc's texels.
 */
#ifndef PORT_UI_MENU_TEXT_H
#define PORT_UI_MENU_TEXT_H

#include "layout_texture.h" /* LtProperty, texProperty */

#ifdef __cplusplus
extern "C" {
#endif

/* The letters' fill on the sheet. */
typedef enum UiMenuTextInk {
    UI_INK_LIGHT = 0, /* light letters with the dark rim (the menu rows): menu_font.c's
                         rim and the language's levels (ui_menu_sheet_ink) */
    UI_INK_DARK = 1,  /* black letters without a rim (the white panel's prompts, the
                         save screens' slot numbers of a used file); no glow */
    UI_INK_PLAIN = 2, /* white letters without a rim (the save preview's play time) */
    UI_INK_GREY = 3   /* grey letters without a rim, 151 / 255 of white (the slot
                         numbers of an empty file) */
} UiMenuTextInk;

/* One text rectangle of the sheets.  Texel coordinates are measured from
   the rectangle's top-left corner, at texel edges (0 .. w, 0 .. h). */
typedef struct UiMenuTextItem {
    short u, v, w, h;     /* the texel rectangle, as the PAL rows have it (another
                         disc's item: the strip's, which a split sprite's u, v
                         may put before the sheet's edge, UiMenuTextDiscRow) */
    int str;              /* UiStrId: the text, lines split at '\n' */
    unsigned char align;  /* UI_ALIGN_LEFT / CENTER / RIGHT about x */
    unsigned char ink;    /* UiMenuTextInk: how the sheet colours the letters */
    float em[5];          /* the em, texels (vertical), per language (UiLang) */
    float x[5];           /* the anchor: the lettering's left edge, centre or right
                                  edge, texels, per language */
    float pitch;          /* texels from one line's capitals to the next's */
    float y[5];           /* the first line's capital middle, texels, per language
                                  (UiLang: EN FR DE IT ES; the sheets differ in lines) */
    float wx[5];          /* the lettering's width against the menus' (UI_SHEET_WIDTH),
                                  per language: the five sheets were lettered apart and
                                  their faces differ a little in size and width */
    float track[5];       /* texels between letters beyond the typeface's spacing,
                                  per language (a few long names are letter-spaced) */
    unsigned char rim[5]; /* the halo the light ink has on the sheet, per language:
                                  UI_RIM_NONE, UI_RIM_FAINT, UI_RIM_FULL (menu_font.h) */
} UiMenuTextItem;

/* A texProperty row that draws an item's rectangle. */
typedef struct UiMenuTextRow {
    short row;  /* the texProperty index */
    short item; /* into ui_menu_text_items */
} UiMenuTextRow;

/* A row of another disc's table (menu_text_discs.c, written by
   tools/menu_text_rows.py from the discs). */
typedef struct UiMenuTextDiscRow {
    short row;            /* the disc's texProperty index */
    short item;           /* into ui_menu_text_items: the words, ink, alignment and the
                             lettering (the item's geometry in the table's lettering) */
    short u, v, w, h;     /* the sprite's texel rectangle on the disc's sheet */
    short sx, sy, sw, sh; /* sw > 0: one sentence over several sprites, lettered once
                             in a sw x sh strip, this sprite showing it from (sx, sy);
                             0: the sprite's own rectangle */
    float dx, dy;         /* the English lettering moved by, texels (where the
                             disc's words sit in the rectangle) */
    float k;              /* 1, or the lettering set k times its size (em, pitch,
                             letter spacing, y) where the disc's strip holds the
                             European lines in less height (a single sprite, sw
                             0: y only, its words lettered at the European size
                             in the European room, ui_menu_text_item_of) */
    short al;             /* -1: the item's alignment; UI_ALIGN_*: the words set
                             from this edge, dx moving the item's anchor to it
                             (the rows taking turns at one place share it: the
                             save preview's place names, centred in the European
                             rectangle, from the left beside the stg label here) */
    short lay;            /* the disc's layout the row belongs to */
    short px, py;         /* the sprite's left and top on the screen (pixels of
                             the 640-pixel line, field lines) */
    short x0, x1;         /* the room: the screen pixels the words may take
                             beside the layout's other rows (x1 > x0; the
                             strip is cut to it); 0, 0: a strip several
                             sprites share and a row whose words no
                             translation changes, which keep theirs */
    short y0, y1;         /* the room's field lines: the sprite's and the free
                             ones above and below it (to the layout's next
                             row or the panel's art there, inside the panel
                             that holds the row), where a word too long for
                             one line of the room is set in two; 0, 0 with
                             no room */
} UiMenuTextDiscRow;

/* Another disc's table. */
typedef struct UiMenuTextDisc {
    int region; /* ICO_REGION_<SLUG> (ico2/common/include/region.h) */
    const UiMenuTextDiscRow *rows;
    int count;     /* rows sorted, each row once, each inside the region's property_count */
    int lettering; /* the European sheet language whose geometry the items
                      take, in all five columns (UiLang: UI_LANG_EN on every
                      table) */
} UiMenuTextDisc;

extern const UiMenuTextItem ui_menu_text_items[];
extern const int ui_menu_text_item_count;
extern const UiMenuTextRow ui_menu_text_rows[];
extern const int ui_menu_text_row_count;
extern const UiMenuTextDisc ui_menu_text_discs[];
extern const int ui_menu_text_disc_count;

/* The running disc's table among ui_menu_text_discs, NULL for none (the
   European disc's is ui_menu_text_rows). */
const UiMenuTextDisc *ui_menu_text_disc(void);
/* Whether the game's menu words are drawn from a table now: always on the
   European disc, whose five sheets ui_menu_text_rows was measured on
   (port/core/region.h ico_region); on a disc with a table of its own
   (ui_menu_text_disc) while a community translation is in force
   (strings.h ui_menu_words_in_force), every other disc. */
int ui_menu_text_applies(void);
/* The item game row e is drawn from: NULL for a row not in the running
   disc's table (or not a game row), for a row whose texel rectangle is not
   the one the table names (another disc's or a changed row), which then
   draws its texture, and while the table does not apply.  On another disc
   the item is the European one moved into that disc's rectangle (the
   table's dx, dy and k on its lettering column, the same in all five
   languages' entries, so ui_menu_word_draw letters it so over any sheet
   language), held until the disc changes.  A row that is a sprite of its
   own (sw 0) is lettered at the European em in a strip that is the
   European rectangle (moved by dx) joined with the sprite's, cut to the
   row's room on this disc's screen (x0 .. x1: clear of the pictures and
   words beside it, inside the panel around it), which may be wider or
   narrower than the sprite (ui_menu_text_spills), over the room's rows
   (y0 .. y1: the sprite's, where one line is set, and the free ones above
   and below, ui_menu_text_band); a strip several sprites share keeps k and
   its own size. */
const UiMenuTextItem *ui_menu_text_item_of(const LtProperty *e);
/* 1 for another disc's single-sprite item (ui_menu_text_item_of): its strip
   is not the sprite's rectangle (wider where the screen has room beside the
   sprite, narrower where a picture or a panel's edge is closer, higher by
   the free rows above and below), and ui_menu_word_draw moves the sprite's
   quad's sides, top and bottom to the strip's, so a
   translation's longer words are drawn whole beside the sprite and clear of
   its neighbours; 0 for every other item. */
int ui_menu_text_spills(const UiMenuTextItem *it);
/* The least size an item's words are fitted to when a line is longer than
   the strip, against the item's em (menu_font.c rasterItem), on every disc:
   the smallest lettering of the tables (the card slot labels, em 9.2
   texels) at this size is the smallest a phone check read (v0.12.6, the
   Japanese disc's "MEMORY CARD slot 1": capitals 29 pixels high on a 1440
   line screen; at 0.43 the same label, 20 pixels, did not read).  A word in
   another disc's single sprite's room that one line there would put under
   it is broken in two lines over the room's rows, or its letters set
   narrower, down to UI_MENU_FIT_NARROW of their width (one word between
   two arrows has no other room). */
#define UI_MENU_FIT_FLOOR 0.6f
#define UI_MENU_FIT_NARROW 0.85f
/* The size of last resort for another disc's single-sprite item whose room
   is narrower than the European rectangle and holds its words in no way at
   UI_MENU_FIT_FLOOR: that times the room's width over the rectangle's (the
   words whole and smaller rather than cut; menu_text_test holds that no
   translation's word gets there); UI_MENU_FIT_FLOOR for every other item. */
float ui_menu_text_fit_floor(const UiMenuTextItem *it);
/* 1 for another disc's single-sprite item, with the rows of its strip the
   sprite takes (*top from the strip's first row, *rows): one line of words
   is set there, as on the sprite, and the item's y is measured from *top;
   the strip's other rows are the room's free ones above and below.  0 for every other item (its strip's rows are
   its own). */
int ui_menu_text_band(const UiMenuTextItem *it, int *top, int *rows);
/* A number for item it, the same while the disc is (an item of
   ui_menu_text_items: its index; another disc's: past them, by region and
   row), -2 for another pointer: menu_font.c keys its strips by it. */
int ui_menu_text_index(const UiMenuTextItem *it);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_MENU_TEXT_H */
