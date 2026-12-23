/* rhi_patience.h: how long a call into an OpenGL driver, or a fence, may
 * take before the time alone is taken as a driver that is gone (issue 243).
 *
 * The rule is the GPU hang limit (port/platform/gpu_hang.h, 15 s by
 * default): a real hang must be found soon.  It is stretched only where
 * this run has evidence of a driver that is slow and alive:
 *   - the device compiles a program at its first draw, on the other side of
 *     a virtual graphics device (gl/gl_warm.c: Mesa's virgl, ChromeOS's
 *     Linux), where a call or a fence behind such a draw takes as long as
 *     the compile (22 s in one call on a two-core Chromebook, after which the
 *     driver went on): RHI_PATIENCE_LIMITS times the hang limit;
 *   - a wait longer than the hang limit came back a short while ago:
 *     RHI_PATIENCE_LIMITS times that wait,
 * the larger of the two, and never more than RHI_PATIENCE_MOST_NS (or the
 * first where that is more), so a dead driver is found in bounded time
 * whatever came before.  A hang limit of 0 (off) gives 0, no limit.
 *
 * The evidence of the second kind goes: when the device goes or another
 * starts (rhi_patience_device), when the start is over
 * (rhi_patience_forget), and after RHI_PATIENCE_QUICK pictures in a row that
 * each took under a second (rhi_patience_picture).
 *
 * One record for the process, written by the backend's waits
 * (gl/gl_device.c, gl/gl_warm.c, gl/gl_compile.c) and the watchdog (a
 * picture that came back), read by both: any thread. */
#ifndef PORT_RHI_RHI_PATIENCE_H
#define PORT_RHI_RHI_PATIENCE_H

#include <stdbool.h>
#include <stdint.h>

#define RHI_PATIENCE_LIMITS 4u
#define RHI_PATIENCE_MOST_NS 600000000000ull
#define RHI_PATIENCE_QUICK 300u

/* the rule alone: hangNs the GPU hang limit, late the device compiles at a
 * first draw, longestNs the longest recent wait that came back */
uint64_t rhi_patience_rule(uint64_t hangNs, bool late, uint64_t longestNs);
/* the rule with this run's record */
uint64_t rhi_patience_ns(uint64_t hangNs);
/* whether this run has the evidence above: the rule stretches the limit (a
 * device that compiles at a first draw has it with the limit off too) */
bool rhi_patience_alive(uint64_t hangNs);
/* an OpenGL device starts (late as above) or goes (false): the record
 * begins again */
void rhi_patience_device(bool late);
bool rhi_patience_late(void);
/* a wait of ns that came back */
void rhi_patience_note(uint64_t ns);
uint64_t rhi_patience_longest(void);
/* the waits so far no longer count (the start is over) */
void rhi_patience_forget(void);
/* a picture was presented, ns after the one before it */
void rhi_patience_picture(uint64_t ns);

/* A call the backend expects to block (a pipeline's first draw, gl_warm.c):
 * begin and end around it, on the calling thread; rhi_patience_call returns
 * the number of the one in progress, 0 for none, for the watchdog, which
 * ends the run as a graphics hang when one outlasts its time: neither the
 * start nor a pipeline's creation is under its other limits. */
void rhi_patience_call_begin(const char *what);
void rhi_patience_call_end(void);
uint64_t rhi_patience_call(void);
/* fn told of each on its thread: what (the pipeline's two programs) as it
 * begins, NULL as it ends (the start-up activity file's note); NULL: none */
void rhi_patience_on_call(void (*fn)(const char *what));

/* A command recorded: the driver's call before it came back.  Hundreds of
 * calls that each take a while (190 textures sent in 15.7 s on that
 * Chromebook) are a driver at work, whatever their sum, so the watchdog's
 * count for one call begins again at each change of this number; the
 * picture's own total does not (diag_patience.h).  0 and unchanged where the
 * backend counts none.  The recording thread's. */
void rhi_patience_returned(void);
uint64_t rhi_patience_returns(void);

#endif /* PORT_RHI_RHI_PATIENCE_H */
