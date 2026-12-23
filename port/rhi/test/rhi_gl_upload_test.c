/* rhi_gl_upload_test.c: when the OpenGL backend's texture uploads move from
 * the unpack buffer to client memory (gl/gl_upload.h), on made-up times: a
 * driver that waits at each call from the buffer (a virtual graphics
 * device's 6 to 68 ms), and drivers that do not, however quick client memory
 * is there. */
#include <stdio.h>

#include "gl/gl_upload.h"

static int failures;

static void start(const char *what, double bufferMs, double clientMs, bool want)
{
    const bool got = gl_upload_start_client((uint64_t)(bufferMs * 1e6), (uint64_t)(clientMs * 1e6));
    if (got != want) {
        printf("FAIL %s: %.3f and %.3f ms: client memory %d, want %d\n", what, bufferMs, clientMs,
               got, want);
        failures++;
    }
}

int main(void)
{
    start("a two-core Chromebook, the quickest call", 6.0, 0.6, true);
    start("the slowest", 14.0, 0.14, true);
    start("a virtual device on a Direct3D 12 host", 68.0, 0.14, true);
    start("both forms wait", 10.0, 9.0, false);
    start("a driver that waits a little, no quicker from memory", 1.2, 0.7, false);
    start("a phone's driver", 0.036, 0.030, false);
    start("client memory far quicker, but no wait", 0.050, 0.001, false);
    start("just under a wait", 0.999, 0.001, false);
    start("nothing timed", 0.0, 0.0, false);
    if (gl_upload_half(100, 50) || !gl_upload_half(101, 50) || gl_upload_half(0, 0)) {
        printf("FAIL the trial in play: under half, not half\n");
        failures++;
    }
    printf("rhi_gl_upload_test: %d failure(s)\n", failures);
    return failures ? 1 : 0;
}
