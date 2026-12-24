/*
 * port/input/test/press_count_test.c
 *
 * The presses that arrived against the game's reads (press_count.h): a
 * controller's button let go with no read between is one the game did not
 * see, one held over a read is not; a key's the same, said as kept; two
 * pads' same button apart; a press with no release seen begun again; the
 * longest wait; the counters' difference in the block; nothing for a block
 * without a press, though the one before had some; more held than there is
 * room for.
 */
#include "press_count.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

int main(void)
{
    static IcoPressCount c;
    char t[400];

    CHECK(ico_press_count_block(&c, 100, 7, t, sizeof t) == 0);
    /* a tap inside one pump: down and up at the same count of reads */
    ico_press_count_event(&c, 1, 3, 1, 1, 100, 34.4);
    ico_press_count_event(&c, 1, 4, 1, 1, 100, 1.0); /* another pad's, held */
    ico_press_count_event(&c, 1, 3, 1, 0, 100, -1.0);
    CHECK(c.missed[1] == 1);
    ico_press_count_event(&c, 1, 4, 1, 0, 101, -1.0);
    CHECK(c.missed[1] == 1);
    /* keys: one tapped, one held over a read, a release never pressed */
    ico_press_count_event(&c, 0, 0, 30, 1, 101, 2.0);
    ico_press_count_event(&c, 0, 0, 30, 0, 101, -1.0);
    ico_press_count_event(&c, 0, 0, 31, 1, 101, 2.0);
    ico_press_count_event(&c, 0, 0, 31, 0, 105, -1.0);
    ico_press_count_event(&c, 0, 0, 99, 0, 105, -1.0);
    /* a press whose release was lost, pressed again */
    ico_press_count_event(&c, 0, 0, 40, 1, 105, 2.0);
    ico_press_count_event(&c, 0, 0, 40, 1, 110, 2.0);
    ico_press_count_event(&c, 0, 0, 40, 0, 110, -1.0);
    CHECK(c.missed[0] == 2);
    CHECK(ico_press_count_block(&c, 312, 10, t, sizeof t) == (int)strlen(t));
    if (strcmp(t,
               "6 presses arrived (keyboard 4, controllers 2), 3 buttons went down in the game's "
               "212 reads of the pad; let go before a read: 1 on a controller (the game did not "
               "see it), 2 keys (kept for the next read); longest from the press to the program "
               "34 ms") != 0) {
        printf("FAIL got: %s\n", t);
        failures++;
    }
    CHECK(ico_press_count_block(&c, 400, 12, t, sizeof t) == 0);
    /* held over the block's end, judged in the next */
    ico_press_count_event(&c, 1, 3, 2, 1, 400, 0.0);
    CHECK(ico_press_count_block(&c, 400, 12, t, sizeof t) > 0 && strstr(t, "0 on a controller,"));
    ico_press_count_event(&c, 1, 3, 2, 0, 400, 0.0);
    CHECK(c.missed[1] == 1);
    /* past the room: counted, not judged, nothing written over */
    for (unsigned k = 1; k <= ICO_PRESS_OPEN + 5u; k++) {
        ico_press_count_event(&c, 0, 0, k, 1, 500, 0.0);
    }
    for (unsigned k = 1; k <= ICO_PRESS_OPEN + 5u; k++) {
        ico_press_count_event(&c, 0, 0, k, 0, 500, 0.0);
    }
    CHECK(c.arrived[0] == ICO_PRESS_OPEN + 5u && c.missed[0] == ICO_PRESS_OPEN);
    printf("press_count_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
