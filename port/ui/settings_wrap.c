/*
 * port/ui/settings_wrap.c
 *
 * A menu note's lines (settings_wrap.h), moved out of settings.c unchanged.
 */
#include "settings_wrap.h"

#include <stdint.h>
#include <string.h>

#include "font.h"      /* ui_utf8_next */
#include "menu_font.h" /* ui_measure_menu_text */
#include "strings.h"   /* ui_break_before, ui_hangul_char */

/* Breaks text into lines of at most width x units at size (a note): at a
   space, or for the Japanese text between two characters where a line may
   break (strings.h ui_break_before), a line break put in there; a Korean
   word alone wider than the line between two of its Hangul characters
   (strings.h ui_hangul_char), the Korean text breaking at its spaces
   otherwise.  A line break the text has already starts a new line. */
void ui__settings_wrap_text(const char *text, float size, float width, char *out, unsigned outSize)
{
    unsigned n = 0, lineStart = 0, lastSpace = 0, lastBreak = 0, lastInWord = 0;
    uint32_t prev = 0;
    for (const char *p = text; *p;) {
        /* a whole UTF-8 sequence at a time: the line is measured only on a
           character's end (a cut "'" measured as U+FFFD) */
        const char *next = p;
        const uint32_t cp = ui_utf8_next(&next);
        const unsigned len = (unsigned)(next - p);
        if (n + len + 1 > outSize) {
            break;
        }
        if (n > lineStart && ui_break_before(prev, cp)) {
            lastBreak = n;
        }
        if (n > lineStart && ui_hangul_char(prev) && ui_hangul_char(cp)) {
            lastInWord = n;
        }
        memcpy(out + n, p, len);
        out[n + len] = '\0';
        if (*p == ' ') {
            lastSpace = n;
        }
        n += len;
        p = next;
        prev = cp;
        if (cp == '\n') {
            lineStart = n; /* a break of the text's own: the next line starts here */
            continue;
        }
        if ((lastSpace > lineStart || lastBreak > lineStart || lastInWord > lineStart) &&
            ui_measure_menu_text(size, out + lineStart) > width) {
            if (lastSpace > lineStart && lastSpace >= lastBreak) {
                out[lastSpace] = '\n';
                lineStart = lastSpace + 1;
            } else if (n + 2 <= outSize) {
                /* the Japanese break, else inside the Korean word */
                const unsigned at = lastBreak > lineStart ? lastBreak : lastInWord;
                memmove(out + at + 1, out + at, n - at + 1);
                out[at] = '\n';
                n++;
                lineStart = at + 1;
            }
        }
    }
    out[n] = '\0';
}
