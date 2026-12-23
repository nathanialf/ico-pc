/* gl_sync_wait.c: the OpenGL backend's fence wait with a time limit
 * (gl_sync_wait.h). */
#include "gl_sync_wait.h"

#include <stddef.h>

#define GLSW_SLOW_NS 2000000000ull

GlswResult gl_sync_wait_limited(const GlswOps *ops, uint64_t limitNs, uint64_t sliceNs,
                                uint64_t *heldNs, uint64_t *waitedNs, uint32_t *slices)
{
    uint64_t (*const fine)(void *) = ops->fine != NULL ? ops->fine : ops->now;
    const uint64_t f0 = fine(ops->user);
    const uint64_t t0 = ops->now(ops->user);
    uint64_t held = 0;
    uint32_t n = 0;
    uint64_t sayAt = GLSW_SLOW_NS;
    GlswResult r;

    if (sliceNs == 0) {
        sliceNs = 1;
    }
    for (;;) {
        const GlswSlice s = ops->wait(ops->user, sliceNs);
        n++;
        held = ops->now(ops->user) - t0;
        if (s == GLSW_SLICE_SIGNALED) {
            r = GLSW_SIGNALED;
            break;
        }
        if (s == GLSW_SLICE_FAILED) {
            r = GLSW_FAILED;
            break;
        }
        if (held >= sayAt) {
            /* the next at a whole multiple of againNs */
            sayAt = ops->againNs != 0 ? (held / ops->againNs + 1u) * ops->againNs : UINT64_MAX;
            if (ops->slow != NULL) {
                ops->slow(ops->user, held);
            }
        }
        if (limitNs != 0 && held >= limitNs) {
            r = GLSW_LIMIT;
            break;
        }
        if (ops->pump != NULL) {
            ops->pump(ops->user, held);
        }
        if (ops->alive && ops->moved != NULL) {
            ops->moved(ops->user);
        }
    }
    if (heldNs != NULL) {
        *heldNs = held;
    }
    if (waitedNs != NULL) {
        *waitedNs = fine(ops->user) - f0;
    }
    if (slices != NULL) {
        *slices = n;
    }
    return r;
}
