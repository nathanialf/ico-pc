/* vk_renderpass.c: the render passes of the Vulkan backend, both paths
 * (vk_internal.h, VkrPassDesc).
 *
 *   dynamic  (core 1.3 or VK_KHR_dynamic_rendering) vkr_pass_begin builds
 *            the VkRenderingInfo the backend has always recorded, field for
 *            field, and calls vkCmdBeginRendering.
 *   legacy   (g_vkr.legacyPasses: a device without dynamic rendering, a
 *            stock Vulkan 1.1 driver; ICO_VK_FAKE_API=1.1; the driver row
 *            of ../rhi_pass_row.h, Intel's Windows driver at 1.3.215 or
 *            older; ICO_VK_LEGACY_PASSES=1) a classic
 *            VkRenderPass and VkFramebuffer, both from caches here, and
 *            vkCmdBeginRenderPass.
 *
 * A legacy render pass has one subpass, no resolve attachments, and no
 * dependency or input attachment but the subpass read's (below).  Every
 * attachment's initial, subpass and final layout
 * is the layout the port's state tracking put it in before the pass
 * (vk_cmd.c's hazard barriers, or rhi_cmd_barrier under the global
 * barriers), so the pass makes no layout transition and needs no
 * dependency: the barriers before it order it, as on the dynamic path.  A
 * pass without attachments (a storage pass) is a subpass without
 * attachments, its framebuffer the pass's size.  The framebuffer is the
 * attachments' size whatever the pass's area (RhiRenderPassDesc.area):
 * VkRenderPassBeginInfo.renderArea carries the area's offset and extent,
 * inside the framebuffer, so one framebuffer serves every area.
 *
 * The subpass read (vk_internal.h vkr_subpass_class, g_vkr.subpassRead):
 * the pass's own colour read in the pass, with Vulkan 1.0's input
 * attachments, as dynamic rendering's local read does it
 * (VK_KHR_dynamic_rendering_local_read, which a VkRenderPass cannot use).
 * A pass of the class (one RGBA8_UNORM colour target, single-sampled, and
 * a depth target) names its colour attachment 0 also as input attachment 0
 * (the shaders' [[vk::input_attachment_index(0)]], the index the dynamic
 * path maps colour 0 to by default), both references in GENERAL, and has
 * one self-dependency, subpass 0 to subpass 0, BY_REGION, between the
 * framebuffer-space stages (early and late fragment tests, the fragment
 * shader, colour output) with the colour and depth writes and the input
 * attachment read on both sides: the superset of every barrier
 * rhi_cmd_local_read_barrier records inside it (VUID-vkCmdPipelineBarrier-
 * None-07889: inside a VkRenderPass a barrier needs a self-dependency
 * whose scopes contain its own and whose flags match; -07891 and
 * VUID-VkSubpassDependency-srcSubpass-02243: BY_REGION between
 * framebuffer-space stages; -srcSubpass-06809: a framebuffer-space first
 * scope keeps the second to framebuffer-space stages).  The spec's
 * "Synchronization Options" (Render Pass chapter, "Common Render Pass Data
 * Races"): "A vkCmdPipelineBarrier inside a subpass can synchronize prior
 * attachment writes in the subpass with subsequent input attachment
 * reads."  The read a fragment makes through the input attachment is of
 * its own pixel, so the by-region dependency is enough.  The class is the
 * formats' (a pipeline knows no more), so every pass of it has the shape,
 * readable or not: input attachment references and dependencies are part
 * of render pass compatibility (Vulkan spec, "Render Pass
 * Compatibility": "Two render passes are compatible if their
 * corresponding color, input, resolve, and depth/stencil attachment
 * references are compatible and if they are otherwise identical except
 * for" the attachments' layouts and load and store operations).
 *
 * The caches are linear arrays, searched by memcmp of a zeroed key:
 *   render passes  VKR_RP_CACHE entries, keyed by the attachments' formats,
 *                  sample counts, ops and layouts.  The compatibility class
 *                  of a pipeline or a framebuffer (formats and samples
 *                  only) is a render pass of the same cache with fixed ops
 *                  and layouts (vkr_renderpass_compat).  Never evicted and
 *                  never destroyed before the device goes: an asynchronous
 *                  pipeline compile may hold a pass of any age.  Past
 *                  VKR_RP_CACHE entries the table doubles on the heap
 *                  (logged once).
 *   framebuffers   VKR_FB_CACHE entries, keyed by the compatible render
 *                  pass, the views and the size.  An entry whose view is
 *                  destroyed goes with it (vkr_framebuffer_forget_view:
 *                  deferred before the texture's views, at once for a
 *                  swapchain image after the device is idle); when the
 *                  cache is full the least recently used entry is deferred
 *                  (logged once).
 * Both are used on the thread that records and creates pipelines (the
 * RHI's one thread); a compile thread only reads the immutable handle
 * vkr_pipe_prepare put in its create info.
 *
 * Before either path's driver call vkr_pass_begin stores the pass's shape
 * for the crash report (../rhi_pass_crumb.h: the pass number, the
 * renderer's last checkpoint marker, the formats, views, area); after the
 * call returns it is marked begun, at vkr_pass_end ended. */
#include "vk_internal.h"
#include "vk_drv_time.h" /* every vkCmd* call timed in a timed slot */
#include "../rhi_pass_crumb.h"
#include <stdlib.h>
#include <string.h>

#define VKR_H(x) ((uint64_t)(x))

#define VKR_RP_CACHE 128u
#define VKR_FB_CACHE 256u
#define VKR_RP_ATTACH (RHI_MAX_COLOR_TARGETS + 1u)

/* zeroed before it is filled: compared with memcmp (VkAttachmentDescription
 * is nine 32-bit members, no padding) */
typedef struct VkrRpKey {
    uint32_t colorCount;
    uint32_t hasDepth;
    uint32_t subpassRead; /* the subpass read's shape (the file comment) */
    VkAttachmentDescription att[VKR_RP_ATTACH];
} VkrRpKey;

typedef struct VkrRpEntry {
    VkrRpKey key;
    VkRenderPass pass;
} VkrRpEntry;

typedef struct VkrFbKey {
    VkRenderPass compat;
    uint32_t count;
    uint32_t width, height;
    VkImageView views[VKR_RP_ATTACH];
} VkrFbKey;

typedef struct VkrFbEntry {
    VkrFbKey key;
    VkFramebuffer fb;
    uint64_t lastUse;
} VkrFbEntry;

static VkrRpEntry s_rpStatic[VKR_RP_CACHE];
static VkrRpEntry *s_rp = s_rpStatic; /* s_rpStatic, then the heap once it is full */
static uint32_t s_rpCap = VKR_RP_CACHE;
static uint32_t s_rpCount;
static VkrFbEntry s_fb[VKR_FB_CACHE];
static uint32_t s_fbCount;
static uint64_t s_fbClock;
static bool s_rpFullLogged, s_fbFullLogged, s_firstLogged, s_subpassLogged;

/* ------------------------------------------------------------ render passes */
static VkRenderPass vkr_rp_make(const VkrRpKey *k)
{
    const uint32_t n = k->colorCount + (k->hasDepth ? 1u : 0u);
    VkAttachmentReference colorRef[RHI_MAX_COLOR_TARGETS];
    VkAttachmentReference depthRef;
    for (uint32_t i = 0; i < k->colorCount; i++) {
        colorRef[i] = (VkAttachmentReference){i, k->att[i].initialLayout};
    }
    if (k->hasDepth) {
        depthRef = (VkAttachmentReference){k->colorCount, k->att[k->colorCount].initialLayout};
    }
    /* the subpass read: colour 0 is input attachment 0 too, in the
     * colour reference's layout (GENERAL, vkr_texture_layout) */
    const VkAttachmentReference inputRef = {0u, k->att[0].initialLayout};
    VkSubpassDescription sub = {
        .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
        .inputAttachmentCount = k->subpassRead ? 1u : 0u,
        .pInputAttachments = k->subpassRead ? &inputRef : NULL,
        .colorAttachmentCount = k->colorCount,
        .pColorAttachments = k->colorCount ? colorRef : NULL,
        .pDepthStencilAttachment = k->hasDepth ? &depthRef : NULL,
    };
    /* its self-dependency: the superset of rhi_cmd_local_read_barrier's
     * three kinds (vk_cmd.c), framebuffer-space stages only, by region */
    const VkPipelineStageFlags fbStages =
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT |
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    const VkAccessFlags fbAccess = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                                   VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                                   VK_ACCESS_INPUT_ATTACHMENT_READ_BIT;
    const VkSubpassDependency self = {
        .srcSubpass = 0,
        .dstSubpass = 0,
        .srcStageMask = fbStages,
        .dstStageMask = fbStages,
        .srcAccessMask = fbAccess,
        .dstAccessMask = fbAccess,
        .dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT,
    };
    VkRenderPassCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
        .attachmentCount = n,
        .pAttachments = n ? k->att : NULL,
        .subpassCount = 1,
        .pSubpasses = &sub,
        .dependencyCount = k->subpassRead ? 1u : 0u,
        .pDependencies = k->subpassRead ? &self : NULL,
    };
    VkRenderPass rp = VK_NULL_HANDLE;
    if (!VKR_CHECK(vkCreateRenderPass(g_vkr.device, &ci, NULL, &rp))) {
        return VK_NULL_HANDLE;
    }
    if (k->subpassRead && !s_subpassLogged) {
        s_subpassLogged = true;
        VKR_LOG("render passes: the first with the subpass read: its colour (format %d) also "
                "input attachment 0, in GENERAL, a by-region self-dependency (the pass reads "
                "its own colour without ending)",
                (int)k->att[0].format);
    }
    if (!s_firstLogged) {
        s_firstLogged = true;
        VKR_LOG("render passes: VkRenderPass objects (no dynamic rendering), the first with %u "
                "colour target(s)%s; read-only depth stored with %s",
                k->colorCount, k->hasDepth ? " and a depth target" : "",
                g_vkr.storeOpNone ? "STORE_OP_NONE" : "STORE (no store op none)");
    }
    return rp;
}

static VkRenderPass vkr_rp_lookup(const VkrRpKey *k)
{
    for (uint32_t i = 0; i < s_rpCount; i++) {
        if (memcmp(&s_rp[i].key, k, sizeof(*k)) == 0) {
            return s_rp[i].pass;
        }
    }
    VkRenderPass rp = vkr_rp_make(k);
    if (!rp) {
        return VK_NULL_HANDLE;
    }
    if (s_rpCount == s_rpCap) {
        /* a compatible pass may be handed to an asynchronous pipeline compile,
         * so no pass is ever destroyed before the device: the table grows */
        if (!s_rpFullLogged) {
            s_rpFullLogged = true;
            VKR_LOG("render pass cache full (%u): the table grows, passes are kept", VKR_RP_CACHE);
        }
        VkrRpEntry *grown = malloc((size_t)s_rpCap * 2u * sizeof(*grown));
        if (!grown) {
            /* out of memory: the old one-use rule, the frame's commands only */
            vkr_defer(VKR_GARBAGE_RENDERPASS, VKR_H(rp));
            return rp;
        }
        memcpy(grown, s_rp, (size_t)s_rpCount * sizeof(*grown));
        if (s_rp != s_rpStatic) {
            free(s_rp);
        }
        s_rp = grown;
        s_rpCap *= 2u;
    }
    s_rp[s_rpCount].key = *k;
    s_rp[s_rpCount].pass = rp;
    s_rpCount++;
    return rp;
}

static void vkr_rp_attach(VkAttachmentDescription *a, const VkrPassAttach *p)
{
    a->format = p->format;
    a->samples = p->samples;
    a->loadOp = p->load;
    a->storeOp = p->store;
    a->stencilLoadOp = p->stencilLoad;
    a->stencilStoreOp = p->stencilStore;
    a->initialLayout = p->layout;
    a->finalLayout = p->layout;
}

VkRenderPass vkr_renderpass_get(const VkrPassDesc *d)
{
    VkrRpKey k;
    memset(&k, 0, sizeof(k));
    k.colorCount = d->colorCount;
    k.hasDepth = d->hasDepth ? 1u : 0u;
    k.subpassRead = d->subpassRead ? 1u : 0u;
    for (uint32_t i = 0; i < d->colorCount; i++) {
        vkr_rp_attach(&k.att[i], &d->color[i]);
    }
    if (d->hasDepth) {
        vkr_rp_attach(&k.att[d->colorCount], &d->depth);
    }
    return vkr_rp_lookup(&k);
}

VkRenderPass vkr_renderpass_compat(uint32_t colorCount, const VkFormat *colorFormats,
                                   VkFormat depthFormat, VkSampleCountFlagBits samples)
{
    if (colorCount > RHI_MAX_COLOR_TARGETS) {
        return VK_NULL_HANDLE;
    }
    VkrRpKey k;
    memset(&k, 0, sizeof(k));
    k.colorCount = colorCount;
    k.hasDepth = depthFormat != VK_FORMAT_UNDEFINED ? 1u : 0u;
    /* the subpass read's shape, from the formats alone (vkr_subpass_class) */
    k.subpassRead =
        colorCount && vkr_subpass_class(colorCount, colorFormats[0], samples, k.hasDepth != 0u)
            ? 1u
            : 0u;
    /* compatibility is the formats and the sample counts: the ops and
     * layouts are fixed, so every pass of one class shares this one (the
     * subpass read's colour in GENERAL: an input attachment's reference
     * cannot be COLOR_ATTACHMENT_OPTIMAL) */
    for (uint32_t i = 0; i < colorCount + k.hasDepth; i++) {
        VkAttachmentDescription *a = &k.att[i];
        const bool depth = i == colorCount;
        a->format = depth ? depthFormat : colorFormats[i];
        a->samples = samples;
        a->loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        a->storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        a->stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        a->stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        a->initialLayout = depth           ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                           : k.subpassRead ? VK_IMAGE_LAYOUT_GENERAL
                                           : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        a->finalLayout = a->initialLayout;
    }
    return vkr_rp_lookup(&k);
}

/* ------------------------------------------------------------- framebuffers */
static VkFramebuffer vkr_framebuffer_get(const VkrPassDesc *d)
{
    VkFormat colorFormats[RHI_MAX_COLOR_TARGETS];
    for (uint32_t i = 0; i < d->colorCount; i++) {
        colorFormats[i] = d->color[i].format;
    }
    /* a subpass's attachments share one sample count; none: 1 */
    const VkSampleCountFlagBits samples = d->colorCount ? d->color[0].samples
                                          : d->hasDepth ? d->depth.samples
                                                        : VK_SAMPLE_COUNT_1_BIT;
    VkrFbKey k;
    memset(&k, 0, sizeof(k));
    k.compat = vkr_renderpass_compat(d->colorCount, colorFormats,
                                     d->hasDepth ? d->depth.format : VK_FORMAT_UNDEFINED, samples);
    if (!k.compat) {
        return VK_NULL_HANDLE;
    }
    k.width = d->fbW;
    k.height = d->fbH;
    for (uint32_t i = 0; i < d->colorCount; i++) {
        k.views[k.count++] = d->color[i].view;
    }
    if (d->hasDepth) {
        k.views[k.count++] = d->depth.view;
    }
    s_fbClock++;
    for (uint32_t i = 0; i < s_fbCount; i++) {
        if (memcmp(&s_fb[i].key, &k, sizeof(k)) == 0) {
            s_fb[i].lastUse = s_fbClock;
            return s_fb[i].fb;
        }
    }
    VkFramebufferCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
        .renderPass = k.compat,
        .attachmentCount = k.count,
        .pAttachments = k.count ? k.views : NULL,
        .width = k.width,
        .height = k.height,
        .layers = 1,
    };
    VkFramebuffer fb = VK_NULL_HANDLE;
    if (!VKR_CHECK(vkCreateFramebuffer(g_vkr.device, &ci, NULL, &fb))) {
        return VK_NULL_HANDLE;
    }
    uint32_t slot = s_fbCount;
    if (s_fbCount == VKR_FB_CACHE) {
        /* the least recently used one goes once the commands that may use
         * it have finished */
        slot = 0;
        for (uint32_t i = 1; i < s_fbCount; i++) {
            if (s_fb[i].lastUse < s_fb[slot].lastUse) {
                slot = i;
            }
        }
        if (!s_fbFullLogged) {
            s_fbFullLogged = true;
            VKR_LOG("framebuffer cache full (%u): the least recently used ones are replaced "
                    "(logged once)",
                    VKR_FB_CACHE);
        }
        vkr_defer(VKR_GARBAGE_FRAMEBUFFER, VKR_H(s_fb[slot].fb));
    } else {
        s_fbCount++;
    }
    s_fb[slot].key = k;
    s_fb[slot].fb = fb;
    s_fb[slot].lastUse = s_fbClock;
    return fb;
}

void vkr_framebuffer_forget_view(VkImageView view, bool now)
{
    if (!view) {
        return;
    }
    for (uint32_t i = 0; i < s_fbCount;) {
        bool uses = false;
        for (uint32_t v = 0; v < s_fb[i].key.count; v++) {
            uses = uses || s_fb[i].key.views[v] == view;
        }
        if (!uses) {
            i++;
            continue;
        }
        if (now) {
            vkDestroyFramebuffer(g_vkr.device, s_fb[i].fb, NULL);
        } else {
            vkr_defer(VKR_GARBAGE_FRAMEBUFFER, VKR_H(s_fb[i].fb));
        }
        s_fb[i] = s_fb[--s_fbCount];
    }
}

void vkr_renderpass_shutdown(void)
{
    for (uint32_t i = 0; i < s_fbCount; i++) {
        vkDestroyFramebuffer(g_vkr.device, s_fb[i].fb, NULL);
    }
    for (uint32_t i = 0; i < s_rpCount; i++) {
        vkDestroyRenderPass(g_vkr.device, s_rp[i].pass, NULL);
    }
    s_fbCount = s_rpCount = 0;
    if (s_rp != s_rpStatic) {
        free(s_rp);
    }
    s_rp = s_rpStatic;
    s_rpCap = VKR_RP_CACHE;
    s_fbClock = 0;
    s_rpFullLogged = s_fbFullLogged = s_firstLogged = s_subpassLogged = false;
}

/* ------------------------------------------------------------ begin and end */
/* The crash report's breadcrumb (rhi_pass_crumb.h) of the pass d, stored
 * before the driver's begin call: a crash inside it names the pass */
static void vkr_pass_crumb(const VkrPassDesc *d)
{
    RhiPassCrumb b;
    memset(&b, 0, sizeof(b));
    b.seq = ++g_vkr.passSeq;
    b.marker = g_vkr.lastMarker;
    b.colorCount = d->colorCount;
    b.legacy = g_vkr.legacyPasses ? 1u : 0u;
    for (uint32_t i = 0; i < d->colorCount && i < RHI_PASS_CRUMB_COLORS; i++) {
        b.colorFormat[i] = (uint32_t)d->color[i].format;
        b.colorW[i] = d->color[i].tex ? d->color[i].tex->width : 0u;
        b.colorH[i] = d->color[i].tex ? d->color[i].tex->height : 0u;
        b.viewMissing |= d->color[i].view ? 0u : (uint8_t)(1u << i);
    }
    if (d->hasDepth) {
        b.depthFormat = (uint32_t)d->depth.format;
        b.depthLayout = (uint32_t)d->depth.layout;
        b.hasStencil = d->hasStencil ? 1u : 0u;
        b.readOnlyDepth = d->readOnlyDepth ? 1u : 0u;
        b.stencilNone = d->stencilNone ? 1u : 0u;
        b.viewMissing |= d->depth.view ? 0u : 0x80u;
    }
    b.areaX = d->areaX;
    b.areaY = d->areaY;
    b.areaW = d->areaW;
    b.areaH = d->areaH;
    b.fbW = d->fbW;
    b.fbH = d->fbH;
    rhi_pass_crumb_begin(&b);
}

bool vkr_pass_begin(VkrCmdList *c, const VkrPassDesc *d)
{
    vkr_pass_crumb((VKR_D179_CRUMB(c, 0), d));
    if (g_vkr.legacyPasses) {
        for (uint32_t i = 0; i < d->colorCount; i++) {
            if (d->color[i].resolveView) {
                /* no resolve attachments on this path (RhiLimits.resolveInPass
                 * false): vk_cmd.c refuses such a pass before it comes here */
                VKR_LOG("render pass: an in-pass resolve on the VkRenderPass path: not begun");
                return false;
            }
        }
        /* the crash report's phase: the objects first, then the begin */
        rhi_pass_crumb_phase(RHI_PASS_CRUMB_OBJECTS);
        const VkRenderPass rp = vkr_renderpass_get(d);
        const VkFramebuffer fb = rp ? vkr_framebuffer_get(d) : VK_NULL_HANDLE;
        if (!fb) {
            rhi_pass_crumb_phase(RHI_PASS_CRUMB_FAILED);
            static uint32_t s_beginFailed;
            if (s_beginFailed < 8u) { /* the first 8 only; the pass's draws are then skipped */
                s_beginFailed++;
                VKR_LOG("render pass: no VkRenderPass or framebuffer for %u colour target(s)%s "
                        "(the pass's draws are skipped)%s",
                        d->colorCount, d->hasDepth ? " and a depth target" : "",
                        s_beginFailed == 8u ? "; further such lines are not logged" : "");
            }
            return false;
        }
        VkClearValue clear[VKR_RP_ATTACH];
        uint32_t n = 0;
        for (uint32_t i = 0; i < d->colorCount; i++) {
            clear[n++] = d->color[i].clear;
        }
        if (d->hasDepth) {
            clear[n++] = d->depth.clear;
        }
        VkRenderPassBeginInfo bi = {
            .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
            .renderPass = rp,
            .framebuffer = fb,
            /* the area's offset too: the framebuffer stays the attachments'
             * size (vk_cmd.c rhi_cmd_begin_render_pass) */
            .renderArea = {{(int32_t)d->areaX, (int32_t)d->areaY}, {d->areaW, d->areaH}},
            .clearValueCount = n,
            .pClearValues = n ? clear : NULL,
        };
        rhi_pass_crumb_phase(RHI_PASS_CRUMB_BEGINNING);
        vkCmdBeginRenderPass(c->cb, &bi, VK_SUBPASS_CONTENTS_INLINE);
        rhi_pass_crumb_phase(RHI_PASS_CRUMB_BEGUN);
        g_vkr.stats.passObjects++; /* of renderPasses (vk_cmd.c), the attempt's count */
        return true;
    }
    /* zeroed, and no pointer without an attachment: a driver that reads
     * past the count (one hypothesis for the Intel crash in
     * vkCmdBeginRendering, rhi_pass_row.h) finds null handles, not the
     * stack's leftovers */
    VkRenderingAttachmentInfo color[RHI_MAX_COLOR_TARGETS];
    memset(color, 0, sizeof(color));
    for (uint32_t i = 0; i < d->colorCount; i++) {
        const VkrPassAttach *a = &d->color[i];
        color[i] = (VkRenderingAttachmentInfo){
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .imageView = a->view,
            .imageLayout = a->layout,
            /* the in-pass resolve (rhi.h RhiColorAttachment.resolve): each
             * pixel the mean of its samples */
            .resolveMode = a->resolveView ? VK_RESOLVE_MODE_AVERAGE_BIT : VK_RESOLVE_MODE_NONE,
            .resolveImageView = a->resolveView,
            .resolveImageLayout = a->resolveView ? a->resolveLayout : VK_IMAGE_LAYOUT_UNDEFINED,
            .loadOp = a->load,
            .storeOp = a->store,
            .clearValue = a->clear,
        };
    }
    VkRenderingAttachmentInfo depth = {.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    VkRenderingAttachmentInfo stencil = {.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    if (d->hasDepth) {
        depth.imageView = d->depth.view;
        depth.imageLayout = d->depth.layout;
        depth.loadOp = d->depth.load;
        depth.storeOp = d->depth.store;
        depth.clearValue = d->depth.clear;
        if (d->hasStencil) {
            stencil = depth;
            stencil.loadOp = d->depth.stencilLoad;
            stencil.storeOp = d->depth.stencilStore;
        }
    }
    VkRenderingInfo ri = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea = {{(int32_t)d->areaX, (int32_t)d->areaY}, {d->areaW, d->areaH}},
        .layerCount = 1,
        .colorAttachmentCount = d->colorCount,
        .pColorAttachments = d->colorCount ? color : NULL,
        .pDepthAttachment = d->hasDepth ? &depth : NULL,
        .pStencilAttachment = d->hasStencil ? &stencil : NULL,
    };
    VKR_DRV(RHI_DRV_PASS, g_vkr.cmdBeginRendering(c->cb, &ri));
    rhi_pass_crumb_phase(RHI_PASS_CRUMB_BEGUN);
    return true;
}

void vkr_pass_end(VkrCmdList *c)
{
    if (g_vkr.legacyPasses) {
        vkCmdEndRenderPass(c->cb);
    } else {
        VKR_DRV(RHI_DRV_PASS, g_vkr.cmdEndRendering(c->cb));
    }
    rhi_pass_crumb_phase((VKR_D179_CRUMB(c, 1), RHI_PASS_CRUMB_ENDED));
}
