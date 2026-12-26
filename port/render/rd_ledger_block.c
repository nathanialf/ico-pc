/* rd_ledger_block.c: the models drawn in a 10 s block (rd_ledger_block.h). */
#include "rd_ledger_block.h"

#include <stdio.h>
#include <string.h>

static uint64_t ledger_since(uint64_t now, uint64_t before)
{
    return now >= before ? now - before : now;
}

static void ledger_top_add(RdLedgerBlock *out, const RdLedgerBlockRow *r)
{
    uint32_t at = out->n;

    while (at > 0 && r->tris > out->top[at - 1].tris) {
        at--;
    }
    if (at >= RD_LEDGER_BLOCK_TOP) {
        return;
    }
    const uint32_t keep = out->n < RD_LEDGER_BLOCK_TOP ? out->n : RD_LEDGER_BLOCK_TOP - 1u;
    memmove(&out->top[at + 1], &out->top[at], (keep - at) * sizeof(out->top[0]));
    out->top[at] = *r;
    out->n = keep + 1u;
}

void rd_ledger_block_diff(RdLedgerMark *mark, uint32_t epoch, uint32_t tick, uint32_t pictures,
                          const RdLedgerTable *cur, const RdLedgerTable *rep,
                          const uint64_t *repOutTris, RdLedgerBlock *out)
{
    static double outDraws[RD_LEDGER_SLOTS], outTris[RD_LEDGER_SLOTS]; /* by cur's row */

    memset(out, 0, sizeof *out);
    out->valid = epoch != 0 && mark->epoch == epoch;
    if (!out->valid) {
        memset(mark, 0, sizeof *mark);
    }
    out->ticks = (uint32_t)ledger_since(tick, mark->tick);
    out->pictures = (uint32_t)ledger_since(pictures, mark->pictures);
    const double t = out->ticks ? (double)out->ticks : 1.0;
    const double p = out->pictures ? (double)out->pictures : 1.0;

    memset(outDraws, 0, sizeof outDraws);
    memset(outTris, 0, sizeof outTris);
    for (uint32_t i = 0; i < rep->n; i++) {
        const uint32_t d = rep->e[i].drops[RD_LEDGER_FRUSTUM] + rep->e[i].drops[RD_LEDGER_OCCLUDED];
        const double dd = (double)ledger_since(d, mark->outDraws[i]) / p;
        const double dt = (double)ledger_since(repOutTris[i], mark->outTris[i]) / p;

        mark->outDraws[i] = d;
        mark->outTris[i] = repOutTris[i];
        if (dd <= 0.0) {
            continue;
        }
        for (uint32_t k = 0; k < cur->n; k++) {
            if (strcmp(cur->e[k].name, rep->e[i].name) == 0) {
                outDraws[k] = dd;
                outTris[k] = dt;
                break;
            }
        }
    }
    for (uint32_t k = 0; k < cur->n; k++) {
        RdLedgerBlockRow r;
        const double draws = (double)ledger_since(cur->e[k].draws, mark->draws[k]) / t;
        const double tris = (double)ledger_since(cur->e[k].tris, mark->tris[k]) / t;

        mark->draws[k] = cur->e[k].draws;
        mark->tris[k] = cur->e[k].tris;
        memset(&r, 0, sizeof r);
        snprintf(r.name, sizeof r.name, "%s", cur->e[k].name);
        r.outDraws = outDraws[k];
        r.outTris = outTris[k];
        r.draws = draws > r.outDraws ? draws - r.outDraws : 0.0;
        r.tris = tris > r.outTris ? tris - r.outTris : 0.0;
        if (r.tris <= 0.0) {
            continue;
        }
        out->models++;
        out->tris += r.tris;
        ledger_top_add(out, &r);
    }
    mark->epoch = epoch;
    mark->tick = tick;
    mark->pictures = pictures;
}
