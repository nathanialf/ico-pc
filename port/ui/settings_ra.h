/*
 * port/ui/settings_ra.h
 *
 * Options > Achievements > RetroAchievements (settings_ra.c): the account's
 * page over the host port/ra/ra_host.h describes, its text entry, and the
 * Achievements list's RetroAchievements section (the account row that opens
 * the page, the loaded set's achievements).  settings.c builds the page
 * with the others (a page of its own, UI_PAGE_RA, reached from that row)
 * and hands its Back here; the page draws and runs itself, so
 * settings.c stays under the repository's 256 KiB file cap.
 *
 * The page by the host's state (ico_ra_host_status):
 *   UNAVAILABLE  one line ("not available on this system"), Back
 *   SIGNED_OUT   what it is in a few lines, User name, Password, Sign in,
 *                Back
 *   SIGNING_IN   a waiting line, Back (which cancels nothing)
 *   SIGNED_IN    the user name and the set's state, Sign out (a second
 *                press signs out), Back
 *   FAILED       the status's message, User name, Password, Sign in, Back
 * Without a host (the headless build, the tests before they install one)
 * the page is UNAVAILABLE's.
 *
 * Text entry: Cross (the disc's confirm), a click or a tap on User name or
 * Password starts typing into it, however it began, and the fields move to
 * the top of the page.  The platform's own keyboard types
 * (ui_settings_ra_text_*, below; the window's text input,
 * port/platform/window_text.c): on a phone or tablet the system's
 * on-screen keyboard opens every time, with its own paste; on a computer
 * the keyboard types (and an on-screen one SDL can ask for opens).  The
 * cursor then waits on Done, a row in Back's place: Cross or a click on it,
 * Triangle, the back button, Start, Enter or Escape ends typing.
 * Only where the window says there is no keyboard to ask for (the text
 * query below answers UI_RA_TEXT_GRID, or none is set: a controller-only
 * computer, the tests) a grid of characters shows under the fields
 * instead, 13 a row, 8 rows (three in view at a time): the pad's
 * directions move on it, Cross types the character, Square deletes the
 * last one, and Done is reached by the pointer (Up or Down from it goes
 * back to the grid).
 *
 * Enter on the user name goes on to the password; Enter on the password
 * signs in when both are filled (a phone keyboard's Done key is Enter).
 *
 * The characters: the grid has the 95 printable ASCII characters (space as
 * a wide cell of its own); a user name takes them without the space (a
 * RetroAchievements user name has none, and the name is drawn: the menu
 * font has every ASCII character); a password takes them with the space,
 * and from a keyboard any other character but a control one (it is never
 * drawn: each character shows as a dot).  A character a field does not
 * take is not typed and a line under the grid says so.
 *
 * The password: kept in this file's buffer only while the page is up,
 * never drawn, never logged; the buffer is wiped (every byte) right after
 * the host's sign-in call and whenever the page closes, however it closes.
 */
#ifndef PORT_UI_SETTINGS_RA_H
#define PORT_UI_SETTINGS_RA_H

#include "../ra/ra_host.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The page's host: ra_host.h's calls (window_host.c installs them).
   NULL, or any of the first three missing, and the page says
   RetroAchievements is not available (Options > Achievements' account row
   too).  status is called once a Main tick while the page or the
   Achievements list is up; rowCount and row (may be NULL, or 0 rows: the
   list then shows the port's own marks, the account's not available) while
   the Achievements list is up. */
typedef struct UiRaHost {
    void (*status)(IcoRaHostStatus *out);
    void (*signIn)(const char *user, const char *password);
    void (*signOut)(void);
    unsigned (*rowCount)(void);
    int (*row)(unsigned i, IcoRaHostRow *out);
} UiRaHost;

void ui_settings_set_ra_host(const UiRaHost *host);

/* the most bytes a field keeps, its end included: the user name the
   host's (ICO_RA_HOST_USER_MAX), the password 128 (no RetroAchievements
   rule known to the port; a longer one is refused with the "full" line) */
#define UI_RA_USER_MAX ICO_RA_HOST_USER_MAX
#define UI_RA_PASSWORD_MAX 128

/* the character grid: UI_RA_GRID_COLS a row, UI_RA_GRID_ROWS rows, of
   which UI_RA_GRID_VIEW are on screen (the view follows the cursor) */
#define UI_RA_GRID_COLS 13
#define UI_RA_GRID_ROWS 8
#define UI_RA_GRID_VIEW 3

/* --- the window's text input (window_text.c) ------------------------------ */

/* the field taking typed text now: 0 none (the page is not up, or nothing
   is being typed), else UI_RA_FIELD_USER or UI_RA_FIELD_PASSWORD */
enum { UI_RA_FIELD_NONE = 0, UI_RA_FIELD_USER, UI_RA_FIELD_PASSWORD };

int ui_settings_ra_text_field(void);

/* how typing goes, the window's answer: UI_RA_TEXT_SYSTEM, the platform's
   keyboard (a physical one, or an on-screen one the window asks for);
   UI_RA_TEXT_GRID, none to ask for (the character grid).  Asked once a
   tick while typing; NULL (the default): the grid */
enum { UI_RA_TEXT_GRID = 0, UI_RA_TEXT_SYSTEM = 1 };

void ui_settings_set_ra_text_query(int (*query)(void));
/* 1 while a field is typed into with the platform's keyboard (no grid) */
int ui_settings_ra_text_system(void);
/* 1 when typing began with a click or a tap (the pointer was in use:
   ui_mouse_menu_active); the log's, the keyboard opens either way */
int ui_settings_ra_text_by_pointer(void);
/* text typed or pasted (UTF-8): each character the field takes is added,
   control characters (a pasted line's end) are skipped, any other is
   refused with the line under the grid.  Ignored while no field is up. */
void ui_settings_ra_text_input(const char *utf8);

/* the editing keys: Backspace deletes the last character at once; Enter
   ends typing (the user name goes on to the password, the password to
   Sign in), Escape ends it, Tab goes to the other field, each at the
   page's next tick */
enum { UI_RA_KEY_BACKSPACE = 1, UI_RA_KEY_ENTER, UI_RA_KEY_ESCAPE, UI_RA_KEY_TAB };

void ui_settings_ra_text_key(int key);
/* the typed field's value box in the layouts' grid (x 0..640, y 2..450:
   ui_mouse_geom.h), for the system keyboard's placement; 0 with no field */
int ui_settings_ra_text_area(float box[4]);

/* --- settings.c's ---------------------------------------------------------- */

/* the page's rows and layout (its proc runs the page); returns the layout,
   -1 when the layout extension is full */
int ui__ra_build(void);

/* Options > Achievements' items after the pop-ups switch (settings.c's
   list hooks), k counted from 0: the account row (RetroAchievements: Sign
   in, Signing in, or Account: the user with the account's count in column
   B; Cross opens this page), then the one list, RetroAchievements' 32 in
   the set's order: the title, the game's mark (column A) and the account's
   (column B: unlocked, locked, or not available while signed out, on a disc
   without a set or for one RetroAchievements does not check); the status
   line says what stops a row (not on this disc, not checked), that it came
   from the account, then the description and points.  items: how many
   (read again at each list refresh); fill 0 for a k outside them; decorate
   sets the header's counts for any k and the status line (empty outside
   them); open: the page's layout for the account row (the list's cursor row
   kept for Back), else -1; back: 1 once after this page's Back (the list
   keeps its place). */
struct UiListSlot;
int ui__ach_items(void);
int ui__ach_fill(int k, struct UiListSlot *out);
void ui__ach_decorate(int k, int headerRow, int statusRow);
int ui__ach_open(int k, int cursorRow);
int ui__ra_ach_back(void);
/* forgets the rows and wipes both fields (ui_settings_reset) */
void ui__ra_reset(void);
/* once a vsync (ui_settings_vsync): the page left by any way but its own
   Back (a layout switched under it) closes: typing ends, the fields are
   wiped */
void ui__ra_vsync(void);
/* settings.c's: leaves page for its parent as Back does (the cursor on the
   row that opened it, what changed saved); the layout to switch to */
int ui__settings_leave_page(int page);

/* --- tests ----------------------------------------------------------------- */

/* the page's rows, -1 before the build */
enum {
    UI_RA_ROW_HEADER = 0,
    UI_RA_ROW_TEXT,       /* the state's lines (what it is, a wait, a failure, the account) */
    UI_RA_ROW_USER,       /* User name's label (the item) */
    UI_RA_ROW_USER_VALUE, /* its value */
    UI_RA_ROW_PASS,
    UI_RA_ROW_PASS_VALUE,
    UI_RA_ROW_SIGN_IN,
    UI_RA_ROW_SIGN_OUT,
    UI_RA_ROW_BACK,
    UI_RA_ROW_EDIT_NOTE, /* under the grid: a refused character, a full field */
    UI_RA_ROW_MARK_UP,   /* the grid's rows above and below the view */
    UI_RA_ROW_MARK_DOWN,
    UI_RA_ROW_DONE, /* while typing, in Back's place: ends typing (a click, a tap, Cross);
                       Up and Down link to the grid's cell, so the pointer takes it */
    UI_RA_ROW_COUNT
};

int ui__ra_row(int which);
/* the grid's cell row in view slot (0 .. UI_RA_GRID_VIEW - 1), column c */
int ui__ra_cell(int slot, int c);
/* the grid's cursor: its row (0 .. UI_RA_GRID_ROWS - 1) and column, and
   the first grid row in view */
void ui__ra_grid_cursor(int *row, int *col, int *view);
/* the characters a field holds now (the user name's text; for the
   password only how many bytes and whether every byte of its buffer is 0) */
const char *ui__ra_user(void);
unsigned ui__ra_password_length(void);
int ui__ra_password_wiped(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_RA_H */
