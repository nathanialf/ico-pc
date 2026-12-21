/* settings_marks_test.c: the window's marks (the up and down arrows beside
 * a page's rows, U+25B2 and U+25BC) on every page the Settings menu builds
 * (issue 255: Remap controls showed none, so its rows past the eighth
 * looked absent), over the shared fixture (settings_fixture.h):
 * - the list component alone (ui_list.c): no mark while every item fits,
 *   the down mark beside the last slot while items are below the window,
 *   the up mark beside the first slot while items are above it, both in
 *   the middle, through a whole walk down, the wrap to the top and a walk
 *   up; the marks dim, never the cursor's, a click on them Up or Down,
 *   right of the columns where their box fits the 640-unit grid (the
 *   Settings lists, the model list) and left of them where it does not
 *   (the model viewer's animation list); a list that grows or shrinks;
 * - every page (UI_PAGE_*), from the title and from the pause menu: each is
 *   an Options page (its window: settings.c layoutPage), a list page
 *   (ui_list.c) or one of the pages named here whose rows are a fixed
 *   count; a page of another kind fails, so a new page cannot ship without
 *   its marks.  Each page that has a layout is put in front and walked
 *   down past its last row and back up, and at every step the up mark
 *   shows exactly while rows are out of view above and the down mark
 *   exactly while rows are out of view below, each beside the window's
 *   first or last scrolling row and inside the grid; rows out of view
 *   with no mark to show fail;
 * - Remap controls, Controls and Achievements do scroll in the walk (the
 *   check is not empty), Remap controls with the second keyboard player's
 *   row too; Extras > Music holds no item here (its sounds come from the
 *   disc) and is the same list component, whose marks the first part
 *   holds at every count.
 * CPU only.  Exit 0 on success, 1 on a failure. */
#include "settings_fixture.h"

/* ---- the list component alone */

static int s_items;

static int tlCount(void *user)
{
    (void)user;
    return s_items;
}

static void tlFill(void *user, int item, UiListSlot *out)
{
    static char text[UI_LIST_SLOTS][24];
    static int at;
    (void)user;
    at = (at + 1) % UI_LIST_SLOTS;
    snprintf(text[at], sizeof(text[at]), "item %d", item);
    out->label = text[at];
}

/* the marks of l against its window; where: the caller's words */
static void checkList(const UiList *l, const char *where)
{
    const int n = ui_list_count(l), shown = ui_list_shown(l);
    const int wantUp = l->offset > 0, wantDown = l->offset + shown < n;
    int up = -1, down = -1;
    const LtProperty *u = lt_ext_prop(l->markUp), *d = lt_ext_prop(l->markDown);

    CHECK(l->markUp >= 0 && l->markDown >= 0 && u != NULL && d != NULL, "%s: the list's two marks",
          where);
    if (u == NULL || d == NULL) {
        return;
    }
    CHECK(ui_list_marks(l, &up, &down) == (wantUp || wantDown) && up == wantUp && down == wantDown,
          "%s: ui_list_marks %d %d (offset %d, %d of %d in view)", where, up, down, l->offset,
          shown, n);
    CHECK(u->defaultMask == !wantUp && u->masked == !wantUp,
          "%s: the up mark %s with %d item(s) above the window", where,
          u->defaultMask ? "hidden" : "shown", l->offset);
    CHECK(d->defaultMask == !wantDown && d->masked == !wantDown,
          "%s: the down mark %s with %d item(s) below the window", where,
          d->defaultMask ? "hidden" : "shown", n - l->offset - shown);
    if (wantUp) {
        CHECK(u->dispY == lt_ext_prop(l->label[0])->dispY, "%s: the up mark beside the first slot",
              where);
    }
    if (wantDown && shown > 0) {
        CHECK(d->dispY == lt_ext_prop(l->label[shown - 1])->dispY,
              "%s: the down mark beside the last slot in use", where);
    }
    /* inside the grid, clear of the columns, never the cursor's */
    for (int k = 0; k < 2; k++) {
        const LtProperty *m = k ? d : u;
        CHECK(m->dispX >= 0 && m->dispX + UI_LIST_MARK_W <= 640 && m->dispY >= 0 && m->dispY < 226,
              "%s: mark %d at %d, %d inside the grid", where, k, m->dispX, m->dispY);
        CHECK(!m->selectable, "%s: mark %d is never the cursor's", where, k);
        for (int s = 0; s < UI_LIST_SLOTS; s++) {
            const int cols[3] = {l->label[s], l->colA[s], l->colB[s]};
            for (int c = 0; c < 3; c++) {
                const LtProperty *r = cols[c] >= 0 ? lt_ext_prop(cols[c]) : NULL;
                CHECK(r == NULL || m->dispX >= r->dispX + r->dispW ||
                          m->dispX + UI_LIST_MARK_W <= r->dispX,
                      "%s: mark %d (x %d) clear of slot %d's column %d (%d .. %d)", where, k,
                      m->dispX, s, c, r ? r->dispX : 0, r ? r->dispX + r->dispW : 0);
            }
        }
    }
    CHECK(lt_ext_pointer_role(l->markUp) == LT_POINTER_UP &&
              lt_ext_pointer_role(l->markDown) == LT_POINTER_DOWN,
          "%s: a click on a mark is Up or Down", where);
}

/* one tick of a list as exec_layout_texture runs it: the proc, then the
   layout's own move unless the proc took it */
static void listStep(UiList *l, LtProp *lay, int flags)
{
    ui_list_proc(l, lay, flags);
    if (lt_item_select_disable == 0) {
        const LtProperty *e = lt_ext_prop(lay->curItem);
        if ((flags & LT_PAD_UP) && e->upItem >= 0) {
            lay->curItem = e->upItem;
        } else if ((flags & LT_PAD_DOWN) && e->downItem >= 0) {
            lay->curItem = e->downItem;
        }
    }
    lt_item_select_disable = 0;
    ui_list_refresh(l, lay->curItem);
}

static void testList(void)
{
    /* the Settings lists' look, Remap controls' three columns (they end
       at x 610), and the model viewer's animation list (its columns reach
       x 624: no room right of them) */
    static const struct {
        const char *name;
        int y0, pitch;
        UiListCol label, colA, colB;
        int wantX;
    } kStyle[3] = {
        {"a Settings list",
         40,
         18,
         {40, 400, 24.0f, 0},
         {440, 160, 21.0f, 0},
         {0, 0, 0.0f, 0},
         608},
        {"Remap controls",
         50,
         18,
         {40, 180, 24.0f, 0},
         {230, 180, 21.0f, 0},
         {420, 190, 21.0f, 0},
         618},
        {"the animation list",
         30,
         15,
         {404, 216, 18.0f, 0},
         {620, 4, 18.0f, 0},
         {0, 0, 0.0f, 0},
         384},
    };

    static const UiListDef def = {tlCount, tlFill, NULL, NULL, NULL};

    for (int k = 0; k < 3; k++) {
        UiListStyle st;
        UiList l;
        LtProp lay;
        char where[96];

        memset(&st, 0, sizeof(st));
        st.y0 = kStyle[k].y0;
        st.pitch = kStyle[k].pitch;
        st.label = kStyle[k].label;
        st.colA = kStyle[k].colA;
        st.colB = kStyle[k].colB;
        st.statusY = 196;
        lt_ext_reset();
        ui_settings_reset();
        s_items = 0;
        ui_list_build(&l, &def, NULL, &st);
        memset(&lay, 0, sizeof(lay));
        lay.curItem = l.label[0];
        CHECK(lt_ext_prop(l.markUp)->dispX == kStyle[k].wantX &&
                  lt_ext_prop(l.markDown)->dispX == kStyle[k].wantX,
              "%s: the marks at x %d (want %d)", kStyle[k].name, lt_ext_prop(l.markUp)->dispX,
              kStyle[k].wantX);
        /* every count that fits: no mark */
        for (s_items = 0; s_items <= UI_LIST_SLOTS; s_items++) {
            ui_list_refresh(&l, lay.curItem);
            snprintf(where, sizeof(where), "%s, %d items", kStyle[k].name, s_items);
            checkList(&l, where);
            CHECK(lt_ext_prop(l.markUp)->defaultMask && lt_ext_prop(l.markDown)->defaultMask,
                  "%s: every item in view, no mark", where);
        }
        /* one more than fits, and twenty: down the whole list, the wrap,
           and up again */
        static const int kCounts[2] = {UI_LIST_SLOTS + 1, 20};
        for (int c = 0; c < 2; c++) {
            int ups = 0, downs = 0, both = 0;
            s_items = kCounts[c];
            ui_list_reset(&l);
            lay.curItem = l.label[0];
            ui_list_refresh(&l, lay.curItem);
            for (int step = 0; step < 2 * s_items + 4; step++) {
                snprintf(where, sizeof(where), "%s, %d items, step %d", kStyle[k].name, s_items,
                         step);
                checkList(&l, where);
                const int u = !lt_ext_prop(l.markUp)->defaultMask;
                const int d = !lt_ext_prop(l.markDown)->defaultMask;
                ups += u;
                downs += d;
                both += u && d;
                listStep(&l, &lay, step < s_items + 2 ? LT_PAD_DOWN : LT_PAD_UP);
            }
            CHECK(ups > 0 && downs > 0 && (both > 0) == (s_items > UI_LIST_SLOTS + 1),
                  "%s, %d items: the walk saw the up mark %d, the down mark %d, both %d times",
                  kStyle[k].name, s_items, ups, downs, both);
        }
        /* the list shrinks under its window: the marks go */
        s_items = 3;
        l.offset = 0;
        ui_list_refresh(&l, l.label[0]);
        checkList(&l, "a list shrunk to three items");
    }
}

/* ---- every page */

/* the pages that are neither an Options page nor a list, each with the
   reason its rows can never be out of view */
static const struct {
    UiSettingsPage page;
    const char *why;
} kFixed[] = {
    {UI_PAGE_STATES, "four cards (UI_STATES_SLOTS), every one on screen"},
    {UI_PAGE_RA, "the sign-in page's fixed rows (UI_RA_ROW_COUNT, settings_ra.c)"},
    {UI_PAGE_TOUCH_LAYOUT, "the touch layout editor: no rows, the overlay draws it"},
};

static int fixedPage(UiSettingsPage p)
{
    for (size_t i = 0; i < sizeof(kFixed) / sizeof(kFixed[0]); i++) {
        if (kFixed[i].page == p) {
            return 1;
        }
    }
    return 0;
}

/* The page's rows out of view against its marks, now.  Returns the rows
   out of view (above plus below). */
static int checkPage(UiSettingsPage p, const char *where)
{
    int up = -1, down = -1;
    int above = 0, below = 0;
    const UiList *l = ui_settings_page_list(p);

    ui_settings_page_marks(p, &up, &down);
    if (l != NULL) {
        checkList(l, where);
        CHECK(up == l->markUp && down == l->markDown, "%s: the page's marks are its list's", where);
        ui_list_marks(l, &above, &below);
        return above + below;
    }
    int labels[40];
    const int n = ui_settings_page_rows(p, labels, NULL, NULL, 40);
    int first = -1, last = -1, firstY = 0, lastY = 0;
    for (int i = 0; i < n; i++) {
        const LtProperty *r = lt_ext_prop(labels[i]);
        if (ui_settings_row_shown(labels[i]) && !r->defaultMask) {
            if (first < 0) {
                first = i;
                firstY = r->dispY;
            }
            last = i;
        }
    }
    for (int i = 0; i < n; i++) {
        const LtProperty *r = lt_ext_prop(labels[i]);
        if (ui_settings_row_shown(labels[i]) && r->defaultMask) {
            above += i < first;
            below += i > first;
        }
    }
    /* the last scrolling row in view: the one before Back when rows are
       below the window (Back keeps the last slot) */
    for (int i = last - 1; below > 0 && i >= 0; i--) {
        const LtProperty *r = lt_ext_prop(labels[i]);
        if (ui_settings_row_shown(labels[i]) && !r->defaultMask) {
            lastY = r->dispY;
            break;
        }
    }
    /* a page with more rows than the window's slots has its marks, shown
       or not now */
    CHECK(n <= WIN_SLOTS || (up >= 0 && down >= 0),
          "%s: %d rows (over the window's %d slots) and no marks", where, n, WIN_SLOTS);
    CHECK(above + below == 0 || (up >= 0 && down >= 0),
          "%s: %d row(s) out of view above and %d below on a page with no marks", where, above,
          below);
    if (up >= 0) {
        const LtProperty *m = lt_ext_prop(up);
        CHECK(m->defaultMask == !(above > 0), "%s: the up mark %s with %d row(s) above", where,
              m->defaultMask ? "hidden" : "shown", above);
        CHECK(above == 0 || (m->dispY == firstY && m->dispX >= 0 && m->dispX + m->dispW <= 640),
              "%s: the up mark at %d, %d beside the first row in view (y %d)", where, m->dispX,
              m->dispY, firstY);
        CHECK(!m->selectable && lt_ext_pointer_role(up) == LT_POINTER_UP,
              "%s: the up mark is a mark", where);
    }
    if (down >= 0) {
        const LtProperty *m = lt_ext_prop(down);
        CHECK(m->defaultMask == !(below > 0), "%s: the down mark %s with %d row(s) below", where,
              m->defaultMask ? "hidden" : "shown", below);
        CHECK(below == 0 || (m->dispY == lastY && m->dispX >= 0 && m->dispX + m->dispW <= 640),
              "%s: the down mark at %d, %d beside the last scrolling row in view (y %d)", where,
              m->dispX, m->dispY, lastY);
        CHECK(!m->selectable && lt_ext_pointer_role(down) == LT_POINTER_DOWN,
              "%s: the down mark is a mark", where);
    }
    return above + below;
}

/* every page in front in turn, walked down past its end and back up;
   kb2: with the second keyboard player's row on Remap controls */
static void testPages(int title, int kb2)
{
    int scrolled[UI_PAGE_COUNT] = {0}, walked = 0;
    const int mainL = enterMain(title);
    IcoBindings *b = ico_input_live_bindings();

    ico_input_reload_bindings(b);
    b->keyboard_p2 = kb2;
    for (int p = 0; p < UI_PAGE_COUNT; p++) {
        char where[96];
        const int l = ui_settings_page_layout((UiSettingsPage)p);
        const int kind = ui_settings_page_scroll((UiSettingsPage)p, NULL, NULL, NULL);
        const int isList = ui_settings_page_list((UiSettingsPage)p) != NULL;

        /* every page is of a kind whose marks are checked below, or named
           in kFixed */
        CHECK(kind >= 0 || isList || fixedPage((UiSettingsPage)p),
              "page %d is neither an Options page nor a list: give it the window's marks, or "
              "name it in kFixed with the reason its rows always fit",
              p);
        if (l < 0 || fixedPage((UiSettingsPage)p)) {
            continue;
        }
        lt_switch_layout(l);
        if (!settle(l, 60)) {
            CHECK(0, "title %d: page %d does not come to the front (%d)", title, p,
                  current_layout_id);
            lt_switch_layout(mainL);
            settle(mainL, 60);
            continue;
        }
        frame(0);
        walked++;
        if (title && !kb2) {
            /* the audit's line: the page's rows against its slots */
            int byRule = 0, slots = 0;
            const UiList *pl = ui_settings_page_list((UiSettingsPage)p);
            ui_settings_page_scroll((UiSettingsPage)p, &byRule, NULL, &slots);
            printf("settings_marks_test: page %d: %s, %d rows to show, %d in view\n", p,
                   pl ? "list" : "options", pl ? ui_list_count(pl) : byRule,
                   pl ? ui_list_shown(pl) : slots);
        }
        const int steps =
            (isList ? ui_list_count(ui_settings_page_list((UiSettingsPage)p)) : 40) + 3;
        for (int s = 0; s < 2 * steps && current_layout_id == l; s++) {
            snprintf(where, sizeof(where), "title %d, kb2 %d, page %d, step %d", title, kb2, p, s);
            scrolled[p] += checkPage((UiSettingsPage)p, where) > 0;
            press(s < steps ? LT_PAD_DOWN : LT_PAD_UP);
        }
        CHECK(current_layout_id == l, "title %d: page %d stays in front through the walk (%d)",
              title, p, current_layout_id);
        lt_switch_layout(mainL);
        CHECK(settle(mainL, 60), "title %d: the main page again after page %d", title, p);
    }
    CHECK(walked >= 20, "title %d: %d pages walked", title, walked);
    CHECK(scrolled[UI_PAGE_REMAP] > 0, "title %d: Remap controls has rows out of view in its walk",
          title);
    CHECK(scrolled[UI_PAGE_ACHIEVEMENTS] > 0,
          "title %d: Achievements has rows out of view in its walk", title);
    CHECK(scrolled[UI_PAGE_CONTROLS] > 0, "title %d: Controls has rows out of view in its walk",
          title);
    printf("settings_marks_test: title %d, kb2 %d: %d pages walked; rows out of view on", title,
           kb2, walked);
    for (int p = 0; p < UI_PAGE_COUNT; p++) {
        if (scrolled[p]) {
            printf(" %d", p);
        }
    }
    printf("\n");
    b->keyboard_p2 = 0;
    ico_input_reload_bindings(b);
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    if (argc > 2) {
        /* the other discs: their pages on their numbers */
        CHECK(ico_region_select(argv[2]) == 0, "the %s region", argv[2]);
    }
    testList();
    for (int title = 1; title >= 0; title--) {
        testPages(title, 0);
    }
    testPages(1, 1);
    if (argc > 2) {
        CHECK(ico_region_select("pal") == 0, "the European region again");
    }
    if (failures) {
        printf("settings_marks_test%s%s: %d failure(s)\n", argc > 2 ? " " : "",
               argc > 2 ? argv[2] : "", failures);
        return 1;
    }
    printf("settings_marks_test%s%s: ok\n", argc > 2 ? " " : "", argc > 2 ? argv[2] : "");
    return 0;
}
