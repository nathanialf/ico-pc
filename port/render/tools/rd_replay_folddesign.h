/* rd_replay_folddesign.h: the sheet fold's design measure (rd_replay_folddesign.c), part of
 * rd_replay_tool --sheet-tris: reads a fragment of each fold form for one run. */
#ifndef PORT_RENDER_TOOLS_RD_REPLAY_FOLDDESIGN_H
#define PORT_RENDER_TOOLS_RD_REPLAY_FOLDDESIGN_H

#include <stdint.h>

/* run's w x h masks a SCENE texel: cover (bit k: layer k covers it), pass (and passes
   GEQUAL); layers the run's members (at most 32); prints "<dump>: fold design: ..." lines */
void rd_replay_fold_design(const char *dump, unsigned run, unsigned w, unsigned h,
                           const uint32_t *cover, const uint32_t *pass, int layers);

#endif
