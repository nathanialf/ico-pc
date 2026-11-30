/* vk_drv_time.c: the driver's recording time (vk_drv_time.h; docs/port/
 * RHI.md "The driver's recording time"). */
#include "vk_internal.h"
#include "vk_drv_time.h"
#include "rhi_vk.h"
#include "../rhi_bind_cache.h" /* rhi_drv_time_held: the cut watch bisect's hold */

uint32_t g_vkrDrvTimed;

/* the token of the timed slot's thread: g_vkrDrvTimed holds the same while
 * the slot is timed, so a call on any other thread finds its own differ */
static uint32_t s_token;
static _Thread_local uint32_t t_token;
/* the tests' mutation (vkr_test_drv_drop): calls of this kind not counted
 * (RHI_DRV_KINDS: none) */
static uint32_t s_drop = RHI_DRV_KINDS;

bool vkr_drv_mine(void)
{
    const uint32_t on = __atomic_load_n(&g_vkrDrvTimed, __ATOMIC_RELAXED);
    return on != 0u && t_token == on;
}

void vkr_drv_add(uint32_t kind, uint64_t t0)
{
    const uint64_t t1 = vkr_now_ns();
    if (kind >= RHI_DRV_KINDS || kind == s_drop) {
        return;
    }
    g_vkr.stats.driverNs[kind] += t1 > t0 ? t1 - t0 : 0u;
    g_vkr.stats.driverCalls[kind]++;
}

void vkr_drv_frame(uint64_t frameIndex)
{
    g_vkr.stats.driverFramesSeen++;
    if (frameIndex % VKR_DRV_EVERY != 1u % VKR_DRV_EVERY || rhi_drv_time_held()) {
        __atomic_store_n(&g_vkrDrvTimed, 0u, __ATOMIC_RELAXED);
        return;
    }
    if (++s_token == 0u) {
        s_token = 1u;
    }
    t_token = s_token;
    /* the timer's own cost a call: a timed call's two reads (the one before
     * it and the one after) cost about what two reads back to back do */
    uint64_t sum = 0;
    for (uint32_t i = 0; i < VKR_DRV_TIMER_SPANS; i++) {
        const uint64_t a = vkr_now_ns();
        const uint64_t b = vkr_now_ns();
        sum += b > a ? b - a : 0u;
    }
    g_vkr.stats.driverTimerNs += sum;
    g_vkr.stats.driverTimerSpans += VKR_DRV_TIMER_SPANS;
    g_vkr.stats.driverFrames++;
    __atomic_store_n(&g_vkrDrvTimed, s_token, __ATOMIC_RELAXED);
}

void vkr_drv_reset(void)
{
    __atomic_store_n(&g_vkrDrvTimed, 0u, __ATOMIC_RELAXED);
}

void vkr_test_drv_drop(uint32_t kind)
{
    s_drop = kind;
}
