/* settings_ra_test.c: Options > RetroAchievements (port/ui/settings_ra.c)
 * over the shared fixture (settings_fixture.h) and a fake ra_host (the
 * page's UiRaHost: a state the test sets, the sign-in's arguments copied,
 * the sign-outs counted):
 * - Options > Achievements' RetroAchievements section (Main has no row of
 *   its own): none without a host; its heading (never the cursor's), the
 *   account row (Not available, Sign in, Signing in, Account with the
 *   set's count) whose Cross opens the page, Back to the list on that row
 *   (and the next entry from Main on the first row again); signed in with
 *   the set loaded, the set's achievements from the host's copy (a title,
 *   Unlocked / Locked / Not checked, the status line the description and
 *   the points, "not checked by this port" for one the client does not
 *   check), the server's text as it is (a character outside the fonts
 *   included), a long title cut with an ellipsis, the header's count; no
 *   list asked of the host before the set is ready; from the title and the
 *   pause menu;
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
 *   row's text, the grid's prompts fit a line.
 * CPU only.  Exit 0 on success, 1 on a failure. */
#include "settings_fixture.h"
#include "menu_font.h"
#include "settings_backup.h"  /* ui__settings_fmt */
#include "settings_newgame.h" /* UI__NOTE_SIZE */
#include "settings_ra.h"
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

/* the host's copy of the set's list: three, or none */
static IcoRaHostAch s_ach[3];
static unsigned s_achN, s_achCalls;

static unsigned fakeAchCount(void)
{
    s_achCalls++;
    return s_achN;
}

static int fakeAch(unsigned i, IcoRaHostAch *out)
{
    s_achCalls++;
    if (i >= s_achN) {
        memset(out, 0, sizeof(*out));
        return 0;
    }
    *out = s_ach[i];
    return 1;
}

static void fakeSet(void)
{
    memset(s_ach, 0, sizeof(s_ach));
    s_ach[0] = (IcoRaHostAch){1, 5, ICO_RA_HOST_ACH_UNLOCKED, "First steps", "Open the gate"};
    /* a title wider than the label's box, a description with characters
       outside ASCII and one no font has (U+1F3C6) */
    s_ach[1].id = 2;
    s_ach[1].points = 10;
    s_ach[1].state = ICO_RA_HOST_ACH_LOCKED;
    snprintf(s_ach[1].title, sizeof(s_ach[1].title), "%s",
             "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW");
    snprintf(s_ach[1].description, sizeof(s_ach[1].description), "%s",
             "Caf\xC3\xA9 \xF0\x9F\x8F\x86 \xE9\x9B\xAA");
    s_ach[2] = (IcoRaHostAch){3, 25, ICO_RA_HOST_ACH_UNSUPPORTED, "Unsupported",
                              "Needs a reading the port does not offer"};
    s_achN = 3;
}

static const UiRaHost kHost = {fakeStatus, fakeSignIn, fakeSignOut, fakeAchCount, fakeAch};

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

/* the Achievements list's rows: its slots' labels and values, the
   header (the row before the first slot) and the status line (the row
   after the last slot's value) */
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
    achRows();
    return s_achLabels[0] - 1;
}

static int achStatus(void)
{
    achRows();
    return s_achValues[UI_LIST_SLOTS - 1] + 1;
}

/* the value cell beside the cursor's label, -1 off the list */
static int achValueOfCur(void)
{
    achRows();
    for (int k = 0; k < UI_LIST_SLOTS; k++) {
        if (s_achLabels[k] == achCur()) {
            return s_achValues[k];
        }
    }
    return -1;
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
        return ui_str(UI_STR_RA_SIGN_IN);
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

static void testEntry(void)
{
    char want[256], buf[256];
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
        /* no host: the Achievements list has no section (Up from the
           first row: Back, then the port's last achievement) */
        const int achL = openPage(mainL, -1, UI_PAGE_ACHIEVEMENTS);
        press(LT_PAD_UP);
        press(LT_PAD_UP);
        CHECK(strcmp(lt_ext_row_text(achCur()), ui_str(UI_STR_RA_SIGN_IN)) != 0 &&
                  strcmp(lt_ext_row_text(achCur()), ui_str(UI_STR_SECTION_RA)) != 0 &&
                  strcmp(lt_ext_row_text(achStatus()), "") != 0,
              "title %d: no host, no section (\"%s\")", title, lt_ext_row_text(achCur()));
        press(LT_PAD_TRIANGLE);
        CHECK(settle(mainL, 60), "title %d: back to Main", title);

        /* the host's UNAVAILABLE: the account row says so and opens the
           page's one line and Back */
        ui_settings_set_ra_host(&kHost);
        setState(ICO_RA_HOST_UNAVAILABLE, ICO_RA_GAME_NONE, NULL, "no HTTPS on this system");
        openPage(mainL, -1, UI_PAGE_ACHIEVEMENTS);
        const int row = goAccount();
        CHECK(row >= 0, "title %d: the account row: %s", title, ui_str(UI_STR_RA_NOT_AVAILABLE));
        CHECK(strcmp(lt_ext_row_text(achStatus()), ui_str(UI_STR_RA_UNAVAILABLE)) == 0,
              "title %d: its line (%s)", title, lt_ext_row_text(achStatus()));
        CHECK(strcmp(lt_ext_row_text(achHeader()), ui_str(UI_STR_SECTION_RA)) == 0,
              "title %d: the header in the section (%s)", title, lt_ext_row_text(achHeader()));
        /* the heading above it: never the cursor's (Up goes past it) */
        {
            int headingShown = 0;
            achRows();
            for (int k = 0; k < UI_LIST_SLOTS; k++) {
                headingShown |= s_achLabels[k] != row && strcmp(lt_ext_row_text(s_achLabels[k]),
                                                                ui_str(UI_STR_SECTION_RA)) == 0;
            }
            CHECK(headingShown, "title %d: the section's heading shows", title);
            press(LT_PAD_UP);
            CHECK(strcmp(lt_ext_row_text(achCur()), ui_str(UI_STR_SECTION_RA)) != 0,
                  "title %d: Up skips the heading (\"%s\")", title, lt_ext_row_text(achCur()));
            CHECK(strcmp(lt_ext_row_text(achHeader()), ui_str(UI_STR_SECTION_RA)) != 0,
                  "title %d: the port's own header again (%s)", title,
                  lt_ext_row_text(achHeader()));
            press(LT_PAD_DOWN);
            CHECK(achCur() == row, "title %d: Down back to the account row", title);
        }
        press(lt_ext_confirm_button());
        CHECK(settle(raLayout(), 60), "title %d: the page opens", title);
        ticks(2);
        CHECK(rowsAre("unavailable", 1, 0, 0, 0, 0, 1), "title %d: one line and Back", title);
        CHECK(strcmp(lt_ext_row_text(R(UI_RA_ROW_TEXT)), ui_str(UI_STR_RA_UNAVAILABLE)) == 0,
              "title %d: the line (%s)", title, lt_ext_row_text(R(UI_RA_ROW_TEXT)));
        CHECK(cur() == R(UI_RA_ROW_BACK), "title %d: the cursor on Back", title);
        press(lt_ext_confirm_button());
        CHECK(settle(achL, 60), "title %d: Back to Achievements", title);
        CHECK(achCur() == row &&
                  strcmp(lt_ext_row_text(achCur()), accountText(want, sizeof(want))) == 0,
              "title %d: the list's cursor on the account row (%s)", title,
              lt_ext_row_text(achCur()));
        CHECK(ui_settings_ra_text_field() == UI_RA_FIELD_NONE, "title %d: no field up", title);
        /* the back button too */
        press(lt_ext_confirm_button());
        CHECK(settle(raLayout(), 60), "title %d: again", title);
        ticks(2);
        press(LT_PAD_TRIANGLE);
        CHECK(settle(achL, 60) && achCur() == row, "title %d: Triangle back on the row", title);
        /* the next entry from Main: the first row again */
        press(LT_PAD_TRIANGLE);
        CHECK(settle(mainL, 60), "title %d: Main", title);
        openPage(mainL, -1, UI_PAGE_ACHIEVEMENTS);
        achRows();
        CHECK(achCur() == s_achLabels[0] &&
                  strcmp(lt_ext_row_text(achCur()), ui_str(UI_STR_OPT_ACH_POPUPS)) == 0,
              "title %d: a new entry on the first row (\"%s\")", title, lt_ext_row_text(achCur()));
        ui_settings_set_ra_host(NULL);
    }

    /* signed out: Sign in, the line asks to sign in */
    ui_settings_set_ra_host(&kHost);
    fakeSet();
    s_achCalls = 0;
    setState(ICO_RA_HOST_SIGNED_OUT, ICO_RA_GAME_NONE, NULL, NULL);
    {
        const int mainL = enterMain(1);
        openPage(mainL, -1, UI_PAGE_ACHIEVEMENTS);
    }
    CHECK(goAccount() >= 0 && strcmp(lt_ext_row_text(achCur()), ui_str(UI_STR_RA_SIGN_IN)) == 0,
          "signed out: the account row says Sign in (%s)", lt_ext_row_text(achCur()));
    ui__settings_wrap_text(ui_str(UI_STR_RA_SIGN_IN_NOTE), UI__NOTE_SIZE, 580.0f, buf, sizeof(buf));
    CHECK(strcmp(lt_ext_row_text(achStatus()), buf) == 0, "signed out: the line (%s)",
          lt_ext_row_text(achStatus()));
    /* signing in, and signed in before the set: the account row, no list
       asked of the host */
    setState(ICO_RA_HOST_SIGNING_IN, ICO_RA_GAME_NONE, "ada", NULL);
    ticks(2);
    CHECK(strcmp(lt_ext_row_text(achCur()), accountText(want, sizeof(want))) == 0,
          "signing in: the account row (%s)", lt_ext_row_text(achCur()));
    setState(ICO_RA_HOST_SIGNED_IN, ICO_RA_GAME_LOADING, "ada", NULL);
    ticks(2);
    CHECK(strcmp(lt_ext_row_text(achCur()), accountText(want, sizeof(want))) == 0 &&
              strstr(lt_ext_row_text(achCur()), "ada") != NULL,
          "signed in: the account row names the user (%s)", lt_ext_row_text(achCur()));
    CHECK(s_achCalls == 0, "no list asked before the set is ready (%u calls)", s_achCalls);
    press(LT_PAD_DOWN);
    CHECK(strcmp(lt_ext_row_text(achCur()), ui_str(UI_STR_BACK)) == 0,
          "the set loading: Back after the account row (%s)", lt_ext_row_text(achCur()));
    press(LT_PAD_UP);

    /* the set loaded: the count, the three, Back */
    setState(ICO_RA_HOST_SIGNED_IN, ICO_RA_GAME_READY, "ada", NULL);
    s_st.unlocked = 1;
    s_st.total = 3;
    ticks(2);
    CHECK(strcmp(lt_ext_row_text(achCur()), accountText(want, sizeof(want))) == 0 &&
              strcmp(lt_ext_row_text(achValueOfCur()), "1 / 3") == 0,
          "the set: the account row and its count (%s, %s)", lt_ext_row_text(achCur()),
          lt_ext_row_text(achValueOfCur()));
    snprintf(want, sizeof(want), "%s   1 / 3", ui_str(UI_STR_SECTION_RA));
    CHECK(strcmp(lt_ext_row_text(achHeader()), want) == 0, "the set: the header (%s)",
          lt_ext_row_text(achHeader()));

    static const struct {
        int state;
        int points;
    } kWant[3] = {
        {UI_STR_ACH_STATE_UNLOCKED, 5}, {UI_STR_ACH_LOCKED, 10}, {UI_STR_RA_ACH_NOT_CHECKED, 25}};

    for (int k = 0; k < 3; k++) {
        press(LT_PAD_DOWN);
        const char *label = lt_ext_row_text(achCur());
        if (k == 1) {
            /* cut with an ellipsis, inside the box at the shrink's 60 % */
            CHECK(strncmp(label, "WWWW", 4) == 0 && strlen(label) < strlen(s_ach[1].title) &&
                      strcmp(label + strlen(label) - 3, "\xE2\x80\xA6") == 0 &&
                      ui_measure_menu_text(24.0f, label) * 0.6f <= 392.0f,
                  "the long title cut (%s)", label);
        } else {
            CHECK(strcmp(label, s_ach[k].title) == 0, "achievement %d: its title (%s)", k, label);
        }
        CHECK(strcmp(lt_ext_row_text(achValueOfCur()), ui_str((UiStrId)kWant[k].state)) == 0,
              "achievement %d: its state (%s)", k, lt_ext_row_text(achValueOfCur()));
        char pts[64], line[512];
        const int v[1] = {kWant[k].points};
        ui__settings_fmt(UI_STR_RA_ACH_POINTS, "d", v, NULL, pts, sizeof(pts));
        snprintf(line, sizeof(line), "%s   %s%s%s", s_ach[k].description, pts, k == 2 ? "   " : "",
                 k == 2 ? ui_str(UI_STR_RA_ACH_NOT_CHECKED_NOTE) : "");
        ui__settings_wrap_text(line, UI__NOTE_SIZE, 580.0f, buf, sizeof(buf));
        CHECK(strcmp(lt_ext_row_text(achStatus()), buf) == 0,
              "achievement %d: the line (%s), wanted (%s)", k, lt_ext_row_text(achStatus()), buf);
    }
    CHECK(strstr(lt_ext_row_text(achStatus()), "port") != NULL || !english(),
          "the one not checked says so (%s)", lt_ext_row_text(achStatus()));
    press(LT_PAD_DOWN);
    CHECK(strcmp(lt_ext_row_text(achCur()), ui_str(UI_STR_BACK)) == 0, "then Back (%s)",
          lt_ext_row_text(achCur()));
    press(lt_ext_confirm_button());
    CHECK(settle(ui_settings_page_layout(UI_PAGE_MAIN), 60), "Back to Main");
    s_achN = 0;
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
        /* the Achievements list's section: the account row's words (a
           20-character name) in the label's box, Not checked in the value's,
           the status lines in the notes' two lines at 580 */
        {
            char a[256];
            const char *acc[4] = {ui_str(UI_STR_RA_NOT_AVAILABLE), ui_str(UI_STR_RA_SIGN_IN),
                                  withName(UI_STR_RA_ACCOUNT, "abcdefghijklmnopqrst", a, sizeof(a)),
                                  NULL};
            for (int k = 0; acc[k] != NULL; k++) {
                const float w = ui_measure_menu_text(24.0f, acc[k]);
                CHECK(w * 0.6f <= 392.0f, "language %d: the account row \"%s\" fits (%.1f)", lang,
                      acc[k], (double)w);
            }
            const float nc = ui_measure_menu_text(21.0f, ui_str(UI_STR_RA_ACH_NOT_CHECKED));
            CHECK(nc * 0.6f <= 160.0f, "language %d: Not checked fits its value box (%.1f)", lang,
                  (double)nc);
            char g[160], pts[64], line[512], buf[512];
            const int v[2] = {32, 32};
            const char *lines[8] = {
                ui_str(UI_STR_RA_SIGN_IN_NOTE),
                ui_str(UI_STR_RA_UNAVAILABLE),
                ui_str(UI_STR_RA_GAME_NONE),
                ui_str(UI_STR_RA_GAME_LOADING),
                ui__settings_fmt(UI_STR_RA_GAME_READY, "dd", v, NULL, g, sizeof(g)),
                ui_str(UI_STR_RA_GAME_UNKNOWN),
                ui_str(UI_STR_RA_GAME_FAILED),
                NULL};
            ui__settings_fmt(UI_STR_RA_ACH_POINTS, "d", v, NULL, pts, sizeof(pts));
            snprintf(line, sizeof(line), "%s   %s", pts, ui_str(UI_STR_RA_ACH_NOT_CHECKED_NOTE));
            lines[7] = line;
            for (int k = 0; k < 8; k++) {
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
        testSystem();
        testSignOut();
        CHECK(ico_region_select("pal") == 0, "the European region again");
        ui_settings_set_ra_host(NULL);
        printf("settings_ra_test %s: %s\n", argv[2], failures ? "failed" : "ok");
        return failures ? 1 : 0;
    }
    testEntry();
    testStates();
    testGrid();
    testMouse();
    testSystem();
    testPassword();
    testSignOut();
    testLanguages();
    ui_settings_set_ra_host(NULL);
    if (failures) {
        printf("settings_ra_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("settings_ra_test: ok\n");
    return 0;
}
