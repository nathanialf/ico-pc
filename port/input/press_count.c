/*
 * port/input/press_count.c
 *
 * What became of the presses that arrived (press_count.h).
 */
#include "press_count.h"

#include <stdio.h>
#include <string.h>

unsigned ico_press_count_buttons(const IcoBindings *b, int pad, int code)
{
    unsigned char key[ICO_KEY_COUNT] = {0};
    unsigned bits = 0;

    if (code <= 0 || (pad ? !b->gamepad : !b->keyboard)) {
        return 0;
    }
    if (!pad) {
        if (code >= ICO_KEY_COUNT) {
            return 0;
        }
        key[code] = 1;
        ico_kb2_mask(b, key); /* player 2's key while the switch is on */
        if (!key[code]) {
            return 0;
        }
    }
    for (int t = 0; t < 16; t++) { /* the buttons, in bit order */
        for (int i = 0; i < ICO_BIND_MAX; i++) {
            bits |= (pad ? b->gp : b->kb)[t][i] == code ? 1u << t : 0u;
        }
    }
    return bits;
}

/* the open press i is over: the next press of the same button is the one the
   reads from now on are held against */
static void over(IcoPressCount *c, int i, unsigned long reads)
{
    const uint32_t id = c->open[i].id;
    int next = -1;

    c->open[i].id = 0;
    for (int k = 0; k < ICO_PRESS_OPEN; k++) {
        if (c->open[k].id == id && (next < 0 || c->open[k].order < c->open[next].order)) {
            next = k;
        }
    }
    if (next >= 0) {
        c->open[next].waits = 0;
        c->open[next].reads = reads;
        c->open[next].upReads = reads;
    }
}

/* the open press i's end, if it is known by now; again: the same key is
   pressed again, so it is over whatever was seen (a controller's next press
   waits for this one's end instead: the game is given both, pad_hold.h) */
static void settle(IcoPressCount *c, int i, unsigned long reads, const unsigned long *seen,
                   int again)
{
    const unsigned long at = c->open[i].reads, up = c->open[i].upReads;

    if (c->open[i].waits) {
        return;
    }
    for (int b = 0; b < 16; b++) {
        if ((c->open[i].buttons >> b & 1u) != 0 && seen[b] > at) {
            c->taken++;
            c->kept += c->open[i].up && up == at;
            over(c, i, reads);
            return;
        }
    }
    if (c->open[i].up && (again || reads >= up + ICO_PRESS_LATE_READS)) {
        if (up == at) {
            c->lost[c->open[i].pad]++;
        } else {
            c->past++;
        }
        over(c, i, reads);
    } else if (again) {
        over(c, i, reads); /* its release never came: not judged */
    }
}

void ico_press_count_event(IcoPressCount *c, const IcoPressEvent *e, unsigned long reads,
                           const unsigned long seen[16])
{
    const int pad = e->pad != 0;
    const uint32_t id =
        0x80000000u | (pad ? 0x40000000u : 0u) | (e->dev & 0x3FFFu) << 16 | (e->code & 0xFFFFu);
    int room = -1, waits = 0;

    for (int i = 0; i < ICO_PRESS_OPEN; i++) {
        if (c->open[i].id == id && !e->down && !c->open[i].up) {
            c->open[i].up = 1;
            c->open[i].upReads = reads;
        }
        if (c->open[i].id != 0) {
            settle(c, i, reads, seen, e->down && c->open[i].id == id && !(pad && c->open[i].up));
            waits |= c->open[i].id == id;
        }
        if (c->open[i].id == 0 && room < 0) {
            room = i;
        }
    }
    if (!e->down) {
        return;
    }
    c->arrived[pad]++;
    c->waitMaxMs = e->waitMs > c->waitMaxMs ? e->waitMs : c->waitMaxMs;
    if (room >= 0 && e->buttons != 0) {
        c->open[room].id = id;
        c->open[room].buttons = e->buttons;
        c->open[room].pad = pad;
        c->open[room].up = 0;
        c->open[room].reads = reads;
        c->open[room].waits = waits;
        c->open[room].order = c->order++;
    }
}

void ico_press_count_sample(IcoPressCount *c, unsigned long reads, const unsigned long seen[16])
{
    for (int i = 0; i < ICO_PRESS_OPEN; i++) {
        if (c->open[i].id != 0) {
            settle(c, i, reads, seen, 0);
        }
    }
}

void ico_press_count_hold(IcoPressCount *c, unsigned leftOut, unsigned dropped)
{
    c->leftOut += leftOut;
    c->dropped += dropped;
}

int ico_press_count_block(IcoPressCount *c, unsigned long reads, const unsigned long seen[16],
                          char *buf, size_t size)
{
    int n = 0;

    ico_press_count_sample(c, reads, seen);
    const unsigned lost = c->lost[0] + c->lost[1], judged = c->taken + lost + c->past;

    if (c->arrived[0] + c->arrived[1] + judged + c->leftOut + c->dropped != 0) {
        n = snprintf(buf, size,
                     "%u presses arrived (keyboard %u, controllers %u); of %u on player 1's "
                     "buttons the game took %u, %u of them let go before its next read; lost "
                     "between two reads: %u on a controller, %u keys; read past (a menu or a "
                     "shortcut had them): %u; longest from the press to the program %.0f ms; the "
                     "controllers' hold: %u left out behind others, %u dropped",
                     c->arrived[0] + c->arrived[1], c->arrived[0], c->arrived[1], judged, c->taken,
                     c->kept, c->lost[1], c->lost[0], c->past, c->waitMaxMs, c->leftOut,
                     c->dropped);
    }
    c->arrived[0] = c->arrived[1] = c->lost[0] = c->lost[1] = 0;
    c->leftOut = c->dropped = 0;
    c->taken = c->kept = c->past = 0;
    c->waitMaxMs = 0.0;
    return n;
}
