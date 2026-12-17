/*
 * port/ui/menu_text_discs.c
 *
 * The game's menu words on the discs whose sheets are not the European
 * ones (menu_text.h UiMenuTextDisc): for each, which of its texProperty
 * rows shows which item of the European table (ui_menu_text_items), the
 * sprite's texel rectangle on the disc's sheet, and where the item's
 * English lettering moves to in it.  The port letters these rows only
 * while a community translation is in force (the translation's words in
 * the European English sheets' look); otherwise they keep the disc's own
 * texels.
 *
 * Written by tools/menu_text_rows.py table BASEROM <slug> (checked with
 * its check command), from the discs' boot ELFs (the rows) and the
 * Tex_menu01 sheets on the disc images (STGTTL.DF, COMMON.DF; nothing of
 * a disc is kept here): the rows were paired with the European ones
 * through the layouts of the same procedure, then each pair was checked
 * by eye, the European English rectangle beside the disc's; the comment
 * of a row is its item, the European row it was paired with and the
 * correlation of the two letterings (a hint only: the 2001 sheets' face
 * is not the European one), and on the 2001 discs that of the USA disc's
 * row of the same number.  dx, dy move the European English lettering
 * (the item's x[EN], y[EN]) so that its ink box sits where the disc's
 * sits in the rectangle: the left, centre or right edge by the item's
 * alignment, the box's vertical middle.
 *
 * A strip several sprites share (sw > 0): the USA disc breaks a few
 * sentences over two sprites, side by side (the memory card screens'
 * prompts, two 192-texel halves; the Brightness hint, 256 + 64 texels) or
 * one above the other (the boot's free space prompt, rows 3 and 4).  The
 * item is lettered once in a sw x sh strip, and the sprite shows the part
 * at (sx, sy).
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
 *   151, 152   SLOT 1 / SLOT 2 of the slot screen (mc04.tm2, no box): the
 *              European words ("MEMORY CARD slot 1") would fit the 80
 *              texels only at 0.44 of their size, a translation's smaller
 *              still
 *   175        "This file will be loaded. Is this okay?" (no European row)
 *   101 .. 139 the save preview's locations the European sheets leave blank
 *              (Altar, Spiral Stairs, Warehouse, ...)
 *   the button glyphs, arrows, rulers, panels as on the European disc
 * The June 2001 demo's sheets ask for 400KB where the European words say
 * 360KB: its rows 2, 3, 4 and 199 are left out (the translations say 360).
 */
#include "menu_text.h"

#include "../core/region.h" /* ICO_REGION_NTSC, ICO_REGION_AUG6, ICO_REGION_JUN26 */
#include "strings.h"        /* UI_LANG_EN */

/* clang-format off */
/* {row, item, u, v, w, h, sx, sy, sw, sh, dx, dy} */

/* the USA disc (SCUS-97113) */
const UiMenuTextDiscRow ui_menu_text_rows_ntsc[] = {
    {1, 7, 0, 0, 256, 30, 0, 0, 0, 0, -64.5f, -7.5f}, /* NO_CARD (European 38) -0.00 */
    {2, 8, 0, 60, 256, 45, 0, 0, 0, 0, -64.0f, 0.0f}, /* NEED_START (European 39) 0.42 */
    {3, 9, 0, 30, 256, 30, 0, 0, 256, 75, -63.5f, -0.5f}, /* NO_SPACE_START (European 40) 0.25 */
    {4, 9, 0, 60, 256, 45, 0, 30, 256, 75, -63.5f, -0.5f}, /* NO_SPACE_START (European 40) 0.25 */
    {5, 10, 128, 160, 64, 20, 0, 0, 0, 0, 1.5f, 0.5f}, /* YES (European 41) 0.65 */
    {6, 11, 192, 160, 64, 20, 0, 0, 0, 0, 3.5f, 0.5f}, /* NO (European 42) 0.68 */
    {7, 12, 0, 140, 256, 20, 0, 0, 0, 0, 62.5f, 0.0f}, /* VIBRATION (European 43) 0.69 */
    {8, 13, 0, 160, 64, 20, 0, 0, 0, 0, -33.0f, -0.5f}, /* ACTIVATE (European 44) 0.66 */
    {9, 14, 64, 160, 64, 20, 0, 0, 0, 0, -31.5f, 0.0f}, /* DEACTIVATE (European 45) 0.58 */
    {14, 15, 128, 120, 128, 20, 0, 0, 0, 0, 0.0f, 0.0f}, /* CONTINUE (European 49) 0.60 */
    {15, 16, 0, 120, 128, 20, 0, 0, 0, 0, -25.5f, -0.5f}, /* NEW_GAME (European 50) 0.76 */
    {16, 16, 0, 120, 128, 20, 0, 0, 0, 0, -25.5f, -0.5f}, /* NEW_GAME (European 51) 0.76 */
    {17, 17, 208, 110, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f}, /* DIGIT_1 (European 52) 0.59 */
    {18, 18, 208, 125, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_2 (European 53) 0.52 */
    {19, 19, 208, 140, 16, 15, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_3 (European 54) 0.35 */
    {20, 20, 208, 155, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_4 (European 55) 0.56 */
    {21, 21, 208, 170, 16, 15, 0, 0, 0, 0, -2.5f, -1.5f}, /* DIGIT_5 (European 56) 0.24 */
    {22, 22, 208, 185, 16, 15, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_6 (European 57) 0.40 */
    {23, 23, 240, 110, 16, 15, 0, 0, 0, 0, -2.0f, -1.0f}, /* DIGIT_7 (European 58) 0.77 */
    {24, 24, 240, 125, 16, 15, 0, 0, 0, 0, -1.5f, -1.0f}, /* DIGIT_8 (European 59) 0.45 */
    {25, 25, 240, 140, 16, 15, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_9 (European 60) 0.42 */
    {26, 26, 224, 170, 27, 15, 0, 0, 0, 0, -1.5f, -0.5f}, /* DIGIT_10 (European 61) 0.59 */
    {27, 27, 192, 110, 16, 15, 0, 0, 0, 0, -1.5f, 0.0f}, /* DIGIT_1 (European 62) 0.76 */
    {28, 28, 192, 125, 16, 15, 0, 0, 0, 0, -2.0f, 0.0f}, /* DIGIT_2 (European 63) 0.64 */
    {29, 29, 192, 140, 16, 15, 0, 0, 0, 0, -3.0f, -0.5f}, /* DIGIT_3 (European 64) 0.44 */
    {30, 30, 192, 155, 16, 15, 0, 0, 0, 0, -2.5f, 0.0f}, /* DIGIT_4 (European 65) 0.77 */
    {31, 31, 192, 170, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f}, /* DIGIT_5 (European 66) 0.60 */
    {32, 32, 192, 185, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_6 (European 67) 0.58 */
    {33, 33, 224, 110, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_7 (European 68) 0.53 */
    {34, 34, 224, 125, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_8 (European 69) 0.49 */
    {35, 35, 224, 140, 16, 15, 0, 0, 0, 0, -2.5f, 0.0f}, /* DIGIT_9 (European 70) 0.64 */
    {36, 36, 224, 155, 27, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_10 (European 71) 0.68 */
    {37, 37, 0, 15, 256, 45, 0, 0, 0, 0, -43.0f, 0.0f}, /* DO_NOT_REMOVE (European 72) 0.18 */
    {38, 38, 0, 220, 128, 15, 0, 0, 0, 0, -64.0f, 0.0f}, /* ACCESSING (European 73) 0.57 */
    {39, 39, 129, 180, 11, 13, 0, 0, 0, 0, -4.5f, -1.5f}, /* COLON (European 74) 0.59 */
    {40, 39, 129, 180, 11, 13, 0, 0, 0, 0, -4.5f, -1.5f}, /* COLON (European 75) 0.59 */
    {41, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.5f}, /* DIGIT_1 (European 76) 0.78 */
    {42, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.5f}, /* DIGIT_2 (European 77) 0.61 */
    {43, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 78) 0.40 */
    {44, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.5f}, /* DIGIT_4 (European 79) 0.63 */
    {45, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 80) 0.49 */
    {46, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 81) 0.67 */
    {47, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 82) 0.79 */
    {48, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 83) 0.36 */
    {49, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 84) 0.56 */
    {50, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 85) 0.60 */
    {51, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.5f}, /* DIGIT_1 (European 86) 0.78 */
    {52, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.5f}, /* DIGIT_2 (European 87) 0.61 */
    {53, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 88) 0.40 */
    {54, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.5f}, /* DIGIT_4 (European 89) 0.63 */
    {55, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 90) 0.49 */
    {56, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 91) 0.67 */
    {57, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 92) 0.79 */
    {58, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 93) 0.36 */
    {59, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 94) 0.56 */
    {60, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 95) 0.60 */
    {61, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.5f}, /* DIGIT_1 (European 96) 0.78 */
    {62, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.5f}, /* DIGIT_2 (European 97) 0.61 */
    {63, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 98) 0.40 */
    {64, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.5f}, /* DIGIT_4 (European 99) 0.63 */
    {65, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 100) 0.49 */
    {66, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 101) 0.67 */
    {67, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 102) 0.79 */
    {68, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 103) 0.36 */
    {69, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 104) 0.56 */
    {70, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 105) 0.60 */
    {71, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.5f}, /* DIGIT_1 (European 106) 0.78 */
    {72, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.5f}, /* DIGIT_2 (European 107) 0.61 */
    {73, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 108) 0.40 */
    {74, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.5f}, /* DIGIT_4 (European 109) 0.63 */
    {75, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 110) 0.49 */
    {76, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 111) 0.67 */
    {77, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 112) 0.79 */
    {78, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 113) 0.36 */
    {79, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 114) 0.56 */
    {80, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 115) 0.60 */
    {81, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.5f}, /* DIGIT_1 (European 116) 0.78 */
    {82, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.5f}, /* DIGIT_2 (European 117) 0.61 */
    {83, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 118) 0.40 */
    {84, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.5f}, /* DIGIT_4 (European 119) 0.63 */
    {85, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 120) 0.49 */
    {86, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 121) 0.67 */
    {87, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 122) 0.79 */
    {88, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 123) 0.36 */
    {89, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 124) 0.56 */
    {90, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 125) 0.60 */
    {91, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.5f}, /* DIGIT_1 (European 126) 0.78 */
    {92, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.5f}, /* DIGIT_2 (European 127) 0.61 */
    {93, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 128) 0.40 */
    {94, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.5f}, /* DIGIT_4 (European 129) 0.63 */
    {95, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 130) 0.49 */
    {96, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 131) 0.67 */
    {97, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 132) 0.79 */
    {98, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 133) 0.36 */
    {99, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 134) 0.56 */
    {100, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 135) 0.60 */
    {104, 50, 128, 15, 128, 15, 0, 0, 0, 0, -31.5f, 0.5f}, /* LOC_OLD_BRIDGE (European 140) 0.31 */
    {106, 51, 128, 30, 128, 15, 0, 0, 0, 0, -45.0f, 0.5f}, /* LOC_TROLLEY_A (European 142) 0.36 */
    {109, 52, 128, 60, 128, 15, 0, 0, 0, 0, -52.0f, 0.0f}, /* LOC_MAIN_GATE (European 145) 0.58 */
    {110, 52, 128, 60, 128, 15, 0, 0, 0, 0, -52.0f, 0.0f}, /* LOC_MAIN_GATE (European 146) 0.58 */
    {111, 53, 0, 75, 128, 15, 0, 0, 0, 0, -33.5f, 0.0f}, /* LOC_GRAVEYARD (European 147) 0.62 */
    {113, 54, 0, 90, 128, 15, 0, 0, 0, 0, -55.0f, 0.0f}, /* LOC_WINDMILL (European 149) -0.01 */
    {115, 55, 0, 105, 128, 15, 0, 0, 0, 0, -45.0f, 0.0f}, /* LOC_STONE_PILLAR (European 151) 0.29 */
    {117, 56, 0, 120, 128, 15, 0, 0, 0, 0, -28.0f, 0.0f}, /* LOC_EAST_ARENA (European 153) 0.34 */
    {119, 57, 0, 135, 128, 15, 0, 0, 0, 0, -21.0f, 1.0f}, /* LOC_EAST_REFLECTOR (European 155) 0.24 */
    {120, 58, 128, 135, 128, 15, 0, 0, 0, 0, -38.0f, 0.0f}, /* LOC_WATERFALL (European 156) 0.21 */
    {123, 59, 0, 165, 128, 15, 0, 0, 0, 0, -43.0f, 0.0f}, /* LOC_GONDOLA (European 159) 0.31 */
    {124, 60, 128, 165, 128, 15, 0, 0, 0, 0, -21.0f, 0.5f}, /* LOC_WATER_TOWER (European 160) 0.34 */
    {127, 61, 0, 195, 128, 15, 0, 0, 0, 0, -63.5f, 0.5f}, /* LOC_WEST_IDOL_STAIRS (European 163) 0.12 */
    {137, 62, 0, 30, 128, 15, 0, 0, 0, 0, -42.0f, 0.5f}, /* LOC_TROLLEY_B (European 173) 0.39 */
    {138, 63, 0, 45, 128, 15, 0, 0, 0, 0, -54.0f, 0.0f}, /* LOC_CRANE (European 174) 0.55 */
    {139, 64, 128, 240, 128, 15, 0, 0, 0, 0, -22.0f, 0.5f}, /* LOC_SANDY_BEACH (European 175) 0.54 */
    {145, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f}, /* OK (European 181) 0.16 */
    {147, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f}, /* BACK (European 183) 0.40 */
    {149, 69, 0, 109, 192, 15, 0, 0, 384, 15, 0.5f, -14.0f}, /* SELECT_SLOT (European 185) -0.04 */
    {150, 69, 0, 125, 192, 15, 192, 0, 384, 15, 0.5f, -14.0f}, /* SELECT_SLOT (European 185) -0.04 */
    /* row 151 (SLOT_1) left out: the sheet says "SLOT 1 (80 texels: the European words fit at 0.44 of their size)" */
    /* row 152 (SLOT_2) left out: the sheet says "SLOT 2 (80 texels: the European words fit at 0.44 of their size)" */
    {156, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f}, /* OK (European 191) 0.16 */
    {158, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f}, /* BACK (European 193) 0.40 */
    {160, 70, 0, 170, 192, 15, 0, 0, 384, 15, -1.0f, 1.0f}, /* SELECT_LOAD (European 195) 0.46 */
    {161, 70, 0, 185, 192, 15, 190, 0, 384, 15, -1.0f, 1.0f}, /* SELECT_LOAD (European 195) 0.46 */
    {165, 71, 0, 0, 256, 30, 0, 0, 0, 0, -42.0f, 0.5f}, /* NO_CARD (European 200) -0.05 */
    {166, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 201) 0.40 */
    {170, 73, 0, 60, 256, 15, 0, 0, 0, 0, -44.0f, 0.0f}, /* NO_SAVE_DATA (European 205) 0.20 */
    {171, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 206) 0.40 */
    {179, 37, 0, 15, 256, 45, 0, 0, 0, 0, -43.0f, 0.0f}, /* DO_NOT_REMOVE (European 210) 0.18 */
    {180, 74, 0, 235, 128, 15, 0, 0, 0, 0, -63.0f, 0.0f}, /* LOADING (European 211) 0.53 */
    {183, 10, 144, 160, 96, 20, 0, 0, 0, 0, 16.5f, 1.0f}, /* YES (European 214) 0.59 */
    {184, 11, 144, 180, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f}, /* NO (European 215) 0.33 */
    {187, 10, 144, 160, 96, 20, 0, 0, 0, 0, 16.5f, 1.0f}, /* YES (European 218) 0.59 */
    {188, 11, 144, 180, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f}, /* NO (European 219) 0.33 */
    {189, 75, 0, 200, 192, 20, 0, 0, 0, 0, -9.5f, -1.5f}, /* SAVE_Q (European 220) 0.74 */
    {193, 71, 0, 0, 256, 30, 0, 0, 0, 0, -42.0f, 0.5f}, /* NO_CARD (European 224) -0.05 */
    {194, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 225) 0.40 */
    {198, 76, 0, 30, 256, 30, 0, 0, 0, 0, -39.5f, 0.5f}, /* NO_SPACE (European 229) 0.27 */
    {199, 77, 0, 220, 256, 15, 0, 0, 0, 0, -42.0f, -0.5f}, /* NEED_360 (European 230) 0.23 */
    {200, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 231) 0.40 */
    {204, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f}, /* OK (European 235) 0.16 */
    {206, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f}, /* BACK (European 237) 0.40 */
    {208, 78, 0, 140, 192, 15, 0, 0, 384, 15, -0.5f, 1.0f}, /* SELECT_SAVE (European 239) 0.09 */
    {209, 78, 0, 155, 192, 15, 190, 0, 384, 15, -0.5f, 1.0f}, /* SELECT_SAVE (European 239) 0.09 */
    {211, 79, 0, 195, 256, 45, 0, 0, 0, 0, -43.0f, 1.0f}, /* OVERWRITE (European 242) 0.33 */
    {213, 80, 0, 90, 256, 45, 0, 0, 0, 0, -1.5f, 1.5f}, /* NOT_FORMATTED (European 244) 0.29 */
    {217, 37, 0, 15, 256, 45, 0, 0, 0, 0, -43.0f, 0.0f}, /* DO_NOT_REMOVE (European 248) 0.18 */
    {218, 81, 128, 235, 128, 15, 0, 0, 0, 0, -62.5f, 0.0f}, /* FORMATTING (European 249) 0.31 */
    {222, 37, 0, 15, 256, 45, 0, 0, 0, 0, -43.0f, 0.0f}, /* DO_NOT_REMOVE (European 253) 0.18 */
    {223, 82, 128, 220, 128, 15, 0, 0, 0, 0, -63.0f, -0.5f}, /* SAVING (European 254) 0.63 */
    {227, 37, 0, 15, 256, 45, 0, 0, 0, 0, -43.0f, 0.0f}, /* DO_NOT_REMOVE (European 258) 0.18 */
    {228, 38, 0, 220, 128, 15, 0, 0, 0, 0, -64.0f, 0.0f}, /* ACCESSING (European 259) 0.57 */
    {230, 83, 0, 240, 256, 15, 0, 0, 0, 0, -2.0f, 2.0f}, /* FILE_SAVED (European 261) 0.66 */
    {233, 84, 0, 160, 128, 20, 0, 0, 0, 0, -64.0f, 0.5f}, /* RESUME_GAME (European 264) 0.36 */
    {234, 85, 0, 180, 128, 20, 0, 0, 0, 0, -63.5f, 1.5f}, /* END_GAME (European 265) 0.20 */
    {238, 86, 0, 90, 256, 30, 0, 0, 0, 0, -2.0f, -0.5f}, /* GAME_WILL_END (European 269) 0.30 */
    {239, 10, 144, 160, 96, 20, 0, 0, 0, 0, 16.5f, 1.0f}, /* YES (European 270) 0.59 */
    {240, 11, 144, 180, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f}, /* NO (European 271) 0.33 */
    {244, 87, 0, 0, 256, 15, 0, 0, 0, 0, -31.0f, 1.0f}, /* SAVE_FAILED (European 275) 0.47 */
    {245, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 276) 0.40 */
    {249, 88, 0, 135, 256, 15, 0, 0, 0, 0, -41.5f, 1.0f}, /* FORMAT_FAILED (European 280) 0.27 */
    {250, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 281) 0.40 */
    {254, 89, 0, 180, 256, 15, 0, 0, 0, 0, -32.0f, 1.5f}, /* LOAD_FAILED (European 285) 0.18 */
    {255, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 286) 0.40 */
    {259, 90, 0, 60, 256, 30, 0, 0, 0, 0, -42.5f, 0.5f}, /* NO_ACCESS (European 290) 0.28 */
    {260, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 291) 0.40 */
    {263, 91, 0, 0, 128, 20, 0, 0, 0, 0, 22.0f, 0.5f}, /* OPTIONS (European 294) 0.53 */
    {264, 92, 128, 0, 128, 20, 0, 0, 0, 0, 34.0f, 1.0f}, /* PAUSE_BACK (European 295) 0.40 */
    {265, 93, 0, 180, 128, 20, 0, 0, 0, 0, 9.0f, 2.0f}, /* END_GAME (European 296) 0.31 */
    {268, 94, 0, 0, 128, 20, 0, 0, 0, 0, 0.0f, 0.5f}, /* OPTIONS (European 299) 0.38 */
    {269, 101, 0, 40, 128, 20, 0, 0, 0, 0, 17.0f, 0.0f}, /* SOUND (European 308) 0.48 */
    {272, 102, 20, 60, 88, 20, 0, 0, 0, 0, -20.5f, 0.5f}, /* STEREO (European 311) 0.57 */
    {273, 103, 148, 60, 88, 20, 0, 0, 0, 0, 0.5f, 1.0f}, /* MONO (European 312) 0.57 */
    {274, 104, 64, 140, 128, 20, 0, 0, 0, 0, -9.0f, 0.0f}, /* VIBRATION (European 313) 0.47 */
    {277, 13, 0, 160, 64, 20, 0, 0, 0, 0, -33.0f, -0.5f}, /* ACTIVATE (European 316) 0.66 */
    {278, 14, 64, 160, 64, 20, 0, 0, 0, 0, -31.5f, 0.0f}, /* DEACTIVATE (European 317) 0.58 */
    {279, 108, 30, 20, 132, 20, 0, 0, 0, 0, -131.0f, 1.0f}, /* BUTTON_CONFIG (European 323) 0.41 */
    {280, 109, 0, 100, 128, 20, 0, 0, 0, 0, 1.0f, 0.0f}, /* BRIGHTNESS (European 324) 0.62 */
    {281, 68, 128, 0, 128, 20, 0, 0, 0, 0, 34.0f, 1.0f}, /* BACK (European 332) 0.40 */
    {284, 111, 30, 20, 132, 20, 0, 0, 0, 0, -62.5f, 1.0f}, /* BUTTON_CONFIG (European 335) 0.27 */
    {285, 112, 0, 120, 128, 20, 0, 0, 0, 0, 6.0f, -0.5f}, /* JUMP (European 336) 0.60 */
    {286, 113, 128, 100, 128, 20, 0, 0, 0, 0, 3.0f, 0.0f}, /* ATTACK (European 337) 0.52 */
    {287, 114, 64, 80, 192, 20, 0, 0, 0, 0, 112.0f, 1.5f}, /* ACTION (European 338) 0.41 */
    {288, 115, 128, 120, 128, 20, 0, 0, 0, 0, 2.0f, 1.5f}, /* RELEASE (European 339) 0.63 */
    {289, 116, 0, 140, 192, 20, 0, 0, 0, 0, -106.0f, 0.5f}, /* HOLD_HAND_CALL (European 340) 0.44 */
    {290, 117, 128, 40, 128, 20, 0, 0, 0, 0, 45.0f, 0.5f}, /* ZOOM (European 341) 0.57 */
    {339, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f}, /* OK (European 390) 0.16 */
    {340, 118, 0, 220, 128, 20, 0, 0, 0, 0, 18.0f, 0.5f}, /* DEFAULT (European 391) 0.49 */
    {343, 119, 0, 100, 128, 20, 0, 0, 0, 0, 0.0f, -0.5f}, /* BRIGHTNESS (European 394) 0.48 */
    {361, 120, 0, 200, 256, 20, 0, 0, 320, 20, -33.0f, 0.5f}, /* ADJUST_HINT (European 413) 0.54 */
    {362, 120, 0, 80, 64, 20, 256, 0, 320, 20, -33.0f, 0.5f}, /* ADJUST_HINT (European 413) 0.54 */
    {363, 121, 128, 220, 64, 20, 0, 0, 0, 0, -17.5f, 1.5f}, /* DARK (European 414) 0.42 */
    {364, 122, 192, 220, 64, 20, 0, 0, 0, 0, -17.5f, 1.0f}, /* LIGHT (European 415) 0.39 */
    {365, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f}, /* OK (European 416) 0.16 */
    {367, 118, 0, 220, 128, 20, 0, 0, 0, 0, 18.0f, 0.5f}, /* DEFAULT (European 418) 0.49 */
    {372, 123, 0, 120, 256, 40, 0, 0, 0, 0, 0.0f, 1.5f}, /* GAME_WILL_END (European 423) 0.62 */
    {373, 10, 144, 160, 96, 20, 0, 0, 0, 0, 16.5f, 1.0f}, /* YES (European 424) 0.59 */
    {374, 11, 144, 180, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f}, /* NO (European 425) 0.33 */
    {377, 124, 0, 200, 256, 20, 0, 0, 0, 0, -21.0f, -1.0f}, /* CONTINUE_Q (European 428) 0.77 */
    {378, 10, 144, 160, 96, 20, 0, 0, 0, 0, 16.5f, 1.0f}, /* YES (European 429) 0.59 */
    {379, 11, 144, 180, 96, 20, 0, 0, 0, 0, 17.5f, 1.0f}, /* NO (European 430) 0.33 */
};

/* the August 2001 preview */
const UiMenuTextDiscRow ui_menu_text_rows_aug6[] = {
    {1, 7, 0, 0, 256, 30, 0, 0, 0, 0, -64.0f, -7.5f}, /* NO_CARD (European 38) -0.01, USA -0.00 */
    {2, 8, 0, 60, 256, 45, 0, 0, 0, 0, -64.5f, 0.0f}, /* NEED_START (European 39) 0.40, USA 0.82 */
    {3, 9, 0, 30, 256, 30, 0, 0, 256, 75, -64.0f, -0.5f}, /* NO_SPACE_START (European 40) 0.21, USA 0.23 */
    {4, 9, 0, 60, 256, 45, 0, 30, 256, 75, -64.0f, -0.5f}, /* NO_SPACE_START (European 40) 0.21, USA 0.23 */
    {5, 10, 128, 160, 64, 20, 0, 0, 0, 0, 1.5f, 0.5f}, /* YES (European 41) 0.65, USA 0.99 */
    {6, 11, 192, 160, 64, 20, 0, 0, 0, 0, 3.5f, 0.5f}, /* NO (European 42) 0.67, USA 0.99 */
    {7, 12, 0, 140, 256, 20, 0, 0, 0, 0, 62.5f, 0.0f}, /* VIBRATION (European 43) 0.69, USA 0.98 */
    {8, 13, 0, 160, 64, 20, 0, 0, 0, 0, -33.0f, -0.5f}, /* ACTIVATE (European 44) 0.66, USA 0.99 */
    {9, 14, 64, 160, 64, 20, 0, 0, 0, 0, -31.5f, 0.0f}, /* DEACTIVATE (European 45) 0.58, USA 0.98 */
    {14, 15, 128, 120, 128, 20, 0, 0, 0, 0, 0.0f, 1.0f}, /* CONTINUE (European 49) 0.72, USA 0.86 */
    {15, 16, 0, 120, 128, 20, 0, 0, 0, 0, -25.5f, 0.0f}, /* NEW_GAME (European 50) 0.84, USA 0.91 */
    {16, 16, 0, 120, 128, 20, 0, 0, 0, 0, -25.5f, 0.0f}, /* NEW_GAME (European 51) 0.84, USA 0.91 */
    {17, 17, 208, 110, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f}, /* DIGIT_1 (European 52) 0.63, USA 0.80 */
    {18, 18, 208, 125, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f}, /* DIGIT_2 (European 53) 0.37, USA 0.75 */
    {19, 19, 208, 140, 16, 15, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_3 (European 54) 0.31, USA 0.90 */
    {20, 20, 208, 155, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f}, /* DIGIT_4 (European 55) 0.56, USA 0.82 */
    {21, 21, 208, 170, 16, 15, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 56) 0.65, USA 0.46 */
    {22, 22, 208, 185, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_6 (European 57) 0.69, USA 0.46 */
    {23, 23, 240, 110, 16, 15, 0, 0, 0, 0, -2.0f, -1.0f}, /* DIGIT_7 (European 58) 0.76, USA 0.91 */
    {24, 24, 240, 125, 16, 15, 0, 0, 0, 0, -2.0f, -1.5f}, /* DIGIT_8 (European 59) 0.51, USA 0.55 */
    {25, 25, 240, 140, 16, 15, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_9 (European 60) 0.61, USA 0.67 */
    {26, 26, 224, 170, 27, 15, 0, 0, 0, 0, -1.5f, 0.0f}, /* DIGIT_10 (European 61) 0.63, USA 0.65 */
    {27, 27, 192, 110, 16, 15, 0, 0, 0, 0, -1.5f, 0.0f}, /* DIGIT_1 (European 62) 0.76, USA 1.00 */
    {28, 28, 192, 125, 16, 15, 0, 0, 0, 0, -2.0f, 0.0f}, /* DIGIT_2 (European 63) 0.65, USA 0.98 */
    {29, 29, 192, 140, 16, 15, 0, 0, 0, 0, -3.0f, -0.5f}, /* DIGIT_3 (European 64) 0.44, USA 0.98 */
    {30, 30, 192, 155, 16, 15, 0, 0, 0, 0, -2.5f, 0.0f}, /* DIGIT_4 (European 65) 0.77, USA 0.99 */
    {31, 31, 192, 170, 16, 15, 0, 0, 0, 0, -1.5f, -0.5f}, /* DIGIT_5 (European 66) 0.54, USA 0.84 */
    {32, 32, 192, 185, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_6 (European 67) 0.59, USA 0.98 */
    {33, 33, 224, 110, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_7 (European 68) 0.54, USA 0.99 */
    {34, 34, 224, 125, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_8 (European 69) 0.48, USA 0.99 */
    {35, 35, 224, 140, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_9 (European 70) 0.69, USA 0.71 */
    {36, 36, 224, 155, 27, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_10 (European 71) 0.67, USA 0.99 */
    {37, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f}, /* DO_NOT_REMOVE (European 72) 0.12, USA 0.23 */
    {38, 38, 0, 220, 128, 15, 0, 0, 0, 0, -64.0f, 0.0f}, /* ACCESSING (European 73) 0.57, USA 0.99 */
    {39, 39, 129, 180, 11, 13, 0, 0, 0, 0, -4.5f, -1.5f}, /* COLON (European 74) 0.58, USA 0.98 */
    {40, 39, 129, 180, 11, 13, 0, 0, 0, 0, -4.5f, -1.5f}, /* COLON (European 75) 0.58, USA 0.98 */
    {41, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_1 (European 76) 0.73, USA 0.92 */
    {42, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_2 (European 77) 0.50, USA 0.66 */
    {43, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 78) 0.39, USA 0.98 */
    {44, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_4 (European 79) 0.62, USA 0.76 */
    {45, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 80) 0.48, USA 0.98 */
    {46, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 81) 0.68, USA 0.98 */
    {47, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 82) 0.79, USA 0.99 */
    {48, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 83) 0.40, USA 0.98 */
    {49, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 84) 0.56, USA 0.98 */
    {50, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 85) 0.60, USA 0.99 */
    {51, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_1 (European 86) 0.73, USA 0.92 */
    {52, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_2 (European 87) 0.50, USA 0.66 */
    {53, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 88) 0.39, USA 0.98 */
    {54, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_4 (European 89) 0.62, USA 0.76 */
    {55, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 90) 0.48, USA 0.98 */
    {56, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 91) 0.68, USA 0.98 */
    {57, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 92) 0.79, USA 0.99 */
    {58, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 93) 0.40, USA 0.98 */
    {59, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 94) 0.56, USA 0.98 */
    {60, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 95) 0.60, USA 0.99 */
    {61, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_1 (European 96) 0.73, USA 0.92 */
    {62, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_2 (European 97) 0.50, USA 0.66 */
    {63, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 98) 0.39, USA 0.98 */
    {64, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_4 (European 99) 0.62, USA 0.76 */
    {65, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 100) 0.48, USA 0.98 */
    {66, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 101) 0.68, USA 0.98 */
    {67, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 102) 0.79, USA 0.99 */
    {68, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 103) 0.40, USA 0.98 */
    {69, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 104) 0.56, USA 0.98 */
    {70, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 105) 0.60, USA 0.99 */
    {71, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_1 (European 106) 0.73, USA 0.92 */
    {72, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_2 (European 107) 0.50, USA 0.66 */
    {73, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 108) 0.39, USA 0.98 */
    {74, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_4 (European 109) 0.62, USA 0.76 */
    {75, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 110) 0.48, USA 0.98 */
    {76, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 111) 0.68, USA 0.98 */
    {77, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 112) 0.79, USA 0.99 */
    {78, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 113) 0.40, USA 0.98 */
    {79, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 114) 0.56, USA 0.98 */
    {80, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 115) 0.60, USA 0.99 */
    {81, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_1 (European 116) 0.73, USA 0.92 */
    {82, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_2 (European 117) 0.50, USA 0.66 */
    {83, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 118) 0.39, USA 0.98 */
    {84, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_4 (European 119) 0.62, USA 0.76 */
    {85, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 120) 0.48, USA 0.98 */
    {86, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 121) 0.68, USA 0.98 */
    {87, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 122) 0.79, USA 0.99 */
    {88, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 123) 0.40, USA 0.98 */
    {89, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 124) 0.56, USA 0.98 */
    {90, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 125) 0.60, USA 0.99 */
    {91, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_1 (European 126) 0.73, USA 0.92 */
    {92, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_2 (European 127) 0.50, USA 0.66 */
    {93, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 128) 0.39, USA 0.98 */
    {94, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_4 (European 129) 0.62, USA 0.76 */
    {95, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 130) 0.48, USA 0.98 */
    {96, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 131) 0.68, USA 0.98 */
    {97, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 132) 0.79, USA 0.99 */
    {98, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 133) 0.40, USA 0.98 */
    {99, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 134) 0.56, USA 0.98 */
    {100, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 135) 0.60, USA 0.99 */
    {104, 50, 128, 15, 128, 15, 0, 0, 0, 0, -31.5f, 0.5f}, /* LOC_OLD_BRIDGE (European 140) 0.31, USA 1.00 */
    {106, 51, 128, 30, 128, 15, 0, 0, 0, 0, -45.0f, 0.5f}, /* LOC_TROLLEY_A (European 142) 0.36, USA 1.00 */
    {109, 52, 128, 60, 128, 15, 0, 0, 0, 0, -52.0f, 0.0f}, /* LOC_MAIN_GATE (European 145) 0.58, USA 1.00 */
    {110, 52, 128, 60, 128, 15, 0, 0, 0, 0, -52.0f, 0.0f}, /* LOC_MAIN_GATE (European 146) 0.58, USA 1.00 */
    {111, 53, 0, 75, 128, 15, 0, 0, 0, 0, -33.5f, 0.0f}, /* LOC_GRAVEYARD (European 147) 0.62, USA 1.00 */
    {113, 54, 0, 90, 128, 15, 0, 0, 0, 0, -55.0f, 0.0f}, /* LOC_WINDMILL (European 149) -0.01, USA 1.00 */
    {115, 55, 0, 105, 128, 15, 0, 0, 0, 0, -45.0f, 0.0f}, /* LOC_STONE_PILLAR (European 151) 0.29, USA 1.00 */
    {117, 56, 0, 120, 128, 15, 0, 0, 0, 0, -28.0f, 0.0f}, /* LOC_EAST_ARENA (European 153) 0.34, USA 1.00 */
    {119, 57, 0, 135, 128, 15, 0, 0, 0, 0, -21.0f, 1.0f}, /* LOC_EAST_REFLECTOR (European 155) 0.24, USA 1.00 */
    {120, 58, 128, 135, 128, 15, 0, 0, 0, 0, -38.0f, 0.0f}, /* LOC_WATERFALL (European 156) 0.21, USA 1.00 */
    {123, 59, 0, 165, 128, 15, 0, 0, 0, 0, -43.0f, 0.0f}, /* LOC_GONDOLA (European 159) 0.31, USA 1.00 */
    {124, 60, 128, 165, 128, 15, 0, 0, 0, 0, -21.0f, 0.5f}, /* LOC_WATER_TOWER (European 160) 0.34, USA 1.00 */
    {127, 61, 0, 195, 128, 15, 0, 0, 0, 0, -63.5f, 0.5f}, /* LOC_WEST_IDOL_STAIRS (European 163) 0.12, USA 1.00 */
    {137, 62, 0, 30, 128, 15, 0, 0, 0, 0, -42.0f, 0.5f}, /* LOC_TROLLEY_B (European 173) 0.39, USA 1.00 */
    {138, 63, 0, 45, 128, 15, 0, 0, 0, 0, -54.0f, 0.0f}, /* LOC_CRANE (European 174) 0.55, USA 1.00 */
    {139, 64, 128, 240, 128, 15, 0, 0, 0, 0, -22.0f, 0.5f}, /* LOC_SANDY_BEACH (European 175) 0.54, USA 1.00 */
    {145, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f}, /* OK (European 181) 0.16, USA 1.00 */
    {147, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f}, /* BACK (European 183) 0.40, USA 1.00 */
    {149, 69, 0, 109, 192, 15, 0, 0, 384, 15, 0.5f, -13.5f}, /* SELECT_SLOT (European 185) 0.08, USA 0.14 */
    {150, 69, 0, 125, 192, 15, 192, 0, 384, 15, 0.5f, -13.5f}, /* SELECT_SLOT (European 185) 0.08, USA 0.14 */
    /* row 151 (SLOT_1) left out: the sheet says "SLOT 1 (80 texels: the European words fit at 0.44 of their size)" */
    /* row 152 (SLOT_2) left out: the sheet says "SLOT 2 (80 texels: the European words fit at 0.44 of their size)" */
    {156, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f}, /* OK (European 191) 0.16, USA 1.00 */
    {158, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f}, /* BACK (European 193) 0.40, USA 1.00 */
    {160, 70, 0, 170, 192, 15, 0, 0, 384, 15, -1.0f, 1.0f}, /* SELECT_LOAD (European 195) 0.46, USA 0.98 */
    {161, 70, 0, 185, 192, 15, 190, 0, 384, 15, -1.0f, 1.0f}, /* SELECT_LOAD (European 195) 0.46, USA 0.98 */
    {165, 71, 0, 0, 256, 30, 0, 0, 0, 0, -42.0f, 0.5f}, /* NO_CARD (European 200) -0.03, USA 0.24 */
    {166, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 201) 0.40, USA 1.00 */
    {170, 73, 0, 60, 256, 15, 0, 0, 0, 0, -44.0f, 0.0f}, /* NO_SAVE_DATA (European 205) 0.20, USA 0.99 */
    {171, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 206) 0.40, USA 1.00 */
    {179, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f}, /* DO_NOT_REMOVE (European 210) 0.12, USA 0.23 */
    {180, 74, 0, 235, 128, 15, 0, 0, 0, 0, -63.0f, 0.0f}, /* LOADING (European 211) 0.53, USA 0.99 */
    {183, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f}, /* YES (European 214) 0.60, USA 0.91 */
    {184, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.0f}, /* NO (European 215) 0.29, USA 0.82 */
    {187, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f}, /* YES (European 218) 0.60, USA 0.91 */
    {188, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.0f}, /* NO (European 219) 0.29, USA 0.82 */
    {189, 75, 0, 200, 192, 20, 0, 0, 0, 0, -9.5f, -1.0f}, /* SAVE_Q (European 220) 0.75, USA 0.87 */
    {193, 71, 0, 0, 256, 30, 0, 0, 0, 0, -42.0f, 0.5f}, /* NO_CARD (European 224) -0.03, USA 0.24 */
    {194, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 225) 0.40, USA 1.00 */
    {198, 76, 0, 30, 256, 30, 0, 0, 0, 0, -40.0f, 0.5f}, /* NO_SPACE (European 229) 0.23, USA 0.20 */
    {199, 77, 0, 220, 256, 15, 0, 0, 0, 0, -42.5f, -0.5f}, /* NEED_360 (European 230) 0.27, USA 0.81 */
    {200, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 231) 0.40, USA 1.00 */
    {204, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f}, /* OK (European 235) 0.16, USA 1.00 */
    {206, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f}, /* BACK (European 237) 0.40, USA 1.00 */
    {208, 78, 0, 140, 192, 15, 0, 0, 384, 15, -0.5f, 1.0f}, /* SELECT_SAVE (European 239) 0.09, USA 0.99 */
    {209, 78, 0, 155, 192, 15, 190, 0, 384, 15, -0.5f, 1.0f}, /* SELECT_SAVE (European 239) 0.09, USA 0.99 */
    {211, 79, 0, 195, 256, 45, 0, 0, 0, 0, -43.0f, 0.5f}, /* OVERWRITE (European 242) 0.36, USA 0.85 */
    {213, 80, 0, 90, 256, 45, 0, 0, 0, 0, -1.5f, 1.5f}, /* NOT_FORMATTED (European 244) 0.28, USA 0.29 */
    {217, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f}, /* DO_NOT_REMOVE (European 248) 0.12, USA 0.23 */
    {218, 81, 128, 235, 128, 15, 0, 0, 0, 0, -62.5f, 0.0f}, /* FORMATTING (European 249) 0.32, USA 0.99 */
    {222, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f}, /* DO_NOT_REMOVE (European 253) 0.12, USA 0.23 */
    {223, 82, 128, 220, 128, 15, 0, 0, 0, 0, -63.0f, -0.5f}, /* SAVING (European 254) 0.62, USA 0.99 */
    {227, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f}, /* DO_NOT_REMOVE (European 258) 0.12, USA 0.23 */
    {228, 38, 0, 220, 128, 15, 0, 0, 0, 0, -64.0f, 0.0f}, /* ACCESSING (European 259) 0.57, USA 0.99 */
    {230, 83, 0, 240, 256, 15, 0, 0, 0, 0, -2.0f, 2.0f}, /* FILE_SAVED (European 261) 0.66, USA 1.00 */
    {233, 84, 0, 160, 128, 20, 0, 0, 0, 0, -65.0f, 1.0f}, /* RESUME_GAME (European 264) 0.26, USA 0.89 */
    {234, 85, 0, 180, 128, 20, 0, 0, 0, 0, -64.0f, 1.0f}, /* END_GAME (European 265) 0.23, USA 0.92 */
    {238, 86, 0, 90, 256, 30, 0, 0, 0, 0, -2.0f, -0.5f}, /* GAME_WILL_END (European 269) 0.29, USA 0.99 */
    {239, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f}, /* YES (European 270) 0.60, USA 0.91 */
    {240, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.0f}, /* NO (European 271) 0.29, USA 0.82 */
    {244, 87, 0, 0, 256, 15, 0, 0, 0, 0, -31.0f, 1.0f}, /* SAVE_FAILED (European 275) 0.46, USA 0.98 */
    {245, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 276) 0.40, USA 1.00 */
    {249, 88, 0, 135, 256, 15, 0, 0, 0, 0, -41.5f, 1.0f}, /* FORMAT_FAILED (European 280) 0.27, USA 1.00 */
    {250, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 281) 0.40, USA 1.00 */
    {254, 89, 0, 180, 256, 15, 0, 0, 0, 0, -32.0f, 1.5f}, /* LOAD_FAILED (European 285) 0.18, USA 1.00 */
    {255, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 286) 0.40, USA 1.00 */
    {259, 90, 0, 60, 256, 30, 0, 0, 0, 0, -42.5f, 0.5f}, /* NO_ACCESS (European 290) 0.17, USA 0.17 */
    {260, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 291) 0.40, USA 1.00 */
    {263, 91, 0, 0, 128, 20, 0, 0, 0, 0, 22.0f, 0.5f}, /* OPTIONS (European 294) 0.53, USA 1.00 */
    {264, 92, 128, 0, 128, 20, 0, 0, 0, 0, 34.0f, 1.0f}, /* PAUSE_BACK (European 295) 0.40, USA 1.00 */
    {265, 93, 0, 180, 128, 20, 0, 0, 0, 0, 8.0f, 1.5f}, /* END_GAME (European 296) 0.34, USA 0.92 */
    {268, 94, 0, 0, 128, 20, 0, 0, 0, 0, 0.0f, 0.5f}, /* OPTIONS (European 299) 0.38, USA 1.00 */
    {269, 101, 0, 40, 128, 20, 0, 0, 0, 0, 17.0f, 0.0f}, /* SOUND (European 308) 0.48, USA 1.00 */
    {272, 102, 20, 60, 88, 20, 0, 0, 0, 0, -20.5f, 0.5f}, /* STEREO (European 311) 0.57, USA 1.00 */
    {273, 103, 148, 60, 88, 20, 0, 0, 0, 0, 0.5f, 1.0f}, /* MONO (European 312) 0.57, USA 1.00 */
    {274, 104, 64, 140, 128, 20, 0, 0, 0, 0, -9.0f, 0.0f}, /* VIBRATION (European 313) 0.47, USA 0.98 */
    {277, 13, 0, 160, 64, 20, 0, 0, 0, 0, -33.0f, -0.5f}, /* ACTIVATE (European 316) 0.66, USA 0.99 */
    {278, 14, 64, 160, 64, 20, 0, 0, 0, 0, -31.5f, 0.0f}, /* DEACTIVATE (European 317) 0.58, USA 0.98 */
    {279, 108, 30, 20, 132, 20, 0, 0, 0, 0, -131.0f, 1.0f}, /* BUTTON_CONFIG (European 323) 0.41, USA 1.00 */
    {280, 109, 0, 100, 128, 20, 0, 0, 0, 0, 1.0f, 0.0f}, /* BRIGHTNESS (European 324) 0.62, USA 1.00 */
    {281, 68, 128, 0, 128, 20, 0, 0, 0, 0, 34.0f, 1.0f}, /* BACK (European 332) 0.40, USA 1.00 */
    {284, 111, 30, 20, 132, 20, 0, 0, 0, 0, -62.5f, 1.0f}, /* BUTTON_CONFIG (European 335) 0.27, USA 1.00 */
    {285, 112, 0, 120, 128, 20, 0, 0, 0, 0, 6.0f, -0.5f}, /* JUMP (European 336) 0.60, USA 1.00 */
    {286, 113, 128, 100, 128, 20, 0, 0, 0, 0, 3.0f, 0.0f}, /* ATTACK (European 337) 0.52, USA 1.00 */
    {287, 114, 64, 80, 192, 20, 0, 0, 0, 0, 112.0f, 1.5f}, /* ACTION (European 338) 0.41, USA 1.00 */
    {288, 115, 128, 120, 128, 20, 0, 0, 0, 0, 2.0f, 1.5f}, /* RELEASE (European 339) 0.63, USA 1.00 */
    {289, 116, 0, 140, 192, 20, 0, 0, 0, 0, -106.0f, 0.5f}, /* HOLD_HAND_CALL (European 340) 0.44, USA 1.00 */
    {290, 117, 128, 40, 128, 20, 0, 0, 0, 0, 45.0f, 0.5f}, /* ZOOM (European 341) 0.57, USA 1.00 */
    {339, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f}, /* OK (European 390) 0.16, USA 1.00 */
    {340, 118, 0, 220, 128, 20, 0, 0, 0, 0, 18.0f, 0.5f}, /* DEFAULT (European 391) 0.49, USA 1.00 */
    {343, 119, 0, 100, 128, 20, 0, 0, 0, 0, 0.0f, -0.5f}, /* BRIGHTNESS (European 394) 0.48, USA 1.00 */
    {361, 120, 0, 200, 256, 20, 0, 0, 320, 20, -33.0f, 0.5f}, /* ADJUST_HINT (European 413) 0.54, USA 1.00 */
    {362, 120, 0, 80, 64, 20, 256, 0, 320, 20, -33.0f, 0.5f}, /* ADJUST_HINT (European 413) 0.54, USA 1.00 */
    {363, 121, 128, 220, 64, 20, 0, 0, 0, 0, -17.5f, 1.5f}, /* DARK (European 414) 0.42, USA 1.00 */
    {364, 122, 192, 220, 64, 20, 0, 0, 0, 0, -17.5f, 1.0f}, /* LIGHT (European 415) 0.39, USA 1.00 */
    {365, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.0f}, /* OK (European 416) 0.16, USA 1.00 */
    {367, 118, 0, 220, 128, 20, 0, 0, 0, 0, 18.0f, 0.5f}, /* DEFAULT (European 418) 0.49, USA 1.00 */
    {372, 123, 0, 120, 256, 40, 0, 0, 0, 0, 0.0f, 1.0f}, /* GAME_WILL_END (European 423) 0.56, USA 0.94 */
    {373, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f}, /* YES (European 424) 0.60, USA 0.91 */
    {374, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.0f}, /* NO (European 425) 0.29, USA 0.82 */
    {377, 124, 0, 200, 256, 20, 0, 0, 0, 0, -21.0f, -2.0f}, /* CONTINUE_Q (European 428) 0.74, USA 0.83 */
    {378, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f}, /* YES (European 429) 0.60, USA 0.91 */
    {379, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.0f}, /* NO (European 430) 0.29, USA 0.82 */
};

/* the June 2001 demo */
const UiMenuTextDiscRow ui_menu_text_rows_jun26[] = {
    {1, 7, 0, 0, 256, 30, 0, 0, 0, 0, -64.0f, -7.5f}, /* NO_CARD (European 38) -0.01, USA -0.00 */
    /* row 2 (NEED_START) left out: the sheet says "At least 400KB is needed" */
    /* row 3 (NO_SPACE_START) left out: the sheet says "with row 4: At least 400KB is needed" */
    /* row 4 (NO_SPACE_START) left out: the sheet says "At least 400KB is needed" */
    {5, 10, 128, 160, 64, 20, 0, 0, 0, 0, 1.5f, 0.5f}, /* YES (European 41) 0.65, USA 0.99 */
    {6, 11, 192, 160, 64, 20, 0, 0, 0, 0, 3.5f, 0.5f}, /* NO (European 42) 0.68, USA 0.99 */
    {7, 12, 0, 140, 256, 20, 0, 0, 0, 0, 62.5f, 0.0f}, /* VIBRATION (European 43) 0.69, USA 0.98 */
    {8, 13, 0, 160, 64, 20, 0, 0, 0, 0, -33.0f, -0.5f}, /* ACTIVATE (European 44) 0.66, USA 0.99 */
    {9, 14, 64, 160, 64, 20, 0, 0, 0, 0, -31.5f, 0.0f}, /* DEACTIVATE (European 45) 0.58, USA 0.98 */
    {14, 15, 128, 120, 128, 20, 0, 0, 0, 0, 0.0f, 1.0f}, /* CONTINUE (European 49) 0.72, USA 0.86 */
    {15, 16, 0, 120, 128, 20, 0, 0, 0, 0, -25.5f, 0.0f}, /* NEW_GAME (European 50) 0.84, USA 0.91 */
    {16, 16, 0, 120, 128, 20, 0, 0, 0, 0, -25.5f, 0.0f}, /* NEW_GAME (European 51) 0.84, USA 0.91 */
    {17, 17, 208, 110, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f}, /* DIGIT_1 (European 52) 0.63, USA 0.80 */
    {18, 18, 208, 125, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f}, /* DIGIT_2 (European 53) 0.37, USA 0.75 */
    {19, 19, 208, 140, 16, 15, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_3 (European 54) 0.31, USA 0.90 */
    {20, 20, 208, 155, 16, 15, 0, 0, 0, 0, -2.0f, -0.5f}, /* DIGIT_4 (European 55) 0.56, USA 0.82 */
    {21, 21, 208, 170, 16, 15, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 56) 0.65, USA 0.46 */
    {22, 22, 208, 185, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_6 (European 57) 0.69, USA 0.46 */
    {23, 23, 240, 110, 16, 15, 0, 0, 0, 0, -2.0f, -1.0f}, /* DIGIT_7 (European 58) 0.76, USA 0.91 */
    {24, 24, 240, 125, 16, 15, 0, 0, 0, 0, -2.0f, -1.5f}, /* DIGIT_8 (European 59) 0.51, USA 0.55 */
    {25, 25, 240, 140, 16, 15, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_9 (European 60) 0.61, USA 0.67 */
    {26, 26, 224, 170, 27, 15, 0, 0, 0, 0, -1.5f, 0.0f}, /* DIGIT_10 (European 61) 0.63, USA 0.65 */
    {27, 27, 192, 110, 16, 15, 0, 0, 0, 0, -1.5f, 0.0f}, /* DIGIT_1 (European 62) 0.76, USA 1.00 */
    {28, 28, 192, 125, 16, 15, 0, 0, 0, 0, -2.0f, 0.0f}, /* DIGIT_2 (European 63) 0.65, USA 0.98 */
    {29, 29, 192, 140, 16, 15, 0, 0, 0, 0, -3.0f, -0.5f}, /* DIGIT_3 (European 64) 0.44, USA 0.98 */
    {30, 30, 192, 155, 16, 15, 0, 0, 0, 0, -2.5f, 0.0f}, /* DIGIT_4 (European 65) 0.77, USA 0.99 */
    {31, 31, 192, 170, 16, 15, 0, 0, 0, 0, -1.5f, -0.5f}, /* DIGIT_5 (European 66) 0.54, USA 0.84 */
    {32, 32, 192, 185, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_6 (European 67) 0.59, USA 0.98 */
    {33, 33, 224, 110, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_7 (European 68) 0.54, USA 0.99 */
    {34, 34, 224, 125, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_8 (European 69) 0.48, USA 0.99 */
    {35, 35, 224, 140, 16, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_9 (European 70) 0.69, USA 0.71 */
    {36, 36, 224, 155, 27, 15, 0, 0, 0, 0, -2.5f, -0.5f}, /* DIGIT_10 (European 71) 0.67, USA 0.99 */
    {37, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f}, /* DO_NOT_REMOVE (European 72) 0.12, USA 0.23 */
    {38, 38, 0, 220, 128, 15, 0, 0, 0, 0, -64.0f, 0.0f}, /* ACCESSING (European 73) 0.57, USA 0.99 */
    {39, 39, 129, 180, 11, 13, 0, 0, 0, 0, -4.5f, -1.5f}, /* COLON (European 74) 0.58, USA 0.98 */
    {40, 39, 129, 180, 11, 13, 0, 0, 0, 0, -4.5f, -1.5f}, /* COLON (European 75) 0.58, USA 0.98 */
    {41, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_1 (European 76) 0.72, USA 0.92 */
    {42, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_2 (European 77) 0.50, USA 0.67 */
    {43, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 78) 0.39, USA 0.98 */
    {44, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.0f}, /* DIGIT_4 (European 79) 0.46, USA 0.83 */
    {45, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 80) 0.48, USA 0.98 */
    {46, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 81) 0.69, USA 0.98 */
    {47, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 82) 0.79, USA 0.99 */
    {48, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 83) 0.39, USA 0.98 */
    {49, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 84) 0.56, USA 0.98 */
    {50, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 85) 0.59, USA 0.98 */
    {51, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_1 (European 86) 0.72, USA 0.92 */
    {52, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_2 (European 87) 0.50, USA 0.67 */
    {53, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 88) 0.39, USA 0.98 */
    {54, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.0f}, /* DIGIT_4 (European 89) 0.46, USA 0.83 */
    {55, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 90) 0.48, USA 0.98 */
    {56, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 91) 0.69, USA 0.98 */
    {57, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 92) 0.79, USA 0.99 */
    {58, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 93) 0.39, USA 0.98 */
    {59, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 94) 0.56, USA 0.98 */
    {60, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 95) 0.59, USA 0.98 */
    {61, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_1 (European 96) 0.72, USA 0.92 */
    {62, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_2 (European 97) 0.50, USA 0.67 */
    {63, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 98) 0.39, USA 0.98 */
    {64, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.0f}, /* DIGIT_4 (European 99) 0.46, USA 0.83 */
    {65, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 100) 0.48, USA 0.98 */
    {66, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 101) 0.69, USA 0.98 */
    {67, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 102) 0.79, USA 0.99 */
    {68, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 103) 0.39, USA 0.98 */
    {69, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 104) 0.56, USA 0.98 */
    {70, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 105) 0.59, USA 0.98 */
    {71, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_1 (European 106) 0.72, USA 0.92 */
    {72, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_2 (European 107) 0.50, USA 0.67 */
    {73, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 108) 0.39, USA 0.98 */
    {74, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.0f}, /* DIGIT_4 (European 109) 0.46, USA 0.83 */
    {75, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 110) 0.48, USA 0.98 */
    {76, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 111) 0.69, USA 0.98 */
    {77, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 112) 0.79, USA 0.99 */
    {78, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 113) 0.39, USA 0.98 */
    {79, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 114) 0.56, USA 0.98 */
    {80, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 115) 0.59, USA 0.98 */
    {81, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_1 (European 116) 0.72, USA 0.92 */
    {82, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_2 (European 117) 0.50, USA 0.67 */
    {83, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 118) 0.39, USA 0.98 */
    {84, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.0f}, /* DIGIT_4 (European 119) 0.46, USA 0.83 */
    {85, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 120) 0.48, USA 0.98 */
    {86, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 121) 0.69, USA 0.98 */
    {87, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 122) 0.79, USA 0.99 */
    {88, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 123) 0.39, USA 0.98 */
    {89, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 124) 0.56, USA 0.98 */
    {90, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 125) 0.59, USA 0.98 */
    {91, 40, 0, 180, 10, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_1 (European 126) 0.72, USA 0.92 */
    {92, 41, 10, 180, 15, 13, 0, 0, 0, 0, -2.5f, -1.0f}, /* DIGIT_2 (European 127) 0.50, USA 0.67 */
    {93, 42, 25, 180, 12, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_3 (European 128) 0.39, USA 0.98 */
    {94, 43, 37, 180, 14, 13, 0, 0, 0, 0, -2.0f, -1.0f}, /* DIGIT_4 (European 129) 0.46, USA 0.83 */
    {95, 44, 51, 180, 13, 13, 0, 0, 0, 0, -3.0f, -1.0f}, /* DIGIT_5 (European 130) 0.48, USA 0.98 */
    {96, 45, 64, 180, 13, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_6 (European 131) 0.69, USA 0.98 */
    {97, 46, 77, 180, 12, 13, 0, 0, 0, 0, -4.0f, -1.0f}, /* DIGIT_7 (European 132) 0.79, USA 0.99 */
    {98, 47, 89, 180, 13, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_8 (European 133) 0.39, USA 0.98 */
    {99, 48, 102, 180, 13, 13, 0, 0, 0, 0, -4.5f, -1.0f}, /* DIGIT_9 (European 134) 0.56, USA 0.98 */
    {100, 49, 115, 180, 14, 13, 0, 0, 0, 0, -3.5f, -1.0f}, /* DIGIT_0 (European 135) 0.59, USA 0.98 */
    {104, 50, 128, 15, 128, 15, 0, 0, 0, 0, -31.5f, 0.5f}, /* LOC_OLD_BRIDGE (European 140) 0.31, USA 1.00 */
    {106, 51, 128, 30, 128, 15, 0, 0, 0, 0, -45.0f, 0.5f}, /* LOC_TROLLEY_A (European 142) 0.36, USA 1.00 */
    {109, 52, 128, 60, 128, 15, 0, 0, 0, 0, -52.0f, 0.0f}, /* LOC_MAIN_GATE (European 145) 0.58, USA 1.00 */
    {110, 52, 128, 60, 128, 15, 0, 0, 0, 0, -52.0f, 0.0f}, /* LOC_MAIN_GATE (European 146) 0.58, USA 1.00 */
    {111, 53, 0, 75, 128, 15, 0, 0, 0, 0, -33.5f, 0.0f}, /* LOC_GRAVEYARD (European 147) 0.62, USA 1.00 */
    {113, 54, 0, 90, 128, 15, 0, 0, 0, 0, -55.0f, 0.0f}, /* LOC_WINDMILL (European 149) -0.01, USA 1.00 */
    {115, 55, 0, 105, 128, 15, 0, 0, 0, 0, -45.0f, 0.0f}, /* LOC_STONE_PILLAR (European 151) 0.29, USA 1.00 */
    {117, 56, 0, 120, 128, 15, 0, 0, 0, 0, -28.0f, 0.0f}, /* LOC_EAST_ARENA (European 153) 0.34, USA 1.00 */
    {119, 57, 0, 135, 128, 15, 0, 0, 0, 0, -21.0f, 1.0f}, /* LOC_EAST_REFLECTOR (European 155) 0.24, USA 1.00 */
    {120, 58, 128, 135, 128, 15, 0, 0, 0, 0, -38.0f, 0.0f}, /* LOC_WATERFALL (European 156) 0.21, USA 1.00 */
    {123, 59, 0, 165, 128, 15, 0, 0, 0, 0, -43.0f, 0.0f}, /* LOC_GONDOLA (European 159) 0.31, USA 1.00 */
    {124, 60, 128, 165, 128, 15, 0, 0, 0, 0, -21.0f, 0.5f}, /* LOC_WATER_TOWER (European 160) 0.34, USA 1.00 */
    {127, 61, 0, 195, 128, 15, 0, 0, 0, 0, -63.5f, 0.5f}, /* LOC_WEST_IDOL_STAIRS (European 163) 0.12, USA 1.00 */
    {137, 62, 0, 30, 128, 15, 0, 0, 0, 0, -42.0f, 0.5f}, /* LOC_TROLLEY_B (European 173) 0.39, USA 1.00 */
    {138, 63, 0, 45, 128, 15, 0, 0, 0, 0, -54.0f, 0.0f}, /* LOC_CRANE (European 174) 0.55, USA 1.00 */
    {139, 64, 128, 240, 128, 15, 0, 0, 0, 0, -22.0f, 0.5f}, /* LOC_SANDY_BEACH (European 175) 0.54, USA 1.00 */
    {145, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.5f}, /* OK (European 181) 0.17, USA 0.92 */
    {147, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f}, /* BACK (European 183) 0.40, USA 1.00 */
    {149, 69, 0, 109, 192, 15, 0, 0, 384, 15, 0.5f, -13.5f}, /* SELECT_SLOT (European 185) 0.08, USA 0.14 */
    {150, 69, 0, 125, 192, 15, 192, 0, 384, 15, 0.5f, -13.5f}, /* SELECT_SLOT (European 185) 0.08, USA 0.14 */
    /* row 151 (SLOT_1) left out: the sheet says "SLOT 1 (80 texels: the European words fit at 0.44 of their size)" */
    /* row 152 (SLOT_2) left out: the sheet says "SLOT 2 (80 texels: the European words fit at 0.44 of their size)" */
    {156, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.5f}, /* OK (European 191) 0.17, USA 0.92 */
    {158, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f}, /* BACK (European 193) 0.40, USA 1.00 */
    {160, 70, 0, 170, 192, 15, 0, 0, 384, 15, -1.0f, 1.0f}, /* SELECT_LOAD (European 195) 0.46, USA 0.98 */
    {161, 70, 0, 185, 192, 15, 190, 0, 384, 15, -1.0f, 1.0f}, /* SELECT_LOAD (European 195) 0.46, USA 0.98 */
    {165, 71, 0, 0, 256, 30, 0, 0, 0, 0, -42.0f, 0.5f}, /* NO_CARD (European 200) -0.03, USA 0.24 */
    {166, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 201) 0.40, USA 1.00 */
    {170, 73, 0, 60, 256, 15, 0, 0, 0, 0, -44.0f, 0.0f}, /* NO_SAVE_DATA (European 205) 0.20, USA 0.98 */
    {171, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 206) 0.40, USA 1.00 */
    {179, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f}, /* DO_NOT_REMOVE (European 210) 0.12, USA 0.23 */
    {180, 74, 0, 235, 128, 15, 0, 0, 0, 0, -63.0f, 0.0f}, /* LOADING (European 211) 0.53, USA 0.99 */
    {183, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f}, /* YES (European 214) 0.60, USA 0.91 */
    {184, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.5f}, /* NO (European 215) 0.34, USA 0.90 */
    {187, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f}, /* YES (European 218) 0.60, USA 0.91 */
    {188, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.5f}, /* NO (European 219) 0.34, USA 0.90 */
    {189, 75, 0, 200, 192, 20, 0, 0, 0, 0, -9.5f, -1.0f}, /* SAVE_Q (European 220) 0.75, USA 0.87 */
    {193, 71, 0, 0, 256, 30, 0, 0, 0, 0, -42.0f, 0.5f}, /* NO_CARD (European 224) -0.03, USA 0.24 */
    {194, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 225) 0.40, USA 1.00 */
    {198, 76, 0, 30, 256, 30, 0, 0, 0, 0, -40.0f, 0.5f}, /* NO_SPACE (European 229) 0.23, USA 0.20 */
    /* row 199 (NEED_360) left out: the sheet says "(Need 400KB or more)" */
    {200, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 231) 0.40, USA 1.00 */
    {204, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.5f}, /* OK (European 235) 0.17, USA 0.92 */
    {206, 68, 160, 0, 64, 20, 0, 0, 0, 0, 2.0f, 1.0f}, /* BACK (European 237) 0.40, USA 1.00 */
    {208, 78, 0, 140, 192, 15, 0, 0, 384, 15, -0.5f, 1.0f}, /* SELECT_SAVE (European 239) 0.09, USA 0.99 */
    {209, 78, 0, 155, 192, 15, 190, 0, 384, 15, -0.5f, 1.0f}, /* SELECT_SAVE (European 239) 0.09, USA 0.99 */
    {211, 79, 0, 195, 256, 45, 0, 0, 0, 0, -43.0f, 0.5f}, /* OVERWRITE (European 242) 0.36, USA 0.85 */
    {213, 80, 0, 90, 256, 45, 0, 0, 0, 0, -1.5f, 1.5f}, /* NOT_FORMATTED (European 244) 0.28, USA 0.29 */
    {217, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f}, /* DO_NOT_REMOVE (European 248) 0.12, USA 0.23 */
    {218, 81, 128, 235, 128, 15, 0, 0, 0, 0, -62.5f, 0.0f}, /* FORMATTING (European 249) 0.32, USA 0.99 */
    {222, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f}, /* DO_NOT_REMOVE (European 253) 0.12, USA 0.23 */
    {223, 82, 128, 220, 128, 15, 0, 0, 0, 0, -63.0f, -0.5f}, /* SAVING (European 254) 0.62, USA 0.99 */
    {227, 37, 0, 15, 256, 45, 0, 0, 0, 0, -42.5f, 0.0f}, /* DO_NOT_REMOVE (European 258) 0.12, USA 0.23 */
    {228, 38, 0, 220, 128, 15, 0, 0, 0, 0, -64.0f, 0.0f}, /* ACCESSING (European 259) 0.57, USA 0.99 */
    {230, 83, 0, 240, 256, 15, 0, 0, 0, 0, -2.0f, 2.0f}, /* FILE_SAVED (European 261) 0.66, USA 1.00 */
    {233, 84, 0, 160, 128, 20, 0, 0, 0, 0, -65.0f, 1.0f}, /* RESUME_GAME (European 264) 0.26, USA 0.90 */
    {234, 85, 0, 180, 128, 20, 0, 0, 0, 0, -64.5f, 1.0f}, /* END_GAME (European 265) 0.20, USA 0.90 */
    {238, 86, 0, 90, 256, 30, 0, 0, 0, 0, -2.0f, -0.5f}, /* GAME_WILL_END (European 269) 0.30, USA 0.98 */
    {239, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f}, /* YES (European 270) 0.60, USA 0.91 */
    {240, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.5f}, /* NO (European 271) 0.34, USA 0.90 */
    {244, 87, 0, 0, 256, 15, 0, 0, 0, 0, -31.0f, 1.0f}, /* SAVE_FAILED (European 275) 0.46, USA 0.98 */
    {245, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 276) 0.40, USA 1.00 */
    {249, 88, 0, 135, 256, 15, 0, 0, 0, 0, -41.5f, 1.0f}, /* FORMAT_FAILED (European 280) 0.27, USA 1.00 */
    {250, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 281) 0.40, USA 1.00 */
    {254, 89, 0, 180, 256, 15, 0, 0, 0, 0, -32.0f, 1.5f}, /* LOAD_FAILED (European 285) 0.18, USA 1.00 */
    {255, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 286) 0.40, USA 1.00 */
    {259, 90, 0, 60, 256, 30, 0, 0, 0, 0, -42.5f, 0.5f}, /* NO_ACCESS (European 290) 0.17, USA 0.17 */
    {260, 72, 128, 0, 128, 20, 0, 0, 0, 0, -1.0f, 1.0f}, /* BACK (European 291) 0.40, USA 1.00 */
    {263, 91, 0, 0, 128, 20, 0, 0, 0, 0, 22.0f, 0.5f}, /* OPTIONS (European 294) 0.53, USA 1.00 */
    {264, 92, 128, 0, 128, 20, 0, 0, 0, 0, 34.0f, 1.0f}, /* PAUSE_BACK (European 295) 0.40, USA 1.00 */
    {265, 93, 0, 180, 128, 20, 0, 0, 0, 0, 7.0f, 1.5f}, /* END_GAME (European 296) 0.30, USA 0.90 */
    {268, 94, 0, 0, 128, 20, 0, 0, 0, 0, 0.0f, 0.5f}, /* OPTIONS (European 299) 0.38, USA 1.00 */
    {269, 101, 20, 40, 88, 20, 0, 0, 0, 0, -3.0f, 0.0f}, /* SOUND (European 308) 0.48, USA (another rectangle) 1.00 */
    {272, 102, 20, 60, 88, 20, 0, 0, 0, 0, -20.5f, 0.5f}, /* STEREO (European 311) 0.57, USA 1.00 */
    {273, 103, 148, 60, 88, 20, 0, 0, 0, 0, 0.5f, 1.0f}, /* MONO (European 312) 0.57, USA 1.00 */
    {274, 104, 20, 140, 216, 20, 0, 0, 0, 0, 35.0f, 0.0f}, /* VIBRATION (European 313) 0.47, USA (another rectangle) 0.98 */
    {277, 13, 0, 160, 64, 20, 0, 0, 0, 0, -33.0f, -0.5f}, /* ACTIVATE (European 316) 0.66, USA 0.99 */
    {278, 14, 64, 160, 64, 20, 0, 0, 0, 0, -31.5f, 0.0f}, /* DEACTIVATE (European 317) 0.58, USA 0.98 */
    {279, 108, 30, 20, 132, 20, 0, 0, 0, 0, -131.0f, 1.0f}, /* BUTTON_CONFIG (European 323) 0.42, USA 1.00 */
    {280, 109, 0, 100, 128, 20, 0, 0, 0, 0, 0.0f, 0.0f}, /* BRIGHTNESS (European 324) 0.65, USA 0.99 */
    {281, 68, 128, 0, 128, 20, 0, 0, 0, 0, 34.0f, 1.0f}, /* BACK (European 332) 0.40, USA 1.00 */
    {284, 111, 30, 20, 132, 20, 0, 0, 0, 0, -62.5f, 1.0f}, /* BUTTON_CONFIG (European 335) 0.27, USA 1.00 */
    {285, 112, 0, 120, 128, 20, 0, 0, 0, 0, 6.0f, -0.5f}, /* JUMP (European 336) 0.62, USA 0.99 */
    {286, 113, 128, 100, 128, 20, 0, 0, 0, 0, 3.0f, 0.0f}, /* ATTACK (European 337) 0.52, USA 1.00 */
    {287, 114, 64, 80, 192, 20, 0, 0, 0, 0, 112.0f, 1.5f}, /* ACTION (European 338) 0.41, USA 1.00 */
    {288, 115, 128, 120, 128, 20, 0, 0, 0, 0, 2.0f, 1.5f}, /* RELEASE (European 339) 0.63, USA 1.00 */
    {289, 116, 0, 140, 192, 20, 0, 0, 0, 0, -106.0f, 0.5f}, /* HOLD_HAND_CALL (European 340) 0.44, USA 1.00 */
    {290, 117, 128, 40, 128, 20, 0, 0, 0, 0, 45.0f, 0.5f}, /* ZOOM (European 341) 0.57, USA 1.00 */
    {339, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.5f}, /* OK (European 390) 0.17, USA 0.92 */
    {340, 118, 0, 220, 128, 20, 0, 0, 0, 0, 19.0f, 0.5f}, /* DEFAULT (European 391) 0.51, USA 0.98 */
    {343, 119, 0, 100, 128, 20, 0, 0, 0, 0, 0.0f, -0.5f}, /* BRIGHTNESS (European 394) 0.51, USA 0.99 */
    {361, 120, 0, 200, 256, 20, 0, 0, 320, 20, -32.5f, 0.5f}, /* ADJUST_HINT (European 413) 0.56, USA 0.99 */
    {362, 120, 0, 80, 64, 20, 256, 0, 320, 20, -32.5f, 0.5f}, /* ADJUST_HINT (European 413) 0.56, USA 0.99 */
    {363, 121, 128, 220, 64, 20, 0, 0, 0, 0, -17.5f, 1.5f}, /* DARK (European 414) 0.41, USA 1.00 */
    {364, 122, 192, 220, 64, 20, 0, 0, 0, 0, -18.0f, 1.0f}, /* LIGHT (European 415) 0.40, USA 0.99 */
    {365, 67, 192, 140, 64, 20, 0, 0, 0, 0, 10.0f, 1.5f}, /* OK (European 416) 0.17, USA 0.92 */
    {367, 118, 0, 220, 128, 20, 0, 0, 0, 0, 19.0f, 0.5f}, /* DEFAULT (European 418) 0.51, USA 0.98 */
    {372, 123, 0, 120, 256, 40, 0, 0, 0, 0, 0.0f, 1.0f}, /* GAME_WILL_END (European 423) 0.56, USA 0.92 */
    {373, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f}, /* YES (European 424) 0.60, USA 0.91 */
    {374, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.5f}, /* NO (European 425) 0.34, USA 0.90 */
    {377, 124, 0, 200, 256, 20, 0, 0, 0, 0, -21.0f, -1.5f}, /* CONTINUE_Q (European 428) 0.78, USA 0.89 */
    {378, 10, 144, 160, 96, 20, 0, 0, 0, 0, 17.0f, 0.5f}, /* YES (European 429) 0.60, USA 0.91 */
    {379, 11, 144, 180, 96, 20, 0, 0, 0, 0, 18.0f, 0.5f}, /* NO (European 430) 0.34, USA 0.90 */
};
/* clang-format on */

#define MT_ROWS(a) (int)(sizeof(a) / sizeof((a)[0]))

const UiMenuTextDisc ui_menu_text_discs[] = {
    {ICO_REGION_NTSC, ui_menu_text_rows_ntsc, MT_ROWS(ui_menu_text_rows_ntsc), UI_LANG_EN},
    {ICO_REGION_AUG6, ui_menu_text_rows_aug6, MT_ROWS(ui_menu_text_rows_aug6), UI_LANG_EN},
    {ICO_REGION_JUN26, ui_menu_text_rows_jun26, MT_ROWS(ui_menu_text_rows_jun26), UI_LANG_EN},
};
const int ui_menu_text_disc_count = MT_ROWS(ui_menu_text_discs);
