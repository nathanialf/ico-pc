/*
 * port/ui/settings_dumps.c: see settings_dumps.h.
 */
#include "settings_dumps.h"

#include <stdio.h>
#include <string.h>

#include "font.h" /* ui_utf8_next */
#include "layout_ext.h"
#include "menu_font.h"
#include "popup.h"
#include "settings.h"
#include "settings_backup.h"  /* ui__settings_fmt */
#include "settings_newgame.h" /* UI__NOTE_SIZE */
#include "settings_wrap.h"
#include "strings.h"

#define PATH_BYTES 1024
#define TEXT_BYTES 2048
/* a layout row keeps this many bytes of its text with the NUL (layout_ext.c
   TEXT_MAX) */
#define NOTE_BYTES 256
#define NOTE_WIDTH 580.0f
/* the smallest the note is set for a long path */
#define NOTE_MIN_SIZE 14.0f
/* the longest body with a folder's path (the path is shortened to it), under
   UI_POPUP_TEXT with room for the breaks the popup puts in itself */
#define BODY_BYTES 376

static char s_path[PATH_BYTES];
static int s_hidden;
static unsigned s_version; /* a new path or flag: the note is written again */

void ui_settings_set_dumps_folder(const char *path, int hidden)
{
    snprintf(s_path, sizeof(s_path), "%s", path != NULL ? path : "");
    s_hidden = s_path[0] != '\0' && hidden;
    s_version++;
}

static const char *folder(void)
{
    return s_path[0] != '\0' ? s_path : "dumps";
}

static int isSep(char c)
{
    return c == '/' || c == '\\';
}

/* path as lines of at most width x units at size: broken after a separator,
   or inside a name that is wider than the line by itself */
static void pathLines(const char *path, float size, float width, char *out, size_t outSize)
{
    size_t n = 0, lineStart = 0, afterSep = 0;
    for (const char *p = path; *p != '\0';) {
        const char *next = p;
        (void)ui_utf8_next(&next);
        const size_t len = (size_t)(next - p);
        if (n + len + 2 > outSize) {
            break;
        }
        memcpy(out + n, p, len);
        out[n + len] = '\0';
        if (n > lineStart && ui_measure_menu_text(size, out + lineStart) > width) {
            const size_t at = afterSep > lineStart ? afterSep : n;
            memmove(out + at + 1, out + at, n + len - at + 1);
            out[at] = '\n';
            n++;
            lineStart = at + 1;
        }
        n += len;
        if (isSep(*p)) {
            afterSep = n;
        }
        p = next;
    }
    out[n] = '\0';
}

/* the table's words with the path (and the ChromeOS sentence) as lines into
   out; 0 when they are longer than its size */
static int build(UiStrId id, const char *path, int hint, float size, float width, char *out,
                 size_t outSize)
{
    char lines[PATH_BYTES + 256], text[TEXT_BYTES], wrapped[TEXT_BYTES];
    pathLines(path, size, width, lines, sizeof(lines));
    ui__settings_fmt((int)id, "s", NULL, lines, text, sizeof(text));
    if (hint) {
        const size_t n = strlen(text);
        snprintf(text + n, sizeof(text) - n, "\n%s", ui_str(UI_STR_REPORT_PICTURE_HIDDEN));
    }
    ui__settings_wrap_text(text, size, width, wrapped, sizeof(wrapped));
    if (strlen(wrapped) >= outSize) {
        return 0;
    }
    snprintf(out, outSize, "%s", wrapped);
    return 1;
}

/* a path too long for its text: the next shorter end of it, from a
   separator on; NULL when there is none */
static const char *shorter(const char *path)
{
    for (const char *p = path + 1; path[0] != '\0' && *p != '\0'; p++) {
        if (isSep(*p)) {
            return p;
        }
    }
    return NULL;
}

/* p as shown: whole, or its end after three dots */
static const char *shownPath(const char *p, char *buf, size_t size)
{
    snprintf(buf, size, "%s%s", p == folder() ? "" : "\xE2\x80\xA6", p);
    return buf;
}

static void popupBody(UiStrId id, char out[UI_POPUP_TEXT])
{
    char shown[PATH_BYTES + 4];
    out[0] = '\0';
    for (const char *p = folder(); p != NULL; p = shorter(p)) {
        for (int hint = s_hidden; hint >= 0; hint--) {
            if (build(id, shownPath(p, shown, sizeof(shown)), hint, UI_POPUP_BODY_SIZE,
                      UI_POPUP_BODY_WIDTH, out, BODY_BYTES)) {
                return;
            }
        }
    }
}

void ui__dumps_armed(void)
{
    char body[UI_POPUP_TEXT];
    popupBody(UI_STR_REPORT_PICTURE_ARMED_BODY, body);
    ui_popup_push(ui_str(UI_STR_REPORT_PICTURE_ARMED), body);
}

void ui_settings_dumps_saved(void)
{
    char body[UI_POPUP_TEXT];
    const char *title = ui_str(UI_STR_REPORT_PICTURE_SAVED);
    if (ui_popup_has_title(title)) {
        return;
    }
    popupBody(UI_STR_REPORT_PICTURE_SAVED_BODY, body);
    (void)ui_popup_push_held(title, body, UI_DUMPS_SAVED_SECONDS);
}

const char *ui__dumps_note_text(char *out, size_t size)
{
    char text[TEXT_BYTES];
    if (size == 0) {
        return out;
    }
    out[0] = '\0';
    if (build(UI_STR_REPORT_PICTURE_NOTE, folder(), 0, UI__NOTE_SIZE, NOTE_WIDTH, text,
              sizeof(text))) {
        snprintf(out, size, "%s", text);
    }
    return out;
}

/* the note at size in row, whose place is the highest it can have: whether
   its last line stands where a note's may */
static int noteFits(int row, const char *text, float size)
{
    float bottom = 0.0f;
    lt_ext_set_text(row, text);
    lt_ext_set_size(row, size);
    (void)lt_ext_row_text_lines(row, NULL, &bottom);
    return bottom <= (float)LT_EXT_SCREEN_BOTTOM - 3.0f;
}

static void writeNote(int row)
{
    char shown[PATH_BYTES + 4], text[NOTE_BYTES];
    for (const char *p = folder(); p != NULL; p = shorter(p)) {
        for (int hint = s_hidden; hint >= 0; hint--) {
            for (float size = UI__NOTE_SIZE; size >= NOTE_MIN_SIZE; size -= 1.0f) {
                if (build(UI_STR_REPORT_PICTURE_NOTE, shownPath(p, shown, sizeof(shown)), hint,
                          size, NOTE_WIDTH, text, sizeof(text)) &&
                    noteFits(row, text, size)) {
                    return;
                }
            }
        }
    }
}

void ui__dumps_note(int row)
{
    static char s_written[NOTE_BYTES];
    static unsigned s_writtenVersion;
    static int s_writtenLang = -1;
    LtProperty *p = lt_ext_prop(row);
    if (s_writtenLang == (int)ui_get_language() && s_writtenVersion == s_version &&
        strcmp(lt_ext_row_text(row), s_written) == 0) {
        return;
    }
    /* measured right under the box of Back in the window's last slot (Main
       fills the window), the highest settings.c noteRoom puts a note */
    const int y = p->dispY;
    p->dispY = UI_SETTINGS_WIN_Y0 + UI_SETTINGS_WIN_PITCH * (UI_SETTINGS_WIN_SLOTS - 1) +
               UI_SETTINGS_ROW_H / 2;
    writeNote(row);
    p->dispY = y;
    snprintf(s_written, sizeof(s_written), "%s", lt_ext_row_text(row));
    s_writtenVersion = s_version;
    s_writtenLang = (int)ui_get_language();
}
