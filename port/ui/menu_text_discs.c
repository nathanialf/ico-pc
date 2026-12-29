/*
 * port/ui/menu_text_discs.c
 *
 * The game's menu words on the discs whose sheets are not the European
 * ones (menu_text.h UiMenuTextDisc): for each, which of its texProperty
 * rows shows which item of the European table (ui_menu_text_items), the
 * sprite's texel rectangle on the disc's sheet, and where the item's
 * English lettering moves to in it.  The port letters these rows only
 * while a community translation is in force (the translation's words with
 * the European English sheet's geometry, in the running disc's ink as the
 * port's own rows over its sheets); otherwise they keep the disc's own
 * texels.
 *
 * Written by tools/menu_text_rows.py table BASEROM <slug> (checked with
 * its check command), from the discs' boot ELFs (the rows) and the
 * Tex_menu01 sheets on the disc images (STGTTL.DF, COMMON.DF; nothing of
 * a disc is kept here): the rows were paired with the European ones
 * through the layouts of the same procedure, then each pair was checked
 * by eye, the European English rectangle beside the disc's (the
 * Japanese, Korean and Asian sheets read for their meaning, screen by
 * screen); the comment of a row is its item, the European row it was
 * paired with and the correlation of the two letterings (a hint only: the
 * 2001 sheets' face is not the European one, and it says nothing across
 * scripts), and on the 2001 discs that of the USA disc's row of the same
 * number, on the Asian disc that of the Japanese disc's.  dx, dy move the European English lettering
 * (the item's x[EN], y[EN]) so that its ink box sits where the disc's
 * sits in the rectangle: the left, centre or right edge by the item's
 * alignment, the box's vertical middle.  k < 1 sets the lettering smaller
 * (em, line pitch, letter spacing; y k times as far down) where the disc's
 * strip holds the European words in less room: in height, the Japanese
 * and Asian boot prompts, two lines of 15 texels where the European words
 * have three (k from the European rectangle's height per line and the most
 * lines English or a translation gives the words); in width, where the
 * English line fits the disc's rectangle only below two thirds of its size
 * (Deactivate in the Off rectangle, Button Configuration, the Asian discs'
 * memory card slots): the size at which it fits.  That k sets the size of
 * a strip several sprites share; a row that is a sprite of its own takes
 * only its y from it: menu_text.c buildDisc letters its words at the
 * European size in the European rectangle (moved by dx) joined with the
 * sprite's and cut to the row's room, a strip the sprite's quad is drawn
 * over (menu_font.c ui_menu_word_draw), so a translation's longer word
 * keeps the size the European disc gives it where this disc's screen has
 * the room, rasterItem fitting it there: down to 60 % on one line, then
 * in two lines over the room's rows or with narrower letters, never
 * smaller (menu_text.h UI_MENU_FIT_FLOOR).
 *
 * The room (x0, x1: screen pixels, a texel a pixel of the 640-pixel line;
 * px, py the sprite's place, lay its layout): these discs lay the screens
 * out closer than the European one (a card panel of 256 pixels for 384,
 * the saved screen's two choices 152 apart for 256, a stg label in the
 * panel's picture before the save preview's place name), so the tool
 * measures from the disc's layout what the words must keep clear of
 * (tools/menu_text_rows.py room): the ink of the rows beside this one on
 * its lines (a button picture or an arrow by the European gap, another
 * lettered row by half the disc's own gap each), the sides of the panel
 * that holds it (by the European panel's margin), the panel's own labels
 * beside a save preview row, the picture's edges.  al sets the words from
 * the edge the rows taking turns at one place share when it is not the
 * item's (the place names: from the left), dx then moving the anchor
 * there; dx is also moved where the words would start closer to the
 * picture before them than on the European screen.  y0, y1: the room's
 * field lines, the sprite's and the free ones above and below it (to a
 * picture of the layout or the panel's art in the room's columns, half way
 * to a lettered row, inside the panel; at most the sprite's height each
 * way), where a word one line cannot hold at 60 % is set in two.  0, 0: no room (a
 * shared strip, a row no translation changes: the digits).  The boxes the
 * rooms were measured against are in test/menu_text_marks.h for
 * menu_text_test.
 *
 * A strip several sprites share (sw > 0): the USA disc breaks a few
 * sentences over two sprites, side by side (the memory card screens'
 * prompts, two 192-texel halves; the Brightness hint, 256 + 64 texels) or
 * one above the other (the boot's free space prompt, rows 3 and 4); the
 * Japanese and Asian discs' slot, file and brightness prompts the same way
 * and their boot prompts over two lines of two sprites each, the free
 * space one a strip from its first row on (rows 6 .. 10); the Korean
 * disc's free space prompt as the USA disc's (rows 3 and 4).  The item is
 * lettered once in a sw x sh strip, and the sprite shows the part at
 * (sx, sy).
 *
 * The rows each disc leaves out, and why: the European items with no row
 * here (the language and 50 / 60 Hz screens; Options' film effect, its
 * values 0 .. 4, Hold type, A / B, Players and 1 / 2: the 2001 discs'
 * Options have Sound, Vibration, Key Config and Brightness), and rows of
 * these discs with words the European table has no item for:
 *   0          "(Please wait)" and the symbol row (layout 5)
 *   12, 13     the copyright lines (as the European disc's row 48)
 *   140, 141   SLOT 1 / SLOT 2 of the file screens' current slot: the
 *              white box is part of the sprite (title.tm2), words drawn
 *              over it would lose it
 *   151, 152   SLOT 1 / SLOT 2 of the slot screen: the European words
 *              ("MEMORY CARD slot 1") fit the 80 texels only at 0.44 of
 *              their size, below the 0.45 the table allows
 *   175        "This file will be loaded. Is this okay?" (no European row)
 *   101 .. 139 the save preview's locations the European sheets leave blank
 *              (Altar, Spiral Stairs, Warehouse, ...)
 *   the button glyphs, arrows, rulers, panels as on the European disc
 * The June 2001 demo's sheets ask for 400KB where the European words say
 * 360KB: its rows 2, 3, 4 and 199 are left out (the translations say 360).
 *
 * The Japanese disc (and the Asian one, its rows) and the Korean disc
 * (six rows fewer from the boot's Yes on): their Options are the European
 * ones (noise level for Film Effect, hand-holding setting for Hold Type,
 * one / two players for 1 / 2), so only the language and 50 / 60 Hz
 * screens have no row; Yes / No at the boot say "start as it is" / "check
 * again", Back on the Korean memory card screens "to the game".  Left out:
 *   0, 16 .. 19 (Korean 0, 10 .. 13)  the symbol row, the publisher plate
 *              and the copyright lines
 *   107 .. 146 (Korean 101 .. 140) the save preview's locations the
 *              European sheets leave blank (the Japanese and Asian sheets
 *              name them all, the Korean one some)
 *   147, 148 (Korean 141, 142)  SLOT 1 / SLOT 2 in their box
 *   182, 197   "end without saving the clear data (is this okay?)": no
 *              European row (the Korean disc's 176, 191 are blank)
 *   the shoulder button labels L1 .. R2, parentheses, glyphs and rulers
 * The Asian disc's Options call the noise level "natural sound effects":
 * its row 277 is left out.
 */
#include "menu_text.h"

#include "../core/region.h" /* ICO_REGION_<SLUG> */
#include "strings.h"        /* UI_LANG_EN */

/* clang-format off */
/* {row, item, u, v, w, h, sx, sy, sw, sh, dx, dy, k, al, lay, px, py, x0, x1, y0, y1} */

/* the USA disc (SCUS-97113) */
const UiMenuTextDiscRow ui_menu_text_rows_ntsc[] = {
    {1, 7, 0, 0, 256, 30, 0, 0, 0, 0, -64.5f, -7.5f, 1.000f, -1, 1, 192, 60, 0, 640, 30, 90}, /* NO_CARD (European 38) -0.00 */
    {2, 8, 0, 60, 256, 45, 0, 0, 0, 0, -64.0f, 0.0f, 1.000f, -1, 1, 192, 90, 0, 640, 90, 180}, /* NEED_START (European 39) 0.42 */
    {3, 9, 0, 30, 256, 30, 0, 0, 256, 75, -63.5f, -0.5f, 1.000f, -1, 2, 192, 60, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) 0.25 */
    {4, 9, 0, 60, 256, 45, 0, 30, 256, 75, -63.5f, -0.5f, 1.000f, -1, 2, 192, 90, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) 0.25 */
    {5, 10, 128, 160, 64, 20, 0, 0, 0, 0, 1.5f, 0.5f, 1.000f, -1, 3, 224, 160, 0, 273, 140, 200}, /* YES (European 41) 0.65 */
    {6, 11, 192, 160, 64, 20, 0, 0, 0, 0, 3.5f, 0.5f, 1.000f, -1, 3, 352, 160, 373, 640, 140, 200}, /* NO (European 42) 0.68 */
    {7, 12, 0, 140, 256, 20, 0, 0, 0, 0, 62.5f, 0.0f, 1.000f, -1, 6, 192, 127, 0, 640, 107, 148}, /* VIBRATION (European 43) 0.69 */
    {8, 13, 0, 160, 64, 20, 0, 0, 0, 0, -33.0f, -0.5f, 1.000f, -1, 6, 288, 150, 0, 640, 149, 170}, /* ACTIVATE (European 44) 0.66 */
    {9, 14, 64, 160, 64, 20, 0, 0, 0, 0, -31.5f, 4.1f, 0.547f, -1, 6, 288, 170, 0, 640, 170, 210}, /* DEACTIVATE (European 45) 0.58 */
    {14, 15, 128, 120, 128, 20, 0, 0, 0, 0, 0.0f, 0.0f, 1.000f, -1, 9, 256, 135, 0, 640, 115, 160}, /* CONTINUE (European 49) 0.60 */
    {15, 16, 0, 120, 128, 20, 0, 0, 0, 0, -25.5f, -0.5f, 1.000f, -1, 9, 256, 165, 0, 640, 160, 205}, /* NEW_GAME (European 50) 0.76 */
    {16, 16, 0, 120, 128, 20, 0, 0, 0, 0, -25.5f, -0.5f, 1.000f, -1, 10, 256, 165, 0, 640, 145, 205}, /* NEW_GAME (European 51) 0.76 */
    {17, 17, 208, 110, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f, 1.000f, -1, 11, 232, 70, 0, 0, 0, 0}, /* DIGIT_1 (European 52) 0.59 */
    {18, 18, 208, 125, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 272, 70, 0, 0, 0, 0}, /* DIGIT_2 (European 53) 0.52 */
    {19, 19, 208, 140, 16, 15, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 11, 312, 70, 0, 0, 0, 0}, /* DIGIT_3 (European 54) 0.35 */
    {20, 20, 208, 155, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 352, 70, 0, 0, 0, 0}, /* DIGIT_4 (European 55) 0.56 */
    {21, 21, 208, 170, 16, 15, 0, 0, 0, 0, -2.5f, -1.5f, 1.000f, -1, 11, 392, 70, 0, 0, 0, 0}, /* DIGIT_5 (European 56) 0.24 */
    {22, 22, 208, 185, 16, 15, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 11, 232, 90, 0, 0, 0, 0}, /* DIGIT_6 (European 57) 0.40 */
    {23, 23, 240, 110, 16, 15, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 11, 272, 90, 0, 0, 0, 0}, /* DIGIT_7 (European 58) 0.77 */
    {24, 24, 240, 125, 16, 15, 0, 0, 0, 0, -1.5f, -1.0f, 1.000f, -1, 11, 312, 90, 0, 0, 0, 0}, /* DIGIT_8 (European 59) 0.45 */
    {25, 25, 240, 140, 16, 15, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 11, 352, 90, 0, 0, 0, 0}, /* DIGIT_9 (European 60) 0.42 */
    {26, 26, 224, 170, 27, 15, 0, 0, 0, 0, -1.5f, -0.5f, 1.000f, -1, 11, 388, 90, 0, 0, 0, 0}, /* DIGIT_10 (European 61) 0.59 */
    {27, 27, 192, 110, 16, 15, 0, 0, 0, 0, -1.5f, 0.0f, 1.000f, -1, 11, 232, 70, 0, 0, 0, 0}, /* DIGIT_1 (European 62) 0.76 */
    {28, 28, 192, 125, 16, 15, 0, 0, 0, 0, -2.0f, 0.0f, 1.000f, -1, 11, 272, 70, 0, 0, 0, 0}, /* DIGIT_2 (European 63) 0.64 */
    {29, 29, 192, 140, 16, 15, 0, 0, 0, 0, -3.0f, -0.5f, 1.000f, -1, 11, 312, 70, 0, 0, 0, 0}, /* DIGIT_3 (European 64) 0.44 */
    {30, 30, 192, 155, 16, 15, 0, 0, 0, 0, -2.5f, 0.0f, 1.000f, -1, 11, 352, 70, 0, 0, 0, 0}, /* DIGIT_4 (European 65) 0.77 */
    {31, 31, 192, 170, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f, 1.000f, -1, 11, 392, 70, 0, 0, 0, 0}, /* DIGIT_5 (European 66) 0.60 */
    {32, 32, 192, 185, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 232, 90, 0, 0, 0, 0}, /* DIGIT_6 (European 67) 0.58 */
    {33, 33, 224, 110, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 272, 90, 0, 0, 0, 0}, /* DIGIT_7 (European 68) 0.53 */
    {34, 34, 224, 125, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 312, 90, 0, 0, 0, 0}, /* DIGIT_8 (European 69) 0.49 */
    {35, 35, 224, 140, 16, 15, 0, 0, 0, 0, -2.5f, 0.0f, 1.000f, -1, 11, 352, 90, 0, 0, 0, 0}, /* DIGIT_9 (European 70) 0.64 */
    {36, 36, 224, 155, 27, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 388, 90, 0, 0, 0, 0}, /* DIGIT_10 (European 71) 0.68 */
    {37, 37, 0, 15, 256, 45, 0, 0, 0, 0, -43.0f, 0.0f, 1.000f, -1, 11, 192, 62, 0, 640, 43, 152}, /* DO_NOT_REMOVE (European 72) 0.18 */
    {38, 38, 0, 220, 128, 15, 0, 0, 0, 0, -64.0f, 0.0f, 1.000f, -1, 11, 256, 8, 0, 640, 0, 38}, /* ACCESSING (European 73) 0.57 */
    {39, 39, 129, 180, 11, 13, 0, 0, 0, 0, -4.5f, -1.5f, 1.000f, -1, 12, 312, 150, 0, 0, 0, 0}, /* COLON (European 74) 0.59 */
    {40, 39, 129, 180, 11, 13, 0, 0, 0, 0, -4.5f, -1.5f, 1.000f, -1, 12, 360, 150, 0, 0, 0, 0}, /* COLON (European 75) 0.59 */
    {41, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.5f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 76) 0.78 */
    {42, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.5f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 77) 0.61 */
    {43, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 78) 0.40 */
    {44, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.5f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 79) 0.63 */
    {45, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 80) 0.49 */
    {46, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 81) 0.67 */
    {47, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 82) 0.79 */
    {48, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 83) 0.36 */
    {49, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 84) 0.56 */
    {50, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 85) 0.60 */
    {51, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.5f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 86) 0.78 */
    {52, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.5f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 87) 0.61 */
    {53, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 88) 0.40 */
    {54, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.5f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 89) 0.63 */
    {55, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 90) 0.49 */
    {56, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 91) 0.67 */
    {57, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 92) 0.79 */
    {58, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 93) 0.36 */
    {59, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 94) 0.56 */
    {60, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 95) 0.60 */
    {61, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.5f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 96) 0.78 */
    {62, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.5f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 97) 0.61 */
    {63, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 98) 0.40 */
    {64, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.5f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 99) 0.63 */
    {65, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 100) 0.49 */
    {66, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 101) 0.67 */
    {67, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 102) 0.79 */
    {68, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 103) 0.36 */
    {69, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 104) 0.56 */
    {70, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 105) 0.60 */
    {71, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.5f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 106) 0.78 */
    {72, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.5f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 107) 0.61 */
    {73, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 108) 0.40 */
    {74, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.5f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 109) 0.63 */
    {75, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 110) 0.49 */
    {76, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 111) 0.67 */
    {77, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 112) 0.79 */
    {78, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 113) 0.36 */
    {79, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 114) 0.56 */
    {80, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 115) 0.60 */
    {81, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.5f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 116) 0.78 */
    {82, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.5f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 117) 0.61 */
    {83, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 118) 0.40 */
    {84, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.5f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 119) 0.63 */
    {85, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 120) 0.49 */
    {86, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 121) 0.67 */
    {87, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 122) 0.79 */
    {88, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 123) 0.36 */
    {89, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 124) 0.56 */
    {90, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 125) 0.60 */
    {91, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.5f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 126) 0.78 */
    {92, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.5f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 127) 0.61 */
    {93, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 128) 0.40 */
    {94, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.5f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 129) 0.63 */
    {95, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 130) 0.49 */
    {96, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 131) 0.67 */
    {97, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 132) 0.79 */
    {98, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 133) 0.36 */
    {99, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 134) 0.56 */
    {100, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 135) 0.60 */
    {104, 50, 128, 15, 128, 15, 0, 0, 0, 0, -83.0f, 0.5f, 1.000f, 0, 12, 280, 124, 283, 426, 120, 141}, /* LOC_OLD_BRIDGE (European 140) 0.31 */
    {106, 51, 128, 30, 128, 15, 0, 0, 0, 0, -86.0f, 0.5f, 1.000f, 0, 12, 280, 124, 282, 426, 120, 141}, /* LOC_TROLLEY_A (European 142) 0.36 */
    {109, 52, 128, 60, 128, 15, 0, 0, 0, 0, -102.0f, 0.0f, 1.000f, 0, 12, 280, 124, 284, 426, 120, 141}, /* LOC_MAIN_GATE (European 145) 0.58 */
    {110, 52, 128, 60, 128, 15, 0, 0, 0, 0, -102.0f, 0.0f, 1.000f, 0, 12, 280, 124, 284, 426, 120, 141}, /* LOC_MAIN_GATE (European 146) 0.58 */
    {111, 53, 0, 75, 128, 15, 0, 0, 0, 0, -83.0f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 120, 141}, /* LOC_GRAVEYARD (European 147) 0.62 */
    {113, 54, 0, 90, 128, 15, 0, 0, 0, 0, -97.1f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 120, 141}, /* LOC_WINDMILL (European 149) -0.01 */
    {115, 55, 0, 105, 128, 15, 0, 0, 0, 0, -102.9f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 120, 141}, /* LOC_STONE_PILLAR (European 151) 0.29 */
    {117, 56, 0, 120, 128, 15, 0, 0, 0, 0, -81.9f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 120, 141}, /* LOC_EAST_ARENA (European 153) 0.34 */
    {119, 57, 0, 135, 128, 15, 0, 0, 0, 0, -83.0f, 1.0f, 1.000f, 0, 12, 280, 124, 282, 426, 120, 141}, /* LOC_EAST_REFLECTOR (European 155) 0.24 */
    {120, 58, 128, 135, 128, 15, 0, 0, 0, 0, -84.0f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 120, 141}, /* LOC_WATERFALL (European 156) 0.21 */
    {123, 59, 0, 165, 128, 15, 0, 0, 0, 0, -82.9f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 120, 141}, /* LOC_GONDOLA (European 159) 0.31 */
    {124, 60, 128, 165, 128, 15, 0, 0, 0, 0, -82.8f, 0.5f, 1.000f, 0, 12, 280, 124, 283, 426, 120, 141}, /* LOC_WATER_TOWER (European 160) 0.34 */
    {127, 61, 0, 195, 128, 15, 0, 0, 0, 0, -125.1f, 0.5f, 1.000f, 0, 12, 280, 124, 283, 426, 120, 141}, /* LOC_WEST_IDOL_STAIRS (European 163) 0.12 */
    {137, 62, 0, 30, 128, 15, 0, 0, 0, 0, -86.0f, 0.5f, 1.000f, 0, 12, 280, 124, 282, 426, 120, 141}, /* LOC_TROLLEY_B (European 173) 0.39 */
    {138, 63, 0, 45, 128, 15, 0, 0, 0, 0, -81.9f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 120, 141}, /* LOC_CRANE (European 174) 0.55 */
    {139, 64, 128, 240, 128, 15, 0, 0, 0, 0, -83.9f, 0.5f, 1.000f, 0, 12, 280, 124, 282, 426, 120, 141}, /* LOC_SANDY_BEACH (European 175) 0.54 */
    {145, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f, 1.000f, -1, 14, 212, 202, 229, 312, 182, 224}, /* OK (European 181) 0.16 */
    {147, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 14, 396, 202, 405, 640, 182, 224}, /* BACK (European 183) 0.40 */
    {149, 69, 0, 109, 192, 15, 0, 0, 384, 15, 0.5f, -14.0f, 1.000f, -1, 14, 128, 8, 0, 0, 0, 0}, /* SELECT_SLOT (European 185) -0.04 */
    {150, 69, 0, 125, 192, 15, 192, 0, 384, 15, 0.5f, -14.0f, 1.000f, -1, 14, 320, 8, 0, 0, 0, 0}, /* SELECT_SLOT (European 185) -0.04 */
    /* row 151 (SLOT_1) left out: the English ink wider than the rectangle, its words 0.44 times their size */
    /* row 152 (SLOT_2) left out: the English ink wider than the rectangle, its words 0.44 times their size */
    {156, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f, 1.000f, -1, 16, 212, 202, 229, 312, 182, 224}, /* OK (European 191) 0.16 */
    {158, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 16, 396, 202, 405, 640, 182, 224}, /* BACK (European 193) 0.40 */
    {160, 70, 0, 170, 192, 15, 0, 0, 384, 15, -1.0f, 1.0f, 1.000f, -1, 16, 129, 8, 0, 0, 0, 0}, /* SELECT_LOAD (European 195) 0.46 */
    {161, 70, 0, 185, 192, 15, 190, 0, 384, 15, -1.0f, 1.0f, 1.000f, -1, 16, 319, 8, 0, 0, 0, 0}, /* SELECT_LOAD (European 195) 0.46 */
    {165, 71, 0, 0, 256, 30, 0, 0, 0, 0, -42.0f, 0.5f, 1.000f, -1, 19, 192, 70, 214, 426, 70, 130}, /* NO_CARD (European 200) -0.05 */
    {166, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 19, 256, 202, 0, 640, 182, 224}, /* BACK (European 201) 0.40 */
    {170, 73, 0, 60, 256, 15, 0, 0, 0, 0, -44.0f, 0.0f, 1.000f, -1, 20, 192, 80, 214, 426, 71, 110}, /* NO_SAVE_DATA (European 205) 0.20 */
    {171, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 20, 256, 202, 0, 640, 182, 224}, /* BACK (European 206) 0.40 */
    {179, 37, 0, 15, 256, 45, 0, 0, 0, 0, -43.0f, 0.0f, 1.000f, -1, 22, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 210) 0.18 */
    {180, 74, 0, 235, 128, 15, 0, 0, 0, 0, -63.0f, 0.0f, 1.000f, -1, 22, 256, 8, 0, 640, 0, 38}, /* LOADING (European 211) 0.53 */
    {183, 10, 144, 160, 96, 20, 0, 0, 0, 0, 16.5f, 1.0f, 1.000f, -1, 23, 180, 202, 0, 247, 182, 224}, /* YES (European 214) 0.59 */
    {184, 11, 144, 180, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f, 1.000f, -1, 23, 364, 202, 396, 640, 182, 224}, /* NO (European 215) 0.33 */
    {187, 10, 144, 160, 96, 20, 0, 0, 0, 0, 16.5f, 1.0f, 1.000f, -1, 24, 180, 202, 0, 247, 182, 224}, /* YES (European 218) 0.59 */
    {188, 11, 144, 180, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f, 1.000f, -1, 24, 364, 202, 396, 640, 182, 224}, /* NO (European 219) 0.33 */
    {189, 75, 0, 200, 192, 20, 0, 0, 0, 0, -9.5f, -1.5f, 1.000f, -1, 25, 224, 130, 0, 640, 110, 170}, /* SAVE_Q (European 220) 0.74 */
    {193, 71, 0, 0, 256, 30, 0, 0, 0, 0, -42.0f, 0.5f, 1.000f, -1, 27, 192, 70, 214, 426, 70, 130}, /* NO_CARD (European 224) -0.05 */
    {194, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 27, 256, 202, 0, 640, 182, 224}, /* BACK (European 225) 0.40 */
    {198, 76, 0, 30, 256, 30, 0, 0, 0, 0, -39.5f, 0.5f, 1.000f, -1, 28, 192, 62, 214, 426, 62, 92}, /* NO_SPACE (European 229) 0.27 */
    {199, 77, 0, 220, 256, 15, 0, 0, 0, 0, -42.0f, -0.5f, 1.000f, -1, 28, 192, 92, 214, 426, 92, 122}, /* NEED_360 (European 230) 0.23 */
    {200, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 28, 256, 202, 0, 640, 182, 224}, /* BACK (European 231) 0.40 */
    {204, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f, 1.000f, -1, 29, 212, 202, 229, 312, 182, 224}, /* OK (European 235) 0.16 */
    {206, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 29, 396, 202, 405, 640, 182, 224}, /* BACK (European 237) 0.40 */
    {208, 78, 0, 140, 192, 15, 0, 0, 384, 15, -0.5f, 1.0f, 1.000f, -1, 29, 129, 8, 0, 0, 0, 0}, /* SELECT_SAVE (European 239) 0.09 */
    {209, 78, 0, 155, 192, 15, 190, 0, 384, 15, -0.5f, 1.0f, 1.000f, -1, 29, 319, 8, 0, 0, 0, 0}, /* SELECT_SAVE (European 239) 0.09 */
    {211, 79, 0, 195, 256, 45, 0, 0, 0, 0, -43.0f, 1.0f, 1.000f, -1, 31, 192, 62, 214, 426, 62, 152}, /* OVERWRITE (European 242) 0.33 */
    {213, 80, 0, 90, 256, 45, 0, 0, 0, 0, -1.5f, 1.5f, 1.000f, -1, 32, 192, 62, 214, 426, 62, 152}, /* NOT_FORMATTED (European 244) 0.29 */
    {217, 37, 0, 15, 256, 45, 0, 0, 0, 0, -43.0f, 0.0f, 1.000f, -1, 33, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 248) 0.18 */
    {218, 81, 128, 235, 128, 15, 0, 0, 0, 0, -62.5f, 0.0f, 1.000f, -1, 33, 256, 8, 0, 640, 0, 38}, /* FORMATTING (European 249) 0.31 */
    {222, 37, 0, 15, 256, 45, 0, 0, 0, 0, -43.0f, 0.0f, 1.000f, -1, 34, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 253) 0.18 */
    {223, 82, 128, 220, 128, 15, 0, 0, 0, 0, -63.0f, -0.5f, 1.000f, -1, 34, 256, 8, 0, 640, 0, 38}, /* SAVING (European 254) 0.63 */
    {227, 37, 0, 15, 256, 45, 0, 0, 0, 0, -43.0f, 0.0f, 1.000f, -1, 36, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 258) 0.18 */
    {228, 38, 0, 220, 128, 15, 0, 0, 0, 0, -64.0f, 0.0f, 1.000f, -1, 36, 256, 8, 0, 640, 0, 38}, /* ACCESSING (European 259) 0.57 */
    {230, 83, 0, 240, 256, 15, 0, 0, 0, 0, -2.0f, 2.0f, 1.000f, -1, 37, 192, 80, 214, 426, 71, 110}, /* FILE_SAVED (European 261) 0.66 */
    {233, 84, 0, 160, 128, 20, 0, 0, 0, 0, -64.0f, 0.5f, 1.000f, -1, 38, 180, 202, 0, 307, 182, 224}, /* RESUME_GAME (European 264) 0.36 */
    {234, 85, 0, 180, 128, 20, 0, 0, 0, 0, -63.5f, 1.5f, 1.000f, -1, 38, 332, 202, 348, 640, 182, 224}, /* END_GAME (European 265) 0.20 */
    {238, 86, 0, 90, 256, 30, 0, 0, 0, 0, -2.0f, -0.5f, 1.000f, -1, 39, 192, 70, 214, 426, 70, 130}, /* GAME_WILL_END (European 269) 0.30 */
    {239, 10, 144, 160, 96, 20, 0, 0, 0, 0, 16.5f, 1.0f, 1.000f, -1, 39, 180, 202, 0, 247, 182, 224}, /* YES (European 270) 0.59 */
    {240, 11, 144, 180, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f, 1.000f, -1, 39, 364, 202, 396, 640, 182, 224}, /* NO (European 271) 0.33 */
    {244, 87, 0, 0, 256, 15, 0, 0, 0, 0, -31.0f, 1.0f, 1.000f, -1, 40, 192, 80, 214, 426, 71, 110}, /* SAVE_FAILED (European 275) 0.47 */
    {245, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 40, 256, 202, 0, 640, 182, 224}, /* BACK (European 276) 0.40 */
    {249, 88, 0, 135, 256, 15, 0, 0, 0, 0, -41.5f, 1.0f, 1.000f, -1, 41, 192, 80, 214, 426, 71, 110}, /* FORMAT_FAILED (European 280) 0.27 */
    {250, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 41, 256, 202, 0, 640, 182, 224}, /* BACK (European 281) 0.40 */
    {254, 89, 0, 180, 256, 15, 0, 0, 0, 0, -32.0f, 1.5f, 1.000f, -1, 42, 192, 80, 214, 426, 71, 110}, /* LOAD_FAILED (European 285) 0.18 */
    {255, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 42, 256, 202, 0, 640, 182, 224}, /* BACK (European 286) 0.40 */
    {259, 90, 0, 60, 256, 30, 0, 0, 0, 0, -42.5f, 0.5f, 1.000f, -1, 43, 192, 70, 214, 426, 70, 130}, /* NO_ACCESS (European 290) 0.28 */
    {260, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 43, 256, 202, 0, 640, 182, 224}, /* BACK (European 291) 0.40 */
    {263, 91, 0, 0, 128, 20, 0, 0, 0, 0, 22.0f, 0.5f, 1.000f, -1, 52, 40, 50, 0, 640, 30, 70}, /* OPTIONS (European 294) 0.53 */
    {264, 92, 128, 0, 128, 20, 0, 0, 0, 0, 34.0f, 1.0f, 1.000f, -1, 52, 40, 70, 0, 640, 70, 100}, /* PAUSE_BACK (European 295) 0.40 */
    {265, 93, 0, 180, 128, 20, 0, 0, 0, 0, 9.0f, 2.0f, 1.000f, -1, 52, 40, 110, 0, 640, 100, 150}, /* END_GAME (European 296) 0.31 */
    {268, 94, 0, 0, 128, 20, 0, 0, 0, 0, 0.0f, 0.5f, 1.000f, -1, 54, 40, 50, 0, 256, 30, 77}, /* OPTIONS (European 299) 0.38 */
    {269, 101, 0, 40, 128, 20, 0, 0, 0, 0, 17.0f, 0.0f, 1.000f, -1, 54, 256, 50, 221, 640, 30, 77}, /* SOUND (European 308) 0.48 */
    {272, 102, 20, 60, 88, 20, 0, 0, 0, 0, -20.5f, 0.5f, 1.000f, -1, 54, 276, 65, 275, 367, 45, 85}, /* STEREO (European 311) 0.57 */
    {273, 103, 148, 60, 88, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 54, 276, 65, 292, 349, 45, 85}, /* MONO (European 312) 0.57 */
    {274, 104, 64, 140, 128, 20, 0, 0, 0, 0, -9.0f, 0.0f, 1.000f, -1, 54, 256, 85, 0, 640, 85, 112}, /* VIBRATION (European 313) 0.47 */
    {277, 13, 0, 160, 64, 20, 0, 0, 0, 0, -33.0f, -0.5f, 1.000f, -1, 54, 288, 100, 275, 367, 93, 120}, /* ACTIVATE (European 316) 0.66 */
    {278, 14, 64, 160, 64, 20, 0, 0, 0, 0, -31.5f, 4.1f, 0.547f, -1, 54, 288, 100, 275, 367, 93, 120}, /* DEACTIVATE (European 317) 0.58 */
    {279, 108, 30, 20, 132, 20, 0, 0, 0, 0, -131.0f, 4.6f, 0.637f, -1, 54, 254, 120, 0, 640, 120, 140}, /* BUTTON_CONFIG (European 323) 0.41 */
    {280, 109, 0, 100, 128, 20, 0, 0, 0, 0, 1.0f, 0.0f, 1.000f, -1, 54, 256, 140, 0, 640, 140, 165}, /* BRIGHTNESS (European 324) 0.62 */
    {281, 68, 128, 0, 128, 20, 0, 0, 0, 0, 34.0f, 1.0f, 1.000f, -1, 54, 256, 170, 0, 640, 165, 210}, /* BACK (European 332) 0.40 */
    {284, 111, 30, 20, 132, 20, 0, 0, 0, 0, -62.5f, 4.6f, 0.637f, -1, 55, 40, 50, 0, 231, 30, 78}, /* BUTTON_CONFIG (European 335) 0.27 */
    {285, 112, 0, 120, 128, 20, 0, 0, 0, 0, 3.0f, -0.5f, 1.000f, -1, 55, 256, 50, 248, 380, 30, 78}, /* JUMP (European 336) 0.60 */
    {286, 113, 128, 100, 128, 20, 0, 0, 0, 0, 3.0f, 0.0f, 1.000f, -1, 55, 256, 68, 0, 380, 48, 96}, /* ATTACK (European 337) 0.52 */
    {287, 114, 64, 80, 192, 20, 0, 0, 0, 0, 109.0f, 1.5f, 1.000f, -1, 55, 192, 86, 0, 380, 78, 114}, /* ACTION (European 338) 0.41 */
    {288, 115, 128, 120, 128, 20, 0, 0, 0, 0, 2.0f, 1.5f, 1.000f, -1, 55, 256, 104, 0, 379, 96, 132}, /* RELEASE (European 339) 0.63 */
    {289, 116, 0, 140, 192, 20, 0, 0, 0, 0, -106.0f, 0.5f, 1.000f, -1, 55, 192, 122, 0, 379, 114, 156}, /* HOLD_HAND_CALL (European 340) 0.44 */
    {290, 117, 128, 40, 128, 20, 0, 0, 0, 0, 45.0f, 0.5f, 1.000f, -1, 55, 256, 140, 0, 381, 132, 165}, /* ZOOM (European 341) 0.57 */
    {339, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f, 1.000f, -1, 55, 224, 170, 0, 277, 165, 210}, /* OK (European 390) 0.16 */
    {340, 118, 0, 220, 128, 20, 0, 0, 0, 0, 18.0f, 0.5f, 1.000f, -1, 55, 352, 170, 377, 640, 165, 210}, /* DEFAULT (European 391) 0.49 */
    {343, 119, 0, 100, 128, 20, 0, 0, 0, 0, 0.0f, -0.5f, 1.000f, -1, 56, 40, 50, 0, 640, 30, 90}, /* BRIGHTNESS (European 394) 0.48 */
    {361, 120, 0, 200, 256, 20, 0, 0, 320, 20, -33.0f, 0.5f, 1.000f, -1, 56, 160, 145, 0, 0, 0, 0}, /* ADJUST_HINT (European 413) 0.54 */
    {362, 120, 0, 80, 64, 20, 256, 0, 320, 20, -33.0f, 0.5f, 1.000f, -1, 56, 416, 145, 0, 0, 0, 0}, /* ADJUST_HINT (European 413) 0.54 */
    {363, 121, 128, 220, 64, 20, 0, 0, 0, 0, -17.5f, 1.5f, 1.000f, -1, 56, 60, 123, 0, 117, 106, 156}, /* DARK (European 414) 0.42 */
    {364, 122, 192, 220, 64, 20, 0, 0, 0, 0, -17.5f, 1.0f, 1.000f, -1, 56, 516, 123, 517, 640, 106, 156}, /* LIGHT (European 415) 0.39 */
    {365, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f, 1.000f, -1, 56, 232, 170, 249, 292, 165, 210}, /* OK (European 416) 0.16 */
    {367, 118, 0, 220, 128, 20, 0, 0, 0, 0, 18.0f, 0.5f, 1.000f, -1, 56, 380, 170, 405, 640, 165, 210}, /* DEFAULT (European 418) 0.49 */
    {372, 123, 0, 120, 256, 40, 0, 0, 0, 0, 0.0f, 1.5f, 1.000f, -1, 57, 192, 100, 0, 640, 60, 171}, /* GAME_WILL_END (European 423) 0.62 */
    {373, 10, 144, 160, 96, 20, 0, 0, 0, 0, 16.5f, 1.0f, 1.000f, -1, 57, 180, 202, 0, 247, 182, 224}, /* YES (European 424) 0.59 */
    {374, 11, 144, 180, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f, 1.000f, -1, 57, 364, 202, 396, 640, 182, 224}, /* NO (European 425) 0.33 */
    {377, 124, 0, 200, 256, 20, 0, 0, 0, 0, -21.0f, -1.0f, 1.000f, -1, 58, 192, 110, 0, 640, 90, 150}, /* CONTINUE_Q (European 428) 0.77 */
    {378, 10, 144, 160, 96, 20, 0, 0, 0, 0, 16.5f, 1.0f, 1.000f, -1, 58, 180, 202, 0, 247, 182, 224}, /* YES (European 429) 0.59 */
    {379, 11, 144, 180, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f, 1.000f, -1, 58, 364, 202, 396, 640, 182, 224}, /* NO (European 430) 0.33 */
};

/* the August 2001 preview */
const UiMenuTextDiscRow ui_menu_text_rows_aug6[] = {
    {1, 7, 0, 0, 256, 30, 0, 0, 0, 0, -64.0f, -7.5f, 1.000f, -1, 1, 192, 60, 0, 640, 30, 90}, /* NO_CARD (European 38) -0.01, USA -0.00 */
    {2, 8, 0, 60, 256, 45, 0, 0, 0, 0, -64.5f, 0.0f, 1.000f, -1, 1, 192, 90, 0, 640, 90, 180}, /* NEED_START (European 39) 0.40, USA 0.82 */
    {3, 9, 0, 30, 256, 30, 0, 0, 256, 75, -64.0f, -0.5f, 1.000f, -1, 2, 192, 60, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) 0.21, USA 0.23 */
    {4, 9, 0, 60, 256, 45, 0, 30, 256, 75, -64.0f, -0.5f, 1.000f, -1, 2, 192, 90, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) 0.21, USA 0.23 */
    {5, 10, 128, 160, 64, 20, 0, 0, 0, 0, 1.5f, 0.5f, 1.000f, -1, 3, 224, 160, 0, 273, 140, 200}, /* YES (European 41) 0.65, USA 0.99 */
    {6, 11, 192, 160, 64, 20, 0, 0, 0, 0, 3.5f, 0.5f, 1.000f, -1, 3, 352, 160, 373, 640, 140, 200}, /* NO (European 42) 0.67, USA 0.99 */
    {7, 12, 0, 140, 256, 20, 0, 0, 0, 0, 62.5f, 0.0f, 1.000f, -1, 6, 192, 127, 0, 640, 107, 148}, /* VIBRATION (European 43) 0.69, USA 0.98 */
    {8, 13, 0, 160, 64, 20, 0, 0, 0, 0, -33.0f, -0.5f, 1.000f, -1, 6, 288, 150, 0, 640, 149, 170}, /* ACTIVATE (European 44) 0.66, USA 0.99 */
    {9, 14, 64, 160, 64, 20, 0, 0, 0, 0, -31.5f, 4.1f, 0.547f, -1, 6, 288, 170, 0, 640, 170, 210}, /* DEACTIVATE (European 45) 0.58, USA 0.98 */
    {14, 15, 128, 120, 128, 20, 0, 0, 0, 0, 0.0f, 1.0f, 1.000f, -1, 9, 256, 135, 0, 640, 115, 160}, /* CONTINUE (European 49) 0.72, USA 0.86 */
    {15, 16, 0, 120, 128, 20, 0, 0, 0, 0, -25.5f, 0.0f, 1.000f, -1, 9, 256, 165, 0, 640, 160, 205}, /* NEW_GAME (European 50) 0.84, USA 0.91 */
    {16, 16, 0, 120, 128, 20, 0, 0, 0, 0, -25.5f, 0.0f, 1.000f, -1, 10, 256, 165, 0, 640, 145, 205}, /* NEW_GAME (European 51) 0.84, USA 0.91 */
    {17, 17, 208, 110, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f, 1.000f, -1, 11, 232, 70, 0, 0, 0, 0}, /* DIGIT_1 (European 52) 0.63, USA 0.80 */
    {18, 18, 208, 125, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f, 1.000f, -1, 11, 272, 70, 0, 0, 0, 0}, /* DIGIT_2 (European 53) 0.37, USA 0.75 */
    {19, 19, 208, 140, 16, 15, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 11, 312, 70, 0, 0, 0, 0}, /* DIGIT_3 (European 54) 0.31, USA 0.90 */
    {20, 20, 208, 155, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f, 1.000f, -1, 11, 352, 70, 0, 0, 0, 0}, /* DIGIT_4 (European 55) 0.56, USA 0.82 */
    {21, 21, 208, 170, 16, 15, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 11, 392, 70, 0, 0, 0, 0}, /* DIGIT_5 (European 56) 0.65, USA 0.46 */
    {22, 22, 208, 185, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 232, 90, 0, 0, 0, 0}, /* DIGIT_6 (European 57) 0.69, USA 0.46 */
    {23, 23, 240, 110, 16, 15, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 11, 272, 90, 0, 0, 0, 0}, /* DIGIT_7 (European 58) 0.76, USA 0.91 */
    {24, 24, 240, 125, 16, 15, 0, 0, 0, 0, -2.0f, -1.5f, 1.000f, -1, 11, 312, 90, 0, 0, 0, 0}, /* DIGIT_8 (European 59) 0.51, USA 0.55 */
    {25, 25, 240, 140, 16, 15, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 11, 352, 90, 0, 0, 0, 0}, /* DIGIT_9 (European 60) 0.61, USA 0.67 */
    {26, 26, 224, 170, 27, 15, 0, 0, 0, 0, -1.5f, 0.0f, 1.000f, -1, 11, 388, 90, 0, 0, 0, 0}, /* DIGIT_10 (European 61) 0.63, USA 0.65 */
    {27, 27, 192, 110, 16, 15, 0, 0, 0, 0, -1.5f, 0.0f, 1.000f, -1, 11, 232, 70, 0, 0, 0, 0}, /* DIGIT_1 (European 62) 0.76, USA 1.00 */
    {28, 28, 192, 125, 16, 15, 0, 0, 0, 0, -2.0f, 0.0f, 1.000f, -1, 11, 272, 70, 0, 0, 0, 0}, /* DIGIT_2 (European 63) 0.65, USA 0.98 */
    {29, 29, 192, 140, 16, 15, 0, 0, 0, 0, -3.0f, -0.5f, 1.000f, -1, 11, 312, 70, 0, 0, 0, 0}, /* DIGIT_3 (European 64) 0.44, USA 0.98 */
    {30, 30, 192, 155, 16, 15, 0, 0, 0, 0, -2.5f, 0.0f, 1.000f, -1, 11, 352, 70, 0, 0, 0, 0}, /* DIGIT_4 (European 65) 0.77, USA 0.99 */
    {31, 31, 192, 170, 16, 15, 0, 0, 0, 0, -1.5f, -0.5f, 1.000f, -1, 11, 392, 70, 0, 0, 0, 0}, /* DIGIT_5 (European 66) 0.54, USA 0.84 */
    {32, 32, 192, 185, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 232, 90, 0, 0, 0, 0}, /* DIGIT_6 (European 67) 0.59, USA 0.98 */
    {33, 33, 224, 110, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 272, 90, 0, 0, 0, 0}, /* DIGIT_7 (European 68) 0.54, USA 0.99 */
    {34, 34, 224, 125, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 312, 90, 0, 0, 0, 0}, /* DIGIT_8 (European 69) 0.48, USA 0.99 */
    {35, 35, 224, 140, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 352, 90, 0, 0, 0, 0}, /* DIGIT_9 (European 70) 0.69, USA 0.71 */
    {36, 36, 224, 155, 27, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 388, 90, 0, 0, 0, 0}, /* DIGIT_10 (European 71) 0.67, USA 0.99 */
    {37, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 11, 192, 62, 0, 640, 43, 152}, /* DO_NOT_REMOVE (European 72) 0.12, USA 0.23 */
    {38, 38, 0, 220, 128, 15, 0, 0, 0, 0, -64.0f, 0.0f, 1.000f, -1, 11, 256, 8, 0, 640, 0, 38}, /* ACCESSING (European 73) 0.57, USA 0.99 */
    {39, 39, 129, 180, 11, 13, 0, 0, 0, 0, -4.5f, -1.5f, 1.000f, -1, 12, 312, 150, 0, 0, 0, 0}, /* COLON (European 74) 0.58, USA 0.98 */
    {40, 39, 129, 180, 11, 13, 0, 0, 0, 0, -4.5f, -1.5f, 1.000f, -1, 12, 360, 150, 0, 0, 0, 0}, /* COLON (European 75) 0.58, USA 0.98 */
    {41, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 76) 0.73, USA 0.92 */
    {42, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 77) 0.50, USA 0.66 */
    {43, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 78) 0.39, USA 0.98 */
    {44, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 79) 0.62, USA 0.76 */
    {45, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 80) 0.48, USA 0.98 */
    {46, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 81) 0.68, USA 0.98 */
    {47, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 82) 0.79, USA 0.99 */
    {48, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 83) 0.40, USA 0.98 */
    {49, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 84) 0.56, USA 0.98 */
    {50, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 85) 0.60, USA 0.99 */
    {51, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 86) 0.73, USA 0.92 */
    {52, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 87) 0.50, USA 0.66 */
    {53, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 88) 0.39, USA 0.98 */
    {54, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 89) 0.62, USA 0.76 */
    {55, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 90) 0.48, USA 0.98 */
    {56, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 91) 0.68, USA 0.98 */
    {57, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 92) 0.79, USA 0.99 */
    {58, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 93) 0.40, USA 0.98 */
    {59, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 94) 0.56, USA 0.98 */
    {60, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 95) 0.60, USA 0.99 */
    {61, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 96) 0.73, USA 0.92 */
    {62, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 97) 0.50, USA 0.66 */
    {63, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 98) 0.39, USA 0.98 */
    {64, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 99) 0.62, USA 0.76 */
    {65, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 100) 0.48, USA 0.98 */
    {66, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 101) 0.68, USA 0.98 */
    {67, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 102) 0.79, USA 0.99 */
    {68, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 103) 0.40, USA 0.98 */
    {69, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 104) 0.56, USA 0.98 */
    {70, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 105) 0.60, USA 0.99 */
    {71, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 106) 0.73, USA 0.92 */
    {72, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 107) 0.50, USA 0.66 */
    {73, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 108) 0.39, USA 0.98 */
    {74, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 109) 0.62, USA 0.76 */
    {75, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 110) 0.48, USA 0.98 */
    {76, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 111) 0.68, USA 0.98 */
    {77, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 112) 0.79, USA 0.99 */
    {78, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 113) 0.40, USA 0.98 */
    {79, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 114) 0.56, USA 0.98 */
    {80, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 115) 0.60, USA 0.99 */
    {81, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 116) 0.73, USA 0.92 */
    {82, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 117) 0.50, USA 0.66 */
    {83, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 118) 0.39, USA 0.98 */
    {84, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 119) 0.62, USA 0.76 */
    {85, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 120) 0.48, USA 0.98 */
    {86, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 121) 0.68, USA 0.98 */
    {87, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 122) 0.79, USA 0.99 */
    {88, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 123) 0.40, USA 0.98 */
    {89, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 124) 0.56, USA 0.98 */
    {90, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 125) 0.60, USA 0.99 */
    {91, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 126) 0.73, USA 0.92 */
    {92, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 127) 0.50, USA 0.66 */
    {93, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 128) 0.39, USA 0.98 */
    {94, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 129) 0.62, USA 0.76 */
    {95, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 130) 0.48, USA 0.98 */
    {96, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 131) 0.68, USA 0.98 */
    {97, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 132) 0.79, USA 0.99 */
    {98, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 133) 0.40, USA 0.98 */
    {99, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 134) 0.56, USA 0.98 */
    {100, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 135) 0.60, USA 0.99 */
    {104, 50, 128, 15, 128, 15, 0, 0, 0, 0, -83.0f, 0.5f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_OLD_BRIDGE (European 140) 0.31, USA 1.00 */
    {106, 51, 128, 30, 128, 15, 0, 0, 0, 0, -86.0f, 0.5f, 1.000f, 0, 12, 280, 124, 282, 426, 119, 141}, /* LOC_TROLLEY_A (European 142) 0.36, USA 1.00 */
    {109, 52, 128, 60, 128, 15, 0, 0, 0, 0, -102.0f, 0.0f, 1.000f, 0, 12, 280, 124, 284, 426, 119, 141}, /* LOC_MAIN_GATE (European 145) 0.58, USA 1.00 */
    {110, 52, 128, 60, 128, 15, 0, 0, 0, 0, -102.0f, 0.0f, 1.000f, 0, 12, 280, 124, 284, 426, 119, 141}, /* LOC_MAIN_GATE (European 146) 0.58, USA 1.00 */
    {111, 53, 0, 75, 128, 15, 0, 0, 0, 0, -83.0f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_GRAVEYARD (European 147) 0.62, USA 1.00 */
    {113, 54, 0, 90, 128, 15, 0, 0, 0, 0, -97.1f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_WINDMILL (European 149) -0.01, USA 1.00 */
    {115, 55, 0, 105, 128, 15, 0, 0, 0, 0, -102.9f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_STONE_PILLAR (European 151) 0.29, USA 1.00 */
    {117, 56, 0, 120, 128, 15, 0, 0, 0, 0, -81.9f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_EAST_ARENA (European 153) 0.34, USA 1.00 */
    {119, 57, 0, 135, 128, 15, 0, 0, 0, 0, -83.0f, 1.0f, 1.000f, 0, 12, 280, 124, 282, 426, 119, 141}, /* LOC_EAST_REFLECTOR (European 155) 0.24, USA 1.00 */
    {120, 58, 128, 135, 128, 15, 0, 0, 0, 0, -84.0f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_WATERFALL (European 156) 0.21, USA 1.00 */
    {123, 59, 0, 165, 128, 15, 0, 0, 0, 0, -82.9f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_GONDOLA (European 159) 0.31, USA 1.00 */
    {124, 60, 128, 165, 128, 15, 0, 0, 0, 0, -82.8f, 0.5f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_WATER_TOWER (European 160) 0.34, USA 1.00 */
    {127, 61, 0, 195, 128, 15, 0, 0, 0, 0, -125.1f, 0.5f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_WEST_IDOL_STAIRS (European 163) 0.12, USA 1.00 */
    {137, 62, 0, 30, 128, 15, 0, 0, 0, 0, -86.0f, 0.5f, 1.000f, 0, 12, 280, 124, 282, 426, 119, 141}, /* LOC_TROLLEY_B (European 173) 0.39, USA 1.00 */
    {138, 63, 0, 45, 128, 15, 0, 0, 0, 0, -81.9f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_CRANE (European 174) 0.55, USA 1.00 */
    {139, 64, 128, 240, 128, 15, 0, 0, 0, 0, -83.9f, 0.5f, 1.000f, 0, 12, 280, 124, 282, 426, 119, 141}, /* LOC_SANDY_BEACH (European 175) 0.54, USA 1.00 */
    {145, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f, 1.000f, -1, 14, 212, 202, 229, 312, 182, 224}, /* OK (European 181) 0.16, USA 1.00 */
    {147, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 14, 396, 202, 405, 640, 182, 224}, /* BACK (European 183) 0.40, USA 1.00 */
    {149, 69, 0, 109, 192, 15, 0, 0, 384, 15, 0.5f, -13.5f, 1.000f, -1, 14, 128, 8, 0, 0, 0, 0}, /* SELECT_SLOT (European 185) 0.08, USA 0.14 */
    {150, 69, 0, 125, 192, 15, 192, 0, 384, 15, 0.5f, -13.5f, 1.000f, -1, 14, 320, 8, 0, 0, 0, 0}, /* SELECT_SLOT (European 185) 0.08, USA 0.14 */
    /* row 151 (SLOT_1) left out: the English ink wider than the rectangle, its words 0.44 times their size */
    /* row 152 (SLOT_2) left out: the English ink wider than the rectangle, its words 0.44 times their size */
    {156, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f, 1.000f, -1, 16, 212, 202, 229, 312, 182, 224}, /* OK (European 191) 0.16, USA 1.00 */
    {158, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 16, 396, 202, 405, 640, 182, 224}, /* BACK (European 193) 0.40, USA 1.00 */
    {160, 70, 0, 170, 192, 15, 0, 0, 384, 15, -1.0f, 1.0f, 1.000f, -1, 16, 129, 8, 0, 0, 0, 0}, /* SELECT_LOAD (European 195) 0.46, USA 0.98 */
    {161, 70, 0, 185, 192, 15, 190, 0, 384, 15, -1.0f, 1.0f, 1.000f, -1, 16, 319, 8, 0, 0, 0, 0}, /* SELECT_LOAD (European 195) 0.46, USA 0.98 */
    {165, 71, 0, 0, 256, 30, 0, 0, 0, 0, -42.0f, 0.5f, 1.000f, -1, 19, 192, 70, 214, 426, 70, 130}, /* NO_CARD (European 200) -0.03, USA 0.24 */
    {166, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 19, 256, 202, 0, 640, 182, 224}, /* BACK (European 201) 0.40, USA 1.00 */
    {170, 73, 0, 60, 256, 15, 0, 0, 0, 0, -44.0f, 0.0f, 1.000f, -1, 20, 192, 80, 214, 426, 71, 110}, /* NO_SAVE_DATA (European 205) 0.20, USA 0.99 */
    {171, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 20, 256, 202, 0, 640, 182, 224}, /* BACK (European 206) 0.40, USA 1.00 */
    {179, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 22, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 210) 0.12, USA 0.23 */
    {180, 74, 0, 235, 128, 15, 0, 0, 0, 0, -63.0f, 0.0f, 1.000f, -1, 22, 256, 8, 0, 640, 0, 38}, /* LOADING (European 211) 0.53, USA 0.99 */
    {183, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f, 1.000f, -1, 23, 180, 202, 0, 248, 182, 224}, /* YES (European 214) 0.60, USA 0.91 */
    {184, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.0f, 1.000f, -1, 23, 364, 202, 396, 640, 182, 224}, /* NO (European 215) 0.29, USA 0.82 */
    {187, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f, 1.000f, -1, 24, 180, 202, 0, 248, 182, 224}, /* YES (European 218) 0.60, USA 0.91 */
    {188, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.0f, 1.000f, -1, 24, 364, 202, 396, 640, 182, 224}, /* NO (European 219) 0.29, USA 0.82 */
    {189, 75, 0, 200, 192, 20, 0, 0, 0, 0, -9.5f, -1.0f, 1.000f, -1, 25, 224, 130, 0, 640, 110, 170}, /* SAVE_Q (European 220) 0.75, USA 0.87 */
    {193, 71, 0, 0, 256, 30, 0, 0, 0, 0, -42.0f, 0.5f, 1.000f, -1, 27, 192, 70, 214, 426, 70, 130}, /* NO_CARD (European 224) -0.03, USA 0.24 */
    {194, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 27, 256, 202, 0, 640, 182, 224}, /* BACK (European 225) 0.40, USA 1.00 */
    {198, 76, 0, 30, 256, 30, 0, 0, 0, 0, -40.0f, 0.5f, 1.000f, -1, 28, 192, 62, 214, 426, 62, 92}, /* NO_SPACE (European 229) 0.23, USA 0.20 */
    {199, 77, 0, 220, 256, 15, 0, 0, 0, 0, -42.5f, -0.5f, 1.000f, -1, 28, 192, 92, 214, 426, 92, 122}, /* NEED_360 (European 230) 0.27, USA 0.81 */
    {200, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 28, 256, 202, 0, 640, 182, 224}, /* BACK (European 231) 0.40, USA 1.00 */
    {204, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f, 1.000f, -1, 29, 212, 202, 229, 312, 182, 224}, /* OK (European 235) 0.16, USA 1.00 */
    {206, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 29, 396, 202, 405, 640, 182, 224}, /* BACK (European 237) 0.40, USA 1.00 */
    {208, 78, 0, 140, 192, 15, 0, 0, 384, 15, -0.5f, 1.0f, 1.000f, -1, 29, 129, 8, 0, 0, 0, 0}, /* SELECT_SAVE (European 239) 0.09, USA 0.99 */
    {209, 78, 0, 155, 192, 15, 190, 0, 384, 15, -0.5f, 1.0f, 1.000f, -1, 29, 319, 8, 0, 0, 0, 0}, /* SELECT_SAVE (European 239) 0.09, USA 0.99 */
    {211, 79, 0, 195, 256, 45, 0, 0, 0, 0, -43.0f, 0.5f, 1.000f, -1, 31, 192, 62, 214, 426, 62, 152}, /* OVERWRITE (European 242) 0.36, USA 0.85 */
    {213, 80, 0, 90, 256, 45, 0, 0, 0, 0, -1.5f, 1.5f, 1.000f, -1, 32, 192, 62, 214, 426, 62, 152}, /* NOT_FORMATTED (European 244) 0.28, USA 0.29 */
    {217, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 33, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 248) 0.12, USA 0.23 */
    {218, 81, 128, 235, 128, 15, 0, 0, 0, 0, -62.5f, 0.0f, 1.000f, -1, 33, 256, 8, 0, 640, 0, 38}, /* FORMATTING (European 249) 0.32, USA 0.99 */
    {222, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 34, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 253) 0.12, USA 0.23 */
    {223, 82, 128, 220, 128, 15, 0, 0, 0, 0, -63.0f, -0.5f, 1.000f, -1, 34, 256, 8, 0, 640, 0, 38}, /* SAVING (European 254) 0.62, USA 0.99 */
    {227, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 36, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 258) 0.12, USA 0.23 */
    {228, 38, 0, 220, 128, 15, 0, 0, 0, 0, -64.0f, 0.0f, 1.000f, -1, 36, 256, 8, 0, 640, 0, 38}, /* ACCESSING (European 259) 0.57, USA 0.99 */
    {230, 83, 0, 240, 256, 15, 0, 0, 0, 0, -2.0f, 2.0f, 1.000f, -1, 37, 192, 80, 214, 426, 71, 110}, /* FILE_SAVED (European 261) 0.66, USA 1.00 */
    {233, 84, 0, 160, 128, 20, 0, 0, 0, 0, -65.0f, 1.0f, 1.000f, -1, 38, 180, 202, 0, 307, 182, 224}, /* RESUME_GAME (European 264) 0.26, USA 0.89 */
    {234, 85, 0, 180, 128, 20, 0, 0, 0, 0, -64.0f, 1.0f, 1.000f, -1, 38, 332, 202, 347, 640, 182, 224}, /* END_GAME (European 265) 0.23, USA 0.92 */
    {238, 86, 0, 90, 256, 30, 0, 0, 0, 0, -2.0f, -0.5f, 1.000f, -1, 39, 192, 70, 214, 426, 70, 130}, /* GAME_WILL_END (European 269) 0.29, USA 0.99 */
    {239, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f, 1.000f, -1, 39, 180, 202, 0, 248, 182, 224}, /* YES (European 270) 0.60, USA 0.91 */
    {240, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.0f, 1.000f, -1, 39, 364, 202, 396, 640, 182, 224}, /* NO (European 271) 0.29, USA 0.82 */
    {244, 87, 0, 0, 256, 15, 0, 0, 0, 0, -31.0f, 1.0f, 1.000f, -1, 40, 192, 80, 214, 426, 71, 110}, /* SAVE_FAILED (European 275) 0.46, USA 0.98 */
    {245, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 40, 256, 202, 0, 640, 182, 224}, /* BACK (European 276) 0.40, USA 1.00 */
    {249, 88, 0, 135, 256, 15, 0, 0, 0, 0, -41.5f, 1.0f, 1.000f, -1, 41, 192, 80, 214, 426, 71, 110}, /* FORMAT_FAILED (European 280) 0.27, USA 1.00 */
    {250, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 41, 256, 202, 0, 640, 182, 224}, /* BACK (European 281) 0.40, USA 1.00 */
    {254, 89, 0, 180, 256, 15, 0, 0, 0, 0, -32.0f, 1.5f, 1.000f, -1, 42, 192, 80, 214, 426, 71, 110}, /* LOAD_FAILED (European 285) 0.18, USA 1.00 */
    {255, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 42, 256, 202, 0, 640, 182, 224}, /* BACK (European 286) 0.40, USA 1.00 */
    {259, 90, 0, 60, 256, 30, 0, 0, 0, 0, -42.5f, 0.5f, 1.000f, -1, 43, 192, 70, 214, 426, 70, 130}, /* NO_ACCESS (European 290) 0.17, USA 0.17 */
    {260, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 43, 256, 202, 0, 640, 182, 224}, /* BACK (European 291) 0.40, USA 1.00 */
    {263, 91, 0, 0, 128, 20, 0, 0, 0, 0, 22.0f, 0.5f, 1.000f, -1, 52, 40, 50, 0, 640, 30, 70}, /* OPTIONS (European 294) 0.53, USA 1.00 */
    {264, 92, 128, 0, 128, 20, 0, 0, 0, 0, 34.0f, 1.0f, 1.000f, -1, 52, 40, 70, 0, 640, 70, 100}, /* PAUSE_BACK (European 295) 0.40, USA 1.00 */
    {265, 93, 0, 180, 128, 20, 0, 0, 0, 0, 8.0f, 1.5f, 1.000f, -1, 52, 40, 110, 0, 640, 100, 150}, /* END_GAME (European 296) 0.34, USA 0.92 */
    {268, 94, 0, 0, 128, 20, 0, 0, 0, 0, 0.0f, 0.5f, 1.000f, -1, 54, 40, 50, 0, 256, 30, 77}, /* OPTIONS (European 299) 0.38, USA 1.00 */
    {269, 101, 0, 40, 128, 20, 0, 0, 0, 0, 17.0f, 0.0f, 1.000f, -1, 54, 256, 50, 221, 640, 30, 77}, /* SOUND (European 308) 0.48, USA 1.00 */
    {272, 102, 20, 60, 88, 20, 0, 0, 0, 0, -20.5f, 0.5f, 1.000f, -1, 54, 276, 65, 275, 367, 45, 85}, /* STEREO (European 311) 0.57, USA 1.00 */
    {273, 103, 148, 60, 88, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 54, 276, 65, 292, 349, 45, 85}, /* MONO (European 312) 0.57, USA 1.00 */
    {274, 104, 64, 140, 128, 20, 0, 0, 0, 0, -9.0f, 0.0f, 1.000f, -1, 54, 256, 85, 0, 640, 85, 112}, /* VIBRATION (European 313) 0.47, USA 0.98 */
    {277, 13, 0, 160, 64, 20, 0, 0, 0, 0, -33.0f, -0.5f, 1.000f, -1, 54, 288, 100, 275, 367, 93, 120}, /* ACTIVATE (European 316) 0.66, USA 0.99 */
    {278, 14, 64, 160, 64, 20, 0, 0, 0, 0, -31.5f, 4.1f, 0.547f, -1, 54, 288, 100, 275, 367, 93, 120}, /* DEACTIVATE (European 317) 0.58, USA 0.98 */
    {279, 108, 30, 20, 132, 20, 0, 0, 0, 0, -131.0f, 4.6f, 0.637f, -1, 54, 254, 120, 0, 640, 120, 140}, /* BUTTON_CONFIG (European 323) 0.41, USA 1.00 */
    {280, 109, 0, 100, 128, 20, 0, 0, 0, 0, 1.0f, 0.0f, 1.000f, -1, 54, 256, 140, 0, 640, 140, 165}, /* BRIGHTNESS (European 324) 0.62, USA 1.00 */
    {281, 68, 128, 0, 128, 20, 0, 0, 0, 0, 34.0f, 1.0f, 1.000f, -1, 54, 256, 170, 0, 640, 165, 210}, /* BACK (European 332) 0.40, USA 1.00 */
    {284, 111, 30, 20, 132, 20, 0, 0, 0, 0, -62.5f, 4.6f, 0.637f, -1, 55, 40, 50, 0, 231, 30, 78}, /* BUTTON_CONFIG (European 335) 0.27, USA 1.00 */
    {285, 112, 0, 120, 128, 20, 0, 0, 0, 0, 3.0f, -0.5f, 1.000f, -1, 55, 256, 50, 248, 380, 30, 78}, /* JUMP (European 336) 0.60, USA 1.00 */
    {286, 113, 128, 100, 128, 20, 0, 0, 0, 0, 3.0f, 0.0f, 1.000f, -1, 55, 256, 68, 0, 380, 48, 96}, /* ATTACK (European 337) 0.52, USA 1.00 */
    {287, 114, 64, 80, 192, 20, 0, 0, 0, 0, 109.0f, 1.5f, 1.000f, -1, 55, 192, 86, 0, 380, 78, 114}, /* ACTION (European 338) 0.41, USA 1.00 */
    {288, 115, 128, 120, 128, 20, 0, 0, 0, 0, 2.0f, 1.5f, 1.000f, -1, 55, 256, 104, 0, 379, 96, 132}, /* RELEASE (European 339) 0.63, USA 1.00 */
    {289, 116, 0, 140, 192, 20, 0, 0, 0, 0, -106.0f, 0.5f, 1.000f, -1, 55, 192, 122, 0, 379, 114, 156}, /* HOLD_HAND_CALL (European 340) 0.44, USA 1.00 */
    {290, 117, 128, 40, 128, 20, 0, 0, 0, 0, 45.0f, 0.5f, 1.000f, -1, 55, 256, 140, 0, 381, 132, 165}, /* ZOOM (European 341) 0.57, USA 1.00 */
    {339, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f, 1.000f, -1, 55, 224, 170, 0, 277, 165, 210}, /* OK (European 390) 0.16, USA 1.00 */
    {340, 118, 0, 220, 128, 20, 0, 0, 0, 0, 18.0f, 0.5f, 1.000f, -1, 55, 352, 170, 377, 640, 165, 210}, /* DEFAULT (European 391) 0.49, USA 1.00 */
    {343, 119, 0, 100, 128, 20, 0, 0, 0, 0, 0.0f, -0.5f, 1.000f, -1, 56, 40, 50, 0, 640, 30, 90}, /* BRIGHTNESS (European 394) 0.48, USA 1.00 */
    {361, 120, 0, 200, 256, 20, 0, 0, 320, 20, -33.0f, 0.5f, 1.000f, -1, 56, 160, 145, 0, 0, 0, 0}, /* ADJUST_HINT (European 413) 0.54, USA 1.00 */
    {362, 120, 0, 80, 64, 20, 256, 0, 320, 20, -33.0f, 0.5f, 1.000f, -1, 56, 416, 145, 0, 0, 0, 0}, /* ADJUST_HINT (European 413) 0.54, USA 1.00 */
    {363, 121, 128, 220, 64, 20, 0, 0, 0, 0, -17.5f, 1.5f, 1.000f, -1, 56, 60, 123, 0, 117, 106, 156}, /* DARK (European 414) 0.42, USA 1.00 */
    {364, 122, 192, 220, 64, 20, 0, 0, 0, 0, -17.5f, 1.0f, 1.000f, -1, 56, 516, 123, 517, 640, 106, 156}, /* LIGHT (European 415) 0.39, USA 1.00 */
    {365, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f, 1.000f, -1, 56, 232, 170, 249, 292, 165, 210}, /* OK (European 416) 0.16, USA 1.00 */
    {367, 118, 0, 220, 128, 20, 0, 0, 0, 0, 18.0f, 0.5f, 1.000f, -1, 56, 380, 170, 405, 640, 165, 210}, /* DEFAULT (European 418) 0.49, USA 1.00 */
    {372, 123, 0, 120, 256, 40, 0, 0, 0, 0, 0.0f, 1.0f, 1.000f, -1, 57, 192, 100, 0, 640, 60, 171}, /* GAME_WILL_END (European 423) 0.56, USA 0.94 */
    {373, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f, 1.000f, -1, 57, 180, 202, 0, 248, 182, 224}, /* YES (European 424) 0.60, USA 0.91 */
    {374, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.0f, 1.000f, -1, 57, 364, 202, 396, 640, 182, 224}, /* NO (European 425) 0.29, USA 0.82 */
    {377, 124, 0, 200, 256, 20, 0, 0, 0, 0, -21.0f, -2.0f, 1.000f, -1, 58, 192, 110, 0, 640, 90, 150}, /* CONTINUE_Q (European 428) 0.74, USA 0.83 */
    {378, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f, 1.000f, -1, 58, 180, 202, 0, 248, 182, 224}, /* YES (European 429) 0.60, USA 0.91 */
    {379, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.0f, 1.000f, -1, 58, 364, 202, 396, 640, 182, 224}, /* NO (European 430) 0.29, USA 0.82 */
};

/* the June 2001 demo */
const UiMenuTextDiscRow ui_menu_text_rows_jun26[] = {
    {1, 7, 0, 0, 256, 30, 0, 0, 0, 0, -64.0f, -7.5f, 1.000f, -1, 1, 192, 60, 0, 640, 30, 90}, /* NO_CARD (European 38) -0.01, USA -0.00 */
    /* row 2 (NEED_START) left out: the sheet says "At least 400KB is needed" */
    /* row 3 (NO_SPACE_START) left out: the sheet says "with row 4: At least 400KB is needed" */
    /* row 4 (NO_SPACE_START) left out: the sheet says "At least 400KB is needed" */
    {5, 10, 128, 160, 64, 20, 0, 0, 0, 0, 1.5f, 0.5f, 1.000f, -1, 3, 224, 160, 0, 273, 140, 200}, /* YES (European 41) 0.65, USA 0.99 */
    {6, 11, 192, 160, 64, 20, 0, 0, 0, 0, 3.5f, 0.5f, 1.000f, -1, 3, 352, 160, 373, 640, 140, 200}, /* NO (European 42) 0.68, USA 0.99 */
    {7, 12, 0, 140, 256, 20, 0, 0, 0, 0, 62.5f, 0.0f, 1.000f, -1, 6, 192, 122, 0, 640, 102, 146}, /* VIBRATION (European 43) 0.69, USA 0.98 */
    {8, 13, 0, 160, 64, 20, 0, 0, 0, 0, -33.0f, -0.5f, 1.000f, -1, 6, 288, 150, 0, 640, 146, 170}, /* ACTIVATE (European 44) 0.66, USA 0.99 */
    {9, 14, 64, 160, 64, 20, 0, 0, 0, 0, -31.5f, 4.1f, 0.547f, -1, 6, 288, 170, 0, 640, 170, 210}, /* DEACTIVATE (European 45) 0.58, USA 0.98 */
    {14, 15, 128, 120, 128, 20, 0, 0, 0, 0, 0.0f, 1.0f, 1.000f, -1, 9, 256, 135, 0, 640, 115, 160}, /* CONTINUE (European 49) 0.72, USA 0.86 */
    {15, 16, 0, 120, 128, 20, 0, 0, 0, 0, -25.5f, 0.0f, 1.000f, -1, 9, 256, 165, 0, 640, 160, 205}, /* NEW_GAME (European 50) 0.84, USA 0.91 */
    {16, 16, 0, 120, 128, 20, 0, 0, 0, 0, -25.5f, 0.0f, 1.000f, -1, 10, 256, 165, 0, 640, 145, 205}, /* NEW_GAME (European 51) 0.84, USA 0.91 */
    {17, 17, 208, 110, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f, 1.000f, -1, 11, 232, 70, 0, 0, 0, 0}, /* DIGIT_1 (European 52) 0.63, USA 0.80 */
    {18, 18, 208, 125, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f, 1.000f, -1, 11, 272, 70, 0, 0, 0, 0}, /* DIGIT_2 (European 53) 0.37, USA 0.75 */
    {19, 19, 208, 140, 16, 15, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 11, 312, 70, 0, 0, 0, 0}, /* DIGIT_3 (European 54) 0.31, USA 0.90 */
    {20, 20, 208, 155, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f, 1.000f, -1, 11, 352, 70, 0, 0, 0, 0}, /* DIGIT_4 (European 55) 0.56, USA 0.82 */
    {21, 21, 208, 170, 16, 15, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 11, 392, 70, 0, 0, 0, 0}, /* DIGIT_5 (European 56) 0.65, USA 0.46 */
    {22, 22, 208, 185, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 232, 90, 0, 0, 0, 0}, /* DIGIT_6 (European 57) 0.69, USA 0.46 */
    {23, 23, 240, 110, 16, 15, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 11, 272, 90, 0, 0, 0, 0}, /* DIGIT_7 (European 58) 0.76, USA 0.91 */
    {24, 24, 240, 125, 16, 15, 0, 0, 0, 0, -2.0f, -1.5f, 1.000f, -1, 11, 312, 90, 0, 0, 0, 0}, /* DIGIT_8 (European 59) 0.51, USA 0.55 */
    {25, 25, 240, 140, 16, 15, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 11, 352, 90, 0, 0, 0, 0}, /* DIGIT_9 (European 60) 0.61, USA 0.67 */
    {26, 26, 224, 170, 27, 15, 0, 0, 0, 0, -1.5f, 0.0f, 1.000f, -1, 11, 388, 90, 0, 0, 0, 0}, /* DIGIT_10 (European 61) 0.63, USA 0.65 */
    {27, 27, 192, 110, 16, 15, 0, 0, 0, 0, -1.5f, 0.0f, 1.000f, -1, 11, 232, 70, 0, 0, 0, 0}, /* DIGIT_1 (European 62) 0.76, USA 1.00 */
    {28, 28, 192, 125, 16, 15, 0, 0, 0, 0, -2.0f, 0.0f, 1.000f, -1, 11, 272, 70, 0, 0, 0, 0}, /* DIGIT_2 (European 63) 0.65, USA 0.98 */
    {29, 29, 192, 140, 16, 15, 0, 0, 0, 0, -3.0f, -0.5f, 1.000f, -1, 11, 312, 70, 0, 0, 0, 0}, /* DIGIT_3 (European 64) 0.44, USA 0.98 */
    {30, 30, 192, 155, 16, 15, 0, 0, 0, 0, -2.5f, 0.0f, 1.000f, -1, 11, 352, 70, 0, 0, 0, 0}, /* DIGIT_4 (European 65) 0.77, USA 0.99 */
    {31, 31, 192, 170, 16, 15, 0, 0, 0, 0, -1.5f, -0.5f, 1.000f, -1, 11, 392, 70, 0, 0, 0, 0}, /* DIGIT_5 (European 66) 0.54, USA 0.84 */
    {32, 32, 192, 185, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 232, 90, 0, 0, 0, 0}, /* DIGIT_6 (European 67) 0.59, USA 0.98 */
    {33, 33, 224, 110, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 272, 90, 0, 0, 0, 0}, /* DIGIT_7 (European 68) 0.54, USA 0.99 */
    {34, 34, 224, 125, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 312, 90, 0, 0, 0, 0}, /* DIGIT_8 (European 69) 0.48, USA 0.99 */
    {35, 35, 224, 140, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 352, 90, 0, 0, 0, 0}, /* DIGIT_9 (European 70) 0.69, USA 0.71 */
    {36, 36, 224, 155, 27, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 388, 90, 0, 0, 0, 0}, /* DIGIT_10 (European 71) 0.67, USA 0.99 */
    {37, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 11, 192, 62, 0, 640, 43, 152}, /* DO_NOT_REMOVE (European 72) 0.12, USA 0.23 */
    {38, 38, 0, 220, 128, 15, 0, 0, 0, 0, -64.0f, 0.0f, 1.000f, -1, 11, 256, 8, 0, 640, 0, 38}, /* ACCESSING (European 73) 0.57, USA 0.99 */
    {39, 39, 129, 180, 11, 13, 0, 0, 0, 0, -4.5f, -1.5f, 1.000f, -1, 12, 312, 150, 0, 0, 0, 0}, /* COLON (European 74) 0.58, USA 0.98 */
    {40, 39, 129, 180, 11, 13, 0, 0, 0, 0, -4.5f, -1.5f, 1.000f, -1, 12, 360, 150, 0, 0, 0, 0}, /* COLON (European 75) 0.58, USA 0.98 */
    {41, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 76) 0.72, USA 0.92 */
    {42, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 77) 0.50, USA 0.67 */
    {43, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 78) 0.39, USA 0.98 */
    {44, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 79) 0.46, USA 0.83 */
    {45, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 80) 0.48, USA 0.98 */
    {46, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 81) 0.69, USA 0.98 */
    {47, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 82) 0.79, USA 0.99 */
    {48, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 83) 0.39, USA 0.98 */
    {49, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 84) 0.56, USA 0.98 */
    {50, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 85) 0.59, USA 0.98 */
    {51, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 86) 0.72, USA 0.92 */
    {52, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 87) 0.50, USA 0.67 */
    {53, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 88) 0.39, USA 0.98 */
    {54, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 89) 0.46, USA 0.83 */
    {55, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 90) 0.48, USA 0.98 */
    {56, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 91) 0.69, USA 0.98 */
    {57, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 92) 0.79, USA 0.99 */
    {58, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 93) 0.39, USA 0.98 */
    {59, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 94) 0.56, USA 0.98 */
    {60, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 95) 0.59, USA 0.98 */
    {61, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 96) 0.72, USA 0.92 */
    {62, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 97) 0.50, USA 0.67 */
    {63, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 98) 0.39, USA 0.98 */
    {64, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 99) 0.46, USA 0.83 */
    {65, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 100) 0.48, USA 0.98 */
    {66, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 101) 0.69, USA 0.98 */
    {67, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 102) 0.79, USA 0.99 */
    {68, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 103) 0.39, USA 0.98 */
    {69, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 104) 0.56, USA 0.98 */
    {70, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 105) 0.59, USA 0.98 */
    {71, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 106) 0.72, USA 0.92 */
    {72, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 107) 0.50, USA 0.67 */
    {73, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 108) 0.39, USA 0.98 */
    {74, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 109) 0.46, USA 0.83 */
    {75, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 110) 0.48, USA 0.98 */
    {76, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 111) 0.69, USA 0.98 */
    {77, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 112) 0.79, USA 0.99 */
    {78, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 113) 0.39, USA 0.98 */
    {79, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 114) 0.56, USA 0.98 */
    {80, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 115) 0.59, USA 0.98 */
    {81, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 116) 0.72, USA 0.92 */
    {82, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 117) 0.50, USA 0.67 */
    {83, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 118) 0.39, USA 0.98 */
    {84, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 119) 0.46, USA 0.83 */
    {85, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 120) 0.48, USA 0.98 */
    {86, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 121) 0.69, USA 0.98 */
    {87, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 122) 0.79, USA 0.99 */
    {88, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 123) 0.39, USA 0.98 */
    {89, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 124) 0.56, USA 0.98 */
    {90, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 125) 0.59, USA 0.98 */
    {91, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 126) 0.72, USA 0.92 */
    {92, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 127) 0.50, USA 0.67 */
    {93, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 128) 0.39, USA 0.98 */
    {94, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 129) 0.46, USA 0.83 */
    {95, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 130) 0.48, USA 0.98 */
    {96, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 131) 0.69, USA 0.98 */
    {97, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 132) 0.79, USA 0.99 */
    {98, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 133) 0.39, USA 0.98 */
    {99, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 134) 0.56, USA 0.98 */
    {100, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 135) 0.59, USA 0.98 */
    {104, 50, 128, 15, 128, 15, 0, 0, 0, 0, -83.0f, 0.5f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_OLD_BRIDGE (European 140) 0.31, USA 1.00 */
    {106, 51, 128, 30, 128, 15, 0, 0, 0, 0, -86.0f, 0.5f, 1.000f, 0, 12, 280, 124, 282, 426, 119, 141}, /* LOC_TROLLEY_A (European 142) 0.36, USA 1.00 */
    {109, 52, 128, 60, 128, 15, 0, 0, 0, 0, -102.0f, 0.0f, 1.000f, 0, 12, 280, 124, 284, 426, 119, 141}, /* LOC_MAIN_GATE (European 145) 0.58, USA 1.00 */
    {110, 52, 128, 60, 128, 15, 0, 0, 0, 0, -102.0f, 0.0f, 1.000f, 0, 12, 280, 124, 284, 426, 119, 141}, /* LOC_MAIN_GATE (European 146) 0.58, USA 1.00 */
    {111, 53, 0, 75, 128, 15, 0, 0, 0, 0, -83.0f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_GRAVEYARD (European 147) 0.62, USA 1.00 */
    {113, 54, 0, 90, 128, 15, 0, 0, 0, 0, -97.1f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_WINDMILL (European 149) -0.01, USA 1.00 */
    {115, 55, 0, 105, 128, 15, 0, 0, 0, 0, -102.9f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_STONE_PILLAR (European 151) 0.29, USA 1.00 */
    {117, 56, 0, 120, 128, 15, 0, 0, 0, 0, -81.9f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_EAST_ARENA (European 153) 0.34, USA 1.00 */
    {119, 57, 0, 135, 128, 15, 0, 0, 0, 0, -83.0f, 1.0f, 1.000f, 0, 12, 280, 124, 282, 426, 119, 141}, /* LOC_EAST_REFLECTOR (European 155) 0.24, USA 1.00 */
    {120, 58, 128, 135, 128, 15, 0, 0, 0, 0, -84.0f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_WATERFALL (European 156) 0.21, USA 1.00 */
    {123, 59, 0, 165, 128, 15, 0, 0, 0, 0, -82.9f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_GONDOLA (European 159) 0.31, USA 1.00 */
    {124, 60, 128, 165, 128, 15, 0, 0, 0, 0, -82.8f, 0.5f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_WATER_TOWER (European 160) 0.34, USA 1.00 */
    {127, 61, 0, 195, 128, 15, 0, 0, 0, 0, -125.1f, 0.5f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_WEST_IDOL_STAIRS (European 163) 0.12, USA 1.00 */
    {137, 62, 0, 30, 128, 15, 0, 0, 0, 0, -86.0f, 0.5f, 1.000f, 0, 12, 280, 124, 282, 426, 119, 141}, /* LOC_TROLLEY_B (European 173) 0.39, USA 1.00 */
    {138, 63, 0, 45, 128, 15, 0, 0, 0, 0, -81.9f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 426, 119, 141}, /* LOC_CRANE (European 174) 0.55, USA 1.00 */
    {139, 64, 128, 240, 128, 15, 0, 0, 0, 0, -83.9f, 0.5f, 1.000f, 0, 12, 280, 124, 282, 426, 119, 141}, /* LOC_SANDY_BEACH (European 175) 0.54, USA 1.00 */
    {145, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.5f, 1.000f, -1, 14, 212, 202, 229, 312, 182, 224}, /* OK (European 181) 0.17, USA 0.92 */
    {147, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 14, 396, 202, 405, 640, 182, 224}, /* BACK (European 183) 0.40, USA 1.00 */
    {149, 69, 0, 109, 192, 15, 0, 0, 384, 15, 0.5f, -13.5f, 1.000f, -1, 14, 128, 8, 0, 0, 0, 0}, /* SELECT_SLOT (European 185) 0.08, USA 0.14 */
    {150, 69, 0, 125, 192, 15, 192, 0, 384, 15, 0.5f, -13.5f, 1.000f, -1, 14, 320, 8, 0, 0, 0, 0}, /* SELECT_SLOT (European 185) 0.08, USA 0.14 */
    /* row 151 (SLOT_1) left out: the English ink wider than the rectangle, its words 0.44 times their size */
    /* row 152 (SLOT_2) left out: the English ink wider than the rectangle, its words 0.44 times their size */
    {156, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.5f, 1.000f, -1, 16, 212, 202, 229, 312, 182, 224}, /* OK (European 191) 0.17, USA 0.92 */
    {158, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 16, 396, 202, 405, 640, 182, 224}, /* BACK (European 193) 0.40, USA 1.00 */
    {160, 70, 0, 170, 192, 15, 0, 0, 384, 15, -1.0f, 1.0f, 1.000f, -1, 16, 129, 8, 0, 0, 0, 0}, /* SELECT_LOAD (European 195) 0.46, USA 0.98 */
    {161, 70, 0, 185, 192, 15, 190, 0, 384, 15, -1.0f, 1.0f, 1.000f, -1, 16, 319, 8, 0, 0, 0, 0}, /* SELECT_LOAD (European 195) 0.46, USA 0.98 */
    {165, 71, 0, 0, 256, 30, 0, 0, 0, 0, -42.0f, 0.5f, 1.000f, -1, 19, 192, 70, 214, 426, 70, 130}, /* NO_CARD (European 200) -0.03, USA 0.24 */
    {166, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 19, 256, 202, 0, 640, 182, 224}, /* BACK (European 201) 0.40, USA 1.00 */
    {170, 73, 0, 60, 256, 15, 0, 0, 0, 0, -44.0f, 0.0f, 1.000f, -1, 20, 192, 80, 214, 426, 71, 110}, /* NO_SAVE_DATA (European 205) 0.20, USA 0.98 */
    {171, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 20, 256, 202, 0, 640, 182, 224}, /* BACK (European 206) 0.40, USA 1.00 */
    {179, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 22, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 210) 0.12, USA 0.23 */
    {180, 74, 0, 235, 128, 15, 0, 0, 0, 0, -63.0f, 0.0f, 1.000f, -1, 22, 256, 8, 0, 640, 0, 38}, /* LOADING (European 211) 0.53, USA 0.99 */
    {183, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f, 1.000f, -1, 23, 180, 202, 0, 248, 182, 224}, /* YES (European 214) 0.60, USA 0.91 */
    {184, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.5f, 1.000f, -1, 23, 364, 202, 396, 640, 182, 224}, /* NO (European 215) 0.34, USA 0.90 */
    {187, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f, 1.000f, -1, 24, 180, 202, 0, 248, 182, 224}, /* YES (European 218) 0.60, USA 0.91 */
    {188, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.5f, 1.000f, -1, 24, 364, 202, 396, 640, 182, 224}, /* NO (European 219) 0.34, USA 0.90 */
    {189, 75, 0, 200, 192, 20, 0, 0, 0, 0, -9.5f, -1.0f, 1.000f, -1, 25, 224, 130, 0, 640, 110, 170}, /* SAVE_Q (European 220) 0.75, USA 0.87 */
    {193, 71, 0, 0, 256, 30, 0, 0, 0, 0, -42.0f, 0.5f, 1.000f, -1, 27, 192, 70, 214, 426, 70, 130}, /* NO_CARD (European 224) -0.03, USA 0.24 */
    {194, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 27, 256, 202, 0, 640, 182, 224}, /* BACK (European 225) 0.40, USA 1.00 */
    {198, 76, 0, 30, 256, 30, 0, 0, 0, 0, -40.0f, 0.5f, 1.000f, -1, 28, 192, 62, 214, 426, 62, 92}, /* NO_SPACE (European 229) 0.23, USA 0.20 */
    /* row 199 (NEED_360) left out: the sheet says "(Need 400KB or more)" */
    {200, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 28, 256, 202, 0, 640, 182, 224}, /* BACK (European 231) 0.40, USA 1.00 */
    {204, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.5f, 1.000f, -1, 29, 212, 202, 229, 312, 182, 224}, /* OK (European 235) 0.17, USA 0.92 */
    {206, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 29, 396, 202, 405, 640, 182, 224}, /* BACK (European 237) 0.40, USA 1.00 */
    {208, 78, 0, 140, 192, 15, 0, 0, 384, 15, -0.5f, 1.0f, 1.000f, -1, 29, 129, 8, 0, 0, 0, 0}, /* SELECT_SAVE (European 239) 0.09, USA 0.99 */
    {209, 78, 0, 155, 192, 15, 190, 0, 384, 15, -0.5f, 1.0f, 1.000f, -1, 29, 319, 8, 0, 0, 0, 0}, /* SELECT_SAVE (European 239) 0.09, USA 0.99 */
    {211, 79, 0, 195, 256, 45, 0, 0, 0, 0, -43.0f, 0.5f, 1.000f, -1, 31, 192, 62, 214, 426, 62, 152}, /* OVERWRITE (European 242) 0.36, USA 0.85 */
    {213, 80, 0, 90, 256, 45, 0, 0, 0, 0, -1.5f, 1.5f, 1.000f, -1, 32, 192, 62, 214, 426, 62, 152}, /* NOT_FORMATTED (European 244) 0.28, USA 0.29 */
    {217, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 33, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 248) 0.12, USA 0.23 */
    {218, 81, 128, 235, 128, 15, 0, 0, 0, 0, -62.5f, 0.0f, 1.000f, -1, 33, 256, 8, 0, 640, 0, 38}, /* FORMATTING (European 249) 0.32, USA 0.99 */
    {222, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 34, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 253) 0.12, USA 0.23 */
    {223, 82, 128, 220, 128, 15, 0, 0, 0, 0, -63.0f, -0.5f, 1.000f, -1, 34, 256, 8, 0, 640, 0, 38}, /* SAVING (European 254) 0.62, USA 0.99 */
    {227, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 36, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 258) 0.12, USA 0.23 */
    {228, 38, 0, 220, 128, 15, 0, 0, 0, 0, -64.0f, 0.0f, 1.000f, -1, 36, 256, 8, 0, 640, 0, 38}, /* ACCESSING (European 259) 0.57, USA 0.99 */
    {230, 83, 0, 240, 256, 15, 0, 0, 0, 0, -2.0f, 2.0f, 1.000f, -1, 37, 192, 80, 214, 426, 71, 110}, /* FILE_SAVED (European 261) 0.66, USA 1.00 */
    {233, 84, 0, 160, 128, 20, 0, 0, 0, 0, -65.0f, 1.0f, 1.000f, -1, 38, 180, 202, 0, 307, 182, 224}, /* RESUME_GAME (European 264) 0.26, USA 0.90 */
    {234, 85, 0, 180, 128, 20, 0, 0, 0, 0, -64.5f, 1.0f, 1.000f, -1, 38, 332, 202, 346, 640, 182, 224}, /* END_GAME (European 265) 0.20, USA 0.90 */
    {238, 86, 0, 90, 256, 30, 0, 0, 0, 0, -2.0f, -0.5f, 1.000f, -1, 39, 192, 70, 214, 426, 70, 130}, /* GAME_WILL_END (European 269) 0.30, USA 0.98 */
    {239, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f, 1.000f, -1, 39, 180, 202, 0, 248, 182, 224}, /* YES (European 270) 0.60, USA 0.91 */
    {240, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.5f, 1.000f, -1, 39, 364, 202, 396, 640, 182, 224}, /* NO (European 271) 0.34, USA 0.90 */
    {244, 87, 0, 0, 256, 15, 0, 0, 0, 0, -31.0f, 1.0f, 1.000f, -1, 40, 192, 80, 214, 426, 71, 110}, /* SAVE_FAILED (European 275) 0.46, USA 0.98 */
    {245, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 40, 256, 202, 0, 640, 182, 224}, /* BACK (European 276) 0.40, USA 1.00 */
    {249, 88, 0, 135, 256, 15, 0, 0, 0, 0, -41.5f, 1.0f, 1.000f, -1, 41, 192, 80, 214, 426, 71, 110}, /* FORMAT_FAILED (European 280) 0.27, USA 1.00 */
    {250, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 41, 256, 202, 0, 640, 182, 224}, /* BACK (European 281) 0.40, USA 1.00 */
    {254, 89, 0, 180, 256, 15, 0, 0, 0, 0, -32.0f, 1.5f, 1.000f, -1, 42, 192, 80, 214, 426, 71, 110}, /* LOAD_FAILED (European 285) 0.18, USA 1.00 */
    {255, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 42, 256, 202, 0, 640, 182, 224}, /* BACK (European 286) 0.40, USA 1.00 */
    {259, 90, 0, 60, 256, 30, 0, 0, 0, 0, -42.5f, 0.5f, 1.000f, -1, 43, 192, 70, 214, 426, 70, 130}, /* NO_ACCESS (European 290) 0.17, USA 0.17 */
    {260, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 43, 256, 202, 0, 640, 182, 224}, /* BACK (European 291) 0.40, USA 1.00 */
    {263, 91, 0, 0, 128, 20, 0, 0, 0, 0, 22.0f, 0.5f, 1.000f, -1, 52, 40, 50, 0, 640, 30, 70}, /* OPTIONS (European 294) 0.53, USA 1.00 */
    {264, 92, 128, 0, 128, 20, 0, 0, 0, 0, 34.0f, 1.0f, 1.000f, -1, 52, 40, 70, 0, 640, 70, 100}, /* PAUSE_BACK (European 295) 0.40, USA 1.00 */
    {265, 93, 0, 180, 128, 20, 0, 0, 0, 0, 7.0f, 1.5f, 1.000f, -1, 52, 40, 110, 0, 640, 100, 150}, /* END_GAME (European 296) 0.30, USA 0.90 */
    {268, 94, 0, 0, 128, 20, 0, 0, 0, 0, 0.0f, 0.5f, 1.000f, -1, 54, 40, 50, 0, 256, 30, 77}, /* OPTIONS (European 299) 0.38, USA 1.00 */
    {269, 101, 20, 40, 88, 20, 0, 0, 0, 0, -3.0f, 0.0f, 1.000f, -1, 54, 276, 50, 221, 640, 30, 77}, /* SOUND (European 308) 0.48, USA (another rectangle) 1.00 */
    {272, 102, 20, 60, 88, 20, 0, 0, 0, 0, -20.5f, 0.5f, 1.000f, -1, 54, 276, 65, 275, 367, 45, 85}, /* STEREO (European 311) 0.57, USA 1.00 */
    {273, 103, 148, 60, 88, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 54, 276, 65, 292, 349, 45, 85}, /* MONO (European 312) 0.57, USA 1.00 */
    {274, 104, 20, 140, 216, 20, 0, 0, 0, 0, 35.0f, 0.0f, 1.000f, -1, 54, 212, 85, 0, 640, 85, 112}, /* VIBRATION (European 313) 0.47, USA (another rectangle) 0.98 */
    {277, 13, 0, 160, 64, 20, 0, 0, 0, 0, -33.0f, -0.5f, 1.000f, -1, 54, 288, 100, 275, 367, 93, 120}, /* ACTIVATE (European 316) 0.66, USA 0.99 */
    {278, 14, 64, 160, 64, 20, 0, 0, 0, 0, -31.5f, 4.1f, 0.547f, -1, 54, 288, 100, 275, 367, 93, 120}, /* DEACTIVATE (European 317) 0.58, USA 0.98 */
    {279, 108, 30, 20, 132, 20, 0, 0, 0, 0, -131.0f, 4.6f, 0.637f, -1, 54, 254, 120, 0, 640, 120, 140}, /* BUTTON_CONFIG (European 323) 0.42, USA 1.00 */
    {280, 109, 0, 100, 128, 20, 0, 0, 0, 0, 0.0f, 0.0f, 1.000f, -1, 54, 256, 140, 0, 640, 140, 165}, /* BRIGHTNESS (European 324) 0.65, USA 0.99 */
    {281, 68, 128, 0, 128, 20, 0, 0, 0, 0, 34.0f, 1.0f, 1.000f, -1, 54, 256, 170, 0, 640, 165, 210}, /* BACK (European 332) 0.40, USA 1.00 */
    {284, 111, 30, 20, 132, 20, 0, 0, 0, 0, -62.5f, 4.6f, 0.637f, -1, 55, 40, 50, 0, 231, 30, 78}, /* BUTTON_CONFIG (European 335) 0.27, USA 1.00 */
    {285, 112, 0, 120, 128, 20, 0, 0, 0, 0, 3.0f, -0.5f, 1.000f, -1, 55, 256, 50, 248, 380, 30, 78}, /* JUMP (European 336) 0.62, USA 0.99 */
    {286, 113, 128, 100, 128, 20, 0, 0, 0, 0, 3.0f, 0.0f, 1.000f, -1, 55, 256, 68, 0, 380, 48, 96}, /* ATTACK (European 337) 0.52, USA 1.00 */
    {287, 114, 64, 80, 192, 20, 0, 0, 0, 0, 109.0f, 1.5f, 1.000f, -1, 55, 192, 86, 0, 380, 78, 114}, /* ACTION (European 338) 0.41, USA 1.00 */
    {288, 115, 128, 120, 128, 20, 0, 0, 0, 0, 2.0f, 1.5f, 1.000f, -1, 55, 256, 104, 0, 379, 96, 132}, /* RELEASE (European 339) 0.63, USA 1.00 */
    {289, 116, 0, 140, 192, 20, 0, 0, 0, 0, -106.0f, 0.5f, 1.000f, -1, 55, 192, 122, 0, 379, 114, 156}, /* HOLD_HAND_CALL (European 340) 0.44, USA 1.00 */
    {290, 117, 128, 40, 128, 20, 0, 0, 0, 0, 45.0f, 0.5f, 1.000f, -1, 55, 256, 140, 0, 381, 132, 165}, /* ZOOM (European 341) 0.57, USA 1.00 */
    {339, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.5f, 1.000f, -1, 55, 224, 170, 0, 277, 165, 210}, /* OK (European 390) 0.17, USA 0.92 */
    {340, 118, 0, 220, 128, 20, 0, 0, 0, 0, 19.0f, 0.5f, 1.000f, -1, 55, 352, 170, 378, 640, 165, 210}, /* DEFAULT (European 391) 0.51, USA 0.98 */
    {343, 119, 0, 100, 128, 20, 0, 0, 0, 0, 0.0f, -0.5f, 1.000f, -1, 56, 40, 50, 0, 640, 30, 90}, /* BRIGHTNESS (European 394) 0.51, USA 0.99 */
    {361, 120, 0, 200, 256, 20, 0, 0, 320, 20, -32.5f, 0.5f, 1.000f, -1, 56, 160, 145, 0, 0, 0, 0}, /* ADJUST_HINT (European 413) 0.56, USA 0.99 */
    {362, 120, 0, 80, 64, 20, 256, 0, 320, 20, -32.5f, 0.5f, 1.000f, -1, 56, 416, 145, 0, 0, 0, 0}, /* ADJUST_HINT (European 413) 0.56, USA 0.99 */
    {363, 121, 128, 220, 64, 20, 0, 0, 0, 0, -17.5f, 1.5f, 1.000f, -1, 56, 60, 123, 0, 117, 106, 156}, /* DARK (European 414) 0.41, USA 1.00 */
    {364, 122, 192, 220, 64, 20, 0, 0, 0, 0, -18.0f, 1.0f, 1.000f, -1, 56, 516, 123, 517, 640, 106, 156}, /* LIGHT (European 415) 0.40, USA 0.99 */
    {365, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.5f, 1.000f, -1, 56, 232, 170, 249, 292, 165, 210}, /* OK (European 416) 0.17, USA 0.92 */
    {367, 118, 0, 220, 128, 20, 0, 0, 0, 0, 19.0f, 0.5f, 1.000f, -1, 56, 380, 170, 406, 640, 165, 210}, /* DEFAULT (European 418) 0.51, USA 0.98 */
    {372, 123, 0, 120, 256, 40, 0, 0, 0, 0, 0.0f, 1.0f, 1.000f, -1, 57, 192, 100, 0, 640, 60, 171}, /* GAME_WILL_END (European 423) 0.56, USA 0.92 */
    {373, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f, 1.000f, -1, 57, 180, 202, 0, 248, 182, 224}, /* YES (European 424) 0.60, USA 0.91 */
    {374, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.5f, 1.000f, -1, 57, 364, 202, 396, 640, 182, 224}, /* NO (European 425) 0.34, USA 0.90 */
    {377, 124, 0, 200, 256, 20, 0, 0, 0, 0, -21.0f, -1.5f, 1.000f, -1, 58, 192, 110, 0, 640, 90, 150}, /* CONTINUE_Q (European 428) 0.78, USA 0.89 */
    {378, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f, 1.000f, -1, 58, 180, 202, 0, 248, 182, 224}, /* YES (European 429) 0.60, USA 0.91 */
    {379, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.5f, 1.000f, -1, 58, 364, 202, 396, 640, 182, 224}, /* NO (European 430) 0.34, USA 0.90 */
};

/* the Japanese disc */
const UiMenuTextDiscRow ui_menu_text_rows_jpn[] = {
    {1, 7, 0, 0, 256, 30, 0, 0, 0, 0, -63.5f, -8.5f, 1.000f, -1, 1, 192, 55, 0, 640, 25, 85}, /* NO_CARD (European 38) 0.05 */
    {2, 8, 0, 60, 256, 15, 0, 0, 384, 30, -0.5f, -0.8f, 0.667f, -1, 1, 128, 85, 0, 0, 0, 0}, /* NEED_START (European 39) -0.03 */
    {3, 8, 0, 75, 128, 15, 256, 0, 384, 30, -0.5f, -0.8f, 0.667f, -1, 1, 384, 85, 0, 0, 0, 0}, /* NEED_START (European 39) -0.03 */
    {4, 8, 128, 75, 128, 15, 0, 15, 384, 30, -0.5f, -0.8f, 0.667f, -1, 1, 128, 100, 0, 0, 0, 0}, /* NEED_START (European 39) -0.03 */
    {5, 8, 0, 90, 256, 15, 128, 15, 384, 30, -0.5f, -0.8f, 0.667f, -1, 1, 256, 100, 0, 0, 0, 0}, /* NEED_START (European 39) -0.03 */
    {6, 9, 0, 30, 256, 30, 64, 0, 384, 60, -0.5f, -0.4f, 0.800f, -1, 2, 192, 55, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) -0.02 */
    {7, 9, 0, 60, 256, 15, 0, 30, 384, 60, -0.5f, -0.4f, 0.800f, -1, 2, 128, 85, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) -0.02 */
    {8, 9, 0, 75, 128, 15, 256, 30, 384, 60, -0.5f, -0.4f, 0.800f, -1, 2, 384, 85, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) -0.02 */
    {9, 9, 128, 75, 128, 15, 0, 45, 384, 60, -0.5f, -0.4f, 0.800f, -1, 2, 128, 100, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) -0.02 */
    {10, 9, 0, 90, 256, 15, 128, 45, 384, 60, -0.5f, -0.4f, 0.800f, -1, 2, 256, 100, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) -0.02 */
    {11, 10, 128, 105, 128, 15, 0, 0, 0, 0, 33.5f, -1.5f, 1.000f, -1, 3, 256, 140, 0, 640, 125, 160}, /* YES (European 41) 0.12 */
    {12, 11, 0, 105, 128, 15, 0, 0, 0, 0, 34.5f, -1.5f, 1.000f, -1, 3, 256, 165, 0, 640, 160, 195}, /* NO (European 42) 0.10 */
    {13, 12, 0, 140, 160, 20, 0, 0, 0, 0, 17.0f, 0.0f, 1.000f, -1, 6, 240, 127, 0, 640, 107, 151}, /* VIBRATION (European 43) 0.51 */
    {14, 13, 0, 160, 64, 19, 0, 0, 0, 0, -31.5f, 0.5f, 1.000f, -1, 6, 288, 155, 0, 640, 151, 174}, /* ACTIVATE (European 44) 0.42 */
    {15, 14, 64, 160, 64, 19, 0, 0, 0, 0, -31.5f, 4.6f, 0.547f, -1, 6, 288, 175, 0, 640, 175, 213}, /* DEACTIVATE (European 45) 0.27 */
    {20, 15, 128, 120, 128, 20, 0, 0, 0, 0, 1.5f, 1.5f, 1.000f, -1, 9, 256, 135, 0, 640, 115, 160}, /* CONTINUE (European 49) 0.48 */
    {21, 16, 0, 120, 128, 20, 0, 0, 0, 0, -24.5f, 1.0f, 1.000f, -1, 9, 256, 165, 0, 640, 160, 205}, /* NEW_GAME (European 50) 0.65 */
    {22, 16, 0, 120, 128, 20, 0, 0, 0, 0, -24.5f, 1.0f, 1.000f, -1, 10, 256, 165, 0, 640, 145, 205}, /* NEW_GAME (European 51) 0.65 */
    {23, 17, 208, 110, 16, 15, 0, 0, 0, 0, -1.5f, -0.5f, 1.000f, -1, 11, 232, 70, 0, 0, 0, 0}, /* DIGIT_1 (European 52) 0.63 */
    {24, 18, 208, 125, 16, 15, 0, 0, 0, 0, -1.5f, 0.0f, 1.000f, -1, 11, 272, 70, 0, 0, 0, 0}, /* DIGIT_2 (European 53) 0.65 */
    {25, 19, 208, 140, 16, 15, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 11, 312, 70, 0, 0, 0, 0}, /* DIGIT_3 (European 54) 0.49 */
    {26, 20, 208, 155, 16, 15, 0, 0, 0, 0, -1.5f, -0.5f, 1.000f, -1, 11, 352, 70, 0, 0, 0, 0}, /* DIGIT_4 (European 55) 0.55 */
    {27, 21, 208, 170, 16, 15, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 11, 392, 70, 0, 0, 0, 0}, /* DIGIT_5 (European 56) 0.67 */
    {28, 22, 208, 185, 16, 15, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 11, 232, 90, 0, 0, 0, 0}, /* DIGIT_6 (European 57) 0.67 */
    {29, 23, 240, 110, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f, 1.000f, -1, 11, 272, 90, 0, 0, 0, 0}, /* DIGIT_7 (European 58) 0.44 */
    {30, 24, 240, 125, 16, 15, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 11, 312, 90, 0, 0, 0, 0}, /* DIGIT_8 (European 59) 0.60 */
    {31, 25, 240, 140, 16, 15, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 11, 352, 90, 0, 0, 0, 0}, /* DIGIT_9 (European 60) 0.54 */
    {32, 26, 224, 170, 27, 15, 0, 0, 0, 0, -1.5f, -0.5f, 1.000f, -1, 11, 388, 90, 0, 0, 0, 0}, /* DIGIT_10 (European 61) 0.35 */
    {33, 27, 192, 110, 16, 15, 0, 0, 0, 0, -1.5f, 0.0f, 1.000f, -1, 11, 232, 70, 0, 0, 0, 0}, /* DIGIT_1 (European 62) 0.67 */
    {34, 28, 192, 125, 16, 15, 0, 0, 0, 0, -1.5f, 0.5f, 1.000f, -1, 11, 272, 70, 0, 0, 0, 0}, /* DIGIT_2 (European 63) 0.67 */
    {35, 29, 192, 140, 16, 15, 0, 0, 0, 0, -3.0f, -0.5f, 1.000f, -1, 11, 312, 70, 0, 0, 0, 0}, /* DIGIT_3 (European 64) 0.57 */
    {36, 30, 192, 155, 16, 15, 0, 0, 0, 0, -2.5f, 0.0f, 1.000f, -1, 11, 352, 70, 0, 0, 0, 0}, /* DIGIT_4 (European 65) 0.70 */
    {37, 31, 192, 170, 16, 15, 0, 0, 0, 0, -2.0f, 0.0f, 1.000f, -1, 11, 392, 70, 0, 0, 0, 0}, /* DIGIT_5 (European 66) 0.66 */
    {38, 32, 192, 185, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 232, 90, 0, 0, 0, 0}, /* DIGIT_6 (European 67) 0.64 */
    {39, 33, 224, 110, 16, 15, 0, 0, 0, 0, -3.0f, 0.5f, 1.000f, -1, 11, 272, 90, 0, 0, 0, 0}, /* DIGIT_7 (European 68) 0.18 */
    {40, 34, 224, 125, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 312, 90, 0, 0, 0, 0}, /* DIGIT_8 (European 69) 0.67 */
    {41, 35, 224, 140, 16, 15, 0, 0, 0, 0, -2.5f, 0.0f, 1.000f, -1, 11, 352, 90, 0, 0, 0, 0}, /* DIGIT_9 (European 70) 0.62 */
    {42, 36, 224, 155, 27, 15, 0, 0, 0, 0, -3.0f, -0.5f, 1.000f, -1, 11, 388, 90, 0, 0, 0, 0}, /* DIGIT_10 (European 71) 0.42 */
    {43, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.0f, 0.0f, 1.000f, -1, 11, 192, 62, 0, 640, 43, 152}, /* DO_NOT_REMOVE (European 72) 0.05 */
    {44, 38, 0, 220, 128, 15, 0, 0, 0, 0, -63.5f, -0.5f, 1.000f, -1, 11, 256, 8, 0, 640, 0, 38}, /* ACCESSING (European 73) 0.04 */
    {45, 39, 129, 180, 11, 13, 0, 0, 0, 0, -5.0f, -3.0f, 1.000f, -1, 12, 312, 150, 0, 0, 0, 0}, /* COLON (European 74) 0.51 */
    {46, 39, 129, 180, 11, 13, 0, 0, 0, 0, -5.0f, -3.0f, 1.000f, -1, 12, 360, 150, 0, 0, 0, 0}, /* COLON (European 75) 0.51 */
    {47, 40, 0, 180, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 76) 0.65 */
    {48, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -2.5f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 77) 0.52 */
    {49, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 78) 0.49 */
    {50, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -2.5f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 79) 0.37 */
    {51, 44, 51, 180, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 80) 0.51 */
    {52, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 81) 0.75 */
    {53, 46, 77, 180, 12, 13, 0, 0, 0, 0, -3.5f, -2.5f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 82) 0.44 */
    {54, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 83) 0.56 */
    {55, 48, 102, 180, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 84) 0.49 */
    {56, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 85) 0.69 */
    {57, 40, 0, 180, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 86) 0.65 */
    {58, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -2.5f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 87) 0.52 */
    {59, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 88) 0.49 */
    {60, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -2.5f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 89) 0.37 */
    {61, 44, 51, 180, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 90) 0.51 */
    {62, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 91) 0.75 */
    {63, 46, 77, 180, 12, 13, 0, 0, 0, 0, -3.5f, -2.5f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 92) 0.44 */
    {64, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 93) 0.56 */
    {65, 48, 102, 180, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 94) 0.49 */
    {66, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 95) 0.69 */
    {67, 40, 0, 180, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 96) 0.65 */
    {68, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -2.5f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 97) 0.52 */
    {69, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 98) 0.49 */
    {70, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -2.5f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 99) 0.37 */
    {71, 44, 51, 180, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 100) 0.51 */
    {72, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 101) 0.75 */
    {73, 46, 77, 180, 12, 13, 0, 0, 0, 0, -3.5f, -2.5f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 102) 0.44 */
    {74, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 103) 0.56 */
    {75, 48, 102, 180, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 104) 0.49 */
    {76, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 105) 0.69 */
    {77, 40, 0, 180, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 106) 0.65 */
    {78, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -2.5f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 107) 0.52 */
    {79, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 108) 0.49 */
    {80, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -2.5f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 109) 0.37 */
    {81, 44, 51, 180, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 110) 0.51 */
    {82, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 111) 0.75 */
    {83, 46, 77, 180, 12, 13, 0, 0, 0, 0, -3.5f, -2.5f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 112) 0.44 */
    {84, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 113) 0.56 */
    {85, 48, 102, 180, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 114) 0.49 */
    {86, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 115) 0.69 */
    {87, 40, 0, 180, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 116) 0.65 */
    {88, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -2.5f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 117) 0.52 */
    {89, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 118) 0.49 */
    {90, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -2.5f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 119) 0.37 */
    {91, 44, 51, 180, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 120) 0.51 */
    {92, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 121) 0.75 */
    {93, 46, 77, 180, 12, 13, 0, 0, 0, 0, -3.5f, -2.5f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 122) 0.44 */
    {94, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 123) 0.56 */
    {95, 48, 102, 180, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 124) 0.49 */
    {96, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 125) 0.69 */
    {97, 40, 0, 180, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 126) 0.65 */
    {98, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -2.5f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 127) 0.52 */
    {99, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 128) 0.49 */
    {100, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -2.5f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 129) 0.37 */
    {101, 44, 51, 180, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 130) 0.51 */
    {102, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 131) 0.75 */
    {103, 46, 77, 180, 12, 13, 0, 0, 0, 0, -3.5f, -2.5f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 132) 0.44 */
    {104, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 133) 0.56 */
    {105, 48, 102, 180, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 134) 0.49 */
    {106, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 135) 0.69 */
    {111, 50, 128, 15, 128, 15, 0, 0, 0, 0, -84.0f, 0.0f, 1.000f, 0, 12, 280, 124, 282, 411, 120, 141}, /* LOC_OLD_BRIDGE (European 140) 0.02 */
    {113, 51, 128, 30, 128, 15, 0, 0, 0, 0, -85.0f, 0.5f, 1.000f, 0, 12, 280, 124, 283, 411, 120, 141}, /* LOC_TROLLEY_A (European 142) -0.11 */
    {116, 52, 128, 60, 128, 15, 0, 0, 0, 0, -104.0f, 1.5f, 1.000f, 0, 12, 280, 124, 282, 411, 120, 141}, /* LOC_MAIN_GATE (European 145) -0.02 */
    {117, 52, 128, 60, 128, 15, 0, 0, 0, 0, -104.0f, 1.5f, 1.000f, 0, 12, 280, 124, 282, 411, 120, 141}, /* LOC_MAIN_GATE (European 146) -0.02 */
    {118, 53, 0, 75, 128, 15, 0, 0, 0, 0, -83.0f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 411, 120, 141}, /* LOC_GRAVEYARD (European 147) 0.08 */
    {120, 54, 0, 90, 128, 15, 0, 0, 0, 0, -98.1f, 1.5f, 1.000f, 0, 12, 280, 124, 282, 411, 120, 141}, /* LOC_WINDMILL (European 149) 0.08 */
    {122, 55, 0, 105, 128, 15, 0, 0, 0, 0, -102.9f, 1.5f, 1.000f, 0, 12, 280, 124, 283, 411, 120, 141}, /* LOC_STONE_PILLAR (European 151) 0.07 */
    {124, 56, 0, 120, 128, 15, 0, 0, 0, 0, -81.9f, 2.0f, 1.000f, 0, 12, 280, 124, 283, 411, 120, 141}, /* LOC_EAST_ARENA (European 153) 0.07 */
    {126, 57, 0, 135, 128, 15, 0, 0, 0, 0, -82.0f, 1.5f, 1.000f, 0, 12, 280, 124, 283, 411, 120, 141}, /* LOC_EAST_REFLECTOR (European 155) 0.09 */
    {127, 58, 128, 135, 128, 15, 0, 0, 0, 0, -84.0f, 1.5f, 1.000f, 0, 12, 280, 124, 283, 411, 120, 141}, /* LOC_WATERFALL (European 156) 0.07 */
    {130, 59, 0, 165, 128, 15, 0, 0, 0, 0, -81.9f, 1.5f, 1.000f, 0, 12, 280, 124, 284, 411, 120, 141}, /* LOC_GONDOLA (European 159) -0.01 */
    {131, 60, 128, 165, 128, 15, 0, 0, 0, 0, -81.8f, 1.5f, 1.000f, 0, 12, 280, 124, 284, 411, 120, 141}, /* LOC_WATER_TOWER (European 160) 0.03 */
    {134, 61, 0, 195, 128, 15, 0, 0, 0, 0, -125.1f, 1.5f, 1.000f, 0, 12, 280, 124, 283, 411, 120, 141}, /* LOC_WEST_IDOL_STAIRS (European 163) 0.02 */
    {144, 62, 0, 30, 128, 15, 0, 0, 0, 0, -85.0f, 0.5f, 1.000f, 0, 12, 280, 124, 283, 411, 120, 141}, /* LOC_TROLLEY_B (European 173) 0.02 */
    {145, 63, 0, 45, 128, 15, 0, 0, 0, 0, -81.9f, 1.0f, 1.000f, 0, 12, 280, 124, 283, 411, 120, 141}, /* LOC_CRANE (European 174) 0.14 */
    {146, 64, 128, 240, 128, 15, 0, 0, 0, 0, -81.9f, 0.5f, 1.000f, 0, 12, 280, 124, 284, 411, 120, 141}, /* LOC_SANDY_BEACH (European 175) 0.03 */
    {152, 67, 192, 140, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 14, 212, 202, 221, 314, 182, 224}, /* OK (European 181) 0.05 */
    {154, 68, 160, 0, 64, 20, 0, 0, 0, 0, -2.0f, 1.0f, 1.000f, -1, 14, 396, 202, 401, 640, 182, 224}, /* BACK (European 183) 0.25 */
    {156, 69, 0, 110, 192, 15, 0, 0, 384, 15, 1.0f, -12.5f, 1.000f, -1, 14, 128, 8, 0, 0, 0, 0}, /* SELECT_SLOT (European 185) -0.03 */
    {157, 69, 0, 125, 192, 15, 192, 0, 384, 15, 1.0f, -12.5f, 1.000f, -1, 14, 320, 8, 0, 0, 0, 0}, /* SELECT_SLOT (European 185) -0.03 */
    {158, 65, 10, 75, 108, 15, 0, 0, 0, 0, -94.5f, 3.6f, 0.600f, -1, 14, 202, 80, 214, 311, 71, 110}, /* SLOT_1 (European 186) -0.03 */
    {159, 66, 138, 75, 108, 15, 0, 0, 0, 0, -96.0f, 3.7f, 0.590f, -1, 14, 330, 80, 328, 426, 71, 110}, /* SLOT_2 (European 187) 0.03 */
    {163, 67, 192, 140, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 16, 212, 202, 221, 314, 182, 224}, /* OK (European 191) 0.05 */
    {165, 68, 160, 0, 64, 20, 0, 0, 0, 0, -2.0f, 1.0f, 1.000f, -1, 16, 396, 202, 401, 640, 182, 224}, /* BACK (European 193) 0.25 */
    {167, 70, 0, 170, 192, 15, 0, 0, 384, 15, -0.5f, 2.5f, 1.000f, -1, 16, 129, 8, 0, 0, 0, 0}, /* SELECT_LOAD (European 195) -0.02 */
    {168, 70, 0, 185, 192, 15, 190, 0, 384, 15, -0.5f, 2.5f, 1.000f, -1, 16, 319, 8, 0, 0, 0, 0}, /* SELECT_LOAD (European 195) -0.02 */
    {172, 71, 0, 0, 256, 30, 0, 0, 0, 0, -41.5f, 1.0f, 1.000f, -1, 19, 192, 70, 214, 426, 70, 130}, /* NO_CARD (European 200) 0.02 */
    {173, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 19, 256, 202, 0, 640, 182, 224}, /* BACK (European 201) 0.25 */
    {177, 73, 0, 60, 256, 15, 0, 0, 0, 0, -42.0f, 1.0f, 1.000f, -1, 20, 192, 80, 214, 426, 71, 110}, /* NO_SAVE_DATA (European 205) 0.04 */
    {178, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 20, 256, 202, 0, 640, 182, 224}, /* BACK (European 206) 0.25 */
    {186, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.0f, 0.0f, 1.000f, -1, 22, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 210) 0.05 */
    {187, 74, 0, 235, 128, 15, 0, 0, 0, 0, -62.5f, -0.5f, 1.000f, -1, 22, 256, 8, 0, 640, 0, 38}, /* LOADING (European 211) 0.10 */
    {190, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.5f, 2.0f, 1.000f, -1, 23, 180, 202, 0, 249, 182, 224}, /* YES (European 214) 0.26 */
    {191, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 1.0f, 1.000f, -1, 23, 364, 202, 383, 640, 182, 224}, /* NO (European 215) 0.22 */
    {194, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.5f, 2.0f, 1.000f, -1, 24, 180, 202, 0, 249, 182, 224}, /* YES (European 218) 0.26 */
    {195, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 1.0f, 1.000f, -1, 24, 364, 202, 383, 640, 182, 224}, /* NO (European 219) 0.22 */
    {196, 75, 0, 200, 192, 20, 0, 0, 0, 0, -7.5f, -1.5f, 1.000f, -1, 25, 224, 130, 0, 640, 110, 170}, /* SAVE_Q (European 220) 0.52 */
    {201, 71, 0, 0, 256, 30, 0, 0, 0, 0, -41.5f, 1.0f, 1.000f, -1, 28, 192, 70, 214, 426, 70, 130}, /* NO_CARD (European 224) 0.02 */
    {202, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 28, 256, 202, 0, 640, 182, 224}, /* BACK (European 225) 0.25 */
    {206, 76, 0, 30, 256, 30, 0, 0, 0, 0, -41.5f, 0.0f, 1.000f, -1, 29, 192, 62, 214, 426, 62, 92}, /* NO_SPACE (European 229) 0.07 */
    {207, 77, 0, 220, 256, 15, 0, 0, 0, 0, -42.0f, -0.5f, 1.000f, -1, 29, 192, 92, 214, 426, 92, 122}, /* NEED_360 (European 230) 0.11 */
    {208, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 29, 256, 202, 0, 640, 182, 224}, /* BACK (European 231) 0.25 */
    {212, 67, 192, 140, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 30, 212, 202, 221, 314, 182, 224}, /* OK (European 235) 0.05 */
    {214, 68, 160, 0, 64, 20, 0, 0, 0, 0, -2.0f, 1.0f, 1.000f, -1, 30, 396, 202, 401, 640, 182, 224}, /* BACK (European 237) 0.25 */
    {216, 78, 0, 140, 192, 15, 0, 0, 384, 15, 0.0f, 2.5f, 1.000f, -1, 30, 129, 8, 0, 0, 0, 0}, /* SELECT_SAVE (European 239) 0.05 */
    {217, 78, 0, 155, 192, 15, 190, 0, 384, 15, 0.0f, 2.5f, 1.000f, -1, 30, 319, 8, 0, 0, 0, 0}, /* SELECT_SAVE (European 239) 0.05 */
    {219, 79, 0, 195, 256, 45, 0, 0, 0, 0, -41.5f, 0.5f, 1.000f, -1, 32, 192, 62, 214, 426, 62, 152}, /* OVERWRITE (European 242) 0.10 */
    {221, 80, 0, 90, 256, 45, 0, 0, 0, 0, 0.5f, 1.5f, 1.000f, -1, 33, 192, 62, 214, 426, 62, 152}, /* NOT_FORMATTED (European 244) 0.06 */
    {225, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.0f, 0.0f, 1.000f, -1, 34, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 248) 0.05 */
    {226, 81, 128, 235, 128, 15, 0, 0, 0, 0, -64.0f, 0.0f, 1.000f, -1, 34, 256, 8, 0, 640, 0, 38}, /* FORMATTING (European 249) 0.03 */
    {230, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.0f, 0.0f, 1.000f, -1, 35, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 253) 0.05 */
    {231, 82, 128, 220, 128, 15, 0, 0, 0, 0, -63.0f, -0.5f, 1.000f, -1, 35, 256, 8, 0, 640, 0, 38}, /* SAVING (European 254) 0.04 */
    {235, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.0f, 0.0f, 1.000f, -1, 37, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 258) 0.05 */
    {236, 38, 0, 220, 128, 15, 0, 0, 0, 0, -63.5f, -0.5f, 1.000f, -1, 37, 256, 8, 0, 640, 0, 38}, /* ACCESSING (European 259) 0.04 */
    {238, 83, 0, 240, 256, 15, 0, 0, 0, 0, -0.5f, 1.5f, 1.000f, -1, 38, 192, 80, 214, 426, 71, 110}, /* FILE_SAVED (European 261) -0.03 */
    {241, 84, 0, 160, 128, 20, 0, 0, 0, 0, -64.0f, 0.0f, 1.000f, -1, 39, 180, 202, 0, 297, 182, 224}, /* RESUME_GAME (European 264) 0.22 */
    {242, 85, 0, 180, 128, 20, 0, 0, 0, 0, -64.0f, 1.0f, 1.000f, -1, 39, 332, 202, 350, 640, 182, 224}, /* END_GAME (European 265) -0.05 */
    {246, 86, 0, 90, 256, 30, 0, 0, 0, 0, 0.0f, -0.5f, 1.000f, -1, 40, 192, 70, 214, 426, 70, 130}, /* GAME_WILL_END (European 269) 0.10 */
    {247, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.5f, 2.0f, 1.000f, -1, 40, 180, 202, 0, 249, 182, 224}, /* YES (European 270) 0.26 */
    {248, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 1.0f, 1.000f, -1, 40, 364, 202, 383, 640, 182, 224}, /* NO (European 271) 0.22 */
    {252, 87, 0, 0, 256, 15, 0, 0, 0, 0, -31.0f, 1.0f, 1.000f, -1, 41, 192, 80, 214, 426, 71, 110}, /* SAVE_FAILED (European 275) -0.03 */
    {253, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 41, 256, 202, 0, 640, 182, 224}, /* BACK (European 276) 0.25 */
    {257, 88, 0, 135, 256, 15, 0, 0, 0, 0, -41.0f, 1.0f, 1.000f, -1, 42, 192, 80, 214, 426, 71, 110}, /* FORMAT_FAILED (European 280) -0.03 */
    {258, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 42, 256, 202, 0, 640, 182, 224}, /* BACK (European 281) 0.25 */
    {262, 89, 0, 105, 256, 15, 0, 0, 0, 0, -31.0f, 1.0f, 1.000f, -1, 43, 192, 80, 214, 426, 71, 110}, /* LOAD_FAILED (European 285) 0.05 */
    {263, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 43, 256, 202, 0, 640, 182, 224}, /* BACK (European 286) 0.25 */
    {267, 90, 0, 60, 256, 30, 0, 0, 0, 0, -42.0f, 0.5f, 1.000f, -1, 44, 192, 70, 214, 426, 70, 130}, /* NO_ACCESS (European 290) -0.03 */
    {268, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 44, 256, 202, 0, 640, 182, 224}, /* BACK (European 291) 0.25 */
    {271, 91, 0, 0, 128, 20, 0, 0, 0, 0, 8.0f, 0.0f, 1.000f, -1, 53, 40, 40, 0, 640, 20, 60}, /* OPTIONS (European 294) 0.33 */
    {272, 92, 128, 0, 128, 20, 0, 0, 0, 0, 29.0f, 1.0f, 1.000f, -1, 53, 40, 60, 0, 640, 60, 95}, /* PAUSE_BACK (European 295) 0.25 */
    {273, 93, 0, 180, 128, 20, 0, 0, 0, 0, 11.0f, 1.5f, 1.000f, -1, 53, 40, 110, 0, 640, 95, 150}, /* END_GAME (European 296) 0.05 */
    {276, 94, 0, 0, 128, 20, 0, 0, 0, 0, 0.0f, 0.0f, 1.000f, -1, 55, 40, 40, 0, 199, 20, 62}, /* OPTIONS (European 299) 0.21 */
    {277, 95, 0, 208, 128, 20, 0, 0, 0, 0, -63.0f, 0.0f, 1.000f, -1, 55, 256, 45, 215, 377, 25, 65}, /* FILM_EFFECT (European 300) -0.04 */
    {280, 96, 0, 235, 32, 20, 0, 0, 0, 0, -4.0f, 0.0f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_0 (European 303) 0.88 */
    {281, 97, 32, 235, 32, 20, 0, 0, 0, 0, -4.0f, 0.0f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_1 (European 304) 0.75 */
    {282, 98, 64, 235, 32, 20, 0, 0, 0, 0, -3.5f, 0.0f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_2 (European 305) 0.85 */
    {283, 99, 96, 235, 32, 20, 0, 0, 0, 0, -4.5f, 0.0f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_3 (European 306) 0.81 */
    {284, 100, 128, 235, 32, 20, 0, 0, 0, 0, -3.5f, 0.0f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_4 (European 307) 0.82 */
    {285, 101, 0, 40, 128, 20, 0, 0, 0, 0, 43.0f, 0.5f, 1.000f, -1, 55, 256, 65, 0, 378, 65, 85}, /* SOUND (European 308) 0.07 */
    {288, 102, 16, 60, 96, 20, 0, 0, 0, 0, -15.5f, 1.0f, 1.000f, -1, 55, 404, 65, 403, 501, 65, 85}, /* STEREO (European 311) 0.27 */
    {289, 103, 144, 60, 96, 20, 0, 0, 0, 0, 4.5f, 1.0f, 1.000f, -1, 55, 404, 65, 415, 490, 65, 85}, /* MONO (European 312) 0.20 */
    {290, 104, 0, 140, 160, 20, 0, 0, 0, 0, 33.0f, 0.0f, 1.000f, -1, 55, 224, 85, 0, 378, 85, 105}, /* VIBRATION (European 313) 0.15 */
    {293, 13, 0, 160, 64, 19, 0, 0, 0, 0, -31.5f, 0.5f, 1.000f, -1, 55, 419, 85, 403, 501, 85, 104}, /* ACTIVATE (European 316) 0.42 */
    {294, 14, 64, 160, 64, 19, 0, 0, 0, 0, -31.5f, 4.6f, 0.547f, -1, 55, 420, 85, 403, 501, 85, 104}, /* DEACTIVATE (European 317) 0.27 */
    {295, 105, 128, 208, 128, 20, 0, 0, 0, 0, -63.0f, -1.0f, 1.000f, -1, 55, 256, 105, 0, 378, 105, 125}, /* HOLD_TYPE (European 318) 0.32 */
    {298, 106, 160, 235, 32, 20, 0, 0, 0, 0, -4.5f, 0.5f, 1.000f, -1, 55, 436, 105, 0, 0, 0, 0}, /* VAL_A (European 321) 0.89 */
    {299, 107, 192, 235, 32, 20, 0, 0, 0, 0, -4.0f, 0.5f, 1.000f, -1, 55, 436, 105, 0, 0, 0, 0}, /* VAL_B (European 322) 0.83 */
    {300, 108, 30, 20, 132, 20, 0, 0, 0, 0, -119.0f, 3.6f, 0.637f, -1, 55, 254, 125, 0, 640, 125, 145}, /* BUTTON_CONFIG (European 323) 0.34 */
    {301, 109, 0, 100, 128, 20, 0, 0, 0, 0, 4.0f, 0.5f, 1.000f, -1, 55, 256, 145, 0, 640, 145, 165}, /* BRIGHTNESS (European 324) 0.38 */
    {302, 110, 128, 230, 128, 20, 0, 0, 0, 0, 1.0f, -1.5f, 1.000f, -1, 55, 256, 165, 0, 378, 165, 193}, /* PLAYERS (European 325) 0.26 */
    {305, 125, 0, 230, 64, 20, 0, 0, 0, 0, 12.5f, -0.5f, 1.000f, -1, 55, 420, 165, 0, 0, 0, 0}, /* PLAYERS_1 (European 328) 0.53 */
    {306, 126, 64, 230, 64, 20, 0, 0, 0, 0, 13.5f, 0.5f, 1.000f, -1, 55, 420, 165, 0, 0, 0, 0}, /* PLAYERS_2 (European 329) 0.51 */
    {309, 68, 160, 0, 64, 20, 0, 0, 0, 0, -2.0f, 1.0f, 1.000f, -1, 55, 304, 202, 309, 640, 194, 224}, /* BACK (European 332) 0.25 */
    {312, 111, 30, 20, 132, 20, 0, 0, 0, 0, -60.0f, 3.6f, 0.637f, -1, 56, 40, 40, 0, 225, 20, 64}, /* BUTTON_CONFIG (European 335) 0.22 */
    {313, 112, 0, 120, 128, 20, 0, 0, 0, 0, 3.0f, -1.0f, 1.000f, -1, 56, 256, 50, 242, 380, 30, 78}, /* JUMP (European 336) 0.39 */
    {314, 113, 128, 100, 128, 20, 0, 0, 0, 0, 3.0f, 1.0f, 1.000f, -1, 56, 256, 68, 0, 380, 64, 96}, /* ATTACK (European 337) 0.09 */
    {315, 114, 128, 80, 128, 20, 0, 0, 0, 0, 45.0f, 1.0f, 1.000f, -1, 56, 256, 86, 0, 380, 78, 114}, /* ACTION (European 338) 0.29 */
    {316, 115, 128, 120, 128, 20, 0, 0, 0, 0, 2.0f, 1.5f, 1.000f, -1, 56, 256, 104, 0, 379, 96, 132}, /* RELEASE (European 339) 0.13 */
    {317, 116, 0, 140, 192, 20, 0, 0, 0, 0, -105.0f, 1.0f, 1.000f, -1, 56, 192, 122, 0, 380, 114, 156}, /* HOLD_HAND_CALL (European 340) 0.27 */
    {318, 117, 128, 40, 128, 20, 0, 0, 0, 0, 44.0f, 1.0f, 1.000f, -1, 56, 256, 140, 0, 380, 132, 165}, /* ZOOM (European 341) 0.28 */
    {367, 67, 192, 140, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 56, 224, 170, 0, 280, 165, 210}, /* OK (European 390) 0.05 */
    {368, 118, 0, 220, 96, 20, 0, 0, 0, 0, 7.5f, 1.5f, 1.000f, -1, 56, 352, 170, 367, 640, 165, 210}, /* DEFAULT (European 391) 0.21 */
    {371, 119, 0, 100, 128, 20, 0, 0, 0, 0, 11.0f, 0.0f, 1.000f, -1, 57, 40, 40, 0, 640, 20, 80}, /* BRIGHTNESS (European 394) 0.27 */
    {389, 120, 0, 200, 256, 20, 0, 0, 320, 20, -32.5f, 0.0f, 1.000f, -1, 57, 160, 145, 0, 0, 0, 0}, /* ADJUST_HINT (European 413) 0.45 */
    {390, 120, 0, 80, 64, 20, 256, 0, 320, 20, -32.5f, 0.0f, 1.000f, -1, 57, 416, 145, 0, 0, 0, 0}, /* ADJUST_HINT (European 413) 0.45 */
    {391, 121, 128, 220, 64, 20, 0, 0, 0, 0, -16.0f, 1.5f, 1.000f, -1, 57, 60, 123, 0, 116, 106, 163}, /* DARK (European 414) 0.03 */
    {392, 122, 192, 220, 64, 20, 0, 0, 0, 0, -17.5f, -0.5f, 1.000f, -1, 57, 516, 123, 521, 640, 106, 163}, /* LIGHT (European 415) 0.25 */
    {393, 67, 192, 140, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 57, 232, 202, 241, 294, 182, 224}, /* OK (European 416) 0.05 */
    {395, 118, 0, 220, 128, 20, 0, 0, 0, 0, 1.0f, 1.5f, 1.000f, -1, 57, 380, 202, 388, 640, 182, 224}, /* DEFAULT (European 418) 0.21 */
    {400, 123, 0, 120, 256, 40, 0, 0, 0, 0, 1.0f, 1.5f, 1.000f, -1, 58, 192, 100, 0, 640, 60, 171}, /* GAME_WILL_END (European 423) 0.39 */
    {401, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.5f, 2.0f, 1.000f, -1, 58, 180, 202, 0, 249, 182, 224}, /* YES (European 424) 0.26 */
    {402, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 1.0f, 1.000f, -1, 58, 364, 202, 383, 640, 182, 224}, /* NO (European 425) 0.22 */
    {405, 124, 0, 200, 256, 20, 0, 0, 0, 0, -20.5f, -1.0f, 1.000f, -1, 59, 192, 110, 0, 640, 90, 150}, /* CONTINUE_Q (European 428) 0.47 */
    {406, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.5f, 2.0f, 1.000f, -1, 59, 180, 202, 0, 249, 182, 224}, /* YES (European 429) 0.26 */
    {407, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 1.0f, 1.000f, -1, 59, 364, 202, 383, 640, 182, 224}, /* NO (European 430) 0.22 */
};

/* the Korean disc (SCPS-56001) */
const UiMenuTextDiscRow ui_menu_text_rows_kor[] = {
    {1, 7, 0, 0, 256, 30, 0, 0, 0, 0, -63.5f, -8.0f, 1.000f, -1, 1, 192, 55, 0, 640, 25, 85}, /* NO_CARD (European 38) 0.03 */
    {2, 8, 0, 60, 256, 45, 0, 0, 0, 0, -63.5f, 0.0f, 1.000f, -1, 1, 192, 85, 0, 640, 85, 175}, /* NEED_START (European 39) 0.06 */
    {3, 9, 0, 30, 256, 30, 0, 0, 256, 75, -64.0f, 0.0f, 1.000f, -1, 2, 192, 55, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) 0.08 */
    {4, 9, 0, 60, 256, 45, 0, 30, 256, 75, -64.0f, 0.0f, 1.000f, -1, 2, 192, 85, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) 0.08 */
    {5, 10, 128, 105, 128, 15, 0, 0, 0, 0, 33.5f, -1.5f, 1.000f, -1, 3, 256, 140, 0, 640, 125, 160}, /* YES (European 41) 0.06 */
    {6, 11, 0, 105, 128, 15, 0, 0, 0, 0, 34.5f, -1.0f, 1.000f, -1, 3, 256, 165, 0, 640, 160, 195}, /* NO (European 42) 0.03 */
    {7, 12, 0, 140, 160, 20, 0, 0, 0, 0, 16.0f, 0.5f, 1.000f, -1, 6, 240, 127, 0, 640, 107, 151}, /* VIBRATION (European 43) 0.45 */
    {8, 13, 0, 160, 64, 19, 0, 0, 0, 0, -32.0f, 0.5f, 1.000f, -1, 6, 288, 155, 0, 640, 151, 174}, /* ACTIVATE (European 44) 0.53 */
    {9, 14, 64, 160, 64, 19, 0, 0, 0, 0, -30.0f, 5.1f, 0.547f, -1, 6, 288, 175, 0, 640, 175, 213}, /* DEACTIVATE (European 45) 0.47 */
    {14, 15, 128, 120, 128, 20, 0, 0, 0, 0, 1.0f, 1.0f, 1.000f, -1, 9, 256, 135, 0, 640, 115, 160}, /* CONTINUE (European 49) 0.48 */
    {15, 16, 0, 120, 128, 20, 0, 0, 0, 0, -24.0f, 0.5f, 1.000f, -1, 9, 256, 165, 0, 640, 160, 205}, /* NEW_GAME (European 50) 0.42 */
    {16, 16, 0, 120, 128, 20, 0, 0, 0, 0, -24.0f, 0.5f, 1.000f, -1, 10, 256, 165, 0, 640, 145, 205}, /* NEW_GAME (European 51) 0.42 */
    {17, 17, 208, 110, 16, 15, 0, 0, 0, 0, -1.5f, -0.5f, 1.000f, -1, 11, 232, 70, 0, 0, 0, 0}, /* DIGIT_1 (European 52) 0.62 */
    {18, 18, 208, 125, 16, 15, 0, 0, 0, 0, -1.5f, 0.0f, 1.000f, -1, 11, 272, 70, 0, 0, 0, 0}, /* DIGIT_2 (European 53) 0.65 */
    {19, 19, 208, 140, 16, 15, 0, 0, 0, 0, -3.0f, -1.0f, 1.000f, -1, 11, 312, 70, 0, 0, 0, 0}, /* DIGIT_3 (European 54) 0.48 */
    {20, 20, 208, 155, 16, 15, 0, 0, 0, 0, -1.5f, -0.5f, 1.000f, -1, 11, 352, 70, 0, 0, 0, 0}, /* DIGIT_4 (European 55) 0.55 */
    {21, 21, 208, 170, 16, 15, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 11, 392, 70, 0, 0, 0, 0}, /* DIGIT_5 (European 56) 0.68 */
    {22, 22, 208, 185, 16, 15, 0, 0, 0, 0, -2.5f, -1.0f, 1.000f, -1, 11, 232, 90, 0, 0, 0, 0}, /* DIGIT_6 (European 57) 0.67 */
    {23, 23, 240, 110, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f, 1.000f, -1, 11, 272, 90, 0, 0, 0, 0}, /* DIGIT_7 (European 58) 0.44 */
    {24, 24, 240, 125, 16, 15, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 11, 312, 90, 0, 0, 0, 0}, /* DIGIT_8 (European 59) 0.60 */
    {25, 25, 240, 140, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f, 1.000f, -1, 11, 352, 90, 0, 0, 0, 0}, /* DIGIT_9 (European 60) 0.36 */
    {26, 26, 224, 170, 27, 15, 0, 0, 0, 0, -1.5f, -0.5f, 1.000f, -1, 11, 388, 90, 0, 0, 0, 0}, /* DIGIT_10 (European 61) 0.35 */
    {27, 27, 192, 110, 16, 15, 0, 0, 0, 0, -1.5f, 0.5f, 1.000f, -1, 11, 232, 70, 0, 0, 0, 0}, /* DIGIT_1 (European 62) 0.53 */
    {28, 28, 192, 125, 16, 15, 0, 0, 0, 0, -1.5f, 0.5f, 1.000f, -1, 11, 272, 70, 0, 0, 0, 0}, /* DIGIT_2 (European 63) 0.68 */
    {29, 29, 192, 140, 16, 15, 0, 0, 0, 0, -3.0f, -0.5f, 1.000f, -1, 11, 312, 70, 0, 0, 0, 0}, /* DIGIT_3 (European 64) 0.60 */
    {30, 30, 192, 155, 16, 15, 0, 0, 0, 0, -2.5f, 0.5f, 1.000f, -1, 11, 352, 70, 0, 0, 0, 0}, /* DIGIT_4 (European 65) 0.60 */
    {31, 31, 192, 170, 16, 15, 0, 0, 0, 0, -2.0f, 0.0f, 1.000f, -1, 11, 392, 70, 0, 0, 0, 0}, /* DIGIT_5 (European 66) 0.70 */
    {32, 32, 192, 185, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 232, 90, 0, 0, 0, 0}, /* DIGIT_6 (European 67) 0.67 */
    {33, 33, 224, 110, 16, 15, 0, 0, 0, 0, -3.0f, 0.5f, 1.000f, -1, 11, 272, 90, 0, 0, 0, 0}, /* DIGIT_7 (European 68) 0.17 */
    {34, 34, 224, 125, 16, 15, 0, 0, 0, 0, -2.0f, 0.0f, 1.000f, -1, 11, 312, 90, 0, 0, 0, 0}, /* DIGIT_8 (European 69) 0.63 */
    {35, 35, 224, 140, 16, 15, 0, 0, 0, 0, -2.0f, 0.0f, 1.000f, -1, 11, 352, 90, 0, 0, 0, 0}, /* DIGIT_9 (European 70) 0.60 */
    {36, 36, 224, 155, 27, 15, 0, 0, 0, 0, -3.0f, 0.0f, 1.000f, -1, 11, 388, 90, 0, 0, 0, 0}, /* DIGIT_10 (European 71) 0.34 */
    {37, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 11, 192, 62, 0, 640, 43, 152}, /* DO_NOT_REMOVE (European 72) 0.07 */
    {38, 38, 0, 220, 128, 15, 0, 0, 0, 0, -64.0f, -0.5f, 1.000f, -1, 11, 256, 8, 0, 640, 0, 38}, /* ACCESSING (European 73) 0.06 */
    {39, 39, 129, 185, 11, 13, 0, 0, 0, 0, -5.0f, -3.0f, 1.000f, -1, 12, 312, 150, 0, 0, 0, 0}, /* COLON (European 74) 0.41 */
    {40, 39, 129, 185, 11, 13, 0, 0, 0, 0, -5.0f, -3.0f, 1.000f, -1, 12, 360, 150, 0, 0, 0, 0}, /* COLON (European 75) 0.41 */
    {41, 40, 0, 185, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 76) 0.71 */
    {42, 41, 10, 185, 15, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 77) 0.55 */
    {43, 42, 25, 185, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 78) 0.51 */
    {44, 43, 37, 185, 14, 13, 0, 0, 0, 0, -2.0f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 79) 0.38 */
    {45, 44, 51, 185, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 80) 0.54 */
    {46, 45, 64, 185, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 81) 0.76 */
    {47, 46, 77, 185, 12, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 82) 0.53 */
    {48, 47, 89, 185, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 83) 0.58 */
    {49, 48, 102, 185, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 84) 0.54 */
    {50, 49, 115, 185, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 85) 0.70 */
    {51, 40, 0, 185, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 86) 0.71 */
    {52, 41, 10, 185, 15, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 87) 0.55 */
    {53, 42, 25, 185, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 88) 0.51 */
    {54, 43, 37, 185, 14, 13, 0, 0, 0, 0, -2.0f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 89) 0.38 */
    {55, 44, 51, 185, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 90) 0.54 */
    {56, 45, 64, 185, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 91) 0.76 */
    {57, 46, 77, 185, 12, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 92) 0.53 */
    {58, 47, 89, 185, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 93) 0.58 */
    {59, 48, 102, 185, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 94) 0.54 */
    {60, 49, 115, 185, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 95) 0.70 */
    {61, 40, 0, 185, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 96) 0.71 */
    {62, 41, 10, 185, 15, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 97) 0.55 */
    {63, 42, 25, 185, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 98) 0.51 */
    {64, 43, 37, 185, 14, 13, 0, 0, 0, 0, -2.0f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 99) 0.38 */
    {65, 44, 51, 185, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 100) 0.54 */
    {66, 45, 64, 185, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 101) 0.76 */
    {67, 46, 77, 185, 12, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 102) 0.53 */
    {68, 47, 89, 185, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 103) 0.58 */
    {69, 48, 102, 185, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 104) 0.54 */
    {70, 49, 115, 185, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 105) 0.70 */
    {71, 40, 0, 185, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 106) 0.71 */
    {72, 41, 10, 185, 15, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 107) 0.55 */
    {73, 42, 25, 185, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 108) 0.51 */
    {74, 43, 37, 185, 14, 13, 0, 0, 0, 0, -2.0f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 109) 0.38 */
    {75, 44, 51, 185, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 110) 0.54 */
    {76, 45, 64, 185, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 111) 0.76 */
    {77, 46, 77, 185, 12, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 112) 0.53 */
    {78, 47, 89, 185, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 113) 0.58 */
    {79, 48, 102, 185, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 114) 0.54 */
    {80, 49, 115, 185, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 115) 0.70 */
    {81, 40, 0, 185, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 116) 0.71 */
    {82, 41, 10, 185, 15, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 117) 0.55 */
    {83, 42, 25, 185, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 118) 0.51 */
    {84, 43, 37, 185, 14, 13, 0, 0, 0, 0, -2.0f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 119) 0.38 */
    {85, 44, 51, 185, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 120) 0.54 */
    {86, 45, 64, 185, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 121) 0.76 */
    {87, 46, 77, 185, 12, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 122) 0.53 */
    {88, 47, 89, 185, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 123) 0.58 */
    {89, 48, 102, 185, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 124) 0.54 */
    {90, 49, 115, 185, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 125) 0.70 */
    {91, 40, 0, 185, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 126) 0.71 */
    {92, 41, 10, 185, 15, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 127) 0.55 */
    {93, 42, 25, 185, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 128) 0.51 */
    {94, 43, 37, 185, 14, 13, 0, 0, 0, 0, -2.0f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 129) 0.38 */
    {95, 44, 51, 185, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 130) 0.54 */
    {96, 45, 64, 185, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 131) 0.76 */
    {97, 46, 77, 185, 12, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 132) 0.53 */
    {98, 47, 89, 185, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 133) 0.58 */
    {99, 48, 102, 185, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 134) 0.54 */
    {100, 49, 115, 185, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 135) 0.70 */
    {105, 50, 128, 15, 128, 15, 0, 0, 0, 0, -84.0f, 0.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_OLD_BRIDGE (European 140) 0.01 */
    {107, 51, 128, 30, 128, 15, 0, 0, 0, 0, -86.0f, 0.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_TROLLEY_A (European 142) 0.10 */
    {110, 52, 128, 60, 128, 15, 0, 0, 0, 0, -104.0f, 1.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_MAIN_GATE (European 145) 0.05 */
    {111, 52, 128, 60, 128, 15, 0, 0, 0, 0, -104.0f, 1.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_MAIN_GATE (European 146) 0.05 */
    {112, 53, 0, 75, 128, 15, 0, 0, 0, 0, -84.0f, -1.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_GRAVEYARD (European 147) 0.05 */
    {114, 54, 0, 90, 128, 15, 0, 0, 0, 0, -98.1f, 1.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_WINDMILL (European 149) -0.01 */
    {116, 55, 0, 105, 128, 15, 0, 0, 0, 0, -103.9f, 1.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_STONE_PILLAR (European 151) 0.10 */
    {118, 56, 0, 120, 128, 15, 0, 0, 0, 0, -82.9f, 1.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_EAST_ARENA (European 153) -0.02 */
    {120, 57, 0, 135, 128, 15, 0, 0, 0, 0, -83.0f, 1.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_EAST_REFLECTOR (European 155) -0.06 */
    {121, 58, 128, 135, 128, 15, 0, 0, 0, 0, -85.0f, 1.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_WATERFALL (European 156) -0.00 */
    {124, 59, 0, 165, 128, 15, 0, 0, 0, 0, -83.9f, 1.5f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_GONDOLA (European 159) -0.00 */
    {125, 60, 128, 165, 128, 15, 0, 0, 0, 0, -83.8f, 1.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_WATER_TOWER (European 160) -0.04 */
    {128, 61, 0, 195, 128, 15, 0, 0, 0, 0, -126.1f, 1.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_WEST_IDOL_STAIRS (European 163) -0.07 */
    {138, 62, 0, 30, 128, 15, 0, 0, 0, 0, -86.0f, 0.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_TROLLEY_B (European 173) 0.13 */
    {139, 63, 0, 45, 128, 15, 0, 0, 0, 0, -82.9f, 1.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_CRANE (European 174) 0.08 */
    {140, 64, 128, 240, 128, 15, 0, 0, 0, 0, -83.9f, 0.0f, 1.000f, 0, 12, 280, 124, 282, 410, 120, 141}, /* LOC_SANDY_BEACH (European 175) 0.15 */
    {146, 67, 192, 140, 64, 20, 0, 0, 0, 0, 4.0f, 1.0f, 1.000f, -1, 14, 212, 202, 223, 314, 182, 224}, /* OK (European 181) 0.07 */
    {148, 68, 150, 0, 82, 20, 0, 0, 0, 0, -2.0f, 1.0f, 1.000f, -1, 14, 396, 202, 401, 640, 182, 224}, /* BACK (European 183) 0.19 */
    {150, 69, 0, 110, 192, 15, 0, 0, 384, 15, 1.0f, -13.5f, 1.000f, -1, 14, 128, 8, 0, 0, 0, 0}, /* SELECT_SLOT (European 185) -0.02 */
    {151, 69, 0, 125, 192, 15, 192, 0, 384, 15, 1.0f, -13.5f, 1.000f, -1, 14, 320, 8, 0, 0, 0, 0}, /* SELECT_SLOT (European 185) -0.02 */
    {152, 65, 10, 75, 108, 15, 0, 0, 0, 0, -95.0f, 3.6f, 0.600f, -1, 14, 202, 80, 214, 311, 71, 110}, /* SLOT_1 (European 186) -0.06 */
    {153, 66, 138, 75, 108, 15, 0, 0, 0, 0, -96.5f, 3.7f, 0.590f, -1, 14, 330, 80, 328, 426, 71, 110}, /* SLOT_2 (European 187) -0.01 */
    {157, 67, 192, 140, 64, 20, 0, 0, 0, 0, 4.0f, 1.0f, 1.000f, -1, 16, 212, 202, 223, 314, 182, 224}, /* OK (European 191) 0.07 */
    {159, 68, 150, 0, 82, 20, 0, 0, 0, 0, -2.0f, 1.0f, 1.000f, -1, 16, 396, 202, 401, 640, 182, 224}, /* BACK (European 193) 0.19 */
    {161, 70, 0, 170, 192, 15, 0, 0, 384, 15, 1.0f, 1.5f, 1.000f, -1, 16, 129, 8, 0, 0, 0, 0}, /* SELECT_LOAD (European 195) 0.02 */
    {162, 70, 0, 185, 192, 15, 190, 0, 384, 15, 1.0f, 1.5f, 1.000f, -1, 16, 319, 8, 0, 0, 0, 0}, /* SELECT_LOAD (European 195) 0.02 */
    {166, 71, 0, 0, 256, 30, 0, 0, 0, 0, -41.5f, 0.0f, 1.000f, -1, 19, 192, 70, 214, 426, 70, 130}, /* NO_CARD (European 200) 0.02 */
    {167, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 19, 256, 202, 0, 640, 182, 224}, /* BACK (European 201) 0.19 */
    {171, 73, 0, 60, 256, 15, 0, 0, 0, 0, -42.5f, 1.0f, 1.000f, -1, 20, 192, 80, 214, 426, 71, 110}, /* NO_SAVE_DATA (European 205) 0.04 */
    {172, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 20, 256, 202, 0, 640, 182, 224}, /* BACK (European 206) 0.19 */
    {180, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 22, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 210) 0.07 */
    {181, 74, 0, 235, 128, 15, 0, 0, 0, 0, -62.0f, 0.0f, 1.000f, -1, 22, 256, 8, 0, 640, 0, 38}, /* LOADING (European 211) -0.00 */
    {184, 10, 144, 160, 96, 20, 0, 0, 0, 0, 18.5f, 1.0f, 1.000f, -1, 23, 180, 202, 0, 243, 182, 224}, /* YES (European 214) 0.33 */
    {185, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.5f, 1.5f, 1.000f, -1, 23, 364, 202, 377, 640, 182, 224}, /* NO (European 215) 0.03 */
    {188, 10, 144, 160, 96, 20, 0, 0, 0, 0, 18.5f, 1.0f, 1.000f, -1, 24, 180, 202, 0, 243, 182, 224}, /* YES (European 218) 0.33 */
    {189, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.5f, 1.5f, 1.000f, -1, 24, 364, 202, 377, 640, 182, 224}, /* NO (European 219) 0.03 */
    {190, 75, 0, 200, 192, 20, 0, 0, 0, 0, -7.5f, -0.5f, 1.000f, -1, 25, 224, 130, 0, 640, 110, 170}, /* SAVE_Q (European 220) 0.35 */
    {195, 71, 0, 0, 256, 30, 0, 0, 0, 0, -41.5f, 0.0f, 1.000f, -1, 28, 192, 70, 214, 426, 70, 130}, /* NO_CARD (European 224) 0.02 */
    {196, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 28, 256, 202, 0, 640, 182, 224}, /* BACK (European 225) 0.19 */
    {200, 76, 0, 30, 256, 30, 0, 0, 0, 0, -41.5f, -0.5f, 1.000f, -1, 29, 192, 62, 214, 426, 62, 92}, /* NO_SPACE (European 229) 0.06 */
    {201, 77, 0, 220, 256, 15, 0, 0, 0, 0, -42.0f, 0.0f, 1.000f, -1, 29, 192, 92, 214, 426, 92, 122}, /* NEED_360 (European 230) 0.06 */
    {202, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 29, 256, 202, 0, 640, 182, 224}, /* BACK (European 231) 0.19 */
    {206, 67, 192, 140, 64, 20, 0, 0, 0, 0, 4.0f, 1.0f, 1.000f, -1, 30, 212, 202, 223, 314, 182, 224}, /* OK (European 235) 0.07 */
    {208, 68, 150, 0, 82, 20, 0, 0, 0, 0, -2.0f, 1.0f, 1.000f, -1, 30, 396, 202, 401, 640, 182, 224}, /* BACK (European 237) 0.19 */
    {210, 78, 0, 140, 192, 15, 0, 0, 384, 15, 1.5f, 1.0f, 1.000f, -1, 30, 129, 8, 0, 0, 0, 0}, /* SELECT_SAVE (European 239) 0.00 */
    {211, 78, 0, 155, 192, 15, 190, 0, 384, 15, 1.5f, 1.0f, 1.000f, -1, 30, 319, 8, 0, 0, 0, 0}, /* SELECT_SAVE (European 239) 0.00 */
    {213, 79, 0, 195, 256, 45, 0, 0, 0, 0, -42.0f, -0.5f, 1.000f, -1, 32, 192, 62, 214, 426, 62, 152}, /* OVERWRITE (European 242) 0.02 */
    {215, 80, 0, 90, 256, 45, 0, 0, 0, 0, 1.0f, 0.5f, 1.000f, -1, 33, 192, 62, 214, 426, 62, 152}, /* NOT_FORMATTED (European 244) 0.03 */
    {219, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 34, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 248) 0.07 */
    {220, 81, 128, 235, 128, 15, 0, 0, 0, 0, -63.5f, -0.5f, 1.000f, -1, 34, 256, 8, 0, 640, 0, 38}, /* FORMATTING (European 249) 0.06 */
    {224, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 35, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 253) 0.07 */
    {225, 82, 128, 220, 128, 15, 0, 0, 0, 0, -63.5f, 0.0f, 1.000f, -1, 35, 256, 8, 0, 640, 0, 38}, /* SAVING (European 254) 0.03 */
    {229, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 37, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 258) 0.07 */
    {230, 38, 0, 220, 128, 15, 0, 0, 0, 0, -64.0f, -0.5f, 1.000f, -1, 37, 256, 8, 0, 640, 0, 38}, /* ACCESSING (European 259) 0.06 */
    {232, 83, 0, 240, 256, 15, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 38, 192, 80, 214, 426, 71, 110}, /* FILE_SAVED (European 261) 0.00 */
    {235, 84, 0, 160, 144, 20, 0, 0, 0, 0, -56.5f, 1.0f, 1.000f, -1, 39, 172, 202, 0, 311, 182, 224}, /* RESUME_GAME (European 264) 0.12 */
    {236, 85, 0, 180, 128, 20, 0, 0, 0, 0, -63.5f, 1.0f, 1.000f, -1, 39, 332, 202, 338, 640, 182, 224}, /* END_GAME (European 265) -0.01 */
    {240, 86, 0, 90, 256, 30, 0, 0, 0, 0, 1.5f, -0.5f, 1.000f, -1, 40, 192, 70, 214, 426, 70, 130}, /* GAME_WILL_END (European 269) 0.03 */
    {241, 10, 144, 160, 96, 20, 0, 0, 0, 0, 18.5f, 1.0f, 1.000f, -1, 40, 180, 202, 0, 243, 182, 224}, /* YES (European 270) 0.33 */
    {242, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.5f, 1.5f, 1.000f, -1, 40, 364, 202, 377, 640, 182, 224}, /* NO (European 271) 0.03 */
    {246, 87, 0, 0, 256, 15, 0, 0, 0, 0, -32.0f, 1.0f, 1.000f, -1, 41, 192, 80, 214, 426, 71, 110}, /* SAVE_FAILED (European 275) -0.07 */
    {247, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 41, 256, 202, 0, 640, 182, 224}, /* BACK (European 276) 0.19 */
    {251, 88, 0, 135, 256, 15, 0, 0, 0, 0, -42.0f, 1.0f, 1.000f, -1, 42, 192, 80, 214, 426, 71, 110}, /* FORMAT_FAILED (European 280) -0.03 */
    {252, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 42, 256, 202, 0, 640, 182, 224}, /* BACK (European 281) 0.19 */
    {256, 89, 0, 105, 256, 15, 0, 0, 0, 0, -31.5f, 1.0f, 1.000f, -1, 43, 192, 80, 214, 426, 71, 110}, /* LOAD_FAILED (European 285) 0.00 */
    {257, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 43, 256, 202, 0, 640, 182, 224}, /* BACK (European 286) 0.19 */
    {261, 90, 0, 60, 256, 30, 0, 0, 0, 0, -41.5f, -0.5f, 1.000f, -1, 44, 192, 70, 214, 426, 70, 130}, /* NO_ACCESS (European 290) 0.14 */
    {262, 72, 128, 0, 128, 20, 0, 0, 0, 0, 0.5f, 1.0f, 1.000f, -1, 44, 256, 202, 0, 640, 182, 224}, /* BACK (European 291) 0.19 */
    {265, 91, 0, 0, 128, 20, 0, 0, 0, 0, 37.0f, 0.0f, 1.000f, -1, 53, 40, 40, 0, 640, 20, 60}, /* OPTIONS (European 294) 0.33 */
    {266, 92, 128, 0, 128, 20, 0, 0, 0, 0, 17.0f, 1.0f, 1.000f, -1, 53, 40, 60, 0, 640, 60, 95}, /* PAUSE_BACK (European 295) 0.19 */
    {267, 93, 0, 180, 128, 20, 0, 0, 0, 0, -1.0f, 1.5f, 1.000f, -1, 53, 40, 110, 0, 640, 95, 150}, /* END_GAME (European 296) 0.10 */
    {270, 94, 0, 0, 128, 20, 0, 0, 0, 0, 1.0f, 0.0f, 1.000f, -1, 55, 40, 40, 0, 196, 20, 62}, /* OPTIONS (European 299) 0.20 */
    {271, 95, 0, 208, 128, 20, 0, 0, 0, 0, -63.0f, 0.5f, 1.000f, -1, 55, 256, 45, 213, 377, 25, 65}, /* FILM_EFFECT (European 300) 0.04 */
    {274, 96, 0, 235, 32, 20, 0, 0, 0, 0, -4.0f, 0.5f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_0 (European 303) 0.88 */
    {275, 97, 32, 235, 32, 20, 0, 0, 0, 0, -4.5f, 0.0f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_1 (European 304) 0.78 */
    {276, 98, 64, 235, 32, 20, 0, 0, 0, 0, -4.0f, 0.5f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_2 (European 305) 0.77 */
    {277, 99, 96, 235, 32, 20, 0, 0, 0, 0, -4.5f, 0.5f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_3 (European 306) 0.81 */
    {278, 100, 128, 235, 32, 20, 0, 0, 0, 0, -3.5f, 0.0f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_4 (European 307) 0.81 */
    {279, 101, 0, 40, 128, 20, 0, 0, 0, 0, 43.0f, 0.5f, 1.000f, -1, 55, 256, 65, 0, 378, 65, 85}, /* SOUND (European 308) -0.04 */
    {282, 102, 16, 60, 96, 20, 0, 0, 0, 0, -16.0f, 1.0f, 1.000f, -1, 55, 404, 65, 403, 501, 65, 85}, /* STEREO (European 311) 0.20 */
    {283, 103, 144, 60, 96, 20, 0, 0, 0, 0, 4.0f, 1.5f, 1.000f, -1, 55, 404, 65, 424, 480, 65, 85}, /* MONO (European 312) 0.31 */
    {284, 104, 0, 140, 128, 20, 0, 0, 0, 0, 1.0f, 0.5f, 1.000f, -1, 55, 256, 85, 0, 378, 85, 105}, /* VIBRATION (European 313) 0.14 */
    {287, 13, 0, 160, 64, 19, 0, 0, 0, 0, -32.0f, 0.5f, 1.000f, -1, 55, 419, 85, 403, 501, 85, 104}, /* ACTIVATE (European 316) 0.53 */
    {288, 14, 64, 160, 64, 19, 0, 0, 0, 0, -30.0f, 5.1f, 0.547f, -1, 55, 420, 85, 403, 501, 85, 104}, /* DEACTIVATE (European 317) 0.47 */
    {289, 105, 128, 208, 128, 20, 0, 0, 0, 0, -63.0f, -1.0f, 1.000f, -1, 55, 256, 105, 0, 378, 105, 125}, /* HOLD_TYPE (European 318) 0.39 */
    {292, 106, 160, 235, 32, 20, 0, 0, 0, 0, -4.5f, 0.5f, 1.000f, -1, 55, 436, 105, 0, 0, 0, 0}, /* VAL_A (European 321) 0.89 */
    {293, 107, 192, 235, 32, 20, 0, 0, 0, 0, -4.0f, 0.5f, 1.000f, -1, 55, 436, 105, 0, 0, 0, 0}, /* VAL_B (European 322) 0.83 */
    {294, 108, 30, 20, 132, 20, 0, 0, 0, 0, -121.0f, 4.1f, 0.637f, -1, 55, 254, 125, 0, 640, 125, 145}, /* BUTTON_CONFIG (European 323) 0.32 */
    {295, 109, 0, 100, 128, 20, 0, 0, 0, 0, 5.0f, 0.0f, 1.000f, -1, 55, 256, 145, 0, 640, 145, 165}, /* BRIGHTNESS (European 324) 0.30 */
    {296, 110, 128, 230, 128, 20, 0, 0, 0, 0, 1.0f, -1.0f, 1.000f, -1, 55, 256, 165, 0, 378, 165, 193}, /* PLAYERS (European 325) 0.34 */
    {299, 125, 0, 230, 64, 20, 0, 0, 0, 0, 12.0f, 0.0f, 1.000f, -1, 55, 420, 165, 0, 0, 0, 0}, /* PLAYERS_1 (European 328) 0.63 */
    {300, 126, 64, 230, 64, 20, 0, 0, 0, 0, 12.5f, 0.5f, 1.000f, -1, 55, 420, 165, 0, 0, 0, 0}, /* PLAYERS_2 (European 329) 0.59 */
    {303, 68, 150, 0, 82, 20, 0, 0, 0, 0, -2.0f, 1.0f, 1.000f, -1, 55, 295, 202, 300, 640, 194, 224}, /* BACK (European 332) 0.19 */
    {306, 111, 30, 20, 132, 20, 0, 0, 0, 0, -46.5f, 4.1f, 0.637f, -1, 56, 40, 40, 0, 243, 20, 64}, /* BUTTON_CONFIG (European 335) 0.20 */
    {307, 112, 0, 120, 128, 20, 0, 0, 0, 0, 3.0f, -1.0f, 1.000f, -1, 56, 256, 50, 260, 380, 30, 78}, /* JUMP (European 336) 0.42 */
    {308, 113, 128, 100, 128, 20, 0, 0, 0, 0, 3.0f, 1.0f, 1.000f, -1, 56, 256, 68, 0, 380, 64, 96}, /* ATTACK (European 337) 0.14 */
    {309, 114, 128, 80, 128, 20, 0, 0, 0, 0, 45.0f, 1.5f, 1.000f, -1, 56, 256, 86, 0, 380, 78, 114}, /* ACTION (European 338) 0.19 */
    {310, 115, 128, 120, 128, 20, 0, 0, 0, 0, 3.0f, 1.0f, 1.000f, -1, 56, 256, 104, 0, 380, 96, 132}, /* RELEASE (European 339) 0.25 */
    {311, 116, 0, 140, 192, 20, 0, 0, 0, 0, -105.0f, 2.0f, 1.000f, -1, 56, 192, 122, 0, 380, 114, 156}, /* HOLD_HAND_CALL (European 340) 0.07 */
    {312, 117, 128, 40, 128, 20, 0, 0, 0, 0, 45.0f, 1.0f, 1.000f, -1, 56, 256, 140, 0, 381, 132, 165}, /* ZOOM (European 341) 0.18 */
    {361, 67, 192, 140, 64, 20, 0, 0, 0, 0, 4.0f, 1.0f, 1.000f, -1, 56, 224, 170, 0, 278, 165, 210}, /* OK (European 390) 0.07 */
    {362, 118, 0, 220, 128, 20, 0, 0, 0, 0, 5.5f, 1.0f, 1.000f, -1, 56, 352, 170, 365, 640, 165, 210}, /* DEFAULT (European 391) 0.18 */
    {365, 119, 0, 100, 128, 20, 0, 0, 0, 0, 15.5f, -0.5f, 1.000f, -1, 57, 40, 40, 0, 640, 20, 80}, /* BRIGHTNESS (European 394) 0.22 */
    {384, 120, 0, 200, 256, 20, 0, 0, 0, 0, -65.5f, 0.0f, 1.000f, -1, 57, 192, 145, 0, 640, 144, 183}, /* ADJUST_HINT (European 413) 0.39 */
    {385, 121, 128, 220, 64, 20, 0, 0, 0, 0, -17.5f, 1.0f, 1.000f, -1, 57, 60, 123, 0, 123, 106, 144}, /* DARK (European 414) 0.04 */
    {386, 122, 192, 220, 64, 20, 0, 0, 0, 0, -18.5f, -0.5f, 1.000f, -1, 57, 516, 123, 526, 640, 106, 144}, /* LIGHT (European 415) 0.24 */
    {387, 67, 192, 140, 64, 20, 0, 0, 0, 0, 4.0f, 1.0f, 1.000f, -1, 57, 232, 202, 243, 294, 184, 224}, /* OK (European 416) 0.07 */
    {389, 118, 0, 220, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f, 1.000f, -1, 57, 380, 202, 386, 640, 184, 224}, /* DEFAULT (European 418) 0.18 */
    {394, 123, 0, 120, 256, 40, 0, 0, 0, 0, 1.0f, 2.0f, 1.000f, -1, 58, 192, 100, 0, 640, 60, 171}, /* GAME_WILL_END (European 423) 0.19 */
    {395, 10, 144, 160, 96, 20, 0, 0, 0, 0, 18.5f, 1.0f, 1.000f, -1, 58, 180, 202, 0, 243, 182, 224}, /* YES (European 424) 0.33 */
    {396, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.5f, 1.5f, 1.000f, -1, 58, 364, 202, 377, 640, 182, 224}, /* NO (European 425) 0.03 */
    {399, 124, 0, 200, 256, 20, 0, 0, 0, 0, -21.0f, -0.5f, 1.000f, -1, 59, 192, 110, 0, 640, 90, 150}, /* CONTINUE_Q (European 428) 0.40 */
    {400, 10, 144, 160, 96, 20, 0, 0, 0, 0, 18.5f, 1.0f, 1.000f, -1, 59, 180, 202, 0, 243, 182, 224}, /* YES (European 429) 0.33 */
    {401, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.5f, 1.5f, 1.000f, -1, 59, 364, 202, 377, 640, 182, 224}, /* NO (European 430) 0.03 */
};

/* the Asian disc (SCPS-55001): the Japanese disc's rows over Chinese sheets */
const UiMenuTextDiscRow ui_menu_text_rows_cn[] = {
    {1, 7, 0, 0, 256, 30, 0, 0, 0, 0, -63.5f, -8.0f, 1.000f, -1, 1, 192, 55, 0, 640, 25, 85}, /* NO_CARD (European 38) -0.08, Japanese 0.07 */
    {2, 8, 0, 60, 256, 15, 0, 0, 384, 30, -1.0f, -0.3f, 0.667f, -1, 1, 128, 85, 0, 0, 0, 0}, /* NEED_START (European 39) -0.10, Japanese 0.11 */
    {3, 8, 0, 75, 128, 15, 256, 0, 384, 30, -1.0f, -0.3f, 0.667f, -1, 1, 384, 85, 0, 0, 0, 0}, /* NEED_START (European 39) -0.10, Japanese 0.11 */
    {4, 8, 128, 75, 128, 15, 0, 15, 384, 30, -1.0f, -0.3f, 0.667f, -1, 1, 128, 100, 0, 0, 0, 0}, /* NEED_START (European 39) -0.10, Japanese 0.11 */
    {5, 8, 0, 90, 256, 15, 128, 15, 384, 30, -1.0f, -0.3f, 0.667f, -1, 1, 256, 100, 0, 0, 0, 0}, /* NEED_START (European 39) -0.10, Japanese 0.11 */
    {6, 9, 0, 30, 256, 30, 64, 0, 384, 60, -1.0f, -0.4f, 0.800f, -1, 2, 192, 55, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) 0.04, Japanese 0.14 */
    {7, 9, 0, 60, 256, 15, 0, 30, 384, 60, -1.0f, -0.4f, 0.800f, -1, 2, 128, 85, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) 0.04, Japanese 0.14 */
    {8, 9, 0, 75, 128, 15, 256, 30, 384, 60, -1.0f, -0.4f, 0.800f, -1, 2, 384, 85, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) 0.04, Japanese 0.14 */
    {9, 9, 128, 75, 128, 15, 0, 45, 384, 60, -1.0f, -0.4f, 0.800f, -1, 2, 128, 100, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) 0.04, Japanese 0.14 */
    {10, 9, 0, 90, 256, 15, 128, 45, 384, 60, -1.0f, -0.4f, 0.800f, -1, 2, 256, 100, 0, 0, 0, 0}, /* NO_SPACE_START (European 40) 0.04, Japanese 0.14 */
    {11, 10, 128, 105, 128, 15, 0, 0, 0, 0, 34.5f, -1.0f, 1.000f, -1, 3, 256, 140, 0, 640, 125, 160}, /* YES (European 41) 0.01, Japanese 0.01 */
    {12, 11, 0, 105, 128, 15, 0, 0, 0, 0, 34.5f, -1.0f, 1.000f, -1, 3, 256, 165, 0, 640, 160, 195}, /* NO (European 42) 0.03, Japanese -0.04 */
    {13, 12, 0, 140, 160, 20, 0, 0, 0, 0, 31.5f, 0.5f, 1.000f, -1, 6, 240, 127, 0, 640, 107, 151}, /* VIBRATION (European 43) 0.69, Japanese 0.63 */
    {14, 13, 0, 160, 64, 19, 0, 0, 0, 0, -32.0f, 1.0f, 1.000f, -1, 6, 288, 155, 0, 640, 151, 174}, /* ACTIVATE (European 44) 0.63, Japanese 0.58 */
    {15, 14, 64, 160, 64, 19, 0, 0, 0, 0, -31.5f, 5.1f, 0.547f, -1, 6, 288, 175, 0, 640, 175, 213}, /* DEACTIVATE (European 45) 0.49, Japanese 0.47 */
    {20, 15, 128, 120, 128, 20, 0, 0, 0, 0, 0.0f, 1.5f, 1.000f, -1, 9, 256, 135, 0, 640, 115, 160}, /* CONTINUE (European 49) 0.62, Japanese 0.60 */
    {21, 16, 0, 120, 128, 20, 0, 0, 0, 0, -24.0f, 1.0f, 1.000f, -1, 9, 256, 165, 0, 640, 160, 205}, /* NEW_GAME (European 50) 0.66, Japanese 0.78 */
    {22, 16, 0, 120, 128, 20, 0, 0, 0, 0, -24.0f, 1.0f, 1.000f, -1, 10, 256, 165, 0, 640, 145, 205}, /* NEW_GAME (European 51) 0.66, Japanese 0.78 */
    {23, 17, 208, 110, 16, 15, 0, 0, 0, 0, -1.5f, -0.5f, 1.000f, -1, 11, 232, 70, 0, 0, 0, 0}, /* DIGIT_1 (European 52) 0.59, Japanese 0.94 */
    {24, 18, 208, 125, 16, 15, 0, 0, 0, 0, -1.5f, -0.5f, 1.000f, -1, 11, 272, 70, 0, 0, 0, 0}, /* DIGIT_2 (European 53) 0.60, Japanese 0.67 */
    {25, 19, 208, 140, 16, 15, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 11, 312, 70, 0, 0, 0, 0}, /* DIGIT_3 (European 54) 0.55, Japanese 0.50 */
    {26, 20, 208, 155, 16, 15, 0, 0, 0, 0, -1.0f, -0.5f, 1.000f, -1, 11, 352, 70, 0, 0, 0, 0}, /* DIGIT_4 (European 55) 0.41, Japanese 0.84 */
    {27, 21, 208, 170, 16, 15, 0, 0, 0, 0, -2.5f, -1.5f, 1.000f, -1, 11, 392, 70, 0, 0, 0, 0}, /* DIGIT_5 (European 56) 0.49, Japanese 0.66 */
    {28, 22, 208, 185, 16, 15, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 11, 232, 90, 0, 0, 0, 0}, /* DIGIT_6 (European 57) 0.65, Japanese 0.79 */
    {29, 23, 240, 110, 16, 15, 0, 0, 0, 0, -1.5f, -1.0f, 1.000f, -1, 11, 272, 90, 0, 0, 0, 0}, /* DIGIT_7 (European 58) 0.43, Japanese 0.69 */
    {30, 24, 240, 125, 16, 15, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 11, 312, 90, 0, 0, 0, 0}, /* DIGIT_8 (European 59) 0.61, Japanese 0.93 */
    {31, 25, 240, 140, 16, 15, 0, 0, 0, 0, -2.0f, -1.0f, 1.000f, -1, 11, 352, 90, 0, 0, 0, 0}, /* DIGIT_9 (European 60) 0.69, Japanese 0.71 */
    {32, 26, 224, 170, 27, 15, 0, 0, 0, 0, -1.5f, -0.5f, 1.000f, -1, 11, 388, 90, 0, 0, 0, 0}, /* DIGIT_10 (European 61) 0.34, Japanese 0.94 */
    {33, 27, 192, 110, 16, 15, 0, 0, 0, 0, -1.5f, 0.0f, 1.000f, -1, 11, 232, 70, 0, 0, 0, 0}, /* DIGIT_1 (European 62) 0.68, Japanese 0.98 */
    {34, 28, 192, 125, 16, 15, 0, 0, 0, 0, -1.5f, 0.5f, 1.000f, -1, 11, 272, 70, 0, 0, 0, 0}, /* DIGIT_2 (European 63) 0.67, Japanese 0.96 */
    {35, 29, 192, 140, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 312, 70, 0, 0, 0, 0}, /* DIGIT_3 (European 64) 0.71, Japanese 0.78 */
    {36, 30, 192, 155, 16, 15, 0, 0, 0, 0, -2.5f, 0.0f, 1.000f, -1, 11, 352, 70, 0, 0, 0, 0}, /* DIGIT_4 (European 65) 0.69, Japanese 0.97 */
    {37, 31, 192, 170, 16, 15, 0, 0, 0, 0, -2.0f, 0.0f, 1.000f, -1, 11, 392, 70, 0, 0, 0, 0}, /* DIGIT_5 (European 66) 0.66, Japanese 0.94 */
    {38, 32, 192, 185, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 232, 90, 0, 0, 0, 0}, /* DIGIT_6 (European 67) 0.68, Japanese 0.95 */
    {39, 33, 224, 110, 16, 15, 0, 0, 0, 0, -3.0f, 0.5f, 1.000f, -1, 11, 272, 90, 0, 0, 0, 0}, /* DIGIT_7 (European 68) 0.17, Japanese 0.97 */
    {40, 34, 224, 125, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f, 1.000f, -1, 11, 312, 90, 0, 0, 0, 0}, /* DIGIT_8 (European 69) 0.67, Japanese 0.97 */
    {41, 35, 224, 140, 16, 15, 0, 0, 0, 0, -2.5f, 0.0f, 1.000f, -1, 11, 352, 90, 0, 0, 0, 0}, /* DIGIT_9 (European 70) 0.64, Japanese 0.97 */
    {42, 36, 224, 155, 27, 15, 0, 0, 0, 0, -3.0f, -0.5f, 1.000f, -1, 11, 388, 90, 0, 0, 0, 0}, /* DIGIT_10 (European 71) 0.43, Japanese 0.98 */
    {43, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 11, 192, 62, 0, 640, 43, 152}, /* DO_NOT_REMOVE (European 72) 0.10, Japanese 0.01 */
    {44, 38, 0, 220, 128, 15, 0, 0, 0, 0, -63.0f, -0.5f, 1.000f, -1, 11, 256, 8, 0, 640, 0, 38}, /* ACCESSING (European 73) 0.11, Japanese 0.07 */
    {45, 39, 129, 180, 11, 13, 0, 0, 0, 0, -5.0f, -2.0f, 1.000f, -1, 12, 312, 150, 0, 0, 0, 0}, /* COLON (European 74) 0.74, Japanese 0.75 */
    {46, 39, 129, 180, 11, 13, 0, 0, 0, 0, -5.0f, -2.0f, 1.000f, -1, 12, 360, 150, 0, 0, 0, 0}, /* COLON (European 75) 0.74, Japanese 0.75 */
    {47, 40, 0, 180, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 76) 0.80, Japanese 0.72 */
    {48, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 77) 0.68, Japanese 0.71 */
    {49, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 78) 0.52, Japanese 0.75 */
    {50, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 79) 0.63, Japanese 0.67 */
    {51, 44, 51, 180, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 80) 0.55, Japanese 0.72 */
    {52, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 81) 0.75, Japanese 0.75 */
    {53, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 82) 0.43, Japanese 0.70 */
    {54, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 83) 0.59, Japanese 0.73 */
    {55, 48, 102, 180, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 84) 0.57, Japanese 0.76 */
    {56, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 280, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 85) 0.74, Japanese 0.83 */
    {57, 40, 0, 180, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 86) 0.80, Japanese 0.72 */
    {58, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 87) 0.68, Japanese 0.71 */
    {59, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 88) 0.52, Japanese 0.75 */
    {60, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 89) 0.63, Japanese 0.67 */
    {61, 44, 51, 180, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 90) 0.55, Japanese 0.72 */
    {62, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 91) 0.75, Japanese 0.75 */
    {63, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 92) 0.43, Japanese 0.70 */
    {64, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 93) 0.59, Japanese 0.73 */
    {65, 48, 102, 180, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 94) 0.57, Japanese 0.76 */
    {66, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 296, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 95) 0.74, Japanese 0.83 */
    {67, 40, 0, 180, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 96) 0.80, Japanese 0.72 */
    {68, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 97) 0.68, Japanese 0.71 */
    {69, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 98) 0.52, Japanese 0.75 */
    {70, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 99) 0.63, Japanese 0.67 */
    {71, 44, 51, 180, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 100) 0.55, Japanese 0.72 */
    {72, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 101) 0.75, Japanese 0.75 */
    {73, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 102) 0.43, Japanese 0.70 */
    {74, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 103) 0.59, Japanese 0.73 */
    {75, 48, 102, 180, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 104) 0.57, Japanese 0.76 */
    {76, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 328, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 105) 0.74, Japanese 0.83 */
    {77, 40, 0, 180, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 106) 0.80, Japanese 0.72 */
    {78, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 107) 0.68, Japanese 0.71 */
    {79, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 108) 0.52, Japanese 0.75 */
    {80, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 109) 0.63, Japanese 0.67 */
    {81, 44, 51, 180, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 110) 0.55, Japanese 0.72 */
    {82, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 111) 0.75, Japanese 0.75 */
    {83, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 112) 0.43, Japanese 0.70 */
    {84, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 113) 0.59, Japanese 0.73 */
    {85, 48, 102, 180, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 114) 0.57, Japanese 0.76 */
    {86, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 344, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 115) 0.74, Japanese 0.83 */
    {87, 40, 0, 180, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 116) 0.80, Japanese 0.72 */
    {88, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 117) 0.68, Japanese 0.71 */
    {89, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 118) 0.52, Japanese 0.75 */
    {90, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 119) 0.63, Japanese 0.67 */
    {91, 44, 51, 180, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 120) 0.55, Japanese 0.72 */
    {92, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 121) 0.75, Japanese 0.75 */
    {93, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 122) 0.43, Japanese 0.70 */
    {94, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 123) 0.59, Japanese 0.73 */
    {95, 48, 102, 180, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 124) 0.57, Japanese 0.76 */
    {96, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 376, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 125) 0.74, Japanese 0.83 */
    {97, 40, 0, 180, 10, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_1 (European 126) 0.80, Japanese 0.72 */
    {98, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_2 (European 127) 0.68, Japanese 0.71 */
    {99, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_3 (European 128) 0.52, Japanese 0.75 */
    {100, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_4 (European 129) 0.63, Japanese 0.67 */
    {101, 44, 51, 180, 13, 13, 0, 0, 0, 0, -4.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_5 (European 130) 0.55, Japanese 0.72 */
    {102, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_6 (European 131) 0.75, Japanese 0.75 */
    {103, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_7 (European 132) 0.43, Japanese 0.70 */
    {104, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_8 (European 133) 0.59, Japanese 0.73 */
    {105, 48, 102, 180, 13, 13, 0, 0, 0, 0, -3.5f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_9 (European 134) 0.57, Japanese 0.76 */
    {106, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.0f, -2.0f, 1.000f, -1, 12, 392, 150, 0, 0, 0, 0}, /* DIGIT_0 (European 135) 0.74, Japanese 0.83 */
    {111, 50, 128, 15, 128, 15, 0, 0, 0, 0, -84.0f, 1.0f, 1.000f, 0, 12, 280, 124, 282, 412, 120, 141}, /* LOC_OLD_BRIDGE (European 140) 0.06, Japanese 0.17 */
    {113, 51, 128, 30, 128, 15, 0, 0, 0, 0, -85.0f, 0.5f, 1.000f, 0, 12, 280, 124, 283, 412, 120, 141}, /* LOC_TROLLEY_A (European 142) 0.08, Japanese 0.12 */
    {116, 52, 128, 60, 128, 15, 0, 0, 0, 0, -103.0f, 2.0f, 1.000f, 0, 12, 280, 124, 283, 412, 120, 141}, /* LOC_MAIN_GATE (European 145) 0.01, Japanese 0.46 */
    {117, 52, 128, 60, 128, 15, 0, 0, 0, 0, -103.0f, 2.0f, 1.000f, 0, 12, 280, 124, 283, 412, 120, 141}, /* LOC_MAIN_GATE (European 146) 0.01, Japanese 0.46 */
    {118, 53, 0, 75, 128, 15, 0, 0, 0, 0, -83.0f, 0.0f, 1.000f, 0, 12, 280, 124, 283, 412, 120, 141}, /* LOC_GRAVEYARD (European 147) 0.07, Japanese 0.60 */
    {120, 54, 0, 90, 128, 15, 0, 0, 0, 0, -97.1f, 1.5f, 1.000f, 0, 12, 280, 124, 283, 412, 120, 141}, /* LOC_WINDMILL (European 149) -0.08, Japanese 0.10 */
    {122, 55, 0, 105, 128, 15, 0, 0, 0, 0, -103.9f, 1.5f, 1.000f, 0, 12, 280, 124, 282, 412, 120, 141}, /* LOC_STONE_PILLAR (European 151) 0.04, Japanese 0.54 */
    {124, 56, 0, 120, 128, 15, 0, 0, 0, 0, -82.9f, 2.0f, 1.000f, 0, 12, 280, 124, 282, 412, 120, 141}, /* LOC_EAST_ARENA (European 153) -0.02, Japanese 0.30 */
    {126, 57, 0, 135, 128, 15, 0, 0, 0, 0, -83.0f, 2.0f, 1.000f, 0, 12, 280, 124, 282, 412, 120, 141}, /* LOC_EAST_REFLECTOR (European 155) -0.01, Japanese 0.27 */
    {127, 58, 128, 135, 128, 15, 0, 0, 0, 0, -84.0f, 2.5f, 1.000f, 0, 12, 280, 124, 283, 412, 120, 141}, /* LOC_WATERFALL (European 156) 0.04, Japanese 0.03 */
    {130, 59, 0, 165, 128, 15, 0, 0, 0, 0, -82.9f, 2.0f, 1.000f, 0, 12, 280, 124, 283, 412, 120, 141}, /* LOC_GONDOLA (European 159) -0.02, Japanese 0.06 */
    {131, 60, 128, 165, 128, 15, 0, 0, 0, 0, -81.8f, 2.0f, 1.000f, 0, 12, 280, 124, 284, 412, 120, 141}, /* LOC_WATER_TOWER (European 160) 0.05, Japanese 0.30 */
    {134, 61, 0, 195, 128, 15, 0, 0, 0, 0, -126.1f, 1.5f, 1.000f, 0, 12, 280, 124, 282, 412, 120, 141}, /* LOC_WEST_IDOL_STAIRS (European 163) 0.06, Japanese 0.15 */
    {144, 62, 0, 30, 128, 15, 0, 0, 0, 0, -85.0f, 0.5f, 1.000f, 0, 12, 280, 124, 283, 412, 120, 141}, /* LOC_TROLLEY_B (European 173) 0.07, Japanese 0.10 */
    {145, 63, 0, 45, 128, 15, 0, 0, 0, 0, -82.9f, 1.5f, 1.000f, 0, 12, 280, 124, 282, 412, 120, 141}, /* LOC_CRANE (European 174) 0.04, Japanese -0.04 */
    {146, 64, 128, 240, 128, 15, 0, 0, 0, 0, -82.9f, 1.0f, 1.000f, 0, 12, 280, 124, 283, 412, 120, 141}, /* LOC_SANDY_BEACH (European 175) 0.06, Japanese -0.01 */
    {152, 67, 192, 140, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 14, 212, 202, 221, 314, 182, 224}, /* OK (European 181) 0.11, Japanese 0.93 */
    {154, 68, 160, 0, 64, 20, 0, 0, 0, 0, -2.0f, 1.0f, 1.000f, -1, 14, 396, 202, 401, 640, 182, 224}, /* BACK (European 183) 0.20, Japanese 0.83 */
    {156, 69, 0, 110, 192, 15, 0, 0, 384, 15, 1.0f, -12.0f, 1.000f, -1, 14, 128, 8, 0, 0, 0, 0}, /* SELECT_SLOT (European 185) -0.03, Japanese -0.02 */
    {157, 69, 0, 125, 192, 15, 192, 0, 384, 15, 1.0f, -12.0f, 1.000f, -1, 14, 320, 8, 0, 0, 0, 0}, /* SELECT_SLOT (European 185) -0.03, Japanese -0.02 */
    {158, 65, 10, 75, 108, 15, 0, 0, 0, 0, -94.5f, 3.6f, 0.600f, -1, 14, 202, 80, 214, 312, 71, 110}, /* SLOT_1 (European 186) 0.08, Japanese 0.15 */
    {159, 66, 138, 75, 108, 15, 0, 0, 0, 0, -96.0f, 3.7f, 0.590f, -1, 14, 330, 80, 328, 426, 71, 110}, /* SLOT_2 (European 187) -0.03, Japanese 0.01 */
    {163, 67, 192, 140, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 16, 212, 202, 221, 314, 182, 224}, /* OK (European 191) 0.11, Japanese 0.93 */
    {165, 68, 160, 0, 64, 20, 0, 0, 0, 0, -2.0f, 1.0f, 1.000f, -1, 16, 396, 202, 401, 640, 182, 224}, /* BACK (European 193) 0.20, Japanese 0.83 */
    {167, 70, 0, 170, 192, 15, 0, 0, 384, 15, 0.0f, 2.5f, 1.000f, -1, 16, 129, 8, 0, 0, 0, 0}, /* SELECT_LOAD (European 195) 0.00, Japanese 0.01 */
    {168, 70, 0, 185, 192, 15, 190, 0, 384, 15, 0.0f, 2.5f, 1.000f, -1, 16, 319, 8, 0, 0, 0, 0}, /* SELECT_LOAD (European 195) 0.00, Japanese 0.01 */
    {172, 71, 0, 0, 256, 30, 0, 0, 0, 0, -41.5f, 0.5f, 1.000f, -1, 19, 192, 70, 214, 426, 70, 130}, /* NO_CARD (European 200) -0.09, Japanese 0.04 */
    {173, 72, 128, 0, 128, 20, 0, 0, 0, 0, 1.0f, 1.0f, 1.000f, -1, 19, 256, 202, 0, 640, 182, 224}, /* BACK (European 201) 0.20, Japanese 0.83 */
    {177, 73, 0, 60, 256, 15, 0, 0, 0, 0, -42.0f, 1.0f, 1.000f, -1, 20, 192, 80, 214, 426, 71, 110}, /* NO_SAVE_DATA (European 205) 0.02, Japanese 0.02 */
    {178, 72, 128, 0, 128, 20, 0, 0, 0, 0, 1.0f, 1.0f, 1.000f, -1, 20, 256, 202, 0, 640, 182, 224}, /* BACK (European 206) 0.20, Japanese 0.83 */
    {186, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 22, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 210) 0.10, Japanese 0.01 */
    {187, 74, 0, 235, 128, 15, 0, 0, 0, 0, -63.0f, -0.5f, 1.000f, -1, 22, 256, 8, 0, 640, 0, 38}, /* LOADING (European 211) 0.05, Japanese 0.16 */
    {190, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f, 1.000f, -1, 23, 180, 202, 0, 245, 182, 224}, /* YES (European 214) 0.27, Japanese 0.50 */
    {191, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.5f, 1.0f, 1.000f, -1, 23, 364, 202, 395, 640, 182, 224}, /* NO (European 215) -0.08, Japanese 0.52 */
    {194, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f, 1.000f, -1, 24, 180, 202, 0, 245, 182, 224}, /* YES (European 218) 0.27, Japanese 0.50 */
    {195, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.5f, 1.0f, 1.000f, -1, 24, 364, 202, 395, 640, 182, 224}, /* NO (European 219) -0.08, Japanese 0.52 */
    {196, 75, 0, 200, 192, 20, 0, 0, 0, 0, -8.0f, -1.5f, 1.000f, -1, 25, 224, 130, 0, 640, 110, 170}, /* SAVE_Q (European 220) 0.66, Japanese 0.58 */
    {201, 71, 0, 0, 256, 30, 0, 0, 0, 0, -41.5f, 0.5f, 1.000f, -1, 28, 192, 70, 214, 426, 70, 130}, /* NO_CARD (European 224) -0.09, Japanese 0.04 */
    {202, 72, 128, 0, 128, 20, 0, 0, 0, 0, 1.0f, 1.0f, 1.000f, -1, 28, 256, 202, 0, 640, 182, 224}, /* BACK (European 225) 0.20, Japanese 0.83 */
    {206, 76, 0, 30, 256, 30, 0, 0, 0, 0, -41.5f, 0.0f, 1.000f, -1, 29, 192, 62, 214, 426, 62, 92}, /* NO_SPACE (European 229) 0.10, Japanese 0.06 */
    {207, 77, 0, 220, 256, 15, 0, 0, 0, 0, -41.0f, -0.5f, 1.000f, -1, 29, 192, 92, 214, 426, 92, 122}, /* NEED_360 (European 230) -0.01, Japanese 0.12 */
    {208, 72, 128, 0, 128, 20, 0, 0, 0, 0, 1.0f, 1.0f, 1.000f, -1, 29, 256, 202, 0, 640, 182, 224}, /* BACK (European 231) 0.20, Japanese 0.83 */
    {212, 67, 192, 140, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 30, 212, 202, 221, 314, 182, 224}, /* OK (European 235) 0.11, Japanese 0.93 */
    {214, 68, 160, 0, 64, 20, 0, 0, 0, 0, -2.0f, 1.0f, 1.000f, -1, 30, 396, 202, 401, 640, 182, 224}, /* BACK (European 237) 0.20, Japanese 0.83 */
    {216, 78, 0, 140, 192, 15, 0, 0, 384, 15, 0.0f, 2.5f, 1.000f, -1, 30, 129, 8, 0, 0, 0, 0}, /* SELECT_SAVE (European 239) 0.02, Japanese 0.06 */
    {217, 78, 0, 155, 192, 15, 190, 0, 384, 15, 0.0f, 2.5f, 1.000f, -1, 30, 319, 8, 0, 0, 0, 0}, /* SELECT_SAVE (European 239) 0.02, Japanese 0.06 */
    {219, 79, 0, 195, 256, 45, 0, 0, 0, 0, -42.0f, 0.0f, 1.000f, -1, 32, 192, 62, 214, 426, 62, 152}, /* OVERWRITE (European 242) 0.10, Japanese 0.16 */
    {221, 80, 0, 90, 256, 45, 0, 0, 0, 0, 1.0f, 1.0f, 1.000f, -1, 33, 192, 62, 214, 426, 62, 152}, /* NOT_FORMATTED (European 244) 0.19, Japanese 0.07 */
    {225, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 34, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 248) 0.10, Japanese 0.01 */
    {226, 81, 128, 235, 128, 15, 0, 0, 0, 0, -63.5f, -0.5f, 1.000f, -1, 34, 256, 8, 0, 640, 0, 38}, /* FORMATTING (European 249) 0.07, Japanese 0.11 */
    {230, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 35, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 253) 0.10, Japanese 0.01 */
    {231, 82, 128, 220, 128, 15, 0, 0, 0, 0, -65.0f, -0.5f, 1.000f, -1, 35, 256, 8, 0, 640, 0, 38}, /* SAVING (European 254) 0.07, Japanese 0.14 */
    {235, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f, 1.000f, -1, 37, 192, 62, 214, 426, 62, 152}, /* DO_NOT_REMOVE (European 258) 0.10, Japanese 0.01 */
    {236, 38, 0, 220, 128, 15, 0, 0, 0, 0, -63.0f, -0.5f, 1.000f, -1, 37, 256, 8, 0, 640, 0, 38}, /* ACCESSING (European 259) 0.11, Japanese 0.07 */
    {238, 83, 0, 240, 256, 15, 0, 0, 0, 0, -1.5f, 1.0f, 1.000f, -1, 38, 192, 80, 214, 426, 71, 110}, /* FILE_SAVED (European 261) 0.03, Japanese -0.01 */
    {241, 84, 0, 160, 128, 20, 0, 0, 0, 0, -65.5f, 0.0f, 1.000f, -1, 39, 180, 202, 0, 301, 182, 224}, /* RESUME_GAME (European 264) 0.24, Japanese 0.66 */
    {242, 85, 0, 180, 128, 20, 0, 0, 0, 0, -64.5f, 0.0f, 1.000f, -1, 39, 332, 202, 339, 640, 182, 224}, /* END_GAME (European 265) 0.06, Japanese 0.52 */
    {246, 86, 0, 90, 256, 30, 0, 0, 0, 0, 0.0f, -0.5f, 1.000f, -1, 40, 192, 70, 214, 426, 70, 130}, /* GAME_WILL_END (European 269) 0.03, Japanese 0.10 */
    {247, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f, 1.000f, -1, 40, 180, 202, 0, 245, 182, 224}, /* YES (European 270) 0.27, Japanese 0.50 */
    {248, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.5f, 1.0f, 1.000f, -1, 40, 364, 202, 395, 640, 182, 224}, /* NO (European 271) -0.08, Japanese 0.52 */
    {252, 87, 0, 0, 256, 15, 0, 0, 0, 0, -31.0f, 1.0f, 1.000f, -1, 41, 192, 80, 214, 426, 71, 110}, /* SAVE_FAILED (European 275) 0.06, Japanese -0.02 */
    {253, 72, 128, 0, 128, 20, 0, 0, 0, 0, 1.0f, 1.0f, 1.000f, -1, 41, 256, 202, 0, 640, 182, 224}, /* BACK (European 276) 0.20, Japanese 0.83 */
    {257, 88, 0, 135, 256, 15, 0, 0, 0, 0, -41.5f, 1.0f, 1.000f, -1, 42, 192, 80, 214, 426, 71, 110}, /* FORMAT_FAILED (European 280) 0.05, Japanese 0.06 */
    {258, 72, 128, 0, 128, 20, 0, 0, 0, 0, 1.0f, 1.0f, 1.000f, -1, 42, 256, 202, 0, 640, 182, 224}, /* BACK (European 281) 0.20, Japanese 0.83 */
    {262, 89, 0, 105, 256, 15, 0, 0, 0, 0, -31.5f, 1.0f, 1.000f, -1, 43, 192, 80, 214, 426, 71, 110}, /* LOAD_FAILED (European 285) 0.10, Japanese 0.09 */
    {263, 72, 128, 0, 128, 20, 0, 0, 0, 0, 1.0f, 1.0f, 1.000f, -1, 43, 256, 202, 0, 640, 182, 224}, /* BACK (European 286) 0.20, Japanese 0.83 */
    {267, 90, 0, 60, 256, 30, 0, 0, 0, 0, -41.5f, 0.0f, 1.000f, -1, 44, 192, 70, 214, 426, 70, 130}, /* NO_ACCESS (European 290) 0.08, Japanese -0.02 */
    {268, 72, 128, 0, 128, 20, 0, 0, 0, 0, 1.0f, 1.0f, 1.000f, -1, 44, 256, 202, 0, 640, 182, 224}, /* BACK (European 291) 0.20, Japanese 0.83 */
    {271, 91, 0, 0, 128, 20, 0, 0, 0, 0, 27.0f, 0.5f, 1.000f, -1, 53, 40, 40, 0, 640, 20, 60}, /* OPTIONS (European 294) 0.38, Japanese 0.65 */
    {272, 92, 128, 0, 128, 20, 0, 0, 0, 0, 28.0f, 1.0f, 1.000f, -1, 53, 40, 60, 0, 640, 60, 95}, /* PAUSE_BACK (European 295) 0.20, Japanese 0.83 */
    {273, 93, 0, 180, 128, 20, 0, 0, 0, 0, 0.0f, 0.5f, 1.000f, -1, 53, 40, 110, 0, 640, 95, 150}, /* END_GAME (European 296) 0.12, Japanese 0.52 */
    {276, 94, 0, 0, 128, 20, 0, 0, 0, 0, 0.0f, 0.5f, 1.000f, -1, 55, 40, 40, 0, 258, 20, 62}, /* OPTIONS (European 299) 0.25, Japanese 0.65 */
    /* row 277 (FILM_EFFECT) left out: the sheet says "natural sound effects, not noise level" */
    {280, 96, 0, 235, 32, 20, 0, 0, 0, 0, -4.5f, 0.5f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_0 (European 303) 0.82, Japanese 0.80 */
    {281, 97, 32, 235, 32, 20, 0, 0, 0, 0, -4.5f, -0.5f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_1 (European 304) 0.82, Japanese 0.79 */
    {282, 98, 64, 235, 32, 20, 0, 0, 0, 0, -4.0f, 0.5f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_2 (European 305) 0.76, Japanese 0.83 */
    {283, 99, 96, 235, 32, 20, 0, 0, 0, 0, -4.5f, 0.0f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_3 (European 306) 0.79, Japanese 0.90 */
    {284, 100, 128, 235, 32, 20, 0, 0, 0, 0, -3.5f, -0.5f, 1.000f, -1, 55, 436, 45, 0, 0, 0, 0}, /* DIGIT_4 (European 307) 0.83, Japanese 0.90 */
    {285, 101, 0, 40, 128, 20, 0, 0, 0, 0, 43.0f, 0.5f, 1.000f, -1, 55, 256, 65, 0, 378, 65, 85}, /* SOUND (European 308) 0.04, Japanese 0.67 */
    {288, 102, 16, 60, 96, 20, 0, 0, 0, 0, -15.0f, 1.5f, 1.000f, -1, 55, 404, 65, 403, 501, 65, 85}, /* STEREO (European 311) 0.17, Japanese 0.75 */
    {289, 103, 144, 60, 96, 20, 0, 0, 0, 0, 4.5f, 1.5f, 1.000f, -1, 55, 404, 65, 409, 496, 65, 85}, /* MONO (European 312) 0.24, Japanese 0.67 */
    {290, 104, 0, 140, 160, 20, 0, 0, 0, 0, 33.0f, 0.5f, 1.000f, -1, 55, 224, 85, 0, 378, 85, 105}, /* VIBRATION (European 313) 0.28, Japanese 0.63 */
    {293, 13, 0, 160, 64, 19, 0, 0, 0, 0, -32.0f, 1.0f, 1.000f, -1, 55, 419, 85, 403, 501, 85, 104}, /* ACTIVATE (European 316) 0.63, Japanese 0.58 */
    {294, 14, 64, 160, 64, 19, 0, 0, 0, 0, -31.5f, 5.1f, 0.547f, -1, 55, 420, 85, 403, 501, 85, 104}, /* DEACTIVATE (European 317) 0.49, Japanese 0.47 */
    {295, 105, 128, 208, 128, 20, 0, 0, 0, 0, -63.0f, -1.5f, 1.000f, -1, 55, 256, 105, 0, 378, 105, 125}, /* HOLD_TYPE (European 318) 0.27, Japanese 0.61 */
    {298, 106, 160, 235, 32, 20, 0, 0, 0, 0, -5.0f, 0.5f, 1.000f, -1, 55, 436, 105, 0, 0, 0, 0}, /* VAL_A (European 321) 0.84, Japanese 0.93 */
    {299, 107, 192, 235, 32, 20, 0, 0, 0, 0, -5.0f, 0.0f, 1.000f, -1, 55, 436, 105, 0, 0, 0, 0}, /* VAL_B (European 322) 0.80, Japanese 0.79 */
    {300, 108, 30, 20, 132, 20, 0, 0, 0, 0, -124.0f, 3.6f, 0.637f, -1, 55, 254, 125, 0, 640, 125, 145}, /* BUTTON_CONFIG (European 323) 0.37, Japanese 0.64 */
    {301, 109, 0, 100, 128, 20, 0, 0, 0, 0, 5.0f, 0.0f, 1.000f, -1, 55, 256, 145, 0, 640, 145, 165}, /* BRIGHTNESS (European 324) 0.48, Japanese 0.79 */
    {302, 110, 128, 230, 128, 20, 0, 0, 0, 0, 1.0f, -0.5f, 1.000f, -1, 55, 256, 165, 0, 378, 165, 193}, /* PLAYERS (European 325) 0.22, Japanese 0.41 */
    {305, 125, 0, 230, 64, 20, 0, 0, 0, 0, 11.5f, 0.5f, 1.000f, -1, 55, 420, 165, 0, 0, 0, 0}, /* PLAYERS_1 (European 328) 0.27, Japanese 0.40 */
    {306, 126, 64, 230, 64, 20, 0, 0, 0, 0, 11.5f, 0.5f, 1.000f, -1, 55, 420, 165, 0, 0, 0, 0}, /* PLAYERS_2 (European 329) 0.47, Japanese 0.41 */
    {309, 68, 160, 0, 64, 20, 0, 0, 0, 0, -2.0f, 1.0f, 1.000f, -1, 55, 304, 202, 309, 640, 194, 224}, /* BACK (European 332) 0.20, Japanese 0.83 */
    {312, 111, 30, 20, 132, 20, 0, 0, 0, 0, -61.5f, 3.6f, 0.637f, -1, 56, 40, 40, 0, 232, 20, 64}, /* BUTTON_CONFIG (European 335) 0.23, Japanese 0.64 */
    {313, 112, 0, 120, 128, 20, 0, 0, 0, 0, 3.0f, -0.5f, 1.000f, -1, 56, 256, 50, 249, 380, 30, 78}, /* JUMP (European 336) 0.46, Japanese 0.68 */
    {314, 113, 128, 100, 128, 20, 0, 0, 0, 0, 3.0f, 1.0f, 1.000f, -1, 56, 256, 68, 0, 380, 64, 96}, /* ATTACK (European 337) 0.21, Japanese 0.68 */
    {315, 114, 128, 80, 128, 20, 0, 0, 0, 0, 45.0f, 1.5f, 1.000f, -1, 56, 256, 86, 0, 380, 78, 114}, /* ACTION (European 338) 0.29, Japanese 0.68 */
    {316, 115, 128, 120, 128, 20, 0, 0, 0, 0, 3.0f, 1.5f, 1.000f, -1, 56, 256, 104, 0, 380, 96, 132}, /* RELEASE (European 339) 0.24, Japanese 0.71 */
    {317, 116, 0, 140, 192, 20, 0, 0, 0, 0, -105.0f, 1.5f, 1.000f, -1, 56, 192, 122, 0, 380, 114, 156}, /* HOLD_HAND_CALL (European 340) 0.08, Japanese 0.44 */
    {318, 117, 128, 40, 128, 20, 0, 0, 0, 0, 44.0f, 1.0f, 1.000f, -1, 56, 256, 140, 0, 380, 132, 165}, /* ZOOM (European 341) 0.29, Japanese 0.66 */
    {367, 67, 192, 140, 64, 20, 0, 0, 0, 0, -4.0f, 1.0f, 1.000f, -1, 56, 224, 170, 0, 287, 165, 210}, /* OK (European 390) 0.11, Japanese 0.93 */
    {368, 118, 0, 220, 96, 20, 0, 0, 0, 0, 7.0f, 1.0f, 1.000f, -1, 56, 352, 170, 366, 640, 165, 210}, /* DEFAULT (European 391) 0.28, Japanese 0.72 */
    {371, 119, 0, 100, 128, 20, 0, 0, 0, 0, -0.5f, -0.5f, 1.000f, -1, 57, 40, 40, 0, 640, 20, 80}, /* BRIGHTNESS (European 394) 0.32, Japanese 0.79 */
    {389, 120, 0, 200, 256, 20, 0, 0, 320, 20, -32.5f, 0.5f, 1.000f, -1, 57, 160, 145, 0, 0, 0, 0}, /* ADJUST_HINT (European 413) 0.46, Japanese 0.78 */
    {390, 120, 0, 80, 64, 20, 256, 0, 320, 20, -32.5f, 0.5f, 1.000f, -1, 57, 416, 145, 0, 0, 0, 0}, /* ADJUST_HINT (European 413) 0.46, Japanese 0.78 */
    {391, 121, 128, 220, 64, 20, 0, 0, 0, 0, -17.5f, 1.0f, 1.000f, -1, 57, 60, 123, 0, 122, 106, 163}, /* DARK (European 414) 0.08, Japanese 0.79 */
    {392, 122, 192, 220, 64, 20, 0, 0, 0, 0, -18.0f, 0.0f, 1.000f, -1, 57, 516, 123, 518, 640, 106, 163}, /* LIGHT (European 415) 0.25, Japanese 0.81 */
    {393, 67, 192, 140, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f, 1.000f, -1, 57, 232, 202, 241, 295, 182, 224}, /* OK (European 416) 0.11, Japanese 0.93 */
    {395, 118, 0, 220, 128, 20, 0, 0, 0, 0, -6.0f, 1.0f, 1.000f, -1, 57, 380, 202, 381, 640, 182, 224}, /* DEFAULT (European 418) 0.28, Japanese 0.72 */
    {400, 123, 0, 120, 256, 40, 0, 0, 0, 0, 1.5f, 1.5f, 1.000f, -1, 58, 192, 100, 0, 640, 60, 171}, /* GAME_WILL_END (European 423) 0.04, Japanese 0.25 */
    {401, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f, 1.000f, -1, 58, 180, 202, 0, 245, 182, 224}, /* YES (European 424) 0.27, Japanese 0.50 */
    {402, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.5f, 1.0f, 1.000f, -1, 58, 364, 202, 395, 640, 182, 224}, /* NO (European 425) -0.08, Japanese 0.52 */
    {405, 124, 0, 200, 256, 20, 0, 0, 0, 0, -20.5f, -1.0f, 1.000f, -1, 59, 192, 110, 0, 640, 90, 150}, /* CONTINUE_Q (European 428) 0.61, Japanese 0.55 */
    {406, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f, 1.000f, -1, 59, 180, 202, 0, 245, 182, 224}, /* YES (European 429) 0.27, Japanese 0.50 */
    {407, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.5f, 1.0f, 1.000f, -1, 59, 364, 202, 395, 640, 182, 224}, /* NO (European 430) -0.08, Japanese 0.52 */
};
/* clang-format on */

#define MT_ROWS(a) (int)(sizeof(a) / sizeof((a)[0]))

const UiMenuTextDisc ui_menu_text_discs[] = {
    {ICO_REGION_NTSC, ui_menu_text_rows_ntsc, MT_ROWS(ui_menu_text_rows_ntsc), UI_LANG_EN},
    {ICO_REGION_AUG6, ui_menu_text_rows_aug6, MT_ROWS(ui_menu_text_rows_aug6), UI_LANG_EN},
    {ICO_REGION_JUN26, ui_menu_text_rows_jun26, MT_ROWS(ui_menu_text_rows_jun26), UI_LANG_EN},
    {ICO_REGION_JPN, ui_menu_text_rows_jpn, MT_ROWS(ui_menu_text_rows_jpn), UI_LANG_EN},
    {ICO_REGION_KOR, ui_menu_text_rows_kor, MT_ROWS(ui_menu_text_rows_kor), UI_LANG_EN},
    {ICO_REGION_CN, ui_menu_text_rows_cn, MT_ROWS(ui_menu_text_rows_cn), UI_LANG_EN},
    /* the Mainland China disc (SCCS-40005): the host normalizes its extra
       warning layout and property into a tail slot so its regular menu rows
       match the Asian disc's (SCPS-55001) */
    {ICO_REGION_CHN, ui_menu_text_rows_cn, MT_ROWS(ui_menu_text_rows_cn), UI_LANG_EN},
};
const int ui_menu_text_disc_count = MT_ROWS(ui_menu_text_discs);
