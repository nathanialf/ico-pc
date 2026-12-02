/* rd_bench_skip.c: the rc bench's actions not drawn at the walk
 * (rd_bench_skip.h says what and why). */
#include "rd_bench_skip.h"

#include <stddef.h>

#include "rd_internal.h"

static struct {
    const uint8_t *bits[RD_LIST_COUNT];
    uint32_t n[RD_LIST_COUNT];
    bool any;
    uint64_t taken;
} s_skip;

void rd__bench_skip_set(int l, const uint8_t *bits, uint32_t count)
{
    if (l < 0 || l >= RD_LIST_COUNT) {
        return;
    }
    s_skip.bits[l] = bits;
    s_skip.n[l] = bits ? count : 0u;
    s_skip.any = false;
    for (int k = 0; k < RD_LIST_COUNT; k++) {
        s_skip.any = s_skip.any || s_skip.bits[k] != NULL;
    }
}

void rd__bench_skip_clear(void)
{
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        s_skip.bits[l] = NULL;
        s_skip.n[l] = 0;
    }
    s_skip.any = false;
    s_skip.taken = 0;
}

bool rd__bench_skip(int l, uint32_t i)
{
    if (!s_skip.any || l < 0 || l >= RD_LIST_COUNT || i >= s_skip.n[l] || !s_skip.bits[l] ||
        !s_skip.bits[l][i]) {
        return false;
    }
    s_skip.taken++;
    return true;
}

uint64_t rd__bench_skip_taken(void)
{
    return s_skip.taken;
}
