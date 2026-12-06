/* rd_replay_holdtick.h: rd_replay_tool's ICO_RD_HOLD_FAKE_TICK (rd_replay_holdtick.c). */
#ifndef PORT_RENDER_TOOLS_RD_REPLAY_HOLDTICK_H
#define PORT_RENDER_TOOLS_RD_REPLAY_HOLDTICK_H

#include "rd_internal.h"

/* armed when ICO_RD_HOLD_FAKE_TICK=1: the thread that writes a texture f's lists 0-10 read
   between the hold's self-test pictures */
void rd_replay_holdtick_arm(const RdFrame *f);
/* the thread joined (after the drain) */
void rd_replay_holdtick_end(void);

#endif
