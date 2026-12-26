/* gl_swap_note.c: what the window's swaps waited for (gl_swap_note.h). */
#include "gl_swap_note.h"

#include <stdio.h>

void gl_swap_note(GlSwapNote *t, uint64_t ns, int before0, int own0, int before1, int own1)
{
    t->n++;
    t->beforeRunning += before0 == 0 ? 1u : 0u;
    const int unknown = before0 < 0 || own0 < 0;
    t->unknown += unknown ? 1u : 0u;
    if (ns < GL_SWAP_NOTE_NS) {
        return;
    }
    t->waited++;
    t->waitedNs += ns;
    t->worstNs = ns > t->worstNs ? ns : t->worstNs;
    if (unknown) {
        return;
    }
    if (before0 == 1 && own0 == 1) {
        t->idle++;
        t->idleNs += ns;
    } else if (before0 == 0 && before1 == 1) {
        t->before++;
        t->beforeNs += ns;
    } else if (before0 == 1 && own1 == 1) {
        t->own++;
        t->ownNs += ns;
    } else {
        t->neither++;
        t->neitherNs += ns;
    }
}

int gl_swap_note_text(const GlSwapNote *t, char *out, size_t size)
{
    if (t->n == 0u) {
        if (size) {
            out[0] = '\0';
        }
        return 0;
    }
    const double w = t->waited ? (double)t->waited : 1.0;
    return snprintf(
        out, size,
        "GL swaps, what they waited for: %u swaps, %u begun with the picture before unfinished on "
        "the GPU (%u not known); %u of 1 ms or more (%.2f ms on average, the longest %.2f ms): "
        "%u begun with both pictures' submitted work finished: the window system, or the window's "
        "own blit (%.1f ms in all), %u until the picture before had finished (%.1f ms), %u until their own had (%.1f ms), %u "
        "with neither's end (%.1f ms)",
        t->n, t->beforeRunning, t->unknown, t->waited, (double)t->waitedNs / 1e6 / w,
        (double)t->worstNs / 1e6, t->idle, (double)t->idleNs / 1e6, t->before,
        (double)t->beforeNs / 1e6, t->own, (double)t->ownNs / 1e6, t->neither,
        (double)t->neitherNs / 1e6);
}
