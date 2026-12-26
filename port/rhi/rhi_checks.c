/* rhi_checks.c: whether the renderer's start-up checks are drawing
 * (rhi_checks.h). */
#include "rhi_checks.h"

static uint32_t s_state;

void rhi_checks_begin(void)
{
    (void)__atomic_or_fetch(&s_state, 1u, __ATOMIC_ACQ_REL);
}

void rhi_checks_end(void)
{
    const uint32_t at = __atomic_load_n(&s_state, __ATOMIC_ACQUIRE);
    if (at & 1u) {
        __atomic_store_n(&s_state, at + 1u, __ATOMIC_RELEASE);
    }
}

uint32_t rhi_checks_state(void)
{
    return __atomic_load_n(&s_state, __ATOMIC_ACQUIRE);
}
