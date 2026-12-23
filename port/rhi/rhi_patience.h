/* rhi_patience.h: how long a call into a graphics driver, or a fence, may
 * take on OpenGL before the time alone is taken as a driver that is gone
 * (issue 243).
 *
 * OpenGL's drivers finish a program's compile where they choose: many at
 * its first draw, and a virtual graphics device (Mesa's virgl, ChromeOS's
 * Linux) on the other side of the machine, where neither the link status
 * nor GL_COMPLETION_STATUS_KHR tells of it.  A call or a fence behind such
 * a draw then takes as long as the compile: 22 s in one call on a
 * two-core Chromebook, after which the driver went on.  The GPU hang limit
 * (port/platform/gpu_hang.h, 15 s by default) took that for a hang.
 *
 * So on OpenGL a wait is given:
 *   RHI_PATIENCE_LIMITS times the hang limit (60 s by default: twice the
 *   watchdog's time, what the game gives a new Main tick), or
 *   RHI_PATIENCE_LIMITS times the longest wait of this run that did come
 *   back, when that is more: the driver's own measured pace,
 * and never more than RHI_PATIENCE_MOST_NS (or the first of the two where
 * that is more): a dead driver is found in bounded time whatever came
 * before.  A hang limit of 0 (off) gives 0, no limit.
 *
 * The record is the process's (the device's restart keeps it), written by
 * the backend's waits (gl/gl_device.c, gl/gl_warm.c) and the watchdog
 * (a picture that came back), read by both: any thread. */
#ifndef PORT_RHI_RHI_PATIENCE_H
#define PORT_RHI_RHI_PATIENCE_H

#include <stdint.h>

#define RHI_PATIENCE_LIMITS 4u
#define RHI_PATIENCE_MOST_NS 600000000000ull

/* the rule alone: hangNs the GPU hang limit, longestNs the longest wait
 * that came back */
uint64_t rhi_patience_rule(uint64_t hangNs, uint64_t longestNs);
/* the rule with this run's record */
uint64_t rhi_patience_ns(uint64_t hangNs);
/* a wait of ns that came back */
void rhi_patience_note(uint64_t ns);
uint64_t rhi_patience_longest(void);
/* the record forgotten (the tests) */
void rhi_patience_reset(void);

#endif /* PORT_RHI_RHI_PATIENCE_H */
