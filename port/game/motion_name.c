/*
 * port/game/motion_name.c
 *
 * A motion's name for the screen and the log (motion_name.h).
 */
#include "motion_name.h"

/* a two-byte EUC-JP sign's ASCII form, 0 when it has none */
static char ascii_of(unsigned char a, unsigned char b)
{
    /* row 1's signs with a full-width form of an ASCII one */
    static const struct {
        unsigned char b;
        char c;
    } kRow1[] = {
        {0xA1, ' '}, {0xA4, ','}, {0xA5, '.'}, {0xA7, ':'}, {0xA8, ';'}, {0xA9, '?'},
        {0xAA, '!'}, {0xB0, '^'}, {0xB2, '_'}, {0xBF, '/'}, {0xC1, '~'}, {0xC3, '|'},
        {0xCA, '('}, {0xCB, ')'}, {0xCE, '['}, {0xCF, ']'}, {0xD0, '{'}, {0xD1, '}'},
        {0xDC, '+'}, {0xDD, '-'}, {0xE1, '='}, {0xE3, '<'}, {0xE4, '>'}, {0xF0, '$'},
        {0xF3, '%'}, {0xF4, '#'}, {0xF5, '&'}, {0xF6, '*'}, {0xF7, '@'},
    };

    if (a == 0xA3) { /* row 3: the digits and the letters, at their ASCII places */
        const char c = (char)(b & 0x7F);
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ? c : 0;
    }
    if (a == 0xA1) {
        for (size_t i = 0; i < sizeof kRow1 / sizeof kRow1[0]; i++) {
            if (kRow1[i].b == b) {
                return kRow1[i].c;
            }
        }
    }
    return 0;
}

size_t motion_name_ascii(char *out, size_t cap, const char *name)
{
    const unsigned char *s = (const unsigned char *)name;
    size_t n = 0;
    int gap = 0;

    if (cap == 0) {
        return 0;
    }
    while (*s != '\0') {
        char c = 0;

        if (*s >= 0x20 && *s < 0x7F) {
            c = (char)*s++;
        } else if (*s >= 0xA1 && s[1] >= 0xA1) {
            c = ascii_of(s[0], s[1]);
            s += 2;
        } else {
            s++;
        }
        if (c == 0) {
            gap = 1;
            continue;
        }
        if (gap && n > 0 && out[n - 1] != ' ' && c != ' ' && n + 1 < cap) {
            out[n++] = ' ';
        }
        gap = 0;
        if (n + 1 >= cap) {
            break;
        }
        out[n++] = c;
    }
    out[n] = '\0';
    return n;
}
