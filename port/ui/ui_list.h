/*
 * port/ui/ui_list.h
 *
 * The scrolling list pages of the port's menus:
 * a window of UI_LIST_SLOTS rows over a list of N items.  The Settings
 * menu's Achievements, Remap and Extras > Music pages use it.
 *
 * A page owns a UiList and describes its data in a UiListDef:
 *   count    how many items there are (read every tick, so it may change)
 *   fill     fills slot data (label, two columns) from item k
 *   heading  (optional) whether item k is a heading: shown, never selected
 *   input    (optional) what a press does on item k (-1 when the cursor is on
 *            no item); returns UI_LIST_PASS to let the list scroll, else the
 *            proc's result (-1 or a layout to switch to)
 *   decorate (optional) the page's own rows (a header, the status line), set
 *            after the slots are filled, with the item under the cursor
 *
 * The window's marks: every list has an up mark and a down mark (the glyphs
 * U+25B2 and U+25BC the Options pages' windows show, settings.c), beside
 * its first slot and its last slot in use, right of its columns (left of
 * them where the columns reach the grid's right edge).  A right column whose
 * text is set to the left (Remap controls' gamepad names) has them a gap
 * after its widest text, the heading and the items out of view counted, so
 * they stand beside the words and still while the list scrolls; text that
 * runs out of the column's box sends them left of the columns too.
 * ui_list_refresh
 * shows the up mark while items are above the window and the down mark
 * while items are below it, so no list can hold rows out of view without
 * saying so (issue 255: Remap controls' rows past the eighth looked absent).
 *
 * Navigation: the cursor moves on the slots through their item links; at
 * the first or last slot the list scrolls, wrapping at the ends, as the
 * Options screen's rows do.  A cursor that lands on a heading moves on in the
 * direction it came from (one frame later, in ui_list_proc).
 *
 * The rows are port rows of the layout extension (layout_ext.h), added with
 * ui_settings_add_row (settings.c); the page's layout proc calls ui_list_refresh
 * and ui_list_proc.
 */
#ifndef PORT_UI_UI_LIST_H
#define PORT_UI_UI_LIST_H

#include "layout_ext.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UI_LIST_SLOTS 8
/* a mark's box (grid units) and its gap from the columns */
#define UI_LIST_MARK_W 20
#define UI_LIST_MARK_GAP 8
/* what UiListDef.input returns for "not handled: scroll as usual" */
#define UI_LIST_PASS (-2)

/* What fill() sets for one slot.  A text of NULL with a string id of 0 is an
   empty cell; a string id (strings.h) follows the language. */
typedef struct UiListSlot {
    const char *label;
    int labelStr;
    const char *colA;
    int colAStr;
    const char *colB; /* ignored on a list built without a second column */
    int colBStr;
    int standIn; /* the columns hold a stand-in for a moment (a capture's
                    dots): the marks keep their place meanwhile */
} UiListSlot;

typedef struct UiListDef {
    int (*count)(void *user);
    void (*fill)(void *user, int item, UiListSlot *out);
    int (*heading)(void *user, int item);          /* may be NULL */
    int (*input)(void *user, int item, int flags); /* may be NULL */
    void (*decorate)(void *user, int cursorItem);  /* may be NULL */
} UiListDef;

/* One text column or the label: a row's box, em size and alignment. */
typedef struct UiListCol {
    int x, w;
    float size;
    int align; /* UI_ALIGN_* */
} UiListCol;

typedef struct UiListStyle {
    int y0;    /* the first slot's y (field lines) */
    int pitch; /* one slot to the next */
    UiListCol label, colA;
    UiListCol colB; /* w 0: no second column */
    int head;       /* the right column's heading: its row, 0 for none */
    int statusY;    /* the status line's y */
} UiListStyle;

typedef struct UiList {
    const UiListDef *def;
    void *user;
    int label[UI_LIST_SLOTS];
    int colA[UI_LIST_SLOTS];
    int colB[UI_LIST_SLOTS]; /* -1 without a second column */
    int status;              /* the status line's row */
    int markUp, markDown;    /* the window's marks' rows */
    int markCol;             /* 1 or 2: the marks follow column A's or B's text; 0: fixed */
    int head;                /* its heading's row, 0 for none */
    int markMaxX, markLeftX; /* right of the columns' boxes, left of them */
    int offset;              /* the item shown in slot 0 */
    int lastDir;             /* +1 / -1: the last vertical press */
} UiList;

/* Provided by settings.c: appends a port row (the Settings menu's row
   defaults: unique texel rectangle, no links); returns its property index. */
int ui_settings_add_row(int x, int y, int w, int h, int selectable, int owner, int strId,
                        const char *text, float size, int align);

/* Adds the slots' rows (label, column A and B per slot, the item links
   between slots), the status line and the window's two marks, in that
   order. */
void ui_list_build(UiList *l, const UiListDef *def, void *user, const UiListStyle *style);
/* The list as the page was entered: the first item at the top. */
void ui_list_reset(UiList *l);
/* Items now, and slots in use (the smaller of that and UI_LIST_SLOTS). */
int ui_list_count(const UiList *l);
int ui_list_shown(const UiList *l);
/* The slot whose label row is `row`, -1 for none; the item in a slot (-1
   when empty); the item under the cursor row (-1 for none). */
int ui_list_slot_of(const UiList *l, int row);
int ui_list_item_at(const UiList *l, int slot);
int ui_list_item_of_row(const UiList *l, int row);
/* Whether items are out of view above (*up) and below (*down) the window
   now; either pointer may be NULL.  Returns 1 when either is. */
int ui_list_marks(const UiList *l, int *up, int *down);
/* Fills every slot from its item (empty past the end), shows each mark
   while items are out of view its way, and calls decorate. */
void ui_list_refresh(UiList *l, int cursorRow);
/* One tick of input with the layout's cursor (lay->curItem): the heading
   skip, def->input, then the scrolling.  The proc's result. */
int ui_list_proc(UiList *l, LtProp *lay, int flags);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_UI_LIST_H */
