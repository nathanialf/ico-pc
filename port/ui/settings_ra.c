/*
 * port/ui/settings_ra.c
 *
 * Options > Achievements > RetroAchievements (settings_ra.h): the account's
 * page, its rows by the host's state, the two fields and the character
 * grid; and the Achievements list's RetroAchievements section (at the end).
 *
 * The page, in the layouts' field lines (the Settings window's slots,
 * settings.h UI_SETTINGS_WIN_Y0 + UI_SETTINGS_WIN_PITCH * slot):
 *
 *   RetroAchievements                         header, line 12
 *   the state's lines (up to four)            lines 34 .. 84
 *            User name  ada_lovelace          slot 3 (signed out, failed)
 *             Password  ••••••••              slot 4
 *              Sign in                        slot 5
 *             Sign out                        slot 3 (signed in)
 *                 Back                        slot 9
 *
 * and while a field is typed into (the grid and its prompts only where
 * there is no keyboard to ask for: settings_ra.h; else the fields and
 * Done, the cursor on Done):
 *
 *            User name  ada_                  slot 0
 *             Password                        slot 1
 *     a b c d e f g h i j k l m               the grid's three rows in
 *     n o p q r s t u v w x y z  ▼            view, lines 76, 93, 110
 *     A B C D E F G H I J K L M
 *     (a refused character's line)            line 134
 *     Cross Type  Square Delete  Triangle Done   line 160
 *                 Done                        slot 9 (Back's place)
 *
 * The fields are at the top while typing so a phone's keyboard, which
 * covers the lower part of the screen, leaves them in view (Done may be
 * under it there: the keyboard's own Enter ends typing too).
 */
#include "settings_ra.h"

#include <stdio.h>
#include <string.h>

#include "font.h" /* UI_ALIGN_* */
#include "layout_ext.h"
#include "settings.h"
#include "settings_backup.h"  /* ui__settings_fmt */
#include "settings_newgame.h" /* ui__settings_add_layout, UI__NOTE_SIZE */
#include "settings_wrap.h"
#include "strings.h"
#include "ui_hint.h"
#include "ui_list.h"      /* ui_settings_add_row */
#include "menu_font.h"    /* ui_measure_menu_text */
#include "achievements.h" /* the port's list without a host */
#include "ui_mouse.h"

/* the game's side (common/; layout_texture.h declares the lt_* calls) */
extern PadState pad[16];
extern void CUR_SE(void); /* layout_action.c: the menus' sounds */
extern void POSITIVE_SE(void);
extern void NEGATIVE_SE(void);

/* the port's screens confirm with the disc's confirm and go back with the
   face button that does not confirm (settings.c PAD_OK, PAD_BACK) */
#define PAD_BACK (lt_ext_port_back_buttons())
#define PAD_OK (lt_ext_confirm_button())

#define RA_SLOT_Y(s) (UI_SETTINGS_WIN_Y0 + UI_SETTINGS_WIN_PITCH * (s))
#define RA_ROW_H UI_SETTINGS_ROW_H
#define RA_HEADER_Y 12
#define RA_HEADER_SIZE 30.0f
/* labels right-aligned to x 344, values from 362 (settings.c LABEL_X,
   LABEL_W, ARROW_L_X) */
#define RA_LABEL_X 44
#define RA_LABEL_W 300
#define RA_VALUE_X 362
#define RA_VALUE_W 220
/* the state's lines: wrapped to RA_TEXT_W at the notes' size, at most
   four lines in the box (two y units a field line) */
#define RA_TEXT_X 40
#define RA_TEXT_Y 34
#define RA_TEXT_W 560
#define RA_TEXT_H 100
/* Options > Achievements' list (settings.c buildListPage): the label's box
   and size (a title is cut where even the shrink to 60 % leaves it wider,
   layout_ext.c), the status line's width (achDecorate's) */
#define RA_ACH_LABEL_SIZE 24.0f
#define RA_ACH_LABEL_W 322.0f
#define RA_ACH_STATUS_W 580.0f
#define RA_ACH_STATUS_LINES 2
/* where the rows sit, by slot */
#define RA_SLOT_FIELD_USER 3
#define RA_SLOT_FIELD_PASS 4
#define RA_SLOT_SIGN_IN 5
#define RA_SLOT_SIGN_OUT 3
#define RA_SLOT_BACK 9
#define RA_SLOT_EDIT_USER 0
#define RA_SLOT_EDIT_PASS 1
/* the grid while typing: columns RA_CELL_PITCH apart, centred */
#define RA_GRID_Y 76
#define RA_GRID_PITCH 17
#define RA_CELL_PITCH 40
#define RA_CELL_W 36
#define RA_GRID_X (320 - UI_RA_GRID_COLS * RA_CELL_PITCH / 2)
#define RA_MARK_X 584
#define RA_MARK_W 32
#define RA_EDIT_NOTE_Y 134
#define RA_HINT_Y 160
/* a field's value shows at most this many characters (the last ones, after
   an ellipsis); the password as many dots */
#define RA_SHOW_MAX 24

/* the grid's characters; the last row's fourth cell is the space, drawn
   wide with its word (UI_STR_RA_SPACE) */
static const char *const kGrid[UI_RA_GRID_ROWS] = {
    "abcdefghijklm", "nopqrstuvwxyz", "ABCDEFGHIJKLM",  "NOPQRSTUVWXYZ",
    "0123456789.-_", "!@#$%^&*()+=?", "[]{}<>,;:'\"`~", "/\\| ",
};

static UiRaHost s_host;
static int s_hostSet;
static int s_row[UI_RA_ROW_COUNT];
static int s_cell[UI_RA_GRID_VIEW][UI_RA_GRID_COLS];
static UiHint s_hint;
static int s_layout = -1;
static int s_open;               /* the page is up (its proc ran, no close since) */
static int s_lastState = -1;     /* the state the rows were last laid out for */
static int s_editing;            /* UI_RA_FIELD_* typed into, 0 none */
static int s_byPointer;          /* typing began with a click or a tap */
static int s_system;             /* the platform's keyboard types (no grid): s_textQuery */
static int s_systemLogged = -1;  /* the way logged for this typing (s_system), -1 none */
static int (*s_textQuery)(void); /* UI_RA_TEXT_* now; NULL: the grid */
static int s_keys;               /* Enter, Escape, Tab waiting for the proc (bits 1 << key) */
static int s_signOutAsked;       /* Sign out pressed once: the second press signs out */
static int s_editNote = -1;      /* the line under the grid: a string id, -1 none */
static int s_gRow, s_gCol, s_gView;
static int s_labelledView = -1, s_labelledLang = -1;
static char s_user[UI_RA_USER_MAX];
static char s_pass[UI_RA_PASSWORD_MAX];
static unsigned s_refused; /* refused characters, for the log's count */

static LtProperty *P(int index)
{
    return lt_ext_prop(index);
}

/* every byte to 0, which the compiler may not drop as a dead store */
static void wipe(char *p, size_t n)
{
    volatile char *v = p;
    while (n--) {
        *v++ = 0;
    }
}

static void wipeFields(void)
{
    wipe(s_pass, sizeof(s_pass));
    wipe(s_user, sizeof(s_user));
}

void ui_settings_set_ra_host(const UiRaHost *host)
{
    s_hostSet =
        host != NULL && host->status != NULL && host->signIn != NULL && host->signOut != NULL;
    if (s_hostSet) {
        s_host = *host;
    } else {
        memset(&s_host, 0, sizeof(s_host));
    }
}

static void status(IcoRaHostStatus *st)
{
    memset(st, 0, sizeof(*st));
    st->state = ICO_RA_HOST_UNAVAILABLE;
    if (s_hostSet) {
        s_host.status(st);
        st->user[sizeof(st->user) - 1] = '\0';
        st->message[sizeof(st->message) - 1] = '\0';
    }
}

static const char *stateName(int s)
{
    switch (s) {
    case ICO_RA_HOST_SIGNED_OUT:
        return "signed out";
    case ICO_RA_HOST_SIGNING_IN:
        return "signing in";
    case ICO_RA_HOST_SIGNED_IN:
        return "signed in";
    case ICO_RA_HOST_FAILED:
        return "the sign-in failed";
    default:
        return "not available";
    }
}

/* ------------------------------------------------------------ the fields */

static char *field(int f, size_t *size)
{
    *size = f == UI_RA_FIELD_PASSWORD ? sizeof(s_pass) : sizeof(s_user);
    return f == UI_RA_FIELD_PASSWORD ? s_pass : s_user;
}

/* the length of the UTF-8 sequence starting with byte c (1 for a stray
   continuation byte) */
static unsigned seqLen(unsigned char c)
{
    return c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
}

static unsigned charCount(const char *s)
{
    unsigned n = 0;
    for (; *s != '\0'; s++) {
        n += ((unsigned char)*s & 0xC0) != 0x80;
    }
    return n;
}

static void refuse(int str)
{
    s_editNote = str;
    if (++s_refused <= 8 || s_refused % 100 == 0) {
        fprintf(stderr, "settings: RetroAchievements: %s (%u)\n",
                str == UI_STR_RA_FULL ? "a character past the field's end was refused"
                                      : "a character the field does not take was refused",
                s_refused);
    }
}

/* one character (its UTF-8 bytes, n of them) into field f: the user name
   takes printable ASCII but the space, the password printable ASCII and
   any character from U+0080 on; a control character is skipped */
static void addChar(int f, const char *c, unsigned n)
{
    const unsigned char b = (unsigned char)c[0];
    size_t size;
    char *s = field(f, &size);
    if (n == 1 && (b < 0x20 || b == 0x7F)) {
        return; /* a line's end in a paste, a tab: not text */
    }
    if (f == UI_RA_FIELD_USER ? (n != 1 || b == ' ') : (n == 1 && b < 0x20)) {
        refuse(UI_STR_RA_REFUSED);
        return;
    }
    const size_t len = strlen(s);
    if (len + n >= size) {
        refuse(UI_STR_RA_FULL);
        return;
    }
    memcpy(s + len, c, n);
    s[len + n] = '\0';
    s_editNote = -1;
}

static void deleteChar(int f)
{
    size_t size;
    char *s = field(f, &size);
    size_t len = strlen(s);
    while (len > 0) {
        const unsigned char b = (unsigned char)s[--len];
        s[len] = '\0';
        if ((b & 0xC0) != 0x80) {
            break;
        }
    }
    s_editNote = -1;
}

void ui_settings_ra_text_input(const char *utf8)
{
    if (ui_settings_ra_text_field() == UI_RA_FIELD_NONE || utf8 == NULL) {
        return;
    }
    for (const char *p = utf8; *p != '\0';) {
        unsigned n = seqLen((unsigned char)*p);
        unsigned k = 1;
        while (k < n && ((unsigned char)p[k] & 0xC0) == 0x80) {
            k++;
        }
        if (k != n) {
            refuse(UI_STR_RA_REFUSED); /* a broken sequence: its first byte */
            p += 1;
            continue;
        }
        addChar(s_editing, p, n);
        p += n;
    }
}

void ui_settings_set_ra_text_query(int (*query)(void))
{
    s_textQuery = query;
}

int ui_settings_ra_text_system(void)
{
    return ui_settings_ra_text_field() != UI_RA_FIELD_NONE && s_system;
}

/* the way typing goes now: the platform's keyboard where the window says
   it has one, else the grid; asked every tick (a keyboard plugged in or
   out, the text input failing to start) and logged when it changes */
static int gridCellNow(void);

static void textWay(void)
{
    s_system = s_textQuery != NULL && s_textQuery() == UI_RA_TEXT_SYSTEM;
    if (!s_system && s_systemLogged == 1 && s_layout >= 0) {
        /* the window fell back to the grid while typing: the cursor from
           Done to the grid's cell */
        lt_ext_layout(s_layout)->curItem = gridCellNow();
    }
    if (s_system != s_systemLogged) {
        s_systemLogged = s_system;
        fprintf(stderr, "settings: RetroAchievements: typing the %s with %s\n",
                s_editing == UI_RA_FIELD_PASSWORD ? "password" : "user name",
                s_system ? "the system's keyboard" : "the character grid (no keyboard to ask for)");
    }
}

void ui_settings_ra_text_key(int key)
{
    if (ui_settings_ra_text_field() == UI_RA_FIELD_NONE) {
        return;
    }
    if (key == UI_RA_KEY_BACKSPACE) {
        deleteChar(s_editing);
    } else if (key == UI_RA_KEY_ENTER || key == UI_RA_KEY_ESCAPE || key == UI_RA_KEY_TAB) {
        s_keys |= 1 << key;
    }
}

int ui_settings_ra_text_field(void)
{
    return s_open && s_layout >= 0 && current_layout_id == s_layout ? s_editing : UI_RA_FIELD_NONE;
}

int ui_settings_ra_text_by_pointer(void)
{
    return ui_settings_ra_text_field() != UI_RA_FIELD_NONE && s_byPointer;
}

int ui_settings_ra_text_area(float box[4])
{
    const int f = ui_settings_ra_text_field();
    if (f == UI_RA_FIELD_NONE) {
        return 0;
    }
    const LtProperty *v =
        P(s_row[f == UI_RA_FIELD_PASSWORD ? UI_RA_ROW_PASS_VALUE : UI_RA_ROW_USER_VALUE]);
    box[0] = (float)v->dispX;
    box[1] = 2.0f * (float)v->dispY;
    box[2] = (float)v->dispW;
    box[3] = (float)v->dispH;
    return 1;
}

/* the value a field shows: the user name's last characters, the password
   a dot each; a cursor mark while typed into */
static void fieldText(int f, char *out, size_t size)
{
    const char *s = f == UI_RA_FIELD_PASSWORD ? s_pass : s_user;
    const unsigned n = charCount(s);
    size_t k = 0;
    out[0] = '\0';
    if (n > RA_SHOW_MAX) {
        k += (size_t)snprintf(out, size, "\xE2\x80\xA6"); /* U+2026 */
    }
    if (f == UI_RA_FIELD_PASSWORD) {
        for (unsigned i = 0; i < n && i < RA_SHOW_MAX && k + 4 < size; i++) {
            memcpy(out + k, "\xE2\x80\xA2", 3); /* U+2022 */
            k += 3;
        }
        out[k] = '\0';
    } else {
        /* the user name is ASCII (addChar): a byte a character */
        snprintf(out + k, size - k, "%s", s + (n > RA_SHOW_MAX ? n - RA_SHOW_MAX : 0));
        k = strlen(out);
    }
    if (s_editing == f && k + 2 < size) {
        out[k++] = '_';
        out[k] = '\0';
    }
    if (out[0] == '\0') {
        snprintf(out, size, " ");
    }
}

/* ------------------------------------------------------------- the grid */

static int gridLen(int r)
{
    return (int)strlen(kGrid[r]);
}

/* the cells of the rows in view: their characters, the space cell wide,
   the cells past a short row's end masked, left and right in a loop */
static void gridLabel(void)
{
    const int lang = (int)ui_get_language();
    if (s_labelledView == s_gView && s_labelledLang == lang) {
        return;
    }
    s_labelledView = s_gView;
    s_labelledLang = lang;
    for (int v = 0; v < UI_RA_GRID_VIEW; v++) {
        const int r = s_gView + v;
        const int n = gridLen(r);
        for (int c = 0; c < UI_RA_GRID_COLS; c++) {
            const int cell = s_cell[v][c];
            LtProperty *p = P(cell);
            p->dispW = RA_CELL_W;
            if (c >= n) {
                lt_ext_set_text(cell, " ");
                continue;
            }
            if (kGrid[r][c] == ' ') {
                lt_ext_set_text(cell, ui_str(UI_STR_RA_SPACE));
                p->dispW = (UI_RA_GRID_COLS - c) * RA_CELL_PITCH - (RA_CELL_PITCH - RA_CELL_W);
            } else {
                const char ch[2] = {kGrid[r][c], '\0'};
                lt_ext_set_text(cell, ch);
            }
            p->leftItem = s_cell[v][(c + n - 1) % n];
            p->rightItem = s_cell[v][(c + 1) % n];
            p->upItem = p->downItem = -1; /* the proc moves the rows */
        }
    }
}

/* the view: the cursor's row in it, a row of context where there is one */
static void gridView(void)
{
    if (s_gRow < s_gView + 1) {
        s_gView = s_gRow - 1;
    }
    if (s_gRow > s_gView + UI_RA_GRID_VIEW - 2) {
        s_gView = s_gRow - UI_RA_GRID_VIEW + 2;
    }
    if (s_gView > UI_RA_GRID_ROWS - UI_RA_GRID_VIEW) {
        s_gView = UI_RA_GRID_ROWS - UI_RA_GRID_VIEW;
    }
    if (s_gView < 0) {
        s_gView = 0;
    }
}

static int gridCellNow(void)
{
    return s_cell[s_gRow - s_gView][s_gCol];
}

/* the layout's cursor on a cell: the grid's cursor follows it (a left or
   right move, a click) */
static void gridFollow(int cur)
{
    for (int v = 0; v < UI_RA_GRID_VIEW; v++) {
        for (int c = 0; c < UI_RA_GRID_COLS && c < gridLen(s_gView + v); c++) {
            if (s_cell[v][c] == cur) {
                s_gRow = s_gView + v;
                s_gCol = c;
                return;
            }
        }
    }
}

static void gridMove(int dir)
{
    s_gRow = (s_gRow + dir + UI_RA_GRID_ROWS) % UI_RA_GRID_ROWS;
    if (s_gCol >= gridLen(s_gRow)) {
        s_gCol = gridLen(s_gRow) - 1;
    }
    gridView();
    gridLabel();
}

/* ------------------------------------------------------------- the rows */

static void place(int which, int y)
{
    P(s_row[which])->dispY = y;
    if (which == UI_RA_ROW_USER || which == UI_RA_ROW_PASS) {
        P(s_row[which + 1])->dispY = y; /* the value */
    }
}

static void show(int row, int on)
{
    if (row >= 0) {
        lt_mask_property(row, on ? 0 : 1);
    }
}

static void textLines(const char *text)
{
    char buf[512];
    ui__settings_wrap_text(text, UI__NOTE_SIZE, (float)RA_TEXT_W, buf, sizeof(buf));
    lt_ext_set_text(s_row[UI_RA_ROW_TEXT], buf);
}

static const char *gameLine(const IcoRaHostStatus *st, char *buf, unsigned size)
{
    switch (st->game) {
    case ICO_RA_GAME_LOADING:
        return ui_str(UI_STR_RA_GAME_LOADING);
    case ICO_RA_GAME_READY: {
        const int v[2] = {(int)st->unlocked, (int)st->total};
        return ui__settings_fmt(UI_STR_RA_GAME_READY, "dd", v, NULL, buf, size);
    }
    case ICO_RA_GAME_UNKNOWN:
        return ui_str(UI_STR_RA_GAME_UNKNOWN);
    case ICO_RA_GAME_FAILED:
        return ui_str(UI_STR_RA_GAME_FAILED);
    default:
        return ui_str(UI_STR_RA_GAME_NONE);
    }
}

/* the state's lines */
static void stateText(const IcoRaHostStatus *st)
{
    char a[256], b[512], c[160];
    switch (st->state) {
    case ICO_RA_HOST_SIGNED_OUT:
        textLines(ui_str(UI_STR_RA_ABOUT));
        break;
    case ICO_RA_HOST_SIGNING_IN:
        textLines(ui__settings_fmt(UI_STR_RA_SIGNING_IN, "s", NULL, st->user, a, sizeof(a)));
        break;
    case ICO_RA_HOST_SIGNED_IN:
        ui__settings_fmt(UI_STR_RA_SIGNED_IN, "s", NULL, st->user, a, sizeof(a));
        /* a space between the two sentences after a Latin or Hangul
           table's full stop, none after a Japanese or Chinese one (。) */
        snprintf(b, sizeof(b), "%s%s%s", a,
                 a[0] != '\0' && (unsigned char)a[strlen(a) - 1] < 0x80 ? " " : "",
                 gameLine(st, c, sizeof(c)));
        textLines(b);
        break;
    case ICO_RA_HOST_FAILED:
        textLines(st->message[0] != '\0'
                      ? ui__settings_fmt(UI_STR_RA_FAILED, "s", NULL, st->message, b, sizeof(b))
                      : ui_str(UI_STR_RA_FAILED_PLAIN));
        break;
    default:
        textLines(ui_str(UI_STR_RA_UNAVAILABLE));
        break;
    }
}

static int fieldsUp(int state)
{
    return state == ICO_RA_HOST_SIGNED_OUT || state == ICO_RA_HOST_FAILED;
}

/* the navigable rows of the state (not while typing), in order */
static int navRows(int state, int *rows)
{
    int n = 0;
    if (fieldsUp(state)) {
        rows[n++] = s_row[UI_RA_ROW_USER];
        rows[n++] = s_row[UI_RA_ROW_PASS];
        rows[n++] = s_row[UI_RA_ROW_SIGN_IN];
    } else if (state == ICO_RA_HOST_SIGNED_IN) {
        rows[n++] = s_row[UI_RA_ROW_SIGN_OUT];
    }
    rows[n++] = s_row[UI_RA_ROW_BACK];
    return n;
}

static void endEdit(const char *why)
{
    if (s_editing == UI_RA_FIELD_NONE) {
        return;
    }
    fprintf(stderr, "settings: RetroAchievements: typing the %s ended (%s)\n",
            s_editing == UI_RA_FIELD_PASSWORD ? "password" : "user name", why);
    s_editing = UI_RA_FIELD_NONE;
    s_editNote = -1;
    s_keys = 0;
    s_systemLogged = -1;
}

static void beginEdit(int f)
{
    s_editing = f;
    s_byPointer = ui_mouse_menu_active();
    s_editNote = -1;
    s_keys = 0;
    gridView();
    s_labelledView = -1; /* the cells' links and widths set again */
    gridLabel();
    fprintf(stderr, "settings: RetroAchievements: typing the %s (begun %s)\n",
            f == UI_RA_FIELD_PASSWORD ? "password" : "user name",
            s_byPointer ? "with the pointer" : "with a button");
    s_systemLogged = -1;
    textWay();
}

/* the rows for the state now: shown or masked, placed, linked; the
   texts; the cursor on a row the state shows */
static void sync(const IcoRaHostStatus *st)
{
    LtProp *lay = lt_ext_layout(s_layout);
    const int state = st->state;
    char buf[160];
    if (!fieldsUp(state)) {
        endEdit("the state changed");
    }
    const int editing = s_editing != UI_RA_FIELD_NONE;
    if (editing) {
        textWay();
    }
    const int grid = editing && !s_system;
    show(s_row[UI_RA_ROW_HEADER], 1);
    show(s_row[UI_RA_ROW_TEXT], !editing);
    stateText(st);
    for (int k = UI_RA_ROW_USER; k <= UI_RA_ROW_PASS_VALUE; k++) {
        show(s_row[k], fieldsUp(state));
    }
    place(UI_RA_ROW_USER, RA_SLOT_Y(editing ? RA_SLOT_EDIT_USER : RA_SLOT_FIELD_USER));
    place(UI_RA_ROW_PASS, RA_SLOT_Y(editing ? RA_SLOT_EDIT_PASS : RA_SLOT_FIELD_PASS));
    fieldText(UI_RA_FIELD_USER, buf, sizeof(buf));
    lt_ext_set_text(s_row[UI_RA_ROW_USER_VALUE], buf);
    fieldText(UI_RA_FIELD_PASSWORD, buf, sizeof(buf));
    lt_ext_set_text(s_row[UI_RA_ROW_PASS_VALUE], buf);
    show(s_row[UI_RA_ROW_SIGN_IN], fieldsUp(state) && !editing);
    lt_ext_set_dim(s_row[UI_RA_ROW_SIGN_IN], s_user[0] == '\0' || s_pass[0] == '\0');
    show(s_row[UI_RA_ROW_SIGN_OUT], state == ICO_RA_HOST_SIGNED_IN);
    lt_ext_set_str(s_row[UI_RA_ROW_SIGN_OUT],
                   s_signOutAsked ? UI_STR_RA_SIGN_OUT_AGAIN : UI_STR_RA_SIGN_OUT);
    show(s_row[UI_RA_ROW_BACK], !editing);
    /* Done in Back's place while typing: a click or a tap ends it (a mouse
       alone has no Triangle) */
    show(s_row[UI_RA_ROW_DONE], editing);
    /* the grid */
    for (int v = 0; v < UI_RA_GRID_VIEW; v++) {
        for (int c = 0; c < UI_RA_GRID_COLS; c++) {
            show(s_cell[v][c], grid && c < gridLen(s_gView + v));
        }
    }
    if (grid) {
        gridLabel();
    }
    show(s_row[UI_RA_ROW_MARK_UP], grid && s_gView > 0);
    show(s_row[UI_RA_ROW_MARK_DOWN], grid && s_gView + UI_RA_GRID_VIEW < UI_RA_GRID_ROWS);
    show(s_row[UI_RA_ROW_EDIT_NOTE], editing && s_editNote >= 0);
    if (s_editNote >= 0) {
        lt_ext_set_str(s_row[UI_RA_ROW_EDIT_NOTE], s_editNote);
    }
    for (int i = 0; i < s_hint.n; i++) {
        ui_hint_show(&s_hint, i, grid);
    }
    ui_hint_layout(&s_hint);
    /* the cursor */
    if (editing && s_system) {
        /* the platform's keyboard types: the cursor on Done (Cross or a
           click ends typing), no links (Done is the layout's current item,
           which keeps it an item for the pointer) */
        LtProperty *done = P(s_row[UI_RA_ROW_DONE]);
        done->upItem = done->downItem = -1;
        lay->curItem = s_row[UI_RA_ROW_DONE];
        return;
    }
    if (editing) {
        int on = 0;
        for (int v = 0; v < UI_RA_GRID_VIEW; v++) {
            for (int c = 0; c < gridLen(s_gView + v); c++) {
                on |= lay->curItem == s_cell[v][c];
            }
        }
        if (on) {
            gridFollow(lay->curItem); /* a left or right move, a click */
            gridView();
            gridLabel();
        }
        /* Done's Up and Down: the grid's cell.  The links also make it an
           item for the pointer (ui_mouse_geom.c skips a row with no links
           that no row names: a heading's); the proc takes Up and Down from
           it first, to the same cell */
        LtProperty *done = P(s_row[UI_RA_ROW_DONE]);
        done->upItem = done->downItem = gridCellNow();
        if (!on && lay->curItem == s_row[UI_RA_ROW_DONE]) {
            return; /* the pointer on Done */
        }
        lay->curItem = gridCellNow();
        return;
    }
    int rows[8];
    const int n = navRows(state, rows);
    int here = -1;
    for (int i = 0; i < n; i++) {
        LtProperty *p = P(rows[i]);
        p->upItem = rows[(i + n - 1) % n];
        p->downItem = rows[(i + 1) % n];
        p->leftItem = p->rightItem = -1;
        here = lay->curItem == rows[i] ? i : here;
    }
    if (state != s_lastState) {
        /* a failed sign-in: on Password (the buffer was wiped); signed out:
           on User name; otherwise the state's first row */
        here = state == ICO_RA_HOST_FAILED && fieldsUp(state) ? 1 : here < 0 ? 0 : here;
        if (s_lastState >= 0) {
            fprintf(stderr, "settings: RetroAchievements: %s\n", stateName(state));
        }
        s_lastState = state;
    }
    if (here < 0) {
        here = 0;
    }
    lay->curItem = rows[here];
    if (rows[here] != s_row[UI_RA_ROW_SIGN_OUT]) {
        s_signOutAsked = 0; /* moved off Sign out: the first press forgotten */
    }
}

/* ------------------------------------------------------------- the proc */

static int s_achRow = -1; /* the Achievements list's row that opened the page */
static int s_achBack;     /* the page left for that list: it keeps its place */

/* Back: to the Achievements list, its cursor on the account row */
static int leavePage(void)
{
    const int achL = ui_settings_page_layout(UI_PAGE_ACHIEVEMENTS);
    if (achL >= 0 && s_achRow >= 0) {
        lt_ext_layout(achL)->defaultItem = s_achRow;
        s_achBack = 1;
    }
    return ui__settings_leave_page(UI_PAGE_RA);
}

static void pageClose(const char *how)
{
    if (!s_open) {
        return;
    }
    endEdit(how);
    wipeFields();
    s_open = 0;
    s_signOutAsked = 0;
    s_lastState = -1;
    fprintf(stderr, "settings: RetroAchievements page closed (%s); the fields wiped\n", how);
}

static void signIn(void)
{
    if (s_user[0] == '\0' || s_pass[0] == '\0') {
        NEGATIVE_SE();
        return;
    }
    POSITIVE_SE();
    s_host.signIn(s_user, s_pass);
    wipe(s_pass, sizeof(s_pass));
    fprintf(stderr, "settings: RetroAchievements: sign-in asked; the password's buffer wiped\n");
}

/* a key the window's text input queued (Enter, Escape, Tab) */
static void textKeys(void)
{
    const int keys = s_keys;
    s_keys = 0;
    if (keys & (1 << UI_RA_KEY_TAB)) {
        const int other = s_editing == UI_RA_FIELD_USER ? UI_RA_FIELD_PASSWORD : UI_RA_FIELD_USER;
        endEdit("Tab");
        beginEdit(other);
    } else if (keys & (1 << UI_RA_KEY_ENTER)) {
        const int was = s_editing;
        endEdit("Enter");
        if (was == UI_RA_FIELD_USER) {
            beginEdit(UI_RA_FIELD_PASSWORD);
        } else if (s_user[0] == '\0') {
            beginEdit(UI_RA_FIELD_USER); /* no name yet: it next */
        } else {
            /* Enter on the password signs in (the keyboard's Done on a
               phone): the fewest steps; with no password the cursor waits
               on the greyed Sign in */
            lt_ext_layout(s_layout)->curItem = s_row[UI_RA_ROW_SIGN_IN];
            if (s_pass[0] != '\0' && s_hostSet) {
                signIn();
            }
        }
    } else if (keys & (1 << UI_RA_KEY_ESCAPE)) {
        const int was = s_editing;
        endEdit("Escape");
        lt_ext_layout(s_layout)->curItem =
            s_row[was == UI_RA_FIELD_PASSWORD ? UI_RA_ROW_PASS : UI_RA_ROW_USER];
    }
}

static int raProc(int first, int item)
{
    IcoRaHostStatus st;
    LtProp *lay = lt_ext_layout(s_layout);
    (void)item;
    ui_settings_apply_language();
    status(&st);
    if (first || !s_open) {
        s_open = 1;
        s_lastState = -1;
        s_signOutAsked = 0;
        s_editing = UI_RA_FIELD_NONE;
        fprintf(stderr, "settings: RetroAchievements page: %s\n", stateName(st.state));
    }
    if (s_editing != UI_RA_FIELD_NONE && s_keys != 0) {
        textKeys();
    }
    sync(&st);
    if (lt_fade_status() != 2) {
        return -1;
    }
    lt_analog2Pad();
    const int flags = pad[0].flags;
    const int cur = lay->curItem;
    if (s_editing != UI_RA_FIELD_NONE) {
        if (flags & (PAD_BACK | LT_PAD_START)) {
            const int was = s_editing;
            CUR_SE();
            endEdit((flags & LT_PAD_START) ? "Start" : "the back button");
            lay->curItem = s_row[was == UI_RA_FIELD_PASSWORD ? UI_RA_ROW_PASS : UI_RA_ROW_USER];
            sync(&st);
            return -1;
        }
        if ((flags & PAD_OK) && cur == s_row[UI_RA_ROW_DONE]) {
            const int was = s_editing;
            CUR_SE();
            endEdit("Done");
            lay->curItem = s_row[was == UI_RA_FIELD_PASSWORD ? UI_RA_ROW_PASS : UI_RA_ROW_USER];
            sync(&st);
            return -1;
        }
        if (s_system) {
            /* the platform's keyboard types; the pad ends it (above) or
               deletes */
            if ((flags & LT_PAD_SQUARE) && s_editing != UI_RA_FIELD_NONE) {
                deleteChar(s_editing);
            }
            sync(&st);
            return -1;
        }
        if ((flags & (LT_PAD_UP | LT_PAD_DOWN)) && cur == s_row[UI_RA_ROW_DONE]) {
            CUR_SE();
            lay->curItem = gridCellNow(); /* back on the grid where it was */
            sync(&st);
            return -1;
        }
        if (flags & PAD_OK) {
            const char ch = kGrid[s_gRow][s_gCol];
            const int note = s_editNote;
            addChar(s_editing, &ch, 1);
            if (s_editNote >= 0 && s_editNote != note) {
                NEGATIVE_SE();
            } else {
                CUR_SE();
            }
        } else if (flags & LT_PAD_SQUARE) {
            size_t size;
            const char *s = field(s_editing, &size);
            if (s[0] == '\0') {
                NEGATIVE_SE();
            } else {
                CUR_SE();
                deleteChar(s_editing);
            }
        } else if (flags & (LT_PAD_UP | LT_PAD_DOWN)) {
            CUR_SE();
            gridMove((flags & LT_PAD_UP) ? -1 : 1);
            lay->curItem = gridCellNow();
        }
        sync(&st);
        return -1;
    }
    if (flags & PAD_BACK) {
        pageClose("Back");
        return leavePage();
    }
    if (!(flags & PAD_OK)) {
        return -1;
    }
    if (cur == s_row[UI_RA_ROW_BACK]) {
        pageClose("Back");
        return leavePage();
    }
    if (!s_hostSet) {
        return -1;
    }
    if (cur == s_row[UI_RA_ROW_USER] || cur == s_row[UI_RA_ROW_PASS]) {
        POSITIVE_SE();
        beginEdit(cur == s_row[UI_RA_ROW_PASS] ? UI_RA_FIELD_PASSWORD : UI_RA_FIELD_USER);
        sync(&st);
    } else if (cur == s_row[UI_RA_ROW_SIGN_IN]) {
        signIn();
    } else if (cur == s_row[UI_RA_ROW_SIGN_OUT]) {
        if (!s_signOutAsked) {
            s_signOutAsked = 1;
            CUR_SE();
            fprintf(stderr, "settings: RetroAchievements: Sign out pressed once (a second "
                            "press signs out)\n");
        } else {
            s_signOutAsked = 0;
            POSITIVE_SE();
            s_host.signOut();
            fprintf(stderr, "settings: RetroAchievements: signed out from the page\n");
        }
        sync(&st);
    }
    return -1;
}

/* ------------------------------------------------------------ the build */

static int addRow(int y, int x, int w, int h, int selectable, int owner, int strId,
                  const char *text, float size, int align)
{
    const int r = ui_settings_add_row(x, y, w, h, selectable, owner, strId, text, size, align);
    if (r >= 0) {
        P(r)->defaultMask = 1; /* the proc shows what the state has */
    }
    return r;
}

int ui__ra_build(void)
{
    static const UiHintItem kHint[] = {
        {LT_GLYPH_CROSS, -1, UI_STR_RA_TYPE},
        {LT_GLYPH_SQUARE, -1, UI_STR_RA_DELETE},
        {LT_GLYPH_TRIANGLE, -1, UI_STR_RA_DONE},
    };
    const int first = lt_ext_prop_count() + LT_GAME_PROPERTY_COUNT;
    int *r = s_row;
    r[UI_RA_ROW_HEADER] = ui_settings_add_row(20, RA_HEADER_Y, 600, 40, 0, -1, UI_STR_SECTION_RA,
                                              NULL, RA_HEADER_SIZE, UI_ALIGN_CENTER);
    if (r[UI_RA_ROW_HEADER] < 0) {
        return -1;
    }
    P(r[UI_RA_ROW_HEADER])->centerX = 1;
    r[UI_RA_ROW_TEXT] = addRow(RA_TEXT_Y, RA_TEXT_X, RA_TEXT_W, RA_TEXT_H, 0, -1, 0, " ",
                               UI__NOTE_SIZE, UI_ALIGN_CENTER);
    r[UI_RA_ROW_USER] = addRow(RA_SLOT_Y(RA_SLOT_FIELD_USER), RA_LABEL_X, RA_LABEL_W, RA_ROW_H, 1,
                               -1, UI_STR_RA_USER, NULL, 0.0f, UI_ALIGN_RIGHT);
    r[UI_RA_ROW_USER_VALUE] = addRow(RA_SLOT_Y(RA_SLOT_FIELD_USER), RA_VALUE_X, RA_VALUE_W,
                                     RA_ROW_H, 1, r[UI_RA_ROW_USER], 0, " ", 0.0f, UI_ALIGN_LEFT);
    r[UI_RA_ROW_PASS] = addRow(RA_SLOT_Y(RA_SLOT_FIELD_PASS), RA_LABEL_X, RA_LABEL_W, RA_ROW_H, 1,
                               -1, UI_STR_RA_PASSWORD, NULL, 0.0f, UI_ALIGN_RIGHT);
    r[UI_RA_ROW_PASS_VALUE] = addRow(RA_SLOT_Y(RA_SLOT_FIELD_PASS), RA_VALUE_X, RA_VALUE_W,
                                     RA_ROW_H, 1, r[UI_RA_ROW_PASS], 0, " ", 0.0f, UI_ALIGN_LEFT);
    r[UI_RA_ROW_SIGN_IN] = addRow(RA_SLOT_Y(RA_SLOT_SIGN_IN), RA_LABEL_X, RA_LABEL_W, RA_ROW_H, 1,
                                  -1, UI_STR_RA_SIGN_IN, NULL, 0.0f, UI_ALIGN_RIGHT);
    r[UI_RA_ROW_SIGN_OUT] = addRow(RA_SLOT_Y(RA_SLOT_SIGN_OUT), RA_LABEL_X, RA_LABEL_W, RA_ROW_H, 1,
                                   -1, UI_STR_RA_SIGN_OUT, NULL, 0.0f, UI_ALIGN_RIGHT);
    r[UI_RA_ROW_BACK] = addRow(RA_SLOT_Y(RA_SLOT_BACK), RA_LABEL_X, RA_LABEL_W, RA_ROW_H, 1, -1,
                               UI_STR_BACK, NULL, 0.0f, UI_ALIGN_RIGHT);
    r[UI_RA_ROW_DONE] = addRow(RA_SLOT_Y(RA_SLOT_BACK), RA_LABEL_X, RA_LABEL_W, RA_ROW_H, 1, -1,
                               UI_STR_RA_DONE, NULL, 0.0f, UI_ALIGN_RIGHT);
    r[UI_RA_ROW_EDIT_NOTE] = addRow(RA_EDIT_NOTE_Y, 20, 600, 30, 0, -1, UI_STR_RA_REFUSED, NULL,
                                    UI__NOTE_SIZE, UI_ALIGN_CENTER);
    r[UI_RA_ROW_MARK_UP] = addRow(RA_GRID_Y, RA_MARK_X, RA_MARK_W, RA_ROW_H, 0, -1, 0,
                                  "\xE2\x96\xB2", UI__NOTE_SIZE, UI_ALIGN_CENTER);
    r[UI_RA_ROW_MARK_DOWN] =
        addRow(RA_GRID_Y + RA_GRID_PITCH * (UI_RA_GRID_VIEW - 1), RA_MARK_X, RA_MARK_W, RA_ROW_H, 0,
               -1, 0, "\xE2\x96\xBC", UI__NOTE_SIZE, UI_ALIGN_CENTER);
    for (int k = 0; k < UI_RA_ROW_COUNT; k++) {
        if (r[k] < 0) {
            return -1;
        }
    }
    P(r[UI_RA_ROW_EDIT_NOTE])->centerX = 1;
    /* Done: no left or right; its Up and Down, the grid's cell, are set
       while typing (sync) */
    P(r[UI_RA_ROW_DONE])->upItem = P(r[UI_RA_ROW_DONE])->downItem = -1;
    P(r[UI_RA_ROW_DONE])->leftItem = P(r[UI_RA_ROW_DONE])->rightItem = -1;
    lt_ext_set_dim(r[UI_RA_ROW_MARK_UP], 1);
    lt_ext_set_dim(r[UI_RA_ROW_MARK_DOWN], 1);
    lt_ext_set_pointer_role(r[UI_RA_ROW_MARK_UP], LT_POINTER_NONE);
    lt_ext_set_pointer_role(r[UI_RA_ROW_MARK_DOWN], LT_POINTER_NONE);
    for (int v = 0; v < UI_RA_GRID_VIEW; v++) {
        for (int c = 0; c < UI_RA_GRID_COLS; c++) {
            s_cell[v][c] = addRow(RA_GRID_Y + RA_GRID_PITCH * v,
                                  RA_GRID_X + RA_CELL_PITCH * c + (RA_CELL_PITCH - RA_CELL_W) / 2,
                                  RA_CELL_W, RA_ROW_H, 1, -1, 0, " ", 0.0f, UI_ALIGN_CENTER);
            if (s_cell[v][c] < 0) {
                return -1;
            }
        }
    }
    ui_hint_build(&s_hint, RA_HINT_Y, UI__NOTE_SIZE, kHint,
                  (int)(sizeof(kHint) / sizeof(kHint[0])));
    const int last = lt_ext_prop_count() + LT_GAME_PROPERTY_COUNT;
    s_layout = ui__settings_add_layout(first, last, 0.6f, raProc, r[UI_RA_ROW_BACK]);
    s_gRow = s_gCol = s_gView = 0;
    s_labelledView = s_labelledLang = -1;
    return s_layout;
}

void ui__ra_reset(void)
{
    pageClose("the menus were rebuilt");
    wipeFields();
    s_achRow = -1;
    s_achBack = 0;
    for (int k = 0; k < UI_RA_ROW_COUNT; k++) {
        s_row[k] = -1;
    }
    for (int v = 0; v < UI_RA_GRID_VIEW; v++) {
        for (int c = 0; c < UI_RA_GRID_COLS; c++) {
            s_cell[v][c] = -1;
        }
    }
    memset(&s_hint, 0, sizeof(s_hint));
    s_layout = -1;
    s_open = 0;
    s_editing = UI_RA_FIELD_NONE;
    s_keys = s_signOutAsked = 0;
    s_editNote = -1;
    s_lastState = -1;
    s_gRow = s_gCol = s_gView = 0;
    s_labelledView = s_labelledLang = -1;
}

void ui__ra_vsync(void)
{
    if (s_open && (s_layout < 0 || current_layout_id != s_layout)) {
        pageClose("left for another screen");
    }
}

/* ------------------------------------------------------------- tests */

int ui__ra_row(int which)
{
    return which >= 0 && which < UI_RA_ROW_COUNT ? s_row[which] : -1;
}

int ui__ra_cell(int slot, int c)
{
    return slot >= 0 && slot < UI_RA_GRID_VIEW && c >= 0 && c < UI_RA_GRID_COLS ? s_cell[slot][c]
                                                                                : -1;
}

void ui__ra_grid_cursor(int *row, int *col, int *view)
{
    *row = s_gRow;
    *col = s_gCol;
    *view = s_gView;
}

const char *ui__ra_user(void)
{
    return s_user;
}

unsigned ui__ra_password_length(void)
{
    return (unsigned)strlen(s_pass);
}

int ui__ra_password_wiped(void)
{
    for (size_t i = 0; i < sizeof(s_pass); i++) {
        if (s_pass[i] != 0) {
            return 0;
        }
    }
    return 1;
}

/* ------------------------------------------------- Options > Achievements
 * The list's items after the pop-ups switch (settings.c's list hooks), k
 * counted from 0: the account row (Cross: this page), then the one list,
 * RetroAchievements' 32 for ICO in the set's order, each with two marks on
 * the row: the game's own (column A, "Game") and the account's (column B,
 * "Account").  The rows are the host's merged ones (ra_host.h
 * ico_ra_host_row: the port's mark and RetroAchievements' of the same id);
 * without a host, or before the host has them, the port's list itself
 * (achievements.h), the account's mark not available.  The texts are the
 * server's with the set loaded, the port's English copy otherwise; drawn and
 * measured with the menus' font as the unlock notice is (popup.c; a
 * character no font of the port has a glyph for draws as '?', logged once:
 * font.c noteMissing). */

static IcoRaHostStatus s_achSt;
static unsigned s_achN;
static int s_achFromHost; /* the rows are the host's (else the port's list) */
static char s_achText[UI_LIST_SLOTS][ICO_RA_HOST_ACH_TITLE_MAX + 8];
static char s_achAccount[ICO_RA_HOST_USER_MAX + 64], s_achAccountFit[ICO_RA_HOST_USER_MAX + 72];
static char s_achCount[32];

/* a title (or the account row's words) cut with an ellipsis where even the
   label's shrink (to 60 %, layout_ext.c) leaves it wider than its box */
static void fitTitle(const char *title, char *out, size_t size)
{
    size_t k = strlen(title);
    snprintf(out, size, "%s", title);
    while (k > 0 && ui_measure_menu_text(RA_ACH_LABEL_SIZE, out) * 0.6f > RA_ACH_LABEL_W) {
        do {
            k--;
        } while (k > 0 && ((unsigned char)title[k] & 0xC0) == 0x80);
        snprintf(out, size, "%.*s\xE2\x80\xA6", (int)k, title);
    }
}

/* row i of the one list: the host's merged row, or the port's own */
static int achRow(unsigned i, IcoRaHostRow *r)
{
    if (s_achFromHost) {
        return s_host.row(i, r);
    }
    memset(r, 0, sizeof(*r));
    if ((int)i >= ico_ach_count()) {
        return 0;
    }
    r->ra_id = ico_ach_ra_id((int)i);
    r->points = ico_ach_points((int)i);
    snprintf(r->title, sizeof(r->title), "%s", ui_str((UiStrId)ico_ach_title_str((int)i)));
    snprintf(r->description, sizeof(r->description), "%s",
             ui_str((UiStrId)ico_ach_desc_str((int)i)));
    r->local_unlocked = ico_ach_state((int)i) == ICO_ACH_UNLOCKED;
    r->local_from_account = r->local_unlocked && ico_ach_from_account((int)i);
    r->ra = ICO_RA_HOST_ROW_NOT_SIGNED_IN;
    return 1;
}

int ui__ach_items(void)
{
    if (s_hostSet) {
        status(&s_achSt);
    } else {
        memset(&s_achSt, 0, sizeof(s_achSt));
        s_achSt.state = ICO_RA_HOST_UNAVAILABLE;
    }
    s_achFromHost = 0;
    s_achN = (unsigned)ico_ach_count();
    if (s_hostSet && s_host.rowCount != NULL && s_host.row != NULL) {
        const unsigned n = s_host.rowCount();
        if (n > 0) {
            s_achFromHost = 1;
            s_achN = n > ICO_RA_HOST_ROWS_MAX ? ICO_RA_HOST_ROWS_MAX : n;
        }
    }
    return 1 + (int)s_achN;
}

/* the account's mark of a row */
static int raMark(IcoRaHostRowRa ra)
{
    return ra == ICO_RA_HOST_ROW_UNLOCKED ? UI_STR_ACH_MARK_ON
           : ra == ICO_RA_HOST_ROW_LOCKED ? UI_STR_ACH_MARK_OFF
                                          : UI_STR_ACH_MARK_NONE;
}

int ui__ach_fill(int k, UiListSlot *out)
{
    if (k < 0 || k >= 1 + (int)s_achN) {
        return 0;
    }
    if (k == 0) {
        const char *t = NULL;
        switch (s_achSt.state) {
        case ICO_RA_HOST_UNAVAILABLE:
            out->labelStr = UI_STR_RA_NOT_AVAILABLE;
            break;
        case ICO_RA_HOST_SIGNING_IN:
            t = ui__settings_fmt(UI_STR_RA_SIGNING_IN, "s", NULL, s_achSt.user, s_achAccount,
                                 sizeof(s_achAccount));
            break;
        case ICO_RA_HOST_SIGNED_IN:
            t = ui__settings_fmt(UI_STR_RA_ACCOUNT, "s", NULL, s_achSt.user, s_achAccount,
                                 sizeof(s_achAccount));
            if (s_achSt.game == ICO_RA_GAME_READY) {
                snprintf(s_achCount, sizeof(s_achCount), "%u / %u", s_achSt.unlocked,
                         s_achSt.total);
                out->colB = s_achCount;
            }
            break;
        default: /* signed out, failed */
            out->labelStr = UI_STR_RA_ACCOUNT_SIGN_IN;
            break;
        }
        if (t != NULL) {
            fitTitle(t, s_achAccountFit, sizeof(s_achAccountFit));
            out->label = s_achAccountFit;
        }
        return 1;
    }
    IcoRaHostRow r;
    if (!achRow((unsigned)(k - 1), &r)) {
        return 1; /* gone since the count: an empty row this tick */
    }
    char *t = s_achText[(k - 1) % UI_LIST_SLOTS];
    fitTitle(r.title, t, sizeof(s_achText[0]));
    out->label = t;
    out->colAStr = r.local_unlocked ? UI_STR_ACH_MARK_ON : UI_STR_ACH_MARK_OFF;
    out->colBStr = raMark(r.ra);
    return 1;
}

/* the header: the game's count of the 32 and, with the set loaded, the
   account's */
static void achHeader(int headerRow)
{
    char a[192];
    unsigned got = 0;
    IcoRaHostRow r;
    for (unsigned i = 0; i < s_achN; i++) {
        got += achRow(i, &r) && r.local_unlocked;
    }
    int n = snprintf(a, sizeof(a), "%s   %s %u / %u", ui_str(UI_STR_SECTION_ACHIEVEMENTS),
                     ui_str(UI_STR_ACH_COL_GAME), got, s_achN);
    if (s_achSt.state == ICO_RA_HOST_SIGNED_IN && s_achSt.game == ICO_RA_GAME_READY && n > 0 &&
        n < (int)sizeof(a)) {
        snprintf(a + n, sizeof(a) - (size_t)n, "   %s %u / %u", ui_str(UI_STR_ACH_COL_ACCOUNT),
                 s_achSt.unlocked, s_achSt.total);
    }
    lt_ext_set_text(headerRow, a);
}

/* " " between two sentences after an ASCII full stop, none after 。 */
static void addSentence(char *buf, size_t size, const char *s)
{
    const size_t n = strlen(buf);
    if (s == NULL || s[0] == '\0' || n + 2 >= size) {
        return;
    }
    snprintf(buf + n, size - n, "%s%s", n > 0 && (unsigned char)buf[n - 1] < 0x80 ? " " : "", s);
}

void ui__ach_decorate(int k, int headerRow, int statusRow)
{
    char a[ICO_RA_HOST_ACH_DESC_MAX + 256], w[512], c[160];
    achHeader(headerRow);
    a[0] = '\0';
    if (k == 0) {
        /* the account row: the sign-in page's line for the state */
        switch (s_achSt.state) {
        case ICO_RA_HOST_UNAVAILABLE:
            snprintf(a, sizeof(a), "%s", ui_str(UI_STR_RA_UNAVAILABLE));
            break;
        case ICO_RA_HOST_SIGNED_IN:
            snprintf(a, sizeof(a), "%s", gameLine(&s_achSt, c, sizeof(c)));
            break;
        case ICO_RA_HOST_FAILED:
            snprintf(a, sizeof(a), "%s",
                     s_achSt.message[0] != '\0' ? ui__settings_fmt(UI_STR_RA_FAILED, "s", NULL,
                                                                   s_achSt.message, c, sizeof(c))
                                                : ui_str(UI_STR_RA_FAILED_PLAIN));
            break;
        case ICO_RA_HOST_SIGNED_OUT:
            snprintf(a, sizeof(a), "%s", ui_str(UI_STR_RA_SIGN_IN_NOTE));
            break;
        default:
            break;
        }
    } else if (k >= 1 && k <= (int)s_achN) {
        /* a row: what stops it first (never cut), then its description and
           points */
        IcoRaHostRow r;
        if (achRow((unsigned)(k - 1), &r)) {
            const int v[1] = {(int)r.points};
            if (!ico_ach_on_disc(k - 1)) {
                addSentence(a, sizeof(a), ui_str(UI_STR_ACH_NOT_ON_DISC));
            }
            if (r.ra == ICO_RA_HOST_ROW_NOT_CHECKED && s_achSt.game == ICO_RA_GAME_READY) {
                addSentence(a, sizeof(a), ui_str(UI_STR_RA_ACH_NOT_CHECKED_NOTE));
            }
            if (r.local_from_account) {
                addSentence(a, sizeof(a), ui_str(UI_STR_ACH_FROM_ACCOUNT));
            }
            addSentence(a, sizeof(a), r.description);
            const size_t n = strlen(a);
            snprintf(a + n, sizeof(a) - n, "%s%s", n > 0 ? "   " : "",
                     ui__settings_fmt(UI_STR_RA_ACH_POINTS, "d", v, NULL, c, sizeof(c)));
        }
    }
    ui__settings_wrap_text(a, UI__NOTE_SIZE, RA_ACH_STATUS_W, w, sizeof(w));
    /* at most RA_ACH_STATUS_LINES lines under the list (the notes' two):
       a longer text (the server's) is cut at the last one's end with an
       ellipsis */
    char *at = w;
    for (int line = 1; at != NULL && line < RA_ACH_STATUS_LINES; line++) {
        at = strchr(at, '\n');
        at = at != NULL ? at + 1 : NULL;
    }
    at = at != NULL ? strchr(at, '\n') : NULL;
    if (at != NULL && at + 4 <= w + sizeof(w)) {
        memcpy(at, "\xE2\x80\xA6", 4);
    }
    lt_ext_set_text(statusRow, w);
}

int ui__ach_open(int k, int cursorRow)
{
    if (k != 0) {
        return -1;
    }
    POSITIVE_SE();
    s_achRow = cursorRow;
    fprintf(stderr, "settings: RetroAchievements: the account row opens the sign-in page\n");
    return s_layout;
}

int ui__ra_ach_back(void)
{
    const int back = s_achBack;
    s_achBack = 0;
    return back;
}
