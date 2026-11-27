/*
 * port/rhi/vk/vk_crumb.c
 *
 * Issue 179's test build's breadcrumbs (rhi_native.h rhi_vk_crumb_arm;
 * compiled with ICO_DIAG179 alone).  The Mali-G52 offers no checkpoint
 * extension (VK_NV_device_diagnostic_checkpoints is NVIDIA's), so while
 * armed the backend writes the renderer's pass ring marker
 * (VkrState.lastMarker, port/render/rd_passring.h's sequence number) into
 * a small host-visible, host-coherent buffer on the GPU itself: word 0 when
 * the GPU reaches a pass's begin (every command before it done), word 1
 * when it finishes a pass's end, each a vkCmdFillBuffer after an
 * all-commands to transfer barrier, outside the pass (vk_renderpass.c
 * vkr_pass_begin before the driver's begin, vkr_pass_end after its end).
 * After a device loss the mapped words still hold what the GPU wrote last:
 * the last pass it began and the last it finished.  Not armed: nothing is
 * recorded (play and the safe steps record nothing new).
 */
#if ICO_DIAG179
#include <stdlib.h>
#include <string.h>

#include "../rhi_native.h"
#include "vk_internal.h"

static VkBuffer s_buf;
static VkDeviceMemory s_mem;
static volatile uint32_t *s_map;
static VkDevice s_dev; /* the device it was made on */
static volatile int s_armed;
static uint32_t s_fills; /* fills recorded since the process began (the tests' proof) */

static bool make(void)
{
    if (s_buf != VK_NULL_HANDLE && s_dev == g_vkr.device) {
        return true;
    }
    s_buf = VK_NULL_HANDLE;
    s_mem = VK_NULL_HANDLE;
    s_map = NULL;
    s_dev = g_vkr.device;
    if (!g_vkr.device) {
        return false;
    }
    VkBufferCreateInfo bi;
    memset(&bi, 0, sizeof(bi));
    bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bi.size = 256;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(g_vkr.device, &bi, NULL, &s_buf) != VK_SUCCESS) {
        s_buf = VK_NULL_HANDLE;
        return false;
    }
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(g_vkr.device, s_buf, &req);
    const VkMemoryPropertyFlags want =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t type = UINT32_MAX;
    for (uint32_t i = 0; i < g_vkr.memProps.memoryTypeCount; i++) {
        if ((req.memoryTypeBits & (1u << i)) != 0 &&
            (g_vkr.memProps.memoryTypes[i].propertyFlags & want) == want) {
            type = i;
            break;
        }
    }
    VkMemoryAllocateInfo ai;
    memset(&ai, 0, sizeof(ai));
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = type;
    void *p = NULL;
    if (type == UINT32_MAX || vkAllocateMemory(g_vkr.device, &ai, NULL, &s_mem) != VK_SUCCESS ||
        vkBindBufferMemory(g_vkr.device, s_buf, s_mem, 0) != VK_SUCCESS ||
        vkMapMemory(g_vkr.device, s_mem, 0, VK_WHOLE_SIZE, 0, &p) != VK_SUCCESS) {
        if (s_mem != VK_NULL_HANDLE) {
            vkFreeMemory(g_vkr.device, s_mem, NULL);
        }
        vkDestroyBuffer(g_vkr.device, s_buf, NULL);
        s_buf = VK_NULL_HANDLE;
        s_mem = VK_NULL_HANDLE;
        return false;
    }
    s_map = (volatile uint32_t *)p;
    s_map[0] = s_map[1] = 0u;
    return true;
}

void vkr_crumb_free(void)
{
#if ICO_DIAG179_DRYLOSS
    vkr_dry_free();
#endif
    if (s_buf != VK_NULL_HANDLE && s_dev != VK_NULL_HANDLE && s_dev == g_vkr.device) {
        if (s_map) {
            vkUnmapMemory(s_dev, s_mem);
        }
        vkDestroyBuffer(s_dev, s_buf, NULL);
        vkFreeMemory(s_dev, s_mem, NULL);
    }
    s_buf = VK_NULL_HANDLE;
    s_mem = VK_NULL_HANDLE;
    s_map = NULL;
    s_dev = VK_NULL_HANDLE;
}

int rhi_vk_crumb_arm(int on)
{
    if (!on) {
        s_armed = 0;
        return 0;
    }
    if (!make()) {
        s_armed = 0;
        return -1;
    }
    s_map[0] = s_map[1] = 0u;
    s_armed = 1;
    return 1;
}

int rhi_vk_crumb_read(uint64_t *began, uint64_t *ended)
{
    if (!s_map) {
        return -1;
    }
    if (began) {
        *began = s_map[0];
    }
    if (ended) {
        *ended = s_map[1];
    }
    return 0;
}

void vkr_crumb_pass(VkrCmdList *c, int end)
{
#if ICO_DIAG179_DRYLOSS
    if (!end) {
        vkr_dry_pass(c); /* the dry run's hang, when armed (outside the pass) */
    }
#endif
    /* ICO_D179_CRUMBS_START=1 (the test build's part whose start-up tests are
       its risky step): armed from the device's first pass, the buffer made
       then (a resource, not a command: allowed while recording) */
    static int s_envRead;
    if (!s_envRead) {
        s_envRead = 1;
        const char *e = getenv("ICO_D179_CRUMBS_START");
        if (e != NULL && strcmp(e, "1") == 0) {
            s_armed = 1;
        }
    }
    if (s_armed && (s_buf == VK_NULL_HANDLE || s_dev != g_vkr.device) && !make()) {
        return;
    }
    if (!s_armed || s_buf == VK_NULL_HANDLE || s_dev != g_vkr.device || !c || !c->recording) {
        return;
    }
    VkMemoryBarrier mb;
    memset(&mb, 0, sizeof(mb));
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(c->cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 1, &mb, 0, NULL, 0, NULL);
    /* the pass ring's marker's low 32 bits (a run's passes stay far below) */
    vkCmdFillBuffer(c->cb, s_buf, end ? 4u : 0u, 4u, (uint32_t)g_vkr.lastMarker);
    __atomic_add_fetch(&s_fills, 1u, __ATOMIC_RELAXED);
}

uint32_t rhi_vk_crumb_fills(void)
{
    return __atomic_load_n(&s_fills, __ATOMIC_RELAXED);
}
#endif
