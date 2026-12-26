/* rd_present_parts.c: rd_present_parts.h. */
#include "rd_present_parts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"

/* a place's long reads, counted for its lines at each stage */
typedef struct ReadPlace {
    const char *at; /* RdReadSite's, a literal: kept as given */
    unsigned n[RD_WAIT_STAGES];
} ReadPlace;

/* more than the calls that read (rd_present_parts.h has their number); one
   past them counts with the last */
#define READ_PLACES 256

static ReadPlace s_places[READ_PLACES];
static unsigned s_presents[RD_WAIT_STAGES]; /* the long presents of each stage */
static double s_readMs;
static uint32_t s_stage = RD_WAIT_START;

void rd__wait_stage(uint32_t stage)
{
    if (stage > s_stage && stage < RD_WAIT_STAGES) {
        s_stage = stage;
    }
}

void rd__wait_stage_start(void)
{
    s_stage = RD_WAIT_START;
    memset(s_places, 0, sizeof(s_places));
    memset(s_presents, 0, sizeof(s_presents));
}

static unsigned *readCount(const char *at)
{
    int i = 0;
    while (i < READ_PLACES - 1 && s_places[i].at && strcmp(s_places[i].at, at) != 0) {
        i++;
    }
    if (!s_places[i].at) {
        s_places[i].at = at;
    }
    return &s_places[i].n[s_stage];
}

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

void rd__long_read(double ms, RdReadSite site, uint32_t w, uint32_t h)
{
    static unsigned s_n; /* the run's, for the line: every place's, no restart clears it */
    s_readMs += ms;
    s_n += ms > RD_LONG_WAIT_MS;
    if (rd_long_wait_due(ms, readCount(site.at))) {
        const char *file = strrchr(site.at, '/');
        rd__log("a read of the GPU's memory held the thread that draws %.1f ms: %s (%s), %ux%u "
                "(number %u this run)",
                ms, site.who, file ? file + 1 : site.at, w, h, s_n);
    }
}

double rd__read_ms_total(void)
{
    return s_readMs;
}

void rd__present_parts(double finishMs, double keptMs, double readMs)
{
    static unsigned s_n; /* the run's, as in rd__long_read */
    s_n += finishMs + keptMs > RD_LONG_WAIT_MS;
    if (!rd_long_wait_due(finishMs + keptMs, &s_presents[s_stage])) {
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
