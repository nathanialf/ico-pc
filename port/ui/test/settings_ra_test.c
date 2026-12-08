/* settings_ra_test.c: Options > RetroAchievements (port/ui/settings_ra.c)
 * over the shared fixture (settings_fixture.h) and a fake ra_host (the
 * page's UiRaHost: a state the test sets, the sign-in's arguments copied,
 * the sign-outs counted):
 * - Options > Achievements, the one list (Main has no RetroAchievements
 *   row): Pop-ups, the account row, RetroAchievements' 32 in the set's
 *   order, Back; the column heads (Game, Account) and the header's counts;
 *   without a host the port's own list (its titles, the game's mark, the
 *   account's not available) and the account row not available; with the
 *   host's rows: signed out (RetroAchievements: Sign in, its line, a row
 *   earned here only), signed in with the set loaded (Account: the user and
 *   N / 32, both counts, the server's text, earned on both and carried over
 *   with its note, here only, on the account only, locked on both, one
 *   RetroAchievements does not track with its note), another disc (the
 *   account's mark not available, no note, the game's count alone), a row
 *   the North American disc cannot give (its note first); the account row
 *   opens the page, Back and Triangle return on that row, the next entry
 *   from Main starts on the first row; a mouse: a click on a row and on the
 *   account row; from the title and the pause menu;
 * - each state's rows: unavailable (no host, and the host's UNAVAILABLE:
 *   one line and Back); signed out (what it is, User name, Password, Sign
 *   in greyed while a field is empty, Back); signing in (the waiting line,
 *   Back); signed in (the name and each of the set's five states, Sign out,
 *   Back); failed (the message, the fields again, the cursor on Password);
 * - the character grid: Cross on User name, the fields at the top, the
 *   grid in view and Back hidden; Cross types, Square deletes, Right and
 *   Left in a loop, Down and Up through the eight rows with the view of
 *   three following (the marks), Up from the first row to the last, the
 *   space refused in a user name with the line under the grid, Triangle
 *   ends typing on the field;
 * - the platform's keyboard (a fake text query): typing begun with a
 *   button types with it, no grid, the cursor on Done; Square deletes;
 *   Enter on the user name goes to the password, Enter on the password
 *   signs in (or goes to an empty user name); Cross on Done ends typing;
 *   the window's fallback brings the grid (the tests without a query get
 *   the grid);
 * - a mouse alone: a click on a field types into it (begun with the
 *   pointer), a click on a cell types it, Done (in Back's place while
 *   typing) ends typing on a click or Cross, Up from it goes back to the
 *   grid's cell;
 * - the keyboard's side (ui_settings_ra_text_*): typed text, a character
 *   outside ASCII refused in the user name and taken in the password,
 *   control characters skipped, Backspace, Enter on to the password and to
 *   Sign in, Tab, Escape, a full field; nothing taken with no field up;
 * - the password: drawn as dots only (no row of the page holds its text),
 *   never in the log (stderr read back), handed to the host exactly, its
 *   buffer all zero right after the sign-in call, and after leaving the
 *   page by Back, by another layout (ui_settings_vsync) and a rebuild;
 * - Sign out: the first press asks again (the label), moving off forgets
 *   it, the second press signs out once;
 * - every language (the three community tables in English): the labels fit
 *   their boxes, the state's lines wrap to at most four lines and fit a
 *   row's text, the grid's prompts fit a line; the Achievements list's
 *   labels, column heads, marks and header fit, its lines in two lines;
 * - the pause menu's Achievements row (under Photo mode, the pitch of two
 *   rows): it opens the page and Back returns to the row, also after the
 *   sign-in page; from Main, Back returns to Main;
 * - the shortcut (ui_settings_achievements_key): in play Start first and
 *   the page after the pause menu's fade-in, on the pause menu the page, on
 *   the page back to the game, a late press dropped, each ignore (not
 *   built, the title, photo mode, no pause, a scene, another page) with its
 *   line; ui_settings_shortcut_blocked during a Remap capture and its
 *   cooldown, on Button configuration and in the touch layout editor.
 * CPU only.  Exit 0 on success, 1 on a failure. */
#include "settings_fixture.h"
#include "menu_font.h"
#include "settings_backup.h"  /* ui__settings_fmt */
#include "settings_newgame.h" /* UI__NOTE_SIZE */
#include "settings_ra.h"
#include "achievements.h" /* the one list: ICO_ACH_COUNT, its rows */
#include "region.h"       /* ico_region_select: a disc without a row's scene */
#include "pointer.h"
#include "ui_mouse.h"
#include "settings_wrap.h"

static IcoRaHostStatus s_st;
static char s_gotUser[128], s_gotPass[256];
static int s_signIns, s_signOuts;

static void fakeStatus(IcoRaHostStatus *out)
{
    *out = s_st;
}

static void fakeSignIn(const char *user, const char *password)
{
    s_signIns++;
    snprintf(s_gotUser, sizeof(s_gotUser), "%s", user);
    snprintf(s_gotPass, sizeof(s_gotPass), "%s", password);
    s_st.state = ICO_RA_HOST_SIGNING_IN;
    snprintf(s_st.user, sizeof(s_st.user), "%s", user);
}

static void fakeSignOut(void)
{
    s_signOuts++;
    s_st.state = ICO_RA_HOST_SIGNED_OUT;
    s_st.user[0] = '\0';
}

/* the host's merged rows: the 32 of the port's list (its titles, texts and
   points), each with the marks a case sets; 0 rows: the page falls back on
   the port's list itself */
static IcoRaHostRow s_rows[ICO_ACH_COUNT];
static unsigned s_rowN, s_rowCalls;

static unsigned fakeRowCount(void)
{
    s_rowCalls++;
    return s_rowN;
}

static int fakeRow(unsigned i, IcoRaHostRow *out)
{
    s_rowCalls++;
    if (i >= s_rowN) {
        memset(out, 0, sizeof(*out));
        return 0;
    }
    *out = s_rows[i];
    return 1;
}

/* the 32 as the host gives them with no account: the port's text, both
   marks off (the account's not signed in) */
static void fakeRows(IcoRaHostRowRa ra)
{
    memset(s_rows, 0, sizeof(s_rows));
    for (int i = 0; i < ICO_ACH_COUNT; i++) {
        IcoRaHostRow *r = &s_rows[i];
        r->ra_id = ico_ach_ra_id(i);
        r->points = ico_ach_points(i);
        snprintf(r->title, sizeof(r->title), "%s", ui_str((UiStrId)ico_ach_title_str(i)));
        snprintf(r->description, sizeof(r->description), "%s",
                 ui_str((UiStrId)ico_ach_desc_str(i)));
        r->ra = ra;
    }
    s_rowN = ICO_ACH_COUNT;
}

static const UiRaHost kHost = {fakeStatus, fakeSignIn, fakeSignOut, fakeRowCount, fakeRow};

static void setState(IcoRaHostState state, IcoRaHostGame game, const char *user, const char *msg)
{
    memset(&s_st, 0, sizeof(s_st));
    s_st.state = state;
    s_st.game = game;
    snprintf(s_st.user, sizeof(s_st.user), "%s", user ? user : "");
    snprintf(s_st.message, sizeof(s_st.message), "%s", msg ? msg : "");
}

static int R(int which)
{
    return ui__ra_row(which);
}

static int shown(int row)
{
    return row >= 0 && !lt_ext_prop(row)->masked;
}

/* the state's text row is text (before its wrap) in the active table,
   wrapped as the page wraps it (the notes' size, 560 wide) */
static int textIs(const char *text)
{
    char w[512];
    ui__settings_wrap_text(text, UI__NOTE_SIZE, 560.0f, w, sizeof(w));
    const char *got = lt_ext_row_text(ui__ra_row(UI_RA_ROW_TEXT));
    if (strcmp(got, w) != 0) {
        printf("  the text row: \"%s\", wanted \"%s\"\n", got, w);
        return 0;
    }
    return 1;
}

/* the active table's string id with the user name (or message) put in */
static const char *withName(int id, const char *name, char *buf, unsigned size)
{
    return ui__settings_fmt(id, "s", NULL, name, buf, size);
}

static int english(void)
{
    return ui_get_language() == UI_LANG_EN;
}

static int raLayout(void)
{
    return ui_settings_page_layout(UI_PAGE_RA);
}

static int cur(void)
{
    return lt_ext_layout(raLayout())->curItem;
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) {
        frame(0);
    }
}

/* the Achievements list's rows: its slots' labels and the two marks'
   cells (column A the game's, column B the account's: the row after
   column A's), the header (the layout's first row) and the status line (the
   row after the last slot's column B) */
static int s_achLabels[UI_LIST_SLOTS], s_achValues[UI_LIST_SLOTS];

static int achLayout(void)
{
    return ui_settings_page_layout(UI_PAGE_ACHIEVEMENTS);
}

static int achCur(void)
{
    return lt_ext_layout(achLayout())->curItem;
}

static void achRows(void)
{
    ui_settings_page_rows(UI_PAGE_ACHIEVEMENTS, s_achLabels, NULL, s_achValues, UI_LIST_SLOTS);
}

static int achHeader(void)
{
    return lt_ext_layout(achLayout())->first;
}

static int achStatus(void)
{
    achRows();
    return s_achValues[UI_LIST_SLOTS - 1] + 2;
}

/* the cursor's slot, -1 off the list */
static int achSlotOfCur(void)
{
    achRows();
    for (int k = 0; k < UI_LIST_SLOTS; k++) {
        if (s_achLabels[k] == achCur()) {
            return k;
        }
    }
    return -1;
}

/* the cursor row's column A (the game's mark) and B (the account's) */
static const char *markA(void)
{
    const int k = achSlotOfCur();
    return k >= 0 ? lt_ext_row_text(s_achValues[k]) : "";
}

static const char *markB(void)
{
    const int k = achSlotOfCur();
    return k >= 0 ? lt_ext_row_text(s_achValues[k] + 1) : "";
}

/* the list's cursor for a failure's message: its row, slot and label */
static const char *curDiag(void)
{
    static char d[160];
    snprintf(d, sizeof(d), "row %d, slot %d, \"%s\"", achCur(), achSlotOfCur(),
             lt_ext_row_text(achCur()));
    return d;
}

/* the account row's words for the host's state, in the active table */
static const char *accountText(char *buf, unsigned size)
{
    switch (s_st.state) {
    case ICO_RA_HOST_UNAVAILABLE:
        return ui_str(UI_STR_RA_NOT_AVAILABLE);
    case ICO_RA_HOST_SIGNING_IN:
        return withName(UI_STR_RA_SIGNING_IN, s_st.user, buf, size);
    case ICO_RA_HOST_SIGNED_IN:
        return withName(UI_STR_RA_ACCOUNT, s_st.user, buf, size);
    default:
        return ui_str(UI_STR_RA_ACCOUNT_SIGN_IN);
    }
}

/* Up from wherever the list's cursor is until it is on the account row: its
   row, -1 when Up never reaches it (no section) */
static int goAccount(void)
{
    char want[256];
    for (int k = 0; k < 200; k++) {
        ticks(1);
        if (strcmp(lt_ext_row_text(achCur()), accountText(want, sizeof(want))) == 0) {
            return achCur();
        }
        press(LT_PAD_UP);
    }
    return -1;
}

/* the list on screen: the account row, Cross, the sign-in page */
static void reopenRa(void)
{
    const int row = goAccount();
    CHECK(row >= 0, "the Achievements list has the account row");
    press(lt_ext_confirm_button());
    CHECK(settle(raLayout(), 60), "the account row opens the page (%d)", current_layout_id);
    ticks(2);
}

/* Main, Achievements, the account row: the page; the list's layout */
static int openRa(int title)
{
    const int mainL = enterMain(title);
    const int achL = openPage(mainL, -1, UI_PAGE_ACHIEVEMENTS);
    reopenRa();
    return achL;
}

/* the rows a state shows, besides the header and the grid */
static int rowsAre(const char *what, int text, int user, int pass, int signIn, int signOut,
                   int back)
{
    const int want[6] = {text, user, pass, signIn, signOut, back};
    const int rows[6] = {R(UI_RA_ROW_TEXT),    R(UI_RA_ROW_USER),     R(UI_RA_ROW_PASS),
                         R(UI_RA_ROW_SIGN_IN), R(UI_RA_ROW_SIGN_OUT), R(UI_RA_ROW_BACK)};
    int ok = 1;
    for (int k = 0; k < 6; k++) {
        if (shown(rows[k]) != want[k]) {
            printf("  %s: row %d shown %d, wanted %d\n", what, k, shown(rows[k]), want[k]);
            ok = 0;
        }
    }
    ok &= shown(R(UI_RA_ROW_HEADER));
    ok &= shown(R(UI_RA_ROW_USER_VALUE)) == user && shown(R(UI_RA_ROW_PASS_VALUE)) == pass;
    ok &= !shown(ui__ra_cell(0, 0)) && !shown(R(UI_RA_ROW_DONE));
    return ok;
}

/* the status line a row shows: its notes, then the description and the
   points, wrapped as the page wraps it (two lines at the most) */
static const char *rowLine(const IcoRaHostRow *r, int i, int readyNote, char *buf, unsigned size)
{
    char a[768], pts[64];
    const int v[1] = {(int)r->points};
    a[0] = '\0';
    const char *parts[4] = {!ico_ach_on_disc(i) ? ui_str(UI_STR_ACH_NOT_ON_DISC) : NULL,
                            readyNote ? ui_str(UI_STR_RA_ACH_NOT_CHECKED_NOTE) : NULL,
                            r->local_from_account ? ui_str(UI_STR_ACH_FROM_ACCOUNT) : NULL,
                            r->description};
    for (int k = 0; k < 4; k++) {
        const size_t n = strlen(a);
        if (parts[k] != NULL && parts[k][0] != '\0') {
            snprintf(a + n, sizeof(a) - n, "%s%s",
                     n > 0 && (unsigned char)a[n - 1] < 0x80 ? " " : "", parts[k]);
        }
    }
    const size_t n = strlen(a);
    snprintf(a + n, sizeof(a) - n, "%s%s", n > 0 ? "   " : "",
             ui__settings_fmt(UI_STR_RA_ACH_POINTS, "d", v, NULL, pts, sizeof(pts)));
    ui__settings_wrap_text(a, UI__NOTE_SIZE, 580.0f, buf, size);
    char *at = strchr(buf, '\n');
    at = at != NULL ? strchr(at + 1, '\n') : NULL;
    if (at != NULL) {
        memcpy(at, "\xE2\x80\xA6", 4);
    }
    return buf;
}

/* the header in the active table: the game's count, and the account's */
static const char *headerText(unsigned got, int account, unsigned accGot, char *buf, unsigned size)
{
    int n = snprintf(buf, size, "%s   %s %u / %d", ui_str(UI_STR_SECTION_ACHIEVEMENTS),
                     ui_str(UI_STR_ACH_COL_GAME), got, ICO_ACH_COUNT);
    if (account) {
        snprintf(buf + n, size - (unsigned)n, "   %s %u / %d", ui_str(UI_STR_ACH_COL_ACCOUNT),
                 accGot, ICO_ACH_COUNT);
    }
    return buf;
}

static void testEntry(void)
{
    char want[256], buf[512];
    const char *on = ui_str(UI_STR_ACH_MARK_ON), *off = ui_str(UI_STR_ACH_MARK_OFF),
               *none = ui_str(UI_STR_ACH_MARK_NONE);
    CHECK(ico_ach_count() == ICO_ACH_COUNT && ICO_ACH_COUNT == 32, "the one list: 32 (%d)",
          ico_ach_count());
    ui_settings_set_ra_host(NULL);
    for (int title = 1; title >= 0; title--) {
        const int mainL = enterMain(title);
        /* Main: no row of its own (its rows as in v0.12.1) */
        int labels[24];
        const int n = ui_settings_page_rows(UI_PAGE_MAIN, labels, NULL, NULL, 24);
        int onMain = 0;
        for (int k = 0; k < n; k++) {
            onMain |= lt_ext_prop(labels[k])->right == raLayout() ||
                      strcmp(lt_ext_row_text(labels[k]), ui_str(UI_STR_SECTION_RA)) == 0;
        }
        CHECK(!onMain, "title %d: Main has no RetroAchievements row", title);
        /* no host: Pop-ups, the account row (not available), the port's
           32 in the set's order with the game's mark and no account mark,
           Back; the column heads */
        const int achL = openPage(mainL, -1, UI_PAGE_ACHIEVEMENTS);
        achRows();
        CHECK(achCur() == s_achLabels[0] &&
                  strcmp(lt_ext_row_text(achCur()), ui_str(UI_STR_OPT_ACH_POPUPS)) == 0,
              "title %d: Pop-ups first (%s)", title, lt_ext_row_text(achCur()));
        CHECK(strcmp(lt_ext_row_text(achHeader() + 1), ui_str(UI_STR_ACH_COL_GAME)) == 0 &&
                  strcmp(lt_ext_row_text(achHeader() + 2), ui_str(UI_STR_ACH_COL_ACCOUNT)) == 0,
              "title %d: the column heads (%s, %s)", title, lt_ext_row_text(achHeader() + 1),
              lt_ext_row_text(achHeader() + 2));
        CHECK(strcmp(lt_ext_row_text(achHeader()), headerText(0, 0, 0, want, sizeof(want))) == 0,
              "title %d: the header (%s)", title, lt_ext_row_text(achHeader()));
        press(LT_PAD_DOWN);
        const int row = achCur();
        CHECK(strcmp(lt_ext_row_text(row), ui_str(UI_STR_RA_NOT_AVAILABLE)) == 0,
              "title %d: the account row second: not available (%s)", title, lt_ext_row_text(row));
        CHECK(strcmp(lt_ext_row_text(achStatus()), ui_str(UI_STR_RA_UNAVAILABLE)) == 0,
              "title %d: its line (%s)", title, lt_ext_row_text(achStatus()));
        for (int i = 0; i < ICO_ACH_COUNT; i++) {
            press(LT_PAD_DOWN);
            const char *t = ui_str((UiStrId)ico_ach_title_str(i));
            const char *got = lt_ext_row_text(achCur());
            CHECK(strcmp(got, t) == 0 ||
                      (strlen(got) > 3 && strcmp(got + strlen(got) - 3, "\xE2\x80\xA6") == 0 &&
                       strncmp(got, t, strlen(got) - 3) == 0),
                  "title %d: row %d is the set's %u (%s, wanted %s)", title, i, ico_ach_ra_id(i),
                  got, t);
            CHECK(strcmp(markA(), off) == 0 && strcmp(markB(), none) == 0,
                  "title %d: row %d: game locked, account not available (%s, %s)", title, i,
                  markA(), markB());
        }
        press(LT_PAD_DOWN);
        CHECK(strcmp(lt_ext_row_text(achCur()), ui_str(UI_STR_BACK)) == 0,
              "title %d: Back after the 32 (%s)", title, lt_ext_row_text(achCur()));
        /* Up from Back through the 32 reaches the account row (the list
           scrolled: the row is in another slot now, Pop-ups above the
           window); it opens the page: one line and Back; Back and Triangle
           return to the list on that row */
        press(LT_PAD_UP);
        const int up = goAccount();
        /* against the words, not the row kept from the entry: the list
           scrolled, and that row index now holds another item's text */
        CHECK(up >= 0 && strcmp(lt_ext_row_text(achCur()), ui_str(UI_STR_RA_NOT_AVAILABLE)) == 0,
              "title %d: Up to the account row (goAccount %d; cursor: %s; wanted \"%s\")", title,
              up, curDiag(), ui_str(UI_STR_RA_NOT_AVAILABLE));
        press(lt_ext_confirm_button());
        CHECK(settle(raLayout(), 60), "title %d: the page opens", title);
        ticks(2);
        CHECK(rowsAre("unavailable", 1, 0, 0, 0, 0, 1), "title %d: one line and Back", title);
        CHECK(cur() == R(UI_RA_ROW_BACK), "title %d: the cursor on Back", title);
        press(lt_ext_confirm_button());
        CHECK(settle(achL, 60) && achCur() == up,
              "title %d: Back to Achievements on the account row (cursor: %s; wanted row %d)",
              title, curDiag(), up);
        press(lt_ext_confirm_button());
        CHECK(settle(raLayout(), 60), "title %d: again", title);
        ticks(2);
        press(LT_PAD_TRIANGLE);
        CHECK(settle(achL, 60) && achCur() == up,
              "title %d: Triangle back on the row (cursor: %s; wanted row %d)", title, curDiag(),
              up);
        /* the next entry from Main: the first row again */
        press(LT_PAD_TRIANGLE);
        CHECK(settle(mainL, 60), "title %d: Main", title);
        openPage(mainL, -1, UI_PAGE_ACHIEVEMENTS);
        achRows();
        CHECK(achCur() == s_achLabels[0], "title %d: a new entry on the first row (\"%s\")", title,
              lt_ext_row_text(achCur()));
    }

    /* the host, signed out: RetroAchievements: Sign in; the rows' game
       marks as the host gives them (one earned here), no account mark */
    ui_settings_set_ra_host(&kHost);
    fakeRows(ICO_RA_HOST_ROW_NOT_SIGNED_IN);
    s_rows[0].local_unlocked = 1;
    s_rowCalls = 0;
    setState(ICO_RA_HOST_SIGNED_OUT, ICO_RA_GAME_NONE, NULL, NULL);
    {
        const int mainL = enterMain(1);
        openPage(mainL, -1, UI_PAGE_ACHIEVEMENTS);
    }
    CHECK(s_rowCalls > 0, "the list asks the host for its rows");
    CHECK(goAccount() >= 0 &&
              strcmp(lt_ext_row_text(achCur()), ui_str(UI_STR_RA_ACCOUNT_SIGN_IN)) == 0,
          "signed out: the account row (%s)", lt_ext_row_text(achCur()));
    ui__settings_wrap_text(ui_str(UI_STR_RA_SIGN_IN_NOTE), UI__NOTE_SIZE, 580.0f, buf, sizeof(buf));
    CHECK(strcmp(lt_ext_row_text(achStatus()), buf) == 0, "signed out: the line (%s)",
          lt_ext_row_text(achStatus()));
    CHECK(strcmp(lt_ext_row_text(achHeader()), headerText(1, 0, 0, want, sizeof(want))) == 0,
          "signed out: the game's count (%s)", lt_ext_row_text(achHeader()));
    press(LT_PAD_DOWN);
    CHECK(strcmp(markA(), on) == 0 && strcmp(markB(), none) == 0,
          "signed out: row 0 earned here, the account not available (%s, %s)", markA(), markB());
    CHECK(strcmp(lt_ext_row_text(achStatus()), rowLine(&s_rows[0], 0, 0, buf, sizeof(buf))) == 0,
          "signed out: row 0's line (%s), wanted (%s)", lt_ext_row_text(achStatus()), buf);

    /* signed in, the set loaded: the server's text, both marks; earned on
       both (carried over: its note), here only, on the account only,
       locked on both, not tracked by RetroAchievements (its note) */
    setState(ICO_RA_HOST_SIGNED_IN, ICO_RA_GAME_READY, "ada", NULL);
    s_st.unlocked = 2;
    s_st.total = 32;
    fakeRows(ICO_RA_HOST_ROW_LOCKED);
    for (int i = 0; i < ICO_ACH_COUNT; i++) {
        s_rows[i].text_from_server = 1;
    }
    snprintf(s_rows[0].title, sizeof(s_rows[0].title), "Server title \xE9\x9B\xAA");
    snprintf(s_rows[0].description, sizeof(s_rows[0].description),
             "Caf\xC3\xA9 \xF0\x9F\x8F\x86 from the server");
    s_rows[0].local_unlocked = s_rows[0].local_from_account = 1;
    s_rows[0].ra = ICO_RA_HOST_ROW_UNLOCKED;
    s_rows[1].local_unlocked = 1;               /* here only */
    s_rows[2].ra = ICO_RA_HOST_ROW_UNLOCKED;    /* the account only */
    s_rows[4].ra = ICO_RA_HOST_ROW_NOT_CHECKED; /* switched off */
    ticks(2);
    CHECK(goAccount() >= 0 &&
              strcmp(lt_ext_row_text(achCur()), accountText(want, sizeof(want))) == 0 &&
              strstr(lt_ext_row_text(achCur()), "ada") != NULL && strcmp(markB(), "2 / 32") == 0,
          "signed in: Account: ada, 2 / 32 (%s, %s)", lt_ext_row_text(achCur()), markB());
    CHECK(strcmp(lt_ext_row_text(achHeader()), headerText(2, 1, 2, want, sizeof(want))) == 0,
          "signed in: both counts (%s)", lt_ext_row_text(achHeader()));

    static const struct {
        int game, account; /* 1 the mark on, 0 off, -1 not available */
        int note;          /* RetroAchievements' not-tracked note */
    } kWant[5] = {{1, 1, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 0}, {0, -1, 1}};

    for (int i = 0; i < 5; i++) {
        press(LT_PAD_DOWN);
        const char *got = lt_ext_row_text(achCur());
        CHECK(strncmp(got, s_rows[i].title, 6) == 0, "signed in: row %d's title (%s)", i, got);
        CHECK(strcmp(markA(), kWant[i].game ? on : off) == 0 &&
                  strcmp(markB(), kWant[i].account > 0    ? on
                                  : kWant[i].account == 0 ? off
                                                          : none) == 0,
              "signed in: row %d's marks (%s, %s)", i, markA(), markB());
        CHECK(strcmp(lt_ext_row_text(achStatus()),
                     rowLine(&s_rows[i], i, kWant[i].note, buf, sizeof(buf))) == 0,
              "signed in: row %d's line (%s), wanted (%s)", i, lt_ext_row_text(achStatus()), buf);
    }

    /* another disc: signed in, no set: the account's mark not available,
       no not-tracked note, the game's count alone */
    setState(ICO_RA_HOST_SIGNED_IN, ICO_RA_GAME_UNKNOWN, "ada", NULL);
    fakeRows(ICO_RA_HOST_ROW_NOT_CHECKED);
    ticks(2);
    CHECK(strcmp(markA(), off) == 0 && strcmp(markB(), none) == 0,
          "another disc: the account not available (%s, %s)", markA(), markB());
    CHECK(strcmp(lt_ext_row_text(achStatus()), rowLine(&s_rows[4], 4, 0, buf, sizeof(buf))) == 0,
          "another disc: no not-tracked note (%s)", lt_ext_row_text(achStatus()));
    CHECK(strcmp(lt_ext_row_text(achHeader()), headerText(0, 0, 0, want, sizeof(want))) == 0,
          "another disc: the game's count alone (%s)", lt_ext_row_text(achHeader()));
    /* a disc without a row's scene: the line says so first (the North
       American disc has no cart room's drawbridge: Shortcut) */
    {
        const char *slug = ico_region_cur()->slug;
        int i = -1;
        CHECK(ico_region_select("ntsc") == 0, "the North American disc");
        for (int k = 0; k < ICO_ACH_COUNT && i < 0; k++) {
            i = ico_ach_on_disc(k) ? -1 : k;
        }
        CHECK(i >= 0, "a row the North American disc cannot give");
        if (i >= 0) {
            ui__ach_items();
            ui__ach_decorate(1 + i, achHeader(), achStatus());
            CHECK(strcmp(lt_ext_row_text(achStatus()),
                         rowLine(&s_rows[i], i, 0, buf, sizeof(buf))) == 0,
                  "row %d: not on this disc, first (%s)", i, lt_ext_row_text(achStatus()));
        }
        CHECK(ico_region_select(slug) == 0, "the %s disc again", slug);
    }
    press(LT_PAD_TRIANGLE);
    CHECK(settle(ui_settings_page_layout(UI_PAGE_MAIN), 60), "Back to Main");
    s_rowN = 0;
}

static void testStates(void)
{
    char want[256];
    ui_settings_set_ra_host(&kHost);
    setState(ICO_RA_HOST_SIGNED_OUT, ICO_RA_GAME_NONE, NULL, NULL);
    openRa(0);
    CHECK(rowsAre("signed out", 1, 1, 1, 1, 0, 1), "signed out: the text, the fields, Sign in");
    CHECK(textIs(ui_str(UI_STR_RA_ABOUT)), "signed out: what it is, in the active table");
    CHECK(!english() ||
              strncmp(lt_ext_row_text(R(UI_RA_ROW_TEXT)), "Earn the European disc", 22) == 0,
          "signed out: the English words (%s)", lt_ext_row_text(R(UI_RA_ROW_TEXT)));
    CHECK(cur() == R(UI_RA_ROW_USER), "signed out: the cursor on User name");
    CHECK(lt_ext_row_dim(R(UI_RA_ROW_SIGN_IN)) == 1, "Sign in greyed with empty fields");
    /* the loop: User name, Password, Sign in, Back */
    CHECK(lt_ext_prop(R(UI_RA_ROW_USER))->downItem == R(UI_RA_ROW_PASS) &&
              lt_ext_prop(R(UI_RA_ROW_PASS))->downItem == R(UI_RA_ROW_SIGN_IN) &&
              lt_ext_prop(R(UI_RA_ROW_SIGN_IN))->downItem == R(UI_RA_ROW_BACK) &&
              lt_ext_prop(R(UI_RA_ROW_BACK))->downItem == R(UI_RA_ROW_USER),
          "signed out: the rows in a loop");
    /* Sign in with empty fields: nothing asked */
    lt_ext_layout(raLayout())->curItem = R(UI_RA_ROW_SIGN_IN);
    press(lt_ext_confirm_button());
    CHECK(s_signIns == 0, "Sign in with empty fields: nothing asked");

    setState(ICO_RA_HOST_SIGNING_IN, ICO_RA_GAME_NONE, "ada", NULL);
    ticks(2);
    CHECK(rowsAre("signing in", 1, 0, 0, 0, 0, 1), "signing in: the line and Back");
    {
        char a[256];
        CHECK(textIs(withName(UI_STR_RA_SIGNING_IN, "ada", a, sizeof(a))),
              "signing in: the line in the active table");
        CHECK(strstr(lt_ext_row_text(R(UI_RA_ROW_TEXT)), "ada") != NULL,
              "signing in: the user name is in the line (%s)", lt_ext_row_text(R(UI_RA_ROW_TEXT)));
        CHECK(!english() || strcmp(lt_ext_row_text(R(UI_RA_ROW_TEXT)), "Signing in as ada…") == 0,
              "signing in: the English line (%s)", lt_ext_row_text(R(UI_RA_ROW_TEXT)));
    }
    CHECK(cur() == R(UI_RA_ROW_BACK), "signing in: the cursor on Back");

    static const struct {
        IcoRaHostGame game;
        int str;
        const char *line; /* English */
    } kGames[] = {
        {ICO_RA_GAME_NONE, UI_STR_RA_GAME_NONE, "The achievements load when you play."},
        {ICO_RA_GAME_LOADING, UI_STR_RA_GAME_LOADING, "Loading the achievements…"},
        {ICO_RA_GAME_READY, UI_STR_RA_GAME_READY, "3 of 32 achievements unlocked."},
        {ICO_RA_GAME_UNKNOWN, UI_STR_RA_GAME_UNKNOWN,
         "RetroAchievements has no set for this disc."},
        {ICO_RA_GAME_FAILED, UI_STR_RA_GAME_FAILED, "The achievements could not be fetched."},
    };

    for (unsigned k = 0; k < sizeof(kGames) / sizeof(kGames[0]); k++) {
        setState(ICO_RA_HOST_SIGNED_IN, kGames[k].game, "ada", NULL);
        s_st.unlocked = 3;
        s_st.total = 32;
        ticks(2);
        CHECK(rowsAre("signed in", 1, 0, 0, 0, 1, 1), "signed in %d: the lines, Sign out, Back", k);
        /* the active table's two sentences: a space after a full stop of
           ASCII (the Latin and Hangul tables), none after 。 */
        char a[256], g[160];
        const int v[2] = {3, 32};
        const char *in = withName(UI_STR_RA_SIGNED_IN, "ada", a, sizeof(a));
        const char *line = kGames[k].str == UI_STR_RA_GAME_READY
                               ? ui__settings_fmt(UI_STR_RA_GAME_READY, "dd", v, NULL, g, sizeof(g))
                               : ui_str((UiStrId)kGames[k].str);
        snprintf(want, sizeof(want), "%s%s%s", in,
                 (unsigned char)in[strlen(in) - 1] < 0x80 ? " " : "", line);
        CHECK(textIs(want), "signed in, game %d: the lines in the active table", k);
        CHECK(strstr(lt_ext_row_text(R(UI_RA_ROW_TEXT)), "ada") != NULL &&
                  (kGames[k].game != ICO_RA_GAME_READY ||
                   strstr(lt_ext_row_text(R(UI_RA_ROW_TEXT)), "32") != NULL),
              "signed in, game %d: the name (and the counts) put in", k);
        if (english()) {
            char flat[256];
            snprintf(flat, sizeof(flat), "%s", lt_ext_row_text(R(UI_RA_ROW_TEXT)));
            for (char *p = flat; *p; p++) {
                *p = *p == '\n' ? ' ' : *p;
            }
            snprintf(want, sizeof(want), "Signed in as ada. %s", kGames[k].line);
            CHECK(strcmp(flat, want) == 0, "signed in, game %d: \"%s\" (\"%s\")", k, flat, want);
        }
    }

    setState(ICO_RA_HOST_FAILED, ICO_RA_GAME_NONE, "ada", "Invalid user/password combination.");
    ticks(2);
    CHECK(rowsAre("failed", 1, 1, 1, 1, 0, 1), "failed: the message, the fields again");
    {
        char a[256];
        CHECK(
            textIs(withName(UI_STR_RA_FAILED, "Invalid user/password combination.", a, sizeof(a))),
            "failed: the message in the active table");
        CHECK(!english() || strcmp(lt_ext_row_text(R(UI_RA_ROW_TEXT)),
                                   "Sign-in failed: Invalid user/password combination.") == 0,
              "failed: the English message (%s)", lt_ext_row_text(R(UI_RA_ROW_TEXT)));
    }
    CHECK(cur() == R(UI_RA_ROW_PASS), "failed: the cursor on Password");
    setState(ICO_RA_HOST_FAILED, ICO_RA_GAME_NONE, "ada", NULL);
    ticks(2);
    CHECK(strcmp(lt_ext_row_text(R(UI_RA_ROW_TEXT)), ui_str(UI_STR_RA_FAILED_PLAIN)) == 0,
          "failed with no message: the plain line");
    press(LT_PAD_TRIANGLE);
}

/* the cell the grid's cursor is on, and that it is the layout's cursor */
static char gridChar(void)
{
    static const char *const kRows[] = {"abcdefghijklm",  "nopqrstuvwxyz", "ABCDEFGHIJKLM",
                                        "NOPQRSTUVWXYZ",  "0123456789.-_", "!@#$%^&*()+=?",
                                        "[]{}<>,;:'\"`~", "/\\| "};
    int r, c, v;
    ui__ra_grid_cursor(&r, &c, &v);
    CHECK(cur() == ui__ra_cell(r - v, c), "the layout's cursor is the grid's (%d, %d)", r, c);
    return kRows[r][c];
}

static void testGrid(void)
{
    int r, c, v;
    ui_settings_set_ra_host(&kHost);
    setState(ICO_RA_HOST_SIGNED_OUT, ICO_RA_GAME_NONE, NULL, NULL);
    openRa(1);
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_NONE, "no field before Cross");
    ui_settings_ra_text_input("ignored");
    CHECK(ui__ra_user()[0] == '\0', "text with no field up: not taken");
    press(lt_ext_confirm_button());
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_USER, "Cross on User name: typing it");
    CHECK(lt_ext_prop(R(UI_RA_ROW_USER))->dispY == UI_SETTINGS_WIN_Y0 &&
              lt_ext_prop(R(UI_RA_ROW_PASS))->dispY == UI_SETTINGS_WIN_Y0 + UI_SETTINGS_WIN_PITCH,
          "typing: the fields at the top (%d, %d)", lt_ext_prop(R(UI_RA_ROW_USER))->dispY,
          lt_ext_prop(R(UI_RA_ROW_PASS))->dispY);
    CHECK(!shown(R(UI_RA_ROW_BACK)) && !shown(R(UI_RA_ROW_SIGN_IN)) && !shown(R(UI_RA_ROW_TEXT)),
          "typing: Back, Sign in and the text hidden");
    for (int s = 0; s < UI_RA_GRID_VIEW; s++) {
        CHECK(shown(ui__ra_cell(s, 0)) && shown(ui__ra_cell(s, UI_RA_GRID_COLS - 1)),
              "typing: grid row %d in view", s);
    }
    CHECK(!shown(R(UI_RA_ROW_MARK_UP)) && shown(R(UI_RA_ROW_MARK_DOWN)),
          "the marks: rows below, none above");
    CHECK(gridChar() == 'a', "the grid starts on a");
    press(lt_ext_confirm_button());
    press(LT_PAD_RIGHT);
    CHECK(gridChar() == 'b', "Right: b");
    press(lt_ext_confirm_button());
    press(LT_PAD_LEFT);
    press(LT_PAD_LEFT);
    CHECK(gridChar() == 'm', "Left from a: m (a loop)");
    press(LT_PAD_DOWN);
    press(LT_PAD_DOWN);
    CHECK(gridChar() == 'M', "Down twice: M");
    press(lt_ext_confirm_button());
    CHECK(strcmp(ui__ra_user(), "abM") == 0, "typed abM (%s)", ui__ra_user());
    CHECK(strcmp(lt_ext_row_text(R(UI_RA_ROW_USER_VALUE)), "abM_") == 0,
          "the field shows the text and the cursor (%s)", lt_ext_row_text(R(UI_RA_ROW_USER_VALUE)));
    press(LT_PAD_SQUARE);
    CHECK(strcmp(ui__ra_user(), "ab") == 0, "Square deleted (%s)", ui__ra_user());
    for (int k = 0; k < 5; k++) {
        press(LT_PAD_DOWN);
    }
    ui__ra_grid_cursor(&r, &c, &v);
    CHECK(r == 7 && c == 3 && v == UI_RA_GRID_ROWS - UI_RA_GRID_VIEW,
          "Down to the last row: the space cell, the view at the end (%d, %d, %d)", r, c, v);
    CHECK(gridChar() == ' ', "the space cell");
    CHECK(strcmp(lt_ext_row_text(cur()), ui_str(UI_STR_RA_SPACE)) == 0 &&
              lt_ext_prop(cur())->dispW > 300,
          "the space cell: its word, wide (%s, %d)", lt_ext_row_text(cur()),
          lt_ext_prop(cur())->dispW);
    CHECK(shown(R(UI_RA_ROW_MARK_UP)) && !shown(R(UI_RA_ROW_MARK_DOWN)),
          "the marks: rows above, none below");
    CHECK(!shown(ui__ra_cell(UI_RA_GRID_VIEW - 1, 4)),
          "the last row's cells past the space hidden");
    press(lt_ext_confirm_button());
    CHECK(strcmp(ui__ra_user(), "ab") == 0 && shown(R(UI_RA_ROW_EDIT_NOTE)) &&
              strcmp(lt_ext_row_text(R(UI_RA_ROW_EDIT_NOTE)), ui_str(UI_STR_RA_REFUSED)) == 0,
          "a space in a user name: refused, the line says so");
    press(LT_PAD_LEFT);
    CHECK(gridChar() == '|', "Left from the space: |");
    press(lt_ext_confirm_button());
    CHECK(!shown(R(UI_RA_ROW_EDIT_NOTE)), "a taken character: the line goes");
    press(LT_PAD_DOWN);
    ui__ra_grid_cursor(&r, &c, &v);
    CHECK(r == 0 && v == 0, "Down from the last row: the first (%d, view %d)", r, v);
    press(LT_PAD_UP);
    ui__ra_grid_cursor(&r, &c, &v);
    CHECK(r == 7 && v == UI_RA_GRID_ROWS - UI_RA_GRID_VIEW, "Up from the first row: the last");
    /* the keyboard */
    ui_settings_ra_text_input("cd\n\t");
    CHECK(strcmp(ui__ra_user(), "ab|cd") == 0, "typed text, control characters skipped (%s)",
          ui__ra_user());
    ui_settings_ra_text_input("\xC3\xA9"); /* é */
    CHECK(strcmp(ui__ra_user(), "ab|cd") == 0, "é refused in a user name");
    ui_settings_ra_text_key(UI_RA_KEY_BACKSPACE);
    CHECK(strcmp(ui__ra_user(), "ab|c") == 0, "Backspace (%s)", ui__ra_user());
    press(LT_PAD_TRIANGLE);
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_NONE && cur() == R(UI_RA_ROW_USER),
          "Triangle: typing ends on User name");
    CHECK(shown(R(UI_RA_ROW_BACK)) && shown(R(UI_RA_ROW_TEXT)) &&
              lt_ext_prop(R(UI_RA_ROW_USER))->dispY ==
                  UI_SETTINGS_WIN_Y0 + 3 * UI_SETTINGS_WIN_PITCH,
          "typing ended: the page as it was");
    CHECK(strcmp(lt_ext_row_text(R(UI_RA_ROW_USER_VALUE)), "ab|c") == 0, "the field (%s)",
          lt_ext_row_text(R(UI_RA_ROW_USER_VALUE)));
    /* a full user name */
    press(lt_ext_confirm_button());
    for (int k = 0; k < 80; k++) {
        ui_settings_ra_text_input("x");
    }
    CHECK(strlen(ui__ra_user()) == UI_RA_USER_MAX - 1, "the user name holds %d bytes (%u)",
          UI_RA_USER_MAX - 1, (unsigned)strlen(ui__ra_user()));
    ticks(1);
    CHECK(shown(R(UI_RA_ROW_EDIT_NOTE)) &&
              strcmp(lt_ext_row_text(R(UI_RA_ROW_EDIT_NOTE)), ui_str(UI_STR_RA_FULL)) == 0,
          "a full field: the line says so");
    CHECK(strncmp(lt_ext_row_text(R(UI_RA_ROW_USER_VALUE)), "\xE2\x80\xA6", 3) == 0,
          "a long name shows its end after an ellipsis (%s)",
          lt_ext_row_text(R(UI_RA_ROW_USER_VALUE)));
    ui_settings_ra_text_key(UI_RA_KEY_ESCAPE);
    ticks(1);
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_NONE && cur() == R(UI_RA_ROW_USER),
          "Escape: typing ends on User name");
    press(LT_PAD_TRIANGLE);
}

/* one Main tick as main.c runs it: the pointer's tick, then the layouts */
static void mouseFrame(void)
{
    pad[0].flags = pad[0].now = 0;
    ui_mouse_tick();
    frame(pad[0].flags);
}

/* the pointer on the middle of row j (a 640 x 480 view), one tick */
static void pointAt(int j)
{
    const LtProperty *e = lt_ext_prop(j);
    const float gx = (float)e->dispX + (float)(e->dispW ? e->dispW : e->texW) * 0.5f;
    const float gy = 2.0f * (float)e->dispY + (float)(e->dispH ? e->dispH : e->texH) * 0.5f;
    ico_pointer_move(gx / 640.0f, (gy - 2.0f) / 448.0f);
    mouseFrame();
}

static void click(int j)
{
    pointAt(j);
    ico_pointer_button(1);
    ico_pointer_button(0);
    mouseFrame();
    mouseFrame();
}

/* Done's state for a failure's message: its row, y, mask and links, the
   cursor's row, the field typed into */
static const char *doneDiag(void)
{
    static char b[200];
    const int d = R(UI_RA_ROW_DONE);
    const LtProperty *p = lt_ext_prop(d);
    snprintf(b, sizeof(b),
             "Done row %d, y %d, h %d, masked %d, up %d, down %d; cursor %d; field %d", d, p->dispY,
             p->dispH, p->masked, p->upItem, p->downItem, cur(), ui_settings_ra_text_field());
    return b;
}

/* a mouse alone: a click on User name types into it (begun with the
   pointer), a click on a cell types its character, Done (in Back's place
   while typing) ends the typing on the field; Up from Done goes back to
   the grid's cell, Cross on Done ends it too */
static void testMouse(void)
{
    ui_settings_set_ra_host(&kHost);
    setState(ICO_RA_HOST_SIGNED_OUT, ICO_RA_GAME_NONE, NULL, NULL);
    openRa(1);
    CHECK(!shown(R(UI_RA_ROW_DONE)), "no Done before typing");
    ui_mouse_reset();
    ui_mouse_set_view(640, 480, 0, 0, 640, 480);
    click(R(UI_RA_ROW_USER));
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_USER && ui_settings_ra_text_by_pointer(),
          "a click on User name: typing it, begun with the pointer (%d, %d)",
          ui_settings_ra_text_field(), ui_settings_ra_text_by_pointer());
    CHECK(shown(R(UI_RA_ROW_DONE)) && !shown(R(UI_RA_ROW_BACK)) &&
              lt_ext_prop(R(UI_RA_ROW_DONE))->dispY == lt_ext_prop(R(UI_RA_ROW_BACK))->dispY &&
              strcmp(lt_ext_row_text(R(UI_RA_ROW_DONE)), ui_str(UI_STR_RA_DONE)) == 0,
          "typing: Done in Back's place (%s)", lt_ext_row_text(R(UI_RA_ROW_DONE)));
    click(ui__ra_cell(1, 2)); /* p */
    click(ui__ra_cell(0, 3)); /* d */
    CHECK(strcmp(ui__ra_user(), "pd") == 0, "clicks on cells type (%s)", ui__ra_user());
    pointAt(R(UI_RA_ROW_DONE));
    CHECK(cur() == R(UI_RA_ROW_DONE) && ui_settings_ra_text_field() == UI_RA_FIELD_USER,
          "the pointer on Done: the cursor there, still typing (%s)", doneDiag());
    click(R(UI_RA_ROW_DONE));
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_NONE && cur() == R(UI_RA_ROW_USER),
          "a click on Done: typing ends on User name (%s)", doneDiag());
    CHECK(strcmp(ui__ra_user(), "pd") == 0 && !shown(R(UI_RA_ROW_DONE)) && shown(R(UI_RA_ROW_BACK)),
          "the name kept, Done gone, Back again (%s, \"%s\")", doneDiag(), ui__ra_user());
    /* the pad: on Done (the pointer put it there), Up goes back to the
       grid's cell; Cross on Done ends typing on Password */
    lt_ext_layout(raLayout())->curItem = R(UI_RA_ROW_PASS);
    press(lt_ext_confirm_button());
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_PASSWORD, "Cross on Password: typing it (%s)",
          doneDiag());
    int r0, c0, v0, r1, c1, v1;
    ui__ra_grid_cursor(&r0, &c0, &v0);
    pointAt(R(UI_RA_ROW_DONE));
    CHECK(cur() == R(UI_RA_ROW_DONE), "the pointer on Done again (%s)", doneDiag());
    press(LT_PAD_UP);
    ui__ra_grid_cursor(&r1, &c1, &v1);
    CHECK(r1 == r0 && c1 == c0 && cur() == ui__ra_cell(r1 - v1, c1),
          "Up from Done: the grid's cell as it was (%d,%d / %d,%d; %s)", r0, c0, r1, c1,
          doneDiag());
    pointAt(R(UI_RA_ROW_DONE));
    press(lt_ext_confirm_button());
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_NONE && cur() == R(UI_RA_ROW_PASS),
          "Cross on Done: typing ends on Password (%s)", doneDiag());
    ui_mouse_set_view(0, 0, 0, 0, 0, 0);
    ui_mouse_reset();
    press(LT_PAD_TRIANGLE);
}

/* the Achievements list with a mouse: a click on a row puts the cursor on
   it (its line under the list), a click on the account row opens the
   sign-in page */
static void testAchMouse(void)
{
    char buf[512];
    ui_settings_set_ra_host(&kHost);
    fakeRows(ICO_RA_HOST_ROW_NOT_SIGNED_IN);
    setState(ICO_RA_HOST_SIGNED_OUT, ICO_RA_GAME_NONE, NULL, NULL);
    const int achL = openPage(enterMain(1), -1, UI_PAGE_ACHIEVEMENTS);
    ui_mouse_reset();
    ui_mouse_set_view(640, 480, 0, 0, 640, 480);
    achRows();
    const int first = s_achLabels[2]; /* Pop-ups, the account row, row 0 */
    click(first);
    CHECK(achCur() == first && strcmp(lt_ext_row_text(achStatus()),
                                      rowLine(&s_rows[0], 0, 0, buf, sizeof(buf))) == 0,
          "a click on row 0: the cursor and its line (%d, %s)", achCur(),
          lt_ext_row_text(achStatus()));
    click(s_achLabels[1]);
    CHECK(settle(raLayout(), 60), "a click on the account row opens the page (%d)",
          current_layout_id);
    ticks(2);
    press(LT_PAD_TRIANGLE);
    CHECK(settle(achL, 60) && achCur() == s_achLabels[1], "back on the account row (cursor: %s)",
          curDiag());
    /* the pointer put away, as testMouse leaves it: a later button press
       is a button's, not the pointer's */
    ui_mouse_set_view(0, 0, 0, 0, 0, 0);
    ui_mouse_reset();
    s_rowN = 0;
}

/* the window's text query, faked: the platform's keyboard (a phone's
   on-screen one, a computer's), or none (the grid) */
static int s_textWay = UI_RA_TEXT_SYSTEM;

static int fakeTextQuery(void)
{
    return s_textWay;
}

static int gridShown(void)
{
    int n = 0;
    for (int v = 0; v < UI_RA_GRID_VIEW; v++) {
        for (int c = 0; c < UI_RA_GRID_COLS; c++) {
            n += shown(ui__ra_cell(v, c));
        }
    }
    return n + shown(R(UI_RA_ROW_MARK_UP)) + shown(R(UI_RA_ROW_MARK_DOWN));
}

/* a phone (or a computer with a keyboard): typing begun with a button
   types with the platform's keyboard, no grid; the cursor on Done; Enter
   on the user name goes to the password, Enter on the password signs in;
   Square deletes; Cross on Done ends typing; the window falling back (its
   text input failed) brings the grid */
static void testSystem(void)
{
    ui_settings_set_ra_host(&kHost);
    ui_settings_set_ra_text_query(fakeTextQuery);
    s_textWay = UI_RA_TEXT_SYSTEM;
    setState(ICO_RA_HOST_SIGNED_OUT, ICO_RA_GAME_NONE, NULL, NULL);
    s_signIns = 0;
    const int achL = openRa(0);
    CHECK(cur() == R(UI_RA_ROW_USER), "system: on User name");
    press(lt_ext_confirm_button()); /* a pad button, not a tap */
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_USER && !ui_settings_ra_text_by_pointer() &&
              ui_settings_ra_text_system(),
          "a button on User name: typing it with the system's keyboard (%d, %d, %d)",
          ui_settings_ra_text_field(), ui_settings_ra_text_by_pointer(),
          ui_settings_ra_text_system());
    CHECK(gridShown() == 0, "system: no grid, no marks (%d shown)", gridShown());
    CHECK(shown(R(UI_RA_ROW_DONE)) && cur() == R(UI_RA_ROW_DONE) && !shown(R(UI_RA_ROW_BACK)),
          "system: Done in Back's place, the cursor on it (cursor %d, Done %d)", cur(),
          R(UI_RA_ROW_DONE));
    CHECK(lt_ext_prop(R(UI_RA_ROW_USER))->dispY == UI_SETTINGS_WIN_Y0,
          "system: the fields at the top, above a phone's keyboard (%d)",
          lt_ext_prop(R(UI_RA_ROW_USER))->dispY);
    ui_settings_ra_text_input("adx");
    press(LT_PAD_SQUARE);
    ui_settings_ra_text_input("a");
    CHECK(strcmp(ui__ra_user(), "ada") == 0, "system: typed, Square deleted (%s)", ui__ra_user());
    press(LT_PAD_DOWN); /* the pad moves nothing */
    CHECK(cur() == R(UI_RA_ROW_DONE) && ui_settings_ra_text_field() == UI_RA_FIELD_USER,
          "system: Down keeps the cursor on Done (cursor %d)", cur());
    ui_settings_ra_text_key(UI_RA_KEY_ENTER);
    ticks(1);
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_PASSWORD && ui_settings_ra_text_system() &&
              cur() == R(UI_RA_ROW_DONE),
          "Enter on the user name: the password, still the system's keyboard (%d)",
          ui_settings_ra_text_field());
    ui_settings_ra_text_input("pw");
    ui_settings_ra_text_key(UI_RA_KEY_ENTER);
    ticks(1);
    CHECK(s_signIns == 1 && strcmp(s_gotUser, "ada") == 0 && strcmp(s_gotPass, "pw") == 0,
          "Enter on the password signs in (%d, %s)", s_signIns, s_gotUser);
    CHECK(ui__ra_password_wiped() && ui_settings_ra_text_field() == UI_RA_FIELD_NONE,
          "signed in from Enter: the password wiped, typing over");
    ticks(2);
    CHECK(rowsAre("signing in from Enter", 1, 0, 0, 0, 0, 1), "signing in: the line and Back");
    press(LT_PAD_TRIANGLE);
    CHECK(settle(achL, 60), "back to Achievements");

    /* Enter on the password with no name yet: the user name next */
    setState(ICO_RA_HOST_SIGNED_OUT, ICO_RA_GAME_NONE, NULL, NULL);
    s_signIns = 0;
    reopenRa();
    ticks(2);
    lt_ext_layout(raLayout())->curItem = R(UI_RA_ROW_PASS);
    press(lt_ext_confirm_button());
    ui_settings_ra_text_input("pw");
    ui_settings_ra_text_key(UI_RA_KEY_ENTER);
    ticks(1);
    CHECK(s_signIns == 0 && ui_settings_ra_text_field() == UI_RA_FIELD_USER,
          "Enter on the password without a name: on to the user name (%d, %d)", s_signIns,
          ui_settings_ra_text_field());
    /* Cross on Done ends typing on the field */
    press(lt_ext_confirm_button());
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_NONE && cur() == R(UI_RA_ROW_USER),
          "Cross on Done: typing ends on User name (cursor %d)", cur());
    /* the window falls back (its text input could not start): the grid,
       the cursor on a cell */
    press(lt_ext_confirm_button());
    CHECK(ui_settings_ra_text_system() && gridShown() == 0, "typing with the system's keyboard");
    s_textWay = UI_RA_TEXT_GRID;
    ticks(2);
    {
        int r, c, v;
        ui__ra_grid_cursor(&r, &c, &v);
        CHECK(!ui_settings_ra_text_system() && gridShown() > 0 && cur() == ui__ra_cell(r - v, c),
              "the window's fallback: the grid, the cursor on its cell (%d shown, cursor %d, "
              "cell %d)",
              gridShown(), cur(), ui__ra_cell(r - v, c));
    }
    press(LT_PAD_TRIANGLE);
    press(LT_PAD_TRIANGLE);
    settle(achL, 60);
    ui_settings_set_ra_text_query(NULL);
}

/* the password: dots, the log, the host's copy, the wipes */
static void testPassword(void)
{
    static const char kPass[] = "p@ss w\xC3\xB6rd"; /* 9 characters, 10 bytes */
    char logPath[1100];
    ui_settings_set_ra_host(&kHost);
    setState(ICO_RA_HOST_SIGNED_OUT, ICO_RA_GAME_NONE, NULL, NULL);
    s_signIns = 0;
    path(logPath, sizeof(logPath), "settings_ra_test.log");
    fflush(stderr);
    const int saved = dup(2);
    CHECK(freopen(logPath, "w", stderr) != NULL, "stderr to %s", logPath);
    const int achL = openRa(0);
    press(lt_ext_confirm_button()); /* User name */
    ui_settings_ra_text_input("ada");
    ui_settings_ra_text_key(UI_RA_KEY_ENTER);
    ticks(1);
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_PASSWORD, "Enter: on to the password");
    ui_settings_ra_text_input(kPass);
    CHECK(ui__ra_password_length() == sizeof(kPass) - 1, "the password's bytes (%u)",
          ui__ra_password_length());
    ticks(1);
    /* drawn as dots: no row of the page holds any of its text */
    const char *pv = lt_ext_row_text(R(UI_RA_ROW_PASS_VALUE));
    int dots = 0, other = 0;
    for (const char *p = pv; *p;) {
        if (strncmp(p, "\xE2\x80\xA2", 3) == 0) {
            dots++;
            p += 3;
        } else {
            other += *p != '_';
            p++;
        }
    }
    CHECK(dots == 9 && other == 0, "the password field: nine dots and the cursor (%s)", pv);
    const LtProp *lay = lt_ext_layout(raLayout());
    for (int row = lay->first; row < lay->last; row++) {
        CHECK(strstr(lt_ext_row_text(row), "p@ss") == NULL &&
                  strstr(lt_ext_row_text(row), "w\xC3\xB6rd") == NULL,
              "row %d does not hold the password", row);
    }
    /* Tab to the user name and back */
    ui_settings_ra_text_key(UI_RA_KEY_TAB);
    ticks(1);
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_USER, "Tab: the user name");
    ui_settings_ra_text_key(UI_RA_KEY_TAB);
    ticks(1);
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_PASSWORD, "Tab: the password again");
    /* Escape, then Sign in by its row (Enter on the password signs in at
       once: testSystem) */
    ui_settings_ra_text_key(UI_RA_KEY_ESCAPE);
    ticks(1);
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_NONE && cur() == R(UI_RA_ROW_PASS),
          "Escape on the password: typing ends on Password");
    CHECK(s_signIns == 0, "Escape signs nothing in");
    CHECK(lt_ext_row_dim(R(UI_RA_ROW_SIGN_IN)) == 0, "Sign in no longer greyed");
    lt_ext_layout(raLayout())->curItem = R(UI_RA_ROW_SIGN_IN);
    press(lt_ext_confirm_button());
    CHECK(s_signIns == 1 && strcmp(s_gotUser, "ada") == 0 && strcmp(s_gotPass, kPass) == 0,
          "the host got the name and the password (%d, %s)", s_signIns, s_gotUser);
    CHECK(ui__ra_password_wiped() && ui__ra_password_length() == 0,
          "the password's buffer is all zero after the call");
    ticks(2);
    CHECK(strcmp(lt_ext_row_text(R(UI_RA_ROW_TEXT)), "Signing in as ada…") == 0,
          "signing in: the waiting line");
    press(LT_PAD_TRIANGLE);
    CHECK(settle(achL, 60), "Back from signing in");
    CHECK(s_st.state == ICO_RA_HOST_SIGNING_IN && s_signOuts == 0, "Back cancels nothing");

    /* left by Back while a password is typed */
    setState(ICO_RA_HOST_FAILED, ICO_RA_GAME_NONE, "ada", "Invalid user/password combination.");
    reopenRa();
    ticks(2);
    CHECK(cur() == R(UI_RA_ROW_PASS), "failed: on Password");
    press(lt_ext_confirm_button());
    ui_settings_ra_text_input(kPass);
    press(LT_PAD_TRIANGLE); /* typing ends */
    CHECK(!ui__ra_password_wiped(), "a password typed");
    press(LT_PAD_TRIANGLE); /* the page closes */
    CHECK(settle(achL, 60) && ui__ra_password_wiped() && ui__ra_user()[0] == '\0',
          "Back: the fields wiped");
    /* left for another layout (the pause menu's Start, any switch) */
    reopenRa();
    ticks(2);
    press(lt_ext_confirm_button());
    ui_settings_ra_text_input(kPass);
    lt_switch_layout(achL);
    settle(achL, 60);
    ui_settings_vsync();
    CHECK(ui__ra_password_wiped(), "left for another layout: wiped at the vsync");
    CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_NONE, "no field up after leaving");
    /* the menus rebuilt */
    reopenRa();
    ticks(2);
    press(lt_ext_confirm_button());
    ui_settings_ra_text_input(kPass);
    ui_settings_reset();
    CHECK(ui__ra_password_wiped(), "a rebuild: wiped");
    /* the log never holds it */
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
    FILE *f = fopen(logPath, "rb");
    static char logText[1 << 18];
    size_t got = 0;
    if (f != NULL) {
        got = fread(logText, 1, sizeof(logText) - 1, f);
        fclose(f);
    }
    logText[got] = '\0';
    CHECK(got > 0 && strstr(logText, "RetroAchievements") != NULL, "the page logged (%u bytes)",
          (unsigned)got);
    CHECK(strstr(logText, "p@ss") == NULL && strstr(logText, "w\xC3\xB6rd") == NULL,
          "the log does not hold the password");
    CHECK(strstr(logText, "sign-in asked; the password's buffer wiped") != NULL,
          "the sign-in's line");
}

static void testSignOut(void)
{
    ui_settings_set_ra_host(&kHost);
    setState(ICO_RA_HOST_SIGNED_IN, ICO_RA_GAME_READY, "ada", NULL);
    s_signOuts = 0;
    openRa(0);
    CHECK(cur() == R(UI_RA_ROW_SIGN_OUT), "signed in: the cursor on Sign out");
    press(lt_ext_confirm_button());
    CHECK(s_signOuts == 0 &&
              strcmp(lt_ext_row_text(R(UI_RA_ROW_SIGN_OUT)), ui_str(UI_STR_RA_SIGN_OUT_AGAIN)) == 0,
          "the first press asks again (%s)", lt_ext_row_text(R(UI_RA_ROW_SIGN_OUT)));
    press(LT_PAD_DOWN);
    press(LT_PAD_UP);
    CHECK(cur() == R(UI_RA_ROW_SIGN_OUT) &&
              strcmp(lt_ext_row_text(R(UI_RA_ROW_SIGN_OUT)), ui_str(UI_STR_RA_SIGN_OUT)) == 0,
          "moving off forgets the first press");
    press(lt_ext_confirm_button());
    CHECK(s_signOuts == 0, "one press again: not yet");
    press(lt_ext_confirm_button());
    CHECK(s_signOuts == 1, "the second press signs out (%d)", s_signOuts);
    ticks(2);
    CHECK(rowsAre("signed out again", 1, 1, 1, 1, 0, 1) && cur() == R(UI_RA_ROW_USER),
          "signed out: the fields, on User name");
    press(LT_PAD_TRIANGLE);
}

/* ------------------------------------------------ the pause menu's row */

#define ACH_KEY_LATE 70 /* frames past the 60 a shortcut's press waits for the pause menu */

/* the menus built fresh on stage (11 a stage, 1 the title), the game's
   play layout up */
static void pauseMenus(int stage)
{
    stage_no = stage;
    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    memset(pad, 0, sizeof(pad));
    pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
    NonLinearCameraMove = 2;
    ui_set_language(UI_LANG_EN);
    init_layout_texture(2);
    settle(fxLayout(54), 4);
}

static void toPause(void)
{
    lt_switch_layout(fxLayout(57));
    CHECK(settle(fxLayout(57), 40), "the pause menu (%d)", current_layout_id);
}

/* stderr into a file for the length of a call or a few ticks; its text */
static int s_errFd = -1;

static void logStart(void)
{
    char p[1100];
    path(p, sizeof(p), "settings_ra_pause_log.txt");
    fflush(stderr);
    s_errFd = dup(2);
    CHECK(freopen(p, "wb", stderr) != NULL, "stderr to %s", p);
}

static const char *logEnd(void)
{
    static char text[4096];
    char p[1100];
    path(p, sizeof(p), "settings_ra_pause_log.txt");
    fflush(stderr);
    dup2(s_errFd, 2);
    close(s_errFd);
    clearerr(stderr);
    text[0] = '\0';
    FILE *f = fopen(p, "rb");
    if (f) {
        const size_t got = fread(text, 1, sizeof(text) - 1, f);
        text[got] = '\0';
        fclose(f);
    }
    return text;
}

static const char *s_keyLog;

/* the shortcut pressed: its answer, its line in s_keyLog */
static int achKey(int startOpensPause)
{
    logStart();
    const int r = ui_settings_achievements_key(startOpensPause);
    s_keyLog = logEnd();
    return r;
}

/* settle on layout with the log of the ticks in s_keyLog */
static int settleLogged(int layout, int max)
{
    logStart();
    const int ok = settle(layout, max);
    s_keyLog = logEnd();
    return ok;
}

/* The pause menu's Achievements row: under Options with Photo mode (no
   Save states host here), at the pitch of two rows; Cross opens the page,
   Back returns to the pause menu on the row, also through the sign-in page
   and back; from Options' Main, Back still returns to Main. */
static void testPauseRow(void)
{
    const int pause = fxLayout(57), achL = achLayout();
    ui_settings_set_ra_host(&kHost);
    setState(ICO_RA_HOST_SIGNED_OUT, ICO_RA_GAME_NONE, NULL, NULL);
    pauseMenus(11);
    const int row = ui_settings_achievements_row(), o = fxRow(294);
    CHECK(row >= LT_GAME_PROPERTY_COUNT && row > ui_settings_photo_row() &&
              strcmp(lt_ext_row_text(row), ui_str(UI_STR_SECTION_ACHIEVEMENTS)) == 0,
          "the row %d after Photo mode, \"%s\"", row, lt_ext_row_text(row));
    toPause();
    CHECK(lt_ext_prop(ui_settings_photo_row())->dispY == texProperty[o].dispY + 16 &&
              lt_ext_prop(row)->dispY == texProperty[o].dispY + 32 &&
              texProperty[fxRow(295)].dispY == texProperty[o].dispY + 48 &&
              lt_ext_prop(row)->right == achL && !lt_ext_prop(row)->defaultMask,
          "Photo mode %d, Achievements %d, Back %d under Options %d, the row opens the page",
          lt_ext_prop(ui_settings_photo_row())->dispY, lt_ext_prop(row)->dispY,
          texProperty[fxRow(295)].dispY, texProperty[o].dispY);

    /* the row: the page; Back: the pause menu on the row */
    texLayout[pause].curItem = row;
    press(lt_ext_confirm_button());
    CHECK(settle(achL, 60), "the row opens the Achievements page (%d)", current_layout_id);
    ticks(2);
    press(lt_ext_port_back_buttons());
    CHECK(settle(pause, 60) && texLayout[pause].curItem == row,
          "Back: the pause menu on the row (%d, cursor %d)", current_layout_id,
          texLayout[pause].curItem);

    /* through the sign-in page and back: still the pause menu's row */
    texLayout[pause].curItem = row;
    press(lt_ext_confirm_button());
    CHECK(settle(achL, 60), "the row again");
    reopenRa();
    press(lt_ext_port_back_buttons());
    CHECK(settle(achL, 60), "the sign-in page's Back: the list (%d)", current_layout_id);
    ticks(2);
    press(lt_ext_port_back_buttons());
    CHECK(settle(pause, 60) && texLayout[pause].curItem == row,
          "after the sign-in page, Back: the pause menu on the row (%d, cursor %d)",
          current_layout_id, texLayout[pause].curItem);

    /* from Options' Main: Back to Main, as before */
    const int mainL = enterMain(0);
    openPage(mainL, -1, UI_PAGE_ACHIEVEMENTS);
    press(lt_ext_port_back_buttons());
    CHECK(settle(mainL, 60) && lt_ext_layout(mainL)->curItem == mainLink(UI_PAGE_ACHIEVEMENTS),
          "from Main: Back to Main on its row (%d)", current_layout_id);
    ui_settings_set_ra_host(NULL);
}

/* The shortcut (ui_settings_achievements_key): in play it asks for Start
   and the page opens once the pause menu is up (Back then returns to the
   row); on the pause menu the page opens; again on the page, the game; a
   press the pause menu does not take within 60 frames is dropped; ignored
   on the title, in photo mode, from another page, where the game cannot
   pause and before the menus are built, each with its line. */
static void testAchKey(void)
{
    const int pause = fxLayout(57), play = fxLayout(54);
    ui_settings_set_ra_host(NULL);

    /* not built */
    stage_no = 11;
    lt_ext_reset();
    ui_settings_reset();
    CHECK(achKey(1) == 0 &&
              strstr(s_keyLog, "shortcut: Achievements page ignored: the menus are not built"),
          "not built: ignored (\"%s\")", s_keyLog);

    /* the title */
    pauseMenus(1);
    toPause();
    CHECK(achKey(0) == 0 && strstr(s_keyLog, "shortcut: Achievements page ignored: on the title"),
          "the title: ignored (\"%s\")", s_keyLog);
    ticks(5);
    CHECK(current_layout_id == pause, "the title: nothing opened (%d)", current_layout_id);

    /* in play: Start asked for; the page after the pause menu's fade-in */
    pauseMenus(11);
    const int achL = achLayout(), row = ui_settings_achievements_row();
    CHECK(current_layout_id == play, "in play (%d)", current_layout_id);
    CHECK(achKey(1) == 1 &&
              strstr(s_keyLog, "shortcut: Achievements page in play: Start pressed, the pause "
                               "menu first"),
          "in play: Start asked for (\"%s\")", s_keyLog);
    const int sounds = s_sounds[1];
    lt_switch_layout(pause); /* what the caller's Start does through la_game_loop */
    CHECK(settleLogged(achL, 80) && strstr(s_keyLog, "shortcut: Achievements page opened"),
          "in play: the page after the pause menu (%d; \"%s\")", current_layout_id, s_keyLog);
    CHECK(s_sounds[1] > sounds, "the page opens with the confirm sound");
    press(lt_ext_port_back_buttons());
    CHECK(settle(pause, 60) && texLayout[pause].curItem == row,
          "Back: the pause menu on the row (%d, %d)", current_layout_id, texLayout[pause].curItem);

    /* on the pause menu: the page; again on the page: the game */
    CHECK(achKey(0) == 0 && strstr(s_keyLog, "ignored") == NULL,
          "the pause menu: no Start, nothing ignored (\"%s\")", s_keyLog);
    CHECK(settle(achL, 60), "the pause menu: the page (%d)", current_layout_id);
    const int resumes = s_resumes;
    CHECK(achKey(0) == 0, "the page: no Start");
    CHECK(settleLogged(play, 60) && s_resumes == resumes + 1 &&
              strstr(s_keyLog, "shortcut: Achievements page closed (back to the game)"),
          "the page: back to the game (%d, %d resumes; \"%s\")", current_layout_id,
          s_resumes - resumes, s_keyLog);
    ticks(3);
    CHECK(current_layout_id == play, "and it stays in the game (%d)", current_layout_id);

    /* a press the pause menu does not take in time: dropped */
    CHECK(achKey(1) == 1, "in play again: Start asked for");
    ticks(ACH_KEY_LATE);
    toPause();
    logStart();
    ticks(10);
    s_keyLog = logEnd();
    CHECK(current_layout_id == pause &&
              strstr(s_keyLog, "shortcut: Achievements page ignored: the pause menu did not come "
                               "up within 60 frames"),
          "too late: the pause menu stays (%d; \"%s\")", current_layout_id, s_keyLog);

    /* where the game cannot pause; a scene; photo mode; another page */
    lt_switch_layout(play);
    settle(play, 40);
    enable_game_pause = 0;
    CHECK(achKey(1) == 0 && strstr(s_keyLog, "ignored: the game cannot be paused here"),
          "no pause allowed: ignored (\"%s\")", s_keyLog);
    enable_game_pause = 1;
    CHECK(achKey(0) == 0 && strstr(s_keyLog, "ignored: only in play, on the pause menu or on the "
                                             "Achievements page"),
          "a scene: ignored (\"%s\")", s_keyLog);
    toPause();
    ico_photo_enter();
    CHECK(achKey(0) == 0 && strstr(s_keyLog, "ignored: photo mode is open"),
          "photo mode: ignored (\"%s\")", s_keyLog);
    ico_photo_exit();
    pauseToMain();
    const int mainL = ui_settings_page_layout(UI_PAGE_MAIN);
    const int ctlL = openPage(mainL, -1, UI_PAGE_CONTROLS);
    CHECK(achKey(0) == 0 && strstr(s_keyLog, "ignored: only in play"), "Controls: ignored (\"%s\")",
          s_keyLog);
    ticks(5);
    CHECK(current_layout_id == ctlL, "Controls: nothing opened (%d)", current_layout_id);
}

/* ui_settings_shortcut_blocked: NULL in play and on the pause menu; its
   reasons while Remap controls waits for a press and in the ticks after
   one, on the game's Button configuration screen and in the touch layout
   editor */
static void testShortcutBlocked(void)
{
    pauseMenus(11);
    CHECK(ui_settings_shortcut_blocked() == NULL, "in play: not blocked");
    toPause();
    CHECK(ui_settings_shortcut_blocked() == NULL, "the pause menu: not blocked");
    pauseToMain();
    const int mainL = ui_settings_page_layout(UI_PAGE_MAIN);
    const int ctlL = openPage(mainL, -1, UI_PAGE_CONTROLS);
    const int remapL = openLink(ctlL, UI_PAGE_CONTROLS, UI_PAGE_REMAP);
    ticks(2);
    CHECK(ui_settings_shortcut_blocked() == NULL, "Remap controls, no capture: not blocked");
    press(lt_ext_confirm_button()); /* the first target: its capture */
    frame(0);
    const char *why = ui_settings_shortcut_blocked();
    CHECK(ui_settings_capturing() && why != NULL && strstr(why, "waiting for a press"),
          "capturing: blocked (\"%s\")", why ? why : "NULL");
    ico_input_note_press(ICO_SRC_KEY, ICO_KEY_K);
    frame(0);
    why = ui_settings_shortcut_blocked();
    CHECK(why != NULL && strstr(why, "has just taken a press"), "the cooldown: blocked (\"%s\")",
          why ? why : "NULL");
    ticks(UI_REMAP_COOLDOWN_TICKS + 2);
    CHECK(current_layout_id == remapL && ui_settings_shortcut_blocked() == NULL,
          "after the cooldown: not blocked (%d)", current_layout_id);
    /* the game's Button configuration screen */
    lt_switch_layout(ico_region_cur()->layout_key_config);
    CHECK(settle(ico_region_cur()->layout_key_config, 60), "Button configuration");
    why = ui_settings_shortcut_blocked();
    CHECK(why != NULL && strstr(why, "Button configuration"), "Button configuration: \"%s\"",
          why ? why : "NULL");
    /* the touch layout editor's page (its layout current: the test) */
    const int was = current_layout_id;
    current_layout_id = ui_settings_page_layout(UI_PAGE_TOUCH_LAYOUT);
    why = ui_settings_shortcut_blocked();
    current_layout_id = was;
    CHECK(why != NULL && strstr(why, "touch layout editor"), "the touch editor: \"%s\"",
          why ? why : "NULL");
}

/* every language: the labels fit their boxes at 60 % or more (layout_ext.c
   sets a wider label smaller, down to 60 %), the state's lines wrap to at
   most four lines inside a row's text, the prompts fit a line */
static void testLanguages(void)
{
    static const struct {
        int str;
        float box;
    } kLabels[] = {
        {UI_STR_SECTION_RA, 300.0f},  {UI_STR_RA_USER, 300.0f},
        {UI_STR_RA_PASSWORD, 300.0f}, {UI_STR_RA_SIGN_IN, 300.0f},
        {UI_STR_RA_SIGN_OUT, 300.0f}, {UI_STR_RA_SIGN_OUT_AGAIN, 300.0f},
        {UI_STR_RA_SPACE, 396.0f},    {UI_STR_RA_REFUSED, 600.0f},
        {UI_STR_RA_FULL, 600.0f},
    };

    static const int kLines[] = {
        UI_STR_RA_ABOUT,        UI_STR_RA_UNAVAILABLE,  UI_STR_RA_FAILED_PLAIN, UI_STR_RA_GAME_NONE,
        UI_STR_RA_GAME_LOADING, UI_STR_RA_GAME_UNKNOWN, UI_STR_RA_GAME_FAILED};
    int langs = 0;
    for (int lang = 0; lang < UI_LANG_TABLES; lang++) {
        ui_set_language((UiLang)lang);
        langs++;
        for (unsigned k = 0; k < sizeof(kLabels) / sizeof(kLabels[0]); k++) {
            const char *t = ui_str((UiStrId)kLabels[k].str);
            const float w = ui_measure_menu_text(UI_MENU_TEXT_SIZE, t);
            CHECK(w * 0.6f <= kLabels[k].box, "language %d: \"%s\" fits %.0f (%.1f)", lang, t,
                  (double)kLabels[k].box, (double)w);
        }
        for (unsigned k = 0; k < sizeof(kLines) / sizeof(kLines[0]); k++) {
            char buf[512];
            const char *t = ui_str((UiStrId)kLines[k]);
            ui__settings_wrap_text(t, 19.0f, 560.0f, buf, sizeof(buf));
            int lines = 1;
            for (const char *p = buf; *p; p++) {
                lines += *p == '\n';
            }
            CHECK(lines <= 4 && strlen(buf) < 255,
                  "language %d: string %d wraps to %d lines, %u bytes (at most 4, 254)", lang,
                  kLines[k], lines, (unsigned)strlen(buf));
        }
        /* the longest signed-in line: a 20-character name, the set's line */
        {
            char a[256], b[512], buf[512];
            const int v[2] = {32, 32};
            const char *in = ui__settings_fmt(UI_STR_RA_SIGNED_IN, "s", NULL,
                                              "abcdefghijklmnopqrst", a, sizeof(a));
            snprintf(b, sizeof(b), "%s %s", in,
                     ui__settings_fmt(UI_STR_RA_GAME_READY, "dd", v, NULL, buf, sizeof(buf)));
            ui__settings_wrap_text(b, 19.0f, 560.0f, buf, sizeof(buf));
            int lines = 1;
            for (const char *p = buf; *p; p++) {
                lines += *p == '\n';
            }
            CHECK(lines <= 4, "language %d: the signed-in lines wrap to %d", lang, lines);
        }
        float hint = 0.0f;
        static const int kHint[] = {UI_STR_RA_TYPE, UI_STR_RA_DELETE, UI_STR_RA_DONE};
        for (int k = 0; k < 3; k++) {
            hint += ui_measure_menu_text(19.0f, ui_str((UiStrId)kHint[k])) + 60.0f;
        }
        CHECK(hint <= 600.0f, "language %d: the grid's prompts fit a line (%.1f)", lang,
              (double)hint);
        /* the Achievements list: the account row's words (a 20-character
           name) in the label's box (322 at 24), the column heads (100 and
           110 at the notes' size) and the marks (at 21) in theirs, the
           header with both counts in its 600 (at 30), all at 60 % or more;
           the account row's lines and a row's notes with the points in the
           notes' two lines at 580 */
        {
            char a[256], h[256];
            const char *acc[5] = {ui_str(UI_STR_RA_NOT_AVAILABLE),
                                  ui_str(UI_STR_RA_ACCOUNT_SIGN_IN),
                                  withName(UI_STR_RA_ACCOUNT, "abcdefghijklmnopqrst", a, sizeof(a)),
                                  ui_str(UI_STR_OPT_ACH_POPUPS), NULL};
            for (int k = 0; acc[k] != NULL; k++) {
                const float w = ui_measure_menu_text(24.0f, acc[k]);
                CHECK(w * 0.6f <= 322.0f, "language %d: the label \"%s\" fits (%.1f)", lang, acc[k],
                      (double)w);
            }

            static const struct {
                int str;
                float size, box;
            } kCells[] = {
                {UI_STR_ACH_COL_GAME, 19.0f, 100.0f},  {UI_STR_ACH_COL_ACCOUNT, 19.0f, 110.0f},
                {UI_STR_ACH_MARK_ON, 21.0f, 100.0f},   {UI_STR_ACH_MARK_OFF, 21.0f, 100.0f},
                {UI_STR_ACH_MARK_NONE, 21.0f, 100.0f},
            };

            for (unsigned k = 0; k < sizeof(kCells) / sizeof(kCells[0]); k++) {
                const char *t = ui_str((UiStrId)kCells[k].str);
                const float w = ui_measure_menu_text(kCells[k].size, t);
                CHECK(t[0] != '\0' && w * 0.6f <= kCells[k].box,
                      "language %d: \"%s\" fits its column (%.1f)", lang, t, (double)w);
            }
            snprintf(h, sizeof(h), "%s   %s 32 / 32   %s 32 / 32",
                     ui_str(UI_STR_SECTION_ACHIEVEMENTS), ui_str(UI_STR_ACH_COL_GAME),
                     ui_str(UI_STR_ACH_COL_ACCOUNT));
            CHECK(ui_measure_menu_text(30.0f, h) * 0.6f <= 600.0f,
                  "language %d: the header \"%s\" fits", lang, h);
            char g[160], pts[64], l1[512], l2[512], l3[512], buf[512];
            const int v[2] = {32, 32};
            ui__settings_fmt(UI_STR_RA_ACH_POINTS, "d", v, NULL, pts, sizeof(pts));
            snprintf(l1, sizeof(l1), "%s %s   %s", ui_str(UI_STR_ACH_NOT_ON_DISC),
                     ui_str(UI_STR_ACH_FROM_ACCOUNT), pts);
            snprintf(l2, sizeof(l2), "%s   %s", ui_str(UI_STR_RA_ACH_NOT_CHECKED_NOTE), pts);
            snprintf(l3, sizeof(l3), "%s   %s", ui_str(UI_STR_ACH_FROM_ACCOUNT), pts);
            const char *lines[11] = {
                ui_str(UI_STR_RA_SIGN_IN_NOTE),
                ui_str(UI_STR_RA_UNAVAILABLE),
                ui_str(UI_STR_RA_GAME_NONE),
                ui_str(UI_STR_RA_GAME_LOADING),
                ui__settings_fmt(UI_STR_RA_GAME_READY, "dd", v, NULL, g, sizeof(g)),
                ui_str(UI_STR_RA_GAME_UNKNOWN),
                ui_str(UI_STR_RA_GAME_FAILED),
                l1,
                l2,
                l3,
                NULL};
            for (int k = 0; lines[k] != NULL; k++) {
                ui__settings_wrap_text(lines[k], 19.0f, 580.0f, buf, sizeof(buf));
                const char *nl = strchr(buf, '\n');
                CHECK(nl == NULL || strchr(nl + 1, '\n') == NULL,
                      "language %d: the list's line %d in two lines (%s)", lang, k, buf);
            }
        }
    }
    CHECK(langs == 11 && UI_LANG_TABLES == 11, "all %d languages", langs);
    ui_set_language(UI_LANG_EN);
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    if (argc > 2) {
        /* the other discs: the page on their numbers (their confirm and
           back buttons) */
        CHECK(ico_region_select(argv[2]) == 0, "the %s region", argv[2]);
        testEntry();
        testStates();
        testGrid();
        testMouse();
        testAchMouse();
        testSystem();
        testSignOut();
        testPauseRow();
        testAchKey();
        testShortcutBlocked();
        CHECK(ico_region_select("pal") == 0, "the European region again");
        ui_settings_set_ra_host(NULL);
        printf("settings_ra_test %s: %s\n", argv[2], failures ? "failed" : "ok");
        return failures ? 1 : 0;
    }
    testEntry();
    testStates();
    testGrid();
    testMouse();
    testAchMouse();
    testSystem();
    testPassword();
    testSignOut();
    testPauseRow();
    testAchKey();
    testShortcutBlocked();
    testLanguages();
    ui_settings_set_ra_host(NULL);
    if (failures) {
        printf("settings_ra_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("settings_ra_test: ok\n");
    return 0;
}
