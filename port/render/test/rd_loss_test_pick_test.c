/* rd_loss_test_pick_test.c: which start-up check copy a device loss names
 * (port/render/rd_loss_test_pick.c), pure.
 *
 *   wait      the copy whose replay is the submission whose wait failed,
 *             before one that is the first open submission
 *   open      the first open submission's copy when the wait's is none
 *   newest    the backend names no submission (issue 179's v0.11.16 start:
 *             "the backend names no submission"): the newest stamped copy,
 *             a guess; an unstamped copy (its replay never began) is never
 *             the guess
 *   other     the backend names a replay that is no copy's (a game frame's):
 *             none
 *   empty     no copy: none
 * CPU only. */
#include <stdio.h>

#include "rd_loss_test.h"

static int s_fail;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "rd_loss_test_pick_test: %s:%d: %s\n", __FILE__, __LINE__, #c);        \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

int main(void)
{
    const uint32_t r[3] = {27, 28, 29};
    int how = -1;
    CHECK(rd_loss_test_choose(r, 3, 28, 29, &how) == 1 && how == RD_LOSS_TEST_HOW_WAIT);
    CHECK(rd_loss_test_choose(r, 3, 31, 27, &how) == 0 && how == RD_LOSS_TEST_HOW_OPEN);
    CHECK(rd_loss_test_choose(r, 3, 0, 0, &how) == 2 && how == RD_LOSS_TEST_HOW_NEWEST);
    const uint32_t u[3] = {28, 0, 27};
    CHECK(rd_loss_test_choose(u, 3, 0, 0, &how) == 0 && how == RD_LOSS_TEST_HOW_NEWEST);
    CHECK(rd_loss_test_choose(r, 3, 140, 141, &how) == -1 && how == RD_LOSS_TEST_HOW_NONE);
    CHECK(rd_loss_test_choose(r, 3, 0, 141, &how) == -1 && how == RD_LOSS_TEST_HOW_NONE);
    CHECK(rd_loss_test_choose(r, 0, 0, 0, &how) == -1 && how == RD_LOSS_TEST_HOW_NONE);
    const uint32_t z[2] = {0, 0};
    CHECK(rd_loss_test_choose(z, 2, 0, 0, &how) == -1 && how == RD_LOSS_TEST_HOW_NONE);
    if (s_fail) {
        fprintf(stderr, "rd_loss_test_pick_test: %d failed\n", s_fail);
        return 1;
    }
    printf("rd_loss_test_pick_test: all passed (wait, open, newest, other, empty)\n");
    return 0;
}
