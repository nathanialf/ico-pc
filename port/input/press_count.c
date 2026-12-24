/*
 * port/input/press_count.c
 *
 * The presses that arrived against the game's reads (press_count.h).
 */
#include "press_count.h"

#include <stdio.h>
#include <string.h>

void ico_press_count_event(IcoPressCount *c, int pad, unsigned dev, unsigned code, int down,
                           unsigned long reads, double waitMs)
{
    const uint32_t id =
        0x80000000u | (pad ? 0x40000000u : 0u) | (dev & 0x3FFFu) << 16 | (code & 0xFFFFu);
    int at = -1, room = -1;

    for (int i = 0; i < ICO_PRESS_OPEN; i++) {
        if (c->open[i].id == id) {
            at = i;
        } else if (c->open[i].id == 0 && room < 0) {
            room = i;
        }
    }
    if (!down) {
        if (at >= 0) {
            c->missed[pad != 0] += c->open[at].reads == reads;
            c->open[at].id = 0;
        }
        return;
    }
    c->arrived[pad != 0]++;
    c->waitMaxMs = waitMs > c->waitMaxMs ? waitMs : c->waitMaxMs;
    at = at >= 0 ? at : room; /* a press with its release never seen: begun again */
    if (at >= 0) {
        c->open[at].id = id;
        c->open[at].reads = reads;
    }
}

int ico_press_count_block(IcoPressCount *c, unsigned long reads, unsigned long taken, char *buf,
                          size_t size)
{
    int n = 0;

    if (c->arrived[0] + c->arrived[1] != 0) {
        n = snprintf(buf, size,
                     "%u presses arrived (keyboard %u, controllers %u), %lu buttons went down in "
                     "the game's %lu reads of the pad; let go before a read: %u on a controller%s, "
                     "%u keys%s; longest from the press to the program %.0f ms",
                     c->arrived[0] + c->arrived[1], c->arrived[0], c->arrived[1],
                     taken - c->takenAt, reads - c->readsAt, c->missed[1],
                     c->missed[1] ? " (the game did not see it)" : "", c->missed[0],
                     c->missed[0] ? " (kept for the next read)" : "", c->waitMaxMs);
    }
    c->arrived[0] = c->arrived[1] = c->missed[0] = c->missed[1] = 0;
    c->waitMaxMs = 0.0;
    c->readsAt = reads;
    c->takenAt = taken;
    return n;
}
