/* rhi_gl_swap_note_test.c: gl/gl_swap_note.c, the swaps' waits told apart by
 * the frame slots' fences: a short swap is counted and not judged; a long one
 * with both pictures' submitted work finished is the window system's or the
 * window's own blit's; with the picture before
 * ending meanwhile the GPU's; its own ending; neither; a fence not read judges
 * nothing; the line's numbers. */
#include <stdio.h>
#include <string.h>

#include "gl/gl_swap_note.h"

static int fails;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

int main(void)
{
    GlSwapNote t;
    char line[640];
    memset(&t, 0, sizeof t);
    CHECK(gl_swap_note_text(&t, line, sizeof line) == 0 && line[0] == '\0');
    gl_swap_note(&t, 200000u, 0, 0, -1, -1); /* short: not judged */
    CHECK(t.n == 1u && t.waited == 0u && t.beforeRunning == 1u);
    gl_swap_note(&t, 4000000u, 1, 1, 1, 1); /* both finished */
    gl_swap_note(&t, 6000000u, 0, 0, 1, 0); /* the picture before ended meanwhile */
    gl_swap_note(&t, 8000000u, 0, 0, 1, 1); /* both ended: the picture before's, the first */
    gl_swap_note(&t, 10000000u, 1, 0, 1, 1);
    gl_swap_note(&t, 12000000u, 0, 0, 0, 0);
    gl_swap_note(&t, 2000000u, -1, 0, 1, 1); /* not known */
    CHECK(t.n == 7u && t.waited == 6u && t.unknown == 1u && t.beforeRunning == 4u);
    CHECK(t.idle == 1u && t.before == 2u && t.own == 1u && t.neither == 1u);
    CHECK(t.idleNs == 4000000u && t.beforeNs == 14000000u && t.ownNs == 10000000u &&
          t.neitherNs == 12000000u && t.worstNs == 12000000u);
    CHECK(gl_swap_note_text(&t, line, sizeof line) > 0);
    CHECK(
        strcmp(
            line,
            "GL swaps, what they waited for: 7 swaps, 4 begun with the picture before "
            "unfinished on the GPU (1 not known); 6 of 1 ms or more (7.00 ms on average, the "
            "longest 12.00 ms): 1 begun with both pictures' submitted work finished: the "
            "window system, or the window's own blit (4.0 ms in all), 2 until the picture before had finished (14.0 ms), 1 until "
            "their own had (10.0 ms), 1 with neither's end (12.0 ms)") == 0);
    printf("rhi_gl_swap_note_test: %s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
