/* gl_swap_watch.h: the swap interval's check in play (gl_swapchain.c).
 *
 * The interval in force is read at a device's first present that succeeded
 * and every period from it, and set again where it is not the one asked: a
 * change nobody asked for (SDL sets 0 with every EGL context it makes) lasts
 * a period at most.  A driver may keep its own all the same (no swap control,
 * or vsync forced in its settings): after GL_SWAP_WATCH_TRIES tries in a row
 * that did not take it is asked no more, one line says so, and it is still
 * read, so a later change has its line.
 *
 * Three tries: the first is at the first present, where a window may not be
 * on the screen yet, and the next two come 10 and 20 s after it, past any
 * start; an interval refused in all three is the driver's choice, and asking
 * it for the rest of the run changes nothing.
 *
 * Pure C, no SDL call and no clock: the caller reads and sets through ops.
 * One thread at a time. */
#ifndef PORT_RHI_GL_SWAP_WATCH_H
#define PORT_RHI_GL_SWAP_WATCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GL_SWAP_WATCH_NS 10000000000ull
#define GL_SWAP_WATCH_TRIES 3u
/* an interval that could not be read (SDL's -1 is adaptive vsync) */
#define GL_SWAP_UNREAD (-2)

typedef struct GlSwapWatchOps {
    int (*read)(void);         /* the interval reported, or GL_SWAP_UNREAD */
    bool (*set)(int interval); /* false: refused */
} GlSwapWatchOps;

/* all zero but everyNs: a new device */
typedef struct GlSwapWatch {
    uint64_t everyNs, atNs;
    bool begun;         /* read once */
    int asked;          /* at the last check */
    uint32_t tries;     /* in a row that did not take */
    bool left;          /* the driver keeps its own: asked no more */
    int leftRead;       /* what it reported at the last line about it */
    uint32_t setAgains; /* that took */
    uint32_t changes;   /* of what it reports, once left */
} GlSwapWatch;

/* after a swap that succeeded at now, asked the interval wanted: true with a
   line in out (without the backend's prefix) */
bool gl_swap_watch(GlSwapWatch *w, uint64_t now, int asked, const GlSwapWatchOps *ops, char *out,
                   size_t size);

#endif
