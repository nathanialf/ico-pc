/*
 * port/input/key_hold.c
 *
 * A key pressed and let go before the game read the pad (key_hold.h).
 */
#include "key_hold.h"

#include <string.h>

void ico_key_hold_init(IcoKeyHold *h)
{
    memset(h, 0, sizeof(*h));
}

int ico_key_hold_event(IcoKeyHold *h, int key, int down, unsigned long reads)
{
    if (key <= 0 || key >= ICO_KEY_HOLD_KEYS) {
        return down != 0;
    }
    if (down) {
        if (!h->down[key]) {
            /* a new press (a repeat keeps the first one's count) */
            h->pressReads[key] = reads;
        }
        h->down[key] = 1;
        h->held[key] = 0;
        h->age[key] = 0;
        return 1;
    }
    if (!h->down[key]) {
        return 0; /* a release with no press seen (the focus came back with it held) */
    }
    h->down[key] = 0;
    if (reads == h->pressReads[key]) {
        /* no read since its press: kept down for the next */
        h->held[key] = 1;
        h->age[key] = 0;
        h->kept++;
        return 1;
    }
    h->held[key] = 0;
    return 0;
}

int ico_key_hold_sample(IcoKeyHold *h, unsigned char *keys, int n, unsigned long reads,
                        int maxSamples)
{
    int released = 0;

    for (int k = 1; k < n && k < ICO_KEY_HOLD_KEYS; k++) {
        if (!h->held[k]) {
            continue;
        }
        if (reads != h->pressReads[k]) {
            /* a read came after the sample that had it down */
            h->held[k] = 0;
            keys[k] = 0;
            released++;
        } else if (++h->age[k] > maxSamples) {
            h->held[k] = 0;
            keys[k] = 0;
            h->dropped++;
        } else {
            keys[k] = 1;
        }
    }
    return released;
}

void ico_key_hold_clear(IcoKeyHold *h)
{
    memset(h->down, 0, sizeof(h->down));
    memset(h->held, 0, sizeof(h->held));
    memset(h->age, 0, sizeof(h->age));
}
