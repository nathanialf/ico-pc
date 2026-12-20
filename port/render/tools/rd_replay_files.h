/* rd_replay_files.h: rd_replay_tool's files (rd_replay_files.c): a dump's
 * textures written out, a F12 zip unpacked, the PNG writes and the overlay
 * of --overlay-test. */
#ifndef PORT_RENDER_TOOLS_RD_REPLAY_FILES_H
#define PORT_RENDER_TOOLS_RD_REPLAY_FILES_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

/* what each does is said at its definition (rd_replay_files.c) */
void rd_replay_dump_textures(const char *dir);
bool rd_replay_unzip_dump(const char **dump, int nth);
bool rd_replay_write_target(int k, const char *path);
bool rd_replay_write_present(const char *path, uint32_t ow, uint32_t oh, RhiRect want, uint32_t pw,
                             uint32_t ph);
void rd_replay_overlay_test(const RdOverlayCtx *ctx, void *user);

#endif
