/* rd_present_parts.c: rd_present_parts.h. */
#include "rd_present_parts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"

static double s_readMs;

bool rd_long_wait_due(double ms, unsigned *n)
{
    if (!(ms > RD_LONG_WAIT_MS)) {
        return false;
    }
    ++*n;
    return *n <= 8u || *n % 100u == 0u;
}

int rd_present_parts_text(const RdPresentParts *p, unsigned n, char *buf, size_t size)
{
    char how[128], kept[128] = "";
    if (p->split) {
        const double after = p->finishMs - p->beforeMs - p->callMs;
        snprintf(how, sizeof(how),
                 "the copy to the window %.1f, the swap %.1f, the calls after "
                 "it %.1f",
                 p->beforeMs, p->callMs, after > 0.0 ? after : 0.0);
    } else {
        snprintf(how, sizeof(how), "the present call and what is round it %.1f", p->finishMs);
    }
    if (p->readMs > 0.0) {
        snprintf(kept, sizeof(kept), ", %.1f of them reads of the GPU's memory", p->readMs);
    }
    return snprintf(buf, size,
                    "a present held the thread that draws %.1f ms (number %u this run): %s; the "
                    "pictures kept or written after it %.1f%s",
                    p->finishMs + p->keptMs, n, how, p->keptMs, kept);
}

void rd__long_read(double ms, const char *who, uint32_t w, uint32_t h)
{
    static unsigned s_n;
    s_readMs += ms;
    if (rd_long_wait_due(ms, &s_n)) {
        rd__log("a read of the GPU's memory held the thread that draws %.1f ms: %s, %ux%u "
                "(number %u this run)",
                ms, who, w, h, s_n);
    }
}

double rd__read_ms_total(void)
{
    return s_readMs;
}

void rd__present_parts(double finishMs, double keptMs, double readMs)
{
    static unsigned s_n;
    if (!rd_long_wait_due(finishMs + keptMs, &s_n)) {
        return;
    }
    RhiPresentSplit sp;
    memset(&sp, 0, sizeof(sp));
    const bool split = g_rd.hasDevice && rhi_present_split(&sp) && sp.called;
    const RdPresentParts p = {
        finishMs, split, (double)(sp.beforeNs + sp.lockNs) / 1e6, (double)sp.callNs / 1e6,
        keptMs,   readMs};
    char text[400];
    (void)rd_present_parts_text(&p, s_n, text, sizeof(text));
    rd__log("%s", text);
}

void rd__fake_read_hold(void)
{
    const char *v = getenv("ICO_RD_FAKE_READ_MS");
    const double until = v && v[0] ? rd__now_ms() + atof(v) : 0.0;
    while (until > 0.0 && rd__now_ms() < until) {}
}
