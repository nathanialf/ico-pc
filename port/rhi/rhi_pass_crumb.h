/* rhi_pass_crumb.h: the render pass a backend last began, for the crash
 * report.  No graphics header: built into its own library (ico_pass_crumb),
 * which the Vulkan backend writes and the platform's crash report
 * (port/platform/diag_host.c report_crash_block) reads, and tested on every
 * host (port/rhi/test/rhi_vk_pass_crumb_test.c).
 *
 * Before the driver's begin call (vk_renderpass.c vkr_pass_begin) the
 * backend stores the pass's shape: its colour count, formats and views,
 * its depth and stencil, its area and framebuffer size, the path
 * (dynamic rendering or a VkRenderPass), the pass's number and the
 * renderer's last checkpoint marker (its pass ring's sequence number,
 * port/render/rd_passring.h); after the call returns it marks the pass
 * begun, at its end ended.  A crash inside the driver's begin
 * (issue 123's Intel HD 530 report: igvk64.dll in vkCmdBeginRendering) then
 * names the pass in the report: "inside the driver's begin call".
 *
 * Plain stores on the recording thread, read by the crash report on any
 * thread: a few bytes may be a moment stale, which is fine for a report. */
#ifndef PORT_RHI_RHI_PASS_CRUMB_H
#define PORT_RHI_RHI_PASS_CRUMB_H

#include <stddef.h>
#include <stdint.h>

#define RHI_PASS_CRUMB_COLORS 8u

typedef enum RhiPassCrumbPhase {
    RHI_PASS_CRUMB_NONE = 0,  /* no pass begun yet */
    RHI_PASS_CRUMB_BEGINNING, /* inside the driver's begin call */
    RHI_PASS_CRUMB_BEGUN,     /* begun: its draws are being recorded */
    RHI_PASS_CRUMB_ENDED,     /* ended */
    /* the VkRenderPass path: making or finding the pass's VkRenderPass and
     * VkFramebuffer (vkCreateRenderPass, vkCreateFramebuffer), before the
     * driver's begin call */
    RHI_PASS_CRUMB_OBJECTS,
    /* the VkRenderPass path: no VkRenderPass or framebuffer could be made,
     * the pass not begun (its draws skipped) */
    RHI_PASS_CRUMB_FAILED
} RhiPassCrumbPhase;

typedef struct RhiPassCrumb {
    uint64_t seq;    /* passes begun on this device, 1, 2, ... */
    uint64_t marker; /* the last checkpoint marker before the begin, 0: none */
    uint32_t colorCount;
    uint32_t colorFormat[RHI_PASS_CRUMB_COLORS]; /* the backend's numbers (VkFormat) */
    uint32_t colorW[RHI_PASS_CRUMB_COLORS], colorH[RHI_PASS_CRUMB_COLORS];
    uint32_t depthFormat; /* 0: no depth attachment */
    uint32_t depthLayout; /* the backend's number (VkImageLayout) */
    uint32_t areaX, areaY, areaW, areaH;
    uint32_t fbW, fbH;
    uint8_t hasStencil, readOnlyDepth;
    uint8_t stencilNone; /* the stencil neither loaded nor stored (stencilUntouched taken) */
    uint8_t legacy;      /* 1: a VkRenderPass (vkCmdBeginRenderPass), 0: dynamic rendering */
    uint8_t viewMissing; /* bit i: colour i without a view; bit 7: the depth's */
    uint8_t phase;       /* RhiPassCrumbPhase */
} RhiPassCrumb;

/* the pass about to be begun (copied; its phase set to BEGINNING) */
void rhi_pass_crumb_begin(const RhiPassCrumb *c);
/* the last pass's phase */
void rhi_pass_crumb_phase(RhiPassCrumbPhase phase);
/* the last pass stored (seq 0: none), and the store forgotten (a new device) */
const RhiPassCrumb *rhi_pass_crumb_last(void);
void rhi_pass_crumb_reset(void);
/* the pass as one line (no newline): "the last render pass begun: #<seq>
 * (the renderer's pass ring <marker>), <path>, <n> colour (format <f>
 * <w>x<h>[ NO VIEW], ...), depth format <f> (layout <l>[, stencil][,
 * read-only][, NO VIEW]) | no depth, area <x>,<y> <w>x<h>, framebuffer
 * <w>x<h>; <phase>"; the length written, as snprintf */
int rhi_pass_crumb_format(const RhiPassCrumb *c, char *out, size_t n);

/* The last Vulkan commands recorded, for the same crash report: a ring of
 * RHI_CMD_CRUMBS entries, each stored before the driver's call (vk_cmd.c:
 * the pipeline binds, the descriptor set binds, the pipeline barriers, the
 * draws, the dispatches, the copies, the list's end and its submission,
 * which is marked again once the driver returns).  A crash inside a call
 * then names it: the newest entry.  rhi_cmd_crumb is plain stores (the
 * entry's six words and the sequence number), no formatting, no lock, no
 * system call, in every build; the report formats them (rhi_cmd_crumb_format).
 * Several recording threads may interleave their entries: the sequence
 * numbers say the order the stores were made in. */
#define RHI_CMD_CRUMBS 8u /* a power of two */

typedef enum RhiCmdCrumbOp {
    RHI_CMD_CRUMB_NONE = 0,
    RHI_CMD_CRUMB_BIND_PIPELINE, /* a: the bind point (0 graphics, 1 compute) */
    RHI_CMD_CRUMB_BIND_SETS,     /* a: the first set, b: the sets in the call, c: the dirty mask */
    RHI_CMD_CRUMB_BARRIER,       /* a: the source stages, b: the destination stages, c: images */
    RHI_CMD_CRUMB_DRAW,          /* a: the vertex count, b: the first vertex, c: instances */
    RHI_CMD_CRUMB_DRAW_INDEXED,  /* a: the index count, b: the first index, c: instances */
    RHI_CMD_CRUMB_DISPATCH,      /* a, b: the groups x and y; c: the sets the layout has and
                                    the list does not hold (a mask) */
    RHI_CMD_CRUMB_COPY_BUFFER,   /* a: the bytes */
    RHI_CMD_CRUMB_COPY_BUFFER_TEXTURE,
    RHI_CMD_CRUMB_COPY_TEXTURE,
    RHI_CMD_CRUMB_COPY_TEXTURE_BUFFER,
    RHI_CMD_CRUMB_RESOLVE,
    RHI_CMD_CRUMB_END,       /* vkEndCommandBuffer */
    RHI_CMD_CRUMB_SUBMIT,    /* inside vkQueueSubmit (a crash here is in the submission) */
    RHI_CMD_CRUMB_SUBMITTED, /* vkQueueSubmit returned */
    RHI_CMD_CRUMB_OPS
} RhiCmdCrumbOp;

typedef struct RhiCmdCrumb {
    uint32_t seq;      /* the store's number, 1, 2, ... (0: an empty slot) */
    uint32_t op;       /* RhiCmdCrumbOp */
    uint32_t pipeline; /* the list's bound pipeline (its RHI id), 0: none */
    uint32_t a, b, c;
} RhiCmdCrumb;

extern RhiCmdCrumb g_rhiCmdCrumb[RHI_CMD_CRUMBS];
extern uint32_t g_rhiCmdCrumbSeq;

static inline void rhi_cmd_crumb(uint32_t op, uint32_t pipeline, uint32_t a, uint32_t b, uint32_t c)
{
    const uint32_t s = ++g_rhiCmdCrumbSeq;
    RhiCmdCrumb *e = &g_rhiCmdCrumb[s & (RHI_CMD_CRUMBS - 1u)];
    e->op = op;
    e->pipeline = pipeline;
    e->a = a;
    e->b = b;
    e->c = c;
    e->seq = s;
}

/* the ring forgotten (a new device) */
void rhi_cmd_crumb_reset(void);
/* the ring as one line (no newline), newest first: "the last Vulkan commands recorded, newest
 * first: #<seq> <call> <its words>, pipeline <id>; #<seq> ..."; nothing written (0) when no
 * command was stored; the length written, as snprintf */
int rhi_cmd_crumb_format(char *out, size_t n);

#endif /* PORT_RHI_RHI_PASS_CRUMB_H */
