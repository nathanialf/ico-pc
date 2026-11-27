/*
 * port/rhi/vk/vk_dry.c
 *
 * Issue 179's dry-run build alone (ICO_DIAG179_DRYLOSS, the owner's
 * package diag179-dry; never the reporter's): a genuine device loss on
 * demand (rhi_native.h rhi_vk_dry_hang_arm).  Armed, the next pass's begin
 * (vk_crumb.c's hook, outside the pass) records one compute dispatch of a
 * shader that never ends: it loops while word 0 of its own zero-filled
 * buffer is 0, storing a count into word 1 (a side effect the compiler
 * keeps).  The GPU's own watchdog (the kernel driver's job timeout: a few
 * seconds on Mali's kbase, PowerVR's and Adreno's) resets the GPU and the
 * driver reports VK_ERROR_DEVICE_LOST at the next wait or submit; where it
 * never reports, the game's own GPU hang watch (diag_host.c, ico_gpu_hang_step:
 * a submission unfinished for the watchdog's limit, ICO_GPU_HANG_MIN_S at
 * least) ends the run through its hang path (the loss handler, then the
 * process's end), so the phone is never held for good.
 *
 * The shader (HLSL, compiled once with the toolchain's dxc:
 * dxc -spirv -T cs_6_0 -E main -fspv-target-env=vulkan1.0):
 *     RWByteAddressBuffer b : register(u0);
 *     [numthreads(1, 1, 1)] void main() {
 *         uint n = 0u;
 *         [loop] while (b.Load(0) == 0u) { n = n + 1u; b.Store(4, n); }
 *     }
 */
#if ICO_DIAG179 && ICO_DIAG179_DRYLOSS
#include <stdlib.h>
#include <string.h>

#include "../rhi_native.h"
#include "vk_internal.h"

static const uint32_t k_hang[] = {
    0x07230203u, 0x00010000u, 0x000e0000u, 0x00000017u, 0x00000000u, 0x00020011u, 0x00000001u,
    0x0003000eu, 0x00000000u, 0x00000001u, 0x0005000fu, 0x00000005u, 0x00000001u, 0x6e69616du,
    0x00000000u, 0x00060010u, 0x00000001u, 0x00000011u, 0x00000001u, 0x00000001u, 0x00000001u,
    0x00030003u, 0x00000005u, 0x00000258u, 0x00090005u, 0x00000002u, 0x65707974u, 0x4257522eu,
    0x41657479u, 0x65726464u, 0x75427373u, 0x72656666u, 0x00000000u, 0x00030005u, 0x00000003u,
    0x00000062u, 0x00040005u, 0x00000001u, 0x6e69616du, 0x00000000u, 0x00040047u, 0x00000003u,
    0x00000022u, 0x00000000u, 0x00040047u, 0x00000003u, 0x00000021u, 0x00000000u, 0x00040047u,
    0x00000004u, 0x00000006u, 0x00000004u, 0x00050048u, 0x00000002u, 0x00000000u, 0x00000023u,
    0x00000000u, 0x00030047u, 0x00000002u, 0x00000003u, 0x00040015u, 0x00000005u, 0x00000020u,
    0x00000000u, 0x0004002bu, 0x00000005u, 0x00000006u, 0x00000000u, 0x0004002bu, 0x00000005u,
    0x00000007u, 0x00000001u, 0x0003001du, 0x00000004u, 0x00000005u, 0x0003001eu, 0x00000002u,
    0x00000004u, 0x00040020u, 0x00000008u, 0x00000002u, 0x00000002u, 0x00020013u, 0x00000009u,
    0x00030021u, 0x0000000au, 0x00000009u, 0x00040020u, 0x0000000bu, 0x00000002u, 0x00000005u,
    0x00020014u, 0x0000000cu, 0x0004003bu, 0x00000008u, 0x00000003u, 0x00000002u, 0x00050036u,
    0x00000009u, 0x00000001u, 0x00000000u, 0x0000000au, 0x000200f8u, 0x0000000du, 0x000200f9u,
    0x0000000eu, 0x000200f8u, 0x0000000eu, 0x000700f5u, 0x00000005u, 0x0000000fu, 0x00000006u,
    0x0000000du, 0x00000010u, 0x00000011u, 0x00060041u, 0x0000000bu, 0x00000012u, 0x00000003u,
    0x00000006u, 0x00000006u, 0x0004003du, 0x00000005u, 0x00000013u, 0x00000012u, 0x000500aau,
    0x0000000cu, 0x00000014u, 0x00000013u, 0x00000006u, 0x000400f6u, 0x00000015u, 0x00000011u,
    0x00000002u, 0x000400fau, 0x00000014u, 0x00000011u, 0x00000015u, 0x000200f8u, 0x00000011u,
    0x00050080u, 0x00000005u, 0x00000010u, 0x0000000fu, 0x00000007u, 0x00060041u, 0x0000000bu,
    0x00000016u, 0x00000003u, 0x00000006u, 0x00000007u, 0x0003003eu, 0x00000016u, 0x00000010u,
    0x000200f9u, 0x0000000eu, 0x000200f8u, 0x00000015u, 0x000100fdu, 0x00010038u,
};

static VkBuffer s_buf;
static VkDeviceMemory s_mem;
static VkDescriptorSetLayout s_dsl;
static VkPipelineLayout s_pl;
static VkPipeline s_pipe;
static VkDescriptorPool s_pool;
static VkDescriptorSet s_set;
static VkDevice s_dev;
static volatile int s_armed, s_fired;

static int make(void)
{
    if (s_pipe != VK_NULL_HANDLE && s_dev == g_vkr.device) {
        return 1;
    }
    s_dev = g_vkr.device;
    if (!s_dev) {
        return 0;
    }
    VkBufferCreateInfo bi;
    memset(&bi, 0, sizeof(bi));
    bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bi.size = 256;
    bi.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(s_dev, &bi, NULL, &s_buf) != VK_SUCCESS) {
        return 0;
    }
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(s_dev, s_buf, &req);
    uint32_t type = UINT32_MAX;
    for (uint32_t i = 0; i < g_vkr.memProps.memoryTypeCount && type == UINT32_MAX; i++) {
        if ((req.memoryTypeBits & (1u << i)) != 0) {
            type = i;
        }
    }
    VkMemoryAllocateInfo ai;
    memset(&ai, 0, sizeof(ai));
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = type;
    if (type == UINT32_MAX || vkAllocateMemory(s_dev, &ai, NULL, &s_mem) != VK_SUCCESS ||
        vkBindBufferMemory(s_dev, s_buf, s_mem, 0) != VK_SUCCESS) {
        return 0;
    }
    VkDescriptorSetLayoutBinding b;
    memset(&b, 0, sizeof(b));
    b.binding = 0;
    b.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    b.descriptorCount = 1;
    b.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    VkDescriptorSetLayoutCreateInfo li;
    memset(&li, 0, sizeof(li));
    li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    li.bindingCount = 1;
    li.pBindings = &b;
    VkPipelineLayoutCreateInfo pli;
    memset(&pli, 0, sizeof(pli));
    pli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pli.setLayoutCount = 1;
    pli.pSetLayouts = &s_dsl;
    VkShaderModuleCreateInfo mi;
    memset(&mi, 0, sizeof(mi));
    mi.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    mi.codeSize = sizeof(k_hang);
    mi.pCode = k_hang;
    VkShaderModule mod = VK_NULL_HANDLE;
    if (vkCreateDescriptorSetLayout(s_dev, &li, NULL, &s_dsl) != VK_SUCCESS ||
        vkCreatePipelineLayout(s_dev, &pli, NULL, &s_pl) != VK_SUCCESS ||
        vkCreateShaderModule(s_dev, &mi, NULL, &mod) != VK_SUCCESS) {
        return 0;
    }
    VkComputePipelineCreateInfo ci;
    memset(&ci, 0, sizeof(ci));
    ci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    ci.stage.module = mod;
    ci.stage.pName = "main";
    ci.layout = s_pl;
    const VkResult pr = vkCreateComputePipelines(s_dev, VK_NULL_HANDLE, 1, &ci, NULL, &s_pipe);
    vkDestroyShaderModule(s_dev, mod, NULL);
    if (pr != VK_SUCCESS) {
        s_pipe = VK_NULL_HANDLE;
        return 0;
    }
    VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1};
    VkDescriptorPoolCreateInfo pi;
    memset(&pi, 0, sizeof(pi));
    pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pi.maxSets = 1;
    pi.poolSizeCount = 1;
    pi.pPoolSizes = &ps;
    VkDescriptorSetAllocateInfo dai;
    memset(&dai, 0, sizeof(dai));
    dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dai.descriptorSetCount = 1;
    dai.pSetLayouts = &s_dsl;
    if (vkCreateDescriptorPool(s_dev, &pi, NULL, &s_pool) != VK_SUCCESS) {
        return 0;
    }
    dai.descriptorPool = s_pool;
    if (vkAllocateDescriptorSets(s_dev, &dai, &s_set) != VK_SUCCESS) {
        return 0;
    }
    VkDescriptorBufferInfo dbi = {s_buf, 0, 256};
    VkWriteDescriptorSet wr;
    memset(&wr, 0, sizeof(wr));
    wr.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    wr.dstSet = s_set;
    wr.dstBinding = 0;
    wr.descriptorCount = 1;
    wr.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    wr.pBufferInfo = &dbi;
    vkUpdateDescriptorSets(s_dev, 1, &wr, 0, NULL);
    return 1;
}

int rhi_vk_dry_hang_arm(void)
{
    if (!make()) {
        return -1;
    }
    s_fired = 0;
    s_armed = 1;
    return 1;
}

int rhi_vk_dry_hang_fired(void)
{
    return s_fired;
}

void vkr_dry_pass(VkrCmdList *c)
{
    if (!s_armed || s_pipe == VK_NULL_HANDLE || s_dev != g_vkr.device || !c || !c->recording) {
        return;
    }
    s_armed = 0;
    s_fired = 1;
    /* the buffer zeroed on the GPU first (word 0 stays 0: the loop never
       ends), then the dispatch: one invocation */
    vkCmdFillBuffer(c->cb, s_buf, 0, 256, 0u);
    VkMemoryBarrier mb;
    memset(&mb, 0, sizeof(mb));
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(c->cb, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    vkCmdBindPipeline(c->cb, VK_PIPELINE_BIND_POINT_COMPUTE, s_pipe);
    vkCmdBindDescriptorSets(c->cb, VK_PIPELINE_BIND_POINT_COMPUTE, s_pl, 0, 1, &s_set, 0, NULL);
    vkCmdDispatch(c->cb, 1, 1, 1);
}

void vkr_dry_free(void)
{
    if (s_dev == VK_NULL_HANDLE || s_dev != g_vkr.device) {
        s_dev = VK_NULL_HANDLE;
        return;
    }
    if (s_pipe) {
        vkDestroyPipeline(s_dev, s_pipe, NULL);
    }
    if (s_pool) {
        vkDestroyDescriptorPool(s_dev, s_pool, NULL);
    }
    if (s_pl) {
        vkDestroyPipelineLayout(s_dev, s_pl, NULL);
    }
    if (s_dsl) {
        vkDestroyDescriptorSetLayout(s_dev, s_dsl, NULL);
    }
    if (s_buf) {
        vkDestroyBuffer(s_dev, s_buf, NULL);
    }
    if (s_mem) {
        vkFreeMemory(s_dev, s_mem, NULL);
    }
    s_pipe = VK_NULL_HANDLE;
    s_pool = VK_NULL_HANDLE;
    s_pl = VK_NULL_HANDLE;
    s_dsl = VK_NULL_HANDLE;
    s_buf = VK_NULL_HANDLE;
    s_mem = VK_NULL_HANDLE;
    s_set = VK_NULL_HANDLE;
    s_dev = VK_NULL_HANDLE;
}
#endif
