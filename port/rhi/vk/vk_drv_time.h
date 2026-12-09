/* vk_drv_time.h: the driver's recording time (docs/port/RHI.md "The
 * driver's recording time").
 *
 * The time the recording thread spends inside the driver's vkCmd* calls is
 * the part of the render thread's walk a thread of its own for the driver's
 * recording would take off it.  It is timed on one frame slot in
 * VKR_DRV_EVERY (rhi_wait_frame: vkr_drv_frame), and kept by kind in
 * RhiStats.driverNs and driverCalls (RHI_DRV_*, rhi.h).
 *
 * Every vkCmd* name below is volk's function pointer of the same name; the
 * macro of that name wraps the call in VKR_DRV, which inside its own
 * expansion is not expanded again (C's rule for a macro's own name), so
 * the call made is the pointer's, with the same arguments, timed or not.
 * Included after vk_internal.h by the files that record: vk_cmd.c,
 * vk_renderpass.c, vk_crumb.c, vk_dclock.c (vk_cmd.c's own barrier trace macro names
 * VKR_DRV itself, so vkCmdPipelineBarrier is left to it there:
 * VKR_DRV_OWN_BARRIER).  The calls through the device's own pointers
 * (g_vkr.cmdBeginRendering, g_vkr.cmdSetDepthTestEnable, ...) are wrapped
 * at their call sites.
 *
 * Untimed, a call costs one relaxed load and a branch.  Timed, two clock
 * reads (vkr_now_ns) and the sums; only on the thread that began the timed
 * slot (vkr_drv_mine), so the submit thread's list end, which may run
 * beside it, neither races on the sums nor counts. */
#ifndef ICO_VK_DRV_TIME_H
#define ICO_VK_DRV_TIME_H

#include <stdbool.h>
#include <stdint.h>

/* one frame slot timed in this many (the first after each rhi_init among
 * them) */
#define VKR_DRV_EVERY 8u
/* the empty spans each timed slot measures the timer's own cost with */
#define VKR_DRV_TIMER_SPANS 16u

/* the timing thread's token while a slot is timed, 0 otherwise (written by
 * the recording thread at rhi_wait_frame, read by any) */
extern uint32_t g_vkrDrvTimed;

/* the calling thread began the timed slot */
bool vkr_drv_mine(void);
/* a call of kind (RHI_DRV_*) that began at t0 (vkr_now_ns) has returned */
void vkr_drv_add(uint32_t kind, uint64_t t0);
/* rhi_wait_frame's: the slot of frame frameIndex begins on this thread */
void vkr_drv_frame(uint64_t frameIndex);
/* rhi_init's and the frames' shutdown: nothing timed */
void vkr_drv_reset(void);

#define VKR_DRV(kind, call)                                                                        \
    do {                                                                                           \
        if (__builtin_expect(__atomic_load_n(&g_vkrDrvTimed, __ATOMIC_RELAXED) != 0u, 0) &&        \
            vkr_drv_mine()) {                                                                      \
            const uint64_t vkrDrvT0_ = vkr_now_ns();                                               \
            call;                                                                                  \
            vkr_drv_add((kind), vkrDrvT0_);                                                        \
        } else {                                                                                   \
            call;                                                                                  \
        }                                                                                          \
    } while (0)

/* the draws */
#define vkCmdDraw(...) VKR_DRV(RHI_DRV_DRAW, vkCmdDraw(__VA_ARGS__))
#define vkCmdDrawIndexed(...) VKR_DRV(RHI_DRV_DRAW, vkCmdDrawIndexed(__VA_ARGS__))
/* the pipeline binds */
#define vkCmdBindPipeline(...) VKR_DRV(RHI_DRV_PIPELINE, vkCmdBindPipeline(__VA_ARGS__))
/* the descriptor set binds */
#define vkCmdBindDescriptorSets(...) VKR_DRV(RHI_DRV_SETS, vkCmdBindDescriptorSets(__VA_ARGS__))
/* state */
#define vkCmdSetViewport(...) VKR_DRV(RHI_DRV_STATE, vkCmdSetViewport(__VA_ARGS__))
#define vkCmdSetScissor(...) VKR_DRV(RHI_DRV_STATE, vkCmdSetScissor(__VA_ARGS__))
#define vkCmdSetStencilReference(...) VKR_DRV(RHI_DRV_STATE, vkCmdSetStencilReference(__VA_ARGS__))
#define vkCmdSetDepthBounds(...) VKR_DRV(RHI_DRV_STATE, vkCmdSetDepthBounds(__VA_ARGS__))
#define vkCmdSetBlendConstants(...) VKR_DRV(RHI_DRV_STATE, vkCmdSetBlendConstants(__VA_ARGS__))
#define vkCmdBindVertexBuffers(...) VKR_DRV(RHI_DRV_STATE, vkCmdBindVertexBuffers(__VA_ARGS__))
#define vkCmdBindIndexBuffer(...) VKR_DRV(RHI_DRV_STATE, vkCmdBindIndexBuffer(__VA_ARGS__))
/* the passes */
#define vkCmdBeginRenderPass(...) VKR_DRV(RHI_DRV_PASS, vkCmdBeginRenderPass(__VA_ARGS__))
#define vkCmdEndRenderPass(...) VKR_DRV(RHI_DRV_PASS, vkCmdEndRenderPass(__VA_ARGS__))
/* the barriers */
#ifndef VKR_DRV_OWN_BARRIER
#define vkCmdPipelineBarrier(...) VKR_DRV(RHI_DRV_BARRIER, vkCmdPipelineBarrier(__VA_ARGS__))
#endif
/* copies, clears, fills, resolves, dispatches */
#define vkCmdCopyBuffer(...) VKR_DRV(RHI_DRV_COPY, vkCmdCopyBuffer(__VA_ARGS__))
#define vkCmdCopyBufferToImage(...) VKR_DRV(RHI_DRV_COPY, vkCmdCopyBufferToImage(__VA_ARGS__))
#define vkCmdCopyImage(...) VKR_DRV(RHI_DRV_COPY, vkCmdCopyImage(__VA_ARGS__))
#define vkCmdCopyImageToBuffer(...) VKR_DRV(RHI_DRV_COPY, vkCmdCopyImageToBuffer(__VA_ARGS__))
#define vkCmdResolveImage(...) VKR_DRV(RHI_DRV_COPY, vkCmdResolveImage(__VA_ARGS__))
#define vkCmdFillBuffer(...) VKR_DRV(RHI_DRV_COPY, vkCmdFillBuffer(__VA_ARGS__))
#define vkCmdClearColorImage(...) VKR_DRV(RHI_DRV_COPY, vkCmdClearColorImage(__VA_ARGS__))
#define vkCmdClearDepthStencilImage(...)                                                           \
    VKR_DRV(RHI_DRV_COPY, vkCmdClearDepthStencilImage(__VA_ARGS__))
#define vkCmdDispatch(...) VKR_DRV(RHI_DRV_COPY, vkCmdDispatch(__VA_ARGS__))
/* other */
#define vkCmdResetQueryPool(...) VKR_DRV(RHI_DRV_OTHER, vkCmdResetQueryPool(__VA_ARGS__))
#define vkCmdWriteTimestamp(...) VKR_DRV(RHI_DRV_OTHER, vkCmdWriteTimestamp(__VA_ARGS__))
#define vkCmdBeginQuery(...) VKR_DRV(RHI_DRV_OTHER, vkCmdBeginQuery(__VA_ARGS__))
#define vkCmdEndQuery(...) VKR_DRV(RHI_DRV_OTHER, vkCmdEndQuery(__VA_ARGS__))
#define vkCmdBeginDebugUtilsLabelEXT(...)                                                          \
    VKR_DRV(RHI_DRV_OTHER, vkCmdBeginDebugUtilsLabelEXT(__VA_ARGS__))
#define vkCmdEndDebugUtilsLabelEXT(...)                                                            \
    VKR_DRV(RHI_DRV_OTHER, vkCmdEndDebugUtilsLabelEXT(__VA_ARGS__))

#endif /* ICO_VK_DRV_TIME_H */
