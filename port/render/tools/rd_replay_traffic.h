/* rd_replay_traffic.h: rd_replay_tool's --traffic (rd_replay_traffic.c): the
 * frame's attachment traffic ledger pass by pass, each load and store with
 * the first later reader of its bytes or "none" (port/rhi/rhi_ledger.h;
 * docs/port/RENDER_PERF_3.md, "The traffic ledger") */
#ifndef PORT_RENDER_TOOLS_RD_REPLAY_TRAFFIC_H
#define PORT_RENDER_TOOLS_RD_REPLAY_TRAFFIC_H

#include <stdbool.h>

#include "rd_internal.h"

/* the ledger on (before the device is made: its pipelines and bind groups
   are noted as they are created) */
void rd_replay_traffic_arm(void);
/* the frame replayed twice more with the ledger recording (the second so a
   store's reader in the next picture is found), the first's passes printed
   as "<dump>: traffic: ..." lines; false when it could not replay */
bool rd_replay_traffic(const char *dump, const RdFrame *rf, bool present);

#endif
