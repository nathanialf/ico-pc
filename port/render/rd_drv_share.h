/* rd_drv_share.h: the driver's recording time on the render thread, in the
 * 10 s block and the replay tool's stats (docs/port/RHI.md "The driver's
 * recording time"; docs/port/DISPLAY_STATS.md).
 *
 * The Vulkan backend times its vkCmd* calls on one picture in
 * VKR_DRV_EVERY (RhiStats.driverNs, driverCalls by RHI_DRV_* kind,
 * port/rhi/vk/vk_drv_time.h).  That time is what a thread of its own for
 * the driver's recording would take off the render thread's walk: the
 * calls themselves, not the port's work around them (the bind cache, the
 * hazard record, the counts), which would stay on the walk.  The block
 * says it a picture, by kind, with the timer's own cost (measured in the
 * same pictures) taken off.  Counting only. */
#ifndef ICO_RD_DRV_SHARE_H
#define ICO_RD_DRV_SHARE_H

#include <stddef.h>
#include <stdint.h>

#include "rhi.h"

typedef struct RdDrvSums {
    uint64_t ns[RHI_DRV_KINDS], calls[RHI_DRV_KINDS];
    uint64_t frames, seen, timerNs, timerSpans;
} RdDrvSums;

/* now less base (two RhiStats reads, base the earlier) */
void rd_drv_sums_of(RdDrvSums *out, const RhiStats *now, const RhiStats *base);

/* The words: "the driver's recording on the render thread 6.10 ms a picture
 * (timed on 21 of 172 pictures; 3912 calls a picture, 1.51 us a call, the
 * timer's own 0.05 us a call taken off): draws 2.95 (722 calls), ...; what
 * a thread of its own for the driver's recording would take off the render
 * thread".  Nothing (0) when no picture was seen; "the driver's recording on
 * the render thread: none of the N pictures timed" when none was timed.  Returns the length written (snprintf's, cut to fit). */
size_t rd_drv_words(char *out, size_t n, const RdDrvSums *s);

/* rd__perf_end's (the render thread): a replay's change of the counts */
void rd__drv_note(const RhiStats *now, const RhiStats *last);
/* rd_perf_backend_text's (the log thread): "; " and the words for the
 * block's sums at out + *at, then the sums cleared */
void rd__drv_block(char *out, size_t n, size_t *at);

#endif /* ICO_RD_DRV_SHARE_H */
