/*
 * port/platform/count_since.h
 *
 * A running count read against the value taken at a span's start, for the
 * window's lines (the slow step's and the late step's texture decodes and
 * pipelines created, the 10 s block's frame numbers: window_host.c,
 * window_lines.c).  The renderer's counters start again from 0 when the
 * renderer is made again (Options > Graphics > Apply, a restart in place:
 * rd_shutdown and rd_init), so a count below the span's start means the
 * counter started again inside the span: what it counted since is the count
 * itself, not the unsigned difference (issue 233: "4294965789 texture
 * decodes, 4294966744 pipelines created" and "4294966438 frame numbers"
 * after a switch to OpenGL).
 */
#ifndef PORT_PLATFORM_COUNT_SINCE_H
#define PORT_PLATFORM_COUNT_SINCE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* now less start; now itself when the counter started again (now < start) */
static inline uint32_t ico_count_since(uint32_t now, uint32_t start)
{
    return now >= start ? now - start : now;
}

#ifdef __cplusplus
}
#endif

#endif /* PORT_PLATFORM_COUNT_SINCE_H */
