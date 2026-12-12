/* rd_replay_traffic.c: rd_replay_tool's --traffic (rd_replay_traffic.h). */
#include "rd_replay_traffic.h"

#include <stdio.h>

#include "rhi.h"
#include "rhi_ledger.h"
#include "rd_replay_layers.h" /* --layers */

void rd_replay_traffic_arm(void)
{
    rhi_ledger_enable(true);
}

bool rd_replay_traffic(const char *dump, const RdFrame *rf, bool present)
{
    if (!g_rhiLedgerOn) {
        fprintf(stderr, "%s: traffic: the ledger is off (no memory)\n", dump);
        return false;
    }
    /* a warm replay first (lazy targets, pipelines made late), then the
       picture analysed (mark 1) and the one after it (mark 2) */
    if (!rd__replay_frame(rf, (int)rf->keep, present)) {
        return false;
    }
    rhi_ledger_reset();
    rhi_ledger_mark();
    if (rd_replay_layers_armed()) {
        rhi_occlusion_prepare(RHI_MAX_OCCLUSION); /* outside any recording */
    }
    const bool ok = rd__replay_frame(rf, (int)rf->keep, present);
    if (ok) {
        rd_replay_layers_take(); /* the analysed picture's counts, before another */
    }
    rhi_ledger_mark();
    const bool ok2 = ok && rd__replay_frame(rf, (int)rf->keep, present);
    if (!ok || !ok2) {
        fprintf(stderr, "%s: traffic: the %s replay failed\n", dump, ok ? "second" : "first");
        return false;
    }
    char prefix[512];
    snprintf(prefix, sizeof(prefix), "%s: traffic: ", dump);
    rhi_ledger_print(stdout, prefix, 1u);
    if (rd_replay_layers_armed()) {
        rd_replay_layers_print(dump, rf);
    }
    return true;
}
