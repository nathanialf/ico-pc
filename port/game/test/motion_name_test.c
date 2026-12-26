/*
 * port/game/test/motion_name_test.c
 *
 * motion_name.c over names as the game's table holds them (EUC-JP signs
 * among ASCII) and over bytes that are nothing: the answer is ASCII alone,
 * so the lettering draws it whole.  CPU only.
 */
#include <stdio.h>
#include <string.h>

#include "motion_name.h"

static int failures;

static void is(const char *name, const char *want)
{
    char got[64];
    const size_t n = motion_name_ascii(got, sizeof got, name);

    if (strcmp(got, want) != 0 || n != strlen(want)) {
        printf("FAIL: \"%s\" (%zu), not \"%s\"\n", got, n, want);
        failures++;
    }
}

int main(void)
{
    char small[5];

    is("GIRL RUN\xA1\xCA"
       "CA YORO)",
       "GIRL RUN(CA YORO)");
    is("BOY ATTACK\xA3\xB1", "BOY ATTACK1");
    is("BOY FALL\xA1\xA1"
       "A",
       "BOY FALL A");
    is("BOY  WALK (A)", "BOY  WALK (A)");
    is("\xA3\xC1\xA3\xE2\xA1\xDD\xA1\xA5", "Ab-.");
    is("", "");
    /* kana, a lone high byte, a control: one space between words, none at an end */
    is("RUN\xA4\xAB\xA4\xAA"
       "2",
       "RUN 2");
    is("RUN \xA4\xAB 2", "RUN  2");
    is("\xA4\xAB"
       "RUN\xA4",
       "RUN");
    is("A\xFF\x01"
       "B",
       "A B");
    if (motion_name_ascii(small, sizeof small, "ABCDEFG") != 4 || strcmp(small, "ABCD") != 0 ||
        motion_name_ascii(small, 0, "A") != 0) {
        printf("FAIL: a small buffer: \"%s\"\n", small);
        failures++;
    }
    printf("motion_name_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
