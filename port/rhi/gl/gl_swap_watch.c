/* gl_swap_watch.c: gl_swap_watch.h */
#include "gl_swap_watch.h"
#include <stdio.h>
#include <string.h>

/* the first 8 lines of a kind, then every 100th (gl_log_rate) */
static bool rate(uint32_t *n)
{
    const uint32_t k = ++*n;
    return k <= 8u || k % 100u == 0u;
}

bool gl_swap_whole_pictures(const char *videoDriver)
{
    return videoDriver != NULL && strcmp(videoDriver, "wayland") == 0;
}

/* the driver was left with its own interval: a line when it reports another */
static bool leftStep(GlSwapWatch *w, int asked, int read, char *out, size_t size)
{
    if (read == w->leftRead) {
        return false;
    }
    const int was = w->leftRead;
    w->leftRead = read;
    if (read == asked) {
        w->left = false; /* watched as before */
        w->tries = 0;
    }
    if (!rate(&w->changes)) {
        return false;
    }
    snprintf(out, size, "the driver's own swap interval changed in play: %d, was %d, with %d asked",
             read, was, asked);
    return true;
}

bool gl_swap_watch(GlSwapWatch *w, uint64_t now, int asked, const GlSwapWatchOps *ops, char *out,
                   size_t size)
{
    const bool first = !w->begun;
    if (!first && now - w->atNs < w->everyNs) {
        return false;
    }
    w->begun = true;
    w->atNs = now;
    if (first || asked != w->asked) { /* vsync changed: another question */
        w->asked = asked;
        w->tries = 0;
        w->left = false;
    }
    const int read = ops->read();
    if (first) {
        /* its line first; a difference is set again without one here */
        char words[16] = "not read";
        if (read != GL_SWAP_UNREAD) {
            snprintf(words, sizeof(words), "%d", read);
        }
        snprintf(out, size,
                 "the interval read back at the first present: %s with %d asked (read again every "
                 "%.0f s)",
                 words, asked, (double)w->everyNs / 1e9);
    }
    if (read == GL_SWAP_UNREAD) {
        return first;
    }
    if (w->left) {
        return leftStep(w, asked, read, out, size);
    }
    if (read == asked) {
        w->tries = 0;
        return first;
    }
    const bool took = ops->set(asked);
    const int after = ops->read();
    if (after == asked) {
        w->tries = 0;
        const bool say = rate(&w->setAgains);
        if (first) {
            const size_t n = strlen(out);
            snprintf(out + n, size - n, "; set again: the interval in force %d", after);
        } else if (say) {
            snprintf(out, size,
                     "swap interval read %d in play with %d asked: set again: %s; the interval in "
                     "force %d",
                     read, asked, took ? "taken" : "not taken", after);
        }
        return first || say;
    }
    if (++w->tries < GL_SWAP_WATCH_TRIES) {
        return first;
    }
    w->left = true;
    w->leftRead = after;
    snprintf(out, size,
             "the driver keeps its own swap interval: %d asked, %d reported after %u tries; not "
             "asked again, still read",
             asked, after, w->tries);
    return true;
}
