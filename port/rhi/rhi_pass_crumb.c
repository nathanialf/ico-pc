/* rhi_pass_crumb.c: the render pass a backend last began (rhi_pass_crumb.h). */
#include "rhi_pass_crumb.h"
#include <stdio.h>
#include <string.h>

static RhiPassCrumb s_crumb;

void rhi_pass_crumb_begin(const RhiPassCrumb *c)
{
    if (c == NULL) {
        return;
    }
    s_crumb = *c;
    s_crumb.phase = RHI_PASS_CRUMB_BEGINNING;
}

void rhi_pass_crumb_phase(RhiPassCrumbPhase phase)
{
    if (s_crumb.seq != 0) {
        s_crumb.phase = (uint8_t)phase;
    }
}

const RhiPassCrumb *rhi_pass_crumb_last(void)
{
    return &s_crumb;
}

void rhi_pass_crumb_reset(void)
{
    memset(&s_crumb, 0, sizeof(s_crumb));
}

/* snprintf's length kept within the buffer: the place the next part goes */
static size_t at(int r, size_t used, size_t n)
{
    if (r < 0) {
        return used;
    }
    const size_t next = used + (size_t)r;
    return next < n ? next : (n > 0 ? n - 1u : 0u);
}

int rhi_pass_crumb_format(const RhiPassCrumb *c, char *out, size_t n)
{
    if (out == NULL || n == 0 || c == NULL) {
        return 0;
    }
    static const char *const phases[] = {
        "no pass begun",
        "inside the driver's begin call (a crash here is in the begin)",
        "begun (its draws were being recorded)",
        "ended",
        ("making its VkRenderPass or framebuffer (a crash here is in vkCreateRenderPass or "
         "vkCreateFramebuffer, before the begin)"),
        "not begun: no VkRenderPass or framebuffer could be made (its draws skipped)",
    };
    const char *phase = c->phase < sizeof phases / sizeof phases[0] ? phases[c->phase] : "?";
    size_t u = 0;
    int total = 0;
    int r = snprintf(out, n,
                     "the last render pass begun: #%llu (the renderer's pass ring %llu), %s, "
                     "%u colour",
                     (unsigned long long)c->seq, (unsigned long long)c->marker,
                     c->legacy ? "a VkRenderPass (vkCmdBeginRenderPass)"
                               : "dynamic rendering (vkCmdBeginRendering)",
                     c->colorCount);
    total += r > 0 ? r : 0;
    u = at(r, u, n);
    const uint32_t colors =
        c->colorCount < RHI_PASS_CRUMB_COLORS ? c->colorCount : RHI_PASS_CRUMB_COLORS;
    for (uint32_t i = 0; i < colors; i++) {
        r = snprintf(out + u, n - u, "%sformat %u %ux%u%s", i == 0 ? " (" : ", ", c->colorFormat[i],
                     c->colorW[i], c->colorH[i], (c->viewMissing >> i) & 1u ? " NO VIEW" : "");
        total += r > 0 ? r : 0;
        u = at(r, u, n);
    }
    if (colors) {
        r = snprintf(out + u, n - u, ")");
        total += r > 0 ? r : 0;
        u = at(r, u, n);
    }
    if (c->depthFormat != 0) {
        r = snprintf(out + u, n - u, ", depth format %u (layout %u%s%s%s)", c->depthFormat,
                     c->depthLayout, c->hasStencil ? ", stencil" : "",
                     c->readOnlyDepth ? ", read-only" : "",
                     (c->viewMissing & 0x80u) ? ", NO VIEW" : "");
    } else {
        r = snprintf(out + u, n - u, ", no depth");
    }
    total += r > 0 ? r : 0;
    u = at(r, u, n);
    r = snprintf(out + u, n - u, ", area %u,%u %ux%u, framebuffer %ux%u; %s", c->areaX, c->areaY,
                 c->areaW, c->areaH, c->fbW, c->fbH, phase);
    total += r > 0 ? r : 0;
    (void)at(r, u, n);
    return total;
}

RhiCmdCrumb g_rhiCmdCrumb[RHI_CMD_CRUMBS];
uint32_t g_rhiCmdCrumbSeq;

void rhi_cmd_crumb_reset(void)
{
    memset(g_rhiCmdCrumb, 0, sizeof(g_rhiCmdCrumb));
    g_rhiCmdCrumbSeq = 0;
}

int rhi_cmd_crumb_format(char *out, size_t n)
{
    if (out == NULL || n == 0) {
        return 0;
    }
    out[0] = '\0';
    /* the ring's entries, newest first (by their own numbers: a slot a
       moment stale is shown as it is) */
    RhiCmdCrumb e[RHI_CMD_CRUMBS];
    memcpy(e, g_rhiCmdCrumb, sizeof(e));
    uint32_t order[RHI_CMD_CRUMBS], k = 0;
    for (uint32_t i = 0; i < RHI_CMD_CRUMBS; i++) {
        if (e[i].seq != 0) {
            order[k++] = i;
        }
    }
    if (k == 0) {
        return 0;
    }
    for (uint32_t i = 1; i < k; i++) {
        for (uint32_t j = i; j > 0 && e[order[j]].seq > e[order[j - 1]].seq; j--) {
            const uint32_t x = order[j];
            order[j] = order[j - 1];
            order[j - 1] = x;
        }
    }
    size_t u = 0;
    int total = 0;
    int r = snprintf(out, n, "the last Vulkan commands recorded, newest first:");
    total += r > 0 ? r : 0;
    u = at(r, u, n);
    for (uint32_t i = 0; i < k; i++) {
        const RhiCmdCrumb *c = &e[order[i]];
        char what[96];
        switch (c->op) {
        case RHI_CMD_CRUMB_BIND_PIPELINE:
            snprintf(what, sizeof what, "vkCmdBindPipeline (%s)", c->a ? "compute" : "graphics");
            break;
        case RHI_CMD_CRUMB_BIND_SETS:
            snprintf(what, sizeof what, "vkCmdBindDescriptorSets (sets %u to %u, dirty 0x%x)", c->a,
                     c->a + (c->b ? c->b - 1u : 0u), c->c);
            break;
        case RHI_CMD_CRUMB_BARRIER:
            snprintf(what, sizeof what, "vkCmdPipelineBarrier (stages 0x%x to 0x%x, %u images)",
                     c->a, c->b, c->c);
            break;
        case RHI_CMD_CRUMB_DRAW:
            snprintf(what, sizeof what, "vkCmdDraw (%u vertices from %u, %u instances)", c->a, c->b,
                     c->c);
            break;
        case RHI_CMD_CRUMB_DRAW_INDEXED:
            snprintf(what, sizeof what, "vkCmdDrawIndexed (%u indices from %u, %u instances)", c->a,
                     c->b, c->c);
            break;
        case RHI_CMD_CRUMB_DISPATCH:
            snprintf(what, sizeof what, "vkCmdDispatch (%ux%u groups, sets not held 0x%x)", c->a,
                     c->b, c->c);
            break;
        case RHI_CMD_CRUMB_COPY_BUFFER:
            snprintf(what, sizeof what, "vkCmdCopyBuffer (%u bytes)", c->a);
            break;
        case RHI_CMD_CRUMB_COPY_BUFFER_TEXTURE:
            snprintf(what, sizeof what, "vkCmdCopyBufferToImage (%ux%u)", c->a, c->b);
            break;
        case RHI_CMD_CRUMB_COPY_TEXTURE:
            snprintf(what, sizeof what, "vkCmdCopyImage (%ux%u)", c->a, c->b);
            break;
        case RHI_CMD_CRUMB_COPY_TEXTURE_BUFFER:
            snprintf(what, sizeof what, "vkCmdCopyImageToBuffer (%ux%u)", c->a, c->b);
            break;
        case RHI_CMD_CRUMB_RESOLVE:
            snprintf(what, sizeof what, "vkCmdResolveImage (%ux%u)", c->a, c->b);
            break;
        case RHI_CMD_CRUMB_END:
            snprintf(what, sizeof what, "vkEndCommandBuffer");
            break;
        case RHI_CMD_CRUMB_SUBMIT:
            snprintf(what, sizeof what, "inside vkQueueSubmit (a crash here is in the submission)");
            break;
        case RHI_CMD_CRUMB_SUBMITTED:
            snprintf(what, sizeof what, "vkQueueSubmit returned");
            break;
        default:
            snprintf(what, sizeof what, "command %u", c->op);
            break;
        }
        r = c->pipeline ? snprintf(out + u, n - u, "%s #%u %s, pipeline %08x", i ? ";" : "", c->seq,
                                   what, c->pipeline)
                        : snprintf(out + u, n - u, "%s #%u %s", i ? ";" : "", c->seq, what);
        total += r > 0 ? r : 0;
        u = at(r, u, n);
    }
    return total;
}
