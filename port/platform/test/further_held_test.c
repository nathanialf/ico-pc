/*
 * port/platform/test/further_held_test.c: the 10 s line that names the rule
 * play was held by under the rate its times allow (further_held.h).
 */
#include "../further_held.h"

#include <stdio.h>
#include <string.h>

static int g_fail;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            g_fail++;                                                                              \
        }                                                                                          \
    } while (0)

int main(void)
{
    FurtherHeld f = {0};
    char t[640], s[32];

    /* nothing stepped: no line */
    CHECK(further_held_text(&f, 30.0, 48.5, t, sizeof t) == 0 && t[0] == '\0');
    /* a block held at one picture a game frame */
    for (unsigned i = 0; i < 600; i++) {
        if (i % 2 != 0) {
            further_held_note(&f, i < 590 ? FURTHER_ALLOWANCE : FURTHER_STEP, 10000000ull);
        }
        further_held_step(&f, 16666667ull, true);
    }
    CHECK(further_held_text(&f, 30.0, 48.5, t, sizeof t) == strlen(t));
    CHECK(strcmp(t, "held under the times: 30.0 a second shown where the times allow 48.5 (18.5 "
                    "under) over 10.0 s; the present allowance was dropped for 10.0 s of it; "
                    "steps with no picture: 295 by the present allowance (2.95 s left in them), 5 "
                    "by the step rule (0.05 s), 0 with the picture before not done by the step's "
                    "end (0.00 s), 0 by the slow present's guard (0.00 s); most by the present "
                    "allowance") == 0);
    /* the allowance dropped but the rate reached: said; no times: said */
    CHECK(further_held_text(&f, 48.0, 48.5, t, sizeof t) != 0);
    CHECK(further_held_text(&f, 30.0, 0.0, t, sizeof t) != 0 &&
          strstr(t, "30.0 a second shown, the pictures not timed over 10.0 s") != NULL);
    CHECK(further_held_text(&f, 30.0, 48.5, s, sizeof s) == 0 && s[0] == '\0');
    /* the allowance never dropped: only a block under 0.9 of the rate */
    memset(&f, 0, sizeof f);
    further_held_note(&f, FURTHER_NOT_IDLE, 1);
    further_held_note(&f, FURTHER_RULES, 1);
    further_held_step(&f, 16666667ull, false);
    CHECK(further_held_text(&f, 45.0, 48.5, t, sizeof t) == 0);
    CHECK(further_held_text(&f, 40.0, 48.5, t, sizeof t) != 0 &&
          strstr(t, "dropped for 0.0 s") != NULL &&
          strstr(t, "most by the picture before not done by the step's end") != NULL);
    memset(&f, 0, sizeof f);
    further_held_step(&f, 16666667ull, false);
    CHECK(further_held_text(&f, 40.0, 48.5, t, sizeof t) != 0 &&
          strstr(t, "most by none of them") != NULL);
    printf("further_held_test: %d failures\n", g_fail);
    return g_fail != 0;
}
