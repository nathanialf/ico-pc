/* rd_replay_sheettri.h: rd_replay_tool's --sheet-tris WxH (rd_replay_sheettri.c): the
 * additive sheets' bound per triangle counted on the CPU (a developer's measure). */
#ifndef PORT_RENDER_TOOLS_RD_REPLAY_SHEETTRI_H
#define PORT_RENDER_TOOLS_RD_REPLAY_SHEETTRI_H

#include <stdbool.h>

#include "rd_internal.h"

/* Prints the lines for frame f at SCENE's W x H texels (the frame's GS height over H, the
   GS width W over that scale, centred on GS X 2048); false on no memory or no GS size */
bool rd_replay_sheet_tris(const char *dump, const RdFrame *f, unsigned w, unsigned h);

#endif
