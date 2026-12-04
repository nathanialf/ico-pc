/* rd_present_fold_test.c: the present fold's self-test (rd_present_fold.h).
 * Not built yet: it refuses, so the fold is never taken. */
#include <stdio.h>

#include "rd_present_fold.h"

bool rd__present_fold_selftest(const RdFoldTestIn *in, bool sabotage, char *out, size_t size)
{
    (void)in;
    (void)sabotage;
    snprintf(out, size, "the self-test is not built");
    return false;
}
