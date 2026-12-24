/* settle_size.h: when the window's size at start is settled (settle_size.c;
 * window_settle.c reads the window, this file decides).
 *
 * Android makes the window before the system bars are hidden and the turn to
 * landscape is done: the Pixel 4 XL's window read 3040x1286 at its creation
 * in some starts and 3040x1440 in others, with the same settings, and every
 * start-up check of the renderer then ran at the size it read (the native
 * draw's check among them: its counts differ by size).  The window's size is
 * read again until it is settled, before the renderer is made:
 *   - at once when it is the display's size (a phone's full screen, either
 *     orientation of the display's mode taken);
 *   - else when it has held SETTLE_HOLD_MS without a change (a window the
 *     system keeps smaller than the display: a cutout's band, a desktop);
 *   - else at SETTLE_BOUND_MS from the first read, at the size it has then.
 * A size that changes later goes through the window's size event as before,
 * and the checks that run again at a new SCENE size do (rd_fog_path.c
 * rd__scene_checks_note). */
#ifndef SETTLE_SIZE_H
#define SETTLE_SIZE_H

#include <stdint.h>

#define SETTLE_HOLD_MS 250u
#define SETTLE_BOUND_MS 1500u

enum {
    SETTLE_WAIT = 0,    /* read again */
    SETTLE_DISPLAY = 1, /* the display's size */
    SETTLE_HELD = 2,    /* held SETTLE_HOLD_MS */
    SETTLE_BOUND = 3    /* SETTLE_BOUND_MS reached */
};

typedef struct SettleSize {
    int w, h; /* the last size read */
    int firstW, firstH;
    uint64_t firstMs; /* the first read's time */
    uint64_t sinceMs; /* the last change's */
    uint32_t reads, changes;
    int started;
} SettleSize;

/* one read at nowMs of the window's pixel size (w, h) against the display's
 * (dw, dh; 0 when unknown): SETTLE_WAIT or the reason it is settled */
int settle_size_step(SettleSize *s, uint64_t nowMs, int w, int h, int dw, int dh);

/* the line's words for a result ("the display's size", ...) */
const char *settle_size_why(int result);

#endif
