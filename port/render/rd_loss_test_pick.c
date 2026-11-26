/* rd_loss_test_pick.c: which start-up check copy a loss names (rd_loss_test.h;
 * pure: rd_loss_test_pick_test). */
#include "rd_loss_test.h"

int rd_loss_test_choose(const uint32_t *replays, int n, uint32_t waitReplay, uint32_t openReplay,
                        int *how)
{
    int newest = -1;
    *how = RD_LOSS_TEST_HOW_NONE;
    for (int pass = 0; pass < 2; pass++) {
        const uint32_t want = pass == 0 ? waitReplay : openReplay;
        for (int i = 0; want != 0u && i < n; i++) {
            if (replays[i] == want) {
                *how = pass == 0 ? RD_LOSS_TEST_HOW_WAIT : RD_LOSS_TEST_HOW_OPEN;
                return i;
            }
        }
    }
    for (int i = 0; i < n; i++) {
        if (replays[i] != 0u && (newest < 0 || replays[i] > replays[newest])) {
            newest = i;
        }
    }
    /* the backend names a submission that is none of the copies': not
       theirs (a game frame's, a capture's); naming none, the newest copy is
       the guess */
    if (newest >= 0 && waitReplay == 0u && openReplay == 0u) {
        *how = RD_LOSS_TEST_HOW_NEWEST;
        return newest;
    }
    return -1;
}
