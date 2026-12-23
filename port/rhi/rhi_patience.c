/* rhi_patience.c: how long an OpenGL driver's call may take (rhi_patience.h). */
#include "rhi_patience.h"

#include <stdbool.h>

static uint64_t s_longest;

uint64_t rhi_patience_rule(uint64_t hangNs, uint64_t longestNs)
{
    if (hangNs == 0) {
        return 0;
    }
    const uint64_t least = hangNs * RHI_PATIENCE_LIMITS;
    const uint64_t most = least > RHI_PATIENCE_MOST_NS ? least : RHI_PATIENCE_MOST_NS;
    if (longestNs > most / RHI_PATIENCE_LIMITS) {
        return most;
    }
    const uint64_t paced = longestNs * RHI_PATIENCE_LIMITS;
    return paced > least ? paced : least;
}

uint64_t rhi_patience_longest(void)
{
    return __atomic_load_n(&s_longest, __ATOMIC_ACQUIRE);
}

uint64_t rhi_patience_ns(uint64_t hangNs)
{
    return rhi_patience_rule(hangNs, rhi_patience_longest());
}

void rhi_patience_note(uint64_t ns)
{
    uint64_t was = rhi_patience_longest();
    while (ns > was && !__atomic_compare_exchange_n(&s_longest, &was, ns, false, __ATOMIC_ACQ_REL,
                                                    __ATOMIC_ACQUIRE)) {}
}

void rhi_patience_reset(void)
{
    __atomic_store_n(&s_longest, 0u, __ATOMIC_RELEASE);
}
