/* rhi_bind_cache.h: the bind cache's off switch, shared by every backend
 * (docs/port/RHI.md "The bind cache").  No graphics header: each backend
 * library compiles rhi_bind_cache.c (a static library member, taken once),
 * so the replay tool and the tests read the same switch.
 *
 * ICO_RHI_BIND_CACHE=0 (also false, off, no), which [dev] bind_cache =
 * false exports (port/platform/host_config.c dev_env), turns off every skip
 * of a bind or a state set that asks for what a command list already holds:
 * the pipeline, the bind groups and their offsets, the viewport, the
 * scissor, the vertex and index buffers, the stencil reference and the
 * blend constant, the dynamic depth and blend commands found in force, and
 * the objects a Direct3D 11 pipeline change leaves set.  Off, every bind is
 * recorded as given (a pipeline bind on Vulkan binds every descriptor set
 * again, whatever the layouts share), so a device whose driver mishandles a
 * kept binding can be bisected without a build.  Read once from the
 * environment, at the backend's rhi_init (the start-up line) before any
 * list is recorded. */
#ifndef PORT_RHI_RHI_BIND_CACHE_H
#define PORT_RHI_RHI_BIND_CACHE_H

#include <stdbool.h>

/* true (the default) unless ICO_RHI_BIND_CACHE says 0, false, off or no */
bool rhi_bind_cache_enabled(void);

/* the start-up line's words after "bind cache: ": "on", or "off ([dev]
 * bind_cache = false, ICO_RHI_BIND_CACHE=0)" */
const char *rhi_bind_cache_words(void);

/* The sets bound together (Vulkan, vk_cmd.c vkr_flush_bind_groups): at a
 * draw, a run of consecutive descriptor set slots whose sets changed since
 * the last draw is bound by one vkCmdBindDescriptorSets (firstSet the run's
 * first slot, its sets in order, their dynamic offsets one set after the
 * other), not one call a slot.  Vulkan defines the one call as the calls
 * one a set (the sets and offsets in force at the draw are the same), so the
 * picture is the same byte for byte; what goes is the driver's work of the
 * calls it saves.  On (the default) unless:
 *   ICO_RHI_BIND_JOIN=0 (also false, off, no): the tests' A/B, one call a
 *     slot as before;
 *   ICO_LOSS_ROW above 0: a start after one that lost the graphics device
 *     (port/platform/diag_host.c's count, the loss ladder: every attempt off
 *     for that start, nothing written to the settings);
 *   the rc bench's variant (rhi_bind_join_force).
 * ICO_RHI_BIND_JOIN=sabotage: on, and every draw's call that binds two
 * sets or more from slot 0 gives slot 0's dynamic offsets as 0 (the
 * renderer's FrameCB read from the ring's start: the tests' mutation, the
 * picture must differ).  Read once at the first ask (the backend's
 * start-up line), the force read at every one. */
bool rhi_bind_join_enabled(void);
/* the tests' sabotage above is on (rhi_bind_join_enabled is then true) */
bool rhi_bind_join_sabotage(void);
/* the rc bench (port/render/rd_bench.c): 1 on, 0 off, -1 the start's
 * choice again; the choice in force before the call (1 or 0).  Called with
 * no command list recording */
int rhi_bind_join_force(int on);
/* the start-up line's words after "descriptor sets bound together: " */
const char *rhi_bind_join_words(void);

/* The driver's recording time's hold (Vulkan, vk_drv_time.h): held, no
 * frame slot is timed (rhi_wait_frame's choice of one slot in
 * VKR_DRV_EVERY sees none), so every vkCmd* call takes the untimed branch
 * as it did before the timing existed; the calls and their arguments are
 * the same either way, only the clock reads around them go.  For a release
 * candidate's cut watch bisect (port/render/rd_live_flick.c): 1 held, 0
 * not (the default); the hold before the call.  Read at each slot's
 * choice; another backend times nothing and ignores it. */
int rhi_drv_time_hold(int hold);
bool rhi_drv_time_held(void);

#endif /* PORT_RHI_RHI_BIND_CACHE_H */
