/* rd_shot_draws.h: the character draws of a captured frame in words, for a
 * bug report's zip (port/platform/window_shot_note.h scene.txt): each skinned
 * draw's model, size and bones, and the same draw of the tick before.  What
 * it decides (docs/port/PLATFORM_DIAGNOSTICS.md, "scene.txt in a capture"): a
 * character drawn as spikes with bones that are not finite, or that jumped
 * against the tick before, was handed over wrong by the game's side; with
 * sound bones the vertices were spoiled later (the pre-pass, the driver). */
#ifndef ICO_RD_SHOT_DRAWS_H
#define ICO_RD_SHOT_DRAWS_H

#include <stddef.h>

struct RdFrame;
struct RdCmd;

#define RD_SHOT_DRAWS_MAX 64 /* rows; the rest are counted */

/* The rows of f's skinned draws against prev's (NULL none), names from name
 * (NULL: the mesh's); the length */
size_t rd__shot_draws(const struct RdFrame *f, const struct RdFrame *prev,
                      const char *(*name)(const struct RdCmd *c), char *out, size_t cap);

#endif
