/*
 * port/render/rd_perf_gap.c
 *
 * The GPU's time between two timed replays (rd_perf_gap.h).
 */
#include "rd_perf_gap.h"

#include <stdio.h>

bool rd_perf_gap_step_ex(RdPerfGap *g, uint32_t replay, uint64_t firstNs, uint64_t lastNs,
                         int64_t *gapNs, uint32_t *skipped, uint64_t *backNs)
{
    bool ok = false;

    *gapNs = 0;
    *skipped = 0;
    *backNs = 0;
    if (g->lastReplay != 0 && replay > g->lastReplay) {
        const int64_t gap = (int64_t)(firstNs - g->lastNs);

        if (firstNs < g->lastFirstNs) {
            /* begun before the replay before began: the clock restarted */
            *backNs = g->lastNs - firstNs;
            g->restarts++;
        } else if (gap > -RD_PERF_GAP_MAX_NS && gap < RD_PERF_GAP_MAX_NS) {
            *gapNs = gap;
            *skipped = replay - g->lastReplay - 1u;
            ok = true;
        }
    }
    g->lastReplay = replay;
    g->lastNs = lastNs;
    g->lastFirstNs = firstNs;
    return ok;
}

bool rd_perf_gap_step(RdPerfGap *g, uint32_t replay, uint64_t firstNs, uint64_t lastNs,
                      int64_t *gapNs, uint32_t *skipped)
{
    uint64_t back;

    return rd_perf_gap_step_ex(g, replay, firstNs, lastNs, gapNs, skipped, &back);
}

bool rd_perf_gap_jumped(double spanMs, double wallMs)
{
    return spanMs > wallMs + RD_PERF_JUMP_MS;
}

int rd_perf_gap_back_text(bool virtualDevice, uint64_t backNs, uint32_t replay, uint32_t nth,
                          uint64_t wasNs, uint64_t nowNs, double sinceS, char *out, size_t cap)
{
    char since[48] = "";
    if (!virtualDevice) {
        return snprintf(out, cap,
                        "GPU timestamps: the clock went back %.1f ms at replay %u (restart %u of "
                        "the run; the time a restarted counter had run, not an overlap of replays)",
                        (double)backNs / 1e6, (unsigned)replay, (unsigned)nth);
    }
    if (sinceS > 0.0) {
        snprintf(since, sizeof(since), ", %.1f s after the one before", sinceS);
    }
    return snprintf(out, cap,
                    "GPU timestamps: the clock went back %.1f ms at replay %u, from %.3f s to "
                    "%.3f s (%u of the run%s): %s; on a virtual graphics device not taken as a "
                    "reset",
                    (double)backNs / 1e6, (unsigned)replay, (double)wasNs / 1e9,
                    (double)nowNs / 1e9, (unsigned)nth, since,
                    nowNs < backNs ? "the counter began again near 0 (restarted, or come round)"
                                   : "a small step, and the time runs on from there");
}
