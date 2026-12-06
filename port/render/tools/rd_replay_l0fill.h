/* rd_replay_l0fill.h: rd_replay_tool's --l0-fill WxH (rd_replay_l0fill.c): list 0's fill
 * counted on the CPU (a developer's measure, rd_zhide.h rd_zhide_l0). */
#ifndef PORT_RENDER_TOOLS_RD_REPLAY_L0FILL_H
#define PORT_RENDER_TOOLS_RD_REPLAY_L0FILL_H

#include <stdbool.h>

#include "rd_internal.h"

/* Prints the line for frame f at SCENE's W x H texels; false on no memory or no GS size */
bool rd_replay_l0_fill(const char *dump, const RdFrame *f, unsigned w, unsigned h);
/* then the account of list 0 by state and its overdraw (rd_replay_l0acct.c), the same model */
bool rd_replay_l0_account(const char *dump, const RdFrame *f, unsigned w, unsigned h);

#endif
