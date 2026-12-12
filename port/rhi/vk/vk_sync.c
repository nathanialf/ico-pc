/* vk_sync.c: the submission sync of the Vulkan backend (vk_internal.h,
 * VkrSyncKind).
 *
 * Every submission takes the next number of the port's counter
 * (VkrState.timelineValue).  What tells the CPU that number has finished:
 *
 *   VKR_SYNC_TIMELINE  one timeline semaphore, the number its value (Vulkan
 *                      1.2's core entry points, VK_KHR_timeline_semaphore's
 *                      below 1.2): the submit chains
 *                      VkTimelineSemaphoreSubmitInfo, a wait is
 *                      vkWaitSemaphores, the newest finished
 *                      vkGetSemaphoreCounterValue.
 *   VKR_SYNC_FENCES    a device without timeline semaphores (a Vulkan 1.1
 *                      driver without the extension; ICO_VK_FAKE_API=1.1):
 *                      a ring of VKR_SYNC_FENCE_RING fences, number n
 *                      signalling the fence at slot n % VKR_SYNC_FENCE_RING.
 *                      A submit whose slot still holds an unfinished number
 *                      waits for it first (logged the first time: the
 *                      renderer keeps fewer submissions than that in
 *                      flight, RHI_FRAMES_IN_FLIGHT frames of a few lists).
 *                      One queue signals in submission order, so a
 *                      signalled fence means every earlier number finished
 *                      too, and the newest finished is exact: the scan from
 *                      the newest known finished up to the first fence not
 *                      yet signalled.  A number whose slot holds a later
 *                      number finished before that slot was taken again.
 *
 * The callers (vk_cmd.c vkr_submit_batch, vkr_wait_value,
 * rhi_readback_texture; vk_device.c vkr_report_submits) see the counter
 * only, so the watchdog's "submission N has not finished"
 * (rhi_gpu_progress) and the loss report read the same on both paths.  The
 * timeline path's submits are the ones made before the fence path existed,
 * field for field. */
#include "vk_internal.h"
#include "rhi_vk.h"
#include "../rhi_pass_crumb.h" /* rhi_cmd_crumb: the submission in the crash report */
#include <string.h>

bool vkr_sync_init(void)
{
    g_vkr.timelineValue = 0;
    g_vkr.fenceFinished = 0;
    g_vkr.fenceRecycleWaits = 0;
    memset(g_vkr.fenceValue, 0, sizeof(g_vkr.fenceValue));
    if (g_vkr.syncKind == VKR_SYNC_TIMELINE) {
        if (g_vkr.apiVersion >= VK_API_VERSION_1_2) {
            g_vkr.waitSemaphores = vkWaitSemaphores;
            g_vkr.getSemaphoreCounter = vkGetSemaphoreCounterValue;
        } else {
            /* VK_KHR_timeline_semaphore on a Vulkan 1.1 device */
            g_vkr.waitSemaphores =
                (PFN_vkWaitSemaphores)vkGetDeviceProcAddr(g_vkr.device, "vkWaitSemaphoresKHR");
            g_vkr.getSemaphoreCounter = (PFN_vkGetSemaphoreCounterValue)vkGetDeviceProcAddr(
                g_vkr.device, "vkGetSemaphoreCounterValueKHR");
            if (!g_vkr.waitSemaphores || !g_vkr.getSemaphoreCounter) {
                VKR_LOG("timeline semaphores: vkWaitSemaphoresKHR or "
                        "vkGetSemaphoreCounterValueKHR not found");
                return false;
            }
        }
        VkSemaphoreTypeCreateInfo tci = {
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO,
            .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE,
            .initialValue = 0,
        };
        VkSemaphoreCreateInfo sci = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
                                     .pNext = &tci};
        return VKR_CHECK(vkCreateSemaphore(g_vkr.device, &sci, NULL, &g_vkr.timeline));
    }
    const VkFenceCreateInfo fci = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    for (uint32_t i = 0; i < VKR_SYNC_FENCE_RING; i++) {
        if (!VKR_CHECK(vkCreateFence(g_vkr.device, &fci, NULL, &g_vkr.fences[i]))) {
            return false;
        }
    }
    VKR_LOG("submission sync: a ring of %u fences (no timeline semaphores%s%s)",
            VKR_SYNC_FENCE_RING, g_vkr.fakeNoTimeline ? ": ICO_VK_FAKE_API=" : "",
            g_vkr.fakeNoTimeline && g_vkr.fakeApi ? g_vkr.fakeApi : "");
    return true;
}

void vkr_sync_destroy(void)
{
    if (g_vkr.timeline) {
        vkDestroySemaphore(g_vkr.device, g_vkr.timeline, NULL);
        g_vkr.timeline = VK_NULL_HANDLE;
    }
    for (uint32_t i = 0; i < VKR_SYNC_FENCE_RING; i++) {
        if (g_vkr.fences[i]) {
            vkDestroyFence(g_vkr.device, g_vkr.fences[i], NULL);
            g_vkr.fences[i] = VK_NULL_HANDLE;
        }
    }
}

const char *vkr_sync_name(void)
{
    return g_vkr.syncKind == VKR_SYNC_TIMELINE ? "timeline" : "fences";
}

/* the fence path's newest number finished: the scan up to the first fence
 * not signalled (VK_NOT_READY), or the error a status read gave */
static VkResult vkr_fences_scan(void)
{
    while (g_vkr.fenceFinished < g_vkr.timelineValue) {
        const uint64_t v = g_vkr.fenceFinished + 1u;
        const uint32_t s = (uint32_t)(v % VKR_SYNC_FENCE_RING);
        if (g_vkr.fenceValue[s] == v) {
            const VkResult r = vkGetFenceStatus(g_vkr.device, g_vkr.fences[s]);
            if (r != VK_SUCCESS) {
                return r;
            }
        }
        /* signalled, or the slot was taken again by a later number, which
         * waited for this one first */
        g_vkr.fenceFinished = v;
    }
    return VK_SUCCESS;
}

bool vkr_sync_reached(uint64_t *out)
{
    if (g_vkr.syncKind == VKR_SYNC_TIMELINE) {
        *out = 0;
        return g_vkr.getSemaphoreCounter(g_vkr.device, g_vkr.timeline, out) == VK_SUCCESS;
    }
    const VkResult r = vkr_fences_scan();
    *out = g_vkr.fenceFinished;
    return r == VK_SUCCESS || r == VK_NOT_READY;
}

VkResult vkr_sync_wait(uint64_t value)
{
    if (g_vkr.syncKind == VKR_SYNC_TIMELINE) {
        VkSemaphoreWaitInfo wi = {
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO,
            .semaphoreCount = 1,
            .pSemaphores = &g_vkr.timeline,
            .pValues = &value,
        };
        return g_vkr.waitSemaphores(g_vkr.device, &wi, UINT64_MAX);
    }
    if (value <= g_vkr.fenceFinished) {
        return VK_SUCCESS;
    }
    const uint32_t s = (uint32_t)(value % VKR_SYNC_FENCE_RING);
    if (g_vkr.fenceValue[s] > value) {
        /* the slot was taken again, after a wait for this number */
        g_vkr.fenceFinished = value;
        return VK_SUCCESS;
    }
    if (g_vkr.fenceValue[s] < value) {
        /* never submitted (the counter only moves on a submit that
         * succeeded): nothing to wait for */
        return VK_SUCCESS;
    }
    const VkResult r = vkWaitForFences(g_vkr.device, 1, &g_vkr.fences[s], VK_TRUE, UINT64_MAX);
    if (r == VK_SUCCESS && value > g_vkr.fenceFinished) {
        /* in submission order: every earlier number finished too */
        g_vkr.fenceFinished = value;
    }
    return r;
}

VkResult vkr_sync_wait_for(uint64_t value, uint64_t timeoutNs)
{
    if (g_vkr.syncKind == VKR_SYNC_TIMELINE) {
        VkSemaphoreWaitInfo wi = {
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO,
            .semaphoreCount = 1,
            .pSemaphores = &g_vkr.timeline,
            .pValues = &value,
        };
        return g_vkr.waitSemaphores(g_vkr.device, &wi, timeoutNs);
    }
    const uint32_t s = (uint32_t)(value % VKR_SYNC_FENCE_RING);
    if (value <= g_vkr.fenceFinished || g_vkr.fenceValue[s] != value) {
        return vkr_sync_wait(value); /* finished, taken again or never submitted: no wait */
    }
    const VkResult r = vkWaitForFences(g_vkr.device, 1, &g_vkr.fences[s], VK_TRUE, timeoutNs);
    if (r == VK_SUCCESS && value > g_vkr.fenceFinished) {
        g_vkr.fenceFinished = value; /* in submission order, as vkr_sync_wait */
    }
    return r;
}

/* the fence path: the slot of number `value` free (its earlier number
 * finished) and its fence unsignalled; false when the earlier number did
 * not finish (a lost device) or the reset failed */
static bool vkr_fence_slot_take(uint64_t value)
{
    const uint32_t s = (uint32_t)(value % VKR_SYNC_FENCE_RING);
    const uint64_t old = g_vkr.fenceValue[s];
    if (old == 0) {
        return true; /* never used, or reset after a failed submit */
    }
    if (old > g_vkr.fenceFinished) {
        (void)vkr_fences_scan();
    }
    if (old > g_vkr.fenceFinished) {
        if (g_vkr.fenceRecycleWaits++ == 0) {
            VKR_LOG("submission sync: submission %llu waits for submission %llu, the fence "
                    "ring's %u slots all in flight (logged once)",
                    (unsigned long long)value, (unsigned long long)old, VKR_SYNC_FENCE_RING);
        }
        vkr_wait_value(old);
        if (old > g_vkr.fenceFinished) {
            return false;
        }
    }
    if (!VKR_CHECK(vkResetFences(g_vkr.device, 1, &g_vkr.fences[s]))) {
        return false;
    }
    g_vkr.fenceValue[s] = 0;
    return true;
}

/* rhi_vk.h vkr_test_submit_waits: the submits' binary waits, in order,
 * while the test records them (the test's own thread submits) */
#define VKR_TEST_SUBMITS 32u
static bool s_testRecord;
static RhiVkTestSubmit s_testSubmits[VKR_TEST_SUBMITS];
static uint32_t s_testSubmitN;

/* a semaphore as the test sees it (a pointer or a 64-bit handle) */
static uint64_t vkr_test_handle(VkSemaphore h)
{
    uint64_t v = 0;
    memcpy(&v, &h, sizeof(h) < sizeof(v) ? sizeof(h) : sizeof(v));
    return v;
}

static void vkr_test_note_submit(const VkrSubmitDesc *d)
{
    if (s_testSubmitN < VKR_TEST_SUBMITS) {
        RhiVkTestSubmit *t = &s_testSubmits[s_testSubmitN++];
        t->waitSem = vkr_test_handle(d->wait);
        t->waitStage = d->wait != VK_NULL_HANDLE ? (uint32_t)d->waitStage : 0u;
        t->lists = d->cbCount;
    }
}

void vkr_test_submit_record(bool on)
{
    s_testRecord = on;
    s_testSubmitN = 0;
}

uint32_t vkr_test_submit_waits(RhiVkTestSubmit *out, uint32_t max)
{
    const uint32_t n = s_testSubmitN < max ? s_testSubmitN : max;
    if (n) {
        memcpy(out, s_testSubmits, (size_t)n * sizeof(out[0]));
    }
    s_testSubmitN = 0;
    return n;
}

uint64_t vkr_test_acquire_sem(void)
{
    return vkr_test_handle(vkr_cur_frame()->acquireSem);
}

/* rhi_vk.h vkr_test_hold_next_submit: a timeline semaphore the next
 * submission waits on (value 1), signalled from the host by
 * vkr_test_release_hold (rhi_vk_test's clock cell: a wait that blocks while
 * nothing runs, on a driver that runs submissions at once) */
static VkSemaphore s_testHold;
static bool s_testHoldNext;

bool vkr_test_hold_next_submit(void)
{
    if (g_vkr.syncKind != VKR_SYNC_TIMELINE || s_testHold != VK_NULL_HANDLE) {
        return false;
    }
    VkSemaphoreTypeCreateInfo ti = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO,
                                    .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE};
    VkSemaphoreCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, .pNext = &ti};
    if (vkCreateSemaphore(g_vkr.device, &ci, NULL, &s_testHold) != VK_SUCCESS) {
        s_testHold = VK_NULL_HANDLE;
        return false;
    }
    s_testHoldNext = true;
    return true;
}

bool vkr_test_release_hold(void)
{
    PFN_vkSignalSemaphore sig =
        (PFN_vkSignalSemaphore)vkGetDeviceProcAddr(g_vkr.device, "vkSignalSemaphore");
    if (!sig) {
        sig = (PFN_vkSignalSemaphore)vkGetDeviceProcAddr(g_vkr.device, "vkSignalSemaphoreKHR");
    }
    const VkSemaphoreSignalInfo si = {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO, .semaphore = s_testHold, .value = 1};
    return s_testHold != VK_NULL_HANDLE && sig != NULL && sig(g_vkr.device, &si) == VK_SUCCESS;
}

void vkr_test_hold_destroy(void)
{
    if (s_testHold != VK_NULL_HANDLE) {
        vkDestroySemaphore(g_vkr.device, s_testHold, NULL);
    }
    s_testHold = VK_NULL_HANDLE;
    s_testHoldNext = false;
}

bool vkr_sync_submit(const VkrSubmitDesc *d, uint64_t *outValue)
{
    VkSemaphore waitSems[3];
    uint64_t waitValues[3];
    VkPipelineStageFlags waitStages[3];
    uint32_t waitCount = 0;
    VkSemaphore sigSems[2];
    uint64_t sigValues[2];
    uint32_t sigCount = 0;
    const bool timeline = g_vkr.syncKind == VKR_SYNC_TIMELINE;
    const uint64_t value = g_vkr.timelineValue + 1u;

    if (d->wait != VK_NULL_HANDLE) {
        waitSems[waitCount] = d->wait;
        waitValues[waitCount] = 0;
        waitStages[waitCount] = d->waitStage;
        waitCount++;
    }
    if (d->afterAll && timeline) {
        waitSems[waitCount] = g_vkr.timeline;
        waitValues[waitCount] = g_vkr.timelineValue;
        waitStages[waitCount] = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        waitCount++;
    }
    if (s_testHoldNext && timeline) {
        waitSems[waitCount] = s_testHold;
        waitValues[waitCount] = 1;
        waitStages[waitCount] = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        waitCount++;
        s_testHoldNext = false;
    }
    if (d->signal != VK_NULL_HANDLE) {
        sigSems[sigCount] = d->signal;
        sigValues[sigCount] = 0;
        sigCount++;
    }
    if (timeline) {
        sigSems[sigCount] = g_vkr.timeline;
        sigValues[sigCount] = value;
        sigCount++;
    }
    VkTimelineSemaphoreSubmitInfo ti = {
        .sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO,
        .waitSemaphoreValueCount = waitCount,
        .pWaitSemaphoreValues = waitValues,
        .signalSemaphoreValueCount = sigCount,
        .pSignalSemaphoreValues = sigValues,
    };
    VkSubmitInfo si = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .pNext = timeline ? &ti : NULL,
        .waitSemaphoreCount = waitCount,
        .pWaitSemaphores = waitSems,
        .pWaitDstStageMask = waitStages,
        .commandBufferCount = d->cbCount,
        .pCommandBuffers = d->cbs,
        .signalSemaphoreCount = sigCount,
        .pSignalSemaphores = sigSems,
    };
    VkFence fence = VK_NULL_HANDLE;
    if (!timeline) {
        if (!vkr_fence_slot_take(value)) {
            return false;
        }
        fence = g_vkr.fences[value % VKR_SYNC_FENCE_RING];
    }
    if (s_testRecord) {
        vkr_test_note_submit(d);
    }
    rhi_cmd_crumb(RHI_CMD_CRUMB_SUBMIT, 0u, d->cbCount, 0u, 0u);
    const bool submitted = VKR_CHECK(vkQueueSubmit(g_vkr.queue, 1, &si, fence));
    rhi_cmd_crumb(RHI_CMD_CRUMB_SUBMITTED, 0u, d->cbCount, submitted ? 1u : 0u, 0u);
    if (!submitted) {
        /* nothing will signal the number: the counter stays, and a later
         * wait on it never blocks (the fence slot stays free: a failed
         * submit leaves its fence unsignalled) */
        return false;
    }
    if (!timeline) {
        g_vkr.fenceValue[value % VKR_SYNC_FENCE_RING] = value;
    }
    /* the recording thread may read it while the submit thread submits
     * (vkr_wait_value's line; vk_cmd.c "Frame slots"): stored atomically */
    __atomic_store_n(&g_vkr.timelineValue, value, __ATOMIC_RELEASE);
    *outValue = value;
    return true;
}

/* rhi_vk.h, for rhi_vk_test's sync cell */
const char *vkr_test_sync_kind(void)
{
    return vkr_sync_name();
}

uint32_t vkr_test_sync_recycle_waits(void)
{
    return g_vkr.fenceRecycleWaits;
}

/* vk_dclock.c: a test's hold made and not yet destroyed (the draw clock
 * leaves its read to a later recycle: lavapipe's query read waits for its
 * queue thread, which the held submission blocks until the host's signal) */
bool vkr_test_hold_alive(void)
{
    return s_testHold != VK_NULL_HANDLE;
}
