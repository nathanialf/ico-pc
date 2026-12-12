/*
 * port/render/test/rd_layers_tag_test.c
 *
 * The replay tool's --layers word (tools/rd_layers_tag.h): the list and the
 * command that drew each draw, and the command's index in its list.
 *   round trip  every list 0 .. 12 and ordinals 0, 1, a frame's worth and
 *               the largest the word holds give back their list and, with
 *               the frame's list counts, the index the walk numbered;
 *   lamps       the lamps frame's list counts (list 0 of 398 commands, list
 *               1 of 119, list 2 of 477, list 3 of 76: the --list output of
 *               the lamps bench frame) put ordinal 27 at 0:27 (its first
 *               tree card), 398 + 16 at 1:16, 517 + 32 at 2:32 (the sky)
 *               and 517 + 477 + 15 at 3:15 (the first shadow strip);
 *   end         an ordinal at a list's count (a run flushed at its end)
 *               gives the count, which the print shows as "L:end";
 *   none        a list below 0 or past 15, an ordinal past the bits: -1,
 *               and -1 gives no list and no command;
 *   keep        a replay that starts at list 11 (rd__first_list's keep)
 *               counts from list 11: ordinal 3 in list 12 after 5 commands
 *               of list 11 is 12:-1 (before its base) and 7 is 12:2; a
 *               list before the first is refused.
 */
#include <stdio.h>
#include "rd_layers_tag.h"

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);               \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

int main(void)
{
    /* round trip */
    static const uint32_t ords[] = {0u, 1u, 1587u, RD_LAYERS_TAG_ORD_MAX};
    uint32_t counts[13];
    for (int l = 0; l < 13; l++) {
        counts[l] = 0u;
    }
    for (int l = 0; l < 13; l++) {
        for (unsigned k = 0; k < sizeof(ords) / sizeof(ords[0]); k++) {
            const int32_t t = rd_layers_tag(l, ords[k]);
            CHECK(t >= 0);
            CHECK(rd_layers_tag_list(t) == l);
            /* every list before l empty: the index is the ordinal */
            CHECK(rd_layers_tag_cmd(t, counts, 13, 0) == (int64_t)ords[k]);
        }
    }
    /* lamps */
    uint32_t lamps[13] = {398u, 119u, 477u, 76u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
    CHECK(rd_layers_tag_cmd(rd_layers_tag(0, 27u), lamps, 13, 0) == 27);
    CHECK(rd_layers_tag_cmd(rd_layers_tag(1, 398u + 16u), lamps, 13, 0) == 16);
    CHECK(rd_layers_tag_cmd(rd_layers_tag(2, 517u + 32u), lamps, 13, 0) == 32);
    CHECK(rd_layers_tag_cmd(rd_layers_tag(3, 517u + 477u + 15u), lamps, 13, 0) == 15);
    /* end */
    CHECK(rd_layers_tag_cmd(rd_layers_tag(1, 398u + 119u), lamps, 13, 0) == 119);
    /* none */
    CHECK(rd_layers_tag(-1, 5u) == -1);
    CHECK(rd_layers_tag(16, 5u) == -1);
    CHECK(rd_layers_tag(0, RD_LAYERS_TAG_ORD_MAX + 1u) == -1);
    CHECK(rd_layers_tag_list(-1) == -1);
    CHECK(rd_layers_tag_cmd(-1, lamps, 13, 0) == -1);
    CHECK(rd_layers_tag_cmd(rd_layers_tag(14, 5u), lamps, 13, 0) == -1);
    /* keep */
    uint32_t keep[13] = {0};
    keep[11] = 5u;
    keep[12] = 9u;
    CHECK(rd_layers_tag_cmd(rd_layers_tag(12, 3u), keep, 13, 11) == -1);
    CHECK(rd_layers_tag_cmd(rd_layers_tag(12, 7u), keep, 13, 11) == 2);
    CHECK(rd_layers_tag_cmd(rd_layers_tag(11, 4u), keep, 13, 11) == 4);
    CHECK(rd_layers_tag_cmd(rd_layers_tag(10, 4u), keep, 13, 11) == -1);
    if (failures) {
        fprintf(stderr, "rd_layers_tag_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_layers_tag_test: ok\n");
    return 0;
}
